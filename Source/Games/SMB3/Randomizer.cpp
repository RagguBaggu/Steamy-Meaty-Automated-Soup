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

#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"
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
    if (!rando_.inContent) {
        return;
    }
    W8(Ram::Global_CurrentWorld, rando_.slotWorld);
    rando_.inContent = false;
}

} // namespace Games::SMB3
