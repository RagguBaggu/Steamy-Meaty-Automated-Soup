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

These are guest enemies: the enemy's own translated code runs against a
small guest memory through an adapter, as in ARCHITECTURE.md mode 1. Many
enemies depend on their own engine, like SMB2U's carry-and-throw and SMB3's
slopes, so each one is decided separately. The catalogue marks which
enemies are guest-capable, and option 2 only draws from those. That lets it
ship early and grow.

## 6. Player characters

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
  the most expensive item in the plan.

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
| **AP0** | The check catalogue | R1 | An every-level sweep and pickup/bump hooks that record checks locally. |
| **AP1** | Client, APWorld, items | AP0, R2 | Archipelago mode end to end with same-game shuffles. |
| **R4** | Levels from other games | F1 (§4.4), R2 | Option 3 plus themes, the result protocol, native characters, character profiles. |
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

**SMB3's enemies are next.** SMB3 chooses its sprite graphics once per
level: one 6-bit header setting (`$1EBF`) picks six of the eight 64-tile
OBJ regions (VRAM `$6400`-`$7BFF`), plus palette rows `$0D`/`$0E`. No
sprite switches them at runtime. An enemy moved between levels needs a
guest bank holding its home setting's regions and rows.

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

Still open: the optional window tint for non-Normal modes (§2.3).
