#!/usr/bin/env python3
"""Diff the port's SMB3 physics trace against Mesen's (M4's gate).

    build/.../Smb3Probe.exe --trace > port.txt
    (smb3_player_probe.lua in Mesen -> log.txt)
    py -3.13 Tools/Smb3Probe/trace_compare.py port.txt log.txt

Both files are whatever the two probes printed; everything outside the
HDR / rows / TRACE COMPLETE block is ignored, so a Mesen log with other
lines in it is fine.

The console's NMI polls the pad before the frame's main code; the port's
VBlank polls after it. The port's --trace therefore feeds each pad a frame
early, so a row's physics ran on the same scripted input on both sides --
and its $0017/$0018 show the *next* frame's pad. Those two columns are left
out of the diff. The shift in [-3, +3] that agrees on the most rows over
the other columns is picked and reported (it should be 0).

$0015 (the frame counter) is compared as a delta from the first row. Its
phase feeds the physics, so run the port with --fc set to the Mesen log's
t = 0 value plus one; a phase mismatch shows up as speed differences.
"""
import sys

INPUT_COLUMNS = ("0017", "0018")
RELATIVE_COLUMNS = ("0015",)


def parse(path):
    header, rows, complete = None, {}, False
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if line.startswith("HDR"):
                header = line.split()[2:]  # drops "HDR" and "t"
                continue
            if line.startswith("TRACE COMPLETE"):
                complete = True
                continue
            if header is None:
                continue
            parts = line.split()
            if len(parts) != len(header) + 1 or not parts[0].isdigit():
                continue
            rows[int(parts[0])] = [int(v, 16) for v in parts[1:]]
    if header is None:
        sys.exit("%s: no HDR line" % path)
    return header, rows, complete


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    ph, prows, pdone = parse(sys.argv[1])
    mh, mrows, mdone = parse(sys.argv[2])
    if ph != mh:
        sys.exit("the two traces have different columns:\n  port  %s\n  mesen %s" % (" ".join(ph), " ".join(mh)))
    print("port: %d rows%s; mesen: %d rows%s" % (len(prows), "" if pdone else " (INCOMPLETE)",
                                                len(mrows), "" if mdone else " (INCOMPLETE)"))
    rel = [ph.index(c) for c in RELATIVE_COLUMNS if c in ph]
    skip = {ph.index(c) for c in INPUT_COLUMNS if c in ph}
    physics = [i for i in range(len(ph)) if i not in skip and i not in rel]
    best = None
    for shift in range(-3, 4):
        hits = sum(1 for t in prows if t + shift in mrows and all(prows[t][i] == mrows[t + shift][i] for i in physics))
        if best is None or hits > best[1]:
            best = (shift, hits)
    shift = best[0]
    print("alignment: mesen row = port row %+d (%d rows agree outside $0017/$0018)" % (shift, best[1]))
    p0 = prows[min(prows)]
    m0 = mrows[min(mrows)]
    first, bad = None, 0
    per_col = {}
    for t in sorted(prows):
        if t + shift not in mrows:
            continue
        p, m = list(prows[t]), list(mrows[t + shift])
        for c in rel:
            p[c] = (p[c] - p0[c]) & 0xFF
            m[c] = (m[c] - m0[c]) & 0xFF
        diffs = [i for i in range(len(ph)) if i not in skip and p[i] != m[i]]
        if diffs:
            bad += 1
            for i in diffs:
                per_col[ph[i]] = per_col.get(ph[i], 0) + 1
            if first is None:
                first = t
                print("first difference at port t=%d:" % t)
                for i in diffs:
                    print("  $%s port %02X mesen %02X" % (ph[i], p[i], m[i]))
    if not bad:
        print("IDENTICAL")
        return 0
    print("%d rows differ; by column: %s" % (bad, ", ".join("$%s %d" % kv for kv in sorted(per_col.items()))))
    return 1


if __name__ == "__main__":
    sys.exit(main())
