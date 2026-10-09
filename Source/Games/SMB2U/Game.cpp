#include "Games/SMB2U/Game.h"

#include <cstdio>
#include <cstdlib>

#include "Core/Bus.h"
#include "Core/Fiber.h"
#include "Games/SMB2U/Generated/Defs.h"

// Line numbers are Routine_Macros_SMB2U.asm's. Addresses in `$xxxxxx` form
// are SMAS (USA) cartridge addresses from Tools/Smb2uIndex/labels.json;
// where a label's name differs, both are given (see Game.h, point 3).

namespace Games::SMB2U {

namespace {

// SMB2U_UpdateMode2ScreenScrollingData's three word tables, DATA_14D7BD/
// D7C3/D7C9 ($14D7BD, a shift-0 region), kept as one block because they
// are contiguous in ROM and the routine indexes them with a byte offset.
// Byte-checked against the cartridge (Tools/Smb2uIndex/explain.py).
constexpr uint8_t kMode2ScrollTables[18] = {
    0x80, 0x21, 0x80, 0x20, 0x80, 0x20, // DATA_14D7BD: dw $2180,$2080,$2080
    0x00, 0x21, 0x00, 0x20, 0x00, 0x21, // DATA_14D7C3: dw $2100,$2000,$2100
    0x00, 0x42, 0x00, 0x42, 0x00, 0x42, // DATA_14D7C9: dw $4200,$4200,$4200
};

uint16_t Mode2Word(uint16_t tableBase, uint16_t x) {
    const uint16_t o = static_cast<uint16_t>(tableBase + x);
    return static_cast<uint16_t>(kMode2ScrollTables[o] | (kMode2ScrollTables[o + 1] << 8));
}

// The four stripe-image pointer tables (manifest SMB2U_StripePtrs_*).
constexpr uint32_t kDATA_11C1D0 = 0x11C1D0; // _Global, 3-byte entries
constexpr uint32_t kDATA_119C17 = 0x119C17; // _EndingPart1And2, 2-byte, bank $11
constexpr uint32_t kDATA_11BDA6 = 0x11BDA6; // _EndingPart3, 2-byte, bank $11 (via DATA_11BDBA>>16)
constexpr uint32_t kDATA_15E000 = 0x15E000; // _TitleWarpZoneAndGameOverScreen, 3-byte

// Yields inside one wait before the watchdog speaks (~10 s at 60 Hz).
constexpr unsigned kSpinWarnFrames = 600;

} // namespace

Game::Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq) {}

// Out of line: Soup::Fiber is incomplete in the header. Destroying a
// suspended fiber abandons it without unwinding, which is exactly what a
// return to the shell needs (see Game.h).
Game::~Game() {
    // Not in the cartridge: a pack level's tables go with this module.
    if (packLevel_ && bus_.RomLayerTag(Soup::RomLayer::Level) == packLevel_->tables.get()) bus_.ClearRomPatchLayer(Soup::RomLayer::Level);
    Games::DropAreaReskin(bus_, reskin_); // and its reskin (E9)
}

// --- WRAM ------------------------------------------------------------------

uint8_t Game::R8(uint32_t address) const {
    return bus_.Read8(address);
}

void Game::W8(uint32_t address, uint8_t value) {
    bus_.Write8(address, value);
}

uint16_t Game::R16(uint32_t address) const {
    return static_cast<uint16_t>(bus_.Read8(address) | (bus_.Read8(address + 1) << 8));
}

void Game::W16(uint32_t address, uint16_t value) {
    bus_.Write8(address, static_cast<uint8_t>(value & 0xFF));
    bus_.Write8(address + 1, static_cast<uint8_t>(value >> 8));
}

void Game::WriteNmiTimen(uint8_t value) {
    bus_.Write8(Reg::IRQNMIAndJoypadEnableFlags, value);
    nmiEnabled_ = (value & 0x80) != 0;
}

// --- host side ---------------------------------------------------------------

