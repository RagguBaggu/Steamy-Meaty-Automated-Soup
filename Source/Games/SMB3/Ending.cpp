#include "Games/SMB3/Game.h"

#include <cstdio>

#include "Core/Bus.h"
#include "Games/SMB3/BGTilemap.h"
#include "Games/SMB3/Generated/Defs.h"

// The ending (M8): what CODE_208F95 jumps to once Bowser has fallen
// ($078E set, no death). Two blocking flows, as the throne room is
// (LevelEntry.cpp's ThroneRoom_CODE_208FC2), with their non-waiting pieces
// as members DebugCallRoutine can check against the cartridge's code:
//
//  - SMB3_ProcessPart1OfEnding ($20C617; line 6692): Peach's room. The
//    overworld music bank, the room's graphics and palettes, the window
//    HDMA, the curtain; then CODE_20C7C7 every frame, an eight-state scene
//    (the fade in, the player walking in, the music, Peach's palette and the
//    window opening, the two walking together, her text box row by row and
//    her text letter by letter) until state 7.
//  - SMB3_ProcessEndingWorldRollcallScreen ($20CB96; line 100916): the
//    curtain comes down and goes up, then CODE_20D0B7 every frame shows the
//    eight worlds one by one (their graphics uploaded by the VBlank's
//    CODE_20CF66/CODE_20CFD9, in VBlank.cpp), then THE END fades in and
//    PUSH START blinks. Start opens the SMAS "world select" pause menu
//    (LevelEngine's CODE_29EBB7/CODE_29EBF7, with WorldRollcall_
//    OpenPauseMenuFlag set), whose two choices both end in
//    `JML SMAS_ResetToSMASTitleScreen` (the second saves first).
//
// The register-level leaf, CODE_2A84B0 (the Layer 2 tilemap), is
// LevelEngine's (LevelEngineEnding.cpp); CODE_22E1C5 (the Layer 3 tilemap)
// and CODE_2AB48E are LevelSetup's; the background buffer is
// BGTilemapBuffer's. The palette fade (CODE_29D09A, FadeColour), the
// cutscene's player drawing (TitleSprites.cpp) and the curtain are the
// title screen's.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (Game.h, point 3). This part of bank $20
// sits 3 bytes above its names (CODE_20C7C7 is $20C7CA). USA takes the else
// arm of every `(!ROM_SMAS_J1|!ROM_SMAS_J2|!ROM_SMB3_J)` block (the text
// box's width and text, the text's VRAM address and the roll call's curtain
// wait) and of every `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E)` block.

