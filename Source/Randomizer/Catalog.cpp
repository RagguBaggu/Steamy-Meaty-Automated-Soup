#include "Randomizer/Catalog.h"

#include <array>
#include <optional>

#include "Randomizer/Characters.h"
#include "Randomizer/Rng.h"

namespace Randomizer {

namespace {

using T = Theme;
using K = LevelKind;

// SMB1: eight worlds of four, slot world * 4 + level. The themes follow the
// area types in SMB1_LevelData_LevelIDsAndTileset (ground, underground,
// water, castle), with the ground levels built from treetops, mushrooms and
// bridges (x-3, 2-3/7-3's bridge) called athletic.
constexpr std::array<LevelEntry, 32> kSmb1 = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Athletic, K::Normal}, {0, 3, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Underwater, K::Normal},  {1, 2, T::Athletic, K::Normal}, {1, 3, T::Castle, K::WorldBoss},
    {2, 0, T::Overworld, K::Normal}, {2, 1, T::Overworld, K::Normal},   {2, 2, T::Athletic, K::Normal}, {2, 3, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Underground, K::Normal}, {3, 2, T::Athletic, K::Normal}, {3, 3, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Overworld, K::Normal},   {4, 2, T::Athletic, K::Normal}, {4, 3, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Overworld, K::Normal},   {5, 2, T::Athletic, K::Normal}, {5, 3, T::Castle, K::WorldBoss},
    {6, 0, T::Overworld, K::Normal}, {6, 1, T::Underwater, K::Normal},  {6, 2, T::Athletic, K::Normal}, {6, 3, T::Castle, K::WorldBoss},
    {7, 0, T::Overworld, K::Normal}, {7, 1, T::Overworld, K::Normal},   {7, 2, T::Overworld, K::Normal}, {7, 3, T::Castle, K::WorldBoss},
}};

// The Lost Levels: thirteen worlds of four -- 1-8, then 9 (world index 8),
// then A-D (9-12) -- slot world * 4 + level. The themes are each level's
// main area type (SMBLL_LevelIDsAndTileset at its DATA_0FE06D index).
// World 9 has no boss: its castle, 9-3, ends like any level, and the world
// moves on to A after 9-4's flag (CODE_0DB0B0). A-D reuse areas of worlds
// 1-4; hard mode ($07FB) is what makes them A-D, and it travels with them.
constexpr std::array<LevelEntry, 52> kSmbll = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Overworld, K::Normal}, {0, 3, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Overworld, K::Normal}, {1, 2, T::Overworld, K::Normal}, {1, 3, T::Castle, K::WorldBoss},
    {2, 0, T::Overworld, K::Normal}, {2, 1, T::Underwater, K::Normal}, {2, 2, T::Overworld, K::Normal}, {2, 3, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Overworld, K::Normal}, {3, 2, T::Overworld, K::Normal}, {3, 3, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Underground, K::Normal}, {4, 2, T::Overworld, K::Normal}, {4, 3, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Underwater, K::Normal}, {5, 2, T::Overworld, K::Normal}, {5, 3, T::Castle, K::WorldBoss},
    {6, 0, T::Overworld, K::Normal}, {6, 1, T::Overworld, K::Normal}, {6, 2, T::Overworld, K::Normal}, {6, 3, T::Castle, K::WorldBoss},
    {7, 0, T::Overworld, K::Normal}, {7, 1, T::Overworld, K::Normal}, {7, 2, T::Overworld, K::Normal}, {7, 3, T::Castle, K::WorldBoss},
    {8, 0, T::Overworld, K::Normal}, {8, 1, T::Underwater, K::Normal}, {8, 2, T::Castle, K::Normal}, {8, 3, T::Underwater, K::Normal},
    {9, 0, T::Overworld, K::Normal}, {9, 1, T::Underground, K::Normal}, {9, 2, T::Overworld, K::Normal}, {9, 3, T::Castle, K::WorldBoss},
    {10, 0, T::Overworld, K::Normal}, {10, 1, T::Underwater, K::Normal}, {10, 2, T::Overworld, K::Normal}, {10, 3, T::Castle, K::WorldBoss},
    {11, 0, T::Overworld, K::Normal}, {11, 1, T::Overworld, K::Normal}, {11, 2, T::Overworld, K::Normal}, {11, 3, T::Castle, K::WorldBoss},
    {12, 0, T::Overworld, K::Normal}, {12, 1, T::Overworld, K::Normal}, {12, 2, T::Overworld, K::Normal}, {12, 3, T::Castle, K::WorldBoss},
}};

