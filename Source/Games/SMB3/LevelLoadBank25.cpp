// The level loader's bank-$25 routines (M3 Unit 1; see LevelLoader.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (every label used here sits at its
// name). The generators write Map16 tiles through [$2E],y at the object's
// position $0700 (CODE_209B2A); CODE_23BEBB steps one column right (into the
// next screen after column $F) and CODE_2AB73A clears the tile's byte in
// the attribute plane.

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_258927 = 0x258927;
constexpr uint32_t kDATA_25894C = 0x25894C;
constexpr uint32_t kDATA_258A0B = 0x258A0B;
constexpr uint32_t kDATA_258A89 = 0x258A89;
constexpr uint32_t kDATA_258A8E = 0x258A8E;
constexpr uint32_t kDATA_258A93 = 0x258A93;
constexpr uint32_t kDATA_258B1B = 0x258B1B;
constexpr uint32_t kDATA_258B1D = 0x258B1D;
constexpr uint32_t kDATA_258B5B = 0x258B5B;
constexpr uint32_t kDATA_258B5E = 0x258B5E;
constexpr uint32_t kDATA_258B61 = 0x258B61;
constexpr uint32_t kDATA_258BEB = 0x258BEB;
constexpr uint32_t kDATA_258BED = 0x258BED;
constexpr uint32_t kDATA_258C21 = 0x258C21;
constexpr uint32_t kDATA_258C25 = 0x258C25;
constexpr uint32_t kDATA_258C29 = 0x258C29;
constexpr uint32_t kDATA_258C2D = 0x258C2D;
constexpr uint32_t kDATA_258C66 = 0x258C66;
constexpr uint32_t kDATA_258CC6 = 0x258CC6;
constexpr uint32_t kDATA_258CC8 = 0x258CC8;
constexpr uint32_t kDATA_258CCA = 0x258CCA;
constexpr uint32_t kDATA_258D27 = 0x258D27;
constexpr uint32_t kDATA_258D29 = 0x258D29;
constexpr uint32_t kDATA_258D2B = 0x258D2B;
constexpr uint32_t kDATA_258E3D = 0x258E3D;
constexpr uint32_t kDATA_258E41 = 0x258E41;
constexpr uint32_t kDATA_258EDF = 0x258EDF;
constexpr uint32_t kDATA_258F4A = 0x258F4A;
constexpr uint32_t kDATA_258F4E = 0x258F4E;
constexpr uint32_t kDATA_258F52 = 0x258F52;
constexpr uint32_t kDATA_258FCB = 0x258FCB;
constexpr uint32_t kDATA_25B062 = 0x25B062;
constexpr uint32_t kDATA_25B087 = 0x25B087;
constexpr uint32_t kDATA_25B134 = 0x25B134;
constexpr uint32_t kDATA_25B1B2 = 0x25B1B2;
constexpr uint32_t kDATA_25B1B9 = 0x25B1B9;
constexpr uint32_t kDATA_25B1C0 = 0x25B1C0;
constexpr uint32_t kDATA_25B1C7 = 0x25B1C7;
constexpr uint32_t kDATA_25B232 = 0x25B232;
constexpr uint32_t kDATA_25B235 = 0x25B235;
constexpr uint32_t kDATA_25B238 = 0x25B238;
constexpr uint32_t kDATA_25B282 = 0x25B282;
constexpr uint32_t kDATA_25B284 = 0x25B284;
constexpr uint32_t kDATA_25B2EC = 0x25B2EC;
constexpr uint32_t kDATA_25B303 = 0x25B303;
constexpr uint32_t kDATA_25B338 = 0x25B338;
constexpr uint32_t kDATA_25B36D = 0x25B36D;
constexpr uint32_t kDATA_25B3BA = 0x25B3BA;
constexpr uint32_t kDATA_25B45F = 0x25B45F;
constexpr uint32_t kDATA_25B462 = 0x25B462;
constexpr uint32_t kDATA_25B464 = 0x25B464;
constexpr uint32_t kDATA_25B4CE = 0x25B4CE;
constexpr uint32_t kDATA_25B4D2 = 0x25B4D2;
constexpr uint32_t kDATA_25B4D6 = 0x25B4D6;
constexpr uint32_t kDATA_25B527 = 0x25B527;
constexpr uint32_t kDATA_25B52B = 0x25B52B;
constexpr uint32_t kDATA_25B52F = 0x25B52F;
constexpr uint32_t kDATA_25B5C7 = 0x25B5C7;
constexpr uint32_t kDATA_25B5C9 = 0x25B5C9;
constexpr uint32_t kDATA_25B5CB = 0x25B5CB;
constexpr uint32_t kDATA_25B612 = 0x25B612;
constexpr uint32_t kDATA_25B614 = 0x25B614;
constexpr uint32_t kDATA_25B619 = 0x25B619;
constexpr uint32_t kDATA_25B665 = 0x25B665;
constexpr uint32_t kDATA_25B68F = 0x25B68F;
constexpr uint32_t kDATA_25B691 = 0x25B691;
constexpr uint32_t kDATA_25D538 = 0x25D538;
constexpr uint32_t kDATA_25D55D = 0x25D55D;
constexpr uint32_t kDATA_25D625 = 0x25D625;
constexpr uint32_t kDATA_25D6C0 = 0x25D6C0;
constexpr uint32_t kDATA_25D70B = 0x25D70B;
constexpr uint32_t kDATA_25D764 = 0x25D764;
constexpr uint32_t kDATA_25D829 = 0x25D829;
constexpr uint32_t kDATA_25D874 = 0x25D874;
constexpr uint32_t kDATA_25D8CD = 0x25D8CD;
constexpr uint32_t kDATA_25DB3C = 0x25DB3C;
constexpr uint32_t kDATA_25DB67 = 0x25DB67;
constexpr uint32_t kDATA_25DEFB = 0x25DEFB;
constexpr uint32_t kDATA_25DF5D = 0x25DF5D;
constexpr uint32_t kDATA_25DFBC = 0x25DFBC;
constexpr uint32_t kDATA_25DFCF = 0x25DFCF;

} // namespace

