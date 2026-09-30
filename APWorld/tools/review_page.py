"""Writes the SMB3 logic review page from the schematics and resolve.py's picks.

    SMB3_SCHEMATICS=build/smb3-schematics py -3.13 APWorld/tools/review_page.py OUT.html
"""
import html
import pathlib
import re
import sys

import resolve

HERE = resolve.HERE

NEED_LABEL = {
    "flight": "Flight",
    "tail": "Tail strike",
    "pwing": "P-Wing",
    "tower_pwing": "P-Wing (option: junk by default)",
    "tower_descent": "Tail strike (option: junk by default)",
    "impossible": "Never a location",
    "tail_if_enemy_shuffle": "Tail, if enemies are shuffled",
}
NEED_CLASS = {
    "flight": "n-flight", "tail": "n-tail", "pwing": "n-pwing", "tower_pwing": "n-pwing", "tower_descent": "n-tail",
    "impossible": "n-impossible", "tail_if_enemy_shuffle": "n-tail",
}


def grid_of(area):
    lines = (HERE / f"{area}.txt").read_text(encoding="utf-8").split("\n")
    head = lines[0]
    grid = {}
    for line in lines[2:]:
        m = re.match(r"^\s*(\d+)  (.*)$", line)
        if not m:
            break
        grid[int(m.group(1))] = m.group(2)
    return head, grid


