// The level engine's routines, $29A821-$29CDB2 (M6, the map; see LevelEngine.h):
// the warp whistle's states and its wind sprite, the map player's entry
// animations, the fleeing airship, the map sprites (the Hammer Bros and
// their kin wandering the map, the Help bubble, the canoe, the boats) and
// their drawing, and the World 8 darkness palette.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_218200 = 0x218200;
constexpr uint32_t kDATA_218DBC = 0x218DBC;
constexpr uint32_t kDATA_21E58F = 0x21E58F;
constexpr uint32_t kDATA_21E591 = 0x21E591;
constexpr uint32_t kDATA_21E593 = 0x21E593;
constexpr uint32_t kWorld9PlayerStartingYPos = 0x21E595;
constexpr uint32_t kWorld9PlayerStartingXPosLo = 0x21E5A7;
constexpr uint32_t kDATA_21E5B0 = 0x21E5B0;
constexpr uint32_t kDATA_21E5B2 = 0x21E5B2;
constexpr uint32_t kDATA_21E5B4 = 0x21E5B4;
constexpr uint32_t kDATA_21E5B6 = 0x21E5B6;
constexpr uint32_t kDATA_21E5B8 = 0x21E5B8;
constexpr uint32_t kDATA_21E5C2 = 0x21E5C2;
constexpr uint32_t kDATA_21E5CD = 0x21E5CD;
constexpr uint32_t kDATA_21E5D2 = 0x21E5D2;
constexpr uint32_t kDATA_21E5F2 = 0x21E5F2;
constexpr uint32_t kDATA_21E5F7 = 0x21E5F7;
constexpr uint32_t kDATA_21E5FB = 0x21E5FB;
constexpr uint32_t kDATA_21E5FC = 0x21E5FC;
constexpr uint32_t kDATA_21E5FD = 0x21E5FD;
constexpr uint32_t kDATA_21E611 = 0x21E611;
constexpr uint32_t kDATA_21E615 = 0x21E615;
constexpr uint32_t kDATA_21E619 = 0x21E619;
constexpr uint32_t kDATA_21E61D = 0x21E61D;
constexpr uint32_t kDATA_21E63D = 0x21E63D;
constexpr uint32_t kSMB3_FleeingAirshipYPosPtrs = 0x21E65D;
constexpr uint32_t kSMB3_FleeingAirshipXPosPtrs = 0x21E68D;
constexpr uint32_t kDATA_21E7E5 = 0x21E7E5;
constexpr uint32_t kDATA_21E7ED = 0x21E7ED;
constexpr uint32_t kDATA_21E7F5 = 0x21E7F5;
constexpr uint32_t kDATA_21E7FC = 0x21E7FC;
constexpr uint32_t kDATA_21E80D = 0x21E80D;
constexpr uint32_t kDATA_21E80F = 0x21E80F;
constexpr uint32_t kDATA_21E83F = 0x21E83F;
constexpr uint32_t kDATA_21E872 = 0x21E872;
constexpr uint32_t kDATA_21E88A = 0x21E88A;
constexpr uint32_t kDATA_21E892 = 0x21E892;
constexpr uint32_t kDATA_21E8A2 = 0x21E8A2;
constexpr uint32_t kDATA_21E8A4 = 0x21E8A4;
constexpr uint32_t kDATA_21E8AB = 0x21E8AB;
// Bank $29.
constexpr uint32_t kDATA_29A827 = 0x29A827;
constexpr uint32_t kDATA_29A889 = 0x29A889;
constexpr uint32_t kDATA_29A9B5 = 0x29A9B5;
constexpr uint32_t kDATA_29B1A7 = 0x29B1A7;
constexpr uint32_t kDATA_29B34C = 0x29B34C;
constexpr uint32_t kDATA_29B80C = 0x29B80C;
constexpr uint32_t kDATA_29B9CB = 0x29B9CB;
constexpr uint32_t kDATA_29CD77 = 0x29CD77;

} // namespace

// CODE_29A821 ($29A821; line 80572): the warp whistle, by Overworld_CurrentWarpWhistleState through DATA_29A827.
void LevelEngine::CODE_29A821() {
    Lda(Ram::Overworld_CurrentWarpWhistleState);
    const uint8_t index = ExecutePtrAbsolute(kDATA_29A827);
    switch (index) {
        case 0: SMB3_WarpWhistleState00_Unknown_Main(); return;
        case 1: case 5: CODE_29A8D7(); return;
        case 2: SMB3_WarpWhistleState02_MovingWind_Main(); return;
        case 3: SMB3_WarpWhistleState03_InitializeWarp_Main(); return;
        case 4: SMB3_WarpWhistleState04_MovePlayerToNewPosition_Main(); return;
        default: DispatchOverrun("DATA_29A827", index);
    }
}

// CODE_29A833 ($29A833; line 80584): the map engine's JSL into the warp whistle.
void LevelEngine::CODE_29A833() {
    CODE_29A821();
    return;
}

// CODE_29A837 ($29A837; line 80590): the whistle's (and the hand's) $20-frame flash: the backdrop flickers white
// and black under colour math, then the layers are put back.
void LevelEngine::CODE_29A837() {
    Lda(0x57);
    if (!Z()) goto CODE_29A85D;
    LdaImm(0x20);
    Sta(0x57);
    LdaImm(0x12);
    Sta(Ram::Global_MainScreenLayersMirror);
    LdaImm(0x01);
    Sta(Ram::Global_SubScreenLayersMirror);
    LdaImm(0x02);
    Sta(Ram::Global_ColorMathInitialSettingsMirror);
    LdaImm(0x20);
    Sta(Ram::Global_ColorMathSelectAndEnableMirror);
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_29A85D;
    LdaImm(0x01);
    Sta(Ram::Global_SubScreenWindowMaskMirror);
CODE_29A85D:
    Lda(0x57);
    And(0x04);
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_29A889 + x);
    Sta(PaletteMirror::LowByte(0x00));
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
    DecM(0x57);
    if (!Z()) goto CODE_29A888;
    LdaImm(0x13);
    Sta(Ram::Global_MainScreenLayersMirror);
    Stz(Ram::Global_SubScreenLayersMirror);
    Stz(Ram::Global_ColorMathInitialSettingsMirror);
    Stz(Ram::Global_ColorMathSelectAndEnableMirror);
    Stz(Ram::Global_SubScreenWindowMaskMirror);
CODE_29A888:
    return;
}

// SMB3_WarpWhistleState00_Unknown_Main ($29A88D; line 80636): (the listing calls it a leftover of the whistle item)
// pick the wind's side, save the player's position at $0730-$0733 once, then
// state 1 or 5.
void LevelEngine::SMB3_WarpWhistleState00_Unknown_Main() {
    Ldy(Ram::Level_Player_CurrentCharacter);
    LdxImm(0x00);
    Lda(0x0047 + y);
    Sec();
    SbcM(0x0210);
    Cmp(0x80);
    if (C()) goto CODE_29A89F;
    LdxImm(0x01);
CODE_29A89F:
    Stx(0x58);
    Lda(kDATA_21E58F + x);
    Sta(Ram::Level_NorSpr_YPosHi);
    Lda(Ram::Level_Player_XPosHi + y);
    Sta(0x54);
    Sta(0x7E3974);
    LdxImm(0x05);
    Lda(0x0730);
    if (!Z()) goto CODE_29A8D0;
    Lda(Ram::Level_Player_XPosHi + y);
    Sta(0x0730);
    Lda(0x0047 + y);
    Sta(0x0732);
    Lda(0x0045 + y);
    Sta(0x0731);
    Lda(Ram::Overworld_Mario_UnusedRAM2 + y);
    Sta(0x0733);
    LdxImm(0x01);
CODE_29A8D0:
    Stx(Ram::Overworld_CurrentWarpWhistleState);
    CODE_238C1B();
    return;
}

// CODE_29A8D7 ($29A8D7; line 80673): whistle states 1 and 5 (and entry animation 1): the flash, then the
// next state.
void LevelEngine::CODE_29A8D7() {
    CODE_29A837();
    Lda(0x57);
    if (!Z()) goto CODE_29A8E0;
    IncM(Ram::Overworld_CurrentWarpWhistleState);
CODE_29A8E0:
    CODE_238C1B();
    return;
}

// SMB3_WarpWhistleState02_MovingWind_Main ($29A8E5; line 80684): the wind blows across the screen;
// past the far edge it sets world 9 (the warp zone), clears every map sprite and
// moves on.
void LevelEngine::SMB3_WarpWhistleState02_MovingWind_Main() {
    IncM(0x57);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Ldx(0x58);
    Lda(Ram::Level_NorSpr_YPosHi);
    Clc();
    AdcM(kDATA_21E591 + x);
    Sta(Ram::Level_NorSpr_YPosHi);
    Lda(Ram::Overworld_Mario_XPosLo + y);
    Sec();
    SbcM(0x0210);
    CmpM(Ram::Level_NorSpr_YPosHi);
    if (!Z()) goto CODE_29A908;
    LdaImm(0xF0);
    Sta(0x7E3974);
    CODE_29A927();
    return;
CODE_29A908:
    Lda(Ram::Level_NorSpr_YPosHi);
    CmpM(kDATA_21E593 + x);
    if (!Z()) { CODE_29A927(); return; }
    Lda(Ram::Global_CurrentWorld);
    Sta(0x042A);
    LdaImm(0x08);
    Sta(Ram::Global_CurrentWorld);
    LdyImm(0x0D);
    LdaImm(0x00);  // SpriteID_OWSpr00_NoSprite
CODE_29A91E:
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Dey();
    if (!N()) goto CODE_29A91E;
    IncM(Ram::Overworld_CurrentWarpWhistleState);
    return;
}

// CODE_29A927 ($29A927; line 80720): draw the wind at $56 (and the player riding it).
void LevelEngine::CODE_29A927() {
    CODE_238C1B();
    Lda(Ram::Level_NorSpr_YPosHi);
    Sta(0x01);
    LdaImm(0x01);
    Sta(0x02);
    CODE_29AA70();
    return;
}

// SMB3_WarpWhistleState03_InitializeWarp_Main ($29A936; line 80730): on world 9's map: the player's
// start there, by the world he left ($042A).
void LevelEngine::SMB3_WarpWhistleState03_InitializeWarp_Main() {
    LdaImm(0x00);
    Sta(0x57);
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YPosHi);
    IncM(Ram::Overworld_CurrentWarpWhistleState);
    Ldy(0x042A);
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x0722 + x);
    Sta(0x0724 + x);
    Sta(0x45 + x);
    Lda(kWorld9PlayerStartingXPosLo + y);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YPosHi);
    Lda(kWorld9PlayerStartingYPos + y);
    Sta(0x54);
    LdaImm(0x80);
    Sta(0x0711);
    LdaImm(0x03);
    Sta(0x0713);
    LdaImm(0x00);
    Sta(0x072C);
    return;
}

// SMB3_WarpWhistleState04_MovePlayerToNewPosition_Main ($29A96E; line 80760): the wind blows in and
// drops the player off.
void LevelEngine::SMB3_WarpWhistleState04_MovePlayerToNewPosition_Main() {
    LdaImm(0x00);
    Sta(0x0713);
    Ldy(0x042A);
    Ldx(Ram::Level_Player_CurrentCharacter);
    IncM(0x57);
    Ldy(0x042A);
    Ldx(0x58);
    Lda(Ram::Level_NorSpr_YPosHi);
    Clc();
    AdcM(kDATA_21E591 + x);
    Sta(Ram::Level_NorSpr_YPosHi);
    CmpM(kWorld9PlayerStartingXPosLo + y);
    if (!Z()) goto CODE_29A99C;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(kWorld9PlayerStartingYPos + y);
    Sta(0x7E3974);
    Sta(Ram::Overworld_Mario_YPosLo + x);
    CODE_29A9AB();
    return;
CODE_29A99C:
    CmpM(kDATA_21E593 + x);
    if (!Z()) { CODE_29A9AB(); return; }
    LdaImm(0x00);
    Sta(0x57);
    Sta(Ram::Overworld_CurrentWarpWhistleState);
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YPosHi);
    CODE_29A9AB();
}

// CODE_29A9AB ($29A9AB; line 80790): JMP CODE_29A927.
void LevelEngine::CODE_29A9AB() {
    CODE_29A927();
    return;
}

// CODE_29A9AE ($29A9AE; line 80795): process $0E, a hand pulling the player into its level, by $072E.
void LevelEngine::CODE_29A9AE() {
    Lda(0x072E);
    const uint8_t index = ExecutePtrAbsolute(kDATA_29A9B5);
    switch (index) {
        case 0: CODE_29A9BB(); return;
        case 1: CODE_29A9D9(); return;
        case 2: CODE_29A9EF(); return;
        default: DispatchOverrun("DATA_29A9B5", index);
    }
}

