#include "Games/SMBLL/Game.h"

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

// Level graphics: the tileset uploads (CODE_0FF078 + CODE_0FF200) and the
// sky-gradient HDMA. The preview screen's image, the tile-behaviour map
// and the level music follow in the next unit; the palette build, the
// screen setup and the back-area colour already live in GameModes.cpp
// where the loader's sub-states call them.
//
// Bank $0F is unshifted to $0FE475, then -$4B from $0FEADE and -$51 from
// $0FEB8C, so every label in this file's own bank sits $51 above its USA
// ROM address (AssetManifest.cpp's rule).
//
// **The gradient is not SMBLL's code.** SMBLL's Layer 2 interpreter
// reaches it with `JSL.l SMB1_InitializeGradientHDMA_Main ; Note: Call to
// SMB1 function` -- one of the eighteen cross-game calls in SMBLL's
// listing -- so this is a duplicate of SMB1's routine reading SMB1's own
// bank-$04 tables, exactly like ClearLayer3Tilemap (CODE_0480AE) and
// WriteSoundRequestsToAPU (CODE_048163) already are in Game.cpp. It was
// seeded from Source/Games/SMB1/LevelGraphics.cpp, not from the listing:
// SMB1's copy carries the window-2 fix (see the comment on the $02 arm),
// which the listing obviously does not.

