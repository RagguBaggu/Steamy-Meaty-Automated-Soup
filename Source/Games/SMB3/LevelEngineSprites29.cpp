// The level engine's routines, $298000-$29D713 (M5, the sprites; see LevelEngine.h):
// the Podoboo, the Piranha Plants and Venus Fire Traps, the airship
// propeller, the big cannonball and the Rocky Wrench, the sprite-list spawner (CODE_299A9A) with its level-load
// pass (CODE_29A100), the generators, the rotating/trailing sprites' draw
// (CODE_29A3C2) and the three thunder/palette-cycle routines.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $29 sits at its labels' names here
// except the two dispatch tables (DATA_298751 is at $298760, DATA_299E9A at
// $299E88).
//
// Three routines end `PLA / PLA / RTS` and so return to their caller's
// caller: CODE_29A0D2 (entered from CODE_29A0D0 too) and CODE_29A188
// (entered from CODE_29A100). Their call sites check Unwound().

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C548 = 0x21C548;  // the Podoboo's jump Y speed per height / 8 ($80+ = none)
constexpr uint32_t kDATA_21C5BB = 0x21C5BB;  // the Piranha Plants' $0691 per ID - $A0
constexpr uint32_t kDATA_21C5C3 = 0x21C5C3;  // the plants' X flip toward the player
constexpr uint32_t kDATA_21C5C5 = 0x21C5C5;  // the Venus Fire Traps' Y flip toward the player
constexpr uint32_t kDATA_21C5C7 = 0x21C5C7;  // the plant fire's Y speed (near/far)
constexpr uint32_t kDATA_21C5C9 = 0x21C5C9;  // and X speed
constexpr uint32_t kDATA_21C5CB = 0x21C5CB;  // the propeller's first column Y offset
constexpr uint32_t kDATA_21C5CD = 0x21C5CD;  // and second
constexpr uint32_t kDATA_21C5CF = 0x21C5CF;  // the Rocky Wrench's facing toward the player
constexpr uint32_t kDATA_21C5D1 = 0x21C5D1;  // its phase timer per state
constexpr uint32_t kDATA_21C5D7 = 0x21C5D7;  // its wrench's Y speeds (random of 8)
constexpr uint32_t kDATA_21C699 = 0x21C699;  // the spawn column's X offset from the camera, low
constexpr uint32_t kDATA_21C69B = 0x21C69B;  // and high
constexpr uint32_t kDATA_21C69D = 0x21C69D;  // a 3-spawn's facing
constexpr uint32_t kDATA_21C69F = 0x21C69F;  // a 3-spawn's X step, low
constexpr uint32_t kDATA_21C6A1 = 0x21C6A1;  // and high
constexpr uint32_t kDATA_21C6A3 = 0x21C6A3;  // the three Cheep-Cheeps' Y speeds
constexpr uint32_t kDATA_21C6A6 = 0x21C6A6;  // and their $4D
constexpr uint32_t kDATA_21C6A9 = 0x21C6A9;  // the spawn row's Y offset (vertical levels), low
constexpr uint32_t kDATA_21C6AA = 0x21C6AA;
constexpr uint32_t kDATA_21C6AB = 0x21C6AB;  // and high
constexpr uint32_t kDATA_21C6AD = 0x21C6AD;  // the falling platforms' X speeds
constexpr uint32_t kDATA_21C6B1 = 0x21C6B1;  // the background clouds' $68
constexpr uint32_t kDATA_21C6B5 = 0x21C6B5;  // and X speeds
constexpr uint32_t kDATA_21C6B9 = 0x21C6B9;  // the flying Cheep-Cheeps' X offsets
constexpr uint32_t kDATA_21C6BD = 0x21C6BD;  // and X speeds
constexpr uint32_t kDATA_21C6C1 = 0x21C6C1;  // the Spiny Cheep-Cheeps' X offsets
constexpr uint32_t kDATA_21C6C3 = 0x21C6C3;  // and X speeds
constexpr uint32_t kDATA_21C6C5 = 0x21C6C5;  // the Parabuzzies' X offsets
constexpr uint32_t kDATA_21C6C7 = 0x21C6C7;  // and X speeds
constexpr uint32_t kDATA_21CEED = 0x21CEED;  // a vertical level's Y scroll per screen, high
constexpr uint32_t kDATA_21CEFD = 0x21CEFD;  // and low
// Bank $27.
constexpr uint32_t kDATA_27AA5F = 0x27AA5E;  // the autoscroll direction per type
// Bank $29.
constexpr uint32_t kDATA_298AB0 = 0x298AB0;  // the Rocky Wrench's seven states (dw)
constexpr uint32_t kDATA_298760 = 0x298760;  // CODE_298751's plant states (dw; the listing's DATA_298751)
constexpr uint32_t kDATA_299E88 = 0x299E88;  // the generators (dw; the listing's DATA_299E9A)
constexpr uint32_t kDATA_29D2FE = 0x29D2FE;  // the thunder flash's palette-row pointers (dw)
constexpr uint32_t kDATA_29D34A = 0x29D34A;  // the thunder flash's background colours
constexpr uint32_t kDATA_29D3AD = 0x29D3AD;  // the Koopa Kid thunder's colour ramp
constexpr uint32_t kDATA_29D403 = 0x29D403;  // CODE_29D713's three-colour cycle
constexpr uint32_t kDATA_29D433 = 0x29D433;  // its 16-colour rows (dw pointers)
constexpr uint32_t kDATA_29D543 = 0x29D543;
constexpr uint32_t kDATA_29D563 = 0x29D563;
constexpr uint32_t kDATA_29D5A3 = 0x29D5A3;
constexpr uint32_t kDATA_29D5E3 = 0x29D5E3;
constexpr uint32_t kDATA_29D623 = 0x29D623;
constexpr uint32_t kDATA_29D6A3 = 0x29D6A3;
constexpr uint32_t kDATA_29D6B3 = 0x29D6B3;
constexpr uint32_t kDATA_29D6C3 = 0x29D6C3;
constexpr uint32_t kDATA_29D6D3 = 0x29D6D3;
constexpr uint32_t kDATA_29D6E3 = 0x29D6E3;
constexpr uint32_t kDATA_29D6F3 = 0x29D6F3;
constexpr uint32_t kDATA_29D703 = 0x29D703;

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }
constexpr uint32_t Pal(uint32_t i) { return PaletteMirror::LowByte(i); }

} // namespace

// SMB3_NorSpr09E_Podoboo_Status01_Main ($298000; line 120513): the
// Podoboo's init -- half a tile right, and its jump's starting height.
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::NorSpr09E_Podoboo_InitialYPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::NorSpr09E_Podoboo_InitialYPosHi + x);
}

// SMB3_NorSpr09E_Podoboo_Status02_Main ($298010; line 120532): the
// Podoboo -- its fire trail on the way down, the wait in the lava.
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status02_Main() {
    Lda(Ram::NorSpr09E_Podoboo_AnimationFrameCounter + x);
    if (Z()) goto CODE_298018;
    DecM(Ram::NorSpr09E_Podoboo_AnimationFrameCounter + x);
CODE_298018:
    Lda(Ram::NorSpr09E_Podoboo_WaitBeforeNextJump + x);
    if (!Z()) goto CODE_298066;
    Lda(Ram::NorSpr09E_Podoboo_AnimationFrameCounter + x);
    if (!Z()) goto CODE_298066;
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_298066;
    Cpy(0xE0);
    if (C()) goto CODE_298066;
    LdaImm(0x04);
    Sta(Ram::NorSpr09E_Podoboo_AnimationFrameCounter + x);
    // The carry (no free slot) is not tested: the stores go to whatever Y
    // the search left (retail).
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    Lda(Reg::SoftwareLatchForHVCounter);
    Lda(Reg::HCounter);
    And(0x07);
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x0E);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x00);
    Sta(0x06BD + y);
    LdaImm(0x04);
    Sta(0x06D1 + y);
    LdaImm(Def::SpriteID_ExtSpr17_PodobooFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
CODE_298066:
    Lda(Ram::NorSpr09E_Podoboo_WaitBeforeNextJump + x);
    if (Z()) { SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B6(); return; }
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Cmp(0x01);
    if (!Z()) { SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B5(); return; }
    LdaImm(Def::Define_SMAS_Sound0063_Podoboo);
    Sta(Ram::Global_SoundCh3);
    SMB3_NorSpr09E_Podoboo_Status02_CODE_298077();
}

// SMB3_NorSpr09E_Podoboo_Status02_CODE_298077 ($298077; line 120578): the
// lava splash at the Podoboo (at its Y while it waits, 4 below otherwise).
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status02_CODE_298077() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    LdyImm(0x08);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::NorSpr09E_Podoboo_WaitBeforeNextJump + x);
    if (Z()) goto CODE_29809C;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    goto CODE_2980AB;
CODE_29809C:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
CODE_2980AB:
    LdaImm(Def::SpriteID_ExtSpr18_LavaSplash);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x18);
    Sta(0x06D1 + y);
    SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B5();
}

// SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B5 ($2980B5; line 120607): RTL.
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B5() {}

// SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B6 ($2980B6; line 120610): the
// jump -- the animation, gravity, and back into the lava.
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status02_CODE_2980B6() {
    Lda(0x9C);
    if (Z()) goto CODE_2980BD;
    SMB3_NorSpr09E_Podoboo_Status02_CODE_298143();
    return;
CODE_2980BD:
    CODE_279B70();
    LdaImm(0x00);
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_2980C9;
    LdaImm(0x80);
CODE_2980C9:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_2980E1;
    IncM(Ram::NorSpr09E_Podoboo_AnimationFrame + x);
    Lda(Ram::NorSpr09E_Podoboo_AnimationFrame + x);
    Cmp(0x03);
    if (!Z()) goto CODE_2980E1;
    LdaImm(0x00);
    Sta(Ram::NorSpr09E_Podoboo_AnimationFrame + x);
CODE_2980E1:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_298129;
    CODE_278B93();
    Lda(0x1F76);
    Cmp(0x94);
    if (!Z()) goto CODE_298129;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(Ram::NorSpr09E_Podoboo_InitialYPosLo + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    SbcM(Ram::NorSpr09E_Podoboo_InitialYPosHi + x);
    Lsr();
    RorM(0x00);
    Lda(0x00);
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21C548 + y);
    if (N()) goto CODE_29810E;
    Sta(Ram::NorSpr09E_Podoboo_ExtendYSpeedTimer + x);
    LdaImm(0x80);
CODE_29810E:
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Sbc(0x04);  // no SEC: the carry is the bit the last LSR shifted out (retail)
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_NorSpr09E_Podoboo_Status02_CODE_298077();
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    Ora(0x40);
    Sta(Ram::NorSpr09E_Podoboo_WaitBeforeNextJump + x);
    return;
CODE_298129:
    CODE_27A7E5();
    Lda(Ram::NorSpr09E_Podoboo_ExtendYSpeedTimer + x);
    if (!Z()) goto CODE_29813F;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_29813A;
    Cmp(0x70);
    if (C()) goto CODE_29813F;
CODE_29813A:
    Clc();
    Adc(0x02);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_29813F:
    CODE_279BC4();
    SMB3_NorSpr09E_Podoboo_Status02_CODE_298143();
}

// SMB3_NorSpr09E_Podoboo_Status02_CODE_298143 ($298143; line 120685): draw.
void LevelEngine::SMB3_NorSpr09E_Podoboo_Status02_CODE_298143() {
    CODE_279EDE();
}

// SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status01_Main ($2984F5;
// line 78116), 0A7's too: an upside-down red plant's init -- $10 lower,
// Y-flipped, $21 tall.
void LevelEngine::SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status01_Main() {
    LdyImm(0x21);
    LdaImm(0x10);
    // BNE CODE_2984FF, always taken.
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0x80);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_298511();  // BNE, always taken
}

// SMB3_NorSpr0A6_RedVenusFireTrap_Status01_Main ($29850B; line 78142), 0A2's
// too: a red plant is $21 tall.
void LevelEngine::SMB3_NorSpr0A6_RedVenusFireTrap_Status01_Main() {
    LdyImm(0x21);
    CODE_298511();  // BNE, always taken
}

// SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01 ($29850F; line 78146) and
// its three aliases at the same address: a green plant is $19 tall.
void LevelEngine::SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01() {
    LdyImm(0x19);
    CODE_298511();
}
void LevelEngine::SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01();
}
void LevelEngine::SMB3_NorSpr0A4_GreenVenusFireTrap_Status01() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01();
}
void LevelEngine::SMB3_NorSpr0A4_GreenVenusFireTrap_Status01_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01();
}

// CODE_298511 ($298511; line 78151): the plants' shared init -- the pipe's
// Y in $68/$1021, the height (Y) in $077B and less $10 in $0689, and half a
// tile right.
void LevelEngine::CODE_298511() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x68 + x);
    Tya();
    Sta(0x077B + x);
    Sec();
    Sbc(0x10);
    Sta(0x0689 + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x1021 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main ($29852C; line
// 78170), every plant's: the draw (facing, the Venus Fire Traps' head
// turned toward the player, the pipe-mouth mask tiles), then CODE_298751.
void LevelEngine::SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main() {
    CODE_279BC4();
    Lda(0x4D + x);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) goto CODE_29853A;
    Clc();
    Adc(0x02);
CODE_29853A:
    And(0x03);
    if (!Z()) goto CODE_29854A;
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    CODE_298747();
    return;
CODE_29854A:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0xBF);
    OraM(kDATA_21C5C3 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Lda(0x1FD2 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr0A0_GreenClassicPiranhaPlant);
    Tay();
    Lda(kDATA_21C5BB + y);
    Sta(0x0691 + x);
    And(0x01);
    Sta(0x01);
    Lda(0x68 + x);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(0x01);
    if (Z()) goto CODE_298591;
    CmpM(0x0689 + x);
    if (!C()) goto CODE_29859B;
    goto CODE_298595;  // BCS, always taken
CODE_298591:
    Cmp(0x11);
    if (C()) goto CODE_29859B;
CODE_298595:
    IncM(0x0669 + x);
    IncM(0x0669 + x);
CODE_29859B:
    CODE_279F52();
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Sty(0x00);
    Stz(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0691 + x);
    if (N()) goto CODE_2985E0;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) goto CODE_2985CA;
    Lda(0x07F3 + y);
    And(0xBF);
    Sta(0x07F3 + y);
    Sta(0x07FB + y);
    Ora(0x40);
    Sta(0x07F7 + y);
    Sta(0x07FF + y);
    goto CODE_29861F;  // BNE, always taken
CODE_2985CA:
    Lda(Pr(0) + y);
    And(0xBF);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    Ora(0x40);
    Sta(Pr(1) + y);
    Sta(Pr(3) + y);
    CODE_29866B();
    return;
CODE_2985E0:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) goto CODE_298631;
    Ldx(0x00);
    Lda(0x07F3 + y);
    And(0x7F);
    OraM(kDATA_21C5C5 + x);
    And(0xCF);
    Ora(0x20);
    Sta(0x07F3 + y);
    Sta(0x07F7 + y);
    Sta(0x07FB + y);
    Sta(0x07FF + y);
    And(0x80);
    if (Z()) goto CODE_29861F;
    Lda(0x07F2 + y);
    Pha();
    Lda(0x07FA + y);
    Sta(0x07F2 + y);
    Pla();
    Sta(0x07FA + y);
    Lda(0x07F6 + y);
    Pha();
    Lda(0x07FE + y);
    Sta(0x07F6 + y);
    Pla();
    Sta(0x07FE + y);
CODE_29861F:
    LdaImm(0x24);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    LdaImm(0x64);
    Sta(Pr(1) + y);
    Sta(Pr(3) + y);
    CODE_29867B();
    return;
CODE_298631:
    Ldx(0x00);
    Lda(Pr(0) + y);
    And(0x7F);
    OraM(kDATA_21C5C5 + x);
    And(0xCF);
    Ora(0x10);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    And(0x80);
    if (!Z()) { CODE_29866B(); return; }
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(2) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(2) + y);
    Lda(Tl(1) + y);
    Pha();
    Lda(Tl(3) + y);
    Sta(Tl(1) + y);
    Pla();
    Sta(Tl(3) + y);
    CODE_29866B();
}

void LevelEngine::SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A4_GreenVenusFireTrap_Status02() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A4_GreenVenusFireTrap_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_Status02() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A6_RedVenusFireTrap_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_Status02() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}

// CODE_29866B ($29866B; line 78331): the pipe-mouth tiles' properties for
// an upside-down plant.
void LevelEngine::CODE_29866B() {
    LdaImm(0xA4);
    Sta(0x07F3 + y);
    Sta(0x07FB + y);
    LdaImm(0xE4);
    Sta(0x07F7 + y);
    Sta(0x07FF + y);
    CODE_29867B();
}

// CODE_29867B ($29867B; line 78338): the two pipe-mouth mask tiles in the
// four OAM slots before the plant's, placed at the pipe's Y (hidden when
// off screen), then CODE_298747.
void LevelEngine::CODE_29867B() {
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    LdaImm(0x01);
    Sta(0x00);
    Stz(0x01);
    LdaImm(0xFF);
    Sta(0xDC);
    Sta(0xDD);
    Lda(0x0691 + x);
    And(0x01);
    if (Z()) goto CODE_2986A1;
    Lda(0x0689 + x);
    Sta(0x00);
    LdaImm(0xF4);
    Sta(0xDC);
CODE_2986A1:
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_2986AA;
    LdaImm(0xF9);
    Sta(0xDC);
CODE_2986AA:
    Lda(0x0543);
    Sta(0xD8);
    Lda(0x0542);
    Sta(0xD9);
    Lda(0x1021 + x);
    Xba();
    Lda(0x68 + x);
    Rep(0x20);
    Sec();
    SbcM(0x00);
    Sec();
    SbcM(0xD8);
    Sta(0xDA);
    Clc();
    Adc(0x0008);
    Sta(0xD8);
    Lda(0xDA);
    Cmp(0x00F0);
    if (!C()) goto CODE_2986D5;
    CmpM(0xDC);
    if (!C()) goto CODE_2986DF;
CODE_2986D5:
    Sep(0x20);
    Sta(0x07E1 + y);
    Sta(0x07E9 + y);
    Rep(0x20);
CODE_2986DF:
    Lda(0xD8);
    Cmp(0x00F0);
    if (!C()) goto CODE_2986EA;
    CmpM(0xDC);
    if (!C()) goto CODE_2986F2;
CODE_2986EA:
    Sep(0x20);
    Sta(0x07E5 + y);
    Sta(0x07ED + y);
CODE_2986F2:
    Sep(0x20);
    LdaImm(0x76);
    Sta(0x07E2 + y);
    Sta(0x07EA + y);
    Sta(0x07E6 + y);
    Sta(0x07EE + y);
    LdaImm(0x12);
    Sta(0x07E3 + y);
    Sta(0x07E7 + y);
    Sta(0x07EB + y);
    Sta(0x07EF + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(0x07E0 + y);
    Sta(0x07E4 + y);
    Clc();
    Adc(0x08);
    Sta(0x07E8 + y);
    Sta(0x07EC + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Rol();
    Rol();
    Php();
    And(0x01);
    Sta(0x0A18 + y);
    Sta(0x0A19 + y);
    Plp();
    Rol();
    And(0x01);
    Sta(0x0A1A + y);
    Sta(0x0A1B + y);
    Ply();
    CODE_298747();
}

// CODE_298747 ($298747; line 78440): back to 8-bit X/Y, and the plant's
// state machine unless the game is frozen ($9C).
void LevelEngine::CODE_298747() {
    Sep(0x10);
    Lda(0x9C);
    if (!Z()) return;
    CODE_298751();
}

// CODE_298751 ($298751; line 78450): the plant's four states ($4D & 3).
void LevelEngine::CODE_298751() {
    CODE_279B70();
    IncM(0x1FD2 + x);
    Lda(0x4D + x);
    And(0x03);
    switch (ExecutePtrAbsolute(kDATA_298760)) {
        case 0: CODE_2987F6(); return;
        case 1: CODE_298768(); return;
        case 2: CODE_2987A2(); return;
        case 3: CODE_298783(); return;
        default: DispatchOverrun("DATA_298751", a);
    }
}

// CODE_298768 ($298768; line 78465): rising out of the pipe until $077B
// above the pipe's Y.
void LevelEngine::CODE_298768() {
    Lda(0x68 + x);
    Sec();
    SbcM(0x077B + x);
    Pha();
    Lda(0x1021 + x);
    Sbc(0x00);
    Sta(0x00);
    Pla();
    CmpM(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x00);
    SbcM(Ram::Level_NorSpr_YPosHi + x);
    if (C()) { CODE_2987E6(); return; }
    LdaImm(0xF0);
    CODE_29879B();  // BNE, always taken
}

// CODE_298783 ($298783; line 78483): sinking back until the pipe's Y.
void LevelEngine::CODE_298783() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x01);
    Pha();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(0x00);
    Pla();
    CmpM(0x68 + x);
    Lda(0x00);
    SbcM(0x1021 + x);
    if (C()) { CODE_2987E6(); return; }
    LdaImm(0x10);
    CODE_29879B();
}

// CODE_29879B ($29879B; line 78497): move at Y speed A.
void LevelEngine::CODE_29879B() {
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
}

// CODE_2987A2 ($2987A2; line 78504): out of the pipe -- a Venus Fire Trap
// spits fire at the right moment; wait out $0518, then sink.
void LevelEngine::CODE_2987A2() {
    Lda(0x0691 + x);
    if (!N()) goto CODE_2987C9;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) goto CODE_2987C9;
    LdaImm(0x00);
    Sta(0x1FD2 + x);
    Lda(0x0518 + x);
    Ldy(Ram::Global_CurrentWorld);
    if (!Z()) goto CODE_2987BE;
    Cmp(0x28);
    if (Z()) goto CODE_2987C6;
    Tya();
CODE_2987BE:
    Cmp(0x10);
    if (Z()) goto CODE_2987C6;
    Cmp(0x40);
    if (!Z()) goto CODE_2987C9;
CODE_2987C6:
    CODE_29883B();
CODE_2987C9:
    Lda(0x0518 + x);
    if (!Z()) { CODE_29883A(); return; }
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) { CODE_2987E6(); return; }
    Lda(0x0691 + x);
    Lsr();
    if (C()) { CODE_2987E6(); return; }
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x1B);
    Cmp(0x37);
    if (!C()) return;  // CODE_2987F5: the player is too close, stay out
    CODE_2987E6();
}