// SMB2U: seven worlds of three, world 7 of two -- 20 levels, slot =
// Level_CurrentLevel (1-1 = 0 to 7-2 = 19). A world's last level (x-3, and
// 7-2) is its boss level: clearing it moves the run to the next world
// (LevelCleared_CODE_118DF9), and 7-2's clear is the ending. Themes are
// rough until the cross-game shuffle (R4) needs them finer.
constexpr std::array<LevelEntry, 20> kSmb2u = {{
    {0, 0, T::Overworld, K::Normal}, {0, 1, T::Underground, K::Normal}, {0, 2, T::Castle, K::WorldBoss},
    {1, 0, T::Overworld, K::Normal}, {1, 1, T::Underground, K::Normal}, {1, 2, T::Castle, K::WorldBoss},
    {2, 0, T::Athletic, K::Normal},  {2, 1, T::Overworld, K::Normal},   {2, 2, T::Castle, K::WorldBoss},
    {3, 0, T::Overworld, K::Normal}, {3, 1, T::Overworld, K::Normal},   {3, 2, T::Castle, K::WorldBoss},
    {4, 0, T::Overworld, K::Normal}, {4, 1, T::Underground, K::Normal}, {4, 2, T::Castle, K::WorldBoss},
    {5, 0, T::Overworld, K::Normal}, {5, 1, T::Underground, K::Normal}, {5, 2, T::Castle, K::WorldBoss},
    {6, 0, T::Athletic, K::Normal},  {6, 1, T::Castle, K::WorldBoss},
}};

