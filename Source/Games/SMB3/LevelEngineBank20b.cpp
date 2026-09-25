// The level engine's routines, $20E802-$20EF4E (M4; see LevelEngine.h):
// the Toad House chest, CODE_20E856 (the player's frame when something
// else has him: a freeze, death, the coin-heaven warp, the smoke puff, the
// size change, the goal walk, boarding an airship, a pipe or a door), the
// pipe travel CODE_20EBBA, the deaths CODE_20EE03 and the smoke puff.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (this stretch of bank $20 sits at its
// names). Two routines here dispatch with `JMP ($0000)` through a `dw`
// table (CODE_20EBBA, CODE_20EE03): their targets are not in the unit's
// routine list, so each is translated inside its dispatcher, switched on
// the address the table holds, with the listing's labels as `goto`s.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kToadHouseChestContents = 0x218A7E;  // SMB3_ToadHouseChestContents
// SMB3_ToadHouseChestContents_RandomSuits - SMB3_ToadHouseChestContents.
constexpr uint8_t kChestRandomSuitsOffset = 0x05;
constexpr uint32_t kDATA_218A92 = 0x218A92;  // the random chests' base index (read at -$05,x)
constexpr uint32_t kDATA_218A97 = 0x218A97;  // the random chests' offset per random nibble
constexpr uint32_t kDATA_218AA7 = 0x218AA7;  // the chest item's X by the player's third of the room
constexpr uint32_t kDATA_218AAA = 0x218AAA;  // the door-walk overlay's X offset per power-up (facing left)
constexpr uint32_t kDATA_218AB1 = 0x218AB1;  // and facing right
constexpr uint32_t kDATA_218AB8 = 0x218AB8;  // its Y offset per power-up
constexpr uint32_t kDATA_218ABF = 0x218ABF;  // the scripted walk's facing bits
constexpr uint32_t kDATA_218AC1 = 0x218AC1;  // a sideways pipe's X speed by direction
constexpr uint32_t kDATA_218AC3 = 0x218AC3;  // a vertical pipe's Y speed by direction
constexpr uint32_t kDATA_218AC5 = 0x218AC5;  // the airship-pipe scroll's $25
constexpr uint32_t kDATA_218AC7 = 0x218AC7;  // its X scroll step, low
constexpr uint32_t kDATA_218AC9 = 0x218AC9;  // and high
constexpr uint32_t kDATA_218ACB = 0x218ACB;  // the vertical-scroll pipe's probe Y offset
constexpr uint32_t kDATA_218ACD = 0x218ACD;  // a vertical level's pipe probe offsets (X, Y pairs)
constexpr uint32_t kDATA_218ADD = 0x218ADD;  // a vertical level's pipe step per direction
constexpr uint32_t kDATA_218AE1 = 0x218AE1;  // the pipe state for the exit direction
constexpr uint32_t kDATA_218AE5 = 0x218AE5;  // the smoke puff's tiles per frame
constexpr uint32_t kDATA_2199C7 = 0x2199C7;  // the pose per power-up (airship jump)
constexpr uint32_t kDATA_21E958 = 0x21E958;  // the walking poses per power-up
constexpr uint32_t kDATA_21E974 = 0x21E974;  // the size-change poses
constexpr uint32_t kDATA_21E9A4 = 0x21E9A4;  // the Kuribo's shoe poses
constexpr uint32_t kDATA_21E9E5 = 0x21E9E5;  // the standing pose per power-up
constexpr uint32_t kDATA_20E979 = 0x20E979;  // CODE_20E975's airship-boarding states
constexpr uint32_t kDATA_20EBAE = 0x20EBAE;  // CODE_20EBBA's pipe states ($0377)
constexpr uint32_t kDATA_20EDFB = 0x20EDFB;  // CODE_20EE03's death states
constexpr uint32_t kDATA_20EE4C = 0x20EE4C;  // the time-up death's tiles ($FF = none)
constexpr uint32_t kDATA_20EE53 = 0x20EE53;  // and their X

} // namespace

// CODE_20E802 ($20E802; line 9194): the RTL CODE_20E761 branches to.
void LevelEngine::CODE_20E802() {}

