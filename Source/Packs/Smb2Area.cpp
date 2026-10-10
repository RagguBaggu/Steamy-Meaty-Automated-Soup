#include "Packs/Smb2Area.h"

#include <array>

#include <map>

#include <algorithm>
#include <cstdio>

#include "Core/Bus.h"

namespace Packs {

namespace {

constexpr uint32_t kHighestSublevel = 0x11CF30; // DATA_11CF30, 20 bytes
constexpr uint32_t kAreaIndexBase = 0x11D098;   // DATA_11D098: level * 10
constexpr uint32_t kLevelPtrLo = 0x11D0AD;      // DATA_11D0AD
constexpr uint32_t kLevelPtrHi = 0x11D17F;      // DATA_11D17F
constexpr uint32_t kEnemyHi1 = 0x11F4BB;        // a level's high-byte table: its pointer's high byte
constexpr uint32_t kEnemyLo1 = 0x11F4D0;        // ... and low byte
constexpr uint32_t kEnemyHi2 = 0x11F4E5;        // a level's low-byte table: its pointer's high byte
constexpr uint32_t kEnemyLo2 = 0x11F4FA;        // ... and low byte
constexpr uint32_t kEnemyListsEnd = 0x11FFE0;   // the last list ends before 32 bytes of $FF

} // namespace

bool Smb2DoorCarriesDestination(uint8_t world, uint8_t object) {
    // CODE_12F92C, called by the door handlers (LevelLoad.cpp: the single
    // objects $09-$0B, the specials $13, $14, $1C, $1D) in worlds 1-5 only.
    if (world > 4) return false;
    switch (object) {
        case 0x09: case 0x0A: case 0x0B: case 0x13: case 0x14: case 0x1C: case 0x1D: return true;
        default: return false;
    }
}

size_t Smb2EntrySize(uint8_t world, uint8_t lead, uint8_t object) {
    if (lead == 0xFF) return 0;
    if ((lead & 0xF0) == 0xF0) {
        switch (lead & 0x0F) {
            case 0x0: case 0x1: case 0x6: return 2; // a ground set, a ground type: one parameter
            case 0x2: case 0x3: case 0x4: return 1; // pages
            case 0x5: return 3;                     // an exit: level, sublevel << 4 | page
            default: return 0;                      // $F7-$FE: past the command table
        }
    }
    return Smb2DoorCarriesDestination(world, object) ? 4 : 2;
}

void Smb2AreaData::Locate() {
    int cursor = 0;
    for (Smb2Entry& e : entries) {
        if (!e.IsCommand()) {
            cursor += e.RowAdvance();
        } else if (e.Command() == 2) {
            cursor = (cursor / kSmb2PageRows + 1) * kSmb2PageRows;
        } else if (e.Command() == 3) {
            cursor = (cursor / kSmb2PageRows + 2) * kSmb2PageRows;
        } else if (e.Command() == 4) {
            cursor = 0;
        }
        e.at = cursor;
    }
}

bool Smb2AreaData::Reposition(std::string& why) {
    std::vector<Smb2Entry> out;
    int cursor = 0;
    // To the start of `page`: $F3 while two or more pages off, then $F2.
    auto skipTo = [&](int page) {
        while (cursor / kSmb2PageRows < page) {
            const int from = cursor / kSmb2PageRows;
            const bool two = page - from >= 2;
            Smb2Entry skip;
            skip.b = {static_cast<uint8_t>(two ? 0xF3 : 0xF2)};
            cursor = (from + (two ? 2 : 1)) * kSmb2PageRows;
            skip.at = cursor;
            out.push_back(std::move(skip));
        }
    };
    for (const Smb2Entry& e : entries) {
        if (e.IsPageSkip()) continue;
        Smb2Entry n = e;
        if (e.IsCommand() && e.Command() == 4) {
            cursor = 0;
            n.at = 0;
        } else if (e.IsCommand()) {
            if (e.Page() < cursor / kSmb2PageRows) {
                why = "a command on page " + std::to_string(e.Page()) + " after an object on page " + std::to_string(cursor / kSmb2PageRows);
                return false;
            }
            skipTo(e.Page());
            n.at = cursor;
        } else {
            if (e.at < cursor) {
                why = "an object above the one before it in the stream";
                return false;
            }
            // An advance of 15 or more would make the position byte $Fx, a
            // command: the page skips go first, then it is that page's row.
            if (e.at - cursor > 14) skipTo(e.Page());
            n.b[0] = static_cast<uint8_t>(((e.at - cursor) << 4) | e.Column());
            cursor = e.at;
        }
        out.push_back(std::move(n));
    }
    entries = std::move(out);
    Place();
    return true;
}

size_t Smb2AreaData::InsertionIndex(int at) const {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].at > at) return i;
    }
    return entries.size();
}

