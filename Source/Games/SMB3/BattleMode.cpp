#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// Battle Mode from the title menu (M9, the flow unit): what CODE_2080AE
// jumps to when the menu's third line is picked.
// SMB3_BattleMode_BootUpBattleMode ($20A2D0; listing line 3919, whose
// `;$20A295` is SMASW's) is one blocking flow in bank $20:
//
//  - the setup: VRAM cleared, CODE_25F05A (the level music bank through the
//    SPC700 handshake, tileset $12, the palettes, stage 0), the mode-2
//    scroll's RAM, the stage's level data (BattleModeLevelDataPtrs' first
//    entry) through the level loader, its graphics, columns, tilemaps and
//    palette, then the fade in;
//  - CODE_20A345: the battle music, then a frame at a time
//    SMB3_BattleMode_ProcessBattleMode until it sets $0014;
//  - the round's winner scored, the scroll to the results screen and the
//    results screen (SMB3_BattleMode_ProcessResultsScreen waits on its own);
//  - either `JML SMAS_ResetToSMASTitleScreen` (the cursor on "END") or the
//    scroll back and the next battle (CODE_20A403 -> CODE_20A345).
//
// Every per-frame piece is LevelEngine's (the M9a-d units, bank $25/$26),
// run through RunLevelEngine; the waits are CODE_20801F's. The map's own
// 2-player duel (CODE_2086C5 / CODE_209473) is a different engine
// (CODE_23E190, bank $23) entered through the level loop's code in
// LevelEntry.cpp.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (this part of bank $20 sits $3B above its
// names: CODE_20A345 is $20A380).

