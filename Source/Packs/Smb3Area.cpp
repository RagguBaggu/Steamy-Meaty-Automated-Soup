#include "Packs/Smb3Area.h"

#include <algorithm>

#include "Core/Bus.h"

namespace Packs {

namespace {

// The resizable objects whose handler reads a fourth byte, and those that
// read a fifth too when their size is 0, by object set (the tilesets that
// share their tables). Checked against the loader itself by
// `Smb3AreaCheck --sweep`, which feeds it every object of every tileset.
struct ObjectSet {
    std::vector<int> four;
    std::vector<int> fiveAtSizeZero;
};

const ObjectSet& SetFor(uint8_t tileset) {
    static const ObjectSet kNone{};
    static const ObjectSet kSets[] = {
        /* 1 constructed plain */ {{0x0B, 0x0C, 0x2E}, {0x2E}},
        /* 2 fortress */ {{0x0D, 0x0E, 0x2E, 0x2F, 0x30, 0x39}, {}},
        /* 3, $E grassy plain, underground */ {{0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x4E, 0x50}, {0x4E}},
        /* 4, $C sky */ {{0x00, 0x36}, {}},
        /* 5, $B, $D pipe, giant, cloud */ {{0x0D, 0x2D, 0x2E, 0x30, 0x33}, {}},
        /* 6, 7, 8 water, Toad house, pyramid */ {{0x31, 0x39, 0x3A}, {}},
        /* 9 desert */ {{0x0A, 0x0B, 0x0C, 0x0D, 0x3B}, {0x3B}},
        /* $A airship */ {{0x01, 0x02, 0x30, 0x33}, {}},
    };
    switch (tileset) {
        case 0x01: return kSets[0];
        case 0x02: return kSets[1];
        case 0x03: case 0x0E: return kSets[2];
        case 0x04: case 0x0C: return kSets[3];
        case 0x05: case 0x0B: case 0x0D: return kSets[4];
        case 0x06: case 0x07: case 0x08: return kSets[5];
        case 0x09: return kSets[6];
        case 0x0A: return kSets[7];
        default: return kNone;
    }
}

bool Has(const std::vector<int>& list, int index) {
    return std::find(list.begin(), list.end(), index) != list.end();
}

} // namespace

size_t Smb3ObjectSize(uint8_t tileset, uint8_t b0, uint8_t b2) {
    if ((b0 & 0xE0) == 0xE0 || (b2 & 0xF0) == 0) return 3; // a screen exit, a static object
    const int index = 15 * (b0 >> 5) + (b2 >> 4) - 1;
    // Bank 2's types 6-13 ($23-$2A) in every level tileset: the shared
    // CODE_23AF2A, which reads a width.
    if (tileset >= 0x01 && tileset <= 0x0E && index >= 0x23 && index <= 0x2A) return 4;
    const ObjectSet& set = SetFor(tileset);
    if (Has(set.fiveAtSizeZero, index) && (b2 & 0x0F) == 0) return 5;
    return Has(set.four, index) ? 4 : 3;
}

void Smb3AreaData::Place() {
    uint16_t at = 13 + (group ? 3 : 0);
    for (Smb3Object& o : objects) {
        o.offset = at;
        at = static_cast<uint16_t>(at + o.b.size());
    }
}

std::vector<uint8_t> Smb3AreaData::LevelBytes() const {
    std::vector<uint8_t> out(header.begin(), header.end());
    if (group) out.insert(out.end(), group->begin(), group->end());
    for (const Smb3Object& o : objects) out.insert(out.end(), o.b.begin(), o.b.end());
    out.push_back(0xFF);
    return out;
}

std::vector<uint8_t> Smb3AreaData::SpriteBytes() const {
    if (!hasSprites) return {};
    std::vector<uint8_t> out{spriteLead};
    for (const Smb3Sprite& s : sprites) out.insert(out.end(), {s.id, s.x, s.y});
    out.push_back(0xFF);
    return out;
}

namespace {

// The stream after the header, as CODE_209AA5 reads it: `read(k)` is the
// level data's byte k (`size` of them, or none known). The tileset in force
// is the area's, or the group's when it is entered on screen 0 (the loader
// compares the group's screen with the camera's, $0211, which a level's
// own start leaves at 0). Returns the $FF's offset, or nothing.
template <typename Read>
std::optional<size_t> Walk(Read read, size_t size, uint8_t tileset, std::optional<std::array<uint8_t, 3>>* group,
                           std::vector<Smb3Object>* objects) {
    size_t at = 13;
    if (size < 14) return std::nullopt;
    if ((read(at) & 0xE0) == 0xC0) {
        if (at + 3 > size) return std::nullopt;
        const std::array<uint8_t, 3> g{read(at), read(at + 1), read(at + 2)};
        if ((g[0] & 0x0F) == 0) tileset = g[2];
        if (group) *group = g;
        at += 3;
    }
    for (;;) {
        if (at >= size) return std::nullopt;
        if (read(at) == 0xFF) return at;
        if (at + 3 > size) return std::nullopt;
        const size_t n = Smb3ObjectSize(tileset, read(at), read(at + 2));
        if (at + n > size) return std::nullopt;
        if (objects) {
            Smb3Object o;
            for (size_t k = 0; k < n; ++k) o.b.push_back(read(at + k));
            o.offset = static_cast<uint16_t>(at);
            objects->push_back(std::move(o));
        }
        at += n;
    }
}

} // namespace

std::optional<Smb3AreaData> DecodeSmb3Area(const Smb3Area& area, uint8_t tileset, std::string& why) {
    Smb3AreaData data;
    if (area.level.size() < 14) {
        why = "the level data is shorter than its header and an end";
        return std::nullopt;
    }
    std::copy_n(area.level.begin(), 13, data.header.begin());
    const std::optional<size_t> end =
        Walk([&](size_t k) { return area.level[k]; }, area.level.size(), tileset, &data.group, &data.objects);
    if (!end) {
        why = "the level data has no $FF where an entry starts";
        return std::nullopt;
    }
    if (*end + 1 != area.level.size()) {
        why = "the level data goes on past its $FF";
        return std::nullopt;
    }
    if (area.sprites.empty()) {
        if (tileset != 0x07) {
            why = "the sprite list is empty";
            return std::nullopt;
        }
        data.hasSprites = false; // a Toad house: no list
        return data;
    }
    data.spriteLead = area.sprites[0];
    size_t k = 1;
    for (;; k += 3) {
        if (k >= area.sprites.size()) {
            why = "the sprite list has no $FF where an entry starts";
            return std::nullopt;
        }
        if (area.sprites[k] == 0xFF) break;
        if (k + 3 > area.sprites.size()) {
            why = "the sprite list ends inside an entry";
            return std::nullopt;
        }
        data.sprites.push_back({area.sprites[k], area.sprites[k + 1], area.sprites[k + 2]});
    }
    if (k + 1 != area.sprites.size()) {
        why = "the sprite list goes on past its $FF";
        return std::nullopt;
    }
    return data;
}

std::vector<Smb3VanillaAreaRef> Smb3VanillaAreas(const Soup::Bus& bus) {
    auto r8 = [&bus](uint32_t a) { return bus.Read8(a); };
    auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r8(a) | (r8(a + 1) << 8)); };
    auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(r8(a + 2)) << 16); };
    auto valid = [](uint32_t p) { return p >= 0x208000 && p < 0x400000 && (p & 0x8000); };
    // The map's per-world panel tables: Y (with the tileset), X, sprites, levels.
    const uint32_t kY = 0x21D87D, kX = 0x21D88F, kSpr = 0x21D8A1, kLvl = 0x21D8B3;
    std::vector<Smb3VanillaAreaRef> todo, out;
    for (uint8_t w = 0; w < 8; ++w) {
        const uint32_t y0 = 0x210000 | r16(kY + 2 * w), x0 = 0x210000 | r16(kX + 2 * w);
        const uint32_t sp = 0x210000 | r16(kSpr + 2 * w), lv = 0x210000 | r16(kLvl + 2 * w);
        for (uint32_t i = 0; i < x0 - y0; ++i) {
            const uint8_t t = r8(y0 + i) & 0x0F;
            const uint32_t level = r24(lv + 3 * i);
            if (w == 2 && i == 41) continue;
            if (t != 0 && t != 0x0F && valid(level)) todo.push_back({level, r24(sp + 3 * i), t, w});
        }
    }
    for (size_t k = 0; k < todo.size(); ++k) {
        const Smb3VanillaAreaRef e = todo[k];
        if (std::any_of(out.begin(), out.end(), [&](const Smb3VanillaAreaRef& o) { return o.level == e.level && o.tileset == e.tileset; })) {
            continue;
        }
        out.push_back(e);
        const uint32_t sub = r24(e.level);
        const uint8_t subT = r8(e.level + 8) & 0x0F;
        if (valid(sub) && subT != 0 && subT <= 0x0E) todo.push_back({sub, r24(e.level + 3), subT, e.world});
    }
    return out;
}

