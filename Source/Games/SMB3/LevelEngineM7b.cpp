// The remaining sprites (M7 unit b), $22D34B-$289099: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h). These are
// mostly helpers other sprites call -- the facing-from-speed flip, the Giant
// Piranha Plant's draw, the Thwomp/Sledge Bro/Bowser landing dust, the free
// OAM slot search, the sprite-vs-sprite contact loop's second entry, the
// JSL-able wrappers of bank $27's JSR routines -- plus the stepped-on
// routines (DATA_288438) of the unused sprites $01/$04/$05/$0A/$1A.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $27 here sits one byte below its
// labels' names up to $27A75A, and nine below from CODE_27DF2F on; banks $22
// and $28 sit at their names. Every routine runs with DB = $21 except
// CODE_27DF2F (PHK / PLB, DB = $27).
//
// No routine here ends `PLA / PLA / RTS`.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21AF6E = 0x21AF6E;  // the OAM slot offsets per sprite slot and $055D phase (dw)
constexpr uint32_t kDATA_21AFF7 = 0x21AFF7;  // the frame-counter mask per |X speed| / 16 (the walk cycle's rate)
constexpr uint32_t kDATA_21B033 = 0x21B033;  // nonzero: a sprite status nothing hits
constexpr uint32_t kDATA_21AE78 = 0x21AE78;  // sprite property bits per ID
constexpr uint32_t kDATA_21B892 = 0x21B892;  // sprite $01's push speed per $0689 / 16
// Bank $27 (addressed through DB, which CODE_27DF2F sets to $27).
constexpr uint16_t kDATA_27DFEC = 0xDFE3;  // the landing dust's tile per timer / 4
constexpr uint16_t kDATA_27DFEF = 0xDFE6;  // the left puff's OAM properties per timer / 4
constexpr uint16_t kDATA_27DFF2 = 0xDFE9;  // and the right puff's

// $0679's X-flip bit (the sprite's OAM property byte).
constexpr uint8_t kPropXFlip = 0x40;

// The Giant Piranha Plant (CODE_22D35C): the four tiles of the pipe mouth
// drawn over it at its home Y ($0691), and its own 2x2 of 16x16 tiles.
constexpr uint8_t kGiantPiranhaPipeTile = 0x28;
constexpr uint8_t kGiantPiranhaPipeProp = 0x12;        // palette 1, priority 1
constexpr uint8_t kGiantPiranhaTileBase = 0xA0;        // | $0669 * 4 (its frame)
constexpr uint8_t kGiantPiranhaLeftProp = 0x24;        // palette 2, priority 2
constexpr uint8_t kGiantPiranhaRightProp = 0x64;       // and X-flipped

// The Y that hides an OAM entry.
constexpr uint8_t kOffscreenY = 0xF0;

} // namespace

// CODE_22D34B ($22D34B; line 25623): face the way the sprite moves -- $0679's
// X flip set for a positive X speed, cleared for a negative one, left alone
// at 0.
void LevelEngine::CODE_22D34B() {
    Lda(0x0679 + x);
    And(static_cast<uint8_t>(~kPropXFlip));
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) return;
    if (N()) goto CODE_22D358;
    Ora(kPropXFlip);
CODE_22D358:
    Sta(0x0679 + x);
}

