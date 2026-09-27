#include "Platform/SyntheticPattern.h"

#include <cstdint>

#include "Core/Bus.h"
#include "UI/UIContext.h"

namespace Platform {
namespace {

void WriteVRAMWord(Soup::Bus& bus, uint16_t address, uint16_t value) {
    bus.Write8(0x2116, static_cast<uint8_t>(address & 0xFF));
    bus.Write8(0x2117, static_cast<uint8_t>(address >> 8));
    bus.Write8(0x2118, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(0x2119, static_cast<uint8_t>(value >> 8));
}

// Writes OAM sprite `index`'s 4 low-table bytes via the $2102-$2104 ports
// (word-addressed: each sprite is 2 words).
void WriteSprite(Soup::Bus& bus, int index, uint8_t x, uint8_t y, uint8_t tile, uint8_t attr) {
    uint16_t addr = static_cast<uint16_t>(index * 2);
    bus.Write8(0x2102, static_cast<uint8_t>(addr & 0xFF));
    bus.Write8(0x2103, static_cast<uint8_t>((addr >> 8) & 0x01));
    bus.Write8(0x2104, x);
    bus.Write8(0x2104, y);
    bus.Write8(0x2104, tile);
    bus.Write8(0x2104, attr);
}

} // namespace

// TEST-ONLY: SetupPPUTestPattern (and friends) assume BG1's tilemap word
// range ($0000+) starts zeroed, which is only true the very first time --
// once real SMAS graphics have been uploaded there (its character data
// also lands at word $0000), switching back to the synthetic pattern
// would otherwise show whatever was left over from that upload instead of
// a clean, deterministic pattern. Clearing all of VRAM/CGRAM (and hiding
// every real OAM sprite, since nothing else -- see oamBuffer_'s comment
// in Boot.h -- ever flushes OAM state on a mode switch either) before
// each display-mode switch keeps the three modes independent of each
// other and of switch order.
void ClearVRAMAndCGRAM(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80);
    bus.Write8(0x2116, 0x00);
    bus.Write8(0x2117, 0x00);
    for (int i = 0; i < 0x8000; ++i) { // 32768 words = full 64KB VRAM
        bus.Write8(0x2118, 0x00);
        bus.Write8(0x2119, 0x00);
    }
    bus.Write8(0x2121, 0x00);
    for (int i = 0; i < 256; ++i) {
        bus.Write8(0x2122, 0x00);
        bus.Write8(0x2122, 0x00);
    }
    for (int i = 0; i < 128; ++i) {
        WriteSprite(bus, i, 0, 0xF0, 0, 0); // Y=$F0: off the visible 224-line screen.
    }
}

namespace {

// Mode 7 matrix/center/scroll registers ($211B-$2120, and $210D/$210E for
// M7HOFS/M7VOFS) share a write latch: low byte first, then high byte.
void WriteM7Reg(Soup::Bus& bus, uint16_t reg, int16_t value) {
    bus.Write8(reg, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(reg, static_cast<uint8_t>((value >> 8) & 0xFF));
}

// Sets up a Mode 7 test independent of SetupPPUTestPattern's Mode 1 scene:
// an identity matrix (no rotation/scale) so screen (x,y) maps straight to
// map (x,y), with a single 8x8 cyan tile at the map origin -- makes the
// expected output trivial to check without doing rotation math by hand.
void SetupMode7TestPattern(Soup::Bus& bus) {
    // Mode 7's tilemap covers the ENTIRE word range $0000-$3FFF (128x128
    // map, one byte per position), which overlaps BG1-3's tilemaps/chardata
    // from SetupPPUTestPattern -- both setups run at once so the debug UI
    // can toggle between them. Word $0000 is BG1's tile(0,0), so writing
    // Mode 7's map/tile there corrupted the Mode 1 scene. $0C00-$0C7F is
    // unused by everything else, so put map position (row 24, col 0) and
    // its tile there instead; the visible tile lands at screen (0,192).
    WriteVRAMWord(bus, 0x0C00, 0x0031); // map(row24,col0) tile number = $31 (49)
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C40 + i), 0x0500); // tile 49: solid colorIndex 5
    }
    bus.Write8(0x2121, 0x05);
    bus.Write8(0x2122, 0xE0); bus.Write8(0x2122, 0x7F); // color $05: cyan ($7FE0)

