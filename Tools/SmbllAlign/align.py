#!/usr/bin/env python3
"""Match every SMBLL routine to its SMB1 counterpart, and say how far apart
they are.

    py -3.13 Tools/SmbllAlign/align.py                  # summary + report files
    py -3.13 Tools/SmbllAlign/align.py --file Player.cpp
    py -3.13 Tools/SmbllAlign/align.py --diff 0DB52F

SMBLL inside SMAS is a modified *copy* of SMB1's engine: roughly four
fifths of its instructions are identical to SMB1's once RAM defines are
resolved (asmlib.py explains why the raw figure is much lower). This tool
turns that into a work list. For each SMBLL routine it reports the SMB1
routine it corresponds to, the similarity, the instruction-level diff, and
which `Source/Games/SMB1/*.cpp` already holds the counterpart's
translation -- so porting a file means copying the SMB1 file and applying
the deltas listed here, rather than translating from scratch.

How the matching works, and why it is not a plain file diff: a whole-bank
sequence diff loses alignment as soon as the two banks' sizes drift, which
is what makes a naive comparison score genuinely-near-identical routines
as different (SMBLL's pause-window setup is SMB1's, but sits at a
different offset). So the work is done per routine, by five passes run to
a fixpoint because no one of them is enough on its own:

1. **name** -- SMBLL_Foo <-> SMB1_Foo. Free, but there are only two: SMBLL
   names almost nothing (asmlib.py), so there is far too little here to
   seed a call-graph walk, which is why the passes have to feed each other
   rather than run once in order.
2. **similarity** -- greedy best-match on normalised bodies, strongest
   claim first, with several candidates each so a routine whose first
   choice is taken still gets its second. This finds the big distinctive
   routines that then anchor everything else.
3. **callgraph** -- for a matched pair, align their ordered callee lists
   and pair those off. This is what recovers routines that moved.
4. **neighbour** -- both games lay routines out in ROM order, so the
   routine after a matched one is very likely the routine after its
   counterpart. This rescues the short routines, which have no
   distinctive body but do have a position.
5. **exact** -- short routines whose normalised text is identical and
   unique.

Routines still unmatched after all five are the genuinely new SMBLL code.

`validate()` then checks the result against something the matcher never
looked at: whether the pairs stay monotonic in address order. See its
docstring.
"""

import argparse
import difflib
import glob
import json
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import asmlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

# The regions each game actually occupies in a SMAS (USA) cart. Everything
# outside them in `Routine_Macros_*.asm` belongs to the standalone-ROM
# builds, which `ROM_Map_SMAS_U.asm` does not assemble -- porting out of
# those macros would be porting code that is not in the cartridge.
IN_CART = {
    # SMB1: its two routines in the shell's bank $00 (the top score at
    # $009041 and its neighbours) plus banks $03-$05.
    "SMB1": [(0x008F00, 0x009100), (0x038000, 0x05FFFF)],
    # SMBLL: SMBLL_SaveGame at $0090AC, the ending at $00C000-$00E5C4, and
    # banks $0D-$0F. Bank $10 is graphics only.
    "SMBLL": [(0x008F00, 0x009100), (0x00C000, 0x00E5FF), (0x0D8000, 0x0FFFFF)],
}

# A routine has to be this long before a similarity ratio says anything;
# below it, matching is only trusted when the call graph produced it.
MIN_GREEDY = 6
# Similarity floor for a greedy (non-call-graph) match to be accepted.
GREEDY_FLOOR = 0.60

IDENTICAL, NEAR, DIVERGED, REWRITTEN, NEW = (
    "identical", "near", "diverged", "rewritten", "new")


def classify(ratio):
    """`new` means no counterpart at all; `rewritten` means one was found
    (by the call graph or by position) but little of it survives."""
    if ratio is None:
        return NEW
    if ratio >= 0.999:
        return IDENTICAL
    if ratio >= 0.90:
        return NEAR
    if ratio >= GREEDY_FLOOR:
        return DIVERGED
    return REWRITTEN


# --------------------------------------------------------------------------
# Loading
# --------------------------------------------------------------------------

