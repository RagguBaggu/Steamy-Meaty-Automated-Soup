// The remaining sprites (M7 unit g), $28E742-$22BBD9: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h) -- the
// free Chain Chomp, the upside-down Podoboo, the Donut Block, the Fire
// Snake, the Throw Block, the whirlwind, Big Bertha, the water-hopping
// Cheep-Cheep, the air currents, the Lava Lotus, the boss projectile, the
// flying and green Cheep-Cheeps, the Lakitu, the sideways Piranha Plants
// and the Bloopers.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (every label here sits at its name).
//
// CODE_28ED19 (the Fire Snake and Nanny Blooper's shared state machine,
// M7d's) ends `PLA / PLA / JMP CODE_28E862` in two of its states, so it
// returns to its caller's caller: both call sites check Unwound().

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C1B8 = 0x21C1B8;
constexpr uint32_t kDATA_21C1BA = 0x21C1BA;
constexpr uint32_t kDATA_21C1BD = 0x21C1BD;
constexpr uint32_t kDATA_21C1C0 = 0x21C1C0;
constexpr uint32_t kDATA_21C1C5 = 0x21C1C5;
constexpr uint32_t kDATA_21C1CA = 0x21C1CA;
constexpr uint32_t kDATA_21C1CF = 0x21C1CF;
constexpr uint32_t kDATA_21C1D8 = 0x21C1D8;
constexpr uint32_t kDATA_21C1E1 = 0x21C1E1;
constexpr uint32_t kDATA_21C1E3 = 0x21C1E3;
constexpr uint32_t kDATA_21C1E5 = 0x21C1E5;
constexpr uint32_t kDATA_21C1E7 = 0x21C1E7;
constexpr uint32_t kDATA_21C1E9 = 0x21C1E9;
constexpr uint32_t kDATA_21C1ED = 0x21C1ED;
constexpr uint32_t kDATA_21C1EF = 0x21C1EF;
constexpr uint32_t kDATA_21C1F1 = 0x21C1F1;
constexpr uint32_t kDATA_21C1F3 = 0x21C1F3;
constexpr uint32_t kDATA_21C1F9 = 0x21C1F9;
constexpr uint32_t kDATA_21C1FB = 0x21C1FB;
constexpr uint32_t kDATA_21C1FD = 0x21C1FD;
constexpr uint32_t kDATA_21C27D = 0x21C27D;
constexpr uint32_t kDATA_21C285 = 0x21C285;
constexpr uint32_t kDATA_21C28D = 0x21C28D;
constexpr uint32_t kDATA_21C295 = 0x21C295;
constexpr uint32_t kDATA_21C29D = 0x21C29D;
constexpr uint32_t kDATA_21C29F = 0x21C29F;
constexpr uint32_t kDATA_21C2A1 = 0x21C2A1;
constexpr uint32_t kDATA_21C2A3 = 0x21C2A3;
constexpr uint32_t kDATA_21C2AB = 0x21C2AB;
constexpr uint32_t kDATA_21C2BB = 0x21C2BB;
constexpr uint32_t kDATA_21C2CB = 0x21C2CB;
constexpr uint32_t kDATA_21C2D3 = 0x21C2D3;
constexpr uint32_t kDATA_21C2D5 = 0x21C2D5;
constexpr uint32_t kDATA_21C2DC = 0x21C2DC;
constexpr uint32_t kDATA_21C2DE = 0x21C2DE;
constexpr uint32_t kDATA_21C2E2 = 0x21C2E2;
constexpr uint32_t kDATA_21C2E6 = 0x21C2E6;
constexpr uint32_t kDATA_21C2EA = 0x21C2EA;
constexpr uint32_t kDATA_21C2EE = 0x21C2EE;
constexpr uint32_t kDATA_21C2F0 = 0x21C2F0;
constexpr uint32_t kDATA_21C327 = 0x21C327;
constexpr uint32_t kDATA_21C329 = 0x21C329;
constexpr uint32_t kDATA_21C32D = 0x21C32D;
constexpr uint32_t kDATA_21C331 = 0x21C331;
constexpr uint32_t kDATA_21C333 = 0x21C333;
constexpr uint32_t kDATA_21C3EF = 0x21C3EF;
constexpr uint32_t kDATA_21C3F1 = 0x21C3F1;
constexpr uint32_t kDATA_21C3F5 = 0x21C3F5;
constexpr uint32_t kDATA_21C3F9 = 0x21C3F9;
constexpr uint32_t kDATA_21C401 = 0x21C401;
constexpr uint32_t kDATA_21C440 = 0x21C440;
constexpr uint32_t kDATA_21C442 = 0x21C442;
constexpr uint32_t kDATA_21C444 = 0x21C444;
constexpr uint32_t kDATA_21C44C = 0x21C44C;
constexpr uint32_t kDATA_21C44E = 0x21C44E;
// Bank $28.
constexpr uint32_t kDATA_28DD82 = 0x28DD82;  // the sideways plants' four states (dw)

// Tile numbers and OAM properties written as literals (the faithful path's
// identity mapping; each tile's pair is the next tile up).
constexpr uint8_t kWhirlwindLeafTile = 0xC6;           // top; $C7 below
constexpr uint8_t kWhirlwindLeafPropFront = 0x27;      // priority 2, palette 3
constexpr uint8_t kWhirlwindLeafPropBehind = 0x23;     // the far side of the spin, palette 1
constexpr uint8_t kSidewaysPlantStemTile = 0x84;       // $85 below
constexpr uint8_t kSidewaysPlantStemPalette = 0x02;    // ORed into the head's props (palette 1)
constexpr uint8_t kBigBerthaMouthTopTile = 0x92;       // $93 below
constexpr uint8_t kBigBerthaMouthBottomTileA = 0x8A;   // the swim frame's other half, $8B below
constexpr uint8_t kBigBerthaMouthBottomTileB = 0x90;   // $91 below
constexpr uint8_t kLakituDefeatedPropLeft = 0xA7;      // Y-flipped, priority 2, palette 3
constexpr uint8_t kLakituDefeatedPropRight = 0xE7;     // and X-flipped
constexpr uint8_t kLakituCloudTile = 0x1C;             // $1D below
constexpr uint8_t kLakituCloudPropLeft = 0x27;
constexpr uint8_t kLakituCloudPropRight = 0x67;        // X-flipped

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// SMB3_NorSpr04F_FreeChainChomp_Status02_Main ($28E742; line 116070): the free
// Chain Chomp -- hopping about on its own with its chain.
void LevelEngine::SMB3_NorSpr04F_FreeChainChomp_Status02_Main() {
    CODE_28D145();
    if (Z()) goto CODE_28E74B;
    CODE_28E91B();
    return;
CODE_28E74B:
    Lda(0x9C);
    if (Z()) goto CODE_28E753;
    CODE_28E999();
    return;
CODE_28E753:
    CODE_28E6F7();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_278B93();
    CODE_279B6C();
    Lda(0x9C);
    if (Z()) goto CODE_28E770;
    CODE_28E999();
    return;
CODE_28E770:
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28E7B2;
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28E785;
    Cmp(0x70);
    if (C()) goto CODE_28E78C;
CODE_28E785:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    Adc(0x06);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28E78C:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28E7B2;
    LdaImm(0x0C);
    Sta(0x0518 + x);
    CODE_278B67();
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    Tay();
    Lda(kDATA_21C2EE + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    Rol();
    And(0x01);
    Tay();
    Lda(kDATA_21C2F0 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28E7B2:
    CODE_28E862();
}

// SMB3_NorSpr053_UpsideDownPodoboo_Status01_Main ($28D0D6; line 116260): the
// upside-down Podoboo's init -- its starting height.
void LevelEngine::SMB3_NorSpr053_UpsideDownPodoboo_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::NorSpr053_UpsideDownPodoboo_InitialYPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::NorSpr053_UpsideDownPodoboo_InitialYPosHi + x);
}

