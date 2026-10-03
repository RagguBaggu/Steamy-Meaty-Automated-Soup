#pragma once

#include <initializer_list>

namespace Platform {

// Where the app's runtime files live: Assets/, Save/, Packs/, Captures/,
// settings.ini and imgui.ini, all opened by relative path.
//
// A portable build (CMake option SMAS_PORTABLE, the windows-dist preset)
// keeps them beside the executable, whatever folder it was started from --
// a shortcut with another "Start in", a terminal elsewhere, a pack dropped
// on the exe. It makes each given command-line path absolute against the
// folder the app was started in, then makes the executable's folder the
// working directory. A development build leaves the working directory
// alone (the repo root, where Assets/ and Save/ are) and changes nothing.
//
// Call once, first thing in main, after the arguments are parsed. Each
// pointer is a parsed path argument (null entries and null values are
// skipped); it is repointed at storage that lives until exit.
void EnterDataRoot(std::initializer_list<const char**> pathArgs);

// True in a portable build.
bool PortableBuild();

} // namespace Platform
