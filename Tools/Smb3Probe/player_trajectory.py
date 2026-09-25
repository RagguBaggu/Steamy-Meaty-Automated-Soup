#!/usr/bin/env python3
"""Player trajectories on the cartridge's own code, as oracle states (M4).

    py -3.13 Tools/Smb3Probe/player_trajectory.py OUT --from LOADSWEEP
        [--frames N] [--every K] [--script NAME[,NAME...]] [--level SUBSTR]
        [--powers P[,P...]] [--scatter N [--hold BUTTONS]] [--limit N] [--per-tileset N] [--jobs J]
    build/.../Smb3Probe.exe --oracle-replay OUT
    py -3.13 Tools/Smb3Probe/oracle_check.py OUT

The level engine (CODE_23BFA7, the player) is checked one frame at a time,
and a frame is only as good as the state it starts from: a player standing
at a level's start exercises little of it. So the states come from the
cartridge: from each level's state after the load (a `--oracle-levels
--load-phase` sweep's cached cartridge results, rt_level_*/cart_*), the
cartridge's own code runs N frames of the level loop's player half on the
65816 oracle --

    SMB3_PollJoypadInputs_Main ($20FB5E; the VBlank's, with the script's
        buttons on $4218-$421B), SMB3_GetRand_Main ($22E103), the frame
        counter ($15, the VBlank tail's INC), SMB3_ResetSpriteOAMRt_Main
        ($22E0A9), $0780/$0781 cleared, and CODE_23BFA7 --

and every K-th frame's state before CODE_23BFA7 is written as
OUT/rt_player_<level>_<script>_p<power>_<frame>/ (pre_*, io.bin, kind.txt
"routine 23BFA7 rtl exact"), with the cartridge's result already cached
(cart_*), so oracle_check.py only runs the comparison. `Smb3Probe
--oracle-replay` runs the port's CODE_23BFA7 from each.

No sprites run (M5), so no enemy is ever spawned; the status bar and
column loader are left out (they do not feed the player). Every state is a
state the cartridge itself reached, so a DIFFER is a real divergence at
that frame, whatever came before it.

The scripts (the controller, frame by frame; A and X double for B and Y in
SMAS's default controller setting, so only B and Y are used):
  run     right with Y held, a full jump every 64 frames
  walk    right, short hops, a crouch
  back    run left, then right, with jumps both ways
  still   nothing, then crouch, look up, and a jump in place
  random  a seeded button soup, changing every 6-20 frames

--scatter N: instead of the scripts, N episodes per level and power: after
the first frame the player is dropped at a random spot (screen 0-9, either
Y page, the camera following, star power one time in eight) and random
held buttons change every 8 frames -- so the frames land on pipes (Down),
doors (Up), blocks overhead, vines and slopes the scripts never reach.
--shoe 1 also puts him in the Kuribo's shoe ($0577), which only a sprite
gives him in the game.
With --hold BUTTONS (letters B Y U D L R) the buttons are held the whole
episode instead and the player drops from just above the ground (Y page
1, $00-$6F), so he lands within a few frames and
stays on whatever is under him with them held: D takes pipes, U vines and
doors, RY/LY pull throw blocks.

--powers: the power-up each trajectory starts with, staged in $0747/$0748
(what CODE_23C0CD copies into $BB on the first frame): 0 small, 1 big,
2 fire, 3 raccoon, 4 frog, 5 tanooki, 6 hammer; 8 is the P-wing (raccoon
with the map's $0429 = 8, which fills the P-meter).
"""
import glob
import multiprocessing
import os
import random
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import oracle_check as oc  # noqa: E402

B, Y, SEL, START, UP, DOWN, LEFT, RIGHT = 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01


def script_run(f, rng):
    return RIGHT | Y | (B if f % 64 < 24 else 0)


def script_walk(f, rng):
    p = f % 120
    if p < 60:
        return RIGHT | (B if p % 30 < 6 else 0)
    if p < 80:
        return DOWN
    return RIGHT | (B if p < 90 else 0)


def script_back(f, rng):
    p = f % 160
    if p < 70:
        return LEFT | Y | (B if p % 40 < 16 else 0)
    return RIGHT | Y | (B if p % 40 < 20 else 0)


def script_still(f, rng):
    p = f % 100
    if p < 20:
        return 0
    if p < 45:
        return DOWN
    if p < 60:
        return UP
    return B if p < 80 else 0


