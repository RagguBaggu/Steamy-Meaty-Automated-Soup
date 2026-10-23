#pragma once

#include <cstdint>

// Map lookups for SMB3's Enhanced Save (Game::Options::enhancedSave), shared
// by Game (the save buffer's unpack) and LevelEngine (entering a panel).
//
// A cleared level's bit in Overworld_LevelsClearedBits ($1D00, $40 bytes a
// player) is byte (screen << 4 | column), bit $80 >> row -- the cell the
// map-building pass (LoadOverworldLayout_CODE_29BE21) turns into an M/L
// panel. What the cell was before any clear is the world's layout in ROM:
// $90 bytes a screen (9 rows of 16), screens back to back.
namespace Games::SMB3::EnhancedSaveMap {

inline constexpr uint32_t kLayoutPtrs = 0x2AE256; // SMB3_OverworldLayoutDataAndPointers_Ptrs
inline constexpr uint32_t kLayoutBank = 0x2A;

// The tile a world's ROM layout has at a map cell (`row` 0 is map Y $20).
template <typename Read8>
uint8_t OriginalTile(Read8 read8, uint8_t world, uint8_t screen, uint8_t row, uint8_t column) {
    const uint32_t ptr = static_cast<uint32_t>(read8(kLayoutPtrs + world * 2u) | (read8(kLayoutPtrs + world * 2u + 1) << 8));
    const uint32_t base = (kLayoutBank << 16) | ptr;
    return read8(base + screen * 0x90u + row * 0x10u + column);
}

// Toad houses ($50, $E0) and spade panels ($E8) flip to M/L panels like
// levels do, but come back after a reload because DATA_218000 drops their
// bits. Enhanced Save keeps that: it restores only the other clears.
inline constexpr bool IsBonusPanel(uint8_t originalTile) {
    return originalTile == 0x50 || originalTile == 0xE0 || originalTile == 0xE8;
}

// The M/L panels a cleared cell becomes (DATA_21D7A5, one pair per tile page).
inline constexpr bool IsClearedPanel(uint8_t tile) {
    return (tile & 0x3E) == 0x00; // $00 $01 $40 $41 $80 $81 $C0 $C1
}

// --- every world's clears (Enhanced Save) --------------------------------------
//
// The cartridge keeps one world's clears, the current one's. Enhanced Save
// keeps each world's, packed into the file's port-only block: a bit for each
// cell a clear can change, found from the world's ROM layout with the tests
// LoadOverworldLayout_CODE_29BE21's cleared pass makes.

inline constexpr uint32_t kClearedRowBits = 0x21D788;   // DATA_21D788: a clear's bit, by layout row
inline constexpr uint32_t kClearedFormTiles = 0x21D790; // DATA_21D790: 8 tiles with a cleared form (rubble, ...)
inline constexpr uint32_t kClearedForms = 0x21D798;     // DATA_21D798: and the cleared form of each
inline constexpr uint32_t kPanelTiles = 0x21D7A0;       // DATA_21D7A0: 5 tiles that become a cleared panel
inline constexpr uint32_t kFirstSolidTiles = 0x29BE00;  // DATA_29BE00: the first solid tile, per tile page
inline constexpr uint8_t kScreens = 4;                   // a player's $40 bytes: 4 screens of 16 columns

// A clear's place in one player's $40 bytes: byte (screen << 4 | column),
// and its bit.
struct Cell {
    uint8_t byte;
    uint8_t bit;
};

// The tile of `world`'s ROM layout a set bit at `cell` changes, as the
// cleared pass finds it: the cell's row (DATA_21D788) and, for bit $01, the
// rows below it down to row 8, until a tile that becomes a panel (DATA_21D7A0,
// or a solid tile but $67/$EB) or has a cleared form (DATA_21D790). -1: none.
template <typename Read8>
int ClearedPassTile(Read8 read8, uint8_t world, Cell cell) {
    uint8_t row = 7;
    while (row != 0 && read8(kClearedRowBits + row) != cell.bit) --row;
    for (;;) {
        const uint8_t a = OriginalTile(read8, world, static_cast<uint8_t>(cell.byte >> 4), row,
                                       static_cast<uint8_t>(cell.byte & 0x0F));
        for (uint32_t i = 0; i < 5; ++i) {
            if (a == read8(kPanelTiles + i)) return a;
        }
        if (a != 0x67 && a != 0xEB && a >= read8(kFirstSolidTiles + (a >> 6))) return a;
        for (uint32_t i = 0; i < 8; ++i) {
            if (a == read8(kClearedFormTiles + i)) return a;
        }
        if (cell.bit != 0x01 || row >= 8) return -1;
        ++row;
    }
}

// `world`'s cells a clear can change, but the toad houses and spade panels
// (IsBonusPanel), in order: screen, column, then bit $80 down to $01. The
// screens are the layout's, which ends with an $FF.
template <typename Read8, typename Out>
void ClearableCells(Read8 read8, uint8_t world, Out& out) {
    const uint32_t ptr = static_cast<uint32_t>(read8(kLayoutPtrs + world * 2u) | (read8(kLayoutPtrs + world * 2u + 1) << 8));
    const uint32_t base = (kLayoutBank << 16) | ptr;
    for (uint8_t screen = 0; screen < kScreens && read8(base + screen * 0x90u) != 0xFF; ++screen) {
        for (uint8_t column = 0; column < 16; ++column) {
            for (uint8_t bit = 0x80; bit != 0; bit = static_cast<uint8_t>(bit >> 1)) {
                const Cell cell{static_cast<uint8_t>(screen << 4 | column), bit};
                const int tile = ClearedPassTile(read8, world, cell);
                if (tile >= 0 && !IsBonusPanel(static_cast<uint8_t>(tile))) out.push_back(cell);
            }
        }
    }
}

// A fortress's map tile: $67, and $EB on the sky's tile page (World 5's
// second). A clear leaves rubble in its place, not a panel (the cleared
// pass's DATA_21D790 -> DATA_21D798: $60, $E3), which the map walks over.
inline constexpr bool IsFortressTile(uint8_t tile) {
    return tile == 0x67 || tile == 0xEB;
}

// The tile the cleared pass leaves of `tile` (DATA_21D790 -> DATA_21D798),
// or `tile` itself when it has no cleared form.
template <typename Read8>
uint8_t ClearedForm(Read8 read8, uint8_t tile) {
    for (uint32_t i = 0; i < 8; ++i) {
        if (read8(kClearedFormTiles + i) == tile) return read8(kClearedForms + i);
    }
    return tile;
}

} // namespace Games::SMB3::EnhancedSaveMap
