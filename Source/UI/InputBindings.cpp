#include "UI/InputBindings.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <sstream>

#include "UI/CVar.h"

namespace UI {
namespace {

using Binding = Soup::Input::Binding;
using BindingSet = Soup::Input::BindingSet;

// CVar-name suffixes, in Soup::Input::kAllButtons order.
constexpr std::array<const char*, Soup::Input::kButtonCount> kCVarNames = {
    "B", "Y", "Select", "Start", "Up", "Down", "Left", "Right", "A", "X", "L", "R",
};

std::string CVarName(int player, int buttonIndex) {
    return std::string("gInput.P") + std::to_string(player + 1) + "." + kCVarNames[buttonIndex];
}

std::string Serialize(const std::vector<Binding>& bindings) {
    std::string out;
    for (const Binding& b : bindings) {
        if (!out.empty()) {
            out += ' ';
        }
        switch (b.kind) {
            case Binding::Kind::Key: out += 'k' + std::to_string(b.code); break;
            case Binding::Kind::GamepadButton: out += 'p' + std::to_string(b.code); break;
            case Binding::Kind::GamepadAxis:
                out += 'a' + std::to_string(b.code) + (b.direction < 0 ? '-' : '+');
                break;
        }
    }
    // An explicitly empty button must not read back as "use the default".
    return out.empty() ? "none" : out;
}

std::vector<Binding> Parse(const std::string& text) {
    std::vector<Binding> out;
    std::istringstream in(text);
    std::string token;
    while (in >> token) {
        if (token.size() < 2) {
            continue;
        }
        Binding b;
        char* end = nullptr;
        const long code = std::strtol(token.c_str() + 1, &end, 10);
        if (end == token.c_str() + 1 || code < 0 || code > 0x7FFF) {
            continue;
        }
        b.code = static_cast<int16_t>(code);
        if (token[0] == 'k' && *end == '\0') {
            b.kind = Binding::Kind::Key;
        } else if (token[0] == 'p' && *end == '\0') {
            b.kind = Binding::Kind::GamepadButton;
        } else if (token[0] == 'a' && (*end == '+' || *end == '-') && end[1] == '\0') {
            b.kind = Binding::Kind::GamepadAxis;
            b.direction = *end == '-' ? -1 : +1;
        } else {
            continue;
        }
        if (std::find(out.begin(), out.end(), b) == out.end()) {
            out.push_back(b);
        }
    }
    return out;
}

const char* PadButtonName(SDL_GamepadButton button, SDL_Gamepad* gamepad) {
    // The face buttons by what is printed on the controller in hand; with
    // none connected, by position.
    if (gamepad && button <= SDL_GAMEPAD_BUTTON_NORTH) {
        switch (SDL_GetGamepadButtonLabelForType(SDL_GetGamepadType(gamepad), button)) {
            case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
            case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
            case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
            case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
            default: break;
        }
    }
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return "South face";
        case SDL_GAMEPAD_BUTTON_EAST: return "East face";
        case SDL_GAMEPAD_BUTTON_WEST: return "West face";
        case SDL_GAMEPAD_BUTTON_NORTH: return "North face";
        case SDL_GAMEPAD_BUTTON_BACK: return "Back/Select";
        case SDL_GAMEPAD_BUTTON_GUIDE: return "Guide";
        case SDL_GAMEPAD_BUTTON_START: return "Start";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "Left Stick Click";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "Right Stick Click";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "Left Bumper";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "Right Bumper";
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-Pad Up";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-Pad Down";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-Pad Left";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-Pad Right";
        case SDL_GAMEPAD_BUTTON_MISC1: return "Misc";
        case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Touchpad";
        default: break;
    }
    return nullptr;
}

// --- capture ----------------------------------------------------------------

struct CaptureState {
    bool active = false;
    int player = 0;
    int buttonIndex = 0;
    int lastDrawnFrame = 0;
    uint64_t deadlineMs = 0;
    std::vector<bool> keysHeld;                           // held at the start, until released
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padHeld{};  // likewise
    std::array<bool, SDL_GAMEPAD_AXIS_COUNT * 2> axisHeld{};
    std::string message;
};
CaptureState g_capture;

constexpr int16_t kCaptureAxisThreshold = 24000; // a deliberate push, not a brush

void Commit(Soup::Input& input, const Binding& binding) {
    BindingSet set = input.Bindings(g_capture.player);
    for (auto& list : set) {
        list.erase(std::remove(list.begin(), list.end(), binding), list.end());
    }
    set[g_capture.buttonIndex].push_back(binding);
    input.SetBindings(g_capture.player, set);
    SaveInputBindings(input, g_capture.player);
    g_capture.active = false;
}

} // namespace

void LoadInputBindings(Soup::Input& input) {
    for (int player = 0; player < 2; ++player) {
        BindingSet set = Soup::Input::DefaultBindings(player);
        for (int i = 0; i < Soup::Input::kButtonCount; ++i) {
            const std::string text = CVarGetString(CVarName(player, i), "");
            if (!text.empty()) {
                set[i] = text == "none" ? std::vector<Binding>{} : Parse(text);
            }
        }
        input.SetBindings(player, set);
    }
}

void SaveInputBindings(const Soup::Input& input, int player) {
    const BindingSet defaults = Soup::Input::DefaultBindings(player);
    const BindingSet& set = input.Bindings(player);
    for (int i = 0; i < Soup::Input::kButtonCount; ++i) {
        if (set[i] == defaults[i]) {
            CVarClear(CVarName(player, i));
        } else {
            CVarSetString(CVarName(player, i), Serialize(set[i]));
        }
    }
}

