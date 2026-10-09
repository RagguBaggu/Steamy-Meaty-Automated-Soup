"""Finds the locations only a big player reaches: those behind bricks.

Reads RandomizerCheck's schematics (--smb1-schematics, --smbll-schematics,
--smb3-schematics) and runs a grid model of the player over each area twice:
small, where a brick is a wall, and big, where a brick hit from below breaks
(SMB1's BumpBlock, SMB3's CODE_23D6D2). A location the big run reaches and
the small run does not is a candidate for the "big" need (logic_*.py).

    RandomizerCheck --smb1-schematics build/smb1-schematics
    py -3.13 APWorld/tools/bigreach.py smb1 [DIR] [--area NAME] [--crops] [--json OUT]

The model is a 16-pixel grid with a one-cell player: he walks, falls (a cell
sideways per cell down), jumps up to JUMP cells with up to REACH cells
sideways on the way up, and swims anywhere in a water area. A head hit bumps
the block above him: a location block is checked, a coin on top of a bumped
block is collected (any block in SMB1 and The Lost Levels, a brick in SMB3),
and a big player breaks a brick. It knows nothing of sprites -- lifts,
springboards, vines out of blocks, shells, enemies to bounce on -- or of
flight, so it reports in three tiers:

  big        reached from the area's start by the big run only;
  big-open   not reached from the start by either run, but big-only once
             every cell open to the sky and every large open space is taken
             as reachable too (beyond a lift or a pipe, say): check these by
             eye;
  unreached  reached by neither run even then (a spring, a vine, flight...);
  water      a block in an SMB1 or Lost Levels water area, where no head hit
             bumps anything (CODE_03E360's level-type test): never checked;
  fire       an SMB3 frozen coin ('f', kind "ice"): a fireball's to thaw
             (logic_smb3.py's "fire", from resolve.py), not this model's.

Each area's report also says whether a power-up block is reached small from
its start: a big need is only met in that area if a mushroom can be had
before it (the tier unlock alone does not grow anyone).
"""
import json
import pathlib
import re
import sys
from collections import deque

REPO = pathlib.Path(__file__).resolve().parents[2]

# Per game: the jump (cells up, cells across on the way up) and which bumped
# tiles collect a coin sitting on them. The jumps were measured on the port
# (2026-10-08): SMB1's small Mario rises 66 px standing and 83 px at full run
# speed, covering about 96 px forward on the way up (Smb1PlayerProbe --script
# 0:RY,70:RYB); SMB3's 71 px standing and 86 px after 40 frames' run
# (Smb3Probe --trace). Five cells up is the running jump in both.
GAMES = {
    "smb1": {"dir": "smb1-schematics", "jump": 5, "reach": 6, "coin_on": "B?H"},
    "smbll": {"dir": "smbll-schematics", "jump": 5, "reach": 6, "coin_on": "B?H"},
    "smb3": {"dir": "smb3-schematics", "jump": 5, "reach": 6, "coin_on": "B"},
}

PASSABLE = set(".ovhH=")    # '=' is a floor only: passed from below and the side
SUPPORT = set("#B?/=fm")    # stood on (SMB3's frozen coins and Munchers are ice blocks)
BUMPABLE = set("B?H")       # a head hit does something
SKY = 3                     # rows above the area the player may be in (not in water)
ROOM = 24                   # cells in an open space that the "open" runs start in
POWERUP = re.compile(r"\((power-up|mushroom or flower|mushroom or leaf)\)")


def load(path):
    text = path.read_text(encoding="utf-8")
    lines = text.split("\n")
    head = lines[0]
    grid = []
    for line in lines[2:]:
        m = re.match(r"^\s*(\d+)  (.*)$", line)
        if not m:
            break
        grid.append(m.group(2))
    width = max((len(r) for r in grid), default=0)
    grid = [r.ljust(width, ".") for r in grid]
    locs = []
    for line in text.split("locations (column, row):", 1)[-1].splitlines():
        m = re.match(r"^\s+(\d+),\s*(\d+)\s+(\w+)\s+(\d+)\s+(.*)$", line)
        if m:
            locs.append({"x": int(m.group(1)), "y": int(m.group(2)), "kind": m.group(3),
                         "id": int(m.group(4)), "name": m.group(5)})
    start = re.search(r"start (-?\d+),(-?\d+)", head)
    return {"head": head, "grid": grid, "locs": locs, "water": ", water" in head,
            "start": (int(start.group(1)), int(start.group(2))) if start else (2, 0)}


