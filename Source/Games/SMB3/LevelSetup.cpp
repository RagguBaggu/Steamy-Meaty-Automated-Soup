// The level entry's register-level leaves (M3 Unit 3; see LevelSetup.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every region these routines live in
// sits at its labels' names except the two macro-placed routines
// (SMB3_ResetSpriteOAMRt at $22E0A9, SMB3_DrawLoadingLetters at $27E173)
// and the decompressor ($20A1BE); their tables are at the addresses below.
//
// Direct page: RegisterMachine assumes D = 0. Two routines move it --
// CODE_2AFA63 (the iris step) sets D = $0200 from its TCD to the PLD in
// CODE_2AFC71, and SMB3_ResetSpriteOAMRt sets D = $0800 -- and inside them
// every `.b` operand is written as the full address it reaches (the
// listing already spells most of them out, e.g. `STZ.b $029D`).

#include "Games/SMB3/LevelSetup.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $00 (the shell's): the circle iris's tables, SMB3_CircleHDMAData.
constexpr uint32_t kCircleHDMAData_DATA_0096BD = 0x0096FF;  // a quarter circle's half-widths ($00-$FF)
constexpr uint32_t kCircleHDMAData_DATA_00973E = 0x009780;  // the step through it per radius (16-bit)
// Bank $2A.
constexpr uint32_t kDATA_2AF9A4 = 0x2AF9A4;  // the iris's starting radius per mode (1-4)
constexpr uint32_t kDATA_2AB546 = 0x2AB546;  // the Layer 2 backgrounds' Map16 tile tables (dl)
// Bank $21.
constexpr uint32_t kOverworldLevelYCoordinateAndTilesetTablePtrs = 0x21D87D;
constexpr uint32_t kOverworldLevelXCoordinateLoTablePtrs = 0x21D88F;
constexpr uint32_t kSpriteDataListTablePointers = 0x21D8A1;
constexpr uint32_t kLevelDataListTablePointers = 0x21D8B3;
constexpr uint32_t kOverworldLevelXCoordinateHiTablePtrs = 0x21D86B;
constexpr uint32_t kPostKoopaKidThroneRoomLevelDataPtrs = 0x21D7C2;
constexpr uint32_t kPostKoopaKidThroneRoomSpriteDataPtrs = 0x21D7DA;
constexpr uint32_t kFleeingAirshipSpriteLevelDataPtrs = 0x21D7DD;
constexpr uint32_t kFleeingAirshipSpriteSpriteDataPtrs = 0x21D7F5;
constexpr uint32_t kMiniGameIntroLevelDataPtrs = 0x21963A;
constexpr uint32_t kBlueToadHouseSpriteLevelDataPtrs = 0x21D80D;
constexpr uint32_t kDATA_21D825 = 0x21D825;  // the blue Toad house's sprite data per world
constexpr uint32_t kCoinShipSpriteLevelDataPtrs = 0x21D835;
constexpr uint32_t kCoinShipSpriteSpriteDataPtrs = 0x21D84D;
constexpr uint32_t kDATA_21D865 = 0x21D865;  // the white-mushroom house's level data (dl)
constexpr uint32_t kDATA_21D868 = 0x21D868;  // and its sprite data
constexpr uint32_t kDATA_21CA50 = 0x21CA50;  // the Layer 3 water's surface tiles
constexpr uint32_t kDATA_21CBA2 = 0x21CBA2;  // the airship clouds' run lengths
constexpr uint32_t kDATA_21CBB5 = 0x21CBB5;  // their tilemap offsets
constexpr uint32_t kDATA_21CA64 = 0x21CA64;  // their tiles
constexpr uint32_t kDATA_21CDB9 = 0x21CDB9;  // the cave pillars' column offsets
constexpr uint32_t kDATA_21CC11 = 0x21CC11;  // a wide pillar's tiles
constexpr uint32_t kDATA_21CD31 = 0x21CD31;  // a narrow pillar's tiles
constexpr uint32_t kDATA_21CDC3 = 0x21CDC3;  // the brown water's tiles
constexpr uint32_t kDATA_21CC0B = 0x21CC0B;  // 5-3's clouds: which tile block per column (bit mask)
constexpr uint32_t kDATA_21CBDB = 0x21CBDB;  // 5-3's clouds: the tile blocks
constexpr uint32_t kDATA_21CE95 = 0x21CE95;  // CODE_2AB48E's column step
constexpr uint32_t kDATA_21CE97 = 0x21CE97;  // and the phase that moves it a screen on
constexpr uint32_t kDATA_219737 = 0x219737;  // the spade host's X per tile
constexpr uint32_t kDATA_21972C = 0x21972C;  // and Y
constexpr uint32_t kDATA_219742 = 0x219742;  // the host's other poses (X, then Y)
constexpr uint32_t kDATA_21974C = 0x21974C;
constexpr uint32_t kDATA_219756 = 0x219756;
constexpr uint32_t kDATA_219761 = 0x219761;
constexpr uint32_t kDATA_21976C = 0x21976C;
constexpr uint32_t kDATA_219774 = 0x219774;
constexpr uint32_t kDATA_21977E = 0x21977E;  // the card-game prize's tile
constexpr uint32_t kDATA_21977C = 0x21977C;  // and its two halves' properties
// Bank $27: SMB3_DrawLoadingLetters' tables.
constexpr uint32_t kVariableLoadingLetterXDisp = 0x27E1DF;  // MARIO / LUIGI / BATTLE
constexpr uint32_t kVariableLoadingLetterTiles = 0x27E1E8;
constexpr uint32_t kLoadingLetterStartXDisp = 0x27E1F1;
constexpr uint32_t kLoadingLetterStartTiles = 0x27E1F4;
// Bank $29 / $23: SMB3_ExecutePtr_Absolute tables.
constexpr uint32_t kDATA_29C073 = 0x29C073;  // CODE_29C06F's, by the map sprite entered
constexpr uint32_t kDATA_239345 = 0x239356;  // CODE_23934F's, by $1034 (named DATA_239345)

// RAM the routines address by value.
constexpr uint32_t kDecompressionBuffer = Ram::Global_DecompressionBuffer;  // $7FA500
constexpr uint32_t kLayer3Buffer = 0x7F2000;  // CODE_22E338's tilemap / the $7F2000 column upload

// The level-data addresses CODE_22E134 picks a water line by (the ROM's
// immediates; the listing names them SMB3_LevelData_*).
constexpr uint16_t kLevel_3_1_Main = 0x9789;           // bank $25
constexpr uint16_t kLevel_3_5_Main = 0x94C8;
constexpr uint16_t kLevel_5_2_Sub = 0x9904;
constexpr uint16_t kLevel_7_4_Sub = 0x922A;
constexpr uint16_t kLevel_4_2_Main = 0xBB3A;
constexpr uint16_t kLevel_4_4_Main = 0xBCFA;
constexpr uint16_t kLevel_4_1_Sub = 0xC2A0;
constexpr uint16_t kLevel_W3Fortress1_Sub = 0x90B5;    // bank $26
constexpr uint16_t kLevel_W3Fortress2_Main = 0x8EE9;
constexpr uint16_t kLevel_W3Fortress2_Sub = 0x8F7C;
constexpr uint16_t kLevel_3_2_Main = 0xEAA8;           // bank $24
constexpr uint16_t kLevel_3_9_Main = 0x9562;
constexpr uint16_t kLevel_3_3_Main = 0xA222;
constexpr uint16_t kLevel_3_8_Main = 0xCBCA;

// The compressed Layer 3/Layer 2 tilemaps (bank $3C), for the decompressor.
constexpr uint32_t kLayer3CloudsBG = 0x3CEA00;
constexpr uint32_t kLayer3VariableWater = 0x3CED00;
constexpr uint32_t kLayer3PillarsBG = 0x3CEF00;
constexpr uint32_t kLayer3ThinCloudsBG = 0x3CE100;
constexpr uint32_t kLayer2CloudsBG = 0x3CD800;
constexpr uint32_t kLayer3BowsersCastlePillarsBG = 0x3CE600;
// SMB3_Bank47Graphics_Sprite_LoadingLetters.
constexpr uint32_t kLoadingLettersGraphics = 0x37F000;

