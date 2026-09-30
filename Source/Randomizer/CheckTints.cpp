#include "Randomizer/CheckTints.h"

#include <map>

namespace Randomizer {

void CheckTints::AddMetatile(const Soup::PPU& ppu, int bg, int tileCol, int tileRow, ItemClass itemClass) {
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
            AddEntry(ppu, bg, tileCol + dx, tileRow + dy, itemClass);
        }
    }
}

void CheckTints::AddEntry(const Soup::PPU& ppu, int bg, int tileCol, int tileRow, ItemClass itemClass) {
    if (itemClass == ItemClass::None) {
        return;
    }
    tints_.push_back({ppu.BgTilemapWordAddress(bg, tileCol, tileRow), static_cast<uint8_t>(itemClass)});
}

void CheckTints::Commit(Soup::PPU& ppu) {
    if (tints_.empty()) {
        // Nothing this frame: clear only what an earlier frame set, so a
        // game with no tints never touches the PPU.
        if (committedAny_) {
            ppu.ClearBgTints();
            committedAny_ = false;
        }
        return;
    }
    SetColors(ppu);
    ppu.SetBgTints(tints_);
    tints_.clear();
    committedAny_ = true;
}

void CheckTints::SetColors(Soup::PPU& ppu) {
    for (int c = 1; c < kItemClassCount; ++c) {
        ppu.SetBgTintColor(c, ItemClassColor(static_cast<ItemClass>(c)));
    }
}

const std::vector<Pickup>& PickupsInArea(uint8_t game, uint8_t area, bool variant) {
    static const std::map<uint32_t, std::vector<Pickup>> index = [] {
        std::map<uint32_t, std::vector<Pickup>> m;
        for (uint8_t g = 0; g < kGameCount; ++g) {
            for (const Pickup& p : Pickups(g)) {
                if (!IsPickupKind(p.kind)) continue; // a Mushroom is a sprite, not a tile
                m[(static_cast<uint32_t>(g) << 16) | (static_cast<uint32_t>(p.area) << 1) | (p.variant ? 1u : 0u)]
                    .push_back(p);
            }
        }
        return m;
    }();
    static const std::vector<Pickup> none;
    const auto it = index.find((static_cast<uint32_t>(game) << 16) | (static_cast<uint32_t>(area) << 1) | (variant ? 1u : 0u));
    return it == index.end() ? none : it->second;
}

} // namespace Randomizer