def script_random(f, rng):
    if f == 0 or rng.state_until <= f:
        rng.state_until = f + rng.randint(6, 20)
        rng.state = rng.choice([0, RIGHT, RIGHT | Y, LEFT, LEFT | Y, DOWN, UP, B, RIGHT | B, RIGHT | Y | B,
                                LEFT | Y | B, Y, DOWN | Y, RIGHT | DOWN])
    return rng.state


HOLD = None  # --hold, as a button byte
SHOE = False  # --shoe


def script_scatter(f, rng):
    if HOLD is not None:
        return HOLD
    if f == 0 or rng.state_until <= f:
        rng.state_until = f + 8
        rng.state = rng.choice([0, RIGHT, LEFT, DOWN, UP, B, Y, RIGHT | Y, LEFT | Y, RIGHT | B, LEFT | B,
                                RIGHT | Y | B, DOWN | Y, UP | B, DOWN | B, UP | RIGHT, DOWN | RIGHT])
    return rng.state


SCRIPTS = {"run": script_run, "walk": script_walk, "back": script_back, "still": script_still,
           "random": script_random}


def scatter(m, rng):
    """--scatter's staging, after the first frame placed the player: a random
    spot in the level (screen 0-9, any Y on the first two pages), the camera
    $80 to his left, and one time in eight star power."""
    screen, x = rng.randrange(0, 10), rng.randrange(0, 256)
    m.wram[0x43], m.wram[0x5E] = screen, x
    if HOLD is not None:
        m.wram[0x55], m.wram[0x70] = 1, rng.randrange(0x00, 0x70)
    else:
        m.wram[0x55], m.wram[0x70] = rng.randrange(0, 2), rng.randrange(0, 256)
    cam = max(0, screen * 256 + x - 0x80)
    m.wram[0x0210], m.wram[0x0211], m.wram[0x12] = cam & 0xFF, cam >> 8, cam >> 8
    if rng.randrange(8) == 0:
        m.wram[0x0553] = 0xE0
    if SHOE:
        m.wram[0x0577] = 0x01  # Level_Player_InKuriboShoeFlag

IO_JOY = 4          # io.bin: APU ports 0-3, joypads 4-11, DMA 12-139, SRAM from 140
IO_SRAM = 140


def machine(wram, vram, cgram, oam, io):
    m = oc.Oracle(io, oc.ROM, wram=wram, sram=io[IO_SRAM:IO_SRAM + 0x2000])
    m.load_ppu(vram, cgram)
    m.oam = bytearray(oam)
    for ch in range(8):
        m.dma[ch][:] = io[12 + ch * 16:12 + ch * 16 + 16]
    return m


def enter(m, db):
    """Main code's entry, as oracle_check.run_cartridge sets it up on a
    fresh machine (so a frame run here equals one run from its state dir)."""
    m.p = oc.cpu65816.FLAG_M | oc.cpu65816.FLAG_X | oc.cpu65816.FLAG_I
    m.s = 0x1FF
    m.d = 0
    m.db = db
    m.a = 0
    m.x = 0
    m.y = m.wram[0x03]


def frame_before_player(m, buttons):
    """The frame's work up to the JSL CODE_23BFA7, on the cartridge's code."""
    m.joy = bytes([0x00, buttons, 0x00, buttons, 0, 0, 0, 0])
    enter(m, 0x00)
    m.run_jsr(0x20FB5E)                         # SMB3_PollJoypadInputs_Main (RTS)
    enter(m, 0x00)
    m.run(0x22E103)                             # SMB3_GetRand_Main
    m.wram[0x15] = (m.wram[0x15] + 1) & 0xFF    # the VBlank tail's frame counter
    enter(m, 0x21)
    m.run(0x22E0A9)                             # SMB3_ResetSpriteOAMRt_Main
    m.wram[0x0781] = 0
    m.wram[0x0780] = 0


def write(path, data):
    with open(path, "wb") as f:
        f.write(bytes(data))


