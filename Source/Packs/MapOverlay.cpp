#include "Packs/MapOverlay.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Core/Bus.h"
#include "Packs/MapTiles.h"

namespace Packs {

namespace {

// The tables (Tools/Smb3Index/labels.json; SMAS (USA) addresses). Pointers
// are words read with DB = $21, the layout's with bank $2A.
constexpr uint32_t kLayoutPtrs = 0x2AE256;      // SMB3_OverworldLayoutDataAndPointers_Ptrs
constexpr uint32_t kLayoutRoomEnd = 0x2AEDB1;   // DATA_2AEDB1 follows the last world's $FF
constexpr uint32_t kPanelXHiPtrs = 0x21D86B;    // OverworldLevelXCoordinateHiTablePtrs
constexpr uint32_t kPanelYPtrs = 0x21D87D;      // ...YCoordinateAndTilesetTablePtrs
constexpr uint32_t kPanelXPtrs = 0x21D88F;      // ...XCoordinateLoTablePtrs
constexpr uint32_t kPanelSpritePtrs = 0x21D8A1; // SpriteDataListTablePointers
constexpr uint32_t kPanelLevelPtrs = 0x21D8B3;  // LevelDataListTablePointers
constexpr uint32_t kPanelRoomEnd = 0x21E3A5;    // DATA_21E3A5 follows the warp zone's tables
constexpr uint32_t kSpriteFieldPtrs[5] = {0x21E3AD, 0x21E3BD, 0x21E3CD, 0x21E3DD, 0x21E3ED}; // Y, X hi, X lo, ID, prize
constexpr uint32_t kSpriteRoom = 0x21E3FD, kSpriteRoomEnd = 0x21E565;
constexpr uint32_t kStartY = 0x21C96D;          // SMB3_StartingOverworldPlayerYPos
constexpr uint32_t kMusic = 0x21CA0B;           // SMB3_InitialWorldMapMusic
constexpr uint32_t kReturnMusic = 0x218B03;     // WorldMapMusic
constexpr uint32_t kCameraCap = 0x218D04;       // MaxOverworldScreenXPos
constexpr uint32_t kBottomTile = 0x21D7AD;      // DATA_21D7AD
constexpr uint32_t kKeptClears = 0x218000;      // DATA_218000, $40 a world
constexpr uint32_t kRowBits = 0x21D788;         // DATA_21D788: rows 2-9's cleared bits
constexpr uint32_t kEventFirst = 0x218C49;      // DATA_218C49: a world's first event index
constexpr uint32_t kEventIndexes = 0x218C29;    // OverworldEventIndexes
constexpr uint32_t kEventHeader1 = 0x218B2A, kEventHeader2 = 0x218B3B, kEventClearFlags = 0x218B4C,
                   kEventPicture = 0x218B6E, kEventY = 0x218BF6, kEventX = 0x218C07, kEventTile = 0x218C18;
constexpr uint8_t kEventRecords = 17;           // record 0 is what a lock number reads in a world with none
constexpr uint32_t kAirshipSetBase = 0x21E575;  // DATA_21E575: a world's first landing set
constexpr uint32_t kAirshipYPtrs = 0x21E65D, kAirshipXPtrs = 0x21E68D; // SMB3_FleeingAirship{Y,X}PosPtrs
constexpr uint32_t kAirshipRoom = 0x21E6BD, kAirshipRoomEnd = 0x21E7DD;
constexpr uint8_t kWarpZone = 8;
constexpr uint32_t kMapPalettePtrs = 0x29C7BF;  // DATA_29C7BF: a world's map palette rows 4-7
constexpr uint32_t kTileAnimTimes = 0x21E8E9;   // DATA_21E8E9: a world's four tile-animation frame lengths

// A block's room: free intervals [start, end) of one bank, and a place in it
// from the front or the back.
class Room {
public:
    void Add(uint32_t start, uint32_t end) {
        if (end > start) spans_.push_back({start, end});
    }
    // Take out [start, end) wherever it overlaps.
    void Protect(uint32_t start, uint32_t end) {
        std::vector<std::pair<uint32_t, uint32_t>> out;
        for (const auto& [a, b] : spans_) {
            if (end <= a || start >= b) {
                out.push_back({a, b});
                continue;
            }
            if (a < start) out.push_back({a, start});
            if (end < b) out.push_back({end, b});
        }
        spans_ = std::move(out);
    }
    uint32_t Take(size_t size, MapPlacement placement) {
        std::sort(spans_.begin(), spans_.end());
        if (placement == MapPlacement::Front) {
            for (auto& [a, b] : spans_) {
                if (b - a >= size) {
                    const uint32_t at = a;
                    a += static_cast<uint32_t>(size);
                    return at;
                }
            }
        } else {
            for (auto it = spans_.rbegin(); it != spans_.rend(); ++it) {
                if (it->second - it->first >= size) {
                    it->second -= static_cast<uint32_t>(size);
                    return it->second;
                }
            }
        }
        return 0;
    }

private:
    std::vector<std::pair<uint32_t, uint32_t>> spans_;
};

uint16_t Rom16(const Soup::Bus& bus, uint32_t a) {
    return static_cast<uint16_t>(bus.Read8(a) | (bus.Read8(a + 1) << 8));
}

uint32_t Bank21(const Soup::Bus& bus, uint32_t pointers, uint32_t index) {
    return 0x210000u | Rom16(bus, pointers + index * 2u);
}

void Put24(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v >> 16));
}

} // namespace

