// The received-item notices' sprites (UI/ItemToasts.h): each item's own game
// sprite (Randomizer/ItemSprites.h, read from the imported ROM on the bus),
// as a texture made once and kept.

#pragma once

#include <cstdint>

namespace UI {

struct UIContext;

// The item's 16x16 sprite as an ImTextureID; 0 when it has none (or before
// the assets are loaded).
uint64_t ItemIconTexture(UIContext& ctx, uint32_t item);

} // namespace UI