// SMB3_InitializeTileset06Level_UnderwaterAndSnowyPlain_Main ($258868; line
// 104883): the layout filled with tile $8A, then the header.
void LevelLoader::SMB3_InitializeTileset06Level_UnderwaterAndSnowyPlain_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x8A);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_InitializeTileset07Level_ToadHouse_Main ($25887D; line 104903): the
// first $C0 columns $42, then columns $30-$DF of the second half $48 and
// the last $10 alternating $0A/$0B.
void LevelLoader::SMB3_InitializeTileset07Level_ToadHouse_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x42);
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    LdxImm(0x30);
    do {
        LdaImm(0x48);
        CODE_20986D();
        Inx();
        Cpx(0xE0);
    } while (!Z());
    do {
        LdaImm(0x0A);
        CODE_20986D();
        Inx();
        LdaImm(0x0B);
        CODE_20986D();
        Inx();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// CODE_2588AD ($2588AD; line 47434): A into column X of a vertical level's
// 16 rows ($F0 apart), 0 into the attribute plane's, then INX. DB = $7E
// inside.
void LevelLoader::CODE_2588AD() {
    Phb();
    LdyImm(0x7E);  // #$7E2000>>16
    Phy();
    Plb();
    Sta(Abs(0x2000) + x);
    Sta(Abs(0x20F0) + x);
    Sta(Abs(0x21E0) + x);
    Sta(Abs(0x22D0) + x);
    Sta(Abs(0x23C0) + x);
    Sta(Abs(0x24B0) + x);
    Sta(Abs(0x25A0) + x);
    Sta(Abs(0x2690) + x);
    Sta(Abs(0x2780) + x);
    Sta(Abs(0x2870) + x);
    Sta(Abs(0x2960) + x);
    Sta(Abs(0x2A50) + x);
    Sta(Abs(0x2B40) + x);
    Sta(Abs(0x2C30) + x);
    Sta(Abs(0x2D20) + x);
    Sta(Abs(0x2E10) + x);
    Stz(Abs(0x4000) + x);
    Stz(Abs(0x40F0) + x);
    Stz(Abs(0x41E0) + x);
    Stz(Abs(0x42D0) + x);
    Stz(Abs(0x43C0) + x);
    Stz(Abs(0x44B0) + x);
    Stz(Abs(0x45A0) + x);
    Stz(Abs(0x4690) + x);
    Stz(Abs(0x4780) + x);
    Stz(Abs(0x4870) + x);
    Stz(Abs(0x4960) + x);
    Stz(Abs(0x4A50) + x);
    Stz(Abs(0x4B40) + x);
    Stz(Abs(0x4C30) + x);
    Stz(Abs(0x4D20) + x);
    Stz(Abs(0x4E10) + x);
    Inx();
    Plb();
}

// SMB3_InitializeTileset08Level_PyramidAndPrison_Main ($258915; line
// 104938): the vertical layout filled with tile $8D, then the header.
void LevelLoader::SMB3_InitializeTileset08Level_PyramidAndPrison_Main() {
    LdxImm(0x00);
    Phy();
    do {
        LdaImm(0x8D);
        CODE_2588AD();
        Cpx(0xF0);
    } while (!Z());
    Ply();
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessPyramidAndPrisonResizableObjects ($25892F; line 47488):
// tilesets 6-8's resizable objects -- the object's bank ($0E >> 5) picks a
// base in DATA_258927, plus its type ($0706 >> 4), minus 1.
void LevelLoader::SMB3_ProcessPyramidAndPrisonResizableObjects() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    AdcM(kDATA_258927 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_25894C)) {
        case 0x00: CODE_258A98(); return;
        case 0x01: CODE_258B1F(); return;
        case 0x02: CODE_258B8C(); return;
        case 0x03: CODE_258BC5(); return;
        case 0x04: CODE_258BC6(); return;
        case 0x05: CODE_258BCB(); return;
        case 0x06: CODE_258BCC(); return;
        case 0x07: CODE_258BCD(); return;
        case 0x08: CODE_258BEA(); return;
        case 0x09: CODE_258EC3(); return;
        case 0x0A: CODE_258EE1(); return;
        case 0x0B: CODE_258F20(); return;
        case 0x0C: case 0x0D: CODE_258BEF(); return;
        case 0x0E: CODE_258C68(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: CODE_23A811(); return;
        case 0x2E: CODE_23A91B(); return;
        case 0x2F: CODE_258C8C(); return;
        case 0x30: CODE_258CCC(); return;
        case 0x31: CODE_258D2D(); return;
        case 0x32: CODE_258D93(); return;
        case 0x33: CODE_258DA8(); return;
        case 0x34: CODE_23B042(); return;
        case 0x35: CODE_258BCE(); return;
        case 0x36: CODE_258DC4(); return;
        case 0x37: CODE_23B074(); return;
        case 0x38: CODE_258C62(); return;
        case 0x39: CODE_258DD9(); return;
        case 0x3A: CODE_2A85CF(); return;
        default: DispatchOverrun("DATA_25894C", a);
    }
}

// SMB3_ProcessPyramidAndPrisonResizableObjects_Main ($25892F; line 47489): the same code as SMB3_ProcessPyramidAndPrisonResizableObjects.
void LevelLoader::SMB3_ProcessPyramidAndPrisonResizableObjects_Main() { SMB3_ProcessPyramidAndPrisonResizableObjects(); }

// SMB3_ProcessToadHouseResizableObjects_Main ($25892F; line 47487): the same code as SMB3_ProcessPyramidAndPrisonResizableObjects.
void LevelLoader::SMB3_ProcessToadHouseResizableObjects_Main() { SMB3_ProcessPyramidAndPrisonResizableObjects(); }

// SMB3_ProcessUnderwaterAndSnowyPlainResizableObjects_Main ($25892F; line 47485): the same code as SMB3_ProcessPyramidAndPrisonResizableObjects.
void LevelLoader::SMB3_ProcessUnderwaterAndSnowyPlainResizableObjects_Main() { SMB3_ProcessPyramidAndPrisonResizableObjects(); }

// CODE_2589FD ($2589FD; line 47574): tilesets 6-8's static objects,
// indexed by ($0E & $E0) >> 1 + $0706.
void LevelLoader::CODE_2589FD() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_258A0B)) {
        case 0x00: case 0x01: case 0x02: case 0x03: CODE_258C31(); return;
        case 0x04: case 0x05: case 0x06: case 0x07: CODE_258E45(); return;
        case 0x08: CODE_258F56(); return;
        case 0x09: CODE_258FA2(); return;
        case 0x0A: CODE_23A699(); return;
        case 0x0B: CODE_258E5D(); return;
        case 0x0C: CODE_258C80(); return;
        case 0x0D: CODE_258E65(); return;
        case 0x0E: case 0x0F: CODE_258FCD(); return;
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_258A0B", a);
    }
}

// CODE_258A98 ($258A98; line 47638).
void LevelLoader::CODE_258A98() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x91);
    if (!Z()) goto CODE_258AAD;
    LdaImm(0xBA);
    CODE_258AAF();
    return;
CODE_258AAD:
    LdaImm(0x91);
    CODE_258AAF();
}

// CODE_258AAF ($258AAF; line 47651).
void LevelLoader::CODE_258AAF() {
    StaLongY(0x2E);
    Iny();
    LdaLongY(0x2E);
    Cmp(0x92);
    if (!Z()) goto CODE_258ABD;
    LdaImm(0xBB);
    CODE_258ABF();
    return;
CODE_258ABD:
    LdaImm(0x92);
    CODE_258ABF();
}

// CODE_258ABF ($258ABF; line 47662).
void LevelLoader::CODE_258ABF() {
    StaLongY(0x2E);
    CODE_258ACF();
}

// CODE_258AC4 ($258AC4; line 47666).
void LevelLoader::CODE_258AC4() {
    CODE_258AED();
    StaLongY(0x2E);
    Iny();
    CODE_258B04();
    StaLongY(0x2E);
    CODE_258ACF();
}

// CODE_258ACF ($258ACF; line 47672).
void LevelLoader::CODE_258ACF() {
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!Z()) { CODE_258AC4(); return; }
    LdaImm(0x91);
    StaLongY(0x2E);
    Iny();
    LdaImm(0x92);
    StaLongY(0x2E);
}

// CODE_258AED ($258AED; line 47690).
void LevelLoader::CODE_258AED() {
    LdxImm(0x04);
    LdaLongY(0x2E);
CODE_258AF1:
    CmpM(kDATA_258A89 + x);
    if (Z()) goto CODE_258AFF;
    Dex();
    if (!N()) goto CODE_258AF1;
    LdaImm(0xBA);
    CODE_258B03();
    return;
CODE_258AFF:
    Lda(kDATA_258A8E + x);
    CODE_258B03();
}

// CODE_258B03 ($258B03; line 47703).
void LevelLoader::CODE_258B03() {
}

// CODE_258B04 ($258B04; line 47706).
void LevelLoader::CODE_258B04() {
    LdxImm(0x04);
    LdaLongY(0x2E);
CODE_258B08:
    CmpM(kDATA_258A89 + x);
    if (Z()) goto CODE_258B16;
    Dex();
    if (!N()) goto CODE_258B08;
    LdaImm(0xBB);
    CODE_258B1A();
    return;
CODE_258B16:
    Lda(kDATA_258A93 + x);
    CODE_258B1A();
}

// CODE_258B1A ($258B1A; line 47719).
void LevelLoader::CODE_258B1A() {
}

// CODE_258B1F ($258B1F; line 47730).
void LevelLoader::CODE_258B1F() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    Stx(0x04);
    CODE_258B2A();
}

// CODE_258B2A ($258B2A; line 47736).
void LevelLoader::CODE_258B2A() {
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_258B1D + x);
    StaLongY(0x2E);
    CODE_258B3F();
}

// CODE_258B3A ($258B3A; line 47744).
void LevelLoader::CODE_258B3A() {
    CODE_258B64();
    StaLongY(0x2E);
    CODE_258B3F();
}

// CODE_258B3F ($258B3F; line 47747).
void LevelLoader::CODE_258B3F() {
    Iny();
    DecM(0x03);
    if (!N()) { CODE_258B3A(); return; }
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Inx();
    Stx(0x04);
    Cpx(0x02);
    if (!Z()) { CODE_258B2A(); return; }
}

// CODE_258B64 ($258B64; line 47773).
void LevelLoader::CODE_258B64() {
    LdxImm(0x02);
    LdaLongY(0x2E);
CODE_258B68:
    CmpM(kDATA_258B5B + x);
    if (Z()) goto CODE_258B7A;
    Dex();
    if (!N()) goto CODE_258B68;
    Ldx(0x04);
    Lda(kDATA_258B1B + x);
    CODE_258B89();
    return;
CODE_258B7A:
    Lda(0x04);
    if (!Z()) goto CODE_258B85;
    Lda(kDATA_258B5E + x);
    CODE_258B89();
    return;
CODE_258B85:
    Lda(kDATA_258B61 + x);
    CODE_258B89();
}

// CODE_258B89 ($258B89; line 47793).
void LevelLoader::CODE_258B89() {
    Ldx(0x04);
}

// CODE_258B8C ($258B8C; line 47799).
void LevelLoader::CODE_258B8C() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    Stx(0x04);
CODE_258B97:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
CODE_258B9E:
    CODE_258B64();
    StaLongY(0x2E);
    Iny();
    DecM(0x03);
    if (!Z()) goto CODE_258B9E;
    Lda(kDATA_258B1D + x);
    StaLongY(0x2E);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Inx();
    Stx(0x04);
    Cpx(0x02);
    if (!Z()) goto CODE_258B97;
}

