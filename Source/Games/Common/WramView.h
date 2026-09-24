#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>

// Views onto bus WRAM, so a game's RAM variables can keep their C++ names
// (`playerXSpeed_ += 2`) while the bytes themselves live at their real
// addresses in Soup::Bus's WRAM -- one home per byte, the way the
// cartridge has it. See docs/WRAM_MIGRATION_PLAN.md.
//
// An 8-bit variable needs no view: it is a plain `uint8_t&` bound to
// `wram_[address]`. These cover the wider shapes:
//
//   Le16 scratchE2_{wram_ + 0x00E2};         // 16-bit, little-endian
//   Le24 levelDataPointer_{wram_ + 0x00FA};  // 24-bit, masked
//   WramArray<8> timers_{wram_ + 0x0780};    // a table of bytes
//
// The bytes are read and written one at a time through the pointer, never
// reinterpreted as a wider type (that is undefined behaviour, even where
// the compiler tolerates it).
//
// Copy CONSTRUCTION is deleted on purpose: `auto saved = scratchE2_;`
// would otherwise copy the binding, and `saved` would change whenever the
// variable did. Write `uint16_t saved = scratchE2_;` instead. Copy
// ASSIGNMENT between views copies the value, as it would between plain
// integers.
namespace Games::Common {

class Le16 {
public:
    explicit Le16(uint8_t* bytes) : p_(bytes) {}
    Le16(const Le16&) = delete;
    Le16& operator=(const Le16& other) { return *this = other.Get(); }

    uint16_t Get() const { return static_cast<uint16_t>(p_[0] | (p_[1] << 8)); }
    void Set(uint32_t value) {
        p_[0] = static_cast<uint8_t>(value);
        p_[1] = static_cast<uint8_t>(value >> 8);
    }
    operator uint16_t() const { return Get(); }
    Le16& operator=(uint32_t value) { Set(value); return *this; }

    Le16& operator+=(uint32_t v) { Set(Get() + v); return *this; }
    Le16& operator-=(uint32_t v) { Set(Get() - v); return *this; }
    Le16& operator|=(uint32_t v) { Set(Get() | v); return *this; }
    Le16& operator&=(uint32_t v) { Set(Get() & v); return *this; }
    Le16& operator^=(uint32_t v) { Set(Get() ^ v); return *this; }
    Le16& operator<<=(unsigned n) { Set(static_cast<uint32_t>(Get()) << n); return *this; }
    Le16& operator>>=(unsigned n) { Set(Get() >> n); return *this; }
    Le16& operator++() { Set(Get() + 1u); return *this; }
    Le16& operator--() { Set(Get() - 1u); return *this; }
    uint16_t operator++(int) { uint16_t old = Get(); Set(old + 1u); return old; }
    uint16_t operator--(int) { uint16_t old = Get(); Set(old - 1u); return old; }

    uint8_t& lo() { return p_[0]; }
    uint8_t& hi() { return p_[1]; }
    uint8_t lo() const { return p_[0]; }
    uint8_t hi() const { return p_[1]; }

private:
    uint8_t* const p_;
};

class Le24 {
public:
    explicit Le24(uint8_t* bytes) : p_(bytes) {}
    Le24(const Le24&) = delete;
    Le24& operator=(const Le24& other) { return *this = other.Get(); }

    uint32_t Get() const {
        return static_cast<uint32_t>(p_[0]) | (static_cast<uint32_t>(p_[1]) << 8) |
               (static_cast<uint32_t>(p_[2]) << 16);
    }
    void Set(uint32_t value) {
        p_[0] = static_cast<uint8_t>(value);
        p_[1] = static_cast<uint8_t>(value >> 8);
        p_[2] = static_cast<uint8_t>(value >> 16);
    }
    operator uint32_t() const { return Get(); }
    Le24& operator=(uint32_t value) { Set(value); return *this; }

    Le24& operator+=(uint32_t v) { Set(Get() + v); return *this; }
    Le24& operator-=(uint32_t v) { Set(Get() - v); return *this; }
    Le24& operator|=(uint32_t v) { Set(Get() | v); return *this; }
    Le24& operator&=(uint32_t v) { Set(Get() & v); return *this; }
    Le24& operator^=(uint32_t v) { Set(Get() ^ v); return *this; }
    Le24& operator<<=(unsigned n) { Set(Get() << n); return *this; }
    Le24& operator>>=(unsigned n) { Set(Get() >> n); return *this; }
    Le24& operator++() { Set(Get() + 1u); return *this; }
    Le24& operator--() { Set(Get() - 1u); return *this; }
    uint32_t operator++(int) { uint32_t old = Get(); Set(old + 1u); return old; }
    uint32_t operator--(int) { uint32_t old = Get(); Set(old - 1u); return old; }

    uint8_t& lo() { return p_[0]; }
    uint8_t& hi() { return p_[1]; }
    uint8_t& bank() { return p_[2]; }
    uint8_t lo() const { return p_[0]; }
    uint8_t hi() const { return p_[1]; }
    uint8_t bank() const { return p_[2]; }

private:
    uint8_t* const p_;
};

template <size_t N>
class WramArray {
public:
    explicit WramArray(uint8_t* bytes) : p_(bytes) {}
    WramArray(const WramArray&) = delete;
    WramArray& operator=(const WramArray& other) {
        for (size_t i = 0; i < N; ++i) {
            p_[i] = other.p_[i];
        }
        return *this;
    }

    // `table_ = {a, b, c};` as on a std::array: the listed bytes in order,
    // the rest of the table zeroed.
    WramArray& operator=(std::initializer_list<uint8_t> values) {
        size_t i = 0;
        for (uint8_t v : values) {
            if (i < N) {
                p_[i++] = v;
            }
        }
        for (; i < N; ++i) {
            p_[i] = 0;
        }
        return *this;
    }

    uint8_t& operator[](size_t i) { return p_[i]; }
    uint8_t operator[](size_t i) const { return p_[i]; }
    static constexpr size_t size() { return N; }
    uint8_t* data() { return p_; }
    const uint8_t* data() const { return p_; }
    uint8_t* begin() { return p_; }
    uint8_t* end() { return p_ + N; }
    const uint8_t* begin() const { return p_; }
    const uint8_t* end() const { return p_ + N; }
    void fill(uint8_t value) {
        for (size_t i = 0; i < N; ++i) {
            p_[i] = value;
        }
    }

private:
    uint8_t* const p_;
};

} // namespace Games::Common
