// Guest mode for SMB1: its enemies in another game's level
// (Games/Guest/Guest.h). The code is shared with the other game of the
// pair, in Games/Guest/SmbGuest.inc.

#include "Games/SMB1/Game.h"

#include <algorithm>
#include <vector>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {

namespace {

// DATA_039D70, as Level_State02_EnterLevel copies it (GameModes.cpp).
constexpr uint8_t kGuestInitialSpriteOAMIndexTable[33] = {
    0xD0, 0x00, 0x18, 0x30, 0x48, 0x60, 0x78, 0x90, 0xA8, 0xC0, 0xD8, 0xD8, 0xB0, 0xC0, 0x40, 0x44,
    0x48, 0x50, 0x54, 0x60, 0x68, 0x70, 0x78, 0x80, 0x88, 0x00, 0x08, 0x10, 0x18, 0x18, 0xFF, 0x23,
    0x58,
};

} // namespace

#include "Games/Guest/SmbGuest.inc"

} // namespace Games::SMB1