// CODE_258BC5 ($258BC5; line 47832).
void LevelLoader::CODE_258BC5() {
}

// CODE_258BC6 ($258BC6; line 47837).
void LevelLoader::CODE_258BC6() {
}

// CODE_258BCB ($258BCB; line 47848).
void LevelLoader::CODE_258BCB() {
}

// CODE_258BCC ($258BCC; line 47853).
void LevelLoader::CODE_258BCC() {
}

// CODE_258BCD ($258BCD; line 47858).
void LevelLoader::CODE_258BCD() {
}

// CODE_258BCE ($258BCE; line 47863).
void LevelLoader::CODE_258BCE() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x96);
    StaLongY(0x2E);
    goto CODE_258BE1;
CODE_258BDD:
    LdaImm(0x97);
    StaLongY(0x2E);
CODE_258BE1:
    Iny();
    Dex();
    if (!Z()) goto CODE_258BDD;
    LdaImm(0x98);
    StaLongY(0x2E);
}

// CODE_258BEA ($258BEA; line 47885).
void LevelLoader::CODE_258BEA() {
}

// CODE_258BEF ($258BEF; line 47896).
void LevelLoader::CODE_258BEF() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0xD0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_258BEB + x);
    StaLongY(0x2E);
    goto CODE_258C11;
CODE_258C0B:
    Lda(kDATA_258BED + x);
    StaLongY(0x2E);
CODE_258C11:
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!N()) goto CODE_258C0B;
}

// CODE_258C31 ($258C31; line 47943).
void LevelLoader::CODE_258C31() {
    Ldx(0x0706);
    Ldy(0x0700);
    Lda(kDATA_258C21 + x);
    StaLongY(0x2E);
    Iny();
    Lda(kDATA_258C25 + x);
    StaLongY(0x2E);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Lda(kDATA_258C29 + x);
    StaLongY(0x2E);
    Iny();
    Lda(kDATA_258C2D + x);
    StaLongY(0x2E);
}

// CODE_258C62 ($258C62; line 47968).
void LevelLoader::CODE_258C62() {
    LdxImm(0x01);
    CODE_258C6A();
}

// CODE_258C68 ($258C68; line 47975).
void LevelLoader::CODE_258C68() {
    LdxImm(0x00);
    CODE_258C6A();
}

// CODE_258C6A ($258C6A; line 47977).
void LevelLoader::CODE_258C6A() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_258C74:
    Lda(kDATA_258C66 + x);
    StaLongY(0x2E);
    Iny();
    DecM(0x02);
    if (!N()) goto CODE_258C74;
}

// CODE_258C80 ($258C80; line 47992).
void LevelLoader::CODE_258C80() {
    LdxImm(0x00);
CODE_258C82:
    LdaImm(0x80);
    CODE_2588AD();
    Cpx(0xF0);
    if (!Z()) goto CODE_258C82;
}

// CODE_258C8C ($258C8C; line 48003).
void LevelLoader::CODE_258C8C() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x01);
CODE_258CA0:
    Lda(0x02);
    Sta(0x03);
CODE_258CA4:
    LdaImm(0x8C);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_258CA4;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    Dex();
    if (!N()) goto CODE_258CA0;
}

// CODE_258CCC ($258CCC; line 48046).
void LevelLoader::CODE_258CCC() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    CODE_258CDD();
}

// CODE_258CDD ($258CDD; line 48055).
void LevelLoader::CODE_258CDD() {
CODE_258CDD:
    Lda(0x02);
    Sta(0x03);
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x5D);
    if (!C()) goto CODE_258CEE;
    Cmp(0x7C);
    if (!C()) return;
CODE_258CEE:
    Lda(kDATA_258CC6 + x);
    goto CODE_258CF8;
CODE_258CF4:
    Lda(kDATA_258CC8 + x);
CODE_258CF8:
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_258CF4;
    Lda(kDATA_258CCA + x);
    StaLongY(0x2E);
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
    LdxImm(0x01);
    goto CODE_258CDD;
}

// CODE_258D2D ($258D2D; line 48106).
void LevelLoader::CODE_258D2D() {
    LdyImm(0x00);
    LdaLongY(Ram::Level_LevelDataPtrLo);
    Sta(0x03);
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
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    CODE_258D51();
}

// CODE_258D51 ($258D51; line 48125).
void LevelLoader::CODE_258D51() {
    Lda(0x03);
    Sta(0x04);
    Ldy(0x0700);
    Lda(kDATA_258D27 + x);
    CODE_258D63();
}

// CODE_258D5F ($258D5F; line 48132).
void LevelLoader::CODE_258D5F() {
    Lda(kDATA_258D29 + x);
    CODE_258D63();
}

// CODE_258D63 ($258D63; line 48134).
void LevelLoader::CODE_258D63() {
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) { CODE_258D5F(); return; }
    Lda(kDATA_258D2B + x);
    StaLongY(0x2E);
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
    LdxImm(0x01);
    DecM(0x02);
    if (!N()) { CODE_258D51(); return; }
}

// CODE_258D93 ($258D93; line 48160).
void LevelLoader::CODE_258D93() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_258D9C:
    LdaImm(0x09);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_258D9C;
}

// CODE_258DA8 ($258DA8; line 48175).
void LevelLoader::CODE_258DA8() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_258DB1:
    LdaImm(0x09);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_258DB1;
}

// CODE_258DC4 ($258DC4; line 48196).
void LevelLoader::CODE_258DC4() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_258DCD:
    LdaImm(0xE2);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_258DCD;
}

// CODE_258DD9 ($258DD9; line 48211).
void LevelLoader::CODE_258DD9() {
    LdyImm(0x00);
    LdaLongY(Ram::Level_LevelDataPtrLo);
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
    And(0x1F);
    Sta(0x03);
    Ldy(0x0700);
    Ldx(0x02);
CODE_258E00:
    LdaImm(0x8B);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    Cpx(0xFF);
    if (!Z()) goto CODE_258E00;
    goto CODE_258E1E;
CODE_258E0F:
    Ldx(0x02);
CODE_258E11:
    LdaImm(0x8C);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    Cpx(0xFF);
    if (!Z()) goto CODE_258E11;
CODE_258E1E:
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
    if (!N()) goto CODE_258E0F;
}

// CODE_258E45 ($258E45; line 48275).
void LevelLoader::CODE_258E45() {
    Lda(0x0706);
    Sec();
    Sbc(0x04);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_258E3D + x);
    StaLongY(0x2E);
    Iny();
    Lda(kDATA_258E41 + x);
    StaLongY(0x2E);
}

// CODE_258E5D ($258E5D; line 48290).
void LevelLoader::CODE_258E5D() {
    Ldy(0x0700);
    LdaImm(0xE3);
    StaLongY(0x2E);
}

// CODE_258E65 ($258E65; line 48298).
void LevelLoader::CODE_258E65() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0E);
    And(0x1F);
    Sta(0x02);
    LdaImm(0x1A);
    Sec();
    SbcM(0x02);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0xEF);
CODE_258E7F:
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x01);
    if (Z()) goto CODE_258E95;
    LdaImm(0x8B);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    Cpx(0xFF);
    if (!Z()) goto CODE_258E7F;
    goto CODE_258EA2;
CODE_258E95:
    LdaImm(0x8C);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    Cpx(0xFF);
    if (!Z()) goto CODE_258E95;
CODE_258EA2:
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
    LdxImm(0xEF);
    DecM(0x02);
    if (!N()) goto CODE_258E95;
}

// CODE_258EC3 ($258EC3; line 48352).
void LevelLoader::CODE_258EC3() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_258ECC:
    LdaImm(0xE6);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_258ECC;
}

// CODE_258EE1 ($258EE1; line 48376).
void LevelLoader::CODE_258EE1() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x01);
CODE_258EEB:
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_258EF5:
    Lda(kDATA_258EDF + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_258EF5;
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
    Dex();
    if (!N()) goto CODE_258EEB;
}

// CODE_258F20 ($258F20; line 48411).
void LevelLoader::CODE_258F20() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x49);
    if (!Z()) { CODE_258F35(); return; }
    LdxImm(0x4A);
    CODE_258F37();
}

// CODE_258F35 ($258F35; line 48422).
void LevelLoader::CODE_258F35() {
    LdxImm(0x4B);
    CODE_258F37();
}

// CODE_258F37 ($258F37; line 48424).
void LevelLoader::CODE_258F37() {
    Txa();
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!N()) { CODE_258F35(); return; }
}

