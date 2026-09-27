#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace UI {

// Configuration variables: named, typed settings that persist in one
// text file (settings.ini in the working directory, next to Save/).
// Anything that wants a setting reads it by name, so the code that uses a
// value never needs to know which menu page draws it, and a menu page
// never owns the value it edits:
//
//     if (UI::CVarGetBool("gVideo.IntegerScale", true)) { ... }
//
// A CVar need not be declared anywhere first -- the first read creates it
// with the default it was given -- and only CVars that differ from their
// defaults are written back out. Names are dotted and prefixed by area
// (gUI., gVideo., gAudio., gCheats.<game>., gDevWindow.<id>, ...).
//
// Game code under Source/Games does not read these: the faithful path
// must not depend on a setting. The platform layer and the UI read them
// and act on the game from outside (see UI/GameTools.h).

bool CVarGetBool(std::string_view name, bool defaultValue);
int32_t CVarGetInt(std::string_view name, int32_t defaultValue);
float CVarGetFloat(std::string_view name, float defaultValue);
std::string CVarGetString(std::string_view name, std::string_view defaultValue);

void CVarSetBool(std::string_view name, bool value);
void CVarSetInt(std::string_view name, int32_t value);
void CVarSetFloat(std::string_view name, float value);
void CVarSetString(std::string_view name, std::string_view value);

// Forgets a CVar's value so its next read returns the caller's default.
void CVarClear(std::string_view name);

// Loads `path` (missing is fine: every CVar keeps its default) and
// remembers it as the file CVarSaveIfDirty writes.
void CVarLoad(const std::string& path);
// Writes the file if anything changed since the last load or save.
// Cheap to call every frame; the platform calls it about once a second
// and on exit.
bool CVarSaveIfDirty();

} // namespace UI
