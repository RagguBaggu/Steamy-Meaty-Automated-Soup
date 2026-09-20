#!/usr/bin/env python3
"""Decode SMB1's Layer 2 background command streams straight from the ROM.

The Layer 2 chain is four links long:

    level data -> interpreter (CODE_058000) -> cell map ($7ED000)
               -> Map16 table ($7E2000) -> BG2 tilemap -> VRAM

`Smb1PlayerProbe --l2check` only verifies the *Map16 -> tilemap* link. An
interpreter that emits a wrong cell map produces a tilemap that matches it
perfectly and passes, so --l2check passing says nothing about the first two
links. This script covers the front of the chain: it decodes an area's
command stream from the cartridge and says which handler each command will
reach, which bounds how much of CODE_058000 has to be read by hand to check
a given area.

That is how the 2-2 rock-formation holes were found: area $01's stream is
almost entirely object ids $10-$20, every one of which goes to CODE_058E85
rather than the per-area handler table, so exactly one routine had to be
compared against the ROM.

Usage:
    py -3.13 l2_stream.py <rom.sfc> <area-hex>       # one area
    py -3.13 l2_stream.py <rom.sfc> all              # every area, id histogram

The area index is SMB1's $00DB. Read it out of a frame capture's
`capture.smb1ram` (NOT capture.wram -- that goes through the bus and returns
garbage for member-backed addresses).
"""

import io
import sys

# Both verified to read identically through the port's sparse ROM and
# straight out of the cartridge file, i.e. no bank-$05 shift applies here.
PTR_TABLE = 0x05AD04   # DATA_05AD04: per area, a word offset into the streams
STREAMS = 0x05B557     # DATA_05B557: the command streams themselves

# DATA_0580E1: area -> handler table. Only object ids $00-$0F use it; $10
# and up go to CODE_058E85 regardless of area.
TABLE_BY_AREA = [
    "058141", "058141", "05812B", "058149", "05812D", "058149", "058149",
    "058149", "058149", "0581DF", "058125", "0581A7", "058149", "0581A7",
    "058149", "0581C7", "058149", "058149", "0581C7", "058149", "0581A7",
    "0581A7", "0581A7", "058149", "058149", "058169", "058169", "058149",
    "05818F", "05818F", "05818F", "05818F", "05818F", "05816F",
]


def lorom(addr):
    return ((addr >> 16) & 0xFF) * 0x8000 + (addr & 0x7FFF)


def decode(rom, area, quiet=False):
    def word(off):
        return rom[off] | (rom[off + 1] << 8)

    base = lorom(PTR_TABLE)
    start = word(base + area * 2)
    if not quiet:
        table = TABLE_BY_AREA[area] if area < len(TABLE_BY_AREA) else "??"
        print("area %02X  stream +%04X  handler table DATA_%s" % (area, start, table))
    ids = {}
    off = lorom(STREAMS) + start
    for step in range(512):
        command = word(off + step * 2)
        obj = (command >> 4) & 0x3F
        param = command & 0x0F
        # CODE_05805B: ED = swap16((cmd & $E000) | ((cmd >> 1) & $0E00)).
        ed = (command & 0xE000) | ((command >> 1) & 0x0E00)
        ed = (((ed & 0xFF) << 8) | (ed >> 8)) & 0xFFFF
        if (ed & 0xF0) == 0xE0:
            if obj == 0x3F:
                if not quiet:
                    print("  %04X  END" % command)
                break
            if not quiet:
                print("  %04X  side  id=%02X param=%X" % (command, obj, param))
            continue
        where = "CODE_058E85" if obj >= 0x10 else "table[%X]" % obj
        ids[obj] = ids.get(obj, 0) + 1
        if not quiet:
            print("  %04X  obj   id=%02X param=%X  at=%04X  -> %s"
                  % (command, obj, param, ed, where))
    return ids


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    rom = io.open(sys.argv[1], "rb").read()
    if sys.argv[2] == "all":
        everything = {}
        for area in range(len(TABLE_BY_AREA)):
            ids = decode(rom, area, quiet=True)
            print("area %02X  table DATA_%s  ids %s"
                  % (area, TABLE_BY_AREA[area],
                     " ".join("%02X" % i for i in sorted(ids))))
            for i, n in ids.items():
                everything[i] = everything.get(i, 0) + n
        print("\nobject id -> times used across every area:")
        for i in sorted(everything):
            print("  %02X  %4d  %s"
                  % (i, everything[i],
                     "CODE_058E85" if i >= 0x10 else "per-area table"))
        return 0
    decode(rom, int(sys.argv[2], 16))
    return 0


if __name__ == "__main__":
    sys.exit(main())
