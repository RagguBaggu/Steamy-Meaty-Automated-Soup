#include "Packs/MapTiles.h"

#include <algorithm>
#include <cstring>
#include <set>

#include "Core/Bus.h"

namespace Packs {

namespace {

// The tables (Tools/Smb3Index/labels.json; SMAS (USA) addresses).
constexpr uint32_t kLayoutPtrs = 0x2AE256;   // SMB3_OverworldLayoutDataAndPointers_Ptrs
constexpr uint32_t kMap16Ptrs = 0x21CE5A;    // the Map16 tiles per tileset (the map's is tileset 0)
constexpr uint32_t kMap16Banks = 0x21CE80;   // and their banks
constexpr uint32_t kFrameBanks = 0x21E90D;   // DATA_21E90D: a frame's source bank (normal 0-3, sky 4-7)
constexpr uint32_t kFrameHigh = 0x21E915;    // DATA_21E915: its high byte
constexpr uint32_t kFrameLow = 0x21E91D;     // DATA_21E91D: its low byte
constexpr int kWorlds = 9, kCartridgeScreens = 15;
constexpr int kDarkLandWorld = 7, kDarkLandStillScreen = 3; // CODE_29BD35's CPX #$07 / CMP #$03

constexpr uint32_t kCharBytes = 32;

struct Context {
    bool sky = false;
    bool animated = true;
    bool operator<(const Context& o) const { return sky != o.sky ? sky < o.sky : animated < o.animated; }
};

class Tiles {
public:
    explicit Tiles(const Soup::Bus& rom) {
        const uint32_t table = (static_cast<uint32_t>(rom.Read8(kMap16Banks)) << 16) | rom.Read8(kMap16Ptrs) |
                               (static_cast<uint32_t>(rom.Read8(kMap16Ptrs + 1)) << 8);
        for (uint32_t i = 0; i < 512u * 8u; ++i) map16_[i] = rom.Read8(table + i);
        for (int look = 0; look < 2; ++look) {
            for (int f = 0; f < 4; ++f) {
                const uint32_t source = MapFrameSource(rom, look == 1, f);
                for (uint32_t i = 0; i < kMapAnimatedChars * kCharBytes; ++i) {
                    frames_[look][f][i] = rom.Read8(source + i);
                }
            }
        }
    }
    // The characters (0-$3FF) of a metatile's four tiles.
    std::array<int, 4> Chars(uint16_t metatile) const {
        std::array<int, 4> out{};
        const uint32_t at = (metatile & 0x1FFu) * 8u;
        for (uint32_t i = 0; i < 4; ++i) out[i] = (map16_[at + i * 2] | (map16_[at + i * 2 + 1] << 8)) & 0x3FF;
        return out;
    }
    // Character `c`'s bytes in frame `f` of a look (c < 128).
    const uint8_t* Char(bool sky, int f, int c) const { return &frames_[sky ? 1 : 0][f][static_cast<size_t>(c) * kCharBytes]; }
    // Whether character `c` changes over a look's frames.
    bool Moves(bool sky, int c) const {
        for (int f = 1; f < 4; ++f) {
            if (std::memcmp(Char(sky, 0, c), Char(sky, f, c), kCharBytes) != 0) return true;
        }
        return false;
    }
    // Whether character `c` (< 128) looks the same, frame for frame, in two
    // contexts: an animated one shows the look's four frames, a still one
    // its frame 0 four times.
    bool Same(int c, Context a, Context b) const {
        for (int f = 0; f < 4; ++f) {
            if (std::memcmp(Char(a.sky, a.animated ? f : 0, c), Char(b.sky, b.animated ? f : 0, c), kCharBytes) != 0) return false;
        }
        return true;
    }
    bool Same(uint16_t metatile, Context a, Context b) const {
        for (int c : Chars(metatile)) {
            if (c < kMapAnimatedChars && !Same(c, a, b)) return false;
        }
        return true;
    }

private:
    std::array<uint8_t, 512u * 8u> map16_{};
    std::array<std::array<std::array<uint8_t, kMapAnimatedChars * kCharBytes>, 4>, 2> frames_{};
};

// Where the cartridge's own maps show each metatile.
std::vector<std::set<Context>> CartridgeHomes(const Soup::Bus& rom) {
    std::vector<std::set<Context>> homes(512);
    for (int w = 0; w < kWorlds; ++w) {
        const uint32_t layout = 0x2A0000u | rom.Read8(kLayoutPtrs + static_cast<uint32_t>(w) * 2u) |
                                (static_cast<uint32_t>(rom.Read8(kLayoutPtrs + static_cast<uint32_t>(w) * 2u + 1)) << 8);
        for (int s = 0; s < kCartridgeScreens; ++s) {
            const uint32_t screen = layout + static_cast<uint32_t>(s) * Map::kScreenBytes;
            if (rom.Read8(screen) == 0xFF) break;
            const Context here{w == 4, !(w == kDarkLandWorld && s == kDarkLandStillScreen)};
            for (uint32_t i = 0; i < Map::kScreenBytes; ++i) {
                uint16_t m = rom.Read8(screen + i);
                if (w == kDarkLandWorld && s == 0 && m < 3) m = static_cast<uint16_t>(m + 0x100);
                homes[m].insert(here);
            }
        }
    }
    return homes;
}

} // namespace

uint32_t MapFrameSource(const Soup::Bus& rom, bool sky, int frame) {
    // CODE_29BD7F's source: $0244 (the frame), plus 4 in the sky.
    const uint32_t x = static_cast<uint32_t>(frame & 3) + (sky ? 4u : 0u);
    return (static_cast<uint32_t>(rom.Read8(kFrameBanks + x)) << 16) | (static_cast<uint32_t>(rom.Read8(kFrameHigh + x)) << 8) |
           rom.Read8(kFrameLow + x);
}

bool MapScreenAnimates(const Map& map, int screen) {
    return !((map.style.features & kFeatureDarkLandLook) != 0 && screen == kDarkLandStillScreen);
}

MapTileReport ClassifyMapTiles(const Map& map, const Soup::Bus& cartridge) {
    MapTileReport report;
    if (map.Node()) return report;
    const Tiles tiles(cartridge);
    const std::vector<std::set<Context>> homes = CartridgeHomes(cartridge);
    const bool sky = (map.style.features & kFeatureSkyLook) != 0;
    const bool darkLand = (map.style.features & kFeatureDarkLandLook) != 0;

    // Each metatile the map uses, with the contexts it is in.
    std::vector<std::set<Context>> used(512);
    for (int s = 0; s < map.screens; ++s) {
        const Context here{sky, MapScreenAnimates(map, s)};
        for (int i = 0; i < Map::kScreenBytes; ++i) {
            const size_t at = static_cast<size_t>(s) * Map::kScreenBytes + static_cast<size_t>(i);
            if (at >= map.layout.size()) break;
            uint16_t m = map.layout[at];
            if (darkLand && s == 0 && m < 3) m = static_cast<uint16_t>(m + 0x100);
            used[m].insert(here);
        }
    }

    std::vector<uint16_t> animated; // drawn right animating: may lose a character to a still tile
    auto matchesHome = [&](uint16_t m, Context as) {
        return std::any_of(homes[m].begin(), homes[m].end(), [&](const Context& h) { return tiles.Same(m, as, h); });
    };
    for (uint16_t m = 0; m < 512; ++m) {
        if (used[m].empty() || homes[m].empty()) continue; // (a tile the cartridge never shows: nothing to compare)
        bool still = false, wrong = false, moving = false;
        for (const Context& as : used[m]) {
            if (matchesHome(m, as)) {
                moving = moving || as.animated;
                continue;
            }
            if (as.animated && matchesHome(m, Context{as.sky, false})) {
                still = true;
                continue;
            }
            wrong = true;
        }
        if (wrong) report.wrong.push_back(m);
        if (still) {
            report.still.push_back(m);
            for (int c : tiles.Chars(m)) {
                if (c < kMapAnimatedChars && tiles.Moves(sky, c)) report.stillChars[static_cast<size_t>(c) >> 3] |= static_cast<uint8_t>(1u << (c & 7));
            }
        } else if (moving) {
            animated.push_back(m);
        }
    }
    for (uint16_t m : animated) {
        for (int c : tiles.Chars(m)) {
            if (c < kMapAnimatedChars && tiles.Moves(sky, c) && report.Still(c)) {
                report.stopped.push_back(m);
                break;
            }
        }
    }
    return report;
}

} // namespace Packs
