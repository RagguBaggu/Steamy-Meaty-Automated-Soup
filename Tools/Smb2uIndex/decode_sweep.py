#!/usr/bin/env python3
"""M2 Unit 1's sweep: the port's level decoder against the cartridge's on
every level and sublevel.

    Smb2uProbe --shell --frames 700 --press 250:S --press 470:A --decode-sweep DIR
    py -3.13 Tools/Smb2uIndex/decode_sweep.py DIR [--poke A:V ...] [--poke-late A:V ...]

For each DIR/LLL_S_after.bin the probe wrote, this takes DIR/base.bin (the
state at the level loader's start), sets the same level, world and
sublevel, runs the cartridge's CODE_12F240 x4 / CODE_12F4F1 / CODE_12FAD5
in cpu65816 (oracle_level.run_decoder) and compares all 128 KB of WRAM
except the stack page, which the port does not emulate. `--poke` (hex,
the same list given to the probe's --decode-poke) sets further WRAM bytes
in every case, to reach the paths the base state leaves unexercised;
`--poke-late` (the probe's --decode-poke-late) sets them after the terrain
pass, just before CODE_12FAD5.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402
import oracle_level  # noqa: E402

LEVEL, WORLD, SUBLEVEL = 0x0533, 0x0635, 0x0534
STACK = range(0x0100, 0x0200)


def main():
    d = sys.argv[1]
    pokes, late = [], []
    args = sys.argv[2:]
    while args:
        if args[0] in ("--poke", "--poke-late") and len(args) > 1:
            a, v = args[1].split(":")
            a = int(a, 16)
            (pokes if args[0] == "--poke" else late).append((a - 0x7E0000 if a >= 0x7E0000 else a, int(v, 16)))
            args = args[2:]
        else:
            sys.exit("unknown argument %s" % args[0])
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    base = bytearray(open(os.path.join(d, "base.bin"), "rb").read())
    bad = 0
    cases = sorted(glob.glob(os.path.join(d, "*_after.bin")))
    for path in cases:
        level, sub = map(int, re.match(r"(\d+)_(\d+)_after", os.path.basename(path)).groups())
        snap = bytearray(base)
        snap[LEVEL], snap[WORLD], snap[SUBLEVEL] = level, level // 3 if level < 18 else 6, sub
        for a, v in pokes:
            snap[a] = v
        try:
            m = oracle_level.run_decoder(rom, bytes(snap), late)
        except cpu65816.Stop as e:
            print("level %2d sublevel %d: oracle stopped: %s" % (level, sub, e))
            bad += 1
            continue
        port = open(path, "rb").read()[:0x20000]
        diffs = [i for i in range(0x20000) if port[i] != m.wram[i] and i not in STACK]
        tiles = sum(1 for b in m.wram[0x2000:0x9000] if b != 0x40)
        if diffs:
            bad += 1
            i = diffs[0]
            print("level %2d sublevel %d: %6d bytes differ, first $%06X (oracle %02X port %02X)"
                  % (level, sub, len(diffs), 0x7E0000 + i, m.wram[i], port[i]))
        else:
            print("level %2d sublevel %d: identical (%d instructions, %d metatiles)"
                  % (level, sub, m.steps, tiles))
    print("%d cases, %d differing" % (len(cases), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
