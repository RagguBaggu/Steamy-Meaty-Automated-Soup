#!/usr/bin/env python3
"""M2 Unit 1's sweep: the port's level decoder against the cartridge's on
every level and sublevel.

    Smb2uProbe --shell --frames 700 --press 250:S --press 470:A --decode-sweep DIR
    py -3.13 Tools/Smb2uIndex/decode_sweep.py DIR [--load] [--poke A:V ...] [--poke-late A:V ...]

For each DIR/LLL_S_after.bin the probe wrote, this takes DIR/base.bin (the
state at the level loader's start), sets the same level, world and
sublevel, runs the cartridge's CODE_12F240 x4 / CODE_12F4F1 / CODE_12FAD5
in cpu65816 (oracle_level.run_decoder) and compares all 128 KB of WRAM
except the stack page, which the port does not emulate. `--poke` (hex,
the same list given to the probe's --decode-poke) sets further WRAM bytes
in every case, to reach the paths the base state leaves unexercised;
`--poke-late` (the probe's --decode-poke-late) sets them after the terrain
pass, just before CODE_12FAD5.

--layer2 (M2 Unit 3a) checks `Smb2uProbe --layer2-sweep DIR`: CODE_12FD9A,
the Layer 2 background decoder, once per level (oracle_level.run_layer2).

--stream (M2 Unit 3b) checks `Smb2uProbe --stream-sweep DIR`: the Layer 2
decode, the loader, and the streaming loop (columns or rows)
(oracle_level.run_stream), comparing WRAM and VRAM like --load.

--entry (M2 Unit 4) checks `Smb2uProbe --entry-sweep DIR`: CODE_118921 and
the loader CODE_1181A8 up to the main loop (oracle_level.run_entry), every
VBlank wait released at once; WRAM and VRAM like --load.

--load (M2 Unit 2) checks `Smb2uProbe --load-sweep DIR` instead: the
terrain pass plus the level loader's graphics half (oracle_level.run_loader,
--poke-late applying just before it), comparing VRAM as well as WRAM.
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
    load = layer2 = stream = entry = False
    args = sys.argv[2:]
    while args:
        if args[0] == "--load":
            load = True
            args = args[1:]
        elif args[0] == "--stream":
            stream = load = True  # compares VRAM like --load
            args = args[1:]
        elif args[0] == "--entry":
            entry = load = True  # compares VRAM like --load
            args = args[1:]
        elif args[0] == "--layer2":
            layer2 = True
            args = args[1:]
        elif args[0] in ("--poke", "--poke-late") and len(args) > 1:
            a, v = args[1].split(":")
            a = int(a, 16)
            (pokes if args[0] == "--poke" else late).append((a - 0x7E0000 if a >= 0x7E0000 else a, int(v, 16)))
            args = args[2:]
        else:
            sys.exit("unknown argument %s" % args[0])
    rom = cpu65816.load_rom(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0])
    base = bytearray(open(os.path.join(d, "base.bin"), "rb").read())
    bad = 0
    stack_images = 0
    cases = sorted(p for p in glob.glob(os.path.join(d, "*_after.bin")) if not p.endswith("_vafter.bin"))
    for path in cases:
        level, sub = map(int, re.match(r"(\d+)_(\d+)_after", os.path.basename(path)).groups())
        snap = bytearray(base)
        snap[LEVEL], snap[WORLD], snap[SUBLEVEL] = level, level // 3 if level < 18 else 6, sub
        for a, v in pokes:
            snap[a] = v
        try:
            run = (oracle_level.run_entry if entry else
                   oracle_level.run_stream if stream else
                   oracle_level.run_loader if load else
                   oracle_level.run_layer2 if layer2 else oracle_level.run_decoder)
            m = run(rom, bytes(snap), late)
        except cpu65816.Stop as e:
            print("level %2d sublevel %d: oracle stopped: %s" % (level, sub, e))
            bad += 1
            continue
        dump = open(path, "rb").read()
        port = dump[:0x20000]
        diffs = [i for i in range(0x20000) if port[i] != m.wram[i] and i not in STACK]
        if load:
            vram = dump[0x22000:0x32000]
            # VRAM that a DMA copied out of the stack page is excluded, like
            # the stack page itself: several sublevels have a zero graphics
            # pick, so CODE_1385DA uploads WRAM $0000-$07FF (the live stack
            # included) into a tile slot.
            vdiffs = [i for i in range(0x10000) if vram[i] != m.vram[i] and i not in m.vram_from_stack]
            if m.vram_from_stack:
                stack_images += 1
            if vdiffs:
                bad += 1
                print("level %2d sublevel %d: VRAM %d bytes differ, first word $%04X (oracle %02X port %02X)"
                      % (level, sub, len(vdiffs), vdiffs[0] >> 1, m.vram[vdiffs[0]], vram[vdiffs[0]]))
                if diffs:
                    i = diffs[0]
                    print("    and WRAM %d bytes, first $%06X (oracle %02X port %02X)"
                          % (len(diffs), 0x7E0000 + i, m.wram[i], port[i]))
                continue
        tiles = sum(1 for b in m.wram[0x2000:0x9000] if b != 0x40)
        if diffs:
            bad += 1
            i = diffs[0]
            print("level %2d sublevel %d: %6d bytes differ, first $%06X (oracle %02X port %02X)"
                  % (level, sub, len(diffs), 0x7E0000 + i, m.wram[i], port[i]))
        else:
            print("level %2d sublevel %d: identical (%d instructions, %d metatiles)"
                  % (level, sub, m.steps, tiles))
    if load:
        print("(%d cases DMA the stack page into VRAM; those bytes are not compared)" % stack_images)
    print("%d cases, %d differing" % (len(cases), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
