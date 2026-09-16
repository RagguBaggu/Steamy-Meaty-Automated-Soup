#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Soup {

class Bus;
class HDMA;

// Register-level SNES PPU reimplementation (see docs/ARCHITECTURE.md's "PPU
// strategy"): owns VRAM/CGRAM/OAM and the $2100-$213F register file, and
// renders from them the way the real chip does, instead of interpreting a
// higher-level command stream.
//
// Current scope: display control, VRAM/CGRAM/OAM ports (including the VRAM
// read-prefetch quirk and the CGRAM/OAM write-latch quirk), a BG1-4
// compositor for BG modes 0-6, Mode 7 (rotation/scaling), OBJ (sprite)
// rendering, and HDMA (per-scanline register writes, via Soup::HDMA), all
// interleaved through the hardware's per-mode BG/sprite priority ordering
// (including the Mode 1 "BG3 priority" bit and Mode 0's per-layer CGRAM
// bank offset). The exact sprite/BG interleave tables and the Mode 7
// screen-to-map transform are transcribed from general SNES hardware
// documentation rather than verified against real games yet -- treat them
// as needing a check once real ported code (SMW's overworld is this port's
// heaviest Mode 7 user) exercises them.
// Also implemented: windows (two ranges, per-layer enable/invert and
// AND/OR/XOR/XNOR combine), mosaic (per-BG block quantization), and color
// math -- but color math blends the winning main-screen pixel against the
// FIXED COLOR register ($2132) only, which is what per-scanline
// HDMA-driven gradients (this port's flagship use case) actually need.
// Real hardware blends against a genuine second "sub-screen" composite
// (CGWSEL bit 1); that full second render pass isn't implemented, so
// bit 1 = 1 is treated the same as bit 1 = 0. The "clip colors to black"
// window bits (CGWSEL bits 6-7) and direct color mode (bit 0) also aren't
// implemented, and sprite color math doesn't restrict itself to palettes
// 4-7 the way real hardware does.
// Also implemented: Mode 7 EXTBG ($2133 bit 6 -- splits Mode 7's tilemap
// byte into two single-priority layers by its top bit) and the hardware's
// 32-sprites/34-tiles-per-scanline limit (tracked per frame and exposed
// via $213E's range-over/time-over flags). EXTBG's priority slot (like the
// rest of Mode 7's tables) is a best-effort guess, not verified against
// real hardware/games.
// HDMA doesn't run during forced blank (INIDISP bit 7) -- a real chip
// keeps ticking it regardless of display output, which only matters if
// ported code depends on HDMA-driven register writes continuing while
// blanked.
class PPU {
public:
    static constexpr int kScreenWidth = 256;
    static constexpr int kScreenHeight = 224;

    PPU();

    void AttachToBus(Bus& bus);

    // Renders the current VRAM/CGRAM/register state into an RGBA8
    // framebuffer of kScreenWidth*kScreenHeight pixels, running `hdma` once
    // per scanline exactly as hardware would (see HDMA.h) so per-scanline
    // effects driven through `bus` take effect line-by-line.
    void RenderFrame(uint32_t* framebufferRGBA, Bus& bus, HDMA& hdma) const;

private:
    // --- VRAM ---
    std::array<uint8_t, 0x10000> vram_{}; // 64 KB, word-addressed by hardware
    uint8_t vmain_ = 0;
    uint16_t vramAddress_ = 0; // current word address ($2116/$2117)
    uint16_t vramPrefetch_ = 0; // latched at the last address write/increment

    uint8_t ReadVRAMPort(uint16_t offset);
    void WriteVRAMPort(uint16_t offset, uint8_t value);
    void LatchVRAMPrefetch();
    uint16_t VRAMIncrement() const;

    // --- CGRAM (palette) ---
    std::array<uint8_t, 512> cgram_{}; // 256 BGR555 colors, 2 bytes each
    uint8_t cgramAddress_ = 0;
    bool cgramWriteHigh_ = false;
    bool cgramReadHigh_ = false;

    void WriteCGRAMPort(uint8_t value);
    uint8_t ReadCGRAMPort();
    static uint32_t DecodeColor(uint16_t bgr555);

    // --- OAM (sprites) ---
    std::array<uint8_t, 544> oam_{};
    uint16_t oamAddress_ = 0; // word address, 0-271
    bool oamWriteHigh_ = false;
    bool oamReadHigh_ = false;
    uint8_t oamLatchLow_ = 0;
    uint8_t obsel_ = 0; // $2101: sprite char base + size pair

    void WriteOAMAddress(uint16_t offset, uint8_t value);
    void WriteOAMPort(uint8_t value);
    uint8_t ReadOAMPort();

    struct SpriteInfo {
        int x, y;           // top-left, screen space (x may be negative)
        int width, height;
        uint16_t charBaseWords;
        int tileNumber;     // 9-bit
        int palette;        // 0-7
        int priority;       // 0-3
        bool xflip, yflip;
    };

    SpriteInfo DecodeSprite(int index) const;
    void GetSpriteSize(bool large, int& width, int& height) const;

    struct SpritePixel {
        bool opaque;
        int priority; // 0-3
        uint32_t colorRGBA;
    };

    // Scans `activeCount` sprites (indices into `sprites`, in the order
    // BuildScanlineSprites produced -- lower OAM index wins on overlap,
    // matching hardware) and returns the winning pixel at (x, y).
    SpritePixel DecodeSpritePixel(int x, int y, const SpriteInfo* sprites,
        const int* activeIndices, int activeCount) const;

