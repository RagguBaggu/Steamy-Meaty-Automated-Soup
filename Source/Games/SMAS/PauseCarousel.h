#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "Randomizer/PauseCarousel.h"

namespace Randomizer {
class Store;
}

// Not in the cartridge: the pause item carousel's frame (docs/
// PAUSE_CAROUSEL_PLAN.md), between the cartridge and the file's inventory --
// run by the app once a game frame (UI/PauseCarousel.h, which draws it and
// asks the suit prompt) and by the checks the same way.
namespace Games::SMAS {

class Cartridge;

struct PauseCarouselView {
    std::optional<Randomizer::PausePlayer> player; // set while a level's pause menu takes input
    std::vector<Randomizer::PauseCarousel::Entry> entries;
    int cursor = -1;
    uint16_t ask = 0; // a use chosen that asks first (an SMB3 suit): UsePauseItem once answered
};

// One game frame: the uses waiting, each applied at the running game's clean
// point and only then taken out of `file`'s inventory (dropped, costing
// nothing, once the game they were chosen in is left); then, with the pause
// menu open, the buttons pressed this frame -- L / R the cursor, A a use (a
// refused one buzzes; one that warns -- a suit taken off -- with
// `askSuits`, is handed back as `ask` instead). The caps are the file's Archipelago items'.
PauseCarouselView ServicePauseCarousel(Cartridge& cart, Randomizer::Store& store, int file,
                                       Randomizer::PauseCarousel& carousel, uint16_t pressed, bool askSuits);
// A use the player chose (or confirmed): waiting, with its sound.
void UsePauseItem(Cartridge& cart, Randomizer::PauseCarousel& carousel, uint16_t kind);

} // namespace Games::SMAS
