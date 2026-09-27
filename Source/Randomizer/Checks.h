#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The check catalogue (docs/RANDOMIZER_PLAN.md §7, milestone AP0): every
// location a run can check, named by its *original* place in its own game,
// never by the slot it was played in -- so the level shuffle and Archipelago
// combine. A check is reported by the game module the moment it happens
// (Game::TakeChecks) and kept per save file in Randomizer::Store.
//
// A location ID is 32 bits:
//
//   [31:28] 0
//   [27:24] game (0 SMB1, 1 SMBLL, 2 SMB2U, 3 SMB3)
//   [23:20] kind (CheckKind)
//   [19:16] a sub-index within the place (a Toad house's chest)
//   [15:0]  the place: world << 8 | level (0-based), or SMB3's map panel
//           (world << 12 | row << 8 | column, as Randomizer::LevelEntry::id),
//           or an SMB3 map sprite (world << 8 | slot)
//
// IDs are forever: a later catalogue may add locations, never renumber one.
namespace Randomizer {

enum class CheckKind : uint8_t {
    LevelClear = 1,     // the level was left by any exit but death (plan §4.1)
    ToadHouseChest = 2, // SMB3: one chest of a Toad house (sub-index 0-2, left to right)
    MapSprite = 3,      // SMB3: a Hammer Bros battle won; place = world << 8 | map-sprite slot
};

constexpr uint32_t MakeLocation(uint8_t game, CheckKind kind, uint16_t place, uint8_t sub = 0) {
    return (static_cast<uint32_t>(game & 0x0F) << 24) | (static_cast<uint32_t>(kind) << 20) |
           (static_cast<uint32_t>(sub & 0x0F) << 16) | place;
}
constexpr uint8_t LocationGame(uint32_t id) { return static_cast<uint8_t>((id >> 24) & 0x0F); }
constexpr CheckKind LocationKind(uint32_t id) { return static_cast<CheckKind>((id >> 20) & 0x0F); }
constexpr uint8_t LocationSub(uint32_t id) { return static_cast<uint8_t>((id >> 16) & 0x0F); }
constexpr uint16_t LocationPlace(uint32_t id) { return static_cast<uint16_t>(id); }

// SMB1, The Lost Levels (worlds A-D are 9-12) and SMB2U: a level, 0-based.
constexpr uint32_t LevelClearLocation(uint8_t game, uint8_t world, uint8_t level) {
    return MakeLocation(game, CheckKind::LevelClear, static_cast<uint16_t>((world << 8) | level));
}
// SMB3: a level panel, and a Toad house's chest.
constexpr uint32_t Smb3LevelClearLocation(uint16_t panel) { return MakeLocation(3, CheckKind::LevelClear, panel); }
constexpr uint32_t Smb3ChestLocation(uint16_t panel, uint8_t chest) {
    return MakeLocation(3, CheckKind::ToadHouseChest, panel, chest);
}
constexpr uint32_t Smb3BattleLocation(uint8_t world, uint8_t slot) {
    return MakeLocation(3, CheckKind::MapSprite, static_cast<uint16_t>((world << 8) | slot));
}

struct Location {
    uint32_t id;
    std::string name; // "1-1", "World 3 Toad House 2, middle chest"
};

// Every location of `game`, in the game's own order.
const std::vector<Location>& Locations(uint8_t game);
// Whether `id` is in the catalogue, and its name ("" if not).
bool IsLocation(uint32_t id);
std::string LocationName(uint32_t id);

// SMB3's Toad houses: the map panels whose tileset is 7 in CODE_29BF84's
// panel tables, each with three chests. (The white houses the map raises
// for coins or a score, and 1-3's secret house, are not panels; they wait.)
// Its Hammer Bros are CheckKind::MapSprite: each world's Hammer, Boomerang,
// Sledge and Fire Bros in the map-sprite tables CODE_29A700 loads (15, in
// worlds 1-6), named by their slot.
const std::vector<uint16_t>& Smb3ToadHouses();
// SMB3: whether a map panel is a level-clear location.
bool Smb3LevelPanel(uint16_t panel);

} // namespace Randomizer
