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
#include "Games/SMB3/LevelEngine.h"
#include "Games/SMB3/SpriteHomes.h"
#include "Randomizer/ApIcon.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Items.h"
#include "Randomizer/Inventory.h"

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
constexpr uint8_t kWhiteHouseMapSprite = 0x0A; // SpriteID_OWSpr0A_BlueToadHouse (CODE_29C138)

// Whether entering map sprite `id` plays the level of the panel it stands
// on: CODE_29C06F leaves CODE_29BF84's positional pick alone (CODE_29C10B,
// an empty routine) for every sprite but the airship, the N-Spade, the blue
// Toad house, the coin ship and the unused fleet, which pick their own. 0 is
// no sprite: a plain panel. So a Hammer Bro's battle is the "Hammer bro."
// panel under it, and world 7's Munchers and world 8's tanks, navy and air
// force play their own panels' levels.
bool LevelByPosition(uint8_t id) {
    return id != kAirshipMapSprite && (id < 0x09 || id > 0x0C);
}
// The map sprites whose battle is a check (Randomizer::CheckKind::MapSprite):
// the Hammer, Boomerang, Sledge and Fire Bros.
bool BattleMapSprite(uint8_t id) { return id >= 0x03 && id <= 0x06; }

} // namespace

uint8_t Game::RandoShownWorld() const {
    return rando_.inContent ? rando_.slotWorld : R8(Ram::Global_CurrentWorld);
}

int Game::RandoSlotBeingEntered(bool battle) const {
    if (options_.levelMap.size() != Randomizer::Levels(3).size()) {
        return -1;
    }
    return RandoPanelSlot(battle);
}