// SMB3_GetToadHouseChestItem_Main ($20E803; line 9200): the chest the
// player opened (X = item + 1, or 0 when he is not at a chest), and the
// item sprite rising out of it.
void LevelEngine::SMB3_GetToadHouseChestItem_Main() {
    LdaImm(0x84);
    Sec();
    SbcM(0x0602);
    Cmp(0x04);
    if (C()) goto CODE_20E853;
    LdyImm(0x00);
    Lda(Ram::Level_Player_XPosLo);
    Cmp(0x60);
    if (!C()) goto CODE_20E81B;
    Iny();
    Cmp(0x90);
    if (!C()) goto CODE_20E81B;
    Iny();
CODE_20E81B:
    LdaImm(0x80);
    Sta(0x052B);
    LdaImm(0x01);
    Sta(0x052A);
    Lsr();
    Sta(0x0528);
    Lda(kDATA_218AA7 + y);
    Sta(0x0529);
    LdaImm(0x14);
    Sta(0x037B);
    Sta(0x0564);
    Ldx(Ram::Level_ToadHouseChestContentsIndex);
    Dex();
    Cpx(kChestRandomSuitsOffset);
    if (N()) goto CODE_20E84D;
    Lda(Ram::Global_RandomByte02);
    And(0x0F);
    Tay();
    Lda(kDATA_218A97 + y);
    Clc();
    AdcM(kDATA_218A92 - kChestRandomSuitsOffset + x);
    Tax();
CODE_20E84D:
    Lda(kToadHouseChestContents + x);
    Tax();
    Inx();
    return;
CODE_20E853:
    LdxImm(0x00);
}

