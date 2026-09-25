#pragma once

// SMB3's Layer 2 background buffer (M3 Unit 2): SMB3_BufferBGTilemap_Main
// ($2A8DB6) and everything it reaches, all in bank $2A. The level loader
// calls it once the objects are in (SMB3_LoadLevelDataAndHeader, when the
// header's Layer 2 background is nonzero): it picks the background's data
// (DATA_2A8D47), its palette and $034F, and one of the $26 background
// builders (DATA_2A8E08) writes the background's tilemap into WRAM.
//
// Translated at register level, like LevelLoader (see LevelLoader.h for
// the rules of the style; RegisterMachine.h for the helpers), and checked
// the same way: `Smb3Probe --oracle-bg D --from LEVELSWEEP` stages each
// level's state as the cartridge's own loader left it just before this
// call (the level sweep's cached cartridge results), runs this class, and
// Tools/Smb3Probe/oracle_check.py runs $2A8DB6 from the same state.

#include <cstdint>

#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class BGTilemapBuffer : public RegisterMachine {
public:
    explicit BGTilemapBuffer(Soup::Bus& bus) : RegisterMachine(bus, "BGTilemapBuffer") {}

    // `JSL SMB3_BufferBGTilemap_Main` as the loader calls it: 8-bit A/X/Y,
    // D = 0, DB = $21, A = the header's Layer 2 background.
    void Run(uint8_t entryA, uint8_t entryX, uint8_t entryY);

private:
#include "Games/SMB3/BGTilemapRoutines.inc"
};

} // namespace Games::SMB3
