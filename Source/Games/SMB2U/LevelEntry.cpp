// SMB2U's level-entry sequence (M2 Unit 4): what runs between character
// select and the first frame of play.
//
// CODE_118921 holds the level preview (the screen character select left
// up) for $80 frames or until a button, then fades out -- on a new level
// through CODE_12F4D0, whose fade steps clear the level buffer and which
// then decodes every sublevel's terrain (Unit 1) -- and uploads the global
// sprite graphics and the character's palette. CODE_1181A8, the loader,
// uploads the sublevel's graphics and decodes its objects (Units 1-2),
// streams the three layers in with NMI off (Units 3 and 5), and fades in;
// then the per-frame main loop runs -- CODE_1182CE on a horizontal level,
// CODE_1183F9 on a vertical one.
//
// Everything the main loop calls is M3 (the player and the sprites), and
// so are the three draws the fade-in makes each frame; they are stubs.
//
// Checked against the cartridge's own code like Units 1-3:
// oracle_level.run_entry runs CODE_118921 and CODE_1181A8 up to the main
// loop in cpu65816, with each VBlank wait released at once, and
// decode_sweep.py --entry compares WRAM and VRAM with Smb2uProbe
// --entry-sweep, which runs the port's with DebugInstantVBlank.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json.

#include "Games/SMB2U/Game.h"

#include <cstdlib>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11CBEE = 0x11CBEE; // HP by number of health upgrades
constexpr uint32_t kDATA_11BA9C = 0x11BA9C; // the four characters' palettes, $20 bytes each
constexpr uint32_t kDATA_11D098 = 0x11D098; // each level's first sublevel index
constexpr uint32_t kLevelsWithHDMAGradients = 0x11CF52; // SMB2U_LevelsWithHDMAGradients_Main

// CODE_138062's graphics: the listing's graphics are placeholder incbins,
// so these are the cartridge's own operands (ROM bytes at $138062).
constexpr uint32_t kGFX_Sprite_Global1 = 0x19E000;
constexpr uint32_t kGFX_Sprite_Global2 = 0x16C000; // also loads Sprite_StandardEnemies
constexpr uint32_t kGFX_Sprite_Albatoss = 0x179000;
constexpr uint32_t kGFX_FG_GlobalTiles1 = 0x18C000;
// Per-world pointer tables (SMB2U_Bank13BossGfxTables): word address by
// world*2, bank byte by world.
constexpr uint32_t kDATA_138000 = 0x138000, kDATA_13800E = 0x13800E; // sprites, VRAM $7400
constexpr uint32_t kDATA_138015 = 0x138015, kDATA_138023 = 0x138023; // sprites, VRAM $7800
constexpr uint32_t kDATA_138038 = 0x138038, kDATA_138046 = 0x138046; // foreground, VRAM $2000
constexpr uint32_t kDATA_13804D = 0x13804D, kDATA_13805B = 0x13805B; // foreground, VRAM $2C00

// SMB2U_BufferHDMAGradient's tables (manifest SMB2U_HDMAGradientTables).
constexpr uint32_t kDATA_14FAC8 = 0x14FAC8; // scanline-table offset by gradient
constexpr uint32_t kDATA_14FAD0 = 0x14FAD0; // colour-data offset
constexpr uint32_t kDATA_14FAD8 = 0x14FAD8; // scanline-table length
constexpr uint32_t kDATA_14FAE0 = 0x14FAE0; // colour-data length
constexpr uint32_t kRedChannelScanlinesAndPtrs = 0x14FB7E;
constexpr uint32_t kGreenChannelScanlinesAndPtrs = 0x14FBE0;
constexpr uint32_t kBlueChannelScanlinesAndPtrs = 0x14FC42;
constexpr uint32_t kRedChannelData = 0x14FCA4;
constexpr uint32_t kGreenChannelData = 0x14FCE4;
constexpr uint32_t kBlueChannelData = 0x14FD24;

} // namespace

// ===========================================================================
// CODE_118921: the preview's hold and exit
// ===========================================================================

void Game::LevelPreviewHoldAndExit_CODE_118921() {
    // CODE_118921 ($1188C5; line 1086).
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    LoadCheckpointHP_CODE_14E098();
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    if (level != R8(0x02E6)) {
        // A new level: the Layer 2 backgrounds now, the terrain in the fade.
        W8(0x02E6, level);
        Inc8(0x0768);
        DecodeLayer2Backgrounds_CODE_12FD9A();
    }
    // CODE_11893C: $80 frames, or until Start/B/A (the same test as
    // character select's CODE_118A57).
    W8(Ram::LevelPreview_WaitBeforeFadeOut, 0x80);
    for (;;) {
        // CODE_118941
        WaitForVBlank_Global(FBlank::Keep);
        W8(0x0712, static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) &
                                         ((Joy::Start >> 8) | Joy::A | (Joy::B >> 8))));
        if (static_cast<uint8_t>((R8(Ram::Global_ControllerPress2) & Joy::A) | R8(0x0712)) != 0) break;
        if (Dec8(Ram::LevelPreview_WaitBeforeFadeOut) & 0x80) break;
    }
    // CODE_11895A
    if (R8(0x0768) != 0) {
        FadeOutAndDecodeTerrain_CODE_12F4D0();
        W8(0x0768, 0x00);
    } else {
        FadeOut_CODE_118B2E(); // CODE_118968
    }
    // CODE_11896B
    WaitForVBlank_Global(FBlank::TurnOn);
    DisableNmi_CODE_1190FE();
    UploadSpriteGraphics_CODE_138062();
    W8(Ram::Global_MainScreenLayersMirror, 0x17);
    LoadCharacterPaletteAndData_CODE_12FA14();
    EnableNmi_CODE_11913B();
}

