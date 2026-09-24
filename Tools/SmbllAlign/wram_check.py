"""The WRAM migration's mechanical check (docs/WRAM_MIGRATION_PLAN.md, "The gate").

Written by a different session from the converter, on purpose: it checks the
converter's output against the registry as it stood *before* the migration,
not against anything the converter produced.

    py -3.13 Tools/SmbllAlign/wram_check.py snapshot   # once, at the pre-migration commit
    py -3.13 Tools/SmbllAlign/wram_check.py check [--game SMB1|SMBLL] [-v]
    py -3.13 Tools/SmbllAlign/wram_check.py selftest   # plants mistakes in an in-memory conversion

`snapshot` reads each game's RamMap.cpp and Game.h at BASE_REV (git show, so
the working tree does not matter) and writes wram_registry.json next to this
file: every Reg/Reg16/Reg24/Reg<N> line as {member, address, size, name}, the
overlaps the old registry already had, and the label check's verdict on each
name.

`check` parses the working tree's Game.h (and RamMap.cpp) and, per game:

1. every snapshot member is either still registered at the same address and
   size (not converted yet -- reported as pending, not a failure) or is now a
   view at the same address and size;
2. a view's trailing comment names the old registry's label;
3. a view with no snapshot entry must be in EXPECTED_NEW (the members the old
   registry deliberately or accidentally left out), at the address given there;
4. no two views share a byte unless the old registry already had that
   overlap, or the pair is in ALIASES;
5. no snapshot member has silently become a plain value member (that would
   put a real RAM byte back into a second home);
6. the label check: each registry name that is a RAM-map label resolves (in
   RAM_Map_<game>.asm, then SMB1's for SMBLL, whose layout is SMB1's) to the
   registered address, and each "$xxxx" / "$xxxx-$yyyy" name matches the
   address and size. Failures that were already there at BASE_REV are
   reported as pre-existing, so they are fixed once rather than re-reported.

Exit status 1 if anything new fails.
"""

import json
import os
import re
import subprocess
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
HERE = os.path.dirname(os.path.abspath(__file__))
SNAPSHOT = os.path.join(HERE, 'wram_registry.json')
DISASM = r'D:\SMAS PC Port Project (Steamy Meaty Automated Soup)'
BASE_REV = '4b8d1f6'  # HEAD when the migration was agreed, before Phase 0
GAMES = ('SMB1', 'SMBLL')

# Views the old registry never had. Address and size, from the listing's RAM
# map or the member's own Game.h comment; each is checked like any other view.
EXPECTED_NEW = {
    'SMB1': {
        **{f'scratch0{i}_': (i, 1) for i in range(8)},
        'layer2Column00_': (0x0000, 1),
        'layer2Column01_': (0x0001, 1),
    },
    'SMBLL': {
        **{f'scratch0{i}_': (i, 1) for i in range(8)},
        'layer2Column00_': (0x0000, 1),
        'layer2Column01_': (0x0001, 1),
        # Hazard 3: real RAM the old registry missed (SMB1 registers its
        # counterparts). Addresses from Game.h's comments; confirmed at snapshot.
        'unknownRAM07C7_': (0x07C7, 1),
        'soundShadow1604_': (0x1604, 4),
        'unknownRAM1608_': (0x1608, 1),
        'unknownRAM1609_': (0x1609, 1),
        'soundRetry160A_': (0x160A, 4),
        'unknownRAM160E_': (0x160E, 1),
        'soundCh3PanToggle160F_': (0x160F, 1),
    },
}

# Pairs allowed to share bytes although the old registry had no such overlap.
ALIASES = {
    frozenset(('layer2Column00_', 'scratch00_')),
    frozenset(('layer2Column01_', 'scratch01_')),
}

# Members that are not RAM and stay plain members (the plan's "port state").
PORT_STATE = {'playerRelativeCarry_', 'startGameCarry_', 'exitToShellRequested_'}

REG_RE = re.compile(r'^\s*Reg(16|24)?\(\s*0x([0-9A-Fa-f]+)\s*,\s*(\w+)\s*,\s*"([^"]*)"\s*\)\s*;')
OLD_DECL_RE = re.compile(
    r'^\s*(?:std::array<\s*uint8_t\s*,\s*([^>]+?)\s*>|(uint8_t|uint16_t|uint32_t|bool|int\w*))\s+(\w+_)\s*(?:\{[^}]*\}|=[^;]*)?\s*;')
