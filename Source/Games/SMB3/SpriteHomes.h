#pragma once

// SMB3's sprite graphics by level, for GuGFX: which graphics settings each
// enemy is at home in, and the sprite regions and palette rows a setting
// loads. Shared by the enemy shuffle (Randomizer.cpp, an enemy moved away
// from its graphics within SMB3) and the guest engine (GuestEngine.cpp,
// SMB3's enemies in another game). Not in the cartridge.
//
// SMB3 picks its sprite graphics per level: the header's graphics setting
// ($1EBF) chooses six of the eight 64-tile OBJ regions (VRAM $6400-$7BFF;
// $6000 and $7C00 are always the global sets) and sprite palette rows
// $0D/$0E (SMB3_UploadGraphicsFiles_Main, TilesetPalettes_CODE_29CAA0). No
// sprite changes them later.

#include <array>
#include <cstdint>
#include <functional>

namespace Games::SMB3::SpriteHomes {

// A ROM (or RAM) byte at a 24-bit address.
using Reader = std::function<uint8_t(uint32_t)>;

// The throne room's setting replaces every sprite region; no enemy is at
// home there.
constexpr uint8_t kSettingThroneRoom = 0x16;

// Sprite ID -> its home settings (bit n: setting n): those of the levels
// whose lists hold it, found by walking every map panel's level and its
// alternate areas.
std::array<uint64_t, 256> Scan(const Reader& read);

// The six region sources and two palette rows a setting loads (region 5
// by `world` for setting $0A, the Koopa Kids').
struct Graphics {
    uint32_t region[6];
    uint8_t rows[2];
    bool operator==(const Graphics&) const = default;
};
Graphics Of(const Reader& read, uint8_t setting, uint8_t world);

// Of `homes`, the setting to draw an enemy from in a level of `setting`:
// -1 when it needs nothing (no home known, or one with this level's
// graphics), else the home sharing the most regions with this level.
int HomeFor(const Reader& read, uint64_t homes, uint8_t setting, uint8_t world);

// `setting`'s six regions over a 64KB VRAM image and its two rows over 256
// bytes of OBJ colours (CGRAM $80-$FF).
void Overlay(const Reader& read, uint8_t setting, uint8_t* vram, uint8_t* objColors);

// The global sprite graphics every setting shares: regions $6000 and $7C00,
// and rows 8-$0C (CODE_29C82B).
void Globals(const Reader& read, uint8_t* vram, uint8_t* objColors);

// An extended sprite's owner: the enemy whose graphics it is drawn from
// (0: none of the shuffled enemies).
uint8_t ExtendedSpriteOwner(uint8_t ext);

} // namespace Games::SMB3::SpriteHomes
