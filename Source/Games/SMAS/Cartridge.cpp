#include "Games/SMAS/Cartridge.h"

#include <algorithm>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/PPU.h"

namespace Games::SMAS {

namespace {
constexpr uint32_t kCurrentGameX2Address = 0x7FFF00; // RAM_SMAS_Global_CurrentGameX2
constexpr uint8_t kGameX2SMB1 = 2;
constexpr uint8_t kGameX2SMBLL = 4;
constexpr uint8_t kGameX2SMB2U = 6;
constexpr uint8_t kGameX2SMB3 = 8;
} // namespace

Cartridge::Cartridge(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq,
                     const ShellAssets& assets)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq), assets_(assets) {
    // GuGFX (Soup::PPU): no sprite starts out drawing from a guest bank.
    ppu_.ClearObjGuestTags();
    ppu_.ClearObjTints(); // and no sprite a check tint
    ppu_.ClearBgTints(); // and no BG tile carries another game's check tint
    ppu_.ClearBgGuestTags(); // nor draws from a pack's page (E9)
    ppu_.ClearOverlayObjs(); // nor a game's overlay (the counted box's numbers)
    apu_.SongProvider().SetReplacements({}); // nor another game's pack music (E4): a game's own hook sets its
    guestDirector_.Clear();
    ConstructSubgames();
    ConstructShell();
}

// The subgame modules are kept populated even before a launch, so the
// debug panels can read their state; LaunchGame replaces them, which is
// what makes each launch start from zeroed WRAM.
void Cartridge::ConstructSubgames() {
    CarryChecks();
    smb1_.emplace(bus_, ppu_, apu_, input_, irq_);
    smb1_->SetGuestDirector(&guestDirector_);
    smbll_.emplace(bus_, ppu_, apu_, input_, irq_);
    smbll_->SetGuestDirector(&guestDirector_);
    smb2u_.emplace(bus_, ppu_, apu_, input_, irq_);
    smb2u_->SetGuestDirector(&guestDirector_);
    smb3_.emplace(bus_, ppu_, apu_, input_, irq_);
    smb3_->SetGuestDirector(&guestDirector_);
}

void Cartridge::ConstructShell() {
    boot_.emplace(bus_, ppu_, apu_, input_, irq_);
    // SMAS_IRQRoutine's IRQPtrs dispatch: the shell's handler while the
    // shell runs, the subgame's afterwards.
    //
    // This MUST be re-installed here rather than once from the constructor.
    // Boot's own constructor points Soup::IRQ straight at itself, so every
    // `boot_.emplace` above silently steals the vector back -- and
    // ReturnToShell() calls this function. Installing it only once meant
    // that after any return to the shell (a game over, a completed game, or
    // an attract demo for an unported game bouncing back) the IRQ vector
    // stayed on Boot for the rest of the session, so Game::HandleIRQ never
    // ran again. SMB1's Layer 3 clouds get their scroll ONLY from that
    // handler's mid-frame $2111 write, so they would freeze while
    // everything else kept scrolling.
    irq_.SetHandler([this](Soup::Bus& irqBus) {
        switch (ActiveGameX2()) {
            case kGameX2SMB1: smb1_->HandleIRQ(irqBus); break;
            case kGameX2SMBLL: smbll_->HandleIRQ(irqBus); break;
            case kGameX2SMB2U: smb2u_->HandleIRQ(irqBus); break;
            case kGameX2SMB3: smb3_->HandleIRQ(irqBus); break;
            default: boot_->HandleIRQ(irqBus); break;
        }
    });
    if (assets_.hasTitleScreen) {
        boot_->SetTitleScreenAssets(assets_.titleScreen);
    }
    if (assets_.hasPremadeSaveFileData) {
        boot_->SetPremadeSaveFileData(assets_.premadeSaveFileData.data(), assets_.premadeSaveFileData.size());
    }
    if (assets_.hasAudio) {
        boot_->SetAudioSampleData(assets_.audio);
    }
}

Cartridge::~Cartridge() {
    EndTesting();
}

void Cartridge::EndTesting() {
    if (test_ && testSram_.size() == bus_.SRAMSize() && bus_.SRAMData() != nullptr) {
        std::copy(testSram_.begin(), testSram_.end(), bus_.SRAMData());
    }
    test_.reset();
    testSram_.clear();
}

