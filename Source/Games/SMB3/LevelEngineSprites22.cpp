// The level engine's routines, $20F5A6-$2AFDFA (M5, the sprites; see LevelEngine.h):
// the item-card and reserve-item helpers in bank $20, and in bank $22 the
// Hammer and Boomerang Bros, the hopping red Goomba and the Paragoomba, the
// Koopas/Goombas/Buzzy Beetle/Spiny (their shared Status01 and Status02),
// the Koopa-shell and giant-enemy drawing, the generic 16x16 sprite draw
// (CODE_22CBA0 and its entries), and the throne room (CODE_22F000); plus
// CODE_23D83B and CODE_2AFDFA.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Members that share an address (the
// Status01/Status02 entry labels stacked on one body) call the one that
// holds the body.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21AE78 = 0x21AE78;
constexpr uint32_t kDATA_21B509 = 0x21B509;
constexpr uint32_t kDATA_21B744 = 0x21B744;
constexpr uint32_t kDATA_21C383 = 0x21C383;
constexpr uint32_t kDATA_21C405 = 0x21C405;
constexpr uint32_t kDATA_21C40F = 0x21C40F;
constexpr uint32_t kDATA_21C411 = 0x21C411;
constexpr uint32_t kDATA_21C414 = 0x21C414;
constexpr uint32_t kDATA_21C41A = 0x21C41A;
constexpr uint32_t kDATA_21C41C = 0x21C41C;
constexpr uint32_t kDATA_21C41E = 0x21C41E;
constexpr uint32_t kDATA_21C420 = 0x21C420;
constexpr uint32_t kDATA_21C43A = 0x21C43A;
constexpr uint32_t kDATA_21C448 = 0x21C448;
constexpr uint32_t kDATA_21C44A = 0x21C44A;
constexpr uint32_t kDATA_21C450 = 0x21C450;  // the Homing Bill's turn: X speed step per direction
constexpr uint32_t kDATA_21C452 = 0x21C452;  // and the X speed that ends the turn
constexpr uint32_t kDATA_21C454 = 0x21C454;  // and its facing ($0679)
constexpr uint32_t kDATA_21C456 = 0x21C456;
constexpr uint32_t kDATA_21C45A = 0x21C45A;
constexpr uint32_t kDATA_21C45C = 0x21C45C;
constexpr uint32_t kDATA_21C45E = 0x21C45E;
constexpr uint32_t kDATA_21C463 = 0x21C463;
constexpr uint32_t kDATA_21C468 = 0x21C468;
constexpr uint32_t kDATA_21C474 = 0x21C474;
constexpr uint32_t kDATA_21C476 = 0x21C476;
constexpr uint32_t kDATA_21CF0D = 0x21CF0D;
constexpr uint32_t kDATA_21CF15 = 0x21CF15;
constexpr uint32_t kDATA_21CF1D = 0x21CF1D;
constexpr uint32_t kDATA_21CF25 = 0x21CF25;
constexpr uint32_t kDATA_21CF2D = 0x21CF2D;
constexpr uint32_t kDATA_21CF30 = 0x21CF30;
constexpr uint32_t kDATA_21FBE1 = 0x21FBE1;
constexpr uint32_t kDATA_21FBF1 = 0x21FBF1;
constexpr uint32_t kDATA_21FBFD = 0x21FBFD;
constexpr uint32_t kDATA_21FC00 = 0x21FC00;
constexpr uint32_t kDATA_21FC07 = 0x21FC07;
constexpr uint32_t kDATA_21FC0E = 0x21FC0E;
constexpr uint32_t kDATA_21FC15 = 0x21FC15;
constexpr uint32_t kDATA_21FC6D = 0x21FC6D;
constexpr uint32_t kDATA_21FCC5 = 0x21FCC5;
constexpr uint32_t kDATA_21FCD5 = 0x21FCD5;
constexpr uint32_t kDATA_21FD0D = 0x21FD0D;
constexpr uint32_t kDATA_21FD45 = 0x21FD45;
constexpr uint32_t kDATA_21FD5B = 0x21FD5B;
constexpr uint32_t kDATA_22B23A = 0x22B23A;
constexpr uint32_t kDATA_22BF4E = 0x22BF4E;
constexpr uint32_t kDATA_22F08F = 0x22F08F;
constexpr uint32_t kDATA_22F3BD = 0x22F3BD;
constexpr uint32_t kDATA_2AFDEA = 0x2AFDEA;
constexpr uint32_t kThroneRoomTextBoxStripeImage = 0x21FA41;
constexpr uint32_t kThroneRoomToadTextBoxWindowRowIndex = 0x21FAD1;
constexpr uint32_t kThroneRoomToadText_TopHalf = 0x21FAD9;

} // namespace

// CODE_20F5A7 ($20F5A6; line 10363): queue the stripe that draws item card Y in the status bar.
void LevelEngine::CODE_20F5A7() {
    Sty(0x02);
    Lda(IndividualPlayerData::CardSlots(0) + y);
    Asl();
    Tax();
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Rep(0x20);
    Lda(kDATA_21CF0D + x);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    Lda(kDATA_21CF15 + x);
    Sta(StripeImageUploadTable::LowByte(3) + y);
    Lda(kDATA_21CF1D + x);
    Sta(StripeImageUploadTable::LowByte(6) + y);
    Lda(kDATA_21CF25 + x);
    Sta(StripeImageUploadTable::LowByte(7) + y);
    Sep(0x20);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_20F5D4;
    LdxImm(0x23);
CODE_20F5D4:
    Lda(0x02);
    Stx(0x02);
    Sec();
    SbcM(0x02);
    Tax();
    Lda(kDATA_21CF2D + x);
    Sta(StripeImageUploadTable::HighByte(0) + y);
    Lda(kDATA_21CF30 + x);
    Sta(StripeImageUploadTable::HighByte(4) + y);
    LdaImm(0x0F);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Sta(StripeImageUploadTable::LowByte(4) + y);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(1) + y);
    Sta(StripeImageUploadTable::LowByte(5) + y);
    LdaImm(0x03);
    Sta(StripeImageUploadTable::HighByte(1) + y);
    Sta(StripeImageUploadTable::HighByte(5) + y);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(8) + y);
    Tya();
    Clc();
    Adc(0x10);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_20F60D ($20F60C; line 10411): add item card A (shifting the row left when all three are full).
void LevelEngine::CODE_20F60D() {
    Pha();
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_20F615;
    LdyImm(0x23 /* SMB3_IndividualPlayerData[$01].ReserveSlots-SMB3_I */);
CODE_20F615:
    Lda(IndividualPlayerData::CardSlots(0) + y);
    if (Z()) goto CODE_20F630;
    Iny();
    Cpy(0x03);
    if (Z()) goto CODE_20F623;
    Cpy(0x26 /* SMB3_IndividualPlayerData[$01].ReserveSlots-SMB3_I */);
    if (!Z()) goto CODE_20F615;
CODE_20F623:
    Lda(0x1D9A + y);
    Sta(0x1D99 + y);
    Lda(0x1D9B + y);
    Sta(0x1D9A + y);
    Dey();
CODE_20F630:
    Pla();
    Sta(IndividualPlayerData::CardSlots(0) + y);
}

// SMB3_AddNewItemToReserveInventory_Main ($20F634; line 10438): put item A in the first empty reserve slot.
void LevelEngine::SMB3_AddNewItemToReserveInventory_Main() {
    Pha();
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_20F63D;
    LdyImm(0x23 /* SMB3_IndividualPlayerData[$01].ReserveSlots-SMB3_I */);
CODE_20F63D:
    LdxImm(0x1B /* SMB3_IndividualPlayerData[$00].CardSlots-SMB3_Indi */);
CODE_20F63F:
    Lda(IndividualPlayerData::ReserveSlots(0) + y);
    if (Z()) goto CODE_20F648;
    Iny();
    Dex();
    if (!Z()) goto CODE_20F63F;
CODE_20F648:
    Pla();
    Sta(IndividualPlayerData::ReserveSlots(0) + y);
}

// SMB3_NorSpr081_HammerBro_Status01_Main ($22B1DB; line 22307): the Hammer Bro's init (a mini-chest spawn becomes the map sprite's prize ID).
void LevelEngine::SMB3_NorSpr081_HammerBro_Status01_Main() {
    Lda(Ram::Level_GenSpr_SpriteID);
    Cmp(Def::SpriteID_GenSpr07_SpawnMiniChest);
    if (!Z()) { CODE_22B1F8(); return; }
    Ldy(Ram::Overworld_OWSprIDBeingEntered);
    Lda(kDATA_21C405 + y);
    Cmp(Def::SpriteID_NorSpr081_HammerBro);
    if (Z()) { CODE_22B1F9(); return; }
    Sta(Ram::Level_NorSpr_SpriteID + x);
    DecM(Ram::Level_NorSpr_CurrentStatus + x);
}

// SMB3_NorSpr082_BoomerangBro_Status01_Main ($22B1F3; line 22323): the Boomerang Bro's init.
void LevelEngine::SMB3_NorSpr082_BoomerangBro_Status01_Main() {
    Lda(Ram::Global_RandomByte02 + x);
    Sta(Ram::NorSpr082_BoomerangBro_CurrentState + x);
    CODE_22B1F8();  // falls into it
}

// CODE_22B1F8 ($22B1F8; line 22327).
void LevelEngine::CODE_22B1F8() {}

// CODE_22B1F9 ($22B1F9; line 22332).
void LevelEngine::CODE_22B1F9() {
    Lda(Ram::Global_RandomByte02 + x);
    Sta(Ram::NorSpr081_HammerBro_WaitBeforeReadyingHammer + x);
}

