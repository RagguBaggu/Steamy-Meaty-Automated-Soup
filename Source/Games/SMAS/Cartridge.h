#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "Games/Guest/Guest.h"
#include "Games/SMAS/Boot.h"
#include "Games/SMB1/Game.h"
#include "Games/SMBLL/Game.h"
#include "Games/SMB2U/Game.h"
#include "Games/SMB3/Game.h"

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
} // namespace Soup

namespace Games::SMAS {

// The whole cartridge: the SMAS shell (Boot) plus the subgame modules it
// launches, and the one thing the original does that no single module
// can -- dispatching each frame to whichever program currently owns the
// console. On real hardware the shell's NMI/IRQ vectors stay installed
// after a subgame is launched and jump through RAM_SMAS_Global_CurrentGameX2
// ($7FFF00: 0 = shell, 2 = SMB1, 4 = SMBLL, 6 = SMB2U, 8 = SMB3;
// SMAS_NMIRoutine's NMIPtrs / SMAS_IRQRoutine's IRQPtrs tables). RunFrame()
// and the IRQ handler here do exactly that dispatch, reading the same
// byte from the same bus address.
//
// Launch: GameMode08 in the shell writes $7FFF00 and (originally) JMPs
// into the subgame's entry point; here the shell's frame simply ends and
// this class starts the module. Return: every subgame exit path is
// SMAS_ResetToSMASTitleScreen, which zeroes WRAM, re-uploads the SPC
// engine and re-enters the shell's main loop at title-screen state 3.
// The shell's WRAM is its C++ members, so "zero WRAM" means constructing
// a fresh Boot (SRAM lives in the Bus and survives, as on hardware) and
// then applying Boot::ResetToTitleScreen for the register work and the
// few fields the original sets afterwards.
class Cartridge {
public:
    // Everything the shell loads from Assets/ (see Source/Platform/main.cpp);
    // copied so a fresh Boot can be configured on every shell (re)start.
    struct ShellAssets {
        Boot::TitleScreenAssets titleScreen{};
        bool hasTitleScreen = false;
        std::array<uint8_t, 288> premadeSaveFileData{};
        bool hasPremadeSaveFileData = false;
        Boot::AudioSampleData audio{};
        bool hasAudio = false;
    };

    Cartridge(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq,
              const ShellAssets& assets);

    // Power-on: constructs the shell and runs Boot::Init() (the cart's real
    // reset vector). Call once before RunFrame().
    void PowerOn();

    // One emulated frame of whichever program $7FFF00 says is running.
    void RunFrame();

    Boot& Shell() { return *boot_; }
    SMB1::Game& Smb1() { return *smb1_; }
    SMBLL::Game& Smbll() { return *smbll_; }
    SMB2U::Game& Smb2u() { return *smb2u_; }
    SMB3::Game& Smb3() { return *smb3_; }
    uint8_t ActiveGameX2() const;

    // Debug: launch SMB1 at a world/level (0-based) the way the shell's
    // game select would -- the selection goes into the same SRAM bytes
    // (SRAM_SMAS_InitialSelectedWorld/Level) and $7FFF00, then the real
    // SMASSMB1Reset path runs. Whatever was running is abandoned.
    void DebugLaunchSMB1(uint8_t world, uint8_t level);
    // The same for SMBLL. Only the M0 skeleton is translated, so this
    // reaches SMASSMBLLReset and a running main loop, not a game.
    void DebugLaunchSMBLL(uint8_t world, uint8_t level);
    // The same for SMB2U. `skipTitleScreen` starts the game fiber past
    // SMB2U_ProcessTitleScreen (SMB2U::Game::Entry::AfterTitleScreen), the
    // way into the level code while the title screen (M1) is unported.
    void DebugLaunchSMB2U(uint8_t world, uint8_t level, bool skipTitleScreen);
    // The same for SMB3. `skipTitleScreen` starts the fiber past
    // SMB3_ProcessTitleScreen (SMB3::Game::Entry::AfterTitleScreen), the
    // way into the map and level code without playing through the title.
    void DebugLaunchSMB3(uint8_t world, uint8_t level, bool skipTitleScreen);

    // Debug, for the app's Level Select: launch `gameX2`'s game at a world
    // and level (0-based) through the shell's own game-select path -- a
    // reset to the title screen, then GameMode01's samples, GameMode07's
    // music bank and GameMode08's SRAM commit and $7FFB00 save buffer
    // (Boot::DebugLaunchFromGameSelect), from the current save file. The
    // DebugLaunch* calls above skip all that so the headless probes'
    // traces stay as verified.
    void DebugLaunchFromGameSelect(uint8_t gameX2, uint8_t world, uint8_t level);
    // Debug: the guest enemies' Director (Games/Guest), for a harness.
    Guest::Director& DebugGuestDirector() { return guestDirector_; }

private:
    void DebugLaunchGame(uint8_t gameX2, uint8_t world, uint8_t level);
    void WriteControllerPluggedFlags();
    void ConstructShell();
    void ConstructSubgames();
    void LaunchGame(uint8_t gameX2);
    void ReturnToShell();

    Soup::Bus& bus_;
    Soup::PPU& ppu_;
    Soup::APU& apu_;
    Soup::Input& input_;
    Soup::IRQ& irq_;
    ShellAssets assets_;
    // Guest enemies (Games/Guest): other games' enemies in a level, for the
    // randomizer's "enemies from all games". Long-lived, like the bus: a
    // guest game's machine is built once, on first use, and every subgame
    // module is handed this one.
    Guest::Director guestDirector_{bus_, ppu_};

    // Optional for the same reason Boot is: a subgame module's C++
    // members ARE that game's WRAM, and the shell's GameMode08 wipe
    // ($0200-$1FFF) only reaches Soup::Bus, so it cannot clear them.
    // Keeping one long-lived module meant every launch after the first
    // inherited the previous playthrough's RAM -- a stale warp-zone flag
    // sending a bonus-room pipe off to another world, stale launcher
    // slots, stale entrance and speed state. Constructing a fresh module
    // per launch is the power-cycle equivalent, exactly as for Boot;
    // SRAM lives in the Bus and survives, as on hardware.
    std::optional<Boot> boot_;
    std::optional<SMB1::Game> smb1_;
    std::optional<SMBLL::Game> smbll_;
    std::optional<SMB2U::Game> smb2u_;
    std::optional<SMB3::Game> smb3_;
};

} // namespace Games::SMAS
