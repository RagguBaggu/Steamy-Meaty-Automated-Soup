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
// Version 1 (R1): no shuffle is implemented yet, so every table is left
// empty (identity) whatever the settings say.
inline constexpr uint16_t kGeneratorVersion = 1;

// The seed of `game`'s stream: the generator version, the game, the
// canonical settings blob and the seed, hashed together.
uint64_t StreamSeed(uint16_t generatorVersion, uint8_t game, uint8_t settingsVersion,
                    const std::vector<uint8_t>& settings, uint64_t seed);

Record Generate(uint8_t game, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed);

} // namespace Randomizer
