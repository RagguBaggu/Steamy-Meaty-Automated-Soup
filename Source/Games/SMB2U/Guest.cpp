// Guest mode for SMB2U (Games/Guest/Guest.h): its enemies in another
// game's level. The copy of the game this runs in never boots: these put
// its RAM in the state its sprite engine needs, and GuestEngine.cpp writes
// the host's scene into it each frame. Not in the cartridge.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

// UploadSpriteGraphics_CODE_138062's sources and VRAM byte offsets.
constexpr uint32_t kSpriteGlobal1 = 0x19E000, kSpriteGlobal1Size = 0x1000; // word $6000
constexpr uint32_t kSpriteGlobal2 = 0x16C000, kSpriteGlobal2Size = 0x1800; // word $6800
constexpr uint32_t kEnemySetA = 0x138000, kEnemySetABank = 0x13800E;       // word $7400
constexpr uint32_t kEnemySetB = 0x138015, kEnemySetBBank = 0x138023;       // word $7800
constexpr uint32_t kAlbatoss = 0x179000;                                   // word $7C00
// BufferLevelPalette's sprite rows: the fixed rows $90-$CF, a level's $D0
// (level 0's), and the world's $E0-$FF.
constexpr uint32_t kDATA_11BB1C = 0x11BB1C;
constexpr uint32_t kDATA_14B65C = 0x14B65C;
constexpr uint32_t kSpritePalettes = 0x148007, kSpritePalettesHi = 0x148015;
// The collision types a touch from below grabs with no button
// (SpriteCollisionType01: the vegetables, the shell, the bomb).
constexpr uint32_t kCollisionTypes = 0x120B;

} // namespace

void Game::GuestInitialize() {
    // A horizontal level's first sublevel, outside any vase, with the sprite
    // engine past its first frame (CODE_129B00's setup, done here): an empty
    // list at $1B00 and its reads switched off, no generator, no stopwatch.
    W8(Ram::Player_CharacterGFXSet, 0x00);
    LoadCharacterData_CODE_12FA39(); // the hitbox tables and the collision types
    for (uint32_t id = 0x32; id <= 0x37; ++id) W8(kCollisionTypes + id, 0x00);
    W8(Ram::Level_IsHorizontalLevelFlag, 0x01);
    W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, 0x00);
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(0x0534, 0x00);
    W8(0x0628, 0x00);
    W8(Ram::Level_CurrentLevel, 0x01);
    W8(0x04AE, 0x01);
    W8(0xCC, 0x00);
    W8(0xCD, 0x1B);
    W8(0x04B8, 0x01); // Level_DisableReadFromSpriteListTableFlag
    W8(0x6E, 0x01);
    for (uint32_t i = 0; i < 0x100; ++i) W8(0x1B00 + i, 0x00);
    W8(Ram::GenSpr_SpriteID, 0x00);
    W8(0x0500, 0x00);
    W8(0xD8, 0x00);
    W8(0x0585, 0xB6); // the RNG's seed
    // Every buffer screen's flag layer clear: no cell is remapped.
    for (uint32_t i = 0; i < 0x0B * 0xF0; ++i) W8(0x7E9000 + i, 0x00);
}

void Game::GuestBankImage(uint8_t world, std::vector<uint8_t>& vram, std::vector<uint8_t>& objColors) const {
    vram.assign(0x10000, 0x00);
    auto copy = [&](uint32_t source, uint32_t size, uint32_t to) {
        for (uint32_t i = 0; i < size; ++i) vram[to + i] = R8(source + i);
    };
    auto set = [&](uint32_t words, uint32_t banks) {
        return R16(words + world * 2u) | (static_cast<uint32_t>(R8(banks + world)) << 16);
    };
    copy(kSpriteGlobal1, kSpriteGlobal1Size, 0xC000);
    copy(kSpriteGlobal2, kSpriteGlobal2Size, 0xD000);
    copy(set(kEnemySetA, kEnemySetABank), 0x800, 0xE800);
    copy(set(kEnemySetB, kEnemySetBBank), 0x800, 0xF000);
    copy(kAlbatoss, 0x800, 0xF800);
    objColors.assign(0x100, 0x00);
    for (uint32_t i = 0; i < 0x80; ++i) objColors[0x20 + i] = R8(kDATA_11BB1C + i);
    for (uint32_t i = 0; i < 0x20; ++i) objColors[0xA0 + i] = R8(kDATA_14B65C + i);
    const uint32_t palettes = R8(kSpritePalettes + world) | (R8(kSpritePalettesHi + world) << 8) | 0x140000u;
    for (uint32_t i = 0; i < 0x40; ++i) objColors[0xC0 + i] = R8(palettes + i);
}

} // namespace Games::SMB2U
