"""Draws resolve_big.py's candidates for review: one PNG per game, each candidate
boxed in red with a number (1, 2, ... across all three games), on its area's
schematic, plus numbers.txt naming each. The reviewer answers by number;
REJECT/ACCEPT in resolve_big.py take the IDs numbers.txt gives.

    py -3.13 APWorld/tools/review_big.py [OUT_DIR]      (default build/big-review)
    py -3.13 APWorld/tools/review_big.py --area GAME AREA... [--out DIR]

--area draws every location of the named schematics instead (say smb3 7-9_76
7-9_170), numbered in windows of WINDOW columns, each box red where the logic
already needs a big player and blue where it does not, into
AREA_review.png and AREA_numbers.txt (default build/big-review).

The cells are the schematics' (RandomizerCheck --smb1-/--smbll-/--smb3-schematics):
grey solid (and SMB1's ground, which a big player's head would break too but never
meets), brown brick (a big player breaks it), yellow ? block, a gold coin,
dashed an invisible block, pale blue SMB3 ice (a dot: a frozen coin), a bar a
floor only, a wedge a slope, green a vine. Rows count from the top; the ruler
is the column, the schematic's own numbering.
"""
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

import bigreach
import resolve_big

CELL = 18
PAD_COLS = 12          # columns shown either side of a cluster
PAD_ROWS_SMB3 = 7      # rows shown above and below one in SMB3 (SMB1's areas are 13 rows: all shown)
SPLIT = 40             # candidates further apart than this many columns get panels of their own
GAME_TITLES = {"smb1": "SMB1", "smbll": "The Lost Levels", "smb3": "SMB3"}

SKY, WATER = (222, 235, 255), (185, 215, 240)
COLOURS = {"#": (110, 110, 110), "b": (110, 110, 110), "B": (176, 98, 40), "?": (240, 192, 48), "f": (190, 232, 245),
           "m": (190, 232, 245), "/": (110, 110, 110)}
RED = (220, 30, 30)
BLUE = (30, 90, 220)
WINDOW = 40            # --area: columns per panel


def font(size, bold=False):
    for name in (("arialbd.ttf", "DejaVuSans-Bold.ttf") if bold else ("arial.ttf", "DejaVuSans.ttf")):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()


F_CELL, F_TEXT, F_HEAD = font(11, True), font(13), font(16, True)


