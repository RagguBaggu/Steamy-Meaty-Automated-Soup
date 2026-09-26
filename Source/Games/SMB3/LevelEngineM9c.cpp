// Battle Mode (M9 unit c), $26E44C-$26F677: register-level LevelEngine
// members, one per listing routine (see LevelEngine.h).
//
// The Battle sprites' shared services and three of their statuses: the
// Koopa turning round, a sprite landing on (or knocked by) the POW quake,
// the generic sprite drawing, the sprite-to-sprite and player-to-sprite
// collisions (the coin, the stomp, the kick, the power-ups and the cards,
// a player's death and the 5-coin win), BattleNorSprStatus02 (stunned),
// 03 (dead: falling off the stage into a coin) and 04 (a kicked Koopa
// shell), the POW block and its quake, the Boos and the unused fireballs
// (BattleNorSpr04-09, one routine), the bounce sprite a bumped block
// throws up with its tilemap stripes, the kick/stomp smoke, the round
// number / pause / "5 GAMES TO WIN" / "x WIN" text, the Koopa's spawn and
// its head, and SMB3_BattleMode_UpdateSpritePosition (the four entries
// that had no member; declared by M9c at the end of the .inc).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (bank $26 sits at its labels' names in
// this range, and so do the bank-$21 tables it reads). USA takes the
// `else` arm of every `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E)` (the `if`
// arm is PAL's 50 Hz speed compensation).
//
// None of these routines ends `PLA / PLA / RTS`. One routine they call
// does: CODE_26E204 (M9b's, the pipe check), which throws away its
// caller's return when a sprite walks into a pipe mouth, so
// SMB3_BattleMode_BattleNorSprStatus04_KickedShell_Main reads
// `CODE_26E204(); if (Unwound()) return;`.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21ED6D = 0x21ED6D;  // per Battle sprite ID: its OAM palette bits
constexpr uint32_t kDATA_21ED81 = 0x21ED81;  // per ID: its first tile's entry in DATA_21ED95
constexpr uint32_t kDATA_21ED95 = 0x21ED95;  // the Battle sprites' tiles (pairs: the two animation frames)
constexpr uint32_t kDATA_21EDB7 = 0x21EDB7;  // the kicked shell's four spin tiles
constexpr uint32_t kDATA_21EDCD = 0x21EDCD;  // a kicked enemy's X speed, left/right
constexpr uint32_t kDATA_21EDCF = 0x21EDCF;  // a stunned enemy's shake mask per (timer / 32)
constexpr uint32_t kDATA_21EDD5 = 0x21EDD5;  // a recovered enemy's X speed per speed band, right/left
constexpr uint32_t kDATA_21EDDD = 0x21EDDD;  // the POW quake's screen shake
constexpr uint32_t kDATA_21EDE1 = 0x21EDE1;  // the POW's tile per hit count
constexpr uint32_t kDATA_21EDE4 = 0x21EDE4;  // how far the POW has shrunk per hit count
constexpr uint32_t kDATA_21EDE7 = 0x21EDE7;  // the wave Boo's Y acceleration, down/up phase
constexpr uint32_t kDATA_21EDE9 = 0x21EDE9;  // and the Y speed each phase turns at
constexpr uint32_t kDATA_21EDEA = 0x21EDEA;  // per facing: the X a wave Boo gives up at
// Bank $26.
constexpr uint32_t kDATA_26E437 = 0x26E437;  // the Koopa's turning-round head tiles
constexpr uint32_t kDATA_26E8A4 = 0x26E8A4;  // a shell-knocked enemy's X speed (left/right; +2 for a Fighter Fly)
constexpr uint32_t kDATA_26F779 = 0x26F779;  // the kick smoke's frame lengths ($FF: done)
constexpr uint32_t kDATA_26F77E = 0x26F77E;  // its X/Y offset per frame
constexpr uint32_t kDATA_26F782 = 0x26F782;  // its tile per frame
constexpr uint32_t kDATA_26F786 = 0x26F786;  // its property per frame
constexpr uint32_t kDATA_26F78A = 0x26F78A;  // the four-piece smoke's frame lengths ($FF: done)
constexpr uint32_t kDATA_26F78F = 0x26F78F;  // its pieces' X offsets (4 per frame)
constexpr uint32_t kDATA_26F79F = 0x26F79F;  // and Y offsets
constexpr uint32_t kDATA_26F7AF = 0x26F7AF;  // its tile per frame
constexpr uint32_t kDATA_26F7B3 = 0x26F7B3;  // its property per frame
constexpr uint32_t kDATA_26F807 = 0x26F807;  // the round text's X-position list per animation frame (dw)
constexpr uint32_t kDATA_26F815 = 0x26F815;  // and its tile list (dw)
constexpr uint32_t kDATA_26F823 = 0x26F823;  // the round text's frame lengths
constexpr uint32_t kDATA_26F88E = 0x26F88E;  // the last round's ("FINAL"?) tile list per frame (dw)
constexpr uint32_t kDATA_26F89C = 0x26F89C;  // and its X-position list (dw)
constexpr uint32_t kDATA_26F8E6 = 0x26F8E6;  // the round number's tens digit X list (dw)
constexpr uint32_t kDATA_26F8F4 = 0x26F8F4;  // the round number's units digit X list (dw)
constexpr uint32_t kDATA_26F902 = 0x26F902;  // a digit's blank tile list, per frame (dw)
constexpr uint32_t kDATA_26F992 = 0x26F992;  // the "x WIN" text's tile list per frame (dw)
constexpr uint32_t kDATA_26FA72 = 0x26FA72;  // "5 GAMES TO WIN": its tile list per frame (dw)
constexpr uint32_t kDATA_26FA80 = 0x26FA80;  // its OAM end offset per frame (dw)
constexpr uint32_t kDATA_26FA8E = 0x26FA8E;  // its frame lengths
constexpr uint32_t kDATA_26FA95 = 0x26FA95;  // its X-position list per frame (dw)
// Bank-$26 lists whose 16-bit addresses the text routines load as pointers
// (`LDA.w #DATA_...`; read through `(dp)` with DB = $26).
constexpr uint16_t kDATA_26F82A = 0xF82A;  // the pause text's X positions
constexpr uint16_t kDATA_26F87A = 0xF87A;  // and tiles
constexpr uint16_t kDATA_26F8BA = 0xF8BA;  // the round digits' tiles, 4 bytes per digit
constexpr uint16_t kDATA_26F910 = 0xF910;  // "x WIN" row 1's X positions from frame 2
constexpr uint16_t kDATA_26F938 = 0xF938;  // the winner's name tiles for Luigi
constexpr uint16_t kDATA_26F94C = 0xF94C;  // "x WIN" row 2's X positions from frame 2
constexpr uint16_t kDATA_26F95C = 0xF95C;  // row 1's X positions, frames 0-1
constexpr uint16_t kDATA_26F966 = 0xF966;  // row 2's X positions, frames 0-1
constexpr uint16_t kDATA_26F96E = 0xF96E;  // row 2's tiles from frame 3

// OAM properties and tiles the routines write as literals.
constexpr uint8_t kBlueEnemyPalette = 0x0C;        // $00: a blue (angry/fast) enemy's palette bits
constexpr uint8_t kUpsideDownTileEntry = 0x1A;     // $01: the flipped Spiny/unused sprite's DATA_21ED95 entry
constexpr uint8_t kPropPriority2 = 0x20;           // the normal Battle sprite priority
constexpr uint8_t kPropPriority2YFlip = 0xA0;      // a flipped (stunned or dead) enemy
constexpr uint8_t kPropBehindPipe = 0x00;          // priority 0: drawn behind the pipes
constexpr uint8_t kPropYFlip = 0x80;
constexpr uint8_t kPropXFlip = 0x40;
constexpr uint8_t kPropXYFlip = 0xC0;
constexpr uint8_t kKoopaShellPalette = 0x04;       // Entry2's A for the Koopa's shell
constexpr uint8_t kKoopaShellTileEntry = 0x26;     // Entry2's X: its DATA_21ED95 entry
constexpr uint8_t kKoopaHeadTileBase = 0xDE;       // + the body tile's low nybble
constexpr uint8_t kBooPalette = 0x02;              // Entry2's A for a Boo (or fireball) fading
constexpr uint8_t kBooFadeTileEntry = 0x1E;        // $26EEA6: fading in/out
constexpr uint8_t kBooFlashTileEntry = 0x1C;       // flickering before it vanishes
constexpr uint8_t kPOWProp = 0x04;
constexpr uint8_t kPOWX = 0x78;
constexpr uint8_t kPOWY = 0x98;
constexpr uint8_t kBounceSpriteProp = 0x2C;
constexpr uint8_t kBounceSpriteTile = 0x80;
constexpr uint8_t kBumpedBlockMap16Tile = 0xC1;    // written back into $7E2000 as the bounce ends
constexpr uint8_t kBlockStripeTile[4] = {0x02, 0x03, 0x12, 0x13};  // CODE_26F002: the block's four tiles
constexpr uint8_t kBlockStripeHighByte = 0x18;     // their palette/priority byte
constexpr uint8_t kBlankStripeTile = 0xFF;         // CODE_26F013: the block's tiles blanked

// Shorthand for the struct addresses.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Ts(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }
constexpr uint32_t SLo(uint32_t i) { return StripeImageUploadTable::LowByte(i); }
constexpr uint32_t SHi(uint32_t i) { return StripeImageUploadTable::HighByte(i); }

} // namespace

// SMB3_BattleMode_MakeKoopaTurnAroundWhenLanding_Main ($26E44C; line 58487):
// a normal Koopa starts its turning-round animation.
void LevelEngine::SMB3_BattleMode_MakeKoopaTurnAroundWhenLanding_Main() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) return;
    Phb();
    Phk(0x26);
    Plb();
    LdaImm(0x0B);
    Sta(Ram::BattleNorSpr_TurningAroundStartingPoseIndex + x);
    IncM(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    Stz(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Stz(0x18CD + x);
    Plb();
}

// SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main ($26E470; line 58511).
void LevelEngine::SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main() {
    Lda(Ram::BattleNorSpr_YPosLo + x);
    And(0xF0);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Stz(Ram::BattleNorSpr_YSpeed + x);
    CODE_26E47B();
}

// CODE_26E47B ($26E47B; line 58517): the RTS above, which the POW check
// branches to.
void LevelEngine::CODE_26E47B() {}

// SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main ($26E47C; line
// 58523): a sprite standing on a block bumped from below ($C2) or on the
// ground during a POW quake flips over (normal <-> stunned; a kicked shell
// becomes stunned) and hops; a crab gets angry first; the items and cards
// ($0C+) just hop.
void LevelEngine::SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main() {
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) { CODE_26E47B(); return; }
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) { CODE_26E47B(); return; }
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (Z()) goto CODE_26E492;
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    if (Z()) { CODE_26E47B(); return; }
CODE_26E492:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (Z()) { CODE_26E47B(); return; }
    Cmp(Def::SpriteID_BattleNorSpr08_ReflectingBoo);
    if (Z()) { CODE_26E47B(); return; }
    Cmp(Def::SpriteID_BattleNorSpr09_FallingBoo);
    if (Z()) { CODE_26E47B(); return; }
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    Stz(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    Stz(0x18CD + x);
    Stz(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0C_MovingCard);
    if (C()) { CODE_26E550(); return; }
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E4E3;
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_26E4C9;
    Stz(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    CODE_26E500();
    return;
CODE_26E4C9:
    Lda(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    if (!Z()) { CODE_26E500(); return; }
    Ina();
    Sta(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    Pha();
    Lda(Ram::BattleNorSpr_XSpeed + x);
    CODE_26EC1A();
    Pla();
    Sta(Ram::BattleNorSpr_BlueEnemyFlag + x);
    CODE_26E54B();
    return;
CODE_26E4E3:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) { CODE_26E4F5(); return; }
    Lda(0x1A33);
    if (Z()) goto CODE_26E4F2;
    DecM(0x1A33);
CODE_26E4F2:
    Stz(0x1A34);
    CODE_26E4F5();
}

// CODE_26E4F5 ($26E4F5; line 58583): the flip itself -- a kicked shell (4)
// becomes stunned (2), otherwise status EOR 3 (1 <-> 2, CODE_26E500).
void LevelEngine::CODE_26E4F5() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) { CODE_26E500(); return; }
    LdaImm(0x02);
    // CODE_26E505, inside CODE_26E500's body, with A = 2: stored, and the
    // `CMP #$01 / BNE` sends it straight to CODE_26E54B.
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    CODE_26E54B();
}

