// The level loader's bank-$24 routines (M3 Unit 1; see LevelLoader.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json.

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Each resizable dispatcher's first entry per object group ($0E >> 5):
// the groups are 15 types apart.
constexpr uint32_t kDATA_248935 = 0x248935;
constexpr uint32_t kDATA_24895A = 0x24895A;  // constructed plain, resizable objects
constexpr uint32_t kDATA_2489F8 = 0x2489F8;  // constructed plain, static objects
constexpr uint32_t kDATA_24ADDB = 0x24ADDB;
constexpr uint32_t kDATA_24AE00 = 0x24AE00;  // grassy plain / underground, resizable
constexpr uint32_t kDATA_24AF01 = 0x24AF01;  // grassy plain / underground, static
constexpr uint32_t kDATA_24E68D = 0x24E68D;
constexpr uint32_t kDATA_24E6B2 = 0x24E6B2;  // sky plain, resizable
constexpr uint32_t kDATA_24E768 = 0x24E768;  // sky plain, static
constexpr uint32_t kDATA_24E7E6 = 0x24E7E6;  // CODE_24E7E8's two tiles
constexpr uint32_t kDATA_24E815 = 0x24E815;  // CODE_24E821: left, middle, right tiles
constexpr uint32_t kDATA_24E819 = 0x24E819;
constexpr uint32_t kDATA_24E81D = 0x24E81D;
constexpr uint32_t kDATA_24E8CD = 0x24E8CD;  // CODE_24E8D9: left, middle, right tiles
constexpr uint32_t kDATA_24E8D1 = 0x24E8D1;
constexpr uint32_t kDATA_24E8D5 = 0x24E8D5;
constexpr uint32_t kDATA_24E932 = 0x24E932;  // CODE_24E938: two rows' left, middle, right
constexpr uint32_t kDATA_24E934 = 0x24E934;
constexpr uint32_t kDATA_24E936 = 0x24E936;
constexpr uint32_t kDATA_24E975 = 0x24E975;  // CODE_24E978's tile per type
constexpr uint32_t kDATA_24E99B = 0x24E99B;  // CODE_24E99F: two rows of tile pairs
constexpr uint32_t kDATA_24E99D = 0x24E99D;
constexpr uint32_t kDATA_24E9D8 = 0x24E9D8;  // CODE_24E9DE: two rows' left, middle, right
constexpr uint32_t kDATA_24E9DA = 0x24E9DA;
constexpr uint32_t kDATA_24E9DC = 0x24E9DC;
constexpr uint32_t kDATA_24EA21 = 0x24EA21;  // CODE_24EA27: the bottom tile, then the column's
constexpr uint32_t kDATA_24EA23 = 0x24EA23;

} // namespace

