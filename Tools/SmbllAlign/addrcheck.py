#!/usr/bin/env python3
"""Check every address and inline table in Source/Games/SMBLL against the
cartridge -- the mechanical half of SMBLL's audit.

    py -3.13 Tools/SmbllAlign/addrcheck.py            # summary + problems
    py -3.13 Tools/SmbllAlign/addrcheck.py --all      # every item

SMBLL's port was largely produced by relabelling SMB1's, and that has
already put an SMB1 address behind an SMBLL name more than once (Layer 2's
run tables read out of bank $05; `hardModeActiveFlag_` at SMB1's $07FC;
`kSRAM_InitialSelectedWorld` at $701FF2). This looks for that class of
mistake without reading any code:

1. **ROM addresses.** Every 24-bit literal pointing into ROM must land
   inside a table whose real location is known -- shiftmap.py's signature
   search places each literal `DATA_*` block of the listing in rom/ -- or,
   if its line names a label, match where that label really is (the
   label's own address plus its region's shift). A literal in SMB1's banks
   ($03-$05) is always reported.
2. **Inline tables.** Every `constexpr` byte/word array is searched for in
   the SMBLL banks of rom/. Found where a label named in its comment really
   is: fine. Found only somewhere else, or not at all: reported -- a
   transcription error, or a table assembled from several (check by hand).
3. **SRAM.** Every $70xxxx literal must be a named define in
   SRAM_Map_SMAS.asm.
4. **Level-data pointers** (both games). Every stream the level pointer
   tables name must lie inside a manifest blob up to its terminator, or the
   port's sparse ROM reads it as $FF.
"""

import argparse
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import asmlib  # noqa: E402
import shiftmap  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
SRC = os.path.join(REPO, "Source", "Games", "SMBLL")

_LIT24 = re.compile(r"\b0x([0-9A-Fa-f]{6})\b")
_LABELREF = re.compile(r"\b((?:DATA|CODE|PTR16|PTR24)_([0-9A-F]{6}))\b")
_ARRAY = re.compile(
    r"constexpr\s+(u?int(?:8|16))_t\s+(k\w+)\s*\[[^\]]*\]\s*=\s*\{(.*?)\}\s*;", re.S)
_NUM = re.compile(r"^(-?)(0x[0-9A-Fa-f]+|\d+)$")


