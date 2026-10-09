#include <cstdio>
#include <cstdlib>

#include "Core/APU.h"
#include "Games/SMB1/Game.h"

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

// Level graphics, palettes and screen setup: the tileset uploads
// (CODE_05E702), the level-preview screen's image (CODE_0492E7), the
// per-level screen configuration and palette build (CODE_04956B /
// CODE_0495E2), the back-area colour + player palettes (CODE_049A88), the
// sky-gradient HDMA (SMB1_InitializeGradientHDMA), the tile-behaviour
// map expansion (CODE_04973C) and the level music (SMB1_SetLevelMusic).
// Line numbers are SMB1/Routine_Macros_SMB1.asm's; bank $05 labels sit 81
// bytes above their USA ROM addresses (AssetManifest.cpp's rule), bank
// $04 ones are unshifted.

namespace Games::SMB1 {

namespace {

// Bank $04 tables (unshifted; manifest blobs unless noted).
constexpr uint32_t kROM_PreviewImageOffsets = 0x04927E;    // DATA_04927E: word offset per image (index $0E21-1)
constexpr uint32_t kROM_PreviewImageTilesets = 0x0492C6;   // CODE_0492C6 (data): tileset | flags per image (index $0E21)
constexpr uint32_t kROM_PreviewImages_FillInSky = 0x049DAD;// SMB1_LevelPreviewStripeImages_FillInSkyBGTiles
constexpr uint32_t kROM_PreviewImages_Main = 0x049DEB;     // SMB1_LevelPreviewStripeImages_Main
constexpr uint32_t kROM_PreviewExtra_04AD6F = 0x04AD6F;    // DATA_04AD6F: the $0E22 == $11 extra stripe
constexpr uint32_t kROM_PreviewExtra_04AD9B = 0x04AD9B;    // DATA_04AD9B: the $0E22 & $F0 extra stripe
constexpr uint32_t kROM_LevelPaletteIndexes = 0x0497CD;    // SMB1_LevelPaletteIndexes_Main: 34 areas x 16
constexpr uint32_t kROM_PaletteOffsetTable = 0x04AE3F;     // DATA_04AE3F: 66 word offsets into the pool
constexpr uint32_t kROM_PaletteColorPool = 0x04AEC3;       // DATA_04AEC3 (+ DATA_04B623)
constexpr uint32_t kROM_BackAreaColors = 0x0499ED;         // DATA_0499ED: 8 colours by area class / $0744
constexpr uint32_t kROM_PlayerPalettes = 0x0499FD;         // DATA_0499FD: Mario/Luigi x normal/fire, 16 colours each
constexpr uint32_t kROM_TileBehaviorMap = 0x04B683;        // DATA_04B683: {position, behaviour|flags} words, $FFFF end
constexpr uint32_t kROM_GradientScanlineTables[3] = {0x0483AC, 0x04840E, 0x048470}; // R/G/B HDMA scanline+pointer tables
constexpr uint32_t kROM_GradientColorTables[3] = {0x0484D2, 0x048512, 0x048552};    // R/G/B colour bytes (4 x 16)
constexpr uint32_t kROM_UnderwaterWindowHDMATable = 0x0483A5; // DATA_0483A5 -> DATA_048592/DATA_048594
constexpr uint32_t kROM_UnderwaterLayer2HDMATable = 0x049564; // DATA_049564: BG2 X from $7F2000/$7F20F0
constexpr uint32_t kROM_UnderwaterWaveTable = 0x048949;    // DATA_048949: 256 signed words, one sine period
// Bank $05 tables at their USA addresses.
constexpr uint32_t kROM_TilesetBanks = 0x05E762;         // DATA_05E7B3
constexpr uint32_t kROM_TilesetPointers = 0x05E794;      // DATA_05E7E5
constexpr uint32_t kROM_TilesetVRAMAddresses = 0x05E7C6; // DATA_05E817
constexpr uint32_t kROM_TilesetSizes = 0x05E7F8;         // DATA_05E849
constexpr uint32_t kROM_PreviewSprites = 0x05EB9C;       // DATA_05EBED: 35 rows x 5 sprite IDs
constexpr uint32_t kROM_PreviewSpritesHard = 0x05EC41;   // DATA_05EC92: the hard-mode table
constexpr uint32_t kROM_LevelIntroFlags = 0x05ECE6;      // DATA_05ED37: $0E22 per world*5+level
constexpr uint32_t kROM_LevelIntroImages = 0x05ED13;     // DATA_05ED64: $0E21 per world*5+level
constexpr uint32_t kROM_GFX_AnimatedTiles = 0x06C000;    // SMB1_UncompressedGFX_AnimatedTiles (SMB1 set)

// WRAM the HDMA gradient reads (RAM_SMB1_Global_HDMAGradient*, bus-resident).
constexpr uint16_t kRAM_GradientColorData[3] = {0x1400, 0x1460, 0x14C0};
constexpr uint16_t kRAM_GradientScanlineTables[3] = {0x1520, 0x1560, 0x15A0};

// DATA_05E700 (USA $05E6AF): the bonus-room tileset per character.
constexpr uint8_t kBonusRoomTilesetPerCharacter[2] = {0x01, 0x18};
// DATA_05E72C (USA $05E6DB, xxd-verified): the companion uploads per
// tileset index -- CODE_05E76C (none), CODE_05E78D ($11), CODE_05E778
// (the cave set), CODE_05E794 ($16+$12), CODE_05E7A0 ($13+$14), CODE_05E7AC ($15).
enum class Companion : uint8_t { None, Set11, Cave, Sets16And12, Sets13And14, Set15 };
constexpr Companion kTilesetCompanions[32] = {
    Companion::None,        Companion::Set11, Companion::Cave, Companion::Set11,
    Companion::Sets13And14, Companion::Cave,  Companion::None, Companion::Sets16And12,
    Companion::None,        Companion::Sets16And12, Companion::Set15, Companion::Cave,
    Companion::Cave,        Companion::None,  Companion::Cave, Companion::None,
    Companion::Cave,        Companion::None,  Companion::None, Companion::None,
    Companion::None,        Companion::None,  Companion::None, Companion::None,
    Companion::Set11,       Companion::None,  Companion::None, Companion::None,
    Companion::None,        Companion::None,  Companion::None, Companion::None,
};
// DATA_049679: Luigi's bonus-room palette row (palette 7).
constexpr uint16_t kLuigiBonusRoomPalette[16] = {
    0x772F, 0x7FFF, 0x14A5, 0x57F0, 0x0340, 0x0200, 0x46BF, 0x365D,
    0x25BB, 0x04EF, 0x0D73, 0x4F7F, 0x7F0F, 0x4E06, 0x001E, 0x0012,
};
// CODE_0492E7's fixed stripe words: the preview screen's black box on BG2
// (three RLE runs) written before the image data.
constexpr uint16_t kPreviewBoxStripeWords[12] = {
    0xC709, 0x12C0, 0x30A2, 0xD809, 0x12C0, 0x70A2, 0xA809, 0x1E40, 0x3078, 0x080B, 0x1E40, 0xB078,
};
// DATA_04823E / DATA_048246 / DATA_04824E / DATA_048256: per gradient
// index, the offsets into and lengths of the scanline and colour tables.
constexpr uint16_t kGradientScanlineTableOffsets[4] = {0x0000, 0x0000, 0x0031, 0x0000};
constexpr uint16_t kGradientColorTableOffsets[4] = {0x0000, 0x0010, 0x0020, 0x0030};
constexpr uint16_t kGradientScanlineTableLengths[4] = {0x0031, 0x0031, 0x0031, 0x0031};
constexpr uint16_t kGradientColorTableLengths[4] = {0x0010, 0x0010, 0x0010, 0x0010};
// DATA_05C8F5: music per area class (0-3), bonus room (4), pipe cutscene (5).
constexpr uint8_t kLevelMusicPerAreaClass[6] = {0x03, 0x02, 0x06, 0x08, 0x01, 0x13};
constexpr uint8_t kLevelMusic_BonusRoom = 0x01;

} // namespace

// ---------------------------------------------------------------------------
// Tileset graphics: CODE_05E702 (line 34863) + SMB1_UploadTilesetGraphicsRt.
// ---------------------------------------------------------------------------

void Game::UploadTilesetGraphicsRt(uint8_t index) {
    // SMB1_UploadTilesetGraphicsRt ($05E87B): one immediate DMA from the
    // four parallel tables.
    uint32_t x = static_cast<uint32_t>(index) * 2;
    uint8_t bank = bus_.Read8(kROM_TilesetBanks + x);
    uint16_t pointer = bus_.Read16(kROM_TilesetPointers + x);
    graphicsUploadPointer_ = (static_cast<uint32_t>(bank) << 16) | pointer;
    graphicsUploadVRAMAddress_ = bus_.Read16(kROM_TilesetVRAMAddresses + x);
    graphicsUploadSize_ = bus_.Read16(kROM_TilesetSizes + x);
    // CODE_05E89D
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(graphicsUploadVRAMAddress_);
    RunDMA(0, 0x01, 0x18, graphicsUploadPointer_, graphicsUploadSize_);
}

void Game::UploadTilesetGraphics() {
    // CODE_05E702: the level's background set ($99) plus whatever the
    // companion table adds for it.
    if (unknownRAM0099_ == 0x01) {
        unknownRAM02F8_ = 0x01;
        unknownRAM0099_ = kBonusRoomTilesetPerCharacter[currentCharacter_ & 0x01];
    }
    UploadTilesetGraphicsRt(unknownRAM0099_);
    switch (kTilesetCompanions[unknownRAM0099_ & 0x1F]) {
        case Companion::Cave: // CODE_05E778
            if (unknownRAM00DB_ == 0x16 || unknownRAM00DB_ == 0x14 || unknownRAM00DB_ == 0x0D) {
                UploadTilesetGraphicsRt(0x12); // CODE_05E799
            } else {
                UploadTilesetGraphicsRt(0x17);
            }
            break;
        case Companion::Set11: // CODE_05E78D
            UploadTilesetGraphicsRt(0x11);
            break;
        case Companion::Sets16And12: // CODE_05E794
            UploadTilesetGraphicsRt(0x16);
            UploadTilesetGraphicsRt(0x12);
            break;
        case Companion::Sets13And14: // CODE_05E7A0
            UploadTilesetGraphicsRt(0x13);
            UploadTilesetGraphicsRt(0x14);
            break;
        case Companion::Set15: // CODE_05E7AC
            UploadTilesetGraphicsRt(0x15);
            break;
        case Companion::None:
        default:
            break;
    }
    // CODE_05E76C
    unknownRAM0099_ = 0;
    unknownRAM028D_ = 0;
    unknownRAM028C_ = 0x01;
    // Not in the original: LevelTileAnimations only replaces the $1C00
    // tiles every eighth frame, so without a frame-0 upload here the
    // ?-blocks and coins are blank for up to seven frames after a load.
    // (The console has them left over from the previous level; the port
    // wipes VRAM between loads.)
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x1C00);
    RunDMA(0, 0x01, 0x18, kROM_GFX_AnimatedTiles, 0x0600);
}