// CODE_29A9BB ($29A9BB; line 80804): hand state 0: the hand starts under the player.
void LevelEngine::CODE_29A9BB() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sta(0x7E3974);
    Clc();
    Adc(0x10);
    Sta(0x54);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Sta(Ram::Level_Player_YPosHi);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sta(Ram::Level_NorSpr_YPosHi);
    IncM(0x072E);
    CODE_238C1B();
    return;
}

// CODE_29A9D9 ($29A9D9; line 80819): hand state 1: the flash, and the level-entry sound.
void LevelEngine::CODE_29A9D9() {
    CODE_29A837();
    Lda(0x57);
    if (!Z()) goto CODE_29A9EA;
    IncM(0x072E);
    LdaImm(0x02);
    LdaImm(0x43);  // Sound0063_EnterLevel
    Sta(Ram::Global_SoundCh3);
CODE_29A9EA:
    CODE_238C1B();
    return;
}

// CODE_29A9EF ($29A9EF; line 80831): hand state 2: the hand pulls the player down; at $57 = $20,
// into the level (process $10).
void LevelEngine::CODE_29A9EF() {
    LdaImm(0x01);
    Sta(0x00);
    CODE_29AA47();
    Lda(0x57);
    Cmp(0x20);
    if (!Z()) goto CODE_29AA10;
    LdaImm(0x10);
    Sta(Ram::Overworld_CurrentProcess);
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x073F + x);
    Sta(0x0728);
    Sta(0x072E);
    return;
CODE_29AA10:
    CODE_238C1B();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(0x01);
    LdaImm(0x00);
    Sta(0x02);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sta(OAMBuffer::XDisp(0x01));
    LdaImm(0x80);
    Sta(OAMBuffer::YDisp(0x01));
    LdaImm(0x00);
    Sta(OAMBuffer::Tile(0x01));
    LdaImm(0x21);
    Sta(OAMBuffer::Prop(0x01));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x01));
    CODE_29AA70();
    return;
}

// CODE_29AA47 ($29AA47; line 80873): the hand's bob, every other frame.
void LevelEngine::CODE_29AA47() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_29AA6F;
    Lda(0x57);
    And(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x54);
    Clc();
    AdcM(kDATA_21E5B0 + y);
    Sta(0x54);
    IncM(0x57);
    Lda(0x57);
    And(0x10);
    if (Z()) goto CODE_29AA6F;
    Lda(0x54);
    Sta(0x7E3974);
CODE_29AA6F:
    return;
}

// CODE_29AA70 ($29AA70; line 80900): draw the wind or the hand (OAM $18) and the player's sprite
// (OAM $00).
void LevelEngine::CODE_29AA70() {
    Ldx(0x02);
    Lda(0x54);
    Sta(OAMBuffer::YDisp(0x18));
    Lda(0x02);
    if (Z()) goto CODE_29AA8C;
    Lda(0x7E3974);
    Cmp(0xF0);
    if (!Z()) { CODE_29AAAB(); return; }
    Sta(OAMBuffer::YDisp(0x21));
    Sta(OAMBuffer::YDisp(0x22));
    CODE_29AAAB();
    return;
CODE_29AA8C:
    Lda(0x57);
    And(0x10);
    if (Z()) { CODE_29AAAB(); return; }
    Lda(0x7E3974);
    Sta(OAMBuffer::YDisp(0x22));
    Sec();
    Sbc(0x10);
    Sta(OAMBuffer::YDisp(0x21));
    Lda(OAMBuffer::Tile(0x21));
    Cmp(0x26);
    if (!Z()) { CODE_29AAAB(); return; }
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0x21));
    CODE_29AAAB();
}

// CODE_29AAAB ($29AAAB; line 80927): the wind/hand's tile and flip.
void LevelEngine::CODE_29AAAB() {
    Lda(kDATA_21E5B2 + x);
    Sta(OAMBuffer::Prop(0x18));
    Lda(0x01);
    Sta(OAMBuffer::XDisp(0x18));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x18));
    Ldy(kDATA_21E5B4 + x);
    Lda(0x57);
    And(0x10);
    if (Z()) goto CODE_29AAC7;
    Ldy(kDATA_21E5B6 + x);
CODE_29AAC7:
    Sty(OAMBuffer::Tile(0x18));
    Lda(0x58);
    if (Z()) goto CODE_29AAD6;
    Lda(OAMBuffer::Prop(0x18));
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x18));
CODE_29AAD6:
    Lda(0x54);
    Sta(OAMBuffer::YDisp(0x00));
    LdaImm(0xA8);
    Sta(OAMBuffer::Tile(0x00));
    LdaImm(0x22);
    Sta(OAMBuffer::Prop(0x00));
    Stz(OAMBuffer::XDisp(0x00));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x00));
    Lda(0x01);
    And(0x80);
    if (Z()) goto CODE_29AAFD;
    LdaImm(0xF0);
    Sta(OAMBuffer::XDisp(0x00));
    LdaImm(0xAA);
    Sta(OAMBuffer::Tile(0x00));
CODE_29AAFD:
    return;
}

// CODE_29AC1B ($29AC1B; line 81123): draw the player's sprite (OAM $00), hidden past the screen's edge.
void LevelEngine::CODE_29AC1B() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x43 + x);
    Sta(OAMBuffer::YDisp(0x00));
    LdaImm(0xA8);
    Sta(OAMBuffer::Tile(0x00));
    LdaImm(0x20);
    Sta(OAMBuffer::Prop(0x00));
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(0x00));
    Lda(0x47 + x);
    Sec();
    SbcM(0x0210);
    And(0x80);
    if (Z()) goto CODE_29AC46;
    LdaImm(0xF0);
    Sta(OAMBuffer::XDisp(0x00));
    LdaImm(0xAA);
    Sta(OAMBuffer::Tile(0x00));
CODE_29AC46:
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x00));
    return;
}

// CODE_29AC7A ($29AC7A; line 81178): process 2: kicked back to the last completed level on this screen.
void LevelEngine::CODE_29AC7A() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x93);
    if (Z()) goto CODE_29AC84;
    CODE_29AD61();
    return;
CODE_29AC84:
    LdyImm(0x0D);
    CODE_29AC86();
}

// CODE_29AC86 ($29AC86; line 81186): find a map sprite standing on the player's old spot, slot Y down.
void LevelEngine::CODE_29AC86() {
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (!Z()) { CODE_29AC91(); return; }
    CODE_29AC8B();
}

// CODE_29AC8B ($29AC8B; line 81189): the next slot, or on to CODE_29ACC1.
void LevelEngine::CODE_29AC8B() {
    Dey();
    if (!Z()) { CODE_29AC86(); return; }
    CODE_29ACC1();
    return;
}

// CODE_29AC91 ($29AC91; line 81194): a sprite on the spot: an airship or a coin ship stays put.
void LevelEngine::CODE_29AC91() {
    Lda(0x43 + x);
    CmpM(Ram::Overworld_OWSpr_InitialYPosLo + y);
    if (!Z()) { CODE_29AC8B(); return; }
    Lda(0x45 + x);
    CmpM(Ram::Overworld_OWSpr_InitialXPosHi + y);
    if (!Z()) { CODE_29AC8B(); return; }
    Lda(0x47 + x);
    CmpM(Ram::Overworld_OWSpr_InitialXPosLo + y);
    if (!Z()) { CODE_29AC8B(); return; }
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    Cmp(0x02);  // SpriteID_OWSpr02_Airship
    if (!Z()) goto CODE_29ACB5;
    LdaImm(0x20);
    Sta(0x053D);
    CODE_29AC8B();
    return;
CODE_29ACB5:
    Cmp(0x0B);  // SpriteID_OWSpr0B_CoinShip
    if (!Z()) { CODE_29AC8B(); return; }
    LdaImm(0x03);  // SpriteID_OWSpr03_HammerBro
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    CODE_29AC8B();
    return;
}

// CODE_29ACC1 ($29ACC1; line 81218): the distance back to the last completed level ($7E397D-$7E3981).
void LevelEngine::CODE_29ACC1() {
    Lda(0x7E397D + x);
    Sec();
    SbcM(0x43 + x);
    Sta(0x5C);
    Lda(0x7E397F + x);
    CmpM(0x45 + x);
    if (Z()) goto CODE_29ACD6;
    if (C()) goto CODE_29ACDE;
    if (!C()) goto CODE_29ACF4;
CODE_29ACD6:
    Lda(0x7E3981 + x);
    CmpM(0x47 + x);
    if (!C()) goto CODE_29ACF4;
CODE_29ACDE:
    Lda(0x7E3981 + x);
    Sec();
    SbcM(0x47 + x);
    Sta(0x61);
    Lda(0x7E397F + x);
    SbcM(0x45 + x);
    Sta(0x60);
    LdyImm(0x00);
    CODE_29AD07();
    return;
CODE_29ACF4:
    Lda(0x47 + x);
    Sec();
    SbcM(0x7E3981 + x);
    Sta(0x61);
    Lda(0x45 + x);
    SbcM(0x7E397F + x);
    Sta(0x60);
    LdyImm(0x01);
    CODE_29AD07();
}

// CODE_29AD07 ($29AD07; line 81253): set up the flight back ($5C/$60 steps, $66 directions), or go on
// to process 3 when it is off this screen.
void LevelEngine::CODE_29AD07() {
    Sty(0x66);
    LdaImm(0x00);
    Sta(0x62);
    Sta(0x5D);
    Lda(0x7E397D + x);
    CmpM(0x43 + x);
    if (C()) goto CODE_29AD25;
    LdaImm(0xFF);
    EorM(0x5C);
    Tay();
    Iny();
    Sty(0x5C);
    Lda(0x66);
    Ora(0x02);
    Sta(0x66);
CODE_29AD25:
    Lda(0x60);
    if (!Z()) goto CODE_29AD44;
    Lda(0x47 + x);
    Sec();
    SbcM(0x0210);
    Tay();
    Lda(0x66);
    And(0x01);
    if (!Z()) goto CODE_29AD3E;
    Tya();
    Clc();
    AdcM(0x61);
    if (!C()) goto CODE_29AD4A;
    if (C()) goto CODE_29AD44;
CODE_29AD3E:
    Tya();
    Sec();
    SbcM(0x61);
    if (C()) goto CODE_29AD4A;
CODE_29AD44:
    IncM(Ram::Overworld_CurrentProcess);
    CODE_29ADFC();
    return;
CODE_29AD4A:
    LdyImm(0x04);
CODE_29AD4C:
    Clc();
    LsrM(0x5C);
    RorM(0x5D);
    Clc();
    LsrM(0x60);
    RorM(0x61);
    RorM(0x62);
    Dey();
    if (!N()) goto CODE_29AD4C;
    LdaImm(0x20);
    Sta(0x65);
    IncM(0x93);
    CODE_29AD61();
}

// CODE_29AD61 ($29AD61; line 81309): one frame of the flight back.
void LevelEngine::CODE_29AD61() {
    Lda(0x65);
    if (Z()) { CODE_29ADBE(); return; }
    LdaImm(0x04);  // Sound0063_SpinJump
    Sta(Ram::Global_SoundCh3);
    Lda(0x66);
    And(0x01);
    if (!Z()) goto CODE_29AD86;
    Lda(0x63);
    Clc();
    AdcM(0x62);
    Sta(0x63);
    Lda(0x47 + x);
    AdcM(0x61);
    Sta(0x47 + x);
    Lda(0x45 + x);
    AdcM(0x60);
    Sta(0x45 + x);
    CODE_29AD99();
    return;
CODE_29AD86:
    Lda(0x63);
    Sec();
    SbcM(0x62);
    Sta(0x63);
    Lda(0x47 + x);
    SbcM(0x61);
    Sta(0x47 + x);
    Lda(0x45 + x);
    SbcM(0x60);
    Sta(0x45 + x);
    CODE_29AD99();
}

// CODE_29AD99 ($29AD99; line 81340): the flight's Y step.
void LevelEngine::CODE_29AD99() {
    Lda(0x66);
    And(0x02);
    if (!Z()) goto CODE_29ADAF;
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(0x5D);
    Sta(Ram::Level_Player_XPosLo);
    Lda(0x43 + x);
    AdcM(0x5C);
    Sta(0x43 + x);
    CODE_29ADBC();
    return;
CODE_29ADAF:
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x5D);
    Sta(Ram::Level_Player_XPosLo);
    Lda(0x43 + x);
    SbcM(0x5C);
    Sta(0x43 + x);
    CODE_29ADBC();
}

// CODE_29ADBC ($29ADBC; line 81361): count the flight down ($65).
void LevelEngine::CODE_29ADBC() {
    DecM(0x65);
    CODE_29ADBE();
}

