#!/usr/bin/env python3
"""SMB2U placement index -- where each macro-placed routine really lives.

SMB2U's listing is not linear. 148 of its routines are written as
`macro ROUTINE_SMB2U_Name(Address) ... endmacro` bodies and *placed*
somewhere else entirely by a `%ROUTINE_SMB2U_Name(...)` invocation, so a
routine defined at line 45993 can sit at ROM address $128F48 whose
invocation is at line 8705, inside a build-arm `if/elseif/else`.

That breaks two habits carried over from the SMB1 and SMBLL ports:

* "the label above it gives the address" -- a macro body opens with a bare
  `Main:`, and the address is either the invocation's trailing comment or
  the body's first `CODE_xxxxxx` label;
* "size a table by the gap to the next label" -- the next label in the
  file is whatever macro happens to be defined next, not the next thing in
  ROM.

And a third habit, which the first version of this tool also had: "if two
paper witnesses agree, the address is right". They are both SMASW (USA)
addresses, and SMAS (USA) is a different revision -- see README.md. So the
tool resolves every placement, finds each one in the cartridge
(romverify.py), sizes the whole listing for SMAS (USA) (sizer.py), and
checks every label against the ROM's bytes. Outputs: `index.json`,
`PLACEMENT.md` (routines) and `labels.json` (every label). Downstream, the
rule is: look an address up in labels.json rather than reading it off a
label's name.

Usage:
    py -3.13 Tools/Smb2uIndex/index.py [--disasm PATH] [--rom PATH] [--check]

`--check` exits nonzero unless every placement resolved, every ROM anchor
agrees with the sizer and every checkable label matches the cartridge --
re-run it after any disassembly update.
"""

import argparse
import json
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "SmbllAlign"))
import asmlib  # noqa: E402  (path set above)

# This port is the USA SMAS build; see CLAUDE.md's build-conditional rule.
ROM_SMAS_U = 0x0400

# asmlib's table covers SMB1/SMBLL/SMAS/Global. SMB2U's own maps are not in
# it, and the conditionals here name `!ROM_SMB2U_*`. Appended at runtime so
# `Tools/SmbllAlign` stays untouched -- another session owns that tree.
SMB2U_DEFINE_FILES = [
    ("SMB2U", "RAM_Map_SMB2U.asm"),
    ("SMB2U", "Misc_Defines_SMB2U.asm"),
]

# `%NAME(args)` with an optional trailing `; $123456` address comment.
_INVOKE = re.compile(r"^\s*%([A-Za-z0-9_]+)\((.*)\)\s*(?:;\s*(.*))?$")
_MACRO_DEF = re.compile(r"^\s*macro\s+([A-Za-z0-9_]+)\s*\((.*)\)\s*$")
_ENDMACRO = re.compile(r"^\s*endmacro\s*$")
_NAMESPACE = re.compile(r"^\s*namespace\s+([A-Za-z0-9_]+)\s*$")
# An address mentioned anywhere in a comment: `; $128F48`, `; N/A`, etc.
_ADDR_IN_COMMENT = re.compile(r"\$([0-9A-Fa-f]{6})\b")
# A placed label: `CODE_128F50:` / `DATA_11D251:`.
_ADDR_LABEL = re.compile(
    r"^\s*(?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_([0-9A-F]{6})\b")
# The disassembly's own `;$118009` placement comment on a bare label.
_ADDR_COMMENT_LINE = re.compile(r"^;\s*\$([0-9A-Fa-f]{6})\s*$")
# A literal address argument: `%ROUTINE_SMB2U_SaveGame($009152)`.
_LITERAL_ADDR = re.compile(r"^\$([0-9A-Fa-f]{1,6})$")

# Invocations that place code or data. `%FREE_BYTES` is padding and
# `%BANK_START`/`%BANK_END` are bookkeeping; neither is a routine.
PLACING_PREFIXES = ("ROUTINE_", "DATATABLE_")


