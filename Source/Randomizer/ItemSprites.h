#pragma once

// Archipelago's items drawn with their own games' sprites, for the
// received-item notices (UI/ItemToasts.h). Nothing here holds a pixel of
// Nintendo's: each sprite is decoded from the player's imported ROM on the
// bus -- the tiles, as the game's own drawing tables pick them, and the
// palette the game gives them -- so it looks as it does in the game.

#include <array>
#include <cstdint>

namespace Soup {
class Bus;
}

namespace Randomizer {

inline constexpr int kItemSpriteSize = 16;

// Which sprite an item is drawn with: items that share one share a key.
uint32_t ItemSpriteKey(uint32_t item);

// The item's sprite, 16x16, byte order R G B A (transparent 0). False when it
// has none or its data is not on the bus (the assets not loaded).
bool ItemSprite(const Soup::Bus& bus, uint32_t item, std::array<uint32_t, kItemSpriteSize * kItemSpriteSize>& rgba);

} // namespace Randomizer