// OAM tiles and properties the routines write as immediates.
constexpr uint8_t kLoadingLetterYDisp = 0x60;
constexpr uint8_t kLoadingLetterProp = 0x22;
constexpr uint8_t kSpadeHostFirstTile = 0x94;   // CODE_239373
constexpr uint8_t kSpadeHostProp = 0x2A;
constexpr uint8_t kSpadeHostPose1FirstTile = 0x99;  // CODE_2393BC
constexpr uint8_t kSpadeHostPose3FirstTile = 0xAF;  // CODE_2393E6
constexpr uint8_t kSpadeHostPose1ExtraTile = 0x3F;  // CODE_239362's A into CODE_239410

// A 24-bit pointer in RAM at `at` (a `[dp]` operand whose direct page is
// not 0).
uint32_t Pointer24(Soup::Bus& bus, uint32_t at) {
    return bus.Read8(at) | (bus.Read8(at + 1) << 8) | (bus.Read8(at + 2) << 16);
}

} // namespace

bool LevelSetup::Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY) {
    mflag = xflag = true;
    a = entryA;
    x = entryX;
    y = entryY;
    db = 0x21;
    switch (address) {
        case 0x2AF9A9: CODE_2AF9A9(); return true;
        case 0x2AFA63: CODE_2AFA63(); return true;
        case 0x2A82EA: CODE_2A82EA(); return true;
        case 0x29BF84: CODE_29BF84(); return true;
        case 0x22E134: CODE_22E134(); return true;
        case 0x22E2E4: CODE_22E2E4(); return true;
        case 0x22E338: CODE_22E338(); return true;
        case 0x22E3E5: CODE_22E3E5(); return true;
        case 0x22E483: CODE_22E483(); return true;
        case 0x22E499: CODE_22E499(); return true;
        case 0x22E4B1: CODE_22E4B1(); return true;
        case 0x22E4D1: CODE_22E4D1(); return true;
        case 0x22E4F5: CODE_22E4F5(); return true;
        case 0x22E518: CODE_22E518(); return true;
        case 0x22E5AC: CODE_22E5AC(); return true;
        case 0x22E64D: CODE_22E64D(); return true;
        case 0x2AB48E: CODE_2AB48E(); return true;
        case 0x239344: CODE_239344(); return true;
        case 0x2A841C: CODE_2A841C(); return true;
        // Added by M8: the roll call's `REP #$20 / JSL CODE_22E1C5`.
        case 0x22E1C5: Rep(0x20); CODE_22E1C5(); return true;
        default: return false;
    }
}

// --- the decompressor (bank $20) ------------------------------------------------

// SMB3_GraphicsDecompressionRoutines_Main ($20A1BE; line 110185): the data
// at A/X/Y (lo/hi/bank) into the decompression buffer $7FA500.
void LevelSetup::SMB3_GraphicsDecompressionRoutines_Main() {
    Sta(0x08);
    Stx(0x09);
    Sty(0x0A);
    Stz(0x00);
    LdaImm(0xA5);  // #!RAM_SMB3_Global_DecompressionBuffer>>8
    Sta(0x01);
    LdaImm(0x7F);  // >>16
    Sta(0x02);
    SMB3_GraphicsDecompressionRoutines_CODE_20A1CF();
}

// CODE_20A1CF ($20A20A; line 110230).
void LevelSetup::SMB3_GraphicsDecompressionRoutines_CODE_20A1CF() {
    Rep(0x10);
    LdyImm(0x0000);
    SMB3_GraphicsDecompressionRoutines_CODE_20A1D4();
}

// CODE_20A1D4 ($20A20F; line 110233): one command per pass until $FF.
// 000 literal, 001 repeat a byte, 010 alternate two bytes, 011 an
// increasing run, 1xx copy from a big-endian offset into the output.
void LevelSetup::SMB3_GraphicsDecompressionRoutines_CODE_20A1D4() {
CODE_20A1D4:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Cmp(0xFF);
    if (!Z()) goto CODE_20A1DE;
    Sep(0x10);
    return;
CODE_20A1DE:
    Sta(0x05);
    And(0xE0);
    Cmp(0xE0);
    if (Z()) goto CODE_20A1F0;
    Pha();
    Lda(0x05);
    Rep(0x20);
    And(0x001F);
    goto CODE_20A202;
CODE_20A1F0:
    Lda(0x05);
    Asl();
    Asl();
    Asl();
    And(0xE0);
    Pha();
    Lda(0x05);
    And(0x03);
    Xba();
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Rep(0x20);
CODE_20A202:
    Ina();
    Sta(0x03);
    Sep(0x20);
    Pla();
    if (Z()) goto CODE_20A220;
    if (N()) goto CODE_20A252;
    Asl();
    if (!N()) goto CODE_20A22F;
    Asl();
    if (!N()) goto CODE_20A23C;
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Ldx(0x03);
CODE_20A217:
    StaLongY(0x00);
    Ina();
    Iny();
    Dex();
    if (!Z()) goto CODE_20A217;
    goto CODE_20A1D4;
CODE_20A220:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    StaLongY(0x00);
    Iny();
    Ldx(0x03);
    Dex();
    Stx(0x03);
    if (!Z()) goto CODE_20A220;
    goto CODE_20A1D4;
CODE_20A22F:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Ldx(0x03);
CODE_20A234:
    StaLongY(0x00);
    Iny();
    Dex();
    if (!Z()) goto CODE_20A234;
    goto CODE_20A1D4;
CODE_20A23C:
    SMB3_GraphicsDecompressionRoutines_CODE_20A279();
    Ldx(0x03);
CODE_20A241:
    Xba();
    StaLongY(0x00);
    Iny();
    Dex();
    if (Z()) goto CODE_20A1D4;  // CODE_20A24F: JMP CODE_20A1D4
    Xba();
    StaLongY(0x00);
    Iny();
    Dex();
    if (!Z()) goto CODE_20A241;
    goto CODE_20A1D4;
CODE_20A252:
    SMB3_GraphicsDecompressionRoutines_CODE_20A279();
    Tax();
CODE_20A256:
    Phy();
    Txy();
    LdaLongY(0x00);
    Ply();
    StaLongY(0x00);
    Iny();
    Inx();
    Rep(0x20);
    DecM(0x03);
    Sep(0x20);
    if (!Z()) goto CODE_20A256;
    goto CODE_20A1D4;
}

// CODE_20A26A ($20A2A5; line 110338): the next source byte, stepping
// through LoROM (past $xxFFFF to the next bank's $8000).
void LevelSetup::SMB3_GraphicsDecompressionRoutines_CODE_20A26A() {
    LdaLong(0x08);
    Ldx(0x08);
    Inx();
    if (!Z()) goto CODE_20A276;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A276:
    Stx(0x08);
}

// CODE_20A279 ($20A2B4; line 110349): the next two, first byte in B.
void LevelSetup::SMB3_GraphicsDecompressionRoutines_CODE_20A279() {
    LdaLong(0x08);
    Ldx(0x08);
    Inx();
    if (!Z()) goto CODE_20A285;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A285:
    Stx(0x08);
    Xba();
    LdaLong(0x08);
    Inx();
    if (!Z()) goto CODE_20A292;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A292:
    Stx(0x08);
}

// --- bank $22 ---------------------------------------------------------------------

// SMB3_ResetSpriteOAMRt_Main ($22E0A9; line 102696): every OAM entry's X/Y
// to $00/$F0. D = $0800 (SMB3_OAMBuffer) between the TCD and the PLD, so
// `STA.b SMB3_OAMBuffer[n].XDisp,x` is $0800 + 4n + X.
void LevelSetup::SMB3_ResetSpriteOAMRt_Main() {
    Push16(0x0000);  // PHD (D = 0)
    Rep(0x30);
    LdaImm(OAMBuffer::XDisp(0));
    SetNZ16(A16());  // TCD: D = $0800
    LdyImm(0xF000);
    LdxImm(0x0180);
loop:
    Tya();
    for (uint32_t n = 0; n < 0x20; ++n) {
        Sta(OAMBuffer::XDisp(n) + x);  // STA.b SMB3_OAMBuffer[n].XDisp,x
    }
    Txa();
    Sec();
    Sbc(0x0080);
    Tax();
    if (!N()) goto loop;
    Sep(0x30);
    SetNZ16(Pull16());  // PLD: D = 0
}

