# SMAS PC Port — Architecture

## Goal

Port Super Mario All-Stars (and All-Stars + World) to a native, moddable C++
application, using the hand-written disassembly in this repo as the porting
blueprint. Primary design pressure is **end-user moddability**, following the
Ship of Harkinian (SoH) model: a readable, hand-translated decomp running
against a small hardware-abstraction library, with an ImGui-based settings/
enhancement layer over the game's own UI.

## Why not a static recompiler

[`snesrecomp`](https://github.com/mstan/snesrecomp) already exists and has
been used to ship [Super Mario World Recomp](https://github.com/mstan/SuperMarioWorldRecomp),
A Link to the Past, and DKC2 PC ports. It statically translates 65816 machine
code straight from a ROM into C and links it against a LakeSnes-derived
hardware core. That's the wrong tool for this project's goal: recompiler
output is optimized for "runs correctly," not "reads like source," and it's
generated straight from ROM bytes rather than from labeled, commented
disassembly.

The disassembly this project ports from (kept in a separate local checkout,
not part of this repo — see "Repository layout" below) already has the
better raw material: `SMW/Routine_Macros_SMW.asm` and its siblings are
hand-labeled per routine
(`ROUTINE_SMW_UploadStatusBarTilemap`, `ROUTINE_RT01_SMW_GameMode12_PrepareLevel`,
etc.) with inline notes on glitches, dependencies, and LM-hijack points. That's
exactly the shape of source a decomp-style hand port needs, and it's what SoH
itself is built from (OoT's decompiled C, not a recompiler's output). So the
plan is: **hand-translate each disassembled routine into a C++ function**,
same granularity, same names where practical, checked into per-game source
trees that stay next to the disassembly they came from.

## Layers

```
┌─────────────────────────────────────────────────────────────┐
│  UI Layer            ImGui overlay + CVar config system      │
│                       (settings, enhancements, debug tools)  │
├─────────────────────────────────────────────────────────────┤
│  Ported Game Logic    Hand-translated C++, one module per    │
│  (Games/SMB1, SMW…)   game, mirrors the disassembly 1:1      │
├─────────────────────────────────────────────────────────────┤
│  Core (libSoup)        SNES hardware abstraction:            │
│                         - PPU reimplementation (BG layers,   │
│                           sprites/OAM, Mode 7, HDMA, windows,│
│                           color math)                        │
│                         - Memory bus / RAM map (replaces     │
│                           raw SNES addressing with structs)  │
│                         - Input polling                      │
│                         - Save data (SRAM-equivalent)        │
│                         - Song/Audio provider interface       │
├─────────────────────────────────────────────────────────────┤
│  Platform Layer        SDL2 (window, input, audio out),      │
│                         OpenGL renderer backend               │
├─────────────────────────────────────────────────────────────┤
│  Asset Pipeline         Tools/ExtractAssets equivalent:       │
│                         ROM → resource pack (textures,        │
│                         tilemaps, levels, samples, sequences) │
└─────────────────────────────────────────────────────────────┘
```

`libSoup` is this project's equivalent of libultraship: it's the only layer
that knows about SNES hardware concepts. Ported game code calls into it
(`Soup::PPU::SetBGScroll(...)`, `Soup::Input::Poll()`) the same way original
routines wrote to PPU registers — but the register-level accuracy lives in
one place instead of being reimplemented per game.

### PPU strategy

Reimplement at register level (BG scroll/tilemaps, OAM, Mode 7 matrix,
HDMA-driven per-scanline effects, color math/windowing), not as a cycle-exact
emulator and not as a high-level command-stream translator like SoH's Fast3D.
These games lean hard on HDMA gradient tricks and Mode 7 — register-level
fidelity is what keeps those working without game-specific hacks, while
staying a normal, inspectable renderer that can support resolution scaling
and texture-pack overrides later.

### Audio strategy

Per your call: emulate the APU as a black box by default, but design the
audio system as a **provider interface** rather than a single hardcoded
path, so it isn't a dead end:

- Every original music/SFX cue keeps its original N-SPC song/sample ID as a
  stable identifier (pulled straight from each game's `SPC700/` disassembly —
  see `SMW/SPC700/Engine.asm` in the disassembly checkout, `samples.asm`,
  `level_music.asm`, etc.).
- `Soup::Audio::ISongProvider` resolves a song ID to a PCM stream. The
  default provider is a black-box SPC700+DSP core (e.g. blargg's
  `Snes_Spc`/`Game_Music_Emu`, which — bonus — also emulates the NES's 2A03,
  so it can double as the engine for user-supplied `.nsf` tracks without a
  second dependency) fed the extracted original engine binary and BRR
  samples. This ships first and guarantees note-for-note original audio.
- Later, additional providers can be registered per song slot without
  touching ported gameplay code:
  - **Tracker modules** (MOD/XM/IT/S3M-style SNES/NES-style remixes) via
    `libopenmpt` (BSD-licensed, handles this format family directly).
  - **Streamed OGG/MP3** with sample-accurate loops: decode via
    `miniaudio`/`stb_vorbis`, with `loop_start_sample`/`loop_end_sample`
    read from a sidecar file per track (not embedded tags — MP3 has no
    clean equivalent of Vorbis comments, so a uniform sidecar format works
    for both formats and stays easy for modders to hand-edit).
- A "music pack" is just a resource-pack overlay that maps song IDs to an
  alternate provider + file. Selectable per pack or per track from the CVar
  settings UI, same mental model as SoH's alternate texture/asset packs.

This means the black-box APU emulator never has to become a bottleneck for
these features — it's provider #1, not a wall.

## Display & aspect ratio

Goal: never blur the native image, and treat 16:9 as an enhancement to what's
rendered rather than a stretch of it.

### Why the image blurs on modern displays

SNES output is 256×224 with **non-square pixels** — on a real CRT that's
stretched to fill a 4:3 tube, so "accurate 4:3" is itself already a
deliberate ~1.1667× horizontal stretch, not square pixels. The actual cause
of emulator "blur" complaints isn't that stretch, it's scaling 256×224 to an
arbitrary window size in a single bilinear pass. Fix: **always integer-scale
first with nearest-neighbor sampling**, and only ever apply a soft filter (if
any) to the small fractional remainder needed to fill the rest of the window
— never to the whole image.

Rendering pipeline:

1. `libSoup`'s PPU renders into an internal framebuffer at native resolution
   (256×224, region-dependent).
2. Nearest-neighbor upscale by the largest integer factor that fits the
   output window (e.g. 4×, 5×).
3. Output sub-mode, both driven by a `gfx_scale_mode` CVar:
   - **Pixel Perfect** — stop at the integer scale, letterbox/pillarbox the
     remainder with black bars. Zero blur, guaranteed, at the cost of not
     always filling the display.
   - **Fill Screen** — one additional minimal-blur pass (sharp-bilinear
     style) for just the leftover fractional gap between the integer scale
     and the window size. Standard technique (same idea as RetroArch's
     "integer scale + sharp-bilinear"); far crisper than a single bilinear
     stretch straight from 256×224.
4. `gfx_pixel_ar` CVar selects the horizontal correction applied during that
   scale: `Square` (1:1, modern-pixel-art look) or `CRT4:3` (~1.1667×
   horizontal, matches original hardware output). Region-aware (PAL's
   correction factor differs from NTSC's).

### 4:3 vs 16:9

Two tiers, `gfx_aspect_mode` CVar:

- **Pillarbox (default, always available)** — render the native 4:3-corrected
  image, black bars fill a 16:9 window. No distortion, no game-logic
  changes, byte-for-byte the same gameplay as vanilla. This is what "16:9
  support" means until a given game's widescreen work (below) is done.
- **True widescreen (opt-in enhancement, per game)** — since the PPU and
  camera are hand-ported rather than emulated against a fixed framebuffer,
  the internal canvas can actually be widened (e.g. ~398px at 224 lines for
  16:9) and the camera/HDMA-window/sprite-activation ranges parameterized to
  match, revealing more of the level instead of stretching pixels — the same
  technique Ship of Harkinian uses for OoT/MM's dynamic-FOV widescreen mode.
  This requires real per-game work the disassembly doesn't hand us for free:
  - HUD/status-bar tilemaps are currently drawn at fixed screen-relative
    tile positions (e.g. `ROUTINE_SMW_UploadStatusBarTilemap`) and need
    re-anchoring to the new screen edges instead of stretching.
  - Camera scroll bounds and sprite spawn/despawn ranges are hardcoded
    around the 256px view in the disassembly and need to become
    configurable rather than magic numbers.
  - Revealing extra horizontal space can expose things level design relied
    on keeping just offscreen (surprise enemies, hidden setups) — an
    accepted, opt-in tradeoff, not a bug to chase away.
  Ships per game, after that game's vanilla 4:3 port is solid — not part of
  the initial SMB1 MVP.

## Asset pipeline

The existing disassembly already separates copyrighted ROM data from source
(`ExtractAssets.bat` pulls graphics/tilemaps/audio out of a user-supplied
ROM). The port extends that same pattern instead of replacing it:

1. Reuse/extend the existing extraction scripts to pull raw assets.
2. Convert into portable formats (bitplane graphics → PNG/texture atlases,
   BRR samples → the APU core's native sample format, sequence data →
   provider-ready song files, tilemaps/levels → a simple binary or JSON
   format the ported code reads directly).
3. Pack into a resource-pack archive (our OTR/O2R equivalent) consumed at
   runtime. Base game packs and user mod packs both use this format so
   texture/music/level replacement is a first-class feature, not a hack.

Raw ROMs and extracted copyrighted assets stay out of git, matching the
original repo's policy.

## Repository layout

This repo holds the port only — the disassembly (`Yoshifanatic1/SMW-SMAS-SMASW-Disassembly`)
it's ported from lives in a **separate local checkout**, not committed here
and not a submodule (it's copyrighted-adjacent reference material, not a
build dependency). Porting a routine means reading it from that checkout and
hand-translating it into the matching file under `Source/Games/`; the two
checkouts aren't otherwise linked, so relative paths into the disassembly
(like the ones earlier in this doc) only resolve if you happen to have both
checked out as siblings.

```
/Source/
  /Core/            libSoup: PPU, memory bus, input, save data, audio providers
  /Games/
    /SMB1/ /SMBLL/ /SMB2U/ /SMB3/ /SMW/   one module per game, ported 1:1 from
                                            the matching disassembly folder
    /SMAS/          menu/wrapper shell — mirrors how SMAS/RomMap incsrc's the
                     four component games; SMASW variant adds SMW
  /Platform/        SDL2 windowing/input/audio-out, OpenGL renderer backend
  /UI/              ImGui overlay, CVar config system, menus
/Tools/              asset extraction + resource-pack packer (extends the
                     existing ExtractAssets.bat scripts)
/ThirdParty/         SDL2, Dear ImGui, chosen audio libs, as submodules
/docs/               this file and future design notes
CMakeLists.txt
```

## Porting order

Smallest, least PPU-exotic game first, to prove the whole pipeline
(extraction → resource pack → ported routines → render/audio) end-to-end
before tackling the biggest codebase:

1. **SMB1** (~38k line disassembly, simplest PPU usage, no Mode 7) — MVP.
2. **SMBLL** — near-identical engine to SMB1, low incremental cost.
3. **SMB2U**
4. **SMB3** — bigger and more PPU/HDMA-feature-heavy than 1–3.
5. **SMAS shell** — once all four components run, port the ~10k line
   `Routine_Macros_SMAS.asm` wrapper (menu, game select) that glues them
   together, matching the disassembly's own structure.
6. **SMW** (~104k lines, heaviest Mode 7/HDMA/overworld usage) — largest
   single effort, can start in parallel once `libSoup`'s PPU is proven out
   by steps 1–4.
7. **SMASW shell**.

## Modding story

- **Resource packs**: texture, level, and music replacement via overlay
  packs, no C++ required for most content mods.
- **Code mods**: ported routines keep their original disassembly names and
  boundaries, so behavior hooks/overrides can attach at the same routine
  granularity the original romhacking community already thinks in terms of.
  Start with static hook points; a dynamic mod-loading story (separate
  DLL/so per mod, SoH's later approach) is a fine phase-2 addition once the
  hook surface exists.
- **UI**: ImGui overlay for settings/enhancements/debug (CVar-backed,
  persisted config), layered over the game's native menus rather than
  replacing them — same split SoH uses between native UI and ImGui overlay.

## Open decisions (not yet settled)

- **Renderer backend beyond OpenGL** (D3D11/Metal, like SoH) — punt until
  cross-platform need is concrete.
- **Dynamic mod-loading mechanism** — deferred to phase 2, once enough of
  the hook surface exists to design it against real cases instead of
  speculation.
- **`libSoup` mapper-agnosticism beyond LoROM** — every game in this port's
  roadmap (SMB1/SMBLL/SMB2U/SMB3/SMW, bundled in the SMAS/SMASW cart) is
  LoROM, so `Soup::Bus` (`Source/Core/Bus.h`) only implements LoROM address
  decoding. Generalizing it (a `Mapper` strategy for HiROM/SA1/SuperFX/etc.,
  for reuse in an unrelated future SNES project) is deferred until a second
  project actually needs it — real requirements should drive that design,
  not speculation now.
