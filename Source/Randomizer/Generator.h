#pragma once

#include <cstdint>

#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"

// Turns (game, settings, seed) into a Record (docs/RANDOMIZER_PLAN.md §3.3).
// The result depends on nothing else: not the save file, not the other
// games' settings, not the build's standard library. Each game draws from
// its own stream, so turning SMB3's randomizer on never changes what the
// same code does to SMB1.
namespace Randomizer {

// Bump whenever any game's output for the same inputs changes. A record
// keeps the version that made it; its seed code reproduces it only on that
// version, and the saved tables stay authoritative either way.
//
// Version 1 (R1): no shuffle; every table empty (identity).
// Version 2 (R2): the same-game level shuffle (levels within their worlds,
// or from any world), for SMB1. Boss levels only trade with boss levels.
// Levels from other games (R4) are not built: a record asking for them
// keeps the identity table.
// Version 3: The Lost Levels too, pooled by its worlds-played setting.
// Version 4: SMB2U too.
// Version 5: SMB3 too, and levels pooled by kind (normal, mid-boss, world
// boss) rather than boss or not, which leaves the other games' tables as
// they were.
// Version 6: the same-game enemy shuffle for SMB1 and The Lost Levels (an
// enemy seed drawn after the levels: with enemies off, every table is what
// version 5 made).
// Version 7: SMB2U's enemies too (GuGFX guest banks for other worlds').
// Version 8: SMB3's enemies too (guest banks for other levels' graphics).
// Version 9: enemies from all games (R5): the same enemy seed, with the
// all-games flag and the guest games in the enemy map's flags.
// Version 10: runs (settings version 3, GenerateRun) and levels from other
// games (R4): version 1-2 settings generate what version 9 did.
// Version 11: enemy pool version 2 (Catalog.h's EnemyKind: ground, tall,
// flier, swimmer and stationary enemies trade only within their kind). The
// tables are version 10's; only the enemy map's pool version differs. The
// same version deals the Mario randomizer's character map (R4 unit 6), which
// only settings no earlier version could make ask for.
// Version 12: SMB3's Toad house chests holding other games' items in a
// multi-game seed (Record::chestMap, its own stream after the characters),
// which only settings no earlier version could make ask for.
inline constexpr uint16_t kGeneratorVersion = 12;

// The version at which `game`'s own output last changed -- what its stream
// is seeded with, so a later version that only adds another game leaves
// every earlier game's seed codes meaning what they did: SMB1 and The Lost
// Levels 3, SMB2U 4, SMB3 5.
uint16_t GameStreamVersion(uint8_t game);

// The seed of `game`'s stream: the generator version, the game, the
// canonical settings blob and the seed, hashed together.
uint64_t StreamSeed(uint16_t generatorVersion, uint8_t game, uint8_t settingsVersion,
                    const std::vector<uint8_t>& settings, uint64_t seed);

Record Generate(uint8_t game, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed);

// A run (settings version 3, Settings.h): a record for each of its games,
// generated together. Each game's own shuffles draw from its own stream, as
// its version 2 settings alone would. Then the games whose level shuffle is
// "levels from other games" share one pool: every level of theirs (a Lost
// Levels world the run never plays is left out) is dealt to one of their
// slots, each exactly once, a boss level only to a boss slot (by kind, as
// the same-game shuffle does), and by theme too when every one of them has
// Match themes on. A slot given another game's level holds
// ForeignContent(game, index) (Catalog.h). Generate(game, 3, ...) is this
// run's record for `game`.
std::vector<Record> GenerateRun(const std::vector<uint8_t>& runSettings, uint64_t seed);
// The Mario randomizer's characters for a run's records, dealt again over
// their level maps as they stand (each slot a character of its content's
// game) -- what GenerateRun ends with, for a run whose maps were replaced
// (Archipelago's). The same maps deal the same characters.
void DealRunCharacters(std::vector<Record>& run, const std::vector<uint8_t>& runSettings, uint64_t seed);

class Rng;
// The level table for `game` (Catalog.h's numbering), drawn from `rng`;
// empty when the level shuffle is off or not built for the game.
std::vector<uint16_t> ShuffleLevels(uint8_t game, const GameSettings& settings, Rng& rng);

} // namespace Randomizer