VIEW_RE = re.compile(
    r'^\s*(uint8_t\s*&|Le16|Le24|WramArray<\s*([^>]+?)\s*>)\s*(\w+_)\s*'
    r'(?:=\s*wram_\s*\[\s*(0x[0-9A-Fa-f]+|\d+)\s*\]|\{\s*wram_\s*\+\s*(0x[0-9A-Fa-f]+|\d+)\s*\})\s*;\s*(?://\s*(.*))?$')
CONST_RE = re.compile(r'constexpr\s+[\w:]+\s+(k\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\s*;')


def git_show(path):
    return subprocess.run(['git', 'show', f'{BASE_REV}:{path}'], cwd=REPO, capture_output=True,
                          text=True, encoding='utf-8', check=True).stdout


def read(path):
    """A working-tree file; a missing one reads as empty (Phase 5 may delete
    RamMap.cpp outright, which leaves nothing registered)."""
    full = os.path.join(REPO, path)
    if not os.path.exists(full):
        return ''
    with open(full, encoding='utf-8') as f:
        return f.read()


def constants(*texts):
    out = {}
    for t in texts:
        for name, value in CONST_RE.findall(t):
            out[name] = int(value, 0)
    return out


def eval_size(expr, consts):
    expr = expr.strip()
    if re.fullmatch(r'0x[0-9A-Fa-f]+|\d+', expr):
        return int(expr, 0)
    if expr in consts:
        return consts[expr]
    raise ValueError(f'cannot size std::array<uint8_t, {expr}>')


# --- the listing's RAM map -------------------------------------------------

