# SMAS PC Port — Architecture

## Goal

Port Super Mario All-Stars to a native, moddable C++ application, using the
hand-written disassembly in this repo as the porting blueprint. Primary
design pressure is **end-user moddability**, following the Ship of
Harkinian (SoH) model: a readable, hand-translated decomp running against a
small hardware-abstraction library, with an ImGui-based settings/
enhancement layer over the game's own UI.

**Scope: SMAS only — not Super Mario World or the combined SMASW shell**,
despite the disassembly's name and this doc's earlier framing. Leaving SMW
out frees up SRAM space its save data would otherwise occupy for a
longer-term goal: randomizer support, specifically an Archipelago
multiworld integration (its own in-cart state needs — tracking received/
sent item checks, etc. — is why that space matters). No concrete design
for that exists yet; it's a direction, not a committed spec.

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
│  (Games/SMB1, SMAS…)  game, mirrors the disassembly 1:1      │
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

### libSoup as a reusable library (future goal)

**Intent: libSoup eventually ships as a standalone shared library (DLL),
reusable by other SNES decomp/port projects, not just this one.** Today
it's `smas_engine`, a CMake static library holding everything under
`Source/` except `Source/Platform` — so the layering is already right,
but the boundary isn't a product yet.

This is a *goal*, not a current milestone, and it changes nothing about
the porting order: SMAS first, faithfully, then the four games. What it
does change is how to treat scope decisions inside `Source/Core/`. The
standing rule:

> When a piece of SNES hardware is out of scope **for SMAS**, that is a
> reason to defer it — never a reason to design it out. Leave the seam.

Concretely, that applies to:

- **Cartridge coprocessors.** SA-1, Super FX (GSU), DSP1/2/3/4, S-DD1,
  CX4, SPC7110, OBC1, SGB. SMAS uses none of them, so none is planned
  work. But a general-purpose libSoup wants them, and the SNES
  Development Manual Book II (`docs/book2.pdf`) already documents three
  of the big ones in full — SA-1 in §1, Super FX in §2, DSP1 in §3 —
  which is a large head start for whoever picks this up. See
  [HARDWARE_FIDELITY_PLAN.md](HARDWARE_FIDELITY_PLAN.md) §H6 for what
  that would take and what has to be true of the bus first.
- **PPU corners SMAS never reaches.** Offset-change mode, overscan,
  interlace, hi-res modes 5/6, H-pseudo-512. Same rule: deferred in the
  plan, not designed away.
- **Cartridge shapes.** The bus is LoROM-with-a-sparse-ROM today. HiROM
  and ExHiROM mappings, and larger/absent SRAM, are the kind of thing a
  second consumer would need on day one.

The practical near-term cost of honoring this is small — mostly *don't
hardcode assumptions that only hold for SMAS*, and keep the public
headers under `Source/Core/` free of `Games::` types. Two habits worth
keeping now, because retrofitting them is expensive:

1. **Register-shaped interfaces, not game-shaped ones.** A ported routine
   should reach hardware the way the original did. The recent
   `Soup::DMA` work is the model: SMAS's DMAs stopped being hand-written
   `$2118` loops and became the same six register writes the original
   makes, which is both more faithful *and* reusable by any other game.
2. **No `Games::SMAS` knowledge in `Source/Core/`.** Anything
   SMAS-specific that leaks in (asset names, SRAM layout, the shell's
   frame shape) is a thing to move up a layer.

Export macros, ABI stability, and versioning are all deferred until
there's a second consumer — designing a DLL boundary against one caller
mostly produces the wrong boundary.

### PPU strategy

Reimplement at register level (BG scroll/tilemaps, OAM, Mode 7 matrix,
HDMA-driven per-scanline effects, color math/windowing), not as a cycle-exact
emulator and not as a high-level command-stream translator like SoH's Fast3D.
These games lean hard on HDMA gradient tricks and Mode 7 — register-level
fidelity is what keeps those working without game-specific hacks, while
staying a normal, inspectable renderer that can support resolution scaling
and texture-pack overrides later.

### Asset pipeline (as built, 2026-09-17)