// CODE_22E134 ($22E134; line 25903): the transparent Layer 3 water. Its
// height is picked by the level being entered, by address (retail's own
// "pretty bad way"); two fortress sublevels skip the whole setup when the
// screen is scrolled past a point.
void LevelSetup::CODE_22E134() {
    Rep(0x20);
    LdyImm(0x00);
    // LDX $1EBD / LDA $1EBB, through the level identity (not in the
    // cartridge: a content pack's level answers as the level it names,
    // RegisterMachine::levelIdentity; unset, these are the two bytes).
    const uint32_t identity = PreviousLevelIdentity();
    LdxImm(static_cast<uint16_t>(identity >> 16));
    LdaImm(static_cast<uint16_t>(identity));
    Cpx(0x25);
    if (!Z()) goto CODE_22E173;
    Cmp(kLevel_3_1_Main);
    if (!Z()) goto CODE_22E149;
    LdyImm(0x04);
CODE_22E149:
    Cmp(kLevel_3_5_Main);
    if (!Z()) goto CODE_22E150;
    LdyImm(0x14);
CODE_22E150:
    Cmp(kLevel_5_2_Sub);
    if (!Z()) goto CODE_22E157;
    LdyImm(0x1C);
CODE_22E157:
    Cmp(kLevel_7_4_Sub);
    if (!Z()) goto CODE_22E15E;
    LdyImm(0x04);
CODE_22E15E:
    Cmp(kLevel_4_2_Main);
    if (!Z()) goto CODE_22E165;
    LdyImm(0x34);
CODE_22E165:
    Cmp(kLevel_4_4_Main);
    if (!Z()) goto CODE_22E16C;
    LdyImm(0x18);
CODE_22E16C:
    Cmp(kLevel_4_1_Sub);
    if (!Z()) goto CODE_22E1C2;
    LdyImm(0x24);
CODE_22E173:
    Cpx(0x26);
    if (!Z()) goto CODE_22E1A2;
    Cmp(kLevel_W3Fortress1_Sub);
    if (!Z()) goto CODE_22E189;
    LdyImm(0x2A);
    Lda(0x0210);
    Cmp(0x0580);
    if (!C()) goto CODE_22E1C2;
    CODE_22E29D();
    return;
CODE_22E189:
    Cmp(kLevel_W3Fortress2_Main);
    if (!Z()) goto CODE_22E190;
    LdyImm(0x0E);
CODE_22E190:
    Cmp(kLevel_W3Fortress2_Sub);
    if (!Z()) goto CODE_22E1C2;
    LdyImm(0x03);
    Lda(0x0210);
    Cmp(0x0380);
    if (!C()) goto CODE_22E1C2;
    CODE_22E29D();
    return;
CODE_22E1A2:
    Cpx(0x24);
    if (!Z()) goto CODE_22E1C2;
    Cmp(kLevel_3_2_Main);
    if (!Z()) goto CODE_22E1AD;
    LdyImm(0x34);
CODE_22E1AD:
    Cmp(kLevel_3_9_Main);
    if (!Z()) goto CODE_22E1B4;
    LdyImm(0x1E);
CODE_22E1B4:
    Cmp(kLevel_3_3_Main);
    if (!Z()) goto CODE_22E1BB;
    LdyImm(0x34);
CODE_22E1BB:
    Cmp(kLevel_3_8_Main);
    if (!Z()) goto CODE_22E1C2;
    LdyImm(0x34);
CODE_22E1C2:
    Sty(0x02C1);
    CODE_22E1C5();
}

// CODE_22E1C5 ($22E1C5; line 25981): CODE_22E134 falls in here, and the
// ending's world roll call JSLs it directly with 16-bit A and $02C1 = $1E
// (split out of CODE_22E134 by M8): the water's Layer 3 tilemap in the
// decompression buffer, to VRAM through CODE_22E262.
void LevelSetup::CODE_22E1C5() {
    Rep(0x10);
    LdxImm(0x0FFE);
    LdaImm(0x31FF);
CODE_22E1CD:
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x1000 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E1CD;
    Lda(0x02C1);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tax();
    Cpx(0x0800);
    if (!C()) goto CODE_22E1F0;
    Clc();
    Adc(0x0800);
    Tax();
CODE_22E1F0:
    LdyImm(0x0000);
    LdaImm(0x0005);
    Sta(0x02);
CODE_22E1F8:
    LdaImm(0x0010);
    Sta(0x04);
CODE_22E1FD:
    Lda(kDATA_21CA50 + y);
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Inx();
    Inx();
    Iny();
    Iny();
    Lda(kDATA_21CA50 + y);
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Inx();
    Inx();
    Cpx(0x0800);
    if (!Z()) goto CODE_22E221;
    LdxImm(0x1000);
CODE_22E221:
    Cpx(0x1800);
    if (Z()) goto CODE_22E250;
    DecM(0x04);
    if (Z()) goto CODE_22E22E;
    Dey();
    Dey();
    goto CODE_22E1FD;
CODE_22E22E:
    DecM(0x02);
    if (Z()) goto CODE_22E236;
    Iny();
    Iny();
    goto CODE_22E1F8;
CODE_22E236:
    LdaImm(0x2D9F);
CODE_22E239:
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Inx();
    Inx();
    Cpx(0x0800);
    if (!Z()) goto CODE_22E24B;
    LdxImm(0x1000);
CODE_22E24B:
    Cpx(0x1800);
    if (!Z()) goto CODE_22E239;
CODE_22E250:
    Sep(0x30);
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    Lda(Ram::Global_BGModeAndTileSizeSettingMirror);
    Ora(0x08);
    Sta(Ram::Global_BGModeAndTileSizeSettingMirror);
    CODE_22E262();
}

// CODE_22E262 ($22E262; line 26068): the decompression buffer's two $800
// halves ($7FA500, $7FB500) to VRAM $5000 and $5400.
void LevelSetup::CODE_22E262() {
    Rep(0x20);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);  // (!REGISTER_WriteToVRAMPortLo&$FF<<8)+$01
    Sta(Dma::Parameters(0));
    LdaImm(0xA500);  // #!RAM_SMB3_Global_DecompressionBuffer
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x5000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x0800);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sta(Dma::SizeLo(0));
    LdaImm(0x5400);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0xB500);  // #$7FB500
    Sta(Dma::SourceLo(0));
    Stx(Reg::DMAEnable);
    CODE_22E29D();
}

// CODE_22E29D ($22E29D; line 26090).
void LevelSetup::CODE_22E29D() {
    Sep(0x20);
}

// CODE_22E2A0 ($22E2A0; line 26096): CODE_22E262 from $7FA500 + $00 and
// $7FAD00 + $00.
void LevelSetup::CODE_22E2A0() {
    Rep(0x20);
    LdyImm(0x80);
    Sty(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0xA500);
    Clc();
    AdcM(0x00);
    Sta(Dma::SourceLo(0));
    LdyImm(0x7F);
    Sty(Dma::SourceBank(0));
    LdaImm(0x5000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x0800);
    Sta(Dma::SizeLo(0));
    LdyImm(0x01);
    Sty(Reg::DMAEnable);
    Sta(Dma::SizeLo(0));
    LdaImm(0x5400);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0xAD00);  // #$7FAD00
    Clc();
    AdcM(0x00);
    Sta(Dma::SourceLo(0));
    Sty(Reg::DMAEnable);
    Sep(0x20);
}

