// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): The Lost Levels as the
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
// moves the run on the way The Lost Levels' own end of that kind would:
//  - cleared: the flagpole walk's end (AdvanceToNextLevel, with its 9-4
//    roll-over into world A);
//  - cleared-boss: AdvanceToNextWorld (8 on to 9 or A, hard mode) without
//    the Toad cutscene; the 8-4 and D-4 slots play Peach's instead, as
//    $0EC4 -- which those castles' own load sets -- would choose;
//  - died: PlayerState06_ShowLevelIntro's life lost -- a game over, or the
//    slot again;
//  - quit: back to the shell.

#include "Games/SMBLL/Game.h"

#include <utility>

#include "Games/Common/ForeignContent.h"

namespace Games::SMBLL {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    slotGuest_ = start.player.guest; // another game's character as the level's guest player (R6.4)
    foreignResult_ = ForeignResult::None;
    TitleScreen_State00_Initialize();
    // TitleScreen_State02_StartTitleMusic's new-game bytes (not its music or
    // its level entry): without them the player starts with a small status
    // and a big body ($0754 = 0), and every power-up flips the size wrongly.
    unknownRAM0757_ = 0x01;
    playerCurrentSize_ = 0x01;
    // The character (R4 unit 6), as the title menu picks him: $0753 (Luigi's
    // gravity, palette and name) and $0EC2 (his graphics and turn), set
    // before the title's Start uploads the pose.
    currentCharacter_ = start.player.character == 1 ? 0x01 : 0x00;
    unknownRAM0EC2_ = currentCharacter_;
    timers0788_[0x2A] = 0x01; // TitleScreen_StartGame's own wait, over
    TitleScreen_StartGame();
    playerCurrentLifeCount_ = start.lives;
    // His power-up: $0756 (0 small, 1 big, 2 fire) and the size it means.
    playerCurrentPowerUp_ = start.player.powerUp > 2 ? 0x02 : start.player.powerUp;
    playerCurrentSize_ = playerCurrentPowerUp_ == 0 ? 0x01 : 0x00;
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
    if (!RandoLevelShuffleOn() || currentWorld_ >= 0x0D) {
        return false;
    }
    const size_t slot = static_cast<size_t>((currentWorld_ << 2) | (currentLevelNumberDisplay_ & 0x03));
    if (slot >= options_.levelMap.size()) {
        return false;
    }
    const std::optional<ForeignRequest> request = ForeignRequestFor(options_.levelMap[slot], playerCurrentLifeCount_, static_cast<uint16_t>(slot));
    if (!request) {
        return false;
    }
    switch (std::exchange(hostResult_, ForeignResult::None)) {
        case ForeignResult::None:
            hostRequest_ = request; // Cartridge runs it after this frame
            return true;
        case ForeignResult::Cleared:
            // PlayerState05_LevelEndWalk's tail.
            ++currentLevelNumberDisplay_;
            AdvanceToNextLevel();
            return true;
        case ForeignResult::ClearedBoss:
            if (currentWorld_ == 0x07 || currentWorld_ == 0x0C) {
                // 8-4 and D-4: Peach's cutscene (past the bridge).
                unknownRAM0EC4_ = 0x01;
                currentState_ = 0x01;
                gameMode_ = 0x02;
                return true;
            }
            AdvanceToNextWorld();
            return true;
        case ForeignResult::Died:
            // PlayerState06_ShowLevelIntro, from the slot's start.
            fadeDirection_ = 0x01;
            unknownRAM0E67_ = 0x01;
            copyOfDisableSpriteOAMResetFlag_ = 0x00;
            --playerCurrentLifeCount_;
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

} // namespace Games::SMBLL