namespace Games::SMBLL {

namespace {

// DATA_0FF138 / DATA_0FF16A / DATA_0FF19C / DATA_0FF1CE (USA $0FF0E7,
// $0FF119, $0FF14B, $0FF17D): the four parallel tables the tileset DMA
// indexes by tileset*2. 25 entries each, mapped as SMBLL_TilesetTables.
constexpr uint32_t kROM_TilesetBanks = 0x0FF0E7;
constexpr uint32_t kROM_TilesetPointers = 0x0FF119;
constexpr uint32_t kROM_TilesetVRAMAddresses = 0x0FF14B;
constexpr uint32_t kROM_TilesetSizes = 0x0FF17D;

// SMBLL_UncompressedGFX_AnimatedTiles ($10C000): frame 0 of the ?-block
// and coin tiles. See the note at the end of UploadTilesetGraphics.
constexpr uint32_t kROM_GFX_AnimatedTiles = 0x10C000;

// DATA_0FF076 (USA $0FF025, byte-checked against rom/: `01 18`): the
// bonus room's tileset per character. The ROM indexes it with $0753
// unmasked; $0753 is only ever 0 or 1, and the mask keeps the array read
// in bounds.
constexpr uint8_t kBonusRoomTilesetPerCharacter[2] = {0x01, 0x18};

// DATA_0FF0A2 (USA $0FF051), decoded from the ROM's own pointer words:
// the companion upload each tileset pulls in after its own.
//
// **This is a pointer table, not SMB1's Companion byte table, and its
// contents are not SMB1's either.** Index $08 is CODE_0FF0E2 where SMB1's
// equivalent has none -- the one place the two tables differ -- so
// copying SMB1's array would silently drop world 9's extra upload. Same
// shape of trap as DATA_0DA513's 55 entries against SMB1's 47.
enum class Companion : uint8_t {
    None,           // CODE_0FF0F1
    Set11,          // CODE_0FF112
    Cave,           // CODE_0FF0FD
    Sets16And12,    // CODE_0FF119
    Sets13And14,    // CODE_0FF125
    Set15,          // CODE_0FF131
    Set11IfWorld9,  // CODE_0FF0E2 -- no SMB1 counterpart
};
constexpr Companion kTilesetCompanions[32] = {
    Companion::None, Companion::Set11, Companion::Cave, Companion::Set11,
    Companion::Sets13And14, Companion::Cave, Companion::None, Companion::Sets16And12,
    Companion::Set11IfWorld9, Companion::Sets16And12, Companion::Set15, Companion::Cave,
    Companion::Cave, Companion::None, Companion::Cave, Companion::None,
    Companion::Cave, Companion::None, Companion::None, Companion::None,
    Companion::None, Companion::None, Companion::None, Companion::None,
    Companion::Set11, Companion::None, Companion::None, Companion::None,
    Companion::None, Companion::None, Companion::None, Companion::None,
};

// DATA_0EB4E7 (line 26489), unshifted: the tile-behaviour map's
// {position, behaviour|flags} words, 835 of them up to the $FFFF
// terminator, which is where DATA_0EBB6D starts.
constexpr uint32_t kROM_TileBehaviorMap = 0x0EB4E7;
// DATA_0E83D8, unshifted: 256 signed words, one sine period, ending
// exactly where CODE_0E85D8 begins.
constexpr uint32_t kROM_UnderwaterWaveTable = 0x0E83D8;

// The preview screen's tables, unshifted (SMBLL_PreviewTables and the
// two stripe-image entries in the manifest).
constexpr uint32_t kROM_PreviewImageOffsets = 0x0E8DCF;   // DATA_0E8DCF: word offset per image
constexpr uint32_t kROM_PreviewImageTilesets = 0x0E8E7F;  // DATA_0E8E7F: tileset per image
constexpr uint32_t kROM_LevelIntroFlags = 0x0E8EB3;       // DATA_0E8EB3: $0E22 per world*5+level
constexpr uint32_t kROM_LevelIntroImages = 0x0E8EF4;      // DATA_0E8EF4: $0E21 per world*5+level
constexpr uint32_t kROM_PreviewImages_FillInSky = 0x0E9C0F; // DATA_0E9C0F
constexpr uint32_t kROM_PreviewImages_Main = 0x0E9C4D;    // SMBLL_LevelPreviewStripeImages
constexpr uint32_t kROM_PreviewExtra_0EABD3 = 0x0EABD3;   // the $0E22 == $11 extra stripe
constexpr uint32_t kROM_PreviewExtra_0EABFF = 0x0EABFF;   // the $0E22 & $F0 extra stripe

// DATA_0FF85B / DATA_0FF900 (USA $0FF80A / $0FF8AF, inside
// SMBLL_StripeImages): five preview sprite IDs per image, one table for
// worlds 1-8 and one for 9 and up.
constexpr uint32_t kROM_PreviewSprites = 0x0FF80A;
constexpr uint32_t kROM_PreviewSpritesWorld9 = 0x0FF8AF;

// DATA_0DFA27 ($0DFA27, byte-checked against rom/): the three two-tile
// rows Lakitu's cloud and body are drawn from above a preview Spiny.
constexpr uint8_t kPreviewLakituTiles[6] = {0xB9, 0xB8, 0xBB, 0xBA, 0xBC, 0xBC};

// CODE_0E8F43's fixed stripe words: the preview screen's black box on BG2
// (three RLE runs) written before the image data. Identical to SMB1's.
constexpr uint16_t kPreviewBoxStripeWords[12] = {
    0xC709, 0x12C0, 0x30A2, 0xD809, 0x12C0, 0x70A2, 0xA809, 0x1E40, 0x3078, 0x080B, 0x1E40, 0xB078,
};

// DATA_0FD8F0 (USA $0FD8F0, byte-checked against rom/): music per area
// class (0-3), bonus room (4), pipe cutscene (5). The six bytes are the
// same as SMB1's DATA_05C8F5, and so are the !Define_SMBLL_LevelMusic_*
// values behind them.
constexpr uint8_t kLevelMusicPerAreaClass[6] = {0x03, 0x02, 0x06, 0x08, 0x01, 0x13};
constexpr uint8_t kLevelMusic_BonusRoom = 0x01;

// SMB1's bank-$04 gradient tables, read by the routine SMBLL calls into.
// Unshifted, and already mapped by SMB1's own manifest entries.
constexpr uint32_t kROM_GradientScanlineTables[3] = {0x0483AC, 0x04840E, 0x048470};
constexpr uint32_t kROM_GradientColorTables[3] = {0x0484D2, 0x048512, 0x048552};
constexpr uint32_t kROM_UnderwaterWindowHDMATable = 0x0483A5;
// DATA_04823E / DATA_048246 / DATA_04824E / DATA_048256.
constexpr uint16_t kGradientScanlineTableOffsets[4] = {0x0000, 0x0000, 0x0031, 0x0000};
constexpr uint16_t kGradientColorTableOffsets[4] = {0x0000, 0x0010, 0x0020, 0x0030};
constexpr uint16_t kGradientScanlineTableLengths[4] = {0x0031, 0x0031, 0x0031, 0x0031};
constexpr uint16_t kGradientColorTableLengths[4] = {0x0010, 0x0010, 0x0010, 0x0010};
// The WRAM the HDMA channels read, bus-resident in both games.
constexpr uint32_t kRAM_GradientColorData[3] = {0x001400, 0x001460, 0x0014C0};
constexpr uint32_t kRAM_GradientScanlineTables[3] = {0x001520, 0x001560, 0x0015A0};

} // namespace

// ---------------------------------------------------------------------------
// The tileset uploads: CODE_0FF078 (line 36236) and CODE_0FF200.
// ---------------------------------------------------------------------------

void Game::UploadTilesetGraphicsRt(uint8_t index) {
    // CODE_0FF200, then CODE_0FF222: one immediate DMA from the four
    // parallel tables. SMBLL's graphics-upload mirrors are $0285-$028B,
    // the same addresses SMB1 uses.
    const uint32_t x = static_cast<uint32_t>(index) * 2;
    const uint8_t bank = bus_.Read8(kROM_TilesetBanks + x);
    const uint16_t pointer = bus_.Read16(kROM_TilesetPointers + x);
    graphicsUploadPointer_ = (static_cast<uint32_t>(bank) << 16) | pointer;
    graphicsUploadVRAMAddress_ = bus_.Read16(kROM_TilesetVRAMAddresses + x);
    graphicsUploadSize_ = bus_.Read16(kROM_TilesetSizes + x);
    // CODE_0FF222
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(graphicsUploadVRAMAddress_);
    RunDMA(0, 0x01, 0x18, graphicsUploadPointer_, graphicsUploadSize_);
}

// DATA_0FF0A2 ($0FF051: bank $0F's -$51 region): the words CODE_0FF08E
// jumps through, per tileset. Only their value in $00/$01 is kept; the
// dispatch itself is kTilesetCompanions' switch.
constexpr uint16_t kTilesetCompanionAddresses[32] = {
    0xF0A0, 0xF0C1, 0xF0AC, 0xF0C1, 0xF0D4, 0xF0AC, 0xF0A0, 0xF0C8,
    0xF091, 0xF0C8, 0xF0E0, 0xF0AC, 0xF0AC, 0xF0A0, 0xF0AC, 0xF0A0,
    0xF0AC, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0,
    0xF0C1, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0, 0xF0A0,
};

void Game::UploadTilesetGraphics() {
    // CODE_0FF078: the area's background set ($99), then whatever
    // DATA_0FF0A2 adds for it.
    if (unknownRAM0099_ == 0x01) {
        unknownRAM02F8_ = 0x01;
        unknownRAM0099_ = kBonusRoomTilesetPerCharacter[currentCharacter_ & 0x01];
    }
    // CODE_0FF08E
    UploadTilesetGraphicsRt(unknownRAM0099_);
    // `LDA $99 / ASL / TAX / LDA DATA_0FF0A2,x / STA $00 ... JMP ($0000)`:
    // the companion's address is left in $00/$01.
    {
        const uint16_t target = kTilesetCompanionAddresses[unknownRAM0099_ & 0x1F];
        scratch00_ = static_cast<uint8_t>(target & 0xFF);
        scratch01_ = static_cast<uint8_t>(target >> 8);
    }
    switch (kTilesetCompanions[unknownRAM0099_ & 0x1F]) {
        case Companion::Cave: // CODE_0FF0FD
            // The three areas that take $12 instead of $17 are $13/$19/$2F,
            // **not** SMB1's $16/$14/$0D.
            if (unknownRAM00DB_ == 0x13 || unknownRAM00DB_ == 0x19 || unknownRAM00DB_ == 0x2F) {
                UploadTilesetGraphicsRt(0x12); // CODE_0FF11E
            } else {
                UploadTilesetGraphicsRt(0x17);
            }
            break;
        case Companion::Set11: // CODE_0FF112
            UploadTilesetGraphicsRt(0x11);
            break;
        case Companion::Sets16And12: // CODE_0FF119, falling into CODE_0FF11E
            UploadTilesetGraphicsRt(0x16);
            UploadTilesetGraphicsRt(0x12);
            break;
        case Companion::Sets13And14: // CODE_0FF125
            UploadTilesetGraphicsRt(0x13);
            UploadTilesetGraphicsRt(0x14);
            break;
        case Companion::Set15: // CODE_0FF131
            UploadTilesetGraphicsRt(0x15);
            break;
        case Companion::Set11IfWorld9: // CODE_0FF0E2
            // World 9 only. The store into $0099 the ROM makes here is
            // dead -- CODE_0FF0F1 zeroes it two instructions later.
            if (currentWorld_ == 0x08) {
                unknownRAM0099_ = 0x11;
                UploadTilesetGraphicsRt(0x11);
            }
            break;
        case Companion::None:
        default:
            break;
    }
    // CODE_0FF0F1
    unknownRAM0099_ = 0;
    unknownRAM028D_ = 0;
    unknownRAM028C_ = 0x01;
    // Not in the original, and carried over from SMB1's port for the same
    // reason: LevelTileAnimations (CODE_0FF000) only replaces the $1C00
    // tiles every eighth frame, so without a frame-0 upload here the
    // ?-blocks and coins are blank for up to seven frames after a load.
    // The console has them left over from the previous level; the port
    // wipes VRAM between loads.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x1C00);
    RunDMA(0, 0x01, 0x18, kROM_GFX_AnimatedTiles, 0x0600);
}

// ---------------------------------------------------------------------------
// The sky gradient: SMB1_InitializeGradientHDMA, duplicated (see the file
// comment). SMBLL keeps the window and colour-math mirrors at $1204-$120A,
// the same addresses SMB1 does, but bus-resident rather than as members.
// ---------------------------------------------------------------------------

void Game::InitializeGradientHDMA(uint8_t index) {
    // $FF = none. Otherwise copy the R/G/B scanline tables and colour
    // bytes for `index` into $1520../$1400.. and arm HDMA channels 5-7 on
    // $2132 in indirect mode; index 2 (underwater) also runs the window
    // curve on channel 4 and sets up the colour-math window.
    bus_.Write8(0x420C, 0x00);
    hdmaEnableMirror_ = 0;
    bus_.Write8(0x1207, 0x00); // MainScreenWindowMask
    bus_.Write8(0x1208, 0x00); // SubScreenWindowMask
    bus_.Write8(0x1204, 0x00); // BG1And2WindowMaskSettings
    bus_.Write8(0x1205, 0x00); // BG3And4WindowMaskSettings
    bus_.Write8(0x1206, 0x00); // ObjectAndColorWindowSettings
    bus_.Write8(0x1209, 0x00); // ColorMathInitialSettings
    bus_.Write8(0x120A, 0x20); // ColorMathSelectAndEnable
    if (index == 0xFF) {
        return;
    }
    // CODE_048280
    const uint32_t y = static_cast<uint32_t>(index & 0x03);
    uint16_t length = kGradientScanlineTableLengths[y];
    uint16_t x = kGradientScanlineTableOffsets[y];
    for (uint16_t i = 0; i < length; ++i) { // CODE_048292
        for (int c = 0; c < 3; ++c) {
            bus_.Write8(kRAM_GradientScanlineTables[c] + i,
                        bus_.Read8(kROM_GradientScanlineTables[c] + x));
        }
        ++x;
    }
    length = kGradientColorTableLengths[y];
    x = kGradientColorTableOffsets[y];
    for (uint16_t i = 0; i < length; ++i) { // CODE_0482B5
        for (int c = 0; c < 3; ++c) {
            bus_.Write8(kRAM_GradientColorData[c] + i,
                        bus_.Read8(kROM_GradientColorTables[c] + x));
        }
        ++x;
    }
    for (int c = 0; c < 3; ++c) {
        const uint32_t channel = 0x4350 + static_cast<uint32_t>(c) * 0x10;
        bus_.Write8(channel + 0, 0x40); // indirect, mode 0
        bus_.Write8(channel + 1, 0x32); // COLDATA
        bus_.Write8(channel + 2, static_cast<uint8_t>(kRAM_GradientScanlineTables[c] & 0xFF));
        bus_.Write8(channel + 3, static_cast<uint8_t>((kRAM_GradientScanlineTables[c] >> 8) & 0xFF));
        bus_.Write8(channel + 4, 0x00);
        bus_.Write8(channel + 7, 0x00);
    }
    bus_.Write8(0x0015E0, 0x01);
    if (index == 0x02) {
        bus_.Write8(0x4340, 0x41); // indirect, mode 1
        // $2128/$2129 (WH2/WH3 -- window TWO's edges), not $2126/$2127.
        // The colour window is enabled on window 2 only ($1206 = $80), so
        // animating window 1 instead leaves window 2's edges at 0/0, the
        // colour window is empty, and CGWSEL = $10 then suppresses the
        // gradient over the whole screen. That cost SMB1 a water level
        // with a flat black background; see docs/SMB1_RENDERING_PLAN.md.
        bus_.Write8(0x4341, 0x28); // WH2/WH3
        bus_.Write8(0x4342, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable & 0xFF));
        bus_.Write8(0x4343, static_cast<uint8_t>((kROM_UnderwaterWindowHDMATable >> 8) & 0xFF));
        bus_.Write8(0x4344, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable >> 16));
        bus_.Write8(0x4347, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable >> 16));
        bus_.Write8(0x1207, 0x17);
        bus_.Write8(0x1208, 0x00);
        bus_.Write8(0x1204, 0x00);
        bus_.Write8(0x1205, 0x00);
        bus_.Write8(0x1206, 0x80);
        bus_.Write8(0x1209, 0x10);
        bus_.Write8(0x120A, 0x33);
        hdmaEnableMirror_ = 0xF0;
        bus_.Write16(kPaletteMirror, 0x0000);
        ++updateEntirePaletteFlag_;
        return;
    }
    // CODE_048357
    hdmaEnableMirror_ = 0xE0;
}