// CODE_22E2E4 ($22E2E4; line 26127): the Layer 3 clouds.
void LevelSetup::CODE_22E2E4() {
    LdaImm(kLayer3CloudsBG & 0xFF);
    LdxImm((kLayer3CloudsBG >> 8) & 0xFF);
    LdyImm(kLayer3CloudsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    Lda(0x020C);
    Ora(0x08);
    Sta(0x020C);
    CODE_22E262();
}

// CODE_22E2FE ($22E2FE; line 26141): the $7F2000 column ($40 bytes, VRAM
// address big-endian at $7F2000) to VRAM, 32-word increments; $FF marks it
// sent.
void LevelSetup::CODE_22E2FE() {
    Lda(kLayer3Buffer);
    if (N()) return;
    Rep(0x20);
    Lda(kLayer3Buffer);
    Xba();
    Sta(Reg::VRAMAddressLo);
    LdxImm(0x81);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0x2002);  // #$7F2002
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x0040);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sep(0x20);
    LdaImm(0xFF);
    Sta(kLayer3Buffer);
}

// CODE_22E338 ($22E338; line 26170): the airship levels' transparent cloud
// background, built at $7F2000 and sent to VRAM $1000.
void LevelSetup::CODE_22E338() {
    Rep(0x30);
    LdxImm(0x0FFE);
    LdaImm(0x20FF);
CODE_22E340:
    Sta(0x7F2000 + x);
    Sta(0x7F3000 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E340;
    LdxImm(0x069A);
    LdaImm(0x25D1);
CODE_22E352:
    Sta(0x7F2000 + x);
    Inx();
    Inx();
    Cpx(0x0800);
    if (!Z()) goto CODE_22E352;
    LdxImm(0x0EDA);
CODE_22E360:
    Sta(0x7F2000 + x);
    Inx();
    Inx();
    Cpx(0x1000);
    if (!Z()) goto CODE_22E360;
    Stz(0x00);
    Stz(0x02);
CODE_22E36F:
    Ldy(0x00);
    Cpy(0x0013);
    if (Z()) goto CODE_22E3A3;
    Lda(kDATA_21CBA2 + y);
    And(0x00FF);
    Sta(0x04);
    Sta(0x06);
    Tya();
    Asl();
    Tay();
    Ldx(kDATA_21CBB5 + y);
    Ldy(0x02);
CODE_22E388:
    Lda(kDATA_21CA64 + y);
    Sta(0x7F2000 + x);
    Inx();
    Inx();
    Iny();
    Iny();
    DecM(0x04);
    if (!Z()) goto CODE_22E388;
    Lda(0x06);
    Asl();
    Clc();
    AdcM(0x02);
    Sta(0x02);
    IncM(0x00);
    goto CODE_22E36F;
CODE_22E3A3:
    Lda(0x0350);
    And(0x00FF);
    Cmp(0x0002);
    if (Z()) goto CODE_22E3B3;
    Cmp(0x0023);
    if (!Z()) goto CODE_22E3B9;
CODE_22E3B3:
    LdaImm(0x0040);
    Sta(0x0218);
CODE_22E3B9:
    Sep(0x10);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0x2000);
    Sta(Dma::SizeLo(0));
    LdaImm(0x2000);  // #$7F2000
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x1000);
    Sta(Reg::VRAMAddressLo);
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sep(0x20);
}