namespace Games::SMB3 {

namespace {

// The LevelEngine routines the flow calls (M9a-d).
constexpr uint32_t kCODE_25F05A = 0x25F05A;                  // the mode's init (music bank, tileset, palettes)
constexpr uint32_t kInitializeMode2ScrollingRAM = 0x25F934;  // SMB3_BattleMode_InitializeMode2ScrollingRAM_Main
constexpr uint32_t kLoadSpriteGfx = 0x20AFC3;                // SMB3_BattleMode_LoadSpriteGFX_Main
constexpr uint32_t kLoadGfxTilemapsAndPalette = 0x25F0A6;    // SMB3_BattleMode_LoadGFXTilemapsAndPalette_Main
constexpr uint32_t kFadeIn_CODE_29E29D = 0x29E29D;          // the fade in (it waits)
constexpr uint32_t kProcessBattleMode = 0x26CBB0;            // SMB3_BattleMode_ProcessBattleMode_Main
constexpr uint32_t kUpdateResultsScreen = 0x25F1E1;          // SMB3_BattleMode_UpdateResultsScreenTilemapAndPalette_Main
constexpr uint32_t kScrollIntoResultsScreen = 0x25F956;      // SMB3_BattleMode_ScrollIntoResultsScreen_Main
constexpr uint32_t kResetCoinCounterPalettes = 0x26CC15;     // SMB3_BattleMode_ResetCoinCounterPalettes_Main
constexpr uint32_t kProcessResultsScreen = 0x25F384;         // SMB3_BattleMode_ProcessResultsScreen_Main (it waits)
constexpr uint32_t kScrollIntoBattleScreen = 0x25F9A1;       // SMB3_BattleMode_ScrollIntoBattleScreen_Main

constexpr uint32_t kBattleModeLevelDataPtrs = 0x21A381;  // the stages' level data (dw, bank $21)
constexpr uint32_t kDATA_21C975 = 0x21C975;              // $0739 per tileset

constexpr uint8_t kVramFillTile = 0xBF;     // CODE_20FA18's fill ($00/$01 = $00BF)
constexpr uint8_t kTimerHundreds = 0x04;    // the battle's (unused) timer
constexpr uint8_t kRoundsToWin = 0x05;      // a match is five rounds
constexpr uint8_t kLayerAttributesFill = 0x26;  // $0612 before the first columns

// The stripe image table's entries for the results screen's return
// (SMB3_StripeImageUploadTable[$00-$0E]): the mode-2 scroll's tilemap
// uploads, then the end marker.
constexpr uint16_t kStripe00 = 0x4900;
constexpr uint16_t kStripe07 = 0x5400;
constexpr uint16_t kStripe01And08 = 0x0900;
constexpr uint16_t kStripe02To06 = 0x182D;
constexpr uint16_t kStripe09To0D = 0x1C2D;
constexpr uint16_t kStripeEnd = 0xFFFF;

} // namespace

void Game::BattleModeBootUp() {
    BattleModeSetup_20A2D0();
    // `JSL CODE_29E29D` (the fade in; it waits), then `STA $4200` with $80.
    RunLevelEngine(kFadeIn_CODE_29E29D, 0x00, 0x00, 0x00);
    WriteNmiTimen(0x80);
    for (;;) {
        // CODE_20A345 ($20A380): the music -- Battle Mode's for the first
        // stage, the Hammer Bro encounter's after.
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(R8(Ram::BattleMode_CurrentStage) != 0
                                                          ? Def::LevelMusic_HammerBroEncounter
                                                          : Def::LevelMusic_BattleMode));
        do {
            // CODE_20A351.
            WaitForVBlank_CODE_20801F();
            ResetSpriteOAM();
            RunLevelEngine(kProcessBattleMode, 0x00, 0x00, 0x00);
        } while (R8(0x0014) == 0);
        BattleModeRoundWon_20A39C();
        RunLevelEngine(kUpdateResultsScreen, 0x00, 0x00, 0x00);
        ResetSpriteOAM();
        do {
            // CODE_20A387 ($20A3C2).
            RunLevelEngine(kScrollIntoResultsScreen, 0x00, 0x00, 0x00);
            WaitForVBlank_CODE_20801F();
        } while (R8(0x0014) != 0);
        BattleModeResultsStripes_20A3CE();
        RunLevelEngine(kResetCoinCounterPalettes, 0x00, 0x00, 0x00);
        W8(0x0211, static_cast<uint8_t>(R8(0x0211) + 1));
        W8(0x0014, static_cast<uint8_t>(R8(0x0014) + 1));
        W8(0x0356, 0x00);
        RunLevelEngine(kProcessResultsScreen, 0x00, 0x00, 0x00);
        if (R8(Ram::BattleMode_ResultsScreenCursoPosLo) != 0) {
            // "END": one more frame, then `JML SMAS_ResetToSMASTitleScreen`
            // (the SMAS arm; the standalone game's is SMB3_ResetGame).
            WaitForVBlank_CODE_20801F();
            ExitToShell();
        }
        do {
            // CODE_20A403 ($20A43E): the scroll back to the battle.
            WaitForVBlank_CODE_20801F();
            RunLevelEngine(kScrollIntoBattleScreen, 0x00, 0x00, 0x00);
        } while (R8(0x0014) != 0);
        W8(Ram::BattleMode_CurrentState, 0x00);
        W8(Ram::BattleMode_MariosCoinCount, 0x00);
        W8(Ram::BattleMode_LuigisCoinCount, 0x00);
        // JMP CODE_20A345.
    }
}

