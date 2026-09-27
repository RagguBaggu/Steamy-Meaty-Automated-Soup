#pragma once

#include <string>

#include "Core/Input.h"

struct SDL_Gamepad;

namespace UI {

// The controller bindings as settings: one CVar per player and SNES
// button (gInput.P1.A, gInput.P2.Start, ...) holding that button's inputs,
// e.g. "k27 p1 a1+" -- k<SDL_Scancode>, p<SDL_GamepadButton>,
// a<SDL_GamepadAxis><+|->. A button with no CVar keeps Soup::Input's
// default, so a fresh install needs no file and a later default change
// reaches everyone who never rebound that button.

// Reads every binding CVar into `input`. Call once at startup, after
// CVarLoad and before the first Poll.
void LoadInputBindings(Soup::Input& input);
// Writes one player's bindings back: a button that matches the default is
// cleared rather than stored.
void SaveInputBindings(const Soup::Input& input, int player);

// A binding as the player reads it: "X", "Right Shift", "Pad Cross",
// "Left Stick Up". `gamepad` (may be null) picks face-button labels for
// the controller actually connected.
std::string BindingLabel(const Soup::Input::Binding& binding, SDL_Gamepad* gamepad);
// "A", "Start", "Up" ...
const char* SnesButtonName(int buttonIndex);

// Capture: after BeginCapture, the next key, gamepad button or stick /
// trigger push (one not already held) becomes a binding of that button,
// taken away from any other button of the same player. Escape or six
// seconds without input cancels. UpdateCapture is called every frame the
// Controls page draws; a capture whose page stops drawing ends by itself.
void BeginCapture(Soup::Input& input, int player, int buttonIndex);
void UpdateCapture(Soup::Input& input);
void CancelCapture();
// True while a capture waits: the platform then leaves Escape, the F-keys
// and ImGui's keyboard/gamepad navigation to it.
bool InputCaptureActive();
bool IsCapturing(int player, int buttonIndex);
// The last capture's refusal ("F1 is one of the port's hotkeys"), or "".
const std::string& CaptureMessage();

} // namespace UI
