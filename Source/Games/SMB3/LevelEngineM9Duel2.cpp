// The map's 2-player duel (M9, $23EC17-$23FA2B): CODE_23E190 and what it reaches in
// bank $23 -- the classic Mario Bros. battle two players start by meeting on
// the 2-player map (CODE_2086C5 loads a tileset-$12 stage, CODE_209473 runs
// this every frame). Register-level LevelEngine members, one per listing
// routine.
//
// This half holds the two players bumping into each other (CODE_23EC17), the
// hitbox helpers, the enemy spawner (Spinies, crabs, fighter flies, the
// fireballs, out of the pipes at the top), the per-slot sprite loop
// CODE_23EE51 with its status (DATA_23EE90) and per-ID (DATA_23EEEA)
// dispatches, every duel sprite's movement and drawing, the flip from below,
// the sprite-vs-sprite turn-around, the sprite-vs-player contact (a kick, a
// death, a coin, a card), the POW block, the two bounce sprites and their
// stripe, the shared speed-into-position step CODE_23F98F, and the "PAUSE"
// letters.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every label here (and every bank-$21
// table these read) sits at its name. Every routine runs with DB = $21
// except CODE_23F9C3/CODE_23F9E8 (PHK / PLB, DB = $23). The USA build takes
// the else arm of every `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E)` block here
// (the if arms are PAL's 50 Hz speed compensation).
//
// CODE_23F0EF ends `PLA / PLA / RTS` when a crab or Spiny walks into the
// bottom pipe and comes back out of a top one: it discards its caller's
// return (CODE_23F08E's or CODE_23F129's), so that sprite's handler ends
// there. Both call sites check Unwound().
//
// The players' and sprites' arrays are parallel, $11 bytes apart in each
// field ($1811 Y low, $1822 X low, $1833 Y speed, $1844 X speed ...): slot
// 0/1 are Mario/Luigi, 2-$0E the enemies ($1802...), $0F/$10 the two bounce
// sprites ($180F...). CODE_23F98F moves any of them by indexing past the
// field: X + $02 is sprite X's Y, X + $13 its X, X + $0F a bounce sprite's
// Y, X + $11 a player's X.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21 (DB).
constexpr uint32_t kDATA_21ED19 = 0x21ED19;  // the players' push-apart X speeds (Mario, Luigi per side)
constexpr uint32_t kDATA_21ED1D = 0x21ED1D;  // the head-bonk: Y speeds (+0), squish timers (+3), sounds (+6)
constexpr uint32_t kDATA_21ED32 = 0x21ED32;  // a top pipe's X (left, right)
constexpr uint32_t kDATA_21ED34 = 0x21ED34;  // an enemy's walking X speed per side (+3: the last one, faster)
constexpr uint32_t kDATA_21ED3A = 0x21ED3A;  // the wave fireball's starting X per side
constexpr uint32_t kDATA_21ED3C = 0x21ED3C;  // and its X speed
constexpr uint32_t kDATA_21ED3E = 0x21ED3E;  // the sprite slots' OAM offsets, rotated by $18C9
constexpr uint32_t kDATA_21ED4A = 0x21ED4A;  // the bounce sprites' OAM offsets, rotated by $18C9
constexpr uint32_t kDATA_21ED59 = 0x21ED59;  // the coin's spin tiles
constexpr uint32_t kDATA_21ED5D = 0x21ED5D;  // the collected coin's sparkle tiles
constexpr uint32_t kDATA_21ED64 = 0x21ED64;  // the bottom pipes' mouth X per facing (enter)
constexpr uint32_t kDATA_21ED66 = 0x21ED66;  // and their far X (gone: out of a top pipe)
constexpr uint32_t kDATA_21ED6A = 0x21ED6A;  // the X speed inside a pipe per facing
constexpr uint32_t kDATA_21ED6D = 0x21ED6D;  // the OAM palette bits per sprite ID
constexpr uint32_t kDATA_21ED81 = 0x21ED81;  // the first DATA_21ED95 tile per sprite ID
constexpr uint32_t kDATA_21ED95 = 0x21ED95;  // the duel sprites' tiles (two frames each)
constexpr uint32_t kDATA_21EDBD = 0x21EDBD;  // a fireball's fade-in frame per timer / 4
constexpr uint32_t kDATA_21EDCD = 0x21EDCD;  // a kicked enemy's X speed per the kicker's direction
constexpr uint32_t kDATA_21EDCF = 0x21EDCF;  // a flipped enemy's shake mask per timer / 32
constexpr uint32_t kDATA_21EDD5 = 0x21EDD5;  // an enemy's X speed per speed band and direction
constexpr uint32_t kDATA_21EDDD = 0x21EDDD;  // the POW quake's Layer 1 Y offsets
constexpr uint32_t kDATA_21EDE1 = 0x21EDE1;  // the POW block's tile per hit
constexpr uint32_t kDATA_21EDE4 = 0x21EDE4;  // and how far it has shrunk
constexpr uint32_t kDATA_21EDE7 = 0x21EDE7;  // the wave fireball's Y acceleration per half-wave
constexpr uint32_t kDATA_21EDE9 = 0x21EDE9;  // and the Y speed that turns it (one byte: +1 reads DATA_21EDEA)
constexpr uint32_t kDATA_21EDEA = 0x21EDEA;  // the X a fireball turns into a wave fireball at, per facing
// Bank $23.
constexpr uint32_t kDATA_23ECE6 = 0x23ECE6;  // the spawner's sprite kind per phase ($199A * 5 + $18CA)
constexpr uint32_t kDATA_23EDD4 = 0x23EDD4;  // CODE_23EDB1's kinds (dw)
constexpr uint32_t kDATA_23EE90 = 0x23EE90;  // CODE_23EE77's statuses (dw)
constexpr uint32_t kDATA_23EEEA = 0x23EEEA;  // CODE_23EE98's sprite IDs (dw)
constexpr uint16_t kDATA_23FA17 = 0xFA17;    // the PAUSE letters' X/Y (dw, DB = $23)
constexpr uint16_t kDATA_23FA2B = 0xFA2B;    // and their tile/properties (dw)

// Duel RAM with no name in the RAM map.
constexpr uint32_t kSpawnedCount = 0x18CA;   // enemies sent out of the pipes this phase
constexpr uint32_t kFreezeTimer = 0x18CD;    // per slot: frozen (a hit from below, the round's end)
constexpr uint32_t kCurrentSlot = 0x190E;    // the slot CODE_23EE51 is running
constexpr uint32_t kOamOffset = 0x18C8;      // that slot's OAM offset
constexpr uint32_t kOamRotation = 0x18C9;    // the OAM rotation's phase (13..0)
constexpr uint32_t kFireballPhase = 0x18A6;  // per slot: the wave fireball's half-wave; a coin's "falling"
constexpr uint32_t kYDirection = 0x1962;     // per slot: 4 moving down, 8 up
constexpr uint32_t kShakeX = 0x199B;         // a flipped enemy's one-frame X shake
constexpr uint32_t kPauseFlag = 0x0076;
constexpr uint32_t kBounceTilePos = 0x1908;  // per bounce sprite: its Layer 1 tile (row << 4 | column)
constexpr uint32_t kLayer1Buffer = 0x7E2000; // the stage's tile buffer CODE_23F85D writes into

// The collected coin (CODE_23EF9B) and the coin's own properties.
constexpr uint8_t kCoinProp = 0x22;            // palette 1, priority 2
constexpr uint8_t kCoinPropInPipe = 0x12;      // priority 1: behind the pipe
constexpr uint8_t kCoinSparkleProp = 0x02;
// CODE_23F256's properties.
constexpr uint8_t kAngryPalette = 0x0C;        // replaces $00 when the sprite is sped up
constexpr uint8_t kPriorityNormal = 0x20;
constexpr uint8_t kPriorityFlipped = 0xA0;     // | Y flip: on its back
constexpr uint8_t kPriorityInPipe = 0x10;
constexpr uint8_t kYFlip = 0x80;
constexpr uint8_t kXFlip = 0x40;
constexpr uint8_t kSpinyFlippedTileIndex = 0x1A; // a flipped Spiny's DATA_21ED95 index
// The POW block (CODE_23F6D9).
constexpr uint8_t kPowY = 0x98;
constexpr uint8_t kPowX = 0x78;
constexpr uint8_t kPowProp = 0x04;
// The bounce sprite (CODE_23F89D) and the tiles its stripe puts back.
constexpr uint8_t kBounceProp = 0x2C;
constexpr uint8_t kBounceTile = 0x80;
constexpr uint8_t kBlockTileTL = 0x02;
constexpr uint8_t kBlockTileTR = 0x03;
constexpr uint8_t kBlockTileBL = 0x12;
constexpr uint8_t kBlockTileBR = 0x13;
constexpr uint8_t kBlankTile = 0xFF;
constexpr uint8_t kBlockTileHigh = 0x18;       // the stripe's property byte
constexpr uint8_t kBlockBufferTile = 0xC1;     // the block's tile in $7E2000
constexpr uint8_t kSize16 = 0x02;
constexpr uint8_t kSize16XHigh = 0x03;
constexpr uint8_t kHiddenY = 0xF0;

constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// CODE_23EC17 ($23EC17; line 43679): Mario against Luigi. More than 8 pixels
// apart in Y, the one below bonks the one above: each gets DATA_21ED1D's Y
// speed unless already moving that way, and on the ground a squish and a
// sound. Closer than that, they push apart in X and face each other.
void LevelEngine::CODE_23EC17() {
    Lda(Ram::BattleMode_MariosYPosLo);
    Sec();
    SbcM(Ram::BattleMode_LuigisYPosLo);
    Php();
    if (!N()) goto CODE_23EC26;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_23EC26:
    Cmp(0x08);
    if (!C()) goto CODE_23EC73;
    LdyImm(0x00);
    Plp();
    if (!C()) goto CODE_23EC30;
    Iny();
CODE_23EC30:
    Lda(kDATA_21ED1D + y);
    AndM(Ram::BattleMode_MariosYSpeed);
    if (N()) goto CODE_23EC51;
    Lda(kDATA_21ED1D + y);
    Sta(Ram::BattleMode_MariosYSpeed);
    Lda(Ram::BattleMode_MariosTileCollisionFlags);
    And(0x04);
    if (Z()) goto CODE_23EC51;
    Lda(kDATA_21ED1D + 0x03 + y);
    Sta(Ram::BattleMode_MariosSquishAnimationTimer);
    Lda(kDATA_21ED1D + 0x06 + y);
    Sta(Ram::Global_SoundCh1);
CODE_23EC51:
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
    return;

CODE_23EC73:
    Plp();
    LdyImm(0x00);
    Lda(Ram::BattleMode_MariosXPosLo);
    CmpM(Ram::BattleMode_LuigisXPosLo);
    if (C()) goto CODE_23EC7F;
    Iny();
CODE_23EC7F:
    // Opposite halves of the screen: the one near an edge is across the wrap.
    EorM(Ram::BattleMode_LuigisXPosLo);
    if (!N()) goto CODE_23EC91;
    LdaImm(0xEF);
    CmpM(Ram::BattleMode_MariosXPosLo);
    if (!C()) goto CODE_23EC90;
    CmpM(Ram::BattleMode_LuigisXPosLo);
    if (C()) goto CODE_23EC91;
CODE_23EC90:
    Iny();
CODE_23EC91:
    Lda(kDATA_21ED19 + y);
    Sta(Ram::BattleMode_MariosXSpeed);
    Lda(kDATA_21ED19 + 0x01 + y);
    Sta(Ram::BattleMode_LuigisXSpeed);
    Tya();
    And(0x01);
    Clc();
    Adc(0x01);
    Sta(Ram::BattleMode_LuigisFacingDirection);
    Eor(0x03);
    Sta(Ram::BattleMode_MariosFacingDirection);
}

// CODE_23ECAC ($23ECAC; line 43757): player X's hitbox into $0000,y..$0003,y
// (Y, height $0E, X, width $08).
void LevelEngine::CODE_23ECAC() {
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    Adc(0x02);
    Sta(0x0000 + y);
    LdaImm(0x0E);
    Sta(0x0002 + y);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x04);
    Sta(0x0001 + y);
    LdaImm(0x08);
    Sta(0x0003 + y);
}

// CODE_23ECC9 ($23ECC9; line 43774): do the boxes at $00-$03 and $04-$07
// overlap? Carry set if they do on both axes ($08 is scratch).
void LevelEngine::CODE_23ECC9() {
    Txa();
    Pha();
    LdxImm(0x01);
CODE_23ECCD:
    Lda(0x04 + x);
    Sec();
    SbcM(0x00 + x);
    Clc();
    AdcM(0x06 + x);
    Sta(0x08);
    Lda(0x02 + x);
    Clc();
    AdcM(0x06 + x);
    CmpM(0x08);
    if (!C()) goto CODE_23ECE3;
    Dex();
    if (!N()) goto CODE_23ECCD;
CODE_23ECE3:
    Pla();
    Tax();
}

// CODE_23ED04 ($23ED04; line 43805): the spawner's clock. Nothing moves
// while $18CB/$18CC or the win timer run; every $20 frames $190D counts up,
// and when it wraps a wall-bouncing fireball comes out; at $A9 = $80 every
// eighth time round ($190C) a wave fireball (CODE_23ED3D); otherwise the
// enemies (CODE_23EDB1).
void LevelEngine::CODE_23ED04() {
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) return;
    IncM(0x00A9);
    Lda(0x00A9);
    And(0x1F);
    if (!Z()) goto CODE_23ED2D;
    IncM(0x190D);
    if (!Z()) goto CODE_23ED2D;
    CODE_23ED3D();
    Txa();
    if (N()) goto CODE_23ED2D;
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(Def::SpriteID_BattleNorSpr05_WallBouncingFireball);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    return;

CODE_23ED2D:
    Lda(0x00A9);
    Cmp(0x80);
    if (!Z()) { CODE_23EDB1(); return; }
    IncM(0x190C);
    Lda(0x190C);
    And(0x07);
    if (!Z()) { CODE_23EDB1(); return; }
    CODE_23ED3D();
}

