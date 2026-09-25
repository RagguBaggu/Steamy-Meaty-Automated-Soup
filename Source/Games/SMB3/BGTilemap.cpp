// The Layer 2 background buffer (M3 Unit 2; see BGTilemap.h):
// SMB3_BufferBGTilemap_Main and the $26 background builders it dispatches
// to, all in bank $2A. Each builder fills the 9-row, $1B0-byte-per-row
// background map at $7F0000 (CODE_2A8CAC clears it first) from fixed
// patterns and from its data's pieces (CODE_2A8E54 parses one: type,
// position, size) until $FF.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (bank $2A sits at its names here).
// Main sets DB = $2A, so a `.w` data label is its full address; after an
// MVN (DB = $7F) the translation switches to Abs() operands, as the CPU does.

#include "Games/SMB3/BGTilemap.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_2A8D47 = 0x2A8D47;  // each background's data (dl, from background 1): palette, $034F, then its pieces
constexpr uint32_t kDATA_2A8FE5 = 0x2A8FE5;
constexpr uint32_t kDATA_2A8FF3 = 0x2A8FF3;
constexpr uint32_t kDATA_2A9001 = 0x2A9001;
constexpr uint32_t kDATA_2A900F = 0x2A900F;
constexpr uint32_t kDATA_2A9217 = 0x2A9217;
constexpr uint32_t kDATA_2A9252 = 0x2A9252;
constexpr uint32_t kDATA_2A925C = 0x2A925C;
constexpr uint32_t kDATA_2A9266 = 0x2A9266;
constexpr uint32_t kDATA_2A9270 = 0x2A9270;
constexpr uint32_t kDATA_2A93EF = 0x2A93EF;
constexpr uint32_t kDATA_2A9441 = 0x2A9441;
constexpr uint32_t kDATA_2A9444 = 0x2A9444;
constexpr uint32_t kDATA_2A9447 = 0x2A9447;
constexpr uint32_t kDATA_2A944A = 0x2A944A;
constexpr uint32_t kDATA_2A944D = 0x2A944D;
constexpr uint32_t kDATA_2A9450 = 0x2A9450;
constexpr uint32_t kDATA_2A948C = 0x2A948C;
constexpr uint32_t kDATA_2A95D6 = 0x2A95D6;
constexpr uint32_t kDATA_2A978A = 0x2A978A;
constexpr uint32_t kDATA_2A9796 = 0x2A9796;
constexpr uint32_t kDATA_2A97A2 = 0x2A97A2;
constexpr uint32_t kDATA_2A97AE = 0x2A97AE;
constexpr uint32_t kDATA_2A99B1 = 0x2A99B1;
constexpr uint32_t kDATA_2A9A39 = 0x2A9A39;
constexpr uint32_t kDATA_2A9AAE = 0x2A9AAE;
constexpr uint32_t kDATA_2A9AB1 = 0x2A9AB1;
constexpr uint32_t kDATA_2A9BAA = 0x2A9BAA;
constexpr uint32_t kDATA_2A9C59 = 0x2A9C59;
constexpr uint32_t kDATA_2A9C75 = 0x2A9C75;
constexpr uint32_t kDATA_2A9C89 = 0x2A9C89;
constexpr uint32_t kDATA_2A9CE0 = 0x2A9CE0;
constexpr uint32_t kDATA_2A9D74 = 0x2A9D74;
constexpr uint32_t kDATA_2A9DE3 = 0x2A9DE3;
constexpr uint32_t kDATA_2A9E8C = 0x2A9E8C;
constexpr uint32_t kDATA_2A9EE1 = 0x2A9EE1;
constexpr uint32_t kDATA_2A9F1B = 0x2A9F1B;
constexpr uint32_t kDATA_2AA026 = 0x2AA026;
constexpr uint32_t kDATA_2AA05E = 0x2AA05E;
constexpr uint32_t kDATA_2AA09B = 0x2AA09B;
constexpr uint32_t kDATA_2AA260 = 0x2AA260;
constexpr uint32_t kDATA_2AA268 = 0x2AA268;
constexpr uint32_t kDATA_2AA270 = 0x2AA270;
constexpr uint32_t kDATA_2AA278 = 0x2AA278;
constexpr uint32_t kDATA_2AA5EE = 0x2AA5EE;
constexpr uint32_t kDATA_2AA9AF = 0x2AA9AF;
constexpr uint32_t kDATA_2AA9B3 = 0x2AA9B3;
constexpr uint32_t kDATA_2AA9EE = 0x2AA9EE;
constexpr uint32_t kDATA_2AA9F2 = 0x2AA9F2;
constexpr uint32_t kDATA_2AAA47 = 0x2AAA47;
constexpr uint32_t kDATA_2AAA4B = 0x2AAA4B;
constexpr uint32_t kDATA_2AAA4F = 0x2AAA4F;
constexpr uint32_t kDATA_2AAA53 = 0x2AAA53;
constexpr uint32_t kDATA_2AAA87 = 0x2AAA87;
constexpr uint32_t kDATA_2AAA8B = 0x2AAA8B;
constexpr uint32_t kDATA_2AAB01 = 0x2AAB01;
constexpr uint32_t kDATA_2AAB0D = 0x2AAB0D;
constexpr uint32_t kDATA_2AAB19 = 0x2AAB19;
constexpr uint32_t kDATA_2AAB25 = 0x2AAB25;
constexpr uint32_t kDATA_2AADA3 = 0x2AADA3;
constexpr uint32_t kDATA_2AADD3 = 0x2AADD3;
constexpr uint32_t kDATA_2AADDB = 0x2AADDB;
constexpr uint32_t kDATA_2AAE0B = 0x2AAE0B;
constexpr uint32_t kDATA_2AAE71 = 0x2AAE71;
constexpr uint32_t kDATA_2AAE76 = 0x2AAE76;
constexpr uint32_t kDATA_2AAE7B = 0x2AAE7B;
constexpr uint32_t kDATA_2AAF2D = 0x2AAF2D;
constexpr uint32_t kDATA_2AB039 = 0x2AB039;
constexpr uint32_t kDATA_2AB2A3 = 0x2AB2A3;
constexpr uint32_t kDATA_2AB2AB = 0x2AB2AB;
constexpr uint32_t kDATA_2AB329 = 0x2AB329;
constexpr uint32_t kDATA_2AB32D = 0x2AB32D;
constexpr uint32_t kDATA_2AB345 = 0x2AB345;
constexpr uint32_t kDATA_2AB349 = 0x2AB349;
constexpr uint32_t kDATA_2AB399 = 0x2AB399;
constexpr uint32_t kDATA_2AB39D = 0x2AB39D;
constexpr uint32_t kDATA_2AB472 = 0x2AB472;
constexpr uint32_t kDATA_2AB476 = 0x2AB476;

} // namespace

void BGTilemapBuffer::Run(uint8_t entryA, uint8_t entryX, uint8_t entryY) {
    mflag = xflag = true;
    a = entryA;
    x = entryX;
    y = entryY;
    db = 0x21;
    SMB3_BufferBGTilemap_Main();
}

// CODE_2A8CAC ($2A8CAC; line 92705): clears the map, $7F0000-$7F0F2F (9 rows
// of $1B0), DB = $7F inside.
void BGTilemapBuffer::CODE_2A8CAC() {
    Phb();
    LdaImm(0x7F);  // #$7F0000>>16
    Pha();
    Plb();
    Rep(0x30);
    LdxImm(0x01AE);
CODE_2A8CB6:
    Stz(Abs(0x0000) + x);
    Stz(Abs(0x01B0) + x);
    Stz(Abs(0x0360) + x);
    Stz(Abs(0x0510) + x);
    Stz(Abs(0x06C0) + x);
    Stz(Abs(0x0870) + x);
    Stz(Abs(0x0A20) + x);
    Stz(Abs(0x0BD0) + x);
    Stz(Abs(0x0D80) + x);
    Dex();
    Dex();
    if (!N()) goto CODE_2A8CB6;
    Sep(0x30);
    Plb();
}

// CODE_2A8CD9 ($2A8CD9; line 92731): A into column X of every other row
// ($7F0000 + X, $360 apart).
void BGTilemapBuffer::CODE_2A8CD9() {
    Sta(0x7F0000 + x);
    Sta(0x7F0360 + x);
    Sta(0x7F06C0 + x);
    Sta(0x7F0A20 + x);
    Sta(0x7F0D80 + x);
}

// CODE_2A8CEE ($2A8CEE; line 92741): the same, $10 further on.
void BGTilemapBuffer::CODE_2A8CEE() {
    Sta(0x7F0010 + x);
    Sta(0x7F0370 + x);
    Sta(0x7F06D0 + x);
    Sta(0x7F0A30 + x);
    Sta(0x7F0D90 + x);
}

// CODE_2A8D03 ($2A8D03; line 92751): A into column X of all nine rows ($1B0
// apart), DB = $7F inside.
void BGTilemapBuffer::CODE_2A8D03() {
    Phb();
    LdyImm(0x7F);  // #$7F0000>>16
    Phy();
    Plb();
    Sta(Abs(0x0000) + x);
    Sta(Abs(0x01B0) + x);
    Sta(Abs(0x0360) + x);
    Sta(Abs(0x0510) + x);
    Sta(Abs(0x06C0) + x);
    Sta(Abs(0x0870) + x);
    Sta(Abs(0x0A20) + x);
    Sta(Abs(0x0BD0) + x);
    Sta(Abs(0x0D80) + x);
    Plb();
}

// CODE_2A8D25 ($2A8D25; line 92770): the same, $100 further on.
void BGTilemapBuffer::CODE_2A8D25() {
    Phb();
    LdyImm(0x7F);  // #$7F0100>>16
    Phy();
    Plb();
    Sta(Abs(0x0100) + x);
    Sta(Abs(0x02B0) + x);
    Sta(Abs(0x0460) + x);
    Sta(Abs(0x0610) + x);
    Sta(Abs(0x07C0) + x);
    Sta(Abs(0x0970) + x);
    Sta(Abs(0x0B20) + x);
    Sta(Abs(0x0CD0) + x);
    Sta(Abs(0x0E80) + x);
    Plb();
}

// SMB3_BufferBGTilemap_Main ($2A8DB6; line 103572): clears the map, turns
// HDMA off, points [$2B] at the background's data (DATA_2A8D47), takes its
// palette and $034F, and jumps to its builder.
void BGTilemapBuffer::SMB3_BufferBGTilemap_Main() {
    Phb();
    Phk(0x2A);
    Plb();
    Lda(Ram::Level_Layer2BGFromHeader);
    Cmp(0x17);  // BEQ to the next line: a useless branch
    CODE_2A8CAC();
    Stz(Ram::Global_HDMAEnableMirror);
    Stz(Reg::HDMAEnable);
    Lda(Ram::Level_Layer2BGFromHeader);
    Asl();
    Clc();
    AdcM(Ram::Level_Layer2BGFromHeader);
    Tax();
    Lda(kDATA_2A8D47 - 1 + x);
    Sta(Ram::Level_BGDataPtrBank);
    Rep(0x20);
    Lda(kDATA_2A8D47 - 3 + x);
    Sta(Ram::Level_BGDataPtrLo);
    Sep(0x20);
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(Ram::Level_Layer2BGPaletteFromHeader);
    Iny();
    LdaLongY(0x2B);
    Sta(0x034F);
    Rep(0x30);
    Lda(Ram::Level_BGDataPtrLo);
    Clc();
    Adc(0x0002);
    Sta(Ram::Level_BGDataPtrLo);
    Lda(Ram::Level_Layer2BGFromHeader);
    And(0x00FF);
    Asl();
    Tax();
    Sep(0x20);
    SMB3_BufferBGTilemap_DATA_2A8E08();
}

// SMB3_BufferBGTilemap_NoBG ($2A8E04; line 103612): backgrounds $00 and $12.
void BGTilemapBuffer::SMB3_BufferBGTilemap_NoBG() {
    Sep(0x10);
    Plb();
}