// ---------------------------------------------------------------------------
// CODE_0E92D3's tail: nineteen Layer 3 cloud columns, laid down in one go
// when a level with the Layer 3 background loads.
// ---------------------------------------------------------------------------

void Game::BufferLayer3CloudRows() {
    // $F3 = the high byte of the Layer 3 position, $F4 the low byte --
    // the opposite order to ComputeLayer3Column's XBA, because this one
    // loads $0EEF into $F3 and $0EEE into $F4 directly.
    scratchF3_ = (scratchF3_ & 0xFF0000u) | layer3XPosHi_ |
                 (static_cast<uint32_t>(layer3XPosLo_) << 8);
    Layer3ColumnVRAMAddress(); // JSR CODE_0E8714
    uint8_t f5 = 0x13;
    do { // CODE_0E92EE
        BufferLayer3TilemapBody(); // JSL CODE_0E85D8
        const uint8_t f4 = static_cast<uint8_t>((scratchF3_ >> 8) & 0xFF);
        if (f4 >= 0xA0) {
            const uint8_t f3 = static_cast<uint8_t>((scratchF3_ & 0xFF) ^ 0x04);
            scratchF3_ = (scratchF3_ & 0xFF0000u) | f3 | (0x80u << 8);
        }
        --f5;
    } while (f5 != 0);
}

// ---------------------------------------------------------------------------
// The level-preview screen: CODE_0E8F43 (line 24473), its tilemap clear
// (CODE_0480EF, another of SMB1's routines SMBLL calls) and CODE_0DF999,
// which picks the image the screen shows.
// ---------------------------------------------------------------------------

uint8_t Game::InitializeLevelIntroPosition() {
    // CODE_0DF999: the intro's image and flags from the world and
    // sublevel, then park the scroll position in $9B-$9D and zero every
    // layer position (CODE_0E90CB restores it).
    const uint8_t x = static_cast<uint8_t>(currentWorld_ * 5 + currentLevel_);
    unknownRAM0E22_ = bus_.Read8(kROM_LevelIntroFlags + x);
    levelPreviewImageToUse_ = bus_.Read8(kROM_LevelIntroImages + x);
    // CODE_0DF9C0's prologue has no SMB1 counterpart: an image of $21 or
    // more (worlds 9 and A-D) is reduced by $21, and five times the result
    // goes into Y. $0E21 is put back from the stack, but Y is returned:
    // CODE_0DF883 goes straight into CODE_0DF920's `TYX` with it, which
    // indexes DATA_0FF900's 20 rows for worlds 9-D. (Until 2026-09-24 this
    // was taken for dead code and the caller used the unreduced image,
    // reading past the table for every world 9-D preview.)
    uint8_t reduced = levelPreviewImageToUse_;
    if (reduced >= 0x21) {
        reduced = static_cast<uint8_t>(reduced - 0x21);
        levelPreviewImageToUse_ = reduced; // STA $0E21
    }
    const uint8_t y = static_cast<uint8_t>((reduced << 2) + reduced); // ASL / ASL / ADC $0E21
    levelPreviewImageToUse_ = bus_.Read8(kROM_LevelIntroImages + x); // PLA / STA $0E21
    unknownRAM009C_ = unknownRAM071C_;
    unknownRAM009D_ = layer1XPosHi_;
    ++unknownRAM009B_;
    layer1XPosHi_ = 0;
    layer1XPosLo_ = 0;
    layer2XPosLo_ = 0;
    layer2XPosHi_ = 0;
    layer3XPosLo_ = 0;
    layer3XPosHi_ = 0;
    for (uint16_t reg : {0x210D, 0x210D, 0x210F, 0x210F, 0x2111, 0x2111}) {
        bus_.Write8(reg, 0x00);
    }
    return y; // nothing after the PLA touches Y
}

void Game::ClearTilemapsForPreview() {
    // CODE_0480EF, duplicated from SMB1's bank $04 -- SMBLL reaches it
    // with `JSL.l CODE_0480EF ; Note: Call to SMB1 function`. Including
    // its two quirks: the first pass fills only BG1's first page's LOW
    // bytes with $27 (the high-byte pass is `STY.b $420B` with the direct
    // page at $4300 -- open bus, so it never runs), and the DMA
    // destination it left at $2119 means the BG2 "low byte" pass really
    // writes $24 into one word's high byte without advancing, before the
    // real high-byte clear zeroes it.
    bus_.Write8(0x000000, 0x27);
    bus_.Write8(0x2115, 0x00);
    SetVRAMAddress(0x0000);
    RunDMA(0, 0x08, 0x18, 0x000000, 0x0400);
    SetVRAMAddress(0x0000);
    bus_.Write8(0x000000, 0x0C);
    bus_.Write8(0x2115, 0x80);
    // (dest := $2119; STY.b $420B -> open bus, no transfer.)
    bus_.Write8(0x000000, 0x24);
    bus_.Write8(0x2115, 0x00);
    SetVRAMAddress(0x0800);
    RunDMA(0, 0x08, 0x19, 0x000000, 0x0400);
    SetVRAMAddress(0x0800);
    bus_.Write8(0x000000, 0x00);
    bus_.Write8(0x2115, 0x80);
    RunDMA(0, 0x08, 0x19, 0x000000, 0x0400);
}

