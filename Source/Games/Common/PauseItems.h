#pragma once

#include <cstdint>

#include "Randomizer/PauseCarousel.h"

// Not in the cartridges: the pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md,
// Randomizer/PauseCarousel.h). Each game says when its level's pause menu is
// taking input and who its own player is, applies a use at its first clean
// frame after the pause -- to its own player, or to a guest player through
// his engine -- and plays the carousel's sounds on its own ports (SMAS numbers
// them the same in every game). Cartridge::PauseCarouselPlayer and
// Cartridge::ApplyPauseItem pick the running game.
namespace Games {

enum class PauseSound : uint8_t {
    Move,   // the cursor moved: the menus' own click (Sound0063_Coin)
    Use,    // a use chosen (Sound0060_GetPowerup)
    Refuse, // one refused (Sound0063_Wrong)
};

inline constexpr uint8_t kPauseSoundCoin = 0x01;        // Sound0063_Coin, on $2143
inline constexpr uint8_t kPauseSoundGetPowerup = 0x0A;  // Sound0060_GetPowerup, on $2140
inline constexpr uint8_t kPauseSoundWrong = 0x2A;       // Sound0063_Wrong, on $2143

} // namespace Games
