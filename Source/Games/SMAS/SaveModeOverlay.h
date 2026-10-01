#pragma once

#include <cstdint>
#include <vector>

#include "Games/SMAS/SaveData.h"

namespace Games::SMAS {

// Game select's save-mode text (docs/RANDOMIZER_PLAN.md §2.3), drawn
// straight into a rendered 256x224 frame (byte order R G B A) -- not the
// cartridge's: VRAM, CGRAM and OAM never see it, so the emulated screen
// stays exactly the cartridge's underneath.
//
// Game select has no alphabet in VRAM (its words are drawn as pictures),
// so the letters are SMB1's own status-bar font, from
// SMB1_GFX_FG_SMB1_GlobalTiles (`fontTiles`, 4bpp).
//
//  - The current mode, centred on the bottom eight lines ("RANDOMIZER MODE"),
//    below the cartridge titles and years.
//  - With `hints`: the L and R hints in the strip above the "SELECT GAME"
//    banner, "L=<previous mode>" flush left, "R=<next mode>" flush right.
//  - "MULTI" at the right of each open file window row in `multiRows` (bit
//    n: file n), a file whose seed was made for several games at once.
// `withCustom`: a pack is in use, so Custom is in the L/R cycle.
void DrawSaveModeOverlay(uint32_t* framebuffer, const std::vector<uint8_t>& fontTiles, SaveMode mode, bool hints,
                         uint8_t multiRows = 0, bool withCustom = false);

} // namespace Games::SMAS