// CODE_29ADBE ($29ADBE; line 81363): draw the player and, the flight over, hand back to the normal
// process.
void LevelEngine::CODE_29ADBE() {
    CODE_238C1B();
    Lda(0x65);
    OraM(0x053D);
    OraM(Ram::Overworld_ScrollMapTimer);
    if (!Z()) goto CODE_29ADFB;
    LdaImm(0x0B);
    Sta(Ram::Overworld_CurrentProcess);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x43 + x);
    Sta(0x7E3975 + x);
    Lda(0x45 + x);
    Sta(0x7E3977 + x);
    Lda(0x47 + x);
    Sta(0x7E3979 + x);
    Lda(0x7E3985 + x);
    Sta(0x0722 + x);
    Lda(0x7E3987 + x);
    Sta(0x0724 + x);
    LdaImm(0x00);
    Sta(0x93);
    Sta(0x073F + x);
CODE_29ADFB:
    return;
}

// CODE_29ADFC ($29ADFC; line 81388): process 3: kicked back to another screen, part 1.
void LevelEngine::CODE_29ADFC() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x66);
    And(0x01);
    if (Z()) goto CODE_29AE1D;
    Lda(0x47 + x);
    Sec();
    Sbc(0x02);
    Sta(0x47 + x);
    Lda(0x45 + x);
    Sbc(0x00);
    Sta(0x45 + x);
    Lda(0x47 + x);
    Sec();
    SbcM(0x0210);
    if (Z()) goto CODE_29AE34;
    CODE_29AE45();
    return;
CODE_29AE1D:
    Lda(0x47 + x);
    Clc();
    Adc(0x02);
    Sta(0x47 + x);
    Lda(0x45 + x);
    Adc(0x00);
    Sta(0x45 + x);
    Lda(0x47 + x);
    Sec();
    SbcM(0x0210);
    Cmp(0xF0);
    if (!Z()) { CODE_29AE45(); return; }
CODE_29AE34:
    Lda(0x7E3985 + x);
    Sta(0x0722 + x);
    Lda(0x7E3987 + x);
    Sta(0x0724 + x);
    IncM(Ram::Overworld_CurrentProcess);
    CODE_29AE45();
}

// CODE_29AE45 ($29AE45; line 81425): draw the player on the map (JSL CODE_238C1B).
void LevelEngine::CODE_29AE45() {
    LdaImm(0x04);  // Sound0063_SpinJump
    Sta(Ram::Global_SoundCh3);
    CODE_29AC1B();
    CODE_238C1B();
    return;
}

// CODE_29AE52 ($29AE52; line 81434): process 4: kicked back to another screen, part 2 (the scroll).
void LevelEngine::CODE_29AE52() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x7E397D + x);
    Sta(0x43 + x);
    Lda(0x7E397F + x);
    Sta(0x45 + x);
    Lda(0x66);
    And(0x01);
    if (Z()) goto CODE_29AE85;
    LdyImm(0xF0);
    Lda(0x0210);
    if (Z()) goto CODE_29AE80;
    Lda(0x7E3981 + x);
    Clc();
    AdcM(0x0210);
    Lda(0x7E397F + x);
    Adc(0x00);
    Sta(0x45 + x);
    LdyImm(0x70);
CODE_29AE80:
    Sty(0x47 + x);
    CODE_29AE9F();
    return;
CODE_29AE85:
    Lda(0x0210);
    if (Z()) goto CODE_29AE9A;
    Lda(0x7E3981 + x);
    Sec();
    SbcM(0x0210);
    Lda(0x7E397F + x);
    Sbc(0x00);
    Sta(0x45 + x);
CODE_29AE9A:
    Lda(0x0210);
    Sta(0x47 + x);
    CODE_29AE9F();
}

// CODE_29AE9F ($29AE9F; line 81469): the scroll done: the spin-jump sound, and process 5.
void LevelEngine::CODE_29AE9F() {
    LdaImm(0x04);  // Sound0063_SpinJump
    Sta(Ram::Global_SoundCh3);
    IncM(Ram::Overworld_CurrentProcess);
    CODE_29AE45();
    return;
}

// CODE_29AEAA ($29AEAA; line 81477): process 5: kicked back to another screen, part 3.
void LevelEngine::CODE_29AEAA() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x66);
    And(0x01);
    if (Z()) goto CODE_29AECB;
    Lda(0x47 + x);
    Sec();
    Sbc(0x02);
    Sta(0x47 + x);
    Lda(0x45 + x);
    Sbc(0x00);
    Sta(0x45 + x);
    Lda(0x47 + x);
    CmpM(0x7E3981 + x);
    if (Z()) goto CODE_29AEE0;
    CODE_29AEFE();
    return;
CODE_29AECB:
    Lda(0x47 + x);
    Clc();
    Adc(0x02);
    Sta(0x47 + x);
    Lda(0x45 + x);
    Adc(0x00);
    Sta(0x45 + x);
    Lda(0x47 + x);
    CmpM(0x7E3981 + x);
    if (!Z()) { CODE_29AEFE(); return; }
CODE_29AEE0:
    LdaImm(0x0B);
    Sta(Ram::Overworld_CurrentProcess);
    Lda(0x43 + x);
    Sta(0x7E3975 + x);
    Lda(0x45 + x);
    Sta(0x7E3977 + x);
    Lda(0x47 + x);
    Sta(0x7E3979 + x);
    LdaImm(0x00);
    Sta(0x93);
    Sta(0x073F + x);
    CODE_29AEFE();
}

// CODE_29AEFE ($29AEFE; line 81517): draw the player (JSL CODE_238C1B).
void LevelEngine::CODE_29AEFE() {
    CODE_29AE45();
    return;
}

// CODE_29AF05 ($29AF05; line 81525): process 7: a level just beaten -- the panel under the player
// flips, or the map sprite he fought vanishes.
void LevelEngine::CODE_29AF05() {
    SMB3_GetOverworldTilePlayerIsOn_Main();
    LdxImm(0x04);
CODE_29AF0B:
    CmpM(kDATA_21E5F2 + x);
    if (Z()) goto CODE_29AF16;
    Dex();
    if (!N()) goto CODE_29AF0B;
    CODE_29AF1F();
    return;
CODE_29AF16:
    Lda(0x7E396D);
    Ina();
    Sta(0x7E396D);
    CODE_29AF1F();
}

// CODE_29AF1F ($29AF1F; line 81539): the tile under the player: a level panel ($21E5CD) or a solid tile
// flips.
void LevelEngine::CODE_29AF1F() {
    SMB3_GetOverworldTilePlayerIsOn_Main();
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tay();
    LdxImm(0x04);
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
CODE_29AF2E:
    CmpM(kDATA_21E5CD + x);
    if (Z()) goto CODE_29AF3B;
    Dex();
    if (!N()) goto CODE_29AF2E;
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) { CODE_29AF48(); return; }
CODE_29AF3B:
    Lda(0x20);
    if (Z()) { CODE_29AF4B(); return; }
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (Z()) { CODE_29AF74(); return; }
    CODE_29AF45();
}

// CODE_29AF45 ($29AF45; line 81562): JMP CODE_29B071.
void LevelEngine::CODE_29AF45() {
    CODE_29B071();
    return;
}

// CODE_29AF48 ($29AF48; line 81565): JMP CODE_29B0AB.
void LevelEngine::CODE_29AF48() {
    CODE_29B0AB();
    return;
}

// CODE_29AF4B ($29AF4B; line 81568): the flip's start: the sounds, and the fortress's switch block.
void LevelEngine::CODE_29AF4B() {
    Cpy(0x00);
    if (!Z()) goto CODE_29AF61;
    Lda(0x7E3995);
    if (!Z()) { CODE_29AF48(); return; }
    LdaImm(0x07);
    Sta(0x20);
    LdaImm(0x1C);  // Sound0063_OverworldSwitchBlockEjection
    Sta(Ram::Global_SoundCh3);
    CODE_29AF45();
    return;
CODE_29AF61:
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0x67);
    if (Z()) { CODE_29AF74(); return; }
    Cmp(0x6A);
    if (Z()) { CODE_29AF74(); return; }
    Cmp(0xEB);
    if (Z()) { CODE_29AF74(); return; }
    LdaImm(0x0C);  // Sound0060_CarryItemToGoal
    Sta(Ram::Global_SoundCh1);
    CODE_29AF74();
}

// CODE_29AF74 ($29AF74; line 81589): the flip's frames; at the end, the new tile goes into the map and
// VRAM.
void LevelEngine::CODE_29AF74() {
    IncM(0x20);
    Lda(0x20);
    Cmp(0x07);
    if (Z()) goto CODE_29AF80;
    Cmp(0x0A);
    if (!Z()) { CODE_29AF45(); return; }
CODE_29AF80:
    Stz(0x20);
    Lda(0x7E3995);
    if (Z()) goto CODE_29AF91;
    LdaImm(0x04);
    Sta(0x20);
    Ldy(0xA5);
    CODE_29B0F6();
    return;
CODE_29AF91:
    Ldy(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x7E);  // $7E2000>>16
    Sta(0x30);
    Lda(Ram::Overworld_Mario_XPosHi + y);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Clc();
    Adc(0xF0);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + x);
    Adc(0x00);
    Sta(0x2F);
    Lda(Ram::Overworld_Mario_XPosLo + y);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(Ram::Overworld_Mario_YPosLo + y);
    Tay();
    LdaLongY(0x2E);
    Pha();
    And(0xC0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29AFC8;
    Inx();
CODE_29AFC8:
    Pla();
    Cmp(0x67);
    if (Z()) goto CODE_29AFD1;
    Cmp(0x6A);
    if (!Z()) goto CODE_29AFD8;
CODE_29AFD1:
    LdaImm(0x16);  // Sound0063_CastleCollapse
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x08);
CODE_29AFD8:
    Cmp(0xEB);
    if (!Z()) goto CODE_29AFE3;
    LdaImm(0x16);  // Sound0063_CastleCollapse
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x09);
CODE_29AFE3:
    Lda(kDATA_21E5C2 + x);
    StaLongY(0x2E);
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
    CODE_29BC69();
    Ldy(Ram::Level_Player_CurrentCharacter);
    Ldx(Ram::Overworld_Mario_XPosLo + y);
    Lda(Ram::Overworld_Mario_YPosLo + y);
    Sec();
    Sbc(0x10);
    CODE_209701();
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosHi + y);
    And(0x01);
    Asl();
    Asl();
    OraM(0x0E);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Sta(StripeImageUploadTable::LowByte(0x04) + x);
    Lda(0x0F);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    Clc();
    Adc(0x20);
    Sta(StripeImageUploadTable::HighByte(0x04) + x);
    Stz(StripeImageUploadTable::LowByte(0x01) + x);
    Stz(StripeImageUploadTable::LowByte(0x05) + x);
    LdaImm(0x03);
    Sta(StripeImageUploadTable::HighByte(0x01) + x);
    Sta(StripeImageUploadTable::HighByte(0x05) + x);
    LdyImm(0x10);
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0x60);
    if (Z()) goto CODE_29B041;
    LdyImm(0x18);
    Cmp(0xE3);
    if (Z()) goto CODE_29B041;
    LdyImm(0x00);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29B041;
    LdyImm(0x08);
CODE_29B041:
    Rep(0x20);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(kDATA_21E5D2 + y);
    Sta(StripeImageUploadTable::LowByte(0x02) + x);
    Lda(kDATA_21E5D2 + 0x02 + y);
    Sta(StripeImageUploadTable::LowByte(0x06) + x);
    Lda(kDATA_21E5D2 + 0x04 + y);
    Sta(StripeImageUploadTable::LowByte(0x03) + x);
    Lda(kDATA_21E5D2 + 0x06 + y);
    Sta(StripeImageUploadTable::LowByte(0x07) + x);
    Sep(0x20);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0x08) + x);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x10);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    CODE_29B0AB();
    return;
}

// CODE_29B071 ($29B071; line 81716): draw the flip's puff (OAM $18) for its first frames.
void LevelEngine::CODE_29B071() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x43 + x);
    Sta(0x00);
    Lda(0x47 + x);
    Sta(0x01);
    Ldy(0x20);
    Cpy(0x05);
    if (!C()) { CODE_29B0A4(); return; }
    Lda(0x00);
    Sta(OAMBuffer::YDisp(0x18));
    Dey();
    Lda(kDATA_21E5B8 + y);
    Sta(OAMBuffer::Tile(0x18));
    LdaImm(0x27);
    Sta(OAMBuffer::Prop(0x18));
    Lda(0x01);
    Sec();
    SbcM(0x0210);
    Sta(OAMBuffer::XDisp(0x18));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x18));
    CODE_29B0A1();
}

// CODE_29B0A1 ($29B0A1; line 81738): JMP CODE_29B107.
void LevelEngine::CODE_29B0A1() {
    CODE_29B107();
    return;
}

