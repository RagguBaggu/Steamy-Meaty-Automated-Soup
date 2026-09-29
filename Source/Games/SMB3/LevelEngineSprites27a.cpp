// The level engine's routines, $278000-$27A49C (M5, the sprites; see
// LevelEngine.h): the sprite engine's spine -- CODE_278000 (the block
// bumps' tile and stripe updates), CODE_278500 (the scroll sprites: the
// autoscroll and its movement tables), the extended-sprite slot finders and
// the shared sprite helpers, CODE_278FC1 (the per-frame sprite loop),
// SMB3_ProcessNormalSprites_Main and its per-status handlers (init, normal,
// kicked, carried, stunned, killed, ...), the sprite-to-player and
// sprite-to-sprite contact, the OAM slot allocator and the off-screen checks,
// and the four per-sprite-ID dispatchers.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. From CODE_2794B7 on this region sits one
// byte below its labels' names.
//
// The per-sprite-ID dispatches (`JMP [$0000]` through a `dl` table) switch
// on the ID and cover the IDs whose target is in LevelEngineRoutines.inc,
// directly or at the same address under another entry's name; the rest
// stop at Untranslated().

#include "Games/SMB3/LevelEngine.h"

#include <cstdio>

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_218200 = 0x218200;
constexpr uint32_t kDATA_21821E = 0x21821E;
constexpr uint32_t kDATA_21823C = 0x21823C;
constexpr uint32_t kDATA_21824C = 0x21824C;
constexpr uint32_t kDATA_21825C = 0x21825C;
constexpr uint32_t kDATA_21844D = 0x21844D;
constexpr uint32_t kDATA_218450 = 0x218450;
constexpr uint32_t kDATA_218458 = 0x218458;
constexpr uint32_t kDATA_218462 = 0x218462;
constexpr uint32_t kDATA_218490 = 0x218490;
constexpr uint32_t kDATA_2184BE = 0x2184BE;
constexpr uint32_t kDATA_2184C4 = 0x2184C4;
constexpr uint32_t kDATA_2184C6 = 0x2184C6;
constexpr uint32_t kDATA_2184C8 = 0x2184C8;
constexpr uint32_t kDATA_2184CA = 0x2184CA;
constexpr uint32_t kDATA_2184CE = 0x2184CE;
constexpr uint32_t kDATA_2184D0 = 0x2184D0;
constexpr uint32_t kDATA_2184DC = 0x2184DC;
constexpr uint32_t kDATA_2184E6 = 0x2184E6;
constexpr uint32_t kDATA_2184F8 = 0x2184F8;
constexpr uint32_t kDATA_218588 = 0x218588;
constexpr uint32_t kDATA_218595 = 0x218595;
constexpr uint32_t kDATA_2185AF = 0x2185AF;
constexpr uint32_t kDATA_2185B4 = 0x2185B4;
constexpr uint32_t kDATA_2186AB = 0x2186AB;
constexpr uint32_t kDATA_21AAD0 = 0x21AAD0;
constexpr uint32_t kDATA_21AB57 = 0x21AB57;
constexpr uint32_t kDATA_21AC0B = 0x21AC0B;
constexpr uint32_t kDATA_21AD70 = 0x21AD70;
constexpr uint32_t kDATA_21AD84 = 0x21AD84;
constexpr uint32_t kDATA_21ADCA = 0x21ADCA;
constexpr uint32_t kDATA_21AE38 = 0x21AE38;
constexpr uint32_t kDATA_21AE78 = 0x21AE78;
constexpr uint32_t kDATA_21AF56 = 0x21AF56;
constexpr uint32_t kDATA_21AF6E = 0x21AF6E;
constexpr uint32_t kDATA_21AF8B = 0x21AF8B;
constexpr uint32_t kDATA_21AF8E = 0x21AF8E;
constexpr uint32_t kDATA_21AF90 = 0x21AF90;
constexpr uint32_t kDATA_21AFA2 = 0x21AFA2;
constexpr uint32_t kDATA_21AFA7 = 0x21AFA7;
constexpr uint32_t kDATA_21AFAB = 0x21AFAB;
constexpr uint32_t kDATA_21AFB1 = 0x21AFB1;
constexpr uint32_t kDATA_21AFB3 = 0x21AFB3;
constexpr uint32_t kDATA_21AFB5 = 0x21AFB5;
constexpr uint32_t kDATA_21AFB9 = 0x21AFB9;
constexpr uint32_t kDATA_21AFBD = 0x21AFBD;
constexpr uint32_t kDATA_21AFBF = 0x21AFBF;
constexpr uint32_t kDATA_21AFC1 = 0x21AFC1;
constexpr uint32_t kDATA_21AFC3 = 0x21AFC3;
constexpr uint32_t kDATA_21AFCE = 0x21AFCE;
constexpr uint32_t kDATA_21AFD9 = 0x21AFD9;
constexpr uint32_t kDATA_21AFDB = 0x21AFDB;
constexpr uint32_t kDATA_21AFDD = 0x21AFDD;
constexpr uint32_t kDATA_21AFDF = 0x21AFDF;
constexpr uint32_t kDATA_21AFE1 = 0x21AFE1;
constexpr uint32_t kDATA_21AFE3 = 0x21AFE3;
constexpr uint32_t kDATA_21AFE5 = 0x21AFE5;
constexpr uint32_t kDATA_21AFE7 = 0x21AFE7;
constexpr uint32_t kDATA_21AFED = 0x21AFED;
constexpr uint32_t kDATA_21AFFB = 0x21AFFB;
constexpr uint32_t kDATA_21B00A = 0x21B00A;
constexpr uint32_t kDATA_21B010 = 0x21B010;
constexpr uint32_t kDATA_21B016 = 0x21B016;
constexpr uint32_t kDATA_21B01E = 0x21B01E;
constexpr uint32_t kDATA_21B047 = 0x21B047;
constexpr uint32_t kDATA_21B0FB = 0x21B0FB;
constexpr uint32_t kDATA_21B1AF = 0x21B1AF;
constexpr uint32_t kDATA_21B263 = 0x21B263;
constexpr uint32_t kDATA_21B317 = 0x21B317;
constexpr uint32_t kDATA_21B3CB = 0x21B3CB;
constexpr uint32_t kDATA_21B47F = 0x21B47F;
constexpr uint32_t kDATA_21B48E = 0x21B48E;
constexpr uint32_t kSMB3_AutoScrollMovementRepeatTable = 0x21835F;
constexpr uint32_t kSMB3_AutoScrollMovementsTable = 0x218271;
constexpr uint32_t kSMB3_SpikeMap16TilePerTileset = 0x21AF3A;
// Bank $27.
constexpr uint32_t kDATA_278081 = 0x278081;
constexpr uint32_t kDATA_27852D = 0x27852D;
constexpr uint32_t kDATA_279120 = 0x279120;
constexpr uint32_t kDATA_279767 = 0x279766;
constexpr uint32_t kDATA_279D95 = 0x279D94;
constexpr uint32_t kDATA_27AA5F = 0x27AA5E;
// Bank $28.
constexpr uint32_t kDATA_288438 = 0x288438;
constexpr uint32_t kSMB3_NorSprStatus01_Init_NormalSpriteInitPointers = 0x288000;
constexpr uint32_t kSMB3_NorSprStatus02_Normal_NormalSpriteMainPointers = 0x28821C;

// The message for a per-sprite-ID dispatch that reaches an ID outside the
// unit.
const char* IdMessage(const char* table, unsigned id) {
    static thread_local char message[96];
    std::snprintf(message, sizeof message, "%s entry for sprite ID $%02X (not in the unit)", table, id);
    return message;
}

} // namespace

// CODE_278000 ($278000; line 61725): the level loop's drawing call -- points
// $2E at the Map16 page of the block a bump changed ($0528-$052B), then (with
// $0564 set) its update.
void LevelEngine::CODE_278000() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_278037;
    Lda(0x052B);
    Ldy(0x052A);
    CODE_209F86();
    Sta(0x052B);
    Sty(0x052A);
    Lda(kDATA_21823C + y);
    Sta(0x2E);
    Lda(kDATA_21824C + y);
    Sta(0x2F);
    Lda(0x052B);
    And(0xF0);
    Sta(0x05);
    Lda(0x0529);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x05);
    Sta(0x04);
    LdaImm(0x00);
    Sta(0x06);
    if (Z()) goto CODE_278073;
CODE_278037:
    Lda(0x0528);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + x);
    Sta(0x2F);
    Stz(0x06);
    Lda(0x052A);
    if (Z()) goto CODE_27804F;
    IncM(0x2F);
CODE_27804F:
    Lda(0x052B);
    And(0xF0);
    Sta(0x05);
    Lda(0x0529);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x05);
    Sta(0x04);
    Lda(0x052A);
    if (!Z()) goto CODE_27806F;
    Lda(0x052B);
    And(0xF0);
    Cmp(0xF0);
    if (!Z()) goto CODE_278073;
CODE_27806F:
    LdaImm(0x01);
    Sta(0x06);
CODE_278073:
    Lda(0x0564);
    if (!Z()) goto CODE_278079;
    return;
CODE_278079:
    CODE_27807D();
}

// CODE_27807D ($27807D; line 61791): the block update by $0564's kind.
void LevelEngine::CODE_27807D() {
    const uint8_t index = ExecutePtrAbsolute(kDATA_278081);
    switch (index) {
        case 0: CODE_278144(); return;
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9:
        case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
            CODE_2780B3(); return;
        case 19: CODE_278145(); return;
        case 20: CODE_2781B5(); return;
        case 21: case 22: case 23: case 24: CODE_278216(); return;
        default: DispatchOverrun("DATA_278081", index);
    }
}

// CODE_2780B3 ($2780B3; line 61825): kinds 1-18: write the bumped block's new
// Map16 tile and its eight-byte tile buffer at $036E, and the VRAM address at
// $036C.
void LevelEngine::CODE_2780B3() {
    Ldx(0x0564);
    Dex();
    Ldy(0x04);
    Lda(kDATA_2184E6 + x);
    StaLongY(0x2E);
    Txa();
    Asl();
    Asl();
    Asl();
    Tax();
    LdyImm(0x00);
CODE_2780C5:
    Lda(kDATA_2184F8 + x);
    Sta(0x036E + y);
    Inx();
    Iny();
    Cpy(0x08);
    if (!Z()) goto CODE_2780C5;
    Lda(0x05);
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Pha();
    And(0x0F);
    Ldy(0x06);
    if (Z()) goto CODE_2780E7;
    Ldy(0x052A);
    if (Z()) goto CODE_2780E7;
    Ora(0x08);
CODE_2780E7:
    Sta(0x036C);
    Lda(0x0528);
    Lsr();
    if (!C()) goto CODE_2780F8;
    Lda(0x036C);
    Ora(0x04);
    Sta(0x036C);
CODE_2780F8:
    Pla();
    And(0xF0);
    Sta(0x01);
    Lda(0x0529);
    Lsr();
    Lsr();
    Lsr();
    OraM(0x01);
    Sta(0x036D);
    LdaImm(0x00);
    Sta(0x0564);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) { CODE_278144(); return; }
    Rep(0x20);
    Lda(0x06);
    Pha();
    Lda(0x052A);
    Xba();
    And(0xFF00);
    Lsr();
    Lsr();
    Sta(0x06);
    Lda(0x036C);
    Xba();
    Sec();
    SbcM(0x06);
    And(0x0BFF);  // #$0BFF
    Xba();
    Sta(0x036C);
    Pla();
    Sta(0x06);
    Sep(0x20);
    Lda(0x052A);
    And(0x01);
    if (Z()) { CODE_278144(); return; }
    Lda(0x036C);
    Eor(0x08);
    Sta(0x036C);
    CODE_278144();
}

// CODE_278144 ($278144; line 61903).
void LevelEngine::CODE_278144() {
}

// CODE_278145 ($278145; line 61908): kind 19: two $42 tiles and a 13-byte
// stripe (DATA_218588).
void LevelEngine::CODE_278145() {
    LdaImm(0x00);
    Sta(0x0564);
    Ldy(0x04);
    LdaImm(0x42);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    if (!C()) goto CODE_278159;
    IncM(0x2F);
CODE_278159:
    LdaImm(0x42);
    StaLongY(0x2E);
    Rep(0x10);
    LdyImm(0x0000);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
CODE_278165:
    Lda(kDATA_218588 + y);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Inx();
    Iny();
    Cpy(0x000D);
    if (!Z()) goto CODE_278165;
    Sep(0x10);
    Lda(0x05);
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Pha();
    And(0x0F);
    Ldy(0x06);
    if (Z()) goto CODE_278185;
    Ora(0x08);
CODE_278185:
    Rep(0x10);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Sta(StripeImageUploadTable::LowByte(0x03) + x);
    Pla();
    And(0xF0);
    Sta(0x01);
    Lda(0x0529);
    Lsr();
    Lsr();
    Lsr();
    OraM(0x01);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    Clc();
    Adc(0x01);
    Sta(StripeImageUploadTable::HighByte(0x03) + x);
    Rep(0x20);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x000C);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Sep(0x30);
}

// CODE_2781B5 ($2781B5; line 61971): kind 20: tiles $86/$87 and a 26-byte
// stripe (DATA_218595).
void LevelEngine::CODE_2781B5() {
    LdaImm(0x00);
    Sta(0x0564);
    Ldy(0x04);
    LdaImm(0x86);
    StaLongY(0x2E);
    Iny();
    LdaImm(0x87);
    StaLongY(0x2E);
    LdxImm(0x00);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Rep(0x20);
CODE_2781CC:
    Lda(kDATA_218595 + x);
    Sta(StripeImageUploadTable::LowByte(0x00) + y);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpx(0x1A);
    if (!Z()) goto CODE_2781CC;
    Sep(0x20);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x05);
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Pha();
    And(0x0F);
    Ldy(0x06);
    if (Z()) goto CODE_2781F0;
    Ora(0x08);
CODE_2781F0:
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Sta(StripeImageUploadTable::LowByte(0x06) + x);
    Pla();
    And(0xF0);
    Sta(0x01);
    Lda(0x0529);
    Lsr();
    Lsr();
    Lsr();
    OraM(0x01);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    Clc();
    Adc(0x20);
    Sta(StripeImageUploadTable::HighByte(0x06) + x);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x1A);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_278216 ($278216; line 62027): kinds 21-24: a 2x2 block's stripe
// (DATA_2185B4) and tiles.
void LevelEngine::CODE_278216() {
    LdxImm(0x00);
    Lda(0x0564);
    Cmp(0x15);
    if (!Z()) goto CODE_278229;
    Ldy(0x04);
    LdaLongY(0x2E);
    Cmp(0x96);
    if (Z()) goto CODE_27822F;
    if (!Z()) goto CODE_27822E;
CODE_278229:
    Sec();
    Sbc(0x16);
    Tax();
    Inx();
CODE_27822E:
    Inx();
CODE_27822F:
    Ldy(kDATA_2185AF + x);
    Stx(0x0A);
    Rep(0x30);
    Tya();
    And(0x00FF);
    Tay();
    Sep(0x20);
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x31);
    Sta(0x00);
CODE_278244:
    Lda(kDATA_2185B4 + y);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Inx();
    Iny();
    DecM(0x00);
    if (!Z()) goto CODE_278244;
    Sep(0x10);
    Lda(0x0A);
    Asl();
    Asl();
    Sta(0x0A);
    LdaImm(0x00);
    Sta(0x02);
    CODE_27825C();
}

// CODE_27825C ($27825C; line 62070): one row of CODE_278216's block (runs
// twice).
void LevelEngine::CODE_27825C() {
    Lda(0x04);
    And(0xF0);
    Ldy(0x06);
    if (Z()) goto CODE_278267;
    Clc();
    Adc(0x10);
CODE_278267:
    Sta(0x05);
    Lda(0x04);
    And(0x0F);
    Asl();
    Sta(0x07);
    Lda(0x05);
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Pha();
    And(0x03);
    Ldy(0x06);
    if (Z()) goto CODE_278281;
    Ora(0x08);
CODE_278281:
    Sta(0x08);
    Lda(0x0528);
    Lsr();
    if (!C()) goto CODE_27828F;
    Lda(0x08);
    Ora(0x04);
    Sta(0x08);
CODE_27828F:
    LdxImm(0x00);
    Lda(0x02);
    if (Z()) goto CODE_278297;
    LdxImm(0x18);
CODE_278297:
    Rep(0x30);
    Txa();
    And(0x00FF);
    Clc();
    AdcM(Ram::Global_StripeImageUploadIndexLo);
    Tax();
    Sep(0x20);
    Pla();
    And(0xF0);
    OraM(0x07);
    Pha();
    Lda(0x08);
    And(0x08);
    if (Z()) goto CODE_2782CA;
    Pla();
    Cmp(0x40);
    if (C()) goto CODE_2782C5;
    Pha();
    DecM(0x08);
    Lda(0x08);
    And(0x08);
    if (!Z()) goto CODE_2782C4;
    Lda(0x08);
    And(0x03);
    Sta(0x08);
CODE_2782C4:
    Pla();
CODE_2782C5:
    Sec();
    Sbc(0x40);
    goto CODE_2782CB;
CODE_2782CA:
    Pla();
CODE_2782CB:
    Sta(0x03);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    Clc();
    Adc(0x20);
    Sta(StripeImageUploadTable::HighByte(0x06) + x);
    Lda(0x08);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Sta(StripeImageUploadTable::LowByte(0x06) + x);
    Sep(0x10);
    Ldy(0x04);
    Ldx(0x0A);
    Lda(kDATA_2186AB + x);
    StaLongY(0x2E);
    Iny();
    Lda(kDATA_2186AB + 0x01 + x);
    StaLongY(0x2E);
    Lda(0x04);
    Clc();
    Adc(0x10);
    Sta(0x04);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    IncM(0x0A);
    IncM(0x0A);
    IncM(0x02);
    Lda(0x02);
    Cmp(0x02);
    if (Z()) goto CODE_27830B;
    CODE_27825C();
    return;
CODE_27830B:
    Rep(0x20);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x0030);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Sep(0x20);
    Stz(0x0564);
    IncM(0x037B);
}

// CODE_278500 ($278500; line 62223): the scroll sprite (the level loop's
// `scroll` call): freeze the timer while the player changes size, then the
// autoscroll by type.
void LevelEngine::CODE_278500() {
    Lda(Ram::Level_Player_SmokePuffAnimationTimer);
    OraM(Ram::Level_Player_SizeChangeAnimationTimer);
    OraM(0x9C);
    if (Z()) goto CODE_278517;
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Cmp(0x13);
    if (!C()) goto CODE_278516;
    LdaImm(0x80);
    Sta(Ram::Level_FreezeTimeLimitFlag);
CODE_278516:
    return;
CODE_278517:
    Sta(Ram::Level_FreezeTimeLimitFlag);
    Lda(0x1A09);
    if (Z()) goto CODE_278522;
    DecM(0x1A09);
CODE_278522:
    CODE_278526();
}

// CODE_278526 ($278526; line 62245): the scroll sprite by ID (DATA_27852D).
void LevelEngine::CODE_278526() {
    Lda(Ram::Level_ScrollSpr_SpriteID);
    const uint8_t index = ExecutePtrAbsolute(kDATA_27852D);
    switch (index) {
        case 0: case 1: CODE_27855A(); return;
        case 2: CODE_27888F(); return;
        case 3: CODE_27876F(); return;
        case 4: CODE_278723(); return;
        case 5: CODE_27882D(); return;
        default: DispatchOverrun("DATA_27852D", index);
    }
}

// CODE_278539 ($278539; line 62259): cycle $07C9 through DATA_2184BE every
// six frames.
void LevelEngine::CODE_278539() {
    DecM(0x1A67);
    if (!N()) goto CODE_278559;
    LdaImm(0x05);
    Sta(0x1A67);
    IncM(0x1A66);
    Lda(0x1A66);
    Cmp(0x06);
    if (!C()) goto CODE_278552;
    LdaImm(0x00);
    Sta(0x1A66);
CODE_278552:
    Tay();
    Lda(kDATA_2184BE + y);
    Sta(0x07C9);
CODE_278559:
    return;
}