namespace Games::SMB3 {

namespace {

// Bank $20 (+3 against the names).
constexpr uint32_t kDATA_20BB22 = 0x20BB25;  // the walk's poses, player
constexpr uint32_t kDATA_20BB2A = 0x20BB2D;  // and Peach
constexpr uint32_t kDATA_20C80C = 0x20C80F;  // CODE_20C806's SMB3_ExecutePtr table
constexpr uint32_t kDATA_20C96F = 0x20C972;  // Peach's palette per fade step (dw, bank $2A; 0 = none)
constexpr uint32_t kDATA_20C9E6 = 0x20C9E9;  // CODE_20C9E0's SMB3_ExecutePtr table
constexpr uint32_t kPeachTextBoxWindowStripeImage = 0x20C9EF;  // three rows of $26 bytes
constexpr uint32_t kPeachTextBoxWindowRowIndex = 0x20CA61;
constexpr uint8_t kPeachTextBoxWindowRows = 0x08;  // ..._End - PeachTextBoxWindowRowIndex (USA)
constexpr uint32_t kPeachRescuedText = 0x20CACB;   // SMB3_PeachRescuedStripeImageText_TopHalf
constexpr uint32_t kDATA_20CB22 = 0x20CB25;        // the text's first letter
constexpr uint32_t kDATA_20D0C1 = 0x20D0C4;        // CODE_20D0B7's SMB3_ExecutePtr table
constexpr uint32_t kDATA_20D2FE = 0x20D301;        // the numbered stripe images (dw, bank $20)
constexpr uint32_t kWorldRollcallBG = 0x20D260;    // SMB3_WorldRollCallState09_..._WorldRollcallBG
constexpr uint8_t kStripeBank20 = 0x20;            // `LDA.b #DATA_20DEFA>>16`
constexpr uint8_t kStripeImage51_PeachsRoom = 0x51;
constexpr uint8_t kStripeImage20_CheckerFloor = 0x20;
constexpr uint8_t kStripeImage1F_CurtainShadow = 0x1F;
// Bank $21.
constexpr uint32_t kDATA_21C9DF = 0x21C9DF;  // the animated tiles' set per 8 frames
// Bank $22: the roll call's sprites, per world (a $FF-ended list of X, Y,
// tile, properties from SMB3_WorldRollcallSpriteData_Main).
constexpr uint32_t kDATA_22923E = 0x22923E;  // the world's list, high byte
constexpr uint32_t kDATA_229246 = 0x229246;  // and low byte
constexpr uint32_t kWorldRollcallSpriteData = 0x229256;
// Bank $29.
constexpr uint32_t kDATA_29CE55 = 0x29CE55;  // the roll call's fade target per world (dw, bank $3C)
constexpr uint32_t kDATA_29CE75 = 0x29CE75;  // a world's extra sprite row (dw, bank $3C; 0 = none)
constexpr uint32_t kMarioPaletteDuringWorldRollcall = 0x29CE65;
constexpr uint32_t kLuigiPaletteDuringWorldRollcall = 0x29CE85;
// Bank $2A.
constexpr uint32_t kDATA_2AEEB1 = 0x2AEEB1;  // the window's HDMA table 1, $30 bytes a step
constexpr uint32_t kDATA_2AF031 = 0x2AF031;  // and table 2
constexpr uint16_t kDATA_2AF859 = 0xF859;    // HDMA channel 7's indirect table (bank $2A)
constexpr uint16_t kDATA_2AF860 = 0xF860;    // channel 6's
constexpr uint8_t kBank2A = 0x2A;
constexpr uint32_t kPushStartOAMData = 0x2AFE3F;  // SMB3_DrawPushStartText_OAMData, 9 entries
// Bank $3C palettes.
constexpr uint32_t kSpadeLevelPalette_Row01To07 = 0x3CA120;
constexpr uint32_t kDATA_3CA8C0 = 0x3CA8C0;
constexpr uint32_t kGlobalSpritePalette_Row08To0C = 0x3C8800;
constexpr uint32_t kDATA_3C8BE0 = 0x3C8BE0;
constexpr uint32_t kDATA_3C8A20 = 0x3C8A20;
constexpr uint32_t kRegularMarioPalette = 0x3C88A0;
constexpr uint32_t kRegularLuigiPalette = 0x3C88E0;
constexpr uint32_t kTitleScreenPalette_Row04To07 = 0x3CA480;
constexpr uint32_t kDATA_3CAC00 = 0x3CAC00;
constexpr uint8_t kPaletteBank3C = 0x3C;
// The palette fade's target and the other bank-$7F buffers.
constexpr uint32_t kFadeTargetPalette = 0x7F9400;
constexpr uint32_t kTheEndPropsFade = 0x7FC587;  // THE END's growing OAM priority
constexpr uint32_t kBGDataBuffer = 0x7F0000;     // SMB3_BufferBGTilemap's output
// Graphics (source, bank).
constexpr uint32_t kToadHouse1 = 0x35E000;             // SMB3_Bank45Graphics_FG_ToadHouse1
constexpr uint32_t kPeachsRoom1 = 0x329000;            // SMB3_Bank42Graphics_BG_PeachsRoom1
constexpr uint32_t kWorldRollCallMiniMap = 0x37E000;   // SMB3_Bank47Graphics_FG_WorldRollCallMiniMap
constexpr uint32_t kUnknownEndingGraphics = 0x37B000;  // SMB3_Bank47Graphics_UnknownEndingGraphics
constexpr uint32_t kRollcallSpritesAndMario = 0x0CD000;     // SMB3_Bank0CGraphics_WorldRollcallSpritesAndMario
constexpr uint32_t kRollcallSpritesAndMarioEnd = 0x0CF800;
constexpr uint32_t kRollcallSpritesAndLuigi = 0x3DE000;     // SMB3_Bank3DGraphics_WorldRollcallSpritesAndLuigi
constexpr uint32_t kToadHouseBG = 0x3AB000;            // SMB3_Bank3AGraphics_BG_ToadHouse
constexpr uint32_t kStandardTiles = 0x32B800;          // SMB3_Bank42Graphics_FG_StandardTiles
// The roll call's two Layer 1 tilemaps (SMB3_CompressedTilemaps_*).
constexpr uint32_t kWorld1To4RollcallLayer1 = 0x3CC600;
constexpr uint32_t kWorld5To8RollcallLayer1 = 0x3CD000;

// Tile and palette literals.
constexpr uint16_t kHdmaTableFill = 0x00FF;        // the window tables' "no window" words
constexpr uint8_t kTextBoxRowLengthMinus1 = 0x25;  // a text box row's stripe byte count - 1 (USA)
constexpr uint8_t kPeachTextProps = 0x21;          // her text's tilemap high byte
constexpr uint8_t kPeachTextBlank = 0xFE;          // the blank in her text
constexpr uint8_t kPlayerPoseStanding = 0x02;
constexpr uint8_t kPlayerPoseEndingStart = 0x18;
constexpr uint8_t kPeachPoseStanding = 0x19;
constexpr uint8_t kPeachPoseFacing = 0x1A;
constexpr uint8_t kFacingLeftProps = 0x40;
constexpr uint8_t kLuigiPaletteBit = 0x02;  // `ORA #$02` on the player's OAM properties (a no-op: row 7)
constexpr uint8_t kTheEndFirstTile = 0xC0;
constexpr uint8_t kTheEndProps = 0x04;
constexpr uint8_t kTheEndPos = 0x60;

// The ending's WRAM, by the RAM map's names (they overlay the title's).
constexpr uint32_t kPlayerXHi = Ram::PeachRescued_Player_XPosHi;
constexpr uint32_t kPlayerXLo = Ram::PeachRescued_Player_XPosLo;
constexpr uint32_t kPeachXLo = Ram::PeachRescued_Peach_XPosLo;
constexpr uint32_t kPlayerYLo = Ram::PeachRescued_Player_YPosLo;
constexpr uint32_t kPeachYLo = Ram::PeachRescued_Peach_YPosLo;
constexpr uint32_t kPlayerProps = Ram::PeachRescued_Player_YXPPCCCT;
constexpr uint32_t kPeachProps = Ram::PeachRescued_Peach_YXPPCCCT;
constexpr uint32_t kPlayerPose = Ram::PeachRescued_Player_CurrentPose;
constexpr uint32_t kPeachPose = Ram::PeachRescued_Peach_CurrentPose;
constexpr uint32_t kPlayerGfxSet = Ram::PeachRescued_Player_GFXSet;
constexpr uint32_t kPlayerOamIndex = Ram::PeachRescued_Player_OAMIndex;
constexpr uint32_t kPeachOamIndex = Ram::PeachRescued_Peach_OAMIndex;
constexpr uint32_t kSpriteIndex = Ram::PeachRescued_Player_SpriteIndex;
constexpr uint32_t kTimer1 = Ram::PeachRescued_PhaseTimer1;
constexpr uint32_t kTimer2 = Ram::PeachRescued_PhaseTimer2;
constexpr uint32_t kTextWait = Ram::PeachRescued_WaitBeforeDisplayingText;
constexpr uint32_t kState = Ram::PeachRescued_CurrentState;
constexpr uint32_t kTextVramLo = 0xA4;  // the next text box row's or letter's VRAM address
constexpr uint32_t kTextVramHi = 0xA5;
constexpr uint32_t kTextIndex = Ram::PeachRescued_TextIndex;  // also ..._TextBoxStripeImageIndex
constexpr uint32_t kTextBoxState = Ram::PeachRescued_CurrentTextBoxState;
constexpr uint32_t kRollState = Ram::WorldRollcall_CurrentState;
constexpr uint32_t kRollWorld = Ram::WorldRollcall_CurrentWorld;
constexpr uint32_t kRollTimerHi = Ram::WorldRollcall_WaitBeforeDisplayingNextScreenTimerHi;
constexpr uint32_t kRollTimerLo = Ram::WorldRollcall_WaitBeforeDisplayingNextScreenTimerLo;
constexpr uint32_t kRollB1 = 0xB1;  // ..._WaitBeforeMovingCurtainDownTimer / ..._DisplayingTheEndTimer
constexpr uint32_t kRollVBlankRequest = 0xC2;  // CODE_20CF66's request (1: a curtain row, 2: the uploads)

bool Minus(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// --- the Game-side helpers ---------------------------------------------------------

void Game::RunBGTilemapBuffer(uint8_t a, uint8_t x, uint8_t y) {
    // JSL SMB3_BufferBGTilemap_Main ($2A8DB6): M3 Unit 2's class.
    char what[96] = {};
    {
        BGTilemapBuffer buffer(bus_);
        buffer.SetIoHook(&Game::TraceIo, this);
        try {
            buffer.Run(a, x, y);
        } catch (const BGTilemapBuffer::NotTranslated& e) {
            std::snprintf(what, sizeof what, "the background buffer: %s", e.routine);
        }
    }
    if (what[0] != '\0') {
        BlockingStub(what, "M3");
    }
}

// --- SMB3_ProcessPart1OfEnding ($20C617; line 6692) --------------------------------

void Game::ProcessPart1OfEnding() {
    W8(Ram::Level_GraphicsAndPaletteSettingFromHeader, 0x00);
    WriteNmiTimen(0x00);
    UploadMusicBankOverworld();
    Part1OfEndingSetup_20C621();
    do {
        // CODE_20C7B8.
        WaitForVBlankDuringCutscene();
        EndingFrame_CODE_20C7C7();
    } while (R8(kState) != 0x07);
    ProcessEndingWorldRollcallScreen();
}

void Game::Part1OfEndingSetup_20C621() {
    // $20C621-$20C7BA: Peach's room, NMI off, up to the frame loop.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, 0x2000);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), static_cast<uint16_t>(kToadHouse1));
    W8(Dma::SourceBank(0), static_cast<uint8_t>(kToadHouse1 >> 16));
    W16(Dma::SizeLo(0), 0x2000);
    W8(Reg::DMAEnable, 0x01);
    W16(Reg::VRAMAddressLo, 0x3400);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), static_cast<uint16_t>(kPeachsRoom1));
    W8(Dma::SourceBank(0), static_cast<uint8_t>(kPeachsRoom1 >> 16));
    W16(Dma::SizeLo(0), 0x1000);
    W8(Reg::DMAEnable, 0x01);
    // The palettes: rows 1-7 from the spade level's, row 1 again, the global
    // sprite rows 8-C, row D, and the player's row F.
    BlockMove(kSpadeLevelPalette_Row01To07, PaletteMirror::LowByte(0x10), 0xE0);
    BlockMove(kDATA_3CA8C0, PaletteMirror::LowByte(0x10), 0x20);
    BlockMove(kGlobalSpritePalette_Row08To0C, PaletteMirror::LowByte(0x80), 0xA0);
    BlockMove(kDATA_3C8BE0, PaletteMirror::LowByte(0xD0), 0x20);
    BlockMove(R8(Ram::Level_Player_CurrentCharacter) != 0 ? kRegularLuigiPalette : kRegularMarioPalette,
              PaletteMirror::LowByte(0xF0), 0x20);
    // CODE_20C6BF: both window HDMA tables to "no window".
    for (uint32_t x = 0; x != 0x70; x += 2) {
        W16(Ram::Global_WindowHDMATable1 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable1 + 0x70 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable1 + 0xE0 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable1 + 0x150 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable2 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable2 + 0x70 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable2 + 0xE0 + x, kHdmaTableFill);
        W16(Ram::Global_WindowHDMATable2 + 0x150 + x, kHdmaTableFill);
    }
    W16(Hdma::Parameters(7), 0x2641);  // (Window1LeftPositionDesignation&$FF)<<8 + $41
    W16(Hdma::SourceLo(7), kDATA_2AF859);
    W8(Hdma::SourceBank(7), kBank2A);
    W8(Hdma::IndirectSourceBank(7), static_cast<uint8_t>(Ram::Global_WindowHDMATable1 >> 16));
    W16(Hdma::Parameters(6), 0x2841);  // (Window2LeftPositionDesignation&$FF)<<8 + $41
    W16(Hdma::SourceLo(6), kDATA_2AF860);
    W8(Hdma::SourceBank(6), kBank2A);
    W8(Hdma::IndirectSourceBank(6), static_cast<uint8_t>(Ram::Global_WindowHDMATable2 >> 16));
    W16(Reg::BGWindowLogicSettings, 0x0000);  // a 16-bit STZ: $212B too
    W8(Ram::Global_FixedColorData1Mirror, 0x25);
    W8(Ram::Global_FixedColorData1Mirror + 1, 0x45);
    W8(Ram::Global_FixedColorData1Mirror + 2, 0x85);
    W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0xA0);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x10);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x32);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
    W8(Ram::Global_ScratchRAM00, 0xFF);
    W8(Ram::Global_ScratchRAM01, 0x00);
    ClearStripesAndVram_CODE_20FA0B();
    W8(Ram::Global_CurrentRasterEffect, 0x80);
    // CODE_20C749: $01-$F5 (the INIDISP mirror and $C2 among them).
    for (uint32_t x = 0xF5; x != 0; --x) {
        W8(x, 0x00);
    }
    W8(0x0216, 0xEF);
    W8(0x0218, 0xB0);
    UploadCurtainTilemap();
    const uint32_t s = static_cast<uint32_t>(kStripeImage51_PeachsRoom) << 1;
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + s));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + s + 1));
    W8(Ram::Global_StripeImageDataBank, kStripeBank20);
    UploadStripeImage();
    W8(Ram::Level_Layer2BGFromHeader, 0x22);
    RunBGTilemapBuffer(0x22, 0x00, 0x00);
    W8(0x0612, 0x20);
    RunLevelSetup(0x2AB48E, 0x20, 0x00, 0x00);
    W8(Ram::Global_HDMAEnableMirror, 0xC0);
    W8(0x0249, 0x00);
    W8(0x024A, 0x00);
    W8(Ram::Global_SpecialLayerBGModeAndTileSizeSettingMirror, 0x01);
    W8(0x020F, 0x11);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x00);
    W8(Reg::ScreenDisplayRegister, 0x00);
    W8(Ram::Global_BGModeAndTileSizeSettingMirror, 0x09);
    W8(Reg::BGModeAndTileSizeSetting, 0x09);
    W8(Ram::Global_OAMSizeAndDataAreaDesignationMirror, 0x03);
    W8(Ram::Global_MainScreenLayersMirror, 0x17);
    WriteNmiTimen(0x80);
}

