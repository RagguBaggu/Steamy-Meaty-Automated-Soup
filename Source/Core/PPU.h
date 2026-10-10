#pragma once

#include <array>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace Soup {

class Bus;
class HDMA;
class IRQ;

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
// as needing a check once real ported code exercises them. (SMW's overworld
// is the best-known heavy Mode 7 user in this disassembly family, but SMW
// is out of scope for this port -- SMB1/SMBLL/SMB2U/SMB3/SMAS don't appear
// to lean on Mode 7 the way SMW does, so this may go unexercised for a
// while.)
// Also implemented: windows (two ranges, per-layer enable/invert and
// AND/OR/XOR/XNOR combine), mosaic (per-BG block quantization), and color
// math, including a real second operand: when CGWSEL bit 1 is set, the
// winning main-screen pixel is blended against an actual sub-screen
// composite (same per-mode BG/sprite priority stack, gated by $212D's
// layer-enable bits instead of $212C's) rather than the FIXED COLOR
// register ($2132); bit 1 = 0 still uses the fixed color, which is what
// per-scanline HDMA-driven gradients (this port's flagship use case)
// actually need. Where the sub-screen has no opaque pixel at all, the
// operand is the fixed color, not CGRAM color 0 -- hardware behavior that
// SMAS's title screen depends on for its whole sky (verified against a
// live register dump of the real ROM). Also implemented: the "clip colors to black" window bits
// (CGWSEL bits 6-7 -- zeroes the main-screen operand going into color math,
// independent of whether math itself is prevented by bits 4-5), direct
// color mode (CGWSEL bit 0, for 256-color BGs and Mode 7), and OBJ color
// math's restriction to sprite palettes 4-7 (palettes 0-3 never receive
// color math regardless of $2131's OBJ enable bit).
// Also implemented: Mode 7 EXTBG ($2133 bit 6 -- splits Mode 7's tilemap
// byte into two single-priority layers by its top bit) and the hardware's
// 32-sprites/34-tiles-per-scanline limit (tracked per frame and exposed
// via $213E's range-over/time-over flags). EXTBG's priority slot (like the
// rest of Mode 7's tables) is a best-effort guess, not verified against
// real hardware/games.
// Also implemented (2026-09-24): offset-per-tile in Modes 2, 4 and 6 --
// BG3's tilemap as a per-column scroll table for BG1/BG2 (see
// ApplyOffsetPerTile). First consumer: SMB2U's title screen. Checked by
// Tools/OffsetPerTileSmoke against the documented rules, not yet against a
// capture of a real game; Mode 6's hi-res width is still not modelled.
//
// As of 2026-09-19 the following are taken from the SNES Development
// Manual (Book I, `docs/book1.pdf`) rather than inferred, each cited at
// its implementation: VMAIN's "full graphic" VRAM address rotation
// (bits 2-3), color math's rule that the sub-screen's backdrop is never
// halved, the two per-scanline OBJ caps dropping opposite ends of the
// sprite list, OAM priority rotation ($2103 bit 7), OBJ V-position's
// 8-bit wrap, and the one-line vertical gap between BG and OBJ
// coordinates. See docs/HARDWARE_FIDELITY_PLAN.md for what is still
// deliberately missing -- chiefly offset-change mode, overscan,
// interlace/hi-res, and every register in its §H2 table.
// INIDISP's master brightness (bits 0-3) is applied as a linear scale, and
// its forced-blank bit (7) blacks the line -- both sampled per scanline, so
// an IRQ or HDMA write partway down the screen takes effect from the next
// line (SMB3's status bar blanks two lines this way). Every fade in SMAS is
// this register stepping by one per frame, so it has to be honored for
// fades to be visible at all. BGMODE, TM and TS are re-read per scanline
// too (SMB3's status bar switches BG mode mid-frame); a switch between
// Mode 7 and Modes 0-6 mid-frame is not modelled.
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
    // framebuffer of kScreenWidth*kScreenHeight pixels, running `hdma` and
    // `irq` once per scanline exactly as hardware would (see HDMA.h/IRQ.h)
    // so per-scanline effects driven through `bus` take effect line-by-line.
    void RenderFrame(uint32_t* framebufferRGBA, Bus& bus, HDMA& hdma, IRQ& irq) const;

    // Read-only views for the offline graphics compare (Tools/Smb1PlayerProbe
    // --gfx), which diffs these against the same three areas dumped from
    // Mesen. Nothing in the port reads them; they exist so a harness can
    // see what the game actually uploaded rather than inferring it from
    // the screen.
    const uint8_t* DebugVRAM() const { return vram_.data(); }    // 0x10000, byte-addressed
    // For a host, not a game: bytes written into VRAM directly, at a byte
    // address (wrapping at 64 KB), touching no port or register.
    void WriteVramBytes(uint32_t byteAddress, const uint8_t* bytes, size_t count) {
        for (size_t i = 0; i < count; ++i) vram_[(byteAddress + i) & 0xFFFF] = bytes[i];
    }
    const uint8_t* DebugCGRAM() const { return cgram_.data(); }  // 512
    const uint8_t* DebugOAM() const { return oam_.data(); }      // 544
    // The VRAM word the data port writes next (VMAIN's rotation applied).
    uint16_t DebugVramWriteAddress() const { return TranslatedVRAMAddress(); }
    // The layer and window registers, for the tools: BGMODE, BG1-4SC, TM, TS,
    // W12SEL-WOBJSEL, CGWSEL, CGADSUB, INIDISP.
    std::array<uint8_t, 14> DebugLayerRegisters() const {
        return {bgMode_, bgSC_[0], bgSC_[1], bgSC_[2], bgSC_[3], tm_, ts_, w2123_, w2124_, w2125_, cgwsel_, cgadsub_, inidisp_, bgNBA_[0]};
    }
    uint8_t DebugINIDISP() const { return inidisp_; }            // $2100 as last written

    // The live layer-enable masks. A harness can read these, mask a layer
    // out and write $212C/$212D back through the bus before RenderFrame,
    // which attributes a pixel defect to a layer (Tools/Smb1PlayerProbe
    // --hide-bg). Bit 0-3 = BG1-BG4, bit 4 = OBJ.
    uint8_t DebugMainScreen() const { return tm_; }  // $212C
    uint8_t DebugSubScreen() const { return ts_; }   // $212D

    // What the H/V counter latch ($2137, read back through $213C/$213D)
    // reports. A translated port has no beam position, so a game that uses
    // the counters -- SMB3's Podoboo takes `$213C & 7` as a random number --
    // installs a deterministic stand-in here (SMB3 derives it from its frame
    // counter, so runs stay reproducible; see docs/SMB3_PORT_PLAN.md 2.5).
    // With no source installed both counters latch as 0.
    using HVCounterSource = std::function<void(uint16_t& h, uint16_t& v)>;
    void SetHVCounterSource(HVCounterSource source);

    // --- GuGFX (Guest Graphics): sprites drawn from outside VRAM ---------
    // Not the SNES's: an enhancement a game turns on for sprites whose tiles
    // are not in VRAM (docs/RANDOMIZER_PLAN.md §8 -- an enemy from another
    // world, a guest character). A guest bank is a whole 64KB VRAM image,
    // read with the same addresses real VRAM is, plus optionally its own
    // 128 OBJ colours (CGRAM $80-$FF). Each OAM entry carries a bank number:
    // 0 is the real VRAM and CGRAM, as always; 1..kGuestBankCount picks a
    // bank for that sprite's tiles (and colours). Position, size, flipping,
    // priority, the per-line limits and colour math are the OAM entry's own,
    // so a guest sprite still walks behind a pipe. With every tag 0 -- the
    // default, and all a faithful game ever uses -- rendering is exactly as
    // before. libSoup is meant to ship on its own one day, so this knows
    // nothing about any game.
    static constexpr int kGuestBankCount = 127;
    // `vram` is 0x10000 bytes; `objColors` 256 bytes (128 BGR555 colours,
    // CGRAM $80-$FF) or nullptr to keep using CGRAM's. A bank is part of the
    // machine (a snapshot's restore puts back the bank it had) unless
    // `outsideSnapshots`: then it belongs to something that outlives the
    // machine's state, and a restore leaves it as it is.
    void SetGuestBank(int bank, const uint8_t* vram, const uint8_t* objColors, bool outsideSnapshots = false);
    void ClearGuestBank(int bank);
    // A bank's own 128 BG colours (CGRAM $00-$7F, 256 bytes), for the BG
    // words tagged with it (SetBgGuestTags); nullptr: CGRAM's. Set after
    // SetGuestBank, which clears them.
    void SetGuestBankBgColors(int bank, const uint8_t* bgColors);
    // One bank number per OAM entry (0-127), latched as a set: a game sets
    // them where it sends its OAM, so they always match the OAM on screen.
    void SetObjGuestTags(const std::array<uint8_t, 128>& tags);
    void ClearObjGuestTags();
    const std::array<uint8_t, 128>& ObjGuestTags() const { return objGuestTags_; }
    // For a harness: how many of OAM entry `index`'s pixels its guest bank
    // draws differently (another colour, or shown where VRAM's is clear or
    // the reverse) from VRAM and CGRAM. 0 for an untagged entry. Rendering
    // the frame twice cannot answer this for a game whose raster IRQ runs
    // inside RenderFrame.
    int DebugGuestPixelsDiffer(int index) const;
    // For a harness: a guest bank's VRAM (0x10000 bytes), or nullptr.
    const uint8_t* DebugGuestBankVram(int bank) const {
        return bank > 0 && bank <= kGuestBankCount && !guestBanks_[static_cast<size_t>(bank)].vram.empty()
                   ? guestBanks_[static_cast<size_t>(bank)].vram.data()
                   : nullptr;
    }
    // For a harness: a guest bank's own OBJ colours (256 bytes), or nullptr.
    const uint8_t* DebugGuestBankObjColors(int bank) const {
        return bank > 0 && bank <= kGuestBankCount && !guestBanks_[static_cast<size_t>(bank)].objColors.empty()
                   ? guestBanks_[static_cast<size_t>(bank)].objColors.data()
                   : nullptr;
    }

    // GuGFX guest sprites: sprites that are not in OAM at all -- another
    // game's enemies, drawn from that game's own graphics. Each is an OAM
    // entry's worth of fields in its own game's terms (`obsel` says how its
    // tile and size read), drawn from its guest bank. They come after the
    // 128 OAM entries in priority (behind any OAM sprite they overlap), obey
    // BG priority, windows and colour math like any sprite, and are not
    // counted against the 32-sprite and 34-slice line limits. Latched as a
    // set, like the tags. An object whose bank is not set up is not drawn.
    struct GuestObj {
        int16_t x = 0;      // screen X, -256..255
        uint8_t y = 0xF0;   // screen Y as OAM holds it (wraps at 256)
        uint16_t tile = 0;  // 9-bit: the name bit (attribute bit 0) is bit 8
        uint8_t attr = 0;   // vhoopp-- (bit 0 is ignored: see `tile`)
        bool large = false;
        uint8_t bank = 0;
        uint8_t obsel = 0;  // the guest game's $2101
        // Its place in sprite priority: in front of OAM entry `before` (and
        // so of everything that entry is in front of), behind the entries
        // ahead of it -- a guest standing in for a game's own sprite takes
        // that sprite's rank. 0xFF, the default: behind every OAM entry.
        // Either way it is outside the per-line limits.
        uint8_t before = 0xFF;
    };
    static constexpr int kMaxGuestObjs = 128;
    void SetGuestObjs(const std::vector<GuestObj>& objs);
    void ClearGuestObjs() { guestObjs_.clear(); }
    const std::vector<GuestObj>& GuestObjs() const { return guestObjs_; }
    // A second set of guest sprites, for a game's own overlay (a counted
    // item box's numbers, say) beside another owner's guest sprites: the
    // same fields, set and cleared on its own so neither wipes the other,
    // drawn in front of the set above and sharing its kMaxGuestObjs.
    void SetOverlayObjs(const std::vector<GuestObj>& objs);
    void ClearOverlayObjs() { overlayObjs_.clear(); }
    const std::vector<GuestObj>& OverlayObjs() const { return overlayObjs_; }

    // --- BG tints: tilemap entries drawn in another colour ---------------
    // Not the SNES's: an enhancement a game turns on to mark some BG tiles
    // (docs/RANDOMIZER_PLAN.md §9: an Archipelago check's item class). Any
    // tilemap word in VRAM can carry a tint (1..kBgTintCount). A BG pixel
    // drawn through a tinted word keeps its own colour's lightness and takes
    // the tint colour's hue: colours darker than the tint run toward black,
    // lighter ones toward white, so shading, outlines and palette animation
    // survive. The tint follows the word, not the tile, so the game must
    // re-tag a word when its tile changes (SetBgTints each frame). With no
    // word tinted -- the default, and all a faithful game ever uses --
    // rendering is exactly as before.
    static constexpr int kBgTintCount = 7;
    void SetBgTintColor(int tint, uint32_t rgb); // 0xRRGGBB
    uint32_t BgTintColor(int tint) const {
        return tint > 0 && tint <= kBgTintCount ? bgTintColors_[static_cast<size_t>(tint)] : 0;
    }
    struct BgTint {
        uint16_t word; // VRAM word address of a tilemap entry
        uint8_t tint;  // 1..kBgTintCount
    };
    // Replaces every tint: latched as a set.
    void SetBgTints(const std::vector<BgTint>& tints);
    void ClearBgTints();
    int BgTintedWords() const { return static_cast<int>(bgTintedWords_.size()); }
    uint8_t BgTintAt(uint16_t word) const { return bgTint_.empty() ? 0 : bgTint_[word & 0x7FFF]; }
    // The VRAM word address of `bg`'s tilemap entry at map tile (col, row)
    // under its current base and size ($2107-$210A), wrapping at the map's
    // edges.
    uint16_t BgTilemapWordAddress(int bg, int tileCol, int tileRow) const;
    // For a harness: the tint of the tilemap entry `bg` draws screen pixel
    // (x, y) from, under its scroll registers as they are now (no mosaic or
    // offset-per-tile).
    uint8_t DebugBgTintAtScreen(int bg, int x, int y) const;
    // A colour as a tint draws it: `bgr555` recoloured around `rgb`.
    static uint16_t TintColor(uint16_t bgr555, uint32_t rgb);

    // --- BG guest tags: tilemap entries drawn from a guest bank -----------
    // GuGFX for backgrounds (docs/EDITOR_PLAN.md, E9: a content pack's tiles
    // past the level's VRAM). Any tilemap word in VRAM can carry a bank
    // number (1..kGuestBankCount): the characters its tile number names are
    // read from that bank's VRAM image, at the BG's own character base, and
    // its colours from the bank's BG colours when it has them
    // (SetGuestBankBgColors). The word itself -- tile number, palette,
    // flips, priority -- is VRAM's, so two words with the same tile number
    // can draw different art. Like the tints, the tag follows the word, not
    // the tile: a game re-tags the words on screen each frame. With no word
    // tagged -- the default, and all a faithful game ever uses -- rendering
    // is exactly as before.
    struct BgGuestTag {
        uint16_t word; // VRAM word address of a tilemap entry
        uint8_t bank;  // 1..kGuestBankCount
    };
    // Replaces every tag: latched as a set.
    void SetBgGuestTags(const std::vector<BgGuestTag>& tags);
    void ClearBgGuestTags();
    int BgGuestTaggedWords() const { return static_cast<int>(bgBankedWords_.size()); }
    uint8_t BgGuestTagAt(uint16_t word) const { return bgBank_.empty() ? 0 : bgBank_[word & 0x7FFF]; }
    // For a harness: the bank of the tilemap entry `bg` draws screen pixel
    // (x, y) from (as DebugBgTintAtScreen).
    uint8_t DebugBgGuestTagAtScreen(int bg, int x, int y) const;
    // And where it reads it: the tilemap word address and the map pixel
    // (with the end-of-frame scroll, as DebugBgGuestTagAtScreen).
    struct BgPixelSource {
        uint16_t word = 0;
        int mapX = 0, mapY = 0;
    };
    BgPixelSource DebugBgPixelSourceAtScreen(int bg, int x, int y) const;

    // --- OBJ tints: OAM entries drawn in another colour ------------------
    // BG tints' counterpart for sprites (docs/AP1_PLAN.md §10.2: a check that
    // is a sprite, SMB2's subspace mushroom). Each OAM entry can carry a tint
    // (1..kBgTintCount, drawn in SetBgTintColor's colours, as TintColor does)
    // and a mask of which of its palette's 16 colours take it (bit n: colour
    // n), so a game can tint a mushroom's cap and not its face. Latched as a
    // set, like the guest tags. With every tint 0 -- the default, and all a
    // faithful game ever uses -- rendering is exactly as before.
    struct ObjTint {
        uint8_t tint = 0;         // 0: none
        uint16_t colors = 0xFFFF; // bit n: palette colour n takes the tint
    };
    void SetObjTints(const std::array<ObjTint, 128>& tints);
    void ClearObjTints();
    const std::array<ObjTint, 128>& ObjTints() const { return objTints_; }

    // The BG configuration the compositor is about to use. Paired with
    // DebugVRAM() this lets a harness decode a tilemap offline and name the
    // tile that drew a bad pixel, instead of guessing from the picture.
    struct DebugBGConfig {
        uint8_t bgMode;      // $2105
        uint8_t mainScreen;  // $212C
        uint8_t subScreen;   // $212D
        uint8_t sc[4];       // $2107-$210A: tilemap base + size
        uint8_t nba[2];      // $210B/$210C: character base, two BGs per byte
        uint16_t hofs[4];    // $210D-$2114, the low 10 bits that matter
        uint16_t vofs[4];
        uint8_t obsel;       // $2101: OBJ size pair, name base, name select
        // The colour-math and window state, for comparing against a
        // Mesen PPU-viewer reading. SMB1 levels put BG2/BG3 on the SUB
        // screen only, so the hills and clouds reach the picture through
        // colour math -- these registers decide what that does.
        uint8_t cgwsel;      // $2130: main/sub enable, clip-to-black, direct colour
        uint8_t cgadsub;     // $2131: add/sub, halve, per-layer enable
        uint8_t w2123, w2124, w2125;             // per-layer window enable/invert
        uint8_t win1Left, win1Right;             // $2126/$2127
        uint8_t win2Left, win2Right;             // $2128/$2129
        uint8_t bgWindowLogic, objColorWindowLogic; // $212A/$212B
    };
    DebugBGConfig DebugBG() const;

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

    // vramAddress_ with VMAIN bits 2-3's "full graphic" bit rotation
    // applied -- the address the data port actually reads/writes. See the
    // definition for the manual citation.
    uint16_t TranslatedVRAMAddress() const;

    // --- CGRAM (palette) ---
    std::array<uint8_t, 512> cgram_{}; // 256 BGR555 colors, 2 bytes each
    uint8_t cgramAddress_ = 0;
    bool cgramWriteHigh_ = false;
    bool cgramReadHigh_ = false;

    void WriteCGRAMPort(uint8_t value);
    uint8_t ReadCGRAMPort();
    static uint32_t DecodeColor(uint16_t bgr555);

    // CGWSEL bit 0 (direct color mode): builds a color straight from an
    // 8bpp pixel's color index and its tile's 3-bit palette-group field
    // (0 for Mode 7, which has no per-tile palette bits) instead of a
    // CGRAM lookup -- colorIndex bits 0-2/3-5/6-7 become the top 3/3/2 bits
    // of R/G/B respectively, and paletteGroup bits 0/1/2 fill in one more
    // low bit of each (the very lowest bit of each channel is always 0).
    static uint32_t DirectColor(uint8_t colorIndex, uint8_t paletteGroup);

    // --- OAM (sprites) ---
    std::array<uint8_t, 544> oam_{};
    // GuGFX (see the public half): the banks, and each OAM entry's.
    struct GuestBank {
        std::vector<uint8_t> vram;      // 0x10000 bytes, or empty: no bank
        std::vector<uint8_t> objColors; // 256 bytes, or empty: CGRAM's
        std::vector<uint8_t> bgColors;  // 256 bytes (CGRAM $00-$7F), or empty: CGRAM's
        bool outsideSnapshots = false;
    };
    std::array<GuestBank, kGuestBankCount + 1> guestBanks_{};
    std::array<uint8_t, 128> objGuestTags_{};
    std::array<ObjTint, 128> objTints_{}; // SetObjTints
    bool anyObjTint_ = false;
    std::vector<GuestObj> guestObjs_;
    std::vector<GuestObj> overlayObjs_;
    uint16_t oamAddress_ = 0; // word address, 0-271
    bool oamWriteHigh_ = false;
    bool oamReadHigh_ = false;
    uint8_t oamLatchLow_ = 0;
    bool oamPriorityRotation_ = false; // $2103 bit 7
    uint8_t obsel_ = 0; // $2101: sprite char base + size pair

    void WriteOAMAddress(uint16_t offset, uint8_t value);
    void WriteOAMPort(uint8_t value);
    uint8_t ReadOAMPort();

    struct SpriteInfo {
        int x, y;           // top-left, screen space (x may be negative)
        int width, height;
        uint16_t charBaseWords;
        int tileNumber;     // 8-bit index within the table charBaseWords picks
        int palette;        // 0-7
        int priority;       // 0-3
        bool xflip, yflip;
        uint8_t guestBank;  // GuGFX: 0 = VRAM/CGRAM, else the guest bank drawn from
        uint8_t guestBefore; // GuGFX guest objects: GuestObj::before
        uint8_t tint = 0;         // SetObjTints: 0 = none
        uint16_t tintColors = 0;  // ObjTint::colors
    };

    SpriteInfo DecodeSprite(int index) const;
    void GetSpriteSize(bool large, int& width, int& height) const;

    // Maps a priority position (0 = highest) to an OBJ number, honoring
    // $2103 bit 7's OAM priority rotation. Identity when rotation is off.
    int SpritePriorityIndex(int n) const;

    // OBJ V-position is 8-bit and wraps at 256, so this is not the same as
    // `y >= s.y && y < s.y + s.height`.
    static bool SpriteTouchesScanline(const SpriteInfo& s, int y);

    struct SpritePixel {
        bool opaque;
        int priority; // 0-3
        uint32_t colorRGBA;
        int palette; // 0-7; real hardware only lets color math see palettes 4-7
    };

    // Scans `activeCount` sprites (indices into `sprites`, in the order
    // BuildScanlineSprites produced -- lower OAM index wins on overlap,
    // matching hardware) and returns the winning pixel at (x, y).
    SpritePixel DecodeSpritePixel(int x, int y, const SpriteInfo* sprites,
        const int* activeIndices, int activeCount) const;

    // Applies the real hardware's per-scanline OBJ limits (Book I §2-20-1):
    // at most 32 sprites ("33's range over"), and at most 34 8-pixel
    // tile-slices (a sprite contributes width/8 slices per scanline it
    // occupies, regardless of height -- "35's time over").
    //
    // The two caps drop OPPOSITE ends of the list, which is why this is two
    // passes: the range cap keeps the first 32 in priority order, while the
    // tile cap is applied during hardware's reverse-order tile fetch and so
    // keeps the LAST survivors ("selected from larger OBJ number"). A
    // sprite hidden behind BG or another sprite still counts; one entirely
    // off the left edge does not.
    //
    // Writes accepted sprite indices into `outIndices` (must hold
    // 32 + kMaxGuestObjs), in priority order, and returns how many; sets
    // `rangeOver`/`timeOver` if either cap was hit this scanline (readable
    // back via $213E). The `guestCount` GuGFX guest sprites at
    // sprites[128...] follow, outside both caps.
    int BuildScanlineSprites(const SpriteInfo* sprites, int guestCount, int y, int* outIndices,
        bool& rangeOver, bool& timeOver) const;
    // Fills sprites[128...] from guestObjs_; returns how many.
    int DecodeGuestObjs(SpriteInfo* sprites) const;

    mutable bool rangeOverFlag_ = false; // $213E bit6, latched for the whole frame
    mutable bool timeOverFlag_ = false;  // $213E bit7

    // $2137/$213C/$213D/$213F: the H/V counter latch (SetHVCounterSource).
    HVCounterSource hvCounterSource_;
    uint16_t latchedH_ = 0;
    uint16_t latchedV_ = 0;
    bool ophctHigh_ = false; // next $213C read returns bit 8
    bool opvctHigh_ = false; // next $213D read returns bit 8
    bool hvLatched_ = false; // $213F bit 6

    // --- Display control / backgrounds ---
    uint8_t inidisp_ = 0;
    uint8_t bgMode_ = 0;
    uint8_t bgSC_[4] = {0, 0, 0, 0};    // $2107-$210A
    uint8_t bgNBA_[2] = {0, 0};         // $210B/$210C
    uint16_t bgHOFSValue_[4] = {0, 0, 0, 0};
    uint16_t bgVOFSValue_[4] = {0, 0, 0, 0};
    uint8_t bgScrollLatch_ = 0; // shared write latch across all BGxHOFS/VOFS
    uint8_t tm_ = 0;            // main screen layer enable ($212C)
    uint8_t ts_ = 0;            // sub-screen layer enable ($212D)
    uint8_t mosaic_ = 0;        // $2106: bits0-3 = per-BG enable, bits4-7 = block size - 1

    // bg is 0-3 for BG1-4.
    int BppForBG(int bg) const;
    uint16_t CharBaseWords(int bg) const;
    uint16_t TilemapBaseWords(int bg) const;
    void GetTilemapDims(int bg, int& tilesWide, int& tilesHigh) const;
    bool UsesLargeTiles(int bg) const;
    // The tilemap entry at map-pixel (mapX, mapY) of `bg`, wrapped to the
    // map's size -- shared by DecodeBGPixel and the offset-per-tile lookup.
    uint16_t TilemapEntryAt(int bg, int mapX, int mapY) const;
    // The VRAM word address TilemapEntryAt reads.
    uint16_t TilemapWordAddressAt(int bg, int mapX, int mapY) const;
    // BG tints (see the public half): one byte per VRAM word, allocated on
    // first use, and the words set, so a clear touches only those.
    std::vector<uint8_t> bgTint_;
    std::vector<uint16_t> bgTintedWords_;
    // BG guest tags (see the public half), kept the same way.
    std::vector<uint8_t> bgBank_;
    std::vector<uint16_t> bgBankedWords_;
    std::array<uint32_t, kBgTintCount + 1> bgTintColors_{};
    // Modes 2/4/6: replace BG1/BG2's scrolled map coordinates for this
    // pixel's column from BG3's offset table (see the definition).
    void ApplyOffsetPerTile(int bg, int x, int y, int& mapX, int& mapY) const;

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
    uint8_t m7BLastByte_ = 0; // last byte written to $211C: the multiplier's operand ($2134-$2136)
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

    // Blends `mainColorRGBA` against `subColorRGBA` per $2131's add/subtract
    // and half-color bits. The caller picks what `subColorRGBA` is -- the
    // real sub-screen composite (CGWSEL bit 1 = 1) or the fixed color
    // register (bit 1 = 0, see FixedColorRGBA). `allowHalve` must be false
    // when the caller substituted the fixed color for an empty sub-screen
    // composite: hardware never halves over the sub-screen's backdrop.
    uint32_t ApplyColorMath(uint32_t mainColorRGBA, uint32_t subColorRGBA, bool allowHalve) const;

    // $2132's R/G/B (5-bit each) expanded to an RGBA8 color, for use as
    // ApplyColorMath's second operand when CGWSEL bit 1 = 0.
    uint32_t FixedColorRGBA() const;

    // Applies mosaic (block-quantizes x/y in place) if BG `bg` has it
    // enabled, before DecodeBGPixel uses them for scroll/tilemap lookup.
    void ApplyMosaic(int bg, int& x, int& y) const;
};

} // namespace Soup
