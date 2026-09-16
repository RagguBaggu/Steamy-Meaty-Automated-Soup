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
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    int slot = 0;
    for (int i = 0; i < count && slot < 2; ++i) {
        if (gamepads_[slot]) {
            ++slot;
            continue;
        }
        SDL_Gamepad* gamepad = SDL_OpenGamepad(ids[i]);
        if (gamepad) {
            gamepads_[slot] = gamepad;
            ++slot;
        }
    }
    SDL_free(ids);
}

void Input::Poll() {
    RefreshGamepads();

    const bool* keys = SDL_GetKeyboardState(nullptr);

    for (int player = 0; player < 2; ++player) {
        uint16_t buttons = 0;

        if (player == 0 && keys) {
            if (keys[SDL_SCANCODE_UP])     buttons |= kUp;
            if (keys[SDL_SCANCODE_DOWN])   buttons |= kDown;
            if (keys[SDL_SCANCODE_LEFT])   buttons |= kLeft;
            if (keys[SDL_SCANCODE_RIGHT])  buttons |= kRight;
            if (keys[SDL_SCANCODE_RETURN]) buttons |= kStart;
            if (keys[SDL_SCANCODE_RSHIFT]) buttons |= kSelect;
            if (keys[SDL_SCANCODE_Z])      buttons |= kB;
            if (keys[SDL_SCANCODE_X])      buttons |= kA;
            if (keys[SDL_SCANCODE_A])      buttons |= kY;
            if (keys[SDL_SCANCODE_S])      buttons |= kX;
            if (keys[SDL_SCANCODE_Q])      buttons |= kL;
            if (keys[SDL_SCANCODE_W])      buttons |= kR;
        }

        if (SDL_Gamepad* gamepad = gamepads_[player]) {
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP))       buttons |= kUp;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN))     buttons |= kDown;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT))     buttons |= kLeft;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))    buttons |= kRight;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_START))         buttons |= kStart;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_BACK))          buttons |= kSelect;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH))         buttons |= kB;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_EAST))          buttons |= kA;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_WEST))          buttons |= kY;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_NORTH))         buttons |= kX;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) buttons |= kL;
            if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) buttons |= kR;
        }

        state_[player] = buttons;
    }
}

uint16_t Input::ControllerState(int player) const {
    if (player < 0 || player > 1) {
        return 0;
    }
    return state_[player];
}

void Input::AttachToBus(Bus& bus) {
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
