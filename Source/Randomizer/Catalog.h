#pragma once

#include <cstdint>
#include <span>

#include "Randomizer/Settings.h"

// Every level the randomizer can move, per game (docs/RANDOMIZER_PLAN.md
// §4.2). A game's slots and its contents share one numbering, the entry's
// index here, which is what Record::levelMap maps: levelMap[slot] = the
// content played there.
namespace Randomizer {

enum class Theme : uint8_t {
    Overworld,
    Underground,
    Underwater,
    Athletic, // treetops, mushrooms, bridges: the sky-high platforming levels
    Castle,   // castles, fortresses, airships: a boss at the end
};

// What a level does to the run when it is cleared. Levels only ever trade
// with levels of the same kind (plan §4.1, the boss rule).
enum class LevelKind : uint8_t {
    Normal,
    MidBoss,   // SMB3's fortresses: Boom Boom, and a lock off the map
    WorldBoss, // ends the world: a castle, SMB2U's x-3 and 7-2, an airship
};

struct LevelEntry {
    uint8_t world; // 0-based
    uint8_t level; // 0-based, as the game counts them on screen
    Theme theme;
    LevelKind kind;
    // The game's own name for the slot, where it needs one: SMB3's map
    // position, world << 12 | row << 8 | column (what CODE_29BF84 looks
    // the level up by). 0 elsewhere.
    uint16_t id = 0;

    bool Boss() const { return kind == LevelKind::WorldBoss; }
};

// A game's levels; empty until that game's level shuffle is built.
std::span<const LevelEntry> Levels(uint8_t game);

// Which pool a level shuffles in when levels come from any world: levels
// only trade with levels of the same group (and bosses with bosses). -1:
// the level stays where it is. Every game is one group except The Lost
// Levels, whose GameSettings::lostLevelsWorlds decides: 1-8 alone (9-D
// stay), 1-9 and A-D apart, or all together.
int ShuffleGroup(uint8_t game, const GameSettings& settings, const LevelEntry& entry);

// Whether this build can shuffle `game`'s levels the way `mode` asks.
bool LevelShuffleAvailable(uint8_t game, LevelShuffle mode);

// Whether every option in `settings` is built for `game`. A seed code that
// asks for more is refused rather than silently played unshuffled.
bool SettingsAvailable(uint8_t game, const GameSettings& settings);

} // namespace Randomizer
