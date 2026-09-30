#pragma once

#include <cstdint>

namespace Games::SMB3 {

// Not in the cartridge (docs/AP1_PLAN.md §10.9): Archipelago's offer for a
// power-up in the map's box past what the file has unlocked. When the highest
// tier held would still raise the player, the box does not buzz: it marks the
// offer pending (LevelEngine::ProcessUsedReservePowerup_Main), the game's
// controllers read as released while it waits, and the app asks the player
// whether to use the item up for that tier. The answer is acted on by the
// map's own loop (Game::MapLoop_CODE_20843B): the slot is rewritten to the
// tier's own item (1 mushroom, 2 flower, 3 leaf) and the box's use routine
// runs on it.
struct BoxOffer {
    bool pending = false;
    uint8_t slot = 0; // the box's Y: kReserveSlots-relative, the player's half included
    uint8_t item = 0; // what is in it (1-6)
    uint8_t tier = 0; // the highest tier held (1 big, 2 fire, 3 raccoon)
};

} // namespace Games::SMB3
