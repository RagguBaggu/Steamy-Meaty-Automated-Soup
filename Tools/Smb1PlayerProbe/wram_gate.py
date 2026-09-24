"""The WRAM migration's behavioural gate (docs/WRAM_MIGRATION_PLAN.md).

Runs every probe mode the SMB1 and SMBLL audits rely on, each with
--state-digest (per-frame hashes of low WRAM as the game sees it, VRAM,
CGRAM and OAM), and diffs the output against a frozen baseline.

    py -3.13 Tools/Smb1PlayerProbe/wram_gate.py --capture   # record the baseline
    py -3.13 Tools/Smb1PlayerProbe/wram_gate.py             # compare against it
    py -3.13 Tools/Smb1PlayerProbe/wram_gate.py --only smb1 # one game's runs
    py -3.13 Tools/Smb1PlayerProbe/wram_gate.py --only smb1.m2f,smbll.trace

Run from the repo root. The probe is build/wram-release (a private Release
build dir, so another session's rebuild of windows-release cannot swap the
binary mid-gate); build it with

    cmake --build build/wram-release --config Release --target Smb1PlayerProbe

Everything lives in Tools/Smb1PlayerProbe/wram_baseline/ (gitignored: it
holds console WRAM dumps):
    save/     a frozen copy of Save/, passed as --save so the user playing
              the app cannot move the baseline
    inputs/   the console replay logs (SMBLL's 6-4/8-4/1-4 endings)
    out/      the baseline, one .txt.gz per run
    current/  the last compare's outputs, for diffing by hand

A run is IDENTICAL or DIFFERS; a DIFFERS line names the first differing
line. For a D (digest) line the report names the WRAM pages / VRAM
chunks whose hash moved, which says where to look; rerun that probe mode
with --ram over the page to see the bytes.
"""
import argparse
import concurrent.futures
import gzip
import os
import shutil
import subprocess
import sys
import time

REPO = os.getcwd()
BASE = os.path.join(REPO, 'Tools', 'Smb1PlayerProbe', 'wram_baseline')
PROBE = os.path.join(REPO, 'build', 'wram-release', 'Release', 'Smb1PlayerProbe.exe')
SAVE = os.path.join(BASE, 'save')
INPUTS = os.path.join(BASE, 'inputs')


def sweep_script(frames, run_len=40, jump_len=12):
    """Hold right and run, jumping periodically (smbll_sweep.py's shape)."""
    parts, f = [], 250
    while f < frames:
        parts.append(f"{f}:RY")
        parts.append(f"{f + run_len}:RYB")
        f += run_len + jump_len
    return ','.join(parts)


def star_pokes(frames):
    pokes = []
    for t in range(300, frames, 100):
        pokes += ['--poke', f'07AF:FF@{t}']
    return pokes


def runs():
    r = {}
    # --- SMB1 -----------------------------------------------------------
    r['smb1.m2f'] = []
    for name in ('stomp', 'power', 'damage', 'shell', 'bowser'):
        r[f'smb1.set.{name}'] = ['--set', name]
    r['smb1.entry'] = ['--entry']
    r['smb1.sprites'] = ['--sprites']
    # The shell's attract loop: SMBLL's demo at ~2800, SMB2U's at ~6800
    # (another session's work in progress), SMB1's at ~14100, SMBLL's
    # again at ~18300. smbll.demo stops before SMB2U; smb1.demo runs the
    # whole loop, so it is compared through FILTERED (below).
    r['smbll.demo'] = ['--demo', '--frames', '6800']
    r['smb1.demo'] = ['--demo', '--frames', '20000']
    r['smb1.gfx.vram'] = ['--gfx', 'vram', '--at', '200']
    r['smb1.gfx.screen'] = ['--gfx', 'screen', '--at', '200', '--set', 'power']
    r['smb1.l2check'] = ['--l2check']
    for w in range(1, 9):
        for size in (1, 0):
            extra = [] if size else ['--poke', '754:00@0']
            r[f'smb1.toad.w{w}.s{size}'] = ['--toad', '--world', str(w), '--frames', '400', *extra]
    # Every level, driven right with star power (coverage of paths the
    # scripted 1-1 traces never reach: castles, water, Bowser, pulleys).
    frames = 1501
    for w in range(8):
        for l in range(4):
            r[f'smb1.level.{w + 1}-{l + 1}'] = [
                '--world', str(w), '--level', str(l), '--sprites',
                '--frames', str(frames), '--script', sweep_script(frames),
                *star_pokes(frames), '--frames', str(frames)]
    # --- SMBLL ----------------------------------------------------------
    # --frames 301, not 300: 300 is the default script length.
    for n in (3, 40, 120, 301, 600):
        r[f'smbll.frames{n}'] = ['--smbll', '--frames', str(n)]
    r['smbll.w1l1.frames301'] = ['--smbll', '--world', '1', '--level', '1', '--frames', '301']
    r['smbll.map16'] = ['--smbll', '--frames', '30', '--map16']
    r['smbll.trace'] = ['--smbll', '--trace']
    r['smbll.trace.luigi'] = ['--smbll', '--trace', '--luigi']
    r['smbll.trace.live'] = ['--smbll', '--trace', '--live-sprites']
    for w in range(1, 14):
        for size in (1, 0):
            extra = [] if size else ['--poke', '754:00@0']
            r[f'smbll.toad.w{w}.s{size}'] = ['--smbll', '--toad', '--world', str(w),
                                             '--frames', '400', *extra]
    # The console logs the audit regressions replay (ending14/84.txt are
    # the bridge's multi-run logs; the _run files are single runs).
    for log in ('ending64b', 'ending84_run', 'ending14_run'):
        r[f'smbll.replay.{log}'] = ['--smbll', '--replay', os.path.join(INPUTS, log + '.txt')]
    # smbll_sweep.py's runs, one cadence per level.
    frames = 1501
    for w in list(range(8)) + list(range(8, 13)):
        for l in range(4):
            r[f'smbll.level.w{w}-{l + 1}'] = [
                '--smbll', '--world', str(w), '--level', str(l),
                '--frames', str(frames), '--script', sweep_script(frames),
                *star_pokes(frames), '--frames', str(frames),
                '--ram', '0739,073A,00FD,00FE,00FF,075F,075C,0760,071A,000F']
    # The two SMBLL checkers that drive the probe themselves; their whole
    # stdout is the output. (smbll_save_check.py runs no port code, so it
    # is not here.)
    r['smbll.py.m1_compare'] = ['@py', 'Tools/Smb1PlayerProbe/smbll_m1_compare.py',
                                os.path.join(INPUTS, 'log_probe_m1.txt')]
    r['smbll.py.sweep'] = ['@py', 'Tools/Smb1PlayerProbe/smbll_sweep.py']
    return r


