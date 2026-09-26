// The remaining sprites (M7 unit a), $20F589-$22CA2C: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h).
//
// The unused card items' status-bar refresh (CODE_20F58A), and in bank $22:
// the Thwomps' inits, the sideways and fixed-path Thwomps and the Thwomp
// draw every Thwomp shares; the yellow wavy Cheep-Cheep; the Fire Bro and
// its fireball; the Sledge Bro (the ground pound that stuns the player) and
// its draw; both Spiny eggs; the giant enemies' init (and the Koopa/Goomba
// init aliases stacked on it); the green Cheep-Cheep's init; the horizontal
// green Paratroopa; and the giant Piranha Plants with their draw.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (bank $22 sits at its labels' names in
// this range; CODE_20F58A is at $20F589). Members that share an address
// (the Status01/Status02 entry labels stacked on one body) call the one
// that holds the body. No routine here ends `PLA / PLA / RTS`.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C422 = 0x21C422;  // the sideways Thwomp's X acceleration per direction
constexpr uint32_t kDATA_21C424 = 0x21C424;  // and its top X speed
constexpr uint32_t kDATA_21C426 = 0x21C426;  // and its X speed back home
constexpr uint32_t kDATA_21C428 = 0x21C428;  // the fixed-path Thwomps' X speed per ID - $8D
constexpr uint32_t kDATA_21C42B = 0x21C42B;  // and Y speed
constexpr uint32_t kDATA_21C42E = 0x21C42E;  // the wavy Cheep-Cheep's Y acceleration per direction
constexpr uint32_t kDATA_21C430 = 0x21C430;  // and the Y speed that turns it
constexpr uint32_t kDATA_21C432 = 0x21C432;  // the Fire Bro's facing toward the player
constexpr uint32_t kDATA_21C434 = 0x21C434;  // its fireball's X speed toward the player
constexpr uint32_t kDATA_21C436 = 0x21C436;  // the Sledge Bro's facing toward the player
constexpr uint32_t kDATA_21C43A = 0x21C43A;  // the Sledge Bro's second column X offset per facing
constexpr uint32_t kDATA_21C43C = 0x21C43C;  // the green Spiny egg's facing on a bounce
constexpr uint32_t kDATA_21C43E = 0x21C43E;  // the hatched Spiny's facing
constexpr uint32_t kDATA_21C458 = 0x21C458;  // the green Cheep-Cheep's X speed toward the player
constexpr uint32_t kDATA_21C45A = 0x21C45A;  // the horizontal Paratroopa's X acceleration per direction
constexpr uint32_t kDATA_21C45C = 0x21C45C;  // and the X speed that turns it
constexpr uint32_t kDATA_21C47C = 0x21C47C;  // the giant Piranha Plant's wait per state
// Bank $22: the ExecutePtr tables.
constexpr uint32_t kDATA_22B542 = 0x22B542;  // the sideways Thwomp's three states
constexpr uint32_t kDATA_22B5E0 = 0x22B5E0;  // the fixed-path Thwomp's four
constexpr uint32_t kDATA_22B74A = 0x22B74A;  // the Fire Bro's four
constexpr uint32_t kDATA_22B8EE = 0x22B8EE;  // the Sledge Bro's four
constexpr uint32_t kDATA_22C9C4 = 0x22C9C4;  // the giant Piranha Plant's four

// Tiles.
constexpr uint8_t kThwompRightColumnTopTile = 0xB0;     // and +1 below it
constexpr uint8_t kThwompRightColumnBottomTile = 0xBA;  // and +1 below it
constexpr uint8_t kSledgeBroHeadTile = 0x5E;            // and +1 below it
constexpr uint8_t kSledgeBroThrowingHeadTile = 0x54;    // and +1 below it
constexpr uint8_t kSledgeBroBodyTileA = 0x5A;           // odd animation frames, and +1
constexpr uint8_t kSledgeBroBodyTileB = 0x6C;           // even animation frames, and +1
// OAM property bits.
constexpr uint8_t kPropXFlip = 0x40;
constexpr uint8_t kPropYFlip = 0x80;
constexpr uint8_t kPropNoYFlip = 0x7F;
constexpr uint8_t kPropPriorityMask = 0xCF;   // AND: clears the priority bits
constexpr uint8_t kGiantPiranhaPriority = 0x20;

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// CODE_20F58A ($20F589; line 10345): add item card A, then fall into
// CODE_20F58D (Game's StatusBarCards_CODE_20F58D) to redraw the three card
// slots -- as written. But the `JSR CODE_20F60D` reaches a routine that ends
// RTL: the RTL pulls the JSR's two bytes plus one byte of CODE_20F58A's own
// caller's return address as the bank, and the cartridge runs off into
// garbage (the oracle ends up executing bank $FE). Only the unused
// card-item sprites $21-$23 (CODE_289489, when touched) get here, so no
// retail level reaches it. The card is added as the cartridge adds it; the
// crash itself cannot be reproduced, so the unit stops here, as it does on
// a dispatch overrun.
void LevelEngine::CODE_20F58A() {
    CODE_20F60D();
    Untranslated("CODE_20F58A: JSR to CODE_20F60D, which returns with RTL (the retail crash)");
}

// --- the Thwomps --------------------------------------------------------------

// SMB3_NorSpr08A_NormalThwomp_Status01_Main ($22B3F5; line 22618): the
// Thwomp's init -- its home Y, then CODE_22B3F9.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::NorSpr08A_NormalThwomp_InitialYPosLo + x);
    CODE_22B3F9();
}

// CODE_22B3F9 ($22B3F9; line 22622): every Thwomp's init -- 4 pixels right
// (A is the new X low byte on return).
void LevelEngine::CODE_22B3F9() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    CODE_22B400();
}

// CODE_22B400 ($22B400; line 22627): RTL.
void LevelEngine::CODE_22B400() {}

