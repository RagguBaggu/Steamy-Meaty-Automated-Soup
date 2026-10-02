#include "Randomizer/Inventory.h"

#include <algorithm>
#include <array>

#include "Randomizer/Characters.h"
#include "Randomizer/Items.h"
#include "Randomizer/Record.h"

namespace Randomizer {

namespace {

constexpr std::array<uint16_t, 13 + 3 + 3 + 2> kKinds = {
    InventoryKind(3, 0x01), InventoryKind(3, 0x02), InventoryKind(3, 0x03), InventoryKind(3, 0x04),
    InventoryKind(3, 0x05), InventoryKind(3, 0x06), InventoryKind(3, 0x07), InventoryKind(3, 0x08),
    InventoryKind(3, 0x09), InventoryKind(3, 0x0A), InventoryKind(3, 0x0B), InventoryKind(3, 0x0C),
    InventoryKind(3, 0x0D),
    InventoryKind(0, kInventoryMushroom), InventoryKind(0, kInventoryFireFlower), InventoryKind(0, kInventoryStarman),
    InventoryKind(1, kInventoryMushroom), InventoryKind(1, kInventoryFireFlower), InventoryKind(1, kInventoryStarman),
    InventoryKind(2, kInventoryMushroom), InventoryKind(2, kInventoryStarman),
};

constexpr const char* kGamePrefix[] = {"SMB1", "Lost Levels", "SMB2", "SMB3"};
constexpr const char* kSmb3Names[] = {"",           "Super Mushroom", "Fire Flower", "Super Leaf", "Frog Suit",
                                      "Tanooki Suit", "Hammer Suit",  "Jugem's Cloud", "P-Wing",   "Starman",
                                      "Anchor",     "Hammer",         "Warp Whistle", "Music Box"};

} // namespace

std::span<const uint16_t> InventoryKinds() { return kKinds; }

bool IsInventoryKind(uint16_t kind) { return std::find(kKinds.begin(), kKinds.end(), kind) != kKinds.end(); }

std::string InventoryKindName(uint16_t kind) {
    if (!IsInventoryKind(kind)) return {};
    const uint8_t game = InventoryKindGame(kind), item = InventoryKindItem(kind);
    std::string name = std::string(kGamePrefix[game]) + " ";
    if (game == 3) return name + kSmb3Names[item];
    switch (item) {
        case kInventoryMushroom: return name + (game == 2 ? "Mushroom" : "Super Mushroom");
        case kInventoryFireFlower: return name + "Fire Flower";
        default: return name + "Starman";
    }
}

bool InventoryReusable(uint16_t kind) {
    if (InventoryKindGame(kind) != 3) return false;
    const uint8_t item = InventoryKindItem(kind);
    return std::find(std::begin(kSmb3Reusable), std::end(kSmb3Reusable), item) != std::end(kSmb3Reusable);
}

void ApplyInventoryUse(Store& store, int file, uint16_t kind) {
    const uint8_t game = InventoryKindGame(kind), item = InventoryKindItem(kind);
    if (game == 3 || !IsInventoryKind(kind)) return; // (SMB3's own act in SMB3)
    if (game != 2 && (item == kInventoryMushroom || item == kInventoryFireFlower)) {
        const uint8_t tier = item == kInventoryMushroom ? 1 : 2; // SMB1/The Lost Levels: $0756's 1 big, 2 fire
        for (Character c : CharactersOf(game)) {
            if (store.PowerUp(file, c) < tier) store.SetPowerUp(file, c, tier);
        }
        return;
    }
    store.AddInventory(file, InventoryPendingKind(game, item), 1);
}

} // namespace Randomizer
