#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/BGTilemap.h"
#include "Games/SMB3/LevelLoader.h"
#include "Games/SMB3/LevelEngine.h"
#include "Games/SMB3/LevelSetup.h"
#include "Games/SMB3/Generated/Defs.h"

// The title screen (M1, Unit 1): SMB3_ProcessTitleScreen ($20B0FE) and its
// states, the screen's graphics, palettes, curtain and copyright, the logo's
// drop and shake, the palette fade and flash, and the 1P/2P/Battle menu.
// The Mario/Luigi scene's sprite engine (CODE_20BB4A) and the menu's
// walking enemies (CODE_20C565) are Unit 2's, in TitleSprites.cpp.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (Game.h, point 3). This region of bank
// $20 sits 3 bytes above its names, so CODE_20B583 is $20B586.

namespace Games::SMB3 {

namespace {

// Bank $20 tables (DB = $21 in main code, so each is read with `.l`).
constexpr uint32_t kDATA_20B0EF = 0x20B0F2;  // which title sprite each new-sprite step starts
constexpr uint32_t kDATA_20B0F5 = 0x20B0F8;  // the wait before the next one
constexpr uint32_t kDATA_20B2E0 = 0x20B2E3;  // the copyright line's tiles
constexpr uint32_t kDATA_20B425 = 0x20B428;  // Mario's input script: (frames, buttons) pairs
constexpr uint32_t kDATA_20B47D = 0x20B480;  // Luigi's
constexpr uint32_t kFlashingTitleScreen3Colors = 0x20B4D5;
constexpr uint32_t kDATA_20B76A = 0x20B76D;  // the menu's stripe image per title menu option set
constexpr uint32_t kDATA_20B798 = 0x20B79B;  // the menu cursor's Y per option
constexpr uint32_t kDATA_20B64C = 0x20B64F;  // CODE_20B646's SMB3_ExecutePtr table
constexpr uint32_t kDATA_20D2FE = 0x20D301;  // the cutscene stripe pointers
constexpr uint8_t kStripeBank20 = 0x20;      // `LDA.b #DATA_20DA7C>>16`
constexpr uint32_t kDATA_2AF1B1 = 0x2AF1B1;  // CODE_20B583's stripe image
// Bank $21 (DB = $21): per-world overworld sprite start tables.
constexpr uint32_t kOverworldSpriteInitialYPosLoDataPtrs = 0x21E3AD;
constexpr uint32_t kOverworldSpriteInitialXPosHiDataPtrs = 0x21E3BD;
constexpr uint32_t kOverworldSpriteInitialXPosLoDataPtrs = 0x21E3CD;
constexpr uint32_t kOverworldSpriteIDDataPtrs = 0x21E3DD;
// Bank $29: the palette fade's per-step component masks and deltas.
constexpr uint32_t kDATA_29CFD6 = 0x29CFD6; // eight tables, $10 bytes apart
constexpr uint32_t kDATA_29D056 = 0x29D056; // the two delta tables' addresses
constexpr uint32_t kDATA_29D07A = 0x29D07A; // one bit per fade step
constexpr uint8_t kDeltaTableBank = 0x29;   // `LDA.w #DATA_29D06A>>16`
// Bank $3C palettes.
constexpr uint32_t kSMB3TitleScreenPalette_Row01To03 = 0x3CA400;
constexpr uint32_t kTitleScreenPalette_Row04To07 = 0x3CA480;
constexpr uint32_t kSMB3_GlobalSpritePalette_Row08To0C = 0x3C8800;
constexpr uint32_t kSMB3TitleScreenPalette_Row0DTo0E = 0x3C8C00;
constexpr uint32_t kRegularMarioPalette = 0x3C88A0;
// The fade's working buffers in bank $7F.
constexpr uint32_t kFadeTargetPalette = 0x7F9400;
constexpr uint32_t kFadeMaskTable = 0x7F9600;

// The title's graphics (SMB3_LoadTitleScreenGraphics, $20A4DA): source,
// size and VRAM address of each DMA, in order. Sizes are the cartridge's
// immediates -- `Sprite_Empty1End - Sprite_Empty1` crosses a bank, and the
// ROM holds $0800 there, not the $8800 the label difference suggests. The
// first two VRAM addresses are whatever A held, which is the size just
// stored: $2000 and $3000. The listing marks the second size a retail
// glitch (it "should be #$0800"); it is kept.
struct GraphicsUpload {
    uint32_t source;
    uint16_t size;
    uint16_t vram;
};
constexpr GraphicsUpload kTitleGraphics[] = {
    {0x37C000, 0x2000, 0x2000}, // SMB3_Bank47Graphics_TitleScreen
    {0x3AB000, 0x3000, 0x3000}, // SMB3_Bank3AGraphics_BG_ToadHouse (the glitch)
    {0x3AB000, 0x0800, 0x3C00}, // the same, the right size
    {0x35B000, 0x1000, 0x4800}, // SMB3_Bank45Graphics_StatusBar
    {0x37C800, 0x0800, 0x6400}, // SMB3_Bank47Graphics_TitleScreen + $0800
    {0x30A000, 0x0800, 0x6800}, // SMB3_Bank40Graphics_Sprite_Global2
    {0x37F800, 0x0800, 0x6C00}, // SMB3_Bank47Graphics_Sprite_TitleScreen1
    {0x35F800, 0x0800, 0x7000}, // SMB3_Bank45Graphics_Sprite_Empty1
    {0x37F000, 0x0800, 0x7800}, // SMB3_Bank47Graphics_Sprite_LoadingLetters
};

} // namespace

// --- the oracle hook ---------------------------------------------------------------------

bool Game::DebugCallRoutine(uint32_t address, uint8_t a) {
    debugUntranslated_ = nullptr;
    debugHostCall_ = true;
    try {
        const bool known = DebugCallRoutineInner(address, a);
        debugHostCall_ = false;
        return known;
    } catch (const DebugHostStop&) {
        debugHostCall_ = false;
        debugUntranslated_ = debugStopName_.c_str();
        return true;
    }
}

void Game::DebugWatchLayoutWrite(void* context, uint32_t address, uint8_t) {
    Game* game = static_cast<Game*>(context);
    if (game->debugStreamLog_ == nullptr || game->debugStreamLog_->empty()) return; // (the tileset's fill)
    if ((address & 0xFF0000) != 0x7E0000 || (address & 0xFFFF) < 0x2000 || (address & 0xFFFF) >= 0x6000) return;
    game->debugLayoutWrites_->push_back({static_cast<uint32_t>(game->debugStreamLog_->size() - 1),
                                         static_cast<uint16_t>((address & 0xFFFF) - 0x2000)});
}

bool Game::DebugRunLoader(uint32_t level, uint32_t sprites, uint8_t tileset, uint8_t world) {
    for (uint32_t a : {0x12u, 0x0210u, 0x0211u, 0x13u, 0x0216u, 0x0217u, 0x23u, 0x24u, 0x25u, 0x7E3966u, 0x7E3965u, 0x7E3964u}) {
        W8(a, 0x00);
    }
    for (uint32_t a = 0x0500; a <= 0x059D; ++a) W8(a, 0x00);
    for (uint32_t a = 0; a < 0x80; ++a) W8(Ram::Level_ItemMemoryBits + a, 0x00);
    for (uint32_t a = 1; a <= 0x80; ++a) W8(Ram::Level_Player_XPosHi + a, 0x00);
    W8(Ram::Level_ShakeLayer1YOffset, 0x00);
    W8(Ram::Global_CurrentWorld, world);
    W8(Ram::Global_TilesetFromHeader, tileset);
    W8(Ram::Level_LevelDataPtrLo, static_cast<uint8_t>(level));
    W8(Ram::Level_LevelDataPtrHi, static_cast<uint8_t>(level >> 8));
    W8(Ram::Level_LevelDataPtrBank, static_cast<uint8_t>(level >> 16));
    W8(Ram::Level_SpriteDataPtrLo, static_cast<uint8_t>(sprites));
    W8(Ram::Level_SpriteDataPtrHi, static_cast<uint8_t>(sprites >> 8));
    W8(Ram::Level_SpriteDataPtrBank, static_cast<uint8_t>(sprites >> 16));
    W8(0x0414, 0x00);
    W8(0x073D, 0x00);
    DebugCallRoutine(0x209C00, tileset);
    return debugUntranslated_ == nullptr;
}

bool Game::DebugCallRoutineInner(uint32_t address, uint8_t a) {
    switch (address) {
        // M3 Unit 1: the level loader, register level (LevelLoader.h). X = 0
        // and Y = $03, as the oracle enters it.
        case 0x209C00: {
            LevelLoader loader(bus_);
            loader.SetIoHook(&Game::TraceIo, this);
            loader.SetSkipBgBuffer(debugSkipBg_);
            loader.SetDebugStreamLog(debugStreamLog_);
            debugLoaderLeft_ = debugLoaderBudget_;
            if (debugLoaderBudget_ != 0) loader.SetDebugWriteBudget(&debugLoaderLeft_);
            if (debugLayoutWrites_ != nullptr) loader.SetDebugWriteWatch(&Game::DebugWatchLayoutWrite, this);
            try {
                loader.Run(a, 0x00, R8(0x03));
            } catch (const LevelLoader::NotTranslated& e) {
                debugUntranslated_ = e.routine;
            }
            return true;
        }
        // M3 Unit 3: the level entry's register-level leaves (LevelSetup.h).
        case 0x2AF9A9: case 0x2AFA63: case 0x2A82EA: case 0x29BF84: case 0x22E134: case 0x22E2E4:
        case 0x22E338: case 0x22E3E5: case 0x22E483: case 0x22E499: case 0x22E4B1: case 0x22E4D1:
        case 0x22E4F5: case 0x22E518: case 0x22E5AC: case 0x22E64D: case 0x2AB48E: case 0x239344:
        case 0x2A841C: case 0x22E1C5: {
            LevelSetup setup(bus_);
            setup.SetIoHook(&Game::TraceIo, this);
            try {
                setup.Run(address, a, 0x00, R8(0x03));
            } catch (const LevelSetup::NotTranslated& e) {
                debugUntranslated_ = e.routine;
            }
            return true;
        }
        // M3 Unit 2: the Layer 2 background buffer, register level
        // (BGTilemap.h), entered as the oracle enters it.
        case 0x2A8DB6: {
            BGTilemapBuffer buffer(bus_);
            buffer.SetIoHook(&Game::TraceIo, this);
            try {
                buffer.Run(a, 0x00, R8(0x03));
            } catch (const BGTilemapBuffer::NotTranslated& e) {
                debugUntranslated_ = e.routine;
            }
            return true;
        }
        case 0x20A4DA: LoadTitleScreenGraphics(); return true;
        case 0x20B039: BufferInitialTitleScreenPalettes(); return true;
        case 0x20B25E: DrawCopyrightInfo(); return true;
        case 0x20B2EE: FillBackdropRows_CODE_20B2EB(); return true;
        case 0x20B328: UploadCurtainTilemap(); return true;
        case 0x20B3A5: HandleCurrentTitleScreenProcess(); return true;
        case 0x20B49D: HandleTitleScreen3PaletteAnimation(); return true;
        case 0x20B5F3: MarioScriptStep_CODE_20B5F0(); return true;
        case 0x20B628: LuigiScriptStep_CODE_20B625(); return true;
        case 0x20B649: TitleSequencer_CODE_20B646(); return true;
        case 0x20B70E: BackdropToFixedColour_CODE_20B70B(); return true;
        case 0x20BB4D: TitleSprites_CODE_20BB4A(); return true;
        case 0x20C520: MenuSprites_CODE_20C51D(); return true;
        case 0x22E65F: BufferTitlePaletteRows_CODE_22E65F(); return true;
        case 0x29CDE5: BufferTitleScreenSpritePalettes(); return true;
        case 0x29CF62: BufferTitleScreenPalettes(); return true;
        case 0x29D09A: FadePalette_CODE_29D09A(); return true;
        case 0x29D1BB: FadeLogoPalette_CODE_29D1BB(); return true;
        // M2: the map load (Overworld.cpp, StatusBar.cpp, LevelGraphics.cpp).
        // The whole map load, up to its frame loop at CODE_20843B (the oracle
        // side returns there through a hook). Not with $1503 set: the music
        // upload is the SPC700's handshake, which the oracle does not model.
        case 0x2080E5: MapLoad_CODE_2080E5(); return true;
        case 0x208251: MapLoad_CODE_208251(); return true;
        // M3 Unit 3: a level's load, up to the iris (CODE_208A75/CODE_208BD5,
        // hooked on the cartridge side).
        case 0x208753: LoadLevelScreen_CODE_208753(); return true;
        // ...and the level loop's leaves.
        case 0x209D5A: ScrollColumns_CODE_209D1F(); return true;
        case 0x20A07B: LevelTileAnimations(); return true;
        case 0x20A0C6: TankLevelTileAnimations(); return true;
        case 0x29EB42: BufferSpriteListData(); return true;
        case 0x209610: UploadStripeImageIndex_CODE_2095D5(a); return true;
        case 0x2095B9: World8Stripe_CODE_20957E(); return true;
        case 0x209683: SetMap16TileAttributeDataTable(); return true;
        case 0x2097F5: ColumnFromPosition_CODE_2097BA(a); return true;
        case 0x209CC0: LoadColumns_CODE_209C85(); return true;
        case 0x20F58C: StatusBarCards_CODE_20F58D(); return true;
        case 0x238036: WorldIntroBox_CODE_238036(); return true;
        case 0x29A700: InitOverworld_CODE_29A700(); return true;
        case 0x29BD35: OverworldTileAnimations(); return true;
        case 0x29BE21: LoadOverworldLayout_CODE_29BE21(); return true;
        case 0x29C82B: LoadPalettes_CODE_29C82B(); return true;
        case 0x29E730: DrawWorldNumberOnStatusBar(); return true;
        case 0x29E766: DrawPlayerLetterOnStatusBar(); return true;
        case 0x29EAA5: StatusBar_CODE_29EAA5(); return true;
        case 0x2A8B4B: DrawMapBorders_CODE_2A8B4B(); return true;
        // M4: the level's result on the way back to the map (the oracle's
        // side returns at CODE_2080E5 through a hook).
        case 0x2090FA: ReturnToMap_CODE_2090BF(); return true;
        case 0x22E103: GetRand(); return true;  // SMB3_GetRand_Main
        case 0x00922D: SaveGame_CODE_00922D(); return true;  // SMB3_SaveGame_Main
        // M8: the ending's non-waiting pieces (Ending.cpp) and the roll
        // call's VBlank uploads (VBlank.cpp). The two setups end where the
        // flows first wait (CODE_20C7B8 / CODE_20CDFA / CODE_20CE85, hooked on
        // the cartridge side).
        case 0x20C621: Part1OfEndingSetup_20C621(); return true;
        case 0x20C7CA: EndingFrame_CODE_20C7C7(); return true;
        case 0x20CBA1: RollcallSetup_20CBA1(); return true;
        case 0x20CE52: RollcallTheEndSetup_20CE52(); return true;
        case 0x20D0BA: RollcallFrame_CODE_20D0B7(); return true;
        case 0x20D162: RollcallDrawSprites_20D162(); return true;
        case 0x20D206: RollcallLoadLayer2BG_20D206(); return true;
        case 0x20CEAE: DrawTheEnd_CODE_20CEAB(); return true;
        case 0x2AFE63: DrawPushStartText(); return true;
        case 0x20B09A: ClearPalettes_CODE_20B097(); return true;
        case 0x29CE10: BackdropToFixedColour_CODE_29CE10(); return true;
        case 0x29CE95: RollcallPalettes_CODE_29CE95(); return true;
        case 0x29CFB6: TheEndPalette_CODE_29CFB6(); return true;
        case 0x29D232: FadeRows_CODE_29D232(); return true;
        case 0x20CF69: RollcallTilemap_CODE_20CF66(); return true;
        case 0x20CFDC: RollcallGraphics_CODE_20CFD9(); return true;
        // M4: the level engine, register level (LevelEngine.h): any of its
        // routines, entered as the oracle enters them.
        default: {
            LevelEngine engine(bus_);
            engine.SetIoHook(&Game::TraceIo, this);
            engine.SetWaitHook(&Game::EngineWait, this);
            engine.SetHostHook(&Game::EngineHostCall, this);
            try {
                const uint8_t ex = debugEntryX_ < 0 ? 0x00 : static_cast<uint8_t>(debugEntryX_);
                const uint8_t ey = debugEntryY_ < 0 ? R8(0x03) : static_cast<uint8_t>(debugEntryY_);
                debugEntryX_ = debugEntryY_ = -1;
                if (engine.Run(address, a, ex, ey)) return true;
            } catch (const LevelEngine::NotTranslated& e) {
                debugUntranslated_ = e.routine;
                return true;
            }
            return false;
        }
    }
}

// --- SMB3_ProcessTitleScreen ($20B0FE; listing line 101414) --------------------------

void Game::ProcessTitleScreen() {
    W8(Ram::Global_MainScreenLayersMirror, 0x11);
    W8(Ram::Global_SubScreenLayersMirror, 0x02);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    WaitForVBlankDuringCutscene();
    LoadTitleScreenGraphics();
    CheckWhichControllersArePluggedIn();

    for (;;) {
        // CODE_20B117: (re)start the title.
        ResetSpriteOAM();
        W8(Ram::Global_ScratchRAM00, 0x5C);
        W8(Ram::Global_ScratchRAM01, 0x00);
        ClearStripesAndVram_CODE_20FA0B();
        // CODE_20B126: `STZ $00,x` for X = $F5 down to 1. The listing marks
        // the retail glitch: this also clears the INIDISP mirror ($16), so
        // the force blank CODE_20FA0B just set is dropped at the next NMI.
        // (And $1C, the "someone is waiting" flag.) Kept.
        for (uint32_t x = 0xF5; x != 0; --x) {
            W8(x, 0x00);
        }
        for (int x = 0x15; x >= 0; --x) {
            W8(0x0510 + static_cast<uint32_t>(x), 0x00);
        }
        W8(Ram::Level_Player_MariosLives, 0x04);
        W8(Ram::Level_Player_LuigisLives, 0x04);
        W8(Ram::Global_TwoPlayerGameFlag, 0x00);
        W8(Ram::Level_Player_CurrentCharacter, 0x00);
        const uint8_t options = R8(Ram::Global_DisplayTitleScreenMenuOptionsIndex);
        if (!(options & 0x80)) {
            W8(Ram::Global_TwoPlayerGameFlag, static_cast<uint8_t>(options - 1));
        }
        // CODE_20B14B
        W8(Ram::TitleScreen_NewSpriteIndex, 0xFF);
        W8(Ram::TitleScreen_Mario_YPosLo, 0xA0);
        W8(Ram::TitleScreen_Luigi_YPosLo, 0xA0);
        W8(Ram::TitleScreen_Mario_XPosLo, 0xF0);
        W8(Ram::TitleScreen_Luigi_XPosLo, 0x00);
        W8(Ram::TitleScreen_Mario_GFXSet, 0x01);
        W8(Ram::TitleScreen_Luigi_GFXSet, 0x01);
        W8(Ram::Global_RandomByte01, 0x88);
        W8(0x7F0000, 0x00);
        W8(0x7F0001, 0x00);
        W8(Ram::Global_FixedColorData1Mirror, 0x20);
        W8(Ram::Global_FixedColorData2Mirror, 0x40);
        W8(Ram::Global_FixedColorData3Mirror, 0x80);
        FillBackdropRows_CODE_20B2EB();
        // Stripe image $1D (the logo's frame), uploaded now rather than in
        // VBlank.
        W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + 0x3A));
        W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + 0x3B));
        W8(Ram::Global_StripeImageDataBank, kStripeBank20);
        UploadStripeImage();
        UploadCurtainTilemap();
        BufferInitialTitleScreenPalettes();
        BufferTitleScreenSpritePalettes();
        W8(0x28, 0x1E);
        // USA: the `else` of the PAL ifdef.
        W8(Ram::TitleScreen_WaitBeforeMovingCurtainUpTimer, 0x35);

        // CODE_20B1AA: the fade in, then $35 frames before the curtain.
        for (;;) {
            WaitForVBlankDuringCutscene();
            // CODE_20B1AD: brightness up one step a frame until bit 4.
            for (;;) {
                W8(Ram::Global_ScreenDisplayRegisterMirror,
                   static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) + 1));
                if (R8(Ram::Global_ScreenDisplayRegisterMirror) & 0x10) {
                    break;
                }
                WaitForVBlankDuringCutscene();
                // (The PAL arm re-sends the title music here.)
            }
            // CODE_20B1BA
            W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
            if ((R8(Ram::Global_ControllerPress1P1) | R8(Ram::Global_ControllerPress1P2)) & (Joy::Start >> 8)) {
                if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
                    ExitToShell();
                }
                // CODE_20B1D0
                if (R8(Ram::TitleScreen_CurrentState) != 0x06) {
                    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Correct));
                }
                W8(Ram::TitleScreen_CurrentState, 0x06);
                // `BEQ CODE_20B1FD` right after `LDA #$06`: never taken, so
                // this falls into the X/Y checks and the curtain timer.
            }
            ExitIfXOrYHeld_CODE_20B1E1();
            // CODE_20B1F9
            const uint8_t timer = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeMovingCurtainUpTimer) - 1);
            W8(Ram::TitleScreen_WaitBeforeMovingCurtainUpTimer, timer);
            if (timer & 0x80) {
                break;
            }
        }

        // CODE_20B1FD: the title's frame loop.
        bool restart = false;
        for (;;) {
            WaitForVBlankDuringCutscene();
            const uint8_t x = R8(Ram::TitleScreen_NewSpriteIndex);
            if (x < 0x06) {
                const uint8_t wait = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeSpawningNextSpriteTimer) - 1);
                W8(Ram::TitleScreen_WaitBeforeSpawningNextSpriteTimer, wait);
                if (wait == 0) {
                    W8(Ram::TitleScreen_WaitBeforeSpawningNextSpriteTimer, R8(kDATA_20B0F5 + x));
                    const uint8_t y = R8(kDATA_20B0EF + x);
                    W8(Ram::TitleScreen_Sprite_CurrentState + y, 0x01);
                    W8(Ram::TitleScreen_NewSpriteIndex, static_cast<uint8_t>(x + 1));
                }
            }
            // CODE_20B21C
            HandleCurrentTitleScreenProcess();
            if (R8(Ram::TitleScreen_ResetTitleScreenFlag) != 0) {
                // CODE_20B223: the menu timed out -- fade out, then restart
                // the title, or leave if this is SMAS's attract demo.
                for (;;) {
                    const uint8_t b = static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1);
                    W8(Ram::Global_ScreenDisplayRegisterMirror, b);
                    if (b & 0x80) {
                        break;
                    }
                    WaitForVBlankDuringCutscene();
                }
                if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
                    ExitToShell(); // SMAS_CopyOfResetToSMASTitleScreen_Main
                }
                W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
                restart = true;
                break;
            }
            // CODE_20B23D
            if (R8(Ram::TitleScreen_CurrentState) == 0x05) {
                break;
            }
        }
        if (restart) {
            continue; // JMP CODE_20B117
        }
        // A game was picked: clear $43-$C3, fade out, return.
        for (int x = 0x80; x >= 0; --x) {
            W8(Ram::Overworld_Mario_YPosLo + static_cast<uint32_t>(x), 0x00);
        }
        for (;;) { // CODE_20B24A
            const uint8_t b = static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1);
            W8(Ram::Global_ScreenDisplayRegisterMirror, b);
            if (b & 0x80) {
                break;
            }
            WaitForVBlankDuringCutscene();
        }
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
        W8(0x02D7, 0x00);
        return;
    }
}

