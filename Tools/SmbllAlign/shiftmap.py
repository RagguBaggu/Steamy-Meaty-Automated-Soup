#!/usr/bin/env python3
"""Find where a disassembly's label addresses drift from the cartridge's.

    py -3.13 Tools/SmbllAlign/shiftmap.py                 # SMBLL
    py -3.13 Tools/SmbllAlign/shiftmap.py --game SMB1     # cross-check
    py -3.13 Tools/SmbllAlign/shiftmap.py --at 0D8D8E     # one table, verbose

The disassembly's `DATA_0FEB8C:` is *usually* at $0FEB8C in a real SMAS
(USA) cart, but not always: macro-relative placement and version
conditionals shift whole runs of tables by a fixed amount. SMB1's port
found three such regions the hard way, one table at a time -- `-13` in
`$038EBD..$039D5x`, `-8` around `$03BF8F`, and `-$51` in bank `$05` (see
the `smas_smb1_m2_level_engine` memory note). Transcribing a table from
the wrong address produces plausible-looking garbage, so the shift wants
finding up front rather than per table.

Method: every data block whose bytes the disassembly spells out literally
is a signature. Search for it in `rom/` near where its label says it
should be, and report the offset. Runs of tables sharing one offset are a
shift region.

Two things this deliberately reports rather than hides:

- **Uniqueness.** A short or repetitive signature can match in more than
  one place, and then the "delta" is meaningless. Blocks whose signature
  is not unique within the search window are marked and excluded from the
  region summary.
- **Misses.** A block found nowhere near its label is reported separately,
  with the nearest whole-ROM hit if there is one, instead of being folded
  into a region.

`--game SMB1` runs the same pass against SMB1, where the answer is
already known, which is how the method was validated.
"""

import argparse
import os
import re
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import asmlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
DEFAULT_ROM = os.path.join(REPO, "rom", "Super Mario All-Stars (USA).sfc")

# Which banks to probe per game: the in-cart code/data regions, matching
# align.py's IN_CART.
BANKS = {
    "SMBLL": [(0x008F00, 0x009100), (0x00C000, 0x00E5FF), (0x0D8000, 0x10FFFF)],
    "SMB1": [(0x008F00, 0x009100), (0x038000, 0x05FFFF)],
}

_LABEL = re.compile(
    r"^((?:DATA|PTR16|PTR24|POINTER|UNUSED|UNREACHABLE)_([0-9A-F]{6})"
    r"|(?:SMB1|SMBLL)_[A-Za-z0-9_]+)(\.[A-Za-z0-9_]+)?:")
_BYTE = re.compile(r"^\$([0-9A-Fa-f]{2})$")
_WORD = re.compile(r"^\$([0-9A-Fa-f]{4})$")
_LONG = re.compile(r"^\$([0-9A-Fa-f]{6})$")

# A signature shorter than this matches too easily to mean anything.
MIN_BYTES = 10
# How many bytes of a block to use as the signature.
SIG_BYTES = 24


def lorom_offset(snes):
    """SNES address -> offset in a headerless LoROM image."""
    return ((snes >> 16) & 0x7F) * 0x8000 + (snes & 0x7FFF)


def literal_blocks(path, ranges):
    """Every `DATA_*` block made only of literal `db`/`dw`/`dl` values.

    A block stops at the first non-literal line -- a `dw SomeLabel` entry
    has no value until the assembler resolves it, so the signature ends
    there rather than guessing.
    """
    blocks = []
    cur_label = cur_addr = None
    buf = []

    def flush():
        nonlocal cur_label, cur_addr, buf
        if cur_addr is not None and len(buf) >= MIN_BYTES:
            if any(lo <= cur_addr <= hi for lo, hi in ranges):
                blocks.append((cur_label, cur_addr, bytes(buf)))
        cur_label = cur_addr = None
        buf = []

    for raw in open(path, encoding="utf-8", errors="replace"):
        s = raw.split(";")[0].strip()
        if not s:
            continue
        m = _LABEL.match(s)
        if m:
            flush()
            if m.group(2):
                cur_label, cur_addr = m.group(1), int(m.group(2), 16)
            s = s[m.end():].strip()
            if not s:
                continue
        kind = s[:3].lower()
        if kind in ("db ", "dw ", "dl ") and cur_addr is not None:
            for item in s[3:].split(","):
                item = item.strip()
                if kind == "db " and _BYTE.match(item):
                    buf.append(int(item[1:], 16))
                elif kind == "dw " and _WORD.match(item):
                    v = int(item[1:], 16)
                    buf += [v & 0xFF, v >> 8]
                elif kind == "dl " and _LONG.match(item):
                    v = int(item[1:], 16)
                    buf += [v & 0xFF, (v >> 8) & 0xFF, v >> 16]
                else:
                    flush()
                    break
        elif not _LABEL.match(s):
            flush()
    flush()
    return blocks


def _search(rom, sig, want, window):
    lo = max(0, want - window)
    hi = min(len(rom), want + window + len(sig))
    hits = []
    start = lo
    while True:
        idx = rom.find(sig, start, hi)
        if idx < 0:
            return hits
        hits.append(idx)
        start = idx + 1
        if len(hits) > 4:
            return hits