// ---------------------------------------------------------------------------
// SMB1_LevelTileAnimations ($05E685, line 34792): the main loop's own
// per-frame graphics request. Two things share the one general-upload
// slot, on an eight-frame cycle offset from each other:
//
//   frame & 7 == 0   $0600 bytes of SMB1_UncompressedGFX_AnimatedTiles
//                    to VRAM $1C00 -- the ?-block, coin and water tiles,
//                    one of eight $0800-byte frames.
//   frame & 7 == 4   $0040 bytes of SMB1_UncompressedGFX_Layer3+$0300 to
//                    VRAM $5160 -- the Layer 3 water surface's own tiles.
//
// $028D is the "there is a general upload pending" flag the VBlank reads
// (CODE_0382xx), so this routine only ever fills in the request.
// ---------------------------------------------------------------------------

void Game::LevelTileAnimations() {
    if (unknownRAM0B76_ != 0) {
        return;
    }
    unknownRAM028D_ = 0;
    if ((frameCounter_ & 0x07) == 0) {
        // CODE_05E68C: `LDA #Tiles&$8000` + eight `ADC #$0800`s + `ADC
        // #Tiles-$8000` is just the frame's own 16-bit offset, with the
        // bank kept separately.
        const uint8_t frame = static_cast<uint8_t>((frameCounter_ & 0x38) >> 3);
        scratch04_ = frame;
        const uint32_t pointer =
            (kROM_GFX_AnimatedTiles & 0xFF0000) |
            ((kROM_GFX_AnimatedTiles + frame * 0x0800) & 0xFFFF);
        graphicsUploadPointer_ = pointer;
        graphicsUploadVRAMAddress_ = 0x1C00;
        graphicsUploadSize_ = 0x0600;
        ++unknownRAM028D_;
        return;
    }
    // CODE_05E6CB. The 8-bit `STA` here lands in the *low byte of the
    // upload pointer*, which the routine then reads back 16-bit two
    // instructions later -- so $0285 is clobbered on every frame this
    // branch is taken, including the seven eighths that return right
    // afterwards. The `AND #$0038` means the high byte it also reads
    // never matters.
    const uint8_t phase = static_cast<uint8_t>(frameCounter_ + 0x04);
    graphicsUploadPointer_ = (graphicsUploadPointer_ & 0xFFFF00) | phase;
    if ((phase & 0x07) != 0) {
        return;
    }
    const uint16_t offset = static_cast<uint16_t>((phase & 0x0038) << 3);
    graphicsUploadPointer_ =
        (kROM_GFX_Layer3 & 0xFF0000) |
        ((kROM_GFX_Layer3 + 0x0300 + offset) & 0xFFFF);
    graphicsUploadVRAMAddress_ = 0x5160;
    graphicsUploadSize_ = 0x0040;
    ++unknownRAM028D_;
}

// ---------------------------------------------------------------------------
// The level-preview screen: CODE_0492E7 (line 21065).
// ---------------------------------------------------------------------------

