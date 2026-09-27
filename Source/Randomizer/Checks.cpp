#include "Randomizer/Checks.h"

#include <algorithm>
#include <array>
#include <unordered_map>

#include "Randomizer/Catalog.h"

namespace Randomizer {

namespace {

struct NamedPanel {
    uint16_t panel;
    const char* name;
};

// SMB3's level clears: every map panel of CODE_29BF84's tables (bank $21)
// that is a level, in their order, named after the disassembly's Level
// Coordinates.txt. Randomizer::Levels(3) plus what stays put: world 5's
// tower and its way back down, and world 8's tanks, navy, air force, hands
// and Bowser's castle. Not locations: the Hammer Bros' panels (a battle is
// the Bro's, not the tile's: kSmb3Bros), map pipes, spade games, the start
// tiles and world 8's filler panels.
constexpr std::array<NamedPanel, 91> kSmb3Levels = {{
    {0x0204, "1-1"}, {0x0208, "1-2"}, {0x020A, "1-3"}, {0x040A, "1-4"},
    {0x0606, "World 1 Fortress"}, {0x080C, "World 1 Airship"}, {0x0A04, "1-5"}, {0x0A08, "1-6"},
    {0x1208, "2-2"}, {0x140C, "2-3"}, {0x1604, "2-1"}, {0x1608, "World 2 Fortress"},
    {0x1212, "2-4"}, {0x1410, "World 2 Angry Sun Level"}, {0x1612, "World 2 Airship"}, {0x1810, "2-5"},
    {0x1814, "World 2 Pyramid"},
    {0x2208, "3-3"}, {0x2404, "3-2"}, {0x240C, "3-4"}, {0x2608, "World 3 Fortress 1"},
    {0x2804, "3-1"}, {0x280C, "3-5"}, {0x2210, "3-6"}, {0x2214, "3-7"},
    {0x2410, "3-8"}, {0x2416, "World 3 Fortress 2"}, {0x2612, "3-9"}, {0x2829, "World 3 Airship"},
    {0x340C, "4-6"}, {0x3608, "World 4 Airship"}, {0x360E, "World 4 Fortress 2"}, {0x380C, "4-5"},
    {0x3414, "World 4 Fortress 1"}, {0x3418, "4-3"}, {0x341C, "4-2"}, {0x3814, "4-4"},
    {0x381C, "4-1"},
    {0x4204, "5-2"}, {0x4208, "5-3"}, {0x4402, "5-1"}, {0x440C, "World 5 Tower"},
    {0x4604, "World 5 Fortress 1"}, {0x4418, "World 5 Exit to Surface"}, {0x441E, "5-5"}, {0x461A, "5-4"},
    {0x4818, "World 5 Fortress 2"}, {0x481C, "5-7"}, {0x4A12, "World 5 Airship"}, {0x4A16, "5-9"},
    {0x4A18, "5-8"}, {0x4A1E, "5-6"},
    {0x540A, "6-2"}, {0x5606, "6-1"}, {0x560A, "World 6 Fortress 1"}, {0x580C, "6-3"},
    {0x5614, "6-6"}, {0x5618, "World 6 Fortress 2"}, {0x561C, "6-8"}, {0x5810, "6-4"},
    {0x581C, "6-7"}, {0x5A14, "6-5"}, {0x5420, "6-9"}, {0x5622, "World 6 Fortress 3"},
    {0x562C, "World 6 Airship"}, {0x5824, "6-10"},
    {0x630F, "World 7 Fortress 1"}, {0x6502, "7-1"}, {0x650D, "World 7 Muncher Level 1"}, {0x670A, "7-4"},
    {0x6903, "7-2"}, {0x690E, "7-3"}, {0x6313, "7-6"}, {0x6316, "7-7"},
    {0x651A, "7-8"}, {0x6710, "7-5"}, {0x6718, "7-9"}, {0x671C, "World 7 Fortress 2"},
    {0x6918, "World 7 Airship"}, {0x691C, "World 7 Muncher Level 2"},
    {0x7704, "World 8 Tank 1"}, {0x7708, "World 8 Navy"}, {0x7514, "World 8 Air Force"}, {0x7724, "8-1"},
    {0x7728, "World 8 Fortress"}, {0x7922, "8-2"}, {0x7734, "World 8 Tank 2"}, {0x773C, "Bowser's Castle"},
    {0x771A, "World 8 Hand 1"}, {0x7718, "World 8 Hand 2"}, {0x7716, "World 8 Hand 3"},
}};

// SMB3's Hammer Bros: the map-sprite tables' (DATA_21E3DD's) Bros, by world
// and slot, each world's kind numbered in slot order.
struct NamedBro {
    uint8_t world, slot;
    const char* name;
};
constexpr std::array<NamedBro, 15> kSmb3Bros = {{
    {0, 2, "World 1 Hammer Bro"},
    {1, 2, "World 2 Boomerang Bro 1"}, {1, 3, "World 2 Boomerang Bro 2"}, {1, 4, "World 2 Fire Bro"},
    {2, 2, "World 3 Hammer Bro 1"}, {2, 3, "World 3 Hammer Bro 2"},
    {3, 2, "World 4 Sledge Bro 1"}, {3, 3, "World 4 Sledge Bro 2"}, {3, 4, "World 4 Sledge Bro 3"},
    {4, 2, "World 5 Hammer Bro 1"}, {4, 3, "World 5 Hammer Bro 2"}, {4, 4, "World 5 Hammer Bro 3"},
    {5, 2, "World 6 Hammer Bro 1"}, {5, 3, "World 6 Hammer Bro 2"}, {5, 4, "World 6 Hammer Bro 3"},
}};

// SMB3's Toad houses: the tileset-7 panels of the same tables, in order.
constexpr std::array<uint16_t, 22> kSmb3ToadHouses = {
    0x040C, 0x0806, 0x120E, 0x1806, 0x1218, 0x2202, 0x220A, 0x251C, 0x271A, 0x2222, 0x340A,
    0x361A, 0x3818, 0x3A14, 0x4206, 0x421E, 0x4A1C, 0x520C, 0x5814, 0x6509, 0x651C, 0x6912,
};

const char* const kChestNames[3] = {"left chest", "middle chest", "right chest"};

std::string WorldName(uint8_t game, uint8_t world) {
    if (game == 1 && world >= 9) {
        return std::string(1, static_cast<char>('A' + (world - 9)));
    }
    return std::to_string(world + 1);
}

std::vector<Location> Build(uint8_t game) {
    std::vector<Location> out;
    if (game == 3) {
        for (const NamedPanel& p : kSmb3Levels) {
            out.push_back({Smb3LevelClearLocation(p.panel), p.name});
        }
        uint8_t world = 0xFF;
        int number = 0;
        for (uint16_t house : kSmb3ToadHouses) {
            const uint8_t w = static_cast<uint8_t>(house >> 12);
            number = w == world ? number + 1 : 1;
            world = w;
            for (uint8_t chest = 0; chest < 3; ++chest) {
                out.push_back({Smb3ChestLocation(house, chest), "World " + std::to_string(w + 1) + " Toad House " +
                                                                    std::to_string(number) + ", " + kChestNames[chest]});
            }
        }
        for (const NamedBro& b : kSmb3Bros) {
            out.push_back({Smb3BattleLocation(b.world, b.slot), b.name});
        }
        return out;
    }
    for (const LevelEntry& e : Levels(game)) {
        out.push_back({LevelClearLocation(game, e.world, e.level),
                       WorldName(game, e.world) + "-" + std::to_string(e.level + 1)});
    }
    return out;
}

const std::unordered_map<uint32_t, std::string>& Index() {
    static const std::unordered_map<uint32_t, std::string> index = [] {
        std::unordered_map<uint32_t, std::string> m;
        for (uint8_t g = 0; g < 4; ++g) {
            for (const Location& l : Locations(g)) m.emplace(l.id, l.name);
        }
        return m;
    }();
    return index;
}

} // namespace

const std::vector<Location>& Locations(uint8_t game) {
    static const std::array<std::vector<Location>, 4> all = {Build(0), Build(1), Build(2), Build(3)};
    static const std::vector<Location> none;
    return game < all.size() ? all[game] : none;
}

bool IsLocation(uint32_t id) { return Index().count(id) != 0; }

std::string LocationName(uint32_t id) {
    const auto& index = Index();
    const auto it = index.find(id);
    return it == index.end() ? std::string() : it->second;
}

const std::vector<uint16_t>& Smb3ToadHouses() {
    static const std::vector<uint16_t> houses(kSmb3ToadHouses.begin(), kSmb3ToadHouses.end());
    return houses;
}

bool Smb3LevelPanel(uint16_t panel) {
    return std::any_of(kSmb3Levels.begin(), kSmb3Levels.end(), [panel](const NamedPanel& p) { return p.panel == panel; });
}

} // namespace Randomizer
