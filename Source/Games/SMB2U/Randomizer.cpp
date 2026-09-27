// The randomizer's level shuffle for SMB2U (docs/RANDOMIZER_PLAN.md §4.3).
// Not in the cartridge: none of this runs unless Options::levelMap is set,
// which only the app does, for a Randomizer-mode file.
//
// The scheme is SMB1's (see Games/SMB1/Randomizer.cpp): while a level plays,
// the game's own counters hold the *content* level's coordinates, so it
// plays exactly as at home -- its world's graphics and palettes (every upload
// reads Level_CurrentWorld), its Hawkmouth (which reads $0629, the level's
// number in its world, to know a boss level), its bosses and its warp jar.
// SMB2U's counters are Level_CurrentLevel ($0533, 1-1 = 0 to 7-2 = 19),
// Level_CurrentWorld ($0635) and $0629, plus the checkpoint a death reloads
// (Player_CheckpointLevel..EntranceType, $04E8-$04EB).
//
//  - In: the top of CODE_118921, the level preview, which every way into a
//    level passes through (a new game, the next level, a new world, a warp,
//    a continue) after character select. A content level starts at
//    sublevel 0, page 0: every level-to-level exit in the cartridge leads
//    there (checked over all 20 levels' entrance tables with the decoder).
//    A death also passes through here, already in the content, and keeps
//    it: the checkpoint says where.
//  - Out: CODE_118B8D, the level left. A clear (action 3) and a game over
//    (2) put the slot back first, so the clear's "next world?" test and
//    7-2's ending, and the continue's "world * 3", are the slot's; a clear
//    then goes on to slot + 1 rather than through the content's own exit
//    (LevelCleared_CODE_118DF9). A warp (4 and up) works out its world from
//    the content's, as at home, and that world is a slot. SaveGame records
//    the slot's checkpoint level.
//  - Shown: the world number, the level squares and the preview's picture
//    are the slot's (WorldAndLifeStripes_CODE_118812, CODE_14D2xx,
//    UploadLevelPreviewLevelTilemap). $0629 itself stays the content's.

#include "Games/SMB2U/Game.h"

#include <cstring>
#include <initializer_list>
#include <vector>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Randomizer/Catalog.h"

