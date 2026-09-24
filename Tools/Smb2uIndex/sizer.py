"""Give every SMB2U label its SMAS (USA) cartridge address.

The listing's `CODE_xxxxxx` names are **SMASW (USA)** addresses -- the later
"All-Stars + World" revision, which the disassembly is built around -- not
SMAS (USA)'s. Wherever the two revisions' build arms differ in size (SMAS
(USA) lacks SMASW's reset-path changes, its level-entry pause delay, an
extra `BufferSpriteListData` call, ...), everything after the difference
slides, until a `%FREE_BYTES` pad or an explicit `org` pulls it back into
line. So a label's name is only its address inside a region that happens to
have shift 0.

This module does what asar does, minus emitting bytes: it walks
`ROM_Map_SMAS_U.asm` from the top with the SMAS (USA) build arms, expands
SMB2U's macros, sizes every line, and records the program counter at every
label. Three things keep it honest:

* **It never guesses a size.** A line it cannot size (a placeholder
  graphics `incbin`, another game's macro) makes the PC *unknown*; labels
  are not recorded until the next absolute anchor -- `%BANK_START`, a
  literal `org`/placement address, or a routine whose entry was matched in
  the ROM by `romverify` -- re-establishes it.
* **Every anchor it passes with a known PC is a test.** If the sized PC at
  a ROM-verified routine disagrees with where that routine was found in the
  cartridge, the sizer is wrong, and it says so.
* **Every label can be checked against the ROM** (`check_labels`): the
  instruction the listing puts after a label must be the bytes at the
  label's computed address.
"""

import os
import re

import asmlib
import romverify as rv

_LABEL_LINE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*|\.[A-Za-z0-9_]+|[+\-]+)\s*:\s*(.*)$")
# Colon-less labels asar also accepts: a bare `.Main`, and a bare run of
# dashes/pluses (an anonymous label -- the listing's `-----` separator rows).
_BARE_LABEL = re.compile(r"^(\.[A-Za-z0-9_]+|[+\-]+)$")
_INVOKE = re.compile(r"^%([A-Za-z0-9_]+)\((.*)\)\s*$")
_INCBIN = re.compile(r'^incbin\s+"([^"]+)"\s*(?::\s*(\S+)\s*-\s*(\S+))?\s*$', re.I)
_DATA = re.compile(r"^(db|dw|dl|dd)\s+(.*)$", re.I)
_ORG = re.compile(r"^org\s+(.*)$", re.I)
_BANKDEF = re.compile(r"^!BANK_([0-9A-Fa-f]{2})$")

_ZERO_SIZE_HEADS = ("namespace", "table", "cleartable", "incsrc", "print",
                    "assert", "warnpc", "reset", "check", "optimize", "lorom",
                    "hirom", "arch", "math", "fillbyte", "base off", "pushpc",
                    "pullpc", "freecode", "freedata", "cleartable")


class Unsized(Exception):
    """A line whose size is not known: the PC becomes unknown."""


