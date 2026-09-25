// The level engine's routines, $20975B-$239853 (M6, the spade panel intro;
// see LevelEngine.h): SMB3_ProcessSpadeGameIntro_Main, which the main code
// (CODE_208BED) calls once a frame in a tileset-$0F room until $14 is set --
// the host's drawing (CODE_23934F by $1034), the text box, the message typed
// out a letter at a time, and the unused dice game's states (the roll, the
// reward, the coins flying out, the delay) -- plus SMB3_GiveDiceRollReward_Main
// (bank $20) and CODE_2395C1.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $23 here sits at its labels' names;
// SMB3_GiveDiceRollReward_Main is in bank $20's +$3B region.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21972C = 0x21972C;  // the Toad host's tile Y positions
constexpr uint32_t kDATA_219737 = 0x219737;  // and X positions
constexpr uint32_t kDATA_219742 = 0x219742;  // CODE_2393BC's OAM byte 0 per tile
constexpr uint32_t kDATA_21974C = 0x21974C;  // and byte 3
constexpr uint32_t kDATA_219756 = 0x219756;  // CODE_2393E6's OAM byte 0 per tile
constexpr uint32_t kDATA_219761 = 0x219761;  // and byte 3
constexpr uint32_t kDATA_21976C = 0x21976C;  // CODE_239410's OAM byte 0 per tile
constexpr uint32_t kDATA_219774 = 0x219774;  // and byte 3
constexpr uint32_t kDATA_21977C = 0x21977C;  // the two-tile piece's tile numbers
constexpr uint32_t kDATA_21977E = 0x21977E;  // its property per $1043
constexpr uint32_t kDATA_219782 = 0x219782;  // the message pointers per game type, low
constexpr uint32_t kDATA_21978A = 0x21978A;  // and high (bank $21)
constexpr uint32_t kDATA_219976 = 0x219976;  // CODE_2395C1's $7E397D values
constexpr uint32_t kDATA_21997A = 0x21997A;  // and its $7E3981/$7E397F values
constexpr uint32_t kDATA_21997E = 0x21997E;  // the dice roll's winning parity per game type 1/2
constexpr uint32_t kDATA_219980 = 0x219980;  // and the $069A it sets
// Bank $23: the `dw` tables after each JSL SMB3_ExecutePtr_Absolute.
constexpr uint32_t kDATA_239345 = 0x239356;  // CODE_23934F's host drawing per $1034
constexpr uint32_t kDATA_2394A9 = 0x2394A9;  // the intro's states
constexpr uint32_t kDATA_239779 = 0x239779;  // CODE_239752's coin phases per $0059

} // namespace

// SMB3_GiveDiceRollReward_Main ($20975B; line 2794): one more of card X in the
// current player's card slots; X and Y come back unchanged (through A).
void LevelEngine::SMB3_GiveDiceRollReward_Main() {
    Tya();
    Pha();
    Txa();
    Pha();
    Stz(0x0F);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Cpy(0x00);
    if (Z()) goto CODE_209737;
CODE_20972D:
    Lda(0x0F);
    Clc();
    Adc(0x23);  // SMB3_IndividualPlayerData[$01].ReserveSlots-[$00]
    Sta(0x0F);
    Dey();
    if (!Z()) goto CODE_20972D;
CODE_209737:
    Txa();
    Clc();
    AdcM(0x0F);
    Tax();
    IncM(IndividualPlayerData::CardSlots(0x00) + x);
    Pla();
    Tax();
    Pla();
    Tay();
}

// CODE_23934F ($23934F; line 30216): the host's drawing by $1034.
void LevelEngine::CODE_23934F() {
    Lda(0x1034);
    const uint8_t index = ExecutePtrAbsolute(kDATA_239345);
    switch (index) {
        case 0: CODE_23935E(); return;
        case 1: CODE_239362(); return;
        case 2: CODE_23936B(); return;
        case 3: CODE_23936F(); return;
        default: DispatchOverrun("DATA_239345", index);
    }
}

// CODE_23935E ($23935E; line 30228): the Toad host.
void LevelEngine::CODE_23935E() {
    CODE_239373();
}

// CODE_239362 ($239362; line 30234).
void LevelEngine::CODE_239362() {
    CODE_2393BC();
    LdaImm(0x3F);
    CODE_239410();
}

