#include "Games/SMBLL/Game.h"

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

void Game::UploadTilesetGraphics() {
    // CODE_0FF078: the area's background set ($99), then whatever
    // DATA_0FF0A2 adds for it.
    if (unknownRAM0099_ == 0x01) {
        unknownRAM02F8_ = 0x01;
        unknownRAM0099_ = kBonusRoomTilesetPerCharacter[currentCharacter_ & 0x01];
    }
    // CODE_0FF08E
    UploadTilesetGraphicsRt(unknownRAM0099_);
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
    // ?-blocks and coins are blank for up to seven frames after a load --
    // and until M4 ports CODE_0FF000, forever. The console has them left
    // over from the previous level; the port wipes VRAM between loads.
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

} // namespace Games::SMBLL
