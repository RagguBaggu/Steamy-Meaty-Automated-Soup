"""Checks PPU::TranslatedVRAMAddress against the manual's own table.

VMAIN bits 2-3 ("full graphic") rotate the low VRAM address bits so a
linear stream of writes scatters into a bitplane layout. SNES Development
Manual Book I, Appendix A-8 (`docs/book1.pdf` p203) tabulates all three
modes as "the access at sequence position N lands at VRAM address A".

This reproduces that table from the same expressions Source/Core/PPU.cpp
uses, so a change to either can be re-checked against the primary source
without a build. Run: py -3.13 Tools/ManualIndex/vmain_remap_check.py
"""


def remap(addr, mode):
    """Mirrors PPU::TranslatedVRAMAddress()'s switch."""
    if mode == 0:
        return addr
    if mode == 1:
        return (addr & 0xFF00) | ((addr & 0x001F) << 3) | ((addr >> 5) & 7)
    if mode == 2:
        return (addr & 0xFE00) | ((addr & 0x003F) << 3) | ((addr >> 6) & 7)
    return (addr & 0xFC00) | ((addr & 0x007F) << 3) | ((addr >> 7) & 7)


# (access order, landing address) pairs read off Appendix A-8.
A8_TABLE = {
    1: [(0, 0x000), (32, 0x001), (1, 0x008), (33, 0x009),
        (2, 0x010), (34, 0x011), (31, 0x0F8), (63, 0x0F9)],
    2: [(0, 0x000), (64, 0x001), (1, 0x008), (65, 0x009),
        (2, 0x010), (66, 0x011), (63, 0x1F8), (127, 0x1F9)],
    3: [(0, 0x000), (128, 0x001), (1, 0x008), (129, 0x009),
        (2, 0x010), (130, 0x011), (127, 0x3F8), (255, 0x3F9)],
}

# Each mode's panel is named for how far it walks before wrapping.
STRIDE_RUNS = {1: 32, 2: 64, 3: 128}


def main():
    failures = 0
    for mode, rows in sorted(A8_TABLE.items()):
        for order, landing in rows:
            got = remap(order, mode)
            if got != landing:
                failures += 1
                print(f"MISMATCH mode {mode}: counter {order} -> ${got:03X}, "
                      f"manual says ${landing:03X}")
        run = STRIDE_RUNS[mode]
        seq = [remap(n, mode) for n in range(run)]
        steps = {seq[i + 1] - seq[i] for i in range(run - 1)}
        if steps != {8}:
            failures += 1
            print(f"MISMATCH mode {mode}: expected 'increment by 8, {run} times', "
                  f"got steps {sorted(steps)}")

    total = sum(len(r) for r in A8_TABLE.values()) + len(STRIDE_RUNS)
    if failures:
        print(f"\n{failures} of {total} checks FAILED")
        return 1
    print(f"all {total} checks pass -- Appendix A-8 reproduced for modes 1-3")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