// CODE_22B489 ($22B489; line 22638): the Thwomp draw -- the generic left
// half (CODE_279F52), then the right half mirrored from it; the smoke while
// $0520 runs.
void LevelEngine::CODE_22B489() {
    Lda(0x0520 + x);
    if (Z()) goto CODE_22B492;
    CODE_27DF2F();
CODE_22B492:
    Stz(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279F52();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0xDC);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    Adc(0x10);
    Sta(Xd(4) + y);
    Sta(Xd(5) + y);
    Sta(Xd(6) + y);
    Sta(Xd(7) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    LsrM(0x00);
    if (C()) goto CODE_22B4C9;
    Pha();
    Sta(Yd(4) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
    Pla();
CODE_22B4C9:
    LsrM(0x00);
    if (C()) goto CODE_22B4D9;
    Clc();
    Adc(0x10);
    Sta(Yd(5) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(7) + y);
CODE_22B4D9:
    Lda(Pr(0) + y);
    Ora(kPropXFlip);
    Sta(Pr(4) + y);
    Sta(Pr(5) + y);
    Sta(Pr(6) + y);
    Sta(Pr(7) + y);
    LdaImm(kThwompRightColumnTopTile);
    Sta(Tl(4) + y);
    Ina();
    Sta(Tl(6) + y);
    LdaImm(kThwompRightColumnBottomTile);
    Sta(Tl(5) + y);
    Ina();
    Sta(Tl(7) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDC);
    Rol();
    Rol();
    Rol();
    Rol();
    And(0x01);
    Sta(Sz(4) + y);
    Sta(Sz(5) + y);
    Sta(Sz(6) + y);
    Sta(Sz(7) + y);
    Sep(0x10);
}

// SMB3_NorSpr08B_LeftMovingThwomp_Status01_Main ($22B51B; line 22713), 08C's
// too: the sideways Thwomp's init -- its home X after the shift.
void LevelEngine::SMB3_NorSpr08B_LeftMovingThwomp_Status01_Main() { CODE_22B51B(); }
void LevelEngine::SMB3_NorSpr08C_RightMovingThwomp_Status01_Main() { CODE_22B51B(); }

// CODE_22B51B ($22B51B; line 22716).
void LevelEngine::CODE_22B51B() {
    CODE_22B3F9();
    Sta(Ram::NorSprXXX_SidewaysMovingThwomp_InitialXPosLo + x);
}

// SMB3_NorSpr08B_LeftMovingThwomp_Status02_Main ($22B522; line 22724), 08C's
// too: the sideways Thwomp's frame.
void LevelEngine::SMB3_NorSpr08B_LeftMovingThwomp_Status02_Main() { CODE_22B522(); }
void LevelEngine::SMB3_NorSpr08C_RightMovingThwomp_Status02_Main() { CODE_22B522(); }

// CODE_22B522 ($22B522; line 22727).
void LevelEngine::CODE_22B522() {
    CODE_22B489();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) return;
    Lda(0x9C);
    if (!Z()) return;
    CODE_279BC8();
    CODE_279B70();
    CODE_22B53C();
}

// CODE_22B53C ($22B53C; line 22740): its state, through DATA_22B542 (the
// index is not masked).
void LevelEngine::CODE_22B53C() {
    Lda(Ram::NorSprXXX_SidewaysMovingThwomp_CurrentState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B542); i) {
        case 0x00: CODE_22B548(); return;
        case 0x01: CODE_22B575(); return;
        case 0x02: CODE_22B596(); return;
        default: DispatchOverrun("DATA_22B542", i);
    }
}

// CODE_22B548 ($22B548; line 22749): wait for the player to come within
// range on the side the Thwomp moves toward.
void LevelEngine::CODE_22B548() {
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) return;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x70);
    Cmp(0xE8);
    if (C()) return;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr08B_LeftMovingThwomp);
    Sta(0x00);
    CpyM(0x00);
    if (Z()) return;
    Tya();
    Sta(Ram::NorSprXXX_SidewaysMovingThwomp_XSpeedIndex + x);
    IncM(Ram::NorSprXXX_SidewaysMovingThwomp_CurrentState + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x3B);
    Sta(Ram::NorSprXXX_SidewaysMovingThwomp_PhaseTimer + x);
}

// CODE_22B575 ($22B575; line 22773): the charge, accelerating to top speed.
void LevelEngine::CODE_22B575() {
    Lda(Ram::NorSprXXX_SidewaysMovingThwomp_PhaseTimer + x);
    if (!Z()) goto CODE_22B581;
    IncM(Ram::NorSprXXX_SidewaysMovingThwomp_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::NorSprXXX_SidewaysMovingThwomp_PhaseTimer + x);
CODE_22B581:
    CODE_27A7F0();
    Ldy(Ram::NorSprXXX_SidewaysMovingThwomp_XSpeedIndex + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C424 + y);
    if (Z()) return;
    Clc();
    AdcM(kDATA_21C422 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// CODE_22B596 ($22B596; line 22791): the pause, then back home.
void LevelEngine::CODE_22B596() {
    Lda(Ram::NorSprXXX_SidewaysMovingThwomp_PhaseTimer + x);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(Ram::NorSprXXX_SidewaysMovingThwomp_InitialXPosLo + x);
    if (!Z()) goto CODE_22B5A4;
    Stz(Ram::NorSprXXX_SidewaysMovingThwomp_CurrentState + x);
    return;
CODE_22B5A4:
    Ldy(Ram::NorSprXXX_SidewaysMovingThwomp_XSpeedIndex + x);
    Lda(kDATA_21C426 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7F0();
}

// SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main ($22B5B1; line
// 22811), 08E's and 08F's too: the fixed-path Thwomp's init -- its X and Y
// speeds per ID, then CODE_22B3F9 (a JMP).
void LevelEngine::SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr08D_FixedVerticalMovementThwomp);
    Tay();
    Lda(kDATA_21C428 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(kDATA_21C42B + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_22B3F9();
}
void LevelEngine::SMB3_NorSpr08E_FixedDiagonalTLToBRMovementThwomp_Status01_Main() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main();
}
void LevelEngine::SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status01() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main();
}
void LevelEngine::SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status01_Main() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main();
}

// SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main ($22B5C5; line
// 22830), 08E's and 08F's too: the fixed-path Thwomp's frame.
void LevelEngine::SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main() {
    CODE_22B489();
    Lda(0x9C);
    if (!Z()) { CODE_22B5D7(); return; }
    CODE_279BC8();
    CODE_279B70();
    CODE_22B5D8();
    CODE_22B5D7();
}
void LevelEngine::SMB3_NorSpr08E_FixedDiagonalTLToBRMovementThwomp_Status02_Main() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main();
}
void LevelEngine::SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status02() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main();
}
void LevelEngine::SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status02_Main() {
    SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main();
}

// CODE_22B5D7 ($22B5D7; line 22842): RTL.
void LevelEngine::CODE_22B5D7() {}

// CODE_22B5D8 ($22B5D8; line 22845): its state, through DATA_22B5E0.
void LevelEngine::CODE_22B5D8() {
    Lda(Ram::NorSprXXX_FixedMovementThwomp_CurrentState + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B5E0); i) {
        case 0x00: CODE_22B5E8(); return;
        case 0x01: CODE_22B605(); return;
        case 0x02: CODE_22B5E8(); return;
        case 0x03: CODE_22B605(); return;
        default: DispatchOverrun("DATA_22B5E0", i);
    }
}

// CODE_22B5E8 ($22B5E8; line 22856): the pause at an end -- reverse both
// speeds when it runs out.
void LevelEngine::CODE_22B5E8() {
    Lda(Ram::NorSprXXX_FixedMovementThwomp_PhaseTimer + x);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::NorSprXXX_FixedMovementThwomp_CurrentState + x);
    LdaImm(0x80);
    Sta(Ram::NorSprXXX_FixedMovementThwomp_PhaseTimer + x);
}

// CODE_22B605 ($22B605; line 22871): the move.
void LevelEngine::CODE_22B605() {
    Lda(Ram::NorSprXXX_FixedMovementThwomp_PhaseTimer + x);
    if (!Z()) goto CODE_22B611;
    IncM(Ram::NorSprXXX_FixedMovementThwomp_CurrentState + x);
    LdaImm(0x3C);
    Sta(Ram::NorSprXXX_FixedMovementThwomp_PhaseTimer + x);
CODE_22B611:
    CODE_27A7F0();
    CODE_27A7E5();
}

// --- the yellow wavy Cheep-Cheep, the Fire Bro ---------------------------------

// SMB3_NorSpr088_YellowWavyCheepCheep_Status02_Main ($22B61A; line 22885):
// swim along its facing, bobbing up and down.
void LevelEngine::SMB3_NorSpr088_YellowWavyCheepCheep_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_22B659;
    LdaImm(0x10);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_22B627;
    LdaImm(0xF0);
CODE_22B627:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_279BB8();
    CODE_279BC4();
    IncM(Ram::NorSpr088_YellowWavyCheepCheep_AnimationFrameCounter + x);
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::NorSpr088_YellowWavyCheepCheep_AnimationFrameCounter + x);
    And(0x01);
    if (!Z()) goto CODE_22B655;
    Lda(Ram::NorSpr088_YellowWavyCheepCheep_VerticalMovementDirection + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C42E + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C430 + y);
    if (!Z()) goto CODE_22B655;
    IncM(Ram::NorSpr088_YellowWavyCheepCheep_VerticalMovementDirection + x);
CODE_22B655:
    CODE_279B70();
CODE_22B659:
    Lda(Ram::NorSpr088_YellowWavyCheepCheep_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr088_YellowWavyCheepCheep_AnimationFrame + x);
    CODE_22D34B();
    CODE_22CBA6();
}

// SMB3_NorSpr087_FireBro_Status01_Main ($22B66A; line 22929): the Fire
// Bro's init -- its timers; falls into the RTL below.
void LevelEngine::SMB3_NorSpr087_FireBro_Status01_Main() {
    Lda(Ram::Global_RandomByte02 + x);
    Sta(Ram::NorSpr087_FireBro_WaitBeforeJumpingTimer + x);
    LdaImm(0x90);
    Sta(Ram::NorSpr087_FireBro_WaitBeforeSpitting + x);
    SMB3_NorSpr088_YellowWavyCheepCheep_Status01_Main();
}

// SMB3_NorSpr088_YellowWavyCheepCheep_Status01_Main ($22B675; line 22936):
// RTL (the wavy Cheep-Cheep has no init).
void LevelEngine::SMB3_NorSpr088_YellowWavyCheepCheep_Status01_Main() {}

