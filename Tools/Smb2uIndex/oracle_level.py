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


def defs():
    """Ram:: addresses by name, from the port's generated Defs.h."""
    import re
    text = open(os.path.join(HERE, "..", "..", "Source", "Games", "SMB2U", "Generated", "Defs.h")).read()
    return {m.group(1): int(m.group(2), 16)
            for m in re.finditer(r"uint32_t (\w+) = (0x[0-9A-F]+);", text)}


def machine(rom, snapshot):
    """A Machine at the level loader's start: WRAM, SRAM, and -- when the
    snapshot carries them (Smb2uProbe dumps from M2 Unit 2 on) -- VRAM and
    CGRAM after them, then the DMA channel registers (Unit 3 on: the
    loader's VRAM fills inherit a channel's source bank)."""
    wram, sram = snapshot[:0x20000], snapshot[0x20000:0x22000]
    m = cpu65816.Machine(rom, wram, sram)
    if len(snapshot) >= 0x32200:
        m.load_ppu(snapshot[0x22000:0x32000], snapshot[0x32000:0x32200])
    if len(snapshot) >= 0x32280:  # the DMA channel registers, $4300-$437F
        for ch in range(8):
            m.dma[ch][:] = snapshot[0x32200 + ch * 16:0x32200 + ch * 16 + 16]
    if len(snapshot) >= 0x32284:  # what the APU ports read back, $2140-$2143
        for i in range(4):
            m.regs[0x2140 + i] = snapshot[0x32280 + i]
    if len(snapshot) >= 0x32289:  # the level frame's registers: A, X, Y, C, B
        a, x, y, c, b = snapshot[0x32284:0x32289]
        m.a, m.x, m.y = (b << 8) | a, x, y
        m.p = (m.p | cpu65816.FLAG_C) if c else (m.p & ~cpu65816.FLAG_C)
    return m


def run_loader(rom, snapshot, late_pokes=()):
    """M2 Unit 2's sequence: the terrain pass as run_decoder does it, then
    CODE_1181A8 from CODE_1181E0 on, as the loader calls it, up to
    SMB2U_UploadLayer3Graphics. Left out, on both sides: the sprite list
    (SMB2U_BufferSpriteListData, M3), and the NMI enable, the VBlank wait
    and CODE_118890 before the Layer 3 upload."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    hooks = _hooks()
    _terrain(m, hooks)
    _loader(m, hooks, late_pokes)
    return m


def run_stream(rom, snapshot, late_pokes=()):
    """M2 Unit 3b's sequence: the preview's Layer 2 decode (CODE_12FD9A),
    run_loader's, then the loader's streaming loop -- CODE_118257 on a
    horizontal level, CODE_11833B on a vertical one -- up to where it
    leaves ($11829F / $118371, after `LDA $13 / BEQ`)."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    hooks = _hooks()
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run(addr("CODE_12FD9A"), hooks=hooks)
    _terrain(m, hooks)
    _loader(m, hooks, late_pokes)
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    if m.wram[defs()["Level_IsHorizontalLevelFlag"]]:
        m.run_until(addr("CODE_118257"), 0x11829F, hooks=hooks)
    else:  # CODE_11833B, up to its own `LDA #$81` ($118371)
        m.run_until(addr("CODE_11833B"), 0x118371, hooks=hooks)
    return m