// SMB3: every map panel that is a level of one of the three kinds, from the
// panel tables CODE_29BF84 searches (Overworld...TablePtrs, bank $21) named
// by the disassembly's Level Coordinates.txt: the numbered levels (and 2's
// Angry Sun level and Pyramid, 7's two Muncher levels, 8-1 and 8-2), the
// fortresses (Boom Boom; a lock off the map), and the airships (the castle
// tile's boarding level, and the fleeing airship map sprite). Staying where
// they are: toad houses, spade panels, Hammer Bros battles, map pipes, World
// 5's tower and its exit to the surface, world 8's tanks, boat, air force,
// hands and Bowser's castle, and the world 9 warp zone. The theme is the
// panel's tileset.
constexpr std::array<LevelEntry, 81> kSmb3 = {{
    {0, 0, T::Overworld, K::Normal, 0x0204}, // 1-1 (tileset 1)
    {0, 1, T::Overworld, K::Normal, 0x0208}, // 1-2 (tileset 3)
    {0, 2, T::Overworld, K::Normal, 0x020A}, // 1-3 (tileset 1)
    {0, 3, T::Athletic, K::Normal, 0x040A}, // 1-4 (tileset 4)
    {0, 4, T::Castle, K::MidBoss, 0x0606}, // World 1 Fortress (tileset 2)
    {0, 5, T::Castle, K::WorldBoss, 0x080C}, // World 1 airship (tileset 2)
    {0, 6, T::Underground, K::Normal, 0x0A04}, // 1-5 (tileset 14)
    {0, 7, T::Athletic, K::Normal, 0x0A08}, // 1-6 (tileset 4)
    {1, 0, T::Overworld, K::Normal, 0x1208}, // 2-2 (tileset 3)
    {1, 1, T::Overworld, K::Normal, 0x140C}, // 2-3 (tileset 9)
    {1, 2, T::Overworld, K::Normal, 0x1604}, // 2-1 (tileset 9)
    {1, 3, T::Overworld, K::MidBoss, 0x1608}, // World 2 fortress (tileset 9)
    {1, 4, T::Overworld, K::Normal, 0x1212}, // 2-4 (tileset 9)
    {1, 5, T::Overworld, K::Normal, 0x1410}, // Angry Sun level (tileset 3)
    {1, 6, T::Castle, K::WorldBoss, 0x1612}, // World 2 airship (tileset 2)
    {1, 7, T::Overworld, K::Normal, 0x1810}, // 2-5 (tileset 9)
    {1, 8, T::Overworld, K::Normal, 0x1814}, // Pyramid (tileset 9)
    {2, 0, T::Overworld, K::Normal, 0x2208}, // 3-3 (tileset 1)
    {2, 1, T::Athletic, K::Normal, 0x2404}, // 3-2 (tileset 4)
    {2, 2, T::Overworld, K::Normal, 0x240C}, // 3-4 (tileset 3)
    {2, 3, T::Castle, K::MidBoss, 0x2608}, // World 3 Fortress 1 (tileset 2)
    {2, 4, T::Underwater, K::Normal, 0x2804}, // 3-1 (tileset 6)
    {2, 5, T::Underwater, K::Normal, 0x280C}, // 3-5 (tileset 6)
    {2, 6, T::Athletic, K::Normal, 0x2210}, // 3-6 (tileset 4)
    {2, 7, T::Overworld, K::Normal, 0x2214}, // 3-7 (tileset 1)
    {2, 8, T::Overworld, K::Normal, 0x2410}, // 3-8 (tileset 3)
    {2, 9, T::Castle, K::MidBoss, 0x2416}, // World 3 Fortress 2 (tileset 2)
    {2, 10, T::Overworld, K::Normal, 0x2612}, // 3-9 (tileset 1)
    {2, 11, T::Castle, K::WorldBoss, 0x2829}, // World 3 airship (tileset 2)
    {3, 0, T::Overworld, K::Normal, 0x340C}, // 4-6 (tileset 1)
    {3, 1, T::Castle, K::WorldBoss, 0x3608}, // World 4 airship (tileset 2)
    {3, 2, T::Castle, K::MidBoss, 0x360E}, // World 4 Fortress 2 (tileset 2)
    {3, 3, T::Overworld, K::Normal, 0x380C}, // 4-5 (tileset 11)
    {3, 4, T::Castle, K::MidBoss, 0x3414}, // World 4 Fortress 1 (tileset 2)
    {3, 5, T::Overworld, K::Normal, 0x3418}, // 4-3 (tileset 11)
    {3, 6, T::Overworld, K::Normal, 0x341C}, // 4-2 (tileset 11)
    {3, 7, T::Overworld, K::Normal, 0x3814}, // 4-4 (tileset 11)
    {3, 8, T::Overworld, K::Normal, 0x381C}, // 4-1 (tileset 11)
    {4, 0, T::Underground, K::Normal, 0x4204}, // 5-2 (tileset 14)
    {4, 1, T::Overworld, K::Normal, 0x4208}, // 5-3 (tileset 1)
    {4, 2, T::Overworld, K::Normal, 0x4402}, // 5-1 (tileset 1)
    {4, 3, T::Castle, K::MidBoss, 0x4604}, // World 5 fortress 1 (tileset 2)
    {4, 4, T::Athletic, K::Normal, 0x441E}, // 5-5 (tileset 4)
    {4, 5, T::Athletic, K::Normal, 0x461A}, // 5-4 (tileset 13)
    {4, 6, T::Castle, K::MidBoss, 0x4818}, // World 5 fortress 2 (tileset 2)
    {4, 7, T::Athletic, K::Normal, 0x481C}, // 5-7 (tileset 13)
    {4, 8, T::Castle, K::WorldBoss, 0x4A12}, // World 5 airship (tileset 2)
    {4, 9, T::Athletic, K::Normal, 0x4A16}, // 5-9 (tileset 13)
    {4, 10, T::Athletic, K::Normal, 0x4A18}, // 5-8 (tileset 13)
    {4, 11, T::Athletic, K::Normal, 0x4A1E}, // 5-6 (tileset 13)
    {5, 0, T::Overworld, K::Normal, 0x540A}, // 6-2 (tileset 12)
    {5, 1, T::Overworld, K::Normal, 0x5606}, // 6-1 (tileset 12)
    {5, 2, T::Castle, K::MidBoss, 0x560A}, // World 6 fortress 1 (tileset 2)
    {5, 3, T::Overworld, K::Normal, 0x580C}, // 6-3 (tileset 12)
    {5, 4, T::Overworld, K::Normal, 0x5614}, // 6-6 (tileset 12)
    {5, 5, T::Overworld, K::MidBoss, 0x5618}, // World 6 fortress 2 (tileset 12)
    {5, 6, T::Overworld, K::Normal, 0x561C}, // 6-8 (tileset 3)
    {5, 7, T::Overworld, K::Normal, 0x5810}, // 6-4 (tileset 12)
    {5, 8, T::Overworld, K::Normal, 0x581C}, // 6-7 (tileset 12)
    {5, 9, T::Overworld, K::Normal, 0x5A14}, // 6-5 (tileset 12)
    {5, 10, T::Overworld, K::Normal, 0x5420}, // 6-9 (tileset 12)
    {5, 11, T::Castle, K::MidBoss, 0x5622}, // World 6 fortress 3 (tileset 2)
    {5, 12, T::Castle, K::WorldBoss, 0x562C}, // World 6 airship (tileset 2)
    {5, 13, T::Overworld, K::Normal, 0x5824}, // 6-10 (tileset 12)
    {6, 0, T::Castle, K::MidBoss, 0x630F}, // World 7 fortress 1 (tileset 2)
    {6, 1, T::Overworld, K::Normal, 0x6502}, // 7-1 (tileset 1)
    {6, 2, T::Overworld, K::Normal, 0x650D}, // Muncher level 1 (tileset 5)
    {6, 3, T::Overworld, K::Normal, 0x670A}, // 7-4 (tileset 1)
    {6, 4, T::Overworld, K::Normal, 0x6903}, // 7-2 (tileset 9)
    {6, 5, T::Overworld, K::Normal, 0x690E}, // 7-3 (tileset 3)
    {6, 6, T::Overworld, K::Normal, 0x6313}, // 7-6 (tileset 1)
    {6, 7, T::Overworld, K::Normal, 0x6316}, // 7-7 (tileset 1)
    {6, 8, T::Overworld, K::Normal, 0x651A}, // 7-8 (tileset 1)
    {6, 9, T::Overworld, K::Normal, 0x6710}, // 7-5 (tileset 1)
    {6, 10, T::Overworld, K::Normal, 0x6718}, // 7-9 (tileset 9)
    {6, 11, T::Castle, K::MidBoss, 0x671C}, // World 7 fortress 2 (tileset 2)
    {6, 12, T::Castle, K::WorldBoss, 0x6918}, // World 7 airship (tileset 2)
    {6, 13, T::Overworld, K::Normal, 0x691C}, // Muncher level 2 (tileset 5)
    {7, 0, T::Overworld, K::Normal, 0x7724}, // 8-1 (tileset 1)
    {7, 1, T::Castle, K::MidBoss, 0x7728}, // World 8 fortress (tileset 2)
    {7, 2, T::Overworld, K::Normal, 0x7922}, // 8-2 (tileset 3)
}};

} // namespace

