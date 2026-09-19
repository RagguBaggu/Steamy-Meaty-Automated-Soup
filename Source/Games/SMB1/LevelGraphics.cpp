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
    // [M1 decision 2] The ?-block / coin / water tiles at VRAM $1C00 are
    // animated per frame by SMB1_LevelTileAnimations (line 34792, M4:
    // frame (FrameCounter>>3)&7 = $800 bytes each, $600 uploaded through
    // the general-upload slot). Until that runs, put frame 0 up once so
    // the tiles aren't blank. Not in the original.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x1C00);
    RunDMA(0, 0x01, 0x18, kROM_GFX_AnimatedTiles, 0x0600);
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
    DrawPlayerTileRows(0xB8, 0xD0); // CODE_03FB7E with X = $B8, Y = $D0

    DrawPreviewSpriteRow(); // CODE_03F885
    PlayerState00_EnterLevelSetup(); // CODE_039FBD
}

// CODE_03F885 (line 17785): park every sprite OAM slot off screen, then
// walk the five preview sprites for this level.
void Game::DrawPreviewSpriteRow() {
    for (uint32_t y = 0; y < 0x100; ++y) {
        bus_.Write8(kOAMBuffer + 1 + y, 0xF0);
        bus_.Write8(kOAMBuffer + 0x101 + y, 0xF0);
    }
    InitializeLevelIntroPosition(); // CODE_03F98F; it leaves Y = image * 5

    const uint16_t row = static_cast<uint16_t>(levelPreviewImageToUse_ * 5);
    WriteRam(0x00E2, 0x30); // the running X the sprites are spaced along; $E2 only, not $E3
    for (uint8_t slot = 0; slot < 5; ++slot) {
        if (!SetUpPreviewSprite(slot, static_cast<uint16_t>(row + slot))) {
            continue;
        }
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) ==
            kSpriteID_FireworksGenerator) {
            DrawFireworksInPreview(slot); // CODE_03FA6E -- M3
            break;                        // CODE_03F8CD skips the dedup pass
        }
        DrawPreviewSprite(slot); // CODE_03EF1E -- M3
        // CODE_03F8B3: the preview draws every sprite at the small OAM size.
        const uint32_t oam = bus_.Read8(kSpriteOAMIndexTable + 0x01 + slot);
        for (uint32_t n = 0; n < 6; ++n) {
            bus_.Write8(kOAMTileSizeBuffer + (0x40 + n) * 4 + oam, 0x00);
        }
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + slot),
                 static_cast<uint8_t>(scratch0042_ >> 8)); // LDA $43
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot)) == kSpriteID_Spiny) {
            DrawLakituAboveSpinyInPreview(slot); // M3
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
        BufferWorldNumberStripe(y, currentWorld_, currentLevelNumberDisplay_, hardModeActiveFlag_);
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
        unknownRAM0EEC_ = 0;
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
        x += 0x20; // 16 bytes written, then +$10
    } while (x != 0x01E0);
    if (unknownRAM02F8_ != 0 && currentCharacter_ != 0) {
        for (uint32_t i = 0; i < 16; ++i) { // CODE_049668
            bus_.Write16(kPaletteMirror + 0xE0 + i * 2, kLuigiBonusRoomPalette[i]);
        }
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
        bus_.Write8(0x4341, 0x26); // WH0/WH1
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
        }
    }
    // CODE_05C944
    if (unknownRAM00DB_ == 0x21) {
        unknownRAM0EDF_ = a;
    }
}

} // namespace Games::SMB1