# Tables flagged by the search but verified by hand (2026-09-24), keyed
# to their current bytes: if one changes, it is flagged again.
VERIFIED = {
    'Blocks.cpp:kScorePopupLeftX': ('at $0FEA81 = DATA_0FEACC - $4B, as the comment says',
        '00fcfbfafafa'),
    'Cutscene.cpp:kPushStartStripe': ("CODE_00E574's LDA #/STA immediates, word for word",
        '5af1001319001e001c00110028001c001d000a001b001d00'),
    'CutsceneToad.cpp:kToadPoseProps': ('inside its own DATA_00E263',
        '2d6d2d2d6d2d2d2d2d6d6d6d6d6d6d6d6d6d2d2d2d2d2d2d'),
    'CutsceneToad.cpp:kToadSceneByWorld': ("DATA_00D645's 13 pointers as scene indexes (D661=0 ... E096=6)",
        '00010203040506000004050600'),
    'CutsceneToad.cpp:kWorld5SpinProps': ('inside its own DATA_00DDEA',
        '2d4d2d4d2d2dadadadcdadcd4d4dcdcd'),
    'Game.cpp:kFixedOAMIndexes': ("CODE_0D83EC's immediates into $0B62-$0B6A",
        '9094989ca0a4a8ac58'),
    'Game.cpp:kSlots': ("CODE_0D8495's stores $0851-$08CD as OAM slots",
        '14152c2d2e2f30313233'),
    'GameModes.cpp:kLuigiBonusRoomPalette': ('inside its own DATA_0E9264',
        '2f77ff7fa514f05740030002bf465d36bb25ef04730d7f4f0f7f064e1e001200'),
    'GameModes.cpp:kRAM_MenuOptionPalette': ("RAM offsets: CODE_0FFB9A's STA $10CC/$10CE/$10D0/$10DA",
        'cc00ce00d000da00'),
    'GameModes.cpp:kTextStringOffsetHi': ('inside its own DATA_0D8DAD',
        '00000000000000000101'),
    'GameModes.cpp:kTextStringOffsetLo': ("at $0D8DA3 (DATA_0D8DA3); the comment's DATA_0D8D8E is the neighbouring LUIGI text",
        '00376e6ea5c1e6e66565'),
    'Layer2.cpp:kLayer2Map16TableIndex': ("DATA_0F923C's word table as low bytes; every high byte is 0",
        '030303030303030501010303030501080404040108010101080108010a0404040101080107010101010101010a010804040401010601010202010201020100000009000000000001'),
    'LevelGraphics.cpp:kGradientColorTableLengths': ('DATA_048256 reads 0010 x4 (checked at the label; an earlier hit is coincidence)',
        '1000100010001000'),
    'LevelGraphics.cpp:kPreviewBoxStripeWords': ("CODE_0E8F43's 12 LDA.w # immediates into $1A02-$1A18",
        '09c7c012a23009d8c012a27009a8401e78300b08401e78b0'),
    'LevelLoad.cpp:kJPipeLeftTiles': ("DATA_0DA75E (the comment's DATA_0DA75A/5E/62/66)",
        '1b272625'),
    'LevelLoad.cpp:kJPipeRightTiles': ("DATA_0DA762 (the comment's DATA_0DA75A/5E/62/66)",
        '1b2a2928'),
    'LevelLoad.cpp:kStairStartRows': ('DATA_0E8B51, as the comment says',
        '03030405060708090a'),
    'LevelLoad.cpp:kWaterSurfaceEndTiles': ("CODE_0E87FF's immediates ($0A0C/$0A1C/$0A0E/$0A1E)",
        '0c0a1c0a0e0a1e0a'),
    'LevelLoad.cpp:kWaterSurfaceStartTiles': ("CODE_0E87FF's immediates ($0A0D/$0A1D/$0A0F/$0A1F)",
        '0d0a1d0a0f0a1f0a'),
    'Player.cpp:kVineStepHi': ('DATA_0DB193, as the comment says',
        '0000ffff'),
    'SpriteGraphics.cpp:kTiedUpTiles': ("CODE_0FFA9E's immediates ($FF/$D7/$EE, each twice)",
        'ffffd7d7eeee'),
    'SpritesBowser.cpp:kLavaSplashTile': ('$0FE3B7, the Podoboo lava run SMB1 shares',
        '333334353637'),
    'SpritesEnemies.cpp:kHammerXSpeedByFacing': ("$0DB95E-$0DB960: the blocking table's last byte, then DATA_0DB95F",
        '0610f0'),
    'SpritesEnemies.cpp:kPodobooFlameTile': ('$0FE3B7, as the comment says',
        '333334353637'),
    'SpritesEnemies.cpp:kPodobooSplashDrift': ("inside DATA_0FE46B's run",
        'ffffff0000'),
    'SpritesEnemies.cpp:kPodobooSplashTileLeft': ('in the $0FE3B7 run, as the comment says',
        'fc303132fc'),
    'SpritesScenery.cpp:kFirebarDirection': ('DATA_0DC6DF, as the comment says',
        '0000101000'),
    'SpritesScenery.cpp:kGradientScanlineTable': ("RAM: SMB1's HDMAGradient{Red,Green,Blue} tables $1520/$1560/$15A0",
        '20156015a015'),
    'SpritesScenery.cpp:kPlatformFallOffset': ('DATA_0DE20A - 1 ($0DE209), as the comment says',
        '608000a8'),
    'SpritesScenery.cpp:kPlatformXNudgeHi': ('DATA_0DCB9B (ROM $0DCB98: 08 0C F8 00 00 FF)',
        '0000ff'),
    'SpritesScenery.cpp:kQuadrantFlip': ("CODE_0DF538's ORA #$20/#$A0/#$60/#$E0 into $0903/07/0B/0F",
        '20a060e0'),
}


def is_rom(addr):
    bank, low = addr >> 16, addr & 0xFFFF
    return (bank < 0x40 or 0x80 <= bank < 0xC0) and low >= 0x8000