// CODE_27855A ($27855A; line 62279): IDs 0-1: the autoscroll's movement
// script (the tables at SMB3_AutoScrollMovementsTable) and the player pushed
// along with it.
void LevelEngine::CODE_27855A() {
    LdxImm(0x00);
    CODE_278922();
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Cmp(0x11);
    if (!Z()) goto CODE_27856B;
    Pha();
    CODE_278539();
    Pla();
CODE_27856B:
    Cmp(0x0E);
    if (!Z()) goto CODE_278572;
    CODE_27886A();
CODE_278572:
    CODE_278697();
    Lda(0x1A09);
    Lsr();
    if (C()) goto CODE_2785B9;
    Pha();
    CODE_278920();
    Pla();
    if (!Z()) goto CODE_2785B9;
    Lda(0x1A08);
    if (Z()) goto CODE_27858A;
    CODE_278614();
    return;
CODE_27858A:
    Lda(0x1A05);
    if (!Z()) goto CODE_2785E8;
CODE_27858F:
    Stx(0xDA);
    Ldx(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Lda(Ram::Level_ScrollSpr_MovementIndex);
    CmpM(kDATA_27AA5F + 0x01 + x);
    Php();
    Txy();
    Ldx(0xDA);
    Plp();
    if (!Z()) goto CODE_2785C4;
    Cpy(0x13);
    if (!C()) goto CODE_2785A9;
    RorM(Ram::Level_FreezeTimeLimitFlag);
CODE_2785A9:
    LdaImm(0x00);
    Sta(Ram::Level_AutoscrollLayerXSpeed);
    Lda(kDATA_21825C + y);
    if (!Z()) goto CODE_2785BA;
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    Sta(Ram::Level_AutoscrollLayerSubXPos);
CODE_2785B9:
    return;
CODE_2785BA:
    Sta(0x1A04);
    LdaImm(0xFF);
    Sta(0x1A05);
    if (!Z()) goto CODE_2785DF;
CODE_2785C4:
    IncM(Ram::Level_ScrollSpr_MovementIndex);
    Ldy(Ram::Level_ScrollSpr_MovementIndex);
    Lda(kSMB3_AutoScrollMovementsTable + y);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    if (Z()) goto CODE_27860E;
    Sta(0x1A04);
    Ldy(Ram::Level_ScrollSpr_MovementIndex);
    Lda(kSMB3_AutoScrollMovementRepeatTable + y);
    Sta(0x1A05);
CODE_2785DF:
    Ldy(0x1A04);
    Lda(kDATA_218458 + y);
    Sta(0x1A06);
CODE_2785E8:
    Ldy(0x1A04);
    Lda(0x1A06);
    CmpM(kDATA_218458 + 0x01 + y);
    if (!Z()) goto CODE_278603;
    Lda(kDATA_218458 + y);
    Sta(0x1A06);
    Lda(0x1A05);
    if (N()) goto CODE_278603;
    DecM(0x1A05);
    if (Z()) goto CODE_27858F;
CODE_278603:
    IncM(0x1A06);
    Ldy(0x1A06);
    Lda(kDATA_218490 + y);
    if (!Z()) goto CODE_278611;
CODE_27860E:
    Lda(kSMB3_AutoScrollMovementRepeatTable + y);
CODE_278611:
    Sta(0x1A08);
    CODE_278614();
}

// CODE_278614 ($278614; line 62373): step the autoscroll speeds and the Layer
// 3 parallax rows.
void LevelEngine::CODE_278614() {
    DecM(0x1A08);
    Lda(0x1A05);
    if (Z()) goto CODE_278624;
    Ldy(0x1A06);
    Lda(kDATA_218462 + y);
    if (!N()) goto CODE_27862A;
CODE_278624:
    Ldy(Ram::Level_ScrollSpr_MovementIndex);
    Lda(kSMB3_AutoScrollMovementsTable + y);
CODE_27862A:
    Pha();
    Lsr();
    Lsr();
    And(0x03);
    Tay();
    Lda(kDATA_21844D + y);
    Clc();
    AdcM(Ram::Level_AutoscrollLayerXSpeed);
    Sta(Ram::Level_AutoscrollLayerXSpeed);
    Pla();
    And(0x03);
    Tay();
    Lda(kDATA_21844D + y);
    Clc();
    AdcM(Ram::Level_AutoscrollLayerYSpeed);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    LdaImm(0x04);
    Sta(0x1A09);
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x03);
    if (!Z()) goto CODE_278659;
    Ldx(Ram::Global_CurrentWorld);
    goto CODE_278660;
CODE_278659:
    LdxImm(0x08);
    Cmp(0x04);
    if (Z()) goto CODE_278660;
    return;
CODE_278660:
    Lda(0x0351);
    Ina();
    Ina();
    CmpM(kDATA_218450 + x);
    if (!C()) goto CODE_27866D;
    AndM(kDATA_218450 + x);
CODE_27866D:
    Sta(0x0351);
    Lda(0x0350);
    Cmp(0x23);
    if (Z()) goto CODE_27867B;
    CODE_29D356();
CODE_27867B:
    Rep(0x20);
    Lda(0x0212);
    Sta(Ram::Level_AirshipLayer3BGParallaxRow4XPosLo);
    Lsr();
    Sta(Ram::Level_AirshipLayer3BGParallaxRow3XPosLo);
    Lsr();
    Sta(Ram::Level_AirshipLayer3BGParallaxRow2XPosLo);
    Lsr();
    Sta(Ram::Level_AirshipLayer3BGParallaxRow1XPosLo);
    Sep(0x20);
    LdaImm(0x07);
    Sta(0x0427);
}

// CODE_278697 ($278697; line 62442): keep the player inside the autoscrolling
// screen.
void LevelEngine::CODE_278697() {
    LdaImm(0x01);
    Sta(0x05FC);
    Ldy(0xA6);
    if (!Z()) goto CODE_2786BC;
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Cmp(0x13);
    if (!C()) goto CODE_2786B8;
    LdaImm(0x04);
    Sta(0x0427);
    Lda(Ram::Level_Player_YPosHi);
    Cmp(0x01);
    if (!Z()) goto CODE_2786B8;
    Lda(Ram::Level_Player_YPosLo);
    Cmp(0x70);
    if (C()) goto CODE_2786B9;
CODE_2786B8:
    Iny();
CODE_2786B9:
    Sty(0x1A14);
CODE_2786BC:
    LdaImm(0x0F);
    Sec();
    SbcM(Ram::Level_Player_OnScreenXPos);
    if (C()) goto CODE_2786CA;
    Lda(Ram::Level_Player_OnScreenXPos);
    Sec();
    Sbc(0xE0);
    if (!C()) goto CODE_2786E5;
CODE_2786CA:
    Lda(Ram::Level_AutoscrollLayerXSpeed);
    EorM(Ram::Level_Player_XSpeed);
    if (N()) goto CODE_2786D4;
    Stz(0x074E);
CODE_2786D4:
    Lda(Ram::Level_AutoscrollLayerXSpeed);
    Clc();
    SbcM(Ram::Level_Player_XSpeed);
    EorM(Ram::Level_Player_OnScreenXPos);
    if (N()) goto CODE_2786F6;
    Lda(Ram::Level_AutoscrollLayerXSpeed);
    Sta(Ram::Level_Player_XSpeed);
    goto CODE_2786F6;
CODE_2786E5:
    Lda(0x1A14);
    if (!Z()) goto CODE_2786F6;
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(0x1A12);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_2786F6;
    IncM(0x43);
CODE_2786F6:
    Lda(Ram::Level_AutoscrollLayerXSpeed);
    Asl();
    Rol();
    And(0x01);
    Sta(0x1A07);
    Lda(Ram::Level_Player_XSpeed);
    if (Z()) { CODE_278722(); return; }
    EorM(Ram::Level_AutoscrollLayerXSpeed);
    if (N()) { CODE_278722(); return; }
    LdyImm(0x00);
    Lda(0x1A12);
    if (Z()) { CODE_278722(); return; }
    if (!N()) goto CODE_278713;
    Dey();
CODE_278713:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    Tya();
    AdcM(0x43);
    Sta(0x43);
    LdaImm(0x00);
    Sta(0x074E);
    CODE_278722();
}

// CODE_278722 ($278722; line 62519): RTS.
void LevelEngine::CODE_278722() {
}

// CODE_278723 ($278723; line 62524): scroll sprite ID 4.
void LevelEngine::CODE_278723() {
    Lda(0x1A04);
    if (!Z()) goto CODE_27873C;
    Lda(0x0216);
    Cmp(0xEF);
    if (!Z()) { CODE_278722(); return; }
    Lda(0x0216);
    Sta(Ram::Level_AutoscrollLayerYPosLo);
    IncM(0x1A04);
    LdaImm(0x20);
    if (!Z()) goto CODE_278756;
CODE_27873C:
    Lda(0x1A09);
    if (Z()) goto CODE_278744;
    CODE_2787B8();
    return;
CODE_278744:
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    Cmp(0x0D);
    if (Z()) goto CODE_27876C;
    Cmp(0x0F);
    if (!Z()) goto CODE_278759;
    LdaImm(0x09);  // #!Define_SMAS_Sound0063_BulletShoot
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x20);
CODE_278756:
    Sta(0x1A09);
CODE_278759:
    CODE_278920();
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_27876C;
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    Cmp(0xF8);
    if (Z()) goto CODE_27876C;
    DecM(Ram::Level_AutoscrollLayerYSpeed);
CODE_27876C:
    CODE_2787C0();
}

// CODE_27876F ($27876F; line 62565): scroll sprite ID 3: the vertical scroll
// back and forth.
void LevelEngine::CODE_27876F() {
    Lda(0x1A09);
    if (!Z()) { CODE_2787B8(); return; }
    CODE_278920();
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_27878F;
    Ldy(Ram::Level_ScrollSpr_ScrollDirection);
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    CmpM(kDATA_2184C8 + y);
    if (Z()) goto CODE_27878F;
    Clc();
    AdcM(kDATA_2184C6 + y);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
CODE_27878F:
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Asl();
    OraM(Ram::Level_ScrollSpr_ScrollDirection);
    Tay();
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    CmpM(kDATA_2184CA + y);
    if (!Z()) { CODE_2787C0(); return; }
    LdaImm(0x00);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    Lda(Ram::Level_ScrollSpr_ScrollDirection);
    Eor(0x01);
    Sta(Ram::Level_ScrollSpr_ScrollDirection);
    if (Z()) goto CODE_2787B3;
    LdaImm(0x09);  // #!Define_SMAS_Sound0063_BulletShoot
    Sta(Ram::Global_SoundCh3);
CODE_2787B3:
    LdaImm(0x20);
    Sta(0x1A09);
    CODE_2787B8();
}

// CODE_2787B8 ($2787B8; line 62598).
void LevelEngine::CODE_2787B8() {
    And(0x01);
    EorM(Ram::Level_AutoscrollLayerYPosLo);
    Sta(Ram::Level_AutoscrollLayerYPosLo);
    CODE_2787C0();
}

// CODE_2787C0 ($2787C0; line 62602): the vertical autoscroll's tail: the
// player's Map16 tile against the spike tiles (CODE_27A4C7 hurts).
void LevelEngine::CODE_2787C0() {
    LdaImm(0x01);
    Sta(0x058B);
    LdaImm(0x81);
    CODE_2787C7();
}

// CODE_2787C7 ($2787C7; line 62606).
void LevelEngine::CODE_2787C7() {
    Sta(0x0427);
    LdaImm(0x06);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_2787D2;
    LdaImm(0x12);
CODE_2787D2:
    AdcM(Ram::Level_Player_YPosLo);
    And(0xF0);
    Sta(0x08);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    And(0x01);
    Sta(0x02);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x08);
    Sta(0x09);
    Lda(Ram::Level_Player_XPosHi);
    Adc(0x00);
    Asl();
    Tay();
    Lda(kDATA_218200 + y);
    Sta(0x00);
    Lda(kDATA_218200 + 0x01 + y);
    Clc();
    AdcM(0x02);
    Sta(0x01);
    Lda(0x09);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x08);
    Tay();
    LdaImm(0x7E);
    Sta(0x02);
    LdaLongY(0x00);
    Sta(0x00);
    Ldy(0x0560);
    Lda(kDATA_21AF56 + y);
    CmpM(0x00);
    if (Z()) goto CODE_278823;
    Lda(kSMB3_SpikeMap16TilePerTileset + y);
    Cmp(0xFF);
    if (Z()) goto CODE_278827;
    Sec();
    SbcM(0x00);
    Cmp(0x02);
    if (C()) goto CODE_278827;
CODE_278823:
    CODE_27A4C7();
CODE_278827:
    LdaImm(0x81);
    Sta(0x05FC);
}

// CODE_27882D ($27882D; line 62665): scroll sprite ID 5: between
// DATA_2184D0's limits.
void LevelEngine::CODE_27882D() {
    CODE_278920();
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_278848;
    Ldy(Ram::Level_ScrollSpr_ScrollDirection);
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    CmpM(kDATA_2184CE + y);
    if (Z()) goto CODE_278848;
    Clc();
    AdcM(kDATA_2184C6 + y);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
CODE_278848:
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Asl();
    OraM(Ram::Level_ScrollSpr_ScrollDirection);
    Tay();
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    CmpM(kDATA_2184D0 + y);
    if (!Z()) goto CODE_278860;
    Lda(Ram::Level_ScrollSpr_ScrollDirection);
    Eor(0x01);
    Sta(Ram::Level_ScrollSpr_ScrollDirection);
CODE_278860:
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Cmp(0x04);
    if (!C()) { CODE_27886A(); return; }
    CODE_2787C0();
}

// CODE_27886A ($27886A; line 62694): the player against the autoscroll's
// floor ($0584).
void LevelEngine::CODE_27886A() {
    LdyImm(0x00);
    LdaImm(0x00);
    CODE_2787C7();
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) goto CODE_27888E;
    Tay();
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_278881;
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_278881;
    Iny();
CODE_278881:
    Lda(Ram::Level_Player_OnScreenYPos);
    CmpM(kDATA_2184C4 + y);
    Tay();
    Ror();
    Cpy(0x80);
    Ror();
    Sta(0x0584);
CODE_27888E:
    return;
}

// CODE_27888F ($27888F; line 62719): scroll sprite ID 2.
void LevelEngine::CODE_27888F() {
    IncM(0x1A13);
    LdaImm(0x00);
    Sta(Ram::Level_AutoscrollLayerXSpeed);
    Sta(0x1A12);
    Lda(0x1A04);
    Cmp(0x05);
    if (C()) goto CODE_278918;
    Rep(0x20);
    Lda(0x0565);
    And(0x0003);
    if (!Z()) goto CODE_2788AE;
    IncM(0x02CE);
CODE_2788AE:
    Lda(0x0565);
    And(0x0003);
    if (!Z()) goto CODE_2788B9;
    DecM(0x02CC);
CODE_2788B9:
    Sep(0x20);
    LdaImm(0x08);
    Sta(Ram::Level_AutoscrollLayerXSpeed);
    LdaImm(0xF8);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    Lda(0x1A13);
    Lsr();
    if (!C()) goto CODE_2788CE;
    IncM(0x1A12);
CODE_2788CE:
    Lda(0x05FF);
    if (!Z()) goto CODE_2788EC;
    if (!C()) goto CODE_27891D;
    IncM(Ram::Level_AutoscrollLayerXPosLo);
    if (!Z()) goto CODE_2788DD;
    IncM(Ram::Level_AutoscrollLayerXPosHi);
CODE_2788DD:
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    if (!Z()) goto CODE_2788E7;
    IncM(0x1A04);
    if (!Z()) goto CODE_278910;
CODE_2788E7:
    DecM(Ram::Level_AutoscrollLayerYPosLo);
    if (C()) goto CODE_27891D;
CODE_2788EC:
    Lsr();
    Lsr();
    Lda(0x1A04);
    Rol();
    Tay();
    Lda(Ram::Level_AutoscrollLayerXPosLo);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_AutoscrollLayerXPosLo);
    if (!C()) goto CODE_278901;
    IncM(Ram::Level_AutoscrollLayerXPosHi);
CODE_278901:
    And(0xF0);
    CmpM(kDATA_2184DC + y);
    if (!Z()) goto CODE_27891D;
    Sta(Ram::Level_AutoscrollLayerXPosLo);
    LdaImm(0xEF);
    Sta(Ram::Level_AutoscrollLayerYPosLo);
CODE_278910:
    Ldy(0x05FF);
    Iny();
    Cpy(0x04);
    if (!C()) goto CODE_27891A;
CODE_278918:
    LdyImm(0x00);
CODE_27891A:
    Sty(0x05FF);
CODE_27891D:
    CODE_278697();
}

// CODE_278920 ($278920; line 62795): move both autoscroll axes (X = 1, then
// 0).
void LevelEngine::CODE_278920() {
    LdxImm(0x01);
    CODE_278922();
}

// CODE_278922 ($278922; line 62797): move the autoscroll's axis X by its
// speed.
void LevelEngine::CODE_278922() {
    Lda(Ram::Level_AutoscrollLayerXSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_AutoscrollLayerSubXPos + x);
    Sta(Ram::Level_AutoscrollLayerSubXPos + x);
    Php();
    Php();
    LdyImm(0x00);
    Lda(Ram::Level_AutoscrollLayerXSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_278942;
    Ora(0xF0);
    Dey();
CODE_278942:
    Plp();
    Pha();
    AdcM(Ram::Level_AutoscrollLayerXPosLo + x);
    Sta(Ram::Level_AutoscrollLayerXPosLo + x);
    Tya();
    AdcM(Ram::Level_AutoscrollLayerXPosHi + x);
    Sta(Ram::Level_AutoscrollLayerXPosHi + x);
    Pla();
    Plp();
    Adc(0x00);
    Sta(0x1A12);
}

// CODE_278A17 ($278A17; line 62853): the timer counting into the score at the
// goal.
void LevelEngine::CODE_278A17() {
    Rep(0x20);
    Lda(0x02E3);
    if (Z()) goto CODE_278A61;
    Cmp(0x0010);
    if (Z()) goto CODE_278A28;
    DecM(0x02E3);
    goto CODE_278A61;
CODE_278A28:
    Sep(0x20);
    LdyImm(0x01);
    Lda(Ram::Level_TimerHundreds);
    OraM(Ram::Level_TimerTens);
    if (!Z()) goto CODE_278A35;
    Iny();
CODE_278A35:
    OraM(Ram::Level_TimerOnes);
    if (Z()) goto CODE_278A64;
    Tya();
    Tax();
    Lda(kDATA_21AF8B + x);
    Sta(Ram::Global_PointsToGiveLo);
CODE_278A42:
    DecM(Ram::Level_TimerHundreds + x);
    if (!N()) goto CODE_278A4F;
    LdaImm(0x09);
    Sta(Ram::Level_TimerHundreds + x);
    Dex();
    if (!N()) goto CODE_278A42;
CODE_278A4F:
    Ldx(0x9B);
    Lda(Reg::APUPort3);
    And(0x7F);
    Cmp(0x4B);  // #!Define_SMAS_Sound0063_AddTimerToScore
    if (Z()) goto CODE_278A5F;
    LdaImm(0x4B);  // #!Define_SMAS_Sound0063_AddTimerToScore
    Sta(Ram::Global_SoundCh3);
CODE_278A5F:
    LdaImm(0x01);
CODE_278A61:
    Sep(0x20);
    return;
CODE_278A64:
    LdaImm(0x4C);  // #!Define_SMAS_Sound0063_FinishAddTimerToScore
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x00);
    Sta(0x02E3);
    Sta(0x02E4);
}

// SMB3_FindFreeExtendedSpriteSlot_FixedPriority ($278A72; line 62908): find a
// free extended-sprite slot from 5 down; carry set when none is free.
void LevelEngine::SMB3_FindFreeExtendedSpriteSlot_FixedPriority() {
    LdyImm(0x05);
    SMB3_FindFreeExtendedSpriteSlot_VariablePriority();
}

// SMB3_FindFreeExtendedSpriteSlot_VariablePriority ($278A74; line 62911): the
// same from Y down.
void LevelEngine::SMB3_FindFreeExtendedSpriteSlot_VariablePriority() {
Loop:  // the anonymous `-`
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) { CODE_278A7E(); return; }
    Dey();
    if (!N()) goto Loop;
    CODE_278A7C();
}

// CODE_278A7C ($278A7C; line 62917).
void LevelEngine::CODE_278A7C() {
    Sec();
}

// CODE_278A7E ($278A7E; line 62921).
void LevelEngine::CODE_278A7E() {
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) { CODE_278A7C(); return; }
    Clc();
}

// CODE_278A86 ($278A86; line 62929).
void LevelEngine::CODE_278A86() {
    Pha();
    Tya();
    Tax();
    Pla();
    CODE_278A8A();
}

// CODE_278A8A ($278A8A; line 62934).
void LevelEngine::CODE_278A8A() {
    Clc();
    Adc(0x05);
    CODE_278A94();
    Ldx(0x9B);
}

