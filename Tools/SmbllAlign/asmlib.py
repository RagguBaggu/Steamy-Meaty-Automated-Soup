#!/usr/bin/env python3
"""Shared reader for the disassembly's `Routine_Macros_*.asm` files.

Everything in `Tools/SmbllAlign` is built on this: it turns one of those
39k-line asm files into a list of *segments* (a routine entry label plus
the instruction stream that follows it), normalised so that SMB1's and
SMBLL's text of the same routine compare equal.

Three normalisations matter, in this order:

1. **Build conditionals are evaluated**, not skipped. `!Define_Global_
   ROMToAssemble` is `!ROM_SMAS_U` = `$0400` for this port, so
   `if ...&(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E) != $00` is false and
   the `else` arm is taken, while `if ...&(!ROM_SMAS_U|!ROM_SMAS_J1)` is
   true and the `if` arm is taken. Those two really do point opposite
   ways (see CLAUDE.md and the `smas_smb1_m3_sprite_engine` memory note);
   evaluating the expression gets both right without a special case, and
   keeps PAL/Japanese code out of the comparison entirely.

2. **RAM defines are resolved to addresses.** `RAM_Map_SMBLL.asm` names
   about forty addresses where `RAM_Map_SMB1.asm` names thousands, so the
   same instruction reads `LDA.w !RAM_SMB1_BreathSpr_YPosLo,x` in one
   file and `LDA.w $0251,x` in the other. Without this step a diff of
   SMBLL bank $0D against SMB1 bank $03 reports 67% similarity; with it,
   83%. The operand width (`.b`/`.w`/`.l`) decides how much of the
   address survives, so a direct-page `.b` access still normalises to the
   one byte the assembler would have emitted -- but the masking happens
   *after* substitution, and an immediate's whole expression is evaluated
   first: `AND.b #!Joypad_Start>>8` is `#$10`, not `#$00`. Masking before
   the shift invents a difference wherever one game writes a constant out
   and the other names it, which given point 2 is constantly.

3. **Label identities are anonymised.** `JSR.w CODE_03B4AD` and
   `JSR.w CODE_0DB2xx` are the same instruction for alignment purposes;
   what differs is *which* routine is called, and that is recovered from
   the call graph instead (see align.py). Branch distances are already
   absent from the source.

Addresses reported by this module are the disassembly's label addresses.
They are not always the cartridge's -- see shiftmap.py.
"""

import os
import re

# --------------------------------------------------------------------------
# Locating the disassembly checkout. It is deliberately not part of this
# repo (CLAUDE.md, "This repo is the port only"), so there is no relative
# path that resolves: take it from the command line, else the environment,
# else the checkout this project has been using.
# --------------------------------------------------------------------------

DEFAULT_DISASM = r"D:\SMAS PC Port Project (Steamy Meaty Automated Soup)"


def find_disasm(explicit=None):
    path = explicit or os.environ.get("SMAS_DISASM") or DEFAULT_DISASM
    if not os.path.isdir(os.path.join(path, "SMBLL")):
        raise SystemExit(
            "Disassembly checkout not found at %r.\n"
            "Pass --disasm <path>, or set SMAS_DISASM." % path)
    return path


# --------------------------------------------------------------------------
# Defines
# --------------------------------------------------------------------------

# `!Name = <expr>`. The maps use every shape of expr: a bare `$1234`, a
# previous field plus an offset, and `$001FE8|!SRAMBankBaseAddress`.
_DEF = re.compile(r"\s*(![A-Za-z0-9_]+)\s*=\s*(.+?)\s*$")
_EXPR_TOK = re.compile(r"![A-Za-z0-9_]+|\$[0-9A-Fa-f]+|\d+|<<|>>|[()&|+\-*]")