// SMB3_NorSpr082_BoomerangBro_Status02_Main ($22B200; line 22340): the Boomerang Bro's frame.
void LevelEngine::SMB3_NorSpr082_BoomerangBro_Status02_Main() {
    CODE_279BC4();
    CODE_22B32C();
    Lda(0x9C);
    if (!Z()) { CODE_22B1F8(); return; }
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_279B6C();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B21E;
    CODE_278B67();
CODE_22B21E:
    Lda(Ram::Global_FrameCounter);
    And(0x0F);
    if (!Z()) goto CODE_22B22E;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C40F + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
CODE_22B22E:
    CODE_22B232();
}

// CODE_22B232 ($22B232; line 22363): the Boomerang Bro's state, through DATA_22B23A.
void LevelEngine::CODE_22B232() {
    Lda(Ram::NorSpr082_BoomerangBro_CurrentState + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B23A); i) {
        case 0x00: CODE_22B242(); return;
        case 0x01: CODE_22B255(); return;
        case 0x02: CODE_22B242(); return;
        case 0x03: CODE_22B251(); return;
        default: DispatchOverrun("DATA_22B23A", i);
    }
}

// CODE_22B242 ($22B242; line 22374).
void LevelEngine::CODE_22B242() {
    Lda(Ram::NorSpr082_BoomerangBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B24E;
    IncM(Ram::NorSpr082_BoomerangBro_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::NorSpr082_BoomerangBro_PhaseTimer + x);
CODE_22B24E:
    Stz(Ram::Level_NorSpr_XSpeed + x);
}

// CODE_22B251 ($22B251; line 22384).
void LevelEngine::CODE_22B251() {
    LdaImm(0xF8);
    if (!Z()) { CODE_22B257(); return; }
    CODE_22B255();  // falls into it
}

// CODE_22B255 ($22B255; line 22388).
void LevelEngine::CODE_22B255() {
    LdaImm(0x08);
    CODE_22B257();  // falls into it
}

// CODE_22B257 ($22B257; line 22390).
void LevelEngine::CODE_22B257() {
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::NorSpr082_BoomerangBro_WalkingFrameCounter + x);
    IncM(Ram::NorSpr082_BoomerangBro_WalkingFrameCounter + x);
    Lda(Ram::Global_FrameCounter);
    if (!Z()) goto CODE_22B26A;
    Lda(Ram::Global_RandomByte02 + x);
    if (!N()) goto CODE_22B26A;
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22B26A:
    Lda(Ram::NorSpr082_BoomerangBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B276;
    IncM(Ram::NorSpr082_BoomerangBro_CurrentState + x);
    LdaImm(0x10);
    Sta(Ram::NorSpr082_BoomerangBro_PhaseTimer + x);
CODE_22B276:
    Lda(Ram::NorSpr082_BoomerangBro_WaitBeforeReadyingBoomerang + x);
    IncM(Ram::NorSpr082_BoomerangBro_WaitBeforeReadyingBoomerang + x);
    And(0xBF);
    Cmp(0x1F);
    if (!Z()) goto CODE_22B28A;
    LdaImm(0x0F);
    Sta(Ram::NorSpr082_BoomerangBro_ThrowAnimationTimer + x);
    CODE_22B3A3();
CODE_22B28A:
    return;  // RTS
}

// SMB3_NorSpr081_HammerBro_Status02_Main ($22B28B; line 22421): the Hammer Bro's frame: walk, jump through floors, throw.
void LevelEngine::SMB3_NorSpr081_HammerBro_Status02_Main() {
    CODE_279BC4();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C41A + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(0x9C);
    if (Z()) goto CODE_22B2A0;
    CODE_22B32C(); return;
CODE_22B2A0:
    IncM(Ram::NorSpr081_HammerBro_HorizontalMovementTimer + x);
    LdyImm(0x06);
    Lda(Ram::NorSpr081_HammerBro_HorizontalMovementTimer + x);
    And(0x40);
    if (!Z()) goto CODE_22B2AC;
    LdyImm(0xFA);
CODE_22B2AC:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) goto CODE_22B2B8;
    Sta(Ram::NorSpr081_HammerBro_WalkingFrameCounter + x);
    if (Z()) goto CODE_22B2EF;
CODE_22B2B8:
    Lda(Ram::NorSpr081_HammerBro_PassThroughGroundTimer + x);
    if (!Z()) goto CODE_22B2EF;
    IncM(Ram::NorSpr081_HammerBro_WalkingFrameCounter + x);
    CODE_278B67();
    Lda(Ram::NorSpr081_HammerBro_WaitBeforeJumping + x);
    if (!Z()) goto CODE_22B2EF;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3E);
    Adc(0xC0);
    Sta(Ram::NorSpr081_HammerBro_WaitBeforeJumping + x);
    LdyImm(0x02);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    if (N()) goto CODE_22B2E4;
    LdyImm(0x00);
    Cmp(0x30);
    if (!C()) goto CODE_22B2E4;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x02);
    Tay();
CODE_22B2E4:
    Lda(kDATA_21C411 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(kDATA_21C414 + y);
    Sta(Ram::NorSpr081_HammerBro_PassThroughGroundTimer + x);
CODE_22B2EF:
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_279B6C();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_22B303;
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
CODE_22B303:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (Z()) goto CODE_22B30C;
    IncM(Ram::NorSpr081_HammerBro_WaitBeforeReadyingHammer + x);
CODE_22B30C:
    LdyImm(0x3F);
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B316;
    LdyImm(0x1F);
CODE_22B316:
    Tya();
    AndM(Ram::NorSpr081_HammerBro_WaitBeforeReadyingHammer + x);
    Cmp(0x1F);
    if (!Z()) { CODE_22B32C(); return; }
    Lda(Ram::NorSpr081_HammerBro_ThrowAnimationTimer + x);
    if (!Z()) { CODE_22B32C(); return; }
    LdaImm(0x0F);
    Sta(Ram::NorSpr081_HammerBro_ThrowAnimationTimer + x);
    CODE_22B366();
    CODE_22B32C();  // falls into it
}

// CODE_22B32C ($22B32C; line 22499): the Bros' pose and drawing (8 pixels lower).
void LevelEngine::CODE_22B32C() {
    LdyImm(0x00);
    Lda(Ram::NorSpr081_HammerBro_WalkingFrameCounter + x);
    And(0x10);
    if (Z()) goto CODE_22B335;
    Iny();
CODE_22B335:
    Lda(Ram::NorSpr081_HammerBro_ThrowAnimationTimer + x);
    if (Z()) goto CODE_22B33C;
    Iny();
    Iny();
CODE_22B33C:
    Tya();
    Sta(Ram::NorSpr081_HammerBro_AnimationFrame + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
}

// CODE_22B366 ($22B366; line 22532): throw a hammer.
void LevelEngine::CODE_22B366() {
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    if (!Z()) goto CODE_22B3A2;
    LdyImm(0x05);
CODE_22B36D:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_22B376;
    Dey();
    if (!N()) goto CODE_22B36D;
    return;  // RTL
CODE_22B376:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0xD0);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Sty(0x00);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C41C + y);
    Ldy(0x00);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(Def::SpriteID_ExtSpr01_Hammer);
    CODE_22B3E2();
CODE_22B3A2:
    return;  // RTL
}

// CODE_22B3A3 ($22B3A3; line 22568): throw a boomerang.
void LevelEngine::CODE_22B3A3() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Sty(0x00);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C41E + y);
    Pha();
    Lda(kDATA_21C420 + y);
    Ldy(0x00);
    Sta(0x0597 + y);
    Pla();
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0xEA);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    LdaImm(0x00);
    Sta(0x05B5 + y);
    LdaImm(0x40);
    Sta(0x06D1 + y);
    LdaImm(Def::SpriteID_ExtSpr02_Boomerang);
    CODE_22B3E2();  // falls into it
}

// CODE_22B3E2 ($22B3E2; line 22602): finish an extended sprite: ID A, owner X.
void LevelEngine::CODE_22B3E2() {
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Ora(0x0F);
    Sta(0x06C7 + y);
    LdaImm(0x00);
    Sta(0x06BD + y);
}

// SMB3_NorSpr073_HoppingRedGoomba_Status02_Main ($22BDDB; line 23686): the hopping Paragoomba's frame.
void LevelEngine::SMB3_NorSpr073_HoppingRedGoomba_Status02_Main() {
    CODE_279BC4();
    Lda(0x9C);
    if (Z()) goto CODE_22BDE7;
    CODE_22BE70();
    return;  // RTL
CODE_22BDE7:
    LdyImm(0x08);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_22BDF0;
    LdyImm(0xF8);
CODE_22BDF0:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    SMB3_HandleNormalSpriteGravity_Main();
    DecM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr073_HoppingRedGoomba_AnimationFrame + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_22BE70();
    IncM(Ram::NorSpr073_HoppingRedGoomba_TurnAroundTimer + x);
    Lda(Ram::NorSpr073_HoppingRedGoomba_HopCounter + x);
    if (!Z()) goto CODE_22BE19;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_22BE19;
    IncM(Ram::NorSpr073_HoppingRedGoomba_WingAnimationFrameCounter + x);
    IncM(Ram::NorSpr073_HoppingRedGoomba_WingAnimationFrameCounter + x);
CODE_22BE19:
    IncM(Ram::NorSpr073_HoppingRedGoomba_WingAnimationFrameCounter + x);
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_22BE26;
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22BE26:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22BE61;
    Lda(Ram::NorSpr073_HoppingRedGoomba_TurnAroundTimer + x);
    And(0x3F);
    if (!Z()) goto CODE_22BE3C;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C456 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
CODE_22BE3C:
    CODE_278B67();
    Lda(Ram::NorSpr073_HoppingRedGoomba_HopCounter + x);
    if (!Z()) goto CODE_22BE47;
    Stz(Ram::NorSpr073_HoppingRedGoomba_WingAnimationFrameCounter + x);
CODE_22BE47:
    Lda(Ram::NorSpr073_HoppingRedGoomba_WaitBeforeNext4Hops + x);
    if (!Z()) goto CODE_22BE61;
    IncM(Ram::NorSpr073_HoppingRedGoomba_HopCounter + x);
    LdyImm(0xF0);
    Lda(Ram::NorSpr073_HoppingRedGoomba_HopCounter + x);
    Cmp(0x04);
    if (!Z()) goto CODE_22BE5F;
    Stz(Ram::NorSpr073_HoppingRedGoomba_HopCounter + x);
    LdaImm(0x50);
    Sta(Ram::NorSpr073_HoppingRedGoomba_WaitBeforeNext4Hops + x);
    LdyImm(0xD0);
CODE_22BE5F:
    Sty(Ram::Level_NorSpr_YSpeed + x);
CODE_22BE61:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) { CODE_22BE6B(); return; }
    CODE_27990E();
    CODE_22BE6B();  // falls into it
}