void Game::LoadCheckpointHP_CODE_14E098() {
    // SMB2U_LoadCheckpointInformation's CODE_14E098 entry ($14E098): the
    // HP for the number of health upgrades (PHB / PLB $11).
    W8(Ram::Player_CurrentHP, R8(kDATA_11CBEE + R8(Ram::Player_NumberOfHealthUpgrades)));
}

void Game::FadeOutAndDecodeTerrain_CODE_12F4D0() {
    // CODE_12F4D0 ($12F4D0; line 19262): fade out by 2 a frame; while the
    // brightness is still 9 or more, each step also clears a quarter of the
    // level buffer (CODE_12F240 picks the quarter from the brightness).
    // Then every sublevel's terrain. The SMAS (USA) build has no
    // TurnOnFBlank wait between the two (that arm is the other builds').
    W8(0x02B7, 0x00);
    do {
        WaitForVBlank_Global(FBlank::Keep);
        if (R8(Ram::Global_ScreenDisplayRegisteMirror) >= 0x09) ClearLevelBuffer_CODE_12F240();
        FadeOutStep_CODE_14D1B2();
    } while (R8(0x02B7) == 0);
    DecodeAllSublevels_CODE_12F4F1();
}

void Game::FadeOutStep_CODE_14D1B2() {
    // CODE_14D1B2 ($14D1B2): brightness - 2 (the force-blank bit dropped by
    // the AND); at the bottom, $02B7 is INCed and the brightness is 0.
    int a = (R8(Ram::Global_ScreenDisplayRegisteMirror) & 0x0F) - 2;
    if (a < 0) {
        Inc8(0x02B7);
        a = static_cast<int>(Hw::ScreenDisplayRegister_MinBrightness00);
    }
    W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(a));
}

void Game::FadeInStep_CODE_14D1C2() {
    // CODE_14D1C2 ($14D1C2): brightness + 2; at $10 or more, $02B7 is INCed
    // and the brightness is $0F.
    int a = R8(Ram::Global_ScreenDisplayRegisteMirror) + 2;
    if (a >= 0x10) {
        Inc8(0x02B7);
        a = static_cast<int>(Hw::ScreenDisplayRegister_MaxBrightness0F);
    }
    W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(a));
}

void Game::FadeOut_CODE_118B2E() {
    // CODE_118B2E ($118AD2; line 1308): fade out; leaving a vase (warp type
    // 2 and up) also empties the sprite slots; a V-count split that is on
    // (and not the $BE one) is parked at $FF.
    W8(0x02B7, 0x00);
    do {
        // CODE_118B31
        WaitForVBlank_Global(FBlank::Keep);
        FadeOutStep_CODE_14D1B2();
    } while (R8(0x02B7) == 0);
    const uint8_t warp = R8(Ram::Player_VaseWarpType);
    if (warp != 0 && warp != 0x01) ClearSpriteSlots_CODE_14E35A();
    // CODE_118B4B
    const uint8_t vcount = R8(Ram::Global_VCountTimerLo);
    if (vcount != 0 && vcount != 0xBE) W8(Ram::Global_VCountTimerLo, 0xFF);
}

void Game::FadeIn_CODE_118B5A() {
    // CODE_118B5A ($118AFE; line 1332): fade in from black. With $0D13 set
    // (the loader sets it around this call) each frame also draws the
    // health counter and runs the player's first frame (CODE_129B00); on
    // Y page 0, the Bob-omb door. All three are M3.
    W8(0x02B7, 0x00);
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x00);
    W8(0x04AE, 0x00);
    do {
        // CODE_118B62
        WaitForVBlank_Global(FBlank::Keep);
        FadeInStep_CODE_14D1C2();
        if (R8(0x0D13) != 0) { // CODE_118B7B
            DrawHealthCounter();
            Sprites_CODE_129B00();
        }
        if (R8(Ram::Player_YPosHi) == 0) DrawStationaryBobOmbDoor();
    } while (R8(0x02B7) == 0); // CODE_118B75
}

void Game::DisableNmi_CODE_1190FE() {
    // CODE_1190FE ($1190A2): the NMI mirror $30, NMI off.
    W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, 0x30);
    WriteNmiTimen(0x00);
}

void Game::EnableNmi_CODE_11913B() {
    // CODE_11913B ($1190DF): NMI and the joypad on.
    WriteNmiTimen(0x81);
}

void Game::UploadSpriteGraphics_CODE_138062() {
    // CODE_138062 ($138062; line 21023): the global sprite sets, this
    // world's two enemy sets, Albatoss, and the world's foreground sets
    // around the global tiles -- all by CODE_138AE7/CODE_138AC4 (the same
    // routine twice).
    UploadVram(kGFX_Sprite_Global1, 0x1000, 0x6000);
    UploadVram(kGFX_Sprite_Global2, 0x1800, 0x6800);
    const uint8_t world = R8(Ram::Level_CurrentWorld);
    const uint32_t x = static_cast<uint32_t>(world) * 2; // ASL / TAX, 16-bit
    auto pointer = [&](uint32_t words, uint32_t banks) {
        // LDA.l words,x (16-bit) / TYX / LDA.l banks,x / TAX (8-bit X)
        return R16(words + x) | (static_cast<uint32_t>(R8(banks + world)) << 16);
    };
    UploadVram(pointer(kDATA_138000, kDATA_13800E), 0x0800, 0x7400);
    UploadVram(pointer(kDATA_138015, kDATA_138023), 0x0800, 0x7800);
    UploadVram(kGFX_Sprite_Albatoss, 0x0800, 0x7C00);
    UploadVram(pointer(kDATA_138038, kDATA_138046), 0x1000, 0x2000);
    UploadVram(kGFX_FG_GlobalTiles1, 0x0800, 0x2800);
    UploadVram(pointer(kDATA_13804D, kDATA_13805B), 0x0800, 0x2C00);
}

