// Battle Mode (M9 unit b), $26D10A-$26E426: register-level LevelEngine
// members, one per listing routine (see LevelEngine.h) -- the players' ground
// physics tail, poses and drawing, climbing and death, the tile collision
// both the players and the Battle sprites use, the hidden mushroom block, the
// two players bumping into each other, the enemy/Boo/mushroom spawner, the
// sprite loop with its status and ID tables, and the sprites of IDs $00-$03,
// $0A-$0F and $10-$13 (Spiny, crab, fighter fly, Koopa, coins, cards, the
// kicked block and the mushrooms) with the pipe exits they share.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. The whole region sits at its labels'
// names. Every routine runs with DB = $21 except the two short stretches
// that PHK / PLB to read a bank-$26 table (CODE_26D217, CODE_26DD33).
//
// The Battle arrays at $1800 are indexed by player (X = 0/1) or by sprite
// slot + 2: the tile collision (SMB3_BattleMode_HandleLevelCollision_Main)
// runs on both, so a sprite's "$18B9,x" is its sprite ID ($18BB + slot).
//
// CODE_26E204 (the pipe exits) ends `PLA / PLA / RTS` on four of its paths:
// it returns past its caller, into the sprite loop. Its callers here
// (CODE_26DFA6, the enemy coin, the fighter fly and the Spiny/crab/Koopa)
// check Unwound(); so must M9c's SMB3_BattleMode_BattleNorSprStatus04_KickedShell_Main.
//
// Retail quirks kept:
//  - CODE_26D6A1 (the hidden mushroom block) `JMP CODE_26ED2A`s with its
//    PHX still on the stack when slot 7 is taken, so the RTS pops X and a
//    byte of the return address: a crash, reported as Untranslated.
//  - CODE_26DA36 reads the power-up with X = $FF (the clipping loop's end).
//  - The coin (sprite $0B) truncates its 16-bit OAM index with SEP #$10 on
//    its sparkle frames, so the sparkle lands in the first page of OAM.
//  - The enemy coin (sprite $13) indexes its sparkle tile table with X (the
//    slot), not with the Y it just computed.
//  - CODE_26E204's respawn of an enemy coin runs the spawner (CODE_26DD33),
//    which leaves X as the spawned slot: the sprite loop carries on from it.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21EC57 = 0x21EC57;  // the tile a $FE/$FF cell stands for (by bit 0)
constexpr uint32_t kDATA_21ECC3 = 0x21ECC3;  // the walk cycle's step per |X speed| / 4
constexpr uint32_t kDATA_21ECD9 = 0x21ECD9;  // the jump's Y speed per |X speed| / 4
constexpr uint32_t kDATA_21ECE7 = 0x21ECE7;  // the tile probes' X offset (6 player points, 6 sprite points)
constexpr uint32_t kDATA_21ECF3 = 0x21ECF3;  // the probes' Y offset (small / ducking)
constexpr uint32_t kDATA_21ECF9 = 0x21ECF9;  // and for a big player standing
constexpr uint32_t kDATA_21ECFF = 0x21ECFF;  // the collision flag each probe sets
constexpr uint32_t kDATA_21ED05 = 0x21ED05;  // and the flag it sets on a bumped block ($C2)
constexpr uint32_t kDATA_21ED0B = 0x21ED0B;  // the player's clipping Y offset per power-up (ducking: one lower)
constexpr uint32_t kDATA_21ED16 = 0x21ED16;  // the player's OAM property per facing
constexpr uint32_t kDATA_21ED19 = 0x21ED19;  // the push-apart X speeds (Mario, Luigi) per side
constexpr uint32_t kDATA_21ED1D = 0x21ED1D;  // the head-bump Y speeds, +3 squish timers, +6 sounds
constexpr uint32_t kDATA_21ED26 = 0x21ED26;  // the push-apart X speeds for a small player against a big one
constexpr uint32_t kDATA_21ED32 = 0x21ED32;  // the top pipes' X (left, right)
constexpr uint32_t kDATA_21ED34 = 0x21ED34;  // and the X speed out of them
constexpr uint32_t kDATA_21ED3A = 0x21ED3A;  // the Boo's starting X per side
constexpr uint32_t kDATA_21ED3C = 0x21ED3C;  // and its X speed
constexpr uint32_t kDATA_21ED3E = 0x21ED3E;  // each slot's OAM offset per $18C9 phase
constexpr uint32_t kDATA_21ED59 = 0x21ED59;  // the coins' spin tiles
constexpr uint32_t kDATA_21ED5D = 0x21ED5D;  // and their collected sparkle tiles
constexpr uint32_t kDATA_21ED64 = 0x21ED64;  // the bottom pipes' mouth X per facing (entering)
constexpr uint32_t kDATA_21ED66 = 0x21ED66;  // the X past it that ends the trip
constexpr uint32_t kDATA_21ED6A = 0x21ED6A;  // the walk-in speed inside a pipe per facing
constexpr uint32_t kDATA_21ED81 = 0x21ED81;  // the card sprites' tile per sprite ID
// Bank $26, read with DB = $26 (PHK / PLB).
constexpr uint16_t kDATA_26D3F3 = 0xD3F3;  // the grow/shrink animation's poses
constexpr uint16_t kDATA_26DD6B = 0xDD6B;  // the spawn script: enemy kind per $199A phase and $1A31
// Bank $26, read long.
constexpr uint32_t kDATA_26E427 = 0x26E427;  // the turn-around's frame length (Spiny)
constexpr uint32_t kDATA_26E42C = 0x26E42C;  // (crab)
constexpr uint32_t kDATA_26E432 = 0x26E432;  // (Koopa)
constexpr uint32_t kDATA_26E437 = 0x26E437;  // the turn-around's tiles, from $1A4D

// The Battle stage's tile map: 16x16 cells, one byte each ($7E2000 + (Y &
// $F0) | X >> 4), read through [$2E],y.
constexpr uint32_t kBattleTileMap = 0x7E2000;
constexpr uint8_t kCellClimbable = 0xC0;      // the vine
constexpr uint8_t kCellBumpedBlock = 0xC2;    // a block bumped from below (the POW-like bounce)
constexpr uint8_t kCellIndirect = 0xFE;       // $FE/$FF: see DATA_21EC57

// The players' poses ($8D,x): the graphics each frame uploads.
constexpr uint8_t kPoseBigWalk1 = 0x00;
constexpr uint8_t kPoseBigWalk2 = 0x08;
constexpr uint8_t kPoseBigStand = 0x10;
constexpr uint8_t kPoseBigSkid = 0x18;
constexpr uint8_t kPoseBigJump = 0x20;
constexpr uint8_t kPoseBigDuck = 0x28;
constexpr uint8_t kPoseBigKick = 0x30;
constexpr uint8_t kPoseBigClimb = 0x38;
constexpr uint8_t kPoseBigSquished = 0x48;
constexpr uint8_t kPoseWin = 0x50;
constexpr uint8_t kPoseSmallStand = 0x58;
constexpr uint8_t kPoseSmallWalk = 0x60;
constexpr uint8_t kPoseSkid = 0x68;             // small; also the "turning" test
constexpr uint8_t kPoseSmallJump = 0x70;
constexpr uint8_t kPoseSmallSquished = 0x78;
constexpr uint8_t kPoseSmallKick = 0x80;
constexpr uint8_t kPoseSmallClimb = 0x88;
constexpr uint8_t kPoseDead = 0x90;
constexpr uint8_t kPoseSmallWin = 0x98;

// The players' OAM (SMB3_BattleMode_DrawPlayerSprite_Main): a 2x4 block of
// 8x8 tiles from the player's own uploaded graphics.
constexpr uint8_t kMarioTileBase = 0x00;
constexpr uint8_t kLuigiTileBase = 0x10;
constexpr uint8_t kMarioPalette = 0x0E;         // palette 7
constexpr uint8_t kLuigiPalette = 0x0A;         // palette 5
constexpr uint8_t kKickFootTile = 0x8E;         // and $8F below it
constexpr uint8_t kPropNoXFlip = 0xBF;          // AND mask: clear the X flip
constexpr uint8_t kPropSecondNameTable = 0x01;

// The coins' OAM properties.
constexpr uint8_t kCoinPropInPipe = 0x12;       // priority 1 (behind the pipe)
constexpr uint8_t kCoinPropOut = 0x22;          // priority 2
constexpr uint8_t kCoinPropSparkle = 0x02;

// The Y that hides an OAM entry.
constexpr uint8_t kOffscreenY = 0xF0;

// The joypad bits the listing names.
constexpr uint8_t kPadDown = Joy::DPadD >> 8;
constexpr uint8_t kPadUpDown = (Joy::DPadU >> 8) | (Joy::DPadD >> 8);
constexpr uint8_t kPadLeftRight = (Joy::DPadL >> 8) | (Joy::DPadR >> 8);
constexpr uint8_t kPadAny = (Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8) | Joy::X |
                            (Joy::Y >> 8) | Joy::A | (Joy::B >> 8);

} // namespace

// CODE_26D10A ($26D10A; line 55570): the X speed the walk above computed,
// then CODE_26D10D.
void LevelEngine::CODE_26D10A() {
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_26D10D();
}

// CODE_26D10D ($26D10D; line 55572): landing on the floor -- snap to the
// tile, and on a bumped block ($C2) or during the POW quake get knocked up
// ($C8) with a push along the block; otherwise the jump (A/B) with its
// speed-dependent impulse.
void LevelEngine::CODE_26D10D() {
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_26D119;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_26D11C;
CODE_26D119:
    CODE_26D1B0();
    return;
CODE_26D11C:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF8);
    Clc();
    AdcM(0x193F + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    Stz(Ram::BattleMode_MarioIsJumpingFlag + x);
    Ldy(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Cpy(kCellBumpedBlock);
    if (!Z()) goto CODE_26D15C;
    Stz(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0xC0);
    LdyImm(0x08);
    Cmp(0xC0);
    if (Z()) goto CODE_26D14F;
    Cmp(0x80);
    if (Z()) goto CODE_26D149;
    LdyImm(0xF8);
CODE_26D149:
    Tya();
    Sta(Ram::BattleMode_MariosXSpeed + x);
    goto CODE_26D161;
CODE_26D14F:
    LdyImm(0x04);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    And(0x08);
    if (Z()) goto CODE_26D149;
    LdyImm(0xFC);
    goto CODE_26D149;
CODE_26D15C:
    Ldy(Ram::BattleMode_POWBlockQuakeTimer);
    if (Z()) goto CODE_26D173;
CODE_26D161:
    Stz(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
    LdaImm(0x12);
    Sta(Ram::BattleMode_MariosSquishAnimationTimer + x);
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0xC8);
    CODE_26D196();
    return;
CODE_26D173:
    // Bit 7 of the new presses: A or B.
    Lda(Ram::Global_ControllerPress1P1 + x);
    if (!N()) {
        CODE_26D199();
        return;
    }
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadDown);
    if (Z()) goto CODE_26D180;
    Sta(Ram::BattleMode_MariosIsDuckingFlag + x);
CODE_26D180:
    LdaImm(Def::Define_SMAS_Sound0061_Jump);
    Sta(Ram::Global_SoundCh2);
    Sta(Ram::BattleMode_MarioIsJumpingFlag + x);
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!N()) goto CODE_26D190;
    Eor(0xFF);
    Ina();
CODE_26D190:
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21ECD9 + y);
    CODE_26D196();
}

// CODE_26D196 ($26D196; line 55662): the Y speed, then CODE_26D199.
void LevelEngine::CODE_26D196() {
    Sta(Ram::BattleMode_MariosYSpeed + x);
    CODE_26D199();
}

// CODE_26D199 ($26D199; line 55664): with neither Left nor Right held, the X
// speed drifts one step toward 0.
void LevelEngine::CODE_26D199() {
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadLeftRight);
    if (!Z()) {
        CODE_26D1B0();
        return;
    }
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (Z()) {
        CODE_26D1B0();
        return;
    }
    if (!N()) goto CODE_26D1AC;
    Ina();
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_26D1B0();
    return;
CODE_26D1AC:
    Dea();
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_26D1B0();
}

