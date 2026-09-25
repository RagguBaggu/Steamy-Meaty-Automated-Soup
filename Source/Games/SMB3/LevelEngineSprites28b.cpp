// The level engine's routines, $28C96F-$28D8E1 (M5, the sprites; see LevelEngine.h):
// the end-of-level card's states (the roulette box, the card flying up
// into the status bar, the three-card bonus and its 1-ups), the card
// bookkeeping and the "course clear" setup they share, the mini chest, the
// goal sphere's fall, a few Bob-omb leaves and the start of Boom Boom.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.
// Every routine here runs with DB = $21.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21ADBC = 0x21ADBC;  // the mini chest's $1FE9 per prize
constexpr uint32_t kDATA_21BF57 = 0x21BF57;  // the card's OAM palette bits per frame
constexpr uint32_t kDATA_21BF66 = 0x21BF66;  // the card's frame while it flips
constexpr uint32_t kDATA_21BF6E = 0x21BF6E;  // CODE_28CCF7's stripe start/end offsets
constexpr uint32_t kDATA_21BF71 = 0x21BF71;  // and the stripe bytes
constexpr uint32_t kDATA_21BFB2 = 0x21BFB2;  // the bonus 1-ups per three-card set
constexpr uint32_t kDATA_21BFB7 = 0x21BFB7;  // the bonus text's tiles
constexpr uint32_t kDATA_21BFB9 = 0x21BFB9;  // the card's stripe words (dw), top row
constexpr uint32_t kDATA_21BFBA = 0x21BFBA;  // the bonus text's X
constexpr uint32_t kDATA_21BFBC = 0x21BFBC;  // the bonus count's tile per set
constexpr uint32_t kDATA_21BFD1 = 0x21BFD1;  // the card's stripe words (dw), bottom row
constexpr uint32_t kDATA_21BFF1 = 0x21BFF1;  // $0689 per roulette frame
constexpr uint32_t kDATA_21BFF4 = 0x21BFF4;  // the card got per roulette frame
constexpr uint32_t kDATA_21C0AB = 0x21C0AB;  // the mini chest prize's draw kind (bit 7)
constexpr uint32_t kDATA_21C0B9 = 0x21C0B9;  // the Pile Driver's hop X speed per side of the player
constexpr uint32_t kDATA_21C0BB = 0x21C0BB;  // its brick's lift per crouch frame (6)
constexpr uint32_t kDATA_21C0C1 = 0x21C0C1;  // its break's pieces: Y offset low, per piece (5)
constexpr uint32_t kDATA_21C0C6 = 0x21C0C6;  // and Y offset high
constexpr uint32_t kDATA_21C0D0 = 0x21C0D0;  // and Y speed
constexpr uint32_t kDATA_21C0D5 = 0x21C0D5;  // and X speed (piece 4 is the Micro-Goomba)
constexpr uint32_t kDATA_21C12A = 0x21C12A;  // Boom Boom's slide speed per side
constexpr uint32_t kDATA_21C130 = 0x21C130;  // Boom Boom's crouch frames
// Bank $22.
constexpr uint32_t kDATA_228B5C = 0x228B5C;  // 24-bit graphics pointers for CODE_2AFDFA
// Bank $28.
constexpr uint32_t kDATA_28C9FD = 0x28C9FD;  // the card's graphics per frame and step
constexpr uint32_t kDATA_28CEAD = 0x28CEAD;  // the three-of-a-kind flashing colours (dw)
constexpr uint32_t kDATA_28CECD = 0x28CECD;  // their offset per $0245

// The Pile Driver's fifth OAM entry, the Micro-Goomba under its brick.
constexpr uint8_t kPileDriverGoombaTile = 0xFF;
constexpr uint8_t kPileDriverGoombaProp = 0x22;   // priority 2, palette 1
constexpr uint8_t kPileDriverGoombaXFlip = 0x40;  // on alternate $10-frame phases of $0565

constexpr uint32_t Card(uint32_t i) { return IndividualPlayerData::CardSlots(0) + i; }
// `.b dp,x` with a 16-bit X wraps in bank 0.
constexpr uint32_t Dp(uint32_t address) { return address & 0xFFFF; }

} // namespace

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C96F ($28C96F; line
// 114219): draw the card.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C96F() {
    CODE_28CE71();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C974 ($28C974; line
// 114223): state 1, the card rising out of the box -- then its flip.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C974() {
    LdaImm(0x01);
    Sta(0x02D9);
    LdaImm(0xFF);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    Lda(0x0518 + x);
    if (Z()) goto CODE_28C9B6;
    Lsr();
    Tay();
    if (!Z()) goto CODE_28C98F;
    IncM(0xA7 + x);
    LdaImm(0x00);
    Tay();
    Sta(0x0689 + x);
CODE_28C98F:
    Lda(kDATA_21BF66 + y);
    Sta(0x0669 + x);
    CODE_28CE71();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(OAMBuffer::Prop(0) + y);
    Ora(0x01);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Lda(OAMBuffer::Prop(1) + y);
    Ora(0x01);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Sep(0x10);
    return;
CODE_28C9B6:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0x0F);
    Cmp(0x07);
    if (Z()) goto CODE_28C9C2;
    CODE_27A7F0();
CODE_28C9C2:
    CODE_27A7D9();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    if (Z()) goto CODE_28C9D0;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x10);
    if (C()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5(); return; }
