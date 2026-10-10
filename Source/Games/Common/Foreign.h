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

// Who plays the guest's level and what he carries (R4 unit 6, plan §6): one
// of the guest game's own characters (0 Mario, 1 Luigi, 2 Toad, 3 Peach --
// Randomizer::CharacterIndex, whatever the game's own numbering) and his
// power-up in the game's own numbering (Randomizer::Record::profiles: SMB1
// and SMBLL $0756, SMB3 $0747; SMB2U has none it keeps between levels).
struct ForeignPlayer {
    uint8_t character = 0;
    uint8_t powerUp = 0;
    // Another game's character playing the level as a guest player (a
    // Randomizer::Character, R6.4), over `character`; -1: none.
    int8_t guest = -1;
};

// Where the guest starts: the level in the game's own terms, as its
// Randomizer::Levels catalogue names it (0-based world and level).
struct ForeignStart {
    uint8_t world = 0;
    uint8_t level = 0;
    uint8_t lives = 4; // shown on the level's preview; a death ends the detour before it counts
    uint16_t id = 0;   // SMB3: the level's map panel (Randomizer::LevelEntry::id)
    // SMB3: the map sprite entered there ($1E, Overworld_OWSprIDBeingEntered):
    // 0 plays the panel itself; $02 boards the world's airship (CODE_29C0E9's
    // table), which the airship's map position -- its king's castle, whose
    // panel is the throne room -- does not.
    uint8_t mapSprite = 0;
    ForeignPlayer player;
    // Star power from the level's first frame of play: the host's own level
    // would have started with it (SMB3's Starman, used from the map's
    // inventory: Overworld_UsedReserveStarFlag).
    bool star = false;
    // A content pack's level played in this start's slot, whatever the slot
    // holds (docs/EDITOR_PLAN.md §2): its index in the installed pack's
    // levels (Packs::Pack::levels), handed to the game's level sources for
    // as long as the start lasts. -1: the slot's own level.
    int16_t packLevel = -1;
    // Not in the cartridge: the editor's "Play from here" (docs/EDITOR_PLAN.md
    // §4), a level pixel (startX, startY) in the area the level starts in.
    //  - SMB1/SMBLL take its screen, startX >> 8, as the level's starting
    //    screen ($075B, where the game itself restarts a level after a death
    //    past its checkpoint), so the game builds its own columns and places
    //    the player as that restart does. startY is not used.
    //  - SMB3 puts the player at (startX, startY) with the camera $80 left of
    //    him, as a pipe exit places both, before the first screen is drawn; a
    //    vertical level starts as it always does.
    //  - SMB3: in a pack level's area `startArea` (its index, Level::smb3Areas;
    //    0: the one it starts in).
    //  - SMB2: in sublevel `startArea`, on page startX >> 8 (the editor
    //    counts a vertical sublevel's pages there too), the player placed as
    //    a level's own start places him (entrance 0: dropped at X $78 to the
    //    first empty cell above the ground).
    bool startHere = false;
    uint16_t startX = 0;
    uint16_t startY = 0;
    uint8_t startArea = 0;
};

// A host's ask (R4 unit 4): its slot about to be played holds `gameX2`'s
// level (Cartridge's $7FFF00 numbering), which Cartridge plays as a detour;
// the result comes back through the host's SetForeignResult. `slot` is the
// host's (Randomizer::Levels index), for who plays it.
struct ForeignRequest {
    uint8_t gameX2 = 0;
    uint16_t slot = 0;
    ForeignStart start;
};

// The run is saved as another game's level begins (the user's call,
// 2026-10-02): the host runs its own save routine -- what its pause menu's
// SAVE runs -- just before it hands the level to Cartridge, which snapshots
// it. The save on disk is then the run's all the while the guest plays, and
// a save made inside the guest (its own game's file, not the run) is dropped
// with the guest's machine (Cartridge::PersistentSram). No game saves at
// that point itself, so the direct-page scratch the routine leaves
// ($7E0000-$7E000F) is put back.
template <class Bus, class Save>
void SaveBeforeForeignLevel(Bus& bus, Save&& save) {
    uint8_t scratch[0x10];
    for (uint32_t i = 0; i < 0x10; ++i) scratch[i] = bus.Read8(0x7E0000 + i);
    save();
    for (uint32_t i = 0; i < 0x10; ++i) bus.Write8(0x7E0000 + i, scratch[i]);
}

} // namespace Games