class Area:
    def __init__(self, data, game):
        self.grid = data["grid"]
        self.rows = len(self.grid)
        self.width = len(self.grid[0]) if self.grid else 0
        self.water = data["water"]
        self.top = 0 if self.water else -SKY
        self.jump = GAMES[game]["jump"]
        self.reach = GAMES[game]["reach"]
        self.coin_on = set(GAMES[game]["coin_on"])
        self.start = data["start"]

    def ch(self, x, y, changed):
        if x < 0 or x >= self.width or y >= self.rows:
            return "#" if y < self.rows else None   # the sides are walls; below the last row, a pit
        if y < 0:
            return "." if y >= self.top else "#"
        return changed.get((x, y), self.grid[y][x])

    def free(self, x, y, changed):
        c = self.ch(x, y, changed)
        return c is not None and c in PASSABLE

    def stands(self, x, y, changed):
        c = self.ch(x, y + 1, changed)
        return c is not None and c in SUPPORT

    def run(self, seeds, big):
        """The cells reached and the blocks bumped from `seeds`, breaking bricks when `big`;
        again and again, since a broken brick opens a way and an invisible block once hit is
        a used block to stand on (taken as a floor only: one he need not have hit is no wall). `changed` maps a cell to what it became."""
        changed = {}
        visited, bumped = set(), set()
        while True:
            cells, hits = self.flood(seeds, changed)
            visited |= cells
            bumped |= hits
            new = {}
            for x, y in bumped:
                c = self.grid[y][x]
                if c == "H" and (x, y) not in changed:
                    new[x, y] = "="   # stood on; not in the way (he need not have hit it)
                elif c == "B" and big and (x, y) not in changed:
                    new[x, y] = "."
            if not new:
                return visited, bumped, changed
            changed.update(new)

    def flood(self, seeds, changed):
        seen = set()
        cells = set()
        bumped = set()
        q = deque()
        for x, y in seeds:
            q.append(("F", x, y, 1, 0))
        while q:
            s = q.popleft()
            if s in seen:
                continue
            seen.add(s)
            kind, x, y, a, b = s
            if not self.free(x, y, changed):
                continue
            cells.add((x, y))
            nxt = []
            if self.water:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    if self.free(x + dx, y + dy, changed):   # (nothing is bumped under water)
                        nxt.append(("F", x + dx, y + dy, 1, 0))
            elif kind == "S":
                if not self.stands(x, y, changed):
                    nxt.append(("F", x, y, 1, 0))
                else:
                    for dx in (1, -1):
                        if self.free(x + dx, y, changed):
                            nxt.append(("S", x + dx, y, 0, 0) if self.stands(x + dx, y, changed)
                                       else ("F", x + dx, y, 1, 0))
                    nxt.append(("U", x, y, self.jump, self.reach))
            elif kind == "U":   # rising: a = rise left, b = steps across left
                if a > 0:
                    above = self.ch(x, y - 1, changed)
                    if above in BUMPABLE:     # an invisible block too: it appears under the head
                        bumped.add((x, y - 1))
                    elif self.free(x, y - 1, changed):
                        nxt.append(("U", x, y - 1, a - 1, b))
                if b > 0:
                    for dx in (1, -1):
                        if self.free(x + dx, y, changed):
                            nxt.append(("U", x + dx, y, a, b - 1))
                nxt.append(("F", x, y, 1, 0))
            else:               # falling: a = may step across
                if self.stands(x, y, changed):
                    nxt.append(("S", x, y, 0, 0))
                elif y + 1 < self.rows:
                    if self.free(x, y + 1, changed):
                        nxt.append(("F", x, y + 1, 1, 0))
                if a:
                    for dx in (1, -1):
                        if self.free(x + dx, y, changed):
                            nxt.append(("F", x + dx, y, 0, 0))
            for n in nxt:
                if n not in seen:
                    q.append(n)
        return cells, bumped

    def collects(self, loc, cells, bumped, changed):
        """Whether a run checks `loc`: a coin touched, or collected by a bump under it; a block bumped."""
        x, y = loc["x"], loc["y"]
        if loc["kind"] == "coin":
            under = (x, y + 1)
            return (x, y) in cells or (under in bumped and y + 1 < self.rows and self.grid[y + 1][x] in self.coin_on)
        return (x, y) in bumped

    def start_seeds(self):
        x, y = self.start
        x = min(max(x, 0), self.width - 1)
        y = max(y, self.top)
        while y < self.rows and not self.free(x, y, {}):
            y -= 1
            if y < self.top:
                y = self.top
                break
        return [(x, y)]

    def sky_seeds(self):
        """Every cell open to the sky: the first free cell over each column's highest support."""
        seeds = []
        if self.water:
            return seeds
        for x in range(self.width):
            for y in range(self.top, self.rows):
                if not self.free(x, y, {}):
                    break
                if self.stands(x, y, {}):
                    seeds.append((x, y))
                    break
        return seeds

    def room_seeds(self):
        """A cell to stand on in every large open space (ROOM cells or more, joined side to
        side): a part of the area a pipe or a lift leads to. A pocket sealed by bricks is
        smaller, and is what the runs are looking for, so it is never a seed."""
        seen = set()
        seeds = []
        for y0 in range(self.top, self.rows):
            for x0 in range(self.width):
                if (x0, y0) in seen or not self.free(x0, y0, {}):
                    continue
                part = []
                stack = [(x0, y0)]
                seen.add((x0, y0))
                while stack:
                    x, y = stack.pop()
                    part.append((x, y))
                    for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                        if n not in seen and n[1] >= self.top and self.free(*n, {}):
                            seen.add(n)
                            stack.append(n)
                if len(part) >= ROOM:
                    seeds += [c for c in part if self.water or self.stands(*c, {})]
        return seeds


