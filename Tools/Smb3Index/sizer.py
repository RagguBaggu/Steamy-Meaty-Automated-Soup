"""Give every SMB3 label its SMAS (USA) cartridge address.

A fork of Tools/Smb2uIndex/sizer.py. The listing's `CODE_xxxxxx` names are
**SMASW (USA)** addresses -- the later "All-Stars + World" revision the
disassembly is built around -- not SMAS (USA)'s (revision.py measures it:
11,072 of 11,083 SMB3 code-bank labels land on their names under SMASW
(USA)). Wherever the two revisions' build arms differ in size, everything
after the difference slides until a `%FREE_BYTES` pad pulls it back into
line. So a label's name is only its address inside a region that happens to
have shift 0.

Added for SMB3 (none of which SMB2U's listing needed): `incbin "f":6-`
open ranges with HEX bounds, `base X`/`base off` blocks (their labels are
offsets, kept out of the ROM check), `..` second-level sublabels,
`%InsertVersionExclusiveFile`, and sizes for files the checkout lacks --
from the disassembly's own extraction table (assetsizes.py), which also
gives each file's start as a further check, or, for the two SPC music
banks, by walking the upload stream in the ROM.

This module does what asar does, minus emitting bytes: it walks
`ROM_Map_SMAS_U.asm` from the top with the SMAS (USA) build arms, expands
SMB3's macros, sizes every line, and records the program counter at every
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
import assetsizes
import romverify as rv
import game

_LABEL_LINE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*|\.+[A-Za-z0-9_]+|[+\-]+)\s*:\s*(.*)$")
# Colon-less labels asar also accepts: a bare `.Main`, and a bare run of
# dashes/pluses (an anonymous label -- the listing's `-----` separator rows).
# `..Screen00` is a second-level sublabel (SMB3's overworld layout).
_BARE_LABEL = re.compile(r"^(\.+[A-Za-z0-9_]+|[+\-]+)$")
_INVOKE = re.compile(r"^%([A-Za-z0-9_]+)\((.*)\)\s*$")
# `incbin "f":start-end`, where either bound may be missing (`:6-` means
# "from 6 to the end of the file") and the bounds are HEX without a `$`:
# SMB3's overworld layout has `:120-1B0`.
_INCBIN = re.compile(r'^incbin\s+"([^"]+)"\s*(?::\s*([^-\s]*)\s*-\s*(\S*))?\s*$', re.I)
_BASE = re.compile(r"^base\s+(.*)$", re.I)
_DATA = re.compile(r"^(db|dw|dl|dd)\s+(.*)$", re.I)
_ORG = re.compile(r"^org\s+(.*)$", re.I)
_BANKDEF = re.compile(r"^!BANK_([0-9A-Fa-f]{2})$")

_ZERO_SIZE_HEADS = ("namespace", "table", "cleartable", "incsrc", "print",
                    "assert", "warnpc", "reset", "check", "optimize", "lorom",
                    "hirom", "arch", "math", "fillbyte", "pushpc",
                    "pullpc", "freecode", "freedata", "cleartable")


class Unsized(Exception):
    """A line whose size is not known: the PC becomes unknown."""


class Sizer:
    def __init__(self, disasm, defines, adefs, macros, listing_lines, anchors, rom=None):
        self.disasm = disasm
        self.defines = defines        # numeric, for build-arm conditions only
        self.adefs = adefs            # asarmath.Defines, for every value
        self.macros = macros          # the game's macro bodies, from index.scan_definitions
        self.lines = listing_lines
        self.anchors = anchors        # {macro name: ROM-verified entry address}
        self.rom = rom                # for SPC upload streams only (see _extern_size)
        self.assets = assetsizes.AssetTable(disasm, game.GAME + "_")
        self.labels = {}              # full label name -> address
        self.label_lines = {}         # full label name -> listing line number
        self.offset_labels = set()    # labels inside a `base` block: not ROM addresses
        self.anchor_checks = []       # (macro, sized pc, rom pc)
        self.extern_checks = []       # (incbin path, sized pc, asset-table start)
        self.extern_sized = []        # (where, path, size, how) for every missing file sized
        self.gaps = []                # (where, why) each time the PC was lost
        self.entry_pcs = {}           # macro -> sized PC at its placement (None if lost)
        self.pc = None
        self.base_real = None         # inside `base X`: the real PC it was entered at
        self.base_start = None        # ... and X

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

    def _bound(self, text):
        """An incbin range bound. Bare digits are HEX (asar's rule for this
        syntax -- `:120-1B0`); anything else is an expression."""
        if text is None or text == "":
            return None
        if re.match(r"^[0-9A-Fa-f]+$", text):
            return int(text, 16)
        v = self._eval_addr(text)
        if v is None:
            raise Unsized("unevaluable incbin bound %s" % text)
        return v

    def _incbin_size(self, rel, start, end, base_dir, where):
        s, e = self._bound(start), self._bound(end)
        if s is not None and e is not None:
            return e - s
        path = os.path.normpath(os.path.join(base_dir, rel))
        if os.path.isfile(path):
            size = os.path.getsize(path)
        else:
            size = self._extern_size(rel, where)
        return size - (s or 0)

    def _extern_size(self, rel, where):
        """Size a file the checkout does not have. Two sources, both
        recorded so the report can say which labels rest on which:

        * the disassembly's own extraction table (assetsizes.py), which
          also says where the file starts -- if the PC is known it must
          agree (a test of the sizer); if it is lost, this re-anchors it;
        * an SPC upload stream (`SPC700/...MusicBank.bin`), measured in the
          cartridge by walking its block headers to the zero-size
          terminator -- the same walk Source/Assets/RomImporter does.
        """
        hit = self.assets.lookup(rel)
        if hit is not None:
            start, size = hit
            if self.pc is not None and self.base_real is None:
                self.extern_checks.append((rel, self.pc, start))
            elif self.base_real is None:
                self.pc = start
            self.extern_sized.append((where, rel, size, "asset table"))
            return size
        if rel.replace("\\", "/").startswith("SPC700/") and self.rom is not None \
                and self.pc is not None:
            off = rv.lorom_offset(self.pc)
            i = off
            while off is not None and i + 4 <= len(self.rom) and i - off < 0x10000:
                n = self.rom[i] | (self.rom[i + 1] << 8)
                i += 4
                if n == 0:
                    self.extern_sized.append((where, rel, i - off, "SPC stream in ROM"))
                    return i - off
                i += n
            raise Unsized('incbin "%s": no SPC upload terminator in the ROM' % rel)
        raise Unsized('incbin "%s" (file not in the checkout)' % rel)

    # ---- the walk --------------------------------------------------------

    def walk(self, lines, first, last, params, base_dir, where, record, parent=None, namespace=None):
        """Size lines[first-1 : last-1] (1-based, `last` exclusive)."""
        scanner = _Scanner(self.defines)
        chain = [parent] if parent else []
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
                if not name.startswith(("+", "-")):
                    # asar's naming: `.x` hangs off the last top-level label,
                    # `..y` off the last `.x` -- Main_World1_Screen00.
                    depth = len(name) - len(name.lstrip("."))
                    bare = name[depth:]
                    if depth == 0:
                        full = "%s_%s" % (namespace, bare) if namespace and not re.match(
                            r"^(" + game.ADDR_PREFIXES + "|" + game.GAME + ")_", bare) else bare
                        chain = [full]
                    else:
                        chain = chain[:depth] + [bare]
                        full = "_".join(c for c in chain if c)
                    parent = chain[0] if chain else parent
                    if record and self.pc is not None:
                        self.labels.setdefault(full, self.pc)
                        self.label_lines.setdefault(full, (where, no))
                        if self.base_start is not None:
                            self.offset_labels.add(full)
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

        m = _BASE.match(text)
        if m:
            # `base X` gives the labels after it logical addresses (X
            # onward) while the bytes keep going where they were; `base off`
            # returns to the real PC plus whatever was emitted. SMB3's
            # roll-call sprite tables use `base $000000` so their labels are
            # offsets. Labels recorded in between go to offset_labels, which
            # keeps them out of the ROM check.
            arg = m.group(1).strip()
            if arg.lower() == "off":
                if self.base_start is None:
                    return
                if self.pc is not None and self.base_real is not None:
                    self.pc = self.base_real + (self.pc - self.base_start)
                else:
                    self._lose("%s:%d" % (where, no), "base off after an unknown size")
                self.base_real = self.base_start = None
            else:
                x = self._eval_addr(arg)
                if x is None:
                    raise Unsized("base %s" % arg)
                self.base_real, self.base_start = self.pc, x
                self.pc = x
            return

        m = _INCBIN.match(text)
        if m:
            size = self._incbin_size(m.group(1), m.group(2), m.group(3), base_dir,
                                     "%s:%d" % (where, no))
            if self.pc is not None:
                self.pc += size
            return

        if self.pc is None:
            return  # nothing to size against until an anchor

        m = _DATA.match(text)
        if m:
            self.pc += self._data_size(m.group(1), m.group(2))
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
        if name == "InsertVersionExclusiveFile":
            # Global_Macros.asm: `<Command> "<Path><ROMID>"<Size>` -- pastes
            # a file name together from the build's own ROM ID.
            cmd, path, romid = argv[0], argv[1], argv[2]
            size = argv[3] if len(argv) > 3 else ""
            return self._line('%s "%s%s"%s' % (cmd, path, romid, size), no, {},
                              base_dir, where, record)
        if name == "SetDuplicateOrNullPointer":
            a = self._eval_addr(argv[0])
            if record and a is not None:
                self.labels.setdefault(argv[1], a)
                self.label_lines.setdefault(argv[1], (where, no))
            return

        body = self.macros.get(name)
        if body is None or body["end_line"] is None:
            raise Unsized("macro not in %s's listing: %%%s" % (game.GAME, name))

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
        self.entry_pcs.setdefault(name, self.pc)

        pnames = body["params"]
        params = {p: (argv[i] if i < len(argv) else "") for i, p in enumerate(pnames)}
        self.walk(self.lines, body["def_line"] + 1, body["end_line"], params,
                  os.path.join(self.disasm, game.GAME), game.LISTING,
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


def run(disasm, defines, adefs, macros, listing_lines, anchors, rom=None):
    rommap = os.path.join(disasm, "SMAS", "RomMap", "ROM_Map_SMAS_U.asm")
    rm_lines = asmlib._read(rommap)
    s = Sizer(disasm, defines, adefs, macros, listing_lines, anchors, rom)
    # The ROM map's own lines are not recorded as labels (they belong to
    # every game); this game's are recorded as its macros are expanded.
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
        if where != game.LISTING or no is None or name in sizer.offset_labels:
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