void Game::LoadLevelPreviewGraphics() {
    // CODE_0E8F43: upload the image's tileset, clear the tilemaps, build
    // the preview screen's stripes into the $1A02 table (black box, sky
    // fill, the image, extras), build the palette, and set the layer
    // mirrors for the preview.
    if (unknownRAM0E1A_ != 0) {
        unknownRAM0E1A_ = 0;
    }
    // CODE_0E8F50. SMB1 has nothing here: SMBLL re-picks the area's
    // Layer 2 variant before the preview's own tileset is chosen.
    SetAreaLayer2Variant(); // JSL CODE_0E8F35
    musicCh1_ = kLevelMusic_MusicFade;
    // Y = $0E21 - 1, 8-bit, so image 0 would wrap to $FF -- the ROM's own
    // `LDY $0E21 / DEY`. **SMBLL keeps no $0E23**: SMB1 stashes the
    // table byte's top three bits there, SMBLL only masks off the low
    // five and drops the rest.
    const uint8_t imageIndex = static_cast<uint8_t>(levelPreviewImageToUse_ - 1);
    unknownRAM0099_ = static_cast<uint8_t>(bus_.Read8(kROM_PreviewImageTilesets + imageIndex) & 0x1F);
    unknownRAM0774_ = 0x01;
    unknownRAM0ED6_ = 0x01;
    UploadTilesetGraphics(); // JSL CODE_0FF078
    unknownRAM0EF0_ = 0;
    unknownRAM0ECA_ = 0;
    unknownRAM130F_[0] = 0;
    unknownRAM0EDF_ = 0;
    unknownRAM0ED1_ = 0;
    unknownRAM0EC9_ = 0;
    unknownRAM0EDB_ = 0; // SMB1 has no $0EDB here, and INCs $0ECE where SMBLL does not
    unknownRAM0B9A_ = 0;
    unknownRAM1680_ = 0; // ...and no $1681 either
    enableLayer3BGFlag_ = 0;
    ClearTilemapsForPreview(); // JSL CODE_0480EF
    // **SMBLL draws no score or world stripe here.** SMB1's CODE_0492E7
    // sets $0EC3 from the character, calls its score-stripe builder and,
    // in a two-player game, the WORLD stripe; SMBLL goes straight to the
    // box words below.
    unknownRAM0ECB_ = 0;
    unknownRAM130F_[1] = 0; // STZ.w $1310 (16-bit)
    unknownRAM130F_[2] = 0;
    unknownRAM130F_[3] = 0; // STZ.w $1312
    unknownRAM130F_[4] = 0;
    uint16_t y = bus_.Read16(kLevelColumnStripeBuffer);
    for (uint32_t i = 0; i < 12; ++i) {
        bus_.Write16(kLevelColumnStripeBuffer + 2 + y + i * 2, kPreviewBoxStripeWords[i]);
    }
    y = static_cast<uint16_t>(y + 0x18);
    // Each copy runs through its $FFFF terminator (INC/BNE on the word),
    // and the next one overwrites that terminator.
    auto copyStripeWords = [&](uint32_t source) {
        for (;;) {
            const uint16_t word = bus_.Read16(source);
            bus_.Write16(kLevelColumnStripeBuffer + 2 + y, word);
            source += 2;
            y = static_cast<uint16_t>(y + 2);
            if (word == 0xFFFF) {
                break;
            }
        }
    };
    copyStripeWords(kROM_PreviewImages_FillInSky); // CODE_0E8FF1
    y = static_cast<uint16_t>(y - 2);
    const uint16_t imageOffset =
        bus_.Read16(kROM_PreviewImageOffsets + static_cast<uint32_t>(imageIndex) * 2);
    copyStripeWords(kROM_PreviewImages_Main + imageOffset); // CODE_0E900D
    if (unknownRAM0E22_ == 0x11) {
        y = static_cast<uint16_t>(y - 2);
        copyStripeWords(kROM_PreviewExtra_0EABD3); // CODE_0E902A
    }
    // CODE_0E9037
    if ((unknownRAM0E22_ & 0xF0) != 0 && unknownRAM0E22_ != 0x16) {
        y = static_cast<uint16_t>(y - 2);
        copyStripeWords(kROM_PreviewExtra_0EABFF); // CODE_0E904F
    }
    // CODE_0E905C
    bus_.Write16(kLevelColumnStripeBuffer, y);
    BuildLevelPalette();  // JSR CODE_0E91C1
    --unknownRAM073C_;    // undoes CODE_0E91C1's INC: the caller advances the sub-state
    updateEntirePaletteFlag_ = 0x01;
    bus_.Write16(kPaletteMirror, 0x0000);
    const uint8_t savedPowerUp = playerCurrentPowerUp_; // -> $EB
    playerCurrentPowerUp_ = 0x01;
    unknownRAM0744_ = (unknownRAM0E22_ & 0xF0) ? 0x04 : 0x00;
    if (unknownRAM0E22_ == 0x02) { // CODE_0E9085
        unknownRAM0744_ = 0x03;
    }
    // CODE_0E9094, with no SMB1 counterpart: area $08 gets back-area
    // colour 1 whatever the flags said.
    if (unknownRAM00DB_ == 0x08) {
        unknownRAM0744_ = 0x01;
    }
    SetLevelPalette(); // JSL CODE_0E98C3
    --updateEntirePaletteFlag_;
    playerCurrentPowerUp_ = savedPowerUp;
    unknownRAM0E22_ = 0;
    mainScreenLayersMirror_ = 0x17;
    stripeImageToUpload_ = 0x06;
    irqEnableFlag_ = 0; // SMB1 also zeroes $0E20 here; SMBLL does not
    layer2YPosLo_ = 0;
    layer2YPosHi_ = 0;
    bus_.Write8(0x2110, 0x00);
    bus_.Write8(0x2110, 0x00);
}

// ---------------------------------------------------------------------------
// The preview screen's sprites: CODE_0DF85F (line 21553) and the five
// leaves under it. The draw engine itself (CODE_0DEE6F) is M3's, as
// SMB1's M1 left CODE_03EF1E; everything that decides *which* sprite goes
// where, and the two that are drawn without the engine, is here.
// ---------------------------------------------------------------------------

void Game::WriteOAMTilePair(uint16_t oamOffset, uint8_t left, uint8_t right) {
    // CODE_0DFF64: one row of two OAM entries, mirrored when bit 1 of
    // $03 (the facing) is set, then $02 and Y advance by 8.
    const uint32_t oam = kOAMBuffer + oamOffset;
    uint8_t attribute;
    if (scratch03_ & 0x02) {
        bus_.Write8(oam + 0x06, left);
        bus_.Write8(oam + 0x02, right);
        attribute = 0x40;
    } else { // CODE_0DFF78
        bus_.Write8(oam + 0x02, left);
        bus_.Write8(oam + 0x06, right);
        attribute = 0x00;
    }
    // CODE_0DFF82
    attribute = static_cast<uint8_t>(attribute | scratch04_);
    bus_.Write8(oam + 0x03, attribute);
    bus_.Write8(oam + 0x07, attribute);
    bus_.Write8(oam + 0x01, scratch02_);
    bus_.Write8(oam + 0x05, scratch02_);
    bus_.Write8(oam + 0x00, scratch05_);
    bus_.Write8(oam + 0x04, static_cast<uint8_t>(scratch05_ + 0x08));
    scratch02_ = static_cast<uint8_t>(scratch02_ + 0x08);
}

uint16_t Game::DrawPlayerTileRows(uint8_t tileIndex, uint16_t oamOffset) {
    // CODE_0DFB94. DATA_0DF62E is `00 01 02 03 04 05 06 07` repeated
    // (byte-checked), so indexing it is the same as masking the running
    // tile number with $07 -- which is how SMB1's port writes it.
    uint8_t tile = tileIndex;
    uint16_t y = oamOffset;
    for (uint8_t row = 0; row < scratch07_; ++row) {
        scratch00_ = static_cast<uint8_t>(tile & 0x07);
        const uint8_t second = static_cast<uint8_t>((tile + 1) & 0x07);
        scratch01_ = second; // CODE_0DF2FE: `STA $01`
        WriteOAMTilePair(y, scratch00_, second);
        y = static_cast<uint16_t>(y + 0x08);
        tile = static_cast<uint8_t>(tile + 2);
    }
    scratch07_ = 0x00; // `DEC $07 / BNE`: the count ends at 0
    // CODE_0DFBA0: standing at the very right of the screen forces the
    // lower half to the small OAM size.
    if (scratch05_ >= 0xF8) {
        for (uint32_t slot = 0x34; slot <= 0x3A; slot += 2) {
            bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x01);
        }
    }
    // CODE_0DFB94 leaves Y past the rows it drew; CODE_0DF883 reads it.
    return y;
}

void Game::SetupPlayerGraphicsUpload() {
    // CODE_00C000, in SMBLL's bank $00 and identical to SMB1's
    // CODE_04D800: the pose picks a $100-byte page of the player's
    // graphics for the VBlank to DMA to VRAM $6000. Ported here rather
    // than left to M2 because the preview screen is its first caller, and
    // without it the OAM entries the preview draws point at tiles nothing
    // ever uploaded.
    if (unknownRAM0BA5_ != 0) {
        return;
    }
    if (playerCurrentPose_ == 0x18 || playerCurrentPose_ == 0x78) {
        // CODE_00C010: the skid frame asks for its sound every eight frames.
        if ((frameCounter_ & 0x07) == 0 && soundCh2_ == 0) {
            soundCh2_ = kSound0061_TurnAround;
        }
    }
    // CODE_00C020
    unknownRAM028E_ = 0x01;
    uint32_t pointer = kROM_GFX_Player_Mario +
                       (static_cast<uint32_t>(playerCurrentPose_ >> 3) << 8);
    if (unknownRAM0EC2_ != 0) { // Luigi: ORA #$40 into the pointer's high byte
        pointer |= 0x4000;
    }
    playerGraphicsPointer_ = pointer;
    playerVRAMAddress_ = kPlayerVRAMAddress;
    playerGraphicsUploadSize_ = kPlayerGraphicsUploadSize;
}

void Game::DrawLevelPreviewSprites() {
    if (gameMode_ == 0x01) levelIntro_ = true; // not in the cartridge (AP2 2c): the level's intro
    // CODE_0DF85F.
    HideAllSprites();      // JSR CODE_0D841C
    playerCurrentPose_ = 0xD0;
    SetupPlayerGraphicsUpload(); // JSL CODE_00C000 -- M2

    // DATA_0DF859 ($0DF859, byte-checked against rom/: 40 01 2E 60 FF 04):
    // the fixed screen position, facing, OAM property and row count the
    // preview draws the player at, loaded straight into $02-$07.
    scratch02_ = 0x40; // screen Y
    scratch03_ = 0x01; // facing right
    scratch04_ = 0x2E; // OAM property
    scratch05_ = 0x60; // screen X
    scratch06_ = 0xFF;
    scratch07_ = 0x04; // four rows of two tiles
    // CODE_0DFB94 with X = $B8, Y = $D0. Four rows carry Y from $D0 to
    // $F0, and CODE_0DF883 starts its parking loop from whatever Y it is
    // handed -- which is what keeps the player's own OAM entries out of
    // the wipe. SMB1's port learned that the hard way: starting from 0
    // wiped the rows just drawn and the preview had no Mario beside the
    // lives counter.
    const uint16_t parkFrom = DrawPlayerTileRows(0xB8, 0xD0);
    if (GuestPlayerPreview()) { // not in the cartridge: a guest player stands there instead
        for (uint32_t y = 0xD0; y < 0xF0; y += 4) bus_.Write8(kOAMBuffer + 1 + y, 0xF0);
    }

    DrawPreviewSpriteRow(parkFrom); // JSR CODE_0DF883
    PlayerState00_EnterLevelSetup(); // JSR CODE_0D9ED1 -- M2
}

