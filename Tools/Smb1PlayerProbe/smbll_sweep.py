"""SMBLL M3 gate: the sprite-list population sweep.

For every world (1-8, 9, A-D) and level, run the Release probe holding
right with several run/jump cadences (star power refreshed so enemies do
not end the run), and keep the cadence that gets furthest. Then check the
port's sprite-list parser against an independent decode of the level's
list from the ROM:

  - the list pointer the port loaded ($00FD-$00FF) is the one the level's
    area resolves to by the ROM tables (worlds A-D's overworld remap
    included);
  - every value the parser's index ($0739) takes is an entry boundary of
    the decoded list (SMB1's M3c parser bug advanced 3 bytes where the ROM
    advances 2, which lands between entries);
  - the sprite IDs the level's slots held are listed per level, next to
    the IDs of the entries the parser passed, for a plausibility read.

    py -3.13 Tools/Smb1PlayerProbe/smbll_sweep.py [report.txt]

Run from the repo root with the windows-release probe built (a run takes
about half a second, so all 52 levels x 6 cadences take a few minutes).
A line ending in PROBLEMS is a failure; ID $00 (the green Koopa) cannot be
told from an empty slot, so it never shows in the slot IDs.
"""
import glob
import os
import subprocess
import sys

REPO = os.getcwd()
# SMAS_PROBE overrides the binary (the WRAM-migration gate runs one preset).
PROBE = os.path.abspath(os.environ.get('SMAS_PROBE') or REPO + '/build/windows-release/Release/Smb1PlayerProbe.exe')
# SMAS_SAVE points the probe at a frozen Save/ directory instead of the live one.
SAVE_ARGS = ['--save', os.environ['SMAS_SAVE']] if os.environ.get('SMAS_SAVE') else []
ROM = open(glob.glob(REPO + '/rom/*.sfc')[0], 'rb').read()
OUT = sys.argv[1] if len(sys.argv) > 1 else None
FRAMES = 3001


def rom(addr):
    return ROM[((addr >> 16) & 0x7F) * 0x8000 + (addr & 0x7FFF)]


def script(run_len, jump_len):
    parts, f = [], 250
    while f < FRAMES:
        parts.append(f"{f}:RY")
        parts.append(f"{f + run_len}:RYB")
        f += run_len + jump_len
    return ','.join(parts)


POKES = []
for t in range(300, FRAMES, 100):
    POKES += ['--poke', f'07AF:FF@{t}']
IDS = [f'{0x1C + s:04X}' for s in range(9)]
RAM = ['0739', '073A', '00FD', '00FE', '00FF', '075F', '075C', '0760', '071A', '000F'] + IDS


def run(world, level, run_len, jump_len):
    out = subprocess.run([PROBE, *SAVE_ARGS, '--smbll', '--world', str(world), '--level', str(level),
                          '--frames', str(FRAMES), '--script', script(run_len, jump_len),
                          *POKES, '--ram', ','.join(RAM)],
                         capture_output=True, text=True, cwd=REPO).stdout.splitlines()
    rows = []
    for line in out:
        f = line.split()
        # Game mode 1 only: the title screen draws 1-1's area behind itself
        # and loads its list first.
        if len(f) == 9 + len(RAM) and f[0].isdigit() and f[2] == '1':
            rows.append([int(x, 16) for x in f[9:]])
    return rows


def expected_pointer(world, level):
    """CODE_0EC374 / CODE_0EC3BD / SMBLL_LoadWorldAToDOverworldLevelHack."""
    y = (rom(0x0EC499 + world) + level) & 0xFF
    idt = rom(0x0EC4A6 + y)
    kind = (idt & 0x60) >> 5
    area = idt & 0x1F
    if world >= 9 and (idt & 0x60) == 0x20:
        area = {0x1F: 0x09, 0x1E: 0x1B}.get(area, (area + 0x1D) & 0xFF)
    y = (rom(0x0EC4EC + kind) + area) & 0xFF
    return rom(0x0EC4F0 + y) | rom(0x0EC537 + y) << 8 | 0x0E0000


