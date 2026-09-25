// The level loader's bank-$26 routines (M3 Unit 1; see LevelLoader.h): the
// fortress/castle tileset (2) and the airship/tank tileset (10) -- their
// initialisers, their resizable- and static-object dispatchers and their own
// object generators. The generators they share with other tilesets are in
// LevelLoadBank23.cpp.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $26's code sits at its names.
//
// Many routines here fall and branch into each other (the generators share
// loop tails); every label LevelLoaderRoutines.inc declares is its own
// member, and a fall-through or branch into one is a tail call.

#include "Games/SMB3/LevelLoader.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Fortress and castle (tileset 2).
constexpr uint32_t kDATA_268889 = 0x268889;  // the resizable objects' index base per $0E>>5 group
constexpr uint32_t kDATA_2688AE = 0x2688AE;  // the resizable-object handlers
constexpr uint32_t kDATA_26896D = 0x26896D;  // the static-object handlers
constexpr uint32_t kDATA_268A83 = 0x268A83;  // CODE_268A8B's first tile (two variants)
constexpr uint32_t kDATA_268A85 = 0x268A85;  // its middle tile
constexpr uint32_t kDATA_268A87 = 0x268A87;  // its last tile
constexpr uint32_t kDATA_268ABF = 0x268ABF;  // CODE_268AC3's fill tile (two variants)
constexpr uint32_t kDATA_268B49 = 0x268B49;  // CODE_268B4D's row tile (two variants)
constexpr uint32_t kDATA_268C1D = 0x268C1D;  // CODE_268C21's 2x2 block
// Airship and tank (tileset 10).
constexpr uint32_t kDATA_26B03D = 0x26B03D;  // the resizable objects' index base per $0E>>5 group
constexpr uint32_t kDATA_26B062 = 0x26B062;  // the resizable-object handlers
constexpr uint32_t kDATA_26B121 = 0x26B121;  // the static-object handlers
constexpr uint32_t kDATA_26B1BA = 0x26B1BA;  // CODE_26B1CB's first tile (two variants)
constexpr uint32_t kDATA_26B1BC = 0x26B1BC;  // its alternating middle tiles
constexpr uint32_t kDATA_26B1BE = 0x26B1BE;
constexpr uint32_t kDATA_26B1C0 = 0x26B1C0;  // its last tile
constexpr uint32_t kDATA_26B27F = 0x26B27F;  // CODE_26B287's column: top tile per column
constexpr uint32_t kDATA_26B281 = 0x26B281;  // alternating middle tiles
constexpr uint32_t kDATA_26B283 = 0x26B283;
constexpr uint32_t kDATA_26B285 = 0x26B285;  // bottom tile
constexpr uint32_t kDATA_26B436 = 0x26B436;  // CODE_26B43A's alternating tiles per row
constexpr uint32_t kDATA_26B438 = 0x26B438;
constexpr uint32_t kDATA_26B477 = 0x26B477;  // CODE_26B480's first/middle/last tile per row kind
constexpr uint32_t kDATA_26B47A = 0x26B47A;
constexpr uint32_t kDATA_26B47D = 0x26B47D;
constexpr uint32_t kDATA_26B4CA = 0x26B4CA;  // CODE_26B4D3's first/middle/last tile per row kind
constexpr uint32_t kDATA_26B4CD = 0x26B4CD;
constexpr uint32_t kDATA_26B4D0 = 0x26B4D0;
constexpr uint32_t kDATA_26B514 = 0x26B514;  // CODE_26B51E's single tile per object
constexpr uint32_t kDATA_26B52B = 0x26B52B;  // CODE_26B54E's two-wide blocks
constexpr uint32_t kDATA_26B586 = 0x26B586;  // CODE_26B58A's two-tile pairs
constexpr uint32_t kDATA_26B588 = 0x26B588;
constexpr uint32_t kDATA_26B5E6 = 0x26B5E6;  // CODE_26B5FE/CODE_26B620's end and body tiles
constexpr uint32_t kDATA_26B5E8 = 0x26B5E8;
constexpr uint32_t kDATA_26B6A8 = 0x26B6A8;  // CODE_26B718's $FF-terminated rows
constexpr uint32_t kDATA_26B733 = 0x26B733;  // CODE_26B7C1's $FF-terminated rows
constexpr uint32_t kDATA_26B7E1 = 0x26B7E1;  // CODE_26B7E5's single tile
constexpr uint32_t kDATA_26B7EF = 0x26B7EF;  // CODE_26B82E's $FF-terminated rows
constexpr uint32_t kDATA_26B80D = 0x26B80D;  // CODE_26B811's start offset in DATA_26B7EF
constexpr uint32_t kDATA_26B80F = 0x26B80F;  // and its row count - 1

} // namespace

// ---------------------------------------------------------------------------
// Fortress and castle
// ---------------------------------------------------------------------------