# The RAM/SRAM maps and the per-game Misc_Defines (sprite IDs, sound IDs),
# plus the hardware register names and the ROM-version bits. A define that
# both games spell the same way (`!REGISTER_*`, `!Joypad_*`) would be
# harmless to leave unresolved; the ones that matter are the `_SMB1_`- and
# `_SMBLL_`-prefixed names, because the other game writes a bare address
# or a bare constant in the same place.
DEFINE_FILES = [
    ("SMB1", "RAM_Map_SMB1.asm"),
    ("SMB1", "Misc_Defines_SMB1.asm"),
    ("SMBLL", "RAM_Map_SMBLL.asm"),
    ("SMBLL", "Misc_Defines_SMBLL.asm"),
    ("SMAS", "RAM_Map_SMAS.asm"),
    ("SMAS", "SRAM_Map_SMAS.asm"),
    ("SMAS", "Misc_Defines_SMAS.asm"),
    (None, os.path.join("Global", "HardwareRegisters", "SNES.asm")),
    (None, os.path.join("Global", "Global_Definitions.asm")),
    (None, os.path.join("Global", "Controllers", "StandardJoypad.asm")),
    # SMAS is LoROM, so this is the map that puts !SRAMBankBaseAddress at
    # $700000 and makes the !SRAM_SMAS_* names resolve.
    (None, os.path.join("Global", "MemoryMap", "LoROM_Memory_Map.asm")),
    (None, os.path.join("SMAS", "RomMap", "ROM_Map_SMAS_U.asm")),
]


def _eval_expr(expr, defs):
    """Evaluate a define's right-hand side, or raise.

    Tokenised first and checked to have consumed the whole string, so
    nothing but arithmetic on defines and literals can reach `eval`.
    """
    tok = _EXPR_TOK.findall(expr)
    if "".join(tok) != re.sub(r"\s+", "", expr):
        raise ValueError(expr)
    py = []
    for t in tok:
        if t.startswith("!"):
            py.append(str(defs[t]))       # KeyError -> retry on a later pass
        elif t.startswith("$"):
            py.append(str(int(t[1:], 16)))
        else:
            py.append(t)
    return eval("".join(py), {"__builtins__": {}}, {})  # noqa: S307 - tokenised above


def load_defines(disasm):
    """Every `!Name = value` this tool can resolve, as {name: int}.

    Iterated to a fixpoint, because the maps freely refer forward to a
    field defined a few lines later.
    """
    # asar's own booleans, used by a couple of assembly-setting conditionals.
    raw = {"!TRUE": "$01", "!FALSE": "$00"}
    for game, rel in DEFINE_FILES:
        path = os.path.join(disasm, game, rel) if game else os.path.join(disasm, rel)
        if not os.path.isfile(path):
            continue
        for line in _read(path):
            m = _DEF.match(line.split(";")[0])
            if m:
                raw.setdefault(m.group(1), m.group(2).strip())

    defs = {}
    while True:
        progress = False
        for name, val in raw.items():
            if name in defs:
                continue
            try:
                defs[name] = _eval_expr(val, defs)
                progress = True
            except Exception:
                pass
        if not progress:
            return defs


def _read(path):
    with open(path, encoding="utf-8", errors="replace") as fh:
        return fh.read().split("\n")


# --------------------------------------------------------------------------
# Build-conditional evaluation
# --------------------------------------------------------------------------

_IF = re.compile(r"^(if|elseif)\s+(.*)$")
_CMP = re.compile(r"^(.*?)\s*(!=|==)\s*(\$[0-9A-Fa-f]+|\d+|![A-Za-z0-9_]+)\s*$")


class CondEval:
    """Just enough of asar's expression syntax for these files' `if`s.

    Handles `&`, `|`, parentheses, `!Define` names and `$hex` literals,
    with an optional `!= $00` / `== $00` tail. Anything it cannot parse is
    reported through `unparsed` and treated as true, so an unrecognised
    conditional keeps code in the comparison rather than silently dropping
    it.
    """

    def __init__(self, defines, rom_to_assemble):
        self.defines = dict(defines)
        self.defines["!Define_Global_ROMToAssemble"] = rom_to_assemble
        self.unparsed = []

    def value(self, expr):
        expr = expr.strip()
        tok = re.findall(r"![A-Za-z0-9_]+|\$[0-9A-Fa-f]+|\d+|[()&|]", expr)
        if "".join(tok) != re.sub(r"\s+", "", expr):
            raise ValueError(expr)
        py = []
        for t in tok:
            if t.startswith("!"):
                if t not in self.defines:
                    raise ValueError(t)
                py.append(str(self.defines[t]))
            elif t.startswith("$"):
                py.append(str(int(t[1:], 16)))
            else:
                py.append(t)
        return eval("".join(py), {"__builtins__": {}}, {})  # noqa: S307 - tokenised above

    def test(self, expr):
        try:
            m = _CMP.match(expr)
            if m:
                v = self.value(m.group(1))
                rhs = self.value(m.group(3))
                return (v != rhs) if m.group(2) == "!=" else (v == rhs)
            return self.value(expr) != 0
        except Exception:
            self.unparsed.append(expr)
            return True