// CODE_29B0A4 ($29B0A4; line 81741): draw the four-tile puff, then the map sprites.
void LevelEngine::CODE_29B0A4() {
    CODE_29B11F();
    CODE_29B11A();
    return;
}

// CODE_29B0AB ($29B0AB; line 81745): a map sprite the player entered: an airship moves the process on,
// anything else goes up in a puff.
void LevelEngine::CODE_29B0AB() {
    Lda(Ram::Overworld_DontDestroyEnteredSpriteFlag);
    if (!Z()) { CODE_29B0A1(); return; }
    LdyImm(0x0D);
    Ldx(Ram::Level_Player_CurrentCharacter);
CODE_29B0B6:
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (Z()) goto CODE_29B0D4;
    Lda(Ram::Overworld_OWSpr_InitialYPosLo + y);
    Sta(0x00);
    CmpM(Ram::Overworld_Mario_YPosLo + x);
    if (!Z()) goto CODE_29B0D4;
    Lda(Ram::Overworld_OWSpr_InitialXPosHi + y);
    CmpM(Ram::Overworld_Mario_XPosHi + x);
    if (!Z()) goto CODE_29B0D4;
    Lda(Ram::Overworld_OWSpr_InitialXPosLo + y);
    Sta(0x01);
    CmpM(Ram::Overworld_Mario_XPosLo + x);
    if (Z()) goto CODE_29B0D9;
CODE_29B0D4:
    Dey();
    if (!N()) goto CODE_29B0B6;
    { CODE_29B107(); return; }
CODE_29B0D9:
    Sty(0xA5);
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    Cmp(0x02);  // SpriteID_OWSpr02_Airship
    if (!Z()) goto CODE_29B0E7;
    IncM(Ram::Overworld_CurrentProcess);
    { CODE_29B11A(); return; }
CODE_29B0E7:
    Lda(0x20);
    if (!Z()) goto CODE_29B0F0;
    LdaImm(0x0C);  // Sound0060_CarryItemToGoal
    Sta(Ram::Global_SoundCh1);
CODE_29B0F0:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) { CODE_29B0A4(); return; }
    CODE_29B0F6();
}

// CODE_29B0F6 ($29B0F6; line 81786): the puff's frames; at 5 the sprite is gone.
void LevelEngine::CODE_29B0F6() {
    IncM(0x20);
    Lda(0x20);
    Cmp(0x05);
    if (!Z()) { CODE_29B0A4(); return; }
    LdaImm(0x00);  // SpriteID_OWSpr00_NoSprite
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Stz(0x20);
    Stz(0xA5);
    CODE_29B107();
}

// CODE_29B107 ($29B107; line 81795): done: process 8.
void LevelEngine::CODE_29B107() {
    Lda(0x20);
    if (!Z()) { CODE_29B11A(); return; }
    LdaImm(0x00);
    Sta(Ram::Overworld_DontDestroyEnteredSpriteFlag);
    Sta(0x7E3995);
    LdaImm(0x08);
    Sta(Ram::Overworld_CurrentProcess);
    CODE_29B11A();
}

// CODE_29B11A ($29B11A; line 81803): JMP SMB3_ProcessOverworldSprites_Main.
void LevelEngine::CODE_29B11A() {
    SMB3_ProcessOverworldSprites_Main();
    return;
}

// CODE_29B11F ($29B11F; line 81807): the four-tile puff around ($00, $01).
void LevelEngine::CODE_29B11F() {
    Lda(0x00);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::YDisp(0x18));
    Sta(OAMBuffer::YDisp(0x19));
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::YDisp(0x1A));
    Sta(OAMBuffer::YDisp(0x1B));
    Lda(0x01);
    Sec();
    SbcM(0x0210);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::XDisp(0x18));
    Sta(OAMBuffer::XDisp(0x1A));
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::XDisp(0x19));
    Sta(OAMBuffer::XDisp(0x1B));
    LdaImm(0x27);
    Sta(OAMBuffer::Prop(0x18));
    LdaImm(0x67);
    Sta(OAMBuffer::Prop(0x19));
    LdaImm(0xA7);
    Sta(OAMBuffer::Prop(0x1A));
    LdaImm(0xE7);
    Sta(OAMBuffer::Prop(0x1B));
    Ldx(0x20);
    Lda(kDATA_21E5B8 + x);
    Sta(OAMBuffer::Tile(0x18));
    Sta(OAMBuffer::Tile(0x19));
    Sta(OAMBuffer::Tile(0x1A));
    Sta(OAMBuffer::Tile(0x1B));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x18));
    Sta(OAMTileSizeBuffer::Slot(0x19));
    Sta(OAMTileSizeBuffer::Slot(0x1A));
    Sta(OAMTileSizeBuffer::Slot(0x1B));
    return;
}

// CODE_29B17F ($29B17F; line 81853): process 9: whatever the level earned appears (DATA_21E5F7's four
// sprites, each unless one is already on the map).
void LevelEngine::CODE_29B17F() {
    LdaImm(0x03);
    Sta(0x0F);
CODE_29B183:
    Ldy(0x0F);
    LdxImm(0x0D);
    Lda(kDATA_21E5F7 + y);
CODE_29B18A:
    CmpM(Ram::Overworld_OWSpr_SpriteID + x);
    if (Z()) goto CODE_29B195;
    Dex();
    if (!N()) goto CODE_29B18A;
    CODE_29B1A1();
CODE_29B195:
    DecM(0x0F);
    if (!N()) goto CODE_29B183;
    IncM(Ram::Overworld_CurrentProcess);
    CODE_238C1B();
    return;
}

// CODE_29B1A1 ($29B1A1; line 81873): earned sprite $0F, through DATA_29B1A7.
void LevelEngine::CODE_29B1A1() {
    Lda(0x0F);
    const uint8_t index = ExecutePtrAbsolute(kDATA_29B1A7);
    switch (index) {
        case 0: CODE_29B1AF(); return;
        case 1: CODE_29B22C(); return;
        case 2: CODE_29B279(); return;
        case 3: CODE_29B2AF(); return;
        default: DispatchOverrun("DATA_29B1A7", index);
    }
}

// CODE_29B1AF ($29B1AF; line 81885): a score past $7E3967-$7E3969 brings the N-Spade (not in world 8).
void LevelEngine::CODE_29B1AF() {
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x07);
    StyleZ(kFeatureNoNSpade);
    if (Z()) { CODE_29B22B(); return; }
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Level_Player_CurrentScoreHi);
    CmpM(0x7E3967);
    if (!C()) { CODE_29B22B(); return; }
    if (Z()) goto CODE_29B1C7;
    CODE_29B1DE();
    return;
CODE_29B1C7:
    Lda(Ram::Level_Player_CurrentScoreMid);
    CmpM(0x7E3968);
    if (!C()) { CODE_29B22B(); return; }
    if (Z()) goto CODE_29B1D5;
    CODE_29B1DE();
    return;
CODE_29B1D5:
    Lda(Ram::Level_Player_CurrentScoreLo);
    CmpM(0x7E3969);
    if (!C()) { CODE_29B22B(); return; }
    CODE_29B1DE();
}

// CODE_29B1DE ($29B1DE; line 81907): spawn it at $7E396A-$7E396C and raise the next threshold.
void LevelEngine::CODE_29B1DE() {
    CODE_29B2ED();
    Lda(0x7E396A);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + y);
    Sta(Ram::Overworld_OWSpr_YPosLo + y);
    Lda(0x7E396B);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + y);
    Sta(Ram::Overworld_OWSpr_XPosHi + y);
    Lda(0x7E396C);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + y);
    Sta(Ram::Overworld_OWSpr_XPosLo + y);
    Ldx(0x0F);
    Lda(kDATA_21E5F7 + x);
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Lda(0x7E3969);
    Clc();
    Adc(0x40);
    Sta(0x7E3969);
    Lda(0x7E3968);
    Adc(0x1F);
    Sta(0x7E3968);
    Lda(0x7E3967);
    Adc(0x00);
    Sta(0x7E3967);
    LdaImm(0x15);  // Sound0063_OverworldTileReveal
    Sta(Ram::Global_SoundCh3);
    CODE_29B22B();
}

// CODE_29B22B ($29B22B; line 81933): RTS.
void LevelEngine::CODE_29B22B() {
    return;
}

// CODE_29B22C ($29B22C; line 81938): the blue Toad house, once.
void LevelEngine::CODE_29B22C() {
    Lda(0x7E3970);
    if (!Z()) goto CODE_29B278;
    Lda(0x7E3964);
    Cmp(0x01);
    if (!Z()) goto CODE_29B278;
    Lda(0x7E3966);
    CmpM(0x7E3965);
    if (!C()) goto CODE_29B278;
    CODE_29B2ED();
    LdaImm(0x0A);  // SpriteID_OWSpr0A_BlueToadHouse
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Lda(0x7E396A);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + y);
    Sta(Ram::Overworld_OWSpr_YPosLo + y);
    Lda(0x7E396B);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + y);
    Sta(Ram::Overworld_OWSpr_XPosHi + y);
    Lda(0x7E396C);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + y);
    Sta(Ram::Overworld_OWSpr_XPosLo + y);
    Lda(0x7E3970);
    Ina();
    Sta(0x7E3970);
    LdaImm(0x15);  // Sound0063_OverworldTileReveal
    Sta(Ram::Global_SoundCh3);
CODE_29B278:
    return;
}

// CODE_29B279 ($29B279; line 81969): the coin ship, once: a Hammer Bro becomes it when $1F48, $1F49
// and $1F51 agree.
void LevelEngine::CODE_29B279() {
    Lda(0x7E3971);
    if (!Z() && !(coinShipAgain_ != nullptr && *coinShipAgain_)) goto CODE_29B2AE; // (not in the cartridge: Archipelago's again)
    Lda(0x1F48);
    CmpM(0x1F49);
    if (!Z()) goto CODE_29B2AE;
    CmpM(0x1F51);
    if (!Z()) goto CODE_29B2AE;
    LdyImm(0x00);
CODE_29B28E:
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    Cmp(0x03);  // SpriteID_OWSpr03_HammerBro
    if (Z()) goto CODE_29B29B;
    Iny();
    Cpy(0x0E);
    if (!Z()) goto CODE_29B28E;
    if (coinShipAgain_ != nullptr && *coinShipAgain_) CoinShipAtBeatenBro(); // not in the cartridge
    return;
CODE_29B29B:
    LdaImm(0x0B);  // SpriteID_OWSpr0B_CoinShip
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Lda(0x7E3971);
    Ina();
    Sta(0x7E3971);
    LdaImm(0x15);  // Sound0063_OverworldTileReveal
    Sta(Ram::Global_SoundCh3);
CODE_29B2AE:
    return;
}

// Not in the cartridge: Archipelago's coin ship again (SetCoinShipAgain) with
// no Hammer Bro left on the map to become it -- the furthest world's map comes
// back from the file with its beaten Bros gone. The ship comes in the slot of
// a Hammer Bro the world's own tables start (CODE_29A700's), if it is free, on
// his starting square, as CODE_29B1DE places the N-Spade.
void LevelEngine::CoinShipAtBeatenBro() {
    constexpr uint32_t kInitialYPosLoPtrs = 0x21E3AD, kInitialXPosHiPtrs = 0x21E3BD, kInitialXPosLoPtrs = 0x21E3CD,
                       kIDPtrs = 0x21E3DD;
    const uint32_t x2 = static_cast<uint32_t>(R8(Ram::Global_CurrentWorld) << 1);
    auto table = [&](uint32_t ptrs, uint32_t slot) {
        return R8((0x210000u | static_cast<uint32_t>(R8(ptrs + x2) | (R8(ptrs + x2 + 1) << 8))) + slot);
    };
    for (uint32_t slot = 0; slot <= 8; ++slot) {
        if (table(kIDPtrs, slot) != 0x03 || R8(Ram::Overworld_OWSpr_SpriteID + slot) != 0x00) continue;
        W8(Ram::Overworld_OWSpr_InitialYPosLo + slot, table(kInitialYPosLoPtrs, slot));
        W8(Ram::Overworld_OWSpr_YPosLo + slot, table(kInitialYPosLoPtrs, slot));
        W8(Ram::Overworld_OWSpr_InitialXPosHi + slot, table(kInitialXPosHiPtrs, slot));
        W8(Ram::Overworld_OWSpr_XPosHi + slot, table(kInitialXPosHiPtrs, slot));
        W8(Ram::Overworld_OWSpr_InitialXPosLo + slot, table(kInitialXPosLoPtrs, slot));
        W8(Ram::Overworld_OWSpr_XPosLo + slot, table(kInitialXPosLoPtrs, slot));
        W8(Ram::Overworld_OWSpr_SpriteID + slot, 0x0B); // SpriteID_OWSpr0B_CoinShip
        W8(0x7E3971, static_cast<uint8_t>(R8(0x7E3971) + 1));
        W8(Ram::Global_SoundCh3, 0x15); // Sound0063_OverworldTileReveal
        return;
    }
}

