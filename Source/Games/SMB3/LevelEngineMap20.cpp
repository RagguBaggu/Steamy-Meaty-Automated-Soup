// The level engine's routines, $20801F-$2AFD75 (M6, the map; see LevelEngine.h):
// the VBlank wait, the column/row builders the map scrolls with (bank $20,
// +$3B from their names), and bank $2A's window effects -- the map's
// "WORLD n" box window, the circle iris (M3's LevelSetup has the same
// routines) and world 8's darkness circle around the player.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $2A's region sits at its labels'
// names.
//
// Direct page: CODE_2AFA63 sets D = $0200 from its TCD to the PLD in
// CODE_2AFC71; inside, every `.b` operand is written as the full address it
// reaches (the listing spells most of them out, e.g. `STZ.b $029D`).
//
// Two loops here run across routine boundaries (CODE_2AFCE7 <-> CODE_2AFD75,
// one pass per window-table row): the BRLs are tail calls, so the host
// recursion is ~$E0 passes deep.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_218200 = 0x218200;  // a horizontal level's layout screen pointers (dw)
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's layout screen pointers, low
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high
constexpr uint32_t kCODE_21CE5A = 0x21CE5A;  // the tilesets' Map16 tile tables, address (dw)
constexpr uint32_t kCODE_21CE80 = 0x21CE80;  // and bank
// Bank $2A.
constexpr uint32_t kDATA_2AF9A4 = 0x2AF9A4;  // the iris's starting radius per mode (1-4)
constexpr uint32_t kDATA_2AFC74 = 0x2AFC74;  // the darkness circle's half-widths per row (right/left)
// Bank $00 (the shell's): the circle iris's tables, SMB3_CircleHDMAData.
constexpr uint32_t kCircleHDMAData_DATA_0096BD = 0x0096FF;  // a quarter circle's half-widths ($00-$FF)
constexpr uint32_t kCircleHDMAData_DATA_00973E = 0x009780;  // the step through it per radius (16-bit)

// The window HDMA tables in bank $7F.
constexpr uint32_t kWindowHDMATable1 = Ram::Global_WindowHDMATable1;  // $7F9000
constexpr uint32_t kWindowHDMATable2 = Ram::Global_WindowHDMATable2;  // $7F9200

// A 24-bit pointer in RAM at `at` (a `[dp]` operand whose direct page is
// not 0).
uint32_t Pointer24(Soup::Bus& bus, uint32_t at) {
    return bus.Read8(at) | (bus.Read8(at + 1) << 8) | (bus.Read8(at + 2) << 16);
}

} // namespace

// CODE_20801F ($20801F; line 29): stripe image $28 from DATA_228B5C, then a
// wait for the VBlank -- both done by the hook (Game::WaitForVBlank_CODE_20801F)
// through Game's fiber. Y and the carry are left as the routine leaves them.
void LevelEngine::CODE_20801F() {
    const uint8_t s = R8(0x28);
    const unsigned sum = static_cast<uint8_t>(s << 1) + s;  // ASL / CLC / ADC $36
    WaitForVBlank();
    y = static_cast<uint8_t>(sum);
    c = sum > 0xFF;
}

// CODE_20804D ($20804D; line 57): `JSR CODE_20801F / RTL` -- a wait for the
// VBlank, through Game's fiber (RegisterMachine::WaitForVBlank).
void LevelEngine::CODE_20804D() { WaitForVBlank(); }

// CODE_209701 ($20973C; line 2770): A's bits rotated two left into $0C
// (through the carry that comes in), X / 8 into $0D; $0E = ($0C & 3) | 8,
// $0F = ($0C & $C0) | $0D.
void LevelEngine::CODE_209701() {
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Sta(0x0C);
    Txa();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0D);
    Lda(0x0C);
    And(0x03);
    Ora(0x08);
    Sta(0x0E);
    Lda(0x0C);
    And(0xC0);
    OraM(0x0D);
    Sta(0x0F);
}

// CODE_209D1F ($209D5A; line 3290): a new column (or, in a vertical level,
// row) built for the VBlank when the scroll crosses 8 pixels.
void LevelEngine::CODE_209D1F() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_209D28;
    CODE_209D63();
    return;
CODE_209D28:
    Ldx(0x25);
    Lda(0x0210);
    And(0xF8);
    CmpM(0x26 + x);
    if (Z()) goto CODE_209D5A;
    Tay();
    Lda(0x0612);
    if (!Z()) goto CODE_209D4C;
    Lda(0x0210);
    And(0x07);
    Cpx(0x00);
    if (!Z()) goto CODE_209D48;
    Cmp(0x02);
    if (C()) goto CODE_209D4C;
    goto CODE_209D5A;
