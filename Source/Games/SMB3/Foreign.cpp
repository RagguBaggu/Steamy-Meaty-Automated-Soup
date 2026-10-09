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
//
// As a host, a map panel whose level-map entry names another game's level is
// entered as ever (the iris closes on it), and once CODE_29BF84 has picked
// the level, HostForeignLevel plays the other game's instead: it asks
// Cartridge for it, waits on the fiber for the result, and goes where the
// level loop's end goes (CODE_208F76) with the level's outcome in SMB3's own
// terms -- so the map does the rest as for SMB3's own level:
//  - cleared: $0713 = 0, the panel cleared (a fortress's lock breaks on the
//    map's side, keyed by the panel);
//  - cleared-boss: the same, and for an airship slot the wand ($073D), so
//    the throne room and the next world follow;
//  - died: $0713 set: a life lost on the map, or the game over;
//  - quit: back to the shell.
// The panel's own clear is not a check: the guest reported its level's.

#include "Games/SMB3/Game.h"

#include <algorithm>
#include <utility>

#include "Core/Fiber.h"
#include "Games/Common/ForeignContent.h"
#include "Randomizer/Characters.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    slotGuest_ = start.player.guest; // another game's character as the level's guest player (R6.4)
    foreignStart_ = start;
    foreignResult_ = ForeignResult::None;
    Init(Entry::ForeignLevel);
}

void Game::ForeignEnterLevel() {
    const uint16_t panel = foreignStart_.id;
    const uint8_t world = static_cast<uint8_t>(panel >> 12), row = static_cast<uint8_t>((panel >> 8) & 0x0F);
    const uint8_t column = static_cast<uint8_t>(panel);
    W8(Ram::Global_CurrentWorld, world);
    // The character (R4 unit 6): $0726, and his own copies of everything
    // below (the map's tables are per player). A one-player game as Luigi
    // reads pad 1 (PollJoypadInputs).
    const uint8_t player = foreignStart_.player.character == 1 ? 0x01 : 0x00;
    W8(Ram::Level_Player_CurrentCharacter, player);
    // The title's graphics: only the title uploads the status bar's
    // (SMB3_Bank45Graphics_StatusBar at VRAM $4800); the map and the level
    // load over the rest.
    LoadTitleScreenGraphics();
    NewGame_CODE_2080B9();
    MapLoad_CODE_2080E5();
    W8(Ram::Level_Player_MariosLives + player, foreignStart_.lives); // (the new game's set-up gives its own)
    // His power-up, which CODE_23C0CD copies into the level ($BB).
    W8(0x0747 + player, foreignStart_.player.powerUp > 6 ? 0x00 : foreignStart_.player.powerUp);
    // On the panel, as the map engine leaves the player standing there (the
    // map load puts the player back where the last level was entered from,
    // so this comes after it).
    W8(Ram::Overworld_Mario_YPosLo + player, static_cast<uint8_t>(row << 4));
    W8(Ram::Overworld_Mario_XPosHi + player, static_cast<uint8_t>(column >> 4));
    W8(Ram::Overworld_Mario_XPosLo + player, static_cast<uint8_t>(column << 4));
    RunLevelEngine(0x238DD8, 0x00, 0x00, 0x00); // SMB3_GetOverworldTilePlayerIsOn_Main
    W8(Ram::Overworld_OWSprIDBeingEntered, foreignStart_.mapSprite); // 0: the panel; $02: its world's airship
    startHerePending_ = foreignStart_.startHere;
    // Black already: CODE_208516's fade-out ends at once.
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x00);
    MainFlow(Next::Level_208516);
}

