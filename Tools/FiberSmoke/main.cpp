// Soup::Fiber smoke test (SMB2U plan, P0.1).
//
// Each case pins down one clause of the contract in Source/Core/Fiber.h,
// and case 2 is a direct model of SMB2U's WaitForVBlank spin loop and the
// VBlank routine's conditional release (docs/SMB2U_PORT_PLAN.md 1.1).
// Exits nonzero if anything fails.

#include "Core/Fiber.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using Soup::Fiber;

namespace {

int gFailures = 0;

void Check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        ++gFailures;
    }
}

void OrderAndLifetime() {
    std::puts("1. resume/yield order, Finished, YieldCount");
    std::vector<int> log;
    Fiber f([&] {
        log.push_back(1);
        Fiber::YieldToHost();
        log.push_back(2);
        Fiber::YieldToHost();
        log.push_back(3);
    });
    Check(log.empty(), "entry does not run before the first Resume");
    Check(f.Resume() && log == std::vector<int>{1}, "first Resume runs to the first yield");
    Check(f.Resume() && log == std::vector<int>{1, 2}, "second Resume continues after it");
    Check(!f.Resume() && log == std::vector<int>{1, 2, 3}, "third Resume runs to the end, returns false");
    Check(f.Finished(), "Finished() after the entry returns");
    Check(!f.Resume() && log.size() == 3, "Resume on a finished fiber is a no-op");
    Check(f.YieldCount() == 2, "YieldCount counts yields");
}

// The WaitForVBlank shape: arm the flag, spin until bit 7 is set, yielding
// to the host each time round. The host's "VBlank" releases a waiter only if
// one armed the flag -- SMB2U_VBlankRoutine's `LDA flag / BNE short_path`.
void WaitForVBlankModel() {
    std::puts("2. the SMB2U WaitForVBlank model");
    uint8_t waitFlag = 0xFF; // nobody waiting
    int framesDone = 0;
    Fiber game([&] {
        for (int i = 0; i < 3; ++i) {
            waitFlag = 0; // STZ WaitForVBlankFlag
            while (!(waitFlag & 0x80)) {
                Fiber::YieldToHost(); // LDA flag / BPL - : the only yield point
            }
            ++framesDone; // everything after the wait
        }
    });
    auto vblank = [&](bool nmiEnabled) {
        if (!nmiEnabled) {
            return; // no NMI, no VBlank routine
        }
        if (waitFlag == 0) {
            --waitFlag; // DEC WaitForVBlankFlag -> $FF, bit 7 set
        } // else: the short path, no DEC
    };

    game.Resume(); // runs to the first wait
    Check(framesDone == 0 && waitFlag == 0, "the first wait arms the flag and yields");
    vblank(true);
    game.Resume();
    Check(framesDone == 1, "one VBlank releases exactly one wait");

    // NMI disabled: the cartridge would spin forever; so must the port.
    for (int i = 0; i < 3; ++i) {
        vblank(false);
        game.Resume();
    }
    Check(framesDone == 1 && waitFlag == 0, "with NMI off the wait keeps spinning, it does not run on");
    vblank(true);
    game.Resume();
    Check(framesDone == 2, "and releases on the next real VBlank");
    vblank(true);
    Check(!game.Resume() && framesDone == 3, "third wait released; entry finished");

    // The short path: a VBlank with no armed waiter must not touch the flag.
    uint8_t before = waitFlag;
    vblank(true);
    Check(waitFlag == before, "a VBlank with nobody waiting leaves the flag alone");
}

void Exceptions() {
    std::puts("3. an exception crosses to Resume, not through the stack switch");
    Fiber f([] {
        Fiber::YieldToHost();
        throw std::runtime_error("boom");
    });
    f.Resume();
    bool caught = false;
    try {
        f.Resume();
    } catch (const std::runtime_error& e) {
        caught = std::strcmp(e.what(), "boom") == 0;
    }
    Check(caught, "the second Resume rethrows the entry's exception");
    Check(f.Finished(), "and the fiber is finished afterwards");

    bool outside = false;
    try {
        Fiber::YieldToHost();
    } catch (const std::logic_error&) {
        outside = true;
    }
    Check(outside, "YieldToHost outside any fiber throws logic_error");
}

struct SetsOnDestroy {
    bool* flag;
    ~SetsOnDestroy() { *flag = true; }
};

void AbandonWithoutUnwinding() {
    std::puts("4. destroying a suspended fiber does not unwind it (documented rule)");
    bool destructorRan = false;
    {
        Fiber f([&] {
            SetsOnDestroy guard{&destructorRan};
            Fiber::YieldToHost(); // abandoned here, like a JML to the shell
        });
        f.Resume();
    }
    Check(!destructorRan, "the local's destructor never runs -- keep translated locals trivial");
}

// Deep enough that the committed stack has to grow well past the initial
// commit; `volatile` keeps the frames from being optimised away.
int Recurse(int depth) {
    volatile char pad[4096];
    std::memset(const_cast<char*>(pad), depth & 0xFF, sizeof(pad));
    if (depth == 0) {
        Fiber::YieldToHost();
        return pad[17];
    }
    return Recurse(depth - 1) + pad[depth & 0xFF];
}

void StackHighWater() {
    std::puts("5. stack high-water mark");
    Fiber shallow([] { Fiber::YieldToHost(); });
    shallow.Resume();
    Fiber deep([] { Recurse(64); }); // ~256 KB of frames
    deep.Resume();
    std::printf("       shallow: %zu bytes, deep: %zu bytes, reserve: %zu\n",
                shallow.StackHighWaterBytes(), deep.StackHighWaterBytes(), deep.StackReserveBytes());
    Check(shallow.StackHighWaterBytes() > 0 && shallow.StackHighWaterBytes() < 64 * 1024,
          "a shallow fiber reports a small high-water mark");
    Check(deep.StackHighWaterBytes() >= 256 * 1024, "a deep one reports at least what it used");
    Check(deep.StackHighWaterBytes() <= deep.StackReserveBytes(), "and never more than its reservation");
    deep.Resume();
    Check(deep.Finished(), "the deep fiber unwinds and finishes normally");
}

void Nesting() {
    std::puts("6. a fiber can resume another; Current() is right at every level");
    Check(Fiber::Current() == nullptr, "Current() is null on the host");
    Fiber* seenInOuter = nullptr;
    Fiber* seenInInner = nullptr;
    Fiber* seenInOuterAfter = nullptr;
    Fiber* outerPtr = nullptr;
    Fiber inner([&] {
        seenInInner = Fiber::Current();
        Fiber::YieldToHost(); // back to outer, not to the host
    });
    Fiber outer([&] {
        seenInOuter = Fiber::Current();
        inner.Resume();
        seenInOuterAfter = Fiber::Current();
        Fiber::YieldToHost();
    });
    outerPtr = &outer;
    Check(outer.Resume(), "outer yields to the host");
    Check(seenInOuter == outerPtr && seenInInner == &inner, "Current() inside each fiber");
    Check(seenInOuterAfter == outerPtr, "inner's yield returns to outer, and Current() is restored");
    Check(Fiber::Current() == nullptr, "and to null on the host");
}

} // namespace

int main() {
    OrderAndLifetime();
    WaitForVBlankModel();
    Exceptions();
    AbandonWithoutUnwinding();
    StackHighWater();
    Nesting();
    std::printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
    return gFailures ? 1 : 0;
}