void Game::ClearTilemapsForPreview() {
    // CODE_0480EF (line 18927), including its two quirks: the first pass
    // fills only BG1's first page's LOW bytes with $27 (the high-byte
    // pass is `STY.b $420B` with the direct page at $4300 -- open bus, so
    // it never runs), and the DMA destination it left at $2119 means the
    // BG2 "low byte" pass really writes $24 into one word's high byte
    // without advancing, before the real high-byte clear zeroes it.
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

void Game::InitializeLevelIntroPosition() {
    // CODE_03F98F (line 17941): the intro's image/flags from the world
    // and sublevel, then park the scroll position in $9B-$9D and zero
    // every layer position (CODE_0494EA restores it).
    uint8_t x = static_cast<uint8_t>(currentWorld_ * 5 + currentLevel_);
    unknownRAM0E22_ = bus_.Read8(kROM_LevelIntroFlags + x);
    levelPreviewImageToUse_ = bus_.Read8(kROM_LevelIntroImages + x);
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
}

// SMB1_DrawLevelPreviewSprites (line 17763): the "WORLD 1-1" screen's
// standing player and the five sprites listed for the level.
void Game::DrawLevelPreviewSprites() {
    if (gameMode_ == 0x01) levelIntro_ = true; // not in the cartridge (AP2 2c): the level's intro
    HideAllSprites();
    playerCurrentPose_ = 0xD0;
    SetupPlayerGraphicsUpload(); // CODE_04D800

    // DATA_03F85B ($03F85B, verified byte-exact against rom/): the fixed
    // screen position, facing, OAM property and row count the preview
    // draws the player at, loaded straight into $02-$07.
    scratch02_ = 0x40; // screen Y
    scratch03_ = 0x01; // facing right
    scratch04_ = 0x2E; // OAM property
    scratch05_ = 0x60; // screen X
    scratch06_ = 0xFF;
    scratch07_ = 0x04; // four rows of two tiles
    // CODE_03FB7E with X = $B8, Y = $D0. Four rows of two tiles carry Y
    // from $D0 to $F0, and CODE_03F885 below starts its parking loop from
    // whatever Y it is handed -- which is what keeps the player's own OAM
    // entries ($34-$3B, bytes $D0-$EF) out of the wipe.
    const uint16_t parkFrom = DrawPlayerTileRows(0xB8, 0xD0);
    if (GuestPlayerPreview()) { // not in the cartridge: a guest player stands there instead
        for (uint32_t y = 0xD0; y < 0xF0; y += 4) bus_.Write8(kOAMBuffer + 1 + y, 0xF0);
    }

    DrawPreviewSpriteRow(parkFrom); // CODE_03F885
    PlayerState00_EnterLevelSetup(); // CODE_039FBD
}

// CODE_03F885 (line 17785): park every sprite OAM slot off screen, then
// walk the five preview sprites for this level.
void Game::DrawPreviewSpriteRow(uint16_t parkFrom) {
    // CODE_03F889 never initialises Y -- `PHX / PHY / LDA #$F0` then
    // `STA OAMBuffer[$00].YDisp,y / STA OAMBuffer[$40].YDisp,y / INY /
    // BNE`. It runs from the Y its caller left (the player draw ends on
    // $F0) up to $FF and stops on the 8-bit wrap, so it parks entries
    // $3C.. and $7C.. only. Starting from 0 instead wiped the four rows
    // the player was just drawn into -- which is why the preview screen
    // had no Mario (or Luigi) head beside the lives counter.
    for (uint32_t y = parkFrom & 0xFF; y < 0x100; ++y) {
        bus_.Write8(kOAMBuffer + 1 + y, 0xF0);
        bus_.Write8(kOAMBuffer + 0x101 + y, 0xF0);
    }
    InitializeLevelIntroPosition(); // CODE_03F98F; it leaves Y = image * 5

    const uint16_t row = static_cast<uint16_t>(levelPreviewImageToUse_ * 5);
    WriteRam(0x00E2, 0x30); // the running X the sprites are spaced along; $E2 only, not $E3
    static const bool watchPreview = std::getenv("SOUP_SMB1_PREVIEW") != nullptr;
    if (watchPreview) {
        std::fprintf(stderr, "PREVIEW image=%02X row=%u table+%u:",
                     levelPreviewImageToUse_, row, row);
        for (uint8_t slot = 0; slot < 5; ++slot) {
            std::fprintf(stderr, " %02X",
                         bus_.Read8(kROM_PreviewSprites + row + slot));
        }
        std::fprintf(stderr, "\n");
        std::fflush(stderr);
    }
    for (uint8_t slot = 0; slot < 5; ++slot) {
        if (!SetUpPreviewSprite(slot, static_cast<uint16_t>(row + slot))) {
            if (watchPreview) {
                std::fprintf(stderr, "  slot %u: skipped ($FF)\n", slot);
            }
            continue;
        }
        if (watchPreview) {
            const uint32_t oamIndex = bus_.Read8(kSpriteOAMIndexTable + 0x01 + slot);
            std::fprintf(stderr, "  slot %u: $03D1=%02X id=%02X oam=%02X y=%02X\n", slot,
                         ReadRam(static_cast<uint16_t>(kTblOffscreenBits + 1)),
                         ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)),
                         static_cast<unsigned>(oamIndex),
                         ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot)));
            std::fflush(stderr);
        }
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) ==
            kSpriteID_FireworksGenerator) {
            DrawFireworksInPreview(slot); // CODE_03FA6E
            break;                        // CODE_03F8CD skips the dedup pass
        }
        DrawSpriteFromID(slot); // CODE_03EF1E
        // CODE_03F8B3: the preview draws every sprite at the small OAM size.
        const uint32_t oam = bus_.Read8(kSpriteOAMIndexTable + 0x01 + slot);
        for (uint32_t n = 0; n < 6; ++n) {
            bus_.Write8(kOAMTileSizeBuffer + (0x40 + n) * 4 + oam, 0x00);
        }
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + slot),
                 static_cast<uint8_t>(scratch0042_ >> 8)); // LDA $43
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) == kSpriteID_Spiny) {
            DrawLakituAboveSpinyInPreview(slot);
        }
    }

    // CODE_03F8E3: on a castle level the pairs are left alone; anywhere
    // else, two neighbouring tiles that came out the same are turned
    // into one mirrored pair.
    if (currentLevelType_ != 0x03) {
        for (uint32_t x = 0; x < 0x100; x += 8) {
            const uint32_t left = kOAMBuffer + 0x40 * 4 + x;
            const uint32_t right = left + 4;
            if (bus_.Read8(left + 2) == bus_.Read8(right + 2)) {
                bus_.Write8(left + 3, static_cast<uint8_t>(bus_.Read8(left + 3) & 0x3F));
                bus_.Write8(right + 3, static_cast<uint8_t>(bus_.Read8(right + 3) | 0x40));
            } else {
                bus_.Write8(left + 3, bus_.Read8(right + 3));
            }
        }
    }
    // CODE_03F915: the slots were only borrowed for the drawing.
    for (int slot = 4; slot >= 0; --slot) {
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot), 0x00);
    }
    bus_.Write8(0x000E85, 0x00);
}

// CODE_03F922 (line 17876): put one preview sprite into slot `slot` from
// the level's row of DATA_05EBED (or its hard-mode twin). Returns false
// for an $FF entry, which just advances the spacing.
bool Game::SetUpPreviewSprite(uint8_t slot, uint16_t entry) {
    bus_.Write8(0x000E85, 0x00);
    const uint32_t table =
        (hardModeActiveFlag_ != 0) ? kROM_PreviewSpritesHard : kROM_PreviewSprites;
    const uint8_t id = bus_.Read8(table + entry);
    if (id == 0xFF) {
        WriteRam(0x00E2, static_cast<uint8_t>(ReadRam(0x00E2) + 0x18));
        return false;
    }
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
    // A Hammer Bro always comes from the normal table, and brings a
    // hammer drawn above them.
    if (bus_.Read8(kROM_PreviewSprites + entry) == 0x05) {
        bus_.Write8(0x000E85, 0x05);
        DrawHammerAbovePreviewBro(slot); // CODE_03FB36
    }
    WriteRam(static_cast<uint16_t>(0x0047 + slot), 0x02);
    return true;
}

// CODE_03FB36: the hammer the preview's Hammer Bro holds up.
void Game::DrawHammerAbovePreviewBro(uint8_t slot) {
    const uint32_t oam = kOAMBuffer + 0x20 * 4;
    bus_.Write8(oam + 1,
                static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot)) - 0x0A));
    bus_.Write8(oam + 0, static_cast<uint8_t>(ReadRam(0x03AE) + 0x03));
    bus_.Write8(oam + 3, 0x2A);
    bus_.Write8(oam + 2, 0x44);
    bus_.Write8(kOAMTileSizeBuffer + 0x20 * 4, 0x02);
}