def probe(rom, blocks, window):
    """Locate each block. Returns (results, misses).

    A short signature can hit more than once -- bank $00's four "THANK
    YOU" tables are near-identical, and the first 24 bytes of one match
    all four. When that happens the signature is widened before giving up,
    which is usually enough to pin it; what remains ambiguous is reported
    as such rather than contributing a meaningless delta.
    """
    results = []
    misses = []
    for label, addr, data in blocks:
        want = lorom_offset(addr)
        hits, sig_len = [], 0
        for sig_len in (SIG_BYTES, 64, 256, len(data)):
            sig_len = min(sig_len, len(data))
            hits = _search(rom, data[:sig_len], want, window)
            if len(hits) <= 1:
                break

        if not hits:
            far = rom.find(data[:min(SIG_BYTES, len(data))])
            misses.append((label, addr, len(data), far))
            continue
        # The hit nearest the expected offset is the one the label means.
        best = min(hits, key=lambda i: abs(i - want))
        results.append({
            "label": label, "addr": addr, "bytes": len(data),
            "delta": best - want, "unique": len(hits) == 1,
            "hits": len(hits), "sig": sig_len,
        })
    return results, misses


def regions(results):
    """Collapse the per-table deltas into runs sharing one delta."""
    good = sorted((r for r in results if r["unique"]), key=lambda r: r["addr"])
    out = []
    for r in good:
        if out and out[-1]["delta"] == r["delta"] and \
                (r["addr"] >> 16) == (out[-1]["end"] >> 16):
            out[-1]["end"] = r["addr"]
            out[-1]["n"] += 1
        else:
            out.append({"start": r["addr"], "end": r["addr"],
                        "delta": r["delta"], "n": 1})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="SMBLL", choices=sorted(BANKS))
    ap.add_argument("--disasm", help="disassembly checkout (else $SMAS_DISASM)")
    ap.add_argument("--rom", default=DEFAULT_ROM)
    ap.add_argument("--window", type=lambda s: int(s, 0), default=0x800,
                    help="how far either side of the expected offset to search")
    ap.add_argument("--at", metavar="ADDR",
                    help="report one table in detail, and widen the search")
    args = ap.parse_args()

    if not os.path.isfile(args.rom):
        raise SystemExit("ROM not found: %s" % args.rom)
    with open(args.rom, "rb") as fh:
        rom = fh.read()

    disasm = asmlib.find_disasm(args.disasm)
    path = os.path.join(disasm, args.game, "Routine_Macros_%s.asm" % args.game)
    blocks = literal_blocks(path, BANKS[args.game])

    if args.at:
        want_addr = int(args.at.lstrip("$"), 16)
        sel = [b for b in blocks if b[1] == want_addr]
        if not sel:
            raise SystemExit("no literal data block labelled $%06X "
                             "(it may contain label references)" % want_addr)
        for label, addr, data in sel:
            sig = data[:SIG_BYTES]
            print("%s  $%06X  %d bytes, LoROM offset $%06X"
                  % (label, addr, len(data), lorom_offset(addr)))
            print("  signature: %s" % " ".join("%02X" % b for b in sig))
            everywhere = []
            start = 0
            while True:
                i = rom.find(sig, start)
                if i < 0:
                    break
                everywhere.append(i)
                start = i + 1
            print("  occurrences in the whole ROM: %d" % len(everywhere))
            for i in everywhere[:10]:
                bank, off = divmod(i, 0x8000)
                print("    file $%06X = $%02X:%04X   delta from label %+d"
                      % (i, bank, 0x8000 + off, i - lorom_offset(addr)))
        return

    results, misses = probe(rom, blocks, args.window)
    ambiguous = [r for r in results if not r["unique"]]
    print("%s: %d literal data blocks >= %d bytes in the in-cart banks"
          % (args.game, len(blocks), MIN_BYTES))
    print("  located near their label: %d" % len(results))
    print("  ambiguous (signature not unique in the window): %d" % len(ambiguous))
    print("  not found within +/-$%X: %d" % (args.window, len(misses)))

    hist = Counter(r["delta"] for r in results if r["unique"])
    print("\n  delta histogram: %s"
          % ", ".join("%+d x%d" % (d, n) for d, n in sorted(hist.items())))

    print("\n  shift regions (runs of tables sharing one delta):")
    print("    %-9s %-9s %6s %7s" % ("from", "to", "delta", "tables"))
    for r in regions(results):
        print("    $%06X  $%06X %+6d %7d"
              % (r["start"], r["end"], r["delta"], r["n"]))

    if ambiguous:
        print("\n  ambiguous tables (delta unreliable, verify by hand):")
        for r in ambiguous:
            print("    %-16s $%06X  %d bytes, %d matches in window"
                  % (r["label"], r["addr"], r["bytes"], r["hits"]))
    if misses:
        print("\n  not found near the label:")
        for label, addr, n, far in misses:
            where = ("nearest whole-ROM hit at file $%06X" % far) if far >= 0 \
                else "not in the ROM at all"
            print("    %-16s $%06X  %d bytes -- %s" % (label, addr, n, where))


if __name__ == "__main__":
    main()
