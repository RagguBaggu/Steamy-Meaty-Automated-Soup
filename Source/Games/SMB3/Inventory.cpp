// The counted item box (docs/ITEM_BOX_PLAN.md), SMB3's view of it: the
// map's box shows the file's inventory (Options::inventory) as one slot per
// kind held, and reads every change the cartridge's own box routines make --
// a use and its compaction, a Toad house chest or the king putting an item
// in -- back as a count change. The box itself, its cursor, paging, use
// dispatch and drawing, stays the cartridge's.

#include "Games/SMB3/Game.h"

#include <algorithm>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Inventory.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kSlots = 0x1C;   // IndividualPlayerData::ReserveSlots' size
constexpr uint32_t kPlayer2 = 0x23; // Luigi's half

} // namespace

void Game::SyncCountedBox() {
    if (!options_.countedBox) {
        boxMirrored_ = false;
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
    auto reusable = [this](uint8_t item) {
        return Randomizer::InventoryReusable(Randomizer::InventoryKind(3, item)) && ((options_.restock >> item) & 1) != 0;
    };
    // What the slots should hold: each SMB3 kind held, in the inventory's
    // order (another game's kinds are the drawing unit's, ITEM_BOX_PLAN.md).
    auto desired = [&]() {
        std::array<uint8_t, kSlots> out{};
        size_t n = 0;
        for (uint16_t kind : Randomizer::InventoryKinds()) {
            if (Randomizer::InventoryKindGame(kind) != 3 || n == kSlots) continue;
            const uint8_t item = Randomizer::InventoryKindItem(kind);
            if (count(kind) > 0 || reusable(item)) out[n++] = item;
        }
        return out;
    };
    const uint32_t box = IndividualPlayerData::ReserveSlots(0);
    // Read back: each item's occurrences in both boxes against the mirror's.
    // The first time (a module just started -- or the toggle just turned on,
    // with the cartridge's own box full of items) only what is extra counts.
    if (!boxMirrored_) boxMirror_ = desired();
    std::array<std::array<int, 0x10>, 2> found{};
    std::array<int, 0x10> mirrored{};
    for (uint32_t p = 0; p < 2; ++p) {
        for (uint32_t s = 0; s < kSlots; ++s) {
            const uint8_t item = R8(box + p * kPlayer2 + s);
            if (item < 0x10) ++found[p][item];
        }
    }
    for (uint32_t s = 0; s < kSlots; ++s) {
        if (boxMirror_[s] < mirrored.size()) ++mirrored[boxMirror_[s]];
    }
    for (uint8_t item = 0x01; item <= 0x0D; ++item) {
        // A use (or a chest) touches one player's box: each box against the
        // mirror, summed. Counting the cartridge's own boxes the first time,
        // the fuller of the two -- Archipelago used to put every item in both.
        int delta = boxMirrored_ ? (found[0][item] - mirrored[item]) + (found[1][item] - mirrored[item])
                                 : std::max(found[0][item], found[1][item]) - mirrored[item];
        if (delta < 0 && (!boxMirrored_ || reusable(item))) delta = 0; // (a reusable item is never used up)
        if (delta == 0) continue;
        const uint16_t kind = Randomizer::InventoryKind(3, item);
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

void Game::DrawCountedBoxNumbers() {
    // While the box is open and settled, each visible slot's count, in the
    // status bar's own digits, in the box's bottom border under its icon
    // (the box has no free row: CODE_29D93D's four rows are all it has). A
    // reusable item shows none. The digits are BG tiles ($290-$299, palette
    // 0, BG1's characters): a guest bank of this frame's VRAM carries them as
    // sprite tiles, with BG palette 0 as its sprite palette 0.
    const bool open = options_.countedBox && R8(Ram::Global_OpenReserveBoxFlag) != 0 &&
                      R8(Ram::Global_ReserveBoxState) == 0x04;
    if (!open) {
        if (boxNumbersShown_) {
            ppu_.ClearOverlayObjs();
            boxNumbersShown_ = false;
        }
        return;
    }
    const Soup::PPU::DebugBGConfig bg = ppu_.DebugBG();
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

    const uint32_t player = R8(Ram::Level_Player_CurrentCharacter) != 0 ? kPlayer2 : 0;
    const uint8_t page = R8(Ram::Overworld_ReserveBoxPageIndex);
    std::vector<Soup::PPU::GuestObj> objs;
    for (uint32_t i = 0; i < 7; ++i) {
        const uint8_t item = R8(IndividualPlayerData::ReserveSlots(0) + player + page + i);
        if (item == 0 || item > 0x0D) continue;
        if (Randomizer::InventoryReusable(Randomizer::InventoryKind(3, item)) && ((options_.restock >> item) & 1) != 0) continue;
        const auto it = options_.inventory.find(Randomizer::InventoryKind(3, item));
        const unsigned n = std::min<unsigned>(it == options_.inventory.end() ? 0 : it->second, 999);
        const std::string digits = std::to_string(n);
        // Centred under the icon (cursor X $48 + 24 a slot, 16 wide).
        const int x0 = 0x48 + 24 * static_cast<int>(i) + 8 - 4 * static_cast<int>(digits.size());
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
