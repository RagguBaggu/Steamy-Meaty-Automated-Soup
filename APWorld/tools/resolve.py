"""Resolves the SMB3 logic picks (area schematic + cells) into location IDs and
writes APWorld/smas/logic_smb3.py.

    RandomizerCheck --smb3-schematics build/smb3-schematics
    py -3.13 APWorld/tools/resolve.py [SCHEMATICS_DIR]

SCHEMATICS_DIR defaults to build/smb3-schematics. Rerun both whenever the
pickup scan changes (the IDs are the catalogue's).
"""
import os
import pathlib
import re
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]
HERE = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 and __name__ == "__main__"
                    else os.environ.get("SMB3_SCHEMATICS", REPO / "build" / "smb3-schematics"))
OUT = REPO / "APWorld" / "smas" / "logic_smb3.py"


def load(name, kind=None):
    """An area's locations, (column, row, ID, name); only those of `kind` ("coin", "block", "ice") if given."""
    text = (HERE / f"{name}.txt").read_text(encoding="utf-8")
    locs = []
    for line in text.split("locations (column, row):", 1)[1].splitlines():
        m = re.match(r"^\s+(\d+),\s*(\d+)\s+(\w+)\s+(\d+)\s+(.*)$", line)
        if m and kind in (None, m.group(3)):
            locs.append((int(m.group(1)), int(m.group(2)), int(m.group(4)), m.group(5)))
    return locs


def frozen_coins():
    """Every frozen coin (the schematics' kind "ice"; RandomizerCheck's Smb3FrozenCoin): only a
    fireball thaws one, so each needs fire, whatever the area."""
    out = []
    for path in sorted(HERE.glob("*.txt")):
        chosen = load(path.stem, "ice")
        if chosen:
            out.append((path.stem, "frozen coins: a fireball thaws each", chosen))
    if not out:
        raise SystemExit("no frozen coins in the schematics (rerun RandomizerCheck --smb3-schematics)")
    return out


def every(x, y):
    return True


def cells(*pairs):
    wanted = set(pairs)
    return lambda x, y: (x, y) in wanted


# (area schematic, need, which cells, why). Needs: "flight" (the Raccoon
# unlock), "tail" (likewise), "pwing" (the P-Wing), "impossible" (never a
# location), "tail_if_enemy_shuffle", and the two 5-Tower options'. "fire"
# (the Fire Flower unlock) is every frozen coin's, found by frozen_coins().
PICKS = [
    ("1-1_0", "flight", lambda x, y: 69 <= x <= 115 and y <= 18, "the sky coins and the 1-up brick above the hills"),
    ("1-1_109", "flight", every, "the room through the sky pipe"),
    ("1-3_111", "flight", lambda x, y: y <= 14, "the coin heaven's high ring and its 1-up brick"),
    ("1-5_115", "flight", lambda x, y: y <= 14, "the coin heaven's high ring and its 1-up brick"),
    ("1-6_7", "flight", lambda x, y: y <= 10, "the arc of seven coin groups midway"),
    ("2-3_9", "impossible", lambda x, y: x == 143 and (13 <= y <= 19 or y == 22),
     "the far-right column, all but its top block and the second and third from the bottom"),
    ("2-4_12", "flight", lambda x, y: y <= 14, "the upper area above the rock band"),
    ("3-2_124", "flight", lambda x, y: y <= 10, "the ending's upper coins and hidden 1-up"),
    ("3-5_22", "flight", lambda x, y: y <= 4, "two multi-coin bricks above the water"),
    ("4-1_142", "flight", every, "the room behind the high water"),
    ("4-3_139", "flight", lambda x, y: y <= 5, "the underground's upper coin path"),
    ("4-6_29", "flight", lambda x, y: y <= 11, "the upper platform's coins"),
    ("4-6_134", "flight", lambda x, y: y <= 11, "the upper platform's coins and block"),
    ("5-1_40", "flight", lambda x, y: y == 22 and 65 <= x <= 71, "the four 1-ups under the sky pipe"),
    ("World_5_Fortress_1_147", "flight", every, "the room through the high pipe"),
    ("World_5_Tower_146", "tail", cells((14, 21)), "the 1-up brick set in the floor"),
    ("World_5_Tower_146", "tower_pwing", cells((41, 12), (43, 6), (45, 16)), "the three 1-ups over nothing"),
    ("World_5_Exit_to_Surface_43", "tower_descent", cells((4, 22)), "the 1-up brick set in the floor, going down"),
    ("bonus_room_w4_99", "flight", lambda x, y: 35 <= x <= 44 and y <= 8,
     "the 3x10 coins behind the brick column (World 4 Fortress 2's pipe room)"),
    ("5-4_45", "flight", lambda x, y: y <= 8, "the upper path's coins"),
    ("5-6_51", "pwing", lambda x, y: (y == 20 and 93 <= x <= 95) or (y == 22 and 90 <= x <= 93) or (y == 24 and 86 <= x <= 88),
     "three coin rows out of reach but for the P-Wing"),
    ("6-3_55", "tail_if_enemy_shuffle", cells((55, 22)), "the beanstalk brick (a shell or a tail)"),
    ("bonus_room_w6_104", "flight", lambda x, y: 83 <= x <= 92 and y <= 8,
     "the 3x10 coins above 6-3's Tanooki suit room"),
    ("bonus_room_w6_104", "tail_if_enemy_shuffle", cells((87, 20)),
     "6-3's giant ? block (Tanooki suit), behind the beanstalk brick"),
    ("bonus_room_w6_104", "pwing", lambda x, y: 50 <= x <= 60 and y <= 15,
     "6-9's underground bonus room: its coin grid (the P-Wing: a narrow room for a run-up)"),
    ("World_6_Fortress_1_153", "flight", cells((33, 9)), "the second room's upper 1-up"),
    ("6-4_59", "flight", lambda x, y: (x, y) == (86, 4) or (114 <= x <= 116 and 7 <= y <= 9),
     "the upper coin block, eight coins and the hidden 1-up"),
    ("6-5_158", "flight", lambda x, y: y <= 13, "the upper chambers' coins and 1-up"),
    ("6-9_62", "flight", cells((37, 11)), "the starting room's upper 1-up"),
    ("World_6_Fortress_3_63", "flight", cells((37, 9), (89, 10), (92, 10)), "the first room's upper 1-up and coin blocks"),
    ("7-1_163", "flight", lambda x, y: 26 <= y <= 32 or (x, y) == (9, 2),
     "the enclosed coins (rows 26-32) and the top room's hidden 1-up"),
    ("7-4_69", "flight", cells((33, 18), (33, 22)), "the starting room's two 1-ups"),
    ("7-8_74", "flight", lambda x, y: y <= 8, "the ? blocks and the coin brick above the pipes"),
]

