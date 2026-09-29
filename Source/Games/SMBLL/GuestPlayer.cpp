// The Lost Levels as the host of a guest player
// (Games/Guest/SmbPlayerHost.inc, R6).

#include "Games/SMBLL/Game.h"

#include <algorithm>
#include <iterator>

#include "Core/Bus.h"
#include "Games/Guest/Player.h"
#include "Games/SMBLL/Constants.h"
#include "Randomizer/Characters.h"

namespace Games::SMBLL {

namespace {
constexpr uint8_t kGuestHostGame = 1;
constexpr uint8_t kGuestCoinA = 0xEA;       // CODE_0DE66C's two coins
constexpr uint8_t kGuestCoinB = 0xEB;
constexpr uint8_t kGuestVineTile = 0x2F;    // CODE_0DE4E0's vine
constexpr bool kGuestVineInWater = false;   // $2F is the water's surface there (IsPassthroughTile)
// As a guest player's game (SmbPlayerGuest.inc): the band's metatiles.
constexpr uint8_t kGuestSolidTile = 0xFD;   // the used block: solid, at its class's bump limit (never bumped)
constexpr uint8_t kGuestBlockTile = 0xC0;   // a ? block: below the bump limit
constexpr uint8_t kGuestHiddenTile = 0x5C;  // an invisible block (IsClimbableTile's $5C-$61)
constexpr uint8_t kGuestStompBounce = 0xFA; // StompSprite's bounce
} // namespace

#include "Games/Guest/SmbPlayerHost.inc"
#include "Games/Guest/SmbPlayerGuest.inc"

} // namespace Games::SMBLL