int Game::RandoPanelSlot(bool battle) const {
    const auto levels = Randomizer::Levels(3);
    if (battle || foreign_ || rando_.inContent) {
        return -1; // (a guest plays the level it is given)
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    if (world >= 0x08 || R8(0x073D + player) != 0) {
        return -1; // the warp zone, or the throne room after a wand
    }
    const uint8_t mapSprite = R8(Ram::Overworld_OWSprIDBeingEntered);
    int slot = -1;
    if (LevelByPosition(mapSprite)) {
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
    return slot;
}

std::optional<Game::MapPanelPeek> Game::MapPanelUnderPlayer() const {
    if (!onMap_ || options_.levelMap.empty() || R8(Ram::Overworld_CurrentProcess) != 0x0D) return std::nullopt;
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    if (world >= 0x08 || R8(Ram::Overworld_Mario_MovementTimer + player) != 0) return std::nullopt;
    // The panel under him, as RandoPanelSlot reads it.
    const uint8_t row = static_cast<uint8_t>(R8(Ram::Overworld_Mario_YPosLo + player) >> 4);
    const uint8_t column = static_cast<uint8_t>((R8(Ram::Overworld_Mario_XPosHi + player) << 4) |
                                                (R8(Ram::Overworld_Mario_XPosLo + player) >> 4));
    const uint16_t id = static_cast<uint16_t>((world << 12) | (row << 8) | column);
    const auto levels = Randomizer::Levels(3);
    MapPanelPeek peek;
    for (size_t i = 0; i < levels.size() && peek.slot < 0; ++i) {
        if (levels[i].id == id) peek.slot = static_cast<int>(i);
    }
    if (peek.slot < 0 || static_cast<size_t>(peek.slot) >= options_.levelMap.size()) return std::nullopt;
    peek.content = options_.levelMap[static_cast<size_t>(peek.slot)];
    // His figure, as CODE_238D3x draws it: X less the map's camera, Y as is.
    const int x = R8(Ram::Overworld_Mario_XPosLo + player) | (R8(Ram::Overworld_Mario_XPosHi + player) << 8);
    peek.screenX = x - (R8(0x0210) | (R8(0x12) << 8));
    peek.screenY = R8(Ram::Overworld_Mario_YPosLo + player);
    return peek;
}

void Game::RandoPickLevel(bool battle) {
    const auto levels = Randomizer::Levels(3);
    const int slot = RandoSlotBeingEntered(battle);
    // (Another game's level, Foreign.cpp's HostForeignLevel, is past the table.)
    if (slot < 0 || options_.levelMap[static_cast<size_t>(slot)] >= levels.size()) {
        return;
    }
    const uint8_t mapSprite = R8(Ram::Overworld_OWSprIDBeingEntered);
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
    // The slot's own fortress lock (a fix, not in the cartridge): a
    // defeated Boom Boom's lock number ($0746, from his spawn row) is looked
    // up in the current world's events (CODE_238652), so another fortress's
    // Boom Boom in this slot opened that fortress's lock number here -- the
    // wrong lock, or none, and the map path shut. His own, from the slot's
    // own sprite list (CODE_29BF84 has just loaded it), goes in at the end.
    {
        // His own area's list, or its second area's (the level header's
        // sprite pointer, bytes 3-5): a fortress's Boom Boom can be past a
        // door or a pipe.
        auto ptr = [&](uint32_t a) { return R8(a) | (R8(a + 1) << 8) | (static_cast<uint32_t>(R8(a + 2)) << 16); };
        rando_.slotLock = BoomBoomLock(ptr(Ram::Level_SpriteDataPtrLo));
        if (rando_.slotLock == 0) rando_.slotLock = BoomBoomLock(ptr(ptr(Ram::Level_LevelDataPtrLo) + 3));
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
    rando_.slotWorld = R8(Ram::Global_CurrentWorld);
    W8(Ram::Global_CurrentWorld, content.world);
}

void Game::RandoLeaveLevel() {
    RandoForgetGuestBanks();
    GuestForget();
    if (!rando_.inContent) {
        return;
    }
    W8(Ram::Global_CurrentWorld, rando_.slotWorld);
    if (R8(0x0746) != 0 && rando_.slotLock != 0) {
        W8(0x0746, rando_.slotLock); // the slot's own lock (RandoPickLevel)
    }
    rando_.inContent = false;
}

uint8_t Game::BoomBoomLock(uint32_t list) const {
    // A sprite list: a header byte, then ID / column / row entries to $FF.
    // Boom Boom ($4B, flying $4C) keeps his spawn's Y high byte -- row >> 4
    // -- as his lock number ($4D, SMB3_NorSprXXX_BoomBoom_Status01_Main).
    for (uint32_t e = list + 1; e < list + 1 + 3 * 96 && R8(e) != 0xFF; e += 3) {
        const uint8_t id = R8(e);
        if (id == 0x4B || id == 0x4C) return static_cast<uint8_t>(R8(e + 2) >> 4);
    }
    return 0;
}

// --- The check catalogue (Randomizer/Checks.h) --------------------------------
//
// A level's check is named by its own map panel, however it was reached: the
// content's, in a shuffled slot. CODE_2086FB notes the panel before
// RandoPickLevel moves anything, and CODE_208F7C reports a level panel left
// with $0713 clear (not a death: a goal, a wand, Bowser, any exit). A Hammer
// Bros battle is the Bro's: its world and map-sprite slot, which the world's
// tables fix when the world starts (CODE_29A700), wherever it has wandered. A Toad
// house's chests report as CODE_23DD8F opens them (LevelEngine::ToadHouse,
// in RunLevelEngine).

void Game::CheckEnterLevel(bool battle) {
    checkPanel_ = 0;
    checkMapSprite_ = 0;
    checkWhiteHouse_ = 0;
    chestPanel_ = 0;
    if (!battle && LevelByPosition(R8(Ram::Overworld_OWSprIDBeingEntered))) {
        // The counted box's multi-game chests (ChestGuestItem): the house's
        // panel, read here because the level clears the map's position.
        const uint8_t p = R8(Ram::Level_Player_CurrentCharacter);
        const uint8_t xHi = R8(Ram::Overworld_Mario_XPosHi + p), xLo = R8(Ram::Overworld_Mario_XPosLo + p);
        chestPanel_ = static_cast<uint16_t>((R8(Ram::Global_CurrentWorld) << 12) | ((R8(Ram::Overworld_Mario_YPosLo + p) >> 4) << 8) |
                                            static_cast<uint8_t>((xHi << 4) | (xLo >> 4)));
    }
    if (battle || (!options_.reportChecks && !options_.toadHouseAllChests)) {
        return;
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    if (world >= 0x08 || R8(0x073D + player) != 0) {
        return; // the warp zone, or the throne room after a wand
    }
    const auto levels = Randomizer::Levels(3);
    const uint8_t mapSprite = R8(Ram::Overworld_OWSprIDBeingEntered);
    uint16_t panel = 0;
    if (LevelByPosition(mapSprite)) {
        const uint8_t yPos = R8(Ram::Overworld_Mario_YPosLo + player);
        const uint8_t xHi = R8(Ram::Overworld_Mario_XPosHi + player), xLo = R8(Ram::Overworld_Mario_XPosLo + player);
        panel = static_cast<uint16_t>((world << 12) | ((yPos >> 4) << 8) | static_cast<uint8_t>((xHi << 4) | (xLo >> 4)));
        if (BattleMapSprite(mapSprite)) {
            // The Bro itself, by its slot: the slot CODE_29B8F3 matched, the
            // one of this ID standing where the player is.
            for (uint8_t s = 0; s < 9; ++s) {
                if (R8(Ram::Overworld_OWSpr_SpriteID + s) == mapSprite && R8(Ram::Overworld_OWSpr_InitialYPosLo + s) == yPos &&
                    R8(Ram::Overworld_OWSpr_InitialXPosHi + s) == xHi && R8(Ram::Overworld_OWSpr_InitialXPosLo + s) == xLo) {
                    checkMapSprite_ = static_cast<uint8_t>(s + 1);
                    break;
                }
            }
        }
    } else if (mapSprite == kAirshipMapSprite) {
        for (const Randomizer::LevelEntry& e : levels) {
            if (e.world == world && e.kind == Randomizer::LevelKind::WorldBoss) panel = e.id;
        }
    } else if (mapSprite == kWhiteHouseMapSprite) {
        // The white Toad house: the level whose coins raised it (CheckLeaveLevel).
        checkWhiteHouse_ = whiteHouseEarnedBy_;
        return;
    }
    // A shuffled slot plays another panel's level: that panel is the check.
    // Not in a detour (another game's slot played here): the panel is the
    // level it was given, which plays as itself (RandoPanelSlot). Run
    // through SMB3's own map, the check was whatever SMB3's shuffle dealt
    // that panel -- SMB2's 1-2 holding 4-6 reported another level's clear,
    // and 4-6's never (a tester's report, 2026-10-22).
    if (options_.levelMap.size() == levels.size() && !foreign_ && !rando_.inContent) {
        for (size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].id == panel && options_.levelMap[i] < levels.size()) {
                panel = levels[options_.levelMap[i]].id;
                break;
            }
        }
    }
    checkPanel_ = panel;
}

// The panel the player stands on, before the level shuffle names its
// content (CheckEnterLevel's reading of the map), against the access; the
// warp zone's pipes against the worlds (CODE_29BF84 put the pipe's world in
// $042A). What is not a level panel -- a Toad house, a spade game, a Hammer
// Bro -- is the world's, which the player is already in.
bool Game::RandoPanelLocked(bool battle) const {
    if (battle || foreign_ || (options_.slotAccess.empty() && options_.worldAccess.empty())) {
        return false;
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    if (world == 0x08) {
        const uint8_t to = R8(0x042A);
        return to < options_.worldAccess.size() && !options_.worldAccess[to];
    }
    const auto levels = Randomizer::Levels(3);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    const uint8_t mapSprite = R8(Ram::Overworld_OWSprIDBeingEntered);
    uint16_t panel = 0;
    if (LevelByPosition(mapSprite) && !BattleMapSprite(mapSprite)) {
        const uint8_t yPos = R8(Ram::Overworld_Mario_YPosLo + player);
        const uint8_t xHi = R8(Ram::Overworld_Mario_XPosHi + player), xLo = R8(Ram::Overworld_Mario_XPosLo + player);
        panel = static_cast<uint16_t>((world << 12) | ((yPos >> 4) << 8) | static_cast<uint8_t>((xHi << 4) | (xLo >> 4)));
    } else if (mapSprite == kAirshipMapSprite) {
        for (const Randomizer::LevelEntry& e : levels) {
            if (e.world == world && e.kind == Randomizer::LevelKind::WorldBoss) panel = e.id;
        }
    }
    for (size_t i = 0; i < levels.size(); ++i) {
        if (levels[i].id == panel) return i < options_.slotAccess.size() && !options_.slotAccess[i];
    }
    return false;
}

void Game::CheckLeaveLevel() {
    // A clear of a level whose $D4 controller asked for the white Toad house
    // ($7E3964 = 1, reset at every level's start): the house the map may now
    // raise is this level's.
    const bool whiteHouseLevel = R8(0x0713) == 0 && R8(0x7E3964) == 0x01 && checkPanel_ != 0;
    if (whiteHouseLevel) {
        whiteHouseEarnedBy_ = checkPanel_;
    }
    if (options_.reportChecks && R8(0x0713) == 0) {
        if (checkMapSprite_ != 0) {
            checks_.push_back(Randomizer::Smb3BattleLocation(static_cast<uint8_t>(checkPanel_ >> 12),
                                                             static_cast<uint8_t>(checkMapSprite_ - 1)));
        } else if (Randomizer::Smb3LevelPanel(checkPanel_)) {
            checks_.push_back(Randomizer::Smb3LevelClearLocation(checkPanel_));
        }
        // Not in the cartridge: the white house's check is earned here, when
        // its condition is met (CODE_29B22C's: the level's coins, $7E3966, at
        // least its $D4 controller's count, $7E3965) -- not when its chest
        // opens, which a level played away from its own world could never
        // reach (docs/AP1_PLAN.md §10.2).
        if (whiteHouseLevel && R8(0x7E3966) >= R8(0x7E3965)) {
            const uint32_t id = Randomizer::Smb3WhiteHouseLocation(checkPanel_);
            if (Randomizer::IsLocation(id)) checks_.push_back(id);
        }
    }
    checkPanel_ = 0;
    checkMapSprite_ = 0;
}

// Not in the cartridge (Options::whiteHousesEarned): a white Toad house the
// file earned, raised as CODE_29B22C raises one -- the next free map-sprite
// slot from 2, sprite $0A on the panel, $7E3970 counted -- on the panel that
// holds its trigger level in this world's map: the level shuffle's slot for
// it, or its own panel when no SMB3 slot holds it (another game's does). Only
// while this world has raised none ($7E3970, cleared when a world starts), so
// a house raised the cartridge's own way is never doubled.
void Game::RandoRaiseWhiteHouse() {
    if (options_.whiteHousesEarned.empty() || !options_.toadHouseApItems || foreign_ || R8(0x7E3970) != 0) {
        return;
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const auto levels = Randomizer::Levels(3);
    for (uint16_t trigger : options_.whiteHousesEarned) {
        uint16_t panel = trigger;
        if (options_.levelMap.size() == levels.size()) {
            for (size_t i = 0; i < levels.size(); ++i) {
                if (options_.levelMap[i] < levels.size() && levels[options_.levelMap[i]].id == trigger) {
                    panel = levels[i].id;
                    break;
                }
            }
        }
        if ((panel >> 12) != world) {
            continue;
        }
        // Not on the panel the player stands on: back from the level that
        // just earned it, process 7 (CODE_29AF05) takes the map sprite under
        // him for the one he fought and removes it -- and $7E3970, set here,
        // would keep CODE_29B22C from raising it beside the panel as the
        // cartridge does. Raise nothing then: the cartridge's own house comes
        // at process 9, and on a map loaded with him on the panel this one
        // waits for the next load, once he has moved on.
        {
            const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 0x01;
            const uint8_t yPos = R8(Ram::Overworld_Mario_YPosLo + player);
            const uint8_t xHi = R8(Ram::Overworld_Mario_XPosHi + player), xLo = R8(Ram::Overworld_Mario_XPosLo + player);
            const uint16_t under = static_cast<uint16_t>((world << 12) | ((yPos >> 4) << 8) | static_cast<uint8_t>((xHi << 4) | (xLo >> 4)));
            if (under == panel) return;
        }
        uint8_t slot = 2;
        while (slot < 9 && R8(Ram::Overworld_OWSpr_SpriteID + slot) != 0) ++slot;
        if (slot >= 9) {
            return; // no free map sprite: the cartridge's own search would run off the table
        }
        const uint8_t row = static_cast<uint8_t>((panel >> 8) & 0x0F), column = static_cast<uint8_t>(panel);
        W8(Ram::Overworld_OWSpr_SpriteID + slot, kWhiteHouseMapSprite);
        W8(Ram::Overworld_OWSpr_InitialYPosLo + slot, static_cast<uint8_t>(row << 4));
        W8(Ram::Overworld_OWSpr_YPosLo + slot, static_cast<uint8_t>(row << 4));
        W8(Ram::Overworld_OWSpr_InitialXPosHi + slot, static_cast<uint8_t>(column >> 4));
        W8(Ram::Overworld_OWSpr_XPosHi + slot, static_cast<uint8_t>(column >> 4));
        W8(Ram::Overworld_OWSpr_InitialXPosLo + slot, static_cast<uint8_t>(column << 4));
        W8(Ram::Overworld_OWSpr_XPosLo + slot, static_cast<uint8_t>(column << 4));
        W8(0x7E3970, static_cast<uint8_t>(R8(0x7E3970) + 1));
        whiteHouseEarnedBy_ = trigger; // its chest is this house's location (CheckEnterLevel)
        return;
    }
}

// --- Archipelago's items that act once (docs/AP1_PLAN.md §6) ------------------------
//
// On the map with the box closed. A tier granted goes to both players'
// power-ups ($0747, $0748: every character of the game, §10.12) when it is
// above theirs (a suit counts above raccoon); a suit or an inventory item
// goes in both players' boxes, each in its first empty slot (either full:
// later); a 1-up to the current player, capped at 99.
// --- DeathLink's kill (docs/AP1_PLAN.md §7) --------------------------------------
//
// The player in control in a real level: not dying or done ($BF, $14, $0713),
// no pipe or door move, exit, freeze, end-card walk, size change, puff,
// airship boarding or wand grab, the world not stopped, not paused, and not a
// Toad house or bonus room (tileset 7) or a spade game or duel ($0F up) --
// the tests CODE_23C0E9's own controls and the pause menu make.
bool Game::PlayerUnderControl() const {
    return R8(Ram::Level_Player_DeathState) == 0 && R8(0x14) == 0 && R8(0x0713) == 0 && R8(0x0414) == 0 &&
           R8(0x0571) == 0 && R8(Ram::Level_Player_FreezePlayerTimer) == 0 &&
           R8(Ram::Level_Player_GoalWalkAnimationTimer) == 0 && R8(Ram::Level_Player_SizeChangeAnimationTimer) == 0 &&
           R8(Ram::Level_Player_SmokePuffAnimationTimer) == 0 && R8(Ram::Level_Player_BoardAirshipAnimationState) == 0 &&
           R8(0x07BE) < 0x03 && R8(0x9C) == 0 && R8(Ram::Level_Player_DisableControlsTimer) == 0 &&
           R8(Ram::Level_PauseMenuStatus) == 0 && R8(0x037A) == 0;
}

bool Game::DeathLinkCanKill() {
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    return PlayerUnderControl() && tileset != 0x07 && tileset < 0x0F && guestPlayer_ == nullptr;
}

void Game::RestockBoxItems() {
    if (options_.countedBox) return; // (the counted box shows them itself: Inventory.cpp)
    if (options_.restock == 0 || R8(Ram::Global_ReserveBoxState) != 0 || R8(Ram::Global_OpenReserveBoxFlag) != 0) {
        return; // (the box open, or an item being used: after it)
    }
    for (uint16_t id : Randomizer::kSmb3Reusable) {
        if ((options_.restock & (1u << id)) == 0) continue;
        for (uint8_t p = 0; p < 2; ++p) {
            const uint32_t box = IndividualPlayerData::ReserveSlots(p);
            int free = -1;
            bool has = false;
            for (uint32_t s = 0; s < 0x1C; ++s) {
                const uint8_t item = R8(box + s);
                has = has || item == id;
                if (item == 0 && free < 0) free = static_cast<int>(s);
            }
            if (!has && free >= 0) W8(box + static_cast<uint32_t>(free), static_cast<uint8_t>(id));
        }
    }
}

bool Game::KillForDeathLink() {
    if (std::exchange(deathLinkApplied_, false)) {
        return true;
    }
    if (levelFrame_ && DeathLinkCanKill()) {
        deathLinkPending_ = true; // the loop does it, on the fiber, at its next frame
    }
    return false;
}

bool Game::ApplyArchipelagoItem(uint32_t item) {
    if (!onMap_ || R8(Ram::Global_ReserveBoxState) != 0 || R8(Ram::Global_OpenReserveBoxFlag) != 0) {
        return false;
    }
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 0x01;
    // A suit or the P-wing goes in both players' boxes (every character of
    // the game, §10.12), once both have room.
    auto addToBox = [&](uint8_t id) {
        int free[2] = {-1, -1};
        for (uint8_t p = 0; p < 2; ++p) {
            const uint32_t box = IndividualPlayerData::ReserveSlots(p);
            for (uint32_t s = 0; s < 0x1C && free[p] < 0; ++s) {
                if (R8(box + s) == 0) free[p] = static_cast<int>(s);
            }
        }
        if (free[0] < 0 || free[1] < 0) return false;
        for (uint8_t p = 0; p < 2; ++p) W8(IndividualPlayerData::ReserveSlots(p) + static_cast<uint32_t>(free[p]), id);
        W8(Ram::Global_SoundCh1, 0x0A); // Sound0060_GetPowerup
        return true;
    };
    switch (Randomizer::ItemKindOf(item)) {
        case Randomizer::ItemKind::Suit:
            return addToBox(static_cast<uint8_t>(0x04 + Randomizer::ItemArg(item))); // frog 4, tanooki 5, hammer 6
        case Randomizer::ItemKind::InventoryItem:
            // A reusable one (the P-Wing, the Hammer, the Warp Whistle) is the
            // restock's alone (RestockBoxItems, Options::restock): put in here
            // too, the box held two.
            for (uint16_t reusable : Randomizer::kSmb3Reusable) {
                if (Randomizer::ItemArg(item) == reusable) return true;
            }
            return addToBox(static_cast<uint8_t>(Randomizer::ItemArg(item)));
        case Randomizer::ItemKind::Coins: {
            // Into $0422, which CODE_29E6E0 pays out (a life at 100) on the map
            // as in a level.
            const unsigned coins = R8(Ram::Global_CoinsToGive) + Randomizer::ItemArg(item);
            W8(Ram::Global_CoinsToGive, static_cast<uint8_t>(coins > 0xFF ? 0xFF : coins));
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
            return true;
        }
        case Randomizer::ItemKind::OneUp: {
            const uint8_t lives = R8(Ram::Level_Player_MariosLives + player);
            W8(Ram::Level_Player_MariosLives + player, static_cast<uint8_t>(lives < 0x63 ? lives + 1 : 0x63));
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up));
            return true;
        }
        default:
            return true;
    }
}

void Game::AnswerBoxOffer(bool use) {
    if (!boxOffer_.pending) return;
    boxOfferAnswer_ = use ? 1 : 2;
    padMutedUntilRelease_ = true;
}

void Game::ReportPickupHits(const std::vector<uint32_t>& hits) {
    // The engine's hits (LevelEngine::SetPickupHits): each tile's cell in
    // the area it is in, the area by its level data's scanned number.
    const int area = Randomizer::Smb3AreaIndex(pickupAreaData_);
    if (area < 0) return;
    for (uint32_t hit : hits) {
        const int x = static_cast<int>(hit & 0xFFF) << 4, y = static_cast<int>((hit >> 12) & 0xFFF) << 4;
        const bool giant = (hit >> 28) == LevelEngine::kPickupGiantBlock;
        const auto kind = giant ? Randomizer::CheckKind::Block : static_cast<Randomizer::CheckKind>(hit >> 28);
        const uint16_t position = static_cast<uint16_t>((GuestLevelTileAddress(x, y) - 0x2000) & 0x7FFF);
        checks_.push_back(Randomizer::PickupLocation(3, kind, static_cast<uint8_t>(area), position, giant));
    }
}

bool Game::ToadHouseChestClosed(void* context, int chest) {
    // A closed chest keeps its lid's top-left tile, $81 (DATA_258F52's
    // first); opening one changes the lid (CODE_20E81B's block change). The
    // room's chests stand in its thirds as the chest pick reads them.
    const Game& game = *static_cast<const Game*>(context);
    if (game.R8(Ram::Global_TilesetFromHeader) != 0x07) {
        return false;
    }
    static constexpr int kThirdStart[4] = {0x00, 0x60, 0x90, 0x100};
    const int from = chest < 0 ? 0x00 : kThirdStart[chest];
    const int to = chest < 0 ? 0x100 : kThirdStart[chest + 1];
    for (int y = 0; y < 0x1B0; y += 0x10) {
        for (int x = from & ~0x0F; x < to; x += 0x10) {
            if (game.GuestLevelTile(x, y) == 0x81) return true;
        }
    }
    return false;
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

// What a sprite can turn into, which needs its tiles as much as it does: a
// stomped Paratroopa or Paragoomba (DATA_288438, the ID when its flags byte is
// $08: CODE_27994C), the Chain Chomp breaking free ($4F, CODE_22CD16) and the
// Fire Chomp's end (CODE_28E86A: it explodes as the wind-up Bob-omb, $55).
constexpr uint32_t kDATA_288438 = 0x288438;
constexpr uint8_t kChainChomp = 0x89, kFreeChainChomp = 0x4F;
constexpr uint8_t kFireChomp = 0x58, kWindupBobOmb = 0x55;

// DATA_21B0FB: a sprite's tile-detect set in its high nibble. Set 2 is a
// 32-pixel-tall sprite (the Bros, the giant Koopas and Goomba), which a
// level's list places a row higher than a 16-pixel one on the same ground:
// its floor probe is 32 pixels down, not 16.
constexpr uint32_t kDATA_21B0FB = 0x21B0FB;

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
        // A tall enemy dealt a short one's entry would spawn a tile into the
        // floor and land there (CODE_278B67 keeps the row it lands in); a
        // short one in a tall one's entry would drop a row. The entry's third
        // byte is the row.
        auto tall = [this](uint8_t e) { return (R8(kDATA_21B0FB + e) >> 4) == 0x2; };
        const int rows = static_cast<int>(tall(chosen)) - static_cast<int>(tall(id));
        const uint8_t row = R8(Ram::Level_SpriteListData + y + 2);
        if ((rows > 0 && row > 0) || (rows < 0 && row < 0xFF)) {
            W8(Ram::Level_SpriteListData + y + 2, static_cast<uint8_t>(row - rows));
        }
        if (Randomizer::EnemyClassOf(3, chosen) != Randomizer::EnemyClass::Kept) {
            randoGfx_.bankFor[chosen] = RandoGuestBankFor(chosen, setting);
            // What it can turn into needs its tiles too. An ID no level's
            // list names (the free Chain Chomp) has no home of its own: it
            // takes the bank of the sprite it came from.
            uint8_t becomes = 0;
            if ((R8(kDATA_288438 + 3u * chosen + 1) & 0xF8) == 0x08) becomes = R8(kDATA_288438 + 3u * chosen);
            if (chosen == kChainChomp) becomes = kFreeChainChomp;
            if (chosen == kFireChomp) becomes = kWindupBobOmb;
            if (becomes != 0 && randoGfx_.bankFor[becomes] == 0) {
                randoGfx_.bankFor[becomes] =
                    randoGfx_.homes[becomes] != 0 ? RandoGuestBankFor(becomes, setting) : randoGfx_.bankFor[chosen];
            }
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
    // Not in the cartridge: a pack reskin's skinned sprite (E9 step 4), by
    // the normal slot's sprite ID.
    if (bank == 0 && kind == 0 && game.reskin_ && !game.reskin_->objPages.empty() &&
        game.R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0) {
        if (const uint8_t page = game.reskin_->spriteSkins[game.R8(Ram::Level_NorSpr_SpriteID + slot)]; page != 0) {
            bank = static_cast<uint8_t>(game.reskin_->ObjPageBank(page));
        }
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
    if (kind == 0 && game.options_.itemClasses) game.GiantBlockSlotTint(slot);
}

void Game::GiantBlockSlotTint(uint8_t slot) {
    if (giantTintFrame_ != frameCount_) { // this frame's sprite pass: last frame's entries are gone
        giantTintFrame_ = frameCount_;
        giantTintClass_.fill(0);
    }
    const uint8_t id = R8(Ram::Level_NorSpr_SpriteID + slot);
    if (id < 0x94 || id > 0x9A || R8(Ram::Level_NorSpr_CurrentStatus + slot) == 0) return;
    const int area = Randomizer::Smb3AreaIndex(pickupAreaData_);
    if (area < 0) return;
    // Its check, as the hit names it (LevelEngine::PickupHitSprite): the cell
    // of its position, Y rounded (Status01 lifts it a pixel).
    const int x = (R8(Ram::Level_NorSpr_XPosHi + slot) << 8) | R8(Ram::Level_NorSpr_XPosLo + slot);
    const int y = ((R8(Ram::Level_NorSpr_YPosHi + slot) << 8) | R8(Ram::Level_NorSpr_YPosLo + slot)) + 8;
    const uint16_t position = static_cast<uint16_t>((GuestLevelTileAddress(x & ~0x0F, y & ~0x0F) - 0x2000) & 0x7FFF);
    const Randomizer::ItemClass c =
        options_.itemClasses(Randomizer::PickupLocation(3, Randomizer::CheckKind::Block, static_cast<uint8_t>(area), position, true));
    if (c == Randomizer::ItemClass::None) return;
    for (uint32_t e = 0; e < 128; ++e) {
        for (uint32_t b = 0; b < 4; ++b) {
            if (R8(OAMBuffer::Base + e * 4 + b) != randoGfx_.oamBefore[e * 4 + b]) {
                giantTintClass_[e] = static_cast<uint8_t>(c);
                break;
            }
        }
    }
}

void Game::RandoSendGuestTags() {
    std::array<uint8_t, 128> tags{};
    std::array<bool, 16> used{};
    bool any = false;
    if (!options_.enemyMap.empty()) {
        tags = randoGfx_.tags;
        for (uint8_t t : randoGfx_.tags) {
            if (t != 0 && t < used.size() && randoGfx_.bankHome[t] != 0) {
                used[t] = true;
                any = true;
            }
        }
    }
    if (reskin_ && !reskin_->objPages.empty()) {
        // A pack reskin's skinned sprites (E9 step 4): their tags, and their
        // pages built for this OBSEL.
        const uint8_t obsel = ppu_.DebugBG().obsel;
        if (skinPagesFor_ != reskin_.get() || skinObsel_ != obsel) {
            Games::InstallObjPages(ppu_, *reskin_, obsel);
            skinPagesFor_ = reskin_.get();
            skinObsel_ = obsel;
        }
        for (size_t e = 0; e < tags.size(); ++e) {
            if (randoGfx_.tags[e] >= Games::kPackBankFirst) {
                tags[e] = randoGfx_.tags[e];
                any = true;
            }
        }
    }
    if (apIconDrawn_) {
        // Archipelago's chest icon (LevelEngine::ApChestItem): OAM 0-8 from
        // a bank of this frame's VRAM and sprite colours with the icon's
        // characters and its class colour over them.
        std::vector<uint8_t> vram(ppu_.DebugVRAM(), ppu_.DebugVRAM() + 0x10000);
        std::vector<uint8_t> colors(ppu_.DebugCGRAM() + 0x100, ppu_.DebugCGRAM() + 0x200);
        const uint8_t obsel = ppu_.DebugBG().obsel;
        Randomizer::WriteApIconTiles(vram.data(), static_cast<uint16_t>((obsel & 0x07) * 0x2000), LevelEngine::kApIconTile);
        Randomizer::WriteApIconColors(colors.data(), (LevelEngine::kApIconAttr >> 1) & 0x07, apIconClass_);
        ppu_.SetGuestBank(kApIconBank, vram.data(), colors.data());
        for (int e = 0; e < LevelEngine::kApIconEntries; ++e) tags[static_cast<size_t>(e)] = kApIconBank;
        any = true;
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
    ppu_.SetObjGuestTags(tags);
    randoGfx_.live = true;
}

void Game::RandoForgetGuestBanks() {
    randoGfx_.bankFor.fill(0);
    randoGfx_.bankHome.fill(0);
}

// Archipelago's item-class colours (Randomizer/CheckTints.h) on the coins
// and blocks of the area being played, and on a Toad house's closed
// chests, from a level's first frame until it is left. BG1 is a 64x64 map at
// VRAM $0000 (BG1SC $03) that holds level pixel (x, y) at map pixel
// (x mod 512, y mod 512) in horizontal and vertical levels alike. A pickup
// is tinted while it is on screen and its cell still holds the tile the
// scan found (a coin taken or a block hit changes it), or, for a coin, the
// coin a frozen one thaws into ($40).
void Game::UpdateCheckTints() {
    if (options_.itemClasses && tintInLevel_) {
        const int cameraX = R8(0x0211) * 256 + R8(0x0210), cameraY = R8(0x0217) * 256 + R8(0x0216);
        const bool vertical = R8(Ram::Level_IsVerticalLevelFlag) != 0;
        // Only the rows above the status bar (its raster split blanks rows
        // 192-193 and draws the bar from BG1's own map below them): a cell
        // further down would tint the bar's words, the level's map wrapping
        // onto them (as ReskinTags.cpp's tagger).
        auto onScreen = [&](int x, int y) {
            return x - cameraX >= -16 && x - cameraX < 256 && y - cameraY >= -16 && y - cameraY < 192;
        };
        auto add = [&](int x, int y, Randomizer::ItemClass c) {
            checkTints_.AddMetatile(ppu_, 0, (x & 0x1FF) >> 3, (y & 0x1FF) >> 3, c);
        };
        if (const int area = Randomizer::Smb3AreaIndex(pickupAreaData_); area >= 0) {
            for (const Randomizer::Pickup& pk : Randomizer::PickupsInArea(3, static_cast<uint8_t>(area), false)) {
                const int k = pk.position;
                const int x = vertical ? (k & 0x0F) * 16 : (k / 0x1B0) * 256 + ((k % 0x1B0) & 0x0F) * 16;
                const int y = vertical ? (k >> 4) * 16 : ((k % 0x1B0) >> 4) * 16;
                if (!onScreen(x, y)) {
                    continue;
                }
                const uint8_t tile = GuestLevelTile(x, y);
                if (tile != pk.tile && !(pk.kind == Randomizer::CheckKind::Coin && tile == 0x40)) {
                    continue;
                }
                add(x, y, options_.itemClasses(pk.Id()));
            }
        }
        // A Toad house's chests: each closed one is its lid's $81 $82 over
        // $83 $84 (DATA_258F52), in the third of the room the chest pick
        // reads (ToadHouseChestClosed).
        if (R8(Ram::Global_TilesetFromHeader) == 0x07 && (checkWhiteHouse_ != 0 || checkPanel_ != 0)) {
            for (int y = 0; y < 0x1B0; y += 0x10) {
                for (int x = 0; x < 0x100; x += 0x10) {
                    if (!onScreen(x, y) || GuestLevelTile(x, y) != 0x81) continue;
                    const uint8_t chest = static_cast<uint8_t>(x < 0x60 ? 0 : x < 0x90 ? 1 : 2);
                    const uint32_t id = checkWhiteHouse_ != 0 ? Randomizer::Smb3WhiteHouseLocation(checkWhiteHouse_)
                                                              : Randomizer::Smb3ChestLocation(checkPanel_, chest);
                    const Randomizer::ItemClass c = options_.itemClasses(id);
                    add(x, y, c);
                    add(x + 16, y, c);
                    add(x, y + 16, c);
                    add(x + 16, y + 16, c);
                }
            }
        }
    }
    checkTints_.Commit(ppu_);
    // The giant ?-blocks (sprites): OBJ tints on the entries their slots drew,
    // every colour of the block's own but the dark outline and "?".
    std::array<Soup::PPU::ObjTint, 128> tints{};
    bool any = false;
    if (options_.itemClasses && tintInLevel_) {
        const uint8_t* cgram = ppu_.DebugCGRAM();
        for (uint32_t e = 0; e < 128; ++e) {
            if (giantTintClass_[e] == 0) continue;
            const uint8_t palette = static_cast<uint8_t>((R8(OAMBuffer::Base + e * 4 + 3) >> 1) & 0x07);
            uint16_t bright = 0;
            for (int n = 1; n < 16; ++n) {
                const int i = (128 + palette * 16 + n) * 2;
                const int word = cgram[i] | (cgram[i + 1] << 8);
                if ((word & 0x1F) + ((word >> 5) & 0x1F) + ((word >> 10) & 0x1F) >= 24) bright = static_cast<uint16_t>(bright | (1u << n));
            }
            tints[e] = {giantTintClass_[e], bright != 0 ? bright : static_cast<uint16_t>(0xFFFE)};
            any = true;
        }
    } else {
        giantTintClass_.fill(0);
    }
    if (any) {
        Randomizer::CheckTints::SetColors(ppu_);
        ppu_.SetObjTints(tints);
        objTintsSent_ = true;
    } else if (std::exchange(objTintsSent_, false)) {
        ppu_.ClearObjTints();
    }
}

// --- Characters (R4 unit 6, plan §6) --------------------------------------------
//
// SMB3's own levels in a randomized file. The map is player 1's, as ever; his
// power-up ($0747) is his profile's, reported as each level starts (and when
// the game is left). A slot whose character is the other brother plays as
// him in looks only -- SMB3's Mario and Luigi play alike -- over player 1's
// lives, cards and score, which the map's tables keep per player: his
// graphics, palette, status-bar letter and loading card (lookCharacter_, the
// register machines' LdaLook), and his own profile's power-up in $0747 for the
// level, player 1's put back after it.

uint8_t Game::LookCharacter() const {
    return lookCharacter_ >= 0 ? static_cast<uint8_t>(lookCharacter_) : static_cast<uint8_t>(R8(Ram::Level_Player_CurrentCharacter) & 1);
}

void Game::RandoCharacterAtLevelStart(int slot) {
    lookCharacter_ = -1;
    // This level's guest player (R6.4): the slot's, unless a detour's.
    if (!foreign_) {
        slotGuest_ = slot >= 0 && static_cast<size_t>(slot) < options_.slotGuests.size() ? options_.slotGuests[static_cast<size_t>(slot)] : int8_t{-1};
    }
    if (!options_.characterProfiles || foreign_ || R8(Ram::Global_TwoPlayerGameFlag) >= 2) {
        return;
    }
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 1;
    if (!profileLoaded_) {
        // The session's first level: player 1 starts it with his profile's
        // power-up, as he left it (in this game or as a guest in another).
        const uint8_t powerUp = options_.powerUps[player];
        W8(0x0747 + player, powerUp > 6 ? 0x00 : powerUp);
        profileLoaded_ = true;
    } else {
        profileReports_.push_back({player, R8(0x0747 + player)});
    }
    if (slot < 0 || static_cast<size_t>(slot) >= options_.slotCharacters.size()) {
        return;
    }
    const uint8_t want = options_.slotCharacters[static_cast<size_t>(slot)] == 1 ? 0x01 : 0x00;
    if (want == player) {
        return;
    }
    playerPowerUpStash_ = R8(0x0747 + player);
    const uint8_t powerUp = options_.powerUps[want];
    W8(0x0747 + player, powerUp > 6 ? 0x00 : powerUp); // CODE_23C0CD copies it into $BB
    lookCharacter_ = static_cast<int8_t>(want);
}

void Game::RandoCharacterAtLevelEnd() {
    if (lookCharacter_ < 0) {
        return;
    }
    // CODE_208F17 has copied $BB back (a death has left it small).
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter) & 1;
    profileReports_.push_back({static_cast<uint8_t>(lookCharacter_), R8(0x0747 + player)});
    W8(0x0747 + player, playerPowerUpStash_);
    lookCharacter_ = -1;
}

// --- The pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md) --------------------------

bool Game::PauseMenuOpen() const {
    // A level's pause menu (not the map's, which the carousel leaves alone,
    // nor the world-select one) in its menu state: CODE_29EBF7's 2,
    // CODE_29EC39, which reads the pad.
    return !onMap_ && R8(Ram::Level_PauseMenuStatus) == 0x02 && R8(0x037A) != 0 &&
           R8(Ram::WorldRollcall_OpenPauseMenuFlag) == 0;
}

Randomizer::PausePlayer Game::PauseNativePlayer() const {
    Randomizer::PausePlayer p;
    p.game = 3;
    p.character = static_cast<uint8_t>(R8(Ram::Level_Player_CurrentCharacter) & 0x01);
    p.powerUp = std::min<uint8_t>(R8(Ram::Level_Player_CurrentPowerUp), 0x06);
    p.star = R8(Ram::Level_Player_StarPowerTimer) != 0;
    return p;
}

bool Game::ApplyPauseItem(uint16_t kind) {
    // As KillForDeathLink: asked here, done by the level loop on the fiber
    // at its next clean frame (DoPauseItem), true on the call after.
    if (std::exchange(pauseItemApplied_, false)) {
        return true;
    }
    if (levelFrame_ && PlayerUnderControl()) {
        pauseItemPending_ = kind;
    }
    return false;
}

void Game::DoPauseItem() {
    const uint16_t kind = std::exchange(pauseItemPending_, 0);
    if (kind == 0 || !PlayerUnderControl()) {
        return;
    }
    const uint8_t item = Randomizer::InventoryKindItem(kind);
    if (guestPlayer_ != nullptr) {
        // His own game's item, by his own game's code.
        if (item == Randomizer::kInventoryStarman) {
            guestPlayer_->Give(Guest::Item::Star);
        } else if (Randomizer::InventoryKindGame(kind) == 2) {
            guestPlayer_->Give(Guest::Item::Mushroom);
        } else {
            guestPlayer_->SetPowerUp(static_cast<uint8_t>(Randomizer::PauseUsePowerUp(kind)));
        }
    } else if (item == Randomizer::kInventoryStarman) {
        // As a Starman is touched (CODE_288D47), with Archipelago's time.
        if (R8(Ram::Level_PSwitchTimer) == 0) W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_HaveStar));
        W8(Ram::Level_Player_StarPowerTimer, options_.starTime >= 0 ? static_cast<uint8_t>(options_.starTime) : 0xE0);
        W8(0x02C7, 0x00);
        W8(0x02C6, 0x03);
    } else {
        // As a power-up is touched: $0578, the change CODE_23C261 makes next
        // frame ($BB, $0747 and the palette, CODE_23C467), with the pickup's
        // own show -- a Mushroom's grow on small Mario (CODE_288E98, the puff
        // in the shoe), and for the rest the puff and its sound (CODE_288D72;
        // the Leaf's CODE_289295 also ends a statue).
        const uint8_t next = static_cast<uint8_t>(Randomizer::PauseUsePowerUp(kind));
        W8(0x0578, static_cast<uint8_t>(next + 1));
        if (next == 0x01 && R8(Ram::Level_Player_InKuriboShoeFlag) == 0) {
            W8(Ram::Level_Player_SizeChangeAnimationTimer, 0x2F);
        } else {
            W8(Ram::Level_Player_SmokePuffAnimationTimer, 0x17);
            W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_CarryItemToGoal));
            W8(Ram::Level_Player_IsTanookiStatueTimer, 0x00);
        }
    }
    pauseItemApplied_ = true;
}

void Game::PlayPauseSound(PauseSound sound) {
    switch (sound) {
        case PauseSound::Move: W8(Ram::Global_SoundCh3, kPauseSoundCoin); break;
        case PauseSound::Use: W8(Ram::Global_SoundCh1, kPauseSoundGetPowerup); break;
        case PauseSound::Refuse: W8(Ram::Global_SoundCh3, kPauseSoundWrong); break;
    }
}

} // namespace Games::SMB3
