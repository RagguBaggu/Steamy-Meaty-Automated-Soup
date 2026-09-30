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

} // namespace Randomizer
