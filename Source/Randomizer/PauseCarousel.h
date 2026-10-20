#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "Randomizer/Items.h"

// The pause item carousel's rules (docs/PAUSE_CAROUSEL_PLAN.md): in
// Archipelago mode, a level's pause menu shows the counted items
// (Randomizer/Inventory.h) of the playing character's own game, and using one
// takes one away and gives him its power-up. This is the part without a
// game: which kinds a game shows, whether a use is allowed, and the
// carousel's cursor and the uses waiting for the pause to close. The games
// apply a use (Games/Common/PauseItems.h); the app draws and drives it
// (UI/PauseCarousel.h).
namespace Randomizer {

// Who the carousel is for: the playing character, in his own game's terms.
struct PausePlayer {
    uint8_t game = 0;      // his own game: whose items he sees
    uint8_t character = 0; // his CharacterIndex in it
    uint8_t powerUp = 0;   // his game's number (SMB3's $BB: 0-6); SMB2: his health upgrades, 0-2
    bool star = false;     // his star power lasts
    bool guest = false;    // another game's character in this level (R6)
};

// The kinds `game`'s carousel can show, in its order: SMB1's and The Lost
// Levels' Super Mushroom, Fire Flower and Starman; SMB2's Mushroom and
// Starman; SMB3's power-ups (Super Mushroom, Fire Flower, Super Leaf, the
// three suits, Starman), never its map items.
std::span<const uint16_t> PauseKinds(uint8_t game);

enum class PauseVerdict : uint8_t {
    Use,    // it would raise him
    NoGain, // a weaker item, or what he already has (refused)
    Locked, // its unlock is not received yet (refused)
};
// A use of `kind` (one of PauseKinds(player.game)) by `player`, against his
// game's caps (ItemOptionsFor: the Progressive Power-Up tier, the suits, a
// Starman tier). The order is SMB3's PowerUpRules rank: small 0, big 1, fire
// 2, raccoon 3, any suit 4; a suit raises anyone but himself in it, and a
// Flower or Leaf may replace a suit (PauseUseWarns asks first: the user,
// 2026-10-19) -- a Mushroom, which only makes him big, may not. A Starman is
// refused while his star lasts, SMB2's Mushroom at four hearts.
PauseVerdict JudgePauseUse(uint16_t kind, const PausePlayer& player, const GameItemOptions& caps);
// The player as a use leaves him.
PausePlayer AfterPauseUse(uint16_t kind, PausePlayer player);
// What a kind makes him: his game's power-up number, or -1 (a Starman; SMB2's
// Mushroom, a heart).
int PauseUsePowerUp(uint16_t kind);
// Whether a use asks first (the user, 2026-10-19): one that takes an SMB3
// suit off `player` (as the uses waiting leave him) -- a Flower, a Leaf or
// another suit. Putting a suit on from anything else does not ask.
bool PauseUseWarns(uint16_t kind, const PausePlayer& player);
// A power-up's name in `game`'s terms ("Raccoon", "Fire", "small"), for the
// prompt; SMB2's is his hearts ("2 hearts").
const char* PausePowerUpName(uint8_t game, uint8_t powerUp);

class PauseCarousel {
public:
    struct Entry {
        uint16_t kind = 0;
        int count = 0; // the file's, less what waits
        PauseVerdict verdict = PauseVerdict::Use;
    };
    // A use chosen and waiting for the game's clean point: the game it was
    // chosen in (Cartridge::ActiveGameX2) and the kind.
    struct Waiting {
        uint8_t gameX2 = 0;
        uint16_t kind = 0;
    };

    // What the carousel shows for `player`: his game's kinds the file holds
    // (`count`, the inventory's), less the uses waiting, each judged against
    // him as those uses will leave him.
    std::vector<Entry> Entries(const PausePlayer& player, const std::function<int(uint16_t)>& count,
                               const GameItemOptions& caps) const;
    // The entry under the cursor (an index into `entries`), or -1 with none.
    // It stays on its kind while that kind is shown.
    int Cursor(const std::vector<Entry>& entries, uint8_t game) const;
    // L / R: the cursor one entry on, wrapping. False with fewer than two.
    bool Step(const std::vector<Entry>& entries, uint8_t game, int step);

    // `player` as the uses waiting will leave him.
    PausePlayer Projected(PausePlayer player) const;
    void Queue(uint8_t gameX2, uint16_t kind) { waiting_.push_back({gameX2, kind}); }
    const std::vector<Waiting>& Pending() const { return waiting_; }
    void PopFront() { waiting_.erase(waiting_.begin()); }
    void ClearPending() { waiting_.clear(); }

private:
    std::array<uint16_t, 4> cursorKind_{}; // per game: the kind the cursor is on
    std::array<int, 4> cursorIndex_{};     // and its place, for when that kind goes
    std::vector<Waiting> waiting_;
};

} // namespace Randomizer