def decode(ptr):
    """Entry boundaries -> (length, first byte, second byte)."""
    entries, i = {}, 0
    while i < 256:
        b0 = rom(ptr + i)
        if b0 == 0xFF:
            entries[i] = (0, b0, None)
            break
        n = 3 if (b0 & 0x0F) == 0x0E else 2
        entries[i] = (n, b0, rom(ptr + i + 1))
        i += n
    return entries


def check(world, level, rows):
    problems = []
    by_ptr = {}
    for r in rows:
        ptr = r[2] | r[3] << 8 | r[4] << 16
        by_ptr.setdefault(ptr, []).append(r)
    # The level's own list: the pointer most of its frames run on (the
    # first level frame or two still hold the title's).
    first_ptr = max((p for p in by_ptr if p), key=lambda p: len(by_ptr[p]), default=None)
    for ptr, rs in by_ptr.items():
        if ptr == 0:
            continue
        ents = decode(ptr)
        bounds = sorted(ents)
        seen = []
        for r in rs:
            idx = r[0]
            if not seen or seen[-1] != idx:
                seen.append(idx)
        for idx in set(seen):
            if idx not in ents:
                problems.append(f'ptr {ptr:06X}: index {idx:02X} is not an entry boundary')
        # (Several entries can go in one frame -- one per empty slot, and a
        # $XF screen entry recurses into the next -- so only the boundary
        # test is meaningful, not the step size.)
    return problems, by_ptr, first_ptr


def main():
    cadences = [(40, 16), (24, 28), (16, 30), (30, 22), (48, 24), (12, 20)]
    report = []
    for world in range(1, 14):
        for level in range(1, 5):
            best = None
            for rl, jl in cadences:
                rows = run(world, level, rl, jl)
                if not rows:
                    continue
                reach = max(r[8] for r in rows)
                if best is None or reach > best[0]:
                    best = (reach, rows, (rl, jl))
            if best is None:
                print(f'{world:2d}-{level}: NO ROWS', flush=True)
                continue
            reach, rows, cad = best
            problems, by_ptr, first_ptr = check(world, level, rows)
            # The world and level the list was loaded for: the game may have
            # moved on (a death in world 9, a finished level) by the end.
            own = [r for r in rows if (r[2] | r[3] << 8 | r[4] << 16) == first_ptr]
            rows_w, rows_l = own[0][5], own[0][7]
            exp = expected_pointer(rows_w, rows_l)
            if first_ptr is not None and first_ptr != exp:
                problems.append(f'loaded ptr {first_ptr:06X} but the ROM tables give {exp:06X}')
            # Slot IDs while the player is in normal play on this list (the
            # first level frames still hold the preview's sprites).
            ids = sorted({x for r in own if r[9] == 0x08 for x in r[10:] if x})
            ents = decode(first_ptr) if first_ptr else {}
            passed = max((r[0] for r in rows if (r[2] | r[3] << 8 | r[4] << 16) == first_ptr), default=0)
            list_ids = sorted({e[2] & 0x3F for i, e in ents.items() if e[0] == 2 and i < passed
                               and (e[1] & 0x0F) != 0x0F})
            total = len([e for e in ents.values() if e[0]])
            done = len([i for i, e in ents.items() if e[0] and i < passed])
            line = (f'{world:2d}-{level}: W{rows_w:X} L{rows_l} ptr {first_ptr:06X} '
                    f'page {reach:2d} entries {done}/{total} cad {cad} '
                    f'slot IDs {" ".join(f"{i:02X}" for i in ids)} | list IDs passed '
                    f'{" ".join(f"{i:02X}" for i in list_ids)}'
                    + ('' if not problems else '  PROBLEMS: ' + '; '.join(problems[:4])))
            print(line, flush=True)
            report.append(line)
    if OUT:
        open(OUT, 'w').write('\n'.join(report) + '\n')
    bad = sum('PROBLEMS' in line for line in report)
    print(f'{len(report)} levels, {bad} with problems', flush=True)
    print('DONE', flush=True)


main()
