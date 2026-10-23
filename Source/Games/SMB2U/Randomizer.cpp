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

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Items.h"
#include "Randomizer/Inventory.h"

namespace Games::SMB2U {

namespace {
constexpr uint32_t kDATA_11C9B4 = 0x11C9B4; // each world's first level, and one past the last
constexpr size_t kLevelCount = 20;
constexpr uint8_t kVaseBufferScreen = 0x0A; // LoadGenericVaseLevelData builds a vase there, in the first sublevel's region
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
    // Flurry: world 4 only. A world 3 list names one too, but world 3's
    // sets (worlds 1 and 5's) hold none of its tiles: drawn from them, as
    // a guest or shuffled into those worlds, it was garbage.
    {0x29, Worlds({4})},                // Flurry
};
constexpr uint32_t kEnemySetA = 0x138000, kEnemySetABank = 0x13800E; // VRAM $7400
constexpr uint32_t kEnemySetB = 0x138015, kEnemySetBBank = 0x138023; // VRAM $7800
constexpr uint32_t kSpritePalettes = 0x148007, kSpritePalettesHi = 0x148015; // rows $E0-$FF
} // namespace

bool Game::RandoLevelShuffleOn() const {
    return rando_.armed && !foreign_ && options_.levelMap.size() == kLevelCount; // a guest plays the level it is given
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

std::optional<uint8_t> Game::RandoSlotCharacter() const {
    if (options_.slotCharacters.empty() || foreign_) {
        return std::nullopt;
    }
    // The slot: the content's own while it is being played (a death's return
    // to the select), else the counter, which holds the slot until the
    // preview swaps it (RandoEnterSlot).
    const uint8_t slot = rando_.inContent ? rando_.slot : R8(Ram::Level_CurrentLevel);
    if (slot >= options_.slotCharacters.size()) {
        return std::nullopt;
    }
    return CharacterGfxSet(options_.slotCharacters[slot]);
}

void Game::RandoSetSlotGuest() {
    // This level's guest player (R6.4): the slot's (RandoSlotCharacter's),
    // unless a detour's.
    if (foreign_) {
        return;
    }
    const uint8_t slot = rando_.inContent ? rando_.slot : R8(Ram::Level_CurrentLevel);
    slotGuest_ = slot < options_.slotGuests.size() ? options_.slotGuests[slot] : int8_t{-1};
}

bool Game::RandoSlotLocked() const {
    if (options_.slotAccess.empty() || foreign_ || rando_.inContent) {
        return false; // (a death's return replays the content)
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    return slot < options_.slotAccess.size() && !options_.slotAccess[slot];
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
    if (options_.itemClasses) {
        tintOamOwner_.fill(0xFF);
        tintOamLive_ = true;
    }
    if (options_.enemyMap.empty() && !(reskin_ && !reskin_->objPages.empty())) {
        return;
    }
    guestTags_.fill(0);
    guestTagsLive_ = true; // (also a pack reskin's skinned sprites, E9)
}

void Game::RandoBeforeSlot() {
    if (options_.enemyMap.empty() && !guestMode_ && !options_.itemClasses && !(reskin_ && !reskin_->objPages.empty())) {
        return;
    }
    for (uint32_t i = 0; i < oamBefore_.size(); ++i) {
        oamBefore_[i] = R8(OAMBuffer::Base + i);
    }
}

void Game::RandoAfterSlot(uint8_t slot) {
    if (guestMode_) {
        // Guest mode (GuestEngine.cpp): the slot that drew each entry, so a
        // walker set onto a host's slope can take its sprites with it.
        for (uint32_t e = 0; e < 128; ++e) {
            for (uint32_t b = 0; b < 4; ++b) {
                if (R8(OAMBuffer::Base + e * 4 + b) != oamBefore_[e * 4 + b]) {
                    guestOamOwner_[e] = slot;
                    break;
                }
            }
        }
        return;
    }
    if (options_.itemClasses) {
        // Which slot drew each entry, for the check colours (MushroomTints).
        for (uint32_t e = 0; e < 128; ++e) {
            for (uint32_t b = 0; b < 4; ++b) {
                if (R8(OAMBuffer::Base + e * 4 + b) != oamBefore_[e * 4 + b]) {
                    tintOamOwner_[e] = slot;
                    break;
                }
            }
        }
    }
    const bool skins = reskin_ && !reskin_->objPages.empty(); // a pack reskin's skinned sprites (E9)
    if ((options_.enemyMap.empty() || slot >= randoGuests_.size()) && !skins) {
        return;
    }
    // The slot's sprite is still the guest it was given (a slot reused by a
    // vegetable, a key or a thrown enemy draws from VRAM), and alive.
    uint8_t bank = 0;
    if (!options_.enemyMap.empty() && slot < randoGuests_.size()) {
        const RandoGuest& guest = randoGuests_[slot];
        const bool isGuest = guest.bank != 0 && R8(Ram::NorSpr_SpriteID + slot) == guest.id &&
                             R8(Ram::NorSpr_CurrentStatus + slot) != 0;
        bank = isGuest ? guest.bank : 0;
    }
    if (bank == 0 && skins && R8(Ram::NorSpr_CurrentStatus + slot) != 0) {
        if (const uint8_t page = reskin_->spriteSkins[R8(Ram::NorSpr_SpriteID + slot)]; page != 0) {
            bank = static_cast<uint8_t>(reskin_->ObjPageBank(page));
        }
    }
    // Every OAM entry the slot wrote is its own this frame (HideOam has
    // parked every entry beforehand, so a drawn entry always changes).
    for (uint32_t e = 0; e < 128; ++e) {
        bool changed = false;
        for (uint32_t b = 0; b < 4; ++b) {
            changed = changed || R8(OAMBuffer::Base + e * 4 + b) != oamBefore_[e * 4 + b];
        }
        if (changed) guestTags_[e] = bank;
    }
}

void Game::RandoSendGuestTags() {
    // Archipelago's check colours on a subspace mushroom (OBJ tints).
    if (std::exchange(tintOamLive_, false)) {
        const std::array<Soup::PPU::ObjTint, 128> tints = MushroomTints();
        bool any = false;
        for (const Soup::PPU::ObjTint& t : tints) any = any || t.tint != 0;
        if (any) Randomizer::CheckTints::SetColors(ppu_); // subspace has no BG tint to set them
        if (any || objTintsSent_) ppu_.SetObjTints(tints);
        objTintsSent_ = any;
    } else if (std::exchange(objTintsSent_, false)) {
        ppu_.ClearObjTints();
    }
    if (!guestTagsLive_) {
        return;
    }
    if (reskin_ && !reskin_->objPages.empty()) {
        // A pack reskin's sprite pages (E9), built for this OBSEL.
        const uint8_t obsel = ppu_.DebugBG().obsel;
        if (skinPagesFor_ != reskin_.get() || skinObsel_ != obsel) {
            Games::InstallObjPages(ppu_, *reskin_, obsel);
            skinPagesFor_ = reskin_.get();
            skinObsel_ = obsel;
        }
    }
    ppu_.SetObjGuestTags(guestTags_);
}

// A subspace mushroom that is still a check shows its item's class on its
// cap: every OAM entry its slot drew this frame, in the class's tint
// (Randomizer::ItemClass numbers the PPU's tint colours, as CheckTints sets
// them), on the palette colours that are red or orange -- the cap -- and not
// the face, the spots or the outline.
std::array<Soup::PPU::ObjTint, 128> Game::MushroomTints() const {
    std::array<Soup::PPU::ObjTint, 128> tints{};
    if (!options_.itemClasses) {
        return tints;
    }
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    const uint8_t* cgram = ppu_.DebugCGRAM();
    for (uint32_t e = 0; e < 128; ++e) {
        const uint8_t slot = tintOamOwner_[e];
        if (slot >= 9 || R8(Ram::NorSpr_SpriteID + slot) != Def::SpriteID_NorSpr3F_Mushroom ||
            R8(Ram::NorSpr_CurrentStatus + slot) == 0 || level >= 20) {
            continue;
        }
        const uint8_t which = R8(0x79 + slot); // SMB2U_SpawnSubspaceMushroom's $79: which mushroom
        if (which >= 2) continue;
        const Randomizer::ItemClass c = options_.itemClasses(Randomizer::Smb2MushroomLocation(level, which));
        if (c == Randomizer::ItemClass::None) continue;
        const uint8_t palette = static_cast<uint8_t>((R8(OAMBuffer::Base + e * 4 + 3) >> 1) & 0x07);
        uint16_t red = 0;
        for (int n = 1; n < 16; ++n) {
            const int i = (128 + palette * 16 + n) * 2;
            const int word = cgram[i] | (cgram[i + 1] << 8);
            const int r = word & 0x1F, g = (word >> 5) & 0x1F, b = (word >> 10) & 0x1F;
            // The cap's reds and its orange ring (bright, green and blue well
            // under red); not the brown outline (too dark) or the peach face
            // (too much green).
            if (r >= 20 && g * 20 <= r * 11 && b * 5 <= r * 2) red = static_cast<uint16_t>(red | (1u << n));
        }
        tints[e] = {static_cast<uint8_t>(c), red != 0 ? red : static_cast<uint16_t>(0xFFFE)};
    }
    return tints;
}

void Game::RandoForgetGuestBanks() {
    guestBanksBuilt_ = 0;
    for (RandoGuest& g : randoGuests_) {
        g = RandoGuest{};
    }
}

// Archipelago's item-class colours (Randomizer/CheckTints.h) on the grass
// of the sublevel being played, on a frame the level ran (not subspace, the
// pause screen or a loading screen). BG1 is a 64x64 map at VRAM
// $0000 (BG1SC $03) holding the level by BG1's own scroll: a cell's map
// pixel is its level position less the camera plus Layer 1's position
// (horizontal levels lay rows from the map's top, vertical ones columns
// from its left). A patch is tinted while it is on screen and its cell
// still holds the grass the scan found; pulling it empties the cell.
// A generic vase is sublevel 4 (its grass scanned on screen 0), built into
// the first sublevel's region at screen $0A and played as a horizontal area
// (LoadGenericVaseLevelData): its cells are read, and placed, there.
void Game::UpdateCheckTints() {
    const bool levelFrame = std::exchange(tintLevelFrame_, false);
    const uint8_t inside = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
    if (options_.itemClasses && levelFrame && inside != 0x02) {
        const bool vase = inside == 0x01;
        const uint8_t level = R8(Ram::Level_CurrentLevel), sublevel = R8(Ram::Level_CurrentSublevelOfLevel);
        const bool horizontal = R8(Ram::Level_IsHorizontalLevelFlag) != 0;
        const int cameraX = R8(Ram::Global_CameraXPosHi) * 256 + R8(Ram::Global_CameraXPosLo);
        const int cameraY = R8(Ram::Global_CameraYPosHi) * 256 + R8(Ram::Global_CameraYPosLo);
        const int layer1X = R8(Ram::Global_Layer1XPosHi) * 256 + R8(Ram::Global_Layer1XPosLo);
        const int layer1Y = R8(Ram::Global_Layer1YPosHi) * 256 + R8(Ram::Global_Layer1YPosLo);
        if (level < 20 && sublevel < 10) {
            for (const Randomizer::Pickup& pk :
                 Randomizer::PickupsInArea(2, static_cast<uint8_t>(level * 10 + sublevel), false)) {
                const uint8_t screen = vase ? kVaseBufferScreen : static_cast<uint8_t>(pk.position >> 8);
                const uint8_t cell = static_cast<uint8_t>(pk.position);
                const uint8_t region = vase ? 0x00 : sublevel;
                const int column = cell & 0x0F, row = cell >> 4;
                const int x = horizontal ? screen * 256 + column * 16 : column * 16;
                const int y = horizontal ? row * 16 : screen * 240 + row * 16;
                const int sx = x - cameraX, sy = y - cameraY;
                if (sx < -16 || sx >= 256 || (!horizontal && (sy < -16 || sy >= 240))) {
                    continue;
                }
                // The cell as CODE_1287F5 reads it (the scanner's rule).
                const uint32_t address =
                    0x7E0000u | static_cast<uint32_t>((((R8(0x11AB11 + region) + R8(0x11AAFB + screen)) << 8) |
                                                       R8(0x11AAF0 + screen)) + cell);
                uint8_t tile = R8(address);
                if (R8(address + 0x7000) != 0 && tile != 0x2A && tile != 0x2B) tile = R8(0x14CCBD + tile);
                if (tile != pk.tile) {
                    continue;
                }
                const int bgX = horizontal ? (sx + layer1X) & 0x1FF : x;
                const int bgY = horizontal ? y : (sy + layer1Y) & 0x1FF;
                checkTints_.AddMetatile(ppu_, 0, bgX >> 3, bgY >> 3, options_.itemClasses(pk.Id()));
            }
        }
    }
    checkTints_.Commit(ppu_);
}

// --- Archipelago's items that act once (docs/AP1_PLAN.md §6) ------------------------

bool Game::ApplyArchipelagoItem(uint32_t item) {
    if (!apLevelFrame_) {
        return false; // a clean point: a frame a level ran
    }
    if (Randomizer::ItemKindOf(item) == Randomizer::ItemKind::OneUp) {
        const uint8_t lives = R8(Ram::Player_CurrentLifeCount);
        W8(Ram::Player_CurrentLifeCount, static_cast<uint8_t>(lives < 0x63 ? lives + 1 : 0x63)); // OneUp_Status01's cap of 99
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up));
    }
    if (Randomizer::ItemKindOf(item) == Randomizer::ItemKind::Coins) {
        // The level's coins, for its Bonus Chance (a pot's coin, Coin_Status01,
        // counts one); kept to the two digits the screen shows.
        const unsigned coins = R8(Ram::Player_CurrentCoinCount) + Randomizer::ItemArg(item);
        W8(Ram::Player_CurrentCoinCount, static_cast<uint8_t>(coins > 99 ? 99 : coins));
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
    }
    return true;
}

