// SMB2U's ending (M5, docs/SMB2U_PORT_PLAN.md): SMB2U_ProcessTheEnding and
// its three parts, translated at register level on the shared register file
// so the player engine's routines part 1 borrows see the same registers.
//
//   Part 1 (bank $12, lines 8711-9084): the player, freed from Wart's room,
//     runs, jumps onto the cork of the Subcons' vase, pulls it, and the
//     Subcons fly out.
//   Part 2 (bank $12, lines 9085-9800): the four heroes wave from the stage
//     while the Subcons carry Wart off, and the top contributor's name.
//   Part 3 (bank $13, lines 26498-27640): Mario asleep, dreaming; the cast
//     list; Wart's snicker; THE END; and the ending's pause menu.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/SpriteSlots.h"

namespace Games::SMB2U {

namespace {

// ROM tables (SMAS (USA) addresses, Tools/Smb2uIndex/labels.json).
constexpr uint32_t kDATA_1292E5 = 0x1292E5; // part 1's state routines
constexpr uint32_t kDATA_11A3EC = 0x11A3EC; // part 1's starting X of the player and sprites
constexpr uint32_t kDATA_11A3F6 = 0x11A3F6; // ...Y
constexpr uint32_t kDATA_11A400 = 0x11A400; // ...X speed
constexpr uint32_t kDATA_11A40A = 0x11A40A; // ...Y speed
constexpr uint32_t kDATA_11A414 = 0x11A414; // ...$85 (the player's hurt timer and the sprites' $86)
constexpr uint32_t kDATA_11A41E = 0x11A41E; // ...$64 (the Subcons' properties)
constexpr uint32_t kDATA_11A41F = 0x11A41F; // a Subcon's properties (turned round) when it rises
constexpr uint32_t kDATA_11A427 = 0x11A427; // the cork pull's tugs
constexpr uint32_t kDATA_11A42B = 0x11A42B; // the cork's height above the player per tug
constexpr uint32_t kDATA_11A431 = 0x11A431; // each character's gravity in the ending
constexpr uint32_t kDATA_11A435 = 0x11A435; // the Subcons' and cork's tile
constexpr uint32_t kDATA_11A436 = 0x11A436; // ...flipped
constexpr uint32_t kDATA_11A43B = 0x11A43B; // each Subcon's (and the cork's) OAM entry
constexpr uint32_t kDATA_14BFA0 = 0x14BFA0; // part 1's palette rows $10, $40 and $70
constexpr uint32_t kDATA_14BFC0 = 0x14BFC0;
constexpr uint32_t kDATA_14BFE0 = 0x14BFE0;
constexpr uint32_t kDATA_129552 = 0x129553; // part 2's state routines (SMAS: one byte on)
constexpr uint32_t kDATA_14BB00 = 0x14BB00; // part 2's sixteen palette rows
constexpr uint32_t kWavingPlayersOAMData = 0x11AA3E; // SMB2U_WavingPlayersOAMData
constexpr uint32_t kDATA_11AA5E = 0x11AA5E; // the pummelling Subcons' X speed
constexpr uint32_t kDATA_11AA64 = 0x11AA64; // ...their Y speed
constexpr uint32_t kDATA_11AA6A = 0x11AA6A; // Wart's six tiles
constexpr uint32_t kDATA_11AA70 = 0x11AA70; // ...their X offsets
constexpr uint32_t kDATA_11AA76 = 0x11AA76; // ...their Y offsets
constexpr uint32_t kDATA_11AA7C = 0x11AA7C; // the pummelling Subcons' tiles
constexpr uint32_t kDATA_11AA82 = 0x11AA82; // ...their leap beats
constexpr uint32_t kDATA_11AA88 = 0x11AA88; // the waving heroes' arm tiles
constexpr uint32_t kDATA_11AA98 = 0x11AA98; // ...each hero's first arm tile
// The uploads' sources (the operands at $138887, $1388A0 and $1388F5).
constexpr uint32_t kGFX_BG_EndingScreen1 = 0x17B000;
constexpr uint32_t kGFX_EndingScreen2Tiles = 0x19C000;
constexpr uint32_t kGFX_ErrorMessageFont = 0x199800;
constexpr uint32_t kGFX_Sprite_EndingScreen2_1 = 0x17B800;
constexpr uint32_t kGFX_Sprite_EndingScreen2_2 = 0x17C000;
constexpr uint32_t kGFX_AnimatedSleepingMario = 0x1A8000;
constexpr uint32_t kGFX_StaticSleepingMario = 0x19C800;
constexpr uint32_t kGFX_Sprite_EndingScreen3 = 0x1B8000;
// Part 3's tables.
constexpr uint32_t kDATA_11C1A3 = 0x11C1A3; // the breaths' frame lengths
constexpr uint32_t kDATA_11C1B1 = 0x11C1B1; // the stir's frame lengths
constexpr uint32_t kDATA_11C1B8 = 0x11C1B8; // the cast-list breathing's $06C3 values
constexpr uint32_t kDATA_11C1C6 = 0x11C1C6; // the stir's $06C3 values
constexpr uint32_t kDATA_11C133 = 0x11C133; // the thought bubble's OAM $00-$07, frame 1
constexpr uint32_t kDATA_11C153 = 0x11C153; // ...frame 2
constexpr uint32_t kDATA_11C173 = 0x11C173; // its OAM $08-$0D, frame 1
constexpr uint32_t kDATA_11C18B = 0x11C18B; // ...frame 2
constexpr uint32_t kDATA_13E91B = 0x13E91B; // the cast list's state routines
constexpr uint32_t kDATA_13E978 = 0x13E978; // the cast text's fade in (colour $A1)
constexpr uint32_t kDATA_13EE87 = 0x13EE87; // Wart's fade out
constexpr uint32_t kDATA_14BD00 = 0x14BD00; // part 3's sixteen palette rows
constexpr uint32_t kCastListOAMData_PtrLo = 0x14C5BD; // SMB2U_CastListOAMData_*
constexpr uint32_t kCastListOAMData_PtrHi = 0x14C5A0;
constexpr uint32_t kCastListOAMData_PtrBank = 0x14C583;
constexpr uint32_t kCastListOAMData_CastText = 0x14C564;
constexpr uint32_t kCastListOAMData_SnickerFrame1 = 0x14C574;
constexpr uint32_t kCastListOAMData_SnickerFrame2 = 0x14C57A;
constexpr uint32_t kCastListOAMData_TryclydesName = 0x14CB4A;
constexpr uint32_t kCastListOAMData_Wart = 0x14CB6A;
constexpr uint32_t kCastListOAMData_TheEndTextTableIndexes = 0x14CBAE;
constexpr uint32_t kCastListOAMData_TheEndText = 0x14CBD9;
// The ending's pause menu.
constexpr uint32_t kDATA_11BB3C = 0x11BB3C; // its palette row $A0
constexpr uint32_t kDATA_14C42B = 0x14C42B; // its letters' OAM data (USA: $12C bytes)
constexpr uint32_t kDATA_14DCEE = 0x14DCEE; // the window HDMA tables (channel 7)
constexpr uint32_t kDATA_14DCF5 = 0x14DCF5; // ...(channel 3)
constexpr uint32_t kDATA_14DD6E = 0x14DD6E; // the window's first row by step
constexpr uint32_t kDATA_14DD76 = 0x14DD76; // the table's first row
constexpr uint32_t kDATA_14DD78 = 0x14DD78; // the window's last row by step
constexpr uint32_t kDATA_14DD80 = 0x14DD80; // the table's end
constexpr uint32_t kDATA_14DD82 = 0x14DD82; // the window's edges by step
constexpr uint32_t kDATA_15D2F6 = 0x15D2F6; // PUSH START's OAM data

} // namespace

class EndingEngine : SpriteSlots {
public:
    EndingEngine(Game& game, Soup::Bus& bus, Regs* shared) : SpriteSlots(bus, "Ending", shared), game_(game) {}

    void Run() { SMB2U_ProcessTheEnding(); }

private:
    Game& game_;

    // SMB2U_ExecutePtr_Absolute from a JSL whose table is at `table`: the
    // scratch $0A-$0D it leaves, A = the entry's low byte (B its high), the
    // carry of its ASL (clear), Y restored (as SpriteEngine's).
    uint32_t ExecutePtr(uint32_t table, uint8_t index) {
        W8(0x0D, y);
        const uint16_t entry = R16(table + static_cast<uint32_t>(index) * 2);
        W16(0x0A, entry);
        W8(0x0C, static_cast<uint8_t>(table >> 16));
        a = static_cast<uint8_t>(entry);
        b = static_cast<uint8_t>(entry >> 8);
        c = false;
        y = R8(0x0D);
        return (table & 0xFF0000) | entry;
    }

    void Wait12() { game_.WaitForVBlank_EndingPart1And2(Game::FBlank::Keep); }

    // =====================================================================
    // SMB2U_ProcessTheEnding ($11905A)
    // =====================================================================

    void SMB2U_ProcessTheEnding() {
        W8(0x0607, 0x00);
        W8(0x0217, 0x01);
        SMB2U_ProcessEndingPart1();
        game_.WaitForVBlank_Global(Game::FBlank::TurnOn);
        W8(0x0217, 0x00);
        CODE_1190FE();
        UploadEndingPart2Graphics();
        game_.EnableNmi_CODE_11913B();
        game_.WaitForVBlank_Global(Game::FBlank::Keep);
        Inc(0x06BF);
        W8(Ram::Global_MainScreenWindowMaskMirror, 0x00);
        W8(Ram::Global_SubScreenWindowMaskMirror, 0x00);
        SMB2U_ProcessEndingPart2();
        game_.WaitForVBlank_Global(Game::FBlank::TurnOn);
        CODE_1190FE();
        UploadEndingPart3Graphics();
        game_.EnableNmi_CODE_11913B();
        game_.WaitForVBlank_Global(Game::FBlank::Keep);
        Inc(0x06BF);
        SMB2U_ProcessEndingPart3(); // never returns: its menu resets the game
    }

    // CODE_1190FE ($1190A2): NMI off (the mirror's IRQ bits kept).
    void CODE_1190FE() {
        a = 0x30;
        W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, a);
        game_.WriteNmiTimen(0x00);
    }

    // =====================================================================
    // Graphics and palettes
    // =====================================================================

    // SMB2U_UploadEndingPart1Graphics ($138887).
    void UploadEndingPart1Graphics() {
        game_.UploadVram(kGFX_BG_EndingScreen1, 0x0800, 0x3400);
    }
    // SMB2U_UploadEndingPart2Graphics ($1388A0).
    void UploadEndingPart2Graphics() {
        game_.UploadVram(kGFX_EndingScreen2Tiles, 0x0800, 0x2C00);
        game_.UploadVram(kGFX_ErrorMessageFont, 0x0800, 0x3C00);
        game_.UploadVram(kGFX_Sprite_EndingScreen2_1, 0x0800, 0x7C00); // CODE_138AE7
        game_.UploadVram(kGFX_Sprite_EndingScreen2_2, 0x0800, 0x7800);
    }
    // SMB2U_UploadEndingPart3Graphics ($1388F5).
    void UploadEndingPart3Graphics() {
        game_.UploadVram(kGFX_AnimatedSleepingMario, 0x0800, 0x2000);
        game_.UploadVram(kGFX_StaticSleepingMario, 0x1800, 0x2400);
        game_.UploadVram(kGFX_Sprite_EndingScreen3, 0x4000, 0x6000); // CODE_138AE7 ($4000: 4 KB past the file)
    }