// SMB3_InitializeTileset02Level_FortressAndCastle_Main ($268830; line
// 104750): the empty layout (ceiling $E5 rows, then $02, then the floor
// $14-$17), then the header and objects.
void LevelLoader::SMB3_InitializeTileset02Level_FortressAndCastle_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x02);
        CODE_20986D();
        LdaImm(0xE5);
        CODE_209809();
        Cpx(0x10);
    } while (!Z());
    do {
        LdaImm(0x02);
        CODE_20986D();
        LdaImm(0x02);
        CODE_209809();
        Cpx(0x20);
    } while (!Z());
    do {
        LdaImm(0x02);
        CODE_20986D();
        CODE_209809();
        Cpx(0xD0);
    } while (!Z());
    do {
        LdaImm(0x14);
        CODE_20986D();
        Inx();
        LdaImm(0x15);
        CODE_20986D();
        Inx();
        Cpx(0xE0);
    } while (!Z());
    do {
        LdaImm(0x16);
        CODE_20986D();
        Inx();
        LdaImm(0x17);
        CODE_20986D();
        Inx();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessFortressAndCastleResizableObjects_Main ($268891; line 52632).
void LevelLoader::SMB3_ProcessFortressAndCastleResizableObjects_Main() {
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
    AdcM(kDATA_268889 + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_2688AE)) {
        case 0x00: CODE_23AD6F(); return;
        case 0x01: CODE_23AD73(); return;
        case 0x02: CODE_23AE2E(); return;
        case 0x03: case 0x04: CODE_2689EB(); return;
        case 0x05: CODE_268A0C(); return;
        case 0x06: CODE_268A45(); return;
        case 0x07: CODE_268A46(); return;
        case 0x08: CODE_268A47(); return;
        case 0x09: CODE_268A7F(); return;
        case 0x0A: CODE_268A89(); return;
        case 0x0B: CODE_268B45(); return;
        case 0x0C: CODE_268B4B(); return;
        case 0x0D: CODE_268AC1(); return;
        case 0x0E: CODE_268B29(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12:
        case 0x13: case 0x14: case 0x15: case 0x16: CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26:
        case 0x27: case 0x28: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: CODE_268B66(); return;
        case 0x2E: case 0x2F: CODE_268B8D(); return;
        case 0x30: CODE_23AD09(); return;
        case 0x31: case 0x32: CODE_23B04A(); return;
        case 0x33: CODE_23AC19(); return;
        case 0x34: CODE_23AC2A(); return;
        case 0x35: CODE_23AC42(); return;
        case 0x36: CODE_23AC61(); return;
        case 0x37: CODE_23AC80(); return;
        case 0x38: CODE_23ACAF(); return;
        case 0x39: CODE_268ABB(); return;
        case 0x3A: CODE_23B074(); return;
        default: DispatchOverrun("DATA_2688AE", a);
    }
}

// CODE_26895F ($26895F; line 52719): the static objects.
void LevelLoader::CODE_26895F() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_26896D)) {
        case 0x00: CODE_23A699(); return;
        case 0x01: CODE_268BCD(); return;
        case 0x02: CODE_268BEE(); return;
        case 0x03: CODE_23BE51(); return;
        case 0x04: CODE_268BFA(); return;
        case 0x05: CODE_268C06(); return;
        case 0x06: CODE_23A682(); return;
        case 0x07: CODE_268C21(); return;
        case 0x08: case 0x09: case 0x0A: case 0x0B:
        case 0x0C: case 0x0D: case 0x0E: case 0x0F:
            Untranslated("null entry of DATA_26896D ($000000)");
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        default: DispatchOverrun("DATA_26896D", a);
    }
}

// CODE_2689EB ($2689EB; line 52774): a horizontal run of $02 (the empty
// tile), $0706 & $0F + 1 wide.
void LevelLoader::CODE_2689EB() {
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
    Ldy(0x0700);
CODE_2689FF:
    LdaImm(0x02);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!N()) goto CODE_2689FF;
}

// CODE_268A0C ($268A0C; line 52798): a tile pair $02 over $03, each with
// attribute $01 in the plane $2000 above the layout.
void LevelLoader::CODE_268A0C() {
    Ldy(0x0700);
    LdaImm(0x02);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    Ora(0x2000);
    Tay();
    LdaImm(0x0102);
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
    LdaImm(0x03);
    StaLongY(0x2E);
    Rep(0x30);
    Tya();
    Ora(0x2000);
    Tay();
    LdaImm(0x0103);
    Xba();
    Sep(0x20);
    StaLongY(0x2E);
    Sep(0x10);
}

// CODE_268A45 ($268A45; line 52833): nothing.
void LevelLoader::CODE_268A45() {}

// CODE_268A46 ($268A46; line 52838): nothing.
void LevelLoader::CODE_268A46() {}

// CODE_268A47 ($268A47; line 52843): columns hanging from the ceiling --
// $8A at the object's row, $89 up to row 1, $88 there; four tiles apart.
void LevelLoader::CODE_268A47() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    CODE_268A51();
}

// CODE_268A51 ($268A51; line 52848).
void LevelLoader::CODE_268A51() {
    LdaImm(0x8A);
    StaLongY(0x2E);
    CODE_268A5C();
}

// CODE_268A58 ($268A58; line 52853).
void LevelLoader::CODE_268A58() {
    LdaImm(0x89);
    StaLongY(0x2E);
    CODE_268A5C();
}

// CODE_268A5C ($268A5C; line 52856).
void LevelLoader::CODE_268A5C() {
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    And(0xF0);
    Cmp(0x10);
    if (!Z()) { CODE_268A58(); return; }
    LdaImm(0x88);
    StaLongY(0x2E);
    LdxImm(0x03);
    Ldy(0x0700);
CODE_268A70:
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_268A70;
    Sty(0x0700);
    DecM(0x02);
    if (!N()) { CODE_268A51(); return; }
}

// CODE_268A7F ($268A7F; line 52879): a horizontal three-part run, variant 0.
void LevelLoader::CODE_268A7F() {
    LdxImm(0x00);
    CODE_268A8B();  // BEQ, always taken
}

// CODE_268A89 ($268A89; line 52892): variant 1.
void LevelLoader::CODE_268A89() {
    LdxImm(0x01);
    CODE_268A8B();
}

// CODE_268A8B ($268A8B; line 52894).
void LevelLoader::CODE_268A8B() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    Lda(kDATA_268A83 + x);
    StaLongY(0x2E);
    CODE_268AA4();
}

// CODE_268A9E ($268A9E; line 52903).
void LevelLoader::CODE_268A9E() {
    Lda(kDATA_268A85 + x);
    StaLongY(0x2E);
    CODE_268AA4();
}