void Game::ExitIfXOrYHeld_CODE_20B1E1() {
    // The SMAS arm's two ways back to the shell from the title: holding X
    // (the low joypad byte) or Y (the high byte's bit 6) on either pad.
    if ((R8(Ram::Global_ControllerHold2P1) | R8(Ram::Global_ControllerHold2P2)) & Joy::X) {
        ExitToShell();
    }
    if ((R8(Ram::Global_ControllerHold1P1) | R8(Ram::Global_ControllerHold1P2)) & (Joy::Y >> 8)) {
        ExitToShell();
    }
}

// --- the screen --------------------------------------------------------------------------

void Game::LoadTitleScreenGraphics() {
    // SMB3_LoadTitleScreenGraphics_Main ($20A4DA): nine DMAs through the
    // $0B/$0D/$0F helper (kTitleGraphics).
    for (const GraphicsUpload& u : kTitleGraphics) {
        W16(Ram::Global_ScratchRAM0D, static_cast<uint16_t>(u.source));
        W8(Ram::Global_ScratchRAM0F, static_cast<uint8_t>(u.source >> 16));
        W16(Ram::Global_ScratchRAM0B, u.size);
        DmaDataToVram(u.vram);
    }
}

void Game::FillBackdropRows_CODE_20B2EB() {
    // CODE_20B2EB ($20B2EE): 13 rows of 32 BG words from VRAM $1000 -- tile
    // $1562 twice, then $1563 to $156D -- the title's backdrop gradient.
    // $D8 is the VRAM address, $DA the tile word (both 16-bit).
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(0xD8, 0x1000);
    W16(0xDA, 0x1562);
    auto row = [this] { // CODE_20B30F
        const uint16_t address = R16(0xD8);
        W16(Reg::VRAMAddressLo, address);
        W16(0xD8, static_cast<uint16_t>(address + 0x0020));
        for (int x = 0x20; x != 0; --x) {
            W16(Reg::WriteToVRAMPortLo, R16(0xDA));
        }
    };
    row();
    row();
    for (int y = 0x0B; y != 0; --y) {
        W16(0xDA, static_cast<uint16_t>(R16(0xDA) + 1));
        row();
    }
}

