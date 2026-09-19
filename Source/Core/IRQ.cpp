#include "Core/IRQ.h"

#include "Core/Bus.h"

namespace Soup {

void IRQ::SetHandler(Handler handler) {
    handler_ = std::move(handler);
}

void IRQ::InitFrame() {
    scanline_ = 0;
    firedThisFrame_ = false;
}

void IRQ::RunScanline(Bus& bus) {
    ++scanline_;
    if (!firedThisFrame_ && VCountIRQEnabled() && scanline_ > vtime_) {
        firedThisFrame_ = true;
        if (handler_) {
            handler_(bus);
        }
    }
}

void IRQ::AttachToBus(Bus& bus) {
    bus.MapRegister(0x4200, 0x4200, nullptr, [this](uint16_t, uint8_t v) { nmitimen_ = v; });
    bus.MapRegister(0x4207, 0x4207, nullptr,
        [this](uint16_t, uint8_t v) { htime_ = static_cast<uint16_t>((htime_ & 0xFF00) | v); });
    bus.MapRegister(0x4208, 0x4208, nullptr,
        [this](uint16_t, uint8_t v) { htime_ = static_cast<uint16_t>((htime_ & 0x00FF) | (v << 8)); });
    bus.MapRegister(0x4209, 0x4209, nullptr,
        [this](uint16_t, uint8_t v) { vtime_ = static_cast<uint16_t>((vtime_ & 0xFF00) | v); });
    bus.MapRegister(0x420A, 0x420A, nullptr,
        [this](uint16_t, uint8_t v) { vtime_ = static_cast<uint16_t>((vtime_ & 0x00FF) | (v << 8)); });
}

} // namespace Soup
