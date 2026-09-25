"""M3 Unit 6's gate: the vase/subspace loop's load and return.

`Smb2uProbe --frame-check D --subspace-check N` dumps, after level frame N,
the state with the subspace flag set (D/sub_before.bin), the port's
CODE_1185F8 load up to its frame loop (sub_after.bin), the same with the
flag cleared (leave_before.bin) and the port's CODE_1186E8 return up to
JMP CODE_1182CE (leave_after.bin). This runs the cartridge's own code
(oracle_level.run_subspace) from each "before" and compares WRAM and VRAM
with the port's "after", skipping the stack page and VRAM DMAed out of it.

    py -3.13 Tools/Smb2uIndex/subspace_check.py D
"""

import glob
import os
import sys

import cpu65816
import decode_sweep
import oracle_level

HERE = os.path.dirname(os.path.abspath(__file__))


def check(rom, d, name, leave):
    before = open(os.path.join(d, name + "_before.bin"), "rb").read()
    after = open(os.path.join(d, name + "_after.bin"), "rb").read()
    try:
        m = oracle_level.run_subspace(rom, before, leave)
    except cpu65816.Stop as e:
        print("%s: oracle stopped: %s" % (name, e))
        return False
    port = after[:0x20000]
    wdiffs = [i for i in range(0x20000) if port[i] != m.wram[i] and i not in decode_sweep.STACK]
    vram = after[0x22000:0x32000]
    vdiffs = [i for i in range(0x10000) if vram[i] != m.vram[i] and i not in m.vram_from_stack]
    if not wdiffs and not vdiffs:
        print("%s: identical (%d instructions)" % (name, m.steps))
        return True
    if wdiffs:
        i = wdiffs[0]
        print("%s: WRAM %d bytes differ, first $%06X (oracle %02X port %02X)"
              % (name, len(wdiffs), 0x7E0000 + i, m.wram[i], port[i]))
        for i in wdiffs[:24]:
            print("    $%06X oracle %02X port %02X" % (0x7E0000 + i, m.wram[i], port[i]))
    if vdiffs:
        i = vdiffs[0]
        print("%s: VRAM %d bytes differ, first word $%04X (oracle %02X port %02X)"
              % (name, len(vdiffs), i >> 1, m.vram[i], vram[i]))
    return False


def main():
    d = sys.argv[1]
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    ok = check(rom, d, "sub", False)
    ok = check(rom, d, "leave", True) and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
