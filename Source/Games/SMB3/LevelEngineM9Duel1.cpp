// The map's 2-player duel (M9, $23E000-$23EBDD): CODE_23E190 and what it reaches in
// bank $23 -- the classic Mario Bros. battle two players start by meeting on
// the 2-player map (CODE_2086C5 loads a tileset-$12 stage, CODE_209473 runs
// this every frame). Register-level LevelEngine members, one per listing
// routine: the pause, the stage's first frame and per-stage dispatch, the
// card bonus and its popup, the card row on the status line, the coin stripe,
// the two players' state machine (the respawn, the ground physics, the
// climb, the death fall), their poses and drawing, and the tile probe against
// the stage's tile map at $7E2000 (bumping a block from below, kicking a
// block on stage $0B).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (banks $21 and $23 sit at their names).
// Every routine runs with DB = $21. The USA build takes the *else* arm of
// every `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E)` conditional here (the *if*
// arms are PAL's 50 Hz speed-ups, and CODE_23FAF3/CODE_23FB01 exist only
// there).
//
// No routine here ends `PLA / PLA / RTS`. CODE_23E307 (line 42266) has no
// caller and is not translated. CODE_23EA0F and CODE_23EA61 had no member
// (Tools/Smb3Index/routines.py stops at the PAL arm's RTS inside
// CODE_23E864 and never sees their JSRs): declared at the end of
// LevelEngineRoutines.inc, "added by M9duel1".

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21 (DB = $21).
constexpr uint32_t kDATA_21EC57 = 0x21EC57;  // the tile a map byte $FE/$FF reads as (by bit 0)
constexpr uint32_t kDATA_21EC5A = 0x21EC5A;  // the lives a card set pays, per set bits - 1
constexpr uint32_t kDATA_21EC62 = 0x21EC62;  // ... its sound (ORed in: see CODE_23E00E)
constexpr uint32_t kDATA_21EC6A = 0x21EC6A;  // ... its popup's starting rise
constexpr uint32_t kDATA_21EC72 = 0x21EC72;  // a card's bit per card kind - 1
constexpr uint32_t kDATA_21EC75 = 0x21EC75;  // the popup's tile per lives paid - 1
constexpr uint32_t kDATA_21EC7A = 0x21EC7A;  // the popup's OAM offset per player
constexpr uint32_t kDATA_21EC7C = 0x21EC7C;  // the coin count's stripe (dw x4)
constexpr uint32_t kDATA_21EC8C = 0x21EC8C;  // the coin digit's tile base per player
constexpr uint32_t kDATA_21EC8E = 0x21EC8E;  // the card row's X step per card slot
constexpr uint32_t kDATA_21EC90 = 0x21EC90;  // the card row's tile per card kind
constexpr uint32_t kDATA_21EC94 = 0x21EC94;  // stage $0B's coin X per spot
constexpr uint32_t kDATA_21ECA2 = 0x21ECA2;  // ... and Y
constexpr uint32_t kDATA_21ECB0 = 0x21ECB0;  // stage $03's coin X per slot
constexpr uint32_t kDATA_21ECB5 = 0x21ECB5;  // ... and Y
constexpr uint32_t kDATA_21ECB9 = 0x21ECB9;  // a lost card's Y speed per card kind
constexpr uint32_t kDATA_21ECBD = 0x21ECBD;  // the respawn X per player (+2 on stage $07)
constexpr uint32_t kDATA_21ECC1 = 0x21ECC1;  // the respawn facing per player
constexpr uint32_t kDATA_21ECC3 = 0x21ECC3;  // the walk cycle's step per |X speed| / 4
constexpr uint32_t kDATA_21ECCA = 0x21ECCA;  // the X speed pushing into a wall, per held direction
constexpr uint32_t kDATA_21ECCD = 0x21ECCD;  // nonzero: the stage's walls push back
constexpr uint32_t kDATA_21ECD9 = 0x21ECD9;  // the jump's Y speed per |X speed| / 4
constexpr uint32_t kDATA_21ECE7 = 0x21ECE7;  // the tile probes' X offsets (+6: a kicked block's)
constexpr uint32_t kDATA_21ECF3 = 0x21ECF3;  // ... and Y offsets
constexpr uint32_t kDATA_21ECFF = 0x21ECFF;  // the collision bit per probe
constexpr uint32_t kDATA_21ED05 = 0x21ED05;  // the "on a bumped block" bit per probe
constexpr uint32_t kDATA_21ED16 = 0x21ED16;  // the player's OAM flip/priority per facing
// Bank $23: the dispatch tables.
constexpr uint32_t kDATA_23E1ED = 0x23E1ED;  // per $0075
constexpr uint32_t kDATA_23E1F1 = 0x23E1F1;  // $199A per stage (LDA.l)
constexpr uint32_t kDATA_23E22E = 0x23E22E;  // the first frame, per stage
constexpr uint32_t kDATA_23E2B8 = 0x23E2B8;  // every frame, per stage
constexpr uint32_t kDATA_23E4DD = 0x23E4DD;  // per player state

// The stage's tile map: one byte per 16x16 cell, row * 16 + column.
constexpr uint8_t kTileMapLo = 0x00;   // $7E2000
constexpr uint8_t kTileMapHi = 0x20;
constexpr uint8_t kTileMapBank = 0x7E;
constexpr uint8_t kTileClimbable = 0xC0;     // a ladder/vine cell (the head's probe)
constexpr uint8_t kTileBumpedBlock = 0xC2;   // a block bumped from below
constexpr uint8_t kTileEmpty = 0x00;
constexpr uint8_t kTileUnkickable = 0x50;
constexpr uint8_t kTileAlias = 0xFE;         // $FE/$FF read as DATA_21EC57's

// The players' graphics (the pose is the upload's index into the frames).
constexpr uint8_t kPoseStand = 0x58;
constexpr uint8_t kPoseWalk = 0x60;
constexpr uint8_t kPoseSkid = 0x68;
constexpr uint8_t kPoseJump = 0x70;
constexpr uint8_t kPoseSquished = 0x78;
constexpr uint8_t kPoseKick = 0x80;
constexpr uint8_t kPoseClimb = 0x88;
constexpr uint8_t kPoseDead = 0x90;
constexpr uint8_t kPoseWin = 0x98;
constexpr uint8_t kPlayerTileMario = 0x04;   // the four 8x8s' first tile
constexpr uint8_t kPlayerTileLuigi = 0x14;
constexpr uint8_t kPlayerPaletteMario = 0x0E;   // palette 7 (| DATA_21ED16's bits)
constexpr uint8_t kPlayerPaletteLuigi = 0x0A;   // palette 5
constexpr uint8_t kPropNoXFlip = 0xBF;

// The card popup, the card row and the stripe.
constexpr uint8_t kPopupProp = 0x22;         // palette 1, priority 2
constexpr uint8_t kCardProp = 0x24;          // palette 2, priority 2
constexpr uint8_t kCardRowY = 0xD0;
constexpr uint16_t kStripeLength = 0x0240;   // the block's two rows' stripe header (length, flags)
constexpr uint16_t kStripeBlankTile = 0x1CFF;
constexpr uint16_t kStripeEnd = 0xFFFF;

constexpr uint8_t kDPadLR = static_cast<uint8_t>((Joy::DPadL | Joy::DPadR) >> 8);
constexpr uint8_t kDPadUD = static_cast<uint8_t>((Joy::DPadU | Joy::DPadD) >> 8);
constexpr uint8_t kButtonXY = static_cast<uint8_t>(Joy::X | (Joy::Y >> 8));

constexpr uint32_t kCardSlots = IndividualPlayerData::CardSlots(0);
constexpr uint8_t kPlayerDataStride = static_cast<uint8_t>(IndividualPlayerData::Stride);

} // namespace