// CODE_22E3E5 ($22E3E5; line 26260): the Layer 3 cave pillars.
void LevelSetup::CODE_22E3E5() {
    Rep(0x30);
    LdxImm(0x0FFE);
    LdaImm(0x05FF);
CODE_22E3ED:
    Sta(kDecompressionBuffer + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E3ED;
    LdxImm(0x0FFE);
    LdaImm(0x8900);
CODE_22E3FB:
    Sta(kDecompressionBuffer + 0x1000 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E3FB;
    Stz(0x00);
CODE_22E405:
    Ldy(0x00);
    Ldx(kDATA_21CDB9 + y);
    LdyImm(0x0000);
    LdaImm(0x0011);
    Sta(0x04);
CODE_22E412:
    LdaImm(0x0008);
    Sta(0x06);
CODE_22E417:
    Lda(kDATA_21CC11 + y);
    Sta(kDecompressionBuffer + 0x1000 + x);
    Sta(kDecompressionBuffer + 0x1800 + x);
    Inx();
    Inx();
    Iny();
    Iny();
    DecM(0x06);
    if (!Z()) goto CODE_22E417;
    Txa();
    Clc();
    Adc(0x0030);
    Tax();
    DecM(0x04);
    if (!Z()) goto CODE_22E412;
    Lda(0x00);
    Ina();
    Ina();
    Sta(0x00);
    Cmp(0x0006);
    if (!Z()) goto CODE_22E405;
CODE_22E43F:
    Ldy(0x00);
    Ldx(kDATA_21CDB9 + y);
    LdyImm(0x0000);
    LdaImm(0x0011);
    Sta(0x04);
CODE_22E44C:
    LdaImm(0x0004);
    Sta(0x06);
CODE_22E451:
    Lda(kDATA_21CD31 + y);
    Sta(kDecompressionBuffer + 0x1000 + x);
    Sta(kDecompressionBuffer + 0x1800 + x);
    Inx();
    Inx();
    Iny();
    Iny();
    DecM(0x06);
    if (!Z()) goto CODE_22E451;
    Txa();
    Clc();
    Adc(0x0038);
    Tax();
    DecM(0x04);
    if (!Z()) goto CODE_22E44C;
    Lda(0x00);
    Ina();
    Ina();
    Sta(0x00);
    Cmp(0x000A);
    if (!Z()) goto CODE_22E43F;
    Sep(0x30);
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    CODE_22E262();
}

// CODE_22E483 ($22E483; line 26346): the Layer 3 water, its first half.
void LevelSetup::CODE_22E483() {
    LdaImm(kLayer3VariableWater & 0xFF);
    LdxImm((kLayer3VariableWater >> 8) & 0xFF);
    LdyImm(kLayer3VariableWater >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    Stz(0x00);
    Stz(0x01);
    CODE_22E2A0();
}

// CODE_22E499 ($22E499; line 26361): the variable-height water (4-4's
// sublevel), $1000 into the buffer.
void LevelSetup::CODE_22E499() {
    LdaImm(kLayer3VariableWater & 0xFF);
    LdxImm((kLayer3VariableWater >> 8) & 0xFF);
    LdyImm(kLayer3VariableWater >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    Stz(0x00);
    LdaImm(0x10);
    Sta(0x01);
    CODE_22E2A0();
}

// CODE_22E4B1 ($22E4B1; line 26377): the Layer 3 fog.
void LevelSetup::CODE_22E4B1() {
    LdaImm(kLayer3PillarsBG & 0xFF);
    LdxImm((kLayer3PillarsBG >> 8) & 0xFF);
    LdyImm(kLayer3PillarsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x00);
    Sta(0x7FC522);
    Sta(0x7FC523);
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    Stz(0x00);
    Stz(0x01);
    CODE_22E2A0();
}

// CODE_22E4D1 ($22E4D1; line 26395): the fortress bars.
void LevelSetup::CODE_22E4D1() {
    LdaImm(kLayer3PillarsBG & 0xFF);
    LdxImm((kLayer3PillarsBG >> 8) & 0xFF);
    LdyImm(kLayer3PillarsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    Rep(0x30);
    LdxImm(0x0FFE);
    LdaImm(0x05FF);
CODE_22E4E3:
    Sta(kDecompressionBuffer + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E4E3;
    Sep(0x30);
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    CODE_22E262();
}

// CODE_22E4F5 ($22E4F5; line 26417): 3-7's thin clouds.
void LevelSetup::CODE_22E4F5() {
    LdaImm(kLayer3ThinCloudsBG & 0xFF);
    LdxImm((kLayer3ThinCloudsBG >> 8) & 0xFF);
    LdyImm(kLayer3ThinCloudsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x03);
    Sta(0x0351);
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    Stz(0x00);
    Stz(0x01);
    Lda(0x020C);
    Ora(0x08);
    Sta(0x020C);
    CODE_22E2A0();
}

// CODE_22E518 ($22E518; line 26437): world 8's brown water.
void LevelSetup::CODE_22E518() {
    Rep(0x30);
    LdxImm(0x0FFE);
    LdaImm(0x21FF);
CODE_22E520:
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x1000 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E520;
    LdxImm(0x1500);
    LdyImm(0x0000);
CODE_22E532:
    LdaImm(0x0010);
    Sta(0x04);
CODE_22E537:
    Lda(kDATA_21CDC3 + y);
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Inx();
    Inx();
    Iny();
    Iny();
    Lda(kDATA_21CDC3 + y);
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Inx();
    Inx();
    Cpx(0x1680);
    if (Z()) goto CODE_22E564;
    DecM(0x04);
    if (Z()) goto CODE_22E560;
    Dey();
    Dey();
    goto CODE_22E537;
CODE_22E560:
    Iny();
    Iny();
    goto CODE_22E532;
CODE_22E564:
    Sep(0x30);
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    Lda(0x020C);
    Ora(0x08);
    Sta(0x020C);
    CODE_22E262();
}

// CODE_22E576 ($22E576; line 26491): the Layer 2 clouds of some bonus
// rooms, $2000 bytes to VRAM $1000.
void LevelSetup::CODE_22E576() {
    LdaImm(kLayer2CloudsBG & 0xFF);
    LdxImm((kLayer2CloudsBG >> 8) & 0xFF);
    LdyImm(kLayer2CloudsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    Rep(0x20);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0x2000);
    Sta(Dma::SizeLo(0));
    LdaImm(0xA500);  // #!RAM_SMB3_Global_DecompressionBuffer
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x1000);
    Sta(Reg::VRAMAddressLo);
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sep(0x20);
}

// CODE_22E5AC ($22E5AC; line 26518): 5-3's Layer 3 clouds.
void LevelSetup::CODE_22E5AC() {
    Rep(0x30);
    LdxImm(0x0FFE);
    LdaImm(0x21FF);
CODE_22E5B4:
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x1000 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E5B4;
    LdxImm(0x00BE);
CODE_22E5C3:
    LdaImm(0x09FC);
    Sta(kDecompressionBuffer + x);
    Sta(kDecompressionBuffer + 0x0800 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_22E5C3;
    LdxImm(0x00C0);
    Stz(0x00);
    LdaImm(0x0008);
    Sta(0x02);
    Stz(0x06);
CODE_22E5DE:
    Ldy(0x06);
    Lda(kDATA_21CC0B + y);
    Xba();
    And(0xFF00);
    Sta(0x08);
    LdaImm(0x0008);
    Sta(0x04);
CODE_22E5EE:
    LdaImm(0x0004);
    Sta(0x0A);
    Ldy(0x00);
    AslM(0x08);
    if (!C()) goto CODE_22E5FB;
    Ldy(0x02);
CODE_22E5FB:
    Lda(kDATA_21CBDB + y);
    Sta(kDecompressionBuffer + x);
    Iny();
    Iny();
    Inx();
    Inx();
    DecM(0x0A);
    if (!Z()) goto CODE_22E5FB;
    DecM(0x04);
    if (!Z()) goto CODE_22E5EE;
    Txa();
    Clc();
    Adc(0x07C0);
    Tax();
    Lda(0x06);
    Ina();
    Sta(0x06);
    Cmp(0x0006);
    if (Z()) goto CODE_22E63B;
    And(0x0001);
    if (!Z()) goto CODE_22E5DE;
    Txa();
    Sec();
    Sbc(0x0FC0);
    Tax();
    Lda(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x00);
    Lda(0x02);
    Clc();
    Adc(0x0010);
    Sta(0x02);
    goto CODE_22E5DE;
CODE_22E63B:
    Sep(0x30);
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    Lda(0x020C);
    Ora(0x08);
    Sta(0x020C);
    CODE_22E262();
}

// CODE_22E64D ($22E64D; line 26605): Bowser's castle's Layer 3 pillars.
void LevelSetup::CODE_22E64D() {
    LdaImm(kLayer3BowsersCastlePillarsBG & 0xFF);
    LdxImm((kLayer3BowsersCastlePillarsBG >> 8) & 0xFF);
    LdyImm(kLayer3BowsersCastlePillarsBG >> 16);
    SMB3_GraphicsDecompressionRoutines_Main();
    LdaImm(0x52);
    Sta(Reg::BG3AddressAndSize);
    CODE_22E262();
}

// --- bank $23: the spade game's host --------------------------------------------

// CODE_239344 ($239344; line 30208): the host, on the spade game's
// graphics setting ($0F) only.
void LevelSetup::CODE_239344() {
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x0F);
    if (!Z()) return;
    CODE_23934F();
}

// CODE_23934F ($23934F; line 30216): the pose by $1034.
void LevelSetup::CODE_23934F() {
    Lda(0x1034);
    const uint8_t index = ExecutePtrAbsolute(kDATA_239345);
    switch (index) {
        case 0: CODE_23935E(); return;
        case 1: CODE_239362(); return;
        case 2: CODE_23936B(); return;
        case 3: CODE_23936F(); return;
        default: DispatchOverrun("DATA_239345", index);
    }
}

// CODE_23935E ($23935E; line 30228).
void LevelSetup::CODE_23935E() {
    CODE_239373();
}

// CODE_239362 ($239362; line 30234).
void LevelSetup::CODE_239362() {
    CODE_2393BC();
    LdaImm(kSpadeHostPose1ExtraTile);
    CODE_239410();
}

// CODE_23936B ($23936B; line 30242).
void LevelSetup::CODE_23936B() {
    CODE_2393BC();
}

// CODE_23936F ($23936F; line 30248).
void LevelSetup::CODE_23936F() {
    CODE_2393E6();
}

// CODE_239373 ($239373; line 30256): the spade level's Toad, eleven 8x16
// columns from OAM slot 4.
void LevelSetup::CODE_239373() {
    LdaImm(kSpadeHostFirstTile);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x0A);
CODE_23937B:
    Lda(kDATA_219737 + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Sta(OAMBuffer::XDisp(5) + y);
    Lda(kDATA_21972C + x);
    Sta(OAMBuffer::YDisp(4) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(5) + y);
    Lda(0x0A);
    Sta(OAMBuffer::Tile(4) + y);
    Ina();
    Sta(OAMBuffer::Tile(5) + y);
    LdaImm(kSpadeHostProp);
    Sta(OAMBuffer::Prop(4) + y);
    Sta(OAMBuffer::Prop(5) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(4) + y);
    Sta(OAMTileSizeBuffer::Slot(5) + y);
    Ply();
    DecM(0x0A);
    DecM(0x0A);
    Tya();
    Clc();
    Adc(0x08);
    Tay();
    Dex();
    if (!N()) goto CODE_23937B;
}

// CODE_2393BC ($2393BC; line 30298): ten tiles from OAM slot 4 (X, tile,
// property 0, Y).
void LevelSetup::CODE_2393BC() {
    LdaImm(kSpadeHostPose1FirstTile);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x09);
CODE_2393C4:
    Lda(kDATA_219742 + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(kDATA_21974C + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_2393C4;
}

// CODE_2393E6 ($2393E6; line 30324): eleven tiles, the same layout.
void LevelSetup::CODE_2393E6() {
    LdaImm(kSpadeHostPose3FirstTile);
    Sta(0x0A);
    LdyImm(0x00);
    LdxImm(0x0A);
CODE_2393EE:
    Lda(kDATA_219756 + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(kDATA_219761 + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_2393EE;
}

// CODE_239410 ($239410; line 30350): eight more tiles from A at Y, then
// the card game's prize once it is dealt, sliding up to Y $60.
void LevelSetup::CODE_239410() {
    Sta(0x0A);
    LdxImm(0x07);
CODE_239414:
    Lda(kDATA_21976C + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(kDATA_219774 + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    DecM(0x0A);
    DecM(0x0A);
    Dex();
    if (!N()) goto CODE_239414;
    Lda(Ram::SpadeGame_CurrentState);
    Cmp(0x02);
    if (!C()) return;
    Ldx(0x1043);
    Lda(kDATA_21977E + x);
    Sta(0x0A);
    Lda(Ram::Global_ScratchRAM7E1026);
    Sta(0x0B);
    LdxImm(0x01);
CODE_23944B:
    Lda(Ram::Global_ScratchRAM7E1027);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0A);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(kDATA_21977C + x);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0B);
    Sta(OAMBuffer::XDisp(4) + y);
    Iny();
    Lda(0x0B);
    Clc();
    Adc(0x08);
    Sta(0x0B);
    Dex();
    if (!N()) goto CODE_23944B;
    Lda(Ram::Global_ScratchRAM7E1027);
    Cmp(0x60);
    if (Z()) return;
    DecM(Ram::Global_ScratchRAM7E1027);
    Lda(Ram::Global_ScratchRAM7E1027);
    Cmp(0x5F);
    if (C()) return;
    LdaImm(0x60);
    Sta(Ram::Global_ScratchRAM7E1027);
}

// --- bank $27 -----------------------------------------------------------------------

// SMB3_DrawLoadingLetters_Main ($27E173; line 105436): the player's name
// ($1A80: MARIO, LUIGI or BATTLE) and the three letters after it, OAM 0-5.
// DB = $27 inside; its `.w` RAM operands are the low-RAM mirror.
void LevelSetup::SMB3_DrawLoadingLetters_Main() {
    Phb();
    LdaImm(0x27);  // #Main>>16
    Pha();
    Plb();
    Phx();
    Phy();
    Lda(0x1A80);
    Asl();
    Clc();
    AdcM(0x1A80);
    Tax();
    LdyImm(0x00);
CODE_27E18E:
    Lda(kVariableLoadingLetterXDisp + x);
    Sta(OAMBuffer::XDisp(0) + y);
    LdaImm(kLoadingLetterYDisp);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(kVariableLoadingLetterTiles + x);
    Sta(OAMBuffer::Tile(0) + y);
    LdaImm(kLoadingLetterProp);
    Sta(OAMBuffer::Prop(0) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    Inx();
    Cpy(0x0C);
    if (!C()) goto CODE_27E18E;
    LdxImm(0x00);
CODE_27E1BA:
    Lda(kLoadingLetterStartXDisp + x);
    Sta(OAMBuffer::XDisp(0) + y);
    LdaImm(kLoadingLetterYDisp);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(kLoadingLetterStartTiles + x);
    Sta(OAMBuffer::Tile(0) + y);
    LdaImm(kLoadingLetterProp);
    Sta(OAMBuffer::Prop(0) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Ply();
    Inx();
    Iny();
    Iny();
    Iny();
    Iny();
    Cpx(0x03);
    if (!C()) goto CODE_27E1BA;
    Ply();
    Plx();
    Plb();
}

// --- bank $29: which level the map panel loads ---------------------------------------

// CODE_29BF84 ($29BF84; line 83811): the level under the player on the
// map -- the panel's row and column searched in the world's tables, then
// its level and sprite data, the tileset and the entered sprite's special
// cases. A return to a level ($073D) loads the throne room instead.
void LevelSetup::CODE_29BF84() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x073D + x);
    if (Z()) goto CODE_29BF90;
    CODE_29C0C7();
    return;
CODE_29BF90:
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kOverworldLevelYCoordinateAndTilesetTablePtrs + y);
    Sta(0x00);
    Lda(kOverworldLevelXCoordinateLoTablePtrs + y);
    Sta(0x02);
    Lda(kSpriteDataListTablePointers + y);
    Sta(0x04);
    Lda(kLevelDataListTablePointers + y);
    Sta(0x06);
    Lda(kOverworldLevelXCoordinateHiTablePtrs + y);
    Sta(0x08);
    Sep(0x20);
    Ldy(Ram::Overworld_Mario_XPosHi + x);
    LdaIndY(0x08);
    Tay();
    Stz(0x0E);
    CODE_29BFB9();
}

// CODE_29BFB9 ($29BFB9; line 83838): the first entry of the panel's row
// (the table's page bumped in $01 and counted in $0E).
void LevelSetup::CODE_29BFB9() {
CODE_29BFB9:
    LdaIndY(0x00);
    And(0xF0);
    CmpM(Ram::Overworld_Mario_YPosLo + x);
    if (Z()) goto CODE_29BFCB;
    Iny();
    if (!Z()) goto CODE_29BFB9;
    IncM(0x01);
    IncM(0x0E);
    goto CODE_29BFB9;
CODE_29BFCB:
    Lda(0x03);
    Clc();
    AdcM(0x0E);
    Sta(0x03);
    Stz(0x0E);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x08);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Asl();
    Asl();
    Asl();
    Asl();
    OraM(0x08);
    CODE_29BFE4();
}

// CODE_29BFE4 ($29BFE4; line 83867): then the panel's column, and the
// level it names.
void LevelSetup::CODE_29BFE4() {
CODE_29BFE4:
    CmpM(Ind(0x02) + y);
    if (Z()) goto CODE_29BFF2;
    Iny();
    if (!Z()) goto CODE_29BFE4;
    IncM(0x03);
    IncM(0x0E);
    goto CODE_29BFE4;
CODE_29BFF2:
    Lda(0x01);
    Clc();
    AdcM(0x0E);
    Sta(0x01);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x08);
    if (!Z()) goto CODE_29C008;
    LdaIndY(0x00);
    And(0x0F);
    Sta(0x042A);
    return;
CODE_29C008:
    LdaIndY(0x00);
    And(0x0F);
    Sta(Ram::Global_TilesetFromHeader);
    Lda(0x05);
    Clc();
    AdcM(0x0E);
    Sta(0x05);
    Lda(0x07);
    Clc();
    AdcM(0x0E);
    Sta(0x07);
    Tya();
    Sta(0x0F);
    Asl();
    Tay();
    if (!C()) goto CODE_29C030;
    Lda(0x05);
    Adc(0x00);
    Sta(0x05);
    Lda(0x07);
    Adc(0x00);
    Sta(0x07);
CODE_29C030:
    Tya();
    Clc();
    AdcM(0x0F);
    Tay();
    Sty(0x0F);
    Rep(0x20);
    LdaIndY(0x04);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sta(Ram::Level_PreviousSpriteDataLo);
    LdaIndY(0x06);
    Sta(Ram::Level_LevelDataPtrLo);
    Sta(Ram::Level_PreviousLevelDataLo);
    Sep(0x20);
    Iny();
    Iny();
    LdaIndY(0x04);
    Sta(Ram::Level_SpriteDataPtrBank);
    LdaIndY(0x06);
    Sta(Ram::Level_LevelDataPtrBank);
    Sta(Ram::Level_PreviousLevelDataBank);
    Lda(Ram::Overworld_OWSprIDBeingEntered);
    if (!Z()) goto CODE_29C06B;
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x0F);
    if (!Z()) goto CODE_29C065;
    CODE_29C19E();
    return;
CODE_29C065:
    LdaImm(0x03);
    Sta(0x0728);
    return;
CODE_29C06B:
    CODE_29C06F();
}

// CODE_29C06F ($29C06F; line 83950): the entered map sprite's level.
void LevelSetup::CODE_29C06F() {
    const uint8_t index = ExecutePtrAbsolute(kDATA_29C073);
    switch (index) {
        case 0x02: CODE_29C0E9(); return;
        case 0x09: CODE_29C10C(); return;
        case 0x0A: CODE_29C138(); return;
        case 0x0B: CODE_29C163(); return;
        case 0x0C: CODE_29C185(); return;
        case 0x00: case 0x01: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08:
        case 0x0D: case 0x0E: case 0x0F: case 0x10:
            CODE_29C10B();
            return;
        default: DispatchOverrun("DATA_29C073", index);
    }
}

// CODE_29C0C7 ($29C0C7; line 84006): the throne room after a Koopaling.
void LevelSetup::CODE_29C0C7() {
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Clc();
    AdcM(Ram::Global_CurrentWorld);
    Tax();
    Rep(0x20);
    Lda(kPostKoopaKidThroneRoomLevelDataPtrs + x);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kPostKoopaKidThroneRoomSpriteDataPtrs);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sep(0x20);
    Lda(kPostKoopaKidThroneRoomLevelDataPtrs + 2 + x);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x02);
    Sta(Ram::Global_TilesetFromHeader);
}

// CODE_29C0E9 ($29C0E9; line 84028): the airship that flees a castle.
void LevelSetup::CODE_29C0E9() {
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Clc();
    AdcM(Ram::Global_CurrentWorld);
    Tay();
    Rep(0x20);
    Lda(kFleeingAirshipSpriteLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kFleeingAirshipSpriteSpriteDataPtrs + y);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sep(0x20);
    Lda(kFleeingAirshipSpriteLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x0A);
    Sta(Ram::Global_TilesetFromHeader);
}

// CODE_29C10B ($29C10B; line 84048).
void LevelSetup::CODE_29C10B() {
}

// CODE_29C10C ($29C10C; line 84055): a spade panel's intro.
void LevelSetup::CODE_29C10C() {
    LdaImm(0x0F);
    Sta(Ram::Global_TilesetFromHeader);
    LdaImm(0x02);
    Sta(Ram::SpadeGame_GameType);
    LdyImm(0x00);
    Sty(0x1043);
    Sty(0x1034);
    Lda(kMiniGameIntroLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kMiniGameIntroLevelDataPtrs + 1 + y);
    Sta(Ram::Level_LevelDataPtrHi);
    LdaImm(kMiniGameIntroLevelDataPtrs >> 16);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x03);
    Sta(0x0728);
    LdaImm(0x01);
    Sta(0x7E3995);
}

// CODE_29C138 ($29C138; line 84079): the blue Toad house.
void LevelSetup::CODE_29C138() {
    Phx();
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Tax();
    Clc();
    AdcM(Ram::Global_CurrentWorld);
    Tay();
    Rep(0x20);
    Lda(kBlueToadHouseSpriteLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kDATA_21D825 + x);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sep(0x20);
    Lda(kBlueToadHouseSpriteLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x07);
    Sta(Ram::Global_TilesetFromHeader);
    Plx();
    LdaImm(0x01);
    Sta(0x7E3995);
}

// CODE_29C163 ($29C163; line 84106): the coin ship.
void LevelSetup::CODE_29C163() {
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Clc();
    AdcM(Ram::Global_CurrentWorld);
    Tay();
    Rep(0x20);
    Lda(kCoinShipSpriteLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kCoinShipSpriteSpriteDataPtrs + y);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sep(0x20);
    Lda(kCoinShipSpriteLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x0A);
    Sta(Ram::Global_TilesetFromHeader);
}

// CODE_29C185 ($29C185; line 84126).
void LevelSetup::CODE_29C185() {
    Rep(0x20);
    Lda(kDATA_21D865);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kDATA_21D868);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sep(0x20);
    Lda(kDATA_21D865 + 2);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x01);
    Sta(Ram::Global_TilesetFromHeader);
}