// CODE_2987E6 ($2987E6; line 78538): next state, and the wait before it
// ($30, or $60 for the Venus Fire Traps).
void LevelEngine::CODE_2987E6() {
    IncM(0x4D + x);
    LdaImm(0x30);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(Def::SpriteID_NorSpr0A4_GreenVenusFireTrap);
    if (!C()) goto CODE_2987F2;
    Asl();
CODE_2987F2:
    Sta(0x0518 + x);
}

// CODE_2987F6 ($2987F6; line 78552): in the pipe -- the upside-down Venus
// Fire Traps spit from here; wait out $0518, then rise unless the player
// stands next to the pipe.
void LevelEngine::CODE_2987F6() {
    Lda(0x0691 + x);
    if (!N()) goto CODE_29881D;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) goto CODE_29881D;
    LdaImm(0x00);
    Sta(0x1FD2 + x);
    Lda(0x0518 + x);
    Ldy(Ram::Global_CurrentWorld);
    if (!Z()) goto CODE_298812;
    Cmp(0x28);
    if (Z()) goto CODE_29881A;
    Tya();
CODE_298812:
    Cmp(0x10);
    if (Z()) goto CODE_29881A;
    Cmp(0x40);
    if (!Z()) goto CODE_29881D;
CODE_29881A:
    CODE_29883B();
CODE_29881D:
    Lda(0x0518 + x);
    if (!Z()) { CODE_29883A(); return; }
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) { CODE_2987E6(); return; }
    Lda(0x0691 + x);
    Lsr();
    if (C()) { CODE_2987E6(); return; }
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x1B);
    Cmp(0x37);
    if (C()) { CODE_2987E6(); return; }
    CODE_29883A();
}

// CODE_29883A ($29883A; line 78586): RTS.
void LevelEngine::CODE_29883A() {}

// CODE_29883B ($29883B; line 78591): a Venus Fire Trap's fireball, aimed
// at the player (steeper when the player is near).
void LevelEngine::CODE_29883B() {
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) goto CODE_298844;
    LdyImm(0x10);
CODE_298844:
    Sty(0x00);
    LdyImm(0x03);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
    if (!Z()) { CODE_29883A(); return; }
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x03);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(Def::SpriteID_ExtSpr05_PiranhaPlantFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Sty(0x00);
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Sty(0x05);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Sty(0x06);
    LdxImm(0x00);
    Lda(0x0F);
    Clc();
    Adc(0x50);
    Cmp(0xA0);
    if (!C()) goto CODE_29888B;
    Inx();
CODE_29888B:
    Ldy(0x00);
    Lda(kDATA_21C5C7 + x);
    LsrM(0x05);
    if (!C()) goto CODE_298898;
    SMB3_UnnecessaryInvertARt_Main();
CODE_298898:
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(kDATA_21C5C9 + x);
    LsrM(0x06);
    if (!C()) goto CODE_2988A6;
    SMB3_UnnecessaryInvertARt_Main();
CODE_2988A6:
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_SubXPos + y);
    Sta(Ram::Level_ExtSpr_SubYPos + y);
    Ldx(0x9B);
}

// SMB3_NorSpr0AA_AirshipPropeller_Status01_Main ($2988B4; line 121163): 3
// pixels lower.
void LevelEngine::SMB3_NorSpr0AA_AirshipPropeller_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x03);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_NorSpr0AA_AirshipPropeller_Status01_CODE_2988BB();
}

// SMB3_NorSpr0AA_AirshipPropeller_Status01_CODE_2988BB ($2988BB; line
// 121168): RTL.
void LevelEngine::SMB3_NorSpr0AA_AirshipPropeller_Status01_CODE_2988BB() {}

// SMB3_NorSpr0AA_AirshipPropeller_Status02_Main ($2988BC; line 121179): the
// propeller's four tiles, spinning with $0565.
void LevelEngine::SMB3_NorSpr0AA_AirshipPropeller_Status02_Main() {
    CODE_279BC4();
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) { SMB3_NorSpr0AA_AirshipPropeller_Status01_CODE_2988BB(); return; }
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sta(0xDA);
    Sep(0x20);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(Xd(0) + y);
    Sta(Xd(2) + y);
    Sta(Xd(1) + y);
    Sta(Xd(3) + y);
    LdaImm(0xD0);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(2) + y);
    LdaImm(0xD2);
    Sta(Tl(1) + y);
    Ina();
    Sta(Tl(3) + y);
    LdaImm(0x2C);
    Sta(0x02);
    LdxImm(0x0000);
    Lda(0x0565);
    And(0x02);
    if (Z()) goto CODE_298913;
    LdaImm(0xAC);
    Sta(0x02);
    Inx();
CODE_298913:
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Lda(0x02);
    Sta(Pr(1) + y);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    if (!C()) goto CODE_298949;
    Ora(0x40);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    Lda(Xd(0) + y);
    Clc();
    Adc(0x02);
    Sta(Xd(0) + y);
    Sta(Xd(2) + y);
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x0002);
    Sta(0xD8);
    Sep(0x20);
CODE_298949:
    Lda(Pr(0) + y);
    And(0x80);
    if (Z()) goto CODE_29896C;
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(2) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(2) + y);
    Lda(Tl(1) + y);
    Pha();
    Lda(Tl(3) + y);
    Sta(Tl(1) + y);
    Pla();
    Sta(Tl(3) + y);
CODE_29896C:
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C5CB + x);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(2) + y);
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C5CD + x);
    Sta(Yd(1) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(3) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(Sz(0) + y);
    Sta(Sz(2) + y);
    Lda(0xDB);
    And(0x01);
    Sta(Sz(1) + y);
    Sta(Sz(3) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr0B0_BigCannonBall_Status01_Main ($2981CA; line 122463): the big
// cannonball's init, the RTL that ends SMB3_NorSpr0B3_UnusedSprite_Status02.
void LevelEngine::SMB3_NorSpr0B0_BigCannonBall_Status01_Main() {}

// SMB3_NorSpr0B0_BigCannonBall_Status02_Main ($2981CB; line 122269): the big
// cannonball the big cannons fire -- drawn, then (status 2, not frozen)
// moved in a straight line.
void LevelEngine::SMB3_NorSpr0B0_BigCannonBall_Status02_Main() {
    CODE_279BC4();
    CODE_2981E6();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) return;  // SMB3_NorSpr0B3_UnusedSprite_Status02_CODE_2981CA: RTL
    Lda(0x9C);
    if (!Z()) return;
    CODE_27A7F0();
    CODE_279B70();
}

// CODE_2981E6 ($2981E6; line 122281): its drawing -- a 16x16 body drawn 8
// pixels right of its position, then the two 16x16 columns of its rim.
void LevelEngine::CODE_2981E6() {
    LdaImm(0x00);
    Sta(0x0669 + x);
    Sta(0x0679 + x);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) return;  // BRL CODE_2982BE: RTS
    // CODE_29821C
    Rep(0x10);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Ldy(0xC6 + x);
    Lda(0x1CEF);
    if (N()) goto CODE_298237;
    Lda(0x00);
    Clc();
    Adc(0x08);
    Sta(Yd(4) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
CODE_298237:
    Lda(0x1CEF);
    And(0x10);
    if (!Z()) goto CODE_29824C;
    Lda(0x00);
    Clc();
    Adc(0x08);
    Sta(Yd(5) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(7) + y);
CODE_29824C:
    LdaImm(0x2A);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    LdaImm(0xB8);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(2) + y);
    Ina();
    Sta(Tl(1) + y);
    Ina();
    Sta(Tl(3) + y);
    LdaImm(0x92);
    Sta(Tl(4) + y);
    Ina();
    Sta(Tl(6) + y);
    LdaImm(0x9A);
    Sta(Tl(5) + y);
    Ina();
    Sta(Tl(7) + y);
    LdaImm(0x2A);
    Sta(Pr(4) + y);
    Sta(Pr(5) + y);
    Sta(Pr(6) + y);
    Sta(Pr(7) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(Xd(4) + y);
    Sta(Xd(6) + y);
    Clc();
    Adc(0x18);
    Sta(Xd(5) + y);
    Sta(Xd(7) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(4) + y);
    Sta(Sz(5) + y);
    Sta(Sz(6) + y);
    Sta(Sz(7) + y);
    Sep(0x10);
}

// SMB3_NorSpr0AD_RockyWrench_Status01_Main ($2989F9; line 121301): the
// Rocky Wrench's init ($4D = 1: it goes back into its hole after a throw
// rather than vanishing), then face the player.
void LevelEngine::SMB3_NorSpr0AD_RockyWrench_Status01_Main() {
    IncM(0x4D + x);
    SMB3_NorSpr0AD_RockyWrench_Status01_CODE_2989FB();
}

// SMB3_NorSpr0AD_RockyWrench_Status01_CODE_2989FB ($2989FB; line 121303).
void LevelEngine::SMB3_NorSpr0AD_RockyWrench_Status01_CODE_2989FB() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C5CF + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
}

// SMB3_NorSpr0AD_RockyWrench_Status02_Main ($298A06; line 121317): the Rocky
// Wrench -- drawn (with the wrench in its hand on frame 1) while within
// $140 pixels of the camera, then stomp contact and its seven states.
void LevelEngine::SMB3_NorSpr0AD_RockyWrench_Status02_Main() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_298A11;
    CODE_298BF2();
    return;
CODE_298A11:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0x40);
    Ora(0x10);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279BC4();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    if (!N()) goto CODE_298A30;
    Eor(0xFFFF);
    Ina();
CODE_298A30:
    Cmp(0x0140);
    if (C()) goto CODE_298A9D;
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279EBC();
    Lda(Ram::NorSpr0AD_RockyWrench_AnimationFrame + x);
    Cmp(0x01);
    if (!Z()) goto CODE_298A9D;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_298A9D;
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    Sbc(0x08);
    Sta(Yd(0) - 0x10 + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) - 0x10 + y);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    LdaImm(0x00);
    if (C()) goto CODE_298A6D;
    LdaImm(0x08);
CODE_298A6D:
    Clc();
    AdcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(Xd(0) - 0x10 + y);
    Sta(Xd(1) - 0x10 + y);
    LdaImm(0xF2);
    Sta(Tl(0) - 0x10 + y);
    Ina();
    Sta(Tl(1) - 0x10 + y);
    LdaImm(0x20);
    Sta(Pr(0) - 0x10 + y);
    Sta(Pr(1) - 0x10 + y);
    Phy();
    Rep(0x20);
    Tya();
    Sec();
    Sbc(0x0010);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Ply();
CODE_298A9D:
    Sep(0x30);
    Lda(0x9C);
    if (!Z()) return;
    CODE_298B58();
    CODE_298AAA();
}

