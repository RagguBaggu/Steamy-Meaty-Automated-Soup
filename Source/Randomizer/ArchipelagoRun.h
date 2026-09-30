#pragma once

// An Archipelago slot's run, as its slot_data describes it (docs/AP1_PLAN.md
// §3, §5): parsed by Archipelago::ParseSlotData (Source/Archipelago, C++17,
// which is why this header holds plain fields and includes no randomizer
// header), turned into the file's records by RecordsFromArchipelago.
//
// slot_data, format 1 (a JSON object; the APWorld writes it):
//   "format": 1
//   "seed": the port's generator seed, a decimal string (64 bits do not fit a
//           JSON number exactly)
//   "access": "worlds" | "levels" | "both" (docs/AP1_PLAN.md §10.1; default
//           "worlds"): what a slot needs to be played -- its world's unlock,
//           its own, or both (Randomizer/Items.h)
//   "games": { "<game>": { ...options... }, ... } -- the games in the run,
//           keyed "0" SMB1, "1" The Lost Levels, "2" SMB2, "3" SMB3, each:
//     "level_shuffle": "off" | "within_world" | "any_world"
//     "match_themes": bool
//     "enemy_shuffle": "off" | "own_game"
//     "water_enemies_anywhere": bool
//     "random_character": bool        (the Mario randomizer: own game only)
//     "lost_levels_worlds": "1-8" | "1-9_then_a-d" | "1-d_together"
//     "logic_enhancements": int       (bit 0: NES brick bounce)
//     "level_map": [int, ...]         (optional: the APWorld's level shuffle,
//                                     slot -> content; overrides the port's)
// Unknown keys are ignored, so a later APWorld can add some. Nothing crosses
// between games (§10.0): the port never reads a cross-game character setting,
// whatever the server sends.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Randomizer {

struct ArchipelagoGame {
    bool present = false;          // in the run
    uint8_t levelShuffle = 0;      // LevelShuffle: 0 off, 1 within world, 2 any world
    bool matchThemes = false;
    uint8_t enemyShuffle = 0;      // EnemyShuffle: 0 off, 1 own game
    bool waterEnemiesAnywhere = false;
    bool randomCharacter = false;
    uint8_t lostLevelsWorlds = 0;  // LostLevelsWorlds
    uint8_t logicEnhancements = 0;
    bool hasLevelMap = false;
    std::vector<uint16_t> levelMap;
};

struct ArchipelagoRun {
    int format = 0;
    uint64_t seed = 0;
    uint8_t access = 0; // Randomizer::AccessMode: 0 worlds, 1 levels, 2 both
    std::array<ArchipelagoGame, 4> games{};
};

} // namespace Randomizer
