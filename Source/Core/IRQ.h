#pragma once

#include <cstdint>
#include <functional>

namespace Soup {

class Bus;

// Emulates the SNES's H/V-count IRQ (the "raster split" trick used to
// change a PPU register partway down the screen, e.g. a mid-screen scroll
// change) -- see Source/Games/SMAS/Boot.cpp's file-select-window scroll for
// the motivating real use. This port doesn't emulate the 65816
// instruction-by-instruction, so there's no CPU to actually interrupt;
// instead, matching this project's existing NMI-equivalent pattern
// (Boot::RunFrame() calling the real NMI handler's pieces directly instead
// of a real NMI vector), a registered Handler stands in for the CPU jumping
// to the IRQ vector -- ported game code's own IRQ routine becomes a C++
// callback instead of assembly reached via RTI.
//
// Scope: V-count-only IRQ mode ($4200 bit5 set, bit4 clear -- fires once per
// frame when the scanline reaches VTIME). H-count and combined H+V modes
// are real hardware features but have no known consumer in this port's
// scope yet, so they're not modeled (matching this project's existing
// practice of leaving genuinely unexercised hardware corners as an explicit
// gap rather than guessing at them).
class IRQ {
public:
    using Handler = std::function<void(Bus&)>;

    // Registers $4200 (NMITIMEN, bits 4-5 only -- bit7/bit0 are NMI-enable/
    // auto-joypad, owned elsewhere) and $4207-$420A (HTIME/VTIME; HTIME is
    // stored but not consulted, see the class comment).
    void AttachToBus(Bus& bus);

    // The callback that fires when the V-count IRQ condition is met this
    // frame. Call once, e.g. from the owning game module's constructor.
    void SetHandler(Handler handler);

    // Call once per frame, before rendering scanline 0 (mirrors HDMA's own
    // InitFrame convention): resets the per-frame scanline counter and
    // "already fired" latch.
    void InitFrame();

    // Call before rendering each scanline (same call sites as
    // HDMA::RunScanline -- see PPU::RenderFrame). Real hardware's IRQ fires
    // at VTIME's own H-Blank, so the register change becomes visible
    // starting the following scanline; this fires the handler the first
    // time the internal counter passes VTIME.
    void RunScanline(Bus& bus);

private:
    uint8_t nmitimen_ = 0;
    uint16_t vtime_ = 0;
    uint16_t htime_ = 0; // stored (CPU-writable), not consulted -- see class comment.
    Handler handler_;
    int scanline_ = 0;
    bool firedThisFrame_ = false;

    bool VCountIRQEnabled() const { return (nmitimen_ & 0x30) == 0x20; }
};

} // namespace Soup