// CODE_298AAA ($298AAA; line 121411): the Rocky Wrench's state ($68).
void LevelEngine::CODE_298AAA() {
    Lda(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    // JSL SMB3_ExecutePtr_Absolute: DATA_298AB0.
    const uint8_t index = ExecutePtrAbsolute(kDATA_298AB0);
    switch (index) {
        case 0x00: CODE_298ABE(); return;
        case 0x01: CODE_298AD7(); return;
        case 0x02: CODE_298AE7(); return;
        case 0x03: CODE_298AFC(); return;
        case 0x04: CODE_298B04(); return;
        case 0x05: CODE_298B22(); return;
        case 0x06: CODE_298B47(); return;
        default: DispatchOverrun("DATA_298AB0", index);
    }
}

// CODE_298ABE ($298ABE; line 121423): state 0, in the hole: when the timer
// runs out, face the player and snap to the tile ($06 above its bottom).
void LevelEngine::CODE_298ABE() {
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    if (!Z()) return;
    SMB3_NorSpr0AD_RockyWrench_Status01_CODE_2989FB();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sec();
    Sbc(0x06);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (C()) { CODE_298AD7(); return; }
    DecM(Ram::Level_NorSpr_YPosHi + x);
    CODE_298AD7();
}

// CODE_298AD7 ($298AD7; line 121436): on to the next state when the timer
// runs out, with that state's time (DATA_21C5D1).
void LevelEngine::CODE_298AD7() {
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    if (!Z()) return;
    IncM(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    Ldy(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    Lda(kDATA_21C5D1 + y);
    Sta(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
}

// CODE_298AE7 ($298AE7; line 121446): state 2, rising a pixel every other
// frame (animation frame 0).
void LevelEngine::CODE_298AE7() {
    LdaImm(0x00);
    CODE_298AFE();
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    Lsr();
    if (C()) return;
    DecM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::Level_NorSpr_YPosLo + x);
    Iny();
    if (!Z()) return;
    DecM(Ram::Level_NorSpr_YPosHi + x);
}

// CODE_298AFC ($298AFC; line 121458): state 3, the wrench raised (frame 1).
void LevelEngine::CODE_298AFC() {
    LdaImm(0x01);
    CODE_298AFE();
}

// CODE_298AFE ($298AFE; line 121460): set the animation frame, and on.
void LevelEngine::CODE_298AFE() {
    Sta(Ram::NorSpr0AD_RockyWrench_AnimationFrame + x);
    CODE_298AD7();
}

// CODE_298B04 ($298B04; line 121464): state 4, the throw (frame 2): the
// wrench leaves at timer $1F if the Rocky Wrench is on screen.
void LevelEngine::CODE_298B04() {
    LdaImm(0x02);
    CODE_298AFE();
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    Cmp(0x1F);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) return;
    CODE_298BA4();
}

// CODE_298B22 ($298B22; line 121478): state 5, sinking back a pixel a frame
// (frame 0); at the end, gone ($4D = 0) or round again from state 0.
void LevelEngine::CODE_298B22() {
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    if (!Z()) goto CODE_298B3B;
    Lda(0x4D + x);
    if (!Z()) goto CODE_298B31;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_298B31:
    LdaImm(0x00);
    Sta(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    return;
CODE_298B3B:
    IncM(Ram::Level_NorSpr_YPosLo + x);
    if (!Z()) goto CODE_298B41;
    IncM(Ram::Level_NorSpr_YPosHi + x);
CODE_298B41:
    LdaImm(0x00);
    Sta(Ram::NorSpr0AD_RockyWrench_AnimationFrame + x);
}

// CODE_298B47 ($298B47; line 121502): state 6, stomped: frame 3 until the
// timer runs out, then status 6.
void LevelEngine::CODE_298B47() {
    Lda(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    if (!Z()) goto CODE_298B52;
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_298B52:
    LdaImm(0x03);
    Sta(Ram::NorSpr0AD_RockyWrench_AnimationFrame + x);
}

// CODE_298B58 ($298B58; line 121512): contact with the player (not once
// stomped): standing on it holds the player on top; landing on it from
// above at Y speed $10+ stomps it (state 6).
void LevelEngine::CODE_298B58() {
    Lda(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    Cmp(0x06);
    if (Z()) return;
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_279B6C();
    DecM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Lda(0x0797 + x);
    if (Z()) return;
    Lda(0x9D);
    if (N()) return;
    Cmp(0x10);
    if (C()) goto CODE_298B87;
    LdaImm(0x00);
    Sta(0xA6);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1F);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    return;
CODE_298B87:
    LdaImm(0x06);
    Sta(Ram::NorSpr0AD_RockyWrench_CurrentState + x);
    LdaImm(0x0C);
    Sta(Ram::NorSpr0AD_RockyWrench_PhaseTimer + x);
    LdaImm(0xD0);  // the USA build's arm ($C0 is PAL's)
    Sta(0x9D);
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
}

// CODE_298BA4 ($298BA4; line 121545): throw the wrench (extended sprite
// $0A) toward its facing, faster over a fast autoscroll, at one of eight
// random Y speeds. The free-slot search's carry is not checked.
void LevelEngine::CODE_298BA4() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x08);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_AutoscrollLayerXSpeed);
    Cmp(0x0E);
    LdaImm(0x10);
    if (!C()) goto CODE_298BCC;
    LdaImm(0x18);
CODE_298BCC:
    Sta(0x02);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    Sty(0x00);
    Lda(0x02);
    if (C()) goto CODE_298BDB;
    LdaImm(0xF0);
CODE_298BDB:
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x07);
    Tay();
    Lda(kDATA_21C5D7 + y);
    Ldy(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    LdaImm(Def::SpriteID_ExtSpr0A_ThrownWrench);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
}

// CODE_298BF2 ($298BF2; line 121575): not in status 2 (killed): frame 2 or
// 3 by $0565, upright, and the dying sprite's drawing.
void LevelEngine::CODE_298BF2() {
    LdyImm(0x02);
    Lda(0x0565);
    And(0x10);
    if (Z()) goto CODE_298BFC;
    Iny();
CODE_298BFC:
    Tya();
    Sta(Ram::NorSpr0AD_RockyWrench_AnimationFrame + x);
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279EE2();
}

// CODE_299A9A ($299A9A; line 79154): the sprite-list spawner, once a frame
// from the level loop.
void LevelEngine::CODE_299A9A() {
    CODE_299A9E();
}

// CODE_299A9E ($299A9E; line 79158): the first frame's pass over the list
// (CODE_29A100, which returns straight to CODE_299A9A's RTL when it runs),
// the bounce sprite a hit block asked for ($057C), then the column or row
// coming into view.
void LevelEngine::CODE_299A9E() {
    CODE_29A100();
    if (Unwound()) return;
    Lda(0x057C);
    if (Z()) { CODE_299AD4(); return; }
    LdxImm(0x06);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_299ABB;
    Inx();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_299ABB;
    LdaImm(0x00);
    Sta(0x057C);
    CODE_299AD4();
    return;
CODE_299ABB:
    LdyImm(Def::SpriteID_NorSpr006_VerticalBounceSprite);
    Lda(0x057D);
    And(0x7F);
    Cmp(0x02);
    if (N()) goto CODE_299AC8;
    LdyImm(Def::SpriteID_NorSpr01B_HorizontalBounceSprite);
CODE_299AC8:
    Tya();
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_299ADF();
}

// CODE_299AD4 ($299AD4; line 79186): by column, or by row in a vertical level.
void LevelEngine::CODE_299AD4() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) { CODE_299AE0(); return; }  // CODE_299ADC: JMP CODE_299AE0
    CODE_299DCD();
}

// CODE_299ADF ($299ADF; line 79194): RTS.
void LevelEngine::CODE_299ADF() {}

// CODE_299AE0 ($299AE0; line 79197): the column at the edge the camera
// moves toward ($25): its screen's first list entry (from $1B00).
void LevelEngine::CODE_299AE0() {
    Ldy(0x25);
    Lda(0x0210);
    Clc();
    AdcM(kDATA_21C699 + y);
    And(0xF0);
    Sta(0x05);
    Lda(0x12);
    AdcM(kDATA_21C69B + y);
    Sta(0x06);
    CmpM(Ram::Level_ScreensInLvl);
    if (Z()) goto CODE_299AFD;
    if (!C()) goto CODE_299AFD;
    CODE_299C42();
    return;
CODE_299AFD:
    Ldx(0x06);
    Lda(0x1B00 + x);
    if (N()) { CODE_299B1D(); return; }
    Sta(0x01);
    Tax();
    Asl();
    Clc();
    AdcM(0x01);
    Tay();
    Dey();
    Dex();
    CODE_299B0E();
}

// CODE_299B0E ($299B0E; line 79224): the next list entry on screen $06; at
// column $05 and not yet spawned ($1B10), spawn it -- or run it, for the
// entries that are not sprites (the Toad, the coin ship, autoscroll, the
// mini chest's prize, the generators, the 3-spawns, the shooters).
void LevelEngine::CODE_299B0E() {
CODE_299B0E_loop:
    Inx();
    Iny();
    Iny();
    Iny();
    Lda(Ram::Level_SpriteListData + y);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    CmpM(0x06);
    if (Z()) goto CODE_299B1E;
    CODE_299B1D();
    return;
CODE_299B1E:
    Lda(Ram::Level_SpriteListData - 1 + y);
    Cmp(0xFF);
    if (Z()) { CODE_299B1D(); return; }
    Lda(0x1B10 + x);
    Cmp(0x00);
    if (N()) goto CODE_299B0E_loop;
    Lda(Ram::Level_SpriteListData + y);
    Asl();
    Asl();
    Asl();
    Asl();
    CmpM(0x05);
    if (!Z()) goto CODE_299B0E_loop;
    Stx(0x01);
    Sta(0x00);
    Lda(Ram::Level_SpriteListData - 1 + y);
    Cmp(Def::SpriteID_NorSpr0D5_ToadAndKing);
    if (!Z()) goto CODE_299B47;
    IncM(0x05FD);
    if (!Z()) { CODE_299B6B(); return; }
CODE_299B47:
    Cmp(Def::SpriteID_NorSpr0D4_CoinShipAndBlueToadHouseDecisionController);
    if (!Z()) goto CODE_299B60;
    Lda(Ram::Level_SpriteListData + 1 + y);
    Pha();
    And(0x01);
    Tax();
    Ina();
    Sta(0x7E3964);
    Pla();
    And(0x7F);
    Sta(0x7E3965);
    if (!N()) { CODE_299B6B(); return; }  // always taken
CODE_299B60:
    Cmp(Def::SpriteID_NorSpr0D3_ActivateAutoScrolling);
    if (!Z()) { CODE_299B78(); return; }
    Tya();
    Pha();
    CODE_299C43();
    Pla();
    Tay();
    CODE_299B6B();
}

// CODE_299B1D ($299B1D; line 79236): RTS.
void LevelEngine::CODE_299B1D() {}

// CODE_299B6B ($299B6B; line 79281): mark entry $01 spawned, and on.
void LevelEngine::CODE_299B6B() {
    Ldx(0x01);
    Lda(0x1B10 + x);
    Ora(0x80);
    Sta(0x1B10 + x);
    CODE_299B0E();
}