namespace {

// One area off the cartridge, its streams at their real lengths.
std::optional<Smb3Area> VanillaArea(const Soup::Bus& bus, uint32_t level, uint32_t sprites, uint8_t tileset) {
    Smb3Area area;
    const size_t length = Smb3LevelLength(bus, level, tileset);
    if (length == 0) return std::nullopt;
    for (size_t k = 0; k < length; ++k) area.level.push_back(bus.Read8(level + static_cast<uint32_t>(k)));
    if (tileset == 0x07) {
        area.chest = sprites; // a Toad house: its chest
    } else {
        size_t k = 1;
        while (k < 0x400 && bus.Read8(sprites + static_cast<uint32_t>(k)) != 0xFF) k += 3;
        if (k >= 0x400) return std::nullopt;
        for (size_t j = 0; j <= k; ++j) area.sprites.push_back(bus.Read8(sprites + static_cast<uint32_t>(j)));
    }
    area.identity = level;
    return area;
}

} // namespace

std::optional<Level> Smb3VanillaLevel(const Soup::Bus& bus, uint32_t level, uint32_t sprites, uint8_t tileset,
                                      const std::string& name) {
    auto r24 = [&](uint32_t a) {
        return static_cast<uint32_t>(bus.Read8(a) | (bus.Read8(a + 1) << 8) | (bus.Read8(a + 2) << 16));
    };
    std::optional<Smb3Area> first = VanillaArea(bus, level, sprites, tileset);
    if (!first) return std::nullopt;
    Level out;
    out.name = name;
    out.game = Game::Smb3;
    out.smb3Tileset = tileset;
    const uint32_t sub = r24(level), subSprites = r24(level + 3);
    const uint8_t subTileset = static_cast<uint8_t>(bus.Read8(level + 8) & 0x0F);
    const bool valid = sub != level && sub >= 0x208000 && sub < 0x400000 && (sub & 0x8000) && subTileset >= 1 && subTileset <= 0x0E;
    std::optional<Smb3Area> second = valid ? VanillaArea(bus, sub, subSprites, subTileset) : std::nullopt;
    if (second) {
        first->alternate = 1;
        if (r24(sub) == level) second->alternate = 0;
    }
    out.smb3Areas.push_back(std::move(*first));
    if (second) out.smb3Areas.push_back(std::move(*second));
    return out;
}

