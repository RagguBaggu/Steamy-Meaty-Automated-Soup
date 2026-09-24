#!/usr/bin/env python3
"""Validate cpu65816.py on a routine already verified two other ways.

Runs the cartridge's own SMB2U_UpdateMode2ScreenScrollingData ($14D7CF) for
every screen (0/2/4) x frame (0-32) and compares with the port's results
from `Smb2uProbe --mode2-sweep` (which mode2_model.py also matches). If the
interpreter agrees on all 99, it is trusted as an oracle for other routines.

    py -3.13 Tools/Smb2uIndex/oracle_mode2.py SWEEP_OUTPUT
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402

ENTRY = 0x14D7CF


def defs():
    text = open(os.path.join(HERE, "..", "..", "Source", "Games", "SMB2U", "Generated", "Defs.h")).read()
    get = lambda n: int(re.search(n + r" = (0x[0-9A-F]+)", text).group(1), 16)
    return {k: get(k) for k in ("TitleScreen_Mode2LayerScrollingDataTable",
                                "TitleScreen_CurrentMode2ScreenToScrollLo",
                                "TitleScreen_Mode2ScreenScrollFrameIndexLo")}


def wram_index(addr):
    return addr - 0x7E0000 if addr >= 0x7E0000 else addr


def main():
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    d = defs()
    table = d["TitleScreen_Mode2LayerScrollingDataTable"]
    port = {(int(s), int(f)): [int(b, 16) for b in data.split()]
            for s, f, data in re.findall(r"mode2 screen (\d+) frame (\d+):((?: [0-9A-F]{2})+)",
                                         open(sys.argv[1]).read())}
    m = cpu65816.Machine(rom)
    # The two bytes before the table are written only when frame > 0, so the
    # first case (frame 0) shows whatever the port's earlier title-screen
    # call left there. Start the interpreter from that same state.
    first = port[min(port)]
    m.wram[wram_index(table) - 2] = first[0]
    m.wram[wram_index(table) - 1] = first[1]
    bad = 0
    for (screen, frame), expect in sorted(port.items()):
        m.wram[wram_index(d["TitleScreen_CurrentMode2ScreenToScrollLo"])] = screen
        m.wram[wram_index(d["TitleScreen_CurrentMode2ScreenToScrollLo"]) + 1] = 0
        fi = wram_index(d["TitleScreen_Mode2ScreenScrollFrameIndexLo"])
        m.wram[fi], m.wram[fi + 1] = frame & 0xFF, frame >> 8
        m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
        m.run(ENTRY)
        got = [m.wram[wram_index(table) + i] for i in range(-2, 0x80)]
        if got != expect:
            bad += 1
            if bad <= 3:
                diff = [i - 2 for i in range(len(got)) if got[i] != expect[i]]
                print("screen %d frame %d: %d bytes differ, first at table%+d" % (screen, frame, len(diff), diff[0]))
    print("interpreter vs port: %d cases, %d mismatching (%d steps total)" % (len(port), bad, m.steps))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
