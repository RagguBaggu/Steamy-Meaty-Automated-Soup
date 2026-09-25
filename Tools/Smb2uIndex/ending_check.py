"""M5's gate: the ending (SMB2U_ProcessTheEnding, through CODE_118B8D).

`Smb2uProbe --frame-check D --ending-check N:W1,W2,...` dumps, after level
frame N, the state with 7-2 cleared (D/ending_before.bin), then runs the
port's CODE_118B8D -- into the ending -- with VBlank waits released at once
and pad script 0, dumping the state at waits W1, W2, ... (D/ending_wNNNN.bin).
This runs the cartridge's own code from the "before"
(oracle_level.run_level_exit with those checkpoints) and compares WRAM,
SRAM and VRAM at each, skipping the stack page and VRAM DMAed out of it.

    py -3.13 Tools/Smb2uIndex/ending_check.py D W1,W2,... [PAD]

PAD is the pad script (oracle_level.exit_pad; the probe's --ending-pad).
"""

import glob
import os
import sys

import cpu65816
import decode_sweep
import oracle_level

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    d = sys.argv[1]
    waits = [int(w) for w in sys.argv[2].split(",")]
    script = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    before = open(os.path.join(d, "ending_before.bin"), "rb").read()
    checkpoints = {w: None for w in waits}
    try:
        m = oracle_level.run_level_exit(rom, before, script, stops=(), checkpoints=checkpoints)
    except cpu65816.Stop as e:
        m = None
        if "checkpoint" not in str(e):
            print("oracle stopped: %s" % e)
    ok = True
    for w in waits:
        path = os.path.join(d, "ending_w%04d.bin" % w)
        if checkpoints[w] is None:
            print("wait %4d: the oracle never reached it" % w)
            ok = False
            continue
        if not os.path.exists(path):
            print("wait %4d: the port never reached it" % w)
            ok = False
            continue
        after = open(path, "rb").read()
        wram, vram, sram = checkpoints[w]
        port = after[:0x20000]
        wdiffs = [i for i in range(0x20000) if port[i] != wram[i] and i not in decode_sweep.STACK]
        psram = after[0x20000:0x22000]
        sdiffs = [i for i in range(0x2000) if psram[i] != sram[i]]
        pvram = after[0x22000:0x32000]
        vdiffs = [i for i in range(0x10000) if pvram[i] != vram[i]]
        if not wdiffs and not sdiffs and not vdiffs:
            print("wait %4d: identical" % w)
            continue
        ok = False
        print("wait %4d: WRAM %d, SRAM %d, VRAM %d bytes differ" % (w, len(wdiffs), len(sdiffs), len(vdiffs)))
        for i in wdiffs[:16]:
            print("    $%06X oracle %02X port %02X" % (0x7E0000 + i, wram[i], port[i]))
        if vdiffs:
            i = vdiffs[0]
            print("    VRAM first word $%04X (oracle %02X port %02X)" % (i >> 1, vram[i], pvram[i]))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