def crop(area, marked, cols=None, rows=None, pad=8):
    """A <pre> of the area around `marked` ({(x, y): class}), picked cells wrapped in spans."""
    head, grid = grid_of(area)
    width = max(len(v) for v in grid.values())
    if cols is None:
        xs = [x for x, _ in marked] or [0]
        cols = (max(0, min(xs) - pad), min(width - 1, max(xs) + pad))
    if rows is None:
        ys = [y for _, y in marked] or [0]
        rows = (max(min(grid), min(ys) - 5), min(max(grid), max(ys) + 6))
    c0, c1 = cols
    out = []
    ruler = "".join(str((c // 10) % 10) if c % 10 == 0 else "&nbsp;" if False else " " for c in range(c0, c1 + 1))
    out.append(f'<span class="ruler">     {html.escape(ruler)}</span>')
    for r in range(rows[0], rows[1] + 1):
        line = grid.get(r, "")
        cells = []
        for c in range(c0, c1 + 1):
            ch = line[c] if c < len(line) else "."
            cls = marked.get((c, r))
            glyph = html.escape(ch)
            if cls:
                cells.append(f'<b class="{cls}">{glyph}</b>')
            elif ch == ".":
                cells.append('<i>·</i>')
            else:
                cells.append(glyph)
        out.append(f'<span class="row">{r:3d}  </span>' + "".join(cells))
    return head, "\n".join(out)


def pretty(area):
    name = area.rsplit("_", 1)[0].replace("_", " ").replace("World 5 Exit to Surface", "World 5 Exit to Surface")
    return name.replace("s Castle", "'s Castle")


def main():
    out_path = pathlib.Path(sys.argv[1])
    # Group the picks by area, in list order.
    by_area = {}
    for area, need, pick, why in resolve.PICKS:
        chosen = [(x, y, ident, name) for x, y, ident, name in resolve.load(area) if pick(x, y)]
        by_area.setdefault(area, []).append((need, why, chosen))

    sections = []
    total = 0
    for area, picks in by_area.items():
        marked = {}
        rows_html = []
        for need, why, chosen in picks:
            for x, y, ident, name in chosen:
                marked[(x, y)] = NEED_CLASS[need]
            total += len(chosen)
            rows_html.append(
                f'<li><span class="chip {NEED_CLASS[need]}">{html.escape(NEED_LABEL[need])}</span> '
                f'{html.escape(why)} <span class="count">{len(chosen)} location{"s" if len(chosen) != 1 else ""}</span></li>')
        head, pre = crop(area, marked)
        sections.append(f'''
<section class="level" id="{html.escape(area)}">
  <h3>{html.escape(pretty(area))}</h3>
  <p class="meta">{html.escape(head.replace("SMB3 ", ""))}</p>
  <ul class="picks">{"".join(rows_html)}</ul>
  <div class="scroll"><pre>{pre}</pre></div>
</section>''')

    q_html = []

    page = TEMPLATE.replace("{{QUESTIONS}}", "".join(q_html)).replace("{{SECTIONS}}", "".join(sections)).replace(
        "{{TOTAL}}", str(total))
    out_path.write_text(page, encoding="utf-8", newline="\n")
    print(f"wrote {out_path} ({len(page)} bytes, {total} marked locations)")


TEMPLATE = r'''<title>SMB3 Flight Logic Review</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Atkinson+Hyperlegible:wght@400;700&family=JetBrains+Mono:wght@400;700&display=swap">
<style>
:root {
  --ground: #f2f5f1;
  --paper: #fbfcfa;
  --ink: #1c2420;
  --muted: #5b6962;
  --rule: #d5ddd7;
  --dot: #b7c3bb;
  --flight: #2563c9;
  --flight-bg: #dbe7fb;
  --pwing: #c2410c;
  --pwing-bg: #fde3d4;
  --tail: #7c3aed;
  --tail-bg: #ece3fd;
  --star: #a16207;
  --star-bg: #fbeec8;
  --gone: #6b7280;
  --gone-bg: #e5e7eb;
  --ask: #b45309;
  --ask-bg: #fff4e0;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    color-scheme: dark;
    --ground: #121714; --paper: #181e1a; --ink: #e3eae5; --muted: #98a69e; --rule: #2c3530; --dot: #3a4640;
    --flight: #7eaaf5; --flight-bg: #1d2f4f; --pwing: #f5a068; --pwing-bg: #47261a; --tail: #b99bf7; --tail-bg: #2f2350;
    --star: #e8c160; --star-bg: #3e3218; --gone: #a3a8b1; --gone-bg: #2b2f35; --ask: #f2b35c; --ask-bg: #33270f;
  }
}
:root[data-theme="dark"] {
  color-scheme: dark;
  --ground: #121714; --paper: #181e1a; --ink: #e3eae5; --muted: #98a69e; --rule: #2c3530; --dot: #3a4640;
  --flight: #7eaaf5; --flight-bg: #1d2f4f; --pwing: #f5a068; --pwing-bg: #47261a; --tail: #b99bf7; --tail-bg: #2f2350;
  --star: #e8c160; --star-bg: #3e3218; --gone: #a3a8b1; --gone-bg: #2b2f35; --ask: #f2b35c; --ask-bg: #33270f;
}
body { background: var(--ground); color: var(--ink); font: 16px/1.55 "Atkinson Hyperlegible", system-ui, sans-serif; }
.wrap { max-width: 1080px; margin: 0 auto; padding: 32px 18px 64px; display: grid; gap: 28px; }
h1 { font-size: 30px; line-height: 1.15; margin: 0; text-wrap: balance; }
h2 { font-size: 21px; margin: 0; text-wrap: balance; }
h3 { font-size: 17px; margin: 0; }
p { margin: 0; max-width: 68ch; }
.lede { display: grid; gap: 10px; }
.lede p { color: var(--muted); }
.legend { display: flex; flex-wrap: wrap; gap: 8px 14px; font-size: 14px; color: var(--muted); align-items: center; }
.chip { display: inline-block; font-size: 12.5px; font-weight: 700; letter-spacing: .02em; padding: 1px 8px; border-radius: 4px; }
.n-flight { color: var(--flight); background: var(--flight-bg); }
.n-pwing { color: var(--pwing); background: var(--pwing-bg); }
.n-tail { color: var(--tail); background: var(--tail-bg); }
.n-star { color: var(--star); background: var(--star-bg); }
.n-impossible { color: var(--gone); background: var(--gone-bg); text-decoration: line-through; }
.key { font: 13px/1.4 "JetBrains Mono", ui-monospace, monospace; color: var(--muted); }
.block { display: grid; gap: 14px; }
.questions { display: grid; gap: 16px; }
.question { background: var(--ask-bg); border: 1px solid var(--rule); border-left: 4px solid var(--ask); border-radius: 6px; padding: 16px; display: grid; gap: 10px; }
.question h3 { color: var(--ask); }
.rules { display: grid; gap: 8px; padding: 16px; background: var(--paper); border: 1px solid var(--rule); border-radius: 6px; }
.rules li { margin: 0; }
.rules ul { margin: 0; padding-left: 20px; display: grid; gap: 6px; }
.level { display: grid; gap: 8px; padding-top: 18px; border-top: 1px solid var(--rule); }
.meta { color: var(--muted); font-size: 13.5px; }
.picks { list-style: none; margin: 0; padding: 0; display: grid; gap: 4px; }
.count { color: var(--muted); font-size: 13.5px; font-variant-numeric: tabular-nums; }
.scroll { overflow-x: auto; background: var(--paper); border: 1px solid var(--rule); border-radius: 6px; }
pre { margin: 0; padding: 10px 12px; font: 12.5px/1.35 "JetBrains Mono", ui-monospace, monospace; color: var(--ink); }
pre i { font-style: normal; color: var(--dot); }
pre b { font-weight: 700; border-radius: 2px; }
pre .row, pre .ruler { color: var(--muted); }
</style>
<div class="wrap">
  <header class="lede">
    <h1>SMB3 flight logic, for review</h1>
    <p>Your list of the SMB3 areas that need flight, a tail, the P-Wing or two Starmen, turned into exact
    locations: {{TOTAL}} of them across the areas below, with your answers to the first review applied. Each map is the level's own tile data: one character per
    16-pixel cell, rows counted from the top, the column ruler every ten cells. Highlighted cells are what the
    logic marks.</p>
    <div class="legend">
      <span class="key"># solid &nbsp; = stood on from above &nbsp; / slope &nbsp; o coin &nbsp; ? block &nbsp; · empty</span>
      <span class="chip n-flight">Flight</span><span class="chip n-tail">Tail strike</span>
      <span class="chip n-pwing">P-Wing</span><span class="chip n-impossible">Never a location</span>
    </div>
  </header>

  <section class="block">
    <h2>Your answers, applied</h2>
    <div class="rules"><ul>
      <li>1-6: all seven coin groups need flight.</li>
      <li>2-3: the far-right column's second and third blocks from the bottom are reachable, so eight blocks are
      left out, not ten.</li>
      <li>The per-world bonus rooms were already scanned, as one shared area per world. World 4's holds 4-Fortress 2's
      3x10 coins (flight); World 6's holds 6-3's Tanooki room, with its 3x10 coins above (flight), and 6-9's
      underground room, whose coin grid needs the P-Wing (a narrow room, no run-up for flight).</li>
      <li>Giant ? blocks are now checks: sixteen of them, read from the sprite lists. 6-3's Tanooki suit block takes
      the beanstalk brick's rule (a tail when enemies are shuffled); the others need nothing.</li>
      <li>5-6: nine coins need the P-Wing (row 22 has three, at columns 90-92).</li>
      <li>7-1: the enclosed coins (rows 26-32) and the top room's hidden 1-up need flight.</li>
    </ul></div>
  </section>{{QUESTIONS}}

  <section class="block">
    <h2>Whole levels and clears</h2>
    <div class="rules"><ul>
      <li><span class="chip n-flight">Flight</span> 6-5's clear (the exit pipe is high above) and World 7 Fortress 1's
      (Boom Boom's room).</li>
      <li><span class="chip n-star">Two Starmen</span> 7-7's clear and every location in 7-7: the second
      Progressive Starman gives the normal star time.</li>
      <li>The map's paths aren't modelled, so a clear's need applies to its whole map world: everything in world 6
      needs flight, and everything in world 7 flight and two Starmen. That's conservative: it never makes a seed
      unbeatable, only holds items there back.</li>
      <li>SMB1, The Lost Levels and SMB2 need no power-up anywhere, per your reading.</li>
    </ul></div>
  </section>

  <section class="block">
    <h2>Every marked area</h2>
    {{SECTIONS}}
  </section>
</div>
'''

if __name__ == "__main__":
    main()
