#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// The randomizer's only source of randomness. Everything here is written
// out in full, not taken from <random>: the standard's engines are
// specified bit for bit, but its distributions are not, so
// std::uniform_int_distribution gives different numbers on MSVC and on
// libstdc++ and one seed would shuffle two ways. A seed must mean the same
// thing on every build (docs/RANDOMIZER_PLAN.md §3.3).
namespace Randomizer {

// SplitMix64: expands one 64-bit value into a stream, used to seed Rng and
// to mix hashes.
inline uint64_t SplitMix64(uint64_t& state) {
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// FNV-1a over bytes, then one SplitMix64 round so nearby inputs land far
// apart. `basis` chains several blobs into one hash.
inline uint64_t HashBytes(const uint8_t* data, size_t size, uint64_t basis = 0xCBF29CE484222325ull) {
    uint64_t h = basis;
    for (size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= 0x100000001B3ull;
    }
    return SplitMix64(h);
}

inline uint64_t HashU64(uint64_t value, uint64_t basis) {
    uint8_t bytes[8];
    for (int i = 0; i < 8; ++i) {
        bytes[i] = static_cast<uint8_t>(value >> (8 * i));
    }
    return HashBytes(bytes, sizeof(bytes), basis);
}

// xoshiro256**, seeded through SplitMix64.
class Rng {
public:
    explicit Rng(uint64_t seed) {
        for (uint64_t& word : s_) {
            word = SplitMix64(seed);
        }
    }

    uint64_t Next() {
        const uint64_t result = Rotl(s_[1] * 5, 7) * 9;
        const uint64_t t = s_[1] << 17;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = Rotl(s_[3], 45);
        return result;
    }

    // Uniform in [0, bound), by rejection, so no value is favoured. `bound`
    // 0 returns 0.
    uint32_t Below(uint32_t bound) {
        if (bound == 0) {
            return 0;
        }
        const uint64_t limit = UINT64_MAX - (UINT64_MAX % bound);
        uint64_t x;
        do {
            x = Next();
        } while (x >= limit);
        return static_cast<uint32_t>(x % bound);
    }

    // Fisher-Yates, from the back.
    template <typename T>
    void Shuffle(std::vector<T>& items) {
        for (size_t i = items.size(); i > 1; --i) {
            const size_t j = Below(static_cast<uint32_t>(i));
            std::swap(items[i - 1], items[j]);
        }
    }

private:
    static uint64_t Rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
    uint64_t s_[4];
};

} // namespace Randomizer