def analyse(path, game):
    data = load(path)
    area = Area(data, game)
    if not area.grid or not data["locs"]:
        return None
    start = area.start_seeds()
    open_ = start + area.sky_seeds() + area.room_seeds()
    runs = {}
    for name, seeds in (("start", start), ("open", open_)):
        for size in ("small", "big"):
            runs[name, size] = area.run(seeds, size == "big")
    result = {"area": path.stem, "head": data["head"], "big": [], "big-open": [], "unreached": [], "water": [],
              "fire": [], "powerup_small": False}
    for loc in data["locs"]:
        if loc["kind"] == "ice":
            result["fire"].append(loc)    # (fire is the second tier: a big player too)
            continue
        if area.water and loc["kind"] == "block" and game != "smb3":
            result["water"].append(loc)   # CODE_03E360: no head hit bumps in a water area
            continue
        got = {k: area.collects(loc, *v) for k, v in runs.items()}
        if POWERUP.search(loc["name"]) and got["start", "small"]:
            result["powerup_small"] = True
        if got["start", "small"]:
            continue
        if got["start", "big"]:
            result["big"].append(loc)
        elif got["open", "small"]:
            continue
        elif got["open", "big"]:
            result["big-open"].append(loc)
        else:
            result["unreached"].append(loc)
    return result


def crop(path, locs, pad=6):
    data = load(path)
    grid = data["grid"]
    xs = [l["x"] for l in locs]
    ys = [l["y"] for l in locs]
    c0, c1 = max(0, min(xs) - pad), min(len(grid[0]) - 1, max(xs) + pad)
    r0, r1 = max(0, min(ys) - 4), min(len(grid) - 1, max(ys) + 4)
    mark = {(l["x"], l["y"]) for l in locs}
    out = ["      " + "".join(str((c // 10) % 10) if c % 10 == 0 else " " for c in range(c0, c1 + 1))]
    for r in range(r0, r1 + 1):
        out.append(f"  {r:3} " + "".join("*" if (c, r) in mark else grid[r][c] for c in range(c0, c1 + 1)))
    return "\n".join(out)


def main():
    args = sys.argv[1:]
    if not args or args[0] not in GAMES:
        raise SystemExit(__doc__)
    game = args[0]
    rest = [a for a in args[1:]]
    folder = REPO / "build" / GAMES[game]["dir"]
    if rest and not rest[0].startswith("--"):
        folder = pathlib.Path(rest.pop(0))
    only = rest[rest.index("--area") + 1] if "--area" in rest else None
    crops = "--crops" in rest
    out = pathlib.Path(rest[rest.index("--json") + 1]) if "--json" in rest else None
    results = []
    for path in sorted(folder.glob("*.txt")):
        if only and path.stem != only:
            continue
        r = analyse(path, game)
        if r:
            results.append(r)
    totals = {"big": 0, "big-open": 0, "unreached": 0, "water": 0, "fire": 0}
    for r in results:
        if not any(r[t] for t in totals):
            continue
        print(f"{r['area']}: {r['head']}")
        print(f"  a power-up reached small from the start: {'yes' if r['powerup_small'] else 'NO'}")
        for tier in totals:
            for loc in r[tier]:
                totals[tier] += 1
                print(f"  {tier:9} {loc['x']:3},{loc['y']:3}  {loc['id']}  {loc['name']}")
            if crops and r[tier] and tier in ("big", "big-open"):
                print(crop(folder / f"{r['area']}.txt", r[tier]))
    print(f"\n{game}: {len(results)} areas; " + ", ".join(f"{v} {k}" for k, v in totals.items()))
    if out:
        out.write_text(json.dumps(results, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