void Game::EndingFrame_CODE_20C7C7() {
    // CODE_20C7C7 ($20C7CA): the three timers, the scene's state, then the
    // player (OAM $10, with his graphics pointers: SMB3_DrawCutscenePlayer
    // Sprites_EndingEntry) and Peach (OAM $40).
    ResetSpriteOAM();
    W8(kPlayerOamIndex, 0x10);
    W8(kPeachOamIndex, 0x40);
    for (int x = 2; x >= 0; --x) {
        const uint32_t t = kTimer1 + static_cast<uint32_t>(x);
        if (R8(t) != 0) {
            W8(t, static_cast<uint8_t>(R8(t) - 1));
        }
    }
    EndingState_CODE_20C806();
    W8(kSpriteIndex, 0x00);
    SetPointersForCutscenePlayerGraphics(true);
    DrawCutscenePlayerSprites(0x00);
    if (R8(Ram::Level_Player_CurrentCharacter) != 0) {
        // `LDY #$24 ... CPY #$10 / BPL`: OAM $04-$09. The player's row is 7,
        // which already has bit 1 set -- retail's no-op, kept.
        for (uint32_t y = 0x24; y >= 0x10; y -= 4) {
            W8(OAMBuffer::Prop(0) + y, static_cast<uint8_t>(R8(OAMBuffer::Prop(0) + y) | kLuigiPaletteBit));
        }
    }
    W8(kSpriteIndex, 0x01);
    DrawCutscenePlayerSprites(0x01);
}