std::span<const LevelEntry> Levels(uint8_t game) {
    switch (game) {
        case 0: return kSmb1;
        case 1: return kSmbll;
        case 2: return kSmb2u;
        case 3: return kSmb3;
        default: return {};
    }
}

int ShuffleGroup(uint8_t game, const GameSettings& settings, const LevelEntry& entry) {
    if (game != 1) {
        return 0;
    }
    switch (settings.lostLevelsWorlds) {
        case LostLevelsWorlds::OneToEight: return entry.world < 8 ? 0 : -1;
        case LostLevelsWorlds::NineThenAToD: return entry.world <= 8 ? 0 : 1;
        case LostLevelsWorlds::AllTogether: return 0;
    }
    return -1;
}

bool LevelShuffleAvailable(uint8_t game, LevelShuffle mode) {
    switch (mode) {
        case LevelShuffle::Off: return true;
        case LevelShuffle::WithinWorld:
        case LevelShuffle::AnyWorld: return !Levels(game).empty();
        case LevelShuffle::OtherGames: return !Levels(game).empty(); // R4: a run's shared pool (GenerateRun)
    }
    return false;
}

bool SettingsAvailable(uint8_t game, const GameSettings& settings) {
    // The same-game level shuffle (R2) and enemy shuffle (R3, where
    // EnemyShuffleAvailable); not the cross-game options (R4-R6).
    const bool guestsOk = (GuestEnemyGames() & ~(1u << game)) != 0;
    const bool enemiesOk = settings.enemies == EnemyShuffle::Off ||
                           (settings.enemies == EnemyShuffle::OwnGame && EnemyShuffleAvailable(game)) ||
                           (settings.enemies == EnemyShuffle::AllGames && EnemyShuffleAvailable(game) && guestsOk);
    const bool waterOk = !settings.waterEnemiesAnywhere || settings.enemies != EnemyShuffle::Off;
    // Match themes: for levels from other games (R4).
    const bool themesOk = !settings.matchThemes || settings.levels == LevelShuffle::OtherGames;
    // The characters (R4 unit 6): each game's own, and the Mario randomizer.
    // "Always play as" (R6.4) is the chosen character in every game's levels:
    // his own game's natively (SlotCharacter), the others' as a guest player
    // (GuestPlayer).
    const bool characterOk = settings.playAs <= kCharacterCount;
    return LevelShuffleAvailable(game, settings.levels) && themesOk && enemiesOk && waterOk && characterOk;
}

// --- Enemies -----------------------------------------------------------------

