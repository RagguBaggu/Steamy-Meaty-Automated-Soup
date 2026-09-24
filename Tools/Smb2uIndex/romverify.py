"""Verify SMB2U placements against the cartridge itself.

The listing carries two paper witnesses to a routine's address -- the
invocation's trailing comment and the body's own `CODE_xxxxxx` labels --
and they can agree with each other while both being wrong:
`%ROUTINE_SMB2U_VBlankRoutine(NULLROM) ; $1191F0` and the body's
`CODE_1191F0:` both say $1191F0, but in the SMAS (USA) cartridge that
routine starts at $119194. Only the ROM is ground truth.

So this module encodes the first few instructions of each macro body into
a byte signature and looks for it in the user's own dump (`rom/`):

* an operand that is a define or a literal (a RAM address, a hardware
  register, an immediate) does not move between builds, so its real bytes
  go into the signature;
* an operand that names a label (a branch, a JSR/JSL target, a table) is
  exactly what shifts, so it becomes a wildcard.

The encoder only has to be right about *lengths* for every instruction and
about *opcodes* for the ones it matches; it is not an assembler and does
not try to be. A body whose leading bytes it cannot encode is reported as
unverified, never guessed.
"""

import re

import asmlib

# --------------------------------------------------------------------------
# 65816 opcodes by (mnemonic, addressing mode).
#
# Modes: imp  implied/accumulator      imm   #const
#        dp   $xx                      dpx   $xx,x        dpy  $xx,y
#        abs  $xxxx                    absx  $xxxx,x      absy $xxxx,y
#        long $xxxxxx                  longx $xxxxxx,x
#        ind  ($xx)   indx ($xx,x)     indy  ($xx),y
#        indl [$xx]   indly [$xx],y    sr    $xx,s        sry  ($xx,s),y
#        absind ($xxxx)  absindx ($xxxx,x)  absindl [$xxxx]
#        rel  8-bit branch             rell  16-bit branch
# --------------------------------------------------------------------------

_ALU = {  # the eight accumulator ops share one layout
    "ORA": 0x00, "AND": 0x20, "EOR": 0x40, "ADC": 0x60,
    "STA": 0x80, "LDA": 0xA0, "CMP": 0xC0, "SBC": 0xE0,
}
_ALU_MODES = {
    "indx": 0x01, "sr": 0x03, "dp": 0x05, "indl": 0x07, "imm": 0x09,
    "abs": 0x0D, "long": 0x0F, "indy": 0x11, "ind": 0x12, "sry": 0x13,
    "dpx": 0x15, "indly": 0x17, "absy": 0x19, "absx": 0x1D, "longx": 0x1F,
}

OPCODES = {}
for _m, _base in _ALU.items():
    for _mode, _off in _ALU_MODES.items():
        if _m == "STA" and _mode == "imm":
            continue  # STA #const does not exist; $89 is BIT #const
        OPCODES[(_m, _mode)] = _base + _off