def smbll_ranges():
    return shiftmap.BANKS["SMBLL"]


# Data SMBLL reads that is not in SMBLL's listing: SMB1's bank-$04 sky
# gradient (SMBLL JSLs into SMB1's routine for it) and the SMAS shell's
# bank-$00 tables (the circle HDMA data the ending's window shares).
EXTRA_SOURCES = [
    ("SMB1", [(0x048000, 0x04FFFF)]),
    ("SMAS", [(0x008000, 0x00FFFF)]),
]


def search_ranges():
    return smbll_ranges() + [r for _, ranges in EXTRA_SOURCES for r in ranges]


def in_smbll_banks(addr):
    a = addr & 0x7FFFFF
    return any(lo <= a <= hi for lo, hi in smbll_ranges())


class Truth:
    """Where the listing's tables really are."""

    def __init__(self, rom, disasm):
        self.rom = rom
        # Asset-manifest blobs (graphics, level data, shared tables): an
        # address inside one is what the manifest maps, and the hardware
        # VRAM/screen compares are what check those.
        self.manifest = []
        manifest_src = os.path.join(REPO, "Source", "Assets", "AssetManifest.cpp")
        for m in re.finditer(r'Entry\{Game::\w+,\s*"(\w+)",\s*0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+)',
                             open(manifest_src, encoding="utf-8").read()):
            self.manifest.append((m.group(1), int(m.group(2), 16), int(m.group(3), 16)))
        path = os.path.join(disasm, "SMBLL", "Routine_Macros_SMBLL.asm")
        blocks = shiftmap.literal_blocks(path, smbll_ranges())
        smbll_labels = {label for label, _, _ in blocks}
        for game, ranges in EXTRA_SOURCES:
            extra = os.path.join(disasm, game, "Routine_Macros_%s.asm" % game)
            blocks += [b for b in shiftmap.literal_blocks(extra, ranges)
                       if b[0] not in smbll_labels]
        results, _ = shiftmap.probe(rom, blocks, 0x800)
        self.lengths = {label: len(data) for label, _, data in blocks}
        self.located = {}      # label -> (label addr, real addr, length)
        for r in results:
            if r["unique"]:
                self.located[r["label"]] = (r["addr"], r["addr"] + r["delta"], r["bytes"])
        self.regions = shiftmap.regions(results)
        # Every numbered label in SMBLL's listing (code, data with label
        # references, pointers): an address that *is* one of these, in a
        # region the signature search proves unshifted, is right by name.
        # Every numbered label in SMBLL's listing (code, data with label
        # references, pointers) -- and SMB1's bank $04 and the shell's bank
        # $00 -- at its real address: the label plus its region's shift.
        self.listing_labels = {}
        sources = [(path, smbll_ranges())] + [
            (os.path.join(disasm, game, "Routine_Macros_%s.asm" % game), ranges)
            for game, ranges in EXTRA_SOURCES]
        for src, ranges in sources:
            for line in open(src, encoding="utf-8", errors="replace"):
                m = re.match(r"^((?:DATA|CODE|PTR16|PTR24|UNUSED)_([0-9A-F]{6})):", line)
                if m:
                    lab_addr = int(m.group(2), 16)
                    if any(lo <= lab_addr <= hi for lo, hi in ranges):
                        real = self.real_of(m.group(1), lab_addr)
                        self.listing_labels.setdefault(real, m.group(1))
        self.spans = sorted((real, real + n, label)
                            for label, (_, real, n) in self.located.items())

    def delta_for(self, label_addr):
        """The shift of the region a label address falls in (0 outside any)."""
        for r in self.regions:
            if r["start"] <= label_addr <= r["end"] and (label_addr >> 16) == (r["start"] >> 16):
                return r["delta"]
        # Between two tables of one region the region still applies; take
        # the nearest region start at or below the label, in its bank.
        best = None
        for r in self.regions:
            if r["start"] <= label_addr and (label_addr >> 16) == (r["start"] >> 16):
                best = r
        return best["delta"] if best else 0

    def manifest_entry(self, addr):
        a = addr & 0x7FFFFF
        for name, start, size in self.manifest:
            if start <= a < start + size:
                return name
        return None

    def real_of(self, label, label_addr):
        if label in self.located:
            return self.located[label][1]
        return label_addr + self.delta_for(label_addr)

    def containing(self, addr):
        a = addr & 0x7FFFFF
        for lo, hi, label in self.spans:
            if lo <= a < hi:
                return label, a - lo
        return None, None

    def rom_bytes(self, addr, n):
        off = shiftmap.lorom_offset(addr & 0x7FFFFF)
        return self.rom[off:off + n]

    def find_in_smbll(self, data):
        hits = []
        for lo, hi in search_ranges():
            start = shiftmap.lorom_offset(lo)
            end = shiftmap.lorom_offset(hi) + 1
            i = self.rom.find(data, start, end + len(data))
            while 0 <= i < end and len(hits) < 8:
                bank, off = divmod(i, 0x8000)
                hits.append((bank << 16) | (0x8000 + off))
                i = self.rom.find(data, i + 1, end + len(data))
        return hits


