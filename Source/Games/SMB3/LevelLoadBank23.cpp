// The level loader's bank-$23 routines (M3 Unit 1; see LevelLoader.h): the
// object generators most tilesets share -- pipes, blocks, coins, ground and
// wood, screw panels, holes, water, the end-of-level backdrop, the slopes'
// helpers and the screen-exit command CODE_23BED4 -- plus the two helpers
// every generator calls: CODE_23BEBB (the next column, crossing into the
// next screen's rows) and CODE_23BE71 (the item-memory bit for a tile).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $23's code and bank $21's tables
// here sit at their names' addresses.
//
// The generators draw at [$2E],y (the layout row block CODE_209B2A set up,
// y = $0700's row << 4 | column) and its attribute plane $2000 above it;
// $00/$01 hold the block's start while a generator walks down rows.

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21A483 = 0x21A483;  // vertical pipes' end tiles (pairs)
constexpr uint32_t kDATA_21A48D = 0x21A48D;  // horizontal pipes' end tiles, top row
constexpr uint32_t kDATA_21A490 = 0x21A490;  // and bottom row
constexpr uint32_t kDATA_21A493 = 0x21A493;  // the end-of-level backdrop's columns
constexpr uint32_t kDATA_21A495 = 0x21A495;  // single-tile objects (CODE_23AA47)
constexpr uint32_t kDATA_21A4AE = 0x21A4AE;  // block rows' tiles (bricks, ?-blocks, coins ...)
constexpr uint32_t kDATA_21A4B7 = 0x21A4B7;  // CODE_23AAD1's shapes ($80 skip, $FF end)
constexpr uint32_t kDATA_21A50A = 0x21A50A;  // the same, alternate graphics
constexpr uint32_t kDATA_21A55D = 0x21A55D;  // their attribute bytes
constexpr uint32_t kDATA_21A5B0 = 0x21A5B0;  // their row widths
constexpr uint32_t kDATA_21A5B3 = 0x21A5B3;
constexpr uint32_t kDATA_21A5B5 = 0x21A5B5;
constexpr uint32_t kDATA_21A5B7 = 0x21A5B7;
constexpr uint32_t kDATA_21A5B9 = 0x21A5B9;
constexpr uint32_t kDATA_21A5BB = 0x21A5BB;
constexpr uint32_t kDATA_21A5BD = 0x21A5BD;
constexpr uint32_t kDATA_21A5BF = 0x21A5BF;
constexpr uint32_t kDATA_21A5C1 = 0x21A5C1;
constexpr uint32_t kDATA_21A5C3 = 0x21A5C3;  // lava tiles
constexpr uint32_t kDATA_21A5C5 = 0x21A5C5;
constexpr uint32_t kDATA_21A5C7 = 0x21A5C7;
constexpr uint32_t kDATA_21A5C9 = 0x21A5C9;
constexpr uint32_t kDATA_21A5CD = 0x21A5CD;
constexpr uint32_t kDATA_21A5CF = 0x21A5CF;
constexpr uint32_t kDATA_21A5D1 = 0x21A5D1;
constexpr uint32_t kDATA_21A5D3 = 0x21A5D3;  // water/diamond blocks, top row
constexpr uint32_t kDATA_21A5DC = 0x21A5DC;  // and the rows below
constexpr uint32_t kDATA_21A5E5 = 0x21A5E5;
constexpr uint32_t kDATA_21A5E7 = 0x21A5E7;
constexpr uint32_t kDATA_21A5EA = 0x21A5EA;  // grounded screw panels: top row
constexpr uint32_t kDATA_21A5F6 = 0x21A5F6;  // middle
constexpr uint32_t kDATA_21A602 = 0x21A602;  // bottom
constexpr uint32_t kDATA_21A60E = 0x21A60E;  // tiles a panel's shadow replaces
constexpr uint32_t kDATA_21A627 = 0x21A627;  // and their replacements
constexpr uint32_t kDATA_21A644 = 0x21A644;  // screw panels' colour offsets
constexpr uint32_t kDATA_21A648 = 0x21A648;  // floating screw panels: left
constexpr uint32_t kDATA_21A654 = 0x21A654;  // middle
constexpr uint32_t kDATA_21A660 = 0x21A660;  // right
constexpr uint32_t kDATA_21A67B = 0x21A67B;  // holes: left
constexpr uint32_t kDATA_21A67F = 0x21A67F;  // middle
constexpr uint32_t kDATA_21A683 = 0x21A683;  // right
constexpr uint32_t kDATA_21A687 = 0x21A687;  // wooden ground, top row (left/middle/right)
constexpr uint32_t kDATA_21A68D = 0x21A68D;  // and the rows below
constexpr uint32_t kDATA_21A693 = 0x21A693;  // their table offsets per object
constexpr uint32_t kDATA_21A69B = 0x21A69B;
constexpr uint32_t kDATA_21A6A7 = 0x21A6A7;  // slopes' fill tiles
constexpr uint32_t kDATA_21A6AA = 0x21A6AA;
constexpr uint32_t kDATA_21A6AD = 0x21A6AD;
constexpr uint32_t kDATA_21A6B0 = 0x21A6B0;
constexpr uint32_t kDATA_21A6B3 = 0x21A6B3;
constexpr uint32_t kDATA_21A6B6 = 0x21A6B6;
constexpr uint32_t kDATA_21A6B9 = 0x21A6B9;
constexpr uint32_t kDATA_21A6BC = 0x21A6BC;
constexpr uint32_t kDATA_21A6BF = 0x21A6BF;
constexpr uint32_t kDATA_21A6C2 = 0x21A6C2;
constexpr uint32_t kDATA_21A6C5 = 0x21A6C5;
constexpr uint32_t kDATA_21A6C8 = 0x21A6C8;
constexpr uint32_t kDATA_21A6CB = 0x21A6CB;
constexpr uint32_t kDATA_21A6CE = 0x21A6CE;
constexpr uint32_t kDATA_21A6D4 = 0x21A6D4;
constexpr uint32_t kDATA_21A6DA = 0x21A6DA;
constexpr uint32_t kDATA_21A6E0 = 0x21A6E0;
constexpr uint32_t kDATA_21A6E3 = 0x21A6E3;
constexpr uint32_t kDATA_21A6E6 = 0x21A6E6;
constexpr uint32_t kDATA_21A6E9 = 0x21A6E9;
constexpr uint32_t kDATA_21A6EC = 0x21A6EC;  // CODE_23BBAF's full-height fill tiles
constexpr uint32_t kDATA_21A6EF = 0x21A6EF;
constexpr uint32_t kDATA_21A6F1 = 0x21A6F1;
constexpr uint32_t kDATA_21A6F3 = 0x21A6F3;
constexpr uint32_t kDATA_21A6F5 = 0x21A6F5;
constexpr uint32_t kDATA_21A6F7 = 0x21A6F7;
constexpr uint32_t kDATA_21A817 = 0x21A817;  // CODE_23BD3C's 6-tile column pointers
constexpr uint32_t kDATA_21A917 = 0x21A917;  // CODE_23BE51's throne-room image ($FF-terminated)
constexpr uint32_t kDATA_21AAA8 = 0x21AAA8;  // bit masks $80 >> n
constexpr uint32_t kDATA_23B49E = 0x23B49E;  // CODE_23B3B8's edge tiles
constexpr uint32_t kDATA_2AB9E3 = 0x2AB9E3;  // the end-of-level card box: tile rows per tileset
constexpr uint32_t kDATA_2AB9F1 = 0x2AB9F1;  // the tilesets that have their own box
constexpr uint32_t kDATA_2ABBD8 = 0x2ABBD8;  // and its attribute rows

} // namespace

// CODE_23A682 ($23A682; line 33072): tile $42 here and one row down.
void LevelLoader::CODE_23A682() {
    Ldy(0x0700);
    LdaImm(0x42);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0x42);
    StaLongY(0x2E);
}

// CODE_23A699 ($23A699; line 33089): tile $00 with attribute $01, then $43
// one row down.
void LevelLoader::CODE_23A699() {
    Ldy(0x0700);
    LdaImm(0x00);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    Ora(0x2000);
    Tay();
    LdaImm(0x0100);
    Xba();
    Sep(0x20);
    StaLongY(0x2E);
    Sep(0x10);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0x43);
    StaLongY(0x2E);
}

// CODE_23A6C1 ($23A6C1; line 33121): a vertical pipe going up -- its mouth
// from DATA_21A483, then $0706 & $0F rows of the $BA/$BB body.
void LevelLoader::CODE_23A6C1() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0x90);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_21A483 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_21A483 + 1 + x);
    StaLongY(0x2E);
    goto CODE_23A706;
CODE_23A6F3:
    Ldy(0x0700);
    LdaImm(0xBA);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    LdaImm(0xBB);
    StaLongY(0x2E);
