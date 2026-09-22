"""Stage score/top-score pairs through the probe and check CODE_0D98F2.

The model is the ROM's own six-digit SBC chain, transcribed from the
listing: SEC, then digits 5 (tens) down to 0 (millions), and only the
final carry matters. Run from the repo root.
"""
import random
import subprocess

PROBE = r"build\windows-debug\Debug\Smb1PlayerProbe.exe"
SCORE = 0x07CE   # six digits, millions first
TOP = 0x07C8

COLUMNS = [TOP + i for i in range(6)]


def model(score, top):
    """True if the ROM would copy score over top."""
    carry = 1
    for d in range(5, -1, -1):
        v = score[d] - top[d] - (1 - carry)
        carry = 1 if v >= 0 else 0
    return carry == 1


def run(score, top):
    pokes = []
    for i in range(6):
        pokes += ["--poke", f"{SCORE + i:X}:{score[i]:02X}@10"]
        pokes += ["--poke", f"{TOP + i:X}:{top[i]:02X}@10"]
    out = subprocess.run(
        [PROBE, "--smbll", "--frames", "14",
         "--ram", ",".join(f"{c:04X}" for c in COLUMNS)] + pokes,
        capture_output=True, text=True).stdout.splitlines()
    for line in out:
        if line.startswith("  13") or line.startswith("13 "):
            return [int(v, 16) for v in line.split()[-6:]]
    raise SystemExit("no frame 13 in trace")


random.seed(7)
cases = [
    ([0, 0, 0, 0, 0, 0], [0, 0, 0, 0, 0, 0]),
    ([0, 0, 0, 1, 0, 0], [0, 0, 0, 0, 0, 0]),
    ([0, 0, 0, 0, 0, 0], [0, 0, 0, 1, 0, 0]),
    ([0, 0, 0, 0, 0, 1], [0, 0, 0, 0, 0, 0]),
    ([0, 0, 0, 0, 0, 0], [0, 0, 0, 0, 0, 1]),
    ([9, 9, 9, 9, 9, 9], [9, 9, 9, 9, 9, 8]),
    ([1, 2, 3, 4, 5, 6], [1, 2, 3, 4, 5, 6]),
    ([0, 5, 0, 0, 0, 0], [0, 4, 9, 9, 9, 9]),
    ([0, 4, 9, 9, 9, 9], [0, 5, 0, 0, 0, 0]),
]
cases += [([random.randrange(10) for _ in range(6)],
           [random.randrange(10) for _ in range(6)]) for _ in range(11)]

bad = 0
for score, top in cases:
    got = run(score, top)
    want = score[:] if model(score, top) else top[:]
    if got != want:
        bad += 1
        print(f"  score={score} top={top}: want {want} got {got}")
print(f"{len(cases)} staged cases, {bad} mismatches")