// CODE_26E500 ($26E500; line 58590): status EOR 3; a sprite that comes back
// to normal (1) on a bumped block turns blue (or back), and gets its
// walking speed back (CODE_26DE1C) -- or a Koopa its turn.
void LevelEngine::CODE_26E500() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Eor(0x03);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) { CODE_26E54B(); return; }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (C()) goto CODE_26E524;
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (!Z()) goto CODE_26E538;
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    Eor(0x01);
    Sta(Ram::BattleNorSpr_BlueEnemyFlag + x);
    goto CODE_26E538;
CODE_26E524:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26E538;
    Lda(0x1A33);
    if (!Z()) goto CODE_26E538;
    Lda(Ram::BattleNorSpr_XSpeed + x);
    CODE_26EC1A();
    goto CODE_26E547;
CODE_26E538:
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Dey();
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    if (Z()) goto CODE_26E544;
    Iny();
    Iny();
    Iny();
CODE_26E544:
    CODE_26DE1C();
CODE_26E547:
    LdaImm(0x00);
    CODE_26E54D();
}

// CODE_26E54B ($26E54B; line 58632): the stun timer at $FF.
void LevelEngine::CODE_26E54B() {
    LdaImm(0xFF);
    CODE_26E54D();
}

// CODE_26E54D ($26E54D; line 58634).
void LevelEngine::CODE_26E54D() {
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    CODE_26E550();
}

// CODE_26E550 ($26E550; line 58636): on a bumped block, the sprite is
// knocked away from the bump (CODE_26DE1C with the side in Y; the
// mushrooms and a blue Fighter Fly use the faster set), and every case
// hops (Y speed $E0).
void LevelEngine::CODE_26E550() {
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (!Z()) goto CODE_26E586;
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0xC0);
    LdyImm(0x01);
    Asl();
    if (!C()) goto CODE_26E562;
    Dey();
CODE_26E562:
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (Z()) goto CODE_26E580;
    Cmp(Def::SpriteID_BattleNorSpr11_RedMysteryMushroom);
    if (Z()) goto CODE_26E580;
    Cmp(Def::SpriteID_BattleNorSpr12_GreenMysteryMushroom);
    if (Z()) goto CODE_26E580;
    Cmp(Def::SpriteID_BattleNorSpr03_FighterFly);
    if (!Z()) goto CODE_26E583;
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    if (Z()) goto CODE_26E583;
CODE_26E580:
    Iny();
    Iny();
    Iny();
CODE_26E583:
    CODE_26DE1C();
CODE_26E586:
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + x);
}

// SMB3_BattleMode_GenericSpriteGraphicsRt_Main ($26E58C; line 58678): the
// sprite's palette and first tile entry from its ID.
void LevelEngine::SMB3_BattleMode_GenericSpriteGraphicsRt_Main() {
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Ldx(kDATA_21ED81 + y);
    Lda(kDATA_21ED6D + y);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
}

// SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2 ($26E595; line 58683): A =
// the palette bits, X = the DATA_21ED95 entry; nothing is drawn below the
// screen (Y page 1, from $E0).
void LevelEngine::SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2() {
    Sta(0x00);
    Stx(0x01);
    Ldx(0x190E);
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (Z()) { CODE_26E5A9(); return; }
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (C()) { CODE_26E5A9(); return; }
}

// CODE_26E5A9 ($26E5A9; line 58694): the 16x16 tile in OAM slot $5C +
// $18C8/4 (and slot $5D, 256 pixels left, when it wraps off the left edge):
// blue palette, flipped (Y) when stunned or dead, priority 0 inside a pipe,
// the crab's two frames flipping X, the Koopa's head on top.
void LevelEngine::CODE_26E5A9() {
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Cpy(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (C()) goto CODE_26E5B9;
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    if (Z()) goto CODE_26E5B9;
    LdaImm(kBlueEnemyPalette);
    Sta(0x00);
CODE_26E5B9:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Sta(0x03);
    LdyImm(kPropPriority2);
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!C()) goto CODE_26E5EF;
    Cmp(0x04);
    if (Z()) goto CODE_26E5EF;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr03_FighterFly);
    if (Z()) goto CODE_26E5EF;
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26E5E1;
    Lda(0x1A34);
    if (Z()) goto CODE_26E5EF;
    IncM(0x03);
    IncM(0x03);
    goto CODE_26E5EF;
CODE_26E5E1:
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (C()) goto CODE_26E5ED;
    IncM(0x03);
    IncM(0x03);
    LdaImm(kUpsideDownTileEntry);
    Sta(0x01);
CODE_26E5ED:
    LdyImm(kPropPriority2YFlip);
CODE_26E5EF:
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26E5FC;
    DecM(0x03);
    DecM(0x03);
    DecM(0x03);
    LdyImm(kPropBehindPipe);
CODE_26E5FC:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (Z()) goto CODE_26E612;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr00_Spiny);
    if (Z()) goto CODE_26E612;
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (Z()) goto CODE_26E612;
    Tya();
    Ora(kPropYFlip);
    Tay();
CODE_26E612:
    Sty(0x02);
    Ldy(0x18C8);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    AdcM(0x199B);
    Sta(Xd(0x5C) + y);
    Stz(0x199B);
    Lda(0x03);
    Sta(Yd(0x5C) + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E642;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdyImm(0x00);
    And(0x08);
    if (Z()) goto CODE_26E63B;
    LdyImm(kPropXFlip);
CODE_26E63B:
    Tya();
    Ldy(0x18C8);
    CODE_26E64C();
    return;
CODE_26E642:
    Lda(Ram::BattleNorSpr_FacingDirection + x);
    Lsr();
    LdaImm(0x00);
    if (!C()) { CODE_26E64C(); return; }
    LdaImm(kPropXFlip);
    CODE_26E64C();
}

// CODE_26E64C ($26E64C; line 58779): A = the X flip; the property, then the
// tile.
void LevelEngine::CODE_26E64C() {
    OraM(0x00);
    OraM(0x02);
    Sta(Pr(0x5C) + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E669;
    Lda(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    Ldx(0x01);
    And(0x01);
    if (!Z()) goto CODE_26E67A;
    goto CODE_26E67B;  // BEQ: always taken
CODE_26E665:
    LdaImm(0x00);
    goto CODE_26E674;
CODE_26E669:
    Cmp(Def::SpriteID_BattleNorSpr0F_KickedBlock);
    if (Z()) goto CODE_26E665;
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (Z()) goto CODE_26E680;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E674:
    Ldx(0x01);
    And(0x08);
    if (Z()) goto CODE_26E67B;
CODE_26E67A:
    Inx();
CODE_26E67B:
    Lda(kDATA_21ED95 + x);
    goto CODE_26E682;
CODE_26E680:
    // The killed-enemy coin's "tile entry" ($01) is its tile itself.
    Lda(0x01);
CODE_26E682:
    Sta(Tl(0x5C) + y);
    Lda(Xd(0x5C) + y);
    Cmp(0xF1);
    if (!C()) goto CODE_26E6AF;
    Lda(Xd(0x5C) + y);
    Sta(Xd(0x5D) + y);
    Lda(Yd(0x5C) + y);
    Sta(Yd(0x5D) + y);
    Lda(Tl(0x5C) + y);
    Sta(Tl(0x5D) + y);
    Lda(Pr(0x5C) + y);
    Sta(Pr(0x5D) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x03);
    Sta(Ts(0x5D) + y);
    goto CODE_26E6B3;
CODE_26E6AF:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_26E6B3:
    LdaImm(0x02);
    Sta(Ts(0x5C) + y);
    CODE_26E6B8();
}

// CODE_26E6B8 ($26E6B8; line 58843): the Koopa's head. Retail quirk: the
// sprite-to-sprite pass branches here too (CODE_26E6DE, a Boo or an empty
// slot as the other sprite), so a Koopa's head is redrawn from whatever
// $18C8 holds then.
void LevelEngine::CODE_26E6B8() {
    Ldx(0x190E);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) return;
    SMB3_BattleMode_DrawKoopasHead_Main();
}

// SMB3_BattleMode_CheckForNormalSpriteToNormalSpriteCollision_Main ($26E6C6;
// line 58855): every other frame (by slot), the sprite against each lower
// slot.
void LevelEngine::SMB3_BattleMode_CheckForNormalSpriteToNormalSpriteCollision_Main() {
    Cpx(0x00);
    if (Z()) return;
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) return;
    Txa();
    Tay();
    Dey();
    Sty(0x0F);
CODE_26E6D6:
    CODE_26E6DE();
    DecM(0x0F);
    if (!N()) goto CODE_26E6D6;
}

// CODE_26E6DE ($26E6DE; line 58875): one pair (X = this sprite, $0F = the
// other). Two walking enemies meeting on the ground both turn (a Koopa,
// Spiny or crab through its turning animation, CODE_26E798); a kicked
// shell knocks the other one over (CODE_26E7D7).
void LevelEngine::CODE_26E6DE() {
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_SpriteID + y);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (Z()) { CODE_26E6B8(); return; }
    Cmp(Def::SpriteID_BattleNorSpr08_ReflectingBoo);
    if (Z()) { CODE_26E6B8(); return; }
    Lda(Ram::BattleNorSpr_CurrentStatus + y);
    if (Z()) { CODE_26E6B8(); return; }
    Cmp(0x03);
    if (Z()) goto CODE_26E6FC;
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    OraM(Ram::BattleNorSpr_InsidePipeTimer + y);
    if (Z()) goto CODE_26E6FF;
CODE_26E6FC:
    CODE_26E794();
    return;
CODE_26E6FF:
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    OraM(Ram::BattleNorSpr_IsTurningAroundFlag + y);
    if (!Z()) goto CODE_26E6FC;
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    if (Z()) goto CODE_26E711;
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    if (!Z()) goto CODE_26E6FC;
CODE_26E711:
    Ldx(0x0F);
    LdyImm(0x04);
    SMB3_BattleMode_GetSpriteClipping_Main();
    Ldx(0x190E);
    LdyImm(0x00);
    SMB3_BattleMode_GetSpriteClipping_Main();
    SMB3_BattleMode_CheckForContact_Main();
    if (!C()) { CODE_26E794(); return; }
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) goto CODE_26E72F;
    CODE_26E7D7();
    return;
CODE_26E72F:
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    AndM(Ram::BattleNorSpr_TileCollisionFlags + y);
    And(0x04);
    if (Z()) { CODE_26E794(); return; }
    Lda(0x18CD + x);
    if (!Z()) goto CODE_26E764;
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) goto CODE_26E755;
    LdaImm(0x10);
    Sta(0x18CD + x);
    Lsr();
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26E755:
    Lda(Ram::BattleNorSpr_XPosLo + x);
    CmpM(Ram::BattleNorSpr_XPosLo + y);
    Ror();
    EorM(Ram::BattleNorSpr_XSpeed + x);
    if (N()) goto CODE_26E764;
    CODE_26E798();