// SMB3_InitializeTileset01Level_ConstructedPlain_Main ($248920; line 104730):
// tile $80 over the whole layout, then the header and objects.
void LevelLoader::SMB3_InitializeTileset01Level_ConstructedPlain_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x80);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessConstructedPlainResizableObjects_Main ($24893D; line 46021):
// type = DATA_248935[$0E >> 5] + ($0706 >> 4) - 1.
void LevelLoader::SMB3_ProcessConstructedPlainResizableObjects_Main() {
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
    AdcM(kDATA_248935 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_24895A)) {
        case 0x00: SMB3_ConstructedPlainResizableObj00_GroundedWhiteScrewPanel_Main(); return;
        case 0x01: SMB3_ConstructedPlainResizableObj01_GroundedOrangeScrewPanel_Main(); return;
        case 0x02: SMB3_ConstructedPlainResizableObj02_GroundedGreenScrewPanel_Main(); return;
        case 0x03: SMB3_ConstructedPlainResizableObj03_GroundedBlueScrewPanel_Main(); return;
        case 0x04: SMB3_ConstructedPlainResizableObj04_FloatingWhiteScrewPanel_Main(); return;
        case 0x05: SMB3_ConstructedPlainResizableObj05_FloatingOrangeScrewPanel_Main(); return;
        case 0x06: SMB3_ConstructedPlainResizableObj06_FloatingGreenScrewPanel_Main(); return;
        case 0x07: SMB3_ConstructedPlainResizableObj07_FloatingBlueScrewPanel_Main(); return;
        case 0x08: SMB3_ConstructedPlainResizableObj08_LineOfBushes_Main(); return;
        case 0x09: SMB3_ConstructedPlainResizableObj09_Hole_Main(); return;
        case 0x0A: SMB3_ConstructedPlainResizableObj0A_SmilingClouds_Main(); return;
        case 0x0B: SMB3_ConstructedPlainResizableObj0B_WoodenGround_Main(); return;
        case 0x0C: SMB3_ConstructedPlainResizableObj0C_UnderwaterWoodenGround_Main(); return;
        case 0x0D: CODE_23B369(); return;
        case 0x0E: CODE_23B26D(); return;
        case 0x0F: SMB3_ConstructedPlainResizableObj0F_BrickBlocks_Main(); return;
        case 0x10: SMB3_ConstructedPlainResizableObj10_CoinQuestionMarkBlocks_Main(); return;
        case 0x11: SMB3_ConstructedPlainResizableObj11_CoinBrickBlocks_Main(); return;
        case 0x12: SMB3_ConstructedPlainResizableObj12_WoodBlocks_Main(); return;
        case 0x13: case 0x15: CODE_23AA8A(); return;
        case 0x14: SMB3_ConstructedPlainResizableObj14_NoteBlocks_Main(); return;
        case 0x16: SMB3_ConstructedPlainResizableObj16_Coins_Main(); return;
        case 0x17: SMB3_ConstructedPlainResizableObj17_ExitEnabledVerticalUpPipe_Main(); return;
        case 0x18: SMB3_ConstructedPlainResizableObj18_VerticalUpPipe_Main(); return;
        case 0x19: SMB3_ConstructedPlainResizableObj19_AltExitEnabledVerticallUpPipe_Main(); return;
        case 0x1A: SMB3_ConstructedPlainResizableObj1A_ExitEnabledVerticalDownPipe_Main(); return;
        case 0x1B: SMB3_ConstructedPlainResizableObj1B_VerticalDownPipe_Main(); return;
        case 0x1C: SMB3_ConstructedPlainResizableObj1C_ExitEnabledLeftPipe_Main(); return;
        case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: SMB3_ConstructedPlainResizableObj20_BulletBillShooter_Main(); return;
        case 0x21: CODE_23AEC7(); return;
        case 0x22: SMB3_ConstructedPlainResizableObj22_PSwitchCoins_Main(); return;
        case 0x23: case 0x24: case 0x26: case 0x27: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x25: SMB3_ConstructedPlainResizableObj25_WaterWithNoCurrent_Main(); return;
        case 0x28: SMB3_ConstructedPlainResizableObj28_DiamondBlocks_Main(); return;
        case 0x2B: SMB3_ConstructedPlainResizableObj2B_ThrowBlocks_Main(); return;
        case 0x2C: SMB3_ConstructedPlainResizableObj2C_VerticalScreenScrollingPipe_Main(); return;
        case 0x2D: CODE_23B024(); return;
        case 0x2E: CODE_2A8674(); return;
        case 0x2F: CODE_2A8394(); return;
        default: DispatchOverrun("DATA_24895A", a);
    }
}

// CODE_2489EA ($2489EA; line 46095): the constructed plain's static
// objects, type = ($0E & $E0) / 2 + $0706.
void LevelLoader::CODE_2489EA() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_2489F8)) {
        case 0x00: CODE_23AAC1(); return;
        case 0x01: CODE_23AAC7(); return;
        case 0x02: CODE_23AACD(); return;
        case 0x03: CODE_23B233(); return;
        case 0x04: CODE_23A699(); return;
        case 0x05: CODE_23A682(); return;
        case 0x06: CODE_23B23D(); return;
        case 0x07: CODE_23B06C(); return;
        case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
            Untranslated("null entry in DATA_2489F8");
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_2489F8", a);
    }
}

