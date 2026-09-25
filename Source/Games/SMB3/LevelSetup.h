#pragma once

// The level entry's register-level leaves (M3 Unit 3): the routines the
// map-to-level path (Game, LevelEntry.cpp) calls that never wait for
// VBlank and pass values in registers and flags as much as in RAM:
//  - the circle iris, CODE_2AF9A9 (its setup) and CODE_2AFA63 (a step of
//    its HDMA window table);
//  - CODE_29BF84, which level the map panel under the player loads;
//  - CODE_2A82EA, the "loading" letters shown before a boss level's music
//    bank goes to the SPC (with SMB3_DrawLoadingLetters);
//  - the twelve Layer 3 setups CODE_22E134-CODE_22E64D, one per header
//    Layer 3 type;
//  - CODE_2AB48E, the Layer 2 background's first screen into VRAM;
//  - CODE_239344, the spade game's host;
//  - CODE_2A841C.
// Game calls them through Run(), and `Smb3Probe --oracle-setup` checks
// each against the cartridge's code on the 65816 oracle.
//
// Translated at register level, like LevelLoader (see LevelLoader.h for the
// style, RegisterMachine.h for the helpers). SMB3_ResetSpriteOAMRt and the
// decompressor are reached from here too; the class has its own
// register-level copies (Game has plain ones), checked by the same states.

#include <cstdint>

#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class LevelSetup : public RegisterMachine {
public:
    explicit LevelSetup(Soup::Bus& bus) : RegisterMachine(bus, "LevelSetup") {}

    // `JSL routine` as main code calls it: 8-bit A/X/Y, D = 0, DB = $21.
    // `address` is one of the entries above (SMAS (USA) address); returns
    // false for an address it does not know.
    bool Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY);

private:
#include "Games/SMB3/LevelSetupRoutines.inc"
};

} // namespace Games::SMB3