// CODE_22BE6B ($22BE6B; line 23759).
void LevelEngine::CODE_22BE6B() {
    CODE_279B6C();
}

// CODE_22BE70 ($22BE70; line 23765): draw a Goomba plus its two wings.
void LevelEngine::CODE_22BE70() {
    CODE_22CBA0();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Pha();
    Sec();
    Sbc(0x0002);
    Sta(0xD8);
    Pla();
    Clc();
    Adc(0x000A);
    Sta(0xDA);
    Sep(0x20);
    Ldy(0xC6 + x);
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22BEA3;
    Sec();
    Sbc(0x0A);
    Sta(OAMBuffer::YDisp(4) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(6) + y);
CODE_22BEA3:
    Lda(OAMBuffer::YDisp(1) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22BEB6;
    Sec();
    Sbc(0x0A);
    Sta(OAMBuffer::YDisp(5) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(7) + y);
CODE_22BEB6:
    Lda(OAMBuffer::XDisp(0) + y);
    Sec();
    Sbc(0x02);
    Sta(OAMBuffer::XDisp(4) + y);
    Sta(OAMBuffer::XDisp(6) + y);
    Lda(OAMBuffer::XDisp(1) + y);
    Clc();
    Adc(0x02);
    Sta(OAMBuffer::XDisp(5) + y);
    Sta(OAMBuffer::XDisp(7) + y);
    LdaImm(0x60);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(6) + y);
    LdaImm(0x20);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Lda(Ram::NorSpr073_HoppingRedGoomba_WingAnimationFrameCounter + x);
    LdxImm(0x00CC);
    And(0x08);
    if (!Z()) goto CODE_22BEEB;
    LdxImm(0x00CE);
CODE_22BEEB:
    Txa();
    Sta(OAMBuffer::Tile(4) + y);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    Sta(OAMBuffer::Tile(7) + y);
    Rep(0x20);
    Tya();
    Clc();
    Adc(0x0010);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr074_Paragoomba_Status02_Main ($22BF1E; line 23854): the micro-Goomba-dropping Paragoomba's frame.
void LevelEngine::SMB3_NorSpr074_Paragoomba_Status02_Main() {
    CODE_279BC4();
    Lda(0x9C);
    if (Z()) goto CODE_22BF2A;
    CODE_22BE70();
    return;  // RTL
CODE_22BF2A:
    Ldy(0x07B5);
    Iny();
    Iny();
    Lda(kDATA_21C45E + y);
    LdyImm(0x00);
    AndM(Ram::NorSpr074_Paragoomba_TurnAroundOnGroundTimer + x);
    if (Z()) goto CODE_22BF39;
    Iny();
CODE_22BF39:
    Tya();
    Sta(Ram::NorSpr074_Paragoomba_AnimationFrame + x);
    CODE_22BE70();
    CODE_22BE6B();
    CODE_22BF48();
}

// CODE_22BF48 ($22BF48; line 23879): its state, through DATA_22BF4E.
void LevelEngine::CODE_22BF48() {
    Lda(Ram::NorSpr074_Paragoomba_CurrentState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22BF4E); i) {
        case 0x00: CODE_22BF54(); return;
        case 0x01: CODE_22BFA5(); return;
        case 0x02: CODE_22BFD2(); return;
        default: DispatchOverrun("DATA_22BF4E", i);
    }
}

