#include "Randomizer/Checks.h"

#include <algorithm>
#include <array>
#include <cstdio>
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

// The white Toad houses' trigger levels (the $D4 controllers, bit 0 clear,
// in the panel levels' sprite lists) and 1-3, whose list holds the secret
// house's warp.
struct NamedTrigger {
    uint16_t panel;
    const char* name;
};
constexpr std::array<NamedTrigger, 7> kSmb3WhiteHouses = {{
    {0x040A, "World 1 White Toad House (1-4)"}, {0x1208, "World 2 White Toad House (2-2)"},
    {0x2410, "World 3 White Toad House (3-8)"}, {0x341C, "World 4 White Toad House (4-2)"},
    {0x441E, "World 5 White Toad House (5-5)"}, {0x581C, "World 6 White Toad House (6-7)"},
    {0x6903, "World 7 White Toad House (7-2)"},
}};
constexpr uint16_t kSmb3SecretHouseLevel = 0x020A; // 1-3

constexpr uint32_t kSmb3Areas[] = {
    0, // (so the table is never empty; index 0 is never a real area's)
#include "Randomizer/Generated/Smb3Areas.inc"
};

constexpr Pickup kPickups[] = {
    {0xFF, CheckKind::Coin, 0, 0, false, 0, 0, false}, // (so the table is never empty)
#include "Randomizer/Generated/Pickups.inc"
};

// SMB2U: a patch of grass by its tile ($43-$4C), what pulling it gives
// (DATA_119B9F from index 4; a fifth big vegetable is a stopwatch and a
// second 1-up a small vegetable, but the patch is the same).
std::string GrassName(uint8_t tile) {
    static const char* const kNames[10] = {"Coin", "Big Vegetable", "Vegetable", "Rocket", "Koopa Shell",
                                           "Bomb", "Potion", "1-Up", "POW Block", "Bob-omb"};
    return tile >= 0x43 && tile <= 0x4C ? kNames[tile - 0x43] : "?";
}