// CODE_29C19E ($29C19E; line 84143): a spade panel (tileset $0F): the
// player's map position saved, the game's type and prize from the panel's
// sprite/level entries, the minigame's intro level.
void LevelSetup::CODE_29C19E() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x43 + x);
    Sta(0x7E3975 + x);
    Lda(0x45 + x);
    Sta(0x7E3977 + x);
    Lda(0x47 + x);
    Sta(0x7E3979 + x);
    Lda(Ram::Overworld_Mario_UnusedRAM2 + x);
    Sta(0x7E397B + x);
    LdaImm(0x0F);
    Sta(Ram::Global_TilesetFromHeader);
    Ldy(0x0F);
    LdaIndY(0x04);
    Sta(Ram::SpadeGame_GameType);
    LdaIndY(0x06);
    Sta(0x1043);
    Iny();
    LdaIndY(0x04);
    Sta(0x1034);
    LdaIndY(0x06);
    Asl();
    Clc();
    AdcM(Ind(0x06) + y);
    Tay();
    Lda(kMiniGameIntroLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kMiniGameIntroLevelDataPtrs + 1 + y);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(kMiniGameIntroLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x03);
    Sta(0x0728);
}

// CODE_29E9A3 ($29E9A3; line 88843): the $7F2000 column to VRAM in two
// parts (its screen's $40 bytes, then $2C more $800 further on).
void LevelSetup::CODE_29E9A3() {
    Lda(kLayer3Buffer);
    if (N()) return;
    LdxImm(0x81);
    Stx(Reg::VRAMAddressIncrementValue);
    Rep(0x20);
    Lda(kLayer3Buffer);
    Xba();
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0x2002);  // #$7F2002
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x0040);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Lda(kLayer3Buffer);
    Xba();
    Clc();
    Adc(0x0800);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x2042);  // #$7F2042
    Sta(Dma::SourceLo(0));
    LdaImm(0x002C);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    Sep(0x20);
    LdaImm(0xFF);
    Sta(kLayer3Buffer);
}

