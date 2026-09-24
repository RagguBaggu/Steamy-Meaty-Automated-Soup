#!/usr/bin/env python3
"""Check SMB2U's VBlank routine against the cartridge's (M2 Unit 4).

    py -3.13 Tools/Smb2uIndex/vblank_check.py DIR

DIR is a `Smb2uProbe --entry-sweep DIR`: for every level and sublevel it
holds the state at the main loop's door (NNN_S_after.bin, which
decode_sweep.py --entry checks) and the state three VBlanks later
(NNN_S_vafter.bin), each VBlank with its wait armed (WaitForVBlankFlag
= 0), as Game::DebugVBlank runs them. This runs SMB2U_VBlankRoutine_Main
($1191C2) three times in the cartridge's code from the first and compares
WRAM, VRAM and CGRAM with the second -- the stack page, and VRAM a DMA
copied out of it, excepted as in decode_sweep.py.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402
import oracle_level  # noqa: E402

STACK = range(0x0100, 0x0200)


def main():
    d = sys.argv[1]
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    flag = oracle_level.defs()["Global_WaitForVBlankFlag"]
    entry = oracle_level.addr("SMB2U_VBlankRoutine_Main")
    bad = 0
    cases = sorted(glob.glob(os.path.join(d, "*_vafter.bin")))
    for path in cases:
        level, sub = map(int, re.match(r"(\d+)_(\d+)_vafter", os.path.basename(path)).groups())
        before = open(path.replace("_vafter", "_after"), "rb").read()
        m = oracle_level.machine(rom, before)
        m.db, m.d, m.s = 0x00, 0x0000, 0x01FF
        try:
            for _ in range(3):
                m.wram[flag] = 0
                m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
                m.run(entry)
        except cpu65816.Stop as e:
            print("level %2d sublevel %d: oracle stopped: %s" % (level, sub, e))
            bad += 1
            continue
        dump = open(path, "rb").read()
        wdiff = [i for i in range(0x20000) if dump[i] != m.wram[i] and i not in STACK]
        vram = dump[0x22000:0x32000]
        vdiff = [i for i in range(0x10000) if vram[i] != m.vram[i] and i not in m.vram_from_stack]
        cgram = dump[0x32000:0x32200]
        cdiff = [i for i in range(0x200) if cgram[i] != m.cgram[i]]
        if wdiff or vdiff or cdiff:
            bad += 1
            print("level %2d sublevel %d: WRAM %d, VRAM %d, CGRAM %d bytes differ" % (level, sub, len(wdiff), len(vdiff), len(cdiff)))
            for name, diffs, mine, theirs, base in (("WRAM $7E", wdiff, dump, m.wram, 0),
                                                    ("VRAM byte ", vdiff, vram, m.vram, 0),
                                                    ("CGRAM byte ", cdiff, cgram, m.cgram, 0)):
                if diffs:
                    i = diffs[0]
                    print("    first %s%04X: oracle %02X port %02X" % (name, i, theirs[i], mine[i]))
        else:
            print("level %2d sublevel %d: identical (%d instructions)" % (level, sub, m.steps))
    print("%d cases, %d differing" % (len(cases), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