// CODE_22BF54 ($22BF54; line 23888).
void LevelEngine::CODE_22BF54() {
    IncM(Ram::NorSpr074_Paragoomba_TurnAroundOnGroundTimer + x);
    LdyImm(0x08);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_22BF5F;
    LdyImm(0xF8);
CODE_22BF5F:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    SMB3_HandleNormalSpriteGravity_Main();
    DecM(Ram::Level_NorSpr_YSpeed + x);
    DecM(Ram::Level_NorSpr_YSpeed + x);
    LdyImm(0x08);
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22BF92;
    Lda(Ram::NorSpr074_Paragoomba_TurnAroundOnGroundTimer + x);
    And(0x3F);
    if (!Z()) goto CODE_22BF81;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C456 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
CODE_22BF81:
    CODE_278B67();
    LdyImm(0x00);
    Lda(Ram::NorSpr074_Paragoomba_PhaseTimer + x);
    if (Z()) goto CODE_22BF98;
    Cmp(0x20);
    if (C()) goto CODE_22BF92;
    LdyImm(0x08);
CODE_22BF92:
    Tya();
    Sta(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    goto CODE_22BF9A;
CODE_22BF98:
    IncM(Ram::NorSpr074_Paragoomba_CurrentState + x);
CODE_22BF9A:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22BFA4;
    CODE_27990E();
CODE_22BFA4:
    return;  // RTS
}

// CODE_22BFA5 ($22BFA5; line 23932).
void LevelEngine::CODE_22BFA5() {
    IncM(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    IncM(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    IncM(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Cpy(0x00);
    if (!Z()) goto CODE_22BFC8;
    Lda(0x0F);
    Cmp(0x38);
    if (!C()) goto CODE_22BFC8;
    IncM(Ram::Level_NorSpr_YSpeed + x);
    if (!Z()) goto CODE_22BFCC;
    IncM(Ram::NorSpr074_Paragoomba_CurrentState + x);
    LdaImm(0x80);
    Sta(Ram::NorSpr074_Paragoomba_PhaseTimer + x);
    return;  // RTS
CODE_22BFC8:
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22BFCC:
    CODE_27A7E5();
    CODE_22BFFB(); return;
}

// CODE_22BFD2 ($22BFD2; line 23956).
void LevelEngine::CODE_22BFD2() {
    Ldy(Ram::NorSpr074_Paragoomba_PhaseTimer + x);
    if (!Z()) goto CODE_22BFDE;
    Stz(Ram::NorSpr074_Paragoomba_CurrentState + x);
    LdaImm(0x80);
    Sta(Ram::NorSpr074_Paragoomba_PhaseTimer + x);
CODE_22BFDE:
    IncM(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    IncM(Ram::NorSpr074_Paragoomba_WingAnimationFrameCounter + x);
    IncM(Ram::NorSpr074_Paragoomba_VerticalMovementTimer + x);
    Lda(Ram::NorSpr074_Paragoomba_VerticalMovementTimer + x);
    And(0x1F);
    if (!Z()) goto CODE_22BFEF;
    CODE_22C02D();
CODE_22BFEF:
    LdyImm(0x08);
    Lda(Ram::NorSpr074_Paragoomba_VerticalMovementTimer + x);
    And(0x10);
    if (Z()) goto CODE_22BFF9;
    LdyImm(0xF8);
CODE_22BFF9:
    Sty(Ram::Level_NorSpr_YSpeed + x);
    CODE_22BFFB();  // falls into it
}

// CODE_22BFFB ($22BFFB; line 23978).
void LevelEngine::CODE_22BFFB() {
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_22C003;
    Iny();
CODE_22C003:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C44A + y);
    if (Z()) goto CODE_22C010;
    Clc();
    AdcM(kDATA_21C448 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22C010:
    IncM(Ram::NorSpr074_Paragoomba_TurnAroundInAirTimer + x);
    Lda(Ram::NorSpr074_Paragoomba_TurnAroundInAirTimer + x);
    And(0x3F);
    if (!Z()) goto CODE_22C024;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C456 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
CODE_22C024:
    CODE_27A7F0();
    CODE_27A7E5();
}

// CODE_22C02D ($22C02D; line 24003): drop a micro-Goomba.
void LevelEngine::CODE_22C02D() {
    LdyImm(0x05);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
    LdaImm(Def::SpriteID_ExtSpr06_MicroGoomba);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
}

// CODE_22C1F8 ($22C1F8; line 24069): the shared init: face the player.
void LevelEngine::CODE_22C1F8() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C456 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
}

// SMB3_NorSpr06C_GreenKoopa_Status01_Main ($22C1F8; line 24052). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06C_GreenKoopa_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr06D_RedKoopa_Status01_Main ($22C1F8; line 24054). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06D_RedKoopa_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr06E_BouncingGreenParakoopa_Status01 ($22C1F8; line 24055). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06E_BouncingGreenParakoopa_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr06E_BouncingGreenParakoopa_Status01_Main ($22C1F8; line 24056). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06E_BouncingGreenParakoopa_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr06F_VerticalRedParaKoopa_Status01 ($22C1F8; line 24057). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06F_VerticalRedParaKoopa_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr06F_VerticalRedParaKoopa_Status01_Main ($22C1F8; line 24058). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06F_VerticalRedParaKoopa_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr070_BuzzyBeetle_Status01 ($22C1F8; line 24059). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr070_BuzzyBeetle_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr070_BuzzyBeetle_Status01_Main ($22C1F8; line 24060). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr070_BuzzyBeetle_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr071_Spiny_Status01 ($22C1F8; line 24061). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr071_Spiny_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr072_Goomba_Status01_Main ($22C1F8; line 24064). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr072_Goomba_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr073_HoppingRedGoomba_Status01 ($22C1F8; line 24065). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr073_HoppingRedGoomba_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr074_Paragoomba_Status01_Main ($22C1F8; line 24068). Shares its address with CODE_22C1F8.
void LevelEngine::SMB3_NorSpr074_Paragoomba_Status01_Main() { CODE_22C1F8(); }

// SMB3_NorSpr078_BulletBill_Status01_Main ($22C202; line 24076): the Bullet
// Bill's and the Homing Bill's init, the RTL CODE_22C1F8 falls into.
void LevelEngine::SMB3_NorSpr078_BulletBill_Status01_Main() {}

// SMB3_NorSpr0XX_BulletBills_Status02_Main ($22C121; line 118469): the Bullet
// Bill ($78) and the Homing Bill ($79). The Homing Bill turns back toward
// the player once $1FD2 runs out; both draw as two 16x16 halves, and a
// launched one ($0518) also draws the launcher's smoke at $1CD7.
void LevelEngine::SMB3_NorSpr0XX_BulletBills_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_22C189;
    CODE_279BC4();
    CODE_279B70();
    CODE_27A7F0();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr079_HomingBill);
    if (!Z()) goto CODE_22C189;
    Lda(Ram::Global_FrameCounter);
    Ora(0xF8);
    Sta(0x0769 + x);
    And(0x03);
    Sta(0x1FE9 + x);
    Lda(0x1FD2 + x);
    if (Z()) goto CODE_22C15F;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Sty(0x00);
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_22C156;
    Iny();
CODE_22C156:
    CpyM(0x00);
    if (Z()) goto CODE_22C189;
    DecM(0x1FD2 + x);
    if (!Z()) goto CODE_22C189;
CODE_22C15F:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_22C189;
    Lda(0x4D + x);
    if (N()) goto CODE_22C189;
    And(0x01);
    Tay();
    Lda(kDATA_21C454 + y);
    Sta(0x0679 + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C450 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Cmp(0x00);
    if (!Z()) goto CODE_22C180;
    Stz(0x68 + x);
CODE_22C180:
    CmpM(kDATA_21C452 + y);
    if (!Z()) goto CODE_22C189;
    LdaImm(0xFF);
    Sta(0x4D + x);
CODE_22C189:
    Lda(0x68 + x);
    if (Z()) goto CODE_22C19A;
    DecM(0x68 + x);
    LdaImm(0x03);
    Sta(0x0669 + x);
    CODE_22CBA0();
    goto CODE_22C1EA;  // BRL
CODE_22C19A:
    Stz(0x0669 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Rep(0x20);
    Lda(0xC6 + x);
    Pha();
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_22CBA6();
    Rep(0x20);
    Pla();
    Sta(0xC6 + x);
    Sep(0x20);
    Lda(0x0518 + x);
    if (Z()) goto CODE_22C1EA;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(0x0679 + x);
    Pha();
    Lda(0x1CD7 + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    IncM(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0x10);
    Sta(0x0679 + x);
    LdaImm(0x04);
    Sta(0x0669 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_22CBA6();
    Pla();
    Sta(0x0679 + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    return;
CODE_22C1EA:
    CODE_279DD4();
}

// SMB3_NorSpr06D_RedKoopa_Status02_Main ($22C221; line 24109): the red Koopa's frame (turns at ledges).
void LevelEngine::SMB3_NorSpr06D_RedKoopa_Status02_Main() {
    CODE_279BC4();
    Lda(0x68 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_22C48B();
    Lda(0x9C);
    if (!Z()) goto CODE_22C276;
    IncM(0x68 + x);
    CODE_22C3F9();
    LdaImm(0x08);
    Ldy(0x0679 + x);
    if (!Z()) goto CODE_22C244;
    LdaImm(0xF8);
CODE_22C244:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22C254;
    CODE_27990E();
CODE_22C254:
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) goto CODE_22C26E;
    Lda(0x4D + x);
    if (!Z()) goto CODE_22C276;
    IncM(0x4D + x);
    CODE_279906();
    CODE_27A7F0();
    CODE_27A7F0();
    goto CODE_22C272;
CODE_22C26E:
    LdaImm(0x00);
    Sta(0x4D + x);
CODE_22C272:
    CODE_278B67();
CODE_22C276:
    CODE_279B6C();
}

// SMB3_NorSpr06F_VerticalRedParaKoopa_Status02_Main ($22C2E1; line 24216): the vertically flying red Paratroopa's frame.
void LevelEngine::SMB3_NorSpr06F_VerticalRedParaKoopa_Status02_Main() {
    CODE_279BC4();
    CODE_22C4BF();
    Lda(0x9C);
    if (!Z()) goto CODE_22C324;
    IncM(0x68 + x);
    Lda(0x68 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_27A7E5();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_22C324;
    IncM(0x4D + x);
    Lda(0x4D + x);
    And(0x03);
    if (!Z()) goto CODE_22C324;
    Lda(0x1FD2 + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C45A + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C45C + y);
    if (!Z()) goto CODE_22C324;
    IncM(0x1FD2 + x);
    LdaImm(0x30);
    Sta(0x0518 + x);
CODE_22C324:
    CODE_279B70();
}

// SMB3_NorSpr06C_GreenKoopa_Status02_Main ($22C329; line 24255): the shared frame of the green Koopa, bouncing Paratroopa, Buzzy Beetle, Spiny, Goomba and giant green Koopa.
void LevelEngine::SMB3_NorSpr06C_GreenKoopa_Status02_Main() {
    CODE_279BC4();
    Lda(0x9C);
    if (Z()) goto CODE_22C335;
    CODE_22C48B();
    return;  // RTL
CODE_22C335:
    Lda(0x0679 + x);
    Asl();
    Asl();
    Rol();
    And(0x01);
    Tay();
    Lda(0x0776 + x);
    if (!N()) goto CODE_22C34B;
    Iny();
    Iny();
    Cmp(0xFE);
    if (!Z()) goto CODE_22C34B;
    Iny();
    Iny();
CODE_22C34B:
    Lda(kDATA_21C468 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(0x68 + x);
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    Lda(0x0689 + x);
    if (Z()) goto CODE_22C38A;
    DecM(0x0689 + x);
    CODE_27A7F0();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    IncM(0x68 + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Xba();
    if (!N()) goto CODE_22C37E;
    Eor(0xFF);
    Ina();
CODE_22C37E:
    Cmp(0x02);
    if (C()) goto CODE_22C389;
    CODE_22C48B();
    CODE_279B70();
CODE_22C389:
    return;  // RTL
CODE_22C38A:
    CODE_22C48B();
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0x07B5);
    Sta(0x0776 + x);
    CODE_22C3F9();
    Ldy(0x07B5);
    Iny();
    Iny();
    Lda(0x1021 + x);
    Clc();
    AdcM(kDATA_21C463 + y);
    Sta(0x1021 + x);
    if (!C()) goto CODE_22C3AD;
    IncM(0x68 + x);
CODE_22C3AD:
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) goto CODE_22C3D0;
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_22C3BD;
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22C3BD:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(Def::SpriteID_NorSpr06E_BouncingGreenParakoopa);
    if (Z()) goto CODE_22C3CC;
    Cpy(Def::SpriteID_NorSpr07E_BouncingGiantGreenParakoopa);
    if (Z()) goto CODE_22C3CC;
    Sta(0x68 + x);
    goto CODE_22C3EA;
CODE_22C3CC:
    DecM(Ram::Level_NorSpr_YSpeed + x);
    goto CODE_22C3EA;
CODE_22C3D0:
    CODE_278B67();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr07E_BouncingGiantGreenParakoopa);
    if (Z()) goto CODE_22C3DF;
    Cmp(Def::SpriteID_NorSpr06E_BouncingGreenParakoopa);
    if (!Z()) goto CODE_22C3EA;
CODE_22C3DF:
    LdaImm(0xD0);
    Ldy(0x06B7 + x);
    if (Z()) goto CODE_22C3E8;
    LdaImm(0xE8);
CODE_22C3E8:
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22C3EA:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22C3F4;
    CODE_27990E();
CODE_22C3F4:
    CODE_279B6C();
}

// SMB3_NorSpr06E_BouncingGreenParakoopa_Status02_Main ($22C329; line 24257). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr06E_BouncingGreenParakoopa_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// SMB3_NorSpr070_BuzzyBeetle_Status02 ($22C329; line 24258). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr070_BuzzyBeetle_Status02() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// SMB3_NorSpr070_BuzzyBeetle_Status02_Main ($22C329; line 24259). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr070_BuzzyBeetle_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// SMB3_NorSpr071_Spiny_Status02 ($22C329; line 24260). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr071_Spiny_Status02() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// SMB3_NorSpr072_Goomba_Status02_Main ($22C329; line 24263). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr072_Goomba_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// SMB3_NorSpr07A_GiantGreenKoopa_Status02 ($22C329; line 24264). Shares its address with SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr07A_GiantGreenKoopa_Status02() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// CODE_22C3F9 ($22C3F9; line 24387): walking enemies turn each other around.
void LevelEngine::CODE_22C3F9() {
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) goto CODE_22C401;
CODE_22C400:
    return;  // RTS
CODE_22C401:
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_22C400;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_22C48A;
    CODE_27A43A();
    Txa();
    if (Z()) goto CODE_22C48A;
    Dex();
CODE_22C417:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_22C422;
    Cmp(0x03);
    if (!Z()) goto CODE_22C485;
CODE_22C422:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x10);
    if (Z()) goto CODE_22C485;
    Lda(0x0689 + x);
    if (!Z()) goto CODE_22C485;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_22C485;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_22C485;
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_22C485;
    Ldy(0x9B);
    Lda(0x5F + x);
    SbcM(0x005F + y);
    Pha();
    Lda(0x44 + x);
    SbcM(0x0044 + y);
    Sta(0x00);
    RolM(0x01);
    Pla();
    Adc(0x80);
    Lda(0x00);
    Adc(0x00);
    if (!Z()) goto CODE_22C485;
    LsrM(0x01);
    LdyImm(0x00);
    if (C()) goto CODE_22C46F;
    LdyImm(0x40);
CODE_22C46F:
    Tya();
    Sta(0x00);
    Ldy(0x9B);
    Sta(0x0679 + y);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_22C485;
    Lda(0x00);
    Eor(0x40);
    Sta(0x0679 + x);
CODE_22C485:
    Dex();
    if (!N()) goto CODE_22C417;
    Ldx(0x9B);
CODE_22C48A:
    return;  // RTS
}

// CODE_22C48B ($22C48B; line 24467): draw a Koopa/Goomba-family sprite.
void LevelEngine::CODE_22C48B() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr070_BuzzyBeetle);
    if (!C()) { CODE_22C4BF(); return; }
    Cmp(Def::SpriteID_NorSpr07A_GiantGreenKoopa);
    if (!C()) goto CODE_22C499;
    CODE_22C71D(); return;
CODE_22C499:
    Ldy(0x0689 + x);
    if (Z()) goto CODE_22C4AF;
    Lda(0x0679 + x);
    Pha();
    Ora(0x10);
    Sta(0x0679 + x);
    CODE_22CBA0();
    Pla();
    Sta(0x0679 + x);
    return;  // RTS
CODE_22C4AF:
    Ldy(0x0418);
    Lda(kDATA_21C383 + y);
    And(0x10);
    if (!Z()) goto CODE_22C4BC;
    CODE_22CBA6(); return;
CODE_22C4BC:
    CODE_22CBA0(); return;
}

// CODE_22C4BF ($22C4BF; line 24497): draw a Koopa with the Paratroopa's wings.
void LevelEngine::CODE_22C4BF() {
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0020);
    Sta(0xC6 + x);
    Sep(0x20);
    Ldy(0x0669 + x);
    Lda(kDATA_21C474 + y);
    Tay();
    CODE_22CBA8();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0679 + x);
    Sta(0x01);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x02);
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C546;
    Sec();
    Sbc(0x08);
    Sta(0x07E9 + y);
    LdaImm(0xC1);
    Sta(0x07EA + y);
    Phx();
    Tyx();
    Lda(0x01);
    And(0x40);
    if (Z()) goto CODE_22C501;
    Inx();
    Inx();
    Inx();
    Inx();
CODE_22C501:
    Lda(OAMBuffer::XDisp(0) + x);
    Sta(0x07E8 + y);
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(OAMTileSizeBuffer::Slot(0) + x);
    Sta(0xD8);
    Plx();
    Lda(OAMBuffer::Prop(0) + y);
    And(0xF9);
    Ora(0x06);
    Sta(0x07EB + y);
    And(0x40);
    if (!Z()) goto CODE_22C52E;
    Lda(0x07EB + y);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    goto CODE_22C537;
CODE_22C52E:
    Lda(0x07EB + y);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
CODE_22C537:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    Sta(0x0A1A + y);
    Ply();
CODE_22C546:
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr06E_BouncingGreenParakoopa);
    if (!C()) goto CODE_22C5B7;
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C5B7;
    Sec();
    Sbc(0x08);
    Sta(0x07E1 + y);
    Clc();
    Adc(0x08);
    Sta(0x07E5 + y);
    LdaImm(0xCC);
    Sta(0x00);
    Lda(0x68 + x);
    Adc(0x02);
    And(0x04);
    if (Z()) goto CODE_22C570;
    LdaImm(0xCE);
    Sta(0x00);
