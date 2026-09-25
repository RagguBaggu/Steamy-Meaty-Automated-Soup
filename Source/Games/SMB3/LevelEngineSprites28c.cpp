// The level engine's routines, $28D8E7-$28EE84 (M5, the sprites; see LevelEngine.h):
// the rest of Boom Boom's Status02 (his state machine, the flying one's
// swoops, his drawing, the stomp and the goal sphere he leaves), and the
// Roto-Discs (their init, their circling and CODE_28EBD0, the aim-at-the-
// player speed split the Fire Chomp shares).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C12A = 0x21C12A;  // Boom Boom's X speed toward the player
constexpr uint32_t kDATA_21C12C = 0x21C12C;  // his dash speeds (+2: world 1's)
constexpr uint32_t kDATA_21C140 = 0x21C140;  // his slide's X speed caps
constexpr uint32_t kDATA_21C142 = 0x21C142;  // (after the second hit)
constexpr uint32_t kDATA_21C144 = 0x21C144;  // and its acceleration
constexpr uint32_t kDATA_21C146 = 0x21C146;  // (after the second hit)
constexpr uint32_t kDATA_21C148 = 0x21C148;  // his tiles per frame, left half
constexpr uint32_t kDATA_21C15E = 0x21C15E;  // and right half
constexpr uint32_t kDATA_21C174 = 0x21C174;  // the left half's Y offsets per frame
constexpr uint32_t kDATA_21C18A = 0x21C18A;  // and the right half's
constexpr uint32_t kDATA_21C1B0 = 0x21C1B0;  // the defeat stars' speeds
constexpr uint32_t kDATA_21C2F2 = 0x21C2F2;  // a Roto-Disc's acceleration
constexpr uint32_t kDATA_21C2FD = 0x21C2FD;  // its acceleration frame masks
constexpr uint32_t kDATA_21C301 = 0x21C301;  // its speed turn-around points
constexpr uint32_t kDATA_21C309 = 0x21C309;  // its starting Y speed (clockwise at +1)
// Bank $28.
constexpr uint32_t kDATA_28D8ED = 0x28D8ED;  // Boom Boom's states (dw)
constexpr uint32_t kDATA_28D978 = 0x28D978;  // his first slide's X speed
constexpr uint32_t kDATA_28DAA8 = 0x28DAA8;  // the flying one's states (dw)

} // namespace

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E7 ($28D8E7; line 115459):
// Boom Boom's state, through DATA_28D8ED.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E7() {
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    const uint8_t index = ExecutePtrAbsolute(kDATA_28D8ED);
    switch (index) {
        case 0: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8F9(); return;
        case 1: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92D(); return;
        case 2: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D930(); return;
        case 3: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9F2(); return;
        case 4: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB2D(); return;
        case 5: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC96(); return;
        default: DispatchOverrun("DATA_28D8ED", index);
    }
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8F9 ($28D8F9; line 115471):
// state 0 -- wait for the screen to scroll to him, then lock it, start the
// boss music and crouch.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8F9() {
    LdaImm(0x07);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(0x0210);
    Cmp(0x07);
    if (C()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92C(); return; }
    LdaImm(0x00);
    Sta(0x0210);
    LdyImm(0x00);
    Sty(Ram::Level_Player_XSpeed);
    Lda(0xA6);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92C(); return; }
    Sta(Ram::Level_PSwitchTimer);
    LdaImm(Def::LevelMusic_BossBattle);
    Sta(Ram::Global_MusicCh1);
    IncM(Ram::Level_DisableScrollingFlag);
    LdaImm(0x02);
    Sta(Ram::Level_Layer1VerticalScrollSetting);
    Sta(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D927();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D927 ($28D927; line 115491):
// crouch for $2F frames.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D927() {
    LdaImm(0x2F);
    Sta(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92C();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92C ($28D92C; line 115494): RTS.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92C() {}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92D ($28D92D; line 115497):
// state 1 -- straight on to state 2.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D92D() {
    IncM(Ram::NorSprXXX_BoomBoom_CurrentState + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D930 ($28D930; line 115501):
// state 2 -- run at the player, crouching every 256 frames.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D930() {
    Lda(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
    if (Z()) goto CODE_28D959;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C140 + y);
    if (Z()) goto CODE_28D949;
    Clc();
    AdcM(kDATA_21C144 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
CODE_28D949:
    IncM(Ram::NorSprXXX_BoomBoom_WaitBeforeCrouchSliding + x);
    Lda(Ram::NorSprXXX_BoomBoom_WaitBeforeCrouchSliding + x);
    if (!Z()) goto CODE_28D956;
    LdaImm(0x3F);
    Sta(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
CODE_28D956:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987();
    return;
CODE_28D959:
    IncM(Ram::NorSprXXX_BoomBoom_WaitBeforeCrouchSliding + x);
    Lda(Ram::NorSprXXX_BoomBoom_WaitBeforeCrouchSliding + x);
    if (!Z()) goto CODE_28D97A;
    LdaImm(0x3F);
    Sta(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Phx();
    Tyx();
    Lda(kDATA_28D978 + x);
    Plx();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D89A();  // JSL to a routine ending RTL
    return;
CODE_28D97A:
    And(0x3F);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987(); return; }
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C12A + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987 ($28D987; line 115545): the
// run animation (frames 0-5, a step every fourth count).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987() {
    Lda(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
    And(0x03);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D(); return; }
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Lda(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Cmp(0x06);
    if (!C()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D(); return; }
    LdaImm(0x00);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D ($28D99D; line 115555):
// gravity, the floor, bumping the ceiling (the block above him) and turning
// at a wall or the screen's edge.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);  // the sprite's level-collision bits
    And(0x04);
    if (Z()) goto CODE_28D9AB;
    CODE_278B67();
CODE_28D9AB:
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_28D9D5;
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x1F7B);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x1F7A);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Adc(0x0C);  // no CLC: the carry of the X sum above (retail)
    Sta(0x1F79);
    LdaImm(0x01);
    Sta(0x1F78);
    Lda(0x1F76);
    CODE_279583();
CODE_28D9D5:
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9ED(); return; }
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9DB();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9DB ($28D9DB; line 115584): turn
// around at the screen's edge.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9DB() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_28D9E7;
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Cmp(0x08);
    if (C()) return;  // CODE_28D9F1: RTS
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9ED();  // BCC, always
    return;
CODE_28D9E7:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Cmp(0xE0);
    if (!C()) return;  // CODE_28D9F1: RTS
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9ED();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9ED ($28D9ED; line 115596):
// reverse his X speed and facing.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9ED() {
    CODE_279906();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9F2 ($28D9F2; line 115601):
// state 3 (after the first hit) -- the high jumps; the flying Boom Boom flies.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9F2() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr04C_FlyingBoomBoom);
    if (!Z()) goto CODE_28D9FC;
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA87();
    return;
CODE_28D9FC:
    Lda(Ram::NorSprXXX_BoomBoom_WaitBeforeHighJump + x);
    if (Z()) goto CODE_28DA2E;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_28DA13;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_28DA13;
    if (!N()) goto CODE_28DA11;
    IncM(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::Level_NorSpr_XSpeed + x);
CODE_28DA11:
    DecM(Ram::Level_NorSpr_XSpeed + x);
CODE_28DA13:
    LdaImm(0x0B);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    DecM(Ram::NorSprXXX_BoomBoom_WaitBeforeHighJump + x);
    if (!Z()) goto CODE_28DA24;
    LdaImm(0xA0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA77();
CODE_28DA24:
    Lda(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
    if (Z()) return;
    CODE_27A7F0();
    return;
CODE_28DA2E:
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) goto CODE_28DA38;
    CODE_27A7F0();
CODE_28DA38:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA80(); return; }
    Lda(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
    if (Z()) goto CODE_28DA5D;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C140 + y);
    if (Z()) goto CODE_28DA5A;
    Clc();
    AdcM(kDATA_21C144 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
CODE_28DA5A:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA63();
    return;
CODE_28DA5D:
    Lda(Ram::Global_FrameCounter);
    And(0x3F);
    if (Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA77(); return; }
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA63();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA63 ($28DA63; line 115662): once
// every 128 frames, wind up a high jump ($18 frames, $30 in world 1).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA63() {
    Lda(Ram::Global_FrameCounter);
    Clc();
    Adc(0x1F);
    Asl();
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA80(); return; }
    LdaImm(0x18);
    Ldy(Ram::Global_CurrentWorld);
    if (!Z()) goto CODE_28DA73;
    Asl();
CODE_28DA73:
    Sta(Ram::NorSprXXX_BoomBoom_WaitBeforeHighJump + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA77 ($28DA77; line 115676): head
// for the player.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA77() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C12A + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA80();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA80 ($28DA80; line 115680): RTS.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA80() {}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA87 ($28DA87; line 115692): the
// flying Boom Boom -- accelerate toward the player, turn at the screen's
// edge, then its flying state through DATA_28DAA8.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DA87() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Phb();
    LdaImm(0x28);  // #DATA_28DA81>>16
    Pha();
    Plb();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(Abs(0xDA81) + y);  // DATA_28DA81: the X speed caps
    if (Z()) goto CODE_28DA9D;
    Clc();
    AdcM(Abs(0xDA83) + y);  // DATA_28DA83: +1/-1
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28DA9D:
    Plb();
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D9DB();
    Lda(Ram::NorSprXXX_BoomBoom_CurrentFlyingState + x);
    const uint8_t index = ExecutePtrAbsolute(kDATA_28DAA8);
    switch (index) {
        case 0: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAAC(); return;
        case 1: SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAED(); return;
        default: DispatchOverrun("DATA_28DAA8", index);
    }
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAAC ($28DAAC; line 115714):
// flying state 0 -- hover near the top, then swoop at the player.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAAC() {
    CODE_27A7F0();
    CODE_27A7E5();
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x10);
    if (!C()) goto CODE_28DABD;
    Iny();
CODE_28DABD:
    Phb();
    LdaImm(0x28);  // #DATA_28DA85>>16
    Pha();
    Plb();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    CmpM(Abs(0xDA85) + y);  // DATA_28DA85: the Y speed caps
    if (Z()) goto CODE_28DACF;
    Clc();
    AdcM(Abs(0xDA83) + y);  // DATA_28DA83
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28DACF:
    Plb();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x20);
    if (C()) goto CODE_28DAE9;
    IncM(Ram::NorSprXXX_BoomBoom_WaitBeforeSwooping + x);
    Lda(Ram::NorSprXXX_BoomBoom_WaitBeforeSwooping + x);
    if (!Z()) goto CODE_28DAE9;
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB6A();
    IncM(Ram::NorSprXXX_BoomBoom_CurrentFlyingState + x);
    LdaImm(0x18);
    Sta(Ram::NorSprXXX_BoomBoom_DeathFlashingTimer + x);
CODE_28DAE9:
    LdaImm(0x03);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB19();  // BNE, always
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAED ($28DAED; line 115748):
// flying state 1 -- the swoop, back to hovering below Y $50.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DAED() {
    Lda(Ram::NorSprXXX_BoomBoom_DeathFlashingTimer + x);
    if (Z()) goto CODE_28DAF8;
    LdaImm(0x0C);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    return;
CODE_28DAF8:
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x50);
    if (!C()) goto CODE_28DB17;
    LdaImm(0x00);
    Sta(Ram::NorSprXXX_BoomBoom_CurrentFlyingState + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    if (!Z()) goto CODE_28DB17;
    LdaImm(0x3F);
    Sta(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
CODE_28DB17:
    LdaImm(0x01);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB19();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB19 ($28DB19; line 115770): the
// wing flap (frames $0C-$11), a step when frame counter & A is 0.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB19() {
    AndM(Ram::Global_FrameCounter);
    if (!Z()) return;
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Lda(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Cmp(0x12);
    if (!C()) return;
    LdaImm(0x0C);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB2D ($28DB2D; line 115782):
// state 4 (after the second hit) -- faster dashes at the player.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB2D() {
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D987();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    Lda(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
    if (Z()) goto CODE_28DB53;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C142 + y);
    if (Z()) return;
    Clc();
    AdcM(kDATA_21C146 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
    return;
CODE_28DB53:
    Lda(Ram::Global_FrameCounter);
    And(0x1F);
    if (!Z()) return;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Global_CurrentWorld);
    if (!Z()) goto CODE_28DB64;
    Iny();
    Iny();
CODE_28DB64:
    Lda(kDATA_21C12C + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB6A ($28DB6A; line 115816): aim
// the swoop at the player at speed $20.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB6A() {
    LdaImm(0x20);
    CODE_28EBD0();
    Lda(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(0x01);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB78 ($28DB78; line 115825): RTS.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB78() {}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB79 ($28DB79; line 115828): draw
// Boom Boom -- CODE_279EE2 draws him 8 pixels right, then his outer columns
// (OAM entries 4-7 of his block) from the frame tables.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB79() {
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Lda(Ram::NorSprXXX_BoomBoom_WaitBeforeHighJump + x);
    if (Z()) goto CODE_28DB8B;
    IncM(Ram::Level_NorSpr_YPosLo + x);
    IncM(Ram::Level_NorSpr_YPosLo + x);
CODE_28DB8B:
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
    CODE_279EE2();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB78(); return; }
    Rep(0x10);
    Ldy(0xC6 + x);  // the sprite's OAM index (16-bit)
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Rep(0x20);
    Lda(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(0x1CEF);
    if (N()) goto CODE_28DBDA;
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C174 + x);
    Sta(OAMBuffer::YDisp(4) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(6) + y);
CODE_28DBDA:
    Lda(0x1CEF);
    And(0x10);
    if (!Z()) goto CODE_28DBF0;
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C18A + x);
    Sta(OAMBuffer::YDisp(5) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(7) + y);
CODE_28DBF0:
    Lda(kDATA_21C148 + x);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    Lda(kDATA_21C15E + x);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(7) + y);
    Lda(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(6) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Sta(OAMBuffer::XDisp(4) + y);
    Sta(OAMBuffer::XDisp(6) + y);
    Clc();
    Adc(0x18);
    Sta(OAMBuffer::XDisp(5) + y);
    Sta(OAMBuffer::XDisp(7) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(4) + y);
    Sta(OAMTileSizeBuffer::Slot(5) + y);
    Sta(OAMTileSizeBuffer::Slot(6) + y);
    Sta(OAMTileSizeBuffer::Slot(7) + y);
    Ply();
    Sep(0x10);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC4D ($28DC4D; line 115931): the
// player against Boom Boom -- a stomp costs him a state (in state 4 it
// starts the death flash); touching him in frame 7 (waiting) jumps to
// CODE_28EC8C with A = 7, whose ORA chain is then never 0, so it never
// hurts the player (retail).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC4D() {
    CODE_279B6C();
    Lda(0x0797 + x);  // set when the player touched the sprite
    if (Z()) return;  // CODE_28DC95
    Lda(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Cmp(0x07);
    if (!Z()) goto CODE_28DC60;
    CODE_28EC8C();
    return;
CODE_28DC60:
    Lda(Ram::Level_Player_YSpeed);
    if (N()) return;
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    Clc();
    Adc(0x07);
    CODE_278A94();
    LdaImm(0xD0);  // the USA arm (the PAL builds' is $C0)
    Sta(Ram::Level_Player_YSpeed);
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    IncM(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    Cmp(0x04);
    if (Z()) goto CODE_28DC90;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::NorSprXXX_BoomBoom_WaitBeforeHighJump + x);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
    LdaImm(0x30);
    Sta(Ram::NorSprXXX_BoomBoom_StunnedTimer + x);
    return;
CODE_28DC90:
    LdaImm(0x80);
    Sta(Ram::NorSprXXX_BoomBoom_DeathFlashingTimer + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC96 ($28DC96; line 115974):
// state 5 -- flash, then become the goal sphere.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC96() {
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Lda(Ram::NorSprXXX_BoomBoom_DeathFlashingTimer + x);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF4(); return; }
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCA3();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCA3 ($28DCA3; line 115980): turn
// Boom Boom into the goal sphere (A = its properties), with the smoke puff,
// the sound and the burst of stars.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCA3() {
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    LdaImm(Def::SpriteID_NorSpr04A_GoalSphere);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x04);
    Sta(0x1FE9 + x);
    LdaImm(0x01);
    Sta(Ram::Level_MExtSpr_SpriteID);
    Sta(Ram::Level_FreezeTimeLimitFlag);
    LdaImm(0x1F);
    Sta(Ram::Level_MExtSpr_Table7E1FAE);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_MExtSpr_YPosLo);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Php();
    Sec();
    SbcM(0x0210);
    Sta(Ram::Level_MExtSpr_XPosLo);
    Plp();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::NorSpr04A_GoalSphere_HasBeenCollectedFlag + x);
    Sta(Ram::NorSpr04A_GoalSphere_AnimationFrame + x);
    LdaImm(0xC8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(Def::Define_SMAS_Sound0063_GrabMysteryMushroom);
    Sta(Ram::Global_SoundCh3);
    CODE_28D551();
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF8();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF4 ($28DCF4; line 116018): the
// death flash.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF4() {
    Sta(Ram::NorSprXXX_BoomBoom_FlashingTimer + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF8 ($28DCF8; line 116022): eight
// small stars out of the sprite. `STA $06C7,x` indexes by the sprite slot
// (the loop's slot is Y), so it clears one byte eight times (retail).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCF8() {
    LdyImm(0x07);
CODE_28DCFA:
    LdaImm(Def::SpriteID_ExtSpr0D_SmallStar);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_Table7E06C7 + x);
    Lda(kDATA_21C1B0 + y);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Tya();
    Clc();
    Adc(0x02);
    And(0x07);
    Tax();
    Lda(kDATA_21C1B0 + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0x3F);
    Sta(Ram::Level_ExtSpr_Table7E06D1 + y);
    Ldx(0x9B);
    Dey();
    if (!N()) goto CODE_28DCFA;
}

// CODE_28EB1F ($28EB1F; line 77288): a Roto-Disc's speed -- move, then (per
// $4D's rate) accelerate X and Y back and forth between DATA_21C301's
// turn-around points, which is the circle.
void LevelEngine::CODE_28EB1F() {
    Lda(0x4D + x);
    if (Z()) return;  // CODE_28EB96
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(0x4D + x);
    Cmp(0x01);
    if (Z()) return;
    Lsr();
    Tay();
    IncM(0x1FD2 + x);
    Lda(0x1FD2 + x);
    AndM(kDATA_21C2FD + y);
    if (!Z()) return;
    Lda(0x4D + x);
    Sec();
    Sbc(0x02);
    Asl();
    And(0xFC);
    Pha();
    Clc();
    AdcM(0x0776 + x);
    Tay();
    Lda(0x4D + x);
    And(0x01);
    if (Z()) goto CODE_28EB53;
    Iny();
CODE_28EB53:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C301 + y);
    if (!Z()) goto CODE_28EB68;
    Pha();
    Lda(0x0776 + x);
    Eor(0x01);
    Sta(0x0776 + x);
    Tya();
    Eor(0x01);
    Tay();
    Pla();
CODE_28EB68:
    Clc();
    AdcM(kDATA_21C2F2 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Pla();
    Clc();
    AdcM(0x077B + x);
    Tay();
    Lda(0x4D + x);
    And(0x01);
    if (Z()) goto CODE_28EB7B;
    Iny();
CODE_28EB7B:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C301 + y);
    if (!Z()) goto CODE_28EB90;
    Pha();
    Lda(0x077B + x);
    Eor(0x01);
    Sta(0x077B + x);
    Tya();
    Eor(0x01);
    Tay();
    Pla();
CODE_28EB90:
    Clc();
    AdcM(kDATA_21C2F2 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// CODE_28EBD0 ($28EBD0; line 77386): split speed A into a Y speed ($00) and
// an X speed ($01) aimed at the player, by repeated addition of the smaller
// distance over the larger. X and Y are kept.
void LevelEngine::CODE_28EBD0() {
    Sta(0x01);
    Txa();
    Pha();
    Tya();
    Pha();
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Sty(0x02);
    Lda(0x0F);
    if (!N()) goto CODE_28EBE4;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28EBE4:
    Sta(0x0C);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Sty(0x03);
    Lda(0x0F);
    if (!N()) goto CODE_28EBF4;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28EBF4:
    Sta(0x0D);
    LdyImm(0x00);
    Lda(0x0D);
    CmpM(0x0C);
    if (C()) goto CODE_28EC07;
    Iny();
    Pha();
    Lda(0x0C);
    Sta(0x0D);
    Pla();
    Sta(0x0C);
CODE_28EC07:
    LdaImm(0x00);
    Sta(0x0B);
    Sta(0x00);
    Ldx(0x01);
CODE_28EC0F:
    Lda(0x0B);
    Clc();
    AdcM(0x0C);
    CmpM(0x0D);
    if (!C()) goto CODE_28EC1C;
    SbcM(0x0D);
    IncM(0x00);
CODE_28EC1C:
    Sta(0x0B);
    Dex();
    if (!Z()) goto CODE_28EC0F;
    Tya();
    if (Z()) goto CODE_28EC2E;
    Lda(0x00);
    Pha();
    Lda(0x01);
    Sta(0x00);
    Pla();
    Sta(0x01);
CODE_28EC2E:
    Lda(0x00);
    Ldy(0x02);
    if (Z()) goto CODE_28EC3A;
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x00);
CODE_28EC3A:
    Lda(0x01);
    Ldy(0x03);
    if (Z()) goto CODE_28EC46;
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x01);
CODE_28EC46:
    Pla();
    Tay();
    Pla();
    Tax();
}

// CODE_28EC8C ($28EC8C; line 77499): hurt the player unless A, dying, $0583
// or being behind Layer 1 says not to.
void LevelEngine::CODE_28EC8C() {
    OraM(Ram::Level_Player_DeathState);
    OraM(0x0583);
    OraM(Ram::Level_Player_BehindLayer1Flag);
    if (!Z()) return;  // CODE_28EC9B
    CODE_27A4C7();
}

// SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main ($28EDAD; line
// 77606): also $05E/$05F/$060's init. A clockwise disc: 3 pixels down and
// DATA_21C309+1's Y speed. The BNE always branches; if it did not, it would
// fall into the counterclockwise init.
void LevelEngine::SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main() {
    LdyImm(0x03);
    Lda(kDATA_21C309 + 1);
    if (!Z()) { CODE_28EDB9(); return; }
    SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main();
}

// SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status01 ($28EDB4; line
// 77620): the same address as $05B's init.
void LevelEngine::SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status01() {
    SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main();
}

// SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main ($28EDB4;
// line 77619): a counterclockwise disc: 2 pixels up and DATA_21C309's Y
// speed.
void LevelEngine::SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main() {
    LdyImm(0xFE);
    Lda(kDATA_21C309);
    CODE_28EDB9();
}

// CODE_28EDB9 ($28EDB9; line 77625): a Roto-Disc's init, A = Y speed and
// Y = the Y offset -- keep the pivot in $1CD7/$1CC8/$1CDC, start $30 pixels
// left of it, and the Y high byte in $0689.
void LevelEngine::CODE_28EDB9() {
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Sty(0x00);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_SubXPos + x);
    Sta(Ram::Level_NorSpr_SubYPos + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x1CD7 + x);
    Sec();
    Sbc(0x30);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x1CC8 + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x1CDC + x);
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0x00);
    Ldy(0x00);
    if (!N()) goto CODE_28EDEC;
    LdaImm(0xFF);
CODE_28EDEC:
    AdcM(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0689 + x);
}

// CODE_28EE84 ($28EE84; line 77737): a single Roto-Disc's frame -- circle
// (rate 6), interact with the player, then CODE_28EE93 (a label here: only
// the double discs' Status02 enters it) and the draw.
void LevelEngine::CODE_28EE84() {
    Lda(0x9C);
    if (!Z()) goto CODE_28EE9B;
    LdaImm(0x06);
    Sta(0x4D + x);
    CODE_28EB1F();
    CODE_279BC8();
    // CODE_28EE93:
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_279B70();
CODE_28EE9B:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    Sta(0x0669 + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Sta(0x0769 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_29A3C2();
}

// SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status02_Main ($28EE84; line
// 77734): CODE_28EE84.
void LevelEngine::SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status02_Main() {
    CODE_28EE84();
}

// SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status02_Main ($28EE84; line
// 77736): CODE_28EE84.
void LevelEngine::SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status02_Main() {
    CODE_28EE84();
}

} // namespace Games::SMB3
