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

} // namespace Games::SMB3::EnhancedSaveMap