CODE_23A706:
    CODE_2AB73A();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!N()) goto CODE_23A6F3;
}
void LevelLoader::SMB3_ConstructedPlainResizableObj17_ExitEnabledVerticalUpPipe_Main() { CODE_23A6C1(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj18_VerticalUpPipe_Main() { CODE_23A6C1(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj19_AltExitEnabledVerticallUpPipe() { CODE_23A6C1(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj19_AltExitEnabledVerticallUpPipe_Main() { CODE_23A6C1(); }

// CODE_23A728 ($23A728; line 33178): a vertical pipe going down.
void LevelLoader::CODE_23A728() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0xC0);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x02);
    CODE_23A73A();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj1A_ExitEnabledVerticalDownPipe_Main() { CODE_23A728(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj1B_VerticalDownPipe_Main() { CODE_23A728(); }

// CODE_23A73A ($23A73A; line 33191): $02 rows of pipe body, then the mouth
// from DATA_21A483 at the bottom.
void LevelLoader::CODE_23A73A() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
CODE_23A742:
    Ldy(0x0700);
    LdaImm(0xBA);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    LdaImm(0xBB);
    StaLongY(0x2E);
    CODE_2AB73A();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!Z()) goto CODE_23A742;
    Ldy(0x0700);
    Lda(kDATA_21A483 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_21A483 + 1 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_23A790 ($23A790; line 33233): the vertical screen-scrolling pipe --
// a mouth at the top unless one is already there, then the body and a
// mouth at the bottom.
void LevelLoader::CODE_23A790() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x06);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdaLongY(0x2E);
    CmpM(kDATA_21A483 + x);
    if (Z()) goto CODE_23A7C3;
    Lda(kDATA_21A483 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_21A483 + 1 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    goto CODE_23A7DA;
CODE_23A7C3:
    Ldy(0x0700);
    LdaImm(0xBA);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    LdaImm(0xBB);
    StaLongY(0x2E);
    CODE_2AB73A();
CODE_23A7DA:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!Z()) goto CODE_23A7C3;
    Ldy(0x0700);
    Lda(kDATA_21A483 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_21A483 + 1 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj2C_VerticalScreenScrollingPipe_Main() { CODE_23A790(); }

// CODE_23A811 ($23A811; line 33291): CODE_23A73A with mouth pair 8.
void LevelLoader::CODE_23A811() {
    LdxImm(0x08);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    CODE_23A73A();
}

// CODE_23A81D ($23A81D; line 33302): a horizontal pipe opening left.
void LevelLoader::CODE_23A81D() {
    Lda(0x0706);
    Sec();
    Sbc(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    CODE_23A828();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj1C_ExitEnabledLeftPipe_Main() { CODE_23A81D(); }

// CODE_23A828 ($23A828; line 33311): a horizontal pipe, mouth on the left:
// two rows, the body joining any vertical pipe ($BA/$BB) it crosses.
void LevelLoader::CODE_23A828() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_21A48D + x);
    StaLongY(0x2E);
    goto CODE_23A857;
CODE_23A841:
    LdaLongY(0x2E);
    Cmp(0xBA);
    if (Z()) goto CODE_23A84F;
    Cmp(0xBB);
    if (Z()) goto CODE_23A853;
    LdaImm(0xB8);
    goto CODE_23A855;
CODE_23A84F:
    LdaImm(0xA5);
    goto CODE_23A855;
CODE_23A853:
    LdaImm(0xA6);
CODE_23A855:
    StaLongY(0x2E);
CODE_23A857:
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23A841;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Lda(kDATA_21A490 + x);
    StaLongY(0x2E);
    goto CODE_23A8A1;
CODE_23A88B:
    LdaLongY(0x2E);
    Cmp(0xBA);
    if (Z()) goto CODE_23A899;
    Cmp(0xBB);
    if (Z()) goto CODE_23A89D;
    LdaImm(0xB9);
    goto CODE_23A89F;
CODE_23A899:
    LdaImm(0xAA);
    goto CODE_23A89F;
CODE_23A89D:
    LdaImm(0xAB);
CODE_23A89F:
    StaLongY(0x2E);
CODE_23A8A1:
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23A88B;
}

// CODE_23A8AE ($23A8AE; line 33392): a horizontal pipe, mouth on the right.
void LevelLoader::CODE_23A8AE() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23A8CB:
    LdaImm(0xB8);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_23A8CB;
    Lda(kDATA_21A48D + x);
    StaLongY(0x2E);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_23A901:
    LdaImm(0xB9);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_23A901;
    Lda(kDATA_21A490 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_23A91B ($23A91B; line 33448): CODE_23A828 with mouth 2.
void LevelLoader::CODE_23A91B() {
    LdxImm(0x02);
    CODE_23A828();
}

// CODE_23A943 ($23A943; line 33478): the black backdrop, decorations and
// end-of-level card box at the end of a level.
void LevelLoader::CODE_23A943() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    CODE_23A94F();
}

// CODE_23A94F ($23A94F; line 33485): one column of it, 26 rows; two
// columns in all ($03), the box drawn after the first in the tilesets that
// have one.
void LevelLoader::CODE_23A94F() {
CODE_23A94F:
    LdaImm(0x19);
    Sta(0x02);
    Ldy(0x0700);
CODE_23A956:
    Lda(kDATA_21A493 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!N()) goto CODE_23A956;
    LdaLongY(0x2E);
    Cmp(0x2C);
    if (Z()) goto CODE_23A978;
    Cmp(0x9A);
    if (!Z()) goto CODE_23A987;
CODE_23A978:
    LdaImm(0x0D);
    StaLongY(0x2E);
    Lda(0x2F);
    Clc();
    Adc(0x20);
    Sta(0x2F);
    LdaImm(0x01);
    StaLongY(0x2E);
CODE_23A987:
    Rep(0x20);
    Lda(0x00);
    Sta(0x2E);
    Sep(0x20);
    Ldy(0x0700);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23A9D6;
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x01);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x04);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x0C);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x09);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x03);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x0E);
    if (Z()) goto CODE_23A9B7;
    Cmp(0x0D);
    if (!Z()) goto CODE_23A9C0;
CODE_23A9B7:
    Lda(0x03);
    Cmp(0x01);
    if (!Z()) goto CODE_23A9C0;
    CODE_23A9E5();
CODE_23A9C0:
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    IncM(0x03);
    Lda(0x0700);
    And(0xF0);
    Tay();
CODE_23A9D6:
    Sty(0x0700);
    LdxImm(0x01);
    Lda(0x03);
    Cmp(0x02);
    if (Z()) return;
    goto CODE_23A94F;
}

// CODE_23A9E5 ($23A9E5; line 33569): the card box, 6 rows of 16 tiles and
// attributes from bank $2A (DB = $2A inside).
void LevelLoader::CODE_23A9E5() {
    Phb();
    LdaImm(0x2A);  // #DATA_2AB9F1>>16
    Pha();
    Plb();
    IncM(0x2F);
    Lda(0x2E);
    Clc();
    Adc(0x40);
    Sta(0x2E);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdyImm(0x00);
    Sty(0x06);
    LdxImm(0x06);
    Lda(Abs(static_cast<uint16_t>(Ram::Global_TilesetFromHeader)));
CODE_23AA02:
    CmpM(kDATA_2AB9F1 + x);
    if (Z()) goto CODE_23AA0A;
    Dex();
    if (!Z()) goto CODE_23AA02;
CODE_23AA0A:
    Txa();
    Asl();
    Tax();
    Rep(0x20);
    Lda(kDATA_2AB9E3 + x);
    Sta(0x0C);
    Lda(kDATA_2ABBD8 + x);
    Sta(0xD8);
    Lda(0x2E);
    Clc();
    Adc(0x2000);
    Sta(0xDB);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDD);
CODE_23AA27:
    LdxImm(0x0F);
CODE_23AA29:
    LdaIndY(0x0C);
    StaLongY(0x2E);
    LdaIndY(0xD8);
    StaLongY(0xDB);
    Iny();
    Dex();
    if (!N()) goto CODE_23AA29;
    IncM(0x06);
    Lda(0x06);
    Cmp(0x06);
    if (!Z()) goto CODE_23AA27;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Plb();
}

// CODE_23AA47 ($23AA47; line 33630): a single tile from DATA_21A495 by
// object type; types $0B/$0F consult the item memory first, and tile $70
// puts $C1 above itself.
void LevelLoader::CODE_23AA47() {
    Txa();
    Sec();
    Sbc(0x10);
    Tax();
    Ldy(0x0700);
    Cpx(0x0B);
    if (Z()) goto CODE_23AA57;
    Cpx(0x0F);
    if (!Z()) goto CODE_23AA67;
CODE_23AA57:
    CODE_23BE71();
    Cmp(0x00);
    if (Z()) goto CODE_23AA67;
    LdaImm(0x5F);
    Cpx(0x0B);
    if (Z()) goto CODE_23AA6A;
    CODE_23AA89();
    return;
CODE_23AA67:
    Lda(kDATA_21A495 + x);
CODE_23AA6A:
    StaLongY(0x2E);
    Pha();
    CODE_2AB73A();
    Pla();
    Cmp(0x70);
    if (!Z()) {
        CODE_23AA89();
        return;
    }
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    Lda(0x2F);
    Sbc(0x00);
    Sta(0x2F);
    LdaImm(0xC1);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23AA89();
}

// CODE_23AA89 ($23AA89; line 33668): RTL.
void LevelLoader::CODE_23AA89() {
}

// CODE_23AA8A ($23AA8A; line 33685): a row of blocks (bricks, ?-blocks,
// coins, wood, note blocks) by object type.
void LevelLoader::CODE_23AA8A() {
    Lda(0x0706);
    Sec();
    Sbc(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    CODE_23AA95();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj0F_BrickBlocks_Main() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj10_CoinQuestionMarkBlocks_Main() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj11_CoinBrickBlocks() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj11_CoinBrickBlocks_Main() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj12_WoodBlocks() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj12_WoodBlocks_Main() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj14_NoteBlocks() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj14_NoteBlocks_Main() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj16_Coins() { CODE_23AA8A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj16_Coins_Main() { CODE_23AA8A(); }

// CODE_23AA95 ($23AA95; line 33694): $0706 & $0F + 1 of tile X; a coin
// (X = 7) already collected (item memory) is skipped.
void LevelLoader::CODE_23AA95() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23AA9F:
    Cpx(0x07);
    if (!Z()) goto CODE_23AAAA;
    CODE_23BE71();
    Cmp(0x00);
    if (!Z()) goto CODE_23AAB3;
CODE_23AAAA:
    Lda(kDATA_21A4AE + x);
    StaLongY(0x2E);
    CODE_2AB73A();
CODE_23AAB3:
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23AA9F;
}

// CODE_23AABC ($23AABC; line 33717): throw blocks.
void LevelLoader::CODE_23AABC() {
    LdxImm(0x08);
    CODE_23AA95();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj2B_ThrowBlocks_Main() { CODE_23AABC(); }

// CODE_23AAC1/CODE_23AAC7/CODE_23AACD ($23AAC1; lines 33723-33733): the
// three shaped objects drawn by CODE_23AAD1.
void LevelLoader::CODE_23AAC1() {
    LdxImm(0x00);
    LdyImm(0x00);
    CODE_23AAD1();
}

void LevelLoader::CODE_23AAC7() {
    LdxImm(0x15);
    LdyImm(0x01);
    CODE_23AAD1();
}

void LevelLoader::CODE_23AACD() {
    LdxImm(0x22);
    LdyImm(0x02);
    CODE_23AAD1();
}

// CODE_23AAD1 ($23AAD1; line 33736): a shape from DATA_21A4B7 (or
// DATA_21A50A with the alternate graphics, $DB), merging with what is
// already in the layout.
void LevelLoader::CODE_23AAD1() {
    Lda(0x30);
    Sta(0xDA);
    Stz(0xDB);
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x01);
    if (Z()) goto CODE_23AAF2;
    Cmp(0x14);
    if (Z()) goto CODE_23AAF2;
    Cmp(0x1C);
    if (Z()) goto CODE_23AAF2;
    Cmp(0x1F);
    if (Z()) goto CODE_23AAF2;
    Cmp(0x20);
    if (Z()) goto CODE_23AAF2;
    Cmp(0x29);
    if (!Z()) goto CODE_23AAF4;
CODE_23AAF2:
    IncM(0xDB);
CODE_23AAF4:
    Rep(0x21);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
    Sty(0x0C);
    CODE_23AAFE();
}

// CODE_23AAFE ($23AAFE; line 33761): a row of the shape.
void LevelLoader::CODE_23AAFE() {
    Ldy(0x0C);
    Lda(kDATA_21A5B0 + y);
    Sta(0x02);
    Ldy(0x0700);
    CODE_23AB08();
}

// CODE_23AB08 ($23AB08; line 33766): one tile of the shape.
void LevelLoader::CODE_23AB08() {
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0xDB);
    if (!Z()) goto CODE_23AB1C;
    Lda(kDATA_21A4B7 + x);
    goto CODE_23AB1F;
CODE_23AB1C:
    Lda(kDATA_21A50A + x);
CODE_23AB1F:
    Cmp(0x80);
    if (!Z()) goto CODE_23AB26;
    CODE_23ABE9();
    return;
CODE_23AB26:
    Sta(0x03);
    Cmp(0x92);
    if (Z()) goto CODE_23AB34;
    Cmp(0x93);
    if (!Z()) goto CODE_23AB3B;
    Lda(0xDB);
    if (!Z()) goto CODE_23AB3B;
CODE_23AB34:
    LdaImm(0x00);
    StaLongY(0xD8);
    CODE_23ABD9();
    return;
CODE_23AB3B:
    Lda(0xDB);
    if (!Z()) goto CODE_23AB46;
    LdaLongY(0xD8);
    if (Z()) goto CODE_23AB46;
CODE_23AB43:
    CODE_23ABE9();
    return;
CODE_23AB46:
    Lda(kDATA_21A55D + x);
    StaLongY(0xD8);
    if (Z()) goto CODE_23AB50;
    CODE_23ABD9();
    return;
CODE_23AB50:
    LdaLongY(0x2E);
    Cmp(0x03);
    if (Z()) goto CODE_23ABBB;
    Cmp(0x90);
    if (!C()) { CODE_23ABD9(); return; }
    Cmp(0x9F);
    if (C()) { CODE_23ABD9(); return; }
    CmpM(0x03);
    if (Z()) goto CODE_23AB43;
    Lda(0xDB);
    if (Z()) goto CODE_23AB8C;
    Lda(0x03);
    Cmp(0x94);
    if (Z()) goto CODE_23AB70;
    Cmp(0x95);
    if (!Z()) goto CODE_23AB8C;
CODE_23AB70:
    LdaLongY(0x2E);
    Cmp(0x94);
    if (Z()) goto CODE_23ABD5;
    Cmp(0x91);
    if (Z()) goto CODE_23ABBB;
    Cmp(0x95);
    if (Z()) goto CODE_23ABBB;
    Cmp(0x98);
    if (Z()) goto CODE_23ABD5;
    LdaImm(0x01);
    StaLongY(0xD8);
    LdaImm(0x03);
    Sta(0x03);
    CODE_23ABD9();
    return;
CODE_23AB8C:
    Lda(0x03);
    Cmp(0x94);
    if (C()) goto CODE_23ABBB;
    IncM(0x03);
    IncM(0x03);
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x01);
    if (Z()) goto CODE_23ABAB;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x06);
    if (!Z()) { CODE_23ABD9(); return; }
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x29);
    if (!Z()) { CODE_23ABD9(); return; }