// SMB3_BufferBGTilemap_DATA_2A8E08 ($2A8E08; line 103617): Main's
// `JMP (DATA_2A8E08,x)`, X = the background * 2 (16-bit).
//
// Backgrounds $05 and $1A go to LoadLayer2BG05_ScrewedPanels_Main
// ($2A95FA; line 93772), which is below the switch: it and the three
// routines only it calls -- CODE_2A973A ($2A973A; line 93944), CODE_2A96AD
// ($2A96AD; line 93868) and CODE_2A96ED ($2A96ED; line 93903) -- are missing
// from BGTilemapRoutines.inc (its generator did not follow the `.Main`
// sublabel), so they are inlined here, each call site numbered.
void BGTilemapBuffer::SMB3_BufferBGTilemap_DATA_2A8E08() {
    switch (x >> 1) {
        case 0x00: SMB3_BufferBGTilemap_NoBG(); return;
        case 0x01: CODE_2A8EBA(); return;
        case 0x02: CODE_2A9144(); return;
        case 0x03: CODE_2A9342(); return;
        case 0x04: CODE_2A948E(); return;
        case 0x05: break;  // LoadLayer2BG05_ScrewedPanels_Main, below
        case 0x06: CODE_2A98B5(); return;
        case 0x07: CODE_2A9AB4(); return;
        case 0x08: CODE_2A9BC5(); return;
        case 0x09: CODE_2A9C9D(); return;
        case 0x0A: CODE_2A9F2D(); return;
        case 0x0B: CODE_2AA0A7(); return;
        case 0x0C: CODE_2AA181(); return;
        case 0x0D: CODE_2AA339(); return;
        case 0x0E: CODE_2AA44A(); return;
        case 0x0F: CODE_2AA69A(); return;
        case 0x10: CODE_2AA948(); return;
        case 0x11: CODE_2AAA8F(); return;
        case 0x12: SMB3_BufferBGTilemap_NoBG(); return;
        case 0x13: CODE_2AAC05(); return;
        case 0x14: CODE_2AAC05(); return;
        case 0x15: CODE_2AA0A7(); return;
        case 0x16: CODE_2AACA9(); return;
        case 0x17: CODE_2AAE8C(); return;
        case 0x18: CODE_2AA69A(); return;
        case 0x19: CODE_2AA44A(); return;
        case 0x1A: break;  // LoadLayer2BG05_ScrewedPanels_Main, below
        case 0x1B: CODE_2AAF58(); return;
        case 0x1C: CODE_2AB13F(); return;
        case 0x1D: CODE_2AA69A(); return;
        case 0x1E: CODE_2AACA9(); return;
        case 0x1F: CODE_2AB2B3(); return;
        case 0x20: CODE_2AB3A1(); return;
        case 0x21: CODE_2A8EBA(); return;
        case 0x22: CODE_2AB3FE(); return;
        case 0x23: CODE_2A9144(); return;
        case 0x24: CODE_2A9342(); return;
        case 0x25: CODE_2A8EBA(); return;
        default: DispatchOverrun("DATA_2A8E08", x);
    }
    // LoadLayer2BG05_ScrewedPanels_Main ($2A95FA; line 93772): backgrounds $05
    // and $1A (which also copies the panels down a screen, $034F + 1).
    Sep(0x10);
    LdaImm(0x3A);
    Sta(0x00);
    LdaImm(0x01);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    LdxImm(0xE0);
    // --- CODE_2A973A inlined (#1) ---
CODE_2A973A_1:;
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A973A_1;
    // --- end of CODE_2A973A ---
    LdaImm(0x02);
    Sta(0x00);
    LdaImm(0x03);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    // --- CODE_2A973A inlined (#2) ---
CODE_2A973A_2:;
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A973A_2;
    // --- end of CODE_2A973A ---
    LdaImm(0x04);
    Sta(0x00);
    LdaImm(0x05);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A974B();
    LdaImm(0x0B);
    Sta(0x00);
    LdaImm(0x0C);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A974B();
    LdaImm(0x20);
    Sta(0x04);
CODE_2A963E:
    LdaImm(0x13);
    CODE_2A8D25();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A963E;
    LdxImm(0x30);
    LdaImm(0x10);
    Sta(0x04);
    LdaImm(0x13);
CODE_2A9650:
    CODE_2A8D25();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A9650;
    // --- CODE_2A96ED inlined (#1) ---
    LdaImm(0x18);
    Sta(0x00);
    LdaImm(0x19);
    Sta(0x01);
    LdaImm(0x1E);
    Sta(0x02);
    LdaImm(0x1B);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdaImm(0x21);
    Sta(0x00);
    LdaImm(0x22);
    Sta(0x01);
    LdaImm(0x26);
    Sta(0x02);
    LdaImm(0x24);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdaImm(0x28);
    Sta(0x00);
    LdaImm(0x29);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    LdaImm(0x38);
    Sta(0x00);
    LdaImm(0x39);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    // --- end of CODE_2A96ED ---
    // --- CODE_2A96AD inlined (#1) ---
CODE_2A96AD_1:;
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A96EC_1;
    CODE_2A8E54();
    LdaImm(0x2A);  // #DATA_2A97BA>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Ldx(0xD8);
    Lda(kDATA_2A9796 + x);
    Sta(0x06);
    Lda(kDATA_2A97A2 + x);
    Sta(0x09);
    Lda(kDATA_2A97AE + x);
    Sta(0x0C);
    Stz(0x04);
    Sep(0x20);
    Lda(kDATA_2A978A + x);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    CODE_2A8FA7();
    Sep(0x10);
    goto CODE_2A96AD_1;
CODE_2A96EC_1:;
    // --- end of CODE_2A96AD ---
    Lda(Ram::Level_Layer2BGFromHeader);
    Cmp(0x1A);
    if (!Z()) goto CODE_2A96AB;
    LdaImm(0x00);
    Xba();
    IncM(0x034F);
    Rep(0x10);
    LdyImm(0x0510);
    LdxImm(0x05C0);
    LdaImm(0xCF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x06C0);
    LdxImm(0x0770);
    LdaImm(0xCF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
    LdxImm(0xE0);
    LdaImm(0x13);
CODE_2A968C:
    Sta(0x7F05E0 + x);
    Sta(0x7F0790 + x);
    Dex();
    if (!Z()) goto CODE_2A968C;
    LdxImm(0x70);
    // --- CODE_2A96ED inlined (#2) ---
    LdaImm(0x18);
    Sta(0x00);
    LdaImm(0x19);
    Sta(0x01);
    LdaImm(0x1E);
    Sta(0x02);
    LdaImm(0x1B);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdaImm(0x21);
    Sta(0x00);
    LdaImm(0x22);
    Sta(0x01);
    LdaImm(0x26);
    Sta(0x02);
    LdaImm(0x24);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdaImm(0x28);
    Sta(0x00);
    LdaImm(0x29);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    LdaImm(0x38);
    Sta(0x00);
    LdaImm(0x39);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    // --- end of CODE_2A96ED ---
    Phb();
    LdaImm(0x2A);  // #DATA_2A97BA>>16
    Pha();
    Plb();
    Rep(0x20);
    IncM(Ram::Level_BGDataPtrLo);
    Sep(0x20);
    // --- CODE_2A96AD inlined (#2) ---
CODE_2A96AD_2:;
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A96EC_2;
    CODE_2A8E54();
    LdaImm(0x2A);  // #DATA_2A97BA>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Ldx(0xD8);
    Lda(kDATA_2A9796 + x);
    Sta(0x06);
    Lda(kDATA_2A97A2 + x);
    Sta(0x09);
    Lda(kDATA_2A97AE + x);
    Sta(0x0C);
    Stz(0x04);
    Sep(0x20);
    Lda(kDATA_2A978A + x);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    CODE_2A8FA7();
    Sep(0x10);
    goto CODE_2A96AD_2;
CODE_2A96EC_2:;
    // --- end of CODE_2A96AD ---
    Plb();
CODE_2A96AB:
    Plb();
}

// CODE_2A8E54 ($2A8E54; line 92793): parses one piece at [$2B]: $04 = the
// first byte's top three bits (nonzero: a fourth byte, into $DA); $00 = the
// column (the first byte's low five bits and the second's high nibble) plus
// $1B0 per row (the second's low nibble); $D8 = the third byte's low nibble, X
// = its high nibble * 2 (the piece type). Advances [$2B] by 3 or 4.
void BGTilemapBuffer::CODE_2A8E54() {
    Pha();
    Rol();
    Rol();
    Rol();
    Rol();
    And(0x07);
    Sta(0x04);
    Pla();
    And(0x1F);
    Xba();
    Iny();
    LdaLongY(0x2B);
    Rep(0x20);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x00);
    Sep(0x20);
    LdaLongY(0x2B);
    And(0x0F);
    if (Z()) goto CODE_2A8E88;
    Sta(0x02);
    Stz(0x03);
    Rep(0x20);
CODE_2A8E7A:
    Lda(0x00);
    Clc();
    Adc(0x01B0);
    Sta(0x00);
    DecM(0x02);
    if (!Z()) goto CODE_2A8E7A;
    Sep(0x20);
CODE_2A8E88:
    Iny();
    LdaLongY(0x2B);
    And(0x0F);
    Sta(0xD8);
    Stz(0xD9);
    LdaLongY(0x2B);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Stz(0xDA);
    Stz(0xDB);
    Lda(0x04);
    if (Z()) goto CODE_2A8EA6;
    Iny();
    LdaLongY(0x2B);
    Sta(0xDA);
CODE_2A8EA6:
    Rep(0x20);
    Lda(0x04);
    And(0x00FF);
    if (Z()) goto CODE_2A8EB1;
    IncM(Ram::Level_BGDataPtrLo);
CODE_2A8EB1:
    IncM(Ram::Level_BGDataPtrLo);
    IncM(Ram::Level_BGDataPtrLo);
    IncM(Ram::Level_BGDataPtrLo);
    Sep(0x20);
}

// CODE_2A8EBA ($2A8EBA; line 92861): backgrounds $01, $21 and $25.
void BGTilemapBuffer::CODE_2A8EBA() {
    Sep(0x10);
    LdyImm(0x00);
    LdxImm(0x70);
CODE_2A8EC0:
    LdaImm(0x15);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A8EC0;
CODE_2A8ECB:
    LdaImm(0x15);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A8ECB;
    Rep(0x10);
    LdxImm(0x0170);
    LdaImm(0x20);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x23);
    CODE_2A8CD9();
    Inx();
    CODE_2A8CD9();
    Inx();
    CODE_2A8CD9();
    Inx();
    CODE_2A8CD9();
    Inx();
    LdaImm(0x21);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x0F);
    CODE_2A8CD9();
    LdxImm(0x0324);
    CODE_2A8CD9();
    Sep(0x10);
CODE_2A8F06:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A8F16;
    CODE_2A8E54();
    DATA_2A8F18();
    goto CODE_2A8F06;
CODE_2A8F16:
    Plb();
}

// DATA_2A8F18 ($2A8F18; line 92914): the `JSR (DATA_2A8F18,x)` table.
void BGTilemapBuffer::DATA_2A8F18() {
    switch (x >> 1) {
        case 0: CODE_2A8F1E(); return;
        case 1: CODE_2A8F58(); return;
        case 2: CODE_2A8F78(); return;
        default: DispatchOverrun("DATA_2A8F18", x);
    }
}

// CODE_2A8F1E ($2A8F1E; line 92919).
void BGTilemapBuffer::CODE_2A8F1E() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x11);
    CODE_2A8CD9();
    LdaImm(0x16);
    CODE_2A8CEE();
    Lda(0xD8);
    if (Z()) goto CODE_2A8F4A;
CODE_2A8F30:
    Inx();
    LdaImm(0x19);
    CODE_2A8CD9();
    LdaImm(0x1C);
    CODE_2A8CEE();
    Inx();
    LdaImm(0x1A);
    CODE_2A8CD9();
    LdaImm(0x1D);
    CODE_2A8CEE();
    DecM(0xD8);
    if (!Z()) goto CODE_2A8F30;
CODE_2A8F4A:
    Inx();
    LdaImm(0x12);
    CODE_2A8CD9();
    LdaImm(0x17);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2A8F58 ($2A8F58; line 92950).
void BGTilemapBuffer::CODE_2A8F58() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x25);
    CODE_2A8CD9();
    Lda(0xD8);
    if (Z()) goto CODE_2A8F6F;
CODE_2A8F65:
    Inx();
    LdaImm(0x26);
    CODE_2A8CD9();
    DecM(0xD8);
    if (!Z()) goto CODE_2A8F65;
CODE_2A8F6F:
    Inx();
    LdaImm(0x27);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2A8F78 ($2A8F78; line 92970): a pattern piece:
// DATA_2A8FE5/DATA_2A8FF3/DATA_2A9001/DATA_2A900F by $D8 give the tile run,
// the row steps and the run lengths.
void BGTilemapBuffer::CODE_2A8F78() {
    LdaImm(0x2A);  // #DATA_2A900F>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Ldx(0xD8);
    Lda(kDATA_2A8FF3 + x);
    Sta(0x06);
    Lda(kDATA_2A9001 + x);
    Sta(0x09);
    Lda(kDATA_2A900F + x);
    Sta(0x0C);
    Sep(0x20);
    Lda(kDATA_2A8FE5 + x);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    Stz(0x04);
    Stz(0x05);
    CODE_2A8FA7();
}

// CODE_2A8FA7 ($2A8FA7; line 92992).
void BGTilemapBuffer::CODE_2A8FA7() {
CODE_2A8FA7:
    LdaLongY(0x06);
    CODE_2A8CD9();
    Iny();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A8FBD;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2A8FBD:
    DecM(0x02);
    if (!Z()) goto CODE_2A8FA7;
    DecM(0x0F);
    if (Z()) goto CODE_2A8FE2;
    Phy();
    Rep(0x20);
    Lda(0x04);
    Asl();
    Tay();
    Lda(0x00);
    Clc();
    AdcM(Long(0x09) + y);
    Sta(0x00);
    Sep(0x20);
    IncM(0x04);
    Ldy(0x04);
    LdaLongY(0x0C);
    Sta(0x02);
    Ldx(0x00);
    Ply();
    goto CODE_2A8FA7;
CODE_2A8FE2:
    Sep(0x10);
}

// CODE_2A9144 ($2A9144; line 93153): backgrounds $02 and $23: clouds, as in
// the airship levels ($23 sets $02D9).
void BGTilemapBuffer::CODE_2A9144() {
    Sep(0x10);
    Stz(0x02D9);
    Lda(0x0350);
    Cmp(0x23);
    if (!Z()) goto CODE_2A9155;
    LdaImm(0x01);
    Sta(0x02D9);
CODE_2A9155:
    LdxImm(0xA0);
    LdaImm(0x40);
    Sta(0x00);
    LdaImm(0x06);
CODE_2A915D:
    CODE_2A8D03();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_2A915D;
    LdaImm(0x0C);
    Sta(0x02);
    LdaImm(0x0D);
    Sta(0x03);
    LdaImm(0x02);
    Sta(0x01);
CODE_2A9171:
    LdaImm(0x08);
    Sta(0x00);
CODE_2A9175:
    Lda(0x02);
    CODE_2A8D03();
    Inx();
    Lda(0x03);
    CODE_2A8D03();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_2A9175;
    IncM(0x02);
    IncM(0x02);
    IncM(0x03);
    IncM(0x03);
    DecM(0x01);
    if (!Z()) goto CODE_2A9171;
    LdaImm(0x04);
    Sta(0x01);
CODE_2A9195:
    LdaImm(0x08);
    Sta(0x00);
CODE_2A9199:
    LdaImm(0x10);
    CODE_2A8D25();
    Inx();
    LdaImm(0x10);
    CODE_2A8D25();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_2A9199;
    DecM(0x01);
    if (!Z()) goto CODE_2A9195;
CODE_2A91AD:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A91BD;
    CODE_2A8E54();
    DATA_2A91BF();
    goto CODE_2A91AD;
CODE_2A91BD:
    Plb();
}

// DATA_2A91BF ($2A91BF; line 93224): the `JSR (DATA_2A91BF,x)` table.
void BGTilemapBuffer::DATA_2A91BF() {
    switch (x >> 1) {
        case 0: CODE_2A91C3(); return;
        case 1: CODE_2A9221(); return;
        default: DispatchOverrun("DATA_2A91BF", x);
    }
}

// CODE_2A91C3 ($2A91C3; line 93228).
void BGTilemapBuffer::CODE_2A91C3() {
    Lda(0x0350);
    Cmp(0x23);
    if (Z()) goto CODE_2A9216;
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x08);
    Sta(0x02);
    Stz(0x03);
    LdaImm(0x11);
    Sta(0x04);
CODE_2A91D8:
    Ldy(0xD8);
CODE_2A91DA:
    Lda(0x04);
    CODE_2A8CD9();
    IncM(0x04);
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A91F1;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2A91F1:
    Dey();
    if (!Z()) goto CODE_2A91DA;
    Ldy(0x02);
    Rep(0x20);
    Lda(0x00);
    Clc();
    AdcM(kDATA_2A9217 + y);
    Sta(0x00);
    Tax();
    Sep(0x20);
    DecM(0x02);
    DecM(0x02);
    if (!N()) goto CODE_2A91D8;
    LdaImm(0x17);
    CODE_2A8CD9();
    LdaImm(0x18);
    Inx();
    CODE_2A8CD9();
    Sep(0x10);
CODE_2A9216:
    return;
}

// CODE_2A9221 ($2A9221; line 93282).
void BGTilemapBuffer::CODE_2A9221() {
    LdaImm(0x2A);  // #DATA_2A927A>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Ldx(0xD8);
    Lda(kDATA_2A925C + x);
    Sta(0x06);
    Lda(kDATA_2A9266 + x);
    Sta(0x09);
    Lda(kDATA_2A9270 + x);
    Sta(0x0C);
    Stz(0x04);
    Sep(0x20);
    Lda(kDATA_2A9252 + x);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    CODE_2A8FA7();
}

// CODE_2A9342 ($2A9342; line 93380): backgrounds $03 and $24: the airship
// interior.
void BGTilemapBuffer::CODE_2A9342() {
    Sep(0x10);
    LdxImm(0x00);
CODE_2A9346:
    LdaImm(0x02);
    Sta(0x7F0000 + x);
    Inx();
    Cpx(0x30);
    if (!Z()) goto CODE_2A9346;
CODE_2A9351:
    LdaImm(0x04);
    Sta(0x7F0000 + x);
    Inx();
    LdaImm(0x07);
    Sta(0x7F0000 + x);
    Inx();
    Cpx(0x40);
    if (!Z()) goto CODE_2A9351;
    LdxImm(0x50);
    LdaImm(0x90);
    Sta(0x00);
    LdaImm(0x10);
CODE_2A936B:
    Sta(0x7F0000 + x);
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_2A936B;
CODE_2A9374:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9384;
    CODE_2A8E54();
    DATA_2A9386();
    goto CODE_2A9374;
CODE_2A9384:
    Plb();
}

// DATA_2A9386 ($2A9386; line 93420): the `JSR (DATA_2A9386,x)` table.
void BGTilemapBuffer::DATA_2A9386() {
    switch (x >> 1) {
        case 0: CODE_2A9392(); return;
        case 1: CODE_2A93D7(); return;
        case 2: CODE_2A93FD(); return;
        case 3: CODE_2A9453(); return;
        case 4: CODE_2A9465(); return;
        case 5: CODE_2A9480(); return;
        default: DispatchOverrun("DATA_2A9386", x);
    }
}