CODE_28C9D0:
    Lda(0x0216);
    Sec();
    Sbc(0x03);
    Sta(0x0216);
    Sta(0x0543);
    Cmp(0x11);
    if (C()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5(); return; }
    LdaImm(0x10);
    Sta(0x0518 + x);
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5 ($28C9E5; line
// 114277): every fourth frame, step the card's frame back three (wrapping
// in 3..$0E), then draw it.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5() {
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_28C9FA;
    Lda(0x0669 + x);
    Sec();
    Sbc(0x03);
    Cmp(0x03);
    if (C()) goto CODE_28C9F7;
    Adc(0x0C);
CODE_28C9F7:
    Sta(0x0669 + x);
CODE_28C9FA:
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C96F();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA09 ($28CA09; line
// 114296): state 2, upload the card's graphics in four steps.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA09() {
    CODE_28CED1();
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E(); return; }
    Lda(0x0689 + x);
    Sta(0xD8);
    Phx();
    Lda(0xED);
    Asl();
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_28C9FD + x);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_228B5C + x);
    Sta(0xD8);
    Lda(kDATA_228B5C + 0x01 + x);
    Sta(0xD9);
    Lda(kDATA_228B5C + 0x02 + x);
    Sta(0xDA);
    CODE_2AFDFA();
    LdaImm(0x01);
    Sta(0x02BB);
    Stz(0x0238);
    Plx();
    IncM(0x0689 + x);
    Lda(0x0689 + x);
    Cmp(0x04);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E(); return; }
    IncM(0xA7 + x);
    LdaImm(0x80);
    Sta(0x0518 + x);
    CODE_28CD3E();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E ($28CA5E; line
// 114335): RTS.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E() {}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5F ($28CA5F; line
// 114338): state 3, the card in the status bar -- at $0518 = $50 the
// Layer 3 "course clear" goes away and the card's stripe is written.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5F() {
    CODE_28CED1();
    LdaImm(0xFF);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    Lda(0x0518 + x);
    Cmp(0x50);
    if (!C()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA92(); return; }
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA95(); return; }
    Stz(0x02D1);
    Stz(Ram::Level_Layer3BGFromHeader);
    Lda(0x0208);
    Ora(0x04);
    Sta(0x0208);
    Lda(0x0209);
    And(0xFB);
    Sta(0x0209);
    LdaImm(0x2E);
    Sta(0x28);
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA8A();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA8A ($28CA8A; line
// 114356): start the card's blink and write it into the status bar.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA8A() {
    LdaImm(0x30);
    Sta(0x0520 + x);
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CCAB();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA92 ($28CA92; line 114361).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA92() {
    CODE_28CD15();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA95();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA95 ($28CA95; line
// 114363): once the music and $0518 are both done, the bonus check.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA95() {
    CODE_278A17();
    OraM(0x0518 + x);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5E(); return; }
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB42();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAA1 ($28CAA1; line
// 114369): state 4, the card flying up off the screen.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAA1() {
    LdaImm(0x01);
    Sta(0x02D9);
    CODE_27A7D9();
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (Z()) goto CODE_28CAB6;
    IncM(0xA7 + x);
    LdaImm(0x60);  // USA: the else arm ($48 is PAL's)
    Sta(0x0518 + x);
CODE_28CAB6:
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C9E5();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAB9();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAB9 ($28CAB9; line
// 114384): the player walks off to the right, the P-meter held.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAB9() {
    CODE_28CD4F();
    LdaImm(0x41);
    Sta(0xBD);
    Stz(Ram::Level_Player_FlightTimer);
    Stz(Ram::Level_Player_XSpeed);
    Lda(0x0280);
    Cmp(0x7F);
    if (!Z()) goto CODE_28CACF;
    Sta(Ram::Global_FilledInPMeterSegments);
CODE_28CACF:
    LdyImm(0x01);
    Lda(Ram::Global_FilledInPMeterSegments);
    Cmp(0x7F);
    if (!Z()) goto CODE_28CAD9;
    Tay();
CODE_28CAD9:
    Sty(0x0280);
    Lda(0xA6);
    if (!Z()) return;
    LdyImm(0xFF);
    Sty(Ram::Level_Player_GoalWalkAnimationTimer);
    Lda(Ram::Level_Player_OnScreenXPos);
    Lsr();
    Cmp(0x10);
    if (!Z()) return;
    Sty(Ram::Level_Player_FreezePlayerTimer);
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAF0 ($28CAF0; line
// 114414): state 5, "you got a card" -- the text, then the card lands in
// the status bar; with three cards, the bonus.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAF0() {
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAB9();
    LdyImm(0x2F);
    Lda(0x0518 + x);
    Cmp(0x1E);
    if (Z()) goto CODE_28CB0E;
    LdyImm(0x30);
    Cmp(0x02);
    if (Z()) goto CODE_28CB0E;
    Cmp(0x01);
    if (!Z()) goto CODE_28CB26;
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA8A();
    CODE_28CD3E();
    LdyImm(0x00);
CODE_28CB0E:
    Sty(0x28);
    Stz(0x02D1);
    Stz(Ram::Level_Layer3BGFromHeader);
    Lda(0x0208);
    Ora(0x04);
    Sta(0x0208);
    Lda(0x0209);
    And(0xFB);
    Sta(0x0209);
CODE_28CB26:
    CODE_278A17();
    OraM(0x0518 + x);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB63(); return; }
    Lda(Ram::Level_Player_OnScreenXPos);
    Lsr();
    Cmp(0x10);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB63(); return; }
    CODE_28CCEF();
    Lda(Card(2) + y);
    if (Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB60(); return; }
    LdaImm(0x04);
    Sta(0x68 + x);
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB42();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB42 ($28CB42; line
// 114451): start the bonus 1-ups (state 6).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB42() {
    CODE_28CCEF();
    Tya();
    Sta(0x0691 + x);
    Ldy(0x68 + x);
    Lda(kDATA_21BFB2 + y);
    Sta(0x0689 + x);
    LdaImm(0x06);
    Sta(0xA7 + x);
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_28CD3B();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB60 ($28CB60; line 114466).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB60() {
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB98();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB63();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB63 ($28CB63; line 114468).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB63() {
    Lda(0x0518 + x);
    if (!Z()) return;
    CODE_28CD15();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB6C ($28CB6C; line
// 114475): state 6, the bonus 1-ups being paid out.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB6C() {
    LdaImm(0xFF);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    CODE_28CD4F();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBCE();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x80);
    if (!C()) goto CODE_28CB87;
    LdaImm(0x40);
    Sta(0x0518 + x);
    CODE_27A7D9();
    return;
CODE_28CB87:
    Lda(0x0518 + x);
    if (Z()) goto CODE_28CB93;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Eor(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    return;
CODE_28CB93:
    Lda(0x0689 + x);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA1(); return; }
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB98();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB98 ($28CB98; line
// 114499): go to state 7.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB98() {
    LdaImm(0x07);
    Sta(0xA7 + x);
    LdaImm(0x80);
    Sta(0x0518 + x);
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA1();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA1 ($28CBA1; line
// 114504): RTS.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA1() {}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA2 ($28CBA2; line
// 114507): state 7, the wait before leaving the level (a full set of
// three cards is cleared).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA2() {
    CODE_28CED1();
    CODE_28CD4F();
    CODE_28CCEF();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28CBC7;
    Sta(0x0713);
    IncM(0x0014);
    Lda(Card(2) + y);
    if (Z()) goto CODE_28CBC7;
    LdaImm(0x00);
    Sta(Card(0) + y);
    Sta(Card(1) + y);
    Sta(Card(2) + y);
    return;
CODE_28CBC7:
    Lda(0x68 + x);
    if (!Z()) { SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBCE(); return; }
    CODE_28CD15();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBCE ($28CBCE; line
// 114528): pay a bonus 1-up every $20 frames, draw the "nUP" text (the
// player's pose $A6 through CODE_22E000's OAM slot) and cycle the cards.
// X is 16-bit from the REP #$10 to the SEP #$10, so both `LDX.b $9B`s read
// $9C too, as the cartridge does.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBCE() {
    Lda(0x0689 + x);
    if (Z()) goto CODE_28CBE9;
    Lda(Ram::Global_FrameCounter);
    And(0x1F);
    if (!Z()) goto CODE_28CBE9;
    LdaImm(Def::Define_SMAS_Sound0063_1up);
    Sta(Ram::Global_SoundCh3);
    Ldx(Ram::Level_Player_CurrentCharacter);
    IncM(Ram::Level_Player_MariosLives + x);
    Ldx(0x9B);
    DecM(0x0689 + x);
CODE_28CBE9:
    CODE_28CED1();
    Phx();
    LdaImm(0xA6);
    Sta(Ram::Level_Player_CurrentPose);
    CODE_22E000();
    Plx();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x00);
    Rep(0x10);
    Ldy(0xC6 + x);
    LdxImm(0x0002);
CODE_28CC01:
    Lda(0x00);
    Cmp(0xE0);
    if (C()) goto CODE_28CC10;
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
CODE_28CC10:
    Lda(kDATA_21BFB7 + x);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    LdaImm(0x22);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Lda(kDATA_21BFBA + x);
    Bit(0x0216);
    if (!N()) goto CODE_28CC2D;
    Clc();
    Adc(0x08);
CODE_28CC2D:
    Sec();
    SbcM(0x0210);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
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
    Dex();
    if (!N()) goto CODE_28CC01;
    Ldx(0x9B);
    Lda(Dp(0x68 + x));
    Tax();
    Lda(kDATA_21BFBC + x);
    Sta(0x07FA + y);
    Ina();
    Sta(0x07FE + y);
    LdaImm(0x22);
    Sta(0x07FB + y);
    Sta(0x07FF + y);
    Ldx(0x9B);
    Sep(0x10);
    Ldy(0x0691 + x);
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (Z()) goto CODE_28CC90;
    Lda(Card(0) + y);
    Pha();
    LdaImm(0x00);
    Sta(Card(0) + y);
    CODE_20F5A7();
    Ldx(0x9B);
    Ldy(0x0691 + x);
    Pla();
    Sta(Card(0) + y);
    if (!Z()) return;
CODE_28CC90:
    CODE_20F5A7();
    Ldx(0x9B);
    Ldy(0x0691 + x);
    Iny();
    Cpy(0x03);
    if (!Z()) goto CODE_28CCA0;
    LdyImm(0x00);
CODE_28CCA0:
    Cpy(0x26);
    if (!Z()) goto CODE_28CCA6;
    LdyImm(0x23);
CODE_28CCA6:
    Tya();
    Sta(0x0691 + x);
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CCAB ($28CCAB; line
// 114643): write the card into the status bar's stripe -- CODE_28CCF7's
// stripe, then its four tile words patched in by card and by $0216's sign.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CCAB() {
    LdyImm(0x00);
    Lda(0x0216);
    if (!N()) goto CODE_28CCB3;
    Iny();
CODE_28CCB3:
    CODE_28CCF7();
    CODE_28CD3E();
    Asl();
    Asl();
    Tay();
    Lda(0x0216);
    if (!N()) goto CODE_28CCC2;
    Iny();
CODE_28CCC2:
    Tya();
    Asl();
    Tay();
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x02);
    Sta(0x00);
CODE_28CCCC:
    Rep(0x20);
    Lda(kDATA_21BFB9 + y);
    Sta(0x15F6 + x);
    Sta(0x15E6 + x);
    Lda(kDATA_21BFD1 + y);
    Sta(0x15FE + x);
    Sta(0x15EE + x);
    Sep(0x20);
    Iny();
    Iny();
    Iny();
    Iny();
    Inx();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_28CCCC;
    CODE_28CD3B();
}

// CODE_28CCEF ($28CCEF; line 75875): Y = the current player's offset into
// SMB3_IndividualPlayerData (0 for Mario, $23 for Luigi).
void LevelEngine::CODE_28CCEF() {
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) return;
    LdyImm(0x23);
}

// CODE_28CCF7 ($28CCF7; line 75884): copy stripe Y of DATA_21BF71 into the
// stripe image table.
void LevelEngine::CODE_28CCF7() {
    Lda(kDATA_21BF6E + 0x01 + y);
    Sta(0x00);
    Ldx(kDATA_21BF6E + y);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
CODE_28CD02:
    Lda(kDATA_21BF71 + x);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Inx();
    CpxM(0x00);
    if (!C()) goto CODE_28CD02;
    Dey();
    Sty(Ram::Global_StripeImageUploadIndexLo);
    CODE_28CD3B();
}

// CODE_28CD15 ($28CD15; line 75902): blink the newest card in the status
// bar (blank on alternate $10-frame halves while $0520 is 0).
void LevelEngine::CODE_28CD15() {
    CODE_28CD3E();
    Lda(Ram::Global_FrameCounter);
    And(0x10);
    OraM(0x0520 + x);
    if (!Z()) goto CODE_28CD37;
    LdaImm(0x00);
    Sta(Card(0) + y);
    Tya();
    Pha();
    CODE_20F5A7();
    Pla();
    Tay();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Sta(Card(0) + y);
    return;
CODE_28CD37:
    CODE_20F5A7();
    CODE_28CD3B();
}

// CODE_28CD3B ($28CD3B; line 75922): X = the sprite slot.
void LevelEngine::CODE_28CD3B() {
    Ldx(0x9B);
}

// CODE_28CD3E ($28CD3E; line 75926): $0669 = the player's last non-empty
// card slot (Y its index). An empty hand scans on below the slots (Luigi's
// scan runs into Mario's data) -- as the cartridge does.
void LevelEngine::CODE_28CD3E() {
    CODE_28CCEF();
    Iny();
    Iny();
CODE_28CD43:
    Lda(Card(0) + y);
    if (!Z()) goto CODE_28CD4B;
    Dey();
    if (!N()) goto CODE_28CD43;
CODE_28CD4B:
    Sta(0x0669 + x);
}

// CODE_28CD4F ($28CD4F; line 75941): hide the player's twelve OAM tiles
// left of X = $40 (the player walking off behind the card).
void LevelEngine::CODE_28CD4F() {
    Rep(0x10);
    Ldy(0xC4);
    LdaImm(0x0B);
    Sta(0x00);
CODE_28CD57:
    Lda(OAMBuffer::XDisp(0) + y);
    Cmp(0x40);
    if (C()) goto CODE_28CD63;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0) + y);
CODE_28CD63:
    Iny();
    Iny();
    Iny();
    Iny();
    DecM(0x00);
    if (!N()) goto CODE_28CD57;
    Sep(0x10);
}

// CODE_28CD6E ($28CD6E; line 75964): the player touched the roulette box
// -- turn every on-screen sprite into a spinning coin, clear the rest,
// take the card, and start the course-clear music (or, with three of a
// kind, the bonus).
void LevelEngine::CODE_28CD6E() {
    Stz(Ram::Level_Player_StarPowerTimer);
    Stz(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Stz(Ram::Level_PSwitchTimer);
    Stz(0x05FC);
    Stz(Ram::Level_Player_YSpeed);
    Stz(Ram::Level_FireSpr_CurrentState);
    Stz(Ram::Level_FireSpr_CurrentState + 0x01);
    CODE_23C463();
    LdyImm(0x09);
    LdaImm(Def::SpriteID_ExtSpr00_NoSprite);
CODE_28CD8A:
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Dey();
    if (!N()) goto CODE_28CD8A;
    LdxImm(0x04);
CODE_28CD92:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_28CDE5;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr007_SecretToadHouseWarp);
    if (Z()) goto CODE_28CDE0;
    LdyImm(0x00);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Entry2();
    LdyImm(0x00);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2();
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28CDE0;
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdaImm(Def::SpriteID_ExtSpr11_SpinningCoin);
    Sta(Ram::Level_ExtSpr_SpriteID + x);
    Lda(0x5F + x);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    Lda(0x44 + x);
    Sta(Ram::Level_ExtSpr_XPosHi + x);
    Lda(0x71 + x);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Lda(0x56 + x);
    Sta(Ram::Level_ExtSpr_YPosHi + x);
    LdaImm(0xD8);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    LdaImm(0x1F);
    Sta(0x0518 + x);
    LdaImm(0x08);
    goto CODE_28CDE2;  // BNE, always taken
CODE_28CDE0:
    LdaImm(0x00);
CODE_28CDE2:
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_28CDE5:
    Dex();
    if (!N()) goto CODE_28CD92;
    Ldx(0x9B);
    LdaImm(0x81);
    Sta(Ram::Level_FreezeTimeLimitFlag);
    Sta(0x7E3973);
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xD8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Ldy(0x0669 + x);
    Lda(kDATA_21BFF1 + y);
    Sta(0x0689 + x);
    Lda(kDATA_21BFF4 + y);
    Sta(0x0669 + x);
    Iny();
    Tya();
    CODE_20F60D();
    Ldx(0x9B);
    LdaImm(0x04);
    Sta(0xA7 + x);
    Lda(0x02D1);
    if (!Z()) goto CODE_28CE26;
    DecM(0x02D1);
    LdaImm(0xFF);
    Sta(0x021A);
    Stz(0x021B);
CODE_28CE26:
    LdaImm(Def::LevelMusic_PassedLevel);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_MidwayPoint);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0xA8);  // USA: the else arm ($8C is PAL's)
    Sta(0x02E3);
    LdaImm(0x00);
    Sta(0x02E4);
    CODE_28CCEF();
    Lda(Card(2) + y);
    if (Z()) return;
    Pha();
    LdaImm(Def::LevelMusic_Victory);
    Sta(Ram::Global_MusicCh1);
    Pla();
    CmpM(Card(0) + y);
    if (!Z()) return;
    CmpM(Card(1) + y);
    if (!Z()) return;
    Sta(0x68 + x);
    LdaImm(0x01);
    Sta(0xA7 + x);
    LsrM(Ram::Level_FreezeTimeLimitFlag);
    LdaImm(Def::LevelMusic_PassedBoss);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_LouderFireworksBang);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0xE0);  // USA: the else arm ($B0 is PAL's)
    Sta(0x02E3);
    LdaImm(0x00);
    Sta(0x02E4);
}