// CODE_278A94 ($278A94; line 62941): spawn score-popup sprite A at the sprite
// in slot X.
void LevelEngine::CODE_278A94() {
    Pha();
    Sty(0x0E);
    CODE_278ADB();
    Pla();
    Sta(0x079F + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sec();
    Sbc(0x0010);
    if (!N()) goto CODE_278AB2;
    LdaImm(0x0005);
CODE_278AB2:
    Cmp(0x00C0);
    if (!C()) goto CODE_278ABA;
    LdaImm(0x00C0);
CODE_278ABA:
    Sep(0x20);
    Sta(0x07A9 + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Sta(0x07AE + y);
    Xba();
    Sta(0x0251 + y);
    LdaImm(0x30);
    Sta(0x07A4 + y);
    Ldy(0x0E);
}

// CODE_278ADB ($278ADB; line 62981): find a free score-popup slot (4 down).
void LevelEngine::CODE_278ADB() {
    LdyImm(0x04);
CODE_278ADD:
    Lda(0x079F + y);
    if (Z()) goto CODE_278AE7;
    Dey();
    if (!N()) goto CODE_278ADD;
    LdyImm(0x04);
CODE_278AE7:
    return;
}

// CODE_278B28 ($278B28; line 63032): the sprite's response to its ground tile
// ($1F76).
void LevelEngine::CODE_278B28() {
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) { CODE_278B47(); return; }
    Lda(0x1F76);
    Sec();
    Sbc(0x34);
    Cmp(0x02);
    if (C()) { CODE_278B47(); return; }
    Tay();
    Lda(0x5F + x);
    AdcM(kDATA_21AF8E + y);
    Sta(0x5F + x);
    Lda(0x44 + x);
    AdcM(kDATA_21AF90 + y);
    Sta(0x44 + x);
    CODE_278B47();
}

// CODE_278B47 ($278B47; line 63048).
void LevelEngine::CODE_278B47() {
}

// CODE_278B48 ($278B48; line 63053).
void LevelEngine::CODE_278B48() {
    Lda(Ram::Level_PSwitchTimer);
    if (!Z()) { CODE_278B47(); return; }
    Lda(0x1F76);
    Sec();
    Sbc(0x34);
    Cmp(0x02);
    if (C()) { CODE_278B47(); return; }
    Tay();
    Lda(kDATA_21AF8E + y);
    LdyImm(0xFF);
    EorM(0x8C + x);
    if (N()) goto CODE_278B63;
    LdyImm(0x01);
CODE_278B63:
    Sty(0x07B5);
}

// CODE_278B67 ($278B67; line 63073): the sprite's ground tile, again from
// $1F76.
void LevelEngine::CODE_278B67() {
    Lda(0xA7 + x);
    if (!N()) goto CODE_278B84;
    Lda(0x71 + x);
    Sec();
    SbcM(0x0543);
    And(0xF0);
    Clc();
    Adc(0x01);
    Clc();
    AdcM(0x0543);
    Sta(0x71 + x);
    LdaImm(0x00);
    Adc(0x00);
    Sta(0x56 + x);
    goto CODE_278B8E;
CODE_278B84:
    Lda(0x71 + x);
    And(0xF0);
    Clc();
    AdcM(0x06B3);
    Sta(0x71 + x);
CODE_278B8E:
    LdaImm(0x00);
    Sta(0x9E + x);
}

// CODE_278B93 ($278B93; line 63105): the sprite against the level (A = $FF).
void LevelEngine::CODE_278B93() {
    LdaImm(0xFF);
    if (!Z()) { CODE_278B9D(); return; }
    LdaImm(0x08);
    if (!Z()) { CODE_278B9D(); return; }
    CODE_278B9B();
}

// CODE_278B9B ($278B9B; line 63113): the sprite against the level (the
// gravity's entry).
void LevelEngine::CODE_278B9B() {
    LdaImm(0x04);
    CODE_278B9D();
}

// CODE_278B9D ($278B9D; line 63115): the sprite against the level: the floor,
// the walls and the ceiling probes, setting $A7,x's touched bits.
void LevelEngine::CODE_278B9D() {
    Pha();
    Cpx(0x05);
    if (!Z()) goto CODE_278BAA;
    Lda(0x1A4F + x);
    if (Z()) goto CODE_278BAA;
    DecM(0x1A4F + x);
CODE_278BAA:
    Lda(0xA7 + x);
    Sta(0x1CEF);
    LdaImm(0x00);
    Sta(0xA7 + x);
    Sta(0x06B3);
    Sta(0x07B5);
    CODE_278CF3();
    Pla();
    Sta(0x00);
    Ldy(0x064F);
    Lda(0x064C);
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_278BD6;
    LdaImm(0x01);
    Ldy(0x8C + x);
    if (!N()) goto CODE_278BD2;
    Asl();
CODE_278BD2:
    OraM(0xA7 + x);
    Sta(0xA7 + x);
CODE_278BD6:
    Ldy(0x064E);
    Lda(0x9E + x);
    if (!N()) goto CODE_278BFB;
    Lda(0x0563);
    if (Z()) goto CODE_278BEC;
    Lda(0x064B);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) goto CODE_278BFA;
    if (C()) goto CODE_278BF4;
CODE_278BEC:
    Lda(0x064B);
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_278BFA;
CODE_278BF4:
    Lda(0xA7 + x);
    Ora(0x08);
    Sta(0xA7 + x);
CODE_278BFA:
    return;
CODE_278BFB:
    Lda(0x064B);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (C()) goto CODE_278C06;
    CODE_278CB1();
    return;
CODE_278C06:
    Ldy(0x0563);
    if (!Z()) goto CODE_278C0E;
    CODE_278C9D();
    return;
CODE_278C0E:
    Cmp(0xA8);
    if (Z()) goto CODE_278C22;
    Cmp(0xAA);
    if (Z()) goto CODE_278C22;
    Cmp(0x37);
    if (Z()) goto CODE_278C22;
    Cmp(0xAB);
    if (Z()) goto CODE_278C22;
    Cmp(0xF9);
    if (!Z()) goto CODE_278C25;
CODE_278C22:
    CODE_278CD4();
    return;
CODE_278C25:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0x0F);
    Sta(0x00);
    Lda(0x0F);
    And(0x0F);
    Sta(0x0F);
    Ldy(0x060D);
    Lda(kDATA_21AD70 + y);
    Cmp(0x80);
    if (!Z()) goto CODE_278C3E;
    CODE_278CB1();
    return;
CODE_278C3E:
    Tya();
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(0x0F);
    Tay();
    Lda(kDATA_21AC0B + y);
    And(0x0F);
    Sta(0x01);
    Lda(0x00);
    Cmp(0x0C);
    if (C()) goto CODE_278C58;
    CmpM(0x01);
    if (!C()) { CODE_278CB1(); return; }
CODE_278C58:
    Lda(0x01);
    Sta(0x06B3);
    Lda(0xA7 + x);
    Ora(0x04);
    Sta(0xA7 + x);
    Ldy(0x060D);
    Lda(0x8C + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    if (!Z()) goto CODE_278C70;
    LdaImm(0x01);
CODE_278C70:
    Cmp(0x08);
    if (!C()) goto CODE_278C76;
    Ora(0xF0);
CODE_278C76:
    Ldx(kDATA_21AD70 + y);
    Cpx(0x00);
    if (!Z()) goto CODE_278C80;
    LdxImm(0x00);
    Txa();
CODE_278C80:
    Cpx(0x00);
    if (!N()) goto CODE_278C88;
    SMB3_UnnecessaryInvertARt_Main();
CODE_278C88:
    Stx(0x00);
    Ldx(0x9B);
    Sta(0x07B6 + x);
    Lda(0x00);
    Ldy(0x8C + x);
    if (!N()) goto CODE_278C99;
    SMB3_UnnecessaryInvertARt_Main();
CODE_278C99:
    Sta(0x07B5);
}

// CODE_278C9D ($278C9D; line 63260).
void LevelEngine::CODE_278C9D() {
    Lda(0x058B);
    if (!Z()) goto CODE_278CAA;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0x0F);
    CmpM(0x00);
    if (C()) goto CODE_278CB0;
CODE_278CAA:
    Lda(0xA7 + x);
    Ora(0x04);
    Sta(0xA7 + x);
CODE_278CB0:
    return;
}

// CODE_278CB1 ($278CB1; line 63274).
void LevelEngine::CODE_278CB1() {
    Lda(0x0563);
    if (Z()) goto CODE_278CD3;
    LdyImm(0x00);
    Lda(0x07B6 + x);
    if (Z()) goto CODE_278CD3;
    if (!N()) goto CODE_278CC0;
    Dey();
CODE_278CC0:
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Tya();
    AdcM(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(0x00);
    Sta(0x07B6 + x);
    CODE_278B93();
CODE_278CD3:
    return;
}

// CODE_278CD4 ($278CD4; line 63295).
void LevelEngine::CODE_278CD4() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) goto CODE_278CF2;
    Cmp(0x04);
    if (Z()) goto CODE_278CF2;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0xF0);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    CODE_278B93();
CODE_278CF2:
    return;
}

// CODE_278CF3 ($278CF3; line 63315): the sprite's wall probes.
void LevelEngine::CODE_278CF3() {
    LdyImm(0x6C);
    CODE_278E13();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Sta(0x00);
    Tay();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x64);  // #!Define_SMB3_SpriteID_NorSpr064_WaterHoppingRedCheepCheep
    if (!Z()) goto CODE_278D12;
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0xF0);
    if (!Z()) goto CODE_278D12;
    LdaImm(0x80);
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
CODE_278D12:
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (C()) goto CODE_278D66;
    LdxImm(0x00);
    Cmp(0xD7);
    if (Z()) goto CODE_278D38;
    Cmp(0xE0);
    if (Z()) goto CODE_278D38;
    Cmp(0xE1);
    if (Z()) goto CODE_278D38;
    Lda(0x0560);
    Asl();
    Asl();
    Clc();
    AdcM(0x00);
    Tay();
    Lda(kDATA_21AD84 + y);
    CmpM(Ram::Global_CurrentlyProcessedMap16TileLo);
    if (C()) goto CODE_278D38;
    Inx();
CODE_278D38:
    Txa();
    Ldx(0x9B);
    CmpM(0x06B7 + x);
    if (Z()) goto CODE_278D63;
    Pha();
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Ldy(0x00);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    Pla();
    if (C()) goto CODE_278D63;
    Pha();
    Lda(0x1FE1 + x);
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Pla();
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    Pla();
    if (C()) goto CODE_278D63;
    Pha();
    CODE_278F34();
    Pla();
CODE_278D63:
    Sta(0x06B7 + x);
CODE_278D66:
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Sta(0x1FE1 + x);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B0FB + y);
    And(0xF0);
    Lsr();
    Pha();
    Tay();
    Lda(0x9E + x);
    if (!N()) goto CODE_278D7C;
    Iny();
    Iny();
CODE_278D7C:
    CODE_278E13();
    Sta(0x1F76);
    Sta(0x064B);
    Pha();
    Lda(0x0560);
    Cmp(0x02);
    if (!Z()) goto CODE_278DA0;
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0x49);
    if (Z()) goto CODE_278D98;
    Cmp(0x4A);
    if (!Z()) goto CODE_278DA0;
CODE_278D98:
    IncM(0x06EB + x);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_278DA0:
    Pla();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Sta(0x064E);
    Tay();
    Lda(0x1F7B);
    Sta(0x0F);
    Lda(0x0563);
    if (Z()) goto CODE_278DD6;
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) goto CODE_278DD6;
    Pha();
    Tya();
    Asl();
    Tax();
    Lda(kDATA_21AAD0 + x);
    Sta(0x02);
    Lda(kDATA_21AAD0 + 0x01 + x);
    Sta(0x03);
    Pla();
    Sec();
    SbcM(Ram::Global_Map16FloorTileAttributeTable + y);
    Tay();
    LdaIndY(0x02);
    Sta(0x060D);
    Ldx(0x9B);
CODE_278DD6:
    LdaImm(0x00);
    Sta(0x1F77);
    Pla();
    Cmp(0x08);
    if (!Z()) goto CODE_278DF5;
    Ldy(0x0563);
    if (Z()) goto CODE_278DF5;
    Pha();
    Lda(0x1CEF);
    And(0x04);
    Tay();
    Pla();
    Cpy(0x00);
    if (Z()) goto CODE_278DF5;
    LdyImm(0x68);
    goto CODE_278DFA;
CODE_278DF5:
    Tay();
    Iny();
    Iny();
    Iny();
    Iny();
CODE_278DFA:
    Lda(0x8C + x);
    if (N()) goto CODE_278E00;
    Iny();
    Iny();
CODE_278E00:
    CODE_278E13();
    Sta(0x1F77);
    Sta(0x064C);
    Asl();
    Rol();
    Rol();
    And(0x03);
    Sta(0x064F);
}

// CODE_278E13 ($278E13; line 63481): the Map16 tile at the sprite plus offset
// Y (DATA_21ADCA).
void LevelEngine::CODE_278E13() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_278E1B;
    CODE_278EEB();
    return;
CODE_278E1B:
    Lda(0x058B);
    if (Z()) goto CODE_278E42;
    Lda(0x71 + x);
    Clc();
    AdcM(kDATA_21ADCA + y);
    Sec();
    SbcM(0x0543);
    Cmp(0xA0);
    if (!C()) goto CODE_278E42;
    Sbc(0x10);
    And(0xF0);
    Sta(0x1F79);
    Lda(0xA7 + x);
    Ora(0x80);
    Sta(0xA7 + x);
    LdaImm(0x01);
    Sta(0x1F78);
    goto CODE_278E5A;
CODE_278E42:
    Lda(0x71 + x);
    Clc();
    AdcM(kDATA_21ADCA + y);
    And(0xF0);
    Sta(0x1F79);
    Lda(0x56 + x);
    Adc(0x00);
    Sta(0x1F78);
    if (Z()) goto CODE_278E63;
    Cmp(0x02);
    if (C()) { CODE_278ECD(); return; }
CODE_278E5A:
    Pha();
    Lda(0x1F79);
    Cmp(0xB0);
    Pla();
    if (C()) { CODE_278ECD(); return; }
CODE_278E63:
    And(0x01);
    Sta(0x02);
    Lda(0x5F + x);
    AdcM(kDATA_21ADCA + 0x01 + y);
    Sta(0x1F7B);
    Lda(0x44 + x);
    Adc(0x00);
    Sta(0x1F7A);
    Cmp(0x10);
    if (C()) { CODE_278ECD(); return; }
    Phx();
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x00);
    Lda(kDATA_218200 + 0x01 + x);
    AdcM(0x02);
    Sta(0x01);
    Lda(kDATA_21821E + x);
    Sta(0xD8);
    Lda(kDATA_21821E + 0x01 + x);
    AdcM(0x02);
    Sta(0xD9);
    LdaImm(0x7E);
    Sta(0x02);
    Sta(0xDA);
    Plx();
    Lda(0x1F7B);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x1F79);
    Tay();
    CODE_278EA9();
}

// CODE_278EA9 ($278EA9; line 63559): read the tile at [$D8],y through the
// tileset's remap.
void LevelEngine::CODE_278EA9() {
    LdaLongY(0xD8);
    if (Z()) goto CODE_278EC5;
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xDB);
    Lda(kDATA_21AB57 + 0x01 + x);
    Sta(0xDC);
    LdaLongY(0x00);
    Tay();
    LdaIndY(0xDB);
    Plx();
    goto CODE_278EC7;
CODE_278EC5:
    LdaLongY(0x00);
CODE_278EC7:
    SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main();
    // BRA CODE_278ECF (inside CODE_278ECD):
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
}

// CODE_278ECD ($278ECD; line 63582): no tile (off the level): 0.
void LevelEngine::CODE_278ECD() {
    LdaImm(0x00);
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
}

// CODE_278EEA ($278EEA; line 63607).
void LevelEngine::CODE_278EEA() {
}

// CODE_278EEB ($278EEB; line 63612): the same in a vertical level.
void LevelEngine::CODE_278EEB() {
    Lda(0x71 + x);
    Clc();
    AdcM(kDATA_21ADCA + y);
    And(0xF0);
    Sta(0x1F79);
    Sta(0x02);
    Lda(0x56 + x);
    Adc(0x00);
    Sta(0x1F78);
    Cmp(0x10);
    if (C()) { CODE_278ECD(); return; }
    Adc(0x20);
    Sta(0x01);
    Lda(0x44 + x);
    Sta(0x1F7A);
    Lda(0x5F + x);
    Clc();
    AdcM(kDATA_21ADCA + 0x01 + y);
    Sta(0x1F7B);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Sta(0x00);
    Rep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x2000);
    Sta(0xD8);
    Sep(0x20);
    LdaImm(0x7E);
    Sta(0x02);
    Sta(0xDA);
    LdyImm(0x00);
    CODE_278EA9();
}

// CODE_278F34 ($278F34; line 63652): the sprite entering water: the splash.
void LevelEngine::CODE_278F34() {
    LdaImm(0x02);
    Sta(0x00);
    Lda(0x1A4F + x);
    if (!Z()) { CODE_278EEA(); return; }
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x1F);  // #!Define_SMB3_SpriteID_NorSpr01F_VineHead
    if (Z()) goto CODE_278FC0;
    Lda(0x9E + x);
    if (N()) goto CODE_278F5B;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x62);  // #!Define_SMB3_SpriteID_NorSpr062_Blooper
    if (Z()) goto CODE_278FC0;
    Cmp(0x6A);  // #!Define_SMB3_SpriteID_NorSpr06A_LaunchingBlooperNanny
    if (Z()) goto CODE_278FC0;
    Cmp(0x61);  // #!Define_SMB3_SpriteID_NorSpr061_FollowingBlooperNanny
    if (Z()) goto CODE_278FC0;
    LdaImm(0x00);
    Sta(0x9E + x);
CODE_278F5B:
    LdyImm(0x02);
    IncM(0x1A72);
    Lda(0x1A72);
    And(0x01);
    Tay();
    Iny();
    LdaImm(0x01);
    Sta(Ram::Level_SplashSpr_DespawnTimer + y);
    Lsr();
    Sta(Ram::Level_SplashSpr_Table7E1F99 + y);
    Stz(0x01);
    Lda(0x56 + x);
    Xba();
    Lda(0x71 + x);
    Rep(0x20);
    Sec();
    Sbc(0x0004);
    And(0xFFF0);  // #$FFF0
    Clc();
    AdcM(0x00);
    Sep(0x20);
    Sta(Ram::Level_SplashSpr_YPosLo + y);
    Xba();
    Sta(Ram::Level_SplashSpr_YPosHi + y);
    Lda(0x5F + x);
    Sta(Ram::Level_SplashSpr_XPosLo + y);
    Lda(0x44 + x);
    Sta(Ram::Level_SplashSpr_XPosHi + y);
    Lda(0x9E + x);
    if (N()) goto CODE_278FC0;
    Lda(0x1F7F);
    if (!Z()) goto CODE_278FC0;
    LdaImm(0x80);
    Sta(0x1F7F);
    Lda(0x71 + x);
    Adc(0x06);
    Sta(0x1F87);
    Lda(0x56 + x);
    Adc(0x00);
    Sta(0x1F83);
    Lda(0x5F + x);
    Adc(0x04);
    Sta(0x1F8F);
    Lda(0x44 + x);
    Adc(0x00);
    Sta(0x1F8B);
CODE_278FC0:
    return;
}

// CODE_278FC1 ($278FC1; line 63723): the level loop's sprite call (`s1`): the
// debug no-damage toggle is skipped by its own JMP.
void LevelEngine::CODE_278FC1() {
    CODE_278FD3();
}

// CODE_278FD3 ($278FD3; line 63732): the generators, then every normal-sprite
// slot 7..0 (timers, the OAM slot, SMB3_ProcessNormalSprites_Main), then the
// block-bump queue.
void LevelEngine::CODE_278FD3() {
    Lda(0x1A45);
    if (Z()) goto CODE_278FDB;
    DecM(0x1A45);
CODE_278FDB:
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x06);
    if (!Z()) goto CODE_278FE6;
    LdaImm(0x4F);
    Sta(0x071E);
CODE_278FE6:
    Lda(Ram::Level_Player_DeathState);
    Cmp(0x03);
    if (!Z()) goto CODE_278FF4;
    Lda(0x071B);
    Cmp(0x52);
    if (!Z()) goto CODE_278FF4;
    return;
CODE_278FF4:
    Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
    Sta(Ram::Level_Player_CarryingSomethingFlag);
    Stz(Ram::Level_Player_ShowCarryingAnimationFlag);
    Stz(0x07BD);
    LdaImm(0xFF);
    Sta(0x07B3);
    SMB3_ProcessGeneratorSprite_Main();
    CODE_299A9A();
    DecM(0x055D);
    if (!N()) goto CODE_279017;
    LdaImm(0x07);
    Sta(0x055D);
CODE_279017:
    LdxImm(0x07);
CODE_279019:
    Stx(0x9B);
    Lda(0x9C);
    if (!Z()) goto CODE_27905A;
    Lda(Ram::Level_NorSpr_DecrementingTable7E0518 + x);
    if (Z()) goto CODE_279027;
    DecM(Ram::Level_NorSpr_DecrementingTable7E0518 + x);
CODE_279027:
    Lda(Ram::Level_NorSpr_DecrementingTable7E0520 + x);
    if (Z()) goto CODE_27902F;
    DecM(Ram::Level_NorSpr_DecrementingTable7E0520 + x);
CODE_27902F:
    Cpx(0x05);
    if (C()) goto CODE_27905A;
    Lda(Ram::Level_NorSpr_DecrementingTable7E06AB + x);
    if (Z()) goto CODE_27903B;
    DecM(Ram::Level_NorSpr_DecrementingTable7E06AB + x);
CODE_27903B:
    Lda(Ram::Level_NorSpr_DecrementingTable7E06A6 + x);
    if (Z()) goto CODE_27905A;
    Cmp(0x60);
    if (!C()) goto CODE_279057;
    LdaImm(0x01);
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Cpy(0x02);
    if (Z()) goto CODE_279057;
    Cpy(0x04);
    if (!Z()) goto CODE_279053;
    LdaImm(0x03);
CODE_279053:
    AndM(Ram::Global_FrameCounter);
    if (!Z()) goto CODE_27905A;
CODE_279057:
    DecM(Ram::Level_NorSpr_DecrementingTable7E06A6 + x);
CODE_27905A:
    Txa();
    Clc();
    AdcM(0x055D);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21AF6E + y);
    Sta(0xC6 + x);
    Sep(0x20);
    SlotHookCall(0, false);
    SMB3_ProcessNormalSprites_Main();
    CODE_27A5BC();
    SlotHookCall(0, true);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (!Z()) goto CODE_27907A;
    LdaImm(0xFF);
    Sta(0x0659 + x);
