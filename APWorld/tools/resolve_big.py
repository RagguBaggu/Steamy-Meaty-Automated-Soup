"""Writes APWorld/smas/logic_big.py: the SMB1, Lost Levels and SMB3 locations only a
big player reaches (behind bricks), and the blocks no head hit ever reaches.

    RandomizerCheck --smb1-schematics build/smb1-schematics
    RandomizerCheck --smbll-schematics build/smbll-schematics
    RandomizerCheck --smb3-schematics build/smb3-schematics
    py -3.13 APWorld/tools/resolve_big.py [--check]

It runs bigreach.py over each game's schematics and takes every "big" and
"big-open" candidate. The logic stays conservative that way: a location that
wrongly needs a mushroom only narrows where items may go, while one wrongly
left free can hold an item nobody small can reach. REJECT clears a candidate a
review found reachable small (say why); ACCEPT adds one a review found needs
big though the model reaches it small or not at all (a lift, a vine, a pipe
inside the area); SHELL_KICK/SHELL_GRAB are big unless a Koopa's shell is
sure (world._shell_sure). review_big.py draws the sheets. The "water"
tier -- a block in an SMB1 or Lost Levels water area, where no head hit bumps
(CODE_03E360 / CODE_0DE2ED test the level type) -- becomes NEVER: not a
location at all. --check exits 1 when logic_big.py is not what this would
write (rerun the scans and this whenever the pickup scan changes).
"""
import pathlib
import sys

import bigreach

REPO = pathlib.Path(__file__).resolve().parents[2]
OUT = REPO / "APWorld" / "smas" / "logic_big.py"
KEYS = {"smb1": "SMB1", "smbll": "SMBLL", "smb3": "SMB3"}

# The user's review of the 63 candidates (2026-10-11, build/big-review): every other candidate was confirmed.
# Candidates a review found reachable small: {game: {location ID: why}}.
REJECT: dict[str, dict[int, str]] = {"smb1": {}, "smbll": {}, "smb3": {
    593692634: "the P-switch at row 21, column 69 turns the brick into a coin and frees the disguised ? block",
    594018686: "a wood block is bumped from the side, not from below",
}}
# Locations that need a big player though the model has a small one reach them (or does not reach them at
# all): {game: {location ID: why}}.
ACCEPT: dict[str, dict[int, str]] = {"smb1": {
    1078985363: "1-2_40, review: the coins over the star brick's row",
    1078985379: "1-2_40, review: the coins over the star brick's row",
    1078985395: "1-2_40, review: the coins over the star brick's row",
    1078985411: "1-2_40, review: the coins over the star brick's row",
    1078985350: "1-2_40, review: a coin walled in by bricks",
    1078985430: "1-2_40, review: a coin walled in by bricks",
}, "smbll": {}, "smb3": {
    # 7-9's coins (the user's review of build/big-review/7-9_76_review.png, 2026-10-11): these need a big
    # player; the rest are reachable small (1-3 and 4-24 are slow and tricky without flight, but flight is not
    # needed).
    1130103393: "7-9_76, review #4",
    1130103409: "7-9_76, review #5",
    1130103425: "7-9_76, review #6",
    1130103394: "7-9_76, review #7",
    1130103410: "7-9_76, review #8",
    1130103426: "7-9_76, review #9",
    1130103395: "7-9_76, review #10",
    1130103411: "7-9_76, review #11",
    1130103427: "7-9_76, review #12",
    1130103396: "7-9_76, review #13",
    1130103412: "7-9_76, review #14",
    1130103428: "7-9_76, review #15",
    1130103397: "7-9_76, review #16",
    1130103413: "7-9_76, review #17",
    1130103429: "7-9_76, review #18",
    1130103398: "7-9_76, review #19",
    1130103414: "7-9_76, review #20",
    1130103430: "7-9_76, review #21",
    1130103399: "7-9_76, review #22",
    1130103415: "7-9_76, review #23",
    1130103431: "7-9_76, review #24",
    1130103969: "7-9_76, review #26",
    1130103970: "7-9_76, review #27",
    1130103971: "7-9_76, review #28",
    1130103972: "7-9_76, review #29",
    1130103973: "7-9_76, review #30",
    1130103974: "7-9_76, review #31",
    1130103975: "7-9_76, review #32",
    1130103976: "7-9_76, review #33",
    1130103977: "7-9_76, review #34",
    1130103978: "7-9_76, review #35",
    1130103979: "7-9_76, review #36",
    1131152556: "7-9_76, review #37",
    1130103981: "7-9_76, review #38",
    1130103982: "7-9_76, review #39",
    1130103983: "7-9_76, review #40",
    1130104400: "7-9_76, review #41",
    1130104401: "7-9_76, review #42",
    1130104402: "7-9_76, review #43",
    1130104403: "7-9_76, review #44",
    1130104404: "7-9_76, review #45",
    1130104405: "7-9_76, review #46",
    1130104406: "7-9_76, review #47",
    1130104407: "7-9_76, review #48",
    1130105570: "7-9_76, review #69",
    1130105571: "7-9_76, review #70",
    1130105572: "7-9_76, review #71",
    1130105573: "7-9_76, review #72",
    1130105574: "7-9_76, review #73",
    1130105575: "7-9_76, review #74",
    1130105577: "7-9_76, review #75",
    1130105578: "7-9_76, review #76",
    1130105579: "7-9_76, review #78",
    1130105580: "7-9_76, review #80",
    1130105581: "7-9_76, review #82",
    1130105582: "7-9_76, review #84",
}}
# Blocks a big player bumps, or a small one with a green Koopa's shell sent into them from the side -- only
# when that shell is sure to be there (no enemy shuffle) and so is the character who uses it (no random
# character). The user's review, 2026-10-11. {game: {location ID: why}}.
#  SHELL_KICK: the shell kicked where it lies; SMB1's, The Lost Levels' or SMB3's characters (not SMB2's).
#  SHELL_GRAB: the shell carried there; SMB3's Mario or Luigi only (SMB1's and The Lost Levels' cannot grab).
SHELL_KICK: dict[str, dict[int, str]] = {"smb1": {}, "smbll": {}, "smb3": {
    325585271: "3-7_24, review: the green Koopa below",
    325585274: "3-7_24, review: the green Koopa below",
}}
SHELL_GRAB: dict[str, dict[int, str]] = {"smb1": {}, "smbll": {}, "smb3": {
    57213198: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
    57213617: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
    57214023: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
    57214026: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
    57214837: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
    57214838: "2-3_9, review: a ? block over bricks, a Koopa's shell carried to it",
}}
SHELLS = {"SHELL_KICK": SHELL_KICK, "SHELL_GRAB": SHELL_GRAB}