void Game::LoadLevelPreviewGraphics() {
    // CODE_0492E7 (line 21065): upload the level's tileset, clear the
    // tilemaps, build the preview screen's stripes into the $1A02 table
    // (black box, sky fill, the level-type image, extras), build the
    // palette, and set the layer/IRQ mirrors for the preview.
    if (unknownRAM0E1A_ != 0) {
        unknownRAM0E1A_ = 0;
    }
    musicCh1_ = kLevelMusic_MusicFade;
    uint8_t tileset = bus_.Read8(kROM_PreviewImageTilesets + levelPreviewImageToUse_); // CODE_0492C6+1,y with Y = $0E21-1
    unknownRAM0099_ = static_cast<uint8_t>(tileset & 0x1F);
    unknownRAM0E23_ = static_cast<uint8_t>(tileset & 0xE0);
    unknownRAM0774_ = 0x01;
    unknownRAM0ED6_ = 0x01;
    UploadTilesetGraphics();
    unknownRAM0EC9_ = 0;
    unknownRAM0EF0_ = 0;
    unknownRAM0ECA_ = 0;
    unknownRAM130F_[0] = 0;
    unknownRAM0EDF_ = 0;
    unknownRAM0ECE_ = static_cast<uint16_t>((unknownRAM0ECE_ + 1) & 0x00FF); // INC.w $0ECE (8-bit); STZ $0ECF
    unknownRAM0ED1_ = 0;
    unknownRAM0B9A_ = 0;
    unknownRAM1680_ = 0;
    unknownRAM1681_ = 0;
    enableLayer3BGFlag_ = 0;
    ClearTilemapsForPreview();
    unknownRAM0EC3_ = currentCharacter_;
    BufferScoreStripeForCharacter(); // LDA.l DATA_03BD32,x; JSL CODE_039CFE
    uint16_t y = StripeIndex();
    // (The PAL/JP-only $16F6 patch is skipped in the USA build.)
    if (twoPlayerGameFlag_ != 0 && !(otherPlayersLifeCount_ & 0x80)) {
        BufferWorldNumberStripe(y, RandoShownWorld(0), RandoShownLevel(0), hardModeActiveFlag_);
    }
    // CODE_0493B4
    stripeImageToUpload_ = 0x06;
    unknownRAM0ECB_ = 0;
    unknownRAM130F_[1] = 0; // STZ.w $1310 (16-bit)
    unknownRAM130F_[2] = 0;
    unknownRAM130F_[3] = 0; // STZ.w $1312
    unknownRAM130F_[4] = 0;
    y = bus_.Read16(kLevelColumnStripeBuffer);
    for (uint32_t i = 0; i < 12; ++i) {
        bus_.Write16(kLevelColumnStripeBuffer + 2 + y + i * 2, kPreviewBoxStripeWords[i]);
    }
    y = static_cast<uint16_t>(y + 0x18);
    // Each copy runs through its $FFFF terminator (INC/BNE on the word),
    // and the next one overwrites that terminator.
    auto copyStripeWords = [&](uint32_t source) {
        for (;;) {
            uint16_t word = bus_.Read16(source);
            bus_.Write16(kLevelColumnStripeBuffer + 2 + y, word);
            source += 2;
            y = static_cast<uint16_t>(y + 2);
            if (word == 0xFFFF) {
                break;
            }
        }
    };
    copyStripeWords(kROM_PreviewImages_FillInSky);
    y = static_cast<uint16_t>(y - 2);
    uint16_t imageOffset = bus_.Read16(kROM_PreviewImageOffsets + static_cast<uint32_t>((levelPreviewImageToUse_ - 1) & 0xFF) * 2);
    copyStripeWords(kROM_PreviewImages_Main + imageOffset);
    if (unknownRAM0E22_ == 0x11) {
        y = static_cast<uint16_t>(y - 2);
        copyStripeWords(kROM_PreviewExtra_04AD6F);
    }
    if ((unknownRAM0E22_ & 0xF0) != 0 && unknownRAM0E22_ != 0x16) {
        y = static_cast<uint16_t>(y - 2);
        copyStripeWords(kROM_PreviewExtra_04AD9B);
    }
    // CODE_049483
    bus_.Write16(kLevelColumnStripeBuffer, y);
    BuildLevelPalette();
    --unknownRAM073C_; // undoes CODE_0495E2's INC: the caller advances the sub-state
    updateEntirePaletteFlag_ = 0x01;
    bus_.Write16(kPaletteMirror, 0x0000);
    uint8_t savedPowerUp = playerCurrentPowerUp_; // -> RAM_SMB1_Global_ScratchRAMEB
    playerCurrentPowerUp_ = 0x01;
    unknownRAM0744_ = (unknownRAM0E22_ & 0xF0) ? 0x04 : 0x00;
    if (unknownRAM0E22_ == 0x02) {
        unknownRAM0744_ = 0x03;
    }
    SetLevelPalette(); // CODE_049A88
    --updateEntirePaletteFlag_;
    playerCurrentPowerUp_ = savedPowerUp;
    unknownRAM0E22_ = 0;
    mainScreenLayersMirror_ = 0x17;
    stripeImageToUpload_ = 0x06;
    unknownRAM0E20_ = 0;
    irqEnableFlag_ = 0;
    layer2YPosLo_ = 0;
    layer2YPosHi_ = 0;
    bus_.Write8(0x2110, 0x00);
    bus_.Write8(0x2110, 0x00);
}

// ---------------------------------------------------------------------------
// Screen setup for the level: CODE_04956B (line 21380).
// ---------------------------------------------------------------------------

void Game::PrimeLayer2() {
    // CODE_0494EA: restore the scroll position CODE_03F98F parked, then
    // generate the Layer 2 map and queue its first columns.
    if (unknownRAM009B_ != 0) {
        unknownRAM009B_ = 0;
        unknownRAM071C_ = unknownRAM009C_;
        layer1XPosLo_ = unknownRAM009C_;
        layer1XPosHi_ = unknownRAM009D_;
        uint16_t position = static_cast<uint16_t>((unknownRAM009C_ | (unknownRAM009D_ << 8)) >> 1);
        layer2XPosLo_ = static_cast<uint8_t>(position & 0xFF);
        layer2XPosHi_ = static_cast<uint8_t>(position >> 8);
        position = static_cast<uint16_t>(position >> 1);
        layer3XPosLo_ = static_cast<uint8_t>(position & 0xFF);
        layer3XPosHi_ = static_cast<uint8_t>(position >> 8);
        unknownRAM0ED7_ = position;
    }
    // CODE_049513
    unknownRAM0EF6_ = static_cast<uint8_t>(layer2XPosHi_ & 0x01);
    unknownRAM0EFC_ = 0;
    unknownRAM0EF8_ = 0;
    GenerateLayer2Map();       // CODE_058000
    ResetLayer2ColumnQueue();  // CODE_049B96
    for (int i = 0; i < 6; ++i) {
        EmitLayer2Columns();   // CODE_049BBC
    }
    if (unknownRAM00BA_ == 0x03) {
        return; // castles: two screens of columns are enough
    }
    for (int i = 0; i < 4; ++i) {
        EmitLayer2Columns();
    }
    if (unknownRAM0ED1_ != 0) {
        for (int i = 0; i < 6; ++i) {
            EmitLayer2Columns();
        }
    }
}

void Game::InitializeLevelScreen() {
    // CODE_04956B: Layer 2, then the layer/colour-math/IRQ mirrors by
    // level type (water levels drive BG2's X from a $7F2000 HDMA table),
    // then the palette build, which ends with UpdateEntirePaletteFlag = 1
    // and INC $073C.
    PrimeLayer2();
    layer2YPosLo_ = 0;
    layer2YPosHi_ = 0;
    uint8_t mainLayers;
    uint8_t subLayers;
    if (currentLevelType_ == 0) {
        // CODE_049594: HDMA channel 2 on BG2HOFS ($210F), parameters $42 =
        // indirect + transfer mode 2 (one register, written twice: low
        // then high byte), its pointers into the $7F2000 Layer 2 tables.
        bus_.Write8(0x4320, 0x42);
        bus_.Write8(0x4321, 0x0F);
        bus_.Write8(0x4322, static_cast<uint8_t>(kROM_UnderwaterLayer2HDMATable & 0xFF));
        bus_.Write8(0x4323, static_cast<uint8_t>((kROM_UnderwaterLayer2HDMATable >> 8) & 0xFF));
        bus_.Write8(0x4324, static_cast<uint8_t>(kROM_UnderwaterLayer2HDMATable >> 16));
        bus_.Write8(0x4327, 0x7F);
        // The STZ here is in 8-bit mode, so only $0EEC's low byte is
        // cleared; $0EED keeps whatever the RAM wipe left it.
        unknownRAM0EEC_ = static_cast<uint16_t>(unknownRAM0EEC_ & 0xFF00);
        unknownRAM0EF3_ = 0;
        hdmaEnableMirror_ |= 0x04;
        subLayers = 0x00;
        mainLayers = 0x17;
    } else {
        if (currentLevelType_ == 0x01 && unknownRAM00DB_ != 0x0A) {
            layer2YPosLo_ = 0xF8;
        }
        // CODE_04958B
        colorMathInitialSettingsMirror_ = 0x06;
        subLayers = 0x06; // (A still holds the $06)
        mainLayers = 0x11;
    }
    // CODE_0495C0
    mainScreenLayersMirror_ = mainLayers;
    subScreenLayersMirror_ = subLayers;
    unknownRAM0ED9_ &= 0xFF00; // STZ.w $0ED9 in 8-bit mode
    scanlineToTriggerIRQ_ = 0x1F;
    if (unknownRAM0ED1_ != 0) {
        scanlineToTriggerIRQ_ = 0xAF;
        irqEnableFlag_ = 0x02;
    }
    BuildLevelPalette(); // CODE_0495E2
}