void Game::EndingState_CODE_20C806() {
    // CODE_20C806 ($20C809): SMB3_ExecutePtr_Absolute on
    // PeachRescued_CurrentState through DATA_20C80C.
    const uint8_t state = R8(kState);
    ExecutePtrAbsoluteScratch(kDATA_20C80C, state);
    switch (state) {
        case 0x00: {
            // CODE_20C81C: the scene's start.
            W8(kPlayerXLo, 0xEC);
            W8(kPlayerXHi, 0xFF);
            W8(kPeachXLo, 0xC8);
            W8(kPlayerYLo, 0xA0);
            W8(kPeachYLo, 0xA0);
            W8(kPlayerPose, kPlayerPoseEndingStart);
            W8(kPeachPose, kPeachPoseStanding);
            W8(kPlayerProps, kFacingLeftProps);
            W8(kPeachProps, kFacingLeftProps);
            W8(kPlayerGfxSet, 0x01);
            W8(kTimer1, 0x0F);
            W8(kState, static_cast<uint8_t>(R8(kState) + 1));
            W8(kTextIndex, 0x00);
            W8(kTextVramHi, 0x50);
            W8(kTextVramLo, 0xC7);  // USA ($C6 in the J builds)
            return;
        }
        case 0x01: {
            // CODE_20C853: the fade in.
            const uint8_t a = static_cast<uint8_t>(R8(kTimer1) ^ 0x0F);
            W8(Ram::Global_ScreenDisplayRegisterMirror, a);
            if (a == 0x0F) {
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
            }
            return;
        }
        case 0x02: {
            // CODE_20C860: the player walks in from the left, to X $20.
            const unsigned lo = R8(kPlayerXLo) + 1u;
            W8(kPlayerXLo, static_cast<uint8_t>(lo));
            W8(kPlayerXHi, static_cast<uint8_t>(R8(kPlayerXHi) + (lo >> 8)));
            const uint32_t x = (R8(Ram::Global_FrameCounter) & 0x0C) >> 2;
            W8(kPlayerPose, R8(kDATA_20BB22 + x));
            CheckWhichTitleScreenPlayerTilesAreOffScreen(0x00);
            if (R8(kPlayerXLo) == 0x20) {
                W8(kPlayerPose, kPlayerPoseStanding);
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
                W8(kTimer1, 0x30);
            }
            return;
        }
        case 0x03: {
            // CODE_20C892: stand, then the music.
            if (R8(kTimer1) == 0x01) {
                W8(kPlayerPose, kPlayerPoseStanding);
                W8(kTimer2, 0x80);
                W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::OverworldMusic_PeachRescued));
            }
            // CODE_20C8A5.
            if (R8(kTimer2) == 0x01) {
                W8(kTimer1, 0x13);
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
            }
            return;
        }
        case 0x04: {
            // CODE_20C8B2: Peach's palette steps in, and in the last eight
            // steps the window opens (two $30-byte slices of the HDMA tables
            // a frame, from $0249 on).
            const uint8_t t = R8(kTimer1);
            if (t != 0) {
                W8(kTimer2, 0x30);
                const uint32_t x = t & 0xFE;
                W8(0xDA, kBank2A);
                const uint16_t palette = R16(kDATA_20C96F + x);
                if (palette != 0) {
                    W16(0xD8, palette);
                    const uint32_t from = (static_cast<uint32_t>(kBank2A) << 16) | palette;
                    for (uint32_t y = 0; y != 0x20; y += 2) {
                        W16(PaletteMirror::LowByte(0x10) + y, R16(from + y));
                    }
                    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
                    // `CPY #$09 / BPL`: from nine frames left.
                    if (Minus(static_cast<uint8_t>(R8(kTimer1) - 0x09))) {
                        uint16_t hx = R16(0x0249);
                        for (uint16_t y = 0; y != 0x0030; y = static_cast<uint16_t>(y + 2)) {
                            W16(Ram::Global_WindowHDMATable1 + hx, R16(kDATA_2AEEB1 + hx));
                            W16(Ram::Global_WindowHDMATable2 + hx, R16(kDATA_2AF031 + hx));
                            hx = static_cast<uint16_t>(hx + 2);
                        }
                        W16(0x0249, hx);
                    }
                }
            }
            // CODE_20C913.
            if (R8(kTimer2) == 0) {
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
                W8(kTimer1, 0x80);
                W8(kPeachPose, kPeachPoseFacing);
            }
            return;
        }
        case 0x05: {
            // CODE_20C983: Peach turns; the two walk to each other.
            const uint8_t t = R8(kTimer1);
            if (t != 0) {
                if (t < 0x60) {
                    W8(kPeachProps, 0x00);
                }
                return;
            }
            // CODE_20C990.
            if (R8(kPlayerXLo) >= 0x68) {
                W8(kPlayerPose, kPlayerPoseStanding);
                W8(kPeachPose, kPeachPoseFacing);
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
                W8(kTimer1, 0xB0);
                return;
            }
            // CODE_20C9A5.
            W8(kTimer2, 0x50);
            W8(kPlayerXLo, static_cast<uint8_t>(R8(kPlayerXLo) + 1));
            W8(kPeachXLo, static_cast<uint8_t>(R8(kPeachXLo) - 1));
            const uint32_t x = (R8(Ram::Global_FrameCounter) & 0x0C) >> 2;
            W8(kPlayerPose, R8(kDATA_20BB22 + x));
            W8(kPeachPose, R8(kDATA_20BB2A + x));
            return;
        }
        case 0x06:
            // CODE_20C9C3: her text box, once the timer is out.
            if (R8(kTimer1) == 0) {
                EndingTextBox_CODE_20C9E0();
            }
            return;
        case 0x07: {
            // CODE_20C9CB (the loop leaves before state 7 runs).
            const uint8_t t = R8(kTimer1);
            W8(Ram::Global_ScreenDisplayRegisterMirror, t);
            if (t == 0) {
                if (R8(kTimer2) == 0) {
                    W8(kState, static_cast<uint8_t>(R8(kState) + 1));
                }
                return;
            }
            W8(kTimer2, 0x10);  // CODE_20C9D8: `STA.w $00A1`
            return;
        }
        default: {
            char what[64];
            std::snprintf(what, sizeof what, "CODE_20C806 state $%02X (past DATA_20C80C)", state);
            BlockingStub(what, "a caller's bug");
        }
    }
}

void Game::EndingTextBox_CODE_20C9E0() {
    // CODE_20C9E0 ($20C9E3): SMB3_ExecutePtr_Absolute on the text box's
    // state through DATA_20C9E6. The rows and letters go into the WRAM
    // stripe table ($1600 index, $1602 table) the VBlank uploads.
    const uint8_t state = R8(kTextBoxState);
    ExecutePtrAbsoluteScratch(kDATA_20C9E6, state);
    const uint32_t table = StripeImageUploadTable::LowByte(0);
    switch (state) {
        case 0x00: {
            // CODE_20CA66: one row of the window a frame.
            uint8_t x = R8(Ram::Global_StripeImageUploadIndexLo);
            W8(table + x, R8(kTextVramHi));
            const uint8_t lo = R8(kTextVramLo);
            W8(table + 1 + x, lo);
            W8(kTextVramLo, static_cast<uint8_t>(lo + 0x20));
            if (lo + 0x20 > 0xFF) {
                W8(kTextVramHi, static_cast<uint8_t>(R8(kTextVramHi) + 1));
            }
            W8(table + 2 + x, 0x00);
            W8(table + 3 + x, kTextBoxRowLengthMinus1);
            W8(Ram::Global_ScratchRAM00, kTextBoxRowLengthMinus1);
            uint8_t y = R8(kPeachTextBoxWindowRowIndex + R8(kTextIndex));
            do {
                W8(table + 4 + x, R8(kPeachTextBoxWindowStripeImage + y));
                ++y;
                ++x;
                W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM00) - 1));
            } while (!Minus(R8(Ram::Global_ScratchRAM00)));
            W8(table + 4 + x, 0xFF);
            x = static_cast<uint8_t>(x + 4);
            W8(Ram::Global_StripeImageUploadIndexLo, x);
            W8(kTextIndex, static_cast<uint8_t>(R8(kTextIndex) + 1));
            if (R8(kTextIndex) >= kPeachTextBoxWindowRows) {
                W8(kTextIndex, R8(kDATA_20CB22));
                W8(kTextVramHi, 0x50);
                W8(kTextVramLo, 0xE9);  // USA ($E7 in the J builds)
                W8(kTextWait, 0x10);
                W8(kTextBoxState, static_cast<uint8_t>(R8(kTextBoxState) + 1));
            }
            return;
        }
        case 0x01: {
            // CODE_20CB23: one letter, $10 frames apart ($01 after a blank);
            // fifteen letters a row, six rows.
            if (R8(kTextWait) != 0) {
                return;
            }
            const uint8_t x = R8(Ram::Global_StripeImageUploadIndexLo);
            const uint8_t y = R8(kTextIndex);
            W8(table + x, R8(kTextVramHi));
            W8(table + 2 + x, 0x00);
            W8(table + 3 + x, 0x01);
            W8(table + 4 + x, R8(kPeachRescuedText + y));
            W8(table + 5 + x, kPeachTextProps);
            W8(table + 6 + x, 0xFF);
            W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(x + 0x06));
            const uint8_t lo = R8(kTextVramLo);
            W8(table + 1 + x, lo);
            W8(kTextIndex, static_cast<uint8_t>(R8(kTextIndex) + 1));
            W8(kTextVramLo, static_cast<uint8_t>(lo + 1));
            // `AND #$1F` tests the address before the INC.
            if ((lo & 0x1F) == 0x17) {
                const unsigned next = R8(kTextVramLo) + 0x11u;
                W8(kTextVramLo, static_cast<uint8_t>(next));
                if (next > 0xFF) {
                    W8(kTextVramHi, static_cast<uint8_t>(R8(kTextVramHi) + 1));
                }
                if (static_cast<uint8_t>(next) == 0xA9) {
                    W8(kTextBoxState, static_cast<uint8_t>(R8(kTextBoxState) + 1));
                    W8(kTimer2, 0x4A);  // USA ($CF in the J builds)
                }
            }
            // CODE_20CB79.
            W8(kTimer1, R8(kPeachRescuedText + y) == kPeachTextBlank ? 0x01 : 0x10);
            return;
        }
        case 0x02:
            // CODE_20CB88: the text's hold, then state 7.
            if (R8(kTimer2) == 0) {
                W8(kTimer1, 0x0F);
                W8(kState, static_cast<uint8_t>(R8(kState) + 1));
            }
            return;
        default: {
            char what[64];
            std::snprintf(what, sizeof what, "CODE_20C9E0 state $%02X (past DATA_20C9E6)", state);
            BlockingStub(what, "a caller's bug");
        }
    }
}