void Game::DrawPreviewSpriteRow(uint16_t parkFrom) {
    // CODE_0DF883. The parking loop never initialises Y: it runs from the
    // Y its caller left up to $FF and stops on the 8-bit wrap.
    for (uint32_t y = parkFrom & 0xFF; y < 0x100; ++y) {
        bus_.Write8(kOAMBuffer + 1 + y, 0xF0);
        bus_.Write8(kOAMBuffer + 0x101 + y, 0xF0);
    }
    const uint16_t row = InitializeLevelIntroPosition(); // JSR CODE_0DF999: Y
    WriteRam(0x00E2, 0x30); // the running X the sprites are spaced along
    for (uint8_t slot = 0; slot < 5; ++slot) { // CODE_0DF899
        if (!SetUpPreviewSprite(slot, static_cast<uint16_t>(row + slot))) {
            continue;
        }
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) ==
            kSpriteID_FireworksGenerator) {
            DrawFireworksInPreview(slot); // JSR CODE_0DFA84
            break;                        // CODE_0DF8CB skips the dedup pass
        }
        DrawSpriteFromID(slot); // JSR CODE_0DEE6F -- M3
        // CODE_0DF8A5: the preview draws every sprite at the small OAM size.
        const uint32_t oam = bus_.Read8(kSpriteOAMIndexTable + 0x01 + slot);
        for (uint32_t n = 0; n < 6; ++n) {
            bus_.Write8(kOAMTileSizeBuffer + (0x40 + n) * 4 + oam, 0x00);
        }
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + slot),
                 static_cast<uint8_t>(scratch0042_ >> 8)); // LDA $43
        // CODE_0DF8D0
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) == kSpriteID_Spiny) {
            DrawLakituAboveSpinyInPreview(slot); // JSR CODE_0DFA2D
        }
    }

    // CODE_0DF8E7: on a castle level the pairs are left alone; anywhere
    // else, two neighbouring tiles that came out the same are turned into
    // one mirrored pair.
    if (currentLevelType_ != 0x03) {
        for (uint32_t x = 0; x < 0x100; x += 8) {
            const uint32_t left = kOAMBuffer + 0x40 * 4 + x;
            const uint32_t right = left + 4;
            if (bus_.Read8(left + 2) == bus_.Read8(right + 2)) {
                bus_.Write8(left + 3, static_cast<uint8_t>(bus_.Read8(left + 3) & 0x3F));
                bus_.Write8(right + 3, static_cast<uint8_t>(bus_.Read8(right + 3) | 0x40));
            } else { // CODE_0DF901
                bus_.Write8(left + 3, bus_.Read8(right + 3));
            }
        }
    }
    // CODE_0DF913: the slots were only borrowed for the drawing.
    for (int slot = 4; slot >= 0; --slot) {
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot), 0x00);
    }
    bus_.Write8(0x000E85, 0x00);
}

bool Game::SetUpPreviewSprite(uint8_t slot, uint16_t entry) {
    // CODE_0DF920. **The table is picked by the world, not by hard mode**:
    // SMB1's CODE_03F922 reads its hard-mode twin when $07FB is set,
    // SMBLL reads DATA_0FF900 for worlds 9 and up and DATA_0FF85B below
    // that. Both tables sit inside SMBLL_StripeImages in the manifest.
    bus_.Write8(0x000E85, 0x00);
    const uint32_t table = (currentWorld_ >= 0x08) ? kROM_PreviewSpritesWorld9 : kROM_PreviewSprites;
    const uint8_t id = bus_.Read8(table + entry);
    if (id == 0xFF) {
        WriteRam(0x00E2, static_cast<uint8_t>(ReadRam(0x00E2) + 0x18));
        return false; // CODE_0DF998
    }
    // CODE_0DF945
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + slot), 0x00);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot), id);
    // The flyers sit a row higher than everything else.
    const bool flying = id == kSpriteID_GreenBouncingParakoopa ||
                        id == kSpriteID_RedVerticalParakoopa ||
                        id == kSpriteID_GreenHorizontalParakoopa ||
                        id == kSpriteID_RedFlyingCheepCheepGenerator ||
                        id == kSpriteID_BulletBill;
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot), flying ? 0x88 : 0x98);
    WriteRam(0x00E2, static_cast<uint8_t>(ReadRam(0x00E2) + 0x18));
    WriteRam(0x03AE, ReadRam(0x00E2));
    WriteRam(static_cast<uint16_t>(0x0257 + slot), 0x20);
    // CODE_0DF976: the same world test again, and a Hammer Bro brings a
    // hammer drawn above them.
    const uint8_t idAgain = bus_.Read8(table + entry);
    if (idAgain == kSpriteID_HammerBro) {
        bus_.Write8(0x000E85, kSpriteID_HammerBro);
        DrawHammerAbovePreviewBro(slot); // JSR CODE_0DFB4C
    }
    // CODE_0DF994
    WriteRam(static_cast<uint16_t>(0x0047 + slot), 0x02);
    return true;
}

void Game::DrawHammerAbovePreviewBro(uint8_t slot) {
    // CODE_0DFB4C: OAM entry $20.
    const uint32_t oam = kOAMBuffer + 0x20 * 4;
    bus_.Write8(oam + 1, static_cast<uint8_t>(
                             ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot)) - 0x0A));
    bus_.Write8(oam + 0, static_cast<uint8_t>(ReadRam(0x03AE) + 0x03));
    bus_.Write8(oam + 3, 0x2A);
    bus_.Write8(oam + 2, 0x44);
    bus_.Write8(kOAMTileSizeBuffer + 0x20 * 4, 0x02);
}

void Game::DrawLakituAboveSpinyInPreview(uint8_t slot) {
    // CODE_0DFA2D: three rows of two tiles from DATA_0DFA27, into OAM
    // entry $64 onwards, with the Spiny's own Y walked up by $28 first.
    uint8_t rowY = static_cast<uint8_t>(
        ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot)) - 0x28);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot), rowY);
    scratchE2_ = static_cast<uint16_t>(scratchE2_ & 0x00FF); // STZ $E3

    const uint8_t spriteX = static_cast<uint8_t>(ReadRam(0x03AE));
    for (uint32_t rowIndex = 0; rowIndex < 3; ++rowIndex) { // CODE_0DFA3F
        const uint32_t oam = kOAMBuffer + 0x64 * 4 + rowIndex * 8;
        bus_.Write8(oam + 0, spriteX);
        bus_.Write8(oam + 4, static_cast<uint8_t>(spriteX + 0x08));
        bus_.Write8(oam + 1, rowY);
        bus_.Write8(oam + 5, rowY);
        rowY = static_cast<uint8_t>(rowY + 0x08);
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot), rowY);
        bus_.Write8(oam + 3, 0x2A);
        bus_.Write8(oam + 7, 0x2A);
        const uint8_t tile = static_cast<uint8_t>(scratchE2_ >> 8);
        bus_.Write8(oam + 2, kPreviewLakituTiles[tile]);
        bus_.Write8(oam + 6, kPreviewLakituTiles[tile + 1]);
        scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0200);
    }
    scratch03_ = 0x00; // `LDA #$03 / STA $03` ... `DEC $03 / BNE`
}