void Cartridge::PowerOn() {
    boot_->Init();
}

Guest::PlayerEngine* Cartridge::DebugGuestPlayer(uint8_t& game, uint8_t& character) {
    Guest::PlayerEngine* player = nullptr;
    switch (ActiveGameX2()) {
        case 0x02: player = smb1_ ? smb1_->DebugGuestPlayer() : nullptr; break;
        case 0x04: player = smbll_ ? smbll_->DebugGuestPlayer() : nullptr; break;
        case 0x06: player = smb2u_ ? smb2u_->DebugGuestPlayer() : nullptr; break;
        case 0x08: player = smb3_ ? smb3_->DebugGuestPlayer() : nullptr; break;
        default: break;
    }
    return guestDirector_.Identify(player, game, character) ? player : nullptr;
}

std::optional<Randomizer::PausePlayer> Cartridge::PauseCarouselPlayer() {
    bool open = false;
    Randomizer::PausePlayer native;
    switch (ActiveGameX2()) {
        case kGameX2SMB1: if (smb1_ && (open = smb1_->PauseMenuOpen())) native = smb1_->PauseNativePlayer(); break;
        case kGameX2SMBLL: if (smbll_ && (open = smbll_->PauseMenuOpen())) native = smbll_->PauseNativePlayer(); break;
        case kGameX2SMB2U: if (smb2u_ && (open = smb2u_->PauseMenuOpen())) native = smb2u_->PauseNativePlayer(); break;
        case kGameX2SMB3: if (smb3_ && (open = smb3_->PauseMenuOpen())) native = smb3_->PauseNativePlayer(); break;
        default: break;
    }
    if (!open) return std::nullopt;
    uint8_t game = 0, character = 0;
    if (const Guest::PlayerEngine* guest = DebugGuestPlayer(game, character)) {
        Randomizer::PausePlayer p;
        p.game = game;
        p.character = character;
        p.powerUp = guest->PowerUp();
        p.star = guest->State().star;
        p.guest = true;
        return p;
    }
    return native;
}

bool Cartridge::ApplyPauseItem(uint16_t kind) {
    switch (ActiveGameX2()) {
        case kGameX2SMB1: return smb1_ && smb1_->ApplyPauseItem(kind);
        case kGameX2SMBLL: return smbll_ && smbll_->ApplyPauseItem(kind);
        case kGameX2SMB2U: return smb2u_ && smb2u_->ApplyPauseItem(kind);
        case kGameX2SMB3: return smb3_ && smb3_->ApplyPauseItem(kind);
        default: return false;
    }
}

void Cartridge::PlayPauseSound(PauseSound sound) {
    switch (ActiveGameX2()) {
        case kGameX2SMB1: if (smb1_) smb1_->PlayPauseSound(sound); break;
        case kGameX2SMBLL: if (smbll_) smbll_->PlayPauseSound(sound); break;
        case kGameX2SMB2U: if (smb2u_) smb2u_->PlayPauseSound(sound); break;
        case kGameX2SMB3: if (smb3_) smb3_->PlayPauseSound(sound); break;
        default: break;
    }
}

uint8_t Cartridge::ActiveGameX2() const {
    return bus_.Read8(kCurrentGameX2Address);
}

