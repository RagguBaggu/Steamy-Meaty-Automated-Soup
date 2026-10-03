// The counted item box (docs/ITEM_BOX_PLAN.md), SMB3's view of it: the
// map's box shows the file's inventory (Options::inventory) as one slot per
// kind held, and reads every change the cartridge's own box routines make --
// a use and its compaction, a Toad house chest or the king putting an item
// in -- back as a count change. The box itself, its cursor, paging, use
// dispatch and drawing, stays the cartridge's. Another game's item sits in
// its slot as a placeholder id the cartridge has none of ($0E up,
// LevelEngine::BoxGuests): drawn here, and used through UseGuestBoxItem.

#include "Games/SMB3/Game.h"

#include <algorithm>
#include <string>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Inventory.h"
#include "Randomizer/ItemSprites.h"
#include "Randomizer/Items.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kSlots = 0x1C;   // IndividualPlayerData::ReserveSlots' size
constexpr uint32_t kPlayer2 = 0x23; // Luigi's half
constexpr uint8_t kGuestFirst = 0x0E;
constexpr uint8_t kIds = 0x20;      // box ids this view uses: SMB3's 1-$0D, then the guests'

// The outlines' bank (kBoxOutlinesBank): guest id k's outline at tiles
// $20+2k/$21+2k over $30+2k/$31+2k, in sprite palette 0 (colour 1: SMB3's
// own outline colour); the badges -- which game an item is from -- at $40 up,
// in sprite palette 1 (colour 1 white, colour 2 black).
constexpr uint16_t kOutlineTiles = 0x20;
constexpr uint16_t kBadgeTiles = 0x40;
// SMB3's own outline of the Mushroom, the open box's first item tile
// (DATA_21EE39), on BG1's characters: what colour of BG palette 0 an outline is.
constexpr uint16_t kSmb3OutlineTile = 0x2BF;

// A pixel of a 4bpp SNES tile (32 bytes, planes 0/1 then 2/3 by row).
uint8_t TilePixel(const uint8_t* tile, int x, int y) {
    const int bit = 7 - x;
    return static_cast<uint8_t>(((tile[2 * y] >> bit) & 1) | (((tile[2 * y + 1] >> bit) & 1) << 1) |
                                (((tile[16 + 2 * y] >> bit) & 1) << 2) | (((tile[16 + 2 * y + 1] >> bit) & 1) << 3));
}

void SetTilePixel(uint8_t* tile, int x, int y, uint8_t color) {
    const uint8_t bit = static_cast<uint8_t>(1u << (7 - x));
    const int bytes[4] = {2 * y, 2 * y + 1, 16 + 2 * y, 16 + 2 * y + 1};
    for (int p = 0; p < 4; ++p) {
        if ((color >> p) & 1) {
            tile[bytes[p]] |= bit;
        } else {
            tile[bytes[p]] = static_cast<uint8_t>(tile[bytes[p]] & ~bit);
        }
    }
}

// The badges' letters, 3x5: SMB1 "1", The Lost Levels "L", SMB2 "2" -- by
// Randomizer's game index (0-2). SMB3's own items need none.
constexpr char kBadgeGlyphs[3][5][4] = {
    {".#.", "##.", ".#.", ".#.", "###"},
    {"#..", "#..", "#..", "#..", "###"},
    {"##.", "..#", ".#.", "#..", "###"},
};

// A kind's box id: SMB3's own item number, or a placeholder from $0E in the
// inventory's order of the other games' kinds. 0: none.
uint8_t BoxId(uint16_t kind) {
    if (Randomizer::InventoryKindGame(kind) == 3) return Randomizer::InventoryKindItem(kind);
    uint8_t id = kGuestFirst;
    for (uint16_t k : Randomizer::InventoryKinds()) {
        if (Randomizer::InventoryKindGame(k) == 3) continue;
        if (k == kind) return id;
        ++id;
    }
    return 0;
}

uint16_t KindOfBoxId(uint8_t id) {
    for (uint16_t k : Randomizer::InventoryKinds()) {
        if (BoxId(k) == id) return k;
    }
    return 0;
}

} // namespace

