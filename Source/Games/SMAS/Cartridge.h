#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <utility>

#include "Core/Bus.h"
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
    // A cartridge dropped while a test level runs (the app's restart) puts
    // back the SRAM the testing began with (StartTestLevel).
    ~Cartridge();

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
    // Debug, for the Dev Tools: the guest player (R6) the running game's
    // level shows, with his game and his number in it (Director::Identify);
    // null when its own player plays.
    Guest::PlayerEngine* DebugGuestPlayer(uint8_t& game, uint8_t& character);

    // Not in the cartridge: the pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md,
    // Games/Common/PauseItems.h). While the running game's level pause menu
    // takes input: who it is for -- the guest player (his own game's terms)
    // or the game's own player; none otherwise.
    std::optional<Randomizer::PausePlayer> PauseCarouselPlayer();
    // A use of inventory kind `kind`, at the running game's first clean frame
    // after the pause; false until then (ask again each frame).
    bool ApplyPauseItem(uint16_t kind);
    // The carousel's sounds, on the running game's ports.
    void PlayPauseSound(PauseSound sound);

    // --- Levels from other games (R4): the detour ----------------------
    // Not in the cartridge (docs/RANDOMIZER_PLAN.md §4.4). The running
    // game, the host, is frozen between frames: the whole machine is
    // snapshotted (Soup::Bus::TakeSnapshot -- WRAM, SRAM, PPU, DMA, the IRQ
    // timer, the APU and its engine) and its module is left as it is, fiber
    // and all. Another game, the guest, is then prepared as game select
    // would (Boot::PrepareDetourLaunch) and started from a fresh module;
    // RunFrame runs it, as $7FFF00 now names it. EndDetour drops the guest's
    // module and restores the snapshot, and the host carries on from the
    // frame it was frozen on. The guest must be another game than the host.
    //
    // A guest that plays foreign levels (Games/Common/Foreign.h: SMB1 so
    // far) starts straight in the level `start` names, and its first result
    // ends the detour by itself (RunFrame), for TakeDetourResult.
    // `hostAsked`: the host's own ForeignRequest, whose result goes back to
    // it (SetForeignResult) as the detour ends.
    void BeginDetour(uint8_t guestGameX2, const ForeignStart& start, bool hostAsked = false);
    void EndDetour();
    bool InDetour() const { return detour_.has_value(); }
    // The save memory that belongs on disk: the bus's, or during a detour the
    // host's, as the snapshot froze it. The guest's own SRAM writes (its
    // save routine writing its game's file, its top score) are not the run's
    // and end with the detour; the host saved itself just before it began
    // (Foreign.h's SaveBeforeForeignLevel), so closing the app mid-level
    // keeps that save.
    const uint8_t* PersistentSram() const {
        return detour_ && detour_->machine.sram.size() == bus_.SRAMSize() ? detour_->machine.sram.data() : bus_.SRAMData();
    }
    // The result the last detour ended with (None: none, or taken).
    ForeignResult TakeDetourResult() {
        const ForeignResult r = detourResult_;
        detourResult_ = ForeignResult::None;
        return r;
    }

    // --- A level started straight from the shell, for testing ------------
    // Not in the cartridge (docs/EDITOR_PLAN.md §4: the editor's Play, the
    // app's --play). `gameX2`'s level `start` begins at once, as a detour's
    // guest does (Boot::PrepareDetourLaunch, then the game's
    // StartForeignLevel), but with no host: whatever was running is
    // dropped. Each time the level ends -- cleared, the boss beaten, a death
    // (Games/Common/Foreign.h) -- the result is kept for TakeTestResults and
    // the level starts again; a quit (the pause menu's END, X/Y) ends the
    // testing and goes back to the title. Testing never changes SRAM in the
    // end: the launch writes its level into the save buffer and a game may
    // save (SMB1's pause menu), so SRAM as it was when testing began is put
    // back when it ends -- the quit, any return to the shell, the
    // cartridge's destruction. A caller that keeps SRAM on disk should not
    // persist it while Testing().
    void StartTestLevel(uint8_t gameX2, const ForeignStart& start);
    bool Testing() const { return test_.has_value(); }
    // The level under test, StartTestLevel's game and start (the app's live
    // reload starts it again with a changed pack).
    std::optional<std::pair<uint8_t, ForeignStart>> TestedLevel() const {
        if (!test_) return std::nullopt;
        return std::make_pair(test_->gameX2, test_->start);
    }
    struct TestResult {
        ForeignResult result = ForeignResult::None;
        uint64_t frames = 0; // from the start to the result
    };
    std::vector<TestResult> TakeTestResults() { return std::exchange(testResults_, {}); }

    // Who plays a host's detour (R4 unit 6, plan §6): the app's answer for
    // the host game's slot and the guest game (0 SMB1 ... 3 SMB3), from the
    // running file's record and profiles. Unset: the guest's Mario, small.
    using ForeignPlayerSource = std::function<ForeignPlayer(uint8_t hostGame, uint16_t slot, uint8_t guestGame)>;
    void SetForeignPlayerSource(ForeignPlayerSource source) { foreignPlayerSource_ = std::move(source); }
    // The guest's player as the last detour ended, once: his game (0-3), his
    // character and his power-up -- small after a death, as each game resets
    // it -- for the app to keep in his profile.
    struct DetourPlayer {
        uint8_t game = 0;
        ForeignPlayer player;
    };
    std::optional<DetourPlayer> TakeDetourPlayer() { return std::exchange(detourPlayer_, std::nullopt); }
    // Every character power-up to keep in the profiles since the last call:
    // the detours' (TakeDetourPlayer's too), and what each game playing its
    // own levels reports (its TakeProfileReports), taken every frame and
    // before a game is left, since leaving drops its module.
    std::vector<DetourPlayer> TakeProfileReports() { return std::exchange(profileReports_, {}); }
    // AP2 2c (UI's character picker): the game whose level intro showed this
    // frame -- SMB1's and The Lost Levels' level preview, SMB2's character
    // select, SMB3's map -- as its index (0-3); nullopt for none, and in a
    // detour, whose player is fixed as it starts. Taken once a frame.
    std::optional<uint8_t> TakeLevelIntro();

    // Every location checked since the last call (Randomizer/Checks.h), from
    // every game: each module's own queue, and what a module had queued when
    // it was dropped -- a detour's guest on the frame its level ended, a game
    // returning to the shell -- which would otherwise go with it.
    std::vector<uint32_t> TakeChecks();
    // The counted item box's changes since the last call (docs/ITEM_BOX_PLAN.md:
    // SMB3::Game::TakeInventoryChanges), kept across a dropped module as the
    // checks are.
    std::vector<std::pair<uint16_t, int>> TakeInventoryChanges();
    // And another game's items used from it (SMB3::Game::TakeInventoryUses).
    std::vector<uint16_t> TakeInventoryUses();
    // And the start effects the games took (a Starman waiting for a level:
    // each game's TakeStartEffectsUsed), as Randomizer::InventoryPendingKind.
    std::vector<uint16_t> TakeStartEffectsUsed();

    // DeathLink (docs/AP1_PLAN.md §7). The lives lost since the last call, in
    // every game -- counted by the game that takes the life, so a detour's
    // death is its host's -- less those a received DeathLink caused: each
    // kill a game carries out cancels the next life lost within
    // kDeathLinkWindow frames, so it is not sent back out. Take it every
    // frame (and drop it outside Archipelago), or old deaths wait here.
    int TakeDeaths();
    // A received DeathLink for the running game, a detour's guest while one
    // runs: true once its player has been killed; false: not now (the shell,
    // or no clean point yet) -- ask again next frame.
    bool KillForDeathLink();
    static constexpr uint64_t kDeathLinkWindow = 20 * 60;

