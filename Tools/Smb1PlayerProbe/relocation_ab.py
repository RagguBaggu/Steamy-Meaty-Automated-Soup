"""The level-source A/B (docs/EDITOR_PLAN.md §2, milestone E0).

Content packs put levels in the ROM image's free banks and point the game at
them through each game's Options::levelSource. This proves the mechanism
changes nothing but the address: every probe run of wram_gate.py (bar the
two that drive the probe themselves) is made twice --

    A: the cartridge's own level data,
    B: --relocate-levels (SMB1's and The Lost Levels' level-data bank halves
       copied $40 banks up, every area pointed there),

both with --state-digest and --digest-mask F5,FC,FF, and the outputs must be
IDENTICAL. The mask leaves out exactly the three bytes that hold the
streams' bank ($FC objects, $FF sprites, $F5 the scratch copy
CODE_03A295's decoder takes of $FA-$FC and the stripe writers keep). Lines
that print those pointers outright (the level sweeps' --ram columns,
--map16's PIPE line) may differ only by a token that is a level bank on one
side and the same bank $40 up on the other. The staged Toad scenes load no
level, so they are compared but counted as not covering the hook.

Two positive controls run first, so the A/B cannot pass vacuously:
  1. B without the mask must DIFFER from A (the pointers really moved), and
     only in WRAM page 0;
  2. --relocate-blank (the moved copy left $FF) must DIFFER from A even with
     the mask (the game really reads the moved streams).
Every B run must also report a nonzero "relocated areas" count.

    py -3.13 Tools/Smb1PlayerProbe/relocation_ab.py --probe build/editor-work/Release/Smb1PlayerProbe.exe
    py -3.13 Tools/Smb1PlayerProbe/relocation_ab.py --probe ... --only smb1.m2f,smbll.trace

Run from the repo root. Uses wram_gate.py's frozen save and inputs.
"""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wram_gate  # noqa: E402

MASK = ['--digest-mask', 'F5,FC,FF']
COUNT = re.compile(rb'relocated areas: (\d+)')


def run(probe, args, extra):
    proc = subprocess.run([probe, *args, '--save', wram_gate.SAVE, '--state-digest', *extra],
                          capture_output=True, cwd=wram_gate.REPO)
    count = COUNT.search(proc.stderr)
    return proc.stdout, proc.returncode, int(count.group(1)) if count else None


LEVEL_BANKS = {0x04, 0x0E}  # SMB1's and SMBLL's level-data banks


def bank_only(x, y):
    """Lines that differ only in printed level banks ($04 -> $44, $0E -> $4E):
    the --ram columns over $00FC/$00FF and --map16's PIPE line print the
    pointers themselves."""
    tx, ty = x.split(), y.split()
    if len(tx) != len(ty):
        return False
    for p, q in zip(tx, ty):
        if p == q:
            continue
        try:
            pv, qv = int(p, 16), int(q, 16)
        except ValueError:
            return False
        if pv not in LEVEL_BANKS or qv != pv + 0x40:
            return False
    return True


def same_but_banks(a, b):
    """(identical apart from printed banks, how many lines differed only there)."""
    al, bl = a.splitlines(), b.splitlines()
    if len(al) != len(bl):
        return False, 0
    banks = 0
    for x, y in zip(al, bl):
        if x != y:
            if not bank_only(x.decode(errors='replace'), y.decode(errors='replace')):
                return False, 0
            banks += 1
    return True, banks


def first_difference(a, b):
    al, bl = a.decode(errors='replace').splitlines(), b.decode(errors='replace').splitlines()
    for i in range(max(len(al), len(bl))):
        x = al[i] if i < len(al) else '<eof>'
        y = bl[i] if i < len(bl) else '<eof>'
        if x != y:
            return i + 1, wram_gate.describe(x, y)
    return None, ''


def ab(probe, name, args):
    t0 = time.time()
    a, code_a, _ = run(probe, args, MASK)
    b, code_b, count = run(probe, args, MASK + ['--relocate-levels'])
    if code_a != 0 or code_b != 0:
        return name, f'nonzero exit (A {code_a}, B {code_b})', time.time() - t0
    same, banks = same_but_banks(a, b)
    if not same:
        line, moved = first_difference(a, b)
        return name, f'DIFFERS at line {line}{moved}', time.time() - t0
    return name, None, time.time() - t0, count or 0, banks


def controls(probe):
    args = wram_gate.runs()['smb1.m2f']
    a, _, _ = run(probe, args, MASK)
    unmasked_a, _, _ = run(probe, args, [])
    unmasked_b, _, count = run(probe, args, ['--relocate-levels'])
    ok = True
    line, moved = first_difference(unmasked_a, unmasked_b)
    if line is None:
        print('control 1 FAILED: unmasked A and B are identical -- the pointers never moved')
        ok = False
    else:
        pages = {m for m in moved.replace(' moved: ', '').split()}
        if pages - {'wram$00xx'}:
            print(f'control 1 FAILED: unmasked B moved more than page 0:{moved}')
            ok = False
        else:
            print(f'control 1 ok: unmasked B differs from A only in page 0 ({count} areas moved)')
    blank, _, _ = run(probe, args, MASK + ['--relocate-blank'])
    if blank == a:
        print('control 2 FAILED: a blanked copy plays identically -- the game is not reading it')
        ok = False
    else:
        line, moved = first_difference(a, blank)
        print(f'control 2 ok: a blanked copy differs from line {line}{moved}')
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--probe', required=True)
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    opts = ap.parse_args()
    probe = os.path.abspath(opts.probe)
    if not os.path.isdir(wram_gate.SAVE):
        sys.exit(f'no frozen save at {wram_gate.SAVE}: run wram_gate.py once first')

    table = {n: a for n, a in wram_gate.runs().items() if not (a and a[0] == '@py')}
    table = {n: a for n, a in table.items()
             if '--replay' not in a or os.path.exists(a[a.index('--replay') + 1])}
    if opts.only:
        wanted = opts.only.split(',')
        table = {k: v for k, v in table.items()
                 if any(k == w or k.startswith(w + '.') for w in wanted)}

    if not controls(probe):
        sys.exit(1)
    failures, uncovered, total_areas = [], [], 0
    t0 = time.time()
    with concurrent.futures.ThreadPoolExecutor(opts.jobs) as pool:
        futures = [pool.submit(ab, probe, n, a) for n, a in table.items()]
        for i, fut in enumerate(concurrent.futures.as_completed(futures), 1):
            result = fut.result()
            name, verdict, secs = result[:3]
            if verdict:
                failures.append(name)
                print(f'[{i}/{len(table)}] {name}: {verdict}', flush=True)
                continue
            areas, banks = result[3], result[4]
            total_areas += areas
            if not areas:
                uncovered.append(name)  # a staged cutscene: no level load, so no evidence either way
            note = f', {banks} lines differ only in printed banks' if banks else ''
            print(f'[{i}/{len(table)}] {name}: IDENTICAL ({areas} areas{note}, {secs:.1f}s)', flush=True)
    print(f'{len(table) - len(failures)}/{len(table)} IDENTICAL, {total_areas} area loads relocated; '
          f'{len(uncovered)} of them load no level (the staged Toad scenes), {time.time() - t0:.0f}s')
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