    // Applies the real hardware's per-scanline OBJ limits: at most 32
    // sprites, and at most 34 8-pixel tile-slices (a sprite contributes
    // width/8 slices per scanline it occupies, regardless of height).
    // Sprites are considered in OAM order (index 0 first); once either cap
    // is hit, later sprites simply don't appear on that scanline, same as
    // hardware. Writes accepted sprite indices into `outIndices` (must hold
    // 32) and returns how many; sets `rangeOver`/`timeOver` if either cap
    // was hit this scanline (readable back via $213E).
    int BuildScanlineSprites(const SpriteInfo* sprites, int y, int* outIndices,
        bool& rangeOver, bool& timeOver) const;

    mutable bool rangeOverFlag_ = false; // $213E bit6, latched for the whole frame
    mutable bool timeOverFlag_ = false;  // $213E bit7

    // --- Display control / backgrounds ---
    uint8_t inidisp_ = 0;
    uint8_t bgMode_ = 0;
    uint8_t bgSC_[4] = {0, 0, 0, 0};    // $2107-$210A
    uint8_t bgNBA_[2] = {0, 0};         // $210B/$210C
    uint16_t bgHOFSValue_[4] = {0, 0, 0, 0};
    uint16_t bgVOFSValue_[4] = {0, 0, 0, 0};
    uint8_t bgScrollLatch_ = 0; // shared write latch across all BGxHOFS/VOFS
    uint8_t tm_ = 0;            // main screen layer enable ($212C)
    uint8_t mosaic_ = 0;        // $2106: bits0-3 = per-BG enable, bits4-7 = block size - 1

    // bg is 0-3 for BG1-4.
    int BppForBG(int bg) const;
    uint16_t CharBaseWords(int bg) const;
    uint16_t TilemapBaseWords(int bg) const;
    void GetTilemapDims(int bg, int& tilesWide, int& tilesHigh) const;
    bool UsesLargeTiles(int bg) const;

    struct BGPixel {
        bool opaque;
        bool priority;
        uint32_t colorRGBA;
    };

    // Samples background `bg` at screen position (x, y): tilemap lookup,
    // tile decode, and CGRAM lookup (including Mode 0's per-layer palette
    // bank offset). Doesn't consult TM (main-screen enable) or blend with
    // other layers; RenderFrame's compositor does that.
    BGPixel DecodeBGPixel(int bg, int x, int y) const;

    // --- Mode 7 ---
    uint8_t m7sel_ = 0;  // $211A: screen flip + out-of-map behavior
    int16_t m7A_ = 0, m7B_ = 0, m7C_ = 0, m7D_ = 0; // $211B-$211E, 8.8 fixed point
    int16_t m7X_ = 0, m7Y_ = 0; // $211F/$2120, sign-extended 13-bit
    uint8_t m7Latch_ = 0; // shared write latch across M7A-M7D/M7X/M7Y
    uint8_t setini_ = 0;  // $2133: bit6 = EXTBG

    // Renders one Mode 7 layer through the rotation/scale matrix instead of
    // a tilemap: VRAM word n's low byte is the 128x128 map's tile number at
    // that position, and its high byte is one direct-color (8bpp) pixel of
    // character data for tile (n / 64), position (n % 64) -- Mode 7's
    // tilemap and character data share the same VRAM word range.
    // Without EXTBG ($2133 bit 6), the tilemap byte's full 8 bits are the
    // tile number and there's only one layer (isBG2 must be false). With
    // EXTBG, bit 7 of that same byte instead picks which of two layers this
    // map position belongs to (0 = BG1, 1 = BG2) and only bits 0-6 remain
    // for the tile number, halving the usable tile range to 128.
    BGPixel DecodeMode7Layer(int x, int y, bool isBG2) const;

    // --- Windows ---
    uint8_t w2123_ = 0; // $2123: BG1/BG2 per-window enable+invert
    uint8_t w2124_ = 0; // $2124: BG3/BG4
    uint8_t w2125_ = 0; // $2125: OBJ/ColorMath
    uint8_t win1Left_ = 0, win1Right_ = 0;   // $2126/$2127
    uint8_t win2Left_ = 0, win2Right_ = 0;   // $2128/$2129
    uint8_t bgWindowLogic_ = 0;        // $212A: AND/OR/XOR/XNOR per BG
    uint8_t objColorWindowLogic_ = 0;  // $212B: AND/OR/XOR/XNOR for OBJ, ColorMath

    // layer: 0-3 = BG1-4, 4 = OBJ, 5 = ColorMath. windowIndex: 0 = Window1, 1 = Window2.
    // Returns the raw 2-bit field (bit1 = enabled, bit0 = invert/"outside").
    uint8_t WindowSetting(int layer, int windowIndex) const;

    // True if `layer`'s window configuration excludes screen column x --
    // for BG/OBJ this means "hide this layer's pixel here"; for layer 5
    // (ColorMath) the same computation instead answers "is x inside the
    // color math window", which CGWSEL's prevent-color-math bits consult.
    bool WindowExcludes(int layer, int x) const;

    // --- Color math ---
    uint8_t cgwsel_ = 0;  // $2130
    uint8_t cgadsub_ = 0; // $2131: bits0-5 = per-layer enable (BG1-4, OBJ, backdrop), bit6 = half, bit7 = subtract
    uint8_t fixedColorR_ = 0, fixedColorG_ = 0, fixedColorB_ = 0; // $2132, 5-bit each

    // Blends `colorRGBA` against the fixed color per $2131's add/subtract
    // and half-color bits (see the class comment: this stands in for real
    // sub-screen color math).
    uint32_t ApplyColorMath(uint32_t colorRGBA) const;

    // Applies mosaic (block-quantizes x/y in place) if BG `bg` has it
    // enabled, before DecodeBGPixel uses them for scroll/tilemap lookup.
    void ApplyMosaic(int bg, int& x, int& y) const;
};

} // namespace Soup