def load(disasm, game):
    defs = asmlib.load_defines(disasm)
    path = os.path.join(disasm, game, "Routine_Macros_%s.asm" % game)
    lines, cond, hints = asmlib.parse(path, defs, defs["!ROM_SMAS_U"])
    segs = asmlib.segment(lines, defs, hints, IN_CART[game])
    segs = [s for s in segs if len(s)]
    if cond.unparsed:
        print("warning: %d build conditionals could not be evaluated (kept): %s"
              % (len(set(cond.unparsed)), sorted(set(cond.unparsed))[:3]),
              file=sys.stderr)
    return segs


def port_owners(b1_segs):
    """SMB1 label -> the `Source/Games/SMB1/*.cpp` files that hold it.

    The port tags every translated routine with its `CODE_` address, so a
    direct lookup is exact for a routine *entry*. It misses the branch
    targets inside one, though -- `CODE_03B775` sits in the middle of a
    function the port tags only by its entry address -- and those are a
    third of the instructions. So an untagged label inherits the files of
    the nearest tagged label below it in the same bank, which is the
    function it falls inside.
    """
    direct = defaultdict(set)
    pattern = os.path.join(REPO, "Source", "Games", "SMB1", "*.cpp")
    for path in glob.glob(pattern):
        base = os.path.basename(path)
        with open(path, encoding="utf-8", errors="replace") as fh:
            text = fh.read()
        for tok in re.findall(r"CODE_[0-9A-F]{6}|SMB1_[A-Za-z0-9_]+", text):
            direct[tok].add(base)

    owner = {}
    carried, carried_bank = set(), None
    for s in sorted(b1_segs, key=lambda x: x.addr or 0):
        bank = (s.addr or 0) >> 16
        if bank != carried_bank:
            carried, carried_bank = set(), bank
        hit = direct.get(s.label)
        if hit:
            carried = set(hit)
        owner[s.label] = set(carried)
    return owner


# --------------------------------------------------------------------------
# Matching
# --------------------------------------------------------------------------

def ratio(a, b):
    if not a.body and not b.body:
        return 1.0
    return difflib.SequenceMatcher(None, a.body, b.body, autojunk=False).ratio()


