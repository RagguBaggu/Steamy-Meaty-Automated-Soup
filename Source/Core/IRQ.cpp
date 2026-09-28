#include "Core/IRQ.h"

#include "Core/Bus.h"
#include "Core/Fiber.h"

namespace Soup {

namespace {
// The IRQ whose fiber-backed handler is executing right now, so the static
// WaitForHBlank() can find it. Only one runs at a time (fibers are
// cooperative and resumed from the renderer's thread).
thread_local IRQ* tActiveIRQ = nullptr;
} // namespace

IRQ::IRQ() = default;
IRQ::~IRQ() = default;

void IRQ::SetHandler(Handler handler) {
    handler_ = std::move(handler);
}

void IRQ::SetHandlerMayWaitForHBlank(bool on) {
    if (!on && inHandler_ && fiberBus_ != nullptr) {
        FinishFrame(*fiberBus_);
    }
    mayWait_ = on;
}

void IRQ::InitFrame() {
    scanline_ = 0;
    pending_ = false;
}

void IRQ::RunVBlankLines(Bus& bus) {
    if (VCountIRQEnabled() && vtime_ >= 225 && vtime_ <= 261) {
        Fire(bus);
        FinishFrame(bus); // a scanline-spanning handler ends in the blank
    }
}

void IRQ::RunScanline(Bus& bus) {
    ++scanline_;
    // The boundary before displayed row `scanline_`. V-count line 0 is not
    // displayed, so a VTIME match happens at the start of row VTIME - 1 and
    // a handler's first `BIT $4212 / BVC` releases at that row's end: its
    // writes reach row VTIME. A fiber-backed handler is resumed there (the
    // cartridge blanks SMB3's status-bar rows 192-193 for VTIME $C0, per a
    // Mesen screenshot, 2026-09-25). A run-to-completion handler keeps the
    // boundary after it, which SMB1/SMBLL's splits are pixel-checked at.
    const bool match = VCountIRQEnabled() && scanline_ == vtime_ + (mayWait_ ? 0 : 1);
    if (inHandler_) {
        // A handler is waiting for this boundary's HBlank. On hardware a
        // VTIME match while it runs latches the IRQ flag and the IRQ is
        // taken again after its RTI, so remember it rather than drop it.
        pending_ = pending_ || match;
        hblankAvailable_ = true;
        Resume();
        if (!inHandler_ && pending_) {
            pending_ = false;
            Fire(bus);
        }
        return;
    }
    if (match) {
        Fire(bus);
    }
}

void IRQ::FinishFrame(Bus& bus) {
    (void)bus;
    while (inHandler_) {
        hblankAvailable_ = true;
        Resume();
    }
    pending_ = false;
}

void IRQ::Fire(Bus& bus) {
    if (!handler_) {
        return;
    }
    if (!mayWait_) {
        handler_(bus);
        return;
    }
    fiberBus_ = &bus;
    if (!fiber_) {
        // One fiber for the IRQ's whole life: each fire resumes it into the
        // next loop iteration, so there is no per-IRQ fiber creation. The
        // handler is looked up at call time, so SetHandler stays live.
        fiber_ = std::make_unique<Fiber>([this] {
            for (;;) {
                handler_(*fiberBus_);
                inHandler_ = false;
                Fiber::YieldToHost();
            }
        });
    }
    inHandler_ = true;
    hblankAvailable_ = true; // delivered in VTIME's own HBlank
    Resume();
}

void IRQ::Resume() {
    IRQ* outer = tActiveIRQ;
    tActiveIRQ = this;
    fiber_->Resume();
    tActiveIRQ = outer;
}

void IRQ::WaitForHBlank() {
    IRQ* self = tActiveIRQ;
    if (self == nullptr || self->fiber_ == nullptr || Fiber::Current() != self->fiber_.get()) {
        return; // not a fiber-backed handler: the fire boundary was the wait
    }
    if (!self->hblankAvailable_) {
        Fiber::YieldToHost(); // RunScanline/FinishFrame resume us at the next boundary
    }
    self->hblankAvailable_ = false;
}

void IRQ::AttachToBus(Bus& bus) {
    // Machine snapshots (Bus::TakeSnapshot): the timer's registers. The
    // handler and its fiber mode belong to whoever installs them (Cartridge
    // sets them for the game it runs); a snapshot is taken between frames,
    // never inside a handler.
    struct State {
        uint8_t nmitimen;
        uint16_t vtime, htime;
    };
    bus.AddSnapshotParticipant(
        [this] { return std::static_pointer_cast<void>(std::make_shared<State>(State{nmitimen_, vtime_, htime_})); },
        [this](const std::shared_ptr<void>& p) {
            const State& s = *static_cast<const State*>(p.get());
            nmitimen_ = s.nmitimen;
            vtime_ = s.vtime;
            htime_ = s.htime;
        });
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