    // EXTBG test tile: map(row24,col1), adjacent to the BG1 tile above, at
    // screen (8,192). Byte $B2 = bit7 set (BG2, under EXTBG) | tile $32(50).
    // Without EXTBG this byte is read as tile 178 (unwritten -> transparent);
    // with EXTBG it should show as a BG2 pixel instead.
    WriteVRAMWord(bus, 0x0C01, 0x00B2);
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C80 + i), 0x0600); // tile 50: solid colorIndex 6
    }
    bus.Write8(0x2121, 0x06);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x7C); // color $06: magenta ($7C1F)

    WriteM7Reg(bus, 0x211B, 256); // M7A = 1.0
    WriteM7Reg(bus, 0x211C, 0);   // M7B = 0
    WriteM7Reg(bus, 0x211D, 0);   // M7C = 0
    WriteM7Reg(bus, 0x211E, 256); // M7D = 1.0
    WriteM7Reg(bus, 0x211F, 0);   // M7X = 0
    WriteM7Reg(bus, 0x2120, 0);   // M7Y = 0
}

// HDMA test: channel 0 rewrites BG1HOFS every scanline so scanline Y's
// horizontal scroll = Y, shearing BG1's vertical red/blue bars into a
// diagonal -- a classic real use of HDMA (see docs/ARCHITECTURE.md's PPU
// strategy) and an easy one to check by hand: without HDMA every scanline
// samples the same column, so (0,0) and (0,5) would match; with it, scanline
// 5's shifted sample should land in BG1's transparent gap instead.
void SetupHDMATestPattern(Soup::Bus& bus) {
    constexpr uint16_t kTableAddr = 0x1000; // WRAM (mirrored at bank $00 for HDMA's source read)
    bus.Write8(kTableAddr, 0x80 | 100); // repeat flag set, 100 lines
    for (int line = 0; line < 100; ++line) {
        uint16_t addr = static_cast<uint16_t>(kTableAddr + 1 + line * 2);
        bus.Write8(addr, static_cast<uint8_t>(line));      // low byte -> becomes the scroll latch
        bus.Write8(static_cast<uint16_t>(addr + 1), 0x00); // high byte -> combined stays == line
    }
    bus.Write8(static_cast<uint16_t>(kTableAddr + 1 + 100 * 2), 0x00); // terminator

    bus.Write8(0x4300, 0x02); // channel 0: mode 2 (1 register, write twice)
    bus.Write8(0x4301, 0x0D); // destination = $210D (BG1HOFS)
    bus.Write8(0x4302, static_cast<uint8_t>(kTableAddr & 0xFF));
    bus.Write8(0x4303, static_cast<uint8_t>(kTableAddr >> 8));
    bus.Write8(0x4304, 0x00); // source bank
}