void Game::Init(Entry entry) {
    entry_ = entry;
    exitToShellRequested_ = false;
    nmiEnabled_ = false;
    fiber_ = std::make_unique<Soup::Fiber>([this] { FiberMain(); });
}

void Game::RunFrame() {
    if (!fiber_ || exitToShellRequested_) {
        return;
    }
    ++frameCount_;
    apLevelFrame_ = false;
    // Not in the cartridge: a pack level's tables on the ROM (PackLevels.cpp),
    // put back if another module changed them while this one was frozen.
    // With no pack, no layer: nothing happens.
    Games::ApplyRomLayer(bus_, Soup::RomLayer::Level, packLevel_ ? packLevel_->tables : nullptr);
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_); // and the sublevel's reskin (E9)
    fiber_->Resume();
    if (exitToShellRequested_) {
        return; // the JML never reached another VBlank
    }
    // The NMI: only when the game has it enabled ($4200 bit 7). A wait taken
    // with NMI off therefore spins forever, as it does on the cartridge.
    if (nmiEnabled_) {
        VBlankRoutine();
    }
}

bool Game::GreenOneUpMushroom() const {
    return options_.keepExtraHearts && R8(Ram::Player_NumberOfHealthUpgrades) >= 0x02;
}

bool Game::TakeExitToShellRequest() {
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
    Reset_CODE_11803C();
    if (entry_ == Entry::PowerOn) {
        // Line 212. Called on both arms of the standalone/SMAS ifdef: the
        // SMAS build runs SMB2U's own title screen, story crawl and
        // character select (plan, open question 1).
        ProcessTitleScreen();
    }
    if (entry_ == Entry::ForeignLevel) {
        ForeignEnterLevel(); // not in the cartridge: a guest (Foreign.cpp)
        return;
    }
    AfterTitleScreen_CODE_11815B();
}

