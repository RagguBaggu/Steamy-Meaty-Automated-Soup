#pragma once

#include <array>
#include <cstdint>

namespace Soup {

class Bus;

// Emulates the SNES's H-Blank DMA controller: up to 8 channels that each
// write a stream of bytes from ROM/WRAM to one or two PPU registers once
// per scanline, driven by a source table of (line-count, data...) entries.
// This is what SNES games use for gradient skies, split scrolling, and
// other classic per-scanline tricks -- it's why docs/ARCHITECTURE.md's PPU
// strategy calls for register-level PPU emulation instead of a
// higher-level command stream: HDMA writes land on the same registers a
// ported routine could write directly, just retimed to once per scanline.
//
// Ported code drives this the same way real hardware does: set up a
// channel's registers ($4300-$4304 and $4307 per channel, at $4300+16*n)
// and enable it via $420C (HDMAEN) any time before the frame starts. The
// render loop then calls InitFrame() once before scanline 0 and
// RunScanline() before each subsequent scanline, mirroring hardware's
// init-at-end-of-V-blank / transfer-at-each-H-Blank timing.
//
// Scope: direct and indirect addressing, transfer modes 0-7 (5 is
// implemented as its true a,b,a,b pattern; 6/7 are hardware-documented
// duplicates of 2/3). The internal "current table pointer"/line-counter
// registers ($43n8-$43nA) aren't exposed as CPU-writable (real games
// essentially never touch them directly).
//
// This class also OWNS the eight channels' CPU-visible registers, which
// the SNES shares between H-Blank DMA and plain general-purpose DMA: the
// sibling Soup::DMA (Core/DMA.h) maps the transfer-size pair $43n5/$43n6
// and MDMAEN ($420B) and runs one-shot transfers off these same channel
// fields -- so a ported routine that sets up $43n0-$43n6 and hits $420B
// works exactly as on hardware.
class HDMA {
public:
    friend class DMA;
    void AttachToBus(Bus& bus);

    // Call once per frame, before rendering scanline 0 (mirrors hardware's
    // H-DMA Init step at the end of V-blank): latches each enabled
    // channel's table pointer and does its transfer for line 0.
    void InitFrame(Bus& bus);

    // Call before rendering each scanline 1..(kScreenHeight-1) (mirrors
    // that scanline's H-Blank H-DMA transfer step). Not needed for
    // scanline 0 -- InitFrame already covers it.
    void RunScanline(Bus& bus);

private:
    struct Channel {
        uint8_t parameters = 0;     // $43n0
        uint8_t destination = 0;    // $43n1: target register is $2100 + destination
        uint16_t sourceAddress = 0; // $43n2/$43n3: table start, reloaded at every InitFrame
        uint8_t sourceBank = 0;     // $43n4
        uint16_t transferSize = 0;  // $43n5/$43n6: general-DMA byte count (mapped/used by Soup::DMA; unused by HDMA)
        uint8_t indirectBank = 0;   // $43n7: bank for indirect-mode data (CPU-set, stable per frame)

        // Internal/live state, not CPU-visible:
        uint16_t currentTableAddress = 0;
        uint16_t currentIndirectAddress = 0;
        uint8_t lineCounter = 0; // bits0-6 = lines left in this entry, bit7 = repeat
        bool indirect = false;
        bool tableEnded = true;
    };

    std::array<Channel, 8> channels_{};
    uint8_t hdmaEnable_ = 0; // $420C

    void LoadNextEntry(Bus& bus, Channel& ch);
    void DoTransfer(Bus& bus, Channel& ch);
};

} // namespace Soup