// CODE_26D1B0 ($26D1B0; line 55686): move in X; the head-bump pause ($18B7)
// and the bump itself (a ceiling while rising: stop, snap under it, and hang
// for a time from the speed); then move in Y (not while $19C0 freezes it) and
// the gravity -- +5 a frame, +2 while rising with A/B held, capped at $40.
void LevelEngine::CODE_26D1B0() {
    SMB3_BattleMode_UpdateSpritePosition_Player_X();
    Lda(0x18B7 + x);
    if (Z()) goto CODE_26D1BD;
    DecM(0x18B7 + x);
    if (!Z()) return;
CODE_26D1BD:
    Ldy(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_26D1F4;
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x08);
    if (Z()) goto CODE_26D1F4;
    Tya();
    Eor(0xFF);
    Lsr();
    Lsr();
    Lsr();
    Adc(0x04);
    Sta(0x18B7 + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0x0E);
    Sta(0x00);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D1E9;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (!Z()) goto CODE_26D1E9;
    LdaImm(0x0A);
    Sta(0x00);
CODE_26D1E9:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF0);
    Clc();
    AdcM(0x00);
    Sta(Ram::BattleMode_MariosYPosLo + x);
CODE_26D1F4:
    Lda(0x19C0);
    if (!Z()) goto CODE_26D1FC;
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
CODE_26D1FC:
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_26D205;
    Cmp(0x40);
    if (C()) return;
CODE_26D205:
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_26D20E;
    Ldy(Ram::Global_ControllerHold1P1 + x);
    if (N()) goto CODE_26D211;
CODE_26D20E:
    Clc();
    Adc(0x03);
CODE_26D211:
    Ina();
    Ina();
    Sta(Ram::BattleMode_MariosYSpeed + x);
}

// CODE_26D217 ($26D217; line 55767): the player's pose. The winner, once on
// the ground, holds the win pose; otherwise the walk (CODE_26D027 first),
// the skid when facing against the speed, the grow/shrink animation (the
// poses from DATA_26D3F3), air/squish/kick poses, and the duck.
void LevelEngine::CODE_26D217() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_26D251;
    Txa();
    EorM(0x078C);
    And(0x01);
    if (!Z()) goto CODE_26D251;
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    BitImm(0x04);
    if (Z()) goto CODE_26D24E;
    Lda(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseWin);
    if (Z()) goto CODE_26D23D;
    Cmp(kPoseSmallWin);
    if (Z()) goto CODE_26D23D;
    Cmp(kPoseBigStand);
    if (Z()) goto CODE_26D23D;
    Cmp(kPoseSmallStand);
    if (!Z()) goto CODE_26D24E;
CODE_26D23D:
    LdaImm(kPoseWin);
    Sta(Ram::BattleMode_MariosPose + x);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26D24A;
    LdaImm(kPoseSmallWin);
    Sta(Ram::BattleMode_MariosPose + x);
CODE_26D24A:
    SMB3_BattleMode_DrawPlayerSprite_Main();
    return;
CODE_26D24E:
    CODE_26D027();
CODE_26D251:
    LdyImm(kPoseSmallStand);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D25A;
    LdyImm(kPoseBigStand);
CODE_26D25A:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!Z()) goto CODE_26D264;
    Sta(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    goto CODE_26D2D9;  // BEQ, always taken
CODE_26D264:
    LdyImm(0x01);
    Asl();
    if (!C()) goto CODE_26D26A;
    Iny();
CODE_26D26A:
    Tya();
    LdyImm(kPoseSkid);
    CmpM(Ram::BattleMode_MariosFacingDirection + x);
    if (!Z()) goto CODE_26D2D9;
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x19C0);
    if (!Z()) goto CODE_26D2A2;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!N()) goto CODE_26D288;
    Eor(0xFF);
    Ina();
CODE_26D288:
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::BattleMode_MariosWalkingFrameCounter + x);
    Clc();
    AdcM(kDATA_21ECC3 + y);
    Sta(Ram::BattleMode_MariosWalkingFrameCounter + x);
    if (!C()) goto CODE_26D2A2;
    Lda(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26D2A2;
    IncM(Ram::BattleMode_MariosWalkingPose + x);
CODE_26D2A2:
    Lda(Ram::BattleMode_MariosWalkingPose + x);
    Tay();
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26D2BD;
    Tya();
    if (Z()) goto CODE_26D2B5;
    BitImm(0x01);
    if (!Z()) goto CODE_26D2B9;
    Stz(Ram::BattleMode_MariosWalkingPose + x);
CODE_26D2B5:
    LdyImm(kPoseSmallStand);
    goto CODE_26D2D9;
CODE_26D2B9:
    LdyImm(kPoseSmallWalk);
    goto CODE_26D2D9;
CODE_26D2BD:
    Tya();
    if (Z()) goto CODE_26D2CF;
    Cmp(0x01);
    if (Z()) goto CODE_26D2D3;
    Cmp(0x02);
    if (Z()) goto CODE_26D2CF;
    Cmp(0x03);
    if (Z()) goto CODE_26D2D7;
    Stz(Ram::BattleMode_MariosWalkingPose + x);
CODE_26D2CF:
    LdyImm(kPoseBigStand);
    goto CODE_26D2D9;
CODE_26D2D3:
    LdyImm(kPoseBigWalk1);
    goto CODE_26D2D9;
CODE_26D2D7:
    LdyImm(kPoseBigWalk2);
CODE_26D2D9:
    Lda(Ram::BattleMode_MariosHurtAnimationTimer + x);
    if (Z()) goto CODE_26D319;
    Pha();
    Cmp(0x01);
    if (!Z()) goto CODE_26D2F5;
    Lda(Ram::BattleMode_MariosNewPowerUpState + x);
    Sta(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26D2F5;
    LdaImm(0x61);
    Sta(Ram::BattleMode_MariosHurtTimer + x);
    Sta(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
CODE_26D2F5:
    Pla();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x00);
    Tay();
    Lda(Ram::BattleMode_MariosNewPowerUpState + x);
    if (!Z()) goto CODE_26D307;
    LdaImm(0x0B);
    Sec();
    SbcM(0x00);
    Tay();
CODE_26D307:
    Phb();
    Phk(0x26);
    Plb();
    Lda(Abs(kDATA_26D3F3) + y);
    Tay();
    Plb();
    Lda(0x0076);
    if (!Z()) {
        CODE_26D37C();
        return;
    }
    DecM(Ram::BattleMode_MariosHurtAnimationTimer + x);
    CODE_26D37C();
    return;
CODE_26D319:
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_26D34D;
    Lda(Ram::BattleMode_MarioIsJumpingFlag + x);
    if (!Z()) goto CODE_26D33E;
    LdyImm(kPoseSmallWalk);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26D32F;
    CODE_26D37C();
    return;
CODE_26D32F:
    Lda(Ram::BattleMode_MariosWalkingPose + x);
    if (Z()) goto CODE_26D339;
    LdyImm(kPoseBigStand);
    CODE_26D373();
    return;
CODE_26D339:
    LdyImm(kPoseBigWalk1);
    CODE_26D373();
    return;
CODE_26D33E:
    LdyImm(kPoseSmallJump);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26D348;
    CODE_26D37C();
    return;
CODE_26D348:
    LdyImm(kPoseBigJump);
    CODE_26D373();
    return;
CODE_26D34D:
    Lda(Ram::BattleMode_MariosSquishAnimationTimer + x);
    if (Z()) goto CODE_26D360;
    DecM(Ram::BattleMode_MariosSquishAnimationTimer + x);
    LdyImm(kPoseSmallSquished);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) {
        CODE_26D37C();
        return;
    }
    LdyImm(kPoseBigSquished);
    CODE_26D37C();
    return;
CODE_26D360:
    Lda(Ram::BattleMode_MariosKickAnimationTimer + x);
    if (Z()) {
        CODE_26D373();
        return;
    }
    DecM(Ram::BattleMode_MariosKickAnimationTimer + x);
    LdyImm(kPoseSmallKick);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) {
        CODE_26D37C();
        return;
    }
    LdyImm(kPoseBigKick);
    CODE_26D37C();
}

// CODE_26D373 ($26D373; line 55975): the duck pose over the ground ones.
void LevelEngine::CODE_26D373() {
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (Z()) {
        CODE_26D37C();
        return;
    }
    LdyImm(kPoseBigDuck);
    CODE_26D37C();
}

// CODE_26D37C ($26D37C; line 55981): set the pose Y holds. A skid puffs
// dust every 4 frames (a smoke sprite) and plays the turn sound; then the
// hurt timer's flicker (frozen until a button is pressed), the draw, and the
// tile collision.
void LevelEngine::CODE_26D37C() {
    Tya();
    Sta(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseSkid);
    if (!Z()) goto CODE_26D3C2;
    Lda(Ram::Global_FrameCounter);
    BitImm(0x03);
    if (!Z()) goto CODE_26D3AF;
    CODE_26F08E();
    if (C()) goto CODE_26D3AF;
    LdaImm(0x00);
    Sta(Ram::BattleSmokeSpr_AnimationFrame + y);
    LdaImm(0x04);
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + y);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::BattleSmokeSpr_XPosLo + y);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    Adc(0x18);
    Sta(Ram::BattleSmokeSpr_YPosLo + y);
    LdaImm(0x00);
    Sta(Ram::BattleSmokeSpr_SpriteID + y);
CODE_26D3AF:
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D3B8;
    LdaImm(kPoseBigSkid);
    Sta(Ram::BattleMode_MariosPose + x);
CODE_26D3B8:
    Lda(Ram::Global_SoundCh2);
    if (!Z()) goto CODE_26D3C2;
    LdaImm(Def::Define_SMAS_Sound0061_TurnAround);
    Sta(Ram::Global_SoundCh2);
CODE_26D3C2:
    Lda(Ram::BattleMode_MariosHurtTimer + x);
    if (Z()) goto CODE_26D3EC;
    Lda(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
    if (Z()) goto CODE_26D3D5;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadAny);
    if (Z()) goto CODE_26D3E6;
    Stz(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
CODE_26D3D5:
    Lda(0x0076);
    if (!Z()) goto CODE_26D3DD;
    DecM(Ram::BattleMode_MariosHurtTimer + x);
CODE_26D3DD:
    Lda(Ram::BattleMode_MariosHurtTimer + x);
    BitImm(0x01);
    if (!Z()) goto CODE_26D3EF;
    goto CODE_26D3EC;
CODE_26D3E6:
    Lda(Ram::Global_FrameCounter);
    BitImm(0x01);
    if (!Z()) goto CODE_26D3EF;
CODE_26D3EC:
    SMB3_BattleMode_DrawPlayerSprite_Main();
CODE_26D3EF:
    SMB3_BattleMode_HandleLevelCollision_Main();
}

// SMB3_BattleMode_PlayerState03_Climbing_Main ($26D3FF; line 56051): on the
// vine -- centre on the column while Up/Down is held, climb (up only while
// the head stays in a vine cell), shuffle left and right, and let go (state
// 1) when blocked or off the vine.
void LevelEngine::SMB3_BattleMode_PlayerState03_Climbing_Main() {
    Tyx();
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadUpDown);
    if (Z()) goto CODE_26D422;
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_26D422;
    Lda(Ram::BattleMode_MariosXPosLo + x);
    And(0x0F);
    if (Z()) goto CODE_26D422;
    Cmp(0x08);
    LdyImm(0x01);
    if (C()) goto CODE_26D41A;
    LdyImm(0xFF);
CODE_26D41A:
    Tya();
    Clc();
    AdcM(Ram::BattleMode_MariosXPosLo + x);
    Sta(Ram::BattleMode_MariosXPosLo + x);
CODE_26D422:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadUpDown);
    if (Z()) goto CODE_26D458;
    Sta(0x00);
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_26D478;
    Lda(0x00);
    Cmp(Joy::DPadU >> 8);
    if (!Z()) goto CODE_26D452;
    LdaImm(kCellClimbable);
    CmpM(Ram::BattleMode_TileMariosHeadIsIn + x);
    if (!Z()) goto CODE_26D478;
    DecM(Ram::BattleMode_MariosYPosLo + x);
    SMB3_BattleMode_HandleLevelCollision_Main();
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kCellClimbable);
    if (Z()) goto CODE_26D44C;
    IncM(Ram::BattleMode_MariosYPosLo + x);