// CODE_268AA4 ($268AA4; line 52906).
void LevelLoader::CODE_268AA4() {
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) { CODE_268A9E(); return; }
    Lda(kDATA_268A87 + x);
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_268ABB ($268ABB; line 52918): a rectangle of $9C.
void LevelLoader::CODE_268ABB() {
    LdxImm(0x01);
    CODE_268AC3();  // BNE, always taken
}

// CODE_268AC1 ($268AC1; line 52925): a rectangle of $E4.
void LevelLoader::CODE_268AC1() {
    LdxImm(0x00);
    CODE_268AC3();
}

// CODE_268AC3 ($268AC3; line 52927): the rectangle -- $02 (the extra byte)
// + 1 wide, $0706 & $0F + 1 tall.
void LevelLoader::CODE_268AC3() {
    CODE_268AE8();
CODE_268AC6:
    Lda(0x02);
    Sta(0x04);
CODE_268ACA:
    Lda(kDATA_268ABF + x);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_268ACA;
    CODE_268B0E();
    DecM(0x03);
    if (!N()) goto CODE_268AC6;
}

// CODE_268AE8 ($268AE8; line 52948): the object's fourth byte into $02,
// the layout pointer saved in $00/$01, the height in $03.
void LevelLoader::CODE_268AE8() {
    LdyImm(0x00);
    LdaLongY(0x2B);  // [Level_LevelDataPtr],y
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
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
}

// CODE_268B0E ($268B0E; line 52971): the saved pointer back, one row down.
void LevelLoader::CODE_268B0E() {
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

// CODE_268B29 ($268B29; line 52989): a rectangle of $E4, $0706 & $0F + 1
// wide, $02 + 1 tall.
void LevelLoader::CODE_268B29() {
    CODE_268AE8();
CODE_268B2C:
    Ldx(0x03);
CODE_268B2E:
    LdaImm(0xE4);
    StaLongY(0x2E);
    CODE_2AB73A();
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_268B2E;
    CODE_268B0E();
    DecM(0x02);
    if (!N()) goto CODE_268B2C;
}

// CODE_268B45 ($268B45; line 53007): a horizontal run of $E2.
void LevelLoader::CODE_268B45() {
    LdxImm(0x00);
    CODE_268B4D();  // BEQ, always taken
}

// CODE_268B4B ($268B4B; line 53014): a horizontal run of $E3.
void LevelLoader::CODE_268B4B() {
    LdxImm(0x01);
    CODE_268B4D();
}

// CODE_268B4D ($268B4D; line 53016).
void LevelLoader::CODE_268B4D() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x03);
    Ldy(0x0700);
CODE_268B57:
    Lda(kDATA_268B49 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_268B57;
}

// CODE_268B66 ($268B66; line 53031): $02 from the object down to row $B.
void LevelLoader::CODE_268B66() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_268B78:
    Ldx(0x02);
CODE_268B7A:
    LdaImm(0x02);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_268B7A;
    CODE_268B0E();
    Cpy(0xB0);
    if (!C()) goto CODE_268B78;
}

// CODE_268B8D ($268B8D; line 53055): a rectangle of $02, $02 (the extra
// byte) + 1 wide, $0706 & $0F + 1 tall.
void LevelLoader::CODE_268B8D() {
    LdyImm(0x00);
    LdaLongY(0x2B);  // [Level_LevelDataPtr],y
    Sta(0x02);
    Rep(0x20);
    IncM(Ram::Level_LevelDataPtrLo);
    Lda(0x2E);
    Sta(0x00);
    Sep(0x20);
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
    Sta(0x03);
CODE_268BAE:
    Ldy(0x0700);
    Lda(0x02);
    Sta(0x04);
CODE_268BB5:
    LdaImm(0x02);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x04);
    Lda(0x04);
    Cmp(0xFF);
    if (!Z()) goto CODE_268BB5;
    CODE_268B0E();
    DecM(0x03);
    if (!N()) goto CODE_268BAE;
}

// CODE_268BCD ($268BCD; line 53095): columns 0-$7F refilled -- $9D for
// the first $10, $02 after.
void LevelLoader::CODE_268BCD() {
    LdxImm(0x00);
    do {
        LdaImm(0x9D);
        CODE_209809();
        Cpx(0x10);
    } while (!Z());
    do {
        LdaImm(0x02);
        CODE_209809();
        Cpx(0x20);
    } while (!Z());
    do {
        LdaImm(0x02);
        CODE_209809();
        Cpx(0x80);
    } while (!Z());
}

// CODE_268BEE ($268BEE; line 53116): a single $9E.
void LevelLoader::CODE_268BEE() {
    Ldy(0x0700);
    LdaImm(0x9E);
    StaLongY(0x2E);
    CODE_2AB73A();
}

// CODE_268BFA ($268BFA; line 53125): a single $9B.
void LevelLoader::CODE_268BFA() {
    Ldy(0x0700);
    LdaImm(0x9B);
    StaLongY(0x2E);
    CODE_2A8705();
}

// CODE_268C06 ($268C06; line 53134): $E8 over $E9.
void LevelLoader::CODE_268C06() {
    Ldy(0x0700);
    LdaImm(0xE8);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    LdaImm(0xE9);
    StaLongY(0x2E);
}

// CODE_268C21 ($268C21; line 53154): a 2x2 block ($97 $98 / $99 $9A). The
// second row's Y is $0700 + $10 with no page carry into $2F.
void LevelLoader::CODE_268C21() {
    LdxImm(0x00);
    Ldy(0x0700);
CODE_268C26:
    Lda(kDATA_268C1D + x);
    StaLongY(0x2E);
    Iny();
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_268C26;
    Lda(0x0700);
    Clc();
    Adc(0x10);
    Tay();
    Cpx(0x04);
    if (!Z()) goto CODE_268C26;
}