CODE_23ABAB:
    LdaLongY(0x2E);
    Cmp(0x98);
    if (!Z()) { CODE_23ABD9(); return; }
    LdaImm(0x01);
    StaLongY(0xD8);
    LdaImm(0x02);
    Sta(0x03);
    CODE_23ABD9();
    return;
CODE_23ABBB:
    Lda(0xDB);
    if (Z()) goto CODE_23ABD5;
    Lda(0x03);
    Cmp(0x93);
    if (Z()) { CODE_23ABD9(); return; }
    LdaLongY(0x2E);
    Ina();
    Ina();
    Sta(0x03);
    And(0xF0);
    if (!Z()) { CODE_23ABD9(); return; }
    LdaImm(0x01);
    StaLongY(0xD8);
    CODE_23ABD9();
    return;
CODE_23ABD5:
    LdaImm(0x98);
    Sta(0x03);
    CODE_23ABD9();
}

// CODE_23ABD9 ($23ABD9; line 33888): store the tile ($03).
void LevelLoader::CODE_23ABD9() {
    Lda(0x03);
    StaLongY(0x2E);
    Cmp(0x98);
    if (!Z()) goto CODE_23ABE5;
    CODE_2AB73A();
CODE_23ABE5:
    CODE_2A8794();
    CODE_23ABE9();
}

// CODE_23ABE9 ($23ABE9; line 33896): the next tile, or the next row until
// the shape's $FF.
void LevelLoader::CODE_23ABE9() {
    CODE_23BEBB();
    Inx();
    DecM(0x02);
    if (N()) goto CODE_23ABF5;
    CODE_23AB08();
    return;
CODE_23ABF5:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    // Reads DATA_21A4B7 even when the shape came from DATA_21A50A.
    Lda(kDATA_21A4B7 + x);
    Cmp(0xFF);
    if (Z()) return;
    CODE_23AAFE();
}

// CODE_23AC19 ($23AC19; line 33926): a horizontal run of DATA_21A5B3's tile.
void LevelLoader::CODE_23AC19() {
    CODE_23ACF3();
CODE_23AC1C:
    Lda(kDATA_21A5B3 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23AC1C;
}

// CODE_23AC2A ($23AC2A; line 33938): a vertical run of DATA_21A5B5's tile.
void LevelLoader::CODE_23AC2A() {
    CODE_23ACF3();
CODE_23AC2D:
    Lda(kDATA_21A5B5 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!N()) goto CODE_23AC2D;
}

// CODE_23AC42 ($23AC42; line 33956): a diagonal going down-right.
void LevelLoader::CODE_23AC42() {
    CODE_23ACF3();
CODE_23AC45:
    Lda(kDATA_21A5B7 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23AC45;
}

// CODE_23AC61 ($23AC61; line 33976): a diagonal going up-right.
void LevelLoader::CODE_23AC61() {
    CODE_23ACF3();
CODE_23AC64:
    Lda(kDATA_21A5B9 + x);
    StaLongY(0x2E);
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    Sta(0x0700);
    Lda(0x2F);
    Sbc(0x00);
    Sta(0x2F);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23AC64;
}

// CODE_23AC80 ($23AC80; line 33996): a two-tile-tall diagonal going
// down-right.
void LevelLoader::CODE_23AC80() {
    CODE_23ACF3();
CODE_23AC83:
    Lda(kDATA_21A5BB + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Lda(kDATA_21A5BD + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sty(0x0700);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23AC83;
}

// CODE_23ACAF ($23ACAF; line 34025): a two-tile-tall diagonal going
// down-left.
void LevelLoader::CODE_23ACAF() {
    CODE_23ACF3();
CODE_23ACB2:
    Lda(kDATA_21A5BF + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Lda(kDATA_21A5C1 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_23ACEE;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Tya();
    And(0xF0);
    Ora(0x0F);
    Tay();
CODE_23ACEE:
    DecM(0x02);
    if (!N()) goto CODE_23ACB2;
}

// CODE_23ACF3 ($23ACF3; line 34070): $02 = the length, Y = $0700, X = 1 in
// the fortress tileset else 0.
void LevelLoader::CODE_23ACF3() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x02);
    if (!Z()) return;
    LdxImm(0x01);
}

// CODE_23AD09 ($23AD09; line 34087): lava (a 4-byte object); in world 5 a
// width with bit 7 set draws tile $8B one short.
void LevelLoader::CODE_23AD09() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
    LdxImm(0x00);
CODE_23AD22:
    Stz(0xD8);
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    if (!N()) goto CODE_23AD3A;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x04);
    if (!Z()) goto CODE_23AD3A;
    DecM(0x04);
    LdaImm(0x8B);
    Sta(0xD8);
CODE_23AD3A:
    Lda(0xD8);
    if (!Z()) goto CODE_23AD41;
    Lda(kDATA_21A5C3 + x);
CODE_23AD41:
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23AD3A;
    Rep(0x20);
    Lda(0x00);
    Sta(0x2E);
    Sep(0x20);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    LdxImm(0x01);
    DecM(0x03);
    if (!N()) goto CODE_23AD22;
}

// CODE_23AD6F ($23AD6F; line 34142): CODE_23AD75 with X = 0 (the BEQ is
// always taken).
void LevelLoader::CODE_23AD6F() {
    LdxImm(0x00);
    if (Z()) {
        CODE_23AD75();
        return;
    }
    CODE_23AD73();
}

// CODE_23AD73 ($23AD73; line 34146).
void LevelLoader::CODE_23AD73() {
    LdxImm(0x01);
    CODE_23AD75();
}

// CODE_23AD75 ($23AD75; line 34148).
void LevelLoader::CODE_23AD75() {
    Stx(0x02);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
    CODE_23AD89();
}

// CODE_23AD89 ($23AD89; line 34158): a column down to the ground (through
// tile $02), capped with DATA_21A5C9, then the next column.
void LevelLoader::CODE_23AD89() {
CODE_23AD89:
    Ldx(0x02);
    Lda(kDATA_21A5C5 + x);
    StaLongY(0x2E);
CODE_23AD90:
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaLongY(0x2E);
    Cmp(0x02);
    if (!Z()) goto CODE_23ADA8;
    Lda(kDATA_21A5C7 + x);
    StaLongY(0x2E);
    goto CODE_23AD90;
CODE_23ADA8:
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    Lda(0x2F);
    Sbc(0x00);
    Sta(0x2F);
    Lda(kDATA_21A5C9 + x);
    StaLongY(0x2E);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Ldy(0x0700);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23ADDD;
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0700);
    And(0xF0);
    Tay();
CODE_23ADDD:
    Sty(0x0700);
CODE_23ADE0:
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaLongY(0x2E);
    CmpM(kDATA_21A5CF + x);
    if (!Z()) goto CODE_23ADF9;
    Lda(kDATA_21A5CD + x);
    StaLongY(0x2E);
    goto CODE_23ADE0;
CODE_23ADF9:
    DecM(0x03);
    if (N()) return;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    LdxImm(0x02);
    Ldy(0x0700);
CODE_23AE0A:
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23AE24;
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0700);
    And(0xF0);
    Tay();
CODE_23AE24:
    Dex();
    if (!N()) goto CODE_23AE0A;
    Sty(0x0700);
    goto CODE_23AD89;
}

// CODE_23AE2E ($23AE2E; line 34258): a row of $9C over a row of $90 then
// $8E.
void LevelLoader::CODE_23AE2E() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Ldy(0x0700);
    Lda(0x0706);
    And(0x0F);
    Tax();
CODE_23AE3F:
    LdaImm(0x9C);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_23AE3F;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Lda(0x0706);
    And(0x0F);
    Tax();
    LdaImm(0x90);
    StaLongY(0x2E);
    CODE_23AE73();
}

// CODE_23AE6F ($23AE6F; line 34292).
void LevelLoader::CODE_23AE6F() {
    LdaImm(0x8E);
    StaLongY(0x2E);
    CODE_23AE73();
}