int Smb3TileReward(const Soup::Bus& bus, uint8_t tile) {
    for (uint32_t y = 0; y < 8; ++y) {
        const uint8_t base = bus.Read8(0x21EC13 + y), count = bus.Read8(0x21EC03 + y), off = bus.Read8(0x21EC0B + y);
        if (static_cast<uint8_t>(tile - base) < count) return bus.Read8(0x21EBC3 + static_cast<uint8_t>(tile - base + off));
    }
    return -1;
}

bool TrimSmb3Area(Smb3Area& area, uint8_t tileset) {
    const std::optional<size_t> end =
        Walk([&](size_t k) { return area.level[k]; }, area.level.size(), tileset, nullptr, nullptr);
    if (!end) return false;
    area.level.resize(*end + 1);
    if (!area.sprites.empty()) {
        size_t k = 1;
        while (k < area.sprites.size() && area.sprites[k] != 0xFF) k += 3;
        if (k >= area.sprites.size()) return false;
        area.sprites.resize(k + 1);
    }
    return true;
}

size_t Smb3LevelLength(const Soup::Bus& bus, uint32_t address, uint8_t tileset) {
    const size_t room = 0x10000 - (address & 0xFFFF); // to the bank's end: the loader's pointer never crosses it
    const std::optional<size_t> end =
        Walk([&](size_t k) { return bus.Read8(address + static_cast<uint32_t>(k)); }, room, tileset, nullptr, nullptr);
    return end ? *end + 1 : 0;
}

} // namespace Packs
