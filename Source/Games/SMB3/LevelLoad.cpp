// The level loader's spine (M3 Unit 1; see LevelLoader.h): the entry
// SMB3_LoadLevelRoutine_Main, the header and object loop
// SMB3_LoadLevelDataAndHeader, the object position CODE_209B2A, the two
// object dispatchers, and the helpers from banks $20 and $22 the
// generators share. The generators themselves are in LevelLoadBank23.cpp
// to LevelLoadBank2A.cpp.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region of bank $20 sits $3B bytes
// above its names ($2098D0-$20A183), so DATA_209BCC is $209C07.

#include "Games/SMB3/LevelLoader.h"

#include "Games/SMB3/BGTilemap.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_209BCC = 0x209C07;  // SMB3_LoadLevelRoutine's tileset initialisers
constexpr uint32_t kDATA_209C0C = 0x209C47;  // the resizable-object handlers per tileset
constexpr uint32_t kDATA_209C4C = 0x209C87;  // the static-object handlers per tileset
constexpr uint32_t kInitialPlayerYPosHi = 0x21CE2A;  // SMB3_InitialPlayerYPosHi
constexpr uint32_t kInitialPlayerYPosLo = 0x21CE32;  // SMB3_InitialPlayerYPosLo
constexpr uint32_t kDATA_21CE3A = 0x21CE3A;  // the initial vertical scroll per entrance
constexpr uint32_t kTimeSettingTable = 0x21CE42;  // SMB3_TimeSettingTable
constexpr uint32_t kLevelMusicTable = 0x21CE46;   // SMB3_LevelMusicTable
constexpr uint32_t kDATA_218200 = 0x218200;  // the layout rows' addresses per screen
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes

} // namespace

void LevelLoader::Run(uint8_t entryA, uint8_t entryX, uint8_t entryY) {
    mflag = xflag = true;
    a = entryA;
    x = entryX;
    y = entryY;
    db = 0x21;
    SMB3_LoadLevelRoutine_Main();
}

// SMB3_LoadLevelRoutine_Main ($209C00; line 104681).
void LevelLoader::SMB3_LoadLevelRoutine_Main() {
    Lda(Ram::Global_TilesetFromHeader);
    switch (ExecutePtrLong(kDATA_209BCC)) {
        case 0x00: Untranslated("SMB3_InitializeTileset00Level_Overworld_Main (the map is not a level)");
        case 0x01: SMB3_InitializeTileset01Level_ConstructedPlain_Main(); return;
        case 0x02: SMB3_InitializeTileset02Level_FortressAndCastle_Main(); return;
        case 0x03: SMB3_InitializeTilesetXXLevel_GrassyPlainUndergroundOrBonus_Main(); return;
        case 0x04: SMB3_InitializeTilesetXXLevel_SkyPlains_Main(); return;
        case 0x05: SMB3_InitializeTilesetXXLevel_PipeOrGiant_Main(); return;
        case 0x06: SMB3_InitializeTileset06Level_UnderwaterAndSnowyPlain_Main(); return;
        case 0x07: SMB3_InitializeTileset07Level_ToadHouse_Main(); return;
        case 0x08: SMB3_InitializeTileset08Level_PyramidAndPrison_Main(); return;
        case 0x09: SMB3_InitializeTileset09Level_Desert_Main(); return;
        case 0x0A: SMB3_InitializeTileset0ALevel_AirshipAndTank_Main(); return;
        case 0x0B: SMB3_InitializeTilesetXXLevel_PipeOrGiant_Main(); return;
        case 0x0C: SMB3_InitializeTilesetXXLevel_SkyPlains_Main(); return;
        case 0x0D: SMB3_InitializeTileset0DLevel_Cloud_Main(); return;
        case 0x0E: SMB3_InitializeTilesetXXLevel_GrassyPlainUndergroundOrBonus_Main(); return;
        case 0x0F: case 0x10: case 0x11: SMB3_InitializeTilesetXXLevel_Minigame_Main(); return;
        case 0x12: SMB3_InitializeTileset12Level_BattleMode_Main(); return;
        default: DispatchOverrun("DATA_209BCC", a);
    }
}