def draw_cell(d, x0, y0, c, background):
    x1, y1 = x0 + CELL - 1, y0 + CELL - 1
    d.rectangle([x0, y0, x1, y1], fill=background)
    if c in ("#", "b", "?", "B", "f", "m"):
        d.rectangle([x0, y0, x1, y1], fill=COLOURS[c], outline=(70, 70, 70) if c != "B" else (120, 60, 20))
    if c == "B":                                   # mortar
        d.line([x0, y0 + CELL // 2, x1, y0 + CELL // 2], fill=(120, 60, 20))
        d.line([x0 + CELL // 2, y0, x0 + CELL // 2, y0 + CELL // 2], fill=(120, 60, 20))
    elif c == "?":
        d.text((x0 + 5, y0 + 2), "?", fill=(120, 70, 0), font=F_CELL)
    elif c == "o":
        d.ellipse([x0 + 4, y0 + 2, x1 - 4, y1 - 2], fill=(250, 200, 30), outline=(150, 100, 0))
    elif c == "f":
        d.ellipse([x0 + 6, y0 + 5, x1 - 6, y1 - 5], fill=(250, 200, 30))
    elif c == "m":
        d.ellipse([x0 + 6, y0 + 5, x1 - 6, y1 - 5], fill=(90, 40, 120))
    elif c in ("h", "H"):
        colour = (200, 150, 0) if c == "H" else (130, 130, 130)
        for i in range(0, CELL, 4):
            d.point([(x0 + i, y0), (x0 + i, y1), (x0, y0 + i), (x1, y0 + i)], fill=colour)
    elif c == "=":
        d.rectangle([x0, y0, x1, y0 + 4], fill=(110, 110, 110))
    elif c == "/":
        d.rectangle([x0, y0, x1, y1], fill=background)
        d.polygon([(x0, y1), (x1, y1), (x1, y0)], fill=COLOURS["/"])
    elif c == "v":
        d.line([x0 + CELL // 2, y0, x0 + CELL // 2, y1], fill=(40, 150, 40), width=3)


def clusters(cands):
    """Candidates in one area split where they lie more than SPLIT columns apart."""
    cands = sorted(cands, key=lambda c: c["x"])
    out = [[cands[0]]]
    for c in cands[1:]:
        if c["x"] - out[-1][-1]["x"] > SPLIT:
            out.append([])
        out[-1].append(c)
    return out


def panel(game, area, cands, title, cols=None):
    data = bigreach.load(pathlib.Path(resolve_big.REPO / "build" / bigreach.GAMES[game]["dir"] / f"{area}.txt"))
    grid = data["grid"]
    rows, width = len(grid), len(grid[0])
    c0 = max(0, min(c["x"] for c in cands) - PAD_COLS)
    c1 = min(width - 1, max(c["x"] for c in cands) + PAD_COLS)
    if cols:                                     # --area: exactly its window
        c0, c1 = cols[0], min(width - 1, cols[1])
    if game == "smb3":
        r0 = max(0, min(c["y"] for c in cands) - PAD_ROWS_SMB3)
        r1 = min(rows - 1, max(c["y"] for c in cands) + PAD_ROWS_SMB3)
    else:
        r0, r1 = 0, rows - 1
    background = WATER if data["water"] else SKY
    left, top = 34, 46
    w = left + (c1 - c0 + 1) * CELL + 10
    h = top + (r1 - r0 + 1) * CELL + 10 + 18 * len(cands) + 8
    img = Image.new("RGB", (max(w, 560), h), (255, 255, 255))
    d = ImageDraw.Draw(img)
    d.text((6, 4), title, fill=(0, 0, 0), font=F_HEAD)
    for col in range(c0, c1 + 1):               # the ruler: every fifth column
        if col % 5 == 0:
            d.text((left + (col - c0) * CELL + 1, 26), str(col), fill=(90, 90, 90), font=F_CELL)
    for row in range(r0, r1 + 1):
        y = top + (row - r0) * CELL
        d.text((4, y + 2), str(row), fill=(90, 90, 90), font=F_CELL)
        for col in range(c0, c1 + 1):
            draw_cell(d, left + (col - c0) * CELL, y, grid[row][col], background)
    for c in cands:                              # the candidates, numbered in their cells
        x0, y0 = left + (c["x"] - c0) * CELL, top + (c["y"] - r0) * CELL
        colour = c.get("colour", RED)
        d.rectangle([x0 - 1, y0 - 1, x0 + CELL, y0 + CELL], outline=colour, width=2)
        label = str(c["n"])
        tw = d.textlength(label, font=F_CELL)
        d.rectangle([x0 + 1, y0 + 3, x0 + CELL - 2, y0 + CELL - 3], fill=colour)
        d.text((x0 + (CELL - tw) / 2, y0 + 3), label, fill=(255, 255, 255), font=F_CELL)
    y = top + (r1 - r0 + 1) * CELL + 8
    for c in cands:
        if "status" in c:
            tier = f"   [{c['status']}]"
        else:
            tier = "" if c["tier"] == "big" else f"   [{c['tier']}: only once lifts, pipes and open sky count as reached]"
        d.text((8, y), f"#{c['n']}  {c['name']}{tier}", fill=(0, 0, 0), font=F_TEXT)
        y += 18
    return img


def area_sheets(game, areas, out):
    """--area: every location of each named schematic, numbered, coloured by the logic as it stands."""
    global CELL
    CELL = 24                                     # room for three-digit numbers
    big, never, shells = resolve_big.resolve(game)
    shell_ids = {i for table in shells.values() for i in table}
    for area in areas:
        data = bigreach.load(pathlib.Path(resolve_big.REPO / "build" / bigreach.GAMES[game]["dir"] / f"{area}.txt"))
        locs = sorted(data["locs"], key=lambda l: (l["x"], l["y"]))
        if not locs:
            print(f"{area}: no locations")
            continue
        windows = {}
        for loc in locs:
            windows.setdefault(loc["x"] // WINDOW, []).append(loc)
        n, lines, panels = 0, [], []
        for key in sorted(windows):
            group = []
            for loc in windows[key]:
                n += 1
                status = ("big" if loc["id"] in big else "big unless a shell" if loc["id"] in shell_ids
                          else "never" if loc["id"] in never else "small")
                group.append({"id": loc["id"], "name": loc["name"], "x": loc["x"], "y": loc["y"], "n": n,
                              "status": status, "colour": RED if status != "small" else BLUE})
                lines.append(f"{n:3}  {loc['id']:>10}  {loc['name']}  [{status}]")
            panels.append(panel(game, area, group, f"{GAME_TITLES[game]} -- schematic {area}, columns "
                                                   f"{key * WINDOW}-{key * WINDOW + WINDOW - 1} "
                                                   f"(red: needs big now, blue: small)",
                                cols=(key * WINDOW, key * WINDOW + WINDOW - 1)))
        width = max(p.width for p in panels)
        sheet = Image.new("RGB", (width, sum(p.height for p in panels) + 12 * len(panels)), (255, 255, 255))
        y = 0
        for p in panels:
            sheet.paste(p, (0, y))
            y += p.height
            ImageDraw.Draw(sheet).line([0, y + 5, width, y + 5], fill=(180, 180, 180), width=2)
            y += 12
        sheet.save(out / f"{area}_review.png")
        (out / f"{area}_numbers.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"{out / (area + '_review.png')}: {n} locations, {len(panels)} panels")


def main():
    if "--area" in sys.argv:
        args = sys.argv[sys.argv.index("--area") + 1:]
        out = resolve_big.REPO / "build" / "big-review"
        if "--out" in args:
            out = pathlib.Path(args[args.index("--out") + 1])
            args = args[:args.index("--out")]
        out.mkdir(parents=True, exist_ok=True)
        area_sheets(args[0], args[1:], out)
        return
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else resolve_big.REPO / "build" / "big-review")
    out.mkdir(parents=True, exist_ok=True)
    n = 0
    lines = []
    for game, key in resolve_big.KEYS.items():
        big, _, _ = resolve_big.resolve(game)
        by_area = {}
        for ident, (name, why, x, y) in sorted(big.items(), key=lambda kv: (kv[1][1], kv[1][3], kv[1][2])):
            area, tier = why.split(", ")[:2] if x >= 0 else ("(accepted)", "accepted")
            by_area.setdefault(area, []).append({"id": ident, "name": name, "x": x, "y": y, "tier": tier})
        panels = []
        for area, cands in by_area.items():
            for group in clusters(cands):
                group.sort(key=lambda c: (c["x"], c["y"]))
                for c in group:
                    n += 1
                    c["n"] = n
                    lines.append(f"{n:3}  {key:5}  {c['id']:>10}  {area:28}  {c['name']}  [{c['tier']}]")
                panels.append(panel(game, area, group, f"{GAME_TITLES[game]} {group[0]['name'].split(' (')[0]} "
                                                       f"-- schematic {area}"))
        width = max(p.width for p in panels)
        sheet = Image.new("RGB", (width, sum(p.height for p in panels) + 12 * len(panels)), (255, 255, 255))
        y = 0
        for p in panels:
            sheet.paste(p, (0, y))
            y += p.height
            ImageDraw.Draw(sheet).line([0, y + 5, width, y + 5], fill=(180, 180, 180), width=2)
            y += 12
        path = out / f"{game}_big_candidates.png"
        sheet.save(path)
        print(f"{path}: {len(panels)} panels")
    (out / "numbers.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{out / 'numbers.txt'}: {n} candidates")


if __name__ == "__main__":
    main()
