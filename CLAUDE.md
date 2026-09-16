# SMAS PC Port

Native C++ port of Super Mario All-Stars (+ World), hand-translated from the
`Yoshifanatic1/SMW-SMAS-SMASW-Disassembly` disassembly, following the Ship of
Harkinian model. Full design rationale, layering, and open decisions:
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

**This repo is the port only.** The disassembly it's ported from lives in a
separate local checkout (not a submodule, not committed here — it's the
porting reference, this project doesn't redistribute it). When porting a
routine, go read it from that checkout; there's no path/link between the two
repos, so don't expect `../SMW/...`-style relative references to resolve
here.

## Repo layout

- `Source/Core/` — `libSoup`: SNES hardware abstraction (PPU, memory bus,
  input, save data, audio provider interface). Not started yet.
- `Source/Games/` — one module per game, ported 1:1 from the matching
  disassembly folder. Not started yet.
- `Source/Platform/main.cpp` — SDL3 + OpenGL3 + ImGui bootstrap. This is the
  only ported code that exists so far (Milestone 0: proves window/GL/ImGui
  come up before any libSoup or game code exists).
- `Source/UI/` — ImGui overlay, CVar config system. Not started yet.
- `Tools/` — asset extraction / resource-pack packer, extends the existing
  `ExtractAssets.bat` scripts. Not started yet.
- `ThirdParty/vcpkg` — vcpkg submodule, used in manifest mode via `vcpkg.json`.

Porting order (smallest/least PPU-exotic first): SMB1 → SMBLL → SMB2U → SMB3 →
SMAS shell → SMW → SMASW shell. See ARCHITECTURE.md "Porting order" for why.

## Build

Windows only so far, MSVC via Visual Studio 17 2022 generator, vcpkg manifest
mode for deps (SDL3, imgui w/ sdl3+opengl3 bindings).

```
# one-time per machine, or after deleting/moving the repo:
ThirdParty\vcpkg\bootstrap-vcpkg.bat -disableMetrics

cmake --preset windows-debug
cmake --build --preset windows-debug
```

Binary lands in `build/windows-debug/Debug/SMASPort.exe` (SDL3.dll is copied
next to it automatically by the POST_BUILD step in CMakeLists.txt).

`build/` is gitignored — CMake caches absolute paths, so **always delete
`build/` after moving or renaming the repo folder** and reconfigure from
scratch. vcpkg's own installed-packages tree also lives under
`ThirdParty/vcpkg/installed` (gitignored) and needs to be rebuilt too after a
move (the `cmake --preset` step above does this automatically, just takes a
few minutes to compile SDL3/imgui from source the first time).

## Status

Milestone 0 only (platform bootstrap window). No libSoup, no ported game
code, no asset pipeline yet. This repo was split off 2026-09-16 from an
earlier working copy that had the disassembly checked out alongside the
port; that original copy's git history was never pushed anywhere and isn't
part of this repo's history — this repo starts fresh from Milestone 0.
