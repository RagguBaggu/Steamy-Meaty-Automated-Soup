#pragma once

#include "Randomizer/Record.h"

// Archipelago's items that act once (docs/AP1_PLAN.md §6, §10.9-12), for the
// running file: every received item not applied yet, after each frame.
//
//  - What only unlocks (a world, a level, a Starman tier, an extra heart) is
//    counted from the list (Randomizer::UnlocksFrom), so it is applied at once.
//  - A power-up tier is granted: in its game's own characters' profiles when
//    that game is not running (they carry it into its next level), or by the
//    running game at a clean point (its ApplyArchipelagoItem).
//  - A 1-up, an SMB3 suit or inventory item waits for its game to run and
//    reach a clean point.
//
// Games apply out of each other's order; within a game, in the server's.
namespace Games::SMAS {

class Cartridge;

void ApplyArchipelagoItems(Cartridge& cart, Randomizer::Store& store, int file);

} // namespace Games::SMAS