void Game::Reset_CODE_11803C() {
    // CODE_11803C ($11803C), SMAS arm. The standalone prologue (reset
    // vector, stack, region check, SPC engine upload, splash, file select)
    // is on the `!= $00` arms and does not exist in this build.
    //
    // SMAS arm, lines 97-101: SEI, then all interrupts and DMA off.
    WriteNmiTimen(0x00);
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::DMAEnable, 0x00);
    // (Lines 67-76, the SRAM copy-detection check, deliberately not
    // translated -- memory note `smas_anti_piracy_sram_check`.)
    W8(Reg::APUPort0, 0x00);
    W8(Reg::APUPort1, 0x00);
    W8(Reg::APUPort2, 0x00);
    W8(Reg::APUPort3, 0x00);
    W8(Reg::ScreenDisplayRegister, static_cast<uint8_t>(Hw::ScreenDisplayRegister_SetForceBlank |
                                                        Hw::ScreenDisplayRegister_MinBrightness00));

    // PHK/PLB/CLC, then PHD and D = $2100: the `.b` stores below are PPU
    // registers (plan section 2.4); the `.w` ones are WRAM mirrors.
    W8(Reg::OAMSizeAndDataAreaDesignation,
       static_cast<uint8_t>(Hw::SpriteGFXLocationInVRAMLo_6000 | Hw::SpriteGFXLocationInVRAMHi_Add1000 |
                            Hw::SpriteSize_8x8_16x16));
    W8(Reg::BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    W8(Reg::MosaicSizeAndBGEnable, 0x00);
    W8(Reg::BG1AddressAndSize, 0x03);
    W8(Ram::Global_BG1AddressAndSize, 0x03);
    W8(Reg::BG2AddressAndSize, 0x13);
    W8(Reg::BG3AddressAndSize, 0x4B);
    W8(Reg::BG4AddressAndSize, 0x00);
    W8(Reg::BG1And2TileDataDesignation, 0x22);
    W8(Reg::BG3And4TileDataDesignation, 0x05);
    W8(Reg::MainScreenLayers, 0x13);
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Reg::SubScreenLayers, 0x00);
    W8(Reg::MainScreenWindowMask, 0x00);
    W8(Reg::SubScreenWindowMask, 0x00);
    W8(Reg::BG1And2WindowMaskSettings, 0x00);
    W8(Reg::BG3And4WindowMaskSettings, 0x00);
    W8(Reg::ObjectAndColorWindowSettings, 0x00);
    W8(Reg::ColorMathInitialSettings, 0x00);
    W8(Reg::ColorMathSelectAndEnable, 0x00);
    W8(Reg::FixedColorData, 0xE0);
    // USA: the `else` of the PAL overscan ifdef.
    W8(Reg::InitialScreenSettings, 0x00);
    W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x00);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x00);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x00);
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    W8(Ram::Global_MainScreenWindowMaskMirror, 0x00);
    W8(Ram::Global_SubScreenWindowMaskMirror, 0x00);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
    // PLD: D = $0000 again.

    // Lines 164-187. A stays $FF through the $1DED store.
    W8(StripeImageUploadTable::LowByte(0), 0xFF);
    W8(0x7F0002, 0xFF);
    W8(Ram::Global_Layer3TilemapStripeImageUploadTable, 0xFF);
    W8(Ram::Global_VCountTimerLo, 0x00);
    W8(0x1DE8, 0x00);
    W8(0x1DE9, 0x00);
    W8(0x1DEE, 0x00);
    W8(0x1DEF, 0x00);
    W8(0x1DEA, 0x00);
    W8(0x1DEB, 0x00);
    W8(0x1DED, 0xFF);
    W8(0x1DEC, 0x01);
    W8(0x06BF, 0x00);
    W8(0x0217, 0x00);
    W8(Ram::Global_HandlePauseMenuGraphicsUploadFlag, 0x00);
    W8(Ram::Level_UseVaseInteriorWindowHDMAFlag, 0x00);
    InitializeMode2ScreenScrolling(0x00); // A is still $00 from `LDA.b #$00`

    // Lines 190-209, the SMAS arm: unpack the shell's $7FFB00 save buffer.
    // SOUP_SMB2U_START_LEVEL=W-L (debug) starts the file at world W, level L
    // instead of the save's, as if the save said so.
    if (const char* start = std::getenv("SOUP_SMB2U_START_LEVEL")) {
        int w = 0, l = 0;
        if (std::sscanf(start, "%d-%d", &w, &l) == 2 && w >= 1 && w <= 7 && l >= 1 && l <= 3) {
            W8(0x7FFB00, static_cast<uint8_t>(w - 1));
            W8(0x7FFB01, static_cast<uint8_t>(l - 1));
        }
    }
    const uint8_t world = R8(0x7FFB00);
    W8(Ram::Level_CurrentWorld, world);
    uint8_t level = static_cast<uint8_t>((world << 1) + world + R8(0x7FFB01)); // ASL / CLC ADC / CLC ADC
    W8(Ram::Level_CurrentLevel, level);
    W8(Ram::Player_CheckpointLevel, static_cast<uint8_t>(level - 1)); // DEC: overwritten below ("Junk")
    W8(Ram::Player_CurrentLifeCount, R8(0x7FFB02));
    for (int x = 3; x >= 0; --x) {
        W8(Ram::Player_MariosContributionCount + x, R8(0x7FFB03 + x));
    }
    W8(Ram::Player_CheckpointLevel, R8(Ram::Level_CurrentLevel));
    // Not in the cartridge: a game has started; the randomizer may act from
    // its first level on (Randomizer.cpp).
    rando_.armed = true;
    rando_.inContent = false;
    CampaignStart(); // not in the cartridge: a pack's campaign, from the file's place (Campaign.cpp)

    CheckWhichControllersArePluggedIn(); // line 211, "Call to SMAS function"
}