class Sizer:
    def __init__(self, disasm, defines, adefs, macros, listing_lines, anchors):
        self.disasm = disasm
        self.defines = defines        # numeric, for build-arm conditions only
        self.adefs = adefs            # asarmath.Defines, for every value
        self.macros = macros          # SMB2U's macro bodies, from index.scan_definitions
        self.lines = listing_lines
        self.anchors = anchors        # {macro name: ROM-verified entry address}
        self.labels = {}              # full label name -> address
        self.label_lines = {}         # full label name -> listing line number
        self.anchor_checks = []       # (macro, sized pc, rom pc)
        self.gaps = []                # (where, why) each time the PC was lost
        self.pc = None

    # ---- helpers ---------------------------------------------------------

    def _lose(self, where, why):
        if self.pc is not None:
            self.gaps.append((where, why))
        self.pc = None

    def _eval_addr(self, text):
        t = text.strip()
        m = _BANKDEF.match(t)
        if m:
            return int(m.group(1), 16)
        return self.adefs.value(t)

    def _data_size(self, kind, args):
        width = {"db": 1, "dw": 2, "dl": 3, "dd": 4}[kind.lower()]
        n = 0
        # Split on commas outside quotes.
        for part in re.findall(r'"[^"]*"|[^,]+', args):
            p = part.strip()
            if not p:
                continue
            if p.startswith('"') and p.endswith('"'):
                # One table entry per character, each the directive's width:
                # `dw "STORY"` is ten bytes, not five.
                n += width * (len(p) - 2)
            else:
                n += width
        return n

    def _incbin_size(self, rel, start, end, base_dir):
        if start is not None and end is not None:
            s, e = self._eval_addr(start), self._eval_addr(end)
            if s is not None and e is not None:
                return e - s
        path = os.path.normpath(os.path.join(base_dir, rel))
        if not os.path.isfile(path):
            raise Unsized('incbin "%s" (file not in the checkout)' % rel)
        size = os.path.getsize(path)
        if start is not None:
            s = self._eval_addr(start)
            if s is None:
                raise Unsized('incbin "%s" with an unevaluable range' % rel)
            size -= s
        return size

    # ---- the walk --------------------------------------------------------

    def walk(self, lines, first, last, params, base_dir, where, record, parent=None, namespace=None):
        """Size lines[first-1 : last-1] (1-based, `last` exclusive)."""
        scanner = _Scanner(self.defines)
        for no in range(first, last):
            raw = lines[no - 1]
            text = raw.split(";")[0].strip()
            if not text:
                continue
            for k, v in params.items():
                text = text.replace("<%s>" % k, v)
            if scanner.directive(text):
                continue
            if not scanner.live():
                continue

            low = text.lower()
            if low.startswith(("macro ", "endmacro")):
                # A macro *definition* nested at this level emits nothing.
                continue
            if low.startswith("namespace"):
                ns = text.split(None, 1)[1].strip() if len(text.split()) > 1 else "off"
                namespace = None if ns.lower() == "off" else ns
                continue
            if low.startswith(_ZERO_SIZE_HEADS):
                continue

            m = _LABEL_LINE.match(text) or (
                _BARE_LABEL.match(text) and re.match(r"^(.*)()$", text))
            if m and not text.startswith("%"):
                name, rest = m.group(1), m.group(2).strip()
                if record and self.pc is not None and not name.startswith(("+", "-")):
                    if name.startswith("."):
                        full = "%s_%s" % (parent, name[1:]) if parent else name[1:]
                    else:
                        full = "%s_%s" % (namespace, name) if namespace and not re.match(
                            r"^(CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER|SMB2U)_", name) else name
                        parent = full
                    self.labels.setdefault(full, self.pc)
                    self.label_lines.setdefault(full, (where, no))
                elif not name.startswith((".", "+", "-")):
                    parent = name
                text = rest
                if not text:
                    continue

            try:
                for stmt in rv.split_statements(text):
                    self._line(stmt, no, params, base_dir, where, record)
            except Unsized as exc:
                self._lose("%s:%d" % (where, no), str(exc))

    def _line(self, text, no, params, base_dir, where, record):
        m = _INVOKE.match(text)
        if m:
            return self._invoke(m.group(1), m.group(2), no, base_dir, where, record)

        m = _ORG.match(text)
        if m:
            a = self._eval_addr(m.group(1))
            if a is None:
                raise Unsized("org %s" % m.group(1))
            self.pc = a
            return

        if self.pc is None:
            return  # nothing to size against until an anchor

        m = _DATA.match(text)
        if m:
            self.pc += self._data_size(m.group(1), m.group(2))
            return
        m = _INCBIN.match(text)
        if m:
            self.pc += self._incbin_size(m.group(1), m.group(2), m.group(3), base_dir)
            return
        if low_start(text, "fill "):
            n = self._eval_addr(text.split(None, 1)[1])
            if n is None:
                raise Unsized(text)
            self.pc += n
            return
        if low_start(text, "skip "):
            n = self._eval_addr(text.split(None, 1)[1])
            if n is None:
                raise Unsized(text)
            self.pc += n
            return

        m = rv.INSTR.match(text)
        if m:
            b = rv.encode(m.group(1), m.group(2), m.group(3), self.adefs)
            if b is None:
                raise Unsized("cannot size instruction: %s" % text[:50])
            self.pc += len(b)
            return
        raise Unsized("unrecognised: %s" % text[:50])

    def _invoke(self, name, args, no, base_dir, where, record):
        argv = [a.strip() for a in _split_args(args)]

        if name == "BANK_START":
            bank = self._eval_addr(argv[0])
            if bank is None:
                raise Unsized("BANK_START(%s)" % argv[0])
            self.pc = (bank << 16) | 0x8000   # LoROM: every bank opens at $8000
            return
        if name == "BANK_END":
            return
        if name == "InsertMacroAtXPosition":
            if argv[0] != "NULLROM":
                a = self._eval_addr(argv[0])
                if a is None:
                    raise Unsized("InsertMacroAtXPosition(%s)" % argv[0])
                self.pc = a
            return
        if name == "FREE_BYTES":
            if argv[0] != "NULLROM":
                a = self._eval_addr(argv[0])
                if a is None:
                    raise Unsized("FREE_BYTES at %s" % argv[0])
                self.pc = a
            n = self._eval_addr(argv[1])
            if n is None:
                raise Unsized("FREE_BYTES size %s" % argv[1])
            if self.pc is not None:
                self.pc += n
            return
        if name == "SetDuplicateOrNullPointer":
            a = self._eval_addr(argv[0])
            if record and a is not None:
                self.labels.setdefault(argv[1], a)
                self.label_lines.setdefault(argv[1], (where, no))
            return

        body = self.macros.get(name)
        if body is None or body["end_line"] is None:
            raise Unsized("macro not in SMB2U's listing: %%%s" % name)

        # Re-anchor on the cartridge itself. A NULLROM placement whose entry
        # romverify matched in the ROM is ground truth; if the PC arrived here
        # known, the two must agree -- that comparison is the sizer's test.
        rom_entry = self.anchors.get(name)
        literal = self._eval_addr(argv[0]) if argv and argv[0] != "NULLROM" else None
        if literal is not None:
            self.pc = literal
        if rom_entry is not None:
            if self.pc is not None:
                self.anchor_checks.append((name, self.pc, rom_entry))
            self.pc = rom_entry

        pnames = body["params"]
        params = {p: (argv[i] if i < len(argv) else "") for i, p in enumerate(pnames)}
        self.walk(self.lines, body["def_line"] + 1, body["end_line"], params,
                  os.path.join(self.disasm, "SMB2U"), "Routine_Macros_SMB2U.asm",
                  record=True)


