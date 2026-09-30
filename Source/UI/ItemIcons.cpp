// The received-item notices' sprites (UI/ItemIcons.h).

#include "UI/ItemIcons.h"

#include <array>
#include <unordered_map>

#include "Randomizer/ItemSprites.h"
#include "UI/UIContext.h"

namespace UI {

uint64_t ItemIconTexture(UIContext& ctx, uint32_t item) {
    // One texture per sprite (items that share a sprite share its texture).
    // A failure is not kept: it is cheap to try again, and the assets may
    // not be loaded yet.
    static std::unordered_map<uint32_t, uint64_t> made;
    const uint32_t key = Randomizer::ItemSpriteKey(item);
    if (const auto it = made.find(key); it != made.end()) return it->second;
    if (ctx.bus == nullptr || !ctx.makeTexture) return 0;
    std::array<uint32_t, Randomizer::kItemSpriteSize * Randomizer::kItemSpriteSize> rgba{};
    if (!Randomizer::ItemSprite(*ctx.bus, item, rgba)) return 0;
    const uint64_t texture = ctx.makeTexture(rgba.data(), Randomizer::kItemSpriteSize, Randomizer::kItemSpriteSize);
    if (texture != 0) made.emplace(key, texture);
    return texture;
}

} // namespace UI