// SMB3_NorSpr087_FireBro_Status02_Main ($22B676; line 22942): the Fire
// Bro's frame -- face the player, spit, hop, jump, pace.
void LevelEngine::SMB3_NorSpr087_FireBro_Status02_Main() {
    CODE_279BC4();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C432 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    IncM(Ram::NorSpr087_FireBro_WaitBeforeSpitting + x);
    Lda(Ram::NorSpr087_FireBro_WaitBeforeSpitting + x);
    Cmp(0xA0);
    if (!Z()) goto CODE_22B69F;
    Stz(Ram::NorSpr087_FireBro_WaitBeforeSpitting + x);
    LdaImm(0x50);
    Ldy(Ram::Global_RandomByte02 + x);
    if (!N()) goto CODE_22B69A;
    LdaImm(0x30);
CODE_22B69A:
    Sta(Ram::NorSpr087_FireBro_SpitAnimationTimer + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
CODE_22B69F:
    LdyImm(0x00);
    Lda(Ram::NorSpr087_FireBro_WalkingFrameCounter + x);
    And(0x08);
    if (Z()) goto CODE_22B6A9;
    Iny();
CODE_22B6A9:
    Lda(Ram::NorSpr087_FireBro_SpitAnimationTimer + x);
    if (Z()) goto CODE_22B6C3;
    Cmp(0x20);
    if (!Z()) goto CODE_22B6C1;
    Lda(Ram::Global_RandomByte02 + x);
    if (N()) goto CODE_22B6C1;
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B6C1;
    LdaImm(0xC8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22B6C1:
    LdyImm(0x02);
CODE_22B6C3:
    Tya();
    Sta(Ram::NorSpr087_FireBro_AnimationFrame + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(0x9C);
    if (!Z()) return;
    CODE_279B6C();
    Lda(Ram::NorSpr087_FireBro_SpitAnimationTimer + x);
    Cmp(0x40);
    if (C()) goto CODE_22B6FC;
    And(0x1F);
    Cmp(0x0F);
    if (!Z()) goto CODE_22B6FC;
    CODE_22B7AB();
CODE_22B6FC:
    Lda(Ram::NorSpr087_FireBro_SpitAnimationTimer + x);
    if (!Z()) goto CODE_22B705;
    Lda(Ram::NorSpr087_FireBro_IsJumpingFlag + x);
    if (Z()) goto CODE_22B716;
CODE_22B705:
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    Stz(Ram::NorSpr087_FireBro_IsJumpingFlag + x);
    CODE_278B67();
    return;
CODE_22B716:
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    if (Z()) goto CODE_22B71E;
    DecM(Ram::NorSpr087_FireBro_PhaseTimer + x);
CODE_22B71E:
    IncM(Ram::NorSpr087_FireBro_WaitBeforeJumpingTimer + x);
    Lda(Ram::NorSpr087_FireBro_WaitBeforeJumpingTimer + x);
    And(0x1F);
    if (!Z()) goto CODE_22B73E;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    if (!Z()) goto CODE_22B73E;
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22B73E;
    IncM(Ram::NorSpr087_FireBro_IsJumpingFlag + x);
    LdaImm(0xD8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    return;
CODE_22B73E:
    CODE_22B742();
}

// CODE_22B742 ($22B742; line 23048): its pacing state, through DATA_22B74A.
void LevelEngine::CODE_22B742() {
    Lda(Ram::NorSpr087_FireBro_CurrentState + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B74A); i) {
        case 0x00: CODE_22B752(); return;
        case 0x01: CODE_22B765(); return;
        case 0x02: CODE_22B773(); return;
        case 0x03: CODE_22B765(); return;
        default: DispatchOverrun("DATA_22B74A", i);
    }
}

// CODE_22B752 ($22B752; line 23059): walk left.
void LevelEngine::CODE_22B752() {
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B75E;
    IncM(Ram::NorSpr087_FireBro_CurrentState + x);
    LdaImm(0x10);
    Sta(Ram::NorSpr087_FireBro_PhaseTimer + x);
CODE_22B75E:
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_22B783();
}

// CODE_22B765 ($22B765; line 23070): stand (keeping the X speed).
void LevelEngine::CODE_22B765() {
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    if (!Z()) { CODE_22B799(); return; }
    IncM(Ram::NorSpr087_FireBro_CurrentState + x);
    LdaImm(0x20);
    Sta(Ram::NorSpr087_FireBro_PhaseTimer + x);
    CODE_22B799();  // BRA
}

// CODE_22B773 ($22B773; line 23079): walk right.
void LevelEngine::CODE_22B773() {
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B77F;
    IncM(Ram::NorSpr087_FireBro_CurrentState + x);
    LdaImm(0x10);
    Sta(Ram::NorSpr087_FireBro_PhaseTimer + x);
CODE_22B77F:
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_22B783();
}

// CODE_22B783 ($22B783; line 23088): a hop every $40 frames of the timer.
void LevelEngine::CODE_22B783() {
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    And(0x3F);
    if (!Z()) { CODE_22B799(); return; }
    Lda(Ram::NorSpr087_FireBro_PhaseTimer + x);
    And(0x40);
    Asl();
    Asl();
    LdaImm(0xE0);
    if (!C()) goto CODE_22B797;
    LdaImm(0xD8);
CODE_22B797:
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_22B799();
}

// CODE_22B799 ($22B799; line 23101): gravity, and the landing.
void LevelEngine::CODE_22B799() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    IncM(Ram::NorSpr087_FireBro_WalkingFrameCounter + x);
    CODE_278B67();
}

// CODE_22B7AB ($22B7AB; line 23111): spit a fireball toward the player.
// The carry (no free slot) is not tested (retail).
void LevelEngine::CODE_22B7AB() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    LdaImm(Def::Define_SMAS_Sound0063_ShootFireball);
    Sta(Ram::Global_SoundCh3);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x03);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x20);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Sty(0x00);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C434 + y);
    Ldy(0x00);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(Def::SpriteID_ExtSpr0C_FireBroFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
}

// --- the Sledge Bro -------------------------------------------------------------

// SMB3_NorSpr086_SledgeBro_Status01_Main ($22B7F0; line 23145): its init.
void LevelEngine::SMB3_NorSpr086_SledgeBro_Status01_Main() {
    IncM(0x1FF9 + x);
}

// SMB3_NorSpr086_SledgeBro_Status02_Main ($22B7F4; line 23153): the Sledge
// Bro's frame -- the stun, facing, the hammers, the jump and its landing
// (the shake, the smoke, stunning a grounded player), walking.
void LevelEngine::SMB3_NorSpr086_SledgeBro_Status02_Main() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_22B7FF;
    CODE_22B943();
    return;