CODE_209D48:
    Cmp(0x05);
    if (C()) goto CODE_209D5A;
CODE_209D4C:
    Sty(0x26 + x);
    Lda(0x25);
    Eor(0x01);
    Tax();
    LdaImm(0xFF);
    Sta(0x26 + x);
    CODE_209D7A();
CODE_209D5A:
    Lda(0x0707);
    if (Z()) return;
    CODE_209E42();
}

// CODE_209D63 ($209D9E; line 3331): a vertical level's row, when $0216
// crosses 8 pixels.
void LevelEngine::CODE_209D63() {
    Lda(0x0216);
    And(0xF8);
    CmpM(0x26);
    if (Z()) return;
    Lda(0x0216);
    And(0xF8);
    Sta(0x26);
    CODE_209E43();
    CODE_209E73();
}

// CODE_209D7A ($209DB5; line 3344): one 8-pixel column of the layout at
// $7E2000 -- 27 Map16 tiles, two 8x8 tiles each -- into $0382, with its VRAM
// address in $0380/$0381.
void LevelEngine::CODE_209D7A() {
    LdaImm(0xFF);
    Sta(0x7F2000);
    Ldx(0x25);
    Lda(0x26 + x);
    And(0x08);
    Lsr();
    Lsr();
    Lsr();
    Sta(0xC2);
    Lda(0x0210);
    And(0x0F);
    Cpx(0x00);
    if (!Z()) goto CODE_209D9A;
    Cmp(0x04);
    if (C()) goto CODE_209D9E;
    goto CODE_209DA3;
CODE_209D9A:
    Cmp(0x0C);
    if (C()) goto CODE_209DA3;
CODE_209D9E:
    LdaImm(0x01);
    Sta(0x0707);
CODE_209DA3:
    Ldy(Ram::Global_TilesetFromHeader);
    Lda(kCODE_21CE80 + y);
    Sta(0x08);
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tay();
    Lda(kCODE_21CE5A + y);
    Sta(0x06);
    Ldx(kCODE_21CE5A + 1 + y);
    Stx(0x07);
    Ldx(0x25);
    Lda(0x23 + x);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0x0F);
    Rep(0x20);
    Lda(kDATA_218200 + y);
    Sta(0x0D);
    LdaImm(0x001A);
    Sta(0x00);
    Lda(0x23 + x);
    And(0x000F);
    Sta(0x09);
    Rep(0x10);
    LdxImm(0x0000);
CODE_209DE0:
    Ldy(0x09);
    LdaLongY(0x0D);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Lda(0xC2);
    And(0x00FF);
    if (Z()) goto CODE_209DF6;
    Iny();
    Iny();
    Iny();
    Iny();
CODE_209DF6:
    Phy();
    Lda(0x09);
    Clc();
    Adc(0x2000);
    Tay();
    LdaLongY(0x0D);
    And(0x00FF);
    if (Z()) goto CODE_209E0B;
    Pla();
    Clc();
    Adc(0x0800);
    Pha();
CODE_209E0B:
    Ply();
    LdaLongY(0x06);
    Sta(0x0382 + x);
    Iny();
    Iny();
    LdaLongY(0x06);
    Sta(0x0384 + x);
    Lda(0x09);
    Clc();
    Adc(0x0010);
    Sta(0x09);
    Inx();
    Inx();
    Inx();
    Inx();
    DecM(0x00);
    if (!N()) goto CODE_209DE0;
    Sep(0x30);
    Ldx(0x25);
    Lda(0x23 + x);
    And(0x0F);
    Asl();
    OraM(0xC2);
    Sta(0x0381);
    Lda(0x23 + x);
    And(0x10);
    if (Z()) goto CODE_209E3E;
    LdaImm(0x04);
CODE_209E3E:
    Sta(0x0380);
}

// CODE_209E42 ($209E7D; line 3459): RTS.
void LevelEngine::CODE_209E42() {}

// CODE_209E43 ($209E7E; line 3462): a vertical level's row's VRAM address
// into $0380/$0381.
void LevelEngine::CODE_209E43() {
    Rep(0x20);
    Ldx(0x25);
    Lda(0x23 + x);
    And(0x00F0);
    Asl();
    Asl();
    Xba();
    Sta(0x0380);
    Sep(0x20);
    Lda(0x23 + x);
    And(0x01);
    if (Z()) goto CODE_209E62;
    Lda(0x0380);
    Eor(0x08);
    Sta(0x0380);
CODE_209E62:
    Lda(0x0216);
    And(0x08);
    if (Z()) return;
    Lda(0x0381);
    Clc();
    Adc(0x20);
    Sta(0x0381);
}