void Cartridge::RunFrame() {
    ++frames_;
    uint8_t gameX2 = ActiveGameX2();
    if (gameX2 == 0) {
        boot_->RunFrame();
        gameX2 = ActiveGameX2();
        if (gameX2 != 0) {
            LaunchGame(gameX2); // GameMode08 just committed the launch
        }
        return;
    }
    switch (gameX2) {
        case kGameX2SMB1:
            smb1_->RunFrame();
            smb1_->UpdateCheckTints(); // Archipelago's item-class colours (Randomizer/CheckTints.h)
            smb1_->UpdateReskinTags(); // a pack reskin's tiles past VRAM (E9)
            CollectProfileReports(0, smb1_->TakeProfileReports());
            CollectProfileReports(smb1_->TakeGuestPlayerReports());
            if (GuestEndedDetour() || TestLevelEnded()) break;
            if (smb1_->TakeExitToShellRequest()) {
                CollectProfileReports(0, smb1_->TakeProfileReports()); // (leaving hands his over)
                CollectProfileReports(smb1_->TakeGuestPlayerReports());
                ReturnToShell(smb1_->TakeExitToGameSelect());
                break;
            }
            ServeHostRequest(smb1_->TakeForeignRequest());
            break;
        case kGameX2SMBLL:
            smbll_->RunFrame();
            smbll_->UpdateCheckTints(); // Archipelago's item-class colours (Randomizer/CheckTints.h)
            smbll_->UpdateReskinTags(); // a pack reskin's tiles past VRAM (E9)
            CollectProfileReports(1, smbll_->TakeProfileReports());
            CollectProfileReports(smbll_->TakeGuestPlayerReports());
            if (GuestEndedDetour() || TestLevelEnded()) break;
            if (smbll_->TakeExitToShellRequest()) {
                CollectProfileReports(1, smbll_->TakeProfileReports()); // (leaving hands his over)
                CollectProfileReports(smbll_->TakeGuestPlayerReports());
                ReturnToShell(smbll_->TakeExitToGameSelect());
                break;
            }
            ServeHostRequest(smbll_->TakeForeignRequest());
            break;
        case kGameX2SMB2U:
            smb2u_->RunFrame();
            smb2u_->UpdateCheckTints(); // Archipelago's item-class colours (Randomizer/CheckTints.h)
            smb2u_->UpdateReskinTags(); // a pack reskin's tiles past VRAM (E9)
            CollectProfileReports(2, smb2u_->TakeProfileReports());
            CollectProfileReports(smb2u_->TakeGuestPlayerReports());
            if (GuestEndedDetour() || TestLevelEnded()) break;
            if (smb2u_->TakeExitToShellRequest()) {
                CollectProfileReports(2, smb2u_->TakeProfileReports()); // (leaving hands his over)
                CollectProfileReports(smb2u_->TakeGuestPlayerReports());
                ReturnToShell(smb2u_->TakeExitToGameSelect()); // destroys the module, abandoning its fiber
                break;
            }
            ServeHostRequest(smb2u_->TakeForeignRequest());
            break;
        case kGameX2SMB3:
            smb3_->RunFrame();
            smb3_->UpdateCheckTints(); // Archipelago's item-class colours (Randomizer/CheckTints.h)
            smb3_->UpdateReskinTags(); // a pack reskin's tiles past VRAM (E9)
            CollectProfileReports(3, smb3_->TakeProfileReports());
            CollectProfileReports(smb3_->TakeGuestPlayerReports());
            if (GuestEndedDetour() || TestLevelEnded()) break;
            if (smb3_->TakeExitToShellRequest()) {
                CollectProfileReports(3, smb3_->TakeProfileReports()); // (leaving hands his over)
                CollectProfileReports(smb3_->TakeGuestPlayerReports());
                ReturnToShell(smb3_->TakeExitToGameSelect());
                break;
            }
            ServeHostRequest(smb3_->TakeForeignRequest());
            break;
        default:
            ReturnToShell(); // unreachable once every game has a module
            break;
    }
}

