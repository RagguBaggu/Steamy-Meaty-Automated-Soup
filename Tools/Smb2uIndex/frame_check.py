#!/usr/bin/env python3
"""Check SMB2U's level frame against the cartridge's, frame by frame (M3).

    py -3.13 Tools/Smb2uIndex/frame_check.py DIR [--first N] [--count N]

DIR is a `Smb2uProbe --frame-check DIR` run: the state just before and
just after every call of the level's frame routine (frame_NNNNN_before.bin
/ _after.bin). From each "before" this runs the cartridge's frame routine
-- CODE_14DF1F on a horizontal level, CODE_14DFCB on a vertical one -- and
compares WRAM, VRAM and CGRAM with the "after" (the stack page, and VRAM a
DMA copied out of it, excepted).

The routines the port still stubs return at once here too: STUBS below
must name exactly the stubs in Source/Games/SMB2U/LevelFrame.cpp. Every
M3 unit that lands takes its routines off this list.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402
import oracle_level  # noqa: E402

# Stubbed in the port (all JSL targets, so each returns with RTL).
STUBS = [
    "CODE_128000",                                          # Unit 1: the player without input
    "CODE_128008",                                          # Unit 1: the player
    "CODE_128932",                                          # Unit 1: entering a door
    "CODE_14EE7A",                                          # Unit 2: the horizontal scroll
    "CODE_14E754",                                          # Unit 2: the vertical scroll
    "SMB2U_DrawPlayerSprite_Main",                          # Unit 3
    "SMB2U_DrawHealthCounter",                              # Unit 3
    "SMB2U_BufferCandleFlamePaletteAnimationData_Main",     # Unit 3
    "SMB2U_BufferGiantPhantoBGPaletteAnimationData_Main",   # Unit 3
    "SMB2U_BufferIceCrystalBGPaletteAnimationData_Main",    # Unit 3
    "SMB2U_BufferLayer3StarBGPaletteAnimationData_Main",    # Unit 3
    "SMB2U_DrawStationaryBobOmbDoor_Main",                  # Unit 3
    "CODE_129B00",                                          # Unit 4: the sprites
    "SMB2U_BufferSpriteListData_Main",                      # Unit 4
]

STACK = range(0x0100, 0x0200)


def main():
    args = sys.argv[1:]
    d = args[0]
    first, count = 0, None
    if "--first" in args:
        first = int(args[args.index("--first") + 1])
    if "--count" in args:
        count = int(args[args.index("--count") + 1])
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    horizontal = oracle_level.defs()["Level_IsHorizontalLevelFlag"]
    hooks = {oracle_level.addr(name): (lambda mm: mm.return_rtl()) for name in STUBS}
    frames = sorted(glob.glob(os.path.join(d, "frame_*_before.bin")))[first:]
    if count is not None:
        frames = frames[:count]
    bad = 0
    for path in frames:
        n = int(re.search(r"frame_(\d+)_before", path).group(1))
        before = open(path, "rb").read()
        after = open(path.replace("_before", "_after"), "rb").read()
        m = oracle_level.machine(rom, before)
        m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
        m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
        entry = "CODE_14DF1F" if before[horizontal] else "CODE_14DFCB"
        try:
            m.run(oracle_level.addr(entry), hooks=hooks)
        except cpu65816.Stop as e:
            print("frame %5d: oracle stopped: %s" % (n, e))
            bad += 1
            continue
        wdiff = [i for i in range(0x20000) if after[i] != m.wram[i] and i not in STACK]
        vram = after[0x22000:0x32000]
        vdiff = [i for i in range(0x10000) if vram[i] != m.vram[i] and i not in m.vram_from_stack]
        cgram = after[0x32000:0x32200]
        cdiff = [i for i in range(0x200) if cgram[i] != m.cgram[i]]
        if wdiff or vdiff or cdiff:
            bad += 1
            print("frame %5d (%s): WRAM %d, VRAM %d, CGRAM %d bytes differ" % (n, entry, len(wdiff), len(vdiff), len(cdiff)))
            for i in wdiff[:8]:
                print("    WRAM $%06X: before %02X oracle %02X port %02X" % (0x7E0000 + i, before[i], m.wram[i], after[i]))
            if vdiff:
                print("    first VRAM byte $%04X: oracle %02X port %02X" % (vdiff[0], m.vram[vdiff[0]], vram[vdiff[0]]))
        else:
            print("frame %5d (%s): identical (%d instructions)" % (n, entry, m.steps))
    print("%d frames, %d differing" % (len(frames), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