// SMB3_InitializeTilesetXXLevel_GrassyPlainUndergroundOrBonus_Main ($24ADB8;
// line 104802): tile $02 over the whole layout (two identical loops).
void LevelLoader::SMB3_InitializeTilesetXXLevel_GrassyPlainUndergroundOrBonus_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x02);
        CODE_20986D();
        CODE_209809();
        Cpx(0x10);
    } while (!Z());
    do {
        LdaImm(0x02);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessGrassyPlainResizableObjects_Main ($24ADE3; line 46321), also
// the underground and bonus room's.
void LevelLoader::SMB3_ProcessGrassyPlainResizableObjects_Main() {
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
    AdcM(kDATA_24ADDB + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_24AE00)) {
        case 0x00: case 0x04: case 0x08: CODE_23B4A3(); return;
        case 0x01: case 0x05: case 0x09: CODE_23B50E(); return;
        case 0x02: case 0x06: case 0x0A: CODE_23B5AA(); return;
        case 0x03: case 0x07: case 0x0B: CODE_23B622(); return;
        case 0x0C: case 0x0D: case 0x0E: CODE_23B8E5(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16:
            CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A:
            CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: case 0x31: case 0x35: CODE_23B698(); return;
        case 0x2E: case 0x32: case 0x36: CODE_23B720(); return;
        case 0x2F: case 0x33: case 0x37: CODE_23B7E4(); return;
        case 0x30: case 0x34: case 0x38: CODE_23B86B(); return;
        case 0x39: case 0x3A: case 0x3B: CODE_23B946(); return;
        case 0x3C: case 0x3D: case 0x3E: CODE_23BB32(); return;
        case 0x3F: case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: CODE_23B960(); return;
        case 0x45: case 0x46: case 0x47: CODE_23BA32(); return;
        case 0x48: CODE_23BC59(); return;
        case 0x49: CODE_23A811(); return;
        case 0x4A: CODE_23BCB5(); return;
        case 0x4B: case 0x4C: CODE_23BD06(); return;
        case 0x4D: CODE_23B369(); return;
        case 0x4E: CODE_2A8674(); return;
        case 0x4F: CODE_2AB753(); return;
        case 0x50: CODE_2AB787(); return;
        default: DispatchOverrun("DATA_24AE00", a);
    }
}
// The same routine under its other two labels ($24ADE3; lines 46322-46323).
void LevelLoader::SMB3_ProcessUndergroundAndBonusRoomResizableObjects() {
    SMB3_ProcessGrassyPlainResizableObjects_Main();
}
void LevelLoader::SMB3_ProcessUndergroundAndBonusRoomResizableObjects_Main() {
    SMB3_ProcessGrassyPlainResizableObjects_Main();
}

// CODE_24AEF3 ($24AEF3; line 46430): the grassy plain / underground's
// static objects.
void LevelLoader::CODE_24AEF3() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_24AF01)) {
        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
        case 0x08: case 0x09: case 0x0A: case 0x0B: CODE_23B3B8(); return;
        case 0x0C: case 0x0D: case 0x0E: CODE_23BBAE(); return;
        case 0x0F: CODE_23A699(); return;
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        case 0x2A: CODE_23AAC1(); return;
        case 0x2B: CODE_23AAC7(); return;
        case 0x2C: CODE_23AACD(); return;
        case 0x2D: case 0x2E: case 0x2F: CODE_23BBAF(); return;
        case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
        case 0x38: case 0x39: case 0x3A: case 0x3B: case 0x3C: case 0x3D: case 0x3E: case 0x3F:
            CODE_23BD3C(); return;
        case 0x40: case 0x41: case 0x42: CODE_23BD30(); return;
        default: DispatchOverrun("DATA_24AF01", a);
    }
}

// SMB3_InitializeTilesetXXLevel_SkyPlains_Main ($24E668; line 104832): tile
// $80, with $86 in CODE_209809's rows of the first 16 columns.
void LevelLoader::SMB3_InitializeTilesetXXLevel_SkyPlains_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x80);
        CODE_20986D();
        LdaImm(0x86);
        CODE_209809();
        Cpx(0x10);
    } while (!Z());
    do {
        LdaImm(0x80);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessSkyPlainResizableObjects_Main ($24E695; line 46666), also the
// snowy sky plain's.
void LevelLoader::SMB3_ProcessSkyPlainResizableObjects_Main() {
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
    AdcM(kDATA_24E68D + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_24E6B2)) {
        case 0x00: CODE_24E7F9(); return;
        case 0x01: case 0x02: CODE_24E821(); return;
        case 0x03: CODE_24E876(); return;
        case 0x04: CODE_24E8AC(); return;
        case 0x05: case 0x06: CODE_24E8D9(); return;
        case 0x07: CODE_23AC19(); return;
        case 0x08: CODE_23AC2A(); return;
        case 0x09: CODE_23AC42(); return;
        case 0x0A: CODE_23AC61(); return;
        case 0x0B: CODE_24E9DE(); return;
        case 0x0C: CODE_23AC80(); return;
        case 0x0D: CODE_23ACAF(); return;
        case 0x0E: CODE_24E938(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16:
            CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A:
            CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: case 0x2E: case 0x2F: CODE_24E978(); return;
        case 0x30: CODE_23B074(); return;
        case 0x31: case 0x32: CODE_23B04A(); return;
        case 0x33: CODE_23B042(); return;
        case 0x34: CODE_24E99F(); return;
        case 0x35: CODE_23B028(); return;
        case 0x36: CODE_24EA6D(); return;
        case 0x37: CODE_2AB77C(); return;
        default: DispatchOverrun("DATA_24E6B2", a);
    }
}
// The same routine under its other two labels ($24E695; lines 46667-46668).
void LevelLoader::SMB3_ProcessSnowySkyPlainResizableObjects() {
    SMB3_ProcessSkyPlainResizableObjects_Main();
}
void LevelLoader::SMB3_ProcessSnowySkyPlainResizableObjects_Main() {
    SMB3_ProcessSkyPlainResizableObjects_Main();
}

// CODE_24E75A ($24E75A; line 46750): the sky plain's static objects.
void LevelLoader::CODE_24E75A() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_24E768)) {
        case 0x00: CODE_24EA1B(); return;
        case 0x01: CODE_24EA1C(); return;
        case 0x02: CODE_24EA1D(); return;
        case 0x03: CODE_24EA25(); return;
        case 0x04: CODE_24EA52(); return;
        case 0x05: CODE_23A699(); return;
        case 0x06: case 0x07: CODE_24E7E8(); return;
        case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
            Untranslated("null entry in DATA_24E768");
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_24E768", a);
    }
}

