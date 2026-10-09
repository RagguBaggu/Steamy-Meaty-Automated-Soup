#pragma once

#include <cstdint>
#include <functional>

namespace Soup {

class Bus;
class HDMA;

// Emulates the SNES's general-purpose (non-H-Blank) DMA: writing a channel
// mask to MDMAEN ($420B) runs each set channel to completion, in channel
// order, copying `$43n5/$43n6` bytes (0 = 65536) between the A-bus address
// `$43n2-$43n4` (stepping +1, -1, or fixed per `$43n0` bits 3-4) and the
// B-bus PPU register `$2100 + $43n1`, spread across 1-4 consecutive
// registers by transfer mode `$43n0` bits 0-2 (p / p,p+1 / p,p / p,p,p+1,p+1
// / p..p+3; modes 5-7 are the hardware's documented duplicates). Both
// directions are supported (bit 7: 0 = A->B, 1 = B->A). The channel
// registers themselves are owned by Soup::HDMA (the hardware shares them);
// this class only adds the size pair and the trigger.
//
// The whole transfer happens synchronously inside the $420B write --
// there's no CPU to stall, and every SNES game already treats DMA as
// "done when the STA returns". Afterwards `$43n5/6` read 0 and `$43n2/3`
// hold the final A-bus address, as on hardware, and the channel's HDMA
// setup is untouched (games commonly reuse a channel for both).
//
// Why this exists: the SMAS shell was ported by hand-translating each DMA
// into a $2118/$2119 write loop, and two of those had their sizes wrong
// until a hardware trace caught them. With this, a DMA ports as the same
// six register writes the original makes, and A-bus ROM sources resolve
// through Bus's sparse ROM mapping (Core/Bus.h) to the extracted assets.
class DMA {
public:
    explicit DMA(HDMA& channels) : hdma_(channels) {}

    // Maps $43n5/$43n6 for all eight channels and $420B.
    void AttachToBus(Bus& bus);

    // Not the SNES's: a debugger's view of each byte a general DMA moves
    // from the A bus to the B bus, before it is written (the editor reads
    // which ROM bytes reach VRAM, docs/EDITOR_PLAN.md E6). Unset, the
    // default, and nothing is called.
    using ByteHook = std::function<void(uint32_t aAddress, uint16_t bAddress)>;
    void SetDebugByteHook(ByteHook hook) { byteHook_ = std::move(hook); }

private:
    ByteHook byteHook_;
    void RunChannel(Bus& bus, int channel);

    HDMA& hdma_;
};

} // namespace Soup