def ram_map(game):
    """label (without the !RAM_<game>_ prefix) -> set of candidate addresses.

    Defines inside build conditionals appear more than once, so every value is
    a candidate. asar evaluates left to right; these only use + and -.
    """
    path = os.path.join(DISASM, game, f'RAM_Map_{game}.asm')
    raw = {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.match(r'^\s*!RAM_' + game + r'_(\w+)\s*=\s*([^;]+)', line)
            if m:
                raw.setdefault(m.group(1), []).append(m.group(2).strip())

    cache = {}

    def value(name, depth=0):
        if name in cache:
            return cache[name]
        if depth > 20 or name not in raw:
            return set()
        out = set()
        for expr in raw[name]:
            out |= evaluate(expr, depth)
        cache[name] = out
        return out

    def evaluate(expr, depth):
        tokens = re.findall(r'\$[0-9A-Fa-f]+|!RAM_' + game + r'_\w+|\d+|[+-]', expr)
        results = {0}
        op = '+'
        for tok in tokens:
            if tok in '+-':
                op = tok
                continue
            if tok.startswith('$'):
                vals = {int(tok[1:], 16)}
            elif tok.startswith('!'):
                vals = value(tok[len('!RAM_' + game + '_'):], depth + 1)
            else:
                vals = {int(tok)}
            if not vals:
                return set()
            results = {(r + v) if op == '+' else (r - v) for r in results for v in vals}
        return {r & 0xFFFF for r in results}

    return {name: value(name) for name in raw}


def label_verdict(game, name, address, size, maps):
    """(status, detail): status is ok / bad / unchecked."""
    m = re.fullmatch(r'\$([0-9A-Fa-f]{4})(?:-\$([0-9A-Fa-f]{4}))?(?:\s.*)?', name)
    if m:
        lo = int(m.group(1), 16)
        if lo != address:
            return 'bad', f'name says ${lo:04X}'
        if m.group(2):
            hi = int(m.group(2), 16)
            if hi - lo + 1 != size:
                return 'bad', f'name spans {hi - lo + 1} bytes, registered {size}'
        return 'ok', 'address in name'
    label = re.sub(r'^RAM_(SMB1|SMBLL)_', '', name.split()[0])
    # The registry names drop the map's group prefix ("FrameCounter" for
    # Global_FrameCounter) and a multi-byte value's Lo suffix, and write a
    # range as "ScratchRAME2-E3"; try those spellings, taking a suffix match
    # only when it is unique.
    stems = [label, label + 'Lo', re.sub(r'-\w+$', '', label), label.split('/')[0]]
    order = [game] + (['SMB1'] if game == 'SMBLL' else [])
    for g in order:
        for stem in stems:
            hits = [stem] if stem in maps[g] else [k for k in maps[g] if k.endswith('_' + stem)]
            if len(hits) != 1:
                continue
            cands = maps[g][hits[0]]
            if address in cands:
                return 'ok', f'{g} label' + ('' if hits[0] == label else ' (as ' + hits[0] + ')')
            return 'bad', f'{g} label {hits[0]} = ' + '/'.join(f'${c:04X}' for c in sorted(cands))
    return 'unchecked', 'not a RAM-map label'


# --- parsing ---------------------------------------------------------------

def parse_registry(ramcpp):
    regs = []
    for line in ramcpp.splitlines():
        m = REG_RE.match(line)
        if m:
            regs.append({'kind': m.group(1) or '8', 'address': int(m.group(2), 16),
                         'member': m.group(3), 'name': m.group(4)})
    return regs


def parse_old_decls(gameh, consts):
    decls = {}
    for line in gameh.splitlines():
        m = OLD_DECL_RE.match(line)
        if m:
            arr, scalar, name = m.groups()
            if arr is not None:
                decls[name] = ('array', eval_size(arr, consts))
            else:
                decls[name] = (scalar, {'uint8_t': 1, 'bool': 1, 'uint16_t': 2, 'uint32_t': 4}.get(scalar, 0))
    return decls


def parse_views(gameh, consts):
    views = {}
    for n, line in enumerate(gameh.splitlines(), 1):
        m = VIEW_RE.match(line)
        if not m:
            continue
        kind, arr, name, a1, a2, comment = m.groups()
        address = int(a1 or a2, 0)
        if kind.startswith('uint8_t'):
            size = 1
        elif kind == 'Le16':
            size = 2
        elif kind == 'Le24':
            size = 3
        else:
            size = eval_size(arr, consts)
        views[name] = {'address': address, 'size': size, 'comment': (comment or '').strip(), 'line': n}
    return views


def overlaps(entries):
    """entries: list of (member, address, size) -> set of frozenset pairs."""
    out = set()
    spans = sorted(entries, key=lambda e: e[1])
    for i, (a, aa, asz) in enumerate(spans):
        for b, ba, bsz in spans[i + 1:]:
            if ba >= aa + asz:
                break
            out.add(frozenset((a, b)))
    return out


# --- snapshot --------------------------------------------------------------

def snapshot():
    maps = {g: ram_map(g) for g in GAMES}
    data = {'base_rev': BASE_REV, 'games': {}}
    for g in GAMES:
        ramcpp = git_show(f'Source/Games/{g}/RamMap.cpp')
        gameh = git_show(f'Source/Games/{g}/Game.h')
        consts = constants(gameh, git_show(f'Source/Games/{g}/Constants.h'))
        decls = parse_old_decls(gameh, consts)
        regs = parse_registry(ramcpp)
        members = []
        for r in regs:
            if r['member'] not in decls:
                sys.exit(f'{g}: registered member {r["member"]} has no declaration Game.h parses')
            dtype, dsize = decls[r['member']]
            size = {'8': dsize, '16': 2, '24': 3}[r['kind']]
            if r['kind'] == '8' and dtype not in ('uint8_t', 'array', 'bool'):
                sys.exit(f'{g}: Reg() on {dtype} {r["member"]}')
            status, detail = label_verdict(g, r['name'], r['address'], size, maps)
            members.append({'member': r['member'], 'address': r['address'], 'size': size,
                            'name': r['name'], 'label': status, 'label_detail': detail})
        old_ov = overlaps([(m['member'], m['address'], m['size']) for m in members])
        registered = {m['member'] for m in members}
        unregistered = sorted(n for n in decls if n not in registered)
        data['games'][g] = {
            'members': members,
            'old_overlaps': sorted(sorted(p) for p in old_ov),
            'unregistered_decls': unregistered,
        }
        bad = [m for m in members if m['label'] == 'bad']
        print(f'{g}: {len(members)} registered, {len(old_ov)} pre-existing overlaps, '
              f'{len(unregistered)} unregistered declarations, label check: '
              f'{sum(m["label"] == "ok" for m in members)} ok, {len(bad)} bad, '
              f'{sum(m["label"] == "unchecked" for m in members)} unchecked')
        for m in bad:
            print(f'  PRE-EXISTING label mismatch: {m["member"]} ${m["address"]:04X} "{m["name"]}": {m["label_detail"]}')
    with open(SNAPSHOT, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(data, f, indent=1)
        f.write('\n')
    print(f'wrote {os.path.relpath(SNAPSHOT, REPO)}')


# --- check -----------------------------------------------------------------

def check_game(g, s, gameh, ramcpp, consts_text):
    """-> (problems, converted, pending, new views, expected leftovers, other leftovers)"""
    consts = constants(gameh, consts_text)
    views = parse_views(gameh, consts)
    regs = {r['member']: r for r in parse_registry(ramcpp)}
    decls = parse_old_decls(gameh, consts)
    problems = []
    converted = pending = 0

    for m in s['members']:
        name = m['member']
        if name in views:
            v = views[name]
            converted += 1
            if (v['address'], v['size']) != (m['address'], m['size']):
                problems.append(f'{name}: view ${v["address"]:04X}/{v["size"]} but registry had '
                                f'${m["address"]:04X}/{m["size"]} (Game.h:{v["line"]})')
            label = m['name'].split()[0]
            if not m['name'].startswith('$') and label not in v['comment']:
                problems.append(f'{name}: comment does not name "{label}" (Game.h:{v["line"]})')
            if name in regs:
                problems.append(f'{name}: a view but still registered in RamMap.cpp (two homes)')
        elif name in regs:
            r = regs[name]
            pending += 1
            if r['address'] != m['address']:
                problems.append(f'{name}: still registered, but at ${r["address"]:04X} (was ${m["address"]:04X})')
        elif name in decls:
            problems.append(f'{name}: a plain member again -- neither a view nor registered')
        else:
            problems.append(f'{name}: gone from Game.h and RamMap.cpp')

    known = {m['member'] for m in s['members']}
    for name, v in views.items():
        if name in known:
            continue
        exp = EXPECTED_NEW[g].get(name)
        if exp is None:
            problems.append(f'{name}: new view at ${v["address"]:04X} with no registry entry and not in EXPECTED_NEW')
        elif (v['address'], v['size']) != exp:
            problems.append(f'{name}: new view ${v["address"]:04X}/{v["size"]}, expected ${exp[0]:04X}/{exp[1]}')

    old_ov = {frozenset(p) for p in s['old_overlaps']}
    for pair in overlaps([(n, v['address'], v['size']) for n, v in views.items()]):
        if pair not in old_ov and pair not in ALIASES:
            a, b = sorted(pair)
            problems.append(f'{a} and {b} share bytes (${views[a]["address"]:04X}/{views[a]["size"]}, '
                            f'${views[b]["address"]:04X}/{views[b]["size"]})')

    for name in PORT_STATE:
        if name in views:
            problems.append(f'{name}: port state, but declared as a WRAM view')

    leftovers = sorted(n for n in decls if n not in views and n not in regs and n not in PORT_STATE
                       and n not in known)
    new_left = [n for n in leftovers if n in EXPECTED_NEW[g]]
    other = [n for n in leftovers if n not in EXPECTED_NEW[g]]
    return problems, converted, pending, len(views) - converted, new_left, other


def check(games, verbose):
    with open(SNAPSHOT, encoding='utf-8') as f:
        snap = json.load(f)
    failures = 0
    for g in games:
        problems, converted, pending, new_views, new_left, other = check_game(
            g, snap['games'][g], read(f'Source/Games/{g}/Game.h'),
            read(f'Source/Games/{g}/RamMap.cpp'), read(f'Source/Games/{g}/Constants.h'))
        failures += len(problems)
        state = 'OK' if not problems else f'{len(problems)} PROBLEM(S)'
        print(f'{g}: {converted} converted, {pending} still registered, {new_views} new views; {state}')
        for p in problems:
            print('  ' + p)
        if new_left:
            print(f'  still plain members, expected to become views: {", ".join(new_left)}')
        if verbose:
            print(f'  other plain members ({len(other)}): {", ".join(other)}')
    return 1 if failures else 0


# --- self-test -------------------------------------------------------------

def convert_in_memory(g, s, gameh):
    """A reference conversion of Game.h: every registered member and every
    EXPECTED_NEW member becomes a view in the plan's form. Test-only -- the
    real converter is the SMB1 session's."""
    targets = {m['member']: (m['address'], m['size'], m['name']) for m in s['members']}
    for name, (a, sz) in EXPECTED_NEW[g].items():
        targets.setdefault(name, (a, sz, f'${a:04X}'))
    out = []
    for line in gameh.splitlines():
        m = OLD_DECL_RE.match(line)
        if m and m.group(3) in targets:
            arr, _, name = m.groups()
            a, sz, label = targets[name]
            indent = line[:len(line) - len(line.lstrip())]
            if arr is not None:
                decl = f'WramArray<{arr.strip()}> {name}{{wram_ + 0x{a:04X}}};'
            elif sz in (2, 3):
                decl = f'Le{8 * sz} {name}{{wram_ + 0x{a:04X}}};'
            else:
                decl = f'uint8_t& {name} = wram_[0x{a:04X}];'
            line = f'{indent}{decl} // {label}'
        out.append(line)
    return '\n'.join(out)


def selftest():
    with open(SNAPSHOT, encoding='utf-8') as f:
        snap = json.load(f)
    ok = True
    for g in GAMES:
        s = snap['games'][g]
        gameh = read(f'Source/Games/{g}/Game.h')
        ramcpp = read(f'Source/Games/{g}/RamMap.cpp')
        consts = read(f'Source/Games/{g}/Constants.h')
        converted = convert_in_memory(g, s, gameh)
        no_regs = '\n'.join(l for l in ramcpp.splitlines() if not REG_RE.match(l))
        # The old registry, rebuilt from the snapshot, so the "two homes" case
        # does not depend on how far the migration has got. (The check reads
        # only the address and member name off a Reg line.)
        all_regs = '\n'.join(f'    Reg(0x{m["address"]:04X}, {m["member"]}, "{m["name"]}");'
                             for m in s['members'])
        labelled = next(m['member'] for m in s['members'] if not m['name'].startswith('$'))
        scalar = next(m['member'] for m in s['members'] if m['size'] == 1)
        array = next(m['member'] for m in s['members'] if m['size'] > 3)

        def edit(text, member, fn):
            lines = text.splitlines()
            for i, l in enumerate(lines):
                if re.search(r'\b' + member + r'\b', l) and 'wram_' in l:
                    lines[i] = fn(l)
                    return '\n'.join(lines)
            raise AssertionError(member)

        def indent(l):
            return l[:len(l) - len(l.lstrip())]

        cases = [
            ('clean conversion', converted, no_regs, True),
            ('working tree', gameh, ramcpp, True),
            ('address off by one', edit(converted, scalar, lambda l: re.sub(
                r'0x([0-9A-F]{4})', lambda m: f'0x{int(m.group(1), 16) + 1:04X}', l, count=1)), no_regs, False),
            ('comment lost its label', edit(converted, labelled, lambda l: l.split('//')[0] + '// ?'),
             no_regs, False),
            ('array shortened', edit(converted, array, lambda l: re.sub(r'WramArray<[^>]+>', 'WramArray<1>', l)),
             no_regs, False),
            ('back to a plain member', edit(converted, scalar, lambda l: f'{indent(l)}uint8_t {scalar} = 0;'),
             no_regs, False),
            ('view and still registered', converted, all_regs, False),
            ('stray new view', converted + '\n    uint8_t& bogus_ = wram_[0x1FFF]; // bogus', no_regs, False),
        ]
        for label, gh, rc, want_clean in cases:
            problems = check_game(g, s, gh, rc, consts)[0]
            passed = (not problems) == want_clean
            ok &= passed
            detail = f'  [{problems[0]}]' if problems and (want_clean or '-v' in sys.argv) else ''
            print(f'{g} {label}: {len(problems)} problem(s) -> {"pass" if passed else "FAIL"}{detail}')
    print('selftest', 'passed' if ok else 'FAILED')
    return 0 if ok else 1


def main():
    args = sys.argv[1:]
    if not args or args[0] not in ('snapshot', 'check', 'selftest'):
        sys.exit(__doc__)
    if args[0] == 'snapshot':
        snapshot()
        return 0
    if args[0] == 'selftest':
        return selftest()
    games = GAMES
    if '--game' in args:
        games = (args[args.index('--game') + 1],)
    return check(games, '-v' in args)


if __name__ == '__main__':
    sys.exit(main())
