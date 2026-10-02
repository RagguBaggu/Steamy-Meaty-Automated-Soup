#pragma once

#include <cstdint>
#include <span>
#include <string>

// The counted item box (docs/ITEM_BOX_PLAN.md): the file's inventory, a
// count per kind of item, shared by every game of the file. SMB3's map box
// is its first view (Games/SMB3/Inventory.cpp); a multi-game overworld will
// be another. It is an enhancement: off, SMB3's box is the cartridge's own
// 28 slots and nothing here is read.
//
// A kind is game << 8 | item. SMB3's are its own box item numbers (1 Super
// Mushroom ... $0D Music Box, IndividualPlayerData::ReserveSlots' values);
// the other games' use the same numbers for the same things: 1 Mushroom, 2
// Fire Flower, 9 Starman.
namespace Randomizer {

class Store;

constexpr uint16_t InventoryKind(uint8_t game, uint8_t item) { return static_cast<uint16_t>((game << 8) | item); }
constexpr uint8_t InventoryKindGame(uint16_t kind) { return static_cast<uint8_t>(kind >> 8); }
constexpr uint8_t InventoryKindItem(uint16_t kind) { return static_cast<uint8_t>(kind); }

inline constexpr uint8_t kInventoryMushroom = 0x01;
inline constexpr uint8_t kInventoryFireFlower = 0x02;
inline constexpr uint8_t kInventoryStarman = 0x09;

// Every kind, in the order a view shows them: SMB3's thirteen, then SMB1's,
// The Lost Levels' and SMB2's.
std::span<const uint16_t> InventoryKinds();
bool IsInventoryKind(uint16_t kind);
// "SMB3 Fire Flower", "Lost Levels Starman".
std::string InventoryKindName(uint16_t kind);
// The kinds Archipelago gives as one reusable item (Items.h kSmb3Reusable:
// SMB3's P-Wing, Hammer and Warp Whistle). Received that way, the view shows
// them without a count and a use never takes one away; found in a chest they
// count like any other.
bool InventoryReusable(uint16_t kind);

// A start effect waiting for a game's next level (a Starman, or SMB2's
// Mushroom, used from another game's slot): kept in the inventory too, as
// game << 8 | $80 | item, never shown as a slot.
constexpr uint16_t InventoryPendingKind(uint8_t game, uint8_t item) { return InventoryKind(game, static_cast<uint8_t>(0x80 | item)); }

// Another game's item used from the box (SMB3::Game::TakeInventoryUses):
// a Mushroom or Fire Flower raises every character of its game to it in the
// file's profiles (never lowers one); a Starman, or SMB2's Mushroom, waits
// for that game's next level (InventoryPendingKind).
void ApplyInventoryUse(Store& store, int file, uint16_t kind);

} // namespace Randomizer