// CODE_2A9392 ($2A9392; line 93428).
void BGTilemapBuffer::CODE_2A9392() {
    Rep(0x10);
    Ldx(0x00);
CODE_2A9396:
    LdaImm(0x01);
    Sta(0x7F0000 + x);
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    Lda(0x7F0000 + x);
    Cmp(0x07);
    if (Z()) goto CODE_2A93C6;
    LdaImm(0x03);
    Sta(0x7F0000 + x);
CODE_2A93B4:
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    DecM(0xD8);
    DecM(0xD8);
    if (!N()) goto CODE_2A9396;
    goto CODE_2A93D4;
CODE_2A93C6:
    LdaImm(0x05);
    Sta(0x7F0000 + x);
    LdaImm(0x06);
    Sta(0x7F0001 + x);
    goto CODE_2A93B4;
CODE_2A93D4:
    Sep(0x10);
}

// CODE_2A93D7 ($2A93D7; line 93468).
void BGTilemapBuffer::CODE_2A93D7() {
    LdyImm(0x00);
    Ldx(0x00);
CODE_2A93DB:
    Lda(0x7F0000 + x);
    if (!Z()) goto CODE_2A93E9;
    Lda(kDATA_2A93EF + y);
    Sta(0x7F0000 + x);
    Iny();
CODE_2A93E9:
    Inx();
    DecM(0xD8);
    if (!N()) goto CODE_2A93DB;
}

// CODE_2A93FD ($2A93FD; line 93487).
void BGTilemapBuffer::CODE_2A93FD() {
    LdyImm(0x00);
    Ldx(0x00);
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x24);
    if (Z()) goto CODE_2A9425;
CODE_2A9408:
    Lda(kDATA_2A9441 + y);
    Sta(0x7F0000 + x);
    Lda(kDATA_2A9444 + y);
    Sta(0x7F0010 + x);
    Lda(kDATA_2A9447 + y);
    Sta(0x7F0020 + x);
    Inx();
    Iny();
    DecM(0xD8);
    if (!N()) goto CODE_2A9408;
    goto CODE_2A9440;
CODE_2A9425:
    Lda(kDATA_2A944A + y);
    Sta(0x7F0000 + x);
    Lda(kDATA_2A944D + y);
    Sta(0x7F0010 + x);
    Lda(kDATA_2A9450 + y);
    Sta(0x7F0020 + x);
    Inx();
    Iny();
    DecM(0xD8);
    if (!N()) goto CODE_2A9425;
CODE_2A9440:
    return;
}

// CODE_2A9453 ($2A9453; line 93538).
void BGTilemapBuffer::CODE_2A9453() {
    Ldx(0x00);
CODE_2A9455:
    LdaImm(0x11);
    Sta(0x7F0000 + x);
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    DecM(0xD8);
    if (!N()) goto CODE_2A9455;
}

// CODE_2A9465 ($2A9465; line 93551).
void BGTilemapBuffer::CODE_2A9465() {
    Ldx(0x00);
    Lda(0x7F0000 + x);
    Cmp(0x11);
    if (Z()) goto CODE_2A9473;
    LdaImm(0x1B);
    goto CODE_2A9475;
CODE_2A9473:
    LdaImm(0x1D);
CODE_2A9475:
    Sta(0x7F0000 + x);
    LdaImm(0x1C);
    Sta(0x7F0001 + x);
}

// CODE_2A9480 ($2A9480; line 93567).
void BGTilemapBuffer::CODE_2A9480() {
    Ldx(0x00);
    Ldy(0xD8);
    Lda(kDATA_2A948C + y);
    Sta(0x7F0000 + x);
}

// CODE_2A948E ($2A948E; line 93579): background $04 (level 1-5's).
void BGTilemapBuffer::CODE_2A948E() {
    Sep(0x10);
    LdxImm(0x60);
    LdaImm(0x3D);
CODE_2A9494:
    CODE_2A8D03();
    Inx();
    Cpx(0x70);
    if (!Z()) goto CODE_2A9494;
    LdaImm(0x01);
CODE_2A949E:
    CODE_2A8D03();
    Inx();
    Cpx(0x80);
    if (!Z()) goto CODE_2A949E;
    LdaImm(0x02);
    Sta(0x00);
    LdaImm(0x03);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x02);
    LdaImm(0x04);
    Sta(0x03);
CODE_2A94B6:
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    DecM(0x02);
    if (!Z()) goto CODE_2A94B6;
    LdaImm(0x08);
    Sta(0x02);
    IncM(0x00);
    IncM(0x00);
    IncM(0x01);
    IncM(0x01);
    DecM(0x03);
    if (!Z()) goto CODE_2A94B6;
    LdaImm(0x10);
    Sta(0x02);
    LdaImm(0x0A);
CODE_2A94DC:
    CODE_2A8D03();
    Inx();
    DecM(0x02);
    if (!Z()) goto CODE_2A94DC;
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x0B);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    CODE_2A95B9();
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x0F);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    CODE_2A95B9();
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x13);
    Sta(0x00);
    LdaImm(0x14);
    Sta(0x01);
    LdaImm(0x19);
    Sta(0x02);
    LdaImm(0x1A);
    Sta(0x03);
    CODE_2A95B9();
    LdxImm(0x70);
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x2D);
    Sta(0x00);
    LdaImm(0x2E);
    Sta(0x01);
    LdaImm(0x33);
    Sta(0x02);
    LdaImm(0x34);
    Sta(0x03);
    CODE_2A975C();
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x35);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    CODE_2A975C();
    LdaImm(0x04);
    Sta(0x04);
    LdaImm(0x39);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    CODE_2A975C();
CODE_2A9564:
    LdaImm(0x0A);
    CODE_2A8D25();
    Inx();
    Cpx(0xB0);
    if (!Z()) goto CODE_2A9564;
CODE_2A956E:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A95B7;
    CODE_2A8E54();
CODE_2A9579:
    Stz(0x02);
CODE_2A957B:
    Rep(0x20);
    Lda(0x00);
    Sta(0x04);
    Sep(0x20);
    LdaImm(0x09);
    Sta(0x03);
CODE_2A9587:
    Ldx(0x02);
    Lda(kDATA_2A95D6 + x);
    Rep(0x10);
    Ldx(0x04);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x04);
    Clc();
    Adc(0x0010);
    Sta(0x04);
    Sep(0x30);
    IncM(0x02);
    DecM(0x03);
    if (!Z()) goto CODE_2A9587;
    IncM(0x00);
    Lda(0x02);
    Cmp(0x24);
    if (!Z()) goto CODE_2A957B;
    Lda(0xD8);
    if (Z()) goto CODE_2A95B5;
    DecM(0xD8);
    goto CODE_2A9579;
CODE_2A95B5:
    goto CODE_2A956E;
CODE_2A95B7:
    Plb();
}

// CODE_2A95B9 ($2A95B9; line 93746).
void BGTilemapBuffer::CODE_2A95B9() {
CODE_2A95B9:
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    Lda(0x02);
    CODE_2A8D03();
    Inx();
    Lda(0x03);
    CODE_2A8D03();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A95B9;
}

// CODE_2A974B ($2A974B; line 93957).
void BGTilemapBuffer::CODE_2A974B() {
CODE_2A974B:
    Lda(0x00);
    CODE_2A8D25();
    Inx();
    Lda(0x01);
    CODE_2A8D25();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A974B;
}

// CODE_2A975C ($2A975C; line 93970).
void BGTilemapBuffer::CODE_2A975C() {
CODE_2A975C:
    Lda(0x00);
    CODE_2A8D25();
    Inx();
    Lda(0x01);
    CODE_2A8D25();
    Inx();
    Lda(0x02);
    CODE_2A8D25();
    Inx();
    Lda(0x03);
    CODE_2A8D25();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A975C;
}

// CODE_2A9779 ($2A9779; line 93989).
void BGTilemapBuffer::CODE_2A9779() {
CODE_2A9779:
    Lda(0x00);
    CODE_2A8D25();
    Inx();
    Lda(0x01);
    CODE_2A8D25();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_2A9779;
}

// CODE_2A98B5 ($2A98B5; line 94105): background $06.
void BGTilemapBuffer::CODE_2A98B5() {
    Sep(0x10);
    LdxImm(0x10);
    LdaImm(0x01);
    Sta(0x00);
    CODE_2A9924();
    LdxImm(0xA0);
    LdaImm(0x14);
    Sta(0x00);
    CODE_2A9924();
CODE_2A98C9:
    Inx();
    LdaImm(0x18);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A98C9;
CODE_2A98D5:
    LdaImm(0x1C);
    CODE_2A8D03();
    Inx();
    LdaImm(0x1D);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A98D5;
    LdaImm(0x21);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x22);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x29);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x2A);
    Sta(0x00);
CODE_2A98FF:
    CODE_2A9930();
    Cpx(0xB0);
    if (!Z()) goto CODE_2A98FF;
CODE_2A9906:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9916;
    CODE_2A8E54();
    DATA_2A9918();
    goto CODE_2A9906;
CODE_2A9916:
    Plb();
}

// DATA_2A9918 ($2A9918; line 94161): the `JSR (DATA_2A9918,x)` table.
void BGTilemapBuffer::DATA_2A9918() {
    switch (x >> 1) {
        case 0: CODE_2A994C(); return;
        case 1: CODE_2A9988(); return;
        case 2: CODE_2A99BB(); return;
        case 3: CODE_2A99F7(); return;
        case 4: CODE_2A9A23(); return;
        case 5: CODE_2A9A3E(); return;
        default: DispatchOverrun("DATA_2A9918", x);
    }
}

// CODE_2A9924 ($2A9924; line 94171).
void BGTilemapBuffer::CODE_2A9924() {
CODE_2A9924:
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A9924;
}

// CODE_2A9930 ($2A9930; line 94182).
void BGTilemapBuffer::CODE_2A9930() {
CODE_2A9930:
    Lda(0x00);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A9930;
}

// CODE_2A994C ($2A994C; line 94197).
void BGTilemapBuffer::CODE_2A994C() {
    Rep(0x10);
CODE_2A994E:
    Ldx(0x00);
    Lda(0x7F0000 + x);
    Cmp(0x14);
    if (Z()) goto CODE_2A996B;
    LdaImm(0x02);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2A994E;
CODE_2A996B:
    LdaImm(0x17);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    LdaImm(0x1B);
    CODE_2A8CD9();
    LdaImm(0x20);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2A9988 ($2A9988; line 94232).
void BGTilemapBuffer::CODE_2A9988() {
    Rep(0x10);
    LdyImm(0x0000);
CODE_2A998D:
    Ldx(0x00);
CODE_2A998F:
    Lda(kDATA_2A99B1 + y);
    CODE_2A8CD9();
    Iny();
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    Cpy(0x000A);
    if (Z()) goto CODE_2A99AE;
    Cpy(0x0005);
    if (!Z()) goto CODE_2A998F;
    IncM(0x00);
    goto CODE_2A998D;
CODE_2A99AE:
    Sep(0x10);
}

// CODE_2A99BB ($2A99BB; line 94264).
void BGTilemapBuffer::CODE_2A99BB() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x05);
    CODE_2A99E9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Tax();
    Sep(0x20);
    LdaImm(0x0A);
    CODE_2A99E9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0011);
    Tax();
    Sep(0x20);
    LdaImm(0x0F);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2A99E9 ($2A99E9; line 94289).
void BGTilemapBuffer::CODE_2A99E9() {
    CODE_2A8CD9();
    Inx();
    Ina();
    CODE_2A8CD9();
    Inx();
    Ina();
    CODE_2A8CD9();
}

// CODE_2A99F7 ($2A99F7; line 94301).
void BGTilemapBuffer::CODE_2A99F7() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x15);
    CODE_2A9A0D();
    LdaImm(0x19);
    CODE_2A9A0D();
    LdaImm(0x1E);
    CODE_2A9A0D();
    Sep(0x10);
}

// CODE_2A9A0D ($2A9A0D; line 94313).
void BGTilemapBuffer::CODE_2A9A0D() {
    CODE_2A8CD9();
    Inx();
    Ina();
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Tax();
    Sep(0x20);
}

// CODE_2A9A23 ($2A9A23; line 94329).
void BGTilemapBuffer::CODE_2A9A23() {
    Rep(0x10);
    Ldx(0x00);
    LdyImm(0x0000);
CODE_2A9A2A:
    Lda(kDATA_2A9A39 + y);
    CODE_2A8CD9();
    Inx();
    Iny();
    Cpy(0x0005);
    if (!Z()) goto CODE_2A9A2A;
    CODE_2A9A4D(); return;
}

// CODE_2A9A3E ($2A9A3E; line 94345).
void BGTilemapBuffer::CODE_2A9A3E() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x23);
CODE_2A9A44:
    CODE_2A8CD9();
    Inx();
    Ina();
    Cmp(0x28);
    if (!Z()) goto CODE_2A9A44;
    CODE_2A9A4D();
}

// CODE_2A9A4D ($2A9A4D; line 94355).
void BGTilemapBuffer::CODE_2A9A4D() {
    LdyImm(0x0000);
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0011);
    Tax();
    Sep(0x20);
CODE_2A9A5B:
    Lda(kDATA_2A9AAE + y);
    CODE_2A8CD9();
    Lda(kDATA_2A9AB1 + y);
    CODE_2A8CEE();
    Inx();
    Iny();
    Cpy(0x0003);
    if (!Z()) goto CODE_2A9A5B;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0032);
    Tax();
    Sep(0x20);
CODE_2A9A79:
    Lda(0x7F0000 + x);
    Cmp(0x2A);
    if (!Z()) goto CODE_2A9A92;
    LdaImm(0x30);
    CODE_2A8CD9();
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    goto CODE_2A9A79;
CODE_2A9A92:
    Rep(0x20);
    Txa();
    Sec();
    Sbc(0x0011);
    Tax();
    Sep(0x20);
    LdaImm(0x31);
    CODE_2A8CD9();
    Ina();
    Inx();
    CODE_2A8CD9();
    Ina();
    Inx();
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2A9AB4 ($2A9AB4; line 94418): background $07: the castle's exterior
// walls.
void BGTilemapBuffer::CODE_2A9AB4() {
    Sep(0x10);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x07);
    if (Z()) goto CODE_2A9AC2;
    LdaImm(0x01);
    Sta(0x02D9);
CODE_2A9AC2:
    LdxImm(0x10);
    LdaImm(0x01);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x05);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x09);
    Sta(0x00);
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
    LdaImm(0x11);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x19);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x22);
    Sta(0x00);
    CODE_2A9930();
CODE_2A9AF4:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9B04;
    CODE_2A8E54();
    DATA_2A9B06();
    goto CODE_2A9AF4;
CODE_2A9B04:
    Plb();
}

// DATA_2A9B06 ($2A9B06; line 94460): the `JSR (DATA_2A9B06,x)` table.
void BGTilemapBuffer::DATA_2A9B06() {
    switch (x >> 1) {
        case 0: CODE_2A9B0C(); return;
        case 1: CODE_2A9B6A(); return;
        case 2: CODE_2A9B86(); return;
        default: DispatchOverrun("DATA_2A9B06", x);
    }
}

// CODE_2A9B0C ($2A9B0C; line 94465).
void BGTilemapBuffer::CODE_2A9B0C() {
    Ldx(0x00);
    Stx(0x01);
    LdaImm(0x03);
    Sta(0xD8);
    LdaImm(0x02);
    CODE_2A9B58();
    LdaImm(0x03);
    Sta(0xD8);
    LdaImm(0x06);
    CODE_2A9B58();
    LdaImm(0x03);
    Sta(0xD8);
    LdaImm(0x0A);
    CODE_2A9B58();
    Stz(0xD8);
CODE_2A9B2D:
    LdaImm(0x0D);
    CODE_2A8D25();
    Inx();
    LdaImm(0x0B);
    CODE_2A8D25();
    Inx();
    LdaImm(0x0E);
    CODE_2A8D25();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Tax();
    Lda(0xD8);
    if (!Z()) goto CODE_2A9B4E;
    IncM(0xD8);
    goto CODE_2A9B2D;
CODE_2A9B4E:
    LdaImm(0x03);
    Sta(0xD8);
    LdaImm(0x12);
    CODE_2A9B58();
}