void Game::AfterTitleScreen_CODE_11815B() {
    // Lines 216-220: after the title screen returns.
    W8(0x06BF, static_cast<uint8_t>(R8(0x06BF) + 1));
    W8(0x059E, 0x02);
    W8(0x02E6, 0xFF);
    // BRA CODE_11817F ($11817F, line 222): character select, a fresh
    // sublevel state, then CODE_118921 -- the level preview and the level
    // loader (M2).
    W8(0x0217, 0x00);
    CharacterSelect_CODE_118983();
    ResetSublevelState_CODE_118896();
    // SOUP_SMB2U_HOLD_BEFORE_LEVEL=1 parks the fiber here, so a probe can
    // snapshot the state CODE_118921 starts from and run DebugEnterLevel
    // (or the Unit 1-3 sweeps) from the host.
    static const bool hold = std::getenv("SOUP_SMB2U_HOLD_BEFORE_LEVEL") != nullptr;
    if (hold) BlockingStub("CODE_118921 ($1188C5, held for a debug sweep)", "M2");
    LevelPreviewHoldAndExit_CODE_118921();
    W8(0x0547, 0xFF);
    LoadLevel_CODE_1181A8(); // BRA CODE_1181A8; the level never returns here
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

// --- WaitForVBlank ---------------------------------------------------------

void Game::SpinUntilVBlankReleases() {
    // `STZ flag` is done by the caller's .Main path; this is
    // `-: LDA flag / BPL -`. The VBlank routine sets bit 7 only when it
    // finds the flag armed, so this is a loop, not a single yield.
    if (debugInstantVBlank_) {
        // DebugEnterLevel: the NMI's `DEC flag`, and no VBlank routine. The
        // wait hook sees the state at the wait itself (flag still 0), as
        // oracle_level's checkpoints do.
        ++debugInstantVBlanks_;
        if (debugWaitHook_) debugWaitHook_(debugInstantVBlanks_);
        W8(Ram::Global_WaitForVBlankFlag, static_cast<uint8_t>(R8(Ram::Global_WaitForVBlankFlag) - 1));
        return;
    }
    spinWithoutRelease_ = 0;
    while (!(R8(Ram::Global_WaitForVBlankFlag) & 0x80)) {
        Soup::Fiber::YieldToHost();
        if (++spinWithoutRelease_ == kSpinWarnFrames && !spinWarned_) {
            spinWarned_ = true;
            std::fprintf(stderr,
                         "SMB2U: a WaitForVBlank has spun %u frames without a release "
                         "(NMI %s). The cartridge would hang here too.\n",
                         kSpinWarnFrames, nmiEnabled_ ? "enabled" : "disabled");
        }
    }
}

void Game::WaitForVBlank_Global(FBlank mode) {
    // SMB2U_WaitForVBlankRt_Global ($118009; line 16).
    if (mode == FBlank::TurnOn) {
        W8(Ram::Global_HDMAEnableMirror, 0x00);
        W8(Ram::Global_ScreenDisplayRegisteMirror,
           static_cast<uint8_t>(Hw::ScreenDisplayRegister_SetForceBlank | Hw::ScreenDisplayRegister_MinBrightness00));
    } else if (mode == FBlank::TurnOff) {
        W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(Hw::ScreenDisplayRegister_MaxBrightness0F));
    }
    // .Main: X = StripeImageToUpload * 3 (8-bit), a long pointer.
    const uint8_t s = R8(Ram::Global_StripeImageToUpload);
    const uint8_t x = static_cast<uint8_t>((s << 1) + s);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_11C1D0 + x));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_11C1D0 + x + 1));
    W8(Ram::Global_StripeImageDataBank, R8(kDATA_11C1D0 + x + 2));
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    SpinUntilVBlankReleases();
    PollJoypadInputs();
    // CLI / RTL
}