// SMB3_LoadLevelDataAndHeader_Main ($20990B; line 105085): the 13-byte
// header at [$2B], an optional alternate-area group ($C0), then the object
// stream until $FF.
void LevelLoader::SMB3_LoadLevelDataAndHeader_Main() {
    Stz(0x0700);
    Stz(0x0704);
    Stz(0x0703);
    Stz(0x0701);
    Stz(0x0702);
    LdaImm(0x7E);
    Sta(0x30);
    LdyImm(0x00);
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelLevelDataLo);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelLevelDataHi);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelLevelDataBank);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelSpriteDataLo);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelSpriteDataHi);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_SublevelSpriteDataBank);
    Iny();
    Lda(0x0414);
    if (!Z()) goto CODE_209939;
    LdaLongY(0x2B);
    And(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(kInitialPlayerYPosHi + x);
    Sta(Ram::Level_Player_YPosHi);
    Lda(kInitialPlayerYPosLo + x);
    Sta(Ram::Level_Player_YPosLo);
    Stz(Ram::Level_Player_XPosHi);
    Lda(kDATA_21CE3A + x);
    Sta(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
CODE_209939:
    LdaLongY(0x2B);
    And(0x0F);
    Sta(Ram::Level_ScreensInLvl);
    Sta(0x0376);
    Iny();
    LdaLongY(0x2B);
    And(0x03);
    Sta(0x073B);
    LdaLongY(0x2B);
    And(0x1C);
    Lsr();
    Lsr();
    Sta(Ram::Level_BackgroundColorSettingFromHeader);
    LdaLongY(0x2B);
    And(0x60);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0426);
    LdaLongY(0x2B);
    And(0x80);
    Sta(0x0562);
    Iny();
    LdaLongY(0x2B);
    And(0x80);
    Sta(0x0379);
    LdaLongY(0x2B);
    And(0x60);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_Layer1VerticalScrollSetting);
    Cmp(0x02);
    if (!Z()) goto CODE_2099A0;
    LdxImm(0x00);
    Lda(0x0216);
    Cmp(0xB0);
    if (!C()) goto CODE_209989;
    LdxImm(0xEF);
CODE_209989:
    Stx(0x0216);
    Txa();
    Sta(0x7E398E);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
CODE_2099A0:
    LdaLongY(0x2B);
    And(0x10);
    Sta(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_2099CE;
    Ldx(0x0414);
    if (!Z()) goto CODE_2099B8;
    Lda(0x0376);
    Sta(0x13);
    Sta(Ram::Level_Player_YPosHi);
    goto CODE_2099CE;
CODE_2099B8:
    Stz(0x0376);
    Lda(Ram::Level_Player_YPosHi);
    if (Z()) goto CODE_2099C8;
    Lda(Ram::Level_ScreensInLvl);
    Sta(0x13);
    Sta(Ram::Level_Player_YPosHi);
    Sta(0x0376);
CODE_2099C8:
    Lda(0x13);
    Sta(0x7E398D);
CODE_2099CE:
    LdaLongY(0x2B);
    And(0x0F);
    Sta(Ram::Level_SublevelTilesetFromHeader);
    Iny();
    LdaLongY(0x2B);
    And(0xE0);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_EntranceSettings);
    LdaLongY(0x2B);
    And(0x1F);
    Sta(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Iny();
    LdaLongY(0x2B);
    And(0x30);
    Asl();
    OraM(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Sta(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Lda(0x0414);
    if (!Z()) goto CODE_209A0E;
    LdaLongY(0x2B);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tax();
    Lda(kTimeSettingTable + x);
    Sta(Ram::Level_TimerHundreds);
    if (!Z()) goto CODE_209A0E;
    IncM(Ram::Level_FreezeTimeLimitFlag);
CODE_209A0E:
    // World 1's Toad house at X $A0 plays the Toad house music whatever its
    // header says.
    LdaLongY(0x2B);
    And(0x0F);
    Cmp(0x07);
    if (!Z()) goto CODE_209A2F;
    Lda(Ram::Global_CurrentWorld);
    if (!Z()) goto CODE_209A2F;
    Lda(Ram::Overworld_OWSprIDBeingEntered);
    if (!Z()) goto CODE_209A2F;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x7E3979 + x);
    Cmp(0xA0);
    if (!Z()) goto CODE_209A2F;
    LdaImm(Def::LevelMusic_ToadHouse);
    goto CODE_209A37;
CODE_209A2F:
    LdaLongY(0x2B);
    And(0x0F);
    Tax();
    Lda(kLevelMusicTable + x);
CODE_209A37:
    Sta(Ram::Global_MusicRegisterBackup);
    Sta(0x1062);
    Lda(Reg::APUPort2);
    Cmp(Def::LevelMusic_HaveStar);
    if (!Z()) goto CODE_209A47;
    Stz(Ram::Global_MusicRegisterBackup);
CODE_209A47:
    Iny();
    LdaLongY(0x2B);
    And(0x0F);
    Sta(Ram::Level_Layer3BGFromHeader);
    LdaLongY(0x2B);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x02BE);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Level_Layer2BGFromHeader);
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x0D);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    // An alternate-area group: $C0 | the screen, then $073B/the background
    // colour and the tileset, used when the player enters on that screen.
    LdaLong(0x2B);
    And(0xE0);
    Cmp(0xC0);
    if (!Z()) goto CODE_209AA5;
    LdaLong(0x2B);
    And(0x0F);
    CmpM(0x0211);
    if (!Z()) goto CODE_209A94;
    LdyImm(0x01);
    LdaLongY(0x2B);
    Pha();
    And(0x0F);
    Sta(0x073B);
    Pla();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_BackgroundColorSettingFromHeader);
    Iny();
    LdaLongY(0x2B);
    Sta(Ram::Global_TilesetFromHeader);