// CODE_28CE71 ($28CE71; line 76090): draw the card, frame $0669 (below
// $0F: its palette bits from DATA_21BF57, the right half mirrored).
void LevelEngine::CODE_28CE71() {
    Lda(0x0669 + x);
    CODE_279DF9();
    CODE_279F91();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Cmp(0x0F);
    if (C()) return;
    Tay();
    Rep(0x30);
    Lda(0xC6 + x);
    Tax();
    Sep(0x20);
    Lda(OAMBuffer::Prop(0) + x);
    And(0xB9);
    OraM(kDATA_21BF57 + y);
    Sta(OAMBuffer::Prop(0) + x);
    Sta(OAMBuffer::Prop(2) + x);
    Eor(0x40);
    Sta(OAMBuffer::Prop(1) + x);
    Sta(OAMBuffer::Prop(3) + x);
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_28CEA8 ($28CEA8; line 76118).
void LevelEngine::CODE_28CEA8() {
    CODE_27A4C7();
}

// CODE_28CED1 ($28CED1; line 76133): with three matching cards, flash
// colour $36 on odd frames.
void LevelEngine::CODE_28CED1() {
    Phx();
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_28CED9;
    LdxImm(IndividualPlayerData::Stride);
CODE_28CED9:
    Lda(Card(0) + x);
    CmpM(Card(1) + x);
    if (!Z()) goto CODE_28CF06;
    CmpM(Card(2) + x);
    if (!Z()) goto CODE_28CF06;
    Lda(Ram::Global_FrameCounter);
    BitImm(0x01);
    if (Z()) goto CODE_28CF06;
    Ldx(0x0245);
    And(0x07);
    Dea();
    Clc();
    AdcM(kDATA_28CECD - 0x01 + x);
    Tax();
    Rep(0x20);
    Lda(kDATA_28CEAD + x);
    Sta(PaletteMirror::LowByte(0x36));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
CODE_28CF06:
    Plx();
}

// SMB3_NorSpr052_MiniChest_Status01_Main ($28D011; line 116143).
void LevelEngine::SMB3_NorSpr052_MiniChest_Status01_Main() {
    Lda(Ram::Level_CurrentMiniChestPrize);
    Sta(0x68 + x);
    LdaImm(0x1F);
    Sta(0x0518 + x);
}

// SMB3_NorSpr052_MiniChest_Status02_Main ($28D01D; line 116158): the mini
// chest -- opened by touch, its prize rises, waits and goes into the
// reserve inventory.
void LevelEngine::SMB3_NorSpr052_MiniChest_Status02_Main() {
    Lda(0x0518 + x);
    if (Z()) goto CODE_28D02F;
    Cmp(0x18);
    if (!Z()) return;
    LdaImm(Def::Define_SMAS_Sound0063_OpenBox1);
    Sta(Ram::Global_SoundCh3);
    SMB3_NorSpr052_MiniChest_Status02_CODE_28D0B3();
    return;
CODE_28D02F:
    Lda(0x4D + x);
    if (!Z()) goto CODE_28D065;
    SMB3_NorSpr04A_GoalSphere_Status02_CODE_28D72F();
    CODE_27A313();
    if (!C()) goto CODE_28D05B;
    LdaImm(Def::Define_SMAS_Sound0063_RisingItem);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x01);
    Sta(0x02D9);
    Sta(Ram::Level_FreezeTimeLimitFlag);
    IncM(0x4D + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Ldy(0x68 + x);
    Lda(kDATA_21ADBC + y);
    Sta(0x1FE9 + x);
    SMB3_NorSpr052_MiniChest_Status02_CODE_28D0B3();
CODE_28D05B:
    LdaImm(0x00);
    Sta(0x0669 + x);
    CODE_279EBC();
    return;
CODE_28D065:
    Lda(0x0520 + x);
    if (Z()) goto CODE_28D073;
    Cmp(0x01);
    if (Z()) goto CODE_28D087;
    And(0x0C);
    if (!Z()) goto CODE_28D09C;
    return;
CODE_28D073:
    CODE_27A7E5();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28D09C;
    LdaImm(0x70);
    Sta(0x0520 + x);
    LdaImm(Def::Define_SMAS_Sound0060_GotItemTweet);
    Sta(Ram::Global_SoundCh1);
    goto CODE_28D09C;  // BNE, always taken
CODE_28D087:
    Lda(Ram::Level_CurrentMiniChestPrize);
    SMB3_AddNewItemToReserveInventory_Main();
    Ldx(0x9B);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x60);
    Sta(0x1CF1);
    return;
CODE_28D09C:
    Lda(Ram::Level_CurrentMiniChestPrize);
    Tay();
    Sta(0x0669 + x);
    Lda(kDATA_21C0AB + y);
    if (!N()) goto CODE_28D0AE;
    CODE_279EDE();
    return;
CODE_28D0AE:
    CODE_279EBC();
}