namespace {

// SMB1's and The Lost Levels' sprite IDs (SMB1/Constants.h, kSpriteID_*).
// Land: the Koopas, the Buzzy Beetle, the Hammer Bro, the Goomba and the
// Parakoopas; water: the Blooper and both swimming Cheep-Cheeps. $04 is a
// Koopa that stands still in SMB1 but the upside-down red Piranha Plant in
// The Lost Levels, which stays with its pipe.
constexpr std::array<uint8_t, 11> kSmb1Land = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x09, 0x0E, 0x0F, 0x10};
constexpr std::array<uint8_t, 10> kSmbllLand = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x09, 0x0E, 0x0F, 0x10};
constexpr std::array<uint8_t, 3> kSmb1Water = {0x07, 0x0A, 0x0B};
// SMB2U's (SMB2U/Generated/Defs.h, SpriteID_NorSprXX_*): the Shy Guys,
// Tweeter, Porcupo, the Snifits, Ostro, the Bob-omb, the Ninjis, the
// Beezos, Pokey, the Pansers and Flurry. Staying: hearts, the Albatosses and
// Pidgit (rides a level can need), Phanto, the Cobrats (vases, sand),
// Hoopster (vines), Trouter (waterfalls), the Sparks (walls), Autobomb, the
// vase spawners, bosses and what they throw, items and generators. SMB2U has
// no swimming enemies. An enemy from another world draws from a GuGFX guest
// bank (SMB2U/Randomizer.cpp).
constexpr std::array<uint8_t, 18> kSmb2uLand = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
                                                 0x0D, 0x0E, 0x0F, 0x10, 0x1A, 0x23, 0x24, 0x25, 0x29};

// SMB3's (SMB3/Generated/Defs.h, SpriteID_NorSprXXX_*). Land: the Koopas
// and Paratroopas, the Goombas and Paragoombas, the Buzzy Beetle and
// Parabuzzy, the Spiny, the four Bros, Dry Bones, the Buster Beetle, the
// wind-up Bob-omb ($55, a level's; $50 is the lit one the cannons fire, and
// took its place until 2026-09-28 -- same index, so seeds pick the same
// entries), the Boo, both Hot Foots, the three Nippers, the giant Koopas,
// Goomba and Paratroopa, the Chain Chomp and the Fire Chomp. Water: the
// chasing, green and yellow Cheep-Cheeps, the Blooper and both Blooper
// Nannies. Not the free Chain Chomp or the Spiny Cheep-Cheep: no level's
// list has them (something else spawns them), so no level says which
// graphics they need. Staying: bosses, Lakitu, every Piranha Plant, Thwomps, Podoboos,
// the jumping Cheep-Cheeps (their spots are the level's), the Kuribo's shoe,
// Rocky Wrench, the Angry Sun, the Fire Snake, the Stretches, items,
// platforms and generators. A Hammer Bro battle's list (the mini chest's
// generator) is left alone by the game (SMB3/Randomizer.cpp). An enemy away
// from its graphics draws from a GuGFX guest bank.
constexpr std::array<uint8_t, 30> kSmb3Land = {
    0x2F, 0x30, 0x33, 0x39, 0x3D, 0x3F, 0x40, 0x45, 0x55, 0x58, 0x6C, 0x6D, 0x6E, 0x6F, 0x70,
    0x71, 0x72, 0x73, 0x74, 0x7A, 0x7B, 0x7C, 0x7E, 0x80, 0x81, 0x82, 0x86, 0x87, 0x89, 0x9F};
constexpr std::array<uint8_t, 6> kSmb3Water = {0x3B, 0x61, 0x62, 0x6A, 0x77, 0x88};

std::span<const uint8_t> LandPool(uint8_t game) {
    if (game == 0) return kSmb1Land;
    if (game == 1) return kSmbllLand;
    if (game == 2) return kSmb2uLand;
    if (game == 3) return kSmb3Land;
    return {};
}

std::span<const uint8_t> WaterPool(uint8_t game) {
    if (game == 0 || game == 1) return kSmb1Water;
    if (game == 3) return kSmb3Water;
    return {};
}

// Pool version 2's kinds (EnemyKind), by sprite ID. The same enemies as
// version 1's pools, but for two of SMB3's that no level's list names (the
// wandering Hot Foot, $45, and the yellow Cheep-Cheep, $88): no level says
// which graphics they need, so away from a level that happens to have them
// loaded they drew as garbage.
struct KindEntry {
    uint8_t id;
    EnemyKind kind;
};
constexpr EnemyKind kG = EnemyKind::Ground, kT = EnemyKind::Tall, kF = EnemyKind::Flier,
                    kS = EnemyKind::Swimmer, kP = EnemyKind::Stationary;
// SMB1: the Koopas, the Buzzy Beetle, the standing Koopa, the Goomba and the
// bouncing Paratroopa walk or hop; the Hammer Bro is tall; the hovering,
// vertical and horizontal Paratroopas fly; the Blooper and the Cheep-Cheeps
// swim. The Lost Levels: the same, less $04 (its upside-down Piranha Plant).
constexpr KindEntry kSmb1Kinds[] = {{0x00, kG}, {0x01, kG}, {0x02, kG}, {0x03, kG}, {0x04, kG}, {0x05, kT},
                                    {0x06, kG}, {0x07, kS}, {0x09, kF}, {0x0A, kS}, {0x0B, kS}, {0x0E, kG},
                                    {0x0F, kF}, {0x10, kF}};