// CODE_24E7E8 ($24E7E8; line 46808): one tile, $8D or $D0 by type 6/7.
void LevelLoader::CODE_24E7E8() {
    Lda(0x0706);
    Sec();
    Sbc(0x06);
    Tax();
    Ldy(0x0700);
    Lda(kDATA_24E7E6 + x);
    StaLongY(0x2E);
}

// CODE_24E7F9 ($24E7F9; line 46820): a row $4A, $4B... $4C, its length
// the object's extra byte.
void LevelLoader::CODE_24E7F9() {
    CODE_24EA81();
    Ldy(0x0700);
    LdaImm(0x4A);
    StaLongY(0x2E);
    goto CODE_24E809;
CODE_24E805:
    LdaImm(0x4B);
    StaLongY(0x2E);
CODE_24E809:
    CODE_23BEBB();
    Dex();
    if (!Z()) goto CODE_24E805;
    LdaImm(0x4C);
    StaLongY(0x2E);
}

// CODE_24E821 ($24E821; line 46849): two rows of left/middle/right tiles,
// the pair picked by the type ($20 or other).
void LevelLoader::CODE_24E821() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Lda(0x0706);
    And(0xF0);
    Cmp(0x20);
    if (Z()) goto CODE_24E836;
    LdxImm(0x02);
CODE_24E836:
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_24E815 + x);
    StaLongY(0x2E);
    goto CODE_24E84E;
CODE_24E848:
    Lda(kDATA_24E819 + x);
    StaLongY(0x2E);
CODE_24E84E:
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_24E848;
    Lda(kDATA_24E81D + x);
    StaLongY(0x2E);
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Lda(0x01);
    Adc(0x00);
    Sta(0x2F);
    Lda(0x00);
    Sta(0x2E);
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_24E836;
}

// CODE_24E876 ($24E876; line 46895): a row of $81, and a row of $25 under
// it in the snowy sky plain (tileset $0C).
void LevelLoader::CODE_24E876() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Tax();
    Ldy(0x0700);
CODE_24E889:
    LdaImm(0x81);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_24E889;
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x0C);
    if (!Z()) return;
    CODE_24EA8D();
    Ldx(0x02);
CODE_24E8A0:
    LdaImm(0x25);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_24E8A0;
}

// CODE_24E8AC ($24E8AC; line 46927): a row $82, $83... $84.
void LevelLoader::CODE_24E8AC() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdaImm(0x82);
    StaLongY(0x2E);
    goto CODE_24E8C0;
CODE_24E8BC:
    LdaImm(0x83);
    StaLongY(0x2E);
CODE_24E8C0:
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_24E8BC;
    LdaImm(0x84);
    StaLongY(0x2E);
}

// CODE_24E8D9 ($24E8D9; line 46958): rows of left/middle/right tiles down
// through the sky ($80), the first pair picked by the type ($60 or other).
void LevelLoader::CODE_24E8D9() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Lda(0x0706);
    And(0xF0);
    Cmp(0x60);
    if (Z()) goto CODE_24E8EE;
    LdxImm(0x02);
CODE_24E8EE:
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x80);
    if (!Z()) return;
    Lda(kDATA_24E8CD + x);
    StaLongY(0x2E);
    goto CODE_24E90C;
CODE_24E906:
    Lda(kDATA_24E8D1 + x);
    StaLongY(0x2E);
CODE_24E90C:
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_24E906;
    Cpx(0x02);
    if (!Z()) goto CODE_24E922;
    LdaLongY(0x2E);
    Cmp(0x80);
    if (Z()) goto CODE_24E922;
    LdaImm(0x25);
    goto CODE_24E926;
CODE_24E922:
    Lda(kDATA_24E8D5 + x);