// SMB3_NorSpr052_MiniChest_Status02_CODE_28D0B3 ($28D0B3; line 116235): a
// puff of smoke at the chest (the free-slot search's result unchecked).
void LevelEngine::SMB3_NorSpr052_MiniChest_Status02_CODE_28D0B3() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    LdaImm(Def::SpriteID_ExtSpr16_SmokePuff);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x1F);
    Sta(0x06C7 + y);
}

// CODE_28D145 ($28D145; line 76177): Z/C from the slot's status - 2.
void LevelEngine::CODE_28D145() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
}

// SMB3_NorSpr06B_JumpingFakeBrick_Status02_Main ($28D14B; line 117900): the
// Pile Driver Micro-Goomba. Out of status 2 (hit from below, a shell, a
// tail) its brick breaks into four pieces and the Micro-Goomba. Otherwise:
// once the player is within $30 pixels it crouches for $28 frames, then hops
// ($A0) toward him and waits $70 frames; the hop's gravity is its own.
void LevelEngine::SMB3_NorSpr06B_JumpingFakeBrick_Status02_Main() {
    CODE_28D145();
    if (Z()) goto CODE_28D154;
    CODE_28D2AA();
    return;
CODE_28D154:
    CODE_279BC4();
    Lda(0x9C);
    if (Z()) goto CODE_28D15F;
    SMB3_NorSpr06B_JumpingFakeBrick_Status02_CODE_28D1EB();  // BRL
    return;
CODE_28D15F:
    Lda(Ram::NorSpr06B_JumpingFakeBrick_JumpingAnimationTimer + x);
    if (Z()) goto CODE_28D17B;
    DecM(Ram::NorSpr06B_JumpingFakeBrick_JumpingAnimationTimer + x);
    if (!Z()) goto CODE_28D191;
    LdaImm(0xA0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x70);
    Sta(Ram::NorSpr06B_JumpingFakeBrick_WaitBeforeJumpingAgainTimer + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C0B9 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    goto CODE_28D191;
CODE_28D17B:
    Lda(Ram::NorSpr06B_JumpingFakeBrick_WaitBeforeJumpingAgainTimer + x);
    if (!Z()) goto CODE_28D191;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x30);
    Cmp(0x60);
    if (C()) goto CODE_28D191;
    LdaImm(0x28);
    Sta(Ram::NorSpr06B_JumpingFakeBrick_JumpingAnimationTimer + x);
CODE_28D191:
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28D1A3;
    Cmp(0x70);
    if (C()) goto CODE_28D1B6;
    goto CODE_28D1A7;  // BCC: always taken
CODE_28D1A3:
    SMB3_UnnecessaryInvertARt_Main();
CODE_28D1A7:
    Lsr();
    Lsr();
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28D1AF;
    Lsr();
    Lsr();
CODE_28D1AF:
    Clc();
    Adc(0x01);
    AdcM(Ram::Level_NorSpr_YSpeed + x);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28D1B6:
    CODE_278B93();
    CODE_279B6C();
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_28D1C8;
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28D1C8:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28D1E1;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x20);
    if (!C()) goto CODE_28D1D9;
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
CODE_28D1D9:
    CODE_278B67();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28D1E1:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_28D1EB;
    CODE_279906();