void Game::SyncCountedBox() {
    if (!options_.countedBox) {
        boxMirrored_ = false;
        UnpackCountedBox();
        return;
    }
    // Only between the box's own steps: closed and idle, or open and taking
    // input -- not while it draws a row (states 1-3), shows an item's puff
    // ($0423) or waits on Archipelago's box offer.
    const bool open = R8(Ram::Global_OpenReserveBoxFlag) != 0;
    if (R8(Ram::Global_ReserveBoxState) != (open ? 0x04 : 0x00) || R8(0x0423) != 0 || boxOffer_.pending) {
        return;
    }
    auto count = [this](uint16_t kind) {
        const auto it = options_.inventory.find(kind);
        return it == options_.inventory.end() ? 0 : static_cast<int>(it->second);
    };
    auto reusable = [this](uint8_t id) {
        return id <= 0x0D && Randomizer::InventoryReusable(Randomizer::InventoryKind(3, id)) &&
               ((options_.restock >> id) & 1) != 0;
    };
    // What the slots should hold: each kind held, in the inventory's order.
    auto desired = [&]() {
        std::array<uint8_t, kSlots> out{};
        size_t n = 0;
        for (uint16_t kind : Randomizer::InventoryKinds()) {
            const uint8_t id = BoxId(kind);
            if (id != 0 && n < kSlots && (count(kind) > 0 || reusable(id))) out[n++] = id;
        }
        return out;
    };
    const uint32_t box = IndividualPlayerData::ReserveSlots(0);
    // Read back: each item's occurrences in both boxes against the mirror's.
    // The first time (a module just started -- or the toggle just turned on,
    // with the cartridge's own box full of items) only what is extra counts.
    if (!boxMirrored_) boxMirror_ = desired();
    std::array<std::array<int, kIds>, 2> found{};
    std::array<int, kIds> mirrored{};
    for (uint32_t p = 0; p < 2; ++p) {
        for (uint32_t s = 0; s < kSlots; ++s) {
            const uint8_t id = R8(box + p * kPlayer2 + s);
            if (id < kIds) ++found[p][id];
        }
    }
    for (uint32_t s = 0; s < kSlots; ++s) {
        if (boxMirror_[s] < kIds) ++mirrored[boxMirror_[s]];
    }
    for (uint8_t id = 0x01; id < kIds; ++id) {
        const uint16_t kind = id <= 0x0D ? Randomizer::InventoryKind(3, id) : KindOfBoxId(id);
        if (kind == 0) continue;
        // A use (or a chest) touches one player's box: each box against the
        // mirror, summed. Counting the cartridge's own boxes the first time,
        // the fuller of the two -- Archipelago used to put every item in both.
        int delta = boxMirrored_ ? (found[0][id] - mirrored[id]) + (found[1][id] - mirrored[id])
                                 : std::max(found[0][id], found[1][id]) - mirrored[id];
        if (delta < 0 && (!boxMirrored_ || reusable(id))) delta = 0; // (a reusable item is never used up)
        if (delta == 0) continue;
        inventoryChanges_.push_back({kind, delta});
        const int now = std::clamp(count(kind) + delta, 0, 9999);
        if (now == 0) {
            options_.inventory.erase(kind);
        } else {
            options_.inventory[kind] = static_cast<uint16_t>(now);
        }
    }
    // Write the view back where it differs, in both boxes, and have an open
    // box redraw its items (CODE_29DB90's step, the cursor to the first).
    const std::array<uint8_t, kSlots> want = desired();
    bool differs = false;
    for (uint32_t p = 0; p < 2; ++p) {
        for (uint32_t s = 0; s < kSlots; ++s) differs = differs || R8(box + p * kPlayer2 + s) != want[s];
    }
    boxMirror_ = want;
    boxMirrored_ = true;
    if (!differs) return;
    for (uint32_t p = 0; p < 2; ++p) {
        for (uint32_t s = 0; s < kSlots; ++s) W8(box + p * kPlayer2 + s, want[s]);
    }
    if (open) {
        W8(Ram::Overworld_ReserveBoxPageIndex, 0x00);
        W8(0x041B, 0x0C);
        W8(Ram::Global_ReserveBoxState, 0x03);
        W8(Ram::Overworld_ReserveBoxSlotIndex, 0x00);
        W8(0x041E, 0x48);
    }
}