// ---------------------------------------------------------------------------
// Airship and tank
// ---------------------------------------------------------------------------

// SMB3_InitializeTileset0ALevel_AirshipAndTank_Main ($26B028; line
// 104985): every column $06, then the header and objects.
void LevelLoader::SMB3_InitializeTileset0ALevel_AirshipAndTank_Main() {
    LdxImm(0x00);
    do {
        LdaImm(0x06);
        CODE_20986D();
        CODE_209809();
        Cpx(0xF0);
    } while (!Z());
    SMB3_LoadLevelDataAndHeader_Main();
}

// SMB3_ProcessAirshipAndTankResizableObjects_Main ($26B045; line 53327).
void LevelLoader::SMB3_ProcessAirshipAndTankResizableObjects_Main() {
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
    AdcM(kDATA_26B03D + x);
    Tax();
    Dex();
    Txa();
    switch (ExecutePtrLong(kDATA_26B062)) {
        case 0x00: CODE_26B1C2(); return;
        case 0x01: case 0x02: CODE_26B1FF(); return;
        case 0x03: CODE_26B212(); return;
        case 0x04: CODE_26B24B(); return;
        case 0x05: CODE_26B287(); return;
        case 0x06: CODE_26B2FC(); return;
        case 0x07: CODE_26B318(); return;
        case 0x08: CODE_26B335(); return;
        case 0x09: CODE_26B355(); return;
        case 0x0A: CODE_26B378(); return;
        case 0x0B: CODE_26B38D(); return;
        case 0x0C: CODE_26B3CA(); return;
        case 0x0D: case 0x0E: CODE_26B407(); return;
        case 0x0F: case 0x10: case 0x11: case 0x12:
        case 0x13: case 0x14: case 0x15: case 0x16: CODE_23AA8A(); return;
        case 0x17: case 0x18: case 0x19: CODE_23A6C1(); return;
        case 0x1A: case 0x1B: CODE_23A728(); return;
        case 0x1C: case 0x1D: CODE_23A81D(); return;
        case 0x1E: case 0x1F: CODE_23A8AE(); return;
        case 0x20: CODE_23AE7B(); return;
        case 0x21: case 0x22: CODE_23AEC7(); return;
        case 0x23: case 0x24: case 0x25: case 0x26:
        case 0x27: case 0x28: case 0x29: case 0x2A: CODE_23AF2A(); return;
        case 0x2B: CODE_23AABC(); return;
        case 0x2C: CODE_23A790(); return;
        case 0x2D: CODE_26B408(); return;
        case 0x2E: CODE_26B41D(); return;
        case 0x2F: CODE_26B43A(); return;
        case 0x30: CODE_26B4D3(); return;
        case 0x31: CODE_26B480(); return;
        case 0x32: CODE_26B5A5(); return;
        case 0x33: CODE_26B5BE(); return;
        case 0x34: CODE_26B5EA(); return;
        case 0x35: CODE_26B620(); return;
        case 0x36: CODE_26B655(); return;
        case 0x37: CODE_26B66F(); return;
        case 0x38: CODE_26B849(); return;
        case 0x39: CODE_2A838C(); return;
        case 0x3A: CODE_2A8338(); return;
        default: DispatchOverrun("DATA_26B062", a);
    }
}

// CODE_26B113 ($26B113; line 53412): the static objects.
void LevelLoader::CODE_26B113() {
    Lda(0x0E);
    And(0xE0);
    Lsr();
    Clc();
    AdcM(0x0706);
    Tax();
    switch (ExecutePtrLong(kDATA_26B121)) {
        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04:
        case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: CODE_26B51E(); return;
        case 0x0A: CODE_26B543(); return;
        case 0x0B: CODE_26B548(); return;
        case 0x0C: CODE_26B573(); return;
        case 0x0D: CODE_26B578(); return;
        case 0x0E: CODE_26B581(); return;
        case 0x0F: CODE_26B68D(); return;
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: CODE_23AA47(); return;
        case 0x29: CODE_23A943(); return;
        case 0x2A: case 0x2B: CODE_26B58A(); return;
        case 0x2C: CODE_26B6A3(); return;
        case 0x2D: CODE_26B707(); return;
        case 0x2E: CODE_26B7B0(); return;
        case 0x2F: CODE_26B7DC(); return;
        case 0x30: CODE_26B7E3(); return;
        case 0x31: case 0x32: CODE_26B811(); return;
        default: DispatchOverrun("DATA_26B121", a);
    }
}

// CODE_26B1C2 ($26B1C2; line 53488): a horizontal run, variant 0 --
// $0706 & $0F tiles: first, alternating middles, last.
void LevelLoader::CODE_26B1C2() {
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    CODE_26B1CB();
}

// CODE_26B1CB ($26B1CB; line 53493).
void LevelLoader::CODE_26B1CB() {
    Ldy(0x0700);
    Lda(kDATA_26B1BA + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (Z()) goto CODE_26B1F8;
CODE_26B1DC:
    Lda(kDATA_26B1BC + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (Z()) goto CODE_26B1F8;
    Lda(kDATA_26B1BE + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    if (!Z()) goto CODE_26B1DC;
CODE_26B1F8:
    Lda(kDATA_26B1C0 + x);
    StaLongY(0x2E);
}

// CODE_26B1FF ($26B1FF; line 53518): the same run, $02 (the extra byte)
// long, variant ($0706 - $20) >> 4.
void LevelLoader::CODE_26B1FF() {
    CODE_26B865();
    LdxImm(0x00);
    Lda(0x0706);
    Sec();
    Sbc(0x20);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    CODE_26B1CB();
}

// CODE_26B212 ($26B212; line 53533): a vertical column $E6, $E7/$E8
// alternating, $E9 -- $0706 & $0F rows below the top.
void LevelLoader::CODE_26B212() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    CODE_26B218();
}

// CODE_26B218 ($26B218; line 53537).
void LevelLoader::CODE_26B218() {
    Ldy(0x0700);
    LdaImm(0xE6);
    StaLongY(0x2E);
    CODE_26B238();
}

// CODE_26B222 ($26B222; line 53543).
void LevelLoader::CODE_26B222() {
    LdaImm(0xE7);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (Z()) { CODE_26B246(); return; }
    LdaImm(0xE8);
    StaLongY(0x2E);
    CODE_26B238();
}

// CODE_26B238 ($26B238; line 53557).
void LevelLoader::CODE_26B238() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!Z()) { CODE_26B222(); return; }
    CODE_26B246();
}

