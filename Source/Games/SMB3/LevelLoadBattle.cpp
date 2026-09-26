// Battle Mode's tileset $12 in the level loader (M9, the flow unit; see
// LevelLoader.h for the style): SMB3_InitializeTileset12Level_BattleMode
// (the layout's fill), SMB3_ProcessBattleModeResizableObjects (the stage's
// rows, columns and pipes) and CODE_23A5E8 (its static objects: two 2x2
// blocks, a single $BC tile and a 10x2 block).
// The pipe and brick handlers the resizable table shares with the
// constructed plains (CODE_23A6C1, CODE_23A728, CODE_23A81D, CODE_23A8AE)
// are LevelLoadBank23.cpp's.
//
// Both the title menu's Battle Mode (SMB3_BattleMode_BootUpBattleMode) and
// the map's 2-player duel (CODE_2086C5) load their stage through here.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (bank $23 and bank $21's tables sit at
// their names).

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21A379 = 0x21A379;  // the resizable table's base per object bank ($0E >> 5)
constexpr uint32_t kDATA_21A464 = 0x21A464;  // CODE_23A60A's three row tiles
constexpr uint32_t kDATA_21A467 = 0x21A467;  // CODE_23A63C's two 2x2 blocks
constexpr uint32_t kDATA_21A46F = 0x21A46F;  // CODE_23A660's 10x2 block
constexpr uint32_t kDATA_23A585 = 0x23A585;  // the resizable objects' SMB3_ExecutePtr_Long table
constexpr uint32_t kDATA_23A5F6 = 0x23A5F6;  // the static objects' SMB3_ExecutePtr_Absolute table

// Tile literals.
constexpr uint8_t kLayoutFill = 0x02;        // the initialiser's fill (the stage's sky)
constexpr uint8_t kLayoutBottomFill = 0x50;  // the bottom screen's columns $D0-$EF
constexpr uint8_t kColumnTile = 0xC0;        // CODE_23A61F's vertical run
constexpr uint8_t kSingleTile = 0xBC;        // CODE_23A658
constexpr uint8_t kRowTileIfNonzero = 0x41;  // CODE_23A920's row where CODE_23BE71 returns A != 0
constexpr uint8_t kRowTileIfZero = 0x40;     // and where it returns 0

} // namespace

// SMB3_InitializeTileset12Level_BattleMode_Main ($23A548; line 105055): tile
// $02 over the layout (both halves, columns $00-$EF), then $50 over the
// bottom half's columns $D0-$EF -- `CPX #$F0` is the USA arm (PAL's is
// `CPX #$00`, which runs on to the end of the page) -- then the header and
// the objects.
void LevelLoader::SMB3_InitializeTileset12Level_BattleMode_Main() {
    LdxImm(0x00);
    do {
        LdaImm(kLayoutFill);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    LdxImm(0xD0);
    do {
        LdaImm(kLayoutBottomFill);
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessBattleModeResizableObjects_Main ($23A569; line 32893): the
// type byte's high nybble plus the object bank's base, less one, into
// DATA_23A585. Entries 5-$17 are null ($000000: the cartridge would jump to
// $000000); no stage uses them.
void LevelLoader::SMB3_ProcessBattleModeResizableObjects_Main() {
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
    AdcM(kDATA_21A379 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_23A585)) {
        case 0x00: CODE_23A5FE(); return;
        case 0x01: CODE_23A603(); return;
        case 0x02: CODE_23A608(); return;
        case 0x03: CODE_23A920(); return;
        case 0x04: CODE_23A61F(); return;
        case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C:
        case 0x0D: case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
        case 0x15: case 0x16: case 0x17:
            Untranslated("null entry in DATA_23A585 ($000000)");
        case 0x18: case 0x19: case 0x1A: CODE_23A6C1(); return;
        case 0x1B: case 0x1C: CODE_23A728(); return;
        case 0x1D: case 0x1E: CODE_23A81D(); return;
        case 0x1F: case 0x20: CODE_23A8AE(); return;
        default: DispatchOverrun("DATA_23A585", a);
    }
}

// CODE_23A5E8 ($23A5E8; line 32954): the static objects, by
// ($0E & $E0) / 2 + the type byte.
void LevelLoader::CODE_23A5E8() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrAbsolute(kDATA_23A5F6)) {
        case 0x00: CODE_23A635(); return;
        case 0x01: CODE_23A63A(); return;
        case 0x02: CODE_23A658(); return;
        case 0x03: CODE_23A660(); return;
        default: DispatchOverrun("DATA_23A5F6", a);
    }
}

