#pragma once

// SMB3's level loader (M3 Unit 1): SMB3_LoadLevelRoutine_Main ($209C00) and
// everything it reaches for tilesets 1-14 -- the tileset initialisers, the
// header (SMB3_LoadLevelDataAndHeader), the object stream's dispatch and
// every tileset's resizable and static object generators, in banks $20 and
// $23-$26 and $2A. It builds the level's layout at $7E2000 (Map16 tiles,
// 15 rows of $1B0 bytes per screen-pair) with its attribute plane at
// $7E4000, the item memory and the header's settings. It never waits for
// VBlank, so it is checked byte for byte against the cartridge's own code:
// `Smb3Probe --oracle-levels D` stages every level and sublevel and runs
// this class, and Tools/Smb3Probe/oracle_check.py runs $209C00 from the
// same state on the 65816 oracle.
//
// **Translation style: register level** (RegisterMachine.h). The ~480
// routines pass values in A, X, Y and the flags, switch register widths
// and fall and branch into each other, so each is a member named after its
// listing label and reads like the listing, line for line:
//  - a routine is entered by JSR/JSL/JMP/table (LevelLoaderRoutines.inc
//    lists them all); a label reached only by branches is a `goto` label
//    inside the routine whose body holds it. A fall-through or branch into
//    another routine is `Other(); return;` -- a tail call.
//  - RTS and RTL are `return`. `JSL SMB3_ExecutePtr_Long` + its `dl` table
//    is `switch (ExecutePtrLong(kTable)) { case i: Handler(); return; }`,
//    the handlers returning to the dispatcher's caller as they do on the
//    cartridge.
//  - Every data address comes from Tools/Smb3Index/labels.json (a label's
//    name is not its SMAS (USA) address); tables are read through the bus,
//    since the whole of banks $20-$2A is mapped.
//
// The routines are split across files by bank: LevelLoad.cpp (the entry,
// the header and the dispatchers, banks $20/$22), LevelLoadBank23.cpp,
// LevelLoadBank24.cpp, LevelLoadBank25.cpp, LevelLoadBank26.cpp and
// LevelLoadBank2A.cpp.

#include <cstdint>
#include <vector>

#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class LevelLoader : public RegisterMachine {
public:
    explicit LevelLoader(Soup::Bus& bus) : RegisterMachine(bus, "LevelLoader") {}

    // `JSL SMB3_LoadLevelRoutine_Main` as main code calls it: 8-bit A/X/Y,
    // D = 0, DB = $21, with the given A, X and Y.
    void Run(uint8_t entryA, uint8_t entryX, uint8_t entryY);
    // Debug: skip the Layer 2 background buffer (the oracle's --hook-bg
    // states, where the cartridge side skips it too).
    void SetSkipBgBuffer(bool skip) { skipBg_ = skip; }
    // Debug, not in the cartridge (docs/EDITOR_PLAN.md, E7): where each entry
    // of the object stream starts, as CODE_209AA5's loop finds [$2B] at its
    // top -- the last is the $FF that ends the stream. A 4- or 5-byte object
    // is one whose handler stepped the pointer itself, so this is the game's
    // own word on every object's size (Packs/Smb3Area.h's check).
    void SetDebugStreamLog(std::vector<uint32_t>* log) { streamLog_ = log; }

private:
#include "Games/SMB3/LevelLoaderRoutines.inc"

    // Added by hand (not in the generated list):
    // CODE_209809 ($209844) / CODE_20986D ($2098A8): the tileset
    // initialisers' layout fills (Game has its own copies for the map).
    void CODE_209809();
    void CODE_20986D();
    // SMB3_BufferBGTilemap_Main ($2A8DB6): the Layer 2 background buffer,
    // M3 Unit 2's BGTilemapBuffer (BGTilemap.h).
    void SMB3_BufferBGTilemap_Main();

    bool skipBg_ = false;
    std::vector<uint32_t>* streamLog_ = nullptr;
};

} // namespace Games::SMB3
