// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): SMB1 as the
// guest. Not in the cartridge; none of it runs unless Cartridge starts
// the game with StartForeignLevel.
//
// The start is the title's own: its first state's RAM set-up, then what its
// menu does on Start (TitleScreen_StartGame reads the world, level and
// lives from the save buffer, which Boot::PrepareDetourLaunch filled with
// the content's), so the next frame is the level's preview.
//
// The level ends at the first of:
//  - the flagpole walk's end (PlayerState05_LevelEndWalk) or a warp pipe:
//    cleared;
//  - the bridge falling in a castle (GameMode02_Cutscene leaves state $00):
//    cleared, the world's boss;
//  - a death, before the life is taken (PlayerState06_ShowLevelIntro):
//    lives are the host's;
//  - any way back to the shell (the X/Y quit, the pause menu's END): quit.
//
// As a host, a slot whose level-map entry names another game's level never
// loads a level of its own: the level preview's first step asks Cartridge for
// the other game's (HostForeignLevel), and on the frame the result is back
// moves the run on the way SMB1's own end of that kind would:
//  - cleared: the flagpole walk's end (the next slot, LoadNextSublevel);
//  - cleared-boss: the castle cutscene's end (Cutscene_Finish: the next
//    world) without the cutscene, which needs the castle on screen; the
//    eighth world's slot plays Peach's cutscene, which is the ending;
//  - died: PlayerState06_ShowLevelIntro's life lost -- a game over, or the
//    slot again (and so the other game's level again);
//  - quit: back to the shell.

#include "Games/SMB1/Game.h"
#include "Games/SMB1/Constants.h"

#include <utility>

#include "Games/Common/ForeignContent.h"
#include "Randomizer/Characters.h"

namespace Games::SMB1 {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    slotGuest_ = start.player.guest; // another game's character as the level's guest player (R6.4)
    foreignResult_ = ForeignResult::None;
    foreignPackLevel_ = start.packLevel;
    // The title's own first two states run first, behind a blank screen:
    // state 1 (LevelLoader) uploads the game's graphics and draws its
    // screens. Skipped, a detour from SMB3 or SMB2 showed their tiles on
    // the preview. The start itself is FinishForeignStart, where state 2
    // (the title music) would begin.
    foreignPending_ = start;
    TitleScreen_State00_Initialize();
}

// ForeignStart::star, on the level's first frame of play: as a star collected
// there (CollectPowerup's star, GuestPlayerCollect): his own game's for a
// guest player, and this game's timer and music.
void Game::ForeignStarAtStart() {
    foreignStar_ = false;
    if (Guest::PlayerEngine* player = GuestPlayerAcquire()) player->Give(Guest::Item::Star);
    timers0788_[kTimerStarPower] = 0x23;
    musicCh1_ = kLevelMusic_HaveStar;
}

void Game::FinishForeignStart() {
    const ForeignStart start = *std::exchange(foreignPending_, std::nullopt);
    foreignStar_ = start.star;
    // Title state 2's own work, without its music: Level_State02_EnterLevel
    // resets what the preview's screen clear (the loader's stripe image 0)
    // needs, among them $0774. Without it the title's screens stayed under
    // the preview.
    freeMovementDebugFlag_ = 0;
    Level_State02_EnterLevel();
    // It also asks for a fade-in (the level's, from a dark screen), which
    // here would light up the title the loader drew, under the level's first
    // state -- and with $0ED6's title bit still set, X or Y at full
    // brightness quits to the shell (CODE_03823B). On the cartridge Start
    // finds the title lit and the level's first state fades it out; left
    // blank, that fade-out has nothing to do.
    fadeDirection_ = 0x00;
    // TitleScreen_State02_StartTitleMusic's new-game bytes (not its music or
    // its level entry): without them the player starts with a small status
    // and a big body ($0754 = 0), and every power-up flips the size wrongly.
    unknownRAM0757_ = 0x01;
    playerCurrentSize_ = 0x01;
    unknownRAM077F_ = 0x01;
    // The character (R4 unit 6): $0753, and $0EC2 for Luigi's graphics, which
    // the title's Start uploads the pose from. A one-player game as Luigi
    // reads pad 1 and names him (PollJoypadInputs, BufferStatusBarText).
    currentCharacter_ = start.player.character == 1 ? 0x01 : 0x00;
    unknownRAM0EC2_ = currentCharacter_;
    timers0788_[0x2A] = 0x01; // TitleScreen_StartGame's own wait, over
    TitleScreen_StartGame();
    playerCurrentLifeCount_ = start.lives;
    // "Play from here": the screen the level starts on, as a restart past
    // the checkpoint has it (Level_State00_InitializeLevelPreview reads it).
    if (start.startHere) currentStartingScreen_ = static_cast<uint8_t>(start.startX >> 8);
    // His power-up: $0756 (0 small, 1 big, 2 fire) and the size it means.
    playerCurrentPowerUp_ = start.player.powerUp > 2 ? 0x02 : start.player.powerUp;
    playerCurrentSize_ = playerCurrentPowerUp_ == 0 ? 0x01 : 0x00;
    // And what that fade-out does once the screen is black (CODE_03C2B8),
    // which a screen already blank skips: the title's tilemaps and sprites
    // cleared (they were left under the preview), and the level's reset.
    ClearTilemapsAfterFadeOut();
    ClearOAMBuffer();
    ResetAfterFadeOut();
}