def run_entry(rom, snapshot, late_pokes=()):
    """M2 Unit 4's sequence: CODE_118921 (the preview's hold and exit),
    `LDA #$FF / STA $0547`, then CODE_1181A8 until it reaches either main
    loop (CODE_1182CE, $1182CE; CODE_1183F9, $1183E7). Every WaitForVBlank
    is released at once -- its spin loop ($11802D) sees the NMI's
    `DEC flag` and no VBlank routine runs -- and the M3 routines the
    sequence calls return at once, as the port's stubs do."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    flag = defs()["Global_WaitForVBlankFlag"]

    def release(mm):
        mm.wram[flag] = (mm.wram[flag] - 1) & 0xFF
        mm.pc = 0x8032  # past `LDA flag / BPL -`

    hooks = {0x11802D: release}
    hooks.update(sprite_hooks(rom))
    for a, v in late_pokes:
        m.wram[a] = v
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run_jsr(addr("CODE_118921"), max_steps=50_000_000, hooks=hooks)
    m.wram[0x0547] = 0xFF
    m.pb, m.pc = 0x11, 0x81A8
    m._run_until(lambda: ((m.pb << 16) | m.pc) in (0x1182CE, 0x1183E7), 50_000_000, hooks)
    return m


def run_subspace(rom, snapshot, leave=False):
    """M3 Unit 6: CODE_1185F8 ($1185A0) from the main loop into subspace, up
    to its frame loop CODE_1186D4 ($11867C) -- or, with leave, CODE_1186E8
    ($118690) back out, up to JMP CODE_1182CE. Every WaitForVBlank is
    released at once, as in run_entry, and the untranslated sprite
    routines return at once."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    flag = defs()["Global_WaitForVBlankFlag"]

    def release(mm):
        mm.wram[flag] = (mm.wram[flag] - 1) & 0xFF
        mm.pc = 0x8032

    hooks = {0x11802D: release}
    hooks.update(sprite_hooks(rom))
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.pb, m.pc = 0x11, (0x8690 if leave else 0x85A0)
    stop = 0x1182CE if leave else 0x11867C
    m._run_until(lambda: ((m.pb << 16) | m.pc) == stop, 50_000_000, hooks)
    return m


def exit_pad(n, script=0):
    """The controller at the n-th VBlank wait of a --exit-check run (the
    probe's lambda): script 0 is A (the low byte's bit 7) on every 24th
    wait; 1 is Down at wait 40 and Start at 60 (game over: save and
    continue); 2 is Start at 60 (continue); 3-5 are the pause menu's
    (Tools/Smb2uProbe's ExitPad)."""
    if script == 1:
        return 0x0400 if n == 40 else 0x1000 if n == 60 else 0x0000
    if script == 2:
        return 0x1000 if n == 60 else 0x0000
    if script == 3:  # the pause menu: continue
        return 0x1000 if n == 30 else 0x0000
    if script == 4:  # the pause menu: save and continue
        return 0x0400 if n == 20 else 0x1000 if n == 30 else 0x0000
    if script == 5:  # the pause menu: L+R held, Select (the suicide code)
        return 0x2030 if n == 30 else 0x0030
    if script == 6:  # the ending's pause menu: Down, save and quit
        pads = {10600: 0x1000, 10620: 0x0400, 10640: 0x1000}
        if n in pads:
            return pads[n]
    if script == 7:  # the ending's pause menu: Select twice, row 0 (reset)
        pads = {10600: 0x1000, 10620: 0x2000, 10625: 0x2000, 10640: 0x1000}
        if n in pads:
            return pads[n]
    return 0x0080 if n % 24 == 1 else 0x0000


def run_pause(rom, snapshot, script):
    """M4 Unit 3: the pause menu CODE_11848F ($11846B) up to its jump back
    into a main loop (CODE_1182CE, CODE_1183F9 at $1183E7, CODE_1186D4 at
    $11867C, or -- not allowed -- CODE_118309 at $1182F7 / CODE_118431 at
    $11840D), VBlank waits released as in run_level_exit."""
    return run_level_exit(rom, snapshot, script, start=0x11846B,
                          stops=(0x1182CE, 0x1183E7, 0x11867C, 0x1182F7, 0x11840D))