private:
    // Each live module's queued checks, lives lost and DeathLink kills into
    // carriedChecks_ / carriedDeaths_ / deathLinkKillEnds_, before modules
    // are replaced.
    void CarryChecks();
    std::vector<uint32_t> carriedChecks_;
    std::vector<std::pair<uint16_t, int>> carriedInventory_;
    std::vector<uint16_t> carriedInventoryUses_;
    std::vector<uint16_t> carriedStartEffects_;
    int carriedDeaths_ = 0;
    std::deque<uint64_t> deathLinkKillEnds_; // the frame each applied kill stops waiting for its death
    uint64_t frames_ = 0;
    void DebugLaunchGame(uint8_t gameX2, uint8_t world, uint8_t level);
    void WriteControllerPluggedFlags();
    void ConstructShell();
    void ConstructSubgames();
    void LaunchGame(uint8_t gameX2);
    // `toGameSelect`: Boot::ResetToGameSelect, not the title (Archipelago's
    // access sent the game back: TakeExitToGameSelect).
    void ReturnToShell(bool toGameSelect = false);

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

    struct Detour {
        Soup::Bus::Snapshot machine;
        uint8_t hostGameX2 = 0, guestGameX2 = 0;
        bool hostAsked = false;
    };
    // After a host's frame: its request, if it made one, starts the detour.
    void ServeHostRequest(std::optional<ForeignRequest> request);
    std::optional<Detour> detour_;
    ForeignResult detourResult_ = ForeignResult::None;
    // A detour's guest, or a test level: `gameX2` launched fresh and started
    // in `start` (its StartForeignLevel).
    void StartForeignModule(uint8_t gameX2, const ForeignStart& start);
    struct TestLevel {
        uint8_t gameX2 = 0;
        ForeignStart start;
        uint64_t startedAt = 0;
    };
    std::optional<TestLevel> test_;
    std::vector<TestResult> testResults_;
    std::vector<uint8_t> testSram_; // SRAM as testing began, put back by EndTesting
    // Testing over: SRAM back as it began, the test forgotten.
    void EndTesting();
    // After the test level's frame: its result, if it has one, kept, and the
    // level started again (or, on a quit, testing over). True: it ended.
    bool TestLevelEnded();
    ForeignPlayerSource foreignPlayerSource_;
    std::optional<DetourPlayer> detourPlayer_;
    std::vector<DetourPlayer> profileReports_;
    void CollectProfileReports(uint8_t game, std::vector<ForeignPlayer> reports) {
        for (const ForeignPlayer& p : reports) profileReports_.push_back({game, p});
    }
    // A guest player's (R6), who names his own game.
    void CollectProfileReports(std::vector<Guest::PlayerReport> reports) {
        for (const Guest::PlayerReport& r : reports) profileReports_.push_back({r.game, {r.character, r.powerUp}});
    }
    // After the guest's frame: its result, if it has one, ends the detour.
    bool GuestEndedDetour();
    // A fresh, idle module for `gameX2` (what ConstructSubgames builds).
    void ResetModule(uint8_t gameX2);
};

} // namespace Games::SMAS
