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
//     "level_shuffle": "off" | "within_world" | "any_world" | "other_games"
//                                     (AP2: the games set to it share one pool,
//                                     Generator.h's GenerateRun)
//     "match_themes": bool
//     "enemy_shuffle": "off" | "own_game" | "all_games"
//                                     ("all_games", AP2: other games' enemies
//                                     too, as guests -- R5, GenerateRun)
//     "water_enemies_anywhere": bool
//     "random_character": bool        (the Mario randomizer: own game only)
//     "lost_levels_worlds": "1-8" | "1-9_then_a-d" | "1-d_together"
//     "logic_enhancements": int       (bit 0: NES brick bounce; bit 1, SMB3:
//                                     the drawbridges wait for the Water Land
//                                     Drawbridge Controller)
//     "level_map": [int, ...]         (optional: the APWorld's level shuffle,
//                                     slot -> content; overrides the port's.
//                                     Another game's level is Catalog.h's
//                                     ForeignContent: $8000 | game << 12 |
//                                     its index in that game's Levels)
//   "goal": "all_games" | "any_count" | "chosen_games" (§10.5; default all):
//           beat every game of the run, `goal_count` of them, or `goal_games`
//   "goal_count": int
//   "goal_games": ["SMB1" | "Lost Levels" | "SMB2" | "SMB3", ...] (the
//           APWorld's option names; none of them in the run means all)
//   "death_link": bool (§7; the player can still turn it off in the client)
//   "character_items": bool (AP2 2c; default false): the characters are
//           items -- each game's own Mario plays its levels freely, every
//           other character once received, picked at a level's intro; with a
//           game's "random_character" the pick is a random received one.
//           Without it a run is as before: each game's own cast, dealt.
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
    uint8_t enemyShuffle = 0;      // EnemyShuffle: 0 off, 1 own game, 2 all games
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
    uint8_t goal = 0;      // 0 all the run's games, 1 any goalCount of them, 2 goalGames
    uint8_t goalCount = 0;
    uint8_t goalGames = 0; // bit g: game g
    bool deathLink = false;
    bool characterItems = false; // AP2 2c
};

} // namespace Randomizer