CODE_24E926:
    StaLongY(0x2E);
    CODE_24EA8D();
    Txa();
    Ora(0x01);
    Tax();
    goto CODE_24E8EE;
}

// CODE_24E938 ($24E938; line 47020): two rows of left/middle/right tiles.
void LevelLoader::CODE_24E938() {
    Rep(0x20);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_24E94C:
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_24E932 + x);
    StaLongY(0x2E);
    goto CODE_24E95E;
CODE_24E958:
    Lda(kDATA_24E934 + x);
    StaLongY(0x2E);
CODE_24E95E:
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_24E958;
    Lda(kDATA_24E936 + x);
    StaLongY(0x2E);
    CODE_24EA8D();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_24E94C;
}

// CODE_24E978 ($24E978; line 47057): a row of one tile, by type $1x-$3x.
void LevelLoader::CODE_24E978() {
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
CODE_24E98C:
    Lda(kDATA_24E975 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_24E98C;
}

// CODE_24E99F ($24E99F; line 47087): two rows of alternating tile pairs.
void LevelLoader::CODE_24E99F() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_24E9B3:
    Lda(0x02);
    Sta(0x03);
CODE_24E9B7:
    Lda(kDATA_24E99B + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Lda(kDATA_24E99D + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_24E9B7;
    CODE_24EA8D();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_24E9B3;
}

// CODE_24E9DE ($24E9DE; line 47126): two rows of left/middle/right tiles.
void LevelLoader::CODE_24E9DE() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
CODE_24E9F2:
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_24E9D8 + x);
    StaLongY(0x2E);
    goto CODE_24EA04;
CODE_24E9FE:
    Lda(kDATA_24E9DA + x);
    StaLongY(0x2E);
CODE_24EA04:
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_24E9FE;
    Lda(kDATA_24E9DC + x);
    StaLongY(0x2E);
    CODE_24EA8D();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_24E9F2;
}

// CODE_24EA1B ($24EA1B; line 47160) and CODE_24EA1C ($24EA1C; line 47165):
// RTL.
void LevelLoader::CODE_24EA1B() {}
void LevelLoader::CODE_24EA1C() {}

// CODE_24EA1D ($24EA1D; line 47170): CODE_24EA27 with X = 0.
void LevelLoader::CODE_24EA1D() {
    LdxImm(0x00);
    CODE_24EA27();
}

// CODE_24EA25 ($24EA25; line 47180): CODE_24EA27 with X = 1.
void LevelLoader::CODE_24EA25() {
    LdxImm(0x01);
    CODE_24EA27();
}

// CODE_24EA27 ($24EA27; line 47182): a bottom tile, then a column up
// through the sky ($80) to the first solid tile, which is overwritten too.
void LevelLoader::CODE_24EA27() {
    Ldy(0x0700);
    Lda(kDATA_24EA21 + x);
    StaLongY(0x2E);
    goto CODE_24EA3E;
CODE_24EA32:
    LdaLongY(0x2E);
    Cmp(0x80);
    if (!Z()) goto CODE_24EA4B;
    Lda(kDATA_24EA23 + x);
    StaLongY(0x2E);
CODE_24EA3E:
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    Lda(0x2F);
    Sbc(0x00);
    Sta(0x2F);
    goto CODE_24EA32;
CODE_24EA4B:
    Lda(kDATA_24EA23 + x);
    StaLongY(0x2E);
}

// CODE_24EA52 ($24EA52; line 47211): a column of $47 down through the sky.
void LevelLoader::CODE_24EA52() {
    Ldy(0x0700);
CODE_24EA55:
    LdaLongY(0x2E);
    Cmp(0x80);
    if (!Z()) return;
    LdaImm(0x47);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    goto CODE_24EA55;
}

// CODE_24EA6D ($24EA6D; line 47233): a row of $66, the extra byte + 1 long.
void LevelLoader::CODE_24EA6D() {
    CODE_24EA81();
    Ldy(0x0700);
CODE_24EA73:
    LdaImm(0x66);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    Cpx(0xFF);
    if (!Z()) goto CODE_24EA73;
}

// CODE_24EA81 ($24EA81; line 47247): X = the object's extra byte, and the
// level data pointer past it.
void LevelLoader::CODE_24EA81() {
    LdyImm(0x00);
    LdaLongY(0x2B);  // [Level_LevelDataPtrLo],y
    Tax();
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Sep(0x20);
}

// CODE_24EA8D ($24EA8D; line 47258): back to the saved row block ($00) one
// row further down; Y = the new $0700.
void LevelLoader::CODE_24EA8D() {
    Rep(0x20);
    Lda(0x00);
    Sta(0x2E);
    Sep(0x20);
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
