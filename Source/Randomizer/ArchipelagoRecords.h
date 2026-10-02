#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Randomizer/ArchipelagoRun.h"
#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"

// An Archipelago run (slot_data, ArchipelagoRun.h) as the file's records
// (docs/AP1_PLAN.md §3): every existing hook -- levels, enemies, characters,
// profiles -- then runs as it does for a Randomizer-mode seed.
namespace Randomizer {

// One game's options as GameSettings. Never a cross-game character: anyCast
// off and playAs 0, whatever the server sent (§10.0).
GameSettings ArchipelagoSettings(const ArchipelagoGame& game);

// Whether `map` (slot -> content, Catalog.h's numbering) is a level shuffle
// `settings` could have made for `game`: every level exactly once, each in
// its own kind's pool, a slot the run never plays left as itself, and within
// its world for "within world". Empty is the identity. `why` says what is
// wrong.
bool ValidLevelMap(uint8_t game, const GameSettings& settings, const std::vector<uint16_t>& map, std::string& why);

// The run's records: its settings as one run blob, GenerateRun with its seed,
// then each game's level map from slot_data where it sends one (the APWorld's
// shuffle, which its logic placed the locations by). Empty, with `error`,
// when it cannot be played: no games, an unknown format, an option this build
// does not have, or a level map ValidLevelMap refuses.
std::vector<Record> RecordsFromArchipelago(const ArchipelagoRun& run, std::string& error);
// Levels from other games (AP2): the maps of the games whose shuffle is
// "other_games", checked as one pool -- every level of theirs the run plays
// dealt once, to a slot of its kind. True when none of them sends a map
// (the port deals the pool itself).
bool ValidSharedLevelMaps(const ArchipelagoRun& run, const GameSettings (&settings)[kGameCount], std::string& why);

// The goal (docs/AP1_PLAN.md §10.5), as the APWorld's completion condition
// reads it. A game is beaten when its final boss's level is cleared --
// wherever the shuffle put it, as the check names the level, not the slot:
// SMB1's 8-4, The Lost Levels' 8-4 when it plays worlds 1-8 and D-4 otherwise,
// SMB2's 7-2 (Wart) and SMB3's Bowser's Castle.
uint32_t FinalBossLocation(uint8_t game, uint8_t lostLevelsWorlds);
// The run's games (bit g) whose final boss is among `checked`.
uint8_t GamesBeaten(const ArchipelagoRun& run, const std::vector<uint32_t>& checked);
// The games the goal counts (bit g) and how many of them it needs.
struct GoalNeed {
    uint8_t games = 0;
    uint8_t count = 0;
};
GoalNeed GoalNeeds(const ArchipelagoRun& run);
bool GoalMet(const ArchipelagoRun& run, const std::vector<uint32_t>& checked);

} // namespace Randomizer