def low_start(text, head):
    return text.lower().startswith(head)


def _split_args(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    out.append(cur)
    return out


class _Scanner:
    """Build-arm tracking; see index.Scanner (duplicated to avoid a cycle)."""

    def __init__(self, defines):
        import index
        self._inner = index.Scanner(asmlib.CondEval(defines, index.ROM_SMAS_U))

    def directive(self, s):
        return self._inner.directive(s)

    def live(self):
        return self._inner.live()


def run(disasm, defines, adefs, macros, listing_lines, anchors):
    rommap = os.path.join(disasm, "SMAS", "RomMap", "ROM_Map_SMAS_U.asm")
    rm_lines = asmlib._read(rommap)
    s = Sizer(disasm, defines, adefs, macros, listing_lines, anchors)
    # The ROM map's own lines are not recorded as labels (they belong to
    # every game); SMB2U's are recorded as its macros are expanded.
    s.walk(rm_lines, 1, len(rm_lines) + 1, {}, os.path.dirname(rommap),
           "ROM_Map_SMAS_U.asm", record=False)
    return s


def check_labels(sizer, rom, want_fixed=6):
    """Check every recorded label against the cartridge's bytes.

    Builds a signature from the lines after each label and tests it *at the
    label's computed address* -- not a search, a single comparison. Returns
    (passed, failed, unsignable) with the failures listed.
    """
    import index
    lines = sizer.lines
    cond = asmlib.CondEval(sizer.defines, index.ROM_SMAS_U)
    live = rv.live_map(lines, cond)
    passed, failed, skipped = 0, [], 0
    for name, addr in sorted(sizer.labels.items(), key=lambda kv: kv[1]):
        where, no = sizer.label_lines.get(name, (None, None))
        if where != "Routine_Macros_SMB2U.asm" or no is None:
            skipped += 1
            continue
        # Signature from the label's own line onward (its label is stripped).
        sig, _lo, _la, _stop = rv.signature(lines, no - 1, no + 40, cond,
                                            sizer.adefs, want_fixed=want_fixed,
                                            max_bytes=24, live=live)
        if sum(1 for b in sig if b is not None) < want_fixed:
            skipped += 1
            continue
        off = rv.lorom_offset(addr)
        if off is None or off + len(sig) > len(rom):
            failed.append((name, addr, "outside the ROM"))
            continue
        if all(b is None or rom[off + i] == b for i, b in enumerate(sig)):
            passed += 1
        else:
            failed.append((name, addr, "bytes differ"))
    return passed, failed, skipped