// CODE_23E000 ($23E000; line 41827): the card popups, then each player's
// three-card bonus (CODE_23E00E), Mario's at X = 0 and Luigi's at X = $23.
void LevelEngine::CODE_23E000() {
    CODE_23E071();
    LdxImm(0x00);
    LdyImm(0x00);
    CODE_23E00E();
    LdxImm(kPlayerDataStride);
    LdyImm(0x01);
    CODE_23E00E();
}

// CODE_23E00E ($23E00E; line 41834): with three cards held, pay the set's
// lives (and clear the cards when it pays any) and start the popup over the
// player.
void LevelEngine::CODE_23E00E() {
    Sty(0x00);
    Stx(0x01);
    Lda(kCardSlots + x);
    if (Z()) return;
    Lda(kCardSlots + 1 + x);
    if (Z()) return;
    Lda(kCardSlots + 2 + x);
    if (!Z()) goto CODE_23E022;
    return;

CODE_23E022:
    Ldy(kCardSlots + x);
    Lda(kDATA_21EC72 - 1 + y);
    Ldy(kCardSlots + 1 + x);
    OraM(kDATA_21EC72 - 1 + y);
    Ldy(kCardSlots + 2 + x);
    OraM(kDATA_21EC72 - 1 + y);
    Tay();
    Ldx(0x00);
    // Retail glitch (the listing's note): ORA where LDA was meant, so the
    // set's bits are ORed into the sound number.
    OraM(kDATA_21EC62 - 1 + y);
    Sta(Ram::Global_SoundCh3);
    Lda(kDATA_21EC6A - 1 + y);
    Sta(0x19A1 + x);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sta(0x19A5 + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sec();
    Sbc(0x08);
    Sta(0x19A3 + x);
    Lda(kDATA_21EC5A - 1 + y);
    Pha();
    Sta(0x19A7 + x);
    Clc();
    AdcM(Ram::Level_Player_MariosLives + x);
    Sta(Ram::Level_Player_MariosLives + x);
    Pla();
    if (Z()) return;
    Ldx(0x01);
    LdaImm(0x00);
    Sta(kCardSlots + x);
    Sta(kCardSlots + 1 + x);
    Sta(kCardSlots + 2 + x);
}

// CODE_23E071 ($23E071; line 41881): both players' card popups, Luigi's
// first ($00 = the player).
void LevelEngine::CODE_23E071() {
    LdxImm(0x01);
CODE_23E073:
    Stx(0x00);
    CODE_23E07C();
    Dex();
    if (!N()) goto CODE_23E073;
}

// CODE_23E07C ($23E07C; line 41890): one popup -- it rises a pixel every
// other frame (not while paused) until $20, drawn as one 16x16 (and a copy
// in the next OAM slot near the right edge).
void LevelEngine::CODE_23E07C() {
    Lda(0x19A1 + x);
    if (Z()) return;
    Cmp(0x20);
    if (!C()) goto CODE_23E08B;
    LdaImm(0x00);
    Sta(0x19A1 + x);
    return;

CODE_23E08B:
    Lda(0x0076);
    if (!Z()) goto CODE_23E098;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_23E098;
    IncM(0x19A1 + x);
CODE_23E098:
    Ldy(kDATA_21EC7A + x);
    Lda(0x19A3 + x);
    Sec();
    SbcM(0x19A1 + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(0x19A5 + x);
    Sta(OAMBuffer::XDisp(0) + y);
    LdaImm(kPopupProp);
    Sta(OAMBuffer::Prop(0) + y);
    Lda(0x19A7 + x);
    Tax();
    Lda(kDATA_21EC75 - 1 + x);
    Sta(OAMBuffer::Tile(0) + y);
    // Retail quirk: X is the popup's kind here, not the player, so the
    // edge test reads $19A5 + kind.
    Lda(0x19A5 + x);
    Sec();
    Sbc(0x08);
    Cmp(0xF1);
    if (!C()) goto CODE_23E0E7;
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Lda(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x03);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    goto CODE_23E0EB;

CODE_23E0E7:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_23E0EB:
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Ldx(0x00);
}

// CODE_23E0F3 ($23E0F3; line 41957): the card row -- both players' three
// cards as 16x16s at Y $D0 (Mario's from X $10, Luigi's from $C0); the
// middle card of each flashes with $1989 (the player's flash timer).
void LevelEngine::CODE_23E0F3() {
    Stz(0x00);
    LdaImm(0x02);
CODE_23E0F7:
    Sta(0x01);
    LdxImm(0x02);
CODE_23E0FB:
    Ldy(0x01);
    Stx(0x03);
    Lda(kCardSlots + y);
    if (Z()) goto CODE_23E148;
    Tay();
    Lda(kDATA_21EC90 + y);
    Ldy(0x00);
    Sta(OAMBuffer::Tile(0x78) + y);
    LdaImm(kCardRowY);
    Sta(OAMBuffer::YDisp(0x78) + y);
    LdxImm(0x00);
    Cpy(0x04);
    if (Z()) goto CODE_23E11D;
    Inx();
    Cpy(0x0C);
    if (!Z()) goto CODE_23E129;
CODE_23E11D:
    Lda(0x1989 + x);
    if (Z()) goto CODE_23E129;
    Lsr();
    Lsr();
    Lsr();
    And(0x0E);
    goto CODE_23E12B;

CODE_23E129:
    LdaImm(kCardProp);
CODE_23E12B:
    Sta(OAMBuffer::Prop(0x78) + y);
    Ldx(0x03);
    LdaImm(0x10);
    Cpy(0x0C);
    if (!C()) goto CODE_23E138;
    LdaImm(0xC0);
CODE_23E138:
    Clc();
    // X runs 2..0, past DATA_21EC8E's two bytes into DATA_21EC90 at 2.
    AdcM(kDATA_21EC8E + x);
    Sta(OAMBuffer::XDisp(0x78) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x78) + y);
CODE_23E148:
    Lda(0x00);
    Clc();
    Adc(0x04);
    Sta(0x00);
    DecM(0x01);
    Dex();
    if (N()) goto CODE_23E156;
    goto CODE_23E0FB;

CODE_23E156:
    LdaImm(0x0C);
    Sta(0x00);
    LdaImm(0x25);
    Ldy(0x01);
    if (N()) goto CODE_23E0F7;
}

// CODE_23E161 ($23E161; line 42028): queue player $0F's coin count as one
// stripe tile (the digit's tile from DATA_21EC8C).
void LevelEngine::CODE_23E161() {
    Txa();
    Pha();
    Rep(0x30);
    LdyImm(0x0000);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
CODE_23E16B:
    Lda(kDATA_21EC7C + y);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpy(0x0008);
    if (!Z()) goto CODE_23E16B;
    // SEP #$30 drops X's high byte before the tile's store.
    Sep(0x30);
    Ldy(0x0F);
    Lda(kDATA_21EC8C + y);
    Clc();
    AdcM(Ram::BattleMode_MariosCoinCount + y);
    Sta(0x15FB + x);
    Dex();
    Dex();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    Pla();
    Tax();
}

// CODE_23E190 ($23E190; line 42060, JSL): the duel's frame. Start on either
// pad pauses (the music drops, the players' $18CB-$18D9 timers are saved in
// $198B and held at $FF) or unpauses (they come back); then the state.
void LevelEngine::CODE_23E190() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) goto CODE_23E1D3;
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    And(static_cast<uint8_t>(Joy::Start >> 8));
    if (Z()) goto CODE_23E1D3;
    Lda(0x0076);
    Eor(0x01);
    Sta(0x0076);
    if (!Z()) goto CODE_23E1BE;
    LdaImm(Def::LevelMusic_RestoreVolumeCommand);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_Pause1);
    Sta(Ram::Global_SoundCh1);
    LdxImm(0x0E);
CODE_23E1B3:
    Lda(0x198B + x);
    Sta(0x18CB + x);
    Dex();
    if (!N()) goto CODE_23E1B3;
    goto CODE_23E1D3;  // BMI: always