// CODE_26B246 ($26B246; line 53567).
void LevelLoader::CODE_26B246() {
    LdaImm(0xE9);
    StaLongY(0x2E);
}

// CODE_26B24B ($26B24B; line 53574): $0706 & $0F + 1 of CODE_26B218's
// three-row columns side by side.
void LevelLoader::CODE_26B24B() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
CODE_26B25A:
    LdxImm(0x02);
    CODE_26B218();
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
    DecM(0x02);
    if (!N()) goto CODE_26B25A;
}

// CODE_26B287 ($26B287; line 53614): two vertical columns side by side,
// $0706 & $0F tall: top, alternating middles, bottom.
void LevelLoader::CODE_26B287() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
CODE_26B298:
    Lda(0x02);
    Sta(0x03);
    Ldy(0x0700);
    Lda(kDATA_26B27F + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x03);
    if (Z()) goto CODE_26B2DE;
CODE_26B2B4:
    Lda(kDATA_26B281 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x03);
    if (Z()) goto CODE_26B2DE;
    Lda(kDATA_26B283 + x);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    DecM(0x03);
    if (!Z()) goto CODE_26B2B4;
CODE_26B2DE:
    Lda(kDATA_26B285 + x);
    StaLongY(0x2E);
    Lda(0x00);
    Sta(0x2E);
    Lda(0x01);
    Sta(0x2F);
    Ldy(0x0700);
    CODE_23BEBB();
    Sty(0x0700);
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_26B298;
}

// CODE_26B2FC ($26B2FC; line 53678): a horizontal run, $9D then $81s.
void LevelLoader::CODE_26B2FC() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x9D);
    StaLongY(0x2E);
    CODE_26B310();
}

// CODE_26B30C ($26B30C; line 53687).
void LevelLoader::CODE_26B30C() {
    LdaImm(0x81);
    StaLongY(0x2E);
    CODE_26B310();
}

// CODE_26B310 ($26B310; line 53690).
void LevelLoader::CODE_26B310() {
    CODE_23BEBB();
    Dex();
    if (!N()) { CODE_26B30C(); return; }
}

// CODE_26B318 ($26B318; line 53698): a horizontal run, $81s then $9D.
void LevelLoader::CODE_26B318() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    Cpx(0x00);
    if (Z()) goto CODE_26B330;
CODE_26B325:
    LdaImm(0x81);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!Z()) goto CODE_26B325;
CODE_26B330:
    LdaImm(0x9D);
    StaLongY(0x2E);
}

// CODE_26B335 ($26B335; line 53718): a vertical run, $82s then $9C.
// With $0706 & $0F = 0 the DEX wraps and the loop runs 256 times (retail).
void LevelLoader::CODE_26B335() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B33E:
    LdaImm(0x82);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!Z()) goto CODE_26B33E;
    LdaImm(0x9C);
    StaLongY(0x2E);
}

// CODE_26B355 ($26B355; line 53741): a vertical run, $9C then $82s.
void LevelLoader::CODE_26B355() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x9C);
    StaLongY(0x2E);
    CODE_26B369();
}

// CODE_26B365 ($26B365; line 53750).
void LevelLoader::CODE_26B365() {
    LdaImm(0x82);
    StaLongY(0x2E);
    CODE_26B369();
}

// CODE_26B369 ($26B369; line 53753).
void LevelLoader::CODE_26B369() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) { CODE_26B365(); return; }
}

// CODE_26B378 ($26B378; line 53767): a horizontal run of $9E.
void LevelLoader::CODE_26B378() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B381:
    LdaImm(0x9E);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_26B381;
}

// CODE_26B38D ($26B38D; line 53782): a vertical run $87 $88.. $89, its
// ends $9F/$A1 where they land on a $9E.
void LevelLoader::CODE_26B38D() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x9E);
    if (!Z()) goto CODE_26B3A1;
    LdaImm(0x9F);
    CODE_26B3A3();
    return;
CODE_26B3A1:
    LdaImm(0x87);
    CODE_26B3A3();
}

// CODE_26B3A3 ($26B3A3; line 53795).
void LevelLoader::CODE_26B3A3() {
    StaLongY(0x2E);
    CODE_26B3AC();
}

// CODE_26B3A8 ($26B3A8; line 53799).
void LevelLoader::CODE_26B3A8() {
    LdaImm(0x88);
    StaLongY(0x2E);
    CODE_26B3AC();
}

// CODE_26B3AC ($26B3AC; line 53802).
void LevelLoader::CODE_26B3AC() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!Z()) { CODE_26B3A8(); return; }
    LdaLongY(0x2E);
    Cmp(0x9E);
    if (!Z()) goto CODE_26B3C5;
    LdaImm(0xA1);
    CODE_26B3C7();
    return;
CODE_26B3C5:
    LdaImm(0x89);
    CODE_26B3C7();
}

// CODE_26B3C7 ($26B3C7; line 53820).
void LevelLoader::CODE_26B3C7() {
    StaLongY(0x2E);
}