// CODE_23936B ($23936B; line 30242).
void LevelEngine::CODE_23936B() {
    CODE_2393BC();
}

// CODE_23936F ($23936F; line 30248).
void LevelEngine::CODE_23936F() {
    CODE_2393E6();
}

// CODE_239373 ($239373; line 30256): the spade level's Toad, eleven 8x16
// columns (two 8x8 tiles each) into OAM slots 4 on.
void LevelEngine::CODE_239373() {
    LdaImm(0x94);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x0A);
CODE_23937B:
    Lda(kDATA_219737 + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Sta(OAMBuffer::XDisp(0x05) + y);
    Lda(kDATA_21972C + x);
    Sta(OAMBuffer::YDisp(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x05) + y);
    Lda(0x0A);
    Sta(OAMBuffer::Tile(0x04) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x05) + y);
    LdaImm(0x2A);
    Sta(OAMBuffer::Prop(0x04) + y);
    Sta(OAMBuffer::Prop(0x05) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x04) + y);
    Sta(OAMTileSizeBuffer::Slot(0x05) + y);
    Ply();
    DecM(0x0A);
    DecM(0x0A);
    Tya();
    Clc();
    Adc(0x08);
    Tay();
    Dex();
    if (!N()) goto CODE_23937B;
}

// CODE_2393BC ($2393BC; line 30298): ten tiles from $99 down, into OAM slots
// 4 on (the tile-size bytes are left alone).
void LevelEngine::CODE_2393BC() {
    LdaImm(0x99);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x09);