class Scanner:
    """Walks one .asm file, honouring build arms, yielding events.

    The if/elseif/else bookkeeping is the same shape as asmlib.parse's --
    kept separate here because that function drops the `macro` and `%...`
    lines this tool exists to read.
    """

    def __init__(self, cond):
        self.cond = cond
        self.stack = []

    def live(self):
        return all(f[0] for f in self.stack)

    def directive(self, s):
        """Returns True if `s` was an if/elseif/else/endif and was consumed."""
        head = s.split()[0].lower() if s.split() else ""
        low = s.lower()
        if head not in ("if", "elseif") and low not in ("else", "endif"):
            return False
        if head == "if":
            take = self.cond.test(asmlib._IF.match(s).group(2))
            live = self.live()
            self.stack.append([take and live, take and live])
        elif head == "elseif":
            if self.stack:
                prev = self.stack[-1]
                live = all(f[0] for f in self.stack[:-1])
                take = (not prev[1]) and live and self.cond.test(
                    asmlib._IF.match(s).group(2))
                prev[0] = take
                prev[1] = prev[1] or take
        elif low == "else":
            if self.stack:
                prev = self.stack[-1]
                live = all(f[0] for f in self.stack[:-1])
                prev[0] = (not prev[1]) and live
                prev[1] = True
        else:
            if self.stack:
                self.stack.pop()
        return True


def scan_definitions(lines, cond):
    """Every `macro NAME(...)` body, with the addresses it carries inside.

    Returns {name: {...}}. `inner_addr` is the body's first placed label or
    `;$xxxxxx` comment -- the second, independent witness to where the macro
    ends up, used to cross-check the invocation's comment.
    """
    scanner = Scanner(cond)
    macros = {}
    cur = None
    depth_at_open = 0

    for no, raw in enumerate(lines, 1):
        text = raw.split(";")[0].rstrip()
        s = text.strip()
        comment = raw.split(";", 1)[1].strip() if ";" in raw else ""

        # A bare `;$118009` line places the label above it. Most macro bodies
        # open `namespace X / %InsertMacroAtXPosition(<Address>) / Main:` with
        # no such comment, but where one exists it annotates the entry label
        # and so outranks the invocation's own trailing comment.
        if cur is not None and cur["head_addr"] is None and cur["inner_addr"] is None:
            m = _ADDR_COMMENT_LINE.match(raw.strip())
            if m:
                cur["head_addr"] = int(m.group(1), 16)

        if not s:
            continue
        if scanner.directive(s):
            continue

        m = _MACRO_DEF.match(s)
        if m:
            # Build arms inside a macro body can nest; remember the depth so
            # a stray `endif` cannot close the body early.
            cur = {
                "name": m.group(1),
                "params": [p.strip() for p in m.group(2).split(",") if p.strip()],
                "def_line": no,
                "end_line": None,
                "namespace": None,
                "head_addr": None,
                "inner_addr": None,
                "inner_addr_line": None,
                "live": scanner.live(),
            }
            macros[m.group(1)] = cur
            depth_at_open = len(scanner.stack)
            continue

        if cur is not None and _ENDMACRO.match(s) and len(scanner.stack) == depth_at_open:
            cur["end_line"] = no
            cur = None
            continue

        if cur is None:
            continue

        m = _NAMESPACE.match(s)
        if m and cur["namespace"] is None and m.group(1).lower() != "off":
            cur["namespace"] = m.group(1)
            continue

        if cur["inner_addr"] is None:
            m = _ADDR_LABEL.match(s)
            if m:
                cur["inner_addr"] = int(m.group(1), 16)
                cur["inner_addr_line"] = no

    return macros


