// The wind, which SMB1 does not have: CODE_0FF32A / CODE_0FF34D (the two
// level objects that turn it on and off), CODE_0FF2A8 (the twelve leaves
// blowing across the screen) and CODE_0FF24F (the push on the player).
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
// There is no SMB1 counterpart to copy, so this is read from the listing
// alone. The routines sit in bank $0F's shifted region: every table here
// is $51 below its label in the ROM, and was byte-checked there.
//
// Where the wind reaches the rest of the engine: CODE_0DAB9D calls the
// leaves after the level timer; CODE_0DB125 pushes the player after every
// horizontal move; a death (CODE_0DAE1F's dead-player arm) and a fall into
// a pit (TurnOffWind on sound channel 2) stop it.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// DATA_0FF284 / DATA_0FF290 (at $0FF233): where the twelve leaves start,
// Y then X. $0F18,x holds each leaf's Y and $0F0C,x its X.
constexpr uint8_t kLeafStartY[12] = {0x30, 0x70, 0xB8, 0x50, 0x98, 0x30, 0x70, 0xB8, 0x50, 0x98, 0x30, 0x70};
constexpr uint8_t kLeafStartX[12] = {0x30, 0x30, 0x30, 0x60, 0x60, 0xA0, 0xA0, 0xA0, 0xD0, 0xD0, 0xD0, 0x60};

// DATA_0FF29C (at $0FF24B): each leaf's tile.
constexpr uint8_t kLeafTiles[12] = {0x91, 0x91, 0x91, 0x91, 0x92, 0x92, 0x91, 0x91, 0x91, 0x92, 0x91, 0x92};

// DATA_0FF2F5 (at $0FF2A4): each leaf's speed. The table is 24 bytes
// long, but CODE_0FF30D only ever indexes the first twelve.
constexpr uint8_t kLeafSpeed[12] = {0x57, 0x57, 0x56, 0x56, 0x58, 0x58, 0x56, 0x56, 0x57, 0x58, 0x57, 0x58};

constexpr uint8_t kLeafCount = 0x0C;
constexpr uint8_t kLeafProperties = 0x2A;

// The leaf tables and the wind-sound mirror, in plain WRAM.
constexpr uint16_t kRAM_LeafXPos = 0x0F0C; // $0F0C,x
constexpr uint16_t kRAM_LeafYPos = 0x0F18; // $0F18,x
constexpr uint16_t kRAM_WindSound = 0x0F4B;

// The leaves go in the second half of the OAM buffer ($0900) and its size
// table ($0D00).
constexpr uint32_t kLeafOAMPage = kOAMBuffer + 0x100;
constexpr uint32_t kLeafOAMSizePage = kOAMTileSizeBuffer + 0x100;

} // namespace

// CODE_0FF32A: level object $34, the wind starting. Seed the leaves, ask
// for the wind sound, and set $0F04.
void Game::TurnWindOn() {
    for (int x = kLeafCount - 1; x >= 0; --x) {
        WriteRam(static_cast<uint16_t>(kRAM_LeafXPos + x), kLeafStartX[x]);
        WriteRam(static_cast<uint16_t>(kRAM_LeafYPos + x), kLeafStartY[x]);
    }
    WriteRam(kRAM_WindSound, kSound0061_TurnOnWind);
    soundCh2_ |= kSound0061_TurnOnWind; // TSB
    unknownRAM0F04_ = 0x01;             // CODE_0FF357
}

// CODE_0FF34D: level object $35, the wind stopping.
void Game::TurnWindOff() {
    WriteRam(kRAM_WindSound, 0x00);
    soundCh2_ |= kSound0061_TurnOffWind; // TSB
    unknownRAM0F04_ = 0x00;
}

// CODE_0FF24F: after the player moves horizontally, an overworld wind
// pushes them one pixel to the right -- every other frame while bit 7 of
// the frame counter is set, every fourth frame otherwise -- and the pixel
// counts towards the scroll ($06FF).
void Game::WindPushPlayer() {
    if (unknownRAM0F04_ == 0 || currentLevelType_ != 0x01) {
        return;
    }
    const uint8_t mask = ((frameCounter_ & 0x80) != 0) ? 0x01 : 0x03;
    WriteRam(0x0000, mask); // `STY $0000`
    if ((frameCounter_ & mask) != 0) {
        return;
    }
    bool carry = false;
    playerXPosLo_ = AddWithCarry(playerXPosLo_, 0x01, carry);
    playerXPosHi_ = AddWithCarry(playerXPosHi_, 0x00, carry);
    ++unknownRAM06FF_;
}

// CODE_0FF2A8: blow the leaves along and draw them. Skipped while the
// engine is frozen ($0E67) as well as when there is no wind.
void Game::WindUpdate() {
    if (unknownRAM0E67_ != 0 || unknownRAM0F04_ == 0) {
        return;
    }
    // CODE_0FF30D: X moves by twice the leaf's speed (the second ADC takes
    // the first one's carry), Y by once.
    for (int x = kLeafCount - 1; x >= 0; --x) {
        const uint16_t xAddress = static_cast<uint16_t>(kRAM_LeafXPos + x);
        const uint16_t yAddress = static_cast<uint16_t>(kRAM_LeafYPos + x);
        bool carry = false;
        uint8_t value = AddWithCarry(ReadRam(xAddress), kLeafSpeed[x], carry);
        value = AddWithCarry(value, kLeafSpeed[x], carry);
        WriteRam(xAddress, value);
        carry = false;
        WriteRam(yAddress, AddWithCarry(ReadRam(yAddress), kLeafSpeed[x], carry));
    }
    // CODE_0FF2BC: drop each leaf into the next OAM entry of the $0900 page
    // whose Y is $F0 (unused). Y is an 8-bit index; the search gives up
    // once it wraps back to 0, and only the search step checks for that.
    uint8_t x = 0;
    uint8_t y = 0;
    for (;;) {
        if (bus_.Read8(kLeafOAMPage + y + 1) == 0xF0) {
            bus_.Write8(kLeafOAMPage + y + 1, ReadRam(static_cast<uint16_t>(kRAM_LeafYPos + x)));
            bus_.Write8(kLeafOAMPage + y + 2, kLeafTiles[x]);
            bus_.Write8(kLeafOAMPage + y + 3, kLeafProperties);
            bus_.Write8(kLeafOAMPage + y + 0, ReadRam(static_cast<uint16_t>(kRAM_LeafXPos + x)));
            bus_.Write8(kLeafOAMSizePage + y, 0x00);
            y = static_cast<uint8_t>(y + 4);
            ++x;
            if (x == kLeafCount) {
                return;
            }
            continue;
        }
        y = static_cast<uint8_t>(y + 4);
        if (y == 0) {
            return;
        }
    }
}

} // namespace Games::SMBLL