// CODE_29B2AF ($29B2AF; line 82000): the (unused) airship fleet.
void LevelEngine::CODE_29B2AF() {
    Lda(0x7E3964);
    Cmp(0x02);
    if (!Z()) goto CODE_29B2EC;
    Lda(0x7E3966);
    CmpM(0x7E3965);
    if (!C()) goto CODE_29B2EC;
    CODE_29B2ED();
    LdaImm(0x0C);  // SpriteID_OWSpr0C_UnusedAirshipFleet
    Sta(Ram::Overworld_OWSpr_SpriteID + y);
    Lda(kDATA_21E5FB);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + y);
    Sta(Ram::Overworld_OWSpr_YPosLo + y);
    Lda(kDATA_21E5FC);
    Pha();
    And(0x0F);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + y);
    Sta(Ram::Overworld_OWSpr_XPosHi + y);
    Pla();
    And(0xF0);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + y);
    Sta(Ram::Overworld_OWSpr_XPosLo + y);
    LdaImm(0x15);  // Sound0063_OverworldTileReveal
    Sta(Ram::Global_SoundCh3);
CODE_29B2EC:
    return;
}

// CODE_29B2ED ($29B2ED; line 82029): find a free map sprite slot from 2.
void LevelEngine::CODE_29B2ED() {
    LdyImm(0x02);
    CODE_29B2EF();
}

// CODE_29B2EF ($29B2EF; line 82031): the free-slot search (no end check: retail).
void LevelEngine::CODE_29B2EF() {
top:
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (Z()) goto CODE_29B2F8;
    Iny();
    goto top;
CODE_29B2F8:
    return;
}

// CODE_29B2F9 ($29B2F9; line 82042): run every map sprite; on process $0B's first frame, set their walk
// counts.
void LevelEngine::CODE_29B2F9() {
    Lda(0x7E396D);
    if (!Z()) { CODE_29B331(); return; }
    LdyImm(0x0D);
    Sty(0x0C);
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0B);
    if (!Z()) goto CODE_29B323;
    Lda(0x0596);
    if (!Z()) goto CODE_29B323;
CODE_29B30F:
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (Z()) goto CODE_29B31B;
    Tax();
    Lda(kDATA_21E5FD + x);
    Sta(0x053C + y);
CODE_29B31B:
    Dey();
    Cpy(0x01);
    if (!Z()) goto CODE_29B30F;
    IncM(0x0596);
CODE_29B323:
    Ldx(0x0C);
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    if (Z()) goto CODE_29B32D;
    CODE_29B332();
CODE_29B32D:
    DecM(0x0C);
    if (!N()) goto CODE_29B323;
    CODE_29B331();
}

// CODE_29B331 ($29B331; line 82071): RTS.
void LevelEngine::CODE_29B331() {
    return;
}

// CODE_29B332 ($29B332; line 82074): one map sprite, by its ID through DATA_29B34C.
void LevelEngine::CODE_29B332() {
    CODE_29BCBE();
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    Cmp(0x10);  // SpriteID_OWSpr10_Canoe
    if (C()) goto CODE_29B348;
    Ldy(Ram::Overworld_CurrentProcess);
    Cpy(0x0B);
    if (!Z()) goto CODE_29B348;
    Ldy(0x053C + x);
    if (Z()) { CODE_29B331(); return; }
CODE_29B348:
    const uint8_t index = ExecutePtrAbsolute(kDATA_29B34C);
    switch (index) {
        case 0: case 1: CODE_29B331(); return;
        case 2: CODE_29B490(); return;
        case 3: case 4: case 5: case 6: case 8: case 9: case 10: case 11: CODE_29B36E(); return;
        case 7: case 12: case 13: case 14: case 15: CODE_29B486(); return;
        case 16: CODE_29BCEA(); return;
        default: DispatchOverrun("DATA_29B34C", index);
    }
}

// CODE_29B36E ($29B36E; line 82108): the Hammer Bros and their kin: walking on process $0B, the march
// sound.
void LevelEngine::CODE_29B36E() {
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (!Z()) goto CODE_29B3C4;
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    Cmp(0x09);  // SpriteID_OWSpr09_NSpade
    if (!C()) goto CODE_29B380;
    Cmp(0x0D);  // SpriteID_OWSpr0D_Boat
    if (!C()) goto CODE_29B385;
CODE_29B380:
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (!Z()) goto CODE_29B3C3;
CODE_29B385:
    Txa();
    And(0x01);
    Sta(0x0F);
    Lda(0x053C);
    And(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::OWSprXX_BroEnemy_FacingDirection + x);
    Lda(0x0F);
    if (Z()) goto CODE_29B3A0;
    EorM(Ram::OWSprXX_BroEnemy_FacingDirection + x);
    Sta(Ram::OWSprXX_BroEnemy_FacingDirection + x);
CODE_29B3A0:
    Lda(0x0F);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x0F);
    Lda(0x053C);
    And(0x1F);
    EorM(0x0F);
    Tay();
    Lda(Ram::Overworld_OWSpr_InitialXPosLo + x);
    Clc();
    AdcM(kDATA_21E61D + y);
    Sta(Ram::Overworld_OWSpr_XPosLo + x);
    Lda(Ram::Overworld_OWSpr_XPosHi + x);
    AdcM(kDATA_21E63D + y);
    Sta(Ram::Overworld_OWSpr_XPosHi + x);
CODE_29B3C3:
    return;
CODE_29B3C4:
    Cmp(0x0B);
    if (!Z()) goto CODE_29B3C3;
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (!Z()) { CODE_29B438(); return; }
    Ldy(0x0C);
    LdxImm(0x01);
CODE_29B3D1:
    Lda(Ram::Overworld_Mario_YPosLo + x);
    CmpM(Ram::Overworld_OWSpr_YPosLo + y);
    if (!Z()) goto CODE_29B3EC;
    Lda(Ram::Overworld_Mario_XPosHi + x);
    CmpM(Ram::Overworld_OWSpr_XPosHi + y);
    if (!Z()) goto CODE_29B3EC;
    Lda(Ram::Overworld_Mario_XPosLo + x);
    CmpM(Ram::Overworld_OWSpr_XPosLo + y);
    if (!Z()) goto CODE_29B3EC;
    LdaImm(0x00);
    Sta(0x053C + y);
    return;
CODE_29B3EC:
    Dex();
    if (!N()) goto CODE_29B3D1;
    Lda(0x053C + y);
    And(0x1F);
    if (!Z()) goto CODE_29B3FE;
    Lda(Ram::Global_RandomByte02 + y);
    And(0x03);
    CODE_29B6DA();
    if (Unwound()) return;
CODE_29B3FE:
    Ldy(0x0C);
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (Z()) { CODE_29B438(); return; }
    Cmp(0x03);  // SpriteID_OWSpr03_HammerBro
    if (!C()) goto CODE_29B418;
    Cmp(0x07);  // SpriteID_OWSpr07_Muncher
    if (C()) goto CODE_29B418;
    Lda(Ram::Global_FrameCounter);
    And(0x0F);
    if (!Z()) goto CODE_29B418;
    LdaImm(0x36);  // Sound0060_HammerBroMarch
    Sta(Ram::Global_SoundCh1);
CODE_29B418:
    Ldx(Ram::OWSprXX_BroEnemy_FacingDirection + y);
    Lda(Ram::Overworld_OWSpr_YPosLo + y);
    Clc();
    AdcM(kDATA_21E611 + x);
    Sta(Ram::Overworld_OWSpr_YPosLo + y);
    Lda(Ram::Overworld_OWSpr_XPosLo + y);
    Clc();
    AdcM(kDATA_21E615 + x);
    Sta(Ram::Overworld_OWSpr_XPosLo + y);
    Lda(Ram::Overworld_OWSpr_XPosHi + y);
    AdcM(kDATA_21E619 + x);
    Sta(Ram::Overworld_OWSpr_XPosHi + y);
    CODE_29B438();
}

// CODE_29B438 ($29B438; line 82212): the sprite's resting spot and its walk count.
void LevelEngine::CODE_29B438() {
    Ldx(0x0C);
    CODE_29B6CD();
    DecM(0x053C + x);
    if (!Z()) goto CODE_29B476;
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (!Z()) goto CODE_29B476;
    LdyImm(0x0D);
CODE_29B449:
    CpyM(0x0C);
    if (Z()) goto CODE_29B473;
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    if (Z()) goto CODE_29B473;
    Cmp(0x10);  // SpriteID_OWSpr10_Canoe
    if (C()) goto CODE_29B473;
    Lda(0x053C + y);
    if (!Z()) goto CODE_29B473;
    Lda(Ram::Overworld_OWSpr_YPosLo + y);
    CmpM(Ram::Overworld_OWSpr_YPosLo + x);
    if (!Z()) goto CODE_29B473;
    Lda(Ram::Overworld_OWSpr_XPosHi + y);
    CmpM(Ram::Overworld_OWSpr_XPosHi + x);
    if (!Z()) goto CODE_29B473;
    Lda(Ram::Overworld_OWSpr_XPosLo + y);
    CmpM(Ram::Overworld_OWSpr_XPosLo + x);
    if (Z()) goto CODE_29B477;
CODE_29B473:
    Dey();
    if (!Z()) goto CODE_29B449;
CODE_29B476:
    return;
CODE_29B477:
    LdaImm(0x20);
    Sta(0x053C + x);
    Cpy(0x01);
    if (Z()) { CODE_29B485(); return; }
    LdaImm(0x20);
    Sta(0x053C + y);
    CODE_29B485();
}

// CODE_29B485 ($29B485; line 82251): RTS.
void LevelEngine::CODE_29B485() {
    return;
}

// CODE_29B486 ($29B486; line 82256): the stationary sprites (Muncher, boats, the tank): their resting
// spot.
void LevelEngine::CODE_29B486() {
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0B);
    if (!Z()) { CODE_29B485(); return; }
    CODE_29B438();
    return;
}

// CODE_29B490 ($29B490; line 82266): the airship: faces the player, or flies off after a death on it.
void LevelEngine::CODE_29B490() {
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (!Z()) goto CODE_29B4BC;
    LdaImm(0x00);
    Sta(0x0E);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosHi + y);
    CmpM(Ram::Overworld_OWSpr_XPosHi + 0x01);
    if (Z()) goto CODE_29B4AA;
    if (C()) goto CODE_29B4B6;
    if (!C()) goto CODE_29B4B2;
CODE_29B4AA:
    Lda(Ram::Overworld_Mario_XPosLo + y);
    CmpM(Ram::Overworld_OWSpr_XPosLo + 0x01);
    if (C()) goto CODE_29B4B6;
CODE_29B4B2:
    LdaImm(0x01);
    Sta(0x0E);
CODE_29B4B6:
    Lda(0x0E);
    Sta(Ram::OWSpr02_Airship_FacingDirection + 0x01);
CODE_29B4BB:
    return;
CODE_29B4BC:
    Lda(Ram::Overworld_FleeingAirshipPosPtrIndex);
    Asl();
    Tay();
    Lda(kSMB3_FleeingAirshipYPosPtrs + y);
    Sta(0x00);
    Lda(kSMB3_FleeingAirshipYPosPtrs + 0x01 + y);
    Sta(0x01);
    Lda(kSMB3_FleeingAirshipXPosPtrs + y);
    Sta(0x02);
    Lda(kSMB3_FleeingAirshipXPosPtrs + 0x01 + y);
    Sta(0x03);
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x04);
    if (!Z()) goto CODE_29B512;
    Lda(Ram::Overworld_UsedReserveAnchorFlag);
    if (Z()) goto CODE_29B4E5;
    CODE_29B626();
    return;
CODE_29B4E5:
    LdaImm(0x00);
    Sta(0x053D);
    Ldy(0x1F2F);
    Cpy(0x06);
    if (C()) goto CODE_29B50D;
    LdaIndY(0x00);
    Sta(Ram::Overworld_OWSpr_YPosLo + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + 0x01);
    LdaIndY(0x02);
    Pha();
    And(0x0F);
    Sta(Ram::Overworld_OWSpr_XPosHi + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + 0x01);
    Pla();
    And(0xF0);
    Sta(Ram::Overworld_OWSpr_XPosLo + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + 0x01);
CODE_29B50D:
    LdxImm(0x01);
    CODE_29B6CD();
    return;
CODE_29B512:
    Lda(0x053D);
    if (Z()) goto CODE_29B4BB;
    Lda(0x9D);
    if (Z()) { CODE_29B51E(); return; }
    CODE_29B626();
    return;
}

