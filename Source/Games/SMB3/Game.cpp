#include "Games/SMB3/Game.h"

#include <cmath>
#include <cstdio>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/Fiber.h"
#include "Core/PPU.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB3/Generated/Defs.h"

// Line numbers are Routine_Macros_SMB3.asm's. Addresses in `$xxxxxx` form
// are SMAS (USA) cartridge addresses from Tools/Smb3Index/labels.json;
// where a label's name differs, both are given (see Game.h, point 3).

namespace Games::SMB3 {

namespace {

// The waits' stripe-image pointer tables. Entry 0 of both is $1602, the
// WRAM stripe buffer (SMB3_StripeImageUploadTable).
constexpr uint32_t kDATA_228B5C = 0x228B5C; // CODE_20801F's, 3 bytes per $28
constexpr uint32_t kDATA_20D2FE = 0x20D301; // the cutscene wait's, 2 bytes per $28, bank $20

// Yields inside one wait before the watchdog speaks (~10 s at 60 Hz).
constexpr unsigned kSpinWarnFrames = 600;

} // namespace

Game::Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq) {}

// Out of line: Soup::Fiber is incomplete in the header. Destroying a
// suspended fiber abandons it without unwinding, which is exactly what a
// return to the shell needs (see Game.h).
Game::~Game() {
    if (hvSourceInstalled_) {
        ppu_.SetHVCounterSource(nullptr);
    }
    if (romPatched_) bus_.ClearRomPatches(); // the cartridge's maps again
    // And this module's reskin (E6).
    Games::DropAreaReskin(bus_, reskin_);
}

// --- WRAM and registers ------------------------------------------------------

uint8_t Game::R8(uint32_t address) const {
    return bus_.Read8(address);
}

void Game::W8(uint32_t address, uint8_t value) {
    // The I/O area as the oracle decodes it: $2000-$7FFF of banks $00-$3F
    // and $80-$BF (a stray store there is logged on both sides).
    if (registerTrace_ != nullptr && ((address >> 16) & 0x7F) < 0x40) {
        const uint16_t offset = static_cast<uint16_t>(address);
        if (offset >= 0x2000 && offset <= 0x7FFF) {
            registerTrace_->push_back({offset, value});
        }
    }
    bus_.Write8(address, value);
}

uint16_t Game::R16(uint32_t address) const {
    return static_cast<uint16_t>(bus_.Read8(address) | (bus_.Read8(address + 1) << 8));
}

// A 16-bit store: low byte first, as the 65816 does -- which matters for
// register pairs such as $2116/$2117 and the DMA registers.
void Game::W16(uint32_t address, uint16_t value) {
    W8(address, static_cast<uint8_t>(value & 0xFF));
    W8(address + 1, static_cast<uint8_t>(value >> 8));
}

uint32_t Game::R24(uint32_t address) const {
    return static_cast<uint32_t>(bus_.Read8(address) | (bus_.Read8(address + 1) << 8) |
                                 (bus_.Read8(address + 2) << 16));
}

void Game::TraceIo(void* context, uint16_t address, uint8_t value) {
    Game* game = static_cast<Game*>(context);
    if (game->registerTrace_ != nullptr) {
        game->registerTrace_->push_back({address, value});
    }
    // A unit's own $4200 write (CODE_29E29D's `LDA #$80 / STA $4200`) turns
    // the NMI on or off as WriteNmiTimen does: the waits consult nmiEnabled_.
    if (address == Reg::IRQNMIAndJoypadEnableFlags) {
        game->nmiEnabled_ = (value & 0x80) != 0;
    }
}

void Game::EngineWait(void* context) {
    Game* game = static_cast<Game*>(context);
    if (game->debugHostCall_) {
        // Under DebugCallRoutine there is no fiber to yield, and the
        // cartridge side would spin in CODE_20801F: the state stops here.
        game->debugStopName_ = "a wait for the VBlank inside a LevelEngine routine";
        throw DebugHostStop{};
    }
    game->WaitForVBlank_CODE_20801F();
}