// CODE_2A9B58 ($2A9B58; line 94507).
void BGTilemapBuffer::CODE_2A9B58() {
CODE_2A9B58:
    CODE_2A8D25();
    Ina();
    Inx();
    DecM(0xD8);
    if (!Z()) goto CODE_2A9B58;
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Tax();
}

// CODE_2A9B6A ($2A9B6A; line 94520).
void BGTilemapBuffer::CODE_2A9B6A() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x18);
    CODE_2A8CD9();
    LdaImm(0x21);
    CODE_2A8CEE();
    Inx();
    LdaImm(0x18);
    CODE_2A8CD9();
    LdaImm(0x21);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2A9B86 ($2A9B86; line 94535).
void BGTilemapBuffer::CODE_2A9B86() {
    Rep(0x10);
    LdyImm(0x0000);
CODE_2A9B8B:
    Ldx(0x00);
CODE_2A9B8D:
    Lda(kDATA_2A9BAA + y);
    CODE_2A8CD9();
    Iny();
    Inx();
    Txa();
    And(0x0F);
    Cmp(0x09);
    if (!Z()) goto CODE_2A9B8D;
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Cmp(0x40);
    if (!Z()) goto CODE_2A9B8B;
    Sep(0x10);
}

// CODE_2A9BC5 ($2A9BC5; line 94566): background $08.
void BGTilemapBuffer::CODE_2A9BC5() {
    Sep(0x10);
    LdxImm(0xC0);
    LdaImm(0x30);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x01);
    Sta(0x00);
CODE_2A9BD4:
    CODE_2A9924();
    IncM(0x00);
    Lda(0x00);
    And(0x03);
    if (!Z()) goto CODE_2A9BD4;
    CODE_2A9930();
    CODE_2A9930();
    LdxImm(0x70);
    LdaImm(0x2F);
    Sta(0x00);
    CODE_2A9930();
CODE_2A9BEE:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9BFE;
    CODE_2A8E54();
    DATA_2A9C00();
    goto CODE_2A9BEE;
CODE_2A9BFE:
    Plb();
}

// DATA_2A9C00 ($2A9C00; line 94599): the `JSR (DATA_2A9C00,x)` table.
void BGTilemapBuffer::DATA_2A9C00() {
    switch (x >> 1) {
        case 0: CODE_2A9C06(); return;
        case 1: CODE_2A9C14(); return;
        case 2: CODE_2A9C22(); return;
        default: DispatchOverrun("DATA_2A9C00", x);
    }
}

// CODE_2A9C06 ($2A9C06; line 94604).
void BGTilemapBuffer::CODE_2A9C06() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2A9C59));
    Sta(0x02);
    LdaImm(0x0007);
    Sta(0x05);
    CODE_2A9C2E(); return;
}

// CODE_2A9C14 ($2A9C14; line 94612).
void BGTilemapBuffer::CODE_2A9C14() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2A9C75));
    Sta(0x02);
    LdaImm(0x0005);
    Sta(0x05);
    CODE_2A9C2E(); return;
}

// CODE_2A9C22 ($2A9C22; line 94620).
void BGTilemapBuffer::CODE_2A9C22() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2A9C89));
    Sta(0x02);
    LdaImm(0x0005);
    Sta(0x05);
    CODE_2A9C2E();
}

// CODE_2A9C2E ($2A9C2E; line 94626).
void BGTilemapBuffer::CODE_2A9C2E() {
    Sep(0x20);
CODE_2A9C30:
    LdaImm(0x04);
    Sta(0x04);
    Ldx(0x00);
CODE_2A9C36:
    Lda(Ind(0x02));
    CODE_2A8CD9();
    Inx();
    Rep(0x20);
    IncM(0x02);
    Sep(0x20);
    DecM(0x04);
    if (!Z()) goto CODE_2A9C36;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    DecM(0x05);
    if (!Z()) goto CODE_2A9C30;
    Sep(0x10);
}

// CODE_2A9C9D ($2A9C9D; line 94670): background $09.
void BGTilemapBuffer::CODE_2A9C9D() {
    Sep(0x10);
CODE_2A9C9F:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9CAF;
    CODE_2A8E54();
    DATA_2A9CC3();
    goto CODE_2A9C9F;
CODE_2A9CAF:
    LdaImm(0x00);
    Xba();
    Rep(0x10);
    LdyImm(0x0100);
    LdxImm(0x01B0);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
    Plb();
}

// DATA_2A9CC3 ($2A9CC3; line 94693): the `JSR (DATA_2A9CC3,x)` table.
void BGTilemapBuffer::DATA_2A9CC3() {
    switch (x >> 1) {
        case 0: CODE_2A9CCF(); return;
        case 1: CODE_2A9D61(); return;
        case 2: CODE_2A9DC0(); return;
        case 3: CODE_2A9E6B(); return;
        case 4: CODE_2A9ED2(); return;
        case 5: CODE_2A9EE8(); return;
        default: DispatchOverrun("DATA_2A9CC3", x);
    }
}

// CODE_2A9CCF ($2A9CCF; line 94701).
void BGTilemapBuffer::CODE_2A9CCF() {
    Rep(0x30);
    Lda(0xDA);
    Asl();
    Tay();
    Lda(kDATA_2A9CE0 + y);
    Sta(0x02);
    Sep(0x20);
    CODE_2A9D3A();
}

// CODE_2A9D3A ($2A9D3A; line 94739).
void BGTilemapBuffer::CODE_2A9D3A() {
CODE_2A9D3A:
    Ldx(0x00);
    LdyImm(0x0000);
CODE_2A9D3F:
    LdaIndY(0x02);
    CODE_2A8CD9();
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    Iny();
    Cpy(0x0010);
    if (!Z()) goto CODE_2A9D3F;
    Lda(0xD8);
    if (Z()) goto CODE_2A9D5E;
    DecM(0xD8);
    IncM(0x00);
    goto CODE_2A9D3A;
CODE_2A9D5E:
    Sep(0x10);
}

// CODE_2A9D61 ($2A9D61; line 94764).
void BGTilemapBuffer::CODE_2A9D61() {
    Rep(0x30);
    Lda(0xDA);
    Asl();
    Tax();
    Lda(kDATA_2A9D74 + x);
    Sta(0x02);
    Sep(0x20);
    Ldx(0x00);
    CODE_2A9DA6();
}

// CODE_2A9DA6 ($2A9DA6; line 94802).
void BGTilemapBuffer::CODE_2A9DA6() {
CODE_2A9DA6:
    Lda(0x7F0000 + x);
    if (!Z()) goto CODE_2A9DB7;
    Lda(Ind(0x02));
    CODE_2A8CD9();
    Rep(0x20);
    IncM(0x02);
    Sep(0x20);
CODE_2A9DB7:
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2A9DA6;
    Sep(0x10);
}

// CODE_2A9DC0 ($2A9DC0; line 94818).
void BGTilemapBuffer::CODE_2A9DC0() {
    Rep(0x30);
    Lda(0xDA);
    Asl();
    Tax();
    Lda(kDATA_2A9DE3 + x);
    Sta(0x02);
    Sep(0x20);
    CODE_2A9D3A();
    Rep(0x30);
    Tya();
    And(0x00FF);
    Clc();
    AdcM(0x02);
    Sta(0x02);
    IncM(0x00);
    Sep(0x20);
    CODE_2A9D3A();
}

// CODE_2A9E6B ($2A9E6B; line 94868).
void BGTilemapBuffer::CODE_2A9E6B() {
    Rep(0x30);
    Lda(0xDA);
    Asl();
    Tax();
    Lda(kDATA_2A9E8C + x);
    Sta(0x02);
    Sep(0x20);
    Ldx(0x00);
    CODE_2A9DA6();
    Rep(0x30);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    CODE_2A9DA6();
}

// CODE_2A9ED2 ($2A9ED2; line 94909).
void BGTilemapBuffer::CODE_2A9ED2() {
    Rep(0x10);
    Ldx(0x00);
    Ldy(0xDA);
    Lda(kDATA_2A9EE1 + y);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2A9EE8 ($2A9EE8; line 94921).
void BGTilemapBuffer::CODE_2A9EE8() {
    Rep(0x30);
    Lda(0xDA);
    Asl();
    Tax();
    Lda(kDATA_2A9F1B + x);
    Sta(0x02);
    Sep(0x20);
    LdyImm(0x0002);
    Lda(Ind(0x02));
    Ldx(0x00);
    CODE_2A8CD9();
    LdaIndY(0x02);
    CODE_2A8CEE();
    Rep(0x20);
    IncM(0x02);
    IncM(0x00);
    Sep(0x20);
    Lda(Ind(0x02));
    Ldx(0x00);
    CODE_2A8CD9();
    LdaIndY(0x02);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2A9F2D ($2A9F2D; line 94963): background $0A (level 1-2's).
void BGTilemapBuffer::CODE_2A9F2D() {
    Sep(0x10);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x01);
    if (!Z()) goto CODE_2A9F3B;
    LdaImm(0x18);
    Sta(Ram::Level_Layer2BGPaletteFromHeader);
CODE_2A9F3B:
    LdxImm(0xD0);
    LdaImm(0x23);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x24);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x01);
    Sta(0x00);
    CODE_2A9924();
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
CODE_2A9F5B:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2A9F6B;
    CODE_2A8E54();
    DATA_2A9F6D();
    goto CODE_2A9F5B;
CODE_2A9F6B:
    Plb();
}

// DATA_2A9F6D ($2A9F6D; line 94997): the `JSR (DATA_2A9F6D,x)` table.
void BGTilemapBuffer::DATA_2A9F6D() {
    switch (x >> 1) {
        case 0: CODE_2A9F7D(); return;
        case 1: CODE_2A9F84(); return;
        case 2: CODE_2A9F8B(); return;
        case 3: CODE_2A9F92(); return;
        case 4: CODE_2A9F99(); return;
        case 5: CODE_2A9FA0(); return;
        case 6: CODE_2A9FA7(); return;
        case 7: CODE_2AA066(); return;
        default: DispatchOverrun("DATA_2A9F6D", x);
    }
}

// CODE_2A9F7D ($2A9F7D; line 95009).
void BGTilemapBuffer::CODE_2A9F7D() {
    Rep(0x10);
    LdyImm(0x0000);
    CODE_2A9FAC(); return;
}

// CODE_2A9F84 ($2A9F84; line 95014).
void BGTilemapBuffer::CODE_2A9F84() {
    Rep(0x10);
    LdyImm(0x0008);
    CODE_2A9FAC(); return;
}

// CODE_2A9F8B ($2A9F8B; line 95019).
void BGTilemapBuffer::CODE_2A9F8B() {
    Rep(0x10);
    LdyImm(0x0010);
    CODE_2A9FAC(); return;
}

// CODE_2A9F92 ($2A9F92; line 95024).
void BGTilemapBuffer::CODE_2A9F92() {
    Rep(0x10);
    LdyImm(0x0018);
    CODE_2A9FAC(); return;
}

// CODE_2A9F99 ($2A9F99; line 95029).
void BGTilemapBuffer::CODE_2A9F99() {
    Rep(0x10);
    LdyImm(0x0020);
    CODE_2A9FAC(); return;
}

// CODE_2A9FA0 ($2A9FA0; line 95034).
void BGTilemapBuffer::CODE_2A9FA0() {
    Rep(0x10);
    LdyImm(0x0028);
    CODE_2A9FAC(); return;
}

// CODE_2A9FA7 ($2A9FA7; line 95039).
void BGTilemapBuffer::CODE_2A9FA7() {
    Rep(0x10);
    LdyImm(0x0030);
    CODE_2A9FAC();
}

// CODE_2A9FAC ($2A9FAC; line 95042).
void BGTilemapBuffer::CODE_2A9FAC() {
    LdaImm(0x01);
    Sta(0x02);
CODE_2A9FB0:
    Ldx(0x00);
    LdaImm(0x04);
    Sta(0x04);
CODE_2A9FB6:
    Lda(kDATA_2AA026 + y);
    CODE_2A8CD9();
    Inx();
    CODE_2AA009();
    Iny();
    DecM(0x04);
    if (!Z()) goto CODE_2A9FB6;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    DecM(0x02);
    if (Z()) goto CODE_2A9FB0;
    LdyImm(0x0000);
CODE_2A9FD8:
    LdaImm(0x04);
    Sta(0x04);
    Ldx(0x00);
CODE_2A9FDE:
    Lda(kDATA_2AA05E + y);
    CODE_2A8CD9();
    Inx();
    CODE_2AA009();
    Iny();
    Rep(0x20);
    Tya();
    And(0x0007);
    Tay();
    Sep(0x20);
    DecM(0x04);
    if (!Z()) goto CODE_2A9FDE;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    DecM(0xD8);
    if (!Z()) goto CODE_2A9FD8;
    Sep(0x10);
}

// CODE_2AA009 ($2AA009; line 95094).
void BGTilemapBuffer::CODE_2AA009() {
    Rep(0x20);
    Txa();
    And(0x000F);
    if (!Z()) goto CODE_2AA023;
    Lda(0xDA);
    if (!Z()) goto CODE_2AA01D;
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    goto CODE_2AA023;
CODE_2AA01D:
    Txa();
    Sec();
    Sbc(0x01C0);
    Tax();
CODE_2AA023:
    Sep(0x20);
}

// CODE_2AA066 ($2AA066; line 95130).
void BGTilemapBuffer::CODE_2AA066() {
    Rep(0x10);
    LdyImm(0x0000);
CODE_2AA06B:
    Ldx(0x00);
    LdaImm(0x04);
    Sta(0x02);
CODE_2AA071:
    Lda(0x7F0000 + x);
    Cmp(0x01);
    if (!Z()) goto CODE_2AA07F;
    Lda(kDATA_2AA09B + y);
    CODE_2A8CD9();
CODE_2AA07F:
    Inx();
    Iny();
    Cpy(0x000C);
    if (C()) goto CODE_2AA098;
    DecM(0x02);
    if (!Z()) goto CODE_2AA071;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2AA06B;
CODE_2AA098:
    Sep(0x10);
}

// CODE_2AA0A7 ($2AA0A7; line 95170): backgrounds $0B and $15.
void BGTilemapBuffer::CODE_2AA0A7() {
    Sep(0x10);
    LdxImm(0x00);
    LdaImm(0x02);
    Sta(0x00);
    LdaImm(0x03);
    Sta(0x01);
    Stz(0x02);
    LdaImm(0x01);
    Sta(0x03);
CODE_2AA0B9:
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA0B9;
CODE_2AA0CA:
    Lda(0x02);
    CODE_2A8D03();
    Inx();
    Lda(0x03);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA0CA;
    Txa();
    if (!Z()) goto CODE_2AA0B9;
CODE_2AA0DE:
    Lda(0x00);
    CODE_2A8D25();
    Inx();
    Lda(0x01);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA0DE;
    Cpx(0xB0);
    if (C()) goto CODE_2AA106;
CODE_2AA0F3:
    Lda(0x02);
    CODE_2A8D25();
    Inx();
    Lda(0x03);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA0F3;
    goto CODE_2AA0DE;
CODE_2AA106:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA116;
    CODE_2A8E54();
    DATA_2AA118();
    goto CODE_2AA106;
CODE_2AA116:
    Plb();
}

// DATA_2AA118 ($2AA118; line 95239): the `JSR (DATA_2AA118,x)` table.
void BGTilemapBuffer::DATA_2AA118() {
    switch (x >> 1) {
        case 0: CODE_2AA120(); return;
        case 1: CODE_2AA143(); return;
        case 2: CODE_2AA153(); return;
        case 3: CODE_2AA15F(); return;
        default: DispatchOverrun("DATA_2AA118", x);
    }
}

