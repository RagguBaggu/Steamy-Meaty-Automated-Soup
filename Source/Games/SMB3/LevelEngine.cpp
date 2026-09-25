// The level engine's entry (M4; see LevelEngine.h). The routines are in
// LevelEngineBank20/20b/23/23b/27.cpp, one file per region of the listing.

#include "Games/SMB3/LevelEngine.h"

namespace Games::SMB3 {

bool LevelEngine::Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY) {
    mflag = xflag = true;
    a = entryA;
    x = entryX;
    y = entryY;
    db = 0x21;
    unwind_ = false;
    switch (address) {
#include "Games/SMB3/LevelEngineDispatch.inc"
        default: return false;
    }
}

} // namespace Games::SMB3