void Game::EngineHostCall(void* context, uint32_t address) {
    Game* game = static_cast<Game*>(context);
    switch (address) {
        case 0x00922D: game->SaveGame_CODE_00922D(); return;
        // M9: routines Game already has, forwarded by Battle Mode's engine
        // (LevelEngineM9d.cpp) instead of being translated twice. None of
        // them takes a register input.
        case 0x008B47: game->UploadMusicBankLevel(); return;    // SMB3_UploadMusicBank_Level
        case 0x29C82B: game->LoadPalettes_CODE_29C82B(); return;
        case 0x29CB36: game->TilesetPalettes_CODE_29CB36(); return;
        case 0x29CB7E: game->TilesetPalettes_CODE_29CB7E(); return;
        case 0x29CBC0: game->World8Palette_CODE_29CBC0(); return;
        case 0x29CC14: game->OverworldPalettes_CODE_29CC14(); return;
        case 0x29CC7C: game->PlayerPalette_CODE_29CC7C(); return;
        case 0x29CCB6: game->BattlePalettes_CODE_29CCB6(); return;
        case 0x0080DE:  // JML SMAS_ResetToSMASTitleScreen_Main
            if (game->debugHostCall_) {
                // No fiber under DebugCallRoutine: the state stops here.
                game->debugStopName_ = "the JML back to the SMAS title (a LevelEngine call into Game)";
                throw DebugHostStop{};
            }
            game->ExitToShell();
        default: {
            char what[64];
            std::snprintf(what, sizeof what, "a LevelEngine call into Game at $%06X", address);
            game->BlockingStub(what, "a caller's bug");
        }
    }
}

void Game::SaveGame_CODE_00922D() {
    // SMB3_SaveGame_Main ($00922D; listing line 101785): this file's SMB3
    // save in SRAM -- the world (only ever forward), the cleared levels and
    // the map sprites' starting places (with it), the two players' data and
    // lives (a negative count saved as 4), $7E3971, and the two's-complement
    // checksum that makes the $104 bytes sum to zero. The caller's $00/$01
    // are saved with a 16-bit push and restored with two 8-bit pulls, so
    // they come back swapped (kept).
    const uint8_t saved00 = R8(Ram::Global_ScratchRAM00);
    const uint8_t saved01 = R8(Ram::Global_ScratchRAM01);
    W16(Ram::Global_ScratchRAM00, 0x0000);
    const uint32_t file = Smas::SRAM_SMAS_Global_SaveFileBaseOffset + R16(Smas::SRAM_SMAS_Global_SaveFileIndexLo);
    // Not in the cartridge: in a shuffled level (Randomizer.cpp) the world is
    // the content's until the level's exit puts the slot's back, and the
    // pause menu's save came first -- a world 7 fortress in world 1's slot
    // saved the file as world 7. The file records the slot's.
    const uint8_t world = RandoShownWorld();
    uint8_t a = R8(file);
    bool full = true;
    if (a & 0x80) {
        W8(file, static_cast<uint8_t>(a + 1));
    } else if (a > world) {
        full = false;  // CODE_00920B: a file already past this world keeps its map
    }
    if (full) {
        // CODE_009215.
        W8(file, world);
        for (uint32_t y = 0; y < 0x80; ++y) W8(file + 0x3C + y, R8(Ram::Overworld_LevelsClearedBits + y));
        for (uint32_t y = 0; y < 0x38; ++y) W8(file + 0x04 + y, R8(Ram::Overworld_OWSpr_InitialYPosLo + y));
        W8(file + 0x0103, R8(Ram::Global_TwoPlayerGameFlag));
    }
    // CODE_009249.
    for (uint32_t y = 0; y < 2 * 0x23; ++y) W8(file + 0xBC + y, R8(IndividualPlayerData::ReserveSlots(0) + y));
    a = R8(Ram::Level_Player_MariosLives);
    W8(file + 0x02, (a & 0x80) ? 0x04 : a);
    a = R8(Ram::Level_Player_LuigisLives);
    W8(file + 0x03, (a & 0x80) ? 0x04 : a);
    W8(file + 0x0102, R8(0x7E3971));
    uint16_t sum = 0;
    for (uint32_t i = 0; i < 0x104; ++i) sum = static_cast<uint16_t>(sum + R8(file + i));
    W16(Ram::Global_ScratchRAM00, sum);
    W16(file + 0x104, static_cast<uint16_t>(0x0000 - sum));
    if (const std::optional<Smb3MapProgress> progress = PackMapProgress()) {
        // Not in the cartridge: a pack map's progress -- its index in the
        // file's port-only block (any Enhanced Save setting), every map's
        // clears to the pack's own file (Options::mapProgressSaved).
        namespace Ex = Games::SMAS::EnhancedSave;
        const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
        W8(block + Ex::kSmb3PackMapValid, progress->map >= 0 ? 0x01 : 0x02);
        W16(block + Ex::kSmb3PackMap, static_cast<uint16_t>(progress->map));
        if (options_.mapProgressSaved) options_.mapProgressSaved(*progress);
    }
    if (options_.enhancedSave) {
        // Not in the cartridge (Options::enhancedSave): both players'
        // power-ups, in the file's port-only block rather than the vanilla
        // slot, for UnpackSaveBuffer_CODE_2081B5 to put back.
        namespace Ex = Games::SMAS::EnhancedSave;
        const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
        W8(block + Ex::kSmb3Valid, 0x01);
        W8(block + Ex::kSmb3PowerUp + 0, R8(0x0747));
        W8(block + Ex::kSmb3PowerUp + 1, R8(0x0748));
        // And every world's clears (Overworld.cpp): this world's as the map
        // stands now, the others' as they were left. (A pack map's are its own.)
        if (!foreign_ && packMap_ < 0) {
            WorldClearsLoad();
            WorldClearsKeep();
            WorldClearsWrite();
        } else if (!foreign_ && worldClearsLoaded_) {
            WorldClearsWrite(); // (the ones a pack map was left for, EnterPackMap kept)
        }
    }
    W8(0x7FFF03, 0x00);
    W8(Ram::Global_ScratchRAM01, saved00);
    W8(Ram::Global_ScratchRAM00, saved01);
}

