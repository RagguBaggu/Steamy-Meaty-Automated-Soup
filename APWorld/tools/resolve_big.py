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
review found reachable small (say why); ACCEPT adds one the model could not
see (an "unreached" one: a lift, a vine, a pipe inside the area). The "water"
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
}, "smbll": {}, "smb3": {}}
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
