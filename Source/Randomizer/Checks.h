#pragma once

#include <cstdint>
#include <functional>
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
    WhiteToadHouse = 4, // SMB3: a white Toad house's chest; place = the panel of the level that earned it
    // Pickups (PickupLocation): coins, blocks that give something (? blocks,
    // hidden blocks, multi-coin blocks, item bricks; never a plain brick),
    // and SMB2U's pluckable grass. SMB3's giant ?-blocks are sprites: a Block
    // with the variant bit, at the sprite's cell, its "tile" the sprite ID.
    Coin = 5,
    Block = 6,
    Grass = 7,
    // SMB2U: one of a level's two subspace Mushrooms (the life meter's
    // heart); place = world << 8 | level, sub = which (0: tile $41, 1: $42).
    // Scanned like the pickups (Pickups.inc), but a sprite, never tinted
    // through the tilemap.
    Mushroom = 8,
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
// Its one chest is the room's middle one (sub-index 1).
constexpr uint32_t Smb3WhiteHouseLocation(uint16_t triggerPanel) {
    return MakeLocation(3, CheckKind::WhiteToadHouse, triggerPanel, 1);
}
// SMB2U: mushroom `which` (0 or 1) of level `levelIndex` (0-19, as
// $0531 counts them: three a world, world 7 two).
constexpr uint32_t Smb2MushroomLocation(uint8_t levelIndex, uint8_t which) {
    const uint8_t world = static_cast<uint8_t>(levelIndex < 18 ? levelIndex / 3 : 6);
    const uint8_t level = static_cast<uint8_t>(levelIndex < 18 ? levelIndex % 3 : levelIndex - 18);
    return MakeLocation(2, CheckKind::Mushroom, static_cast<uint16_t>((world << 8) | level), which);
}

// A pickup's ID packs 24 bits: its area (8), a variant bit (The Lost
// Levels' hard mode; SMB2U's subspace) and its position in the area (15),
// each game's own (SMB1 and The Lost Levels: column * 16 + row). Bits 0-19
// of that go in bits 0-19 of the ID and bits 20-23 in bits 28-31, leaving
// the game and kind where every ID has them.
constexpr uint32_t PickupLocation(uint8_t game, CheckKind kind, uint8_t area, uint16_t position, bool variant) {
    const uint32_t payload = (static_cast<uint32_t>(area) << 16) | (variant ? 0x8000u : 0u) | (position & 0x7FFFu);
    return ((payload >> 20) << 28) | (static_cast<uint32_t>(game & 0x0F) << 24) |
           (static_cast<uint32_t>(kind) << 20) | (payload & 0xFFFFFu);
}
constexpr bool IsPickupKind(CheckKind kind) {
    return kind == CheckKind::Coin || kind == CheckKind::Block || kind == CheckKind::Grass;
}
constexpr uint32_t PickupPayload(uint32_t id) { return ((id >> 28) << 20) | (id & 0xFFFFFu); }
constexpr uint8_t PickupArea(uint32_t id) { return static_cast<uint8_t>(PickupPayload(id) >> 16); }
constexpr bool PickupVariant(uint32_t id) { return (PickupPayload(id) & 0x8000u) != 0; }
constexpr uint16_t PickupPosition(uint32_t id) { return static_cast<uint16_t>(PickupPayload(id) & 0x7FFFu); }

// What an Archipelago location holds, as the world shows it until the
// location is checked (docs/RANDOMIZER_PLAN.md §9): Archipelago's colour for
// the item's class tints the coin, block, grass or chest. A trap is stored
// as the class it disguises itself as (progression or useful); only the
// client's output reveals it, once collected.
enum class ItemClass : uint8_t { None = 0, Progression = 1, Useful = 2, Filler = 3 };
constexpr int kItemClassCount = 4;
// 0xRRGGBB, Archipelago's own colours.
constexpr uint32_t ItemClassColor(ItemClass c) {
    switch (c) {
        case ItemClass::Progression: return 0xAF99EF;
        case ItemClass::Useful: return 0x6C89E5;
        case ItemClass::Filler: return 0x00EEEE;
        default: return 0;
    }
}
// The class a game should show a location as: None once it is checked or
// while its item is unknown. A game's Options carry one; empty in the
// faithful path, where nothing is tinted.
using ItemClassLookup = std::function<ItemClass(uint32_t id)>;