CODE_23E1BE:
    LdaImm(Def::LevelMusic_LowerVolumeCommand);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_Pause1);
    Sta(Ram::Global_SoundCh1);
    LdxImm(0x0E);
CODE_23E1CA:
    Lda(0x18CB + x);
    Sta(0x198B + x);
    Dex();
    if (!N()) goto CODE_23E1CA;
CODE_23E1D3:
    Lda(0x0076);
    if (Z()) goto CODE_23E1E2;
    LdxImm(0x0E);
    LdaImm(0xFF);
CODE_23E1DC:
    Sta(0x18CB + x);
    Dex();
    if (!N()) goto CODE_23E1DC;
CODE_23E1E2:
    CODE_23E1E6();
}

// CODE_23E1E6 ($23E1E6; line 42107): the state -- the first frame, then
// the rest.
void LevelEngine::CODE_23E1E6() {
    Lda(Ram::BattleMode_CurrentState);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23E1ED); i) {
        case 0x00: CODE_23E1FD(); return;
        case 0x01: CODE_23E2AB(); return;
        default: DispatchOverrun("DATA_23E1ED", i);
    }
}

// CODE_23E1FD ($23E1FD; line 42119): the first frame -- both poses
// standing, $1800-$1A01 cleared, the RNG-ish seed $192B, $199A from the
// stage, then the stage's own set-up.
void LevelEngine::CODE_23E1FD() {
    Rep(0x30);
    LdaImm(kPoseStand);
    // 16-bit stores: $8D/$8E, then $8E/$8F.
    Sta(Ram::BattleMode_MariosPose);
    Sta(Ram::BattleMode_LuigisPose);
    LdyImm(0x0200);
    LdaImm(0x0000);
CODE_23E20C:
    Sta(Ram::BattleMode_MariosState + y);
    Dey();
    Dey();
    if (!N()) goto CODE_23E20C;
    Sep(0x30);
    Lda(Ram::Global_FrameCounter);
    Ora(0x91);
    Sta(0x192B);
    IncM(Ram::BattleMode_CurrentState);
    Ldx(Ram::BattleMode_CurrentStage);
    Lda(kDATA_23E1F1 + x);
    Sta(0x199A);
    Txa();
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23E22E); i) {
        case 0x00: case 0x01: case 0x02: case 0x04: case 0x05: case 0x06:
        case 0x08: case 0x09: case 0x0A:
            CODE_23E24B(); return;
        case 0x03: CODE_23E28E(); return;
        case 0x07: CODE_23E246(); return;
        case 0x0B: CODE_23E24C(); return;
        default: DispatchOverrun("DATA_23E22E", i);
    }
}

// CODE_23E246 ($23E246; line 42156): stage $07 -- the coin fountain's
// first sound timer.
void LevelEngine::CODE_23E246() {
    LdaImm(0x01);
    Sta(0x1A6D);
    CODE_23E24B();
}

// CODE_23E24B ($23E24B; line 42159): nothing to set up.
void LevelEngine::CODE_23E24B() {}

// CODE_23E24C ($23E24C; line 42162): stage $0B -- five coins on five
// different spots of DATA_21EC94's fourteen, picked through a shuffle of
// $00-$0D ($0E/$0F are $FF, so never picked).
void LevelEngine::CODE_23E24C() {
    LdxImm(0x0D);
CODE_23E24E:
    Txa();
    Sta(0x00 + x);
    Dex();
    if (!N()) goto CODE_23E24E;
    LdaImm(0xFF);
    Sta(0x0E);
    Sta(0x0F);
    LdxImm(0x04);
CODE_23E25C:
    CODE_23E27A();
    Tay();
    Lda(kDATA_21EC94 + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    Lda(kDATA_21ECA2 + y);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0x01);
    Sta(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_BattleNorSpr0B_Coin);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Dex();
    if (!N()) goto CODE_23E25C;
}

// CODE_23E27A ($23E27A; line 42188): a random unused spot from $00-$0F,
// marked used ($FF).
void LevelEngine::CODE_23E27A() {
CODE_23E27A_Loop:
    CODE_25F805();
    And(0x0F);
    Tay();
    Lda(Abs(0x0000) + y);
    if (N()) goto CODE_23E27A_Loop;
    Pha();
    LdaImm(0xFF);
    Sta(Abs(0x0000) + y);
    Pla();
}

// CODE_23E28E ($23E28E; line 42200): stage $03 -- five coins at fixed
// spots (slot 4's Y reads DATA_21ECB9's first byte, past DATA_21ECB5).
void LevelEngine::CODE_23E28E() {
    LdxImm(0x04);
CODE_23E290:
    IncM(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_BattleNorSpr0B_Coin);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(kDATA_21ECB5 + x);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Lda(kDATA_21ECB0 + x);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    CODE_23ED8D();
    Dex();
    if (!N()) goto CODE_23E290;
}

// CODE_23E2AB ($23E2AB; line 42215): every frame -- the card row, the card
// bonus, then the stage's set of passes.
void LevelEngine::CODE_23E2AB() {
    CODE_23E0F3();
    CODE_23E000();
    Lda(Ram::BattleMode_CurrentStage);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23E2B8); i) {
        case 0x00: case 0x01: case 0x02: case 0x04: case 0x05: case 0x06:
        case 0x08: case 0x09: case 0x0A:
            CODE_23E2D0(); return;
        case 0x03: CODE_23E2FA(); return;
        case 0x07: CODE_23E2ED(); return;
        case 0x0B: CODE_23E2E3(); return;
        default: DispatchOverrun("DATA_23E2B8", i);
    }
}

// CODE_23E2D0 ($23E2D0; line 42235): the enemy stages.
void LevelEngine::CODE_23E2D0() {
    CODE_23E3FA();
    CODE_23ED04();
    CODE_23EE51();
    CODE_23F85D();
    CODE_23F6D9();
    CODE_23F9C3();
}

// CODE_23E2E3 ($23E2E3; line 42244): stage $0B.
void LevelEngine::CODE_23E2E3() {
    CODE_23E3FA();
    CODE_23EE51();
    CODE_23F9C3();
}

// CODE_23E2ED ($23E2ED; line 42250): stage $07, with the coin fountain.
void LevelEngine::CODE_23E2ED() {
    CODE_23E3FA();
    CODE_23E31B();
    CODE_23EE51();
    CODE_23F9C3();
}

// CODE_23E2FA ($23E2FA; line 42257): stage $03.
void LevelEngine::CODE_23E2FA() {
    CODE_23E3FA();
    CODE_23EE51();
    CODE_23F85D();
    CODE_23F9C3();
}

// CODE_23E31B ($23E31B; line 42281): stage $07's fountain -- a sound every
// $20 frames, and every eighth frame a coin (or, when $192D & $1C is 0, a
// fireball) out of the middle into a free slot 0-9 at a random speed.
void LevelEngine::CODE_23E31B() {
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(0x0076);
    if (!Z()) return;
    DecM(0x1A6D);
    if (!Z()) goto CODE_23E338;
    LdaImm(0x20);
    Sta(0x1A6D);
    LdaImm(Def::Define_SMAS_Sound0060_YoshiCoin);
    Sta(Ram::Global_SoundCh1);
CODE_23E338:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) return;
    LdxImm(0x09);
CODE_23E340:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23E349;
    Dex();
    if (!N()) goto CODE_23E340;
    return;

CODE_23E349:
    IncM(Ram::BattleNorSpr_CurrentStatus + x);
    LdyImm(Def::SpriteID_BattleNorSpr0B_Coin);
    Lda(0x192D);
    And(0x1C);
    if (!Z()) goto CODE_23E357;
    LdyImm(Def::SpriteID_BattleNorSpr06_FallingFireball);
