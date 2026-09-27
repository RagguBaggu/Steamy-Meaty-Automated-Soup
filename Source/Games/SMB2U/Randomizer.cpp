// The randomizer's level shuffle for SMB2U (docs/RANDOMIZER_PLAN.md §4.3).
// Not in the cartridge: none of this runs unless Options::levelMap is set,
// which only the app does, for a Randomizer-mode file.
//
// The scheme is SMB1's (see Games/SMB1/Randomizer.cpp): while a level plays,
// the game's own counters hold the *content* level's coordinates, so it
// plays exactly as at home -- its world's graphics and palettes (every upload
// reads Level_CurrentWorld), its Hawkmouth (which reads $0629, the level's
// number in its world, to know a boss level), its bosses and its warp jar.
// SMB2U's counters are Level_CurrentLevel ($0533, 1-1 = 0 to 7-2 = 19),
// Level_CurrentWorld ($0635) and $0629, plus the checkpoint a death reloads
// (Player_CheckpointLevel..EntranceType, $04E8-$04EB).
//
//  - In: the top of CODE_118921, the level preview, which every way into a
//    level passes through (a new game, the next level, a new world, a warp,
//    a continue) after character select. A content level starts at
//    sublevel 0, page 0: every level-to-level exit in the cartridge leads
//    there (checked over all 20 levels' entrance tables with the decoder).
//    A death also passes through here, already in the content, and keeps
//    it: the checkpoint says where.
//  - Out: CODE_118B8D, the level left. A clear (action 3) and a game over
//    (2) put the slot back first, so the clear's "next world?" test and
//    7-2's ending, and the continue's "world * 3", are the slot's; a clear
//    then goes on to slot + 1 rather than through the content's own exit
//    (LevelCleared_CODE_118DF9). A warp (4 and up) works out its world from
//    the content's, as at home, and that world is a slot. SaveGame records
//    the slot's checkpoint level.
//  - Shown: the world number, the level squares and the preview's picture
//    are the slot's (WorldAndLifeStripes_CODE_118812, CODE_14D2xx,
//    UploadLevelPreviewLevelTilemap). $0629 itself stays the content's.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {
constexpr uint32_t kDATA_11C9B4 = 0x11C9B4; // each world's first level, and one past the last
constexpr size_t kLevelCount = 20;
constexpr uint32_t kLevelInWorld = 0x0629;
} // namespace

bool Game::RandoLevelShuffleOn() const {
    return rando_.armed && options_.levelMap.size() == kLevelCount;
}

uint8_t Game::RandoWorldOfLevel(uint8_t level) const {
    uint8_t world = 0;
    while (world < 6 && level >= R8(kDATA_11C9B4 + world + 1u)) {
        ++world;
    }
    return world;
}

uint8_t Game::RandoShownLevel() const {
    return rando_.inContent ? rando_.slot : R8(Ram::Level_CurrentLevel);
}

void Game::RandoEnterSlot() {
    if (!RandoLevelShuffleOn() || rando_.inContent) {
        return;
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    if (slot >= kLevelCount) {
        return;
    }
    const uint16_t content = options_.levelMap[slot];
    if (content >= kLevelCount) {
        return;
    }
    rando_.inContent = true;
    rando_.slot = slot;
    const uint8_t level = static_cast<uint8_t>(content);
    const uint8_t world = RandoWorldOfLevel(level);
    W8(Ram::Level_CurrentLevel, level);
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(0x0535, 0x00); // the page
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(level - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, level);
    W8(Ram::Player_CheckpointSublevel, 0x00);
    W8(Ram::Player_CheckpointScreen, 0x00);
}

void Game::RandoLeaveToSlot() {
    if (!rando_.inContent) {
        return;
    }
    const uint8_t world = RandoWorldOfLevel(rando_.slot);
    W8(Ram::Level_CurrentLevel, rando_.slot);
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(rando_.slot - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, rando_.slot);
    rando_.inContent = false;
}

} // namespace Games::SMB2U