// CODE_22D35C ($22D35C; line 25637): draw the Giant Piranha Plant (in its
// 16x16 pair of columns) and the pipe mouth over it, each row hidden once it
// leaves the screen.
void LevelEngine::CODE_22D35C() {
    Rep(0x10);
    Ldy(0x00C6 + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0x00);
    Clc();
    Adc(0x0008);
    Sta(0x02);
    Sep(0x20);
    Lda(0x00);
    Sta(OAMBuffer::XDisp(4) + y);
    Sta(OAMBuffer::XDisp(6) + y);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Lda(0x02);
    Sta(OAMBuffer::XDisp(5) + y);
    Sta(OAMBuffer::XDisp(7) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x0216);
    Sta(OAMBuffer::YDisp(4) + y);
    Sta(OAMBuffer::YDisp(5) + y);
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::YDisp(6) + y);
    Sta(OAMBuffer::YDisp(7) + y);
    Lda(0x0691 + x);
    Dea();
    Sec();
    SbcM(0x0216);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    LdaImm(kGiantPiranhaPipeTile);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(3) + y);
    LdaImm(kGiantPiranhaPipeProp);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Lda(0x0669 + x);
    Asl();
    Asl();
    Ora(kGiantPiranhaTileBase);
    Sta(OAMBuffer::Tile(4) + y);
    Sta(OAMBuffer::Tile(5) + y);
    Ina();
    Ina();
    Sta(OAMBuffer::Tile(6) + y);
    Sta(OAMBuffer::Tile(7) + y);
    LdaImm(kGiantPiranhaLeftProp);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(6) + y);
    LdaImm(kGiantPiranhaRightProp);
    Sta(OAMBuffer::Prop(5) + y);
    Sta(OAMBuffer::Prop(7) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    // The size bytes: 16x16, with X bit 8 from the screen X's high byte.
    Lda(0x01);
    if (Z()) goto CODE_22D40E;
    LdaImm(0x01);
CODE_22D40E:
    Ora(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(4) + y);
    Sta(OAMTileSizeBuffer::Slot(6) + y);
    Lda(0x03);
    if (Z()) goto CODE_22D422;
    LdaImm(0x01);
CODE_22D422:
    Ora(0x02);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sta(OAMTileSizeBuffer::Slot(5) + y);
    Sta(OAMTileSizeBuffer::Slot(7) + y);
    Ply();
    // The plant's two rows...
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sta(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x02);
    Sep(0x20);
    Lda(0x00);
    Cmp(0xEF);
    if (C()) goto CODE_22D450;
    Lda(0x01);
    if (Z()) goto CODE_22D458;
CODE_22D450:
    LdaImm(kOffscreenY);
    Sta(OAMBuffer::YDisp(4) + y);
    Sta(OAMBuffer::YDisp(5) + y);
CODE_22D458:
    Lda(0x02);
    Cmp(0xEF);
    if (C()) goto CODE_22D462;
    Lda(0x03);
    if (Z()) goto CODE_22D46A;
CODE_22D462:
    LdaImm(kOffscreenY);
    Sta(OAMBuffer::YDisp(6) + y);
    Sta(OAMBuffer::YDisp(7) + y);
CODE_22D46A:
    // ... and the pipe's (the home Y's page is the plant's own, $56).
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(0x0691 + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sta(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x02);
    Sep(0x20);
    Lda(0x00);
    Cmp(0xEF);
    if (C()) goto CODE_22D48A;
    Lda(0x01);
    if (Z()) goto CODE_22D492;
CODE_22D48A:
    LdaImm(kOffscreenY);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
CODE_22D492:
    Lda(0x02);
    Cmp(0xEF);
    if (C()) goto CODE_22D49C;
    Lda(0x03);
    if (Z()) goto CODE_22D4A4;
CODE_22D49C:
    LdaImm(kOffscreenY);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
CODE_22D4A4:
    Sep(0x10);
}

// CODE_279B74 ($279B73; line 65333): JSL-able CODE_279A76.
void LevelEngine::CODE_279B74() {
    CODE_279A76();
}

// CODE_279B78 ($279B77; line 65339): JSL-able CODE_279AEF (into a shell).
void LevelEngine::CODE_279B78() {
    CODE_279AEF();
}

// CODE_279BCC ($279BCB; line 65382): JSL-able CODE_279BD8.
void LevelEngine::CODE_279BCC() {
    CODE_279BD8();
}

// CODE_279BD0 ($279BCF; line 65388): JSL-able CODE_279C34 (erase the sprite).
void LevelEngine::CODE_279BD0() {
    CODE_279C34();
}

// CODE_279BD4 ($279BD3; line 65394): JSL-able CODE_279C53.
void LevelEngine::CODE_279BD4() {
    CODE_279C53();
}

// CODE_279BD8 ($279BD7; line 65402): the off-screen check with the widest
// margin (index 4 of CODE_279BEF's tables).
void LevelEngine::CODE_279BD8() {
    LdaImm(0x04);
    if (!Z()) { CODE_279BEF(); return; }  // always
    CODE_279BDC();
}

// CODE_279C53 ($279C52; line 65471): erase the sprite without CODE_279C34's
// partner clean-up: free its level-list entry (if it has one) and set
// status 0.
void LevelEngine::CODE_279C53() {
    Ldy(0x0659 + x);
    if (N()) { CODE_279C60(); return; }
    Lda(0x1B10 + y);
    And(0x7F);
    Sta(0x1B10 + y);
    CODE_279C60();
}

// CODE_279DDA ($279DD9; line 65635): CODE_279DD4 without its on-the-ground
// test: carry the sprite's Y along with an autoscroll ($05FC) by the signed
// step in $0780, except when $0424 is 1.
void LevelEngine::CODE_279DDA() {
    Lda(0x05FC);
    if (Z()) return;
    Lda(0x0424);
    Cmp(0x01);
    if (Z()) return;
    LdyImm(0x00);
    Lda(0x0780);
    if (!N()) goto CODE_279DEE;
    Dey();
CODE_279DEE:
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Tya();
    AdcM(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// CODE_279F70 ($279F6F; line 65875): a moving sprite's two-frame walk cycle
// ($0669), faster the faster it moves; a still sprite keeps its frame.
void LevelEngine::CODE_279F70() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_279F75;
    return;
CODE_279F75:
    if (!N()) goto CODE_279F7B;
    SMB3_UnnecessaryInvertARt_Main();
CODE_279F7B:
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21AFF7 + y);
    LdyImm(0x00);
    AndM(Ram::Global_FrameCounter);
    if (Z()) goto CODE_279F8C;
    Iny();
CODE_279F8C:
    Tya();
    Sta(0x0669 + x);
}

// CODE_27A702 ($27A701; line 66966): CODE_27A6F0's sprite-vs-sprite loop on
// its own (no test of sprite $9B's own offscreen flags or hitbox): C set, A =
// the other sprite's ID and Y = its slot for the first of slots 4-0 it
// touches that has DATA_21AE78 bit 7 clear.
void LevelEngine::CODE_27A702() {
    LdxImm(0x04);
CODE_27A704:
    CpxM(0x9B);
    if (Z()) goto CODE_27A74C;
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(kDATA_21B033 + y);
    if (!Z()) goto CODE_27A74C;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_27A74C;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_27A74C;
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_27A74C;
    Ldy(0x9B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + y);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(Ram::Level_NorSpr_XPosHi + y);
    Sta(0x00);
    Pla();
    Adc(0x80);
    Lda(0x00);
    Adc(0x00);
    if (!Z()) goto CODE_27A74C;
    Sec();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x80);
    if (Z()) goto CODE_27A752;
CODE_27A74C:
    Dex();
    if (!N()) goto CODE_27A704;
    CODE_27A74F();
    return;
CODE_27A752:
    Txa();
    Tay();
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Ldx(0x9B);  // CODE_27A757
}