// CODE_26B3CA ($26B3CA; line 53826): a vertical run $8A $8B.. $8C, its
// ends $A0/$A2 where they land on a $9E.
void LevelLoader::CODE_26B3CA() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaLongY(0x2E);
    Cmp(0x9E);
    if (!Z()) goto CODE_26B3DE;
    LdaImm(0xA0);
    CODE_26B3E0();
    return;
CODE_26B3DE:
    LdaImm(0x8A);
    CODE_26B3E0();
}

// CODE_26B3E0 ($26B3E0; line 53839).
void LevelLoader::CODE_26B3E0() {
    StaLongY(0x2E);
    CODE_26B3E9();
}

// CODE_26B3E5 ($26B3E5; line 53843).
void LevelLoader::CODE_26B3E5() {
    LdaImm(0x8B);
    StaLongY(0x2E);
    CODE_26B3E9();
}

// CODE_26B3E9 ($26B3E9; line 53846).
void LevelLoader::CODE_26B3E9() {
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!Z()) { CODE_26B3E5(); return; }
    LdaLongY(0x2E);
    Cmp(0x9E);
    if (!Z()) goto CODE_26B402;
    LdaImm(0xA2);
    CODE_26B404();
    return;
CODE_26B402:
    LdaImm(0x8C);
    CODE_26B404();
}

// CODE_26B404 ($26B404; line 53864).
void LevelLoader::CODE_26B404() {
    StaLongY(0x2E);
}

// CODE_26B407 ($26B407; line 53870): nothing.
void LevelLoader::CODE_26B407() {}

// CODE_26B408 ($26B408; line 53875): a horizontal run of $58.
void LevelLoader::CODE_26B408() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B411:
    LdaImm(0x58);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_26B411;
}

// CODE_26B41D ($26B41D; line 53890): a horizontal run, $C6s then $C7.
// With $0706 & $0F = 0 the DEX wraps and the loop runs 256 times (retail).
void LevelLoader::CODE_26B41D() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B426:
    LdaImm(0xC6);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!Z()) goto CODE_26B426;
    LdaImm(0xC7);
    StaLongY(0x2E);
}

// CODE_26B43A ($26B43A; line 53913): two rows, $0706 & $0F + 1 wide, of
// alternating tiles.
void LevelLoader::CODE_26B43A() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdxImm(0x00);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
CODE_26B44E:
    Lda(0x02);
    Sta(0x03);
CODE_26B452:
    Lda(kDATA_26B436 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (N()) goto CODE_26B46E;
    Lda(kDATA_26B438 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) goto CODE_26B452;
CODE_26B46E:
    CODE_26B881();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_26B44E;
}

// CODE_26B480 ($26B480; line 53955): a block five rows tall -- top row
// kind 0, three of kind 1, the bottom of kind 2 -- each row first,
// middles, last.
void LevelLoader::CODE_26B480() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    Ldy(0x0700);
    LdxImm(0x00);
    LdaImm(0x03);
    Sta(0x04);
    CODE_26B498();
}

// CODE_26B498 ($26B498; line 53967).
void LevelLoader::CODE_26B498() {
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_26B477 + x);
    StaLongY(0x2E);
    CODE_26B4AB();
}

// CODE_26B4A5 ($26B4A5; line 53974).
void LevelLoader::CODE_26B4A5() {
    Lda(kDATA_26B47A + x);
    StaLongY(0x2E);
    CODE_26B4AB();
}

// CODE_26B4AB ($26B4AB; line 53977).
void LevelLoader::CODE_26B4AB() {
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) { CODE_26B4A5(); return; }
    Lda(kDATA_26B47D + x);
    StaLongY(0x2E);
    CODE_26B881();
    LdxImm(0x01);
    DecM(0x04);
    if (!Z()) goto CODE_26B4C7;
    LdxImm(0x02);
    CODE_26B498();
    return;
CODE_26B4C7:
    if (!N()) { CODE_26B498(); return; }
}

// CODE_26B4D3 ($26B4D3; line 54005): CODE_26B480's block with its own
// tiles, $02 (the extra byte) wide, $0706 & $0F + 2 rows tall.
void LevelLoader::CODE_26B4D3() {
    CODE_26B865();
    Lda(0x0706);
    And(0x0F);
    Sta(0x04);
    Ldy(0x0700);
    LdxImm(0x00);
    CODE_26B4E2();
}

// CODE_26B4E2 ($26B4E2; line 54012).
void LevelLoader::CODE_26B4E2() {
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_26B4CA + x);
    StaLongY(0x2E);
    CODE_26B4F5();
}

// CODE_26B4EF ($26B4EF; line 54019).
void LevelLoader::CODE_26B4EF() {
    Lda(kDATA_26B4CD + x);
    StaLongY(0x2E);
    CODE_26B4F5();
}

// CODE_26B4F5 ($26B4F5; line 54022).
void LevelLoader::CODE_26B4F5() {
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) { CODE_26B4EF(); return; }
    Lda(kDATA_26B4D0 + x);
    StaLongY(0x2E);
    CODE_26B881();
    LdxImm(0x01);
    DecM(0x04);
    if (!Z()) goto CODE_26B511;
    LdxImm(0x02);
    CODE_26B4E2();
    return;
CODE_26B511:
    if (!N()) { CODE_26B4E2(); return; }
}

// CODE_26B51E ($26B51E; line 54045): a single tile from DATA_26B514 by
// $0706.
void LevelLoader::CODE_26B51E() {
    Ldx(0x0706);
    Ldy(0x0700);
    Lda(kDATA_26B514 + x);
    StaLongY(0x2E);
}

// CODE_26B543 ($26B543; line 54059): a 2x3 block from DATA_26B52B + 0.
void LevelLoader::CODE_26B543() {
    LdxImm(0x00);
    CODE_26B54A();
}