// CODE_299B78 ($299B78; line 79288): the rest of the special entries, then
// a sprite into a free slot (slot 6 for the end-of-level card).
void LevelEngine::CODE_299B78() {
    Lda(0x1B3F + y);
    Cmp(Def::SpriteID_NorSpr0D6_SetMiniChestItem);
    if (!Z()) goto CODE_299B89;
    Lda(Ram::Level_SpriteListData + 1 + y);
    Sta(Ram::Level_CurrentMiniChestPrize);
    CODE_299B6B();
    return;
CODE_299B89:
    Cmp(Def::SpriteID_NorSpr0B4_StartOfGeneratorSprites);
    if (!C()) goto CODE_299BB7;
    Cmp(Def::SpriteID_NorSpr0D1_Spawn3GreenParabuzzys);
    if (!Z()) goto CODE_299B97;
    CODE_299C8B();
    CODE_299B0E();
    return;
CODE_299B97:
    Cmp(Def::SpriteID_NorSpr0D2_Spawn3YellowCheepCheeps);
    if (!Z()) goto CODE_299BA1;
    CODE_299C8B();
    CODE_299B0E();
    return;
CODE_299BA1:
    Cmp(Def::SpriteID_NorSpr0BC_StartOfShooterSprites);
    if (!C()) goto CODE_299BB0;
    Sbc(Def::SpriteID_NorSpr0BC_StartOfShooterSprites);
    Clc();
    Adc(0x01);
    CODE_299D2D();
    CODE_299B0E();
    return;
CODE_299BB0:
    Sec();
    Sbc(Def::SpriteID_NorSpr0B4_StartOfGeneratorSprites - 0x01);
    Sta(Ram::Level_GenSpr_SpriteID);
    return;
CODE_299BB7:
    if (SpawnHookCall(false)) { CODE_299B6B(); return; } // not in the cartridge: a guest enemy's entry
    Cmp(Def::SpriteID_NorSpr041_EndOfLevelCard);
    if (!Z()) goto CODE_299BBF;
    LdxImm(0x06);
    goto CODE_299BCC;  // BNE, always taken
CODE_299BBF:
    LdxImm(0x04);
CODE_299BC1:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_299BCC;
    Dex();
    if (!N()) goto CODE_299BC1;
    CODE_299C42();
    return;
CODE_299BCC:
    Lda(0x00);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x7FC532 + x);
    Sta(0x7FC53A + x);
    Lda(0x06);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x7FC542 + x);
    Sta(0x7FC54A + x);
    Iny();
    Lda(Ram::Level_SpriteListData + y);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x7FC562 + x);
    Sta(0x7FC56A + x);
    Lda(Ram::Level_SpriteListData + y);
    And(0x0F);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x7FC552 + x);
    Sta(0x7FC55A + x);
    Dey();
    Dey();
    Lda(Ram::Level_SpriteListData + y);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Ldy(0x01);
    LdaImm(0x04);
    Sta(0x7FC572 + x);
    LdaImm(0x00);
    Sta(0x7FC57A + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr043_2SpotHoppingRedCheepCheep);
    if (!Z()) goto CODE_299C33;
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x01);
    if (!Z()) goto CODE_299C33;
    LdaImm(0xB0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
CODE_299C33:
    Lda(0x1B10 + y);
    Ora(0x80);
    Sta(0x1B10 + y);
    Tya();
    Sta(0x0659 + x);
    IncM(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_299C42();
}

// CODE_299C42 ($299C42; line 79392): RTS.
void LevelEngine::CODE_299C42() {}

// CODE_299C43 ($299C43; line 79395): the autoscroll entry: $60 sets $0427
// to 3; otherwise the scroll sprite's type (high nibble) and movement
// (low nibble).
void LevelEngine::CODE_299C43() {
    Lda(Ram::Level_SpriteListData + 1 + y);
    Cmp(0x60);
    if (!Z()) goto CODE_299C50;
    LdaImm(0x03);
    Sta(0x0427);
    return;
CODE_299C50:
    Pha();
    LdyImm(0x14);
    LdaImm(0x00);
CODE_299C55:
    Sta(0x1A00 - 0x01 + y);
    Dey();
    if (!Z()) goto CODE_299C55;
    Pla();
    Pha();
    And(0x0F);
    Tay();
    Pla();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_ScrollSpr_SpriteID);
    Cmp(0x03);
    if (C()) goto CODE_299C7E;
    Cmp(0x01);
    if (!Z()) goto CODE_299C74;
    Tya();
    Ora(0x10);
    Tay();
CODE_299C74:
    Phx();
    Tyx();
    Lda(kDATA_27AA5F + x);
    Sta(Ram::Level_ScrollSpr_ScrollDirection);
    Plx();
CODE_299C7E:
    Sty(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Lda(0x0216);
    Sta(Ram::Level_AutoscrollLayerYPosLo);
    IncM(Ram::Level_RunScrollSpritesFlag);
}

// CODE_299C8B ($299C8B; line 79443): a 3-spawn entry (A = its ID, $D1 the
// Parakoopas, $D2 the Cheep-Cheeps) at the entry's position.
void LevelEngine::CODE_299C8B() {
    Sta(0x1CEF);
    Txa();
    Pha();
    Tya();
    Pha();
    Lda(0x1B41 + y);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x08);
    Lda(0x1B41 + y);
    And(0x0F);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x09);
    Lda(0x06);
    Sta(0x0A);
    Lda(0x00);
    Sta(0x0B);
    Ldx(0x01);
    Lda(0x1B10 + x);
    Ora(0x80);
    Sta(0x1B10 + x);
    LdaImm(0x02);
    Sta(0x0C);
    CODE_299CBE();
}

// CODE_299CBE ($299CBE; line 79473): one of the three, into a free slot.
void LevelEngine::CODE_299CBE() {
    LdxImm(0x04);
CODE_299CC0:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_299CCB;
    Dex();
    if (!N()) goto CODE_299CC0;
    CODE_299D24();
    return;
CODE_299CCB:
    CODE_279C97();
    Lda(0x08);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x09);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x0B);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x0A);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C69D + y);
    Sta(0x0679 + x);
    Lda(0x0B);
    Clc();
    AdcM(kDATA_21C69F + y);
    Sta(0x0B);
    Lda(0x0A);
    AdcM(kDATA_21C6A1 + y);
    Sta(0x0A);
    Lda(0x1CEF);
    Cmp(0xD1);
    if (Z()) goto CODE_299D12;
    Ldy(0x0C);
    Lda(kDATA_21C6A3 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(kDATA_21C6A6 + y);
    Sta(0x4D + x);
    IncM(0x06B7 + x);
    LdaImm(Def::SpriteID_NorSpr088_YellowWavyCheepCheep);
    goto CODE_299D14;  // BNE, always taken
CODE_299D12:
    LdaImm(Def::SpriteID_NorSpr06E_BouncingGreenParakoopa);
CODE_299D14:
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x02);
    Sta(0x1FE9 + x);
    Sta(0x1FF1 + x);
    CODE_299D24();
}

// CODE_299D24 ($299D24; line 79523): the next of the three; then Y and X
// back from CODE_299C8B's pushes.
void LevelEngine::CODE_299D24() {
    DecM(0x0C);
    if (!N()) { CODE_299CBE(); return; }
    Pla();
    Tay();
    Pla();
    Tax();
}

// CODE_299D2D ($299D2D; line 79534): a shooter entry (A = its type): the
// shooter table shifts up a slot (the one pushed out is marked unspawned
// again) and the new one goes into slot 0.
void LevelEngine::CODE_299D2D() {
    Sta(0x0F);
    Txa();
    Pha();
    Lda(0x1A1C);
    Pha();
    Lda(0x1A44);
    Pha();
    LdxImm(0x06);
CODE_299D3B:
    Lda(Ram::Level_ShooterSpr_SpriteID + x);
    Sta(0x1A16 + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    Sta(0x1A1E + x);
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    Sta(0x1A26 + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    Sta(0x1A2E + x);
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sta(0x1A36 + x);
    Lda(0x1A3D + x);
    Sta(0x1A3E + x);
    Lda(0x06E3 + x);
    Sta(0x06E4 + x);
    Lda(0x06DB + x);
    Sta(0x06DC + x);
    Lda(0x1A57 + x);
    Sta(0x1A58 + x);
    Dex();
    if (!N()) goto CODE_299D3B;
    Pla();
    Tax();
    Pla();
    if (Z()) goto CODE_299D81;
    Lda(0x1B10 + x);
    And(0x7F);
    Sta(0x1B10 + x);
CODE_299D81:
    Lda(0x1B41 + y);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_ShooterSpr_YPosHi);
    Lda(0x1B41 + y);
    And(0x0F);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_ShooterSpr_YPosLo);
    Lda(0x06);
    Sta(Ram::Level_ShooterSpr_XPosHi);
    Lda(0x00);
    Sta(Ram::Level_ShooterSpr_XPosLo);
    LdaImm(0x00);
    Sta(0x06DB);
    Sta(0x1A57);
    LdaImm(0x60);
    Ldx(0x0F);
    Cpx(0x04);
    if (!Z()) goto CODE_299DB5;
    LdaImm(0x00);
CODE_299DB5:
    Sta(0x06E3);
    Ldx(0x01);
    Stx(0x1A3D);
    Lda(0x1B10 + x);
    Ora(0x80);
    Sta(0x1B10 + x);
    Lda(0x0F);
    Sta(Ram::Level_ShooterSpr_SpriteID);
    Pla();
    Tax();
}

// CODE_299DCD ($299DCD; line 79613): CODE_299AE0 for a vertical level --
// the row coming into view ($05/$06) and its list entries.
void LevelEngine::CODE_299DCD() {
    Ldy(0x25);
    Lda(0x0543);
    Clc();
    AdcM(kDATA_21C6A9 + y);
    And(0xF0);
    Sta(0x05);
    Lda(0x0542);
    AdcM(kDATA_21C6AB + y);
    Sta(0x06);
    Ldy(Ram::Level_ScreensInLvl);
    CmpM(kDATA_21CEED + 0x01 + y);
    if (!C()) goto CODE_299DF5;
    if (!Z()) goto CODE_299DF2;
    Lda(0x05);
    CmpM(kDATA_21CEFD + 0x01 + y);
    if (!C()) goto CODE_299DF5;
CODE_299DF2:
    CODE_299E7A();
    return;
CODE_299DF5:
    Ldx(0x06);
    Lda(0x1B00 + x);
    if (N()) return;  // CODE_299E12
    Sta(0x01);
    Tax();
    Asl();
    Clc();
    AdcM(0x01);
    Tay();
CODE_299E04:
    Iny();
    Iny();
    Iny();
    Lda(Ram::Level_SpriteListData + y);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    CmpM(0x06);
    if (Z()) goto CODE_299E13;
    return;  // CODE_299E12
CODE_299E13:
    Lda(0x1B3E + y);
    Cmp(0xFF);
    if (Z()) return;  // CODE_299E12
    Lda(0x1B10 + x);
    Inx();
    Cmp(0x00);
    if (N()) goto CODE_299E04;
    Lda(Ram::Level_SpriteListData + y);
    Asl();
    Asl();
    Asl();
    Asl();
    CmpM(0x05);
    if (!Z()) goto CODE_299E04;
    Dex();
    Stx(0x01);
    Sta(0x00);
    Lda(0x1B3F + y);
    Cmp(Def::SpriteID_NorSpr0B4_StartOfGeneratorSprites);
    if (!C()) goto CODE_299E3F;
    Sbc(Def::SpriteID_NorSpr0B4_StartOfGeneratorSprites - 0x01);
    Sta(Ram::Level_GenSpr_SpriteID);
    return;
CODE_299E3F:
    if (SpawnHookCall(true)) {
        // Not in the cartridge: a guest enemy's entry, marked spawned.
        Ldx(0x01);
        Lda(0x1B10 + x);
        Ora(0x80);
        Sta(0x1B10 + x);
        return;
    }
    LdxImm(0x04);
CODE_299E41:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_299E4C;
    Dex();
    if (!N()) goto CODE_299E41;
    CODE_299E7A();
    return;
CODE_299E4C:
    Lda(0x00);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x06);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Dey();
    Lda(Ram::Level_SpriteListData + y);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Dey();
    Lda(Ram::Level_SpriteListData + y);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Ldy(0x01);
    Lda(0x1B10 + y);
    Ora(0x80);
    Sta(0x1B10 + y);
    Tya();
    Sta(0x0659 + x);
    IncM(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_299E7A();
}