// CODE_258F56 ($258F56; line 48449).
void LevelLoader::CODE_258F56() {
    LdxImm(0x00);
    Ldy(0x0700);
CODE_258F5B:
    Lda(kDATA_258F52 + x);
    StaLongY(0x2E);
    Iny();
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_258F5B;
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Cpx(0x04);
    if (!Z()) goto CODE_258F5B;
    LdxImm(0x03);
    Lda(0x0700);
    And(0x0F);
CODE_258F80:
    CmpM(kDATA_258F4A + x);
    if (Z()) goto CODE_258F89;
    Dex();
    if (!Z()) goto CODE_258F80;
CODE_258F89:
    Ldy(0x0420);
    Lda(Ram::Level_OpenToadHouseChestFlags + y);
    AndM(kDATA_258F4E + x);
    if (Z()) return;
    Ldy(0x0700);
    LdaImm(0x86);
    StaLongY(0x2E);
    Iny();
    LdaImm(0x87);
    StaLongY(0x2E);
}

// CODE_258FA2 ($258FA2; line 48493).
void LevelLoader::CODE_258FA2() {
    Ldy(0x0700);
    LdaImm(0x88);
    StaLongY(0x2E);
    LdxImm(0x03);
    Tya();
    And(0x0F);
CODE_258FAE:
    CmpM(kDATA_258F4A + x);
    if (Z()) goto CODE_258FB7;
    Dex();
    if (!Z()) goto CODE_258FAE;
CODE_258FB7:
    Ldy(0x0420);
    Lda(Ram::Level_OpenToadHouseChestFlags + y);
    AndM(kDATA_258F4E + x);
    if (Z()) return;
    Ldy(0x0700);
    LdaImm(0x89);
    StaLongY(0x2E);
}

// CODE_258FCD ($258FCD; line 48521).
void LevelLoader::CODE_258FCD() {
    Lda(0x0706);
    Sec();
    Sbc(0x0E);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Ldy(0x0700);
    Lda(kDATA_258FCB + x);
    StaLongY(0x2E);
}

// SMB3_InitializeTilesetXXLevel_PipeOrGiant_Main ($25B038; line 104861):
// tilesets 5 and $0B; the layout filled with tile $80, then the header.
void LevelLoader::SMB3_InitializeTilesetXXLevel_PipeOrGiant_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x80);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_InitializeTileset0DLevel_Cloud_Main ($25B04D; line 105005): the
// layout filled with tile $12, then the header.
void LevelLoader::SMB3_InitializeTileset0DLevel_Cloud_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x12);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessGiantLevelResizableObjects_Main ($25B06A; line 48693): the
// pipe, giant and cloud tilesets' (5, $0B, $0D) resizable objects, the
// same indexing as $25892F.
void LevelLoader::SMB3_ProcessGiantLevelResizableObjects_Main() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    AdcM(kDATA_25B062 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_25B087)) {
        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: CODE_25B1CE(); return;
        case 0x07: CODE_25B23B(); return;
        case 0x08: CODE_25B286(); return;
        case 0x09: case 0x0A: CODE_25B305(); return;
        case 0x0B: case 0x0C: CODE_25B4DA(); return;
        case 0x0D: CODE_25B533(); return;
        case 0x0E: CODE_25B585(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: CODE_25B5CD(); return;
        case 0x2E: CODE_25B61E(); return;
        case 0x2F: CODE_25B33A(); return;
        case 0x30: CODE_25B6CF(); return;
        case 0x31: CODE_23A811(); return;
        case 0x32: CODE_23A91B(); return;
        case 0x33: CODE_23AD09(); return;
        case 0x34: CODE_2A8598(); return;
        default: DispatchOverrun("DATA_25B087", a);
    }
}

// SMB3_ProcessPipeLevelResizableObjects_Main ($25B06A; line 48691): the same code as SMB3_ProcessGiantLevelResizableObjects_Main.
void LevelLoader::SMB3_ProcessPipeLevelResizableObjects_Main() { SMB3_ProcessGiantLevelResizableObjects_Main(); }

// SMB3_ProcessSnowyCloudLevelResizableObjects ($25B06A; line 48694): the same code as SMB3_ProcessGiantLevelResizableObjects_Main.
void LevelLoader::SMB3_ProcessSnowyCloudLevelResizableObjects() { SMB3_ProcessGiantLevelResizableObjects_Main(); }

// SMB3_ProcessSnowyCloudLevelResizableObjects_Main ($25B06A; line 48695): the same code as SMB3_ProcessGiantLevelResizableObjects_Main.
void LevelLoader::SMB3_ProcessSnowyCloudLevelResizableObjects_Main() { SMB3_ProcessGiantLevelResizableObjects_Main(); }

// CODE_25B126 ($25B126; line 48774): tilesets 5, $0B and $0D's static
// objects.
void LevelLoader::CODE_25B126() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_25B134)) {
        case 0x00: case 0x01: CODE_25B2EE(); return;
        case 0x02: CODE_25B3C2(); return;
        case 0x03: CODE_25B441(); return;
        case 0x04: CODE_25B466(); return;
        case 0x05: CODE_25B664(); return;
        case 0x06: case 0x07: CODE_25B693(); return;
        case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: Untranslated("null entry in DATA_25B134");
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_25B134", a);
    }
}

// CODE_25B1CE ($25B1CE; line 48841).
void LevelLoader::CODE_25B1CE() {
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
    Sta(0x02);
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
CODE_25B1EE:
    Lda(kDATA_25B1B2 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_25B1B9 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_25B1EE;
    CODE_25B717();
CODE_25B211:
    Lda(kDATA_25B1C0 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_25B1C7 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_25B211;
}

// CODE_25B23B ($25B23B; line 48897).
void LevelLoader::CODE_25B23B() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_25B24F:
    Lda(kDATA_25B232 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_25B235 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Lda(kDATA_25B238 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_25B717();
    Cpx(0x02);
    if (Z()) goto CODE_25B27D;
    Inx();
CODE_25B27D:
    DecM(0x02);
    if (!N()) goto CODE_25B24F;
}

// CODE_25B286 ($25B286; line 48936).
void LevelLoader::CODE_25B286() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_25B29A:
    Lda(0x02);
    Sta(0x03);
CODE_25B29E:
    Lda(kDATA_25B282 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Lda(kDATA_25B284 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x03);
    if (!N()) goto CODE_25B29E;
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
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_25B29A;
}

// CODE_25B2EE ($25B2EE; line 48993).
void LevelLoader::CODE_25B2EE() {
    Lda(0x0706);
    Sec();
    Sbc(0x00);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_25B2EC + x);
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_25B305 ($25B305; line 49009).
void LevelLoader::CODE_25B305() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0xA0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_25B303 + x);
    CODE_25B322();
}

// CODE_25B320 ($25B320; line 49026).
void LevelLoader::CODE_25B320() {
    LdaImm(0x99);
    CODE_25B322();
}

// CODE_25B322 ($25B322; line 49028).
void LevelLoader::CODE_25B322() {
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
    if (!N()) { CODE_25B320(); return; }
}

// CODE_25B33A ($25B33A; line 49047).
void LevelLoader::CODE_25B33A() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
CODE_25B34B:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
CODE_25B352:
    Lda(kDATA_25B338 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_25B352;
    CODE_25B717();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_25B34B;
}

// CODE_25B3C2 ($25B3C2; line 49090).
void LevelLoader::CODE_25B3C2() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdaImm(0x06);
    Sta(0x02);
    LdxImm(0x00);
    Ldy(0x0700);
    CODE_25B3D3();
}

// CODE_25B3D3 ($25B3D3; line 49099).
void LevelLoader::CODE_25B3D3() {
    Lda(kDATA_25B36D + x);
    Cmp(0xCC);
    if (Z()) { CODE_25B430(); return; }
    Cmp(0xFF);
    if (Z()) { CODE_25B438(); return; }
    LdaLongY(0x2E);
    Cmp(0xCC);
    if (Z()) { CODE_25B426(); return; }
    Cmp(0xC5);
    if (Z()) { CODE_25B430(); return; }
    Sty(0x04);
    Phb();
    LdyImm(0x25);  // #DATA_25B3BA>>16
    Phy();
    Plb();
    LdyImm(0x07);
CODE_25B3F2:
    CmpM(Abs(static_cast<uint16_t>(kDATA_25B3BA)) + y);
    if (Z()) goto CODE_25B400;
    Dey();
    if (!N()) goto CODE_25B3F2;
    Plb();
    Ldy(0x04);
    CODE_25B426();
    return;
CODE_25B400:
    Plb();
    Tya();
    Lsr();
    Asl();
    Tay();
    Iny();
    Phb();
    LdaImm(0x25);  // #DATA_25B36D>>16
    Pha();
    Plb();
CODE_25B40B:
    Lda(kDATA_25B36D + x);
    Cmp(0xC5);
    if (Z()) goto CODE_25B420;
    CmpM(Abs(static_cast<uint16_t>(kDATA_25B3BA)) + y);
    if (Z()) goto CODE_25B420;
    Dey();
    Tya();
    And(0x01);
    if (Z()) goto CODE_25B40B;
    LdaImm(0xC5);
CODE_25B420:
    Plb();
    Ldy(0x04);
    CODE_25B42A();
}

