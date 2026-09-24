#!/usr/bin/env python3
"""Independent model of SMB2U_UpdateMode2ScreenScrollingData ($14D7CF).

A second transcription, straight from Routine_Macros_SMB2U.asm (the macro
at line ~30830-ish; see Tools/Smb2uIndex/labels.json for its address), for
checking the port's Source/Games/SMB2U/Game.cpp translation. It models the
65816 as the routine uses it -- a 16-bit accumulator and 16-bit X/Y
(REP #$30), `STA.l table+off,x` as a 24-bit store -- over a sparse byte
map, so it also catches stores that land outside the table (the routine
writes two bytes *before* it).

    py -3.13 Tools/Smb2uIndex/mode2_model.py --check PROBE_OUTPUT
        compare against `Smb2uProbe --dump-mode2` output (screen 0, frame $10)
    py -3.13 Tools/Smb2uIndex/mode2_model.py --screen 0 --frame 16
        print the model's bytes
"""

import argparse
import re
import sys

TABLE = None  # the WRAM address of the table; resolved from Defs.h

DATA_14D7BD = [0x2180, 0x2080, 0x2080]
DATA_14D7C3 = [0x2100, 0x2000, 0x2100]
DATA_14D7C9 = [0x4200, 0x4200, 0x4200]
TABLES = DATA_14D7BD + DATA_14D7C3 + DATA_14D7C9   # contiguous in ROM


def word_at(byte_offset):
    """`LDA.l DATA_14D7BD,x` style read of the contiguous word tables."""
    lo = TABLES[byte_offset // 2] if byte_offset % 2 == 0 else None
    if lo is None:
        raise ValueError("odd index into a word table")
    return lo


def run(screen, frame, table):
    mem = {}

    def sta16(addr, v):
        mem[addr] = v & 0xFF
        mem[addr + 1] = (v >> 8) & 0xFF

    # REP #$30 ; LDA.l CurrentMode2ScreenToScroll ; TAX
    x = screen & 0xFFFF
    s00 = word_at(0 + x)       # DATA_14D7BD,x
    s02 = word_at(6 + x)       # DATA_14D7C3,x
    s04 = word_at(12 + x)      # DATA_14D7C9,x
    # LDX #$001E ; LDA #$0000 ; loop: 4 stores ; DEX DEX ; BPL
    x = 0x001E
    while True:
        for base in (0x00, 0x20, 0x40, 0x60):
            sta16(table + base + x, 0)
        x = (x - 2) & 0xFFFF
        if x & 0x8000:
            break
    # LDA.l FrameIndex ; BEQ done
    if frame == 0:
        return mem
    y = frame
    x = (frame << 1) & 0xFFFF         # TAY ; ASL ; TAX
    a = s00                            # LDA.b $00
    while True:                        # SEC ; SBC #$0008 ; DEY ; BNE
        a = (a - 8) & 0xFFFF
        y = (y - 1) & 0xFFFF
        if y == 0:
            break
    s0e = a
    pushed = x                         # PHX
    while True:                        # CODE_14D817
        sta16(table - 4 + x, s0e)
        sta16(table + 0x3C + x, s02)
        x = (x - 2) & 0xFFFF
        if x == 0:
            break
    s0e = (s04 - s0e) & 0xFFFF         # LDA $04 ; SEC ; SBC $0E ; STA $0E
    s0c = pushed                       # PLA ; STA $0C
    x = (0x0020 - s0c) & 0xFFFF        # LDA #$20 ; SEC ; SBC $0C ; TAX
    while True:                        # CODE_14D838
        sta16(table + 0x1E + x, s0e)
        sta16(table + 0x5E + x, s02)
        x = (x + 2) & 0xFFFF
        if x == 0x0020:
            break
    return mem


def table_address():
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    defs = os.path.join(here, "..", "..", "Source", "Games", "SMB2U", "Generated", "Defs.h")
    m = re.search(r"TitleScreen_Mode2LayerScrollingDataTable = (0x[0-9A-F]+)", open(defs).read())
    return int(m.group(1), 16)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--screen", type=int, default=0)
    ap.add_argument("--frame", type=int, default=0x10)
    ap.add_argument("--check", help="Smb2uProbe --dump-mode2 output file")
    ap.add_argument("--sweep", help="Smb2uProbe --mode2-sweep output file")
    args = ap.parse_args()
    table = table_address()

    if args.sweep:
        # Every (screen, frame) line the probe printed. The port's table is
        # not cleared between calls (the routine clears only table..+$7F),
        # so the two bytes before it carry over from the previous call;
        # the model is run in the same order to reproduce that.
        mem_before = {}
        lines = re.findall(r"mode2 screen (\d+) frame (\d+):((?: [0-9A-F]{2})+)",
                           open(args.sweep).read())
        bad = 0
        distinct = set()
        for screen, frame, data in lines:
            port = [int(b, 16) for b in data.split()]
            mem = run(int(screen), int(frame), table)
            for k in (table - 2, table - 1):
                if k not in mem and k in mem_before:
                    mem[k] = mem_before[k]
            mem_before.update({k: v for k, v in mem.items() if k < table})
            region = [mem.get(a) for a in range(table - 2, table + 0x80)]
            distinct.add(tuple(port))
            diffs = [i - 2 for i in range(len(port))
                     if region[i] is not None and region[i] != port[i]]
            if diffs:
                bad += 1
                if bad <= 5:
                    print("screen %s frame %s: %d bytes differ, first at table%+d"
                          % (screen, frame, len(diffs), diffs[0]))
        print("sweep: %d cases, %d distinct tables, %d mismatching" % (
            len(lines), len(distinct), bad))
        return 1 if bad or not lines else 0
    mem = run(args.screen, args.frame, table)
    # Anything written outside table-2 .. table+$7F is a finding in itself.
    outside = sorted(a for a in mem if not (table - 2 <= a < table + 0x80))
    region = [mem.get(a, None) for a in range(table - 2, table + 0x80)]

    if not args.check:
        print("table $%06X, screen %d, frame %d" % (table, args.screen, args.frame))
        print(" ".join("--" if b is None else "%02X" % b for b in region))
        if outside:
            print("stores outside the window:", ["$%06X" % a for a in outside])
        return 0

    text = open(args.check).read()
    m = re.search(r"mode2 wram [0-9A-F]+ \(from table-2\):((?: [0-9A-F]{2})+)", text)
    port = [int(b, 16) for b in m.group(1).split()]
    diffs = [(i - 2, region[i], port[i]) for i in range(len(port))
             if region[i] is not None and region[i] != port[i]]
    written = sum(1 for b in region if b is not None)
    print("model vs port, screen %d frame %d: %d modelled bytes, %d differ" % (
        args.screen, args.frame, written, len(diffs)))
    for off, want, got in diffs[:16]:
        print("  table%+d: model %02X port %02X" % (off, want, got))
    if outside:
        print("model stores outside the window:", ["$%06X" % a for a in outside])
    return 1 if diffs else 0


if __name__ == "__main__":
    sys.exit(main())