void Cartridge::LaunchGame(uint8_t gameX2) {
    // SMB3's raster IRQ handler waits for HBlank several times per split
    // (docs/SMB3_PORT_PLAN.md section 3), so it runs on Soup::IRQ's fiber;
    // every other program's handler runs as a plain call, as before.
    irq_.SetHandlerMayWaitForHBlank(gameX2 == kGameX2SMB3);
    // GuGFX: a game that uses guest banks sets its tags with its own OAM;
    // one that does not must never see another game's.
    ppu_.ClearObjGuestTags();
    ppu_.ClearObjTints(); // and no sprite a check tint
    ppu_.ClearBgTints(); // and no BG tile carries another game's check tint
    ppu_.ClearBgGuestTags(); // nor draws from a pack's page (E9)
    ppu_.ClearOverlayObjs(); // nor a game's overlay (the counted box's numbers)
    apu_.SongProvider().SetReplacements({}); // nor another game's pack music (E4): a game's own hook sets its
    guestDirector_.Clear();
    CarryChecks();
    switch (gameX2) {
        case kGameX2SMB1:
            // A fresh module first: its members are the WRAM the shell's
            // GameMode08 wipe would have cleared on hardware, and that
            // wipe only reaches Soup::Bus here. See the member comment.
            smb1_.emplace(bus_, ppu_, apu_, input_, irq_);
            smb1_->SetGuestDirector(&guestDirector_);
            smb1_->Init(); // SMB1_InitAndMainLoop_Main -> SMASSMB1Reset
            break;
        case kGameX2SMBLL:
            // SMBLL_InitAndMainLoop_Main -> SMASSMBLLReset. Only the M0
            // skeleton so far: the boot path, main loop, VBlank and IRQ
            // are real, every game-mode leaf is a stub, so this runs but
            // shows a black screen. See docs/SMBLL_PORT_PLAN.md.
            smbll_.emplace(bus_, ppu_, apu_, input_, irq_);
            smbll_->SetGuestDirector(&guestDirector_);
            smbll_->Init();
            break;
        case kGameX2SMB2U:
            // SMB2U_InitAndMainLoop_Main -> CODE_11803C, on its own fiber
            // (docs/SMB2U_PORT_PLAN.md section 4). P0: init, VBlank, IRQ and
            // the waits are real; the title screen is a stub that waits for
            // VBlank forever, so this runs but shows a black screen.
            smb2u_.emplace(bus_, ppu_, apu_, input_, irq_);
            smb2u_->SetGuestDirector(&guestDirector_);
            smb2u_->Init();
            break;
        case kGameX2SMB3:
            // SMB3_InitAndMainLoop_Main -> SMASSMB3Reset, on its own fiber
            // (docs/SMB3_PORT_PLAN.md 1.1). SMAS's attract demo for SMB3 is
            // SMB3's own title screen, which leaves by itself (Start, or the
            // menu's idle timeout, with RunningDemoFlag set).
            smb3_.emplace(bus_, ppu_, apu_, input_, irq_);
            smb3_->SetGuestDirector(&guestDirector_);
            smb3_->Init();
            break;
        default:
            ReturnToShell(); // no such game
            break;
    }
}

void Cartridge::ResetModule(uint8_t gameX2) {
    CarryChecks();
    switch (gameX2) {
        case kGameX2SMB1: smb1_.emplace(bus_, ppu_, apu_, input_, irq_); smb1_->SetGuestDirector(&guestDirector_); break;
        case kGameX2SMBLL: smbll_.emplace(bus_, ppu_, apu_, input_, irq_); smbll_->SetGuestDirector(&guestDirector_); break;
        case kGameX2SMB2U: smb2u_.emplace(bus_, ppu_, apu_, input_, irq_); smb2u_->SetGuestDirector(&guestDirector_); break;
        case kGameX2SMB3: smb3_.emplace(bus_, ppu_, apu_, input_, irq_); smb3_->SetGuestDirector(&guestDirector_); break;
        default: break;
    }
}

void Cartridge::ServeHostRequest(std::optional<ForeignRequest> request) {
    if (request && !detour_) {
        // Who plays it, and what he carries (the app's, R4 unit 6).
        if (foreignPlayerSource_) {
            request->start.player = foreignPlayerSource_(static_cast<uint8_t>(ActiveGameX2() / 2 - 1), request->slot,
                                                         static_cast<uint8_t>(request->gameX2 / 2 - 1));
        }
        BeginDetour(request->gameX2, request->start, true);
    }
}

void Cartridge::BeginDetour(uint8_t guestGameX2, const ForeignStart& start, bool hostAsked) {
    const uint8_t hostGameX2 = ActiveGameX2();
    if (detour_ || hostGameX2 == 0 || guestGameX2 == hostGameX2 || guestGameX2 < kGameX2SMB1 || guestGameX2 > kGameX2SMB3) {
        return;
    }
    detour_.emplace();
    detour_->machine = bus_.TakeSnapshot();
    detour_->hostGameX2 = hostGameX2;
    detour_->guestGameX2 = guestGameX2;
    detour_->hostAsked = hostAsked;
    // The host's level has no guest enemies left in play: it is between
    // levels. The guest's start with none.
    guestDirector_.Clear();
    detourResult_ = ForeignResult::None;
    StartForeignModule(guestGameX2, start);
}

void Cartridge::StartForeignModule(uint8_t gameX2, const ForeignStart& start) {
    boot_->PrepareDetourLaunch(static_cast<uint8_t>(gameX2 / 2 - 1), start.world, start.level);
    LaunchGame(gameX2);
    if (gameX2 == kGameX2SMB1) smb1_->StartForeignLevel(start);
    if (gameX2 == kGameX2SMBLL) smbll_->StartForeignLevel(start);
    if (gameX2 == kGameX2SMB2U) {
        // A fiber game: its entry is chosen by Init, so the module starts
        // again, nothing having run yet.
        ResetModule(kGameX2SMB2U);
        smb2u_->StartForeignLevel(start);
    }
    if (gameX2 == kGameX2SMB3) {
        ResetModule(kGameX2SMB3);
        smb3_->StartForeignLevel(start);
    }
}