# --------------------------------------------------------------------------
# Instruction / label recognition
# --------------------------------------------------------------------------

MNEMONICS = (
    "LDA STA LDX STX LDY STY JSR JSL RTS RTL RTI BEQ BNE BRA BRL CMP INC INX INY "
    "DEC DEX DEY JMP JML SEP REP PHA PLA PHP PLP CLC SEC ADC SBC AND ORA EOR ASL "
    "LSR ROL ROR BCC BCS BPL BMI BVC BVS STZ BIT CPX CPY TAX TAY TXA TYA TSX TXS "
    "TXY TYX PHX PLX PHY PLY PHB PLB PHK PHD PLD XBA TCD TDC TCS TSC NOP WAI SEI "
    "CLI CLD SED CLV MVN MVP PEA PEI PER TSB TRB WDM BRK COP STP"
).split()

_INSTR = re.compile(r"^(%s)(\.[bwl])?\b\s*(.*)$" % "|".join(MNEMONICS))
_LABEL = re.compile(
    r"^((?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_[0-9A-F]{6}"
    r"|(?:SMB1|SMBLL|SMAS|SMB2U|SMB3)_[A-Za-z0-9_]+)(\.[A-Za-z0-9_]+)?:")
_SUBLABEL = re.compile(r"^(\.[A-Za-z0-9_]+):")
_ADDRCOMMENT = re.compile(r"^;\$([0-9A-Fa-f]{6})\s*$")
_ADDRLABEL = re.compile(
    r"\b(?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_([0-9A-F]{6})\b")
_ANYLABEL = re.compile(
    r"\b((?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_[0-9A-F]{6}"
    r"|(?:SMB1|SMBLL|SMAS|SMB2U|SMB3)_[A-Za-z0-9_]+(?:_[A-Za-z0-9_]+)?)\b")

# Instructions after which control does not fall through to the next line.
TERMINATORS = {"RTS", "RTL", "RTI", "JMP", "JML", "BRA", "BRL", "STP"}


class Line:
    __slots__ = ("no", "label", "mnem", "width", "operand", "raw", "data")

    def __init__(self, no, label, mnem, width, operand, raw, data):
        self.no = no
        self.label = label
        self.mnem = mnem
        self.width = width
        self.operand = operand
        self.raw = raw
        self.data = data


def parse(path, defines, rom_to_assemble):
    """Read one `Routine_Macros_*.asm` into a flat list of `Line`s.

    Only the arms of `if`/`elseif`/`else` that this build takes are kept.
    Labels are returned fully qualified: a `.Main:` under `SMB1_SaveGame:`
    comes back as `SMB1_SaveGame.Main`.
    """
    cond = CondEval(defines, rom_to_assemble)
    out = []
    parent = None
    last_label = None
    # Labels the disassembly annotates with a bare `;$0EC396` line. Named
    # routines (`SMBLL_LoadWorldAToDOverworldLevelHack`) carry no address
    # in the name, so this comment is the only thing that places them.
    hints = {}
    # One entry per open `if`: [taken_now, any_arm_taken_yet]
    stack = []

    for no, raw in enumerate(_read(path), 1):
        m = _ADDRCOMMENT.match(raw.strip())
        if m and last_label and last_label not in hints:
            hints[last_label] = int(m.group(1), 16)
        text = raw.split(";")[0].rstrip()
        s = text.strip()
        if not s:
            continue

        head = s.split()[0].lower()
        if head in ("if", "elseif") or s.lower() in ("else", "endif"):
            if head == "if":
                take = cond.test(_IF.match(s).group(2))
                live = all(f[0] for f in stack)
                stack.append([take and live, take and live])
            elif head == "elseif":
                if stack:
                    prev = stack[-1]
                    live = all(f[0] for f in stack[:-1])
                    take = (not prev[1]) and live and cond.test(_IF.match(s).group(2))
                    prev[0] = take
                    prev[1] = prev[1] or take
            elif s.lower() == "else":
                if stack:
                    prev = stack[-1]
                    live = all(f[0] for f in stack[:-1])
                    prev[0] = (not prev[1]) and live
                    prev[1] = True
            else:
                if stack:
                    stack.pop()
            continue

        if stack and not all(f[0] for f in stack):
            continue

        m = _LABEL.match(s)
        if m:
            parent = m.group(1)
            label = parent + (m.group(2) or "")
            last_label = label
            s = s[m.end():].strip()
            if not s:
                out.append(Line(no, label, None, None, None, text, None))
                continue
        else:
            m = _SUBLABEL.match(s)
            if m and parent:
                label = parent + m.group(1)
                last_label = label
                s = s[m.end():].strip()
                if not s:
                    out.append(Line(no, label, None, None, None, text, None))
                    continue
            else:
                label = None

        m = _INSTR.match(s)
        if m:
            out.append(Line(no, label, m.group(1), m.group(2) or "",
                            m.group(3).strip(), text, None))
            continue

        if s[:3].lower() in ("db ", "dw ", "dl "):
            out.append(Line(no, label, None, None, None, text, s))
            continue

        if label:
            out.append(Line(no, label, None, None, None, text, None))

    return out, cond, hints