void Game::WriteNmiTimen(uint8_t value) {
    W8(Reg::IRQNMIAndJoypadEnableFlags, value);
    nmiEnabled_ = (value & 0x80) != 0;
}

// --- host side ---------------------------------------------------------------

void Game::Init(Entry entry) {
    entry_ = entry;
    exitToShellRequested_ = false;
    nmiEnabled_ = false;
    worldClearsLoaded_ = false; // Enhanced Save's every-world clears: read the file again
    clearsWorld_ = -1;
    // The Podoboo's `$2137` latch / `$213C & 7` (NorSpr09E_Podoboo_Status02,
    // $298010) is the game's only H/V counter read. A translated port has no
    // beam position, so the counters report a stand-in derived from the
    // frame counter (plan 2.5, user decision 2026-09-24): reproducible from
    // run to run, varying from frame to frame, and masked out of compares.
    // 13 is odd, so `h & 7` walks through all eight values as the frame
    // counter advances. Nothing in SMB3 reads the V counter.
    ppu_.SetHVCounterSource([this](uint16_t& h, uint16_t& v) {
        h = static_cast<uint16_t>((bus_.Read8(Ram::Global_FrameCounter) * 13u) % 340u);
        v = 0;
    });
    hvSourceInstalled_ = true;
    fiber_ = std::make_unique<Soup::Fiber>([this] { FiberMain(); });
}

void Game::RunFrame() {
    if (!fiber_ || exitToShellRequested_) {
        return;
    }
    ++frameCount_;
    levelFrame_ = false; // not in the cartridge: set again if a level frame runs (DeathLink)
    // Not in the cartridge: the loaded area's reskin on the ROM (E6), put
    // back if another module changed it while this one was frozen (a
    // detour). With no pack, no layer: nothing happens.
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
    fiber_->Resume();
    if (exitToShellRequested_) {
        return; // the JML never reached another VBlank
    }
    // The NMI: only when the game has it enabled ($4200 bit 7).
    if (nmiEnabled_) {
        VBlankRoutine();
    }
}

bool Game::TakeExitToShellRequest() {
    // Not in the cartridge: leaving the game, the map's player's power-up
    // goes to his profile (R4 unit 6, Options::characterProfiles).
    if (exitToShellRequested_ && options_.characterProfiles && !foreign_ && profileLoaded_ &&
        R8(Ram::Global_TwoPlayerGameFlag) < 2) {
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 1;
        profileReports_.push_back({player, lookCharacter_ >= 0 ? playerPowerUpStash_ : R8(0x0747 + player)});
    }
    bool requested = exitToShellRequested_;
    exitToShellRequested_ = false;
    return requested;
}