// CODE_29B51E ($29B51E; line 82340): the airship's next landing spot from its table ($1F2F), past any within
// $40 of ($7E397D-$7E3981).
void LevelEngine::CODE_29B51E() {
top:
    Ldy(0x1F2F);
    Cpy(0x06);
    if (!C()) goto CODE_29B528;
    CODE_29B58F();
    return;
CODE_29B528:
    Lda(Ram::Overworld_OWSpr_XPosHi + 0x01);
    OraM(Ram::Overworld_OWSpr_XPosLo + 0x01);
    CmpM(Ind(0x02) + y);
    if (!Z()) goto CODE_29B539;
    Lda(Ram::Overworld_OWSpr_YPosLo + 0x01);
    CmpM(Ind(0x00) + y);
    if (Z()) goto CODE_29B589;
CODE_29B539:
    LdaIndY(0x00);
    Sta(0x04);
    LdaIndY(0x02);
    And(0x0F);
    Sta(0x06);
    LdaIndY(0x02);
    And(0xF0);
    Sta(0x05);
    Lda(0x04);
    Sec();
    Sbc(0x20);
    Sta(0x04);
    Lda(0x05);
    Sec();
    Sbc(0x20);
    Sta(0x05);
    Lda(0x06);
    Sbc(0x00);
    Sta(0x06);
    Ldx(0x072B);
    Dex();
CODE_29B561:
    Lda(0x7E397D + x);
    Sec();
    SbcM(0x04);
    Cmp(0x41);
    if (C()) goto CODE_29B583;
    Lda(0x7E3981 + x);
    Sec();
    SbcM(0x05);
    Sta(0x05);
    Lda(0x7E397F + x);
    SbcM(0x06);
    if (!Z()) goto CODE_29B583;
    Lda(0x05);
    Cmp(0x41);
    if (!C()) goto CODE_29B589;
CODE_29B583:
    Dex();
    if (!N()) goto CODE_29B561;
    CODE_29B597();
    return;
CODE_29B589:
    IncM(0x1F2F);
    goto top;
}

// CODE_29B58F ($29B58F; line 82401): out of spots: the flight ends.
void LevelEngine::CODE_29B58F() {
    Ldx(0x0C);
    LdaImm(0x00);
    Sta(0x053D);
    return;
}

// CODE_29B597 ($29B597; line 82407): set up the flight to the spot ($9E/$A2 steps, $A4 directions).
void LevelEngine::CODE_29B597() {
    Ldx(0x0C);
    Ldy(0x1F2F);
    LdaImm(0x00);
    Sta(Ram::OWSpr02_Airship_FacingDirection + 0x01);
    Sta(0xA4);
    LdaIndY(0x00);
    Sec();
    SbcM(Ram::Overworld_OWSpr_YPosLo + 0x01);
    Sta(0x9E);
    LdaIndY(0x02);
    And(0xF0);
    Sec();
    SbcM(Ram::Overworld_OWSpr_XPosLo + 0x01);
    Sta(0xA2);
    LdaIndY(0x02);
    And(0x0F);
    SbcM(Ram::Overworld_OWSpr_XPosHi + 0x01);
    Sta(0xA1);
    LdaIndY(0x02);
    And(0x0F);
    CmpM(Ram::Overworld_OWSpr_XPosHi + 0x01);
    if (Z()) goto CODE_29B5CB;
    if (!N()) goto CODE_29B5EB;
    if (N()) goto CODE_29B5D4;
CODE_29B5CB:
    LdaIndY(0x02);
    And(0xF0);
    CmpM(Ram::Overworld_OWSpr_XPosLo + 0x01);
    if (C()) goto CODE_29B5EB;
CODE_29B5D4:
    LdaImm(0x01);
    Sta(0xA4);
    LdaImm(0xFF);
    EorM(0xA1);
    Sta(0xA1);
    LdaImm(0xFF);
    EorM(0xA2);
    Sta(0xA2);
    IncM(0xA2);
    LdaImm(0x01);
    Sta(Ram::OWSpr02_Airship_FacingDirection + 0x01);
CODE_29B5EB:
    LdaIndY(0x00);
    CmpM(Ram::Overworld_OWSpr_YPosLo + 0x01);
    if (C()) goto CODE_29B600;
    LdaImm(0xFF);
    EorM(0x9E);
    Sta(0x9E);
    IncM(0x9E);
    Lda(0xA4);
    Ora(0x02);
    Sta(0xA4);
CODE_29B600:
    LdyImm(0x04);
CODE_29B602:
    Clc();
    LsrM(0x9E);
    RorM(0x9F);
    Clc();
    LsrM(0xA1);
    RorM(0xA2);
    RorM(0xA3);
    Dey();
    if (!N()) goto CODE_29B602;
    Lda(0xA2);
    Sta(0xA1);
    Lda(0xA3);
    Sta(0xA2);
    LdaImm(0x00);
    Sta(0xA3);
    LdaImm(0x01);
    Sta(0x9D);
    LdaImm(0x20);
    Sta(0x0711);
    CODE_29B626();
}

// CODE_29B626 ($29B626; line 82483): one frame of the airship's flight.
void LevelEngine::CODE_29B626() {
    Lda(0x0711);
    if (Z()) goto CODE_29B630;
    CODE_23878D();
    return;
CODE_29B630:
    Lda(Ram::Overworld_UsedReserveAnchorFlag);
    if (Z()) goto CODE_29B641;
    LdaImm(0x00);
    Sta(0x053D);
    Sta(0x1F2F);
    CODE_29B6CD();
    return;
CODE_29B641:
    LdaImm(0x47);  // Sound0063_BossDefeat
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x01);
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (Z()) goto CODE_29B651;
    CODE_29B6CD();
    return;
CODE_29B651:
    Lda(0xA4);
    And(0x01);
    if (!Z()) goto CODE_29B671;
    Lda(0xA3);
    Clc();
    AdcM(0xA2);
    Sta(0xA3);
    Lda(Ram::Overworld_OWSpr_XPosLo + 0x01);
    AdcM(0xA1);
    Sta(0x0510);
    Lda(Ram::Overworld_OWSpr_XPosHi + 0x01);
    Adc(0x00);
    Sta(Ram::Overworld_OWSpr_XPosHi + 0x01);
    CODE_29B688();
    return;
CODE_29B671:
    Lda(0xA3);
    Sec();
    SbcM(0xA2);
    Sta(0xA3);
    Lda(Ram::Overworld_OWSpr_XPosLo + 0x01);
    SbcM(0xA1);
    Sta(Ram::Overworld_OWSpr_XPosLo + 0x01);
    Lda(Ram::Overworld_OWSpr_XPosHi + 0x01);
    Sbc(0x00);
    Sta(Ram::Overworld_OWSpr_XPosHi + 0x01);
    CODE_29B688();
}

// CODE_29B688 ($29B688; line 82533): the flight's Y step.
void LevelEngine::CODE_29B688() {
    Lda(0xA4);
    And(0x02);
    if (!Z()) goto CODE_29B6A0;
    Lda(0xA0);
    Clc();
    AdcM(0x9F);
    Sta(0xA0);
    Lda(Ram::Overworld_OWSpr_YPosLo + 0x01);
    AdcM(0x9E);
    Sta(Ram::Overworld_OWSpr_YPosLo + 0x01);
    CODE_29B6AF();
    return;
CODE_29B6A0:
    Lda(0xA0);
    Sec();
    SbcM(0x9F);
    Sta(0xA0);
    Lda(Ram::Overworld_OWSpr_YPosLo + 0x01);
    SbcM(0x9E);
    Sta(Ram::Overworld_OWSpr_YPosLo + 0x01);
    CODE_29B6AF();
}

// CODE_29B6AF ($29B6AF; line 82554): the flight's end: the airship's new resting spot.
void LevelEngine::CODE_29B6AF() {
    LdxImm(0x01);
    DecM(0x053D);
    if (!Z()) { CODE_29B6CD(); return; }
    Lda(Ram::Overworld_OWSpr_YPosLo + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + 0x01);
    Lda(Ram::Overworld_OWSpr_XPosHi + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + 0x01);
    Lda(Ram::Overworld_OWSpr_XPosLo + 0x01);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + 0x01);
    LdxImm(0x01);
    IncM(0x1F2F);
    CODE_29B6CD();
}

// CODE_29B6CD ($29B6CD; line 82566): sprite X's resting spot is where it stands.
void LevelEngine::CODE_29B6CD() {
    Lda(Ram::Overworld_OWSpr_XPosLo + x);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + x);
    Lda(Ram::Overworld_OWSpr_XPosHi + x);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + x);
    return;
}

// CODE_29B6DA ($29B6DA; line 82575): a walking map sprite picks a direction (A), with four tries ($01).
void LevelEngine::CODE_29B6DA() {
    Sta(0x00);
    LdaImm(0x04);
    Sta(0x01);
    CODE_29B6E0();
}

// CODE_29B6E0 ($29B6E0; line 82579): try a random direction: not straight back, onto a path tile, not
// into a wall; out of tries, the sprite stops and its caller returns too.
void LevelEngine::CODE_29B6E0() {
top:
    Ldy(0x0C);
    DecM(0x00);
    Lda(Ram::Global_RandomByte02 + y);
    Asl();
    if (!C()) goto CODE_29B6EE;
    IncM(0x00);
    IncM(0x00);
CODE_29B6EE:
    Lda(0x00);
    And(0x03);
    Sta(0x00);
    EorM(0x052D + y);
    Cmp(0x01);
    if (Z()) goto top;
    DecM(0x01);
    if (!N()) goto CODE_29B707;
    LdaImm(0x00);
    Sta(0x053C + y);
    // PLA / PLA / RTS: out of the JSR CODE_29B6DA's caller (CODE_29B36E).
    DiscardCallerReturn();
    return;
CODE_29B707:
    if (!Z()) goto CODE_29B710;
    Lda(0x052D + y);
    Eor(0x01);
    Sta(0x00);
CODE_29B710:
    Ldx(0x00);
    CODE_29B778();
    Lda(0x00);
    Asl();
    Tax();
    Lda(kDATA_218DBC + x);
    Sta(0x0E);
    Lda(kDATA_218DBC + 0x01 + x);
    Sta(0x0F);
    Ldy(0x02);
    LdaLongY(0x2E);
    LdyImm(0x08);
CODE_29B729:
    CmpM(Ind(0x0E) + y);
    if (Z()) goto CODE_29B732;
    Dey();
    if (!N()) goto CODE_29B729;
    if (N()) goto top;
CODE_29B732:
    Ldy(0x0C);
    Lda(0x00);
    Clc();
    Adc(0x04);
    Tax();
    CODE_29B778();
    Ldy(0x02);
    LdaLongY(0x2E);
    LdyImm(0x11);
CODE_29B743:
    CmpM(kDATA_21E7FC + y);
    if (!Z()) goto CODE_29B74B;
    goto top;
CODE_29B74B:
    Dey();
    if (!Z()) goto CODE_29B743;
    Ldx(0x0C);
    LdyImm(0x04);
CODE_29B752:
    CmpM(kDATA_21E80D + y);
    if (Z()) goto CODE_29B767;
    Dey();
    if (!Z()) goto CODE_29B752;
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Pla();
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_29B772;
CODE_29B767:
    LdaImm(0x20);
    CmpM(0x053C + x);
    if (!Z()) goto CODE_29B772;
    Asl();
    Sta(0x053C + x);
CODE_29B772:
    Lda(0x00);
    Sta(0x052D + x);
    return;
}

// CODE_29B778 ($29B778; line 82672): the Map16 tile next to sprite Y in direction X ($2E pointer, $02
// index).
void LevelEngine::CODE_29B778() {
    Lda(Ram::Overworld_OWSpr_YPosLo + y);
    Clc();
    AdcM(kDATA_21E7E5 + x);
    Sta(0x02);
    Lda(Ram::Overworld_OWSpr_XPosLo + y);
    Clc();
    AdcM(kDATA_21E7ED + x);
    Sta(0x03);
    Lda(Ram::Overworld_OWSpr_XPosHi + y);
    AdcM(kDATA_21E7F5 + x);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Clc();
    Adc(0xF0);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + x);
    Adc(0x00);
    Sta(0x2F);
    Lda(0x03);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Sta(0x02);
    return;
}

// SMB3_ProcessOverworldSprites_Main ($29B7AE; line 82703): the map sprites' frame: run them, then
// draw them ($1F25 rotates which get OAM first).
void LevelEngine::SMB3_ProcessOverworldSprites_Main() {
    CODE_29B2F9();
    CODE_29BD33();
    LdaImm(0x0D);
    Sta(0x0C);
    IncM(0x1F25);
    Lda(0x1F25);
    Cmp(0x0B);
    if (!C()) goto CODE_29B7C5;
    Stz(0x1F25);
CODE_29B7C5:
    Stz(0x05);
    Ldy(0x0C);
    if (Z()) goto CODE_29B7DD;
    Dey();
    Tya();
    Clc();
    AdcM(0x1F25);
    Cmp(0x0B);
    if (!C()) goto CODE_29B7D7;
    Sbc(0x0B);
CODE_29B7D7:
    Tax();
    Lda(kDATA_21E872 + x);
    Sta(0x05);
CODE_29B7DD:
    Ldx(0x0C);
    Lda(Ram::Overworld_OWSpr_XOffscreenFlag + x);
    if (Z()) goto CODE_29B7E7;
    CODE_29B7FC();
    if (Unwound()) return;
CODE_29B7E7:
    DecM(0x0C);
    if (!N()) goto CODE_29B7C5;
    CODE_29B7EB();
}

