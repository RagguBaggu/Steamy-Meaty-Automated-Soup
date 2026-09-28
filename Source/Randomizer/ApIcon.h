#pragma once

#include <cstdint>

#include "Randomizer/Checks.h"

// The icon an Archipelago item shows in the world when it is not this
// game's own (docs/RANDOMIZER_PLAN.md §9): the Archipelago logo, six circles
// in a ring, 24x24, every circle in its item's class colour (ItemClassColor;
// a neutral grey while the class is unknown), outlined in black.
// It is drawn as OBJ characters from a GuGFX guest bank
// (Soup::PPU::SetGuestBank), so no game's VRAM or CGRAM changes.
namespace Randomizer {

constexpr int kApIconSize = 24;
constexpr int kApIconCells = kApIconSize / 8; // 8x8 characters a side

// The 3x3 8x8 4bpp OBJ characters, top-left at character `tile` and the
// rest at tile + column + 16 * row (the OBJ layout), into a 64KB VRAM image
// whose OBJ name table starts at word `nameBaseWords`.
void WriteApIconTiles(uint8_t* vram, uint16_t nameBaseWords, uint8_t tile);

// Colours 1 (the fill) and 2 (the black outline) of OBJ palette `palette`
// (0-7) in a 256-byte image of CGRAM $80-$FF, for `itemClass`.
void WriteApIconColors(uint8_t* objColors, int palette, ItemClass itemClass);

} // namespace Randomizer