CODE_26D44C:
    IncM(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    CODE_26D486();
    return;
CODE_26D452:
    IncM(Ram::BattleMode_MariosYPosLo + x);
    IncM(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
CODE_26D458:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kPadLeftRight);
    Sta(0x00);
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_26D471;
    LsrM(0x00);
    if (!C()) goto CODE_26D46A;
    IncM(Ram::BattleMode_MariosXPosLo + x);
CODE_26D46A:
    LsrM(0x00);
    if (!C()) goto CODE_26D471;
    DecM(Ram::BattleMode_MariosXPosLo + x);
CODE_26D471:
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kCellClimbable);
    if (Z()) {
        CODE_26D486();
        return;
    }
CODE_26D478:
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState + x);
    Stz(Ram::BattleMode_MariosXSpeed + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    Stz(Ram::BattleMode_MarioIsJumpingFlag + x);
    CODE_26D486();
}

// CODE_26D486 ($26D486; line 56120): the climbing pose, the tile collision,
// the climb's left/right flip every 4 steps, and the draw.
void LevelEngine::CODE_26D486() {
    LdaImm(kPoseSmallClimb);
    Sta(Ram::BattleMode_MariosPose + x);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D493;
    LdaImm(kPoseBigClimb);
    Sta(Ram::BattleMode_MariosPose + x);
CODE_26D493:
    SMB3_BattleMode_HandleLevelCollision_Main();
    Lda(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    And(0x04);
    Lsr();
    Lsr();
    Adc(0x01);
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    SMB3_BattleMode_DrawPlayerSprite_Main();
}

// SMB3_BattleMode_PlayerState02_Dead_Main ($26D4A5; line 56140): the death
// pose falling (+2 a frame up to $40) until below $E0, then the respawn
// freeze and state 0.
void LevelEngine::SMB3_BattleMode_PlayerState02_Dead_Main() {
    Tyx();
    LdaImm(kPoseDead);
    Sta(Ram::BattleMode_MariosPose + x);
    SMB3_BattleMode_DrawPlayerSprite_Main();
    Lda(0x0076);
    if (!Z()) return;
    Lda(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (!Z()) return;
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_26D4C3;
    Cmp(0x40);
    if (C()) goto CODE_26D4C9;
CODE_26D4C3:
    IncM(Ram::BattleMode_MariosYSpeed + x);
    IncM(Ram::BattleMode_MariosYSpeed + x);
CODE_26D4C9:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xE0);
    if (!C()) return;
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (!Z()) return;
    LdaImm(0x40);
    Sta(Ram::BattleMode_MariosDeathFreezeTimer + x);
    Sta(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosState + x);
}

// SMB3_BattleMode_HandleLevelCollision_Main ($26D4E3; line 56186): the tile
// collision of a player (X = 0/1) or a Battle sprite (X = slot + 2): clear
// the flags, and (unless a player is off the top page) probe six points,
// 5 down to 0, through CODE_26D4F8.
void LevelEngine::SMB3_BattleMode_HandleLevelCollision_Main() {
    Stz(Ram::BattleMode_MariosTileCollisionFlags + x);
    Stz(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Stz(Ram::BattleMode_TileMariosHeadIsIn + x);
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (Z()) goto CODE_26D4F6;
    Cpx(0x02);
    if (C()) goto CODE_26D4F6;
    return;
CODE_26D4F6:
    LdyImm(0x05);
    CODE_26D4F8();
}

// CODE_26D4F8 ($26D4F8; line 56199): probe point Y ($0F). The probe's cell
// (the coins, $0B/$13, use the sprite points +6); a solid cell sets the
// point's flag -- the feet (points 4/5) record the tile under them, the head
// (0/1) bumps a block while rising (CODE_26D6A1, CODE_26D74B) -- a bumped
// block sets its own flags; the head points record the tile the head is in.
void LevelEngine::CODE_26D4F8() {
    Sty(0x0F);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    AdcM(kDATA_21ECF3 + y);
    And(0xF0);
    Sta(0x00);
    Cpx(0x02);
    if (!C()) goto CODE_26D51B;
    // A sprite: $18B9,x is its sprite ID.
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (Z()) goto CODE_26D514;
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (!Z()) goto CODE_26D539;
CODE_26D514:
    Tya();
    Clc();
    Adc(0x06);
    Tay();
    goto CODE_26D539;
CODE_26D51B:
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D525;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (Z()) goto CODE_26D52E;
CODE_26D525:
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    goto CODE_26D539;
CODE_26D52E:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    AdcM(kDATA_21ECF9 + y);
    And(0xF0);
    Sta(0x00);
CODE_26D539:
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    AdcM(kDATA_21ECE7 + y);
    Sta(0x01);
    CODE_26D7C0();
    Ldy(0x0F);
    if (C()) goto CODE_26D54C;
    CODE_26D670();
    return;
CODE_26D54C:
    Cpy(0x02);
    if (!C()) goto CODE_26D553;
    CODE_26D5F5();
    return;
CODE_26D553:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xD0);
    if (!C()) goto CODE_26D55D;
    CODE_26D5F2();
    return;
CODE_26D55D:
    Cpx(0x02);
    if (C()) goto CODE_26D573;
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D573;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (!Z()) goto CODE_26D573;
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    Adc(0x05);
    goto CODE_26D576;
CODE_26D573:
    Lda(Ram::BattleMode_MariosYPosLo + x);
CODE_26D576:
    And(0x0F);
    Cmp(0x09);
    if (C()) goto CODE_26D57F;
    CODE_26D670();
    return;
CODE_26D57F:
    Cpx(0x02);
    if (C()) {
        CODE_26D5F2();
        return;
    }
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) {
        CODE_26D5F2();
        return;
    }
    Lda(Ram::BattleBounceSpr_DespawnTimer + x);
    if (!Z()) {
        CODE_26D5F2();
        return;
    }
    // The head hits a block from below: mark the cell bumped and start the
    // player's bounce sprite over it.
    LdaImm(kBattleTileMap & 0xFF);
    Sta(0x2E);
    LdaImm((kBattleTileMap >> 8) & 0xFF);
    Sta(0x2F);
    LdaImm(kBattleTileMap >> 16);
    Sta(0x30);
    Ldy(0x02);
    LdaImm(kCellBumpedBlock);
    StaLongY(0x2E);
    Tya();
    Sta(0x1908 + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sta(0x0000);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D5BC;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (!Z()) goto CODE_26D5BC;
    Lda(0x0000);
    Clc();
    Adc(0x05);
    Sta(0x0000);
CODE_26D5BC:
    Lda(0x0000);
    And(0xF0);
    Sta(Ram::BattleBounceSpr_YPosLo + x);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D5CE;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (Z()) goto CODE_26D5D7;
CODE_26D5CE:
    Lda(Ram::BattleBounceSpr_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(Ram::BattleBounceSpr_YPosLo + x);
CODE_26D5D7:
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(Ram::BattleBounceSpr_XPosLo + x);
    LdaImm(0x0E);
    Sta(Ram::BattleBounceSpr_DespawnTimer + x);
    LdaImm(0xE0);
    Sta(Ram::BattleBounceSpr_YSpeed + x);
    CODE_26D6A1();
    CODE_26D74B();
    CODE_26D5F2();
}

// CODE_26D5F2 ($26D5F2; line 56332): on to the flags.
void LevelEngine::CODE_26D5F2() {
    CODE_26D631();
}

// CODE_26D5F5 ($26D5F5; line 56335): points 2/3 (the sides) go straight to
// the flags; the feet to CODE_26D5FF.
void LevelEngine::CODE_26D5F5() {
    Cpy(0x04);
    if (!C()) {
        CODE_26D631();
        return;
    }
    CODE_26D5FF();
}

// CODE_26D5FF ($26D5FF; line 56343): the feet, near the top of the cell and
// not rising: record the tile underfoot (a bumped block, once recorded,
// stays).
void LevelEngine::CODE_26D5FF() {
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0x0F);
    Cmp(0x06);
    if (C()) {
        CODE_26D670();
        return;
    }
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) {
        CODE_26D670();
        return;
    }
    Ldy(0x02);
    Lda(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Cmp(kCellBumpedBlock);
    if (Z()) {
        CODE_26D631();
        return;
    }
    LdaImm(kBattleTileMap & 0xFF);
    Sta(0x2E);
    LdaImm((kBattleTileMap >> 8) & 0xFF);
    Sta(0x2F);
    LdaImm(kBattleTileMap >> 16);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kCellIndirect);
    if (!C()) goto CODE_26D62E;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_26D62E:
    Sta(Ram::BattleMode_TileMariosFeetAreTouching + x);
    CODE_26D631();
}

// CODE_26D631 ($26D631; line 56368): the point's collision flag; a bumped
// block (or sprite $01's forced hit) adds the point's bump flag.
void LevelEngine::CODE_26D631() {
    Ldy(0x0F);
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    OraM(kDATA_21ECFF + y);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    Cpx(0x02);
    if (!C()) goto CODE_26D647;
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision + x);
    Cmp(Def::SpriteID_BattleNorSpr01_UnusedSprite);
    if (Z()) goto CODE_26D667;
CODE_26D647:
    Ldy(0x02);
    LdaImm(kBattleTileMap & 0xFF);
    Sta(0x2E);
    LdaImm((kBattleTileMap >> 8) & 0xFF);
    Sta(0x2F);
    LdaImm(kBattleTileMap >> 16);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kCellIndirect);
    if (!C()) goto CODE_26D661;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_26D661:
    Ldy(0x0F);
    Cmp(kCellBumpedBlock);
    if (!Z()) {
        CODE_26D670();
        return;
    }
CODE_26D667:
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    OraM(kDATA_21ED05 + y);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    CODE_26D670();
}

// CODE_26D670 ($26D670; line 56400): the head points record the tile the
// head is in (a vine, once recorded, stays); then the next point.
void LevelEngine::CODE_26D670() {
    Cpy(0x02);
    if (C()) goto CODE_26D698;
    Ldy(0x02);
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kCellClimbable);
    if (Z()) goto CODE_26D698;
    LdaImm(kBattleTileMap & 0xFF);
    Sta(0x2E);
    LdaImm((kBattleTileMap >> 8) & 0xFF);
    Sta(0x2F);
    LdaImm(kBattleTileMap >> 16);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kCellIndirect);
    if (!C()) goto CODE_26D695;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_26D695:
    Sta(Ram::BattleMode_TileMariosHeadIsIn + x);
CODE_26D698:
    Ldy(0x0F);
    Dey();
    if (N()) return;
    CODE_26D4F8();
}

// CODE_26D6A1 ($26D6A1; line 56430): the hidden mushroom block. When the
// bumped cell is the hidden block's, slot 7 gets a mushroom (a red mystery
// mushroom by chance, CODE_25F805) hopping out away from the player.
void LevelEngine::CODE_26D6A1() {
    Lda(Ram::BattleMode_PreventMushroomSpawns);
    if (Z()) goto CODE_26D6A7;
    return;
CODE_26D6A7:
    LdyImm(0x00);
    Lda(Ram::BattleMode_HiddenMushroomXPos);
    CmpM(Ram::BattleBounceSpr_XPosLo + x);
    if (Z()) goto CODE_26D6B4;
    CODE_26D74A();
    return;
CODE_26D6B4:
    Lda(Ram::BattleMode_HiddenMushroomYPos);
    CmpM(Ram::BattleBounceSpr_YPosLo + x);
    if (Z()) goto CODE_26D6BF;
    CODE_26D74A();
    return;
CODE_26D6BF:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    Sta(0x00);
    Phx();
    Lda(0x1A31);
    Sta(0x0002);
    Phy();
    LdxImm(0x07);
    CODE_26DDCB();
    Ply();
    Txa();
    if (N()) goto CODE_26D749;
    Lda(0x0002);
    Sta(0x1A31);
    DecM(0x18CA);
    Cpx(0x07);
    if (C()) goto CODE_26D6E5;
    // `JMP CODE_26ED2A` with the PHX above still on the stack: its RTS
    // pulls X and the low byte of this routine's return address as the
    // return address, and the cartridge runs off into bank $26.
    Untranslated("CODE_26D6A1 ($26D6DF): JMP CODE_26ED2A with X still pushed (the cartridge's RTS returns into garbage)");
CODE_26D6E5:
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Lda(0x00);
    if (N()) goto CODE_26D6F3;
    LdaImm(0xF0);
    Sta(Ram::BattleNorSpr_XSpeed + x);
CODE_26D6F3:
    IncM(Ram::BattleMode_PreventMushroomSpawns);
    Lda(Ram::BattleMode_HiddenMushroomXPos + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    Lda(Ram::BattleMode_HiddenMushroomYPos + y);
    Sec();
    Sbc(0x08);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0xD8);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    Stz(0x18A6 + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_HiddenMushroomXPos + y);
    LdaImm(kOffscreenY);
    Sta(Ram::BattleMode_HiddenMushroomYPos + y);
    Stz(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(Def::SpriteID_BattleNorSpr10_Mushroom);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(Ram::BattleMode_PreventMysteryMushroomSpawns);
    if (!Z()) goto CODE_26D73E;
    CODE_25F805();
    And(0x1F);
    CmpM(Ram::BattleMode_MushroomSpawnCounter);
    if (C()) goto CODE_26D73E;
    IncM(Ram::BattleMode_PreventMysteryMushroomSpawns);
    LdaImm(Def::SpriteID_BattleNorSpr11_RedMysteryMushroom);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MushroomSpawnCounter);
CODE_26D73E:
    IncM(Ram::BattleMode_MushroomSpawnCounter);
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    IncM(0x19BD);
CODE_26D749:
    Plx();
    CODE_26D74A();
}

