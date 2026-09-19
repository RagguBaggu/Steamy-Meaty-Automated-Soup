# SMB2U port plan (Super Mario Bros. 2, USA)

Status: **not started.** This is the plan, written 2026-09-18 after a survey
of `SMB2U/` in the disassembly checkout (see the `disassembly-checkout-location`
memory note). SMB1 is being worked on in parallel by a separate session; see
"Working alongside the SMB1 port" below before touching any shared file.

Source of truth: `SMB2U/Routine_Macros_SMB2U.asm` (54,571 lines, vs SMB1's
38,765), `SMB2U/RAM_Map_SMB2U.asm` (835 lines), `SMB2U/Misc_Defines_SMB2U.asm`,
and `SMAS/RomMap/ROM_Map_SMAS_U.asm` for placement. In a SMAS cart SMB2U keeps
its standalone bank numbers -- banks `$11`-`$19`, `$1A` (graphics), `$1B`-`$1E`,
`$2F`, plus the music bank at `$1FC000` -- so every `CODE_11xxxx` /
`DATA_11xxxx` label in the disassembly *is* a real SMAS(USA) address and drops
straight into the sparse ROM without relocation.

As with SMB1, only the `== $00` arm of every
`if ...(!ROM_SMB2U_U|!ROM_SMB2U_E|!ROM_SMB2U_J)` applies: no standalone reset
prologue, no own SPC engine upload, no own splash/file select. USA is the
`else` of the PAL and Japanese ifdefs.

---

## 1. The two findings that shape everything

### 1.1 SMB2U's control flow is blocking, not a per-frame state machine

SMB1's main loop is a game-mode/state table, which is why
`Games::SMB1::Game::RunFrame()` can be "one main-loop iteration, then the
VBlank routine". SMB2U is not written that way. It calls
`SMB2U_WaitForVBlankRt_*` **152 times** (SMB1: 3, in one unported ending
routine). Whole screens are straight-line code with waits in the middle --
`SMB2U_ProcessTitleScreen_Main` (line 45993) runs the entire title screen,
story text crawl and character select inside one call that never returns
until the player has picked a character; the level loader at `CODE_1181A8`
likewise force-blanks, loads, waits for VBlank, loads more, and only then
enters the gameplay loop at `CODE_1182CE`.

Three ways to handle that:

| Approach | Verdict |
| --- | --- |
| Hand-restructure each blocking routine into an explicit state machine | **No.** 152 wait sites; every one becomes an invented state variable with no counterpart in the disassembly. It destroys the 1:1 property the whole port is built on and makes every future bug a "did we translate it or did we restructure it?" question. |
| C++20 coroutines | **No.** `co_await` has to propagate through every caller, so the entire `JSL` call graph becomes coroutine-typed -- including routines shared with non-blocking callers. |
| Run the game module on its own stack (fiber), `WaitForVBlank` yields to the host | **Yes.** The translated code keeps the original's shape exactly; the yield is confined to one primitive. |

**Decision: a fiber-based execution model, `Soup::Fiber`, in `Source/Core/`.**
`Games::SMB2U::Game::RunFrame()` resumes the game fiber; the fiber runs until
some translated routine calls `WaitForVBlank()`, which switches back to the
host; the host then runs `SMB2U_VBlankRoutine` (an ordinary non-blocking
function, on the host stack) and returns from `RunFrame()`. Next frame
resumes the fiber where it left off. Because it is a fiber, not a thread,
there is exactly one runnable context at a time and nothing needs locking.

Implementation: `CreateFiber`/`SwitchToFiber`/`ConvertThreadToFiber` on
Windows behind a small interface, so a `ucontext`/thread-handshake backend
can be dropped in later without touching game code. The build is
Windows-only today (CLAUDE.md, "Build"), so ship the Win32 backend first and
leave the seam.

**Known cost, flag it now:** a fiber's stack is not serializable. If the
project ever wants save states or rewind, SMB2U becomes the hard case. The
alternative -- restructuring 152 wait sites by hand -- trades a save-state
problem for a fidelity problem, which is the worse trade for this port.
Revisit only if save states become a real requirement.