CODE_22C570:
    Lda(0x00);
    Sta(0x07E2 + y);
    Ina();
    Sta(0x07E6 + y);
    Phx();
    Tyx();
    Lda(0x01);
    And(0x40);
    if (!Z()) goto CODE_22C585;
    Inx();
    Inx();
    Inx();
    Inx();
CODE_22C585:
    Lda(OAMBuffer::XDisp(0) + x);
    Sta(0x07E0 + y);
    Sta(0x07E4 + y);
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(OAMTileSizeBuffer::Slot(0) + x);
    Sta(0xD8);
    Plx();
    Lda(OAMBuffer::Prop(0) + y);
    And(0xF9);
    Sta(0x07E3 + y);
    Sta(0x07E7 + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    Sta(0x0A18 + y);
    Sta(0x0A19 + y);
CODE_22C5B7:
    Ldy(0xC6 + x);
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C5C6;
    Clc();
    Adc(0x10);
    Sta(0x07F9 + y);
CODE_22C5C6:
    Lda(OAMBuffer::YDisp(1) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C5D3;
    Clc();
    Adc(0x10);
    Sta(0x07FD + y);
CODE_22C5D3:
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(0x07F8 + y);
    Lda(OAMBuffer::XDisp(1) + y);
    Sta(0x07FC + y);
    Lda(OAMBuffer::Prop(0) + y);
    And(0xF9);
    Ora(0x06);
    Sta(0x07FB + y);
    Sta(0x07FF + y);
    Lda(0x0669 + x);
    LdxImm(0x0000);
    Lsr();
    if (!C()) goto CODE_22C5F8;
    Inx();
    Inx();
    Inx();
CODE_22C5F8:
    Lda(0x01);
    if (Z()) goto CODE_22C5FD;
    Inx();
CODE_22C5FD:
    Lda(kDATA_21C476 + x);
    Sta(0x07FA + y);
    Lda(kDATA_21C476 + 1 + x);
    Sta(0x07FE + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(OAMTileSizeBuffer::Slot(0) + y);
    Sta(0x0A1E + y);
    Lda(OAMTileSizeBuffer::Slot(1) + y);
    Sta(0x0A1F + y);
    Ply();
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_22C661;
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(0x0A1E + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sta(0x0A1F + y);
    Sta(0x0A1A + y);
    Sep(0x10);
    CODE_27A19E();
    Rep(0x10);
    Ply();
    LdxImm(0x0000);
    Lda(OAMBuffer::XDisp(0) + y);
    Cmp(0xF8);
    if (C()) goto CODE_22C664;
    LdxImm(0x0004);
    Lda(OAMBuffer::XDisp(1) + y);
    Cmp(0xF8);
    if (C()) goto CODE_22C664;
CODE_22C661:
    CODE_22C718(); return;
CODE_22C664:
    Stx(0xDC);
    Rep(0x20);
    Tya();
    Sta(0xDA);
    Clc();
    AdcM(0xDC);
    Tay();
    Lda(0xD8);
    Clc();
    Adc(0x0020);
    Sta(0xD8);
    Clc();
    AdcM(0xDC);
    Tax();
    Sep(0x20);
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(0) + x);
    Sta(OAMBuffer::XDisp(2) + x);
    Sta(0x07F8 + x);
    Lda(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(0) + x);
    Lda(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(2) + x);
    Lda(0x07F9 + y);
    Sta(0x07F9 + x);
    Lda(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(0) + x);
    Lda(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(2) + x);
    Lda(0x07FA + y);
    Sta(0x07FA + x);
    Lda(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(0) + x);
    Lda(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(2) + x);
    Lda(0x07FB + y);
    Sta(0x07FB + x);
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + x);
    Sta(OAMTileSizeBuffer::Slot(2) + x);
    Sta(0x0A1E + x);
    Ina();
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(0x0A1E + y);
    Ldx(0xD8);
    Ldy(0xDA);
    Lda(0x07E8 + y);
    Cmp(0xF8);
    if (!C()) { CODE_22C718(); return; }
    Lda(0x07E8 + y);
    Sta(0x07E8 + x);
    Lda(0x07E9 + y);
    Sta(0x07E9 + x);
    Lda(0x07EA + y);
    Sta(0x07EA + x);
    Lda(0x07EB + y);
    Sta(0x07EB + x);
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(0x0A1A + x);
    Ina();
    Sta(0x0A1A + y);
    CODE_22C718();  // falls into it
}

// CODE_22C718 ($22C718; line 24798).
void LevelEngine::CODE_22C718() {
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_22C71D ($22C71D; line 24803): draw a giant enemy.
void LevelEngine::CODE_22C71D() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr07C_GiantGoomba);
    if (!Z()) { CODE_22C741(); return; }
    Lda(0x0679 + x);
    Pha();
    And(0xBF);
    Sta(0x00);
    Lda(0x68 + x);
    And(0x04);
    Asl();
    Asl();
    Asl();
    Asl();
    OraM(0x00);
    Sta(0x0679 + x);
    CODE_22C741();
    Pla();
    Sta(0x0679 + x);
}