// CODE_25B426 ($25B426; line 49152).
void LevelLoader::CODE_25B426() {
    Lda(kDATA_25B36D + x);
    CODE_25B42A();
}

// CODE_25B42A ($25B42A; line 49154).
void LevelLoader::CODE_25B42A() {
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_25B430();
}

// CODE_25B430 ($25B430; line 49157).
void LevelLoader::CODE_25B430() {
    CODE_23BEBB();
    Inx();
    CODE_25B3D3();
}

// CODE_25B438 ($25B438; line 49162).
void LevelLoader::CODE_25B438() {
    Inx();
    CODE_25B717();
    DecM(0x02);
    if (!N()) { CODE_25B3D3(); return; }
}

// CODE_25B441 ($25B441; line 49171).
void LevelLoader::CODE_25B441() {
    LdxImm(0x50);
CODE_25B443:
    LdaImm(0xC5);
    CODE_20986D();
    CODE_209809();
    Cpx(0xF0);
    if (!Z()) goto CODE_25B443;
    LdxImm(0x00);
CODE_25B453:
    LdaImm(0xC5);
    CODE_20986D();
    Inx();
    Cpx(0xF0);
    if (!Z()) goto CODE_25B453;
}

// CODE_25B466 ($25B466; line 49199).
void LevelLoader::CODE_25B466() {
    LdaImm(0x60);
    Sta(0x05ED);
    CODE_25B46B();
}

// CODE_25B46B ($25B46B; line 49202).
void LevelLoader::CODE_25B46B() {
    SMB3_GetRand_Main();
    Lda(Ram::Global_RandomByte02);
    And(0x03);
    Sta(0x0E);
    Lda(Ram::Global_RandomByte03);
    Tax();
    And(0xF0);
    Cmp(0xF0);
    if (!Z()) goto CODE_25B485;
    Txa();
    Clc();
    Adc(0x20);
    Tax();
CODE_25B485:
    Stx(0x0F);
    Txa();
    And(0x03);
    Cmp(0x03);
    if (!Z()) goto CODE_25B491;
    Sec();
    Sbc(0x02);
CODE_25B491:
    Pha();
    CODE_209B2A();
    Pla();
    Tax();
    Ldy(0x0700);
    Lda(kDATA_25B45F + x);
    Sta(0x00);
    LdxImm(0x01);
    LdaLongY(0x2E);
CODE_25B4A5:
    CmpM(kDATA_25B462 + x);
    if (Z()) goto CODE_25B4BE;
    Dex();
    if (!N()) goto CODE_25B4A5;
    LdxImm(0x01);
CODE_25B4B0:
    CmpM(kDATA_25B464 + x);
    if (Z()) { CODE_25B4C8(); return; }
    Dex();
    if (!N()) goto CODE_25B4B0;
    Lda(0x00);
    CODE_25B4C2();
    return;
CODE_25B4BE:
    Lda(kDATA_25B464 + x);
    CODE_25B4C2();
}

// CODE_25B4C2 ($25B4C2; line 49250).
void LevelLoader::CODE_25B4C2() {
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_25B4C8();
}

// CODE_25B4C8 ($25B4C8; line 49253).
void LevelLoader::CODE_25B4C8() {
    DecM(0x05ED);
    if (!N()) { CODE_25B46B(); return; }
}

// CODE_25B4DA ($25B4DA; line 49269).
void LevelLoader::CODE_25B4DA() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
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
CODE_25B4F4:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_25B4CE + x);
    goto CODE_25B505;
CODE_25B501:
    Lda(kDATA_25B4D2 + x);
CODE_25B505:
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_25B501;
    Lda(kDATA_25B4D6 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_25B717();
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_25B4F4;
}

// CODE_25B533 ($25B533; line 49322).
void LevelLoader::CODE_25B533() {
    CODE_25B6FB();
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
    LdxImm(0x00);
    CODE_25B540();
}

// CODE_25B540 ($25B540; line 49328).
void LevelLoader::CODE_25B540() {
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    Lda(kDATA_25B527 + x);
    CODE_25B552();
}

// CODE_25B54E ($25B54E; line 49335).
void LevelLoader::CODE_25B54E() {
    Lda(kDATA_25B52B + x);
    CODE_25B552();
}

// CODE_25B552 ($25B552; line 49337).
void LevelLoader::CODE_25B552() {
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (!Z()) { CODE_25B54E(); return; }
    Lda(kDATA_25B52F + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_25B717();
    DecM(0x03);
    Lda(0x03);
    if (N()) return;
    LdxImm(0x03);
    Cmp(0x00);
    if (Z()) { CODE_25B540(); return; }
    LdxImm(0x02);
    Cmp(0x01);
    if (Z()) { CODE_25B540(); return; }
    LdxImm(0x01);
    CODE_25B540();
}

// CODE_25B585 ($25B585; line 49364).
void LevelLoader::CODE_25B585() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0xE2);
    LdaLongY(0x2E);
    Cmp(0xCC);
    if (Z()) { CODE_25B5A6(); return; }
    LdxImm(0xE5);
    CODE_25B5A6();
}

// CODE_25B59C ($25B59C; line 49376).
void LevelLoader::CODE_25B59C() {
    LdxImm(0xE3);
    LdaLongY(0x2E);
    Cmp(0xCC);
    if (Z()) { CODE_25B5A6(); return; }
    LdxImm(0xE6);
    CODE_25B5A6();
}

// CODE_25B5A6 ($25B5A6; line 49382).
void LevelLoader::CODE_25B5A6() {
    Txa();
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) { CODE_25B59C(); return; }
    LdxImm(0xE4);
    LdaLongY(0x2E);
    Cmp(0xCC);
    if (Z()) goto CODE_25B5BF;
    LdxImm(0xE7);
CODE_25B5BF:
    Txa();
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_25B5CD ($25B5CD; line 49411).
void LevelLoader::CODE_25B5CD() {
    CODE_25B6FB();
    LdxImm(0x00);
CODE_25B5D3:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
CODE_25B5DA:
    Stx(0x03);
    Lda(kDATA_25B5C7 + x);
    Cmp(0x36);
    if (Z()) goto CODE_25B5F9;
    LdxImm(0x01);
    LdaLongY(0x2E);
CODE_25B5E8:
    CmpM(kDATA_25B5C9 + x);
    if (Z()) goto CODE_25B5F5;
    Dex();
    if (!N()) goto CODE_25B5E8;
    LdaImm(0x0A);
    goto CODE_25B5F9;
CODE_25B5F5:
    Lda(kDATA_25B5CB + x);
CODE_25B5F9:
    Ldx(0x03);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) goto CODE_25B5DA;
    CODE_25B717();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_25B5D3;
}

// CODE_25B61E ($25B61E; line 49459).
void LevelLoader::CODE_25B61E() {
    CODE_25B6FB();
    LdxImm(0x00);
    CODE_25B624();
}

// CODE_25B624 ($25B624; line 49462).
void LevelLoader::CODE_25B624() {
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
    CODE_25B62B();
}

// CODE_25B62B ($25B62B; line 49466).
void LevelLoader::CODE_25B62B() {
    Stx(0x03);
    Lda(kDATA_25B612 + x);
    Cmp(0xEE);
    if (Z()) { CODE_25B64B(); return; }
    LdxImm(0x04);
    LdaLongY(0x2E);
CODE_25B639:
    CmpM(kDATA_25B614 + x);
    if (Z()) goto CODE_25B647;
    Dex();
    if (!N()) goto CODE_25B639;
    LdaImm(0xC3);
    CODE_25B64B();
    return;
CODE_25B647:
    Lda(kDATA_25B619 + x);
    CODE_25B64B();
}

// CODE_25B64B ($25B64B; line 49483).
void LevelLoader::CODE_25B64B() {
    Ldx(0x03);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    if (!N()) { CODE_25B62B(); return; }
    CODE_25B717();
    Inx();
    Cpx(0x02);
    if (!Z()) { CODE_25B624(); return; }
}

// CODE_25B664 ($25B664; line 49498).
void LevelLoader::CODE_25B664() {
}

// CODE_25B693 ($25B693; line 49517).
void LevelLoader::CODE_25B693() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0x06);
    Tax();
    Lda(kDATA_25B691 + x);
    Sta(0x02);
    Lda(kDATA_25B68F + x);
    Tax();
    Ldy(0x0700);
    CODE_25B6B0();
}