std::string Smb2ObjectName(uint8_t object) {
    const uint8_t type = object >> 4, n = object & 0x0F;
    char text[64];
    switch (type) {
        case 0: {
            // CODE_12E47F: DATA_12E484.
            static const char* const kNames[16] = {
                "Mushroom block", "POW block", "Breakable rock", "Vine or chain (standable)", "Mini vase", "Ladder (standable)",
                "Vase, to the ground", "Vase, to the ground (2)", "Vase, to the ground (3)", "Door ($09)", "Door ($0A)", "Door ($0B)",
                "Vine, from its top", "Vine, from its top (2)", "Unused", "Logs, to the ground"};
            return kNames[n];
        }
        case 1: {
            // CODE_12E4A4: DATA_12E4AC.
            static const char* const kNames[16] = {
                "Small clouds (3-1's sky cliff only)", "Small cloud (3-1's sky cliff only)", "Vine, from its bottom", "Door",
                "Light door", "Palm tree", "Palm tree (2)", "Pyramid", "Bricks or waterfall tops", "Bricks or waterfall tops (2)",
                "Wart's vegetable machine", "7-2's diagonal chain", "Door ($1C)", "Door ($1D)", "6-3's dirt wall", "5-3's large trees"};
            return kNames[n];
        }
        case 2: {
            // CODE_12EBA8: one tile from DATA_11B69F.
            static const char* const kNames[16] = {
                "Red grass (coin)", "Red grass (large vegetable)", "Red grass (small vegetable)", "Red grass (rocket)",
                "Red grass (Koopa shell)", "Red grass (bomb)", "Red grass (potion)", "Red grass (1-up)", "Red grass (POW block)",
                "Cherry", "Red grass (Bob-omb)", "Hidden mushroom 1", "Phanto (still)", "Hidden mushroom 2", "Whale eye",
                "One tile (past the table)"};
            return kNames[n];
        }
        default: break;
    }
    // CODE_12E460: DATA_12E465, by type - 3; the low nibble is the size.
    const int length = n + 1;
    switch (type) {
        case 3: case 4: case 5: case 6: case 7:
            std::snprintf(text, sizeof text, "Ground, across (kind %d), %d long", type - 2, length);
            break;
        case 8: case 9: case 0xA:
            std::snprintf(text, sizeof text, "Ground, down (kind %d), %d long", type - 7, length);
            break;
        case 0xB: std::snprintf(text, sizeof text, "Whale or world 7's chain, %d long", length); break;
        case 0xC: std::snprintf(text, sizeof text, "Wavy hill ledge, %d long", length); break;
        case 0xD: std::snprintf(text, sizeof text, "Cloud or log platform, %d long", length); break;
        case 0xE: std::snprintf(text, sizeof text, "Cloud or log platform (2), %d long", length); break;
        default: std::snprintf(text, sizeof text, "Waterfall, %d long", length); break;
    }
    return text;
}

std::string Smb2SpriteName(uint8_t id) {
    static const char* const kNames[kSmb2SpriteIds] = {
        "Recovery heart", "Red Shy Guy", "Tweeter", "Blue Shy Guy", "Porcupo", "Red Snifit", "Grey Snifit", "Blue Snifit",
        "Ostro", "Bob-omb", "Albatoss (carrying a Bob-omb)", "Albatoss (flying right)", "Albatoss (flying left)",
        "Ninji (following)", "Ninji (jumping in place)", "Yellow Beezo", "Red Beezo", "Wart's bubble", "Pidgit", "Trouter",
        "Hoopster", "Vase spawner (Red Shy Guy)", "Vase spawner (Bob-omb)", "Phanto", "Cobrat (in a vase)",
        "Cobrat (in the ground)", "Pokey", "Round bullet", "Birdo", "Mouser", "Birdo's egg", "Tryclyde", "Fireball",
        "Clawgrip", "Clawgrip's rock", "Red Panser", "Blue Panser", "Green Panser", "Autobomb", "Autobomb's fireball",
        "Water spout", "Flurry", "Fryguy", "Mini Fryguy", "Wart", "Hawkmouth (boss)", "Spark (slow, anticlockwise)",
        "Spark (fast, anticlockwise)", "Spark (slow, clockwise)", "Spark (fast, clockwise)", "Small vegetable",
        "Large vegetable", "Vegetable (odd)", "Koopa shell", "Coin", "Bomb", "Rocket", "Mushroom block", "POW block",
        "Falling log", "Door", "Key", "Potion", "Mushroom", "1-up", "Magic carpet", "Hawkmouth (facing right)",
        "Hawkmouth (facing left)", "Crystal", "Starman", "Stopwatch", "Albatoss generator", "Yellow Beezo generator",
        "Generators off", "Vegetable generator"};
    if (id < kSmb2SpriteIds) return kNames[id];
    char text[32];
    std::snprintf(text, sizeof text, "Sprite $%02X (crashes)", id);
    return text;
}