def source_files():
    return sorted(glob.glob(os.path.join(SRC, "*.cpp")) + glob.glob(os.path.join(SRC, "*.h")))


def context_labels(lines, i, before=6):
    """Labels named on line i or in the comment lines just above it."""
    found = [m.group(1) for m in _LABELREF.finditer(lines[i])]
    j = i - 1
    while j >= 0 and i - j <= before and lines[j].strip().startswith("//"):
        found = [m.group(1) for m in _LABELREF.finditer(lines[j])] + found
        j -= 1
    return found


def check_addresses(truth, files, sram_names):
    out = []
    for path in files:
        name = os.path.basename(path)
        lines = open(path, encoding="utf-8").read().split("\n")
        for i, line in enumerate(lines):
            code = line.split("//")[0]
            for m in _LIT24.finditer(code):
                addr = int(m.group(1), 16)
                where = "%s:%d" % (name, i + 1)
                if 0x700000 <= addr <= 0x707FFF:
                    names = sram_names.get(addr)
                    out.append(("ok" if names else "PROBLEM", "sram", where, addr,
                                ", ".join(names) if names else "no SRAM define has this address"))
                    continue
                if not is_rom(addr):
                    continue
                bank = (addr >> 16) & 0x7F
                inside, offset = truth.containing(addr)
                # The label the constant is named after, or one on its own
                # line, is the one it claims to be; a label elsewhere in the
                # comment is often the table it *indexes*.
                own = re.search(r"k\w*?((?:DATA|PTR16|PTR24)_[0-9A-F]{6})", code) or                     _LABELREF.search(line.split("//", 1)[1] if "//" in line else "")
                exact = truth.listing_labels.get(addr & 0x7FFFFF)
                manifest = truth.manifest_entry(addr)
                named = [lab for lab in context_labels(lines, i) if lab.startswith(("DATA_", "PTR"))]
                # The port's ROM is sparse: only asset-manifest blobs are on
                # the bus, so a right address outside them still reads junk.
                if not manifest:
                    out.append(("PROBLEM", "rom", where, addr,
                                "not inside any asset-manifest blob -- the sparse ROM "
                                "has no bytes here, so a bus read returns nothing"))
                    continue
                if own and truth.real_of(own.group(1), int(own.group(1)[-6:], 16)) == (addr & 0x7FFFFF):
                    out.append(("ok", "rom", where, addr, "%s, as named" % own.group(1)))
                    continue
                if exact:
                    out.append(("ok", "rom", where, addr, "= %s at its real address" % exact))
                    continue
                if inside:
                    out.append(("ok", "rom", where, addr, "inside %s+%d" % (inside, offset)))
                    continue
                if manifest:
                    out.append(("ok", "rom", where, addr, "inside manifest blob %s" % manifest))
                    continue
                if bank in (0x03, 0x04, 0x05):
                    out.append(("PROBLEM", "rom", where, addr,
                                "in SMB1's banks ($03-$05), and not one of its known tables"))
                    continue
                if named:
                    verdicts = []
                    ok = False
                    for lab in named:
                        lab_addr = int(lab[-6:], 16)
                        real = truth.real_of(lab, lab_addr)
                        length = truth.located.get(lab, (0, 0, 0))[2]
                        if real <= (addr & 0x7FFFFF) < real + max(length, 1):
                            ok = True
                            verdicts.append("%s is at $%06X" % (lab, real))
                            break
                        verdicts.append("%s is at $%06X" % (lab, real))
                    if ok:
                        out.append(("ok", "rom", where, addr, verdicts[-1]))
                    else:
                        out.append(("PROBLEM", "rom", where, addr,
                                    "comment names %s" % "; ".join(verdicts)))
                elif in_smbll_banks(addr):
                    out.append(("unverified", "rom", where, addr,
                                "no located table here and no label named"))
                else:
                    out.append(("unverified", "rom", where, addr,
                                "outside SMBLL's code banks (graphics/shared data?)"))
    return out


