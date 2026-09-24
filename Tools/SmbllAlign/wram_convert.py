"""The WRAM migration's converter (docs/WRAM_MIGRATION_PLAN.md).

For every Reg/Reg16/Reg24/Reg<N> line in a game's RamMap.cpp whose bytes
lie wholly inside an address range, rewrites the member's declaration in
Game.h to its view form at that line's address and deletes the Reg line:

    uint8_t x_ = 0;               + Reg(0xA, x_, "N")    ->  uint8_t& x_ = wram_[0x000A]; // N
    uint16_t x_ = 0;              + Reg16(0xA, x_, "N")  ->  Le16 x_{wram_ + 0x000A}; // N
    uint32_t x_ = 0;              + Reg24(0xA, x_, "N")  ->  Le24 x_{wram_ + 0x000A}; // N
    std::array<uint8_t, K> x_{};  + Reg(0xA, x_, "N")    ->  WramArray<K> x_{wram_ + 0x000A}; // N

The declaration's old trailing comment is kept after the label. The
declaration stays where it is in Game.h, so the class's order (and the
rule that wram_ comes first) is untouched.

    py -3.13 Tools/SmbllAlign/wram_convert.py --game SMB1 --range 0008-00FF [--dry-run]

Then run Tools/SmbllAlign/wram_check.py check (written independently of
this script) and Tools/Smb1PlayerProbe/wram_gate.py.

Refuses (and changes nothing) if a member in range is registered twice,
straddles the range's edge, has no single-line declaration it recognises,
or has a declared type that does not match its Reg form.
"""
import argparse
import os
import re
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))

REG_RE = re.compile(r'^\s*Reg(16|24)?\(\s*0x([0-9A-Fa-f]+)\s*,\s*(\w+)\s*,\s*"([^"]*)"\s*\)\s*;\s*(//.*)?$')
DECL_RE = re.compile(
    r'^(?P<indent>\s*)(?P<type>std::array<\s*uint8_t\s*,\s*(?P<n>[^>]+?)\s*>|uint8_t|uint16_t|uint32_t)'
    r'\s+(?P<name>\w+_)\s*(?:\{\s*\}|=\s*0\s*|\{\s*0\s*\})?\s*;\s*(?://\s*(?P<comment>.*))?$')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True, choices=('SMB1', 'SMBLL'))
    ap.add_argument('--range', required=True, help='FIRST-LAST, hex, inclusive (e.g. 0008-00FF)')
    ap.add_argument('--dry-run', action='store_true')
    opts = ap.parse_args()
    lo, hi = (int(x, 16) for x in opts.range.split('-'))

    game_dir = os.path.join(REPO, 'Source', 'Games', opts.game)
    ram_path = os.path.join(game_dir, 'RamMap.cpp')
    hdr_path = os.path.join(game_dir, 'Game.h')
    ram = open(ram_path, encoding='utf-8', newline='').read()
    hdr = open(hdr_path, encoding='utf-8', newline='').read()
    ram_nl = '\r\n' if '\r\n' in ram else '\n'
    hdr_nl = '\r\n' if '\r\n' in hdr else '\n'
    ram_lines = ram.split(ram_nl)
    hdr_lines = hdr.split(hdr_nl)

    regs = []  # (line index, kind, address, member, name)
    for i, line in enumerate(ram_lines):
        m = REG_RE.match(line)
        if m:
            regs.append((i, m.group(1) or '8', int(m.group(2), 16), m.group(3), m.group(4)))
    count = {}
    for r in regs:
        count[r[3]] = count.get(r[3], 0) + 1

    decls = {}
    for i, line in enumerate(hdr_lines):
        m = DECL_RE.match(line)
        if m:
            decls.setdefault(m.group('name'), []).append((i, m))

    problems, edits, drop = [], {}, set()
    for i, kind, address, member, name in regs:
        if member not in decls or len(decls[member]) != 1:
            if address >= lo and address <= hi:
                problems.append(f'{member} (${address:04X}): '
                                f'{"no" if member not in decls else "several"} recognisable declaration(s) in Game.h')
            continue
        di, m = decls[member][0]
        t = m.group('type')
        if t.startswith('std::array'):
            size_expr = m.group('n')
            try:
                size = int(size_expr, 0)
            except ValueError:
                cm = re.search(r'constexpr\s+[\w:]+\s+' + re.escape(size_expr) + r'\s*=\s*(0x[0-9A-Fa-f]+|\d+)',
                               hdr + open(os.path.join(game_dir, 'Constants.h'), encoding='utf-8').read()
                               if os.path.exists(os.path.join(game_dir, 'Constants.h')) else hdr)
                if not cm:
                    problems.append(f'{member}: cannot size std::array<uint8_t, {size_expr}>')
                    continue
                size = int(cm.group(1), 0)
        else:
            size = {'uint8_t': 1, 'uint16_t': 2, 'uint32_t': 3}[t]
        last = address + size - 1
        inside = lo <= address and last <= hi
        touches = address <= hi and last >= lo
        if not touches:
            continue
        if not inside:
            problems.append(f'{member} (${address:04X}-${last:04X}) straddles the range')
            continue
        if count[member] != 1:
            problems.append(f'{member}: registered {count[member]} times')
            continue
        want = {'8': ('uint8_t', 'array'), '16': ('uint16_t',), '24': ('uint32_t',)}[kind]
        tkind = 'array' if t.startswith('std::array') else t
        if tkind not in want:
            problems.append(f'{member}: declared {t} but registered with Reg{kind if kind != "8" else ""}')
            continue
        comment = (m.group('comment') or '').strip()
        label = name if name not in comment else ''
        tail = ' -- '.join(x for x in (label, comment) if x)
        a = f'0x{address:04X}'
        if tkind == 'uint8_t':
            decl = f'uint8_t& {member} = wram_[{a}];'
        elif tkind == 'uint16_t':
            decl = f'Le16 {member}{{wram_ + {a}}};'
        elif tkind == 'uint32_t':
            decl = f'Le24 {member}{{wram_ + {a}}};'
        else:
            decl = f'WramArray<{m.group("n")}> {member}{{wram_ + {a}}};'
        edits[di] = f'{m.group("indent")}{decl + " ":<44}// {tail}'.rstrip()
        drop.add(i)

    if problems:
        print('REFUSED, nothing changed:')
        for p in problems:
            print('  ' + p)
        return 1
    for di in sorted(edits):
        print(f'Game.h:{di + 1}: {edits[di].strip()}')
    print(f'{len(edits)} member(s) in ${lo:04X}-${hi:04X}; {len(drop)} Reg line(s) removed')
    if opts.dry_run:
        return 0
    for di, text in edits.items():
        hdr_lines[di] = text
    ram_lines = [l for i, l in enumerate(ram_lines) if i not in drop]
    open(hdr_path, 'w', encoding='utf-8', newline='').write(hdr_nl.join(hdr_lines))
    open(ram_path, 'w', encoding='utf-8', newline='').write(ram_nl.join(ram_lines))
    return 0


if __name__ == '__main__':
    sys.exit(main())