// CODE_29E9F8 ($29E9F8; line 88880): a vertical level's row, $40 bytes,
// 1-word increments.
void LevelSetup::CODE_29E9F8() {
    Lda(kLayer3Buffer);
    if (N()) return;
    Rep(0x20);
    Lda(kLayer3Buffer);
    Xba();
    Sta(Reg::VRAMAddressLo);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(0x2002);  // #$7F2002
    Sta(Dma::SourceLo(0));
    LdxImm(0x7F);
    Stx(Dma::SourceBank(0));
    LdaImm(0x0040);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sep(0x20);
    LdaImm(0xFF);
    Sta(kLayer3Buffer);
}

// --- bank $2A ------------------------------------------------------------------------

// CODE_2A82EA ($2A82EA; line 91300): the "loading" letters' graphics to
// VRAM $6800, the screen on, and the letters drawn.
void LevelSetup::CODE_2A82EA() {
    LdaImm(0x80);
    Sta(Reg::VRAMAddressIncrementValue);
    Rep(0x20);
    LdaImm(0x6800);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    LdaImm(kLoadingLettersGraphics & 0xFFFF);
    Sta(Dma::SourceLo(0));
    LdxImm(kLoadingLettersGraphics >> 16);
    Stx(Dma::SourceBank(0));
    LdaImm(0x1000);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    Sep(0x20);
    LdaImm(0x0F);
    Sta(Ram::Global_ScreenDisplayRegisterMirror);
    LdaLook(Ram::Level_Player_CurrentCharacter);
    Sta(0x1A80);
    Lda(Ram::Overworld_Load2PlayerBattleFlag);
    And(0x02);
    if (Z()) goto CODE_2A832F;
    Ldx(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cpx(0xBC);
    if (Z()) goto CODE_2A832F;
    Sta(0x1A80);  // 2: BATTLE
CODE_2A832F:
    SMB3_ResetSpriteOAMRt_Main();
    SMB3_DrawLoadingLetters_Main();
}

// CODE_2A841C ($2A841C; line 91444): an RTL.
void LevelSetup::CODE_2A841C() {
}

// CODE_2AB48E ($2AB48E; line 97978): the Layer 2 background's first screen
// into VRAM, a column (or a vertical level's row) at a time, $0612 of them.
void LevelSetup::CODE_2AB48E() {
    Lda(0x0350);
    if (Z()) {
        CODE_2AB4FD();
        return;
    }
    Cmp(0x12);
    if (!Z()) goto CODE_2AB49E;
    CODE_22E576();
    CODE_2AB4FD();
    return;
CODE_2AB49E:
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) {
        CODE_2AB4FE();
        return;
    }
    Lda(0x0212);
    Sta(0x0249);
    Lda(0x0213);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x024B);
CODE_2AB4B3:
    CODE_2AB5B5();
    Lda(0x0350);
    Cmp(0x02);
    if (Z()) goto CODE_2AB4C8;
    Cmp(0x23);
    if (Z()) goto CODE_2AB4C8;
    CODE_29E9A3();
    goto CODE_2AB4CC;
CODE_2AB4C8:
    CODE_22E2FE();
CODE_2AB4CC:
    Lda(0x0249);
    Clc();
    AdcM(kDATA_21CE95);
    Sta(0x0249);
    Lda(0x0249);
    And(0x08);
    CmpM(kDATA_21CE97);
    if (!Z()) goto CODE_2AB4E3;
    IncM(0x024B);
CODE_2AB4E3:
    DecM(0x0612);
    if (!Z()) goto CODE_2AB4B3;
    LdaImm(0xFF);
    Sta(0x0249);
    Lda(0x0350);
    Cmp(0x02);
    if (Z()) goto CODE_2AB4F8;
    Cmp(0x23);
    if (!Z()) {
        CODE_2AB4FD();
        return;
    }