// ForeignStart::startHere, the editor's "Play from here" (not in the
// cartridge), in the level's first load. Before the loader: the camera's
// screen in $0211, by which the header's alternate-area groups are picked
// ($C0 | the screen, "used when the player enters on that screen"). After
// it, before the first screen's columns:
//  - the player at the spot, X on a metatile's middle as CODE_29E11A puts a
//    pipe's arrival (so the first frame's $B9 is never 0);
//  - the camera $80 left of him as CODE_29E1A9 puts it, within the level,
//    and Layer 2 at half;
//  - the loaders' start column from the camera as CODE_29E1CD leaves it, with
//    the pipe exit's step back a screen (PipeExit_CODE_208E81, $25 being 0);
//  - no entrance ($0545: a pipe, a drop), which belongs to the level's start.
// The camera's Y is the header's.
// A vertical level (the cartridge enters one only on its top or bottom
// screen, CODE_2099A0) starts on the spot's screen the way it starts on its
// bottom one: $0376 and $13 the screen (CODE_209CC1's rows, the iris), the
// player's Y as that screen and his offset in it, which CODE_23C10B turns
// into his Y and the camera's ($0542/$0543, that screen's). The spot's Y is
// the canvas's, 240 pixels to a screen.
void Game::StartHere(bool beforeLoader) {
    const int x = foreignStart_.startX;
    if (beforeLoader) {
        W8(0x0211, static_cast<uint8_t>(std::max(x - 0x80, 0) >> 8));
        return;
    }
    startHerePending_ = false;
    if (R8(Ram::Level_IsVerticalLevelFlag) != 0) {
        constexpr int kScreenHeight = 15 * 16;
        const int screens = R8(Ram::Level_ScreensInLvl) + 1;
        const int py = std::clamp(static_cast<int>(foreignStart_.startY), 0, screens * kScreenHeight - 0x20);
        const int screen = py / kScreenHeight;
        const int px = (std::clamp(x, 0, 0xF0) & ~0x0F) | 0x08;
        W8(0x0376, static_cast<uint8_t>(screen));
        W8(0x13, static_cast<uint8_t>(screen));
        W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(screen));
        W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(py % kScreenHeight));
        W8(Ram::Level_Player_XPosHi, 0x00);
        W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(px));
        W8(Ram::Level_EntranceSettings, 0x00);
        startHereFirstFrame_ = true;
        return;
    }
    const int width = (R8(Ram::Level_ScreensInLvl) + 1) * 0x100;
    const int px = (std::clamp(x, 0, width - 0x10) & ~0x0F) | 0x08;
    const int py = std::clamp(static_cast<int>(foreignStart_.startY), 0, 0x1A0);
    W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(px >> 8));
    W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(px));
    W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(py >> 8));
    W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(py));
    const int camera = std::clamp(px - 0x80, 0, width - 0x100);
    W8(0x0210, static_cast<uint8_t>(camera));
    W8(0x12, static_cast<uint8_t>(camera >> 8));
    W8(0x0211, static_cast<uint8_t>(camera >> 8));
    W8(0x0212, static_cast<uint8_t>(camera >> 1));
    W8(0x0213, static_cast<uint8_t>(camera >> 9));
    W8(0xB7, static_cast<uint8_t>(camera));
    ColumnFromPosition_CODE_2097BA(static_cast<uint8_t>(camera >> 8));
    W8(0x23, static_cast<uint8_t>(R8(0x23) - 0x10));
    W8(Ram::Level_EntranceSettings, 0x00);
    startHereFirstFrame_ = true;
}