// CODE_27A74F ($27A74E; line 67004): no contact -- C clear, X back to $9B.
void LevelEngine::CODE_27A74F() {
    Clc();
    Ldx(0x9B);  // BCC CODE_27A757, always
}

// CODE_27A75A ($27A759; line 67016): JSL-able CODE_27A702.
void LevelEngine::CODE_27A75A() {
    CODE_27A702();
}

// CODE_27A228 ($27A227; line 66262): give the sprite a free OAM slot of its
// own ($C6/$C7): the first slot offset (DATA_21AF6E, per slot and $055D)
// belonging to an empty sprite slot 7..0, other than the one it has, whose
// first entry is still hidden; if none, $20 or $30 by the RNG. Returns it in
// Y and $06 too.
void LevelEngine::CODE_27A228() {
    Phx();
    Lda(0x00C6 + x);
    Sta(0xDA);
    Lda(0x00C7 + x);
    Sta(0xDB);
    LdyImm(0x07);
CODE_27A233:
    Sty(0x06);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (!Z()) goto CODE_27A258;
    Tya();
    Clc();
    AdcM(0x055D);
    Asl();
    Tay();
    Rep(0x30);
    Lda(kDATA_21AF6E + y);
    CmpM(0xDA);
    if (Z()) goto CODE_27A258;
    Sta(0xD8);
    Tay();
    Lda(OAMBuffer::YDisp(0) + y);
    And(0x00FF);
    Cmp(kOffscreenY);
    if (Z()) goto CODE_27A26C;
CODE_27A258:
    Sep(0x30);
    Ldy(0x06);
    Dey();
    if (!N()) goto CODE_27A233;
    LdxImm(0x20);
    Lda(Ram::Global_RandomByte02);
    if (!N()) goto CODE_27A268;
    LdxImm(0x30);
CODE_27A268:
    Stx(0xD8);
    Stz(0xD9);
CODE_27A26C:
    Sep(0x30);
    Ldx(0xD8);
    Stx(0x06);
    Txy();
    Plx();
    Lda(0xD8);
    Sta(0x00C6 + x);
    Lda(0xD9);
    Sta(0x00C7 + x);
}