std::string BindingLabel(const Binding& binding, SDL_Gamepad* gamepad) {
    switch (binding.kind) {
        case Binding::Kind::Key: {
            const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(binding.code));
            return (name && name[0]) ? name : "Key " + std::to_string(binding.code);
        }
        case Binding::Kind::GamepadButton: {
            const char* name = PadButtonName(static_cast<SDL_GamepadButton>(binding.code), gamepad);
            return name ? name : "Button " + std::to_string(binding.code);
        }
        case Binding::Kind::GamepadAxis: {
            const bool negative = binding.direction < 0;
            switch (static_cast<SDL_GamepadAxis>(binding.code)) {
                case SDL_GAMEPAD_AXIS_LEFTX: return negative ? "Left Stick Left" : "Left Stick Right";
                case SDL_GAMEPAD_AXIS_LEFTY: return negative ? "Left Stick Up" : "Left Stick Down";
                case SDL_GAMEPAD_AXIS_RIGHTX: return negative ? "Right Stick Left" : "Right Stick Right";
                case SDL_GAMEPAD_AXIS_RIGHTY: return negative ? "Right Stick Up" : "Right Stick Down";
                case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return "Left Trigger";
                case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return "Right Trigger";
                default: break;
            }
            return "Axis " + std::to_string(binding.code) + (negative ? "-" : "+");
        }
    }
    return "?";
}

const char* SnesButtonName(int buttonIndex) {
    return (buttonIndex >= 0 && buttonIndex < Soup::Input::kButtonCount) ? kCVarNames[buttonIndex] : "?";
}

void BeginCapture(Soup::Input& input, int player, int buttonIndex) {
    g_capture = CaptureState{};
    g_capture.active = true;
    g_capture.player = player;
    g_capture.buttonIndex = buttonIndex;
    g_capture.lastDrawnFrame = ImGui::GetFrameCount();
    g_capture.deadlineMs = SDL_GetTicks() + 6000;
    // Whatever is held as the capture starts (the Enter or pad button that
    // pressed "+", a resting trigger) only counts once it has been let go.
    int keyCount = 0;
    const bool* keys = SDL_GetKeyboardState(&keyCount);
    g_capture.keysHeld.assign(keys, keys + keyCount);
    input.RefreshGamepads();
    if (SDL_Gamepad* gamepad = input.Gamepad(player)) {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
            g_capture.padHeld[b] = SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(b));
        }
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) {
            const int value = SDL_GetGamepadAxis(gamepad, static_cast<SDL_GamepadAxis>(a));
            g_capture.axisHeld[a * 2] = value <= -kCaptureAxisThreshold;
            g_capture.axisHeld[a * 2 + 1] = value >= kCaptureAxisThreshold;
        }
    }
}

void UpdateCapture(Soup::Input& input) {
    if (!g_capture.active) {
        return;
    }
    g_capture.lastDrawnFrame = ImGui::GetFrameCount();
    if (SDL_GetTicks() > g_capture.deadlineMs) {
        g_capture.active = false;
        return;
    }

    int keyCount = 0;
    const bool* keys = SDL_GetKeyboardState(&keyCount);
    for (int sc = 0; sc < keyCount && sc < static_cast<int>(g_capture.keysHeld.size()); ++sc) {
        if (!keys[sc]) {
            g_capture.keysHeld[sc] = false;
            continue;
        }
        if (g_capture.keysHeld[sc]) {
            continue;
        }
        if (sc == SDL_SCANCODE_ESCAPE) {
            g_capture.active = false;
            return;
        }
        if (sc == SDL_SCANCODE_F1 || sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12) {
            g_capture.message = std::string(SDL_GetScancodeName(static_cast<SDL_Scancode>(sc))) +
                                " is one of the port's hotkeys, so it can't be a game button.";
            g_capture.keysHeld[sc] = true;
            continue;
        }
        Commit(input, Binding{Binding::Kind::Key, static_cast<int16_t>(sc), 0});
        return;
    }

    SDL_Gamepad* gamepad = input.Gamepad(g_capture.player);
    if (!gamepad) {
        return;
    }
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
        const bool down = SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(b));
        if (!down) {
            g_capture.padHeld[b] = false;
        } else if (!g_capture.padHeld[b]) {
            Commit(input, Binding{Binding::Kind::GamepadButton, static_cast<int16_t>(b), 0});
            return;
        }
    }
    for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) {
        const int value = SDL_GetGamepadAxis(gamepad, static_cast<SDL_GamepadAxis>(a));
        for (int side = 0; side < 2; ++side) {
            const bool pushed = side == 0 ? value <= -kCaptureAxisThreshold : value >= kCaptureAxisThreshold;
            bool& held = g_capture.axisHeld[a * 2 + side];
            if (!pushed) {
                held = false;
            } else if (!held) {
                Commit(input, Binding{Binding::Kind::GamepadAxis, static_cast<int16_t>(a),
                                      static_cast<int8_t>(side == 0 ? -1 : +1)});
                return;
            }
        }
    }
}

void CancelCapture() {
    g_capture.active = false;
}

bool InputCaptureActive() {
    // A capture only lives while its page draws: closing the menu or
    // leaving the page ends it without a stray binding.
    if (g_capture.active && ImGui::GetFrameCount() - g_capture.lastDrawnFrame > 2) {
        g_capture.active = false;
    }
    return g_capture.active;
}

bool IsCapturing(int player, int buttonIndex) {
    return InputCaptureActive() && g_capture.player == player && g_capture.buttonIndex == buttonIndex;
}

const std::string& CaptureMessage() {
    return g_capture.message;
}

} // namespace UI
