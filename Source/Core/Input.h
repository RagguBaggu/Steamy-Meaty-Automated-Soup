#pragma once

#include <array>
#include <cstdint>
#include <vector>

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

    // The twelve buttons in the order binding tables use: the high byte's
    // bits from the top (B Y Select Start Up Down Left Right), then the low
    // byte's (A X L R).
    static constexpr int kButtonCount = 12;
    static constexpr std::array<Button, kButtonCount> kAllButtons = {
        kB, kY, kSelect, kStart, kUp, kDown, kLeft, kRight, kA, kX, kL, kR,
    };

    // One physical input that presses a SNES button. Codes are SDL3's
    // (SDL_Scancode, SDL_GamepadButton, SDL_GamepadAxis), so a binding
    // table survives a restart unchanged. Keyboard bindings are read for
    // either player; gamepad bindings read that player's own gamepad.
    struct Binding {
        enum class Kind : uint8_t { Key, GamepadButton, GamepadAxis };
        Kind kind = Kind::Key;
        int16_t code = 0;
        int8_t direction = 0; // GamepadAxis only: +1 or -1

        bool operator==(const Binding&) const = default;
    };
    // Per button, in kAllButtons order: every input that presses it.
    using BindingSet = std::array<std::vector<Binding>, kButtonCount>;
    // An axis past this (of 32767) counts as pressed: half-way, so a stick
    // resting slightly off centre never holds a direction down.
    static constexpr int16_t kAxisThreshold = 16384;

    Input();
    ~Input();

    // Samples the keyboard and any connected gamepads through each
    // player's bindings. Call once per frame, matching the original
    // hardware's once-per-frame auto-joypad-read.
    void Poll();

    // The mapping Poll() uses. Defaults to DefaultBindings(player).
    void SetBindings(int player, const BindingSet& bindings);
    const BindingSet& Bindings(int player) const;
    // Player 1: arrows, Enter, Right Shift, Z X A S Q W, plus the first
    // gamepad's buttons and left stick. Player 2: the second gamepad only.
    static BindingSet DefaultBindings(int player);
    // Whether one binding is held right now (live, not the last latch) --
    // for a bindings screen to light up what the player is pressing.
    bool IsBindingHeld(int player, const Binding& binding) const;
    // The gamepad a player reads, or nullptr (for a bindings screen's
    // capture, and its device line).
    SDL_Gamepad* Gamepad(int player) const;
    // Opens newly connected gamepads and drops unplugged ones. Poll()
    // already does this; a bindings screen calls it while the game is paused.
    void RefreshGamepads();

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
    BindingSet bindings_[2] = {DefaultBindings(0), DefaultBindings(1)};
};

} // namespace Soup