class Matcher:
    """Pairs SMBLL segments with SMB1 segments.

    SMBLL names almost nothing (see asmlib.py), so there are only two
    routines whose name anchors the call graph -- far too few to walk
    outwards from. The passes below therefore feed each other and are run
    to a fixpoint: greedy similarity finds the big distinctive routines,
    the call graph and address-order neighbourhood then propagate from
    those into the small ones that similarity alone cannot score.
    """

    def __init__(self, ll_segs, b1_segs):
        self.ll = ll_segs
        self.b1 = b1_segs
        self.ll_by = {s.label: s for s in ll_segs}
        self.b1_by = {s.label: s for s in b1_segs}
        self.ll_order = sorted(ll_segs, key=lambda s: s.addr or 0)
        self.b1_order = sorted(b1_segs, key=lambda s: s.addr or 0)
        self.b1_index = {s.label: i for i, s in enumerate(self.b1_order)}
        self.pairs = {}
        self.taken = set()

    def pair(self, a, b, how):
        if a.label in self.pairs or b.label in self.taken:
            return False
        self.pairs[a.label] = (b, how)
        self.taken.add(b.label)
        return True

    def unmatched_ll(self):
        return [s for s in self.ll if s.label not in self.pairs]

    # -- passes -----------------------------------------------------------

    def by_name(self):
        """SMBLL_Foo <-> SMB1_Foo. Only a handful, but they are free."""
        n = 0
        for s in self.ll:
            if not s.is_named:
                continue
            b = self.b1_by.get(re.sub(r"^SMBLL_", "SMB1_", s.label))
            if b is not None and self.pair(s, b, "name"):
                n += 1
        return n

    def by_callgraph(self):
        """For each matched pair, align their callee lists and pair those off.

        Aligning on callee *bodies* rather than positions means a shared
        callee still lines up when one game calls something the other does
        not.
        """
        n = 0
        queue = list(self.pairs)
        seen = set()
        while queue:
            key = queue.pop()
            if key in seen:
                continue
            seen.add(key)
            a = self.ll_by[key]
            b = self.pairs[key][0]
            ca = [self.ll_by[c] for c in a.calls if c in self.ll_by]
            cb = [self.b1_by[c] for c in b.calls if c in self.b1_by]
            if not ca or not cb:
                continue
            sm = difflib.SequenceMatcher(None, [x.key() for x in ca],
                                         [x.key() for x in cb], autojunk=False)
            for op, i1, i2, j1, j2 in sm.get_opcodes():
                if op in ("delete", "insert"):
                    continue
                for k in range(min(i2 - i1, j2 - j1)):
                    x, y = ca[i1 + k], cb[j1 + k]
                    if op == "replace" and ratio(x, y) < 0.35:
                        continue
                    if self.pair(x, y, "callgraph"):
                        n += 1
                        queue.append(x.label)
        return n

    def by_neighbour(self):
        """Both banks keep roughly the ROM's own routine order.

        So if SMBLL routine i-1 matched SMB1 routine j, routine i is very
        likely j+1. This is what rescues the short routines -- a 3
        instruction stub has no distinctive body, but it has a position.
        """
        n = 0
        for idx, a in enumerate(self.ll_order):
            if a.label in self.pairs:
                continue
            for step, delta in ((-1, 1), (1, -1)):
                nb = idx + step
                if not (0 <= nb < len(self.ll_order)):
                    continue
                hit = self.pairs.get(self.ll_order[nb].label)
                if not hit:
                    continue
                j = self.b1_index.get(hit[0].label)
                if j is None:
                    continue
                j += delta
                if not (0 <= j < len(self.b1_order)):
                    continue
                b = self.b1_order[j]
                if b.label in self.taken:
                    continue
                # A neighbour's position is evidence, not proof: still ask
                # for a real resemblance, just a weaker one than greedy.
                if ratio(a, b) < 0.45:
                    continue
                if self.pair(a, b, "neighbour"):
                    n += 1
                    break
        return n

    def by_similarity(self):
        """Greedy best-match, strongest claim first.

        Each SMBLL routine offers several candidates rather than one, so a
        routine whose first choice is taken by a better-scoring claimant
        still gets its second.
        """
        rest_a = [s for s in self.unmatched_ll() if len(s) >= MIN_GREEDY]
        by_size = defaultdict(list)
        for s in self.b1:
            if s.label not in self.taken and len(s) >= MIN_GREEDY:
                by_size[len(s)].append(s)
        cands = []
        for a in rest_a:
            span = max(4, int(len(a) * 0.5))
            scored = []
            for size in range(len(a) - span, len(a) + span + 1):
                for b in by_size.get(size, ()):
                    r = ratio(a, b)
                    if r >= GREEDY_FLOOR:
                        scored.append((r, b))
            scored.sort(key=lambda t: -t[0])
            for r, b in scored[:5]:
                cands.append((r, a, b))
        n = 0
        for r, a, b in sorted(cands, key=lambda t: -t[0]):
            if self.pair(a, b, "greedy"):
                n += 1
        return n

    def by_exact_small(self):
        """Short routines whose normalised text is identical and unique."""
        free = defaultdict(list)
        for s in self.b1:
            if s.label not in self.taken:
                free[s.key()].append(s)
        n = 0
        for a in self.unmatched_ll():
            hits = free.get(a.key())
            if hits and len(hits) == 1 and self.pair(a, hits[0], "exact"):
                n += 1
        return n

    def run(self):
        self.by_name()
        for _ in range(8):
            moved = (self.by_similarity() + self.by_callgraph()
                     + self.by_neighbour() + self.by_exact_small())
            if not moved:
                break
        return self.pairs


def match(ll_segs, b1_segs):
    return Matcher(ll_segs, b1_segs).run()


# --------------------------------------------------------------------------
# Reporting
# --------------------------------------------------------------------------

def build_rows(ll_segs, pairs, owner):
    rows = []
    for s in ll_segs:
        hit = pairs.get(s.label)
        b = hit[0] if hit else None
        r = ratio(s, b) if b else None
        files = sorted(owner.get(b.label, ())) if b else []
        # Instructions this routine shares verbatim with its counterpart:
        # the part of the work that is already translated, as opposed to
        # the routine-level class, which calls a 95%-shared routine
        # "diverged" on the strength of a handful of lines.
        same = 0
        if b:
            sm = difflib.SequenceMatcher(None, s.body, b.body, autojunk=False)
            same = sum(i2 - i1 for op, i1, i2, _, _ in sm.get_opcodes()
                       if op == "equal")
        rows.append({
            "smbll": s.label,
            "addr": s.addr,
            "instrs": len(s),
            "same_instrs": same,
            "smb1": b.label if b else None,
            "smb1_addr": b.addr if b else None,
            "similarity": round(r, 4) if r is not None else None,
            "how": hit[1] if hit else None,
            "class": classify(r),
            "port_files": files,
        })
    rows.sort(key=lambda x: (x["addr"] if x["addr"] is not None else 0))
    return rows