// CODE_23ED3D ($23ED3D; line 43852): a fireball into the first free slot
// from 6 down: in slots 0-4 (an enemy's) it is dropped at once; otherwise
// a wave fireball at the player $192D picks, from the side $190C picks.
void LevelEngine::CODE_23ED3D() {
    LdxImm(0x06);
    CODE_23EE04();
    Txa();
    if (N()) { CODE_23EDB0(); return; }
    DecM(kSpawnedCount);
    Cpx(0x05);
    if (C()) goto CODE_23ED4F;
    CODE_23F6B3();
    return;

CODE_23ED4F:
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
    LdaImm(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    Sta(kFireballPhase + x);
    CODE_23ED8D();
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    LdaImm(Def::Define_SMAS_Sound0063_FireSpit);
    Sta(Ram::Global_SoundCh3);
}

// CODE_23ED8D ($23ED8D; line 43907): clear sprite X's state.
void LevelEngine::CODE_23ED8D() {
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_YPosHi + x);
    Sta(kFireballPhase + x);
    Sta(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Sta(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    Sta(Ram::BattleNorSpr_Table7E1953 + x);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    Sta(kFreezeTimer + x);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Sta(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    CODE_23EDB0();
}

// CODE_23EDB0 ($23EDB0; line 43920): RTS.
void LevelEngine::CODE_23EDB0() {}

// CODE_23EDB1 ($23EDB1; line 43923): the next enemy, up to five per phase,
// when $A9 is 0 (every 256 frames): its kind from DATA_23ECE6 by the phase
// $199A and the count so far.
void LevelEngine::CODE_23EDB1() {
    Lda(kSpawnedCount);
    Cmp(0x05);
    if (Z()) { CODE_23EDB0(); return; }
    Lda(0x00A9);
    And(0xFF);
    if (!Z()) { CODE_23EDB0(); return; }
    Phx();
    Lda(0x199A);
    Asl();
    Asl();
    AdcM(0x199A);
    AdcM(kSpawnedCount);
    Tax();
    Lda(kDATA_23ECE6 + x);
    Plx();
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23EDD4); i) {
        case 0: CODE_23EE02(); return;
        case 1: CODE_23EDF6(); return;
        case 2: CODE_23EDDA(); return;
        default: DispatchOverrun("DATA_23EDD4", i);
    }
}

// CODE_23EDDA ($23EDDA; line 43948): a crab, angry from the start while
// $1960 lasts.
void LevelEngine::CODE_23EDDA() {
    CODE_23EE02();
    Txa();
    if (N()) return;
    LdaImm(Def::SpriteID_BattleNorSpr02_Crab);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(0x1960);
    if (Z()) return;
    DecM(0x1960);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    CODE_23EE2C();
}

// CODE_23EDF6 ($23EDF6; line 43965): a fighter fly.
void LevelEngine::CODE_23EDF6() {
    CODE_23EE02();
    Txa();
    if (N()) return;
    LdaImm(Def::SpriteID_BattleNorSpr03_FighterFly);
    Sta(Ram::BattleNorSpr_SpriteID + x);
}

// CODE_23EE02 ($23EE02; line 43976): a Spiny, in the first free enemy slot
// (4 down to 0).
void LevelEngine::CODE_23EE02() {
    LdxImm(0x04);
    CODE_23EE04();
}

// CODE_23EE04 ($23EE04; line 43978): ... or from slot X down. X = $FF if
// none is free; otherwise a Spiny coming out of a top pipe, alternating
// sides.
void LevelEngine::CODE_23EE04() {
CODE_23EE04:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23EE0D;
    Dex();
    if (!N()) goto CODE_23EE04;
    return;

CODE_23EE0D:
    IncM(kSpawnedCount);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(Def::SpriteID_BattleNorSpr00_Spiny);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    CODE_23ED8D();
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    CODE_23EE2C();
}

// CODE_23EE2C ($23EE2C; line 43998): the top pipe's X by the count's parity.
void LevelEngine::CODE_23EE2C() {
    Lda(kSpawnedCount);
    And(0x01);
    Tay();
    Lda(kDATA_21ED32 + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    CODE_23EE38();
}

// CODE_23EE38 ($23EE38; line 44004): the walking X speed for side Y -- the
// fast one for the fifth enemy once four are down.
void LevelEngine::CODE_23EE38() {
    Lda(kSpawnedCount);
    Cmp(0x05);
    if (!Z()) goto CODE_23EE4A;
    Lda(Ram::BattleMode_4EnemiesKilledFlag);
    if (Z()) goto CODE_23EE4A;
    Sta(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    Iny();
    Iny();
    Iny();
CODE_23EE4A:
    Lda(kDATA_21ED34 + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_23EE51 ($23EE51; line 44021): every sprite slot, $0B down to 0, with
// its OAM offset rotated one step a frame (DATA_21ED3E).
void LevelEngine::CODE_23EE51() {
    DecM(kOamRotation);
    if (!N()) goto CODE_23EE5B;
    LdaImm(0x0D);
    Sta(kOamRotation);
CODE_23EE5B:
    LdxImm(0x0B);
CODE_23EE5D:
    Stx(kCurrentSlot);
    Txa();
    Clc();
    AdcM(kOamRotation);
    Tay();
    Lda(kDATA_21ED3E + y);
    Sta(kOamOffset);
    CODE_25F805();
    CODE_23EE77();
    Dex();
    if (!N()) goto CODE_23EE5D;
    CODE_23EE76();
}

// CODE_23EE76 ($23EE76; line 44040): RTS.
void LevelEngine::CODE_23EE76() {}

// CODE_23EE77 ($23EE77; line 44043): one slot: its two timers, then its
// status.
void LevelEngine::CODE_23EE77() {
    Lda(kFreezeTimer + x);
    if (Z()) goto CODE_23EE7F;
    DecM(kFreezeTimer + x);
CODE_23EE7F:
    Lda(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    if (Z()) goto CODE_23EE87;
    DecM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
CODE_23EE87:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) { CODE_23EE76(); return; }
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23EE90); i) {
        case 0: CODE_23EE76(); return;
        case 1: CODE_23EE98(); return;
        case 2: CODE_23F605(); return;
        case 3: CODE_23F69D(); return;
        default: DispatchOverrun("DATA_23EE90", i);
    }
}

// CODE_23EE98 ($23EE98; line 44064): status 1, alive. Frozen: only the
// level collision, the flip from below and the drawing (a coin still
// spins). Otherwise its timers, its facing and Y direction from its speeds,
// and its ID's routine.
void LevelEngine::CODE_23EE98() {
    Lda(kFreezeTimer + x);
    OraM(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23EEB3;
    CODE_23EA95();
    CODE_23F1A5();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (Z()) goto CODE_23EEC3;
    CODE_23F22E();
    return;

CODE_23EEB3:
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    if (Z()) goto CODE_23EEBB;
    DecM(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
CODE_23EEBB:
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_23EEC3;
    DecM(Ram::BattleNorSpr_InsidePipeTimer + x);
CODE_23EEC3:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23EECB;
    DecM(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_23EECB:
    LdaImm(0x01);
    Ldy(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_23EED4;
    LdaImm(0x02);
CODE_23EED4:
    Sta(Ram::BattleNorSpr_FacingDirection + x);
    LdaImm(0x04);
    Ldy(Ram::BattleNorSpr_YSpeed + x);
    if (!N()) goto CODE_23EEE0;
    LdaImm(0x08);
CODE_23EEE0:
    Sta(kYDirection + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23EEEA); i) {
        case 0x00: CODE_23F129(); return;  // Spiny
        case 0x01: CODE_23F074(); return;  // unused
        case 0x02: CODE_23F129(); return;  // crab
        case 0x03: CODE_23F08E(); return;  // fighter fly
        case 0x04: CODE_23F79C(); return;  // wave fireball
        case 0x05: CODE_23F79C(); return;  // wall-bouncing fireball
        case 0x06: CODE_23F79C(); return;  // falling fireball
        case 0x07: CODE_23F79C(); return;  // $07-$09: glitched wall-bouncing fireballs
        case 0x08: CODE_23F79C(); return;
        case 0x09: CODE_23F79C(); return;
        case 0x0A: CODE_23EF34(); return;  // unused
        case 0x0B: CODE_23EF9B(); return;  // coin
        case 0x0C: CODE_23EF3A(); return;  // moving card
        case 0x0D: CODE_23EF35(); return;  // stationary card
        case 0x0E: CODE_23EF3A(); return;  // bouncing card
        case 0x0F: CODE_23EF0A(); return;  // kicked block
        default: DispatchOverrun("DATA_23EEEA", i);
    }
}

// CODE_23EF0A ($23EF0A; line 44124): the kicked block: move, fall (to $7D),
// gone past Y $E0.
void LevelEngine::CODE_23EF0A() {
    CODE_23F971();
    CODE_23F977();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_23EF19;
    Cmp(0x7D);
    if (C()) goto CODE_23EF22;
CODE_23EF19:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_23EF22:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) goto CODE_23EF31;
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) goto CODE_23EF31;
    CODE_23F6B3();
    return;

CODE_23EF31:
    CODE_23F22E();
    CODE_23EF34();
}

// CODE_23EF34 ($23EF34; line 44145): RTS.
void LevelEngine::CODE_23EF34() {}

// CODE_23EF35 ($23EF35; line 44150): the stationary card: stopped in X,
// then as the moving one.
void LevelEngine::CODE_23EF35() {
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    CODE_23EF3A();
}

// CODE_23EF3A ($23EF3A; line 44153): the cards: move, fall, turn at a wall
// (not the bouncing one), land (the bouncing one bounces), drawn with the
// frame counter's frame, then the players' contact.
void LevelEngine::CODE_23EF3A() {
    CODE_23F971();
    CODE_23F977();
    CODE_23EA95();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0E_BouncingCard);
    if (Z()) goto CODE_23EF5D;
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    AndM(Ram::BattleNorSpr_FacingDirection + x);
    if (Z()) goto CODE_23EF5D;
    CODE_23F41A();
CODE_23EF5D:
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (Z()) goto CODE_23EF69;
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xF0);
    if (!C()) return;
CODE_23EF69:
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_23EF87;
    CODE_23F197();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0E_BouncingCard);
    if (!Z()) goto CODE_23EF84;
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_23EF84;
    LdaImm(0xDC);
    Sta(Ram::BattleNorSpr_YSpeed + x);
CODE_23EF84:
    CODE_23F1A5();
CODE_23EF87:
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Ldx(kDATA_21ED81 + y);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x06);
    CODE_23F256();
    CODE_23F458();
}

// CODE_23EF9B ($23EF9B; line 44220): the coin. Collected ($18E9 counting
// down from $0F): its sparkle, gone at 1. Otherwise (not paused or frozen)
// the level collision, falling once knocked loose ($18A6, gone past Y $E0),
// the players' contact, and its spin. Drawn in the second OAM half
// ($0100 + $18C8), or while it sparkles in slot 0 or 4 if either is free.
void LevelEngine::CODE_23EF9B() {
    Ldy(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23EFA6;
    Dey();
    if (!Z()) goto CODE_23EFD8;
    CODE_23F6B3();
    return;

CODE_23EFA6:
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    OraM(kPauseFlag);
    OraM(kFreezeTimer + x);
    if (!Z()) goto CODE_23EFD8;
    CODE_23EA95();
    Lda(kFireballPhase + x);
    if (Z()) goto CODE_23EFD2;
    CODE_23F971();
    CODE_23F977();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) goto CODE_23EFD2;
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    return;

CODE_23EFD2:
    CODE_23F458();
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23EFD8:
    Rep(0x30);
    Lda(kOamOffset);
    And(0x00FF);
    Clc();
    Adc(0x0100);
    Tay();
    Sep(0x20);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23F002;
    Lda(Yd(0x00));
    Cmp(kHiddenY);
    if (Z()) goto CODE_23EFFF;
    Lda(Yd(0x04));
    Cmp(kHiddenY);
    if (!Z()) goto CODE_23F002;
    LdyImm(0x0010);
    if (!Z()) goto CODE_23F002;
CODE_23EFFF:
    LdyImm(0x0000);
CODE_23F002:
    // Stage $0B: a coin against a wall is not drawn.
    Lda(Ram::BattleMode_CurrentStage);
    Cmp(0x0B);
    if (!Z()) goto CODE_23F013;
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    if (Z()) goto CODE_23F013;
    Sep(0x10);
    return;

CODE_23F013:
    LdaImm(0x00);
    CmpM(Ram::BattleNorSpr_InsidePipeTimer + x);
    LdaImm(kCoinProp);
    if (C()) goto CODE_23F01E;
    LdaImm(kCoinPropInPipe);
CODE_23F01E:
    Sta(Pr(0x00) + y);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Sta(Yd(0x00) + y);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Sec();
    Sbc(0x04);
    Sta(Xd(0x00) + y);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23F04D;
    // Retail quirk: the SEP #$10 drops Y's high byte, so a sparkle drawn in
    // the second half ($0100 + $18C8) puts its tile, property and size in
    // the first half at $18C8 instead, beside its own X/Y.
    Sep(0x10);
    Lsr();
    And(0x07);
    Tax();
    Lda(kDATA_21ED5D + x);
    Sta(Tl(0x00) + y);
    Ldx(kCurrentSlot);
    LdaImm(kCoinSparkleProp);
    Sta(Pr(0x00) + y);
    Rep(0x10);
    goto CODE_23F065;

CODE_23F04D:
    Phy();
    Sep(0x10);
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    Clc();
    AdcM(kCurrentSlot);
    And(0x03);
    Tay();
    Lda(kDATA_21ED59 + y);
    Rep(0x10);
    Ply();
    Sta(Tl(0x00) + y);
CODE_23F065:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(kSize16);
    Sta(Sz(0x00) + y);
    Sep(0x30);
}

