// The pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md): in Archipelago mode,
// under a level's pause menu, the counted items of the playing character's
// own game -- L / R to choose, A to use. Its rules are
// Randomizer/PauseCarousel.h; the games apply a use (Games/Common/
// PauseItems.h, through Cartridge::ApplyPauseItem).

#pragma once

namespace UI {

struct UIContext;

inline constexpr const char* kCVarPauseSuitWarning = "gArchipelago.PauseSuitWarning";

// Once a game frame (UI/SaveModes.h's ServiceShellRequests): the uses
// waiting, each applied at the running game's clean point and only then
// taken out of the file's inventory; and while a pause menu is open, the
// controller -- L / R the cursor, A a use (a refused one buzzes; one that
// takes off an SMB3 suit asks first, unless told not to).
void ServicePauseCarousel(UIContext& ctx);

// Into the background draw list over the game picture, while a pause menu
// is open and the file holds any of its items -- and the suit prompt, a
// modal (A uses it, B keeps it, Y the "don't ask again" box).
void DrawPauseCarousel(UIContext& ctx);

} // namespace UI