void Game::BattleModeSetup_20A2D0() {
    // SMB3_BattleMode_BootUpBattleMode_Main ($20A2D0; line 3919) up to its
    // `JSL CODE_29E29D`: none of it waits (CODE_25F05A's music upload holds
    // the CPU in the SPC700 handshake instead; IdleThroughApuUpload).
    W8(Ram::Global_ScratchRAM01, 0x00);
    W8(Ram::Global_ScratchRAM00, kVramFillTile);
    ClearVram_CODE_20FA18();
    ResetSpriteOAM();
    RunLevelEngine(kCODE_25F05A, 0x00, 0x00, 0x00);
    RunLevelEngine(kInitializeMode2ScrollingRAM, 0x00, 0x00, 0x00);
    WriteNmiTimen(0x00);
    W8(0x020F, 0x11);
    W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
    W8(Ram::Level_TimerHundreds, kTimerHundreds);
    for (uint32_t a : {0x12u, 0x0210u, 0x0211u, 0x13u, 0x0216u, 0x0217u, 0x23u, 0x24u, 0x25u}) {
        W8(a, 0x00);
    }
    W8(0x7E3966, 0x00);
    W8(0x7E3965, 0x00);
    W8(0x7E3964, 0x00);
    // CODE_20A2EC: `STA ($00),y` with $00 = $0500 and Y = $9D, then `DEY /
    // BPL`. Retail quirk, kept: $9C is negative in 8 bits, so the loop ends
    // after its first store and only $059D is cleared (CODE_208691's copy of
    // this loop ends `DEY / BNE` and clears them all).
    W8(Ram::Global_ScratchRAM00, 0x00);
    W8(Ram::Global_ScratchRAM01, 0x05);
    W8(0x0500 + 0x9D, 0x00);
    // The first stage's level data, whatever BattleMode_CurrentStage says.
    W8(Ram::Level_LevelDataPtrLo, R8(kBattleModeLevelDataPtrs));
    W8(Ram::Level_LevelDataPtrHi, R8(kBattleModeLevelDataPtrs + 1));
    W8(Ram::Level_LevelDataPtrBank, static_cast<uint8_t>(kBattleModeLevelDataPtrs >> 16));
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    const uint8_t a = R8(kDATA_21C975 + tileset);
    W8(0x0739, a);
    W8(Ram::Level_ShakeLayer1YOffset, 0x00);
    // JSL SMB3_LoadLevelRoutine_Main with A = $0739's byte, X = $05 (the
    // pointer's high byte) and Y = the tileset.
    RunLevelLoader(a, 0x05, tileset);
    SetMap16TileAttributeDataTable();
    W8(Ram::Global_MainScreenLayersMirror, 0x11);
    W8(Ram::Global_SubScreenLayersMirror, 0x02);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    RunLevelEngine(kLoadSpriteGfx, 0x20, 0x00, 0x00);
    W8(0x0612, kLayerAttributesFill);
    LoadColumns_CODE_209C85();
    RunLevelEngine(kLoadGfxTilemapsAndPalette, 0x00, 0x00, 0x00);
    W8(0x7E3955, 0x00);
}

void Game::BattleModeRoundWon_20A39C() {
    // After the round ($20A39C, CODE_20A351's exit; line 3995): the round
    // goes to player ($078C - 1) EOR 1 -- the coin sound, a round won, and at
    // five rounds a match won, with the 1-up sound.
    const uint8_t x = static_cast<uint8_t>((R8(0x078C) - 1) ^ 0x01);
    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
    const uint8_t rounds = static_cast<uint8_t>(R8(Ram::BattleMode_MariosRoundWinCount + x) + 1);
    W8(Ram::BattleMode_MariosRoundWinCount + x, rounds);
    if (rounds >= kRoundsToWin) {
        W8(Ram::BattleMode_MariosWinCount + x, static_cast<uint8_t>(R8(Ram::BattleMode_MariosWinCount + x) + 1));
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up));
    }
}

void Game::BattleModeResultsStripes_20A3CE() {
    // $20A3CE (CODE_20A387's exit; line 4007): the stripe image table's
    // fifteen entries for the scroll back, as 16-bit stores (the listing's
    // own note: long addressing for no reason).
    W16(StripeImageUploadTable::LowByte(0x00), kStripe00);
    W16(StripeImageUploadTable::LowByte(0x07), kStripe07);
    W16(StripeImageUploadTable::LowByte(0x01), kStripe01And08);
    W16(StripeImageUploadTable::LowByte(0x08), kStripe01And08);
    for (uint32_t i = 0x02; i <= 0x06; ++i) {
        W16(StripeImageUploadTable::LowByte(i), kStripe02To06);
    }
    for (uint32_t i = 0x09; i <= 0x0D; ++i) {
        W16(StripeImageUploadTable::LowByte(i), kStripe09To0D);
    }
    W16(StripeImageUploadTable::LowByte(0x0E), kStripeEnd);
}

} // namespace Games::SMB3