// CODE_25B6B0 ($25B6B0; line 49531).
void LevelLoader::CODE_25B6B0() {
CODE_25B6B0:
    Lda(kDATA_25B665 + x);
    Cmp(0xFF);
    if (Z()) goto CODE_25B6C6;
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Inx();
    goto CODE_25B6B0;
CODE_25B6C6:
    Inx();
    CODE_25B717();
    DecM(0x02);
    if (!N()) goto CODE_25B6B0;
}

// CODE_25B6CF ($25B6CF; line 49550).
void LevelLoader::CODE_25B6CF() {
    CODE_25B6FB();
    Lda(0x0706);
    And(0x0F);
    Tax();
CODE_25B6D9:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x03);
CODE_25B6E0:
    LdaImm(0xC5);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_25B6E0;
    CODE_25B717();
    Dex();
    if (!N()) goto CODE_25B6D9;
}

// CODE_25B6FB ($25B6FB; line 49575): an object's extra byte into $02
// (the level data pointer steps past it), [$2E] saved in $00/$01.
void LevelLoader::CODE_25B6FB() {
    LdyImm(0x00);
    LdaLongY(Ram::Level_LevelDataPtrLo);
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
}

// CODE_25B717 ($25B717; line 49594): back to the saved row block, one
// row ($10) down.
void LevelLoader::CODE_25B717() {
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
}

// SMB3_InitializeTileset09Level_Desert_Main ($25D518; line 104959): the
// layout filled with tile $80 up to column $E0, the rest of the second
// half with $56, then the header.
void LevelLoader::SMB3_InitializeTileset09Level_Desert_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x80);
        CODE_20986D();
        CODE_209809();
        Cpx(0xE0);
    } while (!Z());
    do {
        LdaImm(0x56);
        CODE_20986D();
        Inx();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessDesertResizableObjects_Main ($25D540; line 49779): the
// desert's resizable objects.
void LevelLoader::SMB3_ProcessDesertResizableObjects_Main() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(0x0706);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    AdcM(kDATA_25D538 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_25D55D)) {
        case 0x00: CODE_25D6A3(); return;
        case 0x01: CODE_25D6C8(); return;
        case 0x02: CODE_25D71D(); return;
        case 0x03: CODE_25D784(); return;
        case 0x04: CODE_25D7CF(); return;
        case 0x05: CODE_25D80C(); return;
        case 0x06: CODE_25D831(); return;
        case 0x07: CODE_25D886(); return;
        case 0x08: CODE_25D8ED(); return;
        case 0x09: CODE_25D938(); return;
        case 0x0A: CODE_25D973(); return;
        case 0x0B: CODE_25D9D6(); return;
        case 0x0C: CODE_25DA35(); return;
        case 0x0D: CODE_25DA96(); return;
        case 0x0E: CODE_25DAF7(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: CODE_25DB19(); return;
        case 0x2E: case 0x2F: case 0x30: case 0x31: CODE_25DB40(); return;
        case 0x32: CODE_23B028(); return;
        case 0x33: CODE_25DB63(); return;
        case 0x34: CODE_25DB69(); return;
        case 0x35: CODE_25DB8B(); return;
        case 0x36: CODE_25DBA0(); return;
        case 0x37: CODE_25DC4B(); return;
        case 0x38: CODE_25DC67(); return;
        case 0x39: CODE_25DC7C(); return;
        case 0x3A: CODE_23A91B(); return;
        case 0x3B: CODE_2A8674(); return;
        case 0x3C: CODE_2A8483(); return;
        case 0x3D: CODE_2AB753(); return;
        default: DispatchOverrun("DATA_25D55D", a);
    }
}

// CODE_25D617 ($25D617; line 49867): the desert's static objects.
void LevelLoader::CODE_25D617() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_25D625)) {
        case 0x00: CODE_25DC98(); return;
        case 0x01: CODE_25DD15(); return;
        case 0x02: CODE_25DDB2(); return;
        case 0x03: CODE_25DE54(); return;
        case 0x04: CODE_25DEFE(); return;
        case 0x05: CODE_25DF60(); return;
        case 0x06: CODE_25DFAB(); return;
        case 0x07: case 0x08: CODE_25DFBE(); return;
        case 0x09: CODE_25DFD2(); return;
        case 0x0A: CODE_25DF5A(); return;
        case 0x0B: CODE_23A699(); return;
        case 0x0C: CODE_25DF5B(); return;
        case 0x0D: case 0x0E: case 0x0F: Untranslated("null entry in DATA_25D625");
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_25D625", a);
    }
}

// CODE_25D6A3 ($25D6A3; line 49922).
void LevelLoader::CODE_25D6A3() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    CODE_25D6AC();
}

// CODE_25D6AC ($25D6AC; line 49927).
void LevelLoader::CODE_25D6AC() {
CODE_25D6AC:
    LdaImm(0x9C);
    StaLongY(0x2E);
    CODE_23BEBB();
    LdaImm(0x9D);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25D6AC;
}

// CODE_25D6C8 ($25D6C8; line 49943).
void LevelLoader::CODE_25D6C8() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
    CODE_25D6DB();
}

// CODE_25D6DB ($25D6DB; line 49953).
void LevelLoader::CODE_25D6DB() {
CODE_25D6DB:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D6E2:
    Lda(kDATA_25D6C0 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x04);
    if (Z()) goto CODE_25D6F5;
    Cpx(0x08);
    if (!Z()) goto CODE_25D6E2;
CODE_25D6F5:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D6E2;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x04);
    Sta(0x03);
    Tax();
    Cpx(0x08);
    if (!Z()) goto CODE_25D6DB;
}

// CODE_25D71D ($25D71D; line 49987).
void LevelLoader::CODE_25D71D() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
    CODE_25D730();
}

// CODE_25D730 ($25D730; line 49997).
void LevelLoader::CODE_25D730() {
CODE_25D730:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D737:
    Lda(kDATA_25D70B + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x06);
    if (Z()) goto CODE_25D74E;
    Cpx(0x0C);
    if (Z()) goto CODE_25D74E;
    Cpx(0x12);
    if (!Z()) goto CODE_25D737;
CODE_25D74E:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D737;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x06);
    Sta(0x03);
    Tax();
    Cpx(0x12);
    if (!Z()) goto CODE_25D730;
}

// CODE_25D784 ($25D784; line 50034).
void LevelLoader::CODE_25D784() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
    CODE_25D797();
}

// CODE_25D797 ($25D797; line 50044).
void LevelLoader::CODE_25D797() {
CODE_25D797:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D79E:
    Lda(kDATA_25D764 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x08);
    if (Z()) goto CODE_25D7B9;
    Cpx(0x10);
    if (Z()) goto CODE_25D7B9;
    Cpx(0x18);
    if (Z()) goto CODE_25D7B9;
    Cpx(0x20);
    if (!Z()) goto CODE_25D79E;
CODE_25D7B9:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D79E;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x08);
    Sta(0x03);
    Tax();
    Cpx(0x20);
    if (!Z()) goto CODE_25D797;
}

// CODE_25D7CF ($25D7CF; line 50077).
void LevelLoader::CODE_25D7CF() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25D7D8:
    LdaImm(0x9B);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0x88);
    StaLongY(0x2E);
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_25D805;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Tya();
    Ora(0x0F);
    Tay();
CODE_25D805:
    Sty(0x0700);
    Dex();
    if (!N()) goto CODE_25D7D8;
}

// CODE_25D80C ($25D80C; line 50118).
void LevelLoader::CODE_25D80C() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25D815:
    LdaImm(0x5B);
    StaLongY(0x2E);
    CODE_23BEBB();
    LdaImm(0x5D);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25D815;
}

// CODE_25D831 ($25D831; line 50139).
void LevelLoader::CODE_25D831() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
CODE_25D844:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D84B:
    Lda(kDATA_25D829 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x04);
    if (Z()) goto CODE_25D85E;
    Cpx(0x08);
    if (!Z()) goto CODE_25D84B;
CODE_25D85E:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D84B;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x04);
    Sta(0x03);
    Tax();
    Cpx(0x08);
    if (!Z()) goto CODE_25D844;
}

// CODE_25D886 ($25D886; line 50183).
void LevelLoader::CODE_25D886() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
CODE_25D899:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D8A0:
    Lda(kDATA_25D874 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x06);
    if (Z()) goto CODE_25D8B7;
    Cpx(0x0C);
    if (Z()) goto CODE_25D8B7;
    Cpx(0x12);
    if (!Z()) goto CODE_25D8A0;
CODE_25D8B7:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D8A0;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x06);
    Sta(0x03);
    Tax();
    Cpx(0x12);
    if (!Z()) goto CODE_25D899;
}

// CODE_25D8ED ($25D8ED; line 50230).
void LevelLoader::CODE_25D8ED() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
CODE_25D900:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25D907:
    Lda(kDATA_25D8CD + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x08);
    if (Z()) goto CODE_25D922;
    Cpx(0x10);
    if (Z()) goto CODE_25D922;
    Cpx(0x18);
    if (Z()) goto CODE_25D922;
    Cpx(0x20);
    if (!Z()) goto CODE_25D907;