// CODE_209E73 ($209EAE; line 3489): a vertical level's row -- 16 Map16
// tiles, two 8x8 tiles each -- into $0382.
void LevelEngine::CODE_209E73() {
    Ldx(0x25);
    Lda(0x23 + x);
    And(0x0F);
    Tay();
    Lda(kDATA_21823C + y);
    Sta(0x2E);
    Lda(kDATA_21824C + y);
    Sta(0x2F);
    Rep(0x20);
    Lda(0x23 + x);
    And(0x000F);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(0x2E);
    Sta(0x2E);
    Sep(0x20);
    Lda(0x23 + x);
    And(0xF0);
    Sta(0x06);
    Stz(0x07);
    Stz(0x08);
    Stz(0x09);
    Rep(0x30);
CODE_209EA4:
    Ldy(0x06);
    LdaLongY(0x2E);
    Sta(0x0A);
    IncM(0x06);
    Sep(0x30);
    CODE_209EFC();
    Rep(0x30);
    Tya();
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Ldx(0x08);
    Lda(0x0216);
    And(0x0008);
    if (Z()) goto CODE_209EC8;
    Iny();
    Iny();
CODE_209EC8:
    Phy();
    Lda(0x06);
    Dea();
    Clc();
    Adc(0x2000);
    Tay();
    LdaLongY(0x2E);
    And(0x00FF);
    if (Z()) goto CODE_209EDE;
    Pla();
    Clc();
    Adc(0x0800);
    Pha();
CODE_209EDE:
    Ply();
    LdaLongY(0x0C);
    Sta(0x0382 + x);
    Iny();
    Iny();
    Iny();
    Iny();
    LdaLongY(0x0C);
    Sta(0x0384 + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Stx(0x08);
    Cpx(0x0040);
    if (!C()) goto CODE_209EA4;
    Sep(0x30);
}

// CODE_209EFC ($209F37; line 3577): the tileset's Map16 tiles into
// $0C-$0E, then LDY $0A.
void LevelEngine::CODE_209EFC() {
    Ldy(Ram::Global_TilesetFromHeader);
    Lda(kCODE_21CE80 + y);
    Sta(0x0E);
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kCODE_21CE5A + x);
    Sta(0x0C);
    Lda(kCODE_21CE5A + 1 + x);
    Sta(0x0D);
    Ldy(0x0A);
}

// CODE_2AF800 ($2AF800; line 99803): the map's window setup (the "WORLD n"
// box's rectangle, and world 8's darkness): masks, layers, the box's size,
// then HDMA channels 6/7 onto the window registers. DB = $2A inside.
void LevelEngine::CODE_2AF800() {
    Phb();
    Phk(0x2A);
    Plb();
    Stz(Ram::Global_ObjectAndColorWindowSettingsMirror);
    LdxImm(0x03);
    LdyImm(0x22);
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2AF818;
    LdyImm(0x23);
    LdxImm(0x03);
    LdaImm(0x33);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
CODE_2AF818:
    Sty(Ram::Global_BG1And2WindowMaskSettingsMirror);
    Stx(Ram::Global_BG3And4WindowMaskSettingsMirror);
    LdaImm(0x1C);
    Sta(0x0281);
    Stz(0x0282);
    Stz(0x0283);
    Stz(0x0285);
    LdaImm(0x3C);
    Sta(0x0287);
    Stz(0x0288);
    LdaImm(0x17);
    Sta(Ram::Global_MainScreenLayersMirror);
    Sta(Ram::Global_MainScreenWindowMaskMirror);
    Stz(Ram::Global_SubScreenLayersMirror);
    Stz(Ram::Global_SubScreenWindowMaskMirror);
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) {
        // CODE_2AF856: BRL CODE_2AFA19.
        CODE_2AFA19();
        return;
    }
    DecM(Ram::Global_MainScreenLayersMirror);
    DecM(Ram::Global_MainScreenWindowMaskMirror);
    IncM(Ram::Global_SubScreenLayersMirror);
    IncM(Ram::Global_SubScreenWindowMaskMirror);
    CODE_2AFA1F();
}

// CODE_2AF867 ($2AF867; line 99857): one frame of the "WORLD n" box's
// window: a rectangle $0281 rows tall and $0287 wide around ($80, $60) into
// $7F9200. DB = $2A.
void LevelEngine::CODE_2AF867() {
    Phb();
    Phk(0x2A);
    Plb();
    LdaImm(0x02);
    Sta(0x92);
    Rep(0x30);
    Stz(0x04);
    Stz(0x0283);
    LdaImm(0x0060);
    Sta(0x0E);
    Sec();
    SbcM(0x0281);
    Sta(0x0289);
    Clc();
    AdcM(0x0281);
    Clc();
    AdcM(0x0281);
    Sta(0x028B);
    LdaImm(0x0080);
    Sta(0x028D);
    CODE_2AF892();
}