// CODE_27DF2F ($27DF26; line 71818): the two dust puffs a landing Thwomp,
// Sledge Bro or Bowser raises either side of it, A = its $0520 timer (the
// puffs shrink as it runs down). Each takes the first free OAM entry.
void LevelEngine::CODE_27DF2F() {
    Phb();
    Phk(0x27);
    Plb();
    Sta(0x08);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x18);  // #!Define_SMB3_SpriteID_NorSpr018_Bowser
    if (!Z()) goto CODE_27DF49;
    // $0C: the right puff's X offset from the left one; $0E: their Y offset.
    LdaImm(0x22);
    Sta(0x0C);
    Stz(0x0D);
    LdaImm(0x28);
    Sta(0x0E);
    Stz(0x0F);
    goto CODE_27DF55;
CODE_27DF49:
    LdaImm(0x1A);
    Sta(0x0C);
    Stz(0x0D);
    LdaImm(0x18);
    Sta(0x0E);
    Stz(0x0F);
CODE_27DF55:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0A);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0B);
    Rep(0x20);
    Lda(0x0A);
    Sec();
    SbcM(0x0210);
    Sec();
    Sbc(0x0009);
    Sta(0x0A);
    Clc();
    AdcM(0x0C);
    Sta(0x0C);
    Sep(0x20);
    CODE_27D7D0();
    Lda(0x0A);
    Phx();
    CODE_27DFBA();
    Lda(Abs(kDATA_27DFEF) + x);
    Sta(OAMBuffer::Prop(0) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x02);
    Ldx(0x0B);
    if (Z()) goto CODE_27DF91;
    Ora(0x01);
CODE_27DF91:
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Plx();
    CODE_27D7D0();
    Lda(0x0C);
    Phx();
    CODE_27DFBA();
    Lda(Abs(kDATA_27DFF2) + x);
    Sta(OAMBuffer::Prop(0) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x02);
    Ldx(0x0D);
    if (Z()) goto CODE_27DFB4;
    Ora(0x01);
CODE_27DFB4:
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Plx();
    Plb();
}

// CODE_27DFBA ($27DFB1; line 71898): one dust puff at OAM entry Y: X = A,
// Y = the sprite's + $0E (hidden off the screen), the tile per $08 / 4.
// Returns X = that index.
void LevelEngine::CODE_27DFBA() {
    Sta(OAMBuffer::XDisp(0) + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Clc();
    AdcM(0x0E);
    Sep(0x20);
    Xba();
    And(0xFF);
    if (!Z()) goto CODE_27DFD5;
    Xba();
    goto CODE_27DFD7;
CODE_27DFD5:
    LdaImm(kOffscreenY);
CODE_27DFD7:
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(0x08);
    Cmp(0x0B);
    if (!C()) goto CODE_27DFE2;
    LdaImm(0x0B);
CODE_27DFE2:
    Lsr();
    Lsr();
    Tax();
    Lda(Abs(kDATA_27DFEC) + x);
    Sta(OAMBuffer::Tile(0) + y);
}

// CODE_288715 ($288715; line 72160): sprite $01 stepped on (DATA_288438): a
// platform the player pushes along -- in the air his rise is kept, on it
// the d-pad or his side of it sets the push direction ($C1).
void LevelEngine::CODE_288715() {
    Lda(0xA6);
    if (Z()) goto CODE_288724;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) { CODE_28872E(); return; }
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    CODE_28872E();
    return;
CODE_288724:
    Lda(0xC1);
    if (!Z()) { CODE_28877B(); return; }
    Lda(Ram::Global_ControllerHold1);
    And(0x03);  // #(!Joypad_DPadL>>8)|(!Joypad_DPadR>>8)
    if (!Z()) { CODE_288745(); return; }
    CODE_28872E();
}

// CODE_28872E ($28872E; line 72175): $C1 = the push speed ($0689, at least
// $0A below $18) toward the player's far side.
void LevelEngine::CODE_28872E() {
    Lda(0x0689 + x);
    Cmp(0x18);
    if (!N()) goto CODE_288737;
    LdaImm(0x0A);
CODE_288737:
    Pha();
    Lda(Ram::Level_Player_OnScreenXPos);
    CmpM(Ram::Level_NorSpr_OnScreenXPos + x);
    Pla();
    if (C()) goto CODE_288743;
    SMB3_UnnecessaryInvertARt_Main();
CODE_288743:
    Sta(0xC1);
    CODE_288745();
}