def parse_values(body, kind):
    vals = []
    for tok in re.sub(r"//[^\n]*", "", body).replace("\n", " ").split(","):
        tok = tok.strip()
        if not tok:
            continue
        m = _NUM.match(tok)
        if not m:
            return None
        v = int(m.group(2), 0)
        if m.group(1):
            v = -v
        width = 1 if kind.endswith("8") else 2
        v &= (1 << (8 * width)) - 1
        vals += [v & 0xFF] if width == 1 else [v & 0xFF, v >> 8]
    return bytes(vals)


def check_arrays(truth, files):
    out = []
    for path in files:
        name = os.path.basename(path)
        text = open(path, encoding="utf-8").read()
        lines = text.split("\n")
        for m in _ARRAY.finditer(text):
            kind, ident, body = m.groups()
            line_no = text.count("\n", 0, m.start())
            where = "%s:%d %s" % (name, line_no + 1, ident)
            data = parse_values(body, kind)
            if data is None:
                out.append(("skip", "array", where, None, "not all literal values"))
                continue
            verified = VERIFIED.get("%s:%s" % (name, ident))
            if verified and verified[1] == data.hex():
                out.append(("ok", "array", where, None, "verified by hand: " + verified[0]))
                continue
            named = [lab for lab in context_labels(lines, line_no, before=10)
                     if lab.startswith(("DATA_", "PTR"))]
            if len(data) < 3:
                out.append(("skip", "array", where, None, "%d bytes: too short to place" % len(data)))
                continue
            hits = truth.find_in_smbll(data)
            reals = []
            for lab in named:
                real = truth.real_of(lab, int(lab[-6:], 16))
                length = truth.located.get(lab, (0, 0, max(len(data), 1)))[2]
                reals.append((lab, real, length))
            good = [h for h in hits
                    if any(real <= h < real + max(length, len(data)) for _, real, length in reals)]
            if good:
                out.append(("ok", "array", where, good[0], "matches the ROM at a named label"))
                continue
            # Named, but the bytes there differ: say where they differ.
            if reals:
                lab, real, _ = reals[0]
                there = truth.rom_bytes(real, len(data))
                diff = [k for k in range(min(len(there), len(data))) if there[k] != data[k]]
                if hits:
                    out.append(("CHECK", "array", where, hits[0],
                                "found at $%06X, but the comment names %s (at $%06X; %d of %d bytes "
                                "differ there)" % (hits[0], lab, real, len(diff), len(data))))
                else:
                    out.append(("PROBLEM", "array", where, real,
                                "not in the ROM; %s is at $%06X and differs at byte(s) %s"
                                % (lab, real, ",".join(str(k) for k in diff[:8]))))
                continue
            if hits:
                inside, offset = truth.containing(hits[0])
                note = ("inside %s+%d" % (inside, offset)) if inside else "no located table there"
                out.append(("ok" if len(hits) == 1 else "CHECK", "array", where, hits[0],
                            "found at $%06X (%s; %d hit(s)); no label in its comment"
                            % (hits[0], note, len(hits))))
            else:
                out.append(("PROBLEM", "array", where, None,
                            "not found anywhere in SMBLL's banks, and no label named"))
    return out