Details to get right in the primitive:

- `SMB2U_WaitForVBlankRt_Global_Main` (line 16) also reloads the stripe-image
  pointer from `DATA_11C1D0` and polls the joypad *after* the wait -- all of
  that is translated code around the yield, not part of the yield.
- There are four wait variants (`_Global`, `_EndingPart1And2`,
  `_EndingPart3`, `_TitleWarpZoneAndGameOverScreen`); they differ in what
  they do around the yield, not in the yield itself.
- Loops that spin on `$13` (e.g. the layer-loader loop at `CODE_118257`) run
  with NMI disabled and are terminated by the loader routines themselves,
  not by VBlank. They need no yield -- do not "helpfully" add one.

### 1.2 The player is sprite slot 0

`RAM_Map_SMB2U.asm` lines 35-49: `Player_XPosHi = $0014`,
`NorSpr_XPosHi = $0015`, `Player_YPosHi = $001E` -- i.e. one set of parallel
arrays with stride `$0A`, index 0 = player, indices 1-9 = the nine normal
sprite slots. Position, speed, state, facing and timers all share this layout.

Consequence: **the SMB1 milestone shape does not transfer.** SMB1 could ship
"player physics, no enemies" (its M2) because its player is a separate
subsystem. In SMB2U, the player's movement, the carry/throw system and the
sprite engine read and write the same tables through the same helpers, so the
sprite slot machinery has to exist before the player does anything
interesting. The milestones below are ordered accordingly: slot management
comes first, and "playable" and "enemies" sit much closer together than they
did in SMB1.

---

## 2. Other structural differences from SMB1 (things not to assume)

- **Whole-level Map16 buffer.** `RAM_SMB2U_Level_LevelDataMap16Lo = $7E2000`
  / `...Hi = $7E9000`: the loader decodes the *entire* sublevel up front,
  then the layer routines stream tilemap from it. Nothing like SMB1's
  two-screen sliding buffer and per-column pipeline. Layer 2 Map16 lives at
  `$7F2000`, Layer 3 at `$7FC000`.
- **Horizontal and vertical levels.** `RAM_SMB2U_Level_IsHorizontalLevelFlag`
  forks the main loop into two near-duplicate paths (`CODE_118257` vs
  `CODE_11833B`) with two sets of layer loaders: horizontal
  `CODE_14ED60`/`CODE_13F000`/`CODE_158000` (layers 1/2/3), vertical
  `CODE_14E6B0`/`CODE_13F500`/`CODE_158500`. Both must be ported; 1-1 alone
  exercises both (its vase interiors are vertical).
- **Sublevels.** Levels are split into up to 6 sublevels each
  (`Levels/<world>-<level>/*_Level_Sub0N.bin` in the disassembly = contiguous
  ROM from `DATA_11D251` onward), with separate sprite-data streams, plus
  vase-interior sublevels with their own pointer tables
  (`SMB2U_VaseInteriorLevelDataPtrs`, line 40073) and checkpoint state
  (`SMB2U_StoreNewCheckpointInformation` / `...LoadCheckpointInformation`).
- **Four playable characters** with different physics
  (`SMB2U_CharacterStats`, line 4321) chosen on a per-life character-select
  screen.
- **BG Mode 1 for gameplay, BG Mode 2 for the title screen** -- see the PPU
  gap below.

---

## 3. libSoup gap: offset-per-tile

`SMB2U_InitializeMode2ScreenScrolling` (line 47317) and
`SMB2U_UpdateMode2ScreenScrollingData` (47344) set
`!BGModeAndTileSizeSetting_Mode02Enable` and build a 4x32-entry table at
`RAM_SMB2U_TitleScreen_Mode2LayerScrollingDataTable`, uploaded to VRAM
`$4800`. That is genuine **SNES Mode 2 offset-per-tile scrolling**, used to
slide the title screen's story-text columns.

`Soup::PPU` does not implement it. `PPU::BppForBG` (Source/Core/PPU.cpp:276)
returns `-1` for BG3 in modes 2/4/6 with the comment "repurposed as an
offset-per-tile table", but nothing consumes that table -- BG1/BG2 render
with plain BG1HOFS/BG1VOFS scroll in those modes.