CODE_2393C4:
    Lda(kDATA_219742 + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(kDATA_21974C + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_2393C4;
}

// CODE_2393E6 ($2393E6; line 30324): eleven tiles from $AF down.
void LevelEngine::CODE_2393E6() {
    LdaImm(0xAF);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x0A);
CODE_2393EE:
    Lda(kDATA_219756 + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(kDATA_219761 + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_2393EE;
}

// CODE_239410 ($239410; line 30350): eight more tiles from A down, after Y's
// OAM offset; from state 2 on, a two-tile piece from $1027 (byte 0) and
// $1026 (byte 3, +8 for the second), $1027 counting down to $60.
void LevelEngine::CODE_239410() {
    Sta(0x0A);
    LdxImm(0x07);
CODE_239414:
    Lda(kDATA_21976C + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(kDATA_219774 + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_239414;
    Lda(Ram::SpadeGame_CurrentState);
    Cmp(0x02);
    if (!C()) return;
    Ldx(0x1043);
    Lda(kDATA_21977E + x);
    Sta(0x0A);
    Lda(Ram::Global_ScratchRAM7E1026);
    Sta(0x0B);
    LdxImm(0x01);
CODE_23944B:
    Lda(Ram::Global_ScratchRAM7E1027);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(kDATA_21977C + x);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0B);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Iny();
    Lda(0x0B);
    Clc();
    Adc(0x08);
    Sta(0x0B);
    Dex();
    if (!N()) goto CODE_23944B;
    Lda(Ram::Global_ScratchRAM7E1027);
    Cmp(0x60);
    if (Z()) return;
    DecM(Ram::Global_ScratchRAM7E1027);
    Lda(Ram::Global_ScratchRAM7E1027);
    Cmp(0x5F);
    if (C()) return;
    LdaImm(0x60);
    Sta(Ram::Global_ScratchRAM7E1027);
}

// SMB3_ProcessSpadeGameIntro_Main ($239486; line 30413): the intro's frame:
// the host, then (from state 7 on) A/X/Y/B skips to the end, then the state.
void LevelEngine::SMB3_ProcessSpadeGameIntro_Main() {
    CODE_23934F();
    Lda(Ram::SpadeGame_CurrentState);
    Cmp(0x07);
    if (!C()) goto CODE_23949E;
    SMB3_CheckIfAXYBArePressed_Main();
    if (!C()) goto CODE_23949E;
    LdaImm(0x09);
    Sta(Ram::SpadeGame_CurrentState);
    LdaImm(0x01);
    Sta(0x14);
CODE_23949E:
    CODE_2394A2();
}

// CODE_2394A2 ($2394A2; line 30429): the intro's state dispatch.
void LevelEngine::CODE_2394A2() {
    Lda(Ram::SpadeGame_CurrentState);
    const uint8_t index = ExecutePtrAbsolute(kDATA_2394A9);
    switch (index) {
        case 0: SMB3_SpadeGameIntroState00_DrawTextBox_Main(); return;
        case 1: SMB3_SpadeGameIntroState01_DisplayText_Main(); return;
        case 2: SMB3_SpadeGameIntroState02_RollDice_Main(); return;
        case 3: CODE_239752(); return;
        case 4: CODE_239853(); return;
        case 5: CODE_2396EB(); return;
        case 6: SMB3_SpadeGameIntroState06_DoNothing_Main(); return;
        case 7: SMB3_SpadeGameIntroState07_DisplayText_Main(); return;
        case 8: SMB3_SpadeGameIntroState08_DelayFadeOut_Main(); return;
        case 9: CODE_2395B1(); return;
        default: DispatchOverrun("DATA_2394A9", index);
    }
}

// SMB3_SpadeGameIntroState00_DrawTextBox_Main ($2394BD; line 30448): opens
// the text box a row a frame ($28), then points [$2E] at the game type's
// message. Types 1 and 2 (the two real games) skip the dice to state 7.
void LevelEngine::SMB3_SpadeGameIntroState00_DrawTextBox_Main() {
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Clc();
    Adc(0x08);
    Sta(0x28);
    IncM(Ram::CardFlipGame_CursorPosIndex);
    Cmp(0x0C);
    if (!Z()) return;
    LdaImm(0x00);
    Sta(0x070F);
    IncM(Ram::SpadeGame_CurrentState);
    Ldy(Ram::SpadeGame_GameType);
    Lda(kDATA_219782 + y);
    Sta(0x2E);
    Lda(kDATA_21978A + y);
    Sta(0x2F);
    LdaImm(0x21);  // #DATA_219782>>16
    Sta(0x30);
    Cpy(0x01);
    if (Z()) goto CODE_2394F2;
    Cpy(0x02);
    if (!Z()) return;
CODE_2394F2:
    LdaImm(0xF8);  // the retail hack that hides the unused dice
    Sta(0x95);
    LdaImm(0x07);
    Sta(Ram::SpadeGame_CurrentState);
}

// SMB3_SpadeGameIntroState08_DelayFadeOut_Main ($2394FC; line 30484): $A0
// frames, then state 9 and $14 ends the intro.
void LevelEngine::SMB3_SpadeGameIntroState08_DelayFadeOut_Main() {
    Lda(0x0711);
    if (!Z()) goto CODE_239506;
    LdaImm(0xA0);
    Sta(0x0711);
CODE_239506:
    DecM(0x0711);
    if (!Z()) return;
    IncM(Ram::SpadeGame_CurrentState);
    LdaImm(0x01);
    Sta(0x14);
}

// SMB3_SpadeGameIntroState01_DisplayText_Main ($239513; line 30502): a letter
// of the message every fourth frame.
void LevelEngine::SMB3_SpadeGameIntroState01_DisplayText_Main() {
    DecM(0x070E);
    if (Z()) { CODE_239519(); return; }
}

// SMB3_SpadeGameIntroState07_DisplayText_Main ($239513; line 30504): the same
// routine under state 7's name.
void LevelEngine::SMB3_SpadeGameIntroState07_DisplayText_Main() {
    SMB3_SpadeGameIntroState01_DisplayText_Main();
}

// CODE_239519 ($239519; line 30510): the next letter: $00 is a new line,
// $FE a blank, $FF the end (the next state; the byte after it into $102A).
// A letter is a one-tile stripe at ($05E7, $05E8).
void LevelEngine::CODE_239519() {
    LdaImm(0x04);
    Sta(0x070E);
CODE_23951E:
    Lda(0x02D4);
    And(0x01);
    if (Z()) goto CODE_23952A;
    LdaImm(Def::Define_SMAS_Sound0060_Stomp7);
    Sta(Ram::Global_SoundCh1);
CODE_23952A:
    Ldy(0x02D4);
    LdaLongY(0x2E);
    if (!Z()) goto CODE_23954D;
    Lda(0x05E8);
    Clc();
    Adc(0x20);
    Tay();
    Lda(0x05E7);
    Adc(0x00);
    Sta(0x05E7);
    Tya();
    And(0xE0);
    Ora(0x04);
    Sta(0x05E8);
    IncM(0x02D4);
    goto CODE_23951E;
CODE_23954D:
    Cmp(0xFF);
    if (Z()) goto CODE_239592;
    Cmp(0xFE);
    if (!Z()) goto CODE_23955C;
    LdyImm(0x00);
    Sty(Ram::Global_SoundCh1);
    goto CODE_23958B;
CODE_23955C:
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Sta(StripeImageUploadTable::LowByte(0x02) + x);
    LdaImm(0x21);
    Sta(StripeImageUploadTable::HighByte(0x02) + x);
    Lda(0x05E7);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Lda(0x05E8);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(0x01) + x);
    LdaImm(0x01);
    Sta(StripeImageUploadTable::HighByte(0x01) + x);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0x03) + x);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x06);
    Sta(Ram::Global_StripeImageUploadIndexLo);
