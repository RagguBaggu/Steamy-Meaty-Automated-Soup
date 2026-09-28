#pragma once

#include <optional>

#include "Games/Common/Foreign.h"
#include "Randomizer/Catalog.h"

// A host's level-map entry naming another game's level, as the request that
// plays it (Games/Common/Foreign.h). nullopt for the host's own levels and
// for anything the catalogue does not have.
namespace Games {

inline std::optional<ForeignRequest> ForeignRequestFor(uint16_t entry, uint8_t lives, uint16_t slot) {
    if (!Randomizer::IsForeignContent(entry)) {
        return std::nullopt;
    }
    const uint8_t game = Randomizer::ForeignContentGame(entry);
    const auto levels = Randomizer::Levels(game);
    const uint16_t index = Randomizer::ForeignContentIndex(entry);
    if (game > 3 || index >= levels.size()) {
        return std::nullopt;
    }
    ForeignRequest request;
    request.gameX2 = static_cast<uint8_t>((game + 1) * 2);
    request.slot = slot;
    request.start.world = levels[index].world;
    request.start.level = levels[index].level;
    request.start.id = levels[index].id;
    request.start.lives = lives;
    return request;
}

} // namespace Games