def execute(name, args):
    t0 = time.time()
    if args and args[0] == '@py':
        env = dict(os.environ, SMAS_PROBE=PROBE, SMAS_SAVE=SAVE)
        proc = subprocess.run([sys.executable, *args[1:]], capture_output=True, cwd=REPO, env=env)
    else:
        proc = subprocess.run([PROBE, *args, '--save', SAVE, '--state-digest'],
                              capture_output=True, cwd=REPO)
    text = proc.stdout + (f'\nEXIT {proc.returncode}\n').encode() + proc.stderr
    return name, text, time.time() - t0


def describe(a, b):
    """Which digest columns differ between two D lines."""
    fa, fb = a.split(), b.split()
    if len(fa) != len(fb) or not fa or fa[0] != 'D':
        return ''
    labels = ['D', 't', 'game'] + [f'wram${p:02X}xx' for p in range(0x20)] + ['|'] + \
             [f'vram${c:X}xxx' for c in range(0x10)] + ['cgram', 'oam']
    moved = [labels[i] if i < len(labels) else str(i)
             for i in range(len(fa)) if fa[i] != fb[i]]
    return ' moved: ' + ' '.join(moved)


# Runs that pass through SMB2U or SMB3 code, which other sessions are
# still porting: compare only the D lines taken while SMB1 ($02) or SMBLL
# ($04) was running, and drop the other games' stub-reached messages.
FILTERED = {'smb1.demo'}


def keep_line(line):
    if line.startswith(b'D '):
        return line.split()[2] in (b'02', b'04')
    return b'stub reached' not in line


def compare(name, text):
    path = os.path.join(BASE, 'out', name + '.txt.gz')
    if not os.path.exists(path):
        return f'{name}: NO BASELINE'
    with gzip.open(path, 'rb') as f:
        old = f.read()
    if name in FILTERED:
        old = b'\n'.join(l for l in old.split(b'\n') if keep_line(l))
        text = b'\n'.join(l for l in text.split(b'\n') if keep_line(l))
    if old == text:
        return None
    ol, nl = old.decode(errors='replace').splitlines(), text.decode(errors='replace').splitlines()
    for i in range(max(len(ol), len(nl))):
        a = ol[i] if i < len(ol) else '<eof>'
        b = nl[i] if i < len(nl) else '<eof>'
        if a != b:
            return (f'{name}: DIFFERS at line {i + 1}{describe(a, b)}\n'
                    f'    base: {a[:160]}\n    now:  {b[:160]}')
    return f'{name}: DIFFERS (bytes only)'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--capture', action='store_true')
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    opts = ap.parse_args()

    if not os.path.exists(PROBE):
        sys.exit(f'no probe at {PROBE}; build build/wram-release first')
    if not os.path.isdir(SAVE):
        shutil.copytree(os.path.join(REPO, 'Save'), SAVE)
        print(f'froze Save/ into {SAVE}')

    table = runs()
    if opts.only:
        wanted = opts.only.split(',')
        table = {k: v for k, v in table.items()
                 if any(k == w or k.startswith(w + '.') for w in wanted)}
    missing = [n for n, a in table.items()
               if ('--replay' in a and not os.path.exists(a[a.index('--replay') + 1]))
               or (a and a[0] == '@py' and len(a) > 2 and not os.path.exists(a[2]))]
    for n in missing:
        print(f'{n}: SKIPPED (input log missing)')
        del table[n]

    outdir = os.path.join(BASE, 'out' if opts.capture else 'current')
    os.makedirs(outdir, exist_ok=True)
    failures = []
    t0 = time.time()
    with concurrent.futures.ThreadPoolExecutor(opts.jobs) as pool:
        futures = [pool.submit(execute, n, a) for n, a in table.items()]
        for i, fut in enumerate(concurrent.futures.as_completed(futures), 1):
            name, text, secs = fut.result()
            with gzip.open(os.path.join(outdir, name + '.txt.gz'), 'wb') as f:
                f.write(text)
            if b'EXIT 0\n' not in text:
                print(f'[{i}/{len(table)}] {name}: nonzero exit')
            if opts.capture:
                print(f'[{i}/{len(table)}] {name}: captured ({secs:.1f}s)')
                continue
            verdict = compare(name, text)
            if verdict:
                failures.append(verdict)
                print(f'[{i}/{len(table)}] {verdict}')
            else:
                print(f'[{i}/{len(table)}] {name}: IDENTICAL')
    print(f'DONE in {time.time() - t0:.0f}s: {len(table)} runs, '
          + ('captured' if opts.capture else f'{len(failures)} differ'))
    if missing:
        print(f'WARNING: {len(missing)} replay run(s) skipped for missing input logs')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