OPCODES.update({
    # shifts and rotates
    ("ASL", "imp"): 0x0A, ("ASL", "dp"): 0x06, ("ASL", "dpx"): 0x16,
    ("ASL", "abs"): 0x0E, ("ASL", "absx"): 0x1E,
    ("LSR", "imp"): 0x4A, ("LSR", "dp"): 0x46, ("LSR", "dpx"): 0x56,
    ("LSR", "abs"): 0x4E, ("LSR", "absx"): 0x5E,
    ("ROL", "imp"): 0x2A, ("ROL", "dp"): 0x26, ("ROL", "dpx"): 0x36,
    ("ROL", "abs"): 0x2E, ("ROL", "absx"): 0x3E,
    ("ROR", "imp"): 0x6A, ("ROR", "dp"): 0x66, ("ROR", "dpx"): 0x76,
    ("ROR", "abs"): 0x6E, ("ROR", "absx"): 0x7E,
    ("INC", "imp"): 0x1A, ("INC", "dp"): 0xE6, ("INC", "dpx"): 0xF6,
    ("INC", "abs"): 0xEE, ("INC", "absx"): 0xFE,
    ("DEC", "imp"): 0x3A, ("DEC", "dp"): 0xC6, ("DEC", "dpx"): 0xD6,
    ("DEC", "abs"): 0xCE, ("DEC", "absx"): 0xDE,
    # index registers
    ("LDX", "imm"): 0xA2, ("LDX", "dp"): 0xA6, ("LDX", "dpy"): 0xB6,
    ("LDX", "abs"): 0xAE, ("LDX", "absy"): 0xBE,
    ("LDY", "imm"): 0xA0, ("LDY", "dp"): 0xA4, ("LDY", "dpx"): 0xB4,
    ("LDY", "abs"): 0xAC, ("LDY", "absx"): 0xBC,
    ("STX", "dp"): 0x86, ("STX", "dpy"): 0x96, ("STX", "abs"): 0x8E,
    ("STY", "dp"): 0x84, ("STY", "dpx"): 0x94, ("STY", "abs"): 0x8C,
    ("STZ", "dp"): 0x64, ("STZ", "dpx"): 0x74, ("STZ", "abs"): 0x9C,
    ("STZ", "absx"): 0x9E,
    ("CPX", "imm"): 0xE0, ("CPX", "dp"): 0xE4, ("CPX", "abs"): 0xEC,
    ("CPY", "imm"): 0xC0, ("CPY", "dp"): 0xC4, ("CPY", "abs"): 0xCC,
    ("BIT", "imm"): 0x89, ("BIT", "dp"): 0x24, ("BIT", "dpx"): 0x34,
    ("BIT", "abs"): 0x2C, ("BIT", "absx"): 0x3C,
    ("TSB", "dp"): 0x04, ("TSB", "abs"): 0x0C,
    ("TRB", "dp"): 0x14, ("TRB", "abs"): 0x1C,
    # flow
    ("BPL", "rel"): 0x10, ("BMI", "rel"): 0x30, ("BVC", "rel"): 0x50,
    ("BVS", "rel"): 0x70, ("BRA", "rel"): 0x80, ("BCC", "rel"): 0x90,
    ("BCS", "rel"): 0xB0, ("BNE", "rel"): 0xD0, ("BEQ", "rel"): 0xF0,
    ("BRL", "rell"): 0x82,
    ("JMP", "abs"): 0x4C, ("JMP", "long"): 0x5C, ("JMP", "absind"): 0x6C,
    ("JMP", "absindx"): 0x7C, ("JMP", "absindl"): 0xDC,
    ("JML", "long"): 0x5C, ("JML", "absindl"): 0xDC,
    ("JSR", "abs"): 0x20, ("JSR", "absindx"): 0xFC,
    ("JSL", "long"): 0x22,
    ("REP", "imm"): 0xC2, ("SEP", "imm"): 0xE2,
    ("PEA", "abs"): 0xF4, ("PEI", "ind"): 0xD4, ("PER", "rell"): 0x62,
    ("MVN", "blk"): 0x54, ("MVP", "blk"): 0x44,
})

_IMPLIED = {
    "CLC": 0x18, "CLD": 0xD8, "CLI": 0x58, "CLV": 0xB8, "DEX": 0xCA,
    "DEY": 0x88, "INX": 0xE8, "INY": 0xC8, "NOP": 0xEA, "PHA": 0x48,
    "PHB": 0x8B, "PHD": 0x0B, "PHK": 0x4B, "PHP": 0x08, "PHX": 0xDA,
    "PHY": 0x5A, "PLA": 0x68, "PLB": 0xAB, "PLD": 0x2B, "PLP": 0x28,
    "PLX": 0xFA, "PLY": 0x7A, "RTI": 0x40, "RTL": 0x6B, "RTS": 0x60,
    "SEC": 0x38, "SED": 0xF8, "SEI": 0x78, "STP": 0xDB, "TAX": 0xAA,
    "TAY": 0xA8, "TCD": 0x5B, "TCS": 0x1B, "TDC": 0x7B, "TSC": 0x3B,
    "TSX": 0xBA, "TXA": 0x8A, "TXS": 0x9A, "TXY": 0x9B, "TYA": 0x98,
    "TYX": 0xBB, "WAI": 0xCB, "XBA": 0xEB, "XCE": 0xFB,
}
for _m, _op in _IMPLIED.items():
    OPCODES[(_m, "imp")] = _op

