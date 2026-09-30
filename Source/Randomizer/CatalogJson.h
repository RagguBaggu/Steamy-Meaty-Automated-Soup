#pragma once

#include <cstdint>
#include <string>

// The randomizer's catalogue as JSON (docs/RANDOMIZER_PLAN.md §7): what the
// APWorld reads, so the multiworld's generator and this port agree on what
// every level, enemy and check location is. Per game: the level catalogue
// (Randomizer::Levels, in Record::levelMap's slot order, with each level's
// clear location), every check location (Randomizer::Locations: ID, kind,
// place and sub-index -- or for a pickup the level it is in, in_level its
// level-clear location or in_world for an SMB3 world room, bonus and tile --
// name) and the enemy shuffle's classes by sprite ID (pool version 1's land
// and water, and version 2's kinds).
//
// The C++ tables are the source. Source/Randomizer/Catalog.json is this
// output, written by Tools/CatalogExport; Tools/RandomizerCheck fails when
// the file and the tables disagree. Bump kCatalogJsonFormat when the layout
// changes (not when entries are added).
namespace Randomizer {

inline constexpr int kCatalogJsonFormat = 4; // 3: the enemies' kinds; 4: the items

std::string CatalogJson();

} // namespace Randomizer