CODE_2AB4F8:
    LdaImm(0x51);
    Sta(Reg::BG3AddressAndSize);
    CODE_2AB4FD();
}

// CODE_2AB4FD ($2AB4FD; line 98032): an RTL.
void LevelSetup::CODE_2AB4FD() {
}

// CODE_2AB4FE ($2AB4FE; line 98035): a vertical level's rows.
void LevelSetup::CODE_2AB4FE() {
    Stz(0x25);
    LdaImm(0x70);
    Sta(0x0218);
    Clc();
    Adc(0x08);
    Sta(0x0249);
    Stz(0x024B);
CODE_2AB50E:
    CODE_2AB67D();
    CODE_29E9F8();
    Lda(0x0218);
    Clc();
    Adc(0x08);
    Sta(0x0218);
    And(0x08);
    if (!Z()) goto CODE_2AB53A;
    Lda(0x024B);
    Clc();
    Adc(0x10);
    Sta(0x024B);
    And(0xF0);
    if (!Z()) goto CODE_2AB53A;
    IncM(0x024B);
    LdaImm(0x0F);
    AndM(0x024B);
    Sta(0x024B);
CODE_2AB53A:
    DecM(0x0612);
    if (!Z()) goto CODE_2AB50E;
    Stz(0x0218);
    Stz(0x0249);
}

// CODE_2AB5B5 ($2AB5B5; line 98112): one column of the background's
// Map16 (the $7F0000 layout) into the $7F2000 upload, DB = $2A.
void LevelSetup::CODE_2AB5B5() {
    Phb();
    Phk(0x2A);
    Plb();
    Lda(0x0249);
    And(0x08);
    Lsr();
    Lsr();
    Lsr();
    Sta(0xC2);
    Lda(0x0350);
    Asl();
    Clc();
    AdcM(0x0350);
    Tay();
    Lda(kDATA_2AB546 - 1 + y);
    Sta(0x08);
    Rep(0x20);
    Lda(kDATA_2AB546 - 3 + y);
    Sta(0x06);
    Sep(0x20);
    Ldx(0x25);
    Lda(0x024B);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Ina();
    And(0x0F);
    Tay();
    LdaImm(0x7F);
    Sta(0x0F);
    Rep(0x20);
    Stz(0x0D);
CODE_2AB5EE:
    Dey();
    if (Z()) goto CODE_2AB5FB;
    Lda(0x0D);
    Clc();
    Adc(0x01B0);
    Sta(0x0D);
    goto CODE_2AB5EE;
CODE_2AB5FB:
    LdaImm(0x001A);
    Sta(0x00);
    Lda(0x024B);
    And(0x000F);
    Sta(0x09);
    Rep(0x10);
    LdxImm(0x0000);
CODE_2AB60D:
    Ldy(0x09);
    LdaLongY(0x0D);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Lda(0xC2);
    And(0x00FF);
    if (Z()) goto CODE_2AB623;
    Iny();
    Iny();
    Iny();
    Iny();
CODE_2AB623:
    LdaLongY(0x06);
    Sta(0x7F2002 + x);
    Iny();
    Iny();
    LdaLongY(0x06);
    Sta(0x7F2004 + x);
    Lda(0x09);
    Clc();
    Adc(0x0010);
    Sta(0x09);
    Inx();
    Inx();
    Inx();
    Inx();
    DecM(0x00);
    if (!N()) goto CODE_2AB60D;
    Sep(0x30);
    Ldx(0x25);
    Lda(0x024B);
    And(0x0F);
    Asl();
    OraM(0xC2);
    Sta(0x7F2001);
    Lda(0x024B);
    And(0x10);
    if (Z()) goto CODE_2AB65A;
    LdaImm(0x04);
CODE_2AB65A:
    Ora(0x10);
    Sta(kLayer3Buffer);
    Lda(0x0350);
    Cmp(0x02);
    if (Z()) goto CODE_2AB66B;
    Cmp(0x23);
    if (!Z()) goto CODE_2AB67B;
CODE_2AB66B:
    Rep(0x20);
    Lda(kLayer3Buffer);
    Clc();
    Adc(0x0040);
    Sta(kLayer3Buffer);
    Sep(0x20);
CODE_2AB67B:
    Plb();
}

// CODE_2AB67D ($2AB67D; line 98227): one row of a vertical level's
// background into the $7F2000 upload.
void LevelSetup::CODE_2AB67D() {
    Rep(0x20);
    Lda(0x024B);
    And(0x00F0);
    Asl();
    Asl();
    Clc();
    Adc(0x1000);
    Sta(kLayer3Buffer);
    Xba();
    Sta(kLayer3Buffer);
    Sep(0x20);
    Lda(0x024B);
    And(0x01);
    if (Z()) goto CODE_2AB6A7;
    Lda(kLayer3Buffer);
    Eor(0x08);
    Sta(kLayer3Buffer);
CODE_2AB6A7:
    Lda(0x0218);
    And(0x08);
    if (Z()) goto CODE_2AB6B9;
    Lda(0x7F2001);
    Clc();
    Adc(0x20);
    Sta(0x7F2001);
CODE_2AB6B9:
    Phb();
    Phk(0x2A);
    Plb();
    Lda(0x0350);
    Asl();
    Clc();
    AdcM(0x0350);
    Tay();
    Lda(kDATA_2AB546 - 1 + y);
    Sta(0x0E);
    Rep(0x20);
    Lda(kDATA_2AB546 - 3 + y);
    Sta(0x0C);
    Stz(0xD8);
    Sep(0x20);
    LdaImm(0x7F);
    Sta(0xDA);
    Lda(0x024B);
    And(0x0F);
    Tay();
    if (Z()) goto CODE_2AB6F0;
CODE_2AB6E1:
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x01B0);
    Sta(0xD8);
    Sep(0x20);
    Dey();
    if (!Z()) goto CODE_2AB6E1;
CODE_2AB6F0:
    Rep(0x20);
    Lda(0x024B);
    And(0x00F0);
    Sta(0x06);
    Stz(0x08);
    Rep(0x10);
CODE_2AB6FE:
    Ldy(0x06);
    LdaLongY(0xD8);
    Sta(0x0A);
    IncM(0x06);
    Lda(0x0A);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Ldx(0x08);
    Lda(0x0218);
    And(0x0008);
    if (Z()) goto CODE_2AB71B;
    Iny();
    Iny();
CODE_2AB71B:
    LdaLongY(0x0C);
    Sta(0x7F2002 + x);
    Iny();
    Iny();
    Iny();
    Iny();
    LdaLongY(0x0C);
    Sta(0x7F2004 + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Stx(0x08);
    Cpx(0x0040);
    if (!C()) goto CODE_2AB6FE;
    Sep(0x30);
    Plb();
}

// CODE_2AF9A9 ($2AF9A9; line 100021): the circle iris's setup for mode
// $0291 (1-4): the window masks, the starting radius, the centre (the
// player on the map for modes 1 and 4, else the screen's), and HDMA
// channels 6/7 onto the window position registers from the two tables.
// DB = $2A inside.
void LevelSetup::CODE_2AF9A9() {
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
    if (!C()) goto CODE_2AFA19;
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
CODE_2AFA19:
    Stz(Ram::Global_SubScreenWindowMaskMirror);
    Stz(Ram::Global_SubScreenLayersMirror);
    // CODE_2AFA1F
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
// ($0295/$0296, $0294), then the radius moved on. DB = $2A, and D = $0200
// from the TCD below to the PLD in CODE_2AFC71: `.b $02AB` is $02AB.
void LevelSetup::CODE_2AFA63() {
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
// radius, through the multiplier), outward from the centre until both
// rows are off the table; then the radius steps by mode. D = $0200.
void LevelSetup::CODE_2AFAD1() {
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
void LevelSetup::CODE_2AFC28() {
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
void LevelSetup::CODE_2AFC71() {
    SetNZ16(Pull16());  // PLD: D = 0
    Plb();
}

} // namespace Games::SMB3