// CODE_23AE73 ($23AE73; line 34295).
void LevelLoader::CODE_23AE73() {
    CODE_23BEBB();
    Dex();
    if (!N()) {
        CODE_23AE6F();
        return;
    }
}

// CODE_23AE7B ($23AE7B; line 34305): a Bullet Bill shooter -- $76, $77,
// then $78 down to its height.
void LevelLoader::CODE_23AE7B() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x76);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (N()) return;
    LdaImm(0x77);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (N()) return;
CODE_23AEB0:
    LdaImm(0x78);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_23AEB0;
}
void LevelLoader::SMB3_ConstructedPlainResizableObj20_BulletBillShooter_Main() { CODE_23AE7B(); }

// CODE_23AEC7 ($23AEC7; line 34354): P-switch coins -- two rows, the second
// stopping at a $C1.
void LevelLoader::CODE_23AEC7() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x40);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x02);
    Sta(0x03);
    Ldy(0x0700);
CODE_23AEE5:
    Lda(kDATA_21A5CF + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_23AEE5;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x02);
    Sta(0x03);
CODE_23AF14:
    Lda(kDATA_21A5D1 + x);
    Cmp(0xC1);
    if (Z()) return;
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_23AF14;
}
void LevelLoader::SMB3_ConstructedPlainResizableObj22_PSwitchCoins_Main() { CODE_23AEC7(); }

// CODE_23AF2A ($23AF2A; line 34415): water, diamond blocks and the like (a
// 4-byte object: the width); object $25 in a level with a Layer 3 tide is
// invisible water (CODE_23AF87).
void LevelLoader::CODE_23AF2A() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x60);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x03);
    Lda(0x02);
    Sta(0x04);
    Ldy(0x0700);
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x01);
    if (Z()) goto CODE_23AF69;
    Cmp(0x05);
    if (Z()) goto CODE_23AF69;
    Cmp(0x06);
    if (Z()) goto CODE_23AF69;
    Cmp(0x07);
    if (Z()) goto CODE_23AF69;
    Cmp(0x0D);
    if (!Z()) goto CODE_23AF6D;
CODE_23AF69:
    Cpx(0x02);
    if (Z()) {
        CODE_23AF87();
        return;
    }
CODE_23AF6D:
    Lda(kDATA_21A5D3 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23AF6D;
    CODE_23AF82();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj25_WaterWithNoCurrent_Main() { CODE_23AF2A(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj28_DiamondBlocks_Main() { CODE_23AF2A(); }

// CODE_23AF82 ($23AF82; line 34462): the next row, and the rows below the
// first (CODE_23AFB1, which both this and CODE_23AF87 branch to, lives
// here).
void LevelLoader::CODE_23AF82() {
CODE_23AF82:
    DecM(0x03);
    if (N()) return;
    // CODE_23AFB1:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x02);
    Sta(0x04);
CODE_23AFCF:
    Cpx(0x07);
    if (!Z()) goto CODE_23AFE2;
    Rep(0x30);
    Tya();
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    StaLongY(0x2E);
    Sep(0x10);
CODE_23AFE2:
    Cpx(0x08);
    if (Z()) goto CODE_23AFFE;
    Lda(kDATA_21A5DC + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23AFCF;
    goto CODE_23AF82;
CODE_23AFFE:
    Lda(kDATA_21A5DC + x);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    And(0x00FF);
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x01);
    StaLongY(0x2E);
    Sep(0x10);
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23AFCF;
    goto CODE_23AF82;
}

// CODE_23AF87 ($23AF87; line 34467): invisible water -- tile set 8's top
// row with attribute $01.
void LevelLoader::CODE_23AF87() {
CODE_23AF87:
    LdxImm(0x08);
    Lda(kDATA_21A5D3 + x);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    And(0x00FF);
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x01);
    StaLongY(0x2E);
    Sep(0x10);
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23AF87;
    // DEC $03 / BPL CODE_23AFB1 / RTL: the same instructions CODE_23AF82
    // starts with, and CODE_23AFB1 is translated there.
    CODE_23AF82();
}

// CODE_23B024 ($23B024; line 34550): meant to be CODE_23B02A with X = 1,
// but the BEQ is never taken (retail bug, kept) and it falls into
// CODE_23B028's X = 0.
void LevelLoader::CODE_23B024() {
    LdxImm(0x01);
    if (Z()) {
        CODE_23B02A();
        return;
    }
    CODE_23B028();
}

// CODE_23B028 ($23B028; line 34556): smiling clouds.
void LevelLoader::CODE_23B028() {
    LdxImm(0x00);
    CODE_23B02A();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj0A_SmilingClouds_Main() { CODE_23B028(); }

// CODE_23B02A ($23B02A; line 34558): a horizontal run of DATA_21A5E5's tile.
void LevelLoader::CODE_23B02A() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23B034:
    Lda(kDATA_21A5E5 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23B034;
}

// CODE_23B042 ($23B042; line 34573).
void LevelLoader::CODE_23B042() {
    LdxImm(0x02);
    Lda(0x0706);
    CODE_23B057();
}

// CODE_23B04A ($23B04A; line 34578).
void LevelLoader::CODE_23B04A() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x50);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    CODE_23B057();
}

// CODE_23B057 ($23B057; line 34589): a horizontal run of DATA_21A5E7's tile.
void LevelLoader::CODE_23B057() {
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23B05E:
    Lda(kDATA_21A5E7 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23B05E;
}

// CODE_23B06C ($23B06C; line 34603): tile $06.
void LevelLoader::CODE_23B06C() {
    Ldy(0x0700);
    LdaImm(0x06);
    StaLongY(0x2E);
}

// CODE_23B074 ($23B074; line 34611): a horizontal run of $5B.
void LevelLoader::CODE_23B074() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_23B07D:
    LdaImm(0x5B);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_23B07D;
}

// SMB3_ConstructedPlainResizableObj00-03 ($23B089; line 34627): a grounded
// screw panel, X = its colour (from the dispatcher).
void LevelLoader::SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main() {
    Stx(0x0B);
    Rep(0x20);
    Lda(0x2E);
    Sta(0x02);
    Sep(0x20);
    Lda(0x0706);
    And(0x0F);
    Sta(0x00);
    LdxImm(0x00);
    CODE_23B09C();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj01_GroundedOrangeScrewPanel_Main() { SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj02_GroundedGreenScrewPanel() { SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj02_GroundedGreenScrewPanel_Main() { SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj03_GroundedBlueScrewPanel() { SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj03_GroundedBlueScrewPanel_Main() { SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); }

// CODE_23B09C ($23B09C; line 34644): one column of the panel -- top, body
// down to the ground ($53/$55), bottom -- and at the last column its
// shadow down to the ground.
void LevelLoader::CODE_23B09C() {
CODE_23B09C:
    Txa();
    Ldx(0x0B);
    Clc();
    AdcM(kDATA_21A644 + x);
    Sta(0x0C);
    Tax();
    Lda(0x0706);
    And(0xC0);
    Sta(0x01);
    Ldy(0x0700);
    Cpx(0x06);
    if (!Z()) goto CODE_23B0C8;
    Lda(0x0350);
    Cmp(0x0C);
    if (!Z()) goto CODE_23B0C8;
    LdaLongY(0x2E);
    Cmp(0x80);
    if (Z()) goto CODE_23B0C8;
    CODE_23B1A5();
    LdaImm(0x0A);
    goto CODE_23B0CB;
CODE_23B0C8:
    Lda(kDATA_21A5EA + x);
CODE_23B0CB:
    StaLongY(0x2E);
CODE_23B0CD:
    CODE_23B36A();
    LdaLongY(0x2E);
    Cmp(0x53);
    if (Z()) goto CODE_23B0FB;
    Cmp(0x55);
    if (Z()) goto CODE_23B0FB;
    Ldx(0x0C);
    Cpx(0x06);
    if (!Z()) goto CODE_23B0F4;
    Lda(0x0350);
    Cmp(0x0C);
    if (!Z()) goto CODE_23B0F4;
    LdaLongY(0x2E);
    Cmp(0x80);
    if (Z()) goto CODE_23B0F4;
    CODE_23B1A5();
    LdaImm(0x0B);
    goto CODE_23B0F7;
CODE_23B0F4:
    Lda(kDATA_21A5F6 + x);
CODE_23B0F7:
    StaLongY(0x2E);
    goto CODE_23B0CD;
CODE_23B0FB:
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    Lda(0x2F);
    Sbc(0x00);
    Sta(0x2F);
    Ldx(0x0C);
    Cpx(0x06);
    if (!Z()) goto CODE_23B11D;
    Lda(0x0350);
    Cmp(0x0C);
    if (!Z()) goto CODE_23B11D;
    LdaLongY(0x2E);
    Cmp(0x0B);
    if (!Z()) goto CODE_23B11D;
    LdaImm(0x0C);
    goto CODE_23B120;
CODE_23B11D:
    Lda(kDATA_21A602 + x);
CODE_23B120:
    StaLongY(0x2E);
    Rep(0x20);
    Lda(0x02);
    Sta(0x2E);
    Sep(0x20);
    Ldy(0x0700);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23B153;
    Lda(0x0700);
    And(0xF0);
    Tay();
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x02);
    Sep(0x20);
    Lda(0x03);
    Sta(0x04);
    Lda(0x0E);
    And(0x10);
    if (!Z()) goto CODE_23B153;
    IncM(0x04);
CODE_23B153:
    Sty(0x0700);
    DecM(0x00);
    LdxImm(0x01);
    Lda(0x00);
    Cmp(0x01);
    if (!N()) goto CODE_23B165;
    Inx();
    Cmp(0x00);
    if (!Z()) goto CODE_23B16A;
CODE_23B165:
    Stx(0x0C);
    goto CODE_23B09C;
CODE_23B16A:
    LdaLongY(0x2E);
    Cmp(0x80);
    if (Z()) goto CODE_23B182;
    Cmp(0x90);
    if (!C()) goto CODE_23B17C;
    Cmp(0x9F);
    if (C()) goto CODE_23B17C;
    LdaImm(0x9D);
    goto CODE_23B180;
CODE_23B17C:
    And(0xC0);
    Ora(0x0B);
CODE_23B180:
    StaLongY(0x2E);
CODE_23B182:
    CODE_23B36A();
    LdaLongY(0x2E);
    Cmp(0x53);
    if (Z()) return;
    Cmp(0x57);
    if (!Z()) goto CODE_23B190;
    return;
CODE_23B190:
    LdxImm(0x18);
    LdaLongY(0x2E);
CODE_23B194:
    CmpM(kDATA_21A60E + x);
    if (Z()) goto CODE_23B19E;
    Dex();
    if (!N()) goto CODE_23B194;
    goto CODE_23B182;
CODE_23B19E:
    Lda(kDATA_21A627 + x);
    StaLongY(0x2E);
    goto CODE_23B182;
}

// CODE_23B1A5 ($23B1A5; line 34801): attribute $01 under the tile at Y.
void LevelLoader::CODE_23B1A5() {
    Phx();
    Phy();
    Rep(0x30);
    Tya();
    And(0x00FF);
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x01);
    StaLongY(0x2E);
    Sep(0x10);
    Ply();
    Plx();
}

// SMB3_ConstructedPlainResizableObj04-07 ($23B1BC; line 34820): a floating
// screw panel, two rows.
void LevelLoader::SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0x50);
    Pha();
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x02);
    Pla();
    And(0x0F);
    Sta(0x03);
    Sta(0x05);
    Stz(0x04);
    CODE_23B1DC();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj05_FloatingOrangeScrewPanel_Main() { SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj06_FloatingGreenScrewPanel() { SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj06_FloatingGreenScrewPanel_Main() { SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj07_FloatingBlueScrewPanel() { SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); }
void LevelLoader::SMB3_ConstructedPlainResizableObj07_FloatingBlueScrewPanel_Main() { SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); }

// CODE_23B1DC ($23B1DC; line 34847): one row of the floating panel.
void LevelLoader::CODE_23B1DC() {
CODE_23B1DC:
    Ldx(0x02);
    Lda(0x04);
    Clc();
    AdcM(kDATA_21A644 + x);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_21A648 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x05);
CODE_23B1F3:
    Lda(kDATA_21A654 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x05);
    Lda(0x05);
    Cmp(0x01);
    if (!Z()) goto CODE_23B1F3;
    Lda(kDATA_21A660 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x03);
    Sta(0x05);
    IncM(0x04);
    Lda(0x04);
    Cmp(0x02);
    if (!Z()) goto CODE_23B1DC;
}

// CODE_23B233 ($23B233; line 34891): $05ED = $3B, and a random number.
void LevelLoader::CODE_23B233() {
    LdaImm(0x3B);
    Sta(0x05ED);
    SMB3_GetRand_Main();
}

// CODE_23B23D ($23B23D; line 34899): $80 tiles below become $85.
void LevelLoader::CODE_23B23D() {
    Ldy(0x0700);
CODE_23B240:
    LdaLongY(0x2E);
    Cmp(0x80);
    if (Z()) goto CODE_23B24A;
    Cmp(0x80);
    if (!Z()) return;
CODE_23B24A:
    LdaImm(0x85);
    StaLongY(0x2E);
    CODE_23B36A();
    goto CODE_23B240;
}

// SMB3_ConstructedPlainResizableObj08_LineOfBushes ($23B254; line 34921):
// a run of $86 (the bushes at the start of 1-1).
void LevelLoader::SMB3_ConstructedPlainResizableObj08_LineOfBushes_Main() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_23B25D:
    LdaImm(0x86);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_23B25D;
}