void Game::UploadCurtainTilemap() {
    // SMB3_UploadCurtainTilemap_Main ($20B328): BG1's tilemap from VRAM $0000,
    // the curtain -- eleven pairs of 32-word rows of the pleat tiles, then
    // the hem's two rows. Each four-word group is a tile, its right half,
    // and both mirrored ($4000). $00 counts the pairs (16-bit).
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, 0x0000);
    auto rowOf = [this](uint16_t tile) {
        for (int y = 8; y != 0; --y) {
            W16(Reg::WriteToVRAMPortLo, tile);
            W16(Reg::WriteToVRAMPortLo, static_cast<uint16_t>(tile + 1));
            W16(Reg::WriteToVRAMPortLo, static_cast<uint16_t>(0x4000 | (tile + 1)));
            W16(Reg::WriteToVRAMPortLo, static_cast<uint16_t>(0x4000 | tile));
        }
    };
    W16(Ram::Global_ScratchRAM00, 0x000B);
    do {
        rowOf(0x01F0);
        rowOf(0x01F2);
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(Ram::Global_ScratchRAM00) - 1));
    } while (R16(Ram::Global_ScratchRAM00) != 0);
    rowOf(0x01F4);
    rowOf(0x01F6);
}

// A `MVN` block copy of `count` bytes (the routines load A with count - 1).
void Game::BlockMove(uint32_t source, uint32_t destination, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        W8(destination + i, R8(source + i));
        // Not in the cartridge: where each palette-mirror byte came from
        // (DebugPaletteSources) -- every palette arm copies its rows so.
        const uint32_t d = (destination + i) & 0xFFFFFF;
        if (d >= PaletteMirror::Base && d < PaletteMirror::Base + 0x200) {
            const uint32_t s = (source + i) & 0xFFFFFF;
            paletteSource_[d - PaletteMirror::Base] = (s & 0x8000) && (s >> 16) < 0x7E ? s : 0;
        }
    }
}

