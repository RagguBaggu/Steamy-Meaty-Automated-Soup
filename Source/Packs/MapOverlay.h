#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "Games/Common/LevelSource.h"
#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// A pack map laid into a world slot's tables (docs/EDITOR_PLAN.md §3, "the
// active-map overlay"; the tables are listed under "E2: what a map is made
// of"). The map engine reads a world's map through per-world pointers, and
// each kind of data is one contiguous block, so while one map is active it
// can use the room every world's data had. The overlay is the bytes those
// reads see for the slot: the slot's pointers moved to the map's data, its
// own bytes (start, music, camera cap, fill, kept clears) replaced, and its
// four lock records written. Two things another world's code reads by
// absolute address are never in the room: the warp zone's panel table (unless
// the slot is the warp zone's) and world 8's map-sprite data. Lock record 0
// stays too: it is what a lock number reads in a world with none.
namespace Packs {

// Where a panel's content is: its tileset nibble ($070A; in the warp zone,
// the world the pipe leads to) and its level and sprite pointers. False when
// it cannot be resolved; `error` says why.
using PanelResolver = std::function<bool(const PanelContent&, uint8_t& tileset, uint32_t& level, uint32_t& sprites,
                                         std::string& error)>;

// The cartridge's own panels: a Vanilla content's entry, read from its
// world's tables on `cartridge` (an unpatched bus with the assets mapped).
PanelResolver VanillaPanels(const Soup::Bus& cartridge);

// Where in each block's room the map goes: from the front, or packed against
// the back -- two places, neither the cartridge's own, which the overlay A/B
// uses to prove the engine follows the pointers.
enum class MapPlacement { Front, Back };

// `map` laid into slot `map.style.levelsWorld` (the warp zone's slot, 8, for
// a kFeatureWarpZone map). `cartridge` is read for the tables' current bytes
// (an unpatched bus). Null, with `error`, when something does not fit or a
// panel does not resolve.
std::optional<Games::Smb3MapOverlay> BuildMapOverlay(const Map& map, const Soup::Bus& cartridge,
                                                     const PanelResolver& resolve, MapPlacement placement,
                                                     std::string& error);

// The slot a map loads into.
uint8_t MapSlot(const Map& map);

} // namespace Packs