// CODE_22C741 ($22C741; line 24824): draw a giant enemy's lower half and head.
void LevelEngine::CODE_22C741() {
    Lda(0x5F + x);
    Pha();
    Lda(0x44 + x);
    Pha();
    Lda(0x71 + x);
    Pha();
    Clc();
    Ldy(0x0679 + x);
    if (N()) goto CODE_22C752;
    Adc(0x08);
CODE_22C752:
    Sta(0x71 + x);
    Lda(0x56 + x);
    Pha();
    Adc(0x00);
    Sta(0x56 + x);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_22C778;
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(0x5F + x);
    Clc();
    Adc(0x08);
    Sta(0x5F + x);
    Lda(0x44 + x);
    Adc(0x00);
    Sta(0x44 + x);
CODE_22C778:
    CODE_279F52();
    Pla();
    Sta(0x56 + x);
    Pla();
    Sta(0x71 + x);
    Pla();
    Sta(0x44 + x);
    Pla();
    Sta(0x5F + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdyImm(0x00);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_22C796;
    Iny();
CODE_22C796:
    Sec();
    Lda(0x06AB + x);
    if (Z()) goto CODE_22C79D;
    Lsr();
CODE_22C79D:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sbc(0x00);
    Clc();
    AdcM(kDATA_21C43A + y);
    Sta(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x01);
    Sta(OAMBuffer::XDisp(4) + y);
    Sta(OAMBuffer::XDisp(5) + y);
    Sta(OAMBuffer::XDisp(6) + y);
    Sta(OAMBuffer::XDisp(7) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Clc();
    Adc(0x08);
    LsrM(0x00);
    if (C()) goto CODE_22C7D0;
    Sta(OAMBuffer::YDisp(4) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(6) + y);
CODE_22C7D0:
    LsrM(0x00);
    if (C()) goto CODE_22C7DF;
    Adc(0x08);
    Sta(OAMBuffer::YDisp(5) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(7) + y);
CODE_22C7DF:
    Lda(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(6) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Lda(0x0679 + x);
    if (!N()) goto CODE_22C814;
    Lda(OAMBuffer::YDisp(4) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C814;
    Lda(OAMBuffer::YDisp(4) + y);
    Pha();
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::YDisp(7) + y);
    Pla();
    Sta(OAMBuffer::YDisp(5) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(6) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(4) + y);
CODE_22C814:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_22C82B;
    Lda(0x1CEF);
    Rol();
    Rol();
    goto CODE_22C832;
CODE_22C82B:
    Lda(0x1CEF);
    Rol();
    Rol();
    Rol();
    Rol();
CODE_22C832:
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(4) + y);
    Sta(OAMTileSizeBuffer::Slot(5) + y);
    Sta(OAMTileSizeBuffer::Slot(6) + y);
    Sta(OAMTileSizeBuffer::Slot(7) + y);
    Ply();
    Rep(0x10);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr07C_GiantGoomba);
    if (!Z()) goto CODE_22C84D;
    CODE_22C902(); return;
CODE_22C84D:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_22C857;
    CODE_22C93E(); return;
CODE_22C857:
    LdyImm(0x0000);
    Lda(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_22C864;
    LdyImm(0x0004);
CODE_22C864:
    Sty(0x03);
    Rep(0x20);
    Tya();
    Clc();
    AdcM(0xC6 + x);
    Sec();
    Sbc(0x0010);
    Tay();
    Sep(0x20);
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C883;
    Sta(OAMBuffer::YDisp(2) + y);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::YDisp(0) + y);
CODE_22C883:
    Lda(OAMBuffer::YDisp(4) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_22C893;
    Sta(OAMBuffer::YDisp(6) + y);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::YDisp(4) + y);
CODE_22C893:
    Lda(OAMBuffer::Prop(0) + y);
    Ora(0x06);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(6) + y);
    Rep(0x20);
    Lda(0x03);
    And(0x00FF);
    Eor(0x0004);
    Clc();
    AdcM(0xC6 + x);
    Sec();
    Sbc(0x0010);
    Tay();
    Sep(0x20);
    Lda(OAMBuffer::Prop(4) + y);
    Ora(0x06);
    Sta(OAMBuffer::Prop(4) + y);
    Ldy(0xC6 + x);
    LdaImm(0x90);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    Lda(0x0669 + x);
    Lsr();
    LdaImm(0x9E);
    if (C()) goto CODE_22C8D5;
    LdaImm(0x96);
CODE_22C8D5:
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(7) + y);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr07E_BouncingGiantGreenParakoopa);
    if (!C()) goto CODE_22C8F4;
    Lda(0x0669 + x);
    Lsr();
    LdaImm(0xB8);
    if (!C()) goto CODE_22C8ED;
    LdaImm(0xBA);
CODE_22C8ED:
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
CODE_22C8F4:
    Lda(OAMBuffer::Prop(5) + y);
    Ora(0x06);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Sep(0x10);
}

// CODE_22C902 ($22C902; line 25057).
void LevelEngine::CODE_22C902() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x07);
    if (Z()) goto CODE_22C91E;
    LdaImm(0x84);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    LdaImm(0x8A);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(7) + y);
    Sep(0x10);
    return;  // RTS
CODE_22C91E:
    LdaImm(0x70);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    LdaImm(0xBC);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(7) + y);
    Lda(OAMBuffer::Prop(5) + y);
    Eor(0x40);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Sep(0x10);
}

// CODE_22C93E ($22C93E; line 25088).
void LevelEngine::CODE_22C93E() {
    LdaImm(0xA8);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    LdaImm(0xAC);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Sta(OAMBuffer::Tile(7) + y);
    Lda(OAMBuffer::Prop(4) + y);
    Eor(0x40);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(6) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Sep(0x10);
}

// CODE_22C964 ($22C964; line 25108): JSL entry to CODE_22C71D.
void LevelEngine::CODE_22C964() {
    CODE_22C71D();
}

// CODE_22CB9D ($22CB9D; line 25455).
void LevelEngine::CODE_22CB9D() {
    Sep(0x10);
}

// CODE_22CBA0 ($22CBA0; line 25463): the generic 16x16 sprite draw with $08 = $80 (mirrored halves).
void LevelEngine::CODE_22CBA0() {
    LdyImm(0x00);
    LdaImm(0x80);
    if (!Z()) { CODE_22CBAA(); return; }
    CODE_22CBA6();  // falls into it
}

// CODE_22CBA6 ($22CBA6; line 25468).
void LevelEngine::CODE_22CBA6() {
    LdyImm(0x00);
    CODE_22CBA8();  // falls into it
}

// CODE_22CBA8 ($22CBA8; line 25470).
void LevelEngine::CODE_22CBA8() {
    LdaImm(0x00);
    CODE_22CBAA();  // falls into it
}

// CODE_22CBAA ($22CBAA; line 25472): the generic 16x16 sprite draw: A = $08 flags, Y = $00 Y offset.
void LevelEngine::CODE_22CBAA() {
    Sta(0x08);
    Sty(0x00);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Lsr();
    if (C()) { CODE_22CB9D(); return; }
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x02);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    SbcM(0x00);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Sec();
    Lda(0x06AB + x);
    if (Z()) goto CODE_22CBE2;
    Cmp(0x40);
    if (!C()) goto CODE_22CBE1;
    Lsr();
    Lsr();
CODE_22CBE1:
    Lsr();
CODE_22CBE2:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(0x0679 + x);
    Sta(0x00);
    And(0x10);
    if (!Z()) goto CODE_22CC05;
    Lda(0x0679 + x);
    And(0xCF);
    Ora(0x20);
    Sta(0x00);
CODE_22CC05:
    Stz(0xD8);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr071_Spiny);
    if (Z()) goto CODE_22CC1A;
    Cmp(Def::SpriteID_NorSpr083_Lakitu);
    if (Z()) goto CODE_22CC1A;
    Cmp(Def::SpriteID_NorSpr084_RedSpinyEgg);
    if (Z()) goto CODE_22CC1A;
    Cmp(Def::SpriteID_NorSpr085_GreenSpinyEgg);
    if (!Z()) goto CODE_22CC1C;
CODE_22CC1A:
    IncM(0xD8);
CODE_22CC1C:
    Lda(0x1FE9 + x);
    Asl();
    OraM(0x00);
    AslM(0x08);
    if (!C()) goto CODE_22CC28;
    And(0xBF);
CODE_22CC28:
    OraM(0xD8);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    if (!C()) goto CODE_22CC34;
    Ora(0x40);
CODE_22CC34:
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    LdaImm(0x00);
    Xba();
    Lda(0x0669 + x);
    Pha();
    Lda(0x0418);
    Tax();
    Pla();
    Asl();
    Clc();
    AdcM(kDATA_21B509 + x);
    Tax();
    Lda(kDATA_21B744 + x);
    Bit(0x00);
    if (V()) goto CODE_22CC66;
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
    Lda(kDATA_21B744 + 1 + x);
    Sta(OAMBuffer::Tile(1) + y);
    Ina();
    Sta(OAMBuffer::Tile(3) + y);
    goto CODE_22CC77;
CODE_22CC66:
    Sta(OAMBuffer::Tile(1) + y);
    Ina();
    Sta(OAMBuffer::Tile(3) + y);
    Lda(kDATA_21B744 + 1 + x);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
CODE_22CC77:
    Lda(OAMBuffer::Prop(0) + y);
    And(0x80);
    if (Z()) goto CODE_22CC9A;
    Lda(OAMBuffer::Tile(0) + y);
    Pha();
    Lda(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(0) + y);
    Pla();
    Sta(OAMBuffer::Tile(2) + y);
    Lda(OAMBuffer::Tile(1) + y);
    Pha();
    Lda(OAMBuffer::Tile(3) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Pla();
    Sta(OAMBuffer::Tile(3) + y);
CODE_22CC9A:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x02);
    Rol();
    Rol();
    Php();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Plp();
    Rol();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_22F000 ($22F000; line 26741): the throne room: the king, the wand and Toad's text box.
void LevelEngine::CODE_22F000() {
    CODE_22F004();
}

// CODE_22F004 ($22F004; line 26745).
void LevelEngine::CODE_22F004() {
    Lda(0x05FD);
    Lsr();
    if (!Z()) goto CODE_22F068;
    LdxImm(0x00);
    CODE_279C97();
    LdaImm(0x81);
    Sta(0x05F3);
    LdaImm(0x20);
    Sta(0xA2);
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0x64);
    Sta(0x070C);
    Stz(0x02D4);
    LdaImm(0xA8);
    Sta(0x5F);
    Stz(0x02E2);
    LdaImm(0x00);
    Ldy(Ram::Global_CurrentWorld);
    Cpy(0x01);
    if (!Z()) goto CODE_22F037;
    Dea();
CODE_22F037:
    Sta(0x077B);
    Stz(0x02E1);
    Ldy(Ram::Global_CurrentWorld);
    Lda(kDATA_21FC0E + y);
    Sta(0x1021);
    LdxImm(0x02);
    LdaImm(0xD8);
    Sta(0x8C + x);
    Stz(0x4F + x);
    Stz(0x5F + x);
    Stz(0x0669);
    LdaImm(0x07);
    Sta(0x0518 + x);
    Dex();
    LdaImm(0xF0);
    Sta(0x8C + x);
    Stz(0x4F + x);
    Stz(0x5F + x);
    Stz(0x0669 + x);
    IncM(0x05FD);
    return;  // RTS
