#include "Randomizer/Catalog.h"

#include <array>

namespace Randomizer {

namespace {

using T = Theme;
using K = LevelKind;

// SMB1: eight worlds of four, slot world * 4 + level. The themes follow the
// area types in SMB1_LevelData_LevelIDsAndTileset (ground, underground,
// water, castle), with the ground levels built from treetops, mushrooms and
// bridges (x-3, 2-3/7-3's bridge) called athletic.
constexpr std::array<LevelEntry, 32> kSmb1 = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Athletic, K::Normal}, {0, 3, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Underwater, K::Normal},  {1, 2, T::Athletic, K::Normal}, {1, 3, T::Castle, K::WorldBoss},
    {2, 0, T::Overworld, K::Normal}, {2, 1, T::Overworld, K::Normal},   {2, 2, T::Athletic, K::Normal}, {2, 3, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Underground, K::Normal}, {3, 2, T::Athletic, K::Normal}, {3, 3, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Overworld, K::Normal},   {4, 2, T::Athletic, K::Normal}, {4, 3, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Overworld, K::Normal},   {5, 2, T::Athletic, K::Normal}, {5, 3, T::Castle, K::WorldBoss},
    {6, 0, T::Overworld, K::Normal}, {6, 1, T::Underwater, K::Normal},  {6, 2, T::Athletic, K::Normal}, {6, 3, T::Castle, K::WorldBoss},
    {7, 0, T::Overworld, K::Normal}, {7, 1, T::Overworld, K::Normal},   {7, 2, T::Overworld, K::Normal}, {7, 3, T::Castle, K::WorldBoss},
}};

// The Lost Levels: thirteen worlds of four -- 1-8, then 9 (world index 8),
// then A-D (9-12) -- slot world * 4 + level. The themes are each level's
// main area type (SMBLL_LevelIDsAndTileset at its DATA_0FE06D index).
// World 9 has no boss: its castle, 9-3, ends like any level, and the world
// moves on to A after 9-4's flag (CODE_0DB0B0). A-D reuse areas of worlds
// 1-4; hard mode ($07FB) is what makes them A-D, and it travels with them.
constexpr std::array<LevelEntry, 52> kSmbll = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Overworld, K::Normal}, {0, 3, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Overworld, K::Normal}, {1, 2, T::Overworld, K::Normal}, {1, 3, T::Castle, K::WorldBoss},
    {2, 0, T::Overworld, K::Normal}, {2, 1, T::Underwater, K::Normal}, {2, 2, T::Overworld, K::Normal}, {2, 3, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Overworld, K::Normal}, {3, 2, T::Overworld, K::Normal}, {3, 3, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Underground, K::Normal}, {4, 2, T::Overworld, K::Normal}, {4, 3, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Underwater, K::Normal}, {5, 2, T::Overworld, K::Normal}, {5, 3, T::Castle, K::WorldBoss},
    {6, 0, T::Overworld, K::Normal}, {6, 1, T::Overworld, K::Normal}, {6, 2, T::Overworld, K::Normal}, {6, 3, T::Castle, K::WorldBoss},
    {7, 0, T::Overworld, K::Normal}, {7, 1, T::Overworld, K::Normal}, {7, 2, T::Overworld, K::Normal}, {7, 3, T::Castle, K::WorldBoss},
    {8, 0, T::Overworld, K::Normal}, {8, 1, T::Underwater, K::Normal}, {8, 2, T::Castle, K::Normal}, {8, 3, T::Underwater, K::Normal},
    {9, 0, T::Overworld, K::Normal}, {9, 1, T::Underground, K::Normal}, {9, 2, T::Overworld, K::Normal}, {9, 3, T::Castle, K::WorldBoss},
    {10, 0, T::Overworld, K::Normal}, {10, 1, T::Underwater, K::Normal}, {10, 2, T::Overworld, K::Normal}, {10, 3, T::Castle, K::WorldBoss},
    {11, 0, T::Overworld, K::Normal}, {11, 1, T::Overworld, K::Normal}, {11, 2, T::Overworld, K::Normal}, {11, 3, T::Castle, K::WorldBoss},
    {12, 0, T::Overworld, K::Normal}, {12, 1, T::Overworld, K::Normal}, {12, 2, T::Overworld, K::Normal}, {12, 3, T::Castle, K::WorldBoss},
}};

// SMB2U: seven worlds of three, world 7 of two -- 20 levels, slot =
// Level_CurrentLevel (1-1 = 0 to 7-2 = 19). A world's last level (x-3, and
// 7-2) is its boss level: clearing it moves the run to the next world
// (LevelCleared_CODE_118DF9), and 7-2's clear is the ending. Themes are
// rough until the cross-game shuffle (R4) needs them finer.
constexpr std::array<LevelEntry, 20> kSmb2u = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Underground, K::Normal}, {1, 2, T::Castle, K::WorldBoss},
    {2, 0, T::Athletic, K::Normal},  {2, 1, T::Overworld, K::Normal},   {2, 2, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Overworld, K::Normal},   {3, 2, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Underground, K::Normal}, {4, 2, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Underground, K::Normal}, {5, 2, T::Castle, K::WorldBoss},
    {6, 0, T::Athletic, K::Normal},  {6, 1, T::Castle, K::WorldBoss},
}};