void Game::BuildLevelPalette() {
    // CODE_0495E2 (line 21407): 15 palette rows from the colour pool via
    // the area's 16 slot indices (each slot gives 8 colours for the row's
    // first half and 8 for its second), Luigi's bonus-room row, the Layer
    // 3 position bookkeeping, the tile-behaviour map, and the cloud rows.
    if (unknownRAM0E65_ != 0) {
        unknownRAM00DB_ = unknownRAM0E65_;
        unknownRAM0E65_ = 0;
    } else if (unknownRAM00DB_ == 0x0C) {
        // Area $0C (the 2-2/7-2 pipe intro) borrows 1-1's or 4-1's palette.
        unknownRAM0E65_ = unknownRAM00DB_;
        if (currentWorld_ == 0 || currentWorld_ == 0x03) {
            unknownRAM00DB_ = 0x19; // CODE_049606
        } else {
            unknownRAM00DB_ = 0x01;
        }
    }
    // CODE_04960A
    uint32_t slotIndex = static_cast<uint32_t>(unknownRAM00DB_) << 4; // $06
    uint32_t x = 0;                                                    // $02
    do { // CODE_04961A
        uint8_t slot = bus_.Read8(kROM_LevelPaletteIndexes + slotIndex);
        ++slotIndex;
        uint32_t poolOffset = bus_.Read16(kROM_PaletteOffsetTable + slot * 2);
        for (uint32_t i = 0; i < 8; ++i) { // CODE_049632
            bus_.Write16(kPaletteMirror + x + i * 2, bus_.Read16(kROM_PaletteColorPool + poolOffset + i * 2));
            bus_.Write16(kPaletteMirror + 0x10 + x + i * 2, bus_.Read16(kROM_PaletteColorPool + poolOffset + 0x10 + i * 2));
        }
        for (uint32_t k = 0; k < 0x20; ++k) paletteSource_[x + k] = kROM_PaletteColorPool + poolOffset + k; // not in the cartridge
        x += 0x20; // 16 bytes written, then +$10
    } while (x != 0x01E0);
    if (unknownRAM02F8_ != 0 && currentCharacter_ != 0) {
        for (uint32_t i = 0; i < 16; ++i) { // CODE_049668
            bus_.Write16(kPaletteMirror + 0xE0 + i * 2, kLuigiBonusRoomPalette[i]);
        }
        for (uint32_t k = 0; k < 0x20; ++k) paletteSource_[0xE0 + k] = 0; // (the port's table, not the ROM's)
    }
    // CODE_049699: Layer 3 starts at a quarter of the Layer 1 position;
    // $0ED9 = the cloud tilemap offset for it (world-dependent).
    uint16_t layer3 = static_cast<uint16_t>(scratch0042_ >> 2);
    layer3XPosLo_ = static_cast<uint8_t>(layer3 & 0xFF);
    layer3XPosHi_ = static_cast<uint8_t>(layer3 >> 8);
    uint16_t screens = static_cast<uint16_t>(layer3 >> 8); // AND #$FF00; XBA
    uint16_t worldTerm = static_cast<uint16_t>(currentWorld_ << 1);
    if (worldTerm >= 0x000C) {
        worldTerm = 0;
    }
    screens = static_cast<uint16_t>(screens + worldTerm);
    unknownRAM0ED9_ = 0;
    while (screens != 0) { // CODE_0496BD
        unknownRAM0ED9_ = static_cast<uint16_t>(unknownRAM0ED9_ + 0x00E0);
        --screens;
    }
    unknownRAM0ED9_ = static_cast<uint16_t>(unknownRAM0ED9_ + ((layer3XPosLo_ & 0xF0) >> 4));
    if (unknownRAM0ED9_ >= 0x0A80) {
        unknownRAM0ED9_ = 0;
    }
    // CODE_0496E8
    ExpandTileBehaviorMap();
    if (enableLayer3BGFlag_ != 0) {
        BufferLayer3CloudRows(); // CODE_048C85 + 19 x CODE_048B49 -- M4
    }
    // CODE_04971B
    updateEntirePaletteFlag_ = 0x01;
    ++unknownRAM073C_;
}

void Game::BufferLayer3CloudRows() {
    // CODE_0496E8's tail: 19 column pairs of the cloud layer from the
    // current Layer 3 position ($F3 = high byte, $F4 = low byte), the
    // page flipping when the column byte passes $A0.
    scratchF3_ = (scratchF3_ & 0xFF0000u) | layer3XPosHi_ | (static_cast<uint32_t>(layer3XPosLo_) << 8);
    Layer3ColumnVRAMAddress(); // CODE_048C85
    uint8_t f5 = 0x13;
    do { // CODE_049703
        BufferLayer3TilemapBody(); // CODE_048B49
        uint8_t f4 = static_cast<uint8_t>((scratchF3_ >> 8) & 0xFF);
        if (f4 >= 0xA0) {
            uint8_t f3 = static_cast<uint8_t>((scratchF3_ & 0xFF) ^ 0x04);
            scratchF3_ = (scratchF3_ & 0xFF0000u) | f3 | (0x80u << 8);
        }
        --f5;
    } while (f5 != 0);
}