// CODE_20E856 ($20E856; line 9250): the player's frame while the level
// engine is not moving him -- frozen, dead, warping to coin heaven, in a
// smoke puff, flashing from a fire flower; else on to CODE_20E8C4.
void LevelEngine::CODE_20E856() {
    Lda(Ram::Level_Player_FreezePlayerTimer);
    if (Z()) goto CODE_20E86C;
    DecM(Ram::Level_Player_FreezePlayerTimer);
    CODE_20E237();
    Lda(0x05FC);
    if (Z()) return;
    CODE_23D10E();
    return;
CODE_20E86C:
    Lda(Ram::Level_Player_DeathState);
    if (Z()) goto CODE_20E874;
    CODE_20EE03();
    return;
CODE_20E874:
    Lda(Ram::Level_WarpToCoinHeavenTimer);
    if (!N()) goto CODE_20E8A4;
    LdaImm(0x00);
    Sta(Ram::Level_Player_ShowCarryingAnimationFlag);
    Sta(Ram::Level_Player_XSpeed);
    IncM(Ram::Level_WarpToCoinHeavenTimer);
    Lda(Ram::Level_WarpToCoinHeavenTimer);
    Sta(Ram::Level_Player_YSpeed);
    if (!Z()) goto CODE_20E88D;
    IncM(Ram::Level_WarpToCoinHeavenTimer);
CODE_20E88D:
    Lda(Ram::Level_Player_YPosHi);
    if (!N()) goto CODE_20E8A4;
    LdaImm(0x01);
    Sta(Ram::Level_Player_YPosHi);
    LdaImm(0xB0);
    Sta(Ram::Level_Player_YPosLo);
    LdaImm(0xD0);
    Sta(Ram::Level_WarpToCoinHeavenTimer);
    LdaImm(0x03);
    Sta(0x0414);
    return;
CODE_20E8A4:
    Lda(Ram::Level_Player_SmokePuffAnimationTimer);
    if (Z()) goto CODE_20E8AD;
    CODE_20EF39();
    return;
CODE_20E8AD:
    Lda(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    if (Z()) { CODE_20E8C4(); return; }
    Cmp(0x1F);
    if (!Z()) goto CODE_20E8BC;
    DecM(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    CODE_20E8C4();
    return;
CODE_20E8BC:
    CODE_20E237();
    DecM(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
}

// CODE_20E8C4 ($20E8C4; line 9310): the size change, the goal walk, and
// boarding an airship (scrolling with the player, then CODE_20E975's
// states); else CODE_20EA0C.
void LevelEngine::CODE_20E8C4() {
    Lda(Ram::Level_Player_SizeChangeAnimationTimer);
    if (Z()) goto CODE_20E8F3;
    Lsr();
    Lsr();
    Tax();
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_20E8D8;
    Stx(0x00);
    LdaImm(0x0B);
    Sec();
    SbcM(0x00);
    Tax();
CODE_20E8D8:
    And(0x01);
    Php();
    Lda(kDATA_21E974 + x);
    Sta(Ram::Level_Player_CurrentPose);
    Plp();
    Lda(Ram::Level_Player_CurrentPowerUp);
    Pha();
    LdaImm(0x01);
    Sta(Ram::Level_Player_CurrentPowerUp);
    CODE_20E237();
    Pla();
    Sta(Ram::Level_Player_CurrentPowerUp);
    DecM(Ram::Level_Player_SizeChangeAnimationTimer);
    return;
CODE_20E8F3:
    Lda(Ram::Level_Player_GoalWalkAnimationTimer);
    if (Z()) goto CODE_20E928;
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_20E905;
    Stz(Ram::Level_Player_InKuriboShoeFlag);
    LdaImm(0x18);
    Sta(Ram::Level_Player_SmokePuffAnimationTimer);
CODE_20E905:
    LdaImm(0x41);
    Sta(0xBD);
    CODE_20E237();
    Lda(0xA6);
    if (!Z()) goto CODE_20E928;
    DecM(Ram::Level_Player_GoalWalkAnimationTimer);
    LdaImm(0x14);
    Sta(Ram::Level_Player_XSpeed);
    CODE_20EB60();
    Lda(Ram::Level_Player_IsTanookiStatueTimer);
    if (Z()) return;
    Stz(Ram::Level_Player_IsTanookiStatueTimer);
    CODE_23C463();
    return;
CODE_20E928:
    Lda(Ram::Level_Player_BoardAirshipAnimationState);
    if (!Z()) goto CODE_20E930;
    CODE_20EA0C();
    return;
CODE_20E930:
    Pha();
    LdaImm(0x00);
    Sta(0x25);
    IncM(0x0210);
    if (!Z()) goto CODE_20E93F;
    IncM(0x12);
    IncM(0x0211);
CODE_20E93F:
    Rep(0x20);
    Lda(0x0210);
    Lsr();
    Lsr();
    Sta(0x0212);
    Sep(0x20);
    Lda(0x12);
    if (!Z()) goto CODE_20E956;
    Lda(0x0210);
    Cmp(0x60);
    if (!C()) goto CODE_20E970;
CODE_20E956:
    IncM(0x0550);
    Lda(0x0550);
    Clc();
    AdcM(0x055C);
    if (!C()) goto CODE_20E970;
    IncM(0x0216);
    Lda(0x75);
    Sec();
    Sbc(0x01);
    Sta(0x75);
    if (C()) goto CODE_20E970;
    DecM(0x5A);
CODE_20E970:
    Pla();
    CODE_20E975();
}

// CODE_20E975 ($20E975; line 9407): the airship-boarding state in A.
void LevelEngine::CODE_20E975() {
    const uint8_t index = ExecutePtrAbsolute(kDATA_20E979);
    switch (index) {
        case 0: CODE_20E983(); return;
        case 1: CODE_20E984(); return;
        case 2: CODE_20E9A2(); return;
        case 3: CODE_20E9CD(); return;
        case 4: CODE_20E9E8(); return;
        default: DispatchOverrun("DATA_20E979", index);
    }
}

// CODE_20E983 ($20E983; line 9417): state 0, nothing.
void LevelEngine::CODE_20E983() {}

// CODE_20E984 ($20E984; line 9422): state 1, walk right until the screen
// has scrolled $80, then jump.
void LevelEngine::CODE_20E984() {
    LdaImm(0xEF);
    Sta(0x0543);
    Lda(0x0210);
    Cmp(0x80);
    if (!C()) goto CODE_20E997;
    LdaImm(0xA0);
    Sta(Ram::Level_Player_YSpeed);
    IncM(Ram::Level_Player_BoardAirshipAnimationState);
CODE_20E997:
    LdaImm(0x01);
    Sta(0xBD);
    LdaImm(0x20);
    Sta(Ram::Level_Player_XSpeed);
    CODE_20EB60();
}

// CODE_20E9A2 ($20E9A2; line 9440): state 2, the jump.
void LevelEngine::CODE_20E9A2() {
    Lda(Ram::Level_Player_XPosLo);
    Cmp(0x36);
    if (!C()) { CODE_20E9CA(); return; }
    CODE_23DEA3();
    CODE_23DE53();
    Lda(Ram::Level_Player_YSpeed);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_Player_YSpeed);
    Cmp(0x0F);
    if (N()) { CODE_20E9BE(); return; }
    IncM(Ram::Level_Player_BoardAirshipAnimationState);
    CODE_20E9BE();
}

// CODE_20E9BE ($20E9BE; line 9453): draw the standing pose.
void LevelEngine::CODE_20E9BE() {
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21E9E5 + y);
    Sta(Ram::Level_Player_CurrentPose);
    CODE_20E237();
}

// CODE_20E9CA ($20E9CA; line 9460).
void LevelEngine::CODE_20E9CA() { CODE_20EB60(); }

// CODE_20E9CD ($20E9CD; line 9465): state 3, rise with the screen.
void LevelEngine::CODE_20E9CD() {
    LdaImm(0x02);
    Sta(0xBD);
    LdaImm(0xEC);
    Sta(Ram::Level_Player_YSpeed);
    CODE_20EB60();
    Lda(0x0216);
    Cmp(0x70);
    if (!C()) return;
    LdaImm(0x03);
    Sta(0x0414);
    IncM(Ram::Level_Player_BoardAirshipAnimationState);
}

// CODE_20E9E8 ($20E9E8; line 9482): state 4, fall onto the deck.
void LevelEngine::CODE_20E9E8() {
    Lda(0x05FC);
    if (Z()) return;
    CODE_23DEA3();
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_20E9FD;
    LdaImm(0x00);
    Sta(Ram::Level_Player_BoardAirshipAnimationState);
    Sta(Ram::Level_FreezeTimeLimitFlag);
CODE_20E9FD:
    Lda(Ram::Level_Player_YSpeed);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_Player_YSpeed);
    CODE_23CFCA();
    CODE_20E9BE();
}