CODE_209A94:
    Lda(Ram::Level_LevelDataPtrLo);
    Clc();
    Adc(0x03);
    Sta(Ram::Level_LevelDataPtrLo);
    LdaImm(0x00);
    AdcM(Ram::Level_LevelDataPtrHi);
    Sta(Ram::Level_LevelDataPtrHi);
CODE_209AA5:
    // The object stream: three bytes an object ($0E, $0F, $0706), four
    // for a resizable one; $E0-$FF in $0E is a screen's exit.
    if (streamLog_) streamLog_->push_back(static_cast<uint32_t>(R8(0x2B) | R8(0x2C) << 8 | R8(0x2D) << 16)); // not in the cartridge
    LdyImm(0x00);
    LdaLongY(0x2B);
    Cmp(0xFF);
    if (Z()) goto CODE_209AEE;
    Sta(0x0E);
    Iny();
    LdaLongY(0x2B);
    Sta(0x0F);
    Iny();
    LdaLongY(0x2B);
    Sta(0x0706);
    Iny();
    Tya();
    Clc();
    AdcM(Ram::Level_LevelDataPtrLo);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_LevelDataPtrHi);
    Adc(0x00);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(0x0E);
    And(0xE0);
    Cmp(0xE0);
    if (!Z()) goto CODE_209AD5;
    CODE_23BED4();
    goto CODE_209AA5;
CODE_209AD5:
    CODE_209B2A();
    Lda(0x0706);
    And(0xF0);
    if (Z()) goto CODE_209AE7;
    SMB3_LoadResizableObjects_Main();
    goto CODE_209AA5;
CODE_209AE7:
    SMB3_LoadStaticObjects_Main();
    goto CODE_209AA5;
CODE_209AEE:
    Lda(Ram::Level_Layer2BGFromHeader);
    if (Z()) goto CODE_209B19;
    SMB3_BufferBGTilemap_Main();
    Lda(0x034F);
    if (Z()) goto CODE_209B08;
    Lda(0x0216);
    Sta(0x0218);
    Lda(0x0217);
    Sta(0x0219);
CODE_209B08:
    Lda(Ram::Level_Layer2BGFromHeader);
    Cmp(0x03);
    if (Z()) goto CODE_209B13;
    Cmp(0x24);
    if (!Z()) goto CODE_209B19;
CODE_209B13:
    Stz(0x0218);
    Stz(0x0219);
CODE_209B19:
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x07);
    if (!Z()) return;
    Stz(Ram::Level_TimerHundreds);
    Stz(Ram::Level_TimerTens);
    Stz(Ram::Level_TimerOnes);
}

// CODE_209B2A ($209B65; line 3037): an object's position -- $0700 its
// offset in the screen's rows (row << 4 | column), [$2E] the layout row
// block it lands in, $04/$05 that block's page.
void LevelLoader::CODE_209B2A() {
    Lda(0x0E);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x06);
    Lda(0x0F);
    And(0x0F);
    OraM(0x06);
    Sta(0x0700);
    Lda(0x0F);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_209B57;
    Txa();
    Lsr();
    Tax();
    Lda(kDATA_21823C + x);
    Sta(0x2E);
    Lda(kDATA_21824C + x);
    Sta(0x2F);
    goto CODE_209B77;
CODE_209B57:
    Cpx(0x1E);
    if (!Z()) goto CODE_209B5D;
    Dex();
    Dex(); // CODE_209B5C
CODE_209B5D:
    LdaImm(0x7E);
    Sta(0x0030);
    Lda(kDATA_218200 + x);
    Sta(0x2E);
    Lda(kDATA_218200 + 1 + x);
    Sta(0x2F);
    Ina();
    Sta(0x04);
    Lda(0x0E);
    And(0x10);
    if (Z()) goto CODE_209B77;
    IncM(0x2F);
CODE_209B77:
    Lda(0x2F);
    Sta(0x05);
}