CODE_25D922:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25D907;
    CODE_25E03F();
    Lda(0x03);
    Clc();
    Adc(0x08);
    Sta(0x03);
    Tax();
    Cpx(0x20);
    if (!Z()) goto CODE_25D900;
}

// CODE_25D938 ($25D938; line 50273).
void LevelLoader::CODE_25D938() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25D941:
    LdaImm(0x57);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0x5D);
    StaLongY(0x2E);
    Dey();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_25D96C;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Tya();
    Ora(0x0F);
    Tay();
CODE_25D96C:
    Sty(0x0700);
    Dex();
    if (!N()) goto CODE_25D941;
}

// CODE_25D973 ($25D973; line 50313).
void LevelLoader::CODE_25D973() {
    CODE_25E01A();
    Lda(0x0700);
    Sta(0x07);
    LdaImm(0x00);
    Sta(0x08);
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
CODE_25D986:
    Ldx(0x02);
    Ldy(0x0700);
    CODE_25D6AC();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x07);
    Clc();
    Adc(0x10);
    Sta(0x07);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    IncM(0x08);
    Lda(0x08);
    And(0x01);
    if (Z()) goto CODE_25D9CE;
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_25D9CE;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Tya();
    And(0xF0);
    Ora(0x0F);
    Tay();
CODE_25D9CE:
    Sty(0x0700);
    DecM(0x03);
    if (!N()) goto CODE_25D986;
}

// CODE_25D9D6 ($25D9D6; line 50370).
void LevelLoader::CODE_25D9D6() {
    CODE_25E036();
    Lda(0x0700);
    Sta(0x07);
    LdaImm(0x00);
    Sta(0x08);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_25D9E9:
    LdxImm(0x00);
    Stx(0x03);
    CODE_25D6DB();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x07);
    Clc();
    Adc(0x20);
    Sta(0x07);
    Sta(0x0700);
    IncM(0x08);
    Lda(0x08);
    And(0x01);
    if (Z()) goto CODE_25DA30;
    Ldy(0x0700);
    Dey();
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0E);
    if (!C()) goto CODE_25DA2D;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Iny();
    Tya();
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DA2D:
    Sty(0x0700);
CODE_25DA30:
    DecM(0x02);
    if (!N()) goto CODE_25D9E9;
}

// CODE_25DA35 ($25DA35; line 50426).
void LevelLoader::CODE_25DA35() {
    CODE_25E036();
    Lda(0x0700);
    Sta(0x07);
    LdaImm(0x00);
    Sta(0x08);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_25DA48:
    LdxImm(0x00);
    Stx(0x03);
    CODE_25D730();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x07);
    Clc();
    Adc(0x30);
    Sta(0x07);
    Sta(0x0700);
    IncM(0x08);
    Lda(0x08);
    And(0x01);
    if (Z()) goto CODE_25DA91;
    Lda(0x0700);
    Sec();
    Sbc(0x03);
    Tay();
    And(0x0F);
    Cmp(0x0D);
    if (!C()) goto CODE_25DA8E;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Iny();
    Iny();
    Tya();
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DA8E:
    Sty(0x0700);
CODE_25DA91:
    DecM(0x02);
    if (!N()) goto CODE_25DA48;
}

// CODE_25DA96 ($25DA96; line 50483).
void LevelLoader::CODE_25DA96() {
    CODE_25E036();
    Lda(0x0700);
    Sta(0x07);
    LdaImm(0x00);
    Sta(0x08);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_25DAA9:
    LdxImm(0x00);
    Stx(0x03);
    CODE_25D797();
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x07);
    Clc();
    Adc(0x40);
    Sta(0x07);
    Sta(0x0700);
    IncM(0x08);
    Lda(0x08);
    And(0x01);
    if (Z()) goto CODE_25DAF2;
    Lda(0x0700);
    Sec();
    Sbc(0x04);
    Tay();
    And(0x0F);
    Cmp(0x0E);
    if (!C()) goto CODE_25DAEF;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Tya();
    Clc();
    Adc(0x04);
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DAEF:
    Sty(0x0700);
CODE_25DAF2:
    DecM(0x02);
    if (!N()) goto CODE_25DAA9;
}

// CODE_25DAF7 ($25DAF7; line 50539).
void LevelLoader::CODE_25DAF7() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x08);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
CODE_25DB09:
    LdaImm(0x33);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!Z()) goto CODE_25DB09;
    LdaImm(0x07);
    StaLongY(0x2E);
}

// CODE_25DB19 ($25DB19; line 50560).
void LevelLoader::CODE_25DB19() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x54);
    StaLongY(0x2E);
    CODE_25DB2D();
}

// CODE_25DB29 ($25DB29; line 50569).
void LevelLoader::CODE_25DB29() {
    LdaImm(0x51);
    StaLongY(0x2E);
    CODE_25DB2D();
}

// CODE_25DB2D ($25DB2D; line 50572).
void LevelLoader::CODE_25DB2D() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) { CODE_25DB29(); return; }
}

// CODE_25DB40 ($25DB40; line 50589).
void LevelLoader::CODE_25DB40() {
    Lda(0x0706);
    Pha();
    Sec();
    Sbc(0x20);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Pla();
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_25DB54:
    Lda(kDATA_25DB3C + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_25DB54;
}

// CODE_25DB63 ($25DB63; line 50613).
void LevelLoader::CODE_25DB63() {
    LdxImm(0x00);
    // BEQ: always taken (LDX #$00 sets Z); DATA_25DB67 follows.
    CODE_25DB6B();
}

// CODE_25DB69 ($25DB69; line 50620).
void LevelLoader::CODE_25DB69() {
    LdxImm(0x01);
    CODE_25DB6B();
}

// CODE_25DB6B ($25DB6B; line 50622).
void LevelLoader::CODE_25DB6B() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_25DB75:
    Lda(kDATA_25DB67 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x02);
    if (!N()) goto CODE_25DB75;
}

// CODE_25DB8B ($25DB8B; line 50643).
void LevelLoader::CODE_25DB8B() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25DB94:
    LdaImm(0x80);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25DB94;
}

// CODE_25DBA0 ($25DBA0; line 50658).
void LevelLoader::CODE_25DBA0() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Ldx(0x0706);
    Inx();
    Txa();
    And(0x0F);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x04);
CODE_25DBBA:
    Lda(0x02);
    Sta(0x03);
CODE_25DBBE:
    LdaImm(0xE4);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    Lda(0x03);
    Cmp(0xFF);
    if (!Z()) goto CODE_25DBBE;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x40);
    Sta(0x0700);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Dex();
    if (!N()) goto CODE_25DBBA;
    CODE_209B2A();
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    CODE_25DC01();
}

// CODE_25DC01 ($25DC01; line 50709).
void LevelLoader::CODE_25DC01() {
    LdxImm(0x10);
    CODE_25DC03();
}

// CODE_25DC03 ($25DC03; line 50711).
void LevelLoader::CODE_25DC03() {
    LdaLongY(0x2E);
    Cmp(0xE4);
    if (!Z()) goto CODE_25DC0E;
    LdaImm(0xE3);
    CODE_25DC10();
    return;
CODE_25DC0E:
    LdaImm(0xE5);
    CODE_25DC10();
}

// CODE_25DC10 ($25DC10; line 50720).
void LevelLoader::CODE_25DC10() {
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) { CODE_25DC03(); return; }
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Eor(0x08);
    Sta(0x0700);
    Tay();
    And(0x08);
    if (!Z()) { CODE_25DC01(); return; }
    Lda(0x2E);
    Clc();
    Adc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Adc(0x01);
    Sta(0x2F);
    Sta(0x01);
    DecM(0x02);
    if (!N()) { CODE_25DC01(); return; }
}

// CODE_25DC4B ($25DC4B; line 50756).
void LevelLoader::CODE_25DC4B() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25DC54:
    LdaImm(0x80);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_25DC54;
}

// CODE_25DC67 ($25DC67; line 50777).
void LevelLoader::CODE_25DC67() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25DC70:
    LdaImm(0x80);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25DC70;
}

// CODE_25DC7C ($25DC7C; line 50792).
void LevelLoader::CODE_25DC7C() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_25DC85:
    LdaImm(0xF4);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_25DC85;
}

// CODE_25DC98 ($25DC98; line 50813).
void LevelLoader::CODE_25DC98() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x04);
CODE_25DCA4:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25DCAB:
    LdaImm(0x9C);
    StaLongY(0x2E);
    CODE_23BEBB();
    LdaImm(0x9D);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x05);
    if (!N()) goto CODE_25DCAB;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Tay();
    if (!C()) goto CODE_25DCE2;
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0E);
    Clc();
    Adc(0x10);
    Sta(0x0E);