// CODE_20EA0C ($20EA0C; line 9501): the door walk ($07BE), then the pipes
// ($0571: CODE_20EBBA while travelling, else the entry and exit).
void LevelEngine::CODE_20EA0C() {
    Lda(0x07BE);
    Cmp(0x03);
    if (N()) goto CODE_20EA31;
    Cmp(0x07);
    if (N()) goto CODE_20EA22;
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x02);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_20EA22;
    IncM(Ram::Level_Player_YPosHi);
CODE_20EA22:
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21E9E5 + y);
    Sta(Ram::Level_Player_CurrentPose);
    CODE_20E237();
    CODE_20EADC();
    return;
CODE_20EA31:
    Lda(0x0571);
    if (!N()) goto CODE_20EA3A;
    CODE_20EBBA();
    return;
CODE_20EA3A:
    if (!Z()) goto CODE_20EA3F;
    CODE_20EADB();
    return;
CODE_20EA3F:
    Lda(0x0510);
    if (!Z()) goto CODE_20EA70;
    Lda(0x0571);
    And(0x1C);
    Cmp(0x14);
    if (!Z()) goto CODE_20EA54;
    LdaImm(0x05);
    Sta(0x0377);
    goto CODE_20EA65;
CODE_20EA54:
    Lsr();
    Lsr();
    Sta(0x0414);
    Cmp(0x01);
    if (!Z()) goto CODE_20EA65;
    IncM(0x14);
    LdaImm(0x00);
    Sta(0x0713);
    return;
CODE_20EA65:
    Lda(0x0571);
    And(0x03);
    Ora(0x80);
    Sta(0x0571);
    return;
CODE_20EA70:
    Lda(0x0571);
    And(0x03);
    Cmp(0x02);
    if (!N()) goto CODE_20EAB2;
    Lda(0x0510);
    Cmp(0x10);
    if (N()) return;
    Pha();
    CODE_20EEF2();
    Pla();
    Cmp(0x24);
    if (!N()) return;
    Ldx(0xC4);
    LdaImm(0xF0);
    for (uint32_t i = 0; i < 12; ++i) Sta(OAMBuffer::YDisp(i) + x);
    return;
CODE_20EAB2:
    CODE_20EF15();
    Lda(0x0510);
    Cmp(0x10);
    if (C()) return;
    Lda(0xC4);
    Ldx(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_20EAC5;
    Clc();
    Adc(0x18);
CODE_20EAC5:
    // Also JSL'd on its own from CODE_20EBBA's state 1 (see there).
    Tax();
    LdaImm(0xF0);
    for (uint32_t i = 0; i < 6; ++i) Sta(OAMBuffer::YDisp(i) + x);
}

// CODE_20EADB ($20EADB; line 9612): the RTL for no pipe.
void LevelEngine::CODE_20EADB() {}

// CODE_20EADC ($20EADC; line 9615): the four-tile overlay drawn over the
// player in a doorway, at OAM $40.
void LevelEngine::CODE_20EADC() {
    LdyImm(0x40);
    Ldx(Ram::Level_Player_CurrentPowerUp);
    Lda(0xBD);
    Php();
    Lda(kDATA_218AB1 + x);
    Plp();
    if (!Z()) goto CODE_20EAEC;
    Lda(kDATA_218AAA + x);
CODE_20EAEC:
    Clc();
    AdcM(Ram::Level_Player_OnScreenXPos);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(2) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x00);
    Lda(kDATA_218AB8 + x);
    if (!N()) goto CODE_20EB09;
    DecM(0x00);
