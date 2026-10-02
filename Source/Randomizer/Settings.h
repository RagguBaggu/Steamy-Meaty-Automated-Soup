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
    // With the random character: dealt from every game's cast, not only the
    // level's own game's -- another game's character plays it as a guest
    // player (R6.4).
    bool anyCast = false;
    LostLevelsWorlds lostLevelsWorlds = LostLevelsWorlds::OneToEight;
    // Without the random character: 0 plays every level as its own game's
    // Mario; 1 + a Randomizer::Character always plays as that one -- in R4,
    // as its own game's version of him (Characters.h, CharacterFor).
    uint8_t playAs = 0;
    // Enhancements that change what a player can reach, frozen with the
    // seed (plan §2.4). Bit 0: SMB1/SMBLL's NES brick bounce. Bit 1: SMB3's
    // drawbridges raised until the Water Land Drawbridge Controller
    // (Archipelago only: Items.h, Smb3MapKey). Bits 2-3, SMB3 in a
    // multi-game seed: how many of its Toad house chests hold another game's
    // item for the counted item box (ChestShare; docs/ITEM_BOX_PLAN.md).
    // Bit 4, SMB3: the counted item box, as the toggle stood when the seed
    // was made -- fixed for the file from then on (the user, 2026-10-01: a
    // box switched mid-run makes too many problems). A multi-game seed with
    // SMB3 and another game has it without the bit (CountedBoxForSeed).
    uint8_t logicEnhancements = 0;

    bool operator==(const GameSettings&) const = default;
};

// SMB3's Toad house chests holding other games' items (logicEnhancements
// bits 2-3): 0 none, 1 some (a quarter), 2 half, 3 all.
inline constexpr uint8_t kChestShareShift = 2;
constexpr uint8_t ChestShare(const GameSettings& s) { return static_cast<uint8_t>((s.logicEnhancements >> kChestShareShift) & 0x03); }
inline constexpr uint8_t kCountedBoxBit = 0x10;
constexpr bool CountedBox(const GameSettings& s) { return (s.logicEnhancements & kCountedBoxBit) != 0; }

// Bumped whenever the encoding below changes; DecodeSettings keeps reading
// every older version, giving a field it did not have its Off default.
inline constexpr uint8_t kSettingsVersion = 2;

// The canonical encoding: fixed fields in a fixed order, so equal settings
// are equal bytes. Version 2 is three bytes:
//   [0] bits 0-1 levels, 2 matchThemes, 3-4 enemies, 5 waterEnemiesAnywhere,
//       6 randomCharacter, 7 reserved (0)
//   [1] logicEnhancements
//   [2] bits 0-1 lostLevelsWorlds, 2-5 playAs (added 2026-09-28 in reserved
//       bits: an older blob is playAs 0, and an older build refuses a newer
//       one's), 6 anyCast (2026-09-29, the same way; only with
//       randomCharacter), 7 reserved (0)
// Version 1 is the first two bytes alone; it decodes with lostLevelsWorlds
// at OneToEight.
std::vector<uint8_t> EncodeSettings(const GameSettings& settings);
// False for an unknown version, a short blob or an out-of-range field. A run
// blob (version 3) needs its game: DecodeSettingsForGame.
bool DecodeSettings(uint8_t version, const std::vector<uint8_t>& blob, GameSettings& out);

// A run (R4, plan §4.1 "Games in the run"): the games a randomized file plays
// and each one's settings, generated together from one seed so levels from
// other games can be dealt across all of them. Settings version 3 is a run
// blob: [0] the games in the run (bit n: game n), then each of those games'
// version 2 blob (three bytes) in game order. Every record of the run keeps
// the whole blob; each reads its own part.
inline constexpr uint8_t kRunSettingsVersion = 3;
std::vector<uint8_t> EncodeRunSettings(uint8_t games, const GameSettings (&settings)[kGameCount]);
// The run's games (bit n: game n); 0 for anything that is not a run blob.
uint8_t RunGames(uint8_t version, const std::vector<uint8_t>& blob);
// `game`'s settings from a version 1-2 blob (its own) or a run blob (its
// part); false if it has none.
bool DecodeSettingsForGame(uint8_t version, const std::vector<uint8_t>& blob, uint8_t game, GameSettings& out);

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

// A bare seed, to type in beside settings chosen in the menu: the 64 bits
// as 13 Crockford base-32 digits, most significant first (the first carries
// only four bits, so it is 0-F), grouped by four: "XXXX-XXXX-XXXX-X".
std::string FormatSeed(uint64_t seed);
// As tolerant as ParseSeedCode: case, spaces, dashes and the look-alikes.
// Exactly 13 digits, the first 0-F.
std::optional<uint64_t> ParseSeed(std::string_view text);

// A fresh 64-bit seed from the platform's entropy.
uint64_t RandomSeed();

} // namespace Randomizer
