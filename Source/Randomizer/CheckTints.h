#pragma once

#include <cstdint>
#include <vector>

#include "Core/PPU.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Settings.h"

// Archipelago's item-class colours on the world's own check tiles
// (docs/RANDOMIZER_PLAN.md §9): each frame a game finds the coins, blocks,
// grass and chests on screen whose location is not checked yet, and tints
// their tilemap entries with Soup::PPU's BG tints (tint n = ItemClass n).
// Once a location is checked, or its tile changes (a coin taken, a block
// hit), the game stops finding it and it draws in its own colours again.
namespace Randomizer {

class CheckTints {
public:
    // A 16x16 metatile whose top-left 8x8 entry is at `bg`'s map tile
    // (col, row): its four entries, as the tilemap wraps.
    void AddMetatile(const Soup::PPU& ppu, int bg, int tileCol, int tileRow, ItemClass itemClass);
    // One 8x8 entry.
    void AddEntry(const Soup::PPU& ppu, int bg, int tileCol, int tileRow, ItemClass itemClass);
    bool Empty() const { return tints_.empty(); }
    // Latches the frame's tints in the PPU (the colours too) and starts
    // the next frame's set.
    void Commit(Soup::PPU& ppu);
    // The tint colours alone (tint n = ItemClass n's colour), for a game
    // tinting sprites on a frame with no BG tint (Soup::PPU::SetObjTints).
    static void SetColors(Soup::PPU& ppu);

private:
    std::vector<Soup::PPU::BgTint> tints_;
    bool committedAny_ = false;
};

// The scanned pickups of `game` in one area and variant, in scan order.
const std::vector<Pickup>& PickupsInArea(uint8_t game, uint8_t area, bool variant);

} // namespace Randomizer