CODE_23E357:
    Tya();
    Sta(Ram::BattleNorSpr_SpriteID + x);
    LdaImm(0xB0);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0x7C);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    // The ADC and SBC take the carry CODE_25F805 returns.
    CODE_25F805();
    And(0x0F);
    Adc(0xA8);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    CODE_25F805();
    And(0x1F);
    Sbc(0x10);
    Sta(Ram::BattleNorSpr_XSpeed + x);
    CODE_23ED8D();
    IncM(0x18A6 + x);
    LdaImm(0x30);
    Sta(Ram::BattleNorSpr_InsidePipeTimer + x);
}

// CODE_23E387 ($23E387; line 42347): player $190E, squished, loses his last
// card: it flies off as a sprite in slot $0B (the only slot the search
// tries) away from the side of the screen he is on.
void LevelEngine::CODE_23E387() {
    LdxImm(0x02);
    LdyImm(0x02);
    Lda(0x190E);
    if (Z()) goto CODE_23E392;
    LdyImm(kPlayerDataStride + 0x02);
CODE_23E392:
    Sty(0x00);
    Lda(kCardSlots + y);
    if (!Z()) goto CODE_23E3A1;
    Dey();
    Dex();
    if (!N()) goto CODE_23E392;
    Ldx(0x190E);
    return;

CODE_23E3A1:
    LdxImm(0x0B);
CODE_23E3A3:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23E3B1;
    Dex();
    Cpx(0x0A);
    if (!Z()) goto CODE_23E3A3;
    Ldx(0x190E);
    return;

CODE_23E3B1:
    LdaImm(Def::Define_SMAS_Sound0060_HurtWhileFlying);
    Sta(Ram::Global_SoundCh1);
    Lda(kCardSlots + y);
    Tay();
    Clc();
    Adc(Def::SpriteID_BattleNorSpr0C_MovingCard - 1);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(kDATA_21ECB9 + y);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_CurrentStatus + x);
    Ldy(0x00);
    LdaImm(0x00);
    Sta(kCardSlots + y);
    CODE_23ED8D();
    Ldy(0x190E);
    Lda(Ram::BattleMode_MariosXPosLo + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    Asl();
    LdaImm(0x06);
    if (!C()) goto CODE_23E3E3;
    LdaImm(0xFA);
CODE_23E3E3:
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Lda(Ram::BattleMode_MariosYPosLo + y);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    LdaImm(0x00);
    Sta(Ram::BattleNorSpr_YPosHi + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Ldx(0x190E);
}

// CODE_23E3FA ($23E3FA; line 42417): the two players -- the pads (opposite
// directions cancel to one), their timers (not while paused), each one's
// state, then the player-vs-player contact and the graphics pointer.
void LevelEngine::CODE_23E3FA() {
    CODE_23DF67();
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23E40A;
    Stz(0x0076);
    Stz(Ram::Global_ControllerHold1P1);
    Stz(Ram::Global_ControllerHold1P2);
CODE_23E40A:
    LdxImm(0x01);
CODE_23E40C:
    Stx(0x190E);
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadLR);
    Cmp(kDPadLR);
    if (!Z()) goto CODE_23E419;
    DecM(Ram::Global_ControllerHold1P1 + x);
CODE_23E419:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadUD);
    Cmp(kDPadUD);
    if (!Z()) goto CODE_23E427;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(static_cast<uint8_t>((Joy::DPadU >> 8) ^ 0xFF));
    Sta(Ram::Global_ControllerHold1P1 + x);
CODE_23E427:
    Lda(0x0076);
    if (!Z()) goto CODE_23E43C;
    Lda(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (Z()) goto CODE_23E434;
    DecM(Ram::BattleMode_MariosDeathFreezeTimer + x);
CODE_23E434:
    Lda(0x1989 + x);
    if (Z()) goto CODE_23E43C;
    DecM(0x1989 + x);
CODE_23E43C:
    CODE_23E452();
    Stz(0x193F + x);
    Dex();
    if (!N()) goto CODE_23E40C;
    Lda(0x0076);
    if (!Z()) goto CODE_23E44D;
    CODE_23EBDD();
CODE_23E44D:
    SMB3_BattleMode_SetPlayerGraphicsPointer_Main();
}

// CODE_23E452 ($23E452; line 42465): one player's frame. Once somebody has
// won, the win pose; while his $18CB timer runs, only the frozen upkeep;
// otherwise his state.
void LevelEngine::CODE_23E452() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23E45A;
    CODE_23E46C();
    return;

CODE_23E45A:
    Lda(0x18CB + x);
    if (Z()) goto CODE_23E467;
    DecM(0x18CB + x);
    if (Z()) goto CODE_23E467;
    CODE_23E49B();
    return;

CODE_23E467:
    Ldy(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) {
        CODE_23E4D6();
        return;
    }
    CODE_23E46C();
}

// CODE_23E46C ($23E46C; line 42480): the win. Mario's pass counts the
// timer down (not while paused) and ends the duel when it runs out; a dead
// player keeps falling.
void LevelEngine::CODE_23E46C() {
    Txa();
    if (Z()) goto CODE_23E478;
    Lda(Ram::BattleMode_LuigisState);
    Cmp(0x02);
    if (Z()) {
        CODE_23E4D6();
        return;
    }
    CODE_23E49B();
    return;

CODE_23E478:
    Lda(0x0076);
    if (!Z()) goto CODE_23E480;
    DecM(Ram::BattleMode_PlayerHasWonTimer);
CODE_23E480:
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x02);
    if (Z()) {
        CODE_23E4D6();
        return;
    }
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) {
        CODE_23E49B();
        return;
    }
    IncM(Ram::BattleMode_PlayerHasWonTimer);
    CODE_23E6CC();
    CODE_23E492();
}

// CODE_23E492 ($23E492; line 42500): the duel is over ($0014 ends
// CODE_209473's loop).
void LevelEngine::CODE_23E492() {
    LdaImm(0x01);
    Sta(0x0014);
    Stz(Ram::BattleMode_CurrentState);
    CODE_23E49A();
}

// CODE_23E49A ($23E49A; line 42504): RTS.
void LevelEngine::CODE_23E49A() {}

// CODE_23E49B ($23E49B; line 42507): a frozen (or winning) player: kept on
// his floor's grid, the climber held in place, then the pose and drawing.
void LevelEngine::CODE_23E49B() {
    Lda(Ram::BattleMode_MariosState + x);
    if (Z()) {
        CODE_23E49A();
        return;
    }
    Lda(0x0076);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23E4B9;
    Lda(0x193F + x);
    if (Z()) goto CODE_23E4B9;
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF8);
    Clc();
    AdcM(0x193F + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
CODE_23E4B9:
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x03);
    if (!Z()) goto CODE_23E4D2;
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) {
        CODE_23E816();
        return;
    }
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    Ora(0x04);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
CODE_23E4D2:
    CODE_23E6CC();
}

// CODE_23E4D6 ($23E4D6; line 42538): the player's state.
void LevelEngine::CODE_23E4D6() {
    Lda(Ram::BattleMode_MariosState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_23E4DD); i) {
        case 0x00: CODE_23E4E5(); return;
        case 0x01: CODE_23E51E(); return;
        case 0x02: CODE_23E82C(); return;
        case 0x03: CODE_23E78E(); return;
        default: DispatchOverrun("DATA_23E4DD", i);
    }
}

// CODE_23E4E5 ($23E4E5; line 42550): state 0 -- (re)spawn at the top. A
// dead player's freeze running out ends the duel instead, the other player
// the winner ($078C = X + 1).
void LevelEngine::CODE_23E4E5() {
    Ldy(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (Z()) goto CODE_23E4F4;
    Dey();
    if (!Z()) return;
    Inx();
    Stx(0x078C);
    CODE_23E492();
    return;

CODE_23E4F4:
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosXSpeed + x);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState + x);
    Txa();
    Tay();
    Lda(kDATA_21ECC1 + y);
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    LdaImm(0x90);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    Lda(Ram::BattleMode_CurrentStage);
    Cmp(0x07);
    if (!Z()) goto CODE_23E517;
    Iny();
    Iny();