// One pickup the scanner found (Tools/RandomizerCheck --scan-pickups),
// in Randomizer/Generated/Pickups.inc: its key, the tile it was, and the
// level it belongs to (the first of Levels(game) whose areas reach it) with
// whether it is in that level's main area.
struct Pickup {
    uint8_t game;
    CheckKind kind;
    uint8_t area;
    uint16_t position;
    bool variant;
    uint8_t tile;
    uint8_t level; // index into Levels(game)
    bool bonus;    // not the level's main area
    uint32_t Id() const {
        return kind == CheckKind::Mushroom ? Smb2MushroomLocation(level, static_cast<uint8_t>(tile - 0x41))
                                           : PickupLocation(game, kind, area, position, variant);
    }
};
// Every scanned pickup of `game`, in scan order.
std::vector<Pickup> Pickups(uint8_t game);

// SMB3's pickup areas: level-data pointers, numbered in the order the
// scanner first found them (Generated/Smb3Areas.inc; a new one is only ever
// appended, so no ID moves). A pickup's position is its tile's address in
// the level's tile memory less $2000 -- one name per cell, in horizontal
// and vertical levels alike. Its Pickup::level is its place: an index into
// the level-clear panels (Locations' first 91), or $E0 + world for the
// world's generic bonus room, $E8 + world its end-of-level pipe room, $F0 +
// world its coin ship, $F8 + world its fleeing airship.
const std::vector<uint32_t>& Smb3AreaPointers();
int Smb3AreaIndex(uint32_t levelData); // -1: not a scanned area
// The coin ship's pickups (Pickup::level $F0-$F7): every world's ship is one
// area ($26C7B3), so they are World 1's.
const std::vector<uint32_t>& Smb3CoinShipLocations();
// The level-clear location of the level a pickup is in -- 0 for SMB3's
// world rooms (Pickup::level $E0 and up), which several panels lead to.
uint32_t PickupLevelClear(const Pickup& pickup);
// The scanned pickup with location `id` (nullptr: not one).
const Pickup* FindPickup(uint32_t id);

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
// panel tables, each with three chests. Besides them, one room with one
// chest (SMB3_LevelData_SpecialToadHouse, $25968D) serves two kinds of
// house that are not panels:
//  - 1-3's secret house (sprite $07's warp in 1-3's list, the only one): a
//    sublevel of 1-3, so its chest is ToadHouseChest at 1-3's panel.
//  - the white houses the map raises (CODE_29B22C) for enough coins in a
//    level whose sprite list holds the $D4 controller with bit 0 clear:
//    1-4, 2-2, 3-8, 4-2, 5-5, 6-7 and 7-2. Each is WhiteToadHouse at that
//    level's panel, so it stays the level's under the level shuffle.
// Its Hammer Bros are CheckKind::MapSprite: each world's Hammer, Boomerang,
// Sledge and Fire Bros in the map-sprite tables CODE_29A700 loads (15, in
// worlds 1-6), named by their slot.
const std::vector<uint16_t>& Smb3ToadHouses();
// SMB3's white Toad houses: the panels of the seven levels that earn one
// (1-4, 2-2, 3-8, 4-2, 5-5, 6-7, 7-2), each Smb3WhiteHouseLocation's place.
const std::vector<uint16_t>& Smb3WhiteHouseTriggers();
// SMB3: whether a map panel is a level-clear location.
bool Smb3LevelPanel(uint16_t panel);

} // namespace Randomizer