// CODE_23A5FE / CODE_23A603 / CODE_23A608 ($23A5FE; line 32971): a row of
// (type & $0F) + 1 copies of DATA_21A464's tile 0, 1 or 2.
void LevelLoader::CODE_23A5FE() {
    LdxImm(0x00);
    CODE_23A60A();
}

void LevelLoader::CODE_23A603() {
    LdxImm(0x01);
    CODE_23A60A();
}

void LevelLoader::CODE_23A608() {
    LdxImm(0x02);
    CODE_23A60A();
}

void LevelLoader::CODE_23A60A() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x00);
    Ldy(0x0700);
CODE_23A614:
    Lda(kDATA_21A464 + x);
    StaLongY(0x2E);
    Iny();
    DecM(0x00);
    if (!N()) goto CODE_23A614;
}

// CODE_23A61F ($23A61F; line 32996): a column of (type & $0F) + 1 $C0 tiles.
void LevelLoader::CODE_23A61F() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_23A628:
    LdaImm(kColumnTile);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Dex();
    if (!N()) goto CODE_23A628;
}

// CODE_23A635 / CODE_23A63A ($23A635; line 33014): a 2x2 block from
// DATA_21A467, entries 0-3 or 4-7.
void LevelLoader::CODE_23A635() {
    LdxImm(0x00);
    CODE_23A63C();
}

void LevelLoader::CODE_23A63A() {
    LdxImm(0x04);
    CODE_23A63C();
}

void LevelLoader::CODE_23A63C() {
    Ldy(0x0700);
CODE_23A63F:
    Lda(kDATA_21A467 + x);
    StaLongY(0x2E);
    Iny();
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_23A63F;
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Tay();
    Txa();
    And(0x03);
    if (!Z()) goto CODE_23A63F;
}

// CODE_23A658 ($23A658; line 33041): one $BC tile.
void LevelLoader::CODE_23A658() {
    Ldy(0x0700);
    LdaImm(kSingleTile);
    StaLongY(0x2E);
}

// CODE_23A660 ($23A660; line 33049): DATA_21A46F's 10x2 block, $0700 moved
// down a row after each (so it is left one row past the block).
void LevelLoader::CODE_23A660() {
    LdxImm(0x00);
CODE_23A662:
    Ldy(0x0700);
    LdaImm(0x09);
    Sta(0x00);
CODE_23A669:
    Lda(kDATA_21A46F + x);
    StaLongY(0x2E);
    Iny();
    Inx();
    DecM(0x00);
    if (!N()) goto CODE_23A669;
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Sta(0x0700);
    Cpx(0x14);
    if (!Z()) goto CODE_23A662;
}

// CODE_23A920 ($23A920; line 33454): a row of (type & $0F) + 1 tiles, $40
// where CODE_23BE71 finds the cell free (A = 0) and $41 where it does not,
// stepping with CODE_23BEBB.
void LevelLoader::CODE_23A920() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_23A92A:
    LdxImm(kRowTileIfNonzero);
    CODE_23BE71();
    Cmp(0x00);
    if (!Z()) goto CODE_23A935;
    LdxImm(kRowTileIfZero);
CODE_23A935:
    Txa();
    StaLongY(0x2E);
    IncM(0x0F);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_23A92A;
}

} // namespace Games::SMB3