void Game::ExpandTileBehaviorMap() {
    // CODE_04973C (line 21617): clear $7F3000-$7F3AFF, then expand
    // DATA_04B683's {position, behaviour} words into it: the low byte is
    // column | row << 4, the high byte's bits 0-5 the behaviour, bit 6
    // "fill down to row $D", bit 7 "next screen (+$E0)".
    for (uint32_t i = 0; i < 0x0B00; ++i) {
        bus_.Write8(0x7F3000 + i, 0x00);
    }
    uint32_t base = 0x7F3000; // $F3-$F5
    uint32_t x = 0;           // $F8
    for (;;) { // CODE_04977D
        uint16_t word = bus_.Read16(kROM_TileBehaviorMap + x);
        if (word == 0xFFFF) {
            break;
        }
        if (word & 0x8000) {
            base += 0x00E0;
        }
        uint16_t y = static_cast<uint16_t>(word & 0x00FF);
        uint8_t fillDown = static_cast<uint8_t>((word >> 14) & 0x01); // $F6
        uint8_t behaviour = static_cast<uint8_t>((word >> 8) & 0x3F);  // $F7
        for (;;) { // CODE_0497AB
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
// Back-area colour, fixed colour and player palettes: CODE_049A88 (line 21762).
// ---------------------------------------------------------------------------

bool Game::SetLevelPaletteIfNotPending() {
    // CODE_049A7D: nothing while a palette change is pending ($0E22).
    if (unknownRAM0E22_ != 0) {
        return false;
    }
    // CODE_049A85: INC $073C, then CODE_049A88 (the caller does the INC).
    SetLevelPalette();
    return true;
}

void Game::SetLevelPalette() {
    // CODE_049A88: colour 0 comes from DATA_0499ED by $0744 (or the area
    // class), bonus rooms use $522A; it is split into the three fixed-
    // colour register bytes, and colour 0 itself is left black. Then the
    // player's palette rows ($F0/$F8) unless auto-updates are off.
    uint8_t which = unknownRAM0744_ != 0 ? unknownRAM0744_ : unknownRAM00BA_;
    uint16_t color;
    if (unknownRAM0743_ != 0 && !(unknownRAM0744_ & 0x04) && !(playerCurrentLifeCount_ & 0x80)) {
        color = 0x522A;
    } else {
        color = bus_.Read16(kROM_BackAreaColors + static_cast<uint32_t>(which) * 2);
    }
    bus_.Write16(kPaletteMirror, color);
    fixedColorDataMirror_[0] = static_cast<uint8_t>((color & 0x001F) + 0x20);
    fixedColorDataMirror_[1] = static_cast<uint8_t>(((color >> 5) & 0x1F) + 0x40);
    fixedColorDataMirror_[2] = static_cast<uint8_t>(((color >> 10) & 0x1F) + 0x80);
    bus_.Write16(kPaletteMirror, 0x0000);
    // CODE_049AF9
    if (disableAutoPaletteUpdate_ != 0) {
        return;
    }
    uint32_t y = currentCharacter_ != 0 ? 0x20 : 0x00;
    if (playerCurrentPowerUp_ == 0x02) {
        y += 0x40;
    }
    for (uint32_t i = 0; i < 8; ++i) { // CODE_049B19
        bus_.Write16(kPaletteMirror + 0x1E0 + i * 2, bus_.Read16(kROM_PlayerPalettes + y + i * 2));
        bus_.Write16(kPaletteMirror + 0x1F0 + i * 2, bus_.Read16(kROM_PlayerPalettes + y + 0x10 + i * 2));
    }
    ++updateEntirePaletteFlag_;
}

// ---------------------------------------------------------------------------
// The sky gradient: SMB1_InitializeGradientHDMA (line 19188).
// ---------------------------------------------------------------------------

void Game::InitializeGradientHDMA(uint8_t index) {
    // $FF = none. Otherwise copy the R/G/B scanline tables and colour
    // bytes for `index` into $1520../$1400.. and arm HDMA channels 5-7 on
    // $2132 in indirect mode; index 2 (underwater) also runs the window
    // curve on channel 4 and sets up the colour-math window.
    bus_.Write8(0x420C, 0x00);
    hdmaEnableMirror_ = 0;
    mainScreenWindowMaskMirror_ = 0;
    subScreenWindowMaskMirror_ = 0;
    bg1And2WindowMaskSettingsMirror_ = 0;
    bg3And4WindowMaskSettingsMirror_ = 0;
    objectAndColorWindowSettingsMirror_ = 0;
    colorMathInitialSettingsMirror_ = 0;
    colorMathSelectAndEnableMirror_ = 0x20;
    if (index == 0xFF) {
        return;
    }
    // CODE_048280
    uint32_t y = static_cast<uint32_t>(index & 0x03);
    uint16_t length = kGradientScanlineTableLengths[y];
    uint16_t x = kGradientScanlineTableOffsets[y];
    for (uint16_t i = 0; i < length; ++i) { // CODE_048292
        for (int c = 0; c < 3; ++c) {
            bus_.Write8(static_cast<uint32_t>(kRAM_GradientScanlineTables[c] + i), bus_.Read8(kROM_GradientScanlineTables[c] + x));
        }
        ++x;
    }
    length = kGradientColorTableLengths[y];
    x = kGradientColorTableOffsets[y];
    for (uint16_t i = 0; i < length; ++i) { // CODE_0482B5
        for (int c = 0; c < 3; ++c) {
            bus_.Write8(static_cast<uint32_t>(kRAM_GradientColorData[c] + i), bus_.Read8(kROM_GradientColorTables[c] + x));
        }
        ++x;
    }
    for (int c = 0; c < 3; ++c) {
        uint32_t channel = 0x4350 + static_cast<uint32_t>(c) * 0x10;
        bus_.Write8(channel + 0, 0x40); // indirect, mode 0
        bus_.Write8(channel + 1, 0x32); // COLDATA
        bus_.Write8(channel + 2, static_cast<uint8_t>(kRAM_GradientScanlineTables[c] & 0xFF));
        bus_.Write8(channel + 3, static_cast<uint8_t>(kRAM_GradientScanlineTables[c] >> 8));
        bus_.Write8(channel + 4, 0x00);
        bus_.Write8(channel + 7, 0x00);
    }
    bus_.Write8(0x0015E0, 0x01);
    if (index == 0x02) {
        bus_.Write8(0x4340, 0x41); // indirect, mode 1
        // $2128/$2129 (WH2/WH3 -- window TWO's edges), not $2126/$2127.
        // The ROM writes !REGISTER_Window2LeftPositionDesignation here, and
        // it has to: the colour window is enabled on window 2 only
        // (ObjectAndColorWindowSettingsMirror = $80 = bit 7, "colour
        // window 2 enable"). Animating window 1 instead leaves window 2's
        // edges at 0/0, so the colour window is empty, and CGWSEL = $10
        // ("prevent colour math OUTSIDE the colour window") then suppresses
        // the gradient over the whole screen -- a water level renders with
        // a flat black background instead of the black-to-blue ramp.
        bus_.Write8(0x4341, 0x28); // WH2/WH3
        bus_.Write8(0x4342, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable & 0xFF));
        bus_.Write8(0x4343, static_cast<uint8_t>((kROM_UnderwaterWindowHDMATable >> 8) & 0xFF));
        bus_.Write8(0x4344, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable >> 16));
        bus_.Write8(0x4347, static_cast<uint8_t>(kROM_UnderwaterWindowHDMATable >> 16));
        mainScreenWindowMaskMirror_ = 0x17;
        subScreenWindowMaskMirror_ = 0;
        bg1And2WindowMaskSettingsMirror_ = 0;
        bg3And4WindowMaskSettingsMirror_ = 0;
        objectAndColorWindowSettingsMirror_ = 0x80;
        colorMathInitialSettingsMirror_ = 0x10;
        colorMathSelectAndEnableMirror_ = 0x33;
        hdmaEnableMirror_ = 0xF0;
        bus_.Write16(kPaletteMirror, 0x0000);
        ++updateEntirePaletteFlag_;
        return;
    }
    // CODE_048357
    hdmaEnableMirror_ = 0xE0;
}

// ---------------------------------------------------------------------------
// SMB1_SetLevelMusic (line 31181).
// ---------------------------------------------------------------------------

void Game::SetLevelMusic() {
    if (gameMode_ == 0) {
        return;
    }
    uint8_t y;
    bool useClass = true;
    if (triggeredScreenExitFlag_ != 0x02) {
        if (levelEntrancePositionIndex_ == 0x06 || levelEntrancePositionIndex_ == 0x07) {
            y = 0x05; // entering through a pipe: the pipe cutscene tune
            useClass = false;
        }
    }
    if (useClass) { // CODE_05C91C
        y = unknownRAM00BA_;
        if (unknownRAM0743_ != 0) {
            y = 0x04;
        }
    }
    // CODE_05C925
    uint8_t a = playerCurrentState_;
    if (playerCurrentState_ != 0x04 && playerCurrentState_ != 0x05) {
        a = (unknownRAM00DB_ == 0x1B) ? kLevelMusic_BonusRoom : kLevelMusicPerAreaClass[y < 6 ? y : 0];
        if (unknownRAM0EDF_ == 0) {
            musicCh1_ = a;
            if (options_.areaMusic) {
                // Not in the cartridge: a pack's music for the area's own song
                // (not the pipe cutscene's), before the port write sends it.
                const auto r = useClass ? options_.areaMusic({sublevelIDAndTileset_, currentWorld_, currentLevel_,
                                                              hardModeActiveFlag_ != 0, QueryPackLevel()})
                                        : std::nullopt;
                apu_.SongProvider().SetReplacements(r ? std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement>{{a, *r}}
                                                      : std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement>{});
            }
        }
    }
    // CODE_05C944
    if (unknownRAM00DB_ == 0x21) {
        unknownRAM0EDF_ = a;
    }
}

// ---------------------------------------------------------------------------
// CODE_0488BF (line 19909): the per-frame half of a water level's wobble.
// It walks one period of DATA_048949 eight words at a time, turning each
// into a BG2 X scroll for one scanline, and fills the $7F2000 indirect
// HDMA table DATA_049564 points at. Thirty-two scanlines are generated
// and then copied seven times, so the wave repeats every 32 lines and
// the phase advances four table entries a frame.
// ---------------------------------------------------------------------------

void Game::UpdateUnderwaterWaveTable() {
    const uint16_t layer2X =
        static_cast<uint16_t>(layer2XPosLo_ | (layer2XPosHi_ << 8));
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
        if (amount >= 0x0080) {
            amount |= 0xFF00;
        }
        amount = static_cast<uint16_t>(amount + layer2X + 0x0008);
        bus_.Write8(kLayer2TilemapQueue + entry, static_cast<uint8_t>(amount & 0xFF));
        bus_.Write8(kLayer2TilemapQueue + entry + 1, static_cast<uint8_t>(amount >> 8));
        phase = static_cast<uint16_t>((phase + 0x0010) & 0x01FF);
    }
    unknownRAM0EEC_ = static_cast<uint16_t>((unknownRAM0EEC_ + 0x0004) & 0x01FF);

    // CODE_048929: the same 32 entries for all 240 scanlines.
    for (uint32_t copy = 0x40; copy < 0x200; copy += 0x40) {
        for (uint32_t entry = 0; entry < 0x40; ++entry) {
            bus_.Write8(kLayer2TilemapQueue + copy + entry,
                        bus_.Read8(kLayer2TilemapQueue + entry));
        }
    }
}