const char* Smb2CommandName(uint8_t command) {
    switch (command & 0x0F) {
        case 0x0: return "New ground set";
        case 0x1: return "New ground set (from column 8)";
        case 0x2: return "Next page";
        case 0x3: return "Two pages on";
        case 0x4: return "Back to page 0";
        case 0x5: return "This page's exit";
        case 0x6: return "New ground type";
        default: return "Invalid command";
    }
}

void Smb2AreaData::Place() {
    size_t at = 4;
    for (Smb2Entry& e : entries) {
        e.offset = static_cast<uint8_t>(at);
        at += e.b.size();
    }
}

std::vector<uint8_t> Smb2AreaData::LevelBytes() const {
    std::vector<uint8_t> out(header.begin(), header.end());
    for (const Smb2Entry& e : entries) out.insert(out.end(), e.b.begin(), e.b.end());
    out.push_back(0xFF);
    return out;
}

std::vector<uint8_t> Smb2AreaData::EnemyBytes() const {
    std::vector<uint8_t> out;
    for (const Smb2EnemyPage& page : pages) {
        out.push_back(static_cast<uint8_t>(1 + 2 * page.enemies.size()));
        for (const Smb2Enemy& e : page.enemies) {
            out.push_back(e.id);
            out.push_back(e.xy);
        }
    }
    return out;
}

std::optional<Smb2AreaData> DecodeSmb2Area(const std::vector<uint8_t>& level, const std::vector<uint8_t>& enemies, uint8_t world,
                                           std::string& why) {
    Smb2AreaData data;
    if (level.size() < 5 || level.size() > 256) {
        why = "the level data is " + std::to_string(level.size()) + " bytes (5-256)";
        return std::nullopt;
    }
    std::copy_n(level.begin(), 4, data.header.begin());
    size_t at = 4;
    for (;;) {
        if (at >= level.size()) {
            why = "the level data runs out before its $FF";
            return std::nullopt;
        }
        const uint8_t lead = level[at];
        if (lead == 0xFF) break;
        const uint8_t object = at + 1 < level.size() ? level[at + 1] : 0;
        const size_t n = Smb2EntrySize(world, lead, object);
        if (n == 0 || at + n > level.size()) {
            why = n == 0 ? "an invalid command at offset " + std::to_string(at) : "an entry runs past the end";
            return std::nullopt;
        }
        Smb2Entry e;
        e.b.assign(level.begin() + static_cast<ptrdiff_t>(at), level.begin() + static_cast<ptrdiff_t>(at + n));
        e.offset = static_cast<uint8_t>(at);
        data.entries.push_back(std::move(e));
        at += n;
    }
    if (at + 1 != level.size()) {
        why = "bytes after the $FF";
        return std::nullopt;
    }
    data.Locate();
    for (size_t k = 0; k < enemies.size();) {
        const uint8_t n = enemies[k];
        if (n == 0 || (n % 2) == 0 || k + n > enemies.size()) {
            why = "the enemy list is not whole page records (a count of " + std::to_string(n) + " at " + std::to_string(k) + ")";
            return std::nullopt;
        }
        Smb2EnemyPage page;
        for (size_t i = 1; i + 1 < n; i += 2) page.enemies.push_back({enemies[k + i], enemies[k + i + 1]});
        data.pages.push_back(std::move(page));
        k += n;
    }
    if (data.EnemyBytes().size() > 256) {
        why = "the enemy list passes 256 bytes";
        return std::nullopt;
    }
    return data;
}