CODE_28D1EB:
    SMB3_NorSpr06B_JumpingFakeBrick_Status02_CODE_28D1EB();
}

// SMB3_NorSpr06B_JumpingFakeBrick_Status02_CODE_28D1EB ($28D1EB; line
// 117986): draw the brick a pixel higher and never flipped, lifted by
// DATA_21C0BB while it crouches or rises, and the Micro-Goomba under it.
void LevelEngine::SMB3_NorSpr06B_JumpingFakeBrick_Status02_CODE_28D1EB() {
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0xBF);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EDE();
    Rep(0x10);
    Ldy(Dp(0xC6 + x));
    Sty(0xD8);
    Lda(OAMBuffer::YDisp(0) + y);
    Sec();
    Sbc(0x01);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(OAMBuffer::YDisp(1) + y);
    Sbc(0x01);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(OAMBuffer::YDisp(2) + y);
    Sec();
    Sbc(0x01);
    Sta(OAMBuffer::YDisp(2) + y);
    Lda(OAMBuffer::YDisp(3) + y);
    Sbc(0x01);
    Sta(OAMBuffer::YDisp(3) + y);
    Lda(OAMBuffer::Prop(1) + y);
    And(0x3F);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Sep(0x10);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) return;  // CODE_28D2A9: RTL
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Asl();
    LdaImm(0x02);
    if (C()) goto CODE_28D244;
    Lda(Ram::NorSpr06B_JumpingFakeBrick_JumpingAnimationTimer + x);
    if (Z()) return;  // CODE_28D2A9: RTL
    Lsr();
    Lsr();
    Lsr();