// CODE_23F074 ($23F074; line 44342): move in X -- at DATA_21ED6A's speed
// for its facing while inside a pipe.
void LevelEngine::CODE_23F074() {
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Pha();
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_23F086;
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(kDATA_21ED6A + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
CODE_23F086:
    CODE_23F971();
    Pla();
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_23F08E ($23F08E; line 44358): the fighter fly: hops ($E4 when its
// timer runs out), flaps while in the air, pauses $10 frames on landing.
void LevelEngine::CODE_23F08E() {
    CODE_23F0EF();
    if (Unwound()) return;
    Ldy(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23F09E;
    Dey();
    if (!Z()) goto CODE_23F0B0;
    LdaImm(0xE4);
    Sta(Ram::BattleNorSpr_YSpeed + x);
CODE_23F09E:
    CODE_23F074();
    CODE_23F977();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_23F0AD;
    Cmp(0x40);
    if (C()) goto CODE_23F0B0;
CODE_23F0AD:
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_23F0B0:
    CODE_23EA95();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_23F0C6;
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Clc();
    Adc(0x04);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    CODE_23F0EC();
    return;

CODE_23F0C6:
    Asl();
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (!Z()) goto CODE_23F0D4;
    LdaImm(0x10);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_23F0D4:
    CODE_23F197();
    CODE_23F1A5();
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) { CODE_23F0EC(); return; }
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::Global_FrameCounter);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    CODE_23F0EC();
}

// CODE_23F0EC ($23F0EC; line 44418): JMP CODE_23F18D.
void LevelEngine::CODE_23F0EC() {
    CODE_23F18D();
}

// CODE_23F0EF ($23F0EF; line 44423): the bottom pipes. At the mouth
// ($60 frames inside); past it, back out of a random top pipe, turned to
// walk away from the wall, and the caller's frame ends (PLA / PLA).
void LevelEngine::CODE_23F0EF() {
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xA0);
    if (!C()) return;
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    CmpM(kDATA_21ED64 + y);
    if (!Z()) goto CODE_23F108;
    LdaImm(0x60);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) return;
CODE_23F108:
    CmpM(kDATA_21ED66 + y);
    if (!Z()) return;
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Lda(Ram::Global_RandomByte02);
    And(0x01);
    Tay();
    Lda(kDATA_21ED32 + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    EorM(Ram::BattleNorSpr_XSpeed + x);
    if (!N()) goto CODE_23F126;
    CODE_23F41A();
CODE_23F126:
    DiscardCallerReturn();
}

// CODE_23F129 ($23F129; line 44455): the Spiny and the crab: the pipes,
// move, fall; on the ground the flip from below and the walk cycle (faster
// for the crab, sped up, or in a pipe), and a stored speed back after a
// drop of $10 or more.
void LevelEngine::CODE_23F129() {
    CODE_23F0EF();
    if (Unwound()) return;
    CODE_23F074();
    CODE_23F977();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_23F13B;
    Cmp(0x40);
    if (C()) goto CODE_23F141;
CODE_23F13B:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
CODE_23F141:
    CODE_23EA95();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_23F151;
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    CODE_23F18D();
    return;

CODE_23F151:
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Pha();
    CODE_23F197();
    CODE_23F1A5();
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_23F165;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23F165:
    Lda(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    OraM(Ram::BattleNorSpr_Table7E1953 + x);
    if (Z()) goto CODE_23F170;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23F170:
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_23F17B;
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23F17B:
    Pla();
    Cmp(0x10);
    if (!C()) { CODE_23F18D(); return; }
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    if (Z()) { CODE_23F18D(); return; }
    Sta(Ram::BattleNorSpr_XSpeed + x);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    CODE_23F18D();
}

// CODE_23F18D ($23F18D; line 44513): draw, bump into the other sprites, the
// players' contact.
void LevelEngine::CODE_23F18D() {
    CODE_23F22E();
    CODE_23F358();
    CODE_23F458();
}

// CODE_23F197 ($23F197; line 44521): land: Y onto the tile, Y speed 0.
void LevelEngine::CODE_23F197() {
    Lda(Ram::BattleNorSpr_YPosLo + x);
    And(0xF0);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CODE_23F1A4();
}

// CODE_23F1A4 ($23F1A4; line 44527): RTS.
void LevelEngine::CODE_23F1A4() {}

// CODE_23F1A5 ($23F1A5; line 44532): the flip from below: standing on a
// bumped tile ($C2) or during the POW's quake. A card or coin only hops; a
// calm crab gets angry and faster; anything else flips over (status 1 <->
// 2) -- back on its feet it walks its facing's way. A bumped tile's
// direction also turns it, and it hops ($E0).
void LevelEngine::CODE_23F1A5() {
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) { CODE_23F1A4(); return; }
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) { CODE_23F1A4(); return; }
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (Z()) goto CODE_23F1BB;
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    if (Z()) { CODE_23F22D(); return; }
CODE_23F1BB:
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x00);
    Sta(kFreezeTimer + x);
    Sta(Ram::BattleNorSpr_UnusedFreezeSpriteTimer + x);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0C_MovingCard);
    if (C()) { CODE_23F209(); return; }
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_23F1ED;
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_23F1ED;
    Lda(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    if (!Z()) goto CODE_23F1ED;
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    Lda(Ram::BattleNorSpr_XSpeed + x);
    CODE_23F626();
    CODE_23F204();
    return;

CODE_23F1ED:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Eor(0x03);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) { CODE_23F204(); return; }
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Dey();
    CODE_23EE38();
    LdaImm(0x00);
    if (Z()) { CODE_23F206(); return; }
    CODE_23F204();
}

// CODE_23F204 ($23F204; line 44575): $18E9 = $FF (flipped: the time on its
// back) ...
void LevelEngine::CODE_23F204() {
    LdaImm(0xFF);
    CODE_23F206();
}

// CODE_23F206 ($23F206; line 44577): ... or A.
void LevelEngine::CODE_23F206() {
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    CODE_23F209();
}

// CODE_23F209 ($23F209; line 44579): on a bumped tile hit on one side only,
// walk away from that side (the speed kept in $196F), then the hop.
void LevelEngine::CODE_23F209() {
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (!Z()) goto CODE_23F228;
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_23F228;
    LdyImm(0x01);
    Asl();
    if (!C()) goto CODE_23F21F;
    Dey();
CODE_23F21F:
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    CODE_23EE38();
CODE_23F228:
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CODE_23F22D();
}

// CODE_23F22D ($23F22D; line 44602): RTS.
void LevelEngine::CODE_23F22D() {}

// CODE_23F22E ($23F22E; line 44607): draw sprite X with its ID's tile and
// palette -- a fireball still fading in with DATA_21EDBD's frame.
void LevelEngine::CODE_23F22E() {
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Cpy(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    if (Z()) goto CODE_23F239;
    Cpy(Def::SpriteID_BattleNorSpr05_WallBouncingFireball);
    if (!Z()) goto CODE_23F250;
CODE_23F239:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23F250;
    Lsr();
    Lsr();
    And(0x0F);
    Tay();
    Lda(kDATA_21EDBD + y);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdxImm(0x18);
    LdaImm(0x06);
    CODE_23F256();
    return;

CODE_23F250:
    Ldx(kDATA_21ED81 + y);
    Lda(kDATA_21ED6D + y);
    CODE_23F256();
}

// CODE_23F256 ($23F256; line 44629): draw the current slot's sprite at
// $18C8 in the second OAM half ($0900), palette A, first tile index X:
// hidden below the screen; sped up in the angry palette; behind the pipes
// while in one; on its back (not the Spiny, not while alive) upside down.
void LevelEngine::CODE_23F256() {
    Sta(0x00);
    Stx(0x01);
    Ldx(kCurrentSlot);
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (Z()) goto CODE_23F26A;
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xF0);
    if (C()) goto CODE_23F26A;
    return;

CODE_23F26A:
    Ldy(Ram::BattleNorSpr_SpriteID + x);
    Lda(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    if (Z()) goto CODE_23F276;
    LdaImm(kAngryPalette);
    Sta(0x00);
CODE_23F276:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Sta(0x03);
    LdyImm(kPriorityNormal);
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!C()) goto CODE_23F299;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr03_FighterFly);
    if (Z()) goto CODE_23F299;
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (C()) goto CODE_23F297;
    // A flipped Spiny: its own tile, two pixels lower.
    IncM(0x03);
    IncM(0x03);
    LdaImm(kSpinyFlippedTileIndex);
    Sta(0x01);