void Game::LoadCharacterPaletteAndData_CODE_12FA14() {
    // CODE_12FA14 ($12FA10; line 20065): the character's 16-colour palette
    // (`ASL` x5 on the 8-bit character, then `AND #$00FF`), then falls into
    // CODE_12FA39.
    const uint16_t y = static_cast<uint8_t>(R8(Ram::Player_CharacterGFXSet) << 5);
    for (uint16_t x = 0; x < 0x20; x += 2) {
        W16(Ram::Player_CurrentCharactersPalette + x, R16(kDATA_11BA9C + y + x));
    }
    LoadCharacterData_CODE_12FA39();
}

void Game::ClearSpriteSlots_CODE_14E35A() {
    // CODE_14E35A ($14E35A; line 31987): empty every normal sprite slot but
    // a mushroom, remembering a carried sprite (other than a mushroom
    // block) to carry through the transition; an emptied slot's sprite-list
    // entry is marked unspawned again (CODE_14E38C).
    W8(0x04AE, 0x00);
    W8(Ram::NorSpr_SpriteToCarryThroughScreenTransition, 0x00);
    W8(Ram::NorSpr3C_Door_WaitBeforeBeingKickedOutOfSubspaceTimer, 0x00);
    W8(Ram::NorSpr3C_Door_DespawnTimer, 0x00);
    for (int x = Def::MaxNormalSpriteSlot; x >= 0; --x) {
        // CODE_14E368
        if (R8(Ram::NorSpr_CurrentStatus + x) == 0) continue;
        const uint8_t id = R8(Ram::NorSpr_SpriteID + x);
        if (id == Def::SpriteID_NorSpr3F_Mushroom) continue;
        if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0 && id != Def::SpriteID_NorSpr39_MushroomBlock) {
            W8(Ram::NorSpr_SpriteToCarryThroughScreenTransition, id); // CODE_14E380
        }
        // CODE_14E38C
        const uint8_t y = R8(Ram::NorSpr_SpriteListIndex + x);
        if (!(y & 0x80)) {
            // `LDA (SpriteListData),y` with DB = $11: bank $11 below $2000
            // is WRAM.
            const uint32_t entry = (0x110000u | R16(Ram::Level_SpriteListDataLo)) + y;
            W8(entry, static_cast<uint8_t>(R8(entry) & 0x7F));
        }
        W8(Ram::NorSpr_CurrentStatus + x, static_cast<uint8_t>(Def::NorSprStatus00_EmptySlot));
        W8(Ram::NorSpr_HasBeenTossedTimer + x, static_cast<uint8_t>(Def::NorSprStatus00_EmptySlot));
    }
}

// ===========================================================================
// CODE_1181A8: the loader
// ===========================================================================

void Game::LoadLevel_CODE_1181A8() {
    for (;;) {
        // CODE_1181A8 ($1181A8; line 253): from the preview, the screen is
        // already force-blanked; from elsewhere, fade out first.
        if (!(R8(Ram::Global_ScreenDisplayRegisteMirror) & 0x80)) {
            FadeOut_CODE_118B2E();
            WaitForVBlank_Global(FBlank::TurnOn);
        }
        for (;;) {
            // CODE_1181B5: the sublevel, then play until a teleport.
            const bool horizontal = LoadSublevel_CODE_1181B5();
            if (debugStopAtMainLoop_) return;
            if (!(horizontal ? MainLoopHorizontal_CODE_1182CE() : MainLoopVertical_CODE_1183F9())) break;
            // A teleport: CODE_118321/CODE_118445 have faded out and turned
            // force blank on; back to CODE_1181B5.
        }
        // The level left (ExitLevelAction): CODE_118B8D, which ends with
        // JMP CODE_1181A8.
        LeaveLevel_CODE_118B8D();
    }
}

void Game::LeaveLevel_CODE_118B8D() {
    // CODE_118B8D ($118B31; line 1366): the exit action, and the level's
    // power-ups cleared. 1 is a death with lives left: the character
    // select again (CODE_14DA0A's screen, then CODE_1189EC), the preview,
    // and the level from its checkpoint.
    const uint8_t action = R8(Ram::Level_ExitLevelAction);
    W8(Ram::Level_ExitLevelAction, 0x00);
    W8(Ram::Player_StarPowerTimer, 0x00);
    W8(Ram::Player_BigVeggiePluckedCounter, 0x00);
    W8(Ram::Player_CurrentCherryCount, 0x00);
    W8(Ram::NorSpr_StopWatchTimer, 0x00);
    if (action == 0x01) {
        W8(0x06C2, 0x00); // STY: the DEY left 0
        LoadCheckpointInformation();
        W8(0x0547, 0xFF);
        W8(Ram::CharacterSelect_LifeCounterStripeImage, 0x69);
        W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x01, 0x48);
        W8(Ram::CharacterSelect_BufferGlitchedStripeImageIndex, 0x15);
        FadeOut_CODE_118B2E();
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x00);
        // CODE_1187ED ($118791)
        EnableNmi_CODE_11913B();
        WaitForVBlank_Global(FBlank::TurnOn);
        WaitForVBlank_Global(FBlank::Keep);
        // X is what PollJoypadInputs left: the controller-1 port flag.
        ClearMode2TableAreaAndHideOam_CODE_14F9A0(R8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag));
        WaitForVBlank_Global(FBlank::Keep);
        ClearVram_CODE_14F953();
        CharacterSelectScreen_CODE_14DA0A();
        FadeIn_CODE_118B5A();
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x0F);
        W8(0x0217, 0x00);
        CharacterSelect_CODE_1189EC();
        LevelPreviewHoldAndExit_CODE_118921();
        return; // JMP CODE_1181A8
    }
    // CODE_118BED: the level's collectibles reset.
    W8(Ram::Player_CurrentHP, 0x1F);
    for (uint32_t addr : {Ram::Player_NumberOfHealthUpgrades, Ram::Player_HasUnlockedDoor, Ram::Player_HasCollected1UpMushroom,
                          Ram::NorSpr3F_Mushroom_CollectedMushroom1, Ram::NorSpr3F_Mushroom_CollectedMushroom2,
                          Ram::Level_HasCollectedCoinDuringSubspaceTripCounter, Ram::NorSpr_EnemiesKilledCounter}) {
        W8(addr, 0x00);
    }
    if (action == 0x02) {
        BlockingStub("CODE_118C0F ($118BB3, the game over screen)", "M4");
    }
    BlockingStub("CODE_118D14 ($118CB8, the level cleared: the bonus chance)", "M4");
}