// CODE_2AA120 ($2AA120; line 95245).
void BGTilemapBuffer::CODE_2AA120() {
    CODE_2AA143();
    Rep(0x10);
    Lda(0xDA);
    if (Z()) goto CODE_2AA12B;
    Sta(0xD8);
CODE_2AA12B:
    CODE_2AA136();
    LdaImm(0x04);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA136 ($2AA136; line 95258).
void BGTilemapBuffer::CODE_2AA136() {
    Rep(0x20);
    Lda(0x00);
    Clc();
    AdcM(0xD8);
    Sta(0x00);
    Tax();
    Sep(0x20);
}

// CODE_2AA143 ($2AA143; line 95268).
void BGTilemapBuffer::CODE_2AA143() {
    CODE_2AA153();
    Rep(0x10);
    CODE_2AA136();
    LdaImm(0x04);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA153 ($2AA153; line 95277).
void BGTilemapBuffer::CODE_2AA153() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x04);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA15F ($2AA15F; line 95285).
void BGTilemapBuffer::CODE_2AA15F() {
    Rep(0x10);
    CODE_2AA153();
    CODE_2AA136();
    CODE_2AA153();
    CODE_2AA136();
    CODE_2AA153();
    Lda(0xDA);
    if (Z()) goto CODE_2AA176;
    Sta(0xD8);
CODE_2AA176:
    CODE_2AA136();
    LdaImm(0x04);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA181 ($2AA181; line 95304): background $0C (level 3-7's).
void BGTilemapBuffer::CODE_2AA181() {
    Sep(0x10);
    LdxImm(0x40);
    LdaImm(0x3C);
    Sta(0x00);
    LdaImm(0x40);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A974B();
    LdaImm(0x41);
    Sta(0x00);
    LdaImm(0x42);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A974B();
    LdaImm(0x43);
    Sta(0x00);
    CODE_2A9930();
    IncM(0x00);
    CODE_2A9930();
    CODE_2A9930();
CODE_2AA1B2:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA1C2;
    CODE_2A8E54();
    DATA_2AA219();
    goto CODE_2AA1B2;
CODE_2AA1C2:
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x0B);
    if (Z()) goto CODE_2AA1CD;
    Cmp(0x2F);
    if (!Z()) goto CODE_2AA217;
CODE_2AA1CD:
    LdaImm(0x00);
    Xba();
    Rep(0x10);
    LdyImm(0x00C0);
    LdxImm(0x00D0);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x0270);
    LdxImm(0x0280);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x0420);
    LdxImm(0x0430);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x05D0);
    LdxImm(0x05E0);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x0780);
    LdxImm(0x0790);
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
CODE_2AA217:
    Plb();
}

// DATA_2AA219 ($2AA219; line 95379): the `JSR (DATA_2AA219,x)` table.
void BGTilemapBuffer::DATA_2AA219() {
    switch (x >> 1) {
        case 0: CODE_2AA221(); return;
        case 1: CODE_2AA225(); return;
        case 2: CODE_2AA229(); return;
        case 3: CODE_2AA22D(); return;
        default: DispatchOverrun("DATA_2AA219", x);
    }
}

// CODE_2AA221 ($2AA221; line 95385).
void BGTilemapBuffer::CODE_2AA221() {
    LdyImm(0x00);
    CODE_2AA22F(); return;
}

// CODE_2AA225 ($2AA225; line 95389).
void BGTilemapBuffer::CODE_2AA225() {
    LdyImm(0x02);
    CODE_2AA22F(); return;
}

// CODE_2AA229 ($2AA229; line 95393).
void BGTilemapBuffer::CODE_2AA229() {
    LdyImm(0x04);
    CODE_2AA22F(); return;
}

// CODE_2AA22D ($2AA22D; line 95397).
void BGTilemapBuffer::CODE_2AA22D() {
    LdyImm(0x06);
    CODE_2AA22F();
}

// CODE_2AA22F ($2AA22F; line 95399).
void BGTilemapBuffer::CODE_2AA22F() {
    LdaImm(0x2A);  // #DATA_2AA280>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Lda(kDATA_2AA268 + y);
    Sta(0x06);
    Lda(kDATA_2AA270 + y);
    Sta(0x09);
    Lda(kDATA_2AA278 + y);
    Sta(0x0C);
    Stz(0x04);
    Sep(0x20);
    Lda(kDATA_2AA260 + y);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    CODE_2A8FA7();
    Sep(0x10);
}

// CODE_2AA339 ($2AA339; line 95498): background $0D (level 2-2's sublevel).
void BGTilemapBuffer::CODE_2AA339() {
    Sep(0x10);
    CODE_2AA38B();
    LdxImm(0x40);
    LdaImm(0x05);
    Sta(0x00);
CODE_2AA344:
    Lda(0x00);
    CODE_2A8D25();
CODE_2AA349:
    Ina();
    Inx();
    CODE_2A8D25();
    Cmp(0x0C);
    if (!Z()) goto CODE_2AA349;
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA344;
    Rep(0x10);
    LdxImm(0x0146);
    LdaImm(0x07);
    Sta(0x00);
    CODE_2A8CD9();
    Ina();
    Inx();
    CODE_2A8CD9();
    Ina();
    Inx();
    CODE_2A8CD9();
    Ina();
    Inx();
    CODE_2A8CD9();
    Sep(0x10);
CODE_2AA375:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA385;
    CODE_2A8E54();
    DATA_2AA387();
    goto CODE_2AA375;
CODE_2AA385:
    Plb();
}

// DATA_2AA387 ($2AA387; line 95545): the `JSR (DATA_2AA387,x)` table.
void BGTilemapBuffer::DATA_2AA387() {
    switch (x >> 1) {
        case 0: CODE_2AA3E1(); return;
        case 1: CODE_2AA40E(); return;
        default: DispatchOverrun("DATA_2AA387", x);
    }
}

// CODE_2AA38B ($2AA38B; line 95551).
void BGTilemapBuffer::CODE_2AA38B() {
    LdxImm(0xB0);
    LdaImm(0x41);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x01);
    Sta(0x00);
    CODE_2A9924();
    IncM(0x00);
    CODE_2A9924();
    IncM(0x00);
    CODE_2A9924();
    IncM(0x00);
    CODE_2A9924();
CODE_2AA3AA:
    CODE_2A9930();
    Cpx(0x50);
    if (!Z()) goto CODE_2AA3AA;
    LdxImm(0x50);
    LdaImm(0x0D);
    Sta(0x00);
    LdaImm(0x0E);
    Sta(0x01);
    LdaImm(0x0F);
    Sta(0x02);
    LdaImm(0x10);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdaImm(0x11);
    Sta(0x00);
    LdaImm(0x12);
    Sta(0x01);
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A974B();
    LdaImm(0x14);
    Sta(0x00);
    CODE_2A9930();
}

// CODE_2AA3E1 ($2AA3E1; line 95593).
void BGTilemapBuffer::CODE_2AA3E1() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x3B);
    CODE_2A8CD9();
    LdaImm(0x3E);
    CODE_2A8CEE();
CODE_2AA3EF:
    DecM(0xD8);
    if (Z()) goto CODE_2AA400;
    Inx();
    LdaImm(0x3C);
    CODE_2A8CD9();
    LdaImm(0x3F);
    CODE_2A8CEE();
    goto CODE_2AA3EF;
CODE_2AA400:
    Inx();
    LdaImm(0x3D);
    CODE_2A8CD9();
    LdaImm(0x40);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2AA40E ($2AA40E; line 95619).
void BGTilemapBuffer::CODE_2AA40E() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x35);
    CODE_2A8CD9();
    LdaImm(0x38);
    CODE_2A8CEE();
CODE_2AA41C:
    DecM(0xD8);
    if (Z()) goto CODE_2AA43C;
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA430;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2AA430:
    LdaImm(0x36);
    CODE_2A8CD9();
    LdaImm(0x39);
    CODE_2A8CEE();
    goto CODE_2AA41C;
CODE_2AA43C:
    Inx();
    LdaImm(0x37);
    CODE_2A8CD9();
    LdaImm(0x3A);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2AA44A ($2AA44A; line 95655): backgrounds $0E (level 2-1's) and $19
// ($19 also copies it down a screen, $034F + 1).
void BGTilemapBuffer::CODE_2AA44A() {
    Sep(0x10);
    CODE_2AA38B();
    LdxImm(0x50);
    LdaImm(0x0F);
    Sta(0x00);
    LdaImm(0x10);
    Sta(0x01);
    LdaImm(0x0D);
    Sta(0x02);
    LdaImm(0x0E);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
CODE_2AA468:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA478;
    CODE_2A8E54();
    DATA_2AA4F9();
    goto CODE_2AA468;
CODE_2AA478:
    Lda(0x0350);
    Cmp(0x19);
    if (!Z()) goto CODE_2AA4F7;
    LdaImm(0x00);
    Xba();
    IncM(0x034F);
    Rep(0x10);
    LdyImm(0x0000);
    LdxImm(0x00B0);
    LdaImm(0xCF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x01B0);
    LdxImm(0x0260);
    LdaImm(0xCF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
    LdaImm(0x42);
    Sta(0x00);
    LdaImm(0x43);
    Sta(0x01);
    Rep(0x20);
    Phb();
    LdyImm(0x7F);  // #$7F00D0>>16
    Phy();
    Plb();
    LdyImm(0x00);
    LdxImm(0x00);
CODE_2AA4B5:
    Lda(0x00);
    Sta(Abs(0x00D0) + x);
    Sta(Abs(0x00F0) + x);
    Sta(Abs(0x0110) + x);
    Sta(Abs(0x0130) + x);
    Sta(Abs(0x0150) + x);
    Sta(Abs(0x0170) + x);
    Sta(Abs(0x0190) + x);
    Sta(Abs(0x0280) + x);
    Sta(Abs(0x02A0) + x);
    Sta(Abs(0x02C0) + x);
    Sta(Abs(0x02E0) + x);
    Sta(Abs(0x0300) + x);
    Sta(Abs(0x0320) + x);
    Sta(Abs(0x0340) + x);
    Inx();
    Inx();
    Txa();
    And(0x000F);
    if (!Z()) goto CODE_2AA4B5;
    Tya();
    if (!Z()) goto CODE_2AA4F4;
    Iny();
    Lda(0x00);
    Xba();
    Sta(0x00);
    goto CODE_2AA4B5;
CODE_2AA4F4:
    Plb();
    Sep(0x20);
CODE_2AA4F7:
    Plb();
}

// DATA_2AA4F9 ($2AA4F9; line 95745): the `JSR (DATA_2AA4F9,x)` table.
void BGTilemapBuffer::DATA_2AA4F9() {
    switch (x >> 1) {
        case 0: CODE_2AA3E1(); return;
        case 1: CODE_2AA40E(); return;
        case 2: CODE_2AA505(); return;
        case 3: CODE_2AA5AB(); return;
        case 4: CODE_2AA600(); return;
        case 5: CODE_2AA65A(); return;
        default: DispatchOverrun("DATA_2AA4F9", x);
    }
}

// CODE_2AA505 ($2AA505; line 95753).
void BGTilemapBuffer::CODE_2AA505() {
    Rep(0x10);
    Stz(0x02);
CODE_2AA509:
    Ldx(0x00);
    Lda(0x7F0000 + x);
    Cmp(0x04);
    if (!Z()) goto CODE_2AA562;
    Lda(0x02);
    Sta(0x03);
    LdaImm(0x16);
    CODE_2A8CD9();
    Lda(0x03);
    if (Z()) goto CODE_2AA532;
    Inx();
    LdaImm(0x18);
    CODE_2A8CD9();
CODE_2AA526:
    DecM(0x03);
    if (Z()) goto CODE_2AA532;
    Inx();
    LdaImm(0x1A);
    CODE_2A8CD9();
    goto CODE_2AA526;
CODE_2AA532:
    Lda(0x02);
    Sta(0x03);
CODE_2AA536:
    Lda(0x03);
    if (Z()) goto CODE_2AA54C;
    DecM(0x03);
    if (Z()) goto CODE_2AA546;
    Inx();
    LdaImm(0x1B);
    CODE_2A8CD9();
    goto CODE_2AA536;
CODE_2AA546:
    Inx();
    LdaImm(0x19);
    CODE_2A8CD9();
CODE_2AA54C:
    Inx();
    LdaImm(0x17);
    CODE_2A8CD9();
    IncM(0x02);
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x000F);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2AA509;
CODE_2AA562:
    Inx();
CODE_2AA563:
    LdaImm(0x2D);
    Sta(0x02);
CODE_2AA567:
    Lda(0x7EFFF0 + x);
    Cmp(0x1B);
    if (Z()) goto CODE_2AA57F;
    Lda(0x02);
    CODE_2A8CD9();
    Inx();
    IncM(0x02);
    Lda(0x02);
    Cmp(0x31);
    if (Z()) goto CODE_2AA563;
    goto CODE_2AA567;
CODE_2AA57F:
    Lda(0x02);
    Clc();
    Adc(0x06);
    Cmp(0x35);
    if (!Z()) goto CODE_2AA58A;
    LdaImm(0x31);
CODE_2AA58A:
    Sta(0x02);
CODE_2AA58C:
    Lda(0x7EFFF0 + x);
    Cmp(0x04);
    if (Z()) goto CODE_2AA5A8;
    Lda(0x02);
    CODE_2A8CD9();
    Inx();
    IncM(0x02);
    Lda(0x02);
    Cmp(0x35);
    if (!Z()) goto CODE_2AA58C;
    LdaImm(0x31);
    Sta(0x02);
    goto CODE_2AA58C;
CODE_2AA5A8:
    Sep(0x10);
}

// CODE_2AA5AB ($2AA5AB; line 95854).
void BGTilemapBuffer::CODE_2AA5AB() {
    Rep(0x10);
    Rep(0x20);
    Lda(0xDA);
    Asl();
    Tay();
    Lda(kDATA_2AA5EE + y);
    Sta(0x02);
    Sep(0x20);
    Ldx(0x00);
CODE_2AA5BC:
    Lda(Ind(0x02));
    if (N()) goto CODE_2AA5EB;
    CODE_2A8CD9();
    Rep(0x20);
    IncM(0x02);
    Sep(0x20);
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA5BC;
    Lda(0xDA);
    if (!Z()) goto CODE_2AA5DF;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
    goto CODE_2AA5BC;
CODE_2AA5DF:
    Rep(0x20);
    Txa();
    Sec();
    Sbc(0x01C0);
    Tax();
    Sep(0x20);
    goto CODE_2AA5BC;
CODE_2AA5EB:
    Sep(0x10);
}

// CODE_2AA600 ($2AA600; line 95903).
void BGTilemapBuffer::CODE_2AA600() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x1C);
    CODE_2A8CD9();
CODE_2AA609:
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x000F);
    Sta(0x00);
    Tax();
    Sep(0x20);
    Lda(0x7F0000 + x);
    Cmp(0x19);
    if (Z()) goto CODE_2AA651;
    LdaImm(0x1D);
    CODE_2A8CD9();
CODE_2AA623:
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA633;
    Rep(0x20);
    Txa();
    Sec();
    Sbc(0x01C0);
    Tax();
    Sep(0x20);
CODE_2AA633:
    Lda(0x7EFFF0 + x);
    Cmp(0x04);
    if (Z()) goto CODE_2AA642;
    LdaImm(0x1E);
    CODE_2A8CD9();
    goto CODE_2AA623;
CODE_2AA642:
    Lda(0x7F0000 + x);
    Cmp(0x04);
    if (!Z()) goto CODE_2AA609;
    LdaImm(0x1F);
    CODE_2A8CD9();
    goto CODE_2AA609;
CODE_2AA651:
    Inx();
    LdaImm(0x25);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA65A ($2AA65A; line 95955).