def summarise(rows):
    total = sum(r["instrs"] for r in rows)
    by_class = Counter()
    instr_by_class = Counter()
    for r in rows:
        by_class[r["class"]] += 1
        instr_by_class[r["class"]] += r["instrs"]

    out = []
    out.append("SMBLL routines: %d  (%d instructions in-cart)" % (len(rows), total))
    out.append("")
    out.append("  %-10s %7s %10s %7s" % ("class", "routines", "instrs", "share"))
    for cls in (IDENTICAL, NEAR, DIVERGED, REWRITTEN, NEW):
        out.append("  %-10s %7d %10d %6.1f%%"
                   % (cls, by_class[cls], instr_by_class[cls],
                      100.0 * instr_by_class[cls] / max(1, total)))
    same = sum(r["same_instrs"] for r in rows)
    out.append("")
    out.append("  %d of %d instructions (%.1f%%) are verbatim identical to a line"
               % (same, total, 100.0 * same / max(1, total)))
    out.append("  in the matched SMB1 routine -- that is the share of SMBLL that is")
    out.append("  already translated in Source/Games/SMB1/. The %d 'new' routines"
               % by_class[NEW])
    out.append("  (%d instructions) have no SMB1 counterpart at all and have to be"
               % instr_by_class[NEW])
    out.append("  translated from the disassembly the long way.")

    # Per port file: where the SMBLL work actually lands.
    per = defaultdict(lambda: Counter())
    for r in rows:
        for f in (r["port_files"] or ["(not ported in SMB1 / no counterpart)"]):
            per[f]["instrs"] += r["instrs"]
            per[f]["same"] += r["same_instrs"]
            per[f][r["class"]] += r["instrs"]
    out.append("")
    out.append("  %-30s %8s %8s %7s %8s %7s"
               % ("port file (SMB1 side)", "instrs", "verbatim", "%", "to edit", "new"))
    for f, c in sorted(per.items(), key=lambda kv: -(kv[1]["instrs"] - kv[1]["same"])):
        out.append("  %-30s %8d %8d %6.0f%% %8d %7d"
                   % (f[:30], c["instrs"], c["same"],
                      100.0 * c["same"] / max(1, c["instrs"]),
                      c["instrs"] - c["same"], c[NEW]))
    return "\n".join(out)


def table_map(ll_segs, pairs):
    """Which SMBLL data table corresponds to which SMB1 one.

    `Segment.body` anonymises data labels, because the two games keep the
    same table at different addresses and the alignment must not care. But
    the correspondence is exactly what the asset manifest needs: SMBLL's
    counterpart of `SMB1_LevelData` is whatever table its version of the
    level loader reads. So: align a matched pair's bodies, and wherever an
    aligned *equal* instruction names a table on both sides, that is one
    vote for those two tables corresponding.

    Reported with the vote count, because one shared instruction is a
    coincidence and fifteen are not.
    """
    votes = defaultdict(Counter)
    for a in ll_segs:
        hit = pairs.get(a.label)
        if not hit:
            continue
        b = hit[0]
        sm = difflib.SequenceMatcher(None, a.body, b.body, autojunk=False)
        for op, i1, i2, j1, j2 in sm.get_opcodes():
            if op != "equal":
                continue
            for k in range(i2 - i1):
                ra, rb = a.refs[i1 + k], b.refs[j1 + k]
                if ra and rb:
                    votes[rb][ra] += 1

    out = []
    for smb1 in sorted(votes):
        cands = votes[smb1].most_common()
        best, n = cands[0]
        total = sum(c for _, c in cands)
        out.append({
            "smb1": smb1, "smbll": best, "votes": n, "total": total,
            "rivals": [c for c in cands[1:]],
        })
    out.sort(key=lambda r: -r["votes"])
    return out


