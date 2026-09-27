// The randomizer's level shuffle for SMB3 (docs/RANDOMIZER_PLAN.md §4.3).
// Not in the cartridge: none of this runs unless Options::levelMap is set,
// which only the app does, for a Randomizer-mode file.
//
// A slot is a map panel -- Randomizer::Levels(3), each named by its world
// and map position -- and it only ever plays a level of its own kind: a
// numbered level, a fortress or an airship (Randomizer/Catalog.cpp says
// which panels are which, and which stay where they are).
//
//  - In: CODE_29BF84 has looked the panel up by the player's map position
//    (LevelFromMap_CODE_208691); RandoPickLevel then puts the content's
//    level, sprite list and tileset in its place -- found the same way, by
//    its own world's panel tables and its own position -- and makes
//    Global_CurrentWorld the content's, so that everything in the level
//    that reads the world (its Koopaling, its palettes and backgrounds) is as
//    at home. The fleeing airship map sprite is an airship slot too: its
//    content is the content world's fleeing airship (CODE_29C0E9's table).
//  - Out: every way out of a level passes CODE_208F7C (a clear, a death, the
//    wand into the throne room, the ending), which puts the slot's world
//    back before the map, the throne room or the next world read it. The map
//    marks the panel under the player, so what it clears, unlocks or
//    breaks is the slot's.
//  - Shown: the status bar names the slot's world.
//
// And the enemy shuffle (plan §5), with GuGFX for the enemies it moves away
// from their graphics: the section at the end.

#include "Games/SMB3/Game.h"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Games/SMB3/SpriteHomes.h"
#include "Randomizer/Catalog.h"

