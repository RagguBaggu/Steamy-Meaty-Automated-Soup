// SMB1 as a host for guest enemies (Games/Guest/Guest.h): the code is
// shared with the other game of the pair, in Games/Guest/SmbHost.inc.

#include "Games/SMB1/Game.h"

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {

namespace {

constexpr uint8_t kGuestHostGame = 0;
constexpr uint8_t kGuestStompBounce = 0xFB; // StompSprite's $FB

} // namespace

#include "Games/Guest/SmbHost.inc"

} // namespace Games::SMB1