bool Game::KillForDeathLink() {
    // A level frame (subspace and a vase's inside never set it), where the
    // pause menu would open (LevelEntry.cpp's CODE_1184B6 tests), with no
    // exit or warp under way and the player in none of the scripted states.
    if (!apLevelFrame_ || guestMode_ || R8(Ram::Level_ExitLevelAction) != 0 || R8(Ram::Player_TeleportFlag) != 0 ||
        R8(Reg::APUPort2) == Def::LevelMusic_WorldClear || (R8(0xD8) & 0x04) != 0 ||
        R8(Ram::Player_VaseWarpType) != 0 || R8(Ram::Player_HideAndFreezePlayerFlag) != 0 ||
        R8(Ram::NorSprXX_Hawkmouth_CloseMouthFlag) != 0 || R8(Ram::Player_PlayerLocked) != 0) {
        return false;
    }
    switch (R8(Ram::Player_CurrentState)) {
        case Def::PlayerState03_ClimbingScreenExit:
        case Def::PlayerState04_EnterVase:
        case Def::PlayerState05_ExitVase:
        case Def::PlayerState06_InHawkmouth:
        case Def::PlayerState07_Dead:
            return false;
        default:
            break;
    }
    // CODE_14E39F, as L+R+Select calls it; a pit's zero pick-up timer, so
    // the death hop starts at once (PlayerState07_Dead waits on it).
    W8(Ram::Player_PickupAnimationTimer, 0x00);
    KillPlayer_CODE_14E39F();
    ++deathLinkKills_;
    return true;
}