void Game::BufferInitialTitleScreenPalettes() {
    // SMB3_BufferInitialTitleScreenPalettes_Main ($20B039): all 256 colours
    // to 0, rows 0-7 from the title palette, then colours $00/$08/$1F/$2F
    // back to 0.
    for (uint32_t i = 0; i < 0x200; ++i) {
        W8(PaletteMirror::LowByte(0) + i, 0x00);
    }
    BlockMove(kSMB3TitleScreenPalette_Row01To03, PaletteMirror::LowByte(0), 0x80);
    W16(PaletteMirror::LowByte(0x00), 0x0000);
    W16(PaletteMirror::LowByte(0x08), 0x0000);
    W16(PaletteMirror::LowByte(0x1F), 0x0000);
    W16(PaletteMirror::LowByte(0x2F), 0x0000);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::BufferTitleScreenSpritePalettes() {
    // SMB3_BufferTitleScreenSpritePalettes_Main ($29CDE5): sprite rows
    // 8-C (the global sprite palette), D-E (the title's) and F (Mario).
    BlockMove(kSMB3_GlobalSpritePalette_Row08To0C, PaletteMirror::LowByte(0x80), 0xA0);
    BlockMove(kSMB3TitleScreenPalette_Row0DTo0E, PaletteMirror::LowByte(0xD0), 0x40);
    BlockMove(kRegularMarioPalette, PaletteMirror::LowByte(0xF0), 0x20);
}

void Game::BufferTitlePaletteRows_CODE_22E65F() {
    // CODE_22E65F ($22E65F): rows 0-F of the title palette, $100 bytes.
    BlockMove(kSMB3TitleScreenPalette_Row01To03, PaletteMirror::LowByte(0), 0x100);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::DrawCopyrightInfo() {
    // SMB3_DrawCopyrightInfo_Main ($20B25E): "(c)1988-1993 NINTENDO" as
    // sprites from OAM entry $10: DATA_20B2E0's eleven 8x8 tiles (a $00 is a
    // gap), then the four 16x16 "NINTENDO" tiles.
    W8(Ram::Global_ScratchRAM00, 0x38); // the screen X
    uint32_t y = 0x40;
    for (uint32_t i = 0; i < 0x0B; ++i) {
        const uint8_t tile = R8(kDATA_20B2E0 + i);
        if (tile & 0x80) {
            W8(OAMBuffer::Tile(0) + y, tile);
            W8(OAMBuffer::Prop(0) + y, 0x35);
            W8(OAMBuffer::XDisp(0) + y, R8(Ram::Global_ScratchRAM00));
            W8(OAMBuffer::YDisp(0) + y, 0xC8);
            W8(OAMTileSizeBuffer::Slot(0) + (y >> 2), 0x00);
            y += 4;
        }
        W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM00) + 0x08));
    }
    uint16_t position = 0xC498; // X = $98, Y = $C4
    W16(OAMBuffer::XDisp(0) + y, position);
    position = static_cast<uint16_t>(position + 0x0010);
    W16(OAMBuffer::XDisp(1) + y, position);
    position = static_cast<uint16_t>(position + 0x0010);
    W16(OAMBuffer::XDisp(2) + y, position);
    position = static_cast<uint16_t>(position + 0x0008);
    W16(OAMBuffer::XDisp(3) + y, position);
    W16(OAMBuffer::Tile(0) + y, 0x3585);
    W16(OAMBuffer::Tile(1) + y, 0x3587);
    W16(OAMBuffer::Tile(2) + y, 0x3589);
    W16(OAMBuffer::Tile(3) + y, 0x358A);
    const uint32_t slot = y >> 2;
    for (uint32_t k = 0; k < 4; ++k) {
        W8(OAMTileSizeBuffer::Slot(k) + slot, 0x02);
    }
}

