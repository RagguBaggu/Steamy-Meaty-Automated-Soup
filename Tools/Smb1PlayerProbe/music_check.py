"""Sweep levels and check CODE_0FD8F6's choice against its own inputs.

The model is transcribed from the listing, not from Source/Games/SMBLL:
Y is $05 when the entrance index is 6 or 7 and the screen-exit flag is
not 2, else $BA (or $04 in a bonus area), and the music is
DATA_0FD8F0[Y] unless $DB is one of the three bonus-room areas.
Run from the repo root.
"""
import subprocess

PROBE = r"build\windows-debug\Debug\Smb1PlayerProbe.exe"
# DATA_0FD8F0, byte-checked: underwater, overworld, underground, castle,
# bonus room, pipe cutscene.
TABLE = [0x03, 0x02, 0x06, 0x08, 0x01, 0x13]
BONUS = 0x01

# $073C is the LOADER column; the rest come in via --ram in this order.
RAM = ["1602", "00DB", "00BA", "0743", "0710", "0752", "000F"]


def model(db, ba, bonus_flag, entrance, exit_flag, state):
    if state in (0x04, 0x05):
        return None  # music left alone
    if exit_flag != 0x02 and entrance in (0x06, 0x07):
        y = 0x05
    else:
        y = 0x04 if bonus_flag else ba
    if db in (0x39, 0x3B, 0x3D):
        return BONUS
    return TABLE[y] if y < 6 else TABLE[0]


bad = 0
checked = 0
for world in range(1, 9):
    for level in range(1, 5):
        out = subprocess.run(
            [PROBE, "--smbll", "--world", str(world), "--level", str(level),
             "--frames", "400", "--ram", ",".join(RAM)],
            capture_output=True, text=True).stdout.splitlines()
        rows = []
        for line in out:
            f = line.split()
            if len(f) < 9 + len(RAM) or not f[0].isdigit():
                continue
            rows.append((int(f[2]), int(f[8]), [int(v, 16) for v in f[9:9 + len(RAM)]]))
        # the frame sub-state $0A runs in game mode 1, and the frame after
        before = after = None
        for i in range(1, len(rows)):
            mode, loader, ram = rows[i]
            if mode == 1 and loader == 0x0B and rows[i - 1][1] == 0x0A:
                before, after = rows[i - 1][2], ram
                break
        if before is None:
            print(f"  {world}-{level}: never reached loader sub-state $0A")
            bad += 1
            continue
        _, db, ba, bonus_flag, entrance, exit_flag, state = before
        want = model(db, ba, bonus_flag, entrance, exit_flag, state)
        got = after[0]
        checked += 1
        if want is not None and got != want:
            bad += 1
            print(f"  {world}-{level}: $DB={db:02X} $BA={ba:02X} want {want:02X} got {got:02X}")
print(f"{checked} levels checked, {bad} mismatches")
