#include "Games/SMAS/ArchipelagoItems.h"

#include <algorithm>
#include <array>

#include "Games/SMAS/Cartridge.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Items.h"

namespace Games::SMAS {

namespace {

// A power-up's place on the progressive ladder, in its game's numbering:
// SMB3's suits sit above raccoon.
int Rank(uint8_t game, uint8_t powerUp) {
    return game == 3 && powerUp >= 4 && powerUp <= 6 ? 4 : powerUp;
}

bool ApplyInGame(Cartridge& cart, uint8_t game, uint32_t item, uint8_t tier) {
    switch (game) {
        case 0: return cart.Smb1().ApplyArchipelagoItem(item, tier);
        case 1: return cart.Smbll().ApplyArchipelagoItem(item, tier);
        case 2: return cart.Smb2u().ApplyArchipelagoItem(item, tier);
        case 3: return cart.Smb3().ApplyArchipelagoItem(item, tier);
        default: return true;
    }
}

} // namespace

void ApplyArchipelagoItems(Cartridge& cart, Randomizer::Store& store, int file) {
    using Randomizer::ItemKind;
    const std::vector<uint32_t>& items = store.ArchipelagoItems(file);
    const int running = cart.ActiveGameX2() / 2 - 1; // -1: the shell
    std::array<uint8_t, Randomizer::kGameCount> tiers{};
    std::array<bool, Randomizer::kGameCount> waiting{}; // a game's earlier item is still pending
    for (size_t i = 0; i < items.size(); ++i) {
        const uint32_t item = items[i];
        const uint8_t game = Randomizer::ItemGame(item);
        const ItemKind kind = Randomizer::ItemKindOf(item);
        if (kind == ItemKind::ProgressivePowerUp && game < tiers.size()) {
            tiers[game] = static_cast<uint8_t>(std::min<int>(tiers[game] + 1, Randomizer::PowerUpTiers(game)));
        }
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
            case ItemKind::ProgressiveStarman:
            case ItemKind::ExtraHeart:
                store.SetArchipelagoItemApplied(file, i); // counted, nothing to do once
                continue;
            case ItemKind::ProgressivePowerUp:
                // Every character of its game, into their next level (§10.12);
                // a running game also grows the one playing, at a clean point.
                for (Randomizer::Character c : Randomizer::CharactersOf(game)) {
                    if (Rank(game, store.PowerUp(file, c)) < tiers[game]) store.SetPowerUp(file, c, tiers[game]);
                }
                if (running != game) {
                    store.SetArchipelagoItemApplied(file, i);
                    continue;
                }
                break;
            default:
                break;
        }
        if (running != game || waiting[game]) {
            waiting[game] = true;
            continue;
        }
        if (ApplyInGame(cart, game, item, tiers[game])) {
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