CODE_23958B:
    IncM(0x05E8);
    IncM(0x02D4);
    return;
CODE_239592:
    Lda(Ram::SpadeGame_CurrentState);
    Cmp(0x07);
    if (Z()) goto CODE_2395A1;
    LdaImm(0x78);
    Sta(Ram::Global_ScratchRAM7E1027);
    Sta(Ram::Global_ScratchRAM7E1026);
CODE_2395A1:
    LdaImm(0x00);
    Sta(0x02D4);
    IncM(Ram::SpadeGame_CurrentState);
    Iny();
    LdaLongY(0x2E);
    Sta(Ram::Global_ScratchRAM7E102A);
}

// SMB3_SpadeGameIntroState06_DoNothing_Main ($2395B0; line 30645).
void LevelEngine::SMB3_SpadeGameIntroState06_DoNothing_Main() {
}

// CODE_2395B1 ($2395B1; line 30651): state 9, which only tests (a leftover:
// both branches go to the RTS).
void LevelEngine::CODE_2395B1() {
    Lda(0x1034);
    Cmp(0x01);
    if (!Z()) return;
    Lda(Ram::Global_ScratchRAM7E1027);
    Cmp(0x60);
}

// CODE_2395C1 ($2395C1; line 30668): the map player's position from $1043
// (and bit $0A of his direction). The main code reaches it with a JSR from
// bank $20 (a retail glitch), so the cartridge runs $2095C1 there instead;
// this is the routine as written, under DB = $21.
void LevelEngine::CODE_2395C1() {
    Lda(0x1043);
    Asl();
    Sta(0x00);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x7E3992 + x);
    And(0x0A);
    if (Z()) goto CODE_2395D4;
    IncM(0x00);
CODE_2395D4:
    Ldy(0x00);
    Lda(kDATA_219976 + y);
    Sta(0x7E397D + x);
    Lda(kDATA_21997A + y);
    And(0xF0);
    Sta(0x7E3981 + x);
    Lda(kDATA_21997A + y);
    And(0x0F);
    Sta(0x7E397F + x);
    LdaImm(0x01);
    Sta(0x0713);
}

// SMB3_SpadeGameIntroState02_RollDice_Main ($2395F5; line 30694): the die
// turns every fourth frame until B stops it.
void LevelEngine::SMB3_SpadeGameIntroState02_RollDice_Main() {
    IncM(0x069A);
    Lda(0x069A);
    And(0x03);
    if (!Z()) goto CODE_239612;
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Ina();
    Sta(Ram::SpadeGame_CurrentDiceRoll);
    Cmp(0x06);
    if (!Z()) goto CODE_239612;
    LdaImm(0x00);
    Sta(Ram::SpadeGame_CurrentDiceRoll);
CODE_239612:
    Lda(Ram::Global_ControllerPress1);
    And(Joy::B >> 8);
    if (Z()) { CODE_239657(); return; }
    LdaImm(0x00);
    Sta(0x069A);
    Sta(0x070F);
    LdyImm(0x00);
    Lda(Ram::SpadeGame_GameType);
    Cmp(0x01);
    if (Z()) goto CODE_23962E;
    Iny();
    Cmp(0x02);
    if (!Z()) goto CODE_239647;
CODE_23962E:
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    And(0x01);
    CmpM(kDATA_21997E + y);
    if (!Z()) goto CODE_23963F;
    Lda(kDATA_219980 + y);
    Sta(0x069A);
CODE_23963F:
    LdaImm(0x04);
    Sta(Ram::SpadeGame_CurrentState);
    CODE_239657();
    return;
CODE_239647:
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Tax();
    Cpx(0x02);
    if (!C()) goto CODE_239654;
    Inx();
    Stx(Ram::Global_PointsToGiveLo);
CODE_239654:
    IncM(Ram::SpadeGame_CurrentState);
    CODE_239657();
}

