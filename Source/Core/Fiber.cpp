#include "Core/Fiber.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

#ifndef _WIN32
#error "Soup::Fiber: only the Win32 backend exists so far (see Fiber.h)."
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace Soup {

namespace {
// The fiber running on this thread, or nullptr while the host runs. Set by
// Resume() around the switch rather than by the fiber itself, so a fiber
// that resumes another fiber (nesting) restores correctly on the way back.
thread_local Fiber* tCurrent = nullptr;

[[noreturn]] void ThrowLastError(const char* what) {
    throw std::runtime_error(std::string("Soup::Fiber: ") + what + " failed, GetLastError()=" +
                             std::to_string(GetLastError()));
}
} // namespace

struct Fiber::Impl {
    Entry entry;
    void* handle = nullptr;       // this fiber
    void* caller = nullptr;       // whoever last Resume()d it
    bool finished = false;
    std::exception_ptr error;
    std::size_t reserve = 0;
    std::size_t highWater = 0;
    unsigned long long yields = 0;

    // Must run ON this fiber: the TIB's stack fields are per-fiber (they are
    // saved and restored by SwitchToFiber). StackLimit is the lowest
    // committed address, and it only ever moves down as the guard page is
    // touched, so StackBase - StackLimit is a true high-water mark.
    void SampleStack() {
        auto* tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());
        auto used = static_cast<std::size_t>(static_cast<char*>(tib->StackBase) -
                                             static_cast<char*>(tib->StackLimit));
        highWater = std::max(highWater, used);
    }

    static void CALLBACK Proc(void* param) {
        auto* self = static_cast<Impl*>(param);
        // Nothing may propagate out of a fiber procedure: there is no frame
        // above it to catch it. Hand it to Resume() instead.
        try {
            self->entry();
        } catch (...) {
            self->error = std::current_exception();
        }
        self->finished = true;
        self->SampleStack();
        // Returning from a fiber procedure exits the whole thread, so a
        // finished fiber parks here; Resume() never switches to it again.
        for (;;) {
            SwitchToFiber(self->caller);
        }
    }
};

Fiber::Fiber(Entry entry, std::size_t stackReserveBytes) : impl_(std::make_unique<Impl>()) {
    impl_->entry = std::move(entry);
    impl_->reserve = stackReserveBytes;
    // Commit 0 = the executable's default initial commit; the rest of the
    // reservation is committed a page at a time as it is touched, which is
    // what makes StackHighWaterBytes() meaningful.
    impl_->handle = CreateFiberEx(0, stackReserveBytes, FIBER_FLAG_FLOAT_SWITCH, &Impl::Proc, impl_.get());
    if (impl_->handle == nullptr) {
        ThrowLastError("CreateFiberEx");
    }
}

Fiber::~Fiber() {
    if (impl_ && impl_->handle != nullptr) {
        // A fiber deleting itself would end the thread. Owners destroy game
        // fibers from the host, between frames, which is the only safe place.
        if (tCurrent == this) {
            std::terminate();
        }
        DeleteFiber(impl_->handle); // no unwinding -- see the class comment
    }
}

bool Fiber::Resume() {
    if (impl_->finished) {
        return false;
    }
    if (tCurrent == this) {
        throw std::logic_error("Soup::Fiber::Resume: a fiber cannot resume itself");
    }
    // SwitchToFiber needs the caller to be a fiber too. The host thread is
    // converted once and left converted; converting back would invalidate
    // the handle any suspended fiber holds as its `caller`.
    if (!IsThreadAFiber()) {
        if (ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH) == nullptr) {
            ThrowLastError("ConvertThreadToFiberEx");
        }
    }
    impl_->caller = GetCurrentFiber();
    Fiber* previous = tCurrent;
    tCurrent = this;
    SwitchToFiber(impl_->handle);
    tCurrent = previous;

    if (impl_->error) {
        std::exception_ptr e = std::exchange(impl_->error, nullptr);
        std::rethrow_exception(e);
    }
    return !impl_->finished;
}

void Fiber::YieldToHost() {
    Fiber* self = tCurrent;
    if (self == nullptr) {
        throw std::logic_error("Soup::Fiber::YieldToHost called outside a fiber");
    }
    self->impl_->SampleStack();
    ++self->impl_->yields;
    SwitchToFiber(self->impl_->caller);
}

Fiber* Fiber::Current() {
    return tCurrent;
}

bool Fiber::Finished() const {
    return impl_->finished;
}

std::size_t Fiber::StackHighWaterBytes() const {
    return impl_->highWater;
}

std::size_t Fiber::StackReserveBytes() const {
    return impl_->reserve;
}

unsigned long long Fiber::YieldCount() const {
    return impl_->yields;
}

} // namespace Soup
