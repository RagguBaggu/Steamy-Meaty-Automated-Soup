#pragma once

#include "UI/GameID.h"

namespace UI {

struct UIContext;

// Widgets bound straight to a CVar (UI/CVar.h): each reads the CVar,
// draws, writes it back when the user changes it and returns true on that
// frame. A page's option is one line:
//
//     UI::CVarCheckbox("Integer scaling", "gVideo.IntegerScale", true,
//                      "Scale the picture by whole multiples only.");

bool CVarCheckbox(const char* label, const char* cvar, bool defaultValue, const char* tooltip = nullptr);
bool CVarSliderInt(const char* label, const char* cvar, int defaultValue, int min, int max, const char* format = "%d",
                   const char* tooltip = nullptr);
bool CVarSliderFloat(const char* label, const char* cvar, float defaultValue, float min, float max,
                     const char* format = "%.2f", const char* tooltip = nullptr);
bool CVarCombo(const char* label, const char* cvar, int defaultValue, const char* const items[], int itemCount,
               const char* tooltip = nullptr);

// A tooltip that wraps: ImGui::SetTooltip never breaks a line, so a long
// one ran off the edge of the window. Every tooltip in the UI goes
// through this.
void Tooltip(const char* text);
// A "(?)" after the previous item that shows `text` on hover.
void HelpMarker(const char* text);
// A heading with a rule under it, for grouping a page's options.
void SectionHeader(const char* text);
// A dimmed, wrapped paragraph: the honest "not built yet" note.
void Notice(const char* text);
// True when `game` is running. Otherwise draws a notice saying so (and
// pointing at Dev Tools > Level Select) and returns false; a game tool
// page calls it first and returns if it fails.
bool RequireGameRunning(UIContext& ctx, GameID game);
// The ROM path box, Browse and Import, and the import's log: the whole of
// the first-boot "Import ROM" window, and the lower half of Settings >
// ROM & Assets.
void DrawRomImportForm(UIContext& ctx);

} // namespace UI