The extract step exists and runs inside the app: `Source/Assets/`
(`AssetManifest` = one table of every blob by SNES address; `RomImporter`
= validation + extraction from the player's own SMAS (USA) ROM at first
boot or whenever a file is missing; `AssetStore` = runtime loading through
an ordered search-path list, overlay directories first -- the mod hook,
stubbed -- and mapping of ROM-resident blobs into `Soup::Bus`'s sparse
ROM so ported code and general DMA address them at their original
locations). No pack format yet: `Assets/<Game>/<name>.bin` loose files.
The "convert to portable formats" and "pack" steps below remain future
work.

### Audio strategy

Per your call: emulate the APU as a black box by default, but design the
audio system as a **provider interface** rather than a single hardcoded
path, so it isn't a dead end:

- Every original music/SFX cue keeps its original N-SPC song/sample ID as a
  stable identifier (pulled straight from each game's `SPC700/` disassembly —
  see `SMW/SPC700/Engine.asm` in the disassembly checkout, `samples.asm`,
  `level_music.asm`, etc.).
- `Soup::Audio::ISongProvider` (`Source/Core/ISongProvider.h`) resolves a
  song ID to a PCM stream, split into `PlayMusic`/`PlaySoundEffect` per
  SMAS's own verified runtime protocol (`ROUTINE_SMAS_PlaySoundEffectsAndMusic`
  — see the `smas_apu_comm_protocol` memory note). The default provider
  (`Soup::Audio::SpcSongProvider`) wraps `Snes_Spc`, blargg's real SPC700+DSP
  core, fed the extracted original engine binary and BRR samples directly
  into emulated APU RAM (bypassing the universal SPC700 IPL boot handshake,
  which needs nothing SMAS-specific to emulate) and driven via the same
  live port-write API (`write_port`/`read_port`) real hardware's $2140-$2143
  ports use — see `Source/Core/APU.h`. This ships first and guarantees
  note-for-note original audio, echo and SFX-over-music layering included.
  In practice (as of 2026-09-17) the ports are passed through wholesale
  (`ISongProvider::EmulatesPorts`: every CPU write including the 0 idle
  byte, reads returning the engine's echo, because the real engine only
  reacts to port *changes*), the game's own mid-title-screen sample-bank
  swaps run the real byte-acknowledged upload handshake against the
  engine's resident receiver (`UploadApuData`), and the SPC is advanced in
  lockstep with the game loop -- one frame's worth of samples per
  `RunFrame`, pushed into an SDL audio stream -- rather than on the audio
  thread's own clock. Only the power-on IPL boot upload is bypassed.
  `Snes_Spc` is **vendored directly** under `ThirdParty/snes_spc/` rather
  than pulled from vcpkg's `libgme` package: that package only installs
  `gme/gme.h`, a high-level "media player" API (`gme_open_file`,
  `gme_start_track`, `gme_play`) built around loading and playing a
  complete track linearly — it has no way to feed live port writes into a
  running instance, which is what driving the APU the way real hardware's
  CPU does actually requires. The low-level classes that do support this
  (`Snes_Spc`, `Spc_Dsp`, `Spc_Cpu`, `Spc_Filter`) exist in the same
  game-music-emu source tree but aren't part of what vcpkg exposes, so
  they're copied in directly instead (see `ThirdParty/snes_spc/README.md`).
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
    /SMB1/ /SMBLL/ /SMB2U/ /SMB3/   one module per game, ported 1:1 from
                                      the matching disassembly folder
    /SMAS/          menu/wrapper shell — mirrors how SMAS/RomMap incsrc's the
                     four component games (not the SMASW variant — SMW is
                     out of scope for this port)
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
   together, matching the disassembly's own structure. This is the last
   step — SMW and the SMASW shell are out of scope for this port (see
   "Goal" above).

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

## Cross-game enhancements (future goals, gated on a faithful port)

A set of opt-in "fun" modes the user wants, all of which mix content
between the four bundled games. **None of this is started, and none of it
should start before all four games are ported faithfully** — see
"Sequencing" at the end of this section for why that gate is hard rather
than cautious.

The user has explicitly authorized exceeding real SNES limits for these
modes (see "Relaxing the hardware ceiling" below). That permission applies
to the enhancement path only; the faithful path stays byte-exact.

`docs/POST_VANILLA_ROADMAP.md` (2026-09-24) extends this section:
native-behaviour guest players, GuGFX, same- and cross-game randomizers,
Archipelago, SPC/NSF music replacement and ExGFX. Reconcile the two when
the roadmap is reviewed.

