# SMAS PC Port

Native C++ port of Super Mario All-Stars, hand-translated from the
`Yoshifanatic1/SMW-SMAS-SMASW-Disassembly` disassembly, following the Ship of
Harkinian model. Full design rationale, layering, and open decisions:
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

**Scope: SMAS only, not SMW/SMASW.** Despite the disassembly's name and
some of ARCHITECTURE.md's framing, this port does not include Super Mario
World or the combined SMASW shell. Skipping SMW frees up the SRAM space
its save data would otherwise occupy (SMAS's cart has room budgeted for
it — see `SRAM_Map_SMAS.asm` in the disassembly) for a longer-term goal:
randomizer support, specifically Archipelago multiworld integration, which
needs its own in-cart state (received/sent item checks, etc.).

**Future goals, all gated on a faithful port first.** Beyond the
randomizer: opt-in cross-game modes — foreign enemies loose in other
games, level shuffle within a game and across all four, and a random
player character across games (SMB2U's Peach in SMB1 2-3). The user has
authorized exceeding real SNES limits (extra OBJ palettes, more than 512
OBJ tiles, the per-scanline caps) for those modes, **but only in the
enhancement path** — the faithful path stays the default and stays
byte-exact, because the Mesen comparison is this project's main
verification tool. Do not start any of it before all four games are
ported faithfully; see "Cross-game enhancements" in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the prerequisites (an OBJ
tile atlas, OBJ palette allocation, per-enemy assets) and why the gate is
hard. The one thing to keep doing meanwhile: every tile number and
palette literal goes in a named table, never inline, so the faithful path
is the atlas's identity mapping.

**This repo is the port only.** The disassembly it's ported from lives in a
separate local checkout (not a submodule, not committed here — it's the
porting reference, this project doesn't redistribute it). When porting a
routine, go read it from that checkout; there's no path/link between the two
repos, so don't expect `../SMW/...`-style relative references to resolve
here.

## Repo layout

- `Source/Core/` — `libSoup`: SNES hardware abstraction. PPU (register-level,
  BG modes 0-6 + Mode 7, OBJ, HDMA, windows, full color math, INIDISP
  brightness), the LoROM memory bus (with a SPARSE ROM: extracted blobs
  mapped back at their original addresses, see `Source/Assets/`), input
  (`$4218`/`$4219` byte order fixed 2026-09-17 to match hardware: high
  byte = B Y Sel St U D L R, low byte = A X L R), general DMA
  (`Soup::DMA`: `$43n0-$43n6` + `$420B`, both directions, modes 0-7,
  sharing HDMA's channel registers), HDMA, a V-count raster IRQ
  (`Soup::IRQ`), and the CPU<->APU comm ports are implemented; see
  `Source/Core/PPU.h`'s class comment for exact PPU scope. Audio is real
  as of 2026-09-17: `SpcSongProvider` runs the actual extracted SMAS
  sound engine on the vendored `Snes_Spc` core, with the four `$2140-2143`
  ports passed straight through (every write, 0 included, and reads return
  the engine's own echo -- the engine only reacts to port *changes*), the
  mid-title-screen sample-bank swaps done via the real byte-acknowledged
  upload handshake (`ISongProvider::UploadApuData`), and audio rendered in
  lockstep with the game (one frame's worth of samples per `RunFrame`).
  `SilentSongProvider` remains the fallback when no engine image is
  present — see "Audio strategy" in `docs/ARCHITECTURE.md`.
- `Source/Games/` — one module per game, ported 1:1 from the matching
  disassembly folder. `Games::SMAS::SaveData` (SRAM save-file splitting)
  and `Games::SMAS::Boot` (the real SMAS-shell boot sequence and main
  loop, hand-translated from `ROUTINE_SMAS_InitAndMainLoop`) exist.
  `Boot`'s register-level/state-flushing pieces (input polling, PPU
  register flush, OAM reset/compress, the per-game-mode dispatch shape),
  `InitializeCurrentGamemode` (per-mode PPU settings, the VRAM graphics/
  tilemap DMA sequence, the palette-mirror copy -- see
  `Tools/ExtractTitleScreenAssets`), the real per-frame NMI-equivalent
  flush (`UploadDataDuringVBlank`: palette-mirror-to-CGRAM,
  tilemap-buffer-to-VRAM, and OAM-to-hardware DMA; `PlaySoundEffectsAndMusic`:
  the 4 pending-sound WRAM mirrors to `$2140-2143`), and
  `GameMode00_SplashAndTitleScreen` (the full splash/title/idle-chatter
  state machine, ~18 distinct routines once the disassembly's own
  routine-sharing is accounted for) are genuinely translated -- the
  title screen is visually confirmed complete against the real ROM
  (logo, splash coin, palette-flicker light effects, and the "(c)1993
  Nintendo" line all working; see the `smas_gamemode00_title_screen`
  memory note, including a real core-`libSoup` OBSEL fix and an OAM
  sprite-indexing bug found via the user's own emulator debugger).
  `VerifySaveDataIsValid`'s save-repair mechanism, `GameMode01`-`06`
  (game-select screen, file-select world/level editing, the erase-file
  menu, including a shared per-frame "stripe upload" VRAM-write queue,
  `QueueStripeUpload`/`ProcessStripeUploads`, that GameMode02-05 depend on),
  `GameMode00`'s per-character idle-chatter animations (Luigi, Toad, Birdo,
  Pidgit, Mario, Bowser, Peach), and four of GameMode02's own rendering
  leaves (`UpdateFileSelectCursorPosition`, `UpdateStartingAreaDisplay{World,Level}`,
  `UpdateControllerTypeDisplay` -- each reduces to 1-2 `QueueStripeUpload`
  calls) are all now genuinely translated -- `GameMode00` has no remaining
  logic stubs. `InitializeFileSelectMenuWindowBuffer`/
  `DisplayFileSelectWindow` (the file-select window's border/text/digit
  tile-buffer content, 4 per-game variants) and
  `UpdateEraseFileMenuDisplay`/`UpdateEraseFileMenuCursor` (the erase-menu
  popup's slide animation) landed in the same 2026-09-17 pass, so
  `GameMode00`-`06` has no named stubs left at all; `GameMode07`-`09`
  (actually loading a selected game) is the subgame handoff below.
  See `Source/Games/SMAS/Boot.h` and the
  `smas_finish_game_select_plan`/`smas_boot_call_graph` memory notes for
  exactly what's real vs. pending.
  **Subgame handoff (Phase 0 of the SMB1 port, 2026-09-17):**
  `GameMode07`/`08` are translated for real (music-bank upload through
  the SPC handshake, SRAM commit, WRAM wipes, `$7FFF00` =
  `CurrentGameX2`, the `$7FFB00` save-buffer copy); `GameMode09` is a
  deliberate placeholder that fades the title back into itself until
  attract demos are ported; `Boot::ResetToTitleScreen` is
  `SMAS_ResetToSMASTitleScreen`. `Games::SMAS::Cartridge` owns the shell
  plus the subgame modules and dispatches every frame (and the IRQ) on
  `$7FFF00` exactly like the shell's NMI/IRQ pointer tables; a return
  to the shell constructs a fresh `Boot` (its members are the WRAM the
  original zeroes; SRAM in the Bus survives) and calls
  `ResetToTitleScreen`. `Games::SMB1::Game` (`Source/Games/SMB1/`) is
  the SMB1 skeleton: `SMASSMB1Reset`, the main loop's frame bookkeeping
  (joypad, RNG, its own APU port writer `CODE_048163`, timers, OAM
  reset/compress), the complete `SMB1_VBlankRoutine` (stripe images,
  tilemap queues, OAM/palette/graphics DMAs as register-level DMA,
  mirror flush, IRQ arming) and `SMB1_IRQRoutine`. Verified headlessly:
  game select -> Start launches SMB1 and its six boot DMAs land
  byte-exact in VRAM.
  **SMB1 M1 "a level on screen" (2026-09-18):** `GameModes.cpp` (the
  title/level state machines, the shared 15-sub-state level loader
  `CODE_038C25`, the brightness fade, the RAM-page wipes over a
  register-once address map in `RamMap.cpp`), `LevelLoad.cpp` (the
  column pipeline `CODE_03A295`: object-stream decoder, all 47
  `SMB1_ExtObjXX` handlers, the SMAS alternate objects `CODE_048E15`,
  the Map16 -> tile converter into the `$1A02` stripes), `LevelGraphics.cpp`
  (tileset uploads, the level-preview screen image, palette build,
  back-area/fixed colour, sky-gradient HDMA, tile-behaviour map, level
  music), `LevelText.cpp` (status-bar/preview/game-over text and digit
  stripes, the SMB1 title logo) and `Layer2.cpp` (the `CODE_058000`
  Layer 2 background interpreter, its Map16 expansion and the BG2
  column producer) are translated. The SMB1 title screen, the "WORLD
  1-1 x5" preview screen and 1-1's first screen (gradient sky, hill,
  Layer 3 clouds, ground, status bar) are verified byte-exact against
  the real ROM in Mesen (Map16 buffer, BG1/BG2/BG3 tilemaps, pipeline
  state; see the `smas_smb1_m1_level_on_screen` memory note).
  The "Games::SMB1" debug panel has a jump-to-level and a free-scroll
  step.
  **SMB1 M2a "the level engine's spine" (2026-09-18):** `Player.cpp`
  has `CODE_03AD74` (the per-frame level engine), the whole 13-state
  player machine (`DATA_03AF28`: level entry, vines, pipes, the
  flagpole grab, the level-end walk, death/restart, enter-level,
  normal, grow/shrink/dead, the star-power palette cycle), all four
  physics handlers (`DATA_03B39D`) with `CODE_03B4AD`'s jump impulse
  and speed/acceleration limits, the horizontal and vertical movement
  primitives (`CODE_03C0C2`/`CODE_03C193`), `CODE_03AE4E` scrolling and
  the `CODE_03AE2C` trigger that feeds the column pipeline, the shared
  screen-position/offscreen bookkeeping, hitboxes, the level timer, the
  score adder and hurt/kill. Headlessly verified: the player accelerates,
  clamps at the right top speed, jumps and falls under the right
  gravity.
  **SMB1 M2c/M2d "1-1 is playable" (2026-09-18):** `Collision.cpp` has
  `SMB1_HandlePlayerLevelCollision` in full (the tile probes against the
  `$0500` Map16 buffer, ground/ceiling/wall responses, coins, pipes and
  the warp zones, springboards, the flagpole, the castle axe, and the
  single-block stripe writer that pushes a changed tile into VRAM), and
  `PlayerGraphics.cpp` has `CODE_03F710` with the pose picker, the
  grow/shrink animation, the eight-tile OAM write and the per-frame
  256-byte graphics upload. Between them the player now stands, runs,
  jumps, lands and **scrolls the level** -- `$0755`, the only input to
  the scroll decision, is written by the player-drawing routine and
  nothing else. Verified headlessly; see the plan file and the
  `smas_smb1_m2_level_engine` memory note.
  **SMB1 M2b (2026-09-18):** `Fireballs.cpp` has `CODE_03B680` and
  `SMB1_ProcessPlayerFireballs` (throwing, flight, the one bounce per
  tile `CODE_03E946` allows, the explosion and both drawing routines),
  `CODE_03B780`/`CODE_03B793` plus `SMB1_DrawPlayerBreathBubbleSprite`
  (the underwater breath bubbles), and two primitives M3's sprite engine
  will share because the fireball is their first caller: `CODE_03EA6F`
  (the hitbox screen-wrap clamp) and `CODE_03EAB9`/`SMB1_CheckForContact`
  (the two-axis overlap test). `LevelEnd.cpp` has `CODE_03B8F5` (the flag
  sliding down the pole and the score it awards),
  `SMB1_DrawFlagSpriteTile`, `CODE_05CBE5` (the walk into the castle)
  with `CODE_05CC6C`'s palette fade, and `CODE_048596`. `ProbeLevelTile`
  now takes a slot (the fireball probes with $0B/$0C), and the parallel
  sprite-table bases plus `AddWithCarry`/`SubWithBorrow` moved into
  `Constants.h` so every translation unit shares one copy.
  **SMB1 M2e "the remaining leaves" (2026-09-18):** `Blocks.cpp` (new)
  has `CODE_03BE7D` and everything under it -- bumping a block, the
  `DATA_03BF64` reward dispatch (coin, power-up or vine), breaking a
  brick into four pieces, the coin sitting on top of a block, both
  bounce-sprite branches (`CODE_03C027`) and the revert that puts the
  tile back (`CODE_03C08C`), their drawing (`CODE_03F358`/`CODE_03F3AC`),
  the nine coin/hammer slots (`CODE_03BCC1`) with the spinning coin and
  the "200 points" popup (`CODE_05DB49`), and
  `SMB1_SpawnCastleTilesWithPriority`. `CODE_03B03E`'s debug free
  movement lives in `Player.cpp`, `CODE_05D7A1`'s skid dust in
  `PlayerGraphics.cpp`, and `SMB1_DrawLevelPreviewSprites` is finished
  in `LevelGraphics.cpp` (`CODE_03F922` reads the preview sprite tables
  for real; only `CODE_03EF1E`, the sprite draw engine, is still M3).
  Verified headlessly against real level data and staged bumps; the
  castle stripe is byte-exact. **M2 now has no stubs of its own** --
  only M2f, the Mesen physics compare, is left. Everything still
  deliberately stubbed in this area belongs to M3's sprite engine
  (`CODE_03C3B0`, `CODE_03EF1E`, `CODE_03DCD5`, the hammer sprite,
  whirlpools, bullet shooters, the vine). No enemies yet.
  **SMB1 M3a "the sprite engine's spine" (2026-09-18):** `Sprites.cpp`
  has `CODE_03C3B0` and everything under it -- the castle-maze
  loop-back check, the sprite-list parser (screen entries, sublevel
  redirects, the `$37-$3E` multi-spawns), both dispatch tables as
  switches, the shared per-frame chain and `CODE_03CF08`, which every
  Koopa, Buzzy Beetle, Goomba and Spiny shares. `SpriteCollision.cpp`
  has the five collision passes (`CODE_03E9CC`,
  `SMB1_HandleNormalSpriteLevelCollision`, `CODE_03E0C4`,
  `CODE_03DE55`, `CODE_03DC03`), `SMB1_KillSprite`, `CODE_03DCD5` and
  the score popups. `SpriteGraphics.cpp` has the draw engine
  (`CODE_03EF3C`-`CODE_03F2F6`). 1-1's first Goomba spawns, walks,
  waddles and stays on the ground, verified through the new
  `Smb1PlayerProbe --sprites` dump; the M2f physics trace is unchanged.
  **SMB1 M3b "the enemies" (2026-09-18):** `SpritesEnemies.cpp` has the
  per-enemy halves of both dispatch tables -- the Hammer Bro and the
  hammer it throws, the Blooper, the Bullet Bill, both swimming
  Cheep-Cheeps, the Podoboo, the Piranha Plant, all three Parakoopas,
  Lakitu (with its Spiny throw and respawn) and the flying-Cheep
  generator. Verified by sweeping levels with `Smb1PlayerProbe
  --world/--level`: 2-2 spawns a drifting Blooper, 4-1 a Lakitu **and**
  the Spiny it throws. **M3b is complete as of 2026-09-18**: the five
  bank-$05 drawing leaves are in too -- `CODE_05EA89` (the Podoboo's
  tile), `CODE_05D614`/`CODE_05D69D`/`CODE_05D73C` (the lava column it
  rises out of and the splash it makes coming down -- *not* stereo
  panning, as the survey first guessed), `SMB1_DrawHammerSprite`,
  `CODE_05CB42` (the Bullet Bill and its launcher) and the SMAS
  shell-spin overlay `CODE_05E8CA`/`CODE_05EA10`/`CODE_05E9AB` (which
  also carries Peach and Toad's vertical bob) -- plus `CODE_03CEC7`,
  the Hammer Bro's own answer to hitting a block. Bank $05's shift is
  per-region: the shell and hammer tables are in the -$51 region, the
  Bullet Bill's and the Podoboo's sit at their labels. The probe grew
  `--oam <slot>`, `--run`/`--frames` and `--poke ADDR:VAL@T` (with
  `Game::DebugPokeRam`) to check all of this; see
  `Tools/Smb1PlayerProbe/README.md`. `CODE_05CB42`'s launcher arm and
  the flying Bullet Bill are reachable only once M3c ports
  `SMB1_ProcessBulletShooters` and the generator, so both were verified
  by staging. The scenery sprites are M3c.
  **SMB1 M3c "the scenery sprites" (2026-09-18):** `SpritesScenery.cpp`
  has the firebars (`CODE_03D1E1` and its own per-tile contact test),
  all seven girder platforms and both lifts (`DATA_03CDD4`, the pulley
  pair included, with the rope columns it writes into VRAM every frame)
  plus the services they needed — `CODE_03E1E7`/`CODE_03E21E`/
  `CODE_03E25F` (the "player is standing on this" pass), the platform
  hitbox entries and `CODE_03EC5E`/`CODE_03F5B2`/`CODE_05CDEB` — then the
  power-up, the vine, the goal object with the timer-into-score countdown
  and the fireworks, the springboard, the warp zone, the whirlpools, the
  bullet shooters with their muzzle smoke, Peach and Toad, and three of
  the four generator spawn halves. `SpritesBowser.cpp` has Bowser's init
  and main, the bridge destruction and his fire. **A real bug came out of
  this:** the sprite-list parser advanced three bytes where the ROM
  advances two on three of its four exits (`CODE_03C5FF`, not
  `CODE_03C5FC`), so every level's list desynced after its first entry —
  M3a/M3b only ever checked a level's first enemy, which is why it hid.
  A sweep of all 32 levels went from 19 with any sprite population to 30.
  Still open in M3c, all in bank $05: `SMB1_BowserGFXRt` (load-bearing —
  `CODE_05CCB1` inside it is what launches Bowser's fireball), the bridge
  segments' drawing (inside the unported bank-$05 OAM shuffle) and
  `SMB1_CheckIfBowserTouchedLava` (whose only exit is the unported
  palette-animation engine). Bowser is unreachable from the probe, so his
  behaviour is translated but unverified until M3h.
  **SMB1 M3d "the leaves the loop still stubs" (2026-09-18):**
  `SpritesEffects.cpp` (new) has the score popup (`CODE_038B3D`, its
  `DATA_038B19` tiles and `DATA_038B31` values, the 1UP's extra life)
  and the puff of smoke a stomp or a kicked shell leaves
  (`SMB1_InitializeContactSprite` plus `SMB1_ProcessContactSprites`'s
  three animation stages). `CODE_03FA6E` (the preview's firework burst),
  `SMB1_DrawLakituAboveSpinyInLevelPreview` and `CODE_0488BF` (the
  underwater Layer 2 wobble, which writes its HDMA table over the
  Layer 3 tilemap queue at `$7F2000` -- the VBlank already knew not to
  reset that on a water level) went into `LevelGraphics.cpp`,
  `CODE_05EE8B` (the top score) into `GameModes.cpp`, and `CODE_03EF1E`
  was split out of `SMB1_GenericSpriteGraphicsRt` as `DrawSpriteFromID`
  so the preview enters the draw engine where the ROM does -- **the
  level preview's enemies now actually appear**. `$0EEC` became 16-bit
  (`CODE_0488BF` reads it with `REP #$30`). Verified headlessly: staged
  score popups and puffs match the ROM's tables frame for frame, the
  wave table matches an independent model of `CODE_0488BF` on every
  frame, and the M2f trace is unchanged. The probe's `--ram` now takes
  24-bit addresses (read off the bus) and works in `--entry` mode.
  M3c's three bank-$05 leaves are still open, and are M3h/M4's, not
  M3d's.
  **SMB1 M3e "cutscene and game over" (2026-09-18):** `Cutscene.cpp`
  (new) has `SMB1_GameMode02_Cutscene` and both of `CODE_0388D0`'s
  state tables -- the Toad cutscene (the bag's graphics, the walk
  right, Toad breaking out, his speech, the timer into the score, the
  hand-off to the next world) and the Peach one (the mushroom if the
  player is small, Peach's own seven-state run, the ending palette and
  "THANK YOU MARIO!" text, and all three variants of the close-up
  image) -- plus their bank-$04 halves: the world-8 walk's canned
  controller script `CODE_04DBDA`, the ten $800-byte ending graphics
  chunks, `CODE_04D860`/`CODE_04D8C3`, `CODE_04FD43`/`CODE_04FD74`/
  `CODE_048600` (the Layer 3 slide, "PUSH START", and Start closing the
  window) and `CODE_04871F`, the circular window's HDMA generator, with
  `CODE_05DE63` setting it up. `SMB1_GameMode03_GameOverScreen` and
  `DATA_03A0B0` are there too: the one-player menu, its blinking
  cursor, the $20-frame confirm with its RAM reset, and the two-player
  screen. Five new manifest entries carry the data
  (`SMB1_EndingCutsceneTables`, `SMB1_PeachCloseupTables`,
  `SMB1_PeachAndToadGfxPointers`, `SMB1_CutsceneWindowHDMATable` and
  the shared `SMAS_CircleHDMAData` at $0096FF). **Watch the second
  build conditional here:** the USA build takes the *`if`* arm of
  `(!ROM_SMAS_U|!ROM_SMAS_J1)` -- the opposite sense from the
  `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)` rule above -- which is what
  makes the game-over RAM wipe `LDY #$11` and drops Peach state $0F.
  Verified headlessly: the window table matches an independent model of
  `CODE_04871F` on every frame of its ramp, the close-up's OAM matches
  one of `CODE_04DED5` on all nine frames, and the M2f player trace is
  byte-identical.
  **SMB1 M3f "pause and save" (2026-09-18):** `Pause.cpp` (new) has
  `CODE_038555` (the main loop's own pause check, called where the ROM
  calls it -- before everything else, which is why the first paused
  frame already shows one step of the iris), `CODE_05DE82` and the four
  states under `CODE_05DE9D` (the window irising open over the $7FF000
  HDMA table the ending's circular window also uses, the CONTINUE/SAVE/
  END menu, the hold, and the close that puts the screen back), the
  graphics swap at VRAM $7C00 (`CODE_05DE25`/`CODE_05DE44`, new manifest
  entry `SMAS_PauseMenuGFX` at $38B000), `SMB1_DrawPauseMenuLetters`,
  the ending's own copy of the menu (`CODE_04862A`/`CODE_048640`, moved
  out of `Cutscene.cpp`) with `CODE_05EBAB`'s restart-in-hard-mode, and
  `SMB1_SaveGame_Main` -- the nine save bytes plus their two's-complement
  checksum, the "the file only ever moves forward" comparison, and
  `CODE_009041`'s top score. `SMB1_LoadSaveFileData_Main` is **not**
  ported: its only caller is the standalone-SMB1 file-select screen the
  SMAS build does not have. Verified headlessly against independent
  Python models of `CODE_05E104` (all 512 window bytes, every frame),
  `SMB1_DrawPauseMenuLetters` (5964 OAM bytes) and `SMB1_SaveGame_Main`
  (20 staged cases, every file summing to zero); the M2f and `--entry`
  traces are byte-identical A/B. The probe grew `--script`, `--pad2` and
  a 24-bit `--poke`.
  **SMB1 M3 complete (2026-09-18):** M3c's last bank-$05 leaves are in --
  `SMB1_BowserGFXRt` (which is what reaches `CODE_05CCB1`, so Bowser's
  fireball is live), `CODE_05CFE8`'s woozy stars,
  `SMB1_DrawCrumblingBridgeSegment`, `CODE_03E4EE`'s last redraw, and
  `SMB1_CheckIfBowserTouchedLava` with `SMB1_HandlePaletteAnimations`
  (the coin/question-block cycles, the bonus room, the cave gradient and
  8-4's thunder) since that is the lava check's only exit. Plus
  `SMB1_NorSpr035_PeachAndToad_InitializationRt`, `CODE_04DCBB` and the
  bag half of `SMB1_DrawToadAndRelatedSprites`. **M3g (2-player and hard
  mode) needed no new code** -- the character swap on death, the second
  player's save slot and the `$7FFB00` hard-mode flags were already in
  from M2/M3e/M3f, and an audit of all 37 hard-mode sites in the
  disassembly found a counterpart for every one the SMAS build reaches
  (`SMB1_InitializeRAMOnStartup` is dead here, like
  `SMB1_LoadSaveFileData_Main`). **M3h** turned `SUPPRESS_SPRITES` off in
  `smb1_player_probe.lua` and gave both probes six sprite column groups
  for slots 0-5; the 29 player columns stay byte-identical to the M2f
  trace, so it is a strict superset -- the Mesen half is the user's to
  run. Verified headlessly against independent models: Bowser's tiles,
  properties, geometry and animation pick over 210 staged frames (0
  mismatches) and a falling bridge segment over 22 (0).
  **`CODE_04EE26` landed 2026-09-19, so SMB1 has nothing left outside
  M4:** `CutsceneToad.cpp` has the seven per-world scenes Toad puts on
  once he breaks out of the bag (it is *not* "the castle interior",
  which is what the survey guessed) plus the chassis they share --
  `CODE_04FBA4`'s init, `CODE_04FA7B`'s four-state bag, `CODE_04F9FC`'s
  three-tile Toad, and the `CODE_04F9D5` tail. `CODE_04F6A4` is dead
  code and is deliberately not translated. Verified by a new
  `Smb1PlayerProbe --toad` mode against
  `Tools/Smb1PlayerProbe/toad_model.py`, an independent second
  transcription: 400 frames x 561 bytes byte-identical across all seven
  scenes, both player sizes and all 13 world indices -- which found one
  real bug (world 2's landing branch falls through into
  `CODE_04EF4C`'s `DEC $0B9F`).
  **SMB1 M4 "fidelity" (2026-09-19) finishes the faithful SMB1 port.**
  `SMB1_LevelTileAnimations` ($05E685) went into `LevelGraphics.cpp`
  (the ?-block/coin/water tiles and the Layer 3 water surface sharing
  one general-upload slot on an eight-frame cycle) and
  `SMB1_BufferAnimatedWaterSurfaceTiles` into `LevelText.cpp`; the
  attract demos are real, with `CODE_038883`'s canned controller script
  in `GameModes.cpp` and the actual `SMAS_GameMode09_LoadGameDemo` in
  `Boot.cpp` replacing the old placeholder. Demos 1-3 are
  SMBLL/SMB2U/SMB3, so `Cartridge` bounces those back to the title the
  same way game select does. The retail-glitch toggle CVar is
  deliberately **not** here -- it needs the `Source/UI/` CVar layer,
  which is its own milestone. Verified headlessly: an independent model
  of the tile animations over 299 frames (0 mismatches), the two small
  routines decoded instruction-for-instruction from the cartridge's own
  bytes, and a new `Smb1PlayerProbe --demo` in which the shell idles
  into a demo by itself and all 21 script entries match the ROM's
  tables. Two pre-existing `GameMode08` bugs turned up on the way and
  are fixed: the low-WRAM wipe was `$0200-$1DFF` where the original's
  length means `$0200-$1FFF`, and `SRAM $701FF8/$701FF9` (SMB1's
  hard-mode/world carry-over from `CODE_05EBAB`) were never zeroed.
  SMB1 is at **release candidate 2** as of 2026-09-24 (RC1 2026-09-20)
  -- see "Status" below.
  **SMBLL (`Source/Games/SMBLL/`, plan in `docs/SMBLL_PORT_PLAN.md`,
  second revision 2026-09-21): M0 done and audited; M1 code-complete
  2026-09-22; Mesen gate run 2026-09-23 -- Map16 and every visible
  tilemap word IDENTICAL on the title, preview and first screen, only
  `CODE_0FED86`'s palette-cycle colours (M3 Unit 7) left.** M0 is the boot path, main loop, VBlank and IRQ, with
  `Cartridge` dispatching `$7FFF00 == 4`; it was re-read line by line
  against the disassembly on 2026-09-21 and one real bug came out --
  `PollJoypadInputs` had copied SMB1's two-player loop, where SMBLL polls
  one controller into one pad's two halves. M1 has added `GameModes.cpp`
  (the mode dispatcher, the whole title-screen state machine, the level
  loader's **sixteen** sub-state dispatch -- one more than SMB1's, with a
  new routine at `$07` that shifts the rest), `RamMap.cpp` (SMBLL's
  address map; without it `ClearRAMPages` cleared the bus and left every
  member stale, the same shape as SMB1's §R7.5), and the title screen's
  own surfaces: status-bar text, the WORLD stripe, the score/coin/timer
  digits, the logo, the level palette and the screen setup.
  `LevelLoad.cpp` landed the same day: `CODE_0DA054`'s eight-step column
  pipeline, `CODE_0DA165`'s scenery/decoration/ground framework,
  `CODE_0DA316`'s object decoder, all **55** `DATA_0DA513`
  extended-object handlers (SMB1's table has 47, and the extra eight are
  not at its end -- the handler-table bases become $18/$28/$36, so
  copying SMB1's switch would mis-dispatch every object from the blocks
  on), all **64** `DATA_0E88EE` alternate objects, `CODE_0D8EF0`'s
  Map16-to-stripe conversion and `CODE_0E87FF`'s water surface, plus
  `CODE_0EC34C`/`CODE_0EC3BD` (the sublevel pick and the level header,
  which go in `GameModes.cpp` where SMB1 keeps its counterparts) and the
  two loader sub-states that drive it. Four manifest entries carry the
  data (`SMBLL_Map16Tables`, `SMBLL_ColumnFrameworkTables`,
  `SMBLL_AlternateObjectTable`, `SMBLL_LevelData`). The title screen's
  background is decoded into the Map16 buffer and verified object by
  object against the cartridge's own stream at `$0ECC84`; SMB1's three
  traces are byte-identical against a stashed baseline build.
  `Layer2.cpp` followed the same day -- the aligner matches all
  57 object handlers one-to-one with SMB1's and classes **56 identical**,
  so the file was produced by transforming SMB1's (handler names from the
  aligner's pairing, data labels from one `--refs` pass, inner comment
  labels from a positional pairing of the bodies) and editing the seven
  deltas: a 19-screen cell map where SMB1's is 13, the `$0F35` area save
  with area $23 redirected to $47, `CODE_0E8F35`'s per-area byte, world
  2's forced Layer 3 cloud mode, eight screens not six in `CODE_0F9033`,
  the 6x6 hill block wrapping rows through `CODE_0F8A66`, `CODE_0E9970`'s
  effective screen byte through `$0ED0`, and the emitter's `$16C0` wrap
  mask. **The transform's own bug is the lesson**: it renamed the
  inline-table constants to SMBLL's labels while leaving SMB1's addresses
  as their values, so the interpreter read its run tables out of bank $05
  -- caught because the probe's new `LAYER2 cells=` line read 56 where it
  should read 483. `Smb1PlayerProbe --smbll --frames N` checksums CGRAM plus
  five VRAM windows, and the frame each one changes on identifies which
  loader sub-state wrote it; check the *boot* windows at `--frames 3`,
  before the title screen draws over them. `--map16` adds the `$0500`
  metatile buffer, the pipeline's state and the Layer 2 chain's two
  out-of-VRAM buffers.
  **M1 finished on 2026-09-22** with `LevelGraphics.cpp` (the tileset
  uploads and their seven-arm companion dispatch -- `DATA_0FF0A2` is a
  *pointer* table where SMB1's is a byte table, and its index `$08` has
  no SMB1 counterpart at all; the sky gradient, which is SMB1's own
  routine duplicated because SMBLL `JSL`s into it; `ExpandTileBehaviorMap`,
  `SetLevelMusic`, `UpdateUnderwaterWaveTable`, `UpdateTopScore`; and the
  whole level-preview screen), `LevelText.cpp` (the Layer 3 cloud columns
  pulled forward out of M4, the water surface, and the game-over screen's
  image), and the last three routines with no SMB1 counterpart
  (`CODE_0FFB9A`, `CODE_0FF368`, `CODE_0FF760`).
  **Five real bugs came out of it**, four of them found by trying to
  verify rather than by anything failing: the graphics-upload mirrors
  were registered at SMB1's label *names* ($0E1B/$0E1D/$0E20) instead of
  both games' addresses ($0285-$028B); `kSRAM_InitialSelectedWorld`/
  `Level` were $701FF2/$701FF3, which is `RunningDemoFlag`, so every
  game started as 1-1; `$075C` had two C++ members with only one
  registered; `GameMode01_Level` was stubbed although all four of its
  targets were translated, so the entire level state machine was dead;
  and `ResetAfterFadeOut` being stubbed left `$0BA5` set, which silently
  disabled every player-graphics upload. **A 32-level sweep passed 32/32
  while three of those were live** -- see the vacuous-sweep note in
  `Tools/Smb1PlayerProbe/README.md`. Verification now has four
  independent ROM-side models: the Layer 3 chain (1064 BG3 words), the
  per-level tileset upload sequence (32 levels, five of seven companion
  arms), `stripe_check.py` (any screen built out of stripes) and the
  staged checks for the top score, the level music and the attract demo.
  **M2 Unit 1 (2026-09-23): `Player.cpp`**, the level engine and the
  player -- produced from SMB1's (after the nine SMB1 divergences it
  exposed were fixed there, the last being SMB1's star-palette cycle
  below the level) with SMBLL's deltas edited in: Luigi's
  own jump gravity (`DATA_0DB20A`/`DATA_0DB211`) and his undoubled
  turn-around (`$0EC2`), the wind hooks (`CODE_0FF2A8`/`CODE_0FF24F`,
  stubbed until the wind unit), a pit turning the wind off instead of
  resetting the power-up, a restart that always comes back small, a swap
  of only the seven `$075A`/`$0761` bytes, `CODE_0DB0B0`'s 9-4 roll-over
  into world A with hard mode, a flat `$10` hidden-1up test, fixed
  coin/score digit offsets, the coin-heaven platform redraw in the fade,
  and a debug arm that returns a carry. Verified headlessly on 1-1 for
  both brothers (walk cap, jump bands, fall, death, restart). Collision,
  pose/OAM, fireballs, the flagpole, blocks and the wind are the rest of
  M2 and are stubbed, so the player walks through the floor for now.
  **`kSRAM_EnableSMASDebugModeFlag` was `$701FF7`** (empty in the SRAM
  map) where the listing reads `$700007` -- the same shape as M1's
  `$701FF2` bug.
  **M2 Unit 2 (2026-09-23): `Collision.cpp`**, read from SMBLL's own
  listing with SMB1's file only as the skeleton, because the routines
  match one for one but the tile map does not: nearly every tile literal
  moves (coins `$EA/$EB`, flagpole `$2D/$2E`, axe `$FE`, springboard
  `$6E/$6F`, six climbable tiles `$5C-$61`, both threshold tables, the
  pipe seam `$17/$16`). Behavioural deltas: the flagpole does not turn
  the player, and awards the Lost Levels' 1-up (both coin digits equal
  to the timer's last digit -> score index 5); the springboard sets the
  falling gravity too; a warp-zone pipe indexes `DATA_0D8D98` with
  `$06D6` directly and, from worlds 1-8, sets `NoWorld9Flag`. Verified
  headlessly by walking 1-1 (floor, the first pipe's wall push, landing
  on it) and by staged tiles: a coin (count, erase, the stripe at VRAM
  `$0318`), the flagpole grab with and without the 1-up, a pipe entry
  and a springboard. The same reading found **four SMB1 divergences**,
  fixed in SMB1's `Collision.cpp` too: the floor path's wall push is a
  `JMP` that ends the routine (the port went on into the side probes),
  the push spares an X speed of exactly `$80`, the stripe goes at
  `$1701 + (uint8)(lo + 1)`, and the probe, push, vine snap and stripe
  writer all leave scratch bytes the port never wrote.
  **M2 Unit 3 (2026-09-23): `PlayerGraphics.cpp`** -- the pose picker,
  the grow/shrink animation, the per-frame draw `CODE_0DF700` (whose
  `CODE_0DFB6E` writes `$0755`, so **the level now scrolls by itself**),
  the pipe OAM copy and the skid dust. Every routine but one classes
  identical to SMB1's; `CODE_0DF700`'s swimming-tile patch adds two exits
  (a climbing or dead player keeps the normal tiles). The row writer,
  pair writer and upload setup were already in `LevelGraphics.cpp` from
  the preview screen. Verified headlessly: 1-1 scrolls from `$50` and
  holds the player at `$70`, the walk/jump/skid poses cycle, and
  rendered frames show small Mario jumping and Luigi (picked on the
  title menu) skidding in green with his dust. SMB1 got two more fixes
  from reading it: the swim stroke animates on the **jump** button
  (`ASL / BCS` tests bit 7; the port tested bit 6), and the row loop's
  `$01`.
  **M2 Unit 4 (2026-09-23): `Fireballs.cpp`** -- throwing, flight,
  bouncing, the explosion, the fireball-vs-enemy pass (its kill is M3's),
  the hitbox clamp and overlap test M3 will share, and the breath
  bubbles. Identical to SMB1's except SMBLL's pass-through tiles and one
  `STX $E4`. Verified headlessly: a throw from 1-1 bounces along the
  floor and dies off screen, one thrown at the first pipe explodes over
  six frames (rendered), and 3-2's water area blows, raises and parks all
  three bubbles. Auditing SMB1's copy against its listing found the
  breath-bubble start falls through into the rise step (ROM bytes
  `8D 9E 07 A4 07` in both games), so a water level's first bubble rises
  on its first frame; fixed in both, with the scratch bytes these
  routines leave. **Note for the Mesen gate:** underwater falling (walking
  off a ledge without a stroke keeps the entry gravity `$28`) is SMB1's
  code unchanged but was never covered by SMB1's physics compare.
  **M2 Unit 5 (2026-09-23): `Blocks.cpp`** -- bumping, the bounce sprite,
  bricks shattering, coins out of blocks and the "200" popup, and the
  castle tiles after the flagpole. SMB1's mechanics with SMBLL's tile map
  and item table: 21 bumpable tiles folding onto 15 rewards, one of them
  power-up type 4, the poison mushroom. Verified headlessly on 1-1: the
  bump/settle/revert cycle (the middle ?-block, `$E9`, gives a type-4
  power-up), a coin block's coin and popup, and a staged brick shattered
  by big Mario (rendered). Auditing SMB1's copy found the popup's
  right-pair edge check shrinking the *left* pair's OAM entries (ROM
  bytes `99 00 0C 99 04 0C`), a retail quirk the port had corrected;
  fixed in both. `UpdateYPosition` now records the `$00/$01/$02/$07`
  scratch its callers stage, in both games. **Mesen check:** that 1-1's
  middle ?-block really holds a poison mushroom.
  **M2 Unit 6 (2026-09-23): `LevelEnd.cpp`** -- the flag sliding down the
  pole and its award, the flag and floating score, the walk into the
  castle with the doorway pose, and the palette fade. SMBLL pays score
  index 5 (the flagpole 1-up) as an extra life and the 1-up sound, drops
  SMB1's `+$10` on the flag's X, gives up drawing far off the left edge,
  and has a sixth "1UP" score-tile pair. Verified by staging the flagpole
  sprite (M3 spawns it): the award, the walk to `$B9 + $6E`, the `$34`
  doorway pause with its poses, and the 1-up paying a life; the flag
  renders. SMB1's copy audited clean bar scratch bytes, now written.
  **M2 Unit 7 (2026-09-23): `Wind.cpp`**, SMBLL-only and read from the
  listing alone: level objects `$34`/`$35` (`CODE_0FF32A`/`CODE_0FF34D`)
  turn it on and off, `CODE_0FF2A8` blows twelve leaves through the
  `$0900` OAM page, and `CODE_0FF24F` pushes the player a pixel right
  every other or every fourth frame on overworld levels. A sweep of
  worlds 1-8 with Right held found it in 7-3; traced and rendered there.
  **M2 is code-complete as of 2026-09-23, and its gate passed the same
  day**: the Mesen physics compare is IDENTICAL over 300 frames for both
  Mario and Luigi. The user also confirmed on the cartridge that 1-1's
  middle ?-block is a poison mushroom.
  **M3 Unit 1 (2026-09-23): `Sprites.cpp`**, the sprite engine's spine
  -- from SMB1's, whose own audit found only unwritten scratch bytes.
  SMBLL's deltas: twelve maze checkpoints with a per-checkpoint room
  count (`DATA_0DC298`) instead of SMB1's world-7 special case; only a
  power-up may spawn into slots 5+ (SMB1: 8+); `CODE_0DDB63` on a Bowser
  spawn; a sublevel-change entry that always applies in world 9 and
  counts its world nine higher in hard mode; Peach standing higher in
  world D too; and ID `$04` as the red Piranha Plant (the Piranha's init,
  `CODE_0DAB1F` as its main) where SMB1 has a stationary Koopa. The
  per-enemy handlers and the chain's services are stubs tagged with the
  M3 unit that replaces them. Verified by staging: 1-1's first two
  entries and its screen entry decode as the cartridge's list at
  `$0EC6B2` says, all three maze outcomes, and the world rule in five
  cases; the SMB1 traces are byte-identical.
  **M3 Unit 2 (2026-09-23): `SpriteCollision.cpp`** -- the hitbox and
  offscreen pass, the sprite against the level, sprite against sprite,
  player contact (stomp, kick, hurt, the power-up), the kill, the
  fireball kill and the cull. SMB1's file was audited first and **eight
  SMB1 divergences** came out (540aac8): a bumped Goomba's kill is a JSR
  that carries on into the bounce, `CODE_03E789` tests the A that
  `CODE_03E07E` returns rather than the ID, the Piranha kill adds `$19`,
  Bowser's defeat never spawns the puff, the second-Bowser search skips
  slot 0, the ledge table and the touched-bit tables are indexed by the
  raw status/slot (reading past their ends), and sprite-vs-sprite had the
  overlap test's operands swapped. SMBLL's deltas: ID `$04` in every
  exemption list (its kill moves it up `$18`), tile `$2C` with no erase,
  the poison mushroom hurting, star power blocking damage, stomp bounces
  of `$FA`/`$F8`, and a kill sound check on `CODE_0DDFC3`'s return.
  Verified by staging on 1-1: the red Koopa turning at its brick row's
  edge, a Goomba walking into the player, a stomp (status, chain, wake
  timer, score, `$FA`), and a kicked shell killing a Goomba (score 4,
  Stomp1). Power-up collection waits on Unit 5's `PowerupMain`. The M2
  trace now clears the sprite slots each frame like the Lua, and its
  player columns are unchanged. M2's `HurtOrKillPlayer` was missing the
  death arm's TurnOffWind (31ceb5b).
  **M3 Unit 3 (2026-09-23): `SpriteGraphics.cpp`** -- the draw engine
  (`CODE_0DEE40`/`CODE_0DEE6F` and everything under them), the Podoboo,
  the Bullet Bill, the shell-spin overlay and Peach/Toad's bob. SMB1's
  file was audited first: three latent divergences (the ID `$15`
  Peach/Toad world test inverted, the Podoboo's tile cycle returning
  where the ROM falls through, the Bullet Bill tile index wrapped where
  the ROM over-reads), none reachable in retail. SMBLL's deltas: the red
  Piranha's own tiles and palette, always drawn upside down with its
  palette fix on the top row; either Piranha hiding when dead; the green
  one's palette from `$0F24` (its OAM property -- the M1 comment calling
  it a pacing byte was wrong); the scenery palette from `$0F30`, set per
  world by the engine itself; Peach in worlds 8 and D; the bob keyed on
  `$0EC4`; and the Hammer Bro's and Lakitu's redrawn frames. All tables
  byte-checked by script. Verified by rendering: staged Goomba, Koopa
  and a hanging red Piranha on 1-1, and **the level preview's enemies
  now appear**.
  **M3 Unit 5 (2026-09-23): `SpritesScenery.cpp`** -- firebars, the
  girder platforms and lifts (the pulley pair with its rope stripes),
  the coin-heaven cloud, Peach/Toad, the warp zone, whirlpools, the
  springboard, the vine, the power-up, bullet shooters and their smoke,
  the goal object (timer into score, castle flag, fireworks) and the
  generators' spawn halves. SMB1's file was audited first (two agents,
  one per half) and **eight SMB1 divergences** came out (43560b0),
  including the pulley's rope snap acting on the wrong half so it never
  fell, its rope stripes a tile row off, and the vine probing the wrong
  Map16 cell (swapped `ProbeLevelTile` arguments -- found by hand, the
  audit had passed it). SMBLL's file was produced by a scripted relabel
  of SMB1's through the aligner (routine labels, inner labels matched by
  mnemonic, tables re-checked at SMBLL's addresses) plus the deltas: the
  poison mushroom (power-up type 4: its own tiles, walks, one palette,
  and collecting it hurts), the vine's `$2F` whole-column fill, the
  fireworks rule (timer digit == coin digit: 3 if odd, 6 if even), a
  fixed `$0B` score run, a platform letting go of a player on Y page 0,
  the firebar's burn writing its own facing, the pulley's partner check
  and unconditional fall, and no `$06D6` bump from the warp zone.
  Verified by staging on 1-1: mushroom (grow), poison (death), star
  (bounces), a firebar turning and a horizontal platform ramping, and a
  render of both. The M2 trace and SMB1's eight are byte-identical.
  **Every SMB1 audit is recorded in `docs/SMB1_AUDIT_LOG.md`** --
  divergences with their asm evidence, scratch gaps, what was left alone
  and what was found faithful, plus the recurring shapes to check first.
  Append to it with each new unit's SMB1 audit.
  **M3 Unit 4 (2026-09-23): `SpritesEnemies.cpp`** -- every enemy's
  init and main: the Hammer Bro and its hammer, the Blooper, the Bullet
  Bill, both swimming Cheep-Cheeps, the Podoboo and its lava, both
  Piranha Plants, the three Parakoopas, Lakitu and its Spiny, and the
  flying Cheep-Cheep. SMB1's file was audited first and **seven SMB1
  divergences** came out: the Spiny's lost X speed (0 in SMB1, where
  `CODE_03C726` ends `LDA #$00`), Lakitu's reset hitbox (3, not the
  respawn path's 8), the hammer timer's decrement on a failed spawn, the
  Blooper's carry into `ADC #$10`, and two over-read tables. SMBLL's
  deltas: ID `$04`'s own rise-and-sink (`CODE_0DAB1F`); the green
  Piranha's `$0F25` distance and every-frame move when `$0F24` is `$2C`;
  a Spiny thrown at X speed **2** (SMBLL's `CODE_0DC5E1` uses `STZ`, so A
  keeps the facing's 2); no first-hammer delay from world 7; a Lakitu
  back after three tries, lower in hard mode and late worlds; the
  bouncing Parakoopa at `$F4`; Cheep-Cheeps bobbing at `$40`; the
  hammer's `$AA`/`$6A` palettes; the Podoboo's flame hidden on water
  levels; and the hammer ignoring an off-screen player. Verified by
  staging each ID into 1-1 (hop and throw, squeeze and sink, swim, jump,
  fly, swing, chase and throw, fly, and the red Piranha's full cycle)
  and by 1-1's own Parakoopa bouncing; the M2 trace is unchanged.
  **Staging trap**: the sprite-list parser writes the next entry's X
  into an empty slot the frame before a generator spawn fills it, so a
  staged position has to be poked on the spawn frame itself.
  **M3 Unit 6 (2026-09-23): `SpritesBowser.cpp`, `SpritesEffects.cpp`
  and the start of SMBLL's `Cutscene.cpp`** -- Bowser (init, main, jumps,
  fire and its generator, his drawing, the woozy stars, the crumbling
  bridge's sprites, the lava check and splash), the score popup and the
  contact puff, and the Peach-and-Toad sprite's two draws (Peach in the
  last castle, Toad's rustling bag). SMB1's files were audited first; the
  behaviour half came back clean and the drawing half found **one SMB1
  divergence** (9dae565): the lava splash's last step reads indices 40-47
  of its 40-byte tables and the ROM reads on into the next table, where
  the port wrapped back to step 0. SMBLL's deltas: its init removes every
  other Bowser in slots 0-4 first; a defeated Bowser off the bottom wipes
  the room only when `$0EC4` is set or `$0201` is 2; the final battle
  music keys on `$0EC4`, not world 8; and his draw erases him once he is
  more than `$40` pixels off the left edge. The main loop's `CODE_0FE26D`
  is now the lava check, which ends in the palette engine (`CODE_0FED86`,
  still Unit 7's stub). Verified by staging: Bowser spawned through the
  generator path on 1-1 (partner slot, HP, pacing, the fire handshake and
  flight, rendered), the second-Bowser removal, the off-left erase on
  both sides of `$FFBF`/`$FFC0`, all four arms of the defeated-Bowser
  gate, the lava splash in 1-4 (including step 5's over-read), and the
  score popup and puff (rendered, the 400 points landing). The bridge
  destruction itself (`CODE_0DD3BA`) is translated but unreachable until
  M4's cutscene state machine calls it; Toad's per-world scenes
  (`CODE_00D626`) are M4's. SMB1's eight traces and the SMBLL physics
  compare against the cartridge are unchanged.
  **M3 Unit 7 (2026-09-23): the palette engine and M3's gate.**
  `HandlePaletteAnimations` (`CODE_0FED86`, in `LevelGraphics.cpp`) --
  SMB1's audited routine (no divergences; 6accd35 adds 8-4's thunder
  scratch) with SMBLL's deltas: a `$0200` gate on the whole engine, and
  the per-area animation picked by `$0F26` (bonus room, cave, thunder)
  through a `JMP ($00E4)` table where SMB1 tests area numbers. The coin-
  heaven platform was already in (Units 1 and 5). **The Mesen gates:** M2's
  physics compare came back IDENTICAL for both brothers, and M1's compare
  now reports 0 sections differing -- the title's CGRAM is identical, and
  the preview/level differences are verified to be only palette-cycle
  phase (each console group is exactly one table step; the console's
  level-entry stalls shift `$0E74`). M3's own gate has two halves:
  `smbll_sweep.py` (new) passes 52/52 levels -- every list pointer
  matches the ROM tables and the parser never lands between entries --
  and the sprite-aware Mesen trace (`smbll_player_probe.lua`, now live by
  default, against `--smbll --trace --live-sprites`) **came back IDENTICAL
  on hardware the same day** -- 300 frames x 65 columns, including Mario
  jumping into 1-1's Parakoopa and dying at t=148 on both sides. **M3 is
  complete**; only its castle-and-Bowser play session is outstanding.
  **M4 (worlds 9/A-D, the ending, pause and save) started 2026-09-23**, in
  six units listed in the plan. Unit 1: `LevelTileAnimations`
  (`CODE_0FF000`, SMB1's minus its `$0B76` gate), and the shell's demo 1
  now plays SMBLL end to end (all 16 script entries match the ROM).
  Unit 2: `Pause.cpp` -- the pause menu (with SMBLL's two-row QUIT
  layout) and `SMBLL_SaveGame`; SMB1's copy audited clean. New manifest
  entry `SMBLL_PauseWindowHDMATable`, so the ROM needs re-importing once.
  Unit 3: the game-over screen (`GameMode03`, SMB1's one-player path);
  SMB1's audit found its two-player score wipe indexing past two arrays.
  Unit 4: the end-of-castle cutscene and the ending (`GameMode02`, the
  Toad and Peach paths, the close-up, SMBLL's world-9/A advance); SMB1's
  audit found the cutscene's scroll step skipping the screen-edge clamp,
  fixed in both games. Three more manifest entries (bank `$00` tables).
  Unit 5: Toad's per-world scenes (`CutsceneToad.cpp`, SMB1's code
  relocated byte for byte); SMB1's audit found world 6's fall clamp
  reading a `$02` the port's VBlank never wrote -- fixed in both games.
  **SMBLL is code-complete as of 2026-09-24**: no named stubs remain.
  **M4's gate passed on hardware the same day**, run through a Mesen
  bridge (`smas_bridge.lua`: a fixed-verb command file the port session
  writes -- pad, wait, savestates, dumps, screenshots, the ending probe)
  and a new `Smb1PlayerProbe --smbll --replay`, which restores the
  console's low-WRAM snapshot at the axe and replays its pads and APU-port
  reads pass by pass: 6-4's Toad cutscene and 8-4's whole ending (Peach,
  the heart close-up, PUSH START, the ending menu's SAVE moving the file
  to world 9) replay IDENTICAL, and all eight saves the cartridge made --
  the ending, pause SAVE/END, both game-over saves, a fresh file, and a
  save from 1-1 that correctly kept a world-9 file -- match a model of
  `SMBLL_SaveGame_Main` from the listing. Two tooling lessons: Mesen's
  debug peek of `$2140-$2143` always reads 0 (hook the CPU's reads), and
  SMBLL's close-up is picked by SMB1's heart-eyes flag at SRAM `$70000F`,
  outside the save slot. **SMBLL is a release candidate**, not complete,
  by the same rule as SMB1.
  **All four games keep their RAM in bus WRAM (the WRAM migration,
  2026-09-24, `docs/WRAM_MIGRATION_PLAN.md`).** SMB1 and SMBLL used to hold
  ~350 C++ members each, hand-registered to their addresses in `RamMap.cpp`,
  with every other byte on the bus -- two homes per byte, which caused
  real bugs. Now every RAM variable is a *view* onto its real address
  (`uint8_t& x_ = wram_[0x005D];`, `Le16`, `Le24`, `WramArray<N>` from
  `Source/Games/Common/WramView.h`), so **each game's `Game.h` is its RAM
  map**. `wram_` (from `Soup::Bus::Wram()`, taken once in the constructor)
  is the only path to the storage. `ReadRam`/`WriteRam`/`WipeWRAM`/
  `DebugPeekRam` are plain bus operations. `RamMap()` is only the debug
  panel's name table, generated by `Tools/SmbllAlign/wram_names.py`.
  Call sites were unchanged (`playerXSpeed_ += 2` still reads that way).
  Two traps the compiler can't see: a `Le16`/`Le24` passed to a printf
  vararg, and `sizeof`/`memcpy` on a view. A view's copy constructor is
  deleted, so write `uint16_t saved = view_;`, not `auto`. Port state
  that is not a RAM byte stays an ordinary member, under
  `// --- port state, not WRAM ---`. Adding a view: declare it after
  `wram_`, then rerun `wram_names.py`. `Tools/SmbllAlign/wram_check.py`
  checks every view against the pre-migration registry and the listing's
  RAM map. `Tools/Smb1PlayerProbe/wram_gate.py` is the 154-run
  whole-state A/B (`--state-digest`) that gated every step byte-identical;
  it doubles as a regression gate for any SMB1/SMBLL change. SMB2U and
  SMB3 were born this way, with `R8`/`W8` over generated address constants.
  The shell (`Games::SMAS::Boot`) still uses members; that is deliberate
  for now.
  **SMB2U (`Source/Games/SMB2U/`, plan in `docs/SMB2U_PORT_PLAN.md`):
  Phase 0 and M1 done 2026-09-24.** SMB2U runs on a `Soup::Fiber` (its screens
  are blocking code; the four WaitForVBlank loops are the only yields),
  keeps all game RAM in Bus WRAM at real addresses (no RamMap), and takes
  every address from `Tools/Smb2uIndex/labels.json` -- the listing's
  `CODE_xxxxxx` names are SMASW (USA) addresses and whole regions of banks
  $00/$11/$12 sit elsewhere in SMAS (USA). asar evaluates left to right
  with textual defines. Launching SMB2 from game select runs the title
  screen, the story crawl and character select (whose curtain is
  `Soup::PPU`'s new offset-per-tile) up to the level preview; the SMAS
  attract demo for SMB2 is SMB2U's own title and returns to the shell.
  **M2 Unit 1 (2026-09-24): `LevelLoad.cpp`**, the level data decoder --
  the buffer clear, every sublevel's terrain, the current sublevel's
  load-time objects and the loader's level-data hacks (~600 routines,
  translated at register level). Verified without Mesen:
  `Tools/Smb2uIndex/cpu65816.py` runs the cartridge's own decoder from the
  port's RAM, and `decode_sweep.py` finds all 128 KB of WRAM identical on
  every level and sublevel (115 cases, x3 state variants). Three new
  manifest entries, so **re-import the ROM once**. **M2 Unit 2 (same
  day): `LevelGraphics.cpp`**, the loader's graphics half -- the
  foreground/background/boss/Layer 3 uploads, the Layer 2 header flags,
  the Layer 3 background, the level palette and the colour math -- checked
  the same way with a VRAM model added to the oracle (115 cases x3, WRAM
  and VRAM identical; only VRAM bytes DMAed out of the stack page are
  skipped). SMB2U's graphics are now mapped as whole banks; **re-import
  again**. **M2 Unit 3 (same day)**: `Layer2Decode.cpp` (the Layer 2
  background decoder, register level; 20/20 levels identical) and
  `LayerStreamers.cpp` (the loader's column-streaming loop -- the three
  layer streamers, the stripe uploads, now also live in the VBlank, and
  the player's entrance placement; 115 cases x 5 entrance/state variants
  identical in WRAM and VRAM). **M2 Units 5 and 4 (same day)**: the
  vertical row streamers (`CODE_11833B`; 115 x 7 variants identical) and
  `LevelEntry.cpp` -- the preview's hold and fade, the loader in its own
  order, the HDMA sky gradient, the fade-in and both main loops (their
  per-frame work stubbed for M3) -- plus the VBlank's animated-tile and
  player DMA (`CODE_138B2A`, whose open-bus read at `$43FE` returns its own
  operand). **Launching SMB2 now reaches 1-1** (the door in the sky); the
  whole entry is checked against the cartridge's code by `decode_sweep.py
  --entry`. Two new manifest entries: **re-import the ROM**.
  **SMB3 (`Source/Games/SMB3/`, plan in `docs/SMB3_PORT_PLAN.md`): P0.0-P0.4
  done 2026-09-24** -- the placement index (`Tools/Smb3Index`; take every
  address from its `labels.json`, the names are SMASW (USA)'s), the libSoup
  work (a re-armable V-IRQ whose handler can wait for HBlank on a fiber,
  per-scanline INIDISP/BGMODE/TM/TS, the WRAM port, the math unit, the H/V
  latch), and the skeleton on SMB2U's model: a fiber, all RAM in Bus WRAM
  through the generated `Defs.h`, the init, the three waits, the whole
  VBlank and IRQ routines (checked register write for register write
  against the cartridge's code on the 65816 oracle) and the decompressor.
  **M1 (the title screen) is code-complete the same day**: the curtain, the
  scripted Mario/Luigi scene with its sprite engine, the logo drop and
  palette fade, and the 1P/2P/Battle menu, every routine checked against
  the cartridge's own code (`Tools/Smb3Probe --oracle-title`, 233 samples
  identical); SMAS's SMB3 attract demo now plays it. It found a shell bug:
  `SMAS_LoadSaveFileData` copies `$120` save bytes, not `$20` (a 16-bit
  `CPX.b $0E`). The manifest maps SMB3's code and graphics banks whole --
  **re-import the ROM**. **M2 (world 1's map) is code-complete the same
  day**: `Overworld.cpp` (the new-game init, the overworld music bank, the
  `$7FFB00` unpack, the layout with its cleared-level pass, the column
  loader, the borders, the graphics, the frame loop and the tile
  animations), `StatusBar.cpp` and `LevelGraphics.cpp` (every palette arm).
  `Smb3Probe --oracle-map` checks every routine and **the whole map load
  for all eight worlds** against the cartridge's code (148 samples
  identical). Picking a game now stops on the map: the map engine
  (`CODE_2380AB`, the player and the map sprites) is M6's, so Mario is not
  drawn yet. **M3 (a level on screen) is code-complete the same day**:
  the level loader for every tileset (`LevelLoader.h`/`LevelLoad*.cpp`),
  the Layer 2 backgrounds (`BGTilemap.cpp`) and the level entry
  (`LevelEntry.cpp`, with `LevelSetup.cpp`'s iris, level pick and Layer 3
  setups), translated **at register level** (`RegisterMachine.h`, one
  member per listing routine) by six parallel agents, and each checked on
  every level against the cartridge's code: `Smb3Probe --oracle-levels`
  (211/211, the whole loader), `--oracle-bg` (201/201), `--oracle-setup`
  (805/805), `--oracle-levels --load-phase` (211/211, the whole load up to
  the iris) and `--oracle-loop` (844/844). 1-1 and a vertical level are on
  screen, entered through the iris; the player (M4) and sprites (M5) are
  the loop's stubs, and a level is entered by staging the map engine's
  exit or with `--force-level`. The map and a level alternate through
  `Game::MainFlow`, a trampoline, not nested calls. **A libSoup fix came
  out of it**: a 32x64 BG map's second screen is `+$400` words, not
  `+$800` (`PPU::TilemapEntryAt`; SMB3's Layer 3 is 32x64). The other games
  are byte-identical A/B. **M4 (the player) is code-complete 2026-09-25**:
  `LevelEngine` (`LevelEngine.h`, `LevelEngineBank*.cpp`, 147 register-level
  routines: `CODE_23BFA7` and everything it reaches, the player's drawing,
  and the pipe exit's sublevel swaps in `LevelEngineExit.cpp`), plus the
  loop's `$0414` exit and the return to the map in `LevelEntry.cpp` (the game
  over is M6's stub). Five routines end `PLA / PLA / RTS`, discarding their
  caller's return: `RegisterMachine::DiscardCallerReturn()`, with
  `if (Unwound()) return;` at each call site. Checked against the
  cartridge's own player on **314,260 frames, all identical**: the frames
  come from the cartridge (`Tools/Smb3Probe/player_trajectory.py`, with
  scripts, every power-up, random drops, held inputs and the Kuribo's shoe,
  and `player_targets.py`, which finds every enterable pipe and throw block
  with the cartridge's own tile reader), and `Smb3Probe --oracle-replay`
  runs the port on each. Coverage is 140 of 147 routines; the seven never
  reached (climbing and the Toad house chest need M5's sprites) were read
  against the listing by hand. **M4's gate passed on the cartridge the
  same day**: `Smb3Probe --trace --fc C0` against `smb3_player_probe.lua`
  in Mesen, 300 frames x 28 columns IDENTICAL (`trace_compare.py`). Set
  `--fc` to the Mesen log's t = 0 frame counter plus one: its phase feeds
  the acceleration, and the port's main code sees the previous frame's
  count because its VBlank increments after the main code.
  **M5 (world 1's sprites) is code-complete 2026-09-25**: the sprite engine
  joins `LevelEngine` (`LevelEngineSprites*.cpp`, 617 routines by eight
  agents: the loop's six sprite calls, the four per-ID dispatch tables, and
  world 1's ~40 sprite IDs plus the items; any other ID stops with
  `Untranslated` naming it). 32,079 of 32,346 cartridge frames identical
  with the sprites live (`player_trajectory.py --sprites 1`; the rest are
  one out-of-unit ID) plus ~13,000 staged states. **Its gate passed on the
  cartridge the same day**: `Smb3Probe --trace --sprite-cols --seed-from
  <log>` vs `smb3_player_probe.lua` with sprites live, 300 frames x 94
  columns IDENTICAL -- the Lua's SEED line carries the frame counter and
  RNG, which the sprites read. `RunLevelEngine` stops on an unknown
  address (`CODE_27DCA1` is at `$27DC9E`; calling the name silently skipped
  a whole sprite pass).
  **M6 (the map as a game) is code-complete 2026-09-25**: 368 more
  `LevelEngine` routines (`LevelEngineMap20/23/29a/29b.cpp`, the map engine
  `CODE_2380AB` with its sprites, whistle, canoe, airship, darkness and the
  item inventory; `LevelEngineMinigames.cpp`, `LevelEngineSpadeIntro.cpp`,
  `LevelEngineGameOver.cpp`, and `LevelEngineThrone.cpp`, the king and
  Peach's letter), Game's blocking flows around them (the minigames, the
  game over, `CODE_208FC2`'s throne room into the next world, the in-level
  pause) and `SMB3_SaveGame_Main`. A register-level routine now waits
  (`RegisterMachine::WaitForVBlank`, yielding the fiber) and calls into
  Game (`HostCall`: the save, and the reset to the shell). Checked on
  52,000 random-controller map states over all eight worlds and 64,454
  staged ones, all identical; the harness now compares SRAM and carries the
  write-only VMAIN (`vmain.txt`). **A unit's own `$4200` write must reach
  `Game::nmiEnabled_`** (`Game::TraceIo` does it): `CODE_29E29D` turns the
  NMI on itself, and the throne room's wait spun forever without it. The
  map's 2-player duel is Battle Mode code, moved to M9. M5's cartridge trace
  is still IDENTICAL; its staging and `--check` walk world 1's map for real
  now, since a poked map exit meets the live map engine.
  **Play-testing world 1 the same day found six more, all fixed and checked
  against the cartridge** (`docs/SMB3_PORT_PLAN.md`, "M6 play-testing
  fixes"): the "MARIO START!" loading screen now lasts as long as the
  level-music upload (`ISongProvider::LastUploadSeconds`); the spade rooms'
  loader arms were still `Untranslated`; the goal sphere, the Bullet Bill,
  the Rocky Wrench, the big cannonball and the Pile Driver had no per-frame
  routine -- `RunLevelEngine` turns that into a silently shortened sprite
  pass, which is what froze the airship's block bumps and kept its
  auto-scroll on in the boss room; and `Soup::IRQ`'s fiber mode now resumes
  a handler at the boundary before row VTIME (a Mesen screenshot: SMB3
  blanks rows 192-193), fixing a background row above the status bar.
  **M7 (every remaining sprite) is code-complete 2026-09-25**: 600 more
  `LevelEngine` members in `LevelEngineM7a`-`h.cpp` (eight parallel agents),
  scoped from **every entry of the three per-ID sprite tables** with the
  listing's `%SetDuplicateOrNullPointer` aliases resolved -- not from a hand
  list of IDs, which is how M5 missed the spawned sprites. Five deliberate
  `Untranslated` stops remain, each a retail crash no level reaches. About
  250,000 states identical per unit; on the merged tree every one of the 211
  levels played through (camera carried end to end) reaches no stub, a sweep
  checked to catch the Fire Snake on the pre-M7 build, and `sprite_dev` is
  32,346/32,346 identical with no skips.
  **M8 (the ending) and M9 (Battle Mode) are in (2026-09-26), so SMB3 is at
  release candidate 1**, and the port is **version 0.8** (`project(SMASPort
  VERSION 0.8.0)`, in the window title). M8: Peach's room, the eight-world
  roll call and the return to the SMAS title (`Ending.cpp`), the cartridge's
  whole ending matched frame by frame. M9: Battle Mode from the title and
  the 2-player map's duel (`BattleMode.cpp`, `LevelEngineM9a`-`d.cpp`,
  `LevelEngineM9Duel1`/`2.cpp`, `LevelLoadBattle.cpp`), end-to-end runs of
  the cartridge's own Battle Mode and duels identical frame by frame. A new
  manifest entry (`SMB3_GFX_Bank3DBlank`) means **re-import the ROM once**.
  The only stubs left are two the cartridge cannot reach.
- `Source/Editor/` — the level and overworld editor, `SMASEditor`
  (`docs/EDITOR_PLAN.md`, E1 in progress since 2026-09-30). It shares the
  port's `Assets/` and links `smas_platform`: `Platform/Host.h` (the
  SDL/GL/ImGui window, the picture texture, audio out) and
  `Platform/Machine.h` (libSoup's pieces, `LoadGameAssets`,
  `PowerOnCartridge`). `SMASEditor --self-test` plays 1-1 of each game in
  the editor's own play path, with the test toggles (character, power-up,
  star, invincibility -- `Games/Common/PlayerCheats.h`, shared with the
  Dev Tools' cheat). The level canvas (`Editor/Canvas.h`) reads SMB1/SMBLL
  levels out of BG1's VRAM tilemap as the game's own pipeline builds them;
  `--canvas-dump DIR` writes them as .bmp; SMB3's are read from its decoded
  layout through the tileset's Map16 table. The self-test's "every level
  starts where it says" found The Lost Levels' foreign start always playing
  1-1 (fixed 2026-09-30 in `SMBLL/Foreign.cpp`), and SMB3's airship starts
  playing the throne room (`ForeignStart::mapSprite`, set by `ParsePlaySpec`;
  randomizer detours still pass 0). `SMASEditor --shot SPEC FILE` writes
  what a test start plays. **E2 (the map editor) started 2026-10-01**: the "maps" tab draws each SMB3 world map whole
  (`Editor::BuildMapCanvas`) with its panels, start and map sprites marked;
  `--self-test --maps-only` checks them. The plan's "E2: what a map is made
  of" has every per-world table the map engine reads. Step 2 is the map
  format (`Packs::Map`, pack format 2) and `Packs::Smb3VanillaMap`; step 3
  lays a map into a world slot's tables through a ROM view
  (`Soup::Bus::SetRomPatches`, `Packs/MapOverlay.h`), with any number of
  maps joined by links and a campaign order, each with its own clears and
  start, and its progress saved per file (`Packs/MapProgress.h`).
  `Smb3Probe --map-ab` is the overlay A/B; `--map-links` walks twelve maps.
  Step 4: a map's style is a preset (its palette and tile animation, given
  to the slot by the overlay) plus `Games::Smb3MapFeature` toggles, which
  answer the map code's `world == N` tests (`Game::MapStyle`,
  `LevelEngine::StyleZ`); `--map-styles` sees each act. Step 5 is the
  editing itself (`Editor/MapEditor.h`: tiles, panels, sprites, start,
  locks, style, undo, save), drawing a map from its data
  (`Editor::RenderMap`, pixel-identical to the cartridge's). `SMASEditor
  --ui-shot` / `--ui-script` picture and drive the editor from a hidden
  window (`HostWindow::Capture`); `Tools/EditorScripts/map_edit.txt`. Step 6
  (**E2 complete**, 2026-10-01): a pack map's panel can open another game's
  level (a detour from `Smb3MapOverlay::foreign`), F5 plays a pack map in the
  editor, a game over walks back to the map's own start, and `Smb3Probe
  --map-games` plays a map whose panels open all four games start to finish.
  **E3 (maps without limits) is complete, 2026-10-01**: maps up to 15 screens
  wide (clears in spare WRAM at `Smb3MapOverlay::kWideClears`), map pipes to
  any square, nodes (`Map::cartridgeWorld`: the cartridge's own world as a
  campaign entry), Replace or Add mode (`Pack::mapMode`; in Add a new game is
  the cartridge's own), links arriving on any square and optionally through a
  pipe level, the throne room past the end and Bowser leading on, the
  warp-zone hub (the pack's copy of World 9, which the whistle brings:
  `Game::PackMapWhistle`), and map sprites kept per map (`packSprites_`,
  saved in `smb3maps.bin` v2). Its done-when is `Smb3Probe --map-e3`; each
  step has its own probe (`--map-wide`, `--map-pipes`, `--map-campaign`,
  `--map-hub`, `--map-sprites`).
  **E4 (music) is complete, 2026-10-01**: any area or map can play a
  catalogue track (every game's 76, `Packs/Music.h`) or an imported `.spc`
  (`Pack::musicFiles`, with trim, volume and SMB1/SMBLL's hurry file). A
  second `Snes_Spc` plays it while the real engine plays the original song
  with its music voices muted by `$1A`, so every sound effect still plays
  and the game reads the same ports (`SpcSongProvider::SetReplacements`,
  set by each game's `Options::areaMusic` hook; `Cartridge` clears them on
  every game switch). The editor's Music dropdowns are `Editor/MusicPicker.h`.
  Checks: `MusicCheck` (`--spc FILE...` for SMW Central files),
  `Smb1PlayerProbe --music-report --state-digest`, `Smb3Probe --map-music`,
  `PackCheck --music`.
  **E5 (SMB1 / The Lost Levels levels and campaigns) is complete,
  2026-10-02.**
  - `Packs/SmbArea.h` is the area codec, and `Editor/LevelEditor.h` the
    level editor, drawing an area from its own bytes through the game
    (`BuildSmbAreaCanvas`).
  - `Pack::campaigns` (pack format 6, `Editor/CampaignEditor.h`) are a
    game's worlds as ordered lists of the pack's and the cartridge's
    levels, Replace or Add.
  - Each game's `Campaign.cpp` plays them (`Options::campaign`): the place
    is kept beside counters that hold the content's coordinates, as the
    randomizer's shuffle does. It moves on at the flagpole, a castle's
    end, a warp and a game over, and is saved in the file's Enhanced Save
    section. An Add campaign follows 8-4 (SMB1) or D-4.
  - Checks: `SmbAreaCheck`, `PackCheck --campaign`,
    `Tools/EditorScripts/level_edit.txt` and `campaign_edit.txt`.
  **E1 is complete, 2026-10-08** (its steps 4-5 had waited since E2):
  - **"Play from here"**: a right-click on a level's canvas starts it there
    (`ForeignStart::startHere`). SMB1/SMBLL take the screen as the level's
    starting screen (`$075B`, the game's own restart past a checkpoint), and
    only screens an object starts on (`Packs::SmbStartScreens`): from any
    other screen the cartridge's decoder never clears its backloading flag
    and loops for good. SMB3 places the player and camera before the first
    screen is drawn (`Game::StartHere`, the pipe exit's recipe) and its first
    frame keeps his X (`LevelEngine::keepStartX`); a vertical area starts
    on the spot's screen (E7).
  - **Results on the canvas** (`Editor/TestMarks.h`): each death or clear is
    marked where the player last was in normal play, with its time, until
    the level is edited. Areas are told apart by SMB1/SMBLL's object stream
    address `$FA-$FC` (not `$0750`, which the sprite list overwrites with a
    pipe's destination) and SMB3's `$1EBB` pointer.
  - **Packs in the editor**: SMB3's tab lists and plays a pack's SMB3 levels
    (its canvas drawn through the installed pack), and "Open in the port"
    runs `SMASPort --pack DIR --play level:NAME` (or `--play SPEC`).
  - Checks: `SMASEditor --self-test` (`--start-only` for these alone) and
    `Tools/EditorScripts/test_marks.txt`.
  **E7 (the SMB3 level editor) is complete, 2026-10-09**, plan in
  `docs/EDITOR_PLAN.md` ("E7: what the research found", "E7: the steps").
  Step 1, the format: `Packs/Smb3Area.h` decodes an area (the 13-byte
  header, the alternate-area group, 3/4/5-byte objects -- the size is the
  tileset's handler's, `Smb3ObjectSize` -- screen exits, the sprite list;
  a Toad house has no list, its sprite pointer being the chest) and
  encodes it back. `Tools/Smb3AreaCheck` checks it against the loader's
  own stream log (`Game::DebugLogObjectStream`): the 211 areas round-trip
  byte-identically with every entry where the game reads it, and
  `--sweep` measures every object of every tileset (a debug write budget,
  `RegisterMachine::SetDebugWriteBudget`, stops the ones the game's own
  code loops on). `Smb3LevelLength` replaced the tools' 8 KB copies.
  Step 2, the catalogue: `Packs/Smb3Catalog.h` names every slot of the
  ten object sets (the item blocks by the ROM's own reward table,
  `Smb3TileReward`), the sprites (from the disassembly's `Notes.txt`) and
  the header's fields, from what the game itself draws:
  `SMASEditor --smb3-sheets DIR` loads every object alone and in its levels
  (`Editor::StageSmb3` / `LoadSmb3Layout` / `RenderSmb3Cells`), and
  `Tools/Smb3Catalog/make_tables.py` writes the measurements into
  `Source/Packs/Generated/Smb3Catalog.inc`. `Smb3AreaCheck --catalog`.
  Step 3, the canvas: `Editor::BuildSmb3AreaCanvas` draws an area from its
  own bytes, each object's outline being the cells its handler wrote
  (`Game::DebugLogLayoutWrites`, over `RegisterMachine::SetDebugWriteWatch`);
  `Editor/Smb3LevelEditor` shows a pack's SMB3 levels with them, view-only
  until step 4. `SMASEditor --self-test --smb3-only`.
  Step 4, editing: `Editor/Smb3LevelEditor` picks, drags, adds (a palette
  pictured by the game's loader), resizes and deletes objects and sprites,
  edits the header, the areas and their links and a Toad house's chest
  (`Smb3Area::chest`, pack format 7), with undo; the SMB3 tab copies a
  cartridge level into the pack (`Packs::Smb3VanillaLevel`) or starts one
  from a template, and slots it. `Tools/EditorScripts/smb3_edit.txt`.
  Vertical areas (2026-10-09; the cartridge's four are second areas): drawn
  one screen wide and their screens tall (`LevelCanvas::vertical`), edited
  on a 16-column grid counted down the screens (`Smb3Object::CellColumn/
  CellRow/PlaceAt`), and "Play from here" on any screen (`Game::StartHere`,
  with `CODE_23D28C` bringing Layer 1's camera to the sprites'). A sprite
  added or moved is slotted in at its screen (`PlaceSprite`), never the
  whole list re-sorted: `CODE_29A188` never spawns an entry after a later
  screen's, and 4-3 has one. `Tools/EditorScripts/smb3_vertical_edit.txt`.
  Step 5, the done-when: `Smb3AreaCheck`'s round trip, an edited area the
  same in the editor as in the game, and the template level playing to
  its clear (`SMASEditor --self-test`).
  **E6 (ExGFX, phase 1) is complete, 2026-10-09**, plan in `docs/EDITOR_PLAN.md`
  ("E6: what the research found", "E6: the steps"). A pack's reskin
  (`Packs::Reskin`, pack format 8: runs over a game's graphics, palettes
  and Map16, only inside `Packs/Graphics.h`'s regions) applies **per level**:
  it is a ROM patch layer (`Soup::RomLayer::Graphics`; the bus now keeps
  layers, the SMB3 map overlay being the other) that each game switches on
  while an area naming it is loaded (`Options::areaReskin`,
  `Games::ApplyAreaReskin`: SMB1/SMBLL in `ApplyLevelSource`, SMB3 in
  `LoadLevelScreen`), re-asserted every frame and dropped with the module.
  Only where pack hooks apply (Custom mode, tests). `Packs/ExGfx.h` imports
  SMW ExGFX (raw or LC_LZ2, 4bpp/2bpp) and `.pal`/`.mw3`/JASC palettes.
  The remap view (`Editor/ReskinEditor`, the "ExGFX" button) shows a
  level's tiles traced to the ROM bytes behind them (`Editor::GfxSources`:
  libSoup's `DMA::SetDebugByteHook`, each game's `DebugPaletteSources`,
  `Map16EntryAddress`) beside an ExGFX sheet, and edits a
  `Packs::ReskinDraft`; `--make-exgfx DIR` writes a generated test set.
  Checks: `SMASEditor --self-test`, `PackCheck --exgfx`,
  `Tools/EditorScripts/reskin_edit.txt`.
  **E8 (SMB2's level editor) is complete, 2026-10-09**, plan in
  `docs/EDITOR_PLAN.md` ("E8: what the research found", "E8: the steps").
  Step 1: `Packs/Smb2Area.h`, the sublevel codec (a door carries its
  destination inline in worlds 1-5, so an entry's size depends on the
  world), checked by `Tools/Smb2AreaCheck` against the cartridge and the
  decoder's own entry log (`Game::DebugLogObjectStream`). Step 2: a pack's
  SMB2 level plays *as* a host level ID (its identity, or 6-2 for a new
  one): its rows of the area tables laid over the host's as
  `Soup::RomLayer::Level`, its data read in its own bank
  (`Game::LevelDataBank`), entered at the preview and left at a clear as the
  randomizer's shuffle is (`SMB2U/PackLevels.cpp`, `Options::levelSource`);
  the relocation A/B is 115/115 identical. Step 3, the canvas:
  `Editor::ReadSmb2Layout` reads the current sublevel's buffer and
  `RenderSmb2Layout` draws it through the column builders' Map16 rules;
  `BuildSmb2AreaCanvas` installs a pack level alone and streams a sublevel
  in, each object's outline being the cells its object pass wrote
  (`Game::DebugLogLayoutWrites`, over SMB2U's new
  `RegisterMachine::SetDebugWriteWatch`). `SMASEditor --self-test
  --smb2-only`. Step 4, the editor: an SMB2 tab and
  `Editor/Smb2LevelEditor` (objects, commands, enemies, destinations,
  header, area-table rows, music, sublevels, undo, meters). Positions in
  the stream are relative, so an edit rewrites every position byte and
  page skip from each entry's absolute row (`Smb2AreaData::Reposition`,
  115/115 identical re-encoded). A new level plays as 4-1 (`$09`) in worlds
  1-5 (`Packs::Smb2NewLevelHost`): a door's inline level byte of `$10`+
  would shift the terrain. `Tools/EditorScripts/smb2_edit.txt`. Step 5,
  campaigns (pack format 10): `SMB2U/Campaign.cpp` plays a pack's SMB2
  campaign on SMB1's scheme, the counters holding a "shown slot" whose
  world-last level marks the campaign world's last, the place saved in a
  new Enhanced Save section (`kSmb2Section`, `$30`). `Smb2AreaCheck
  --campaign`, `Tools/EditorScripts/smb2_campaign.txt`.
  **E9 (ExGFX, phase 2: tiles past VRAM) is complete, 2026-10-09**, plan in
  `docs/EDITOR_PLAN.md` ("E9: what the research found", "E9: the steps").
  - libSoup: BG guest tags (`PPU::SetBgGuestTags`: a tilemap word's
    characters from a guest bank, optionally with its own BG colours), 127
    banks, packs taking 64-127 (`Games::kPackBankFirst`). Untagged, the
    picture is bit-identical (17 levels against a pre-E9 build).
  - A reskin (pack format 11) has **pages** (up to 1,024 tiles and 128
    colours each), **banked metatiles** (each of a metatile's four words'
    page) and **sprite pages** with per-ID skins; `Packs::BuildReskinPatches`
    makes the `GfxPatchSet` both the runtime and the remap view use.
  - Each game tags the visible cells' BG1 words each frame
    (`UpdateReskinTags`: `Guest/SmbReskinTags.inc`, `SMB2U/ReskinTags.cpp`,
    `SMB3/ReskinTags.cpp`) and a skinned sprite's OAM entries (a slot
    bracket: SMB1/SMBLL's own, SMB2's and SMB3's enemy-shuffle ones).
    Metatile keys: SMB1/SMBLL the Map16 byte, SMB2 the tile with the flag
    as `$100`, SMB3 tileset << 16 | metatile.
  - SMB2 has reskins now (pack format 12): its graphics regions, a reskin
    per sublevel (`Smb2Sublevel::reskin`, the cartridge's keyed `level << 8
    | sublevel`), and the remap view on its levels (`DebugPaletteSources`).
  - The remap view edits pages, banked words and skins; the canvas does not
    draw banked tiles (it reads VRAM), so a page is previewed by playing.
  - Checks: `SMASEditor --self-test --e9-only` (a pack of 4,096 distinct
    tiles modelled pixel by pixel; placement checks A/B-proven -- the first
    form passed a misplaced tagger, and the SMB3 one found its tagger
    reaching into the status bar), `Tools/BgGuestSmoke`,
    `Tools/EditorScripts/reskin_pages.txt` and `smb2_reskin.txt`, PackCheck.
  **The remap view's missing functions (2026-10-09)**, `docs/EDITOR_PLAN.md`
  ("The remap view's missing functions"): it opens on pack levels, shows
  any area of a level (captured in it), matches ExGFX colours to a row,
  edits Layer 3 and sprite tiles and SMB1 / The Lost Levels' palette cycles
  (now read from ROM: **re-import the ROM**), names the metatiles drawing a
  tile, and every canvas draws banked tiles -- pack canvases apply their
  area's reskin at all, which they never did. It found SMB1 / The Lost
  Levels' boot-only uploads (FG globals, sprite globals, Layer 3) never
  taking a reskin: `ReskinBootGraphics` copies them again when an area's
  reskin changes.
  **The editors' leftovers (2026-10-10)**, `docs/EDITOR_PLAN.md` ("The
  editors' leftovers"): an SMB2 level's world is editable (its doors
  re-encoded across worlds 5 / 6, `Packs::Smb2SetWorld`); "Play from here"
  works in any SMB3 area and in SMB2 (`ForeignStart::startArea`); objects
  resize by dragging an edge; the SMB1 / The Lost Levels and SMB2 palettes
  show pictures; the campaign editor warns when Peach's ending has no
  castle; and game select shows and picks a pack campaign's places past
  8 / D (`Boot::Options::campaigns`, the pick through
  `EnhancedSave::kCampaignPick*`), with SMB2's preview drawing its labels
  and up to seven squares.
  **The map tile animation (2026-10-15)**, `docs/EDITOR_PLAN.md`: the map
  editor animates maps as the game does (a picture per frame), and a pack
  map keeps still the characters of tiles the cartridge only shows still --
  World 8's last screen, the sky's clouds under the normal look -- which the
  animation garbled (`Packs/MapTiles.h`, `Smb3MapOverlay::stillChars`,
  `Game::KeepPackMapCharsStill`; `Smb3Probe --map-still`).
- `Source/Platform/main.cpp` — SDL3 + OpenGL3 + ImGui bootstrap. The
  game is the **window's own backdrop** (the main viewport's ImGui
  background draw list, scaled to the largest whole multiple of
  256x224 that fits and centred), with the debug panels overlaying
  it; **F1 hides the overlay**. It was an `ImGui::Image` inside a
  "Game View" window until 2026-09-20. There is a
  smoke-test panel per libSoup piece (PPU render preview, input readback,
  APU port/provider plumbing), plus the game loop: a fixed-timestep clock
  at the NTSC SNES's 60.0988 Hz (`kSnesFrameHz`), decoupled from the
  display refresh (0-4 `RunFrame`s per host frame, catch-up capped), with
  each game frame's audio pushed to an SDL audio stream whose playback
  ratio is servoed by +/-1% to hold ~4 frames queued. Loads everything
  through `Assets::AssetStore` (the "Import ROM" panel appears instead
  when files are missing), installs `SpcSongProvider`, and owns a
  `std::optional<Games::SMAS::Cartridge>` that the debug restart buttons
  re-create. It also owns **SRAM persistence**: `SaveData::LoadInto` at
  startup, then a mirror of the 8KB image compared once a second and
  split out to `Save/` whenever it differs, plus a final flush on a
  clean exit. (`SaveFrom` was never called at all until 2026-09-20, so
  saves did not survive closing the app -- see
  `smas_sram_save_layout`.)
- `Source/UI/` — ImGui overlay, CVar config system. Not started yet.
- `Source/Randomizer/` — the randomizer (plan: `docs/RANDOMIZER_PLAN.md`).
  **R0 and R1 are done (2026-09-27):** game select's L/R switch between the
  Normal, Randomizer and Archipelago save sets (`Games::SMAS::SaveData`
  modes, per-mode files `fileNrand.sav`/`fileNexrand.sav`/`globalrand.sav`
  and `...ap.sav`; Normal's files are unchanged). Since 2026-10-02 each
  mode's files are in its own folder (`Save/normal/`, `Save/randomizer/`,
  `Save/ap/`, `Save/packs/`), `global.sav` alone at the top; the flat
  layout is migrated on load. A NEW Randomizer-mode
  file gets a record: seed, frozen settings and generated tables, kept after
  the EX block. The seed code format and the generator stream are pinned by
  a Python model. No shuffle exists yet: generator v1 emits identity
  tables. Everything in `Boot` is gated on `Options::saveModeSwitcher`,
  which only the app sets, so the headless probes see the cartridge
  unchanged. `Tools/RandomizerCheck` checks it all (`--shots` renders game
  select per mode).
  **R2 for SMB1 (2026-09-27):** the level shuffle (within worlds, or from
  any world, with castles only trading with castles) runs through
  `Source/Games/SMB1/Randomizer.cpp`. While a level plays, the counters
  hold the content's coordinates; the slot is restored at the flagpole,
  the axe, a warp, a game over and a save. It is off unless
  `Options::levelMap` is set, and the SMB1 whole-state gate stays
  IDENTICAL.
  **The Lost Levels (same day)** follows the same scheme in
  `Source/Games/SMBLL/Randomizer.cpp`, and hard mode (`$07FB`/`$076A`)
  travels with the content, because A-D are worlds 1-4's areas in hard
  mode. It adds a "Worlds played" setting: 1-8 (complete after 8-4), 1-9
  then A-D, or 1-D together, the last two keeping world 9 open.
  `wram_gate.py --probe` is IDENTICAL on all 154 runs.
  **SMB2U (same day):** `Source/Games/SMB2U/Randomizer.cpp` uses the same
  scheme, swapping the level, its world, `$0629` and the checkpoint. The
  swap happens at the level preview, and the slot comes back at a clear, a
  game over and a save. Every level-to-level exit leads to sublevel 0,
  page 0, which the `$051F` entrance tables confirm for all levels.
  **SMB3 (same day), which completes R2 for all four games:** map panels
  shuffle within three kinds (levels, fortresses, airships), keyed by map
  position and named by the disassembly's `Level Coordinates.txt`. The
  content's pointers and world go in after `CODE_29BF84`'s pick, and
  `CODE_208F7C` restores the slot's world.
  **R3, the enemy shuffle, for SMB1 and The Lost Levels (same day):**
  `Randomizer::PickEnemy` replaces a land or water enemy at spawn in
  `SpawnFromSpriteList` with one of its class, picked per list entry from
  the record's enemy seed.
  **R3 for SMB2U, with GuGFX (Guest Graphics), same day.** `Soup::PPU`
  has guest banks (`SetGuestBank`, 1-15: a whole VRAM image, optionally
  with OBJ colours) and a bank tag per OAM entry (`SetObjGuestTags`). Tag
  0 is plain VRAM, so the faithful path never sees any of it. An SMB2U
  enemy moved out of its home world gets a bank holding that world's two
  enemy sets and palette rows. The port finds the OAM entries a slot wrote
  by diffing the OAM buffer around each slot's routines, and tags them at
  the OAM DMA. `Cartridge` clears the tags on every game switch.
  **SMB3 (same day), which completes R3:** the sprite list is rewritten as
  `BufferSpriteListData` copies it, and Hammer Bro battles keep theirs. An
  enemy away from its home graphics setting (found by walking every
  panel's level and its alternate areas) draws from a bank holding that
  setting's six OBJ regions and two palette rows. `LevelEngine::SetSlotHook`,
  null in the faithful path, brackets each sprite slot so its OAM entries
  can be tagged. `RandomizerCheck` measures a bank's effect with
  `PPU::DebugGuestPixelsDiffer`, not by rendering twice: SMB3's raster IRQ
  runs inside `RenderFrame`.
  **R5, enemies from all games, has started (same day):**
  `Source/Games/Guest/`. A guest enemy runs its own game's translated code:
  a `Guest::Director` (owned by `Cartridge`, handed to every subgame) keeps
  an Engine per guest game, a second copy of that game on its own
  `Soup::Bus` (`Bus::CopyRomFrom`). Each frame the host describes a
  `HostView` (camera, player hitbox and state, terrain, attacks), and the
  engine steps its slots and returns `Events` (hurt, bounce, points,
  despawns) that the host applies its own way. Guests are drawn as
  `Soup::PPU` guest objects: sprites outside OAM, from their own game's
  GuGFX bank (banks 12-47). SMB1 and The Lost Levels are guest engines
  (`SmbGuest.inc`), and so is SMB3 (`SMB3/GuestEngine.cpp`: its
  `LevelEngine` sprite passes on a second bus, a bank per home graphics
  setting via `SMB3/SpriteHomes.h`). All four games are hosts
  (`SmbHost.inc`, `SMB2U/GuestHost.cpp`, `SMB3/GuestHost.cpp`), and SMB2U
  is a guest engine too (`SMB2U/GuestEngine.cpp`), so every game's enemies
  can appear in every other game. Players from other games stand on and
  ride SMB2 enemies, as in SMB2 (`Events::ride`), and cannot carry them
  (the user's call). The Director holds a spawn until its entry is near
  the screen. Host attacks (fireballs, the tail, kicked shells, thrown
  things) hit guests; a guest's kicked shell knocks over the host's own
  enemies (`HostView::enemies`, `Events::enemiesHit`); guest sound effects
  play on the host's free channels (SMAS numbers them the same in every
  game). SMB2U's Trouters and other ridable sprites are never
  shuffled (`Randomizer::ProgressionEnemies`). `Randomizer::PickEnemyAcross` records the guest games
  in the seed, so adding one later leaves older seeds alone.
  **AP0, the check catalogue, is done (same day):** `Randomizer/Checks.h`
  names every location by its original place, never the slot it was played
  in: level clears in all four games, SMB3's 22 Toad houses x 3 chests,
  its 7 white Toad houses (keyed on the level whose coins earn each) and
  1-3's secret house,
  and its 15 Hammer Bros (keyed on world and map-sprite slot, since the
  battle's panel moves with the Bro). Map sprites 03-08 and 0D-0F keep
  `CODE_29BF84`'s positional pick, so world 7's Muncher slots now take the
  level shuffle's content (an R2 fix).
  Each game queues its checks (`Game::TakeChecks`, only with
  `Options::reportChecks`), and the app keeps them per file in the store's
  `CHKD` chunk. In Archipelago mode SMB3's Toad houses open every chest
  (`LevelEngine::ToadHouse`). The catalogue is exported as
  `Source/Randomizer/Catalog.json` for the APWorld (`Tools/CatalogExport`;
  RandomizerCheck fails when it is stale). **Pickups are checks** too:
  every coin and item-giving block (SMB1 647, SMBLL 1444, SMB3 2589, its 16 giant ? blocks included) and
  every pluckable patch of SMB2U grass (338; not subspace's copies), from
  `RandomizerCheck --scan-pickups`, which drives each game's own loader or
  decoder over every reachable area into
  `Source/Randomizer/Generated/Pickups.inc` (and SMB3's append-only area
  numbering, `Smb3Areas.inc`). Rescan and rerun `CatalogExport` whenever a
  loader or a pickup hook changes; the JSON gives each pickup the level it
  is in (`in_level`).
  **Check colours:** in Archipelago mode a check's coin, block, grass or
  chest takes Archipelago's colour for its item class until it is collected
  (the file's `'SCOU'` chunk, `Randomizer/CheckTints.h`), through a new
  libSoup enhancement, `PPU::SetBgTints` (a tint per VRAM tilemap word,
  never set in the faithful path). The classes come from the client's
  scouts alone (AP1.2); the old ID-picked preview option is gone.
  **R4, levels from other games, has started (same day):** a host is frozen
  between frames by a **machine snapshot** (`Soup::Bus::TakeSnapshot`: WRAM,
  SRAM, and every component attached to the bus -- PPU, HDMA, IRQ timer,
  APU and the SPC engine's bytes) while `Cartridge::BeginDetour` runs another
  game as a guest from a fresh module (`Boot::PrepareDetourLaunch` sets it up
  as game select would). All four games start straight in a given level
  (`Games/Common/Foreign.h`, each game's `Foreign.cpp`) and end with a
  result (cleared, cleared-boss, died, quit) that ends the detour; the host
  then comes back bit-identical (`RandomizerCheck --only detour`). All four
  are hosts too: a level-map entry naming another game's level
  (`Randomizer::ForeignContent`) makes the host ask for it and move its run
  on by the result, as its own level's end of that kind would. The
  generator deals them (generator v10): a randomized file is a **run** of
  the games ticked under "Games in the run", generated together
  (`Randomizer::GenerateRun`, settings version 3 = the run's blob), with the
  games set to "levels from other games" sharing one pool, each level once,
  kinds kept. **Seeds are made in the Randomizer menu (2026-09-28, the seed
  panel):** one game or several with one set of options, a file slot (a
  slot holds one multi-game seed and a single-game seed for each game
  outside it; erasing any game of a multi-game seed erases them all; game
  select marks its rows "MULTI"), and a seed or a seed code; a seeded file
  shows at its first level. The rules are `Randomizer/Seeds.h`. Enemies
  trade within kinds since then (enemy pool version 2: ground, tall, flier,
  swimmer, stationary). **R4 is complete (unit 6, 2026-09-28):** every
  level is played by one of its own game's characters -- its own game's
  Mario, or a random one per slot (the Mario randomizer,
  `Record::characterMap`, `Randomizer/Characters.h`) -- each keeping his own
  power-up
  (`Record::profiles`), carried into and out of detours (`ForeignPlayer`)
  and handed over between characters in a game's own levels (SMB3's own
  levels: Luigi's looks over player 1's map). "Always play as" (one chosen
  character, himself, in every game's levels) is guest players, R6.4. **R6, guest players, has started** (design:
  `docs/R6_GUEST_PLAYERS_PLAN.md`): R6.0 (2026-09-28) has SMB3 Mario playing
  SMB1's levels as himself -- SMB3's own `CODE_23BFA7` on a second machine
  (`SMB3/GuestPlayer.cpp`, `Guest::PlayerEngine` in `Games/Guest/Player.h`,
  with `LevelEngine::guestPlayer` switching off only the scroll) against a
  band of SMB1's terrain, and SMB1's player as the proxy
  (`SMB1/GuestPlayer.cpp`, `Options::guestPlayer`). On flat ground his
  trajectory is native SMB3's frame for frame (`RandomizerCheck --only
  guestplayer`). **R6.1 (same day): contact** -- SMB1's own contact code
  decides a touch, his own game what it does to him (`PlayerEngine::Hurt`,
  `Bounce`, `Give`: SMB3's damage, stomp bounce and collect routines) and
  SMB1's what it does to its enemy; his band gains coins and bumpable
  blocks (`Guest::Tile::Coin`/`Block`) that SMB3's collision reports to SMB1
  (`LevelEngine::guestPlayerHits`), and his fireballs, hammers and tail are
  attack boxes against SMB1's enemies. **R6.2 (same day): transitions** --
  SMB1's own `HandlePlayerLevelCollision` runs on the proxy in a
  triggers-only mode (`GuestPlayerTriggers`: pipes, warps, the flagpole,
  vine tops, the axe, with SMB1's conditions; his move kept when
  nothing fires), SMB1's vines are climbable in his band, and SMB1's
  states and cutscene carry him. Same day: SMB1's invisible blocks,
  springboards (his own note-block bounce), platforms and lifts (ridden),
  water (SMB3's whole-level water), his own poses in SMB1's scripted states
  and the level preview; then his game's freeze holding SMB1 still,
  carrying SMB1's shells, and his sprite rank (libSoup's
  `GuestObj::before`: a guest object at an OAM entry's rank). R6.3, the
  other hosts and characters, has started: The Lost Levels hosts him too,
  SMB1's host half now shared as `Games/Guest/SmbPlayerHost.inc` with
  per-game traits (coins, vine tile), and SMB3 Luigi is a guest (the same
  engine with SMB3's character byte set: `Director::PlayerFor(game,
  character)`). SMB1's and The Lost Levels' Mario and Luigi are guests too
  (`Guest/SmbPlayerEngine.cpp` over `Guest/SmbPlayerGuest.inc`: a second
  Game running its player half, `guestPlayerEngine_` skipping the scroll and
  the fall and reporting coins and bumps), each matching his own game's
  native run frame for frame in the other game's levels. SMB3 is a host too
  (`SMB3/GuestPlayerHost.cpp`, `LevelEngine::ProxyHook`: his step in place
  of SMB3's controls, SMB3's collision run on the proxy for its probes
  alone so its pipes work, SMB3's hurt and power-ups handed to his own
  game). **R6.3 is complete (2026-09-29):** SMB2's Mario, Luigi, Toad and
  Peach are guests (`SMB2U/GuestPlayer.cpp`, a second SMB2U running
  `Player_CODE_128008`; his "power-up" is his heart containers). Like in
  SMB2 itself, they ride other games' enemies and lift and throw them
  (`PlayerState::ridesEnemies`/`wantsLift`/`threw`, answered by the
  SMB1/SMBLL hosts and by SMB3's `ProxyPoint::StandOn`/`Untouchable` --
  never a boss, which is stomped by the host's rules; plan §18). SMB2 is a host
  (`SMB2U/GuestPlayerHost.cpp`): his step in state 0, SMB2's collision
  triggers-only (doors, vases with Down as the duck, vines, spikes), SMB2's
  own states carrying him elsewhere, and a far move of SMB2's player
  while no player code ran (the entrance, a vase room, subspace) placing
  him there. See the plan's §16.5. Its done-when is met by
  `RandomizerCheck --only guestmatrix` (§16.6): all ten characters through
  every other game's scripts, 456 checks. That matrix found a real host bug:
  SMB1's camera scrolls by the player's own displacement, so a move that
  was not his step left it behind for good, with columns never loaded past
  his edge. The host now lets it catch up past `$70`. **R6.4 (2026-09-29):**
  "Always play as" is live -- the chosen character natively in his own game
  and as the guest player in every other (`Randomizer::GuestPlayer`,
  `UI::ActiveGuestPlayer`), his power-up kept in the file's first record
  when his own game is not in the run -- and the Mario randomizer can deal
  from every game's cast (`GameSettings::anyCast`): a slot dealt another
  game's character is his (`SlotGuest`, `Options::slotGuests`, a detour's
  `ForeignPlayer::guest`) over his persona's native stand-in. Plan §17.
  Play-testing it (plan §19) fixed twenty reports, among them two worth
  knowing: a machine snapshot's restore put back the PPU's guest banks,
  which the Director's engines outlive, so their banks now survive it
  (`SetGuestBank(..., outsideSnapshots)`); and guest players have a
  quicksand kind (`Guest::Tile::Quicksand`, SMB2's), SMB3's own quicksand
  running for SMB3's guests. **R6.5 (polish, plan §21) has started:** an
  SMB3 host's water is reported by the cell (`CODE_23C4BA`'s test), and
  SMB1/SMBLL's and SMB2's characters swim in it (SMB2's with a swim of the
  host side's making) and hop out of the surface (`--only guestwater`);
  SMB2's and SMB3's ice and conveyors reach every other game's characters
  (`PlayerHostView::surfaceAt`, `--only guestsurfaces`); and each guest
  shows his own gauge -- SMB2's hearts, SMB3's P-meter (guest bank 55,
  `Guest::kPlayerGaugeBank`) -- with SMB2's own hearts and SMB3's whole
  status bar (`SMB3/IRQ.cpp`, force-blanked below the split) hidden as hosts
  (`--only guestgauges`). Play-testing SMB3's Mario in SMB2 (plan §21.4,
  2026-10-11, `--only smb2playtest`) fixed four: a guest is drawn against a
  host camera that moves without him (`PlayerEngine::FollowCamera`, for
  SMB2's locked vertical moves), SMB3's skid dust is drawn under his own
  camera (the extended sprites' pass draws against the host's camera, plan
  §21.8), Pidgit's carpet carries him
  (SMB2's "stood on" bit is no longer cleared), and SMB2 hides the guests
  after a VBlank with no level frame (pause, preview, Bonus Chance).
  The Dev Tools' Player page sets a guest's own power-up while he plays
  (`UI::GuestPlayerTools`, `Cartridge::DebugGuestPlayer`, plan §21.5).
  Guest attacks in SMB2 hit only what a thrown vegetable hits, the way it
  hits (`Game::GuestCanHitSlot`, `CODE_12E04C`: bosses flash and keep their
  hit points, SMB2's kill sound), and an SMB3 character holds what he lifts
  at SMB3's carry spot in his own carry pose (`Game::GuestCarrySpot`; plan
  §21.6).
  Play-testing guest enemies in every host (plan §21.13, 2026-10-19) fixed
  eight: SMB2's enemies touch SMB3's Mario where his feet are
  (`PlayerView::feet`), shells reach other games' guests (the Director passes
  each engine the others'), SMB2's POW is a quake (`Attack::Kind::Quake`), SMB3's
  Para-Beetles carry other games' players, Pokeys fall, SMB3's Bloopers swim
  in other games' water, a locked SMB3 panel no longer clears, and SMB3's
  Mario grabs other games' shells and SMB2's enemies (`PlayerView::wantsCarry`).
  Each kind of attack hits SMB3's enemies as SMB3's own of its kind (plan
  §21.15): fireballs through `CODE_27B890`, shells and blasts as its kicked
  shell kills; only the tail turns a Koopa over. SMB2's Bob-omb blasts reach
  other games' guests and the host's own enemies.
  Archipelago mode keeps its saves per slot name (`Save/ap/<slot>/`) and
  always has Enhanced Save on; a randomized run's SMB3 levels can always be
  re-entered. See the plan's §9 AP0 entry.
  **AP1 has started (2026-09-29, `docs/AP1_PLAN.md` §11a):** an Archipelago
  client built into the port -- `Source/Archipelago/Client` over `apclientpp`
  (pinned submodules `ThirdParty/apclientpp`, `wswrap`, `websocketpp` 0.8.1,
  `asio` 1.12.2; OpenSSL, zlib and nlohmann-json from vcpkg), polled once a
  frame -- and its page, **Network > Archipelago**. `Tools/ApClientCheck`
  tests it against a mock server on localhost. **AP1.1 is done:** each
  Archipelago file belongs to one multiworld (`'APST'`,
  `Randomizer::ArchipelagoLink`); while a room with another seed is
  connected, game select stops that file and offers Back or deleting it and
  starting over (`RandomizerCheck --only apfiles`). **AP1.2 is done:** the
  slot's `slot_data` (format 1, `Randomizer/ArchipelagoRun.h`) becomes the
  file's records (`RecordsFromArchipelago`; the APWorld's level map when it
  sends one, checked by `ValidLevelMap`; never a cross-game character), so
  every Randomizer hook runs in Archipelago mode; the running file's checks
  go to the server (a location's AP ID is its catalogue ID) and its missing
  locations are scouted into the check colours. **AP1.2b is done:** SMB2's
  subspace Mushrooms are checks (`CheckKind::Mushroom`, scanned into
  `Pickups.inc`), their caps tinted through libSoup's new **OBJ tints**
  (`PPU::SetObjTints`); SMB3's white houses are checked on their coin
  condition wherever the level plays, and an earned one is raised on the map
  in Archipelago mode. Checks now go through `Cartridge::TakeChecks`, which
  keeps a dropped module's (a detour ending) -- they used to be lost.
  **AP1.3 is done:** the item catalogue (`Randomizer/Items.h`, 237 items,
  exported in `Catalog.json`), the file's received items (`'APIT'`, each
  with an applied flag), the power-up unlocks as caps in every game
  (`ItemOptionsFor`; SMB3's through `LevelEngine::PowerUpRules` at
  `CODE_23C261`), and what acts once -- tiers, 1-ups, SMB3 box items --
  through `Games::SMAS::ApplyArchipelagoItems` and each game's
  `ApplyArchipelagoItem` at a clean point. **AP1.4:** the world and level
  unlocks (`slot_data`'s `access`, `Randomizer::SlotAccess`) gate a tied
  file -- game select offers only open slots, a locked next level or warp
  goes back to game select (`Boot::ResetToGameSelect`), SMB3's map refuses a
  locked panel and its throne room skips to the next open world.
  **AP1.5:** the APWorld, `APWorld/smas/` (Archipelago 0.6.8), built over
  the port's own `Catalog.json` (`APWorld/build_apworld.py` copies it and
  writes `dist/smas.apworld`; `--install` puts it in a checkout's
  `worlds/`). Its tests run in an Archipelago checkout (`build/Archipelago`,
  venv `build/ap-venv`). `APWorld/make_fixtures.py` generates a real
  multiworld with four SMAS players twice, requires it deterministic, and
  keeps their `slot_data` as fixtures that `RandomizerCheck --only apworld`
  turns into records -- rerun it whenever `slot_data`, the level shuffle or
  the options change. **AP1.6:** the goal (`Randomizer::GoalMet`: each
  game's final-boss clear among the file's checks; `StatusUpdate` once per
  connection) and DeathLink both ways -- a life lost is counted by the game
  that takes it (so a detour's death is the host's), sent by the app, and a
  received death is carried out at the running game's clean point
  (`Cartridge::KillForDeathLink`), which then cancels the life it costs so it
  is not sent back. `RandomizerCheck --only deathlink`, `ApClientCheck`.
  **The location logic (2026-09-30):** SMB2 needs no power-up anywhere;
  SMB3's needs (flight, tail, fire for its frozen coins, P-Wing, two
  Starmen, and the never-reachable) are per location in
  `APWorld/smas/logic_smb3.py`, made from `RandomizerCheck --smb3-schematics`
  maps with `APWorld/tools/`. Since 2026-10-08 a location behind bricks in
  SMB1, The Lost Levels or SMB3 needs its game's first Progressive Power-Up
  (`logic_big.py`, from `--smb1-/--smbll-/--smb3-schematics` through
  `APWorld/tools/bigreach.py` and `resolve_big.py`; see AP1 plan "Bricks and
  frozen coins"), and The Lost Levels' water-area blocks are no locations. The
  P-Wing restocks in Archipelago mode, and SMB3's giant ? blocks are checks
  (scanned from sprite lists). A power-up tier only unlocks (nobody grows);
  each received item gets a notice over the game picture (`UI/ItemToasts`)
  with its own game's sprite, decoded from the imported ROM
  (`Randomizer/ItemSprites`, `RandomizerCheck --only itemsprites`).
  With the levels shuffled, a popup names what a slot plays and its game
  (`UI/LevelPeek`, CVar `gRandomizer.LevelPeek`): over the SMB3 map panel the
  player stands on (`SMB3::Game::MapPanelUnderPlayer`) and over SMB1's, The Lost
  Levels' and SMB2's game-select window (`--only levelpeek`, 2026-10-20).
  **SMB3's maps are modelled (same day):** `RandomizerCheck --smb3-map DIR`
  extracts each world's map graph from the port's map engine into
  `Source/Randomizer/Smb3Map.json` (cells, steps and their needs: boulders,
  the 17 Boom Boom locks, drawbridges, pipes, the canoe), `--only
  smb3mapcheck` drives all 8,256 steps back through the engine, and `--only
  smb3map` fails when the file is stale. The APWorld makes each cell a region
  and each step an entrance; leaving a panel needs its "Cleared" event. The
  Hammer and Warp Whistle are one reusable item each, like the P-Wing, and an
  opt-in `smb3_drawbridges: controller` keeps world 3's drawbridges raised
  until the "Water Land Drawbridge Controller" (`Options::drawbridges`). It
  found a level-shuffle bug: a fortress in another fortress's slot opened
  the wrong lock (`RandoState::slotLock`). See `docs/AP1_PLAN.md`.
  **AP1's gate passed 2026-10-01** (a real local multiworld with APQuest and
  Ship of Harkinian, played by the user), and **AP2 has started**
  (`docs/AP2_PLAN.md`): `level_shuffle: other_games` puts the run's games in
  one pool, a level's locations in the slot it plays in, whichever game's
  (`ValidSharedLevelMaps`, `DealRunCharacters` on the port's side); SMB3's
  P-Wing spots and 1-3's secret house only where SMB3 plays them. Filler is a
  mix now (1-ups, coins, SMB3 box items), and a reusable box item no longer
  arrives twice. Since 2026-10-08: `enemy_shuffle: all_games` (2a); other
  games' characters get SMB2's pluck, carry, throw and dig in SMB2's levels
  (2b, `SMB2U/GuestPlayerHost.cpp`, R6 plan §20); and **the characters are
  items** (2c, `character_items`): each game's Mario is free in its own
  levels, every other character once received, picked with L/R at a level's
  intro (`Randomizer::CharacterPicker`, `UI::ServiceCharacterPicker`,
  `Game::TakeLevelIntro`; the file's "playing as" in APST layout 3). **The
  counted item box** (`docs/ITEM_BOX_PLAN.md`, an
  enhancement, always on in Archipelago mode): the file's inventory
  (`Randomizer/Inventory.h`, the store's `'INVT'` chunk, kept in every mode),
  SMB3's map box as its view (`SMB3/Inventory.cpp`: one slot per kind, the
  cartridge's box routines read back as count changes) with the counts drawn
  on libSoup's new guest-object overlay layer (`PPU::SetOverlayObjs`). Other
  games' items sit in it as placeholder ids from `$0E` (`LevelEngine::BoxGuests`),
  drawn in their own sprites, and give that game's power-up to all its
  characters, or a Starman/SMB2 Mushroom waiting for its next level. They come
  from Archipelago filler and, in multi-game Randomizer seeds (which always
  have the box on), from SMB3's Toad house chests: a seed setting, dealt by
  generator v12 into `Record::chestMap` (record layout 2). A seed fixes the
  box as the toggle stood when it was made (`Randomizer::kCountedBoxBit`,
  `UI::SeedCountedBox`): it is never switched mid-run. `--only countedbox`.
  **The pause item carousel** (`docs/PAUSE_CAROUSEL_PLAN.md`, 2026-10-19,
  Archipelago mode): under each game's level pause menu, the counted items
  of the playing character's own game (a guest's are his game's; SMB3 shows
  only its power-ups), L / R and A, a weaker item or one not unlocked
  refused, taking off an SMB3 suit asking first. A use is applied by the game's own
  pickup at its first clean frame after the pause and only then counted
  down (`Randomizer/PauseCarousel.h`, `Games/SMAS/PauseCarousel.h`, each
  game's `ApplyPauseItem`). The APWorld now deals every game's box items
  in any run. `--only pausecarousel`.
  **Coin ships** (`docs/AP1_PLAN.md` "Coin ships", 2026-10-22): in Archipelago
  mode SMB3's coin ship comes again while a coin ship location is unchecked
  (`Options::coinShipAgain`; with every Hammer Bro beaten, on one's starting
  square), and the APWorld puts its coins in the first of worlds 1/3/5/6 with
  an SMB3 level, or excludes them. `--only coinship`.
- `Source/Packs/` — content packs for the level/overworld editor (plan:
  `docs/EDITOR_PLAN.md`, E0 in progress since 2026-09-30). A pack is a
  folder (`pack.json` + `content.bin`) of levels in each game's own format.
  `Installed` lays them out in the ROM image's free banks (`$40-$7D`, never
  across a bank) and hands each game its options. The hooks are
  `Games/Common/LevelSource.h`:
  - SMB1/SMBLL: `levelEntry` / `levelSource`;
  - SMB3: `levelSource` / `levelIdentity`. SMB3 recognises some levels by
    address, so the identity matters.

  SMB2U's hooks come later (E8). All unset in the faithful path.
  - **Slots:** an SMB1/SMBLL slot is a level-ID table entry. (world 2,
    index 4) is 4-1's entry, so the runtime canonicalises.
  - **Play from the command line:** `SMASPort --pack DIR --play smb1:1-2`
    (`Cartridge::StartTestLevel`). It restarts the level after each result
    and puts SRAM back when testing ends; the app writes nothing to `Save/`
    meanwhile.
  - **In the app:** the `Packs/` folder (git-ignored) and the Escape menu's
    Packs tab: use a pack (CVar `gPacks.Active`), Play any of its levels,
    or drop a pack's folder on the window.
  - **Custom mode** (the fourth save set, in game select's L/R cycle only
    while a pack is in use) is the only place a pack's levels play, apart
    from testing. Each pack's files are in `Save/packs/<id>-<hash>/`.
    Normal is always the original games.
  - **Live reload:** the app watches the installed pack's two files. A
    change restarts a level under test at once, asks first in a Custom-mode
    game, and otherwise reinstalls in place.
  - **Content IDs:** a pack level's index in `Pack::levels`.
    `ForeignStart::packLevel` plays it whatever the start's slot holds
    (`Packs::RequestForLevel`; `--play level:<name>`). Every level is laid
    out, slotted or not.
  - **The randomizer never considers pack levels** (the user's rule): no
    pools, seeds, level maps or Archipelago locations, and no pack hooks in
    the Randomizer or Archipelago modes. The exception is maps, not levels:
    the randomizer's own SMB3 Warp Zone overworld, built with the editor and
    shipped with the port, whose panels hold the cartridge's levels from
    every game (`docs/EDITOR_PLAN.md` §9a, after E3).
  - **Restarts zero WRAM** (2026-09-30): the shell's power-on never clears
    `$7FFF00`, so the app's `ResetBoot` must. A Reset during a game or an
    attract demo used to garble the screen.
  - **Checks:** `Tools/PackCheck` (format, layout, `--test-start`,
    `--make-vanilla`); `relocation_ab.py [--pack]` and
    `Smb3Probe --panel-ab [--vanilla-pack]` prove a moved or packed level
    plays byte-identically.
- `Source/Assets/` — the asset pipeline (2026-09-17). `AssetManifest`
  is the single table of every blob the port needs (name, SNES address,
  size, kind), transcribed from the disassembly; `RomImporter` pulls
  them all out of the player's own SMAS (USA) ROM into
  `Assets/<Game>/<name>.bin` (validating size, internal title and USA
  region byte; the SPC upload-block streams and the 64KB boot image are
  the two special kinds); `AssetStore` loads them back through an
  ordered search-path list (mod overlay directories first, `Assets/`
  last -- the mod hook, deliberately a stub) and maps every ROM-resident
  blob into `Soup::Bus`'s sparse ROM at its original address, so ported
  code reads tables the way `LDA.l table,x` did and DMA takes real ROM
  source addresses. **No asset bytes live in the repo.** The app runs
  the import itself at first boot (or any boot with files missing):
  `main.cpp` shows an "Import ROM" panel (path box, native file dialog)
  and won't start the game until every manifest entry exists; `--rom
  <path>` does the same unattended. `Tools/ExtractAssets` is the same
  importer as a command line (`ExtractAssets <rom> <assets-dir>`) and
  replaced the six one-off `Tools/Extract*` utilities. Manifest rule:
  pure data blocks over a few dozen bytes get an entry; small inline
  constants are transcribed into C++ and byte-checked against the ROM
  (`rom/` holds the user's dump). The app must still be launched with
  the repo root as its working directory (`Assets/`, `Save/` resolve
  relative to cwd).
- `Tools/` — command-line utilities. `ExtractAssets` is the asset
  importer (above); `Smb1PlayerProbe` is the port half of M2f's SMB1
  physics compare — it boots the cart headlessly, drives 1-1 with a
  fixed input script and prints one line of player state per frame, to
  be diffed (`compare.py`) against the same script run on the real ROM
  by `smb1_player_probe.lua` in Mesen. See `Tools/Smb1PlayerProbe/README.md`.
  **Watch the build conditionals when porting:** `!ROM_SMAS_U` is a
  different bit from `!ROM_SMAS_E`, so this port always takes the
  `else` arm of the disassembly's
  `if !Define_Global_ROMToAssemble&(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)`
  -- the `if` arm holds the PAL builds' ~1.2x speed compensation.
  Both this tool and the app link `smas_engine`, the CMake static
  library that holds everything under `Source/` except `Source/Platform`.
- `ThirdParty/snes_spc/` — vendored SPC700+DSP core (see its `README.md`
  for why this is vendored rather than a vcpkg dependency).
- `ThirdParty/vcpkg` — vcpkg submodule, used in manifest mode via `vcpkg.json`.

Porting order (revised 2026-09-16): **SMAS shell first**, then SMB1 →
SMBLL → SMB2U → SMB3. Originally planned smallest-game-first (SMB1 →
SMBLL → SMB2U → SMB3 → SMAS shell, matching ARCHITECTURE.md's "Porting
order" section, which still describes that older sequencing and the
older SMW/SMASW-inclusive roadmap in places -- treat this file as
authoritative on both scope and ordering) — reversed because the shell is
genuinely the cart's own entry point (`ROUTINE_SMAS_InitAndMainLoop` boots
first on real hardware and jumps into a subgame only after game-select),
and porting in that real control-flow order was judged more valuable than
the "prove each game standalone first" shortcut.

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

There's also a `windows-release` preset (same two commands with that name;
binary in `build/windows-release/Release/`). Prefer it for actually
playing: the PPU is a per-pixel software compositor, and although the game
clock is fixed at 60.0988 Hz regardless of build (a slow Debug render just
drops video frames and runs game frames in short catch-up bursts, capped
at 4 per host frame), Debug's render cost makes the picture stutter. The
"Platform Bootstrap" panel shows the measured game-clock rate.

The player-facing release is the `windows-dist` preset plus `cmake --install
build/windows-dist --config Release`, into `dist/SMAS-PC-Port/`: a portable
folder (`SMAS_PORTABLE`: runtime files beside the exe, not in the working
directory) holding only the two apps, their DLLs and the licence files.
What ships and why: [docs/RELEASE.md](docs/RELEASE.md). Nothing the game
reads at run time may live under `Source/` or `docs/`.

`build/` is gitignored — CMake caches absolute paths, so **always delete
`build/` after moving or renaming the repo folder** and reconfigure from
scratch. vcpkg's own installed-packages tree also lives under
`ThirdParty/vcpkg/installed` (gitignored) and needs to be rebuilt too after a
move (the `cmake --preset` step above does this automatically, just takes a
few minutes to compile SDL3/imgui from source the first time).

## Status

Past Milestone 0 (platform bootstrap) as of 2026-09-16: libSoup's PPU/Bus/
Input/HDMA/APU are substantially built (see "Repo layout" above), four
SMB1 asset-extraction tools exist, and `Games::SMAS::Boot` has the real
SMAS-shell boot sequence's top-level structure translated. As of
2026-09-18, the entire splash-screen/title-screen/game-select/erase-file-menu
*code* path (`GameMode00`-`06`) is translated at the state-machine level --
see the `smas_finish_game_select_plan` memory note for the full rundown of
what landed in that pass (following the user's own "finish the logic before
chasing visual accuracy" framing) and what's deliberately still deferred
(a family of pure-rendering leaves, and `GameMode00`'s idle-chatter
animations). Still missing before anything is actually playable: those
deferred rendering leaves, all SMB1/SMBLL/SMB2U/SMB3 game code
(`GameMode07`-`09` hand off into this, also unstarted), the rest of the
resource-pack/mod format, and the UI layer. As of 2026-09-17
`Source/Platform/main.cpp` has a real fixed-timestep game loop (60.0988
Hz, lockstep audio), the shell's audio is live end-to-end through the
real engine on `Snes_Spc`, the asset pipeline is the in-app ROM import
(`Source/Assets/`), and the SMB1 port has started: Phase 0 (general
DMA, sparse ROM, the shell handoff, `Cartridge`, the SMB1 skeleton) and
M1 (a level on screen, 2026-09-18, byte-exact against Mesen) are
done, and M2 (playable 1-1, no enemies) is **complete** as of
2026-09-18: M2f's physics compare against the real cartridge in Mesen
is byte-exact over 300 frames of scripted input (one real bug found and
fixed -- `CODE_03B5A8` read `$078B` where the ROM reads `$0703`, which
made a skid decelerate too slowly after nine frames), and the
level-entry sequence is confirmed against the console too
(`Smb1PlayerProbe --entry` vs `smb1_level_entry_probe.lua`: identical
phase for phase, the only gaps being main-loop stalls the console has
and the port does not, and the preview screen's generic-timer-phase
length);
M3 (the sprite engine
and the full game loop) was planned in eight steps and **all eight are
done** as of 2026-09-18: the spine, the shared collision passes, the
draw engine, every enemy's behaviour and the bank-$05 drawing leaves,
the scenery sprites and Bowser, the score popup, the contact puff, the
two preview leaves, the underwater wobble and the top score, the
cutscene and game-over screen, the pause menu and the SRAM save,
2-player/hard mode (which needed no new code), and the sprite-aware
Mesen compare. **M4 (fidelity) landed 2026-09-19** -- animated tiles,
the water surface and the real attract demos -- so SMB1 is faithfully
complete, and `CODE_04EE26` (Toad's per-world scenes) went in the same
day.

**Layer 2's hills (BG2) are fixed as of 2026-09-20**, along with the
water levels' missing background gradient and a power-up that ghosted
after leaving the camera. A rendering pass on
2026-09-20 fixed six real bugs found by playing the Release build --
Layer 3's cloud columns landing in BG1's tilemap (`CODE_048C77` falls
through, no `RTS`), the flagpole stall (the climb side-step read the
facing where the ROM's `LSR` shifts the held direction), the goal
object's dispatch shifted by one with `CODE_03D883` missing, OBJ sprites
in the second name table reading $1000 words too high (a real *libSoup*
bug, and the root cause of the garbled pause menu, score popups, coin
sparkle and bumped block), the IRQ vector being stolen back on every
`ReturnToShell` (which froze BG3's clouds after any attract demo), and
the power-up drawn 64 OAM entries low, under the player (the "invisible
power-ups"). Three more followed the same day: the water levels' missing
background gradient (HDMA armed on window 1's edge registers where the
ROM uses window 2's, so the colour window was empty and `CGWSEL $10`
suppressed colour math over the whole screen), the hills, and a power-up
that ghosted at the opposite edge of the screen after leaving the camera
(`CODE_03ED03` ends `JMP CODE_03F2AF` on both exits; the port just
returned, so the power-up's OAM tile-size bytes -- which carry X bit 8 --
were never written).

**The hills were a carry-flag bug, and nothing to do with Layer 2.**
`CODE_03AE2C`'s `SBC #$20` ran with the carry clear where the ROM's
`CMP #$20` always leaves it set, so `$073D` drained by 33 pixels per
column build instead of 32. That one pixel is cumulative, and
`CODE_049B35`'s `(lo + $20) & $F0` absorbs only 15 pixels of lateness --
past that the emitter starts two tile columns late and those two keep the
loader's `$1024` fill forever. One blank band per ~1024 pixels travelled.

**Read the method note in `docs/SMB1_RENDERING_PLAN.md` §R1 before
trusting any Layer 2 measurement.** `--l2check` reported this defect
clean five separate times; it matched columns by *content* against a
table of every Map16 column, and Layer 2 is full of duplicates, so a
column emitted in the wrong place matched something legitimate and
passed. It is now positional, and `SOUP_L2_EMIT=1` watches the producer
directly, which is the instrument to reach for first -- the scripted runs
scroll almost nowhere (22 emits over 3000 frames), so no VRAM-side check
could have caught it. See also the `smas_smb1_rendering_bugs` memory
note.

**A second play-testing pass the same day fixed thirteen more**, every
one of them reported by the user playing the Release build and every one
left with the six `--set` state traces byte-identical: a power-up that
fell into a hole and reappeared at the top of the screen, the missing
peace sign in the castle doorway, the player drawn over the pipe he rises
out of, a bonus-room pipe warping to a world visited earlier, Bullet Bill
launchers firing twice too often *and* turning up inside pipes, the
player's palette stuck black after a castle, Hammer Bros throwing far too
early, enemies falling through the floor, an invisible hitbox near a
Hammer Bro, Bowser's fire flying off the top-left corner and missing its
front tile, and the cannons' muzzle smoke at the far left and then on the
wrong side. Three of those were one root cause -- `CODE_039F3E`'s
level-load RAM wipe bounded pages 0-6 with the `LDY` that belongs to page
7 only, so the launcher's ring buffer and `$0254` were never cleared.
Two conclusions were retracted along the way, both from stopping at
"nothing writes this address"; the write-ups of all nineteen defects,
retractions included, are `docs/SMB1_RENDERING_PLAN.md` §R1-§R7.

**SMB1 is at release candidate 2 as of 2026-09-24.** Since RC1 (2026-09-20)
it has had 44 divergences from its listing fixed, found by auditing each
SMB1 file against `Routine_Macros_SMB1.asm` before porting the matching
SMBLL unit (every one with its asm evidence in `docs/SMB1_AUDIT_LOG.md`;
none showed on any trace, because none of the scripted runs reaches those
paths). It also moved onto bus WRAM (the WRAM migration: one home per RAM
byte, byte-identical on the 154-run whole-state gate). All of its saved
console logs were re-run after the migration: M3h and the stomp script
are IDENTICAL, and the power/damage/shell/Bowser scripts and the OAM
dump are IDENTICAL once the frame-counter phase is aligned
(`--start-frame`). The VRAM dump and the level-entry trace differ only
in the ways `Tools/Smb1PlayerProbe/README.md` documents. RC1's text, still
accurate for everything below:

**SMB1 became a release candidate on 2026-09-20.** The faithful port is
code-complete (Phase 0 through M4), byte-exact against the cartridge
everywhere a compare exists -- the pixel compare now closes at 224/224
scanlines, not 216 -- and plays start to finish; every defect reported
from playing the Release build is fixed. It is deliberately *not* called
complete. That word is being held until people other than the author have
played it, which waits on the whole project being ready for outside
testing. One known cosmetic item is still open: the level-preview
screen's enemy sprites are drawn into OAM correctly and then cleared
before the screen is shown (`SOUP_SMB1_PREVIEW=1` logs it; narrowed to a
`ResetSpriteOAM` running afterwards).

See the
`smas_smb1_phase0_infrastructure` / `smas_smb1_m1_level_on_screen` /
`smas_smb1_m2_level_engine` / `smas_smb1_m3_sprite_engine` memory notes
and the SMB1 plan. This repo was split off 2026-09-16
from an earlier working copy that had the disassembly checked out alongside
the port; that original copy's git history was never pushed anywhere and
isn't part of this repo's history — this repo starts fresh from Milestone 0.

## License

GPL-3.0-or-later, matching the upstream disassembly's license. Full
rationale, the scope caveat (the GPL covers this port's own work, not
Nintendo's underlying game), and the third-party component table are in
[NOTICES.md](NOTICES.md).

Practical rule when adding dependencies: **GPL-3.0-compatible only.** That
rules out GPL-2.0-only and LGPL-2.1-only components, and anything
proprietary. Record the new component's license in NOTICES.md's table.