CODE_22B7FF:
    Lda(Ram::NorSpr086_SledgeBro_StunPlayerTimer + x);
    if (Z()) goto CODE_22B81C;
    Lda(0xA6);
    if (!Z()) goto CODE_22B81C;
    IncM(0xA6);
    LdaImm(0x20);
    Sta(Ram::Level_Player_DisableControlsTimer);
    LdaImm(0xF0);
    Sta(Ram::Level_Player_YSpeed);
    DecM(Ram::Level_Player_YPosLo);
    Ldy(Ram::Level_Player_YPosLo);
    Iny();
    if (!Z()) goto CODE_22B81C;
    DecM(Ram::Level_Player_YPosHi);
CODE_22B81C:
    CODE_279BC4();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C436 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::NorSpr086_SledgeBro_DisplaySmokeTimer + x);
    if (Z()) goto CODE_22B836;
    DecM(Ram::NorSpr086_SledgeBro_DisplaySmokeTimer + x);
    CODE_27DF2F();
CODE_22B836:
    Txa();
    Asl();
    Asl();
    Asl();
    AdcM(0x0565);  // no CLC: the carry is the last ASL's (retail)
    And(0x3F);
    OraM(Ram::NorSpr086_SledgeBro_ThrowAnimationTimer + x);
    if (!Z()) goto CODE_22B84D;
    LdaImm(0x10);
    Sta(Ram::NorSpr086_SledgeBro_ThrowAnimationTimer + x);
    CODE_22B366();
CODE_22B84D:
    LdyImm(0x00);
    Lda(Ram::NorSpr086_SledgeBro_WalkingFrameCounter + x);
    And(0x10);
    if (Z()) goto CODE_22B857;
    Iny();
CODE_22B857:
    Lda(Ram::NorSpr086_SledgeBro_ThrowAnimationTimer + x);
    if (Z()) goto CODE_22B85E;
    Iny();
    Iny();
CODE_22B85E:
    Tya();
    Sta(Ram::NorSpr086_SledgeBro_AnimationFrame + x);
    CODE_22B943();
    Lda(0x9C);
    if (!Z()) return;
    Lda(Ram::NorSpr086_SledgeBro_IsJumpingFlag + x);
    if (Z()) goto CODE_22B8BE;
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_278B93();
    CODE_279B6C();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_22B887;
    Cmp(0x70);
    if (C()) goto CODE_22B89B;
    goto CODE_22B88C;  // BCC, always taken
CODE_22B887:
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_22B88C:
    Lsr();
    Lsr();
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_22B894;
    Lsr();
    Lsr();
CODE_22B894:
    Clc();
    Adc(0x01);
    AdcM(Ram::Level_NorSpr_YSpeed + x);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22B89B:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    Stz(Ram::NorSpr086_SledgeBro_IsJumpingFlag + x);
    LdaImm(0x0C);
    Sta(Ram::Level_ShakeLayer1Timer);
    Sta(Ram::NorSpr086_SledgeBro_DisplaySmokeTimer + x);
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    CODE_278B67();
    Lda(0xA6);
    if (!Z()) return;
    LdaImm(0x40);
    Sta(Ram::NorSpr086_SledgeBro_StunPlayerTimer + x);
    return;