CODE_23E517:
    Lda(kDATA_21ECBD + y);
    Sta(Ram::BattleMode_MariosXPosLo + x);
}

// CODE_23E51E ($23E51E; line 42584): state 1 -- the controls, then the pose.
void LevelEngine::CODE_23E51E() {
    CODE_23E525();
    CODE_23E6CC();
}

// CODE_23E525 ($23E525; line 42589): the controls. Up/Down into a climbable
// cell starts the climb; a squished player loses his card and his pad; left
// and right accelerate to $0C walking or $18 running (X/Y), with the X speed
// stored at CODE_23E5C0.
void LevelEngine::CODE_23E525() {
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision);
    if (!Z()) goto CODE_23E54C;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadUD);
    if (Z()) goto CODE_23E54C;
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_23E54C;
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kTileClimbable);
    if (!Z()) goto CODE_23E54C;
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosXSpeed + x);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0x03);
    Sta(Ram::BattleMode_MariosState + x);
    CODE_23EAA1();
    return;

CODE_23E54C:
    Lda(Ram::Global_ControllerHold1P1 + x);
    if (Z()) goto CODE_23E555;
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosUnusedFlashingTimer + x);
CODE_23E555:
    Lda(Ram::BattleMode_MariosSquishAnimationTimer + x);
    if (Z()) goto CODE_23E567;
    Cmp(0x08);
    if (!Z()) goto CODE_23E561;
    CODE_23E387();
CODE_23E561:
    LdaImm(Joy::None);
    Sta(Ram::Global_ControllerHold1P1 + x);
    Sta(Ram::Global_ControllerPress1P1 + x);
CODE_23E567:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadLR);
    if (Z()) {
        CODE_23E5C3();
        return;
    }
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    Lsr();
    if (!C()) goto CODE_23E59B;
    // Right.
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kButtonXY);
    if (Z()) goto CODE_23E586;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    Cmp(0x18);
    if (!N()) goto CODE_23E583;
    Clc();
    Adc(0x01);
CODE_23E583:
    CODE_23E5C0();
    return;

CODE_23E586:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    Cmp(0x0C);
    if (Z()) goto CODE_23E598;
    if (!N()) goto CODE_23E595;
    Clc();
    Adc(0x01);
    CODE_23E5C0();
    return;

CODE_23E595:
    Sec();
    Sbc(0x01);
CODE_23E598:
    CODE_23E5C0();
    return;

CODE_23E59B:
    // Left.
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kButtonXY);
    if (Z()) goto CODE_23E5AE;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    Cmp(0xE9);
    if (N()) goto CODE_23E5AB;
    Sec();
    Sbc(0x01);
CODE_23E5AB:
    CODE_23E5C0();
    return;

CODE_23E5AE:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    Cmp(0xF4);
    if (Z()) {
        CODE_23E5C0();
        return;
    }
    if (N()) goto CODE_23E5BD;
    Sec();
    Sbc(0x01);
    CODE_23E5C0();
    return;

CODE_23E5BD:
    Clc();
    Adc(0x01);
    CODE_23E5C0();
}

// CODE_23E5C0 ($23E5C0; line 42719): store the new X speed.
void LevelEngine::CODE_23E5C0() {
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_23E5C3();
}

// CODE_23E5C3 ($23E5C3; line 42721): landing -- snapped to the floor's
// grid; on a bumped block he is knocked (and pushed off it unless both its
// sides are blocked), and so is anyone on the floor during a POW quake.
void LevelEngine::CODE_23E5C3() {
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_23E5CF;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_23E5D2;
CODE_23E5CF:
    CODE_23E656();
    return;

CODE_23E5D2:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF8);
    Clc();
    AdcM(0x193F + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    Sta(Ram::BattleMode_MarioIsJumpingFlag + x);
    Ldy(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Cpy(kTileBumpedBlock);
    if (!Z()) goto CODE_23E605;
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0xC0);
    LdyImm(0x08);
    Cmp(0xC0);
    if (Z()) goto CODE_23E602;
    Cmp(0x80);
    if (Z()) goto CODE_23E5FE;
    LdyImm(0xF8);
CODE_23E5FE:
    Tya();
    Sta(Ram::BattleMode_MariosXSpeed + x);
CODE_23E602:
    CODE_23E60A();
    return;

CODE_23E605:
    Ldy(Ram::BattleMode_POWBlockQuakeTimer);
    if (Z()) {
        CODE_23E619();
        return;
    }
    CODE_23E60A();
}

// CODE_23E60A ($23E60A; line 42767): knocked -- squished for $12 frames and
// popped up at Y speed $C8.
void LevelEngine::CODE_23E60A() {
    LdaImm(0x12);
    Sta(Ram::BattleMode_MariosSquishAnimationTimer + x);
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0xC8);
    CODE_23E637();
}

// CODE_23E619 ($23E619; line 42775): the jump (A/B pressed), higher the
// faster he runs.
void LevelEngine::CODE_23E619() {
    Lda(Ram::Global_ControllerPress1P1 + x);
    if (!N()) {
        CODE_23E63A();
        return;
    }
    LdaImm(Def::Define_SMAS_Sound0061_Jump);
    Sta(Ram::Global_SoundCh2);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MarioIsJumpingFlag + x);
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!N()) goto CODE_23E631;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_23E631:
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21ECD9 + y);
    CODE_23E637();
}

// CODE_23E637 ($23E637; line 42792): store the Y speed.
void LevelEngine::CODE_23E637() {
    Sta(Ram::BattleMode_MariosYSpeed + x);
    CODE_23E63A();
}

// CODE_23E63A ($23E63A; line 42794): with no direction held, the X speed
// eases toward 0 by one a frame.
void LevelEngine::CODE_23E63A() {
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadLR);
    if (!Z()) {
        CODE_23E656();
        return;
    }
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (Z()) {
        CODE_23E656();
        return;
    }
    if (!N()) goto CODE_23E650;
    Clc();
    Adc(0x01);
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_23E656();
    return;

CODE_23E650:
    Sec();
    Sbc(0x01);
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_23E656();
}

// CODE_23E656 ($23E656; line 42818): on a stage whose walls push back
// (DATA_21ECCD), a wall in the way sets the X speed (DATA_21ECCA by the
// held direction, 0 without one) and skips the move; otherwise the X move.
void LevelEngine::CODE_23E656() {
    Ldy(Ram::BattleMode_CurrentStage);
    Lda(kDATA_21ECCD + y);
    if (Z()) goto CODE_23E679;
    LdaImm(0x01);
    Ldy(Ram::BattleMode_MariosXSpeed + x);
    if (!N()) goto CODE_23E666;
    Asl();
CODE_23E666:
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (Z()) goto CODE_23E679;
    AndM(Ram::Global_ControllerHold1P1 + x);
    if (Z()) goto CODE_23E673;
    Tay();
    Lda(kDATA_21ECCA + y);
CODE_23E673:
    Sta(Ram::BattleMode_MariosXSpeed + x);
    CODE_23E67C();
    return;

CODE_23E679:
    CODE_23F983();
    CODE_23E67C();
}

// CODE_23E67C ($23E67C; line 42839): the vertical -- a head bump stalls him
// ($18B7 frames, by the speed he hit with) under the ceiling; otherwise the
// Y move and gravity (+2 while rising with A/B held, else +5, up to $40).
void LevelEngine::CODE_23E67C() {
    Lda(0x18B7 + x);
    if (Z()) goto CODE_23E686;
    DecM(0x18B7 + x);
    if (!Z()) return;
CODE_23E686:
    Ldy(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_23E6AD;
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x08);
    if (Z()) goto CODE_23E6AD;
    Tya();
    Eor(0xFF);
    Lsr();
    Lsr();
    Lsr();
    Adc(0x04);
    Sta(0x18B7 + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF0);
    Clc();
    Adc(0x0E);
    Sta(Ram::BattleMode_MariosYPosLo + x);
CODE_23E6AD:
    CODE_23F98F();
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_23E6B9;
    Cmp(0x40);
    if (C()) return;
CODE_23E6B9:
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_23E6C2;
    Ldy(Ram::Global_ControllerHold1P1 + x);
    if (N()) goto CODE_23E6C5;
CODE_23E6C2:
    Clc();
    Adc(0x03);
CODE_23E6C5:
    Clc();
    Adc(0x02);
    Sta(Ram::BattleMode_MariosYSpeed + x);
}