std::size_t Game::FiberStackHighWater() const {
    return fiber_ ? fiber_->StackHighWaterBytes() : 0;
}

unsigned long long Game::FiberYields() const {
    return fiber_ ? fiber_->YieldCount() : 0;
}

// --- the fiber ---------------------------------------------------------------

void Game::FiberMain() {
    SMASSMB3Reset();
    Init_CODE_208051();
    if (entry_ == Entry::PowerOn) {
        ProcessTitleScreen();
    }
    if (entry_ == Entry::ForeignLevel) {
        ForeignEnterLevel(); // not in the cartridge: a guest (Foreign.cpp); never returns
    }
    AfterTitleScreen_CODE_2080AE();
}

void Game::SMASSMB3Reset() {
    // SMASSMB3Reset ($20A0DB; listing line 3797). The standalone prologue
    // (stack, region check, SPC engine upload, splash, RAM init, save check)
    // is on the `(!ROM_SMB3_U|!ROM_SMB3_E|!ROM_SMB3_J) != $00` arms and does
    // not exist in this build. (The copy-detection check, lines 3814-3822,
    // is deliberately not translated.)
    //
    // SMAS arm, lines 3838-3843: SEI, all interrupts and DMA off, force blank.
    WriteNmiTimen(0x00);
    W8(Reg::DMAEnable, 0x00);
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::ScreenDisplayRegister, 0x80);

    // D = $2100 (the `.b` stores are PPU registers), DB = $21.
    W8(Ram::Global_OAMSizeAndDataAreaDesignationMirror, 0x03);
    W8(Reg::OAMSizeAndDataAreaDesignation, 0x03);
    W8(Reg::BGModeAndTileSizeSetting, 0x09);
    W8(Ram::Global_BGModeAndTileSizeSettingMirror, 0x09);
    W8(Ram::Global_MosaicSizeAndBGEnableMirror, 0x00);
    W8(Reg::BG1AddressAndSize, 0x03);
    W8(Reg::BG2AddressAndSize, 0x13);
    W8(Reg::BG3AddressAndSize, 0x51);
    W8(Reg::BG4AddressAndSize, 0x00);
    W8(Reg::BG1And2TileDataDesignation, 0x22);
    W8(Reg::BG3And4TileDataDesignation, 0x05);
    W8(Reg::MainScreenLayers, 0x15);
    W8(Ram::Global_MainScreenLayersMirror, 0x15);
    W8(Reg::SubScreenLayers, 0x02);
    W8(Ram::Global_SubScreenLayersMirror, 0x02);
    W8(Reg::ColorMathInitialSettings, 0x00);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x00);
    W8(Reg::ColorMathSelectAndEnable, 0x00);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x00);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
    // USA: the `else` of the PAL overscan ifdef.
    W8(Reg::InitialScreenSettings, 0x00);
    // PLD. The sound-port bookkeeping CODE_22E677 keeps; A is still $80
    // from the last mirror store when it reaches $120D.
    W8(0x1208, 0x00);
    W8(0x1209, 0x00);
    W8(0x120E, 0x00);
    W8(0x120F, 0x00);
    W8(0x120A, 0x00);
    W8(0x120B, 0x00);
    W8(0x120D, 0x80);
    W8(0x120C, 0x01);
    // JMP CODE_208051
}

void Game::Init_CODE_208051() {
    // CODE_208051 ($208051; line 63), up to the title call.
    W8(0x7E3968, 0x1F);
    W8(0x7E3969, 0x40);
    W8(Ram::Global_LoadOverworldMusicBank, 0x01);
    W8(0x0103, 0x00);
    W8(0x7FFF03, 0x00);
    W8(StripeImageUploadTable::LowByte(0), 0xFF);
    W8(StripeImageUploadTable::HighByte(0), 0xFF);
    // `LDA.b #$001602`: asar truncates to the low byte. The bank byte ($38)
    // is left as it is.
    W8(Ram::Global_StripeImageDataLo, 0x02);
    W8(Ram::Global_StripeImageDataHi, 0x16);
    // The VBlank skips its uploads while the flag is nonzero, until the
    // first wait clears it.
    W8(Ram::Global_WaitForVBlankFlag, static_cast<uint8_t>(R8(Ram::Global_WaitForVBlankFlag) + 1));
    WriteNmiTimen(0x81);
    W8(Reg::ScreenDisplayRegister, 0x81);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x81);
    ResetSpriteOAM();
    ResetLayerPositions_CODE_20F9EC();
    W8(Ram::Global_ScratchRAM00, 0x5C);
    W8(Ram::Global_ScratchRAM01, 0x00);
    ClearStripesAndVram_CODE_20FA0B();
    W8(Ram::Global_CurrentVBlankRoutinePath, 0x20);
    W8(Ram::Global_CurrentRasterEffect, 0x20);
    W8(0x02D7, 0x01);
    // `if (!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E) == $00`: USA takes it.
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_TitleScreen));
    // JSR SMB3_ProcessTitleScreen_Main (FiberMain)
}

