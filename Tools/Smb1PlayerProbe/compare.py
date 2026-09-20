#!/usr/bin/env python3
"""Diff the port's SMB1 physics trace against Mesen's (milestone M2f).

    py -3.13 Tools/Smb1PlayerProbe/compare.py port.txt log.txt

Both files are whatever the two probes printed: `Tools/Smb1PlayerProbe`
for the port, `smb1_player_probe.lua` (via Mesen's log.txt) for the real
ROM. Everything outside the `HDR`/data/`TRACE COMPLETE` block is ignored,
so a Mesen log with other lines in it is fine.

The two probes anchor on the same in-game condition, but they apply the
scripted input at slightly different points in the frame (the port writes
$4218 before its main loop; Mesen's `inputPolled` fires around the real
auto-joypad read). If that costs a frame, every row is off by one and a
naive diff is useless -- so the comparison first picks the shift, in
[-3, +3], that makes the scripted-button column ($000A) line up best,
reports it, and diffs at that shift.
"""

import argparse
import sys
from collections import Counter

# $000A is the one column that is a pure echo of the scripted input by
# the time the frame ends, so it is what the alignment search uses and it
# is reported separately from a real physics disagreement. ($000B and
# $000C are *not* echoes -- CODE_03AE26 clears $000C at the end of every
# frame -- so they are compared as ordinary state.)
INPUT_COLUMNS = ("000A",)

# Columns whose absolute value depends on when the run happened to leave
# the title screen rather than on the physics. $0009 is a free-running
# frame counter, so it is compared as a delta from the first traced
# frame: that still catches the frames where it fails to advance (the
# fade and the pause path both skip the increment) without flagging
# every single row.
RELATIVE_COLUMNS = ("0009",)


def parse(path):
    """-> (columns: list[str], rows: dict[int, list[int]], complete: bool)"""
    header = None
    rows = {}
    complete = False
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if line.startswith("HDR"):
                header = line.split()[1:]  # drops "HDR"; first entry is "t"
                continue
            if line.startswith("TRACE COMPLETE"):
                complete = True
                continue
            if header is None:
                continue
            parts = line.split()
            if len(parts) != len(header):
                continue
            try:
                # The frame index is decimal (both probes print %03d);
                # every dumped byte after it is hex.
                frame = int(parts[0], 10)
                values = [int(p, 16) for p in parts[1:]]
            except ValueError:
                continue
            rows[frame] = values
    if header is None:
        raise SystemExit(f"{path}: no HDR line -- is this a probe trace?")
    return header[1:], rows, complete


def rebase(rows, columns):
    """Replace RELATIVE_COLUMNS with their delta from the earliest frame."""
    indices = [i for i, name in enumerate(columns) if name in RELATIVE_COLUMNS]
    if not indices or not rows:
        return rows
    base = rows[min(rows)]
    out = {}
    for t, values in rows.items():
        values = list(values)
        for i in indices:
            values[i] = (values[i] - base[i]) & 0xFF
        out[t] = values
    return out


def differences(port_rows, ref_rows, shift, columns):
    """Per-frame diffs when ref frame t+shift lines up with port frame t."""
    diffs = {}
    compared = 0
    for t in sorted(port_rows):
        ref = ref_rows.get(t + shift)
        if ref is None:
            continue
        compared += 1
        bad = [(name, a, b) for name, a, b in zip(columns, port_rows[t], ref) if a != b]
        if bad:
            diffs[t] = bad
    return diffs, compared


