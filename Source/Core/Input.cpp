#include "Core/Input.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>

#include "Core/Bus.h"

namespace Soup {

Input::Input() {
    RefreshGamepads();
}

Input::~Input() {
    for (SDL_Gamepad* gamepad : gamepads_) {
        if (gamepad) {
            SDL_CloseGamepad(gamepad);
        }
    }
}

void Input::RefreshGamepads() {
    // Drop a gamepad that was unplugged, so its slot can take the next
    // one (a closed-over handle would otherwise hold the slot forever).
    for (SDL_Gamepad*& gamepad : gamepads_) {
        if (gamepad && !SDL_GamepadConnected(gamepad)) {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
        }
    }
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i) {
        bool alreadyOpen = false;
        for (SDL_Gamepad* gamepad : gamepads_) {
            if (gamepad && SDL_GetGamepadID(gamepad) == ids[i]) {
                alreadyOpen = true;
            }
        }
        if (alreadyOpen) {
            continue;
        }
        for (SDL_Gamepad*& gamepad : gamepads_) {
            if (!gamepad) {
                gamepad = SDL_OpenGamepad(ids[i]);
                break;
            }
        }
    }
    SDL_free(ids);
}

Input::BindingSet Input::DefaultBindings(int player) {
    auto key = [](SDL_Scancode code) { return Binding{Binding::Kind::Key, static_cast<int16_t>(code), 0}; };
    auto pad = [](SDL_GamepadButton code) {
        return Binding{Binding::Kind::GamepadButton, static_cast<int16_t>(code), 0};
    };
    auto axis = [](SDL_GamepadAxis code, int8_t direction) {
        return Binding{Binding::Kind::GamepadAxis, static_cast<int16_t>(code), direction};
    };
    // Laid out like the controller: each face button in the position the
    // SNES pad has it (A east, B south, X north, Y west).
    BindingSet set;
    auto add = [&set](Button button, Binding binding) {
        for (int i = 0; i < kButtonCount; ++i) {
            if (kAllButtons[i] == button) {
                set[i].push_back(binding);
            }
        }
    };
    if (player == 0) {
        add(kUp, key(SDL_SCANCODE_UP));
        add(kDown, key(SDL_SCANCODE_DOWN));
        add(kLeft, key(SDL_SCANCODE_LEFT));
        add(kRight, key(SDL_SCANCODE_RIGHT));
        add(kStart, key(SDL_SCANCODE_RETURN));
        add(kSelect, key(SDL_SCANCODE_RSHIFT));
        add(kB, key(SDL_SCANCODE_Z));
        add(kA, key(SDL_SCANCODE_X));
        add(kY, key(SDL_SCANCODE_A));
        add(kX, key(SDL_SCANCODE_S));
        add(kL, key(SDL_SCANCODE_Q));
        add(kR, key(SDL_SCANCODE_W));
    }
    add(kUp, pad(SDL_GAMEPAD_BUTTON_DPAD_UP));
    add(kDown, pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    add(kLeft, pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    add(kRight, pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
    add(kUp, axis(SDL_GAMEPAD_AXIS_LEFTY, -1));
    add(kDown, axis(SDL_GAMEPAD_AXIS_LEFTY, +1));
    add(kLeft, axis(SDL_GAMEPAD_AXIS_LEFTX, -1));
    add(kRight, axis(SDL_GAMEPAD_AXIS_LEFTX, +1));
    add(kStart, pad(SDL_GAMEPAD_BUTTON_START));
    add(kSelect, pad(SDL_GAMEPAD_BUTTON_BACK));
    add(kB, pad(SDL_GAMEPAD_BUTTON_SOUTH));
    add(kA, pad(SDL_GAMEPAD_BUTTON_EAST));
    add(kY, pad(SDL_GAMEPAD_BUTTON_WEST));
    add(kX, pad(SDL_GAMEPAD_BUTTON_NORTH));
    add(kL, pad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    add(kR, pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    return set;
}

void Input::SetBindings(int player, const BindingSet& bindings) {
    if (player >= 0 && player <= 1) {
        bindings_[player] = bindings;
    }
}

const Input::BindingSet& Input::Bindings(int player) const {
    return bindings_[player == 1 ? 1 : 0];
}

SDL_Gamepad* Input::Gamepad(int player) const {
    return (player >= 0 && player <= 1) ? gamepads_[player] : nullptr;
}

bool Input::IsBindingHeld(int player, const Binding& binding) const {
    switch (binding.kind) {
        case Binding::Kind::Key: {
            int count = 0;
            const bool* keys = SDL_GetKeyboardState(&count);
            return keys && binding.code >= 0 && binding.code < count && keys[binding.code];
        }
        case Binding::Kind::GamepadButton: {
            SDL_Gamepad* gamepad = Gamepad(player);
            return gamepad && SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(binding.code));
        }
        case Binding::Kind::GamepadAxis: {
            SDL_Gamepad* gamepad = Gamepad(player);
            if (!gamepad) {
                return false;
            }
            const int value = SDL_GetGamepadAxis(gamepad, static_cast<SDL_GamepadAxis>(binding.code));
            return binding.direction < 0 ? value <= -kAxisThreshold : value >= kAxisThreshold;
        }
    }
    return false;
}

void Input::Poll() {
    RefreshGamepads();
    for (int player = 0; player < 2; ++player) {
        uint16_t buttons = 0;
        for (int i = 0; i < kButtonCount; ++i) {
            for (const Binding& binding : bindings_[player][i]) {
                if (IsBindingHeld(player, binding)) {
                    buttons |= kAllButtons[i];
                    break;
                }
            }
        }
        state_[player] = buttons;
    }
}

void Input::DebugSetState(int player, uint16_t buttons) {
    if (player < 0 || player > 1) {
        return;
    }
    state_[player] = buttons;
}

uint16_t Input::ControllerState(int player) const {
    if (player < 0 || player > 1) {
        return 0;
    }
    return state_[player];
}

void Input::AttachToBus(Bus& bus) {
    // $4016/$4017, the manual serial joypad ports. Nothing here reads
    // controllers serially -- the auto-read latch below is what ported
    // code uses -- but the ports still have to read back the idle value
    // hardware gives, because SMAS_CheckWhichControllersArePluggedIn
    // turns bit 0 of each into the $4218-relative port offset its player
    // then polls ($4016 through `EOR #$01`, $4017 directly). Bit 0 reads
    // 1 on both, which is what makes that routine hand player 1 offset 0
    // and player 2 offset 2. Leaving them as open bus (0) silently sent
    // player 1 to controller 2's registers, so SMB1 saw no input at all.
    // The write side is the latch strobe, which needs no state here.
    bus.MapRegister(0x4016, 0x4017, [](uint16_t) -> uint8_t { return 0x01; },
                    [](uint16_t, uint8_t) {});
    for (int player = 0; player < 2; ++player) {
        uint16_t loAddress = static_cast<uint16_t>(0x4218 + player * 2);
        bus.MapRegister(loAddress, static_cast<uint16_t>(loAddress + 1),
            [this, player, loAddress](uint16_t offset) -> uint8_t {
                uint16_t state = ControllerState(player);
                return (offset == loAddress) ? static_cast<uint8_t>(state & 0xFF)
                                              : static_cast<uint8_t>(state >> 8);
            },
            nullptr);
    }
}

} // namespace Soup
