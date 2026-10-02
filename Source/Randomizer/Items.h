#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// The Archipelago items this world's slot can receive (docs/AP1_PLAN.md §6,
// §10.1 and §10.7-12), named and numbered here once so the port and the
// APWorld (through Catalog.json) agree. An item ID is 32 bits:
//
//   [31:28] 0
//   [27:24] game (0 SMB1, 1 SMBLL, 2 SMB2U, 3 SMB3)
//   [23:20] kind (ItemKind)
//   [15:0]  the argument: a world, a level (Levels(game)'s index), a suit
//
// Items are a separate number space from locations, as Archipelago keeps
// them. IDs are forever: a later catalogue may add items, never renumber
// one. What an item does is the file's Unlocks (below) and, for the ones
// used up (a 1-up), the game's own counters at a clean point.
namespace Randomizer {

enum class ItemKind : uint8_t {
    WorldUnlock = 1,        // a world of the game may be entered (§10.1)
    LevelUnlock = 2,        // a level of the game may be entered (§10.1)
    ProgressivePowerUp = 3, // SMB1/SMBLL: big, fire; SMB3: big, fire, raccoon (§10.7)
    Suit = 4,               // SMB3: frog, tanooki or hammer suit, each its own (§10.11)
    ProgressiveStarman = 5, // every game: the Starman at half, normal, 1.5x its time (§10.7)
    ExtraHeart = 6,         // SMB2: one of two permanent extra hearts (§10.10)
    InventoryItem = 7,      // SMB3: an item for the map's inventory (the P-wing, §10.6)
    OneUp = 8,              // every game: an extra life (filler)
    MapKey = 9,             // SMB3: something that changes the map for good (Smb3MapKey)
    Coins = 10,             // every game: coins, as many as the argument (filler)
};

// Archipelago's classification, as the catalogue suggests it to the APWorld.
enum class ItemClassification : uint8_t { Filler = 0, Progression = 1, Useful = 2 };

// SMB3's suits (ItemKind::Suit's argument).
enum class Smb3Suit : uint8_t { Frog = 0, Tanooki = 1, Hammer = 2 };
// SMB3's inventory items (ItemKind::InventoryItem's argument): the game's
// own item numbers (IndividualPlayerData::ReserveSlots' values).
inline constexpr uint16_t kSmb3InventoryPWing = 0x08;
inline constexpr uint16_t kSmb3InventoryHammer = 0x0B;      // breaks a map boulder
inline constexpr uint16_t kSmb3InventoryWarpWhistle = 0x0C;
// SMB3's box items dealt as filler (the user, 2026-10-01): one each into the
// box, any kind whatever the tiers held -- using one is capped like a found
// power-up (the box offer, BoxOffer.h). Not the suits (their own unlocks) nor
// the reusable three.
inline constexpr uint16_t kSmb3BoxFiller[] = {0x01, 0x02, 0x03, 0x07, 0x09, 0x0A, 0x0D};
// The coin items' amounts.
inline constexpr uint16_t kCoinItems[] = {1, 10};

// SMB3's map keys (ItemKind::MapKey's argument). The Water Land Drawbridge
// Controller lowers world 3's drawbridges for good -- in a run with the
// drawbridge option (GameSettings::logicEnhancements bit 1), which keeps them
// raised until it arrives (the user, 2026-09-30; opt-in, since it changes the
// cartridge's toggle on every level entered and left).
enum class Smb3MapKey : uint8_t { Drawbridges = 0 };

// The box items Archipelago gives as one reusable copy each (the user,
// 2026-09-30): back in a player's box whenever it has none of it.
inline constexpr uint16_t kSmb3Reusable[] = {kSmb3InventoryPWing, kSmb3InventoryHammer, kSmb3InventoryWarpWhistle};

constexpr uint32_t MakeItem(uint8_t game, ItemKind kind, uint16_t arg = 0) {
    return (static_cast<uint32_t>(game & 0x0F) << 24) | (static_cast<uint32_t>(kind) << 20) | arg;
}
constexpr uint8_t ItemGame(uint32_t id) { return static_cast<uint8_t>((id >> 24) & 0x0F); }
constexpr ItemKind ItemKindOf(uint32_t id) { return static_cast<ItemKind>((id >> 20) & 0x0F); }
constexpr uint16_t ItemArg(uint32_t id) { return static_cast<uint16_t>(id); }

struct Item {
    uint32_t id;
    std::string name;   // "SMB1 World 3", "SMB3 Frog Suit"
    uint8_t count;      // how many the pool holds (a progressive item's tiers)
    ItemClassification classification;
};
// Every item of `game`, in the catalogue's order.
const std::vector<Item>& Items(uint8_t game);
bool IsItem(uint32_t id);
std::string ItemName(uint32_t id);

// Worlds and tiers per game.
uint8_t WorldCount(uint8_t game);         // SMB1 8, SMBLL 13, SMB2 7, SMB3 8
uint8_t PowerUpTiers(uint8_t game);       // SMB1/SMBLL 2, SMB2 0, SMB3 3
inline constexpr uint8_t kStarmanTiers = 3;
inline constexpr uint8_t kExtraHearts = 2;

// What a file's received items unlock (docs/AP1_PLAN.md §10.9-12): counted
// from the list the server sent, in any order. An unlock is a cap: a power-up
// found in a level gives at most the tier held. Each applies to every
// character of its game and no other game's.
struct Unlocks {
    std::array<uint8_t, 4> powerUp{};  // progressive power-up tiers held (0: none)
    uint8_t suits = 0;                 // SMB3: bit Smb3Suit
    std::array<uint8_t, 4> starman{};  // Starman tiers held (0: it does nothing)
    uint8_t extraHearts = 0;           // SMB2: 0-2
    std::array<std::vector<bool>, 4> worlds;  // per game, per world
    std::array<std::vector<bool>, 4> levels;  // per game, per Levels(game) index
    std::vector<uint16_t> inventory;          // SMB3 items received, in order
    uint8_t smb3MapKeys = 0;                  // SMB3: bit Smb3MapKey
    std::array<uint16_t, 4> oneUps{};         // lives received, per game
};
Unlocks UnlocksFrom(const std::vector<uint32_t>& items);

// The Starman's time at `tier` (0-3) as a fraction of its own: 0, 1/2, 1,
// 3/2 -- `normal` scaled and rounded down, at least 1 once held.
uint16_t StarmanTime(uint8_t tier, uint16_t normal);

// What a slot needs to be played (docs/AP1_PLAN.md §10.1): its world's
// unlock, its own, or both.
enum class AccessMode : uint8_t { Worlds = 0, Levels = 1, Both = 2 };
// Per slot of `game` (Levels(game)'s order), whether it may be played.
std::vector<bool> SlotAccess(const Unlocks& unlocks, uint8_t game, AccessMode mode);
// Per world of `game`, whether any of its slots may be played.
std::vector<bool> WorldAccess(const Unlocks& unlocks, uint8_t game, AccessMode mode);

// What a game's Options take from the unlocks (each game's Options say what
// the fields do there; -1 is the cartridge's own).
struct GameItemOptions {
    int8_t powerUpCap = -1;     // SMB1, SMBLL, SMB3: the progressive tier held
    uint8_t suits = 0x07;       // SMB3
    int16_t starTime = -1;      // the Starman's timer value, 0 none
    bool starSlow = false;      // SMB3's 1.5x Starman: $E0 counted two frames in three
    int8_t healthUpgrades = -1; // SMB2: the extra hearts held
    uint16_t restock = 0;       // SMB3: bit n, inventory item n received and reusable (kSmb3Reusable)
    bool drawbridgesLowered = false; // SMB3: the Water Land Drawbridge Controller received
};
// The Starman's own timer values: SMB1/SMBLL $07AF $23, SMB2 $04E1 $3F,
// SMB3 $0553 $E0 (eight bits, so its 1.5x is $E0 slowed, not $150).
GameItemOptions ItemOptionsFor(const Unlocks& unlocks, uint8_t game);

} // namespace Randomizer