CODE_22B8BE:
    Lda(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
    if (Z()) goto CODE_22B8C6;
    DecM(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
CODE_22B8C6:
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    AdcM(0x0565);  // no CLC (retail)
    And(0x7F);
    if (!Z()) goto CODE_22B8E2;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    if (Z()) goto CODE_22B8E2;
    IncM(Ram::NorSpr086_SledgeBro_IsJumpingFlag + x);
    LdaImm(0xA8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    return;
CODE_22B8E2:
    CODE_22B8E6();
}

// CODE_22B8E6 ($22B8E6; line 23286): its pacing state, through DATA_22B8EE.
void LevelEngine::CODE_22B8E6() {
    Lda(Ram::NorSpr086_SledgeBro_CurrentState + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B8EE); i) {
        case 0x00: CODE_22B8F6(); return;
        case 0x01: CODE_22B908(); return;
        case 0x02: CODE_22B91D(); return;
        case 0x03: CODE_22B908(); return;
        default: DispatchOverrun("DATA_22B8EE", i);
    }
}

// CODE_22B8F6 ($22B8F6; line 23297): walk left.
void LevelEngine::CODE_22B8F6() {
    Lda(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B902;
    IncM(Ram::NorSpr086_SledgeBro_CurrentState + x);
    LdaImm(0x20);
    Sta(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
CODE_22B902:
    LdaImm(0xFC);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_22B92D();  // BRA
}

// CODE_22B908 ($22B908; line 23308): stand.
void LevelEngine::CODE_22B908() {
    Lda(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B914;
    IncM(Ram::NorSpr086_SledgeBro_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
CODE_22B914:
    CODE_278B93();
    CODE_279B6C();
}

// CODE_22B91D ($22B91D; line 23319): walk right.
void LevelEngine::CODE_22B91D() {
    Lda(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
    if (!Z()) goto CODE_22B929;
    IncM(Ram::NorSpr086_SledgeBro_CurrentState + x);
    LdaImm(0x20);
    Sta(Ram::NorSpr086_SledgeBro_PhaseTimer + x);
CODE_22B929:
    LdaImm(0x04);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_22B92D();
}

// CODE_22B92D ($22B92D; line 23328): gravity, and the landing.
void LevelEngine::CODE_22B92D() {
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_279B6C();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    IncM(Ram::NorSpr086_SledgeBro_WalkingFrameCounter + x);
    CODE_278B67();
}

// CODE_22B943 ($22B943; line 23339): the Sledge Bro draw -- the generic
// left column 8 pixels over when facing right, then the right column.
// With the top row on screen, the bottom row's Y goes on from the top's
// +8, so it lands 8 pixels lower than when the top row is off (retail).
void LevelEngine::CODE_22B943() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(kPropXFlip);
    if (Z()) goto CODE_22B966;
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
CODE_22B966:
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(kPropXFlip);
    if (Z()) goto CODE_22B97E;
    Iny();
CODE_22B97E:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(kDATA_21C43A + y);
    Sta(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x01);
    Sta(Xd(4) + y);
    Sta(Xd(5) + y);
    Sta(Xd(6) + y);
    Sta(Xd(7) + y);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    LsrM(0x00);
    if (C()) goto CODE_22B9AC;
    Sta(Yd(4) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
CODE_22B9AC:
    LsrM(0x00);
    if (C()) goto CODE_22B9BC;
    Clc();
    Adc(0x08);
    Sta(Yd(5) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(7) + y);
CODE_22B9BC:
    Lda(Pr(0) + y);
    Sta(Pr(4) + y);
    Sta(Pr(5) + y);
    Sta(Pr(6) + y);
    Sta(Pr(7) + y);
    LdaImm(0x00);
    CmpM(Ram::NorSpr086_SledgeBro_ThrowAnimationTimer + x);
    LdaImm(kSledgeBroHeadTile);
    if (C()) goto CODE_22B9D6;
    LdaImm(kSledgeBroThrowingHeadTile);
CODE_22B9D6:
    Sta(Tl(4) + y);
    Ina();
    Sta(Tl(6) + y);
    Lda(Ram::NorSpr086_SledgeBro_AnimationFrame + x);
    Lsr();
    LdaImm(kSledgeBroBodyTileA);
    if (C()) goto CODE_22B9E7;
    LdaImm(kSledgeBroBodyTileB);
CODE_22B9E7:
    Sta(Tl(5) + y);
    Ina();
    Sta(Tl(7) + y);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!N()) goto CODE_22BA0F;
    Lda(Tl(4) + y);
    Pha();
    Lda(Tl(7) + y);
    Sta(Tl(4) + y);
    Pla();
    Sta(Tl(7) + y);
    Lda(Tl(6) + y);
    Pha();
    Lda(Tl(5) + y);
    Sta(Tl(6) + y);
    Pla();
    Sta(Tl(5) + y);
CODE_22BA0F:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(kPropXFlip);
    if (Z()) goto CODE_22BA25;
    Lda(0x1CEF);
    Rol();
    Rol();
    goto CODE_22BA2C;  // BRA
CODE_22BA25:
    Lda(0x1CEF);
    Rol();
    Rol();
    Rol();
    Rol();
CODE_22BA2C:
    And(0x01);
    Sta(Sz(4) + y);
    Sta(Sz(5) + y);
    Sta(Sz(6) + y);
    Sta(Sz(7) + y);
    Sep(0x10);
}

// --- the Spiny eggs ---------------------------------------------------------------

// SMB3_NorSpr085_GreenSpinyEgg_Status02_Main ($22BA3D; line 23470): the
// green egg -- bounce along (half the X speed in water), and draw it only
// within a screen or so of the camera.
void LevelEngine::SMB3_NorSpr085_GreenSpinyEgg_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_22BAAD;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_22BAAD;
    CODE_279BC4();
    Lda(0x06B7 + x);
    Pha();
    SMB3_HandleNormalSpriteGravity_Main();
    Pla();
    if (!Z()) goto CODE_22BA61;
    Lda(0x06B7 + x);
    if (Z()) goto CODE_22BA61;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
CODE_22BA61:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22BA6B;
    CODE_279906();
CODE_22BA6B:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22BA9C;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Pha();
    CODE_278B67();
    Pla();
    Cmp(0x10);
    if (N()) goto CODE_22BA91;
    Lsr();
    Eor(0xFF);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C43C + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    goto CODE_22BA9C;  // BRA
CODE_22BA91:
    LdaImm(0x0C);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_22BA9A;
    LdaImm(0xF4);
CODE_22BA9A:
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22BA9C:
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_22BAA6;
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22BAA6:
    CODE_279B6C();
    CODE_22C3F9();
CODE_22BAAD:
    LdyImm(0x00);
    Lda(0x0565);
    And(0x08);
    if (Z()) goto CODE_22BAB7;
    Iny();
CODE_22BAB7:
    Tya();
    Sta(0x0669 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Xba();
    if (!N()) goto CODE_22BAD2;
    Eor(0xFF);
    Ina();
CODE_22BAD2:
    Cmp(0x02);
    if (C()) return;
    CODE_22BADB();
}

// CODE_22BADB ($22BADB; line 23557): draw the green egg -- the right column
// mirrored, the rows swapped when it is Y-flipped.
void LevelEngine::CODE_22BADB() {
    CODE_22CBA0();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Pr(0) + y);
    Pha();
    And(kPropNoYFlip);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    Ora(kPropXFlip);
    Sta(Pr(1) + y);
    Sta(Pr(3) + y);
    Pla();
    And(kPropYFlip);
    if (Z()) goto CODE_22BB17;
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
CODE_22BB17:
    Sep(0x10);
}

// SMB3_NorSpr084_RedSpinyEgg_Status02_Main ($22BB1A; line 23591): the red
// egg -- fall (slowly in water), hatch into a Spiny on landing.
void LevelEngine::SMB3_NorSpr084_RedSpinyEgg_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_22BB7C;
    CODE_279BC4();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr084_RedSpinyEgg_AnimationFrame + x);
    Lda(0x06B7 + x);
    if (Z()) goto CODE_22BB40;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Pha();
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
    SMB3_HandleNormalSpriteGravity_Main();
    Pla();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    goto CODE_22BB56;  // BRA
CODE_22BB40:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x30);
    if (!N()) goto CODE_22BB4A;
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_22BB4A:
    CODE_27A7E5();
    CODE_27A7F0();
    CODE_278B9B();
CODE_22BB56:
    CODE_279B6C();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_22BB7C;
    LdaImm(Def::SpriteID_NorSpr071_Spiny);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C43E + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_278B67();
    Lda(0x06B7 + x);
    if (!Z()) goto CODE_22BB7C;
    LdaImm(0xF2);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22BB7C:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_22BB86;
    CODE_279906();
CODE_22BB86:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Xba();
    if (!N()) goto CODE_22BB9D;
    Eor(0xFF);
    Ina();
CODE_22BB9D:
    Cmp(0x02);
    if (C()) return;
    CODE_22CBA0();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Pr(1) + y);
    Ora(kPropYFlip);
    Sta(Pr(1) + y);
    Lda(Pr(3) + y);
    Ora(kPropYFlip);
    Sta(Pr(3) + y);
    Lda(Tl(1) + y);
    Pha();
    Lda(Tl(3) + y);
    Sta(Tl(1) + y);
    Pla();
    Sta(Tl(3) + y);
    Sep(0x10);
}

