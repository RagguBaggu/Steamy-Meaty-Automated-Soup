#!/usr/bin/env python3
"""Show why one label does or does not match the cartridge.

    py -3.13 Tools/Smb2uIndex/explain.py CODE_1190AD [--at $119051] [-n 12]

Prints the listing's instructions from the label onward next to the bytes
at the label's SMAS (USA) address (from labels.json, or --at), one
instruction per row, marking the first byte that differs. This is the
instrument for every failure `index.py` reports.
"""

import argparse
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SmbllAlign"))
sys.path.insert(0, HERE)
import asmlib  # noqa: E402
import index as ix  # noqa: E402
import romverify as rv  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("label")
    ap.add_argument("--at", help="address to compare at (default: labels.json)")
    ap.add_argument("-n", type=int, default=12, help="instructions to show")
    args = ap.parse_args()

    disasm = asmlib.find_disasm()
    for e in ix.SMB2U_DEFINE_FILES:
        if e not in asmlib.DEFINE_FILES:
            asmlib.DEFINE_FILES.append(e)
    defs = asmlib.load_defines(disasm)
    import asarmath
    adefs = asarmath.Defines(disasm, asmlib.DEFINE_FILES)
    lines = asmlib._read(os.path.join(disasm, "SMB2U", "Routine_Macros_SMB2U.asm"))
    labels = json.load(open(os.path.join(HERE, "labels.json")))
    rom = open(glob.glob(os.path.join(HERE, "..", "..", "rom", "*.sfc"))[0], "rb").read()

    info = labels.get(args.label)
    if info is None and not args.at:
        sys.exit("unknown label %s (not in labels.json); pass --at" % args.label)
    addr = int((args.at or info["smas_u"]).lstrip("$"), 16)
    no = info["line"] if info else None
    if no is None:
        no = next(i for i, l in enumerate(lines, 1)
                  if l.split(";")[0].strip().startswith(args.label.split("_Main")[0] + ":"))
    live = rv.live_map(lines, asmlib.CondEval(defs, ix.ROM_SMAS_U))

    off = rv.lorom_offset(addr)
    print("%s  listing line %d  ->  SMAS (USA) $%06X  (file offset $%X)" % (
        args.label, no, addr, off))
    shown = 0
    pc = addr
    for i in range(no - 1, len(lines)):
        if shown >= args.n:
            break
        raw = lines[i]
        text = raw.split(";")[0].strip()
        if not text:
            continue
        if not live[i]:
            print("        %-5d (dead arm) %s" % (i + 1, text[:60]))
            continue
        body = text
        m = rv._LOCAL_LABEL.match(body)
        if m:
            print("  $%06X %-5d %s" % (pc, i + 1, body[:m.end()]))
            body = body[m.end():].strip()
            if not body:
                continue
        b = []
        for stmt in rv.split_statements(body):
            m = rv.INSTR.match(stmt)
            if m:
                one = rv.encode(m.group(1), m.group(2), m.group(3), adefs)
            else:
                dm = rv._DATA.match(stmt)
                one = rv._data_bytes(dm.group(1), dm.group(2), adefs) if dm else None
            if one is None:
                b = None
                break
            b.extend(one)
        if b is None:
            print("  $%06X %-5d ??  %s   <-- cannot encode" % (pc, i + 1, body[:60]))
            break
        o = rv.lorom_offset(pc)
        got = rom[o:o + len(b)]
        want = " ".join("??" if x is None else "%02X" % x for x in b)
        have = " ".join("%02X" % x for x in got)
        bad = any(x is not None and x != got[k] for k, x in enumerate(b))
        print("  $%06X %-5d %-14s rom %-14s %s%s" % (
            pc, i + 1, want, have, body[:44], "   <-- DIFFERS" if bad else ""))
        pc += len(b)
        shown += 1


if __name__ == "__main__":
    main()