void Game::LoadCheckpointInformation() {
    // SMB2U_LoadCheckpointInformation_Main ($14E061): back to the
    // checkpoint -- level/sublevel/page/entrance, the player's position,
    // screen position, Y speed and state; out of any vase; then the HP.
    for (int y = 3; y >= 0; --y) W8(Ram::Level_CurrentLevel + y, R8(Ram::Player_CheckpointLevel + y));
    W8(Ram::Player_XPosLo, R8(Ram::Player_CheckpointPlayerXPosLo));
    W8(Ram::Player_YPosLo, R8(Ram::Player_CheckpointPlayerYPosLo));
    W8(Ram::Player_OnScreenPosXLo, R8(Ram::Player_CheckpointPlayerOnScreenPosX));
    W8(Ram::Player_OnScreenPosYLo, R8(Ram::Player_CheckpointPlayerOnScreenPosYLo));
    W8(Ram::Player_YSpeed, R8(Ram::Player_CheckpointPlayerYSpeed));
    W8(Ram::Player_CurrentState, R8(Ram::Player_CheckpointPlayerState));
    for (uint32_t addr : {Ram::Player_InsideGenericVaseOrSubspaceFlag, Ram::Player_VaseWarpType, Ram::Player_InAirFlag,
                          Ram::Player_HurtTimer}) {
        W8(addr, 0x00);
    }
    LoadCheckpointHP_CODE_14E098();
}

void Game::CharacterSelectScreen_CODE_14DA0A() {
    // CODE_14DA0A ($14DA0A): the character select screen rebuilt after a
    // death -- its graphics and palette, the border and title stripes, the
    // preview tilemap, the world/life stripes (CODE_138CF2 sets the life
    // row's properties to $04 for a frame, CODE_138D25 back to $00), the
    // wave table, the closed curtain, the character's stats, the life
    // count, the highlight and the arrow.
    UploadCharacterSelectScreenGraphics();
    BufferTitleScreenPaletteData();
    W8(Ram::Global_StripeImageToUpload, 0x03);
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::Global_StripeImageToUpload, 0x04);
    WaitForVBlank_Global(FBlank::Keep);
    UploadLevelPreviewLevelTilemap();
    WaitForVBlank_Global(FBlank::Keep);
    WorldAndLifeStripes_CODE_118812(R8(Ram::Level_CurrentWorld), R8(Ram::Level_CurrentLevel));
    WaitForVBlank_Global(FBlank::Keep);
    for (uint32_t k = 0x05; k <= 0x23; k += 2) W8(Ram::CharacterSelect_LifeCounterStripeImage + k, 0x04); // CODE_138CF2
    WaitForVBlank_Global(FBlank::Keep);
    for (uint32_t k = 0x05; k <= 0x23; k += 2) W8(Ram::CharacterSelect_LifeCounterStripeImage + k, 0x00); // CODE_138D25
    W8(Ram::Global_StripeImageToUpload, R8(Ram::CharacterSelect_BufferGlitchedStripeImageIndex));
    WaitForVBlank_Global(FBlank::Keep);
    // SMB2U_InitializeHDMAWaveEffectTable ($14D4C4): $7FF400-$7FF5BF to $00FF.
    for (uint32_t k = 0; k < 0x01C0; k += 2) W16(Ram::WarpZone_WaveEffectHDMATable + k, 0x00FF);
    InitializeMode2ScreenScrolling(0x02);
    ResetBGLayerPositions();
    LoadCharacterData_CODE_12FA39();
    WorldAndLifeStripes_CODE_118812(R8(Ram::Level_CurrentWorld), R8(Ram::Level_CurrentLevel));
    BufferCharacterSelectLifeCounterText();
    // The life count's digits (CODE_14DAA4 is CODE_1191B1's twin).
    uint8_t y = R8(Ram::Player_CurrentLifeCount);
    const uint8_t ones = Digits_CODE_1191B1(y, y);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x22, ones);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x23, 0x15);
    uint8_t x = 0xBD;
    uint8_t a;
    if (y == 0xBF) { // CODE_14DA87
        a = 0x09;
    } else {
        x = y;
        a = 0x15;
    }
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x20, x); // CODE_14DA89
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x21, a);
    WaitForVBlank_Global(FBlank::Keep);
    HighlightCurrentlySelectedPlayer();
    WaitForVBlank_Global(FBlank::Keep);
    Arrow_CODE_14D1D3();
    HideOam_CODE_14F9F0();
}

