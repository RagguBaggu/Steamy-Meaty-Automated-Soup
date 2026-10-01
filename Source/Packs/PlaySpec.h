#pragma once

#include <optional>
#include <string>

#include "Games/Common/Foreign.h"

// "Play this level" as text (docs/EDITOR_PLAN.md §4: the app's --play, the
// editor's test start): a game and a level of the randomizer's catalogue
// (Randomizer::Levels), turned into the request Cartridge::StartTestLevel
// takes.
//
//   smb1:1-2     a world and a level as the game shows them (1-based)
//   smbll:A-1    The Lost Levels' worlds 9 and A-D as letters or 9-13
//   smb2:4-3
//   smb3:1-1     SMB3 by catalogue world and level ...
//   smb3:#0204   ... or by map panel (world << 12 | row << 8 | column, hex);
//                an airship (worlds 1-7) is boarded through its map sprite
//
// Also accepted for the game: 1-4, or smb2u.
//
// The app's --play also takes `level:<name>`, one of the pack in use's levels
// by name (Packs::RequestForLevel). That needs the installed pack, so the app
// resolves it, not ParsePlaySpec.
namespace Packs {

std::optional<Games::ForeignRequest> ParsePlaySpec(const std::string& spec, std::string& error);

} // namespace Packs