// CODE_299E7A ($299E7A; line 79717): RTS.
void LevelEngine::CODE_299E7A() {}

// SMB3_GenSpr00_NoGenerator_Main ($299E7A; line 79716): the same RTS.
void LevelEngine::SMB3_GenSpr00_NoGenerator_Main() {}

// SMB3_ProcessGeneratorSprite_Main ($299E7B; line 103441).
void LevelEngine::SMB3_ProcessGeneratorSprite_Main() {
    SMB3_ProcessGeneratorSprite_Sub();
}

// SMB3_ProcessGeneratorSprite_Sub ($299E7F; line 103445): the level's
// generator ($0566).
void LevelEngine::SMB3_ProcessGeneratorSprite_Sub() {
    Lda(Ram::Level_GenSpr_SpriteID);
    if (Z()) { SMB3_GenSprXX_DisableGenerators_CODE_299EA4(); return; }
    switch (ExecutePtrAbsolute(kDATA_299E88)) {
        case 0: SMB3_GenSpr00_NoGenerator_Main(); return;
        case 1: SMB3_GenSpr01_FlyingRedCheepCheepGenerator_Main(); return;
        case 2: SMB3_GenSpr02_SpinyCheepCheepGenerator_Main(); return;
        case 3: SMB3_GenSprXX_DisableGenerators_Main(); return;  // GenSpr03
        case 4: SMB3_GenSpr04_UnusedGreenParabuzzyGenerator_Main(); return;
        case 5: SMB3_GenSpr05_BGCloudGenerator_Main(); return;
        case 6: SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_Main(); return;
        case 7: SMB3_GenSpr07_SpawnMiniChestGenerator_Main(); return;
        case 8: SMB3_GenSprXX_DisableGenerators_Entry2(); return;  // GenSpr08
        default: DispatchOverrun("DATA_299E9A", a);
    }
}

// SMB3_GenSprXX_DisableGenerators_Main ($299E9A; line 125178), GenSpr03:
// the generator off, and Lakitu's chase.
void LevelEngine::SMB3_GenSprXX_DisableGenerators_Main() {
    LdaImm(0x00);
    Sta(Ram::NorSpr083_Lakitu_ChasePlayerFlag);
    SMB3_GenSprXX_DisableGenerators_Entry2();
}

// SMB3_GenSprXX_DisableGenerators_Entry2 ($299E9F; line 125181), GenSpr08.
void LevelEngine::SMB3_GenSprXX_DisableGenerators_Entry2() {
    LdaImm(Def::SpriteID_GenSpr00_NoGenerator);
    Sta(Ram::Level_GenSpr_SpriteID);
    SMB3_GenSprXX_DisableGenerators_CODE_299EA4();
}

// SMB3_GenSprXX_DisableGenerators_CODE_299EA4 ($299EA4; line 125184): RTS.
void LevelEngine::SMB3_GenSprXX_DisableGenerators_CODE_299EA4() {}

// SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_Main ($299EA5; line
// 125301): every $80 frames, a falling platform (up to 3) off the right edge.
void LevelEngine::SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_Main() {
    Lda(0x0565);
    And(0x7F);
    if (!Z()) { SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299F23(); return; }
    LdaImm(Def::SpriteID_NorSpr036_LeftFlyingWoodPlatformThatFalls);
    CODE_29A0DD();
    Cpy(0x03);
    if (C()) { SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299F23(); return; }
    CODE_29A0D0();
    if (Unwound()) { LdaImm(0x9E); return; }  // PLA / PLA left A = $9E ($299EB7's high byte)
    LdaImm(Def::SpriteID_NorSpr000_UnusedSprite);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(Ram::Global_RandomByte02 + x);
    SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299EC0();
}

// SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299EC0 ($299EC0;
// line 125313): a random height not already taken by another platform.
void LevelEngine::SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299EC0() {
CODE_299EC0:
    And(0x7F);
    Clc();
    Adc(0x40);
    Clc();
    AdcM(0x0543);
    And(0xE0);
    Ora(0x0F);
    Sta(0x00);
    Php();
    LdyImm(0x04);
CODE_299ED2:
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_299EF2;
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr036_LeftFlyingWoodPlatformThatFalls);
    if (!Z()) goto CODE_299EF2;
    Lda(Ram::Level_NorSpr_YPosLo + y);
    CmpM(0x00);
    if (!Z()) goto CODE_299EF2;
    Lda(Ram::Global_RandomByte02 + x);
    Clc();
    Adc(0x30);
    Sta(Ram::Global_RandomByte02 + x);
    Plp();
    goto CODE_299EC0;
CODE_299EF2:
    Dey();
    if (!N()) goto CODE_299ED2;
    Lda(0x00);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Plp();
    Lda(0x13);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x0210);
    Clc();
    Adc(0xFF);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C6AD + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x03);
    Sta(0x1FE9 + x);
    LdaImm(Def::SpriteID_NorSpr036_LeftFlyingWoodPlatformThatFalls);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299F23();
}

// SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299F23 ($299F23;
// line 125365): RTS.
void LevelEngine::SMB3_GenSpr06_LeftMovingFallingPlatformGenerator_CODE_299F23() {}

// SMB3_GenSpr05_BGCloudGenerator_Main ($299F24; line 125248): every $300
// frames, a background cloud (up to 2) off the left edge.
void LevelEngine::SMB3_GenSpr05_BGCloudGenerator_Main() {
    Lda(0x0565);
    And(0x03);
    if (!Z()) return;
    IncM(0x1CF1);
    Lda(0x1CF1);
    Cmp(0xC0);
    if (!Z()) return;
    LdaImm(0x00);
    Sta(0x1CF1);
    LdaImm(Def::SpriteID_NorSpr049_BGCloud);
    CODE_29A0DD();
    Cpy(0x02);
    if (C()) return;
    CODE_29A0D0();
    if (Unwound()) { LdaImm(0x9F); return; }  // PLA / PLA left A = $9F ($299F45's high byte)
    LdaImm(Def::SpriteID_NorSpr049_BGCloud);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x7F);
    Clc();
    Adc(0x30);
    Clc();
    AdcM(0x0543);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x13);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x0210);
    Sec();
    Sbc(0x20);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C6B1 + y);
    Sta(0x68 + x);
    Lda(kDATA_21C6B5 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_GenSpr07_SpawnMiniChestGenerator_Main ($299F7E; line 125377): once
// every extended sprite and enemy is gone, the mini chest in slot 0; its
// countdown ($1CF1) then ends the level.
void LevelEngine::SMB3_GenSpr07_SpawnMiniChestGenerator_Main() {
    Ldy(0x1CF1);
    if (Z()) goto CODE_299F91;
    DecM(0x1CF1);
    if (!Z()) return;
    IncM(0x0014);
    LdaImm(0x00);
    Sta(0x0713);
    return;
CODE_299F91:
    LdyImm(0x07);
CODE_299F93:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (!Z()) return;
    Cpy(0x05);
    if (C()) goto CODE_299FA8;
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr047_GiantBlockHandler);
    if (Z()) goto CODE_299FA8;
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (!Z()) return;
CODE_299FA8:
    Dey();
    if (!N()) goto CODE_299F93;
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus);
    LdaImm(Def::SpriteID_NorSpr052_MiniChest);
    Sta(Ram::Level_NorSpr_SpriteID);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YPosHi);
    LdaImm(0x70);
    Sta(Ram::Level_NorSpr_YPosLo);
    LdaImm(0x30);
    Ldy(Ram::Level_Player_XPosLo);
    if (N()) goto CODE_299FC5;
    LdaImm(0xC0);
CODE_299FC5:
    AdcM(0x0210);  // no CLC: the carry is the loop's last compare's (retail)
    Sta(Ram::Level_NorSpr_XPosLo);
    Lda(0x12);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi);
}

// SMB3_GenSpr01_FlyingRedCheepCheepGenerator_Main ($299FD1; line 125069):
// every $20 frames, a flying Cheep-Cheep (up to 3) leaping from below.
void LevelEngine::SMB3_GenSpr01_FlyingRedCheepCheepGenerator_Main() {
    Lda(0x0565);
    And(0x1F);
    if (!Z()) return;
    LdaImm(Def::SpriteID_NorSpr076_FlyingRedCheepCheep);
    CODE_29A0DD();
    Cpy(0x03);
    if (C()) return;
    CODE_29A0D0();
    if (Unwound()) { LdaImm(0x9F); return; }  // PLA / PLA left A = $9F ($299FE3's high byte)
    LdaImm(Def::SpriteID_NorSpr076_FlyingRedCheepCheep);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(0x0543);
    Clc();
    Adc(0xC0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x13);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Global_RandomByte02 + x);
    Php();
    Php();
    And(0x03);
    Tay();
    Lda(kDATA_21C6B9 + y);
    Plp();
    if (!N()) goto CODE_29A007;
    Eor(0xFF);
CODE_29A007:
    Clc();
    AdcM(0x0210);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Global_RandomByte04 + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C6BD + y);
    Plp();
    if (!N()) goto CODE_29A023;
    SMB3_UnnecessaryInvertARt_Main();
CODE_29A023:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xB8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_GenSpr02_SpinyCheepCheepGenerator_Main ($29A02A; line 125126):
// every $AA frames, a green Cheep-Cheep in slots 0-2 from either edge.
void LevelEngine::SMB3_GenSpr02_SpinyCheepCheepGenerator_Main() {
    IncM(0x1CF1);
    Lda(0x1CF1);
    Cmp(0xAA);
    if (!Z()) return;
    LdaImm(0x00);
    Sta(0x1CF1);
    LdxImm(0x02);
    CODE_29A0D2();
    if (Unwound()) { LdaImm(0xA0); return; }  // PLA / PLA left A = $A0 ($29A03D's high byte)
    LdaImm(Def::SpriteID_NorSpr077_GreenCheepCheep);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    Tay();
    Lda(0x0210);
    Clc();
    AdcM(kDATA_21C6C1 + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(kDATA_21C6C3 + y);
    Ldy(0x05FC);
    if (Z()) goto CODE_29A064;
    Clc();
    AdcM(Ram::Level_AutoscrollLayerXSpeed);
CODE_29A064:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0xF0);
    Adc(0x20);  // no CLC before either ADC (retail)
    And(0x7F);
    AdcM(0x0543);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x0542);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(0x01);
    Sta(0x0689 + x);
    Sta(0x06B7 + x);
}

// SMB3_GenSpr04_UnusedGreenParabuzzyGenerator_Main ($29A084; line 125198):
// every $40 frames, a Parabuzzy (up to 4) from either edge.
void LevelEngine::SMB3_GenSpr04_UnusedGreenParabuzzyGenerator_Main() {
    Lda(0x0565);
    And(0x3F);
    if (!Z()) return;
    LdaImm(Def::SpriteID_NorSpr09F_Parabuzzy);
    CODE_29A0DD();
    Cpy(0x04);
    if (C()) return;
    CODE_29A0D0();
    if (Unwound()) { LdaImm(0xA0); return; }  // PLA / PLA left A = $A0 ($29A096's high byte)
    LdaImm(Def::SpriteID_NorSpr09F_Parabuzzy);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    Tay();
    Lda(0x0210);
    Clc();
    AdcM(kDATA_21C6C5 + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(kDATA_21C6C7 + y);
    Ldy(Ram::Global_RandomByte03 + x);
    if (!N()) goto CODE_29A0BA;
    Asl();
CODE_29A0BA:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x7F);
    Clc();
    Adc(0x10);
    AdcM(0x0543);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x13);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// CODE_29A0D0 ($29A0D0; line 79733): a free slot among 0-4 for a generator.