CODE_27907A:
    Dex();
    if (!N()) goto CODE_279019;
    Lda(0x05FD);
    if (Z()) goto CODE_279086;
    CODE_22F000();
CODE_279086:
    Lda(0x0350);
    Cmp(0x03);
    if (!Z()) goto CODE_279091;
    CODE_29D3C1();
CODE_279091:
    Lda(Ram::Level_Player_SomersaultJumpFlag);
    if (Z()) goto CODE_2790A7;
    Lda(Ram::Level_Player_IsSwimmingFlag);
    OraM(Ram::Level_Player_InQuicksandFlag);
    if (!Z()) goto CODE_2790A2;
    Lda(0xA6);
    if (!Z()) goto CODE_2790A7;
CODE_2790A2:
    LdaImm(0x00);
    Sta(Ram::Level_Player_SomersaultJumpFlag);
CODE_2790A7:
    Lda(0x0564);
    if (!Z()) goto CODE_2790DF;
    LdyImm(0x00);
    Lda(0x052E + y);
    if (!Z()) goto CODE_2790BF;
    Iny();
    Lda(0x052E + y);
    if (!Z()) goto CODE_2790BF;
    Iny();
    Lda(0x052E + y);
    if (Z()) goto CODE_2790DF;
CODE_2790BF:
    Sta(0x0564);
    Lda(0x0531 + y);
    Sta(0x0528);
    Lda(0x0534 + y);
    Sta(0x0529);
    Lda(0x0537 + y);
    Sta(0x052A);
    Lda(0x053A + y);
    Sta(0x052B);
    LdaImm(0x00);
    Sta(0x052E + y);
CODE_2790DF:
    Lda(0x0414);
    if (Z()) goto CODE_2790EA;
    Sta(0x055F);
    Stz(0x07BE);
CODE_2790EA:
    return;
}

// CODE_2790EB ($2790EB; line 63872).
void LevelEngine::CODE_2790EB() {
}

// SMB3_ProcessNormalSprites_Main ($2790EC; line 63876): one normal sprite
// (slot X), by its status (DATA_279120).
void LevelEngine::SMB3_ProcessNormalSprites_Main() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) { CODE_2790EB(); return; }
    Cmp(0x08);
    if (Z()) goto CODE_27910D;
    LdyImm(0x04);
CODE_2790F7:
    Lda(Ram::Level_NorSpr_SpriteID + x);
    CmpM(kDATA_21AFA2 + y);
    if (C()) goto CODE_279102;
    Dey();
    if (!Z()) goto CODE_2790F7;
CODE_279102:
    Sty(0xDE);
    Iny();
    Sec();
    SbcM(kDATA_21AFA2 - 0x01 + y);
    Sta(0x0418);
    Tay();
CODE_27910D:
    CODE_27A995();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    const uint8_t index = ExecutePtrAbsolute(kDATA_279120);
    switch (index) {
        case 0: CODE_279B7C(); return;
        case 1: SMB3_NorSprStatus01_Init_Main(); return;
        case 2: SMB3_NorSprStatus02_Normal_Main(); return;
        case 3: CODE_2791E8(); return;
        case 4: SMB3_NorSprStatus04_Carried_Main(); return;
        case 5: CODE_2793E1(); return;
        case 6: CODE_27974B(); return;
        case 7: CODE_279810(); return;
        case 8: CODE_279132(); return;
        default: DispatchOverrun("DATA_279120", index);
    }
}

// CODE_279132 ($279132; line 63916): status 8: the puff of smoke
// (DATA_21AFA7's tiles), erased when $0518 runs out.
void LevelEngine::CODE_279132() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_27913A;
    CODE_27980D();
    return;
CODE_27913A:
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (Z()) goto CODE_279143;
    CODE_2791E7();
    return;
CODE_279143:
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(OAMBuffer::XDisp(0x00) + y);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Sta(OAMBuffer::XDisp(0x03) + y);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x02) + y);
    Sta(OAMBuffer::YDisp(0x03) + y);
    Rep(0x20);
    Lda(0x0518 + x);
    And(0x00FF);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(kDATA_21AFA7 + x);
    Sta(OAMBuffer::Tile(0x00) + y);
    Sta(OAMBuffer::Tile(0x01) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x02) + y);
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(0x0565);
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Ora(0x22);
    Sta(OAMBuffer::Prop(0x00) + y);
    Sta(OAMBuffer::Prop(0x02) + y);
    Eor(0xC0);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Lda(OAMBuffer::Prop(0x00) + y);
    And(0x80);
    if (Z()) goto CODE_2791B8;
    Lda(OAMBuffer::Tile(0x00) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x02) + y);
    Sta(OAMBuffer::Tile(0x00) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x02) + y);
CODE_2791B8:
    Lda(OAMBuffer::Prop(0x01) + y);
    And(0x80);
    if (Z()) goto CODE_2791CD;
    Lda(OAMBuffer::Tile(0x01) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x03) + y);
    Sta(OAMBuffer::Tile(0x01) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x03) + y);
CODE_2791CD:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x00) + y);
    Sta(OAMTileSizeBuffer::Slot(0x01) + y);
    Sta(OAMTileSizeBuffer::Slot(0x02) + y);
    Sta(OAMTileSizeBuffer::Slot(0x03) + y);
    Sep(0x30);
    Ldx(0x9B);
    CODE_2791E7();
}

// CODE_2791E7 ($2791E7; line 64002).
void LevelEngine::CODE_2791E7() {
}

// CODE_2791E8 ($2791E8; line 64007): status 3: stunned (a shell) -- gravity,
// the ground, kicking.
void LevelEngine::CODE_2791E8() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x10);
    if (Z()) goto CODE_2791FD;
    LdaImm(0x10);
    Sta(0x06A6 + x);
    LdaImm(0x07);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_2791FD:
    Lda(0x9C);
    if (!Z()) goto CODE_27924E;
    CODE_279887(); if (Unwound()) return;
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_279237;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_279237;
    Pha();
    CODE_278B67();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Php();
    if (!N()) goto CODE_279220;
    SMB3_UnnecessaryInvertARt_Main();
CODE_279220:
    Lsr();
    Plp();
    if (!N()) goto CODE_279228;
    SMB3_UnnecessaryInvertARt_Main();
CODE_279228:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Pla();
    Lsr();
    Lsr();
    SMB3_UnnecessaryInvertARt_Main();
    Cmp(0xFE);
    if (C()) goto CODE_279237;
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_279237:
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_279241;
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_279241:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_27924B;
    CODE_279906();
CODE_27924B:
    CODE_279917();
CODE_27924E:
    CODE_279394();
    CODE_279251();
}

// CODE_279251 ($279251; line 64063).
void LevelEngine::CODE_279251() {
    CODE_279BE0();
    CODE_279254();
}

// CODE_279254 ($279254; line 64065).
void LevelEngine::CODE_279254() {
    LdaImm(0x02);
    Sta(0x0669 + x);
    Lda(0x1FF9 + x);
    if (Z()) { CODE_27926F(); return; }
    CODE_22C964();
    CODE_279262();
}

// CODE_279262 ($279262; line 64071).
void LevelEngine::CODE_279262() {
    Lda(0x06A6 + x);
    Cmp(0x60);
    if (C()) goto CODE_27926E;
    And(0x07);
    Sta(0x06AB + x);
CODE_27926E:
    return;
}

// CODE_27926F ($27926F; line 64080): the stunned sprite waking up.
void LevelEngine::CODE_27926F() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x50);  // #!Define_SMB3_SpriteID_NorSpr050_BobOmb
    if (Z()) goto CODE_27927A;
    Cmp(0x55);  // #!Define_SMB3_SpriteID_NorSpr055_WindupBobOmb
    if (!Z()) goto CODE_279282;
CODE_27927A:
    Lda(0xBD);
    Sta(0x0679 + x);
    CODE_279EA1();
    return;
CODE_279282:
    CODE_279EC0();
    CODE_27A9C0();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (!Z()) goto CODE_2792B3;
    Rep(0x10);
    Ldy(0xC6 + x);
    LdaImm(0x74);
    Sta(OAMBuffer::Tile(0x00) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x02) + y);
    LdaImm(0x76);
    Sta(OAMBuffer::Tile(0x01) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(OAMBuffer::Prop(0x01) + y);
    And(0xBF);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Sep(0x10);
    return;
CODE_2792B3:
    CODE_279262();
    Cpy(0x70);  // #!Define_SMB3_SpriteID_NorSpr070_BuzzyBeetle
    if (!Z()) goto CODE_2792DB;
    Ldy(0x0679 + x);
    if (N()) goto CODE_2792DA;
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(OAMBuffer::YDisp(0x00) + y);
    Clc();
    Adc(0x01);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x02) + y);
    Sta(OAMBuffer::YDisp(0x03) + y);
    Sep(0x10);
CODE_2792DA:
    return;
CODE_2792DB:
    Cpy(0x71);  // #!Define_SMB3_SpriteID_NorSpr071_Spiny
    if (Z()) goto CODE_2792DA;
    Lda(0x06A6 + x);
    Cmp(0x50);
    if (C()) goto CODE_2792DA;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(0x06A6 + x);
    AndM(kDATA_21AFAB + y);
    if (Z()) goto CODE_2792DA;
    LdaImm(0x01);
    Ldy(0x0679 + x);
    if (N()) goto CODE_2792FB;
    Lsr();
CODE_2792FB:
    Rep(0x30);
    Ldy(0xC6 + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(OAMBuffer::YDisp(0x00) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_27931D;
    Clc();
    AdcM(kDATA_21AFB1 + x);
    Cmp(0xC5);
    if (C()) goto CODE_279331;
    Sta(OAMBuffer::YDisp(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x06) + y);
CODE_27931D:
    Lda(OAMBuffer::YDisp(0x01) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_279331;
    Clc();
    AdcM(kDATA_21AFB1 + x);
    Sta(OAMBuffer::YDisp(0x05) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x07) + y);
CODE_279331:
    Lda(OAMBuffer::XDisp(0x00) + y);
    Sec();
    Sbc(0x03);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Sta(OAMBuffer::XDisp(0x06) + y);
    Lda(OAMBuffer::XDisp(0x01) + y);
    Clc();
    Adc(0x03);
    Sta(OAMBuffer::XDisp(0x05) + y);
    Sta(OAMBuffer::XDisp(0x07) + y);
    Lda(OAMBuffer::Tile(0x00) + y);
    And(0x80);
    Ora(0x26);
    Sta(OAMBuffer::Prop(0x04) + y);
    Sta(OAMBuffer::Prop(0x06) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x05) + y);
    Sta(OAMBuffer::Prop(0x07) + y);
    LdaImm(0xF8);
    Sta(OAMBuffer::Tile(0x04) + y);
    Sta(OAMBuffer::Tile(0x05) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x06) + y);
    Sta(OAMBuffer::Tile(0x07) + y);
    Rep(0x20);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(OAMTileSizeBuffer::Slot(0x00) + y);
    Sta(OAMTileSizeBuffer::Slot(0x04) + y);
    Lda(OAMTileSizeBuffer::Slot(0x01) + y);
    Sta(OAMTileSizeBuffer::Slot(0x05) + y);
    Lda(OAMTileSizeBuffer::Slot(0x02) + y);
    Sta(OAMTileSizeBuffer::Slot(0x06) + y);
    Lda(OAMTileSizeBuffer::Slot(0x03) + y);
    Sta(OAMTileSizeBuffer::Slot(0x07) + y);
    Ply();
    Sep(0x30);
    Ldx(0x9B);
}

// CODE_279394 ($279394; line 64227): the stunned sprite's drawing.
void LevelEngine::CODE_279394() {
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) goto CODE_2793E0;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_2793E0;
    CODE_27A43A();
    Txa();
    if (Z()) goto CODE_2793E0;
    Dex();
CODE_2793A9:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x10);
    if (Z()) goto CODE_2793DB;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_2793DB;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_2793DB;
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_2793DB;
    Ldy(0x9B);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    CmpM(Ram::Level_NorSpr_OnScreenXPos + y);
    LdyImm(0x00);
    if (!C()) goto CODE_2793D7;
    LdyImm(0x40);
CODE_2793D7:
    Tya();
    Sta(0x0679 + x);
CODE_2793DB:
    Dex();
    if (!N()) goto CODE_2793A9;
    Ldx(0x9B);
CODE_2793E0:
    return;
}

// CODE_2793E1 ($2793E1; line 64270): status 5: kicked -- moving, the walls,
// killing other sprites.
void LevelEngine::CODE_2793E1() {
    Lda(0x9C);
    if (Z()) goto CODE_2793E8;
    CODE_2794B7();
    return;
CODE_2793E8:
    SMB3_HandleNormalSpriteGravity_Main();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_27940B;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_279403;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFB3 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_279403:
    CODE_278B67();
    LdaImm(0x0C);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_27940B:
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) goto CODE_279414;
    CODE_27945B();
    return;
CODE_279414:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_279421;
    Cmp(0x06);
    if (!C()) goto CODE_279448;
    if (C()) goto CODE_279425;
CODE_279421:
    Cmp(0xE4);
    if (C()) goto CODE_279448;
CODE_279425:
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_279448;
    Lda(0x1F78);
    Sta(0x0C);
    Lda(0x1F79);
    Sta(0x0D);
    Lda(0x1F7A);
    Sta(0x0E);
    Lda(0x1F7B);
    Sta(0x0F);
    Lda(0x1F77);
    CODE_23D83B();
    Ldx(0x9B);
CODE_279448:
    LdaImm(0x01);  // #!Define_SMAS_Sound0060_HitHead
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (!Z()) goto CODE_279457;
    CODE_279A56();
    return;
CODE_279457:
    CODE_279906();
    CODE_27945B();
}

// CODE_27945B ($27945B; line 64331).
void LevelEngine::CODE_27945B() {
    CODE_279917();
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) { CODE_2794B7(); return; }
    CODE_27A6F0();
    if (!C()) { CODE_2794B7(); return; }
    LdaImm(0x13);  // #!Define_SMAS_Sound0060_Stomp1
    OraM(0x05F5 + y);
    Cmp(0x19);  // #!Define_SMAS_Sound0060_Stomp7
    if (!C()) goto CODE_27947A;
    Cmp(0x1B);  // #!Define_SMAS_Sound0060_Stomp8+$01
    if (C()) goto CODE_27947D;
    LdaImm(0x19);  // #!Define_SMAS_Sound0060_Stomp7
CODE_27947A:
    Sta(Ram::Global_SoundCh1);
CODE_27947D:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    LdaImm(0x10);
    if (!C()) goto CODE_279486;
    LdaImm(0xF0);
CODE_279486:
    Sta(Ram::Level_NorSpr_XSpeed + y);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Cmp(0x05);
    if (!Z()) goto CODE_2794A6;
    Lda(0x05F5 + y);
    CODE_278A8A();
    CODE_279527();
    Lda(Ram::Level_NorSpr_XSpeed + y);
    Asl();
    LdaImm(0x10);
    if (C()) goto CODE_2794A4;
    LdaImm(0xF0);
CODE_2794A4:
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_2794A6:
    Tya();
    Tax();
    CODE_279527();
    Ldx(0x9B);
    Lda(0x05F5 + x);
    IncM(0x05F5 + x);
    CODE_278A86();
    CODE_2794B7();
}

// CODE_2794B7 ($2794B6; line 64383).
void LevelEngine::CODE_2794B7() {
    CODE_279BE0();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (Z()) goto CODE_2794EE;
    Cmp(0x7A);  // #!Define_SMB3_SpriteID_NorSpr07A_GiantGreenKoopa
    if (C()) goto CODE_279522;
    Lda(0x0565);
    Lsr();
    And(0x03);
    Tay();
    Lda(0x0679 + x);
    And(0xBF);
    OraM(kDATA_21AFB5 + y);
    Sta(0x0679 + x);
    Lda(kDATA_21AFB9 + y);
    Sta(0x0669 + x);
    Tya();
    And(0x01);
    if (!Z()) goto CODE_2794E7;
    CODE_279EC0();
    goto CODE_2794EA;
CODE_2794E7:
    CODE_279EA1();
CODE_2794EA:
    CODE_27A9C0();
    return;
CODE_2794EE:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Sta(0x0769 + x);
    CODE_279EC0();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (!Z()) goto CODE_279521;
    Rep(0x10);
    Ldy(0xC6 + x);
    LdaImm(0x74);
    Sta(OAMBuffer::Tile(0x00) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x02) + y);
    LdaImm(0x76);
    Sta(OAMBuffer::Tile(0x01) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(OAMBuffer::Prop(0x01) + y);
    And(0xBF);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Sep(0x10);
CODE_279521:
    return;
CODE_279522:
    CODE_22C964();
}

// CODE_279527 ($279526; line 64444).
void LevelEngine::CODE_279527() {
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x1A47);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x1A48);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x027E);
    LdaImm(0x0A);
    Sta(0x1A46);
}

// CODE_279583 ($279582; line 64488).
void LevelEngine::CODE_279583() {
    Sta(0x07);
    Lda(0x1F78);
    Sta(0x0C);
    Lda(0x1F79);
    Sta(0x0D);
    Lda(0x1F7A);
    Sta(0x0E);
    Lda(0x1F7B);
    Sta(0x0F);
    Lda(0x07);
    CODE_23D83B();
    Ldx(0x9B);
}

// SMB3_NorSprStatus04_Carried_Main ($2795A1; line 64506): status 4: carried
// by the player.
void LevelEngine::SMB3_NorSprStatus04_Carried_Main() {
    Lda(Ram::Level_Player_DeathState);
    if (Z()) goto CODE_2795A9;
    CODE_27971F();
    return;
CODE_2795A9:
    CODE_279887(); if (Unwound()) return;
    Bit(Ram::Global_ControllerHold1);
    if (!V()) { CODE_2795B3(); return; }
    CODE_2795B0();
}

// CODE_2795B0 ($2795AF; line 64516).
void LevelEngine::CODE_2795B0() {
    CODE_279671();
}

// CODE_2795B3 ($2795B2; line 64519).
void LevelEngine::CODE_2795B3() {
    Lda(0x0571);
    if (!Z()) { CODE_2795B0(); return; }
    LdaImm(0x03);  // #!Define_SMAS_Sound0060_KickShell
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x0C);
    Sta(Ram::Level_Player_KickAnimationTimer);
    LdaImm(0x10);
    Sta(0x0520 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x50);  // #!Define_SMB3_SpriteID_NorSpr050_BobOmb
    if (Z()) goto CODE_2795D2;
    Cmp(0x55);  // #!Define_SMB3_SpriteID_NorSpr055_WindupBobOmb
    if (!Z()) goto CODE_2795F8;
CODE_2795D2:
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xE0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFC1 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    EorM(Ram::Level_Player_XSpeed);
    if (N()) goto CODE_2795F5;
    Lda(Ram::Level_Player_XSpeed);
    Sta(0x00);
    AslM(0x00);
    Ror();
    Clc();
    AdcM(kDATA_21AFBD + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_2795F5:
    CODE_279EA1();
    return;
CODE_2795F8:
    LdaImm(0x00);
    Sta(0x05F5 + x);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) goto CODE_27963F;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (Z()) goto CODE_279635;
    LdyImm(0x01);
    Lda(0xBD);
    if (!Z()) goto CODE_279613;
    LdyImm(0xFF);
CODE_279613:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_279635;
    LdaImm(0x05);
    CODE_278A94();
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27971F();
    return;
CODE_279635:
    LdyImm(0x00);
    Lda(0xBD);
    if (Z()) goto CODE_27963C;
    Iny();
CODE_27963C:
    CODE_279648();
    return;
CODE_27963F:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFBF + y);
    Sta(0xBD);
    CODE_279648();
}

// CODE_279648 ($279647; line 64594).
void LevelEngine::CODE_279648() {
    Lda(kDATA_21AFBD + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    EorM(Ram::Level_Player_XSpeed);
    if (N()) goto CODE_27965E;
    Lda(Ram::Level_Player_XSpeed);
    Sta(0x00);
    AslM(0x00);
    Ror();
    Clc();
    AdcM(kDATA_21AFBD + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_27965E:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) goto CODE_27966A;
    LdaImm(0x05);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_27966A:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27971F();
}

// CODE_279671 ($279670; line 64617).
void LevelEngine::CODE_279671() {
    LdaImm(0x01);
    Sta(Ram::Level_Player_ShowCarryingAnimationFlag);
    Lda(0x0571);
    if (Z()) goto CODE_27967F;
    LdyImm(0x0A);
    if (!Z()) goto CODE_27969C;
CODE_27967F:
    LdyImm(0x00);
    Lda(0xBD);
    if (!Z()) goto CODE_279686;
    Iny();
CODE_279686:
    Lda(0x1FF9 + x);
    if (Z()) goto CODE_279690;
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
CODE_279690:
    Lda(Ram::Level_Player_EnterVerticalPipeAnimationTimer);
    if (Z()) goto CODE_2796A5;
    Iny();
    Iny();
    Cmp(0x05);
    if (!C()) goto CODE_27969C;
    Iny();
CODE_27969C:
    Rep(0x20);
    LdaImm(0x0020);
    Sta(0xC6 + x);
    Sep(0x20);
CODE_2796A5:
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(kDATA_21AFC3 + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x43);
    AdcM(kDATA_21AFCE + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0xFE);
    Ldy(0x1FF9 + x);
    if (!Z()) goto CODE_2796C3;
    LdaImm(0x0D);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_2796C3;
    LdaImm(0x0F);
CODE_2796C3:
    Pha();
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdyImm(0x00);
    Pla();
    if (!N()) goto CODE_2796CF;
    Dey();
CODE_2796CF:
    Tya();
    AdcM(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Level_Player_YSpeed);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_278B93();
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_27A6F0();
    if (!C()) { CODE_27971F(); return; }
    Lda(0x0520 + x);
    OraM(0x0571);
    if (!Z()) { CODE_27971F(); return; }
    LdaImm(0x03);  // #!Define_SMAS_Sound0060_KickShell
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + y);
    LdaImm(0x00);
    CODE_278A8A();
    LdaImm(0x10);
    Sta(0x0520 + x);
    Tya();
    Tax();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFD9 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27971F();
}

