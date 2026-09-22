"""Independent model of SMBLL's Layer 3 chain, ROM -> BG3 tilemap.

Transcribed from SMBLL/Routine_Macros_SMBLL.asm (CODE_0E9327's expansion
and CODE_0E8616's cloud columns), not from Source/Games/SMBLL, then
compared against the VRAM the port produced.

Usage: py -3.13 Tools/Smb1PlayerProbe/layer3_model.py <dump.vram>
"""
import sys

ROM = open(r"D:\SMAS-PC-Port\rom\Super Mario All-Stars (USA).sfc", "rb").read()
VRAM = open(sys.argv[1], "rb").read()

DATA_0EB4E7 = 0x0EB4E7   # tile behaviour map
DATA_0EBB6D = 0x0EBB6D   # Layer 3 cloud tilemap


def off(a):
    return ((a >> 16) << 15) | ((a & 0xFFFF) - 0x8000)


def rd8(a):
    return ROM[off(a)]


def rd16(a):
    return ROM[off(a)] | ROM[off(a) + 1] << 8


# --- CODE_0E9327: expand DATA_0EB4E7 into the $7F3000 map -------------------
cloud = bytearray(0x0B00)
base = 0
x = 0
while True:
    word = rd16(DATA_0EB4E7 + x)
    if word == 0xFFFF:
        break
    if word & 0x8000:
        base += 0x00E0
    y = word & 0x00FF
    fill_down = (word >> 14) & 1
    behaviour = (word >> 8) & 0x3F
    while True:
        cloud[base + y] = behaviour
        if not fill_down or (y & 0xF0) == 0xD0:
            break
        y = (y + 0x10) & 0xFF
    x += 2

# --- CODE_0E92D3's tail + CODE_0E8616: 19 columns from cell $0ED9 = 0 -------
# $F3/$F4 start at the Layer 3 position (0 on a fresh title screen), so
# CODE_0E8714 gives page $58 and column byte $80.
cell_ptr = 0
f3, f4 = 0x58, 0x80
expected = {}      # (vram word address) -> tile word
for _ in range(0x13):
    addr = (f3 << 8) | f4
    c = cell_ptr
    for r in range(0x0E):
        entry = DATA_0EBB6D + (cloud[c] << 3)
        expected[addr + 32 * (2 * r)] = rd16(entry + 0)
        expected[addr + 32 * (2 * r + 1)] = rd16(entry + 2)
        expected[addr + 1 + 32 * (2 * r)] = rd16(entry + 4)
        expected[addr + 1 + 32 * (2 * r + 1)] = rd16(entry + 6)
        c += 0x10
    if ((cell_ptr + 1) & 0x000F) == 0:
        cell_ptr = (cell_ptr & 0xFFF0) + 0x00E0
    else:
        cell_ptr += 1
    if cell_ptr >= 0x0A80:
        cell_ptr = 0
    f34 = ((f3 | (f4 << 8)) + 0x0200) & 0xFFFF
    f3, f4 = f34 & 0xFF, (f34 >> 8) & 0xFF
    if f4 >= 0xA0:
        f3 ^= 0x04
        f4 = 0x80

bad = 0
for addr, want in sorted(expected.items()):
    byte = (addr & 0x7FFF) * 2
    got = VRAM[byte] | VRAM[byte + 1] << 8
    if got != want:
        bad += 1
        if bad <= 10:
            print(f"  ${addr:04X}: want {want:04X} got {got:04X}")
print(f"{len(expected)} BG3 tilemap words modelled, {bad} mismatches")