Work item (**P0.4**, blocking M1): implement offset-per-tile in
`PPU::DecodeBGPixel`'s tilemap lookup for modes 2, 4 and 6 -- per 8-pixel
column, fetch the BG3 tilemap entries at the current H position and apply the
H and/or V offset to BG1/BG2 per the mode's rules (mode 4 packs both into one
entry, modes 2/6 use two). This is a real-hardware feature with fiddly edge
cases (the leftmost column is never offset; the offset applies to the tile
fetch, not the pixel). Verify against a Mesen trace of the SMB2U title screen
before trusting it.

Everything else SMB2U leans on is already in libSoup: HDMA (wavy screen
effect, sky gradients, the vase-interior window), windows + color math
(pause menu), the V-count raster IRQ, general DMA, the SPC ports.

---

## 4. Assets

New `AssetManifest.cpp` entries, all `Kind::RomRange` except where noted.
Addresses come from the labels named here; sizes by the usual next-label-gap
technique. Append them at the end of the table (see section 7).

| Group | Where |
| --- | --- |
| Level data | contiguous from `DATA_11D251` (1-1 sublevel 0) through the end of bank `$11`, plus the pointer tables that precede it |
| Sprite data | `DATATABLE_SMB2U_LevelSpriteData` (line 43147) |
| Uncompressed graphics | ~60 `SMB2U_UncompressedGFX_*` labels across banks `$18`, `$19`, `$1A` (`DATATABLE_SMB2U_Bank1AGraphics` at `$1A8000`), `$1B`, `$1C`, `$1D` -- FG tilesets, BG tilesets, per-world enemy sets, boss sets, title/character-select/ending/slot-machine tiles |
| Palettes | the tables inside the `SMB2U_Buffer*PaletteData` routines (title, level preview, subspace, boss flash, ice crystal, Layer 3 stars, ending parts 1-3) |
| Tilemaps / stripe images | mostly `db`-inline in the code (title border/logo, character select, level-preview border, game over, warp zone, ending) -- transcribe into C++ and byte-check, per CLAUDE.md's manifest rule, except the big ones (`DATATABLE_SMB2U_LevelPreviewTilemaps`, `DATATABLE_SMB2U_CastListOAMData`, `DATATABLE_SMB2U_VaseInteriorWindowHDMAData`) |
| Music bank | `$1FC000`, `Kind::SpcUploadStream` (`ROUTINE_RT01_SMB2U_UploadMusicBank`, line 42777) |

---

## 5. Milestones

Line numbers are the disassembly's, as a rough size signal.

### Phase 0 -- skeleton, execution model, handoff

- **P0.1 `Soup::Fiber`** (`Source/Core/Fiber.h/.cpp`): create/switch/destroy,
  Win32 backend, a smoke test. ~200 lines.
- **P0.2 `Games::SMB2U::Game` skeleton** (`Source/Games/SMB2U/Game.h/.cpp`):
  `Init()` = `CODE_11803C`'s SMAS arm (the `$7FFB00` save-buffer unpack, the
  PPU register block, `SMB2U_InitializeMode2ScreenScrolling`,
  `CheckWhichControllersArePluggedIn`); `RunFrame()` = resume fiber + run
  VBlank; `HandleIRQ()` = `SMB2U_IRQRoutine` (line 42459); the four
  `WaitForVBlank` variants; `SMB2U_PollJoypadInputs` (42532); the full
  `SMB2U_VBlankRoutine` (42123-42458: scroll registers, stripe-image uploads,
  OAM/CGRAM DMA, HDMA re-arm); `RamMap.cpp` registering the `$00xx` and
  `$02xx`-`$07xx` mirrors the way SMB1 does.
- **P0.3 Shell handoff**: `Cartridge` gains `case 6` (construct / dispatch /
  IRQ / exit-request, exactly the SMB1 shape) and a `DebugLaunchSMB2U`;
  `Boot::GameMode07_InitializeSelectedGame`'s `default:` TODO
  (Source/Games/SMAS/Boot.cpp:2613) gains the SMB2U arm uploading the
  `$1FC000` bank; `Boot::AudioSampleData` gains `smb2uMusicBank`; `main.cpp`
  loads it.
