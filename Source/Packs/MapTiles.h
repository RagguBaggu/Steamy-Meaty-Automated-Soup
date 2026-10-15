#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// The SMB3 map's animated tiles (SMB3_OverworldTileAnimations, $29BD35), and
// which of a pack map's tiles they would garble.
//
// The map's characters 0-127 (VRAM words $2000-$27FF) cycle through four
// frames, each $1000 bytes uploaded in eight $200-byte pieces: the normal
// look's from $31A000 (the map load's own bytes) and bank $37, the sky look's
// (world 5) from bank $39. World 8's last screen stops the cycle. The
// cartridge keeps some tiles in that range only where they never move: World
// 8's last screen draws characters $50-$7F from frame 0 alone, and the sky's
// clouds ($48-$4F) are still in the sky's frames but are something else in
// the normal look's frames 1-3. A pack map can place them anywhere, so a
// pack map keeps those characters still (Smb3MapOverlay::stillChars: the
// game copies frame 0 back after each upload). A tile the map's look cannot
// draw at all (most of the sky's, under the normal look) is reported.
namespace Packs {

// The ROM address of animation frame `frame` (0-3) of a look's $1000 bytes
// (DATA_21E90D/915/91D).
uint32_t MapFrameSource(const Soup::Bus& rom, bool sky, int frame);
inline constexpr int kMapAnimatedChars = 128;

// How `map` shows its tiles.
struct MapTileReport {
    std::array<uint8_t, kMapAnimatedChars / 8> stillChars{}; // a bit per character kept at frame 0
    std::vector<uint16_t> still;   // metatiles drawn right only because their characters are kept still
    std::vector<uint16_t> stopped; // metatiles that would animate, stopped by sharing a still character
    std::vector<uint16_t> wrong;   // metatiles the map's look cannot draw as the cartridge does anywhere
    bool Still(int c) const { return c >= 0 && c < kMapAnimatedChars && ((stillChars[static_cast<size_t>(c) >> 3] >> (c & 7)) & 1) != 0; }
};

// `cartridge`: an unpatched bus with the assets mapped (the cartridge's maps
// are read for where each tile appears). Metatiles are Map16 numbers, Dark
// Land's 0-2 on screen 0 being $100-$102 as the map draws them.
MapTileReport ClassifyMapTiles(const Map& map, const Soup::Bus& cartridge);

// Whether a pack map's screen runs the animation (Dark Land's look stops it
// on screen 3, as world 8's last screen).
bool MapScreenAnimates(const Map& map, int screen);

} // namespace Packs