// SMB3_ConstructedPlainResizableObj09_Hole ($23B269; line 34938): the BEQ
// is always taken.
void LevelLoader::SMB3_ConstructedPlainResizableObj09_Hole_Main() {
    LdxImm(0x00);
    if (Z()) {
        CODE_23B26F();
        return;
    }
    CODE_23B26D();
}

// CODE_23B26D ($23B26D; line 34943).
void LevelLoader::CODE_23B26D() {
    LdxImm(0x02);
    CODE_23B26F();
}

// CODE_23B26F ($23B26F; line 34945): a hole, rows down to the bottom of the
// screen ($B0).
void LevelLoader::CODE_23B26F() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23B281:
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_21A67B + x);
    StaLongY(0x2E);
    goto CODE_23B291;
CODE_23B28C:
    Lda(kDATA_21A67F + x);
    StaLongY(0x2E);
CODE_23B291:
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_23B28C;
    Lda(kDATA_21A683 + x);
    StaLongY(0x2E);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Inx();
    Cpy(0xB0);
    if (!C()) goto CODE_23B281;
}

// SMB3_ConstructedPlainResizableObj0B/0C ($23B2BE; line 34991): wooden
// ground (a 4-byte object: the width).
void LevelLoader::SMB3_ConstructedPlainResizableObj0B_WoodenGround_Main() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0xC0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Ldx(kDATA_21A693 + y);
    Pla();
    And(0x0F);
    Sta(0x03);
    Lda(0x02);
    Sta(0x04);
    Ldy(0x0700);
    Lda(kDATA_21A687 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (Z()) {
        CODE_23B316();
        return;
    }
    CODE_23B305();
}
void LevelLoader::SMB3_ConstructedPlainResizableObj0C_UnderwaterWoodenGround_Main() { SMB3_ConstructedPlainResizableObj0B_WoodenGround_Main(); }

// CODE_23B305 ($23B305; line 35031): the top row's middle.
void LevelLoader::CODE_23B305() {
CODE_23B305:
    Lda(kDATA_21A687 + 1 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B305;
    CODE_23B316();
}

// CODE_23B316 ($23B316; line 35038): the top row's right end and the rows
// below.
void LevelLoader::CODE_23B316() {
    Lda(kDATA_21A687 + 2 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x03);
    if (N()) return;
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_21A68D + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (Z()) goto CODE_23B363;
CODE_23B352:
    Lda(kDATA_21A68D + 1 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B352;
CODE_23B363:
    Lda(kDATA_21A68D + 2 + x);
    StaLongY(0x2E);
}

// CODE_23B369 ($23B369; line 35080): RTL.
void LevelLoader::CODE_23B369() {
}

// CODE_23B36A ($23B36A; line 35085): one row down.
void LevelLoader::CODE_23B36A() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
}

// CODE_23B3B8 ($23B3B8; line 35142): a single tile from DATA_21A69B by
// $0706; five of them patch the tile beside or below with an edge.
void LevelLoader::CODE_23B3B8() {
    Ldx(0x0706);
    Ldy(0x0700);
    Lda(kDATA_21A69B + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    Phx();
    LdxImm(0x00);
    Cmp(0x33);
    if (Z()) goto CODE_23B3E5;
    Cmp(0x35);
    if (Z()) goto CODE_23B3E4;
    Cmp(0xA7);
    if (Z()) goto CODE_23B3E3;
    Cmp(0xAC);
    if (Z()) goto CODE_23B3E2;
    Cmp(0xA9);
    if (Z()) goto CODE_23B3E1;
    CODE_23B48E();
    return;
CODE_23B3E1:
    Inx();
CODE_23B3E2:
    Inx();
CODE_23B3E3:
    Inx();
CODE_23B3E4:
    Inx();
CODE_23B3E5:
    Lda(0x30);
    Sta(0xDA);
    Sta(0xDD);
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x000F);
    Sta(0xD8);
    Clc();
    Adc(0x0020);
    Sta(0xDB);
    Sep(0x20);
    Phy();
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23B417;
    Rep(0x21);
    Lda(0xD8);
    Adc(0x01A0);
    Sta(0xD8);
    Lda(0xDB);
    Clc();
    Adc(0x01A0);
    Sta(0xDB);
    Sep(0x20);
CODE_23B417:
    Ply();
    LdaLongY(0xD8);
    Cmp(0x34);
    if (Z()) goto CODE_23B43F;
    LdaLongY(0xDB);
    Cmp(0x9A);
    if (Z()) goto CODE_23B433;
    Cmp(0x26);
    if (Z()) goto CODE_23B433;
    Dey();
    Dey();
    LdaLongY(0xD8);
    Cmp(0xA0);
    if (!Z()) goto CODE_23B472;
    Iny();
    goto CODE_23B44A;
CODE_23B433:
    Rep(0x20);
    Lda(0xDB);
    Sec();
    Sbc(0x0011);
    Sta(0xD8);
    Sep(0x20);
CODE_23B43F:
    Rep(0x21);
    Lda(0xD8);
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
CODE_23B44A:
    Phy();
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23B45D;
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_23B45D:
    Ply();
    Lda(kDATA_23B49E + x);
    StaLongY(0xD8);
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
    Plx();
    CODE_23B49D();
    return;
CODE_23B472:
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x0020);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0x9A);
    if (!Z()) {
        CODE_23B48E();
        return;
    }
    Lda(0x0350);
    Cmp(0x1D);
    if (Z()) {
        CODE_23B48E();
        return;
    }
    Iny();
    goto CODE_23B44A;
}

// CODE_23B48E ($23B48E; line 35269): pulls the X CODE_23B3B8 pushed.
void LevelLoader::CODE_23B48E() {
    Plx();
    LdaLongY(0x2E);
    Cmp(0x0D);
    if (Z()) {
        CODE_23B49D();
        return;
    }
    Cmp(0x04);
    if (Z()) {
        CODE_23B49D();
        return;
    }
    CODE_2AB73A();
    CODE_23B49D();
}

// CODE_23B49D ($23B49D; line 35277): RTL.
void LevelLoader::CODE_23B49D() {
}

// CODE_23B4A3 ($23B4A3; line 35285): a slope, one row longer each row.
void LevelLoader::CODE_23B4A3() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Stz(0x02);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x03);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B4C0:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    if (Z()) goto CODE_23B4E5;
CODE_23B4C9:
    Txa();
    if (!Z()) goto CODE_23B4D2;
    CODE_2AB73A();
    goto CODE_23B4D8;
CODE_23B4D2:
    LdaLongY(0x2E);
    Cmp(0x04);
    if (Z()) goto CODE_23B4DD;
CODE_23B4D8:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B4DD:
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B4C9;
CODE_23B4E5:
    Lda(kDATA_21A6AA + x);
    StaLongY(0x2E);
    CODE_2A89DC();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    IncM(0x02);
    DecM(0x03);
    if (!N()) goto CODE_23B4C0;
}

// CODE_23B50E ($23B50E; line 35349): a slope going down-left.
void LevelLoader::CODE_23B50E() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Stz(0x02);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x03);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B52B:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_21A6AD + x);
    StaLongY(0x2E);
    CODE_2A8AE2();
    goto CODE_23B55F;
CODE_23B53D:
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (Z()) goto CODE_23B55A;
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_23B55F;
    Cmp(0x09);
    if (Z()) goto CODE_23B55F;
CODE_23B55A:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B55F:
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_23B53D;
    IncM(0x02);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x0F);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_23B5A2;
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
CODE_23B5A2:
    Sty(0x0700);
    DecM(0x03);
    if (!N()) goto CODE_23B52B;
}

// CODE_23B5AA ($23B5AA; line 35439): a slope going down-right.
void LevelLoader::CODE_23B5AA() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x02);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
    CODE_23B5C5();
}

// CODE_23B5C5 ($23B5C5; line 35457): one row of it.
void LevelLoader::CODE_23B5C5() {
CODE_23B5C5:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_21A6B0 + x);
    StaLongY(0x2E);
    Txa();
    if (Z()) goto CODE_23B5DF;
    CODE_2A881E();
    goto CODE_23B5DF;
