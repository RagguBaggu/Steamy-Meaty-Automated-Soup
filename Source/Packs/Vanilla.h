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

// The level-ID index of level `shown` (0-based, as the game shows its levels:
// the pipe intros before x-2 are indices of their own, not levels) in
// `world`. Nothing past the world's last.
std::optional<uint8_t> SmbLevelIndexOfShown(const Soup::Bus& bus, Game game, uint8_t world, uint8_t shown);

// Area `areaByte` as LoadLevelHeader would load it in `world` (SMBLL's worlds
// A-D remap their ground areas: LoadWorldAToDOverworldLevelHack), its object
// stream read to the $FD and its sprite list to the $FF.
std::optional<SmbArea> SmbVanillaArea(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world);
// Where that area's object stream (its header first) is.
uint32_t SmbObjectStreamAddress(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world);

// Slot (world, level-ID index) as a level: its entry area and every area its
// areas' $xE sprite entries name, transitively.
std::optional<Level> SmbVanillaLevel(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex,
                                     const std::string& name);

// The area bytes slot (world, level-ID index) really reaches, its entry
// area first: only the $xE entries that apply in `world` are followed, as
// CODE_03C5D3 (SMBLL: CODE_0DC46A, world 9 taking them all and A-D matching
// with hard mode's +9) applies them -- a shared bonus room's exits to other
// worlds' levels are left out. Each is given as its area (bits 0-6): an
// entry's bit 7 is the sprite list's page flag, which $0750 carries along
// but LoadLevelHeader ignores. A shared room can still reach another level
// of the same world (1-1's bonus room, $C2, also exits into 1-2's $40).
std::vector<uint8_t> SmbAreasReached(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex);

// That slot as a level holding only those areas, each once, its entry area
// first (SmbVanillaLevel keeps every area any exit names): what the editor
// copies into a pack to edit (E5 step 2).
std::optional<Level> SmbVanillaLevelReached(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex,
                                            const std::string& name);

// A new level to start from (E5 step 2's template): the game's 1-1 emptied --
// its one area, keeping only its header, the scenery and terrain commands,
// the fixed objects (the flagpole among them) and the castle; no blocks,
// pipes, holes, staircase or sprite-list entries. Unbroken ground to the flag.
std::optional<Level> SmbTemplateLevel(const Soup::Bus& bus, Game game, const std::string& name);

// Pack::Slot's number for (world, level-ID index).
constexpr uint16_t SmbSlot(uint8_t world, uint8_t levelIndex) {
    return static_cast<uint16_t>((world << 4) | levelIndex);
}

// SMB3 -------------------------------------------------------------------

// A sprite list's length: one byte, three-byte entries, the $FF.
size_t Smb3SpriteListLength(const Soup::Bus& bus, uint32_t address);

// World `world`'s map (0-7 worlds 1-8, 8 the warp zone) as a pack map, read
// from the cartridge's per-world tables the way the map engine reads them
// (docs/EDITOR_PLAN.md, "E2: what a map is made of"): the layout to its $FF,
// the panel tables in their lookup order (their count is the gap between the
// Y and X tables), the nine map sprites, the start, the locks the world's
// four event indices name (0: none), the airship's three landing sets, the
// music, camera cap, bottom fill and the cleared cells a reload keeps. Its
// style is its own world's preset. The warp zone has no map sprites, start,
// locks, airship or kept clears; its bytes past the eight-world tables are
// the ones the game reads. Every panel's content is the cartridge's own panel
// there, so the map opens what the world opens.
std::optional<Map> Smb3VanillaMap(const Soup::Bus& bus, uint8_t world, const std::string& name);

// The campaign's worlds whose end is Peach's (SMB1's counting as 8, The
// Lost Levels' as 8 or D) and whose last level has no Peach-and-Toad sprite
// ($35) in any of its areas: the ending walks to her in a room built like
// 8-4's last one, so such a world's clear has no one to reach (the editors'
// leftover: a warning in the campaign editor). World indexes; SMB2: none.
std::vector<int> CampaignPeachWithoutCastle(const Soup::Bus& bus, const Pack& pack, const Campaign& campaign);

} // namespace Packs