// --- the giant enemies' and the Koopas' inits -------------------------------------

// SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main ($22C1F5; line 24043) and
// the other giant enemies' (7B, 7C, 7E): flag the giant, then the Koopas'
// init CODE_22C1F8 (face the player).
void LevelEngine::SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main() {
    IncM(0x1FF9 + x);
    CODE_22C1F8();
}
void LevelEngine::SMB3_NorSpr07B_GiantRedKoopa_Status01_Main() { SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main(); }
void LevelEngine::SMB3_NorSpr07C_GiantGoomba_Status01() { SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main(); }
void LevelEngine::SMB3_NorSpr07C_GiantGoomba_Status01_Main() { SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main(); }
void LevelEngine::SMB3_NorSpr07E_BouncingGiantGreenParakoopa_Status01() {
    SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main();
}
void LevelEngine::SMB3_NorSpr07E_BouncingGiantGreenParakoopa_Status01_Main() {
    SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main();
}

// SMB3_NorSpr06C_GreenKoopa_Status01 ($22C1F8; line 24051), 071's and 072's
// entry labels: CODE_22C1F8.
void LevelEngine::SMB3_NorSpr06C_GreenKoopa_Status01() { CODE_22C1F8(); }
void LevelEngine::SMB3_NorSpr071_Spiny_Status01_Main() { CODE_22C1F8(); }
void LevelEngine::SMB3_NorSpr072_Goomba_Status01() { CODE_22C1F8(); }

// SMB3_NorSpr076_FlyingRedCheepCheep_Status01_Main ($22C202; line 24074) and
// the other entry labels on CODE_22C1F8's RTL: no init.
void LevelEngine::SMB3_NorSpr076_FlyingRedCheepCheep_Status01_Main() {}
void LevelEngine::SMB3_NorSpr078_BulletBill_Status01() {}
void LevelEngine::SMB3_NorSpr079_HomingBill_Status01_Main() {}
void LevelEngine::SMB3_NorSpr080_HorizontalGreenParakoopa_Status01() {}
void LevelEngine::SMB3_NorSpr080_HorizontalGreenParakoopa_Status01_Main() {}
void LevelEngine::SMB3_NorSpr084_RedSpinyEgg_Status01() {}
void LevelEngine::SMB3_NorSpr084_RedSpinyEgg_Status01_Main() {}
void LevelEngine::SMB3_NorSpr085_GreenSpinyEgg_Status01() {}
void LevelEngine::SMB3_NorSpr085_GreenSpinyEgg_Status01_Main() {}

// SMB3_NorSpr077_GreenCheepCheep_Status01_Main ($22C203; line 24090): the
// green Cheep-Cheep's init -- in water, swimming toward the player, its
// patrol $30 either side of the start.
void LevelEngine::SMB3_NorSpr077_GreenCheepCheep_Status01_Main() {
    IncM(0x06B7 + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C458 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Stz(0x0689 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    Sbc(0x30);
    Sta(0x1CC8 + x);
    Clc();
    Adc(0x60);
    Sta(0x1CCD + x);
}

// SMB3_NorSpr07B_GiantRedKoopa_Status02_Main ($22C221; line 24111): the red
// Koopa's frame.
void LevelEngine::SMB3_NorSpr07B_GiantRedKoopa_Status02_Main() { SMB3_NorSpr06D_RedKoopa_Status02_Main(); }

// SMB3_NorSpr080_HorizontalGreenParakoopa_Status02_Main ($22C27B; line
// 24160): the horizontally flying Paratroopa -- swing left and right,
// bobbing.
void LevelEngine::SMB3_NorSpr080_HorizontalGreenParakoopa_Status02_Main() {
    CODE_279BC8();
    CODE_22C4BF();
    Lda(0x9C);
    if (!Z()) goto CODE_22C2D0;
    LdyImm(0x40);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_22C294;
    if (!N()) goto CODE_22C290;
    LdyImm(0x00);
CODE_22C290:
    Tya();
    Sta(0x0679 + x);
CODE_22C294:
    IncM(0x68 + x);
    Lda(0x68 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_22C2D0;
    IncM(0x4D + x);
    Lda(0x4D + x);
    And(0x03);
    if (!Z()) goto CODE_22C2D0;
    Lda(0x1FD2 + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C45A + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C45C + y);
    if (!Z()) goto CODE_22C2D0;
    IncM(0x1FD2 + x);
    LdaImm(0x30);
    Sta(0x0518 + x);
CODE_22C2D0:
    LdyImm(0x02);
    Lda(0x68 + x);
    And(0x20);
    if (Z()) goto CODE_22C2DA;
    LdyImm(0xFE);
CODE_22C2DA:
    Sty(Ram::Level_NorSpr_YSpeed + x);
    CODE_279B70();
}

// SMB3_NorSpr071_Spiny_Status02_Main ($22C329; line 24261) and the other
// entry labels on CODE_22C329: the shared Koopa/Goomba frame, whose body is
// SMB3_NorSpr06C_GreenKoopa_Status02_Main.
void LevelEngine::SMB3_NorSpr071_Spiny_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }
void LevelEngine::SMB3_NorSpr07A_GiantGreenKoopa_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }
void LevelEngine::SMB3_NorSpr07C_GiantGoomba_Status02() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }
void LevelEngine::SMB3_NorSpr07C_GiantGoomba_Status02_Main() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }
void LevelEngine::SMB3_NorSpr07E_BouncingGiantGreenParakoopa_Status02() {
    SMB3_NorSpr06C_GreenKoopa_Status02_Main();
}
void LevelEngine::SMB3_NorSpr07E_BouncingGiantGreenParakoopa_Status02_Main() {
    SMB3_NorSpr06C_GreenKoopa_Status02_Main();
}
void LevelEngine::CODE_22C329() { SMB3_NorSpr06C_GreenKoopa_Status02_Main(); }