void Cartridge::StartTestLevel(uint8_t gameX2, const ForeignStart& start) {
    if (detour_ || gameX2 < kGameX2SMB1 || gameX2 > kGameX2SMB3) {
        return;
    }
    // Whatever was running is dropped, fiber and all, as a power cycle would.
    if (const uint8_t running = ActiveGameX2(); running != 0) ResetModule(running);
    guestDirector_.Clear();
    if (!test_ && bus_.SRAMData() != nullptr) {
        testSram_.assign(bus_.SRAMData(), bus_.SRAMData() + bus_.SRAMSize()); // put back by EndTesting
    }
    test_ = TestLevel{gameX2, start, frames_};
    StartForeignModule(gameX2, start);
}

bool Cartridge::TestLevelEnded() {
    if (!test_ || detour_ || ActiveGameX2() != test_->gameX2) {
        return false;
    }
    ForeignResult result = ForeignResult::None;
    switch (test_->gameX2) {
        case kGameX2SMB1: result = smb1_->TakeForeignResult(); break;
        case kGameX2SMBLL: result = smbll_->TakeForeignResult(); break;
        case kGameX2SMB2U: result = smb2u_->TakeForeignResult(); break;
        case kGameX2SMB3: result = smb3_->TakeForeignResult(); break;
        default: break;
    }
    if (result == ForeignResult::None) {
        return false;
    }
    testResults_.push_back({result, frames_ - test_->startedAt});
    if (result == ForeignResult::Quit) {
        const uint8_t game = test_->gameX2;
        ResetModule(game);
        ReturnToShell(); // (EndTesting)
        return true;
    }
    StartTestLevel(test_->gameX2, test_->start);
    return true;
}

bool Cartridge::GuestEndedDetour() {
    if (!detour_ || ActiveGameX2() != detour_->guestGameX2) {
        return false;
    }
    ForeignResult result = ForeignResult::None;
    switch (detour_->guestGameX2) {
        case kGameX2SMB1: result = smb1_->TakeForeignResult(); break;
        case kGameX2SMBLL: result = smbll_->TakeForeignResult(); break;
        case kGameX2SMB2U: result = smb2u_->TakeForeignResult(); break;
        case kGameX2SMB3: result = smb3_->TakeForeignResult(); break;
        default: break;
    }
    if (result == ForeignResult::None) {
        return false;
    }
    // His character and power-up, while the guest's RAM is still there. A
    // death leaves him small, as every game resets it (SMB3 has already).
    ForeignPlayer player;
    switch (detour_->guestGameX2) {
        case kGameX2SMB1: player = smb1_->ForeignPlayerNow(); break;
        case kGameX2SMBLL: player = smbll_->ForeignPlayerNow(); break;
        case kGameX2SMB2U: player = smb2u_->ForeignPlayerNow(); break;
        case kGameX2SMB3: player = smb3_->ForeignPlayerNow(); break;
        default: break;
    }
    if (result == ForeignResult::Died) {
        player.powerUp = 0;
    }
    detourPlayer_ = DetourPlayer{static_cast<uint8_t>(detour_->guestGameX2 / 2 - 1), player};
    profileReports_.push_back(*detourPlayer_);
    const uint8_t host = detour_->hostGameX2;
    const bool hostAsked = detour_->hostAsked;
    EndDetour();
    detourResult_ = result;
    if (hostAsked) {
        // The host takes it on its next frame, where it asked.
        switch (host) {
            case kGameX2SMB1: smb1_->SetForeignResult(result); break;
            case kGameX2SMBLL: smbll_->SetForeignResult(result); break;
            case kGameX2SMB2U: smb2u_->SetForeignResult(result); break;
            case kGameX2SMB3: smb3_->SetForeignResult(result); break;
            default: break;
        }
        detourResult_ = ForeignResult::None;
    }
    return true;
}