_BRANCHES = {"BPL", "BMI", "BVC", "BVS", "BRA", "BCC", "BCS", "BNE", "BEQ"}

# asmlib's mnemonic list (shared with Tools/SmbllAlign, which another
# session owns) lacks XCE, which SMB2U's reset path uses. Build the matcher
# from this module's own opcode table instead, so the two cannot drift.
_ALL_MNEMONICS = sorted({m for (m, _mode) in OPCODES}, key=len, reverse=True)
INSTR = re.compile(r"^(%s)(\.[bwl])?\b\s*(.*)$" % "|".join(_ALL_MNEMONICS))

# Operand bytes each mode carries, before the width suffix is considered.
_FIXED_LEN = {
    "imp": 0, "dp": 1, "dpx": 1, "dpy": 1, "abs": 2, "absx": 2, "absy": 2,
    "long": 3, "longx": 3, "ind": 1, "indx": 1, "indy": 1, "indl": 1,
    "indly": 1, "sr": 1, "sry": 1, "absind": 2, "absindx": 2, "absindl": 2,
    "rel": 1, "rell": 2, "blk": 2,
}

# A label reference: whatever it names moves when the code around it moves.
_LABELISH = re.compile(
    r"\b(?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_[0-9A-F]{6}\b"
    r"|\b(?:SMB1|SMBLL|SMAS|SMB2U|SMB3)_[A-Za-z0-9_]+"
    r"|[+\-]{1,}$|^[+\-]+\b|\[.*\]\.")


def _addressing(mnem, width, operand):
    """(mode, operand_expression) for one instruction, or (None, None)."""
    o = operand.strip()
    if not o:
        return "imp", ""
    if mnem in _BRANCHES:
        return "rel", o
    if mnem in ("BRL", "PER"):
        return "rell", o
    if mnem in ("MVN", "MVP"):
        return "blk", o
    if o.startswith("#"):
        return "imm", o[1:]
    m = re.match(r"^\((.*),\s*[sS]\)\s*,\s*[yY]$", o)
    if m:
        return "sry", m.group(1)
    m = re.match(r"^(.*),\s*[sS]$", o)
    if m:
        return "sr", m.group(1)
    m = re.match(r"^\((.*)\)\s*,\s*[yY]$", o)
    if m:
        return "indy", m.group(1)
    m = re.match(r"^\((.*),\s*[xX]\)$", o)
    if m:
        return ("absindx" if mnem in ("JMP", "JSR") else "indx"), m.group(1)
    m = re.match(r"^\((.*)\)$", o)
    if m:
        return ("absind" if mnem == "JMP" else "ind"), m.group(1)
    m = re.match(r"^\[(.*)\]\s*,\s*[yY]$", o)
    if m:
        return "indly", m.group(1)
    m = re.match(r"^\[(.*)\]$", o)
    if m:
        return ("absindl" if mnem in ("JMP", "JML") else "indl"), m.group(1)

    idx = None
    m = re.match(r"^(.*),\s*([xXyY])$", o)
    if m:
        o, idx = m.group(1), m.group(2).lower()
    base = {".b": "dp", ".w": "abs", ".l": "long"}.get(width)
    if base is None:
        return None, None
    if idx:
        mode = {"dp": "dp" + idx, "abs": "abs" + idx, "long": "long" + idx}[base]
    else:
        mode = base
    return mode, o


def _operand_len(mnem, width, mode):
    if mode == "imm":
        if mnem in ("REP", "SEP"):
            return 1
        return {".b": 1, ".w": 2, ".l": 3}.get(width)
    return _FIXED_LEN.get(mode)


