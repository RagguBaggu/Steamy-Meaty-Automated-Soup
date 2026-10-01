#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Games/Common/Foreign.h"
#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// The packs a player has (docs/EDITOR_PLAN.md §4): one folder, Packs/ beside
// Save/, holding a folder per pack. The app lists it in the Packs tab, adds
// to it when a pack's folder is dropped on the window, and installs the one
// the player picked.
namespace Packs {

struct Listing {
    std::string folder;          // its folder's name under the library
    std::filesystem::path path;  // the folder
    std::optional<Pack> pack;    // nullopt when it does not load
    std::string error;           // why not
};

// Every folder in `root` with a pack.json, by folder name. A missing root is
// an empty library.
std::vector<Listing> ScanLibrary(const std::filesystem::path& root);

// A pack's folder copied into the library (drag-and-drop). It must hold a
// pack that loads; it goes in under its own folder name, replacing a pack of
// that name. The folder name it got, or nullopt with `error` set.
std::optional<std::string> ImportIntoLibrary(const std::filesystem::path& source, const std::filesystem::path& root,
                                             std::string& error);

// The name of the pack's save set (Custom mode, Games::SMAS::SaveData): its
// id, or its folder's name when it has none.
std::string SaveSetName(const Pack& pack, const std::filesystem::path& dir);

// Every free bank back to $FF, as the ROM image had it before any pack: what
// switching packs off (or to another) does before a new install.
void ClearExpansion(Soup::Bus& bus);

// How to start one of a pack's slots (Cartridge::StartTestLevel): its game
// and the start the game takes. SMB1/SMBLL slots are level-ID indices, and a
// start takes the level the game shows, which the intro pipe areas (area
// $29: 1-2's) do not count -- so the bus's level-ID table is read.
std::optional<Games::ForeignRequest> RequestForSlot(const Soup::Bus& bus, const Slot& slot);

// How to start one of a pack's levels by itself, by its index in
// Pack::levels (the pack-level content ID, ForeignStart::packLevel): in the
// first slot that plays it, else in its game's 1-1 -- the game's counters
// and world rules are that slot's, the level the pack's. Nullopt for an
// index out of range or an SMB2 level (E8).
std::optional<Games::ForeignRequest> RequestForLevel(const Soup::Bus& bus, const Pack& pack, int index);

// A slot as people say it: "1-2", "A-1", or an SMB3 panel ("panel $0204").
std::string SlotName(const Soup::Bus& bus, const Slot& slot);

} // namespace Packs
