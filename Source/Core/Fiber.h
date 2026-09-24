#pragma once

#include <cstddef>
#include <exception>
#include <functional>
#include <memory>

namespace Soup {

// A cooperatively scheduled execution context with its own stack.
//
// Why libSoup has one: some games are not written as per-frame state
// machines. SMB2U's screens are straight-line code with "wait for VBlank"
// spin loops in the middle -- its title screen, story crawl and character
// select are one call that does not return until a character is picked --
// and this port does not emulate a CPU that an NMI could interrupt out of
// such a loop. Running the translated game on a Fiber keeps that code in
// its original shape: the spin loop becomes
//
//     while (!(flag & 0x80)) { Soup::Fiber::YieldToHost(); }
//
// and the host's per-frame step is "Resume() the game fiber until it
// yields, then run the game's VBlank routine on the host stack". See
// docs/SMB2U_PORT_PLAN.md section 4 for the full contract.
//
// Exactly one context runs at a time, so nothing needs locking. A Fiber is
// resumed on the thread that created it.
//
// Three rules for code that runs on a Fiber, all load-bearing:
//
//  * Destroying a suspended Fiber does NOT unwind its stack: destructors of
//    objects living on it never run. Code that can be abandoned mid-call
//    (a game exiting to the shell from deep inside its call graph) must
//    keep only trivially destructible locals -- which a faithful 65816
//    translation does anyway.
//  * An exception escaping the entry function is caught at the fiber's
//    boundary and rethrown from the Resume() that observed it; it never
//    crosses a stack switch on its own.
//  * YieldToHost() may only be called from inside a running Fiber.
//
// Backend: Win32 fibers (CreateFiberEx/SwitchToFiber). The build is
// Windows-only today; a ucontext or thread-handshake backend can replace
// Fiber.cpp later without touching this interface.
//
// Known cost: a Fiber's stack cannot be serialized, so save states or
// rewind for a fiber-based game would need a different approach. Accepted
// deliberately; see the plan.
class Fiber {
public:
    using Entry = std::function<void()>;

    // Default reserve: 1 MB. The 65816 original needs a few hundred bytes;
    // what matters here is the translated C++ call depth, which is why the
    // high-water mark below exists -- measure, then resize.
    static constexpr std::size_t kDefaultStackBytes = std::size_t{1} << 20;

    explicit Fiber(Entry entry, std::size_t stackReserveBytes = kDefaultStackBytes);
    ~Fiber();

    Fiber(const Fiber&) = delete;
    Fiber& operator=(const Fiber&) = delete;

    // Host side: run the fiber until it yields or its entry returns.
    // Returns true if the fiber is still alive (it yielded), false once the
    // entry has returned. Rethrows anything the entry threw. Calling it on a
    // finished fiber is a no-op returning false.
    bool Resume();

    // Fiber side: suspend the calling fiber and return to whoever last
    // resumed it. Execution continues after this call on the next Resume().
    static void YieldToHost();

    // The fiber currently executing on this thread, or nullptr on the host.
    static Fiber* Current();

    bool Finished() const;

    // Deepest the fiber's stack has ever been, in bytes: the stack the OS
    // has committed for it, which grows a page at a time on demand and
    // never shrinks. Updated at every yield and when the entry returns.
    std::size_t StackHighWaterBytes() const;
    std::size_t StackReserveBytes() const;

    // How many times the fiber has yielded.
    unsigned long long YieldCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace Soup
