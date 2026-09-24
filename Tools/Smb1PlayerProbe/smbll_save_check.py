"""SMBLL M4 gate: check every save smbll_save_probe.lua saw the cartridge
make against a model of SMBLL_SaveGame_Main ($0090AC), transcribed from
the listing on its own (not from Pause.cpp), so a pass means the port's
rule, the model and the console all agree.

    py -3.13 smbll_save_check.py log.txt

Each save is an E line (the routine's inputs, at its entry) and an N
line (the slot and top score on the next frame).
"""
import re
import sys


def model(ram, menu, top, old, oldtop):
    world, level_display, level, lives, no_world9 = ram
    # LDA slot / BMI overwrite / CMP $075F / BCC overwrite / BNE keep /
    # LDA slot+1 / CMP $075C / BCC overwrite / keep.
    keep = False
    if old[0] & 0x80 == 0:
        if old[0] > world:
            keep = True
        elif old[0] == world:
            keep = old[1] >= level_display
    # The keep path re-reads each byte just before storing it back.
    first = old[0:3] if keep else [world, level_display, level]
    data = first + [0x04 if lives & 0x80 else lives, no_world9, menu]
    checksum = (0x10000 - (sum(data) & 0xFFFF)) & 0xFFFF
    slot = data + [checksum & 0xFF, checksum >> 8]
    # CODE_0090E7: SEC, then $07C8,x - $701FE8,x from x = 5 down to 0;
    # the final carry decides, so equal scores are stored too.
    carry = 1
    for x in range(5, -1, -1):
        carry = 1 if top[x] - oldtop[x] - (1 - carry) >= 0 else 0
    return slot, (list(top) if carry else list(oldtop)), keep


def hexes(text):
    return [int(v, 16) for v in text.split(',')]


def check(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = [line.rstrip('\r\n') for line in f]
    # Each E pairs with the N after it. Not by number: the count restarts
    # whenever the bridge script does, so one saves.txt can hold two "1"s.
    entries, results = {}, {}
    for line in lines:
        m = re.match(r'E (\d+) slot=(\w+) ram=(\S+) menu=(\w+) top=(\S+) old=(\S+) '
                     r'oldtop=(\S+) ctx=(\S+)', line)
        if m:
            entries[len(entries) + 1] = m
            continue
        m = re.match(r'N (\d+) new=(\S+) newtop=(\S+)', line)
        if m and entries:
            results[len(entries)] = (hexes(m.group(2)), hexes(m.group(3)))
    if not entries:
        sys.exit(f'{path}: no saves logged')
    bad = 0
    for n in sorted(entries):
        e = entries[n]
        ram, menu = hexes(e.group(3)), int(e.group(4), 16)
        top, old, oldtop = hexes(e.group(5)), hexes(e.group(6)), hexes(e.group(7))
        mode, pause_option, gameover_cursor = hexes(e.group(8))
        where = {1: f'pause option {pause_option}', 2: 'ending',
                 3: f'game over cursor {gameover_cursor}'}.get(mode, f'mode {mode}')
        slot, newtop, keep = model(ram, menu, top, old, oldtop)
        if n not in results:
            print(f'save {n} ({where}): no N line')
            bad += 1
            continue
        got_slot, got_top = results[n]
        ok = got_slot == slot and got_top == newtop
        bad += 0 if ok else 1
        print(f'save {n} ({where}, {"keeps the file" if keep else "moves the file"}, '
              f'world {ram[0] + 1} level {ram[1] + 1}): {"OK" if ok else "MISMATCH"}')
        if not ok:
            print(f'    slot  console {got_slot} model {slot}')
            print(f'    top   console {got_top} model {newtop}')
    print(f'{len(entries) - bad} of {len(entries)} saves match the model')
    return 0 if bad == 0 else 1


def selftest():
    # The keep path, the move path, the equal-world tie, a negative life
    # count, and the top-score chain in both directions.
    slot, top, keep = model([2, 3, 5, 1, 0], 1, [0, 0, 1, 2, 3, 4], [4, 0, 0, 2, 0, 0, 0xFA, 0xFF],
                            [0, 0, 1, 2, 3, 5])
    assert keep and slot[:3] == [4, 0, 0] and top == [0, 0, 1, 2, 3, 5]
    assert sum(slot[:6]) + slot[6] + slot[7] * 256 & 0xFFFF == 0
    slot, top, keep = model([2, 3, 5, 0xFF, 1], 0, [0, 0, 1, 2, 3, 6], [2, 2, 4, 0, 0, 0, 0, 0],
                            [0, 0, 1, 2, 3, 5])
    assert not keep and slot[:6] == [2, 3, 5, 4, 1, 0] and top == [0, 0, 1, 2, 3, 6]
    _, _, keep = model([2, 3, 5, 1, 0], 0, [0] * 6, [2, 3, 0, 0, 0, 0, 0, 0], [0] * 6)
    assert keep  # same world, saved level display >= current: kept
    _, _, keep = model([2, 3, 5, 1, 0], 0, [0] * 6, [0x82, 9, 9, 0, 0, 0, 0, 0], [0] * 6)
    assert not keep  # a negative saved world is always overwritten
    print('selftest OK')


if __name__ == '__main__':
    if len(sys.argv) == 2 and sys.argv[1] == '--selftest':
        selftest()
    elif len(sys.argv) == 2:
        sys.exit(check(sys.argv[1]))
    else:
        sys.exit(__doc__)