void Game::AfterTitleScreen_CODE_2080AE() {
    // Lines 101-104: menu index 3 is Battle Mode (BattleMode.cpp; it never
    // returns).
    if (R8(Ram::TitleScreen_MenuSelectionIndex) == 0x03) {
        BattleModeBootUp();
    }
    MainFlow(Next::Map_2080B9);
}

void Game::MainFlow(Next at) {
    // The cartridge moves between the map and a level with JMPs, which never
    // grow its stack; the port does it here, one phase at a time, each
    // returning the entry point it JMPs to (see Next in Game.h).
    for (;;) {
        switch (at) {
            case Next::Map_2080B9:
                EnterPackMap(); // not in the cartridge: a pack's map (Options::maps)
                NewGame_CODE_2080B9();
                if (std::exchange(saveForGameSelect_, false)) {
                    // Not in the cartridge: the throne room's next world is
                    // locked (Archipelago's access). Its map is set up: saved
                    // as its SAVE row would (the score went into the player's
                    // record in the throne room's end), then game select.
                    SaveGame_CODE_00922D();
                    exitToGameSelect_ = true;
                    ExitToShell();
                }
                at = Next::Map_2080E5;
                break;
            case Next::Map_2080E5:
                at = MapLoop_CODE_20843B(MapLoad_CODE_2080E5());
                break;
            case Next::Map_208251:
                at = MapLoop_CODE_20843B(MapLoad_CODE_208251());
                break;
            case Next::Map_2084A1: at = LeaveMap_CODE_2084A1(); break;
            case Next::Level_208516: at = EnterLevel_CODE_208516(); break;
            case Next::Level_208691: at = LevelFromMap_CODE_208691(); break;
            case Next::Level_208753: at = LoadLevel_CODE_208753(); break;
            case Next::Level_208F76: at = LevelDone_CODE_208F76(); break;
            case Next::Level_208F7C: at = LevelDone_CODE_208F7C(); break;
        }
    }
}

void Game::ExitToShell() {
    // JML SMAS_ResetToSMASTitleScreen_Main. The fiber is abandoned here --
    // Cartridge destroys this module after the frame -- so this never
    // returns, and nothing on the fiber's stack is unwound.
    exitToShellRequested_ = true;
    for (;;) {
        Soup::Fiber::YieldToHost();
    }
}

// --- the waits ---------------------------------------------------------------

void Game::SpinUntilVBlankReleases() {
    // `LDA #$01 / STA $1C / STZ flag / -: LDA flag / BPL - / STZ $1C / CLI`.
    // $1C tells the VBlank that someone is waiting: only then does it poll
    // the joypads, advance the RNG and set the flag's bit 7 (CODE_20F0AC).
    W8(0x1C, 0x01);
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    spinWithoutRelease_ = 0;
    while (!(R8(Ram::Global_WaitForVBlankFlag) & 0x80)) {
        Soup::Fiber::YieldToHost();
        if (++spinWithoutRelease_ == kSpinWarnFrames && !spinWarned_) {
            spinWarned_ = true;
            std::fprintf(stderr,
                         "SMB3: a VBlank wait has spun %u frames without a release (NMI %s, "
                         "VBlank path $%02X). The minigames do this legitimately.\n",
                         kSpinWarnFrames, nmiEnabled_ ? "enabled" : "disabled",
                         R8(Ram::Global_CurrentVBlankRoutinePath));
        }
    }
    W8(0x1C, 0x00);
}