CODE_22F068:
    Stz(Ram::Level_FireSpr_CurrentState);
    Stz(Ram::Level_FireSpr_CurrentState + 1);
    DecM(0xA2);
    Lda(0xA2);
    if (!N()) goto CODE_22F076;
    Stz(0xA2);
CODE_22F076:
    LdaImm(0x02);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    Lda(0x009C);
    if (!Z()) goto CODE_22F086;
    CODE_22F371();
    CODE_22F089();
CODE_22F086:
    CODE_22F1C2(); return;
}

// CODE_22F089 ($22F089; line 26820): the text box's state, through DATA_22F08F.
void LevelEngine::CODE_22F089() {
    Lda(0x4D);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22F08F); i) {
        case 0x00: CODE_22F095(); return;
        case 0x01: CODE_22F113(); return;
        case 0x02: CODE_22F197(); return;
        default: DispatchOverrun("DATA_22F08F", i);
    }
}

// CODE_22F095 ($22F095; line 26829): open the text box a row at a time.
void LevelEngine::CODE_22F095() {
    Lda(0xA2);
    if (!Z()) goto CODE_22F09E;
    Lda(0x077B);
    if (!N()) goto CODE_22F09F;
CODE_22F09E:
    return;  // RTS
CODE_22F09F:
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070B);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Lda(0x070C);
    Sta(StripeImageUploadTable::HighByte(0) + x);
    Clc();
    Adc(0x20);
    Sta(0x070C);
    if (!C()) goto CODE_22F0B9;
    IncM(0x070B);
CODE_22F0B9:
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(1) + x);
    LdaImm(0x2F);
    Sta(StripeImageUploadTable::HighByte(1) + x);
    Ina();
    Lsr();
    Sta(0x00);
    Ldy(0x02D4);
    Lda(kThroneRoomToadTextBoxWindowRowIndex + y);
    Tay();
CODE_22F0CE:
    Rep(0x20);
    Lda(kThroneRoomTextBoxStripeImage + y);
    Sta(StripeImageUploadTable::LowByte(2) + x);
    Sep(0x20);
    Iny();
    Iny();
    Inx();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_22F0CE;
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(2) + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    IncM(0x02D4);
    Lda(0x02D4);
    Cmp(0x08 /* SMB3_ThroneRoomToadTextBoxWindowRowIndex_End-SMB3_ */);
    if (!C()) goto CODE_22F112;
    LdaImm(0x00 /* SMB3_ThroneRoomToadText_TopHalf_EnterThroneRoom-SM */);
    Ldy(Ram::Overworld_OWSpr_SpriteID);
    if (!Z()) goto CODE_22F0FF;
    LdaImm(0x84 /* SMB3_ThroneRoomToadText_TopHalf_ReEnterThroneRoom- */);
CODE_22F0FF:
    Sta(0x02D4);
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0x85);
    Sta(0x070C);
    LdaImm(0x10);
    Sta(0xA2);
    IncM(0x4D);
CODE_22F112:
    return;  // RTS
}

// CODE_22F113 ($22F113; line 26905): type Toad's text a letter at a time.
void LevelEngine::CODE_22F113() {
    Lda(0xA2);
    if (Z()) goto CODE_22F11A;
    CODE_22F196(); return;
CODE_22F11A:
    Rep(0x10);
    Ldx(0x02D4);
    Lda(kThroneRoomToadText_TopHalf + x);
    Sta(0x00);
    Sep(0x10);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    LdaImm(0x21);
    Sta(StripeImageUploadTable::HighByte(2) + y);
    Lda(0x070B);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(1) + y);
    LdaImm(0x01);
    Sta(StripeImageUploadTable::HighByte(1) + y);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(3) + y);
    Tya();
    Clc();
    Adc(0x06);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070C);
    Sta(StripeImageUploadTable::HighByte(0) + y);
    Rep(0x20);
    IncM(0x02D4);
    Sep(0x20);
    IncM(0x070C);
    Lda(0x070C);
    And(0x1F);
    Cmp(0x1B);
    if (!Z()) goto CODE_22F179;
    Lda(0x070C);
    Adc(0x09);
    Sta(0x070C);
    if (!C()) goto CODE_22F173;
    IncM(0x070B);
CODE_22F173:
    Cmp(0x45);
    if (!Z()) goto CODE_22F179;
    IncM(0x4D);
CODE_22F179:
    Lda(Ram::Overworld_OWSpr_SpriteID);
    if (!Z()) goto CODE_22F18A;
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + y);
    OraM(Ram::Global_ControllerPress1);
    And(0x80 /* !Joypad_A|(!Joypad_B>>8) */);
    if (!Z()) { CODE_22F1A3(); return; }
CODE_22F18A:
    LdyImm(0x04);
    Lda(0x00);
    Cmp(0xFE);
    if (!Z()) goto CODE_22F194;
    LdyImm(0x01);
CODE_22F194:
    Sty(0xA2);
    CODE_22F196();  // falls into it
}

// CODE_22F196 ($22F196; line 27023).
void LevelEngine::CODE_22F196() {}

// CODE_22F197 ($22F197; line 27026).
void LevelEngine::CODE_22F197() {
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + y);
    OraM(Ram::Global_ControllerPress1);
    And(0x80 /* !Joypad_A|(!Joypad_B>>8) */);
    if (Z()) return;  // BEQ CODE_22F1C1, an RTS inside CODE_22F1A3
    CODE_22F1A3();  // falls into it
}

// CODE_22F1A3 ($22F1A3; line 27032).
void LevelEngine::CODE_22F1A3() {
    Stz(0x02D4);
    Stz(0x02D5);
    Lda(Ram::Overworld_OWSpr_SpriteID);
    if (Z()) goto CODE_22F1BB;
    LdaImm(Def::SpriteID_OWSpr02_Airship);
    Sta(Ram::Overworld_OWSpr_SpriteID + 1);
    Ina();
    Sta(0x0414);
    Stz(Ram::Overworld_OWSpr_SpriteID);
    return;  // RTS
CODE_22F1BB:
    Stz(0x0713);
    IncM(0x0014);
CODE_22F1C1:
    return;  // RTS
}

// CODE_22F1C2 ($22F1C2; line 27052): draw the king and the wand.
void LevelEngine::CODE_22F1C2() {
    LdyImm(0x0E);
    Rep(0x20);
CODE_22F1C6:
    Lda(kDATA_21FBE1 + y);
    Sta(OAMBuffer::XDisp(32) + y);
    Dey();
    Dey();
    if (!N()) goto CODE_22F1C6;
    Sep(0x20);
    LdxImm(0x00);
    LdyImm(0x0C);
CODE_22F1D6:
    Lda(OAMBuffer::YDisp(32) + y);
    Clc();
    AdcM(0x5F + x);
    Sta(OAMBuffer::YDisp(32) + y);
    Dey();
    Dey();
    Dey();
    Dey();
    if (!N()) goto CODE_22F1D6;
    Ldy(0x0669 + x);
    Ldx(kDATA_21FBFD + y);
    LdyImm(0x0C);
CODE_22F1ED:
    Lda(kDATA_21FBF1 + x);
    Sta(OAMBuffer::Tile(32) + y);
    Inx();
    Dey();
    Dey();
    Dey();
    Dey();
    if (!N()) goto CODE_22F1ED;
    LdxImm(0x03);
    LdaImm(0x02);
CODE_22F1FE:
    Sta(OAMTileSizeBuffer::Slot(32) + x);
    Dex();
    if (!N()) goto CODE_22F1FE;
    LdyImm(0x00);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x01);
    if (Z()) goto CODE_22F216;
    LdxImm(0x01);
    Lda(0x0669 + x);
    if (Z()) goto CODE_22F216;
    LdyImm(0x10);
CODE_22F216:
    Sty(0x06);
    LdaImm(0x10);
    Sta(0x03);
    LdxImm(0x00);
    LdyImm(0xB4);
CODE_22F220:
    Lda(kDATA_21FCC5 + x);
    Sta(OAMBuffer::XDisp(0x2D) - 0xB4 + y);
    Iny();
    Inx();
    DecM(0x03);
    if (!Z()) goto CODE_22F220;
    LdxImm(0x03);
    LdaImm(0x02);
CODE_22F230:
    Sta(OAMTileSizeBuffer::Slot(45) + x);
    Dex();
    if (!N()) goto CODE_22F230;
    LdaImm(0x03);
    Sta(0x03);
    Sta(0x04);
    Ldy(Ram::Global_CurrentWorld);
    LdxImm(0xB4);
CODE_22F241:
    Lda(OAMBuffer::XDisp(0) + x);
    Clc();
    AdcM(kDATA_21FC00 + y);
    Phx();
    LdxImm(0x01);
    Clc();
    AdcM(0x5F + x);
    Plx();
    Sta(OAMBuffer::XDisp(0) + x);
    Lda(OAMBuffer::YDisp(0) + x);
    Clc();
    AdcM(kDATA_21FC07 + y);
    Clc();
    AdcM(0x02E2);
    Sta(OAMBuffer::YDisp(0) + x);
    Inx();
    Inx();
    Inx();
    Inx();
    DecM(0x03);
    if (!N()) goto CODE_22F241;
    Ldy(Ram::Global_CurrentWorld);
    Lda(kDATA_21FC0E + y);
    Sta(0x05);
    Ldy(0x1021);
    Lda(0x02E1);
    if (!Z()) goto CODE_22F28C;
    Dey();
    CpyM(0x05);
    if (!N()) goto CODE_22F283;
    Lda(0x05);
    Clc();
    Adc(0x07);
    Tay();
CODE_22F283:
    Sty(0x1021);
    Lda(kDATA_21FD0D + y);
    Sta(0x02E1);