bool Game::LoadSublevel_CODE_1181B5() {
    // CODE_1181B5 ($1181B5): the NMI mirror (Layer 1's X page -- or on a
    // vertical level its Y page -- in the name-table bits), NMI off.
    uint8_t mirror = static_cast<uint8_t>(0xB0 | R8(Ram::Global_Layer1XPosHi));
    if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) {
        mirror = static_cast<uint8_t>((mirror & 0xFE) | R8(Ram::Global_Layer1YPosHi));
    }
    // CODE_1181C3
    W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, mirror);
    WriteNmiTimen(0x00);
    const uint8_t pushed = mirror; // PHA
    if (R8(0x02B8) == 0) ClearSpriteSlots_CODE_14E35A();
    // CODE_1181D2: a stopwatch carried over.
    if (R8(0x079C) != 0) {
        W8(Ram::NorSpr_StopWatchTimer, R8(0x079D));
        W8(0x079C, 0x00);
    }
    // CODE_1181E0
    W8(0x02B8, 0x00);
    W8(0x0776, 0x00);
    W8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer, 0x00);
    W8(Ram::Player_BobombAndBrownDoorState, 0x00);
    W8(Ram::Player_DoorTypeBeingEntered, 0x00);
    W8(0x0100, 0x80);
    W8(0x0217, 0x80);
    UploadGiantTreeOrIceRockFGGraphicsHack();
    UploadLevelGraphics_CODE_1385DA();
    BufferSpriteListData();
    ClearLayer3Map16Table_CODE_14F64A();
    LoadCurrentSublevel_CODE_12FAD5();
    LoadLayer2BGHeader();
    HandleLevelDataHacks();
    Layer3Background_CODE_14F500();
    W8(Ram::Global_BGModeAndTileSizeSetting,
       R8(Ram::Level_IsAnInteriorAreaFlag) != 0
           ? static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Layer3Priority |
                                  Hw::BGModeAndTileSizeSetting_Mode01Enable)
           : static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    // CODE_118222
    BufferLevelPalette();
    SetFixedColorAndColorMath_CODE_14D0F2();
    UploadBossSpriteGraphics();
    HideOam_CODE_14F9F0();
    ClearMode2TableAreaAndHideOam_CODE_14F9A0(0x80);
    // PLA / AND #$80 / ORA #$01: NMI back on for one wait.
    WriteNmiTimen(static_cast<uint8_t>((pushed & 0x80) | 0x01));
    WaitForVBlank_Global(FBlank::Keep);
    W8(0x0100, 0xC0); // CODE_118890
    W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, 0xB0);
    UploadLayer3Graphics();
    if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        StreamLevel_CODE_118257();
        HorizontalTail_CODE_11829F();
        return true;
    }
    StreamLevelVertical_CODE_11833B(); // BRL CODE_11833B
    VerticalTail_CODE_118371();
    return false;
}

void Game::HorizontalTail_CODE_11829F() {
    // After CODE_118257's loop ($11829F): NMI on, the loop's flags reset;
    // a V-count split level uploads stripe image $18 ($19 in 5-2).
    WriteNmiTimen(0x81);
    W8(0x0013, 0x00);
    W8(Ram::Level_ExitLevelAction, 0x00);
    W8(0x02AB, 0x00);
    W8(0x0724, 0x00);
    if (R8(Ram::Global_VCountTimerLo) != 0) {
        W8(Ram::Global_StripeImageToUpload, 0x18);
        if (R8(Ram::Level_CurrentLevel) == Def::LevelID_5_2) Inc8(Ram::Global_StripeImageToUpload);
    }
    // CODE_1182C1
    CheckIfLevelUsesAnHDMAGradient();
    Inc8(0x0D13);
    FadeIn_CODE_118B5A();
    W8(0x0D13, 0x00);
}

void Game::VerticalTail_CODE_118371() {
    // After CODE_11833B's loop ($118371): as the horizontal tail, plus
    // Layer 1 at Y page 1, and Layers 2 and 3 at $F8 on an odd screen
    // (unless locked / indoors) or page 1 otherwise.
    WriteNmiTimen(0x81);
    W8(0x0013, 0x00);
    W8(Ram::Level_ExitLevelAction, 0x00);
    W8(0x02AB, 0x00);
    W8(0x0724, 0x00);
    W8(Ram::Global_Layer1YPosLo, 0x00);
    W8(Ram::Global_Layer1YPosHi, 0x01);
    if (R8(Ram::Player_VaseWarpType) == 0x02) {
        W8(0x0D09, 0x00);
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState00_Normal));
        for (int x = Def::MaxNormalSpriteSlot; x >= 0; --x) { // CODE_1187C9
            W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x00);
        }
    }
    // CODE_1183AC
    const bool oddScreen = (R8(0x0535) & 0x01) != 0;
    if (R8(Ram::Level_DisableLayer2Scroll) == 0 && oddScreen) {
        W8(Ram::Global_Layer2YPosLo, 0xF8);
        W8(Ram::Global_Layer2YPosHi, 0x00);
    } else {
        W8(Ram::Global_Layer2YPosLo, 0x00); // CODE_1183C2
        W8(Ram::Global_Layer2YPosHi, 0x01);
    }
    // CODE_1183CA
    if (R8(Ram::Level_IsAnInteriorAreaFlag) == 0 && oddScreen) {
        W8(Ram::Global_Layer3YPosLo, 0xF8);
        W8(Ram::Global_Layer3YPosHi, 0x00);
    } else {
        W8(Ram::Global_Layer3YPosLo, 0x00); // CODE_1183E0
        W8(Ram::Global_Layer3YPosHi, 0x01);
    }
    // CODE_1183E8
    CheckIfLevelUsesAnHDMAGradient();
    InitializeVaseInteriorWindowHDMA();
    Inc8(0x0D13);
    FadeIn_CODE_118B5A();
    W8(0x0D13, 0x00);
}

void Game::CheckIfLevelUsesAnHDMAGradient() {
    // SMB2U_CheckIfLevelUsesAnHDMAGradient_Main ($13FC89): the sublevel's
    // gradient number, $FF for none.
    const uint8_t index = static_cast<uint8_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) +
                                               R8(Ram::Level_CurrentSublevelOfLevel));
    const uint8_t gradient = R8(kLevelsWithHDMAGradients + index);
    if (gradient != 0xFF) BufferHDMAGradient(gradient);
}