// A block's name by its tile, per game: what hitting it gives.
std::string BlockName(uint8_t game, uint8_t tile) {
    if (game == 0) {
        switch (tile) {
            case 0xE8: return "? Block (power-up)";
            case 0xE7: return "? Block (coin)";
            case 0x62: return "Hidden Block (coin)";
            case 0x63: return "Hidden Block (1-up)";
            case 0x58: case 0x5D: return "Brick (power-up)";
            case 0x59: case 0x5E: return "Brick (vine)";
            case 0x5A: case 0x5F: return "Brick (star)";
            case 0x5B: case 0x60: return "Brick (multi-coin)";
            case 0x5C: case 0x61: return "Brick (1-up)";
        }
    }
    if (game == 1) {
        // DATA_0DBD1E's 21 tiles through DATA_0DBD33's rewards ($0D and up
        // fold down by 6); $5C-$61 are the hidden ones (ProbeLevelTile).
        switch (tile) {
            case 0xE8: return "? Block (power-up)";
            case 0xE9: return "? Block (poison mushroom)";
            case 0xE7: return "? Block (coin)";
            case 0x5C: return "Hidden Block (coin)";
            case 0x5D: return "Hidden Block (1-up)";
            case 0x5E: return "Hidden Block (poison mushroom)";
            case 0x5F: return "Hidden Block (power-up)";
            case 0x60: return "Hidden Block (vine)";
            case 0x61: return "Hidden Block (star)";
            case 0x50: case 0x56: return "Brick (power-up)";
            case 0x51: case 0x57: return "Brick (poison mushroom)";
            case 0x52: case 0x58: return "Brick (vine)";
            case 0x53: case 0x59: return "Brick (star)";
            case 0x54: case 0x5A: return "Brick (multi-coin)";
            case 0x55: case 0x5B: return "Brick (1-up)";
        }
    }
    if (game == 3) {
        // CODE_23D567's ranges into DATA_21EBC3's rewards.
        switch (tile) {
            case 0x60: return "? Block (mushroom or leaf)";
            case 0x61: return "? Block (mushroom or flower)";
            case 0x62: return "? Block (star)";
            case 0x63: case 0x65: return "? Block (coin)";
            case 0x64: return "? Block (star or coin)";
            case 0x68: return "Brick (mushroom or leaf)";
            case 0x69: return "Brick (mushroom or flower)";
            case 0x6A: return "Brick (star)";
            case 0x6B: return "Brick (coin)";
            case 0x6C: return "Brick (star or coin)";
            case 0x6D: return "Brick (multi-coin)";
            case 0x6E: return "Brick (1-up)";
            case 0x6F: return "Brick (vine)";
            case 0x70: return "Brick (P-switch)";
            case 0x2F: return "Note Block (mushroom or leaf)";
            case 0x30: return "Note Block (mushroom or flower)";
            case 0x31: return "Note Block (star)";
            case 0x73: return "Wood Block (mushroom or leaf)";
            case 0x74: return "Wood Block (mushroom or flower)";
            case 0x75: return "Wood Block (star)";
            case 0x44: return "Hidden Block (coin)";
            case 0x45: return "Hidden Block (1-up)";
            // The giant ?-blocks: sprites $94-$9A (the scan keeps the ID as the tile).
            case 0x94: return "Giant ? Block (three 1-ups)";
            case 0x95: return "Giant ? Block (mushroom)";
            case 0x96: return "Giant ? Block (fire flower)";
            case 0x97: return "Giant ? Block (leaf)";
            case 0x98: return "Giant ? Block (tanooki suit)";
            case 0x99: return "Giant ? Block (frog suit)";
            case 0x9A: return "Giant ? Block (hammer suit)";
        }
    }
    return "Block";
}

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
        out.push_back({Smb3ChestLocation(kSmb3SecretHouseLevel, 1), "1-3 Secret Toad House"});
        for (const NamedTrigger& t : kSmb3WhiteHouses) {
            out.push_back({Smb3WhiteHouseLocation(t.panel), t.name});
        }
        for (const Pickup& p : Pickups(3)) {
            std::string place;
            if (p.level < kSmb3Levels.size()) {
                place = kSmb3Levels[p.level].name;
            } else if (p.level >= 0xE0) {
                static const char* const kRooms[4] = {"Bonus Room", "End-of-Level Pipe Room", "Coin Ship", "Fleeing Airship"};
                place = "World " + std::to_string((p.level & 0x07) + 1) + " " + kRooms[(p.level - 0xE0) >> 3];
            } else {
                place = "?";
            }
            if (p.bonus) place += " Bonus Area";
            const std::string what = p.kind == CheckKind::Coin ? " Coin" : " " + BlockName(3, p.tile);
            out.push_back({p.Id(), place + what + " (" + std::to_string(p.position) + ")"});
        }
        return out;
    }
    for (const LevelEntry& e : Levels(game)) {
        out.push_back({LevelClearLocation(game, e.world, e.level),
                       WorldName(game, e.world) + "-" + std::to_string(e.level + 1)});
    }
    const auto levels = Levels(game);
    for (const Pickup& p : Pickups(game)) {
        std::string name = p.level < levels.size() ? WorldName(game, levels[p.level].world) + "-" +
                                                         std::to_string(levels[p.level].level + 1)
                                                   : std::string("?");
        if (p.kind == CheckKind::Mushroom) {
            out.push_back({p.Id(), name + " Mushroom " + std::to_string(p.tile - 0x40)});
            continue;
        }
        if (game == 2) {
            // Area = level * 10 + sublevel; position = buffer screen << 8 |
            // row << 4 | column.
            name += " Area " + std::to_string(p.area % 10 + 1) + " Grass (" + GrassName(p.tile) + ") (" +
                    std::to_string(p.position >> 8) + "," + std::to_string(p.position & 0x0F) + "," +
                    std::to_string((p.position >> 4) & 0x0F) + ")";
            out.push_back({p.Id(), name});
            continue;
        }
        if (p.bonus) name += " Bonus Area";
        name += p.kind == CheckKind::Coin ? " Coin" : " " + BlockName(game, p.tile);
        if (game == 0 || game == 1) {
            name += " (" + std::to_string(p.position >> 4) + "," + std::to_string(p.position & 0x0F) + ")";
        } else {
            name += " (" + std::to_string(p.position) + ")";
        }
        out.push_back({p.Id(), name});
    }
    // Two pickups can share a name -- The Lost Levels' A-1 bonus coins sit in
    // two areas at the same cell -- and Archipelago wants names unique: each
    // of a clash gets its area.
    std::unordered_map<std::string, int> seen;
    for (const Location& l : out) ++seen[l.name];
    for (Location& l : out) {
        if (seen[l.name] > 1) {
            if (const Pickup* p = FindPickup(l.id)) {
                char area[16];
                std::snprintf(area, sizeof area, " [area %02X]", p->area);
                l.name += area;
            }
        }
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

const std::vector<uint32_t>& Smb3AreaPointers() {
    static const std::vector<uint32_t> areas(std::begin(kSmb3Areas) + 1, std::end(kSmb3Areas));
    return areas;
}

int Smb3AreaIndex(uint32_t levelData) {
    const auto& areas = Smb3AreaPointers();
    for (size_t i = 0; i < areas.size(); ++i) {
        if (areas[i] == levelData) return static_cast<int>(i);
    }
    return -1;
}

uint32_t PickupLevelClear(const Pickup& p) {
    if (p.game == 3) return p.level < kSmb3Levels.size() ? Smb3LevelClearLocation(kSmb3Levels[p.level].panel) : 0;
    const auto levels = Levels(p.game);
    return p.level < levels.size() ? LevelClearLocation(p.game, levels[p.level].world, levels[p.level].level) : 0;
}

const Pickup* FindPickup(uint32_t id) {
    static const std::unordered_map<uint32_t, const Pickup*> index = [] {
        std::unordered_map<uint32_t, const Pickup*> m;
        for (const Pickup& p : kPickups) {
            if (p.game != 0xFF) m.emplace(p.Id(), &p);
        }
        return m;
    }();
    const auto it = index.find(id);
    return it == index.end() ? nullptr : it->second;
}

std::vector<Pickup> Pickups(uint8_t game) {
    std::vector<Pickup> out;
    for (const Pickup& p : kPickups) {
        if (p.game == game) out.push_back(p);
    }
    return out;
}

const std::vector<uint32_t>& Smb3CoinShipLocations() {
    static const std::vector<uint32_t> ids = [] {
        std::vector<uint32_t> out;
        for (const Pickup& p : kPickups) {
            if (p.game == 3 && p.level >= 0xF0 && p.level < 0xF8) out.push_back(p.Id());
        }
        return out;
    }();
    return ids;
}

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

const std::vector<uint16_t>& Smb3WhiteHouseTriggers() {
    static const std::vector<uint16_t> triggers = [] {
        std::vector<uint16_t> out;
        for (const NamedTrigger& t : kSmb3WhiteHouses) out.push_back(t.panel);
        return out;
    }();
    return triggers;
}

bool Smb3LevelPanel(uint16_t panel) {
    return std::any_of(kSmb3Levels.begin(), kSmb3Levels.end(), [panel](const NamedPanel& p) { return p.panel == panel; });
}

} // namespace Randomizer
