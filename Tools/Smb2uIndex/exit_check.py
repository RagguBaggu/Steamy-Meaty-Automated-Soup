"""M4 Unit 1's gate: leaving a level (CODE_118B8D -- the level cleared and
the bonus chance).

`Smb2uProbe --frame-check D --exit-check N:ACTION:COINS` dumps, after level
frame N, the state with ExitLevelAction and the coin count set
(D/exit_before.bin) and the port's CODE_118B8D run up to the jump back into
the level start, VBlank waits released at once and oracle_level.exit_pad on
the controller (exit_after.bin). This runs the cartridge's own code from
the "before" (oracle_level.run_level_exit) and compares WRAM, SRAM and VRAM,
skipping the stack page and VRAM DMAed out of it.

    py -3.13 Tools/Smb2uIndex/exit_check.py D [PAD]

With --pause (and PAD), M4 Unit 3's gate: `--pause-check N:PAD`'s
pause_before.bin/pause_after.bin against oracle_level.run_pause.
"""

import glob
import os
import sys

import cpu65816
import decode_sweep
import oracle_level

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    args = [a for a in sys.argv[1:] if a != "--pause"]
    pause = "--pause" in sys.argv
    d = args[0]
    script = int(args[1]) if len(args) > 1 else 0
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    name = "pause" if pause else "exit"
    before = open(os.path.join(d, name + "_before.bin"), "rb").read()
    after = open(os.path.join(d, name + "_after.bin"), "rb").read()
    try:
        if pause:
            m = oracle_level.run_pause(rom, before, script)
        else:
            m = oracle_level.run_level_exit(rom, before, script)
    except cpu65816.Stop as e:
        print("oracle stopped: %s" % e)
        return 1
    port = after[:0x20000]
    wdiffs = [i for i in range(0x20000) if port[i] != m.wram[i] and i not in decode_sweep.STACK]
    vram = after[0x22000:0x32000]
    vdiffs = [i for i in range(0x10000) if vram[i] != m.vram[i] and i not in m.vram_from_stack]
    sram = after[0x20000:0x22000]
    sdiffs = [i for i in range(0x2000) if sram[i] != m.sram[i]]
    stop = (m.pb << 16) | m.pc
    print("oracle stopped at $%06X after %d instructions" % (stop, m.steps))
    if not wdiffs and not vdiffs and not sdiffs:
        print("identical")
        return 0
    if wdiffs:
        print("WRAM %d bytes differ" % len(wdiffs))
        for i in wdiffs[:32]:
            print("    $%06X oracle %02X port %02X" % (0x7E0000 + i, m.wram[i], port[i]))
    if sdiffs:
        print("SRAM %d bytes differ" % len(sdiffs))
        for i in sdiffs[:16]:
            print("    $%06X oracle %02X port %02X" % (0x700000 + i, m.sram[i], sram[i]))
    if vdiffs:
        i = vdiffs[0]
        print("VRAM %d bytes differ, first word $%04X (oracle %02X port %02X)"
              % (len(vdiffs), i >> 1, m.vram[i], vram[i]))
    return 1


if __name__ == "__main__":
    sys.exit(main())