# Level clears that need something (by the catalogue's level name), and
# levels whose every location does.
CLEARS = {"6-5": ["flight"], "World 7 Fortress 1": ["flight"], "7-7": ["star2"]}
LEVELS = {"7-7": ["star2"]}


def main():
    groups = {}
    for area, need, pick, why in PICKS:
        chosen = [(x, y, ident, name) for x, y, ident, name in load(area) if pick(x, y)]
        if not chosen:
            raise SystemExit(f"{area}: nothing picked for {why}")
        groups.setdefault(need, []).append((area, why, chosen))
    groups["fire"] = frozen_coins()
    out = ['"""SMB3\'s location logic beyond the unlocks (docs/AP1_PLAN.md: the user\'s list of 2026-09-30).',
           "",
           "Generated by APWorld/tools/resolve.py from RandomizerCheck --smb3-schematics; the picks and",
           "their reasons are there. Every other SMB3 location needs nothing but its level. IDs are catalogue",
           'IDs (Source/Randomizer/Catalog.json); the tests check each exists."""',
           "",
           "# Needs: flight and tail are the Raccoon unlock (the third Progressive Power-Up); fire the Fire",
           "# Flower (the second: a frozen coin is a fireball's to thaw); pwing is the P-Wing (restocking in",
           "# Archipelago mode); star2 two Progressive Starmen (normal star time). The locations only a big",
           "# player reaches are logic_big.py's.",
           "NEEDS: dict[str, dict[int, str]] = {"]
    for need in sorted(groups):
        out.append(f'    "{need}": {{')
        for area, why, chosen in groups[need]:
            out.append(f"        # {area}: {why}")
            for x, y, ident, name in chosen:
                out.append(f'        {ident}: "{name}",  # ({x}, {y})')
        out.append("    },")
    out.append("}")
    out.append("")
    out.append("# A level's clear that needs something, and levels every location of which does.")
    out.append(f"CLEARS: dict[str, list[str]] = {CLEARS!r}")
    out.append(f"LEVELS: dict[str, list[str]] = {LEVELS!r}")
    OUT.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    for need, items in sorted(groups.items()):
        print(f"{need}: {sum(len(c) for _, _, c in items)} locations in {len(items)} areas")


if __name__ == "__main__":
    main()