// CODE_29B7EB ($29B7EB; line 82738): on the normal process, the walk counter $053C every fourth frame.
void LevelEngine::CODE_29B7EB() {
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (!Z()) goto CODE_29B7FB;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_29B7FB;
    IncM(0x053C);
CODE_29B7FB:
    return;
}

// CODE_29B7FC ($29B7FC; line 82749): draw one map sprite, by its ID through DATA_29B80C.
void LevelEngine::CODE_29B7FC() {
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    CpxM(0xA5);
    if (!Z()) goto CODE_29B808;
    Cpx(0x00);
    if (Z()) goto CODE_29B808;
    return;
CODE_29B808:
    const uint8_t index = ExecutePtrAbsolute(kDATA_29B80C);
    switch (index) {
        case 0: CODE_29B331(); return;
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 16: CODE_29B82E(); return;
        default: DispatchOverrun("DATA_29B80C", index);
    }
}

// CODE_29B82E ($29B82E; line 82779): its OAM position (the canoe sits lower).
void LevelEngine::CODE_29B82E() {
    LdaImm(0x00);
    Ldy(Ram::Overworld_OWSpr_SpriteID + x);
    Cpy(0x10);  // SpriteID_OWSpr10_Canoe
    if (!Z()) goto CODE_29B840;
    Ldy(Ram::Overworld_OWSpr_YPosLo + x);
    Cpy(0xF0);
    if (Z()) goto CODE_29B840;
    LdaImm(0x07);
CODE_29B840:
    Ldy(0x05);
    Clc();
    AdcM(Ram::Overworld_OWSpr_YPosLo + x);
    Sta(OAMBuffer::YDisp(0x26) + y);
    Lda(Ram::Overworld_OWSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(OAMBuffer::XDisp(0x26) + y);
    Ldx(0x0C);
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    Sta(0x07);
    LdxImm(0x08);
    Cmp(0x10);  // SpriteID_OWSpr10_Canoe
    if (C()) { CODE_29B879(); return; }
    Cmp(0x01);  // SpriteID_OWSpr01_Help
    if (!Z()) goto CODE_29B869;
    LdxImm(0x30);
    CODE_29B879();
    return;
CODE_29B869:
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0B);
    if (!Z()) { CODE_29B879(); return; }
    Ldy(0x0C);
    Lda(0x053C + y);
    if (Z()) { CODE_29B879(); return; }
    LdxImm(0x04);
    CODE_29B879();
}

// CODE_29B879 ($29B879; line 82816): its tiles; a sprite the player stands on is entered (process $0F).
void LevelEngine::CODE_29B879() {
    Stx(0x08);
    Lda(0x07);
    Asl();
    Clc();
    AdcM(0x07);
    Tax();
    Cpx(0x09);  // SpriteID_OWSpr03_HammerBro*$03
    if (!C()) goto CODE_29B897;
    Cpx(0x30);  // SpriteID_OWSpr10_Canoe*$03
    if (Z()) goto CODE_29B897;
    Cpx(0x27);  // SpriteID_OWSpr0D_Boat*$03
    if (!C()) goto CODE_29B892;
    Cpx(0x30);  // SpriteID_OWSpr10_Canoe*$03
    if (!C()) goto CODE_29B897;
CODE_29B892:
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (!Z()) goto CODE_29B89F;
CODE_29B897:
    Inx();
    Lda(Ram::Global_FrameCounter);
    AndM(0x08);
    if (Z()) goto CODE_29B89F;
    Inx();
CODE_29B89F:
    Ldy(0x05);
    Lda(kDATA_21E80F + x);
    Sta(OAMBuffer::Tile(0x26) + y);
    Lda(kDATA_21E83F + x);
    Sta(OAMBuffer::Prop(0x26) + y);
    Tya();
    Lsr();
    Lsr();
    Tax();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x26) + x);
    Ldx(0x0C);
    Lda(Ram::Overworld_OWSpr_SpriteID + x);
    Cmp(0x01);  // SpriteID_OWSpr01_Help
    if (Z()) goto CODE_29B8C3;
    Cmp(0x10);  // SpriteID_OWSpr10_Canoe
    if (!C()) goto CODE_29B8C4;
CODE_29B8C3:
    return;
CODE_29B8C4:
    Cmp(0x07);  // SpriteID_OWSpr07_Muncher
    if (Z()) goto CODE_29B8DD;
    Cmp(0x09);  // SpriteID_OWSpr09_NSpade
    if (!C()) goto CODE_29B8D0;
    Cmp(0x0D);  // SpriteID_OWSpr0D_Boat
    if (!C()) goto CODE_29B8DD;
CODE_29B8D0:
    Lda(0x052D + x);
    if (!Z()) goto CODE_29B8DD;
    Lda(OAMBuffer::Prop(0x26) + y);
    Eor(0x40);
    Sta(OAMBuffer::Prop(0x26) + y);
CODE_29B8DD:
    Ldy(0x0C);
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    Cmp(0x02);  // SpriteID_OWSpr02_Airship
    if (Z()) goto CODE_29B8F3;
    Cmp(0x09);  // SpriteID_OWSpr09_NSpade
    if (!C()) goto CODE_29B8EE;
    Cmp(0x10);  // SpriteID_OWSpr10_Canoe
    if (!C()) goto CODE_29B8F3;
CODE_29B8EE:
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (!Z()) goto CODE_29B953;
CODE_29B8F3:
    Lda(0x0417);
    if (!Z()) goto CODE_29B953;
    Lda(Ram::Overworld_ScrollMapTimer);
    if (!Z()) goto CODE_29B953;
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (!Z()) goto CODE_29B953;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_OWSpr_InitialYPosLo + y);
    CmpM(Ram::Overworld_Mario_YPosLo + x);
    if (!Z()) goto CODE_29B953;
    Lda(Ram::Overworld_OWSpr_InitialXPosHi + y);
    CmpM(Ram::Overworld_Mario_XPosHi + x);
    if (!Z()) goto CODE_29B953;
    Lda(Ram::Overworld_OWSpr_InitialXPosLo + y);
    CmpM(Ram::Overworld_Mario_XPosLo + x);
    if (!Z()) goto CODE_29B953;
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x073F + x);
    Sta(0x0728);
    Lda(Ram::Overworld_OWSpr_SpriteID + y);
    Sta(Ram::Overworld_OWSprIDBeingEntered);
    Cmp(0x09);  // SpriteID_OWSpr09_NSpade
    if (Z()) goto CODE_29B934;
    Cmp(0x0A);  // SpriteID_OWSpr0A_BlueToadHouse
    if (!Z()) goto CODE_29B93D;
CODE_29B934:
    Lda(0x7E396D);
    Ina();
    Sta(0x7E396D);
CODE_29B93D:
    Phb();
    LdaImm(0x7E);  // !RAM_SMB3_Overworld_OWSpr_HammerBroPrizeTable>>16
    Pha();
    Plb();
    Lda(Abs(0x3956) + y);  // DB = $7E: Overworld_OWSpr_HammerBroPrizeTable
    Sta(Abs(0x3963));
    Plb();
    LdaImm(0x0F);
    Sta(Ram::Overworld_CurrentProcess);
    // PLA / PLA / JMP CODE_29B7EB: drop the JSR CODE_29B7FC's return, so
    // CODE_29B7EB's RTS ends SMB3_ProcessOverworldSprites_Main's loop.
    CODE_29B7EB();
    DiscardCallerReturn();
    return;
CODE_29B953:
    return;
}

// CODE_29B9C4 ($29B9C4; line 83014): the map's entry animation, by $59 through DATA_29B9CB.
void LevelEngine::CODE_29B9C4() {
    Lda(Ram::Overworld_PlayerEntryAnimation);
    const uint8_t index = ExecutePtrAbsolute(kDATA_29B9CB);
    switch (index) {
        case 0: CODE_29B9D5(); return;
        case 1: CODE_29A8D7(); return;
        case 2: CODE_29BA66(); return;
        default: DispatchOverrun("DATA_29B9CB", index);
    }
}

// CODE_29B9D1 ($29B9D1; line 83023): its JSL entry.
void LevelEngine::CODE_29B9D1() {
    CODE_29B9C4();
    return;
}

// CODE_29B9D5 ($29B9D5; line 83027): entry animation 0: the eight sparkles' start, around the player or
// the screen.
void LevelEngine::CODE_29B9D5() {
    LdaImm(0x24);  // Sound0063_PSwitchRunningOut
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x07);
CODE_29B9DC:
    Lda(kDATA_21E88A + x);
    Sta(0x8A + x);
    Dex();
    if (!N()) goto CODE_29B9DC;
    Ldx(0x92);
    if (!Z()) goto CODE_29B9F0;
    LdaImm(0x80);
    Sta(0x7F);
    Sta(0x80);
    if (!Z()) { CODE_29BA45(); return; }
CODE_29B9F0:
    Cpx(0x01);
    if (!Z()) goto CODE_29BA10;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    AdcM(0x0210);
    Sta(0x7F);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sta(0x80);
    LdaImm(0x86);
    Sta(0x0411);
    LdaImm(0xD0);
    Sta(0x0412);
    CODE_29BA2B();
    return;
CODE_29BA10:
    LdaImm(0x88);
    Sta(0x7F);
    LdaImm(0x5C);
    Sta(0x80);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    AdcM(0x0210);
    Sta(0x0411);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sta(0x0412);
    IncM(Ram::Overworld_CurrentWarpWhistleState);
    CODE_29BA2B();
}

// CODE_29BA2B ($29BA2B; line 83071): their centre on the player.
void LevelEngine::CODE_29BA2B() {
    Ldx(0x7F);
    Lda(0x0411);
    CODE_29BC37();
    Sta(0x7D);
    Stx(0x03FF);
    Ldx(0x80);
    Lda(0x0412);
    CODE_29BC37();
    Sta(0x88);
    Stx(0x0400);
    CODE_29BA45();
}

// CODE_29BA45 ($29BA45; line 83082): their start.
void LevelEngine::CODE_29BA45() {
    LdaImm(0x00);
    Sta(0x85);
    Sta(0x87);
    Sta(0x79);
    LdaImm(0x4C);
    Sta(0x86);
    LdaImm(0x09);
    Sta(0x82);
    IncM(0x0059);
    Ldx(0x92);
    Cpx(0x02);
    if (Z()) goto CODE_29BA62;
    CODE_238C1B();
CODE_29BA62:
    return;
}

// CODE_29BA66 ($29BA66; line 83106): entry animation 2: the sparkles circle in; then the normal process.
void LevelEngine::CODE_29BA66() {
    Lda(0x87);
    if (!Z()) goto CODE_29BA7A;
    Lda(0x79);
    Clc();
    Adc(0x04);
    Cmp(0x5F);
    if (C()) goto CODE_29BA76;
    CODE_29BAF7();
    return;
CODE_29BA76:
    LdaImm(0x01);
    Sta(0x87);
CODE_29BA7A:
    Lda(0x92);
    if (Z()) { CODE_29BABA(); return; }
    Lda(0x7F);
    CmpM(0x0411);
    if (C()) goto CODE_29BA91;
    AdcM(0x03FF);
    Tax();
    DecM(0x7D);
    if (N()) { CODE_29BA9A(); return; }
    Inx();
    CODE_29BA9A();
    return;
CODE_29BA91:
    SbcM(0x03FF);
    Tax();
    DecM(0x7D);
    if (N()) { CODE_29BA9A(); return; }
    Dex();
    CODE_29BA9A();
}

// CODE_29BA9A ($29BA9A; line 83143): the circle's radius steps.
void LevelEngine::CODE_29BA9A() {
    Stx(0x7F);
    Lda(0x80);
    CmpM(0x0412);
    if (C()) goto CODE_29BAAF;
    AdcM(0x0400);
    Tax();
    DecM(0x88);
    if (N()) { CODE_29BAB8(); return; }
    Inx();
    CODE_29BAB8();
    return;
CODE_29BAAF:
    SbcM(0x0400);
    Tax();
    DecM(0x88);
    if (N()) { CODE_29BAB8(); return; }
    Dex();
    CODE_29BAB8();
}

// CODE_29BAB8 ($29BAB8; line 83161): RTS.
void LevelEngine::CODE_29BAB8() {
    Stx(0x80);
    CODE_29BABA();
}