// --- the states ----------------------------------------------------------------------------

void Game::HandleCurrentTitleScreenProcess() {
    // SMB3_HandleCurrentTitleScreenProcess_Main ($20B3A5).
    W8(0xBA, 0x00);
    W8(Ram::Level_Player_CurrentPowerUp, 0x00);
    switch (R8(Ram::TitleScreen_CurrentState)) {
        case 0: TitleState00_CurtainRise(); break;
        case 1: TitleState01_Scene_CODE_20B512(); break;
        case 2: TitleState02_InitMenu_CODE_20B76C(); break;
        case 3: TitleState03_Menu_CODE_20B79B(); break;
        case 4: TitleState04_StartGame_CODE_20B8DE(); break;
        case 5: break; // CODE_20B660: RTS
        case 6: TitleState06_SkipToMenu_CODE_20B583(); break;
        default:
            // State 7 is CODE_20B940, the debug mode. The SMAS arm replaced
            // the button combination that entered it with NOPs (listing line
            // ~4741), so nothing in this build reaches it.
            Stub("title state 7 (CODE_20B940, the debug mode; unreachable in SMAS)", "never");
            break;
    }
}

void Game::TitleState00_CurtainRise() {
    // SMB3_TitleScreenState00_CurtainRise_Main ($20B3C0): Layer 1 up two
    // lines a frame (the low byte only) until $D0. At $4E the players are
    // released onto the stage.
    for (int y = 1; y >= 0; --y) {
        const uint8_t v = static_cast<uint8_t>(R8(0x0216) + 1);
        W8(0x0216, v);
        if (v == 0xD0) {
            // CODE_20B418
            W8(Ram::Level_Player_CurrentPose, 0x02);
            W8(0xBD, 0x02);
            W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
            W8(Ram::TitleScreen_Player_HoldInPlaceFlag, 0x00);
            return;
        }
        if (v == 0x4E) {
            W8(Ram::TitleScreen_Player_HoldInPlaceFlag, 0x40);
            W8(0x0512, 0x40);
        }
    }
    if (R8(Ram::TitleScreen_Player_HoldInPlaceFlag) != 0) {
        TitleSprites_CODE_20BB4A();
    }
    SkipToMenuOnStart();
    ExitIfXOrYHeld_CODE_20B1E1();
}

void Game::SkipToMenuOnStart() {
    // Start on the curtain or the scene: in SMAS's attract demo, leave;
    // otherwise go straight to the menu (state 6), with a chime unless
    // already on the way.
    if ((R8(Ram::Global_ControllerPress1P1) | R8(Ram::Global_ControllerPress1P2)) & (Joy::Start >> 8)) {
        if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
            ExitToShell();
        }
        if (R8(Ram::TitleScreen_CurrentState) != 0x06) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Correct));
        }
        W8(Ram::TitleScreen_CurrentState, 0x06);
    }
}

void Game::TitleState01_Scene_CODE_20B512() {
    // CODE_20B512 ($20B515): each brother's input script steps when its timer
    // wraps, the logo/shake/fade sequencer runs, then the sprites.
    const uint8_t marioTimer = static_cast<uint8_t>(R8(Ram::TitleScreen_Mario_ScriptTimer) - 1);
    W8(Ram::TitleScreen_Mario_ScriptTimer, marioTimer);
    if (marioTimer == 0xFF) {
        MarioScriptStep_CODE_20B5F0();
    }
    const uint8_t luigiTimer = static_cast<uint8_t>(R8(Ram::TitleScreen_Luigi_ScriptTimer) - 1);
    W8(Ram::TitleScreen_Luigi_ScriptTimer, luigiTimer);
    if (luigiTimer == 0xFF) {
        LuigiScriptStep_CODE_20B625();
    }
    // CODE_20B528: this frame's held buttons become last frame's.
    W8(0xB8, R8(0xB6));
    W8(0xB9, R8(0xB7));
    TitleSequencer_CODE_20B646();
    TitleSprites_CODE_20BB4A();
    if (R8(Ram::TitleScreen_Enable3PaletteAnimationFlag) != 0) {
        HandleTitleScreen3PaletteAnimation();
    }
    // CODE_20B53D
    if ((R8(Ram::Global_ControllerPress1P1) | R8(Ram::Global_ControllerPress1P2)) & (Joy::Start >> 8)) {
        if (R8(Ram::TitleScreen_UnknownFlag) != 0) {
            // CODE_20B564
            W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
            W8(0x28, 0x01);
        } else {
            if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
                ExitToShell();
            }
            if (R8(Ram::TitleScreen_CurrentState) != 0x06) {
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Correct));
            }
            W8(Ram::TitleScreen_CurrentState, 0x06);
        }
    }
    ExitIfXOrYHeld_CODE_20B1E1(); // CODE_20B56A
}

void Game::MarioScriptStep_CODE_20B5F0() {
    // CODE_20B5F0 ($20B5F3): the next (frames, buttons) pair of Mario's
    // script into his timer and $B6/$BA; $FF sets the sequencer ($BC) from
    // the next byte instead, and $FE ends the scene (state 2).
    W8(0xB6, 0x00);
    W8(0xBA, 0x00);
    const uint8_t x = R8(Ram::TitleScreen_Mario_ScriptIndex);
    const uint8_t a = R8(kDATA_20B425 + x);
    if (a == 0xFF) {
        W8(0xBC, R8(kDATA_20B425 + static_cast<uint8_t>(x + 1)));
        W8(Ram::TitleScreen_Mario_ScriptIndex, static_cast<uint8_t>(x + 2));
        W8(Ram::TitleScreen_Mario_ScriptTimer, 0x00);
        return;
    }
    if (a == 0xFE) {
        W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
        W8(Ram::TitleScreen_Mario_ScriptIndex, 0x00);
        return;
    }
    W8(Ram::TitleScreen_Mario_ScriptTimer, a);
    const uint8_t buttons = R8(kDATA_20B425 + static_cast<uint8_t>(x + 1));
    W8(0xB6, buttons);
    W8(0xBA, buttons);
    W8(Ram::TitleScreen_Mario_ScriptIndex, static_cast<uint8_t>(x + 2));
}

void Game::LuigiScriptStep_CODE_20B625() {
    // CODE_20B625 ($20B628): Luigi's script; $FF rewinds it.
    W8(0xB7, 0x00);
    W8(0xBB, 0x00);
    const uint8_t x = R8(Ram::TitleScreen_Luigi_ScriptIndex);
    const uint8_t a = R8(kDATA_20B47D + x);
    if (a == 0xFF) {
        W8(Ram::TitleScreen_Luigi_ScriptIndex, 0x00);
        return;
    }
    W8(Ram::TitleScreen_Luigi_ScriptTimer, a);
    const uint8_t buttons = R8(kDATA_20B47D + static_cast<uint8_t>(x + 1));
    W8(0xB7, buttons);
    W8(0xBB, buttons);
    W8(Ram::TitleScreen_Luigi_ScriptIndex, static_cast<uint8_t>(x + 2));
}

