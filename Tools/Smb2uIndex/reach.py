#!/usr/bin/env python3
"""Everything reachable from a routine in SMB2U's listing: a scoping tool.

    py -3.13 Tools/Smb2uIndex/reach.py CODE_12FAD5 [--stop LABEL ...] [--list]

Walks the listing from the entry label, following fall-through, branches,
JSR/JSL/JMP/JML/BRL targets and `dw`/`dl` label tables (a `JMP (table,x)`
dispatch reaches every entry of its table), and reports the reachable code
labels with their SMAS (USA) addresses, grouped by bank, plus the total
listing lines covered. `--stop` names routines to treat as leaves (already
ported, or another unit's) so a unit's own extent can be measured.

Addresses come from labels.json; nothing here is guessed from label names.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SmbllAlign"))
import asmlib  # noqa: E402

LABEL = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*|\.[A-Za-z0-9_]+)\s*:")
FLOW = re.compile(r"^\s*(JSR|JSL|JMP|JML|BRL|BRA|BEQ|BNE|BCC|BCS|BPL|BMI|BVC|BVS)(\.[bwl])?\s+\(?([A-Za-z_][A-Za-z0-9_]*)")
TERMINAL = re.compile(r"^\s*(RTS|RTL|RTI|JMP|JML|BRA|BRL|STP)\b")
TABLE = re.compile(r"^\s*(dw|dl)\s+(.*)$", re.I)
INDIRECT = re.compile(r"^\s*(JMP|JSR)(\.w)?\s+\(([A-Za-z_][A-Za-z0-9_]*)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("entry", nargs="+")
    ap.add_argument("--stop", nargs="*", default=[])
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()

    disasm = asmlib.find_disasm()
    lines = asmlib._read(os.path.join(disasm, "SMB2U", "Routine_Macros_SMB2U.asm"))
    labels = json.load(open(os.path.join(HERE, "labels.json")))
    # label -> line (1-based), from the file itself so local labels resolve.
    where = {}
    parent = None
    for no, raw in enumerate(lines, 1):
        t = raw.split(";")[0].strip()
        m = LABEL.match(t)
        if m:
            name = m.group(1)
            if name.startswith("."):
                if parent:
                    where.setdefault(parent + "_" + name[1:], no)
            else:
                parent = name
                where.setdefault(name, no)

    stop = set(args.stop)
    seen_lines = set()
    reached = set()
    work = list(args.entry)
    while work:
        name = work.pop()
        if name in reached or name in stop:
            continue
        reached.add(name)
        no = where.get(name)
        if no is None:
            continue
        i = no - 1
        pending_table = None
        while i < len(lines):
            t = lines[i].split(";")[0].strip()
            seen_lines.add(i)
            if t.lower().startswith(("endmacro", "namespace off")):
                break
            m = INDIRECT.match(t)
            if m:
                pending_table = m.group(3)
                work.append(pending_table)
                # the table's entries are followed when its lines are walked
            m = FLOW.match(t)
            if m:
                work.append(m.group(3))
            m = TABLE.match(t)
            if m:
                for tok in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", m.group(2)):
                    if tok.startswith(("CODE_", "SMB2U_", "ADDR_")):
                        work.append(tok)
            if TERMINAL.match(t) and not INDIRECT.match(t):
                # Fall-through stops, unless the next line is a data table
                # that belongs to this routine's own JMP (table,x).
                break
            i += 1
            nxt = lines[i].split(";")[0].strip() if i < len(lines) else ""
            m2 = LABEL.match(nxt)
            if m2 and m2.group(1) != name:
                work.append(m2.group(1))
                break

    code = sorted((labels.get(n, {}).get("smas_u", "?"), n) for n in reached
                  if n.startswith(("CODE_", "SMB2U_", "ADDR_")))
    banks = {}
    for addr, n in code:
        banks.setdefault(addr[:3] if addr != "?" else "?", []).append((addr, n))
    print("entry %s: %d reachable code labels, ~%d listing lines" % (
        " ".join(args.entry), len(code), len(seen_lines)))
    for b in sorted(banks):
        print("  bank %s: %d labels" % (b, len(banks[b])))
    external = sorted(n for n in reached if n.startswith(("CODE_", "SMB2U_")) and
                      not any(n == c[1] for c in code))
    if args.list:
        for addr, n in code:
            print("   %s %s (line %s)" % (addr, n, where.get(n)))
    # The listing line ranges covered, merged across gaps of a few lines
    # (blank lines, separators), for reading the unit in order.
    ranges = []
    for i in sorted(seen_lines):
        if ranges and i - ranges[-1][1] <= 6:
            ranges[-1][1] = i
        else:
            ranges.append([i, i])
    print("line ranges (%d):" % len(ranges))
    for a, b in ranges:
        print("   %d-%d (%d)" % (a + 1, b + 1, b - a + 1))


if __name__ == "__main__":
    main()