CODE_23B5DA:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B5DF:
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_23B5DA;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23B617;
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    Dey();
    Tya();
    And(0xF0);
    Tay();
CODE_23B617:
    Sty(0x0700);
    DecM(0x02);
    if (N()) return;
    goto CODE_23B5C5;
}

// CODE_23B622 ($23B622; line 35513): a slope, one tile longer each row,
// filling only where the attribute plane is clear.
void LevelLoader::CODE_23B622() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x02);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B63D:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    if (Z()) goto CODE_23B666;
CODE_23B646:
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (!Z()) goto CODE_23B65E;
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B65E:
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B646;
CODE_23B666:
    Lda(kDATA_21A6B3 + x);
    StaLongY(0x2E);
    Txa();
    if (Z()) goto CODE_23B67A;
    Phx();
    LdxImm(0x00);
    CODE_2A8844();
    CODE_2A87B2();
    Plx();
CODE_23B67A:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!N()) goto CODE_23B63D;
}

// CODE_23B698 ($23B698; line 35581): a steep slope.
void LevelLoader::CODE_23B698() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdaImm(0x00);
    Sta(0x02);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x03);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B6B7:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    if (Z()) goto CODE_23B6DF;
CODE_23B6C0:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Txa();
    if (Z()) goto CODE_23B6D2;
    LdaLongY(0x2E);
    Cmp(0x08);
    if (Z()) goto CODE_23B6D7;
CODE_23B6D2:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B6D7:
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B6C0;
CODE_23B6DF:
    Lda(kDATA_21A6B6 + x);
    StaLongY(0x2E);
    Txa();
    if (!Z()) goto CODE_23B6EF;
    Phx();
    LdxImm(0x04);
    CODE_2A89DC();
    Plx();
CODE_23B6EF:
    CODE_23BEBB();
    Lda(kDATA_21A6B9 + x);
    StaLongY(0x2E);
    Cmp(0x9F);
    if (!Z()) goto CODE_23B700;
    CODE_2A89DC();
CODE_23B700:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    IncM(0x02);
    DecM(0x03);
    if (!N()) goto CODE_23B6B7;
}

// CODE_23B720 ($23B720; line 35658): a steep slope going down-left.
void LevelLoader::CODE_23B720() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdaImm(0x00);
    Sta(0x02);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x03);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
    CODE_23B73F();
}

// CODE_23B73F ($23B73F; line 35678): one row of it.
void LevelLoader::CODE_23B73F() {
CODE_23B73F:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_21A6BC + x);
    StaLongY(0x2E);
    Cmp(0x9C);
    if (!Z()) goto CODE_23B757;
    Phx();
    LdxImm(0x03);
    CODE_2A8AE2();
    Plx();
CODE_23B757:
    CODE_23BEBB();
    Lda(kDATA_21A6BF + x);
    StaLongY(0x2E);
    Cmp(0x9D);
    if (!Z()) goto CODE_23B795;
    CODE_2A87B2();
    goto CODE_23B795;
CODE_23B76A:
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (Z()) goto CODE_23B787;
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_23B78C;
    Cmp(0x07);
    if (Z()) goto CODE_23B78C;
CODE_23B787:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B78C:
    CODE_23BEBB();
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B795:
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_23B76A;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x0E);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Tya();
    And(0x0F);
    Cmp(0x0E);
    if (!C()) goto CODE_23B7D7;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
CODE_23B7D7:
    Sty(0x0700);
    IncM(0x02);
    DecM(0x03);
    if (N()) return;
    goto CODE_23B73F;
}

// CODE_23B7E4 ($23B7E4; line 35769): a steep slope going down-right.
void LevelLoader::CODE_23B7E4() {
    Rep(0x20);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x02);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B7FF:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_21A6C2 + x);
    StaLongY(0x2E);
    CODE_2A8776();
    CODE_23BEBB();
    Lda(kDATA_21A6C5 + x);
    StaLongY(0x2E);
    goto CODE_23B828;
CODE_23B81A:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
CODE_23B828:
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_23B81A;
    Rep(0x20);
    Lda(0x00);
    Sta(0x2E);
    Sep(0x20);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Iny();
    Tya();
    And(0x0F);
    Cmp(0x02);
    if (C()) goto CODE_23B863;
    Rep(0x21);
    Lda(0x2E);
    Adc(0x01B0);
    Sta(0x2E);
    Sta(0x00);
    Sep(0x20);
    Dey();
    Dey();
    Tya();
    And(0xF1);
    Tay();
CODE_23B863:
    Sty(0x0700);
    DecM(0x02);
    if (!N()) goto CODE_23B7FF;
}

// CODE_23B86B ($23B86B; line 35846): a steep slope, two tiles longer each
// row.
void LevelLoader::CODE_23B86B() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x02);
    Pla();
    Sec();
    Sbc(0x10);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
CODE_23B886:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    if (Z()) goto CODE_23B8A5;
CODE_23B88F:
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Lda(kDATA_21A6A7 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) goto CODE_23B88F;
CODE_23B8A5:
    Lda(kDATA_21A6C8 + x);
    StaLongY(0x2E);
    Cpx(0x01);
    if (!Z()) goto CODE_23B8B2;
    CODE_2A87B2();
CODE_23B8B2:
    CODE_23BEBB();
    Lda(kDATA_21A6CB + x);
    StaLongY(0x2E);
    Cmp(0xA5);
    if (!Z()) goto CODE_23B8C7;
    Phx();
    LdxImm(0x01);
    CODE_2A8844();
    Plx();
CODE_23B8C7:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!N()) goto CODE_23B886;
}

// CODE_23B8E5 ($23B8E5; line 35913): a vertical run of DATA_21A6CE's tile.
void LevelLoader::CODE_23B8E5() {
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x00);
    Pla();
    Sec();
    Sbc(0xD0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Ldy(0x0700);
    CODE_23B8F9();
}

// CODE_23B8F9 ($23B8F9; line 35927): one tile of it; type 0 patches the
// tile down-left of it with an edge ($09, attribute $01).
void LevelLoader::CODE_23B8F9() {
CODE_23B8F9:
    Lda(kDATA_21A6CE + x);
    StaLongY(0x2E);
    Txa();
    if (!Z()) goto CODE_23B932;
    Phy();
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Tya();
    Clc();
    Adc(0x0F);
    Tay();
    LdaLongY(0xD8);
    Cmp(0x25);
    if (Z()) goto CODE_23B921;
    Cmp(0x26);
    if (Z()) goto CODE_23B921;
    Cmp(0x33);
    if (!Z()) goto CODE_23B931;
CODE_23B921:
    Iny();
    LdaImm(0x09);
    StaLongY(0xD8);
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
CODE_23B931:
    Ply();
CODE_23B932:
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x00);
    if (!N()) goto CODE_23B8F9;
}

// CODE_23B946 ($23B946; line 35977): the same, types 3 on.
void LevelLoader::CODE_23B946() {
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x00);
    Pla();
    Sec();
    Sbc(0xD0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    Adc(0x03);
    Tax();
    Ldy(0x0700);
    CODE_23B8F9();
}

// CODE_23B960 ($23B960; line 35997): a rectangle (a 4-byte object: the
// width) -- a top row, then fill where the attribute plane is clear.
void LevelLoader::CODE_23B960() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    And(0x0F);
    Sta(0x04);
    Pla();
    Sec();
    Sbc(0x40);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
CODE_23B993:
    Cpx(0x03);
    if (C()) goto CODE_23B9C4;
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (Z()) goto CODE_23B9C4;
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_23B9D9;
    Cmp(0x04);
    if (Z()) goto CODE_23B9D9;
    Cmp(0x05);
    if (Z()) goto CODE_23B9D9;
    Cmp(0x07);
    if (Z()) goto CODE_23B9D9;
    Cmp(0x09);
    if (Z()) goto CODE_23B9D9;
    Cmp(0x0A);
    if (Z()) goto CODE_23B9D9;
CODE_23B9C4:
    CODE_2AB73A();
    Lda(kDATA_21A6D4 + x);
    StaLongY(0x2E);
    Cmp(0x37);
    if (Z()) goto CODE_23B9D9;
    Cmp(0xAB);
    if (Z()) goto CODE_23B9D9;
    CODE_2A892C();
CODE_23B9D9:
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_23B993;
    goto CODE_23BA0F;
CODE_23B9E7:
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (!Z()) goto CODE_23BA03;
    Lda(kDATA_21A6DA + x);
    StaLongY(0x2E);
    CODE_2AB73A();
CODE_23BA03:
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_23B9E7;
CODE_23BA0F:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x02);
    Sta(0x03);
    DecM(0x04);
    if (!N()) goto CODE_23B9E7;
}

// CODE_23BA32 ($23BA32; line 36110): a rectangle (a 4-byte object: the
// width) with a bottom row, and an edge patched in at its lower left.
void LevelLoader::CODE_23BA32() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0xA0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
CODE_23BA5F:
    Lda(0x02);
    Sta(0x03);
    Ldy(0x0700);
    Lda(0x04);
    if (Z()) goto CODE_23BAD0;
CODE_23BA6A:
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Lda(0x2E);
    Sec();
    Sbc(0x0010);
    Sta(0xDB);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Sta(0xDD);
    LdaLongY(0xDB);
    Cmp(0x26);
    if (Z()) goto CODE_23BA97;
    LdaLongY(0xD8);
    if (Z()) goto CODE_23BA97;
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_23BAA0;
    Cmp(0x04);
    if (Z()) goto CODE_23BAA0;
CODE_23BA97:
    Lda(kDATA_21A6E0 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
CODE_23BAA0:
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_23BA6A;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x04);
    if (!Z()) goto CODE_23BA5F;
    Lda(0x02);
    Sta(0x03);
    Ldy(0x0700);
CODE_23BAD0:
    // With a height of 0, $DA is whatever it was before (not set here).
    Phy();
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
CODE_23BAD9:
    Lda(kDATA_21A6E3 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_2A886F();
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_23BAD9;
    Ply();
    LdaLongY(0xD8);
    Cmp(0xF4);
    if (Z()) goto CODE_23BAFD;
    Cmp(0xA6);
    if (!Z()) return;
CODE_23BAFD:
    Rep(0x21);
    Lda(0xD8);
    Adc(0x000F);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xF8);
    if (Z()) goto CODE_23BB16;
    Cmp(0xAA);
    if (Z()) goto CODE_23BB16;
    Cmp(0xBF);
    if (!Z()) return;
CODE_23BB16:
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x06);
    StaLongY(0xD8);
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
}