// CODE_29BABA ($29BABA; line 83163): move and draw the eight sparkles.
void LevelEngine::CODE_29BABA() {
    Lda(0x79);
    Sec();
    Sbc(0x04);
    if (!Z()) { CODE_29BAF7(); return; }
    LdaImm(0x00);
    Sta(0x0059);
    Sta(0x87);
    Lda(0x92);
    Cmp(0x02);
    if (Z()) goto CODE_29BAEC;
    Ldx(0x0738);
    Lda(0x1DC6 + x);
    Cmp(0x09);
    if (!C()) goto CODE_29BAEC;
    Sec();
    Sbc(0x0A);
    Sta(Ram::SpadeGame_CurrentDiceRoll);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Tay();
    Iny();
    Tya();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x49 + x);
CODE_29BAEC:
    Ldx(0x92);
    Cpx(0x02);
    if (Z()) goto CODE_29BAF6;
    CODE_238C1B();
CODE_29BAF6:
    return;
}

// CODE_29BAF7 ($29BAF7; line 83203): one sparkle's OAM.
void LevelEngine::CODE_29BAF7() {
    Sta(0x79);
    Lda(0x84);
    Clc();
    Adc(0x20);
    Sta(0x84);
    if (!C()) goto CODE_29BB0E;
    Lda(0x85);
    Eor(0x01);
    Sta(0x85);
    Tax();
    Lda(kDATA_21E8A2 + x);
    Sta(0x86);
CODE_29BB0E:
    LdyImm(0x00);
    LdxImm(0x07);
    Lda(0x7E);
    Clc();
    Adc(0x70);
    Sta(0x7E);
    if (!C()) goto CODE_29BB1D;
    LdyImm(0x01);
CODE_29BB1D:
    Sty(0x81);
CODE_29BB1F:
    Lda(0x8A + x);
    Clc();
    AdcM(0x81);
    And(0x1F);
    Sta(0x8A + x);
    CODE_29BB3C();
    CODE_29BBF3();
    Dex();
    if (!N()) goto CODE_29BB1F;
    Ldx(0x92);
    Cpx(0x02);
    if (Z()) goto CODE_29BB3B;
    CODE_238C1B();
CODE_29BB3B:
    return;
}

// CODE_29BB3C ($29BB3C; line 83245): sparkle X's position on the circle.
void LevelEngine::CODE_29BB3C() {
    Lda(0x8A + x);
    And(0x0F);
    Tay();
    Lda(kDATA_21E892 + y);
    Sta(0x00);
    Lda(0x79);
    Ldy(0x82);
    CODE_29BBD4();
    Lda(0x8A + x);
    And(0x18);
    Cmp(0x10);
    if (!C()) goto CODE_29BB60;
    LdaImm(0xFF);
    Sta(0x00);
    Lda(0x7F);
    SbcM(0x02);
    CODE_29BB68();
    return;
CODE_29BB60:
    LdaImm(0x01);
    Sta(0x00);
    Lda(0x7F);
    AdcM(0x02);
    CODE_29BB68();
}

// CODE_29BB68 ($29BB68; line 83269): its X, hidden when it wraps.
void LevelEngine::CODE_29BB68() {
    Sta(0x69 + x);
    Sta(0x06);
    Lda(0x7F);
    Sta(0x07);
    CODE_29BC17();
    Lda(0x05);
    if (N()) { CODE_29BBC9(); return; }
    Lda(0x69 + x);
    Clc();
    Adc(0x08);
    Sta(0x09);
    Sta(0x06);
    CODE_29BC17();
    Lda(0x05);
    if (N()) { CODE_29BBC9(); return; }
    Lda(0x8A + x);
    Clc();
    Adc(0x08);
    And(0x0F);
    Tay();
    Lda(kDATA_21E892 + y);
    Sta(0x00);
    Lda(0x79);
    Ldy(0x82);
    CODE_29BBD4();
    Lda(0x8A + x);
    Sec();
    Sbc(0x08);
    And(0x18);
    Cmp(0x10);
    if (!C()) goto CODE_29BBB1;
    LdaImm(0xFF);
    Sta(0x00);
    Lda(0x80);
    SbcM(0x02);
    CODE_29BBB9();
    return;
CODE_29BBB1:
    LdaImm(0x01);
    Sta(0x00);
    Lda(0x80);
    AdcM(0x02);
    CODE_29BBB9();
}

// CODE_29BBB9 ($29BBB9; line 83312): its Y, hidden when it wraps.
void LevelEngine::CODE_29BBB9() {
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x06);
    Lda(0x80);
    Sta(0x07);
    CODE_29BC17();
    Lda(0x05);
    if (N()) { CODE_29BBC9(); return; }
    return;
}

// CODE_29BBC9 ($29BBC9; line 83322): hide the sparkle.
void LevelEngine::CODE_29BBC9() {
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0x00);
    Sta(0x69 + x);
    Sta(0x09);
    return;
}

// CODE_29BBD4 ($29BBD4; line 83330): the radius times the sine ($00 the sign).
void LevelEngine::CODE_29BBD4() {
    Sta(0x01);
    LdaImm(0x00);
    Sta(0x02);
    Sta(0x03);
CODE_29BBDC:
    AslM(0x03);
    RolM(0x02);
    AslM(0x00);
    if (!C()) goto CODE_29BBEF;
    Lda(0x03);
    Clc();
    AdcM(0x01);
    Sta(0x03);
    if (!C()) goto CODE_29BBEF;
    IncM(0x02);
CODE_29BBEF:
    Dey();
    if (!Z()) goto CODE_29BBDC;
    return;
}

// CODE_29BBF3 ($29BBF3; line 83351): the sparkle's second tile.
void LevelEngine::CODE_29BBF3() {
    Txa();
    Asl();
    Asl();
    Tay();
    Lda(0x69 + x);
    Sta(OAMBuffer::XDisp(0x26) + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(OAMBuffer::YDisp(0x26) + y);
    Lda(0x86);
    Sta(OAMBuffer::Tile(0x26) + y);
    LdaImm(0x32);
    Sta(OAMBuffer::Prop(0x26) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x26) + y);
    Ply();
    return;
}

// CODE_29BC17 ($29BC17; line 83374): $05 = $FF when the coordinate in $06 wrapped across its centre $07.
void LevelEngine::CODE_29BC17() {
    Lda(0x06);
    EorM(0x07);
    And(0x80);
    if (Z()) goto CODE_29BC2D;
    Lda(0x00);
    if (!N()) goto CODE_29BC29;
    Lda(0x06);
    if (N()) goto CODE_29BC32;
    if (!N()) goto CODE_29BC2D;
CODE_29BC29:
    Lda(0x06);
    if (!N()) goto CODE_29BC32;
CODE_29BC2D:
    LdaImm(0x01);
    Sta(0x05);
    return;
CODE_29BC32:
    LdaImm(0xFF);
    Sta(0x05);
    return;
}

// CODE_29BC37 ($29BC37; line 83400): X = |A - X| * 8 / $17 (the sparkles' step).
void LevelEngine::CODE_29BC37() {
    Stx(0x03);
    Sta(0x04);
    Sec();
    SbcM(0x03);
    Sta(0x00);
    Lda(0x04);
    CmpM(0x03);
    if (C()) goto CODE_29BC4E;
    Lda(0x00);
    Eor(0xFF);
    Adc(0x01);
    Sta(0x00);
CODE_29BC4E:
    LdaImm(0x00);
    Sta(0x02);
    LdyImm(0x07);
CODE_29BC54:
    AslM(0x02);
    RolM(0x00);
    Rol();
    if (C()) goto CODE_29BC5F;
    Cmp(0x17);
    if (!C()) goto CODE_29BC63;
CODE_29BC5F:
    Sbc(0x17);
    IncM(0x02);
CODE_29BC63:
    Dey();
    if (!N()) goto CODE_29BC54;
    Ldx(0x02);
    return;
}

// CODE_29BC69 ($29BC69; line 83435): mark the flipped panel's level cleared (Overworld_LevelsClearedBits).
void LevelEngine::CODE_29BC69() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x073F + x);
    if (!Z()) goto CODE_29BCBD;
    LdyImm(0x06);
    Lda(Ram::Overworld_Mario_YPosLo + x);
CODE_29BC75:
    CmpM(kDATA_21E8A4 + y);
    if (Z()) goto CODE_29BC7F;
    Dey();
    if (!N()) goto CODE_29BC75;
    LdyImm(0x07);
CODE_29BC7F:
    Sty(0x0C);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x00);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x00);
    Tay();
    wideHalf_ = 0;
    Cpx(0x00);
    if (Z()) goto CODE_29BC9B;
    if (wideClears) {
        wideHalf_ = 1; // not in the cartridge: a wide pack map's player 2 has his own half, not +$40
        goto CODE_29BC9B;
    }
    Tya();
    Clc();
    Adc(0x40);
    Tay();
CODE_29BC9B:
    Ldx(0x0C);
    Lda(ClearsAt(y));
    OraM(kDATA_21E8AB + x);
    Sta(ClearsAt(y));
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0x60);
    if (Z()) goto CODE_29BCB0;
    Cmp(0xE3);
    if (!Z()) goto CODE_29BCBD;
CODE_29BCB0:
    if (wideClears) {
        wideHalf_ ^= 1; // the other player's half
    } else {
        Tya();
        Eor(0x40);
        Tay();
    }
    Lda(ClearsAt(y));
    OraM(kDATA_21E8AB + x);
    Sta(ClearsAt(y));
CODE_29BCBD:
    return;
}

// CODE_29BCBE ($29BCBE; line 83492): sprite X's offscreen flag, against the screen's columns ($23/$24).
void LevelEngine::CODE_29BCBE() {
    LdyImm(0x00);
    Lda(Ram::Overworld_OWSpr_InitialXPosHi + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x01);
    Lda(Ram::Overworld_OWSpr_InitialXPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x01);
    Sta(0x01);
    Lda(0x23);
    Sec();
    Sbc(0x02);
    CmpM(0x01);
    if (!C()) goto CODE_29BCE5;
    Lda(0x24);
    CmpM(0x01);
    if (C()) goto CODE_29BCE5;
    LdyImm(0x01);
CODE_29BCE5:
    Tya();
    Sta(Ram::Overworld_OWSpr_XOffscreenFlag + x);
    return;
}

// CODE_29BCEA ($29BCEA; line 83523): the canoe: carries the player once he boards it.
void LevelEngine::CODE_29BCEA() {
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Player_InCanoeFlag);
    if (Z()) goto CODE_29BD0D;
    Lda(Ram::Level_Player_XPosHi + y);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + x);
    Sta(Ram::Overworld_OWSpr_YPosLo + x);
    Lda(Ram::Overworld_Mario_XPosLo + y);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + x);
    Sta(Ram::Overworld_OWSpr_XPosLo + x);
    Lda(Ram::Overworld_Mario_XPosHi + y);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + x);
    Sta(Ram::Overworld_OWSpr_XPosHi + x);
CODE_29BD0D:
    Lda(Ram::Overworld_Mario_MovementTimer + y);
    OraM(0x073F + y);
    if (!Z()) goto CODE_29BD32;
    Lda(Ram::Level_Player_XPosHi + y);
    CmpM(Ram::Overworld_OWSpr_YPosLo + x);
    if (!Z()) goto CODE_29BD32;
    Lda(Ram::Overworld_Mario_XPosHi + y);
    CmpM(Ram::Overworld_OWSpr_XPosHi + x);
    if (!Z()) goto CODE_29BD32;
    Lda(Ram::Overworld_Mario_XPosLo + y);
    CmpM(Ram::Overworld_OWSpr_XPosLo + x);
    if (!Z()) goto CODE_29BD32;
    LdaImm(0x01);
    Sta(Ram::Overworld_Player_InCanoeFlag);
CODE_29BD32:
    return;
}

// CODE_29BD33 ($29BD33; line 83556): NOP / RTS.
void LevelEngine::CODE_29BD33() {
    // NOP
    return;
}

// CODE_29CDB2 ($29CDB2; line 85637): the star's palette cycle on the map (DATA_29CD77 by $02C7).
void LevelEngine::CODE_29CDB2() {
    Lda(0x02C7);
    And(0x03);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_29CD77 + x);
    Sta(0x0D);
    Lda(kDATA_29CD77 + 0x01 + x);
    Sta(0x0E);
    Lda(kDATA_29CD77 + 0x02 + x);
    Sta(0x0F);
    Rep(0x20);
    LdyImm(0x1E);
CODE_29CDD4:
    LdaLongY(0x0D);
    Sta(PaletteMirror::LowByte(0xF0) + y);
    Dey();
    Dey();
    if (!N()) goto CODE_29CDD4;
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
    return;
}

} // namespace Games::SMB3