void Game::TitleSequencer_CODE_20B646() {
    // CODE_20B646 ($20B649): DATA_20B64C, by $BC, through SMB3_ExecutePtr.
    ExecutePtrAbsoluteScratch(kDATA_20B64C, R8(0xBC));
    switch (R8(0xBC)) {
        case 2: { // CODE_20B661: the logo, one stripe image a frame ($BD = $03-$1C)
            W8(0x28, R8(0xBD));
            const uint8_t next = static_cast<uint8_t>(R8(0xBD) + 1);
            W8(0xBD, next);
            if (next == 0x1D) {
                W8(0xBC, 0x00);
                for (uint32_t x = 0x08; x != 0x20; x += 2) {
                    W16(PaletteMirror::LowByte(0) + x, 0x0000);
                }
                W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
            }
            break;
        }
        case 3: { // CODE_20B688: the logo drops, five lines a frame, to 0
            for (int y = 4; y >= 0; --y) {
                const uint8_t v = static_cast<uint8_t>(R8(0x0216) - 1);
                W8(0x0216, v);
                if (v == 0) {
                    W8(Ram::TitleScreen_ShakeLayer1Timer, 0x10);
                    W8(0xBC, static_cast<uint8_t>(R8(0xBC) + 1));
                    break;
                }
            }
            break;
        }
        case 4: // CODE_20B69D: the shake, up two lines
            W16(0x0216, static_cast<uint16_t>(R16(0x0216) - 0x0002));
            W8(0xBC, static_cast<uint8_t>(R8(0xBC) + 1));
            break;
        case 5: { // CODE_20B6AE: and down two, $10 times
            W16(0x0216, static_cast<uint16_t>(R16(0x0216) + 0x0002));
            W8(0xBC, static_cast<uint8_t>(R8(0xBC) - 1));
            const uint8_t t = static_cast<uint8_t>(R8(Ram::TitleScreen_ShakeLayer1Timer) - 1);
            W8(Ram::TitleScreen_ShakeLayer1Timer, t);
            if (t & 0x80) {
                W8(0xBC, static_cast<uint8_t>(R8(0xBC) + 2));
                W8(0xBD, 0x03);
                W8(Ram::TitleScreen_WaitBeforeDroppingSpritesTimer, 0x02);
            }
            break;
        }
        case 6: { // CODE_20B6CF: then the fade to the title's colours starts
            const uint8_t t = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeDroppingSpritesTimer) - 1);
            W8(Ram::TitleScreen_WaitBeforeDroppingSpritesTimer, t);
            if (t & 0x80) {
                W8(Ram::TitleScreen_NewSpriteIndex, 0x00);
                W8(Ram::TitleScreen_WaitBeforeSpawningNextSpriteTimer, 0x01);
                W8(0xBC, static_cast<uint8_t>(R8(0xBC) + 1));
                W8(Ram::TitleScreen_3PaletteAnimationFrameCounter, 0x16);
                BufferTitleScreenPalettes();
                W8(0x02B3, 0x00);
            }
            break;
        }
        case 7: // CODE_20B6E7: one fade step a frame, until the second pass ends
            W16(PaletteMirror::LowByte(0), R16(0x7F0000));
            FadePalette_CODE_29D09A();
            FadeLogoPalette_CODE_29D1BB();
            if (R8(0x02B3) == 0x02) {
                W8(0xBC, 0x00);
                W8(Ram::TitleScreen_Enable3PaletteAnimationFlag, 0x01);
            }
            BackdropToFixedColour_CODE_20B70B();
            break;
        case 8: { // CODE_20B74F: the menu's stripe image
            uint8_t a = 0x01;
            const uint8_t options = R8(Ram::Global_DisplayTitleScreenMenuOptionsIndex);
            if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) == 0 && !(options & 0x80)) {
                a = R8(kDATA_20B76A + static_cast<uint8_t>(options - 1));
            }
            W8(0x28, a);
            W8(0xBC, static_cast<uint8_t>(R8(0xBC) + 1));
            break;
        }
        default: // 0, 1, 9: CODE_20B660, RTS
            break;
    }
}

void Game::BackdropToFixedColour_CODE_20B70B() {
    // CODE_20B70B ($20B70E): colour 0 moves to the fixed colour (so the
    // backdrop shows through colour math) and is zeroed; its old value is
    // kept at $7F0000 for the next frame. $D8/$DA/$DC hold the three
    // COLDATA bytes (16-bit stores).
    const uint16_t colour = R16(PaletteMirror::LowByte(0));
    W16(0x7F0000, colour);
    W16(0xD8, static_cast<uint16_t>((colour & 0x001F) | 0x0020));
    W16(0xDA, static_cast<uint16_t>(((colour >> 5) & 0x001F) | 0x0040));
    const uint16_t swapped = static_cast<uint16_t>((colour >> 8) | (colour << 8));
    W16(0xDC, static_cast<uint16_t>(((swapped >> 2) & 0x001F) | 0x0080));
    W16(PaletteMirror::LowByte(0), 0x0000);
    W8(Ram::Global_FixedColorData1Mirror, R8(0xD8));
    W8(Ram::Global_FixedColorData2Mirror, R8(0xDA));
    W8(Ram::Global_FixedColorData3Mirror, R8(0xDC));
}

void Game::HandleTitleScreen3PaletteAnimation() {
    // SMB3_HandleTitleScreen3PaletteAnimation_Main ($20B49D): every fifth
    // frame, the next of eight four-colour sets into colours $13-$16 (the
    // big "3").
    const uint8_t counter = static_cast<uint8_t>(R8(Ram::TitleScreen_3PaletteAnimationFrameCounter) - 1);
    W8(Ram::TitleScreen_3PaletteAnimationFrameCounter, counter);
    if (!(counter & 0x80)) {
        return;
    }
    W8(Ram::TitleScreen_3PaletteAnimationFrameCounter, 0x04);
    const uint32_t x = static_cast<uint32_t>((R8(Ram::TitleScreen_3PaletteAnimationIndex) & 0x07) << 3);
    for (uint32_t k = 0; k < 4; ++k) {
        W16(PaletteMirror::LowByte(0x13 + k), R16(kFlashingTitleScreen3Colors + x + k * 2));
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
    W8(Ram::TitleScreen_3PaletteAnimationIndex, static_cast<uint8_t>(R8(Ram::TitleScreen_3PaletteAnimationIndex) + 1));
}

void Game::TitleState02_InitMenu_CODE_20B76C() {
    // CODE_20B76C ($20B76F): the menu starts -- title sprites 1-4 are
    // stopped and sprite 0 restarted, the idle timer is set ($14 counts of
    // $3C, then $60, frames), and two sprite colours are set.
    for (uint32_t k = 1; k <= 4; ++k) {
        W8(Ram::TitleScreen_Sprite_CurrentState + k, 0x00);
    }
    W8(Ram::TitleScreen_Sprite_CurrentState, 0x01);
    W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerHi, 0x14);
    W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerLo, 0x3C);
    W16(PaletteMirror::LowByte(0x81), 0x0000);
    W16(PaletteMirror::LowByte(0x83), 0x001F);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
    W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
}