CODE_23F297:
    LdyImm(kPriorityFlipped);
CODE_23F299:
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (Z()) goto CODE_23F2A6;
    DecM(0x03);
    DecM(0x03);
    DecM(0x03);
    LdyImm(kPriorityInPipe);
CODE_23F2A6:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (Z()) goto CODE_23F2B8;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr00_Spiny);
    if (Z()) goto CODE_23F2B8;
    Tya();
    Ora(kYFlip);
    Tay();
CODE_23F2B8:
    Sty(0x02);
    Ldy(kOamOffset);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    AdcM(kShakeX);
    Sta(Xd(0x40) + y);
    LdaImm(0x00);
    Sta(kShakeX);
    Lda(0x03);
    Sta(Yd(0x40) + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_23F2EA;
    // The crab faces by its walk cycle.
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    LdyImm(0x00);
    And(0x08);
    if (Z()) goto CODE_23F2E3;
    LdyImm(kXFlip);
CODE_23F2E3:
    Tya();
    Ldy(kOamOffset);
    CODE_23F2F4();
    return;

CODE_23F2EA:
    Lda(Ram::BattleNorSpr_FacingDirection + x);
    Lsr();
    LdaImm(0x00);
    if (!C()) { CODE_23F2F4(); return; }
    LdaImm(kXFlip);
    CODE_23F2F4();
}

// CODE_23F2F4 ($23F2F4; line 44711): the properties (A | $00 | $02), the
// tile (the second frame by the walk cycle; an angry crab always), and a
// copy in the next entry with X bit 8 set when it wraps past X $F1.
void LevelEngine::CODE_23F2F4() {
    OraM(0x00);
    OraM(0x02);
    Sta(Pr(0x40) + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr02_Crab);
    if (!Z()) goto CODE_23F311;
    Lda(Ram::BattleNorSpr02_Crab_IsAngryFlag + x);
    Ldx(0x01);
    And(0x01);
    if (!Z()) goto CODE_23F31A;
    if (Z()) goto CODE_23F31B;  // always
    // CODE_23F30D (LDA #$00 / BRA CODE_23F314) is never reached.

CODE_23F311:
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Ldx(0x01);
    And(0x08);
    if (Z()) goto CODE_23F31B;
CODE_23F31A:
    Inx();
CODE_23F31B:
    Lda(kDATA_21ED95 + x);
    Sta(Tl(0x40) + y);
    Lda(Xd(0x40) + y);
    Cmp(0xF1);
    if (!C()) goto CODE_23F34B;
    Lda(Xd(0x40) + y);
    Sta(Xd(0x41) + y);
    Lda(Yd(0x40) + y);
    Sta(Yd(0x41) + y);
    Lda(Tl(0x40) + y);
    Sta(Tl(0x41) + y);
    Lda(Pr(0x40) + y);
    Sta(Pr(0x41) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(kSize16XHigh);
    Sta(Sz(0x41) + y);
    goto CODE_23F34F;

CODE_23F34B:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_23F34F:
    LdaImm(kSize16);
    Sta(Sz(0x40) + y);
    CODE_23F354();
}

// CODE_23F354 ($23F354; line 44766): X = the current slot.
void LevelEngine::CODE_23F354() {
    Ldx(kCurrentSlot);
}

// CODE_23F358 ($23F358; line 44772): on alternate frames per slot, sprite X
// against every lower slot.
void LevelEngine::CODE_23F358() {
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
CODE_23F368:
    CODE_23F370();
    DecM(0x0F);
    if (!N()) goto CODE_23F368;
}

// CODE_23F370 ($23F370; line 44791): sprite X against sprite $0F (neither a
// fireball, both alive or flipped, neither in a pipe, not both just bumped):
// two walkers touching on the ground both turn to walk apart; a walker is
// frozen $10 frames with the bump pose, and neither bumps again for $28.
void LevelEngine::CODE_23F370() {
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_SpriteID + y);
    Cmp(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    if (Z()) { CODE_23F354(); return; }
    Cmp(Def::SpriteID_BattleNorSpr05_WallBouncingFireball);
    if (Z()) { CODE_23F354(); return; }
    Lda(Ram::BattleNorSpr_CurrentStatus + y);
    if (Z()) { CODE_23F354(); return; }
    Cmp(0x03);
    if (C()) { CODE_23F416(); return; }
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    OraM(Ram::BattleNorSpr_InsidePipeTimer + y);
    if (Z()) goto CODE_23F391;
    CODE_23F416();
    return;

CODE_23F391:
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    if (Z()) goto CODE_23F39B;
    Lda(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    if (!Z()) { CODE_23F416(); return; }
CODE_23F39B:
    Ldx(0x0F);
    LdyImm(0x04);
    CODE_23F432();
    Ldx(kCurrentSlot);
    LdyImm(0x00);
    CODE_23F432();
    CODE_23ECC9();
    if (!C()) { CODE_23F416(); return; }
    Ldy(0x0F);
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    AndM(Ram::BattleNorSpr_TileCollisionFlags + y);
    And(0x04);
    if (Z()) { CODE_23F416(); return; }
    Lda(kFreezeTimer + x);
    if (!Z()) goto CODE_23F3E5;
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + x);
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) goto CODE_23F3D6;
    LdaImm(0x10);
    Sta(kFreezeTimer + x);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23F3D6:
    Lda(Ram::BattleNorSpr_XPosLo + x);
    CmpM(Ram::BattleNorSpr_XPosLo + y);
    Ror();
    EorM(Ram::BattleNorSpr_XSpeed + x);
    if (N()) goto CODE_23F3E5;
    CODE_23F41A();
CODE_23F3E5:
    Lda(kFreezeTimer + y);
    if (!Z()) { CODE_23F416(); return; }
    LdaImm(0x28);
    Sta(Ram::BattleNorSpr_DisableSpriteCollisionTimer + y);
    Lda(Ram::BattleNorSpr_CurrentStatus + y);
    Cmp(0x01);
    if (!Z()) goto CODE_23F400;
    LdaImm(0x10);
    Sta(kFreezeTimer + y);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + y);
CODE_23F400:
    Lda(Ram::BattleNorSpr_XPosLo + y);
    CmpM(Ram::BattleNorSpr_XPosLo + x);
    Ror();
    EorM(Ram::BattleNorSpr_XSpeed + y);
    if (N()) goto CODE_23F411;
    Ldx(0x0F);
    CODE_23F41A();
CODE_23F411:
    Ldy(0x0F);
    Ldx(kCurrentSlot);
    CODE_23F416();
}

// CODE_23F416 ($23F416; line 44868): X = the current slot.
void LevelEngine::CODE_23F416() {
    Ldx(kCurrentSlot);
}

// CODE_23F41A ($23F41A; line 44874): negate sprite X's X speed.
void LevelEngine::CODE_23F41A() {
    Lda(Ram::BattleNorSpr_XSpeed + x);
    Eor(0xFF);
    Clc();
    Adc(0x01);
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_23F426 ($23F426; line 44884): Y = 1 if sprite X is right of player
// Y (with the caller's carry in the subtraction), else 0.
void LevelEngine::CODE_23F426() {
    Lda(Ram::BattleMode_MariosXPosLo + y);
    LdyImm(0x00);
    SbcM(Ram::BattleNorSpr_XPosLo + x);
    if (!N()) return;
    Iny();
}

// CODE_23F432 ($23F432; line 44895): sprite X's hitbox into $0000,y..
// (Y + 6, height 4, X + 2, width $0C -- 5 for a coin or card).
void LevelEngine::CODE_23F432() {
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Clc();
    Adc(0x06);
    Sta(0x0000 + y);
    LdaImm(0x04);
    Sta(0x0002 + y);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Clc();
    Adc(0x02);
    Sta(0x0001 + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    LdaImm(0x0C);
    if (!C()) goto CODE_23F454;
    LdaImm(0x05);
CODE_23F454:
    Sta(0x0003 + y);
    CODE_23F457();
}

// CODE_23F457 ($23F457; line 44913): RTS.
void LevelEngine::CODE_23F457() {}

// CODE_23F458 ($23F458; line 44918): the players' contact with sprite X, on
// alternate frames per slot, while both players are playing (state 1 or 3)
// and it is not in a pipe (a falling fireball always).
void LevelEngine::CODE_23F458() {
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x03);
    if (Z()) goto CODE_23F463;
    Cmp(0x01);
    if (!Z()) { CODE_23F457(); return; }
CODE_23F463:
    Lda(Ram::BattleMode_LuigisState);
    Cmp(0x03);
    if (Z()) goto CODE_23F46E;
    Cmp(0x01);
    if (!Z()) { CODE_23F457(); return; }
CODE_23F46E:
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) { CODE_23F457(); return; }
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr06_FallingFireball);
    if (Z()) goto CODE_23F481;
    Lda(Ram::BattleNorSpr_InsidePipeTimer + x);
    if (!Z()) { CODE_23F457(); return; }