// --- SMB3_ProcessEndingWorldRollcallScreen ($20CB96; line 100916) ------------------

void Game::ProcessEndingWorldRollcallScreen() {
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
    do {
        // CODE_20CB97: the fade out.
        WaitForVBlankDuringCutscene();
        W8(Ram::Global_ScreenDisplayRegisterMirror, static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1));
    } while (R8(Ram::Global_ScreenDisplayRegisterMirror) != 0);
    RollcallSetup_20CBA1();
    do {
        // CODE_20CDFA: the curtain's three frames down, four frames apart
        // (stripe images $58-$5A through $28).
        do {
            WaitForVBlankDuringCutscene();
            W8(kRollB1, static_cast<uint8_t>(R8(kRollB1) - 1));
        } while (!Minus(R8(kRollB1)));
        W8(kRollB1, 0x03);
        W8(0x0028, R8(0xBD));
        W8(0xBD, static_cast<uint8_t>(R8(0xBD) + 1));
    } while (R8(0xBD) != 0x5B);
    // The wait before the curtain goes up ($14:$20 in USA).
    W8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerHi, 0x14);
    W8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerLo, 0x20);  // USA ($78 in the J builds)
    W8(0xBD, 0x00);
    for (;;) {
        // CODE_20CE1E: Layer 1 scrolls down to 0 once.
        WaitForVBlankDuringCutscene();
        if (R8(0xBD) == 0) {
            const uint8_t y = static_cast<uint8_t>(R8(0x0216) - 1);
            W8(0x0216, y);
            if (y == 0) {
                W8(0xBD, static_cast<uint8_t>(R8(0xBD) + 1));
            }
        }
        // CODE_20CE32.
        const uint8_t lo = R8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerLo);
        W8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerLo, static_cast<uint8_t>(lo - 1));
        if (lo != 0) {
            continue;
        }
        W8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerLo, 0x16);
        const uint8_t hi = static_cast<uint8_t>(R8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerHi) - 1);
        W8(Ram::WorldRollcall_WaitBeforeMovingCurtainBackUpTimerHi, hi);
        if (Minus(hi)) {
            break;
        }
    }
    do {
        // CODE_20CE43: the eight worlds.
        WaitForVBlankDuringCutscene();
        RollcallFrame_CODE_20D0B7();
    } while (R8(kRollWorld) != 0x08);
    RollcallTheEndSetup_20CE52();
    do {
        // CODE_20CE85: the curtain comes down.
        WaitForVBlankDuringCutscene();
        W8(0x0216, static_cast<uint8_t>(R8(0x0216) - 1));
    } while (R8(0x0216) != 0);
    W8(Ram::WorldRollcall_WaitBeforeDisplayingTheEndTimer, 0x55);
    do {
        // CODE_20CE94.
        WaitForVBlankDuringCutscene();
        W8(Ram::WorldRollcall_WaitBeforeDisplayingTheEndTimer,
           static_cast<uint8_t>(R8(Ram::WorldRollcall_WaitBeforeDisplayingTheEndTimer) - 1));
    } while (!Minus(R8(Ram::WorldRollcall_WaitBeforeDisplayingTheEndTimer)));
    W8(0x071E, 0x1B);
    W8(kTheEndPropsFade, 0x00);
    DrawTheEnd_CODE_20CEAB();
    // CODE_20CEE2: THE END fades in, its priority rising with it.
    TheEndPalette_CODE_29CFB6();
    W8(kRollB1, 0x03);
    W8(0xBD, 0x03);
    do {
        // CODE_20CEEE.
        WaitForVBlankDuringCutscene();
        FadePalette_CODE_29D09A();
        uint8_t v = static_cast<uint8_t>(R8(kTheEndPropsFade) + 0x03);
        if (v >= 0x30) {
            v = 0x30;
        }
        W8(kTheEndPropsFade, static_cast<uint8_t>(v & 0x30));
        DrawTheEnd_CODE_20CEAB();
        W8(kTheEndPropsFade, v);
    } while (R8(0x02B3) != 0x02);
    W8(Ram::WorldRollcall_WaitBeforeDisplayingPushStartTimer, 0xC0);
    do {
        // CODE_20CF21.
        WaitForVBlankDuringCutscene();
        W8(Ram::WorldRollcall_WaitBeforeDisplayingPushStartTimer,
           static_cast<uint8_t>(R8(Ram::WorldRollcall_WaitBeforeDisplayingPushStartTimer) - 1));
    } while (R8(Ram::WorldRollcall_WaitBeforeDisplayingPushStartTimer) != 0);
    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_OverworldTileReveal));
    for (;;) {
        // CODE_20CF2E: PUSH START, and Start opens the world-select pause
        // menu, which runs every frame from then on until it resets to the
        // SMAS title (its CODE_29EDAC: `JML SMAS_ResetToSMASTitleScreen`).
        WaitForVBlankDuringCutscene();
        if (R8(Ram::WorldRollcall_OpenPauseMenuFlag) == 0) {
            DrawPushStartText();
            const uint8_t x = R8(Ram::Level_Player_CurrentCharacter);
            if (!(R8(Ram::Global_ControllerPress1P1 + x) & (Joy::Start >> 8))) {
                continue;
            }
            for (uint32_t i = 0; i < 0x200; i += 4) {
                W8(OAMBuffer::YDisp(0) + i, 0xF0);
            }
            RunLevelEngine(0x29EBB7, 0x00, 0x00, 0x00);
            W8(Ram::WorldRollcall_OpenPauseMenuFlag, static_cast<uint8_t>(R8(Ram::WorldRollcall_OpenPauseMenuFlag) + 1));
        }
        // CODE_20CF5F.
        RunLevelEngine(0x29EBF7, 0x00, 0x00, 0x00);
    }
}

