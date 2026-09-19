#pragma once

#include <cstdint>

struct SDL_Gamepad;

namespace Soup {

class Bus;

// Emulates the SNES's auto-joypad-read registers ($4218-$421B): the value
// each controller had latched at the start of the last V-blank. Wraps SDL3
// keyboard/gamepad polling so ported game code can read these the same way
// the original NMI handlers did. Ported code owns reproducing each game's
// own hold/press-edge bookkeeping in RAM from these raw values — this class
// only supplies the hardware-accurate raw latch.
class Input {
public:
    // Bit layout of a controller's 16-bit auto-read value, exactly as the
    // hardware lays it out and as the disassembly's !Joypad_* defines
    // (Global/Controllers/StandardJoypad.asm) spell it: the HIGH byte
    // ($4219/$421B, JOY1H) is B Y Select Start Up Down Left Right, the LOW
    // byte ($4218/$421A, JOY1L) is A X L R 0 0 0 0. (An earlier revision
    // had the two bytes swapped; the SMAS shell only ever used these
    // symbolic names so it never noticed, but SMB1 reads the two bytes
    // separately and masks them with hardware bit values.)
    enum Button : uint16_t {
        kRight  = 1u << 8,
        kLeft   = 1u << 9,
        kDown   = 1u << 10,
        kUp     = 1u << 11,
        kStart  = 1u << 12,
        kSelect = 1u << 13,
        kY      = 1u << 14,
        kB      = 1u << 15,
        kR      = 1u << 4,
        kL      = 1u << 5,
        kX      = 1u << 6,
        kA      = 1u << 7,
    };

    Input();
    ~Input();

    // Samples the keyboard and any connected gamepads. Call once per frame,
    // matching the original hardware's once-per-frame auto-joypad-read.
    void Poll();

    // Debug/testing: forces what ControllerState()/$4218 report for one
    // player, without touching the keyboard or a gamepad. Headless
    // harnesses (Tools/Smb1PlayerProbe) drive ported game code frame by
    // frame with this instead of calling Poll(); the next Poll() would
    // overwrite it.
    void DebugSetState(int player, uint16_t buttons);

    // player: 0 or 1 (this port targets the same 2-player games the
    // disassembly's own RAM maps do; controllers 3/4 read as unplugged).
    uint16_t ControllerState(int player) const;

    // Maps $4218-$421B to ControllerState(0)/ControllerState(1). Registers
    // outside that range (multitap ports, the $4212 busy bit, which belongs
    // to PPU/timing) are left for other modules to claim.
    void AttachToBus(Bus& bus);

private:
    SDL_Gamepad* gamepads_[2] = {nullptr, nullptr};
    uint16_t state_[2] = {0, 0};

    void RefreshGamepads();
};

} // namespace Soup