void Game::IdleThroughApuUpload() {
    // SMB3_HandleSPCUploads holds the CPU in the SPC700 handshake with the
    // NMI off, for about as long as the emulated APU took to receive the
    // bank (~1 s for a level's music). The screen keeps showing what it
    // showed -- before a level, the "MARIO START!" loading letters, which
    // is what they are there for. The port's upload finishes at once, so
    // the frames are spent here, each one without a VBlank, as on the
    // console. Under DebugCallRoutine there is no fiber to yield.
    if (debugHostCall_) return;
    constexpr double kNtscFrameHz = 60.0988;
    const long frames = std::lround(apu_.SongProvider().LastUploadSeconds() * kNtscFrameHz);
    for (long i = 0; i < frames; ++i) {
        Soup::Fiber::YieldToHost();
    }
}

void Game::WaitForVBlank_CODE_20801F() {
    // CODE_20801F ($20801F; line 29): stripe image $28 from DATA_228B5C,
    // three bytes per entry, the index computed in 8 bits.
    const uint8_t s = R8(0x28);
    W8(Ram::Global_StripeImageDataLo, s);
    const uint8_t y = static_cast<uint8_t>((s << 1) + s); // ASL / CLC / ADC $36
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_228B5C + y));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_228B5C + y + 1));
    W8(Ram::Global_StripeImageDataBank, R8(kDATA_228B5C + y + 2));
    SpinUntilVBlankReleases();
    // RTS
}

void Game::WaitForVBlankDuringCutscene() {
    // SMB3_WaitForVBlankDuringCutscene_Main ($20A4B6; line 102667): two
    // bytes per entry, bank $20.
    const uint8_t x = static_cast<uint8_t>(R8(0x28) << 1);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_20D2FE + x));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_20D2FE + x + 1));
    W8(Ram::Global_StripeImageDataBank, static_cast<uint8_t>(kDATA_20D2FE >> 16));
    SpinUntilVBlankReleases();
}

// --- input and the RNG ---------------------------------------------------------

void Game::PollJoypadInputs() {
    // SMB3_PollJoypadInputs_Main ($20FB5E; listing line 11054). Both
    // controllers, each through the port SMAS's controller check picked
    // (the flags double as $4218-relative offsets); the current player's
    // B/Y/Select/Start/D-pad half also goes to ControllerHold1/Press1.
    W8(Reg::JoypadSerialPort1, 0x00);
    // Not in the cartridge: while Archipelago's box offer waits for its
    // answer, and until the buttons that gave it are let go, the pads read as
    // released (the app reads them for the answer).
    if (padMutedUntilRelease_ && R8(Reg::Joypad1Lo) == 0 && R8(Reg::Joypad1Hi) == 0 && R8(Reg::Joypad1Lo + 2) == 0 &&
        R8(Reg::Joypad1Hi + 2) == 0) {
        padMutedUntilRelease_ = false;
    }
    const bool muted = boxOffer_.pending || padMutedUntilRelease_;
    auto pad = [&](uint32_t reg) { return muted ? uint8_t{0} : R8(reg); };
    uint8_t x = R8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag);
    W8(Ram::Global_ScratchRAM00, pad(Reg::Joypad1Lo + x)); // A X L R
    W8(Ram::Global_ScratchRAM01, pad(Reg::Joypad1Hi + x)); // B Y Sel St U D L R
    uint8_t a = R8(Ram::Global_ScratchRAM00);
    W8(Ram::Global_ControllerHold2P1, a);
    W8(Ram::Global_ControllerPress2P1, static_cast<uint8_t>((a ^ R8(Ram::Global_P1CtrlDisableHi)) & a));
    W8(Ram::Global_P1CtrlDisableHi, a);
    a = R8(Ram::Global_ScratchRAM01);
    W8(Ram::Global_ControllerHold1P1, a);
    W8(Ram::Global_ControllerHold1, a);
    uint8_t press = static_cast<uint8_t>((a ^ R8(Ram::Global_P1CtrlDisableLo)) & a);
    W8(Ram::Global_ControllerPress1P1, press);
    W8(Ram::Global_ControllerPress1, press);
    W8(Ram::Global_P1CtrlDisableLo, a);

    x = R8(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag);
    W8(Ram::Global_ScratchRAM00, pad(Reg::Joypad1Lo + x));
    W8(Ram::Global_ScratchRAM01, pad(Reg::Joypad1Hi + x));
    a = R8(Ram::Global_ScratchRAM00);
    W8(Ram::Global_ControllerHold2P2, a);
    W8(Ram::Global_ControllerPress2P2, static_cast<uint8_t>((a ^ R8(Ram::Global_P2CtrlDisableHi)) & a));
    W8(Ram::Global_P2CtrlDisableHi, a);
    a = R8(Ram::Global_ScratchRAM01);
    W8(Ram::Global_ControllerHold1P2, a);
    W8(Ram::Global_ControllerPress1P2, static_cast<uint8_t>((a ^ R8(Ram::Global_P2CtrlDisableLo)) & a));
    W8(Ram::Global_P2CtrlDisableLo, a);

    // Not in the cartridge: a one-player game played as Luigi (the
    // randomizer's characters, plan §6; a guest's player count is 0) keeps
    // controller 1's -- controller 2's is pad 2's when one is plugged in.
    if (R8(Ram::Level_Player_CurrentCharacter) != 0 && R8(Ram::Global_TwoPlayerGameFlag) < 2) {
        return;
    }
    if (R8(Ram::Level_Player_CurrentCharacter) != 0) {
        W8(Ram::Global_ControllerHold1, R8(Ram::Global_ControllerHold1P2));
        W8(Ram::Global_ControllerPress1, R8(Ram::Global_ControllerPress1P2));
    }
}