CODE_23F481:
    LdaImm(0x01);
    Sta(0x0F);
    CODE_23F485();
}

// CODE_23F485 ($23F485; line 44944): player $0F (1 then 0; state 1 and not
// flashing) against sprite X: a card, a coin (five in all wins the round),
// or an enemy -- alive it kills the player, flipped it is kicked.
void LevelEngine::CODE_23F485() {
    Ldx(0x0F);
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x01);
    if (!Z()) goto CODE_23F493;
    Lda(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    if (Z()) goto CODE_23F496;
CODE_23F493:
    CODE_23F559();
    return;

CODE_23F496:
    LdyImm(0x04);
    CODE_23ECAC();
    LdyImm(0x00);
    Ldx(kCurrentSlot);
    CODE_23F432();
    CODE_23ECC9();
    Ldy(0x0F);
    if (!C()) goto CODE_23F493;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr0C_MovingCard);
    if (!C()) goto CODE_23F4B4;
    CODE_23F5D3();
    return;

CODE_23F4B4:
    Cmp(Def::SpriteID_BattleNorSpr0B_Coin);
    if (!Z()) { CODE_23F4FC(); return; }
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x0F);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Lda(Ram::BattleMode_MariosCoinCount + y);
    Clc();
    Adc(0x01);
    Sta(Ram::BattleMode_MariosCoinCount + y);
    Lda(Ram::BattleMode_MariosCoinCount);
    Clc();
    AdcM(Ram::BattleMode_LuigisCoinCount);
    Cmp(0x05);
    if (!Z()) { CODE_23F4F8(); return; }
    CODE_23F4D6();
}

// CODE_23F4D6 ($23F4D6; line 44984): the round is over: every slot frozen,
// the winner ($078C: 1 Mario, 2 Luigi, by coins) and the victory music.
void LevelEngine::CODE_23F4D6() {
    LdyImm(0x0B);
    LdaImm(0xFF);
CODE_23F4DA:
    Sta(kFreezeTimer + y);
    Dey();
    if (!N()) goto CODE_23F4DA;
    LdyImm(0x01);
    Lda(Ram::BattleMode_MariosCoinCount);
    CmpM(Ram::BattleMode_LuigisCoinCount);
    if (!C()) goto CODE_23F4EB;
    Iny();
CODE_23F4EB:
    Sty(0x078C);
    LdaImm(0xC0);
    Sta(Ram::BattleMode_PlayerHasWonTimer);
    LdaImm(Def::LevelMusic_Victory);
    Sta(Ram::Global_MusicCh1);
    CODE_23F4F8();
}

// CODE_23F4F8 ($23F4F8; line 45002): the coin/kill counts' display.
void LevelEngine::CODE_23F4F8() {
    CODE_23E161();
}

// CODE_23F4FC ($23F4FC; line 45006): an enemy. Alive, it kills player Y:
// every slot frozen, the other player wins, the death music and hop, and
// the enemy turns to face its victim (a fireball does not). Flipped:
// CODE_23F564.
void LevelEngine::CODE_23F4FC() {
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    Cmp(0x01);
    if (!Z()) { CODE_23F564(); return; }
    LdyImm(0x0B);
    LdaImm(0xFF);
CODE_23F507:
    Sta(kFreezeTimer + y);
    Dey();
    if (!N()) goto CODE_23F507;
    Lda(0x0F);
    Eor(0x01);
    Tay();
    LdaImm(0xFE);
    Sta(Ram::BattleMode_PlayerHasWonTimer);
    Ldy(0x0F);
    LdaImm(0x02);
    Sta(0x078C);
    Cpy(0x01);
    if (Z()) goto CODE_23F527;
    LdaImm(0x01);
    Sta(0x078C);
CODE_23F527:
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Sta(Ram::BattleMode_MariosDeathFreezeTimer + y);
    LdaImm(Def::LevelMusic_MarioDied);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x02);
    Sta(Ram::BattleMode_MariosState + y);
    LdaImm(0xD0);
    Sta(Ram::BattleMode_MariosYSpeed + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    if (Z()) goto CODE_23F551;
    Cmp(Def::SpriteID_BattleNorSpr05_WallBouncingFireball);
    if (Z()) goto CODE_23F551;
    CODE_23F426();
    Iny();
    Tya();
    Sta(Ram::BattleNorSpr_FacingDirection + x);
CODE_23F551:
    Ldx(kCurrentSlot);
    // CODE_23F555 (DEY / JSR CODE_23EE38, falling into CODE_23F559) is
    // never reached.
}

// CODE_23F559 ($23F559; line 45058): the next player, then X = the slot.
void LevelEngine::CODE_23F559() {
    DecM(0x0F);
    if (N()) goto CODE_23F560;
    CODE_23F485();
    return;

CODE_23F560:
    Ldx(kCurrentSlot);
}

// CODE_23F564 ($23F564; line 45067): kick a flipped enemy away from player
// Y ($E0 hop, status 3), a point for the kicker; the fourth one speeds the
// last walker up, the fifth ends the round.
void LevelEngine::CODE_23F564() {
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::BattleMode_MariosXSpeed + y);
    LdyImm(0x00);
    Cmp(0x00);
    if (N()) goto CODE_23F573;
    Iny();
CODE_23F573:
    Lda(kDATA_21EDCD + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Ldy(0x0F);
    LdaImm(0x03);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(0xE0);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdaImm(0x0C);
    Sta(Ram::BattleMode_MariosKickAnimationTimer + y);
    Lda(Ram::BattleMode_MariosCoinCount + y);
    Clc();
    Adc(0x01);
    Sta(Ram::BattleMode_MariosCoinCount + y);
    Lda(Ram::BattleMode_MariosCoinCount);
    Clc();
    AdcM(Ram::BattleMode_LuigisCoinCount);
    Cmp(0x05);
    if (Z()) goto CODE_23F5C2;
    Cmp(0x04);
    if (!Z()) goto CODE_23F5C5;
    IncM(Ram::BattleMode_4EnemiesKilledFlag);
    LdxImm(0x04);
CODE_23F5A7:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23F5B0;
    Cmp(0x03);
    if (!C()) goto CODE_23F5B5;
CODE_23F5B0:
    Dex();
    if (!N()) goto CODE_23F5A7;
    if (N()) goto CODE_23F5C5;

CODE_23F5B5:
    Lda(Ram::BattleNorSpr_XSpeed + x);
    CODE_23F626();
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    if (!Z()) goto CODE_23F5C5;
CODE_23F5C2:
    CODE_23F4D6();
CODE_23F5C5:
    Ldx(kCurrentSlot);
    Ldy(0x0F);
    LdaImm(0x05);
    Sta(0x00BC + y);
    CODE_23E161();
}

// CODE_23F5D3 ($23F5D3; line 45128): a card (not while it is still in its
// $18E9 delay): gone, and pushed into player $0F's card slots.
void LevelEngine::CODE_23F5D3() {
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (!Z()) return;
    CODE_23F6B3();
    LdaImm(Def::Define_SMAS_Sound0060_MidwayPoint);
    Sta(Ram::Global_SoundCh1);
    Ldy(0x0F);
    LdaImm(0x40);
    Sta(0x1989 + y);
    LdyImm(0x00);
    Lda(0x0F);
    if (Z()) goto CODE_23F5EF;
    LdyImm(IndividualPlayerData::Stride);
CODE_23F5EF:
    Lda(IndividualPlayerData::CardSlots(0) + 0x01 + y);
    Sta(IndividualPlayerData::CardSlots(0) + 0x02 + y);
    Lda(IndividualPlayerData::CardSlots(0) + y);
    Sta(IndividualPlayerData::CardSlots(0) + 0x01 + y);
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_BattleNorSpr0C_MovingCard - 0x01);
    Sta(IndividualPlayerData::CardSlots(0) + y);
}

// CODE_23F605 ($23F605; line 45155): status 2, flipped on its back. The
// time runs down (every other frame), shaking toward the end, then it is
// back on its feet (status 1) at the speed it had, one band faster.
void LevelEngine::CODE_23F605() {
    Lda(kFreezeTimer + x);
    if (!Z()) { CODE_23F684(); return; }
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (!Z()) { CODE_23F647(); return; }
    CODE_23F22E();
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    Lda(Ram::BattleNorSpr_StoredXSpeed + x);
    Pha();
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_StoredXSpeed + x);
    Pla();
    CODE_23F626();
}