def scan_invocations(lines, cond, source):
    """Every live `%ROUTINE_*` / `%DATATABLE_*` placement in one file.

    Only invocations on a *taken* build arm are reported: a
    `%ROUTINE_...(NULLROM)` under the Japanese arm is not in this ROM.
    """
    scanner = Scanner(cond)
    out = []
    in_macro = None
    depth_at_open = 0

    for no, raw in enumerate(lines, 1):
        text = raw.split(";")[0].rstrip()
        s = text.strip()
        comment = raw.split(";", 1)[1].strip() if ";" in raw else ""
        if not s:
            continue
        if scanner.directive(s):
            continue

        m = _MACRO_DEF.match(s)
        if m:
            in_macro = m.group(1)
            depth_at_open = len(scanner.stack)
            continue
        if in_macro and _ENDMACRO.match(s) and len(scanner.stack) == depth_at_open:
            in_macro = None
            continue

        m = _INVOKE.match(s)
        if not m:
            continue
        name, args = m.group(1), m.group(2).strip()
        if not name.startswith(PLACING_PREFIXES):
            continue
        if not scanner.live():
            continue

        addr_arg = None
        lm = _LITERAL_ADDR.match(args)
        if lm:
            addr_arg = int(lm.group(1), 16)

        cm = _ADDR_IN_COMMENT.search(comment)
        out.append({
            "macro": name,
            "arg": args,
            "addr_from_arg": addr_arg,
            "addr_from_comment": int(cm.group(1), 16) if cm else None,
            "comment": comment,
            "source": source,
            "line": no,
            "enclosing_macro": in_macro,
        })
    return out


def build(disasm):
    for entry in SMB2U_DEFINE_FILES:
        if entry not in asmlib.DEFINE_FILES:
            asmlib.DEFINE_FILES.append(entry)
    defines = asmlib.load_defines(disasm)
    # Values (operands, sizes, addresses) go through asar's own arithmetic;
    # `defines` stays for CondEval, whose conditions are fully parenthesised.
    import asarmath
    adefs = asarmath.Defines(disasm, asmlib.DEFINE_FILES)

    listing = os.path.join(disasm, "SMB2U", "Routine_Macros_SMB2U.asm")
    rommap = os.path.join(disasm, "SMAS", "RomMap", "ROM_Map_SMAS_U.asm")
    listing_lines = asmlib._read(listing)
    rommap_lines = asmlib._read(rommap)

    macros = scan_definitions(listing_lines,
                              asmlib.CondEval(defines, ROM_SMAS_U))
    invocations = scan_invocations(listing_lines,
                                   asmlib.CondEval(defines, ROM_SMAS_U),
                                   "Routine_Macros_SMB2U.asm")
    invocations += scan_invocations(rommap_lines,
                                    asmlib.CondEval(defines, ROM_SMAS_U),
                                    "ROM_Map_SMAS_U.asm")

    entries = []
    problems = []
    placed = set()

    for inv in invocations:
        name = inv["macro"]
        mac = macros.get(name)
        # Only SMB2U's own macros. ROM_Map_SMAS_U.asm places every game's
        # routines, so without this filter the index fills with SMB1, SMBLL
        # and SMB3 entries. Keying on "the body is in SMB2U's listing" also
        # catches the two routines relocated into the shell's bank $00
        # (SaveGame at $009152), which a name filter on the invocation site
        # would have to special-case.
        if mac is None:
            continue

        # Witnesses, in decreasing authority:
        #  * a literal address argument -- the assembler acts on it;
        #  * a `;$xxxxxx` comment at the head of the body, which annotates
        #    the entry label itself;
        #  * the invocation's trailing comment.
        # The body's first CODE_/DATA_ label is NOT a witness: it is
        # whatever label appears first *inside* the routine, typically a few
        # instructions past the entry point (ProcessTitleScreen is placed at
        # $128F48 and its first label is CODE_128F50). It is used below as a
        # consistency check instead.
        addr, why = None, None
        if inv["addr_from_arg"] is not None:
            addr, why = inv["addr_from_arg"], "argument"
        elif mac["head_addr"] is not None:
            addr, why = mac["head_addr"], "body head comment"
        elif inv["addr_from_comment"] is not None:
            addr, why = inv["addr_from_comment"], "invocation comment"

        conflict = None
        cand = {k: v for k, v in (("argument", inv["addr_from_arg"]),
                                  ("body head comment", mac["head_addr"]),
                                  ("invocation comment", inv["addr_from_comment"]))
                if v is not None}
        if len(set(cand.values())) > 1:
            conflict = ", ".join("%s=$%06X" % (k, v) for k, v in sorted(cand.items()))
            problems.append("%s: witnesses disagree (%s)" % (name, conflict))

        # The first inner label must lie at or after the entry, in the same
        # bank. A violation means the placement is wrong, not merely undocumented.
        inner = mac["inner_addr"]
        if addr is not None and inner is not None:
            if (inner >> 16) != (addr >> 16):
                problems.append("%s: placed at $%06X but first inner label is "
                                "$%06X -- different bank" % (name, addr, inner))
            elif inner < addr:
                problems.append("%s: placed at $%06X but first inner label "
                                "$%06X precedes it" % (name, addr, inner))

        if addr is None:
            problems.append("%s: no address from any witness (invoked %s:%d, arg %r)"
                            % (name, inv["source"], inv["line"], inv["arg"]))

        placed.add(name)
        entries.append({
            "macro": name,
            "namespace": mac["namespace"],
            "address": addr,
            "address_source": why,
            "conflict": conflict,
            "def_line": mac["def_line"],
            "end_line": mac["end_line"],
            "first_inner_label": mac["inner_addr"],
            "body_lines": (mac["end_line"] - mac["def_line"]) if mac["end_line"] else None,
            "invoked_in": inv["source"],
            "invoked_line": inv["line"],
            "enclosing_macro": inv["enclosing_macro"],
            "arg": inv["arg"],
            "comment": inv["comment"],
        })

    # A macro body with no live invocation is code this ROM does not contain
    # (a PAL/Japanese-only routine), or an invocation this tool failed to
    # read. Either way it must be listed, not silently dropped.
    unplaced = [n for n, m in sorted(macros.items())
                if n.startswith(PLACING_PREFIXES) and n not in placed]

    entries.sort(key=lambda e: (e["address"] is None, e["address"] or 0))
    return {
        "rom": "SMAS (USA)",
        "macros_defined": len(macros),
        "placements": entries,
        "unplaced_macro_bodies": unplaced,
        "problems": problems,
    }, macros, {"defines": defines, "adefs": adefs, "listing_lines": listing_lines}