void Game::RollcallSetup_20CBA1() {
    // $20CBA1-$20CDFC: the roll call's screen, NMI off, up to the curtain.
    WriteNmiTimen(0x00);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x00);
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(Reg::BG1AddressAndSize, 0x02);
    W8(Reg::BG2AddressAndSize, 0x0A);
    W8(Reg::BG3AddressAndSize, 0x13);
    ResetSpriteOAM();
    W8(Ram::Global_ScratchRAM00, 0x5C);
    W8(Ram::Global_ScratchRAM01, 0x00);
    ClearStripesAndVram_CODE_20FA0B();
    // The mini map and the ending's tiles at VRAM $2000, the roll call's
    // sprites (and Mario) at $6000, the Toad house background at $3000.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, 0x2000);
    for (uint32_t ch = 0; ch < 4; ++ch) {
        W16(Dma::Parameters(ch), 0x1801);
    }
    W16(Dma::SourceLo(0), static_cast<uint16_t>(kWorldRollCallMiniMap));
    W16(Dma::SourceLo(1), static_cast<uint16_t>(kUnknownEndingGraphics));
    W16(Dma::SourceLo(2), static_cast<uint16_t>(kRollcallSpritesAndMario));
    W16(Dma::SourceLo(3), static_cast<uint16_t>(kToadHouseBG));
    W8(Dma::SourceBank(0), static_cast<uint8_t>(kWorldRollCallMiniMap >> 16));
    W8(Dma::SourceBank(1), static_cast<uint8_t>(kWorldRollCallMiniMap >> 16));
    W8(Dma::SourceBank(2), static_cast<uint8_t>(kRollcallSpritesAndMario >> 16));
    W8(Dma::SourceBank(3), static_cast<uint8_t>(kToadHouseBG >> 16));
    W16(Dma::SizeLo(0), 0x1000);
    W16(Dma::SizeLo(1), 0x1000);
    W16(Dma::SizeLo(3), 0x1000);
    W16(Dma::SizeLo(2), static_cast<uint16_t>(kRollcallSpritesAndMarioEnd - kRollcallSpritesAndMario));
    W8(Reg::DMAEnable, 0x01);
    W8(Reg::DMAEnable, 0x02);
    W16(Reg::VRAMAddressLo, 0x6000);
    W8(Reg::DMAEnable, 0x04);
    W16(Reg::VRAMAddressLo, 0x3000);
    W8(Reg::DMAEnable, 0x08);
    if (R8(Ram::Level_Player_CurrentCharacter) != 0) {
        // Luigi's sprites over Mario's (the listing's note: Mario's are
        // uploaded first regardless).
        W16(Dma::SourceLo(0), static_cast<uint16_t>(kRollcallSpritesAndLuigi));
        W16(Dma::SourceLo(1), static_cast<uint16_t>(kRollcallSpritesAndLuigi + 0x1000));
        W8(Dma::SourceBank(0), static_cast<uint8_t>(kRollcallSpritesAndLuigi >> 16));
        W8(Dma::SourceBank(1), static_cast<uint8_t>(kRollcallSpritesAndLuigi >> 16));
        W16(Dma::SizeLo(0), 0x1000);
        W16(Dma::SizeLo(1), 0x0800);
        W16(Reg::VRAMAddressLo, 0x6000);
        W8(Reg::DMAEnable, 0x01);
        W16(Reg::VRAMAddressLo, 0x6C00);
        W8(Reg::DMAEnable, 0x02);
    }
    // CODE_20CC7C: world 1's background (5) into $7F0000, and its Layer 2
    // tilemap into $7F2000.
    W8(Ram::Level_Layer2BGFromHeader, 0x05);
    RunBGTilemapBuffer(0x05, 0x00, 0x00);
    RunLevelEngine(0x2A84B0, 0x00, 0x00, 0x00);
    // The low bytes of VRAM $0400-$0FFF to $FF (fixed-source DMAs of $00's
    // $FF, VMAIN 0), twice, overlapping. `STZ.w $2115` and `STZ.w $4304`
    // are 16-bit: they clear $2116 and $4305 too.
    W16(Ram::Global_ScratchRAM00, 0x00FF);
    for (uint16_t vram : {static_cast<uint16_t>(0x0400), static_cast<uint16_t>(0x0800)}) {
        W16(Reg::VRAMAddressIncrementValue, 0x0000);
        W16(Reg::VRAMAddressLo, vram);
        W16(Dma::Parameters(0), 0x1808);
        W16(Dma::SourceLo(0), 0x0000);
        W16(Dma::SourceBank(0), 0x0000);
        W16(Dma::SizeLo(0), 0x0800);
        W8(Reg::DMAEnable, 0x01);
    }
    W8(0x7E3955, 0x01);
    W8(Ram::Global_CurrentRasterEffect, 0x20);
    W8(0x0238, 0x00);
    W8(0x0239, 0x00);
    // CODE_20CCE5: $00-$F4, except $6B-$74 (the RNG).
    for (int x = 0xF4; x >= 0; --x) {
        if (x >= 0x6B && x < 0x75) {
            continue;
        }
        W8(static_cast<uint32_t>(x), 0x00);
    }
    for (int x = 0x15; x >= 0; --x) {
        W8(0x0510 + static_cast<uint32_t>(x), 0x00);
    }
    UploadCurtainTilemap();
    ClearPalettes_CODE_20B097();
    BackdropToFixedColour_CODE_29CE10();
    for (uint32_t x = 0; x < 0x20; x += 2) {
        W16(PaletteMirror::LowByte(0x20) + x, 0x0000);
    }
    // Stripe images $20 (the checker floor) and $1F (the curtain's shadow).
    uint32_t s = static_cast<uint32_t>(kStripeImage20_CheckerFloor) << 1;
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + s));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + s + 1));
    W8(Ram::Global_StripeImageDataBank, kStripeBank20);
    UploadStripeImage();
    W8(0x0216, 0xB0);
    W8(0x0218, 0x00);
    W8(0x0219, 0x00);
    W8(0x021A, 0x00);
    W8(0x021B, 0x00);
    W8(0x7E3955, 0x00);
    s = static_cast<uint32_t>(kStripeImage1F_CurtainShadow) << 1;
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + s));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + s + 1));
    W8(Ram::Global_StripeImageDataBank, kStripeBank20);
    UploadStripeImage();
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Ram::Global_SubScreenLayersMirror, 0x04);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    Decompress(kWorld1To4RollcallLayer1, Ram::WorldRollcall_Layer1World1To4Tilemap);  // WorldRollcallEntry1
    Decompress(kWorld5To8RollcallLayer1, Ram::WorldRollcall_Layer1World5To8Tilemap);  // WorldRollcallEntry2
    W8(Ram::Level_Layer3BGFromHeader, 0x01);
    W8(0x02C1, 0x1E);
    RunLevelSetup(0x22E1C5, 0x1E, 0x00, 0x00);
    auto upload = [this](uint32_t source, uint16_t size, uint16_t vram) {
        W16(Ram::Global_ScratchRAM0D, static_cast<uint16_t>(source));
        W8(Ram::Global_ScratchRAM0F, static_cast<uint8_t>(source >> 16));
        W16(Ram::Global_ScratchRAM0B, size);
        DmaDataToVram(vram);  // SMB3_CopyOfDMADataToVRAM_Main
    };
    upload(kStandardTiles, 0x0800, 0x4400);
    upload(kWorldRollCallMiniMap, 0x1000, 0x4800);
    upload(kToadHouseBG, 0x0800, 0x3C00);
    W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x07);
    W8(0x0245, 0x01);
    LevelTileAnimations();
    WriteNmiTimen(0x81);
    W8(0x02D9, 0x81);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
    W8(0xBD, 0x58);
    W8(Ram::WorldRollcall_WaitBeforeMovingCurtainDownTimer, 0x05);
}