# --------------------------------------------------------------------------
# Normalisation
# --------------------------------------------------------------------------

_MASK = {".b": 0xFF, ".w": 0xFFFF, ".l": 0xFFFFFF}
_DIGITS = {".b": 2, ".w": 4, ".l": 6}
_HEXTOK = re.compile(r"\$([0-9A-Fa-f]+)")
# A pure arithmetic expression over hex literals -- what an immediate looks
# like once its defines have been substituted.
_PURE = re.compile(r"^[$0-9A-Fa-f()+\-*&|<>\s]+$")
# `$45+$1D`: a hex literal followed by at least one +/- hex term.
_SUMEXPR = re.compile(r"\$[0-9A-Fa-f]+(?:[+-]\$[0-9A-Fa-f]+)+")


def _mask(value, width):
    return value & _MASK.get(width, 0xFFFFFF)


def canon(line, defines):
    """One instruction as the comparable string described in the docstring.

    Defines are substituted at full width first and the *result* is then
    masked to the operand's width, because masking a define before an
    expression gets to it is wrong: `AND.b #!Joypad_Start>>8` means
    `#$1000>>8` = `#$10`, not `#($1000&$FF)>>8` = `#$00`. Getting that
    backwards invents a difference wherever one game writes the constant
    out and the other names it -- which, given 2.2, is constantly.
    """
    operand = line.operand or ""

    def sub(mo):
        name = mo.group(0)
        return "$%06X" % (defines[name] & 0xFFFFFF) if name in defines else name

    operand = re.sub(r"![A-Za-z0-9_]+", sub, operand)

    # An immediate may be a whole expression (`#$1000>>8`, `#DATA_X>>16`).
    # Evaluate it when nothing but literals is left, so the two games'
    # spellings of one constant collapse to the same text.
    if operand.startswith("#"):
        head, sep, tail = operand.partition(",")
        expr = head[1:].strip()
        if expr and _PURE.match(expr):
            try:
                py = _HEXTOK.sub(lambda m: str(int(m.group(1), 16)), expr)
                operand = "#$%X" % _mask(
                    eval(py, {"__builtins__": {}}, {}),  # noqa: S307 - literals only
                    line.width) + sep + tail
            except Exception:
                pass
    else:
        digits = _DIGITS.get(line.width, 6)
        # Fold `$45+$1D` to `$62` first. One game writes a field as an
        # offset from a struct base and the other writes the address out,
        # and they mean the same byte.
        operand = _SUMEXPR.sub(
            lambda m: "$%X" % eval(  # noqa: S307 - hex literals and +/- only
                _HEXTOK.sub(lambda h: str(int(h.group(1), 16)), m.group(0)),
                {"__builtins__": {}}, {}),
            operand)
        operand = _HEXTOK.sub(
            lambda m: "$%0*X" % (digits, _mask(int(m.group(1), 16), line.width)),
            operand)

    # Every label reference becomes "LBL". Which table or routine is named
    # is exactly what differs between the two games, and recovering the
    # correspondence is the job of the call graph (Segment.calls) and the
    # table map (Segment.refs), not of the text being compared. Leaving
    # SMB1's named labels in while SMBLL writes a bare DATA_ address made
    # every reference to a named table a false difference.
    operand = _ANYLABEL.sub("LBL", operand)
    operand = re.sub(r"\s+", "", operand)
    return line.mnem + line.width + " " + operand if operand else line.mnem + line.width