// Pokes tiles/tilemaps/palettes for BG1-3 straight through the PPU's
// hardware ports, the same way ported game code will via DMA. Exercises
// VRAM/CGRAM writes, tile/tilemap decode, and the priority compositor
// (including the Mode 1 "BG3 priority" bit) before any real game asset
// pipeline exists.
void SetupPPUTestPattern(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80); // VMAIN: +1 word, increment after high-byte write

    // BG1 (4bpp, char base $1000, tilemap $0000): left 4 columns of every
    // tile are opaque (colorIndex 1, palette 0 -> red), right 4 transparent.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1000 + row), 0x00F0); // plane0=$F0,plane1=$00
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1008 + row), 0x0000); // planes2-3 unused
    }

    // BG2 (4bpp, char base $2000, tilemap $0400): fully opaque, palette
    // group 1 (colorIndex 1 -> cgram $11 -> blue).
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2000 + row), 0x00FF);
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2008 + row), 0x0000);
    }
    WriteVRAMWord(bus, 0x0400, 0x0400); // tile 0, palette group 1, no flip/priority

    // BG3 (2bpp, char base $3000, tilemap $0800): fully opaque, palette
    // group 2 (colorIndex 1 -> cgram $09 -> yellow), tile priority bit SET
    // so toggling BGMODE's "BG3 priority" bit brings it to the very front.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x3000 + row), 0x00FF);
    }
    // Every tilemap entry needs priority=1, not just one tile, or only that
    // single 8x8 tile would draw in front when the checkbox below is set.
    for (uint16_t entry = 0; entry < 0x0400; ++entry) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0800 + entry), 0x2800); // tile 0, palette group 2, priority=1
    }

    bus.Write8(0x2121, 0x00);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x00); // color $00: black (backdrop)
    bus.Write8(0x2121, 0x01);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x00); // color $01: red   ($001F)
    bus.Write8(0x2121, 0x11);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x7C); // color $11: blue  ($7C00)
    bus.Write8(0x2121, 0x09);
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x03); // color $09: yellow($03FF)
    bus.Write8(0x2121, 0x81); // OBJ palette group 0, color 1 -> cgram $81
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x7F); // color $81: white ($7FFF)

    bus.Write8(0x210B, 0x21); // BG12NBA: BG1 char $1000, BG2 char $2000
    bus.Write8(0x210C, 0x03); // BG34NBA: BG3 char $3000
    bus.Write8(0x2107, 0x00); // BG1SC: tilemap $0000, 32x32
    bus.Write8(0x2108, 0x04); // BG2SC: tilemap $0400, 32x32
    bus.Write8(0x2109, 0x08); // BG3SC: tilemap $0800, 32x32

    // One 8x8 sprite (OAM index 0) at (100, 50), solid white, priority 3
    // (frontmost tier) -- char base $4000, distinct from every BG's.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x4000 + row), 0x00FF);
    }
    // OBSEL: OBJ char base = 2 * $2000 = $4000 (matches the corrected
    // 8K-word-per-step formula -- see PPU.cpp's DecodeSprite comment),
    // size pair 0 (8x8/16x16). $4000 happens to already hold BG3's own
    // solid-tile char data (identical bytes), so no separate sprite-only
    // region is needed here.
    bus.Write8(0x2101, 0x02);
    WriteSprite(bus, 0, 100, 50, 0, 0x30); // priority=3, palette=0, no flip

    // Scanline-limit test: 33 more 8x8 sprites (OAM 1-33), all on scanline
    // y=60-67, one more than the hardware's 32-sprites-per-scanline cap.
    // The 33rd (OAM index 33, at x=128) should be dropped -- real hardware
    // only draws the first 32 it encounters in OAM order per scanline --
    // and $213E's range-over bit should end up set for the frame.
    for (int i = 1; i <= 33; ++i) {
        WriteSprite(bus, i, static_cast<uint8_t>((i - 1) * 4), 60, 0, 0x30);
    }

    bus.Write8(0x212C, 0x17); // TM: enable BG1+BG2+BG3+OBJ on the main screen
    bus.Write8(0x2100, 0x0F); // INIDISP: full brightness, no force-blank
}

} // namespace

void SetupSyntheticPattern(Soup::Bus& bus) {
    SetupPPUTestPattern(bus);
    SetupMode7TestPattern(bus);
    SetupHDMATestPattern(bus);
}

void ApplySyntheticToggles(Soup::Bus& bus, const UI::SyntheticPatternToggles& t) {
    bus.Write8(0x2105, t.mode7 ? 0x07 : static_cast<uint8_t>(0x01 | (t.bg3PriorityOnTop ? 0x08 : 0x00)));
    bus.Write8(0x420C, t.hdma ? 0x01 : 0x00);

    // Mosaic: 8x8 blocks on BG1 collapse its 4px red/4px transparent
    // pattern to whichever color the block's left edge (a multiple of
    // 8) has -- always the opaque/red side -- so x=4 should turn red.
    bus.Write8(0x2106, t.mosaic ? 0x71 : 0x00); // size=7(->8px), BG1 enabled

    // Window: Window1 covers x=0..127, BG1 set to hide INSIDE it, so
    // the left half falls through to BG2 (blue) while the right half
    // is unaffected.
    bus.Write8(0x2126, 0x00);
    bus.Write8(0x2127, 127);
    bus.Write8(0x2123, t.window ? 0x02 : 0x00); // BG1 Window1 = "Inside"

    // Color math: add fixed color (pure blue, max intensity) into
    // whichever layer wins each pixel, when that layer's bit is set in
    // $2131. BG1's red pixels should turn magenta.
    bus.Write8(0x2132, 0x9F); // set blue channel = $1F (bit7 selects blue)
    bus.Write8(0x2131, t.colorMath ? 0x01 : 0x00); // enable color math for BG1
    bus.Write8(0x2133, t.extBG ? 0x40 : 0x00);     // SETINI: Mode 7 EXTBG
}

} // namespace Platform