CODE_22F28C:
    Lda(kDATA_21FCD5 + y);
    Clc();
    AdcM(0x06);
    Sta(0x03);
    Tax();
    LdyImm(0xB4);
CODE_22F297:
    Lda(kDATA_21FC15 + x);
    if (!Z()) goto CODE_22F2A3;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0) + y);
    goto CODE_22F2AC;
CODE_22F2A3:
    Sta(OAMBuffer::Tile(0) + y);
    Lda(kDATA_21FC6D + x);
    Sta(OAMBuffer::Prop(0) + y);
CODE_22F2AC:
    Inx();
    Iny();
    Iny();
    Iny();
    Iny();
    DecM(0x04);
    if (!N()) goto CODE_22F297;
    DecM(0x02E1);
    Lda(0x03);
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Cpy(0x02);
    if (Z()) goto CODE_22F2CB;
    Cpy(0x03);
    if (Z()) goto CODE_22F2CB;
    Cpy(0x12);
    if (!C()) goto CODE_22F2CD;
CODE_22F2CB:
    LdaImm(0x40);
CODE_22F2CD:
    Sta(0x02);
    LdxImm(0xB4);
    Lda(OAMBuffer::XDisp(0) + x);
    Sta(0x00);
    Lda(OAMBuffer::YDisp(0) + x);
    Sta(0x01);
    LdxImm(0xC4);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x01);
    if (Z()) goto CODE_22F2EC;
    Cmp(0x06);
    if (Z()) goto CODE_22F2EE;
    Cmp(0x03);
    if (!C()) goto CODE_22F2EE;
CODE_22F2EC:
    LdxImm(0xB0);
CODE_22F2EE:
    Lda(0x00);
    Clc();
    AdcM(kDATA_21FD5B + y);
    Sta(OAMBuffer::XDisp(0) + x);
    Lda(0x01);
    Clc();
    AdcM(kDATA_21FD45 + y);
    Sta(OAMBuffer::YDisp(0) + x);
    LdaImm(0x8E);
    Cpy(0x07);
    if (!Z()) goto CODE_22F307;
    Dea();
CODE_22F307:
    Sta(OAMBuffer::Tile(0) + x);
    LdaImm(0x23);
    OraM(0x02);
    Sta(OAMBuffer::Prop(0) + x);
    Txa();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x01);
    if (Z()) goto CODE_22F322;
    return;  // RTS
CODE_22F322:
    LdaImm(0x10);
    Sta(0x02);
    LdaImm(0x6E);
    Sta(0x01);
    LdaImm(0x2D);
    Sta(0x03);
    LdaImm(0x3C);
    Sta(0x04);
    LdyImm(0x40);
CODE_22F334:
    LdaImm(0xC8);
    Sta(OAMBuffer::XDisp(44) + y);
    Lda(0x02);
    Sta(OAMBuffer::YDisp(44) + y);
    Lda(0x01);
    Sta(OAMBuffer::Tile(44) + y);
    Lda(0x03);
    Sta(OAMBuffer::Prop(44) + y);
    Phy();
    Ldy(0x04);
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    IncM(0x04);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    Lda(0x02);
    Clc();
    Adc(0x10);
    Sta(0x02);
    Cmp(0x50);
    if (!C()) goto CODE_22F334;
    Cmp(0x60);
    if (Z()) goto CODE_22F370;
    LdaImm(0x2E);
    Sta(0x01);
    LdaImm(0x2C);
    Sta(0x03);
    goto CODE_22F334;
CODE_22F370:
    return;  // RTS
}

// CODE_22F371 ($22F371; line 27295): the wand's motion, then the per-world king, through DATA_22F3BD.
void LevelEngine::CODE_22F371() {
    LdxImm(0x00);
    Lda(0x0669);
    Cmp(0x01);
    if (Z()) goto CODE_22F397;
    Lda(0x0518 + x);
    if (!Z()) goto CODE_22F3B6;
    Lda(0x0669);
    if (Z()) goto CODE_22F38E;
    Stz(0x0669);
    LdaImm(0x07);
    Sta(0x0518 + x);
    goto CODE_22F3B6;
CODE_22F38E:
    IncM(0x0669);
    LdaImm(0xD8);
    Sta(0x8C + x);
    Stz(0x5F + x);
CODE_22F397:
    Stx(0x9B);
    Lda(0x8C + x);
    Clc();
    Adc(0x04);
    Sta(0x8C + x);
    CODE_27A7F0();
    Lda(0x5F + x);
    if (!Z()) goto CODE_22F3B6;
    Stz(0x8C + x);
    Stz(0x4F + x);
    LdaImm(0x02);
    Sta(0x0669);
    LdaImm(0x07);
    Sta(0x0518 + x);
CODE_22F3B6:
    Lda(Ram::Global_CurrentWorld);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22F3BD); i) {
        case 0x00: CODE_22F421(); return;
        case 0x01: CODE_22F3D1(); return;
        case 0x02: CODE_22F420(); return;
        case 0x03: CODE_22F420(); return;
        case 0x04: CODE_22F420(); return;
        case 0x05: CODE_22F421(); return;
        case 0x06: CODE_22F420(); return;
        default: DispatchOverrun("DATA_22F3BD", i);
    }
}

// CODE_22F3D1 ($22F3D1; line 27352).
void LevelEngine::CODE_22F3D1() {
    LdxImm(0x01);
    Lda(0x077B);
    if (Z()) { CODE_22F420(); return; }
    Lda(0x02E2);
    Cmp(0x30);
    if (C()) goto CODE_22F3F0;
    IncM(0x02E2);
    Lda(0x02E2);
    Sta(0x71 + x);
    Stz(0x9E + x);
    Stz(0x0761 + x);
    Stz(0x0669 + x);
    return;  // RTS
CODE_22F3F0:
    Stx(0x9B);
    Lda(0x9E + x);
    Clc();
    Adc(0x01);
    Sta(0x9E + x);
    CODE_27A7E5();
    Lda(0x0071 + x);
    Sta(0x02E2);
    Cmp(0x60);
    if (!C()) { CODE_22F420(); return; }
    IncM(0x0669 + x);
    Lda(0x0669 + x);
    Tax();
    Phx();
    // `LDA.w DATA_22F3CC,x` under DB = $21 reads $21F3CC, not the table in
    // bank $22 (retail: kept).
    Lda(Abs(0xF3CC) + x);
    Ldx(0x9B);
    Sta(0x009E + x);
    Plx();
    Cpx(0x04);
    if (!Z()) { CODE_22F420(); return; }
    IncM(0x077B);
    CODE_22F420();  // falls into it
}

// CODE_22F420 ($22F420; line 27389).
void LevelEngine::CODE_22F420() {}

// CODE_22F421 ($22F421; line 27392).
void LevelEngine::CODE_22F421() {
    LdxImm(0x01);
    Stx(0x9B);
    CODE_27A7F0();
    Lda(0x5F + x);
    Cmp(0xE0);
    if (!Z()) goto CODE_22F43C;
    LdaImm(0x10);
    Sta(0x8C + x);
    Stz(0x4F + x);
    LdaImm(0x01);
    Sta(0x0669 + x);
    goto CODE_22F449;
CODE_22F43C:
    Cmp(0x00);
    if (!Z()) goto CODE_22F449;
    LdaImm(0xF0);
    Sta(0x8C + x);
    Stz(0x4F + x);
    Stz(0x0669 + x);
CODE_22F449:
    return;  // RTS
}

// CODE_23D83B ($23D83B; line 40647): stores A in slot 4 of $0603 and, when $057C allows, places sprite slot 4 on the tile at $0C-$0F.
void LevelEngine::CODE_23D83B() {
    LdxImm(0x04);
    Sta(0x0603 + x);
    Lda(0x057C);
    if (!Z()) goto CODE_23D895;
    CODE_23D567();
    Lda(0x057C);
    if (Z()) goto CODE_23D855;
    LdaImm(0x01);
    Sta(0x057D);
    Sta(0x057E);
CODE_23D855:
    Lda(0x0560);
    Cmp(0x0A);
    if (!Z()) goto CODE_23D895;
    LdxImm(0x04);
    Lda(0x0518 + x);
    if (!Z()) goto CODE_23D895;
    Lda(0x0C);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x0D);
    Sec();
    Sbc(0x10);
    if (C()) goto CODE_23D870;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_23D870:
    And(0xE0);
    Ora(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x0E);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(0x0F);
    And(0xE0);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Tay();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) goto CODE_23D895;
    Cpy(0xE0);
    if (C()) goto CODE_23D895;
    Lda(0x0607);
    Sta(0x0691 + x);
CODE_23D895:
    return;  // RTL
}

// CODE_2AFDFA ($2AFDFA; line 100576): expand 32 2bpp-style bit pairs from [$D8] into the $7FA000 table.
void LevelEngine::CODE_2AFDFA() {
    Rep(0x30);
    LdxImm(0x0000);
    Txy();
CODE_2AFE00:
    LdaLongY(0xD8);
    Sta(0xDB);
CODE_2AFE04:
    Phx();
    Lda(0xDB);
    And(0xC000);
    Asl();
    Rol();
    Rol();
    Rol();
    Rol();
    Tax();
    Lda(kDATA_2AFDEA + x);
    Sta(0x00);
    Lda(kDATA_2AFDEA + 2 + x);
    Plx();
    Sta(0x7FA002 + x);
    Lda(0x00);
    Sta(0x7FA000 + x);
    AslM(0xDB);
    AslM(0xDB);
    Inx();
    Inx();
    Inx();
    Inx();
    Txa();
    Lsr();
    And(0x000F);
    if (!Z()) goto CODE_2AFE04;
    Iny();
    Iny();
    Tya();
    Cmp(0x0040);
    if (!Z()) goto CODE_2AFE00;
    Sep(0x30);
}

} // namespace Games::SMB3