// SMB3_NorSpr053_UpsideDownPodoboo_Status02_Main ($28D0DF; line 116275): the
// upside-down Podoboo -- the wait in the ceiling's lava, then the drop and the
// gravity pulling it back up.
void LevelEngine::SMB3_NorSpr053_UpsideDownPodoboo_Status02_Main() {
    Lda(Ram::NorSpr053_UpsideDownPodoboo_WaitBeforeNextJump + x);
    if (Z()) goto CODE_28D0EF;
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lsr();
    if (!Z()) goto CODE_28D0EE;
    LdaImm(0x58);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28D0EE:
    return;
CODE_28D0EF:
    Lda(0x9C);
    if (!Z()) goto CODE_28D140;
    CODE_279B70();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Eor(0x80);
    And(0x80);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_28D113;
    IncM(Ram::NorSpr053_UpsideDownPodoboo_AnimationFrame + x);
    Ldy(Ram::NorSpr053_UpsideDownPodoboo_AnimationFrame + x);
    Cpy(0x03);
    if (!Z()) goto CODE_28D113;
    Sta(Ram::NorSpr053_UpsideDownPodoboo_AnimationFrame + x);
CODE_28D113:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28D12B;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    CmpM(Ram::NorSpr053_UpsideDownPodoboo_InitialYPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    SbcM(Ram::NorSpr053_UpsideDownPodoboo_InitialYPosHi + x);
    if (C()) goto CODE_28D12B;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    Ora(0x40);
    Sta(Ram::NorSpr053_UpsideDownPodoboo_WaitBeforeNextJump + x);
CODE_28D12B:
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28D137;
    Cmp(0x91);
    if (!C()) goto CODE_28D13C;
CODE_28D137:
    Sec();
    Sbc(0x02);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28D13C:
    CODE_279BC4();
CODE_28D140:
    CODE_279EDE();
}

// SMB3_NorSpr054_DonutBlock_Status02_Main ($28D3DE; line 116339): the Donut
// Block -- shaking while stood on, then falling (as a sprite; CODE_28D44F puts
// the tile back).
void LevelEngine::SMB3_NorSpr054_DonutBlock_Status02_Main() {
    CODE_279BB8();
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28D406;
    CODE_279EBC();
    Lda(0x9C);
    if (!Z()) goto CODE_28D40B;
    Lda(Ram::NorSpr054_DonutBlock_IsFallingFlag + x);
    if (!Z()) goto CODE_28D425;
    CODE_27A313();
    Lda(0x0797 + x);
    if (!Z()) goto CODE_28D40C;
    Lda(0x0564);
    if (!Z()) goto CODE_28D40B;
    SMB3_NorSpr054_DonutBlock_Status02_CODE_28D44F();
CODE_28D406:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_28D40B:
    return;
CODE_28D40C:
    DecM(Ram::NorSpr054_DonutBlock_ShakingTimer + x);
    if (!Z()) goto CODE_28D414;
    IncM(Ram::NorSpr054_DonutBlock_IsFallingFlag + x);
    return;
CODE_28D414:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    Sta(0x06AB + x);
    Lda(0x0797 + x);
    if (Z()) goto CODE_28D424;
    SMB3_NorSpr054_DonutBlock_Status02_CODE_28D439();
CODE_28D424:
    return;
CODE_28D425:
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x40);
    if (!N()) goto CODE_28D433;
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_28D433:
    CODE_27A313();
    if (!C()) return;  // BCC CODE_28D44E: CODE_28D439's RTL
    SMB3_NorSpr054_DonutBlock_Status02_CODE_28D439();
}

// SMB3_NorSpr054_DonutBlock_Status02_CODE_28D439 ($28D439; line 116386): keep a
// falling player on top of the block.
void LevelEngine::SMB3_NorSpr054_DonutBlock_Status02_CODE_28D439() {
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_28D44E;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1F);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    LdaImm(0x00);
    Sta(0xA6);
CODE_28D44E:
    return;
}

// SMB3_NorSpr054_DonutBlock_Status02_CODE_28D44F ($28D44F; line 116401): the
// block-change request ($0564) that restores the donut tile at the sprite.
void LevelEngine::SMB3_NorSpr054_DonutBlock_Status02_CODE_28D44F() {
    LdaImm(0x0F);
    Sta(0x0564);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x01);
    Sta(0x052B);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(0x052A);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0528);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0529);
}

// SMB3_NorSpr059_FireSnake_Status02_Main ($28EC9C; line 116600): the Fire Snake
// -- its palette and frame cycle, the shared state machine (CODE_28ED19), then
// hops toward the player.
void LevelEngine::SMB3_NorSpr059_FireSnake_Status02_Main() {
    Lda(0x0565);
    Lsr();
    And(0x03);
    Tay();
    Lda(kDATA_21C329 + y);
    Sta(0x0679 + x);
    Lda(kDATA_21C32D + y);
    Sta(0x0669 + x);
    CODE_278B9B();
    CODE_28ED19();
    if (Unwound()) return;
    Lda(0x9C);
    if (Z()) goto CODE_28ECBE;
    SMB3_NorSpr059_FireSnake_Status02_CODE_28ECBA();
    return;
    // CODE_28ECBE (after CODE_28ECBA's RTL, reached only from here).
CODE_28ECBE:
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28ED11;
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28ECD3;
    Cmp(0x18);
    if (C()) goto CODE_28ECD5;
CODE_28ECD3:
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_28ECD5:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28ED11;
    Lda(0x06A6 + x);
    if (!Z()) goto CODE_28ED11;
    LdaImm(0x15);
    Sta(0x0518 + x);
    CODE_278B67();
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    Tay();
    Lda(kDATA_21C331 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Cpy(0x00);
    if (!Z()) goto CODE_28ED08;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x07);
    Tay();
    Lda(kDATA_21C333 + y);
    Sta(0x06A6 + x);
CODE_28ED08:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C327 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28ED11:
    CODE_28E862();
}

// SMB3_NorSpr059_FireSnake_Status02_CODE_28ECBA ($28ECBA; line 116614): the
// frozen Fire Snake -- just drawn. (The code after its RTL is Main's.)
void LevelEngine::SMB3_NorSpr059_FireSnake_Status02_CODE_28ECBA() {
    CODE_28E999();
}

// SMB3_NorSpr05C_ThrowBlock_Status02_Main ($28D000; line 116668): the thrown
// block -- gone at once, broken into bricks (CODE_28D2AC with A = 3) if on
// screen.
void LevelEngine::SMB3_NorSpr05C_ThrowBlock_Status02_Main() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28D010;
    LdaImm(0x03);
    CODE_28D2AC();
CODE_28D010:
    return;
}

// SMB3_NorSpr05D_Whirlwind_Status01_Main ($28E35F; line 116687): the
// whirlwind's init -- moving toward the player, $A5 frames to live.
void LevelEngine::SMB3_NorSpr05D_Whirlwind_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C1FB + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xA5);
    Sta(Ram::NorSpr05D_Whirlwind_DespawnTimer + x);
}

// SMB3_NorSpr05D_Whirlwind_Status02_Main ($28E36D; line 116703): the whirlwind
// -- its eight spinning leaf pairs, and the suction that catches and lifts the
// player.
void LevelEngine::SMB3_NorSpr05D_Whirlwind_Status02_Main() {
    CODE_279BC4();
    Lda(0x9C);
    if (!Z()) goto CODE_28E379;
    CODE_27A7F0();
CODE_28E379:
    Ldy(Ram::NorSpr05D_Whirlwind_DespawnTimer + x);
    if (!Z()) goto CODE_28E382;
    CODE_279BD0();
    return;
CODE_28E382:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_28E38A;
    DecM(Ram::NorSpr05D_Whirlwind_DespawnTimer + x);
CODE_28E38A:
    Cpy(0x40);
    if (C()) goto CODE_28E397;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    Adc(0x03);
    goto CODE_28E3A3;
CODE_28E397:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    And(0x07);
    Tay();
    Lda(kDATA_21C295 + y);
CODE_28E3A3:
    Sta(0x68 + x);
    Clc();
    AdcM(0x94 + x);
    Sta(0x94 + x);
    Sta(0x0E);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Tay();
    Lda(kDATA_21C28D + y);
    Sta(0x0C);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdxImm(0x07);
CODE_28E3BF:
    Stx(0x0F);
    SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E466();
    SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4E2();
    Dex();
    if (!N()) goto CODE_28E3BF;
    Ldx(0x9B);
    Lda(Ram::Level_Player_DeathState);
    OraM(0x0583);
    if (!Z()) goto CODE_28E408;
    Lda(Ram::NorSpr05D_Whirlwind_PlayerStuckInWhirlwindFlag + x);
    if (Z()) goto CODE_28E409;
    Lda(Ram::Global_FrameCounter);
    And(0x1F);
    Ora(0x20);
    Sta(Ram::Level_Player_SpinningTimer);
    LdyImm(0x00);
    Lda(Ram::Level_Player_YPosLo);
    Cmp(0x30);
    if (!C()) goto CODE_28E3EB;
    Iny();
CODE_28E3EB:
    Lda(Ram::NorSpr05D_Whirlwind_PlayerYAcceleration + x);
    CmpM(kDATA_21C29D + y);
    if (Z()) goto CODE_28E3FA;
    Clc();
    AdcM(kDATA_21C29F + y);
    Sta(Ram::NorSpr05D_Whirlwind_PlayerYAcceleration + x);
CODE_28E3FA:
    Sta(Ram::Level_Player_YSpeed);
    Stz(0x8B);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C2A1 + y);
    Sta(Ram::Level_Player_SuctionXOffset);
