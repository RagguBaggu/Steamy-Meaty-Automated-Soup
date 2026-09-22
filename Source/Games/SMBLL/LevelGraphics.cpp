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

// DATA_0EB4E7 (line 26489), unshifted: the tile-behaviour map's
// {position, behaviour|flags} words, 835 of them up to the $FFFF
// terminator, which is where DATA_0EBB6D starts.
constexpr uint32_t kROM_TileBehaviorMap = 0x0EB4E7;
// DATA_0E83D8, unshifted: 256 signed words, one sine period, ending
// exactly where CODE_0E85D8 begins.
constexpr uint32_t kROM_UnderwaterWaveTable = 0x0E83D8;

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
    uint8_t a = levelEngineState000F_;
    if (levelEngineState000F_ != 0x04 && levelEngineState000F_ != 0x05) {
        // **Three bonus-room areas, not SMB1's one.** SMB1 tests $DB
        // against $1B alone; SMBLL tests $39, $3B and $3D.
        const bool bonusRoom = unknownRAM00DB_ == 0x39 || unknownRAM00DB_ == 0x3B ||
                               unknownRAM00DB_ == 0x3D;
        a = bonusRoom ? kLevelMusic_BonusRoom : kLevelMusicPerAreaClass[y < 6 ? y : 0];
        if (unknownRAM0EDF_ == 0) { // CODE_0FD93B
            musicCh1_ = a;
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

} // namespace Games::SMBLL