bool Smb2SetWorld(Level& level, uint8_t world, std::string& why) {
    const uint8_t from = level.smb2World;
    if (world > 6) {
        why = "SMB2 has seven worlds";
        return false;
    }
    if (world == from) return true;
    const bool newLevel = level.smb2Identity < 0;
    const uint8_t oldHost = newLevel ? Smb2NewLevelHost(from) : static_cast<uint8_t>(level.smb2Identity);
    const uint8_t newHost = newLevel ? Smb2NewLevelHost(world) : oldHost;
    auto host = [&](uint8_t id) { return id == oldHost ? newHost : id; };
    auto isDoor = [](const Smb2Entry& e) { return !e.IsCommand() && Smb2DoorCarriesDestination(0, e.Object()); };
    std::vector<Smb2Sublevel> areas = level.smb2Areas;
    for (size_t s = 0; s < areas.size(); ++s) {
        std::optional<Smb2AreaData> d = DecodeSmb2Area(areas[s].level, areas[s].enemies, from, why);
        if (!d) {
            why = "sublevel " + std::to_string(s) + " does not read: " + why;
            return false;
        }
        // Each page's exit ($F5), and its doors' inline destinations.
        std::map<int, std::array<uint8_t, 2>> exits, doors;
        for (const Smb2Entry& e : d->entries) {
            if (e.IsCommand() && e.Command() == 5 && e.b.size() == 3) exits[e.Page()] = {e.b[1], e.b[2]};
        }
        for (const Smb2Entry& e : d->entries) {
            if (!isDoor(e) || e.b.size() != 4) continue;
            const std::array<uint8_t, 2> to{e.b[2], e.b[3]};
            const auto exit = exits.find(e.Page());
            const auto door = doors.find(e.Page());
            if ((exit != exits.end() && exit->second != to) || (door != doors.end() && door->second != to)) {
                if (Smb2DoorCarriesDestination(world, e.Object())) continue; // (still inline: no conflict)
                why = "sublevel " + std::to_string(s) + "'s page " + std::to_string(e.Page()) +
                      " has doors (or a door and an exit) leading to different places; a page has one exit in worlds 6-7";
                return false;
            }
            doors[e.Page()] = to;
        }
        const bool inlineNow = from <= 4, inlineThen = world <= 4;
        for (Smb2Entry& e : d->entries) {
            if (e.IsCommand() && e.Command() == 5 && e.b.size() == 3) e.b[1] = host(e.b[1]);
            if (!isDoor(e)) continue;
            if (inlineNow && !inlineThen) {
                e.b.resize(2); // (the page's $F5, below, takes its destination)
            } else if (!inlineNow && inlineThen) {
                const auto exit = exits.find(e.Page());
                const std::array<uint8_t, 2> to = exit != exits.end() ? exit->second : std::array<uint8_t, 2>{oldHost, 0x00};
                e.b.resize(2);
                e.b.insert(e.b.end(), {to[0], to[1]});
            }
            if (e.b.size() == 4) e.b[2] = host(e.b[2]);
        }
        if (inlineNow && !inlineThen) {
            // The doors' pages without an exit get one: their destination.
            for (const auto& [page, to] : doors) {
                if (exits.count(page)) continue;
                Smb2Entry exit;
                exit.b = {0xF5, host(to[0]), to[1]};
                exit.at = page * kSmb2PageRows;
                d->entries.insert(d->entries.begin() + static_cast<ptrdiff_t>(d->InsertionIndex(exit.at)), exit);
            }
        }
        if (!d->Reposition(why)) {
            why = "sublevel " + std::to_string(s) + ": " + why;
            return false;
        }
        const std::vector<uint8_t> bytes = d->LevelBytes();
        if (bytes.size() > 256) {
            why = "sublevel " + std::to_string(s) + " would be past 256 bytes";
            return false;
        }
        areas[s].level = bytes;
    }
    level.smb2Areas = std::move(areas);
    level.smb2World = world;
    return true;
}

uint8_t Smb2WorldOf(uint8_t level) {
    return level >= 0x12 ? 6 : static_cast<uint8_t>(level / 3);
}

uint8_t Smb2HighestSublevel(const Soup::Bus& bus, uint8_t level) {
    return bus.Read8(kHighestSublevel + level);
}

uint32_t Smb2LevelDataAddress(const Soup::Bus& bus, uint8_t level, uint8_t sublevel) {
    const uint32_t index = static_cast<uint32_t>(bus.Read8(kAreaIndexBase + level)) + sublevel;
    return 0x110000u | static_cast<uint32_t>(bus.Read8(kLevelPtrLo + index) | (bus.Read8(kLevelPtrHi + index) << 8));
}

