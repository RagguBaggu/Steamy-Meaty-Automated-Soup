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

// The same sprite as a game would draw it: four 8x8 4bpp tiles (top left,
// top right, bottom left, bottom right, mirrored already where the game
// mirrors one) and its 16 BGR555 colours -- for a guest bank (the counted
// item box's other games' icons). False as ItemSprite.
bool ItemSpriteTiles(const Soup::Bus& bus, uint32_t item, std::array<std::array<uint8_t, 32>, 4>& tiles,
                     std::array<uint16_t, 16>& colors);

} // namespace Randomizer