void Game::CheckWhichControllersArePluggedIn() {
    // SMAS_CheckWhichControllersArePluggedIn ($0086F9, "Note: Call to SMAS
    // function"), as SMB1 and SMB2U translate it: the flags double as the
    // $4218-relative port offset each player polls (0 or 2). Soup::Input
    // doesn't model $4016/$4017 reads, so the bus's open value gives
    // "port 1 plugged in, port 2 not".
    W8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag,
       static_cast<uint8_t>(((R8(Reg::JoypadSerialPort1) & 0x01) ^ 0x01) << 1));
    W8(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag, static_cast<uint8_t>((R8(Reg::JoypadSerialPort2) & 0x01) << 1));
}

void Game::GetRand() {
    // SMB3_GetRand_Main ($22E103): the NES game's 80-bit LFSR. The feedback
    // bit is bit 1 of byte 1 XOR bit 1 of byte 2, rotated in at the top of
    // byte 1; every byte's low bit carries into the next.
    const uint8_t b1 = static_cast<uint8_t>(R8(Ram::Global_RandomByte01) & 0x02);
    W8(Ram::Global_ScratchRAM00, b1);
    bool carry = ((R8(Ram::Global_RandomByte02) & 0x02) ^ b1) != 0;
    for (uint32_t address = Ram::Global_RandomByte01; address <= Ram::Global_RandomByte0A; ++address) {
        const uint8_t v = R8(address);
        W8(address, static_cast<uint8_t>((carry ? 0x80 : 0x00) | (v >> 1)));
        carry = (v & 0x01) != 0;
    }
}

void Game::ResetSpriteOAM() {
    RandoClearGuestTags();
    apIconDrawn_ = false;
    // SMB3_ResetSpriteOAMRt_Main ($22E0A9): D = the OAM buffer, and the word
    // $F000 (X = $00, Y = $F0: off the bottom of the screen) into every
    // entry's XDisp/YDisp, 32 entries per pass, X = $180 down to $000.
    for (int x = 0x180; x >= 0; x -= 0x80) {
        for (uint32_t i = 0; i < 0x20; ++i) {
            W16(OAMBuffer::XDisp(i) + static_cast<uint32_t>(x), 0xF000);
        }
    }
}

// --- stubs -------------------------------------------------------------------

void Game::Stub(const char* name, const char* milestone) {
    std::string key = std::string(name) + " (" + milestone + ")";
    if (stubsHit_.insert(key).second) {
        std::fprintf(stderr, "SMB3 stub reached: %s\n", key.c_str());
    }
}

void Game::BlockingStub(const char* name, const char* milestone) {
    Stub(name, milestone);
    if (debugHostCall_) {
        // Under DebugCallRoutine, on the host stack: there is no fiber to
        // wait on, so the call stops here (DebugLastUntranslated names it).
        debugStopName_ = std::string(name) + " (" + milestone + ")";
        throw DebugHostStop{};
    }
    for (;;) {
        WaitForVBlank_CODE_20801F();
    }
}

} // namespace Games::SMB3