- **P0.4 Offset-per-tile in `Soup::PPU`** (section 3). Independent of the
  rest of Phase 0 -- can be done first or in parallel.
- **Verification**: headless -- game select, Start on "Super Mario Bros. 2"
  reaches `SMB2U::Game::Init()`, `$7FFF00` == 6, the boot DMAs land in VRAM,
  the fiber survives a few hundred frames of yields.

### M1 -- title screen, story crawl and character select

`SMB2U_ProcessTitleScreen` (45993, ~370 lines) plus
`SMB2U_UploadTitleScreenGraphics` (21506),
`SMB2U_UploadCharacterSelectScreenGraphics` (21562),
`SMB2U_BufferTitleScreenPaletteData` (45175),
`SMB2U_UpdateMode2ScreenScrollingData`, the stripe-image upload engine,
`SMB2U_HighlightCurrentlySelectedPlayer` (44999),
`SMB2U_BufferCharacterSelectLifeCounterText` (22208), and the title /
character-select tile and stripe data.

Deliberately first: it is the smallest complete thing that proves *both*
pieces of new infrastructure (the fiber model and offset-per-tile) on real
translated code, and it is the game's actual entry point.

**Verification**: Mesen Lua trace (the `mesen_lua_trace_workflow` memory
note) -- BG1/BG2/BG3 tilemaps, the `$4800` offset table and CGRAM byte-exact
at a few fixed frame counts.

### M2 -- a level on screen (1-1, first screen)

The level-load half of the main loop (`CODE_1181A8`-`CODE_1182C1`):
`SMB2U_LoadLayer2BGHeader` (20499), `SMB2U_HandleLevelDataHacks` (20819),
the object-stream to Map16 decoder, the horizontal layer 1/2/3 loaders
(`CODE_14ED60`/`CODE_13F000`/`CODE_158000`), `SMB2U_BufferLevelPalette`,
`SMB2U_CheckIfLevelUsesAnHDMAGradient` (47045) + `SMB2U_BufferHDMAGradient`
(47066), `SMB2U_UploadLayer3Graphics` (21739), `SMB2U_SetLevelMusic` (31962),
the level-preview screen (`SMB2U_UploadLevelPreviewLevelTilemap` 42790,
`...PaletteData` 45321) and `SMB2U_DrawHealthCounter` (29107).

Then the vertical variants (`CODE_14E6B0`/`CODE_13F500`/`CODE_158500` and
`CODE_11833B`) as M2b -- 1-1 needs them for its vase interiors.

**Verification**: the `$7E2000` Map16 buffer and the three tilemaps
byte-exact against Mesen, same method as SMB1's M1.

### M3 -- 1-1 playable

Sprite-slot infrastructure first (`SMB2U_FindFreeNormalSpriteSlot` 47452,
`SMB2U_SubOffScreen` 12013, `SMB2U_BufferSpriteListData` 43769,
`SMB2U_UpdatePlayerSpritePosition` 46514,
`SMB2U_CheckIfGeneratorShouldSpawnNewSprite` 44891), then the player: the
nine `SMB2U_PlayerStateNN_*` handlers (6400-6800), per-character stats, tile
collision, `SMB2U_DrawPlayerSprite` (42564),
`SMB2U_CheckIfPlayerIsTouchingTheScreenEdge` (8138), scrolling, pick-up and
throw, veggies, doors and vases (`SMB2U_ProcessBobOmbDoor` 40551,
`SMB2U_LoadVaseInteriorLevelData` 37465,
`SMB2U_InitializeVaseInteriorWindowHDMA` 30857,
`SMB2U_GoToReturnPointUponLeavingVaseOrSubspace` 8404), subspace, and
checkpoints.

Biggest milestone by a distance, and the one where 1.2 bites -- budget for it
accordingly.

### M4 -- enemies, bosses, the rest of the loop

