// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): SMB3 as the
// guest. Not in the cartridge; none of it runs unless Cartridge starts the
// game with StartForeignLevel.
//
// The way in: the reset and CODE_208051 as always; then the new game's map
// state (CODE_2080B9) for the level's world, the player on the level's map
// panel, and the map loaded (CODE_2080E5) with the screen left dark, never
// shown. The tile under the player (SMB3_GetOverworldTilePlayerIsOn_Main)
// is what the map engine would have read when A was pressed on the panel,
// and it picks the boss music bank on the way in. Then the way the map
// engine enters a level (CODE_208516: the iris, CODE_29BF84's pick by map
// position, the level load).
//
// The way out is CODE_208F7C, which every return from a level reaches: the
// goal, a death ($0713), an end-of-level pipe, a wand, Bowser's end.

#include "Games/SMB3/Game.h"

#include "Core/Fiber.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    foreignStart_ = start;
    foreignResult_ = ForeignResult::None;
    Init(Entry::ForeignLevel);
}

void Game::ForeignEnterLevel() {
    const uint16_t panel = foreignStart_.id;
    const uint8_t world = static_cast<uint8_t>(panel >> 12), row = static_cast<uint8_t>((panel >> 8) & 0x0F);
    const uint8_t column = static_cast<uint8_t>(panel);
    W8(Ram::Global_CurrentWorld, world);
    W8(Ram::Level_Player_CurrentCharacter, 0x00);
    // The title's graphics: only the title uploads the status bar's
    // (SMB3_Bank45Graphics_StatusBar at VRAM $4800); the map and the level
    // load over the rest.
    LoadTitleScreenGraphics();
    NewGame_CODE_2080B9();
    MapLoad_CODE_2080E5();
    W8(Ram::Level_Player_MariosLives, foreignStart_.lives); // (the new game's set-up gives its own)
    // On the panel, as the map engine leaves the player standing there (the
    // map load puts the player back where the last level was entered from,
    // so this comes after it).
    W8(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(row << 4));
    W8(Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(column >> 4));
    W8(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(column << 4));
    RunLevelEngine(0x238DD8, 0x00, 0x00, 0x00); // SMB3_GetOverworldTilePlayerIsOn_Main
    W8(Ram::Overworld_OWSprIDBeingEntered, 0x00);
    // Black already: CODE_208516's fade-out ends at once.
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x00);
    MainFlow(Next::Level_208516);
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

} // namespace Games::SMB3