CODE_26E764:
    Lda(0x18CD + y);
    if (!Z()) { CODE_26E794(); return; }
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    Lda(Ram::BattleNorSpr_CurrentStatus + y);
    Cmp(0x01);
    if (!Z()) goto CODE_26E77E;
    LdaImm(0x10);
    Sta(0x18CD + y);
    Lsr();
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + y);
CODE_26E77E:
    Lda(Ram::BattleNorSpr_XPosLo + y);
    CmpM(Ram::BattleNorSpr_XPosLo + x);
    Ror();
    EorM(Ram::BattleNorSpr_XSpeed + y);
    if (N()) goto CODE_26E78F;
    Ldx(0x0F);
    CODE_26E798();
CODE_26E78F:
    Ldy(0x0F);
    Ldx(0x190E);
    CODE_26E794();
}

// CODE_26E794 ($26E794; line 58961).
void LevelEngine::CODE_26E794() {
    Ldx(0x190E);
}

// CODE_26E798 ($26E798; line 58965): sprite X turns round -- a normal
// Spiny, Koopa or crab through its turning animation (pose index 0, $0B, 5),
// anything else just reverses.
void LevelEngine::CODE_26E798() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) { SMB3_BattleMode_FlipSpriteXSpeed_Main(); return; }
    Phb();
    Phk(0x26);
    Plb();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr00_Spiny);
    if (Z()) goto CODE_26E7B5;
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (Z()) goto CODE_26E7B9;
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E7D3;
    // `LDA #!Define_SMB3_SpriteID_BattleNorSpr05_WallBouncingFireball`: the
    // crab's pose index, 5.
    LdaImm(0x05);
    goto CODE_26E7BB;
CODE_26E7B5:
    LdaImm(0x00);
    goto CODE_26E7BB;
CODE_26E7B9:
    LdaImm(0x0B);
CODE_26E7BB:
    Sta(Ram::BattleNorSpr_TurningAroundStartingPoseIndex + x);
    IncM(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    Stz(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Stz(0x18CD + x);
    Plb();
    return;
CODE_26E7D3:
    Plb();
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
}

// CODE_26E7D7 ($26E7D7; line 59005): a kicked shell hits sprite $0F: a
// normal one hops (and gets its collision off), a stunned one is knocked
// back to normal and away, with the kick smoke either way.
void LevelEngine::CODE_26E7D7() {
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_SpriteID + y);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (C()) { CODE_26E794(); return; }
    Lda(Ram::BattleNorSpr_CurrentStatus + y);
    Cmp(0x02);
    if (Z()) goto CODE_26E814;
    Cmp(0x01);
    if (!Z()) { CODE_26E794(); return; }
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    if (Z()) goto CODE_26E7F3;
    CODE_26E794();
    return;
CODE_26E7F3:
    CODE_26F0AA();
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + y);
    Lda(Ram::BattleNorSpr_SpriteID + y);
    Cmp(Def::SpriteID_BattleNorSpr03_FighterFly);
    if (!Z()) goto CODE_26E80C;
    LdaImm(0xF0);
    Sta(Ram::BattleNorSpr_YSpeed + y);
CODE_26E80C:
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    CODE_26E794();
    return;
CODE_26E814:
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    if (Z()) goto CODE_26E81C;
    CODE_26E794();
    return;
CODE_26E81C:
    CODE_26F0AA();
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::BattleNorSpr_XSpeed + y);
    Pha();
    Lda(Ram::BattleNorSpr_StoredXSpeed + y);
    if (!Z()) goto CODE_26E846;
    Phx();
    Tyx();
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Dey();
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    if (Z()) goto CODE_26E83B;
    Iny();
    Iny();
    Iny();
CODE_26E83B:
    CODE_26DE1C();
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    Txy();
    Plx();
CODE_26E846:
    Pla();
    Sta(Ram::BattleNorSpr_XSpeed + y);
    Phy();
    Lda(Ram::BattleNorSpr_XSpeed + x);
    LdyImm(0x00);
    Cmp(0x00);
    if (N()) goto CODE_26E855;
    Iny();
CODE_26E855:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr03_FighterFly);
    if (!Z()) goto CODE_26E85E;
    Iny();
    Iny();
CODE_26E85E:
    Phx();
    Tyx();
    Lda(kDATA_26E8A4 + x);
    Plx();
    Ply();
    Sta(Ram::BattleNorSpr_XSpeed + y);
    // Retail: the shell's own stored X speed (+6 < $0D) decides its own
    // blue flag, a crab's toggling.
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    Clc();
    Adc(0x06);
    Cmp(0x0D);
    if (!C()) goto CODE_26E885;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_26E881;
    Lda(Ram::BattleNorSpr_BlueEnemyFlag + x);
    Eor(0x01);
    goto CODE_26E887;
CODE_26E881:
    LdaImm(0x01);
    goto CODE_26E887;
CODE_26E885:
    LdaImm(0x00);
CODE_26E887:
    Sta(Ram::BattleNorSpr_BlueEnemyFlag + x);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + y);
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + y);
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + y);
    IncM(0x19BC);
    CODE_26E794();
}

// SMB3_BattleMode_FlipSpriteXSpeed_Main ($26E8A8; line 59143).
void LevelEngine::SMB3_BattleMode_FlipSpriteXSpeed_Main() {
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Eor(0xFF);
    Ina();
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_26E8B2 ($26E8B2; line 59153): Y = 1 if player Y is left of the
// sprite. Retail: `SBC` with whatever carry the caller left.
void LevelEngine::CODE_26E8B2() {
    Lda(Ram::BattleMode_MariosXPosLo + y);
    LdyImm(0x00);
    SbcM(Ram::BattleNorSpr_XPosLo + x);
    if (!N()) return;
    Iny();
}

// SMB3_BattleMode_GetSpriteClipping_Main ($26E8BE; line 59165): the hitbox
// at $00-$03 + Y (Y, X, height, width); the coins are narrower, the Koopa
// taller.
void LevelEngine::SMB3_BattleMode_GetSpriteClipping_Main() {
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (Z()) goto CODE_26E8F6;
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0000 + y);
    LdaImm(0x06);
    Sta(0x0002 + y);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0001 + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (Z()) goto CODE_26E8E7;
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (!Z()) goto CODE_26E8F0;
CODE_26E8E7:
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(0x0001 + y);
CODE_26E8F0:
    LdaImm(0x06);
    Sta(0x0003 + y);
    CODE_26E8F5();
    return;
CODE_26E8F6:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Clc();
    Adc(0x06);
    Sta(0x0000 + y);
    LdaImm(0x08);
    Sta(0x0002 + y);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0001 + y);
    LdaImm(0x08);
    Sta(0x0003 + y);
}

// CODE_26E8F5 ($26E8F5; line 59193): the RTS the player check branches to.
void LevelEngine::CODE_26E8F5() {}

// SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main ($26E913; line
// 59214): while both players are playing (state 1 or 3), every other frame
// by slot, the sprite against Luigi then Mario.
void LevelEngine::SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main() {
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x03);
    if (Z()) goto CODE_26E91E;
    Cmp(0x01);
    if (!Z()) { CODE_26E8F5(); return; }
CODE_26E91E:
    Lda(Ram::BattleMode_LuigisState);
    Cmp(0x03);
    if (Z()) goto CODE_26E929;
    Cmp(0x01);
    if (!Z()) { CODE_26E8F5(); return; }
CODE_26E929:
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) { CODE_26E8F5(); return; }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr09_FallingBoo);
    if (Z()) goto CODE_26E93C;
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) { CODE_26E8F5(); return; }
CODE_26E93C:
    LdaImm(0x01);
    Sta(0x0F);
    CODE_26E940();
}

// CODE_26E940 ($26E940; line 59241): player $0F against the sprite: a coin
// collected (the 5-coin win), an item or card (CODE_26EB52), a normal enemy
// hurting (CODE_26E9E0; a Koopa can be stomped, CODE_26EB12), a stunned one
// kicked (CODE_26EA7E).
void LevelEngine::CODE_26E940() {
    Ldx(0x0F);
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x01);
    if (!Z()) goto CODE_26E94E;
    Lda(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    if (Z()) goto CODE_26E951;
CODE_26E94E:
    CODE_26EA73();
    return;
CODE_26E951:
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (!Z()) goto CODE_26E94E;
    LdyImm(0x04);
    SMB3_BattleMode_GetPlayerClipping_Main();
    LdyImm(0x00);
    Ldx(0x190E);
    SMB3_BattleMode_GetSpriteClipping_Main();
    SMB3_BattleMode_CheckForContact_Main();
    Ldy(0x0F);
    if (!C()) goto CODE_26E94E;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    if (Z()) goto CODE_26E97F;
    Cmp(Def::SpriteID_BattleNorSpr0C_MovingCard);
    if (!C()) goto CODE_26E978;
    CODE_26EB52();
    return;
CODE_26E978:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (!Z()) goto CODE_26E9CC;
CODE_26E97F:
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x0F);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Lda(Ram::BattleMode_MariosCoinCount + y);
    Ina();
    Sta(Ram::BattleMode_MariosCoinCount + y);
    Lda(Ram::BattleMode_MariosCoinCount);
    Cmp(0x05);
    if (C()) goto CODE_26E99E;
    Lda(Ram::BattleMode_LuigisCoinCount);
    Cmp(0x05);
    if (!C()) goto CODE_26E9C8;
CODE_26E99E:
    LdyImm(0x0B);
    LdaImm(0xFF);
CODE_26E9A2:
    Sta(0x18CD + y);
    Dey();
    if (!N()) goto CODE_26E9A2;
    LdyImm(0x01);
    Lda(Ram::BattleMode_MariosCoinCount);
    CmpM(Ram::BattleMode_LuigisCoinCount);
    if (!C()) goto CODE_26E9B3;
    Iny();
CODE_26E9B3:
    Sty(0x078C);
    LdaImm(Def::LevelMusic_Victory);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0xC0);
    Sta(Ram::BattleMode_PlayerHasWonTimer);
    LdaImm(0x04);
    Sta(Ram::BattleMode_WinnerTextAnimationTimer);
    Stz(Ram::BattleMode_WinnerTextAnimationIndex);
CODE_26E9C8:
    CODE_26CB77();
    return;
CODE_26E9CC:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (Z()) goto CODE_26E9D6;
    CODE_26EA7E();
    return;
CODE_26E9D6:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) { CODE_26E9E0(); return; }
    CODE_26EB12();
}

// CODE_26E9E0 ($26E9E0; line 59332): a normal enemy touches player Y: a big
// player shrinks (everything freezes $2F frames through $18CD), a small one
// dies and the other player wins the round ($078C: 1 Mario, 2 Luigi).
void LevelEngine::CODE_26E9E0() {
    Lda(Ram::BattleMode_MariosHurtTimer + y);
    if (Z()) goto CODE_26E9E8;
    CODE_26EA73();
    return;
CODE_26E9E8:
    Ldy(0x0F);
    Lda(Ram::BattleMode_MariosPowerUp + y);
    if (Z()) goto CODE_26EA0E;
    Lda(Ram::BattleMode_MariosHurtAnimationTimer + y);
    OraM(Ram::BattleMode_MariosHurtTimer + y);
    if (!Z()) goto CODE_26EA6F;
    Sta(Ram::BattleMode_MariosNewPowerUpState + y);
    LdaImm(Def::Define_SMAS_Sound0060_IntoPipe);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x2F);
    Sta(Ram::BattleMode_MariosHurtAnimationTimer + y);
    LdyImm(0x0B);
CODE_26EA06:
    Sta(0x18CD + y);
    Dey();
    if (!N()) goto CODE_26EA06;
    goto CODE_26EA6F;
CODE_26EA0E:
    Lda(Ram::BattleMode_MariosHurtTimer + y);
    if (!Z()) goto CODE_26EA6F;
    LdyImm(0x0B);
    Dea();