// CODE_23BB32 ($23BB32; line 36247): a rectangle (a 4-byte object: the
// width), DATA_21A6E6's tile on the top row and DATA_21A6E9's below.
void LevelLoader::CODE_23BB32() {
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(0x02);
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(0x03);
    if (Z()) goto CODE_23BB83;
CODE_23BB69:
    Lda(kDATA_21A6E6 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_23BB69;
    goto CODE_23BB90;
CODE_23BB7C:
    Lda(0x02);
    Sta(0x04);
    Ldy(0x0700);
CODE_23BB83:
    Lda(kDATA_21A6E9 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_23BB83;
CODE_23BB90:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x03);
    if (!N()) goto CODE_23BB7C;
}

// CODE_23BBAE ($23BBAE; line 36318): RTL.
void LevelLoader::CODE_23BBAE() {
}

// CODE_23BBAF ($23BBAF; line 36323): fill every row from this column to the
// end of the screen pair with DATA_21A6EC's tile.
void LevelLoader::CODE_23BBAF() {
    Lda(0x0706);
    Sec();
    Sbc(0x0D);
    Tay();
    Ldx(0x0700);
    Lda(0x0E);
    And(0x10);
    if (!Z()) goto CODE_23BBC3;
    Cpx(0xC0);
    if (!C()) goto CODE_23BBCB;
CODE_23BBC3:
    Txa();
    Sec();
    Sbc(0xC0);
    Tax();
    CODE_23BBD6();
    return;
CODE_23BBCB:
    Lda(kDATA_21A6EC + y);
    CODE_209809();
    Cpx(0x00);
    if (!Z()) goto CODE_23BBCB;
    CODE_23BBD6();
}

// CODE_23BBD6 ($23BBD6; line 36346).
void LevelLoader::CODE_23BBD6() {
CODE_23BBD6:
    Lda(kDATA_21A6EC + y);
    CODE_20986D();
    Inx();
    Cpx(0xF0);
    if (!Z()) goto CODE_23BBD6;
}

// CODE_23BC59 ($23BC59; line 36426): a run of $81, $82..., $83, each
// patching a $9A below it.
void LevelLoader::CODE_23BC59() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Lda(0x30);
    Sta(0xDA);
    Ldy(0x0700);
    LdaImm(0x81);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BC93();
    goto CODE_23BC7F;
CODE_23BC74:
    LdaImm(0x82);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BC93();
CODE_23BC7F:
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_23BC74;
    LdaImm(0x83);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BC93();
}

// CODE_23BC93 ($23BC93; line 36454): a $9A one row down becomes $0D with
// attribute $01.
void LevelLoader::CODE_23BC93() {
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0x9A);
    if (!Z()) return;
    LdaImm(0x0D);
    StaLongY(0xD8);
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
}

// CODE_23BCB5 ($23BCB5; line 36477): a two-row strip (left, middle, right).
void LevelLoader::CODE_23BCB5() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_23BCC9:
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_21A6EF + x);
    StaLongY(0x2E);
    goto CODE_23BCD9;
CODE_23BCD4:
    Lda(kDATA_21A6F1 + x);
    StaLongY(0x2E);
CODE_23BCD9:
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_23BCD4;
    Lda(kDATA_21A6F3 + x);
    StaLongY(0x2E);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_23BCC9;
}

// CODE_23BD06 ($23BD06; line 36523): a run of DATA_21A6F5's tile, type 0
// only.
void LevelLoader::CODE_23BD06() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x10);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    if (!Z()) {
        // BNE CODE_23BD2F / RTL with the PHA still on the stack: the RTL
        // would return through the pushed byte. Not modelled.
        Untranslated("CODE_23BD06 with type != 0 (RTL with a PHA left on the stack)");
    }
    Pla();
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
CODE_23BD1E:
    Lda(kDATA_21A6F5 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_23BD1E;
}

// CODE_23BD30 ($23BD30; line 36551): DATA_21A6F7's tile by $0706.
void LevelLoader::CODE_23BD30() {
    Ldx(0x0706);
    Ldy(0x0700);
    Lda(kDATA_21A6F7 + x);
    StaLongY(0x2E);
}

// CODE_23BD3C ($23BD3C; line 36562): eight 6-tile columns from
// DATA_21A817's pointers (called loading 1-5), merged with the layout.
void LevelLoader::CODE_23BD3C() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Asl();
    Asl();
    Asl();
    Sta(0x04);
    CODE_23BD4C();
}

// CODE_23BD4C ($23BD4C; line 36572): a column's pointer.
void LevelLoader::CODE_23BD4C() {
    Lda(0x0700);
    Sta(0x05);
    Stz(0x06);
    Lda(0x04);
    Asl();
    Tax();
    Lda(kDATA_21A817 + x);
    Sta(0x02);
    Lda(kDATA_21A817 + 1 + x);
    Sta(0x03);
    CODE_23BD61();
}

// CODE_23BD61 ($23BD61; line 36583): one tile of the column. Where the
// attribute plane is set, the CMPs below test the attribute byte the REP
// block leaves in A, not the tile (retail, kept).
void LevelLoader::CODE_23BD61() {
CODE_23BD61:
    Ldy(0x05);
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (Z()) goto CODE_23BD84;
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_23BDAD;
    Cmp(0x04);
    if (Z()) goto CODE_23BDAD;
    Cmp(0x06);
    if (Z()) goto CODE_23BDAD;
CODE_23BD84:
    Ldy(0x06);
    LdaIndY(0x02);
    Ldy(0x05);
    Rep(0x21);
    Lda(0x2E);
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    if (!Z()) goto CODE_23BDA1;
    Ldy(0x06);
    LdaIndY(0x02);
    Ldy(0x05);
    StaLongY(0x2E);
CODE_23BDA1:
    Cmp(0xE3);
    if (!Z()) goto CODE_23BDAD;
    Phx();
    LdxImm(0x02);
    CODE_2A89DC();
    Plx();
CODE_23BDAD:
    Cmp(0x99);
    if (!Z()) goto CODE_23BDB9;
    Phx();
    LdxImm(0x02);
    CODE_2A8AE2();
    Plx();
CODE_23BDB9:
    Cmp(0xA8);
    if (Z()) goto CODE_23BDC1;
    Cmp(0xF6);
    if (!Z()) goto CODE_23BDC9;
CODE_23BDC1:
    Phx();
    LdxImm(0x00);
    CODE_2A88E8();
    Plx();
CODE_23BDC9:
    Cmp(0xA1);
    if (!Z()) goto CODE_23BDD5;
    Phx();
    LdxImm(0x00);
    CODE_2A8844();
    Plx();
CODE_23BDD5:
    Cmp(0xA0);
    if (!Z()) goto CODE_23BDDD;
    CODE_2A881E();
CODE_23BDDD:
    Cmp(0x26);
    if (!Z()) goto CODE_23BDE5;
    CODE_2A892C();
CODE_23BDE5:
    Cmp(0xA7);
    if (!Z()) goto CODE_23BE14;
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x000F);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xA7);
    if (Z()) goto CODE_23BE03;
    Cmp(0x9A);
    if (!Z()) goto CODE_23BE14;
CODE_23BE03:
    IncM(0xD8);
    LdaImm(0x02);
    StaLongY(0xD8);
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
CODE_23BE14:
    Tya();
    Clc();
    Adc(0x10);
    Sta(0x05);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    IncM(0x06);
    Lda(0x06);
    Cmp(0x06);
    if (Z()) goto CODE_23BE2B;
    goto CODE_23BD61;
CODE_23BE2B:
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Ldy(0x0700);
    CODE_23BEBB();
    Sty(0x0700);
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    IncM(0x04);
    Lda(0x04);
    And(0x07);
    if (Z()) return;
    CODE_23BD4C();
}

// CODE_23BE51 ($23BE51; line 36720): the throne room's image, copied from
// DATA_21A917 until $FF.
void LevelLoader::CODE_23BE51() {
    Ldy(0x0700);
    LdaImm(kDATA_21A917 & 0xFF);         // #DATA_21A917 ($17)
    Sta(0x00);
    LdaImm((kDATA_21A917 >> 8) & 0xFF);  // #DATA_21A917>>8 ($A9)
    Sta(0x01);
CODE_23BE5C:
    LdaIndY(0x00);
    Cmp(0xFF);
    if (Z()) return;
    StaLongY(0x2E);
    Iny();
    Cpy(0x00);
    if (!Z()) goto CODE_23BE6D;
    IncM(0x2F);
    IncM(0x01);
CODE_23BE6D:
    Inx();
    goto CODE_23BE5C;
}

// CODE_23BE71 ($23BE71; line 36745): the item-memory bit for the tile at
// $02 columns back from the object's end (a collected coin, a used block);
// X and Y preserved.
void LevelLoader::CODE_23BE71() {
    Stx(0x0B);
    Sty(0x0C);
    Lda(0x0E);
    And(0x10);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0D);
    Ldy(0x0F);
    Lda(0x0706);
    And(0xF0);
    if (Z()) goto CODE_23BE94;
    Lda(0x0706);
    And(0x0F);
    Sec();
    SbcM(0x02);
    Clc();
    AdcM(0x0F);
    Tay();
CODE_23BE94:
    Tya();
    And(0xF8);
    Lsr();
    Lsr();
    OraM(0x0D);
    Sta(0x0D);
    Lda(0x0415);
    if (Z()) goto CODE_23BEA9;
    Lda(0x0D);
    Clc();
    Adc(0x40);
    Sta(0x0D);
CODE_23BEA9:
    Lda(0x0C);
    And(0x07);
    Tax();
    Ldy(0x0D);
    Lda(Ram::Level_ItemMemoryBits + y);
    AndM(kDATA_21AAA8 + x);
    Ldx(0x0B);
    Ldy(0x0C);
}

// CODE_23BEBB ($23BEBB; line 36792): the next column -- past column $F,
// into the next screen's rows ($1B0 on) and back to column 0.
void LevelLoader::CODE_23BEBB() {
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) return;
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x01B0);
    Sta(0x2E);
    Sep(0x20);
    Lda(0x0700);
    And(0xF0);
    Tay();
}

// CODE_23BED4 ($23BED4; line 36813): the $E0 command, a screen's exit --
// its properties and entrance X for the screen in $0E's low nybble.
void LevelLoader::CODE_23BED4() {
    Lda(0x0E);
    And(0x0F);
    Tay();
    Lda(0x0F);
    Sta(Ram::Level_SubscreenExitProperties + y);
    Lda(0x0706);
    Sta(Ram::Level_SubscreenExitEntranceXPosition + y);
}

// --- the spade games' tilesets ($0F-$11) ---------------------------------------------
//
// The spade panel's intro room is tileset $0F; the sliding picture ($10) and
// the card game ($11) skip the loader (CODE_208753), but DATA_209BCC,
// DATA_209C0C and DATA_209C4C point all three at these.

