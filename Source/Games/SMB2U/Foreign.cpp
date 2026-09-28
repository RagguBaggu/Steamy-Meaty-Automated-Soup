// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): SMB2U as the
// guest. Not in the cartridge; none of it runs unless Cartridge starts the
// game with StartForeignLevel.
//
// The way in is the reset (which unpacks the save buffer's world, level and
// lives: Boot::PrepareDetourLaunch put the content's there), then what the
// character select leaves behind for the level without the screen itself:
// the character's data (CODE_12FA39), CODE_1189EC's set-up with the level
// preview's graphics streamed one chunk a VBlank as they are behind the
// select screen, and Mode 1. Then the path the select returns to: the fresh
// sublevel state, the preview and the level (CODE_11817F onwards).
//
// The way out is CODE_118B8D, which every level exit reaches: a death, a
// clear (7-2's before the ending) or a warp jar (LeaveLevel_CODE_118B8D).
//
// As a host, the preview (CODE_118921) notes a slot whose level-map entry
// names another game's level, and shows as ever (the slot's world and level).
// The level load's loop (CODE_1181A8) then plays the other game's level in
// place of the sublevel and its main loop: it asks Cartridge for it, waits
// on the fiber for the result, and leaves as SMB2U's own level would, through
// CODE_118B8D with the exit action the result stands for:
//  - cleared or cleared-boss: 3 -- the bonus chance and the next slot (or
//    world, or 7-2's ending: the slot's own);
//  - died: PlayerState07_Dead's life and action (1, or 2 on the last);
//  - quit: back to the shell.
// CODE_118B8D reports no check for it: the guest reported its own.

#include "Games/SMB2U/Game.h"

#include <utility>

#include "Core/Fiber.h"
#include "Games/Common/ForeignContent.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    foreignStart_ = start;
    foreignResult_ = ForeignResult::None;
    Init(Entry::ForeignLevel);
}

void Game::ForeignEnterLevel() {
    W8(Ram::Player_CurrentLifeCount, foreignStart_.lives);
    // AfterTitleScreen_CODE_11815B's writes, up to the character select.
    W8(0x06BF, static_cast<uint8_t>(R8(0x06BF) + 1));
    W8(0x059E, 0x02);
    W8(0x02E6, 0xFF);
    W8(0x0217, 0x00);
    // The character select's leavings. The character is Mario until the
    // character profiles (plan §6) choose one.
    W8(Ram::Player_CharacterGFXSet, 0x00);
    LoadCharacterData_CODE_12FA39();
    W8(Ram::Global_UploadLevelPreviewGraphicsIndex, 0x10);
    W8(0x0217, static_cast<uint8_t>(R8(0x0217) + 1));
    BufferLevelPreviewPaletteData();
    ResetColorSettings_CODE_14D194();
    ResetBGLayerPositions();
    W8(0x0636, 0xA5);
    W8(0x0404, R8(Ram::Player_CharacterGFXSet));
    W8(0x0405, R8(Ram::Level_CurrentWorld));
    EnableNmi_CODE_11913B();
    while ((R16(Ram::Global_UploadLevelPreviewGraphicsIndex) & 0x00FF) != 0) {
        WaitForVBlank_Global(FBlank::Keep);
    }
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    // CODE_11817F's path on from the character select.
    ResetSublevelState_CODE_118896();
    LevelPreviewHoldAndExit_CODE_118921();
    W8(0x0547, 0xFF);
    LoadLevel_CODE_1181A8(); // the level; it never returns here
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

void Game::EndForeignLevel(ForeignResult result) {
    foreignResult_ = result;
    for (;;) {
        Soup::Fiber::YieldToHost();
    }
}

void Game::HostNoteForeignSlot() {
    hostSlot_.reset();
    if (!RandoLevelShuffleOn() || rando_.inContent) {
        return;
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    if (slot < options_.levelMap.size()) {
        hostSlot_ = ForeignRequestFor(options_.levelMap[slot], R8(Ram::Player_CurrentLifeCount));
    }
}

void Game::HostPlayForeignLevel() {
    hostResult_ = ForeignResult::None;
    hostRequest_ = hostSlot_;
    while (hostResult_ == ForeignResult::None) {
        Soup::Fiber::YieldToHost(); // Cartridge runs it; the result comes back here
    }
    uint8_t action = 0x03;
    switch (std::exchange(hostResult_, ForeignResult::None)) {
        case ForeignResult::Died:
            action = 0x01;
            if (Dec8(Ram::Player_CurrentLifeCount) == 0) ++action;
            break;
        case ForeignResult::Quit:
            ExitToShell();
            break;
        default:
            break;
    }
    W8(Ram::Level_ExitLevelAction, action);
}

} // namespace Games::SMB2U