void Cartridge::EndDetour() {
    if (!detour_) {
        return;
    }
    ResetModule(detour_->guestGameX2); // its fiber, and anything it holds, goes
    bus_.RestoreSnapshot(detour_->machine);
    irq_.SetHandlerMayWaitForHBlank(detour_->hostGameX2 == kGameX2SMB3);
    guestDirector_.Clear();
    detour_.reset();
}

void Cartridge::DebugLaunchSMB1(uint8_t world, uint8_t level) {
    DebugLaunchGame(kGameX2SMB1, world, level);
}

void Cartridge::DebugLaunchSMBLL(uint8_t world, uint8_t level) {
    DebugLaunchGame(kGameX2SMBLL, world, level);
}

void Cartridge::DebugLaunchSMB2U(uint8_t world, uint8_t level, bool skipTitleScreen) {
    DebugLaunchGame(kGameX2SMB2U, world, level);
    if (skipTitleScreen) {
        // Re-create it with the other fiber entry; nothing has run yet
        // (Init only creates the fiber), so this loses nothing.
        smb2u_.emplace(bus_, ppu_, apu_, input_, irq_);
        smb2u_->SetGuestDirector(&guestDirector_);
        smb2u_->Init(SMB2U::Game::Entry::AfterTitleScreen);
    }
}

void Cartridge::DebugLaunchSMB3(uint8_t world, uint8_t level, bool skipTitleScreen) {
    DebugLaunchGame(kGameX2SMB3, world, level);
    if (skipTitleScreen) {
        smb3_.emplace(bus_, ppu_, apu_, input_, irq_);
        smb3_->SetGuestDirector(&guestDirector_);
        smb3_->Init(SMB3::Game::Entry::AfterTitleScreen);
    }
}

void Cartridge::DebugLaunchFromGameSelect(uint8_t gameX2, uint8_t world, uint8_t level) {
    // A game is only ever entered from game select, so take the path that
    // implies: back through SMAS_ResetToSMASTitleScreen (a fresh shell and
    // subgame modules, WRAM wiped, the SPC engine power-cycled), the
    // controller check game select runs, then the shell's own launch --
    // main samples, GameMode07's music bank, GameMode08's SRAM commit and
    // $7FFB00 save buffer. Skipping it left SMB2U and SMB3 reading a zeroed
    // save buffer: always world 1, no lives, SMB3's title menu with no
    // options, and the music on the wrong bank.
    ReturnToShell();
    WriteControllerPluggedFlags();
    boot_->DebugLaunchFromGameSelect(static_cast<uint8_t>(gameX2 / 2 - 1), world, level);
    LaunchGame(ActiveGameX2()); // GameMode08 wrote $7FFF00
}

void Cartridge::WriteControllerPluggedFlags() {
    // SMAS_CheckWhichControllersArePluggedIn (SMAS, line 2555). Reaching
    // game select the normal way always runs this, and every subgame's
    // joypad poll uses the two flags it writes as the $4218-relative
    // port offset it reads. Jumping straight here would otherwise leave
    // them at whatever is in SRAM (a fresh save gives $FF) and the
    // subgame would poll a DMA register instead of a controller.
    bus_.Write8(0x701FF4, static_cast<uint8_t>(((bus_.Read8(0x4016) & 0x01) ^ 0x01) << 1));
    bus_.Write8(0x701FF6, static_cast<uint8_t>((bus_.Read8(0x4017) & 0x01) << 1));
}

void Cartridge::DebugLaunchGame(uint8_t gameX2, uint8_t world, uint8_t level) {
    bus_.Write8(0x700008, world); // SRAM_SMAS_InitialSelectedWorld
    bus_.Write8(0x700009, level); // SRAM_SMAS_InitialSelectedLevel
    WriteControllerPluggedFlags();
    bus_.Write8(0x7FFF00, gameX2);
    LaunchGame(gameX2);
}

void Cartridge::ReturnToShell(bool toGameSelect) {
    // SMAS_ResetToSMASTitleScreen_Main -- see the class comment.
    detour_.reset(); // a detour's host is abandoned with the rest
    EndTesting();    // and a test level is over
    irq_.SetHandlerMayWaitForHBlank(false);
    ppu_.ClearObjGuestTags(); // GuGFX: the shell's sprites are its own
    ppu_.ClearObjTints();
    ppu_.ClearBgTints();
    ppu_.ClearBgGuestTags();
    ppu_.ClearOverlayObjs();
    guestDirector_.Clear();
    ConstructSubgames();
    ConstructShell();
    if (toGameSelect) {
        boot_->ResetToGameSelect();
    } else {
        boot_->ResetToTitleScreen();
    }
}