def show_refs(ll_segs, pairs, want):
    """Every label reference in one matched routine, both sides side by side.

    This is the question that comes up constantly while editing a copied
    SMB1 function: "this reads `DATA_039445` -- what does SMBLL read
    here?" `--diff` cannot answer it, because the bodies deliberately
    anonymise label identities so the alignment does not care about them.
    """
    want = want.upper().lstrip("$")
    hits = [s for s in ll_segs
            if want in s.label.upper()
            or (s.addr is not None and "%06X" % s.addr == want)]
    if not hits:
        raise SystemExit("no SMBLL routine matching %r" % want)
    for s in hits:
        hit = pairs.get(s.label)
        if not hit:
            print("%s: no SMB1 counterpart" % s.label)
            continue
        b = hit[0]
        print("=" * 64)
        print("%s  vs  %s" % (s.label, b.label))
        sm = difflib.SequenceMatcher(None, s.body, b.body, autojunk=False)
        seen = set()
        for op, i1, i2, j1, j2 in sm.get_opcodes():
            for k in range(min(i2 - i1, j2 - j1)):
                ra, rb = s.refs[i1 + k], b.refs[j1 + k]
                if not ra and not rb:
                    continue
                key = (ra, rb, op)
                if key in seen:
                    continue
                seen.add(key)
                mark = " " if op == "equal" else "~"
                print("  %s SMB1 %-38s SMBLL %s"
                      % (mark, rb or "--", ra or "--"))


def validate(rows):
    """A confidence check that does not depend on the matcher's own scores.

    Both games lay their routines out in ROM order, so a correct match set
    is mostly *monotonic*: SMBLL routines in one bank map to SMB1 routines
    in one bank, in the same order. Two things fall out of that, and both
    are reported rather than silently trusted:

    - **Bank mapping.** SMBLL bank $00 -> SMB1 bank $04 came out with 61 of
      62 pairs sharing one low-word delta ($1800), which is what a
      relocated copy looks like. A pair that crosses to an unexpected bank
      is a likely false match.
    - **Order inversions.** Within a bank pair, a match whose SMB1 address
      runs backwards against its neighbours' is suspect.
    """
    by_bank = defaultdict(list)
    for r in rows:
        if r["smb1_addr"] is None or r["addr"] is None:
            continue
        by_bank[r["addr"] >> 16].append(r)

    out = ["", "  match consistency (routines follow ROM order, so a correct",
           "  match set is mostly monotonic; these are the exceptions):"]
    suspects = []
    for bank, rs in sorted(by_bank.items()):
        counts = Counter(r["smb1_addr"] >> 16 for r in rs)
        main, n_main = counts.most_common(1)[0]
        deltas = Counter((r["smb1_addr"] & 0xFFFF) - (r["addr"] & 0xFFFF)
                         for r in rs if (r["smb1_addr"] >> 16) == main)
        top_delta, n_delta = deltas.most_common(1)[0]
        out.append("    SMBLL $%02X -> SMB1 $%02X: %d/%d pairs"
                   " (commonest low-word delta $%X x%d)"
                   % (bank, main, n_main, len(rs), top_delta & 0xFFFF, n_delta))
        for r in rs:
            if (r["smb1_addr"] >> 16) != main:
                suspects.append(r)
        # Order inversions inside the main bank mapping.
        seq = [r for r in sorted(rs, key=lambda x: x["addr"])
               if (r["smb1_addr"] >> 16) == main]
        inversions = sum(1 for a, b in zip(seq, seq[1:])
                         if b["smb1_addr"] < a["smb1_addr"])
        out.append("      order inversions: %d of %d" % (inversions, max(0, len(seq) - 1)))

    if suspects:
        out.append("    cross-bank matches (check these by hand):")
        for r in suspects:
            out.append("      %-16s $%06X -> %-22s $%06X  sim %.2f  via %s"
                       % (r["smbll"], r["addr"], r["smb1"], r["smb1_addr"],
                          r["similarity"] or 0.0, r["how"]))
    return "\n".join(out)


def markdown(rows, summary):
    lines = ["# SMBLL -> SMB1 routine alignment", "",
             "Generated by `Tools/SmbllAlign/align.py`. Addresses are the",
             "disassembly's label addresses; see `shiftmap.py` for where those",
             "differ from the cartridge's.", "", "```", summary, "```", "",
             "## Every SMBLL routine", "",
             "| SMBLL | instrs | same | SMB1 counterpart | sim | class | matched by | port file |",
             "| --- | ---: | ---: | --- | ---: | --- | --- | --- |"]
    for r in rows:
        lines.append("| `%s` | %d | %d | %s | %s | %s | %s | %s |" % (
            r["smbll"], r["instrs"], r["same_instrs"],
            "`%s`" % r["smb1"] if r["smb1"] else "--",
            "%.2f" % r["similarity"] if r["similarity"] is not None else "--",
            r["class"], r["how"] or "--",
            ", ".join(r["port_files"]) or "--"))
    return "\n".join(lines) + "\n"


