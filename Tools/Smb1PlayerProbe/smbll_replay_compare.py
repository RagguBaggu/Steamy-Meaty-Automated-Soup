"""SMBLL M4 gate: compare a console run of smbll_ending_probe.lua with the
port's replay of it.

    Smb1PlayerProbe --smbll --replay log.txt > port.txt
    py -3.13 smbll_replay_compare.py log.txt port.txt

The console logs a row only when a key byte changes (and every 32nd
pass); the port prints every pass. Every console row is checked against
the port's row for the same pass, column by column, and the save slot and
top score the console ended with against the port's. Only the last run in
each file counts.
"""
import sys


def last_run(path, begin):
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = [line.rstrip('\r\n') for line in f]
    starts = [i for i, line in enumerate(lines) if line.startswith(begin)]
    if not starts:
        sys.exit(f'{path}: no "{begin}" line')
    return lines[starts[-1]:]


def parse(lines):
    columns, rows, saves, tops, other = [], {}, [], [], []
    for line in lines:
        fields = line.split()
        if not fields:
            continue
        tag = fields[0]
        if tag == 'HDR':
            columns = fields[2:]
        elif tag == 'R':
            rows[int(fields[1])] = fields[2:]
        elif tag == 'S':
            saves.append(fields[1:])
        elif tag == 'T':
            tops.append(fields[1:])
        elif tag in ('L', 'LEFT') or line == 'TRACE COMPLETE':
            other.append(line)
    return columns, rows, saves, tops, other


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    console = parse(last_run(sys.argv[1], 'TRACE BEGIN smbll_ending_probe'))
    port = parse(last_run(sys.argv[2], 'TRACE BEGIN smbll_ending_replay'))
    c_cols, c_rows, c_saves, c_tops, c_other = console
    p_cols, p_rows, p_saves, p_tops, p_other = port
    if c_cols != p_cols:
        sys.exit('column lists differ -- rebuild the probe or re-sync COLS')

    print(f'console: {len(c_rows)} rows, last pass {max(c_rows) if c_rows else -1}; '
          f'{" ".join(c_other) or "no TRACE COMPLETE"}')
    print(f'port:    {len(p_rows)} passes; {" ".join(p_other)}')

    mismatched_rows = 0
    first_by_column = {}
    missing = 0
    for t in sorted(c_rows):
        if t not in p_rows:
            missing += 1
            continue
        diffs = [(c_cols[i], c, p) for i, (c, p) in enumerate(zip(c_rows[t], p_rows[t])) if c != p]
        if diffs:
            mismatched_rows += 1
            if mismatched_rows <= 12:
                print(f'  pass {t:4d}: ' + ', '.join(f'${a} console {c} port {p}' for a, c, p in diffs))
            for a, c, p in diffs:
                first_by_column.setdefault(a, t)
    if missing:
        print(f'{missing} console rows past the end of the port run')
    if first_by_column:
        print('first divergence per column: ' +
              ', '.join(f'${a}@{t}' for a, t in sorted(first_by_column.items(), key=lambda x: x[1])))

    save_ok = True
    if c_saves and p_saves:
        c_end, p_end = c_saves[-1], p_saves[-1]
        same = c_end[1:] == p_end[1:]
        save_ok = same
        print(f'save slot {c_end[0]}: console {" ".join(c_end[1:])} | port {" ".join(p_end[1:])}'
              f' -> {"same" if same else "DIFFERENT"}')
    if c_tops and p_tops:
        same = c_tops[-1] == p_tops[-1]
        save_ok = save_ok and same
        print(f'top score: console {" ".join(c_tops[-1])} | port {" ".join(p_tops[-1])}'
              f' -> {"same" if same else "DIFFERENT"}')

    checked = len(c_rows) - missing
    if mismatched_rows == 0 and missing == 0 and save_ok:
        print(f'IDENTICAL: {checked} rows, save and top score')
        return 0
    print(f'DIFFER: {mismatched_rows} of {checked} rows')
    return 1


if __name__ == '__main__':
    sys.exit(main())
