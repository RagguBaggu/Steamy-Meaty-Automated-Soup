// The level loader's bank-$2A routines (M3 Unit 1; see LevelLoader.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json.
//
// Most of these write a tile through [$D8],y -- a copy of [$2E] -- and then
// CODE_2A8AD2 puts a 1 in the attribute plane under it ($D9 + $20, i.e.
// $2000 further on); CODE_2A86F5 takes that back off and steps $D8 on by
// $DB. The routines that PHK/PLB read their tables with DB = $2A; a `.w`
// low-RAM operand is the same address in any bank below $40.

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_2A83DB = 0x2A83DB;  // CODE_2A8394's 8-wide block ($80 skip, $FF end)
constexpr uint32_t kDATA_2A8477 = 0x2A8477;  // CODE_2A8483's top row
constexpr uint32_t kDATA_2A847D = 0x2A847D;  // and the row under it
constexpr uint32_t kDATA_2A85CB = 0x2A85CB;  // CODE_2A8598's tiles
constexpr uint32_t kDATA_2A8668 = 0x2A8668;  // CODE_2A85CF's first tile (read at -1,x)
constexpr uint32_t kDATA_2A866D = 0x2A866D;  // and its last
constexpr uint32_t kDATA_2A86D5 = 0x2A86D5;  // CODE_2A8674's step ($DB) per type
constexpr uint32_t kDATA_2A86E5 = 0x2A86E5;  // and its tile per type
constexpr uint32_t kDATA_2A875E = 0x2A875E;  // CODE_2A8705's first three tiles
constexpr uint32_t kDATA_2A8842 = 0x2A8842;  // CODE_2A8844's tile by X
constexpr uint32_t kDATA_2A8929 = 0x2A8929;  // CODE_2A892C's tile by what it found
constexpr uint32_t kDATA_2A89D7 = 0x2A89D7;  // CODE_2A89DC's tiles (X up to 3 reads DATA_2A89DA)
constexpr uint32_t kDATA_2A89DA = 0x2A89DA;
constexpr uint32_t kDATA_2A8ADE = 0x2A8ADE;  // CODE_2A8AE2's tile by X
constexpr uint32_t kDATA_2AB778 = 0x2AB778;  // CODE_2AB753's tile per type
constexpr uint32_t kDATA_2AB7EF = 0x2AB7EF;  // CODE_2AB787's tile per type
constexpr uint32_t kDATA_2AB7F9 = 0x2AB7F9;  // and its step ($DB)

} // namespace

// CODE_2A8338 ($2A8338; line 91335): a column of $BA/$BB pairs (attribute 0
// through CODE_2AB73A), then $02/$03 under it.
void LevelLoader::CODE_2A8338() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_2A833F:
    Ldy(0x0700);
    LdaImm(0xBA);
    StaLongY(0x2E);
    CODE_2AB73A();
    Iny();
    LdaImm(0xBB);
    StaLongY(0x2E);
    CODE_2AB73A();
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!Z()) goto CODE_2A833F;
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Ldy(0x0700);
    LdaImm(0x02);
    StaLongY(0xD8);
    CODE_2A8AD2();
    Iny();
    Lda(0xD9);
    Sec();
    Sbc(0x20);
    Sta(0xD9);
    LdaImm(0x03);
    StaLongY(0xD8);
    CODE_2A8AD2();
}

// CODE_2A838C ($2A838C; line 91379): one $E2 tile.
void LevelLoader::CODE_2A838C() {
    Ldy(0x0700);
    LdaImm(0xE2);
    StaLongY(0x2E);
}

// CODE_2A8394 ($2A8394; line 91387): DATA_2A83DB's 8-column block, with
// attribute 1 under every tile below $10.
void LevelLoader::CODE_2A8394() {
    Phb();
    Phk(0x2A);
    Plb();
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x0700);
    Sta(0x03);
    LdxImm(0x00);
CODE_2A83AE:
    Ldy(0x03);
    Lda(kDATA_2A83DB + x);
    Cmp(0x80);
    if (Z()) goto CODE_2A83C5;
    Cmp(0xFF);
    if (Z()) goto CODE_2A83D9;
    StaLongY(0x2E);
    And(0xF0);
    if (!Z()) goto CODE_2A83C5;
    LdaImm(0x01);
    StaLongY(0xD8);