// CODE_239657 ($239657; line 30742): the die, two tiles in OAM slots $3E/$3F
// at ($96, $95).
void LevelEngine::CODE_239657() {
    Lda(0x96);
    Sta(OAMBuffer::XDisp(0x3E));
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x3F));
    Lda(0x95);
    Sta(OAMBuffer::YDisp(0x3E));
    Sta(OAMBuffer::YDisp(0x3F));
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Asl();
    Ora(0x10);
    Sta(OAMBuffer::Tile(0x3E));
    Sta(OAMBuffer::Tile(0x3F));
    LdaImm(0x26);
    Sta(OAMBuffer::Prop(0x3E));
    LdaImm(0xE6);
    Sta(OAMBuffer::Prop(0x3F));
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x3E));
    Sta(OAMTileSizeBuffer::Slot(0x3F));
}

// CODE_2396EB ($2396EB; line 30820): state 5: the die, still turning, falls
// off the bottom under $97's gravity; then state 6 (a win in $069A) or 8.
void LevelEngine::CODE_2396EB() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_239704;
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Ina();
    Sta(Ram::SpadeGame_CurrentDiceRoll);
    Cmp(0x06);
    if (!Z()) goto CODE_239704;
    LdaImm(0x00);
    Sta(Ram::SpadeGame_CurrentDiceRoll);
CODE_239704:
    Lda(0x97);
    Cmp(0x80);
    if (Z()) goto CODE_23970F;
    Sec();
    Sbc(0x08);
    Sta(0x97);
CODE_23970F:
    Lda(0x97);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x00);
    Lda(0x97);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_239723;
    Ora(0xF0);
CODE_239723:
    Sta(0x01);
    Lda(0x98);
    Clc();
    AdcM(0x00);
    Sta(0x98);
    Lda(0x95);
    AdcM(0x01);
    Sta(0x95);
    Lda(0x95);
    Cmp(0xF8);
    if (!C()) return;
    LdaImm(0xF8);
    Sta(0x95);
    LdaImm(0x00);
    Sta(0x97);
    Sta(0x070F);
    Lda(0x069A);
    if (Z()) goto CODE_23974C;
    IncM(Ram::SpadeGame_CurrentState);
    return;
CODE_23974C:
    LdaImm(0x08);
    Sta(Ram::SpadeGame_CurrentState);
}

// CODE_239752 ($239752; line 30883): state 3, the roll's reward: 0 a life, 1
// a card, 2-5 coins flying out (by $0059's phase).
void LevelEngine::CODE_239752() {
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Cmp(0x02);
    if (C()) goto CODE_239772;
    Cmp(0x01);
    if (!Z()) goto CODE_239768;
    LdxImm(0x03);
    SMB3_GiveDiceRollReward_Main();
    IncM(Ram::SpadeGame_CurrentState);
    return;
CODE_239768:
    Ldx(Ram::Level_Player_CurrentCharacter);
    IncM(Ram::Level_Player_MariosLives + x);
    IncM(Ram::SpadeGame_CurrentState);
    return;
CODE_239772:
    Lda(0x0059);
    {
        const uint8_t index = ExecutePtrAbsolute(kDATA_239779);
        switch (index) {
            case 0: CODE_23977D(); return;
            case 1: CODE_2397B1(); return;
            default: DispatchOverrun("DATA_239779", index);
        }
    }
}