CODE_28D244:
    Tax();
    Rep(0x10);
    Ldy(0xD8);
    Lda(OAMBuffer::YDisp(0) + y);
    Sec();
    SbcM(kDATA_21C0BB + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Lda(OAMBuffer::YDisp(1) + y);
    Sec();
    SbcM(kDATA_21C0BB + x);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(3) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(Dp(Ram::Level_NorSpr_OnScreenYPos + x));
    Clc();
    Adc(0x07);
    Sta(OAMBuffer::YDisp(4) + y);
    Lda(Dp(Ram::Level_NorSpr_OnScreenXPos + x));
    Clc();
    Adc(0x04);
    Sta(OAMBuffer::XDisp(4) + y);
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    LdaImm(0x00);
    if (!C()) goto CODE_28D290;
    LdaImm(kPileDriverGoombaXFlip);
CODE_28D290:
    Ora(kPileDriverGoombaProp);
    Sta(OAMBuffer::Prop(4) + y);
    LdaImm(kPileDriverGoombaTile);
    Sta(OAMBuffer::Tile(4) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(4) + y);
    Sep(0x10);
}

// CODE_28D2AA ($28D2AA; line 76188): break the Pile Driver's brick -- four
// brick pieces and the Micro-Goomba (CODE_28D2AC with $0F = 4).
void LevelEngine::CODE_28D2AA() {
    LdaImm(0x04);
    CODE_28D2AC();
}