// SMB3_LoadResizableObjects_Main ($209C40; line 3147): the tileset's
// handler, which dispatches again on the object's type.
void LevelLoader::SMB3_LoadResizableObjects_Main() {
    Lda(Ram::Global_TilesetFromHeader);
    switch (ExecutePtrLong(kDATA_209C0C)) {
        case 0x00: Untranslated("SMB3_ProcessOverworldResizableObjects_Main (the map is not a level)");
        case 0x01: SMB3_ProcessConstructedPlainResizableObjects_Main(); return;
        case 0x02: SMB3_ProcessFortressAndCastleResizableObjects_Main(); return;
        case 0x03: SMB3_ProcessGrassyPlainResizableObjects_Main(); return;
        case 0x04: SMB3_ProcessSkyPlainResizableObjects_Main(); return;
        case 0x05: SMB3_ProcessPipeLevelResizableObjects_Main(); return;
        case 0x06: SMB3_ProcessUnderwaterAndSnowyPlainResizableObjects_Main(); return;
        case 0x07: SMB3_ProcessToadHouseResizableObjects_Main(); return;
        case 0x08: SMB3_ProcessPyramidAndPrisonResizableObjects_Main(); return;
        case 0x09: SMB3_ProcessDesertResizableObjects_Main(); return;
        case 0x0A: SMB3_ProcessAirshipAndTankResizableObjects_Main(); return;
        case 0x0B: SMB3_ProcessGiantLevelResizableObjects_Main(); return;
        case 0x0C: SMB3_ProcessSnowySkyPlainResizableObjects_Main(); return;
        case 0x0D: SMB3_ProcessSnowyCloudLevelResizableObjects_Main(); return;
        case 0x0E: SMB3_ProcessUndergroundAndBonusRoomResizableObjects_Main(); return;
        case 0x0F: case 0x10: case 0x11: SMB3_ProcessSpadeLevelIntroResizableObjects_Main(); return;
        case 0x12: SMB3_ProcessBattleModeResizableObjects_Main(); return;
        default: DispatchOverrun("DATA_209C0C", a);
    }
}

// SMB3_LoadStaticObjects_Main ($209C80; line 3176).
void LevelLoader::SMB3_LoadStaticObjects_Main() {
    Lda(Ram::Global_TilesetFromHeader);
    switch (ExecutePtrLong(kDATA_209C4C)) {
        case 0x00: Untranslated("SMB3_ProcessOverworldStaticObjects_Main (the map is not a level)");
        case 0x01: CODE_2489EA(); return;
        case 0x02: CODE_26895F(); return;
        case 0x03: CODE_24AEF3(); return;
        case 0x04: CODE_24E75A(); return;
        case 0x05: CODE_25B126(); return;
        case 0x06: case 0x07: case 0x08: CODE_2589FD(); return;
        case 0x09: CODE_25D617(); return;
        case 0x0A: CODE_26B113(); return;
        case 0x0B: CODE_25B126(); return;
        case 0x0C: CODE_24E75A(); return;
        case 0x0D: CODE_25B126(); return;
        case 0x0E: CODE_24AEF3(); return;
        case 0x0F: case 0x10: case 0x11: CODE_23914A(); return;
        case 0x12: CODE_23A5E8(); return;
        default: DispatchOverrun("DATA_209C4C", a);
    }
}

// SMB3_GetRand_Main ($22E103; line 101624): the LFSR (Game::GetRand's).
void LevelLoader::SMB3_GetRand_Main() {
    Lda(Ram::Global_RandomByte01);
    And(0x02);
    Sta(0x00);
    Lda(Ram::Global_RandomByte02);
    And(0x02);
    EorM(0x00);
    Clc();
    if (!Z()) Sec();
    for (uint32_t address = Ram::Global_RandomByte01; address <= Ram::Global_RandomByte0A; ++address) {
        RorM(address);
    }
}

// CODE_209809 ($209844; line 2948): A into column X of the layout's 15
// rows ($1B0 apart), 0 into the attribute plane's, then INX. DB = $7E
// inside (PHY / PHB ... PLB / PLY).
void LevelLoader::CODE_209809() {
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E2000 + row * 0x1B0 + x, a);
    }
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E4000 + row * 0x1B0 + x, 0x00);
    }
    Inx();
    // PLY leaves N/Z from Y.
    SetNZx(y);
}

// CODE_20986D ($2098A8; line 2991): the same, $C0 further on, no INX.
void LevelLoader::CODE_20986D() {
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E20C0 + row * 0x1B0 + x, a);
    }
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E40C0 + row * 0x1B0 + x, 0x00);
    }
    SetNZx(y);
}

void LevelLoader::SMB3_BufferBGTilemap_Main() {
    // JSL SMB3_BufferBGTilemap_Main ($2A8DB6): M3 Unit 2's class, with the
    // registers as they are here and this unit's I/O trace.
    if (skipBg_) {
        return;
    }
    BGTilemapBuffer buffer(bus_);
    buffer.SetIoHook(ioHook_, ioContext_);
    try {
        buffer.Run(a, static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    } catch (const BGTilemapBuffer::NotTranslated& e) {
        throw NotTranslated{e.routine};
    }
}

} // namespace Games::SMB3
