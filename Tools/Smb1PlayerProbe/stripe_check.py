"""Decode a ROM stripe image and check every tile word reached VRAM.

The stripe format (CODE_0D977C, and the same one CODE_0E8F43 and
CODE_0E8D2E copy into the $1A02 table) is a run of entries:

    addrHi, addrLo, flags|sizeHi, sizeLo, data...

with flag $80 meaning a vertical run (VRAM step 32 words) and $40 meaning
RLE (one word repeated). A first byte with bit 7 set ends the image.

This is the check for anything that builds a screen out of stripes,
because the $1A02 buffer itself is gone by the time a probe run ends --
the VBlank consumes it and resets the index -- so the only lasting
evidence is VRAM.

Usage: py -3.13 stripe_check.py <dump.vram> <addr> [<addr> ...]

Each addr is a ROM address (hex) of a stripe image. Several are decoded
as one run, which is what the copy loops do: each copy stops ON its
$FFFF terminator and the next overwrites it.
"""
import sys

ROM = open(r"D:\SMAS-PC-Port\rom\Super Mario All-Stars (USA).sfc", "rb").read()


def off(a):
    return ((a >> 16) << 15) | ((a & 0xFFFF) - 0x8000)


def body(a):
    """The image's bytes up to, but not including, its $FFFF terminator."""
    o = off(a)
    n = 0
    while not (ROM[o + n] == 0xFF and ROM[o + n + 1] == 0xFF):
        n += 2
    return ROM[o:o + n]


def check(vram, data):
    """Apply every entry into a model of VRAM, then compare.

    **Last write wins, and that matters.** Stripe images layer: the
    preview screen's sky fill covers the whole box and the image is drawn
    over it, so comparing each entry against VRAM on its own reports the
    covered words as corruption. Same trap as comparing one tileset
    against VRAM when its companion upload lands inside its range.
    """
    model = {}
    y = 0
    entries = 0
    while y < len(data):
        first = data[y]
        if first & 0x80:
            break
        addr = (first << 8) | data[y + 1]
        flags = data[y + 2]
        step = 32 if (flags & 0x80) else 1
        rle = (flags & 0x40) != 0
        count = (((flags << 8) | data[y + 3]) & 0x3FFF) + 1
        y += 4
        src = data[y:y + (2 if rle else count)]
        entries += 1
        for wi in range(count // 2):
            lo = src[0] if rle else src[2 * wi]
            hi = src[1] if rle else src[2 * wi + 1]
            model[(addr + step * wi) & 0x7FFF] = lo | hi << 8
        y += 2 if rle else count

    bad = 0
    for va, want in sorted(model.items()):
        got = vram[va * 2] | vram[va * 2 + 1] << 8
        if got != want:
            bad += 1
            if bad <= 8:
                print(f"  ${va:04X}: want {want:04X} got {got:04X}")
    return entries, len(model), bad


def main():
    vram = open(sys.argv[1], "rb").read()
    data = b""
    for arg in sys.argv[2:]:
        a = int(arg, 16)
        # The last image keeps its terminator; the earlier ones lose theirs
        # to the next copy, which is exactly what concatenating the bodies
        # reproduces.
        data += body(a)
    entries, words, bad = check(vram, data)
    print(f"{entries} stripe entries, {words} tile words, {bad} differ")


if __name__ == "__main__":
    main()