void Game::UnpackCountedBox() {
    // The box turned off with counts still in the file's inventory (the
    // user, 2026-10-01, after a Yes to the menu's warning): the cartridge's
    // box gets them back as single items, in this order, as many as its 28
    // slots hold -- the rest, and every other game's item, are gone. Both
    // players' boxes get the list, as both saw the counts. Waiting starts
    // (InventoryPendingKind) are not box items and stay.
    static constexpr uint8_t kOrder[] = {
        0x0C,             // Warp Whistle
        0x0B,             // Hammer
        0x08,             // P-Wing
        0x0A,             // Anchor
        0x07,             // Jugem's Cloud
        0x0D,             // Music Box (not in the user's list: with the map's tools)
        0x06, 0x05, 0x04, // the suits: Hammer, Tanooki, Frog
        0x09,             // Starman
        0x03,             // Super Leaf
        0x02,             // Fire Flower
        0x01,             // Super Mushroom
    };
    bool any = false;
    for (uint16_t kind : Randomizer::InventoryKinds()) {
        const auto it = options_.inventory.find(kind);
        any = any || (it != options_.inventory.end() && it->second > 0);
    }
    if (!any) return;
    // Only with the box closed and idle (SyncCountedBox's own rule).
    if (R8(Ram::Global_OpenReserveBoxFlag) != 0 || R8(Ram::Global_ReserveBoxState) != 0x00 || R8(0x0423) != 0 ||
        boxOffer_.pending) {
        return;
    }
    std::array<uint8_t, kSlots> slots{};
    size_t n = 0;
    for (uint8_t id : kOrder) {
        const auto it = options_.inventory.find(Randomizer::InventoryKind(3, id));
        for (unsigned c = 0; it != options_.inventory.end() && c < it->second && n < kSlots; ++c) slots[n++] = id;
    }
    const uint32_t box = IndividualPlayerData::ReserveSlots(0);
    for (uint32_t p = 0; p < 2; ++p) {
        for (uint32_t s = 0; s < kSlots; ++s) W8(box + p * kPlayer2 + s, slots[s]);
    }
    for (uint16_t kind : Randomizer::InventoryKinds()) {
        const auto it = options_.inventory.find(kind);
        if (it == options_.inventory.end()) continue;
        if (it->second > 0) inventoryChanges_.push_back({kind, -static_cast<int>(it->second)});
        options_.inventory.erase(it);
    }
}

bool Game::UseGuestBoxItem(uint8_t id) {
    // Another game's item used from the box: whether it may be (Archipelago's
    // caps for that game, Options::boxGuestPowerUpCap / boxGuestStar), and if
    // so, its use for the app to carry out (TakeInventoryUses: the game's
    // profiles, or its next level's start). The count goes down as the
    // cartridge takes the slot out (SyncCountedBox reads it back).
    const uint16_t kind = KindOfBoxId(id);
    if (kind == 0) return false;
    const uint8_t game = Randomizer::InventoryKindGame(kind), item = Randomizer::InventoryKindItem(kind);
    const int cap = options_.boxGuestPowerUpCap[game];
    bool allowed = true;
    if (game != 2 && item == Randomizer::kInventoryMushroom) allowed = cap < 0 || cap >= 1;
    if (item == Randomizer::kInventoryFireFlower) allowed = cap < 0 || cap >= 2;
    if (item == Randomizer::kInventoryStarman) allowed = options_.boxGuestStar[game];
    if (!allowed) return false;
    inventoryUses_.push_back(kind);
    return true;
}

uint8_t Game::ChestGuestItem(uint8_t chest) {
    // A Toad house chest holding another game's item (Options::chestMap, by
    // the house's map panel -- chestPanel_, taken as the house was entered --
    // and the chest, 0-2): its placeholder id.
    const auto& houses = Randomizer::Smb3ToadHouses();
    const uint16_t panel = chestPanel_;
    for (size_t h = 0; h < houses.size(); ++h) {
        if (houses[h] != panel) continue;
        const size_t index = h * 3 + std::min<uint8_t>(chest, 2);
        return index < options_.chestMap.size() ? BoxId(options_.chestMap[index]) : 0;
    }
    return 0;
}