// CODE_23E6CC ($23E6CC; line 42912): the pose. The winner, once on the
// ground, takes the win pose; the rest stand, walk (the cycle's rate by the
// speed; frozen while anyone is frozen or has won), skid, jump, fall, or
// show the squish or the kick; then the drawing and the tile probe.
void LevelEngine::CODE_23E6CC() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23E6F5;
    Txa();
    EorM(0x078C);
    And(0x01);
    if (!Z()) goto CODE_23E6F5;
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    BitImm(0x04);
    if (Z()) goto CODE_23E6F2;
    Lda(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseWin);
    if (Z()) goto CODE_23E6EA;
    Cmp(kPoseStand);
    if (!Z()) goto CODE_23E6F2;
CODE_23E6EA:
    LdaImm(kPoseWin);
    Sta(Ram::BattleMode_MariosPose + x);
    CODE_23EAA1();
    return;

CODE_23E6F2:
    CODE_23E525();
CODE_23E6F5:
    LdyImm(kPoseStand);
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!Z()) goto CODE_23E701;
    Sta(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    goto CODE_23E748;  // BEQ: A is 0

CODE_23E701:
    LdyImm(0x01);
    Asl();
    if (!C()) goto CODE_23E707;
    Iny();
CODE_23E707:
    Tya();
    LdyImm(kPoseSkid);
    CmpM(Ram::BattleMode_MariosFacingDirection + x);
    if (!Z()) goto CODE_23E748;
    Lda(0x18CB);
    OraM(0x18CC);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) goto CODE_23E734;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    if (!N()) goto CODE_23E722;
    Eor(0xFF);
    Ina();
CODE_23E722:
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::BattleMode_MariosWalkingFrameCounter + x);
    Clc();
    AdcM(kDATA_21ECC3 + y);
    Sta(Ram::BattleMode_MariosWalkingFrameCounter + x);
    if (!C()) goto CODE_23E734;
    IncM(Ram::BattleMode_MariosWalkingPose + x);
CODE_23E734:
    Lda(Ram::BattleMode_MariosWalkingPose + x);
    Tay();
    Tya();
    if (Z()) goto CODE_23E742;
    BitImm(0x01);
    if (!Z()) goto CODE_23E746;
    Stz(Ram::BattleMode_MariosWalkingPose + x);
CODE_23E742:
    LdyImm(kPoseStand);
    goto CODE_23E748;

CODE_23E746:
    LdyImm(kPoseWalk);
CODE_23E748:
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x04);
    if (!Z()) goto CODE_23E75E;
    Lda(Ram::BattleMode_MarioIsJumpingFlag + x);
    if (!Z()) goto CODE_23E759;
    LdyImm(kPoseWalk);
    CODE_23E776();
    return;

CODE_23E759:
    LdyImm(kPoseJump);
    CODE_23E776();
    return;

CODE_23E75E:
    Lda(Ram::BattleMode_MariosSquishAnimationTimer + x);
    if (Z()) goto CODE_23E76A;
    DecM(Ram::BattleMode_MariosSquishAnimationTimer + x);
    LdyImm(kPoseSquished);
    CODE_23E776();
    return;

CODE_23E76A:
    Lda(Ram::BattleMode_MariosKickAnimationTimer + x);
    if (Z()) {
        CODE_23E776();
        return;
    }
    DecM(Ram::BattleMode_MariosKickAnimationTimer + x);
    LdyImm(kPoseKick);
    CODE_23E776();
}

// CODE_23E776 ($23E776; line 43016): set the pose (the skid's sound), draw,
// and probe the tiles.
void LevelEngine::CODE_23E776() {
    Tya();
    Sta(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseSkid);
    if (!Z()) goto CODE_23E787;
    Lda(Ram::Global_SoundCh2);
    if (!Z()) goto CODE_23E787;
    LdaImm(Def::Define_SMAS_Sound0061_TurnAround);
    Sta(Ram::Global_SoundCh2);
CODE_23E787:
    CODE_23EAA1();
    CODE_23E864();
}

// CODE_23E78E ($23E78E; line 43032): state 3, the climb -- Up/Down centre
// him on the column and move him a pixel (up only while his head stays in a
// climbable cell), Left/Right a pixel; off the climbable cells he drops back
// to state 1.
void LevelEngine::CODE_23E78E() {
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadUD);
    if (Z()) goto CODE_23E7B0;
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_23E7B0;
    Lda(Ram::BattleMode_MariosXPosLo + x);
    And(0x0F);
    if (Z()) goto CODE_23E7B0;
    Cmp(0x08);
    LdyImm(0x01);
    if (C()) goto CODE_23E7A8;
    LdyImm(0xFF);
CODE_23E7A8:
    Tya();
    Clc();
    AdcM(Ram::BattleMode_MariosXPosLo + x);
    Sta(Ram::BattleMode_MariosXPosLo + x);
CODE_23E7B0:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadUD);
    if (Z()) goto CODE_23E7E6;
    Sta(0x00);
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_23E806;
    Lda(0x00);
    Cmp(static_cast<uint8_t>(Joy::DPadU >> 8));
    if (!Z()) goto CODE_23E7E0;
    LdaImm(kTileClimbable);
    CmpM(Ram::BattleMode_TileMariosHeadIsIn + x);
    if (!Z()) goto CODE_23E806;
    DecM(Ram::BattleMode_MariosYPosLo + x);
    CODE_23E864();
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kTileClimbable);
    if (Z()) goto CODE_23E7DA;
    IncM(Ram::BattleMode_MariosYPosLo + x);
CODE_23E7DA:
    IncM(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    CODE_23E816();
    return;

CODE_23E7E0:
    IncM(Ram::BattleMode_MariosYPosLo + x);
    IncM(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
CODE_23E7E6:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(kDPadLR);
    Sta(0x00);
    AndM(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_23E7FF;
    LsrM(0x00);
    if (!C()) goto CODE_23E7F8;
    IncM(Ram::BattleMode_MariosXPosLo + x);
CODE_23E7F8:
    LsrM(0x00);
    if (!C()) goto CODE_23E7FF;
    DecM(Ram::BattleMode_MariosXPosLo + x);
CODE_23E7FF:
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kTileClimbable);
    if (Z()) {
        CODE_23E816();
        return;
    }
CODE_23E806:
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosXSpeed + x);
    Sta(Ram::BattleMode_MariosYSpeed + x);
    Sta(Ram::BattleMode_MarioIsJumpingFlag + x);
    CODE_23E816();
}

// CODE_23E816 ($23E816; line 43100): the climbing pose, facing flipping
// every four climb steps, and the drawing.
void LevelEngine::CODE_23E816() {
    LdaImm(kPoseClimb);
    Sta(Ram::BattleMode_MariosPose + x);
    CODE_23E864();
    Lda(Ram::BattleMode_MariosClimbingAnimationFrameCounter + x);
    And(0x04);
    Lsr();
    Lsr();
    Adc(0x01);
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    CODE_23EAA1();
}