void Game::WaitForVBlank_EndingPart1And2(FBlank mode) {
    // SMB2U_WaitForVBlankRt_EndingPart1And2 ($1291E4; line 8711). No
    // HDMA-off on .TurnOnFBlank; a 2-byte table with a fixed bank; RTS.
    if (mode == FBlank::TurnOn) {
        W8(Ram::Global_ScreenDisplayRegisteMirror,
           static_cast<uint8_t>(Hw::ScreenDisplayRegister_SetForceBlank | Hw::ScreenDisplayRegister_MinBrightness00));
    } else if (mode == FBlank::TurnOff) {
        W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(Hw::ScreenDisplayRegister_MaxBrightness0F));
    }
    const uint8_t x = static_cast<uint8_t>(R8(Ram::Global_StripeImageToUpload) << 1);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_119C17 + x));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_119C17 + x + 1));
    W8(Ram::Global_StripeImageDataBank, static_cast<uint8_t>(kDATA_119C17 >> 16));
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    SpinUntilVBlankReleases();
    PollJoypadInputs();
}

void Game::WaitForVBlank_EndingPart3(FBlank mode) {
    // SMB2U_WaitForVBlankRt_EndingPart3 ($13E700; line 26498).
    // .TurnOnFBlank is `LDA #$80 / BEQ +`: with A = $80 the branch is NOT
    // taken, so it falls into .TurnOffFBlank and the screen comes ON. The
    // listing's "This will always branch" is wrong; the cartridge's bytes
    // ($13E700: A9 80 F0 02 A9 0F) settle it (plan section 1.1).
    if (mode == FBlank::TurnOn || mode == FBlank::TurnOff) {
        W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(Hw::ScreenDisplayRegister_MaxBrightness0F));
    }
    const uint8_t x = static_cast<uint8_t>(R8(Ram::Global_StripeImageToUpload) << 1);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_11BDA6 + x));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_11BDA6 + x + 1));
    W8(Ram::Global_StripeImageDataBank, 0x11); // LDA #DATA_11BDBA>>16 -- the same bank
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    SpinUntilVBlankReleases();
    PollJoypadInputs();
}

void Game::WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank mode) {
    // SMB2U_WaitForVBlankRt_TitleWarpZoneAndGameOverScreen ($14F900; line
    // 34741). No HDMA-off, a long table, and no CLI before its RTL.
    if (mode == FBlank::TurnOn) {
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80);
    } else if (mode == FBlank::TurnOff) {
        W8(Ram::Global_ScreenDisplayRegisteMirror, 0x0F);
    }
    const uint8_t s = R8(Ram::Global_StripeImageToUpload);
    const uint8_t x = static_cast<uint8_t>((s << 1) + s);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_15E000 + x));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_15E000 + x + 1));
    W8(Ram::Global_StripeImageDataBank, R8(kDATA_15E000 + x + 2));
    W8(Ram::Global_WaitForVBlankFlag, 0x00);
    SpinUntilVBlankReleases();
    PollJoypadInputs();
}

// --- input -------------------------------------------------------------------

void Game::PollJoypadInputs() {
    // SMB2U_PollJoypadInputs_Main ($14FA99). (LDA $4212 / LSR / BCS: the
    // auto-joypad busy wait -- Soup::Input's latch is always ready.) One
    // controller, through the port SMAS's controller check picked.
    W8(Reg::JoypadSerialPort1, 0x00);
    const uint8_t port = R8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag);
    uint8_t low = bus_.Read8(Reg::Joypad1Lo + port); // A X L R
    uint8_t highPad = bus_.Read8(Reg::Joypad1Hi + port);
    if (debugInstantVBlank_ && debugInstantPad_) {
        // A debug gate's scripted pad (DebugLeaveLevel), as the oracle
        // feeds $4218/$4219 at the same wait.
        const uint16_t pad = debugInstantPad_(debugInstantVBlanks_);
        low = static_cast<uint8_t>(pad);
        highPad = static_cast<uint8_t>(pad >> 8);
    }
    W8(Ram::Global_ControllerHold2, low);
    W8(Ram::Global_ControllerPress2,
       static_cast<uint8_t>((low ^ R8(Ram::Global_P1CtrlDisableHi)) & low));
    W8(Ram::Global_P1CtrlDisableHi, low);
    const uint8_t high = highPad; // B Y Sel St U D L R
    W8(Ram::Global_ControllerHold1, high);
    W8(Ram::Global_ControllerPress1,
       static_cast<uint8_t>((high ^ R8(Ram::Global_P1CtrlDisableLo)) & high));
    W8(Ram::Global_P1CtrlDisableLo, high);
    // The registers it leaves, for the register-level engines that read on
    // after a wait (the ending's cast list saves this Y through
    // SMB2U_ExecutePtr into $0D).
    cpu_.x = port;
    cpu_.y = high;
    cpu_.a = R8(Ram::Global_ControllerPress1);
}