CODE_26EA16:
    Sta(0x18CD + y);
    Dey();
    if (!N()) goto CODE_26EA16;
    Lda(0x0F);
    Eor(0x01);
    Tay();
    LdaImm(0xFF);
    Sta(Ram::BattleMode_PlayerHasWonTimer);
    LdaImm(0x04);
    Sta(Ram::BattleMode_WinnerTextAnimationTimer);
    Stz(Ram::BattleMode_WinnerTextAnimationIndex);
    Ldy(0x0F);
    LdaImm(0x02);
    Sta(0x078C);
    Cpy(0x01);
    if (Z()) goto CODE_26EA3E;
    LdaImm(0x01);
    Sta(0x078C);
CODE_26EA3E:
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (!Z()) goto CODE_26EA48;
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26EA48:
    LdaImm(0x20);
    Sta(Ram::BattleMode_MariosDeathFreezeTimer + y);
    LdaImm(Def::LevelMusic_Victory);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x02);
    Sta(Ram::BattleMode_MariosState + y);
    LdaImm(0xD0);
    Sta(Ram::BattleMode_MariosYSpeed + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (Z()) goto CODE_26EA6F;
    Cmp(Def::SpriteID_BattleNorSpr08_ReflectingBoo);
    if (Z()) goto CODE_26EA6F;
    CODE_26E8B2();
    Iny();
    Tya();
    Sta(Ram::BattleNorSpr_FacingDirection + x);
CODE_26EA6F:
    Ldx(0x190E);
}

// CODE_26EA73 ($26EA73; line 59411): the next player, or done.
void LevelEngine::CODE_26EA73() {
    DecM(0x0F);
    if (N()) goto CODE_26EA7A;
    CODE_26E940();
    return;
CODE_26EA7A:
    Ldx(0x190E);
}

// CODE_26EA7E ($26EA7E; line 59420): player Y touches a stunned enemy and
// kicks it (status 3, dead) away, with his kick pose. Retail: the pose goes
// to $8D + the *sprite* slot (X = $190E), and the power-up read that picks
// it is $19AB + the sprite slot too -- the listing's X, not the player's Y.
void LevelEngine::CODE_26EA7E() {
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26EA88;
    CODE_26EACC();
    return;
CODE_26EA88:
    Lda(Ram::BattleMode_MariosHurtTimer + y);
    if (!Z()) { CODE_26EA73(); return; }
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::BattleMode_MariosXSpeed + y);
    LdyImm(0x00);
    Cmp(0x00);
    if (N()) goto CODE_26EA9C;
    Iny();
CODE_26EA9C:
    Lda(kDATA_21EDCD + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Ldy(0x0F);
    LdaImm(0x03);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(0x0C);
    Sta(Ram::BattleMode_MariosKickAnimationTimer + y);
    CODE_26F0B6();
    IncM(0x19BC);
    Ldx(0x190E);
    Ldy(0x0F);
    LdaImm(0x80);
    Sta(Ram::BattleMode_MariosPose + x);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) return;
    LdaImm(0x30);
    Sta(Ram::BattleMode_MariosPose + x);
}

// CODE_26EACC ($26EACC; line 59463): the Koopa: a stunned one is kicked as a
// shell (status 4) away from player Y; its own kicker can't be hit by it
// while $18E9 runs; a normal one is stomped on (CODE_26EB12).
void LevelEngine::CODE_26EACC() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) goto CODE_26EAE2;
    CpyM(0x1A2E);
    if (!Z()) goto CODE_26EAE0;
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26EAE0;
    CODE_26EA73();
    return;
CODE_26EAE0:
    CODE_26EB12();
    return;
CODE_26EAE2:
    CODE_26F0B6();
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x04);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_FacingDirection + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Sty(0x1A2E);
    Lda(Ram::BattleMode_MariosXPosLo + y);
    CmpM(Ram::BattleNorSpr_XPosLo + x);
    if (N()) goto CODE_26EB0C;
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    IncM(Ram::BattleNorSpr_FacingDirection + x);
CODE_26EB0C:
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
}

// CODE_26EB12 ($26EB12; line 59506): the Koopa stomped from above (player Y
// falling, feet above its top + $14): the player bounces and the Koopa
// flips (CODE_26E4F5); otherwise it hurts him.
void LevelEngine::CODE_26EB12() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) goto CODE_26EB1E;
    LdaImm(0x80);
    Sta(0x1A34);
CODE_26EB1E:
    Lda(Ram::BattleMode_MariosYPosLo + y);
    Clc();
    Adc(0x14);
    CmpM(Ram::BattleNorSpr_YPosLo + x);
    if (!C()) goto CODE_26EB2C;
CODE_26EB29:
    CODE_26E9E0();
    return;
CODE_26EB2C:
    Lda(Ram::BattleMode_MariosYSpeed + y);
    if (N()) goto CODE_26EB29;
    LdaImm(0xC0);
    Sta(Ram::BattleMode_MariosYSpeed + y);
    CODE_26F0B6();
    CODE_26E4F5();
    LdaImm(0x10);
    Sta(0x1A3E);
    Stz(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    Lda(0x1A33);
    if (Z()) return;
    DecM(0x1A33);
}

// CODE_26EB52 ($26EB52; line 59543): an item or card touched (once its
// $18E9 delay is over): the mushroom grows a small player (a big one just
// gets a sound), the red mystery mushroom freezes the other player ($19C0),
// the green one and the cards go into the player's card slots.
void LevelEngine::CODE_26EB52() {
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26EB5A;
    CODE_26EBDC();
    return;
CODE_26EB5A:
    CODE_26ED2A();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr10_Mushroom);
    if (Z()) goto CODE_26EB77;
    Cmp(Def::SpriteID_BattleNorSpr11_RedMysteryMushroom);
    if (Z()) goto CODE_26EB6B;
    CODE_26EBB3();
    return;
CODE_26EB6B:
    LdaImm(0x14);
    Sta(0x19C0);
    LdaImm(Def::Define_SMAS_Sound0063_GrabMysteryMushroom);
    Sta(Ram::Global_SoundCh3);
    CODE_26EB99();
    return;
CODE_26EB77:
    Lda(Ram::BattleMode_MariosPowerUp + y);
    if (Z()) goto CODE_26EB83;
    LdaImm(Def::Define_SMAS_Sound0060_YoshiSpit);
    Sta(Ram::Global_SoundCh1);
    CODE_26EB99();
    return;
CODE_26EB83:
    Ina();
    Sta(Ram::BattleMode_MariosNewPowerUpState + y);
    LdaImm(Def::Define_SMAS_Sound0060_GetPowerup);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x2F);
    Sta(Ram::BattleMode_MariosHurtAnimationTimer + y);
    LdyImm(0x0B);
CODE_26EB93:
    Sta(0x18CD + y);
    Dey();
    if (!N()) goto CODE_26EB93;
    CODE_26EB99();
}

// CODE_26EB99 ($26EB99; line 59583): an item gone: mushrooms may spawn
// again, and a pending one (CODE_26CCCD, slot X / 8) is started.
void LevelEngine::CODE_26EB99() {
    Stz(Ram::BattleMode_PreventMushroomSpawns);
    Stz(0x1A32);
    DecM(0x19BB);
    Lda(0x19BD);
    if (Z()) return;
    Txa();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Stz(0x19BD);
    CODE_26CCCD();
}

// CODE_26EBB3 ($26EBB3; line 59600): a card (or the green mystery mushroom)
// pushed into player $0F's card slots (ID - $0B).
void LevelEngine::CODE_26EBB3() {
    Ldy(0x0F);
    LdaImm(0x40);
    Sta(0x1989 + y);
    LdyImm(0x00);
    Lda(0x0F);
    if (Z()) goto CODE_26EBC2;
    LdyImm(static_cast<uint16_t>(IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0)));
CODE_26EBC2:
    Lda(IndividualPlayerData::CardSlots(0) + 1 + y);
    Sta(IndividualPlayerData::CardSlots(0) + 2 + y);
    Lda(IndividualPlayerData::CardSlots(0) + y);
    Sta(IndividualPlayerData::CardSlots(0) + 1 + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_BattleNorSpr0C_MovingCard - 0x01);
    Sta(IndividualPlayerData::CardSlots(0) + y);
    LdaImm(Def::Define_SMAS_Sound0060_MidwayPoint);
    Sta(Ram::Global_SoundCh1);
    CODE_26EBDC();
}

// CODE_26EBDC ($26EBDC; line 59619): RTS.
void LevelEngine::CODE_26EBDC() {}

// SMB3_BattleMode_BattleNorSprStatus02_Stunned_Main ($26EBDD; line 59625):
// on its back until $18E9 runs out (shaking over its last $60 frames),
// then back to normal and walking (CODE_26EC1A picks the new speed and
// makes it blue).
void LevelEngine::SMB3_BattleMode_BattleNorSprStatus02_Stunned_Main() {
    Tyx();
    Lda(0x18CD + x);
    if (Z()) goto CODE_26EBE6;
    CODE_26EC9B();
    return;
CODE_26EBE6:
    Stz(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (!Z()) { CODE_26EC58(); return; }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (Z()) goto CODE_26EBFA;
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
    goto CODE_26EC0D;
CODE_26EBFA:
    LdaImm(kKoopaShellPalette);
    LdxImm(kKoopaShellTileEntry);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
    Ldy(0x18C8);
    Lda(Pr(0x5C) + y);
    OraM(0x1A34);
    Sta(Pr(0x5C) + y);
CODE_26EC0D:
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    Pha();
    Stz(Ram::BattleNorSpr_StoredXSpeed + x);
    Pla();
    CODE_26EC1A();
}

// CODE_26EC1A ($26EC1A; line 59657): A = an X speed; the new speed from its
// magnitude band (under $0A, under $0C, faster) and its sign; the first
// Koopa in a while ($1A33) goes fastest. The enemies (not the Boos) turn
// blue.
void LevelEngine::CODE_26EC1A() {
    Php();
    if (!N()) goto CODE_26EC20;
    Eor(0xFF);
    Ina();
CODE_26EC20:
    LdyImm(0x00);
    Cmp(0x0A);
    if (!C()) goto CODE_26EC28;
    Iny();
    Iny();
CODE_26EC28:
    Cmp(0x0C);
    if (!C()) goto CODE_26EC2E;
    Iny();
    Iny();
CODE_26EC2E:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (!Z()) goto CODE_26EC41;
    Lda(0x1A33);
    if (!Z()) goto CODE_26EC41;
    LdaImm(0x04);
    Sta(0x1A33);
    LdyImm(0x06);
CODE_26EC41:
    Plp();
    if (!N()) goto CODE_26EC45;
    Iny();
CODE_26EC45:
    Lda(kDATA_21EDD5 + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (C()) return;
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_BlueEnemyFlag + x);
}

// CODE_26EC58 ($26EC58; line 59697): still stunned: the timer (every other
// frame), the shake, the level and the POW, the fall.
void LevelEngine::CODE_26EC58() {
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    if (Z()) goto CODE_26EC60;
    DecM(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
CODE_26EC60:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_26EC69;
    DecM(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26EC69:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Cmp(0x60);
    if (C()) goto CODE_26EC85;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21EDCF + y);
    if (Z()) goto CODE_26EC85;
    IncM(0x199B);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_26EC85:
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_26EC98;
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    Stz(Ram::BattleNorSpr_XSpeed + x);
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
CODE_26EC98:
    CODE_26ECC7();
    CODE_26EC9B();
}

// CODE_26EC9B ($26EC9B; line 59732): the drawing and the collisions -- the
// shared pass (CODE_26E35F) for everything but the Koopa, whose shell is
// drawn here; $1A3E holds off the player check after a stomp.
void LevelEngine::CODE_26EC9B() {
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0A_Koopa);
    if (Z()) goto CODE_26ECA5;
    CODE_26E35F();
    return;
CODE_26ECA5:
    LdaImm(kKoopaShellPalette);
    LdxImm(kKoopaShellTileEntry);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
    Ldy(0x18C8);
    Lda(Pr(0x5C) + y);
    OraM(0x1A34);
    Sta(Pr(0x5C) + y);
    SMB3_BattleMode_CheckForNormalSpriteToNormalSpriteCollision_Main();
    Lda(0x1A3E);
    if (Z()) goto CODE_26ECC4;
    DecM(0x1A3E);
    return;
CODE_26ECC4:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
}

// CODE_26ECC7 ($26ECC7; line 59755): move, and gravity (+2 up to $40).
void LevelEngine::CODE_26ECC7() {
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26ECD6;
    Cmp(0x40);
    if (C()) return;
CODE_26ECD6:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
}

// SMB3_BattleMode_BattleNorSprStatus03_Dead_Main ($26ECDD; line 59782): a
// kicked enemy falls off the screen, then comes back out of a pipe as a
// coin (ID $13) and a new enemy is queued (CODE_26DDCB).
void LevelEngine::SMB3_BattleMode_BattleNorSprStatus03_Dead_Main() {
    Tyx();
    Lda(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    if (!Z()) goto CODE_26ECE8;
    Lda(0x18CD + x);
    if (!Z()) { CODE_26ED4A(); return; }
CODE_26ECE8:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) { CODE_26ED2E(); return; }
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) { CODE_26ED2E(); return; }
    Stz(Ram::BattleNorSpr_CurrentStatus + x);
    Lda(0x1A31);
    Pha();
    CODE_26DDCB();
    Pla();
    Sta(0x1A31);
    DecM(0x18CA);
    LdaImm(0x0A);
    Pha();
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_26ED11;
    Pla();
    LdaImm(0xF6);
    Pha();
CODE_26ED11:
    Pla();
    Sta(Ram::BattleNorSpr_XSpeed + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(Def::SpriteID_BattleNorSpr13_EnemyKilledCoin);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(Ram::Global_SoundCh1);
    if (!Z()) return;
    LdaImm(Def::Define_SMAS_Sound0060_DoubleYoshiCoinSound);
    Sta(Ram::Global_SoundCh1);
}

// CODE_26ED2A ($26ED2A; line 59832): the slot freed.
void LevelEngine::CODE_26ED2A() {
    Stz(Ram::BattleNorSpr_CurrentStatus + x);
}

// CODE_26ED2E ($26ED2E; line 59836): falling: gravity +3 every other frame
// (+2 otherwise), and the X speed dies down by 1 every other frame.
void LevelEngine::CODE_26ED2E() {
    CODE_26ECC7();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) { CODE_26ED4A(); return; }
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (Z()) { CODE_26ED4A(); return; }
    if (N()) goto CODE_26ED47;
    DecM(Ram::BattleNorSpr_XSpeed + x);
    DecM(Ram::BattleNorSpr_XSpeed + x);
CODE_26ED47:
    IncM(Ram::BattleNorSpr_XSpeed + x);
    CODE_26ED4A();
}