def run_level_exit(rom, snapshot, script=0, start=0x118B31, stops=(0x118192, 0x118172, 0x11816B),
                   checkpoints=None):
    """M4 Unit 1: CODE_118B8D ($118B31) with ExitLevelAction set, up to the
    jump back into the level start (CODE_118192 or CODE_118172). Every
    WaitForVBlank -- the global one and the title/warp-zone/game-over one
    ($14F924) -- is released at once, with exit_pad(n) on the joypad
    registers at the n-th."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    flag = defs()["Global_WaitForVBlankFlag"]
    count = [0]

    def release(pc):
        def hook(mm):
            count[0] += 1
            if checkpoints is not None and count[0] in checkpoints:
                # M5: the state at the wait itself (flag still 0).
                checkpoints[count[0]] = (bytes(mm.wram), bytes(mm.vram), bytes(mm.sram))
                if count[0] == max(checkpoints):
                    raise cpu65816.Stop("checkpoint %d" % count[0])
            mm.wram[flag] = (mm.wram[flag] - 1) & 0xFF
            pad = exit_pad(count[0], script)
            for base in (0x4218, 0x421A):
                mm.regs[base] = pad & 0xFF
                mm.regs[base + 1] = pad >> 8
            mm.pc = pc
        return hook

    # The global wait, the title/warp-zone/game-over one, and the ending's
    # two (parts 1-2 at $129201, part 3 at $13E71D).
    hooks = {0x11802D: release(0x8032), 0x14F924: release(0xF929),
             0x129201: release(0x9206), 0x13E71D: release(0xE722)}
    hooks.update(sprite_hooks(rom))
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.pb, m.pc = start >> 16, start & 0xFFFF
    # By default CODE_118192 / CODE_118172 (the level cleared, the warp
    # zone) or CODE_11816B (game over).
    m._run_until(lambda: ((m.pb << 16) | m.pc) in stops, 200_000_000, hooks)
    return m


# The sprite engine's dispatch (M3 Unit 4): every routine its four tables
# point at -- the status routines, the generators, the init routines and
# the per-sprite status-1 routines -- plus the routines it calls directly,
# returns at once here unless the port translates it. IMPLEMENTED must name
# exactly the dispatch targets Source/Games/SMB2U/Sprites.cpp handles.
SPRITE_TABLES = ((0x129D56, 10), (0x129D13, 4), (0x129EEC, 0x47), (0x12A93D, 0x47))
SPRITE_DIRECT = ()
# The sprites SMB2U_GenericSpriteGraphicsRt_Main hands to their own drawing
# (its JMP operands, read off the cartridge).
SPRITE_OWN_DRAW = (0x12C885, 0x12C331, 0x12C4A2, 0x12D8FE, 0x12C68E, 0x12C1A1,
                   0x12D50D, 0x12D209, 0x12DC2A, 0x12D5D6, 0x12CED0,
                   0x12C8FD, 0x12CAB7, 0x12BCE9, 0x12C6E5, 0x12D1A8)
IMPLEMENTED = {
    0x129D20,  # SMB2U_NorSprStatus00_EmptySlot
    0x129D1B,  # SMB2U_GenSpr49_TurnOffGenerators
    0x129F96,  # CODE_129F9D, the default init
    0x12A84C,  # SMB2U_NorSprStatus01_Normal
    0x12A024, 0x12A164, 0x12A2BF, 0x12A483,  # statuses 02-05
    0x12A6AB, 0x12A276, 0x12A1AC, 0x12A0C2,  # statuses 06-09
    0x12B4D1,  # the walkers, IDs $01-$07
    0x12AC85, 0x12B41A, 0x12B43E,  # CODE_12AC8B init, the Ninjis
    0x12AE5D, 0x12BA59, 0x12BA64,  # the Hoopster, the falling log
    0x12B027, 0x12B038, 0x12B05E, 0x12B064,  # coin, 1-up, crystal, mushroom/stopwatch
    0x12B0D3, 0x12B0D6, 0x12B13D,  # key, bomb, vegetables
    0x12AC11, 0x12B46E, 0x12AEC3,  # star, Beezos, heart
    0x12B151, 0x12B7BA, 0x12B717,  # potion, door, mushroom block/POW
    0x12AE26, 0x12AF56, 0x12B2F3,  # Trouter, Birdo, bullet/egg
    0x12ABAA, 0x12ABCA, 0x12AE10, 0x12AF2D,  # key, crystal, Trouter, Birdo inits
    0x12AC8D, 0x12AC78,  # the Hawkmouth, its init
    0x12B9E9,  # the Koopa shell
    # M4 group A (SpritesM4A.inc): world 1's remaining enemies.
    0x129FE3, 0x12A00F, 0x12B373,  # Yellow Beezo init, Phanto
    0x12A9D3, 0x12A9E3,  # the Sparks
    0x12CCBA, 0x12CCC5, 0x12CD44,  # the Cobrats
    0x12AACE, 0x12A01C, 0x12B4A3,  # the fireball, the Bob-omb
    0x12C613, 0x12C68E, 0x12C4F6, 0x12C6E5,  # Pidgit and the magic carpet
    # M4 group B (SpritesM4B.inc): Mouser, Tryclyde, Pokey, the Pansers,
    # the Albatoss and Yellow Beezo generators.
    0x12C7F8, 0x12C808, 0x12C885,  # Mouser
    0x12CA80, 0x12CA91, 0x12CAB7,  # Tryclyde
    0x12CDE8, 0x12CDF0, 0x12CED0,  # Pokey
    0x12AB21, 0x12AB19,  # the Pansers
    0x12AA48, 0x12AA79,  # generators $47, $48
    # M4 group C (SpritesM4C.inc): worlds 3-4's enemies.
    0x12C97A, 0x12C8FD, 0x12C1A1,  # Ostro, its draw, Porcupo's draw
    0x12B27D, 0x12B276, 0x12B29D, 0x12BCE9,  # the Albatosses
    0x12D796, 0x12A9CB, 0x12AC25,  # Flurry, the spawning vases
    0x12D440, 0x12D50D, 0x12B2E6,  # the Autobomb and its fireball
    0x12D595, 0x12D59D, 0x12D5D6,  # the water spout
    # M4 group D (SpritesM4D.inc): the late bosses, the rocket, the veggie
    # generator.
    0x12D2FD, 0x12D30A, 0x12D3C4, 0x12D209,  # Fryguy and the Mini Fryguys
    0x12C270, 0x12C286, 0x12C331, 0x12C469, 0x12C4A2,  # Clawgrip and his rock
    0x12D800, 0x12D809, 0x12D8FE,  # the Hawkmouth boss
    0x12DB43, 0x12DB51, 0x12DC2A, 0x12DC1C,  # Wart and his bubbles
    0x12CFC3, 0x12D1A8, 0x12DAF6,  # the rocket, the veggie generator
}


def sprite_hooks(rom):
    reader = cpu65816.Machine(rom)
    targets = set(addr(name) for name in SPRITE_DIRECT) | set(SPRITE_OWN_DRAW)
    for table, count in SPRITE_TABLES:
        for i in range(count):
            targets.add(0x120000 | reader.read(table + 2 * i) | (reader.read(table + 2 * i + 1) << 8))
    return {t: (lambda mm: mm.return_rts()) for t in targets - IMPLEMENTED}


def _loader(m, hooks, late_pokes):
    d = defs()
    for a in (0x02B8, 0x0776, d["Level_WaitBeforeRestoringPreviousMusicTimer"],
              d["Player_BobombAndBrownDoorState"], d["Player_DoorTypeBeingEntered"]):
        m.wram[a] = 0
    m.wram[0x0100] = 0x80
    m.wram[0x0217] = 0x80
    for a, v in late_pokes:
        m.wram[a] = v

    def jsl(name):
        m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
        m.run(addr(name), hooks=hooks)
    for name in ("SMB2U_UploadGiantTreeOrIceRockFGGraphicsHack_Main", "CODE_1385DA",
                 "CODE_14F64A", "CODE_12FAD5", "SMB2U_LoadLayer2BGHeader_Main",
                 "SMB2U_HandleLevelDataHacks_Main", "CODE_14F500"):
        jsl(name)
    # CODE_118218: the BG mode mirror, Mode 1 with BG3 priority indoors.
    m.wram[d["Global_BGModeAndTileSizeSetting"]] = 0x09 if m.wram[d["Level_IsAnInteriorAreaFlag"]] else 0x01
    for name in ("SMB2U_BufferLevelPalette_Main", "CODE_14D0F2",
                 "SMB2U_UploadBossSpriteGraphics_Main", "CODE_14F9F0", "CODE_14F9A0",
                 "SMB2U_UploadLayer3Graphics_Main"):
        jsl(name)


def _hooks():
    def wait_hook(mm):
        raise cpu65816.Stop("the decoder waited for VBlank -- not expected")
    return {addr("SMB2U_WaitForVBlankRt_Global_Main"): wait_hook}


def _terrain(m, hooks):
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


def run_layer2(rom, snapshot, late_pokes=()):
    """M2 Unit 3a: CODE_12FD9A, the Layer 2 background decoder (every
    sublevel of the level into $7F2000), as CODE_118921 calls it."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    for a, v in late_pokes:
        m.wram[a] = v
    m.p = cpu65816.FLAG_M | cpu65816.FLAG_X
    m.run(addr("CODE_12FD9A"), hooks=_hooks())
    return m


def run_decoder(rom, snapshot, late_pokes=()):
    """M2 Unit 1's sequence: the terrain pass, then CODE_12FAD5 and the
    level-data hacks (SMB2U_LoadLayer2BGHeader, which runs between them on
    the cartridge, writes nothing they read)."""
    m = machine(rom, snapshot)
    m.db, m.d, m.s = 0x11, 0x0000, 0x01FF
    hooks = _hooks()
    _terrain(m, hooks)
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