// CODE_2AF892 ($2AF892; line 99878): a row of the box's window per pass
// ($0283 = 0..$E0), then the box shrinking when $0285 is set; once it is
// gone, the window turned off (or, in world 8, left to the darkness).
// 16-bit A/X/Y on entry.
void LevelEngine::CODE_2AF892() {
CODE_2AF892:
    LdaImm(0x0100);
    Sta(0x00);
    Sta(0x02);
    Lda(0x0289);
    if (!N()) goto CODE_2AF8AD;
    Lda(0x0283);
    CmpM(0x0289);
    if (C()) goto CODE_2AF8CD;
    CmpM(0x028B);
    if (C()) goto CODE_2AF8CD;
    goto CODE_2AF8BA;
CODE_2AF8AD:
    Lda(0x0283);
    CmpM(0x0289);
    if (!C()) goto CODE_2AF8CD;
    CmpM(0x028B);
    if (C()) goto CODE_2AF8CD;
CODE_2AF8BA:
    Lda(0x0287);
    Clc();
    AdcM(0x028D);
    Dea();
    Sta(0x02);
    Lda(0x028D);
    Sec();
    SbcM(0x0287);
    Sta(0x00);
CODE_2AF8CD:
    Lda(0x0283);
    Dea();
    Asl();
    Cmp(0x01C0);
    if (C()) goto CODE_2AF91D;
    Tax();
    Lda(0x00);
    Tay();
    if (N()) goto CODE_2AF8EC;
    And(0xFF00);
    if (Z()) goto CODE_2AF8EF;
    Cmp(0x0100);
    if (!Z()) goto CODE_2AF8EC;
    LdyImm(0x00FF);
    goto CODE_2AF8EF;
CODE_2AF8EC:
    LdyImm(0x0000);
CODE_2AF8EF:
    Tya();
    And(0x00FF);
    Sta(0x06);
    Lda(0x02);
    Tay();
    And(0xFF00);
    if (Z()) goto CODE_2AF908;
    LdyImm(0x0000);
    Cmp(0x0100);
    if (!C()) goto CODE_2AF908;
    LdyImm(0x00FF);
CODE_2AF908:
    Tya();
    And(0x00FF);
    Xba();
    OraM(0x06);
    Sta(0x06);
    Cmp(0xFFFF);
    if (!Z()) goto CODE_2AF919;
    LdaImm(0x00FF);
CODE_2AF919:
    Sta(kWindowHDMATable2 + x);
CODE_2AF91D:
    IncM(0x0283);
    Lda(0x0283);
    Cmp(0x00E1);
    if (!C()) goto CODE_2AF892;  // BRL CODE_2AF892
    // CODE_2AF92B
    Sep(0x30);
    Lda(0x0285);
    if (Z()) goto CODE_2AF989;
    LdaImm(0xF8);
    Clc();
    AdcM(0x0287);
    Sta(0x0287);
    if (!N()) goto CODE_2AF940;
    Stz(0x0287);
CODE_2AF940:
    LdaImm(0xF8);
    Clc();
    AdcM(0x0281);
    Sta(0x0281);
    if (!N()) goto CODE_2AF94E;
    Stz(0x0281);
CODE_2AF94E:
    Lda(0x0287);
    OraM(0x0281);
    if (!Z()) goto CODE_2AF989;
    IncM(0x0728);
    Stz(0x0285);
    Stz(0x0291);
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (!Z()) goto CODE_2AF97F;
    LdaImm(0x13);
    Sta(Ram::Global_MainScreenLayersMirror);
    Stz(Ram::Global_MainScreenWindowMaskMirror);
    Lda(Ram::Global_HDMAEnableMirror);
    And(0xBF);
    Sta(Ram::Global_HDMAEnableMirror);
    Stz(Ram::Global_BG1And2WindowMaskSettingsMirror);
    Stz(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Stz(Ram::Global_ObjectAndColorWindowSettingsMirror);
    goto CODE_2AF9A2;
CODE_2AF97F:
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2AF989;
    LdaImm(0x32);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
CODE_2AF989:
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2AF992;
    LdaImm(0x16);
    goto CODE_2AF994;
CODE_2AF992:
    LdaImm(0x17);
CODE_2AF994:
    Sta(Ram::Global_MainScreenLayersMirror);
    Sta(Ram::Global_MainScreenWindowMaskMirror);
    Lda(Ram::Global_HDMAEnableMirror);
    Ora(0x40);
    Sta(Ram::Global_HDMAEnableMirror);
CODE_2AF9A2:
    Plb();
}

// CODE_2AF9A9 ($2AF9A9; line 100021): the circle iris's setup for mode
// $0291 (1-4): the window masks, the starting radius, the centre (the
// player on the map for modes 1 and 4, else the screen's). DB = $2A inside.
void LevelEngine::CODE_2AF9A9() {
    Phb();
    Phk(0x2A);
    Plb();
    LdaImm(0x30);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
    LdyImm(0x23);
    Ldx(0x0291);
    Cpx(0x03);
    if (Z()) goto CODE_2AF9C1;
    LdaImm(0x33);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
    LdyImm(0x33);
CODE_2AF9C1:
    Sty(Ram::Global_BG1And2WindowMaskSettingsMirror);
    LdaImm(0x03);
    Sta(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Ldx(0x0291);
    Lda(kDATA_2AF9A4 - 1 + x);
    Sta(0x0281);
    Stz(0x0282);
    Stz(0x0287);
    Stz(0x0288);
    Stz(0x0283);
    Stz(0x0285);
    Stz(0x028B);
    LdaImm(0x80);
    Sta(0x0294);
    LdaImm(0x80);
    Sta(0x0295);
    Stz(0x0296);
    Cpx(0x01);
    if (Z()) goto CODE_2AF9FA;
    Cpx(0x04);
    if (!C()) {
        CODE_2AFA19();
        return;
    }
CODE_2AF9FA:
    LdaImm(0x03);
    Sta(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0294);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(0x0295);
    Lda(0x45 + x);
    Adc(0x00);
    Sta(0x0296);
    CODE_2AFA19();
}

// CODE_2AFA19 ($2AFA19; line 100071): no sub screen, then CODE_2AFA1F.
void LevelEngine::CODE_2AFA19() {
    Stz(Ram::Global_SubScreenWindowMaskMirror);
    Stz(Ram::Global_SubScreenLayersMirror);
    CODE_2AFA1F();
}

// CODE_2AFA1F ($2AFA1F; line 100074): no colour math, HDMA channels 7 and 6
// onto the window position registers, indirect from DATA_2AF859/DATA_2AF860
// (the two window tables in bank $7F); PLB / RTL.
void LevelEngine::CODE_2AFA1F() {
    Stz(Ram::Global_ColorMathInitialSettingsMirror);
    Stz(Ram::Global_ColorMathSelectAndEnableMirror);
    LdaImm(0x41);
    Sta(Hdma::Parameters(7));
    LdaImm(0x26);  // #!REGISTER_Window1LeftPositionDesignation
    Sta(Hdma::Destination(7));
    LdaImm(0x59);  // #DATA_2AF859
    Sta(Hdma::SourceLo(7));
    LdaImm(0xF8);
    Sta(Hdma::SourceHi(7));
    LdaImm(0x2A);
    Sta(Hdma::SourceBank(7));
    LdaImm(0x7F);  // #!RAM_SMB3_Global_WindowHDMATable1>>16
    Sta(Hdma::IndirectSourceBank(7));
    LdaImm(0x41);
    Sta(Hdma::Parameters(6));
    LdaImm(0x26);
    Sta(Hdma::Destination(6));
    LdaImm(0x60);  // #DATA_2AF860
    Sta(Hdma::SourceLo(6));
    LdaImm(0xF8);
    Sta(Hdma::SourceHi(6));
    LdaImm(0x2A);
    Sta(Hdma::SourceBank(6));
    LdaImm(0x7F);  // #!RAM_SMB3_Global_WindowHDMATable2>>16
    Sta(Hdma::IndirectSourceBank(6));
    Plb();
}

// CODE_2AFA63 ($2AFA63; line 100108): one step of the iris: the window
// table ($7F9000, or $7F9200 on odd steps) for radius $0281 around
// ($0295/$0296, $0294). DB = $2A, and D = $0200 from the TCD below to the
// PLD in CODE_2AFC71: `.b $02AB` is $02AB.
void LevelEngine::CODE_2AFA63() {
    Phb();
    Phk(0x2A);
    Plb();
    Push16(0x0000);  // PHD (D = 0)
    LdaImm(0x22);
    Sta(Ram::Global_ColorMathInitialSettingsMirror);
    Rep(0x30);
    LdaImm(0x0200);  // #!RAM_SMB3_Global_BG1And2WindowMaskSettingsMirror
    SetNZ16(A16());  // TCD: D = $0200
    LdaImm(0x9000);  // #!RAM_SMB3_Global_WindowHDMATable1
    Sta(0x02AB);
    LdaImm(0x007F);  // >>16
    And(0x00FF);
    Tsb(0x02AD);
    Lda(0x028B);
    And(0x0001);
    if (Z()) goto CODE_2AFA93;
    LdaImm(0x9200);  // #!RAM_SMB3_Global_WindowHDMATable2
    Sta(0x02AB);
    LdaImm(0x007F);
    And(0x00FF);
    Tsb(0x02AD);
CODE_2AFA93:
    Stz(0x029D);
    Stz(0x02A7);
    Stz(0x0283);
    Stz(0x0297);
    Lda(0x0281);
    And(0x00FF);
    Asl();
    Tax();
    Lda(kCircleHDMAData_DATA_00973E + x);
    Sta(0x02A9);
    Lda(0x0294);
    And(0x00FF);
    Sta(0x0289);
    Lda(0x0296);
    And(0x00FF);
    Xba();
    Sta(0x0299);
    Lda(0x0295);
    And(0x00FF);
    OraM(0x0299);
    Sta(0x028D);
    Lda(0x0291);
    And(0x00FF);
    Cmp(0x0002);
    if (Z()) {
        CODE_2AFAD1();
        return;
    }
    Lda(0x028D);
    Sec();
    SbcM(0x0210);
    Sta(0x028D);
    CODE_2AFAD1();
}

// CODE_2AFAD1 ($2AFAD1; line 100161): a row pair of the window table per
// pass (the circle's half-width from the quarter-circle table times the
// radius, through the multiplier), outward from the centre until both rows
// are off the table; then the radius steps by mode. D = $0200.
void LevelEngine::CODE_2AFAD1() {
CODE_2AFAD1:
    LdaImm(0x0100);
    Sta(0x0299);
    Sta(0x029B);
    Lda(0x0283);
    Ina();
    CmpM(0x0281);
    if (C()) goto CODE_2AFB15;
    Lda(0x0297);
    Clc();
    AdcM(0x02A9);
    Sta(0x0297);
    Xba();
    And(0x00FF);
    Lsr();
    Sep(0x30);
    Tax();
    Lda(kCircleHDMAData_DATA_0096BD + x);
    Sta(Reg::Multiplicand);
    Lda(0x0281);
    Sta(Reg::Multiplier);
    // NOP #4
    Lda(Reg::ProductOrRemainderHi);
    Sta(0x02A1);
    Stz(0x02A2);
    Rep(0x30);
    Lda(0x02A1);
    Clc();
    AdcM(0x028D);
    Sta(0x029B);
    Lda(0x028D);
    Sec();
    SbcM(0x02A1);
    Sta(0x0299);
CODE_2AFB15:
    Lda(0x0289);
    Sec();
    SbcM(0x0283);
    Dea();
    Asl();
    Sta(0x029D);
    Tax();
    Lda(0x0299);
    Tay();
    if (N()) goto CODE_2AFB33;
    And(0xFF00);
    if (Z()) goto CODE_2AFB36;
    Cmp(0x0100);
    if (!Z()) goto CODE_2AFB33;
    LdyImm(0x00FF);
    goto CODE_2AFB36;
CODE_2AFB33:
    LdyImm(0x0000);
CODE_2AFB36:
    Tya();
    And(0x00FF);
    Sta(0x029F);
    Lda(0x029B);
    Tay();
    And(0xFF00);
    if (Z()) goto CODE_2AFB47;
    LdyImm(0x00FF);
CODE_2AFB47:
    Tya();
    And(0x00FF);
    Xba();
    OraM(0x029F);
    Sta(0x029F);
    Cpx(0x01C0);
    if (C()) goto CODE_2AFB60;
    Cmp(0xFFFF);
    if (!Z()) goto CODE_2AFB5D;
    LdaImm(0x00FF);
CODE_2AFB5D:
    Txy();
    Sta(Pointer24(bus_, 0x02AB) + y);  // STA.b [$02AB],y
CODE_2AFB60:
    Lda(0x0289);
    Clc();
    AdcM(0x0283);
    Dea();
    Asl();
    Sta(0x02A7);
    Cmp(0x01C0);
    if (C()) goto CODE_2AFB7C;
    Tax();
    Lda(0x029F);
    Cmp(0xFFFF);
    if (!Z()) goto CODE_2AFB79;
    LdaImm(0x00FF);
CODE_2AFB79:
    Txy();
    Sta(Pointer24(bus_, 0x02AB) + y);  // STA.b [$02AB],y
CODE_2AFB7C:
    IncM(0x0283);
    Lda(0x029D);
    Cmp(0x01C0);
    if (!C()) goto CODE_2AFAD1;  // CODE_2AFB8C: BRL CODE_2AFAD1
    Lda(0x02A7);
    Cmp(0x01C0);
    if (C()) goto CODE_2AFB8F;
    goto CODE_2AFAD1;
CODE_2AFB8F:
    Sep(0x30);
    Lda(0x0291);
    Dea();
    if (Z()) goto CODE_2AFC04;
    Cmp(0x03);
    if (Z()) goto CODE_2AFC04;
    Cmp(0x04);
    if (Z()) goto CODE_2AFC14;
    Lda(0x0281);
    Clc();
    Adc(0x08);
    Sta(0x0281);
    if (C()) goto CODE_2AFBAA;
    CODE_2AFC28();
    return;
CODE_2AFBAA:
    // Fully open: the iris off, the layers back.
    LdaImm(0x38);
    Sta(0x1050);
    Stz(0x0285);
    Stz(0x0291);
    Stz(Ram::Global_HDMAEnableMirror);
    Stz(Ram::Global_BG1And2WindowMaskSettingsMirror);
    Stz(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Stz(Ram::Global_ObjectAndColorWindowSettingsMirror);
    LdaImm(0x02);
    Sta(Ram::Global_ColorMathInitialSettingsMirror);
    LdaImm(0x11);
    Ldx(Ram::Level_Layer3BGFromHeader);
    Cpx(0x01);
    if (Z()) goto CODE_2AFBEF;
    Cpx(0x05);
    if (Z()) goto CODE_2AFBEF;
    Cpx(0x06);
    if (Z()) goto CODE_2AFBEF;
    Cpx(0x09);
    if (Z()) goto CODE_2AFBF3;
    Cpx(0x0A);
    if (Z()) goto CODE_2AFBF3;
    Cpx(0x0B);
    if (Z()) goto CODE_2AFBF3;
    Cpx(0x0C);
    if (Z()) goto CODE_2AFBF3;
    Cpx(0x0F);
    if (Z()) goto CODE_2AFBF3;
    Cpx(0x03);
    if (Z()) goto CODE_2AFBFC;
    Cpx(0x04);
    if (Z()) goto CODE_2AFBFC;
    goto CODE_2AFBF1;
CODE_2AFBEF:
    Ora(0x02);
CODE_2AFBF1:
    Ora(0x04);
CODE_2AFBF3:
    Sta(Ram::Global_MainScreenLayersMirror);
    Stz(Ram::Global_MainScreenWindowMaskMirror);
    Stz(Ram::Level_PauseMenuStatus);
    CODE_2AFC71();
    return;
CODE_2AFBFC:
    LdaImm(0x13);
    Sta(Ram::Global_MainScreenLayersMirror);
    Stz(Ram::Global_MainScreenWindowMaskMirror);
    CODE_2AFC71();
    return;
CODE_2AFC04:
    Lda(0x0281);
    Sec();
    Sbc(0x06);
    Sta(0x0281);
    if (C()) {
        CODE_2AFC28();
        return;
    }
    LdaImm(0xFF);
    Sta(0x1050);
    CODE_2AFC28();
    return;
CODE_2AFC14:
    Lda(0x0281);
    Clc();
    Adc(0x0A);
    Sta(0x0281);
    Cmp(0x20);
    if (!C()) {
        CODE_2AFC28();
        return;
    }
    LdaImm(0x20);
    Sta(0x0281);
    LdaImm(0xFF);
    Sta(0x1050);
    CODE_2AFC28();
}

// CODE_2AFC28 ($2AFC28; line 100354): the layers and window masks while
// the iris runs, and its HDMA channel (7, or 6 on odd steps). D = $0200.
void LevelEngine::CODE_2AFC28() {
    LdxImm(0x17);
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x01);
    if (!Z()) goto CODE_2AFC3B;
    goto CODE_2AFC35;
CODE_2AFC33:
    LdxImm(0x15);
CODE_2AFC35:
    LdyImm(0x13);
    Sty(Ram::Global_SubScreenLayersMirror);
    goto CODE_2AFC5B;
CODE_2AFC3B:
    Cmp(0x02);
    if (Z()) goto CODE_2AFC33;
    Cmp(0x07);
    if (Z()) goto CODE_2AFC35;
    Cmp(0x09);
    if (Z()) goto CODE_2AFC55;
    Cmp(0x0A);
    if (Z()) goto CODE_2AFC55;
    Cmp(0x0B);
    if (Z()) goto CODE_2AFC55;
    Cmp(0x0C);
    if (Z()) goto CODE_2AFC55;
    goto CODE_2AFC5B;
CODE_2AFC55:
    LdxImm(0x11);
    LdyImm(0x06);
    Sty(Ram::Global_SubScreenLayersMirror);
CODE_2AFC5B:
    Stx(Ram::Global_MainScreenLayersMirror);
    Stx(Ram::Global_MainScreenWindowMaskMirror);
    LdyImm(0x17);
    Sty(Ram::Global_SubScreenWindowMaskMirror);
    LdyImm(0x80);
    Lda(0x028B);
    And(0x01);
    if (Z()) goto CODE_2AFC6D;
    LdyImm(0x40);
CODE_2AFC6D:
    Sty(Ram::Global_HDMAEnableMirror);  // STY.b $93 (D = $0200)
    IncM(0x028B);
    CODE_2AFC71();
}

// CODE_2AFC71 ($2AFC71; line 100400): PLD / PLB / RTL.
void LevelEngine::CODE_2AFC71() {
    SetNZ16(Pull16());  // PLD: D = 0
    Plb();
}

// SMB3_UpdateDarknessCircleWindowPos_Main ($2AFCAA; line 100419): world
// 8's darkness -- a circle of light around the player on the map, into
// $7F9000 (rows above it $00FF, i.e. no window). DB = $2A.
void LevelEngine::SMB3_UpdateDarknessCircleWindowPos_Main() {
    Phb();
    Phk(0x2A);
    Plb();
    Rep(0x30);
    LdaImm(0x0001);
    Sta(0x0283);
    Stz(0x04);
    Lda(Ram::Level_Player_CurrentCharacter);
    And(0x00FF);
    Tax();
    Lda(Ram::Overworld_Mario_YPosLo + x);
    And(0x00FF);
    Sta(0x028B);
    Sec();
    Sbc(0x0010);
    Sta(0x0289);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    And(0x00FF);
    Xba();
    Sta(0xD8);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    And(0x00FF);
    OraM(0xD8);
    Clc();
    Adc(0x0008);
    Sec();
    SbcM(0x0210);
    Sta(0x028D);
    CODE_2AFCE7();
}

// CODE_2AFCE7 ($2AFCE7; line 100449): one row $0283 of the darkness table:
// no window outside the circle, else the next pair of half-widths ($04 steps
// by 2 through DATA_2AFC74), written into the row and its mirror below the
// centre. 16-bit A/X/Y.
void LevelEngine::CODE_2AFCE7() {
    LdaImm(0x0100);
    Sta(0x00);
    Sta(0x02);
    Lda(0x04);
    Cmp(0x0034);
    if (C()) goto CODE_2AFCFD;
    Lda(0x0283);
    CmpM(0x0289);
    if (C()) goto CODE_2AFD0D;
CODE_2AFCFD:
    Lda(0x0283);
    Dea();
    Asl();
    Tax();
    LdaImm(0x00FF);
    Sta(kWindowHDMATable1 + x);
    CODE_2AFD75();  // BRL CODE_2AFD75
    return;
CODE_2AFD0D:
    Ldx(0x04);
    Lda(kDATA_2AFC74 + x);
    And(0x00FF);
    Sta(0xD8);
    Lda(kDATA_2AFC74 + 1 + x);
    And(0xFF00);
    Xba();
    Clc();
    AdcM(0x028D);
    And(0x00FF);
    Sta(0x00);
    Lda(0x028D);
    Sec();
    SbcM(0xD8);
    And(0x00FF);
    Sta(0x02);
    Lda(0x04);
    Lsr();
    Sta(0xD8);
    IncM(0x04);
    IncM(0x04);
    Lda(0x0283);
    Dea();
    Asl();
    Tax();
    Lda(0x02);
    And(0x00FF);
    Xba();
    OraM(0x00);
    Sta(kWindowHDMATable1 + x);
    Sta(0xDA);
    Lda(0x028B);
    Clc();
    Adc(0x0020);
    Sec();
    SbcM(0xD8);
    Dea();
    Asl();
    Tax();
    Lda(0xDA);
    Sta(kWindowHDMATable1 + x);
    Lda(0x04);
    Cmp(0x0034);
    if (!C()) {
        CODE_2AFD75();
        return;
    }
    Lda(0x028B);
    Clc();
    Adc(0x0020);
    Sta(0x0283);
    CODE_2AFD75();
}

// CODE_2AFD75 ($2AFD75; line 100517): the next row, until $E1; then the
// layers and HDMA channel 7 on. PLB / RTL.
void LevelEngine::CODE_2AFD75() {
    IncM(0x0283);
    Lda(0x0283);
    Cmp(0x00E1);
    if (C()) goto CODE_2AFD83;
    CODE_2AFCE7();  // BRL CODE_2AFCE7
    return;
CODE_2AFD83:
    Sep(0x30);
    LdaImm(0x13);
    Sta(Ram::Global_MainScreenLayersMirror);
    Sta(Ram::Global_MainScreenWindowMaskMirror);
    LdaImm(0x80);
    Sta(Ram::Global_HDMAEnableMirror);
    Plb();
}

} // namespace Games::SMB3