def column_counts(diffs):
    counts = Counter()
    for bad in diffs.values():
        for name, _, _ in bad:
            counts[name] += 1
    return counts


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port", help="trace printed by Tools/Smb1PlayerProbe")
    parser.add_argument("mesen", help="Mesen log.txt from smb1_player_probe.lua")
    parser.add_argument("--max-rows", type=int, default=25,
                        help="how many differing frames to print in full (default 25)")
    parser.add_argument("--shift", type=int, default=None,
                        help="force a frame shift instead of searching for one")
    args = parser.parse_args()

    port_columns, port_rows, port_complete = parse(args.port)
    ref_columns, ref_rows, ref_complete = parse(args.mesen)

    if port_columns != ref_columns:
        raise SystemExit("column layouts differ -- the two probes are out of sync:\n"
                         f"  port : {' '.join(port_columns)}\n"
                         f"  mesen: {' '.join(ref_columns)}")
    if not port_complete:
        print(f"warning: {args.port} has no TRACE COMPLETE -- it is truncated", file=sys.stderr)
    if not ref_complete:
        print(f"warning: {args.mesen} has no TRACE COMPLETE -- Mesen's log pane drops "
              "the oldest lines once it fills, so the run may be cut short", file=sys.stderr)

    # $0009's base is arbitrary (it depends on how long the title screen
    # was up), so both sides are rebased before anything is compared.
    # Keep the raw values first: the phase they are rebased away with is
    # what `frameCounter & N` effects actually run on.
    raw_counter = {}
    if "0009" in port_columns and "0009" in ref_columns:
        raw_counter = {
            "port": {t: r[port_columns.index("0009")] for t, r in port_rows.items()},
            "mesen": {t: r[ref_columns.index("0009")] for t, r in ref_rows.items()},
        }
    port_rows = rebase(port_rows, port_columns)
    ref_rows = rebase(ref_rows, ref_columns)

    if args.shift is not None:
        shift = args.shift
    else:
        best = None
        for candidate in range(-3, 4):
            diffs, compared = differences(port_rows, ref_rows, candidate, port_columns)
            if compared == 0:
                continue
            counts = column_counts(diffs)
            bad = sum(counts[c] for c in INPUT_COLUMNS if c in port_columns)
            score = (bad / compared, -compared, abs(candidate))
            if best is None or score < best[0]:
                best = (score, candidate)
        shift = 0 if best is None else best[1]

    diffs, compared = differences(port_rows, ref_rows, shift, port_columns)
    print(f"frames compared: {compared} (port {len(port_rows)}, mesen {len(ref_rows)}, "
          f"shift {shift:+d})")
    if compared == 0:
        raise SystemExit("no overlapping frames -- check the anchor in both probes")

    # $0009's *absolute* value is arbitrary -- it depends on how long the
    # title screen was up -- so it is compared as a delta (RELATIVE_COLUMNS)
    # and its phase never shows up as a difference. But anything the game
    # gates on `frameCounter & N` (the grow/shrink animation on & 3, the
    # animated tiles on & 7) runs on that phase, so a phase mismatch looks
    # exactly like a port bug in some unrelated column. Report it.
    if raw_counter:
        overlap = set(raw_counter["port"]) & {t - shift for t in raw_counter["mesen"]}
        first = min(overlap) if overlap else None
        if first is not None:
            # Reported mod 16, the coarsest gate the game actually uses:
            # the grow/shrink animation is `& 3`, the animated tiles are
            # `& 7`, and Bowser's facing (CODE_03D59E) is `& $0F`.
            # Matching mod 16 implies matching mod 4 and mod 8 too.
            phase = (raw_counter["port"][first] - raw_counter["mesen"][first + shift]) % 16
            if phase:
                print(f"NOTE: $0009 phase differs by {phase} (mod 16). Anything gated on "
                      f"frameCounter & N runs on a different phase")
                print(f"      (& 3 the grow animation, & 7 the animated tiles, & $0F "
                      f"Bowser's facing). Sweep --start-frame until this")
                print(f"      note disappears before reading any column as a bug -- the "
                      f"mapping is not 1:1, so try a spread of values.")

    counts = column_counts(diffs)
    input_bad = sum(counts[c] for c in INPUT_COLUMNS if c in port_columns)
    if input_bad:
        print(f"!! the scripted-button column(s) {'/'.join(INPUT_COLUMNS)} disagree on "
              f"{input_bad} frames: the two runs were NOT driven by the same input, "
              "so nothing below is meaningful")

    if not diffs:
        print("IDENTICAL -- every dumped byte matches on every compared frame")
        return 0

    print("\nper-column disagreements (column: frames):")
    for name in port_columns:
        if counts[name]:
            print(f"  ${name}: {counts[name]}")

    print("\ndiffering frames (port / mesen), differing columns only:")
    for shown, t in enumerate(sorted(diffs)):
        if shown >= args.max_rows:
            print("  ... and more (raise --max-rows)")
            break
        detail = "  ".join(f"${n} {a:02X}/{b:02X}" for n, a, b in diffs[t])
        print(f"  t={t:03d}  {detail}")

    print(f"\nfirst differing frame: t={min(diffs)}")
    physics_bad = sum(v for k, v in counts.items() if k not in INPUT_COLUMNS)
    return 1 if physics_bad else 0


if __name__ == "__main__":
    sys.exit(main())
