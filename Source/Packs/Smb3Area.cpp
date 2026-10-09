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

size_t Smb3LevelLength(const Soup::Bus& bus, uint32_t address, uint8_t tileset) {
    const size_t room = 0x10000 - (address & 0xFFFF); // to the bank's end: the loader's pointer never crosses it
    const std::optional<size_t> end =
        Walk([&](size_t k) { return bus.Read8(address + static_cast<uint32_t>(k)); }, room, tileset, nullptr, nullptr);
    return end ? *end + 1 : 0;
}

} // namespace Packs