constexpr KindEntry kSmbllKinds[] = {{0x00, kG}, {0x01, kG}, {0x02, kG}, {0x03, kG}, {0x05, kT}, {0x06, kG}, {0x07, kS},
                                     {0x09, kF}, {0x0A, kS}, {0x0B, kS}, {0x0E, kG}, {0x0F, kF}, {0x10, kF}};
// SMB2U: the Shy Guys, Tweeter, Porcupo, the Snifits, the Bob-omb, the
// Ninjis, the walking Pansers and Flurry on the ground; Ostro (with its
// rider) and Pokey tall; the Beezos fly; the red Panser stands and fires.
constexpr KindEntry kSmb2uKinds[] = {{0x01, kG}, {0x02, kG}, {0x03, kG}, {0x04, kG}, {0x05, kG}, {0x06, kG},
                                     {0x07, kG}, {0x08, kT}, {0x09, kG}, {0x0D, kG}, {0x0E, kG}, {0x0F, kF},
                                     {0x10, kF}, {0x1A, kT}, {0x23, kP}, {0x24, kG}, {0x25, kG}, {0x29, kG}};
// SMB3: the Hot Foot, Dry Bones, the Buster Beetle, the wind-up Bob-omb,
// the Koopas, the bouncing Paratroopa, the Buzzy Beetle, the Spiny, the
// Goombas and the hopping Nipper on the ground; the giants and the Bros tall;
// the Boo, the Fire Chomp, the other Paratroopas, the Paragoomba and the
// Para-Beetle fly; the Nipper Plant, the fire-breathing Nipper and the Chain
// Chomp stay put; the Cheep-Cheeps, the Blooper and the Blooper Nannies swim.
constexpr KindEntry kSmb3Kinds[] = {
    {0x2F, kF}, {0x30, kG}, {0x33, kP}, {0x39, kG}, {0x3D, kP}, {0x3F, kG}, {0x40, kG}, {0x55, kG}, {0x58, kF},
    {0x6C, kG}, {0x6D, kG}, {0x6E, kG}, {0x6F, kF}, {0x70, kG}, {0x71, kG}, {0x72, kG}, {0x73, kG}, {0x74, kF},
    {0x7A, kT}, {0x7B, kT}, {0x7C, kT}, {0x7E, kT}, {0x80, kF}, {0x81, kT}, {0x82, kT}, {0x86, kT}, {0x87, kT},
    {0x89, kP}, {0x9F, kF}, {0x3B, kS}, {0x61, kS}, {0x62, kS}, {0x6A, kS}, {0x77, kS}};

std::span<const KindEntry> KindTable(uint8_t game) {
    if (game == 0) return kSmb1Kinds;
    if (game == 1) return kSmbllKinds;
    if (game == 2) return kSmb2uKinds;
    if (game == 3) return kSmb3Kinds;
    return {};
}

// Whether a `pick` of kind `k` may take an entry of kind `entry`.
bool KindsTrade(EnemyKind entry, EnemyKind k, bool waterAnywhere) {
    if (entry == k) return true;
    const bool wetOrDry = (entry == EnemyKind::Ground || entry == EnemyKind::Swimmer) &&
                          (k == EnemyKind::Ground || k == EnemyKind::Swimmer);
    return waterAnywhere && wetOrDry;
}

// Enemies a level can need to finish, so an entry naming one is never
// shuffled, whatever the pools say -- checked before them (EnemyClassOf).
// SMB2U: the Trouters, which some waterfalls can only be crossed on; the
// three Albatosses and Pidgit (and his carpet), ridden across gaps;
// Autobomb, ridden; Birdo and her eggs, the egg a raft across 4-x's
// gaps; the falling log, a platform.
constexpr std::array<uint8_t, 10> kSmb2uProgression = {0x0A, 0x0B, 0x0C, 0x12, 0x13, 0x1C, 0x1E, 0x26, 0x3B, 0x41};