// CODE_26B548 ($26B548; line 54063): a 2x3 block from DATA_26B52B + 6.
void LevelLoader::CODE_26B548() {
    LdxImm(0x06);
    CODE_26B54A();
}

// CODE_26B54A ($26B54A; line 54065): six tiles.
void LevelLoader::CODE_26B54A() {
    LdaImm(0x06);
    Sta(0x02);
    CODE_26B54E();
}

// CODE_26B54E ($26B54E; line 54068): $02 tiles of DATA_26B52B from X, two
// a row.
void LevelLoader::CODE_26B54E() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Ldy(0x0700);
CODE_26B559:
    Lda(kDATA_26B52B + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x02);
    Inx();
    Txa();
    And(0x01);
    if (!Z()) goto CODE_26B559;
    CODE_26B881();
    Lda(0x02);
    if (!Z()) goto CODE_26B559;
}

// CODE_26B573 ($26B573; line 54090): a 2x2 block from DATA_26B52B + $0C.
void LevelLoader::CODE_26B573() {
    LdxImm(0x0C);
    CODE_26B57A();
}

// CODE_26B578 ($26B578; line 54094): a 2x2 block from DATA_26B52B + $10.
void LevelLoader::CODE_26B578() {
    LdxImm(0x10);
    CODE_26B57A();
}

// CODE_26B57A ($26B57A; line 54096): four tiles.
void LevelLoader::CODE_26B57A() {
    LdaImm(0x04);
    Sta(0x02);
    CODE_26B54E();
}

// CODE_26B581 ($26B581; line 54103): a 2x2 block from DATA_26B52B + $14.
void LevelLoader::CODE_26B581() {
    LdxImm(0x14);
    CODE_26B57A();
}

// CODE_26B58A ($26B58A; line 54115): a two-tile pair, $0706 - $0A picks it.
void LevelLoader::CODE_26B58A() {
    Ldy(0x0700);
    Lda(0x0706);
    Sec();
    Sbc(0x0A);
    Tax();
    Lda(kDATA_26B586 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    Lda(kDATA_26B588 + x);
    StaLongY(0x2E);
}

// CODE_26B5A5 ($26B5A5; line 54130): $C9 every other column.
void LevelLoader::CODE_26B5A5() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B5AE:
    LdaImm(0xC9);
    StaLongY(0x2E);
    CODE_23BEBB();
    CODE_23BEBB();
    Dex();
    if (!N()) goto CODE_26B5AE;
}

// CODE_26B5BE ($26B5BE; line 54146): a horizontal run $F6, $E4/$E3
// alternating, $FE -- $02 (the extra byte) long.
void LevelLoader::CODE_26B5BE() {
    CODE_26B865();
    Ldx(0x02);
    Ldy(0x0700);
    LdaImm(0xF6);
    CODE_26B5D8();
}

// CODE_26B5CB ($26B5CB; line 54153).
void LevelLoader::CODE_26B5CB() {
    LdaImm(0xE3);
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (Z()) { CODE_26B5E1(); return; }
    LdaImm(0xE4);
    CODE_26B5D8();
}

// CODE_26B5D8 ($26B5D8; line 54160).
void LevelLoader::CODE_26B5D8() {
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!Z()) { CODE_26B5CB(); return; }
    CODE_26B5E1();
}

// CODE_26B5E1 ($26B5E1; line 54165).
void LevelLoader::CODE_26B5E1() {
    LdaImm(0xFE);
    StaLongY(0x2E);
}

// CODE_26B5EA ($26B5EA; line 54178): two rows, $0706 & $0F + 2 wide --
// the end tile, then the body.
void LevelLoader::CODE_26B5EA() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    Ldy(0x0700);
    CODE_26B5FE();
}

// CODE_26B5FE ($26B5FE; line 54188).
void LevelLoader::CODE_26B5FE() {
    Lda(0x02);
    Sta(0x03);
    Lda(kDATA_26B5E6 + x);
    CODE_26B60D();
}

// CODE_26B609 ($26B609; line 54194).
void LevelLoader::CODE_26B609() {
    Lda(kDATA_26B5E8 + x);
    CODE_26B60D();
}

// CODE_26B60D ($26B60D; line 54196).
void LevelLoader::CODE_26B60D() {
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!N()) { CODE_26B609(); return; }
    CODE_26B881();
    Inx();
    Cpx(0x02);
    if (!Z()) { CODE_26B5FE(); return; }
}

// CODE_26B620 ($26B620; line 54209): CODE_26B5EA mirrored -- the body,
// then the end tile.
void LevelLoader::CODE_26B620() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    And(0x0F);
    Sta(0x02);
    LdxImm(0x00);
    Ldy(0x0700);
CODE_26B634:
    Lda(0x02);
    Sta(0x03);
CODE_26B638:
    Lda(kDATA_26B5E8 + x);
    StaLongY(0x2E);
    CODE_23BEBB();
    DecM(0x03);
    if (!Z()) goto CODE_26B638;
    Lda(kDATA_26B5E6 + x);
    StaLongY(0x2E);
    CODE_26B881();
    Inx();
    Cpx(0x02);
    if (!Z()) goto CODE_26B634;
}

// CODE_26B655 ($26B655; line 54238): a horizontal run, $2C then $2Ds.
void LevelLoader::CODE_26B655() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0x2C);
    CODE_26B665();
}

// CODE_26B663 ($26B663; line 54246).
void LevelLoader::CODE_26B663() {
    LdaImm(0x2D);
    CODE_26B665();
}

// CODE_26B665 ($26B665; line 54248).
void LevelLoader::CODE_26B665() {
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!N()) { CODE_26B663(); return; }
}

