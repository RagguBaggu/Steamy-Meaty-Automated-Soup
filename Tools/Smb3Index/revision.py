#!/usr/bin/env python3
"""Which cartridge revision do SMB3's label names belong to?

Re-sizes the listing under each build the disassembly knows, with no ROM
anchors (so every address comes from the listing alone, starting at each
bank's %BANK_START), and counts how many address-named labels in SMB3's
code banks land exactly on their names. The revision the names were taken
from scores (nearly) all of them. SMAS (USA) is included for contrast.

    py -3.13 Tools/Smb3Index/revision.py
"""
import collections
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "SmbllAlign"))
import asmlib  # noqa: E402
import index  # noqa: E402
import sizer  # noqa: E402

BUILDS = {"SMASW_U": 0x0100, "SMASW_E": 0x0200, "SMAS_U": 0x0400, "SMAS_E": 0x0800,
          "SMAS_J1": 0x1000, "SMAS_J2": 0x2000}


def main():
    disasm = asmlib.find_disasm(None)
    for name, bit in BUILDS.items():
        index.ROM_SMAS_U = bit   # every CondEval in index/sizer reads this
        ix, macros, ctx = index.build(disasm)
        s = sizer.run(disasm, ctx["defines"], ctx["adefs"], macros, ctx["listing_lines"], {})
        per_bank = collections.defaultdict(lambda: [0, 0])
        for label, addr in s.labels.items():
            if label in s.offset_labels:
                continue
            parts = label.split("_")
            if len(parts) != 2 or len(parts[1]) != 6:
                continue
            try:
                paper = int(parts[1], 16)
            except ValueError:
                continue
            bank = paper >> 16
            if not 0x20 <= bank <= 0x2A:
                continue
            per_bank[bank][0] += 1
            per_bank[bank][1] += (addr == paper)
        tot = [sum(v[0] for v in per_bank.values()), sum(v[1] for v in per_bank.values())]
        print("%-8s %5d/%5d on their names  " % (name, tot[1], tot[0]) + " ".join(
            "$%02X:%d%%" % (b, 100 * v[1] // v[0]) for b, v in sorted(per_bank.items()) if v[0]))
    index.ROM_SMAS_U = BUILDS["SMAS_U"]


if __name__ == "__main__" and "--arms" not in sys.argv:
    main()


def differing_arms(disasm):
    """Build arms SMASW (USA) and SMAS (USA) take differently: the code
    that shifts the names, and code a by-eye reading may take wrongly."""
    import game
    for e in game.DEFINE_FILES:
        if e not in asmlib.DEFINE_FILES:
            asmlib.DEFINE_FILES.append(e)
    defines = asmlib.load_defines(disasm)
    lines = asmlib._read(game.listing_path(disasm))
    a = index.Scanner(asmlib.CondEval(defines, BUILDS["SMAS_U"]))
    b = index.Scanner(asmlib.CondEval(defines, BUILDS["SMASW_U"]))
    out = []
    for no, raw in enumerate(lines, 1):
        s = raw.split(";")[0].strip()
        if not s:
            continue
        da, db = a.directive(s), b.directive(s)
        if da or db:
            continue
        if a.live() != b.live():
            out.append((no, "SMAS_U" if a.live() else "SMASW_U", s))
    return out


if __name__ == "__main__" and "--arms" in sys.argv:
    rows = differing_arms(asmlib.find_disasm(None))
    runs = []
    for no, who, s in rows:
        if runs and no - runs[-1][1] <= 3 and runs[-1][2] == who:
            runs[-1][1] = no
            runs[-1][3] += 1
        else:
            runs.append([no, no, who, 1, s])
    for first, last, who, n, s in runs:
        print("%6d-%6d  only %-7s %3d lines  %s" % (first, last, who, n, s[:60]))