def _value(expr, defines):
    """Numeric value of a label-free operand expression, or None.

    `defines` is an asarmath.Defines: textual expansion, then asar's
    left-to-right evaluation (see asarmath.py for why neither Python's
    precedence nor pre-evaluated defines will do).
    """
    e = expr.strip()
    if not e or _LABELISH.search(e):
        return None
    return defines.value(e)


def encode(mnem, width, operand, defines):
    """Signature bytes for one instruction: ints, with None as a wildcard.

    Returns None if the instruction's *length* cannot be determined -- the
    one thing a signature cannot recover from.
    """
    # asar's repeat form: `NOP #2` is two NOPs, not an immediate operand.
    m = re.match(r"^#\s*(\d+)$", operand.strip())
    if m and (mnem, "imp") in OPCODES and (mnem, "imm") not in OPCODES:
        return [OPCODES[(mnem, "imp")]] * int(m.group(1))
    mode, expr = _addressing(mnem, width or "", operand)
    if mode is None:
        return None
    op = OPCODES.get((mnem, mode))
    if op is None:
        return None
    n = _operand_len(mnem, width or "", mode)
    if n is None:
        return None
    if n == 0:
        return [op]
    if mode in ("rel", "rell", "blk"):
        return [op] + [None] * n
    v = _value(expr, defines)
    if v is None:
        return [op] + [None] * n
    return [op] + [(v >> (8 * i)) & 0xFF for i in range(n)]


# --------------------------------------------------------------------------
# Body -> signature
# --------------------------------------------------------------------------

_DATA = re.compile(r"^(db|dw|dl)\s+(.*)$", re.IGNORECASE)
# asar accepts two label forms with no colon, both of which occur here: a
# bare `.Main` sublabel, and a bare run of `-`/`+` -- an anonymous label, which
# is why a separator row of dashes in the listing is *not* a comment.
_LOCAL_LABEL = re.compile(
    r"^(?:(?:[A-Za-z0-9_]+|\.[A-Za-z0-9_]+|[+\-]+)\s*:|\.[A-Za-z0-9_]+\s*$|[+\-]+\s*$)")


def _data_bytes(kind, args, defines):
    size = {"db": 1, "dw": 2, "dl": 3, "dd": 4}[kind.lower()]
    out = []
    for a in (x.strip() for x in re.findall(r'"[^"]*"|[^,]+', args)):
        if not a:
            continue
        if a.startswith('"') and a.endswith('"'):
            # Each character is one table entry of the directive's width:
            # `dw "STORY"` is ten bytes. The values depend on the active
            # `table` file, so they are wildcards here.
            out.extend([None] * (size * (len(a) - 2)))
            continue
        v = _value(a, defines)
        if v is None:
            out.extend([None] * size)
        else:
            out.extend((v >> (8 * i)) & 0xFF for i in range(size))
    return out


def live_map(lines, cond):
    """Per-line liveness for a whole file under one build: a list indexed by
    0-based line number, True where the line is on a taken arm and is not
    itself an if/elseif/else/endif.

    A signature that starts mid-file (at a label rather than at a macro's
    top) cannot track build arms by itself: it would open with an empty
    if-stack and so treat the `else` arm after its label as live. Scanning
    the whole file once and looking lines up avoids that.
    """
    import index as _ix  # local import: index imports this module
    scanner = _ix.Scanner(cond)
    out = []
    for raw in lines:
        text = raw.split(";")[0].strip()
        if text and scanner.directive(text):
            out.append(False)
        else:
            out.append(scanner.live())
    return out