// CODE_26ED4A ($26ED4A; line 59873).
void LevelEngine::CODE_26ED4A() {
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
}

// SMB3_BattleMode_ProcessPOWBlock_Main ($26ED4D; line 59879): the quake's
// shake ($0216), and the POW itself until its third hit (then, once $1A37
// is $F0, CODE_26CCE1 picks where the next one appears).
void LevelEngine::SMB3_BattleMode_ProcessPOWBlock_Main() {
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    Sta(0x00);
    if (Z()) goto CODE_26ED61;
    DecM(Ram::BattleMode_POWBlockQuakeTimer);
    Lsr();
    And(0x03);
    Tay();
    Lda(kDATA_21EDDD + y);
    Sta(0x0216);
CODE_26ED61:
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Cmp(0x03);
    if (!C()) goto CODE_26ED7D;
    Lda(0x1A37);
    Cmp(0xF0);
    if (!Z()) return;
    CODE_26CCE1();
    Lda(0x01);
    Sta(0x1A36);
    Lda(0x02);
    Sta(0x1A37);
    return;
CODE_26ED7D:
    LdaImm(kPOWY);
    Sec();
    SbcM(0x0216);
    Sta(Yd(0x00));
    LdaImm(kPOWX);
    Sta(Xd(0x00));
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Tay();
    Lda(kDATA_21EDE1 + y);
    Sta(Tl(0x00));
    LdaImm(kPOWProp);
    Sta(Pr(0x00));
    Lsr();
    Sta(Ts(0x00));
    LdxImm(0x01);
    CODE_26EDA0();
}

// CODE_26EDA0 ($26EDA0; line 59921): player X against the POW: standing on
// it (the landing flag), or hitting it from below (a hit, the quake, the
// player pushed down under it).
void LevelEngine::CODE_26EDA0() {
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Cmp(0x03);
    if (!Z()) goto CODE_26EDAA;
    CODE_26EE64();
    return;
CODE_26EDAA:
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x01);
    if (Z()) goto CODE_26EDB4;
    CODE_26EE64();
    return;
CODE_26EDB4:
    LdyImm(0x00);
    SMB3_BattleMode_GetPlayerClipping_Main();
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26EDC2;
    DecM(0x00);
    DecM(0x00);
CODE_26EDC2:
    LdaImm(0x02);
    Sta(0x06);
    LdaImm(0xA0);
    Sta(0x04);
    LdaImm(0xFF);
    Sta(0x0F);
    Lda(0x02);
    Lsr();
    BitImm(0x01);
    if (!Z()) goto CODE_26EDE1;
    LdaImm(0x04);
    Sta(0x06);
    LdaImm(0x98);
    Sta(0x04);
    LdaImm(0x11);
    Sta(0x0F);
CODE_26EDE1:
    LdaImm(0x80);
    Sta(0x05);
    Ldy(Ram::BattleMode_POWBlockHitCounter);
    LdaImm(0x08);
    Sec();
    SbcM(kDATA_21EDE4 + y);
    Clc();
    AdcM(0x06);
    Sta(0x06);
    LdaImm(0x06);
    Sta(0x07);
    SMB3_BattleMode_CheckForContact_Main();
    if (!C()) { CODE_26EE64(); return; }
    Ldy(Ram::BattleMode_POWBlockHitCounter);
    Lda(kDATA_21EDE4 + y);
    Sta(0x193F + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sec();
    SbcM(0x193F + x);
    Cmp(0x80);
    if (C()) goto CODE_26EE22;
    Lda(0x08);
    CmpM(0x0F);
    if (C()) { CODE_26EE64(); return; }
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) { CODE_26EE64(); return; }
    LdaImm(0x04);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    CODE_26EE64();
    return;
CODE_26EE22:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    AdcM(0x193F + x);
    Cmp(0x90);
    if (!C()) { CODE_26EE64(); return; }
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) { CODE_26EE64(); return; }
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    IncM(Ram::BattleMode_POWBlockHitCounter);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0xA9);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    LdaImm(0x10);
    Sta(0x18B7 + x);
    Lda(Ram::BattleMode_MariosIsDuckingFlag + x);
    if (!Z()) goto CODE_26EE51;
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26EE5F;
CODE_26EE51:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sec();
    Sbc(0x10);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    LdaImm(0x08);
    Sta(0x18B7 + x);
CODE_26EE5F:
    LdaImm(0x10);
    Sta(Ram::BattleMode_POWBlockQuakeTimer);
    CODE_26EE64();
}

// CODE_26EE64 ($26EE64; line 60030): the next player.
void LevelEngine::CODE_26EE64() {
    Dex();
    if (N()) { CODE_26EE6A(); return; }
    CODE_26EDA0();
}

// CODE_26EE6A ($26EE6A; line 60035): RTS.
void LevelEngine::CODE_26EE6A() {}

// CODE_26EE6B ($26EE6B; line 60040): a used-up POW comes back: $1A35 counts
// down (while nothing is frozen), one hit restored every 8 frames; at 0
// hits $1A37 = $F0 asks for a new spot.
void LevelEngine::CODE_26EE6B() {
    Lda(0x1A35);
    if (Z()) { CODE_26EE6A(); return; }
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x19C0);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) { CODE_26EE6A(); return; }
    DecM(0x1A35);
    Lda(0x1A35);
    And(0x07);
    if (!Z()) { CODE_26EE6A(); return; }
    DecM(Ram::BattleMode_POWBlockHitCounter);
    if (!Z()) { CODE_26EE6A(); return; }
    LdaImm(0xF0);
    Sta(0x1A37);
}

// SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main ($26EE99; line 60063),
// the Boos' and the unused fireballs' (IDs 4-9): while $18E9 runs, fading
// in ($50-$77) or flickering out (it vanishes at $68); then drift, turning
// at the walls and floors (the reflecting Boo), in a wave (the wave Boo,
// which starts fading once it reaches the far side), or falling (ID 9).
void LevelEngine::SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main() {
    Tyx();
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) { CODE_26EEDF(); return; }
    Cmp(0x68);
    if (!Z()) { CODE_26EEA6(); return; }
    CODE_26ED2A();
}

// SMB3_BattleMode_BattleNorSpr08_ReflectingBoo_Main ($26EE99; line 60065).
void LevelEngine::SMB3_BattleMode_BattleNorSpr08_ReflectingBoo_Main() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr04_UnusedWallBouncingFireball ($26EE99; line 60066).
void LevelEngine::SMB3_BattleMode_BattleNorSpr04_UnusedWallBouncingFireball() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr04_UnusedWallBouncingFireball_Main ($26EE99; line 60067).
void LevelEngine::SMB3_BattleMode_BattleNorSpr04_UnusedWallBouncingFireball_Main() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr05_UnusedWallBouncingFireball ($26EE99; line 60068).
void LevelEngine::SMB3_BattleMode_BattleNorSpr05_UnusedWallBouncingFireball() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr05_UnusedWallBouncingFireball_Main ($26EE99; line 60069).
void LevelEngine::SMB3_BattleMode_BattleNorSpr05_UnusedWallBouncingFireball_Main() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr06_UnusedWallBouncingFireball ($26EE99; line 60070).
void LevelEngine::SMB3_BattleMode_BattleNorSpr06_UnusedWallBouncingFireball() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr06_UnusedWallBouncingFireball_Main ($26EE99; line 60071).
void LevelEngine::SMB3_BattleMode_BattleNorSpr06_UnusedWallBouncingFireball_Main() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr09_UnusedFallingBoo ($26EE99; line 60072).
void LevelEngine::SMB3_BattleMode_BattleNorSpr09_UnusedFallingBoo() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// SMB3_BattleMode_BattleNorSpr09_UnusedFallingBoo_Main ($26EE99; line 60073).
void LevelEngine::SMB3_BattleMode_BattleNorSpr09_UnusedFallingBoo_Main() {
    SMB3_BattleMode_BattleNorSpr07_WaveMotionBoo_Main();
}

// CODE_26EEA6 ($26EEA6; line 60082): A = $18E9: fading ($50-$77) or
// flickering (flipped every 16 frames).
void LevelEngine::CODE_26EEA6() {
    Cmp(0x50);
    if (!C()) goto CODE_26EEBD;
    Cmp(0x78);
    if (C()) goto CODE_26EEBD;
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    And(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdxImm(kBooFadeTileEntry);
    LdaImm(kBooPalette);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
    return;
CODE_26EEBD:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    And(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdxImm(kBooFlashTileEntry);
    LdaImm(kBooPalette);
    SMB3_BattleMode_GenericSpriteGraphicsRt_Entry2();
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    And(0x10);
    if (Z()) return;
    Ldy(0x18C8);
    Lda(Pr(0x5C) + y);
    Eor(kPropXYFlip);
    Sta(Pr(0x5C) + y);
}

// CODE_26EEDF ($26EEDF; line 60111): moving.
void LevelEngine::CODE_26EEDF() {
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
    Lda(0x18CD + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(0x19C0);
    if (!Z()) return;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    CmpM(kDATA_21EDEA + y);
    if (!Z()) goto CODE_26EF07;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (!Z()) goto CODE_26EF07;
    LdaImm(0xB0);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26EF07:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    if (!Z()) goto CODE_26EF19;
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (!Z()) goto CODE_26EF1E;
CODE_26EF19:
    LdaImm(0xB0);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26EF1E:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr07_WaveMotionBoo);
    if (!Z()) goto CODE_26EF44;
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(0x18A6 + x);
    And(0x01);
    Tay();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21EDE7 + y);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CmpM(kDATA_21EDE9 + y);
    if (!Z()) return;
    IncM(0x18A6 + x);
    return;
CODE_26EF44:
    Cmp(Def::SpriteID_BattleNorSpr09_FallingBoo);
    if (Z()) { CODE_26EF6F(); return; }
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    AndM(Ram::BattleNorSpr_FacingDirection + x);
    if (Z()) goto CODE_26EF55;
    SMB3_BattleMode_FlipSpriteXSpeed_Main();
CODE_26EF55:
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x0C);
    AndM(0x1962 + x);
    if (Z()) { CODE_26EF68(); return; }
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Eor(0xFF);
    Ina();
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CODE_26EF68();
}

