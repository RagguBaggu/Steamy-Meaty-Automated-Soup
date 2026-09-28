#pragma once

#include <cstdint>

// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): a game plays
// one of its own levels for another game's run -- the host's slot -- and
// hands back how it ended. Games::SMAS::Cartridge runs it as a detour: the
// host is frozen, this game (the guest) starts straight in the level from a
// fresh module, and its first result ends the detour.
namespace Games {

enum class ForeignResult : uint8_t {
    None = 0,
    Cleared,     // the level's goal, or any other exit out of it (a warp zone)
    ClearedBoss, // a world's last level: the axe, a boss beaten
    Died,        // before the game takes the life: lives are the host's
    Quit,        // the player left the game (the X/Y quit, the pause menu's END)
};

// Where the guest starts: the level in the game's own terms, as its
// Randomizer::Levels catalogue names it (0-based world and level).
struct ForeignStart {
    uint8_t world = 0;
    uint8_t level = 0;
    uint8_t lives = 4; // shown on the level's preview; a death ends the detour before it counts
    uint16_t id = 0;   // SMB3: the level's map panel (Randomizer::LevelEntry::id)
};

// A host's ask (R4 unit 4): its slot about to be played holds `gameX2`'s
// level (Cartridge's $7FFF00 numbering), which Cartridge plays as a detour;
// the result comes back through the host's SetForeignResult.
struct ForeignRequest {
    uint8_t gameX2 = 0;
    ForeignStart start;
};

} // namespace Games