// --- The pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md) --------------------------

bool Game::PauseMenuOpen() const {
    return pauseMenuInput_; // CODE_118515's loop, where the menu reads the pad
}

Randomizer::PausePlayer Game::PauseNativePlayer() const {
    Randomizer::PausePlayer p;
    p.game = 2;
    p.character = CharacterGfxSet(R8(Ram::Player_CharacterGFXSet) & 0x03);
    p.powerUp = std::min<uint8_t>(R8(Ram::Player_NumberOfHealthUpgrades), 2);
    p.star = R8(Ram::Player_StarPowerTimer) != 0;
    return p;
}

bool Game::ApplyPauseItem(uint16_t kind) {
    // A level frame with the menu shut and the player in his normal state.
    if (!apLevelFrame_ || pauseMenuInput_ || R8(Ram::Player_CurrentState) != Def::PlayerState00_Normal) {
        return false;
    }
    const uint8_t item = Randomizer::InventoryKindItem(kind);
    if (Guest::PlayerEngine* guest = guestPlayer_) {
        // His own game's item, by his own game's code (ForeignStarAtStart's way).
        if (item == Randomizer::kInventoryStarman) {
            guest->Give(Guest::Item::Star);
        } else if (Randomizer::InventoryKindGame(kind) == 2) {
            guest->Give(Guest::Item::Mushroom);
        } else {
            guest->SetPowerUp(static_cast<uint8_t>(Randomizer::PauseUsePowerUp(kind)));
        }
        return true;
    }
    if (item == Randomizer::kInventoryStarman) {
        W8(Ram::Player_StarPowerTimer, options_.starTime > 0 ? static_cast<uint8_t>(options_.starTime) : 0x3F);
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_HaveStar));
        return true;
    }
    // The Mushroom, at once (the user, 2026-10-19): a heart container, filled
    // (subspace's own: $04C4, then the HP for it, CODE_14E098's table), kept
    // for the rest of the level as the counted box's are (boxHearts_, which
    // LoadCheckpointHP adds to Archipelago's hearts after a death).
    const uint8_t upgrades = R8(Ram::Player_NumberOfHealthUpgrades);
    if (upgrades < 2) {
        ++boxHearts_;
        W8(Ram::Player_NumberOfHealthUpgrades, static_cast<uint8_t>(upgrades + 1));
    }
    W8(Ram::Player_CurrentHP, R8(0x11CBEE + R8(Ram::Player_NumberOfHealthUpgrades))); // DATA_11CBEE
    return true;
}

void Game::PlayPauseSound(PauseSound sound) {
    switch (sound) {
        case PauseSound::Move: W8(Ram::Global_SoundCh3, kPauseSoundCoin); break;
        case PauseSound::Use: W8(Ram::Global_SoundCh1, kPauseSoundGetPowerup); break;
        case PauseSound::Refuse: W8(Ram::Global_SoundCh3, kPauseSoundWrong); break;
    }
}

} // namespace Games::SMB2U