void Game::BufferHDMAGradient(uint8_t gradient) {
    // SMB2U_BufferHDMAGradient_Main ($14FAE8): copy the gradient's three
    // indirect scanline tables and colour ramps into RAM and aim HDMA
    // channels 4-6 at the fixed colour through them (enabled through the
    // mirror, $70). DB = $14.
    W8(Reg::HDMAEnable, 0x00);
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    W8(Ram::Global_ScratchRAM00, gradient);
    const uint8_t y = static_cast<uint8_t>(gradient << 1);
    W8(Ram::Global_ScratchRAM00 + 1, R8(kDATA_14FAD8 + y));
    uint8_t x = R8(kDATA_14FAC8 + y);
    for (uint8_t i = 0; i != R8(Ram::Global_ScratchRAM00 + 1); ++i, ++x) { // CODE_14FB00
        W8(Ram::Global_HDMAGradientRedChannelScanlinesAndPtrsTable + i, R8(kRedChannelScanlinesAndPtrs + x));
        W8(Ram::Global_HDMAGradientGreenChannelScanlinesAndPtrsTable + i, R8(kGreenChannelScanlinesAndPtrs + x));
        W8(Ram::Global_HDMAGradientBlueChannelScanlinesAndPtrsTable + i, R8(kBlueChannelScanlinesAndPtrs + x));
    }
    W8(Ram::Global_ScratchRAM00 + 1, R8(kDATA_14FAE0 + y));
    x = R8(kDATA_14FAD0 + y);
    for (uint8_t i = 0; i != R8(Ram::Global_ScratchRAM00 + 1); ++i, ++x) { // CODE_14FB23
        W8(Ram::Global_HDMAGradientRedChannelData + i, R8(kRedChannelData + x));
        W8(Ram::Global_HDMAGradientGreenChannelData + i, R8(kGreenChannelData + x));
        W8(Ram::Global_HDMAGradientBlueChannelData + i, R8(kBlueChannelData + x));
    }
    const uint16_t parameters = static_cast<uint16_t>(((Reg::FixedColorData & 0xFF) << 8) + 0x40);
    for (uint32_t ch : {4u, 5u, 6u}) W16(Hdma::Parameters(ch), parameters);
    W16(Hdma::SourceLo(4), static_cast<uint16_t>(Ram::Global_HDMAGradientRedChannelScanlinesAndPtrsTable));
    W16(Hdma::SourceLo(5), static_cast<uint16_t>(Ram::Global_HDMAGradientGreenChannelScanlinesAndPtrsTable));
    W16(Hdma::SourceLo(6), static_cast<uint16_t>(Ram::Global_HDMAGradientBlueChannelScanlinesAndPtrsTable));
    for (uint32_t ch : {4u, 5u, 6u}) W8(Hdma::SourceBank(ch), 0x00);
    W8(Hdma::IndirectSourceBank(4), static_cast<uint8_t>(Ram::Global_HDMAGradientRedChannelData >> 16));
    W8(Hdma::IndirectSourceBank(5), static_cast<uint8_t>(Ram::Global_HDMAGradientGreenChannelData >> 16));
    W8(Hdma::IndirectSourceBank(6), static_cast<uint8_t>(Ram::Global_HDMAGradientBlueChannelData >> 16));
    W8(Ram::Global_HDMAEnableMirror, 0x70);
}

void Game::InitializeVaseInteriorWindowHDMA() {
    // SMB2U_InitializeVaseInteriorWindowHDMA_Main ($14D874): only after a
    // vase warp -- the window HDMA that frames the vase's interior. A level
    // entered from the preview never has one; a sublevel reached through a
    // vase is M3.
    if (R8(Ram::Player_VaseWarpType) == 0) return; // CODE_14D862
    Stub("SMB2U_InitializeVaseInteriorWindowHDMA ($14D874, a vase warp)", "M3");
}

// ===========================================================================
// The main loops
// ===========================================================================

bool Game::FrameAdvanceSkipsFrame() {
    // The SMAS debug mode's frame advance (CODE_1182CE/CODE_1183F9): with
    // the SRAM flag set, L on pad 2 toggles it and R steps one frame. True
    // skips the frame's work, straight to the teleport check.
    if (R8(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag) == 0) return false;
    if (R8(Ram::Global_ControllerPress2) & Joy::L) Inc8(Ram::Level_FrameAdvanceDebugActiveFlag);
    if (R8(Ram::Global_ControllerPress2) & Joy::R) return false;
    return (R8(Ram::Level_FrameAdvanceDebugActiveFlag) & 0x01) != 0;
}

bool Game::MainLoopHorizontal_CODE_1182CE() {
    // CODE_1182CE ($1182CE; line 350). The SMAS (USA) build has no
    // start-of-level pause delay (that block is the other builds'). Returns
    // true after a teleport (to reload at CODE_1181B5); the level-exit and
    // pause paths are M3/M4.
    for (;;) {
        WaitForVBlank_Global(FBlank::Keep);
        if (!FrameAdvanceSkipsFrame()) {
            // CODE_118300
            if (R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8)) {
                Stub("CODE_11848F ($11846B, the pause menu)", "M4");
            } else if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0) {
                if (!VaseOrSubspace_CODE_1185F8()) return false;
                continue; // JMP CODE_1182CE
            } else {
                // CODE_118311
                HideOam_CODE_14F9F0();
                if (debugFrameHook_) debugFrameHook_(false);
                LevelFrameHorizontal_CODE_14DF1F();
                if (debugFrameHook_) debugFrameHook_(true);
                if (R8(Ram::Level_ExitLevelAction) != 0) return false; // JMP CODE_118B8D
            }
        }
        // CODE_118321
        if (R8(Ram::Player_TeleportFlag) != 0) {
            Teleport_CODE_118321(false);
            return true;
        }
    }
}

bool Game::MainLoopVertical_CODE_1183F9() {
    // CODE_1183F9 ($1183E7; line 461): the vertical level's frame.
    for (;;) {
        WaitForVBlank_Global(FBlank::Keep);
        if (!FrameAdvanceSkipsFrame()) {
            // CODE_11842B
            if (R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8)) {
                Stub("CODE_11848F ($11846B, the pause menu)", "M4");
            } else {
                // CODE_118431
                HideOam_CODE_14F9F0();
                if (debugFrameHook_) debugFrameHook_(false);
                LevelFrameVertical_CODE_14DFCB();
                if (debugFrameHook_) debugFrameHook_(true);
                UpdateVaseInteriorWindowHDMA_CODE_14D8A2();
                if (R8(Ram::Level_ExitLevelAction) != 0) return false; // JMP CODE_118B8D
            }
        }
        // CODE_118445
        if (R8(Ram::Player_TeleportFlag) != 0) {
            Teleport_CODE_118321(true);
            return true;
        }
    }
}

