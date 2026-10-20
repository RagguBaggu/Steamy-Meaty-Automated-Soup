#include "Randomizer/PauseCarousel.h"

#include <algorithm>

#include "Randomizer/Inventory.h"

namespace Randomizer {

namespace {

constexpr uint16_t kSmb1Kinds[] = {InventoryKind(0, kInventoryMushroom), InventoryKind(0, kInventoryFireFlower),
                                   InventoryKind(0, kInventoryStarman)};
constexpr uint16_t kSmbllKinds[] = {InventoryKind(1, kInventoryMushroom), InventoryKind(1, kInventoryFireFlower),
                                    InventoryKind(1, kInventoryStarman)};
constexpr uint16_t kSmb2Kinds[] = {InventoryKind(2, kInventoryMushroom), InventoryKind(2, kInventoryStarman)};
// SMB3's box numbers: 1 Super Mushroom, 2 Fire Flower, 3 Super Leaf, 4 Frog,
// 5 Tanooki, 6 Hammer, 9 Starman -- each power-up's own $BB but the Starman.
constexpr uint16_t kSmb3Kinds[] = {InventoryKind(3, 0x01), InventoryKind(3, 0x02), InventoryKind(3, 0x03),
                                   InventoryKind(3, 0x04), InventoryKind(3, 0x05), InventoryKind(3, 0x06),
                                   InventoryKind(3, kInventoryStarman)};

int Rank(int powerUp) { return powerUp >= 4 && powerUp <= 6 ? 4 : powerUp; }

} // namespace

std::span<const uint16_t> PauseKinds(uint8_t game) {
    switch (game) {
        case 0: return kSmb1Kinds;
        case 1: return kSmbllKinds;
        case 2: return kSmb2Kinds;
        case 3: return kSmb3Kinds;
        default: return {};
    }
}

int PauseUsePowerUp(uint16_t kind) {
    const uint8_t game = InventoryKindGame(kind), item = InventoryKindItem(kind);
    if (item == kInventoryStarman || game == 2) return -1;
    return item; // SMB1/The Lost Levels: $0756's 1 big, 2 fire; SMB3: $BB's own
}

PauseVerdict JudgePauseUse(uint16_t kind, const PausePlayer& player, const GameItemOptions& caps) {
    const uint8_t item = InventoryKindItem(kind);
    if (item == kInventoryStarman) {
        if (player.star) return PauseVerdict::NoGain;
        return caps.starTime == 0 ? PauseVerdict::Locked : PauseVerdict::Use;
    }
    if (InventoryKindGame(kind) == 2) { // SMB2's Mushroom: a heart container, up to four hearts
        return player.powerUp >= 2 ? PauseVerdict::NoGain : PauseVerdict::Use;
    }
    const int next = PauseUsePowerUp(kind);
    if (next >= 4) { // an SMB3 suit
        if (player.powerUp == next) return PauseVerdict::NoGain;
        return (caps.suits >> (next - 4) & 1) != 0 ? PauseVerdict::Use : PauseVerdict::Locked;
    }
    // A Flower or Leaf replaces a suit (asking first); a Mushroom gives
    // nothing a suit lacks.
    const bool overSuit = Rank(player.powerUp) == 4 && next >= 2;
    if (!overSuit && Rank(next) <= Rank(player.powerUp)) return PauseVerdict::NoGain;
    return caps.powerUpCap >= 0 && next > caps.powerUpCap ? PauseVerdict::Locked : PauseVerdict::Use;
}

PausePlayer AfterPauseUse(uint16_t kind, PausePlayer player) {
    if (InventoryKindItem(kind) == kInventoryStarman) {
        player.star = true;
    } else if (InventoryKindGame(kind) == 2) {
        player.powerUp = static_cast<uint8_t>(std::min(2, player.powerUp + 1));
    } else {
        player.powerUp = static_cast<uint8_t>(PauseUsePowerUp(kind));
    }
    return player;
}

bool PauseUseWarns(uint16_t kind, const PausePlayer& player) {
    if (InventoryKindGame(kind) != 3 || player.game != 3) return false;
    const bool inSuit = player.powerUp >= 4 && player.powerUp <= 6;
    return inSuit && PauseUsePowerUp(kind) >= 1;
}

const char* PausePowerUpName(uint8_t game, uint8_t powerUp) {
    static const char* const kSmb[] = {"small", "Super", "Fire"};
    static const char* const kSmb3[] = {"small", "Super", "Fire", "Raccoon", "Frog", "Tanooki", "Hammer"};
    static const char* const kSmb2[] = {"2 hearts", "3 hearts", "4 hearts"};
    switch (game) {
        case 0:
        case 1: return powerUp < 3 ? kSmb[powerUp] : "?";
        case 2: return powerUp < 3 ? kSmb2[powerUp] : "?";
        case 3: return powerUp < 7 ? kSmb3[powerUp] : "?";
        default: return "?";
    }
}

PausePlayer PauseCarousel::Projected(PausePlayer player) const {
    for (const Waiting& w : waiting_) {
        if (InventoryKindGame(w.kind) == player.game) player = AfterPauseUse(w.kind, player);
    }
    return player;
}

std::vector<PauseCarousel::Entry> PauseCarousel::Entries(const PausePlayer& player,
                                                         const std::function<int(uint16_t)>& count,
                                                         const GameItemOptions& caps) const {
    const PausePlayer projected = Projected(player);
    std::vector<Entry> out;
    for (uint16_t kind : PauseKinds(player.game)) {
        int n = count(kind);
        for (const Waiting& w : waiting_) n -= w.kind == kind;
        if (n <= 0) continue;
        out.push_back({kind, n, JudgePauseUse(kind, projected, caps)});
    }
    return out;
}

int PauseCarousel::Cursor(const std::vector<Entry>& entries, uint8_t game) const {
    if (entries.empty() || game >= cursorKind_.size()) return -1;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].kind == cursorKind_[game]) return static_cast<int>(i);
    }
    return std::clamp(cursorIndex_[game], 0, static_cast<int>(entries.size()) - 1);
}

bool PauseCarousel::Step(const std::vector<Entry>& entries, uint8_t game, int step) {
    const int at = Cursor(entries, game);
    if (at < 0 || step == 0 || entries.size() < 2) return false;
    const int n = static_cast<int>(entries.size());
    const int next = ((at + step) % n + n) % n;
    cursorKind_[game] = entries[static_cast<size_t>(next)].kind;
    cursorIndex_[game] = next;
    return true;
}

} // namespace Randomizer