// CODE_27971F ($27971E; line 64708): the carried sprite's drawing and
// release.
void LevelEngine::CODE_27971F() {
    Ldx(0x9B);
    Lda(Ram::Level_Player_DeathState);
    if (!Z()) goto CODE_27972C;
    Lda(OAMBuffer::YDisp(0x14));
    Cmp(0xF0);
    if (Z()) goto CODE_27974A;
CODE_27972C:
    Lda(0x0679 + x);
    Ora(0x20);
    Sta(0xD8);
    Lda(0x0571);
    And(0x80);
    if (Z()) goto CODE_279742;
    Lda(0xD8);
    And(0xCF);
    Ora(0x10);
    Sta(0xD8);
CODE_279742:
    Lda(0xD8);
    Sta(0x0679 + x);
    CODE_279254();
CODE_27974A:
    return;
}

// CODE_27974B ($27974A; line 64735): status 6: killed -- falling off the
// screen, drawn by kind (DATA_279767).
void LevelEngine::CODE_27974B() {
    CODE_2797FA(); if (Unwound()) return;
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B317 + y);
    And(0x0F);
    if (Z()) goto CODE_279763;
    Cpx(0x05);
    if (C()) goto CODE_279763;
    Pha();
    LdaImm(0x02);
    Sta(0x0669 + x);
    Pla();
CODE_279763:
    const uint8_t index = ExecutePtrAbsolute(kDATA_279767);
    switch (index) {
        case 0: CODE_27977B(); return;
        case 1: CODE_2797B9(); return;
        case 2: CODE_2797B3(); return;
        case 3: CODE_2797AD(); return;
        case 4: CODE_2797A6(); return;
        case 5: CODE_279782(); return;
        case 6: CODE_27978E(); return;
        case 7: CODE_279795(); return;
        case 8: CODE_2797A0(); return;
        case 9: CODE_279789(); return;
        default: DispatchOverrun("DATA_279767", index);
    }
}

// CODE_27977B ($27977A; line 64764).
void LevelEngine::CODE_27977B() {
    CODE_279D6F();
    CODE_2797BC();
}

// CODE_279782 ($279781; line 64770).
void LevelEngine::CODE_279782() {
    SMB3_NorSprStatus02_Normal_CODE_279D45();
    CODE_2797BC();
}

// CODE_279789 ($279788; line 64776).
void LevelEngine::CODE_279789() {
    SMB3_NorSprStatus02_Normal_CODE_279D45();
}

// CODE_27978E ($27978D; line 64782).
void LevelEngine::CODE_27978E() {
    CODE_22C964();
    CODE_2797BC();
}

// CODE_279795 ($279794; line 64788).
void LevelEngine::CODE_279795() {
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x1F);
    Sta(0x0518 + x);
}

// CODE_2797A0 ($27979F; line 64797).
void LevelEngine::CODE_2797A0() {
    CODE_279EA1();
    CODE_2797F1();
}

// CODE_2797A6 ($2797A5; line 64803).
void LevelEngine::CODE_2797A6() {
    CODE_279EE2();
    CODE_2797BC();
}

// CODE_2797AD ($2797AC; line 64809).
void LevelEngine::CODE_2797AD() {
    CODE_279F12();
    CODE_2797BC();
}

// CODE_2797B3 ($2797B2; line 64815).
void LevelEngine::CODE_2797B3() {
    CODE_279EC0();
    CODE_2797BC();
}

// CODE_2797B9 ($2797B8; line 64821).
void LevelEngine::CODE_2797B9() {
    CODE_279EA1();
    CODE_2797BC();
}

// CODE_2797BC ($2797BB; line 64823).
void LevelEngine::CODE_2797BC() {
    Lda(0x9C);
    if (!Z()) { CODE_2797F9(); return; }
    Lda(0x06EB + x);
    if (Z()) goto CODE_2797E9;
    IncM(0x06EB + x);
    Cmp(0x90);
    if (!Z()) goto CODE_2797CF;
    CODE_279C34();
    return;
CODE_2797CF:
    LdaImm(0x04);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
    Lda(0x0679 + x);
    And(0xCF);
    Ora(0x10);
    Sta(0x0679 + x);
    Cpx(0x05);
    if (!C()) goto CODE_2797E8;
    CODE_27A320();
    return;
CODE_2797E8:
    return;
CODE_2797E9:
    Lda(0x0679 + x);
    Ora(0x80);
    Sta(0x0679 + x);
    CODE_2797F1();
}

// CODE_2797F1 ($2797F0; line 64852).
void LevelEngine::CODE_2797F1() {
    Lda(0x9C);
    if (!Z()) { CODE_2797F9(); return; }
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_2797F9();
}

// CODE_2797F9 ($2797F8; line 64856).
void LevelEngine::CODE_2797F9() {
}

// CODE_2797FA ($2797F9; line 64861): a killed sprite that has fallen off the
// bottom is erased, ending the caller as well.
void LevelEngine::CODE_2797FA() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_279805;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0xC8);
    if (!C()) { CODE_2797F9(); return; }
CODE_279805:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Cmp(0x02);
    if (N()) { CODE_2797F9(); return; }
    // PLA / PLA: throws away the return into CODE_27974B (its JSR at
    // $27974A), so CODE_27980D's RTS -- the sprite erased -- goes to
    // CODE_27974B's caller. A is reloaded there before anything reads it.
    CODE_27980D();
    DiscardCallerReturn();
}

// CODE_27980D ($27980C; line 64873).
void LevelEngine::CODE_27980D() {
    CODE_279C60();
}

// CODE_279810 ($27980F; line 64878): status 7: a timed state ($06A6), erased
// when it runs out.
void LevelEngine::CODE_279810() {
    Lda(0x06A6 + x);
    if (Z()) goto CODE_279839;
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_279825;
    CODE_278B67();
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_279825:
    LdaImm(0x03);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x72);  // #!Define_SMB3_SpriteID_NorSpr072_Goomba
    if (!Z()) goto CODE_279834;
    CODE_279EC0();
    return;
CODE_279834:
    CODE_22C964();
    return;
CODE_279839:
    CODE_279C60();
}

// SMB3_HandleNormalSpriteGravity_Main ($27983B; line 104162): the sprite's
// X/Y movement, the ground, and gravity (DATA_21AFDD) up to its fall speed
// (DATA_21AFDB).
void LevelEngine::SMB3_HandleNormalSpriteGravity_Main() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Pha();
    Ldy(0x06B7 + x);
    if (Z()) goto CODE_27984E;
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Cpy(0x02);
    if (Z()) goto CODE_27984E;
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
CODE_27984E:
    CODE_27A7F0();
    Pla();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7E5();
    CODE_278B9B();
    Ldy(0x06B7 + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_279872;
    Cpy(0x00);
    if (Z()) goto CODE_279872;
    Cmp(0xE8);
    if (C()) goto CODE_279872;
    LdaImm(0xE8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    if (!Z()) goto CODE_279872;
CODE_279872:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21AFDD + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_279886;
    CmpM(kDATA_21AFDB + y);
    if (!C()) goto CODE_279886;
    Lda(kDATA_21AFDB + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_279886:
    return;
}

// CODE_279887 ($279886; line 64908): the carried/stunned sprite's timer:
// Bob-ombs explode, a throw block expires, others wake up (ending the caller
// as well).
void LevelEngine::CODE_279887() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x50);  // #!Define_SMB3_SpriteID_NorSpr050_BobOmb
    if (Z()) goto CODE_279892;
    Cmp(0x55);  // #!Define_SMB3_SpriteID_NorSpr055_WindupBobOmb
    if (!Z()) goto CODE_2798A9;
CODE_279892:
    Lda(0x0518 + x);
    if (!Z()) goto CODE_2798A1;
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_28D485();
    return;
CODE_2798A1:
    Cmp(0x40);
    if (C()) goto CODE_2798A8;
    Sta(0x0769 + x);
CODE_2798A8:
    return;
CODE_2798A9:
    Cmp(0x5C);  // #!Define_SMB3_SpriteID_NorSpr05C_ThrowBlock
    if (!Z()) goto CODE_2798C8;
    Lda(Ram::NorSpr05C_ThrowBlock_DespawnTimer + x);
    if (!Z()) goto CODE_2798B5;
    CODE_279795();
    return;
CODE_2798B5:
    Cmp(0x60);
    if (C()) goto CODE_2798C4;
    Cmp(0x30);
    if (C()) goto CODE_2798C3;
    Cmp(0x10);
    if (C()) goto CODE_2798C2;
    Lsr();
CODE_2798C2:
    Lsr();
CODE_2798C3:
    Lsr();
CODE_2798C4:
    Sta(0x0769 + x);
    return;
CODE_2798C8:
    Lda(0x06A6 + x);
    if (!Z()) goto CODE_279905;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x04);
    if (!Z()) goto CODE_2798F1;
    CODE_278B93();
    Lda(0xA7 + x);
    if (Z()) goto CODE_2798F1;
    LdaImm(0x05);
    CODE_278A94();
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_279900;
CODE_2798F1:
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFDF + y);
    Sta(0x0679 + x);
CODE_279900:
    // PLA / PLA: throws away the return into the caller (CODE_2791E8's JSR
    // at $279201, SMB3_NorSprStatus04_Carried_Main's at $2795A8), so
    // CODE_279251 finishes the frame and its RTS goes to that caller's
    // caller. A is reloaded there before anything reads it.
    CODE_279251();
    DiscardCallerReturn();
    return;
CODE_279905:
    return;
}

// CODE_279906 ($279905; line 64986): turn the sprite around (X speed and
// facing).
void LevelEngine::CODE_279906() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27990E();
}

// CODE_27990E ($27990D; line 64990): flip the sprite's facing.
void LevelEngine::CODE_27990E() {
    Lda(0x0679 + x);
    Eor(0x40);
    Sta(0x0679 + x);
}

// CODE_279917 ($279916; line 65000): the sprite against the player and the
// tail.
void LevelEngine::CODE_279917() {
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) { CODE_279985(); return; }
    Lda(0x1F76);
    Cmp(0xF3);
    if (!Z()) { CODE_27997B(); return; }
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21AFE1 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x80);
    Sta(0x0679 + x);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x40);
    if (!Z()) goto CODE_27994C;
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x00);
    CODE_278A8A();
    return;
CODE_27994C:
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_288438 + x);
    Sta(0xD8);
    Sep(0x30);
    Plx();
    Lda(0xD9);
    And(0xF8);
    Cmp(0x08);
    if (!Z()) goto CODE_279978;
    Lda(0xD8);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x00);
    CODE_278A8A();
CODE_279978:
    CODE_279AEF();
}

// CODE_27997B ($27997A; line 65048): the player's contact with the sprite
// (CODE_27A31C).
void LevelEngine::CODE_27997B() {
    if (ProxyCall(ProxyPoint::Untouchable)) return; // not in the cartridge: what a guest player holds or threw (ProxyHook)
    CODE_27A31C();
    LdaImm(0x00);
    Sta(0x0797 + x);
    if (C()) goto CODE_279986;
    CODE_279985();
    return;
CODE_279986:  // inside CODE_279985, after its RTS
    Lda(0x0520 + x);
    if (!Z()) { CODE_279985(); return; }
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (!Z()) goto CODE_27999C;
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B0FB + y);
    And(0x02);
    if (Z()) { CODE_2799D9(); return; }
    if (!Z()) goto CODE_2799C6;
CODE_27999C:
    CODE_2799D9();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_2799C5;
    Sta(0x03);
    CODE_27A67A();
    Lda(Ram::Global_RandomByte02 + x);
    And(0x1F);
    Adc(0xB4);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(Ram::Level_Player_XSpeed);
    Sta(0x00);
    AslM(0x00);
    Ror();
    Clc();
    AdcM(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_2799C5:
    return;
CODE_2799C6:
    Lda(0xA6);
    if (!Z()) { CODE_2799D9(); return; }
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x0A);
    if (N()) goto CODE_2799D3;
    CODE_2799D0();
    return;
CODE_2799D3:  // inside CODE_2799D0, after its JMP
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) { CODE_2799D0(); return; }
    CODE_2799D9();
}

// CODE_279985 ($279984; line 65053).
void LevelEngine::CODE_279985() {
}

// CODE_2799D0 ($2799CF; line 65096).
void LevelEngine::CODE_2799D0() {
    CODE_279AFA();
}

// CODE_2799D9 ($2799D8; line 65103): the player hurt by the sprite, or the
// stomp.
void LevelEngine::CODE_2799D9() {
    LdyImm(0x11);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x6B);  // #!Define_SMB3_SpriteID_NorSpr06B_JumpingFakeBrick
    if (Z()) goto CODE_2799EF;
    Cmp(0x64);  // #!Define_SMB3_SpriteID_NorSpr064_WaterHoppingRedCheepCheep
    if (Z()) goto CODE_2799EF;
    LdyImm(0x13);
    Lda(0x1FF9 + x);
    if (Z()) goto CODE_2799EF;
    LdyImm(0x08);
CODE_2799EF:
    Sty(0x01);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x01);
    RolM(0x00);
    CmpM(Ram::Level_Player_YPosLo);
    Php();
    LsrM(0x00);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Plp();
    SbcM(Ram::Level_Player_YPosHi);
    if (N()) { CODE_2799D0(); return; }
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_279A14;
    Lda(Ram::Level_Player_FlightTimer);
    if (!Z()) goto CODE_279A14;
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    if (Z()) { CODE_2799D0(); return; }
CODE_279A14:
    LdaImm(0x01);
    Sta(0x0797 + x);
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (!Z()) goto CODE_279A28;
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x20);
    if (Z()) goto CODE_279A33;
CODE_279A28:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    OraM(Ram::Level_Player_IsTanookiStatueTimer);
    if (!Z()) goto CODE_279A33;
    CODE_279B1E();
    return;
CODE_279A33:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B0FB + y);
    And(0x04);
    if (!Z()) { CODE_279A75(); return; }
    if (ProxyCall(ProxyPoint::StandOn)) return; // not in the cartridge: SMB2's characters stand on it (ProxyHook)
    Lda(Ram::Level_Player_IsTanookiStatueTimer);
    OraM(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) { CODE_279A5C(); return; }
    CODE_279A76();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x10);
    if (Z()) { CODE_279A56(); return; }
    LdaImm(0x03);
    if (!Z()) { CODE_279A58(); return; }
    CODE_279A56();
}

// CODE_279A56 ($279A55; line 65164).
void LevelEngine::CODE_279A56() {
    LdaImm(0x06);
    CODE_279A58();
}

// CODE_279A58 ($279A57; line 65166).
void LevelEngine::CODE_279A58() {
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_279A5C ($279A5B; line 65170): the stomp's score and bounce.
void LevelEngine::CODE_279A5C() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x03);
    if (!Z()) { CODE_279A76(); return; }
    CODE_279A63();
}

// CODE_279A63 ($279A62; line 65174).
void LevelEngine::CODE_279A63() {
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
    CODE_2795B3();
    LdaImm(0x00);
    Sta(Ram::Level_Player_KickAnimationTimer);
    CODE_279A75();
}

// CODE_279A75 ($279A74; line 65181).
void LevelEngine::CODE_279A75() {
}

// CODE_279A76 ($279A75; line 65184).
void LevelEngine::CODE_279A76() {
    LdaImm(0x08);
    Sta(0x0520 + x);
    LdaImm(0xC0);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0x02);  // #!Define_SMAS_Sound0060_Contact
    Sta(Ram::Global_SoundCh1);
    DecM(0x1CF6 + x);
    if (!N()) { CODE_279A75(); return; }
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_288438 + x);
    Sta(0xD8);
    Sep(0x30);
    Plx();
    Lda(0xD9);
    And(0xF4);
    Cmp(0x04);
    if (!Z()) goto CODE_279AB2;
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Clc();
    Adc(0x04);
    if (!Z()) goto CODE_279AB5;
CODE_279AB2:
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
CODE_279AB5:
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
    Lda(0xD9);
    And(0xF8);
    Cmp(0x08);
    if (!Z()) goto CODE_279ACF;
    Lda(0xD8);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    IncM(0x1CF6 + x);
    CODE_279AE7();
    return;
CODE_279ACF:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B0FB + y);
    And(0x01);
    if (Z()) { CODE_279AEC(); return; }
    LdaImm(0x03);  // #!Define_SMAS_Sound0060_KickShell
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_279AE7();
}

// CODE_279AE7 ($279AE6; line 65243).
void LevelEngine::CODE_279AE7() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// CODE_279AEC ($279AEB; line 65248).
void LevelEngine::CODE_279AEC() {
    IncM(0x1CF6 + x);
    CODE_279AEF();
}

// CODE_279AEF ($279AEE; line 65250): turn the sprite into a shell (status 3).
void LevelEngine::CODE_279AEF() {
    LdaImm(0x03);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xFF);
    Sta(0x06A6 + x);
}

// CODE_279AFA ($279AF9; line 65257): the stomp or the kick of a stunned
// sprite.
void LevelEngine::CODE_279AFA() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x03);
    if (!Z()) { CODE_279B1E(); return; }
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    OraM(Ram::Level_Player_IsTanookiStatueTimer);
    if (Z()) goto CODE_279B0C;
    CODE_279A63();
    return;
CODE_279B0C:
    Lda(Ram::Level_Player_CarryingSomethingFlag);
    if (!Z()) { CODE_279B6B(); return; }
    Bit(Ram::Global_ControllerHold1);
    if (V()) goto CODE_279B18;
    CODE_2795B3();
    return;
CODE_279B18:
    LdaImm(0x04);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_279B1E ($279B1D; line 65278): the sprite hurting the player.
void LevelEngine::CODE_279B1E() {
    Lda(Ram::Level_Player_HurtTimer);
    OraM(Ram::Level_Player_IsTanookiStatueTimer);
    OraM(0x0520 + x);
    OraM(Ram::Level_Player_StarPowerTimer);
    if (!Z()) { CODE_279B6B(); return; }
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x05);
    if (!Z()) goto CODE_279B4C;
    LdyImm(0x00);
    Lda(Ram::Level_Player_XSpeed);
    if (Z()) goto CODE_279B4C;
    if (!N()) goto CODE_279B3C;
    Iny();
CODE_279B3C:
    Sty(0x00);
    EorM(Ram::Level_NorSpr_XSpeed + x);
    if (N()) goto CODE_279B4C;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    CpyM(0x00);
    if (!Z()) { CODE_279B6B(); return; }
    if (Z()) goto CODE_279B67;
CODE_279B4C:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x10);
    if (Z()) goto CODE_279B67;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0679 + x);
    And(0xBF);
    Dey();
    if (Z()) goto CODE_279B64;
    Ora(0x40);
CODE_279B64:
    Sta(0x0679 + x);
CODE_279B67:
    CODE_27A4C7();
    CODE_279B6B();
}

// CODE_279B6B ($279B6A; line 65316).
void LevelEngine::CODE_279B6B() {
}

// CODE_279B6C ($279B6B; line 65321).
void LevelEngine::CODE_279B6C() {
    CODE_279917();
}

// CODE_279B70 ($279B6F; line 65327).
void LevelEngine::CODE_279B70() {
    CODE_27997B();
}

// CODE_279B7C ($279B7B; line 65345).
void LevelEngine::CODE_279B7C() {
}

// CODE_279B7D ($279B7C; line 65350).
void LevelEngine::CODE_279B7D() {
}

// SMB3_NorSprStatus01_Init_Main ($279B7D; line 104210): status 1: init.
void LevelEngine::SMB3_NorSprStatus01_Init_Main() {
    SMB3_NorSprStatus01_Init_Sub();
}