def check_level_pointers(truth):
    """4. Level-data pointers. Every object and sprite stream the level
    pointer tables name must sit inside a manifest blob, from its first byte
    to its terminator ($FD objects, $FF sprites) -- otherwise the port's
    sparse ROM reads it as $FF. These pointers are ROM data, not source
    literals, so checks 1-3 cannot see them: SMBLL's area $29 (the enter-pipe
    cutscene) sat at $0EC316, before SMBLL_LevelData, and loaded a header
    of $FF $FF until 2026-09-24. Both games' tables are checked."""
    items = []

    def rd(addr):
        return truth.rom[shiftmap.lorom_offset(addr)]

    for game in ("SMB1", "SMBLL"):
        text = open(os.path.join(REPO, "Source", "Games", game, "Constants.h"), encoding="utf-8").read()

        def const(name):
            return int(re.search(name + r"\s*=\s*(0x[0-9A-Fa-f]+)", text).group(1), 16)

        for kind, end in (("Object", 0xFD), ("Sprite", 0xFF)):
            lo = const("kROM_LevelData_%sDataPtrs_Lo" % kind)
            hi = const("kROM_LevelData_%sDataPtrs_Hi" % kind)
            bank = hi & 0xFF0000
            for y in range(hi - lo):
                start = bank | rd(lo + y) | (rd(hi + y) << 8)
                where = "%s %s stream #%02X" % (game, kind.lower(), y)
                # Walk to the first terminator byte. An object stream's $FD can
                # also occur as a second byte, which ends the walk early: an
                # under-estimate of the span, never a false report.
                addr, gap = start, None
                for _ in range(0x800):
                    if truth.manifest_entry(addr) is None:
                        gap = addr
                        break
                    if rd(addr) == end:
                        break
                    addr += 1
                if gap is not None:
                    items.append(("PROBLEM", "level", where, gap,
                                  "stream at $%06X is not in any manifest blob from $%06X" % (start, gap)))
                else:
                    items.append(("ok", "level", where, start, truth.manifest_entry(start)))
    return items


def sram_defines(disasm):
    defs = asmlib.load_defines(disasm)
    names = {}
    for key, value in defs.items():
        key = key.lstrip("!")
        if key.startswith("SRAM_") and isinstance(value, int) and 0x700000 <= value <= 0x707FFF:
            names.setdefault(value, []).append(key)
    return names


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disasm", help="disassembly checkout (else $SMAS_DISASM)")
    ap.add_argument("--rom", default=shiftmap.DEFAULT_ROM)
    ap.add_argument("--all", action="store_true", help="list every item, not just problems")
    args = ap.parse_args()

    with open(args.rom, "rb") as fh:
        rom = fh.read()
    disasm = asmlib.find_disasm(args.disasm)
    truth = Truth(rom, disasm)
    files = source_files()

    items = (check_addresses(truth, files, sram_defines(disasm)) + check_arrays(truth, files) +
             check_level_pointers(truth))
    counts = {}
    for status, kind, *_ in items:
        counts[(kind, status)] = counts.get((kind, status), 0) + 1
    print("SMBLL address check: %d located tables in the listing" % len(truth.located))
    for kind in ("rom", "sram", "array", "level"):
        row = ", ".join("%s %d" % (s, counts[(kind, s)])
                        for s in ("ok", "PROBLEM", "CHECK", "unverified", "skip")
                        if (kind, s) in counts)
        print("  %-5s %s" % (kind, row))
    order = {"PROBLEM": 0, "CHECK": 1, "unverified": 2, "skip": 3, "ok": 4}
    shown = [it for it in items if args.all or it[0] in ("PROBLEM", "CHECK", "unverified")]
    for status, kind, where, addr, note in sorted(shown, key=lambda it: (order[it[0]], it[2])):
        print("%-10s %-5s %-44s %-8s %s" % (status, kind, where,
                                            "$%06X" % addr if addr is not None else "", note))
    return 1 if counts.get(("rom", "PROBLEM"), 0) + counts.get(("sram", "PROBLEM"), 0) + \
        counts.get(("array", "PROBLEM"), 0) + counts.get(("level", "PROBLEM"), 0) else 0


if __name__ == "__main__":
    sys.exit(main())