bool Game::VaseOrSubspace_CODE_1185F8() {
    // CODE_1185F8 ($1185A0; line 737): into a vase (flag 1) or subspace
    // (flag 2) from the horizontal main loop -- the room built and
    // streamed, played through CODE_14DEBC until the flag clears, then the
    // level restored around the return point. False if the level was left
    // from inside (ExitLevelAction). The vase's own loading is not yet
    // translated (M3; 1-1 has no vases).
    SubspaceEnter_CODE_1185F8();
    if (debugStopInSubspace_) return true;
    for (;;) {
        // CODE_1186D4
        WaitForVBlank_Global(FBlank::Keep);
        HideOam_CODE_14F9F0();
        if (debugFrameHook_) debugFrameHook_(false);
        SubspaceFrame_CODE_14DEBC();
        if (debugFrameHook_) debugFrameHook_(true);
        if (R8(Ram::Level_ExitLevelAction) != 0) return false; // JMP CODE_118B8D
        if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0) break; // CODE_1186E8
    }
    SubspaceLeave_CODE_1186E8();
    return true; // JMP CODE_1182CE
}

void Game::SubspaceEnter_CODE_1185F8() {
    FadeOut_CODE_118B2E();
    // The USA build has no extra WaitForVBlank here (the E arm's).
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    WriteNmiTimen(0x00);
    W8(0x025F, 0x00);
    W8(0x0773, 0x00);
    ClearVram_CODE_14F953();
    W8(0x0622, 0x00);
    if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0x02) {
        BlockingStub("CODE_1185F8's vase path (CODE_1187C9, CODE_14E425, LoadGenericVaseLevelData)", "M3");
    }
    // CODE_118634: entering subspace through a potion's door.
    GenerateSubspaceLevelData();
    if (R8(0x079C) != 0) {
        W8(Ram::NorSpr_StopWatchTimer, R8(0x079D));
        W8(0x079C, 0x00);
    }
    W8(0x0546, static_cast<uint8_t>(Def::LevelMusic_Subspace)); // CODE_118646
    SetLevelMusic_CODE_14E341();
    ClearSpriteSlots_CODE_14E35A();
    W8(Ram::Global_SubScreenLayersMirror, 0x00);
    W8(0x0776, 0x02);
    W8(0x079B, 0x00);
    // CODE_11865E: the three layers restarted at screen $0A, then streamed.
    SubspaceStreamersEnter();
    EnableNmi_CODE_11913B();
    do { // CODE_11866D
        WaitForVBlank_Global(FBlank::Keep);
        SubspaceStreamStep(false);
    } while (R8(0x0539) == 0);
    WriteNmiTimen(0x00);
    // (Flag 1, a vase, would load its graphics and window here.)
    // CODE_11869E
    W8(0x02B0, 0x00);
    W8(0x0736, 0x00);
    W8(Ram::Player_XSpeed, 0x00);
    W8(Ram::Player_SubXPos, 0x00);
    W8(0x0D09, 0x00);
    // CODE_1186C6
    Inc8(0x0D13);
    WriteNmiTimen(0x81);
    FadeIn_CODE_118B5A();
    W8(0x0D13, 0x00);
}

void Game::SubspaceLeave_CODE_1186E8() {
    // CODE_1186E8 ($118690): back out -- a coin collected in there counted,
    // the sublevel restored, and the level rebuilt around the return point.
    if (R8(0x0622) != 0) Inc8(Ram::Level_HasCollectedCoinDuringSubspaceTripCounter);
    W8(Ram::Level_CurrentSublevelOfLevel, R8(0x051B)); // CODE_1186F5
    FadeOut_CODE_118B2E();
    if (R8(Ram::Player_VaseWarpType) != 0) {
        ClearSpriteSlots_CODE_14E35A(); // (the USA build does not rebuffer the sprite list)
    } else {
        // CODE_14D965 ($14D965): a carried sprite comes back out with the
        // player (not a mushroom block).
        for (int x = Def::MaxNormalSpriteSlot; x >= 0; --x) {
            if (R8(Ram::NorSpr_CurrentStatus + x) == 0) continue;
            if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) == 0) continue;
            const uint8_t id = R8(Ram::NorSpr_SpriteID + x);
            if (id == Def::SpriteID_NorSpr39_MushroomBlock) continue;
            W8(Ram::NorSpr_SpriteToCarryThroughScreenTransition, id);
        }
    }
    W8(Ram::Level_UseVaseInteriorWindowHDMAFlag, 0x00); // CODE_118711
    WaitForVBlank_Global(FBlank::TurnOn);
    UploadLevelGraphics_CODE_1385DA();
    BufferLevelPalette();
    SetFixedColorAndColorMath_CODE_14D0F2();
    HideOam_CODE_14F9F0();
    W8(0x04AE, 0x00);
    if (R8(0x0D09) != 0) {
        // Climbing out of a vase.
        W8(0x0D09, 0x00);
        W8(Ram::Player_CurrentState, Def::PlayerState05_ExitVase);
        W8(Ram::Player_BasePose, 0x04);
        W8(Ram::Player_VaseWarpType, 0x00);
        W8(0x078C, 0x00);
        W8(0x04BC, 0x00);
        W8(0x04BD, 0x00);
    }
    W8(0x0547, R8(0x0546)); // CODE_118747
    SetLevelMusic();
    W8(Ram::Player_XSpeed, 0x00);
    W8(Ram::Player_SubXPos, 0x00);
    W8(Ram::Global_Layer3YPosHi, 0x00);
    if (R8(0x0776) != 0x02) LoadCurrentSublevel_CODE_12FAD5();
    LoadLayer2BGHeader(); // CODE_118764
    HandleLevelDataHacks();
    SubspaceStreamersLeave();
    W8(0x0776, 0x00);
    do { // CODE_11877B
        WaitForVBlank_Global(FBlank::Keep);
        SubspaceStreamStep(true);
    } while (R8(0x0539) == 0);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, R8(Ram::Level_IsAnInteriorAreaFlag) != 0 ? 0x64 : 0x20);
    if (R8(Ram::Global_VCountTimerLo) != 0) { // CODE_11879B
        W8(Ram::Global_StripeImageToUpload, 0x18);
        if (R8(Ram::Level_CurrentLevel) == Def::LevelID_5_2) Inc8(Ram::Global_StripeImageToUpload);
    }
    CheckIfLevelUsesAnHDMAGradient(); // CODE_1187B0
    Inc8(0x0D13);
    W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x00);
    FadeIn_CODE_118B5A();
    W8(0x0D13, 0x00);
}