def verify_against_rom(index, ctx, rom):
    """Find each placement in the cartridge; record where it really is.

    Adds to every entry:
      rom_address   the entry point's real address, or None
      entry_shift   rom_address - the paper address
      label_shift   how far the body's own CODE_/DATA_ labels are off --
                    the number a translator needs, since the labels are
                    what the listing's branches and tables are written in
      verify        "verified", "ambiguous (N)", "not found",
                    "weak signature", or why the body could not be encoded
    """
    import romverify
    defines = ctx["defines"]
    adefs = ctx["adefs"]
    lines = ctx["listing_lines"]
    counts = {}
    for e in index["placements"]:
        cond = asmlib.CondEval(defines, ROM_SMAS_U)
        sig, label_off, label_addr, stopped = romverify.signature(
            lines, e["def_line"] - 1, e["end_line"] or len(lines), cond, adefs)
        fixed = sum(1 for b in sig if b is not None)
        e["signature_fixed_bytes"] = fixed
        e["rom_address"] = e["entry_shift"] = e["label_shift"] = None

        if e["address"] is None:
            e["verify"] = "no paper address"
        elif fixed < 6:
            e["verify"] = "weak signature (%d fixed bytes%s)" % (
                fixed, "; " + stopped if stopped else "")
        else:
            hits = romverify.find(rom, sig, e["address"] >> 16)
            e["_hits"] = hits
            e["_label_off"], e["_label_addr"] = label_off, label_addr
            if not hits:
                e["verify"] = "not found in bank $%02X" % (e["address"] >> 16)
            elif len(hits) == 1:
                _settle(e, hits[0])
                e["verify"] = "verified"
            else:
                e["verify"] = "ambiguous (%d)" % len(hits)

    _resolve_by_region(index["placements"])

    for e in index["placements"]:
        for k in ("_hits", "_label_off", "_label_addr"):
            e.pop(k, None)
        v = e["verify"]
        key = ("verified by region" if v.startswith("verified (by region")
               else "inferred" if v.startswith("inferred") else v.split(" (")[0])
        counts[key] = counts.get(key, 0) + 1
    index["verification"] = counts
    index["shift_regions"] = _regions(index["placements"])
    return counts