void LevelEngine::CODE_29A0D0() {
    LdxImm(0x04);
    CODE_29A0D2();
}

// CODE_29A0D2 ($29A0D2; line 79735): a free slot among 0-X, initialised
// (CODE_29A0F6); with none, `PLA / PLA / RTS` ends the generator too.
void LevelEngine::CODE_29A0D2() {
CODE_29A0D2:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) { CODE_29A0F6(); return; }
    Dex();
    if (!N()) goto CODE_29A0D2;
    DiscardCallerReturn();  // the call sites leave A as the PLAs would
}

// CODE_29A0DD ($29A0DD; line 79746): Y = how many live sprites have ID A.
void LevelEngine::CODE_29A0DD() {
    Sta(0x00);
    LdyImm(0x00);
    LdxImm(0x04);
CODE_29A0E3:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_29A0F0;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    CmpM(0x00);
    if (!Z()) goto CODE_29A0F0;
    Iny();
CODE_29A0F0:
    Dex();
    if (!N()) goto CODE_29A0E3;
    Ldx(0x9B);
}

// CODE_29A0F6 ($29A0F6; line 79765): clear slot X's tables and make it live.
void LevelEngine::CODE_29A0F6() {
    CODE_279C97();
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_29A100 ($29A100; line 79775): the level's first frame ($0561 clear):
// clear the sprite tables, index the sprite list by screen ($1B00-$1B0F),
// and spawn everything already in view.
void LevelEngine::CODE_29A100() {
    Lda(0x0561);
    if (Z()) goto CODE_29A106;
    return;
CODE_29A106:
    LdyImm(0x09);
CODE_29A108:
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Cpy(0x08);
    if (C()) goto CODE_29A112;
    Sta(Ram::Level_ShooterSpr_SpriteID + y);
CODE_29A112:
    Cpy(0x05);
    if (C()) goto CODE_29A11C;
    Sta(0x079F + y);
    Sta(0x07A4 + y);
CODE_29A11C:
    Cpy(0x03);
    if (Z()) goto CODE_29A135;
    if (C()) goto CODE_29A138;
    Sta(Ram::Level_BreathSpr_MovementTimer + y);
    Sta(Ram::Level_SplashSpr_DespawnTimer + y);
    Sta(Ram::Level_MExtSpr_SpriteID + y);
    Cpy(0x02);
    if (C()) goto CODE_29A135;
    Sta(0x06B4 + y);
    Sta(Ram::Level_FireSpr_CurrentState + y);
CODE_29A135:
    Sta(Ram::CoinSpr_SpriteExitsFlag + y);
CODE_29A138:
    Dey();
    if (!N()) goto CODE_29A108;
    Sta(0x1CFF);
    Sta(0x7E3973);
    Sta(Ram::Level_ScreenFlashTimer);
    Sta(Ram::Level_Player_SpinningTimer);
    Sta(Ram::Level_ShakeLayer1Timer);
    Sta(Ram::Level_ShakeLayer1YOffset);
    Sta(Ram::Level_Player_DisableControlsTimer);
    Sta(Ram::Level_GenSpr_SpriteID);
    Sta(0x1CF1);
    Sta(0x1A45);
    Sta(0x0781);
    Sta(0x0780);
    LdyImm(0x2F);
CODE_29A162:
    Sta(0x1B10 + y);
    Dey();
    if (!N()) goto CODE_29A162;
    Sty(0x0561);
    Sta(0x058B);
    Sta(0x1B00);
    Sta(Ram::Level_Player_IsSwimmingFlag);
    Sta(0x0546);
    Sta(0x05FE);
    Sta(0x05FF);
    Sta(0x05FD);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    Sta(0x00);
    Tax();
    Tay();
    Iny();
    CODE_29A188();
}

// CODE_29A188 ($29A188; line 79838): the per-screen index -- $1B01+x is how
// many entries come before screen x+1 ($1B00+x = $FF for a screen with
// none) -- then the slots cleared and every column (or row) of the first
// screen spawned. Ends `PLA / PLA / RTS`: CODE_299A9E's own JSR return is
// thrown away, so CODE_299A9A's RTL follows at once.
void LevelEngine::CODE_29A188() {
CODE_29A188:
    Cpx(0x10);
    if (Z()) goto CODE_29A1CE;
    Lda(Ram::Level_SpriteListData + y);
    Cmp(0xFF);
    if (Z()) goto CODE_29A1B7;
    Lda(Ram::Level_IsVerticalLevelFlag);
    Php();
    Lda(0x1B41 + y);
    Plp();
    if (Z()) goto CODE_29A1A0;
    Lda(0x1B42 + y);
CODE_29A1A0:
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x01);
    CpxM(0x01);
    if (!Z()) goto CODE_29A1B7;
    IncM(0x00);
    Lda(0x00);
    Sta(0x1B01 + x);
    Iny();
    Iny();
    Iny();
    goto CODE_29A188;
CODE_29A1B7:
    Lda(0x00);
    Cpx(0x0F);
    if (Z()) goto CODE_29A1C0;
    Sta(0x1B01 + x);
CODE_29A1C0:
    CmpM(0x1B00 + x);
    if (!Z()) goto CODE_29A1CA;
    LdaImm(0xFF);
    Sta(0x1B00 + x);
CODE_29A1CA:
    Inx();
    goto CODE_29A188;
CODE_29A1CE:
    LdxImm(0x07);
CODE_29A1D0:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Dex();
    if (!N()) goto CODE_29A1D0;
    LdaImm(0x4F);
    Sta(0x071E);
    Lda(0x0560);
    Cmp(0x0A);
    if (!Z()) goto CODE_29A1EE;
    LdaImm(0x01);
    Sta(0x0665);
    LdaImm(0x47);
    Sta(0x0675);
CODE_29A1EE:
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_29A24A;
    Lda(0x0210);
    Pha();
    Lda(kDATA_21C699);
    Sec();
    SbcM(kDATA_21C699 + 0x01);
    Clc();
    AdcM(0x0210);
    And(0xF0);
    Sta(0x0D);
    Lda(0x12);
    Pha();
    AdcM(kDATA_21C699 + 0x02);
    Sta(0x0E);
    LdaImm(0x01);
    Sta(0x25);
    Lda(0x0210);
    Sec();
    Sbc(0x10);
    Sta(0x0210);
    if (C()) goto CODE_29A21F;
    DecM(0x12);
CODE_29A21F:
    Lda(0x0210);
    Adc(0x10);
    And(0xF0);
    Sta(0x0210);
    if (!C()) goto CODE_29A22D;
    IncM(0x12);
CODE_29A22D:
    CODE_299AE0();
    CODE_299AE0();
    Lda(0x0E);
    CmpM(0x12);
    if (!Z()) goto CODE_29A21F;
    Lda(0x0D);
    CmpM(0x0210);
    if (!Z()) goto CODE_29A21F;
    Pla();
    Sta(0x12);
    Pla();
    Sta(0x0210);
    // PLA / PLA: A is left with the return's high byte ($299AA0).
    LdaImm(0x9A);
    DiscardCallerReturn();
    return;
CODE_29A24A:
    Lda(0x0543);
    Pha();
    Clc();
    AdcM(kDATA_21C6AA);
    And(0xF0);
    Sta(0x0D);
    Lda(0x0542);
    Pha();
    Clc();
    AdcM(kDATA_21C6AB + 0x01);
    Sta(0x0E);
    LdaImm(0x00);
    Sta(0x25);
    Lda(0x0543);
    Sec();
    Sbc(0x10);
    Sta(0x0543);
    if (C()) goto CODE_29A272;
    DecM(0x0542);
CODE_29A272:
    Lda(0x0543);
    Adc(0x10);
    And(0xF0);
    Sta(0x0543);
    if (!C()) goto CODE_29A281;
    IncM(0x0542);
CODE_29A281:
    CODE_299DCD();
    CODE_299DCD();
    Lda(0x0E);
    CmpM(0x0542);
    if (!Z()) goto CODE_29A272;
    Lda(0x0D);
    CmpM(0x0543);
    if (!Z()) goto CODE_29A272;
    Pla();
    Sta(0x0542);
    Pla();
    Sta(0x0543);
    LdaImm(0x9A);  // PLA / PLA, as above
    DiscardCallerReturn();
}

// CODE_29A3C2 ($29A3C2; line 80117): a sprite drawn with two trailing
// copies of itself (the Roto-Discs, the Boo's stretch): the position history
// in $7FC532-$7FC57A, then the draw.
void LevelEngine::CODE_29A3C2() {
    Lda(0x7FC57A + x);
    if (!Z()) goto CODE_29A3DE;
    CODE_29A52D();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr05E_DoubleHorizontalCrossingRotoDisc);
    if (Z()) goto CODE_29A3DE;
    Cmp(Def::SpriteID_NorSpr060_DoubleClockwiseRotoDisc);
    if (Z()) goto CODE_29A3DE;
    Cmp(Def::SpriteID_NorSpr051_DoubleCounterclockwiseRotoDisc);
    if (Z()) goto CODE_29A3DE;
    Cmp(Def::SpriteID_NorSpr05F_DoubleVerticalCrossingRotoDisc);
    if (!Z()) goto CODE_29A3E8;
CODE_29A3DE:
    Lda(0x7FC57A + x);
    Eor(0x01);
    Sta(0x7FC57A + x);
CODE_29A3E8:
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr02F_Boo);
    if (Z()) { CODE_29A412(); return; }
    LdaImm(0x8C);
    Sta(0x01);
    Lda(0x0669 + x);
    if (Z()) goto CODE_29A3FE;
    Stz(0x03);
    LdaImm(0x88);
    goto CODE_29A404;
CODE_29A3FE:
    LdaImm(0xC0);
    Sta(0x03);
    LdaImm(0x8A);
CODE_29A404:
    Sta(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x0E);
    Ora(0x20);
    Sta(0x02);
    Tsb(0x03);
    CODE_29A452();
}

// CODE_29A412 ($29A412; line 80159): the Boo's tiles (hides its four
// normal OAM slots first).
void LevelEngine::CODE_29A412() {
    Rep(0x10);
    Ldy(0x00C6 + x);
    LdaImm(0xF0);
    Sta(Yd(0) + y);
    Sta(Yd(1) + y);
    Sta(Yd(2) + y);
    Sta(Yd(3) + y);
    Sep(0x10);
    Lda(0x0679 + x);
    if (Z()) goto CODE_29A42E;
    LdaImm(0x40);
CODE_29A42E:
    Ora(0x2A);
    Sta(0x02);
    Sta(0x03);
    LdaImm(0xAC);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_29A445;
    LdaImm(0xAA);
    Sta(0x02);
    goto CODE_29A4C0;
CODE_29A445:
    Lda(0x0669 + x);
    if (Z()) goto CODE_29A4C0;
    LdaImm(0xAE);
    Sta(0x00);
    LdaImm(0x84);
    Sta(0x01);
    CODE_29A452();
    return;
CODE_29A4C0:
    // CODE_29A452's tail, reached here by a branch: the sprite itself.
    Lda(0x00);
    Sta(0x0A);
    Lda(0x02);
    Sta(0x0B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0D);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0F);
    Rep(0x10);
    Ldy(0xC6 + x);
    CODE_29A4E2();
    Sep(0x10);
}