// SMB3_NorSprStatus01_Init_Sub ($279B82; line 104214): the common init, then
// the ID's Status01 routine.
void LevelEngine::SMB3_NorSprStatus01_Init_Sub() {
    CODE_279C97();
    IncM(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_279BB8();
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    const uint8_t id = a;
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tax();
    Sep(0x20);
    Lda(kSMB3_NorSprStatus01_Init_NormalSpriteInitPointers + x);
    Sta(0x00);
    Lda(kSMB3_NorSprStatus01_Init_NormalSpriteInitPointers + 0x01 + x);
    Sta(0x01);
    Lda(kSMB3_NorSprStatus01_Init_NormalSpriteInitPointers + 0x02 + x);
    Sta(0x02);
    Sep(0x10);
    Plx();
    // JMP [$0000]: the sprite ID's Status01 (init) routine.
    switch (id) {
        case 0x00: case 0x03: case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
        case 0x15: case 0x16: case 0x1A: case 0x1D: case 0x20: case 0x21: case 0x22: case 0x23:
            SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3(); return;  // the same address
        case 0x06:
            SMB3_NorSpr006_VerticalBounceSprite_Status01_Main(); return;
        case 0x07:
            SMB3_NorSpr007_SecretToadHouseWarp_Status01_Main(); return;
        case 0x09:
            SMB3_NorSpr009_AirshipAnchor_Status01_Main(); return;
        case 0x0B:
            SMB3_NorSpr00B_1upMushroom_Status01_Main(); return;
        case 0x0C:
            SMB3_NorSpr00C_BouncingPowerUps_Status01_Main(); return;
        case 0x0D:
            SMB3_NorSpr00D_Mushroom_Status01_Main(); return;
        case 0x0E:
            SMB3_NorSpr00E_KoopaKid_Status01_Main(); return;
        case 0x19:
            SMB3_NorSpr019_FireFlower_Status01_Main(); return;
        case 0x1B:
            SMB3_NorSpr01B_HorizontalBounceSprite_Status01_Main(); return;
        case 0x1E:
            SMB3_NorSpr01E_RaccoonLeaf_Status01_Main(); return;
        case 0x1F:
            SMB3_NorSpr01F_VineHead_Status01_Main(); return;
        case 0x26: case 0x27: case 0x28:
            CODE_28B891(); return;  // the same address
        case 0x29: case 0x3F:
            SMB3_NorSpr03F_DryBones_Status01_Main(); return;  // $29 at the same address
        case 0x2B: case 0x2F: case 0x33: case 0x3D: case 0x47: case 0x48: case 0x49: case 0x4A:
        case 0x4D: case 0x4E: case 0x4F: case 0x54: case 0x5C: case 0x62: case 0x65: case 0x66:
        case 0x6B: case 0x9B: case 0x9C: case 0xA8: case 0xA9:
            SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); return;  // the same address
        case 0x34:
            SMB3_NorSpr034_ToadHouseToad_Status01_Main(); return;
        case 0x35:
            SMB3_NorSpr035_ToadHouseChestItem_Status01_Main(); return;
        case 0x36:
            SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status01_Main(); return;
        case 0x37: case 0x38:
            SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main(); return;  // some at the same address
        case 0x3A: case 0x44:
            SMB3_NorSpr044_FallingWoodPlatform_Status01_Main(); return;  // $3A at the same address
        case 0x3C:
            SMB3_NorSpr03C_LineGuidedWoodPlatform_Status01_Main(); return;
        case 0x41:
            SMB3_NorSpr041_EndOfLevelCard_Status01_Main(); return;
        case 0x4B: case 0x4C:
            SMB3_NorSprXXX_BoomBoom_Status01_Main(); return;  // the same address
        case 0x51:
            SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status01(); return;  // the same address
        case 0x52:
            SMB3_NorSpr052_MiniChest_Status01_Main(); return;
        case 0x5A: case 0x5E: case 0x5F: case 0x60:
            SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main(); return;  // some at the same address
        case 0x5B:
            SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main(); return;
        case 0x6C:
            SMB3_NorSpr06C_GreenKoopa_Status01_Main(); return;
        case 0x6D:
            SMB3_NorSpr06D_RedKoopa_Status01_Main(); return;
        case 0x6E:
            SMB3_NorSpr06E_BouncingGreenParakoopa_Status01_Main(); return;
        case 0x6F:
            SMB3_NorSpr06F_VerticalRedParaKoopa_Status01_Main(); return;
        case 0x70:
            SMB3_NorSpr070_BuzzyBeetle_Status01_Main(); return;
        case 0x71: case 0x73:
            CODE_22C1F8(); return;  // the same address
        case 0x72:
            SMB3_NorSpr072_Goomba_Status01_Main(); return;
        case 0x74:
            SMB3_NorSpr074_Paragoomba_Status01_Main(); return;
        case 0x78: case 0x79:
            SMB3_NorSpr078_BulletBill_Status01_Main(); return;  // the same address
        case 0x81:
            SMB3_NorSpr081_HammerBro_Status01_Main(); return;
        case 0x82:
            SMB3_NorSpr082_BoomerangBro_Status01_Main(); return;
        case 0x9E:
            SMB3_NorSpr09E_Podoboo_Status01_Main(); return;
        case 0xA0:
            SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status01_Main(); return;
        case 0xA2: case 0xA6:
            SMB3_NorSpr0A6_RedVenusFireTrap_Status01_Main(); return;  // $A2 at the same address
        case 0xA3: case 0xA7:
            SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status01_Main(); return;  // some at the same address
        case 0xA4:
            SMB3_NorSpr0A4_GreenVenusFireTrap_Status01_Main(); return;
        case 0xAA:
            SMB3_NorSpr0AA_AirshipPropeller_Status01_Main(); return;
        case 0xAD:
            SMB3_NorSpr0AD_RockyWrench_Status01_Main(); return;
        case 0xB0:
            SMB3_NorSpr0B0_BigCannonBall_Status01_Main(); return;
        case 0x01:
            SMB3_NorSpr001_UnusedSprite_Status01_Main(); return;  // M7
        case 0x02:
            SMB3_NorSpr002_UnusedSprite_Status01_Main(); return;  // M7
        case 0x04:
            SMB3_NorSpr004_UnusedStickySprite_Status01_Main(); return;  // M7
        case 0x05:
            SMB3_NorSpr005_UnusedBouncyEnemy_Status01_Main(); return;  // M7
        case 0x08:
            SMB3_NorSpr008_InvisiblePSwitchDoor_Status01_Main(); return;  // M7
        case 0x0A:
            SMB3_NorSpr00A_UnusedPushableBlock_Status01_Main(); return;  // M7
        case 0x17:
            SMB3_NorSpr017_SpinyCheepCheep_Status01_Main(); return;  // M7
        case 0x18:
            SMB3_NorSpr018_Bowser_Status01_Main(); return;  // M7
        case 0x1C:
            SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status01_Main(); return;  // M7
        case 0x24:
            SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status01_Main(); return;  // M7
        case 0x25:
            SMB3_NorSpr025_OverworldPipeLevelController_Status01_Main(); return;  // M7
        case 0x2A:
            SMB3_NorSpr02A_Ptooie_Status01_Main(); return;  // M7
        case 0x2C:
            SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status01_Main(); return;  // M7
        case 0x2D:
            SMB3_NorSpr02D_BossBass_Status01_Main(); return;  // M7
        case 0x2E:
            SMB3_NorSpr02E_ElevatorPlatform_Status01_Main(); return;  // M7
        case 0x30:
            SMB3_NorSpr030_FollowingHotFoot_Status01_Main(); return;  // M7
        case 0x39:
            SMB3_NorSpr039_HoppingNipperPlant_Status01_Main(); return;  // M7
        case 0x3B:
            SMB3_NorSpr03B_FollowingCheepCheep_Status01_Main(); return;  // M7
        case 0x3E:
            SMB3_NorSpr03E_BuoyantPlatform_Status01_Main(); return;  // M7
        case 0x40:
            SMB3_NorSpr040_BusterBeetle_Status01_Main(); return;  // M7
        case 0x42:
            SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status01_Main(); return;  // M7
        case 0x43:
            SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status01_Main(); return;  // M7
        case 0x45:
            SMB3_NorSpr045_WanderingHotFoot_Status01_Main(); return;  // M7
        case 0x46:
            SMB3_NorSpr046_BlowingPiranhaPlant_Status01_Main(); return;  // M7
        case 0x50:
            SMB3_NorSpr050_BobOmb_Status01_Main(); return;  // M7
        case 0x53:
            SMB3_NorSpr053_UpsideDownPodoboo_Status01_Main(); return;  // M7
        case 0x55:
            SMB3_NorSpr055_WindupBobOmb_Status01_Main(); return;  // M7
        case 0x58:
            SMB3_NorSpr058_FireChomp_Status01_Main(); return;  // M7
        case 0x59:
            SMB3_NorSpr059_FireSnake_Status01_Main(); return;  // M7
        case 0x5D:
            SMB3_NorSpr05D_Whirlwind_Status01_Main(); return;  // M7
        case 0x63:
            SMB3_NorSpr063_BigBertha_Status01_Main(); return;  // M7
        case 0x64:
            SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status01_Main(); return;  // M7
        case 0x67:
            SMB3_NorSpr067_LavaLotus_Status01_Main(); return;  // M7
        case 0x68:
            SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status01_Main(); return;  // M7
        case 0x69:
            SMB3_NorSpr069_UpsideDownSpiny_Status01_Main(); return;  // M7
        case 0x75:
            SMB3_NorSpr075_BossProjectile_Status01_Main(); return;  // M7
        case 0x76:
            SMB3_NorSpr076_FlyingRedCheepCheep_Status01_Main(); return;  // M7
        case 0x77:
            SMB3_NorSpr077_GreenCheepCheep_Status01_Main(); return;  // M7
        case 0x7A:
            SMB3_NorSpr07A_GiantGreenKoopa_Status01_Main(); return;  // M7
        case 0x7B:
            SMB3_NorSpr07B_GiantRedKoopa_Status01_Main(); return;  // M7
        case 0x7C:
            SMB3_NorSpr07C_GiantGoomba_Status01_Main(); return;  // M7
        case 0x7D:
            SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status01_Main(); return;  // M7
        case 0x7E:
            SMB3_NorSpr07E_BouncingGiantGreenParakoopa_Status01_Main(); return;  // M7
        case 0x7F:
            SMB3_NorSpr07F_GiantPiranhaPlantInGiantPipe_Status01_Main(); return;  // M7
        case 0x80:
            SMB3_NorSpr080_HorizontalGreenParakoopa_Status01_Main(); return;  // M7
        case 0x83:
            SMB3_NorSpr083_Lakitu_Status01_Main(); return;  // M7
        case 0x84:
            SMB3_NorSpr084_RedSpinyEgg_Status01_Main(); return;  // M7
        case 0x85:
            SMB3_NorSpr085_GreenSpinyEgg_Status01_Main(); return;  // M7
        case 0x86:
            SMB3_NorSpr086_SledgeBro_Status01_Main(); return;  // M7
        case 0x87:
            SMB3_NorSpr087_FireBro_Status01_Main(); return;  // M7
        case 0x88:
            SMB3_NorSpr088_YellowWavyCheepCheep_Status01_Main(); return;  // M7
        case 0x89:
            SMB3_NorSpr089_ChainChomp_Status01_Main(); return;  // M7
        case 0x8A:
            SMB3_NorSpr08A_NormalThwomp_Status01_Main(); return;  // M7
        case 0x8B:
            SMB3_NorSpr08B_LeftMovingThwomp_Status01_Main(); return;  // M7
        case 0x8C:
            SMB3_NorSpr08C_RightMovingThwomp_Status01_Main(); return;  // M7
        case 0x8D:
            SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status01_Main(); return;  // M7
        case 0x8E:
            SMB3_NorSpr08E_FixedDiagonalTLToBRMovementThwomp_Status01_Main(); return;  // M7
        case 0x8F:
            SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status01_Main(); return;  // M7
        case 0x9D:
            SMB3_NorSpr09D_UpwardFacingFireJet_Status01_Main(); return;  // M7
        case 0x9F:
            SMB3_NorSpr09F_Parabuzzy_Status01_Main(); return;  // M7
        case 0xA1:
            SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status01_Main(); return;  // M7
        case 0xA5:
            SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_Status01_Main(); return;  // M7
        case 0xAB:
            SMB3_NorSpr0AB_UnusedSprite_Status01_Main(); return;  // M7
        case 0xAC:
            SMB3_NorSpr0AC_LeftwardFacingFireJet_Status01_Main(); return;  // M7
        case 0xAE:
            SMB3_NorSpr0AE_MetalLugnut_Status01_Main(); return;  // M7
        case 0xB1:
            SMB3_NorSpr0B1_RightwardFacingFireJet_Status01_Main(); return;  // M7
        case 0xB2:
            SMB3_NorSpr0B2_DownwardFacingFireJet_Status01_Main(); return;  // M7
        case 0xB3:
            SMB3_NorSpr0B3_UnusedSprite_Status01_Main(); return;  // M7
        case 0x31:
            SMB3_NorSpr0XX_Stretch_Status01_RightsideUpBooEntry(); return;  // M7
        case 0x32:
            SMB3_NorSpr0XX_Stretch_Status01_UpsideDownBooEntry(); return;  // M7
        case 0x56:
            SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Entry2(); return;  // M7
        case 0x57:
            SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status01_Main(); return;  // M7
        case 0x61: case 0x6A:
            SMB3_NorSprXXX_Blooper_Status01_Main(); return;  // M7
        case 0x90: case 0x91: case 0x92:
            SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Main(); return;  // M7
        case 0x93:
            SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Entry2(); return;  // M7
        case 0x94: case 0x95: case 0x96: case 0x97: case 0x98: case 0x99: case 0x9A:
            SMB3_NorSprXXX_GiantQuestionMarkBlock_Status01_Main(); return;  // M7
        case 0xAF:
            CODE_298DCE(); return;  // M7 (the Angry Sun, through SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298DCE)
        default: Untranslated(IdMessage("NormalSpriteInitPointers", id));
    }
}

// CODE_279BB8 ($279BB7; line 65361): the sprite's palette/properties from
// DATA_21B263.
void LevelEngine::CODE_279BB8() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B263 + y);
    And(0x07);
    Sta(0x1FE9 + x);
}

// CODE_279BC4 ($279BC3; line 65370).
void LevelEngine::CODE_279BC4() {
    CODE_279BE0();
}

// CODE_279BC8 ($279BC7; line 65376).
void LevelEngine::CODE_279BC8() {
    CODE_279BDC();
}

// CODE_279BDC ($279BDB; line 65406).
void LevelEngine::CODE_279BDC() {
    LdaImm(0x02);
    if (!Z()) { CODE_279BEF(); return; }
    CODE_279BE0();
}

// CODE_279BE0 ($279BDF; line 65410): the off-screen check, erasing a sprite
// far off screen.
void LevelEngine::CODE_279BE0() {
    Lda(0x1FF1 + x);
    if (Z()) goto CODE_279BED;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    if (!Z()) { CODE_279BDC(); return; }
    Sta(0x1FF1 + x);
CODE_279BED:
    LdaImm(0x00);
    CODE_279BEF();
}

// CODE_279BEF ($279BEE; line 65418).
void LevelEngine::CODE_279BEF() {
    Sta(0x00);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (Z()) { CODE_279C65(); return; }
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) { CODE_279C66(); return; }
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Cmp(0x02);
    if (!N()) { CODE_279C34(); return; }
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) { CODE_279C65(); return; }
    And(0x01);
    Sta(0x01);
    AdcM(0x00);
    Tay();
    Lda(0x0210);
    Clc();
    AdcM(kDATA_21AFE7 + y);
    RolM(0x00);
    CmpM(Ram::Level_NorSpr_XPosLo + x);
    Php();
    Lda(0x12);
    LsrM(0x00);
    AdcM(kDATA_21AFED + y);
    Plp();
    SbcM(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x00);
    Ldy(0x01);
    if (Z()) goto CODE_279C30;
    Eor(0x80);
    Sta(0x00);
CODE_279C30:
    Lda(0x00);
    if (!N()) { CODE_279C65(); return; }
    CODE_279C34();
}

// CODE_279C34 ($279C33; line 65455): erase the sprite (and free its
// level-list entry).
void LevelEngine::CODE_279C34() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x58);  // #!Define_SMB3_SpriteID_NorSpr058_FireChomp
    if (Z()) goto CODE_279C4B;
    Cmp(0x4F);  // #!Define_SMB3_SpriteID_NorSpr04F_FreeChainChomp
    if (Z()) goto CODE_279C4B;
    Cmp(0x6A);  // #!Define_SMB3_SpriteID_NorSpr06A_LaunchingBlooperNanny
    if (Z()) goto CODE_279C4B;
    Cmp(0x61);  // #!Define_SMB3_SpriteID_NorSpr061_FollowingBlooperNanny
    if (Z()) goto CODE_279C4B;
    Cmp(0x59);  // #!Define_SMB3_SpriteID_NorSpr059_FireSnake
    if (!Z()) goto CODE_279C53;
CODE_279C4B:
    Ldy(0x0771 + x);
    LdaImm(0x00);
    Sta(0x06B4 + y);
CODE_279C53:
    Ldy(0x0659 + x);
    if (N()) { CODE_279C60(); return; }
    Lda(0x1B10 + y);
    And(0x7F);
    Sta(0x1B10 + y);
    CODE_279C60();
}

// CODE_279C60 ($279C5F; line 65477): status 0: gone.
void LevelEngine::CODE_279C60() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_279C65();
}

// CODE_279C65 ($279C64; line 65480).
void LevelEngine::CODE_279C65() {
}

// CODE_279C66 ($279C65; line 65483): the vertical-level off-screen check.
void LevelEngine::CODE_279C66() {
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (C()) { CODE_279C65(); return; }
    And(0x01);
    Sta(0x01);
    Tay();
    Lda(0x0543);
    Clc();
    AdcM(kDATA_21AFE3 + y);
    RolM(0x00);
    CmpM(Ram::Level_NorSpr_YPosLo + x);
    Php();
    Lda(0x0542);
    LsrM(0x00);
    AdcM(kDATA_21AFE5 + y);
    Plp();
    SbcM(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x00);
    Ldy(0x01);
    if (Z()) goto CODE_279C91;
    Eor(0x80);
    Sta(0x00);
CODE_279C91:
    Lda(0x00);
    if (!N()) { CODE_279C65(); return; }
    if (N()) { CODE_279C34(); return; }
    CODE_279C97();
}

// SMB3_NorSprStatus02_Normal_Main ($279D14; line 104435): status 2: normal --
// while the game is frozen only the kinds that keep running, else the ID's
// Status02 routine.
void LevelEngine::SMB3_NorSprStatus02_Normal_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_279D40;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x2E);  // #!Define_SMB3_SpriteID_NorSpr02E_ElevatorPlatform
    if (!Z()) goto CODE_279D24;
    Lda(0x68 + x);
    if (Z()) goto CODE_279D2C;
CODE_279D24:
    Cmp(0x2F);  // #!Define_SMB3_SpriteID_NorSpr02F_Boo
    if (Z()) goto CODE_279D2C;
    CODE_279D6F();
CODE_279D2C:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x0F);
    Cmp(0x05);
    if (Z()) goto CODE_279D40;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_279D40;
    return;
CODE_279D40:
    SMB3_NorSprStatus02_Normal_CODE_279D45();
}