CODE_25DCE2:
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_25DD02;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Tya();
    And(0xF0);
    Ora(0x0F);
    Tay();
CODE_25DD02:
    Sty(0x0700);
    IncM(0x04);
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_25DCA4;
    Lda(0x0700);
    Cmp(0xA0);
    if (!C()) goto CODE_25DCA4;
}

// CODE_25DD15 ($25DD15; line 50884).
void LevelLoader::CODE_25DD15() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Stx(0x04);
    CODE_25DD23();
}

// CODE_25DD23 ($25DD23; line 50892).
void LevelLoader::CODE_25DD23() {
CODE_25DD23:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25DD2A:
    Lda(kDATA_25D6C0 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x04);
    if (Z()) goto CODE_25DD3D;
    Cpx(0x08);
    if (!Z()) goto CODE_25DD2A;
CODE_25DD3D:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25DD2A;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    if (!C()) goto CODE_25DD65;
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0E);
    Clc();
    Adc(0x10);
    Sta(0x0E);
CODE_25DD65:
    Lda(0x03);
    Clc();
    Adc(0x04);
    Sta(0x03);
    Tax();
    Cpx(0x08);
    if (!Z()) goto CODE_25DD23;
    Ldy(0x0700);
    Dey();
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0E);
    if (!C()) goto CODE_25DD98;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Iny();
    Tya();
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DD98:
    Sty(0x0700);
    LdxImm(0x00);
    Stx(0x03);
    IncM(0x04);
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_25DDAF;
    Lda(0x0700);
    Cmp(0x90);
    if (!C()) goto CODE_25DDAF;
    return;
CODE_25DDAF:
    goto CODE_25DD23;
}

// CODE_25DDB2 ($25DDB2; line 50975).
void LevelLoader::CODE_25DDB2() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Stx(0x04);
    CODE_25DDC0();
}

// CODE_25DDC0 ($25DDC0; line 50983).
void LevelLoader::CODE_25DDC0() {
CODE_25DDC0:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25DDC7:
    Lda(kDATA_25D70B + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x06);
    if (Z()) goto CODE_25DDDE;
    Cpx(0x0C);
    if (Z()) goto CODE_25DDDE;
    Cpx(0x12);
    if (!Z()) goto CODE_25DDC7;
CODE_25DDDE:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25DDC7;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    if (!C()) goto CODE_25DE06;
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0E);
    Clc();
    Adc(0x10);
    Sta(0x0E);
CODE_25DE06:
    Lda(0x03);
    Clc();
    Adc(0x06);
    Sta(0x03);
    Tax();
    Cpx(0x12);
    if (!Z()) goto CODE_25DDC0;
    Lda(0x0700);
    Sec();
    Sbc(0x03);
    And(0x0F);
    Cmp(0x0D);
    if (!C()) goto CODE_25DE3A;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Sta(0x01);
    Iny();
    Iny();
    Iny();
    Tya();
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DE3A:
    Sty(0x0700);
    LdxImm(0x00);
    Stx(0x03);
    IncM(0x04);
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_25DE51;
    Lda(0x0700);
    Cmp(0x80);
    if (!C()) goto CODE_25DE51;
    return;
CODE_25DE51:
    goto CODE_25DDC0;
}

// CODE_25DE54 ($25DE54; line 51068).
void LevelLoader::CODE_25DE54() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Stx(0x03);
    Stx(0x04);
    CODE_25DE62();
}

// CODE_25DE62 ($25DE62; line 51076).
void LevelLoader::CODE_25DE62() {
CODE_25DE62:
    Ldy(0x0700);
    Lda(0x04);
    Sta(0x05);
CODE_25DE69:
    Lda(kDATA_25D764 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x08);
    if (Z()) goto CODE_25DE84;
    Cpx(0x10);
    if (Z()) goto CODE_25DE84;
    Cpx(0x18);
    if (Z()) goto CODE_25DE84;
    Cpx(0x20);
    if (!Z()) goto CODE_25DE69;
CODE_25DE84:
    Ldx(0x03);
    DecM(0x05);
    if (!N()) goto CODE_25DE69;
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    if (!C()) goto CODE_25DEAC;
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Sta(0x01);
    Lda(0x0E);
    Clc();
    Adc(0x10);
    Sta(0x0E);
CODE_25DEAC:
    Lda(0x03);
    Clc();
    Adc(0x08);
    Sta(0x03);
    Tax();
    Cpx(0x20);
    if (!Z()) goto CODE_25DE62;
    Lda(0x0700);
    Sec();
    Sbc(0x04);
    Tay();
    And(0x0F);
    Cmp(0x0C);
    if (!C()) goto CODE_25DEE1;
    Sta(0x06);
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Sta(0x01);
    Tya();
    Clc();
    Adc(0x04);
    And(0xF0);
    OraM(0x06);
    Tay();
CODE_25DEE1:
    Sty(0x0700);
    LdxImm(0x00);
    Stx(0x03);
    IncM(0x04);
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_25DEF8;
    Lda(0x0700);
    Cmp(0x70);
    if (!C()) goto CODE_25DEF8;
    return;
CODE_25DEF8:
    goto CODE_25DE62;
}

// CODE_25DEFE ($25DEFE; line 51166).
void LevelLoader::CODE_25DEFE() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x02);
    Ldy(0x0700);
CODE_25DF0B:
    Lda(kDATA_25DEFB + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25DF0B;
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
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_25DF45;
    Lda(0x2E);
    Clc();
    Adc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Adc(0x01);
    Sta(0x2F);
    Dey();
    Tya();
    And(0xF0);
    Tay();
CODE_25DF45:
    LdxImm(0x02);
CODE_25DF47:
    LdaImm(0x92);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_25DF47;
}

// CODE_25DF5A ($25DF5A; line 51223).
void LevelLoader::CODE_25DF5A() {
}

// CODE_25DF5B ($25DF5B; line 51228).
void LevelLoader::CODE_25DF5B() {
}

// CODE_25DF60 ($25DF60; line 51241).
void LevelLoader::CODE_25DF60() {
    Ldy(0x0700);
    LdaImm(0xED);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0xEE);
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
    if (!Z()) goto CODE_25DF9B;
    Lda(0x2E);
    Sec();
    Sbc(0xB0);
    Sta(0x2E);
    Lda(0x2F);
    Sbc(0x01);
    Sta(0x2F);
    Iny();
    Tya();
    Ora(0x0F);
    Tay();
CODE_25DF9B:
    LdxImm(0x02);
CODE_25DF9D:
    Lda(kDATA_25DF5D + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_25DF9D;
}

// CODE_25DFAB ($25DFAB; line 51289): a layout fill with tile $97. Retail
// bug kept: the loop tests Y, which CODE_20986D/CODE_209809 preserve (0),
// so it never ends -- desert static object 6 hangs the cartridge too.
void LevelLoader::CODE_25DFAB() {
    LdyImm(0x00);
CODE_25DFAD:
    LdaImm(0x97);
    CODE_20986D();
    CODE_209809();
    Cpy(0xE0);
    if (!Z()) goto CODE_25DFAD;
}

// CODE_25DFBE ($25DFBE; line 51304).
void LevelLoader::CODE_25DFBE() {
    Lda(0x0706);
    Sec();
    Sbc(0x07);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_25DFBC + x);
    StaLongY(0x2E);
}

// CODE_25DFD2 ($25DFD2; line 51319).
void LevelLoader::CODE_25DFD2() {
    Ldy(0x0700);
    LdxImm(0x01);
CODE_25DFD7:
    LdaImm(0xE5);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_25DFD7;
    LdxImm(0x00);
    Dey();
    Tya();
    And(0x0F);
    Cmp(0x0F);
    if (!Z()) goto CODE_25E007;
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
CODE_25E007:
    Sty(0x0700);
CODE_25E00A:
    Lda(kDATA_25DFCF + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    Cpx(0x03);
    if (!Z()) goto CODE_25E00A;
}

// CODE_25E01A ($25E01A; line 51365): an object's extra byte into $02.
void LevelLoader::CODE_25E01A() {
    LdyImm(0x00);
    LdaLongY(Ram::Level_LevelDataPtrLo);
    Sta(0x02);
    CODE_25E020();
}

// CODE_25E020 ($25E020; line 51369).
void LevelLoader::CODE_25E020() {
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
}

// CODE_25E036 ($25E036; line 51383): an object's extra byte into $04.
void LevelLoader::CODE_25E036() {
    LdyImm(0x00);
    LdaLongY(Ram::Level_LevelDataPtrLo);
    Sta(0x04);
    CODE_25E020();
}

// CODE_25E03F ($25E03F; line 51391): CODE_25B717's twin.
void LevelLoader::CODE_25E03F() {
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
}


} // namespace Games::SMB3