CODE_28E408:
    return;
CODE_28E409:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Tya();
    Sta(Ram::NorSpr05D_Whirlwind_SuctionDirection + x);
    if (Z()) goto CODE_28E41B;
    Lda(0x0F);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0F);
CODE_28E41B:
    Lda(0x0F);
    Cmp(0x10);
    if (C()) goto CODE_28E437;
    Lda(Ram::Level_Player_YPosLo);
    Cmp(0x70);
    if (!C()) goto CODE_28E437;
    IncM(Ram::NorSpr05D_Whirlwind_PlayerStuckInWhirlwindFlag + x);
    DecM(Ram::Level_Player_YPosLo);
    DecM(Ram::Level_Player_YPosLo);
    Sta(0xA6);
    LdaImm(0xE0);
    Sta(Ram::Level_Player_YSpeed);
    Sta(Ram::NorSpr05D_Whirlwind_PlayerYAcceleration + x);
CODE_28E437:
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Sty(0x00);
    Lda(kDATA_21C2A3 + y);
    Ldy(Ram::NorSpr05D_Whirlwind_SuctionDirection + x);
    if (!Z()) goto CODE_28E44D;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28E44D:
    Sta(Ram::Level_Player_SuctionXOffset);
    Lda(0x0F);
    Cmp(0x10);
    if (C()) goto CODE_28E465;
    Lda(Ram::Level_Player_YPosLo);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Level_Player_YSpeed);
    Clc();
    AdcM(kDATA_21C2AB + y);
    Sta(Ram::Level_Player_YSpeed);
CODE_28E465:
    return;
}

// SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E466 ($28E466; line 116845): one
// leaf's X/Y offsets ($09/$08) around the spiral from the sine table.
void LevelEngine::SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E466() {
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x0D);
    Lda(0x0E);
    Clc();
    AdcM(kDATA_21C285 + x);
    Sta(0x0E);
    Lda(0x0E);
    And(0x0F);
    Tay();
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_28E484;
    Tya();
    Eor(0xFF);
    Tay();
CODE_28E484:
    LdaImm(0x00);
    Cpy(0x10);
    if (Z()) goto CODE_28E493;
    Tya();
    And(0x0F);
    OraM(0x0D);
    Tay();
    Lda(kDATA_21C1FD + y);
CODE_28E493:
    Sta(0x09);
    Lda(0x0E);
    And(0x0F);
    Tay();
    Lda(0x0E);
    And(0x10);
    if (!Z()) goto CODE_28E4A4;
    Tya();
    Eor(0xFF);
    Tay();
CODE_28E4A4:
    LdaImm(0x00);
    Cpy(0x10);
    if (Z()) goto CODE_28E4BE;
    Tya();
    And(0x0F);
    OraM(0x0D);
    Tay();
    Lda(kDATA_21C1FD + y);
    Lsr();
    Lsr();
    Ldy(0x0C);
    Dey();
    if (Z()) goto CODE_28E4BE;
    Lsr();
    Dey();
    if (Z()) goto CODE_28E4BE;
CODE_28E4BE:
    Sta(0x08);
    Lda(0x0E);
    And(0x30);
    if (Z()) goto CODE_28E4DD;
    Cmp(0x10);
    if (Z()) goto CODE_28E4D1;
    Cmp(0x30);
    if (Z()) { SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4DE(); return; }
    SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4DE();
CODE_28E4D1:
    LdyImm(0x01);
CODE_28E4D3:
    Lda(0x0008 + y);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0008 + y);
CODE_28E4DD:
    return;
}

// SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4DE ($28E4DE; line 116921): negate
// $08 (the X half of CODE_28E466's quadrant fix).
void LevelEngine::SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4DE() {
    LdyImm(0x00);
    // BEQ CODE_28E4D3 (always taken), CODE_28E466's tail: negate $08.
    Lda(0x0008 + y);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0008 + y);
}

// SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4E2 ($28E4E2; line 116925): draw
// leaf pair X ($0F) on its frame's turn, in the sprite's own OAM or a free pair
// (CODE_27A19E).
void LevelEngine::SMB3_NorSpr05D_Whirlwind_Status02_CODE_28E4E2() {
    Ldy(0x9B);
    Lda(0x0068 + y);
    if (Z()) return;  // BEQ CODE_28E4DD (CODE_28E466's RTS)
    Lsr();
    And(0x07);
    Tay();
    Txa();
    AndM(kDATA_21C2CB + y);
    Sta(0x00);
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21C2CB + y);
    CmpM(0x00);
    if (!Z()) return;  // BNE CODE_28E4DD
    Cpx(0x06);
    if (!C()) goto CODE_28E508;
    CODE_27A19E();
    Ldx(0x9B);
    if (!N()) goto CODE_28E51A;
CODE_28E508:
    Rep(0x20);
    Txa();
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Ldx(0x9B);
    Clc();
    AdcM(0xC6 + x);
    Sta(0xD8);
    Sep(0x20);
CODE_28E51A:
    Lda(Ram::Global_FrameCounter);
    And(0x0F);
    Clc();
    AdcM(Ram::Level_NorSpr_OnScreenYPos + x);
    Ldx(0x0F);
    Clc();
    AdcM(kDATA_21C27D + x);
    Clc();
    AdcM(0x08);
    Sta(0x00);
    if (C()) goto CODE_28E596;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x07);
    Clc();
    AdcM(0x0F);
    Tax();
    Lda(kDATA_21C2BB + x);
    Clc();
    Ldx(0x9B);
    AdcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(0x09);
    Sta(0x01);
    CODE_28E708();
    if (C()) goto CODE_28E596;
    Rep(0x10);
    Ldy(0xD8);
    Lda(0x00);
    Sta(Yd(0x00) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x01) + y);
    Lda(0x01);
    Sta(Xd(0x00) + y);
    Sta(Xd(0x01) + y);
    LdaImm(kWhirlwindLeafTile);
    Sta(Tl(0x00) + y);
    Ina();
    Sta(Tl(0x01) + y);
    LdxImm(kWhirlwindLeafPropFront);
    Lda(0x0E);
    And(0x3F);
    Cmp(0x20);
    if (!C()) goto CODE_28E57B;
    LdxImm(kWhirlwindLeafPropBehind);
CODE_28E57B:
    Txa();
    Sta(Pr(0x00) + y);
    Sta(Pr(0x01) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0x00) + y);
    Sta(Sz(0x01) + y);
    Ply();
    Sep(0x10);
CODE_28E596:
    Ldx(0x0F);
}

// SMB3_NorSpr063_BigBertha_Status01_Main ($28E059; line 117243): Big Bertha's
// init -- underwater, and her home X.
void LevelEngine::SMB3_NorSpr063_BigBertha_Status01_Main() {
    IncM(0x06B7 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::NorSpr063_BigBertha_InitialXPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::NorSpr063_BigBertha_InitialXPosHi + x);
}