// --- the giant Piranha Plants -------------------------------------------------------

// SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status01_Main ($22C968; line
// 25115): 4 pixels right in a small pipe.
void LevelEngine::SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status01_Main() {
    LdaImm(0x04);
    CODE_22C96E();  // BNE, always taken
}

// SMB3_NorSpr07F_GiantPiranhaPlantInGiantPipe_Status01_Main ($22C96C; line
// 25121): $0C right in a giant pipe.
void LevelEngine::SMB3_NorSpr07F_GiantPiranhaPlantInGiantPipe_Status01_Main() {
    LdaImm(0x0C);
    CODE_22C96E();
}

// CODE_22C96E ($22C96E; line 25123): the giant plants' init -- the pipe's
// Y in $68/$1021, $21 tall, behind-the-pipe priority, the giant flag.
void LevelEngine::CODE_22C96E() {
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    LdyImm(0x21);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x68 + x);
    Tya();
    Sta(0x077B + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x1021 + x);
    LdaImm(kGiantPiranhaPriority);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    IncM(0x1FF9 + x);
}

// SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status02_Main ($22C98B; line
// 25142), 07F's too: the giant plant's frame -- hidden (off screen) while in
// the pipe, drawn otherwise.
void LevelEngine::SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status02_Main() {
    CODE_279BC4();
    Lda(0x4D + x);
    And(0x03);
    if (!Z()) { CODE_22C99E(); return; }
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    CODE_22C9B4();
}
void LevelEngine::SMB3_NorSpr07F_GiantPiranhaPlantInGiantPipe_Status02_Main() {
    SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status02_Main();
}

// CODE_22C99E ($22C99E; line 25155).
void LevelEngine::CODE_22C99E() {
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_22CA2C();
    CODE_279B70();
    CODE_22C9B4();
}

// CODE_22C9B4 ($22C9B4; line 25167): its state, through DATA_22C9C4.
void LevelEngine::CODE_22C9B4() {
    Lda(0x9C);
    if (Z()) goto CODE_22C9B9;
    return;
CODE_22C9B9:
    IncM(0x1FD2 + x);
    Lda(0x4D + x);
    And(0x03);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22C9C4); i) {
        case 0x00: CODE_22CA19(); return;
        case 0x01: CODE_22C9CC(); return;
        case 0x02: CODE_22CA06(); return;
        case 0x03: CODE_22C9E7(); return;
        default: DispatchOverrun("DATA_22C9C4", i);
    }
}

// CODE_22C9CC ($22C9CC; line 25184): rise until $077B above the pipe.
void LevelEngine::CODE_22C9CC() {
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
    if (C()) { CODE_22CA0B(); return; }
    LdaImm(0xF0);
    CODE_22C9FF();  // BNE, always taken
}

// CODE_22C9E7 ($22C9E7; line 25200): sink back to the pipe.
void LevelEngine::CODE_22C9E7() {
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
    if (C()) { CODE_22CA0B(); return; }
    LdaImm(0x10);
    CODE_22C9FF();
}

// CODE_22C9FF ($22C9FF; line 25214): move at Y speed A.
void LevelEngine::CODE_22C9FF() {
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
}

// CODE_22CA06 ($22CA06; line 25219): wait at the top.
void LevelEngine::CODE_22CA06() {
    Lda(0x0518 + x);
    if (!Z()) { CODE_22CA2B(); return; }
    CODE_22CA0B();
}

// CODE_22CA0B ($22CA0B; line 25222): the next state and its wait.
void LevelEngine::CODE_22CA0B() {
    IncM(0x4D + x);
    Lda(0x4D + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C47C + y);
    Sta(0x0518 + x);
}

// CODE_22CA19 ($22CA19; line 25231): wait in the pipe, and stay there while
// the player is within $18 pixels.
void LevelEngine::CODE_22CA19() {
    Lda(0x0518 + x);
    if (!Z()) { CODE_22CA2B(); return; }
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x18);
    Cmp(0x31);
    if (C()) { CODE_22CA0B(); return; }
    CODE_22CA2B();
}

// CODE_22CA2B ($22CA2B; line 25240): RTS.
void LevelEngine::CODE_22CA2B() {}

// CODE_22CA2C ($22CA2C; line 25243): the giant plant draw -- CODE_22D35C
// 8 pixels over when X-flipped, with the priority bits forced to $20.
void LevelEngine::CODE_22CA2C() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(kPropXFlip);
    if (Z()) goto CODE_22CA4F;
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
CODE_22CA4F:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(kPropPriorityMask);
    Ora(kGiantPiranhaPriority);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_22D35C();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
}

} // namespace Games::SMB3