// SMB3_NorSprStatus02_Normal_CODE_279D45 ($279D44; line 104462): the ID's
// Status02 routine.
void LevelEngine::SMB3_NorSprStatus02_Normal_CODE_279D45() {
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    const uint8_t id = a;
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tax();
    Sep(0x20);
    Lda(kSMB3_NorSprStatus02_Normal_NormalSpriteMainPointers + x);
    Sta(0x00);
    Lda(kSMB3_NorSprStatus02_Normal_NormalSpriteMainPointers + 0x01 + x);
    Sta(0x01);
    Lda(kSMB3_NorSprStatus02_Normal_NormalSpriteMainPointers + 0x02 + x);
    Sta(0x02);
    Sep(0x10);
    Plx();
    // JMP [$0000]: the sprite ID's Status02 (normal) routine.
    switch (id) {
        case 0x00: case 0x03: case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
        case 0x15: case 0x16: case 0x1D: case 0x20:
            SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3(); return;  // the same address
        case 0x06:
            SMB3_NorSpr006_VerticalBounceSprite_Status02_Main(); return;
        case 0x07:
            SMB3_NorSpr007_SecretToadHouseWarp_Status02_Main(); return;
        case 0x09:
            SMB3_NorSpr009_AirshipAnchor_Status02_Main(); return;
        case 0x0B:
            SMB3_NorSpr00B_1upMushroom_Status02_Main(); return;
        case 0x0C:
            SMB3_NorSpr00C_BouncingPowerUps_Status02_Main(); return;
        case 0x0D:
            SMB3_NorSpr00D_Mushroom_Status02_Main(); return;
        case 0x0E:
            SMB3_NorSpr00E_KoopaKid_Status02_Main(); return;
        case 0x19:
            SMB3_NorSpr019_FireFlower_Status02_Main(); return;
        case 0x1B:
            SMB3_NorSpr01B_HorizontalBounceSprite_Status02_Main(); return;
        case 0x1E:
            SMB3_NorSpr01E_RaccoonLeaf_Status02_Main(); return;
        case 0x1F:
            SMB3_NorSpr01F_VineHead_Status02_Main(); return;
        case 0x27: case 0x37:
            SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status02_Main(); return;  // some at the same address
        case 0x34:
            SMB3_NorSpr034_ToadHouseToad_Status02_Main(); return;
        case 0x35:
            SMB3_NorSpr035_ToadHouseChestItem_Status02_Main(); return;
        case 0x36:
            SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status02_Main(); return;
        case 0x3A: case 0x3C:
            SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main(); return;  // some at the same address
        case 0x3F:
            SMB3_NorSpr03F_DryBones_Status02_Main(); return;
        case 0x41:
            SMB3_NorSpr041_EndOfLevelCard_Status02_Main(); return;
        case 0x44:
            SMB3_NorSpr044_FallingWoodPlatform_Status02_Main(); return;
        case 0x4A:
            SMB3_NorSpr04A_GoalSphere_Status02_Main(); return;
        case 0x4B: case 0x4C:
            SMB3_NorSprXXX_BoomBoom_Status02_Main(); return;  // the same address
        case 0x4D: case 0x4E: case 0x9B: case 0x9C:
            SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); return;  // the same address
        case 0x52:
            SMB3_NorSpr052_MiniChest_Status02_Main(); return;
        case 0x5A:
            SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status02_Main(); return;
        case 0x5B:
            SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status02_Main(); return;
        case 0x6B:
            SMB3_NorSpr06B_JumpingFakeBrick_Status02_Main(); return;
        case 0x6C: case 0x71: case 0x7A: case 0x7C: case 0x7E:
            SMB3_NorSpr06C_GreenKoopa_Status02_Main(); return;  // some at the same address
        case 0x6D: case 0x7B:
            SMB3_NorSpr06D_RedKoopa_Status02_Main(); return;  // $7B at the same address
        case 0x6E:
            SMB3_NorSpr06E_BouncingGreenParakoopa_Status02_Main(); return;
        case 0x6F:
            SMB3_NorSpr06F_VerticalRedParaKoopa_Status02_Main(); return;
        case 0x70:
            SMB3_NorSpr070_BuzzyBeetle_Status02_Main(); return;
        case 0x72:
            SMB3_NorSpr072_Goomba_Status02_Main(); return;
        case 0x73:
            SMB3_NorSpr073_HoppingRedGoomba_Status02_Main(); return;
        case 0x74:
            SMB3_NorSpr074_Paragoomba_Status02_Main(); return;
        case 0x78: case 0x79:
            SMB3_NorSpr0XX_BulletBills_Status02_Main(); return;  // the same address
        case 0x81:
            SMB3_NorSpr081_HammerBro_Status02_Main(); return;
        case 0x82:
            SMB3_NorSpr082_BoomerangBro_Status02_Main(); return;
        case 0x9E:
            SMB3_NorSpr09E_Podoboo_Status02_Main(); return;
        case 0xA0: case 0xA1: case 0xA2: case 0xA5: case 0xA7:
            SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main(); return;  // some at the same address
        case 0xA3:
            SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status02_Main(); return;
        case 0xA4:
            SMB3_NorSpr0A4_GreenVenusFireTrap_Status02_Main(); return;
        case 0xA6:
            SMB3_NorSpr0A6_RedVenusFireTrap_Status02_Main(); return;
        case 0xAA:
            SMB3_NorSpr0AA_AirshipPropeller_Status02_Main(); return;
        case 0xAD:
            SMB3_NorSpr0AD_RockyWrench_Status02_Main(); return;
        case 0xB0:
            SMB3_NorSpr0B0_BigCannonBall_Status02_Main(); return;
        case 0x01:
            SMB3_NorSpr001_UnusedSprite_Status02_Main(); return;  // M7
        case 0x02:
            SMB3_NorSpr002_UnusedSprite_Status02_Main(); return;  // M7
        case 0x04:
            SMB3_NorSpr004_UnusedStickySprite_Status02_Main(); return;  // M7
        case 0x05:
            SMB3_NorSpr005_UnusedBouncyEnemy_Status02_Main(); return;  // M7
        case 0x08:
            SMB3_NorSpr008_InvisiblePSwitchDoor_Status02_Main(); return;  // M7
        case 0x0A:
            SMB3_NorSpr00A_UnusedPushableBlock_Status02_Main(); return;  // M7
        case 0x17:
            SMB3_NorSpr017_SpinyCheepCheep_Status02_Main(); return;  // M7
        case 0x18:
            SMB3_NorSpr018_Bowser_Status02_Main(); return;  // M7
        case 0x1A:
            SMB3_NorSpr01A_UnknownSprite_Status02_Main(); return;  // M7
        case 0x1C:
            SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status02_Main(); return;  // M7
        case 0x21:
            SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main(); return;  // M7
        case 0x22:
            SMB3_NorSpr022_UnusedFlowerCardItem_Status02_Main(); return;  // M7
        case 0x23:
            SMB3_NorSpr023_UnusedStarCardItem_Status02_Main(); return;  // M7
        case 0x24:
            SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02_Main(); return;  // M7
        case 0x25:
            SMB3_NorSpr025_OverworldPipeLevelController_Status02_Main(); return;  // M7
        case 0x26:
            SMB3_NorSpr026_RightFlyingWoodPlatform_Status02_Main(); return;  // M7
        case 0x28:
            SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status02_Main(); return;  // M7
        case 0x29:
            SMB3_NorSpr029_Spike_Status02_Main(); return;  // M7
        case 0x2A:
            SMB3_NorSpr02A_Ptooie_Status02_Main(); return;  // M7
        case 0x2B:
            SMB3_NorSpr02B_KuribosShoe_Status02_Main(); return;  // M7
        case 0x2C:
            SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status02_Main(); return;  // M7
        case 0x2D:
            SMB3_NorSpr02D_BossBass_Status02_Main(); return;  // M7
        case 0x2E:
            SMB3_NorSpr02E_ElevatorPlatform_Status02_Main(); return;  // M7
        case 0x2F:
            SMB3_NorSpr02F_Boo_Status02_Main(); return;  // M7
        case 0x33:
            SMB3_NorSpr033_NipperPlant_Status02_Main(); return;  // M7
        case 0x38:
            SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status02_Main(); return;  // M7
        case 0x39:
            SMB3_NorSpr039_HoppingNipperPlant_Status02_Main(); return;  // M7
        case 0x3B:
            SMB3_NorSpr03B_FollowingCheepCheep_Status02_Main(); return;  // M7
        case 0x3D:
            SMB3_NorSpr03D_FireBreathingNipper_Status02_Main(); return;  // M7
        case 0x3E:
            SMB3_NorSpr03E_BuoyantPlatform_Status02_Main(); return;  // M7
        case 0x40:
            SMB3_NorSpr040_BusterBeetle_Status02_Main(); return;  // M7
        case 0x42:
            SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status02_Main(); return;  // M7
        case 0x43:
            SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status02_Main(); return;  // M7
        case 0x46:
            SMB3_NorSpr046_BlowingPiranhaPlant_Status02_Main(); return;  // M7
        case 0x47:
            SMB3_NorSpr047_GiantBlockHandler_Status02_Main(); return;  // M7
        case 0x48:
            SMB3_NorSpr048_MiniBossBass_Status02_Main(); return;  // M7
        case 0x49:
            SMB3_NorSpr049_BGCloud_Status02_Main(); return;  // M7
        case 0x4F:
            SMB3_NorSpr04F_FreeChainChomp_Status02_Main(); return;  // M7
        case 0x50:
            SMB3_NorSpr050_BobOmb_Status02_Main(); return;  // M7
        case 0x51:
            SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status02_Main(); return;  // M7
        case 0x53:
            SMB3_NorSpr053_UpsideDownPodoboo_Status02_Main(); return;  // M7
        case 0x54:
            SMB3_NorSpr054_DonutBlock_Status02_Main(); return;  // M7
        case 0x55:
            SMB3_NorSpr055_WindupBobOmb_Status02_Main(); return;  // M7
        case 0x58:
            SMB3_NorSpr058_FireChomp_Status02_Main(); return;  // M7
        case 0x59:
            SMB3_NorSpr059_FireSnake_Status02_Main(); return;  // M7
        case 0x5C:
            SMB3_NorSpr05C_ThrowBlock_Status02_Main(); return;  // M7
        case 0x5D:
            SMB3_NorSpr05D_Whirlwind_Status02_Main(); return;  // M7
        case 0x5E:
            SMB3_NorSpr05E_DoubleHorizontalCrossingRotoDisc_Status02_Main(); return;  // M7
        case 0x5F:
            SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_Status02_Main(); return;  // M7
        case 0x60:
            SMB3_NorSpr060_DoubleClockwiseRotoDisc_Status02_Main(); return;  // M7
        case 0x63:
            SMB3_NorSpr063_BigBertha_Status02_Main(); return;  // M7
        case 0x64:
            SMB3_NorSpr064_WaterHoppingRedCheepCheep_Status02_Main(); return;  // M7
        case 0x67:
            SMB3_NorSpr067_LavaLotus_Status02_Main(); return;  // M7
        case 0x68:
            SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status02_Main(); return;  // M7
        case 0x69:
            SMB3_NorSpr069_UpsideDownSpiny_Status02_Main(); return;  // M7
        case 0x75:
            SMB3_NorSpr075_BossProjectile_Status02_Main(); return;  // M7
        case 0x76:
            SMB3_NorSpr076_FlyingRedCheepCheep_Status02_Main(); return;  // M7
        case 0x77:
            SMB3_NorSpr077_GreenCheepCheep_Status02_Main(); return;  // M7
        case 0x7D:
            SMB3_NorSpr07D_GiantPiranhaPlantInSmallPipe_Status02_Main(); return;  // M7
        case 0x7F:
            SMB3_NorSpr07F_GiantPiranhaPlantInGiantPipe_Status02_Main(); return;  // M7
        case 0x80:
            SMB3_NorSpr080_HorizontalGreenParakoopa_Status02_Main(); return;  // M7
        case 0x83:
            SMB3_NorSpr083_Lakitu_Status02_Main(); return;  // M7
        case 0x84:
            SMB3_NorSpr084_RedSpinyEgg_Status02_Main(); return;  // M7
        case 0x85:
            SMB3_NorSpr085_GreenSpinyEgg_Status02_Main(); return;  // M7
        case 0x86:
            SMB3_NorSpr086_SledgeBro_Status02_Main(); return;  // M7
        case 0x87:
            SMB3_NorSpr087_FireBro_Status02_Main(); return;  // M7
        case 0x88:
            SMB3_NorSpr088_YellowWavyCheepCheep_Status02_Main(); return;  // M7
        case 0x89:
            SMB3_NorSpr089_ChainChomp_Status02_Main(); return;  // M7
        case 0x8A:
            SMB3_NorSpr08A_NormalThwomp_Status02_Main(); return;  // M7
        case 0x8B:
            SMB3_NorSpr08B_LeftMovingThwomp_Status02_Main(); return;  // M7
        case 0x8C:
            SMB3_NorSpr08C_RightMovingThwomp_Status02_Main(); return;  // M7
        case 0x8D:
            SMB3_NorSpr08D_FixedVerticalMovementThwomp_Status02_Main(); return;  // M7
        case 0x8E:
            SMB3_NorSpr08E_FixedDiagonalTLToBRMovementThwomp_Status02_Main(); return;  // M7
        case 0x8F:
            SMB3_NorSpr08F_FixedDiagonalTRToBLMovementThwomp_Status02_Main(); return;  // M7
        case 0x9D:
            SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main(); return;  // M7
        case 0x9F:
            SMB3_NorSpr09F_Parabuzzy_Status02_Main(); return;  // M7
        case 0xAB:
            SMB3_NorSpr0AB_UnusedSprite_Status02_Main(); return;  // M7
        case 0xAC:
            SMB3_NorSpr0AC_LeftwardFacingFireJet_Status02_Main(); return;  // M7
        case 0xAE:
            SMB3_NorSpr0AE_MetalLugnut_Status02_Main(); return;  // M7
        case 0xAF:
            SMB3_NorSpr0AF_AngrySun_Status02_Main(); return;  // M7
        case 0xB1:
            SMB3_NorSpr0B1_RightwardFacingFireJet_Status02_Main(); return;  // M7
        case 0xB2:
            SMB3_NorSpr0B2_DownwardFacingFireJet_Status02_Main(); return;  // M7
        case 0xB3:
            SMB3_NorSpr0B3_UnusedSprite_Status02_Main(); return;  // M7
        case 0x30:
            SMB3_NorSpr0XX_HotFoot_Status02_FollowingHotFootEntry(); return;  // M7
        case 0x31: case 0x32:
            SMB3_NorSpr0XX_Stretch_Status02_Main(); return;  // M7
        case 0x45:
            SMB3_NorSpr0XX_HotFoot_Status02_WanderingHotFootEntry(); return;  // M7
        case 0x56: case 0x57:
            SMB3_NorSpr0XX_SidewaysPiranhaPlant_Status02_Main(); return;  // M7
        case 0x61: case 0x62: case 0x6A:
            SMB3_NorSprXXX_Blooper_Status02_Main(); return;  // M7
        case 0x65: case 0x66:
            SMB3_NorSpr0XX_AirCurrent_Status02_Main(); return;  // M7
        case 0x90:
            SMB3_NorSprXXX_RotatingPeaPlatform_Status02_WeightedPeaPlatformEntry(); return;  // M7
        case 0x91:
            SMB3_NorSprXXX_RotatingPeaPlatform_Status02_AutoRotatingPeaPlatformEntry(); return;  // M7
        case 0x92: case 0x93:
            SMB3_NorSprXXX_RotatingPeaPlatform_Status02_Main(); return;  // M7
        case 0x94: case 0x95: case 0x96: case 0x97: case 0x98: case 0x99: case 0x9A:
            SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_Main(); return;  // M7
        case 0xA8: case 0xA9:
            SMB3_NorSprXXX_OutlinePlatform_Status02_Main(); return;  // M7
        default: Untranslated(IdMessage("NormalSpriteMainPointers", id));
    }
}

// CODE_279D6F ($279D6E; line 65573): the frozen sprite's drawing, by its kind
// (DATA_21B1AF's low nibble, DATA_279D95).
void LevelEngine::CODE_279D6F() {
    Phx();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x0F);
    const uint8_t kind = a;
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tax();
    Lda(kDATA_279D95 + x);
    Sta(0x00);
    Lda(kDATA_279D95 + 0x01 + x);
    Sta(0x01);
    Lda(kDATA_279D95 + 0x02 + x);
    Sta(0x02);
    Plx();
    // JMP [$0000]: the handler for the ID's kind (DATA_21B1AF's low nibble).
    switch (kind) {
        case 0:
            SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625(); return;
        case 1:
            CODE_279EBC(); return;
        case 2:
            CODE_279F52(); return;
        case 3:
            SMB3_NorSpr029_Spike_Status02_CODE_28BB64(); return;
        case 4: case 7: case 9: case 12:
            CODE_279B7D(); return;
        case 5:
            CODE_279DC2(); return;
        case 6:
            CODE_279F6C(); return;
        case 8:
            CODE_28BFD9(); return;
        case 10:
            CODE_279EDE(); return;
        case 11:
            CODE_28CE71(); return;
        case 13:
            SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B3A6(); return;
        case 14:
            CODE_28BD52(); return;
        default: DispatchOverrun("DATA_279D95", kind);
    }
}

// CODE_279DC2 ($279DC1; line 65611).
void LevelEngine::CODE_279DC2() {
}

// SMB3_GetNormalSpriteOnScreenPosition_Main ($279DC2; line 65617).
void LevelEngine::SMB3_GetNormalSpriteOnScreenPosition_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_NorSpr_OnScreenYPos + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(Ram::Level_NorSpr_OnScreenXPos + x);
}

// CODE_279DD4 ($279DD3; line 65631): unless the sprite is on the ground
// ($A7 bit 2), carry its Y position along with an autoscroll ($05FC) by
// the signed step in $0780 -- except when $0424 is 1.
void LevelEngine::CODE_279DD4() {
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) return;
    // CODE_279DDA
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
    AdcM(0x71 + x);
    Sta(0x71 + x);
    Tya();
    AdcM(0x56 + x);
    Sta(0x56 + x);
}

// CODE_279DF9 ($279DF8; line 65657): the sprite's on-screen position and its
// flip/size setup.
void LevelEngine::CODE_279DF9() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Sec();
    Lda(0x06AB + x);
    if (Z()) goto CODE_279E10;
    Cmp(0x40);
    if (!C()) goto CODE_279E0F;
    Lsr();
    Lsr();
CODE_279E0F:
    Lsr();
CODE_279E10:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    SbcM(0x0210);
    Sta(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Lda(0x0679 + x);
    Sta(0x02);
    And(0x30);
    Cmp(0x10);
    if (Z()) goto CODE_279E28;
    LdaImm(0x20);
    Tsb(0x02);
CODE_279E28:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B3CB + y);
    And(0x01);
    Tsb(0x02);
    Ldy(0x0418);
    Lda(0x0769 + x);
    if (Z()) goto CODE_279E58;
    DecM(0x0769 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x19);  // #!Define_SMB3_SpriteID_NorSpr019_FireFlower
    if (Z()) goto CODE_279E58;
    Cmp(0x4B);  // #!Define_SMB3_SpriteID_NorSpr04B_BoomBoom
    if (Z()) goto CODE_279E52;
    Cmp(0x4C);  // #!Define_SMB3_SpriteID_NorSpr04C_FlyingBoomBoom
    if (Z()) goto CODE_279E52;
    CODE_27AA8E();
    goto CODE_279E56;
CODE_279E52:
    CODE_27AA75();
CODE_279E56:
    if (!N()) goto CODE_279E5B;
CODE_279E58:
    Lda(0x1FE9 + x);
CODE_279E5B:
    Asl();
    Sta(0x03);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x55);  // #!Define_SMB3_SpriteID_NorSpr055_WindupBobOmb
    if (!Z()) goto CODE_279E67;
    IncM(0x03);
CODE_279E67:
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x04);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x07);
    Lda(0x0669 + x);
    Asl();
    Sta(0x05);
    Lda(0xDE);
    Asl();
    Clc();
    AdcM(0xDE);
    Tax();
    Lda(kDATA_21B47F + x);
    Sta(0xD8);
    Lda(kDATA_21B47F + 0x01 + x);
    Sta(0xD9);
    Lda(kDATA_21B47F + 0x02 + x);
    Sta(0xDA);
    LdaLongY(0xD8);
    Clc();
    AdcM(0x05);
    Sta(0x05);
    Tax();
    Ldy(0x9B);
    Lda(0x00C6 + y);
    Sta(0x06);
    Tay();
}

// CODE_279EA1 ($279EA0; line 65750): one of the generic sprite drawings.
void LevelEngine::CODE_279EA1() {
    CODE_279DF9();
    CODE_279F91();
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(0x2F);  // #!Define_SMB3_SpriteID_NorSpr02F_Boo
    if (!Z()) goto CODE_279EBB;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    CODE_29A412();
CODE_279EBB:
    return;
}

// CODE_279EBC ($279EBB; line 65763).
void LevelEngine::CODE_279EBC() {
    CODE_279EA1();
}

// CODE_279EC0 ($279EBF; line 65769).
void LevelEngine::CODE_279EC0() {
    CODE_279EA1();
    Rep(0x10);
    Ldy(0x00C6 + x);
    Lda(OAMBuffer::Prop(0x00) + y);
    And(0xBF);
    Sta(OAMBuffer::Prop(0x00) + y);
    Sta(OAMBuffer::Prop(0x02) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Sep(0x10);
}

// CODE_279EDE ($279EDD; line 65783).
void LevelEngine::CODE_279EDE() {
    CODE_279EC0();
}

// CODE_279EE2 ($279EE1; line 65789).
void LevelEngine::CODE_279EE2() {
    CODE_279F12();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x07F3 + y);
    And(0xBF);
    Sta(0x07F3 + y);
    Sta(0x07FB + y);
    Ora(0x40);
    Sta(0x07F7 + y);
    Sta(0x07FF + y);
    Lda(OAMBuffer::Prop(0x00) + y);
    And(0xBF);
    Sta(OAMBuffer::Prop(0x00) + y);
    Sta(OAMBuffer::Prop(0x02) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Sep(0x10);
}

// CODE_279F12 ($279F11; line 65814): another generic sprite drawing.
void LevelEngine::CODE_279F12() {
    CODE_279DF9();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Asl();
    Clc();
    AdcM(0x05);
    Sta(0x05);
    Tax();
    Lda(0x02);
    if (!N()) goto CODE_279F28;
    Inx();
    Inx();
CODE_279F28:
    CODE_279F91();
    Rep(0x20);
    Ldx(0x9B);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    LsrM(0x04);
    Ldx(0x05);
    Lda(0x02);
    if (N()) goto CODE_279F44;
    Inx();
    Inx();
CODE_279F44:
    LdaImm(0x10);
    Clc();
    AdcM(0x00);
    Sta(0x00);
    CODE_279F91();
    Ldx(0x9B);
}

// CODE_279F52 ($279F51; line 65851).
void LevelEngine::CODE_279F52() {
    CODE_279F12();
}

// CODE_279F56 ($279F55; line 65857).
void LevelEngine::CODE_279F56() {
    CODE_279DF9();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Clc();
    AdcM(0x05);
    Sta(0x05);
    Tax();
    CODE_27A07A();
    Ldx(0x9B);
}

// CODE_279F6C ($279F6B; line 65869).
void LevelEngine::CODE_279F6C() {
    CODE_279F56();
}

// CODE_279F91 ($279F90; line 65904): write the sprite's OAM tiles.
void LevelEngine::CODE_279F91() {
    Ldy(0x9B);
    Rep(0x30);
    Lda(0x00C6 + y);
    Tay();
    Sep(0x20);
    Lda(0x04);
    Lsr();
    if (!C()) goto CODE_279FA3;
    CODE_27A077();
    return;
CODE_279FA3:
    Lda(0x00);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x02) + y);
    Sta(OAMBuffer::YDisp(0x03) + y);
    Lda(0x01);
    Sta(OAMBuffer::XDisp(0x00) + y);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Sta(OAMBuffer::XDisp(0x03) + y);
    Phy();
    Phx();
    Txy();
    Rep(0x20);
    Lda(0xDE);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Sep(0x20);
    Lda(kDATA_21B48E + x);
    Sta(0xD8);
    Lda(kDATA_21B48E + 0x01 + x);
    Sta(0xD9);
    Lda(kDATA_21B48E + 0x02 + x);
    Sta(0xDA);
    LdaLongY(0xD8);
    Pha();
    Iny();
    LdaLongY(0xD8);
    Sta(0xD9);
    Pla();
    Sta(0xD8);
    Plx();
    Ply();
    Lda(0xD8);
    Sta(OAMBuffer::Tile(0x00) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x02) + y);
    Lda(0xD9);
    Sta(OAMBuffer::Tile(0x01) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(0x02);
    OraM(0x03);
    Sta(OAMBuffer::Prop(0x00) + y);
    Sta(OAMBuffer::Prop(0x02) + y);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Bit(0x02);
    if (!V()) goto CODE_27A036;
    Lda(OAMBuffer::Tile(0x00) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x01) + y);
    Sta(OAMBuffer::Tile(0x00) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x01) + y);
    Lda(OAMBuffer::Tile(0x02) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x03) + y);
    Sta(OAMBuffer::Tile(0x02) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x03) + y);