// CODE_23E82C ($23E82C; line 43114): state 2, the death -- the pose, the
// fall (+2 a frame, up to $40) once the freeze is over, and off the bottom
// the $40-frame wait for the respawn.
void LevelEngine::CODE_23E82C() {
    LdaImm(kPoseDead);
    Sta(Ram::BattleMode_MariosPose + x);
    CODE_23EAA1();
    Lda(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (!Z()) return;
    CODE_23F98F();
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_23E844;
    Cmp(0x40);
    if (C()) goto CODE_23E84A;
CODE_23E844:
    IncM(Ram::BattleMode_MariosYSpeed + x);
    IncM(Ram::BattleMode_MariosYSpeed + x);
CODE_23E84A:
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xEF);
    if (!C()) return;
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (!Z()) return;
    LdaImm(0x40);
    Sta(Ram::BattleMode_MariosDeathFreezeTimer + x);
    Sta(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosState + x);
}

// CODE_23E864 ($23E864; line 43155): the tile probe, six points (X >= 2: a
// Battle sprite, through CODE_23EA95; a kicked block's use +6). Points 0-1
// are the head: a solid cell above a rising player (not while his bounce
// sprite is out, not on stage $0B) becomes a bumped block and spawns the
// bounce sprite; on stage $0B, X/Y under a block kicks it out as a sprite.
// Points 2-3 are the sides, 4-5 the feet (the cell underfoot, $FE/$FF
// aliased). Each solid point sets its DATA_21ECFF bit, a bumped block its
// DATA_21ED05 bit; the head's cell is recorded (a climbable one sticks).
void LevelEngine::CODE_23E864() {
    LdaImm(0x00);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    Sta(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Sta(Ram::BattleMode_TileMariosHeadIsIn + x);
    LdyImm(0x05);
CODE_23E871:
    Sty(0x0F);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Clc();
    AdcM(kDATA_21ECF3 + y);
    And(0xF0);
    Sta(0x00);
    Cpx(0x02);
    if (!C()) goto CODE_23E88E;
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision + x);
    Cmp(0x0B);
    if (!Z()) goto CODE_23E88E;
    Tya();
    Clc();
    Adc(0x06);
    Tay();
CODE_23E88E:
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    AdcM(kDATA_21ECE7 + y);
    Sta(0x01);
    CODE_23EA61();
    Ldy(0x0F);
    if (C()) goto CODE_23E8A1;
    goto CODE_23E9E8;

CODE_23E8A1:
    Cpy(0x02);
    if (C()) goto CODE_23E900;
    // The head.
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xD0);
    if (C()) goto CODE_23E8FD;
    And(0x0F);
    Cmp(0x09);
    if (C()) goto CODE_23E8B5;
    goto CODE_23E9E8;

CODE_23E8B5:
    Cpx(0x02);
    if (C()) goto CODE_23E8FD;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (!N()) goto CODE_23E8FD;
    Lda(Ram::BattleBounceSpr_DespawnTimer + x);
    if (!Z()) goto CODE_23E8FD;
    Lda(Ram::BattleMode_CurrentStage);
    Cmp(0x0B);
    if (Z()) goto CODE_23E8FD;
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    Ldy(0x02);
    LdaImm(kTileBumpedBlock);
    StaLongY(0x2E);
    Tya();
    Sta(0x1908 + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF0);
    Sta(Ram::BattleBounceSpr_YPosLo + x);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(Ram::BattleBounceSpr_XPosLo + x);
    LdaImm(0x0E);
    Sta(Ram::BattleBounceSpr_DespawnTimer + x);
    LdaImm(0xE0);
    Sta(Ram::BattleBounceSpr_YSpeed + x);
CODE_23E8FD:
    goto CODE_23E9B3;

CODE_23E900:
    Cpy(0x04);
    if (C()) goto CODE_23E981;
    // The sides: A is the cell (CODE_23EA61 leaves it).
    Cpx(0x02);
    if (C()) goto CODE_23E97E;
    Cmp(kTileUnkickable);
    if (Z()) goto CODE_23E97E;
    Lda(Ram::BattleMode_CurrentStage);
    Cmp(0x0B);
    if (!Z()) goto CODE_23E97E;
    Lda(Ram::Global_ControllerPress1P1 + x);
    And(kButtonXY);
    if (Z()) goto CODE_23E97E;
    LdaImm(0x0C);
    Sta(Ram::BattleMode_MariosKickAnimationTimer + x);
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    Ldy(0x02);
    LdaImm(kTileEmpty);
    StaLongY(0x2E);
    CODE_23EA0F();
    LdxImm(0x06);
CODE_23E93A:
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23E944;
    Dex();
    if (!N()) goto CODE_23E93A;
    LdxImm(0x06);
CODE_23E944:
    Stx(0x00);
    CODE_23ED8D();
    IncM(Ram::BattleNorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_BattleNorSpr0F_KickedBlock);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(0x02);
    And(0xF0);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Lda(0x02);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(Ram::BattleNorSpr_XPosLo + x);
    LdaImm(0xC0);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    LdyImm(0x10);
    Lda(Ram::BattleNorSpr_XPosLo + x);
    Ldx(0x190E);
    CmpM(Ram::BattleMode_MariosXPosLo + x);
    if (C()) goto CODE_23E975;
    LdyImm(0xF0);
CODE_23E975:
    Ldx(0x00);
    Tya();
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Ldx(0x190E);
CODE_23E97E:
    goto CODE_23E9B3;

CODE_23E981:
    // The feet.
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0x0F);
    Cmp(0x06);
    if (C()) goto CODE_23E9E8;
    Lda(Ram::BattleMode_MariosYSpeed + x);
    if (N()) goto CODE_23E9E8;
    Ldy(0x02);
    Lda(Ram::BattleMode_TileMariosFeetAreTouching + x);
    Cmp(kTileBumpedBlock);
    if (Z()) goto CODE_23E9B3;
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kTileAlias);
    if (!C()) goto CODE_23E9B0;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_23E9B0:
    Sta(Ram::BattleMode_TileMariosFeetAreTouching + x);
CODE_23E9B3:
    Ldy(0x0F);
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    OraM(kDATA_21ECFF + y);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
    Cpx(0x02);
    if (!C()) goto CODE_23E9C9;
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision + x);
    Cmp(0x01);
    if (Z()) goto CODE_23E9DF;
CODE_23E9C9:
    Ldy(0x02);
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    LdaLongY(0x2E);
    Ldy(0x0F);
    Cmp(kTileBumpedBlock);
    if (!Z()) goto CODE_23E9E8;
CODE_23E9DF:
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    OraM(kDATA_21ED05 + y);
    Sta(Ram::BattleMode_MariosTileCollisionFlags + x);
CODE_23E9E8:
    Cpy(0x02);
    if (C()) goto CODE_23EA06;
    Ldy(0x02);
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(kTileClimbable);
    if (Z()) goto CODE_23EA06;
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    LdaLongY(0x2E);
    Sta(Ram::BattleMode_TileMariosHeadIsIn + x);
CODE_23EA06:
    Ldy(0x0F);
    Dey();
    if (N()) return;
    goto CODE_23E871;
}