def trajectory(job):
    global HOLD, SHOE
    src, out, script, power, frames, every, hold, shoe = job
    SHOE = shoe
    if hold:
        HOLD = sum({"B": B, "Y": Y, "U": UP, "D": DOWN, "L": LEFT, "R": RIGHT}[c] for c in hold)
    level = os.path.basename(src)[len("rt_level_"):]
    io = bytearray(oc.load(src, "io.bin"))
    m = machine(oc.load(src, "cart_wram.bin"), oc.load(src, "cart_vram.bin"), oc.load(src, "cart_cgram.bin"),
                oc.load(src, "cart_oam.bin"), io)
    m.wram[0x0747] = m.wram[0x0748] = 3 if power == 8 else power
    if power == 8:
        m.wram[0x0429] = 0x08
    script_name = "%s_p%d" % (script, power)
    rng = random.Random(zlib.crc32((level + script).encode()))
    rng.state_until = 0
    written = 0
    scattered = script.startswith("scatter")
    for f in range(frames):
        buttons = (script_scatter if scattered else SCRIPTS[script])(f, rng)
        if scattered and f == 1:
            scatter(m, rng)
        try:
            frame_before_player(m, buttons)
        except (oc.cpu65816.Stop, ValueError, KeyError, IndexError) as e:
            return "%s %s: frame %d stopped before the player: %s" % (level, script_name, f, e), written
        m.cpu_writes = []
        if f % every == 0:
            d = os.path.join(out, "rt_player_%s_%s_%03d" % (level, script_name, f))
            os.makedirs(d, exist_ok=True)
            write(os.path.join(d, "pre_wram.bin"), m.wram)
            write(os.path.join(d, "pre_vram.bin"), m.vram)
            write(os.path.join(d, "pre_cgram.bin"), m.cgram)
            write(os.path.join(d, "pre_oam.bin"), m.oam)
            write(os.path.join(d, "io.bin"), io)
            with open(os.path.join(d, "kind.txt"), "w") as k:
                k.write("routine 23BFA7 rtl exact\n")
            cart, stop = oc.run_cartridge(d)
            written += 1
            if stop is not None:
                return "%s %s: frame %d: the cartridge stopped: %s" % (level, script_name, f, stop), written
            wram, vram, cgram, oam = cart[:4]
            m = machine(wram, vram, cgram, oam, io)
            continue
        try:
            enter(m, 0x21)
            m.run(0x23BFA7, max_steps=100_000_000)
        except (oc.cpu65816.Stop, ValueError, KeyError, IndexError) as e:
            return "%s %s: frame %d: the cartridge stopped: %s" % (level, script_name, f, e), written
    return None, written


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        sys.exit(__doc__)
    out = args[0]
    opts = {"--from": None, "--frames": "240", "--every": "4", "--script": "run,walk,back,still,random",
            "--level": "", "--limit": "0", "--per-tileset": "0", "--powers": "0", "--scatter": "0", "--hold": "", "--shoe": "0", "--jobs": "0"}
    i = 1
    while i < len(args):
        if args[i] not in opts or i + 1 >= len(args):
            sys.exit("unknown option %s\n%s" % (args[i], __doc__))
        opts[args[i]] = args[i + 1]
        i += 2
    if not opts["--from"]:
        sys.exit(__doc__)
    levels = sorted(d for d in glob.glob(os.path.join(opts["--from"], "rt_level_*"))
                    if opts["--level"] in os.path.basename(d) and os.path.exists(os.path.join(d, "cart_wram.bin")))
    if int(opts["--per-tileset"]):
        # The first N levels of each tileset (the sweep names end _tNN).
        kept, seen = [], {}
        for d in levels:
            t = d.rsplit("_t", 1)[-1]
            seen[t] = seen.get(t, 0) + 1
            if seen[t] <= int(opts["--per-tileset"]):
                kept.append(d)
        levels = kept
    if int(opts["--limit"]):
        levels = levels[:int(opts["--limit"])]
    scripts = opts["--script"].split(",")
    if int(opts["--scatter"]):
        tag = opts["--hold"]
        tag += "shoe" if opts["--shoe"] == "1" else ""
        scripts = ["scatter%s%d" % (tag, k) for k in range(int(opts["--scatter"]))]
    for s in scripts:
        if s.startswith("scatter"):
            continue
        if s not in SCRIPTS:
            sys.exit("no script %s (have %s)" % (s, ", ".join(SCRIPTS)))
    os.makedirs(out, exist_ok=True)
    powers = [int(p) for p in opts["--powers"].split(",")]
    jobs = [(src, out, s, p, int(opts["--frames"]), int(opts["--every"]), opts["--hold"], opts["--shoe"] == "1")
            for src in levels for s in scripts for p in powers]
    n = int(opts["--jobs"]) or None
    total = 0
    with multiprocessing.Pool(n) as pool:
        for k, (problem, written) in enumerate(pool.imap_unordered(trajectory, jobs), 1):
            total += written
            if problem:
                print("  " + problem)
            if k % 20 == 0 or k == len(jobs):
                print("%d/%d trajectories, %d states" % (k, len(jobs), total), flush=True)
    print("wrote %d states to %s" % (total, out))


if __name__ == "__main__":
    main()