CODE_27A036:
    Bit(0x02);
    if (!N()) goto CODE_27A056;
    Lda(OAMBuffer::Tile(0x00) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x02) + y);
    Sta(OAMBuffer::Tile(0x00) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x02) + y);
    Lda(OAMBuffer::Tile(0x01) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x03) + y);
    Sta(OAMBuffer::Tile(0x01) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x03) + y);
CODE_27A056:
    Rep(0x20);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x07);
    Rol();
    Rol();
    Php();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x00) + y);
    Sta(OAMTileSizeBuffer::Slot(0x02) + y);
    Plp();
    Rol();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x01) + y);
    Sta(OAMTileSizeBuffer::Slot(0x03) + y);
    Ply();
    CODE_27A077();
}

// CODE_27A077 ($27A076; line 66021).
void LevelEngine::CODE_27A077() {
    Sep(0x30);
}

// CODE_27A07A ($27A079; line 66027).
void LevelEngine::CODE_27A07A() {
    Ldy(0x9B);
    Rep(0x30);
    Lda(0x00C6 + y);
    Tay();
    Sep(0x20);
    Lda(0x04);
    Lsr();
    if (C()) { CODE_27A077(); return; }
    Lda(0x00);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Sta(OAMBuffer::YDisp(0x02) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x03) + y);
    Sta(OAMBuffer::YDisp(0x04) + y);
    Sta(OAMBuffer::YDisp(0x05) + y);
    Lda(0x01);
    Sta(OAMBuffer::XDisp(0x00) + y);
    Sta(OAMBuffer::XDisp(0x03) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Sta(OAMBuffer::XDisp(0x05) + y);
    Phy();
    Phx();
    Txy();
    Rep(0x20);
    Lda(0xDE);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Sep(0x20);
    Lda(kDATA_21B48E + x);
    Sta(0xD8);
    Lda(kDATA_21B48E + 0x01 + x);
    Sta(0xD9);
    Lda(kDATA_21B48E + 0x02 + x);
    Sta(0xDA);
    LdaLongY(0xD8);
    Sta(0xDB);
    Iny();
    LdaLongY(0xD8);
    Sta(0xDC);
    Iny();
    LdaLongY(0xD8);
    Sta(0xDD);
    Plx();
    Ply();
    Lda(0xDB);
    Sta(OAMBuffer::Tile(0x00) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(0xDC);
    Sta(OAMBuffer::Tile(0x01) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x04) + y);
    Lda(0xDD);
    Sta(OAMBuffer::Tile(0x02) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x05) + y);
    Lda(0x02);
    OraM(0x03);
    Sta(OAMBuffer::Prop(0x00) + y);
    Sta(OAMBuffer::Prop(0x03) + y);
    Sta(OAMBuffer::Prop(0x01) + y);
    Sta(OAMBuffer::Prop(0x04) + y);
    Sta(OAMBuffer::Prop(0x02) + y);
    Sta(OAMBuffer::Prop(0x05) + y);
    Bit(0x02);
    if (!N()) goto CODE_27A14B;
    Lda(OAMBuffer::Tile(0x00) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x03) + y);
    Sta(OAMBuffer::Tile(0x00) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x03) + y);
    Lda(OAMBuffer::Tile(0x01) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x04) + y);
    Sta(OAMBuffer::Tile(0x01) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x04) + y);
    Lda(OAMBuffer::Tile(0x02) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x05) + y);
    Sta(OAMBuffer::Tile(0x02) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x05) + y);
CODE_27A14B:
    Bit(0x02);
    if (!V()) goto CODE_27A16B;
    Lda(OAMBuffer::Tile(0x00) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x02) + y);
    Sta(OAMBuffer::Tile(0x00) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x02) + y);
    Lda(OAMBuffer::Tile(0x03) + y);
    Pha();
    Lda(OAMBuffer::Tile(0x05) + y);
    Sta(OAMBuffer::Tile(0x03) + y);
    Pla();
    Sta(OAMBuffer::Tile(0x05) + y);
CODE_27A16B:
    Rep(0x20);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x07);
    Rol();
    Rol();
    Sta(0x09);
    Php();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x00) + y);
    Sta(OAMTileSizeBuffer::Slot(0x03) + y);
    Lda(0x09);
    Plp();
    Rol();
    Php();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x01) + y);
    Sta(OAMTileSizeBuffer::Slot(0x04) + y);
    Plp();
    Rol();
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0x02) + y);
    Sta(OAMTileSizeBuffer::Slot(0x05) + y);
    Ply();
    Sep(0x30);
}

// CODE_27A19E ($27A19D; line 66173): pick a free OAM slot for the sprite,
// from a random start.
void LevelEngine::CODE_27A19E() {
    Phx();
    LdyImm(0x07);
    CODE_27A1A1();
}

// CODE_27A1A1 ($27A1A0; line 66176).
void LevelEngine::CODE_27A1A1() {
    Sty(0x06);
    Ldx(0x9B);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x07);
    Clc();
    AdcM(0x06);
    Tay();
    Lda(kDATA_21AFFB + y);
    Tay();
    Sty(0x08);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) { CODE_27A1D2(); return; }
    CODE_27A1B9();
}

// CODE_27A1B9 ($27A1B8; line 66189).
void LevelEngine::CODE_27A1B9() {
    Ldy(0x06);
    Dey();
    if (!N()) { CODE_27A1A1(); return; }
    CODE_27A203();
    if (C()) goto CODE_27A1F2;
    LdxImm(0x20);
    Lda(Ram::Global_RandomByte02);
    if (!N()) goto CODE_27A1CC;
    LdxImm(0x30);
CODE_27A1CC:
    Stx(0xD8);
    Stz(0xD9);
CODE_27A1F2:  // CODE_27A1D2's tail
    Sep(0x10);
    Ldx(0xD8);
    Stx(0x06);
    Txy();
    Plx();
    Lda(0xD8);
    Sta(0xC6 + x);
    Lda(0xD9);
    Sta(0xC7 + x);
}

// CODE_27A1D2 ($27A1D1; line 66204).
void LevelEngine::CODE_27A1D2() {
    Tya();
    Clc();
    AdcM(0x055D);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21AF6E + y);
    Sta(0xD8);
    Sep(0x20);
    Rep(0x10);
    Ldx(0xD8);
    Lda(OAMBuffer::YDisp(0x00) + x);
    Cmp(0xF0);
    if (Z()) goto CODE_27A1F2;
    Sep(0x10);
    CODE_27A1B9();
    return;
CODE_27A1F2:
    Sep(0x10);
    Ldx(0xD8);
    Stx(0x06);
    Txy();
    Plx();
    Lda(0xD8);
    Sta(0xC6 + x);
    Lda(0xD9);
    Sta(0xC7 + x);
}

// CODE_27A203 ($27A202; line 66234): find a free OAM slot in DATA_21AF6E;
// carry set when found.
void LevelEngine::CODE_27A203() {
    Phx();
    Rep(0x30);
    LdyImm(0x000E);
CODE_27A209:
    Lda(kDATA_21AF6E + y);
    Sta(0xD8);
    Tax();
    Lda(OAMBuffer::YDisp(0x00) + x);
    And(0x00FF);
    Cmp(0x00F0);
    if (Z()) goto CODE_27A223;
    Dey();
    Dey();
    if (!N()) goto CODE_27A209;
    Sep(0x30);
    Plx();
    Clc();
    return;
CODE_27A223:
    Sep(0x30);
    Plx();
    Sec();
}

// SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main ($27A27C; line 66315): the
// sprite's horizontal off-screen bits, by DATA_21B047's width.
void LevelEngine::SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B047 + y);
    And(0x70);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Entry2();
}

// SMB3_CheckIfSpriteIsHorizontallyOffScreen_Entry2 ($27A289; line 66325).
void LevelEngine::SMB3_CheckIfSpriteIsHorizontallyOffScreen_Entry2() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!N()) goto CODE_27A297;
    LdaImm(0xFC);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    return;
CODE_27A297:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
CODE_27A29C:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0F);
    Rep(0x20);
    Lda(kDATA_21B00A + y);
    And(0x00FF);
    Clc();
    AdcM(0x0E);
    Sec();
    SbcM(0x0210);
    Cmp(0x0100);
    if (!C()) goto CODE_27A2C3;
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    OraM(kDATA_21B010 + y);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
CODE_27A2C3:
    Sep(0x20);
    Dey();
    if (!N()) goto CODE_27A29C;
}

// SMB3_CheckIfSpriteIsVerticallyOffScreen_Main ($27A2C8; line 66363): the
// vertical off-screen bits.
void LevelEngine::SMB3_CheckIfSpriteIsVerticallyOffScreen_Main() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B047 + y);
    And(0x0C);
    Lsr();
    Lsr();
    Tay();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2();
}

// SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2 ($27A2D3; line 66371).
void LevelEngine::SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2() {
    LdaImm(0x01);
    Sta(0x02);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x01);
CODE_27A2E5:
    Lda(0x01);
    Clc();
    Adc(0x10);
    Sta(0x01);
    if (!C()) goto CODE_27A2F0;
    IncM(0x00);
CODE_27A2F0:
    Lda(0x01);
    Sec();
    SbcM(0x0543);
    Sta(0x03);
    Lda(0x00);
    SbcM(0x0542);
    if (!Z()) goto CODE_27A305;
    Lda(0x03);
    Cmp(0xF0);
    if (!C()) goto CODE_27A30D;
CODE_27A305:
    Lda(0x02);
    OraM(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(Ram::Level_NorSpr_YOffscreenFlag + x);
CODE_27A30D:
    AslM(0x02);
    Dey();
    if (!N()) goto CODE_27A2E5;
}

// CODE_27A313 ($27A312; line 66412).
void LevelEngine::CODE_27A313() {
    CODE_27A31C();
}

// CODE_27A317 ($27A316; line 66416).
void LevelEngine::CODE_27A317() {
    CODE_27A320();
}

// CODE_27A31B ($27A31A; line 66420).
void LevelEngine::CODE_27A31B() {
}

// CODE_27A31C ($27A31B; line 66423): the sprite against the player: carry set
// on contact.
void LevelEngine::CODE_27A31C() {
    LdaImm(0x01);
    CODE_27A322();
}

// CODE_27A320 ($27A31F; line 66427).
void LevelEngine::CODE_27A320() {
    LdaImm(0x00);
    CODE_27A322();
}

// CODE_27A322 ($27A321; line 66429).
void LevelEngine::CODE_27A322() {
    Sta(0x0F);
    Lda(0x0797 + x);
    And(0xFC);
    Sta(0x0797 + x);
    Clc();
    Lda(Ram::Level_Player_DeathState);
    OraM(0x0583);
    OraM(Ram::Level_Player_BehindLayer1Flag);
    if (!Z()) { CODE_27A31B(); return; }
    CODE_27A414();
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_27A348;
    LdaImm(0x00);
    Ldy(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_27A348;
    LdaImm(0x01);
CODE_27A348:
    Asl();
    Asl();
    Tay();
    Lda(Ram::Level_Player_OnScreenXPos);
    Clc();
    AdcM(kDATA_21B016 + y);
    Sta(0x02);
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    AdcM(kDATA_21B016 + 0x02 + y);
    Sta(0x06);
    Lda(kDATA_21B016 + 0x01 + y);
    Sta(0x03);
    Lda(kDATA_21B016 + 0x03 + y);
    Sta(0x07);
    CODE_27A460();
    if (!C()) { CODE_27A31B(); return; }
    Sta(0x00);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_27A399;
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_Player_XPosHi);
    SbcM(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0D);
    if (!N()) goto CODE_27A391;
    Lda(0x0E);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0E);
    Lda(0x0D);
    Eor(0xFF);
    Adc(0x00);
    Sta(0x0D);
CODE_27A391:
    Lda(0x0D);
    if (!Z()) goto CODE_27A408;
    Lda(0x0E);
    if (N()) goto CODE_27A408;
CODE_27A399:
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_Player_YPosHi);
    SbcM(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0D);
    if (!N()) goto CODE_27A3B8;
    Lda(0x0E);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x0E);
    Lda(0x0D);
    Eor(0xFF);
    Adc(0x00);
    Sta(0x0D);
CODE_27A3B8:
    Lda(0x0D);
    if (!Z()) goto CODE_27A408;
    Lda(0x0E);
    if (N()) goto CODE_27A408;
    Lda(0x0B);
    Lsr();
    if (!C()) goto CODE_27A3D4;
    Lda(0x00);
    Sec();
    SbcM(0x0A);
    Cmp(0x08);
    if (N()) goto CODE_27A3D4;
    Lda(0x0B);
    Eor(0x01);
    Sta(0x0B);
CODE_27A3D4:
    Lda(0x0B);
    OraM(0x0797 + x);
    Sta(0x0797 + x);
    Lda(Ram::Level_Player_StarPowerTimer);
    if (Z()) goto CODE_27A40A;
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x80);
    if (!Z()) goto CODE_27A40A;
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xC8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x03);  // #!Define_SMAS_Sound0060_KickShell
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x05);
    CODE_278A94();
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21B01E + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_27A408:
    Clc();
    return;
CODE_27A40A:
    Lda(0x0F);
    if (!Z()) goto CODE_27A412;
    CODE_27A49D();
CODE_27A412:
    Sec();
}

// CODE_27A414 ($27A413; line 66556): the sprite's clipping box (DATA_21AE78)
// for sprite contact.
void LevelEngine::CODE_27A414() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x0F);
    Asl();
    Asl();
    Tay();
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(kDATA_21AE38 + y);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Clc();
    AdcM(kDATA_21AE38 + 0x02 + y);
    Sta(0x04);
    Lda(kDATA_21AE38 + 0x01 + y);
    Sta(0x01);
    Lda(kDATA_21AE38 + 0x03 + y);
    Sta(0x05);
}

// CODE_27A43A ($27A439; line 66581): the other sprite's clipping box.
void LevelEngine::CODE_27A43A() {
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x0F);
    Asl();
    Asl();
    Tay();
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    AdcM(kDATA_21AE38 + y);
    Sta(0x02);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Clc();
    AdcM(kDATA_21AE38 + 0x02 + y);
    Sta(0x06);
    Lda(kDATA_21AE38 + 0x01 + y);
    Sta(0x03);
    Lda(kDATA_21AE38 + 0x03 + y);
    Sta(0x07);
}

// CODE_27A460 ($27A45F; line 66604): the distance test on $00-$07; the result
// is the last compare's carry.
void LevelEngine::CODE_27A460() {
    LdyImm(0x00);
    Sty(0x0B);
    Lda(0x02);
    Sec();
    SbcM(0x00);
    Sta(0x0A);
    Asl();
    Lda(0x01);
    if (!C()) goto CODE_27A47C;
    Lda(0x0A);
    Eor(0xFF);
    Sta(0x0A);
    IncM(0x0A);
    IncM(0x0B);
    Lda(0x03);
CODE_27A47C:
    CmpM(0x0A);
    if (!C()) goto CODE_27A49C;
    AslM(0x0B);
    Lda(0x06);
    Sec();
    SbcM(0x04);
    Sta(0x0A);
    Asl();
    Lda(0x05);
    if (!C()) goto CODE_27A49A;
    Lda(0x0A);
    Eor(0xFF);
    Sta(0x0A);
    IncM(0x0A);
    IncM(0x0B);
    Lda(0x07);
CODE_27A49A:
    CmpM(0x0A);
CODE_27A49C:
    return;
}

// CODE_27A49D ($27A49C; line 66644): the ID's stepped-on routine
// (DATA_288438).
void LevelEngine::CODE_27A49D() {
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    const uint8_t id = a;
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tax();
    Sep(0x20);
    Lda(kDATA_288438 + x);
    Sta(0x00);
    Lda(kDATA_288438 + 0x01 + x);
    Sta(0x01);
    Lda(kDATA_288438 + 0x02 + x);
    Sta(0x02);
    Sep(0x10);
    Ldx(0x9B);
    // JMP [$0000]: the sprite ID's stepped-on routine.
    switch (id) {
        case 0x00: case 0x02: case 0x03: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0F:
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x1C: case 0x1D: case 0x1F: case 0x20:
            SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3(); return;  // the same address
        case 0x0B:
            CODE_288CD4(); return;
        case 0x0C:
            CODE_288D47(); return;
        case 0x0D:
            CODE_288E94(); return;
        case 0x0E:
            CODE_28978D(); return;
        case 0x19:
            CODE_289058(); return;
        case 0x1B:
            CODE_28917E(); return;
        case 0x1E:
            CODE_289295(); return;
        case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2D: case 0x2E: case 0x34:
        case 0x38: case 0x3A: case 0x3E: case 0x40: case 0x47: case 0x48: case 0x49: case 0x4A:
        case 0x4C: case 0x4D: case 0x4E: case 0x4F: case 0x50: case 0x51: case 0x53: case 0x54:
        case 0x55: case 0x56: case 0x57: case 0x58: case 0x59: case 0x5C: case 0x5D: case 0x5E:
        case 0x5F: case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66:
        case 0x67: case 0x6A: case 0x6B: case 0x90: case 0x91: case 0x92: case 0x93: case 0x94:
        case 0x95: case 0x96: case 0x97: case 0x98: case 0x99: case 0x9A: case 0x9B: case 0x9C:
        case 0x9D: case 0x9F: case 0xA1: case 0xA2: case 0xA5: case 0xA7: case 0xA8: case 0xA9:
        case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
            SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); return;  // some at the same address
        case 0x2A: case 0x2F: case 0x30: case 0x31: case 0x32: case 0x33: case 0x39: case 0x3B:
        case 0x3D: case 0x42: case 0x43: case 0x45: case 0x46:
            CODE_28CEA8(); return;
        case 0x35:
            SMB3_NorSpr035_ToadHouseChestItem_SteppedOnRt_Main(); return;
        case 0x36:
            SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_SteppedOnRt_Main(); return;
        case 0x37:
            SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_SteppedOnRt_Main(); return;
        case 0x3C:
            SMB3_NorSpr03C_LineGuidedWoodPlatform_SteppedOnRt_Main(); return;
        case 0x3F:
            CODE_28C4FD(); return;
        case 0x41:
            CODE_28CD6E(); return;
        case 0x44:
            SMB3_NorSpr044_FallingWoodPlatform_SteppedOnRt_Main(); return;
        case 0x4B:
            SMB3_NorSpr04B_BoomBoom_SteppedOnRt_Main(); return;
        case 0x52:
            SMB3_NorSpr052_MiniChest_SteppedOnRt_Main(); return;
        case 0x5A:
            SMB3_NorSpr05A_SingleClockwiseRotoDisc_SteppedOnRt_Main(); return;
        case 0x5B:
            SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_SteppedOnRt_Main(); return;
        case 0x9E:
            SMB3_NorSpr09E_Podoboo_SteppedOnRt_Main(); return;
        case 0xA0:
            SMB3_NorSpr0A0_GreenClassicPiranhaPlant_SteppedOnRt_Main(); return;
        case 0xA3:
            SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_SteppedOnRt_Main(); return;
        case 0xA4:
            SMB3_NorSpr0A4_GreenVenusFireTrap_SteppedOnRt_Main(); return;
        case 0xA6:
            SMB3_NorSpr0A6_RedVenusFireTrap_SteppedOnRt_Main(); return;
        case 0xAA:
            SMB3_NorSpr0AA_AirshipPropeller_SteppedOnRt_Main(); return;
        case 0x01:
            CODE_288715(); return;  // M7
        case 0x04:
            CODE_288822(); return;  // M7
        case 0x05:
            CODE_2888BF(); return;  // M7
        case 0x0A:
            CODE_288C47(); return;  // M7
        case 0x1A:
            CODE_289099(); return;  // M7
        case 0x21: case 0x22: case 0x23:
            CODE_289489(); return;  // M7
        case 0x24: case 0x2C:
            CODE_28B8B7(); return;  // M7
        case 0x2B:
            CODE_28BFB2(); return;  // M7
        default: Untranslated(IdMessage("DATA_288438", id));
    }
}

} // namespace Games::SMB3