// CODE_29A452 ($29A452; line 80191): the two trailing copies (tile $01,
// properties $03; skipped in the history's phases 1/3 and 2/5), then the
// sprite (tile $00, properties $02).
void LevelEngine::CODE_29A452() {
    Lda(0x01);
    Sta(0x0A);
    Lda(0x03);
    Sta(0x0B);
    Lda(0x7FC572 + x);
    Cmp(0x01);
    if (Z()) goto CODE_29A48F;
    Cmp(0x03);
    if (Z()) goto CODE_29A48F;
    Lda(0x7FC53A + x);
    Sta(0x0C);
    Lda(0x7FC54A + x);
    Sta(0x0D);
    Lda(0x7FC55A + x);
    Sta(0x0E);
    Lda(0x7FC56A + x);
    Sta(0x0F);
    Rep(0x10);
    Ldy(0xC6 + x);
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    CODE_29A4E2();
    Sep(0x10);
CODE_29A48F:
    Lda(0x7FC572 + x);
    Cmp(0x02);
    if (Z()) goto CODE_29A4C0;
    Cmp(0x05);
    if (Z()) goto CODE_29A4C0;
    Lda(0x7FC532 + x);
    Sta(0x0C);
    Lda(0x7FC542 + x);
    Sta(0x0D);
    Lda(0x7FC552 + x);
    Sta(0x0E);
    Lda(0x7FC562 + x);
    Sta(0x0F);
    Rep(0x10);
    Ldy(0xC6 + x);
    Iny();
    Iny();
    Iny();
    Iny();
    CODE_29A4E2();
    Sep(0x10);
CODE_29A4C0:
    Lda(0x00);
    Sta(0x0A);
    Lda(0x02);
    Sta(0x0B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0D);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0F);
    Rep(0x10);
    Ldy(0xC6 + x);
    CODE_29A4E2();
    Sep(0x10);
}

// CODE_29A4E2 ($29A4E2; line 80262): one 16x16 tile at level position
// $0C/$0E, tile $0A, properties $0B, into OAM slot Y (16-bit).
void LevelEngine::CODE_29A4E2() {
    Rep(0x20);
    Lda(0x0C);
    Sec();
    SbcM(0x0210);
    Sta(0x0C);
    Lda(0x0E);
    Sec();
    SbcM(0x0216);
    Sta(0x0E);
    Sep(0x20);
    Lda(0x0C);
    Sta(Xd(0) + y);
    Lda(0x0E);
    Sta(Yd(0) + y);
    Lda(0x0A);
    Sta(Tl(0) + y);
    Lda(0x0B);
    Sta(Pr(0) + y);
    Lda(0x0F);
    if (!Z()) goto CODE_29A514;
    Lda(0x0E);
    Cmp(0xF0);
    if (!C()) goto CODE_29A519;
CODE_29A514:
    LdaImm(0xF0);
    Sta(Yd(0) + y);
CODE_29A519:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x0D);
    if (Z()) goto CODE_29A527;
    LdaImm(0x01);
CODE_29A527:
    Ora(0x02);
    Sta(Sz(0) + y);
}

// CODE_29A52D ($29A52D; line 80304): the history's step ($7FC572 counts
// down): when due, the positions shift back one and the current one goes
// in; the Boo steps every 6 frames, the rest every 5.
void LevelEngine::CODE_29A52D() {
    Lda(0x7FC572 + x);
    Dea();
    if (!N()) goto CODE_29A579;
    Lda(0x7FC532 + x);
    Sta(0x7FC53A + x);
    Lda(0x7FC542 + x);
    Sta(0x7FC54A + x);
    Lda(0x7FC552 + x);
    Sta(0x7FC55A + x);
    Lda(0x7FC562 + x);
    Sta(0x7FC56A + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x7FC532 + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x7FC542 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x7FC552 + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x7FC562 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr02F_Boo);
    if (!Z()) goto CODE_29A577;
    LdaImm(0x05);
    goto CODE_29A579;
CODE_29A577:
    LdaImm(0x04);
CODE_29A579:
    Sta(0x7FC572 + x);
}

// CODE_29D356 ($29D356; line 86268): the thunder flash (a 6-frame sequence
// started at random): the background colour and the rows of DATA_29D2FE's
// pointers (0 = keep).
void LevelEngine::CODE_29D356() {
    Phb();
    Phk(0x29);
    Plb();
    Lda(0x0356);
    if (!Z()) goto CODE_29D368;
    Lda(Ram::Global_RandomByte02);
    Cmp(0x06);
    if (C()) goto CODE_29D3AB;
    Stz(0x0356);
CODE_29D368:
    Lda(0x0356);
    if (!Z()) goto CODE_29D374;
    LdaImm(Def::Define_SMAS_Sound0060_Thunder);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x00);
CODE_29D374:
    Asl();
    And(0x0E);
    Tax();
    Rep(0x20);
    Lda(kDATA_29D34A + x);
    Sta(Pal(0x00));
    Lda(kDATA_29D2FE + x);
    Sta(0x00);
    LdyImm(0x00);
    Tyx();
CODE_29D388:
    LdaIndY(0x00);
    if (Z()) goto CODE_29D38F;
    Sta(Pal(0x08) + x);
CODE_29D38F:
    Inx();
    Inx();
    Iny();
    Iny();
    Tya();
    And(0x000F);
    if (!Z()) goto CODE_29D388;
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
    IncM(0x0356);
    Lda(0x0356);
    Cmp(0x06);
    if (!Z()) goto CODE_29D3AB;
    Stz(0x0356);
CODE_29D3AB:
    Plb();
}

// CODE_29D3C1 ($29D3C1; line 86326): the Koopa Kid battles' thunder -- a
// 20-frame ramp of colour $2F, started at random unless $07BE.
void LevelEngine::CODE_29D3C1() {
    Phb();
    Phk(0x29);
    Plb();
    Lda(0x0356);
    if (!Z()) goto CODE_29D3D8;
    Lda(0x07BE);
    if (!Z()) goto CODE_29D401;
    Lda(Ram::Global_RandomByte02);
    Cmp(0x05);
    if (C()) goto CODE_29D401;
    Stz(0x0356);
CODE_29D3D8:
    Lda(0x0356);
    if (!Z()) goto CODE_29D3E4;
    LdaImm(Def::Define_SMAS_Sound0060_Thunder);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x00);
CODE_29D3E4:
    And(0xFE);
    Tax();
    Rep(0x20);
    Lda(kDATA_29D3AD + x);
    Sta(Pal(0x2F));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
    IncM(0x0356);
    Lda(0x0356);
    Cmp(0x14);
    if (!Z()) goto CODE_29D401;
    Stz(0x0356);
CODE_29D401:
    Plb();
}

// CODE_29D713 ($29D713; line 86486): the per-level palette cycles picked by
// $0350 ($06, $14, $16/$1E, $17, $1C, $1D, $1F). Each block leaves A as
// its last colour's low byte, which the next block's CMP tests (retail).
void LevelEngine::CODE_29D713() {
    Phb();
    Phk(0x29);
    Plb();
    Lda(0x0350);
    Cmp(0x06);
    if (!Z()) goto CODE_29D74A;
    Lda(0x0356);
    Ina();
    Sta(0x0356);
    And(0x38);
    Lsr();
    Lsr();
    Lsr();
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Asl();
    Tax();
    Rep(0x20);
    Lda(kDATA_29D403 + x);
    Sta(Pal(0x17));
    Lda(kDATA_29D403 + 0x02 + x);
    Sta(Pal(0x18));
    Lda(kDATA_29D403 + 0x04 + x);
    Sta(Pal(0x19));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D74A:
    Cmp(0x14);
    if (!Z()) goto CODE_29D772;
    IncM(0x0356);
    Lda(0x0356);
    And(0x38);
    Lsr();
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_29D433 + x);
    Sta(0x00);
    LdyImm(0x00);
CODE_29D762:
    LdaIndY(0x00);
    Sta(Pal(0x20) + y);
    Iny();
    Iny();
    Cpy(0x20);
    if (!Z()) goto CODE_29D762;
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D772:
    Cmp(0x16);
    if (Z()) goto CODE_29D77A;
    Cmp(0x1E);
    if (!Z()) goto CODE_29D7A5;
CODE_29D77A:
    IncM(0x0356);
    Lda(0x0356);
    And(0x18);
    Tay();
    Lsr();
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_29D543 + y);
    Sta(Pal(0x18));
    Lda(kDATA_29D543 + 0x02 + y);
    Sta(Pal(0x19));
    Lda(kDATA_29D543 + 0x04 + y);
    Sta(Pal(0x1A));
    Lda(kDATA_29D543 + 0x06 + y);
    Sta(Pal(0x1B));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D7A5:
    Cmp(0x17);
    if (!Z()) goto CODE_29D7D1;
    IncM(0x0356);
    Lda(0x0356);
    And(0x38);
    Tay();
    Rep(0x20);
    Lda(kDATA_29D563 + y);
    Sta(Pal(0x27));
    Lda(kDATA_29D563 + 0x02 + y);
    Sta(Pal(0x28));
    Lda(kDATA_29D563 + 0x04 + y);
    Sta(Pal(0x29));
    Lda(kDATA_29D563 + 0x06 + y);
    Sta(Pal(0x2A));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D7D1:
    Cmp(0x1C);
    if (!Z()) goto CODE_29D815;
    IncM(0x0356);
    Lda(0x0356);
    And(0x30);
    Tay();
    Rep(0x20);
    for (uint32_t i = 0; i < 8; ++i) {
        Lda(kDATA_29D5A3 + i * 2 + y);
        Sta(Pal(0x28 + i));
    }
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D815:
    Cmp(0x1D);
    if (!Z()) goto CODE_29D859;
    IncM(0x0356);
    Lda(0x0356);
    And(0x30);
    Tay();
    Rep(0x20);
    for (uint32_t i = 0; i < 8; ++i) {
        Lda(kDATA_29D5E3 + i * 2 + y);
        Sta(Pal(0x21 + i));
    }
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D859:
    Cmp(0x1F);
    if (!Z()) goto CODE_29D8AD;
    IncM(0x0356);
    Lda(0x0356);
    And(0x38);
    Lsr();
    Lsr();
    Tax();
    Asl();
    Asl();
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_29D6A3 + x);
    Sta(Pal(0x21));
    Lda(kDATA_29D6B3 + x);
    Sta(Pal(0x27));
    Lda(kDATA_29D6C3 + x);
    Sta(Pal(0x28));
    Lda(kDATA_29D6D3 + x);
    Sta(Pal(0x2C));
    Lda(kDATA_29D6E3 + x);
    Sta(Pal(0x2D));
    Lda(kDATA_29D6F3 + x);
    Sta(Pal(0x2E));
    Lda(kDATA_29D703 + x);
    Sta(Pal(0x2F));
    LdxImm(0x00);
CODE_29D89A:
    Lda(kDATA_29D623 + y);
    Sta(Pal(0x15) + x);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpx(0x10);
    if (!Z()) goto CODE_29D89A;
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_29D8AD:
    Plb();
}

} // namespace Games::SMB3
