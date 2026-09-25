#!/usr/bin/env python3
"""Player frames at the level's special tiles, on the cartridge's own code (M4).

    py -3.13 Tools/Smb3Probe/player_targets.py OUT --from LOADSWEEP [--per-kind N] [--frames N]
    build/.../Smb3Probe.exe --oracle-replay OUT
    py -3.13 Tools/Smb3Probe/oracle_check.py OUT

player_trajectory.py's scripts and random drops cover the player's frame
broadly but almost never land on the few tiles that start the rarer paths:
an enterable pipe (most SMB3 pipes are not), a vine, a throw block. This
finds them. For each horizontal level in a `--load-phase` sweep, the
cartridge's own tile reader (CODE_209FA5, $209FE0, the one the player's
probes use) is asked for the tile at every 16x16 cell of screens 0-14, and
at each target tile (up to --per-kind per kind per level) the player is
placed and driven:

  pipe   tiles $AD-$B0 (CODE_23DB6B's down-pipe tops): dropped two tiles
         above, at five X offsets, Down held
  side   tiles $B5 and $BF (CODE_23DB20's): walked into from the left and
         the right, and from below with Up
  vine   tile $85 (CODE_23C6F5's): placed on it, Up held, then Down
  block  tile $32 (CODE_23D4C9's throw block): standing beside it, pushing
         into it, Y pressed on the fourth frame

Then --frames frames (default 32) of the level loop's player half run as in
player_trajectory.py, and every frame's state before CODE_23BFA7 is written
as OUT/rt_target_<level>_<kind><n>_<frame>/ with the cartridge's result
cached. Every frame is kept: these are one-frame events.
"""
import glob
import multiprocessing
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import oracle_check as oc  # noqa: E402
import player_trajectory as pt  # noqa: E402

B, Y, UP, DOWN, LEFT, RIGHT = pt.B, pt.Y, pt.UP, pt.DOWN, pt.LEFT, pt.RIGHT
TILE_READER = 0x209FE0  # CODE_209FA5 (JSL)


def tile_at(m, page, y, screen, x):
    m.wram[0x0C], m.wram[0x0D], m.wram[0x0E], m.wram[0x0F] = page, y, screen, x
    pt.enter(m, 0x21)
    m.run(TILE_READER, max_steps=100_000)
    return m.wram[0xB3]


def find_targets(m, per_kind):
    found = {"pipe": [], "side": [], "vine": [], "block": []}
    for screen in range(15):
        for page in (0, 1):
            for row in range(16):
                for col in range(16):
                    t = tile_at(m, page, row * 16, screen, col * 16)
                    kind = ("pipe" if 0xAD <= t <= 0xB0 else "side" if t in (0xB5, 0xBF) else
                            "vine" if t == 0x85 else "block" if t == 0x32 else None)
                    if kind and len(found[kind]) < per_kind:
                        found[kind].append((screen * 256 + col * 16, page * 256 + row * 16))
    return found


def episodes(found):
    """(name, x, y, input(f)) for each target."""
    out = []
    for i, (x, y) in enumerate(found["pipe"]):
        for k, dx in enumerate((-8, -4, 0, 4, 8)):
            out.append(("pipe%d%d" % (i, k), x + dx, y - 0x20, lambda f: DOWN))
    for i, (x, y) in enumerate(found["side"]):
        out.append(("sideL%d" % i, x - 0x10, y, lambda f: RIGHT))
        out.append(("sideR%d" % i, x + 0x10, y, lambda f: LEFT))
        out.append(("sideU%d" % i, x, y + 0x10, lambda f: UP))
    for i, (x, y) in enumerate(found["vine"]):
        out.append(("vine%d" % i, x, y - 8, lambda f: UP if f < 16 else DOWN))
    for i, (x, y) in enumerate(found["block"]):
        out.append(("blockL%d" % i, x - 0x0E, y, lambda f: RIGHT | (Y if f >= 4 else 0)))
        out.append(("blockR%d" % i, x + 0x0E, y, lambda f: LEFT | (Y if f >= 4 else 0)))
    return out