def signature(lines, first, last, cond, defines, want_fixed=10, max_bytes=48,
              live=None):
    """Build a signature from the content starting at line index `first`.

    Returns (sig, first_label_offset, first_label_addr, stopped_on).
    `first_label_offset` is where the first CODE_/DATA_ label falls, in bytes
    from the start -- the number that turns the entry's real address into
    that label's real address.

    `live`, from `live_map`, is required when `first` is not the top of a
    macro body; without it, build arms are tracked from `first` onward.
    """
    # asmlib's Scanner-equivalent, so PAL/Japanese arms inside a body are
    # skipped exactly as the assembler would skip them.
    import index as _ix  # local import: index imports this module
    scanner = _ix.Scanner(cond)

    sig = []
    fixed = 0
    label_off, label_addr = None, None
    stopped = None
    for i in range(first, min(last, len(lines))):
        raw = lines[i]
        text = raw.split(";")[0].strip()
        if not text:
            continue
        if live is not None:
            if not live[i]:
                continue
        else:
            if scanner.directive(text):
                continue
            if not scanner.live():
                continue
        low = text.lower()
        # A macro body ends at `endmacro`, and what follows it in the *file* is
        # whatever macro is defined next -- not what follows in the ROM. The
        # opening `macro` line is the only one a signature may start on.
        if low.startswith("endmacro") or (low.startswith("macro ") and i != first):
            stopped = stopped or "end of macro body"
            break
        if low.startswith(("namespace", "macro ")):
            continue
        if text.startswith("%InsertMacroAtXPosition"):
            continue
        if text.startswith("%"):
            stopped = "macro invocation inside body: %s" % text.split("(")[0]
            break

        m = re.match(r"^(?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_([0-9A-F]{6})\s*:", text)
        if m:
            if label_off is None:
                label_off, label_addr = len(sig), int(m.group(1), 16)
            text = text[m.end():].strip()
        else:
            m = _LOCAL_LABEL.match(text)
            if m:
                text = text[m.end():].strip()
        if not text:
            continue

        b = []
        for stmt in split_statements(text):
            m = _DATA.match(stmt)
            if m:
                b.extend(_data_bytes(m.group(1), m.group(2), defines))
                continue
            m = INSTR.match(stmt)
            one = encode(m.group(1), m.group(2), m.group(3), defines) if m else None
            if one is None:
                stopped = ("unrecognised line: " if not m else "cannot size: ") + stmt[:40]
                break
            b.extend(one)
        if stopped:
            break
        sig.extend(b)
        fixed += sum(1 for x in b if x is not None)
        # Stop once the signature is distinctive AND the first label's offset
        # is known -- the label offset is what makes the shift computable.
        if (fixed >= want_fixed and label_off is not None) or len(sig) >= max_bytes:
            break
    return sig, label_off, label_addr, stopped


def split_statements(text):
    """asar's `:` separator: `db $F0 : dw !RAM_X` is two statements.

    Only a colon with whitespace on both sides separates; `Label:` and
    `CODE_123456:` do not, and a colon inside a quoted string never does.
    """
    out, cur, quote = [], "", False
    i = 0
    while i < len(text):
        ch = text[i]
        if ch == '"':
            quote = not quote
        if (not quote and ch == ":" and 0 < i < len(text) - 1
                and text[i - 1].isspace() and text[i + 1].isspace()):
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
        i += 1
    if cur.strip():
        out.append(cur.strip())
    return out


# --------------------------------------------------------------------------
# ROM search
# --------------------------------------------------------------------------

def lorom_offset(addr):
    bank, off = (addr >> 16) & 0xFF, addr & 0xFFFF
    if off < 0x8000:
        return None
    return (bank & 0x7F) * 0x8000 + (off - 0x8000)


def lorom_addr(offset):
    return ((offset // 0x8000) << 16) | ((offset % 0x8000) + 0x8000)


def find(rom, sig, bank):
    """Every offset in `bank` where `sig` matches, as SNES addresses."""
    start = lorom_offset((bank << 16) | 0x8000)
    if start is None or not sig:
        return []
    end = min(start + 0x8000, len(rom)) - len(sig)
    # Anchor on the first fixed byte to keep this fast in pure Python.
    anchor = next((i for i, b in enumerate(sig) if b is not None), None)
    if anchor is None:
        return []
    want = sig[anchor]
    hits = []
    i = rom.find(bytes([want]), start + anchor)
    while i != -1 and i - anchor <= end:
        base = i - anchor
        if all(b is None or rom[base + k] == b for k, b in enumerate(sig)):
            hits.append(lorom_addr(base))
        i = rom.find(bytes([want]), i + 1)
    return hits
