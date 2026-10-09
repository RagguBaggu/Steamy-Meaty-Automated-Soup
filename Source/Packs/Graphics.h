#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Packs/Pack.h"

// What a pack's reskin (docs/EDITOR_PLAN.md, E6) may patch in a game: the
// background graphics the game DMAs from ROM, its palette pool and its
// Map16 tables -- all data the game reads through the bus, never code. Each
// is a manifest blob (Assets/AssetManifest), or a measured part of one.
//  - SMB1 / The Lost Levels: their background, foreground, animated and
//    Layer 3 tiles (not the player's, the sprites' or the ending's), their
//    palette pool and back-area colours, and their Map16 table. The two
//    games share most background blobs; each may patch any it loads.
//  - SMB3: its graphics banks (raw 4bpp, background and sprite tiles
//    together), its palettes (bank $3C) and the Map16 tables of tilesets
//    1-14, each up to the label after it (code follows).
namespace Packs {

enum class GfxKind : uint8_t { Tiles4bpp, Tiles2bpp, Palette, Map16 };

struct GfxRegion {
    std::string name; // the manifest blob's, or the table's label
    uint32_t address = 0;
    uint32_t size = 0;
    GfxKind kind = GfxKind::Tiles4bpp;
};

// Every region of `game` (SMB2 has none before E8).
const std::vector<GfxRegion>& GfxRegions(Game game);
// The region holding all of [address, address + size), or null.
const GfxRegion* GfxRegionOf(Game game, uint32_t address, size_t size);

} // namespace Packs
