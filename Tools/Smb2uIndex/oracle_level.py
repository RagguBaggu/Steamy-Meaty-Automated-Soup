#!/usr/bin/env python3
"""Run the cartridge's own level decoder on a port snapshot (M2 Unit 1's oracle).

    py -3.13 Tools/Smb2uIndex/oracle_level.py SNAPSHOT [--out EXPECTED.bin]
            [--compare PORT_AFTER.bin]

SNAPSHOT is `Smb2uProbe --snapshot`'s WRAM+SRAM at the level loader's start.
From it -- with $0768 INCed around the first two steps, as CODE_118921 does
on entering a new level -- this runs -- in the cartridge's own machine code, via cpu65816 --
the two decode phases exactly as the game does:

  1. the buffer clear spread over the preview's fade-out (CODE_12F4D0 calls
     CODE_12F240 once per fade step with brightness 15/13/11/9, i.e. X =
     brightness ^ $0F = 0/2/4/6: $7E2000-$7E8FFF <- $40, $7E9000-$7EFFFF <- 0),
  2. CODE_12F4F1: every sublevel's terrain, then the bank-$15 passes and
     1-1's hard-coded column,
  3. CODE_12FAD5: the current sublevel's header and load-time objects,
  4. SMB2U_HandleLevelDataHacks: the loader's fix-ups (it runs after
     SMB2U_LoadLayer2BGHeader, which writes nothing they read),

and writes the resulting 128 KB of WRAM (--out). With --compare it diffs
that against the port's WRAM after the same steps (a file in the same
format) region by region -- all but the stack page $0100-$01FF, where the
interpreter's JSR/PHA pushes land and the port (native calls) writes
nothing. `decode_sweep.py` does the same for every level and sublevel.
"""
import argparse
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cpu65816  # noqa: E402

LABELS = json.load(open(os.path.join(HERE, "labels.json")))


def addr(name):
    return int(LABELS[name]["smas_u"][1:], 16)


def run_decoder(rom, snapshot, late_pokes=()):
    wram, sram = snapshot[:0x20000], snapshot[0x20000:0x22000]
    m = cpu65816.Machine(rom, wram, sram)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X

    def wait_hook(mm):
        raise cpu65816.Stop("the decoder waited for VBlank -- not expected")
    hooks = {addr("SMB2U_WaitForVBlankRt_Global_Main"): wait_hook}

    # CODE_118921: INC $0768 (a new level) before CODE_12F4D0, STZ after.
    m.wram[0x0768] = (m.wram[0x0768] + 1) & 0xFF
    saved_fe = m.wram[0xFE]
    for x in (0, 2, 4, 6):  # CODE_12F240, once per fade step
        m.wram[0xFE] = x ^ 0x0F
        m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
        m.run_jsr(addr("CODE_12F240"), hooks=hooks)
    m.wram[0xFE] = saved_fe

    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run_jsr(addr("CODE_12F4F1"), hooks=hooks)
    m.wram[0x0768] = 0
    for a, v in late_pokes:  # state a sublevel load has and the terrain pass never does
        m.wram[a] = v
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run(addr("CODE_12FAD5"), hooks=hooks)
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run(addr("SMB2U_HandleLevelDataHacks_Main"), hooks=hooks)
    return m


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("snapshot")
    ap.add_argument("--out")
    ap.add_argument("--compare")
    args = ap.parse_args()

    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    snap = open(args.snapshot, "rb").read()
    m = run_decoder(rom, snap)

    buf = m.wram[0x2000:0x9000]
    print("oracle: %d instructions; low buffer $7E2000-$7E8FFF: %d of %d metatiles not $40"
          % (m.steps, sum(1 for b in buf if b != 0x40), len(buf)))
    print("  unknown register reads: %s" % (sorted("$%04X" % r for r in m.unknown_reads) or "none"))
    if args.out:
        open(args.out, "wb").write(bytes(m.wram))
        print("wrote", args.out)
    if args.compare:
        port = open(args.compare, "rb").read()[:0x20000]
        regions = [("low WRAM $0000-$00FF", 0x0000, 0x0100),
                   ("low WRAM $0200-$1FFF", 0x0200, 0x2000),
                   ("Map16 low $7E2000-$7E8FFF", 0x2000, 0x9000),
                   ("Map16 high $7E9000-$7EFFFF", 0x9000, 0x10000),
                   ("bank $7F", 0x10000, 0x20000)]
        worst = 0
        for name, a, b in regions:
            diffs = [i for i in range(a, b) if port[i] != m.wram[i]]
            worst = max(worst, len(diffs))
            first = ", first at $%05X (oracle %02X port %02X)" % (
                0x7E0000 + diffs[0], m.wram[diffs[0]], port[diffs[0]]) if diffs else ""
            print("  %-28s %6d bytes differ%s" % (name, len(diffs), first))
        return 1 if worst else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
