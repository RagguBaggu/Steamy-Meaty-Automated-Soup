#pragma once

#include <cstdint>
#include <functional>
#include <memory>

namespace Soup {

class Bus;
class Fiber;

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
// Scope: V-count-only IRQ mode ($4200 bit5 set, bit4 clear). The IRQ fires
// when the scanline counter reaches VTIME, and fires again if the handler
// re-arms VTIME to a later line -- which is how one frame gets several
// splits (SMB3's status bar and its Layer 2 splits re-arm from inside the
// handler). A VTIME that has already been passed does not fire until the
// next frame, as on hardware. H-count and combined H+V modes are real
// hardware features with no consumer in this port's scope, so they're not
// modeled (HTIME is stored, never consulted).
//
// Handlers that span scanlines. A hardware IRQ handler can wait for HBlank
// more than once (`BIT $4212 / BVC -`) and make register writes in each:
// SMB3's status-bar split force-blanks in one HBlank, switches BG mode in
// the next and restores brightness in the third, which is what blanks two
// lines on the real console. With SetHandlerMayWaitForHBlank(true) the
// handler runs on its own Soup::Fiber, and WaitForHBlank() inside it
// suspends it until the renderer reaches the next scanline boundary -- one
// wait, one scanline, the translated handler keeping the listing's shape.
// Off (the default), handlers run on the caller's stack exactly as they
// always have and WaitForHBlank() is a no-op: the single scanline boundary
// the IRQ fires at *is* their one HBlank wait, which is how every handler
// written before this existed (SMAS, SMB1, SMBLL, SMB2U) is modelled.
class IRQ {
public:
    using Handler = std::function<void(Bus&)>;

    IRQ();
    ~IRQ();
    IRQ(const IRQ&) = delete;
    IRQ& operator=(const IRQ&) = delete;

    // Registers $4200 (NMITIMEN, bits 4-5 only -- bit7/bit0 are NMI-enable/
    // auto-joypad, owned elsewhere) and $4207-$420A (HTIME/VTIME; HTIME is
    // stored but not consulted, see the class comment).
    void AttachToBus(Bus& bus);

    // The callback that fires when the V-count IRQ condition is met this
    // frame. Call once, e.g. from the owning game module's constructor.
    void SetHandler(Handler handler);

    // Opt a game into scanline-spanning handlers (see the class comment).
    // Meant to be switched by whoever launches a game that needs it and
    // switched back when that game exits; a handler suspended at the time
    // is finished first.
    void SetHandlerMayWaitForHBlank(bool on);

    // Inside a handler: wait for the next HBlank. The first call after the
    // IRQ fires returns at once -- the IRQ is delivered in VTIME's own
    // HBlank, the same boundary the non-fiber model fires at -- and each
    // later call suspends until the next scanline. A no-op outside a
    // fiber-backed handler.
    static void WaitForHBlank();

    // Call once per frame, before rendering scanline 0 (mirrors HDMA's own
    // InitFrame convention): resets the per-frame scanline counter.
    void InitFrame();

    // Call once per frame before InitFrame: the vertical blank that
    // preceded this frame. A VTIME in 225-261 is a line of the vertical
    // blank, after the NMI at 225, so on hardware its IRQ runs after the
    // NMI handler and before the next frame's first line -- which is where
    // the port has it, since a game module's NMI runs before the render.
    // SMB2U arms VTIME $FF as a one-shot to switch its sky split off (the
    // handler restores BG2's scroll and clears the split); without this it
    // never fired and BG2 kept the sky's scroll for the whole next level.
    // Lines 223-224 (before the NMI on hardware) are not modelled.
    void RunVBlankLines(Bus& bus);

    // Call before rendering each scanline (same call sites as
    // HDMA::RunScanline -- see PPU::RenderFrame). Real hardware's IRQ fires
    // at VTIME's own H-Blank, so the register change becomes visible
    // starting the following scanline; this fires the handler when the
    // internal counter reaches VTIME + 1, and resumes a suspended one.
    void RunScanline(Bus& bus);

    // Call once after the last scanline. A handler still suspended in
    // WaitForHBlank() is run to completion, each remaining wait taking one
    // (off-screen) line, so no handler ever carries over into the next
    // frame's game code.
    void FinishFrame(Bus& bus);

private:
    void Fire(Bus& bus);
    void Resume();

    uint8_t nmitimen_ = 0;
    uint16_t vtime_ = 0;
    uint16_t htime_ = 0; // stored (CPU-writable), not consulted -- see class comment.
    Handler handler_;
    int scanline_ = 0;

    // Scanline-spanning handlers (SetHandlerMayWaitForHBlank).
    bool mayWait_ = false;
    std::unique_ptr<Fiber> fiber_;
    Bus* fiberBus_ = nullptr;
    bool inHandler_ = false;       // a fiber handler is suspended mid-way
    bool hblankAvailable_ = false; // the current boundary's HBlank is unused
    bool pending_ = false;         // VTIME matched while a handler was running

    bool VCountIRQEnabled() const { return (nmitimen_ & 0x30) == 0x20; }
};

} // namespace Soup