// SMB3_NorSpr063_BigBertha_Status02_Main ($28E067; line 117260): Big Bertha --
// swimming back and forth around home, opening her mouth to spit out a baby.
void LevelEngine::SMB3_NorSpr063_BigBertha_Status02_Main() {
    CODE_28D145();
    if (Z()) goto CODE_28E070;
    SMB3_NorSpr063_BigBertha_Status02_CODE_28E111();
    return;
CODE_28E070:
    CODE_28E6F7();
    SMB3_NorSpr063_BigBertha_Status02_CODE_28E111();
    CODE_279BC8();
    Lda(0x9C);
    if (!Z()) return;  // BNE to the init's RTL (CODE_28E066)
    IncM(Ram::NorSpr063_BigBertha_SwimmingAnimationCounter + x);
    CODE_279B70();
    CODE_27A7F0();
    CODE_27A7E5();
    LdyImm(0x02);
    Lda(Ram::Global_FrameCounter);
    And(0x40);
    if (Z()) goto CODE_28E096;
    LdyImm(0xFE);
CODE_28E096:
    Sty(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::NorSpr063_BigBertha_OpenMouthTimer + x);
    if (Z()) goto CODE_28E0BC;
    Cmp(0x01);
    if (!Z()) goto CODE_28E0AA;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28E0AF;
    SMB3_NorSpr063_BigBertha_Status02_CODE_28E221();
CODE_28E0AA:
    LdaImm(0x01);
    Sta(0x0669 + x);
CODE_28E0AF:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_28E0BB;
    if (!N()) goto CODE_28E0B9;
    IncM(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::Level_NorSpr_XSpeed + x);
CODE_28E0B9:
    DecM(Ram::Level_NorSpr_XSpeed + x);
CODE_28E0BB:
    return;
CODE_28E0BC:
    Lda(Ram::NorSpr063_BigBertha_SwimmingAnimationCounter + x);
    Lsr();
    if (!C()) goto CODE_28E110;
    Lda(Ram::NorSpr063_BigBertha_HorizontalMovementDirection + x);
    And(0x01);
    Tay();
    Lda(Ram::NorSpr063_BigBertha_InitialXPosLo + x);
    Clc();
    AdcM(kDATA_21C1E7 + y);
    Sta(0x01);
    Lda(Ram::NorSpr063_BigBertha_InitialXPosHi + x);
    AdcM(kDATA_21C1E9 + y);
    Sta(0x00);
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x01);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(0x00);
    if (!C()) goto CODE_28E0E5;
    Iny();
CODE_28E0E5:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C1E3 + y);
    if (Z()) goto CODE_28E0F7;
    Clc();
    AdcM(kDATA_21C1E1 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_28E0F7;
    IncM(Ram::NorSpr063_BigBertha_HorizontalMovementDirection + x);
CODE_28E0F7:
    CmpM(kDATA_21C1E5 + y);
    if (!Z()) goto CODE_28E110;
    Lda(Ram::NorSpr063_BigBertha_DelayOpeningMouthAgainTimer + x);
    if (!Z()) goto CODE_28E110;
    Lda(Ram::Global_RandomByte02 + x);
    if (!N()) goto CODE_28E110;
    LdaImm(0x26);
    Sta(Ram::NorSpr063_BigBertha_OpenMouthTimer + x);
    LdaImm(0x80);
    Sta(Ram::NorSpr063_BigBertha_DelayOpeningMouthAgainTimer + x);
CODE_28E110:
    return;
}

// SMB3_NorSpr063_BigBertha_Status02_CODE_28E111 ($28E111; line 117348): Big
// Bertha's draw -- the body, then her mouth's four tiles, flipped with her.
void LevelEngine::SMB3_NorSpr063_BigBertha_Status02_CODE_28E111() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    if (Z()) goto CODE_28E133;
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
CODE_28E133:
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    if (Z()) goto CODE_28E14A;
    Iny();
CODE_28E14A:
    Sty(0xD8);
    Stz(0xD9);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(kDATA_21C1ED + y);
    Sta(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x01);
    Sta(Xd(0x04) + y);
    Sta(Xd(0x05) + y);
    Sta(Xd(0x06) + y);
    Sta(Xd(0x07) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    LsrM(0x00);
    if (C()) goto CODE_28E17E;
    Pha();
    Sta(Yd(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x06) + y);
    Pla();
CODE_28E17E:
    LsrM(0x00);
    if (C()) goto CODE_28E18D;
    Adc(0x10);
    Sta(Yd(0x05) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x07) + y);
CODE_28E18D:
    Lda(Pr(0x00) + y);
    Sta(Pr(0x04) + y);
    Sta(Pr(0x05) + y);
    Sta(Pr(0x06) + y);
    Sta(Pr(0x07) + y);
    LdaImm(kBigBerthaMouthTopTile);
    Sta(Tl(0x04) + y);
    Ina();
    Sta(Tl(0x06) + y);
    Lda(Ram::NorSpr063_BigBertha_SwimmingAnimationCounter + x);
    Lsr();
    Lsr();
    Lsr();
    LdaImm(kBigBerthaMouthBottomTileA);
    if (C()) goto CODE_28E1B0;
    LdaImm(kBigBerthaMouthBottomTileB);
CODE_28E1B0:
    Sta(Tl(0x05) + y);
    Ina();
    Sta(Tl(0x07) + y);
    Lda(Pr(0x00) + y);
    And(0x80);
    if (Z()) goto CODE_28E1DA;
    Lda(Tl(0x04) + y);
    Pha();
    Lda(Tl(0x06) + y);
    Sta(Tl(0x04) + y);
    Pla();
    Sta(Tl(0x06) + y);
    Lda(Tl(0x05) + y);
    Pha();
    Lda(Tl(0x07) + y);
    Sta(Tl(0x05) + y);
    Pla();
    Sta(Tl(0x07) + y);
CODE_28E1DA:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) goto CODE_28E1FB;
    Lda(Yd(0x04) + y);
    Pha();
    Lda(Yd(0x05) + y);
    Sta(Yd(0x04) + y);
    Pla();
    Sta(Yd(0x05) + y);
    Lda(Yd(0x06) + y);
    Pha();
    Lda(Yd(0x07) + y);
    Sta(Yd(0x06) + y);
    Pla();
    Sta(Yd(0x07) + y);
CODE_28E1FB:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x1CEF);
    Ldx(0xD8);
    if (!Z()) goto CODE_28E20C;
    Rol();
    Rol();