namespace {

constexpr uint32_t kDATA_239147 = 0x239147;  // the resizable objects: one type
constexpr uint32_t kDATA_239155 = 0x239155;  // the static objects, by $0706
constexpr uint32_t kDATA_2196B9 = 0x2196B9;  // CODE_23916A's rows: left, middle, right tile
constexpr uint32_t kDATA_2196BF = 0x2196BF;  // CODE_2391AF's runs ($80 next row, $FF end)
constexpr uint32_t kDATA_2196EA = 0x2196EA;  // ... and the tile each run repeats
constexpr uint32_t kDATA_2196F2 = 0x2196F2;  // CODE_2391EF's 3x4 blocks
constexpr uint32_t kDATA_219716 = 0x219716;  // the power-ups that pick one
constexpr uint32_t kDATA_219719 = 0x219719;  // and each one's start in DATA_2196F2
constexpr uint32_t kDATA_21971C = 0x21971C;  // CODE_23922C's 2x4 block
constexpr uint32_t kDATA_219724 = 0x219724;  // CODE_23928C's 2x2 block
constexpr uint32_t kDATA_219728 = 0x219728;  // CODE_2392AF's 2x2 block

// CODE_23924F's frame and CODE_2392D2's fill (Map16 tiles).
constexpr uint8_t kFrameTopLeft = 0xC1;
constexpr uint8_t kFrameTop = 0xC4;
constexpr uint8_t kFrameTopRight = 0xC6;
constexpr uint8_t kFrameLeft = 0xC2;
constexpr uint8_t kFrameRight = 0xC7;
constexpr uint8_t kFrameBottomLeft = 0xC3;
constexpr uint8_t kFrameBottom = 0xC5;
constexpr uint8_t kFrameBottomRight = 0xC8;
constexpr uint8_t kSpadeRoomFillTile = 0xC0;

} // namespace

// SMB3_InitializeTilesetXXLevel_Minigame_Main ($239110; line 105025): the
// buffer's first $40 bytes of each column tile $09, the rest $40 on top of
// $09, then the level data.
void LevelLoader::SMB3_InitializeTilesetXXLevel_Minigame_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x09);
        CODE_20986D();
        CODE_209809();
        Cpx(0x40);
    } while (!Z());
    do {
        LdaImm(0x40);
        CODE_20986D();
        LdaImm(0x09);
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessSpadeLevelIntroResizableObjects_Main ($239135; line 29838),
// which is also the sliding-tile and card-flip games' entry: JSR CODE_239139.
void LevelLoader::SMB3_ProcessSpadeLevelIntroResizableObjects_Main() {
    CODE_239139();
}

// CODE_239139 ($239139; line 29848): the type, ($0706 >> 4) - 1, through
// DATA_239147's one entry.
void LevelLoader::CODE_239139() {
    Lda(0x0706);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Dex();
    Txa();
    switch (const uint8_t i = ExecutePtrLong(kDATA_239147); i) {
        case 0x00: CODE_2392D2(); return;
        default: DispatchOverrun("DATA_239147", i);
    }
}

// CODE_23914A ($23914A; line 29866): the static objects, JSR CODE_23914E.
void LevelLoader::CODE_23914A() {
    CODE_23914E();
}

// CODE_23914E ($23914E; line 29870): $0706 through DATA_239155.
void LevelLoader::CODE_23914E() {
    Lda(0x0706);
    switch (const uint8_t i = ExecutePtrLong(kDATA_239155); i) {
        case 0x00: CODE_2391EF(); return;
        case 0x01: CODE_23922C(); return;
        case 0x02: CODE_23924F(); return;
        case 0x03: CODE_23928C(); return;
        case 0x04: CODE_23916A(); return;
        case 0x05: CODE_2391AF(); return;
        case 0x06: CODE_2392AF(); return;
        default: DispatchOverrun("DATA_239155", i);
    }
}

// CODE_23916A ($23916A; line 29885): two rows, each a left tile, four
// middle ones and a right one, from DATA_2196B9.
void LevelLoader::CODE_23916A() {
    LdaImm(0x00);
    Sta(0x00);
CODE_23916E:
    Ldx(0x00);
    Lda(kDATA_2196B9 + x);
    Sta(0x01);
    Lda(kDATA_2196B9 + 1 + x);
    Sta(0x02);
    Lda(kDATA_2196B9 + 2 + x);
    Sta(0x03);
    Txa();
    Clc();
    Adc(0x03);
    Sta(0x00);
    LdxImm(0x00);
    Ldy(0x0700);
    Lda(0x01);
    StaLongY(0x2E);
    do {
        // CODE_23918E.
        Iny();
        Inx();
        Lda(0x02);
        StaLongY(0x2E);
        Txa();
        And(0x07);
        Cmp(0x05);
    } while (!Z());
    Lda(0x03);
    StaLongY(0x2E);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x00);
    Cmp(0x06);
    if (!Z()) goto CODE_23916E;
}

// CODE_2391AF ($2391AF; line 29926): runs from DATA_2196BF -- the high
// nybble picks DATA_2196EA's tile, the low one the count less one; $80
// starts the next row, $FF ends.
void LevelLoader::CODE_2391AF() {
    Ldy(0x0700);
    LdxImm(0x00);
    Stx(0x0B);
CODE_2391B6:
    Ldx(0x0B);
    Lda(kDATA_2196BF + x);
    Sta(0x00);
    Cmp(0xFF);
    if (!Z()) goto CODE_2391C2;
    return;
CODE_2391C2:
    Cmp(0x80);
    if (!Z()) goto CODE_2391D5;
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    IncM(0x0B);
    goto CODE_2391B6;
CODE_2391D5:
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x00);
    And(0x0F);
    Sta(0x0A);
    do {
        // CODE_2391E0.
        Lda(kDATA_2196EA + x);
        StaLongY(0x2E);
        Iny();
        DecM(0x0A);
    } while (!N());
    IncM(0x0B);
    goto CODE_2391B6;
}

// CODE_2391EF ($2391EF; line 29969): a 3x4 block picked by the player's
// power-up ($0747,y against DATA_219716; none matching falls to entry 0).
void LevelLoader::CODE_2391EF() {
    LdxImm(0x02);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(0x0747 + y);
CODE_2391F7:
    CmpM(kDATA_219716 + x);
    if (Z()) goto CODE_2391FF;
    Dex();
    if (!Z()) goto CODE_2391F7;
CODE_2391FF:
    Lda(kDATA_219719 + x);
    Tax();
    LdaImm(0x00);
    Sta(0x02);
    Ldy(0x0700);
CODE_23920A:
    LdaImm(0x02);
    Sta(0x00);
    do {
        // CODE_23920E.
        Lda(kDATA_2196F2 + x);
        StaLongY(0x2E);
        Iny();
        Inx();
        IncM(0x02);
        DecM(0x00);
    } while (!N());
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x02);
    Cmp(0x0C);
    if (!Z()) goto CODE_23920A;
}

// CODE_23922C ($23922C; line 30007): DATA_21971C, two tiles a row, four rows.
void LevelLoader::CODE_23922C() {
    LdxImm(0x00);
    Ldy(0x0700);
    do {
        // CODE_239231.
        LdaImm(0x01);
        Sta(0x00);
        do {
            // CODE_239235.
            Lda(kDATA_21971C + x);
            StaLongY(0x2E);
            Iny();
            Inx();
            DecM(0x00);
        } while (!N());
        Lda(0x0700);
        Clc();
        Adc(0x10);
        Sta(0x0700);
        Tay();
        Cpx(0x08);
    } while (!Z());
}

// CODE_23924F ($23924F; line 30031): the room's frame, from $0700 to the
// end of row $A: corners, a top and bottom edge, and the two sides.
void LevelLoader::CODE_23924F() {
    Ldy(0x0700);
    LdaImm(kFrameTopLeft);
    StaLongY(0x2E);
    do {
        // CODE_239256.
        Iny();
        LdaImm(kFrameTop);
        StaLongY(0x2E);
        Cpy(0x0F);
    } while (!Z());
    LdaImm(kFrameTopRight);
    StaLongY(0x2E);
CODE_239263:
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_23926D;
    LdaImm(kFrameLeft);
    goto CODE_239273;  // BNE, always taken
CODE_23926D:
    Cmp(0x0F);
    if (!Z()) goto CODE_239263;
    LdaImm(kFrameRight);
CODE_239273:
    StaLongY(0x2E);
    Cpy(0x9F);
    if (!Z()) goto CODE_239263;
    Iny();
    LdaImm(kFrameBottomLeft);
    StaLongY(0x2E);
    do {
        // CODE_23927E.
        Iny();
        LdaImm(kFrameBottom);
        StaLongY(0x2E);
        Cpy(0xAF);
    } while (!Z());
    LdaImm(kFrameBottomRight);
    StaLongY(0x2E);
}

// CODE_23928C ($23928C; line 30074): DATA_219724, two tiles a row, two rows.
void LevelLoader::CODE_23928C() {
    LdxImm(0x00);
    Ldy(0x0700);
    do {
        // CODE_239291.
        LdaImm(0x01);
        Sta(0x00);
        do {
            // CODE_239295.
            Lda(kDATA_219724 + x);
            StaLongY(0x2E);
            Iny();
            Inx();
            DecM(0x00);
        } while (!N());
        Lda(0x0700);
        Clc();
        Adc(0x10);
        Sta(0x0700);
        Tay();
        Cpx(0x04);
    } while (!Z());
}

// CODE_2392AF ($2392AF; line 30098): DATA_219728, two tiles a row, two rows.
void LevelLoader::CODE_2392AF() {
    LdxImm(0x00);
    Ldy(0x0700);
    do {
        // CODE_2392B4.
        LdaImm(0x01);
        Sta(0x00);
        do {
            // CODE_2392B8.
            Lda(kDATA_219728 + x);
            StaLongY(0x2E);
            Iny();
            Inx();
            DecM(0x00);
        } while (!N());
        Lda(0x0700);
        Clc();
        Adc(0x10);
        Sta(0x0700);
        Tay();
        Cpx(0x04);
    } while (!Z());
}

// CODE_2392D2 ($2392D2; line 30122): two rows of kSpadeRoomFillTile,
// ($0706 & $0F) + 1 wide.
void LevelLoader::CODE_2392D2() {
    LdaImm(0x01);
    Sta(0x00);
    Ldy(0x0700);
    do {
        // CODE_2392D9.
        Lda(0x0706);
        And(0x0F);
        Tax();
        do {
            // CODE_2392DF.
            LdaImm(kSpadeRoomFillTile);
            StaLongY(0x2E);
            Iny();
            Dex();
        } while (!N());
        Lda(0x0700);
        Clc();
        Adc(0x10);
        Sta(0x0700);
        Tay();
        DecM(0x00);
    } while (!N());
}

} // namespace Games::SMB3
