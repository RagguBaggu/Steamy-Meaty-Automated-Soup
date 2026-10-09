#include "Packs/Smb2Area.h"

#include <algorithm>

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