void Game::CheckWhichControllersArePluggedIn() {
    // SMAS_CheckWhichControllersArePluggedIn ($0086F9, "Note: Call to SMAS
    // function"), as SMB1 translates it: the flags double as the
    // $4218-relative port offset each player polls (0 or 2). Soup::Input
    // doesn't model $4016/$4017 reads, so the bus's open value gives
    // "port 1 plugged in, port 2 not".
    W8(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag,
       static_cast<uint8_t>(((bus_.Read8(Reg::JoypadSerialPort1) & 0x01) ^ 0x01) << 1));
    W8(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag,
       static_cast<uint8_t>((bus_.Read8(Reg::JoypadSerialPort2) & 0x01) << 1));
}

// --- Mode 2 offset-per-tile table ----------------------------------------------

void Game::InitializeMode2ScreenScrolling(uint8_t a) {
    // SMB2U_InitializeMode2ScreenScrolling_Main ($14D78D).
    W8(Ram::TitleScreen_CurrentMode2ScreenToScrollLo, a);
    W16(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo, 0x4800);
    W16(Ram::TitleScreen_Mode2ScreenScrollDataSizeLo, 0x0080);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode02Enable));
    W8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo, 0x10);
    W8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexHi, 0x00);
    W8(Ram::TitleScreen_CurrentMode2ScreenToScrollHi, 0x00);
    UpdateMode2ScreenScrollingData();
}

void Game::UpdateMode2ScreenScrollingData() {
    // SMB2U_UpdateMode2ScreenScrollingData_Main ($14D7CF), all 16-bit
    // (REP #$30). Builds the 4 x 32-byte BG3 offset table that the VBlank
    // routine DMAs to VRAM $4800 -- BG1/BG2's offset-per-tile scroll.
    // Every index and loop counter is a 16-bit register; they are uint16_t
    // here so wraparound matches (plan section 3).
    const uint32_t table = Ram::TitleScreen_Mode2LayerScrollingDataTable;
    const uint32_t s00 = Ram::Global_ScratchRAM00;
    uint16_t x = R16(Ram::TitleScreen_CurrentMode2ScreenToScrollLo);
    W16(s00 + 0x00, Mode2Word(0x00, x));  // DATA_14D7BD,x
    W16(s00 + 0x02, Mode2Word(0x06, x));  // DATA_14D7C3,x
    W16(s00 + 0x04, Mode2Word(0x0C, x));  // DATA_14D7C9,x

    // CODE_14D7EE: clear all four rows, X = $1E down to 0 by 2.
    for (int i = 0x1E; i >= 0; i -= 2) {
        W16(table + i, 0x0000);
        W16(table + 0x20 + i, 0x0000);
        W16(table + 0x40 + i, 0x0000);
        W16(table + 0x60 + i, 0x0000);
    }

    const uint16_t frame = R16(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo);
    if (frame == 0) {
        return; // BEQ CODE_14D84B
    }
    uint16_t y = frame;
    x = static_cast<uint16_t>(frame << 1);
    uint16_t a = R16(s00 + 0x00);
    do { // CODE_14D80D: SEC / SBC #$0008 / DEY / BNE
        a = static_cast<uint16_t>(a - 0x0008);
        --y;
    } while (y != 0);
    W16(s00 + 0x0E, a);
    const uint16_t pushedX = x; // PHX

    // CODE_14D817: stores at table-$04+X and table+$3C+X for X = 2*frame
    // down to 2 -- so the last pair lands at table-$02 and table+$3E. The
    // first of those is two bytes BEFORE the table; that is the cartridge's
    // behaviour and is kept.
    do {
        W16(table - 0x04 + x, R16(s00 + 0x0E));
        W16(table + 0x3C + x, R16(s00 + 0x02));
        x = static_cast<uint16_t>(x - 2);
    } while (x != 0);

    W16(s00 + 0x0E, static_cast<uint16_t>(R16(s00 + 0x04) - R16(s00 + 0x0E)));
    W16(s00 + 0x0C, pushedX); // PLA / STA $0C
    x = static_cast<uint16_t>(0x0020 - R16(s00 + 0x0C));
    do { // CODE_14D838, until X == $20
        W16(table + 0x1E + x, R16(s00 + 0x0E));
        W16(table + 0x5E + x, R16(s00 + 0x02));
        x = static_cast<uint16_t>(x + 2);
    } while (x != 0x0020);
    // SEP #$30 / RTL
}