CODE_28E20C:
    Rol();
    Rol();
    And(0x01);
    Sta(Sz(0x04) + y);
    Sta(Sz(0x05) + y);
    Sta(Sz(0x06) + y);
    Sta(Sz(0x07) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr063_BigBertha_Status02_CODE_28E221 ($28E221; line 117486): spawn
// the Baby Cheep (the mini boss bass, $48) into a free slot 0-4.
void LevelEngine::SMB3_NorSpr063_BigBertha_Status02_CODE_28E221() {
    LdyImm(0x04);
CODE_28E223:
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_28E22C;
    Dey();
    if (!N()) goto CODE_28E223;
    return;
CODE_28E22C:
    Tya();
    Tax();
    CODE_279C97();
    Ldx(0x9B);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(Def::SpriteID_NorSpr048_MiniBossBass);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Adc(0x0E);  // no CLC: the carry CODE_279C97 leaves (retail)
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    LdaImm(0x00);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (Z()) goto CODE_28E257;
    IncM(0x00);
CODE_28E257:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ldx(0x00);
    AdcM(kDATA_21C1F1 + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(kDATA_21C1EF + x);
    Sta(Ram::Level_NorSpr_XSpeed + y);
    Lda(kDATA_21C1F3 + x);
    Sta(Ram::Level_NorSpr_YXPPCCCT + y);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    LdaImm(0x01);
    Sta(0x1FE9 + y);
    Sta(0x06B7 + y);
    Txa();
    Sta(Ram::NorSpr048_MiniBossBass_SpriteSlotOfParent + y);
    LdaImm(0x30);
    Sta(Ram::NorSpr048_MiniBossBass_SwimTimer + y);
}

// SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status01_Main ($28E31C; line
// 117546): the hopping Cheep-Cheep's init -- moving toward the player.
void LevelEngine::SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C1F9 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status02_Main ($28E326; line
// 117560): the hopping Cheep-Cheep -- a jump out of the water, higher when the
// player is near.
void LevelEngine::SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status02_Main() {
    CODE_279BC4();
    CODE_28E6F7();
    CODE_279EBC();
    Lda(0x9C);
    if (!Z()) goto CODE_28E35E;
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_279B70();
    Lda(0x06B7 + x);
    if (Z()) goto CODE_28E355;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    LdyImm(0xD0);
    Lda(0x0F);
    Clc();
    Adc(0x40);
    Cmp(0x80);
    if (C()) goto CODE_28E353;
    LdyImm(0xA0);
CODE_28E353:
    Sty(Ram::Level_NorSpr_YSpeed + x);
CODE_28E355:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
CODE_28E35E:
    return;
}

// SMB3_NorSpr067_LavaLotus_Status01_Main ($28DF84; line 117715): the Lava
// Lotus's init -- the spawn timer, five fireballs.
void LevelEngine::SMB3_NorSpr067_LavaLotus_Status01_Main() {
    LdaImm(0xFF);
    Sta(Ram::NorSpr067_LavaLotus_FireballSpawnTimer + x);
    LdaImm(0x05);
    Sta(Ram::NorSpr067_LavaLotus_FireballIndex + x);
    IncM(0x06B7 + x);
}

// SMB3_NorSpr067_LavaLotus_Status02_Main ($28DE46; line 117731): the Lava Lotus
// -- opening and releasing its fireballs, one per $20 frames.
void LevelEngine::SMB3_NorSpr067_LavaLotus_Status02_Main() {
    CODE_28D145();
    if (!Z()) { SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97(); return; }
    CODE_279BC4();
    Lda(0x9C);
    if (!Z()) { SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97(); return; }
    CODE_279B70();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xE0);
    Cmp(0xE0);
    if (!Z()) goto CODE_28DE68;
    LdaImm(0xFF);
    Sta(Ram::NorSpr067_LavaLotus_FireballSpawnTimer + x);
    LdaImm(0x05);
    Sta(Ram::NorSpr067_LavaLotus_FireballIndex + x);
CODE_28DE68:
    DecM(Ram::NorSpr067_LavaLotus_FireballSpawnTimer + x);
    Lda(Ram::NorSpr067_LavaLotus_FireballSpawnTimer + x);
    Cmp(0x50);
    if (!C()) goto CODE_28DE8E;
    LdyImm(0x00);
    And(0x0C);
    if (Z()) goto CODE_28DE77;
    Iny();
CODE_28DE77:
    Tya();
    Sta(Ram::NorSpr067_LavaLotus_AnimationFrame + x);
    Lda(0x0565);
    And(0x1F);
    if (!Z()) goto CODE_28DE8B;
    Lda(Ram::NorSpr067_LavaLotus_FireballIndex + x);
    if (Z()) goto CODE_28DE8B;
    DecM(Ram::NorSpr067_LavaLotus_FireballIndex + x);
    SMB3_NorSpr067_LavaLotus_Status02_CODE_28DF2A();
CODE_28DE8B:
    SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97();
    return;
CODE_28DE8E:
    LdaImm(0x05);
    Sta(Ram::NorSpr067_LavaLotus_FireballIndex + x);
    LdaImm(0x02);
    Sta(Ram::NorSpr067_LavaLotus_AnimationFrame + x);
    SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97();
}

// SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97 ($28DE97; line 117773): the
// Lava Lotus's draw -- the body and its four-tile top.
void LevelEngine::SMB3_NorSpr067_LavaLotus_Status02_CODE_28DE97() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279F52();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0x20);
    Sta(0xD8);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    Adc(0x10);
    Sta(Xd(0x04) + y);
    Sta(Xd(0x05) + y);
    Sta(Xd(0x06) + y);
    Sta(Xd(0x07) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    LsrM(0x00);
    if (C()) goto CODE_28DED0;
    Sta(Yd(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x06) + y);
CODE_28DED0:
    LsrM(0x00);
    if (C()) goto CODE_28DEE0;
    Clc();
    Adc(0x08);
    Sta(Yd(0x05) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x07) + y);
CODE_28DEE0:
    Lda(Pr(0x00) + y);
    Ora(0x60);
    Sta(Pr(0x04) + y);
    Sta(Pr(0x05) + y);
    Sta(Pr(0x06) + y);
    Sta(Pr(0x07) + y);
    Lda(Ram::NorSpr067_LavaLotus_AnimationFrame + x);
    Tax();
    Lda(kDATA_21C1BA + x);
    Sta(Tl(0x04) + y);
    Ina();
    Sta(Tl(0x06) + y);
    Lda(kDATA_21C1BD + x);
    Sta(Tl(0x05) + y);
    Ina();
    Sta(Tl(0x07) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    Rol();
    Rol();
    Rol();
    Rol();
    And(0x01);
    Sta(Sz(0x04) + y);
    Sta(Sz(0x05) + y);
    Sta(Sz(0x06) + y);
    Sta(Sz(0x07) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr067_LavaLotus_Status02_CODE_28DF2A ($28DF2A; line 117844): release
// one fireball (extended sprite $0F) into a free extended slot.
void LevelEngine::SMB3_NorSpr067_LavaLotus_Status02_CODE_28DF2A() {
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28DF3A;
    LdyImm(0x07);
CODE_28DF32:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_28DF3B;
    Dey();
    if (!N()) goto CODE_28DF32;
CODE_28DF3A:
    return;
CODE_28DF3B:
    LdaImm(Def::SpriteID_ExtSpr0F_LavaLotusFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0xC0);
    Sta(0x0597 + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x07);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(Ram::NorSpr067_LavaLotus_FireballIndex + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Ldx(0x00);
    AdcM(kDATA_21C1C0 + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Pla();
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(kDATA_21C1CA + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(kDATA_21C1C5 + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0x01);
    Sta(0x06C7 + y);
    Ldx(0x9B);
    Txa();
    Sta(0x06BD + y);
}

// SMB3_NorSpr075_BossProjectile_Status01_Main ($22B000; line 118090): the boss
// projectile's init -- toward the player, the fire sound.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C3EF + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x02);
    Sta(0x68 + x);
    Sta(0x4D + x);
    LdaImm(Def::Define_SMAS_Sound0063_FireSpit);
    Sta(Ram::Global_SoundCh3);
}

// SMB3_NorSpr075_BossProjectile_Status02_Main ($22B015; line 118109): the boss
// projectile -- in state 2 the thrown shell (bouncing, then landing); otherwise
// CODE_22B0D2.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_Main() {
    Lda(0x68 + x);
    Cmp(0x02);
    if (Z()) goto CODE_22B01F;
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0D2();
    return;
CODE_22B01F:
    Lda(0x0518 + x);
    Cmp(0x01);
    if (!Z()) goto CODE_22B029;
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0AF();
CODE_22B029:
    Txa();
    And(0x03);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21C3F9 + y);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279BC4();
    CODE_279EBC();
    CODE_29FE8F();
    Lda(0x9C);
    if (!Z()) goto CODE_22B0AE;
    CODE_22D34B();
    CODE_279B6C();
    Lda(0x0797 + x);
    if (Z()) goto CODE_22B057;
    CODE_27A4C7();
CODE_22B057:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    And(0x01);
    Clc();
    Adc(0x05);
    Sta(0x0669 + x);
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(0x4D + x);
    if (!Z()) goto CODE_22B09F;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Clc();
    AdcM(0x077B + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    CODE_278B93();
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B0AE;
    Lda(0x077B + x);
    And(0x0F);
    Sta(0x06B3);
    CODE_278B67();
    IncM(0x4D + x);
    LdyImm(0xF0);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_22B09D;
    LdyImm(0x10);
CODE_22B09D:
    goto CODE_22B0AE;
CODE_22B09F:
    LdaImm(0x07);
    Sta(0x0669 + x);
    AslM(0x0679 + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    RorM(0x0679 + x);
CODE_22B0AE:
    return;
}

// SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0AF ($22B0AF; line 118186):
// the smoke puff where the projectile lands.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0AF() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    LdaImm(Def::SpriteID_ExtSpr16_SmokePuff);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x17);
    Sta(0x06C7 + y);
}

// SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0D2 ($22B0D2; line 118203):
// the landed projectile -- stomped or bouncing around the room off the walls.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_CODE_22B0D2() {
    CODE_279BC4();
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1BF();
    Lda(0x9C);
    OraM(0x0769 + x);
    if (!Z()) return;  // BNE CODE_22B0D1 (CODE_22B0AF's RTS)
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (Z()) goto CODE_22B0E9;
    IncM(0x1FD2 + x);
CODE_22B0E9:
    CODE_279B6C();
    Lda(0x0797 + x);
    if (Z()) goto CODE_22B122;
    Lda(0x68 + x);
    if (!Z()) goto CODE_22B11E;
    Lda(0x0769 + x);
    if (!Z()) goto CODE_22B11E;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_22B108;
    LdaImm(0x08);
    Ldy(Ram::Global_RandomByte02 + x);
    if (!N()) goto CODE_22B108;
    LdaImm(0xF8);
CODE_22B108:
    Sta(0x4D + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    Stz(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0xD0);  // the USA arm ($C0 is the PAL builds')
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x0C);
    Sta(0x0769 + x);
    goto CODE_22B122;
CODE_22B11E:
    CODE_27A4C7();
CODE_22B122:
    Lda(0x68 + x);
    if (!Z()) goto CODE_22B176;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Php();
    Lda(0x1FD2 + x);
    Lsr();
    Lsr();
    And(0x03);
    Plp();
    if (!N()) goto CODE_22B135;
    Eor(0x03);
CODE_22B135:
    Tay();
    Lda(kDATA_21C3F5 + y);
    Sta(0x0679 + x);
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x20);
    if (!N()) goto CODE_22B14C;
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_22B14C:
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_22B159;
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1B6();
CODE_22B159:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B172;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C3F1 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(0x4D + x);
    if (Z()) goto CODE_22B172;
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Stz(0x4D + x);
CODE_22B172:
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B19B();
    return;
CODE_22B176:
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_278B93();
    Ldy(Ram::Level_NorSpr_OnScreenYPos + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_22B18E;
    Cpy(0x08);
    if (!C()) goto CODE_22B198;
    if (C()) goto CODE_22B192;  // Note: This will always branch
CODE_22B18E:
    Cpy(0xF0);
    if (C()) goto CODE_22B198;
CODE_22B192:
    Lda(0xA7 + x);
    And(0x0C);
    if (Z()) { SMB3_NorSpr075_BossProjectile_Status02_CODE_22B19B(); return; }
CODE_22B198:
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1B6();
    SMB3_NorSpr075_BossProjectile_Status02_CODE_22B19B();
}

// SMB3_NorSpr075_BossProjectile_Status02_CODE_22B19B ($22B19B; line 118310):
// bounce off a wall or the screen's left/right edge.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_CODE_22B19B() {
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) goto CODE_22B1B1;
    Ldy(Ram::Level_NorSpr_OnScreenXPos + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_22B1AD;
    Cpy(0x08);
    if (!C()) goto CODE_22B1B1;
    if (C()) goto CODE_22B1B5;  // Note: This will always branch
CODE_22B1AD:
    Cpy(0xF0);
    if (!C()) goto CODE_22B1B5;
CODE_22B1B1:
    CODE_279906();
CODE_22B1B5:
    return;
}

// SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1B6 ($22B1B6; line 118329):
// reverse the Y speed.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1B6() {
    Lda(Ram::Level_NorSpr_YSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1BF ($22B1BF; line 118335):
// the projectile's draw.
void LevelEngine::SMB3_NorSpr075_BossProjectile_Status02_CODE_22B1BF() {
    Lda(0x68 + x);
    if (!Z()) goto CODE_22B1C8;
    CODE_279EBC();
    return;
CODE_22B1C8:
    Lda(0x1FD2 + x);
    Lsr();
    Lsr();
    And(0x03);
    Tay();
    Lda(kDATA_21C401 + y);
    Sta(0x0669 + x);
    CODE_279EDE();
}

// SMB3_NorSpr076_FlyingRedCheepCheep_Status02_Main ($22C064; line 118361): the
// flying Cheep-Cheep -- an arc under gravity.
void LevelEngine::SMB3_NorSpr076_FlyingRedCheepCheep_Status02_Main() {
    CODE_279BB8();
    Lda(0x9C);
    if (!Z()) goto CODE_22C080;
    IncM(0x68 + x);
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_278B93();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    CODE_279B70();
CODE_22C080:
    CODE_279BC4();
    SMB3_NorSpr076_FlyingRedCheepCheep_Status02_CODE_22C084();
}

// SMB3_NorSpr076_FlyingRedCheepCheep_Status02_CODE_22C084 ($22C084; line
// 118373): the Cheep-Cheeps' frame and draw.
void LevelEngine::SMB3_NorSpr076_FlyingRedCheepCheep_Status02_CODE_22C084() {
    Lda(0x68 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Ldy(0x0689 + x);
    if (Z()) goto CODE_22C093;
    Clc();
    Adc(0x03);
CODE_22C093:
    Sta(0x0669 + x);
    CODE_22D34B();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_22CBA6();
}

// SMB3_NorSpr077_GreenCheepCheep_Status02_Main ($22C0A1; line 118399): the
// green Cheep-Cheep -- swimming up and down, turning at its bounds or a wall.
void LevelEngine::SMB3_NorSpr077_GreenCheepCheep_Status02_Main() {
    Lda(0x0689 + x);
    // BEQ CODE_22C0A8 / BRA CODE_22C0A8: both fall through to the next line.

    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_22C0BD;
    Lda(0x0689 + x);
    if (Z()) goto CODE_22C0B9;
    LdaImm(0x05);
    Sta(0x0669 + x);
CODE_22C0B9:
    CODE_22CBA6();
    return;
CODE_22C0BD:
    CODE_279BB8();
    Lda(0x9C);
    if (!Z()) goto CODE_22C114;
    IncM(0x68 + x);
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_22C0E1;
    Lda(0x4D + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C44C + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C44E + y);
    if (!Z()) goto CODE_22C0E1;
    IncM(0x4D + x);
CODE_22C0E1:
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(0x0689 + x);
    if (!Z()) goto CODE_22C110;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x1CC8 + x);
    if (Z()) goto CODE_22C104;
    CmpM(0x1CCD + x);
    if (Z()) goto CODE_22C104;
    CODE_278B9B();
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22C110;
CODE_22C104:
    CODE_279906();
    CODE_27A7F0();
    CODE_27A7F0();
CODE_22C110:
    CODE_279B70();
CODE_22C114:
    CODE_279BCC();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_NorSpr076_FlyingRedCheepCheep_Status02_CODE_22C084();
}

// SMB3_NorSpr083_Lakitu_Status01_Main ($22BBC9; line 118582): Lakitu's init --
// the chase flag, its home height.
void LevelEngine::SMB3_NorSpr083_Lakitu_Status01_Main() {
    LdaImm(0x01);
    Sta(Ram::NorSpr083_Lakitu_ChasePlayerFlag);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::NorSpr083_Lakitu_InitialYPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::NorSpr083_Lakitu_InitialYPosHi + x);
}

// SMB3_NorSpr083_Lakitu_Status02_Main ($22BBD9; line 118599): Lakitu --
// defeated (falling, then off to respawn behind the camera) or chasing and
// throwing, and its cloud.
void LevelEngine::SMB3_NorSpr083_Lakitu_Status02_Main() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_22BC43;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Ora(0x80);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279EE2();
    Rep(0x10);
    Ldy(0xC6 + x);
    LdaImm(kLakituDefeatedPropLeft);
    Sta(Pr(0x00) + y);
    Sta(Pr(0x02) + y);
    LdaImm(kLakituDefeatedPropRight);
    Sta(Pr(0x01) + y);
    Sta(Pr(0x03) + y);
    Sep(0x10);
    Lda(0x9C);
    if (!Z()) goto CODE_22BC42;
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0x06B7 + x);
    if (!Z()) goto CODE_22BC11;
    DecM(Ram::Level_NorSpr_YSpeed + x);
CODE_22BC11:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Cmp(0x02);
    if (N()) goto CODE_22BC42;
    Lda(0x0210);
    Sec();
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x12);
    Sbc(0x02);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(Ram::NorSpr083_Lakitu_InitialYPosLo + x);
    Pha();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::NorSpr083_Lakitu_InitialYPosHi + x);
    Pha();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    CODE_279C97();
    Pla();
    Sta(Ram::NorSpr083_Lakitu_InitialYPosHi + x);
    Pla();
    Sta(Ram::NorSpr083_Lakitu_InitialYPosLo + x);