CODE_20EB09:
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    if (!C()) goto CODE_20EB10;
    IncM(0x00);
CODE_20EB10:
    Ldx(0x00);
    Cpx(0x01);
    if (!N()) return;
    Cmp(0xF0);
    if (C()) return;
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(2) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    LdaImm(0xB0);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(2) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(3) + y);
    CODE_27AA8E();
    Asl();
    Ora(0x20);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
}

// CODE_20EB60 ($20EB60; line 9681): a scripted walk ($BD bit 1: in the
// air) -- move, pick the pose, draw.
void LevelEngine::CODE_20EB60() {
    Lda(0xBD);
    And(0x02);
    if (Z()) goto CODE_20EB72;
    CODE_23DEA3();
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_2199C7 + y);
    CODE_20EBA7();
    return;
CODE_20EB72:
    Lda(0xBD);
    And(0x01);
    Tay();
    Lda(kDATA_218ABF + y);
    OraM(0xBD);
    Sta(0xBD);
    CODE_23DE53();
    Lda(Ram::Global_FrameCounter);
    And(0x06);
    Lsr();
    Sta(0x00);
    CODE_20EB89();
}

// CODE_20EB89 ($20EB89; line 9702): the walking pose, frame in A/$00.
void LevelEngine::CODE_20EB89() {
    Ldy(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_20EB9D;
    Asl();
    And(0x02);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_20EB97;
    LdyImm(0x01);
CODE_20EB97:
    Clc();
    AdcM(kDATA_21E9A4 + y);
    if (!Z()) { CODE_20EBA7(); return; }
CODE_20EB9D:
    Lda(Ram::Level_Player_CurrentPowerUp);
    Asl();
    Asl();
    OraM(0x00);
    Tay();
    Lda(kDATA_21E958 + y);
    CODE_20EBA7();
}

// CODE_20EBA7 ($20EBA7; line 9721): set the pose in A and draw.
void LevelEngine::CODE_20EBA7() {
    Sta(Ram::Level_Player_CurrentPose);
    CODE_20E237();
}

// CODE_20EBBA ($20EBBA; line 9734): travelling through a pipe, by $0377
// through DATA_20EBAE -- 0 none, 1 out of the top, 2 out of the bottom,
// 3/4 the airship-pipe scroll right/left, 5 the pipe travel itself.
void LevelEngine::CODE_20EBBA() {
    LdaImm(0x08);
    Sta(0x1A45);
    Lda(0x0377);
    Asl();
    Tay();
    Phb();
    Phk(0x20);
    Plb();
    Lda(Abs(0xEBAE) + y);
    Sta(Ram::Global_ScratchRAM00);
    Lda(Abs(0xEBAE + 1) + y);
    Sta(Ram::Global_ScratchRAM01);
    Plb();
    // JMP ($0000), in bank $20.
    switch (R16(0x0000)) {
        case 0xEBD5: return;  // CODE_20EBD5: RTS
        case 0xEBD6: goto CODE_20EBD6;
        case 0xEBF1: goto CODE_20EBF1;
        case 0xEC17: goto CODE_20EC17;
        case 0xEC6C: goto CODE_20EC6C;
        case 0xEC7A: goto CODE_20EC7A;
        default: DispatchOverrun("DATA_20EBAE", R8(0x0377));
    }

CODE_20EBD6:
    LdaImm(0x83);
    Sta(0x0571);
    CODE_20EF15();
    Lda(0x0510);
    if (!Z()) goto CODE_20EBE6;
    goto CODE_20EF2D;
CODE_20EBE6:
    Cmp(0x20);
    Lda(0xC4);
    if (!C()) return;
    // JSL CODE_20EAC5 (inside CODE_20EA0C): TAX, then hide six OAM slots.
    Tax();
    LdaImm(0xF0);
    for (uint32_t i = 0; i < 6; ++i) Sta(OAMBuffer::YDisp(i) + x);
    return;

CODE_20EBF1:
    LdaImm(0x82);
    Sta(0x0571);
    Sta(0xA6);
    LdaImm(0x30);
    Sta(Ram::Level_Player_YSpeed);
    CODE_23DEA3();
    CODE_20EF15();
    Lda(0x0510);
    if (!Z()) return;
    LdaImm(0x00);
    Sta(Ram::Level_Player_DuckingFlag);
    Sta(0x0571);
    Sta(Ram::Level_Player_XSpeed);
    LdaImm(0x38);
    Sta(Ram::Level_Player_YSpeed);
    return;

CODE_20EC17:
    LdaImm(0x80);
    Sta(0x0571);
    LdaImm(0x40);
    Sta(0xBD);
    LdyImm(0x00);
CODE_20EC22:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_20EC56;
    Lda(kDATA_218AC5 + y);
    Sta(0x25);
    Lda(0x0210);
    Ldx(0x12);
    if (!Z()) goto CODE_20EC37;
    Cmp(0x80);
    if (!C()) goto CODE_20EC56;
CODE_20EC37:
    Clc();
    AdcM(kDATA_218AC7 + y);
    Sta(0x0210);
    Sta(0x0212);
    Lda(kDATA_218AC9 + y);
    AdcM(0x12);
    Sta(0x12);
    Sta(0x0211);
    Lsr();
    Sta(0x0213);
    Lda(0x0212);
    Ror();
    Sta(0x0212);
CODE_20EC56:
    CODE_20EEF2();
    Ldx(0xC4);
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(4) + x);
    Sta(OAMBuffer::YDisp(5) + x);
    Lda(0x0510);
    if (!Z()) return;
    goto CODE_20EF2D;  // JSR CODE_20EF2D / RTS

CODE_20EC6C:
    LdaImm(0x81);
    Sta(0x0571);
    LdaImm(0x00);
    Sta(0xBD);
    LdyImm(0x01);
    goto CODE_20EC22;

CODE_20EC7A:
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_20EC82;
    goto CODE_20ED06;
CODE_20EC82:
    LdaImm(0xFE);
    LdxImm(0x01);
    Ldy(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_20EC8D;
    LdaImm(0x02);
    Dex();
CODE_20EC8D:
    Sta(0x0780);
    Clc();
    AdcM(0x0216);
    Sta(0x0216);
    Sta(0x0543);
    Ldy(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_20ECA4;
    if (C()) goto CODE_20ECBF;
    LdaImm(0x00);
    goto CODE_20ECAA;  // BEQ, always taken
CODE_20ECA4:
    Cmp(0xEF);
    if (!C()) goto CODE_20ECBF;
    LdaImm(0xEF);
CODE_20ECAA:
    Sta(0x0216);
    LdaImm(0x01);
    Sta(0x0377);
    Ldy(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_20ECB9;
    IncM(0x0377);
CODE_20ECB9:
    CODE_23C227();
    goto CODE_20ECE8;
CODE_20ECBF:
    Lda(kDATA_218ACB + x);
    Sta(0x09);
    LdaImm(0x08);
    Sta(0x0A);
    CODE_23D2B6();
    Sec();
    Sbc(0xB3);
    Cmp(0x02);
    if (!C()) goto CODE_20ECE8;
    LdaImm(0x10);
    Cpx(0x00);
    if (Z()) goto CODE_20ECDD;
    DecM(Ram::Level_Player_YPosHi);
    LdaImm(0xF0);
CODE_20ECDD:
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    And(0xF0);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_20ECE8;
    IncM(Ram::Level_Player_YPosHi);
CODE_20ECE8:
    Lda(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Lda(0x034F);
    if (Z()) return;
    Lda(0x0216);
    Sta(0x0218);
    return;

CODE_20ED06:
    Lda(0x0571);
    And(0x03);
    Pha();
    Tay();
    LdxImm(0x00);
    Cpy(0x02);
    if (N()) goto CODE_20ED2F;
    LdxImm(0x12);
    Lda(kDATA_218ADD + y);
    if (!N()) goto CODE_20ED27;
    Lda(Ram::Level_Player_OnScreenYPos);
    Cmp(0x68);
    LdaImm(0x00);
    if (!C()) goto CODE_20ED32;
    DecM(Ram::Level_Player_XPosHi + x);
    goto CODE_20ED2F;
CODE_20ED27:
    Lda(Ram::Level_Player_OnScreenYPos);
    Cmp(0x38);
    LdaImm(0x00);
    if (C()) goto CODE_20ED32;
CODE_20ED2F:
    Lda(kDATA_218ADD + y);
CODE_20ED32:
    // $5E,x / $43,x: X = $12 turns the player's X into his Y.
    Clc();
    AdcM(Ram::Level_Player_XPosLo + x);
    And(0xFE);
    Sta(Ram::Level_Player_XPosLo + x);
    if (!C()) goto CODE_20ED3D;
    IncM(Ram::Level_Player_XPosHi + x);
CODE_20ED3D:
    And(0x0F);
    Tax();
    Cpy(0x02);
    if (N()) goto CODE_20ED95;
    Lda(Ram::Level_Player_XPosLo);
    And(0xF0);
    Ora(0x08);
    Sta(Ram::Level_Player_XPosLo);
    LdaImm(0x01);
    Sta(0x25);
    Lda(kDATA_218ADD + y);
    if (!N()) goto CODE_20ED5A;
    DecM(0x25);
    DecM(0x0542);
CODE_20ED5A:
    Sta(0x0780);
    Clc();
    AdcM(0x0543);
    Sta(0x0543);
    if (!C()) goto CODE_20ED69;
    IncM(0x0542);
CODE_20ED69:
    Sta(0x0216);
    Ldy(0x0542);
    Sty(0x0217);
    Sty(0x13);
    Sty(0x0219);
    Rep(0x20);
    Lda(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Sep(0x20);
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_Player_OnScreenYPos);
CODE_20ED95:
    Pla();
    Cpx(0x00);
    if (!Z()) return;
    Asl();
    Asl();
    LdxImm(0x01);
    Tay();
CODE_20ED9F:
    Lda(kDATA_218ACD + y);
    Sta(0x09);
    Lda(kDATA_218ACD + 1 + y);
    Sta(0x0A);
    CODE_23D2B6();
    Sta(0x00);
    Sec();
    Sbc(0x92);
    Cmp(0x02);
    if (C()) goto CODE_20EDB9;
    goto CODE_20EDE1;
CODE_20EDB9:
    Lda(0x00);
    Cmp(0x9E);
    if (!Z()) goto CODE_20EDC2;
    goto CODE_20EDE1;
CODE_20EDC2:
    Lda(0x00);
    Sec();
    Sbc(0x50);
    Cmp(0x04);
    if (C()) goto CODE_20EDDB;
    Stx(0x00);
    Lda(0x0571);
    And(0x82);
    Eor(0x02);
    OraM(0x00);
    Sta(0x0571);
    LdxImm(0x00);
CODE_20EDDB:
    Iny();
    Iny();
    Dex();
    if (!N()) goto CODE_20ED9F;
    return;
CODE_20EDE1:
    Lda(0x0571);
    And(0x03);
    Tay();
    if (!Z()) goto CODE_20EDF0;
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x10);
    Sta(Ram::Level_Player_XPosLo);
CODE_20EDF0:
    Lda(kDATA_218AE1 + y);
    Sta(0x0377);
    CODE_23C227();
    return;

CODE_20EF2D:
    LdaImm(0x00);
    Sta(0x0571);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0xA6);
}

// CODE_20EE03 ($20EE03; line 10058): the death animation, by
// Level_Player_DeathState through DATA_20EDFB -- 0 none, 1 hit, 2 a pit,
// 3 time up.
void LevelEngine::CODE_20EE03() {
    Lda(Ram::Level_Player_DeathState);
    Asl();
    Tax();
    Lda(kDATA_20EDFB + x);
    Sta(0x00);
    Lda(kDATA_20EDFB + 1 + x);
    Sta(0x01);
    // JMP ($0000), in bank $20.
    switch (R16(0x0000)) {
        case 0xEBD5: return;  // CODE_20EBD5: RTS
        case 0xEE16: goto CODE_20EE16;
        case 0xEE3F: goto CODE_20EE3F;
        case 0xEE5A: goto CODE_20EE5A;
        default: DispatchOverrun("DATA_20EDFB", R8(Ram::Level_Player_DeathState));
    }

CODE_20EE16:
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) goto CODE_20EE23;
    Lda(Ram::Level_Player_OnScreenYPos);
    And(0xF0);
    Cmp(0xB0);
    if (Z()) goto CODE_20EE2E;
CODE_20EE23:
    Lda(0x0510);
    if (!Z()) goto CODE_20EEE9;
    goto CODE_20EEDF;
CODE_20EE2E:
    Lda(0x0510);
    if (!Z()) goto CODE_20EE38;
    LdaImm(0x40);
    Sta(0x0510);
CODE_20EE38:
    Cmp(0x01);
    if (!Z()) return;
    goto CODE_20EE44;

CODE_20EE3F:
    Lda(0x0510);
    if (!Z()) return;
CODE_20EE44:
    IncM(0x14);
    LdaImm(0x01);
    Sta(0x0713);
    return;

CODE_20EE5A:
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) goto CODE_20EE67;
    Lda(Ram::Level_Player_OnScreenYPos);
    And(0xF0);
    Cmp(0xB0);
    if (Z()) goto CODE_20EE72;
CODE_20EE67:
    Lda(0x0510);
    if (!Z()) goto CODE_20EEE9;
    goto CODE_20EEDF;
CODE_20EE72:
    DecM(0x53);
    Lda(0x52);
    Cmp(0x60);
    if (!C()) goto CODE_20EE84;
    Clc();
    AdcM(0x53);
    Sta(0x52);
    LdaImm(0x70);
    Sta(0x0510);
CODE_20EE84:
    Lda(0x0510);
    if (Z()) goto CODE_20EE44;
    LdaImm(0xA2);
    Sta(Ram::Level_Player_CurrentPose);
    CODE_22E000();
    LdxImm(0x06);
    Ldy(0xC4);
CODE_20EE95:
    Lda(kDATA_20EE4C + x);
    Cmp(0xFF);
    if (Z()) goto CODE_20EEB3;
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(0x52);
    Cmp(0xE0);
    if (C()) goto CODE_20EEB3;
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
CODE_20EEB3:
    Lda(kDATA_20EE53 + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    LdaImm(0x32);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Ply();
    for (int i = 0; i < 8; ++i) Iny();
    Dex();
    if (!N()) goto CODE_20EE95;
    return;

CODE_20EEDF:
    IncM(Ram::Level_Player_YSpeed);
    IncM(Ram::Level_Player_YSpeed);
    LdxImm(0x00);
    CODE_23DEA3();
CODE_20EEE9:
    LdaImm(0x96);
    Sta(Ram::Level_Player_CurrentPose);
    CODE_20E237();
}

// CODE_20EEF2 ($20EEF2; line 10197): walk through a sideways pipe.
void LevelEngine::CODE_20EEF2() {
    Lda(0x0571);
    And(0x01);
    Tay();
    Lda(kDATA_218AC1 + y);
    Sta(Ram::Level_Player_XSpeed);
    CODE_23DE53();
    DecM(Ram::Level_Player_YPosLo);
    DecM(Ram::Level_Player_YPosLo);
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    Lsr();
    Lsr();
    Sta(0x00);
    CODE_20EB89();
    IncM(Ram::Level_Player_YPosLo);
    IncM(Ram::Level_Player_YPosLo);
}

// CODE_20EF15 ($20EF15; line 10216): move through a vertical pipe.
void LevelEngine::CODE_20EF15() {
    Lda(0x0571);
    And(0x01);
    Tay();
    Lda(kDATA_218AC3 + y);
    Sta(Ram::Level_Player_YSpeed);
    CODE_23DEA3();
    CODE_23DDBB();
    CODE_20E237();
}

// CODE_20EF39 ($20EF39; line 10235): the smoke puff (A = its timer):
// two 8x16 columns, 16-bit X/Y.
void LevelEngine::CODE_20EF39() {
    DecM(Ram::Level_Player_SmokePuffAnimationTimer);
    And(0x0C);
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_218AE5 + y);
    Sta(0x01);
    Rep(0x10);
    Ldy(0xC4);  // 16-bit: $C4 and $C5
    LdaImm(0xC2);
    Sta(0x00);
    CODE_20EF4E();
}