// CODE_26D74A ($26D74A; line 56524): RTS.
void LevelEngine::CODE_26D74A() {
}

// CODE_26D74B ($26D74B; line 56529): a bumped cell under the item at
// $1A36/$1A37 collects it ($1A35 = $18) and hides it.
void LevelEngine::CODE_26D74B() {
    Lda(0x1A36);
    CmpM(Ram::BattleBounceSpr_XPosLo + x);
    if (!Z()) return;
    Lda(0x1A37);
    CmpM(Ram::BattleBounceSpr_YPosLo + x);
    if (!Z()) return;
    LdaImm(Def::Define_SMAS_Sound0060_GetPowerup);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x18);
    Sta(0x1A35);
    LdaImm(0xFF);
    Sta(0x1A37);
}

// CODE_26D7C0 ($26D7C0; line 56592): the cell at ($01, $00) (its index to
// $02), resolved through DATA_21EC57 for $FE/$FF, compared with the wall
// attribute of its quarter of the tile space: carry set = solid.
void LevelEngine::CODE_26D7C0() {
    Lda(0x01);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x00);
    Tay();
    Sty(0x02);
    LdaImm(kBattleTileMap & 0xFF);
    Sta(0x2E);
    LdaImm((kBattleTileMap >> 8) & 0xFF);
    Sta(0x2F);
    LdaImm(kBattleTileMap >> 16);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kCellIndirect);
    if (!C()) goto CODE_26D7E3;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_26D7E3:
    Pha();
    Asl();
    RolM(0x0E);
    Asl();
    RolM(0x0E);
    Lda(0x0E);
    And(0x03);
    Tay();
    Pla();
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
}

// SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main ($26D7F4;
// line 56629): the tile collision for the sprite in slot X (as X + 2).
void LevelEngine::SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main() {
    Txa();
    Clc();
    Adc(0x02);
    Tax();
    SMB3_BattleMode_HandleLevelCollision_Main();
    Ldx(0x190E);
}

// SMB3_BattleMode_DrawPlayerSprite_Main ($26D800; line 56642): the player's
// 2x4 block of 8x8 tiles at OAM entry $3C + X * 8 (not below the bottom,
// blinking with the unused flashing timer), flipped by facing (the dead and
// the winning-pose players unflipped), a big kick's foot at entry $34, and a
// copy at entry $4C with X bit 8 set when wrapping off the right edge.
void LevelEngine::SMB3_BattleMode_DrawPlayerSprite_Main() {
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (!N()) goto CODE_26D80D;
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xE0);
    if (C()) goto CODE_26D810;
    return;
CODE_26D80D:
    if (Z()) goto CODE_26D810;
    return;
CODE_26D810:
    Lda(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    if (Z()) goto CODE_26D81C;
    Lda(Ram::Global_FrameCounter);
    And(0x02);
    if (Z()) goto CODE_26D81C;
    return;
CODE_26D81C:
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tay();
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sta(OAMBuffer::XDisp(0x3C) + y);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sta(OAMBuffer::YDisp(0x3C) + y);
    LdaImm(kMarioPalette);
    Sta(0x0A);
    Lda(0x190E);
    if (Z()) goto CODE_26D83C;
    LdaImm(kLuigiPalette);
    Sta(0x0A);
CODE_26D83C:
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    Tax();
    Lda(kDATA_21ED16 + x);
    OraM(0x0A);
    Sta(OAMBuffer::Prop(0x3C) + y);
    Ldx(0x190E);
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x02);
    if (Z()) goto CODE_26D859;
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    BitImm(0x01);
    if (!Z()) goto CODE_26D861;
CODE_26D859:
    Lda(OAMBuffer::Prop(0x3C) + y);
    And(kPropNoXFlip);
    Sta(OAMBuffer::Prop(0x3C) + y);
CODE_26D861:
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x02);
    if (Z()) goto CODE_26D89D;
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    BitImm(0x01);
    if (Z()) goto CODE_26D89D;
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_26D890;
    Txa();
    EorM(0x078C);
    And(0x01);
    if (!Z()) goto CODE_26D890;
    Lda(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseWin);
    if (Z()) goto CODE_26D886;
    Cmp(kPoseSmallWin);
    if (!Z()) goto CODE_26D890;
CODE_26D886:
    Lda(OAMBuffer::Prop(0x3C) + y);
    And(kPropNoXFlip);
    Sta(OAMBuffer::Prop(0x3C) + y);
    goto CODE_26D89D;
CODE_26D890:
    Lda(OAMBuffer::XDisp(0x3C) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x3C) + y);
    LdaImm(0xF8);
    goto CODE_26D89F;
CODE_26D89D:
    LdaImm(0x08);
CODE_26D89F:
    Sta(0x0000);
    LdaImm(kMarioTileBase);
    Sta(OAMBuffer::Tile(0x3C) + y);
    Cpx(0x00);
    if (Z()) goto CODE_26D8B0;
    LdaImm(kLuigiTileBase);
    Sta(OAMBuffer::Tile(0x3C) + y);
CODE_26D8B0:
    Lda(OAMBuffer::XDisp(0x3C) + y);
    Sta(OAMBuffer::XDisp(0x3E) + y);
    Sta(OAMBuffer::XDisp(0x40) + y);
    Sta(OAMBuffer::XDisp(0x42) + y);
    Clc();
    AdcM(0x0000);
    Sta(OAMBuffer::XDisp(0x3D) + y);
    Sta(OAMBuffer::XDisp(0x3F) + y);
    Sta(OAMBuffer::XDisp(0x41) + y);
    Sta(OAMBuffer::XDisp(0x43) + y);
    Lda(OAMBuffer::YDisp(0x3C) + y);
    Sta(OAMBuffer::YDisp(0x3D) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x3E) + y);
    Sta(OAMBuffer::YDisp(0x3F) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x40) + y);
    Sta(OAMBuffer::YDisp(0x41) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x42) + y);
    Sta(OAMBuffer::YDisp(0x43) + y);
    Lda(OAMBuffer::Tile(0x3C) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x3D) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x3E) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x3F) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x40) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x41) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x42) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x43) + y);
    Lda(OAMBuffer::Prop(0x3C) + y);
    Sta(OAMBuffer::Prop(0x3D) + y);
    Sta(OAMBuffer::Prop(0x3E) + y);
    Sta(OAMBuffer::Prop(0x3F) + y);
    Sta(OAMBuffer::Prop(0x40) + y);
    Sta(OAMBuffer::Prop(0x41) + y);
    Sta(OAMBuffer::Prop(0x42) + y);
    Sta(OAMBuffer::Prop(0x43) + y);
    Sta(0x00);
    Lda(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseBigKick);
    if (!Z()) goto CODE_26D97D;
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D97D;
    // The big kick's foot: two 8x8 tiles at entry $34 + X * 4.
    Phy();
    Tya();
    Lsr();
    Tay();
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::YDisp(0x34) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x35) + y);
    LdaImm(kKickFootTile);
    Sta(OAMBuffer::Tile(0x34) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x35) + y);
    Lda(0x00);
    Sta(OAMBuffer::Prop(0x34) + y);
    Sta(OAMBuffer::Prop(0x35) + y);
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    BitImm(0x01);
    if (!Z()) goto CODE_26D964;
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sec();
    Sbc(0x08);
    goto CODE_26D96A;
CODE_26D964:
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x10);
CODE_26D96A:
    Sta(OAMBuffer::XDisp(0x34) + y);
    Sta(OAMBuffer::XDisp(0x35) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x34) + y);
    Sta(OAMTileSizeBuffer::Slot(0x35) + y);
    Ply();
CODE_26D97D:
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Cmp(0xF1);
    if (!C()) goto CODE_26D9CA;
    // Past $F0: a copy of all eight entries at $4C with X bit 8 set.
    Phy();
    LdaImm(0x08);
    Sta(0x00);
CODE_26D989:
    Lda(OAMBuffer::XDisp(0x3C) + y);
    Sta(OAMBuffer::XDisp(0x4C) + y);
    Lda(OAMBuffer::YDisp(0x3C) + y);
    Sta(OAMBuffer::YDisp(0x4C) + y);
    Lda(OAMBuffer::Tile(0x3C) + y);
    Sta(OAMBuffer::Tile(0x4C) + y);
    Lda(OAMBuffer::Prop(0x3C) + y);
    Sta(OAMBuffer::Prop(0x4C) + y);
    Tya();
    Clc();
    Adc(0x04);
    Tay();
    DecM(0x00);
    if (!Z()) goto CODE_26D989;
    Pla();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x4C) + y);
    Sta(OAMTileSizeBuffer::Slot(0x4E) + y);
    Sta(OAMTileSizeBuffer::Slot(0x50) + y);
    Sta(OAMTileSizeBuffer::Slot(0x52) + y);
    Sta(OAMTileSizeBuffer::Slot(0x4D) + y);
    Sta(OAMTileSizeBuffer::Slot(0x4F) + y);
    Sta(OAMTileSizeBuffer::Slot(0x51) + y);
    Sta(OAMTileSizeBuffer::Slot(0x53) + y);
    goto CODE_26D9CE;
CODE_26D9CA:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_26D9CE:
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x3C) + y);
    Sta(OAMTileSizeBuffer::Slot(0x3D) + y);
    Sta(OAMTileSizeBuffer::Slot(0x3E) + y);
    Sta(OAMTileSizeBuffer::Slot(0x3F) + y);
    Sta(OAMTileSizeBuffer::Slot(0x40) + y);
    Sta(OAMTileSizeBuffer::Slot(0x41) + y);
    Sta(OAMTileSizeBuffer::Slot(0x42) + y);
    Sta(OAMTileSizeBuffer::Slot(0x43) + y);
}

// CODE_26D9E9 ($26D9E9; line 56895): the players against each other --
// neither dead and not in the $18B9 cooldown: both clippings (a small or
// ducking player's box two lower), and on contact both back to state 1, a
// $0C-frame cooldown, and CODE_26DA36.
void LevelEngine::CODE_26D9E9() {
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x02);
    if (Z()) return;
    Lda(Ram::BattleMode_LuigisState);
    Cmp(0x02);
    if (Z()) return;
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision);
    if (!Z()) goto CODE_26DA32;
    LdxImm(0x01);
    LdyImm(0x04);
CODE_26DA00:
    SMB3_BattleMode_GetPlayerClipping_Main();
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26DA0D;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (Z()) goto CODE_26DA16;
CODE_26DA0D:
    Lda(0x0000 + y);
    Sec();
    Sbc(0x02);
    Sta(0x0000 + y);
CODE_26DA16:
    Dey();
    Dey();
    Dey();
    Dey();
    Dex();
    if (!N()) goto CODE_26DA00;
    SMB3_BattleMode_CheckForContact_Main();
    if (!C()) return;
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState);
    Sta(Ram::BattleMode_LuigisState);
    LdaImm(0x0C);
    Sta(Ram::BattleMode_DisableMarioToLuigiCollision);
    CODE_26DA36();
    return;
