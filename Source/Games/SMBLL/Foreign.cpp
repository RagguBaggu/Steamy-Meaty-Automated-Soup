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

#include "Games/SMBLL/Game.h"

namespace Games::SMBLL {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    foreignResult_ = ForeignResult::None;
    TitleScreen_State00_Initialize();
    timers0788_[0x2A] = 0x01; // TitleScreen_StartGame's own wait, over
    TitleScreen_StartGame();
    playerCurrentLifeCount_ = start.lives;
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

} // namespace Games::SMBLL