def resolve(game):
    folder = REPO / "build" / bigreach.GAMES[game]["dir"]
    paths = sorted(folder.glob("*.txt"))
    if not paths:
        raise SystemExit(f"{folder}: no schematics (RandomizerCheck --{game}-schematics {folder})")
    big, never, seen, candidates = {}, {}, {}, set()
    for path in paths:
        r = bigreach.analyse(path, game)
        if not r:
            continue
        for tier in ("big", "big-open"):
            for loc in r[tier]:
                candidates.add(loc["id"])
                if loc["id"] not in REJECT[game]:
                    big.setdefault(loc["id"], (loc["name"], f"{r['area']}, {tier}", loc["x"], loc["y"]))
        for loc in r["water"]:
            never.setdefault(loc["id"], (loc["name"], f"{r['area']}, a water area", loc["x"], loc["y"]))
        for loc in r["all"]:
            seen[loc["id"]] = loc["name"]
    for ident, why in ACCEPT[game].items():
        if ident not in seen:
            raise SystemExit(f"{game}: ACCEPT {ident} is in no schematic ({why})")
        big[ident] = (seen[ident], why, -1, -1)
    for ident in REJECT[game]:
        if ident not in candidates:
            raise SystemExit(f"{game}: REJECT {ident} is no candidate")
    shells = {}
    for table, listed in SHELLS.items():
        shells[table] = {}
        for ident, why in listed[game].items():
            if ident not in seen:
                raise SystemExit(f"{game}: {table} {ident} is in no schematic ({why})")
            big.pop(ident, None)   # (big, or the shell: never plain BIG)
            shells[table][ident] = (seen[ident], why, -1, -1)
    return big, never, shells


def render():
    out = ['"""The locations only a big player reaches, and the blocks nothing reaches (SMB1, The Lost',
           "Levels, SMB3).",
           "",
           "Generated by APWorld/tools/resolve_big.py from bigreach.py's runs over RandomizerCheck's",
           "schematics; the review (REJECT/ACCEPT) is there. BIG needs the game's first Progressive",
           "Power-Up; NEVER is no location. IDs are catalogue IDs (Source/Randomizer/Catalog.json); the",
           "tests check each exists. Each comment names the schematic and the tier. A big need is the",
           "unlock alone: the player carries Mario's power-up between levels, so no mushroom in the level",
           "is looked for. SHELL_KICK and SHELL_GRAB are big too, unless a Koopa's shell is sure to be there",
           "and the character to use it (kicked: SMB1's, The Lost Levels' or SMB3's; carried: SMB3's only);",
           'world.py says when."""',
           "",
           "BIG: dict[str, dict[int, str]] = {"]
    nevers = []
    shell_out = {table: [] for table in SHELLS}
    counts = []
    for game, key in KEYS.items():
        big, never, shells = resolve(game)
        counts.append(f"{key}: {len(big)} big, {len(never)} never, "
                      + ", ".join(f"{len(shells[t])} {t.lower()}" for t in SHELLS))
        out.append(f'    "{key}": {{')
        for ident, (name, why, x, y) in sorted(big.items(), key=lambda kv: (kv[1][1], kv[1][3], kv[1][2])):
            out.append(f'        {ident}: "{name}",  # {why}')
        out.append("    },")
        nevers.append(f'    "{key}": {{')
        for ident, (name, why, x, y) in sorted(never.items(), key=lambda kv: kv[1][1]):
            nevers.append(f'        {ident}: "{name}",  # {why}')
        nevers.append("    },")
        for table in SHELLS:
            shell_out[table].append(f'    "{key}": {{')
            for ident, (name, why, x, y) in sorted(shells[table].items()):
                shell_out[table].append(f'        {ident}: "{name}",  # {why}')
            shell_out[table].append("    },")
    out.append("}")
    out.append("")
    out.append("NEVER: dict[str, dict[int, str]] = {")
    out += nevers
    out.append("}")
    for table, lines in shell_out.items():
        out.append("")
        out.append(f"{table}: dict[str, dict[int, str]] = {{")
        out += lines
        out.append("}")
    return "\n".join(out) + "\n", counts


def main():
    text, counts = render()
    if "--check" in sys.argv:
        current = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if current != text:
            print(f"{OUT} is stale: rerun resolve_big.py")
            sys.exit(1)
        print(f"{OUT} is current")
        return
    OUT.write_text(text, encoding="utf-8", newline="\n")
    for line in counts:
        print(line)


if __name__ == "__main__":
    main()
