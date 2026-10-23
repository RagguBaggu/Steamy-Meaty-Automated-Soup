# Randomizer and Archipelago plan

Written 2026-09-27. This plan merges two sources:

- **The roadmap**: `docs/POST_VANILLA_ROADMAP.md` §1 (level randomizer), §2
  (enemy randomizer), §3 (guest players), §5 (Archipelago) and the
  foundations F1-F5, plus ARCHITECTURE.md's "Cross-game enhancements".
- **The user's spec of 2026-09-27**: three save modes switched with L/R on
  game select, a separate set of save files for each mode, a seed and its
  settings stored per game per file, the level- and enemy-randomizer
  options, the theme toggle, a random player character, and power-up state
  carried for every character.

Where the two disagree, this document wins, and the roadmap sections it
replaces now point here.

**The gate is open.** The roadmap was held until all four games were
ported faithfully. They now are: SMB1 is at RC2, SMBLL is an RC, SMB2U has
M0-M5, and SMB3 is at RC1. The SMB2U and SMB3 audit logs are thinner than
SMB1's. That only matters for the cross-game work (R4 onward), which leans
on those games' hook surfaces.

## 0. How the two plans compare

| Topic | Roadmap (2026-09-24) | User's spec (2026-09-27) | Merged |
|---|---|---|---|
| Where randomizer state lives | F3 open: SRAM (SMW's freed region) or a port-side file | Separate save files per mode | Port-side, in the mode's own files (§2, §3). SRAM stays byte-exact. SMW's region stays free. |
| Normal vs randomized saves | Not addressed | Three modes: Normal, Randomizer, Archipelago, switched with L/R | §2 |
| Seed and settings | Not addressed | Per game per file, frozen when generated | §3 |
| Level randomizer | Same game or across games; open questions on multi-exit levels and world-ending slots | Match their worlds / any world / other games, plus a theme toggle | §4. Theme data answers the world-ending question. |
| Enemy randomizer | Same game or across games; constraints on swimmers, progression enemies and the sprite budget | Own game or other games, each with a water toggle | §5. The water toggle turns the swimmer constraint into an option. |
| Player character | Guest players with native behaviour, the largest item on the roadmap | Random character in foreign levels, power-ups tracked per character | §6, in two stages: native characters first, guests later |
| Archipelago | Checks, check identity, client, APWorld | Its own save mode | §7. The roadmap's content is kept, and the mode decides generator ownership. |
| Graphics limits | Allowed in the enhancement path, via atlas and palettes | "We can load extra graphics files" | Yes. Every randomizer mode is enhancement path (§8). |

## 1. Principles

1. **Normal mode is the faithful path.** With the mode set to Normal, file
   names, file bytes, SRAM, WRAM and every probe trace stay exactly as they
   are today. The regression gate is `wram_gate.py` plus the SMB1/SMBLL
   traces and SMB3's oracles, run with the new code in place (§10).
2. **A randomized run is driven by its save record, never by the menu.**
   The settings in force when a seed was generated are stored with it. Game
   code reads the record. Changing the Randomizer menu afterwards only
   affects files generated after the change.
3. **WRAM is the game; everything else is ours.** Seeds, tables, character
   profiles and Archipelago state live in port-side structures. A hook
   rewrites a WRAM byte only where the game itself would write one (for
   example, the level ID before `LoadLevelHeader` reads it).
4. **Every hook defaults to the faithful routine.** With no record loaded,
   a hook is a no-op.
5. **Hardware limits are negotiable here.** The randomizer modes are the
   enhancement path. Extra OBJ tiles, extra palettes, extra graphics files
   and an extra composited layer are all allowed (§8). The graphics come
   from the user's own imported ROM through `AssetManifest`/`AssetStore`,
   as they always have.

## 2. Save modes

### 2.1 Files

Each mode has its own set of files. The mode name is a suffix, so the
Normal set keeps today's names. The existing files are lowercase, and the
new ones follow that convention, because non-Windows builds will be
case-sensitive:

| Mode | Vanilla stripe | EX block + randomizer record | Mode-owned global bytes |
|---|---|---|---|
| Normal | `fileN.sav` (unchanged) | `fileNex.sav` (unchanged) | `global.sav` (unchanged) |
| Randomizer | `fileNrand.sav` | `fileNexrand.sav` | `globalrand.sav` |
| Archipelago | `fileNap.sav` | `fileNexap.sav` | `globalap.sav` |

`global.sav` still holds the bytes every mode shares (§2.2). In Normal mode
it is byte-identical to today's. The other two modes' copies of the
mode-owned global bytes live in their own global files.

**Folders (2026-10-02):** each mode's files are in its own folder under
`Save/` -- `normal/`, `randomizer/`, `ap/<slot>/` (`ap/` itself with no
slot), `packs/<id>/` for Custom mode -- with `global.sav` alone at the
top. The names keep their suffixes. Saves from the earlier flat layout
are moved into their folders on the first load
(`SaveData::MigrateFlatLayout`).

### 2.2 What moves when the mode changes

SRAM holds exactly one mode's files at a time. A mode change moves:

- **The four file stripes** (`$0010-$048F`).
- **The four Enhanced Save blocks** (`$0800-$0BFF`), so Enhanced Save works
  in every mode, separately in each.
- **The mode-owned global bytes** (decided 2026-09-27). They go to
  `globalrand.sav`/`globalap.sav` in the other modes:
  - `$000E`/`$000F`: the current file and last-played game, so each mode
    reopens where the player left it. `$000F` doubles as SMB1's heart-eyes
    flag, which SMBLL's close-up reads.
  - `$0490-$049F`: the hard-mode table, one byte per file and game, read by
    game select and by `GameMode08`.
  - `$1FE0-$1FEF`: **the top scores, one set per mode.** SMB1's is at
    `$1FE0-$1FE5` and SMBLL's at `$1FE8-$1FED`. A randomized run can post
    scores a normal run cannot.
  - `$1FF8`/`$1FF9`: SMB1's hard-mode and world carry-over from
    `CODE_05EBAB`. This is run state.

  `SaveData` keeps the inactive modes' copies aside. `global.sav`'s slices
  of these ranges are always written from **Normal's** copy, never from
  live SRAM while another mode is active. Otherwise the once-a-second flush
  would write the randomized values into `global.sav`.
- **Stays shared:** the header, the validity words, the controller type,
  the demo bytes and the controller-plugged-in flags.

**A missing file must load as NEW, not as zeros.** An all-zero chunk passes
`VerifySaveDataIsValid`'s checksum (0 + 0 = 0), and a world byte of `$00`
means "world 1 in progress". So the first switch into Randomizer mode would
show every file as started. The loader has to fill a missing file from the
premade chunks (`Boot::RepairSaveFileChunk`), which is why the swap goes
through `Boot` and not only through `SaveData`. Deleting `file2.sav` by hand
probably triggers the same thing in Normal mode today. Worth a check while
in there.

### 2.3 The switcher on game select

- **Where:** `Boot::GameMode02_GameSelectScreen`, in the top-level branch
  where the D-pad slides the cartridge carousel (`Boot.cpp` ~1552). The
  same conditions apply: the wipe-in is done, no slide is running, and no
  file window is open or animating. The shoulders are unused on this
  screen; `kL`/`kR` appear nowhere in `Boot.cpp`. The "L/R/B/A buzz" in the
  NEW-file branch is the D-pad.
- **Cycle:** Normal → Randomizer → Archipelago → Normal. R steps forward and
  L steps back. The left hint names the previous mode and the right hint
  names the next one, as specified: Normal shows "L: ARCHIPELAGO" and
  "R: RANDOMIZER". Randomizer shows "L: NORMAL" and "R: ARCHIPELAGO".
- **What a press does:** flush the current mode (`SaveFrom`), load the new
  mode's files (§2.2), rerun `ReadGameSelectSaveTables`, play the carousel's
  coin sound, and store the mode in the CVar `gSaveMode` so the app boots
  into it next time.
- **The current mode is shown too** (decided 2026-09-27): a centred label
  such as "NORMAL", "RANDOMIZER" or "ARCHIPELAGO" between the two hints. A
  tinted window frame for the non-Normal modes is still optional.
- **How the text is drawn:** the game-select screen's text is pre-drawn
  word art ("FILE", "NEW"). There is no alphabet in its VRAM. The hints
  therefore go on a **port overlay layer**: glyphs stamped into the
  finished 256×224 frame between `ppu.RenderFrame` and the texture upload
  (`main.cpp:751`). VRAM, CGRAM, OAM and every register stay byte-exact.
  The text shows up in screenshots and `FrameCapture`, and sits on the SNES
  pixel grid. The glyphs are SMB1's own status-bar font, decoded from the
  imported assets, so they look native. The layer is drawn only while
  switching is allowed, so the wipe and the fades need no brightness
  handling. This layer is the seed of GuGFX's extra sprite source (§8).
- **The rest of the shell in a non-Normal mode:** the attract demos stay
  vanilla (`GameMode09` never reads a record). The erase menu (`GameMode04`)
  also clears that file's record for that game (§3). The Dev Tools Level
  Select uses slot numbers, so in Randomizer mode it launches whatever the
  slot maps to.

### 2.4 Enhancements in each mode

The Enhancements CVars apply in every mode, and Enhanced Save gets separate
EX data per mode automatically. Enhancements that change what a player can
reach, such as NES brick bounce, or a future one like the SMB3 map's level
re-entry, are snapshotted into a record's settings when it is generated
(§3.2). That keeps a seed's logic and its sharing code stable. Purely
cosmetic ones, and ones that only make the game more forgiving (Forgiving
Damage, Keep Extra Hearts), stay live and are not snapshotted.

Archipelago mode forces a few on, whatever the CVars say:
- Enhanced Save, for every game;
- SMB2's Bonus Chance Wagers (2026-10-03). Archipelago's coins can pile up
  to 99, which is 99 spins at one coin each. Before the first reel stops,
  Up and Down move coins onto the bet, and a spin's lives are multiplied by
  it, still capped at 99 (`Options::bonusWager`,
  `RandomizerCheck --only smb2wager`).

## 3. The randomizer record

### 3.1 Where it lives

A record exists for each **(file, game)** pair: a Randomizer file can have
SMB1 randomized and SMB3 not. It lives in the mode's EX file, after the
256-byte EX block, as tagged, length-prefixed, versioned chunks:

```
fileNexrand.sav:
  [000-0FF]  EX block (the SRAM $0800 + N*$100 image, as today)
  [100-...]  chunks: 'RHDR' file header (format version)
                     'RREC' x up to 4, one per randomized game
                     'CHKD' the file's checked locations (AP0, §9)
                     'APST' Archipelago state (AP mode only)
```

The format stays compatible with today's EX files: a 256-byte file is a
valid EX file with no records. When `SaveData` loads, the first 256 bytes go
to SRAM and the chunks go to a port-side `Randomizer::Store`. That store has
its own dirty flag, which the once-a-second flush in `main.cpp` checks
alongside the SRAM mirror.

### 3.2 What a record holds

- `generatorVersion`, `settingsVersion`.
- `seed`, 64-bit.
- `settings`: the canonical settings blob (§3.3), including the
  logic-relevant Enhancements snapshotted at generation.
- **The generated tables:** the level map (slot → content), the enemy map,
  and the character map. The tables are authoritative for the save. A
  later port version with a changed generator can never reshuffle a run in
  progress, because the save never regenerates.
- **Character profiles** (§6): the power-up state and extra per-character
  state for every character who can appear in this run.
- **Cross-game run state** (R4): which slot is suspended, if any, and the
  result protocol's in-flight state.

### 3.3 Seeds that mean the same thing every time

- **Canonical settings encoding.** Every option is a fixed-width field in
  a fixed order, and the whole encoding is versioned. Adding an option bumps
  `settingsVersion` and gives old versions a default for the new field.
- **Seed code.** A shareable string encodes `settingsVersion`, the settings
  and the seed, with a check digit, in the style of
  `SMAS-R1-7KQ4-XM2P-...`. Pasting one sets both the settings and the seed
  for a new file.
- **Generation** is `f(generatorVersion, game, settings, seed)`. The PRNG is
  SplitMix64 seeding xoshiro256**, both written in-house. Bounded draws use
  our own rejection sampling. **Never use `std::*_distribution`:** their
  output differs between standard libraries, so the same seed would shuffle
  differently on MSVC and on libstdc++. Every game's generator draws from
  its own stream (the seed hashed with the game ID), so turning on SMB3's
  randomizer never changes SMB1's shuffle from the same seed.
- **A seed hash for display:** a few glyphs derived from the generated
  tables, so two players can confirm they have the same seed.
- The same seed code reproduces the same tables on the same
  `generatorVersion`. The Randomizer page shows a file's version next to its
  seed code.

### 3.4 Starting a new randomized file

*Superseded 2026-09-28 by the seed panel (§9, "The seed panel"): seeds are
made in the Randomizer menu, for a chosen file slot, and a Randomizer-mode
start with no seed shows a notice pointing there. The original design, kept
for the record:*

Press Start on a NEW file in Randomizer mode. Before
`GameSelectConfirmFile`, a modal over the paused game offers:

- **Random seed:** uses the Randomizer menu's current settings for that game.
- **Enter seed code**
- **Cancel**

The record is generated, written and flushed, and the launch then continues
as normal. A started file that has no record, such as a hand-copied file,
gets the same modal. Archipelago mode shows the connect dialog here instead
(§7).

The Randomizer menu page gets per-game tabs, like Enhancements. Each tab
has the settings used for *new* files, plus a read-only panel for the
current file showing its seed code, its seed hash, its generator version
and the settings it was generated with. The placeholder text in
`Source/UI/Sections/Randomizer.cpp` goes: it still says the state will live
in SMW's SRAM.

## 4. Level randomizer

### 4.1 Options

A single choice:

1. **Levels match their worlds.** Shuffle within each world.
2. **Levels from any world.** Shuffle across the game.
3. **Levels from other games.** The pool is all four games.

Plus a toggle, **Match themes**, which applies to option 3.

**Games in the run** (the user's plan, stated 2026-09-27). A randomized file
chooses which of the four games take part, for example SMB1, SMB2 and SMB3
without The Lost Levels. An excluded game is out of the run entirely:
- its levels are in no game's pool;
- its own slots are not shuffled;
- its Archipelago checks are not locations: the APWorld leaves them out,
  and the port does not report them.

Because the choice is file-wide, option 3 is one shuffle for the whole file,
not one per game. The chosen games' records are generated together from one
seed, over one pool of all their levels, so each level appears exactly once
across the run. The boss rule and Match themes apply within that pool.
Options 1 and 2 stay per game, among the chosen games.

A game left out was **refused on game select** (decided 2026-09-27): the
shell played its Wrong sound, and an ImGui notice said the file slot was
locked. *Superseded 2026-09-28 (§9, "The seed panel"): nothing is locked; a
slot's games outside its multi-game seed can each have a single-game seed.*

**The boss rule** (decided 2026-09-27, "at least for now"): in every option,
boss-ending levels trade only with other boss-ending levels. The toggle
adds theme matching for everything else. The reason is that each game
advances its world from its boss exit:

- SMB1's axe leads to the cutscene and then `++currentWorld_`.
- SMB3's throne room does `Global_CurrentWorld+1`.
- SMB2U's world-end clear is another.

So a castle dealt into a 1-2 slot would skip the rest of the world, unless
a hook rewrites every game's end-of-world flow. With the boss rule the
hooks stay small. Lifting it later means adding a "continue to the next
slot" override to every boss exit. Keep the generator's boss constraint
behind one switch so that stays possible.

**Any exit clears the slot** (decided 2026-09-27). A warp zone, SMB3's
secret exit and the normal goal all count as `cleared` for the slot they
were entered from. For SMB1/SMBLL warp zones, the warp's own jump in world
still happens, mapped onto slots as in §4.3. For Archipelago, a level has
one clear check however it is left, which keeps multi-exit levels from
multiplying checks and logic.

### 4.2 The slot/content model

- A **slot** is a position in the host game's own progression: SMB1 world
  3, level 2; SMB3 world 2, map panel 5. The host keeps its counters, map,
  locks and world advance exactly as vanilla.
- **Content** is what loads when the player enters a slot. The level table
  maps each slot to its content.
- **Links follow content.** A pipe, vine or warp inside a level leads where
  that level's own pipe leads: the bonus room belongs to the level, not to
  the slot. Exits out of the level (flagpole, axe, level-end pipe) go back
  to the slot's progression.
- **The level catalogue** is one table of every level in all four games:
  its game, ID, theme (`overworld`, `underground`, `underwater`, `sky`,
  `athletic`, `castle`/`fortress`/`airship`, `bonus`), end type (`goal`,
  `boss`), its exits (warp zones, SMB3's secret exits), and any ability it
  needs (swimming, climbing, SMB2U's pick-up). It is built from the probes'
  every-level sweeps and hand-tagged themes. It is data, in the repo, and
  generated where possible.

### 4.3 Hooks for the same game (R2)

| Game | Level substitution | Progression that stays the slot's | Notes |
|---|---|---|---|
| SMB1 | Rewrite `$0750` in `LoadLevelID` (`GameModes.cpp:689`), before `LoadLevelHeader` (:702) reads it | `PlayerState05_LevelEndWalk` (`Player.cpp:460`), `Cutscene_Finish` (`Cutscene.cpp:786`), `StartNextLevelAfterDeath` (:529) | `ApplySublevelChangeEntry` (`Sprites.cpp:331`) rewrites `$0750` only when the entry's world matches the *current world*. A moved level carries entries tagged with its home world, so the check has to use the content's world. Warp zones (`EnterPipeDownwards`, `Collision.cpp:362`) set `currentWorld_` directly, so each warp destination maps to a slot. |
| SMBLL | Same routines: `LoadLevelID` `GameModes.cpp:1569`, `LoadLevelHeader` :1618 | `AdvanceToNextLevel` (`Player.cpp:518`), `AdvanceToNextWorld` (`Cutscene.cpp:748`) | As SMB1, plus the world 9 → A rollover and the wind, which is an area flag and so travels with the content. |
| SMB2U | The level/sublevel bytes `$0533`/`$0534` before `LoadLevel_CODE_1181A8` (`LevelEntry.cpp:306`). A level carries all of its sublevels. | `LevelCleared_CODE_118DF9` (~:1515) and `Destination_CODE_14E30F` (:2122) | Destinations inside the level stay the level's own. Only the level-clear path's "next level" maps to a slot. 7-2 (the ending) stays put. |
| SMB3 | After `CODE_29BF84` in `LevelFromMap_CODE_208691` (`LevelEntry.cpp:325`). `DebugForceLevel(level, sprites, tileset)` (`Game.h:180`) is already this override. | The map is untouched: `ReturnToMap_CODE_2090BF`, `ThroneRoom_CODE_208FC2`. | Only action panels are shuffled. Toad houses, spade panels, map Hammer Bros and the canoe are not. Fortresses clear their own map locks, which the boss rule keeps sane. Pipe exits (`LevelEngineExit.cpp`) carry sublevel pointers that belong to the content. |

**Beatability.** A seed is valid only if a per-game solver can walk it with
the catalogue: world order, warp zones, SMB3's locks, pipes, canoe and
bridges. The generator rerolls a seed that fails. SMB3's map is where this
matters most.

### 4.4 Levels from other games (R4)

Each level runs under its own game's engine. The host hands off at a clean
point, where it is about to enter a level. The guest game is launched
straight into the content level, the same way `DebugLaunch*` does. When the
guest's level ends, the result goes back to the host as the outcome of the
slot:

- `cleared`
- `cleared-boss`
- `died`
- `game-over`
- `quit`

**Saving (2026-10-02, a tester's report).** The host saves itself, as its
pause menu's SAVE would, just before it hands off
(`Games::SaveBeforeForeignLevel`, `Games/Common/Foreign.h`). While the
detour runs, the app writes the host's save memory from the snapshot to
disk, never the guest's (`Cartridge::PersistentSram`). A save made inside
the guest level writes only the guest game's own file, which the detour
drops. So saving there, or quitting from there, keeps the run as it stood
when the level began. `RandomizerCheck --only smb3host` drives SMB2's
SAVE & QUIT from an SMB3 run.

This needs roadmap F1 in full:

- **A WRAM instance for each game**, mapped into `$7E0000-$7FFFFF` through
  the one pointer the WRAM migration left.
- **Suspend and resume.** For SMB2U and SMB3 the host's `Game` object and
  its fiber stay alive and suspended, because a fiber stack cannot be
  snapshotted.
- **APU state.** The guest uploads its own music bank, so the host must
  re-upload its bank on resume. Its normal return path assumes the bank is
  still resident.
- **Graphics.** The host redraws VRAM and CGRAM from its own resume path.
  SMB3's return to the map already does this.

**Lives are the host's** (decided 2026-09-27). A guest death returns `died`,
and the host takes the life, along with its own game over when the lives
run out. The guest is launched with a life count high enough that its own
game over can never fire. The guest's score is discarded.

**Match themes** with option 3: the host's SMB1 1-4 slot (castle) draws from
the castle/fortress/airship pool, for example SMB3's 1-Fortress. The
fortress's `cleared-boss` result then runs SMB1's own castle-clear flow for
the slot, with the Toad cutscene and the next world.

**How it is built** (decided while starting R4, 2026-09-27). F1's "a WRAM
instance for each game" became **machine snapshots**. The host is frozen
between frames and never runs while the guest plays, so the host needs its
machine back afterwards, not a memory of its own. Its module (and, for
SMB2U/SMB3, its fiber) is simply left alone.

- `Soup::Bus::TakeSnapshot`/`RestoreSnapshot` capture WRAM, SRAM and the
  bus's registers. Every component attached to the bus registers its own
  save and restore in `AttachToBus`: the whole PPU, HDMA's channels, the IRQ
  timer, the APU ports and the sound engine.
  - `ISongProvider::SaveState`: `SpcSongProvider` copies the `Snes_Spc`
    object's bytes and restores them into the same object. Its pointers
    point only into itself, and the vendored core has no `copy_state`.
- Restoring SRAM throws away anything the guest saved, so a guest never
  changes the file's progress in its own game.
- `Cartridge::BeginDetour(guest, world, level)` takes the snapshot, then
  starts the guest from a fresh module. `Boot::PrepareDetourLaunch` gets it
  ready the way game select would:
  - WRAM wiped as the shell's reset wipes it;
  - the sound engine power-cycled, the main samples, and the guest's music
    bank (GameMode07), with the engine given time between uploads;
  - GameMode08's WRAM set-up and `$7FFB00` save buffer from the current
    file.
- `EndDetour` drops the guest's module, restores the snapshot and resets
  the IRQ's fiber mode for the host.
- Two lessons from getting SMB3 to start as a guest:
  - A busy engine never sees port 1 change, so the music-bank upload fails
    without the power-cycle first.
  - A game reached from game select never sees another game's bank `$7E`,
    and SMB3's start depends on that.

**Units:**

1. **The detour** (done). `RandomizerCheck --only detour`:
   - SMB3 1-1 leaves for SMB1 for 600 frames and comes back.
   - SMB1 1-1 leaves for SMB3 (to its map) and comes back.
   - In both, the host is the same machine as a run that never left, in
     WRAM, VRAM, CGRAM, OAM and audio, on all 300 frames after.
2. **Guests start in the content level** (done for all four,
   2026-09-27). `Games::ForeignStart` gives the world and level (and SMB3's
   map panel). `Cartridge::BeginDetour` starts the guest with it:
   - **SMB1 and The Lost Levels:** after `Init`, the title's first-state
     RAM set-up, then `TitleScreen_StartGame`, which reads the save buffer
     `PrepareDetourLaunch` filled. The next frames are the level's own
     "WORLD x-y" preview.
   - **SMB2U:** `Entry::ForeignLevel`. After the reset, what the character
     select leaves behind (the character's data, `CODE_1189EC`'s set-up,
     the preview graphics streamed one chunk a VBlank, Mode 1), then the
     preview and the level.
   - **SMB3:** `Entry::ForeignLevel`. The title's graphics (only the title
     uploads the status bar's), the new game's state, then the map loaded
     with the screen dark. The player is put on the panel after the load,
     which otherwise restores the last position. Then the tile under the
     player, and `CODE_208516`'s way into a level. SMB3's own "MARIO
     START!" card may show while its music uploads.
   Each guest's own level shuffle is off: a guest plays the level it is
   given. The character is the game's first until unit 6.
3. **Guests end with a result** (done for all four). The first way out of
   the level is the result, and the game does no more of its own; fiber
   games park the fiber. `Cartridge` takes it after the guest's frame and
   ends the detour.
   - **SMB1/SMBLL:**
     - the flagpole walk's end, or a warp pipe: `cleared`;
     - a castle once the bridge has fallen (the cutscene leaves state
       `$00`): `cleared-boss`;
     - `PlayerState06`, before the life is taken: `died`;
     - any way back to the shell: `quit`.
   - **SMB2U:** `CODE_118B8D`, which every exit reaches. A death is
     `died`; a clear or a warp jar is `cleared`, or `cleared-boss` for a
     world's last level, 7-2's before the ending.
   - **SMB3:** `CODE_208F7C`, before the throne room, the ending or the
     map. `$0713` means `died`; otherwise `cleared`, or `cleared-boss` for
     a world's airship.
   - Checks are reported by the guest in its own terms (the content's).
   - Tested (`RandomizerCheck --only detour`):
     - each guest reaches its level (SMB1 and The Lost Levels through
       their preview with the title never running, SMB3 with its map
       engine never running and the right level data);
     - every way out, staged by the RAM the game reads, gives its result;
     - the host is running again afterwards.
4. **Hosts hand off and take the result** (done for all four,
   2026-09-27). A level-map entry naming another game's level is
   `Randomizer::ForeignContent(game, index)`: bit 15, the game, and its
   index in `Levels(game)`. `ForeignRequestFor` turns it into the request.
   The host's frame posts `TakeForeignRequest`, `Cartridge` runs the detour,
   and the result comes back through `SetForeignResult` where the host
   asked. The host then moves on the way its own end of that kind would:
   - **SMB1/SMBLL**, at the level preview's first step:
     - `cleared` runs the flagpole walk's tail (SMBLL's `AdvanceToNextLevel`
       with its 9-4 roll-over);
     - `cleared-boss` runs the cutscene's world advance without the
       cutscene. The final castles (SMB1's world 8, SMBLL's 8-4 and D-4) play
       Peach's cutscene instead, with SMBLL's `$0EC4` set as those castles
       would;
     - `died` runs `PlayerState06`'s life loss, then a game over or the slot
       again.
   - **SMB2U:** the preview notes the slot, then the level loop plays the
     foreign level in place of the sublevel and its main loop. It waits on
     the fiber and leaves through `CODE_118B8D` with the matching exit
     action: 3 for a clear, so the bonus chance and the next slot or world
     follow; 1 or 2 for a death, with the life taken as `PlayerState07`
     does.
   - **SMB3:** after `CODE_29BF84`'s pick, the host waits on the fiber and
     returns to `CODE_208F76` with `$0713` set as the result says. The map
     does the rest: the panel is cleared (a fortress's lock breaks by
     panel), and an airship's `cleared-boss` sets the wand (`$073D`) so the
     throne room follows. The slot lookup is `RandoSlotBeingEntered`,
     shared with the level shuffle.
   - A host reports no check for the slot: the guest reported its own
     level's.
   - Tested (`--only detour`):
     - SMB1 and The Lost Levels hosting SMB3 1-1 and World 1's airship: 1-2
       after a clear, world 2 after the airship, a life and the slot again
       after a death;
     - SMB2U hosting SMB3 1-1: through its own exit to slot 1-2, or a life
       and the slot again;
     - SMB3 hosting SMB1 1-1: back on its map with the panel cleared, or a
       life lost.
5. **The generator's option 3** (done, 2026-09-27; generator version 10).
   - **Settings version 3 is a run blob:** the games mask, then each
     included game's three-byte settings. Every record of the run keeps
     the whole blob; `DecodeSettingsForGame` reads its part, and
     `RunGames` gives the mask.
   - **`GenerateRun`:** each game's own shuffles come from its own stream,
     exactly as its version 2 settings alone would give. Then one shared
     stream deals the pool of every game set to "levels from other games",
     by kind (and by theme when all of them have Match themes on). Each
     level is dealt once. A Lost Levels world the run never plays is left
     out.
   - **The app:** a NEW file with no records generates the whole run (the
     Randomizer page's new "Games in the run" checkboxes, `gRandomizer.RunGames`)
     and puts every record at once. A run's seed code carries all of it. A
     file with records from before runs keeps them, and a new game there
     gets its own record. Erasing any game of a run erases the whole run.
     Match themes is enabled with levels from other games.
   - **The lock:** `Boot::Options::randomizerBlockedMask` marked the games a
     file's run left out. Starting one played Wrong (`$2A`) and was reported
     (`TakeBlockedChunk`) for the "File locked" notice. *Removed 2026-09-28
     with the seed panel (§9).*
   - **Tested** (`RandomizerCheck --only run`):
     - all 185 levels are dealt exactly once, 120 of them to another game's
       slot, with kinds kept and themes kept when asked;
     - the run is the same for the same seed, and `Generate(game, 3)` is
       its record;
     - a run without The Lost Levels has none of its levels, and worlds 1-8
       leave 9-D alone;
     - a mixed run leaves the same-game modes as they were;
     - a run's seed code round-trips;
     - a generated run plays: seed 1's SMB1 slot 1-1 holds a Lost Levels
       level, and starting SMB1 detours into it;
     - a locked file refuses the start and launches nothing.
   - **Not yet:**
     - Archipelago mode's games in the run (its settings will come from
       `slot_data`, AP1).
     - A beatability solver. The kinds rule already keeps every host's
       world order and boss exits whole: a fortress panel only ever holds a
       fortress.

   The original breakdown of this unit, with Match themes and the games in
   the run:
   - a file-wide "Games in the run" setting, with the chosen games'
     records generated together over one shared pool (each level once),
     and `levelMap` entries naming another game's level (`0x8000 | game <<
     12 | index`);
   - the boss rule kept, and the Randomizer page's option enabled;
   - checks for a foreign level keyed on its content, as already. An
     excluded game's checks are neither reported nor exported to the
     APWorld's run;
   - a solver pass so the host's progression still completes.
6. **Native characters and profiles** (§6).

## 5. Enemy randomizer

### 5.1 Options

A single choice, each with a toggle **Water enemies anywhere**:

1. **Enemies from this game only**
2. **Enemies from all games**

With the toggle off, swimmers stay in water areas and walkers stay out of
them. With it on, both restrictions are lifted.

### 5.2 Hooks and constraints (R3)

Substitution happens on the level's sprite list, per entry, when the list
is read:

| Game | Hook |
|---|---|
| SMB1 | In `SpawnFromSpriteList` at `id = second & 0x3F` (`Sprites.cpp` ~302). The hard-mode Goomba→Buzzy swap at ~308 is the precedent. |
| SMBLL | `SpawnFromSpriteList` (`Sprites.cpp:195`) |
| SMB2U | Rewrite the WRAM copy at `$1B00` right after `BufferSpriteListData` (`Sprites.cpp:5755`) |
| SMB3 | Rewrite the WRAM copy (3-byte entries) right after `BufferSpriteListData` (`LevelEntry.cpp:1498`) |

In each case the substitution is a pure function of (level, entry index,
original ID), taken from the record's enemy map. The same level therefore
spawns the same enemies every visit.

The enemy catalogue classifies every sprite ID in each game:

- `walker`, `flyer`, `swimmer`, `stationary`
- `generator`
- `boss`: never shuffled
- `progression`: never shuffled
- `scenery`: never shuffled. Platforms, springboards, flagpoles, pipes'
  Piranha exits.

`progression` covers what a level cannot be finished without:

- **SMB2U:** anything a boss fight needs (Birdo's eggs, Mouser's bombs,
  Clawgrip's rocks), plus rideable carriers such as Pidgit's carpet,
  Albatoss and Autobomb.
- **SMB3:** the Kuribo's shoe Goomba, and anything that holds a key or a
  P-switch.

The generator keeps each screen's slot budget: large enemies such as the
Hammer Bros take more slots.

**Graphics are the real cost.** Even in the same game, an enemy's tiles are
not always resident. SMB1's tilesets differ per area type, and SMB3 loads
sprite graphics per level. With limits relaxed (§8), a substituted enemy's
tiles and palette load into an **extended OBJ area** outside the SNES's
512 tiles and 8 palettes, instead of evicting the host's. That is the first
real use of the atlas described in ARCHITECTURE.md.

### 5.3 Other games' enemies (R5)

*Started 2026-09-27; see R5's status in §9.*

These are guest enemies: the enemy's own translated code runs against a
small guest memory through an adapter, as in ARCHITECTURE.md mode 1. Many
enemies depend on their own engine, like SMB2U's carry-and-throw and SMB3's
slopes, so each one is decided separately. The catalogue marks which
enemies are guest-capable, and option 2 only draws from those. That lets it
ship early and grow.

## 6. Player characters

**The user's decisions (2026-09-28):**
- **Per-character profiles:** each game's character keeps his own power-up
  (SMB1 Mario is small until he finds a mushroom in an SMB1 level, whatever
  SMB3 Mario has).
- **Without the Mario randomizer**, every level is played by its own game's
  Mario -- a level from another game too -- unless the new **"Always play
  as"** option names a character (SMB1 Mario ... SMB3 Luigi).
- **"Always play as" is that character himself in every level** (corrected
  by the user the same day): with SMB3 Mario chosen, an SMB1 level and an
  SMB2 level are both played as SMB3 Mario, with SMB3's moves and power-ups.
  That is guest players, R6, so the option is greyed out on the panel and
  refused in a seed code until R6 builds it. (Unit 6 first built it as each
  game's own version of the character; `SlotCharacter` still resolves it
  that way, for R6 to replace.)
- **With the Mario randomizer**, every level slot -- a game's own levels
  too -- gets a character of its level's own game, fixed by the seed; SMB2's
  character select is skipped for it.

**Unit 6 (done 2026-09-28):**
- **6a** the roster (`Randomizer/Characters.h`), the setting
  (`GameSettings::playAs`, in the third settings byte's reserved bits: an
  older blob is 0, an older build refuses a newer one), the seed's per-slot
  characters (`Record::characterMap`, dealt last on a stream of their own,
  generator version 11), who plays a slot (`SlotCharacter`,
  `SlotCharacters`) and the profiles (`Record::profiles` layout 1: a power-up
  byte per character of the record's game, `Store::PowerUp`/`SetPowerUp`).
- **6b** a detour carries a `ForeignPlayer` (the character, 0 Mario 1 Luigi
  2 Toad 3 Peach, and his power-up). The host's request names its slot;
  Cartridge asks the app's `ForeignPlayerSource` who plays it, and as the
  detour ends reads the guest's `ForeignPlayerNow` (small after a death) for
  the profile. SMB1/SMBLL set `$0753`/`$0EC2` before the title's Start
  uploads the pose, then `$0756`/`$0754`; SMB2U sets `$8F` (its numbering: 0
  Mario, 1 Peach, 2 Toad, 3 Luigi); SMB3 sets `$0726` and his own lives, map
  position and `$0747+p`.
- **6c** a game's own levels, in a randomized file
  (`Options::characterProfiles`, `slotCharacters`, `powerUps`, from
  `UI::ActiveCharacters`): SMB1/SMBLL switch `$0753`/`$0EC2` and the
  power-up at `Level_State00` (not in a two-player game), the outgoing
  character's power-up reported (`TakeProfileReports`, which Cartridge
  collects every frame and before a game is left) and the session's first
  level loading the profile; a one-player Luigi reads pad 1 and SMB1's
  status bar names him. SMB2U's select picks the slot's character at once
  (the choice and the raised-hand pause skipped; the curtain still closes).
  SMB3 keeps the map player 1's: a Luigi slot is Luigi's looks
  (`RegisterMachine::lookCharacter`, `LdaLook`/`LdyLook` in the player
  graphics, palette, status-bar letter and loading card) and his profile's
  power-up in `$0747` for the level, player 1's put back at `CODE_208F7C`.
  The loading card before a Luigi slot still says MARIO: it is drawn before
  the level is picked.
- **6d** the seed panel's "Mario randomizer" choice: each game's Mario, or
  random for every level; "always play as" is shown greyed, for R6.
- **Tested** (`RandomizerCheck`, CheckCharacters, `--only players`): the
  setting's encoding, the map (every slot its level's own game's character,
  all ten across a four-game run, the same for the same seed), `SlotCharacter`
  for each option, profiles saved and loaded; each guest game started as a
  chosen character with a power-up and handing it back (cleared, and small
  after a death), and a host's detour asking the app; each game's own first
  level as the "always play as" character with his profile's power-up, the
  Mario randomizer switching SMB1 from Mario to Luigi between slots with the
  hand-over reported, leaving the game saving the last, and SMB3's Luigi slot
  giving Mario his own power-up back on the map. `wram_gate.py` 154/154
  IDENTICAL, `Smb3Probe --check` and EnhancementsCheck pass.

**Option: Random character.** Each level's character is drawn from a pool
when the seed is generated (the character map in the record), so a slot
always gives the same character. It has two stages:

- **R4, native characters.** When a foreign level loads, the character is
  one of that level's own game's characters. SMB2U content can be any of
  its four characters, and SMBLL content can be Mario or Luigi. No guest
  code is needed.
- **R6, guest players.** Any character from any game, with native
  behaviour: roadmap §3 in full. That covers guest memory, collision
  questions sent to the host, the shared interaction actions, the camera
  rule for flyers, GuGFX, and a second SPC for the guest's sounds. The
  user's example (SMB3 Mario in a Lost Levels level) is this stage. It is
  the most expensive item in the plan. Its design is `docs/R6_GUEST_PLAYERS_PLAN.md`
  (2026-09-28, for the user's review).

**Character profiles** (in the record, for every character that can appear
in the run):

| Character | Profile |
|---|---|
| SMB1 / SMBLL Mario and Luigi | power-up (`$0756`/`$0754`) |
| SMB3 Mario and Luigi | power-up (`$00BB` in a level, `$0747+p` on the map) |
| SMB2U's four | health upgrades (`$04C4`), current HP optional |

The host's own native character is still stored in the host's RAM, as
vanilla. Profiles hold everyone else's. A profile is written into the guest
game's RAM when a level starts, and read back when it ends: a win keeps the
power-up, and a death resets it the way that game resets it.

A profile can also only unlock what its own game has. An SMB1 Mario never
holds a tanooki suit. The optional translation table in roadmap §3.4 (a host
pickup's effect on a guest) belongs to R6.

## 7. Archipelago

This keeps roadmap §5 (checks, check identity keyed on the original
location, items written at a clean point, the check count from an
every-level sweep, client and APWorld) and adds the following.

- **Archipelago mode is its own save set** (§2), and the record carries an
  `APST` chunk: server, slot name, the room's seed name, the received-item
  index, and a local bitset of locations checked.
- **The APWorld generates.** In Archipelago mode the multiworld's generator
  places items with logic that knows the level and enemy shuffle. The
  shuffle tables therefore come from `slot_data`, and the port applies
  them, never regenerating. The options exposed in the APWorld's YAML are
  the §4-§6 options, as each lands. Keep one catalogue (the level, enemy and
  check data) as JSON that both the C++ generator and the APWorld read, so
  the two never disagree about what a level is.
- **Reconnecting** checks the room seed name against the record. Connecting
  a file to a different multiworld is refused.
- **Client:** built in. `apclientpp` (MIT) with its websocket, asio, JSON
  and OpenSSL dependencies is the obvious candidate. All of those licences
  are GPL-3.0-compatible on paper, and **each must be verified and recorded
  in NOTICES.md** before it is added. The Network tab holds the connection
  UI.
- **Items:** levels or worlds unlocked (with level shuffle, access *is* the
  progression), power-ups and character profile upgrades, lives, SMB3
  inventory items, and characters when the character option is on.
  **Checks:** level clears, boss clears, and later coins and ? blocks
  keyed on (game, level, sublevel, tile). DeathLink fits naturally on the
  result protocol's `died`.

## 8. The graphics and hardware ceiling

The user's standing permission (2026-09-19, restated 2026-09-27) covers all
of this in the randomizer modes. Build it as general `Soup::PPU` features,
not SMAS-specific ones, because libSoup is meant to ship on its own. Each
feature is off in Normal mode:

1. **The port overlay layer** (R0): glyph stamping into the finished frame.
2. **An extended OBJ area** (R3): extra OBJ tile banks beyond the 9-bit
   index, and extra OBJ palettes, fed by per-enemy assets from the manifest.
   *Built 2026-09-27 as GuGFX's guest banks* (R3's status in §9): a whole
   VRAM image and OBJ colours per bank, chosen per OAM entry by a tag.
   It is addressed through the atlas, where the faithful path is the
   identity mapping. The house rule that every tile and palette literal
   lives in a named table is what makes this a remap rather than a rewrite.
3. **GuGFX's composited sprite source** (R6): guests drawn outside OAM,
   honouring BG priority and colour math.
4. **Raised per-scanline limits:** a labelled CVar each, as ARCHITECTURE.md
   requires.

## 9. Milestones

| # | What | Depends on | Delivers |
|---|---|---|---|
| **R0** | Save modes | nothing | `SaveData(mode)` with the per-mode global files, the swap through `Boot`, NEW-filling of missing files, the L/R switcher, the current-mode label and the port overlay layer, `gSaveMode`. Randomizer and Archipelago modes play vanilla, in separate files with separate top scores. |
| **R1** | Records and seeds | R0 | `Randomizer::Store`, EX-file chunks, canonical settings, seed codes, the PRNG, the new-file modal, the erase hook, the Randomizer page. The generator emits identity tables. |
| **R2** | Same-game level randomizer | R1 | The level catalogue, options 1-2 plus themes and the boss rule, the four hook sets in §4.3, the solver. Per game, in the order SMB1, SMBLL, SMB2U, SMB3. |
| **R3** | Same-game enemy randomizer | R1, atlas and extended OBJ (§8.2) | The enemy catalogue, option 1 with the water toggle, the four hooks in §5.2. |
| **AP0** | The check catalogue | R1 | An every-level sweep and pickup/bump hooks that record checks locally. *Done 2026-09-27: level clears, SMB3's Toad house chests (white and secret houses too) and Hammer Bros, every coin and item block, SMB2U's grass.* |
| **AP1** | Client, APWorld, items | AP0, R2 | Archipelago mode end to end with same-game shuffles. |
| **R4** | Levels from other games | F1 (§4.4), R2 | Option 3 plus themes, the result protocol, native characters, character profiles. *Done 2026-09-28: units 1-5 (the detour; all four games as guests and hosts; runs and option 3 in the generator) and unit 6 (native characters, profiles, the Mario randomizer and "always play as", §6).* |
| **R5** | Enemies from other games | R3, guest-enemy adapter | Option 2, one enemy at a time. |
| **R6** | Guest players | R4, GuGFX (§8.3) | The full random-character option. |

R0 and R1 are small and self-contained, and together they settle the whole
save question. Start there.

### Status

**R0 and R1 are done (2026-09-27).** The code:

- `Source/Randomizer/`: `Rng.h`, `Settings` (the canonical encoding and
  seed codes), `Record` (records and the per-mode `Store` with its chunk
  format) and `Generator`. `kGeneratorVersion` is 1, which emits identity
  tables.
- `Games::SMAS::SaveData`: the three modes, `SwitchMode`, the NEW-filling
  and the kept-aside Normal bytes.
- `Games::SMAS::Boot`: the switcher and the record and erase requests, all
  gated on `Options::saveModeSwitcher`, which only the app sets.
- `Games::SMAS::SaveModeOverlay`: the text.
- `UI/SaveModes.cpp`: carrying out the requests, and the "New randomized
  game" prompt (A/Start: random seed; B: back; or paste a seed code).
- The Randomizer page: per-game settings for new files (greyed until R2)
  and the mode's records with their seed codes and hashes.

`Tools/RandomizerCheck` checks all of it headlessly. The seed pipeline is
checked against golden values from an independent Python model. Normal's
files come back byte for byte after a trip through the other two modes.
The last group covers the switcher, the prompt, a refusal and the erase
report. `--shots` renders game select in each mode.

Details that differ from §2:

- The mode label sits on the bottom eight lines, not in the top strip. The
  top strip only has room for the two hints, and one row higher the label
  collides with the cartridges' years.
- The hints read `L=RANDOMIZER`. SMB1's font has no `=`, so the overlay
  draws that one glyph itself, in the font's outlined style.
- A missing file now loads as NEW in Normal mode too. That only changes a
  hand-deleted `fileN.sav`, which used to come back as a started world-1
  file.

**R2 for SMB1 is done (2026-09-27).** `Randomizer/Catalog` lists SMB1's 32
levels (theme, boss). Generator v2 shuffles levels within their worlds or
from any world, and castles only trade with castles. The shuffle's golden
tables come from the Python model. `Source/Games/SMB1/Randomizer.cpp`
implements §4.2 by swapping the counters:

- While a level plays, `$075F`/`$075C`/`$0760` hold the content's own
  coordinates, so every world check inside it behaves as it does at home:
  the maze loops, Bowser, the bonus rooms' exits, the checkpoints and the
  5-3-onward enemies.
- The slot goes back into the counters at the flagpole, the axe, a warp,
  a game over and a save.
- `LoadLevelID` translates a slot into its content. It only arms once a
  game starts, so the title's 1-1 is never shuffled.
- The "WORLD x-y" text shows the slot.
- In a two-player game, each player's slot swaps along with the counters.

`RandomizerCheck` runs a shuffled SMB1 start. The status bar shows the
slot. A death restarts the content, SAVE records the slot, and the
flagpole moves to the next slot, which begins at its content's intro. The
whole-state gate (`wram_gate.py --probe <current> --only smb1`) is
IDENTICAL on all 60 runs with the shuffle off. Not exercised at runtime:
the axe and warp hooks (read against the code only).

**R2 for The Lost Levels is done (2026-09-27)**, with a setting of its own,
**Worlds played** (the user's three options):

- **Worlds 1-8:** the 8-4 ending closes the game the way D-4's does
  (`EndingPauseMenuInitialize` skips its move to world 9, so `$1680` stays
  1 and the ending's menu hands back to the shell). Only 1-8 shuffle.
- **Worlds 1-9, then A-D:** world 9 is always open, because the two readers
  of `NoWorld9Flag` ignore it. Levels from any world shuffle as two pools,
  1-9 and A-D.
- **Worlds 1-D together:** world 9 is always open, and there is one pool.

The setting applies with or without the shuffle. It lives in settings
version 2 (a third byte); version-1 records keep the cartridge's rules.

`Source/Games/SMBLL/Randomizer.cpp` is SMB1's scheme plus one addition:
hard mode (`$07FB`/`$076A`) travels with the content. Worlds A-D reuse
worlds 1-4's areas, and the flag is what makes them A-D: their objects,
their sublevel entries and their enemies. The run's own flags come back
at each exit.

9-3 is not a boss, although its area is a castle. World 9 only rolls over
to A after 9-4's flag (`CODE_0DB0B0`), so 9-3 cannot end at an axe.

Generator v3 covers both games (the SMB1 goldens moved with the version).
`RandomizerCheck` covers:
- A-1 dealt into slot 1-1: world A's counters, hard mode on, "WORLD 1-1"
  shown, SAVE records world 1;
- the flagpole into 9-2, with hard mode off again.

`wram_gate.py --probe <current>` is IDENTICAL on all 154 SMB1 and SMBLL
runs with the shuffle off. Not exercised at runtime: the 8-4 ending under
"Worlds 1-8", and a warp with world 9 kept open.

**R2 for SMB2U is done (2026-09-27).** `Source/Games/SMB2U/Randomizer.cpp`
uses the same counter-swapping scheme. The counters are:

- `Level_CurrentLevel` (0-19);
- its world, which every graphics upload reads;
- `$0629`, which the Hawkmouth reads to know a boss level;
- the checkpoint, which a death reloads.

Where the swap happens:

- **In:** at the level preview (`CODE_118921`). Every way into a level
  passes through it: a new game, the next level, a new world, a warp, a
  continue.
- **Out:** at `CODE_118B8D` for a clear or a game over.
- **A clear** moves to slot + 1 rather than through the content's own exit.
- **A warp** takes its world from the content's, as at home, and treats
  that world as a slot.
- **SaveGame** records the slot's checkpoint level.
- **Shown:** the preview, character select and the pause menu name the
  slot. `$0629` stays the content's.

Two facts were checked rather than assumed:

- **Every level-to-level exit leads to the next level's sublevel 0,
  page 0.** The `$051F` entrance table was scanned over all 116
  level/sublevel decodes. So a content level starts there.
- **The boss levels are x-3 and 7-2.** Clearing one moves the run to the
  next world, and 7-2's is the ending. 7-1 is an ordinary level.

Generator v4 adds SMB2U. Each game's stream is now seeded with the
version at which its own output last changed (`GameStreamVersion`), so
adding a game no longer reshuffles the others' seed codes: SMB1's table is
unchanged. `RandomizerCheck` covers:

- 3-2 dealt into slot 1-1, with every counter 3-2's;
- SAVE & CONTINUE records 1-1;
- a death restarts 3-2, and the screens on the way back name world 1;
- a clear moves to slot 1-2;
- slot 1-2 started directly plays 7-1;
- a game over continues from world 1.

**R2 for SMB3 is done (2026-09-27), so R2 is complete for all four
games.** SMB3's slots are map panels of three kinds, each trading only
among itself:

- 60 numbered levels (plus Angry Sun, Pyramid, the two Muncher levels, and
  8-1 and 8-2);
- 14 fortresses;
- 7 airships (the castle tile's boarding level, and the fleeing airship
  map sprite).

They are named from the disassembly's `Level Coordinates.txt` against the
ROM's panel tables, and keyed by map position (`LevelEntry::id`). The
catalogue now pools by `LevelKind` (normal, mid-boss, world boss) instead
of a boss flag, which leaves the other games' tables exactly as they were.

Staying where they are: toad houses, spades, Hammer Bros, map pipes,
World 5's tower and its exit to the surface, world 8's tanks, boat, air
force, hands and Bowser's castle, and the warp zone.

`Source/Games/SMB3/Randomizer.cpp`:

- **In:** after `CODE_29BF84`'s pick, it puts the content's level, sprite
  list and tileset in place (found by the content's own position in its
  own world's tables) and makes `Global_CurrentWorld` the content's. That
  gives each airship its own Koopaling, and each level its own palettes.
- **Out:** `CODE_208F7C`, which every way out of a level passes through,
  puts the slot's world back. The map then marks, unlocks and breaks by
  the panel under the player, so all of that is the slot's.
- **Shown:** the status bar names the slot's world.

Generator v5. `RandomizerCheck` covers:
- 1-1's panel plays 3-1, with its level, tileset and world 3;
- 1-1's panel dealt 3-2 and cleared: back to world 1's map, with 1-1's own
  cleared bit set.

`Smb3Probe --check` and `EnhancementsCheck` pass with the shuffle off. Not
exercised at runtime: a fortress or airship swap, and the fleeing airship
map sprite.

**R3 (the enemy shuffle) is done for SMB1 and The Lost Levels
(2026-09-27).** Enemies can move freely in those two games because every
enemy's tiles are in one global sprite set, which is always loaded.

- **Classes** (`Randomizer::EnemyClassOf`):
  - Land: the Koopas, the Buzzy Beetle, the Hammer Bro, the Goomba and
    the Parakoopas.
  - Water: the Blooper and the swimming Cheep-Cheeps.
  - Everything else spawns as itself: bosses, Lakitu (and the Spiny it
    throws), Piranha Plants, Podoboos, Bullet Bills, generators, firebars,
    platforms, scenery, and the multi-enemy group entries. `$04` stays in
    The Lost Levels (its upside-down Piranha) but shuffles in SMB1 (a
    standing Koopa).
  - "Water enemies anywhere" merges the two classes.
- **Per entry, not per ID:** each sprite-list entry's enemy is
  `PickEnemy`'s hash of the record's enemy seed and the entry's key (the
  list's address and the entry's offset). The same entry always gives the
  same enemy, so a death brings the same one back, but two Goombas in one
  level can become different enemies.
- **The record** (`enemyMap`) holds the seed, the flags and a pool version,
  so a later change to the pools cannot reshuffle an existing file.
- **Where:** the substitution is in `SpawnFromSpriteList`, after the
  cartridge's own hard-mode Goomba-to-Buzzy swap.

Generator v6. `RandomizerCheck` covers:
- the generator, and that a record with enemies off is unchanged;
- 4000 entries: classes kept, deterministic, every pool member appears,
  kept IDs untouched, and water mixing with the toggle;
- 1-1's first Goomba spawning as its roll (a red Koopa, `$03`).

`wram_gate.py --probe` is IDENTICAL on all 154 runs with the shuffle off.

**R3 for SMB2U, with GuGFX (2026-09-27).** SMB2U loads its enemy tiles
per world: two 2KB enemy sets (pointers at `$138000`/`$13800E` and
`$138015`/`$138023`) and the enemy rows of the world's OBJ palette. An enemy
moved from another world would draw with the wrong tiles, so the port loads
the missing graphics as needed. The user named this system **GuGFX (Guest
Graphics)**.

- **The PPU half** (`Soup::PPU`, general, off unless used):
  - *Guest banks* 1-15 (`SetGuestBank`): a whole 64KB VRAM image and,
    optionally, 256 bytes of OBJ colours.
  - *A tag per OAM entry* (`SetObjGuestTags`, 0 = plain VRAM). A tagged
    sprite reads its tile rows from the bank's VRAM, and its colours from
    the bank's colours when it has some. Everything else is unchanged:
    priority, colour math, windows and the per-line limits.
  - A tag naming a bank never set up draws from VRAM.
  - `Cartridge` clears the tags on every game switch.
- **The SMB2U half** (`SMB2U/Randomizer.cpp`):
  - The pool: the Shy Guys, Tweeter, Porcupo, the Snifits, Ostro, the
    Bob-omb, the Ninjis, the Beezos, Pokey, the Pansers and Flurry.
  - Kept as themselves, because a level can depend on them: the
    Albatosses, Pidgit, Phanto, the Cobrats, Hoopster, Trouter, the
    Sparks, Autobomb and the vase spawners. Bosses, items and generators
    are kept too.
  - The pick happens at spawn (`CODE_129EE3`), once per list entry. Its
    key is the level, sublevel, entry index and vase flag.
  - Each enemy's home worlds (`kHomeWorlds`) come from a scan of every
    sprite list in the ROM.
  - An enemy is native when one of its home worlds has the current world's
    set pointers. Worlds 1, 3 and 5 share their sets, as do 2 and 6.
  - For a non-native enemy, a bank is built once per sublevel from the
    current VRAM:
    - the home world's two sets are copied over bytes `$E800` and `$F000`;
    - OBJ colour bytes `$C0-$FF` are copied from the home world's palette
      (`$148007`/`$148015`).
  - Tagging:
    - the sprite loop diffs the OAM buffer (`$0800`) around each slot's
      routines;
    - the entries a slot wrote get its bank, if the slot still holds its
      guest and is alive;
    - the tags go to the PPU at the OAM DMA.
  - `LoadSublevel` forgets the banks.

Generator v7. `RandomizerCheck` walks 4-1 (world 4's sets are its own) over
several seeds:
- every frame with a foreign enemy on screen (4,639 of 4,639) has that
  enemy's entries tagged;
- 348 frames render differently with the tags than without, for the Pokey
  (`$1A`) and the Panser (`$24`). The screenshot shows the Pokey drawn
  correctly, where VRAM alone gives Autobomb's tiles;
- Normal mode never tags anything.

With the shuffle off, `wram_gate.py`, `EnhancementsCheck` and
`Smb3Probe --check` pass.

**R3 for SMB3 (2026-09-27), which completes R3 for all four games.**

- **The pool:**
  - Land: the Koopas and Paratroopas, the Goombas and Paragoombas, the
    Buzzy Beetle and Parabuzzy, the Spiny, the four Bros, Dry Bones, the
    Buster Beetle, the Bob-omb, the Boo, both Hot Foots, the three Nippers,
    the giant enemies, the Chain Chomp and the Fire Chomp.
  - Water: the chasing, green and yellow Cheep-Cheeps, the Blooper and
    both Blooper Nannies.
  - Kept as themselves: bosses, Lakitu, every Piranha Plant, Thwomps,
    Podoboos, the jumping Cheep-Cheeps, the Kuribo's shoe, Rocky Wrench,
    the Angry Sun, the Fire Snake, the Stretches, items, platforms and
    generators.
  - Left out: the free Chain Chomp and the Spiny Cheep-Cheep. No level's
    list has them, so no level says which graphics they need.
- **Where the pick happens:** the list is rewritten as `BufferSpriteListData`
  copies it, keyed by the list's address and the entry's offset, so the
  spawner and everything after it see the new enemy.
- **Hammer Bro battles keep their own lists.** The mini chest appears once
  every enemy is gone, and a Boo cannot be beaten. A battle list is marked
  by the mini chest's generator (`$BA`) or its prize entry (`$D6`).
- **The graphics.** SMB3 picks its sprite graphics once per level: the
  header's setting (`$1EBF`) chooses six of the eight 64-tile OBJ regions
  (VRAM `$6400`-`$7BFF`) and palette rows `$0D`/`$0E`. No sprite switches
  them later.
  - **Home settings:** at first use, the port walks every map panel's level
    and its alternate areas (247 lists) and records which settings each
    enemy appears under.
  - **Native:** an enemy is drawn from VRAM when one of its home settings
    has this level's regions and rows.
  - **Guest bank:** otherwise it gets a bank built from its home setting
    that shares the most regions with this level. The bank is rebuilt at
    every OAM DMA from this frame's VRAM and colours, with the home
    regions and rows laid over them, so animated tiles keep moving.
  - **Extended sprites:** a guest's projectiles and children (a Hammer
    Bro's hammers, a Boomerang Bro's boomerangs, a Fire Bro's, Nipper's or
    Fire Chomp's fire, a Paragoomba's Micro-Goombas) take their owner's
    bank.
  - **Tagging:** the level engine calls a slot hook (`LevelEngine::SetSlotHook`,
    null unless the shuffle is on) around each normal and extended slot's
    routines. `ResetSpriteOAM` clears the tags.

Generator v8. `RandomizerCheck` covers SMB3 in 1-1:
- the buffered list holds every entry's pick;
- guests' OAM entries are tagged, and their tiles and colours differ from
  VRAM's (a Dry Bones drawn correctly in 1-1);
- Normal mode never tags anything.

The pixel test is new: `PPU::DebugGuestPixelsDiffer` counts the pixels a
bank draws differently. The old check rendered each frame twice, which is
wrong for SMB3: its raster IRQ runs inside `RenderFrame`, so a second
render is not the same frame. The SMB2U test uses the new check too.
`Smb3Probe --check` and `EnhancementsCheck` pass.

**R5 (enemies from all games), 2026-09-27: every game's enemies can be
guests in every other game.** A guest enemy runs
its own game's translated code, as §5.3 planned. The framework is in
`Source/Games/Guest/`.

- **The Director** (`Guest.h`): owned by `Cartridge`, handed to every
  subgame, and cleared at every game switch. Its guest games each have an
  Engine: a second copy of the game on a machine of its own (a `Soup::Bus`
  with the host bus's ROM copied in, `Bus::CopyRomFrom`), built on first use.
- **The host's side, each frame:**
  - its sprite list consumes the entry, and the Director spawns the guest;
  - after the host's sprites, it describes a `HostView` (the camera, the
    player's hitbox and state, the terrain as `tileAt`, and its attacks);
  - the Director steps every guest against the view and returns `Events`
    (hurt, bounce, kick, points, lives, attacks used, despawns);
  - the host applies those in its own terms, and `Present` sends the
    guests' sprites with the OAM.
- **Drawing:** a new `Soup::PPU` feature, *guest objects* (`SetGuestObjs`).
  Each is an OAM entry's worth of fields in its own game's terms: its OBSEL
  and its GuGFX bank (the guest game's whole VRAM and OBJ colours). They are
  drawn after the 128 OAM entries, with BG priority, windows and colour math
  like any sprite, and outside the per-line limits. That is the "extended
  OBJ area" in its first form: no host OAM entry is used. Guest games use
  banks 12-15, and the hosts' own shuffles 1-11.
- **The SMB1/Lost Levels engine** (`SmbGuest.inc`, one text for both):
  - only the enemy half of a frame runs: each slot's `RunSpriteMain`, the
    score popups, the contact puffs and the hammers;
  - the level is a band as tall as the screen, following the camera. Its top
    is the camera's Y rounded down to a whole tile, so its rows are the
    host's rows;
  - the `$0500` metatiles are filled from `tileAt`: floors and walls become
    solid, anything else nothing;
  - the player is mirrored in: position, size, the speed sign the stomp test
    reads, and the star and hurt timers;
  - `HurtOrKillPlayer`, `AddScoreAndBufferStripe` and `GiveExtraLife` report
    to the host instead of acting (`guestMode_`);
  - the host's attacks kill through `KillSpriteWithFireball`.
- **The picks** (`Randomizer::PickEnemyAcross`): the host's own pool of the
  class, then each guest game's. The record's flags name the guest games
  available when it was made (bits 4-7), so adding a guest game later leaves
  older seeds' picks as they were. Generator v9.
- **The hosts:**
  - **SMB3** (`SMB3/GuestHost.cpp`):
    - the entry keeps its ID and a guest takes it at `CODE_299BB7` /
      `CODE_299E3F` (`LevelEngine::SetSpawnHook`);
    - terrain is `CODE_209FA5`/`CODE_209F2E`'s tile read with the Map16
      floor and wall thresholds;
    - the player's box is `CODE_27A322`'s; attacks are the fireballs and the
      tail;
    - a hurt is `CODE_27A4C7`, a stomp the `$C0` bounce, points go to
      `PointsToGive`;
    - an off-screen despawn clears the entry's spawned bit.
    - Found on the way: `$0542:$0543` is the world Y of screen line -16, so
      the view's camera is 16 more.
  - **SMB1 and The Lost Levels** (`SmbHost.inc`):
    - the entry is consumed in `SpawnFromSpriteList`;
    - terrain is `$0500`, the player's box `$0F9C`, the fireballs' `$0FC8`;
    - a hurt is `HurtOrKillPlayer`, a stomp `$FB` (The Lost Levels `$FA`),
      points go through the add-to-score buffer.
  - **SMB2U** (`SMB2U/GuestHost.cpp`):
    - the entry is taken at `CODE_129EE3`;
    - terrain is `CODE_13F900`'s tile read: class 0's thresholds a floor,
      class 2's a wall;
    - the player's box comes from the `$1100` tables;
    - a hurt is `SMB2U_DamagePlayer`, a stomp a bounce, a kill counts toward
      the next heart;
    - the main loop's registers are kept around the step.
- **Positions:** a host hands the guest the cell the enemy stands in. An
  SMB1 list row is the top of a 24-pixel enemy, so SMB1's host adds a row.

`RandomizerCheck` covers:
- The Lost Levels' enemies in SMB1's 1-1, drawn on 1,164 frames;
- SMB1's and The Lost Levels' in SMB2U's 4-1, standing on its ice platforms
  (739 frames);
- SMB1's and The Lost Levels' in SMB3's 1-1, standing on its ground. There,
  an SMB1 Goomba walking into small Mario kills him, and Mario dropped onto
  one bounces and scores SMB1's 100 points in SMB3's score.

With no guests, every hook returns at once. `wram_gate.py` (154 runs), the
SMB3 check and `EnhancementsCheck` pass.

**SMB3 is a guest engine too (same day)** (`SMB3/GuestEngine.cpp`):
- **The machine:** a second SMB3 on its own bus, running the level loop's
  sprite passes (`$278FC1`, `$27BE7E`, `$27B299`, `$27DC9E`) through
  `LevelEngine`, with host calls ignored.
- **The level:** tileset 1's floor and wall thresholds, and three screens of
  the level buffer around the camera filled from `tileAt`, using one tile
  of each kind chosen from those thresholds. The band is 27 rows,
  following the camera with the screen near its middle.
- **The camera:** `$0543` is pinned at `$8F`, a row's last line, as SMB3's
  own camera is at rest (`$EF`). SMB3 lands sprites on rows counted from
  `$0543 + 1` and draws them at Y less `$0543`, so the drawing is moved to
  the host's screen afterwards.
- **Reports:** `CODE_27A4C7` (hurt) and `CODE_27A547` (death) report
  instead of acting (`LevelEngine::SetGuestReport`). Host attacks hit
  through `CODE_27A615`, the tail's knock-over.
- **Graphics:**
  - each enemy draws from a bank of its home graphics setting: the globals
    and their animated frame at `$60C0`, with the setting's regions and
    rows over them (banks 16-47, `kGuestBankCount` now 63);
  - `SpriteHomes.h` holds the scan and bank building, shared with the
    same-game shuffle;
  - OAM entries written outside a slot's pass (wings) take the nearest
    guest's bank.
- **Tested in SMB1's 1-1:** an SMB3 Goomba hurts Mario and is stomped, an
  SMB3 red Koopa walks the ground, and all-games walks draw SMB3 guests in
  SMB1 and SMB2U.

**SMB2U is a guest engine too, so every game is a guest and a host (same
day)** (`SMB2U/GuestEngine.cpp`, `SMB2U/Guest.cpp`):
- **The machine:** a second SMB2U whose sprite engine alone runs,
  `CODE_129C6B`, past the first-frame setup (`GuestInitialize`: the hitbox
  tables and collision types from `LoadCharacterData`, the list switched
  off).
- **The window:** a horizontal level's eleven 240-line pages, moved by
  whole pages and rows. The level buffer is filled with `$40` (nothing),
  `$22` (a floor to the sprites' class-1 foot probes, not their class-2
  sides) and `$2C` (solid).
- **Riding** (the user's call, §11): `CODE_12E169`'s `$20` in a slot's
  collision bits starts a ride, and the host puts its player on the
  enemy's top and carries him (`Events::ride`). SMB2U keeps its rider a
  pixel into the sprite to repeat the landing, where the host puts its
  player exactly on top. So the ride holds while he is not rising, still
  over the enemy and at its top.
- **No carrying:** the controller is zero and the grab-from-below collision
  types are off.
- **Reports:** `DamagePlayer` and `KillPlayer` report the hit. A host
  attack knocks an enemy dead for 100 points.
- **Graphics:** one bank per home world (48-54,
  `Game::GuestBankImage`); entries take the nearest enemy's bank.
- **Tested in SMB1's 1-1:** a Shy Guy hurts small Mario from the side, and
  Mario dropped onto one rides it (90 of 90 frames, carried 45 pixels).

The Director now holds a spawn whose entry is further out than
`kSpawnMargin` past the screen until it comes near. SMB1 hands out entries
$30 past the right edge, and SMB3's cull erased them at once.

The SMB2U host's floor test was class 0 (the mushroom block's); it is now
class 1, as the sprites' own foot probes use.

**Interactions and sounds (same day):**
- **The host's attacks on guests:**
  - SMB1 and The Lost Levels: fireballs and kicked shells;
  - SMB3: fireballs, the tail and `CODE_27A5BC`'s kicked-shell box;
  - SMB2U: anything thrown, a slot with its tossed timer running.
- **A guest's kicked shell against the host's own enemies:** each host
  lists its enemies (`HostView::enemies`), and each guest engine reports
  its shells (`Engine::Hazards`). The Director returns the hits
  (`Events::enemiesHit`), and the host knocks each one over its own way:
  - SMB1 and The Lost Levels: `KillSpriteWithFireball`;
  - SMB3: `CODE_27A615`;
  - SMB2U: status 02 with a hop.
- **Sounds:** SMAS numbers its sound effects the same in all four games, so
  a guest's requests for ports `$2140`/`$2141`/`$2143` play on the host's
  channels when the host left them free that frame. Music is never passed
  on.
- **How each attack kills an SMB1 or Lost Levels guest:**
  - a fireball kills as SMB1's own do (`KillSpriteWithFireball`), so the
    Buzzy Beetle is fireproof;
  - a hammer (SMB3's hammer suit, which pierces, as in SMB3), a tail or a
    shell kills as a shell or a star does (`KillSprite`).
- **Tested:**
  - a fireball kills a Lost Levels Goomba, an SMB2 Shy Guy and an SMB3
    Goomba;
  - a fireball bounces off a guest Buzzy Beetle, while a hammer and a
    shell knock it over;
  - a Lost Levels Koopa stomped and kicked in SMB1's 1-1 knocks over an
    enemy in its path.

**Fixes from play-testing (same day, the user):**
- **Guests in SMB3 were drawn a tile high.** SMB3's screen top is world
  `$0542:$0543 + 1`, not `+ 16`: 1-1's ground (world 416 in
  `GuestLevelTile`) is drawn from line 176. The `+ 16` came from reading
  small Mario's 32-line frame top as his feet. The physics were right; every
  guest's drawing, SMB2U's included, was 16 lines up. The SMB1 guest's
  13-row terrain band now ends a row below the host's playfield
  (`GuestBandTop`), so it covers SMB3's shorter 192-line one. For SMB1 and
  SMB2U hosts the band is the same as before.
- **SMB1 and Lost Levels guests could not handle SMB3's slopes.** SMB1's
  ground is a 16-pixel grid.
  - The host now answers `HostView::slopeAt`: SMB3's `GuestSlopeAt`
    mirrors `CODE_27B827`. In a level with slopes (`$0563`), a floor tile's
    shape (`DATA_21AAD0`) picks sixteen column heights in `DATA_21AC0B`,
    and a slope is a shape whose heights differ.
  - The guest's grid treats these as open: slope cells, the ground right
    under a slope, and the flat cell a slope rises to (otherwise the step
    onto it reads as a wall).
  - `GuestFollowSlopes` sets each walker whose feet reach a slope onto its
    floor, stops its fall, and moves that frame's OAM with it.
  - The SMB2U guest does the same (its `FollowSlopes`): the land pool's
    walkers (not the Beezos), found in its 11-page terrain window. SMB2U's
    sprite loop records which slot drew each OAM entry in guest mode
    (`GuestOamOwners`, from the per-slot OAM diff the shuffle already took),
    so a slot set onto a slope takes its sprites with it. The helper both
    engines share is `Guest::SlopeFloor`.
  - Tested on 1-2 (`CheckSmbGuestOnSlopes`) for an SMB1 Goomba, a Lost
    Levels Goomba and an SMB2 Shy Guy. Each climbs the 45-degree side with
    its drawn feet exact (the Shy Guy within 1 px), turns at the pipe on
    top, and comes back down. Each also walks down the 22.5-degree side to
    the ground, within 1 px. Without `slopeAt`, the Goombas' four checks
    fail.
- **SMB1's red Koopa ($03) turned back at the top of every slope.** It turns
  at a ledge, and the open cell SMB1's grid shows over a slope looked like
  one. In guest mode `SpriteHitWallOrLedge` now asks
  `GuestSlopeUnderFoot` first (in SMB1 and The Lost Levels): a host slope's
  floor within a tile of its feet is ground. Tested walking down 1-2's
  22.5-degree side without a turn; with the check off, it turns at x 207.
- **SMB2U guests stood a pixel high everywhere.** SMB2U writes its OAM a
  line above SMB1's and SMB3's for the same world Y; its own background
  scroll matches, but the guest drawing did not. On SMB1's 1-1 the Shy Guy's
  feet are now drawn on the ground's line 208 (tested), where they were on
  207.

**Still to do:**
- Carrying SMB2 enemies (with guest players, R6).
- A guest's shell against another guest game's enemies (each engine only
  sees the host's).

**AP0 (the check catalogue) is done, 2026-09-27.** It covers level clears in
all four games, SMB3's Toad house chests, white Toad houses, the 1-3 secret
house and Hammer Bros battles, and the pickups: every coin and every block
that gives something in SMB1, The Lost Levels and SMB3, and every patch of
grass in SMB2U.

- **`Randomizer/Checks.h`:** a location ID is
  `game << 24 | kind << 20 | sub << 16 | place`. It is keyed on the
  *original* location: the content a shuffled slot played, never the slot.
  The place is `world << 8 | level`, or SMB3's map panel. The catalogue
  (`Locations(game)`, with names):
  - SMB1: 32 level clears;
  - The Lost Levels: 52 (worlds A-D are 9-12, named A-1 to D-4);
  - SMB2U: 20;
  - SMB3: 91 level clears, 66 Toad house chests, 15 Hammer Bros, the 1-3
    secret house and 7 white Toad houses (180).
    - The level clears are `Levels(3)`, plus world 5's tower and its exit
      to the surface, and world 8's tanks, navy, air force, three hands
      and Bowser's castle. (The hands can be entered on purpose, the user
      pointed out.)
    - The chests are 22 Toad houses (the panel tables' tileset-7 panels)
      × 3.
    - The Bros are `CheckKind::MapSprite`, placed at `world << 8 | slot`:
      every Hammer, Boomerang, Sledge and Fire Bro in the map-sprite
      tables `CODE_29A700` loads when a world starts. That covers worlds
      1-6: one Bro in world 1, then 3, 2, 3, 3 and 3. The battle itself is
      the "Hammer bro." panel under the Bro, found by position like any
      level, so a check keyed on the tile would change as the Bro wanders.
      The slot is the one `CODE_29B8F3` matched: the slot with this ID
      standing where the player is.
  - Not locations:
    - the "Hammer bro." panels themselves;
    - map pipes, spade games and start tiles;
    - world 8's filler panels;
    - map sprites added after the world starts (the N-Spade, the coin
      ship, the white Toad house).
- **When a check fires:**
  - SMB1 and The Lost Levels: the flagpole walk, the axe or a warp pipe,
    each taken just before the slot is restored.
  - SMB2U: `CODE_118B8D` with a clear (action 3) or a warp jar (4 and up).
  - SMB3: `CODE_2086FB` notes the panel, or the Bro. `CODE_208F7C`
    reports it when the level is left with `$0713` clear, meaning any exit
    but a death: a goal, a wand, Bowser or a won battle. `CODE_23DD8F`
    reports a chest (0-2, by the player's third of the room, which is what
    decides the item's position).
  - **An R2 bug came out of this.** `CODE_29C06F` keeps the positional
    pick (`CODE_29C10B` is an empty routine) for every map sprite except
    the airship, the N-Spade, the blue Toad house, the coin ship and the
    unused fleet. `RandoPickLevel` only used the position for sprite 0,
    so world 7's two Muncher-level slots, which are entered through their
    Muncher map sprites, never played their shuffled content. They do now
    (`LevelByPosition`). A positive control shows the old test playing the
    Muncher level's own `$25C4CC`.
  - Each game queues the IDs (`Game::TakeChecks`) only while
    `Options::reportChecks` is on.
- **When checks are kept:** the app turns reporting on in Archipelago mode,
  and in Randomizer mode for a game the file has a record for. It is never
  on during an attract demo. `UI::ServiceShellRequests` takes each frame's
  checks into the running file.
- **Where checks are kept:** each file's checked set lives in
  `Randomizer::Store`, in a `CHKD` chunk (§3.1). It belongs to the file,
  not to a record, because an Archipelago-mode file has no record. A new
  record (`Put`) or an erase drops that game's checks. The Randomizer page
  lists each file's checks.
- **SMB3's Toad houses open every chest in Archipelago mode**
  (`Game::Options::toadHouseAllChests`, `LevelEngine::ToadHouse`; decision
  9 in §11).
  - When the item's wait runs out and a closed chest remains, the item
    goes, the box closes as `CODE_29DB11` closes it, and the player stays.
    The last chest leaves the house as the cartridge does.
  - A chest does not open while the last one's item is still out, and an
    open chest does not open again. The player still stands on its tiles,
    so `$0602` alone would let it reopen for endless items. A closed chest
    is recognised by its lid tile, `$81`.
- **Tested** (`RandomizerCheck`):
  - the catalogue against the cartridge's panel tables;
  - the store's chunk, round trip and erase;
  - one clear per game through its shuffle test, each reporting the
    content and not the slot, with a death reporting nothing;
  - a Toad house with the option off (one chest, one check, out) and on
    (three checks, the box closed between them, the refusals, three
    items);
  - the Bros against the map-sprite tables; world 1's Hammer Bro entered
    from the map, beaten (his check) and lost to (nothing);
  - world 7's first Muncher dealt 7-1, which plays 7-1 and checks 7-1.
  - A positive control confirms the reopen guard: without it, the middle
    chest opens twice.
- **The catalogue as JSON** (`Randomizer/CatalogJson.h`,
  `Tools/CatalogExport`): per game, the level catalogue in `levelMap` slot
  order (with each level's clear location), every check location (ID, kind,
  place, sub-index, name) and the enemy classes. The tables are the source;
  `Source/Randomizer/Catalog.json` is the tool's output, and RandomizerCheck
  fails when the two disagree. After changing a table, run
  `CatalogExport Source/Randomizer/Catalog.json`. This is what the APWorld
  will read.
- **The white Toad houses and 1-3's secret house** (same day). One room with
  one chest, in the middle (`SMB3_LevelData_SpecialToadHouse`, `$25968D`),
  serves both.
  - 1-3's secret house is a sublevel of 1-3 (sprite `$07`'s warp, which
    only 1-3's list holds), so its chest reports as it did already:
    `ToadHouseChest` at 1-3's panel.
  - A white house is earned in a level: its sprite list holds the `$D4`
    controller, whose parameter with bit 0 clear arms the house
    (`$7E3964 = 1`) and sets the coins it needs. The map raises it after
    the clear (`CODE_29B22C`). A ROM scan finds exactly seven: 1-4, 2-2,
    3-8, 4-2, 5-5, 6-7 and 7-2.
  - Each is `CheckKind::WhiteToadHouse` at its trigger level's panel, so
    under the level shuffle it stays that level's. `CheckLeaveLevel` notes a
    clear with the house armed (`whiteHouseEarnedBy_`), and entering map
    sprite `$0A` uses it.
  - Leaving the secret house ends 1-3 normally ($0713 clear), so it also
    checks 1-3's clear, by the "any exit clears the slot" rule.
  - Tested: 1-4 cleared with its 44 coins raises the house, which is
    entered from the map and its chest opened: 1-4's clear, then the World 1
    white house. The secret room loaded in 1-3's place checks the 1-3
    Secret Toad House. The catalogue test finds both kinds in the ROM's
    sprite lists (8).
- **Decided by the user, same day:**
  - The 1-3 secret house's exit counts as 1-3's clear, as a normal exit
    does, and its chest is its own check (as built).
  - A randomized run's SMB3 levels can always be entered again
    (`Game::Options::levelReentry`, on in Randomizer mode with a record and
    in Archipelago mode; Enhanced Save's re-entry without the rest of it).
    Fortresses too (the user, 2026-10-22): a cleared fortress is not an M/L
    panel but rubble (`$67` -> `$60`, `$EB` -> `$E3` on the sky's page, the
    cleared pass's `DATA_21D790`/`DATA_21D798`), so `CODE_238BA7`'s re-entry
    also takes the rubble where the world's layout has a fortress
    (`EnhancedSaveMap::IsFortressTile`, `ClearedForm`) -- never a rock's.
    `RandomizerCheck --only save` (World 1's fortress: refused on the
    cartridge, entered again, cleared again back onto its rubble).
  - **Archipelago saves are per slot:** with a slot name set, Archipelago
    mode's files live in `Save/ap/<slot>/`
    (`SaveData::ArchipelagoSlotDirectory`: the name tidied, plus a hash of
    it). Changing the slot while in that mode saves the old slot's files and
    loads the new slot's, as a mode switch does, and only while the shell
    runs. With no slot, the files stay in `Save/`. The Randomizer page has
    the field; connecting will set it.
  - **Enhanced Save is always on in Archipelago mode**, for every game that
    has it (SMB1, SMB2, SMB3), and its checkbox shows ticked and locked
    there.
  - **Pickups are checks:** every coin and every block that gives something
    when hit -- ? blocks, hidden blocks, multi-coin blocks and bricks with
    an item inside, but never a plain brick -- in every area, bonus rooms
    and coin heavens included. SMB3's P-switch coins don't count, and
    SMB2U's pluckable grass stands in for its pickups.
- **Pickups: SMB1 and The Lost Levels are done** (same day).
  - A pickup is keyed on where it sits: the area it loaded as (bit 7
    masked, which `LoadLevelHeader` ignores), its absolute column and row,
    and The Lost Levels' hard mode (A-D rebuild worlds 1-4's areas with
    other objects). `PickupLocation` packs area, variant bit and a 15-bit
    position into the ID's free bits, so no ID is ever renumbered.
  - At runtime, `LoadLevelHeader` notes the area (a sprite-list entry can
    rewrite `$0750` to the next pipe's area mid-level), and
    `ProbeLevelTile` notes the column and row it probed. A touched coin, the
    coin a bump collects and a block from the bump table all report
    (`Guest/SmbPickups.inc`).
  - **The scanner** (`RandomizerCheck --scan-pickups`) enters every
    reachable area with `DebugEnterArea`: the level table, intros included,
    plus the areas their sprite lists' `$xE` entries lead to, by each
    game's world rule. It scrolls each area through with
    `DebugScrollOneMetatile` and the VBlank (without it the stripe queue
    at `$1A00` grows without end), reads the two-screen ring, and
    classifies with the games' own coin tiles and bump tables. Hidden
    1-up blocks are forced on for the scan. The result is
    `Source/Randomizer/Generated/Pickups.inc`: SMB1 34 areas (all of its
    area pointers), 464 coins and 183 blocks; The Lost Levels 75 area
    variants, 974 coins and 470 blocks. The full run re-scans and fails
    when the file is stale.
  - 1-1 checks against its known layout: 16 blocks, the hidden 1-up at
    column 64, the multi-coin brick at 94, the star brick at 101.
  - Tested in both games: a real jump into 1-1's first ? block, and Mario on
    a coin the scan lists, each report exactly the scan's ID.
- **Pickups: SMB3 is done** (same day).
  - An area is its level-data pointer, numbered in the order the scanner
    first found it (`Generated/Smb3Areas.inc`, only ever appended, so no ID
    moves). A position is the tile's address in tile memory less `$2000`,
    one name per cell in horizontal and vertical areas alike
    (`GuestLevelTileAddress`).
  - At runtime the engine notes a hit (`LevelEngine::PickupHit`): a touched
    coin (`CODE_23D4FC`), a coin knocked out from below (`CODE_23D7ED`), and
    a bumped block whose reward is something (`CODE_23D648`: not nothing, not
    a plain brick, not `$0B`). `ReportPickupHits` keys them on the area
    `pickupAreaData_` held when the loader ran.
  - The app keeps only catalogued IDs (`IsLocation`), so a P-switch coin,
    which the scan saw as a brick, is never a check.
  - **The scanner** enters every level panel's area, the areas its header's
    sublevel pointer leads to, and each world's bonus room, end-of-level
    pipe room, coin ship and fleeing airship. It enters them through 1-1's
    panel with `DebugForceLevel` (with `levelReentry` on), reads tile memory
    cell by cell, and leaves by a staged clear. 192 areas: 1915 coins and
    658 blocks. A pickup's place is a level-clear panel, or a world room
    (`$E0`/`$E8`/`$F0`/`$F8` + world).
  - Tested: a jump into 1-1's first ? blocks, and Mario put on a scanned
    coin in another level's first screen, each report the scan's ID.
- **Pickups: SMB2U's grass is done** (same day).
  - A patch of grass is keyed on its level and sublevel (area = level x 10
    + sublevel, under 200) and its cell in the level buffer: buffer screen
    << 8 | row << 4 | column. Every sublevel has its own region of the
    buffer (`DATA_11AB11`), so the cell names the patch.
  - At runtime `CODE_1287F5`'s grass branch notes the cell (`$E9`, `$E7`)
    and the tile. When `CODE_1286CF` finds a free slot and the player is
    carrying, `Game::Player_CODE_128008` reports it.
  - Subspace is no check: its grass is a mirrored copy of the level's,
    decoded into screen `$0A`. Vases have no pulling at all: the game clears
    `$04AE` there.
  - **The scanner** takes one WRAM snapshot in 1-1. For every level and
    each sublevel up to `DATA_11CF30`, it restores the snapshot and runs
    the game's own decoder (`DebugDecodeLevel`, the three steps the loader
    runs). It then reads that sublevel's region, taking a flagged cell's
    tile through `DATA_14CCBD` as `CODE_1287F5` does. 115 sublevels, 338
    patches. Names say what the tile gives: "1-2 Area 1 Grass (Potion)
    (3,8,12)" is screen, column, row.
  - Tested: in 1-2 the player is dropped onto the nearest scanned patch and
    pulls it. The patch reports exactly once, with the scan's ID, and its
    cell is empty afterwards.
- **The catalogue JSON (format 2)** gives each pickup the level it is in:
  `in_level`, that level's clear location, or `in_world` for an SMB3 world
  room. It also gives `bonus` (outside the level's main area) and the
  tile. The APWorld's logic needs these to know when a pickup is
  reachable.
- **Check colours** (user request, same day). In Archipelago mode a coin,
  item block, grass patch or Toad house chest takes Archipelago's colour
  for its item's class until it is collected, then goes back to its own
  colours:

  | Class | Colour |
  |---|---|
  | Progression | `#AF99EF` |
  | Useful | `#6C89E5` |
  | Filler | `#00EEEE` |

  A trap is stored as the class it disguises itself as, and only the
  client reveals it.
  - **Where the class comes from.** `Randomizer::ItemClass` is stored per
    file in a new `'SCOU'` chunk (`Store::SetLocationClass`), which the
    client will fill when it scouts. `UI::ItemClasses` hands each game a
    lookup that returns None once a location is checked. (A "Preview check
    colours" debug option, a class picked from each location's ID, was
    removed in AP1: the client's scouts are the only source.)
  - **The PPU (libSoup, outside SNES limits).** BG tints tag a tilemap
    word in VRAM with a tint number (`PPU::SetBgTints`). A pixel drawn
    through a tagged word keeps its lightness and takes the tint's hue:
    darks are lifted to at least 35% of the tint, black stays black and
    white stays white. So shading, outlines and SMB1's ? block shimmer
    survive. With no word tagged, which is always the case in the faithful
    path, nothing changes.
  - **The games.** After each frame, each game tags the four tilemap
    entries of every on-screen check cell whose tile is still the one the
    scan found (`Randomizer/CheckTints.h`):
    - SMB1/SMBLL use the Map16 ring's BG1 columns (`(2C) & 63`, tile row
      `4 + 2r`), only for columns the ring holds (`Guest/SmbPickups.inc`).
    - SMB2U uses BG1 by Layer 1's position less the camera, on frames the
      level ran (not subspace, vases or the pause screen).
    - SMB3 uses level pixel mod 512, from a level's first frame until it is
      left. A Toad house's closed chests (`$81 $82 / $83 $84`) take the
      class of the chest location their third of the room opens.
  - **The class being shown is fixed once assigned.** A coin taken, a block
    hit or grass pulled changes its tile, so the tint goes at once. On a
    later visit, the checked location's lookup returns None.
  - **Tested** (`RandomizerCheck --only tints`) from the screen side:
    - Every pixel whose BG1 entry is tinted, read through the PPU's own
      scroll, must lie in a check cell of the running area, read through
      the camera, and be in that check's class.
    - Every check cell on screen whose tile is still there must be tinted.
    - Cases: SMB1 and The Lost Levels 1-1, SMB2U 1-3 (horizontal) and 1-1
      (vertical), SMB3 1-1 and world 1's Toad house. All have 0 stray
      pixels.
    - With no lookup, no word is ever tagged.
- **Toad's message** (user request, same day). In a house where every
  chest is a check (`ToadHouse::allChests`), "Pick a box. Its contents will
  help you on your way." reads "Open all three boxes! Their contents will
  help you on your way." `LevelEngineSprites28a.cpp` swaps the letters as
  Toad types them. It covers offsets $00-$45 of `SMB3_ToadHouseToadText`,
  in the text's own encoding (a-z from $A0, A-Z from $BA). The warp
  whistle's message and the one-chest houses' "Hello!" keep theirs.
  Tested by reading the text box back out of VRAM (`--only toad`).
- **Toad house chests give nothing locally in Archipelago mode** (user
  request, same day). A chest's item is another world's, so with
  `Options::toadHouseApItems` (`LevelEngine::ToadHouse::apItems`):
  - `LevelEngine::ApChestItem` replaces the chest item's main routine. The
    item box never opens and nothing is written to the inventory.
  - The item rises straight out of the chest (the cartridge's `$D0` launch
    speed, falling off by 2 a frame) and holds there until its wait runs
    out. Then the house carries on as before: the next chest, or out after
    the last.
  - The item is drawn as the Archipelago icon (`Randomizer/ApIcon.h`): the
    Archipelago logo's six circles in a ring, rasterised at 24x24 from the
    logo's geometry, every circle in the chest's class colour (grey when
    the class is unknown) with a black outline, the gaps between circles
    black lines. It uses OAM entries 0-8, centred where the
    cartridge draws its 16x16 item, and is drawn from GuGFX guest bank 63:
    this frame's VRAM and sprite colours, with the icon's characters and
    colours 1-2 of OBJ palette 7 over them.
  - The class is taken as the chest opens, before its check marks it as
    collected.
  - Tested with every chest opened (`--only toad`): each chest shows the
    icon in its own class's colour on every frame it is out, the box never
    opens, the inventory stays empty, and the same three checks report.
- **AP0 is complete.** Next is AP1: the client, the APWorld and the items,
  including the Progressive Powerup that will gate some pickups.

### The seed panel and the first play-test fixes (done 2026-09-28)

Play-testing R4 and the enemy shuffles in SMB3 found the Randomizer page
hard to follow and seven gameplay bugs. The user asked for a plan; the
pieces below landed in this order, 3, 4, 5, 1, 2. What was done, where it
differs from the plan:

- **Part 3.** SMB1/SMBLL's foreign start sets `$0757`/`$0754` (and SMB1's
  `$077F`). SMB3's `HostForeignLevel` blanks INIDISP (register and mirror)
  *before* asking, so the snapshot itself is blank and the loading screen
  never comes back. SMB2U needed more than the VRAM clear: the select
  screen is now built blank as a death's return builds it (`CODE_12FA39`'s
  stripe templates first -- `CODE_14DA0A` uploads the progress squares from
  them before loading them, and from zeroed RAM that stripe wrote a seam
  down BG2), the curtain closes, and the preview shows lit (`$FE` = `$0F`),
  which also makes the fade-out clear the level buffer to `$40` as it does
  from a real start. The registers the inserted calls leave are restored
  before the level load, which indexes tables with them.
  `RandomizerCheck --only detour`: guests start small; no host tilemap word
  survives in SMB2U's VRAM (4672 did); the preview is lit with BG2 blank, as
  SMB2U's own death-path preview (whose VRAM it matches but for the life
  digit); INIDISP is `$80` leaving SMB3 and coming back.
- **Part 4.** The Bob-omb swap is in place (`$55` takes `$50`'s index, so
  pool version 1 picks the same entries). A picked enemy's stomp form
  (`DATA_288438`, flags `$08`), the Chain Chomp's free form and the Fire
  Chomp's explosion get banks too. The row shift is on both the list rewrite
  and SMB3's guest engine (a Bro dealt to another game). SMB2U's guest
  engine uses each slot's floor probe (`DATA_11CAFD`/`DATA_11CB56`) for the
  spawn and the slopes. `RandomizerCheck --only smb3enemies` (a pool version
  1 record dealing a giant Koopa to 1-1's first Goomba rests on the floor;
  it never did with the shift off) and `--only slopes` (Ostro walks the
  45-degree side, is turned by the pipe and comes back down, within 5 px:
  its drawing sits 4 px above its feet on flat ground, where SMB2U's own
  collision places it).
- **Part 5.** Pool version 2 (`EnemyKind`: ground, tall, flier, swimmer,
  stationary; water anywhere trades ground with swimmer only), generator
  version 11, catalogue JSON format 3 (a `kinds` object beside land and
  water). A record keeps its pool version, so version 1 files pick as they
  did. SMB3's `$45` and `$88` are left out of version 2: with the warp zone
  out of the scan no level names them, so nothing says which graphics they
  need.
- **Part 1.** `Randomizer/Seeds.h` holds the rules (the slot plan, what an
  erase takes, one set of options fitted to each game); `UI/SaveModes`
  applies them. **The pre-fill is on game select, not in SRAM:** a file
  with a seed whose SRAM chunk is still NEW is *shown* at world 1 (1-1 in
  The Lost Levels; `Boot::ReadGameSelectSaveTables`), and starting it takes
  the NEW start (initial world and level 0), so the game's own new-game
  path runs and its first save writes real data. Writing each game's bytes
  was the plan, but SMB3's $106 bytes carry world 1's map sprite positions
  and both players' inventories, which only the game should produce.
  `Boot::EraseChunk` erases another game's file as the erase menu's YES
  does; `Boot::FileWindowGame` places "MULTI". `RandomizerCheck --only
  slots`.
- **Part 2.** `UI/Sections/Randomizer.cpp`: Randomizer > Seeds, and Network
  > Main with the Archipelago section. The panel's choices are
  `gRandomizer.Seed.*` CVars; the old per-game `gRandomizer.<game>.*` ones
  are no longer read.

The plan as it was written:

**Part 3, the detour (first).**
1. *SMB1/SMBLL guests start with the power-up inverted.* The foreign start
   skips `TitleScreen_State02_StartTitleMusic`, the only new-game code that
   sets `$0754` = 1 (small), so the player starts with status 0 and a big
   body, and every power-up toggles the size the wrong way. Set the size
   bytes in both games' `StartForeignLevel`. Carrying the host's power-up
   over is R4 unit 6 (character profiles).
2. *SMB3's map shows "MARIO START!" for a few frames after a detour.* The
   snapshot is taken with the loading screen up (INIDISP `$0F`), and
   `HostForeignLevel` writes only the mirror, so the restored register shows
   the old screen while the map's music bank uploads. Blank the register
   (and hide OAM) before the map reloads, as a native level's fade does.
3. *SMB2U levels as guests show corrupted graphics.* The foreign start skips
   the title screen's `ClearVram_CODE_14F953`, so any BG1/BG2 cell the level
   never writes keeps the host's tilemap from the snapshot. Run the clear in
   `ForeignEnterLevel`; check the preview's brightness while there.

**Part 4, SMB3's enemy shuffle.**
1. The SMB3 land pool holds `$50`, the lit Bob-omb the cannons fire (its
   init lights the fuse), not `$55`, the walking one. Swap them.
2. `SpriteHomes::Scan` reads world index 8 (the warp zone), whose panel
   table is not level pointers, and gives `$50`, `$86`, `$87`, `$89`, `$45`
   and `$88` a false home in graphics setting 13. Scan worlds 1-8 only, and
   give banks to the IDs a chosen enemy turns into (the Fire Chomp's `$55`).
3. The Bros and the giants are 32 px tall (tile-detect set 2 in
   `DATA_21B0FB`) and the lists place them a row above 16 px enemies, so one
   dealt into a Goomba's row spawns and lands a tile into the floor. Shift
   the spawn row by the height difference.
4. SMB2U guests: `FollowSlopes` assumes feet at Y+16 for every walker, and
   Ostro's are at Y+32; it also spawns a tile deep. Use each guest's own
   floor offset for the spawn and the slope follow. Check which SMB3 tiles
   reach guests as floor-only (`Top`, no sides), which lets them walk
   through pipe bodies.

**Part 5, enemy categories.** Land/Water becomes ground (16 px), tall
ground (32 px), flier, swimmer, hopper/plant and tethered/stationary, across
all four games and the guests, with the §5.2 height rule. Enemies trade only
within a category. `kEnemyPoolVersion` goes up; files keep their stored
tables.

**Part 1, seeds and slots.**
- A slot holds at most one **multi-game** seed (2-4 games). A game outside
  it can have its own **single-game** seed. Both are run records (settings
  version 3); a single-game seed is a run of one. Records from before runs
  (version 2) are single-game seeds. This replaces the uncommitted
  "only a run counts" change of 2026-09-28, and the lock (Wrong sound, "File
  locked") goes: a slot's unused games stay free for single-game seeds.
- Generating a multi-game seed on a slot that has one is refused: the
  message says one exists, and that deleting the save of one of its games
  removes it.
- Generating onto a game that already has a file on that slot (a seed or
  plain progress) asks first, saying that the save and its seed will be
  lost. For a game in a multi-game seed, that deletes the whole seed.
- Deleting any game of a multi-game seed deletes every game in it (the SRAM
  saves and the records). Deleting a single-game seed's game deletes that
  one.
- Game select draws "MULTI" at the right of a file row that belongs to a
  multi-game seed (the save-mode overlay's font, outside the cartridge's
  screen).

**Part 2, the panel.** The per-game tabs go. One panel, top to bottom:
1. Seed type: Single game / Multi-game (radio buttons).
2. Games: four radio buttons for single (the multi list greyed), four tick
   boxes for multi (at least two).
3. One shared set of options for the chosen games: level rando (off, within
   worlds, any world; multi adds levels from other games and match themes),
   enemy rando (off, this game's, all games') with water enemies anywhere,
   and Mario rando (greyed until R4 unit 6). The Lost Levels' worlds played
   shows when it is chosen.
4. File slot: A-D, showing what each already holds and why one is refused.
5. Seed: Auto, or Manual, with the expected format shown. Manual takes a
   bare seed (`XXXX-XXXX-XXXX-X`, Crockford base 32) used with the options
   above, or a full seed code, which fills the options in.
6. Generate: writes the records and **pre-fills** each chosen game's save on
   that slot at world 1-1, as its own save routine would, so game select
   shows the world instead of NEW. A check launches each pre-filled game and
   compares it with a NEW start.
7. The mode's files: seed code, hash and settings per file.

Starting a NEW Randomizer-mode file without a seed no longer asks on game
select: a notice points at the panel, opened with that slot and game
chosen. Everything Archipelago-specific (the slot name, the check-colour
preview, the checked locations, the mode notice, the server placeholder)
moves to the Network tab's Main page, under Archipelago.

## 10. Verification

- **Normal mode is unchanged:** `wram_gate.py` (the 154-run whole-state
  A/B), SMB1's and SMBLL's traces, and SMB3's `--oracle-*` sets are
  byte-identical with each milestone's code in and the mode on Normal.
  Normal's `fileN.sav`/`fileNex.sav`/`global.sav` are byte-identical before
  and after a round trip through the other two modes.
- **`Tools/RandomizerCheck`** (new, headless, like `EnhancedSaveCheck`)
  covers:
  - the mode swap and the NEW-filling;
  - golden seed codes that must produce stored tables on each generator
    version (determinism across compilers);
  - a stored record surviving a settings change;
  - the solver on N random seeds per option.
- **Play-through sweeps:** the probes can already enter every level. A
  randomized sweep enters every slot of a seed and checks the content that
  loads, and that nothing stops on an `Untranslated` or an unknown sprite.

## 11. Decisions

Settled by the user on 2026-09-27:

1. **Boss levels trade only with boss levels, in every option, for now**
   (§4.1).
2. **The top scores are per mode** (§2.2), so the mode-owned global bytes
   get `globalrand.sav`/`globalap.sav`.
3. **The current mode is shown on game select** (§2.3).
4. **File names are lowercase:** `file1rand.sav`, `file1exrand.sav` and so
   on (§2.1).
5. **Any exit clears the slot** (§4.1). Archipelago gets one clear check
   per level.
6. **A guest-level death costs the host a life**, never the guest (§4.4).
7. **Progression sprites are never shuffled** (§5.2). The user named
   SMB2U's Trouters, which some waterfalls can only be crossed on. The rule
   covers every ridable sprite in the catalogue's progression list.
8. **SMB2U's enemies as guests are ridden, not carried:** a player from
   another game who lands on one stands on it and rides it, as in SMB2, and
   cannot pick it up. Carrying waits for guest players (R6).
9. **SMB3's Toad houses let every chest be opened in Archipelago mode**,
   and each chest is a location. The house lets the player go after the
   last chest (AP0, §9).

Settled by the user on 2026-09-28 (characters, §6): per-character profiles;
without the Mario randomizer each level is its own game's Mario, or the
"Always play as" character; with it, every level gets a random character
of its own game.

Settled by the user on 2026-09-28 (the seed panel, §9):

10. **A multi-game seed has one set of options**, shared by every game in
    it.
11. **A manual seed is a bare seed or a seed code**; a seed code fills the
    options in.
12. **Generating onto a slot with a save asks to overwrite**, saying that
    the save and its seed will be lost.

Still open: the optional window tint for non-Normal modes (§2.3).