// SMB3: every map panel that is a level of one of the three kinds, from the
// panel tables CODE_29BF84 searches (Overworld...TablePtrs, bank $21) named
// by the disassembly's Level Coordinates.txt: the numbered levels (and 2's
// Angry Sun level and Pyramid, 7's two Muncher levels, 8-1 and 8-2), the
// fortresses (Boom Boom; a lock off the map), and the airships (the castle
// tile's boarding level, and the fleeing airship map sprite). Staying where
// they are: toad houses, spade panels, Hammer Bros battles, map pipes, World
// 5's tower and its exit to the surface, world 8's tanks, boat, air force,
// hands and Bowser's castle, and the world 9 warp zone. The theme is the
// panel's tileset.
constexpr std::array<LevelEntry, 81> kSmb3 = {{
    {0, 0, T::Overworld, K::Normal, 0x0204}, // 1-1 (tileset 1)
    {0, 1, T::Overworld, K::Normal, 0x0208}, // 1-2 (tileset 3)
    {0, 2, T::Overworld, K::Normal, 0x020A}, // 1-3 (tileset 1)
    {0, 3, T::Athletic, K::Normal, 0x040A}, // 1-4 (tileset 4)
    {0, 4, T::Castle, K::MidBoss, 0x0606}, // World 1 Fortress (tileset 2)
    {0, 5, T::Castle, K::WorldBoss, 0x080C}, // World 1 airship (tileset 2)
    {0, 6, T::Underground, K::Normal, 0x0A04}, // 1-5 (tileset 14)
    {0, 7, T::Athletic, K::Normal, 0x0A08}, // 1-6 (tileset 4)
    {1, 0, T::Overworld, K::Normal, 0x1208}, // 2-2 (tileset 3)
    {1, 1, T::Overworld, K::Normal, 0x140C}, // 2-3 (tileset 9)
    {1, 2, T::Overworld, K::Normal, 0x1604}, // 2-1 (tileset 9)
    {1, 3, T::Overworld, K::MidBoss, 0x1608}, // World 2 fortress (tileset 9)
    {1, 4, T::Overworld, K::Normal, 0x1212}, // 2-4 (tileset 9)
    {1, 5, T::Overworld, K::Normal, 0x1410}, // Angry Sun level (tileset 3)
    {1, 6, T::Castle, K::WorldBoss, 0x1612}, // World 2 airship (tileset 2)
    {1, 7, T::Overworld, K::Normal, 0x1810}, // 2-5 (tileset 9)
    {1, 8, T::Overworld, K::Normal, 0x1814}, // Pyramid (tileset 9)
    {2, 0, T::Overworld, K::Normal, 0x2208}, // 3-3 (tileset 1)
    {2, 1, T::Athletic, K::Normal, 0x2404}, // 3-2 (tileset 4)
    {2, 2, T::Overworld, K::Normal, 0x240C}, // 3-4 (tileset 3)
    {2, 3, T::Castle, K::MidBoss, 0x2608}, // World 3 Fortress 1 (tileset 2)
    {2, 4, T::Underwater, K::Normal, 0x2804}, // 3-1 (tileset 6)
    {2, 5, T::Underwater, K::Normal, 0x280C}, // 3-5 (tileset 6)
    {2, 6, T::Athletic, K::Normal, 0x2210}, // 3-6 (tileset 4)
    {2, 7, T::Overworld, K::Normal, 0x2214}, // 3-7 (tileset 1)
    {2, 8, T::Overworld, K::Normal, 0x2410}, // 3-8 (tileset 3)
    {2, 9, T::Castle, K::MidBoss, 0x2416}, // World 3 Fortress 2 (tileset 2)
    {2, 10, T::Overworld, K::Normal, 0x2612}, // 3-9 (tileset 1)
    {2, 11, T::Castle, K::WorldBoss, 0x2829}, // World 3 airship (tileset 2)
    {3, 0, T::Overworld, K::Normal, 0x340C}, // 4-6 (tileset 1)
    {3, 1, T::Castle, K::WorldBoss, 0x3608}, // World 4 airship (tileset 2)
    {3, 2, T::Castle, K::MidBoss, 0x360E}, // World 4 Fortress 2 (tileset 2)
    {3, 3, T::Overworld, K::Normal, 0x380C}, // 4-5 (tileset 11)
    {3, 4, T::Castle, K::MidBoss, 0x3414}, // World 4 Fortress 1 (tileset 2)
    {3, 5, T::Overworld, K::Normal, 0x3418}, // 4-3 (tileset 11)
    {3, 6, T::Overworld, K::Normal, 0x341C}, // 4-2 (tileset 11)
    {3, 7, T::Overworld, K::Normal, 0x3814}, // 4-4 (tileset 11)
    {3, 8, T::Overworld, K::Normal, 0x381C}, // 4-1 (tileset 11)
    {4, 0, T::Underground, K::Normal, 0x4204}, // 5-2 (tileset 14)
    {4, 1, T::Overworld, K::Normal, 0x4208}, // 5-3 (tileset 1)
    {4, 2, T::Overworld, K::Normal, 0x4402}, // 5-1 (tileset 1)
    {4, 3, T::Castle, K::MidBoss, 0x4604}, // World 5 fortress 1 (tileset 2)
    {4, 4, T::Athletic, K::Normal, 0x441E}, // 5-5 (tileset 4)
    {4, 5, T::Athletic, K::Normal, 0x461A}, // 5-4 (tileset 13)
    {4, 6, T::Castle, K::MidBoss, 0x4818}, // World 5 fortress 2 (tileset 2)
    {4, 7, T::Athletic, K::Normal, 0x481C}, // 5-7 (tileset 13)
    {4, 8, T::Castle, K::WorldBoss, 0x4A12}, // World 5 airship (tileset 2)
    {4, 9, T::Athletic, K::Normal, 0x4A16}, // 5-9 (tileset 13)
    {4, 10, T::Athletic, K::Normal, 0x4A18}, // 5-8 (tileset 13)
    {4, 11, T::Athletic, K::Normal, 0x4A1E}, // 5-6 (tileset 13)
    {5, 0, T::Overworld, K::Normal, 0x540A}, // 6-2 (tileset 12)
    {5, 1, T::Overworld, K::Normal, 0x5606}, // 6-1 (tileset 12)
    {5, 2, T::Castle, K::MidBoss, 0x560A}, // World 6 fortress 1 (tileset 2)
    {5, 3, T::Overworld, K::Normal, 0x580C}, // 6-3 (tileset 12)
    {5, 4, T::Overworld, K::Normal, 0x5614}, // 6-6 (tileset 12)
    {5, 5, T::Overworld, K::MidBoss, 0x5618}, // World 6 fortress 2 (tileset 12)
    {5, 6, T::Overworld, K::Normal, 0x561C}, // 6-8 (tileset 3)
    {5, 7, T::Overworld, K::Normal, 0x5810}, // 6-4 (tileset 12)
    {5, 8, T::Overworld, K::Normal, 0x581C}, // 6-7 (tileset 12)
    {5, 9, T::Overworld, K::Normal, 0x5A14}, // 6-5 (tileset 12)
    {5, 10, T::Overworld, K::Normal, 0x5420}, // 6-9 (tileset 12)
    {5, 11, T::Castle, K::MidBoss, 0x5622}, // World 6 fortress 3 (tileset 2)
    {5, 12, T::Castle, K::WorldBoss, 0x562C}, // World 6 airship (tileset 2)
    {5, 13, T::Overworld, K::Normal, 0x5824}, // 6-10 (tileset 12)
    {6, 0, T::Castle, K::MidBoss, 0x630F}, // World 7 fortress 1 (tileset 2)
    {6, 1, T::Overworld, K::Normal, 0x6502}, // 7-1 (tileset 1)
    {6, 2, T::Overworld, K::Normal, 0x650D}, // Muncher level 1 (tileset 5)
    {6, 3, T::Overworld, K::Normal, 0x670A}, // 7-4 (tileset 1)
    {6, 4, T::Overworld, K::Normal, 0x6903}, // 7-2 (tileset 9)
    {6, 5, T::Overworld, K::Normal, 0x690E}, // 7-3 (tileset 3)
    {6, 6, T::Overworld, K::Normal, 0x6313}, // 7-6 (tileset 1)
    {6, 7, T::Overworld, K::Normal, 0x6316}, // 7-7 (tileset 1)
    {6, 8, T::Overworld, K::Normal, 0x651A}, // 7-8 (tileset 1)
    {6, 9, T::Overworld, K::Normal, 0x6710}, // 7-5 (tileset 1)
    {6, 10, T::Overworld, K::Normal, 0x6718}, // 7-9 (tileset 9)
    {6, 11, T::Castle, K::MidBoss, 0x671C}, // World 7 fortress 2 (tileset 2)
    {6, 12, T::Castle, K::WorldBoss, 0x6918}, // World 7 airship (tileset 2)
    {6, 13, T::Overworld, K::Normal, 0x691C}, // Muncher level 2 (tileset 5)
    {7, 0, T::Overworld, K::Normal, 0x7724}, // 8-1 (tileset 1)
    {7, 1, T::Castle, K::MidBoss, 0x7728}, // World 8 fortress (tileset 2)
    {7, 2, T::Overworld, K::Normal, 0x7922}, // 8-2 (tileset 3)
}};

} // namespace

std::span<const LevelEntry> Levels(uint8_t game) {
    switch (game) {
        case 0: return kSmb1;
        case 1: return kSmbll;
        case 2: return kSmb2u;
        case 3: return kSmb3;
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