CODE_2A83C5:
    Inx();
    IncM(0x03);
    Lda(0x03);
    And(0x07);
    if (!Z()) goto CODE_2A83AE;
    Lda(0x03);
    And(0xF0);
    Clc();
    Adc(0x10);
    Sta(0x03);
    goto CODE_2A83AE;
CODE_2A83D9:
    Plb();
}

// CODE_2A8483 ($2A8483; line 91504): a six-wide, two-high block.
void LevelLoader::CODE_2A8483() {
    Phb();
    Phk(0x2A);
    Plb();
    LdxImm(0x00);
    Ldy(0x0700);
    Lda(0x30);
    Sta(0xDA);
CODE_2A848F:
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(kDATA_2A8477 + x);
    StaLongY(0x2E);
    Lda(kDATA_2A847D + x);
    StaLongY(0xD8);
    CODE_23BEBB();
    Inx();
    Cpx(0x06);
    if (!Z()) goto CODE_2A848F;
    Plb();
}

// CODE_2A8598 ($2A8598; line 91654): two tiles, one under the other,
// DATA_2A85CB[type] and [type + 1] (types past 2 read past the table, as
// on the cartridge).
void LevelLoader::CODE_2A8598() {
    Phb();
    Phk(0x2A);
    Plb();
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    LdaImm(0x0010);
    Sta(0xDB);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_2A85CB + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
    CODE_2A86F5();
    Inx();
    Lda(kDATA_2A85CB + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
    Plb();
}

// CODE_2A85CF ($2A85CF; line 91686): a row whose kind is the object's
// extra byte (0: a plain row of $07; 4: with $48 either side).
void LevelLoader::CODE_2A85CF() {
    Phb();
    Phk(0x2A);
    Plb();
    LdaLong(0x2B);  // [Level_LevelDataPtrLo]
    Tax();
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0xD8);
    LdaImm(0x0001);
    Sta(0xDB);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
    Txa();
    if (Z()) goto CODE_2A8648;
    Cpx(0x04);
    if (!Z()) goto CODE_2A8615;
    Rep(0x20);
    DecM(0xD8);
    DecM(0xD8);
    Sep(0x20);
    LdaImm(0x48);
    StaLongY(0xD8);
    Rep(0x20);
    IncM(0xD8);
    Sep(0x20);
    LdaImm(0x48);
    StaLongY(0xD8);
    Rep(0x20);
    IncM(0xD8);
    Sep(0x20);
CODE_2A8615:
    Lda(kDATA_2A8668 - 1 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
    CODE_2A86F5();
    DecM(0x03);
    LdaImm(0x02);
    Sta(0x02);
    CODE_2A8655();
    Lda(kDATA_2A866D + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
    CODE_2A86F5();
    Cpx(0x04);
    if (!Z()) goto CODE_2A8653;
    LdaImm(0x48);
    StaLongY(0xD8);
    Rep(0x20);
    IncM(0xD8);
    Sep(0x20);
    LdaImm(0x48);
    StaLongY(0xD8);
    goto CODE_2A8653;
CODE_2A8648:
    LdaImm(0x10);
    Sta(0xDB);
    LdaImm(0x07);
    Sta(0x02);
    CODE_2A8655();
CODE_2A8653:
    Plb();
}

// CODE_2A8655 ($2A8655; line 91757): $03 more of tile $02, stepping $DB.
void LevelLoader::CODE_2A8655() {
loop:
    Lda(0x03);
    if (Z()) return;
    Lda(0x02);
    StaLongY(0xD8);
    CODE_2A8AD2();
    CODE_2A86F5();
    DecM(0x03);
    goto loop;
}

// CODE_2A8674 ($2A8674; line 91778): a run of one tile (length the extra
// byte, step DATA_2A86D5[type]); type 0 takes a second extra byte, the
// number of further rows.
void LevelLoader::CODE_2A8674() {
    Phb();
    Phk(0x2A);
    Plb();
    LdaLong(0x2B);  // [Level_LevelDataPtrLo]
    Sta(0x03);
    Sta(0xDD);
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Lda(0x0706);
    And(0x0F);
    Tax();
    Lda(kDATA_2A86D5 + x);
    Sta(0xDB);
    Stz(0xDC);
    Stz(0x02);
    Txa();
    if (!Z()) goto CODE_2A86A7;
    LdaLong(0x2B);
    Sta(0x02);
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Sep(0x20);
CODE_2A86A7:
    Ldy(0x0700);
CODE_2A86AA:
    Lda(kDATA_2A86E5 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
    CODE_2A86F5();
    DecM(0x03);
    if (!Z()) goto CODE_2A86AA;
    Lda(0x02);
    if (Z()) goto CODE_2A86D3;
    DecM(0x02);
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x0010);
    Sta(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0xDD);
    Sta(0x03);
    goto CODE_2A86AA;
CODE_2A86D3:
    Plb();
}

// CODE_2A86F5 ($2A86F5; line 91843): $D8 = $D8 - $2000 + $DB.
void LevelLoader::CODE_2A86F5() {
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x2000);
    Clc();
    AdcM(0xDB);
    Sta(0xD8);
    Sep(0x20);
}

// CODE_2A8705 ($2A8705; line 91856): a column upward from Y, three tiles
// then $04 (attribute 1), until a $9C or $E4 tile.
void LevelLoader::CODE_2A8705() {
    Phb();
    Phk(0x2A);
    Plb();
    Lda(0x00);
    Pha();
    Lda(0x01);
    Pha();
    Phx();
    Lda(0x30);
    Sta(0xDA);
    Sta(0xDD);
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Clc();
    Adc(0x2000);
    Sta(0xDB);
    Sep(0x20);
    LdxImm(0x00);
CODE_2A8725:
    CODE_2A8761();
    LdaLongY(0xD8);
    Cmp(0x9C);
    if (Z()) goto CODE_2A8755;
    Cmp(0xE4);
    if (Z()) goto CODE_2A8755;
    Lda(kDATA_2A875E + x);
    StaLongY(0xD8);
    Cpx(0x02);
    if (Z()) goto CODE_2A873E;
    Inx();
    goto CODE_2A8725;
CODE_2A873E:
    CODE_2A8761();
    LdaLongY(0xD8);
    Cmp(0x9C);
    if (Z()) goto CODE_2A8755;
    Cmp(0xE4);
    if (Z()) goto CODE_2A8755;
    LdaImm(0x04);
    StaLongY(0xD8);
    LdaImm(0x01);
    StaLongY(0xDB);
    goto CODE_2A873E;
CODE_2A8755:
    Plx();
    Pla();
    Sta(0x01);
    Pla();
    Sta(0x00);
    Plb();
}

// CODE_2A8761 ($2A8761; line 91915): $D8 and $DB a row up.
void LevelLoader::CODE_2A8761() {
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Lda(0xDB);
    Sec();
    Sbc(0x0010);
    Sta(0xDB);
    Sep(0x20);
}

// CODE_2A8776 ($2A8776; line 91930): the tile above, $AB -> $0B.
void LevelLoader::CODE_2A8776() {
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    Cmp(0xAB);
    if (!Z()) return;
    LdaImm(0x0B);
    StaLongY(0xD8);
    CODE_2A8AD2();
}

// CODE_2A8794 ($2A8794; line 91950): the tile below, $9A -> $0D.
void LevelLoader::CODE_2A8794() {
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    Cmp(0x9A);
    if (!Z()) return;
    LdaImm(0x0D);
    StaLongY(0xD8);
    CODE_2A8AD2();
}

// CODE_2A87B2 ($2A87B2; line 91970): fix the neighbours' edges -- down-left
// $AA gets $06 above it, up-right $A8 gets $02 below it.
void LevelLoader::CODE_2A87B2() {
    Phy();
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x000F);
    Sta(0xD8);
    Tya();
    And(0x00FF);
    if (!Z()) goto CODE_2A87CF;
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
CODE_2A87CF:
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xAA);
    if (!Z()) goto CODE_2A87E5;
    // An 8-bit subtract: no borrow into $D9, as on the cartridge.
    Lda(0xD8);
    Sec();
    Sbc(0x10);
    Sta(0xD8);
    LdaImm(0x06);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A87E5:
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8803;
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8803:
    LdaLongY(0xD8);
    Cmp(0xA8);
    if (!Z()) goto CODE_2A881C;
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x02);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A881C:
    Ply();
}

