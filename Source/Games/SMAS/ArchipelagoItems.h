#pragma once

#include "Games/SMAS/Boot.h"
#include "Randomizer/Record.h"

// Archipelago's items that act once (docs/AP1_PLAN.md §6, §10.9-12), for the
// running file: every received item not applied yet, after each frame.
//
//  - What only unlocks (a world, a level, a power-up tier, a Starman tier, an
//    extra heart) is counted from the list (Randomizer::UnlocksFrom), so it
//    is applied at once. A power-up tier is a cap and nothing more: it never
//    grows anyone (the user, 2026-09-30) -- the tier's pickups can be had.
//  - A 1-up, an SMB3 suit or inventory item (into the item box, never worn)
//    waits for its game to run and reach a clean point.
//
// Games apply out of each other's order; within a game, in the server's.
namespace Games::SMAS {

class Cartridge;

void ApplyArchipelagoItems(Cartridge& cart, Randomizer::Store& store, int file);

// Game select's side of the access (docs/AP1_PLAN.md §10.1): every file tied
// to a multiworld, each game of its run -- which slots its unlocks open
// (Boot::Options::archipelagoSlots, archipelagoAccessKnown).
void ArchipelagoAccessFor(const Randomizer::Store& store, Boot::Options& options);

} // namespace Games::SMAS