uint8_t MapSlot(const Map& map) {
    if (map.Node()) return static_cast<uint8_t>(map.cartridgeWorld);
    return (map.style.features & kFeatureWarpZone) ? kWarpZone : map.style.levelsWorld;
}

PanelResolver VanillaPanels(const Soup::Bus& cartridge) {
    return [&cartridge](const PanelContent& content, uint8_t& tileset, uint32_t& level, uint32_t& sprites,
                        std::string& error) {
        if (content.kind != PanelContent::Kind::Vanilla) {
            error = "a panel opens something only a pack can resolve";
            return false;
        }
        const uint32_t world = content.vanilla >> 12;
        if (world > kWarpZone) {
            error = "a vanilla panel names world " + std::to_string(world + 1);
            return false;
        }
        const uint32_t yTable = Bank21(cartridge, kPanelYPtrs, world), xTable = Bank21(cartridge, kPanelXPtrs, world);
        const uint8_t row = static_cast<uint8_t>((content.vanilla >> 8) & 0x0F), x = static_cast<uint8_t>(content.vanilla);
        for (uint32_t i = 0; i < xTable - yTable; ++i) {
            const uint8_t y = cartridge.Read8(yTable + i);
            if ((y >> 4) != row || cartridge.Read8(xTable + i) != x) continue;
            tileset = static_cast<uint8_t>(y & 0x0F);
            auto ptr = [&](uint32_t table) {
                const uint32_t at = Bank21(cartridge, table, world) + 3 * i;
                return cartridge.Read8(at) | (cartridge.Read8(at + 1) << 8) | (static_cast<uint32_t>(cartridge.Read8(at + 2)) << 16);
            };
            level = ptr(kPanelLevelPtrs);
            sprites = ptr(kPanelSpritePtrs);
            return true;
        }
        char text[64];
        std::snprintf(text, sizeof text, "world %u has no panel at row %u, column %u", world + 1, row, x);
        error = text;
        return false;
    };
}

