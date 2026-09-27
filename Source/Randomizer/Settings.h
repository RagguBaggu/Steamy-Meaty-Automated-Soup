#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// A randomized game's options, and the seed code that shares them
// (docs/RANDOMIZER_PLAN.md §3.3). Game indices follow the shell's subgame
// order everywhere in the randomizer: 0 SMB1, 1 The Lost Levels, 2 SMB2U,
// 3 SMB3.
namespace Randomizer {

inline constexpr int kGameCount = 4;

// Plan §4.1. OtherGames needs the cross-game engine switch (R4).
enum class LevelShuffle : uint8_t { Off = 0, WithinWorld = 1, AnyWorld = 2, OtherGames = 3 };
// Plan §5.1. AllGames needs guest enemies (R5).
enum class EnemyShuffle : uint8_t { Off = 0, OwnGame = 1, AllGames = 2 };
// The Lost Levels only: which of its thirteen worlds a run plays. Applies
// with or without the level shuffle.
enum class LostLevelsWorlds : uint8_t {
    OneToEight = 0,    // worlds 1-8; the 8-4 ending ends the game, as D-4's does
    NineThenAToD = 1,  // 1-9, then A-D; world 9 always open; shuffled as two pools
    AllTogether = 2,   // 1-9 and A-D; world 9 always open; shuffled as one pool
};

struct GameSettings {
    LevelShuffle levels = LevelShuffle::Off;
    bool matchThemes = false;
    EnemyShuffle enemies = EnemyShuffle::Off;
    bool waterEnemiesAnywhere = false;
    bool randomCharacter = false;
    LostLevelsWorlds lostLevelsWorlds = LostLevelsWorlds::OneToEight;
    // Enhancements that change what a player can reach, frozen with the
    // seed (plan §2.4). Bit 0: SMB1/SMBLL's NES brick bounce.
    uint8_t logicEnhancements = 0;

    bool operator==(const GameSettings&) const = default;
};

// Bumped whenever the encoding below changes; DecodeSettings keeps reading
// every older version, giving a field it did not have its Off default.
inline constexpr uint8_t kSettingsVersion = 2;

// The canonical encoding: fixed fields in a fixed order, so equal settings
// are equal bytes. Version 2 is three bytes:
//   [0] bits 0-1 levels, 2 matchThemes, 3-4 enemies, 5 waterEnemiesAnywhere,
//       6 randomCharacter, 7 reserved (0)
//   [1] logicEnhancements
//   [2] bits 0-1 lostLevelsWorlds, 2-7 reserved (0)
// Version 1 is the first two bytes alone; it decodes with lostLevelsWorlds
// at OneToEight.
std::vector<uint8_t> EncodeSettings(const GameSettings& settings);
// False for an unknown version, a short blob or an out-of-range field.
bool DecodeSettings(uint8_t version, const std::vector<uint8_t>& blob, GameSettings& out);

// One line for the UI, e.g. "Levels: any world | Enemies: off | ...", for
// `game`'s file (the Lost Levels' worlds only show for game 1).
std::string DescribeSettings(const GameSettings& settings, uint8_t game);

// A shareable seed code: the settings version, the settings and the seed,
// with a check byte, in Crockford base 32 grouped by four, e.g.
// "SMAS-1Z2K-...". Pasting one sets up a new file with exactly those
// settings and that seed. The game is not in the code: each game draws its
// own stream from the same code (Generator.h).
struct SeedCode {
    uint8_t settingsVersion = kSettingsVersion;
    std::vector<uint8_t> settings;
    uint64_t seed = 0;
};
std::string FormatSeedCode(const SeedCode& code);
// Tolerant of case, spaces, dashes, the "SMAS" prefix and Crockford's
// look-alikes (I/L for 1, O for 0). Nothing for a bad check byte.
std::optional<SeedCode> ParseSeedCode(std::string_view text);

// A fresh 64-bit seed from the platform's entropy.
uint64_t RandomSeed();

} // namespace Randomizer