void BGTilemapBuffer::CODE_2AA65A() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x20);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x21);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x000F);
    Sta(0x00);
    Tax();
    Sep(0x20);
    LdaImm(0x22);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x23);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x24);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0011);
    Tax();
    Sep(0x20);
    LdaImm(0x2A);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA69A ($2AA69A; line 95991): backgrounds $0F (level 1-4's), $18 and
// $1D.
void BGTilemapBuffer::CODE_2AA69A() {
    Sep(0x10);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x05);
    if (!Z()) goto CODE_2AA6A8;
    LdaImm(0x12);
    Sta(Ram::Level_Layer2BGPaletteFromHeader);
CODE_2AA6A8:
    LdxImm(0x40);
    LdaImm(0x28);
    Sta(0x00);
CODE_2AA6AE:
    CODE_2A9930();
    Cpx(0x80);
    if (!Z()) goto CODE_2AA6AE;
CODE_2AA6B5:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA6C5;
    CODE_2A8E54();
    DATA_2AA6C7();
    goto CODE_2AA6B5;
CODE_2AA6C5:
    Plb();
}

// DATA_2AA6C7 ($2AA6C7; line 96019): the `JSR (DATA_2AA6C7,x)` table.
void BGTilemapBuffer::DATA_2AA6C7() {
    switch (x >> 1) {
        case 0: CODE_2AA6D7(); return;
        case 1: CODE_2AA755(); return;
        case 2: CODE_2AA8A5(); return;
        case 3: CODE_2AA8D5(); return;
        case 4: CODE_2AA926(); return;
        case 5: CODE_2AA92C(); return;
        case 6: CODE_2AA932(); return;
        case 7: CODE_2AA938(); return;
        default: DispatchOverrun("DATA_2AA6C7", x);
    }
}

// CODE_2AA6D7 ($2AA6D7; line 96029).
void BGTilemapBuffer::CODE_2AA6D7() {
    Rep(0x10);
    Ldx(0x00);
    Lda(0x7F0000 + x);
    if (!Z()) goto CODE_2AA6E5;
    LdaImm(0x05);
    goto CODE_2AA6E7;
CODE_2AA6E5:
    LdaImm(0x0C);
CODE_2AA6E7:
    CODE_2A8CD9();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA6FA;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2AA6FA:
    Lda(0x7F0000 + x);
    if (!Z()) goto CODE_2AA704;
    LdaImm(0x2E);
    goto CODE_2AA706;
CODE_2AA704:
    LdaImm(0x0B);
CODE_2AA706:
    CODE_2A8CD9();
CODE_2AA709:
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Tax();
    Sep(0x20);
    DecM(0xD8);
    if (Z()) goto CODE_2AA736;
    LdaImm(0x19);
    CODE_2A8CD9();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA72F;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2AA72F:
    LdaImm(0x06);
    CODE_2A8CD9();
    goto CODE_2AA709;
CODE_2AA736:
    Lda(0xDA);
    if (Z()) goto CODE_2AA747;
    LdaImm(0x1E);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x1F);
    CODE_2A8CD9();
    goto CODE_2AA752;
CODE_2AA747:
    LdaImm(0x26);
    CODE_2A8CD9();
    Inx();
    LdaImm(0x27);
    CODE_2A8CD9();
CODE_2AA752:
    Sep(0x10);
}

// CODE_2AA755 ($2AA755; line 96108).
void BGTilemapBuffer::CODE_2AA755() {
    Rep(0x10);
    Lda(0xD8);
    Sta(0xDA);
    Ldx(0x00);
    LdyImm(0x0001);
    LdaImm(0x19);
    Sta(0x02);
    CODE_2AA879();
    CODE_2A8CD9();
    DecM(0xDA);
    CODE_2AA86E();
    LdyImm(0x0007);
    CODE_2AA88F();
    CODE_2A8CD9();
    DecM(0xDA);
    LdaImm(0x13);
    Sta(0x02);
    CODE_2AA861();
    CODE_2AA86E();
    LdaImm(0x22);
    CODE_2A8CD9();
    Lda(0xD8);
    Sta(0xDA);
    Rep(0x20);
    IncM(0x00);
    Sep(0x20);
    Lda(0x00);
    And(0x0F);
    if (!Z()) goto CODE_2AA7AA;
    Rep(0x20);
    Lda(0x00);
    Sec();
    Sbc(0x01C0);
    Sta(0x00);
    Tax();
    Sep(0x20);
    LdaImm(0x0E);
    goto CODE_2AA7B6;
CODE_2AA7AA:
    Ldx(0x00);
    LdaImm(0x06);
    Sta(0x02);
    LdyImm(0x0002);
    CODE_2AA879();
CODE_2AA7B6:
    CODE_2A8CD9();
    DecM(0xDA);
    CODE_2AA86E();
    LdaImm(0x08);
    CODE_2A8CD9();
    DecM(0xDA);
    LdaImm(0x14);
    Sta(0x02);
    CODE_2AA861();
    CODE_2AA86E();
    LdaImm(0x23);
    CODE_2A8CD9();
    Rep(0x20);
    IncM(0x00);
    Sep(0x20);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xDA);
    LdaImm(0x13);
    Sta(0x02);
    LdyImm(0x0003);
    CODE_2AA879();
    CODE_2A8CD9();
    DecM(0xDA);
    CODE_2AA86E();
    LdaImm(0x09);
    CODE_2A8CD9();
    DecM(0xDA);
    LdaImm(0x11);
    Sta(0x02);
    CODE_2AA861();
    CODE_2AA86E();
    LdaImm(0x24);
    CODE_2A8CD9();
    Rep(0x20);
    IncM(0x00);
    Sep(0x20);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xDA);
    LdaImm(0x14);
    Sta(0x02);
    LdyImm(0x0004);
    CODE_2AA879();
    CODE_2A8CD9();
    DecM(0xDA);
    CODE_2AA86E();
    LdaImm(0x06);
    Sta(0x02);
    LdyImm(0x000A);
    CODE_2AA88F();
    Lda(0x7F0000 + x);
    Cmp(0x14);
    if (!Z()) goto CODE_2AA83B;
    LdyImm(0x001B);
CODE_2AA83B:
    Tya();
    CODE_2A8CD9();
    DecM(0xDA);
    LdaImm(0x12);
    Sta(0x02);
    CODE_2AA861();
    CODE_2AA86E();
    LdaImm(0x25);
    CODE_2A8CD9();
    Inx();
    Lda(0x7F0000 + x);
    Cmp(0x2A);
    if (!Z()) goto CODE_2AA85E;
    LdaImm(0x2C);
    CODE_2A8CD9();
CODE_2AA85E:
    Sep(0x10);
}

// CODE_2AA861 ($2AA861; line 96230).
void BGTilemapBuffer::CODE_2AA861() {
CODE_2AA861:
    CODE_2AA86E();
    Lda(0x02);
    CODE_2A8CD9();
    DecM(0xDA);
    if (!Z()) goto CODE_2AA861;
}

// CODE_2AA86E ($2AA86E; line 96238).
void BGTilemapBuffer::CODE_2AA86E() {
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
}

// CODE_2AA879 ($2AA879; line 96247).
void BGTilemapBuffer::CODE_2AA879() {
    Lda(0x7F0000 + x);
    if (Z()) goto CODE_2AA88D;
    CmpM(0x02);
    if (Z()) goto CODE_2AA888;
    Tya();
    Clc();
    Adc(0x08);
    Tay();
CODE_2AA888:
    Tya();
    Clc();
    Adc(0x0C);
    Tay();
CODE_2AA88D:
    Tya();
}

// CODE_2AA88F ($2AA88F; line 96265).
void BGTilemapBuffer::CODE_2AA88F() {
    Lda(0x7F0000 + x);
    if (Z()) goto CODE_2AA8A3;
    CmpM(0x02);
    if (Z()) goto CODE_2AA89E;
    Tya();
    Clc();
    Adc(0x02);
    Tay();
CODE_2AA89E:
    Tya();
    Clc();
    Adc(0x13);
    Tay();
CODE_2AA8A3:
    Tya();
}

// CODE_2AA8A5 ($2AA8A5; line 96283).
void BGTilemapBuffer::CODE_2AA8A5() {
    Rep(0x10);
    Ldx(0x00);
    Lda(0x7EFFFF + x);
    Cmp(0x25);
    if (Z()) goto CODE_2AA8B5;
    LdaImm(0x2A);
    goto CODE_2AA8B7;
CODE_2AA8B5:
    LdaImm(0x2C);
CODE_2AA8B7:
    CODE_2A8CD9();
    Inx();
    LdaImm(0x2A);
    CODE_2A8CD9();
    Inx();
    Lda(0x7F0001 + x);
    Cmp(0x22);
    if (Z()) goto CODE_2AA8CD;
    LdaImm(0x2A);
    goto CODE_2AA8CF;
CODE_2AA8CD:
    LdaImm(0x2B);
CODE_2AA8CF:
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA8D5 ($2AA8D5; line 96313).
void BGTilemapBuffer::CODE_2AA8D5() {
    Rep(0x10);
    Ldx(0x00);
    Lda(0x7F0000 + x);
    Cmp(0x27);
    if (Z()) goto CODE_2AA8E9;
    Cmp(0x28);
    if (!Z()) goto CODE_2AA8EE;
    LdaImm(0x21);
    goto CODE_2AA8EB;
CODE_2AA8E9:
    LdaImm(0x29);
CODE_2AA8EB:
    CODE_2A8CD9();
CODE_2AA8EE:
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA8FE;
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x01A0);
    Tax();
    Sep(0x20);
CODE_2AA8FE:
    Lda(0xD8);
    if (Z()) goto CODE_2AA916;
    DecM(0xD8);
CODE_2AA904:
    Lda(0x7F0000 + x);
    Cmp(0x28);
    if (!Z()) goto CODE_2AA911;
    LdaImm(0x2D);
    CODE_2A8CD9();
CODE_2AA911:
    Inx();
    DecM(0xD8);
    if (!Z()) goto CODE_2AA904;
CODE_2AA916:
    Lda(0x7F0000 + x);
    Cmp(0x28);
    if (!Z()) goto CODE_2AA923;
    LdaImm(0x20);
    CODE_2A8CD9();
CODE_2AA923:
    Sep(0x10);
}

// CODE_2AA926 ($2AA926; line 96363).
void BGTilemapBuffer::CODE_2AA926() {
    LdaImm(0x2F);
    Sta(0x02);
    CODE_2AA93C(); return;
}

// CODE_2AA92C ($2AA92C; line 96368).
void BGTilemapBuffer::CODE_2AA92C() {
    LdaImm(0x30);
    Sta(0x02);
    CODE_2AA93C(); return;
}

// CODE_2AA932 ($2AA932; line 96373).
void BGTilemapBuffer::CODE_2AA932() {
    LdaImm(0x31);
    Sta(0x02);
    CODE_2AA93C(); return;
}

// CODE_2AA938 ($2AA938; line 96378).
void BGTilemapBuffer::CODE_2AA938() {
    LdaImm(0x32);
    Sta(0x02);
    CODE_2AA93C();
}

// CODE_2AA93C ($2AA93C; line 96381).
void BGTilemapBuffer::CODE_2AA93C() {
    Rep(0x10);
    Ldx(0x00);
    Lda(0x02);
    CODE_2A8CD9();
    Sep(0x10);
}

// CODE_2AA948 ($2AA948; line 96391): background $10: the prison.
void BGTilemapBuffer::CODE_2AA948() {
    Sep(0x10);
CODE_2AA94A:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AA95A;
    CODE_2A8E54();
    DATA_2AA95C();
    goto CODE_2AA94A;
CODE_2AA95A:
    Plb();
}

// DATA_2AA95C ($2AA95C; line 96406): the `JSR (DATA_2AA95C,x)` table.
void BGTilemapBuffer::DATA_2AA95C() {
    switch (x >> 1) {
        case 0: CODE_2AA966(); return;
        case 1: CODE_2AA9B7(); return;
        case 2: CODE_2AA9F6(); return;
        case 3: CODE_2AAA12(); return;
        case 4: CODE_2AAA57(); return;
        default: DispatchOverrun("DATA_2AA95C", x);
    }
}

// CODE_2AA966 ($2AA966; line 96413).
void BGTilemapBuffer::CODE_2AA966() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AA9AF));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AA9B3));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA97A();
    Sep(0x10);
}

// CODE_2AA97A ($2AA97A; line 96424).
void BGTilemapBuffer::CODE_2AA97A() {
    Ldx(0x00);
CODE_2AA97C:
    LdyImm(0x0000);
CODE_2AA97F:
    LdaIndY(0x02);
    CODE_2A8CD9();
    LdaIndY(0x04);
    CODE_2A8CEE();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AA9A4;
    Rep(0x20);
    Txa();
    Cmp(0x01B0);
    if (C()) goto CODE_2AA99D;
    Clc();
    Adc(0x01A0);
    goto CODE_2AA9A1;
CODE_2AA99D:
    Sec();
    Sbc(0x01C0);
CODE_2AA9A1:
    Tax();
    Sep(0x20);
CODE_2AA9A4:
    Iny();
    Tya();
    And(0x03);
    if (!Z()) goto CODE_2AA97F;
    DecM(0xD8);
    if (!Z()) goto CODE_2AA97C;
}

// CODE_2AA9B7 ($2AA9B7; line 96466).
void BGTilemapBuffer::CODE_2AA9B7() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AA9EE));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AA9F2));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA9CB();
    Sep(0x10);
}

// CODE_2AA9CB ($2AA9CB; line 96477).
void BGTilemapBuffer::CODE_2AA9CB() {
    LdyImm(0x0000);
CODE_2AA9CE:
    Ldx(0x00);
    LdaIndY(0x02);
    CODE_2A8CD9();
    Inx();
    LdaIndY(0x04);
    CODE_2A8CD9();
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    Iny();
    Tya();
    And(0x03);
    if (!Z()) goto CODE_2AA9CE;
}

// CODE_2AA9F6 ($2AA9F6; line 96504).
void BGTilemapBuffer::CODE_2AA9F6() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x04);
    CODE_2A8CD9();
    LdaImm(0x02);
    CODE_2A8CEE();
    Inx();
    LdaImm(0x07);
    CODE_2A8CD9();
    LdaImm(0x01);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2AAA12 ($2AAA12; line 96519).
void BGTilemapBuffer::CODE_2AAA12() {
    Rep(0x30);
    Lda(0xD8);
    Sta(0xDA);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA47));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA4B));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA97A();
    Rep(0x20);
    Lda(0xDA);
    Sta(0xD8);
    Lda(0x00);
    Clc();
    Adc(0x0020);
    Sta(0x00);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA4F));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA53));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA97A();
    Sep(0x10);
}

// CODE_2AAA57 ($2AAA57; line 96557).
void BGTilemapBuffer::CODE_2AAA57() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA87));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AAA8B));
    Sta(0x04);
    Lda(0x00);
    Pha();
    Sep(0x20);
    CODE_2AA9CB();
    Rep(0x20);
    Pla();
    Ina();
    Ina();
    Sta(0x00);
    And(0x000F);
    if (!Z()) goto CODE_2AAA7F;
    Lda(0x00);
    Clc();
    Adc(0x01A0);
    Sta(0x00);
CODE_2AAA7F:
    Sep(0x20);
    CODE_2AA9CB();
    Sep(0x10);
}

// CODE_2AAA8F ($2AAA8F; line 96592): background $11.
void BGTilemapBuffer::CODE_2AAA8F() {
    Sep(0x10);
    LdxImm(0x10);
    LdaImm(0x1B);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x1E);
    Sta(0x00);
    CODE_2A9930();
    LdxImm(0x50);
    LdaImm(0x3B);
    Sta(0x00);
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
CODE_2AAAB6:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AAAC6;
    CODE_2A8E54();
    DATA_2AAAC8();
    goto CODE_2AAAB6;
CODE_2AAAC6:
    Plb();
}

// DATA_2AAAC8 ($2AAAC8; line 96622): the `JSR (DATA_2AAAC8,x)` table.
void BGTilemapBuffer::DATA_2AAAC8() {
    switch (x >> 1) {
        case 0: CODE_2AAACE(); return;
        case 1: CODE_2AAB8D(); return;
        case 2: CODE_2AABB1(); return;
        default: DispatchOverrun("DATA_2AAAC8", x);
    }
}

