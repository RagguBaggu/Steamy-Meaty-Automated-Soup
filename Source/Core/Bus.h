#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace Soup {

// Emulates the SNES CPU's 24-bit address bus for a LoROM cartridge: WRAM,
// ROM, cartridge SRAM, and a hook point hardware modules (PPU, APU comm,
// DMA/HDMA, input) register themselves against instead of the bus knowing
// about any of them. Ported game code reads/writes through this the same
// way the original 65816 code addressed hardware registers and RAM.
class Bus {
public:
    static constexpr size_t kWRAMSize = 0x20000; // 128 KB, banks $7E-$7F

    using RegisterRead = std::function<uint8_t(uint16_t offset)>;
    using RegisterWrite = std::function<void(uint16_t offset, uint8_t value)>;

    uint8_t Read8(uint32_t address) const;
    void Write8(uint32_t address, uint8_t value);

    // Low byte at `address`, high byte at `address+1` within the same bank
    // (matches 65816 direct/absolute addressing, which never carries into
    // the bank byte on a 16-bit wraparound).
    uint16_t Read16(uint32_t address) const;
    void Write16(uint32_t address, uint16_t value);

    void LoadROM(std::vector<uint8_t> romData);
    void AllocateSRAM(size_t sizeBytes);

    // Registers a handler for hardware register offsets [start, end], both
    // inclusive. Offsets are bank-relative (e.g. 0x2100 for INIDISP) since
    // the SNES mirrors the register area at the same offset in every bank
    // that exposes it ($00-$3F and $80-$BF). Unclaimed offsets read as 0
    // and ignore writes until a module (PPU, DMA, input, ...) maps them.
    void MapRegister(uint16_t start, uint16_t end, RegisterRead onRead, RegisterWrite onWrite);

private:
    enum class Region { WRAM, ROM, SRAM, Register };

    struct RegisterRange {
        uint16_t start;
        uint16_t end;
        RegisterRead read;
        RegisterWrite write;
    };

    Region Decode(uint32_t address, size_t& indexOut) const;
    static uint32_t AddWithinBank(uint32_t address, uint16_t delta);

    std::array<uint8_t, kWRAMSize> wram_{};
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> sram_;
    std::vector<RegisterRange> registers_;
};

} // namespace Soup