// CODE_28D2AC ($28D2AC; line 76190): the break with A = the last piece's
// index; the sprite's slot is freed. Also entered from line 116674.
void LevelEngine::CODE_28D2AC() {
    Sta(0x0F);
    LdaImm(Def::Define_SMAS_Sound0063_BreakBlock);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_28D2B8:
    CODE_28D2C0();
    DecM(0x0F);
    if (!N()) goto CODE_28D2B8;
}

// CODE_28D2C0 ($28D2C0; line 76202): spawn piece $0F into an extended
// sprite slot (9 down): a brick piece, or piece 4, the Micro-Goomba. $06D1
// stays $FF only when a throw block breaks.
void LevelEngine::CODE_28D2C0() {
    LdyImm(0x09);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
    if (N()) return;  // CODE_28D322: RTS
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x02);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x01);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xD8);
    Ldx(0x0F);
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C0C1 + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(0x02);
    AdcM(kDATA_21C0C6 + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(0x01);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(0xD8);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(kDATA_21C0D0 + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(kDATA_21C0D5 + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(Def::SpriteID_ExtSpr13_BrickPiece);
    Cpx(0x04);
    if (!Z()) goto CODE_28D309;
    LdaImm(Def::SpriteID_ExtSpr06_MicroGoomba);
CODE_28D309:
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0xFF);
    Sta(0x06C7 + y);
    Sta(0x06D1 + y);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr05C_ThrowBlock);
    if (Z()) return;  // CODE_28D322: RTS
    LdaImm(0x00);
    Sta(0x06D1 + y);
}

// CODE_28D485 ($28D485; line 76384): a Bob-omb explodes (from bank $27).
void LevelEngine::CODE_28D485() {
    CODE_28D53B();
}

// CODE_28D53B ($28D53B; line 76493): start a Bob-omb's explosion.
void LevelEngine::CODE_28D53B() {
    LdaImm(0x00);
    Sta(0x1FD2 + x);
    LdaImm(0x02);
    Sta(0x68 + x);
    LdaImm(0x28);
    Sta(0x0518 + x);
    LdaImm(Def::Define_SMAS_Sound0063_CannonShoot);
    Sta(Ram::Global_SoundCh3);
    IncM(0x1A49 + x);
    CODE_28D551();
}

// CODE_28D551 ($28D551; line 76503): flash the screen.
void LevelEngine::CODE_28D551() {
    LdaImm(0x20);
    Sta(Ram::Level_ScreenFlashTimer);
}

// SMB3_NorSpr04A_GoalSphere_Status02_Main ($28D6D2; line 115235): the goal
// sphere (what a defeated Boom Boom turns into). Touched while falling: the
// flash, the passed-boss music and the timer-into-score countdown; once that
// is done ($278A17 returns Z), $40 frames, then $0746 = its $4D (Boom Boom's
// fortress lock) and INC $0014 ends the level. Controls stay off throughout.
void LevelEngine::SMB3_NorSpr04A_GoalSphere_Status02_Main() {
    Ldy(Ram::NorSpr04A_GoalSphere_WaitBeforeFadeout + x);
    if (Z()) goto CODE_28D6E9;
    Sty(Ram::Level_Player_DisableControlsTimer);
    Dey();
    if (!Z()) return;  // CODE_28D6E8: RTL
    Sty(0x0713);
    Lda(0x4D + x);
    Sta(0x0746);
    IncM(0x0014);
    return;
CODE_28D6E9:
    Lda(Ram::NorSpr04A_GoalSphere_HasBeenCollectedFlag + x);
    if (Z()) goto CODE_28D6FC;
    Sta(Ram::Level_Player_DisableControlsTimer);
    CODE_278A17();
    if (!Z()) return;  // CODE_28D6FB: RTL
    LdaImm(0x40);
    Sta(Ram::NorSpr04A_GoalSphere_WaitBeforeFadeout + x);
    return;
CODE_28D6FC:
    Lda(0x9C);
    if (!Z()) goto CODE_28D723;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28D723;
    CODE_27A313();
    if (!C()) goto CODE_28D723;
    IncM(Ram::NorSpr04A_GoalSphere_HasBeenCollectedFlag + x);
    LdaImm(0x1E);
    Sta(Ram::Level_ScreenFlashTimer);
    LdaImm(Def::LevelMusic_PassedBoss);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x50);  // the USA arm (the PAL builds' is $24)
    Sta(0x02E3);
    LdaImm(0x01);
    Sta(0x02E4);
    Sta(0x02D9);