void Game::RollcallTheEndSetup_20CE52() {
    // $20CE52-$20CE87: after world 8 -- the uploads off, the curtain's
    // scroll back to $B0, the fade target's row 7 black, the title's row 7
    // for THE END, and no sprites.
    W8(kRollWorld, 0x00);
    W8(0x02D3, 0x00);
    W8(0x0216, 0xB0);
    W8(0x0217, 0x00);
    for (int x = 0x1E; x >= 0; x -= 2) {
        W16(kFadeTargetPalette + 0xE0 + static_cast<uint32_t>(x), 0x0000);
    }
    BlockMove(kTitleScreenPalette_Row04To07 + 0x40, PaletteMirror::LowByte(0x70), 0x20);
    W8(Ram::Global_UpdateEntirePaletteFlag, static_cast<uint8_t>(R8(Ram::Global_UpdateEntirePaletteFlag) + 1));
    ResetSpriteOAM();
}

void Game::DrawTheEnd_CODE_20CEAB() {
    // CODE_20CEAB ($20CEAE): THE END's four 16x16 tiles, OAM $00-$03.
    for (uint32_t x = 0; x < 4; ++x) {
        const uint32_t y = x * 4;
        W8(OAMBuffer::XDisp(0) + y, static_cast<uint8_t>(((x & 3) << 4) + kTheEndPos));
        W8(OAMBuffer::YDisp(0) + y, kTheEndPos);
        W8(OAMBuffer::Tile(0) + y, static_cast<uint8_t>(((x & 3) << 1) + kTheEndFirstTile));
        W8(OAMBuffer::Prop(0) + y, static_cast<uint8_t>(kTheEndProps | R8(kTheEndPropsFade)));
        W8(OAMTileSizeBuffer::Slot(0) + x, 0x02);
    }
}

void Game::DrawPushStartText() {
    // SMB3_DrawPushStartText_Main ($2AFE63): nine 8x8 letters, OAM $40-$48.
    for (int x = 0x23; x >= 0; --x) {
        W8(OAMBuffer::XDisp(0x40) + static_cast<uint32_t>(x), R8(kPushStartOAMData + static_cast<uint32_t>(x)));
    }
    for (uint32_t i = 0x40; i <= 0x48; ++i) {
        W8(OAMTileSizeBuffer::Slot(i), 0x00);
    }
}

void Game::ClearPalettes_CODE_20B097() {
    // CODE_20B097 ($20B09A): every colour black, then row 0 from
    // DATA_3CAC00 with its colour 0 black too.
    for (int x = 0x1E; x >= 0; x -= 2) {
        for (uint32_t row = 0; row < 0x100; row += 0x10) {
            W16(PaletteMirror::LowByte(row) + static_cast<uint32_t>(x), 0x0000);
        }
    }
    BlockMove(kDATA_3CAC00, PaletteMirror::LowByte(0x00), 0x20);
    W16(PaletteMirror::LowByte(0x00), 0x0000);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

// --- the roll call's frame (CODE_20D0B7, $20D0BA) -------------------------------------

void Game::RollcallFrame_CODE_20D0B7() {
    // SMB3_ExecutePtr_Absolute on WorldRollcall_CurrentState through
    // DATA_20D0C1. States 2 and 5 ask the VBlank for work through $C2
    // (CODE_20CF66): the curtain's rows, then the next world's uploads.
    W8(kRollVBlankRequest, 0x00);
    const uint8_t state = R8(kRollState);
    ExecutePtrAbsoluteScratch(kDATA_20D0C1, state);
    switch (state) {
        case 0x00:
            // CODE_20D0DC: Layer 1 scrolls up two lines a frame to $D0.
            for (int y = 1; y >= 0; --y) {
                W8(0x0216, static_cast<uint8_t>(R8(0x0216) + 1));
                if (R8(0x0216) == 0xD0) {
                    // CODE_20D0EC.
                    W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
                    W8(0x0216, 0x10);
                    W8(0x0217, 0x01);
                    W8(0x0218, 0x00);
                    W8(0x0219, 0x00);
                    return;
                }
            }
            return;
        case 0x01:
            // CODE_20D0FF: seven curtain rows from VRAM $0320.
            W8(0x46, 0x03);
            W8(0x47, 0x20);
            W8(0x44, 0x06);
            W8(0x45, 0x5C);
            W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
            return;
        case 0x02:
            W8(kRollVBlankRequest, 0x01);  // CODE_20D112
            return;
        case 0x03:
            W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));  // CODE_20D0D7 (and two NOPs)
            return;
        case 0x04:
            // CODE_20D146.
            W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
            W8(0x44, 0x0C);
            W8(0x48, 0x00);
            return;
        case 0x05:
            W8(kRollVBlankRequest, 0x02);  // CODE_20D14F
            return;
        case 0x06:
            W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));  // CODE_20D15C
            return;
        case 0x07: RollcallDrawSprites_20D162(); return;
        case 0x08: RollcallFadeIn_CODE_20D1E6(); return;
        case 0x09: RollcallLoadLayer2BG_20D206(); return;
        case 0x0A: RollcallFadeOut_CODE_20D265(); return;
        default: {
            char what[64];
            std::snprintf(what, sizeof what, "CODE_20D0B7 state $%02X (past DATA_20D0C1)", state);
            BlockingStub(what, "a caller's bug");
        }
    }
}

void Game::RollcallTileAnimations_CODE_20D09D() {
    // CODE_20D09D ($20D0A0): the level tile animation's set by the frame
    // counter (restarting its frames when the set changes), then its next
    // upload.
    const uint32_t x = (R8(Ram::Global_FrameCounter) & 0x18) >> 3;
    const uint8_t set = R8(kDATA_21C9DF + x);
    if (set != R8(0x0245)) {
        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
    }
    W8(0x0245, set);
    LevelTileAnimations();
}

void Game::RollcallDrawSprites_20D162() {
    // SMB3_WorldRollCallState07_DrawSprites_Main ($20D162; line 100632): the
    // world's list of 8x16 sprites (two 8x8 OAM entries each), world 4's
    // three colour fixes, then the fade's target palettes (CODE_29CE95).
    ResetSpriteOAM();
    const uint8_t world = R8(kRollWorld);
    // `LDA hi / XBA / LDA lo / REP #$10 / TAX`: X takes all of C.
    uint16_t x = static_cast<uint16_t>((R8(kDATA_22923E + world) << 8) | R8(kDATA_229246 + world));
    uint16_t y = 0;
    auto at = [this](uint16_t i) { return R8((kWorldRollcallSpriteData & 0xFF0000) | static_cast<uint16_t>((kWorldRollcallSpriteData + i) & 0xFFFF)); };
    for (;;) {
        // CODE_20D177.
        uint8_t a = at(x);
        if (a == 0xFF) {
            break;
        }
        W8(OAMBuffer::XDisp(0) + y, a);
        W8(OAMBuffer::XDisp(1) + y, a);
        ++x;
        a = static_cast<uint8_t>(at(x) - 0x10);
        W8(OAMBuffer::YDisp(0) + y, a);
        W8(OAMBuffer::YDisp(1) + y, static_cast<uint8_t>(a + 0x08));
        ++x;
        a = at(x);
        W8(OAMBuffer::Tile(0) + y, a);
        W8(OAMBuffer::Tile(1) + y, static_cast<uint8_t>(a + 1));
        ++x;
        a = at(x);
        W8(OAMBuffer::Prop(0) + y, a);
        W8(OAMBuffer::Prop(1) + y, a);
        ++x;
        W16(OAMTileSizeBuffer::Slot(0) + (y >> 2), 0x0000);
        y = static_cast<uint16_t>(y + 8);
    }
    // CODE_20D1C2.
    if (world == 0x03) {
        W8(OAMBuffer::Prop(0x25), 0x34);
        W8(OAMBuffer::Prop(0x27), 0x34);
        W8(OAMBuffer::Prop(0x29), 0x74);
    }
    W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
    W8(0x49, 0x03);
    RollcallPalettes_CODE_29CE95();
    W8(0x02B3, 0x00);
}