// Entries whose enemy a level needs for its shell (plan §5): a kicked shell
// that breaks bricks as it bounces between them. SMB3's 2-3: the two green
// Koopas at the end of the main area ($27F7A0, SMB3_LevelData_2_3_Sprite_Main,
// its last two entries) are the way through the brick wall there; without
// them it takes a P-switch run few players can make. Such an entry is dealt
// only enemies with a shell that breaks the host's bricks: SMB3's Koopas and
// Buzzy Beetle, and as guests (GuestShellHit) SMB1's and The Lost Levels'.
// Checked before the pools, in every pool version, like the progression
// enemies: a record made before this rule still gets a shell there. (The
// same for KeptEntries, below.)
constexpr ShellEntry kShellEntries[] = {
    {3, 0x27F7A0, 0x2B, 0x6C},
    {3, 0x27F7A0, 0x2E, 0x6C},
};
// SMB3's 5-6 ($27F4F0, SMB3_LevelData_5_6_Sprite_Main): its sixteen
// Para-Beetles ($9F) are the auto-scroller's ground -- ridden across the
// sky, near impossible without them. Para-Beetles in other lists shuffle.
constexpr KeptEntry kKeptEntries[] = {
    {3, 0x27F4F0, 0x9F},
};
// Each game's enemies with such a shell. SMB2U has none.
constexpr std::array<uint8_t, 4> kSmbShells = {0x00, 0x01, 0x02, 0x03}; // the Koopas, the Buzzy Beetle
constexpr std::array<uint8_t, 3> kSmb3Shells = {0x6C, 0x6D, 0x70};       // the Koopas, the Buzzy Beetle

bool Contains(std::span<const uint8_t> pool, uint8_t id) {
    for (uint8_t p : pool) {
        if (p == id) return true;
    }
    return false;
}

} // namespace

std::span<const uint8_t> ProgressionEnemies(uint8_t game) {
    if (game == 2) return kSmb2uProgression;
    return {};
}

std::span<const ShellEntry> ShellEntries() {
    return kShellEntries;
}

std::span<const KeptEntry> KeptEntries() {
    return kKeptEntries;
}

std::span<const uint8_t> ShellEnemies(uint8_t game) {
    if (game == 0 || game == 1) return kSmbShells;
    if (game == 3) return kSmb3Shells;
    return {};
}

bool EnemyShuffleAvailable(uint8_t game) {
    return game < kGameCount;
}

EnemyClass EnemyClassOf(uint8_t game, uint8_t id) {
    if (Contains(ProgressionEnemies(game), id)) return EnemyClass::Kept;
    if (Contains(LandPool(game), id)) return EnemyClass::Land;
    if (Contains(WaterPool(game), id)) return EnemyClass::Water;
    return EnemyClass::Kept;
}

EnemyKind EnemyKindOf(uint8_t game, uint8_t id) {
    if (Contains(ProgressionEnemies(game), id)) return EnemyKind::Kept;
    for (const KindEntry& e : KindTable(game)) {
        if (e.id == id) return e.kind;
    }
    return EnemyKind::Kept;
}

const char* EnemyKindName(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Ground: return "ground";
        case EnemyKind::Tall: return "tall";
        case EnemyKind::Flier: return "flier";
        case EnemyKind::Swimmer: return "swimmer";
        case EnemyKind::Stationary: return "stationary";
        case EnemyKind::Kept: break;
    }
    return "kept";
}

bool GuestEnemiesAvailable(uint8_t game) {
    // Games::Guest::Director::Available: every game.
    return game < kGameCount;
}

uint8_t GuestEnemyGames() {
    uint8_t mask = 0;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (GuestEnemiesAvailable(g)) mask = static_cast<uint8_t>(mask | (1u << g));
    }
    return mask;
}

namespace {

uint64_t EnemySeed(const std::vector<uint16_t>& enemyMap) {
    return static_cast<uint64_t>(enemyMap[0]) | (static_cast<uint64_t>(enemyMap[1]) << 16) |
           (static_cast<uint64_t>(enemyMap[2]) << 32) | (static_cast<uint64_t>(enemyMap[3]) << 48);
}

// The pick the level's own needs make, before any pool: a KeptEntries
// entry's own enemy; a ShellEntries entry's one of the host's shells or,
// with `guests`, a guest game's. Nothing for any other entry.
std::optional<EnemyPick> PickRequired(uint8_t game, uint8_t guests, const std::vector<uint16_t>& enemyMap, uint8_t id,
                                      uint32_t key) {
    for (const KeptEntry& e : kKeptEntries) {
        if (e.game == game && e.id == id && (key >> 8) == e.list) return EnemyPick{game, id};
    }
    for (const ShellEntry& e : kShellEntries) {
        if (e.game != game || e.id != id || key != ((e.list << 8) | e.offset)) continue;
        std::vector<EnemyPick> pool;
        for (int step = 0; step < kGameCount + 1; ++step) {
            const uint8_t g = step == 0 ? game : static_cast<uint8_t>(step - 1);
            if (step > 0 && (g == game || (guests & (1u << g)) == 0)) continue;
            for (uint8_t shell : ShellEnemies(g)) pool.push_back({g, shell});
        }
        return pool[static_cast<size_t>(HashU64(key, EnemySeed(enemyMap)) % pool.size())];
    }
    return std::nullopt;
}

// Pool version 2: every enemy of a kind that may take `id`'s entry, from
// `game` and then each game in `guests` in game order.
EnemyPick PickByKind(uint8_t game, uint8_t guests, const std::vector<uint16_t>& enemyMap, uint8_t id, uint32_t key) {
    const EnemyKind kind = EnemyKindOf(game, id);
    if (kind == EnemyKind::Kept) {
        return {game, id};
    }
    const bool waterAnywhere = (enemyMap[4] & kEnemyFlagWaterAnywhere) != 0;
    std::vector<EnemyPick> pool;
    for (int step = 0; step < kGameCount + 1; ++step) {
        const uint8_t g = step == 0 ? game : static_cast<uint8_t>(step - 1);
        if (step > 0 && (g == game || (guests & (1u << g)) == 0)) continue;
        for (const KindEntry& e : KindTable(g)) {
            if (KindsTrade(kind, e.kind, waterAnywhere)) pool.push_back({g, e.id});
        }
    }
    if (pool.empty()) {
        return {game, id};
    }
    return pool[static_cast<size_t>(HashU64(key, EnemySeed(enemyMap)) % pool.size())];
}

} // namespace

