// The Lost Levels as a host for guest enemies (Games/Guest/Guest.h): the code is
// shared with the other game of the pair, in Games/Guest/SmbHost.inc.

#include "Games/SMBLL/Game.h"

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {

namespace {

constexpr uint8_t kGuestHostGame = 1;
constexpr uint8_t kGuestStompBounce = 0xFA; // SetPlayerStompBounce's $FA

} // namespace

#include "Games/Guest/SmbHost.inc"

} // namespace Games::SMBLL
