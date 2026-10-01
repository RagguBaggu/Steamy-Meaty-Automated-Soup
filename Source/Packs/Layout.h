#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace Soup {
class Bus;
}

// Where a pack's bytes go (docs/EDITOR_PLAN.md §2): the LoROM banks the
// cartridge leaves empty. Soup::Bus's ROM image is 4 MB and SMAS (USA) fills
// 2 MB, so the upper halves of banks $40-$7D are free: unmapped reads return
// $FF, and no translated code has a literal address there. Nothing is
// placed across a bank: SMB3's loader steps only the low 16 bits of its
// pointer, and a bank is the unit every game's pointers can name.
namespace Packs {

class Layout {
public:
    static constexpr uint8_t kFirstBank = 0x40;
    static constexpr uint8_t kLastBank = 0x7D;
    static constexpr uint32_t kBankSize = 0x8000; // $8000-$FFFF of each

    // Room for `size` bytes, not crossing a bank: their 24-bit address, or 0
    // when the expansion is full (or `size` is 0 or over a bank).
    uint32_t Reserve(size_t size);
    // Fill a reservation (or any placed address) with `bytes`.
    void Write(uint32_t address, const std::vector<uint8_t>& bytes);
    // Reserve and write in one, sharing the address of an identical blob
    // placed this way before.
    uint32_t Place(const std::vector<uint8_t>& bytes);

    // Every bank used, onto the bus's ROM image. Call it before anything
    // builds a guest machine, which copies the ROM when it is made.
    void MapOnto(Soup::Bus& bus) const;

    size_t BytesUsed() const;
    size_t BanksUsed() const { return banks_.size(); }

private:
    std::vector<std::vector<uint8_t>> banks_; // each grows up to kBankSize
    std::map<std::vector<uint8_t>, uint32_t> shared_;
};

} // namespace Packs
