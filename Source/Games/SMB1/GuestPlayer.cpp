// SMB1 as the host of a guest player (Games/Guest/SmbPlayerHost.inc, R6).

#include "Games/SMB1/Game.h"

#include <algorithm>
#include <iterator>

#include "Core/Bus.h"
#include "Games/Guest/Player.h"
#include "Games/SMB1/Constants.h"
#include "Randomizer/Characters.h"

namespace Games::SMB1 {

namespace {
constexpr uint8_t kGuestHostGame = 0;
constexpr uint8_t kGuestCoinA = 0xE9;       // CODE_03E70D's two coins
constexpr uint8_t kGuestCoinB = 0xEA;
constexpr uint8_t kGuestVineTile = 0x2A;    // the vine sprite's column (CODE_03E526's $2A)
constexpr bool kGuestVineInWater = true;
// As a guest player's game (SmbPlayerGuest.inc): the band's metatiles.
constexpr uint8_t kGuestSolidTile = 0xFC;   // the used block: solid, at its class's bump limit (never bumped)
constexpr uint8_t kGuestBlockTile = 0xC0;   // a ? block: below the bump limit
constexpr uint8_t kGuestHiddenTile = 0x62;  // an invisible block (IsClimbableTile)
constexpr uint8_t kGuestStompBounce = 0xFB; // StompSprite's bounce (CODE_03E02F, USA arm)
} // namespace

#include "Games/Guest/SmbPlayerHost.inc"
#include "Games/Guest/SmbPlayerGuest.inc"

} // namespace Games::SMB1
