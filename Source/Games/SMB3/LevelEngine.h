#pragma once

// The level engine, register level (M4 on): CODE_23BFA7, the player's
// frame -- the first frame's placement, the controls, the four physics
// modes (ground, water, the Kuribo's shoe, climbing), the tile collision,
// the power-ups and their transformations, the tail and the P-meter, the
// death, the pipes and doors -- and CODE_20E237, the player's drawing
// (CODE_22E000 picks the graphics, then the OAM).
//
// M5's sprites join the same class: the player and the sprites call into
// each other throughout (holding a shell, the throw blocks, the bank-$27
// helpers the sprites share), so they are one unit, not two.
//
// Translated at register level, like LevelLoader (see LevelLoader.h for the
// style, RegisterMachine.h for the helpers, including DiscardCallerReturn()
// for the routines that end `PLA / PLA / RTS`). Game calls it through Run()
// once a frame from the level loop; `Smb3Probe --oracle-player` checks it
// against the cartridge's code frame by frame along scripted trajectories.

#include <cstdint>

#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class LevelEngine : public RegisterMachine {
public:
    explicit LevelEngine(Soup::Bus& bus) : RegisterMachine(bus, "LevelEngine") {}

    // `JSL`/`JSR routine` as main code calls it: 8-bit A/X/Y, D = 0, DB =
    // $21. `address` is any routine in LevelEngineRoutines.inc (SMAS (USA)
    // address; CODE_23BFA7 is the level loop's); returns false for an
    // address it does not know.
    bool Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY);
    // The X Run() left: the spade intro's glitched JSR reads it.
    uint16_t RegX() const { return x; }
    // Game::Options::enhancedSave, for CODE_238BA7: a cleared level panel
    // can be entered again. Game sets it on the engines it runs; every
    // other LevelEngine keeps the cartridge's behaviour.
    bool enhancedSaveReentry = false;

private:
#include "Games/SMB3/LevelEngineRoutines.inc"
};

} // namespace Games::SMB3