// CODE_23EA0F ($23EA0F; line 43391; added by M9duel1): the kicked block's
// cell ($02) blanked on screen -- two stripe rows of two tiles each in the
// Layer 1 map ($0800 + row * $40 + column * 2).
void LevelEngine::CODE_23EA0F() {
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x08);
    Sta(0x03);
    Lda(0x02);
    And(0xF0);
    Asl();
    RolM(0x03);
    Asl();
    RolM(0x03);
    Sta(0x04);
    Lda(0x02);
    Asl();
    And(0x1F);
    Clc();
    AdcM(0x04);
    Sta(StripeImageUploadTable::HighByte(0) + y);
    Clc();
    Adc(0x20);
    Sta(StripeImageUploadTable::HighByte(3) + y);
    Lda(0x03);
    And(0xDF);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Sta(StripeImageUploadTable::LowByte(3) + y);
    Rep(0x20);
    LdaImm(kStripeLength);
    Sta(StripeImageUploadTable::LowByte(1) + y);
    Sta(StripeImageUploadTable::LowByte(4) + y);
    LdaImm(kStripeBlankTile);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    Sta(StripeImageUploadTable::LowByte(5) + y);
    LdaImm(kStripeEnd);
    Sta(StripeImageUploadTable::LowByte(6) + y);
    Sep(0x20);
    Tya();
    Clc();
    Adc(0x0C);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_23EA61 ($23EA61; line 43433; added by M9duel1): the cell at ($01,
// $00) ($02 = its index, Y too), $FE/$FF aliased through DATA_21EC57;
// carry set when it is solid (at least the wall threshold for its quarter
// of the tile numbers). A returns the cell.
void LevelEngine::CODE_23EA61() {
    Lda(0x01);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x00);
    Tay();
    Sty(0x02);
    LdaImm(kTileMapLo);
    Sta(0x2E);
    LdaImm(kTileMapHi);
    Sta(0x2F);
    LdaImm(kTileMapBank);
    Sta(0x30);
    LdaLongY(0x2E);
    Cmp(kTileAlias);
    if (!C()) goto CODE_23EA84;
    And(0x01);
    Tay();
    Lda(kDATA_21EC57 + y);
CODE_23EA84:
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

// CODE_23EA95 ($23EA95; line 43469): the tile probe for Battle sprite X
// (the player arrays' index X + 2).
void LevelEngine::CODE_23EA95() {
    Txa();
    Clc();
    Adc(0x02);
    Tax();
    CODE_23E864();
    Ldx(0x190E);
}

// CODE_23EAA1 ($23EAA1; line 43480): draw player X as four 8x8s (a copy in
// OAM $30+ wraps him past the right edge), flipped to his facing -- a dead
// player never, the winner's win pose not either -- and hidden off the
// screen or while his (unused) flash timer blinks.
void LevelEngine::CODE_23EAA1() {
    Lda(Ram::BattleMode_MariosYPosHi + x);
    if (!N()) goto CODE_23EAAE;
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Cmp(0xF0);
    if (C()) goto CODE_23EAB1;
    return;

CODE_23EAAE:
    if (Z()) goto CODE_23EAB1;
    return;

CODE_23EAB1:
    Lda(Ram::BattleMode_MariosUnusedFlashingTimer + x);
    if (Z()) goto CODE_23EABD;
    Lda(Ram::Global_FrameCounter);
    And(0x02);
    if (Z()) goto CODE_23EABD;
    return;

CODE_23EABD:
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tay();
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sta(OAMBuffer::XDisp(0x20) + y);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sta(OAMBuffer::YDisp(0x20) + y);
    LdaImm(kPlayerPaletteMario);
    Sta(0x0A);
    Lda(0x190E);
    if (Z()) goto CODE_23EADD;
    LdaImm(kPlayerPaletteLuigi);
    Sta(0x0A);
CODE_23EADD:
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    Tax();
    Lda(kDATA_21ED16 + x);
    OraM(0x0A);
    Sta(OAMBuffer::Prop(0x20) + y);
    Ldx(0x190E);
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x02);
    if (Z()) goto CODE_23EAFA;
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    BitImm(0x01);
    if (!Z()) goto CODE_23EB02;
CODE_23EAFA:
    Lda(OAMBuffer::Prop(0x20) + y);
    And(kPropNoXFlip);
    Sta(OAMBuffer::Prop(0x20) + y);
CODE_23EB02:
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x02);
    if (Z()) goto CODE_23EB3A;
    Lda(Ram::BattleMode_MariosFacingDirection + x);
    BitImm(0x01);
    if (Z()) goto CODE_23EB3A;
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_23EB2D;
    Txa();
    EorM(0x078C);
    And(0x01);
    if (!Z()) goto CODE_23EB2D;
    Lda(Ram::BattleMode_MariosPose + x);
    Cmp(kPoseWin);
    if (!Z()) goto CODE_23EB2D;
    Lda(OAMBuffer::Prop(0x20) + y);
    And(kPropNoXFlip);
    Sta(OAMBuffer::Prop(0x20) + y);
    goto CODE_23EB3A;

CODE_23EB2D:
    Lda(OAMBuffer::XDisp(0x20) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x20) + y);
    LdaImm(0xF8);
    goto CODE_23EB3C;

CODE_23EB3A:
    LdaImm(0x08);
CODE_23EB3C:
    Sta(Abs(0x0000));
    LdaImm(kPlayerTileMario);
    Sta(OAMBuffer::Tile(0x20) + y);
    Cpx(0x00);
    if (Z()) goto CODE_23EB4D;
    LdaImm(kPlayerTileLuigi);
    Sta(OAMBuffer::Tile(0x20) + y);
CODE_23EB4D:
    Lda(OAMBuffer::XDisp(0x20) + y);
    Sta(OAMBuffer::XDisp(0x22) + y);
    Clc();
    AdcM(Abs(0x0000));
    Sta(OAMBuffer::XDisp(0x21) + y);
    Sta(OAMBuffer::XDisp(0x23) + y);
    Lda(OAMBuffer::YDisp(0x20) + y);
    Sta(OAMBuffer::YDisp(0x21) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x22) + y);
    Sta(OAMBuffer::YDisp(0x23) + y);
    Lda(OAMBuffer::Tile(0x20) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x21) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x22) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x23) + y);
    Lda(OAMBuffer::Prop(0x20) + y);
    Sta(OAMBuffer::Prop(0x21) + y);
    Sta(OAMBuffer::Prop(0x22) + y);
    Sta(OAMBuffer::Prop(0x23) + y);
    Sta(0x00);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Cmp(0xF1);
    if (!C()) goto CODE_23EBCA;
    Phy();
    LdaImm(0x08);
    Sta(0x00);
CODE_23EB95:
    Lda(OAMBuffer::XDisp(0x20) + y);
    Sta(OAMBuffer::XDisp(0x30) + y);
    Lda(OAMBuffer::YDisp(0x20) + y);
    Sta(OAMBuffer::YDisp(0x30) + y);
    Lda(OAMBuffer::Tile(0x20) + y);
    Sta(OAMBuffer::Tile(0x30) + y);
    Lda(OAMBuffer::Prop(0x20) + y);
    Sta(OAMBuffer::Prop(0x30) + y);
    Tya();
    Clc();
    Adc(0x04);
    Tay();
    DecM(0x00);
    if (!Z()) goto CODE_23EB95;
    Pla();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x30) + y);
    Sta(OAMTileSizeBuffer::Slot(0x32) + y);
    Sta(OAMTileSizeBuffer::Slot(0x31) + y);
    Sta(OAMTileSizeBuffer::Slot(0x33) + y);
    goto CODE_23EBCE;

CODE_23EBCA:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_23EBCE:
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x20) + y);
    Sta(OAMTileSizeBuffer::Slot(0x21) + y);
    Sta(OAMTileSizeBuffer::Slot(0x22) + y);
    Sta(OAMTileSizeBuffer::Slot(0x23) + y);
}

// CODE_23EBDD ($23EBDD; line 43646): the players against each other --
// neither dead, no contact cooldown ($18B9, counted down otherwise): both
// hitboxes, and on contact both back to state 1 with an 8-frame cooldown,
// then CODE_23EC17's bounce.
void LevelEngine::CODE_23EBDD() {
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x02);
    if (Z()) return;
    Lda(Ram::BattleMode_LuigisState);
    Cmp(0x02);
    if (Z()) return;
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision);
    if (!Z()) goto CODE_23EC13;
    LdxImm(0x01);
    LdyImm(0x04);
CODE_23EBF4:
    CODE_23ECAC();
    Dey();
    Dey();
    Dey();
    Dey();
    Dex();
    if (!N()) goto CODE_23EBF4;
    CODE_23ECC9();
    if (!C()) return;
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState);
    Sta(Ram::BattleMode_LuigisState);
    LdaImm(0x08);
    Sta(Ram::BattleMode_DisableMarioToLuigiCollision);
    CODE_23EC17();
    return;

CODE_23EC13:
    DecM(Ram::BattleMode_DisableMarioToLuigiCollision);
}

} // namespace Games::SMB3