// CODE_2A881E ($2A881E; line 92034): the tile above becomes $05 unless it
// is $A8 or $34.
void LevelLoader::CODE_2A881E() {
    Phy();
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    LdaLongY(0xD8);
    Cmp(0xA8);
    if (Z()) goto CODE_2A8840;
    Cmp(0x34);
    if (Z()) goto CODE_2A8840;
    LdaImm(0x05);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8840:
    Ply();
}

// CODE_2A8844 ($2A8844; line 92061): the tile above becomes DATA_2A8842[X]
// unless it is $AA or $A9.
void LevelLoader::CODE_2A8844() {
    Phb();
    Phk(0x2A);
    Plb();
    Phx();
    Phy();
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xAA);
    if (Z()) goto CODE_2A886B;
    Cmp(0xA9);
    if (Z()) goto CODE_2A886B;
    Lda(kDATA_2A8842 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A886B:
    Ply();
    Plx();
    Plb();
}

// CODE_2A886F ($2A886F; line 92091): on a $A6 tile, fix the diagonal
// neighbours ($A8 down-right -> $05 over it; $AA/$BF down-left -> $06 over
// it). When the tile is not $A6 the down-left check uses whatever $DB/$DC
// and $DA hold from before -- a leftover the cartridge relies on too.
void LevelLoader::CODE_2A886F() {
    Phx();
    Phy();
    LdaLongY(0x2E);
    Cmp(0xA6);
    if (!Z()) goto CODE_2A88C0;
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Pha();
    Clc();
    Adc(0x0011);
    Sta(0xD8);
    Pla();
    Clc();
    Adc(0x000F);
    Sta(0xDB);
    Tya();
    And(0x000F);
    if (!Z()) goto CODE_2A88A3;
    Lda(0xD8);
    Clc();
    Adc(0x01A0);
    Sta(0xD8);
    Lda(0xDB);
    Clc();
    Adc(0x01A0);
    Sta(0xDB);
CODE_2A88A3:
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xA8);
    if (!Z()) goto CODE_2A88C0;
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x05);
    StaLongY(0xD8);
    CODE_2A8AD2();
    goto CODE_2A88E5;