void Game::TitleState03_Menu_CODE_20B79B() {
    // CODE_20B79B ($20B79E), the SMAS arm: the 1P/2P/Battle menu.
    // (A four-button combination on pad 2 once entered the debug mode; the
    // SMAS arm leaves five NOPs where that store was.)
    // CODE_20B7A8: the idle timer; when it runs out the title restarts.
    uint8_t lo = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerLo) - 1);
    W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerLo, lo);
    if (lo == 0) {
        W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerLo, 0x60);
        const uint8_t hi = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerHi) - 1);
        W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerHi, hi);
        if (hi == 0) {
            W8(Ram::TitleScreen_ResetTitleScreenFlag, 0xFF);
        }
    }
    MenuSprites_CODE_20C51D();
    if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) == 0) {
        // CODE_20B7C4: Up, Down or Select move the cursor.
        const uint8_t press = static_cast<uint8_t>(R8(Ram::Global_ControllerPress1P1) | R8(Ram::Global_ControllerPress1P2));
        if (press & ((Joy::DPadU >> 8) | (Joy::DPadD >> 8) | (Joy::Select >> 8))) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_StepOnLevelTile));
            const uint8_t options = R8(Ram::Global_DisplayTitleScreenMenuOptionsIndex);
            if (!(options & 0x80)) {
                // Two options only (a finished-game menu): toggle.
                const uint8_t index = R8(Ram::TitleScreen_MenuSelectionIndex) == 0x02 ? static_cast<uint8_t>(options - 1)
                                                                                     : 0x02;
                W8(Ram::TitleScreen_MenuSelectionIndex, index);
            } else if (press & (Joy::Select >> 8)) {
                // CODE_20B7E9: Select wraps.
                uint8_t index = static_cast<uint8_t>(R8(Ram::TitleScreen_MenuSelectionIndex) + 1);
                W8(Ram::TitleScreen_MenuSelectionIndex, index);
                if (R8(Ram::TitleScreen_MenuSelectionIndex) == 0x03) {
                    index = 0x00;
                }
                W8(Ram::TitleScreen_MenuSelectionIndex, index);
            } else {
                // CODE_20B802: Up/Down stop at the ends, silently.
                int x = R8(Ram::TitleScreen_MenuSelectionIndex);
                if (press & (Joy::DPadU >> 8)) {
                    --x;
                    if (x < 0) {
                        x = 0;
                        W8(Ram::Global_SoundCh3, 0x00);
                    }
                } else {
                    ++x;
                    if (x == 0x03) {
                        x = 0x02;
                        W8(Ram::Global_SoundCh3, 0x00);
                    }
                }
                W8(Ram::TitleScreen_MenuSelectionIndex, static_cast<uint8_t>(x));
            }
        }
        // CODE_20B81B: the cursor, OAM entry $7C.
        const uint8_t index = R8(Ram::TitleScreen_MenuSelectionIndex);
        W8(OAMBuffer::XDisp(0x7C), 0x48);
        W8(OAMBuffer::YDisp(0x7C), R8(kDATA_20B798 + index));
        W8(OAMBuffer::Tile(0x7C), 0x4F);
        W8(OAMBuffer::Prop(0x7C), 0x20);
        W8(OAMTileSizeBuffer::Slot(0x7C), 0x00);
    }
    // CODE_20B839
    DrawCopyrightInfo();
    HandleTitleScreen3PaletteAnimation();
    // CODE_20B84D
    W8(Ram::Global_CurrentWorld, R8(Ram::Global_InitialWorld));
    bool confirm = false;
    if (R8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag) == 0 &&
        R8(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag) != 0 &&
        (R8(Ram::Global_ControllerPress1P2) & (Joy::Start >> 8))) {
        // Only pad 2 plugged in: Start on pad 2 works, but not for 1P.
        if (R8(Ram::TitleScreen_MenuSelectionIndex) == 0) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Wrong));
            return;
        }
        confirm = true;
    } else if ((R8(Ram::Global_ControllerPress1P1) | R8(Ram::Global_ControllerPress1P2)) & (Joy::Start >> 8)) {
        confirm = true; // CODE_20B872
    } else {
        // The SMAS arm: X or Y leaves for the shell.
        if ((R8(Ram::Global_ControllerHold2P1) | R8(Ram::Global_ControllerHold2P2)) & 0x40) {
            ExitToShell();
        }
        if ((R8(Ram::Global_ControllerHold1P1) | R8(Ram::Global_ControllerHold1P2)) & (Joy::X | (Joy::Y >> 8))) {
            ExitToShell();
        }
        return;
    }
    // CODE_20B892: Battle Mode needs both pads.
    if (confirm && R8(Ram::TitleScreen_MenuSelectionIndex) == 0x02) {
        if (R8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag) != 0 ||
            R8(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag) != 0x02) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Wrong)); // CODE_20B8D8
            return;
        }
    }
    // CODE_20B8A7: the chime, then the chosen line blinks until $04E2 is 0.
    // (Nothing in SMAS writes $04E2 -- it is the NES game's sound-status
    // address -- so this is one blink frame.)
    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Correct));
    W8(0xBD, R8(OAMBuffer::YDisp(0x3C)));
    if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
        ExitToShell();
    }
    do { // CODE_20B8BB
        WaitForVBlankDuringCutscene();
        const uint8_t t = static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerHi) + 1);
        W8(Ram::TitleScreen_WaitBeforeRestartingTitleScreenTimerHi, t);
        W8(OAMBuffer::YDisp(0x3C), (t & 0x18) ? R8(0xBD) : 0xF8);
        HandleTitleScreen3PaletteAnimation();
    } while (R8(0x04E2) != 0);
    W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
}

void Game::TitleState04_StartGame_CODE_20B8DE() {
    // CODE_20B8DE ($20B8E1): a game was picked. The menu index becomes the
    // mode (1 = 1P, 2 = 2P, 3 = Battle); the current world's overworld
    // sprites are loaded from bank $21's per-world tables (`LDA ($0A),y`
    // reads bank $21, the data bank); both players' items are cleared.
    W8(0x0747, 0x00);
    W8(0x0748, 0x00);
    W8(Ram::TitleScreen_MenuSelectionIndex, static_cast<uint8_t>(R8(Ram::TitleScreen_MenuSelectionIndex) + 1));
    const uint8_t x = static_cast<uint8_t>(R8(Ram::Global_CurrentWorld) << 1);
    W16(0x0A, R16(kOverworldSpriteInitialYPosLoDataPtrs + x));
    W16(0x0C, R16(kOverworldSpriteInitialXPosHiDataPtrs + x));
    W16(0x0E, R16(kOverworldSpriteInitialXPosLoDataPtrs + x));
    W16(0x08, R16(kOverworldSpriteIDDataPtrs + x));
    // `(dp),y` adds Y to the full 24-bit address, crossing banks if it must.
    auto bank21 = [this](uint32_t pointer, uint32_t y) { return R8((0x210000u | R16(pointer)) + y); };
    for (int y = 8; y >= 0; --y) {
        const uint32_t uy = static_cast<uint32_t>(y);
        W8(Ram::Overworld_OWSpr_InitialYPosLo + uy, bank21(0x0A, uy));
        W8(Ram::Overworld_OWSpr_InitialXPosHi + uy, bank21(0x0C, uy));
        W8(Ram::Overworld_OWSpr_InitialXPosLo + uy, bank21(0x0E, uy));
        W8(Ram::Overworld_OWSpr_SpriteID + uy, bank21(0x08, uy));
    }
    W8(Ram::TitleScreen_CurrentState, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentState) + 1));
    for (int i = 0x44; i >= 0; i -= 2) {
        W16(IndividualPlayerData::ReserveSlots(0) + static_cast<uint32_t>(i), 0x0000);
    }
}

void Game::TitleState06_SkipToMenu_CODE_20B583() {
    // CODE_20B583 ($20B586): Start during the curtain or the scene. The
    // title's own wait (the third yield site) uploads DATA_2AF1B1 -- the
    // finished title in one stripe image -- then the palette, fixed colour,
    // backdrop and logo frame are put in their end state.
    W8(0x0216, 0x00);
    W8(0x0217, 0x00);
    W8(Ram::Global_StripeImageDataLo, static_cast<uint8_t>(kDATA_2AF1B1));
    W8(Ram::Global_StripeImageDataHi, static_cast<uint8_t>(kDATA_2AF1B1 >> 8));
    W8(Ram::Global_StripeImageDataBank, static_cast<uint8_t>(kDATA_2AF1B1 >> 16));
    SpinUntilVBlankReleases(); // CODE_20B59C
    MenuStripe_CODE_20B5DA();
    W8(0x1501, 0x06);
    BufferTitlePaletteRows_CODE_22E65F();
    BackdropToFixedColour_CODE_20B70B();
    W8(0x02B5, 0x00);
    FillBackdropRows_CODE_20B2EB();
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + 0x3A));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + 0x3B));
    W8(Ram::Global_StripeImageDataBank, kStripeBank20);
    UploadStripeImage();
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
    W8(Ram::TitleScreen_CurrentState, 0x02);
}

