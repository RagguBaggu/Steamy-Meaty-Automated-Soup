#pragma once

#include <cstdint>
#include <vector>

#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"

// The rules of the seed panel (docs/RANDOMIZER_PLAN.md §9, "the seed panel"):
// what a file slot can hold, what making a seed there does to what is
// already there, and what erasing a file takes with it. UI/SaveModes applies
// them to the save data and the shell; they are kept here, free of both, so
// Tools/RandomizerCheck can pin them.
//
// A slot holds at most one multi-game seed (two or more games generated
// together, one run record each) and, for each game outside it, a
// single-game seed of its own (a run of one, or a record from before runs).
namespace Randomizer {

// What making a seed for `games` on `file` would do.
struct SlotPlan {
    bool multiExists = false; // refused: a multi-game seed where there is one already
    uint8_t overwrites = 0;   // `games` whose file on the slot has a seed or has been played
    uint8_t alsoErases = 0;   // other games that go with them: the rest of a multi-game seed
};
// `played`: the games (bit n) whose file on the slot is not NEW.
SlotPlan PlanSeed(const Store& store, int file, uint8_t games, bool multi, uint8_t played);

// The games whose seeds and files go when `game`'s file on `file` is
// erased: every game of the multi-game seed it belongs to, or itself alone.
uint8_t ErasedWith(const Store& store, int file, int game);

// The run blob (settings version 3) for `games` with one set of options,
// fitted to each game: what it cannot do is off, levels from other games
// only in a multi-game seed, The Lost Levels' worlds only for it, no water
// switch for SMB2 (it has no swimming enemies), and `brickBounce` (bit n:
// game n has NES brick bounce on) as the logic-relevant Enhancement it is
// (plan §2.4).
// `chestShare` (0-3, Settings.h ChestShare): SMB3's Toad house chests holding
// other games' items, in a multi-game seed with SMB3 and another game.
// `countedBox`: SMB3's counted item box toggle as it stands, fixed into the
// seed (Settings.h kCountedBoxBit) -- except in a multi-game seed with SMB3
// and another game, which always has the box and so needs no bit.
std::vector<uint8_t> SeedSettings(uint8_t games, bool multi, const GameSettings& options, uint8_t brickBounce,
                                  uint8_t chestShare = 0, bool countedBox = false);

} // namespace Randomizer