CODE_22BC42:
    return;
CODE_22BC43:
    Lda(0x9C);
    if (!Z()) goto CODE_22BCB0;
    Lda(Ram::NorSpr083_Lakitu_ChasePlayerFlag);
    if (!Z()) goto CODE_22BC50;
    CODE_279BC4();
CODE_22BC50:
    CODE_279B70();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::NorSpr083_Lakitu_ChasePlayerFlag);
    if (!Z()) goto CODE_22BC61;
    Tya();
    Eor(0x01);
    Tay();
CODE_22BC61:
    Sty(Ram::NorSpr083_Lakitu_HorizontalMovementDirection + x);
    IncM(Ram::NorSpr083_Lakitu_FrameCounter + x);
    Lda(Ram::NorSpr083_Lakitu_FrameCounter + x);
    And(0x01);
    if (!Z()) goto CODE_22BC7A;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C442 + y);
    if (Z()) goto CODE_22BC7A;
    Clc();
    AdcM(kDATA_21C440 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22BC7A:
    LdaImm(0x7F);
    Ldy(0x0563);
    if (!Z()) goto CODE_22BC83;
    LdaImm(0x3F);
CODE_22BC83:
    AndM(Ram::NorSpr083_Lakitu_FrameCounter + x);
    if (!Z()) goto CODE_22BC92;
    Lda(Ram::NorSpr083_Lakitu_ChasePlayerFlag);
    if (Z()) goto CODE_22BC92;
    LdaImm(0x1F);
    Sta(Ram::NorSpr083_Lakitu_PreparingToThrowTimer + x);
CODE_22BC92:
    Ldy(Ram::NorSpr083_Lakitu_PreparingToThrowTimer + x);
    Dey();
    if (!Z()) goto CODE_22BC9B;
    SMB3_NorSpr083_Lakitu_Status02_CODE_22BD74();
CODE_22BC9B:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Pha();
    Lda(0x0781);
    Asl();
    Asl();
    Asl();
    Asl();
    AdcM(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7F0();
    Pla();
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22BCB0:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Xba();
    if (!N()) goto CODE_22BCC7;
    Eor(0xFF);
    Ina();
CODE_22BCC7:
    Cmp(0x02);
    if (!C()) goto CODE_22BCCE;
    SMB3_NorSpr083_Lakitu_Status02_CODE_22BD73();
    return;
CODE_22BCCE:
    CODE_22CBA0();
    LdaImm(0xF6);
    Sta(0x00);
    Lda(Ram::NorSpr083_Lakitu_PreparingToThrowTimer + x);
    if (Z()) goto CODE_22BCEC;
    Cmp(0x10);
    if (!C()) goto CODE_22BCFC;
    Sbc(0x10);
    Lsr();
    Eor(0x07);
    Clc();
    Adc(0x01);
    Sbc(0x10);
    Sta(0x00);
    goto CODE_22BCFC;
CODE_22BCEC:
    Lda(Ram::NorSpr083_Lakitu_FrameCounter + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x03);
    Tax();
    Lda(kDATA_21C444 + x);
    Ldx(0x9B);
    Sta(0x00);
CODE_22BCFC:
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Yd(0x00) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22BD13;
    Clc();
    AdcM(0x00);
    Sta(Yd(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x06) + y);
CODE_22BD13:
    Lda(Yd(0x01) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22BD26;
    Clc();
    AdcM(0x00);
    Sta(Yd(0x05) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x07) + y);
CODE_22BD26:
    Lda(Xd(0x00) + y);
    Sta(Xd(0x04) + y);
    Sta(Xd(0x06) + y);
    Lda(Xd(0x01) + y);
    Sta(Xd(0x05) + y);
    Sta(Xd(0x07) + y);
    LdaImm(kLakituCloudTile);
    Sta(Tl(0x04) + y);
    Sta(Tl(0x05) + y);
    Ina();
    Sta(Tl(0x06) + y);
    Sta(Tl(0x07) + y);
    LdaImm(kLakituCloudPropLeft);
    Sta(Pr(0x04) + y);
    Sta(Pr(0x06) + y);
    LdaImm(kLakituCloudPropRight);
    Sta(Pr(0x05) + y);
    Sta(Pr(0x07) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Sz(0x00) + y);
    Sta(Sz(0x04) + y);
    Sta(Sz(0x06) + y);
    Lda(Sz(0x01) + y);
    Sta(Sz(0x05) + y);
    Sta(Sz(0x07) + y);
    Sep(0x10);
    SMB3_NorSpr083_Lakitu_Status02_CODE_22BD73();
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Main ($28DD40; line 116426): the
// right-facing sideways plant's init ($57's): $10 right, then Entry2.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Main() {
    LdaImm(0x10);
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Entry2();
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Entry2 ($28DD47; line 116431):
// the left-facing one's ($56's): its pipe's X in $68, 7 lower.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Entry2() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x01);
    Sta(0x68 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x07);
    Sta(Ram::Level_NorSpr_YPosLo + x);
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_Main ($28DD56; line 116452): the
// sideways Piranha Plants -- the draw, the bite animation, the in-and-out
// states.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_Main() {
    CODE_279BC4();
    SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDBE();
    CODE_279B70();
    Lda(0x9C);
    if (!Z()) goto CODE_28DD79;
    IncM(0x1FD2 + x);
    Lda(0x1FD2 + x);
    LdyImm(0x00);
    And(0x08);
    if (Z()) goto CODE_28DD72;
    Iny();
CODE_28DD72:
    Tya();
    Sta(0x0669 + x);
    SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD7A();
CODE_28DD79:
    return;
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD7A ($28DD7A; line
// 116471): the four states (DATA_28DD82).
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD7A() {
    Lda(0x4D + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_28DD82); i) {
    case 0: SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDB6(); return;
    case 1: SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD8A(); return;
    case 2: SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDA9(); return;
    case 3: SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD97(); return;
    default: DispatchOverrun("DATA_28DD82", i);
    }
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD8A ($28DD8A; line
// 116482): state 1: sliding left ($F0) until $19 short of home ($68).
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD8A() {
    Lda(0x68 + x);
    Sec();
    Sbc(0x19);
    CmpM(Ram::Level_NorSpr_XPosLo + x);
    if (C()) goto CODE_28DDAE;
    LdaImm(0xF0);
    // BNE CODE_28DDA2 (always taken), CODE_28DD97's tail: move.
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7F0();
    return;
CODE_28DDAE:
    // CODE_28DDA9's tail: the next state, $38 frames.
    IncM(0x4D + x);
    LdaImm(0x38);
    Sta(0x0518 + x);
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD97 ($28DD97; line
// 116491): state 3: sliding back right ($10) to home.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DD97() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x01);
    CmpM(0x68 + x);
    if (C()) goto CODE_28DDAE;
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7F0();
    return;
CODE_28DDAE:
    // CODE_28DDA9's tail.
    IncM(0x4D + x);
    LdaImm(0x38);
    Sta(0x0518 + x);
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDA9 ($28DDA9; line
// 116503): state 2: the wait at the far end.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDA9() {
    Lda(0x0518 + x);
    if (!Z()) return;  // BNE CODE_28DDBD (CODE_28DDB6's RTS)
    IncM(0x4D + x);
    LdaImm(0x38);
    Sta(0x0518 + x);
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDB6 ($28DDB6; line
// 116512): state 0: the wait at home.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDB6() {
    Lda(0x0518 + x);
    if (!Z()) return;
    // BEQ CODE_28DDAE (always taken), CODE_28DDA9's tail.
    IncM(0x4D + x);
    LdaImm(0x38);
    Sta(0x0518 + x);
}

// SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDBE ($28DDBE; line
// 116520): the sideways plant's draw -- the head, then the stem's two tiles.
void LevelEngine::SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_CODE_28DDBE() {
    LdaImm(0x10);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(Def::SpriteID_NorSpr056_LeftFacingSidewaysPiranhaPlant);
    if (Z()) goto CODE_28DDC9;
    LdaImm(0x50);
CODE_28DDC9:
    Sta(0x0679 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_28DDE0;
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
CODE_28DDE0:
    CODE_279EBC();
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdyImm(0x00);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_28DDF5;
    Iny();
CODE_28DDF5:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(kDATA_21C1B8 + y);
    Sta(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x01);
    Sta(Xd(0x04) + y);
    Sta(Xd(0x05) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    LsrM(0x00);
    if (C()) goto CODE_28DE1D;
    Sta(Yd(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(0x05) + y);
CODE_28DE1D:
    Lda(Pr(0x00) + y);
    And(0xFC);
    Ora(kSidewaysPlantStemPalette);
    Sta(Pr(0x04) + y);
    Sta(Pr(0x05) + y);
    LdaImm(kSidewaysPlantStemTile);
    Sta(Tl(0x04) + y);
    Ina();
    Sta(Tl(0x05) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0x04) + y);
    Sta(Sz(0x05) + y);
    Sep(0x10);
}

// SMB3_NorSprXXX_Blooper_Status01_Main ($28E599; line 117034): the Bloopers'
// init -- four babies.
void LevelEngine::SMB3_NorSprXXX_Blooper_Status01_Main() {
    LdaImm(0x04);
    Sta(Ram::NorSprXXX_Blooper_NumberOfTrailingMiniBloopers + x);
    CODE_28E7CE();
}

// SMB3_NorSprXXX_Blooper_Status02_Main ($28E5A2; line 117050): the Bloopers
// ($61/$62/$6A) -- the swim-up pulses and sinking, the Nanny launching her
// babies.
void LevelEngine::SMB3_NorSprXXX_Blooper_Status02_Main() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr062_Blooper);
    if (!Z()) goto CODE_28E5BC;
    CODE_279BC4();
    Lda(0x9C);
    if (Z()) goto CODE_28E5B6;
    CODE_279EDE();
    return;
CODE_28E5B6:
    CODE_279B70();
    goto CODE_28E5C7;
CODE_28E5BC:
    CODE_28ED19();
    if (Unwound()) return;
    Lda(0x9C);
    if (Z()) goto CODE_28E5C7;
    CODE_28E999();
    return;
CODE_28E5C7:
    Lda(Ram::NorSprXXX_Blooper_WaitBeforeShootingMiniBloopers + x);
    if (Z()) goto CODE_28E5DE;
    Sta(Ram::NorSprXXX_Blooper_FlashingTimer + x);
    Cmp(0x01);
    if (!Z()) goto CODE_28E5DB;
    LdaImm(0x00);
    Sta(Ram::NorSprXXX_Blooper_NumberOfTrailingMiniBloopers + x);
    SMB3_NorSprXXX_Blooper_Status02_CODE_28E6AB();
CODE_28E5DB:
    SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2();
    return;
CODE_28E5DE:
    Lda(Ram::NorSprXXX_Blooper_CurrentMovementState + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C2D3 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C2D5 + y);
    if (!Z()) goto CODE_28E5F2;
    IncM(Ram::NorSprXXX_Blooper_CurrentMovementState + x);
CODE_28E5F2:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (Z()) goto CODE_28E5FD;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28E5FD:
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28E61A;
    Txa();
    Lsr();
    if (!C()) goto CODE_28E60E;
    LdyImm(0x00);
    Lda(0xBD);
    if (!Z()) goto CODE_28E60C;
    Iny();
CODE_28E60C:
    goto CODE_28E612;
CODE_28E60E:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
CODE_28E612:
    Lda(kDATA_21C2DC + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    LdaImm(0x00);
CODE_28E61A:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) goto CODE_28E62A;
    CODE_27A7F0();
CODE_28E62A:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Pha();
    Cmp(0x08);
    if (N()) goto CODE_28E654;
    Lda(Ram::Level_Player_YPosLo);
    Pha();
    Sbc(0x17);  // no SEC: CMP #$08 fell through with the carry set
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_Player_YPosHi);
    Pha();
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Pla();
    Sta(Ram::Level_Player_YPosHi);
    Pla();
    Sta(Ram::Level_Player_YPosLo);
    Dey();
    if (Z()) goto CODE_28E650;
    Pla();
    LdaImm(0x08);
    Pha();
CODE_28E650:
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28E654:
    Lda(0xA7 + x);
    And(0x0C);
    if (!Z()) goto CODE_28E667;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28E663;
    Lda(0x06B7 + x);
    if (Z()) goto CODE_28E667;
CODE_28E663:
    CODE_27A7E5();
CODE_28E667:
    Pla();
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_279BC4();
    LdaImm(0x01);
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28E675;
    Lsr();
CODE_28E675:
    Sta(0x0669 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr062_Blooper);
    if (Z()) {
        // CODE_28E6A6 (after CODE_28E6A2's RTL): the plain Blooper's draw.
        CODE_279EDE();
        return;
    }
    Cmp(Def::SpriteID_NorSpr06A_LaunchingBlooperNanny);
    if (!Z()) { SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2(); return; }
    IncM(Ram::NorSprXXX_Blooper_SpawnNewMiniBlooperTimer + x);
    Lda(Ram::NorSprXXX_Blooper_SpawnNewMiniBlooperTimer + x);
    And(0x3F);
    if (!Z()) { SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2(); return; }
    Lda(Ram::NorSprXXX_Blooper_NumberOfTrailingMiniBloopers + x);
    Cmp(0x04);
    if (!Z()) goto CODE_28E69F;
    LdaImm(0x40);
    Sta(Ram::NorSprXXX_Blooper_WaitBeforeShootingMiniBloopers + x);
    if (!Z()) { SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2(); return; }
CODE_28E69F:
    IncM(Ram::NorSprXXX_Blooper_NumberOfTrailingMiniBloopers + x);
    SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2();
}

// SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2 ($28E6A2; line 117189): the Nanny
// Blooper's draw.
void LevelEngine::SMB3_NorSprXXX_Blooper_Status02_CODE_28E6A2() {
    CODE_28E91B();
}

// SMB3_NorSprXXX_Blooper_Status02_CODE_28E6AB ($28E6AB; line 117197): launch
// the four babies (extended sprite $14) diagonally.
void LevelEngine::SMB3_NorSprXXX_Blooper_Status02_CODE_28E6AB() {
    LdaImm(0x03);
    Sta(0x00);
CODE_28E6AF:
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    LdaImm(Def::SpriteID_ExtSpr14_MiniBlooper);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Ldx(0x00);
    Lda(kDATA_21C2DE + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(kDATA_21C2E2 + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(kDATA_21C2E6 + x);
    Sta(Ram::ExtSpr14_MiniBlooper_VerticalMovementDirection + y);
    Lda(kDATA_21C2EA + x);
    Sta(Ram::ExtSpr14_MiniBlooper_HorizontalMovementDirection + y);
    LdaImm(0xFF);
    Sta(Ram::ExtSpr14_MiniBlooper_DespawnTimer + y);
    Ldx(0x9B);
    DecM(0x00);
    if (!N()) goto CODE_28E6AF;
}

// SMB3_NorSpr0XX_AirCurrent_Status02_Main ($28DF90; line 117598): the air
// currents ($65/$66) -- pushing the player's Y speed, and a bubble every $10
// frames.
void LevelEngine::SMB3_NorSpr0XX_AirCurrent_Status02_Main() {
    CODE_279BC4();
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    OraM(0x9C);
    if (!Z()) goto CODE_28DFFC;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x08);
    Cmp(0x20);
    if (C()) goto CODE_28DFF1;
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr066_DownwardsAirCurrent);
    if (Z()) goto CODE_28DFBD;
    Lda(0x0F);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0F);
    Dey();
CODE_28DFBD:
    Cpy(0x00);
    if (!Z()) goto CODE_28DFF1;
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr066_DownwardsAirCurrent);
    if (!Z()) goto CODE_28DFDC;
    Lda(Ram::Level_Player_YSpeed);
    Cmp(0x3B);
    if (!N()) goto CODE_28DFF1;
    Clc();
    AdcM(kDATA_21C1D8 + y);
    goto CODE_28DFEB;
CODE_28DFDC:
    Lda(Ram::Level_Player_HitCeilingFlag);
    if (!Z()) goto CODE_28DFF1;
    Lda(Ram::Level_Player_YSpeed);
    Cmp(0xC4);
    if (N()) goto CODE_28DFF1;
    Clc();
    AdcM(kDATA_21C1CF + y);
CODE_28DFEB:
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0x01);
    Sta(0xA6);
CODE_28DFF1:
    IncM(0x68 + x);
    Lda(0x68 + x);
    And(0x0F);
    if (!Z()) goto CODE_28DFFC;
    SMB3_NorSpr0XX_AirCurrent_Status02_CODE_28DFFD();
CODE_28DFFC:
    return;
}

// SMB3_NorSpr0XX_AirCurrent_Status02_CODE_28DFFD ($28DFFD; line 117658): the
// current's bubble (extended sprite $0E).
void LevelEngine::SMB3_NorSpr0XX_AirCurrent_Status02_CODE_28DFFD() {
    LdyImm(0x01);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
    Tya();
    if (N()) goto CODE_28E046;
    LdaImm(0x28);
    Sta(0x06D1 + y);
    LdaImm(Def::SpriteID_ExtSpr0E_Bubble);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
    Sty(0x00);
    Tya();
    AdcM(Ram::Global_RandomByte02 + y);  // no CLC (retail)
    And(0x17);
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Ldy(0x00);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr066_DownwardsAirCurrent);
    if (Z()) goto CODE_28E047;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sbc(0x08);  // no SEC: the CMP's carry, clear for $65 (retail: $09 up)
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x80);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
CODE_28E046:
    return;
CODE_28E047:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Adc(0x03);  // no CLC: the CMP's carry is set here, so $04 down
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x7F);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
}

} // namespace Games::SMB3