void Game::DrawCountedBoxNumbers() {
    // The counted box's overlay (guest objects): while the box is open and
    // settled, another game's item drawn in its slot (its own game's sprite,
    // decoded from the ROM: a guest bank of its own) and, on the map, each
    // visible slot's count, in the status bar's own digits, in the box's
    // bottom border under its icon (the box has no free row: CODE_29D93D's
    // four rows are all it has; a reusable item shows none); and in a Toad
    // house, another game's item rising out of its chest. The digits are BG
    // tiles ($290-$299, palette 0, BG1's characters): a guest bank of this
    // frame's VRAM carries them as sprite tiles, with BG palette 0 as its
    // sprite palette 0.
    const bool open = options_.countedBox && R8(Ram::Global_OpenReserveBoxFlag) != 0 &&
                      R8(Ram::Global_ReserveBoxState) == 0x04;
    const uint8_t chestItem = R8(Ram::NorSpr035_ToadHouseChestItem_ItemToGive);
    const bool chestGuest = options_.countedBox && !onMap_ && R8(Ram::Level_NorSpr_CurrentStatus) != 0 &&
                            R8(Ram::Level_NorSpr_SpriteID) == Def::SpriteID_NorSpr035_ToadHouseChestItem &&
                            chestItem >= kGuestFirst && KindOfBoxId(chestItem) != 0;
    if (!open && !chestGuest) {
        if (boxNumbersShown_) {
            ppu_.ClearOverlayObjs();
            boxNumbersShown_ = false;
        }
        return;
    }
    const Soup::PPU::DebugBGConfig bg = ppu_.DebugBG();
    if (open && onMap_) {
        const uint32_t bgChars = static_cast<uint32_t>(bg.nba[0] & 0x0F) * 0x1000;     // words
        const uint32_t objChars = static_cast<uint32_t>(bg.obsel & 0x07) * 0x2000;     // words
        std::vector<uint8_t> vram(ppu_.DebugVRAM(), ppu_.DebugVRAM() + 0x10000);
        for (uint32_t d = 0; d < 10; ++d) {
            const uint32_t from = ((bgChars + (0x290 + d) * 16) * 2) & 0xFFFF;
            const uint32_t to = ((objChars + d * 16) * 2) & 0xFFFF;
            std::copy_n(ppu_.DebugVRAM() + from, 32, vram.begin() + to);
        }
        std::vector<uint8_t> colors(ppu_.DebugCGRAM() + 0x100, ppu_.DebugCGRAM() + 0x200);
        std::copy_n(ppu_.DebugCGRAM(), 32, colors.begin()); // sprite palette 0 = BG palette 0
        ppu_.SetGuestBank(kBoxNumbersBank, vram.data(), colors.data());
    }

    // The other games' icons: a bank of their sprites, built once. Guest id
    // k's 16x16 at tiles 2k/2k+1 over 2k+16/2k+17 (OBJ base 0), in sprite
    // palette k.
    if (!boxIconsBuilt_) {
        std::vector<uint8_t> icons(0x10000, 0), iconColors(0x100, 0);
        boxOutlineVram_.assign(0x10000, 0);
        for (uint8_t id = kGuestFirst; id < kGuestFirst + 8; ++id) {
            const uint16_t kind = KindOfBoxId(id);
            if (kind == 0) continue;
            const uint8_t k = static_cast<uint8_t>(id - kGuestFirst);
            const uint32_t item = Randomizer::MakeItem(Randomizer::InventoryKindGame(kind), Randomizer::ItemKind::InventoryItem,
                                                       Randomizer::InventoryKindItem(kind));
            std::array<std::array<uint8_t, 32>, 4> tiles{};
            std::array<uint16_t, 16> cols{};
            if (!Randomizer::ItemSpriteTiles(bus_, item, tiles, cols)) continue;
            const uint32_t t[4] = {2u * k, 2u * k + 1, 2u * k + 16, 2u * k + 17};
            for (int q = 0; q < 4; ++q) std::copy(tiles[q].begin(), tiles[q].end(), icons.begin() + t[q] * 32);
            for (int c = 0; c < 16; ++c) {
                iconColors[static_cast<size_t>(k * 32 + c * 2)] = static_cast<uint8_t>(cols[static_cast<size_t>(c)]);
                iconColors[static_cast<size_t>(k * 32 + c * 2 + 1)] = static_cast<uint8_t>(cols[static_cast<size_t>(c)] >> 8);
            }
            // Its outline, as SMB3's own unselected items are drawn: the
            // sprite's darkest colour (its own outline and inner lines) and
            // the edge of its silhouette, in one colour.
            uint8_t px[16][16];
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) px[y][x] = TilePixel(tiles[(y / 8) * 2 + x / 8].data(), x % 8, y % 8);
            }
            auto luma = [&](uint8_t c) {
                const uint16_t v = cols[c];
                return 3 * (v & 0x1F) + 6 * ((v >> 5) & 0x1F) + ((v >> 10) & 0x1F);
            };
            int darkest = -1, opaque = 0, ofDarkest = 0;
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    if (px[y][x] == 0) continue;
                    ++opaque;
                    if (darkest < 0 || luma(px[y][x]) < luma(static_cast<uint8_t>(darkest))) darkest = px[y][x];
                }
            }
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) ofDarkest += darkest >= 0 && px[y][x] == darkest;
            }
            // (A sprite mostly of its darkest colour would come out solid:
            // only its edge, then.)
            const bool lines = darkest >= 0 && ofDarkest * 2 < opaque;
            auto clear = [&](int x, int y) { return x < 0 || y < 0 || x > 15 || y > 15 || px[y][x] == 0; };
            const uint32_t o[4] = {kOutlineTiles + 2u * k, kOutlineTiles + 2u * k + 1, kOutlineTiles + 2u * k + 16,
                                   kOutlineTiles + 2u * k + 17};
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    if (px[y][x] == 0) continue;
                    const bool edge = clear(x - 1, y) || clear(x + 1, y) || clear(x, y - 1) || clear(x, y + 1);
                    if (!edge && !(lines && px[y][x] == darkest)) continue;
                    SetTilePixel(boxOutlineVram_.data() + o[(y / 8) * 2 + x / 8] * 32, x % 8, y % 8, 1);
                }
            }
        }
        // The badges: the letter in white with a black rim, in an 8x8 tile.
        for (int g = 0; g < 3; ++g) {
            uint8_t* tile = boxOutlineVram_.data() + (kBadgeTiles + g) * 32;
            auto lit = [&](int x, int y) {
                const int gx = x - 2, gy = y - 1;
                return gx >= 0 && gx < 3 && gy >= 0 && gy < 5 && kBadgeGlyphs[g][gy][gx] == '#';
            };
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    bool rim = false;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) rim = rim || lit(x + dx, y + dy);
                    }
                    if (lit(x, y)) {
                        SetTilePixel(tile, x, y, 1);
                    } else if (rim) {
                        SetTilePixel(tile, x, y, 2);
                    }
                }
            }
        }
        boxOutlineColor_ = -1;
        ppu_.SetGuestBank(kBoxIconsBank, icons.data(), iconColors.data());
        boxIconsBuilt_ = true;
    }
    if (open) {
        // The outlines' colour: the one of BG palette 0's colours SMB3's own
        // outline tile draws its lines in, as the palette stands now. The
        // tile is the box's fill ($7665) and the lines ($5581), about half
        // each: the lines are the darker.
        const uint32_t bgChars = static_cast<uint32_t>(bg.nba[0] & 0x0F) * 0x1000; // words
        const uint8_t* native = ppu_.DebugVRAM() + (((bgChars + kSmb3OutlineTile * 16) * 2) & 0xFFFF);
        auto cgram = [this](int c) { return ppu_.DebugCGRAM()[2 * c] | (ppu_.DebugCGRAM()[2 * c + 1] << 8); };
        auto luma = [&cgram](int c) {
            const int v = cgram(c);
            return 3 * (v & 0x1F) + 6 * ((v >> 5) & 0x1F) + ((v >> 10) & 0x1F);
        };
        int index = 0;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const int c = TilePixel(native, x, y);
                if (c != 0 && (index == 0 || luma(c) < luma(index))) index = c;
            }
        }
        const int color = cgram(index != 0 ? index : 1);
        if (color != boxOutlineColor_) {
            std::vector<uint8_t> colors(0x100, 0);
            colors[2] = static_cast<uint8_t>(color);
            colors[3] = static_cast<uint8_t>(color >> 8);
            colors[32 + 2] = 0xFF; // palette 1: colour 1 white, colour 2 black (zero)
            colors[32 + 3] = 0x7F;
            ppu_.SetGuestBank(kBoxOutlinesBank, boxOutlineVram_.data(), colors.data());
            boxOutlineColor_ = color;
        }
    }
    auto icon = [](uint8_t id, int x, uint8_t y) {
        Soup::PPU::GuestObj o;
        o.x = static_cast<int16_t>(x);
        o.y = y;
        o.tile = static_cast<uint16_t>(2 * (id - kGuestFirst));
        o.attr = static_cast<uint8_t>(0x30 | ((id - kGuestFirst) << 1)); // priority 3, its palette
        o.large = true;
        o.bank = kBoxIconsBank;
        o.obsel = 0x00; // 8x8 / 16x16, characters at 0
        return o;
    };
    auto outline = [&icon](uint8_t id, int x, uint8_t y) {
        Soup::PPU::GuestObj o = icon(id, x, y);
        o.tile = static_cast<uint16_t>(kOutlineTiles + 2 * (id - kGuestFirst));
        o.attr = 0x30; // priority 3, palette 0
        o.bank = kBoxOutlinesBank;
        return o;
    };
    // Which game it is from, over the icon's top-right corner (SMB1 and The
    // Lost Levels draw their items alike).
    auto badge = [this](uint8_t id, int x, uint8_t y) {
        Soup::PPU::GuestObj o;
        o.x = static_cast<int16_t>(x + 9);
        o.y = static_cast<uint8_t>(y - 1);
        o.tile = static_cast<uint16_t>(kBadgeTiles + std::min<uint8_t>(Randomizer::InventoryKindGame(KindOfBoxId(id)), 2));
        o.attr = 0x32; // priority 3, palette 1
        o.bank = kBoxOutlinesBank;
        o.obsel = 0x00;
        return o;
    };

    std::vector<Soup::PPU::GuestObj> objs;
    if (chestGuest) {
        // CODE_28C297's place for it (Y - 1, X), blinking as it does once it
        // has come to rest in the box's row (CODE_28C28F).
        const uint8_t y = R8(Ram::Level_NorSpr_YPosLo);
        if (!(y >= 0xC8 && (R8(Ram::Global_FrameCounter) & 0x18) == 0)) {
            const int x = R8(Ram::Level_NorSpr_XPosLo);
            if (boxOutlineColor_ >= 0) objs.push_back(badge(chestItem, x, static_cast<uint8_t>(y - 1)));
            objs.push_back(icon(chestItem, x, static_cast<uint8_t>(y - 1)));
        }
    }
    // As SMB3 draws its own: the item under the cursor in colour, the rest
    // outlined (CODE_29DF1D's sprite over the box's outline tiles), the
    // cursor's item blinking while $A8 is set.
    const uint8_t cursor = R8(Ram::Overworld_ReserveBoxSlotIndex);
    const bool blinkOff = R8(0x00A8) != 0 && (R8(Ram::Global_FrameCounter) & 0x18) == 0;
    const uint32_t player = R8(Ram::Level_Player_CurrentCharacter) != 0 ? kPlayer2 : 0;
    const uint8_t page = R8(Ram::Overworld_ReserveBoxPageIndex);
    for (uint32_t i = 0; open && i < 7; ++i) {
        const uint8_t id = R8(IndividualPlayerData::ReserveSlots(0) + player + page + i);
        const uint16_t kind = id <= 0x0D ? Randomizer::InventoryKind(3, id) : KindOfBoxId(id);
        if (id == 0 || kind == 0) continue;
        const int x = 0x48 + 24 * static_cast<int>(i);
        if (id >= kGuestFirst) { // the cursor's own Y: the item row
            objs.push_back(badge(id, x, 0xC7));
            objs.push_back(i == cursor && !blinkOff ? icon(id, x, 0xC7) : outline(id, x, 0xC7));
        }
        if (!onMap_) continue; // (a Toad house's box: the counts are the map's to show)
        if (id <= 0x0D && Randomizer::InventoryReusable(kind) && ((options_.restock >> id) & 1) != 0) continue;
        const auto it = options_.inventory.find(kind);
        const unsigned n = std::min<unsigned>(it == options_.inventory.end() ? 0 : it->second, 999);
        const std::string digits = std::to_string(n);
        // Centred under the icon (cursor X $48 + 24 a slot, 16 wide).
        const int x0 = x + 8 - 4 * static_cast<int>(digits.size());
        for (size_t k = 0; k < digits.size(); ++k) {
            Soup::PPU::GuestObj o;
            o.x = static_cast<int16_t>(x0 + 8 * static_cast<int>(k));
            o.y = 0xD7; // line 216: the border row
            o.tile = static_cast<uint16_t>(digits[k] - '0');
            o.attr = 0x30; // priority 3, palette 0
            o.bank = kBoxNumbersBank;
            o.obsel = bg.obsel;
            objs.push_back(o);
        }
    }
    ppu_.SetOverlayObjs(objs);
    boxNumbersShown_ = true;
}

} // namespace Games::SMB3