void Game::Teleport_CODE_118321(bool vertical) {
    // CODE_118321 / CODE_118445 ($118321/$118433): a door or a warp --
    // fade out, the destination (CODE_14E30F), the checkpoint, force blank;
    // back to CODE_1181B5. The vertical loop's copy also ends a vase warp
    // (the window's colour math off, the player climbing out), clears the
    // warp, and on a teleport of type 2 keeps the sprites ($02B8).
    FadeOut_CODE_118B2E();
    if (vertical) {
        if (R8(Ram::Player_VaseWarpType) == 0x02) {
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
            W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
            W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
            W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x00);
            W8(Ram::Player_CurrentState, Def::PlayerState05_ExitVase);
            W8(Ram::Player_BasePose, 0x04);
        }
        W8(Ram::Player_VaseWarpType, 0x00); // CODE_11846A
        W8(0x078C, 0x00);
    }
    // CODE_14E30F ($14E30F): the destination from the entrance table at
    // $051F by entrance $0537 -- the level, the sublevel (high nibble) and
    // the page ($0535).
    const uint8_t entry = static_cast<uint8_t>(R8(0x0537) << 1);
    W8(Ram::Level_CurrentLevel, R8(0x051F + entry));
    const uint8_t target = R8(0x051F + static_cast<uint8_t>(entry + 1));
    W8(Ram::Level_CurrentSublevelOfLevel, static_cast<uint8_t>(target >> 4));
    W8(0x0535, static_cast<uint8_t>(target & 0x0F));
    StoreNewCheckpointInformation();
    if (vertical && R8(Ram::Player_TeleportFlag) == 0x02) Inc8(0x02B8);
    W8(Ram::Player_TeleportFlag, 0x00); // CODE_118482
    if (vertical) W8(Ram::Level_UseVaseInteriorWindowHDMAFlag, 0x00);
    WaitForVBlank_Global(FBlank::TurnOn);
}

void Game::StoreNewCheckpointInformation() {
    // SMB2U_StoreNewCheckpointInformation ($14E02E): unless the teleport is
    // of type 2, the level/sublevel/page/entrance and the player's position,
    // screen position, Y speed and state.
    if (R8(Ram::Player_TeleportFlag) == 0x02) return;
    for (int y = 3; y >= 0; --y) W8(Ram::Player_CheckpointLevel + y, R8(Ram::Level_CurrentLevel + y));
    W8(Ram::Player_CheckpointPlayerXPosLo, R8(Ram::Player_XPosLo));
    W8(Ram::Player_CheckpointPlayerYPosLo, R8(Ram::Player_YPosLo));
    W8(Ram::Player_CheckpointPlayerOnScreenPosX, R8(Ram::Player_OnScreenPosXLo));
    W8(Ram::Player_CheckpointPlayerOnScreenPosYLo, R8(Ram::Player_OnScreenPosYLo));
    W8(Ram::Player_CheckpointPlayerYSpeed, R8(Ram::Player_YSpeed));
    W8(Ram::Player_CheckpointPlayerState, R8(Ram::Player_CurrentState));
}

void Game::UpdateVaseInteriorWindowHDMA_CODE_14D8A2() {
    // CODE_14D8A2 ($14D8A2): the vase window's position each frame; off
    // (and the flag cleared) outside a vase.
    W8(Ram::Level_UseVaseInteriorWindowHDMAFlag, 0x00);
    if (R8(Ram::Player_VaseWarpType) == 0) return; // CODE_14D8EB
    Stub("CODE_14D8A2 ($14D8A2, the vase window's position)", "M3");
}

// ===========================================================================
// The M2 Unit 4 gate
// ===========================================================================

void Game::DebugEnterLevel() {
    // CODE_118921, then CODE_1181A8 up to the main loop, with every VBlank
    // wait released at once and no VBlank routine -- as
    // oracle_level.run_entry runs them in the cartridge's code.
    debugInstantVBlank_ = true;
    debugStopAtMainLoop_ = true;
    LevelPreviewHoldAndExit_CODE_118921();
    W8(0x0547, 0xFF);
    LoadLevel_CODE_1181A8();
    debugInstantVBlank_ = false;
    debugStopAtMainLoop_ = false;
}

void Game::DebugSubspaceEnter() {
    debugInstantVBlank_ = true;
    SubspaceEnter_CODE_1185F8();
    debugInstantVBlank_ = false;
}

void Game::DebugSubspaceLeave() {
    debugInstantVBlank_ = true;
    SubspaceLeave_CODE_1186E8();
    debugInstantVBlank_ = false;
}

void Game::DebugVBlank() {
    // A main-loop wait armed (`STZ flag`), then the NMI's routine.
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    VBlankRoutine();
}

} // namespace Games::SMB2U