def size_labels(index, macros, ctx, disasm, rom, here):
    """Every SMB2U label's SMAS (USA) address, via sizer.py, checked twice.

    Writes labels.json: {label: {"smas_u": addr, "listing": addr-in-name or
    null, "shift": difference or null, "line": listing line}}.
    """
    import sizer
    anchors = {e["macro"]: e["rom_address"] for e in index["placements"]
               if e.get("rom_address") is not None and e["verify"].startswith("verified")}
    s = sizer.run(disasm, ctx["defines"], ctx["adefs"], macros, ctx["listing_lines"], anchors)

    agree = [a for a in s.anchor_checks if a[1] == a[2]]
    disagree = [a for a in s.anchor_checks if a[1] != a[2]]
    passed, failed, skipped = sizer.check_labels(s, rom)

    out = {}
    for name, addr in sorted(s.labels.items(), key=lambda kv: kv[1]):
        m = re.match(r"^(?:CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER)_([0-9A-F]{6})$", name)
        paper = int(m.group(1), 16) if m else None
        out[name] = {
            "smas_u": "$%06X" % addr,
            "listing": "$%06X" % paper if paper is not None else None,
            "shift": (addr - paper) if paper is not None else None,
            "line": s.label_lines.get(name, (None, None))[1],
        }
    with open(os.path.join(here, "labels.json"), "w", encoding="utf-8") as fh:
        json.dump(out, fh, indent=1)

    report = {
        "labels": len(s.labels),
        "anchor_checks_agree": len(agree),
        "anchor_checks_disagree": [
            {"macro": n, "sized": "$%06X" % a, "rom": "$%06X" % b, "diff": a - b}
            for n, a, b in disagree],
        "gaps": [{"where": w, "why": y} for w, y in s.gaps],
        "label_check_passed": passed,
        "label_check_failed": [{"label": n, "addr": "$%06X" % a, "why": y}
                               for n, a, y in failed],
        "label_check_skipped": skipped,
    }
    index["labels"] = report
    return report


def _settle(e, rom_addr):
    e["rom_address"] = rom_addr
    e["entry_shift"] = rom_addr - e["address"]
    if e.get("_label_off") is not None:
        e["label_shift"] = (rom_addr + e["_label_off"]) - e["_label_addr"]


def _neighbour_shift(entries, i):
    """The shift this entry's region has, from the verified entries around it.

    Both the nearest verified entry before and the nearest after (same bank,
    by paper address) must agree; if they disagree, this entry sits on a
    region boundary and nothing can be inferred.
    """
    e = entries[i]
    bank = e["address"] >> 16

    def nearest(rng):
        for j in rng:
            o = entries[j]
            if o["address"] is None or (o["address"] >> 16) != bank:
                return None
            if o["verify"] == "verified" and o["entry_shift"] is not None:
                return o["entry_shift"]
        return None

    before = nearest(range(i - 1, -1, -1))
    after = nearest(range(i + 1, len(entries)))
    if before is not None and after is not None:
        return before if before == after else None
    return before if before is not None else after


def _resolve_by_region(entries):
    """Settle ambiguous and unmatchable entries from their region's shift.

    * An ambiguous entry whose hits include paper + region-shift takes that
      hit: that is a match, confirmed by position, so it counts as verified.
    * An entry with no usable signature (an incbin, a table of pointers) is
      given paper + region-shift but marked *inferred* -- nothing in the ROM
      was actually matched, so it must not read as verified.
    Nearest-to-paper, the obvious tie-break, is biased toward the wrong hit
    in any shifted region, which is precisely where ambiguity matters.
    """
    for i, e in enumerate(entries):
        if e["address"] is None or e["verify"] == "verified":
            continue
        s = _neighbour_shift(entries, i)
        if e["verify"].startswith("ambiguous"):
            if s is not None and (e["address"] + s) in e["_hits"]:
                _settle(e, e["address"] + s)
                e["verify"] = "verified (by region, %d hits)" % len(e["_hits"])
            # else: stays ambiguous, with no rom_address -- deliberately
        elif s is not None:
            e["rom_address"] = e["address"] + s
            e["entry_shift"] = s
            e["verify"] = "inferred from region (%s)" % e["verify"]