uint32_t Smb2EnemyListAddress(const Soup::Bus& bus, uint8_t level, uint8_t sublevel) {
    const uint32_t hiTable = 0x110000u | static_cast<uint32_t>(bus.Read8(kEnemyLo1 + level) | (bus.Read8(kEnemyHi1 + level) << 8));
    const uint32_t loTable = 0x110000u | static_cast<uint32_t>(bus.Read8(kEnemyLo2 + level) | (bus.Read8(kEnemyHi2 + level) << 8));
    return 0x110000u | static_cast<uint32_t>(bus.Read8(loTable + sublevel) | (bus.Read8(hiTable + sublevel) << 8));
}

Smb2Row ReadSmb2Row(const Soup::Bus& bus, uint8_t level, uint8_t row) {
    using namespace Smb2Tables;
    Smb2Row r;
    const uint32_t i = static_cast<uint32_t>(bus.Read8(kAreaIndex + level)) + row;
    r.song = bus.Read8(kSong + i);
    for (size_t k = 0; k < 3; ++k) {
        r.graphicsHi[k] = bus.Read8(kGraphicsHi[k] + i);
        r.graphicsBank[k] = bus.Read8(kGraphicsBank[k] + i);
    }
    r.gradient = bus.Read8(kGradient + i);
    r.terrain = bus.Read8(kTerrain + i);
    r.layer2Map16 = bus.Read8(kLayer2Map16 + i);
    r.layer3Map16 = bus.Read8(kLayer3Map16 + i);
    const uint32_t l2 = static_cast<uint32_t>(bus.Read8(kLayer2Base + level)) + row;
    r.layer2Lo = bus.Read8(kLayer2Lo + l2);
    r.layer2Hi = bus.Read8(kLayer2Hi + l2);
    return r;
}

std::optional<Level> Smb2VanillaLevel(const Soup::Bus& bus, uint8_t level, const std::string& name) {
    Level out;
    out.name = name;
    out.game = Game::Smb2u;
    out.smb2World = Smb2WorldOf(level);
    out.smb2Identity = level;
    for (uint8_t row = 0; row < 10; ++row) out.smb2Rows[row] = ReadSmb2Row(bus, level, row);
    for (uint8_t sub = 0; sub <= Smb2HighestSublevel(bus, level); ++sub) {
        const std::optional<Smb2VanillaArea> v = ReadSmb2VanillaArea(bus, level, sub);
        if (!v) return std::nullopt;
        Smb2Sublevel s;
        s.level = v->level;
        s.enemies = v->enemies;
        // (To the bank's end: 7-2's last lists' windows run past $11FFFF, and
        // the game's read wraps into low WRAM, whatever it holds then.)
        for (uint32_t k = static_cast<uint32_t>(v->enemies.size()); k < 0x100 && ((v->enemyAddress + k) & 0xFFFF) >= 0x8000 &&
                                                                      ((v->enemyAddress + k) >> 16) == (v->enemyAddress >> 16);
             ++k) {
            s.enemyTail.push_back(bus.Read8(v->enemyAddress + k));
        }
        out.smb2Areas.push_back(std::move(s));
    }
    return out;
}

std::optional<Smb2VanillaArea> ReadSmb2VanillaArea(const Soup::Bus& bus, uint8_t level, uint8_t sublevel) {
    Smb2VanillaArea out;
    out.levelAddress = Smb2LevelDataAddress(bus, level, sublevel);
    out.enemyAddress = Smb2EnemyListAddress(bus, level, sublevel);
    const uint8_t world = Smb2WorldOf(level);
    // The level data, entry by entry, to its $FF.
    for (int k = 0; k < 4; ++k) out.level.push_back(bus.Read8(out.levelAddress + static_cast<uint32_t>(k)));
    uint32_t at = out.levelAddress + 4;
    for (;;) {
        if (at - out.levelAddress >= 256) return std::nullopt;
        const uint8_t lead = bus.Read8(at);
        if (lead == 0xFF) {
            out.level.push_back(0xFF);
            break;
        }
        const size_t n = Smb2EntrySize(world, lead, bus.Read8(at + 1));
        if (n == 0) return std::nullopt;
        for (size_t k = 0; k < n; ++k) out.level.push_back(bus.Read8(at + static_cast<uint32_t>(k)));
        at += static_cast<uint32_t>(n);
    }
    // The enemy list: to the nearest list start after it.
    uint32_t end = kEnemyListsEnd;
    for (uint8_t l = 0; l <= kSmb2Levels; ++l) {
        for (uint8_t s = 0; s < 10; ++s) {
            const uint32_t a = Smb2EnemyListAddress(bus, l, s);
            if (a > out.enemyAddress && a < end) end = a;
        }
    }
    for (uint32_t a = out.enemyAddress; a < end; ++a) out.enemies.push_back(bus.Read8(a));
    return out;
}

} // namespace Packs