CODE_26DA32:
    DecM(Ram::BattleMode_DisableMarioToLuigiCollision);
}

// CODE_26DA36 ($26DA36; line 56943): the bump. Within 8 pixels vertically
// (Mario's Y +$10 when X = $FF's "power-up" is set -- see the file comment):
// side by side, CODE_26DB31. Otherwise one lands on the other: a smoke puff
// between them (both on the top page), the lower one nudged a pixel away,
// and each one's Y speed/squish/sound from DATA_21ED1D.
void LevelEngine::CODE_26DA36() {
    Stz(Ram::BattleMode_MariosFreezeHurtTimerFlag);
    Stz(Ram::BattleMode_LuigisFreezeHurtTimerFlag);
    Stz(0x0000);
    // X is $FF here (CODE_26D9E9's loop): this reads $1AAA.
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26DA49;
    LdaImm(0x10);
    Sta(0x0000);
CODE_26DA49:
    Lda(Ram::BattleMode_MariosYPosLo);
    Clc();
    AdcM(0x0000);
    Sec();
    SbcM(Ram::BattleMode_LuigisYPosLo);
    Php();
    if (!N()) goto CODE_26DA5A;
    Eor(0xFF);
    Ina();
CODE_26DA5A:
    Cmp(0x08);
    if (C()) goto CODE_26DA61;
    CODE_26DB31();
    return;
CODE_26DA61:
    LdyImm(0x00);
    Plp();
    if (!C()) goto CODE_26DA67;
    Iny();
CODE_26DA67:
    Lda(Ram::BattleMode_MariosYPosHi);
    OraM(Ram::BattleMode_LuigisYPosHi);
    if (!Z()) goto CODE_26DAD2;
    Phy();
    Tya();
    Sta(0x000F);
    CODE_26F08E();
    if (C()) goto CODE_26DAD1;
    LdaImm(0x00);
    Sta(Ram::BattleSmokeSpr_AnimationFrame + y);
    LdaImm(0x02);
    Sta(Ram::BattleSmokeSpr_OAMTileSize + y);
    Asl();
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + y);
    Lda(Ram::BattleMode_LuigisXPosLo);
    Sec();
    SbcM(Ram::BattleMode_MariosXPosLo);
    if (!N()) goto CODE_26DA94;
    Sec();
    Ror();
    goto CODE_26DA95;
CODE_26DA94:
    Lsr();
CODE_26DA95:
    Clc();
    AdcM(Ram::BattleMode_MariosXPosLo);
    Sta(Ram::BattleSmokeSpr_XPosLo + y);
    Lda(0x000F);
    if (Z()) goto CODE_26DAB6;
    Lda(Ram::BattleMode_MariosPowerUp);
    if (!Z()) goto CODE_26DAAE;
    Lda(Ram::BattleMode_MariosYPosLo);
    Clc();
    Adc(0x08);
    goto CODE_26DAC9;
CODE_26DAAE:
    Lda(Ram::BattleMode_MariosYPosLo);
    Sec();
    Sbc(0x08);
    goto CODE_26DAC9;
CODE_26DAB6:
    Lda(Ram::BattleMode_LuigisPowerUp);
    if (!Z()) goto CODE_26DAC3;
    Lda(Ram::BattleMode_LuigisYPosLo);
    Clc();
    Adc(0x08);
    goto CODE_26DAC9;
CODE_26DAC3:
    Lda(Ram::BattleMode_LuigisYPosLo);
    Sec();
    Sbc(0x08);
CODE_26DAC9:
    Sta(Ram::BattleSmokeSpr_YPosLo + y);
    LdaImm(0x01);
    Sta(Ram::BattleSmokeSpr_SpriteID + y);
CODE_26DAD1:
    Ply();
CODE_26DAD2:
    Phx();
    Tyx();
    Tya();
    Eor(0x01);
    Tay();
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sec();
    SbcM(Ram::BattleMode_MariosXPosLo + y);
    if (!C()) goto CODE_26DAE6;
    IncM(Ram::BattleMode_MariosXPosLo + x);
    goto CODE_26DAE9;
CODE_26DAE6:
    DecM(Ram::BattleMode_MariosXPosLo + x);
CODE_26DAE9:
    Txy();
    Plx();
    Lda(kDATA_21ED1D + y);
    AndM(Ram::BattleMode_MariosYSpeed);
    if (!N()) goto CODE_26DAF6;
    CODE_26DB0F();
    return;
CODE_26DAF6:
    Lda(kDATA_21ED1D + y);
    Sta(Ram::BattleMode_MariosYSpeed);
    Lda(Ram::BattleMode_MariosTileCollisionFlags);
    And(0x04);
    if (Z()) {
        CODE_26DB0F();
        return;
    }
    Lda(kDATA_21ED1D + 0x03 + y);
    Sta(Ram::BattleMode_MariosSquishAnimationTimer);
    Lda(kDATA_21ED1D + 0x06 + y);
    Sta(Ram::Global_SoundCh1);
    CODE_26DB0F();
}

// CODE_26DB0F ($26DB0F; line 57066): Luigi's half of the bump.
void LevelEngine::CODE_26DB0F() {
    Lda(kDATA_21ED1D + 0x01 + y);
    AndM(Ram::BattleMode_LuigisYSpeed);
    if (N()) return;
    Lda(kDATA_21ED1D + 0x01 + y);
    Sta(Ram::BattleMode_LuigisYSpeed);
    Lda(Ram::BattleMode_LuigisTileCollisionFlags);
    And(0x04);
    if (Z()) return;
    Lda(kDATA_21ED1D + 0x04 + y);
    Sta(Ram::BattleMode_LuigisSquishAnimationTimer);
    Lda(kDATA_21ED1D + 0x07 + y);
    Sta(Ram::Global_SoundCh1);
}

// CODE_26DB31 ($26DB31; line 57082): side by side -- a smoke puff between
// them (Mario on screen), then both pushed apart (a small player bounces
// further off a big one), wrapping at the screen edge, facing each other.
// The PLP matches CODE_26DA36's PHP.
void LevelEngine::CODE_26DB31() {
    Lda(Ram::BattleMode_MariosYPosHi);
    if (Z()) goto CODE_26DB3D;
    Lda(Ram::BattleMode_MariosYPosLo);
    Cmp(0xF0);
    if (!C()) goto CODE_26DB87;
CODE_26DB3D:
    CODE_26F08E();
    if (C()) goto CODE_26DB87;
    LdaImm(0x00);
    Sta(Ram::BattleSmokeSpr_AnimationFrame + y);
    LdaImm(0x02);
    Sta(Ram::BattleSmokeSpr_OAMTileSize + y);
    LdaImm(0x04);
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + y);
    Lda(Ram::BattleMode_MariosXPosLo);
    CmpM(Ram::BattleMode_LuigisXPosLo);
    if (C()) goto CODE_26DB5E;
    Clc();
    Adc(0x08);
    goto CODE_26DB61;
CODE_26DB5E:
    Sec();
    Sbc(0x08);
CODE_26DB61:
    Sta(Ram::BattleSmokeSpr_XPosLo + y);
    Lda(Ram::BattleMode_MariosPowerUp);
    EorM(Ram::BattleMode_LuigisPowerUp);
    if (!Z()) goto CODE_26DB79;
    Lda(Ram::BattleMode_MariosPowerUp);
    if (Z()) goto CODE_26DB79;
    Lda(Ram::BattleMode_MariosYPosLo);
    Clc();
    Adc(0x08);
    goto CODE_26DB7F;
CODE_26DB79:
    Lda(Ram::BattleMode_MariosYPosLo);
    Clc();
    Adc(0x14);
CODE_26DB7F:
    Sta(Ram::BattleSmokeSpr_YPosLo + y);
    LdaImm(0x01);
    Sta(Ram::BattleSmokeSpr_SpriteID + y);
CODE_26DB87:
    Plp();
    LdyImm(0x00);
    Lda(Ram::BattleMode_MariosXPosLo);
    CmpM(Ram::BattleMode_LuigisXPosLo);
    if (C()) goto CODE_26DB93;
    Iny();
CODE_26DB93:
    EorM(Ram::BattleMode_LuigisXPosLo);
    if (!N()) goto CODE_26DBA5;
    LdaImm(0xEF);
    CmpM(Ram::BattleMode_MariosXPosLo);
    if (!C()) goto CODE_26DBA4;
    CmpM(Ram::BattleMode_LuigisXPosLo);
    if (C()) goto CODE_26DBA5;
CODE_26DBA4:
    Iny();
CODE_26DBA5:
    Lda(kDATA_21ED19 + y);
    Sta(Ram::BattleMode_MariosXSpeed);
    Lda(kDATA_21ED19 + 0x01 + y);
    Sta(Ram::BattleMode_LuigisXSpeed);
    Lda(Ram::BattleMode_MariosPowerUp);
    if (!Z()) goto CODE_26DBC1;
    Lda(Ram::BattleMode_LuigisPowerUp);
    if (Z()) goto CODE_26DBC1;
    Lda(kDATA_21ED26 + y);
    Sta(Ram::BattleMode_MariosXSpeed);
CODE_26DBC1:
    Lda(Ram::BattleMode_LuigisPowerUp);
    if (!Z()) goto CODE_26DBD1;
    Lda(Ram::BattleMode_MariosPowerUp);
    if (Z()) goto CODE_26DBD1;
    Lda(kDATA_21ED26 + 0x01 + y);
    Sta(Ram::BattleMode_LuigisXSpeed);
CODE_26DBD1:
    Tya();
    And(0x01);
    Ina();
    Sta(Ram::BattleMode_LuigisFacingDirection);
    Eor(0x03);
    Sta(Ram::BattleMode_MariosFacingDirection);
}

// SMB3_BattleMode_GetPlayerClipping_Main ($26DBDE; line 57174): player X's
// box into $00-$03 + Y: top (by power-up, ducking), left + 8, height 6 (12
// when big and standing), width 6.
void LevelEngine::SMB3_BattleMode_GetPlayerClipping_Main() {
    Phy();
    Lda(Ram::BattleMode_MariosPowerUp + x);
    Tay();
    if (Z()) goto CODE_26DBEB;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (Z()) goto CODE_26DBEB;
    Dey();
CODE_26DBEB:
    Lda(kDATA_21ED0B + y);
    Ply();
    Clc();
    AdcM(Ram::BattleMode_MariosYPosLo + x);
    Sta(0x0000 + y);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0001 + y);
    LdaImm(0x06);
    Pha();
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26DC10;
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (!Z()) goto CODE_26DC10;
    Pla();
    Asl();
    goto CODE_26DC11;
CODE_26DC10:
    Pla();
CODE_26DC11:
    Sta(0x0002 + y);
    LdaImm(0x06);
    Sta(0x0003 + y);
}

// SMB3_BattleMode_CheckForContact_Main ($26DC1A; line 57214): the boxes at
// $00-$03 and $04-$07 overlap on both axes: carry set.
void LevelEngine::SMB3_BattleMode_CheckForContact_Main() {
    Txa();
    Pha();
    LdxImm(0x01);
CODE_26DC1E:
    Lda(0x04 + x);
    Sec();
    SbcM(0x00 + x);
    if (!N()) goto CODE_26DC28;
    Eor(0xFF);
    Ina();
CODE_26DC28:
    Sta(0x08);
    Lda(0x02 + x);
    Clc();
    AdcM(0x06 + x);
    CmpM(0x08);
    if (!C()) goto CODE_26DC36;
    Dex();
    if (!N()) goto CODE_26DC1E;
CODE_26DC36:
    Pla();
    Tax();
}