std::optional<Games::Smb3MapOverlay> BuildMapOverlay(const Map& map, const Soup::Bus& cartridge,
                                                     const PanelResolver& resolve, MapPlacement placement,
                                                     std::string& error) {
    const uint8_t slot = MapSlot(map);
    if (slot > kWarpZone) {
        error = "a map's levels must count as a world from 1 to 8";
        return std::nullopt;
    }
    if (map.screens < 1 || map.screens > Map::kMaxScreens ||
        map.layout.size() != static_cast<size_t>(map.screens) * Map::kScreenBytes) {
        error = "the layout is not 1-4 whole screens";
        return std::nullopt;
    }
    Games::Smb3MapOverlay out;
    out.world = slot;
    out.hasStart = map.hasStart;
    out.startScreen = map.start.screen;
    out.startColumn = map.start.column;
    out.startRow = map.start.row;
    out.screens = map.screens;
    out.features = map.style.features;
    out.darkScreens = map.style.darkScreens;
    out.stillChars = ClassifyMapTiles(map, cartridge).stillChars;
    auto patch = [&](uint32_t address, std::vector<uint8_t> bytes) { out.rom.push_back({address, std::move(bytes)}); };
    auto pointTo = [&](uint32_t pointers, uint32_t index, uint32_t address) {
        patch(pointers + index * 2u, {static_cast<uint8_t>(address), static_cast<uint8_t>(address >> 8)});
    };

    // The layout and its $FF, in bank $2A.
    {
        Room room;
        room.Add(0x2A0000u | Rom16(cartridge, kLayoutPtrs), kLayoutRoomEnd);
        std::vector<uint8_t> bytes = map.layout;
        bytes.push_back(0xFF);
        const uint32_t at = room.Take(bytes.size(), placement);
        if (at == 0) {
            error = "the layout does not fit";
            return std::nullopt;
        }
        patch(at, std::move(bytes));
        pointTo(kLayoutPtrs, slot, at);
    }

    // The panels: a screen's first index (4), Y and tileset, X, the sprite
    // and level pointers. The warp zone's own tables stay unless this is its
    // slot: they are the last of the block.
    {
        const size_t n = map.panels.size();
        if (n == 0 || n > 0xFF) {
            error = "a map needs 1-255 panels";
            return std::nullopt;
        }
        std::vector<uint8_t> xhi, y, x, sprites, levels;
        for (int screen = 0; screen < std::max<int>(4, map.screens); ++screen) { // (read by the player's screen)
            size_t first = 0;
            while (first < n && map.panels[first].cell.screen < screen) ++first;
            xhi.push_back(static_cast<uint8_t>(first));
        }
        for (const MapPanel& panel : map.panels) {
            uint8_t tileset = 0;
            uint32_t level = 0, list = 0;
            if (!resolve(panel.content, tileset, level, list, error)) return std::nullopt;
            y.push_back(static_cast<uint8_t>((panel.cell.row << 4) | (tileset & 0x0F)));
            x.push_back(static_cast<uint8_t>((panel.cell.screen << 4) | panel.cell.column));
            Put24(sprites, list);
            Put24(levels, level);
        }
        Room room;
        const uint32_t warpTables = Bank21(cartridge, kPanelXHiPtrs, kWarpZone);
        room.Add(Bank21(cartridge, kPanelXHiPtrs, 0), slot == kWarpZone ? kPanelRoomEnd : warpTables);
        std::vector<uint8_t> bytes = xhi;
        for (const auto* part : {&y, &x, &sprites, &levels}) bytes.insert(bytes.end(), part->begin(), part->end());
        // (the X table follows the Y table, as the randomizer's walker relies on)
        const uint32_t at = room.Take(bytes.size(), placement);
        if (at == 0) {
            error = "the panels do not fit";
            return std::nullopt;
        }
        patch(at, std::move(bytes));
        pointTo(kPanelXHiPtrs, slot, at);
        const uint32_t first = at + static_cast<uint32_t>(xhi.size()); // (4, or a wide map's screens)
        pointTo(kPanelYPtrs, slot, first);
        pointTo(kPanelXPtrs, slot, static_cast<uint32_t>(first + n));
        pointTo(kPanelSpritePtrs, slot, static_cast<uint32_t>(first + 2 * n));
        pointTo(kPanelLevelPtrs, slot, static_cast<uint32_t>(first + 5 * n));
    }

    // The preset's look: its map palette and tile-animation timing for the slot.
    if (map.style.preset > kWarpZone) {
        error = "a map's preset is one of the nine worlds";
        return std::nullopt;
    }
    patch(kMapPalettePtrs + slot * 2u, {cartridge.Read8(kMapPalettePtrs + map.style.preset * 2u),
                                        cartridge.Read8(kMapPalettePtrs + map.style.preset * 2u + 1)});
    {
        std::vector<uint8_t> times;
        for (uint32_t i = 0; i < 4; ++i) times.push_back(cartridge.Read8(kTileAnimTimes + map.style.preset * 4u + i));
        patch(kTileAnimTimes + slot * 4u, std::move(times));
    }

    // The slot's own bytes.
    patch(kMusic + slot, {map.music});
    patch(kReturnMusic + slot, {map.returnMusic});
    patch(kBottomTile + slot, {map.bottomTile});
    if (slot == kWarpZone) return out; // its map has nothing below

    patch(kCameraCap + slot, {map.cameraCap});
    if (map.hasStart) patch(kStartY + slot, {static_cast<uint8_t>(map.start.row << 4)});
    auto rowBit = [&](uint8_t row) -> uint8_t { return row >= 2 && row <= 9 ? cartridge.Read8(kRowBits + row - 2u) : 0; };
    {
        std::vector<uint8_t> kept(0x40, 0);
        for (const MapCell& cell : map.keptClears) {
            if (cell.screen < 4 && cell.column < 16) kept[cell.screen * 16u + cell.column] |= rowBit(cell.row);
        }
        patch(kKeptClears + slot * 0x40u, std::move(kept));
        if (out.Wide()) {
            // A wide map's: its own, the slot's having room for 4 screens.
            out.keptWide.assign(Games::Smb3MapOverlay::kWideClearsBytes, 0);
            for (const MapCell& cell : map.keptClears) {
                if (cell.screen < 15 && cell.column < 16) out.keptWide[cell.screen * 16u + cell.column] |= rowBit(cell.row);
            }
        }
    }

    // The map sprites: five fields of nine, together, never over world 8's
    // (the pause menu's world-select save copies those by address).
    {
        Room room;
        room.Add(kSpriteRoom, kSpriteRoomEnd);
        for (uint32_t pointers : kSpriteFieldPtrs) {
            const uint32_t world8 = Bank21(cartridge, pointers, 7);
            room.Protect(world8, world8 + Map::kSpriteSlots);
        }
        std::vector<uint8_t> bytes;
        for (int field = 0; field < 5; ++field) {
            for (const MapSprite& sprite : map.sprites) {
                const uint8_t values[5] = {sprite.y, static_cast<uint8_t>(sprite.x >> 8), static_cast<uint8_t>(sprite.x),
                                           sprite.id, sprite.prize};
                bytes.push_back(values[field]);
            }
        }
        const uint32_t at = room.Take(bytes.size(), placement);
        if (at == 0) {
            error = "the map sprites do not fit";
            return std::nullopt;
        }
        patch(at, std::move(bytes));
        for (uint32_t field = 0; field < 5; ++field) pointTo(kSpriteFieldPtrs[field], slot, at + field * Map::kSpriteSlots);
    }

    // The locks: the slot's four event indices, each naming a record of the
    // pool's (from record 1 on, or from the last back), 0 for none.
    {
        std::vector<uint8_t> indexes(4, 0);
        uint8_t next = placement == MapPlacement::Front ? 1 : kEventRecords - 1;
        for (const MapLock& lock : map.locks) {
            if (lock.number < 1 || lock.number > 4 || indexes[lock.number - 1u] != 0) {
                error = "lock numbers are 1-4, each once";
                return std::nullopt;
            }
            if (rowBit(lock.cell.row) == 0) {
                error = "a lock's cell must be on rows 2-9";
                return std::nullopt;
            }
            const uint8_t record = next;
            next = placement == MapPlacement::Front ? next + 1 : next - 1;
            indexes[lock.number - 1u] = record;
            const MapCell& c = lock.cell;
            const uint16_t vram = static_cast<uint16_t>(0x07C0 + (c.screen & 1) * 0x400 + c.row * 0x40 + c.column * 2);
            patch(kEventHeader1 + record, {static_cast<uint8_t>(vram >> 8)});
            patch(kEventHeader2 + record, {static_cast<uint8_t>(vram)});
            patch(kEventClearFlags + record * 2u, {static_cast<uint8_t>((c.screen << 4) | c.column), rowBit(c.row)});
            std::vector<uint8_t> picture;
            for (uint16_t word : lock.picture) {
                picture.push_back(static_cast<uint8_t>(word));
                picture.push_back(static_cast<uint8_t>(word >> 8));
            }
            patch(kEventPicture + record * 8u, std::move(picture));
            patch(kEventY + record, {static_cast<uint8_t>(c.row << 4)});
            patch(kEventX + record, {static_cast<uint8_t>((c.column << 4) | c.screen)});
            patch(kEventTile + record, {lock.tile});
        }
        patch(kEventIndexes + cartridge.Read8(kEventFirst + slot), std::move(indexes));
    }

    // The airship's three landing sets: the slot's own three pointer entries
    // in each table, to six Y bytes and six X bytes (column << 4 | screen).
    {
        Room room;
        room.Add(kAirshipRoom, kAirshipRoomEnd);
        const uint32_t base = cartridge.Read8(kAirshipSetBase + slot);
        for (uint32_t k = 0; k < 3; ++k) {
            std::vector<uint8_t> ys, xs;
            for (const MapCell& c : map.airshipSpots[k]) {
                ys.push_back(static_cast<uint8_t>(c.row << 4));
                xs.push_back(static_cast<uint8_t>((c.column << 4) | c.screen));
            }
            const uint32_t yAt = room.Take(6, placement), xAt = room.Take(6, placement);
            if (yAt == 0 || xAt == 0) {
                error = "the airship's landings do not fit";
                return std::nullopt;
            }
            patch(yAt, std::move(ys));
            patch(xAt, std::move(xs));
            pointTo(kAirshipYPtrs, base + k, yAt);
            pointTo(kAirshipXPtrs, base + k, xAt);
        }
    }
    return out;
}

} // namespace Packs
