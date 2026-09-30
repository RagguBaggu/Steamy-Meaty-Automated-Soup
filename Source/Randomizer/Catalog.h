#pragma once

#include <cstdint>
#include <span>
#include <vector>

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

// A level-map entry naming another game's level (R4, option 3): bit 15, the
// game in bits 12-14 and its index in Levels(game) below. Plain entries are
// the host game's own levels.
constexpr uint16_t ForeignContent(uint8_t game, uint16_t index) {
    return static_cast<uint16_t>(0x8000 | ((game & 0x07) << 12) | (index & 0x0FFF));
}
constexpr bool IsForeignContent(uint16_t entry) { return (entry & 0x8000) != 0; }
constexpr uint8_t ForeignContentGame(uint16_t entry) { return static_cast<uint8_t>((entry >> 12) & 0x07); }
constexpr uint16_t ForeignContentIndex(uint16_t entry) { return static_cast<uint16_t>(entry & 0x0FFF); }

// Which pool a level shuffles in when levels come from any world: levels
// only trade with levels of the same group (and bosses with bosses). -1:
// the level stays where it is. Every game is one group except The Lost
// Levels, whose GameSettings::lostLevelsWorlds decides: 1-8 alone (9-D
// stay), 1-9 and A-D apart, or all together.
int ShuffleGroup(uint8_t game, const GameSettings& settings, const LevelEntry& entry);

// --- Enemies (plan §5) ---

// What a sprite ID is to the enemy shuffle's first pools (enemy pool version
// 1, records made before 2026-09-28): an enemy of the land or the water,
// which trades with others of its class (or with both, with water enemies
// anywhere), or anything else -- bosses, Lakitu, Piranha Plants, generators,
// platforms, scenery -- which spawns as itself.
enum class EnemyClass : uint8_t { Kept, Land, Water };

// What it is to the pools records have been made with since (version 2): the
// kind of place its list entry puts it, which a pick must suit.
//  - Ground: walks or hops along the ground, 16 pixels tall.
//  - Tall: the same, 32 pixels tall (the Bros, the giants, Ostro, Pokey): a
//    short enemy's entry would put one a tile into the floor, and a low
//    ceiling would pin it.
//  - Flier: flies (its entry may be high in the air).
//  - Swimmer: swims (its entry is under water).
//  - Stationary: stays where it is put, on a pipe or a spot of its own (the
//    Nipper Plants, the Chain Chomp on its post, the standing Panser).
// With water enemies anywhere, ground and swimming enemies trade with each
// other; the other kinds stay apart. Kept, as for EnemyClass.
enum class EnemyKind : uint8_t { Kept, Ground, Tall, Flier, Swimmer, Stationary };

// Whether this build can shuffle `game`'s enemies. SMB1 and The Lost Levels:
// every enemy's tiles are in one global sprite set, always loaded. SMB2U:
// its enemy graphics load per world, so an enemy from another world draws
// from a GuGFX guest bank (Soup::PPU) holding its home world's. SMB3: its
// sprite graphics load per level, so likewise, from its home level's.
bool EnemyShuffleAvailable(uint8_t game);
// Kept for any sprite a level can need to finish (SMB2U's Trouters,
// Albatosses, Pidgit and his carpet, Autobomb, Birdo and her eggs, the
// falling log), checked before the pools, so no pool change can shuffle one.
EnemyClass EnemyClassOf(uint8_t game, uint8_t id);
// The same for pool version 2. Every ID it shuffles, version 1 did too.
EnemyKind EnemyKindOf(uint8_t game, uint8_t id);
// The kinds' names, for the catalogue export ("ground", ...).
const char* EnemyKindName(EnemyKind kind);
// The IDs that rule keeps, for a test to sweep.
std::span<const uint8_t> ProgressionEnemies(uint8_t game);
// A list entry whose enemy the level needs for its kicked shell, which
// breaks the bricks it bounces between (SMB3's 2-3): whatever the pools say,
// it is dealt one of ShellEnemies' -- the host's own, or a guest game's when
// the record has enemies from all games. `id` is the entry's own enemy; the
// entry's key is (list << 8) | offset, as SMB3's list shuffle makes it.
struct ShellEntry {
    uint8_t game;
    uint32_t list;
    uint8_t offset;
    uint8_t id;
};
std::span<const ShellEntry> ShellEntries();
// A level's enemies it cannot be finished without, where the same enemy
// elsewhere is shuffled (SMB3's 5-6 and its Para-Beetles): every entry of
// the list at `list` naming `id` spawns as itself, in every pool version.
struct KeptEntry {
    uint8_t game;
    uint32_t list;
    uint8_t id;
};
std::span<const KeptEntry> KeptEntries();
// `game`'s enemies whose kicked shell breaks a host's bricks (for SMB1's and
// The Lost Levels', as guests in SMB3).
std::span<const uint8_t> ShellEnemies(uint8_t game);

// Record::enemyMap for an enemy shuffle: the enemy seed (four 16-bit words,
// low first), the flags and the version of the pools it was made for (1:
// EnemyClass's land and water; 2: EnemyKind's). A record keeps its version,
// so its enemies never change under it. Empty: enemies spawn as themselves.
// Flags:
//  - bit 0: water enemies anywhere;
//  - bit 1: enemies from all games (R5);
//  - bits 4-7: with bit 1, the games whose enemies could be guests when
//    the record was made (bit 4 + game). A later build that adds a guest
//    game leaves an older record's picks as they were.
inline constexpr size_t kEnemyMapSize = 6;
inline constexpr uint16_t kEnemyPoolVersion = 2;
inline constexpr uint16_t kEnemyFlagWaterAnywhere = 0x0001;
inline constexpr uint16_t kEnemyFlagAllGames = 0x0002;
inline constexpr int kEnemyFlagGuestShift = 4;

// The enemy that spawns in place of `id` from the sprite-list entry `key`
// (anything that tells the game's entries apart for good: SMB1 uses the
// list's address and the entry's offset). The same entry always gives the
// same enemy, so a restart brings the same one back.
uint8_t PickEnemy(uint8_t game, const std::vector<uint16_t>& enemyMap, uint8_t id, uint32_t key);

// Enemies from all games (R5): whether `game`'s enemies can run as guests in
// another game's level in this build (Games/Guest), and the mask of those
// games (bit n: game n).
bool GuestEnemiesAvailable(uint8_t game);
uint8_t GuestEnemyGames();

// An enemy and the game it comes from.
struct EnemyPick {
    uint8_t game;
    uint8_t id;
};

// PickEnemy for a host `game` whose record may say "enemies from all
// games": the pool is then its own class's enemies from the host and from
// every guest game the record names, and the pick may be another game's
// (a guest: the host hands it to Games::Guest::Director). Without that
// flag, PickEnemy's own pick.
EnemyPick PickEnemyAcross(uint8_t game, const std::vector<uint16_t>& enemyMap, uint8_t id, uint32_t key);

// Whether this build can shuffle `game`'s levels the way `mode` asks.
bool LevelShuffleAvailable(uint8_t game, LevelShuffle mode);

// Whether every option in `settings` is built for `game`. A seed code that
// asks for more is refused rather than silently played unshuffled.
bool SettingsAvailable(uint8_t game, const GameSettings& settings);

} // namespace Randomizer