void Game::MenuStripe_CODE_20B5DA() {
    // CODE_20B5DA ($20B5DD), SMAS arm: the menu's stripe image (DATA_20B76A
    // for a finished game's two-option menu, else image 1), then a wait.
    uint8_t a = 0x01;
    const uint8_t options = R8(Ram::Global_DisplayTitleScreenMenuOptionsIndex);
    if (!(options & 0x80)) {
        a = R8(kDATA_20B76A + static_cast<uint8_t>(options - 1));
    }
    W8(0x28, a);
    WaitForVBlankDuringCutscene();
}

// --- the menu's walking enemies (the part that is not Unit 2's) ------------------

void Game::MenuSprites_CODE_20C51D() {
    // CODE_20C51D ($20C520): clear OAM, then each of the four title sprites:
    // state 1 starts it at the left edge; later states move and draw it
    // (CODE_20C565, TitleSprites.cpp).
    ResetSpriteOAM();
    for (int x = 3; x >= 0; --x) {
        const uint32_t ux = static_cast<uint32_t>(x);
        const uint8_t state = R8(Ram::TitleScreen_Sprite_CurrentState + ux);
        if (state == 0) {
            continue;
        }
        if (state == 1) {
            // CODE_20C537
            W8(Ram::TitleScreen_Sprite_CurrentState + ux, 0x02);
            W8(Ram::TitleScreen_Sprite_XPosHi + ux, 0xFF);
            W8(Ram::TitleScreen_Sprite_XPosLo + ux, 0xF0);
            W8(Ram::TitleScreen_Sprite_XSpeed + ux, x == 3 ? 0x12 : 0x08);
        } else {
            MenuEnemy_CODE_20C565(static_cast<uint8_t>(x));
        }
    }
}

// --- bank $29: the title's palette fade ----------------------------------------------

void Game::BufferTitleScreenPalettes() {
    // SMB3_BufferTitleScreenPalettes_Main ($29CF62): the fade's target --
    // rows 0-1 and 4-7 of the title palette -- into $7F9400; the live rows
    // 0 and 4-7 go black; two colours are patched in the target; $02B7 =
    // $FF00 makes the fade stop at colour $80's row end.
    BlockMove(kSMB3TitleScreenPalette_Row01To03, kFadeTargetPalette, 0x20);
    BlockMove(kTitleScreenPalette_Row04To07, kFadeTargetPalette + 0x80, 0x80);
    for (uint32_t x = 0; x < 0x20; x += 2) {
        W16(PaletteMirror::LowByte(0x00) + x, 0x0000);
        W16(PaletteMirror::LowByte(0x40) + x, 0x0000);
        W16(PaletteMirror::LowByte(0x50) + x, 0x0000);
        W16(PaletteMirror::LowByte(0x60) + x, 0x0000);
        W16(PaletteMirror::LowByte(0x70) + x, 0x0000);
    }
    W16(kFadeTargetPalette + 0x3E, R16(kSMB3TitleScreenPalette_Row01To03 + 0x3E));
    W16(kFadeTargetPalette + 0x5E, R16(kSMB3TitleScreenPalette_Row01To03 + 0x5E));
    W16(0x02B7, 0xFF00);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::BuildFadeMask_CODE_29D09A() {
    // The first half of CODE_29D09A: $D8-$DA points at this pass's delta
    // table (DATA_29D056 by $02B3: +1 steps, then -1 steps), $DB-$DC is this
    // step's bit (DATA_29D07A by $02B5 & $F), and the 32-word table at
    // $7F9600 -- one word per component value, nonzero when that value is
    // not due to move this step -- is built from DATA_29CFD6's eight tables
    // (the second half of each when $02B5 >= $10).
    W16(0xD8, R16(kDATA_29D056 + R16(0x02B3)));
    W16(0xDA, kDeltaTableBank); // 16-bit: $DB = 0 until the next store
    W16(0xDB, R16(kDATA_29D07A + ((R16(0x02B5) & 0x000F) << 1)));
    uint16_t x = R16(0x02B5) >= 0x0010 ? 2 : 0;
    for (uint16_t y = 0; y != 0x0008; y = static_cast<uint16_t>(y + 2)) {
        const uint16_t mask = R16(0xDB);
        for (uint32_t t = 0; t < 8; ++t) {
            W16(kFadeMaskTable + t * 8 + y, static_cast<uint16_t>(R16(kDATA_29CFD6 + t * 0x10 + x) & mask));
        }
        x = static_cast<uint16_t>(x + 4);
    }
}

void Game::FadeColour(uint16_t x) {
    // CODE_29D12D / CODE_29D1C3's body for colour offset X: flag each of the
    // target colour's components whose $7F9600 entry is 0, and add
    // [$D8 + flags] -- a +/-1 on each flagged component -- to the live
    // colour. `STA $0299` is a 16-bit store, so $029A is the colour's high
    // byte and $029B stays at the 0 the routine stored at the start.
    W16(0xDB, 0x0000);
    W16(0x029F, x);
    const uint16_t target = R16(kFadeTargetPalette + x);
    W16(0x0299, target);
    if (R16(kFadeMaskTable + ((target & 0x001F) << 1)) == 0) {
        W16(0xDB, 0x0002);
    }
    if (R16(kFadeMaskTable + ((R16(0x0299) & 0x03E0) >> 4)) == 0) {
        W16(0xDB, static_cast<uint16_t>(R16(0xDB) | 0x0004));
    }
    const uint16_t blue = static_cast<uint16_t>(R16(0x029A) >> 2);
    // `LSR / LSR / ASL`: the carry the ADC below adds is bit 15 of that --
    // always 0.
    const unsigned carry = (blue & 0x8000) ? 1u : 0u;
    if (R16(kFadeMaskTable + static_cast<uint16_t>(blue << 1)) == 0) {
        W16(0xDB, static_cast<uint16_t>(R16(0xDB) | 0x0008));
    }
    const uint16_t live = R16(0x029F);
    const uint32_t delta = R24(0xD8) + R16(0xDB);
    W16(PaletteMirror::LowByte(0) + live,
        static_cast<uint16_t>(R16(PaletteMirror::LowByte(0) + live) + R16(delta) + carry));
}

void Game::FadePalette_CODE_29D09A() {
    // CODE_29D09A ($29D09A): one fade step over colour 0 and rows 4-7 (each
    // row's colour 0 skipped), stopping where $02B7 says. $02B5 counts the
    // $20 steps of a pass; at the end $02B3 flips to the other table.
    BuildFadeMask_CODE_29D09A();
    W16(0x029A, 0x0000);
    uint16_t x = 0;
    for (;;) {
        FadeColour(x); // CODE_29D12D
        x = static_cast<uint16_t>(x + 2);
        if ((x & 0xFF80) == 0) {
            x = 0x0080;
        }
        // CODE_29D189
        if (x & R16(0x02B7)) {
            break;
        }
        if (x & 0x001F) {
            continue;
        }
        x = static_cast<uint16_t>(x + 2);
        if (x == 0x0202) {
            break;
        }
    }
    // CODE_29D19C
    W16(0x02B5, static_cast<uint16_t>(R16(0x02B5) + 1));
    if (R16(0x02B5) == 0x0020) {
        W16(0x02B3, static_cast<uint16_t>(R16(0x02B3) ^ 0x0002));
        W16(0x02B5, 0x0000);
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::FadeLogoPalette_CODE_29D1BB() {
    // CODE_29D1BB ($29D1BB): the same step for row 0's colours 1-15, then
    // colours $1F and $2F, with this frame's mask.
    W16(0x029A, 0x0000);
    uint16_t x = 0x0002;
    for (;;) {
        FadeColour(x); // CODE_29D1C3
        x = static_cast<uint16_t>(x + 2);
        if (x < 0x0020) {
            continue;
        }
        if (x == 0x0020) {
            x = 0x003E;
            continue;
        }
        if (x == 0x0040) {
            x = 0x005E;
            continue;
        }
        break;
    }
}

} // namespace Games::SMB3