// CODE_23977D ($23977D; line 30910): the coins' start: roll + 1 of them at X
// $78, random Y speeds and X speeds.
void LevelEngine::CODE_23977D() {
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Tay();
CODE_239782:
    LdaImm(0x78);
    Sta(0x061F + y);
    Sta(0x062B + y);
    LdxImm(0xF0);
    Lda(Ram::Global_RandomByte02 + y);
    Asl();
    Pha();
    if (!C()) goto CODE_239795;
    LdxImm(0x00);
CODE_239795:
    Txa();
    Sta(0x00);
    Pla();
    And(0x0F);
    OraM(0x00);
    Sta(0x0625 + y);
    Lda(Ram::Global_RandomByte02 + y);
    And(0x07);
    Ora(0xC0);
    Sta(0x0619 + y);
    Dey();
    if (!N()) goto CODE_239782;
    IncM(0x0059);
}

// CODE_2397B1 ($2397B1; line 30941): the coins fly, under gravity, until all
// are off screen ($F8); then the next state.
void LevelEngine::CODE_2397B1() {
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Tay();
CODE_2397B6:
    CODE_2397EC();
    CODE_2397DE();
    Lda(0x0619 + y);
    Clc();
    Adc(0x02);
    Sta(0x0619 + y);
    Dey();
    if (!N()) goto CODE_2397B6;
    CODE_239827();
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Tay();
CODE_2397D0:
    Lda(0x061F + y);
    Cmp(0xF8);
    if (!Z()) return;
    Dey();
    if (!N()) goto CODE_2397D0;
    IncM(Ram::SpadeGame_CurrentState);
}

// CODE_2397DE ($2397DE; line 30966): CODE_2397FA on the coin's other axis
// (index Y + $0C).
void LevelEngine::CODE_2397DE() {
    Tya();
    Clc();
    Adc(0x0C);
    Tay();
    CODE_2397FA();
    Tya();
    Sec();
    Sbc(0x0C);
    Tay();
}

// CODE_2397EC ($2397EC; line 30978): caps the coin's Y speed at $40, then
// moves it.
void LevelEngine::CODE_2397EC() {
    Lda(0x0619 + y);
    if (N()) { CODE_2397FA(); return; }
    Cmp(0x40);
    if (N()) { CODE_2397FA(); return; }
    LdaImm(0x40);
    Sta(0x0619 + y);
    CODE_2397FA();
}

// CODE_2397FA ($2397FA; line 30985): position $061F,y (with fraction $0631,y)
// += speed $0619,y in 4.4. X is left $00 or $FF (the sign), unused.
void LevelEngine::CODE_2397FA() {
    Lda(0x0619 + y);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x00);
    LdxImm(0x00);
    Lda(0x0619 + y);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_239813;
    Dex();
    Ora(0xF0);
CODE_239813:
    Sta(0x01);
    Lda(0x0631 + y);
    Clc();
    AdcM(0x00);
    Sta(0x0631 + y);
    Lda(0x061F + y);
    AdcM(0x01);
    Sta(0x061F + y);
}

// CODE_239827 ($239827; line 31013): the coins into OAM slots $20 on (off
// screen from Y $C0 down).
void LevelEngine::CODE_239827() {
    Lda(Ram::SpadeGame_CurrentDiceRoll);
    Tay();
CODE_23982C:
    Tya();
    Asl();
    Asl();
    Tax();
    Lda(0x061F + y);
    Cmp(0xC0);
    if (!C()) goto CODE_23983C;
    LdaImm(0xF8);
    Sta(0x061F + y);
CODE_23983C:
    Sta(OAMBuffer::XDisp(0x20) + x);
    LdaImm(0x61);
    Sta(OAMBuffer::YDisp(0x20) + x);
    LdaImm(0x01);
    Sta(OAMBuffer::Tile(0x20) + x);
    Lda(0x062B + y);
    Sta(OAMBuffer::Prop(0x20) + x);
    Dey();
    if (!N()) goto CODE_23982C;
}

// CODE_239853 ($239853; line 31040): state 4, a $80-frame delay (state 9
// then sets $14).
void LevelEngine::CODE_239853() {
    Lda(0x0711);
    if (!Z()) goto CODE_23985D;
    LdaImm(0x80);
    Sta(0x0711);
CODE_23985D:
    DecM(0x0711);
    if (!Z()) return;
    IncM(Ram::SpadeGame_CurrentState);
    Lda(Ram::SpadeGame_CurrentState);
    Cmp(0x09);
    if (!Z()) return;
    LdaImm(0x01);
    Sta(0x14);
}

} // namespace Games::SMB3
