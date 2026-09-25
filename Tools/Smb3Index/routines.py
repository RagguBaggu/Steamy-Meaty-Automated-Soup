#!/usr/bin/env python3
"""The routines of a translation unit: what reach.py reaches, split into
functions and the labels inside them.

    py -3.13 Tools/Smb3Index/routines.py ENTRY [ENTRY ...] [--stop LABEL ...] [--json FILE]

Walks the listing like reach.py (namespace-aware, following fall-through,
branches, calls, jumps and `dw`/`dl` tables), but records how each label
is reached:
  - call:  the target of a JSR/JSL;
  - jump:  the target of a JMP/JML/BRL, or of a `JMP (table,x)` / an
           `SMB3_ExecutePtr` table entry;
  - branch: the target of a Bcc/BRA only;
  - fall:  reached only by falling into it from the line above.
A register-level translation makes every call/jump target a function (a
C++ member named after the label) and every branch/fall target a `goto`
label inside the function it belongs to -- except where a branch or fall
crosses from one function into another's body, which the listing's author
did freely; those are reported as `crossings`, so the translation can make
the target a function too (a tail call) instead.

Prints a summary per bank; --json writes {functions: [{name, address,
line, bank, reached_by}], crossings: [...]} for splitting the work.
Addresses come from labels.json.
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
from reach import (LABEL, NAMESPACE, FLOW, TERMINAL, TABLE, INDIRECT,  # noqa: E402
                   CODE_PREFIXES)

CALL = ("JSR", "JSL")
JUMP = ("JMP", "JML", "BRL")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("entry", nargs="+")
    ap.add_argument("--stop", nargs="*", default=[])
    ap.add_argument("--json")
    args = ap.parse_args()

    lines = asmlib._read(game.listing_path(asmlib.find_disasm()))
    labels = json.load(open(os.path.join(HERE, "labels.json")))
    where, alias = {}, {}
    parent = namespace = None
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

    # `%SetDuplicateOrNullPointer(TARGET, ALIAS)` makes ALIAS a second name
    # for TARGET (several dispatch tables name a tileset's routine by its
    # alias); resolve an alias to its target.
    dup = {}
    for raw in lines:
        m = re.search(r"%SetDuplicateOrNullPointer\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*\)", raw)
        if m:
            dup[m.group(2)] = m.group(1)

    def resolve(tok, ns):
        tok = dup.get(tok, tok)
        if ns and (ns + "_" + tok) in where:
            return ns + "_" + tok
        return tok

    def ns_at(no):
        for k in range(no - 1, -1, -1):
            t = lines[k].split(";")[0].strip()
            n = NAMESPACE.match(t)
            if n:
                return None if n.group(1) == "off" else n.group(1)
            if t.lower().startswith(("endmacro", "macro ")):
                return None
        return None

    stop = set(args.stop)
    how = {}         # label -> set of ways it is reached
    owner = {}       # label -> the label whose walk reached it by branch/fall
    reached = set()
    work = [(e, None, "entry", None) for e in args.entry]
    while work:
        name, ns, kind, src = work.pop()
        name = resolve(name, ns)
        how.setdefault(name, set()).add(kind)
        if kind in ("branch", "fall") and src:
            owner.setdefault(name, set()).add(src)
        if name in reached or name in stop:
            continue
        reached.add(name)
        no = where.get(name)
        if no is None:
            continue
        cur_ns = ns_at(no)
        i = no - 1
        last = ""  # the last line with an instruction or data on it
        while i < len(lines):
            t = lines[i].split(";")[0].strip()
            if t:
                last = t
            if t.lower().startswith(("endmacro", "namespace off")):
                break
            m = INDIRECT.match(t)
            if m:
                work.append((m.group(3), cur_ns, "jump", name))
            m = FLOW.match(t)
            if m:
                op = m.group(1)
                kind2 = "call" if op in CALL else "jump" if op in JUMP else "branch"
                work.append((m.group(3), cur_ns, kind2, name))
            m = TABLE.match(t)
            if m:
                for tok in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", m.group(2)):
                    if tok.startswith(CODE_PREFIXES) or (cur_ns and (cur_ns + "_" + tok) in where):
                        work.append((tok, cur_ns, "jump", name))
            if TERMINAL.match(t) and not INDIRECT.match(t):
                break
            i += 1
            nxt = lines[i].split(";")[0].strip() if i < len(lines) else ""
            m2 = LABEL.match(nxt)
            if m2 and m2.group(1) != name and not m2.group(1).startswith("."):
                # A `dl`/`dw` table ends the walk: what follows it is not
                # reached by falling through.
                if not TABLE.match(last):
                    work.append((m2.group(1), cur_ns, "fall", name))
                break

    def address(n):
        return labels.get(n, {}).get("smas_u") or labels.get(alias.get(n, ""), {}).get("smas_u") or "?"

    funcs = []
    for n in sorted(reached, key=lambda n: where.get(n, 0)):
        if n in stop or n not in where:
            continue
        ways = how.get(n, set())
        if ways & {"entry", "call", "jump"}:
            a = address(n)
            funcs.append({"name": n, "address": a, "line": where[n],
                          "bank": a[1:3] if a != "?" else "?", "reached_by": sorted(ways)})
    fnames = {f["name"] for f in funcs}
    # Each label belongs to the function whose body contains it: the nearest
    # function label at or above it in the listing. A branch or fall from a
    # label in one function to a label in another's body is a crossing: the
    # translation makes the target a function of its own (a tail call).
    fl = sorted((where[n], n) for n in fnames)

    def func_of(n):
        no = where.get(n, 0)
        best = None
        for line, f in fl:
            if line <= no:
                best = f
            else:
                break
        return best

    crossings = sorted({n for n, srcs in owner.items()
                        if n not in fnames and n not in stop
                        and any(func_of(s) != func_of(n) for s in srcs)})
    banks = {}
    for f in funcs:
        banks.setdefault(f["bank"], []).append(f)
    print("%d functions, %d crossings" % (len(funcs), len(crossings)))
    for b in sorted(banks):
        print("  bank $%s: %d functions" % (b, len(banks[b])))
    if args.json:
        json.dump({"functions": funcs, "crossings": crossings}, open(args.json, "w"), indent=1)
        print("wrote", args.json)


if __name__ == "__main__":
    main()