def place(m, x, y):
    x = max(0, x)
    m.wram[0x43], m.wram[0x5E] = x >> 8, x & 0xFF
    m.wram[0x55], m.wram[0x70] = (y >> 8) & 0xFF, y & 0xFF
    cam = max(0, x - 0x80)
    m.wram[0x0210], m.wram[0x0211], m.wram[0x12] = cam & 0xFF, cam >> 8, cam >> 8
    m.wram[0x9D] = m.wram[0x8B] = 0


def level_job(job):
    src, out, per_kind, frames = job
    level = os.path.basename(src)[len("rt_level_"):]
    io = bytearray(oc.load(src, "io.bin"))
    base = pt.machine(oc.load(src, "cart_wram.bin"), oc.load(src, "cart_vram.bin"), oc.load(src, "cart_cgram.bin"),
                      oc.load(src, "cart_oam.bin"), io)
    if base.wram[0x0425]:
        return level, 0, "vertical, skipped"
    try:
        pt.frame_before_player(base, 0)  # the first frame places the player
        pt.enter(base, 0x21)
        base.run(0x23BFA7, max_steps=100_000_000)
        scan = pt.machine(bytes(base.wram), bytes(base.vram), bytes(base.cgram), bytes(base.oam), io)
        found = find_targets(scan, per_kind)
    except (oc.cpu65816.Stop, ValueError, KeyError, IndexError) as e:
        return level, 0, "stopped: %s" % e
    written = 0
    for name, x, y, pad in episodes(found):
        m = pt.machine(bytes(base.wram), bytes(base.vram), bytes(base.cgram), bytes(base.oam), io)
        place(m, x, y)
        for f in range(frames):
            try:
                pt.frame_before_player(m, pad(f))
            except (oc.cpu65816.Stop, ValueError, KeyError, IndexError):
                break
            d = os.path.join(out, "rt_target_%s_%s_%02d" % (level, name, f))
            os.makedirs(d, exist_ok=True)
            pt.write(os.path.join(d, "pre_wram.bin"), m.wram)
            pt.write(os.path.join(d, "pre_vram.bin"), m.vram)
            pt.write(os.path.join(d, "pre_cgram.bin"), m.cgram)
            pt.write(os.path.join(d, "pre_oam.bin"), m.oam)
            pt.write(os.path.join(d, "io.bin"), io)
            with open(os.path.join(d, "vmain.txt"), "w") as v:
                v.write("%02X\n" % m.vmain)  # VMAIN is write-only: carried apart
            with open(os.path.join(d, "kind.txt"), "w") as k:
                k.write("routine 23BFA7 rtl exact\n")
            cart, stop = oc.run_cartridge(d)
            written += 1
            if stop is not None:
                break
            m = pt.machine(*cart[:4], io)
            vm = os.path.join(d, "cart_vmain.txt")
            if os.path.exists(vm):
                m.vmain = int(open(vm).read().split()[0], 16)
    counts = ", ".join("%s %d" % (k, len(v)) for k, v in found.items() if v)
    return level, written, counts


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        sys.exit(__doc__)
    out = args[0]
    opts = {"--from": None, "--per-kind": "3", "--frames": "32"}
    i = 1
    while i < len(args):
        if args[i] not in opts or i + 1 >= len(args):
            sys.exit(__doc__)
        opts[args[i]] = args[i + 1]
        i += 2
    levels = sorted(d for d in glob.glob(os.path.join(opts["--from"], "rt_level_*"))
                    if os.path.exists(os.path.join(d, "cart_wram.bin")))
    os.makedirs(out, exist_ok=True)
    jobs = [(src, out, int(opts["--per-kind"]), int(opts["--frames"])) for src in levels]
    total = 0
    with multiprocessing.Pool() as pool:
        for level, written, note in pool.imap_unordered(level_job, jobs):
            total += written
            if written:
                print("%s: %d states (%s)" % (level, written, note), flush=True)
    print("wrote %d states to %s" % (total, out))


if __name__ == "__main__":
    main()