// CODE_20EF4E ($20EF4E; line 10247): one column of the puff at OAM Y
// ($00: its property, $C0 subtracted per column -- flipped, then not).
void LevelEngine::CODE_20EF4E() {
CODE_20EF4E:
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0216);
    Lda(Ram::Level_Player_YPosHi);
    SbcM(0x0217);
    if (!N()) goto CODE_20EF73;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
CODE_20EF73:
    Lda(0x01);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Phx();
    LdaImm(0x20);
    Ldx(Ram::Level_Player_BehindLayer1Timer);  // 16-bit: reads $0589 too
    if (Z()) goto CODE_20EF86;
    LdaImm(0x10);
CODE_20EF86:
    OraM(0x00);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    And(0x80);
    if (Z()) goto CODE_20EFA0;
    Lda(OAMBuffer::Tile(0) + y);
    Pha();
    Lda(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(0) + y);
    Pla();
    Sta(OAMBuffer::Tile(1) + y);
CODE_20EFA0:
    Plx();
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x0210);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(0x00);
    And(0xF0);
    if (Z()) goto CODE_20EFBF;
    Lda(OAMBuffer::XDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
CODE_20EFBF:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Ply();
    for (int i = 0; i < 8; ++i) Iny();
    Lda(0x00);
    Sec();
    Sbc(0xC0);
    Sta(0x00);
    if (!C()) goto CODE_20EFE5;
    goto CODE_20EF4E;
CODE_20EFE5:
    Sep(0x10);
}

} // namespace Games::SMB3