EnemyPick PickEnemyAcross(uint8_t game, const std::vector<uint16_t>& enemyMap, uint8_t id, uint32_t key) {
    if (enemyMap.size() < kEnemyMapSize || (enemyMap[4] & kEnemyFlagAllGames) == 0 ||
        (enemyMap[5] != 1 && enemyMap[5] != 2)) {
        return {game, PickEnemy(game, enemyMap, id, key)};
    }
    // The record's guest games, less any this build cannot run.
    const uint8_t guests = static_cast<uint8_t>((enemyMap[4] >> kEnemyFlagGuestShift) & GuestEnemyGames());
    if (const auto required = PickRequired(game, guests, enemyMap, id, key)) {
        return *required;
    }
    if (enemyMap[5] == 2) {
        return PickByKind(game, guests, enemyMap, id, key);
    }
    const EnemyClass cls = EnemyClassOf(game, id);
    if (cls == EnemyClass::Kept) {
        return {game, id};
    }
    const uint64_t seed = EnemySeed(enemyMap);
    const bool waterAnywhere = (enemyMap[4] & kEnemyFlagWaterAnywhere) != 0;
    // The host's pool first, then each guest game's in game order.
    std::vector<EnemyPick> pool;
    for (int step = 0; step < kGameCount + 1; ++step) {
        const uint8_t g = step == 0 ? game : static_cast<uint8_t>(step - 1);
        if (step > 0 && (g == game || (guests & (1u << g)) == 0)) continue;
        if (waterAnywhere || cls == EnemyClass::Land) {
            for (uint8_t e : LandPool(g)) pool.push_back({g, e});
        }
        if (waterAnywhere || cls == EnemyClass::Water) {
            for (uint8_t e : WaterPool(g)) pool.push_back({g, e});
        }
    }
    if (pool.empty()) {
        return {game, id};
    }
    return pool[static_cast<size_t>(HashU64(key, seed) % pool.size())];
}

uint8_t PickEnemy(uint8_t game, const std::vector<uint16_t>& enemyMap, uint8_t id, uint32_t key) {
    if (enemyMap.size() < kEnemyMapSize || (enemyMap[5] != 1 && enemyMap[5] != 2)) {
        return id;
    }
    if (const auto required = PickRequired(game, 0, enemyMap, id, key)) {
        return required->id;
    }
    if (enemyMap[5] == 2) {
        return PickByKind(game, 0, enemyMap, id, key).id;
    }
    // Pool version 1: land and water.
    const EnemyClass cls = EnemyClassOf(game, id);
    if (cls == EnemyClass::Kept) {
        return id;
    }
    const uint64_t seed = EnemySeed(enemyMap);
    const bool waterAnywhere = (enemyMap[4] & 0x01) != 0;
    const std::span<const uint8_t> land = LandPool(game), water = WaterPool(game);
    const size_t count = waterAnywhere ? land.size() + water.size() : (cls == EnemyClass::Land ? land.size() : water.size());
    if (count == 0) {
        return id;
    }
    size_t pick = static_cast<size_t>(HashU64(key, seed) % count);
    if (waterAnywhere) {
        return pick < land.size() ? land[pick] : water[pick - land.size()];
    }
    return cls == EnemyClass::Land ? land[pick] : water[pick];
}

} // namespace Randomizer
