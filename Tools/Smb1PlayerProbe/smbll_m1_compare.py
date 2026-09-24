"""SMBLL M1 gate: diff smbll_m1_probe.lua's console dumps against the port.

    py -3.13 Tools/Smb1PlayerProbe/smbll_m1_compare.py <mesen log.txt> [log2.txt ...]
    py -3.13 Tools/Smb1PlayerProbe/smbll_m1_compare.py --self-test

For each screen the log holds (title, preview, level) this reruns the port
headlessly to the same trigger, dumps it with --raw-dump, and compares the
Map16 buffer, the BG1/BG2/BG3 tilemaps, CGRAM and a hash of every $400-word
VRAM block.

Trigger timing matches the Lua exactly. The Lua sees the state after a
frame runs and dumps DELAY frames later. The probe prints row i *before*
frame i runs, so the first row showing the trigger is the Lua's frame i-1,
and `--frames i + DELAY` ends on the same frame.

--self-test renders the port's own dumps into the Lua's log format and
compares them back; it proves the parser, the triggers and the hash, not
the port. Run from the repo root.
"""
import os
import subprocess
import sys
import tempfile

# SMAS_PROBE overrides the binary (the WRAM-migration gate runs one preset).
PROBE = os.path.abspath(os.environ.get("SMAS_PROBE") or os.path.join("build", "windows-debug", "Debug", "Smb1PlayerProbe.exe"))
# SMAS_SAVE points the probe at a frozen Save/ directory instead of the live one.
SAVE_ARGS = ["--save", os.environ["SMAS_SAVE"]] if os.environ.get("SMAS_SAVE") else []
DELAY = 5
TAGS = ("title", "preview", "level")
TILEMAPS = (("bg1", 0x0000), ("bg2", 0x0800), ("bg3", 0x5800))

# VRAM blocks whose content is expected to differ at this milestone, and
# why. Block n covers words n*$400..n*$400+$3FF.
EXPECTED_VRAM = {
    3: "words $0C00-$0FFF: BG2's second screen, which nothing has written yet on either side -- the "
       "console's words there are power-on/shell leftovers and the port's are 0 (every differing word "
       "is port 0000; the 256 the port does write match)",
}
# SMAS_BoxArtGFX: the shell uploads it for game select and SMBLL never
# overwrites it, while the probe's DebugLaunchSMBLL skips the shell. The
# same gap SMB1's compare settled with smb1_vram_gap_probe.lua.
for _b in (14, 15, 16, 17, 18, 19, 21):
    EXPECTED_VRAM[_b] = "the shell's box art (SMAS_BoxArtGFX), which the probe's direct launch never uploads"

# The save chunk the shell's GameMode08 copies to $7FFB00 is skipped by the
# direct launch too, and CODE_0FD051 reads the life count from +3, so seed
# it: the console run of 2026-09-23 showed "x 5" (4 lives) on the preview.
SAVE_SEED = ["--poke", "7FFB03:04@0"]

# CODE_0FED86's palette cycles: colour groups and the three steps each
# cycles through (DATA_0FECA6/BE/D6/EE, byte-checked). The counters that
# pick the step ($0E74-$0E76) advance only on frames the main loop runs
# un-faded, and the console stalls during level entry where the port does
# not, so by the preview the two sides are at different points in the
# cycle. A group differing is then only a *phase* difference if the
# console's three words are exactly one step of the table -- which proves
# the tables and the step-to-colour mapping, but not the counter phase,
# which the log does not record.
PALETTE_CYCLES = {
    "coin $13-$15": (0x13, [(0x1BDF, 0x027F, 0x0139), (0x4BFF, 0x1F5F, 0x0D9C), (0x7FFF, 0x4BFF, 0x19FF)]),
    "coin $16-$18": (0x16, [(0x1ADA, 0x0DF3, 0x050D), (0x2B5E, 0x1E77, 0x1170), (0x3BDF, 0x2EFB, 0x1DD3)]),
    "coin $05-$07": (0x05, [(0x035F, 0x0259, 0x3800), (0x03FF, 0x02BC, 0x0016), (0x7FFF, 0x47FF, 0x00DF)]),
    "?-block $19-$1B": (0x19, [(0x477F, 0x3298, 0x15B1), (0x671B, 0x4A34, 0x2D4D), (0x7E97, 0x6DB0, 0x54EA)]),
}


def cycle_phase(colors, cc, pc):
    """The differing colours that are only palette-cycle phase, and a note
    per group; an empty set if any differing colour is not explained."""
    word = lambda buf, i: buf[2 * i] | buf[2 * i + 1] << 8
    explained, notes = set(), []
    for name, (first, steps) in PALETTE_CYCLES.items():
        group = range(first, first + 3)
        if not any(i in colors for i in group):
            continue
        console = tuple(word(cc, i) for i in group)
        port = tuple(word(pc, i) for i in group)
        if console in steps and port in steps:
            explained.update(group)
            notes.append(f"{name}: console step {steps.index(console)}, port step {steps.index(port)}")
    return explained, notes