// CODE_2AAACE ($2AAACE; line 96627).
void BGTilemapBuffer::CODE_2AAACE() {
    LdaImm(0x2A);  // #DATA_2AAB31>>16
    Sta(0x08);
    Sta(0x0B);
    Sta(0x0E);
    Rep(0x30);
    Ldx(0xD8);
    Lda(kDATA_2AAB0D + x);
    Sta(0x06);
    Lda(kDATA_2AAB19 + x);
    Sta(0x09);
    Lda(kDATA_2AAB25 + x);
    Sta(0x0C);
    Stz(0x04);
    Sep(0x20);
    Lda(kDATA_2AAB01 + x);
    Sta(0x0F);
    Ldx(0x00);
    LdyImm(0x0000);
    LdaLong(0x0C);
    Sta(0x02);
    CODE_2A8FA7();
    Sep(0x10);
}

// CODE_2AAB8D ($2AAB8D; line 96729).
void BGTilemapBuffer::CODE_2AAB8D() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x2B);
    Sta(0x02);
    LdaImm(0x37);
    Sta(0x03);
CODE_2AAB99:
    Lda(0x02);
    CODE_2A8CD9();
    Lda(0x03);
    CODE_2A8CEE();
    Cmp(0x3A);
    if (Z()) goto CODE_2AABAE;
    Inx();
    IncM(0x02);
    IncM(0x03);
    goto CODE_2AAB99;
CODE_2AABAE:
    Sep(0x10);
}

// CODE_2AABB1 ($2AABB1; line 96752).
void BGTilemapBuffer::CODE_2AABB1() {
    Rep(0x10);
    Ldx(0x00);
    LdyImm(0x0004);
    LdaImm(0x1F);
    Sta(0x02);
    CODE_2AABEA();
    LdyImm(0x0008);
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x000E);
    Sta(0x00);
    Tax();
    Sep(0x20);
    CODE_2AABEA();
    LdyImm(0x0008);
    LdaImm(0x2F);
    Sta(0x02);
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    CODE_2AABEA();
    Sep(0x10);
}

// CODE_2AABEA ($2AABEA; line 96781).
void BGTilemapBuffer::CODE_2AABEA() {
CODE_2AABEA:
    Lda(0x02);
    CODE_2A8CD9();
    IncM(0x02);
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AAC01;
    Rep(0x20);
    Txa();
    Sec();
    Sbc(0x01C0);
    Tax();
    Sep(0x20);
CODE_2AAC01:
    Dey();
    if (!Z()) goto CODE_2AABEA;
}

// CODE_2AAC05 ($2AAC05; line 96802): backgrounds $13 (level 1-2's sublevel)
// and $14.
void BGTilemapBuffer::CODE_2AAC05() {
    Sep(0x10);
    LdaImm(0x00);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    LdxImm(0x00);
    CODE_2AAC59();
    LdaImm(0x04);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    LdxImm(0x10);
    CODE_2AAC59();
    LdaImm(0x08);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    LdxImm(0x20);
    CODE_2AAC59();
    LdaImm(0x0C);
    Sta(0x00);
    Ina();
    Sta(0x01);
    Ina();
    Sta(0x02);
    Ina();
    Sta(0x03);
    LdxImm(0x30);
    CODE_2AAC59();
    Txa();
    Clc();
    Adc(0x30);
    Tax();
    CODE_2AAC8B();
    Plb();
}

// CODE_2AAC59 ($2AAC59; line 96852).
void BGTilemapBuffer::CODE_2AAC59() {
CODE_2AAC59:
    Lda(0x00);
    CODE_2A8D03();
    CODE_2A8D25();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    CODE_2A8D25();
    Inx();
    Lda(0x02);
    CODE_2A8D03();
    CODE_2A8D25();
    Inx();
    Lda(0x03);
    CODE_2A8D03();
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AAC59;
    Txa();
    Clc();
    Adc(0x30);
    Tax();
    Cpx(0xB0);
    if (!C()) goto CODE_2AAC59;
    CODE_2AAC8B();
}

// CODE_2AAC8B ($2AAC8B; line 96878).
void BGTilemapBuffer::CODE_2AAC8B() {
CODE_2AAC8B:
    Lda(0x00);
    CODE_2A8D03();
    Inx();
    Lda(0x01);
    CODE_2A8D03();
    Inx();
    Lda(0x02);
    CODE_2A8D03();
    Inx();
    Lda(0x03);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AAC8B;
}

// CODE_2AACA9 ($2AACA9; line 96898): backgrounds $16 and $1E.
void BGTilemapBuffer::CODE_2AACA9() {
    Sep(0x10);
    LdxImm(0xD0);
    LdaImm(0x1B);
    Sta(0x00);
    CODE_2A9924();
    CODE_2A9924();
    CODE_2A9924();
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
    Rep(0x10);
    LdyImm(0x0000);
    LdxImm(0x00B0);
    Rep(0x20);
    LdaImm(static_cast<uint16_t>(kDATA_2AADA3));
    Sta(0x00);
    Sep(0x20);
    CODE_2AAD96();
    LdxImm(0x00E1);
    LdaImm(0x19);
    CODE_2A8CD9();
    LdxImm(0x00F8);
    CODE_2A8CD9();
    Inx();
    CODE_2A8CD9();
    LdxImm(0x0296);
    CODE_2A8CD9();
    LdxImm(0x029A);
    CODE_2A8CD9();
    Inx();
    CODE_2A8CD9();
    LdxImm(0x02A2);
    CODE_2A8CD9();
    LdyImm(0x0000);
    LdxImm(0x00E5);
CODE_2AAD05:
    Lda(kDATA_2AADD3 + y);
    CODE_2A8CD9();
    Inx();
    Iny();
    Cpy(0x0008);
    if (!Z()) goto CODE_2AAD05;
    LdyImm(0x0000);
    LdxImm(0x0260);
    Rep(0x20);
    LdaImm(static_cast<uint16_t>(kDATA_2AADDB));
    Sta(0x00);
    Sep(0x20);
    CODE_2AAD96();
    LdyImm(0x0000);
    LdxImm(0x0291);
CODE_2AAD2A:
    Lda(kDATA_2AAE0B + y);
    CODE_2A8CD9();
    Inx();
    Iny();
    Cpy(0x0004);
    if (!Z()) goto CODE_2AAD2A;
    Sep(0x10);
    LdxImm(0x30);
    LdaImm(0x24);
    Sta(0x00);
    CODE_2A9930();
    CODE_2A9930();
    CODE_2A9930();
    LdaImm(0x2E);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x29);
    Sta(0x00);
    CODE_2A9930();
    LdaImm(0x26);
    Sta(0x00);
    CODE_2A9930();
CODE_2AAD5D:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AAD6D;
    CODE_2A8E54();
    CODE_2AAE0F();
    goto CODE_2AAD5D;
CODE_2AAD6D:
    Lda(0x0350);
    Cmp(0x1E);
    if (!Z()) goto CODE_2AAD94;
    LdaImm(0x00);
    Xba();
    Rep(0x10);
    LdyImm(0x0110);
    LdxImm(0x0120);
    LdaImm(0xEF);
    Mvn(0x7F, 0x7F);
    LdaImm(0x00);
    Xba();
    LdyImm(0x02C0);
    LdxImm(0x02D0);
    LdaImm(0xEF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
CODE_2AAD94:
    Plb();
}

// CODE_2AAD96 ($2AAD96; line 97004).
void BGTilemapBuffer::CODE_2AAD96() {
CODE_2AAD96:
    LdaIndY(0x00);
    CODE_2A8CD9();
    Inx();
    Iny();
    Cpy(0x0030);
    if (!Z()) goto CODE_2AAD96;
}

// CODE_2AAE0F ($2AAE0F; line 97035).
void BGTilemapBuffer::CODE_2AAE0F() {
    Rep(0x10);
    IncM(0x00);
    Ldx(0x00);
    LdyImm(0x0000);
CODE_2AAE18:
    Lda(kDATA_2AAE71 + y);
    CODE_2A8CD9();
    CODE_2AAE80();
    Cpy(0x0005);
    if (!Z()) goto CODE_2AAE18;
    IncM(0x00);
    Ldx(0x00);
    DecM(0xD8);
CODE_2AAE2C:
    LdyImm(0x0000);
CODE_2AAE2F:
    Lda(kDATA_2AAE76 + y);
    CODE_2A8CD9();
    CODE_2AAE80();
    Cpy(0x0005);
    if (!Z()) goto CODE_2AAE2F;
    IncM(0x00);
    Lda(0x00);
    And(0x0F);
    if (!Z()) goto CODE_2AAE51;
    Rep(0x20);
    Lda(0x00);
    Sec();
    Sbc(0x01C0);
    Sta(0x00);
    Sep(0x20);
CODE_2AAE51:
    Sep(0x20);
    Ldx(0x00);
    DecM(0xD8);
    if (!Z()) goto CODE_2AAE2C;
    LdyImm(0x0000);
CODE_2AAE5C:
    Lda(kDATA_2AAE7B + y);
    CODE_2A8CD9();
    CODE_2AAE80();
    Cpy(0x0005);
    if (!Z()) goto CODE_2AAE5C;
    IncM(0x00);
    Ldx(0x00);
    Sep(0x10);
}

// CODE_2AAE80 ($2AAE80; line 97093).
void BGTilemapBuffer::CODE_2AAE80() {
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0010);
    Tax();
    Sep(0x20);
    Iny();
}

// CODE_2AAE8C ($2AAE8C; line 97105): background $17: the Toad house.
void BGTilemapBuffer::CODE_2AAE8C() {
    Sep(0x10);
    LdaImm(0x01);
    Sta(0x02D9);
    LdxImm(0x00);
    LdaImm(0x13);
    Sta(0x00);
    LdaImm(0x14);
    Sta(0x01);
    LdaImm(0x15);
    Sta(0x02);
    LdaImm(0x16);
    Sta(0x03);
    LdaImm(0x04);
    Sta(0x04);
    CODE_2A975C();
    LdxImm(0x10);
    LdaImm(0x17);
    Sta(0x00);
    LdaImm(0x18);
    Sta(0x01);
CODE_2AAEB6:
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    Cpx(0xB0);
    if (!Z()) goto CODE_2AAEB6;
    LdxImm(0x20);
    LdaImm(0x13);
    Sta(0x00);
    LdaImm(0x16);
    Sta(0x01);
CODE_2AAED0:
    LdaImm(0x08);
    Sta(0x04);
    CODE_2A9779();
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    Cpx(0xA0);
    if (!Z()) goto CODE_2AAED0;
CODE_2AAEE0:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AAEF0;
    CODE_2A8E54();
    DATA_2AAEF2();
    goto CODE_2AAEE0;
CODE_2AAEF0:
    Plb();
}

// DATA_2AAEF2 ($2AAEF2; line 97164): the `JSR (DATA_2AAEF2,x)` table.
void BGTilemapBuffer::DATA_2AAEF2() {
    switch (x >> 1) {
        case 0: CODE_2AAEF6(); return;
        case 1: CODE_2AAF39(); return;
        default: DispatchOverrun("DATA_2AAEF2", x);
    }
}

// CODE_2AAEF6 ($2AAEF6; line 97168).
void BGTilemapBuffer::CODE_2AAEF6() {
    Ldx(0x00);
    LdaImm(0x01);
    CODE_2A8D03();
    Inx();
    LdaImm(0x02);
    CODE_2A8D03();
    Lda(0x00);
    Clc();
    Adc(0x0F);
    Tax();
    Sta(0x00);
    Stz(0x01);
CODE_2AAF0D:
    LdaImm(0x04);
    Sta(0x02);
CODE_2AAF11:
    Ldy(0x01);
    Lda(kDATA_2AAF2D + y);
    CODE_2A8D03();
    Inx();
    IncM(0x01);
    DecM(0x02);
    if (!Z()) goto CODE_2AAF11;
    Lda(0x00);
    Clc();
    Adc(0x10);
    Tax();
    Sta(0x00);
    DecM(0xD8);
    if (!Z()) goto CODE_2AAF0D;
}

// CODE_2AAF39 ($2AAF39; line 97205).
void BGTilemapBuffer::CODE_2AAF39() {
    Ldx(0x00);
    LdaImm(0x03);
    CODE_2A8D03();
    Inx();
    LdaImm(0x04);
    CODE_2A8D03();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Tax();
    LdaImm(0x09);
    CODE_2A8D03();
    Inx();
    LdaImm(0x0A);
    CODE_2A8D03();
}

// CODE_2AAF58 ($2AAF58; line 97225): background $1B.
void BGTilemapBuffer::CODE_2AAF58() {
    Sep(0x10);
    LdxImm(0x07);
CODE_2AAF5C:
    LdaImm(0x06);
    CODE_2A8D03();
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    Cpx(0xE0);
    if (!C()) goto CODE_2AAF5C;
    LdxImm(0x0F);
CODE_2AAF6C:
    LdaImm(0x06);
    CODE_2A8D03();
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    Cpx(0xE0);
    if (!C()) goto CODE_2AAF6C;
    LdxImm(0x51);
    LdaImm(0x11);
    Sta(0x01);
    CODE_2AAFF4();
    LdxImm(0x59);
    LdaImm(0x11);
    Sta(0x01);
    CODE_2AAFF4();
    LdxImm(0xD1);
    LdaImm(0x03);
    Sta(0x01);
    CODE_2AAFF4();
    LdxImm(0xD9);
    LdaImm(0x03);
    Sta(0x01);
    CODE_2AAFF4();
    LdxImm(0xE0);
    LdaImm(0x11);
    Sta(0x00);
    CODE_2A9924();
    LdaImm(0x29);
    Sta(0x00);
    CODE_2A9924();
    LdxImm(0x00);
    LdaImm(0x2A);
    Sta(0x00);
    CODE_2AB003();
    LdaImm(0x2A);
    Sta(0x00);
    CODE_2AB003();
    LdxImm(0x10);
    LdaImm(0x32);
    Sta(0x00);
    CODE_2AB003();
    LdaImm(0x32);
    Sta(0x00);
    CODE_2AB003();
    LdxImm(0x90);
    LdaImm(0x11);
    Sta(0x00);
    CODE_2A9930();
    CODE_2A9930();
CODE_2AAFDA:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AAFEA;
    CODE_2A8E54();
    DATA_2AAFEC();
    goto CODE_2AAFDA;
CODE_2AAFEA:
    Plb();
}

// DATA_2AAFEC ($2AAFEC; line 97302): the `JSR (DATA_2AAFEC,x)` table.
void BGTilemapBuffer::DATA_2AAFEC() {
    switch (x >> 1) {
        case 0: CODE_2AB011(); return;
        case 1: CODE_2AB064(); return;
        case 2: CODE_2AB08B(); return;
        case 3: CODE_2AB0DD(); return;
        default: DispatchOverrun("DATA_2AAFEC", x);
    }
}

// CODE_2AAFF4 ($2AAFF4; line 97308).
void BGTilemapBuffer::CODE_2AAFF4() {
    LdaImm(0x06);
    Sta(0x00);
    Lda(0x01);
CODE_2AAFFA:
    CODE_2A8D03();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_2AAFFA;
}

// CODE_2AB003 ($2AB003; line 97319).
void BGTilemapBuffer::CODE_2AB003() {
CODE_2AB003:
    Lda(0x00);
    CODE_2A8D25();
    IncM(0x00);
    Inx();
    Txa();
    And(0x07);
    if (!Z()) goto CODE_2AB003;
}