def show_diff(ll_segs, b1_segs, pairs, want):
    want = want.upper().lstrip("$")
    hits = [s for s in ll_segs
            if want in s.label.upper()
            or (s.addr is not None and "%06X" % s.addr == want)]
    if not hits:
        raise SystemExit("no SMBLL routine matching %r" % want)
    for s in hits:
        hit = pairs.get(s.label)
        print("=" * 72)
        if not hit:
            print("%s  (%d instrs) -- no SMB1 counterpart: new SMBLL code"
                  % (s.label, len(s)))
            for b in s.body:
                print("  " + b)
            continue
        b = hit[0]
        print("%s  vs  %s   similarity %.3f   matched by %s"
              % (s.label, b.label, ratio(s, b), hit[1]))
        print("-" * 72)
        for line in difflib.unified_diff(b.body, s.body, "SMB1", "SMBLL",
                                         lineterm="", n=2):
            print(line)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disasm", help="disassembly checkout (else $SMAS_DISASM)")
    ap.add_argument("--diff", metavar="LABEL|ADDR",
                    help="print the instruction diff for one SMBLL routine")
    ap.add_argument("--file", metavar="NAME.cpp",
                    help="list the routines whose SMB1 counterpart lives in "
                         "this port file, most-divergent first")
    ap.add_argument("--out", default=os.path.join(HERE, "report"),
                    help="report basename (.md and .json are written)")
    ap.add_argument("--refs", metavar="LABEL|ADDR",
                    help="print every label reference in one matched routine, "
                         "SMB1 and SMBLL side by side")
    ap.add_argument("--tables", action="store_true",
                    help="print the SMB1 -> SMBLL data-table correspondence "
                         "(what the asset manifest needs)")
    ap.add_argument("--no-write", action="store_true",
                    help="print the summary only")
    args = ap.parse_args()

    disasm = asmlib.find_disasm(args.disasm)
    ll_segs = load(disasm, "SMBLL")
    b1_segs = load(disasm, "SMB1")
    pairs = match(ll_segs, b1_segs)
    owner = port_owners(b1_segs)
    rows = build_rows(ll_segs, pairs, owner)

    if args.diff:
        show_diff(ll_segs, b1_segs, pairs, args.diff)
        return

    if args.refs:
        show_refs(ll_segs, pairs, args.refs)
        return

    if args.tables:
        tm = table_map(ll_segs, pairs)
        print("%-16s -> %-16s %6s %6s  %s"
              % ("SMB1 table", "SMBLL table", "votes", "total", "rivals"))
        for t in tm:
            print("%-16s -> %-16s %6d %6d  %s"
                  % (t["smb1"], t["smbll"], t["votes"], t["total"],
                     ", ".join("%s x%d" % r for r in t["rivals"]) or "--"))
        print("\n%d tables mapped" % len(tm))
        return

    if args.file:
        want = args.file
        sel = [r for r in rows if any(want in f for f in r["port_files"])]
        sel.sort(key=lambda r: (r["similarity"] if r["similarity"] is not None else -1))
        print("%-22s %6s %-22s %6s  %s" % ("SMBLL", "instrs", "SMB1", "sim", "class"))
        for r in sel:
            print("%-22s %6d %-22s %6s  %s"
                  % (r["smbll"], r["instrs"], r["smb1"] or "--",
                     "%.2f" % r["similarity"] if r["similarity"] is not None else "--",
                     r["class"]))
        print("\n%d routines, %d instructions" % (len(sel), sum(r["instrs"] for r in sel)))
        return

    summary = summarise(rows) + "\n" + validate(rows)
    print(summary)
    if not args.no_write:
        with open(args.out + ".json", "w", encoding="utf-8") as fh:
            json.dump(rows, fh, indent=1)
        with open(args.out + ".md", "w", encoding="utf-8") as fh:
            fh.write(markdown(rows, summary))
        print("\nwrote %s.md and %s.json" % (args.out, args.out))


if __name__ == "__main__":
    main()