CODE_2A88C0:
    Rep(0x20);
    Lda(0xDB);
    Sta(0xD8);
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xAA);
    if (Z()) goto CODE_2A88D2;
    Cmp(0xBF);
    if (!Z()) goto CODE_2A88E5;
CODE_2A88D2:
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x06);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A88E5:
    Ply();
    Plx();
}

// CODE_2A88E8 ($2A88E8; line 92163): if the tile down-left is $9A/$99/$E3,
// the one below becomes $02.
void LevelLoader::CODE_2A88E8() {
    Phy();
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Tya();
    Clc();
    Adc(0x0F);
    Tay();
    And(0xF0);
    if (!Z()) goto CODE_2A8900;
    IncM(0xD9);
CODE_2A8900:
    LdaLongY(0xD8);
    Cmp(0x9A);
    if (Z()) goto CODE_2A890E;
    Cmp(0x99);
    if (Z()) goto CODE_2A890E;
    Cmp(0xE3);
    if (!Z()) goto CODE_2A8927;
CODE_2A890E:
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8920;
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8920:
    LdaImm(0x02);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8927:
    Ply();
}

// CODE_2A892C ($2A892C; line 92210): fix the tiles around a slope piece --
// up-left by what it is (DATA_2A8929), up-right $A8/$F6 -> $02 below it,
// and a $02/$04 below becomes $AB (attribute 0).
void LevelLoader::CODE_2A892C() {
    Phb();
    Phk(0x2A);
    Plb();
    Phy();
    Phx();
    Lda(0x30);
    Sta(0xDA);
    Sta(0xDD);
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sec();
    Sbc(0x000F);
    Sta(0xDB);
    Tya();
    And(0x000F);
    if (!Z()) goto CODE_2A8951;
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
CODE_2A8951:
    Lda(0xD8);
    Sec();
    Sbc(0x0011);
    Sta(0xD8);
    Sep(0x20);
    LdxImm(0x00);
    LdaLongY(0xD8);
    Cmp(0x9F);
    if (Z()) goto CODE_2A8981;
    Cmp(0x27);
    if (Z()) goto CODE_2A8983;
    Cmp(0x35);
    if (Z()) goto CODE_2A8983;
    Cmp(0x36);
    if (Z()) goto CODE_2A8983;
    Cmp(0xE4);
    if (Z()) goto CODE_2A8982;
    Cmp(0xF8);
    if (Z()) goto CODE_2A8982;
    Cmp(0x9B);
    if (Z()) goto CODE_2A8982;
    Cmp(0xAA);
    if (Z()) goto CODE_2A8982;
    goto CODE_2A8997;
CODE_2A8981:
    Inx();
CODE_2A8982:
    Inx();
CODE_2A8983:
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(kDATA_2A8929 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8997:
    LdaLongY(0xDB);
    Cmp(0xA8);
    if (Z()) goto CODE_2A89A1;
    Cmp(0xF6);
    if (!Z()) goto CODE_2A89BC;
CODE_2A89A1:
    Rep(0x20);
    Lda(0xDB);
    Clc();
    Adc(0x0010);
    Sta(0xDB);
    Sep(0x20);
    LdaImm(0x02);
    StaLongY(0xDB);
    Lda(0xDC);
    Clc();
    Adc(0x20);
    Sta(0xDC);
    LdaImm(0x01);
    StaLongY(0xDB);
CODE_2A89BC:
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    LdaLongY(0x2E);
    Cmp(0x02);
    if (Z()) goto CODE_2A89CB;
    Cmp(0x04);
    if (!Z()) goto CODE_2A89D3;
CODE_2A89CB:
    CODE_2AB73A();
    LdaImm(0xAB);
    StaLongY(0x2E);
CODE_2A89D3:
    Plx();
    Ply();
    Plb();
}

// CODE_2A89DC ($2A89DC; line 92321): fix the tiles around the other slope
// piece. X = 3 reads one past DATA_2A89D7, into DATA_2A89DA ($08), as the
// cartridge does.
void LevelLoader::CODE_2A89DC() {
    Phb();
    Phk(0x2A);
    Plb();
    Phx();
    Phy();
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Iny();
    Tya();
    And(0x000F);
    if (!Z()) goto CODE_2A89FE;
    Lda(0xD8);
    Clc();
    Adc(0x01A0);
    Sta(0xD8);
CODE_2A89FE:
    Sep(0x20);
    LdaLongY(0xD8);
    Cmp(0xC2);
    if (!Z()) goto CODE_2A8A0E;
    Dey();
    LdaImm(0x03);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8A0E:
    Ply();
    Plx();
    Phx();
    Phy();
    LdaLongY(0x2E);
    Cmp(0x9F);
    if (Z()) goto CODE_2A8A50;
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8A31;
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8A31:
    Dey();
    LdaLongY(0xD8);
    Cmp(0x26);
    if (Z()) goto CODE_2A8A50;
    Cmp(0x33);
    if (Z()) goto CODE_2A8A50;
    Cmp(0x9A);
    if (Z()) goto CODE_2A8A50;
    Cmp(0xE3);
    if (Z()) goto CODE_2A8A50;
    Cmp(0x0D);
    if (Z()) goto CODE_2A8A50;
    Lda(kDATA_2A89D7 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8A50:
    Ply();
    Phy();
    LdaLongY(0x2E);
    Cmp(0x9B);
    if (Z()) goto CODE_2A8A5E;
    Cmp(0xE4);
    if (Z()) goto CODE_2A8A5E;
    Cmp(0x9F);
CODE_2A8A5E:
    if (!Z()) goto CODE_2A8AA8;
    Rep(0x20);
    Lda(0x2E);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8A7E;
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8A7E:
    LdxImm(0x03);
    LdaLongY(0xD8);
    Cmp(0xE3);
    if (Z()) goto CODE_2A8A9D;
    Cmp(0x9A);
    if (!Z()) goto CODE_2A8AA8;
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8A9B;
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8A9B:
    goto CODE_2A8A9F;
CODE_2A8A9D:
    LdxImm(0x02);
CODE_2A8A9F:
    Dey();
    Lda(kDATA_2A89D7 + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8AA8:
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8AB9;
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x01A0);
    Sta(0xD8);
    Sep(0x20);
CODE_2A8AB9:
    Dey();
    LdaLongY(0x2E);
    Cmp(0x9F);
    if (!Z()) goto CODE_2A8ACE;
    LdaLongY(0xD8);
    Cmp(0x86);
    if (!Z()) goto CODE_2A8ACE;
    Lda(kDATA_2A89DA);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8ACE:
    Ply();
    Plx();
    Plb();
}

// CODE_2A8AD2 ($2A8AD2; line 92470): $D9 += $20 ($2000 on: the attribute
// plane) and a 1 there.
void LevelLoader::CODE_2A8AD2() {
    Lda(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x01);
    StaLongY(0xD8);
}

// CODE_2A8AE2 ($2A8AE2; line 92484): the tile below becomes DATA_2A8ADE[X]
// unless it is $9A/$A8/$F6; a $C2 to the left turns this tile into $12
// (attribute 1).
void LevelLoader::CODE_2A8AE2() {
    Phb();
    Phk(0x2A);
    Plb();
    Phx();
    Phy();
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sta(0xDB);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Sta(0xDD);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    And(0xF0);
    if (!Z()) goto CODE_2A8B02;
    IncM(0xD9);
CODE_2A8B02:
    LdaLongY(0xD8);
    Cmp(0x9A);
    if (Z()) goto CODE_2A8B18;
    Cmp(0xA8);
    if (Z()) goto CODE_2A8B18;
    Cmp(0xF6);
    if (Z()) goto CODE_2A8B18;
    Lda(kDATA_2A8ADE + x);
    StaLongY(0xD8);
    CODE_2A8AD2();
CODE_2A8B18:
    Ply();
    Phy();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_2A8B2B;
    Rep(0x20);
    Lda(0xDB);
    Sec();
    Sbc(0x01A0);
    Sta(0xDB);
    Sep(0x20);
CODE_2A8B2B:
    Dey();
    LdaLongY(0xDB);
    Cmp(0xC2);
    if (!Z()) goto CODE_2A8B47;
    Ply();
    Phy();
    LdaImm(0x12);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x01);
    StaLongY(0x2E);
    Sep(0x10);
CODE_2A8B47:
    Ply();
    Plx();
    Plb();
}

// CODE_2AB73A ($2AB73A; line 98330): attribute 0 under the tile at [$2E],y
// ($2000 on); A, X and Y kept.
void LevelLoader::CODE_2AB73A() {
    Pha();
    Phx();
    Phy();
    Rep(0x30);
    Tya();
    And(0x00FF);
    Ora(0x2000);
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    StaLongY(0x2E);
    Sep(0x10);
    Ply();
    Plx();
    Pla();
}

// CODE_2AB753 ($2AB753; line 98350): one tile by type (attribute 1).
void LevelLoader::CODE_2AB753() {
    Phx();
    Lda(0x30);
    Sta(0xDA);
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x0706);
    And(0x0F);
    Tax();
    Lda(kDATA_2AB778 + x);
    Sta(0x02);
    Ldy(0x0700);
    Lda(0x02);
    StaLongY(0xD8);
    CODE_2A8AD2();
    Plx();
}