void Game::DrawFireworksInPreview(uint8_t slot) {
    // CODE_0DFA84: six tiles of firework plus the two-tile "x5" style
    // pair at a fixed spot. Both the screen X and Y scratch are moved up
    // and left first, and the routine leaves them there. The aligner
    // classes this **rewritten** against SMB1's CODE_03FA6E (0.51), so it
    // is transcribed from the listing rather than transformed.
    uint8_t y = static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot)));
    WriteRam(0x03B9, y);
    y = static_cast<uint8_t>(y - 0x08);
    WriteRam(0x03B9, y);
    const uint8_t x = static_cast<uint8_t>(ReadRam(0x03AE) - 0x10);
    WriteRam(0x03AE, x);

    // Y = $90 throughout, so `$0900,y` is OAM entry $64 (kOAMBuffer +
    // $190) and `$0D00,y` is that entry's tile-size byte; `$0C10,y` is a
    // different offset into the same buffer, not the same one.
    const uint32_t oam = kOAMBuffer + 0x190;
    bus_.Write8(oam + 0x00, x);                                    // $0900,y
    bus_.Write8(oam + 0x08, x);                                    // $0908,y
    bus_.Write8(oam + 0x10, static_cast<uint8_t>(x + 0x08));       // $0910,y
    bus_.Write8(oam + 0x04, static_cast<uint8_t>(x + 0x10));       // $0904,y
    bus_.Write8(oam + 0x0C, static_cast<uint8_t>(x + 0x10));       // $090C,y
    bus_.Write8(oam + 0x14, static_cast<uint8_t>(x + 0x10));       // $0914,y
    bus_.Write8(oam + 0x01, y);                                    // $0901,y
    bus_.Write8(oam + 0x05, y);                                    // $0905,y
    bus_.Write8(oam + 0x09, static_cast<uint8_t>(y + 0x10));       // $0909,y
    bus_.Write8(oam + 0x0D, static_cast<uint8_t>(y + 0x10));       // $090D,y
    bus_.Write8(oam + 0x11, static_cast<uint8_t>(y + 0x10 - 0x18));// $0911,y
    bus_.Write8(oam + 0x15, static_cast<uint8_t>(y + 0x10 - 0x18));// $0915,y
    bus_.Write8(kOAMTileSizeBuffer + 0xA0, 0x00);                  // $0C10,y
    bus_.Write8(kOAMTileSizeBuffer + 0xA4, 0x00);                  // $0C14,y
    for (uint32_t i = 0; i < 4; ++i) {                             // $0D00-$0D0C,y
        bus_.Write8(kOAMTileSizeBuffer + 0x190 + i * 4, 0x02);
    }
    for (uint32_t i = 0; i < 6; ++i) {                             // $0903..$0917,y
        bus_.Write8(oam + 0x03 + i * 4, 0x61);
    }
    bus_.Write8(oam + 0x12, 0xC5);
    bus_.Write8(oam + 0x16, 0xC4);
    bus_.Write8(oam + 0x02, 0xEE);
    bus_.Write8(oam + 0x06, 0xC0);
    bus_.Write8(oam + 0x0A, 0xE2);
    bus_.Write8(oam + 0x0E, 0xE0);
    // The "x5" style pair at a fixed spot, OAM entries $7C/$7D.
    bus_.Write8(kOAMBuffer + 0x1F0, 0x70);
    bus_.Write8(kOAMBuffer + 0x1F4, 0x78);
    bus_.Write8(kOAMBuffer + 0x1F1, 0x98);
    bus_.Write8(kOAMBuffer + 0x1F5, 0x98);
    bus_.Write8(kOAMBuffer + 0x1F2, 0x86);
    bus_.Write8(kOAMBuffer + 0x1F6, 0x87);
    bus_.Write8(kOAMBuffer + 0x1F3, 0x21);
    bus_.Write8(kOAMBuffer + 0x1F7, 0x21);
    bus_.Write8(kOAMTileSizeBuffer + 0x1F0, 0x02);
    bus_.Write8(kOAMTileSizeBuffer + 0x1F4, 0x02);
}

// ---------------------------------------------------------------------------
// CODE_0E9327 (line 26317), identical to SMB1's CODE_04973C.
// ---------------------------------------------------------------------------

void Game::ExpandTileBehaviorMap() {
    // Clear $7F3000-$7F3AFF, then expand DATA_0EB4E7's {position,
    // behaviour} words into it: the low byte is column | row << 4, the
    // high byte's bits 0-5 the behaviour, bit 6 "fill down to row $D",
    // bit 7 "next screen (+$E0)". The ROM's clear runs X from 0 down
    // through $FF to 1, so all 256 offsets of all eleven pages are hit.
    for (uint32_t i = 0; i < 0x0B00; ++i) {
        bus_.Write8(0x7F3000 + i, 0x00);
    }
    uint32_t base = 0x7F3000; // $F3-$F5
    uint32_t x = 0;           // $F8
    for (;;) { // CODE_0E9368
        const uint16_t word = bus_.Read16(kROM_TileBehaviorMap + x);
        if (word == 0xFFFF) {
            break;
        }
        if (word & 0x8000) {
            base += 0x00E0;
        }
        // CODE_0E937E
        uint16_t y = static_cast<uint16_t>(word & 0x00FF);
        const uint8_t fillDown = static_cast<uint8_t>((word >> 14) & 0x01); // $F6
        const uint8_t behaviour = static_cast<uint8_t>((word >> 8) & 0x3F); // $F7
        for (;;) { // CODE_0E9396
            bus_.Write8(base + y, behaviour);
            if (fillDown == 0) {
                break;
            }
            if ((y & 0xF0) == 0xD0) {
                break;
            }
            y = static_cast<uint16_t>((y + 0x10) & 0xFF); // TYA; ADC #$10; TAY (8-bit)
        }
        x += 2;
    }
}

// ---------------------------------------------------------------------------
// CODE_0FD8F6 (line 34760): the level's music.
// ---------------------------------------------------------------------------

void Game::SetLevelMusic() {
    // The ROM's caller does `LDA $5C` before the JSL and the routine never
    // reads A, so there is no level-type argument to pass.
    if (gameMode_ == 0) {
        return;
    }
    uint8_t y = 0;
    bool useAreaClass = true;
    if (triggeredScreenExitFlag_ != 0x02) {
        // CODE_0FD91C is reached with Y still $05 when the entrance index
        // is 6 or 7; otherwise this falls into CODE_0FD913's `LDY $BA`.
        if (levelEntrancePositionIndex_ == 0x06 || levelEntrancePositionIndex_ == 0x07) {
            y = 0x05; // entering through a pipe: the pipe cutscene tune
            useAreaClass = false;
        }
    }
    if (useAreaClass) { // CODE_0FD913
        y = unknownRAM00BA_;
        if (unknownRAM0743_ != 0) {
            y = 0x04;
        }
    }
    // CODE_0FD91C
    uint8_t a = playerCurrentState_;
    if (playerCurrentState_ != 0x04 && playerCurrentState_ != 0x05) {
        // **Three bonus-room areas, not SMB1's one.** SMB1 tests $DB
        // against $1B alone; SMBLL tests $39, $3B and $3D.
        const bool bonusRoom = unknownRAM00DB_ == 0x39 || unknownRAM00DB_ == 0x3B ||
                               unknownRAM00DB_ == 0x3D;
        a = bonusRoom ? kLevelMusic_BonusRoom : kLevelMusicPerAreaClass[y < 6 ? y : 0];
        if (unknownRAM0EDF_ == 0) { // CODE_0FD93B
            musicCh1_ = a;
            if (options_.areaMusic) {
                // Not in the cartridge: a pack's music for the area's own song
                // (not the pipe cutscene's), before the port write sends it.
                const auto r = useAreaClass ? options_.areaMusic({sublevelIDAndTileset_, currentWorld_, currentLevel_,
                                                                  hardModeActiveFlag_ != 0, QueryPackLevel()})
                                            : std::nullopt;
                apu_.SongProvider().SetReplacements(r ? std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement>{{a, *r}}
                                                      : std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement>{});
            }
        }
    }
    // CODE_0FD943. The area that latches the music into $0EDF is $07,
    // where SMB1's is $21.
    if (unknownRAM00DB_ == 0x07) {
        unknownRAM0EDF_ = a;
    }
}

// ---------------------------------------------------------------------------
// CODE_0E834E (line 23091), identical to SMB1's CODE_0488BF: the
// per-frame half of a water level's wobble. One period of DATA_0E83D8,
// eight words at a time, becomes a BG2 X scroll per scanline in the
// $7F2000 indirect HDMA table; 32 scanlines are generated and copied
// seven times, so the wave repeats every 32 lines and the phase advances
// four table entries a frame.
// ---------------------------------------------------------------------------