# ---------------------------------------------------------------------------
# The log
# ---------------------------------------------------------------------------

def parse_log(paths):
    """{tag: {"header": {...}, "map16": [[..]], "bg1": [[64 words]], ...}}"""
    sections = {}
    current = None
    lines = []
    for p in paths:
        with open(p, encoding="utf-8", errors="replace") as f:
            lines += f.read().splitlines()
    for raw in lines:
        line = raw.strip()
        # Mesen may prefix log lines; find our markers anywhere.
        at = line.find("== ")
        if at >= 0:
            words = line[at + 3:].split()
            if len(words) < 2 or words[0] not in TAGS:
                current = None
                continue
            tag, kind = words[0], words[1]
            sec = sections.setdefault(tag, {})
            if kind == "header":
                sec["header"] = {k: int(v, 16) for k, v in (w.split("=") for w in words[2:])}
                current = None
            elif kind == "end":
                sec["complete"] = True
                current = None
            else:
                current = (tag, kind)
                sec[kind] = []
            continue
        if current is None:
            continue
        tag, kind = current
        parts = line.split()
        if len(parts) < 2:
            continue
        body = parts[1:]
        if kind == "map16":
            sections[tag][kind].append([int(b, 16) for b in body])
        elif kind in ("bg1", "bg2", "bg3"):
            row = []
            for run in body:
                word, count = run.split("x")
                row += [int(word, 16)] * int(count)
            sections[tag][kind].append(row)
        elif kind == "cgram":
            hexs = body[0]
            sections[tag][kind] += [int(hexs[i:i + 2], 16) for i in range(0, len(hexs), 2)]
        elif kind == "vramhash":
            sections[tag][kind] += [int(h, 16) for h in body]
    return sections


# ---------------------------------------------------------------------------
# The port
# ---------------------------------------------------------------------------

def probe(args):
    out = subprocess.run([PROBE] + SAVE_ARGS + ["--smbll"] + args, capture_output=True, text=True)
    return out.stdout.splitlines()


def trace_rows(args):
    """(frame, mode, state, loader, bright) per trace row."""
    rows = []
    for line in probe(args):
        f = line.split()
        if len(f) >= 9 and f[0].isdigit():
            rows.append((int(f[0]), int(f[2]), int(f[3]), int(f[8]), int(f[7])))
    return rows


def trigger_frame(rows, tag):
    for frame, mode, state, loader, bright in rows:
        if tag == "title" and mode == 0 and state == 3:
            return frame
        if tag == "preview" and mode == 1 and state == 1 and loader == 8 and bright == 0x0F:
            return frame
        if tag == "level" and mode == 1 and state == 3:
            return frame
    return None


def level_args(header):
    if header is None:
        return []
    args = ["--world", str(header["world"] + 1), "--level", str(header["disp"] + 1)]
    if header.get("char", 0) == 1:
        args += ["--script", "60:D,64:"]  # move the menu cursor to LUIGI GAME
    return args


def port_dump(tag, header, workdir):
    base = SAVE_SEED + ([] if tag == "title" else level_args(header))
    rows = trace_rows(base + ["--frames", "900"])
    t = trigger_frame(rows, tag)
    if t is None:
        raise SystemExit(f"port never reached the {tag} trigger")
    prefix = os.path.join(workdir, tag)
    probe(base + ["--frames", str(t + DELAY), "--raw-dump", prefix])
    read = lambda ext: open(prefix + ext, "rb").read()
    return {"vram": read(".vram"), "cgram": read(".cgram"), "ram": read(".smbllram"),
            "trigger": t, "args": base}


def vram_word(vram, w):
    w &= 0x7FFF
    return vram[w * 2] | vram[w * 2 + 1] << 8


# CODE_0FF000's two animated uploads: eight frames of $600 bytes at VRAM
# $1C00 from SMBLL_UncompressedGFX_AnimatedTiles ($10C000), and eight of
# $40 bytes at $5160 from the Layer 3 tiles + $300. Which frame a dump
# shows depends on $0009, and the console's level-entry stalls leave its
# frame counter a few frames off the port's, so a differing block is
# checked by putting each frame in turn into the port's block: a match
# with the console's hash means the difference is animation phase only.
ANIMATED_UPLOADS = {
    7: (0x1C00, [0x10C000 + f * 0x800 for f in range(8)], 0x600),
    20: (0x5160, [0x0CF800 + 0x300 + (p << 3) for p in range(0, 0x40, 8)], 0x40),
}