ForeignPlayer Game::ForeignPlayerNow() const {
    // $0747+p: CODE_23C286 writes every change to $BB back to it (a death's
    // too, which leaves it small).
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 1;
    return {player, R8(0x0747 + player)};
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

std::optional<Game::Next> Game::HostForeignLevel(bool battle) {
    // A pack map's panel naming another game's level (Smb3MapOverlay::
    // foreign), or a randomizer slot dealt one.
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    std::optional<ForeignRequest> request = battle ? std::nullopt : PackMapForeign();
    const int slot = request ? -1 : RandoSlotBeingEntered(battle);
    if (!request && slot < 0) {
        return std::nullopt;
    }
    if (!request) {
        request = ForeignRequestFor(options_.levelMap[static_cast<size_t>(slot)], R8(Ram::Level_Player_MariosLives + player),
                                    static_cast<uint16_t>(slot));
    }
    if (!request) {
        return std::nullopt;
    }
    // Blank the screen before Cartridge takes the snapshot. The loading
    // screen ("MARIO START!") is up here, and the restored machine would show
    // it again until the map's first NMI, through the map's whole music
    // upload. A native level's exit fades to black first.
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Reg::ScreenDisplayRegister, 0x80);
    // "Always play as" his own character (R6.4): the other game's level plays
    // him as its guest, from his profile -- so his power-up ($0747) goes
    // there now, and comes back from it once the level is over (the map
    // shows it).
    const bool playsHimself = options_.playAs >= 0 && options_.characterProfiles &&
                              Randomizer::CharacterGame(static_cast<Randomizer::Character>(options_.playAs)) == 3 &&
                              Randomizer::CharacterIndex(static_cast<Randomizer::Character>(options_.playAs)) == player;
    if (playsHimself) profileReports_.push_back({player, R8(0x0747 + player)});
    // A Starman used from the map's inventory: CODE_23BFA7 would start the
    // level with it (and use the flag up). The other game's level starts with
    // it instead; left set, it went unused there and came back later in one
    // of SMB3's own.
    if (request && R8(Ram::Overworld_UsedReserveStarFlag) != 0) {
        request->start.star = true;
        W8(Ram::Overworld_UsedReserveStarFlag, static_cast<uint8_t>(R8(Ram::Overworld_UsedReserveStarFlag) - 1));
    }
    // The run, saved as the map's SAVE row saves it (CODE_29EEBC): the score
    // into the player's record, then SMB3_SaveGame_Main (Foreign.h).
    SaveBeforeForeignLevel(bus_, [this, player] {
        const uint32_t score = IndividualPlayerData::Score(player);
        W8(score + 0, R8(Ram::Level_Player_CurrentScoreHi));
        W8(score + 1, R8(Ram::Level_Player_CurrentScoreMid));
        W8(score + 2, R8(Ram::Level_Player_CurrentScoreLo));
        SaveGame_CODE_00922D();
    });
    hostResult_ = ForeignResult::None;
    hostRequest_ = request;
    while (hostResult_ == ForeignResult::None) {
        Soup::Fiber::YieldToHost(); // Cartridge runs it; the result comes back here
    }
    checkPanel_ = 0; // the guest reported its level's check
    checkMapSprite_ = 0;
    const ForeignResult result = std::exchange(hostResult_, ForeignResult::None);
    if (result == ForeignResult::Quit) {
        ExitToShell();
    }
    if (playsHimself) {
        const uint8_t powerUp = options_.powerUps[player];
        W8(0x0747 + player, powerUp > 6 ? 0x00 : powerUp);
    }
    // The level's own load clears $7E3955 (CODE_208A53), which the entry
    // raised (CODE_208683) and which holds back every VBlank's release of a
    // wait. The detour replaced that load: without this, a game over's fade
    // (CODE_29E29D) waited forever on a black screen.
    W8(0x7E3955, 0x00);
    W8(0x0713, result == ForeignResult::Died ? 0x01 : 0x00);
    if (result == ForeignResult::ClearedBoss && slot >= 0 && Randomizer::Levels(3)[static_cast<size_t>(slot)].Boss()) {
        W8(0x073D + player, 0x01); // the airship's wand: the throne room next
    }
    // CODE_208F57's end of a level (its VBlank wait left out: the NMI is
    // still off here, as CODE_208680 left it before the level's load; the
    // register itself was blanked before the snapshot).
    W8(0x074A + player, 0x01);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    return Next::Level_208F76;
}

} // namespace Games::SMB3