// CODE_23F626 ($23F626; line 45170): sprite X's X speed from A: its band
// (under $0A, under $0C, faster) one step up, its sign kept (DATA_21EDD5).
void LevelEngine::CODE_23F626() {
    Php();
    if (!N()) goto CODE_23F62E;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_23F62E:
    LdyImm(0x00);
    Cmp(0x0A);
    if (!C()) goto CODE_23F636;
    Iny();
    Iny();
CODE_23F636:
    Cmp(0x0C);
    if (!C()) goto CODE_23F63C;
    Iny();
    Iny();
CODE_23F63C:
    Plp();
    if (!N()) goto CODE_23F640;
    Iny();
CODE_23F640:
    Lda(kDATA_21EDD5 + y);
    Sta(Ram::BattleNorSpr_XSpeed + x);
}

// CODE_23F647 ($23F647; line 45196): the time on its back.
void LevelEngine::CODE_23F647() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_23F650;
    DecM(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_23F650:
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Cmp(0x60);
    if (C()) goto CODE_23F66C;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21EDCF + y);
    if (Z()) goto CODE_23F66C;
    IncM(kShakeX);
    LdaImm(0x08);
    Sta(Ram::BattleNorSpr_AnimationFrameCounter + x);
CODE_23F66C:
    CODE_23EA95();
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_23F681;
    CODE_23F197();
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    CODE_23F1A5();
CODE_23F681:
    CODE_23F687();
    CODE_23F684();
}

// CODE_23F684 ($23F684; line 45228): JMP CODE_23F18D.
void LevelEngine::CODE_23F684() {
    CODE_23F18D();
}

// CODE_23F687 ($23F687; line 45231): move sprite X and fall (to $40).
void LevelEngine::CODE_23F687() {
    CODE_23F971();
    CODE_23F977();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    if (N()) goto CODE_23F696;
    Cmp(0x40);
    if (C()) return;
CODE_23F696:
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
}

// CODE_23F69D ($23F69D; line 45257): status 3, kicked: it falls off the
// screen, its X speed easing off every other frame; gone past Y $E0.
void LevelEngine::CODE_23F69D() {
    Lda(Ram::BattleNorSpr_SpeedUpAnimationFlag + x);
    if (!Z()) goto CODE_23F6A7;
    Lda(kFreezeTimer + x);
    if (!Z()) { CODE_23F6D5(); return; }
CODE_23F6A7:
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) { CODE_23F6B9(); return; }
    Lda(Ram::BattleNorSpr_YPosHi + x);
    if (!Z()) { CODE_23F6B9(); return; }
    CODE_23F6B3();
}

// CODE_23F6B3 ($23F6B3; line 45268): sprite X is gone.
void LevelEngine::CODE_23F6B3() {
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
}

// CODE_23F6B9 ($23F6B9; line 45273): the kicked sprite's fall.
void LevelEngine::CODE_23F6B9() {
    CODE_23F687();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) { CODE_23F6D5(); return; }
    Lda(Ram::BattleNorSpr_XSpeed + x);
    if (Z()) { CODE_23F6D5(); return; }
    if (N()) goto CODE_23F6D2;
    DecM(Ram::BattleNorSpr_XSpeed + x);
    DecM(Ram::BattleNorSpr_XSpeed + x);
CODE_23F6D2:
    IncM(Ram::BattleNorSpr_XSpeed + x);
    CODE_23F6D5();
}

// CODE_23F6D5 ($23F6D5; line 45310): JMP CODE_23F22E.
void LevelEngine::CODE_23F6D5() {
    CODE_23F22E();
}

// CODE_23F6D8 ($23F6D8; line 45315): RTS.
void LevelEngine::CODE_23F6D8() {}

// CODE_23F6D9 ($23F6D9; line 45318): the POW block: the quake's Layer 1
// shake, the block (until its third hit) drawn shrinking, and each player
// against it.
void LevelEngine::CODE_23F6D9() {
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    Sta(0x00);
    if (Z()) goto CODE_23F6ED;
    DecM(Ram::BattleMode_POWBlockQuakeTimer);
    Lsr();
    And(0x03);
    Tay();
    Lda(kDATA_21EDDD + y);
    Sta(0x0216);
CODE_23F6ED:
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Cmp(0x03);
    if (Z()) { CODE_23F6D8(); return; }
    LdaImm(kPowY);
    Sec();
    SbcM(0x0216);
    Sta(Yd(0x08));
    LdaImm(kPowX);
    Sta(Xd(0x08));
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Tay();
    Lda(kDATA_21EDE1 + y);
    Sta(Tl(0x08));
    LdaImm(kPowProp);
    Sta(Pr(0x08));
    LdaImm(kSize16);
    Sta(Sz(0x08));
    LdxImm(0x01);
    CODE_23F718();
}

// CODE_23F718 ($23F718; line 45347): player X (1 then 0) against the POW
// block: landing on it stands him on top; jumping into it from below hits
// it (the quake, the sound, the player stopped under it).
void LevelEngine::CODE_23F718() {
CODE_23F718:
    Lda(Ram::BattleMode_POWBlockHitCounter);
    Cmp(0x03);
    if (Z()) goto CODE_23F795;
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x01);
    if (!Z()) goto CODE_23F795;
    LdyImm(0x00);
    CODE_23ECAC();
    LdaImm(kPowY);
    Sta(0x04);
    LdaImm(kPowX);
    Sta(0x05);
    LdaImm(0x10);
    Sta(0x07);
    Ldy(Ram::BattleMode_POWBlockHitCounter);
    Sec();
    SbcM(kDATA_21EDE4 + y);
    Sta(0x06);
    CODE_23ECC9();
    if (!C()) goto CODE_23F795;
    Ldy(Ram::BattleMode_POWBlockHitCounter);
    Lda(kDATA_21EDE4 + y);
    Sta(0x193F + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sec();
    SbcM(0x193F + x);
    Cmp(0x8D);
    if (C()) goto CODE_23F765;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_23F795;
    LdaImm(0x04);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (Z()) goto CODE_23F795;  // never: A = 4
CODE_23F765:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    AdcM(0x193F + x);
    Cmp(0xA1);
    if (!C()) goto CODE_23F795;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_23F795;
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    IncM(Ram::BattleMode_POWBlockHitCounter);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0xA9);
    Sec();
    SbcM(0x193F + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    LdaImm(0x08);
    Sta(0x18B7 + x);
    LdaImm(0x10);
    Sta(Ram::BattleMode_POWBlockQuakeTimer);
CODE_23F795:
    Dex();
    if (N()) return;
    goto CODE_23F718;
}

// CODE_23F79C ($23F79C; line 45412): the fireballs ($04-$09). $18E9 set:
// fading in (drawn) or, at $20, gone. Otherwise drawn (flickering its flips
// every $10 frames), the wave fireball turning into its wave at the
// arena's edge, the players' contact, the level collision (a bumped tile
// or the POW's quake stops it for $40), then its movement.
void LevelEngine::CODE_23F79C() {
    Lda(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    if (Z()) goto CODE_23F7AB;
    Cmp(0x20);
    if (!Z()) { CODE_23F22E(); return; }
    CODE_23F6B3();
    return;

CODE_23F7AB:
    CODE_23F22E();
    Ldy(kOamOffset);
    Lda(Ram::BattleNorSpr_AnimationFrameCounter + x);
    And(0x10);
    if (Z()) goto CODE_23F7C0;
    Lda(Pr(0x40) + y);
    Eor(kYFlip | kXFlip);
    Sta(Pr(0x40) + y);
CODE_23F7C0:
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    IncM(Ram::BattleNorSpr_AnimationFrameCounter + x);
    Ldy(Ram::BattleNorSpr_FacingDirection + x);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    CmpM(kDATA_21EDEA + y);
    if (!Z()) goto CODE_23F7DD;
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    if (!Z()) goto CODE_23F7DD;
    LdaImm(0x40);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_23F7DD:
    CODE_23F458();
    CODE_23EA95();
    Lda(Ram::BattleMode_POWBlockQuakeTimer);
    if (!Z()) goto CODE_23F7EF;
    Lda(Ram::BattleNorSpr_TileSpritesFeetAreTouching + x);
    Cmp(0xC2);
    if (!Z()) goto CODE_23F7F4;
CODE_23F7EF:
    LdaImm(0x40);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
CODE_23F7F4:
    Lda(Ram::BattleNorSpr_SpriteID + x);
    Cmp(Def::SpriteID_BattleNorSpr04_WaveMotionFireball);
    if (!Z()) goto CODE_23F81A;
    CODE_23F971();
    CODE_23F977();
    Lda(kFireballPhase + x);
    And(0x01);
    Tay();
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21EDE7 + y);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    // DATA_21EDE9 is one byte: half-wave 1 compares against DATA_21EDEA's
    // first byte.
    CmpM(kDATA_21EDE9 + y);
    if (!Z()) return;
    IncM(kFireballPhase + x);
    return;

CODE_23F81A:
    Cmp(Def::SpriteID_BattleNorSpr06_FallingFireball);
    if (Z()) { CODE_23F847(); return; }
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x03);
    AndM(Ram::BattleNorSpr_FacingDirection + x);
    if (Z()) goto CODE_23F82B;
    CODE_23F41A();
CODE_23F82B:
    Lda(Ram::BattleNorSpr_TileCollisionFlags + x);
    And(0x0C);
    AndM(kYDirection + x);
    if (Z()) { CODE_23F840(); return; }
    Lda(Ram::BattleNorSpr_YSpeed + x);
    Eor(0xFF);
    Clc();
    Adc(0x01);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CODE_23F840();
}

