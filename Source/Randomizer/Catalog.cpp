#include "Randomizer/Catalog.h"

#include <array>

namespace Randomizer {

namespace {

using T = Theme;

// SMB1: eight worlds of four, slot world * 4 + level. The themes follow the
// area types in SMB1_LevelData_LevelIDsAndTileset (ground, underground,
// water, castle), with the ground levels built from treetops, mushrooms and
// bridges (x-3, 2-3/7-3's bridge) called athletic.
constexpr std::array<LevelEntry, 32> kSmb1 = {{
    {0, 0, T::Overworld, false}, {0, 1, T::Underground, false}, {0, 2, T::Athletic, false}, {0, 3, T::Castle, true},
    {1, 0, T::Overworld, false}, {1, 1, T::Underwater, false},  {1, 2, T::Athletic, false}, {1, 3, T::Castle, true},
    {2, 0, T::Overworld, false}, {2, 1, T::Overworld, false},   {2, 2, T::Athletic, false}, {2, 3, T::Castle, true},
    {3, 0, T::Overworld, false}, {3, 1, T::Underground, false}, {3, 2, T::Athletic, false}, {3, 3, T::Castle, true},
    {4, 0, T::Overworld, false}, {4, 1, T::Overworld, false},   {4, 2, T::Athletic, false}, {4, 3, T::Castle, true},
    {5, 0, T::Overworld, false}, {5, 1, T::Overworld, false},   {5, 2, T::Athletic, false}, {5, 3, T::Castle, true},
    {6, 0, T::Overworld, false}, {6, 1, T::Underwater, false},  {6, 2, T::Athletic, false}, {6, 3, T::Castle, true},
    {7, 0, T::Overworld, false}, {7, 1, T::Overworld, false},   {7, 2, T::Overworld, false}, {7, 3, T::Castle, true},
}};

// The Lost Levels: thirteen worlds of four -- 1-8, then 9 (world index 8),
// then A-D (9-12) -- slot world * 4 + level. The themes are each level's
// main area type (SMBLL_LevelIDsAndTileset at its DATA_0FE06D index).
// World 9 has no boss: its castle, 9-3, ends like any level, and the world
// moves on to A after 9-4's flag (CODE_0DB0B0). A-D reuse areas of worlds
// 1-4; hard mode ($07FB) is what makes them A-D, and it travels with them.
constexpr std::array<LevelEntry, 52> kSmbll = {{
    {0, 0, T::Overworld, false}, {0, 1, T::Underground, false}, {0, 2, T::Overworld, false}, {0, 3, T::Castle, true},
    {1, 0, T::Overworld, false}, {1, 1, T::Overworld, false}, {1, 2, T::Overworld, false}, {1, 3, T::Castle, true},
    {2, 0, T::Overworld, false}, {2, 1, T::Underwater, false}, {2, 2, T::Overworld, false}, {2, 3, T::Castle, true},
    {3, 0, T::Overworld, false}, {3, 1, T::Overworld, false}, {3, 2, T::Overworld, false}, {3, 3, T::Castle, true},
    {4, 0, T::Overworld, false}, {4, 1, T::Underground, false}, {4, 2, T::Overworld, false}, {4, 3, T::Castle, true},
    {5, 0, T::Overworld, false}, {5, 1, T::Underwater, false}, {5, 2, T::Overworld, false}, {5, 3, T::Castle, true},
    {6, 0, T::Overworld, false}, {6, 1, T::Overworld, false}, {6, 2, T::Overworld, false}, {6, 3, T::Castle, true},
    {7, 0, T::Overworld, false}, {7, 1, T::Overworld, false}, {7, 2, T::Overworld, false}, {7, 3, T::Castle, true},
    {8, 0, T::Overworld, false}, {8, 1, T::Underwater, false}, {8, 2, T::Castle, false}, {8, 3, T::Underwater, false},
    {9, 0, T::Overworld, false}, {9, 1, T::Underground, false}, {9, 2, T::Overworld, false}, {9, 3, T::Castle, true},
    {10, 0, T::Overworld, false}, {10, 1, T::Underwater, false}, {10, 2, T::Overworld, false}, {10, 3, T::Castle, true},
    {11, 0, T::Overworld, false}, {11, 1, T::Overworld, false}, {11, 2, T::Overworld, false}, {11, 3, T::Castle, true},
    {12, 0, T::Overworld, false}, {12, 1, T::Overworld, false}, {12, 2, T::Overworld, false}, {12, 3, T::Castle, true},
}};

// SMB2U: seven worlds of three, world 7 of two -- 20 levels, slot =
// Level_CurrentLevel (1-1 = 0 to 7-2 = 19). A world's last level (x-3, and
// 7-2) is its boss level: clearing it moves the run to the next world
// (LevelCleared_CODE_118DF9), and 7-2's clear is the ending. Themes are
// rough until the cross-game shuffle (R4) needs them finer.
constexpr std::array<LevelEntry, 20> kSmb2u = {{
    {0, 0, T::Overworld, false}, {0, 1, T::Underground, false}, {0, 2, T::Castle, true},
    {1, 0, T::Overworld, false}, {1, 1, T::Underground, false}, {1, 2, T::Castle, true},
    {2, 0, T::Athletic, false},  {2, 1, T::Overworld, false},   {2, 2, T::Castle, true},
    {3, 0, T::Overworld, false}, {3, 1, T::Overworld, false},   {3, 2, T::Castle, true},
    {4, 0, T::Overworld, false}, {4, 1, T::Underground, false}, {4, 2, T::Castle, true},
    {5, 0, T::Overworld, false}, {5, 1, T::Underground, false}, {5, 2, T::Castle, true},
    {6, 0, T::Athletic, false},  {6, 1, T::Castle, true},
}};

} // namespace

std::span<const LevelEntry> Levels(uint8_t game) {
    switch (game) {
        case 0: return kSmb1;
        case 1: return kSmbll;
        case 2: return kSmb2u;
        default: return {};
    }
}

int ShuffleGroup(uint8_t game, const GameSettings& settings, const LevelEntry& entry) {
    if (game != 1) {
        return 0;
    }
    switch (settings.lostLevelsWorlds) {
        case LostLevelsWorlds::OneToEight: return entry.world < 8 ? 0 : -1;
        case LostLevelsWorlds::NineThenAToD: return entry.world <= 8 ? 0 : 1;
        case LostLevelsWorlds::AllTogether: return 0;
    }
    return -1;
}

bool LevelShuffleAvailable(uint8_t game, LevelShuffle mode) {
    switch (mode) {
        case LevelShuffle::Off: return true;
        case LevelShuffle::WithinWorld:
        case LevelShuffle::AnyWorld: return !Levels(game).empty();
        case LevelShuffle::OtherGames: return false; // R4
    }
    return false;
}

bool SettingsAvailable(uint8_t game, const GameSettings& settings) {
    // Only the same-game level shuffle is built so far (plan R2); the
    // enemies (R3) and the cross-game options (R4-R6) are not.
    return LevelShuffleAvailable(game, settings.levels) && !settings.matchThemes &&
           settings.enemies == EnemyShuffle::Off && !settings.waterEnemiesAnywhere && !settings.randomCharacter;
}

} // namespace Randomizer