// SMB3_BattleMode_HandleSpawningSprites_Main ($26DC39; line 57243): the
// spawner, every frame the round runs: $A9 counts frames; every $20 frames
// $190D counts, and when it wraps a reflecting Boo (CODE_26DC8F then ID $08).
// At $A9 = $80 every eighth pass a wave-motion Boo, else every fourth a
// mushroom from the pipe (unless two are out); otherwise at $A9 = 0 the next
// enemy of the spawn script (CODE_26DD33).
void LevelEngine::SMB3_BattleMode_HandleSpawningSprites_Main() {
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) return;
    IncM(0xA9);
    Lda(0xA9);
    And(0x1F);
    if (!Z()) goto CODE_26DC62;
    IncM(0x190D);
    if (!Z()) goto CODE_26DC62;
    CODE_26DC8F();
    Txa();
    if (N()) goto CODE_26DC62;
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(Def::SpriteID_BattleNorSpr08_ReflectingBoo);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    return;
CODE_26DC62:
    Lda(0xA9);
    Cmp(0x80);
    if (Z()) goto CODE_26DC6B;
    CODE_26DD33();
    return;
CODE_26DC6B:
    IncM(0x190C);
    Lda(0x190C);
    BitImm(0x07);
    if (Z()) {
        CODE_26DC8F();
        return;
    }
    IncM(0x1A32);
    Lda(0x1A32);
    BitImm(0x03);
    if (Z()) goto CODE_26DC82;
    CODE_26DD33();
    return;
CODE_26DC82:
    Lda(0x19BB);
    Cmp(0x02);
    if (!Z()) goto CODE_26DC8C;
    CODE_26DD33();
    return;
CODE_26DC8C:
    CODE_26DE23();
}