Bank `$12`'s sprite handlers (lines 6342-20981, ~14.6k lines: every
`NorSprNN_*`), generator sprites, the bosses and
`SMB2U_UploadBossSpriteGraphics` (21455), the pause menu
(`SMB2U_HandleLevelPauseMenuWindowingAndColorMath` 22339 and friends), game
over, warp zones, and the slot-machine bonus game (44185-44846).

### M5 -- endings and polish

`SMB2U_ProcessEndingPart1/2/3` (8741 / 9085 / 26541), the cast list,
`SMB2U_ProcessTheEnding` (1917), `SMB2U_SaveGame` (46361), level tile
animations (22031) and the remaining palette animations.

---

## 6. Suggested file layout

Mirrors `Source/Games/SMB1/`:

```
Source/Games/SMB2U/
  Game.h / Game.cpp        init, main loop, VBlank, IRQ, joypad, WaitForVBlank
  Constants.h              Misc_Defines_SMB2U transcriptions
  RamMap.cpp               the $00xx / $02xx-$07xx mirror registry
  TitleScreen.cpp          M1
  LevelLoad.cpp            object stream -> Map16                     M2
  LevelGraphics.cpp        tilesets, palettes, HDMA gradient, Layer 3 M2
  Layers.cpp               the six layer 1/2/3 loaders (H and V)      M2
  LevelText.cpp            preview screen, health counter, stripes    M2
  Player.cpp               the nine player states + physics           M3
  Sprites.cpp              slot management, off-screen, spawn         M3
  Collision.cpp            tile probes against $7E2000                M3
  Vases.cpp                doors, vase interiors, subspace            M3
  Enemies.cpp / Bosses.cpp bank $12                                   M4
  Menus.cpp                pause, game over, warp zone, slot machine  M4
  Ending.cpp                                                          M5
Source/Core/Fiber.h / Fiber.cpp                                       P0.1
```

---

## 7. Working alongside the SMB1 port

Another session is actively editing `Source/Games/SMB1/` (Blocks.cpp,
Fireballs.cpp, LevelEnd.cpp and Player.cpp were all touched on 2026-09-18).
Everything above lives in new files except these shared touchpoints:

| File | Why | How to keep it clean |
| --- | --- | --- |
| `Source/Core/PPU.cpp/.h` | offset-per-tile (P0.4) | Self-contained change inside `DecodeBGPixel`/`BppForBG`; SMB1 M3/M4 is sprite and block logic, so a collision is unlikely -- but commit it alone. |
| `Source/Assets/AssetManifest.cpp` | SMB2U blobs | Append a new SMB2U section at the end of the table; never reorder existing entries. |
| `Source/Games/SMAS/Cartridge.h/.cpp` | `case 6` dispatch | Small and additive; the SMB1 session has no reason to touch it now. |
| `Source/Games/SMAS/Boot.cpp` | GameMode07 music-bank arm | One `case` in the existing `switch` at line 2605. |
| `CMakeLists.txt`, `Source/Platform/main.cpp` | new sources, debug panel | Additive; expect to re-merge if the SMB1 session adds files at the same time. |

Do the P0.3 / P0.4 shared-file edits as their own small commits, early, before
the SMB2U tree grows -- not bundled into a large SMB2U feature commit.

---

## 8. Open questions

1. **Character select in a SMAS cart.** `ProcessTitleScreen` is called on both
   arms of the standalone/SMAS ifdef, so SMB2U appears to show its own title
   and character select even when launched from the shell -- worth confirming
   against the real ROM early (a Mesen trace after picking SMB2U in game
   select), because it decides whether M1 is on the critical path or a detour.
2. **Level-data region bounds.** The `incbin`s are contiguous from
   `DATA_11D251`, but the exact end (and whether sprite data is interleaved)
   needs reading off the bank `$11` macro before writing manifest entries.
3. **Fiber stack size.** The original's stack is a few hundred bytes of 65816
   stack; the translated C++ call depth is what actually matters. Start at
   1 MB and measure.
4. **PAL / Japanese ifdefs.** USA-only for now, same as SMB1, but SMB2U has
   noticeably more of them (timers, text) -- if region support is ever wanted,
   decide before the translation calcifies.