def _regions(entries):
    """Contiguous runs of verified entries sharing one shift, per bank."""
    out = []
    for e in entries:
        if e["address"] is None or e["entry_shift"] is None or not e["verify"].startswith("verified"):
            continue
        bank = e["address"] >> 16
        if out and out[-1]["bank"] == bank and out[-1]["shift"] == e["entry_shift"]:
            out[-1]["last_paper"] = e["address"]
            out[-1]["count"] += 1
        else:
            out.append({"bank": bank, "shift": e["entry_shift"],
                        "first_paper": e["address"], "last_paper": e["address"],
                        "count": 1})
    return out


def write_markdown(path, index):
    rows = []
    rows.append("# SMB2U placement index\n")
    rows.append("Generated by `Tools/Smb2uIndex/index.py`. **Do not edit by "
                "hand** -- re-run the tool.\n")
    rows.append("Why this exists: SMB2U's listing places %d routines through "
                "macros, so a routine's file position is not its ROM address. "
                "See `docs/SMB2U_PORT_PLAN.md` §2.3.\n"
                % index["macros_defined"])
    rows.append("**The paper address is not the cartridge's address.** The "
                "listing's two paper witnesses -- an invocation's trailing "
                "comment and the body's own `CODE_xxxxxx` labels -- can agree "
                "with each other and both be wrong: `VBlankRoutine` is "
                "`$1191F0` on paper and `$119194` in the cartridge. `ROM` is "
                "where the body's leading bytes were actually found in the "
                "user's dump, and is the address to use.\n")
    rows.append("`Label shift` is how far this routine's own `CODE_`/`DATA_` "
                "labels are from the cartridge: add it to any label address "
                "read out of this body. It can differ from `Entry shift` -- "
                "`SaveGame`'s placement argument is right (`$009152`) while "
                "its labels are `$42` low.\n")
    if "verification" in index:
        rows.append("Verification: " + ", ".join(
            "%s %d" % (k, v) for k, v in sorted(index["verification"].items())) + "\n")
    rows.append("| Paper | ROM | Entry shift | Label shift | Routine | Verify | Body lines | Defined at |")
    rows.append("| --- | --- | --- | --- | --- | --- | --- | --- |")

    def shift(v):
        if v is None:
            return "-"
        return "0" if v == 0 else ("**%+d** (`%s$%X`)" % (v, "-" if v < 0 else "+", abs(v)))

    for e in index["placements"]:
        paper = "$%06X" % e["address"] if e["address"] is not None else "**?**"
        rom = "$%06X" % e["rom_address"] if e.get("rom_address") is not None else "-"
        note = " **CONFLICT: %s**" % e["conflict"] if e["conflict"] else ""
        rows.append("| `%s` | `%s` | %s | %s | `%s`%s | %s | %s | %s |" % (
            paper, rom, shift(e.get("entry_shift")), shift(e.get("label_shift")),
            e["macro"], note, e.get("verify", "-"),
            e["body_lines"] if e["body_lines"] is not None else "-",
            e["def_line"] if e["def_line"] is not None else "-"))
    if index["unplaced_macro_bodies"]:
        rows.append("\n## Macro bodies with no placement in this build\n")
        rows.append("Not in the USA SMAS ROM (a PAL/Japanese-only arm), or a "
                    "placement this tool could not read. Check before "
                    "translating any of them.\n")
        for n in index["unplaced_macro_bodies"]:
            rows.append("- `%s`" % n)
    if index["problems"]:
        rows.append("\n## Problems\n")
        for p in index["problems"]:
            rows.append("- %s" % p)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(rows) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--disasm", help="disassembly checkout (default: the usual one)")
    ap.add_argument("--check", action="store_true",
                    help="exit nonzero if anything is unresolved or conflicting")
    ap.add_argument("--rom", help="SMAS (USA) dump to verify against "
                    "(default: the repo's rom/*.sfc)")
    args = ap.parse_args()

    disasm = asmlib.find_disasm(args.disasm)
    index, macros, ctx = build(disasm)

    here = os.path.dirname(os.path.abspath(__file__))
    rom_path = args.rom
    if rom_path is None:
        import glob
        found = glob.glob(os.path.join(here, "..", "..", "rom", "*.sfc"))
        rom_path = found[0] if found else None
    if rom_path:
        with open(rom_path, "rb") as fh:
            rom = fh.read()
        if len(rom) % 1024 == 512:
            rom = rom[512:]  # copier header
        verify_against_rom(index, ctx, rom)
        label_report = size_labels(index, macros, ctx, disasm, rom, here)
        # A paper-only complaint ("the first inner label precedes the
        # placement") is exactly what a label shift is. Once the routine has
        # been found in the cartridge and its label shift measured, it is
        # explained, not a problem -- SaveGame's labels are +$42 from its
        # (correct) placement argument, and that is recorded per routine.
        explained = {e["macro"] for e in index["placements"]
                     if e["verify"].startswith("verified") and e.get("label_shift") is not None}
        index["problems"] = [p for p in index["problems"]
                             if not (p.split(":")[0] in explained
                                     and ("precedes it" in p or "different bank" in p))]
    else:
        label_report = None
        print("no ROM found: paper addresses only (NOT verified)")

    with open(os.path.join(here, "index.json"), "w", encoding="utf-8") as fh:
        json.dump(index, fh, indent=1)
    write_markdown(os.path.join(here, "PLACEMENT.md"), index)

    resolved = sum(1 for e in index["placements"] if e["address"] is not None)
    print("macro bodies:        %d" % index["macros_defined"])
    print("placements found:    %d (%d resolved)" % (len(index["placements"]), resolved))
    print("unplaced bodies:     %d" % len(index["unplaced_macro_bodies"]))
    print("problems:            %d" % len(index["problems"]))
    for p in index["problems"][:20]:
        print("  ! %s" % p)
    if "verification" in index:
        print("ROM verification:    %s" % ", ".join(
            "%s %d" % (k, v) for k, v in sorted(index["verification"].items())))
        shifted = [e for e in index["placements"]
                   if e.get("entry_shift") not in (None, 0) or e.get("label_shift") not in (None, 0)]
        print("paper != cartridge:  %d" % len(shifted))
        print("shift regions (verified entries only):")
        for r in index["shift_regions"]:
            print("  bank $%02X  paper $%06X-$%06X  shift %+d ($%X)  [%d routines]" % (
                r["bank"], r["first_paper"], r["last_paper"], r["shift"],
                abs(r["shift"]), r["count"]))
        for e in index["placements"]:
            if not e["verify"].startswith("verified"):
                print("  unverified: $%06X %s -- %s" % (e["address"], e["macro"], e["verify"]))
    if label_report:
        r = label_report
        print("labels sized:        %d" % r["labels"])
        print("sizer vs ROM anchors: %d agree, %d disagree" % (
            r["anchor_checks_agree"], len(r["anchor_checks_disagree"])))
        for d in r["anchor_checks_disagree"][:10]:
            print("  ! %(macro)s sized %(sized)s, ROM %(rom)s (%(diff)+d)" % d)
        print("labels vs ROM bytes: %d pass, %d fail, %d too short to check" % (
            r["label_check_passed"], len(r["label_check_failed"]), r["label_check_skipped"]))
        for f in r["label_check_failed"][:15]:
            print("  ! %(label)s at %(addr)s: %(why)s" % f)
        print("PC lost %d times:" % len(r["gaps"]))
        for g in r["gaps"][:25]:
            print("  - %(where)s: %(why)s" % g)
    if args.check:
        bad = bool(index["problems"]) or resolved != len(index["placements"])
        if label_report is None:
            bad = True   # --check means "verified", and nothing was
        else:
            bad = bad or bool(label_report["anchor_checks_disagree"]) \
                or bool(label_report["label_check_failed"])
        print("CHECK: %s" % ("FAIL" if bad else "PASS"))
        return 1 if bad else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