// ---------------------------------------------------------------------------
// The two preview-screen sprites that do not go through the draw engine:
// world 8-4's firework burst (CODE_03FA6E) and the Lakitu that hovers
// over 4-1's Spiny (SMB1_DrawLakituAboveSpinyInLevelPreview).
// ---------------------------------------------------------------------------

// DATA_03FA11 ($03FA11, verified byte-exact against rom/): the three
// two-tile rows Lakitu's cloud and body are drawn from.
namespace {
constexpr uint8_t kPreviewLakituTiles[6] = {0xB9, 0xB8, 0xBB, 0xBA, 0xBC, 0xBC};
} // namespace

// CODE_03FA6E (line 18055): six tiles of firework plus the two-tile
// "x5" style pair at a fixed spot. Both the screen X and Y scratch are
// moved up and left first, and the routine leaves them there.
void Game::DrawFireworksInPreview(uint8_t slot) {
    const uint8_t spriteY =
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 0x08);
    WriteRam(static_cast<uint16_t>(kTblScreenY + 0x01), spriteY);
    const uint8_t spriteX =
        static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x01)) - 0x10);
    WriteRam(static_cast<uint16_t>(kTblScreenXLo + 0x01), spriteX);

    const uint32_t oam = kOAMBuffer + 0x40 * 4 + 0x90;
    const uint32_t size = kOAMTileSizeBuffer + 0x90;
    const uint8_t middleX = static_cast<uint8_t>(spriteX + 0x08);
    const uint8_t rightX = static_cast<uint8_t>(middleX + 0x08);
    bus_.Write8(oam + 0 * 4, spriteX);   // [$40]
    bus_.Write8(oam + 2 * 4, spriteX);   // [$42]
    bus_.Write8(oam + 4 * 4, middleX);   // [$44]
    bus_.Write8(oam + 1 * 4, rightX);    // [$41]
    bus_.Write8(oam + 3 * 4, rightX);    // [$43]
    bus_.Write8(oam + 5 * 4, rightX);    // [$45]

    const uint8_t lowerY = static_cast<uint8_t>(spriteY + 0x10);
    const uint8_t upperY = static_cast<uint8_t>(lowerY - 0x18);
    bus_.Write8(oam + 0 * 4 + 1, spriteY);
    bus_.Write8(oam + 1 * 4 + 1, spriteY);
    bus_.Write8(oam + 2 * 4 + 1, lowerY);
    bus_.Write8(oam + 3 * 4 + 1, lowerY);
    bus_.Write8(oam + 4 * 4 + 1, upperY);
    bus_.Write8(oam + 5 * 4 + 1, upperY);

    // The two zeroed size slots are [$04]/[$05], not [$44]/[$45]: the
    // original indexes the tile-size buffer with the wrong pair here and
    // leaves the two upper tiles at whatever size they had.
    bus_.Write8(size + 0x04 * 4, 0x00);
    bus_.Write8(size + 0x05 * 4, 0x00);
    for (uint32_t n = 0; n < 4; ++n) {
        bus_.Write8(size + (0x40 + n) * 4, 0x02);
    }
    for (uint32_t n = 0; n < 6; ++n) {
        bus_.Write8(oam + n * 4 + 3, 0x61);
    }
    bus_.Write8(oam + 4 * 4 + 2, 0xC5);
    bus_.Write8(oam + 5 * 4 + 2, 0xC4);
    bus_.Write8(oam + 0 * 4 + 2, 0xEE);
    bus_.Write8(oam + 1 * 4 + 2, 0xC0);
    bus_.Write8(oam + 2 * 4 + 2, 0xE2);
    bus_.Write8(oam + 3 * 4 + 2, 0xE0);

    // The fixed pair at [$7C]/[$7D], written without the Y index.
    const uint32_t fixed = kOAMBuffer + 0x7C * 4;
    bus_.Write8(fixed + 0 * 4, 0x70);
    bus_.Write8(fixed + 1 * 4, 0x78);
    bus_.Write8(fixed + 0 * 4 + 1, 0x98);
    bus_.Write8(fixed + 1 * 4 + 1, 0x98);
    bus_.Write8(fixed + 0 * 4 + 2, 0x86);
    bus_.Write8(fixed + 1 * 4 + 2, 0x87);
    bus_.Write8(fixed + 0 * 4 + 3, 0x21);
    bus_.Write8(fixed + 1 * 4 + 3, 0x21);
    bus_.Write8(kOAMTileSizeBuffer + 0x7C * 4, 0x02);
    bus_.Write8(kOAMTileSizeBuffer + 0x7D * 4, 0x02);
}

// SMB1_DrawLakituAboveSpinyInLevelPreview (line 18004): three rows of
// two tiles stacked upward from $28 pixels above the Spiny, walking the
// $64/$65 OAM pair eight bytes at a time.
void Game::DrawLakituAboveSpinyInPreview(uint8_t slot) {
    uint8_t rowY = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 0x28);
    SlotWrite(kRAM_NorSpr_YPosLo, slot, rowY);
    scratchE2_ = static_cast<uint16_t>(scratchE2_ & 0x00FF); // STZ $E3

    const uint8_t spriteX = ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x01));
    for (uint32_t row = 0; row < 3; ++row) {
        const uint32_t oam = kOAMBuffer + 0x64 * 4 + row * 8;
        bus_.Write8(oam + 0, spriteX);
        bus_.Write8(oam + 4, static_cast<uint8_t>(spriteX + 0x08));
        bus_.Write8(oam + 1, rowY);
        bus_.Write8(oam + 5, rowY);
        rowY = static_cast<uint8_t>(rowY + 0x08);
        SlotWrite(kRAM_NorSpr_YPosLo, slot, rowY);
        bus_.Write8(oam + 3, 0x2A);
        bus_.Write8(oam + 7, 0x2A);
        const uint8_t tile = static_cast<uint8_t>(scratchE2_ >> 8);
        bus_.Write8(oam + 2, kPreviewLakituTiles[tile]);
        bus_.Write8(oam + 6, kPreviewLakituTiles[tile + 1]);
        scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0200);
    }
}

// ---------------------------------------------------------------------------
// SMB1_HandlePaletteAnimations ($05E410), reached every frame through
// SMB1_CheckIfBowserTouchedLava. Three things live here: the coin and
// brick cycle every eight frames, a per-area-class animation (the
// bonus room's flashing, the cave's rolling gradient, 8-4's thunder)
// and, every four frames, the question-block cycle.
//
// The tables are in bank $05's -$51 region, so DATA_05E330 is at
// $05E2DF; all six were byte-checked against rom/ before transcription.
// ---------------------------------------------------------------------------