namespace Games::SMB2U {

namespace {
constexpr uint32_t kDATA_11C9B4 = 0x11C9B4; // each world's first level, and one past the last
constexpr size_t kLevelCount = 20;
constexpr uint32_t kLevelInWorld = 0x0629;

// GuGFX for the enemy shuffle. An enemy's tiles are in the enemy graphics
// of every world it appears in (UploadSpriteGraphics_CODE_138062: the
// world's two sets at VRAM $7400 and $7800, from DATA_138000/DATA_138015),
// so its home worlds say where to find them. Found by scanning every level's
// sprite lists in the ROM (SMB2U_LevelSpriteData, the $11F4BB tables):
// bit n = world n+1. Several worlds load the same sets, so what decides a
// guest bank is whether any home world's sets are this world's.
constexpr uint8_t Worlds(std::initializer_list<int> worlds) {
    uint8_t mask = 0;
    for (int w : worlds) mask = static_cast<uint8_t>(mask | (1u << (w - 1)));
    return mask;
}
struct HomeWorldEntry {
    uint8_t id;
    uint8_t worlds;
};
constexpr HomeWorldEntry kHomeWorlds[] = {
    {0x01, Worlds({1, 2, 4, 5, 6, 7})}, // red Shy Guy
    {0x02, Worlds({1, 2, 3, 4, 7})},    // Tweeter
    {0x03, Worlds({1, 2, 3, 4, 5, 6, 7})}, // blue Shy Guy
    {0x04, Worlds({3, 4, 5})},          // Porcupo
    {0x05, Worlds({3})},                // red Snifit
    {0x06, Worlds({1, 2, 3, 5, 6, 7})}, // grey Snifit
    {0x07, Worlds({1, 3, 4, 5, 7})},    // blue Snifit
    {0x08, Worlds({3, 5})},             // Ostro
    {0x09, Worlds({5, 6, 7})},          // Bob-omb
    {0x0D, Worlds({1, 3, 5, 6, 7})},    // following Ninji
    {0x0E, Worlds({1, 2, 3, 7})},       // jumping Ninji
    {0x0F, Worlds({1, 2, 5})},          // yellow Beezo
    {0x10, Worlds({4, 5, 6})},          // red Beezo
    {0x1A, Worlds({2, 5, 6})},          // Pokey
    {0x23, Worlds({2, 3, 5, 7})},       // red Panser
    {0x24, Worlds({3, 5, 6})},          // blue Panser
    {0x25, Worlds({3, 5, 6, 7})},       // green Panser
    {0x29, Worlds({3, 4})},             // Flurry
};
constexpr uint32_t kEnemySetA = 0x138000, kEnemySetABank = 0x13800E; // VRAM $7400
constexpr uint32_t kEnemySetB = 0x138015, kEnemySetBBank = 0x138023; // VRAM $7800
constexpr uint32_t kSpritePalettes = 0x148007, kSpritePalettesHi = 0x148015; // rows $E0-$FF
} // namespace

bool Game::RandoLevelShuffleOn() const {
    return rando_.armed && options_.levelMap.size() == kLevelCount;
}

uint8_t Game::RandoWorldOfLevel(uint8_t level) const {
    uint8_t world = 0;
    while (world < 6 && level >= R8(kDATA_11C9B4 + world + 1u)) {
        ++world;
    }
    return world;
}

uint8_t Game::RandoShownLevel() const {
    return rando_.inContent ? rando_.slot : R8(Ram::Level_CurrentLevel);
}

void Game::RandoEnterSlot() {
    if (!RandoLevelShuffleOn() || rando_.inContent) {
        return;
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    if (slot >= kLevelCount) {
        return;
    }
    const uint16_t content = options_.levelMap[slot];
    if (content >= kLevelCount) {
        return;
    }
    rando_.inContent = true;
    rando_.slot = slot;
    const uint8_t level = static_cast<uint8_t>(content);
    const uint8_t world = RandoWorldOfLevel(level);
    W8(Ram::Level_CurrentLevel, level);
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(0x0535, 0x00); // the page
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(level - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, level);
    W8(Ram::Player_CheckpointSublevel, 0x00);
    W8(Ram::Player_CheckpointScreen, 0x00);
}

void Game::RandoLeaveToSlot() {
    if (!rando_.inContent) {
        return;
    }
    const uint8_t world = RandoWorldOfLevel(rando_.slot);
    W8(Ram::Level_CurrentLevel, rando_.slot);
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(rando_.slot - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, rando_.slot);
    rando_.inContent = false;
}

// --- The enemy shuffle, and GuGFX for its guests ------------------------------

uint8_t Game::RandoSpawnEnemy(uint8_t slot, uint8_t id, uint8_t listIndex) {
    if (options_.enemyMap.empty() || slot >= randoGuests_.size()) {
        return id;
    }
    // The entry: the level, its sublevel (or the vase's list) and its offset.
    const uint32_t key = (static_cast<uint32_t>(R8(Ram::Player_InsideGenericVaseOrSubspaceFlag)) << 24) |
                         (static_cast<uint32_t>(R8(Ram::Level_CurrentLevel)) << 16) |
                         (static_cast<uint32_t>(R8(Ram::Level_CurrentSublevelOfLevel)) << 8) | listIndex;
    const Randomizer::EnemyPick pick = Randomizer::PickEnemyAcross(2, options_.enemyMap, id, key);
    if (pick.game != 2) {
        // Another game's enemy (GuestHost.cpp): CODE_129EE3 asks
        // GuestTookEntry next; if no guest can take it, the entry's own.
        guestPending_ = {true, pick.game, pick.id};
        randoGuests_[slot] = RandoGuest{};
        return id;
    }
    const uint8_t chosen = pick.id;
    randoGuests_[slot] = {chosen, chosen != id ? RandoGuestBank(chosen) : uint8_t{0}};
    return chosen;
}

uint8_t Game::HomeWorlds(uint8_t id) {
    for (const HomeWorldEntry& h : kHomeWorlds) {
        if (h.id == id) return h.worlds;
    }
    return 0;
}

uint8_t Game::RandoGuestBank(uint8_t id) {
    uint8_t home = 0;
    for (const HomeWorldEntry& h : kHomeWorlds) {
        if (h.id == id) home = h.worlds;
    }
    const uint8_t world = static_cast<uint8_t>(R8(Ram::Level_CurrentWorld) & 0x07);
    if (home == 0) {
        return 0;
    }
    // Worlds share enemy graphics (1, 3 and 5 load the same two sets, as do 2
    // and 6): the enemy draws from this world's VRAM when any of its home
    // worlds loads the same sets as this one.
    auto source = [&](uint32_t words, uint32_t banks, uint8_t w) {
        return R16(words + w * 2u) | (static_cast<uint32_t>(R8(banks + w)) << 16);
    };
    const uint32_t hereA = source(kEnemySetA, kEnemySetABank, world), hereB = source(kEnemySetB, kEnemySetBBank, world);
    int homeWorld = -1;
    for (uint8_t w = 0; w < 7; ++w) {
        if ((home & (1u << w)) == 0) continue;
        if (source(kEnemySetA, kEnemySetABank, w) == hereA && source(kEnemySetB, kEnemySetBBank, w) == hereB) {
            return 0; // this world's graphics already hold it
        }
        if (homeWorld < 0) homeWorld = w;
    }
    const int bank = homeWorld + 1;
    if ((guestBanksBuilt_ & (1u << homeWorld)) == 0) {
        // This sublevel's VRAM with the home world's two enemy sets where
        // UploadSpriteGraphics_CODE_138062 would put them, and this
        // sublevel's sprite colours with the home world's rows $E0-$FF.
        std::vector<uint8_t> vram(ppu_.DebugVRAM(), ppu_.DebugVRAM() + 0x10000);
        const uint32_t a = source(kEnemySetA, kEnemySetABank, static_cast<uint8_t>(homeWorld));
        const uint32_t b = source(kEnemySetB, kEnemySetBBank, static_cast<uint8_t>(homeWorld));
        for (uint32_t i = 0; i < 0x800; ++i) {
            vram[0xE800 + i] = R8(a + i);
            vram[0xF000 + i] = R8(b + i);
        }
        std::vector<uint8_t> colors(ppu_.DebugCGRAM() + 0x100, ppu_.DebugCGRAM() + 0x200);
        const uint32_t palettes = R8(kSpritePalettes + homeWorld) | (R8(kSpritePalettesHi + homeWorld) << 8) | 0x140000u;
        for (uint32_t i = 0; i < 0x40; ++i) {
            colors[0xC0 + i] = R8(palettes + i); // colours $E0-$FF of the OBJ half
        }
        ppu_.SetGuestBank(bank, vram.data(), colors.data());
        guestBanksBuilt_ = static_cast<uint8_t>(guestBanksBuilt_ | (1u << homeWorld));
    }
    return static_cast<uint8_t>(bank);
}

void Game::RandoBeginSpriteFrame() {
    if (options_.enemyMap.empty()) {
        return;
    }
    guestTags_.fill(0);
    guestTagsLive_ = true;
}

void Game::RandoBeforeSlot() {
    if (options_.enemyMap.empty()) {
        return;
    }
    for (uint32_t i = 0; i < oamBefore_.size(); ++i) {
        oamBefore_[i] = R8(OAMBuffer::Base + i);
    }
}

void Game::RandoAfterSlot(uint8_t slot) {
    if (options_.enemyMap.empty() || slot >= randoGuests_.size()) {
        return;
    }
    // The slot's sprite is still the guest it was given (a slot reused by a
    // vegetable, a key or a thrown enemy draws from VRAM), and alive.
    const RandoGuest& guest = randoGuests_[slot];
    const bool isGuest = guest.bank != 0 && R8(Ram::NorSpr_SpriteID + slot) == guest.id &&
                         R8(Ram::NorSpr_CurrentStatus + slot) != 0;
    // Every OAM entry the slot wrote is its own this frame (HideOam has
    // parked every entry beforehand, so a drawn entry always changes).
    for (uint32_t e = 0; e < 128; ++e) {
        bool changed = false;
        for (uint32_t b = 0; b < 4; ++b) {
            changed = changed || R8(OAMBuffer::Base + e * 4 + b) != oamBefore_[e * 4 + b];
        }
        if (changed) guestTags_[e] = isGuest ? guest.bank : 0;
    }
}

void Game::RandoSendGuestTags() {
    if (!guestTagsLive_) {
        return;
    }
    ppu_.SetObjGuestTags(guestTags_);
}

void Game::RandoForgetGuestBanks() {
    guestBanksBuilt_ = 0;
    for (RandoGuest& g : randoGuests_) {
        g = RandoGuest{};
    }
}

} // namespace Games::SMB2U
