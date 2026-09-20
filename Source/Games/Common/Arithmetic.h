#pragma once

#include <cstdint>

// The 65816 arithmetic primitives every game module needs, in the one
// place both of them can include.
//
// These are here because they are genuinely game-independent -- they model
// the CPU, not SMB1 or SMBLL. Nothing else from Games/SMB1/Constants.h
// belongs here: every address and ID in that file is one game's, and
// SMBLL's copy has to be free to differ even where it currently does not.
namespace Games::Common {

// ADC/SBC with an explicit carry, the way every multi-byte position and
// speed update in these games is written. `carry` is both the flag coming
// in and the flag going out.
inline uint8_t AddWithCarry(uint8_t a, uint8_t b, bool& carry) {
    uint16_t sum = static_cast<uint16_t>(a) + b + (carry ? 1 : 0);
    carry = sum > 0xFF;
    return static_cast<uint8_t>(sum);
}

inline uint8_t SubWithBorrow(uint8_t a, uint8_t b, bool& carry) {
    uint16_t difference = static_cast<uint16_t>(a) - b - (carry ? 0 : 1);
    carry = difference <= 0xFF;
    return static_cast<uint8_t>(difference);
}

} // namespace Games::Common