// CODE_26EF68 ($26EF68; line 60197).
void LevelEngine::CODE_26EF68() {
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
}

// CODE_26EF6F ($26EF6F; line 60202): the unused falling Boo, gone below $E0.
void LevelEngine::CODE_26EF6F() {
    CODE_26EF68();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) return;
    Stz(Ram::BattleNorSpr_CurrentStatus + x);
}

// SMB3_BattleMode_DrawBounceSprite_Main ($26EF83; line 60225): the two
// bounce sprites a bumped block throws up. At $0E frames left the block's
// tiles are blanked (CODE_26F013), at the last frame they are put back
// (CODE_26F002) and its Map16 cell at $7E2000 + $1908 becomes $C1.
void LevelEngine::SMB3_BattleMode_DrawBounceSprite_Main() {
    LdxImm(0x01);
CODE_26EF85:
    Stx(0x190E);
    Lda(Ram::BattleBounceSpr_DespawnTimer + x);
    if (Z()) goto CODE_26EFB3;
    Pha();
    Cmp(0x0E);
    if (!Z()) goto CODE_26EF95;
    CODE_26F013();
CODE_26EF95:
    Pla();
    Cmp(0x01);
    if (!Z()) goto CODE_26EFB0;
    CODE_26F002();
    // `LDA.b #$7E2000` etc.: the 8-bit immediates keep one byte each.
    LdaImm(0x00);
    Sta(0x2E);
    LdaImm(0x20);
    Sta(0x2F);
    LdaImm(0x7E);
    Sta(0x30);
    Ldy(0x1908 + x);
    LdaImm(kBumpedBlockMap16Tile);
    StaLongY(0x2E);
CODE_26EFB0:
    CODE_26EFB7();
CODE_26EFB3:
    Dex();
    if (!N()) goto CODE_26EF85;
}

// CODE_26EFB7 ($26EFB7; line 60257): bounce sprite X: rise and fall (when
// nothing is paused or frozen), and its tile in OAM $40 + $E8/$EC.
void LevelEngine::CODE_26EFB7() {
    Lda(0x0076);
    OraM(0x18CB);
    OraM(0x18CC);
    OraM(0x19C0);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26EFDA;
    DecM(Ram::BattleBounceSpr_DespawnTimer + x);
    SMB3_BattleMode_UpdateSpritePosition_BattleBounceSpr_Y();
    Lda(Ram::BattleBounceSpr_YSpeed + x);
    Clc();
    Adc(0x05);
    Sta(Ram::BattleBounceSpr_YSpeed + x);
CODE_26EFDA:
    LdyImm(0xE8);
    Cpx(0x00);
    if (!Z()) goto CODE_26EFE2;
    LdyImm(0xEC);
CODE_26EFE2:
    Lda(Ram::BattleBounceSpr_XPosLo + x);
    Sta(Xd(0x40) + y);
    Lda(Ram::BattleBounceSpr_YPosLo + x);
    Sta(Yd(0x40) + y);
    LdaImm(kBounceSpriteProp);
    Sta(Pr(0x40) + y);
    LdaImm(kBounceSpriteTile);
    Sta(Tl(0x40) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(Ts(0x40) + y);
}

// CODE_26F002 ($26F002; line 60331): the block's four tiles.
void LevelEngine::CODE_26F002() {
    LdaImm(kBlockStripeTile[0]);
    Sta(0x0C);
    Ina();
    Sta(0x0D);
    LdaImm(kBlockStripeTile[2]);
    Sta(0x0E);
    Ina();
    Sta(0x0F);
    CODE_26F01D();
}

// CODE_26F013 ($26F013; line 60342): the block blanked.
void LevelEngine::CODE_26F013() {
    LdaImm(kBlankStripeTile);
    Sta(0x0C);
    Sta(0x0D);
    Sta(0x0E);
    Sta(0x0F);
    CODE_26F01D();
}

// CODE_26F01D ($26F01D; line 60348): $0C-$0F as two 2-tile stripes (the
// block's top and bottom rows) at the Layer 1 tilemap address of Map16 cell
// $1908 + X.
void LevelEngine::CODE_26F01D() {
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x08);
    Sta(0x03);
    Lda(0x1908 + x);
    Pha();
    And(0xF0);
    Asl();
    RolM(0x03);
    Asl();
    RolM(0x03);
    Sta(0x04);
    Pla();
    Asl();
    And(0x1F);
    Clc();
    AdcM(0x04);
    Sta(SHi(0x00) + y);
    Clc();
    Adc(0x20);
    Sta(SHi(0x04) + y);
    Lda(0x03);
    And(0xDF);
    Sta(SLo(0x00) + y);
    Sta(SLo(0x04) + y);
    LdaImm(0x00);
    Sta(SLo(0x01) + y);
    Sta(SLo(0x05) + y);
    LdaImm(0x03);
    Sta(SHi(0x01) + y);
    Sta(SHi(0x05) + y);
    Lda(0x0C);
    Sta(SLo(0x02) + y);
    Lda(0x0D);
    Sta(SLo(0x03) + y);
    Lda(0x0E);
    Sta(SLo(0x06) + y);
    Lda(0x0F);
    Sta(SLo(0x07) + y);
    LdaImm(kBlockStripeHighByte);
    Sta(SHi(0x02) + y);
    Sta(SHi(0x03) + y);
    Sta(SHi(0x06) + y);
    Sta(SHi(0x07) + y);
    LdaImm(0xFF);
    Sta(SLo(0x08) + y);
    Sta(SHi(0x08) + y);
    Tya();
    Clc();
    Adc(0x10);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_26F08E ($26F08E; line 60403): a free smoke slot in Y (carry clear),
// or carry set (none, or everything is frozen).
void LevelEngine::CODE_26F08E() {
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x19C0);
    if (!Z()) goto CODE_26F0A6;
    LdyImm(0x07);
CODE_26F09E:
    Lda(Ram::BattleSmokeSpr_AnimationFrame + y);
    if (N()) goto CODE_26F0A8;
    Dey();
    if (!N()) goto CODE_26F09E;
CODE_26F0A6:
    Sec();
    return;
CODE_26F0A8:
    Clc();
}

// CODE_26F0AA ($26F0AA; line 60425): the smoke halfway between sprite X
// and sprite Y.
void LevelEngine::CODE_26F0AA() {
    Lda(Ram::BattleNorSpr_XPosLo + y);
    Sta(0x06);
    Lda(Ram::BattleNorSpr_YPosLo + y);
    Sta(0x07);
    CODE_26F0C8();
}

// CODE_26F0B6 ($26F0B6; line 60432): the smoke halfway between sprite X and
// player Y's feet.
void LevelEngine::CODE_26F0B6() {
    Lda(Ram::BattleMode_MariosYPosHi + y);
    if (!Z()) return;
    Lda(Ram::BattleMode_MariosXPosLo + y);
    Sta(0x06);
    Lda(Ram::BattleMode_MariosYPosLo + y);
    Clc();
    Adc(0x20);
    Sta(0x07);
    CODE_26F0C8();
}

// CODE_26F0C8 ($26F0C8; line 60441): a kick smoke (ID 1) at the midpoint of
// sprite X and ($06, $07).
void LevelEngine::CODE_26F0C8() {
    Phy();
    CODE_26F08E();
    if (C()) goto CODE_26F10F;
    LdaImm(0x00);
    Sta(Ram::BattleSmokeSpr_AnimationFrame + y);
    LdaImm(0x02);
    Sta(Ram::BattleSmokeSpr_OAMTileSize + y);
    Asl();
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + y);
    Phy();
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Sec();
    SbcM(0x06);
    if (!N()) goto CODE_26F0EB;
    Sec();
    Ror();
    goto CODE_26F0EC;
CODE_26F0EB:
    Lsr();
CODE_26F0EC:
    Clc();
    AdcM(0x06);
    Ply();
    Sta(Ram::BattleSmokeSpr_XPosLo + y);
    Phy();
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Sec();
    SbcM(0x07);
    if (!N()) goto CODE_26F102;
    Sec();
    Ror();
    goto CODE_26F103;
CODE_26F102:
    Lsr();
CODE_26F103:
    Clc();
    AdcM(0x07);
    Ply();
    Sta(Ram::BattleSmokeSpr_YPosLo + y);
    LdaImm(0x01);
    Sta(Ram::BattleSmokeSpr_SpriteID + y);
CODE_26F10F:
    Ply();
}

// SMB3_BattleMode_ProcessSmokeSprites_Main ($26F111; line 60495): the eight
// smoke slots.
void LevelEngine::SMB3_BattleMode_ProcessSmokeSprites_Main() {
    LdxImm(0x07);
CODE_26F113:
    Lda(Ram::BattleSmokeSpr_AnimationFrame + x);
    if (N()) goto CODE_26F11B;
    CODE_26F11F();
CODE_26F11B:
    Dex();
    if (!N()) goto CODE_26F113;
}

// CODE_26F11F ($26F11F; line 60507): `JMP (DATA_26F128,x)` by smoke ID.
void LevelEngine::CODE_26F11F() {
    Lda(Ram::BattleSmokeSpr_SpriteID + x);
    Txy();
    Asl();
    Tax();
    DATA_26F128();
}

// DATA_26F128 ($26F128; line 60514): the smoke IDs' two-entry jump table --
// data, not code; this member is CODE_26F11F's `JMP (DATA_26F128,x)` itself
// (X = ID * 2).
void LevelEngine::DATA_26F128() {
    switch (const uint8_t i = static_cast<uint8_t>(x >> 1); i) {
        case 0: CODE_26F12C(); return;
        case 1: CODE_26F188(); return;
        default: DispatchOverrun("DATA_26F128", i);
    }
}