namespace Games::SMB3 {

namespace {

// CODE_29BF84's tables (bank $21): per world, a 16-bit pointer to the
// panels' Y (and tileset), X, sprite-list and level-data tables; an entry's
// sprite and level pointers are three bytes each.
constexpr uint32_t kPanelYAndTilesetPtrs = 0x21D87D;
constexpr uint32_t kPanelXPtrs = 0x21D88F;
constexpr uint32_t kPanelSpritePtrs = 0x21D8A1;
constexpr uint32_t kPanelLevelPtrs = 0x21D8B3;
// CODE_29C0E9's: each world's fleeing airship.
constexpr uint32_t kFleeingAirshipLevelPtrs = 0x21D7DD;
constexpr uint32_t kFleeingAirshipSpritePtrs = 0x21D7F5;
constexpr uint8_t kAirshipMapSprite = 0x02; // DATA_29C073's CODE_29C0E9 entry
constexpr uint8_t kTilesetAirship = 0x0A;

} // namespace

uint8_t Game::RandoShownWorld() const {
    return rando_.inContent ? rando_.slotWorld : R8(Ram::Global_CurrentWorld);
}

void Game::RandoPickLevel(bool battle) {
    const auto levels = Randomizer::Levels(3);
    if (battle || options_.levelMap.size() != levels.size() || rando_.inContent) {
        return;
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    if (world >= 0x08 || R8(0x073D + player) != 0) {
        return; // the warp zone, or the throne room after a wand
    }
    const uint8_t mapSprite = R8(Ram::Overworld_OWSprIDBeingEntered);
    int slot = -1;
    if (mapSprite == 0) {
        // The panel under the player, as CODE_29BF84 found it.
        const uint8_t row = static_cast<uint8_t>(R8(Ram::Overworld_Mario_YPosLo + player) >> 4);
        const uint8_t column = static_cast<uint8_t>((R8(Ram::Overworld_Mario_XPosHi + player) << 4) |
                                                    (R8(Ram::Overworld_Mario_XPosLo + player) >> 4));
        const uint16_t id = static_cast<uint16_t>((world << 12) | (row << 8) | column);
        for (size_t i = 0; i < levels.size() && slot < 0; ++i) {
            if (levels[i].id == id) slot = static_cast<int>(i);
        }
    } else if (mapSprite == kAirshipMapSprite) {
        // The fleeing airship: this world's airship slot.
        for (size_t i = 0; i < levels.size() && slot < 0; ++i) {
            if (levels[i].world == world && levels[i].kind == Randomizer::LevelKind::WorldBoss) slot = static_cast<int>(i);
        }
    }
    if (slot < 0 || options_.levelMap[static_cast<size_t>(slot)] >= levels.size()) {
        return;
    }
    const Randomizer::LevelEntry& content = levels[options_.levelMap[static_cast<size_t>(slot)]];
    if (&content == &levels[static_cast<size_t>(slot)]) {
        return; // plays its own
    }

    uint32_t level = 0, sprites = 0;
    uint8_t tileset = 0;
    if (mapSprite == kAirshipMapSprite) {
        // CODE_29C0E9 for the content's world: its level (three bytes) and
        // its sprite list's low two, the bank left as it was.
        const uint32_t y = content.world * 3u;
        level = R8(kFleeingAirshipLevelPtrs + y) | (R8(kFleeingAirshipLevelPtrs + y + 1) << 8) |
                (static_cast<uint32_t>(R8(kFleeingAirshipLevelPtrs + y + 2)) << 16);
        sprites = R8(kFleeingAirshipSpritePtrs + y) | (R8(kFleeingAirshipSpritePtrs + y + 1) << 8) |
                  (static_cast<uint32_t>(R8(Ram::Level_SpriteDataPtrLo + 2)) << 16);
        tileset = kTilesetAirship;
    } else {
        // The content's own panel, in its own world's tables.
        const uint32_t w2 = content.world * 2u;
        const uint32_t yTable = 0x210000u | R16(kPanelYAndTilesetPtrs + w2);
        const uint32_t xTable = 0x210000u | R16(kPanelXPtrs + w2);
        const uint32_t spriteTable = 0x210000u | R16(kPanelSpritePtrs + w2);
        const uint32_t levelTable = 0x210000u | R16(kPanelLevelPtrs + w2);
        const uint8_t row = static_cast<uint8_t>((content.id >> 8) & 0x0F);
        const uint8_t column = static_cast<uint8_t>(content.id & 0xFF);
        const uint32_t count = xTable - yTable; // the X table follows the Y table
        bool found = false;
        for (uint32_t i = 0; i < count && !found; ++i) {
            const uint8_t yEntry = R8(yTable + i);
            if ((yEntry >> 4) != row || R8(xTable + i) != column) continue;
            found = true;
            tileset = static_cast<uint8_t>(yEntry & 0x0F);
            level = R8(levelTable + 3 * i) | (R8(levelTable + 3 * i + 1) << 8) |
                    (static_cast<uint32_t>(R8(levelTable + 3 * i + 2)) << 16);
            sprites = R8(spriteTable + 3 * i) | (R8(spriteTable + 3 * i + 1) << 8) |
                      (static_cast<uint32_t>(R8(spriteTable + 3 * i + 2)) << 16);
        }
        if (!found) {
            return;
        }
    }
    W8(Ram::Global_TilesetFromHeader, tileset);
    for (uint32_t i = 0; i < 3; ++i) {
        const uint8_t l = static_cast<uint8_t>(level >> (8 * i)), s = static_cast<uint8_t>(sprites >> (8 * i));
        W8(Ram::Level_LevelDataPtrLo + i, l);
        W8(Ram::Level_PreviousLevelDataLo + i, l);
        W8(Ram::Level_SpriteDataPtrLo + i, s);
        W8(Ram::Level_PreviousSpriteDataLo + i, s);
    }
    rando_.inContent = true;
    rando_.slotWorld = world;
    W8(Ram::Global_CurrentWorld, content.world);
}

void Game::RandoLeaveLevel() {
    RandoForgetGuestBanks();
    GuestForget();
    if (!rando_.inContent) {
        return;
    }
    W8(Ram::Global_CurrentWorld, rando_.slotWorld);
    rando_.inContent = false;
}

// --- The enemy shuffle, and GuGFX for its guests ------------------------------
//
// Each entry of a level's sprite list becomes its pick
// (Randomizer::PickEnemy, keyed by the list's address and the entry's
// offset) as BufferSpriteListData copies it, so the spawner and everything
// after it see the new enemy.
//
// SMB3 picks its sprite graphics per level (SpriteHomes.h). An enemy whose
// home setting's regions and rows this level does not have draws from a
// guest bank: this frame's VRAM and sprite colours with that home setting's
// regions and rows over them. So do the projectiles and children it spawns
// as extended sprites (a Hammer Bro's hammers, a Paragoomba's Micro-Goombas).

namespace {

// A Hammer Bro battle's list: its mini chest appears once every enemy is
// gone, so it keeps its own (a Boo cannot be beaten). The mini chest's
// generator ($BA, GenSpr07) and its prize entry ($D6) mark one.
constexpr uint8_t kMiniChestGenerator = 0xBA;
constexpr uint8_t kMiniChestPrize = 0xD6;
constexpr uint8_t kTilesetBattleMode = 0x12;

} // namespace

void Game::RandoBuildHomes() {
    randoGfx_.homes = SpriteHomes::Scan([this](uint32_t a) { return R8(a); });
    randoGfx_.homesBuilt = true;
}

void Game::RandoShuffleSpriteList() {
    if (options_.enemyMap.empty()) {
        return;
    }
    RandoForgetGuestBanks();
    GuestForget();
    const uint8_t setting = R8(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    if (R8(Ram::Global_TilesetFromHeader) == kTilesetBattleMode || setting == SpriteHomes::kSettingThroneRoom) {
        return;
    }
    for (uint32_t y = 1; R8(Ram::Level_SpriteListData + y) != 0xFF; y += 3) {
        const uint8_t id = R8(Ram::Level_SpriteListData + y);
        if (id == kMiniChestGenerator || id == kMiniChestPrize) {
            return;
        }
    }
    if (!randoGfx_.homesBuilt) {
        RandoBuildHomes();
    }
    const uint32_t list = R24(Ram::Level_SpriteDataPtrLo);
    for (uint32_t y = 1; R8(Ram::Level_SpriteListData + y) != 0xFF; y += 3) {
        const uint8_t id = R8(Ram::Level_SpriteListData + y);
        const Randomizer::EnemyPick pick = Randomizer::PickEnemyAcross(3, options_.enemyMap, id, (list << 8) | y);
        if (pick.game != 3) {
            // Another game's enemy (GuestHost.cpp): the entry keeps its own
            // ID, so the spawner walks to it as to any enemy, and a guest
            // takes it there.
            if (guestDirector_ != nullptr && y < guestEntry_.size()) {
                guestEntry_[y] = static_cast<uint16_t>(((pick.game + 1) << 8) | pick.id);
                guestEntries_ = true;
            }
            continue;
        }
        const uint8_t chosen = pick.id;
        W8(Ram::Level_SpriteListData + y, chosen);
        if (Randomizer::EnemyClassOf(3, chosen) != Randomizer::EnemyClass::Kept) {
            randoGfx_.bankFor[chosen] = RandoGuestBankFor(chosen, setting);
        }
    }
}

uint8_t Game::RandoGuestBankFor(uint8_t id, uint8_t setting) {
    const int best = SpriteHomes::HomeFor([this](uint32_t a) { return R8(a); }, randoGfx_.homes[id], setting,
                                          R8(Ram::Global_CurrentWorld));
    if (best < 0) return 0;
    // Banks 1-11: 12 and up are the guest games' (Guest::BankFor).
    for (uint8_t b = 1; b < Guest::BankFor(0); ++b) {
        if (randoGfx_.bankHome[b] == best + 1) return b;
        if (randoGfx_.bankHome[b] == 0) {
            randoGfx_.bankHome[b] = static_cast<uint8_t>(best + 1);
            return b;
        }
    }
    return 0; // more home settings in one level than banks: VRAM's tiles
}

void Game::EngineSlotHook(void* context, uint8_t kind, uint8_t slot, bool after) {
    Game& game = *static_cast<Game*>(context);
    RandoGuestGfx& gfx = game.randoGfx_;
    if (!after) {
        for (uint32_t i = 0; i < gfx.oamBefore.size(); ++i) gfx.oamBefore[i] = game.R8(OAMBuffer::Base + i);
        return;
    }
    uint8_t bank = 0;
    if (kind == 0) {
        if (game.R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0) {
            bank = gfx.bankFor[game.R8(Ram::Level_NorSpr_SpriteID + slot)];
        }
    } else if (const uint8_t owner = SpriteHomes::ExtendedSpriteOwner(game.R8(Ram::Level_ExtSpr_SpriteID + slot)); owner != 0) {
        bank = gfx.bankFor[owner];
    }
    // Every OAM entry the slot wrote this frame is its own: ResetSpriteOAM
    // has parked every entry, so a drawn one always changes.
    for (uint32_t e = 0; e < 128; ++e) {
        for (uint32_t b = 0; b < 4; ++b) {
            if (game.R8(OAMBuffer::Base + e * 4 + b) != gfx.oamBefore[e * 4 + b]) {
                gfx.tags[e] = bank;
                break;
            }
        }
    }
}

void Game::RandoSendGuestTags() {
    if (options_.enemyMap.empty()) {
        return;
    }
    std::array<bool, 16> used{};
    bool any = false;
    for (uint8_t t : randoGfx_.tags) {
        if (t != 0 && t < used.size() && randoGfx_.bankHome[t] != 0) {
            used[t] = true;
            any = true;
        }
    }
    if (!any) {
        if (randoGfx_.live) {
            ppu_.ClearObjGuestTags();
            randoGfx_.live = false;
        }
        return;
    }
    // Each bank in use: this frame's VRAM and sprite colours, with its home
    // setting's six regions and two rows over them (refreshed every frame,
    // so the animated tiles and palettes in the regions it shares move).
    std::vector<uint8_t> vram(0x10000), colors(0x100);
    for (uint8_t b = 1; b < used.size(); ++b) {
        if (!used[b]) continue;
        const uint8_t home = static_cast<uint8_t>(randoGfx_.bankHome[b] - 1);
        std::copy(ppu_.DebugVRAM(), ppu_.DebugVRAM() + 0x10000, vram.begin());
        std::copy(ppu_.DebugCGRAM() + 0x100, ppu_.DebugCGRAM() + 0x200, colors.begin());
        SpriteHomes::Overlay([this](uint32_t a) { return R8(a); }, home, vram.data(), colors.data());
        ppu_.SetGuestBank(b, vram.data(), colors.data());
    }
    ppu_.SetObjGuestTags(randoGfx_.tags);
    randoGfx_.live = true;
}

void Game::RandoForgetGuestBanks() {
    randoGfx_.bankFor.fill(0);
    randoGfx_.bankHome.fill(0);
}

} // namespace Games::SMB3
