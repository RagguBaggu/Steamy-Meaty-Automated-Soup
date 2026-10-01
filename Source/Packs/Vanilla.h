#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// The cartridge's own levels as pack levels, read off a bus the assets are
// mapped onto: the editor's "start from a vanilla level" (docs/EDITOR_PLAN.md
// §6), and the packs the checks build to prove a pack plays exactly as the
// cartridge (Tools/PackCheck). Each read follows the loader it stands for.
namespace Packs {

// SMB1 / The Lost Levels ------------------------------------------------

// How many level-ID indices world `world` has (the level-ID table's run for
// it: 1-2's intro pipe is an index of its own), and how many worlds there are
// (SMB1 8; SMBLL 13: 1-8, 9, A-D).
int SmbWorlds(Game game);
int SmbLevelIndices(const Soup::Bus& bus, Game game, uint8_t world);
// World `world`'s first entry in the level-ID table (its relative pointer).
uint8_t SmbLevelIdStart(const Soup::Bus& bus, Game game, uint8_t world);

// The area byte slot (world, level-ID index) starts in (CODE_04C01F /
// CODE_0EC374).
uint8_t SmbEntryArea(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex);

// Area `areaByte` as LoadLevelHeader would load it in `world` (SMBLL's worlds
// A-D remap their ground areas: LoadWorldAToDOverworldLevelHack), its object
// stream read to the $FD and its sprite list to the $FF.
std::optional<SmbArea> SmbVanillaArea(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world);

// Slot (world, level-ID index) as a level: its entry area and every area its
// areas' $xE sprite entries name, transitively.
std::optional<Level> SmbVanillaLevel(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex,
                                     const std::string& name);

// Pack::Slot's number for (world, level-ID index).
constexpr uint16_t SmbSlot(uint8_t world, uint8_t levelIndex) {
    return static_cast<uint16_t>((world << 4) | levelIndex);
}

// SMB3 -------------------------------------------------------------------

// A sprite list's length: one byte, three-byte entries, the $FF.
size_t Smb3SpriteListLength(const Soup::Bus& bus, uint32_t address);

} // namespace Packs