// CODE_288745 ($288745; line 72189): with $C1 set, restart the ramp;
// without, ramp the player's and the sprite's X speed up DATA_21B892 over
// $40 frames of $0689.
void LevelEngine::CODE_288745() {
    Lda(0xC1);
    if (Z()) goto CODE_288751;
    LdaImm(0x00);
    Sta(0x0689 + x);
    CODE_28877B();
    return;
CODE_288751:
    Lda(0x0689 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21B892 + y);
    Ldy(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_288764;
    SMB3_UnnecessaryInvertARt_Main();
CODE_288764:
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(0x0689 + x);
    Lda(0x0689 + x);
    Cmp(0x40);
    if (N()) { CODE_28877B(); return; }
    DecM(0x0689 + x);
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_28877B();
}

// CODE_28877B ($28877B; line 72218): RTL.
void LevelEngine::CODE_28877B() {}

// CODE_288822 ($288822; line 72230): sprite $04 stepped on: it sticks to the
// player (his speeds become its), counting ($0518) each frame his pose
// ($BD) is not $056C's.
void LevelEngine::CODE_288822() {
    Lda(Ram::Level_Player_YSpeed);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(0x056C);
    CmpM(0xBD);
    if (Z()) return;
    IncM(0x0518 + x);
}

// CODE_2888BF ($2888BF; line 72249): sprite $05 stepped on: landed on from
// above (same Y page, at least 9 pixels over it), or while $0520 runs, the
// player bounces off ($C0 up, $10 away); otherwise it hurts him.
void LevelEngine::CODE_2888BF() {
    Lda(0x0520 + x);
    if (!Z()) goto CODE_2888EA;
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(Ram::Level_Player_YPosLo);
    Sta(0x01);
    if (C()) goto CODE_2888D3;
    IncM(0x00);
CODE_2888D3:
    // NorSpr000_UnknownSprite_Main ($2888D3), an unreferenced label.
    Lda(0x00);
    CmpM(Ram::Level_NorSpr_YPosHi + x);
    if (!Z()) goto CODE_2888F9;
    Lda(0x01);
    Sec();
    Sbc(0x09);
    if (N()) goto CODE_2888F9;
    LdaImm(0x00);
    Sta(0x0518 + x);
    LdaImm(0x80);
    Sta(0x0520 + x);
CODE_2888EA:
    LdaImm(0xC0);
    Sta(Ram::Level_Player_YSpeed);
    LdyImm(0x10);
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_2888F6;
    LdyImm(0xF0);
CODE_2888F6:
    Sty(Ram::Level_Player_XSpeed);
    return;
CODE_2888F9:
    CODE_27A4C7();
}

// CODE_288C47 ($288C47; line 72402): sprite $0A (the unused pushable block)
// stepped on: from above the player stands on it; from the side his push
// moves it ($8C = his X speed) and he walks at 3.
void LevelEngine::CODE_288C47() {
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_288C69;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    SbcM(Ram::Level_Player_OnScreenYPos);
    Cmp(0x16);
    if (N()) goto CODE_288C69;
    LdaImm(0x00);
    Sta(0xA6);
    Ldy(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x19);
    if (C()) goto CODE_288C62;
    Dey();
CODE_288C62:
    Sta(Ram::Level_Player_YPosLo);
    Sty(Ram::Level_Player_YPosHi);
    CODE_288CA0();
    return;
CODE_288C69:
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_288C7A;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    SbcM(Ram::Level_Player_OnScreenYPos);
    Cmp(0xFA);
    if (!N()) goto CODE_288C7A;
    LdaImm(0x01);
    Sta(Ram::Level_Player_YSpeed);
CODE_288C7A:
    Lda(Ram::Global_ControllerHold1);
    And(0x03);  // #(!Joypad_DPadL>>8)|(!Joypad_DPadR>>8)
    if (!Z()) goto CODE_288C84;
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
CODE_288C84:
    Lda(Ram::Level_Player_OnScreenXPos);
    CmpM(Ram::Level_NorSpr_OnScreenXPos + x);
    Lda(Ram::Level_Player_XSpeed);
    if (C()) goto CODE_288C90;
    SMB3_UnnecessaryInvertARt_Main();
CODE_288C90:
    if (!N()) { CODE_288CA0(); return; }
    LdyImm(0xFD);
    Lda(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    if (N()) goto CODE_288C9E;
    if (Z()) goto CODE_288C9E;
    LdyImm(0x03);
CODE_288C9E:
    Sty(Ram::Level_Player_XSpeed);
    CODE_288CA0();
}

// CODE_288CA0 ($288CA0; line 72455): RTL.
void LevelEngine::CODE_288CA0() {}

// CODE_289099 ($289099; line 73055): sprite $1A stepped on: it vanishes and
// stops the player dead.
void LevelEngine::CODE_289099() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_Player_YSpeed);
    Ldx(0x9B);
}

} // namespace Games::SMB3