def rom_bytes(addr, n):
    import glob
    rom = open(glob.glob("rom/*.sfc")[0], "rb").read()
    off = ((addr >> 16) & 0x7F) * 0x8000 + (addr & 0x7FFF)
    return rom[off:off + n]


def block_hash(vram, block):
    s = 0
    for w in range(block * 0x400, block * 0x400 + 0x400):
        s = (s * 31 + vram_word(vram, w)) & 0xFFFFFFFF
    return s


def animation_phase(block, console_hash, vram):
    """(console frame, port frame) if substituting a frame reproduces the
    console's hash, else None."""
    if block not in ANIMATED_UPLOADS:
        return None
    word, sources, size = ANIMATED_UPLOADS[block]
    port_frame = None
    matches = []
    for f, src in enumerate(sources):
        data = rom_bytes(src, size)
        v = bytearray(vram)
        v[word * 2:word * 2 + size] = data
        if bytes(v[word * 2:word * 2 + size]) == bytes(vram[word * 2:word * 2 + size]):
            port_frame = f
        if block_hash(v, block) == console_hash:
            matches.append(f)
    return (matches[0], port_frame) if matches else None


def port_sections(d):
    vram, ram = d["vram"], d["ram"]
    sec = {"map16": [], "cgram": list(d["cgram"]), "vramhash": [], "vram": vram}
    for row in range(13):
        sec["map16"].append([ram[0x500 + (c // 16) * 0xD0 + (c % 16) + row * 0x10] for c in range(32)])
    for name, base in TILEMAPS:
        sec[name] = [[vram_word(vram, base + (c // 32) * 0x400 + row * 32 + (c % 32)) for c in range(64)]
                     for row in range(32)]
    for block in range(32):
        s = 0
        for w in range(block * 0x400, block * 0x400 + 0x400):
            s = (s * 31 + vram_word(vram, w)) & 0xFFFFFFFF
        sec["vramhash"].append(s)
    sec["header"] = {"frame": ram[0x09], "mode": ram[0x770], "state": ram[0x772], "loader": ram[0x73C],
                     "db": ram[0xDB], "world": ram[0x75F], "level": ram[0x760], "disp": ram[0x75C],
                     "char": ram[0x753], "bright": ram[0x1201]}
    return sec


# ---------------------------------------------------------------------------
# The compare
# ---------------------------------------------------------------------------

def compare(tag, console, port):
    print(f"\n=== {tag} ===")
    ch, ph = console.get("header", {}), port["header"]
    print("  console: " + " ".join(f"{k}={v:02X}" for k, v in ch.items()))
    print("  port:    " + " ".join(f"{k}={v:02X}" for k, v in ph.items()))
    bad_sections = 0

    if "map16" in console and tag != "preview":
        diffs = [(r, c) for r in range(13) for c in range(32)
                 if console["map16"][r][c] != port["map16"][r][c]]
        print(f"  map16     {'IDENTICAL' if not diffs else f'{len(diffs)} of 416 differ'}")
        for r, c in diffs[:6]:
            print(f"    row {r} col {c}: console {console['map16'][r][c]:02X} port {port['map16'][r][c]:02X}")
        bad_sections += bool(diffs)

    clean_maps = set()
    for name, base in TILEMAPS:
        if name not in console:
            print(f"  {name}       missing from the log")
            continue
        diffs = [(r, c) for r in range(32) for c in range(64)
                 if console[name][r][c] != port[name][r][c]]
        # Off the first screen's 32x28 visible area with the port at 0:
        # a word neither side has written yet, holding power-on or shell
        # leftovers on the console (the direct launch skips the shell).
        # Counted, not failed.
        leftover = [(r, c) for r, c in diffs
                    if port[name][r][c] == 0 and (c >= 32 or r >= 28)]
        diffs = [d for d in diffs if d not in leftover]
        note = f"  (+{len(leftover)} unwritten off-screen words, port 0000)" if leftover else ""
        print(f"  {name}       {'IDENTICAL' if not diffs else f'{len(diffs)} of 2048 words differ'}{note}")
        for r, c in diffs[:6]:
            addr = base + (c // 32) * 0x400 + r * 32 + (c % 32)
            print(f"    ${addr:04X} (row {r} col {c}): console {console[name][r][c]:04X} port {port[name][r][c]:04X}")
        bad_sections += bool(diffs)
        if not diffs:
            clean_maps.add(name)

    if "cgram" in console:
        cc, pc = console["cgram"], port["cgram"]
        colors = [i for i in range(256) if cc[2 * i:2 * i + 2] != pc[2 * i:2 * i + 2]]
        print(f"  cgram     {'IDENTICAL' if not colors else f'{len(colors)} of 256 colours differ'}")
        menu = {0x66, 0x67, 0x68, 0x6D}
        phase_c = (ch.get("frame", 0) & 0x18) >> 2
        phase_p = (ph["frame"] & 0x18) >> 2
        for i in colors[:10]:
            note = ""
            if tag == "title" and i in menu and phase_c != phase_p:
                note = f"  <- menu shimmer, phase {phase_c} on the console and {phase_p} here (CODE_0FFB9A)"
            cw = cc[2 * i] | cc[2 * i + 1] << 8
            pw = pc[2 * i] | pc[2 * i + 1] << 8
            print(f"    colour ${i:02X}: console {cw:04X} port {pw:04X}{note}")
        explained, notes = cycle_phase(set(colors), cc, pc)
        for n in notes:
            print(f"    palette-cycle phase only -- {n}")
        bad_sections += any(i not in explained for i in colors)

    if "vramhash" in console:
        blocks = [b for b in range(32) if console["vramhash"][b] != port["vramhash"][b]]
        print(f"  vram      {'IDENTICAL (32 blocks)' if not blocks else f'{len(blocks)} of 32 blocks differ'}")
        # A tilemap block is explained when its tilemap compared clean
        # above apart from unwritten off-screen words.
        maps = {b for name, base in TILEMAPS if name in clean_maps
                for b in (base // 0x400, base // 0x400 + 1)}
        phased = {}
        for b in blocks:
            if "vram" in port:
                hit = animation_phase(b, console["vramhash"][b], port["vram"])
                if hit is not None:
                    phased[b] = hit
        for b in blocks:
            why = EXPECTED_VRAM.get(b) or ("a tilemap block; see its line above" if b in maps else None)
            if b in phased:
                why = (f"animation phase only -- console on frame {phased[b][0]}, port on frame "
                       f"{phased[b][1]}; with the console's frame put in, the hashes match")
            print(f"    words ${b * 0x400:04X}-${b * 0x400 + 0x3FF:04X}" +
                  (f"  (expected: {why})" if why else ""))
        bad_sections += any(b not in EXPECTED_VRAM and b not in maps and b not in phased for b in blocks)
    return bad_sections


def render_log(tag, sec):
    """The port's sections in smbll_m1_probe.lua's log format."""
    h = sec["header"]
    out = [f"== {tag} header " + " ".join(f"{k}={v:02X}" for k, v in h.items())]
    if tag != "preview":
        out.append(f"== {tag} map16")
        out += [f"m{r:02d} " + " ".join(f"{b:02X}" for b in row) for r, row in enumerate(sec["map16"])]
    for name, base in TILEMAPS:
        out.append(f"== {tag} {name} {base:04X}")
        for r, row in enumerate(sec[name]):
            runs, last, n = [], None, 0
            for w in row:
                if w == last:
                    n += 1
                else:
                    if last is not None:
                        runs.append(f"{last:04X}x{n}")
                    last, n = w, 1
            runs.append(f"{last:04X}x{n}")
            out.append(f"t{r:02d} " + " ".join(runs))
    out.append(f"== {tag} cgram")
    out += [f"c{l:02d} " + "".join(f"{b:02X}" for b in sec["cgram"][l * 32:l * 32 + 32]) for l in range(16)]
    out.append(f"== {tag} vramhash")
    out += [f"h{l} " + " ".join(f"{x:08X}" for x in sec["vramhash"][l * 8:l * 8 + 8]) for l in range(4)]
    out.append(f"== {tag} end")
    return out


def main():
    if not os.path.exists(PROBE):
        raise SystemExit(f"build the probe first: {PROBE}")
    with tempfile.TemporaryDirectory() as work:
        if sys.argv[1:] == ["--self-test"]:
            header = {"world": 0, "disp": 0, "char": 0}
            fake = []
            for tag in TAGS:
                fake += render_log(tag, port_sections(port_dump(tag, header, work)))
            path = os.path.join(work, "selftest.txt")
            open(path, "w").write("\n".join(fake) + "\nTRACE COMPLETE\n")
            logs = [path]
        else:
            logs = sys.argv[1:]
        console = parse_log(logs)
        if not console:
            raise SystemExit("no smbll_m1_probe sections in the log")
        bad = 0
        for tag in TAGS:
            if tag not in console:
                print(f"\n=== {tag} ===\n  not in the log (pane overflow? rerun with TARGETS = {{{tag} = true}})")
                continue
            if not console[tag].get("complete"):
                print(f"\n=== {tag} ===\n  truncated in the log -- rerun with TARGETS = {{{tag} = true}}")
                continue
            d = port_dump(tag, console[tag].get("header"), work)
            print(f"\n(port: --smbll {' '.join(d['args'])} --frames {d['trigger'] + DELAY})", end="")
            bad += compare(tag, console[tag], port_sections(d))
        print(f"\n{bad} section(s) differ")


if __name__ == "__main__":
    main()
