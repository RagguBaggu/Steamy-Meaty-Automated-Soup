// SMB3's sprite graphics by level, for GuGFX (SpriteHomes.h).

#include "Games/SMB3/SpriteHomes.h"

#include <set>
#include <utility>
#include <vector>

namespace Games::SMB3::SpriteHomes {

namespace {

// CODE_29BF84's tables (bank $21): per world, a 16-bit pointer to the
// panels' Y (and tileset), X, sprite-list and level-data tables.
constexpr uint32_t kPanelYAndTilesetPtrs = 0x21D87D;
constexpr uint32_t kPanelXPtrs = 0x21D88F;
constexpr uint32_t kPanelSpritePtrs = 0x21D8A1;
constexpr uint32_t kPanelLevelPtrs = 0x21D8B3;
// SMB3_LevelData_UnknownSpriteData_27E5ED: the list of world 8's eighteen
// filler panels, the map's path spots that pair 7-7's level with it
// (World8SpritePtrs/World8LevelDataPtrs). No level plays it, so its enemies
// (a Buzzy Beetle among them) are not at home in 7-7's setting, which lacks
// their tiles.
constexpr uint32_t kFillerPanelSprites = 0x27E5ED;

// CODE_20ADCA's six sprite regions: each setting's source word table and
// bank table, and the VRAM byte offset its $800 bytes go to.
struct SpriteRegion {
    uint32_t words, banks;
    uint32_t vram;
};
constexpr SpriteRegion kSpriteRegions[6] = {
    {0x20A909, 0x20A969, 0xC800}, {0x20A999, 0x20A9F9, 0xD000}, {0x20AA29, 0x20AA89, 0xD800},
    {0x20AAB9, 0x20AB19, 0xE000}, {0x20AB49, 0x20ABA9, 0xE800}, {0x20ABD9, 0x20AC39, 0xF000},
};
// Setting $0A (the Koopa Kids' airships) takes region 5 by world instead.
constexpr uint8_t kSettingKoopaKid = 0x0A;
constexpr uint32_t kKoopaKidWords = 0x20AC71, kKoopaKidBanks = 0x20AC69;
// Rows $0D/$0E: DATA_29CA1D's two indices per setting into DATA_29CA84's
// pointers (bank $3C), $20 bytes each, at CGRAM colours $D0 and $E0.
constexpr uint32_t kSpriteRowIndices = 0x29CA1D;
constexpr uint32_t kSpriteRowPointers = 0x29CA84;
constexpr uint32_t kPalettesBank = 0x3C0000;
// The globals: SMB3_Bank3FGraphics_Sprite_Global1/3, and CODE_29C82B's rows
// 8-$0C.
constexpr uint32_t kSpriteGlobal1 = 0x3FB000, kSpriteGlobal3 = 0x3FB800;
constexpr uint32_t kGlobalSpritePalette_Row08To0C = 0x3C8800;
// CODE_20F8A8: the $80 bytes of animated sprite tiles at VRAM $60C0, by
// frame (source high and low bytes), from bank $31.
constexpr uint32_t kDATA_21CA34 = 0x21CA34, kDATA_21CA39 = 0x21CA39;
constexpr uint32_t kAnimatedSpriteTilesBank = 0x310000;

bool RomPointer(uint32_t p) {
    const uint8_t bank = static_cast<uint8_t>(p >> 16);
    return bank >= 0x20 && bank <= 0x3F && (p & 0xFFFF) >= 0x8000;
}

uint16_t R16(const Reader& read, uint32_t a) { return static_cast<uint16_t>(read(a) | (read(a + 1) << 8)); }
uint32_t R24(const Reader& read, uint32_t a) { return R16(read, a) | (static_cast<uint32_t>(read(a + 2)) << 16); }

} // namespace

std::array<uint64_t, 256> Scan(const Reader& read) {
    std::array<uint64_t, 256> homes{};
    // Every map panel's level and sprite list (entries that are not levels
    // -- Toad houses, spades -- point outside the level banks; world 8's
    // filler panels are skipped), then each level's alternate area, its
    // header's first six bytes.
    std::vector<std::pair<uint32_t, uint32_t>> work;
    for (uint32_t world = 0; world < 8; ++world) {
        const uint32_t yTable = 0x210000u | R16(read, kPanelYAndTilesetPtrs + world * 2);
        const uint32_t xTable = 0x210000u | R16(read, kPanelXPtrs + world * 2);
        const uint32_t spriteTable = 0x210000u | R16(read, kPanelSpritePtrs + world * 2);
        const uint32_t levelTable = 0x210000u | R16(read, kPanelLevelPtrs + world * 2);
        for (uint32_t i = 0; i < xTable - yTable; ++i) {
            work.emplace_back(R24(read, levelTable + 3 * i), R24(read, spriteTable + 3 * i));
        }
    }
    std::set<std::pair<uint32_t, uint32_t>> seen;
    while (!work.empty()) {
        const auto [level, sprites] = work.back();
        work.pop_back();
        if (!RomPointer(level) || !RomPointer(sprites) || sprites == kFillerPanelSprites ||
            !seen.insert({level, sprites}).second) {
            continue;
        }
        const uint8_t setting = static_cast<uint8_t>((read(level + 9) & 0x1F) | ((read(level + 10) & 0x30) << 1));
        for (uint32_t i = 1; i < 0x300 && read(sprites + i) != 0xFF; i += 3) {
            homes[read(sprites + i)] |= uint64_t{1} << setting;
        }
        work.emplace_back(R24(read, level), R24(read, level + 3));
    }
    return homes;
}

Graphics Of(const Reader& read, uint8_t setting, uint8_t world) {
    Graphics s{};
    for (int r = 0; r < 6; ++r) {
        uint32_t words = kSpriteRegions[r].words, banks = kSpriteRegions[r].banks;
        uint8_t index = setting;
        if (r == 4 && setting == kSettingKoopaKid) {
            words = kKoopaKidWords;
            banks = kKoopaKidBanks;
            index = world;
        }
        s.region[r] = (static_cast<uint32_t>(read(banks + index)) << 16) | R16(read, words + 2u * index);
    }
    s.rows[0] = read(kSpriteRowIndices + 2u * setting);
    s.rows[1] = read(kSpriteRowIndices + 2u * setting + 1);
    return s;
}

int HomeFor(const Reader& read, uint64_t homes, uint8_t setting, uint8_t world) {
    if (homes == 0 || (homes & (uint64_t{1} << setting)) != 0) {
        return -1; // no level says where its tiles are, or this level is one of its own
    }
    const Graphics here = Of(read, setting, world);
    int best = -1, bestShared = -1;
    for (uint8_t h = 0; h < 64; ++h) {
        if ((homes & (uint64_t{1} << h)) == 0 || h == kSettingThroneRoom) continue;
        const Graphics home = Of(read, h, 0);
        if (home == here) return -1;
        int shared = 0;
        for (int r = 0; r < 6; ++r) shared += home.region[r] == here.region[r];
        if (shared > bestShared) {
            best = h;
            bestShared = shared;
        }
    }
    return best;
}

void Overlay(const Reader& read, uint8_t setting, uint8_t* vram, uint8_t* objColors) {
    for (const SpriteRegion& r : kSpriteRegions) {
        const uint32_t source = (static_cast<uint32_t>(read(r.banks + setting)) << 16) | R16(read, r.words + 2u * setting);
        for (uint32_t i = 0; i < 0x800; ++i) vram[r.vram + i] = read(source + i);
    }
    for (uint32_t row = 0; row < 2; ++row) {
        const uint8_t index = read(kSpriteRowIndices + 2u * setting + row);
        const uint32_t source = kPalettesBank | R16(read, kSpriteRowPointers + 2u * index);
        for (uint32_t i = 0; i < 0x20; ++i) objColors[0xA0 + row * 0x20 + i] = read(source + i);
    }
}

void Globals(const Reader& read, uint8_t* vram, uint8_t* objColors) {
    for (uint32_t i = 0; i < 0x800; ++i) {
        vram[0xC000 + i] = read(kSpriteGlobal1 + i);
        vram[0xF800 + i] = read(kSpriteGlobal3 + i);
    }
    // CODE_20F8A8's animated sprite tiles at VRAM $60C0, frame 0 (a wing,
    // among others): Global1's own bytes there are never shown.
    const uint32_t frame = kAnimatedSpriteTilesBank | (static_cast<uint32_t>(read(kDATA_21CA34)) << 8) | read(kDATA_21CA39);
    for (uint32_t i = 0; i < 0x80; ++i) vram[0xC180 + i] = read(frame + i);
    for (uint32_t i = 0; i < 0xA0; ++i) objColors[i] = read(kGlobalSpritePalette_Row08To0C + i);
}

uint8_t ExtendedSpriteOwner(uint8_t ext) {
    switch (ext) {
        case 0x01: return 0x81; // ExtSpr01_Hammer: the Hammer Bro
        case 0x02: return 0x82; // ExtSpr02_Boomerang: the Boomerang Bro
        case 0x04: return 0x3D; // ExtSpr04_NipperFire: the fire-breathing Nipper
        case 0x06: return 0x74; // ExtSpr06_MicroGoomba: the Paragoomba
        case 0x0C: return 0x87; // ExtSpr0C_FireBroFire: the Fire Bro
        case 0x12: return 0x58; // ExtSpr12_FireChompFire: the Fire Chomp
        default: return 0;
    }
}

} // namespace Games::SMB3::SpriteHomes