// CODE_2AB77C ($2AB77C; line 98375): two $23 tiles side by side.
void LevelLoader::CODE_2AB77C() {
    Ldy(0x0700);
    LdaImm(0x23);
    StaLongY(0x2E);
    Iny();
    StaLongY(0x2E);
}

// CODE_2AB787 ($2AB787; line 98385): a run of one tile (length the extra
// byte + 1, step DATA_2AB7F9[type]); type 8 instead puts $22 and runs
// right over $C2 tiles to a $F5, which becomes $23.
void LevelLoader::CODE_2AB787() {
    Phb();
    Phk(0x2A);
    Plb();
    LdaLong(0x2B);  // [Level_LevelDataPtrLo]
    Sta(0x02);
    Rep(0x20);
    Stz(0xDB);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x30);
    Sta(0xDA);
    Lda(0x0706);
    And(0x0F);
    Tax();
    Cpx(0x08);
    if (Z()) goto CODE_2AB7C6;
    Lda(kDATA_2AB7EF + x);
    Sta(0x03);
    Lda(kDATA_2AB7F9 + x);
    Sta(0xDB);
    Ldy(0x0700);
CODE_2AB7B6:
    Lda(0x03);
    StaLongY(0xD8);
    CODE_2A8AD2();
    DecM(0x02);
    if (N()) goto CODE_2AB7ED;
    CODE_2A86F5();
    goto CODE_2AB7B6;
CODE_2AB7C6:
    Ldy(0x0700);
    LdaImm(0x22);
    StaLongY(0x2E);
    CODE_2A8AD2();
CODE_2AB7D0:
    CODE_23BEBB();
    LdaLongY(0x2E);
    Cmp(0xC2);
    if (Z()) goto CODE_2AB7D0;
    Cmp(0xF5);
    if (!Z()) goto CODE_2AB7ED;
    Rep(0x20);
    Lda(0x2E);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x23);
    StaLongY(0x2E);
    CODE_2A8AD2();
CODE_2AB7ED:
    Plb();
}

} // namespace Games::SMB3
