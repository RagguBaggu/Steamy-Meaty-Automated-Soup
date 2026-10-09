#include "Packs/Smb3Catalog.h"

#include <cstdio>
#include <map>
#include <utility>

namespace Packs {

namespace {

struct Smb3MeasuredSlot {
    Smb3ObjectSet set;
    bool isStatic;
    uint8_t slot;
    uint8_t bytes;
    Smb3Extent size, extra;
    uint16_t tile; // the metatile at its place (+$100: the page flag; $FFFF: it draws none)
};
struct Smb3SpriteNameEntry {
    uint8_t id;
    const char* name;
};

#include "Packs/Generated/Smb3Catalog.inc"

using Key = std::pair<bool, uint8_t>; // (static, slot)
using Names = std::map<Key, const char*>;
constexpr bool R = false, S = true;

// Every level tileset's resizable banks 1-2 and statics $10-$29 share their
// handlers. The fills $24 and $26-$2A take each tileset's own metatiles, so
// they keep their measured names (their pictures show each tileset's look).
const Names kShared = {
    {{R, 0x0F}, "Bricks"},
    {{R, 0x10}, "? blocks (coins)"},
    {{R, 0x11}, "Bricks (coins)"},
    {{R, 0x12}, "Wood blocks"},
    {{R, 0x13}, "Note blocks (the second kind)"},
    {{R, 0x14}, "Note blocks"},
    {{R, 0x15}, "Wood blocks (bouncing)"},
    {{R, 0x16}, "Coins"},
    {{R, 0x17}, "Pipe up, enterable"},
    {{R, 0x18}, "Pipe up"},
    {{R, 0x19}, "Pipe up, enterable (the second entrance)"},
    {{R, 0x1A}, "Pipe down, enterable"},
    {{R, 0x1B}, "Pipe down"},
    {{R, 0x1C}, "Pipe left, enterable"},
    {{R, 0x1D}, "Pipe left"},
    {{R, 0x1E}, "Pipe right, enterable"},
    {{R, 0x1F}, "Pipe right"},
    {{R, 0x20}, "Bullet Bill shooter"},
    {{R, 0x22}, "Coins a P-switch shows"},
    {{R, 0x23}, "Waterfall"},
    {{R, 0x25}, "Water (no current)"},
    {{R, 0x2B}, "Throw blocks"},
    {{R, 0x2C}, "Pipe up (scrolls the screen)"},
    // The item blocks, by what a head gets from the tile each places
    // (Smb3TileReward): 1 a leaf and 2 a fire flower are a mushroom when small.
    {{S, 0x10}, "? block: mushroom or leaf"},
    {{S, 0x11}, "? block: mushroom or fire flower"},
    {{S, 0x12}, "? block: star"},
    {{S, 0x13}, "? block: star, or a coin"},
    {{S, 0x14}, "? block: coin"},
    {{S, 0x15}, "Muncher"},
    {{S, 0x16}, "Brick: mushroom or leaf"},
    {{S, 0x17}, "Brick: mushroom or fire flower"},
    {{S, 0x18}, "Brick: star"},
    {{S, 0x19}, "Brick: star, or a coin"},
    {{S, 0x1A}, "Brick: ten coins"},
    {{S, 0x1B}, "Brick: 1-up"},
    {{S, 0x1C}, "Brick: vine"},
    {{S, 0x1D}, "Brick: P-switch"},
    {{S, 0x1E}, "Invisible block: coin"},
    {{S, 0x1F}, "Invisible block: 1-up"},
    {{S, 0x21}, "Note block: mushroom or leaf"},
    {{S, 0x22}, "Note block: mushroom or fire flower"},
    {{S, 0x23}, "Note block: star"},
    {{S, 0x24}, "Wood block: mushroom or leaf"},
    {{S, 0x25}, "Wood block: mushroom or fire flower"},
    {{S, 0x26}, "Wood block: star"},
    {{S, 0x28}, "P-switch"},
    {{S, 0x29}, "The level's end (the card box)"},
};

// Each set's own slots that have a name: the disassembly's for tileset 1's
// resizable ones, what each draws for the rest.
const Names& OwnNames(Smb3ObjectSet set) {
    static const Names kNone;
    static const Names kPlains = {
        {{R, 0x00}, "Screw panel, grounded (white)"},
        {{R, 0x01}, "Screw panel, grounded (orange)"},
        {{R, 0x02}, "Screw panel, grounded (green)"},
        {{R, 0x03}, "Screw panel, grounded (blue)"},
        {{R, 0x04}, "Screw panel, floating (white)"},
        {{R, 0x05}, "Screw panel, floating (orange)"},
        {{R, 0x06}, "Screw panel, floating (green)"},
        {{R, 0x07}, "Screw panel, floating (blue)"},
        {{R, 0x08}, "Bushes"},
        {{R, 0x09}, "Hole"},
        {{R, 0x0A}, "Smiling clouds"},
        {{R, 0x0B}, "Wooden ground"},
        {{R, 0x0C}, "Wooden ground (underwater)"},
        {{R, 0x28}, "Diamond blocks"},
        {{R, 0x2E}, "Checkered blocks (white)"},
        {{R, 0x2D}, "Smiling clouds (the second kind)"},
        {{R, 0x2F}, "Hills (background)"},
        {{S, 0x00}, "Hill (large)"},
        {{S, 0x01}, "Hill (small)"},
        {{S, 0x02}, "Hills (tall)"},
        {{S, 0x04}, "Door"},
        {{S, 0x05}, "Door (purple)"},
    };
    static const Names kFortress = {
        {{R, 0x00}, "Pillars (blue)"},
        {{R, 0x01}, "Pillars (grey)"},
        {{R, 0x05}, "Doorway (background)"},
        {{R, 0x08}, "Hanging lamps"},
        {{R, 0x31}, "Conveyor belt"},
        {{R, 0x32}, "Conveyor belt (the other way)"},
        {{S, 0x02}, "Rotodisc block"},
        {{S, 0x07}, "Door (red)"},
        {{R, 0x0B}, "Spikes, pointing up"},
        {{R, 0x0C}, "Spikes, pointing down"},
        {{R, 0x0D}, "Studded blocks"},
        {{R, 0x0E}, "Studded blocks (by columns)"},
        {{R, 0x30}, "Lava"},
        {{R, 0x33}, "Track: horizontal"},
        {{R, 0x34}, "Track: vertical"},
        {{R, 0x35}, "Track: diagonal, down"},
        {{R, 0x36}, "Track: diagonal, up"},
        {{R, 0x37}, "Track: steep, down"},
        {{R, 0x38}, "Track: steep, up"},
        {{R, 0x39}, "Brick wall (background)"},
        {{R, 0x3A}, "Donut lifts"},
        {{S, 0x00}, "Door"},
        {{S, 0x05}, "Bowser statue"},
    };
    static const Names kHills = {
        {{R, 0x3E}, "Water"},
        {{R, 0x04}, "Hill slope, down"},
        {{R, 0x05}, "Hill slope, up"},
        {{R, 0x31}, "Hill slope, gentle, down"},
        {{R, 0x32}, "Hill slope, gentle, up"},
        {{R, 0x46}, "Hill fill"},
        {{R, 0x48}, "Bushes"},
        {{R, 0x49}, "Pipe up"},
        {{R, 0x4A}, "Cloud"},
        {{S, 0x0F}, "Door"},
        {{S, 0x2A}, "Hill (large)"},
        {{S, 0x2B}, "Hill (small)"},
        {{S, 0x2C}, "Hills (tall)"},
    };
    static const Names kSky = {
        {{R, 0x0B}, "Cloud"},
        {{R, 0x2D}, "Striped blocks"},
        {{R, 0x34}, "Striped blocks (large)"},
        {{S, 0x05}, "Door"},
    };
    static const Names kPipes = {
        {{R, 0x2F}, "Pipe, horizontal"},
        {{R, 0x31}, "Pipe up"},
    };
    static const Names kWater = {
        {{R, 0x00}, "Pipe up"},
        {{R, 0x01}, "Pipe left"},
        {{R, 0x02}, "Pipe right"},
        {{R, 0x09}, "Water column"},
        {{R, 0x0C}, "Seaweed"},
        {{R, 0x0D}, "Donut lifts (a column)"},
        {{R, 0x0E}, "Spikes, pointing down"},
        {{R, 0x2D}, "Pipe up"},
        {{R, 0x2E}, "Pipe left"},
        {{R, 0x36}, "Donut lifts"},
        {{R, 0x37}, "Donut lifts (the second kind)"},
        {{R, 0x38}, "Spikes, pointing up"},
        {{S, 0x00}, "Screw block"},
        {{S, 0x01}, "Screw block (the second kind)"},
        {{S, 0x02}, "Screw block (the third kind)"},
        {{S, 0x03}, "Screw block (the fourth kind)"},
        {{S, 0x04}, "Arrow panel: up"},
        {{S, 0x05}, "Arrow panel: right"},
        {{S, 0x06}, "Arrow panel: left"},
        {{S, 0x0A}, "Door"},
    };
    static const Names kDesert = {
        {{R, 0x00}, "Bolted platform"},
        {{R, 0x01}, "Sandstone blocks (small)"},
        {{R, 0x02}, "Sandstone blocks (medium)"},
        {{R, 0x03}, "Sandstone blocks (large)"},
        {{R, 0x36}, "Pink pipe"},
        {{R, 0x2E}, "Cacti"},
        {{R, 0x2F}, "Spikes, pointing up"},
        {{R, 0x30}, "Spikes, pointing down"},
        {{S, 0x00}, "Pyramid"},
        {{S, 0x01}, "Pyramid (stepped)"},
        {{S, 0x04}, "Palm tree"},
        {{S, 0x0B}, "Door"},
    };
    static const Names kAirship = {
        {{R, 0x00}, "Wooden plank"},
        {{R, 0x2F}, "Ground (the tanks')"},
        {{R, 0x33}, "Tank hull (any length)"},
        {{R, 0x01}, "Wooden plank (any width)"},
        {{R, 0x02}, "Wooden planks, two (any width)"},
        {{R, 0x03}, "Wooden post"},
        {{R, 0x04}, "Wooden posts"},
        {{R, 0x05}, "Wooden column (wide)"},
        {{R, 0x34}, "Metal pipe left"},
        {{R, 0x35}, "Metal pipe right"},
        {{R, 0x36}, "Metal pipe (thin)"},
        {{R, 0x3A}, "Metal pipe up"},
        {{S, 0x2C}, "Tank"},
        {{S, 0x2D}, "Tank (small)"},
    };
    switch (set) {
        case Smb3ObjectSet::Plains: return kPlains;
        case Smb3ObjectSet::Fortress: return kFortress;
        case Smb3ObjectSet::Hills: return kHills;
        case Smb3ObjectSet::Sky: return kSky;
        case Smb3ObjectSet::Pipes: return kPipes;
        case Smb3ObjectSet::Water: return kWater;
        case Smb3ObjectSet::Desert: return kDesert;
        case Smb3ObjectSet::Airship: return kAirship;
        default: return kNone;
    }
}

bool InSharedRange(bool isStatic, uint8_t slot) {
    return isStatic ? slot >= 0x10 && slot <= 0x29 : slot >= 0x0F && slot <= 0x2C;
}

const Smb3MeasuredSlot* Measured(Smb3ObjectSet set, bool isStatic, uint8_t slot) {
    for (const Smb3MeasuredSlot& m : kSmb3MeasuredSlots) {
        if (m.set == set && m.isStatic == isStatic && m.slot == slot) return &m;
    }
    return nullptr;
}

// A slot nobody named: its shape and the metatile it places.
std::string ShapeName(const Smb3MeasuredSlot& m) {
    if (m.tile == 0xFFFF) { // measured in the vanilla areas, where it draws no tiles
        char text[48];
        std::snprintf(text, sizeof text, "%s $%02X (draws no tiles)", m.isStatic ? "Static" : "Resizable", m.slot);
        return text;
    }
    const Smb3Extent grows = m.size != Smb3Extent::None ? m.size : m.extra;
    const bool both = (m.size == Smb3Extent::Width && m.extra == Smb3Extent::Height) ||
                      (m.size == Smb3Extent::Height && m.extra == Smb3Extent::Width) || grows == Smb3Extent::Both;
    const char* shape = both ? "Area" : grows == Smb3Extent::Width ? "Row" : grows == Smb3Extent::Height ? "Column" : "Piece";
    char text[48];
    std::snprintf(text, sizeof text, "%s of tile $%02X%s", shape, m.tile & 0xFF, m.tile >= 0x100 ? " (page 2)" : "");
    return text;
}

std::string NameOf(Smb3ObjectSet set, bool isStatic, uint8_t slot, const Smb3MeasuredSlot* m) {
    const Key key{isStatic, slot};
    const Names& own = OwnNames(set);
    if (const auto it = own.find(key); it != own.end()) return it->second;
    if (InSharedRange(isStatic, slot)) {
        if (const auto it = kShared.find(key); it != kShared.end()) return it->second;
    }
    if (m) return ShapeName(*m);
    char text[40];
    std::snprintf(text, sizeof text, "%s slot $%02X (draws nothing)", isStatic ? "Static" : "Resizable", slot);
    return text;
}

} // namespace

Smb3ObjectSet Smb3ObjectSetFor(uint8_t tileset) {
    switch (tileset) {
        case 0x01: return Smb3ObjectSet::Plains;
        case 0x02: return Smb3ObjectSet::Fortress;
        case 0x03: case 0x0E: return Smb3ObjectSet::Hills;
        case 0x04: case 0x0C: return Smb3ObjectSet::Sky;
        case 0x05: case 0x0B: case 0x0D: return Smb3ObjectSet::Pipes;
        case 0x06: case 0x07: case 0x08: return Smb3ObjectSet::Water;
        case 0x09: return Smb3ObjectSet::Desert;
        case 0x0A: return Smb3ObjectSet::Airship;
        default: return Smb3ObjectSet::None;
    }
}

const char* Smb3TilesetName(uint8_t tileset) {
    static const char* const kNames[] = {
        "The map", "Constructed plain", "Fortress and castle", "Grassy plain", "Sky plain",
        "Pipe", "Underwater and snowy plain", "Toad house", "Pyramid and prison", "Desert",
        "Airship and tank", "Giant", "Snowy sky plain", "Cloud", "Underground and bonus room",
        "Spade game", "Unknown", "Sliding picture game", "Battle Mode",
    };
    return tileset < sizeof kNames / sizeof kNames[0] ? kNames[tileset] : "Unknown";
}

Smb3ObjectInfo DescribeSmb3Object(uint8_t tileset, const Smb3Object& object) {
    Smb3ObjectInfo info;
    if (object.IsExit()) {
        info.name = "Screen exit";
        info.drawn = true;
        return info;
    }
    const Smb3ObjectSet set = Smb3ObjectSetFor(tileset);
    const bool isStatic = !object.Resizable();
    const uint8_t slot = static_cast<uint8_t>(object.Index());
    const Smb3MeasuredSlot* m = Measured(set, isStatic, slot);
    info.name = NameOf(set, isStatic, slot, m);
    const Names& own = OwnNames(set);
    info.named = own.count({isStatic, slot}) != 0 || (InSharedRange(isStatic, slot) && kShared.count({isStatic, slot}) != 0);
    info.bytes = static_cast<uint8_t>(object.b.size());
    if (m) {
        info.drawn = true;
        info.size = m->size;
        info.extra = m->extra;
    }
    return info;
}

std::vector<Smb3ObjectKind> Smb3ObjectPalette(uint8_t tileset) {
    std::vector<Smb3ObjectKind> out;
    const Smb3ObjectSet set = Smb3ObjectSetFor(tileset);
    for (const Smb3MeasuredSlot& m : kSmb3MeasuredSlots) {
        if (m.set != set) continue;
        Smb3ObjectKind kind;
        kind.name = NameOf(set, m.isStatic, m.slot, &m);
        const uint8_t bank = m.isStatic ? static_cast<uint8_t>(m.slot / 16) : static_cast<uint8_t>(m.slot / 15);
        const uint8_t id = m.isStatic ? static_cast<uint8_t>(m.slot % 16) : static_cast<uint8_t>((m.slot % 15 + 1) << 4 | 0x02);
        kind.object.b = {static_cast<uint8_t>(bank << 5), 0x00, id};
        for (size_t k = 3; k < Smb3ObjectSize(tileset, kind.object.b[0], id); ++k) kind.object.b.push_back(0x03);
        out.push_back(std::move(kind));
    }
    return out;
}

std::vector<Smb3NamedSlot> Smb3NamedSlots() {
    std::vector<Smb3NamedSlot> out;
    for (int s = static_cast<int>(Smb3ObjectSet::Plains); s <= static_cast<int>(Smb3ObjectSet::Airship); ++s) {
        const Smb3ObjectSet set = static_cast<Smb3ObjectSet>(s);
        for (const auto& [key, name] : OwnNames(set)) out.push_back({set, key.first, key.second, name});
        for (const auto& [key, name] : kShared) {
            if (!OwnNames(set).count(key)) out.push_back({set, key.first, key.second, name});
        }
    }
    return out;
}

bool Smb3SlotMeasured(Smb3ObjectSet set, bool isStatic, uint8_t slot) {
    return Measured(set, isStatic, slot) != nullptr;
}

const std::vector<Smb3HeaderField>& Smb3HeaderFields() {
    static const std::vector<Smb3HeaderField> kFields = {
        {"Start height", 6, 5, 3, "one of eight heights (SMB3_InitialPlayerYPos), and the camera's with it; a level's own start only"},
        {"Screens", 6, 0, 4, "how many, less one"},
        {"Palette rows 6-7", 7, 0, 2, "$073B"},
        {"Background colour", 7, 2, 3, ""},
        {"Start position", 7, 5, 2, "one of four places across (DATA_21EA01)"},
        {"$0562", 7, 7, 1, "unknown"},
        {"A door's second entrance", 8, 7, 1, "$0379: a door here leads to the second area's other entrance"},
        {"Vertical scroll", 8, 5, 2, "2 holds the camera at the top or the bottom"},
        {"Vertical level", 8, 4, 1, ""},
        {"The second area's tileset", 8, 0, 4, "the area bytes 0-5 point to"},
        {"Entrance", 9, 5, 3, "how the player arrives (a pipe, a fall...)"},
        {"Graphics and palette", 9, 0, 5, "with the next field's two bits"},
        {"Graphics and palette (high)", 10, 4, 2, ""},
        {"Time", 10, 6, 2, "300, 400, 200 or none (SMB3_TimeSettingTable); a level's own start only"},
        {"Music", 10, 0, 4, "SMB3_LevelMusicTable; 12-15 read past its end"},
        {"Layer 3", 11, 0, 4, "water, a tide, clouds..."},
        {"Colours 8-15", 11, 4, 4, "$02BE"},
        {"Layer 2 background", 12, 0, 8, "0 none"},
    };
    return kFields;
}

std::string Smb3SpriteName(uint8_t id) {
    for (const Smb3SpriteNameEntry& s : kSmb3SpriteNames) {
        if (s.id == id) return s.name;
    }
    char text[16];
    std::snprintf(text, sizeof text, "Sprite $%02X", id);
    return text;
}

} // namespace Packs