namespace {

// DATA_05E330 / DATA_05E348 / DATA_05E360 / DATA_05E378: three colours
// per step, three steps. DATA_05E330 is the coin's entries $13-$15,
// DATA_05E348 its $16-$18 and DATA_05E378 its $05-$07 (kCoinPalette,
// kCoinPaletteB and kCoinPaletteC); DATA_05E360 is the question block's.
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
// DATA_05E390: the cave's rolling gradient, eight steps of eight words
// (the disassembly notes the last four bytes of each row are unused).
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
// DATA_05E528-DATA_05E568: the bonus room's five cycling colours.
constexpr uint16_t kBonusRoomPalette[5][8] = {
    {0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230},
    {0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF},
    {0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38},
    {0x69C9, 0x6187, 0x5945, 0x5103, 0x69C9, 0x69C9, 0x69C9, 0x5946},
    {0x7230, 0x7FBF, 0x7F38, 0x76B4, 0x7230, 0x7FBF, 0x7F38, 0x76B4},
};
// DATA_05E578 / DATA_05E5B8: 8-4's sky, and the two colours the flash
// leaves behind it.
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

constexpr uint16_t kRAM_PaletteAnimationFrameCounter = 0x0E74;
constexpr uint16_t kRAM_CoinPaletteAnimationFrameCounter = 0x0E75;
constexpr uint16_t kRAM_QuestionBlockPaletteFrameCounter = 0x0E76;
constexpr uint16_t kRAM_ThunderActive = 0x0EB7;   // $0EB7
constexpr uint16_t kRAM_ThunderRed = 0x0EB8;      // $0EB8/$0EB9/$0EBA: the flash, fading two a frame
constexpr uint16_t kRAM_ThunderGreen = 0x0EB9;
constexpr uint16_t kRAM_ThunderBlue = 0x0EBA;

} // namespace

void Game::HandlePaletteAnimations() {
    const uint8_t counter = static_cast<uint8_t>(ReadRam(kRAM_PaletteAnimationFrameCounter) + 1);
    WriteRam(kRAM_PaletteAnimationFrameCounter, counter);
    if ((counter & 0x07) == 0) {
        // CODE_05E41D: the coin and brick colours, three steps.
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
        if (unknownRAM0E20_ == 0) {
            // CODE_05E46F: and then whichever animation this area has.
            // Areas $00 and $1B leave for CODE_05E4C7, which is the RTL
            // itself -- they skip the question block as well.
            const uint8_t area = unknownRAM00DB_;
            if (area == 0x00 || area == 0x1B) {
                return;
            }
            if (area == 0x21) {
                ThunderEffect(); // CODE_05E5D8
                return;
            }
            if (area == 0x09) {
                BonusRoomPaletteAnimation(); // CODE_05E4C9
                return;
            }
            if (area == 0x19 || area == 0x1A) {
                CavePaletteAnimation(); // CODE_05E4F6
                return;
            }
            updateEntirePaletteFlag_ = 0x01; // CODE_05E48D
        }
    }
    QuestionBlockPaletteAnimation(); // CODE_05E492
}

// CODE_05E492: the question block, every fourth frame, three steps.
void Game::QuestionBlockPaletteAnimation() {
    if ((ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x03) != 0) {
        return; // CODE_05E4C7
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

// CODE_05E4C9: the bonus room's five colours, stepping on bits 3-5 of
// the frame counter.
void Game::BonusRoomPaletteAnimation() {
    const uint32_t x = (ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x38) >> 2;
    static constexpr uint32_t kEntry[5] = {0x73, 0x74, 0x7D, 0x7E, 0x7F};
    for (uint32_t i = 0; i < 5; ++i) {
        bus_.Write16(kPaletteMirror + kEntry[i] * 2, kBonusRoomPalette[i][x / 2]);
    }
    updateEntirePaletteFlag_ = 0x01; // CODE_05E48D
    QuestionBlockPaletteAnimation();
}

// CODE_05E4F6: the cave's six-colour gradient rolling one step.
void Game::CavePaletteAnimation() {
    const uint32_t x = (ReadRam(kRAM_PaletteAnimationFrameCounter) & 0x38) * 2;
    for (uint32_t i = 0; i < 6; ++i) {
        bus_.Write16(kPaletteMirror + (0x73 + i) * 2, kCavePalette[(x / 2 + i) % 64]);
    }
    updateEntirePaletteFlag_ = 0x01;
    QuestionBlockPaletteAnimation();
}

// CODE_05E5D8: 8-4's storm. The sky cycles from DATA_05E578, and one in
// sixteen frames sets off a flash that fades back over ~8 frames.
void Game::ThunderEffect() {
    const uint8_t counter = ReadRam(kRAM_PaletteAnimationFrameCounter);
    const uint32_t x = counter & 0x38;
    const uint32_t y = x >> 1;
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write16(kPaletteMirror + (0x71 + i) * 2, kThunderSky[(x / 2 + i) % 32]);
    }
    bus_.Write16(kPaletteMirror + 0x7E * 2, kThunderPair[(y / 2) % 16]);
    bus_.Write16(kPaletteMirror + 0x7F * 2, kThunderPair[(y / 2 + 1) % 16]);

    // Peach and Toad standing there means the level is over, so the
    // storm stops.
    if (SlotRead(kRAM_NorSpr_SpriteID, 0x00) == kSpriteID_PeachAndToad) {
        updateEntirePaletteFlag_ = 0x01;
        QuestionBlockPaletteAnimation();
        return;
    }
    if (ReadRam(kRAM_ThunderActive) == 0) {
        if ((randomBytes_[1] & 0x0F) != 0) {
            updateEntirePaletteFlag_ = 0x01;
            QuestionBlockPaletteAnimation();
            return;
        }
        if (playerCurrentState_ == 0x08) {
            soundCh3_ = kSound0063_Thunder;
        }
        // CODE_05E625
        WriteRam(kRAM_ThunderRed, 0x11);
        WriteRam(kRAM_ThunderGreen, 0x1F);
        WriteRam(kRAM_ThunderBlue, 0x1F);
        WriteRam(kRAM_ThunderActive, static_cast<uint8_t>(ReadRam(kRAM_ThunderActive) + 1));
    } else {
        // CODE_05E637: red fades two a frame, green and blue four.
        WriteRam(kRAM_ThunderRed, static_cast<uint8_t>(ReadRam(kRAM_ThunderRed) - 2));
        WriteRam(kRAM_ThunderGreen, static_cast<uint8_t>(ReadRam(kRAM_ThunderGreen) - 4));
        WriteRam(kRAM_ThunderBlue, static_cast<uint8_t>(ReadRam(kRAM_ThunderBlue) - 4));
        if (ReadRam(kRAM_ThunderRed) == 0x03) {
            WriteRam(kRAM_ThunderActive, 0x00);
        }
    }
    // CODE_05E65F: the three components packed back into one BGR555
    // colour -- red << 10, green << 5, blue. The blue is ORed in as a
    // *word* ($0EBA/$0EBB) where the other two are masked to a byte
    // first; $0EBB is nothing else's, so it stays zero.
    const uint16_t red = static_cast<uint16_t>(ReadRam(kRAM_ThunderRed) << 10);
    const uint16_t green = static_cast<uint16_t>(ReadRam(kRAM_ThunderGreen) << 5);
    const uint16_t blue = static_cast<uint16_t>(
        ReadRam(kRAM_ThunderBlue) | (ReadRam(static_cast<uint16_t>(kRAM_ThunderBlue + 1)) << 8));
    const uint16_t flash = static_cast<uint16_t>(red | green | blue);
    scratch00E4_ = static_cast<uint8_t>(flash & 0xFF); // assembled in $E4/$E5
    scratch00E5_ = static_cast<uint8_t>(flash >> 8);
    bus_.Write16(kPaletteMirror + 0x71 * 2, flash);

    updateEntirePaletteFlag_ = 0x01; // CODE_05E682 -> CODE_05E48D
    QuestionBlockPaletteAnimation();
}

} // namespace Games::SMB1