// CODE_26DC8F ($26DC8F; line 57295): a wave-motion Boo in slot 6 or 5 (any
// lower slot found is freed again), from one side at the height of the
// player the RNG picks (at least $10), $60 frames before it moves.
void LevelEngine::CODE_26DC8F() {
    Lda(0x1A31);
    Sta(0x0000);
    LdxImm(0x06);
    CODE_26DDCB();
    Txa();
    if (!N()) goto CODE_26DCA0;
    CODE_26DD32();
    return;
CODE_26DCA0:
    Lda(0x0000);
    Sta(0x1A31);
    DecM(0x18CA);
    Cpx(0x05);
    if (C()) goto CODE_26DCB0;
    CODE_26ED2A();
    return;
CODE_26DCB0:
    Lda(0x190C);
    Lsr();
    And(0x01);
    Tay();
    Lda(kDATA_21ED3C + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Lda(kDATA_21ED3A + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    CODE_25F805();
    Lda(0x192D);
    And(0x01);
    Tay();
    Lda(Ram::BattleMode_MariosYPosLo + y);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Lda(Ram::BattleMode_MariosYPosHi + y);
    if (!Z()) goto CODE_26DCED;
    Lda(Ram::BattleMode_MariosPowerUp + y);
    if (!Z()) goto CODE_26DCE6;
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(Ram::BattleNorSpr_YPosLo + x);
CODE_26DCE6:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0x10);
    if (C()) goto CODE_26DCF2;
CODE_26DCED:
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_YPosLo + x);
CODE_26DCF2:
    LdaImm(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Stz(Ram::BattleNorSpr_YSpeed + x);
    Stz(0x18A6 + x);
    CODE_26DD0B();
    LdaImm(0x60);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    LdaImm(Def::Define_SMAS_Sound0063_BooAppears);
    Sta(Ram::Global_SoundCh3);
}

// CODE_26DD0B ($26DD0B; line 57354): clear a new sprite's state.
void LevelEngine::CODE_26DD0B() {
    Stz(Ram::BattleNorSpr_YPosHi + x);
    Stz(0x18A6 + x);
    Stz(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Stz(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    Stz(Ram::BattleNorSpr_Table7E1953 + x);
    Stz(Ram::BattleNorSpr_InsidePipeTimer + x);
    Stz(0x18CD + x);
    Stz(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Stz(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    Stz(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Stz(Ram::BattleNorSpr_StoredXSpeed + x);
    Stz(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    Stz(Ram::BattleNorSpr_BlueEnemyFlag + x);
    CODE_26DD32();
}

// CODE_26DD32 ($26DD32; line 57368): RTS.
void LevelEngine::CODE_26DD32() {
}

// CODE_26DD33 ($26DD33; line 57371): at $A9 = 0, the next enemy: the spawn
// script's entry for phase $199A and step $1A31 (a Koopa, 3, skipped while
// $1A2A says one is out), through DATA_26DD63.
void LevelEngine::CODE_26DD33() {
    Lda(0xA9);
    And(0xFF);
    if (!Z()) {
        CODE_26DD32();
        return;
    }
CODE_26DD39:
    Lda(0x199A);
    Asl();
    Asl();
    AdcM(0x199A);
    AdcM(0x199A);
    AdcM(0x1A31);
    Tay();
    Phb();
    Phk(0x26);
    Plb();
    Lda(Abs(kDATA_26DD6B) + y);
    Cmp(0x03);
    if (!Z()) goto CODE_26DD5D;
    Ldy(Abs(0x1A2A));
    if (Z()) goto CODE_26DD5D;
    Plb();
    IncM(0x1A31);
    goto CODE_26DD39;
CODE_26DD5D:
    Plb();
    Asl();
    Tax();
    DATA_26DD63();
}

// DATA_26DD63 ($26DD63; line 57401): `JMP (DATA_26DD63,x)`.
void LevelEngine::DATA_26DD63() {
    switch (const uint8_t i = static_cast<uint8_t>(x >> 1); i) {
        case 0: SMB3_BattleMode_SpawnSpiny_Main(); return;
        case 1: SMB3_BattleMode_SpawnFighterFly_Main(); return;
        case 2: SMB3_BattleMode_SpawnCrab_Main(); return;
        case 3: SMB3_BattleMode_SpawnKoopa_Main(); return;
        default: DispatchOverrun("DATA_26DD63", i);
    }
}

// SMB3_BattleMode_SpawnCrab_Main ($26DDA1; line 57421): a crab (angry, and
// from the other pipe, while $1960 counts down).
void LevelEngine::SMB3_BattleMode_SpawnCrab_Main() {
    CODE_26DDC9();
    Txa();
    if (N()) return;
    LdaImm(Def::SpriteID_BattleNorSpr02_Crab);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(0x1960);
    if (Z()) return;
    DecM(0x1960);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    CODE_26DDFE();
}

// SMB3_BattleMode_SpawnFighterFly_Main ($26DDBD; line 57440).
void LevelEngine::SMB3_BattleMode_SpawnFighterFly_Main() {
    CODE_26DDC9();
    Txa();
    if (N()) return;
    LdaImm(Def::SpriteID_BattleNorSpr03_FighterFly);
    Sta(Ram::BattleNorSpr_SpriteID + x);
}

// SMB3_BattleMode_SpawnSpiny_Main ($26DDC9; line 57453): CODE_26DDC9.
void LevelEngine::SMB3_BattleMode_SpawnSpiny_Main() {
    CODE_26DDC9();
}

// CODE_26DDC9 ($26DDC9; line 57454): the enemy slots, 3 down to 0.
void LevelEngine::CODE_26DDC9() {
    LdxImm(0x03);
    CODE_26DDCB();
}

// CODE_26DDCB ($26DDCB; line 57456): the first empty slot from X down (X =
// $FF if none): a Spiny at the top of a pipe, $30 frames inside it, counting
// $18CA and stepping the spawn script (6 steps).
void LevelEngine::CODE_26DDCB() {
CODE_26DDCB:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_26DDD4;
    Dex();
    if (!N()) goto CODE_26DDCB;
    return;
CODE_26DDD4:
    IncM(0x18CA);
    IncM(0x1A31);
    Lda(0x1A31);
    Cmp(0x06);
    if (!Z()) goto CODE_26DDE4;
    Stz(0x1A31);
CODE_26DDE4:
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Stz(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(Def::SpriteID_BattleNorSpr00_Spiny);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    CODE_26DD0B();
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    CODE_26DDFE();
}

// CODE_26DDFE ($26DDFE; line 57485): pick the top pipe -- the side whose
// 16-bit counter ($1A3A left, $1A3C right) is behind, which is reset.
void LevelEngine::CODE_26DDFE() {
    Rep(0x30);
    LdyImm(0x0000);
    Lda(0x1A3A);
    CmpM(0x1A3C);
    if (C()) goto CODE_26DE11;
    Iny();
    Stz(0x1A3C);
    goto CODE_26DE14;
CODE_26DE11:
    Stz(0x1A3A);
CODE_26DE14:
    Sep(0x30);
    Lda(kDATA_21ED32 + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    CODE_26DE1C();
}

// CODE_26DE1C ($26DE1C; line 57501): the X speed out of pipe Y.
void LevelEngine::CODE_26DE1C() {
    Lda(kDATA_21ED34 + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_26DE23 ($26DE23; line 57506): a mushroom in slot 8 out of a pipe
// (a red mystery one by chance), unless one is already out.
void LevelEngine::CODE_26DE23() {
    Lda(Ram::BattleMode_PreventMushroomSpawns);
    if (!Z()) return;
    Lda(0x1A31);
    Sta(0x0000);
    LdxImm(0x08);
    CODE_26DDCB();
    Txa();
    if (N()) return;
    Lda(0x0000);
    Sta(0x1A31);
    DecM(0x18CA);
    Cpx(0x08);
    if (C()) goto CODE_26DE46;
    CODE_26ED2A();
    return;
CODE_26DE46:
    LdaImm(0x10);
    Pha();
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_26DE52;
    Pla();
    LdaImm(0xF0);
    Pha();
CODE_26DE52:
    Pla();
    Sta(Ram::BattleNorSpr_XSpeed + x);
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(Def::SpriteID_BattleNorSpr10_Mushroom);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(Ram::BattleMode_PreventMysteryMushroomSpawns);
    if (!Z()) goto CODE_26DE7F;
    CODE_25F805();
    And(0x1F);
    CmpM(Ram::BattleMode_MushroomSpawnCounter);
    if (C()) goto CODE_26DE7F;
    IncM(Ram::BattleMode_PreventMysteryMushroomSpawns);
    LdaImm(Def::SpriteID_BattleNorSpr11_RedMysteryMushroom);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MushroomSpawnCounter);
    goto CODE_26DE82;
CODE_26DE7F:
    IncM(Ram::BattleMode_MushroomSpawnCounter);
CODE_26DE82:
    IncM(Ram::BattleMode_PreventMushroomSpawns);
    IncM(0x19BB);
}

// SMB3_BattleMode_ProcessSprites_Main ($26DE89; line 57573): the Battle
// sprites, slot $0B down to 0 ($190E), each with its OAM offset for this
// frame's phase ($18C9, 14 phases), after a call to the RNG.
void LevelEngine::SMB3_BattleMode_ProcessSprites_Main() {
    Lda(0x1A28);
    if (!Z()) {
        CODE_26DEB3();
        return;
    }
    DecM(0x18C9);
    if (!N()) goto CODE_26DE98;
    LdaImm(0x0D);
    Sta(0x18C9);
CODE_26DE98:
    LdxImm(0x0B);
CODE_26DE9A:
    Stx(0x190E);
    Txa();
    Clc();
    AdcM(0x18C9);
    Tay();
    Lda(kDATA_21ED3E + y);
    Sta(0x18C8);
    CODE_25F805();
    CODE_26DEB4();
    Dex();
    if (!N()) goto CODE_26DE9A;
    CODE_26DEB3();
}

// CODE_26DEB3 ($26DEB3; line 57595): RTS.
void LevelEngine::CODE_26DEB3() {
}

// CODE_26DEB4 ($26DEB4; line 57598): one slot -- its two timers, then its
// status's routine (Y = the slot) through DATA_26DECF.
void LevelEngine::CODE_26DEB4() {
    Lda(0x18CD + x);
    if (Z()) goto CODE_26DEBC;
    DecM(0x18CD + x);
CODE_26DEBC:
    Lda(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    if (Z()) goto CODE_26DEC4;
    DecM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
CODE_26DEC4:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) {
        CODE_26DEB3();
        return;
    }
    Txy();
    Asl();
    Tax();
    DATA_26DECF();
}

// DATA_26DECF ($26DECF; line 57614): `JMP (DATA_26DECF,x)` on the status.
void LevelEngine::DATA_26DECF() {
    switch (const uint8_t i = static_cast<uint8_t>(x >> 1); i) {
        case 0: SMB3_BattleMode_BattleNorSprStatus00_EmptySlot_Main(); return;
        case 1: SMB3_BattleMode_BattleNorSprStatus01_Normal_Main(); return;
        case 2: SMB3_BattleMode_BattleNorSprStatus02_Stunned_Main(); return;
        case 3: SMB3_BattleMode_BattleNorSprStatus03_Dead_Main(); return;
        case 4: SMB3_BattleMode_BattleNorSprStatus04_KickedShell_Main(); return;
        default: DispatchOverrun("DATA_26DECF", i);
    }
}

// SMB3_BattleMode_BattleNorSprStatus00_EmptySlot_Main ($26DED9; line 57624).
void LevelEngine::SMB3_BattleMode_BattleNorSprStatus00_EmptySlot_Main() {
    Tyx();
}

// SMB3_BattleMode_BattleNorSprStatus01_Normal_Main ($26DEDB; line 57632): a
// live sprite. While anything freezes the round, only the tile collision and
// the POW check run, and enemies skip to their drawing (CODE_26E35F); coins,
// items and the block still count their timers, Boos still turn. Then the
// facing from the X speed, $1962 from the Y speed, and the sprite's routine
// through DATA_26DF51.
void LevelEngine::SMB3_BattleMode_BattleNorSprStatus01_Normal_Main() {
    Tyx();
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (Z()) goto CODE_26DF18;
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (Z()) goto CODE_26DF28;
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (Z()) goto CODE_26DF28;
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (C()) goto CODE_26DF28;
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (Z()) goto CODE_26DF30;
    Cmp(Def::SpriteID_BattleNorSpr08_ReflectingBoo);
    if (Z()) goto CODE_26DF30;
    Cmp(Def::SpriteID_BattleNorSpr09_FallingBoo);
    if (Z()) goto CODE_26DF30;
    Cmp(Def::SpriteID_BattleNorSpr0F_KickedBlock);
    if (Z()) goto CODE_26DF28;
    CODE_26E35F();
    return;
CODE_26DF18:
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    if (Z()) goto CODE_26DF20;
    DecM(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
CODE_26DF20:
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26DF28;
    DecM(Ram::BattleNorSpr_InsidePipeTimer + x);
CODE_26DF28:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26DF30;
    DecM(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26DF30:
    LdaImm(0x01);
    Ldy(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_26DF39;
    LdaImm(0x02);
CODE_26DF39:
    Sta(Ram::BattleNorSpr_FacingDirection + x);
    LdaImm(0x04);
    Ldy(Ram::BattleNorSpr_YSpeed + x);
    if (!N()) goto CODE_26DF45;
    LdaImm(0x08);
CODE_26DF45:
    Sta(0x1962 + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Txy();
    Asl();
    Tax();
    DATA_26DF51();
}

// DATA_26DF51 ($26DF51; line 57692): `JMP (DATA_26DF51,x)` on the sprite ID.
void LevelEngine::DATA_26DF51() {
    switch (const uint8_t i = static_cast<uint8_t>(x >> 1); i) {
        case 0x00: SMB3_BattleMode_BattleNorSpr00_Spiny_Main(); return;
        case 0x01: SMB3_BattleMode_BattleNorSpr01_UnusedSprite_Main(); return;
        case 0x02: SMB3_BattleMode_BattleNorSpr02_Crab_Main(); return;
        case 0x03: SMB3_BattleMode_BattleNorSpr03_FighterFly_Main(); return;
        case 0x04: SMB3_BattleMode_BattleNorSpr04_UnusedWallBouncingFireball_Main(); return;
        case 0x05: SMB3_BattleMode_BattleNorSpr05_UnusedWallBouncingFireball_Main(); return;
        case 0x06: SMB3_BattleMode_BattleNorSpr06_UnusedWallBouncingFireball_Main(); return;
        case 0x07: SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main(); return;
        case 0x08: SMB3_BattleMode_BattleNorSpr08_ReflectingBoo_Main(); return;
        case 0x09: SMB3_BattleMode_BattleNorSpr09_UnusedFallingBoo_Main(); return;
        case 0x0A: SMB3_BattleMode_BattleNorSpr0A_Koopa_Main(); return;
        case 0x0B: SMB3_BattleMode_BattleNorSpr0B_Coin_Main(); return;
        case 0x0C: SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main(); return;
        case 0x0D: SMB3_BattleMode_BattleNotSpr0D_StationaryCard_Main(); return;
        case 0x0E: SMB3_BattleMode_BattleNotSpr0E_BouncingCard_Main(); return;
        case 0x0F: SMB3_BattleMode_BattleNotSpr0F_KickedBlock_Main(); return;
        case 0x10: SMB3_BattleMode_BattleNotSpr10_Mushroom_Main(); return;
        case 0x11: SMB3_BattleMode_BattleNotSpr11_RedMysteryMushroom_Main(); return;
        case 0x12: SMB3_BattleMode_BattleNotSpr12_GreenMysteryMushroom_Main(); return;
        case 0x13: SMB3_BattleMode_BattleNorSpr13_EnemyKillCoin_Main(); return;
        default: DispatchOverrun("DATA_26DF51", i);
    }
}

// SMB3_BattleMode_BattleNotSpr0F_KickedBlock_Main ($26DF79; line 57717): the
// (unused) kicked block -- move, fall (+3 up to $7D), gone below $F0.
void LevelEngine::SMB3_BattleMode_BattleNotSpr0F_KickedBlock_Main() {
    Tyx();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26DF89;
    Cmp(0x7D);
    if (C()) goto CODE_26DF92;
CODE_26DF89:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_26DF92:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(kOffscreenY);
    if (!C()) goto CODE_26DF9C;
    CODE_26ED2A();
    return;
CODE_26DF9C:
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
}

// SMB3_BattleMode_BattleNotSpr0D_StationaryCard_Main ($26DF9F; line 57753):
// the moving card with no X speed.
void LevelEngine::SMB3_BattleMode_BattleNotSpr0D_StationaryCard_Main() {
    Tyx();
    Stz(Ram::BattleNorSpr_XSpeed + x);
    CODE_26DFA6();
}

// SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main ($26DFA5; line 57760): the
// cards and the mushrooms share one routine (TYX, then CODE_26DFA6).
void LevelEngine::SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main() {
    Tyx();
    CODE_26DFA6();
}

// SMB3_BattleMode_BattleNotSpr0E_BouncingCard_Main ($26DFA5; line 57762).
void LevelEngine::SMB3_BattleMode_BattleNotSpr0E_BouncingCard_Main() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr10_Mushroom ($26DFA5; line 57763).
void LevelEngine::SMB3_BattleMode_BattleNotSpr10_Mushroom() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr10_Mushroom_Main ($26DFA5; line 57764).
void LevelEngine::SMB3_BattleMode_BattleNotSpr10_Mushroom_Main() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr11_RedMysteryMushroom ($26DFA5; line 57765).
void LevelEngine::SMB3_BattleMode_BattleNotSpr11_RedMysteryMushroom() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr11_RedMysteryMushroom_Main ($26DFA5; line 57766).
void LevelEngine::SMB3_BattleMode_BattleNotSpr11_RedMysteryMushroom_Main() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr12_GreenMysteryMushroom ($26DFA5; line 57767).
void LevelEngine::SMB3_BattleMode_BattleNotSpr12_GreenMysteryMushroom() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// SMB3_BattleMode_BattleNotSpr12_GreenMysteryMushroom_Main ($26DFA5; line 57768).
void LevelEngine::SMB3_BattleMode_BattleNotSpr12_GreenMysteryMushroom_Main() {
    SMB3_BattleMode_BattleNotSpr0C_MovingCard_Main();
}

// CODE_26DFA6 ($26DFA6; line 57771): the cards and mushrooms. Unless frozen:
// the pipe exits (the mushrooms), move, the tile collision, gravity (+2, the
// bouncing card +1), turn at walls; on the ground the snap (the bouncing card
// bounces $DC) and the POW check; then draw -- a card by its ID's tile (the
// frame cycling every 8 frames), a mushroom through the generic routine,
// unflipped -- and the player contact.
void LevelEngine::CODE_26DFA6() {
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26DFE7;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (!C()) goto CODE_26DFC4;
    CODE_26E204();
    if (Unwound()) return;
CODE_26DFC4:
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0E_BouncingCard);
    if (Z()) goto CODE_26DFE7;
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    AndM(Ram::BattleNorSpr_FacingDirection + x);
    if (Z()) goto CODE_26DFE7;
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
CODE_26DFE7:
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) return;
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_26E00A;
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0E_BouncingCard);
    if (!Z()) goto CODE_26E007;
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26E007;
    LdaImm(0xDC);
    Sta(Ram::BattleNorSpr_YSpeed + x);
CODE_26E007:
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
CODE_26E00A:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (C()) goto CODE_26E020;
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Ldx(kDATA_21ED81 + y);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x06);
    goto CODE_26E030;
CODE_26E020:
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
    Ldy(0x18C8);
    Lda(OAMBuffer::Prop(0x5C) + y);
    And(kPropNoXFlip);
    Sta(OAMBuffer::Prop(0x5C) + y);
    goto CODE_26E033;
CODE_26E030:
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
CODE_26E033:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
}

// SMB3_BattleMode_BattleNorSpr0B_Coin_Main ($26E037; line 57855): the
// (unused) coin. Collected ($18E9 counting): the sparkle, then gone. Else
// (unfrozen) it falls once knocked ($18A6), gone below $E0, and the player
// contact; then its one 16x16 tile at the slot's OAM offset + $100 (or entry
// 0/4 while sparkling), behind the pipe while inside it.
void LevelEngine::SMB3_BattleMode_BattleNorSpr0B_Coin_Main() {
    Tyx();
    Ldy(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26E043;
    Dey();
    if (!Z()) goto CODE_26E073;
    CODE_26ED2A();
    return;
CODE_26E043:
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x0076);
    OraM(0x18CD + x);
    if (!Z()) goto CODE_26E073;
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(0x18A6 + x);
    if (Z()) goto CODE_26E06D;
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) goto CODE_26E06D;
    Stz(Ram::BattleNorSpr_CurrentStatus + x);
    return;
CODE_26E06D:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E073:
    Rep(0x30);
    Lda(0x18C8);
    And(0x00FF);
    Clc();
    Adc(0x0100);
    Tay();
    Sep(0x20);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26E09D;
    Lda(OAMBuffer::YDisp(0x00));
    Cmp(kOffscreenY);
    if (Z()) goto CODE_26E09A;
    Lda(OAMBuffer::YDisp(0x04));
    Cmp(kOffscreenY);
    if (!Z()) goto CODE_26E09D;
    LdyImm(0x0010);
    goto CODE_26E09D;  // BNE, always taken
CODE_26E09A:
    LdyImm(0x0000);
CODE_26E09D:
    LdaImm(0x00);
    CmpM(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(kCoinPropOut);
    if (C()) goto CODE_26E0A8;
    LdaImm(kCoinPropInPipe);
CODE_26E0A8:
    Sta(OAMBuffer::Prop(0x00) + y);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Sec();
    Sbc(0x04);
    Sta(OAMBuffer::XDisp(0x00) + y);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26E0D7;
    // SEP #$10 drops Y's high byte: the sparkle's tile, its property and
    // its size go to OAM Y & $FF (retail).
    Sep(0x10);
    Lsr();
    And(0x07);
    Tax();
    Lda(kDATA_21ED5D + x);
    Sta(OAMBuffer::Tile(0x00) + y);
    Ldx(0x190E);
    LdaImm(kCoinPropSparkle);
    Sta(OAMBuffer::Prop(0x00) + y);
    Rep(0x10);
    goto CODE_26E0EF;
CODE_26E0D7:
    Phy();
    Sep(0x10);
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    Clc();
    AdcM(0x190E);
    And(0x03);
    Tay();
    Lda(kDATA_21ED59 + y);
    Rep(0x10);
    Ply();
    Sta(OAMBuffer::Tile(0x00) + y);
CODE_26E0EF:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x0002);
    Sta(OAMTileSizeBuffer::Slot(0x00) + y);
    Sep(0x30);
}

// SMB3_BattleMode_BattleNorSpr13_EnemyKillCoin_Main ($26E0FE; line 57969):
// the coin a defeated enemy leaves. Collected: the sparkle, then gone.
// Unfrozen: the pipe exits, move, the tile collision, gravity +2; turn at
// walls; on the ground the snap and the POW check; then the sparkle's tile
// (indexed by X, the slot -- retail) or the spin with the player contact,
// drawn through the generic routine's second entry.
void LevelEngine::SMB3_BattleMode_BattleNorSpr13_EnemyKillCoin_Main() {
    Tyx();
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26E10A;
    Dea();
    if (!Z()) goto CODE_26E10A;
    CODE_26ED2A();
    return;
CODE_26E10A:
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    Sta(0x0F);
    if (!Z()) goto CODE_26E132;
    CODE_26E204();
    if (Unwound()) return;
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_26E132:
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    AndM(Ram::BattleNorSpr_FacingDirection + x);
    if (Z()) goto CODE_26E13F;
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
CODE_26E13F:
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) return;
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_26E151;
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
CODE_26E151:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26E15F;
    Lsr();
    And(0x07);
    Tay();
    Lda(kDATA_21ED5D + x);  // retail: X, not the Y above
    goto CODE_26E178;
CODE_26E15F:
    Lda(0x0F);
    if (!Z()) goto CODE_26E166;
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
CODE_26E166:
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    Clc();
    AdcM(0x190E);
    And(0x03);
    Tay();
    Lda(kDATA_21ED59 + y);
CODE_26E178:
    Tax();
    LdaImm(0x02);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
}

// SMB3_BattleMode_BattleNorSpr01_UnusedSprite_Main ($26E17F; line 58047).
void LevelEngine::SMB3_BattleMode_BattleNorSpr01_UnusedSprite_Main() {
    Tyx();
    CODE_26E180();
}

// CODE_26E180 ($26E180; line 58050): move in X -- inside a pipe at the
// pipe's walking speed for the facing, the sprite's own speed kept.
void LevelEngine::CODE_26E180() {
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Pha();
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26E192;
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(kDATA_21ED6A + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
CODE_26E192:
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    Pla();
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// SMB3_BattleMode_BattleNorSpr03_FighterFly_Main ($26E19A; line 58067): the
// fighter fly -- the pipe exits; hops (Y speed $E4 when its landing pause
// runs out), gravity +1 up to $40; on the ground the pause ($10), the stored
// X speed back, the snap and the POW check (inside a pipe: no hop); then the
// common tail CODE_26E35F.
void LevelEngine::SMB3_BattleMode_BattleNorSpr03_FighterFly_Main() {
    Tyx();
    CODE_26E204();
    if (Unwound()) return;
    Ldy(Ram::BattleNorSpr03_FighterFly_FreezeAllMovementTimer + x);
    if (Z()) goto CODE_26E1AB;
    Dey();
    if (!Z()) goto CODE_26E1BD;
    LdaImm(0xE4);
    Sta(Ram::BattleNorSpr_YSpeed + x);
CODE_26E1AB:
    CODE_26E180();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26E1BA;
    Cmp(0x40);
    if (C()) goto CODE_26E1BD;
CODE_26E1BA:
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_26E1BD:
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_26E1D2;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Clc();
    Adc(0x04);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    goto CODE_26E201;
CODE_26E1D2:
    Asl();
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    if (Z()) goto CODE_26E1E1;
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Stz(Ram::BattleNorSpr_StoredXSpeed + x);
CODE_26E1E1:
    Lda(Ram::BattleNorSpr03_FighterFly_FreezeAllMovementTimer + x);
    if (!Z()) goto CODE_26E1EB;
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr03_FighterFly_FreezeAllMovementTimer + x);
CODE_26E1EB:
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26E201;
    Stz(Ram::BattleNorSpr03_FighterFly_FreezeAllMovementTimer + x);
    Stz(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::Global_FrameCounter);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E201:
    CODE_26E35F();
}

// CODE_26E204 ($26E204; line 58138): the bottom pipes. At the bottom row
// ($A0+): reaching a pipe's mouth starts the walk in ($60 frames; a Koopa $68,
// a kicked shell $28); walking out past it with the timer running ends the
// trip -- an enemy coin is freed and the spawner runs again, an item is
// freed (CODE_26EB99), an enemy goes back to the top pipe the counters pick,
// turned to face out. Those three end `PLA / PLA / RTS`: back to the sprite
// loop, past the sprite's routine.
void LevelEngine::CODE_26E204() {
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xA0);
    if (C()) goto CODE_26E20E;
CODE_26E20B:
    CODE_26E296();
    return;
CODE_26E20E:
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) goto CODE_26E20B;
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    And(0xFE);
    CmpM(kDATA_21ED64 + y);
    if (!Z()) goto CODE_26E251;
    LdaImm(0x60);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) {
        CODE_26E296();
        return;
    }
    LdaImm(0x68);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) {
        CODE_26E296();
        return;
    }
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    CODE_26E296();
    return;
CODE_26E23F:
    CODE_26ED2A();
    Stz(0xA9);
    CODE_26DD33();
    goto CODE_26E294;
CODE_26E249:
    CODE_26EB99();
    CODE_26ED2A();
    goto CODE_26E294;
CODE_26E251:
    CmpM(kDATA_21ED66 + y);
    if (!Z()) {
        CODE_26E296();
        return;
    }
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) {
        CODE_26E296();
        return;
    }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (Z()) goto CODE_26E23F;
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (C()) goto CODE_26E249;
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Stz(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    Rep(0x30);
    LdyImm(0x0000);
    Lda(0x1A3A);
    CmpM(0x1A3C);
    if (C()) goto CODE_26E281;
    Iny();
    Stz(0x1A3C);
    goto CODE_26E284;
CODE_26E281:
    Stz(0x1A3A);
CODE_26E284:
    Sep(0x30);
    Lda(kDATA_21ED32 + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    EorM(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_26E294;
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
CODE_26E294:
    // PLA / PLA: the caller's return address is discarded (A would hold its
    // high byte; nothing after the unwind reads it).
    DiscardCallerReturn();
}

// CODE_26E296 ($26E296; line 58229): RTS.
void LevelEngine::CODE_26E296() {
}

// SMB3_BattleMode_BattleNorSpr00_Spiny_Main ($26E297; line 58235): the
// Spiny, the crab and the Koopa share one routine -- the pipe exits, then
// (not turning) move and fall (+2 up to $40).
void LevelEngine::SMB3_BattleMode_BattleNorSpr00_Spiny_Main() {
    Tyx();
    CODE_26E204();
    if (Unwound()) return;
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (!Z()) {
        CODE_26E2B5();
        return;
    }
    CODE_26E180();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) {
        CODE_26E2AF();
        return;
    }
    Cmp(0x40);
    if (C()) {
        CODE_26E2B5();
        return;
    }
    CODE_26E2AF();
}

// SMB3_BattleMode_BattleNorSpr02_Crab_Main ($26E297; line 58237).
void LevelEngine::SMB3_BattleMode_BattleNorSpr02_Crab_Main() {
    SMB3_BattleMode_BattleNorSpr00_Spiny_Main();
}

// SMB3_BattleMode_BattleNorSpr0A_Koopa ($26E297; line 58238).
void LevelEngine::SMB3_BattleMode_BattleNorSpr0A_Koopa() {
    SMB3_BattleMode_BattleNorSpr00_Spiny_Main();
}

// SMB3_BattleMode_BattleNorSpr0A_Koopa_Main ($26E297; line 58239).
void LevelEngine::SMB3_BattleMode_BattleNorSpr0A_Koopa_Main() {
    SMB3_BattleMode_BattleNorSpr00_Spiny_Main();
}

// CODE_26E2AF ($26E2AF; line 58255): gravity +2 (the USA build has no
// frame-counter step here).
void LevelEngine::CODE_26E2AF() {
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    CODE_26E2B5();
}

// CODE_26E2B5 ($26E2B5; line 58264): the tile collision. In the air: a
// turning enemy keeps moving and falling (looping back here while it falls
// at $40 or more), else its animation resets. On the ground: the snap and
// the POW check; walking, the animation steps (faster for an angry crab or
// a fast Koopa, inside a pipe); a landing from $08+ turns a Koopa around at
// random, or gives another enemy back its stored X speed.
void LevelEngine::CODE_26E2B5() {
CODE_26E2B5:
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_26E2E2;
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (Z()) goto CODE_26E2DC;
    CODE_26E180();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26E2D3;
    Cmp(0x40);
    if (C()) goto CODE_26E2B5;
CODE_26E2D3:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    CODE_26E35F();
    return;
CODE_26E2DC:
    Stz(Ram::BattleNorSpr_AnimationFrameCounter + x);
    CODE_26E35F();
    return;
CODE_26E2E2:
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Pha();
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (!Z()) goto CODE_26E35E;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E2FB;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E2FB:
    Lda(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    OraM(Ram::BattleNorSpr_Table7E1953 + x);
    if (Z()) goto CODE_26E306;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E306:
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26E311;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E311:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26E327;
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_26E320;
    Eor(0xFF);
    Ina();
CODE_26E320:
    Cmp(0x18);
    if (!C()) goto CODE_26E327;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E327:
    Pla();
    Cmp(0x08);
    if (!C()) {
        CODE_26E35F();
        return;
    }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26E351;
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Cmp(0x18);
    if (Z()) {
        CODE_26E35F();
        return;
    }
    Cmp(0xE8);
    if (Z()) {
        CODE_26E35F();
        return;
    }
    Pha();
    CODE_25F805();
    And(0x01);
    Tay();
    Pla();
    EorM(kDATA_21ED34 + y);
    if (!N()) {
        CODE_26E35F();
        return;
    }
    SMB3_BattleMode_MakeKoopaTurnAroundWhenLanding_Main();
    CODE_26E35F();
    return;
CODE_26E351:
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    if (Z()) {
        CODE_26E35F();
        return;
    }
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Stz(Ram::BattleNorSpr_StoredXSpeed + x);
    CODE_26E35F();
    return;
CODE_26E35E:
    Pla();
    CODE_26E35F();
}

// CODE_26E35F ($26E35F; line 58373): the enemies' common tail. A turning
// enemy (unfrozen, its frame timer out) steps its turn: at frame $0B's end
// (5, a crab 6) done with $10 frames of no sprite contact, at $0C's (3, a
// crab 4) its speed and facing flip; each frame's length from its own
// table. Then the draw, the turn's tile over the generic one, and (unfrozen)
// the sprite-to-sprite (not while turning) and player contacts.
void LevelEngine::CODE_26E35F() {
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (Z()) goto CODE_26E3E3;
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (!Z()) goto CODE_26E3E3;
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26E3E3;
    LdaImm(0x05);
    Sta(0x0B);
    LdaImm(0x03);
    Sta(0x0C);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E394;
    LdaImm(0x06);
    Sta(0x0B);
    LdaImm(0x04);
    Sta(0x0C);
CODE_26E394:
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    CmpM(0x0B);
    if (!Z()) goto CODE_26E3A8;
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Stz(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    goto CODE_26E3E3;
CODE_26E3A8:
    CmpM(0x0C);
    if (!Z()) goto CODE_26E3B7;
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
    Lda(Ram::BattleNorSpr_FacingDirection + x);
    Eor(0x03);
    Sta(Ram::BattleNorSpr_FacingDirection + x);
CODE_26E3B7:
    Phx();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E3C9;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Tax();
    Lda(kDATA_26E42C + x);
    goto CODE_26E3DF;
CODE_26E3C9:
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26E3D7;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Tax();
    Lda(kDATA_26E432 + x);
    goto CODE_26E3DF;
CODE_26E3D7:
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Tax();
    Lda(kDATA_26E427 + x);
CODE_26E3DF:
    Plx();
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26E3E3:
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (Z()) goto CODE_26E407;
    Phx();
    Lda(Ram::BattleNorSpr_TurningAroundStartingPoseIndex + x);
    Clc();
    AdcM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Tax();
    Ldy(0x18C8);
    Lda(kDATA_26E437 + x);
    Sta(OAMBuffer::Tile(0x5C) + y);
    Lda(OAMBuffer::Prop(0x5C) + y);
    Ora(kPropSecondNameTable);
    Sta(OAMBuffer::Prop(0x5C) + y);
    Plx();
CODE_26E407:
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) return;
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (!Z()) goto CODE_26E423;
    SMB3_BattleMode_CheckForNormalSpriteToNormalSpriteCollision_Main();
CODE_26E423:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
}

} // namespace Games::SMB3