CODE_28D723:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0x7F);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_279EBC();
    SMB3_NorSpr04A_GoalSphere_Status02_CODE_28D72F();
}

// SMB3_NorSpr04A_GoalSphere_Status02_CODE_28D72F ($28D72F; line 115285):
// fall, and bounce off the floor at a quarter of the speed (the goal
// sphere only below Y $70).
void LevelEngine::SMB3_NorSpr04A_GoalSphere_Status02_CODE_28D72F() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr04A_GoalSphere);
    if (!Z()) goto CODE_28D746;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x70);
    if (!C()) return;
CODE_28D746:
    CODE_278B28();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Pha();
    CODE_278B67();
    Pla();
    Lsr();
    Lsr();
    SMB3_UnnecessaryInvertARt_Main();
    Cmp(0xFE);
    if (C()) return;
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_NorSprXXX_BoomBoom_Status01_Main ($28D805; line 115320): Boom
// Boom's init (the fireball HP $25, as the listing wonders).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x4D + x);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x1FF9 + x);
    LdaImm(0x25);
    Sta(Ram::Level_NorSpr_FireballHPCounter + x);
    LdaImm(0x07);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    SMB3_NorSprXXX_BoomBoom_Status01_CODE_28D81A();
}

// SMB3_NorSprXXX_BoomBoom_Status01_CODE_28D81A ($28D81A; line 115330): RTL.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status01_CODE_28D81A() {}

// SMB3_NorSprXXX_BoomBoom_Status02_Main ($28D81B; line 115343): Boom
// Boom's frame -- the defeat at HP $20, a stomp, being stunned, then the
// state machine.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_Main() {
    Lda(0x0560);
    Cmp(0x0B);
    if (!Z()) goto CODE_28D825;
    Sta(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
CODE_28D825:
    Lda(Ram::Level_NorSpr_FireballHPCounter + x);
    Cmp(0x20);
    if (!Z()) goto CODE_28D83C;
    DecM(Ram::Level_NorSpr_FireballHPCounter + x);
    LdaImm(0x05);
    Sta(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    LdaImm(0x50);
    Sta(Ram::NorSprXXX_BoomBoom_DeathFlashingTimer + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB79();
    return;
CODE_28D83C:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DB79();
    CODE_279BC4();
    CODE_28D145();
    if (Z()) goto CODE_28D860;
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    if (Z()) goto CODE_28D860;
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x70);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lsr();
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DCA3();
    return;
CODE_28D860:
    Lda(0x9C);
    if (!Z()) { SMB3_NorSprXXX_BoomBoom_Status01_CODE_28D81A(); return; }
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    Cmp(0x05);
    if (!Z()) goto CODE_28D86F;
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E7();
    return;  // BRA CODE_28D899: RTL
CODE_28D86F:
    Ldy(Ram::NorSprXXX_BoomBoom_StunnedTimer + x);
    if (Z()) { SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D89A(); return; }
    Dey();
    if (!Z()) goto CODE_28D87A;
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D927();
CODE_28D87A:
    LdyImm(0x08);
    Lda(Ram::Global_FrameCounter);
    And(0x04);
    if (Z()) goto CODE_28D883;
    Iny();
CODE_28D883:
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr04C_FlyingBoomBoom);
    if (!Z()) goto CODE_28D895;
    Lda(Ram::NorSprXXX_BoomBoom_CurrentState + x);
    Cmp(0x04);
    if (!Z()) goto CODE_28D895;
    Tya();
    Clc();
    Adc(0x0A);
    Tay();
CODE_28D895:
    Tya();
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D89A ($28D89A; line 115416):
// crouching before a slide (the jump at $10 left, sliding toward the
// player unless $0691 says not), friction every other frame.
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D89A() {
    Lda(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
    if (Z()) goto CODE_28D8DD;
    DecM(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21C130 + y);
    Sta(Ram::NorSprXXX_BoomBoom_AnimationFrame + x);
    Lda(Ram::NorSprXXX_BoomBoom_CrouchDownTimer + x);
    Cmp(0x10);
    if (!Z()) goto CODE_28D8C5;
    LdaImm(0xD3);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::NorSprXXX_BoomBoom_DontSlideTowardsPlayerFlag + x);
    if (!Z()) goto CODE_28D8C5;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C12A + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28D8C5:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_28D8D6;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_28D8D6;
    if (!N()) goto CODE_28D8D4;
    IncM(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::Level_NorSpr_XSpeed + x);
CODE_28D8D4:
    DecM(Ram::Level_NorSpr_XSpeed + x);
CODE_28D8D6:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC4D();
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D99D();
    return;
CODE_28D8DD:
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E1();
}

// SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E1 ($28D8E1; line 115456):
// move, count the animation, and run the state (falls into CODE_28D8E7).
void LevelEngine::SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E1() {
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28DC4D();
    IncM(Ram::NorSprXXX_BoomBoom_AnimationFrameCounter + x);
    SMB3_NorSprXXX_BoomBoom_Status02_CODE_28D8E7();
}

} // namespace Games::SMB3
