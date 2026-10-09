#include "Games/SMAS/ArchipelagoItems.h"

#include <algorithm>
#include <array>

#include "Games/SMAS/Cartridge.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Inventory.h"
#include "Randomizer/Items.h"

namespace Games::SMAS {

namespace {

bool ApplyInGame(Cartridge& cart, uint8_t game, uint32_t item) {
    switch (game) {
        case 0: return cart.Smb1().ApplyArchipelagoItem(item);
        case 1: return cart.Smbll().ApplyArchipelagoItem(item);
        case 2: return cart.Smb2u().ApplyArchipelagoItem(item);
        case 3: return cart.Smb3().ApplyArchipelagoItem(item);
        default: return true;
    }
}

} // namespace

void ApplyArchipelagoItems(Cartridge& cart, Randomizer::Store& store, int file) {
    using Randomizer::ItemKind;
    const std::vector<uint32_t>& items = store.ArchipelagoItems(file);
    const int running = cart.ActiveGameX2() / 2 - 1; // -1: the shell
    std::array<bool, Randomizer::kGameCount> waiting{}; // a game's earlier item is still pending
    for (size_t i = 0; i < items.size(); ++i) {
        const uint32_t item = items[i];
        const uint8_t game = Randomizer::ItemGame(item);
        const ItemKind kind = Randomizer::ItemKindOf(item);
        if (store.ArchipelagoItemApplied(file, i)) {
            continue;
        }
        if (!Randomizer::IsItem(item) || game >= Randomizer::kGameCount) {
            store.SetArchipelagoItemApplied(file, i); // a newer APWorld's: nothing here does it
            continue;
        }
        switch (kind) {
            case ItemKind::WorldUnlock:
            case ItemKind::LevelUnlock:
            case ItemKind::ProgressivePowerUp: // a cap: the tier may now be picked up, nobody grows (the user, 2026-09-30)
            case ItemKind::ProgressiveStarman:
            case ItemKind::ExtraHeart:
            case ItemKind::Character: // AP2 2c: the picker offers him from now on
                store.SetArchipelagoItemApplied(file, i); // counted, nothing to do once
                continue;
            default:
                break;
        }
        // The counted item box (always on in Archipelago mode,
        // docs/ITEM_BOX_PLAN.md): an SMB3 box item or suit goes into the
        // file's inventory at once, whatever is running. (The reusable three
        // are SMB3's to show whenever received: Options::restock.)
        if (game < 3 && kind == ItemKind::InventoryItem) { // another game's box item: the inventory's
            store.AddInventory(file, Randomizer::InventoryKind(game, static_cast<uint8_t>(Randomizer::ItemArg(item))), 1);
            store.SetArchipelagoItemApplied(file, i);
            continue;
        }
        if (game == 3 && (kind == ItemKind::InventoryItem || kind == ItemKind::Suit)) {
            const uint16_t arg = Randomizer::ItemArg(item);
            const uint8_t box = static_cast<uint8_t>(kind == ItemKind::Suit ? 0x04 + arg : arg);
            const uint16_t invKind = Randomizer::InventoryKind(3, box);
            if (!Randomizer::InventoryReusable(invKind)) store.AddInventory(file, invKind, 1);
            store.SetArchipelagoItemApplied(file, i);
            continue;
        }
        if (running != game || waiting[game]) {
            waiting[game] = true;
            continue;
        }
        if (ApplyInGame(cart, game, item)) {
            store.SetArchipelagoItemApplied(file, i);
        } else {
            waiting[game] = true;
        }
    }
}

void ArchipelagoAccessFor(const Randomizer::Store& store, Boot::Options& options) {
    options.archipelagoAccessKnown = 0;
    options.archipelagoSlots.fill(0);
    for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
        const std::optional<Randomizer::ArchipelagoLink>& link = store.Archipelago(file);
        if (!link) continue;
        const Randomizer::Unlocks unlocks = Randomizer::UnlocksFrom(store.ArchipelagoItems(file));
        const auto mode = static_cast<Randomizer::AccessMode>(link->access);
        for (uint8_t game = 0; game < Randomizer::kGameCount; ++game) {
            if (!store.Find(file, game)) continue;
            const int chunk = file * 4 + game;
            const std::vector<bool> open = game == 3 ? Randomizer::WorldAccess(unlocks, game, mode)
                                                     : Randomizer::SlotAccess(unlocks, game, mode);
            uint64_t bits = 0;
            for (size_t i = 0; i < open.size() && i < 64; ++i) {
                if (open[i]) bits |= uint64_t{1} << i;
            }
            options.archipelagoSlots[static_cast<size_t>(chunk)] = bits;
            options.archipelagoAccessKnown = static_cast<uint16_t>(options.archipelagoAccessKnown | (1u << chunk));
        }
    }
}

} // namespace Games::SMAS
