#!/usr/bin/env python3
"""Everything reachable from a routine in SMB3's listing: a scoping tool.

    py -3.13 Tools/Smb3Index/reach.py SMB3_ProcessTitleScreen_Main [--stop LABEL ...] [--list]

A fork of Tools/Smb2uIndex/reach.py (the SMB2U session's; never edit it
from here) with two things SMB3's listing needs: labels inside a
`namespace X` macro body resolve as `X_label` (so `SMB3_GetRand_Main` is
found), and the game prefix is `SMB3_`.

Walks the listing from the entry label, following fall-through, branches,
JSR/JSL/JMP/JML/BRL targets and `dw`/`dl` label tables (a `JMP (table,x)`
dispatch, or `JSL SMB3_ExecutePtr_*` followed by its inline table, reaches
every entry), and reports the reachable code labels with their SMAS (USA)
addresses, grouped by bank, plus the listing lines covered. `--stop` names
routines to treat as leaves (already ported, or another unit's) so a unit's
own extent can be measured.

Addresses come from labels.json; nothing here is guessed from label names.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SmbllAlign"))
sys.path.insert(0, HERE)
import asmlib  # noqa: E402
import game  # noqa: E402

LABEL = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*|\.[A-Za-z0-9_]+)\s*:")
NAMESPACE = re.compile(r"^namespace\s+([A-Za-z_][A-Za-z0-9_]*)\s*$")
FLOW = re.compile(r"^\s*(JSR|JSL|JMP|JML|BRL|BRA|BEQ|BNE|BCC|BCS|BPL|BMI|BVC|BVS)(\.[bwl])?\s+\(?([A-Za-z_][A-Za-z0-9_]*)")
TERMINAL = re.compile(r"^\s*(RTS|RTL|RTI|JMP|JML|BRA|BRL|STP)\b")
TABLE = re.compile(r"^\s*(dw|dl)\s+(.*)$", re.I)
INDIRECT = re.compile(r"^\s*(JMP|JSR)(\.w)?\s+\(([A-Za-z_][A-Za-z0-9_]*)")
CODE_PREFIXES = ("CODE_", "SMB3_", "ADDR_")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("entry", nargs="+")
    ap.add_argument("--stop", nargs="*", default=[])
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()

    disasm = asmlib.find_disasm()
    lines = asmlib._read(game.listing_path(disasm))
    labels = json.load(open(os.path.join(HERE, "labels.json")))
    # label -> line (1-based), from the file itself so local and namespaced
    # labels resolve. A name inside `namespace X` is also recorded as X_name.
    where = {}
    alias = {}   # the name a label was found under -> its canonical name
    parent = None
    namespace = None
    for no, raw in enumerate(lines, 1):
        t = raw.split(";")[0].strip()
        n = NAMESPACE.match(t)
        if n:
            namespace = None if n.group(1) == "off" else n.group(1)
            continue
        if t.lower().startswith("endmacro"):
            namespace = None
        m = LABEL.match(t)
        if not m:
            continue
        name = m.group(1)
        if name.startswith("."):
            if parent:
                where.setdefault(parent + "_" + name[1:], no)
        else:
            parent = name
            where.setdefault(name, no)
            if namespace:
                where.setdefault(namespace + "_" + name, no)
                alias[namespace + "_" + name] = name

    def resolve(tok, ns):
        # Inside a namespace, a bare local name refers to the namespaced one.
        if ns and (ns + "_" + tok) in where:
            return ns + "_" + tok
        return tok

    stop = set(args.stop)
    seen_lines = set()
    reached = set()
    work = [(e, None) for e in args.entry]
    while work:
        name, ns = work.pop()
        name = resolve(name, ns)
        if name in reached or name in stop:
            continue
        reached.add(name)
        no = where.get(name)
        if no is None:
            continue
        # The namespace in force at that line, for its own local references.
        cur_ns = None
        for k in range(no - 1, -1, -1):
            t = lines[k].split(";")[0].strip()
            n = NAMESPACE.match(t)
            if n:
                cur_ns = None if n.group(1) == "off" else n.group(1)
                break
            if t.lower().startswith(("endmacro", "macro ")):
                break
        i = no - 1
        while i < len(lines):
            t = lines[i].split(";")[0].strip()
            seen_lines.add(i)
            if t.lower().startswith(("endmacro", "namespace off")):
                break
            m = INDIRECT.match(t)
            if m:
                work.append((m.group(3), cur_ns))
            m = FLOW.match(t)
            if m:
                work.append((m.group(3), cur_ns))
            m = TABLE.match(t)
            if m:
                for tok in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", m.group(2)):
                    if tok.startswith(CODE_PREFIXES) or (cur_ns and (cur_ns + "_" + tok) in where):
                        work.append((tok, cur_ns))
            if TERMINAL.match(t) and not INDIRECT.match(t):
                break
            i += 1
            nxt = lines[i].split(";")[0].strip() if i < len(lines) else ""
            m2 = LABEL.match(nxt)
            if m2 and m2.group(1) != name and not m2.group(1).startswith("."):
                work.append((m2.group(1), cur_ns))
                break

    def address(n):
        return labels.get(n, {}).get("smas_u") or "?"

    code = sorted((address(n), n) for n in reached if n.startswith(CODE_PREFIXES) or n in alias)
    banks = {}
    for addr, n in code:
        banks.setdefault(addr[:3] if addr != "?" else "?", []).append((addr, n))
    print("entry %s: %d reachable code labels, ~%d listing lines" % (
        " ".join(args.entry), len(code), len(seen_lines)))
    for b in sorted(banks):
        print("  bank %s: %d labels" % (b, len(banks[b])))
    if args.list:
        for addr, n in code:
            print("   %s %s (line %s)" % (addr, n, where.get(n)))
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
