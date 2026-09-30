"""Reads one SMB3 schematic (RandomizerCheck --smb3-schematics) and, per area,
lists each location with its height above the nearest surface (in cells, from
the feet of a player standing there), plus a cropped view.

    py -3.13 reach.py FILE [--min N] [--view c0-c1] [--rows r0-r1]
"""
import re
import sys

SOLID = set("#=/")


def load(path):
    lines = open(path, encoding="utf-8").read().split("\n")
    head = lines[0]
    grid = []
    for line in lines[2:]:
        m = re.match(r"^\s*(\d+)  (.*)$", line)
        if not m:
            break
        grid.append(m.group(2))
    locs = []
    started = False
    for line in lines:
        if line.startswith("locations"):
            started = True
            continue
        if started:
            m = re.match(r"^\s+(\d+),\s*(\d+)\s+(\w+)\s+(\d+)\s+(.*)$", line)
            if m:
                locs.append((int(m.group(1)), int(m.group(2)), m.group(3), int(m.group(4)), m.group(5)))
    return head, grid, locs


def cell(grid, x, y):
    if y < 0 or y >= len(grid) or x < 0 or x >= len(grid[y]):
        return "."
    return grid[y][x]


def height(grid, x, y, span=4):
    best = None
    for c in range(x - span, x + span + 1):
        for r in range(y + 1, len(grid)):
            if cell(grid, c, r) in SOLID:
                h = r - 1 - y
                best = h if best is None else min(best, h)
                break
    return best


def main():
    path = sys.argv[1]
    args = sys.argv[2:]
    minimum = 0
    view = None
    rows = None
    for i, a in enumerate(args):
        if a == "--min":
            minimum = int(args[i + 1])
        if a == "--view":
            view = tuple(int(v) for v in args[i + 1].split("-"))
        if a == "--rows":
            rows = tuple(int(v) for v in args[i + 1].split("-"))
    head, grid, locs = load(path)
    if "--auto" in args and locs:
        view = (max(0, min(l[0] for l in locs) - 6), max(l[0] for l in locs) + 6)
        rows = (max(0, min(l[1] for l in locs) - 3), min(len(grid) - 1, max(l[1] for l in locs) + 4))
    print(head)
    for x, y, kind, ident, name in locs:
        h = height(grid, x, y)
        if h is None or h >= minimum:
            print(f"  {x:3},{y:3}  h={h}  {kind:5} {ident}  {name}")
    if view:
        c0, c1 = view
        r0, r1 = rows if rows else (0, len(grid) - 1)
        ruler = "".join(str((c // 10) % 10) if c % 10 == 0 else " " for c in range(c0, c1 + 1))
        print("      " + ruler)
        for r in range(r0, r1 + 1):
            print(f"  {r:3} " + "".join(cell(grid, c, r) for c in range(c0, c1 + 1)))


main()