// CODE_26B66F ($26B66F; line 54257): a horizontal run $AC, $A3s, $BE.
void LevelLoader::CODE_26B66F() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
    LdaImm(0xAC);
    CODE_26B67F();
}

// CODE_26B67D ($26B67D; line 54265).
void LevelLoader::CODE_26B67D() {
    LdaImm(0xA3);
    CODE_26B67F();
}

// CODE_26B67F ($26B67F; line 54267).
void LevelLoader::CODE_26B67F() {
    StaLongY(0x2E);
    CODE_23BEBB();
    Dex();
    if (!Z()) { CODE_26B67D(); return; }
    LdaImm(0xBE);
    StaLongY(0x2E);
}

// CODE_26B68D ($26B68D; line 54278): $80 from the object to the end of its
// row, then 14 more rows of $10 ($00 counts down from $0E). Y is 8-bit and
// [$2E] never moves, so past row $F it wraps to the top of the page
// (retail).
void LevelLoader::CODE_26B68D() {
    LdaImm(0x0E);
    Sta(0x00);
    Ldy(0x0700);
CODE_26B694:
    LdaImm(0x80);
    StaLongY(0x2E);
    Iny();
    Tya();
    And(0x0F);
    if (!Z()) goto CODE_26B694;
    DecM(0x00);
    if (!N()) goto CODE_26B694;
}

// CODE_26B6A3 ($26B6A3; line 54295): a five-row shape from DATA_26B6A8.
void LevelLoader::CODE_26B6A3() {
    LdxImm(0x00);
    CODE_26B709();
}

// CODE_26B707 ($26B707; line 54313): the other shape, from DATA_26B6A8 + $23.
void LevelLoader::CODE_26B707() {
    LdxImm(0x23);
    CODE_26B709();
}

// CODE_26B709 ($26B709; line 54315).
void LevelLoader::CODE_26B709() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    LdaImm(0x04);
    Sta(0x03);
    CODE_26B715();
}

// CODE_26B715 ($26B715; line 54322).
void LevelLoader::CODE_26B715() {
    Ldy(0x0700);
    CODE_26B718();
}

// CODE_26B718 ($26B718; line 54324): a row of tiles until $FF.
void LevelLoader::CODE_26B718() {
CODE_26B718:
    Lda(kDATA_26B6A8 + x);
    Cmp(0xFF);
    if (Z()) goto CODE_26B72A;
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    goto CODE_26B718;
CODE_26B72A:
    CODE_26B881();
    Inx();
    DecM(0x03);
    if (!N()) { CODE_26B715(); return; }
}

// CODE_26B7B0 ($26B7B0; line 54360): a five-row shape from DATA_26B733.
void LevelLoader::CODE_26B7B0() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Ldy(0x0700);
    LdxImm(0x00);
    LdaImm(0x04);
    Sta(0x02);
    CODE_26B7C1();
}

// CODE_26B7C1 ($26B7C1; line 54369).
void LevelLoader::CODE_26B7C1() {
CODE_26B7C1:
    Lda(kDATA_26B733 + x);
    Cmp(0xFF);
    if (Z()) goto CODE_26B7D3;
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    goto CODE_26B7C1;
CODE_26B7D3:
    Inx();
    CODE_26B881();
    DecM(0x02);
    if (!N()) goto CODE_26B7C1;
}

// CODE_26B7DC ($26B7DC; line 54387): a single $FD.
void LevelLoader::CODE_26B7DC() {
    LdxImm(0x00);
    CODE_26B7E5();
}

// CODE_26B7E3 ($26B7E3; line 54394): a single $C3.
void LevelLoader::CODE_26B7E3() {
    LdxImm(0x01);
    CODE_26B7E5();
}

// CODE_26B7E5 ($26B7E5; line 54396).
void LevelLoader::CODE_26B7E5() {
    Ldy(0x0700);
    Lda(kDATA_26B7E1 + x);
    StaLongY(0x2E);
}

// CODE_26B811 ($26B811; line 54416): a shape from DATA_26B7EF, $0706 - 1
// picks which.
void LevelLoader::CODE_26B811() {
    Lda(0x2E);
    Sta(0x00);
    Lda(0x2F);
    Sta(0x01);
    Lda(0x0706);
    Sec();
    Sbc(0x01);
    Tax();
    Lda(kDATA_26B80F + x);
    Sta(0x02);
    Lda(kDATA_26B80D + x);
    Tax();
    Ldy(0x0700);
    CODE_26B82E();
}

// CODE_26B82E ($26B82E; line 54430).
void LevelLoader::CODE_26B82E() {
CODE_26B82E:
    Lda(kDATA_26B7EF + x);
    Cmp(0xFF);
    if (Z()) goto CODE_26B840;
    StaLongY(0x2E);
    CODE_23BEBB();
    Inx();
    goto CODE_26B82E;
CODE_26B840:
    Inx();
    CODE_26B881();
    DecM(0x02);
    if (!N()) goto CODE_26B82E;
}

// CODE_26B849 ($26B849; line 54448): a vertical run of $37.
void LevelLoader::CODE_26B849() {
    Lda(0x0706);
    And(0x0F);
    Tax();
    Ldy(0x0700);
CODE_26B852:
    LdaImm(0x37);
    StaLongY(0x2E);
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Lda(0x2F);
    Adc(0x00);
    Sta(0x2F);
    Dex();
    if (!N()) goto CODE_26B852;
}

// CODE_26B865 ($26B865; line 54469): the object's fourth byte into $02,
// the layout pointer saved in $00/$01.
void LevelLoader::CODE_26B865() {
    LdyImm(0x00);
    LdaLongY(0x2B);  // [Level_LevelDataPtr],y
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

// CODE_26B881 ($26B881; line 54488): the saved pointer back, one row down
// ($0700 += $10, the carry into $2F/$01).
void LevelLoader::CODE_26B881() {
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