    // SMB2U_BufferEndingPart1PaletteData ($13E25B): the backdrop black and
    // rows $10, $40 and $70; the whole palette re-sent (CODE_13DEDC).
    void BufferEndingPart1PaletteData() {
        W16(PaletteMirror::LowByte(0x00), 0x0000);
        for (x = 0x00; x != 0x20; x = static_cast<uint8_t>(x + 2)) {
            W16(PaletteMirror::LowByte(0x10) + x, R16(kDATA_14BFA0 + x));
            W16(PaletteMirror::LowByte(0x40) + x, R16(kDATA_14BFC0 + x));
            W16(PaletteMirror::LowByte(0x70) + x, R16(kDATA_14BFE0 + x));
        }
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // CODE_14D9CD ($14D9CD): part 1's colour math -- the fixed colour
    // $7DE4 (the sky) added to the sprites-and-BG1 main screen through BG2.
    void CODE_14D9CD() {
        W8(Ram::Global_FixedColorData1Mirror, static_cast<uint8_t>((0xE4 & 0x1F) | 0x20));
        W8(Ram::Global_FixedColorData3Mirror, static_cast<uint8_t>(((0x7D & 0x7C) >> 2) | 0x80));
        W8(Ram::Global_FixedColorData2Mirror, static_cast<uint8_t>(((0x7DE4 >> 5) & 0x1F) | 0x40));
        W8(Ram::Global_MainScreenLayersMirror, 0x11);
        W8(Ram::Global_SubScreenLayersMirror, 0x02);
        W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
        a = 0x20;
        W8(Ram::Global_ColorMathSelectAndEnableMirror, a);
    }

    // =====================================================================
    // Part 1: the cork (SMB2U_ProcessEndingPart1, $12920C)
    // =====================================================================

    void SMB2U_ProcessEndingPart1() {
        W8(0xE6, 0x00);
        do { // CODE_12920E: Wart's room fades out
            Wait12();
            CODE_129510();
        } while (R8(0xE6) == 0);
        game_.ResetBGLayerPositions();
        game_.ClearVram_CODE_14F953();
        UploadEndingPart1Graphics();
        BufferEndingPart1PaletteData();
        CODE_14D9CD();
        W8(0x0100, 0x40);
        W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, 0xB0);
        Wait12();
        W8(Ram::Global_StripeImageToUpload, 0x01);
        Wait12();
        W8(0xE5, 0x01);
        W8(Ram::Ending_WaitBeforeGoingToPart2, 0x60);
        a = 0x01;
        W8(Ram::Player_FacingDirection, a);
        W8(0x078D, a);
        W8(Ram::Player_CurrentState, 0x00);
        W8(0x8E, 0x00);
        W8(Ram::Player_PowerJumpCharge, 0x00);
        W8(0xE6, 0x00);
        W8(0x0400, 0x00);
        for (int i = 9; i >= 0; --i) { // CODE_12925C: the player and the nine slots
            x = static_cast<uint8_t>(i);
            W8(Ram::Player_XPosLo + x, R8(kDATA_11A3EC + x));
            W8(Ram::Player_YPosLo + x, R8(kDATA_11A3F6 + x));
            W8(Ram::Player_XSpeed + x, R8(kDATA_11A400 + x));
            W8(Ram::Player_YSpeed + x, R8(kDATA_11A40A + x));
            W8(Ram::Player_HurtTimer + x, R8(kDATA_11A414 + x));
            a = R8(kDATA_11A41E + x);
            W8(0x64 + x, a);
        }
        x = 0xFF;
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x00);
        do { // CODE_12927F: fading in, the player runs on
            Wait12();
            game_.HideOam_CODE_14F9F0();
            CODE_1292C5();
            SMB2U_ProcessCork();
            CODE_129526();
        } while (R8(0xE6) == 0);
        W8(0xE6, 0x00);
        for (;;) { // CODE_129295
            Wait12();
            Inc(Ram::Global_FrameCounter);
            game_.HideOam_CODE_14F9F0();
            CODE_1292C5();
            SMB2U_ProcessCork();
            if (R8(Ram::Ending_WaitBeforeGoingToPart2) != 0) {
                if ((R8(Ram::Global_FrameCounter) & 0x07) != 0) continue;
                a = Dec(Ram::Ending_WaitBeforeGoingToPart2);
                if (Cmp(a, 0x25) == 0) {
                    y = static_cast<uint8_t>(Def::LevelMusic_Ending);
                    W8(Ram::Global_MusicCh1, y);
                }
                continue;
            }
            CODE_129510(); // CODE_1292BD: then fade out
            if (R8(0xE6) != 0) return;
        }
    }

    // CODE_1292C5: the player's timers, drawn where it stands, and part
    // 1's state (DATA_1292E5).
    void CODE_1292C5() {
        if (R8(Ram::Player_WalkingFrameTimer) != 0) Dec(Ram::Player_WalkingFrameTimer);
        if (R8(Ram::Player_PickupAnimationTimer) != 0) Dec(Ram::Player_PickupAnimationTimer); // CODE_1292CB
        W8(Ram::Player_OnScreenPosXLo, R8(Ram::Player_XPosLo)); // CODE_1292D1
        a = R8(Ram::Player_YPosLo);
        W8(Ram::Player_OnScreenPosYLo, a);
        game_.DrawPlayerSprite();
        a = R8(Ram::Ending_FirstPartState);
        const uint32_t routine = ExecutePtr(kDATA_1292E5, a);
        switch (routine & 0xFFFF) {
        case 0x92EF: EndingPart1State00_MoveRight(); return;
        case 0x930B: EndingPart1State01_JumpOntoCork(); return;
        case 0x9337: EndingPart1State02_LandOnCork(); return;
        case 0x9354: EndingPart1State03_PullCork(); return;
        case 0x9376: EndingPart1State04_HopInPlaceAndMoveSubconsIntoPosition(); return;
        default: DispatchOverrun("DATA_1292E5", a);
        }
    }

    // SMB2U_EndingPart1State00_MoveRight ($1292EF): walks right to X $3E
    // (the USA arm), then jumps.
    void EndingPart1State00_MoveRight() {
        game_.Player_CODE_1283D1();
        game_.Player_CODE_1280D2();
        a = R8(Ram::Player_XPosLo);
        if (Cmp(a, 0x3E), !c) return; // CODE_129336
        Inc(Ram::Ending_FirstPartState);
        Inc(Ram::Player_InAirFlag);
        W8(Ram::Player_BasePose, 0x06);
        CODE_129303();
    }
    // CODE_129303: the jump.
    void CODE_129303() {
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0061_Jump);
        W8(Ram::Global_SoundCh2, a);
        game_.Player_CODE_12830B();
    }

    // SMB2U_EndingPart1State01_JumpOntoCork ($12930B): hops along until it
    // comes down on the vase's cork (Y $75-$9F, X $70 on).
    void EndingPart1State01_JumpOntoCork() {
        game_.Player_CODE_1283D1();
        game_.Player_CODE_1280D2();
        CODE_129390();
        game_.Player_UpdatePlayerSpritePosition_Y();
        if (Neg(R8(Ram::Player_YSpeed))) return;
        a = R8(Ram::Player_YPosLo);
        if (Cmp(a, 0xA0), c) {
            W8(Ram::Player_XSpeed, 0x0C);
            CODE_129303();
            return;
        }
        if (Cmp(a, 0x75), !c) return; // CODE_129328
        a = R8(Ram::Player_XPosLo);
        if (Cmp(a, 0x70), !c) return;
        Inc(Ram::Ending_FirstPartState);
        Dec(Ram::Player_InAirFlag);
    }

    // SMB2U_EndingPart1State02_LandOnCork ($129337): walks to X $80 and
    // takes hold of the cork.
    void EndingPart1State02_LandOnCork() {
        game_.Player_CODE_1283D1();
        game_.Player_CODE_1280D2();
        a = R8(Ram::Player_XPosLo);
        if (Cmp(a, 0x80), !c) return;
        Inc(Ram::Ending_FirstPartState);
        Inc(Ram::Player_CarryingSomethingFlag);
        W8(Ram::Player_BasePose, 0x08);
        W8(Ram::Ending_WaitBeforeCorkIsLifted, 0x05);
        a = 0x28;
        W8(Ram::Player_PickupAnimationTimer, a);
    }

    // SMB2U_EndingPart1State03_PullCork ($129354): four tugs, then the cork
    // pops out ($A0) and the player jumps with it.
    void EndingPart1State03_PullCork() {
        if (R8(Ram::Player_PickupAnimationTimer) != 0) return; // CODE_129375
        if (Dec(Ram::Ending_WaitBeforeCorkIsLifted) != 0) {
            y = R8(Ram::Ending_WaitBeforeCorkIsLifted); // CODE_12936E
            a = R8(kDATA_11A427 + y);
            W8(Ram::Player_PickupAnimationTimer, a);
            return;
        }
        Inc(Ram::Ending_FirstPartState);
        Inc(Ram::Player_InAirFlag);
        W8(Ram::Player_BasePose, 0x06);
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UPickupItem));
        a = 0xA0;
        W8(Ram::NorSpr_YSpeed + 0x08, a);
    }

    // SMB2U_EndingPart1State04_HopInPlaceAndMoveSubconsIntoPosition
    // ($129376): the Subcons fly out while the player hops for joy.
    void EndingPart1State04_HopInPlaceAndMoveSubconsIntoPosition() {
        SMB2U_ProcessFlyingSubcons();
        CODE_129390();
        game_.Player_CODE_1283D1();
        game_.Player_UpdatePlayerSpritePosition_Y();
        if (Neg(R8(Ram::Player_YSpeed))) return; // CODE_12938F
        a = R8(Ram::Player_YPosLo);
        if (Cmp(a, 0x80), !c) return;
        game_.Player_CODE_12830B();
    }

    // CODE_129390: gravity, by character.
    void CODE_129390() {
        y = R8(Ram::Player_CharacterGFXSet);
        a = R8(kDATA_11A431 + y);
        c = false;
        Adc(R8(Ram::Player_YSpeed));
        W8(Ram::Player_YSpeed, a);
    }

    // SMB2U_ProcessFlyingSubcons ($12939B): slots 7-0, each Subcon leaving
    // the vase on its own delay (with a whoosh), then rising and floating
    // (turned round once it slows to 8).
    void SMB2U_ProcessFlyingSubcons() {
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x01);; ) { // CODE_12939D
            W8(Ram::NorSpr_CurrentSlotID, x);
            a = R8(Ram::Ending_WaitBeforeSubconExitsVase + x);
            if (a == 0) {
                SMB2U_UpdateSubconSpritePosition(); // CODE_1293AE
                a = R8(Ram::NorSpr_YSpeed + x);
                if (!Neg(static_cast<uint8_t>(a - 0x08))) {
                    W8(Ram::NorSpr_XSpeed + x, 0x00);
                    W8(Ram::NorSpr_YSpeed + x, 0xF9);
                    a = static_cast<uint8_t>(R8(kDATA_11A41F + x) ^ 0x40);
                    W8(Ram::NorSpr_PropertyBits0065 + x, a);
                }
                a = R8(Ram::Global_FrameCounter); // CODE_1293C6
                Asl();
                a &= 0x02;
                W8(Ram::Global_ScratchRAM0F, a);
                SMB2U_DrawSubconsAndCork();
                Inc(Ram::Ending_WaitBeforeSubconExitsVase + x);
            } else if (Cmp(a, 0x01) == 0) {
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UThrow);
                W8(Ram::Global_SoundCh1, a);
            }
            Dec(Ram::Ending_WaitBeforeSubconExitsVase + x); // CODE_1293D2
            if (Neg(--x)) return;
        }
    }

    // SMB2U_ProcessCork ($1293D8): the cork (slot 8) drawn; held, it sits
    // on the player's head by the tug (DATA_11A42B); popped, it flies until
    // it lands between Y $A0 and $DF.
    void SMB2U_ProcessCork() {
        W8(Ram::Global_ScratchRAM0F, 0x04);
        x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot);
        W8(Ram::NorSpr_CurrentSlotID, x);
        SMB2U_DrawSubconsAndCork();
        y = R8(Ram::Ending_WaitBeforeCorkIsLifted);
        if (y != 0) {
            a = R8(kDATA_11A42B + y); // CODE_1293F4
            c = false;
            Adc(R8(Ram::Player_YPosLo));
            W8(Ram::NorSpr_YPosLo + 0x08, a);
            return;
        }
        a = R8(Ram::NorSpr_YPosLo + 0x08);
        if ((Cmp(a, 0xA0), c) && (Cmp(a, 0xE0), !c)) return; // CODE_1293FC
        SMB2U_UpdateEndingSpritePosition_Y(); // CODE_1293F1
    }

    // SMB2U_DrawSubconsAndCork ($1293FD): slot X's one 16x16 tile at its
    // OAM entry (DATA_11A43B), its tile by the flap frame $0F (flipped
    // along with it).
    void SMB2U_DrawSubconsAndCork() {
        y = R8(kDATA_11A43B + x);
        W8(OAMBuffer::YDisp(0) + y, R8(Ram::NorSpr_YPosLo + x));
        W8(OAMBuffer::XDisp(0) + y, R8(Ram::NorSpr_XPosLo + x));
        a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) & 0xC0) | 0x17);
        W8(OAMBuffer::Prop(0) + y, a);
        x = R8(Ram::Global_ScratchRAM0F);
        a &= 0x40;
        a = a != 0 ? R8(kDATA_11A436 + x) : R8(kDATA_11A435 + x); // CODE_12941E / CODE_129421
        W8(OAMBuffer::Tile(0) + y, a);
        W8(OAMTileSizeBuffer::Slot(0) + (y >> 2), 0x02);
        a = 0x02;
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // SMB2U_UpdateEndingSpritePosition ($129880 .Y, then .X): slot X's
    // 4.4 fixed-point speed (plus its offset) into its sub-pixel and pixel
    // positions. The high byte gets the sign but not the carry (LSR $01
    // clears it first) -- the ROM's own bug, kept.
    void SMB2U_UpdateEndingSpritePosition_Y() {
        a = x;
        c = false;
        Adc(0x0A);
        x = a;
        SMB2U_UpdateEndingSpritePosition_X();
    }
    void SMB2U_UpdateEndingSpritePosition_X() {
        a = R8(Ram::NorSpr_XSpeed + x);
        c = false;
        Adc(R8(Ram::NorSpr_XSpeedOffset + x));
        const uint8_t speed = a; // PHA
        W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(speed << 4));
        a = static_cast<uint8_t>(speed >> 4); // PLA / LSR x4
        if (Cmp(a, 0x08), c) a |= 0xF0;
        W8(Ram::Global_ScratchRAM00, a); // CODE_12989D
        y = 0x00;
        Asl();
        if (c) --y;
        W8(Ram::Global_ScratchRAM02, y); // CODE_1298A5
        a = R8(Ram::NorSpr_SubXPos + x);
        c = false;
        Adc(R8(Ram::Global_ScratchRAM01));
        W8(Ram::NorSpr_SubXPos + x, a);
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(R8(Ram::Global_ScratchRAM00));
        W8(Ram::NorSpr_XPosLo + x, a);
        LsrM(Ram::Global_ScratchRAM01);
        a = R8(Ram::NorSpr_XPosHi + x);
        Adc(R8(Ram::Global_ScratchRAM02));
        W8(Ram::NorSpr_XPosHi + x, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // SMB2U_UpdateSubconSpritePosition ($1298C1): moves (X unless held
    // still), and falls by 2 a frame up to $3E.
    void SMB2U_UpdateSubconSpritePosition() {
        if (R8(Ram::NorSpr_DisableHorizontalMovement + x) == 0) SMB2U_UpdateEndingSpritePosition_X();
        SMB2U_UpdateEndingSpritePosition_Y(); // CODE_1298C9
        a = R8(Ram::NorSpr_YSpeed + x);
        if (Neg(a) || (Cmp(a, 0x3E), !c)) {
            Inc(Ram::NorSpr_YSpeed + x); // CODE_1298D4
            Inc(Ram::NorSpr_YSpeed + x);
        }
    }

    // CODE_129510: fade out a step every other frame; $E6 set when black.
    void CODE_129510() {
        if (!Neg(Dec(0xE5))) return; // CODE_129525
        W8(0xE5, 0x01);
        a = static_cast<uint8_t>((R8(Ram::Global_ScreenDisplayRegisteMirror) & 0x0F) - 1);
        if (Neg(a)) {
            Inc(0xE6); // CODE_129523
            return;
        }
        W8(Ram::Global_ScreenDisplayRegisteMirror, a);
    }
    // CODE_129526: fade in a step every other frame; $E6 set at full.
    void CODE_129526() {
        if (!Neg(Dec(0xE5))) return;
        W8(0xE5, 0x01);
        a = static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisteMirror) + 1);
        if (Cmp(a, 0x10) == 0) {
            Inc(0xE6); // CODE_129523
            return;
        }
        W8(Ram::Global_ScreenDisplayRegisteMirror, a);
    }

    // =====================================================================
    // Part 2: the celebration (SMB2U_ProcessEndingPart2, $129432)
    // =====================================================================

    void SMB2U_ProcessEndingPart2() {
        game_.WaitForVBlank_EndingPart1And2(Game::FBlank::TurnOn);
        game_.ResetColorSettings_CODE_14D194();
        game_.ClearVram_CODE_14F953();
        W8(0x0100, 0x40);
        CODE_12953D();
        Wait12();
        W8(Ram::Global_StripeImageToUpload, 0x02);
        Wait12();
        W8(Ram::Global_StripeImageToUpload, 0x03);
        Wait12();
        BufferEndingPart2PaletteData();
        SMB2U_BufferContributerScoresStripeImage();
        Wait12();
        a = 0x00;
        W8(Ram::Ending_Layer1SubconsAnimationTimer, a);
        W8(0xE6, a);
        SMB2U_DrawWavingPlayerCharacters();
        W8(Ram::Player_XPosHi, 0xFF);
        W8(Ram::Player_XPosLo, 0xA0);
        W8(Ram::Player_XSpeed, 0x08);
        W8(Ram::Level_IsHorizontalLevelFlag, 0x01);
        W8(Ram::Global_VCountTimerLo, 0xBE);
        W8(Ram::Ending_Layer1SubconsXPosHi, 0x00);
        W8(Ram::Global_BG1AddressAndSize, 0x00);
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x00);
        for (;;) { // CODE_129486: fade in; the Subcons carry Wart across
            Wait12(); // (then CLI)
            Inc(Ram::Ending_Layer1SubconsAnimationTimer);
            Inc(Ram::Global_FrameCounter);
            SMB2U_DisplayTopContributorsName();
            CODE_129546();
            a = R8(0xE6);
            if (Cmp(a, 0x03), c) break;
            a = R8(Ram::Ending_Layer1SubconsAnimationTimer);
            if (Cmp(a, 0x0A), c) {
                W8(Ram::Ending_Layer1SubconsAnimationTimer, 0x00);
                a = R8(Ram::Ending_Layer1SubconsXPosLo);
                c = true;
                Sbc(0x30);
                W8(Ram::Ending_Layer1SubconsXPosLo, a);
            }
        }
        // CODE_1294AE: the Subcons parade along the top, $2C steps.
        W8(Ram::Global_BG1AddressAndSize, 0x03);
        W8(Ram::Ending_Layer1SubconsXPosLo, 0x00);
        W8(Ram::Ending_Layer1SubconsAnimationTimer, 0x00);
        W8(0x0242, 0x00);
        W8(Ram::Global_StripeImageToUpload, 0x04);
        for (;;) { // CODE_1294BE
            Wait12();
            CODE_12953D();
            Inc(Ram::Ending_Layer1SubconsAnimationTimer);
            SMB2U_DisplayTopContributorsName();
            SMB2U_HandleWavingPlayerCharacters();
            // CODE_1294CE: a 512-iteration delay loop (LDA $00 twice each).
            a = R8(Ram::Global_ScratchRAM00);
            x = 0x00;
            y = 0x00;
            a = static_cast<uint8_t>(0xB0 | R8(Ram::Ending_Layer1SubconsXPosLo));
            W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, a);
            a = R8(Ram::Ending_Layer1SubconsAnimationTimer);
            if (Cmp(a, 0x14), c) {
                W8(Ram::Ending_Layer1SubconsAnimationTimer, 0x00);
                Inc(0x0242);
                W8(Ram::Ending_Layer1SubconsXPosHi, static_cast<uint8_t>(R8(Ram::Ending_Layer1SubconsXPosHi) ^ 0x01));
            }
            a = R8(0x0242); // CODE_1294F5
            if (Cmp(a, 0x2C), !c) continue; // the USA arm
            CODE_129510();
            a = R8(0xE6);
            if (Cmp(a, 0x04), !c) continue;
            W8(Ram::Global_VCountTimerLo, 0xFF);
            W8(Ram::Ending_Layer1SubconsXPosHi, 0x01);
            return;
        }
    }

    // CODE_12953D: NMI, the V-count IRQ and auto-joypad on.
    void CODE_12953D() {
        a = 0xB0;
        W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, a);
    }

    // SMB2U_BufferEndingPart2PaletteData ($13DD8E): all sixteen rows from
    // DATA_14BB00; the whole palette re-sent.
    void BufferEndingPart2PaletteData() {
        for (x = 0x00; x != 0x20; x = static_cast<uint8_t>(x + 2)) {
            for (uint32_t row = 0; row < 16; ++row) {
                W16(PaletteMirror::LowByte(row * 0x10) + x, R16(kDATA_14BB00 + row * 0x20 + x));
            }
        }
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // CODE_129546: part 2's state -- fading in, Wart carried off, then the
    // Subcons pummelling him and celebrating (DATA_129552, at $129553).
    void CODE_129546() {
        game_.HideOam_CODE_14F9F0();
        SMB2U_HandleWavingPlayerCharacters();
        a = R8(0xE6);
        const uint32_t routine = ExecutePtr(kDATA_129552, a);
        switch (routine & 0xFFFF) {
        case 0x9526: CODE_129526(); return;
        case 0x9559: EndingPart2State01_MoveWartsCorpse(); return;
        case 0x95D8: EndingPart2State02_PummelWartAndCelebrate(); return;
        default: DispatchOverrun("DATA_129552", a);
        }
    }

    // SMB2U_EndingPart2State01_MoveWartsCorpse ($129559): Wart (the player's
    // position, six tiles) is carried right, bobbing, until X $120, when
    // the six Subcons below take their positions.
    void EndingPart2State01_MoveWartsCorpse() {
        game_.Player_CODE_1280D2();
        if (R8(Ram::Player_XPosHi) == 0x01 && (Cmp(R8(Ram::Player_XPosLo), 0x20), c)) {
            Inc(0xE6);
            W8(Ram::Global_FrameCounter, 0xA0);
            for (int i = 5; i >= 0; --i) { // CODE_129571
                x = static_cast<uint8_t>(i);
                W8(Ram::NorSpr_XPosLo + x, 0x20);
                W8(Ram::NorSpr_YPosLo + x, 0xA8);
                W8(Ram::NorSpr_XSpeed + x, R8(kDATA_11AA5E + x));
                a = R8(kDATA_11AA64 + x);
                W8(Ram::NorSpr_YSpeed + x, a);
            }
            x = 0xFF;
        }
        y = 0xA0; // CODE_129586
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x38);
        if (a == 0) --y;
        a &= 0x08; // CODE_12958F
        if (a == 0) --y;
        W8(Ram::Player_YPosLo, y); // CODE_129594
        y = 0x70;
        for (int i = 5; i >= 0; --i) { // CODE_12959A
            x = static_cast<uint8_t>(i);
            W8(Ram::Global_ScratchRAM00, 0x00);
            a = R8(Ram::Player_YPosLo);
            c = false;
            Adc(R8(kDATA_11AA76 + x));
            W8(OAMBuffer::YDisp(0) + y, a);
            W8(OAMBuffer::Tile(0) + y, R8(kDATA_11AA6A + x));
            W8(OAMBuffer::Prop(0) + y, 0x2B);
            a = R8(Ram::Player_XPosLo);
            c = false;
            Adc(R8(kDATA_11AA70 + x));
            W8(OAMBuffer::XDisp(0) + y, a);
            a = R8(Ram::Player_XPosHi);
            Adc(0x00);
            if (a != 0) W8(Ram::Global_ScratchRAM00, 0x01);
            a = static_cast<uint8_t>(0x02 | R8(Ram::Global_ScratchRAM00)); // CODE_1295C3
            W8(OAMTileSizeBuffer::Slot(0) + (y >> 2), a);
            y = static_cast<uint8_t>(y + 4);
        }
        x = 0xFF;
    }

    // SMB2U_EndingPart2State02_PummelWartAndCelebrate ($1295D8): six Subcons
    // leap at Wart in turn (each on its own beat, DATA_11AA82) and fly off.
    void EndingPart2State02_PummelWartAndCelebrate() {
        a = R8(Ram::Global_FrameCounter);
        if (a == 0) {
            W8(0x040E, a);
            W8(0x0418, a);
            W8(Ram::Ending_CastListSpriteDataPtrLo, a);
            W8(Ram::Global_FrameCounter, a);
            W8(0x39, 0x6F);
            W8(0x43, 0xE6);
            W8(0x4D, 0xDA);
            Inc(0xE6);
        }
        for (int i = Def::MaxNormalSpriteSlot - 0x03; i >= 0; --i) { // CODE_1295F7
            x = static_cast<uint8_t>(i);
            W8(Ram::NorSpr_CurrentSlotID, x);
            SMB2U_UpdateEndingSpritePosition_X();
            SMB2U_UpdateEndingSpritePosition_Y();
            y = 0xF0;
            a = R8(Ram::Global_FrameCounter);
            if (a == 0) {
                W8(Ram::NorSpr_YPosLo + x, y); // CODE_129612
            } else {
                a &= 0x0F;
                if (Cmp(a, R8(kDATA_11AA82 + x)) == 0) {
                    W8(Ram::NorSpr_XPosLo + x, 0x20);
                    y = 0xA8;
                    W8(Ram::NorSpr_YPosLo + x, y);
                }
            }
            y = static_cast<uint8_t>(x << 3); // CODE_129614
            a = R8(Ram::NorSpr_XPosLo + x);
            if (Cmp(a, 0x80), !c) {
                a = 0xF0;
            } else {
                W8(OAMBuffer::XDisp(0x1C) + y, a); // CODE_129623
                W8(OAMBuffer::XDisp(0x1D) + y, a);
                a = R8(Ram::NorSpr_YPosLo + x);
            }
            W8(OAMBuffer::YDisp(0x1C) + y, a); // CODE_12962B
            if (Cmp(a, 0xF0) != 0) {
                c = false;
                Adc(0x08);
                W8(OAMBuffer::YDisp(0x1D) + y, a);
            }
            a = R8(kDATA_11AA7C + x); // CODE_129638
            W8(OAMBuffer::Tile(0x1C) + y, a);
            a |= 0x10;
            W8(OAMBuffer::Tile(0x1D) + y, a);
            a = 0x23;
            W8(OAMBuffer::Prop(0x1C) + y, a);
            W8(OAMBuffer::Prop(0x1D) + y, a);
            W8(OAMTileSizeBuffer::Slot(0x1C) + (y >> 2), 0x00);
            W8(OAMTileSizeBuffer::Slot(0x1D) + (y >> 2), 0x00);
            a = 0x00;
        }
        x = 0xFF;
    }

    // SMB2U_HandleWavingPlayerCharacters ($12965D): the four heroes on the
    // stage, each waving its arm (two tiles, DATA_11AA88) on its own beat.
    void SMB2U_HandleWavingPlayerCharacters() {
        SMB2U_DrawWavingPlayerCharacters();
        Inc(Ram::Player_WalkBobbingIndex);
        W8(Ram::Global_ScratchRAM00, 0x03);
        W8(Ram::Global_ScratchRAM01, R8(Ram::Player_WalkBobbingIndex));
        y = 0x1C;
        do { // CODE_12966C
            x = R8(Ram::Global_ScratchRAM00);
            x = R8(kDATA_11AA98 + x);
            a = Inc(Ram::Global_ScratchRAM01);
            if (a & 0x10) ++x;
            W8(Ram::Global_ScratchRAM02, 0x01); // CODE_12967B
            do { // CODE_12967F
                a = R8(kDATA_11AA88 + x);
                W8(OAMBuffer::Tile(0x04) + y, a);
                x = static_cast<uint8_t>(x - 2);
                y = static_cast<uint8_t>(y - 4);
            } while (!Neg(Dec(Ram::Global_ScratchRAM02)));
        } while (!Neg(Dec(Ram::Global_ScratchRAM00)));
    }

    // SMB2U_DrawWavingPlayerCharacters ($129694): their eight 16x16 tiles
    // at OAM $04-$0B.
    void SMB2U_DrawWavingPlayerCharacters() {
        for (int i = 0x1F; i >= 0; --i) {
            y = static_cast<uint8_t>(i);
            a = R8(kWavingPlayersOAMData + y);
            W8(OAMBuffer::XDisp(0x04) + y, a);
        }
        y = 0xFF;
        a = 0x02;
        for (uint32_t k = 0x04; k <= 0x0B; ++k) W8(OAMTileSizeBuffer::Slot(k), a);
    }

    // SMB2U_BufferContributerScoresStripeImage ($1296BA): who contributed
    // most (ties all listed, for the name display), and the four counts
    // (in the stripe's order: slots 0, 3, 2, 1) as a stripe at VRAM $2900.
    // Each count is its tens tile (blank $BF) and ones, then a gap whose
    // last word ($14BE, the blank tile) is written without advancing -- so
    // the next count's tens overwrites it unless that tens is blank.
    void SMB2U_BufferContributerScoresStripeImage() {
        W8(Ram::Ending_HighestContributionCount, 0x00);
        for (int i = 3; i >= 0; --i) { // CODE_1296C1
            y = static_cast<uint8_t>(i);
            a = R8(Ram::Player_MariosContributionCount + y);
            if (Cmp(a, R8(Ram::Ending_HighestContributionCount)), c) {
                W8(Ram::Ending_HighestContributionCount, R8(Ram::Player_MariosContributionCount + y));
            }
        }
        x = 0x00;
        for (int i = 3; i >= 0; --i) { // CODE_1296D6
            y = static_cast<uint8_t>(i);
            a = R8(Ram::Player_MariosContributionCount + y);
            if (Cmp(a, R8(Ram::Ending_HighestContributionCount)) == 0) {
                a = y;
                W8(Ram::Ending_TopContributerIDTable + x, a);
                ++x;
            }
        }
        --x;
        W8(Ram::Ending_NumberOfTiedTopContributers, x);
        x = 0x00;
        for (uint8_t v : {0x01, 0x29, 0x00, 0x1B}) {
            W8(StripeImageUploadTable::LowByte(0) + x, v);
            ++x;
        }
        static constexpr uint8_t kOrder[] = {0x00, 0x03, 0x02, 0x01};
        for (unsigned k = 0; k < 4; ++k) {
            y = kOrder[k];
            a = R8(Ram::Player_MariosContributionCount + y);
            CODE_129820();
            a = y;
            if (Cmp(a, 0xBF) != 0) {
                W16(StripeImageUploadTable::LowByte(0) + x, static_cast<uint16_t>(0x1500 | a));
            } else if (k == 0) {
                W16(StripeImageUploadTable::LowByte(0) + x, 0x14BE); // CODE_12971C
            }
            x = static_cast<uint8_t>(x + 2);
            W16(StripeImageUploadTable::LowByte(0) + x, static_cast<uint16_t>(0x1500 | R8(Ram::Global_ScratchRAM01)));
            x = static_cast<uint8_t>(x + 2);
            if (k == 3) break;
            W16(StripeImageUploadTable::LowByte(0) + x, 0x15FF);
            x = static_cast<uint8_t>(x + 2);
            W16(StripeImageUploadTable::LowByte(0) + x, 0x15EF);
            x = static_cast<uint8_t>(x + 2);
            W16(StripeImageUploadTable::LowByte(0) + x, 0x14BE);
        }
        a = 0xFF;
        W8(StripeImageUploadTable::LowByte(0) + x, a);
        W8(Ram::Ending_TopContributersNameDisplayTimer, 0x3C);
    }

    // CODE_129820: A (0-99) as two digit tiles -- Y the tens ($C0-$C9, $BF
    // for none, capped at $C9), $01 the ones.
    void CODE_129820() {
        y = 0xC0;
        while (Cmp(a, 0x0A), c) { // CODE_129822
            Sbc(0x0A);
            ++y;
        }
        a |= 0xC0; // CODE_12982B
        if (Cmp(y, 0xC0) == 0) y = 0xBF;
        if (Cmp(y, 0xCA), c) { // CODE_129833
            y = 0xC9;
            a = 0xC9;
        }
        W8(Ram::Global_ScratchRAM01, a); // CODE_12983B
    }

    // SMB2U_DisplayTopContributorsName ($1297FE): every $3D frames, the
    // next tied top contributor's name (stripe 6 + its ID).
    void SMB2U_DisplayTopContributorsName() {
        if (!Neg(Dec(Ram::Ending_TopContributersNameDisplayTimer))) return; // CODE_12981F
        W8(Ram::Ending_TopContributersNameDisplayTimer, 0x3C);
        y = R8(Ram::Ending_TopContributersNameDisplayLoopCounter);
        a = R8(Ram::Ending_TopContributerIDTable + y);
        c = false;
        Adc(0x06);
        W8(Ram::Global_StripeImageToUpload, a);
        if (Neg(Dec(Ram::Ending_TopContributersNameDisplayLoopCounter))) {
            W8(Ram::Ending_TopContributersNameDisplayLoopCounter, R8(Ram::Ending_NumberOfTiedTopContributers));
        }
    }

    // =====================================================================
    // Part 3 (not yet translated)
    // =====================================================================

    // =====================================================================
    // Part 3: the dream (SMB2U_ProcessEndingPart3, $13E731)
    // =====================================================================

    void Wait3(Game::FBlank mode = Game::FBlank::Keep) { game_.WaitForVBlank_EndingPart3(mode); }

    // Mario asleep: his breathing (DATA_11C1A3 frame lengths) under the
    // thought bubble of the Subcons, four times; then he stirs and the
    // cast list rolls up beside him until THE END, with the ending's pause
    // menu. The loop is endless; the menu resets the game.
    void SMB2U_ProcessEndingPart3() {
        Wait3(Game::FBlank::TurnOn);
        game_.ClearVram_CODE_14F953();
        W8(0x0100, 0x40);
        CODE_13E728();
        Wait3();
        W8(Ram::Global_StripeImageToUpload, 0x01);
        Wait3();
        BufferEndingPart3PaletteData();
        W8(Ram::Ending_ThoughtBubbleAnimationFrameCounter, 0x10);
        W8(Ram::Ending_WaitBeforeThoughtBubbleDisappears, 0x04);
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x00);
        W8(Ram::Ending_ThoughtBubbleAnimationFrame, 0x00);
        W8(Ram::Ending_SleepingMarioAnimationFrame, 0x00);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
        W8(Ram::Global_HDMAEnableMirror, 0x70);
        a = 0x01;
        game_.BufferHDMAGradient(a);
        do { // CODE_13E76C: one breath cycle of the dream
            W8(Ram::Ending_SleepingMarioAnimationLoopCounter, 0x0D);
            W8(Ram::Ending_SleepingMarioAnimationFrame, 0x00);
            game_.SetSleepingMariosAnimationFrame();
            W8(Ram::Ending_SleepingMarioAnimationIndex, 0x01);
            do { // CODE_13E77B
                y = R8(Ram::Ending_SleepingMarioAnimationFrame);
                W8(Ram::Ending_SleepingMarioAnimationFrameCounter, R8(kDATA_11C1A3 + y));
                do { // CODE_13E783
                    if (Neg(Dec(Ram::Ending_ThoughtBubbleAnimationFrameCounter))) {
                        W8(Ram::Ending_ThoughtBubbleAnimationFrameCounter, 0x10);
                        Inc(Ram::Ending_ThoughtBubbleAnimationFrame);
                    }
                    CODE_13E8A4(); // CODE_13E78D
                    a = R8(0xE6);
                    if (Cmp(a, 0x05) == 0) {
                        Wait3(Game::FBlank::TurnOff); // CODE_13E79F
                    } else {
                        CODE_129526(); // CODE_129539: the fade in
                        Wait3();
                    }
                } while (!Neg(Dec(Ram::Ending_SleepingMarioAnimationFrameCounter))); // CODE_13E7A2
                Inc(Ram::Ending_SleepingMarioAnimationFrame);
            } while (!Neg(Dec(Ram::Ending_SleepingMarioAnimationLoopCounter)));
        } while (!Neg(Dec(Ram::Ending_WaitBeforeThoughtBubbleDisappears)));
        // CODE_13E7B4: the bubble goes; the stripes for Mario waking.
        Dec(0xE6);
        W8(Ram::Global_StripeImageToUpload, 0x03);
        game_.HideOam_CODE_14F9F0();
        Wait3();
        for (uint8_t stripe : {0x04, 0x05, 0x06, 0x07}) {
            W8(Ram::Global_StripeImageToUpload, stripe);
            Wait3();
        }
        W8(Ram::Global_StripeImageToUpload, 0x08);
        W16(PaletteMirror::LowByte(0xA1), 0x4480);
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
        Wait3();
        // He stirs (animation 2, DATA_11C1C6/DATA_11C1B1).
        W8(Ram::Ending_SleepingMarioAnimationFrame, 0x00);
        W8(Ram::Ending_SleepingMarioAnimationLoopCounter, 0x06);
        W8(0x14, 0x00);
        W8(Ram::Ending_SleepingMarioAnimationIndex, 0x02);
        game_.SetSleepingMariosAnimationFrame();
        Wait3(Game::FBlank::TurnOff);
        do { // CODE_13E807
            y = R8(Ram::Ending_SleepingMarioAnimationFrame);
            a = R8(kDATA_11C1C6 + y);
            W8(0x06C3, a);
            c = false;
            Adc(0x02);
            W8(0x06C4, a);
            W8(Ram::Global_FrameCounter, R8(kDATA_11C1B1 + y));
            do { // CODE_13E81A
                Wait3();
            } while (!Neg(Dec(Ram::Global_FrameCounter)));
            Inc(Ram::Ending_SleepingMarioAnimationFrame);
        } while (!Neg(Dec(Ram::Ending_SleepingMarioAnimationLoopCounter)));
        W8(Ram::Ending_ThoughtBubbleAnimationFrameCounter, 0x10);
        W8(0x14, 0x01);
        do { // CODE_13E82F: two more breaths
            W8(Ram::Ending_SleepingMarioAnimationFrame, 0x00);
            W8(Ram::Ending_SleepingMarioAnimationLoopCounter, 0x0D);
            W8(Ram::Ending_SleepingMarioAnimationIndex, 0x01);
            game_.SetSleepingMariosAnimationFrame();
            Wait3(Game::FBlank::TurnOff);
            do { // CODE_13E841
                y = R8(Ram::Ending_SleepingMarioAnimationFrame);
                W8(Ram::Global_FrameCounter, R8(kDATA_11C1A3 + y));
                do { // CODE_13E848
                    Wait3();
                } while (!Neg(Dec(Ram::Global_FrameCounter)));
                Inc(Ram::Ending_SleepingMarioAnimationFrame);
            } while (!Neg(Dec(Ram::Ending_SleepingMarioAnimationLoopCounter)));
        } while (!Neg(Dec(0x14)));
        // CODE_13E85C: the cast list, forever.
        SMB2U_DrawCastTextAndInitializeCastListRAM();
        Wait3();
        W8(Ram::Ending_PauseMenuOpenFlag, 0x00);
        W8(Ram::Ending_DisplayPushStartFlag, 0x00);
        W8(Ram::Ending_WaitBeforeDisplayingPushStartTimer, 0xB0);
        for (;;) { // CODE_13E86D
            W8(Ram::Ending_SleepingMarioAnimationFrame, 0x00);
            W8(Ram::Ending_SleepingMarioAnimationLoopCounter, 0x0D);
            game_.SetSleepingMariosAnimationFrame();
            Wait3(Game::FBlank::TurnOff);
            do { // CODE_13E87A
                y = R8(Ram::Ending_SleepingMarioAnimationFrame);
                a = R8(kDATA_11C1B8 + y);
                W8(0x06C3, a);
                c = false;
                Adc(0x02);
                W8(0x06C4, a);
                W8(Ram::Global_FrameCounter, R8(kDATA_11C1A3 + y));
                do { // CODE_13E88D
                    CODE_13E907();
                    Wait3();
                    SMB2U_HandleEndingPauseMenu();
                } while (!Neg(Dec(Ram::Global_FrameCounter)));
                Inc(Ram::Ending_SleepingMarioAnimationFrame);
            } while (!Neg(Dec(Ram::Ending_SleepingMarioAnimationLoopCounter)));
        }
    }

    // CODE_13E728: NMI, the V-count IRQ and auto-joypad on.
    void CODE_13E728() {
        a = 0xB0;
        W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, a);
    }

    // SMB2U_BufferEndingPart3PaletteData ($13DE0D): all sixteen rows from
    // DATA_14BD00; the whole palette re-sent.
    void BufferEndingPart3PaletteData() {
        for (x = 0x00; x != 0x20; x = static_cast<uint8_t>(x + 2)) {
            for (uint32_t row = 0; row < 16; ++row) {
                W16(PaletteMirror::LowByte(row * 0x10) + x, R16(kDATA_14BD00 + row * 0x20 + x));
            }
        }
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // CODE_13E8A4: the thought bubble (OAM $00-$0D), its two frames.
    void CODE_13E8A4() {
        const bool second = (R8(Ram::Ending_ThoughtBubbleAnimationFrame) & 0x01) != 0;
        for (int i = 0x1F; i >= 0; --i) {
            y = static_cast<uint8_t>(i);
            a = R8((second ? kDATA_11C153 : kDATA_11C133) + y);
            W8(OAMBuffer::XDisp(0x00) + y, a);
        }
        for (int i = 0x17; i >= 0; --i) { // CODE_13E8C0
            y = static_cast<uint8_t>(i);
            a = R8((second ? kDATA_11C18B : kDATA_11C173) + y);
            W8(OAMBuffer::XDisp(0x08) + y, a);
        }
        y = 0xFF;
        for (uint32_t k = 0x00; k <= 0x0D; ++k) W8(OAMTileSizeBuffer::Slot(k), 0x00); // CODE_13E8DC
    }

    // CODE_13E907: the cast list's state (DATA_13E91B); its scroll timers
    // $39-$3B count down every other frame.
    void CODE_13E907() {
        a = Inc(0x2E);
        if ((a & 0x01) == 0) {
            Dec(0x39);
            Dec(0x3A);
            Dec(0x3B);
        }
        a = R8(Ram::Ending_CastListState); // CODE_13E915
        const uint32_t routine = ExecutePtr(kDATA_13E91B, a);
        switch (routine & 0xFFFF) {
        case 0xE982: EndingPart3State00_FadeInCast(); return;
        case 0xE9BD: EndingPart3State01_DelayScrolling(); return;
        case 0xE9CC: EndingPart3State02_BeginScrollingUpwards(); return;
        case 0xE9FF: EndingPart3State03_DisplayCastList(); return;
        case 0xED40: EndingPart3State04_InitializeWart(); return;
        case 0xED94: EndingPart3State05_ScrollWartUp(); return;
        case 0xEE41: EndingPart3State06_MakeWartSnicker(); return;
        case 0xEE91: EndingPart3State07_FadeOutWart(); return;
        case 0xEEBC: EndingPart3State08_RemovetWartsTiles(); return;
        case 0xEED7: EndingPart3State09_InitializeTheEndText(); return;
        case 0xEEED: EndingPart3State0A_DrawTheEndText(); return;
        default: DispatchOverrun("DATA_13E91B", a);
        }
    }

    // SMB2U_SetPointerForCastListSpriteData ($13E932): the next cast
    // member's OAM data.
    void SMB2U_SetPointerForCastListSpriteData() {
        const uint8_t savedX = x; // PHX
        x = R8(Ram::Ending_CastListSpriteIndex);
        W8(Ram::Ending_CastListSpriteDataPtrLo, R8(kCastListOAMData_PtrLo + x));
        W8(Ram::Ending_CastListSpriteDataPtrHi, R8(kCastListOAMData_PtrHi + x));
        a = R8(kCastListOAMData_PtrBank + x);
        W8(Ram::Ending_CastListSpriteDataPtrBank, a);
        Inc(Ram::Ending_CastListSpriteIndex);
        x = savedX; // PLX
    }

    // SMB2U_DrawCastTextAndInitializeCastListRAM ($13E94B): "CAST" at OAM
    // $10-$13, the state reset, and $50-$90 filled with $27 (each cast
    // member's scroll delay, read back through $0050,y).
    void SMB2U_DrawCastTextAndInitializeCastListRAM() {
        for (int i = 0x0F; i >= 0; --i) {
            x = static_cast<uint8_t>(i);
            a = R8(kCastListOAMData_CastText + x);
            W8(OAMBuffer::XDisp(0x10) + x, a);
        }
        x = 0xFF;
        a = 0x00;
        for (uint32_t k = 0x10; k <= 0x13; ++k) W8(OAMTileSizeBuffer::Slot(k), a);
        W8(Ram::Ending_GenericCastListTimer, 0x02);
        W8(Ram::Ending_CastListState, 0x00);
        W8(Ram::Ending_CastListPaletteFadeIndex, 0x00);
        for (int i = 0x40; i >= 0; --i) { // CODE_13E96F
            y = static_cast<uint8_t>(i);
            a = 0x27;
            W8(0x0050 + y, a);
        }
        y = 0xFF;
    }

    // The cast text's palette ramp, one step every 3 frames (DATA_13E978
    // in, DATA_13EE87 out).
    bool CastPaletteStep(uint32_t ramp) {
        if (!Neg(Dec(Ram::Ending_GenericCastListTimer))) return false;
        W8(Ram::Ending_GenericCastListTimer, 0x02);
        a = Inc(Ram::Ending_CastListPaletteFadeIndex);
        Asl();
        x = a;
        W16(PaletteMirror::LowByte(0xA1), R16(ramp + x));
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
        a = R8(Ram::Ending_CastListPaletteFadeIndex);
        return Cmp(a, 0x04) == 0;
    }

    // SMB2U_EndingPart3State00_FadeInCast ($13E982).
    void EndingPart3State00_FadeInCast() {
        if (!CastPaletteStep(kDATA_13E978)) return; // CODE_13E9BC
        Inc(Ram::Ending_CastListState);
        W8(Ram::Ending_GenericCastListTimer, 0x80);
        W8(0x1F, 0x60);
        a = 0x01;
        W8(0x35, a);
        W8(0x38, a);
        a = 0x00;
        W8(0x36, a);
        W8(0x37, a);
    }

    // SMB2U_EndingPart3State01_DelayScrolling ($13E9BD).
    void EndingPart3State01_DelayScrolling() {
        if (!Neg(Dec(Ram::Ending_GenericCastListTimer))) return; // CODE_13E9CB
        Inc(Ram::Ending_CastListState);
        W8(Ram::Ending_CastListSpriteIndex, 0x00);
        W8(0x3F, 0x00);
        a = 0x01;
        W8(0x3A, a);
    }

    // SMB2U_EndingPart3State02_BeginScrollingUpwards ($13E9CC): "CAST"
    // rises to Y $10 and goes, then (falling through) the list itself.
    void EndingPart3State02_BeginScrollingUpwards() {
        if (R8(0x2E) & 0x01) {
            a = R8(0x1F);
            c = true;
            Sbc(0x01);
            W8(0x1F, a);
            for (uint32_t k = 0x10; k <= 0x13; ++k) W8(OAMBuffer::YDisp(k), a);
            a = R8(0x1F);
            if (Cmp(a, 0x10) == 0) {
                a = 0xF0;
                for (uint32_t k = 0x10; k <= 0x13; ++k) W8(OAMBuffer::YDisp(k), a);
                Inc(Ram::Ending_CastListState);
                W8(0x38, 0x00);
                W8(0x35, 0x00);
            }
        }
        EndingPart3State03_DisplayCastList(); // CODE_13E9FF
    }

    // One cast member's twelve OAM entries from its data, the first four
    // 16x16 and the rest 8x8.
    void CastMemberOam(uint32_t firstEntry) {
        for (uint32_t k = 0; k < 4; ++k) W8(OAMTileSizeBuffer::Slot(firstEntry + k), 0x02);
        for (uint32_t k = 4; k < 12; ++k) W8(OAMTileSizeBuffer::Slot(firstEntry + k), 0x00);
    }

    // A name row's step up: A is its first entry's Y; `counter` counts its
    // rise (DEC'd). Returns false where the ROM skips the store.
    bool NameRowStep(uint32_t counter) {
        Dec(counter);
        if (Cmp(a, 0xF9) == 0 && R8(counter) != 0xC0) return false;
        return true;
    }

    // SMB2U_EndingPart3State03_DisplayCastList ($13E9FF): three rows of
    // cast members (OAM $10, $20 and $30), each a sprite (two 16x16 tiles)
    // and a name (8x8 tiles), rising every other frame; a row that leaves
    // the top takes the next member once its delay ($39-$3B, reloaded from
    // $0050,y) runs out. The last member (Tryclyde, $1D) ends it with his
    // name at OAM $40 and "CAST" replaced (index $FF).
    void EndingPart3State03_DisplayCastList() {
        // Row 1: the member at OAM $10, its name's blanks at OAM $40.
        if (R8(0x35) == 0 && R8(0x39) == 0) {
            SMB2U_SetPointerForCastListSpriteData();
            for (int i = 0x2F; i >= 0; i -= 4) { // CODE_13EA0C
                y = static_cast<uint8_t>(i);
                W8(OAMBuffer::XDisp(0x10) + y, R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y));
                W8(OAMBuffer::XDisp(0x40) + y, 0x24);
                --y;
                W8(OAMBuffer::XDisp(0x10) + y, R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y));
                W8(OAMBuffer::XDisp(0x40) + y, 0xE9);
                --y;
                W8(OAMBuffer::XDisp(0x10) + y, R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y));
                a = 0xF0;
                W8(OAMBuffer::XDisp(0x40) + y, a);
                --y;
                a = R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y);
                W8(OAMBuffer::XDisp(0x10) + y, a);
                --y;
            }
            CastMemberOam(0x10);
            W8(0x35, 0x01);
            W8(0x1F, 0xC0);
            W8(0x20, 0xD0);
            a = 0xE8;
            W8(0x21, a);
        }
        if (R8(0x36) == 0 && R8(0x3A) == 0) { // CODE_13EA6D: row 2
            SMB2U_SetPointerForCastListSpriteData();
            for (int i = 0x2F; i >= 0; --i) { // CODE_13EA7A
                y = static_cast<uint8_t>(i);
                a = R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y);
                W8(OAMBuffer::XDisp(0x20) + y, a);
            }
            y = 0xFF;
            CastMemberOam(0x20);
            W8(0x36, 0x01);
            W8(0x22, 0xC0);
            W8(0x23, 0xD0);
            a = 0xE8;
            W8(0x24, a);
        }
        if (R8(0x37) == 0 && R8(0x3B) == 0) { // CODE_13EABA: row 3
            SMB2U_SetPointerForCastListSpriteData();
            for (int i = 0x2F; i >= 0; --i) { // CODE_13EAC7
                y = static_cast<uint8_t>(i);
                a = R8(Long(Ram::Ending_CastListSpriteDataPtrLo) + y);
                W8(OAMBuffer::XDisp(0x30) + y, a);
            }
            CastMemberOam(0x30);
            W8(0x37, 0x01);
            W8(0x25, 0xC0);
            W8(0x26, 0xD0);
            y = 0xE8;
            a = R8(Ram::Ending_CastListSpriteIndex);
            if (Cmp(a, 0x1D) == 0) y = 0xE0;
            W8(0x27, y); // CODE_13EB0D
        }
        // CODE_13EB0F: row 1 rises (not while "CAST" is still up).
        if (R8(0x38) == 0 && (R8(0x2E) & 0x01) != 0) { // CODE_13EB16 / CODE_13EB1F
            if (R8(OAMBuffer::YDisp(0x40)) != 0xF0 || R8(OAMBuffer::YDisp(0x10)) != 0xF0) {
                a = R8(0x1F); // CODE_13EB2D
                c = true;
                Sbc(0x01);
                if (a == 0) a = 0xF0;
                W8(0x1F, a); // CODE_13EB36
                for (uint32_t k : {0x10u, 0x11u, 0x40u, 0x41u, 0x42u, 0x43u}) W8(OAMBuffer::YDisp(k), a);
            }
            a = R8(OAMBuffer::YDisp(0x40)); // CODE_13EB4A
            bool step = a != 0xF0;
            if (!step) {
                a = R8(OAMBuffer::YDisp(0x12));
                step = a != 0xF0;
            }
            if (step && NameRowStep(0x20)) { // CODE_13EB58
                a = R8(0x20); // CODE_13EB64
                if (a == 0) {
                    if (R8(Ram::Ending_CastListSpriteIndex) == 0xFF) Inc(Ram::Ending_CastListState);
                    a = 0xF0; // CODE_13EB70
                }
                for (uint32_t k : {0x12u, 0x13u, 0x44u, 0x45u, 0x46u, 0x47u}) W8(OAMBuffer::YDisp(k), a); // CODE_13EB72
            }
            a = R8(OAMBuffer::YDisp(0x14)); // CODE_13EB84
            if (a != 0xF0) {
                Dec(0x21);
                bool store = true;
                if (Cmp(a, 0xF9) == 0) {
                    if (R8(0x21) != 0xC0) {
                        store = false;
                    } else {
                        y = R8(Ram::Ending_CastListSpriteIndex);
                        a = R8(0x0050 + y);
                        W8(0x3A, a);
                    }
                }
                if (store) {
                    a = R8(0x21); // CODE_13EB9E
                    if (a == 0) {
                        W8(0x35, 0x00);
                        if (R8(Ram::Ending_CastListSpriteIndex) == 0xFF) W8(0x35, 0xFF);
                        a = 0xF0; // CODE_13EBAE
                    }
                    for (uint32_t k = 0x14; k <= 0x1B; ++k) W8(OAMBuffer::YDisp(k), a); // CODE_13EBB0
                }
            }
        }
        // CODE_13EBC8: row 2 rises.
        if (R8(0x2E) & 0x01) {
            if (R8(OAMBuffer::YDisp(0x20)) != 0xF0) { // CODE_13EBD1
                a = R8(0x22);
                c = true;
                Sbc(0x01);
                if (a == 0) a = 0xF0;
                W8(0x22, a); // CODE_13EBE1
                W8(OAMBuffer::YDisp(0x20), a);
                W8(OAMBuffer::YDisp(0x21), a);
            }
            a = R8(OAMBuffer::YDisp(0x22)); // CODE_13EBE9
            if (a != 0xF0 && NameRowStep(0x23)) {
                a = R8(0x23); // CODE_13EBFC
                if (a == 0) a = 0xF0;
                W8(OAMBuffer::YDisp(0x22), a); // CODE_13EC02
                W8(OAMBuffer::YDisp(0x23), a);
            }
            a = R8(OAMBuffer::YDisp(0x24)); // CODE_13EC08
            if (a != 0xF0) {
                Dec(0x24);
                bool store = true;
                if (Cmp(a, 0xF9) == 0) {
                    if (R8(0x24) != 0xC0) {
                        store = false;
                    } else {
                        y = R8(Ram::Ending_CastListSpriteIndex);
                        a = R8(0x0050 + y);
                        W8(0x3B, a);
                    }
                }
                if (store) {
                    a = R8(0x24); // CODE_13EC22
                    if (a == 0) {
                        W8(0x36, 0x00);
                        if (R8(Ram::Ending_CastListSpriteIndex) == 0xFF) W8(0x36, 0xFF);
                        a = 0xF0; // CODE_13EC34
                    }
                    for (uint32_t k = 0x24; k <= 0x2B; ++k) W8(OAMBuffer::YDisp(k), a); // CODE_13EC36
                }
            }
        }
        // CODE_13EC4E: row 3 rises.
        if ((R8(0x2E) & 0x01) == 0) return; // CODE_13EC54
        if (R8(OAMBuffer::YDisp(0x30)) != 0xF0) { // CODE_13EC57
            a = R8(0x25);
            c = true;
            Sbc(0x01);
            if (a == 0) a = 0xF0;
            W8(0x25, a); // CODE_13EC67
            W8(OAMBuffer::YDisp(0x30), a);
            W8(OAMBuffer::YDisp(0x31), a);
        }
        a = R8(OAMBuffer::YDisp(0x32)); // CODE_13EC6F
        if (a != 0xF0 && NameRowStep(0x26)) {
            a = R8(0x26); // CODE_13EC82
            if (a == 0) a = 0xF0;
            W8(OAMBuffer::YDisp(0x32), a); // CODE_13EC88
            W8(OAMBuffer::YDisp(0x33), a);
        }
        a = R8(OAMBuffer::YDisp(0x34)); // CODE_13EC8E
        if (a == 0xF0) return;
        Dec(0x27);
        if (Cmp(a, 0xF9) == 0) {
            if (R8(0x27) != 0xC0) return; // BRL CODE_13ED3F
            y = R8(Ram::Ending_CastListSpriteIndex); // CODE_13ECA4
            a = R8(0x0050 + y);
            W8(0x39, a);
        }
        a = R8(Ram::Ending_CastListSpriteIndex); // CODE_13ECAB: Tryclyde, the last
        if (Cmp(a, 0x1D) == 0) {
            a = 0x02;
            W8(OAMTileSizeBuffer::Slot(0x34), a);
            W8(OAMTileSizeBuffer::Slot(0x35), a);
            if (R8(0x27) == 0xA8) W8(0x3F, 0x01);
        }
        a = R8(0x27); // CODE_13ECC3
        if (a == 0) {
            W8(0x37, 0x00);
            if (R8(Ram::Ending_CastListSpriteIndex) == 0xFF) W8(0x37, 0xFF);
            a = 0xF0; // CODE_13ECD3
        }
        for (uint32_t k = 0x34; k <= 0x3B; ++k) W8(OAMBuffer::YDisp(k), a); // CODE_13ECD5
        if (R8(0x3F) == 0) return;
        for (int i = 0x1F; i >= 0; --i) { // CODE_13ECF3: his name
            x = static_cast<uint8_t>(i);
            a = R8(kCastListOAMData_TryclydesName + x);
            W8(OAMBuffer::XDisp(0x40) + x, a);
        }
        x = 0xFF;
        a = 0xE9;
        for (uint32_t k = 0x10; k <= 0x13; ++k) W8(OAMBuffer::Tile(k), a);
        a = 0x24;
        for (uint32_t k = 0x10; k <= 0x13; ++k) W8(OAMBuffer::Prop(k), a);
        a = 0x00;
        for (uint32_t k = 0x40; k <= 0x47; ++k) W8(OAMTileSizeBuffer::Slot(k), a);
        a = 0xC0;
        W8(0x1F, a);
        W8(0x20, a);
        W8(0x3F, 0x00);
        a = 0xFF;
        W8(Ram::Ending_CastListSpriteIndex, a);
    }

    // SMB2U_EndingPart3State04_InitializeWart ($13ED40): Wart (17 entries)
    // below the screen.
    void EndingPart3State04_InitializeWart() {
        for (int i = 0x43; i >= 0; --i) {
            x = static_cast<uint8_t>(i);
            a = R8(kCastListOAMData_Wart + x);
            W8(OAMBuffer::XDisp(0x10) + x, a);
        }
        x = 0xFF;
        a = 0x02;
        for (uint32_t k = 0x10; k <= 0x18; ++k) W8(OAMTileSizeBuffer::Slot(k), a);
        for (uint32_t k = 0x19; k <= 0x20; ++k) W8(OAMTileSizeBuffer::Slot(k), 0x00);
        Inc(Ram::Ending_CastListState);
        W8(0x1F, 0xD0);
        W8(0x20, 0xE0);
        W8(0x21, 0xF0);
        a = 0x08;
        W8(0x22, a);
    }

    // SMB2U_EndingPart3State05_ScrollWartUp ($13ED94): Wart's rows rise
    // every other frame until his head reaches Y $40.
    void EndingPart3State05_ScrollWartUp() {
        if (R8(0x2E) & 0x01) {
            bool done = false;
            if (R8(OAMBuffer::YDisp(0x10)) != 0xF0) { // CODE_13ED9D
                a = R8(0x1F);
                c = true;
                Sbc(0x01);
                if (Cmp(a, 0x40) == 0) {
                    Inc(Ram::Ending_CastListState);
                    done = true;
                } else {
                    W8(0x1F, a); // CODE_13EDB2
                    for (uint32_t k = 0x10; k <= 0x12; ++k) W8(OAMBuffer::YDisp(k), a);
                }
            }
            if (!done) {
                WartRowStep(0x13, 0x20, 0x13, 0x15); // CODE_13EDBD
                WartRowStep(0x16, 0x21, 0x16, 0x18); // CODE_13EDE1
                WartRowStep(0x19, 0x22, 0x19, 0x20); // CODE_13EE05
            }
        }
        W8(0x3D, 0x00); // CODE_13EE38
        W8(0x3C, 0x00);
        a = 0x0C;
        W8(0x3E, a);
    }
    // One of Wart's lower rows: its entries `first`-`last` follow `counter`
    // (hidden at $10), starting once the row above has passed.
    void WartRowStep(uint32_t probe, uint32_t counter, uint32_t first, uint32_t last) {
        a = R8(OAMBuffer::YDisp(probe));
        if (a == 0xF0) return;
        if (!NameRowStep(counter)) return;
        a = R8(counter);
        if (Cmp(a, 0x10) == 0) a = 0xF0;
        for (uint32_t k = first; k <= last; ++k) W8(OAMBuffer::YDisp(k), a);
    }

    // SMB2U_EndingPart3State06_MakeWartSnicker ($13EE41): his face swaps
    // between two frames every 9 frames, twelve times.
    void EndingPart3State06_MakeWartSnicker() {
        if (!Neg(Dec(0x3C))) return; // CODE_13EE86
        W8(0x3C, 0x08);
        if (Neg(Dec(0x3E))) {
            Inc(Ram::Ending_CastListState);
            a = 0x00;
            W8(Ram::Ending_GenericCastListTimer, a);
            W8(Ram::Ending_CastListPaletteFadeIndex, a);
            return;
        }
        y = 0x00; // CODE_13EE58
        x = y;
        a = Inc(0x3D);
        const uint32_t frame = (a & 0x01) ? kCastListOAMData_SnickerFrame2 : kCastListOAMData_SnickerFrame1;
        do { // CODE_13EE63 / CODE_13EE76
            a = R8(frame + x);
            W8(OAMBuffer::Tile(0x10) + y, a);
            y = static_cast<uint8_t>(y + 4);
            ++x;
        } while (Cmp(x, 0x06) != 0);
    }

    // SMB2U_EndingPart3State07_FadeOutWart ($13EE91).
    void EndingPart3State07_FadeOutWart() {
        if (!CastPaletteStep(kDATA_13EE87)) return; // CODE_13EEBB
        Inc(Ram::Ending_CastListState);
        a = 0x02;
        W8(Ram::Ending_GenericCastListTimer, a);
    }

    // SMB2U_EndingPart3State08_RemovetWartsTiles ($13EEBC).
    void EndingPart3State08_RemovetWartsTiles() {
        if (!Neg(Dec(Ram::Ending_GenericCastListTimer))) return; // CODE_13EED6
        y = 0x00;
        a = 0xF0;
        for (int i = 0x16; i >= 0; --i) { // CODE_13EEC6
            W8(OAMBuffer::YDisp(0x10) + y, a);
            y = static_cast<uint8_t>(y + 4);
        }
        x = 0xFF;
        a = 0x30;
        W8(Ram::Ending_GenericCastListTimer, a);
        Inc(Ram::Ending_CastListState);
    }

    // SMB2U_EndingPart3State09_InitializeTheEndText ($13EED7).
    void EndingPart3State09_InitializeTheEndText() {
        if (!Neg(Dec(Ram::Ending_GenericCastListTimer))) return; // CODE_13EEEC
        W8(0x19, 0x00);
        W8(0x1A, 0x00);
        W8(Ram::Ending_TheEndTextAnimationFrame, 0x00);
        W8(Ram::Ending_TheEndTextAnimationFrameCounter, 0x05);
        W8(0x1D, 0x14);
        Inc(Ram::Ending_CastListState);
    }

    // SMB2U_EndingPart3State0A_DrawTheEndText ($13EEED): THE END written a
    // stroke at a time, $2A frames of it (each a run of 8x8 tiles).
    void EndingPart3State0A_DrawTheEndText() {
        a = R8(Ram::Ending_TheEndTextAnimationFrame);
        if (Cmp(a, 0x2A) == 0) return;
        if (!Neg(Dec(Ram::Ending_TheEndTextAnimationFrameCounter))) return;
        W8(Ram::Ending_TheEndTextAnimationFrameCounter, 0x05);
        x = Inc(Ram::Ending_TheEndTextAnimationFrame);
        W8(0x0713, R8(kCastListOAMData_TheEndTextTableIndexes + x));
        a = R8(kCastListOAMData_TheEndTextTableIndexes - 1 + x);
        x = a;
        do { // CODE_13EF0D
            y = R8(kCastListOAMData_TheEndText + 3 + x);
            W8(OAMBuffer::XDisp(0) + y, R8(kCastListOAMData_TheEndText + x));
            W8(OAMBuffer::YDisp(0) + y, R8(kCastListOAMData_TheEndText + 1 + x));
            W8(OAMBuffer::Tile(0) + y, R8(kCastListOAMData_TheEndText + 2 + x));
            W8(OAMBuffer::Prop(0) + y, 0x21);
            y = static_cast<uint8_t>(y >> 2);
            a = 0x00;
            W8(OAMTileSizeBuffer::Slot(0) + y, a);
            x = static_cast<uint8_t>(x + 4);
        } while (Cmp(x, R8(0x0713)) != 0);
    }

    // =====================================================================
    // The ending's pause menu (bank $14)
    // =====================================================================

    // SMB2U_HandleEndingPauseMenu ($14DB62): once THE END is written, PUSH
    // START after $B0 frames; Start opens a two-row menu (RESET / SAVE &
    // QUIT) the way the level's pause menu opens.
    void SMB2U_HandleEndingPauseMenu() {
        a = R8(Ram::Ending_TheEndTextAnimationFrame);
        if (Cmp(a, 0x2A) != 0) return; // CODE_14DB8F
        if (R8(Ram::Ending_PauseMenuOpenFlag) != 0) {
            CODE_14DBD9();
            return;
        }
        if (R8(Ram::Ending_DisplayPushStartFlag) == 0) { // CODE_14DB70
            a = Dec(Ram::Ending_WaitBeforeDisplayingPushStartTimer);
            if (a != 0) return;
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_OverworldTileReveal));
            Inc(Ram::Ending_DisplayPushStartFlag);
        }
        SMB2U_DrawEndingPushStartText(); // CODE_14DB85
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8));
        if (a == 0) return;
        // CODE_14DB90: open the menu.
        W8(Ram::Level_UseVaseInteriorWindowHDMAFlag, 0x00);
        W8(Ram::Global_BlinkingCursorPos, 0x00);
        game_.InitializePauseMenuWindowHDMATable(); // (its RTS copy)
        InitializeEndingPauseMenuWindowingAndColorMathParameters();
        CODE_14DC6B();
        W8(0x0231, 0x00);
        Inc(Ram::Global_HandlePauseMenuGraphicsUploadFlag);
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_LowerVolumeCommand));
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_Pause1));
        W8(0x0774, R8(Ram::Global_BGModeAndTileSizeSetting));
        W8(Ram::Global_BGModeAndTileSizeSetting, 0x01);
        do { // CODE_14DBBA
            game_.WaitForVBlank_Global(Game::FBlank::Keep);
            SMB2U_DrawEndingPauseMenu();
            SMB2U_HandleEndingPauseMenuWindowingAndColorMath();
        } while (R8(0x0232) == 0);
        W8(Ram::Level_UnknownPauseMenuTimer, 0x10);
        W8(0x0211, 0x00);
        W8(Ram::Level_PauseMenuOpenCloseFrameIndex, 0x04);
        Inc(Ram::Ending_PauseMenuOpenFlag);
        CODE_14DBD9();
    }
    // CODE_14DBD9: the open menu -- its cursor, and Start to choose: row 0
    // fades out and resets (CODE_14DBF5), row 1 saves and quits (CODE_14DB29).
    void CODE_14DBD9() {
        SMB2U_HandleEndingPauseMenuWindowingAndColorMath();
        SMB2U_CheckIfEndingPauseMenuCursorShouldMove();
        game_.DrawEndingMenuCursor_CODE_14DC1B();
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8));
        if (a == 0) return;
        a = R8(Ram::Global_BlinkingCursorPos); // CODE_14DBE9
        if (a == 0) {
            // CODE_14DBF5 (its JSL to the RTS routine CODE_14DC1B leaves a
            // byte on the stack each frame -- a retail glitch the reset
            // makes harmless; the port's stack is not the WRAM page).
            W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_Pause1));
            W8(0x0794, 0x25);
            do { // CODE_14DBFF
                game_.DrawEndingMenuCursor_CODE_14DC1B();
                game_.WaitForVBlank_Global(Game::FBlank::Keep);
                a = R8(0x0794);
                Cmp(a, 0x0A);
                if (!c) game_.FadeOutStep_CODE_14D1B2();
            } while (Dec(0x0794) != 0); // CODE_14DC12
            game_.ExitToShell(); // JML SMAS_ResetToSMASTitleScreen_Main
        }
        game_.SaveAndQuit_CODE_14DB29();
    }

    // SMB2U_CheckIfEndingPauseMenuCursorShouldMove ($14DC54): any of Up,
    // Down or Select flips between the two rows.
    void SMB2U_CheckIfEndingPauseMenuCursorShouldMove() {
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) & ((Joy::DPadU | Joy::DPadD | Joy::Select) >> 8));
        if (a == 0) return;
        W8(Ram::Global_BlinkingCursorPos, static_cast<uint8_t>(R8(Ram::Global_BlinkingCursorPos) ^ 0x01));
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
        W8(Ram::Global_BlinkingCursorFrameCounter, 0x00);
    }

    // CODE_14DC6B: the menu's palette row $A0 (DATA_11BB3C).
    void CODE_14DC6B() {
        for (int i = 0x1E; i >= 0; i -= 2) W16(PaletteMirror::LowByte(0xA0) + i, R16(kDATA_11BB3C + i));
        x = 0xFE;
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // SMB2U_InitializeEndingPauseMenuWindowingAndColorMathParameters
    // ($14DC82): the two windows over the $7FF000/$7FF200 tables (channels
    // 7 and 3), no colour math.
    void InitializeEndingPauseMenuWindowingAndColorMathParameters() {
        W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
        W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
        W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x40);
        W8(Reg::BGWindowLogicSettings, 0x00);
        W8(Reg::ColorAndObjectWindowLogicSettings, 0x00);
        W8(Hdma::Parameters(7), 0x41);
        W8(Hdma::Destination(7), static_cast<uint8_t>(Reg::Window1LeftPositionDesignation & 0xFF));
        W16(Hdma::SourceLo(7), static_cast<uint16_t>(kDATA_14DCEE & 0xFFFF));
        W8(Hdma::SourceBank(7), static_cast<uint8_t>(kDATA_14DCEE >> 16));
        W8(Hdma::IndirectSourceBank(7), static_cast<uint8_t>(Ram::Level_PauseMenuWindow1HDMATable >> 16));
        W8(Hdma::Parameters(3), 0x41);
        W8(Hdma::Destination(3), static_cast<uint8_t>(Reg::Window2LeftPositionDesignation & 0xFF));
        W16(Hdma::SourceLo(3), static_cast<uint16_t>(kDATA_14DCF5 & 0xFFFF));
        W8(Hdma::SourceBank(3), static_cast<uint8_t>(kDATA_14DCF5 >> 16));
        W8(Hdma::IndirectSourceBank(3), static_cast<uint8_t>(Ram::Level_PauseMenuWindow2HDMATable >> 16));
        W8(Ram::Global_HDMAEnableMirror, 0x00);
        W8(Ram::Level_PauseMenuOpenCloseFrameIndex, 0x00);
        W8(0x0229, 0x00);
        W8(0x0232, 0x00);
        W8(0x0240, 0x00);
        W8(0x0245, 0x00);
    }

    // SMB2U_HandleEndingPauseMenuWindowingAndColorMath ($14DCFC): the
    // level menu's window rows for the step (DATA_14DD6E-DATA_14DD82), done
    // at once ($0232 set).
    void SMB2U_HandleEndingPauseMenuWindowingAndColorMath() {
        const uint16_t step = static_cast<uint16_t>((R16(Ram::Level_PauseMenuOpenCloseFrameIndex) & 0x00FF) << 1);
        W16(0x0712, R16(kDATA_14DD6E + step));
        W16(0x0714, R16(kDATA_14DD78 + step));
        W16(0x0716, R16(kDATA_14DD82 + step));
        W16(0x0718, R16(kDATA_14DD80));
        for (uint16_t i = R16(kDATA_14DD76); i != R16(0x0718); i = static_cast<uint16_t>(i + 2)) { // CODE_14DD27
            const bool inside = i < R16(0x0714) && i >= R16(0x0712);
            W16(Ram::Level_PauseMenuWindow1HDMATable + i, inside ? R16(0x0716) : 0x00FF);
        }
        for (uint16_t i = 0x0066; i != 0x013A; i = static_cast<uint16_t>(i + 2)) { // CODE_14DD46
            W16(Ram::Level_PauseMenuWindow2HDMATable + i, 0xC43B);
        }
        if (R8(0x0232) == 0) W8(0x0232, 0x01);
        x = 0x3A; // SEP #$30 on X = $013A
        W8(Ram::Global_HDMAEnableMirror, 0xF8); // CODE_14DD60
        a = 0x17;
        W8(Ram::Global_MainScreenLayersMirror, a);
        W8(Ram::Global_MainScreenWindowMaskMirror, a);
    }

    // SMB2U_DrawEndingPauseMenu ($14DE05): the menu's letters as sprites
    // from OAM $0F -- DATA_14C42B's five-byte entries, $12C bytes (USA).
    void SMB2U_DrawEndingPauseMenu() {
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(kDATA_14C42B & 0xFFFF));
        W16(Ram::Global_ScratchRAM02, static_cast<uint16_t>(kDATA_14C42B >> 16));
        W16(0x0712, 0x012C);
        uint16_t x16 = 0x0000;
        for (uint16_t y16 = 0x0000; y16 != 0x012C; y16 = static_cast<uint16_t>(y16 + 5)) { // CODE_14DE1B
            W16(OAMBuffer::XDisp(0x0F) + x16, R16(kDATA_14C42B + y16));
            W16(OAMBuffer::Tile(0x0F) + x16, R16(kDATA_14C42B + y16 + 2));
            W8(OAMTileSizeBuffer::Slot(0x0F) + (x16 >> 2), R8(kDATA_14C42B + y16 + 4));
            x16 = static_cast<uint16_t>(x16 + 4);
        }
        x = static_cast<uint8_t>(x16);
        y = 0x2C;
    }

    // SMB2U_DrawEndingPushStartText ($15D31A): PUSH START at OAM $40-$48.
    void SMB2U_DrawEndingPushStartText() {
        for (int i = 0x23; i >= 0; --i) {
            x = static_cast<uint8_t>(i);
            a = R8(kDATA_15D2F6 + x);
            W8(OAMBuffer::XDisp(0x40) + x, a);
        }
        x = 0xFF;
        for (uint32_t k = 0x40; k <= 0x48; ++k) W8(OAMTileSizeBuffer::Slot(k), 0x00);
    }
};

void Game::ProcessTheEnding() {
    endingStarted_ = true; // not in the cartridge (DebugEndingStarted)
    EndingEngine(*this, bus_, &cpu_).Run();
}

} // namespace Games::SMB2U