// CODE_23F840 ($23F840; line 45515): move sprite X in X and Y.
void LevelEngine::CODE_23F840() {
    CODE_23F971();
    CODE_23F977();
}

// CODE_23F847 ($23F847; line 45520): the falling fireball: move, fall, gone
// past Y $E0.
void LevelEngine::CODE_23F847() {
    CODE_23F840();
    IncM(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_YSpeed + x);
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Cmp(0xE0);
    if (!C()) return;
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
}

// CODE_23F85D ($23F85D; line 45541): the two bounce sprites (a bumped
// block): at $0E its tiles are blanked in the stripe, at 1 put back (and
// its $7E2000 tile restored); drawn meanwhile.
void LevelEngine::CODE_23F85D() {
    LdxImm(0x01);
CODE_23F85F:
    Stx(kCurrentSlot);
    Txa();
    Clc();
    AdcM(kOamRotation);
    Tay();
    Lda(kDATA_21ED4A + y);
    Sta(kOamOffset);
    Lda(Ram::BattleBounceSpr_DespawnTimer + x);
    if (Z()) goto CODE_23F899;
    Pha();
    Cmp(0x0E);
    if (!Z()) goto CODE_23F87B;
    CODE_23F8F0();
CODE_23F87B:
    Pla();
    Cmp(0x01);
    if (!Z()) goto CODE_23F896;
    CODE_23F8DD();
    // `LDA.b #$7E2000` assembles to #$00.
    LdaImm(static_cast<uint8_t>(kLayer1Buffer));
    Sta(0x2E);
    LdaImm(static_cast<uint8_t>(kLayer1Buffer >> 8));
    Sta(0x2F);
    LdaImm(static_cast<uint8_t>(kLayer1Buffer >> 16));
    Sta(0x30);
    Ldy(kBounceTilePos + x);
    LdaImm(kBlockBufferTile);
    StaLongY(0x2E);
CODE_23F896:
    CODE_23F89D();
CODE_23F899:
    Dex();
    if (!N()) goto CODE_23F85F;
}

// CODE_23F89D ($23F89D; line 45580): bounce sprite X: rise and fall (not
// while paused, frozen or won), and its tile.
void LevelEngine::CODE_23F89D() {
    Lda(kPauseFlag);
    OraM(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) goto CODE_23F8BA;
    DecM(Ram::BattleBounceSpr_DespawnTimer + x);
    CODE_23F96B();
    Lda(Ram::BattleBounceSpr_YSpeed + x);
    Clc();
    Adc(0x05);
    Sta(Ram::BattleBounceSpr_YSpeed + x);
CODE_23F8BA:
    Ldy(kOamOffset);
    Lda(Ram::BattleBounceSpr_XPosLo + x);
    Sta(Xd(0x40) + y);
    Lda(Ram::BattleBounceSpr_YPosLo + x);
    Sta(Yd(0x40) + y);
    LdaImm(kBounceProp);
    Sta(Pr(0x40) + y);
    LdaImm(kBounceTile);
    Sta(Tl(0x40) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(kSize16);
    Sta(Sz(0x40) + y);
}

// CODE_23F8DD ($23F8DD; line 45612): the block's four tiles back ...
void LevelEngine::CODE_23F8DD() {
    LdaImm(kBlockTileTL);
    Sta(0x0C);
    LdaImm(kBlockTileTR);
    Sta(0x0D);
    LdaImm(kBlockTileBL);
    Sta(0x0E);
    LdaImm(kBlockTileBR);
    Sta(0x0F);
    CODE_23F8FA();
}

// CODE_23F8F0 ($23F8F0; line 45623): ... or blank ...
void LevelEngine::CODE_23F8F0() {
    LdaImm(kBlankTile);
    Sta(0x0C);
    Sta(0x0D);
    Sta(0x0E);
    Sta(0x0F);
    CODE_23F8FA();
}

// CODE_23F8FA ($23F8FA; line 45629): ... as a stripe: two rows of two tiles
// at bounce sprite X's Layer 1 tile ($1908), in the $0800 tilemap.
void LevelEngine::CODE_23F8FA() {
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x08);
    Sta(0x03);
    Lda(kBounceTilePos + x);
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
    Sta(StripeImageUploadTable::HighByte(0x00) + y);
    Clc();
    Adc(0x20);
    Sta(StripeImageUploadTable::HighByte(0x04) + y);
    Lda(0x03);
    And(0xDF);
    Sta(StripeImageUploadTable::LowByte(0x00) + y);
    Sta(StripeImageUploadTable::LowByte(0x04) + y);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(0x01) + y);
    Sta(StripeImageUploadTable::LowByte(0x05) + y);
    LdaImm(0x03);
    Sta(StripeImageUploadTable::HighByte(0x01) + y);
    Sta(StripeImageUploadTable::HighByte(0x05) + y);
    Lda(0x0C);
    Sta(StripeImageUploadTable::LowByte(0x02) + y);
    Lda(0x0D);
    Sta(StripeImageUploadTable::LowByte(0x03) + y);
    Lda(0x0E);
    Sta(StripeImageUploadTable::LowByte(0x06) + y);
    Lda(0x0F);
    Sta(StripeImageUploadTable::LowByte(0x07) + y);
    LdaImm(kBlockTileHigh);
    Sta(StripeImageUploadTable::HighByte(0x02) + y);
    Sta(StripeImageUploadTable::HighByte(0x03) + y);
    Sta(StripeImageUploadTable::HighByte(0x06) + y);
    Sta(StripeImageUploadTable::HighByte(0x07) + y);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0x08) + y);
    Sta(StripeImageUploadTable::HighByte(0x08) + y);
    Tya();
    Clc();
    Adc(0x10);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_23F96B ($23F96B; line 45684): bounce sprite X's Y by its speed ...
void LevelEngine::CODE_23F96B() {
    Txa();
    Clc();
    Adc(0x0F);
    if (!N()) { CODE_23F97B(); return; }
    CODE_23F971();
}

// CODE_23F971 ($23F971; line 45689): ... sprite X's X ...
void LevelEngine::CODE_23F971() {
    Txa();
    Clc();
    Adc(0x13);
    if (!N()) { CODE_23F97B(); return; }
    CODE_23F977();
}

// CODE_23F977 ($23F977; line 45694): ... sprite X's Y ...
void LevelEngine::CODE_23F977() {
    Txa();
    Clc();
    Adc(0x02);
    CODE_23F97B();
}

// CODE_23F97B ($23F97B; line 45698): ... through CODE_23F98F, then X = the
// current slot.
void LevelEngine::CODE_23F97B() {
    Tax();
    CODE_23F98F();
    Ldx(kCurrentSlot);
}

// CODE_23F983 ($23F983; line 45704): player X's X by its speed.
void LevelEngine::CODE_23F983() {
    Txa();
    Clc();
    Adc(0x11);
    Tax();
    CODE_23F98F();
    Ldx(kCurrentSlot);
}

// CODE_23F98F ($23F98F; line 45713): position X += speed X (4.4 fixed
// point, sign-extended into the high byte for the Y fields, X < $11).
void LevelEngine::CODE_23F98F() {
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
    if (!C()) goto CODE_23F9AE;
    Ora(0xF0);
    Dey();
CODE_23F9AE:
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

// CODE_23F9C3 ($23F9C3; line 45751): while paused, the PAUSE letters (ten
// 8x8 tiles from bank $23's tables) in OAM entries $0C-$15.
void LevelEngine::CODE_23F9C3() {
    Lda(kPauseFlag);
    if (Z()) return;
    Phb();
    Phk(0x23);
    Plb();
    LdyImm(0x00);
    Rep(0x30);
    LdaImm(kDATA_23FA17);
    Sta(Ram::Global_ScratchRAM00);
    LdaImm(kDATA_23FA2B);
    Sta(Ram::Global_ScratchRAM02);
    LdaImm(0x0028);
    Sta(Ram::Global_ScratchRAM04);
    CODE_23F9E8();
    Sep(0x30);
    Plb();
}

// CODE_23F9E8 ($23F9E8; line 45773): one letter per 4 bytes of Y up to $04:
// X/Y from ($00), tile/properties from ($02), 8x8 (16-bit A and X/Y).
void LevelEngine::CODE_23F9E8() {
CODE_23F9E8:
    Lda(Ind(0x00));
    Sta(Xd(0x0C) + y);
    Lda(Ind(0x02));
    Sta(Tl(0x0C) + y);
    IncM(Ram::Global_ScratchRAM00);
    IncM(Ram::Global_ScratchRAM00);
    IncM(Ram::Global_ScratchRAM02);
    IncM(Ram::Global_ScratchRAM02);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x30);
    LdaImm(0x00);
    Sta(Sz(0x0C) + y);
    Rep(0x30);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    CpyM(Ram::Global_ScratchRAM04);
    if (!Z()) goto CODE_23F9E8;
}

} // namespace Games::SMB3