void Game::RollcallFadeIn_CODE_20D1E6() {
    // CODE_20D1E6 ($20D1E9): a fade step in until the pass flips $02B3.
    RollcallTileAnimations_CODE_20D09D();
    FadePalette_CODE_29D09A();
    FadeRows_CODE_29D232();
    if (R8(0x02B3) == 0x02) {
        W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
        W8(kRollTimerHi, 0x0F);
        W8(kRollTimerLo, 0x16);
    }
}

void Game::RollcallLoadLayer2BG_20D206() {
    // SMB3_WorldRollCallState09_LoadLayer2BGAndWait_Main ($20D206; line
    // 100846): hold the screen $0F x $17 frames, and on the way prepare the
    // next world's Layer 2: its background buffer (at timer 2), world 7's
    // extra copy (at 1), the tilemap (at 0, CODE_2A84B0).
    RollcallTileAnimations_CODE_20D09D();
    const uint8_t lo = R8(kRollTimerLo);
    W8(kRollTimerLo, static_cast<uint8_t>(lo - 1));
    if (lo != 0) {
        return;  // BCS CODE_20D25C
    }
    const uint8_t hi = R8(kRollTimerHi);
    if (hi == 0) {
        RunLevelEngine(0x2A84B0, hi, R8(kRollWorld), 0x00);  // CODE_20D24A
    } else if (hi == 1) {
        // CODE_20D22B: world 7's background (buffered at timer 2) moved
        // up $40 bytes in the buffer's first row.
        if (R8(kRollWorld) == 0x06) {
            BlockMove(kBGDataBuffer + 0xF0, kBGDataBuffer + 0xB0, 0xC0);
        }
    } else if (hi == 2) {
        const uint8_t world = R8(kRollWorld);
        const uint8_t bg = R8(kWorldRollcallBG + world);
        W8(Ram::Level_Layer2BGFromHeader, bg);
        if (bg != 0) {
            RunBGTilemapBuffer(bg, world, 0x00);
        }
    }
    // CODE_20D24E.
    W8(kRollTimerLo, 0x16);
    const uint8_t next = static_cast<uint8_t>(R8(kRollTimerHi) - 1);
    W8(kRollTimerHi, next);
    if (!Minus(next)) {
        return;
    }
    W8(kRollState, static_cast<uint8_t>(R8(kRollState) + 1));
    W8(0x49, 0x03);
}

void Game::RollcallFadeOut_CODE_20D265() {
    // CODE_20D265 ($20D268): a fade step out until the pass flips $02B3
    // back; then the next world (state 1), with world 3's colour math.
    RollcallTileAnimations_CODE_20D09D();
    FadePalette_CODE_29D09A();
    FadeRows_CODE_29D232();
    if (R8(0x02B3) != 0) {
        return;
    }
    W8(kRollState, 0x01);
    W8(kRollWorld, static_cast<uint8_t>(R8(kRollWorld) + 1));
    if (R8(kRollWorld) == 0x02) {
        W8(0x021A, 0xEF);
        W8(0x021B, 0x00);
        W8(Ram::Global_MainScreenLayersMirror, 0x17);
        W8(Ram::Global_SubScreenLayersMirror, 0x13);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x64);
        return;
    }
    // CODE_20D29B.
    W8(0x021A, 0x00);
    W8(0x021B, 0x00);
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Ram::Global_SubScreenLayersMirror, 0x04);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData1Mirror + 1, 0x40);
    W8(Ram::Global_FixedColorData1Mirror + 2, 0x80);
}

// --- bank $29: the roll call's palettes -------------------------------------------

void Game::BackdropToFixedColour_CODE_29CE10() {
    // CODE_29CE10 ($29CE10): colour 0 split into the three fixed-colour
    // components ($D8/$DA/$DC, 16-bit stores), and colour 0 black.
    const uint16_t c = R16(PaletteMirror::LowByte(0x00));
    W16(0xDC, c);
    W16(0xD8, static_cast<uint16_t>((c & 0x001F) | 0x0020));
    W16(0xDA, static_cast<uint16_t>(((c >> 5) & 0x001F) | 0x0040));
    const uint16_t swapped = static_cast<uint16_t>((c << 8) | (c >> 8));  // XBA
    W16(0xDC, static_cast<uint16_t>(((swapped >> 2) & 0x001F) | 0x0080));
    W16(PaletteMirror::LowByte(0x00), 0x0000);
    W8(Ram::Global_FixedColorData1Mirror, R8(0xD8));
    W8(Ram::Global_FixedColorData1Mirror + 1, R8(0xDA));
    W8(Ram::Global_FixedColorData1Mirror + 2, R8(0xDC));
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::RollcallPalettes_CODE_29CE95() {
    // CODE_29CE95 ($29CE95): the fade's target for world $4D -- its rows
    // 0-7 (DATA_29CE55), the global sprite rows 8-B, row C (DATA_3C8A20), a
    // world's own row D (DATA_29CE75) and the player's row F in his
    // power-up for that world -- and everything live black but colours 1-7.
    const uint32_t w = static_cast<uint32_t>(R8(kRollWorld)) << 1;
    auto from3C = [](uint16_t address) { return (static_cast<uint32_t>(kPaletteBank3C) << 16) | address; };
    BlockMove(from3C(R16(kDATA_29CE55 + w)), kFadeTargetPalette, 0x100);
    BlockMove(kGlobalSpritePalette_Row08To0C, kFadeTargetPalette + 0x100, 0x80);
    BlockMove(kDATA_3C8A20, kFadeTargetPalette + 0x180, 0x20);
    const uint16_t extra = R16(kDATA_29CE75 + w);
    if (extra != 0) {
        BlockMove(from3C(extra), kFadeTargetPalette + 0x1A0, 0x20);
    }
    // CODE_29CEDF.
    const uint32_t table =
        R8(Ram::Level_Player_CurrentCharacter) != 0 ? kLuigiPaletteDuringWorldRollcall : kMarioPaletteDuringWorldRollcall;
    BlockMove(from3C(R16(table + w)), kFadeTargetPalette + 0x1E0, 0x20);
    for (uint32_t x = 0; x != 0x20; x += 2) {
        for (uint32_t row = 0x10; row < 0x100; row += 0x10) {
            W16(PaletteMirror::LowByte(row) + x, 0x0000);
        }
    }
    for (uint32_t colour : {0x00u, 0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x0Du, 0x0Eu, 0x0Fu}) {
        W16(PaletteMirror::LowByte(colour), 0x0000);
    }
    W16(0x02B7, 0x0000);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::TheEndPalette_CODE_29CFB6() {
    // CODE_29CFB6 ($29CFB6): THE END's fade target (sprite row A), a fresh
    // fade pass, and the target's colour 0 black.
    BlockMove(kGlobalSpritePalette_Row08To0C + 0x40, kFadeTargetPalette + 0x140, 0x20);
    W16(0x02B3, 0x0000);
    W16(kFadeTargetPalette, 0x0000);
    W8(0x02B7, 0x00);  // 8-bit: after SEP #$30
}

void Game::FadeRows_CODE_29D232() {
    // CODE_29D232 ($29D232): the same fade step as CODE_29D09A, with its
    // mask and delta table, over colours 8-$3F (CODE_29D09A does colour 0
    // and rows 4-F).
    W16(0x029A, 0x0000);
    for (uint16_t x = 0x0010; x != 0x0080; x = static_cast<uint16_t>(x + 2)) {
        FadeColour(x);  // CODE_29D23A
    }
}

} // namespace Games::SMB3