void Game::UpdateUnderwaterWaveTable() {
    uint16_t phase = unknownRAM0EEC_; // $F3
    for (uint32_t entry = 0; entry < 0x40; entry += 2) { // $F7
        // The two ROM bytes are recombined as (word * 2) >> 8: the high
        // byte shifted up one and the low byte's top bit shifted in.
        const uint8_t lo = bus_.Read8(kROM_UnderwaterWaveTable + phase);
        const uint8_t hi = bus_.Read8(kROM_UnderwaterWaveTable + phase + 1);
        uint16_t amount = static_cast<uint16_t>(((hi << 1) & 0xFF) + (lo >> 7));
        // The `AND #$00FF` throws the high byte away, then the compare
        // sign extends what is left.
        amount &= 0x00FF;
        if (amount >= 0x0080) { // CODE_0E837E
            amount |= 0xFF00;
        }
        amount = static_cast<uint16_t>(amount + (layer2XPosLo_ | (layer2XPosHi_ << 8)) + 0x0008);
        bus_.Write8(kLayer2TilemapQueue + entry, static_cast<uint8_t>(amount & 0xFF));
        bus_.Write8(kLayer2TilemapQueue + entry + 1, static_cast<uint8_t>(amount >> 8));
        phase = static_cast<uint16_t>((phase + 0x0010) & 0x01FF);
    }
    unknownRAM0EEC_ = static_cast<uint16_t>((unknownRAM0EEC_ + 0x0004) & 0x01FF);

    // CODE_0E83B8: the same 32 entries for all 240 scanlines.
    for (uint32_t copy = 0x40; copy < 0x200; copy += 0x40) {
        for (uint32_t entry = 0; entry < 0x40; ++entry) {
            bus_.Write8(kLayer2TilemapQueue + copy + entry,
                        bus_.Read8(kLayer2TilemapQueue + entry));
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_0FF000: the animated tiles -- the ?-block/coin/water frames at VRAM
// $1C00, one of eight every eighth frame, and on the frame four after,
// the Layer 3 tiles at $5160. M4 Unit 1. SMB1's LevelTileAnimations
// ($05E685, verified in SMB1's M4 against an independent model) with
// SMBLL's two deltas: there is no `LDA $0B76 / BNE` gate, so it runs on
// every call, and the frames come from SMBLL's own set at $10C000
// (`LDA #$8000 ... ADC #$4000`).
// ---------------------------------------------------------------------------

void Game::LevelTileAnimations() {
    unknownRAM028D_ = 0;
    if ((frameCounter_ & 0x07) == 0) {
        // `LDA #$8000`, eight `ADC #$0800`s and `ADC #$4000`: the frame's
        // 16-bit offset, with the bank kept separately.
        const uint8_t frame = static_cast<uint8_t>((frameCounter_ & 0x38) >> 3);
        scratch04_ = frame;
        graphicsUploadPointer_ = (kROM_GFX_AnimatedTiles & 0xFF0000) |
                                 ((kROM_GFX_AnimatedTiles + frame * 0x0800) & 0xFFFF);
        graphicsUploadVRAMAddress_ = 0x1C00;
        graphicsUploadSize_ = 0x0600;
        ++unknownRAM028D_;
        return;
    }
    // CODE_0FF041. The 8-bit `STA` lands in the *low byte of the upload
    // pointer*, which is then read back 16-bit -- so $0285 is clobbered on
    // every frame this branch runs, including the seven eighths that
    // return straight afterwards. The `AND #$0038` means the high byte
    // it also reads never matters.
    const uint8_t phase = static_cast<uint8_t>(frameCounter_ + 0x04);
    graphicsUploadPointer_ = (graphicsUploadPointer_ & 0xFFFF00) | phase;
    if ((phase & 0x07) != 0) {
        return;
    }
    const uint16_t offset = static_cast<uint16_t>((phase & 0x0038) << 3);
    graphicsUploadPointer_ = (kROM_GFX_Layer3 & 0xFF0000) |
                             ((kROM_GFX_Layer3 + 0x0300 + offset) & 0xFFFF);
    graphicsUploadVRAMAddress_ = 0x5160;
    graphicsUploadSize_ = 0x0040;
    ++unknownRAM028D_;
}

// ---------------------------------------------------------------------------
// CODE_0FED86: the palette animation engine, reached every frame at the end
// of CheckIfBowserTouchedLava (CODE_0FE26D). M3 Unit 7. SMB1's
// SMB1_HandlePaletteAnimations was audited against its listing first (no
// divergences, docs/SMB1_AUDIT_LOG.md) and this is that routine with
// SMBLL's deltas:
//
//   - `LDA $0200 / BEQ`: the whole engine is skipped (not even the frame
//     counter advances) while $0200 is set;
//   - the per-area animation is picked by $0F26, the byte CODE_0E8F35 sets
//     per area, through a four-entry `JMP ($00E4)` table -- 1 the bonus
//     room, 3 the cave, 4 the thunder, 0 and 2 nothing -- where SMB1
//     compares area numbers behind a $0E20 gate and skips areas $00/$1B
//     outright (question block included). $0F26 is only ever 0-4.
//
// The routines under the dispatch (CODE_0FEE08/CODE_0FEE0D, CODE_0FEE44,
// CODE_0FEE71, CODE_0FEF53) are SMB1's instruction for instruction, and
// every table matches SMB1's bytes.
// ---------------------------------------------------------------------------

namespace {

// DATA_0FECA6 / DATA_0FECBE / DATA_0FECD6 / DATA_0FECEE: three colours per
// step, three steps. DATA_0FECA6 is the coin's entries $13-$15,
// DATA_0FECBE its $16-$18 and DATA_0FECEE its $05-$07; DATA_0FECD6 is the
// question block's $19-$1B.
constexpr uint16_t kCoinPalette[12] = {
    0x1BDF, 0x027F, 0x0139, 0x0000, 0x4BFF, 0x1F5F, 0x0D9C, 0x0000, 0x7FFF, 0x4BFF, 0x19FF, 0x0000,
};
constexpr uint16_t kCoinPaletteB[12] = {
    0x1ADA, 0x0DF3, 0x050D, 0x0000, 0x2B5E, 0x1E77, 0x1170, 0x0000, 0x3BDF, 0x2EFB, 0x1DD3, 0x0000,
};
constexpr uint16_t kQuestionBlockPalette[12] = {
    0x477F, 0x3298, 0x15B1, 0x0000, 0x671B, 0x4A34, 0x2D4D, 0x0000, 0x7E97, 0x6DB0, 0x54EA, 0x0000,
};
constexpr uint16_t kCoinPaletteC[12] = {
    0x035F, 0x0259, 0x3800, 0x0000, 0x03FF, 0x02BC, 0x0016, 0x0000, 0x7FFF, 0x47FF, 0x00DF, 0x0000,
};
// DATA_0FED06: the cave's rolling gradient, eight steps of eight words.
constexpr uint16_t kCavePalette[64] = {
    0x2CC5, 0x3D89, 0x3DCD, 0x4E51, 0x2EF8, 0x1E74, 0x1C41, 0x28A3,
    0x28A4, 0x3548, 0x3D8B, 0x4A0F, 0x32D6, 0x1E31, 0x1C41, 0x28A3,
    0x2062, 0x2CC6, 0x3927, 0x418B, 0x3250, 0x21AB, 0x1C41, 0x28A3,
    0x2483, 0x3107, 0x3949, 0x45CD, 0x3293, 0x1DEE, 0x1C41, 0x28A3,
    0x2062, 0x2CC6, 0x3927, 0x418B, 0x3250, 0x21AB, 0x1C41, 0x28A3,
    0x2483, 0x3107, 0x3949, 0x45CD, 0x3293, 0x1DEE, 0x1C41, 0x28A3,
    0x28A4, 0x3548, 0x3D8B, 0x4A0F, 0x32D6, 0x1E31, 0x1C41, 0x28A3,
    0x2CC5, 0x3D89, 0x3DCD, 0x4E51, 0x2EF8, 0x1E74, 0x1C41, 0x28A3,
};
// DATA_0FEEA3-DATA_0FEEE3: the bonus room's five cycling colours.
constexpr uint16_t kBonusRoomPalette[5][8] = {
    {0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230},
    {0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF},
    {0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38},
    {0x69C9, 0x6187, 0x5945, 0x5103, 0x69C9, 0x69C9, 0x69C9, 0x5946},
    {0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4},
};
// DATA_0FEEF3 / DATA_0FEF33: the storm's sky, and the two colours the
// flash leaves behind it.
constexpr uint16_t kThunderSky[32] = {
    0x0C63, 0x1CE5, 0x2927, 0x2506, 0x0C63, 0x1D07, 0x252A, 0x2109,
    0x0C63, 0x1929, 0x212C, 0x1D2B, 0x0C63, 0x1D07, 0x252A, 0x2109,
    0x0C63, 0x1CE5, 0x2927, 0x2506, 0x0C63, 0x1D07, 0x252A, 0x2109,
    0x0C63, 0x1929, 0x212C, 0x1D2B, 0x0C63, 0x1D07, 0x252A, 0x2109,
};
constexpr uint16_t kThunderPair[16] = {
    0x0077, 0x017A, 0x0098, 0x019B, 0x00B9, 0x01BC, 0x00FB, 0x01FE,
    0x00DA, 0x01DD, 0x00B9, 0x01BC, 0x0098, 0x019B, 0x0077, 0x017A,
};

constexpr uint16_t kRAM_PaletteEngineDisable = 0x0200;
constexpr uint16_t kRAM_PaletteAnimationFrameCounter = 0x0E74;
constexpr uint16_t kRAM_CoinPaletteAnimationFrameCounter = 0x0E75;
constexpr uint16_t kRAM_QuestionBlockPaletteFrameCounter = 0x0E76;
constexpr uint16_t kRAM_ThunderActive = 0x0EB7;
constexpr uint16_t kRAM_ThunderRed = 0x0EB8; // $0EB8/$0EB9/$0EBA: the flash, fading
constexpr uint16_t kRAM_ThunderGreen = 0x0EB9;
constexpr uint16_t kRAM_ThunderBlue = 0x0EBA;

// DATA_0FEE00 ($0FEDAF: this is bank $0F's -$51 region): the
// `JMP ($00E4)` targets, as the addresses the routine copies into $E4/$E5
// before jumping -- the cartridge's own words, which sit $51 below the
// listing's CODE_0FEE44/0FEE08/0FEE71/0FEF53 labels like everything else
// here. (Until 2026-09-24 these were the labels' values; addrcheck.py.)
constexpr uint16_t kPaletteDispatch[4] = {0xEDF3, 0xEDB7, 0xEE20, 0xEF02};

} // namespace

void Game::HandlePaletteAnimations() {
    if (ReadRam(kRAM_PaletteEngineDisable) != 0) {
        return; // `PLB / RTL`
    }
    const uint8_t counter = static_cast<uint8_t>(ReadRam(kRAM_PaletteAnimationFrameCounter) + 1);
    WriteRam(kRAM_PaletteAnimationFrameCounter, counter);
    if ((counter & 0x07) != 0) {
        QuestionBlockPaletteAnimation(); // JMP CODE_0FEE0D
        return;
    }
    // CODE_0FED9A: the coin colours, three steps.
    uint8_t step = static_cast<uint8_t>(ReadRam(kRAM_CoinPaletteAnimationFrameCounter) + 1);
    if (step == 0x03) {
        step = 0x00;
    }
    WriteRam(kRAM_CoinPaletteAnimationFrameCounter, step);
    const uint32_t x = static_cast<uint32_t>(step) * 4;
    for (uint32_t i = 0; i < 3; ++i) {
        bus_.Write16(kPaletteMirror + (0x13 + i) * 2, kCoinPalette[x + i]);
        bus_.Write16(kPaletteMirror + (0x05 + i) * 2, kCoinPaletteC[x + i]);
        bus_.Write16(kPaletteMirror + (0x16 + i) * 2, kCoinPaletteB[x + i]);
    }
    const uint8_t variant = unknownRAM0F26_;
    if (variant == 0) {
        updateEntirePaletteFlag_ = 0x01; // CODE_0FEE08
        QuestionBlockPaletteAnimation();
        return;
    }
    const uint16_t target = kPaletteDispatch[(variant - 1) & 0x03];
    scratch00E4_ = static_cast<uint8_t>(target & 0xFF);
    scratch00E5_ = static_cast<uint8_t>(target >> 8);
    scratch00E6_ = 0x05; // `LDA #$05 / STA $E6`, unused by JMP ($00E4)
    switch (variant) {
    case 0x01: BonusRoomPaletteAnimation(); break; // CODE_0FEE44
    case 0x03: CavePaletteAnimation(); break;      // CODE_0FEE71
    case 0x04: ThunderEffect(); break;             // CODE_0FEF53
    default:                                       // 2: CODE_0FEE08
        updateEntirePaletteFlag_ = 0x01;
        QuestionBlockPaletteAnimation();
        break;
    }
}

// CODE_0FEE0D: the question block, every fourth frame, three steps.
void Game::QuestionBlockPaletteAnimation() {
    if ((ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x03) != 0) {
        return; // CODE_0FEE42
    }
    uint8_t step = static_cast<uint8_t>(ReadRam(kRAM_QuestionBlockPaletteFrameCounter) + 1);
    if (step == 0x03) {
        step = 0x00;
    }
    WriteRam(kRAM_QuestionBlockPaletteFrameCounter, step);
    const uint32_t x = static_cast<uint32_t>(step) * 4;
    for (uint32_t i = 0; i < 3; ++i) {
        bus_.Write16(kPaletteMirror + (0x19 + i) * 2, kQuestionBlockPalette[x + i]);
    }
    updateEntirePaletteFlag_ = 0x01;
}

// CODE_0FEE44: the bonus room's five colours, stepping on bits 3-5 of the
// frame counter, then JMP CODE_0FEE08.
void Game::BonusRoomPaletteAnimation() {
    const uint32_t x = (ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x38) >> 2;
    static constexpr uint32_t kEntry[5] = {0x73, 0x74, 0x7D, 0x7E, 0x7F};
    for (uint32_t i = 0; i < 5; ++i) {
        bus_.Write16(kPaletteMirror + kEntry[i] * 2, kBonusRoomPalette[i][x / 2]);
    }
    updateEntirePaletteFlag_ = 0x01;
    QuestionBlockPaletteAnimation();
}

// CODE_0FEE71: the cave's six-colour gradient rolling one step.
void Game::CavePaletteAnimation() {
    const uint32_t x = (ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x38) * 2;
    for (uint32_t i = 0; i < 6; ++i) {
        bus_.Write16(kPaletteMirror + (0x73 + i) * 2, kCavePalette[x / 2 + i]);
    }
    updateEntirePaletteFlag_ = 0x01;
    QuestionBlockPaletteAnimation();
}

// CODE_0FEF53: the storm. The sky cycles, and one frame in sixteen (on the
// RNG) sets off a flash that fades back.
void Game::ThunderEffect() {
    const uint8_t counter = ReadRam(kRAM_PaletteAnimationFrameCounter);
    const uint32_t x = counter & 0x38;
    const uint32_t y = x >> 1;
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write16(kPaletteMirror + (0x71 + i) * 2, kThunderSky[x / 2 + i]);
    }
    bus_.Write16(kPaletteMirror + 0x7E * 2, kThunderPair[y / 2]);
    bus_.Write16(kPaletteMirror + 0x7F * 2, kThunderPair[y / 2 + 1]);

    // Peach and Toad standing there means the level is over: no flash.
    if (SlotRead(kRAM_NorSpr_SpriteID, 0x00) != kSpriteID_PeachAndToad) {
        bool draw = true;
        if (ReadRam(kRAM_ThunderActive) == 0) {
            if ((randomBytes_[1] & 0x0F) != 0) {
                draw = false;
            } else {
                if (playerCurrentState_ == 0x08) {
                    soundCh3_ = kSound0063_Thunder;
                }
                // CODE_0FEFA0
                WriteRam(kRAM_ThunderRed, 0x11);
                WriteRam(kRAM_ThunderGreen, 0x1F);
                WriteRam(kRAM_ThunderBlue, 0x1F);
                WriteRam(kRAM_ThunderActive, static_cast<uint8_t>(ReadRam(kRAM_ThunderActive) + 1));
            }
        } else {
            // CODE_0FEFB2: red fades two a frame, green and blue four.
            WriteRam(kRAM_ThunderRed, static_cast<uint8_t>(ReadRam(kRAM_ThunderRed) - 2));
            WriteRam(kRAM_ThunderGreen, static_cast<uint8_t>(ReadRam(kRAM_ThunderGreen) - 4));
            WriteRam(kRAM_ThunderBlue, static_cast<uint8_t>(ReadRam(kRAM_ThunderBlue) - 4));
            if (ReadRam(kRAM_ThunderRed) == 0x03) {
                WriteRam(kRAM_ThunderActive, 0x00);
            }
        }
        if (draw) {
            // CODE_0FEFDA: red << 10 | green << 5 | blue, the blue ORed in
            // as a word ($0EBA/$0EBB), assembled in $E4/$E5.
            const uint16_t red = static_cast<uint16_t>(ReadRam(kRAM_ThunderRed) << 10);
            const uint16_t green = static_cast<uint16_t>(ReadRam(kRAM_ThunderGreen) << 5);
            const uint16_t blue = static_cast<uint16_t>(
                ReadRam(kRAM_ThunderBlue) |
                (ReadRam(static_cast<uint16_t>(kRAM_ThunderBlue + 1)) << 8));
            const uint16_t flash = static_cast<uint16_t>(red | green | blue);
            scratch00E4_ = static_cast<uint8_t>(flash & 0xFF);
            scratch00E5_ = static_cast<uint8_t>(flash >> 8);
            bus_.Write16(kPaletteMirror + 0x71 * 2, flash);
        }
    }
    updateEntirePaletteFlag_ = 0x01; // CODE_0FEFFD: JMP CODE_0FEE08
    QuestionBlockPaletteAnimation();
}

} // namespace Games::SMBLL