// CODE_26F12C ($26F12C; line 60520): smoke ID 0, one 8x8 puff.
void LevelEngine::CODE_26F12C() {
    Tyx();
    Phb();
    Phk(0x26);
    Plb();
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(0x19C0);
    if (!Z()) goto CODE_26F159;
    Lda(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
    if (!Z()) goto CODE_26F156;
    IncM(Ram::BattleSmokeSpr_AnimationFrame + x);
    Lda(Ram::BattleSmokeSpr_AnimationFrame + x);
    Tay();
    Lda(kDATA_26F779 + y);
    if (!N()) goto CODE_26F151;
    Sta(Ram::BattleSmokeSpr_AnimationFrame + x);
    Plb();
    return;
CODE_26F151:
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
    goto CODE_26F159;
CODE_26F156:
    DecM(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
CODE_26F159:
    Lda(Ram::BattleSmokeSpr_AnimationFrame + x);
    Tay();
    Lda(Ram::BattleSmokeSpr_XPosLo + x);
    Clc();
    AdcM(kDATA_26F77E + y);
    Sta(Ram::BattleSmokeSpr_OAMXDisp + x);
    Lda(Ram::BattleSmokeSpr_YPosLo + x);
    Clc();
    AdcM(kDATA_26F77E + y);
    Sta(Ram::BattleSmokeSpr_OAMYDisp + x);
    Lda(kDATA_26F782 + y);
    Sta(Ram::BattleSmokeSpr_OAMTile + x);
    Lda(kDATA_26F786 + y);
    Sta(Ram::BattleSmokeSpr_OAMProp + x);
    Stz(Ram::BattleSmokeSpr_OAMTileSize + x);
    Stz(0x0000);
    CODE_26F200();
    Plb();
}

// CODE_26F188 ($26F188; line 60569): smoke ID 1, the kick smoke: four
// pieces spreading out (a 16x16 first frame).
void LevelEngine::CODE_26F188() {
    Tyx();
    Phb();
    Phk(0x26);
    Plb();
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(0x19C0);
    if (!Z()) goto CODE_26F1B5;
    Lda(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
    if (!Z()) goto CODE_26F1B2;
    IncM(Ram::BattleSmokeSpr_AnimationFrame + x);
    Lda(Ram::BattleSmokeSpr_AnimationFrame + x);
    Tay();
    Lda(kDATA_26F78A + y);
    if (!N()) goto CODE_26F1AD;
    Sta(Ram::BattleSmokeSpr_AnimationFrame + x);
    Plb();
    return;
CODE_26F1AD:
    Sta(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
    goto CODE_26F1B5;
CODE_26F1B2:
    DecM(Ram::BattleSmokeSpr_AnimationFrameCounter + x);
CODE_26F1B5:
    Lda(Ram::BattleSmokeSpr_AnimationFrame + x);
    Tay();
    if (Z()) goto CODE_26F1BE;
    Stz(Ram::BattleSmokeSpr_OAMTileSize + x);
CODE_26F1BE:
    Lda(kDATA_26F7AF + y);
    Sta(Ram::BattleSmokeSpr_OAMTile + x);
    Lda(kDATA_26F7B3 + y);
    Sta(Ram::BattleSmokeSpr_OAMProp + x);
    Tya();
    Asl();
    Asl();
    Tay();
    LdaImm(0x04);
    Sta(0x19F2 + x);
    Stz(0x0000);
CODE_26F1D6:
    Lda(Ram::BattleSmokeSpr_XPosLo + x);
    Clc();
    AdcM(kDATA_26F78F + y);
    Sta(Ram::BattleSmokeSpr_OAMXDisp + x);
    Lda(Ram::BattleSmokeSpr_YPosLo + x);
    Clc();
    AdcM(kDATA_26F79F + y);
    Sta(Ram::BattleSmokeSpr_OAMYDisp + x);
    CODE_26F200();
    DecM(0x19F2 + x);
    if (Z()) goto CODE_26F1FE;
    Lda(0x0000);
    Clc();
    Adc(0x04);
    Sta(0x0000);
    Iny();
    goto CODE_26F1D6;
CODE_26F1FE:
    Plb();
}

// CODE_26F200 ($26F200; line 60635): one smoke tile into OAM $1C + X*4 +
// $0000.
void LevelEngine::CODE_26F200() {
    Phy();
    Txa();
    Asl();
    Asl();
    Clc();
    AdcM(0x0000);
    Tay();
    Lda(Ram::BattleSmokeSpr_OAMXDisp + x);
    Sta(Xd(0x1C) + y);
    Lda(Ram::BattleSmokeSpr_OAMYDisp + x);
    Sta(Yd(0x1C) + y);
    Lda(Ram::BattleSmokeSpr_OAMTile + x);
    Sta(Tl(0x1C) + y);
    Lda(Ram::BattleSmokeSpr_OAMProp + x);
    Sta(Pr(0x1C) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::BattleSmokeSpr_OAMTileSize + x);
    Sta(Ts(0x1C) + y);
    Ply();
}

// SMB3_BattleMode_HandleRoundStart_Main ($26F22D; line 60663): the round's
// opening text -- "5 GAMES TO WIN" before the first round, then the round
// number.
void LevelEngine::SMB3_BattleMode_HandleRoundStart_Main() {
    Lda(0x1A28);
    if (Z()) return;
    Stz(0x1A6C);
    Lda(Ram::BattleMode_CurrentStage);
    if (!Z()) goto CODE_26F242;
    SMB3_BattleMode_Draw5GamesToWinText_Main();
    Lda(Ram::BattleMode_DisplayRoundNumberTextFlag);
    if (Z()) return;
CODE_26F242:
    SMB3_BattleMode_DrawRoundNumberText_Main();
}

// SMB3_BattleMode_DrawRoundNumberText_Main ($26F246; line 60681): the
// round text sliding in, its number (two digits from round 10) and out;
// stage 8's is CODE_26F2FE.
void LevelEngine::SMB3_BattleMode_DrawRoundNumberText_Main() {
    Phb();
    Phk(0x26);
    Plb();
    Phx();
    Lda(Ram::BattleMode_CurrentStage);
    Cmp(0x08);
    if (!Z()) goto CODE_26F254;
    CODE_26F2FE();
    return;
CODE_26F254:
    Ldy(Ram::BattleMode_RoundNumberTextAnimationFrame);
    DecM(Ram::BattleMode_RoundNumberTextAnimationFrameCounter);
    if (!Z()) goto CODE_26F273;
    IncM(Ram::BattleMode_RoundNumberTextAnimationFrame);
    Iny();
    Lda(kDATA_26F823 + y);
    Sta(Ram::BattleMode_RoundNumberTextAnimationFrameCounter);
    Lda(Ram::BattleMode_RoundNumberTextAnimationFrame);
    Cmp(0x07);
    if (!C()) goto CODE_26F273;
    Stz(0x1A28);
    CODE_26F2FB();
    return;
CODE_26F273:
    Ldy(0x1A6C);
    Rep(0x30);
    Lda(Ram::BattleMode_RoundNumberTextAnimationFrame);
    And(0x00FF);
    Asl();
    Tax();
    Sta(0x0A);
    Lda(kDATA_26F815 + x);
    Sta(0x0002);
    Lda(kDATA_26F807 + x);
    Sta(0x0000);
    LdaImm(0x0028);
    Clc();
    AdcM(0x1A6C);
    Sta(0x0004);
    CODE_26F466();
    Lda(Ram::BattleMode_CurrentStage);
    Ina();
    Cmp(0x000A);
    if (!C()) goto CODE_26F2C7;
    Ldx(0x0A);
    Lda(kDATA_26F902 + x);
    Sta(0x02);
    Lda(kDATA_26F8E6 + x);
    Sta(0x0000);
    LdaImm(0x0030);
    Clc();
    AdcM(0x1A6C);
    Sta(0x0004);
    CODE_26F466();
    Lda(Ram::BattleMode_CurrentStage);
    Sec();
    Sbc(0x0009);
    goto CODE_26F2CF;
CODE_26F2C7:
    Pha();
    Tya();
    Clc();
    Adc(0x0008);
    Tay();
    Pla();
CODE_26F2CF:
    Asl();
    Asl();
    Clc();
    Adc(kDATA_26F8BA);
    Sta(0x0002);
    Ldx(0x0A);
    Lda(kDATA_26F8F4 + x);
    Sta(0x00);
    Lda(Ram::BattleMode_RoundNumberTextAnimationFrame);
    Cmp(0x0003);
    if (Z()) goto CODE_26F2EC;
    Lda(kDATA_26F902 + x);
    Sta(0x02);
CODE_26F2EC:
    LdaImm(0x0038);
    Clc();
    AdcM(0x1A6C);
    Sta(0x0004);
    CODE_26F466();
    Sep(0x30);
    CODE_26F2FB();
}

// CODE_26F2FB ($26F2FB; line 60770): PLX / PLB / RTS -- the X and DB the
// round text pushed.
void LevelEngine::CODE_26F2FB() {
    Plx();
    Plb();
}

// CODE_26F2FE ($26F2FE; line 60775): stage 8's text (entered with the X and
// DB the round text pushed).
void LevelEngine::CODE_26F2FE() {
    Ldy(Ram::BattleMode_RoundNumberTextAnimationFrame);
    DecM(Ram::BattleMode_RoundNumberTextAnimationFrameCounter);
    if (!Z()) goto CODE_26F31C;
    IncM(Ram::BattleMode_RoundNumberTextAnimationFrame);
    Iny();
    Lda(kDATA_26F823 + y);
    Sta(Ram::BattleMode_RoundNumberTextAnimationFrameCounter);
    Lda(Ram::BattleMode_RoundNumberTextAnimationFrame);
    Cmp(0x07);
    if (!C()) goto CODE_26F31C;
    Stz(0x1A28);
    goto CODE_26F341;
CODE_26F31C:
    LdyImm(0x00);
    Rep(0x30);
    Lda(Ram::BattleMode_RoundNumberTextAnimationFrame);
    And(0x00FF);
    Asl();
    Tax();
    Sta(0x0A);
    Lda(kDATA_26F88E + x);
    Sta(0x0002);
    Lda(kDATA_26F89C + x);
    Sta(0x0000);
    LdaImm(0x0028);
    Sta(0x0004);
    CODE_26F466();
    Sep(0x30);
CODE_26F341:
    Plx();
    Plb();
}

// SMB3_BattleMode_DrawPauseText_Main ($26F344; line 60813).
void LevelEngine::SMB3_BattleMode_DrawPauseText_Main() {
    Lda(0x0076);
    if (Z()) return;
    Phb();
    Phk(0x26);
    Plb();
    LdyImm(0x00);
    Rep(0x30);
    LdaImm(kDATA_26F82A);
    Sta(0x0000);
    LdaImm(kDATA_26F87A);
    Sta(0x0002);
    LdaImm(0x0028);
    Sta(0x0004);
    CODE_26F466();
    Sep(0x30);
    Plb();
}

// SMB3_BattleMode_Draw5GamesToWinText_Main ($26F369; line 60837); its third
// frame's $7C-th tick lets the round number follow. $1A6C: where the round
// number's OAM starts.
void LevelEngine::SMB3_BattleMode_Draw5GamesToWinText_Main() {
    Phb();
    Phk(0x26);
    Plb();
    Phx();
    Ldy(0x1A69);
    DecM(0x1A68);
    if (!Z()) goto CODE_26F388;
    IncM(0x1A69);
    Iny();
    Lda(kDATA_26FA8E + y);
    Sta(0x1A68);
    Lda(0x1A69);
    Cmp(0x07);
    if (!C()) goto CODE_26F388;
    goto CODE_26F3BF;
CODE_26F388:
    Lda(0x1A69);
    Cmp(0x03);
    if (!Z()) goto CODE_26F399;
    Lda(0x1A68);
    Cmp(0x7C);
    if (!Z()) goto CODE_26F399;
    IncM(Ram::BattleMode_DisplayRoundNumberTextFlag);
CODE_26F399:
    LdyImm(0x00);
    Rep(0x30);
    Lda(0x1A69);
    And(0x00FF);
    Asl();
    Tax();
    Lda(kDATA_26FA72 + x);
    Sta(0x0002);
    Lda(kDATA_26FA95 + x);
    Sta(0x0000);
    Lda(kDATA_26FA80 + x);
    Sta(0x0004);
    CODE_26F466();
    Sep(0x30);
    Sty(0x1A6C);
CODE_26F3BF:
    Plx();
    Plb();
}

// SMB3_BattleMode_DrawXWinText_Main ($26F3C2; line 60889): "MARIO/LUIGI
// WIN" growing in over four frames; the winner's name from $078C.
void LevelEngine::SMB3_BattleMode_DrawXWinText_Main() {
    Phb();
    Phk(0x26);
    Plb();
    Phx();
    DecM(Ram::BattleMode_WinnerTextAnimationTimer);
    if (!Z()) goto CODE_26F3DA;
    LdaImm(0x04);
    Sta(Ram::BattleMode_WinnerTextAnimationTimer);
    Lda(Ram::BattleMode_WinnerTextAnimationIndex);
    Cmp(0x03);
    if (Z()) goto CODE_26F3DA;
    IncM(Ram::BattleMode_WinnerTextAnimationIndex);
CODE_26F3DA:
    Rep(0x30);
    LdaImm(kDATA_26F95C);
    Sta(Ram::Global_ScratchRAM00);
    Lda(Ram::BattleMode_WinnerTextAnimationIndex);
    And(0x00FF);
    Pha();
    Asl();
    Tax();
    Lda(kDATA_26F992 + x);
    Sta(Ram::Global_ScratchRAM02);
    LdaImm(0x0014);
    Sta(Ram::Global_ScratchRAM04);
    Pla();
    Cmp(0x0002);
    if (!C()) goto CODE_26F41E;
    Pha();
    LdaImm(kDATA_26F910);
    Sta(Ram::Global_ScratchRAM00);
    LdaImm(0x0028);
    Sta(Ram::Global_ScratchRAM04);
    Pla();
    Cmp(0x0003);
    if (!C()) goto CODE_26F41E;
    Lda(0x078C);
    And(0x0001);
    if (Z()) goto CODE_26F41E;
    LdaImm(kDATA_26F938);
    Sta(Ram::Global_ScratchRAM02);
CODE_26F41E:
    LdyImm(0x0000);
    CODE_26F466();
    LdaImm(kDATA_26F966);
    Sta(Ram::Global_ScratchRAM00);
    Lda(Ram::BattleMode_WinnerTextAnimationIndex);
    And(0x00FF);
    Pha();
    Asl();
    Tax();
    Lda(kDATA_26F992 + x);
    Sta(Ram::Global_ScratchRAM02);
    LdaImm(0x0024);
    Sta(Ram::Global_ScratchRAM04);
    Pla();
    Cmp(0x0002);
    if (!C()) goto CODE_26F45E;
    Pha();
    LdaImm(kDATA_26F94C);
    Sta(Ram::Global_ScratchRAM00);
    LdaImm(0x0048);
    Sta(Ram::Global_ScratchRAM04);
    Pla();
    Cmp(0x0003);
    if (!C()) goto CODE_26F45E;
    LdaImm(kDATA_26F96E);
    Sta(Ram::Global_ScratchRAM02);
CODE_26F45E:
    CODE_26F466();
    Sep(0x30);
    Plx();
    Plb();
}

// CODE_26F466 ($26F466; line 60968), 16-bit A/X/Y, DB = $26: the 8x8 text
// tiles from the lists at ($00) (X, Y pairs) and ($02) (tile, property
// pairs) into OAM $04 + Y, until Y = $0004.
void LevelEngine::CODE_26F466() {
CODE_26F466:
    Lda(Ind(0x00));
    Sta(Xd(0x04) + y);
    Lda(Ind(0x02));
    Sta(Tl(0x04) + y);
    IncM(0x0000);
    IncM(0x0000);
    IncM(0x0002);
    IncM(0x0002);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x30);
    LdaImm(0x00);
    Sta(Ts(0x04) + y);
    Rep(0x30);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    CpyM(0x0004);
    if (!Z()) goto CODE_26F466;
}

// SMB3_BattleMode_SpawnKoopa_Main ($26F495; line 60998): the Koopa, always
// in slot $0B (another slot is given back at once), out of a pipe.
void LevelEngine::SMB3_BattleMode_SpawnKoopa_Main() {
    LdxImm(0x0B);
    CODE_26DDCB();
    Txa();
    if (N()) return;
    Cpx(0x0B);
    if (Z()) goto CODE_26F4A4;
    CODE_26ED2A();
    return;
CODE_26F4A4:
    IncM(0x1A2A);
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(Def::SpriteID_BattleNorSpr0A_Koopa);
    Sta(Ram::BattleNorSpr_SpriteID + x);
}

// CODE_26F4B1 ($26F4B1; line 61018): RTS.
void LevelEngine::CODE_26F4B1() {}

// SMB3_BattleMode_DrawKoopasHead_Main ($26F4B2; line 61024): the Koopa's
// head in OAM $78/$79, 16 pixels above its body (slots $5C/$5D), from the
// body tile's low nybble; while turning, the turn animation's tiles.
void LevelEngine::SMB3_BattleMode_DrawKoopasHead_Main() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) { CODE_26F4B1(); return; }
    Ldy(0x18C8);
    Lda(Xd(0x5C) + y);
    Sta(Xd(0x78));
    Lda(Yd(0x5C) + y);
    Sec();
    Sbc(0x10);
    Sta(Yd(0x78));
    Sta(0x0000);
    Lda(Tl(0x5C) + y);
    And(0x0F);
    Clc();
    Adc(kKoopaHeadTileBase);
    Sta(Tl(0x78));
    Sta(0x0002);
    Lda(Pr(0x5C) + y);
    Sta(Pr(0x78));
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(Ts(0x5C) + y);
    Sta(Ts(0x78));
    Ply();
    Lda(Yd(0x5D) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_26F517;
    Lda(Xd(0x5D) + y);
    Sta(Xd(0x79));
    Lda(0x0000);
    Sta(Yd(0x79));
    Lda(0x0002);
    Sta(Tl(0x79));
    Lda(Pr(0x5D) + y);
    Sta(Pr(0x79));
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(Ts(0x5D) + y);
    Sta(Ts(0x79));
CODE_26F517:
    Lda(Ram::BattleNorSpr_IsTurningAroundFlag + x);
    if (!Z()) goto CODE_26F51D;
    return;
CODE_26F51D:
    Phx();
    Lda(Ram::BattleNorSpr_TurningAroundStartingPoseIndex + x);
    Clc();
    AdcM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Clc();
    Adc(0x05);
    Tax();
    Ldy(0x18C8);
    Lda(kDATA_26E437 + x);
    Sta(Tl(0x78));
    Sta(Tl(0x79));
    Lda(Pr(0x78));
    Ora(0x01);
    Sta(Pr(0x78));
    Lda(Pr(0x79));
    Ora(0x01);
    Sta(Pr(0x79));
    Plx();
}

// SMB3_BattleMode_BattleNorSprStatus04_KickedShell_Main ($26F548; line
// 61099): the Koopa's shell sliding: out of a pipe it comes back as a
// walking Koopa; otherwise the pipe check (which can end this frame for it:
// CODE_26E204's `PLA / PLA`), the move, the fall, the level, the
// collisions, and its spin.
void LevelEngine::SMB3_BattleMode_BattleNorSprStatus04_KickedShell_Main() {
    Tyx();
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x19C0);
    OraM(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26F5CB;
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_26F58D;
    DecM(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) goto CODE_26F58D;
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Lda(0x1A33);
    if (!Z()) goto CODE_26F579;
    Lda(Ram::BattleNorSpr_XSpeed + x);
    CODE_26EC1A();
    goto CODE_26F587;
CODE_26F579:
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (N()) goto CODE_26F582;
    LdaImm(0x06);
    goto CODE_26F584;
CODE_26F582:
    LdaImm(0xFA);
CODE_26F584:
    Sta(Ram::BattleNorSpr_XSpeed + x);
CODE_26F587:
    LdaImm(0x3C);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    return;
CODE_26F58D:
    CODE_26E204();
    if (Unwound()) return;
    CODE_26E180();
    SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_26F59F;
    Cmp(0x40);
    if (C()) goto CODE_26F5A5;
CODE_26F59F:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_26F5A5:
    SMB3_BattleMode_HandleBattleNormalSpriteLevelCollision_Main();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_26F5B4;
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    goto CODE_26F5BA;
CODE_26F5B4:
    SMB3_BattleMode_SnapSpriteYPositionOntoBlock_Main();
    SMB3_BattleMode_ModifyNormalSpriteStatusOnPOWBlockHit_Main();
CODE_26F5BA:
    SMB3_BattleMode_CheckForNormalSpriteToNormalSpriteCollision_Main();
    IncM(0x1A2D);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_26F5C8;
    DecM(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_26F5C8:
    SMB3_BattleMode_CheckForPlayerToNormalSpriteCollision_Main();
CODE_26F5CB:
    SMB3_BattleMode_GenericSpriteGraphicsRt_Main();
    Lda(0x1A2D);
    And(0x0C);
    Lsr();
    Lsr();
    Pha();
    Tay();
    Lda(kDATA_21EDB7 + y);
    Sta(0x0000);
    Ldy(0x18C8);
    Sta(Tl(0x5C) + y);
    Lda(Pr(0x5C) + y);
    OraM(0x1A34);
    Sta(Pr(0x5C) + y);
    Pla();
    Ina();
    And(0x03);
    Sta(0x0001);
    if (!Z()) goto CODE_26F5FD;
    Lda(Pr(0x5C) + y);
    Eor(kPropXFlip);
    Sta(Pr(0x5C) + y);
CODE_26F5FD:
    Lda(Yd(0x5D) + y);
    Cmp(0xF0);
    if (Z()) return;
    Lda(0x0000);
    Sta(Tl(0x5D) + y);
    Lda(Pr(0x5D) + y);
    OraM(0x1A34);
    Sta(Pr(0x5D) + y);
    Lda(0x0001);
    if (!Z()) return;
    Lda(Pr(0x5D) + y);
    Eor(kPropXFlip);
    Sta(Pr(0x5D) + y);
}

// SMB3_BattleMode_UpdateSpritePosition ($26F621; line 61230): one axis of a
// Battle object's position from its speed (4.4 fixed point), through the
// players' arrays with the index offset to the object's: BattleBounceSpr Y
// (+$0F), BattleNorSpr X (+$13) and Y (+$02), player X (+$11) and Y (+0).
// Only indexes under $11 (the Y axes) carry into the high byte. Each entry
// but Player_Y puts X back from $190E.

// SMB3_BattleMode_UpdateSpritePosition_BattleBounceSpr_Y ($26F621; line 61232).
void LevelEngine::SMB3_BattleMode_UpdateSpritePosition_BattleBounceSpr_Y() {
    Txa();
    Clc();
    Adc(0x0F);
    // BPL: always taken.
    Tax();
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
    Ldx(0x190E);
}

// SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X ($26F627; line 61240).
void LevelEngine::SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_X() {
    Txa();
    Clc();
    Adc(0x13);
    // BPL: always taken.
    Tax();
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
    Ldx(0x190E);
}

// SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y ($26F62D; line 61246).
void LevelEngine::SMB3_BattleMode_UpdateSpritePosition_BattleNorSpr_Y() {
    Txa();
    Clc();
    Adc(0x02);
    Tax();
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
    Ldx(0x190E);
}

// SMB3_BattleMode_UpdateSpritePosition_Player_X ($26F639; line 61257).
void LevelEngine::SMB3_BattleMode_UpdateSpritePosition_Player_X() {
    Txa();
    Clc();
    Adc(0x11);
    Tax();
    SMB3_BattleMode_UpdateSpritePosition_Player_Y();
    Ldx(0x190E);
}

// SMB3_BattleMode_UpdateSpritePosition_Player_Y ($26F645, CODE_26F645; line
// 61266). Its RTS is CODE_26F678 (M9d's member), which the high-byte skip
// branches to.
void LevelEngine::SMB3_BattleMode_UpdateSpritePosition_Player_Y() {
    Lda(Ram::BattleMode_MariosYSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::BattleMode_MariosSubYPosLo + x);
    Sta(Ram::BattleMode_MariosSubYPosLo + x);
    Php();
    LdyImm(0x00);
    Lda(Ram::BattleMode_MariosYSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_26F664;
    Ora(0xF0);
    Dey();
CODE_26F664:
    Plp();
    AdcM(Ram::BattleMode_MariosYPosLo + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    Rol();
    Cpx(0x11);
    if (C()) return;
    Ror();
    Tya();
    AdcM(Ram::BattleMode_MariosYPosHi + x);
    Sta(Ram::BattleMode_MariosYPosHi + x);
}

} // namespace Games::SMB3