# --------------------------------------------------------------------------
# Segmentation
# --------------------------------------------------------------------------

class Segment:
    """A routine entry label and the instructions that follow it."""

    __slots__ = ("label", "addr", "line", "body", "refs", "calls", "is_named",
                 "terminated")

    def __init__(self, label, addr, line):
        self.label = label.replace(".", "_")
        self.addr = addr
        self.line = line
        self.body = []       # canonical instruction strings
        # Parallel to `body`: the DATA_/PTR_ label each instruction names,
        # or None. `body` anonymises those (the two games' tables are at
        # different addresses), so this is what recovers which SMBLL table
        # corresponds to which SMB1 one -- see align.py --tables.
        self.refs = []
        self.calls = []      # callee labels, in the order they are called
        self.is_named = not self.label.startswith(
            ("CODE_", "DATA_", "UNUSED_", "UNREACHABLE_", "PTR", "POINTER_"))
        self.terminated = False

    def __len__(self):
        return len(self.body)

    def key(self):
        return "\n".join(self.body)


def call_targets(lines):
    """Labels reached by a call, a tail jump or a jump table.

    These are the routine entry points, as opposed to the `CODE_xxxxxx`
    labels that are merely branch targets inside one. Jump-table entries
    count: `JSR.w (DATA_05DEAE,x)` dispatches through `dw` rows, so every
    `CODE_` label named by a `dw`/`dl` is an entry too.
    """
    targets = set()
    for ln in lines:
        if ln.mnem in ("JSR", "JSL", "JMP", "JML") and ln.operand:
            for m in _ANYLABEL.finditer(ln.operand):
                targets.add(m.group(1))
        if ln.data:
            for m in _ANYLABEL.finditer(ln.data):
                targets.add(m.group(1))
        if ln.label and not ln.label.startswith(
                ("CODE_", "DATA_", "UNUSED_", "UNREACHABLE_", "PTR", "POINTER_")):
            targets.add(ln.label)
    return {t.replace(".", "_") for t in targets}


def segment(lines, defines, hints=None, ranges=None):
    """Split `lines` into `Segment`s at every call target.

    `ranges` restricts the result to labels whose address falls in one of
    the given (lo, hi) SNES ranges, which is how a caller asks for
    "SMBLL's in-cart banks only" and leaves the standalone-hack macros
    out.

    A segment's address comes from its label (`CODE_0DB521` -> $0DB521),
    else from the disassembly's `;$0DB521` comment, else from the nearest
    preceding segment -- named routines carry no address in the name.
    """
    hints = hints or {}
    targets = call_targets(lines)
    segs = []
    cur = None
    running = None
    for ln in lines:
        if ln.label and ln.label.replace(".", "_") in targets:
            addr = _addr_of(ln.label)
            if addr is None:
                addr = hints.get(ln.label, running)
            if addr is not None:
                running = addr
            cur = Segment(ln.label, addr, ln.no)
            segs.append(cur)
        elif ln.label:
            a = _addr_of(ln.label) or hints.get(ln.label)
            if a is not None:
                running = a
        if cur is None:
            continue
        if ln.mnem:
            cur.body.append(canon(ln, defines))
            m = _ANYLABEL.search(ln.operand or "")
            cur.refs.append(m.group(1) if m else None)
            if ln.mnem in ("JSR", "JSL") and ln.operand:
                m = _ANYLABEL.search(ln.operand)
                if m:
                    cur.calls.append(m.group(1).replace(".", "_"))
            if ln.mnem in TERMINATORS:
                cur.terminated = True

    if ranges:
        segs = [s for s in segs if s.addr is not None
                and any(lo <= s.addr <= hi for lo, hi in ranges)]
    return segs


def _addr_of(label):
    m = _ADDRLABEL.search(label)
    return int(m.group(1), 16) if m else None