// CODE_2AB011 ($2AB011; line 97329).
void BGTilemapBuffer::CODE_2AB011() {
CODE_2AB011:
    Ldx(0x00);
    Lda(0xD8);
    Sta(0x02);
CODE_2AB017:
    Ldy(0xDA);
    Lda(kDATA_2AB039 + y);
    Cmp(0xFF);
    if (Z()) goto CODE_2AB038;
    CODE_2A8D03();
    IncM(0xDA);
    Inx();
    DecM(0x02);
    if (!Z()) goto CODE_2AB017;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2AB011;
CODE_2AB038:
    return;
}

// CODE_2AB064 ($2AB064; line 97362).
void BGTilemapBuffer::CODE_2AB064() {
    LdaImm(0x15);
    Sta(0x02);
CODE_2AB068:
    Lda(0xD8);
    Sta(0xD9);
    Ldx(0x00);
CODE_2AB06E:
    Lda(0x02);
    CODE_2A8D03();
    IncM(0x02);
    Inx();
    DecM(0xD9);
    if (!Z()) goto CODE_2AB06E;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Sep(0x20);
    DecM(0xDA);
    if (!Z()) goto CODE_2AB068;
}

// CODE_2AB08B ($2AB08B; line 97386).
void BGTilemapBuffer::CODE_2AB08B() {
    Ldx(0x00);
    LdaImm(0x3A);
    CODE_2A8D25();
    Inx();
    Ina();
    CODE_2A8D25();
    Inx();
    Ina();
    CODE_2A8D25();
    Inx();
    LdaImm(0x54);
    CODE_2A8D25();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Tax();
    Lda(0xD8);
    Sta(0xD9);
    LdaImm(0x40);
    Sta(0x02);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    IncM(0x02);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    LdaImm(0x54);
    Sta(0x02);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    CODE_2AB12F();
}

// CODE_2AB0DD ($2AB0DD; line 97429).
void BGTilemapBuffer::CODE_2AB0DD() {
    Ldx(0x00);
    LdaImm(0x54);
    CODE_2A8D25();
    Inx();
    LdaImm(0x3D);
    CODE_2A8D25();
    Inx();
    Ina();
    CODE_2A8D25();
    Inx();
    Ina();
    CODE_2A8D25();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Tax();
    Lda(0xD8);
    Sta(0xD9);
    LdaImm(0x54);
    Sta(0x02);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    LdaImm(0x42);
    Sta(0x02);
    CODE_2AB12F();
    IncM(0x00);
    Ldx(0x00);
    Lda(0xD8);
    Sta(0xD9);
    IncM(0x02);
    CODE_2AB12F();
}

// CODE_2AB12F ($2AB12F; line 97472).
void BGTilemapBuffer::CODE_2AB12F() {
CODE_2AB12F:
    Lda(0x0002);
    CODE_2A8D25();
    Txa();
    Clc();
    Adc(0x10);
    Tax();
    DecM(0xD9);
    if (!Z()) goto CODE_2AB12F;
}

// CODE_2AB13F ($2AB13F; line 97485): background $1C.
void BGTilemapBuffer::CODE_2AB13F() {
    Sep(0x10);
    LdxImm(0x90);
    LdaImm(0x03);
    Sta(0x00);
    CODE_2AB1BD();
    LdaImm(0x07);
    Sta(0x00);
    CODE_2AB1BD();
    LdaImm(0x0B);
    Sta(0x00);
    CODE_2AB1BD();
CODE_2AB158:
    LdaImm(0x09);
    CODE_2A8D03();
    Inx();
    LdaImm(0x0A);
    CODE_2A8D03();
    Inx();
    LdaImm(0x07);
    CODE_2A8D03();
    Inx();
    LdaImm(0x08);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AB158;
    LdaImm(0x0F);
    Sta(0x00);
    CODE_2A9924();
    CODE_2A9924();
    CODE_2A9924();
    CODE_2A9930();
    CODE_2A9930();
    LdaImm(0x18);
    Sta(0x00);
    CODE_2AB1D8();
    LdaImm(0x1C);
    Sta(0x00);
    CODE_2AB1D8();
    LdaImm(0x20);
    Sta(0x00);
    CODE_2AB1D8();
    LdaImm(0x24);
    Sta(0x00);
    CODE_2AB1D8();
    LdaImm(0x28);
    Sta(0x00);
    CODE_2AB1D8();
CODE_2AB1AB:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AB1BB;
    CODE_2A8E54();
    DATA_2AB1F3();
    goto CODE_2AB1AB;
CODE_2AB1BB:
    Plb();
}

// CODE_2AB1BD ($2AB1BD; line 97548).
void BGTilemapBuffer::CODE_2AB1BD() {
CODE_2AB1BD:
    Lda(0x00);
    CODE_2A8D03();
    Ina();
    Inx();
    CODE_2A8D03();
    Ina();
    Inx();
    CODE_2A8D03();
    Ina();
    Inx();
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AB1BD;
}

// CODE_2AB1D8 ($2AB1D8; line 97566).
void BGTilemapBuffer::CODE_2AB1D8() {
CODE_2AB1D8:
    Lda(0x00);
    CODE_2A8D25();
    Ina();
    Inx();
    CODE_2A8D25();
    Ina();
    Inx();
    CODE_2A8D25();
    Ina();
    Inx();
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AB1D8;
}

// DATA_2AB1F3 ($2AB1F3; line 97584): the `JSR (DATA_2AB1F3,x)` table.
void BGTilemapBuffer::DATA_2AB1F3() {
    switch (x >> 1) {
        case 0: CODE_2AB1FF(); return;
        case 1: CODE_2AB205(); return;
        case 2: CODE_2AB241(); return;
        case 3: CODE_2AB252(); return;
        case 4: CODE_2AB20B(); return;
        case 5: CODE_2AB211(); return;
        default: DispatchOverrun("DATA_2AB1F3", x);
    }
}

// CODE_2AB1FF ($2AB1FF; line 97592).
void BGTilemapBuffer::CODE_2AB1FF() {
    LdaImm(0x01);
    Sta(0x03);
    CODE_2AB215(); return;
}

// CODE_2AB205 ($2AB205; line 97597).
void BGTilemapBuffer::CODE_2AB205() {
    LdaImm(0x02);
    Sta(0x03);
    CODE_2AB215(); return;
}

// CODE_2AB20B ($2AB20B; line 97602).
void BGTilemapBuffer::CODE_2AB20B() {
    LdaImm(0x2C);
    Sta(0x03);
    CODE_2AB215(); return;
}

// CODE_2AB211 ($2AB211; line 97607).
void BGTilemapBuffer::CODE_2AB211() {
    LdaImm(0x2D);
    Sta(0x03);
    CODE_2AB215();
}

// CODE_2AB215 ($2AB215; line 97610).
void BGTilemapBuffer::CODE_2AB215() {
    Rep(0x10);
    Ldx(0x00);
    Lda(0x03);
    CODE_2A8CD9();
    Lda(0xD8);
    if (Z()) goto CODE_2AB23E;
    Clc();
    AdcM(0x00);
    Sta(0x00);
    Ldx(0x00);
    Lda(0x03);
    CODE_2A8CD9();
    Lda(0xDA);
    if (Z()) goto CODE_2AB23E;
    Clc();
    AdcM(0x00);
    Sta(0x00);
    Ldx(0x00);
    Lda(0x03);
    CODE_2A8CD9();
CODE_2AB23E:
    Sep(0x10);
}

// CODE_2AB241 ($2AB241; line 97635).
void BGTilemapBuffer::CODE_2AB241() {
    Rep(0x20);
    LdaImm(static_cast<uint16_t>(kDATA_2AB2A3));
    Sta(0x03);
    Ina();
    Ina();
    Ina();
    Ina();
    Sta(0x05);
    Sep(0x20);
    CODE_2AB261(); return;
}

// CODE_2AB252 ($2AB252; line 97647).
void BGTilemapBuffer::CODE_2AB252() {
    Rep(0x20);
    LdaImm(static_cast<uint16_t>(kDATA_2AB2AB));
    Sta(0x03);
    Ina();
    Ina();
    Ina();
    Ina();
    Sta(0x05);
    Sep(0x20);
    CODE_2AB261();
}

// CODE_2AB261 ($2AB261; line 97657).
void BGTilemapBuffer::CODE_2AB261() {
    Rep(0x10);
    LdyImm(0x0000);
CODE_2AB266:
    Ldx(0x00);
    LdaIndY(0x03);
    CODE_2A8CD9();
    LdaIndY(0x05);
    CODE_2A8CEE();
    Iny();
    Cpy(0x0004);
    if (Z()) goto CODE_2AB2A0;
    IncM(0x00);
    Lda(0x00);
    And(0x0F);
    if (!Z()) goto CODE_2AB266;
    Lda(0xD8);
    if (!Z()) goto CODE_2AB292;
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x01A0);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2AB266;
CODE_2AB292:
    Rep(0x20);
    Lda(0x00);
    Sec();
    Sbc(0x01C0);
    Sta(0x00);
    Sep(0x20);
    goto CODE_2AB266;
CODE_2AB2A0:
    Sep(0x10);
}

// CODE_2AB2B3 ($2AB2B3; line 97704): background $1F.
void BGTilemapBuffer::CODE_2AB2B3() {
    Sep(0x10);
    LdxImm(0xF0);
CODE_2AB2B7:
    LdaImm(0x12);
    CODE_2A8D03();
    Inx();
    LdaImm(0x13);
    CODE_2A8D03();
    Inx();
    LdaImm(0x14);
    CODE_2A8D03();
    Inx();
    LdaImm(0x15);
    CODE_2A8D03();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AB2B7;
    LdxImm(0x00);
CODE_2AB2D6:
    LdaImm(0x16);
    CODE_2A8D25();
    Inx();
    LdaImm(0x17);
    CODE_2A8D25();
    Inx();
    LdaImm(0x18);
    CODE_2A8D25();
    Inx();
    LdaImm(0x19);
    CODE_2A8D25();
    Inx();
    Txa();
    And(0x0F);
    if (!Z()) goto CODE_2AB2D6;
CODE_2AB2F3:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AB303;
    CODE_2A8E54();
    DATA_2AB305();
    goto CODE_2AB2F3;
CODE_2AB303:
    Plb();
}

// DATA_2AB305 ($2AB305; line 97753): the `JSR (DATA_2AB305,x)` table.
void BGTilemapBuffer::DATA_2AB305() {
    switch (x >> 1) {
        case 0: CODE_2AA966(); return;
        case 1: CODE_2AA9F6(); return;
        case 2: CODE_2AAA12(); return;
        case 3: CODE_2AAA57(); return;
        case 4: CODE_2AB315(); return;
        case 5: CODE_2AB331(); return;
        case 6: CODE_2AB34D(); return;
        case 7: CODE_2AB369(); return;
        default: DispatchOverrun("DATA_2AB305", x);
    }
}

// CODE_2AB315 ($2AB315; line 97763).
void BGTilemapBuffer::CODE_2AB315() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AB329));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AB32D));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA97A();
    Sep(0x10);
}

// CODE_2AB331 ($2AB331; line 97780).
void BGTilemapBuffer::CODE_2AB331() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AB345));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AB349));
    Sta(0x04);
    Sep(0x20);
    CODE_2AA9CB();
    Sep(0x10);
}

// CODE_2AB34D ($2AB34D; line 97797).
void BGTilemapBuffer::CODE_2AB34D() {
    Rep(0x10);
    Ldx(0x00);
    LdaImm(0x1A);
    CODE_2A8CD9();
    LdaImm(0x1E);
    CODE_2A8CEE();
    Inx();
    LdaImm(0x1D);
    CODE_2A8CD9();
    LdaImm(0x21);
    CODE_2A8CEE();
    Sep(0x10);
}

// CODE_2AB369 ($2AB369; line 97812).
void BGTilemapBuffer::CODE_2AB369() {
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(kDATA_2AB399));
    Sta(0x02);
    LdaImm(static_cast<uint16_t>(kDATA_2AB39D));
    Sta(0x04);
    Lda(0x00);
    Pha();
    Sep(0x20);
    CODE_2AA9CB();
    Rep(0x20);
    Pla();
    Ina();
    Ina();
    Sta(0x00);
    And(0x000F);
    if (!Z()) goto CODE_2AB391;
    Lda(0x00);
    Clc();
    Adc(0x01A0);
    Sta(0x00);
CODE_2AB391:
    Sep(0x20);
    CODE_2AA9CB();
    Sep(0x10);
}

// CODE_2AB3A1 ($2AB3A1; line 97847): background $20; with $0213 set it starts
// over as background $05.
void BGTilemapBuffer::CODE_2AB3A1() {
    Lda(0x0213);
    if (Z()) goto CODE_2AB3B1;
    LdaImm(0x05);
    Sta(0x0350);
    Sep(0x10);
    Plb();
    SMB3_BufferBGTilemap_Main(); return;
CODE_2AB3B1:
    Rep(0x10);
    LdaImm(0x10);
    Sta(0x00);
    Stz(0x01);
    LdaImm(0x08);
    Sta(0x02);
    CODE_2AB3DF();
    LdaImm(0x01);
    Sta(0x00);
    Stz(0x01);
    LdaImm(0x08);
    Sta(0x02);
    CODE_2AB3DF();
    LdyImm(0x01B0);
    LdxImm(0x0000);
    LdaImm(0x01);
    Xba();
    LdaImm(0xAF);
    Mvn(0x7F, 0x7F);
    Sep(0x10);
    Plb();
}

// CODE_2AB3DF ($2AB3DF; line 97880).
void BGTilemapBuffer::CODE_2AB3DF() {
CODE_2AB3DF:
    Ldx(0x00);
CODE_2AB3E1:
    LdaImm(0x01);
    CODE_2A8CD9();
    Rep(0x20);
    Txa();
    Clc();
    Adc(0x0020);
    Tax();
    Sep(0x20);
    Cpx(0x01B0);
    if (!C()) goto CODE_2AB3E1;
    IncM(0x00);
    IncM(0x00);
    DecM(0x02);
    if (!Z()) goto CODE_2AB3DF;
}

// CODE_2AB3FE ($2AB3FE; line 97901): background $22.
void BGTilemapBuffer::CODE_2AB3FE() {
    Sep(0x10);
    LdxImm(0xF0);
    LdaImm(0x29);
    Sta(0x00);
    CODE_2A9924();
    LdxImm(0x00);
    LdaImm(0x2A);
    Sta(0x00);
    CODE_2AB003();
    LdaImm(0x2A);
    Sta(0x00);
    CODE_2AB003();
    LdxImm(0x10);
    LdaImm(0x32);
    Sta(0x00);
    CODE_2AB003();
    LdaImm(0x32);
    Sta(0x00);
    CODE_2AB003();
CODE_2AB429:
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_2AB439;
    CODE_2A8E54();
    DATA_2AB43B();
    goto CODE_2AB429;
CODE_2AB439:
    Plb();
}

// DATA_2AB43B ($2AB43B; line 97934): the `JSR (DATA_2AB43B,x)` table.
void BGTilemapBuffer::DATA_2AB43B() {
    switch (x >> 1) {
        case 0: CODE_2AB08B(); return;
        case 1: CODE_2AB0DD(); return;
        case 2: CODE_2AB441(); return;
        default: DispatchOverrun("DATA_2AB43B", x);
    }
}

// CODE_2AB441 ($2AB441; line 97939).
void BGTilemapBuffer::CODE_2AB441() {
CODE_2AB441:
    Ldx(0x00);
    Ldy(0xDA);
    Lda(kDATA_2AB472 + y);
    CODE_2A8D03();
    Inx();
CODE_2AB44C:
    Ldy(0xDB);
    Lda(kDATA_2AB476 + y);
    Cmp(0xFF);
    if (Z()) goto CODE_2AB45D;
    CODE_2A8D03();
    Inx();
    IncM(0xDB);
    goto CODE_2AB44C;
CODE_2AB45D:
    LdaImm(0x06);
    CODE_2A8D03();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    IncM(0xDA);
    IncM(0xDB);
    DecM(0xD8);
    if (!Z()) goto CODE_2AB441;
}

} // namespace Games::SMB3