void Game::DebugRunMode2Update(uint8_t screen, uint16_t frame) {
    W8(Ram::TitleScreen_CurrentMode2ScreenToScrollLo, screen);
    W8(Ram::TitleScreen_CurrentMode2ScreenToScrollHi, 0x00);
    W16(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo, frame);
    UpdateMode2ScreenScrollingData();
}

// --- IRQ ---------------------------------------------------------------------

void Game::HandleIRQ(Soup::Bus& bus) {
    // SMB2U_IRQRoutine_Main ($11956C; listing CODE_1195C8, shift -$5C).
    // (LDA $4211 / BPL: acknowledged and pending by the time Soup::IRQ calls
    // us. BIT $4212 / BVC: the wait for H-blank -- Soup::IRQ calls at the
    // scanline boundary.)
    const uint8_t vcount = bus.Read8(Ram::Global_VCountTimerLo);
    if (vcount == 0) {
        return; // BEQ CODE_119601
    }
    if (vcount == 0xBE) {
        // CODE_1195DC: the ending's Subcons row scrolls BG1 on its own.
        bus.Write8(Reg::BG1HorizScrollOffset, bus.Read8(Ram::Ending_Layer1SubconsXPosLo));
        bus.Write8(Reg::BG1HorizScrollOffset, bus.Read8(Ram::Ending_Layer1SubconsXPosHi));
        bus.Write8(Reg::BG1VertScrollOffset, 0x00);
        bus.Write8(Reg::BG1VertScrollOffset, 0x00);
    } else {
        // CODE_119603: below the split, BG2 takes Layer 2's scroll.
        bus.Write8(Reg::BG2HorizScrollOffset, bus.Read8(Ram::Global_Layer2XPosLo));
        bus.Write8(Reg::BG2HorizScrollOffset, bus.Read8(Ram::Global_Layer2XPosHi));
        bus.Write8(Reg::BG2VertScrollOffset, 0x00);
        bus.Write8(Reg::BG2VertScrollOffset, 0x00);
    }
    // CODE_1195F2: a V-count of $FF is one-shot.
    if (bus.Read8(Ram::Global_VCountTimerLo) == 0xFF) {
        bus.Write8(Ram::Global_VCountTimerLo, 0x00);
        WriteNmiTimen(0x81);
    }
}

// --- stubs -------------------------------------------------------------------

void Game::Stub(const char* name, const char* milestone) {
    std::string key = std::string(name) + " (" + milestone + ")";
    if (stubsHit_.insert(key).second) {
        std::fprintf(stderr, "SMB2U stub reached: %s\n", key.c_str());
    }
}

void Game::BlockingStub(const char* name, const char* milestone) {
    Stub(name, milestone);
    for (;;) {
        WaitForVBlank_Global(FBlank::Keep);
    }
}

} // namespace Games::SMB2U