ForeignPlayer Game::ForeignPlayerNow() const {
    return {currentCharacter_, playerCurrentPowerUp_};
}

ForeignResult Game::TakeForeignResult() {
    if (!foreign_) {
        return ForeignResult::None;
    }
    if (exitToShellRequested_) {
        exitToShellRequested_ = false;
        return ForeignResult::Quit;
    }
    const ForeignResult result = foreignResult_;
    foreignResult_ = ForeignResult::None;
    return result;
}

bool Game::EndForeignLevel(ForeignResult result) {
    if (!foreign_) {
        return false;
    }
    if (foreignResult_ == ForeignResult::None) {
        foreignResult_ = result;
    }
    return true;
}

bool Game::HostForeignLevel() {
    if (!RandoLevelShuffleOn() || currentWorld_ >= 8) {
        return false;
    }
    const size_t slot = static_cast<size_t>(((currentWorld_ & 0x07) << 2) | (currentLevelNumberDisplay_ & 0x03));
    const std::optional<ForeignRequest> request = ForeignRequestFor(options_.levelMap[slot], playerCurrentLifeCount_, static_cast<uint16_t>(slot));
    if (!request) {
        return false;
    }
    const ForeignResult hostResult = std::exchange(hostResult_, ForeignResult::None);
    // "Always play as" his own character (R6.4): the other game's level plays
    // him as its guest, from his profile -- so his power-up goes there now,
    // and comes back from it once the level is over.
    const bool playsHimself = options_.playAs >= 0 && options_.characterProfiles &&
                              Randomizer::CharacterGame(static_cast<Randomizer::Character>(options_.playAs)) == 0 &&
                              Randomizer::CharacterIndex(static_cast<Randomizer::Character>(options_.playAs)) == (currentCharacter_ & 0x01);
    if (playsHimself && hostResult != ForeignResult::None && hostResult != ForeignResult::Quit) {
        const uint8_t powerUp = options_.powerUps[currentCharacter_ & 0x01];
        playerCurrentPowerUp_ = powerUp > 2 ? 0x02 : powerUp;
        playerCurrentSize_ = playerCurrentPowerUp_ == 0 ? 0x01 : 0x00;
    }
    switch (hostResult) {
        case ForeignResult::None:
            if (playsHimself) profileReports_.push_back({currentCharacter_, playerCurrentPowerUp_});
            SaveBeforeForeignLevel(bus_, [this] { SaveGame(); }); // the run, saved (Foreign.h)
            hostRequest_ = request; // Cartridge runs it after this frame
            return true;
        case ForeignResult::Cleared:
            // PlayerState05_LevelEndWalk's tail.
            ++currentLevelNumberDisplay_;
            ++currentLevel_;
            currentStartingScreen_ = 0x00;
            SwapToOtherPlayer();
            LoadNextSublevel();
            return true;
        case ForeignResult::ClearedBoss:
            if (currentWorld_ >= 0x07) {
                // The eighth world: Peach's cutscene (past the bridge), the ending.
                currentState_ = 0x01;
                gameMode_ = 0x02;
                return true;
            }
            // Cutscene_Finish.
            currentLevel_ = 0x00;
            currentLevelNumberDisplay_ = 0x00;
            currentState_ = 0x00;
            ++currentWorld_;
            unknownRAM0BA5_ = 0x01;
            SwapToOtherPlayer();
            LoadLevelID();
            ++unknownRAM0757_;
            gameMode_ = 0x01;
            return true;
        case ForeignResult::Died:
            // PlayerState06_ShowLevelIntro, from the slot's start.
            fadeDirection_ = 0x01;
            unknownRAM0E67_ = 0x01;
            copyOfDisableSpriteOAMResetFlag_ = 0x00;
            --playerCurrentLifeCount_;
            ++deaths_; // DeathLink: the host takes the life, so the host counts it
            if (playerCurrentLifeCount_ & 0x80) { // no lives left
                currentState_ = 0x00;
                gameMode_ = 0x03;
                return true;
            }
            currentStartingScreen_ = 0x00;
            SwapToOtherPlayer();
            StartNextLevelAfterDeath();
            return true;
        case ForeignResult::Quit:
            exitToShellRequested_ = true;
            return true;
    }
    return true;
}

} // namespace Games::SMB1