void Cartridge::CarryChecks() {
    auto carry = [this](std::vector<uint32_t> checks) {
        carriedChecks_.insert(carriedChecks_.end(), checks.begin(), checks.end());
    };
    if (smb1_) carry(smb1_->TakeChecks());
    if (smbll_) carry(smbll_->TakeChecks());
    if (smb2u_) carry(smb2u_->TakeChecks());
    if (smb3_) carry(smb3_->TakeChecks());
    if (smb3_) {
        const auto changes = smb3_->TakeInventoryChanges();
        carriedInventory_.insert(carriedInventory_.end(), changes.begin(), changes.end());
        const auto uses = smb3_->TakeInventoryUses();
        carriedInventoryUses_.insert(carriedInventoryUses_.end(), uses.begin(), uses.end());
    }
    auto effects = [this](std::vector<uint16_t> taken) {
        carriedStartEffects_.insert(carriedStartEffects_.end(), taken.begin(), taken.end());
    };
    if (smb1_) effects(smb1_->TakeStartEffectsUsed());
    if (smbll_) effects(smbll_->TakeStartEffectsUsed());
    if (smb2u_) effects(smb2u_->TakeStartEffectsUsed());
    auto deaths = [this](int lives, int kills) {
        carriedDeaths_ += lives;
        for (int k = 0; k < kills; ++k) deathLinkKillEnds_.push_back(frames_ + kDeathLinkWindow);
    };
    if (smb1_) deaths(smb1_->TakeDeaths(), smb1_->TakeDeathLinkKills());
    if (smbll_) deaths(smbll_->TakeDeaths(), smbll_->TakeDeathLinkKills());
    if (smb2u_) deaths(smb2u_->TakeDeaths(), smb2u_->TakeDeathLinkKills());
    if (smb3_) deaths(smb3_->TakeDeaths(), smb3_->TakeDeathLinkKills());
}

std::vector<uint32_t> Cartridge::TakeChecks() {
    CarryChecks();
    return std::exchange(carriedChecks_, {});
}

std::vector<std::pair<uint16_t, int>> Cartridge::TakeInventoryChanges() {
    CarryChecks();
    return std::exchange(carriedInventory_, {});
}

std::vector<uint16_t> Cartridge::TakeInventoryUses() {
    CarryChecks();
    return std::exchange(carriedInventoryUses_, {});
}

std::vector<uint16_t> Cartridge::TakeStartEffectsUsed() {
    CarryChecks();
    return std::exchange(carriedStartEffects_, {});
}

int Cartridge::TakeDeaths() {
    CarryChecks();
    while (!deathLinkKillEnds_.empty() && deathLinkKillEnds_.front() < frames_) {
        deathLinkKillEnds_.pop_front(); // a kill whose life was never taken (it cannot happen; a guard)
    }
    int lives = std::exchange(carriedDeaths_, 0);
    while (lives > 0 && !deathLinkKillEnds_.empty()) {
        --lives; // a death DeathLink caused: not sent back out
        deathLinkKillEnds_.pop_front();
    }
    return lives;
}

bool Cartridge::KillForDeathLink() {
    switch (ActiveGameX2()) {
        case kGameX2SMB1: return smb1_ && smb1_->KillForDeathLink();
        case kGameX2SMBLL: return smbll_ && smbll_->KillForDeathLink();
        case kGameX2SMB2U: return smb2u_ && smb2u_->KillForDeathLink();
        case kGameX2SMB3: return smb3_ && smb3_->KillForDeathLink();
        default: return false; // the shell
    }
}

std::optional<uint8_t> Cartridge::TakeLevelIntro() {
    const bool smb1 = smb1_ && smb1_->TakeLevelIntro(), smbll = smbll_ && smbll_->TakeLevelIntro();
    const bool smb2 = smb2u_ && smb2u_->TakeLevelIntro(), smb3 = smb3_ && smb3_->TakeLevelIntro();
    if (InDetour()) return std::nullopt;
    if (smb1) return uint8_t{0};
    if (smbll) return uint8_t{1};
    if (smb2) return uint8_t{2};
    if (smb3) return uint8_t{3};
    return std::nullopt;
}

} // namespace Games::SMAS