### The four modes

1. **Foreign enemies.** Any game's enemies loose in any game — an SMB3
   Boom Boom in SMB1. This is *behaviour*, not just art, which makes it
   the most expensive of the four: each game has its own RAM map, its own
   sprite-slot table layout, its own collision conventions and its own
   physics constants, and the ported behaviour routines read all of that
   directly (SMB1's do so through `SlotRead`/`SlotWrite` on raw
   addresses). Needs a per-game-pair adapter: a foreign enemy runs against
   its *own* game's slot layout and constants, and the adapter translates
   its collision queries and its output position into the host game's
   terms. Also needs the tile atlas and palette allocation below.

2. **Level shuffle within a game.** Cheaper than it looks. The port
   already resolves world/level → sublevel → object and sprite streams
   through the `kROM_LevelData_*` pointer tables in `Constants.h`
   (`Game::LoadLevelHeader`), so the shuffle is a permutation of that
   mapping. The real work is the fix-ups, not the permutation: the header
   byte carries both the sublevel and its area type
   (`(hdr & 0x60) >> 5`), so a level has to travel with its header; and
   pipe/vine destinations are patched by `$XE` sprite-list entries
   (`Game::ApplySublevelChangeEntry`), so inter-level links have to be
   rewritten to match the permutation or a pipe will drop the player into
   the wrong game's bonus room.

3. **Level shuffle across all four games.** Much harder than (2), because
   the object-stream *format* differs per game — SMB1's decoder alone is
   `CODE_03A295` with 47 `SMB1_ExtObjXX` handlers, and SMB2U/SMB3 have
   their own — as do the Map16 sets, the tilesets and the physics. Two
   approaches, and the second is both cheaper and already half-built:
   a common intermediate level representation every game's loader can
   emit and consume (large, lossy, lots of new format work), **or** run
   each level under its own game's engine and switch engines at level
   boundaries. `Games::SMAS::Cartridge` already dispatches every frame and
   the IRQ on `$7FFF00` exactly the way the shell's own NMI/IRQ pointer
   tables do — that *is* an engine switch at a game boundary. The open
   question for that route is carrying the run's state (lives, score,
   power-up, character) across a switch, since each game keeps it in its
   own RAM and its own save-buffer layout.

4. **Random player character across games.** SMB2U's Peach in SMB1 2-3.
   Same art-versus-behaviour fork as the enemies: SMB1/SMBLL already
   track `currentCharacter_` and index score digits and stripe uploads by
   it (`BufferScoreStripe((character << 4) | 0x04)`), so *cosmetic*
   substitution is close to the atlas problem alone. But SMB2U's four
   characters have genuinely different physics — Peach's float, Luigi's
   jump, Toad's dig speed — and reproducing those means SMB1's
   thirteen-state player machine (`DATA_03AF28`) gaining hooks its
   original never had. Decide which of the two is being promised before
   building it.

### Shared prerequisites

