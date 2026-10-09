#include "Core/DMA.h"

#include "Core/Bus.h"
#include "Core/HDMA.h"

namespace Soup {

void DMA::AttachToBus(Bus& bus) {
    for (int i = 0; i < 8; ++i) {
        uint16_t base = static_cast<uint16_t>(0x4300 + i * 0x10);
        HDMA::Channel* ch = &hdma_.channels_[i];
        bus.MapRegister(static_cast<uint16_t>(base + 5), static_cast<uint16_t>(base + 5),
            [ch](uint16_t) -> uint8_t { return static_cast<uint8_t>(ch->transferSize & 0xFF); },
            [ch](uint16_t, uint8_t v) { ch->transferSize = static_cast<uint16_t>((ch->transferSize & 0xFF00) | v); });
        bus.MapRegister(static_cast<uint16_t>(base + 6), static_cast<uint16_t>(base + 6),
            [ch](uint16_t) -> uint8_t { return static_cast<uint8_t>(ch->transferSize >> 8); },
            [ch](uint16_t, uint8_t v) { ch->transferSize = static_cast<uint16_t>((ch->transferSize & 0x00FF) | (v << 8)); });
    }
    bus.MapRegister(0x420B, 0x420B, [](uint16_t) -> uint8_t { return 0; }, [this, &bus](uint16_t, uint8_t mask) {
        for (int i = 0; i < 8; ++i) {
            if (mask & (1 << i)) {
                RunChannel(bus, i);
            }
        }
    });
}

void DMA::RunChannel(Bus& bus, int channel) {
    HDMA::Channel& ch = hdma_.channels_[channel];
    const uint8_t params = ch.parameters;
    const bool bToA = (params & 0x80) != 0;
    // Bits 3-4: 00 = increment, 10 = decrement, 01/11 = fixed A-bus address.
    const int aStep = ((params & 0x18) == 0x00) ? 1 : ((params & 0x18) == 0x10) ? -1 : 0;

    static constexpr uint8_t kRegisterPattern[8][4] = {
        {0, 0, 0, 0}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
        {0, 1, 2, 3}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
    };
    static constexpr int kPatternLength[8] = {1, 2, 2, 4, 4, 4, 2, 4};
    const int mode = params & 0x07;

    uint32_t remaining = ch.transferSize == 0 ? 0x10000u : ch.transferSize;
    int patternIndex = 0;
    while (remaining-- > 0) {
        uint32_t aAddress = (static_cast<uint32_t>(ch.sourceBank) << 16) | ch.sourceAddress;
        uint32_t bAddress = 0x2100u + static_cast<uint8_t>(ch.destination + kRegisterPattern[mode][patternIndex]);
        if (bToA) {
            bus.Write8(aAddress, bus.Read8(bAddress));
        } else {
            if (byteHook_) byteHook_(aAddress, static_cast<uint16_t>(bAddress));
            bus.Write8(bAddress, bus.Read8(aAddress));
        }
        ch.sourceAddress = static_cast<uint16_t>(ch.sourceAddress + aStep); // wraps within the bank, as hardware does
        patternIndex = (patternIndex + 1) % kPatternLength[mode];
    }
    ch.transferSize = 0;
}

} // namespace Soup
