#!/usr/bin/env python3
"""Byte-check the tables transcribed into SMB2U's C++ against the cartridge.

    py -3.13 Tools/Smb2uIndex/check_tables.py [FILE.cpp ...]

Every line of the form

    constexpr uint8_t kNAME[] = {0x.., ...}; // $BBAAAA

(possibly continued over several lines up to the `};`) is compared with
the ROM bytes at that SMAS (USA) address. Defaults to every .cpp under
Source/Games/SMB2U. Exit status 1 on any mismatch.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402

TABLE = re.compile(r"constexpr uint8_t (k\w+)\[\] = \{([^}]*)\};\s*// \$([0-9A-F]{6})", re.S)


def main():
    root = os.path.join(HERE, "..", "..")
    files = sys.argv[1:] or glob.glob(os.path.join(root, "Source", "Games", "SMB2U", "*.cpp"))
    rom = cpu65816.load_rom(glob.glob(os.path.join(root, "rom", "*.sfc"))[0])
    m = cpu65816.Machine(rom)
    checked = bad = 0
    for path in files:
        for name, body, addr in TABLE.findall(open(path, encoding="utf-8").read()):
            want = [int(t, 16) for t in re.findall(r"0x([0-9A-Fa-f]{2})", body)]
            base = int(addr, 16)
            got = [m.read(base + i) for i in range(len(want))]
            checked += 1
            if got != want:
                bad += 1
                print("MISMATCH %s %s ($%06X): port %s rom %s" % (
                    os.path.basename(path), name, base,
                    " ".join("%02X" % b for b in want), " ".join("%02X" % b for b in got)))
    print("%d tables checked, %d mismatching" % (checked, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