- **An OBJ tile atlas.** Every 8x8 tile index in the port is currently an
  absolute number baked into a transcribed table (in SMB1: fifteen tables
  across `SpriteGraphics.cpp`, `SpritesEnemies.cpp`, `SpritesScenery.cpp`,
  `SpritesBowser.cpp`, `PlayerGraphics.cpp`). One indirection per drawing
  routine — resolve a per-sprite-asset local index through an atlas rather
  than reading the table value straight out — gives every sprite its own
  tile namespace. Encouragingly, VRAM is *not* the constraint: SMB1's
  entire OBJ set (enemies, player poses, shells, hammers, lava, fireworks,
  power-ups) references only 159 distinct 8x8 indices against a 512-tile
  OBJ character area, and because `Soup::DMA` is software the VBlank
  bandwidth budget that would forbid uploading a sprite's tiles on spawn
  does not exist. The engine already treats OBJ graphics as swappable
  banks (SMB1's per-tileset uploads, `kTilesetCompanions`) and already
  DMAs the player's graphics every frame, so on-demand residency
  generalizes an existing model rather than fighting one.

- **OBJ palette allocation.** The tight budget, and the reason (1) and (4)
  are hard even in their cosmetic forms. Eight OBJ palettes of sixteen
  colours, total, shared between the enemies and the level's own per-world
  recolouring (a Goomba is brown overworld and blue underground), and the
  palette number is packed into the OAM property byte alongside the flip
  and priority bits — so it is a literal in the drawing code (`0x2C`,
  `0x28`, `0x21`, `0x1B`, `0x0B`, …), not a separate field. Three options:
  refcount-allocate palette slots the way tiles would be allocated (works
  until a busy screen exhausts them), remap foreign sprites onto the
  nearest host palette (always works, subtly wrong colours), or raise the
  ceiling (below).

- **Per-sprite assets in the pipeline.** `AssetManifest` already names
  blobs individually and `AssetStore` already has an ordered mod-overlay
  search path, so "one enemy's tiles and palette as an addressable asset"
  has a home. Splitting the games' packed sprite sheets into per-enemy
  assets is extraction work, not design work.

- **Somewhere to keep the seed and the choices.** These modes need
  persistent per-save state (which permutation, which character, which
  enemy substitutions) and share the SRAM budget freed by dropping SMW —
  the same budget earmarked for Archipelago state. Worth laying out once,
  for both, rather than twice.

### Relaxing the hardware ceiling

The user has decided authenticity loses to fun **in the enhancement path**.
Concretely, the limits worth relaxing are:

- **More than 8 OBJ palettes.** The direct fix for the palette squeeze.
- **More than 512 OBJ tiles.** Note this is not a CVar: the tile index is
  nine bits *in the OAM entry itself*, so widening it is a change to the
  port's OAM representation in `Soup::PPU`, not a limit check to skip.
- **The per-scanline sprite and tile limits** (32 sprites / 34 8x8 slivers),
  if foreign sprites are larger than their hosts.

Two constraints on how, both non-negotiable:

- **The faithful path stays the default and stays byte-exact.** Byte-exact
  comparison against the real cartridge in Mesen is this project's main
  verification tool (see M1/M2f). Anything that perturbs the default path
  costs us the ability to attribute a divergence to a translation bug
  rather than to our own abstraction.
- **Each relaxation is an explicit, individually labelled CVar**, not one
  "enhanced mode" switch, so a bug report can name which ceiling was up.

### Sequencing

Faithful port of all four games first, then this. The gate is hard for two
specific reasons, not out of caution:

1. Introducing the atlas indirection before the games are byte-exact would
   mean debugging our own abstraction instead of our translation, and would
   blunt the one tool that has caught every real bug so far (M2f's physics
   compare; M3c's `CODE_03C5FF`-vs-`CODE_03C5FC` sprite-list bug).
2. The atlas and palette namespaces can only be designed once the *union*
   of all four games' tile-size and palette demands is known, which means
   after all four are translated. Designing it against SMB1 alone would be
   speculation.

The one thing worth doing *while* porting is free and already house style:
keep every tile number and every palette literal in a named table rather
than inline, so the faithful path becomes the identity mapping and the
atlas is a layer on top of it instead of a rewrite of it.

## Open decisions (not yet settled)

- **Renderer backend beyond OpenGL** (D3D11/Metal, like SoH) — punt until
  cross-platform need is concrete.
- **Dynamic mod-loading mechanism** — deferred to phase 2, once enough of
  the hook surface exists to design it against real cases instead of
  speculation.
- **`libSoup` mapper-agnosticism beyond LoROM** — every game in this port's
  roadmap (SMB1/SMBLL/SMB2U/SMB3, bundled in the SMAS cart) is LoROM, so
  `Soup::Bus` (`Source/Core/Bus.h`) only implements LoROM address decoding.
  Generalizing it (a `Mapper` strategy for HiROM/SA1/SuperFX/etc., for reuse
  in an unrelated future SNES project) is deferred until a second project
  actually needs it — real requirements should drive that design, not
  speculation now.
- **Randomizer / Archipelago integration** — the motivating reason SMW is
  out of scope (see "Goal"): freed SRAM space is meant to hold randomizer
  state (item/location check tracking, etc.). No design work has started —
  no SRAM byte layout, no client/protocol plan. Revisit once the SMAS shell
  itself is far enough along to need it. The cross-game enhancement modes
  above need persistent per-save state too and share the same freed SRAM,
  so lay the byte map out once for both.
