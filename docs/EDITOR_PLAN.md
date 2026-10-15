# Level and overworld editor plan

Written 2026-09-30; revised the same day after researching three questions:
how to get past the SMB3 overworld's limits, how to point the games at
custom levels, and how to make testing effortless. Nothing here has
started.

**Goal.** A separate, easy-to-use editor program, `SMASEditor`, that makes
**content packs** the port can play:

- **Levels for all four games**, each played by its own game's engine.
- **SMB3-style overworlds** that aren't bound by SMB3's map limits. Any
  panel can open an SMB3 level or a level from any of the other three
  games, through the existing detour mechanism ("levels from other
  games", R4).
- **SMW ExGFX from SMW Central**, used to reskin a game's tiles.
- **Music per level and per map**: any track from the four games, or an
  imported `.spc` (§8).
- **Alongside the originals, or instead of them.** A pack can add new
  levels and worlds to the vanilla games, or replace them (§9).

**The guiding rule: users never see an address, a pointer or a byte
budget.** They name levels, draw maps, press Play. The pack loader works
out where everything goes. Where the original engine has a hard limit,
the editor either removes it (§2, §3), or shows it as a plain meter
("enemies on this screen: 5 of 6") rather than an error after the fact.

The faithful path is untouched. Every hook in this plan returns the
original value when no pack is loaded, and every existing gate stays
IDENTICAL.

## 1. Where it lives: same repo, its own executable

**Recommendation: keep it in this repo as a new top-level `Editor/`
directory with its own target, `SMASEditor`, linked against
`smas_engine`. Put the port-side support in a new `Source/Packs/`.**

Why:

- **The preview and the test play need the real engine.** It can't be
  reimplemented, and it changes almost daily. A separate repo would have
  to pin it and keep chasing it.
- **About half the work is in the port.** The repointing, the map
  overlay and the test entry below all live here, and the pack format has
  to change in step with them.
- **One build, one set of gates.** The editor's checks run next to
  `RandomizerCheck` and `wram_gate.py` against the same build.
- **No licensing gain.** Linking the GPL engine makes the editor GPL
  wherever it lives.
- **It stays out of the parallel sessions' way.** `Editor/` and
  `Source/Packs/` are both new directories.

Revisit a split once the engine ships as a stable library.

## 2. Custom levels: repointing

### What the research found

The key finding: **in every game, the level number becomes an address in
a single place, and everything after that reads through the result.**

- **SMB1/SMBLL and SMB3** keep a 24-bit pointer in RAM.
- **SMB2U** keeps a 16-bit pointer and fixes the bank in the reader.

So the hooks go where the pointer is *written*, and there are few of
them.

**Space.** `Soup::Bus`'s ROM image is 4MB and SMAS (USA) fills 2MB.
LoROM banks `$40-$7D` are **~1.94MB of free, unmapped space**:

- It is not a mirror of the cartridge. Unmapped bytes read `$FF`.
- No translated code uses a literal address there.
- `Bus::MapROMRegion` is public and works at any time.

Two things to respect:

- **Map a pack before any guest machine is built.** Guest machines copy
  the ROM when they're created.
- **Machine snapshots don't include ROM.** That's fine, because packs are
  loaded once, up front.

| Game | Where the pointer is made | Hooks | Notes |
|---|---|---|---|
| SMB1 / SMBLL | `LoadLevelHeader` (SMB1 `GameModes.cpp:715`, SMBLL `:1636`) builds `$FA-$FC` (objects) and `$FD-$FF` (sprites) from the area byte `$0750`, with the bank a hard-coded constant | **1**, plus up to 3 area-byte sources (the level ID read, warp zones, `$xE` sprite entries) | One override, "area byte → 24-bit pointer from a port table", covers levels and their sub-areas. Pipes, vines and `$xE` entries all go through area bytes, so a custom level's own sub-areas link by area byte for free. Custom area IDs must avoid the hard-coded ones (`$DB`→`$BA`, the vine areas, SMBLL's 7-3 and the A-D remap). |
| SMB3 | `$2B-$2D` / `$31-$33`, written in ~16 places (map panel, throne room, airship, Toad houses, coin ship, bonus/end rooms...) | **1-2** | `RandoPickLevel` and `DebugForceLevel` already write arbitrary 24-bit pointers plus the tileset. That's a ready-made injection point. Sub-areas are free, since the 13-byte header carries its own 24-bit alternate-area pointer. Constraints: a level's data must not cross a bank (the stream steps only its low 16 bits), and its sprite lists must share one bank. |
| SMB2U | `$D9/$DA`, with the bank hard-coded `$11` in `RegisterMachine::LdaInd`; three pointer writers; enemy lists from `$11F4BB...` copied to `$1B00`; about 10 side tables indexed by level (cave, gradients, palettes...) plus bank `$15`'s level-data hacks | **5**, plus the side tables | The most work. Doors and sublevel links are index-based, so they work once the port supplies the tables. |

### Design

1. The pack loader lays each custom level out in banks `$40+`. For SMB3,
   no level crosses a bank. The loader keeps a table of
   (game, pack level, area) → 24-bit pointer.
2. Each game gets one small hook at its pointer-writing point. It
   returns the original value unless the area is a pack area.
3. `ForeignStart` gains a "pack level" form, so an SMB3 panel or a game's
   own level order in a pack can name a pack level just as it names a
   vanilla one.
4. **Size caps that remain** (the editor shows them as meters):

   | Game | Cap |
   |---|---|
   | SMB1/SMBLL | Sprite list 256 bytes; 5 simultaneous objects; 5-bit screen skips |
   | SMB3 | 16 screens; sprite list 255 bytes |
   | SMB2U | 10 screens; object stream 256 bytes (an 8-bit index) |

   Lifting these means changing the decoders. That's a later
   enhancement-path step (§12), not needed for v1.
5. **The randomizer never considers pack levels** (the user, 2026-09-30).
   Its pools, seeds, level maps, detours and Archipelago's catalogue are
   the cartridge's levels only, and a pack's hooks are never set in the
   Randomizer or Archipelago modes. Pack content is named in the pack's own
   data (its slots, and E2's map panels), never in
   `Randomizer::ForeignContent`.
   - **The exception is maps, not levels: the randomizer's own overworld**
     (§9a). The port will ship custom SMB3 maps, built with this editor,
     whose panels hold the cartridge's own levels from every game. That is
     internal data of the Randomizer and Archipelago modes, not a pack.

## 3. The SMB3 overworld without its limits

### What actually limits it

| Limit | Where it really lives | Verdict |
|---|---|---|
| **Width, 4 screens** | Not the engine. The layout buffers at `$7E2000`/`$7E4000` already hold **15 screens**, and `DATA_218200`, the column loader, BG1 (64×64, streamed), the camera, and player/sprite X all handle 15-16. The real cap is the **clear bitmap** at `$1D00`: `$40` bytes per player, with `$1D80` right after it. That bitmap is read or written at ~8 sites (the cleared pass, the setters, the hammer, events, game-over masks, both saves). | **Hook + port-side store.** Keep a per-map clear store in the port and answer those ~8 sites from it. The camera cap is an 8-byte table (data). Map pipes store their resume scroll in 3 bits (screens 0-7), which needs one more hook. |
| **Height, 9 rows** | Player and sprite Y are 8-bit with no high byte; panels compare `Y&$F0`; the clear bits are 8 per column; BG1's vertical scroll is fixed. | **Engine rewrite.** Workaround: linked maps (below). |
| **World count, 8 + world 9** | ~40 per-world table reads, the throne room's `world+1`, the whistle's hard-coded world 8, digit glyphs `(world+1)\|$90`. | **Don't lift it: virtualise it** (below). |
| **Map sprites, 9** | RAM already has **14** slots and every loop runs over 14; only the load count is 9. The other 5 are for earned sprites. | **Up to 14 is a one-line hook.** More needs an engine rewrite. |
| **Locks/events** | 17 records, first index per world, clear flags into `$1D00`. | **Data**, once the clears come from the port store. |
| **Per-world exceptions** | World 3's canoe and drawbridge; world 5's graphics, tile animation, cloud, music, no edge scroll, sky tower, palettes; world 7's throne-room mosaic; world 8's darkness, stripe, no N-Spade; world 9's pipes and no pause. | **Turn them into features** (below). |

RAM note: the only spare WRAM is `$7E5950-$7E5FFF` and `$7EA000-$7EFFEF`.
`$7F0000-$7FBFFF` is zeroed on every overworld music reload. So the
clear store and the other new map state are port-side `Game` members,
like `worldClears_` already is. They are not WRAM.

### Design: maps, links and styles

**A pack has any number of maps, joined by links. The engine only ever
sees one map, loaded into a "world slot".**

1. **The active-map overlay.** When a map loads, the pack loader writes
   that map's data into the world slot's entries of SMB3's per-world
   tables: layout, panels, map sprites, events, start position, camera
   cap. The writes go into the sparse ROM with `MapROMRegion`.
   - **Where the data goes.** The tables are read through the data bank
     with 16-bit pointers, so they have to stay in banks `$21`/`$2A`.
     While one map is active, the other worlds' table space is unused,
     so the overlay can pack the active map into **all nine worlds'
     combined table space**. That's far more room than one world had.
   - **Leaving the pack.** The original bytes are put back when the pack
     is left.
   - **No new reading code.** The engine reads its own tables as it
     always has. This is the same trick the level repointing uses.
2. **Map links.** A link is a tile trigger or a panel press that moves
   the player to another map at a chosen spot. The research found it can
   be built entirely from existing code:
   - Trigger it where the step ends (`CODE_238BD5`, where the hand tile
     is checked), or with A on a panel, as world 9's pipes do.
   - Set the world slot, return through `Map_2080B9` (the new-world
     path), then place the player after `InitOverworld`.
   - Map sprites re-initialise on every world entry. The port keeps
     per-map sprite state (defeated Hammer Bros, the airship) and puts it
     back.
   - Links remove the world count and height limits in practice: a
     "tall" area is two linked maps.
3. **Styles.** Each map picks a *style*, which is the world slot it's
   loaded into. That brings that world's built-in behaviour with it:
   "Grass Land" (plain), "Sea Side" (canoe + drawbridge), "Sky Land"
   (clouds, sky graphics, no edge scroll), "Dark Land" (darkness),
   "Warp Zone" (pipes). The per-world exceptions stop being traps and
   become a dropdown.
4. **Width up to 15 screens**, with clears in the port store for every
   screen. **Up to 14 map sprites.**
5. **Map names and numbers are the pack's.** The status bar's world digit
   is hooked, so a pack can have "World 12" or "Mushroom Heights".
6. **Progress** (which panels are cleared, which locks are open, which
   sprites are gone) lives in the pack's own save, keyed per map. It
   never touches vanilla saves or the Enhanced Save layout.

What stays: 9 rows per map, 256 map tile IDs per graphics set, and one
graphics style per map. Truly tall maps and more than 14 sprites are
engine rewrites, listed in §12.

## 4. Testing without fuss

### What the research found

- **The engine can run inside the editor.** It has no singletons. The
  only globals are the fiber and IRQ `thread_local`s, which are safe with
  one thread stepping one machine at a time. Guest engines already run
  second machines in one process, and `RandomizerCheck` already drives a
  `Cartridge` headless through detours.
- **The UI layer can't come along** (a static registry, global CVars). The
  editor doesn't need it.
- **Starting straight in a level already exists.** `BeginDetour` →
  `PrepareDetourLaunch` → `LaunchGame` → each game's `StartForeignLevel`
  skips the title screen and game select entirely. It currently refuses
  without a host game, so a test start is the same chain with no host
  and no snapshot.
- **Results are already produced.** Each game reports cleared, cleared
  boss, died or quit, at a point where the player's RAM is still live.
  That's also where a death position and frame count can be read.
- **The gaps:**
  - No level-jump command-line flag.
  - No drag-and-drop.
  - No file watching.
  - No local IPC (asio is already linked for Archipelago, if it's ever
    needed).
  - Snapshots don't cover a game module's C++ or fiber state, so
    "instant retry" means a fresh start, not restoring a snapshot.

### Design

**In the editor (the main way to test):**

1. **Play button / F5: play right here.** The editor runs the level on
   its own machine, in its own viewport, with sound, starting as the
   selected character and power-up. **Esc** returns to editing exactly
   where you were. No launching, no file saving, no menus.
2. **Test from here.** Right-click the canvas and choose "Play from
   here". The start goes through each game's own mid-level entry, so the
   game builds its own camera and columns: SMB1/SMBLL's halfway-page
   start set to the clicked page; SMB3 and SMB2U's pipe/door entrance
   placement at the clicked spot. It falls back to writing the position
   once the player is active (Dev Tools' `WritePos`). SMB1/SMBLL need the
   game's own entry here, because they scroll by distance walked.
3. **Retry is one key (R).** It's a fresh start with the launch frames
   run uncapped, so it takes a moment rather than a title sequence.
4. **Results on the canvas.** "Cleared in 1:23" or a skull where you
   died, left in place until the next edit.
5. **Test toggles:** character, power-up, star, infinite lives,
   invincibility, and "all panels open" / "mark this panel cleared" for
   maps.
6. **Maps are testable too.** Walk a map in the editor. Entering a panel
   plays its level, whichever game it's from, and comes back.

**In the port (for playing and sharing):**

1. **A `Packs/` folder**, scanned at startup, plus **drag-and-drop** of a
   pack folder or zip onto the window (`SDL_EVENT_DROP_FILE`).
2. **A "Packs" tab** in the Escape menu (`UI::RegisterSection`): pick a
   pack, see its maps and levels, "Play from level..." for any of them.
3. **A "Custom" save set** in game select's L/R switch, saves kept per
   pack (`Save/packs/<id>/`).
4. **`SMASPort --pack <dir> --play <game>:<level>`**, which the editor's
   "Open in the port" button uses.
5. **Live reload:** the port watches the loaded pack's folder. When the
   level being played changes on disk, a toast offers "Reload level"
   (a restart of that level). Watching the folder is enough, so no IPC
   is needed.

## 5. The content pack

A pack is a folder, or the same folder zipped, holding `pack.json` plus
binary chunks in the existing record format (tag + length + payload).

**Setup work first:** move `Writer`/`Reader` out of `Record.cpp`'s
anonymous namespace, and add 32-bit array lengths.

`pack.json` holds:

- the name, author and credits (ExGFX authors and SMW Central music
  porters ask to be credited);
- the format version, the port version it was made with, and an id;
- its mode for each game: **Add** (alongside the originals) or
  **Replace** (§9).

| Chunk | Contents |
|---|---|
| `LVL ` | A custom level, identified **by name**: game, native-format bytes for each of its areas, links between its areas. |
| `MAP ` | One map: style, width, layout, panels (position → content), map sprites, events/locks, start position, links to other maps. |
| `SEQ ` | A game's campaign: its worlds and their levels, vanilla and custom. In Add mode, only what the pack inserts (§9). |
| `MUS ` | An imported track (`.spc`), its name, volume, and an optional "hurry" version (§8). Levels and maps refer to it by name, or to a built-in track by (game, song). |
| `GFX ` / `PAL ` | Graphics and palette changes for a (game, tileset), as patches. |
| `M16 ` | Map16 overrides, for when ExGFX rearranges tiles. |

**Packs never carry Nintendo's bytes.** Levels and maps are the user's
own work, even when started from a vanilla one. Graphics and palettes are
stored as patches against the imported ROM, never as whole banks. This
matches the repo's "no asset bytes" policy and how SMW Central ships BPS
patches.

## 6. The editor

- **Object editing inside levels.** All four games store levels as
  object streams. The user places, drags and resizes objects and sees
  the real decoded result. Painting tiles freely can't work, because no
  general encoder turns a picture into objects. The world map is raw
  tiles, so it gets a plain tile brush.
- **Pictures, not hex.** The object and sprite palettes are thumbnails
  rendered by the real loader. Every object has a name.
- **Start from something.** New levels start from a vanilla level or a
  per-game, per-theme template.
- **Meters instead of errors** for the caps that remain (§2). A plain
  validation strip lists real problems, such as "this panel has no
  level" or "this level has no exit".
- **Undo/redo everywhere, plus autosave.**
- **Structure:** the SDL3/GL/ImGui bootstrap and the PPU → texture code
  move out of `main.cpp` into a shared helper used by both programs. The
  editor opens the same `Assets/` folder as the port, so it needs the ROM
  imported first. The canvas is built from each game's decoded Map16
  buffer:
  - SMB2U: `DebugDecodeLevel`.
  - SMB3: `DebugForceLevel` + `DebugLevelTile`.
  - SMB1/SMBLL: `DebugEnterArea` + scroll-and-collect, as
    `RandomizerCheck`'s `ScanSmbAreas` does.

## 7. ExGFX

1. **Phase 1:**
   - Load raw or LZ2 `.bin` ExGFX. SMB3's decompressor is already
     LC_LZ2-compatible, but it's a `Game` member, so the editor needs a
     small standalone copy.
   - Load `.pal`/`.mw3` palettes.
   - A remap view shows the target tileset's tiles labelled by use
     (ground, pipe, block...) from the Map16 tables. Drag ExGFX tiles
     onto them, and use `M16 ` edits to rearrange metatiles.
   - Graphics are DMAed by ROM address, so a same-size patch needs no
     hook at all.
2. **Phase 2 (enhancement path):** BG guest banks in `Soup::PPU` — a bank
   tag per tilemap word, like `SetBgTints`' — so a pack can use more tiles
   than a level's VRAM holds. Sprite ExGFX goes through the existing OBJ
   guest banks. With no tags set, the PPU's output must stay
   bit-identical.

## 8. Music

Every level area and every map gets a **Music** dropdown with three kinds
of choice: the original, any track from the four games (listed by name,
e.g. "SMB3 — Athletic", "SMB2 — Subspace"), or an imported file.

### Does importing an `.spc` suffice, even with custom samples?

**For playback, yes.**

- **Custom samples come along.** An `.spc` is a snapshot of the whole
  sound chip: all 64KB of its RAM plus the DSP registers. That holds the
  music driver (usually AddmusicK, for SMW Central tracks), the song data
  and every sample, custom ones included. The vendored `Snes_Spc` core
  already loads the format (`Snes_Spc::load_spc`). Nothing has to be
  compiled or converted.
- **Where to get one.** SMW Central's music submissions normally include
  an `.spc` next to the AddmusicK text and samples, so that's what users
  import. Compiling AddmusicK text ourselves isn't needed.

What an `.spc` *can't* do, and how the port covers it:

1. **It can't be told anything.** It's a recording of a running driver,
   not something the game can command. It plays from where it was
   captured and loops by itself. So the port does all the controlling
   from outside:
   - start it when the level's track would start;
   - stop it when the game switches to another song (star, P-switch,
     death, course clear);
   - silence it while the game is paused.
   - The editor's preview has a **start-offset trim** for files captured a
     little late or with silence at the front.
2. **No "hurry up".** SMB1/SMBLL speed their music up when time runs low,
   and a snapshot can't change tempo. A pack can give a second file for
   the hurry version. Otherwise the track keeps its normal speed.
3. **Sound effects still come from the real engine.** This needs research
   (below).

### How it plays: a second sound core

The real SMAS sound engine keeps running exactly as now: it gets every
port write and returns every echo, and it plays every sound effect. When
a level's track is replaced, a **second `Snes_Spc` core** plays the
replacement, and the two are mixed. That second core holds either:

- the imported `.spc`, or
- **for a built-in track from another game**, that game's own engine
  image and music bank, sent the song's ID. This is needed even for most
  cross-game picks: each game uploads only its own music bank when it
  launches, and SMB3 splits its songs across banks, so the track usually
  isn't in the running engine's memory.

**The real engine still "plays" the original song, silently.** Its music
voices are muted with `Snes_Spc::mute_voices`. Every timing the game
depends on — waiting for a fanfare to finish, reading the echo on the
music port — stays exactly as the cartridge's, because the real engine is
still doing all of it. This avoids the risk the roadmap flagged: faking
the engine's "done" states.

**The research item:** music and sound effects share the chip's 8 voices.
A sound effect borrows a music voice and gives it back. So the mute mask
can't be a fixed list of voices. Each frame it has to be "the voices
music owns right now", read from the engine's own bookkeeping in the
sound chip's RAM (the SFX-in-use flags in the disassembly's
`SPC700/Engine.asm`).
- **If that bookkeeping reads cleanly:** the mask is exact, and sound
  effects are never lost.
- **If not, the fallback:** send the real engine "no music" instead of the
  original track, and keep the echoes the game waits on. This is riskier,
  so survey every game's port reads first.

**Other details:**
- A per-track volume slider, because imported tracks vary a lot in
  loudness.
- The second core only exists while a replaced track plays. With no pack,
  nothing changes.
- Across a detour, the music core is the port's own state, so it's
  simply restarted with the host's music when the host comes back.
- Later: OGG with loop points and NSF (ARCHITECTURE "Audio strategy",
  POST_VANILLA_ROADMAP §6) can go in the same slot as another kind of
  imported file.

## 9. Alongside the original games

Each game in a pack is either **Replace** (the pack's campaign is the
game) or **Add** (the vanilla game, plus the pack's levels and worlds).

**They can't collide.** Custom levels live in their own address space
(`$40+`) and their own ID range (§2). Custom maps live in the port's map
store (§3). Vanilla data is never overwritten, except for the active-map
overlay, which restores the original bytes when it unloads. In Add mode,
a vanilla level is a vanilla level.

**Where the new content goes, per game:**

- **SMB3:** the map graph (§3) takes vanilla worlds as nodes too.
  "Vanilla world 1" is a node that reads the ROM's own data, and custom
  maps link to and from it. Three ways in, all pack choices:
  1. **The warp zone as a hub.** World 9's pipes already send the player
     to a world picked by data, so a pack can add pipes that lead to its
     own maps. **Recommended default.**
  2. **A link added to a vanilla map.** A small map patch puts one tile
     or panel on, say, world 1, and leaves the rest of the map as it was.
  3. **After world 8.** The throne room / ending continues into the
     pack's worlds instead of ending.
- **SMB1 / The Lost Levels:** extra worlds after 8-4 (and after SMBLL's
  D-4), or inserted between vanilla worlds. The world-advance hook sends
  the player on through the pack's campaign rather than to the ending.
  The level preview shows the pack's name or number for the world.
  SMBLL's worlds 9 and A-D, and the randomizer's "Worlds played" setting,
  are precedent for chaining worlds.
- **SMB2:** extra levels after a world's last level, or extra worlds after
  7-2, through the same kind of hook.

**Saves and packs:**

- **The Normal save set is never touched.** A vanilla file stays
  byte-exact.
- An Add pack plays in the **Custom** save set. Its file starts at the
  vanilla 1-1 with the pack's additions reachable. Progress is kept in
  two parts:
  - vanilla worlds: the usual save bytes;
  - custom levels and maps: the pack's store (`Save/packs/<id>/`).
- **One pack at a time in v1.** Pack IDs are namespaced, so stacking
  several Add packs is possible later.

## 9a. The randomizer's own overworld (internal)

The user's goal (2026-09-30): a custom SMB3 **Warp Zone overworld**, built
with this editor, through which SMB3 reaches SMB1's, The Lost Levels' and
SMB2's levels in the Randomizer and Archipelago modes. It needs some
randomizer support, all of it internal. Players never author it and
packs never touch it.

**What it is:**

- **One or more SMB3 maps that ship with the port.** They hold only map
  data: the layout as SMB3's own tile numbers, panels, map sprites, locks
  and links. None of the cartridge's bytes are in them, so they can live in
  the repo (say `Source/Randomizer/Maps/`), saved in the editor's map
  format.
- **Its panels hold the cartridge's levels, never pack levels** (§2 item
  5). A panel is a randomizer slot. The generator deals it a level, which
  can be another game's (`Randomizer::ForeignContent`, played as a detour,
  R4) or SMB3's own.
- **Reached the way §3/§9's warp-zone hub is:** world 9's pipes, or as the
  run's own map. It is used only in the Randomizer and Archipelago modes.

**What it needs, beyond the editor's own map work (E2, E3):**

1. **A panel kind "randomizer slot"** in the map format. E2 should keep
   room for it, so that a panel's content is either a level reference (a
   pack's maps) or a slot the run fills. Only the randomizer's maps use
   the second kind; the editor offers it only in an internal mode.
2. **Slots in the catalogue.** The hub's panels join `Randomizer::Levels`
   (or a sibling list) as slots that can receive any game's levels, so the
   generator, the level map and `ValidLevelMap` treat them like any other
   slot. Seeds made before the hub existed must stay as they were, so this
   is a generator/settings version step, as earlier pool changes were.
3. **Progress in the run's save.** The hub's clears, locks and map-sprite
   state go in the randomized file (the records/EX block), not a pack
   store. They follow the same "keyed per map" shape as §3 item 6.
4. **Logic for Archipelago.** `RandomizerCheck --smb3-map` (which builds
   `Smb3Map.json` from the port's own map engine) must also extract the
   hub's maps, so the APWorld gets their regions and entrances. The
   access rules (`SlotAccess`, `WorldAccess`) apply to hub panels too.
5. **No new checks are needed.** Locations are named by the level's
   original place, so clearing SMB1's 4-2 on the hub is still "SMB1 4-2
   clear". Optional extras (an item that opens a hub map) are randomizer
   decisions, not the editor's.

**What it does not need:** packs, Custom mode, the Packs tab or live
reload. The editor authors and tests the maps; the port ships them as
data.

**How it ships (2026-10-02, `docs/RELEASE.md`):** compiled into
`SMASPort.exe`, not installed as a folder, since seeds and the APWorld's
logic depend on its exact contents. The user's aim for it: from SMB3, the
hub reaches every level of all four games, each panel's level dealt by
the level shuffle.

**When:** after E3, which brings links, the warp-zone hub and maps
alongside the vanilla worlds. It is planned together with
`docs/RANDOMIZER_PLAN.md`. Until then, the only thing to keep in mind is
item 1 when E2 designs the map format.

## 10. Milestones

Sizes are relative. **S** ≈ one focused unit, like an R6 sub-step.
**M** ≈ a few units, like R3 for one game. **L** ≈ an M-sized piece of
work several times over, like a game's M3.

| # | Milestone | Size | Done when |
|---|---|---|---|
| **E0** | Port runtime: the pack loader, the `$40+` layout, repointing for **SMB1, SMBLL and SMB3**, pack-level content IDs, the no-host test start, the Custom save set, `Packs/` + drag-and-drop + the Packs tab + `--pack --play`, live reload | M | No pack: every gate IDENTICAL. **Relocation A/B:** a vanilla level re-encoded into `$40+` plays with the same `--state-digest` as the original. |
| **E1** | Editor shell + in-editor play: F5, test from here, R to retry, results on the canvas, test toggles | M | Any vanilla level of the three games plays inside the editor window and returns to it. |
| **E2** | Map editor, v1: tile brush, panels → any content, map sprites (9), events/locks, the start anywhere, **styles** (preset + toggles), the **active-map overlay**, **any number of maps** (per-map clears, campaign order, links, the map's own number) | M+ | **Overlay A/B:** vanilla world 1, loaded as a pack map, gives the same state digest as the faithful load. A custom map whose panels open all four games plays start to finish. |
| **E3** | Maps without limits, and alongside the originals: **15-screen** width (the clear store's ~8 hooks) and the pipe-scroll hook, per-map sprite state, more than 9 map sprites, **vanilla worlds as map nodes**, the **warp-zone hub**, map patches, continuing after world 8, SMB3's **Add mode** | M | A pack of 12 linked maps, some 15 screens wide, plays and saves correctly, both in Replace mode and in Add mode reached from the vanilla warp zone. |
| **E4** | Music: the voice-ownership research, the second sound core with the real engine's music muted, the catalogue of every game's tracks by name, `.spc` import with trim, volume and a hurry file, the Music dropdowns | M | A level plays an imported SMW Central `.spc` with custom samples while every sound effect still plays. Timing A/B: the same run with and without the replacement has the same state digest (the game can't tell). |
| **E5** | SMB1 + SMBLL level editor (one shared format), and their **campaigns**: the world-advance hook, extra or inserted worlds, the preview's world names, Add mode | M | Round trip: every vanilla area decodes, re-encodes byte-identically and renders the same. A new level plays, and an Add pack's world 9 follows vanilla 8-4. |
| **E6** | ExGFX, phase 1 | M | An SMW ExGFX ground set reskins SMB1 1-1 and SMB3's grass levels; nothing changes without the pack. |
| **E7** | SMB3 level editor: 3/4-byte objects catalogued per tileset (~15 object sets), alternate areas, sprites, the 13-byte header | L | Same round trip over all 211 levels/areas. |
| **E8** | SMB2U: its repointing (5 hooks + side tables), its level editor and its campaign hooks | M+M | Relocation A/B, then the round trip over all 115 sublevel cases. |
| **E9** | ExGFX, phase 2 (BG guest banks, sprite ExGFX) | L | A pack past the VRAM budget; untagged PPU output bit-identical. |

**Order: E0 → E1 → E2 → E3 → E4 → E5 → E6 → E7 → E8 → E9.** The
randomizer's own overworld (§9a) can follow E3 at any point; it is
randomizer work that uses the editor's map format.

- **E0 and E1 first**, so every later milestone is tested the painless
  way from day one.
- **Maps next**, because they deliver the headline: an unrestricted
  overworld that crosses into every game and sits alongside the vanilla
  worlds, using vanilla levels only.
- **Music early.** It's independent of the level editors and useful at
  once: a map or vanilla level with new music is already a pack.
- **SMB2U last among the level editors**, because its repointing is the
  most invasive.

**Overall:** somewhat larger than the randomizer's R0-R4, without the
Archipelago work. E0 carries the most risk, because it touches the
loaders. E4's voice-ownership question is the one real unknown. After
that it's mostly editor-side work, checked by round trips and A/B digests
rather than console traces.

## 11. Verification

- **No-pack gate:** every existing trace and `wram_gate.py` stays
  IDENTICAL.
- **Relocation A/B (E0, E8):** a vanilla level played from `$40+` has the
  same state digest, frame for frame.
- **Overlay A/B (E2):** a vanilla world played as a pack map has the same
  state digest.
- **Music A/B (E4):** a replaced track leaves the game's state digest
  unchanged. Only the audio differs.
- **Round trip per game:** decode every vanilla area, re-encode it,
  compare bytes, then render both and compare pixels.
- **A/B-prove each new check** once by breaking the feature it guards, so
  it can't pass vacuously.
- **Play-testing** in the Release build. By the project's rule, the
  editor stays a release candidate until outside testers have used it.

## 12. Later, and what to expect

- **ExGFX reskins tiles; it doesn't add behaviour.** A tile's behaviour
  comes from its metatile number, so a reskinned brick still breaks like
  a brick. SMW's "acts like" settings and custom blocks don't carry over.
  SMW's layouts (GFX00-33) don't line up with any SMAS tileset, which is
  why phase 1 is a remapping tool, not a drop-in.
- **Past the remaining caps** (enhancement path, each a decoder or engine
  change):
  - taller maps (a Y high byte through the map engine);
  - more than 14 map sprites;
  - longer SMB2U/SMB3 levels;
  - bigger SMB1/SMBLL sprite lists.
- **More music formats** (OGG with loop points, NSF) in the same slot as
  `.spc`. A pack-wide override for shared songs (star, P-switch).
- **Several Add packs at once.** Their IDs are namespaced, so they can
  stack.

## 13. Decisions for the user

1. Same repo with an `Editor/` target (recommended) or a separate repo.
2. v1 overworld: linked maps up to 15 screens wide with styles
   (recommended), or also start the engine work for tall maps.
3. ExGFX scope for v1: backgrounds/foreground only (recommended), or
   sprites too.
4. The default way into an SMB3 Add pack's worlds: the warp-zone hub
   (recommended), a link on a vanilla map, or after world 8. Packs can
   choose any of them; this is only the default.

## 14. Progress

### E0, step 1: the level-source hooks (2026-09-30)

Every game but SMB2U can now play a level from any address, and this is
verified. Nothing here is visible to players yet: nothing sets these
options except the probes.

- **The hooks** (`Source/Games/Common/LevelSource.h`):
  - **SMB1 and The Lost Levels:** `Options::levelSource`, applied in
    `LoadLevelHeader` (`ApplyLevelSource`). It sees each area's byte,
    world, level and hard-mode flag, and may replace the object stream
    (`$FA-$FC`) and the sprite list (`$FD-$FF`). `$DB`, `$BA` and the A-D
    remap stay the cartridge's, keyed on the area byte.
  - **SMB3:** `Options::levelSource`, applied in `LevelFromMap_CODE_208691`
    after the randomizer's pick and before `DebugForceLevel`. It sees the
    world, the map position (keyed like `Randomizer::LevelEntry::id`) and
    the map sprite being entered. It may replace the level pointer, the
    sprite list and the tileset. The current and "previous" pointers move
    together, including the previous sprite list's bank (`$023C`). The
    cartridge's own pick never writes that byte, because every vanilla list
    shares one bank.
- **Finding: SMB3 recognises some levels by address.**
  - `CODE_22E134` picks the Layer 3 water height by comparing the previous
    level pointer, bank included, against 14 specific levels.
  - `CODE_20E742` checks one level's low 16 bits.
  - A moved level loses that behaviour. So SMB3 also has
    `Options::levelIdentity`, the address those two checks see, which the
    game hands to its register machines (`RegisterMachine::levelIdentity`).
  - A pack's copy of a vanilla level answers as the original. Later, a pack
    level can borrow one, which is how the editor can offer "water like
    3-1".
  - With no pack, both checks read exactly the bytes they always did.
- **The relocation A/B**, SMB1 and The Lost Levels
  (`Tools/Smb1PlayerProbe/relocation_ab.py`):
  - Setup: the level-data bank halves are copied `$40` banks up, and every
    area is pointed there.
  - Result: all 152 of `wram_gate.py`'s probe runs are identical under
    `--state-digest`, with the three pointer-bank bytes masked. 216 area
    loads were relocated.
  - Controls: unmasked, the only difference is page 0; with the copy
    blanked, play changes.
- **The relocation A/B, SMB3** (`Smb3Probe --panel-ab 60`):
  - Setup: a faithful rig and a relocated one run side by side through all
    81 catalogue levels. 77 are entered for real: game select, the panel,
    A, then 60 frames running and jumping. The other 4 are map-sprite
    levels that position entry doesn't reach.
  - Result: every byte of WRAM, VRAM, CGRAM and OAM is compared each frame,
    and all 77 levels are identical.
  - The only allowed differences are the four pointer banks and exact
    copies of one: a `$2x` bank on the faithful side and `$6x` on the
    relocated side. The run found one such copy, a six-row tilemap column
    at VRAM `$C22D-$C373`.
  - Controls: `--blank` makes every level differ. `--no-identity` makes
    exactly the 9 address-keyed water levels differ (at `$02C1`, the water
    height).
- **No-pack gates:** `wram_gate.py` 154/154 IDENTICAL, `Smb3Probe --check`
  PASS.

### E0, step 2: the pack library (2026-09-30)

A pack can now be written, read, laid out and played. SMB1, The Lost
Levels and SMB3 each play a pack of their own vanilla levels exactly as the
cartridge.

- **`Source/Packs/`** (in `smas_engine`):
  - **`ChunkIO`:** the record format with 32-bit lengths.
  - **`Pack`:** the model, plus the folder on disk: `pack.json` for people
    (name, author, credits, format version, the slots) and `content.bin`
    for the level bytes. Newer formats, truncated files and slots naming a
    missing level are refused.
  - **`Layout`:** places bytes in banks `$40-$7D`, never across a bank.
    Identical blobs share one place. Reservations come first, so an SMB3
    header can name an area placed later.
  - **`Runtime`** (`Installed`): lays a pack out, maps it onto the bus and
    hands out each game's options.
  - **`Vanilla`:** reads a slot's level out of the cartridge, following its
    loader. This is what the editor's "start from a vanilla level" will use.
- **A second SMB1/SMBLL hook:** `Options::levelEntry` in `ReadLevelIDByte`,
  which every entry to a level goes through. A pack level in a slot starts
  in its own area, with that area's own type.
- **Finding: a slot is a level-ID table entry.** The game reads entry
  `start[world] + index`, and it passes through (world `w`, index 4) on its
  way into world `w+1`. Those two name the same entry, so the runtime keys
  slots by entry. Without that, six area loads in the sweep (4-1, 6-1 and
  four of The Lost Levels' first levels) missed the pack.
- **Finding: SMBLL's level-ID table is 58 bytes, not 70.** The 12 bytes
  before `DATA_0EC4EC` belong to another table.
- **Verified:**
  - `PackCheck` checks the format (a round trip of more than 64 KB, four
    kinds of damaged or invalid file refused) and the layout (placement
    rules, sharing, capacity 62 x 32 KB, an SMB3 header patched to its
    second area, identity, panels left alone). 60 repeated runs came back
    clean after a dangling-reference bug in the check itself was fixed.
  - **SMB1 and The Lost Levels:** `PackCheck --make-vanilla` builds all 94
    slots (632 areas, 32 KB once shared). `relocation_ab.py --pack` gives
    152/152 identical, with all 216 area loads from the pack. A tampered
    pack changes play.
  - **SMB3:** `Smb3Probe --panel-ab 60 --vanilla-pack` records the
    cartridge's pick for all 77 enterable panels, builds a pack from them
    and plays it side by side: 77/77 identical, from memory and again from
    disk (`--pack`). The only differences are copies of the pointers, which
    SMB3 writes as all three bytes into one tilemap column at VRAM
    `$C22B-$C373`. `--tamper` changes all 77 levels.
  - **Unchanged:** the relocation A/Bs (152/152, 77/77), `wram_gate.py`
    154/154 IDENTICAL, `Smb3Probe --check` PASS.

### E0, step 3: starting straight in a level (2026-09-30)

- **`Cartridge::StartTestLevel(gameX2, ForeignStart)`.** This is the
  detour's launch (`Boot::PrepareDetourLaunch`, the game's
  `StartForeignLevel`), now shared through `StartForeignModule`, with no
  host. Whatever was running is dropped.
  - Each end of the level (cleared, boss, died) is kept for
    `TakeTestResults` with its frame count, and the level starts again.
  - A quit (the pause menu's END, X/Y) ends testing and goes to the title.
  - `ReturnToShell` also ends testing.
- **`Packs/PlaySpec`:** `smb1:1-2`, `smbll:A-1`, `smb2:4-3`, `smb3:1-1` or
  `smb3:#0204`, resolved against the randomizer's catalogue.
- **The app:**
  - `SMASPort --pack DIR` installs the pack once the assets are mapped,
    before the cartridge exists.
  - `UI::ApplyGameOptions` hands each game the pack's options every frame
    (`UIContext::pack`).
  - `--play SPEC` starts the level as soon as the cartridge is built and
    logs each result ("Test level smb1:1-2: died after 12.3 s").
  - A `--play` session never writes SRAM to `Save/`, because the test start
    writes its level into SRAM's save buffer.
- **Verified:** `PackCheck --test-start build/packs/vanilla-smb` covers 8
  cases across all four games: SMB1 1-1 and 1-2 (from the pack), SMBLL 1-1
  and A-1, SMB2 1-1 and 4-3, SMB3 1-1 by catalogue and by panel.
  - Each starts from power-on with no title, reaches the player in control
    in 150-250 frames, takes a DeathLink kill (carried out only when the
    player is in control), reports the death and starts again, twice.
  - Malformed specs are refused with a reason.
  - `RandomizerCheck --only detour` PASS (the shared launch),
    `wram_gate.py` 154/154, `Smb3Probe --check` PASS, the pack A/B
    152/152.
- **Not yet tried in the app's window:** the headless check covers the
  cartridge, but the app's own glue (arguments, install, per-frame options,
  logging) has only been built. A first run:
  `SMASPort --pack build/packs/vanilla-smb --play smb1:1-2`.

### E0, step 4: the Packs folder and the Packs tab (2026-09-30)

- **`Packs/`** (beside `Save/`, git-ignored: a pack built from vanilla
  levels holds the cartridge's bytes). `Packs/Library` scans it, imports a
  dropped pack folder (it must load; a folder that is not a pack is
  refused), clears the free banks (`ClearExpansion`), and names and starts
  a pack's slots: an SMB1/SMBLL slot's start takes the level the game shows,
  which skips the intro areas (area `$29`, 1-2's pipe).
- **The app:**
  - The pack in use is remembered in the CVar `gPacks.Active`.
  - Switching packs (`UIContext::setActivePack`) clears the banks,
    installs the new pack and restarts the cartridge.
  - A folder dropped on the window (`SDL_EVENT_DROP_FILE`) is imported and
    used.
  - Neither the per-second save nor the exit save writes SRAM to disk while
    `Cartridge::Testing()`.
- **The Packs tab** (`UI/Sections/Packs.cpp`) has three parts:
  - **In use:** the current pack, with Stop, Look for new packs and Open
    the Packs folder.
  - **Your packs:** each pack's name, author, folder, level counts,
    credits and a Use button.
  - **Play a level:** every slot of the pack in use, with a Play button
    that closes the menu and starts the level.
- **Testing leaves SRAM as it found it.** `StartTestLevel` keeps SRAM as
  testing began, and `EndTesting` (the quit, any return to the shell, the
  cartridge's destructor) puts it back.
- **Two existing bugs found by driving the app, both fixed:**
  - **The app's restart left WRAM as it was.** `Boot::Init` relies on
    zeroed WRAM and never clears `$7FFF00`, so a Reset (or a pack switch)
    while a game or an attract demo ran left the new cartridge dispatching
    that game's module with none of its set-up: a garbled screen.
    `ResetBoot` now zeroes WRAM before building the cartridge. Shown both
    ways in the app: with the fix off, Reset during the SMBLL demo was
    garbled; with it on, Reset during the SMB1 demo returned to the title.
  - **`Boot::Init` skipped `CODE_00803B`'s own stores** (a TODO): the
    attract demo's counter and running flag in SRAM (`$701FF0`/`$701FF2`),
    and `$8000` to `$0150`/`$0152`, `$0154` zeroed (`STA.w` with DB `$00`:
    low WRAM, whatever the labels say). A session closed during a demo
    left the running flag in `Save/`. The demo order also depended on the
    last session; it now starts from SMB1's demo after power-on, as the
    cartridge does.
    - `wram_gate.py`: 152 of 154 runs differ only in WRAM page `$01`
      (those stores, checked with the page masked), and the two demo runs
      only by the demo order. `smbll.demo` grew to 8500 frames so it still
      reaches SMBLL's demo (now second).
    - The baseline was re-captured, with the old one kept as
      `out_v3_pre_power_on_demo_clear`.
- **Verified:**
  - `PackCheck --library` (scan, import, refusal, `ClearExpansion`, slot
    names 1-2 / 1-2's intro / A-1, starts).
  - `--test-start`: in all nine cases SRAM changed during the test and was
    back as it was after, the cartridge dropped mid-test. The ninth case
    boots over SRAM with the demo flag set.
  - In the app: the tab lists `Packs/vanilla-smb`; Use installs it and
    restarts; Play starts 1-1 from the pack; Stop goes back to the original
    games. `Save/`'s files are untouched apart from `global.sav`'s one
    write of the power-on clear.
- **Not tried in the app:** drag-and-drop (an OLE drop can't be scripted
  here). `ImportIntoLibrary` is covered by `--library`, and the event only
  calls it.
- **Open:** in the run before the power-on fix, Play once ended in "quit"
  after 3.4 s. The likeliest cause is that demo flag (a session I had
  killed mid-demo had saved it), and it has not recurred since the fix. But
  a headless boot over the flag did not reproduce it, so it is not proven.

### E0, step 5: the Custom save set (2026-09-30)

- **A fourth save mode, Custom** (`Games::SMAS::SaveMode::Custom`), last in
  game select's L/R cycle and in it only while a pack is in use
  (`StepSaveMode(..., withCustom)`). Its label is green.
- **A pack's levels play only there**, and in a level started from the
  Packs tab or `--play` (`Cartridge::Testing()`). `UI::ApplyGameOptions`
  hands the games the pack's hooks on those terms alone, and never during
  an attract demo (`$701FF2`), whose canned inputs are for the cartridge's
  levels. **Normal is always the original games**, with a pack in use or
  not, and the Randomizer and Archipelago modes are untouched.
- **Each pack has its own files**, in `Save/packs/<id>-<hash>/`
  (`SaveData::CustomSetDirectory`, the same tidying as an Archipelago
  slot's folder): `fileNcustom.sav`, `fileNexcustom.sav`,
  `globalcustom.sav`, written only once they hold more than a NEW file.
  The set is the pack's `id`, or its folder's name when it has none
  (`Packs::SaveSetName`). Custom has no randomizer records
  (`ModeHasRecords`).
- **The app** (`SyncCustomSaves` in `main.cpp`):
  - "Use this pack" (and a dropped pack) switches to the pack's set and to
    Custom mode; "Stop using it" goes back to Normal.
  - The cartridge is dropped first, so a test level's SRAM is put back
    before any set is written.
  - At startup the set is chosen before SRAM loads. A session left in
    Custom mode with no pack that loads starts in Normal.
  - A `--play` session writes no saves, so it never switches sets.
- **Verified:**
  - `PackCheck --save-sets`: two packs' sets and Normal's kept apart
    through every switch, on disk too, and reopened by a fresh start; the
    L/R cycle. A/B: with `ModeDirectory` ignoring the pack, 3 checks fail.
  - `RandomizerCheck` PASS (its save-mode checks run the three-mode cycle).
  - In the app, with a tampered pack (each area's timer changed):
    - "Use this pack" restarts in CUSTOM MODE, with four NEW files;
    - SMB1 1-1 starts with TIME 299 in Custom and 399 in Normal (R), where
      your own files are as they were;
    - switching to the vanilla pack gives it a set of its own, and its 1-1
      plays 399;
    - "Stop using it" returns to Normal.
  - `Save/` and `settings.ini` were backed up before and restored after.
- **Seen once, not reproduced:** on the first try, SMB1's title did not
  start on three Start presses. In three later tries, the same route
  started every time. The likeliest cause is the test driver's 80 ms key
  taps, but this is not proven.

### E0, step 6: live reload (2026-09-30)

- **Watching:** once a second, with the save check, the app compares the
  installed pack's `pack.json` and `content.bin` times with those read at
  install (`WatchPack` in `main.cpp`).
  - The times are taken before the pack is read, so a write meanwhile shows
    as a change.
  - A pack that changed but doesn't load (half written) is tried again once
    its files move on. The Packs tab says why it can't be used.
  - A pack that loads equal to the installed one (saved again, nothing new)
    is left alone.
- **What a change does depends on what is playing:**
  - **Testing** (Play, `--play`): the level under test starts again with
    the new pack, straight away (`Cartridge::TestedLevel`). This is the
    editor's loop: save, and the port is already playing the new version.
  - **A Custom-mode game playing the pack's levels:** a notice over the
    game picture (`UI::DrawPackReloadNotice`) offers **Reload**, which
    restarts at the title (saves kept), or **Not now**. A level reads its
    stream from the banks while it scrolls, so swapping them under it isn't
    safe, and the player decides when to lose their place.
  - **Otherwise** (the shell, an attract demo, another mode's games),
    nothing reads the pack, so it is reinstalled where it is. A postponed
    reload is applied this way as soon as the player leaves the game.
- The Packs tab reads the pack again after any install (`packGeneration`).
- **Verified in the app**, with the tampered pack's `content.bin` copied
  over a scratch pack's (the tampered 1-1 starts at TIME 300):
  - `--pack <scratch> --play smb1:1-1`: the copy restarted the level at 300;
    re-saving the same bytes did nothing; copying the vanilla bytes back
    restarted it at 400; a truncated `content.bin` did nothing until it was
    whole.
  - A library pack in Custom mode, in 1-1: the notice appeared and the game
    played on. After **Not now**, the notice went away; after leaving the
    game (Reset), the log said "reinstalled" and 1-1 started at 300. After
    another change, **Reload** restarted at the splash.
  - `Save/` and `settings.ini` were backed up before and restored after.

### E0, step 7: pack-level content IDs (2026-09-30)

- **A pack level's content ID is its index in `Pack::levels`.** Slots name
  levels by name in `pack.json`, and the editor will keep names stable, so
  an index is only ever resolved against the pack that is installed.
- **`ForeignStart::packLevel`:** a start can name a pack level. The game
  plays that level whatever its slot holds, for as long as the start lasts:
  - SMB1/SMBLL keep it (`foreignPackLevel_`) and pass it in both level-source
    queries (`SmbAreaQuery::packLevel`);
  - SMB3 passes its `foreignStart_`'s (`Smb3LevelQuery::packLevel`).
- **The runtime places every level once**, whether a slot plays it or not,
  and slots point at levels by index. A query with a `packLevel` gets that
  level; one without gets its slot's, as before.
- **`Packs::RequestForLevel(bus, pack, index)`:** the start for a level by
  itself. It uses the first slot that plays it, else its game's 1-1, so the
  game's counters and world rules are that slot's and the level is the
  pack's.
- **The app:**
  - The Packs tab lists every level, with Play and where it is slotted ("in
    1-2", or "in no slot").
  - `--play level:<name>` starts a level by name (the editor's "Open in the
    port" for a level not placed anywhere yet). An unknown name is logged
    and nothing starts.
  - Live reload finds a tested pack level again by name, so it follows the
    level when the editor adds or moves others.
- **Not the randomizer's.** Pack levels never enter the randomizer's
  pools, seeds or level maps (design item 5 in §2).
  - **Test levels are no file's.** Before this, a Play started while game
    select was in Randomizer or Archipelago mode still got the running file's
    options: its level map could reroute the test, and its checks,
    Archipelago items and a DeathLink could be taken. Now `RunningFile` and
    `HasRecords` (`UI/SaveModes.cpp`) see no file while
    `Cartridge::Testing()`, and every randomizer option, check, item, colour
    and DeathLink goes through them.
  - The one explicit `ApplyGameOptions` at a test's start ran before
    `StartTestLevel`, while `Testing()` was still false. It now runs just
    after, in the Packs tab, `--play` and live reload. Checked by reading
    every path and a clean build. It was not driven in the app: that needs a
    seeded file whose level map moves the tested level. E2's map panels will
  name pack levels in the pack's own map data and produce the start form
  above; `Randomizer::ForeignContent` stays the cartridge's levels only.
- **Verified:**
  - `PackCheck --content-ids build/packs/vanilla-smb3` (now in PackCheck's
    default set, SMB1 and SMBLL only without the argument). A pack holds 1-1
    in its slot and, in no slot, a copy with another header timer. Started
    by content ID, SMB1 and The Lost Levels play the copy (`$0715`, the
    header's timer setting, is 2), and the control without `packLevel`
    plays the slot's 1-1 (1). SMB3, with every slot dropped, enters the
    pack's level (the kept level pointer `$1EBD` is in bank `$40`); the
    control enters the cartridge's (`$24`).
  - A/B: with the runtime ignoring `packLevel`, all three by-ID cases fail.
  - In the app: `--play "level:smb1 0.3"` starts 1-3 from the vanilla pack;
    an unknown name logs "the pack in use has no level of that name".
  - The runtime now places levels differently, so the A/Bs were rerun:
    `wram_gate.py` 154/154, the pack and relocation A/Bs 152/152, SMB3's
    `--panel-ab --vanilla-pack` and `--pack` 77/77, `Smb3Probe --check`,
    `PackCheck` (every mode) and `RandomizerCheck` PASS.

**E0 is complete.** Next is E1, the editor shell and in-editor play.

SMB2U's hooks stay with E8.

### E1: the steps

E1's done-when (any vanilla level of the three games plays inside the
editor window and returns to it) comes early. "Test from here" and
results on the canvas need a level canvas, which is its own step:

1. **The shell and in-editor play.** A shared platform library, the
   `SMASEditor` program, a level list, F5 / R / Esc, and the test results.
   Meets the done-when.
2. **Test toggles:** character, power-up, star, infinite lives,
   invincibility (the randomizer's `ForeignPlayer` and `star` already carry
   the first three into a start).
3. **The level canvas:** each game's decoded level drawn whole (§6,
   "Structure"), scrollable and zoomable, read-only for now.
4. **Test from here** and **results on the canvas:** a right-click start at
   a spot (§4's mid-level entries), and the skull or "cleared in 1:23" left
   where it happened.
5. **Packs in the editor:** open a pack, list its levels and slots, play
   them (`ForeignStart::packLevel`), save it back, and "Open in the port"
   (`--pack --play level:<name>`).

### E1, step 1: the shell and in-editor play (2026-09-30)

- **`smas_platform`, a library both programs link** (§6's "Structure"):
  - `Platform/Host.h`: the SDL3 window with its OpenGL 3.3 context and
    ImGui (`HostWindow`), the game picture's texture and placement
    (`PictureTexture`, `PictureRect`), and the audio device fed a game
    frame at a time with its queue servo (`AudioOut`).
  - `Platform/Machine.h`: libSoup's pieces on one bus (`Machine`), the
    assets a cartridge is built from (`LoadGameAssets`), and the power-on
    with zeroed WRAM (`PowerOnCartridge`). No SDL. `ClearVRAMAndCGRAM`
    moved here from `SyntheticPattern`.
  - `main.cpp` refers to them through local references (`Soup::Bus& bus =
    machine.bus;`), so the rest of the port reads as before: 50 lines in,
    270 out.
- **`SMASEditor`** (`Source/Editor/main.cpp`):
  - the level list of SMB1, The Lost Levels and SMB3 from
    `Randomizer::Levels` (used only as a list of the cartridge's levels);
  - **F5** or a level's Play plays it in the viewport on the editor's own
    machine, with sound; **R** starts it again; **Esc** comes back to
    editing with a fresh power-on;
  - each end of a test is listed with its time, and the pause menu's END
    also comes back;
  - it writes nothing: no saves, no settings, no ImGui layout file.
- **`SMASEditor --self-test`** drives that path with no input and a hidden
  window. In each game it plays 1-1, waits for the player to be in control
  with the picture lit, kills him, requires the death in the list, retries
  and comes back. All three pass. A/B: with the results not collected,
  all three fail.
  - **SMB1 puts the player in control while the screen is still dark**,
    between the preview's fade-out and the level's fade-in (frame 218,
    brightness 1 and falling). So the check takes the brightest frame of
    the run, not the last one.
- **The port after the move:** builds clean, and `--play smb3:1-1` comes
  up in the level with its picture. The engine is untouched, so the gates
  are not rerun.
- **Not driven by hand:** the editor's keys and mouse. The desktop was in
  use, so no input was sent to it; the self-test calls the same functions
  the keys do.

### E1, step 2: the test toggles (2026-09-30)

- **Character** (Mario or Luigi), **power-up** (each game's own list:
  SMB1/SMBLL Small/Super/Fire, SMB3 up to Hammer) and **star from the
  start**. These are `ForeignStart`'s `player` and `star`, which every
  game's level start already honours. They go into the next start, and R
  takes them as they are now.
- **Invincible**, acting at once. It is the Dev Tools' cheat, now shared:
  `Games/Common/PlayerCheats.h` (`PlayerInNormalPlay`, `KeepInvulnerable`:
  each game's post-hit timer kept running, so pits still kill).
  `UI/GameTools.cpp` calls the same two functions, so the addresses live in
  one place.
- **No "infinite lives" toggle:** a test never spends a life, since a death
  starts the level again. The editor says so under the toggles.
- **Verified** (`SMASEditor --self-test`, all PASS):
  - the toggles reach the game: as Luigi with Fire and a star in SMB1 and
    The Lost Levels (`$0753` 1, `$0756` 2, the star timer `$07AF` at 35),
    and as Luigi with the Raccoon in SMB3 (`$0726` 1, `$BB` 3);
  - invincibility both ways, small Mario holding Right in 1-1: SMB1 1 death
    without and 0 with; SMB3 2 without and 0 with. The Lost Levels' 1-1 has
    no enemy in his way (he stops at the first pipe, X `$0262`), so there the
    check is the hurt timer held through normal play with the toggle and not
    without. It is the same branch of `KeepInvulnerable` as SMB1's.
  - The star is given on the level's first frame of play, a frame or two
    after the first frame `PlayerInNormalPlay` sees, so the check takes the
    timer's highest value over a second.

### E1, step 3, first half: the canvas for SMB1 and The Lost Levels (2026-09-30)

- **`Editor/Canvas.h`, `BuildSmbCanvas`:** the selected level drawn whole,
  as its own game decodes it.
  - The level is entered by the test start. The game's own column pipeline
    then builds ahead a metatile at a time (`DebugScrollOneMetatile`, the
    steps the camera triggers; RandomizerCheck's pickup scanner walks the
    same way).
  - After each step's VBlank, the new columns are read out of BG1's tilemap
    in VRAM. That is the game's own Map16 conversion, so the canvas needs no
    per-game tile tables.
  - They are drawn with VRAM's 4bpp characters and CGRAM's palettes over
    the backdrop colour (black: SMAS paints the sky with a gradient, not
    colour 0).
  - The canvas stops a screen past the column where the object stream
    reaches `$FD` (`ReadLevelData` at `$FA-$FC` + `$072C`, the parser's own
    test). Past an area's last object the ground keeps being filled, so
    blank columns could not mark the end.
  - It shows the area the level starts in. Layers 2 and 3 (hills, clouds,
    the water surface) and the sprites are not drawn yet.
- **In the editor:** selecting a level (outside play) builds its canvas,
  shown a texture per screen, scrolled with the wheel, the bar or a middle
  drag, and zoomed to fit or 1x-4x. A build takes well under a second.
- **Verified** (`SMASEditor --self-test`):
  - 1-1 of both games: 15 and 14 screens, looked at whole (`--canvas-dump`
    writes .bmp files): every pipe, block, pit, staircase, the flagpole and
    the castles, ending just past the castle.
  - Every level of both builds (32 and 52). 1-2, 2-2, 1-4 and others were
    looked at. The only identical canvases are areas the games reuse: SMB1's
    1-3/5-3, 2-2/7-2, 2-3/7-3, 1-4/6-4, 2-4/5-4 (only their enemies
    differ), and The Lost Levels' 7-3/C-3.
- **A real bug the canvas found: every Lost Levels test start, and every
  detour into The Lost Levels, played 1-1.** All 52 canvases came out
  identical. SMBLL takes the world and level in its title menu's Start
  branch, not in `TitleScreen_StartGame` (SMB1 does it in the latter's
  `SetCurrentWorld`), and the foreign start called only the latter.
  `SMBLL/Foreign.cpp`'s `FinishForeignStart` now does the rest of the Start
  branch: the world and level from SRAM, the save buffer
  (`LoadSaveBufferIntoPlayerRAM`, which SMB1's foreign start already
  reaches), and hard mode from world 9 on.
  - A new self-test check, **every level starts where it says**: each level
    of all three games started, and `$075F`/`$075C` (SMB3: `$0727`) compared
    with what was asked. Before the fix SMBLL was 1 of 52; after, all three
    pass (32, 52, 81).
  - This affects the randomizer's R4 detours: an SMB1 or SMB3 slot dealt a
    Lost Levels level played its 1-1 until now.
- **SMB3's canvas** is the second half of step 3. Its level is decoded whole
  into RAM by its loader, so it needs a different reader than the column
  pipeline.

### E1, step 3, second half: SMB3's canvas (2026-09-30)

- **`BuildCanvas` for SMB3:** once the level engine has run a frame, every
  metatile is read from the layout at `$7E2000` (each screen's 16 x 27
  from `DATA_218200`; a page flag `$2000` further on adds 256). Each one is
  turned into its four tiles by the tileset's Map16 table
  (`DATA_21CE5A`/`DATA_21CE80`; 8 bytes a metatile: top-left, bottom-left,
  top-right, bottom-right), as `CODE_209D7A` builds a column. The level is
  `Level_ScreensInLvl + 1` screens wide and 432 pixels tall, so a canvas's
  height is now its own. Vertical levels are refused for now; none of the
  catalogue's starting areas is one.
- **Verified:** 1-1 is 11 screens and right end to end (looked at whole).
  Every one of the 81 levels builds; a fortress, 3-1's water level and an
  airship were looked at.
- **A real bug the airship canvas found: an SMB3 airship's start played
  the throne room.** All seven airships' canvases were one identical screen
  of the king's room. The catalogue keys each airship by its world's king's
  castle on the map, whose panel is the throne room; the airship itself is
  boarded through its map sprite (`$02`, `CODE_29C0E9`'s per-world table).
  - `ForeignStart::mapSprite` (0: the panel; `$02`: the world's airship),
    written into `Overworld_OWSprIDBeingEntered` by SMB3's foreign start.
  - `ParsePlaySpec` sets it for a world 1-7 airship, so `--play`, the
    editor's Play and its canvas board the airship (`SMASEditor --shot
    smb3:#080C` shows World 1's airship, tileset `$0A`).
  - "Every level starts where it says" now also requires an airship's own
    tileset. A/B: without the boarding, exactly the seven airships fail.
  - **Randomizer detours are unchanged** (they pass 0): a slot dealt an SMB3
    airship from another game still plays its world's throne room. That is
    the randomizer's to decide; `ForeignStart::mapSprite` is there for it.
- `SMASEditor --shot SPEC FILE` plays a level the editor's way with a
  hidden window and writes the screen once the player is in normal play:
  what a test start really plays.

E1 paused here (2026-10-01) with steps 4 and 5 still to do: the user moved
on to the map editor. They were done on 2026-10-08, after E5 (below, "E1,
steps 4 and 5").

### E2: what a map is made of (the research, 2026-10-01)

Every table that defines a world's map is reached through a per-world
pointer, and each kind's data is one contiguous block, so §3's overlay
works as planned: one map can use every world's room. World index 0-7 is
worlds 1-8, 8 the warp zone. All pointers are 16-bit, read with DB = `$21`,
except the layout's (bank `$2A`, an immediate).

| Data | Where | Shape | Room for one map |
|---|---|---|---|
| Layout | `$2AE256` pointers -> `$2AE268-$2AEDB0` | `$90` bytes a screen (9 rows x 16), an `$FF` after the last | 2889 bytes (20 screens) |
| Panels | `$21D86B` X-hi, `$21D87D` Y + tileset, `$21D88F` X-lo, `$21D8A1` sprites, `$21D8B3` level -> `$21D8C5-$21E3A4` | per world: a screen's first panel index (4), then Y (n), X (n), sprite list (3n), level (3n); no terminator | 2784 bytes (~346 panels) |
| Map sprites | `$21E3AD`... five pointer tables -> `$21E3FD-$21E564` | 9 slots: Y, screen, X, ID, Hammer Bro prize | 360 bytes |
| Start | `$21C96D` | Y per world; X is always `$20` (code) | -- |
| Music | `$21CA0B` (map load), `$218B03` (back on the map) | a byte per world | -- |
| Camera cap | `$218D04` | a byte per world (worlds 5 and 8 skip it) | -- |
| Bottom rows | `DATA_21D7AD` | the fill tile per world | -- |
| Locks/events | `DATA_218C49` -> `$218C29` -> 17 records at `$218B2A...` | a world's four lock numbers -> records (cell, tile, stripe, clear flag) | 17 records |
| Fleeing airship | `$21E575`/`$21E57D` -> `$21E65D`/`$21E68D` | 24 sets of 6 landing spots | 384 bytes |
| Clear masks | `DATA_218000` | `$40` per world: clears that survive a reload | 512 bytes |
| Palettes, tile animation | `DATA_29C7BF`, `DATA_21E8E9` | per world | -- |

**Lookup rules a map must keep** (`CODE_29BF84`): panels sorted by screen,
row and column; every cell that can be entered has an entry (a Hammer
Bro's or Muncher's battle is found by position too); a miss runs on into
other memory. The level and sprite pointers are 24-bit, so a panel can
name any bank. The lock number a Boom Boom opens is not map data: it is
his spawn row in the fortress's sprite list.

**The game's own limits, and what E2 does with them** (the user,
2026-10-01: maps beyond SMB3's nine, any number of level panels, styles
chosen freely, the start anywhere):
- **Maps: any number.** A map is not a world: it is loaded into a slot when
  it is entered, so any number of maps can share one. They are reached by
  links and by a campaign order (the throne room leads to the next map),
  and the status bar shows the pack's number or name for them. Each map's
  clears live in a port-side store, swapped into `$1D00` as it loads.
- **Panels: any number** -- the room above is ~346 a map, more than a
  4-screen map has cells.
- **The start: anywhere.** X `$20` is a constant in `CODE_29A700` and the
  game-over walk back; both are hooked to the map's start (screen, column,
  row).
- **Map sprites stay at 9 for now** (the load count; RAM has 14). Going
  past that was left for later by the user. Either the port swaps sprites
  in and out by screen, or the engine's arrays are moved.
- **Width: 4 screens** (the `$1D00` clear bitmap); E3 lifts it.
- The pause menu's world-select save copies world 8's sprite data by
  absolute address, and the warp zone's panel table is the last 32 bytes
  of the panel block, so an overlay keeps both unless its slot is the one
  using them.

**Styles: a preset plus toggles** (the user's choice, 2026-10-01). The
cartridge hard-codes each world's behaviour on the world number: world 3
the drawbridges and canoe; world 5 the sky graphics, palette, cloud music
and no edge scroll; world 7 the throne room's mosaic; world 8 the darkness,
its stripe and no N-Spade; world 9 the warp pipes (a panel's tileset
nibble is the destination world), no pause. A map picks a preset (one of
those worlds' looks) and then turns each feature on or off: darkness and
on which screens, the sky graphics and palette, the canoe and drawbridges,
warp pipes, edge scrolling, the map music. About 25 `world == N` checks
become questions to the active map's style, only while a pack map is
active. Separately, a map says which world its levels count as -- the
slot it loads into -- because the world number also flavours its levels
(Koopa Kid, Boom Boom, the airship, the king, a few loaders).

**Reusable already:** `EnhancedSaveMap.h` reads the layout through the
pointers (so it follows an overlay), the randomizer's panel walker and
`BoomBoomLock` (`SMB3/Randomizer.cpp`), and `RandomizerCheck`'s map graph
extraction (`--smb3-map`), which an editor's "can this map be finished"
check can reuse.

### E2: the steps

1. **The map canvas** (done, below): every world's map drawn whole,
   read-only, with its panels, start and map sprites marked; a panel plays
   from the map.
2. **The map format and the vanilla import.** `Packs::Map`: a name and the
   number or name the status bar shows; the style (preset, toggles, and the
   world its levels count as); screens (1-4); the layout; panels; up to 9
   map sprites; the start (screen, column, row); locks; music; links. A
   panel's content is a reference, never bytes: a vanilla SMB3 panel by its
   original place (levels, Toad houses, spades, pipes, battles), a pack
   level by name, another game's level, or -- reserved for §9a -- a
   randomizer slot. A pack's maps are `MAP ` chunks, listed in `pack.json`
   with the campaign order. `ImportVanillaMap` reads a world from the
   cartridge's tables. Checked by a round trip: all nine worlds import,
   save, load and compare equal.
3. **The active-map overlay, and maps beyond nine.** The port lays the
   entered map into its slot's tables (§3), using the whole room of each
   block and repointing the slot, and puts the cartridge's bytes back when
   the pack is left. Each map's clears are kept per map and swapped into
   `$1D00`; the start is hooked; the campaign order and links move between
   maps; the status bar shows the map's own number. Gate (§11's overlay
   A/B): each vanilla world, imported and overlaid at a *different* place
   in the blocks, plays with the same state digest as the faithful load --
   the map, a walk, a panel entered. Then a pack of more than nine maps
   plays through in order.
4. **Style toggles.** The `world == N` checks answer from the active map's
   style. Gate: each preset with nothing toggled is A/B-identical to its
   world, and each toggle is seen to act (A/B-proved).
5. **Editing.** A tile brush over the map's tile set, panels (place, move,
   pick content; the hidden entries a Hammer Bro's walk needs are made for
   you), map sprites, the start, the style, the music and links; undo and
   redo; save into the pack. Meters for the rooms above.
6. **Panels into every game, and maps in play.** A pack map's panel naming
   a pack level or another game's level plays it (a detour, as R4's, but
   named by the pack, never by `Randomizer::ForeignContent`). The editor
   walks the map, enters panels and comes back. E2's done-when: a custom map
   whose panels open all four games plays start to finish.

### E2, step 1: the map canvas (2026-10-01)

- **`Editor::BuildMapCanvas`** enters a world as a new game would
  (`Cartridge::DebugLaunchFromGameSelect`, Start on SMB3's title menu) and
  waits for the map engine to idle there (`$0729 = $0D`). The picture is
  the map's nine rows (2-10) read from the layout at `$7E2000` through
  tileset 0's Map16 table -- the level canvas's own drawing
  (`DrawSmb3Layout`, now shared) -- and is as wide as the layout's screens.
  The start comes from `$21C96D` (X `$20`), the map sprites from where
  `CODE_29A700` put them.
- **The editor's "maps" tab** lists worlds 1-8 and the warp zone. The
  catalogue's panels are outlined; a hover names the level, a click picks
  it, a double-click (or F5) plays it. The start is ringed and the map
  sprites are labelled by the disassembly's names. "Help" is the marker over
  the king's castle (slot 0); the airship takes slot 1 only once it flies.
- **`SMASEditor --self-test --maps-only`** runs the map checks alone: every
  map builds with its layout's screens (1, 2, 3, 2, 2, 3, 2, 4 and the warp
  zone's 1), mostly drawn, worlds 1-8 with their start on the map and Help
  in slot 0, the warp zone with neither. World 1, world 8 and the warp zone
  were looked at and match the game.

### E2, step 2: the map format and the vanilla import (2026-10-01)

- **`Packs::Map`** (`Packs/Pack.h`): its name and status-bar label; its
  style (a preset world, the world its levels count as, the `MapFeature`
  toggles and the dark screens -- step 4 makes them act); 1-4 screens of
  layout; the bottom fill; panels; the nine map-sprite slots (ID, X, Y,
  Hammer Bro prize); the start as a cell; locks (number, cell, tile); the
  airship's three landing sets; both music bytes; the camera cap; and the
  cells whose clears a reload keeps. Positions are cells, so the derived
  tables (a lock's stripe and cleared flag, the panels' X bytes) are the
  port's to make. A panel's content is `PanelContent`: the cartridge's
  panel at a place, a pack level, another game's level, or a randomizer
  slot.
- **Pack format 2**: `MAP ` chunks in `content.bin`, in campaign order,
  and their names, labels and widths in `pack.json`. Format 1 packs still
  load. A map's panel naming a level the pack lacks is refused.
- **`Packs::Smb3VanillaMap`** reads a world's map from the cartridge's
  tables (`Packs/Vanilla.h`). Lock entry 0 means none: world 1 has no
  locks, worlds 2-8 sixteen between them.
- **`PackCheck --maps`**: all nine worlds read with their layouts' screens
  (1, 2, 3, 2, 2, 3, 2, 4, 1) and their tables' panels (21, 47, 52, 34, 42,
  57, 46, 41, 10); the start, the locks and the airship's landings were
  whole cells in the cartridge, so the format loses nothing; all 81
  catalogue levels are panels on their worlds' maps; the nine go through a
  pack and come back equal. `--io` now round-trips a map with every kind of
  panel. The whole PackCheck passes.

### E2, step 3: the active-map overlay, and maps beyond nine (2026-10-01)

- **A ROM view** (`Soup::Bus::SetRomPatches`): reads see the image with the
  patches over it; the image itself never changes, so clearing them is the
  whole of putting the cartridge back. Unset, reads see the image as
  mapped. The SMB3 module that set them clears them when it goes.
- **`Packs::BuildMapOverlay`** (`Packs/MapOverlay.h`) lays a map into its
  slot's tables using each block's whole room, from the front or packed
  against the back: the layout, the panels (a screen's first index derived
  from their order), the map sprites, the slot's own bytes (start Y, both
  music bytes, camera cap, fill, kept clears), its four lock records (from
  record 1 or 16; a record's screen address and cleared flag follow from
  its cell, its picture is the lock's own) and the airship's three landing
  sets. The warp zone's tables, world 8's map sprites and lock record 0 are
  never in the room. A lock's reveal picture is now part of `MapLock`: the
  cartridge's are drawn by hand and do not always match the tile (record 8
  reveals a bridge as a path).
- **The game's side** (`Games::Smb3MapOverlay`, `Game::Options::maps`):
  every way into a world (`Map_2080B9`) lays the active map in
  (`EnterPackMap`); a map's start goes where `CODE_29A700` puts the
  cartridge's (for the players in the game only -- the A/B caught player 2
  placed in a one-player game). A panel naming another map
  (`PanelContent::Kind::MapLink`; a cartridge warp pipe leads to the pack's
  first map in its world) loads that map at its start; the throne room
  leads to the next map in campaign order. Each map keeps its own clears
  (swapped through `$1D00`), the status bar and the "WORLD n" box show its
  digit, and the pack's slots no longer touch a pack map's panels (only a
  pack level's sprite bank is written, as the slot path does).
- **Saved per file:** SMB3's save marks the file's Enhanced Save block
  (`kSmb3PackMapValid`, the map's index; whatever the Enhanced Save
  setting) and hands every map's clears to the app
  (`Options::mapProgressSaved`), which keeps them beside the pack's Custom
  save set (`Packs/MapProgress.h`, `smb3maps.bin`). They are used only while
  the block says so, and the shell clears the block with the file.
- **Checks:**
  - `PackCheck --maps`: each of the nine maps laid into its slot at the
    front and the back of the room reads, through the slot's pointers,
    exactly as the cartridge's tables (18 of 18), without touching what is
    read by address; the control (world 2's map in world 1's slot) does not.
  - `Smb3Probe --map-ab N`: a faithful machine and one playing every world
    as its imported map laid at the back, every catalogue level entered
    through its map and played 60 frames: 77 of 77 entered levels identical
    in WRAM, VRAM, CGRAM and OAM bar the scratch bytes holding the tables'
    addresses. `--tamper` (one layout tile changed in every map): all 81
    differ.
  - `Smb3Probe --map-start`: world 2's map with its start on screen 1 --
    Mario there, the camera showing him.
  - `Smb3Probe --map-links`: twelve maps (copies of worlds 1-8 in turn)
    joined by link panels, walked forward through all twelve and back; each
    has its own world byte, layout and clears (A/B: without the clears'
    restore, map 2's cleared panel is lost); a save resumes on its map on a
    fresh machine, and is ignored once the file's block is cleared.
- **Left for step 6** (maps in play), where they can be watched: the game
  over's walk back to the start still assumes screen 0, column 2 (a
  hand-built animation in four states); the throne room's next map and a
  pack level on a pack map are wired but not yet played through; another
  game's level on a panel stands in as world 1's 1-1 until then.

### E2, step 4: style toggles (2026-10-01)

- **The features** are `Games::Smb3MapFeature` (`Games/Common/MapStyle.h`,
  shared by the pack format and the game): the drawbridges, the canoe's
  reload, the sky's look (its map graphics, sky palette, tile-animation
  frames and cloud sprite), the cloud music, no edge scroll, Dark Land's
  look (its stripes, the still tiles on screen 3, tiles 0-2 on the second
  page, the status bar row's sub-screen move), no N-Spade, and the warp
  zone (which is its slot: a warp-zone map loads into world 9's). Darkness
  is per screen (`MapStyle::darkScreens`).
- **The preset** is the look a map starts from: the overlay gives its slot
  the preset's map palette (`DATA_29C7BF`) and tile-animation timing
  (`DATA_21E8E9`), so no code changes for it.
- **The hooks:** each map-side `world == N` test asks the active map's
  style -- `Game::MapStyle`/`MapDark` in the C++ sites (the map load and
  the game over's, the tile animation, the map palette, the IRQ, the
  VBlank's bridges, the canoe), and `LevelEngine::StyleZ` after the CMP in
  the map engine's eight (the cloud music, no pause, the cloud, the
  drawbridge flip, edge scrolling twice, the other player's token, the pipe
  digits, the N-Spade). With no pack map, every test is the cartridge's own.
  The level side (Koopa Kid, the airship, the king, a level's palettes)
  stays with the world the levels count as.
- **Checks:** `Smb3Probe --map-ab` is still 77 of 77 identical: every
  preset with nothing toggled plays as its world. `Smb3Probe --map-styles`
  loads world 2's map with its start on screen 1, then with one change at a
  time: the sky look (map graphics and, on screen 1, the sky palette), the
  cloud music (the song sent, `$1206`), darkness on screen 1, Dark Land's
  stripe, the drawbridge graphics, and world 5's preset alone (its map
  palette) each act; the map loaded twice as it is is the control.
- **Not yet seen to act** (read against the listing only): no edge scroll,
  no N-Spade, the canoe's reload and the warp zone's pieces. They get
  played in step 6.

### E2, step 5: editing maps (2026-10-01)

- **The pack in the editor:** the maps tab has a pack folder with Open,
  New and Save (and Ctrl+S); its maps are listed under the cartridge's
  nine worlds. "Copy this world into the pack" starts a map from a world
  (`Packs::Smb3VanillaMap`); Up/Down set the campaign order (the throne
  room leads to the next map); Remove sends links to it back to 1-1.
- **Drawing as you edit** (`Editor::CaptureMapGraphics`, `RenderMap`,
  `RenderMapTiles`): each world's map is loaded once for its graphics and
  palettes, and a map is drawn from its own data through tileset 0's Map16
  table, Dark Land's second page included. The map self-test now requires
  this drawing to be the cartridge's picture pixel for pixel for every
  world's imported map (9 of 9). A style draws with its preset's palette
  and, with the sky look, world 5's graphics.
- **`Editor::MapEditor`** (`Editor/MapEditor.h`): the tools are Tiles
  (paint, right-click picks a tile up, a picker of the 256 map tiles),
  Panels (click one to pick it, an empty square to add one, drag to move,
  Delete; it opens a panel of SMB3's -- every panel of the nine maps, named
  by the catalogue, or as a Toad house, spade game or warp pipe -- a level
  of the pack's, another game's level, or another map), Sprites (nine slots:
  ID, Hammer Bro prize, click to place), Start and Locks (number, cell, the
  tile it opens into, its reveal drawn from that tile). The inspector also
  has the map's name, status-bar digit, screens (add/remove), fill, both
  music bytes and the style (preset, the world its levels count as, every
  feature, dark screens). Undo and redo cover every change; meters show
  panels against the room and map sprites against the nine slots; warnings
  list a missing start, panels on tiles nobody can enter, repeated lock
  numbers and locks on row 10. Moving or adding a panel keeps them in the
  order the game looks them up in.
- **Seeing it without the desktop:** `HostWindow::Capture` draws a frame
  into an offscreen framebuffer and reads it back, so `SMASEditor
  --ui-shot FILE` (with `--ui-tab`, `--ui-select`, `--ui-pack`,
  `--ui-copy-world`) pictures the editor from a hidden window, and
  `--ui-script FILE` drives it with real mouse and keyboard events, a line
  a frame. `Tools/EditorScripts/map_edit.txt` paints, undoes and redoes,
  picks a tile up, adds and deletes a panel, saves and checks the folder
  loads back equal: 10 of 10.

### E2, step 6: maps in play (2026-10-01) -- E2's done-when

- **Panels into every game:** a pack map's panel naming another game's
  level (the catalogue's, or the pack's own: `ForeignStart::packLevel`) is
  a trip into that game -- R4's detour, asked for by SMB3's
  `HostForeignLevel` from the map's own table (`Smb3MapOverlay::foreign`),
  never from `Randomizer::ForeignContent`. The level's result comes back as
  SMB3's own level's would: a clear marks the panel, a death costs a life.
- **Playing maps in the editor:** F5 or "Play this map" on a pack map lays
  the pack onto the editor's machine before a fresh power-on, runs a new
  game through SMB3's title onto the map, and hands over the pads; every
  frame gives the running game (a trip's guest too) the pack's options.
  Esc clears the pack off the machine and powers on again, and the ROM view
  goes with SMB3's module. The self-test plays world 2's copy this way and
  requires the machine back unpatched; `--ui-script`'s `play` pictures it.
- **E2's done-when -- `Smb3Probe --map-games`:** world 1's map in a pack,
  1-1 left as SMB3's own, 1-2, 1-3 and 1-4 made panels into SMB1's, The
  Lost Levels' and SMB2's 1-1, and 1-5 a level of the pack's own (1-5's data
  laid out in bank `$40`). Each is entered, played in its own game, finished
  (staged as RandomizerCheck's detour checks finish them), and leaves its
  panel cleared on SMB3's map; then the airship's wand and the king's castle
  lead through the throne room to the campaign's next map. All pass.
- **The start, finished:** a game over walks back to the map's own start
  (`LevelEngine::packMapStart` in the walk's five places: `CODE_23860B`'s
  camera test, `CODE_29AAFE`'s and `CODE_29AC61`'s target, `CODE_29ABE7`'s
  camera and screen, `CODE_29AC4C`'s screen). `Smb3Probe --map-gameover`:
  world 2's map with its start on screen 1, the last life lost on a level
  there, CONTINUE -- Mario walks back to the start (through the long walk:
  the camera was not the start's); `--cartridge-start` is the control. Two
  real bugs came out of probing the start: a start in a screen's edge zone
  opened the map with a 128-frame edge scroll that ate the first presses
  (the start's camera is now where the edge rule would leave it), and a map
  in the warp zone's slot put the player at row `$FF` (the start table has
  no entry for slot 8; the start's row is now written where `CODE_29A700`
  writes it).
- **Styles seen to act, added:** no edge scroll (`--map-styles`: the start
  in the edge zone, the camera stays put and no scroll runs) and the warp
  zone (`Smb3Probe --map-warp`: a link onto the pack's copy of the warp
  zone, its seven pipe numbers drawn, and a cartridge pipe leading to the
  pack's first map in that world's slot). The N-Spade and the canoe's reload
  are still read against the listing only.
- **Known gaps, for later:** a game over on a warp-zone map would read the
  start table's missing slot-8 entry (the cartridge never has one); the
  editor's in-map play lists no test results yet.

**E2 is complete.** Its done-when holds: vanilla world 1, laid into its slot
elsewhere in the ROM's room, plays with the same state as the faithful load
(step 3's overlay A/B, 77 of 77), and a custom map whose panels open all
four games plays start to finish (above).

### E3: the steps (2026-10-01)

E3's done-when: a pack of 12 linked maps, some 15 screens wide, plays and
saves correctly, both in Replace mode and in Add mode reached from the
vanilla warp zone. More than 9 map sprites stays left for later (the
user's call, 2026-10-01).

What the research found for wide maps:
- **The cleared bitmap** (`$1D00`, `$40` bytes a player) is indexed by
  `XHi << 4 | column` with no mask, player 2's half `$40` on (an `ADC #$40`
  or `EOR #$40` on the offset). Past screen 3 the offset runs into player
  2's half and past it. Its sites: the map load's cleared pass
  (`CODE_29BE21`), a lock's reveal (`CODE_238652`'s record flags), the
  beaten panel's flip (`CODE_29BC69`), the Hammer's boulder (`CODE_29DF76`'s
  caller), the pause menu's world select (wipes it), the game over's keep
  mask (`DATA_218000`), the new game's wipe, the save and the save buffer's
  unpack -- and the port's own pack-map swaps. A wide map keeps its clears in
  spare WRAM instead (`$7E5A00`, `$F0` bytes a player), each site choosing
  that base and the player's own half there.
- **The panel table's first-index-per-screen** is read by `XPosHi`, so it
  grows with the map; **the camera cap** is a column count (`$23`) of up to
  256, enough for 16 screens.
- **Map pipes** exit through one global table of 24 pipes
  (`DATA_21BC38`-`$21BC80`), keyed by the pipe level's controller sprite's
  Y, the camera's screen in 3 bits (screens 0-7): the cartridge's maps'
  own pipes. A pack map's pipe names its other end instead.

The steps:
1. **Wide maps (up to 15 screens).** The moved bitmap at every site above,
   the panel table's per-screen index for every screen, the format and the
   editor at 15. Gate: `--map-ab` unchanged (4-screen maps keep `$1D00`); a
   15-screen map plays with a panel cleared and a lock opened on screen 14,
   a game over keeping its kept clears, and a save resuming there.
2. **Pack map pipes.** A panel kind "pipe to a square": the cartridge's pipe
   level for the trip, its exit placing the player at the named square on
   any screen (the controller's exit hooked).
3. **Vanilla worlds as nodes, Add mode, and after world 8.** A pack's
   campaign entry can be one of the cartridge's worlds (a node: no overlay,
   its own clears kept like a map's); a pack is Replace (its campaign is the
   game) or Add (the cartridge's worlds in order, with the pack's maps
   reached from them); the ending after Bowser goes on to the next campaign
   entry when there is one.
4. **The warp-zone hub.** In Add mode the vanilla warp zone -- or the pack's
   edited copy of it -- has pipes into the pack's maps: the default way in.
5. **Per-map sprite state.** A map left and come back to keeps its map
   sprites as they were (Hammer Bros beaten or moved, the airship where it
   flew), saved with the map's progress.
6. **The editor, and the done-when.** Nodes and wide maps in the editor,
   the pipe picker, the pack's mode; a probe of 12 linked maps, some 15 wide,
   in Replace and in Add mode from the vanilla warp zone, saved and resumed.

### E3, step 1: wide maps, up to 15 screens (2026-10-01)

- **The moved bitmap:** a map wider than 4 screens keeps its clears at
  `Smb3MapOverlay::kWideClears` (`$7E5A00`, spare WRAM: `$F0` bytes a
  player, player 2's `$100` on), indexed by the cartridge's own offset
  (`XHi << 4 | column`). The level engine's sites -- a lock's reveal, the
  beaten panel's flip, the Hammer's boulder, the pause menu's world-select
  wipe -- address it through `LevelEngine::ClearsAt`/`ClearsOtherAt` and
  pick the player's half with `wideHalf_` where the cartridge adds or flips
  `$40`; with no wide map they run the cartridge's own instructions. The
  game's own sites -- the cleared pass at a map load (its per-cell body now
  `Game::ClearedPassCell`, called the cartridge's way or over every wide
  screen), the game over's keep mask (a wide map's own, `keptWide`), the
  pack's per-map clears in and out (`PackClearsOut`/`PackClearsIn`: `$80`
  bytes, or `$200` for a wide map) -- follow it.
- **The rest of the width:** the panel table's first-index-per-screen has an
  entry for every screen (and the tables after it follow its length -- a
  bug the probe found: they were still pointed 4 bytes on); the format and
  the editor take 15 screens; adding or removing a screen sets the camera's
  right limit (a column count) to match.
- **Checks:** `Smb3Probe --map-wide`: world 1's screen fifteen times, its
  panels on screens 0 and 14, a lock (on a lock tile) and the start on
  screen 14. On screen 14: 1-1's copy cleared (its bit in the moved bitmap,
  `$1D00` untouched, its panel turned), the fortress beaten with Boom Boom's
  lock number set (the lock opened), a save resumed on a fresh machine with
  all of it, and a game over keeping the fortress's clear and dropping
  1-1's. `--map-ab` and `--panel-ab` are unchanged.
- **Not yet:** the map pipes' 3-bit screen (step 2 gives a pack map its own
  pipes).

### E3, step 2: pack map pipes (2026-10-01)

- **A pipe panel** (`PanelContent::Kind::Pipe`, pack format 3: the panel's
  `to` square; format 2 packs still load) plays one of the cartridge's own
  map-pipe levels -- the first map pipe (tile `$BC`) found on its maps --
  and leaves the player at the square it names, on any screen. One way: a
  pipe back is a pipe panel at the other end.
- **How:** the pipe level's controller (`SMB3_NorSpr025_..._Status02_Main`)
  writes the map exit every frame from the cartridge's 24-pipe table, whose
  camera screen has 3 bits; with a pack pipe being travelled
  (`Game::PackMapPipe`, `LevelEngine::packPipeExit`) it writes the pipe's
  own square instead, the camera where the map engine's edge rule would
  leave it (`Smb3MapOverlay::pipes`).
- **The level's end marks the square the player comes out on**, as for the
  cartridge's pipes, whose ends are pipe tiles (which the cleared pass
  leaves as they are). The editor warns when a pipe's other end is not a
  pipe tile; it draws each pipe's line to its other end, and "Pick its other
  end on the map" sets it.
- **Checks:** `Smb3Probe --map-pipes`: a 15-screen map, a pipe on screen 0
  to row 6, column 8 of screen 12 (past the cartridge's screen 7); in, the
  level's end staged once its controller runs, and Mario comes out on that
  square with the camera showing him, both ends still pipes. (Walking the
  cave's far pipe by script was given up: its ceiling pipe never took the
  scripted jumps.) PackCheck's round trip carries a pipe panel.

### E3, step 3: nodes, Add mode, links that arrive anywhere (2026-10-01)

- **Nodes:** a campaign entry can be one of the cartridge's worlds as it is
  (`Map::cartridgeWorld`, 0-7; pack format 4). Nothing of it is laid out (the
  ROM view is the cartridge's, its style the cartridge's: `Game::PackMapLaid`
  is null for it), but it is a map like any other: it has its place in the
  campaign, links lead to it, and it keeps its own clears. The node carries a
  copy of the world for the editor to show; the editor does not edit it
  ("Add it as a node" beside "Copy this world into the pack").
- **Replace and Add** (`Pack::mapMode`, in `pack.json`): Replace is E2's -- a
  new game starts on the first map. In Add mode a new game is the cartridge's
  own (`Options::mapStart = -1`, `mapsAdd`), the pack's maps are reached from
  it (step 4's warp-zone hub), and entering a node is going back to the
  cartridge's own game for that world. Leaving the cartridge's worlds for a
  pack map keeps the world's clears (Enhanced Save) as entering the next world
  would. A save in the cartridge's worlds with the pack's maps behind it is
  marked `$02` in the Enhanced Save block (`$01`: on a pack map), and still
  writes every map's clears to the pack's own file.
- **Past the campaign's end, and after Bowser:** the throne room after the
  last map leads to the cartridge's next world (it used to load the last map
  again); Bowser beaten on a map with another after it leads on to that map,
  as the throne room does, instead of the ending (`Game::NextPackMap`). The
  cartridge's warp zone, reached from a pack map by the whistle, leads to the
  pack's first map in the chosen world's slot, else the cartridge's world
  (read against the flow, not yet probed: it used to load the pack map just
  left again).
- **Links that arrive anywhere** (the user's request): a link can name the
  square it arrives on, on any map, a node too (`PanelContent::arrive` and
  `to`; `Smb3MapOverlay::Link::arrival`, the camera settled by the edge rule,
  placed by `PlacePackMapStart`). The editor's "Pick it on that map" shows the
  target map, takes a click there and comes back to the link (each map now
  has its own undo history; the pick is undone on the link's map).
- **Through a pipe level, optional** (the user's request): off, a link is
  instant, like the warp zone's pipes; on (`PanelContent::viaPipe`), the
  cartridge's pipe level plays first and the link is taken once it is
  cleared (`ReturnToMap_CODE_2090BF`); a death there leaves it untaken.
- **Checks:** `Smb3Probe --map-campaign [DIR]`, five scenarios on fresh
  machines, each check A/B-proved by breaking its mechanism once: a link into
  a node arriving on 3-1's square with the ROM view unpatched, Bowser beaten
  there leading on, the pipe-level link (the pipe level's data, a death, a
  clear), the throne room past the end with a save there resumed on a fresh
  machine, and Add mode's new game and node. `SMASEditor --ui-script` drives
  the arrival pick (new verbs `arrival` and `expect-arrival`); PackCheck's
  round trip carries a node, an arriving pipe-level link and Add mode.
- **Unchanged:** `--map-ab` 77/77, `--panel-ab 60 --vanilla-pack` 77/77,
  every other map probe, the editor self-test, RandomizerCheck `--only
  detour`.
- **Not yet:** after Bowser the next map comes without Peach's room; the
  warp-zone hub into the pack's maps in Add mode is step 4.

### E3, step 4: the warp-zone hub (2026-10-01)

- **The hub is the pack's own copy of World 9** (the user's choice over a
  generated one): the editor's "Copy into the pack as its warp-zone hub",
  given pipes (links) to the pack's maps with the panel tools. The whistle
  brings it in either mode (`Game::PackMapWhistle`, at `CODE_2084A1`, since
  `CODE_208251` reloads the map as world 9 without passing `EnterPackMap`):
  the map left keeps its clears, or the cartridge's world its own, and the
  hub's come back. A pack with no hub gets the cartridge's warp zone, and in
  Add mode the editor warns that the whistle cannot reach the pack's maps.
- **The landing squares:** the whistle drops the player where the
  cartridge's `World9PlayerStarting` tables say, by the world it was blown
  in (screen 0: column 4 row 5, column 4 row 7, column 8 row 9); the
  overlay does not move them. The editor marks them on any warp-zone map
  and warns when a hub's tile there is not the warp zone's.
- **The cartridge's pipes:** on the hub or on the cartridge's warp zone, in
  Add mode a cartridge pipe leads to the cartridge's world; in Replace mode
  to the pack's first map in that world's slot, else the cartridge's world.
  (Step 3 applied that rule only while a pack map was being played.)
- **Checks:** `Smb3Probe --map-hub`, the whistle staged as its first state
  leaves it: Add mode's new game, the whistle into the hub on world 1's
  landing square, its link into a pack map, a cartridge pipe on it to the
  cartridge's world 3 (with a pack map in world 3's slot that Replace mode's
  rule would have picked), Add mode with no hub (the control), and Replace
  mode's whistle from a pack map to the cartridge's warp zone and on into
  the pack's map in world 2's slot. A/B-proved: without the swap, and with
  Replace mode's rule in Add mode, their checks fail.

### E3, step 5: map sprites that remember (2026-10-01)

- **What is kept:** a map sprite's lasting state is what the cartridge's own
  save keeps of it -- `$1EED-$1F24`, the fourteen slots' places, screens
  and IDs (a beaten Hammer Bro's ID gone, a wandering one's place, the
  airship where it flew). The cartridge keeps it for the world being played
  only; every way into a world sets it again from the world's tables
  (`CODE_29A700`).
- **How:** a pack map left keeps its bytes (`Game::packSprites_`, beside its
  clears), and coming back puts them back right after `CODE_29A700`
  (`PackSpritesIn`, after `PlacePackMapStart`). The whistle's wind clears
  every sprite ID before the map is left, so while it blows the map loop
  keeps a copy from the frame before (`whistleSprites_`), and that is what
  the map keeps. A hub gets its sprites back as it was left. Nodes keep
  theirs too; the cartridge's own worlds in Add mode stay the cartridge's.
- **Saved:** `Smb3MapProgress::sprites`, every map's, in the pack's
  `smb3maps.bin` (version 2; version 1 files still load, with none). The
  map being played is also in the cartridge's own save, as always.
- **Checks:** `Smb3Probe --map-sprites` -- two maps linked both ways, A's
  sprite bytes changed (one moved, one removed) and A left: B entered first
  is fresh; A come back to is as it was left; saved on B and resumed on a
  fresh machine, A still is; and left by the whistle for the cartridge's
  warp zone and back through B, A still is. A/B-proved: without the
  restore, the whistle's copy or the progress's load, their checks fail.
  PackCheck's progress round trip carries sprites and a save made between
  maps.

### E3, step 6: the done-when (2026-10-01) -- E3 complete

- **The editor's part of E3** came with each step: wide maps (step 1: up to
  15 screens, "Add one"/"Remove the last"), the pipe picker (step 2), nodes,
  the pack's Replace/Add mode, a link's arrival picked on its target map and
  its pipe-level toggle (step 3), the hub copy, its landing squares and the
  Add-mode warning (step 4).
- **E3's done-when -- `Smb3Probe --map-e3`:** twelve maps -- eleven copies of
  worlds 1-7 linked forward and back, three of them fifteen screens wide
  (their links and arrivals on screen 14), every link arriving on a square of
  its map, and a node at the end (the cartridge's world 4). Each map has a
  panel marked cleared and a map sprite moved on the way.
  - Replace mode: forward from Map 1 to Map 11 and back, every map as it was
    left (its layout its own, the player on the link's square); saved on a
    wide map and resumed there on a fresh machine (on the map's start, as a
    resumed world starts on its own); on to the node, saved and resumed, every
    map's clears and sprites as the walk left them.
  - Add mode, the same maps and a hub: the cartridge's world 1, the whistle
    into the hub, its pipe to Map 1, the walk to the node (the cartridge's
    world 4), saved there and resumed with every map's progress, and
    whistled back to Map 1 as it was left.
  - A/B: with a map's clears not put back, the walk back and the resumes
    fail.
- **Unchanged:** `--map-ab` 77/77, `--panel-ab 60 --vanilla-pack` 77/77,
  every other map probe, the editor self-test, PackCheck.

**E3 is complete.** Its done-when holds: a pack of twelve linked maps, some
fifteen screens wide, plays and saves correctly in Replace mode and in Add
mode reached from the warp zone. More than nine map sprites is still left
for later (the user's call); after Bowser the next map still comes without
Peach's room.

### E4: the voice-ownership research (2026-10-01)

**The answer is the clean case.** All four games use one sound engine
(`SMAS/SPC700/Engine.asm`; only the music banks differ), and it keeps the
voices its sound effects own at **`$1A`**, one bit a voice:
- each sound-effect stream sets its voice's bit (4-7) as it starts and
  clears it as it ends (`SET4`-`SET7`/`CLR4`-`CLR7 $1A`); only the engine's
  two whole resets zero the byte;
- the music's note-on, `CODE_0607`, keys no voice whose bit is set (`MOV
  A,$1A / AND A,$47 / BNE`), and the music's other per-voice writes check it
  the same way. (SMW's engine has the same thing at `$1D`.)

So "the real engine's music muted" is: every voice **not** in `$1A` muted,
re-read every millisecond. Sound effects are never lost, and nothing about
the engine changes -- it still plays the original song, silently, and every
echo the game waits on is its own.

- **In the port:** `SpcSongProvider::SetMuted(Muted::Music)` (and
  `Muted::SoundEffects`, the other half, for checks): `RenderAudio` renders
  in 1 ms slices, setting `Snes_Spc::mute_voices` from `$1A` before each.
  Off by default: the faithful path renders as before.
- **Checks -- `Tools/MusicCheck`** (new; run from the repo root): the engine
  image, the main samples and SMB1's music bank uploaded as the games do,
  SMB1's overworld music on port 2, and an effect on each sound port in turn
  (the coin on `$2143`, the jump on `$2141`, a kicked shell on `$2140`). Each
  effect takes one voice in `$1A` while it plays and none before (the coin
  voice 6, the jump 7, the shell 4); with the music muted the mix is silent
  until the effect, which still plays; and the music-muted and
  effects-muted renders add up to the unmuted mix (difference RMS 0.6 against
  ~800). A/B: with a fixed guess (effects on voices 4-7) in place of `$1A`,
  the music leaks (RMS 560) -- it uses voices 4-7 too when no effect holds
  them.
- **Not a reference:** the effect rendered with no song at all. The song sets
  the chip's echo and main volume, which the effect is heard through too.

### E4: the steps

1. **The research and the mute** (above).
2. **The second core.** A second `Snes_Spc` beside the engine's, playing an
   imported `.spc` (`load_spc`), mixed in with a volume; started when the game
   sends the replaced song to the music port and stopped when it sends another
   (star, death, course clear), the engine's music muted meanwhile; silent
   while the game is paused (each game's pause, surveyed from its port
   writes). Checks: a replaced track plays while the engine's effects do, and
   the game's state digest is the same with and without the replacement.
3. **Built-in tracks from every game.** The second core holding another
   game's engine image and music bank, sent the song's ID; the catalogue of
   every game's tracks by name (from the music banks' labels).
4. **The pack's music.** Per level area and per map: the original, a
   catalogue track or an imported file (with start trim, volume and a hurry
   file for SMB1/SMBLL's low-time tempo), in the pack format.
5. **The editor's Music dropdowns**, with a preview.
6. **The done-when:** a level plays an imported SMW Central `.spc` with
   custom samples while every sound effect still plays, and the run's state
   digest is the same with and without it.

### E4, step 2: the second core (2026-10-01)

- **Replaced songs** (`SpcSongProvider::SetReplacements`: the running game's
  song ID -> an `.spc` file, a start trim and a volume). The provider sees
  the music port as the engine does (a new command is a change of its value,
  not 0; `CODE_07E7`: `$01-$18` a song, `$F0` stop): a replaced song's command
  starts a second `Snes_Spc` on its `.spc` (`load_spc`, `clear_echo`, the trim
  skipped) and mutes the engine's music by `$1A`; any other song, `$F0`, or
  the engine's song ending (`$06` clearing after it was seen) stops it. Each
  1 ms slice mixes it in.
- **Its volume follows the engine's commands, not the song's own volume
  changes**: ducked by `$F1` (the master volume `$59` set to `$70`, the old
  one kept at `$03F1`) as `$59 / $03F1` until `$F2` puts it back, and fading
  (the other `$80`+ commands, `$03CA` counting) as `$59` against its value
  when the fade began. (Following `$59` against its value at the song's start
  copied the original song's own volume moves: a gain of 0.94 mid-song.)
- **The engine is untouched**: it still plays the original song, silently,
  so every echo the game reads is its own. A machine snapshot keeps which
  song is replaced; a restore starts the replacement again (a detour's host
  comes back to its music from the top of the replacement).
- **`SpcSongProvider::ExportSpc`** writes the running engine as an `.spc`
  (RAM, CPU and DSP registers, the port values it reads). The DSP registers
  need one read-only accessor in the vendored core,
  `Snes_Spc::dsp_register` (ThirdParty/snes_spc/README.md, "Local changes").
  An `.spc` that boots the engine with a command waiting cannot work: the
  engine clears its input ports as it starts.
- **Checks -- `MusicCheck`, its second part:** an `.spc` ripped from the
  engine playing SMB1's song `$01` plays by itself; SMB1's overworld music
  (`$02`) replaced by it is replaced from its command until another song's;
  meanwhile the mix is exactly the engine's sound effects (the coin) plus the
  `.spc` alone from the same moment (difference 0.00); after it stops, the
  engine's own music again, as an unreplaced run's; the game reads the same
  port values every frame, replaced or not; and `$F1` ducks it (0.62), `$F2`
  puts it back, `$F0` stops it. A/B: without muting the original, without
  stopping on another song, or without following the duck, their checks
  fail.
- **Not yet:** the replacements are set only by the checks -- the pack's music
  (step 4) will set them per level, by the running game's song IDs.

### E4, step 3: every game's tracks (2026-10-01)

- **The catalogue** (`Packs::Tracks`, `Source/Packs/Music.h`): every distinct
  song of the shell's own bank (2), SMB1's (18 -- The Lost Levels launch with
  the same bank, whose `$15` is their title screen), SMB2's (16), and SMB3's
  level (24) and map (16) banks, 76 in all, named from the banks' labels
  (`SPC700/*_MusicBank.asm`). A track is a bank and a song number: the engine
  is the same everywhere, and a game's songs are its bank's pointer table at
  `$C000`, uploaded as it launches.
- **Built-in tracks play the way imported ones do:** `Packs::TrackSpc` loads
  the engine with the track's bank, sends its song, and rips it
  (`SpcSongProvider::ExportSpc`) as soon as the engine has started it -- an
  `.spc` like any other, for the second core. `Packs::LoadSoundEngine` is the
  engine as a game has it: the image, the main samples and a bank, each
  upload behind the shell's port pattern (0 on ports 0, 2 and 3, `$FF` on
  port 1, which is what calls the engine's receiver). A rip clears port 1
  first: an `.spc` whose port 1 reads `$FF` sits in the receiver, silent.
- **A correction to steps 1 and 2:** their checks uploaded without that port
  pattern, so the engine never took SMB1's bank and played the shell's own
  game-select song where they said SMB1's overworld. They now load through
  `LoadSoundEngine`, with a check that SMB1's bank is in (its `$03`,
  Underwater, plays -- the shell's bank has two songs), and still pass. With
  the real overworld music the mix clips later in the song, where the two
  muted halves cannot add up (the DSP clamps its sums); the split check now
  covers the effect's window, where the voices change hands (difference
  under 0.5 against ~330).
- **Checks -- `MusicCheck`, its third part:** all 76 tracks are ripped and
  each plays by itself within its first ten seconds (four open quietly:
  SMB1's Bowser Battle, SMB3's Airship and Title Screen, its World 5 map); and
  SMB3's Athletic, replacing SMB1's overworld music, gives exactly SMB1's
  effects plus it. A/B: without the port pattern, SMB1's bank never loads;
  without clearing port 1, every rip is silent.

### E4, step 4a: the pack's music, and the hurry (2026-10-01)

Step 4 is in two halves: 4a the data and the runtime pieces, 4b the games
setting their replacements as an area's or a map's music is picked.

- **The format (pack format 5):** a `MusicChoice` -- the original, one of the
  catalogue's tracks (bank and song), or one of the pack's own `.spc` files
  (`Pack::musicFiles`, chunk `MUSF`) with an optional hurry file, a start trim
  and a volume (percent). A pack level's areas carry their own
  (`SmbArea::music`, `Smb3Area::music`), a map has one for its own song
  (`Map::musicChoice`), and the cartridge's own areas are given theirs in
  `Pack::areaMusic` (chunk `AMUS`), keyed by game and area as the game names
  it -- SMB1/SMBLL the area byte (`$0750`), SMB3 the level data's address.
  Only the area's or map's own song is replaced: a star, a death or a course
  clear plays as it always does.
- **`Packs::ResolveMusic`** turns a choice into what the provider plays
  (`ISongProvider::SongReplacement`, moved up from `SpcSongProvider` so the
  games can set replacements through the interface; a provider without a
  second core ignores them): a pack file's bytes, or a track ripped with the
  asset store, each made once per cache.
- **The hurry:** SMB1/SMBLL's low-time command is `$FF` on port 0, which the
  engine reads as `$7F` (`CODE_102E` masks it; `CODE_101E` raises the tempo
  and plays the warning as a sound effect). While a song is replaced the
  provider silences it from that command until the warning's voice has left
  `$1A`, then plays the hurry file from its start -- or, with none, the
  normal one on, at its own speed.
- **Checks -- `MusicCheck`:** the warning takes a voice (two seconds) and the
  hurry version starts the frame it ends; meanwhile the replacement is
  silent (difference 0.00 from the warning alone); after it, the mix is the
  engine's plus the hurry file from its start, exactly; with no hurry file,
  the normal one plays on. A pack's choices resolve to the file (with its
  hurry file, trim and volume) or the track's rip (made once), and to nothing
  for the original, a missing file, an unknown track, or no assets.
  PackCheck's round trip carries files, a hurry file, area, level-area and
  map choices. **A finding for every audio check:** the vendored core's
  output depends slightly on where its play calls fall, so a reference must
  be cut into the same slices as the provider's (it drifted after ~160
  frames when it was not).
- **The engine's own hurry (the user's question: why not just raise the
  replacement's tempo?).** A replacement that is this engine itself -- any
  catalogue track, or any rip of SMAS's music, recognised by the engine's
  code in its RAM (`$0500` on, against the boot image) -- has no need of a
  hurry file: with none given, the provider sends it the same command, and it
  hurries exactly as the real engine does, its own copy of the warning muted
  by its own `$1A`. A pack's hurry file still overrides it. Checked: hurried,
  the second core has the real engine's tempo for that song (`$53` `$31` ->
  `$3C`, `$03C8` `$0A`, the same values from the same frame), and during the
  warning the replacement's part is its music alone (684 RMS against the real
  engine's music at 693; with its warning unmuted, 1498 -- the A/B).
- **AddmusicK files: their own hurry too.** Most SMW Central `.spc`s are
  AddmusicK's, and AddMusicKFF keeps SMW's hurry: a port-0 command with bit 7
  set calls `SpeedUpMusic`, which adds `$0A` to the tempo through `$0387` and
  plays SMW's warning (`$1D`) through its own sound effects, whose voices it
  keeps at `$1D` as SMW's engine does. Three files from SMW Central (two
  versions of one song, and another; kept out of the repo) all start the
  same way -- PC `$042E`, the song (`$0A`) waiting on port 2, `$51` `$36` --
  and, hurried, all set `$0387` to `$0A`, raise `$51`, and hold voices 6 and 7
  in `$1D` for the two-second warning. So the provider tries a replacement on
  a scratch core as it starts: a second in (AddmusicK zeroes `$0387` as a
  song starts, so an earlier hurry is undone -- the first probe, at two
  frames, missed all three), then `$FF` on port 0; `$0387` = `$0A` with a
  voice in `$1D` makes it SMW's family (`SpcSongProvider::Driver::Smw`),
  which is then hurried with the game and its own warning muted by its own
  `$1D`. Any other driver plays on at its normal speed. **Checks --
  `MusicCheck --spc FILE...`** (the files are SMW Central's, so they are
  given on the command line, not kept): each is SMW's family, raises its
  tempo, and replacing SMB1's overworld music and hurried plays exactly as
  itself hurried with its warning muted (difference 0.00) -- far from it
  unmuted (A/B: without the mute, 790). All three pass.

### E4, step 4b: the games set their replacements (2026-10-01)

- **SMB1 and The Lost Levels:** `SetLevelMusic`, as it writes the area's own
  song to the music mirror (before the port write that sends it), asks
  `Options::areaMusic` (`Games::SmbAreaMusic`, the query the level source
  gets) and hands the answer to the provider -- the song replaced, or nothing.
  The pipe cutscene's tune is not the area's song and is left alone.
  `Installed::SmbMusic`: the pack level in that slot's own area choice first,
  then `Pack::areaMusic` by area byte.
- **SMB3:** the level loop, as it writes the area's song from
  `Global_MusicRegisterBackup` once the entry's fade has played, asks
  `Options::areaMusic` (`Games::Smb3AreaMusic`) by the area's level data
  address as the game holds it (`$1EBB-$1EBD`); `Installed::Smb3Music` answers
  with a pack area's own choice (by where it was laid out), else
  `Pack::areaMusic` by the address the area answers as (its identity, or
  itself). Each map load (`CODE_2080E5`, and `CODE_208251` for the whistle's
  hub) sets a pack map's choice over its own songs -- the one it enters with
  and the one it comes back to (`Smb3MapOverlay::music`, `musicSongs`) -- or
  nothing, ending a level's replacement on the way back.
- **The app** passes them (`UI::ApplyGameOptions`, the editor's play) and
  installs packs with the asset store, so catalogue tracks can be made.
- **E4's done-when, SMB1 -- `Smb1PlayerProbe --music-report --state-digest`**
  (new: `--audio`, the real engine rendered a frame at a time, and the music
  report): a pack giving 1-1's area (`$25`) an imported SMW Central `.spc`
  (Tectonic Complex) and the same pack with no music (`MusicCheck --make-pack
  DIR 25 [FILE]`). Over the scripted 1-1 run the song `$02` is replaced for
  304 frames, a sound effect playing over it on 58 of them (RMS 708), and all
  590 state-digest lines and the trace are identical with and without it --
  the game cannot tell.
- **SMB3 -- `Smb3Probe --map-music MAP.spc LEVEL.spc`:** world 1's map in a
  pack with one file, 1-1 (by its cartridge address) with another; with the
  real engine, the map's file plays on the map, the level's in 1-1 and the
  map's again on the way back (both songs are `$02`, in different banks), and
  with the same pack and no music all of WRAM is the same at the end of the
  same 1099 frames. A/B: without the level's hook, 1-1 keeps the map's file.

### E4, step 4c: SMB2's areas (2026-10-01)

SMB2 was first left to E8, with the rest of SMB2's pack support; but giving
the cartridge's own SMB2 areas new music needs none of E8's repointing, only
a hook, so it is here and the Music dropdowns cover all four games.

- **The hook:** SMB2 picks a sublevel's song in `SMB2U_SetLevelMusic` (a
  table by level and sublevel, into `$0546`, sent unless it is playing
  already). `Game::PackAreaMusic` asks `Options::areaMusic`
  (`Games::Smb2AreaMusic`, by `$0533 << 8 | $0534`, the level and sublevel)
  after both of its callers: `Game::SetLevelMusic` and the loader's
  streaming loop, which calls the routine directly -- the first try hooked
  only the former and replaced nothing. `Installed::Smb2Music` answers from
  `Pack::areaMusic` (SMB2's own levels, and their areas' own choices, are
  E8's). Subspace and the boss rooms are other songs, played as ever; the
  star's end sends the area's song again, which is still replaced.
- **The provider, a fix for every game:** an area with the same song but
  other music (the game sends no new command for it) now switches to the new
  music at once (`SetReplacements`), where it used to play on with the old.
- **Checks -- `PackCheck --music FILE.spc`:** from the test start
  (`smb2:1-1`) with the real engine and each frame's audio rendered, a pack
  giving 1-1 an SMW Central `.spc` replaces its song (`$01`) for 1019 of 1201
  frames, and the same start with the same pack and no music has all of WRAM
  the same after the same frames. `MusicCheck`: the same song into an area
  with other music switches to it at once. SMB1's digest A/B and SMB3's
  `--map-music` still pass.

### E4, step 5: the editor's Music dropdowns (2026-10-01)

- **The picker (`Editor/MusicPicker.h`):** one `MusicChoice` --
  - the original;
  - a track of the games (the catalogue's 76, by group and name);
  - or a file of the pack's.

  A file is imported from a path, checked for the `.spc` header, and named
  uniquely in the pack. The picker also sets the start trim and volume, and
  a hurry file for SMB1/SMBLL areas, with a note that a file whose driver
  hurries itself (SMAS's, SMW's) needs none.
- **The preview:** `MusicPreview`, an `ISongProvider` playing the choice as
  `Packs::ResolveMusic` makes it, trimmed and at its volume. It is pumped
  to the audio device at the game's rate (`AudioOut::PumpFrame(provider)`)
  while nothing is being played, and stops when a test starts.
- **Where it is:**
  - The map inspector has one for the map's music (`Map::musicChoice`).
  - The level tabs have a "Music (the pack's)" pane under the list, one
    picker per area of the selected cartridge level, bound to
    `Pack::areaMusic` (an entry only while its choice is not the original):
    - SMB1/SMBLL: the areas it reaches;
    - SMB3: its level data and the second area its header names.
  - The pack row (folder, Open, New, Save) is on every tab now, not only
    the maps tab.
  - A level played from the list with a pack open takes the pack's music:
    a music-only install, the pack's files and choices with none of its
    levels laid out.
  - SMB2's areas are in the format and the runtime (4c); their dropdowns
    come with E8's SMB2 tab.
- **The areas a level reaches (`Packs::SmbAreasReached`):** a `$xE` sprite
  entry is followed only when it applies in the slot's world, as
  `CODE_03C5D3` applies it (SMBLL's `CODE_0DC46A`: world 9 takes all of
  them, A-D match with hard mode's +9). The unfiltered walk
  (`SmbVanillaLevel`, which keeps every area) finds 20 for 1-1.
  - A shared room can still lead into another level of the same world:
    1-1's bonus room `$C2` also exits into 1-2's `$40`. The pane names such
    an area as that level's start.
- **Two bugs this step found:**
  - **Bit 7 of `$0750`.** An area change (`$xE`) stores its byte whole,
    and bit 7 is the sprite list's page flag: coming back out of 1-1's
    bonus room leaves `$0750` at `$A5`. `LoadLevelHeader` reads only bits
    0-6, so that is still `$25`, but `Pack::areaMusic` matched the whole
    byte, and 1-1's pack music stopped after the bonus room. Cartridge
    areas now match on bits 0-6, and the walk gives each area as its bits
    0-6.
  - **Replacements outlived their game.** A game sets replacements only
    through its own hook, which runs only with `Options::areaMusic` set,
    so a game without one played on with the last game's. The app is one
    case: a Custom-mode pack level, then Normal mode. The editor is
    another: a pack play, then a plain one. `Cartridge` now clears them at
    construction and on every game switch, with the guest tags. A detour's
    trip game therefore starts with none, and the SMB3 map that sent it
    sets its own again as it reloads.
- **Checks:**
  - `SMASEditor --self-test` adds:
    - 1-1's areas (`$25 $42 $40`) and the unfiltered walk's 20;
    - The Lost Levels' 9-1 taking every exit;
    - the preview playing a track (RMS 285) and silent at volume 0;
    - the import taking an `.spc` and refusing the editor's own `.exe`;
    - 1-1 played with a pack open replacing its song for 385 of 600
      frames, and 0 with none. That last check also caught the stale
      replacements: it read 385 both ways.
  - `MusicCheck`: an area's music on `$25` plays on `$A5` but not on `$26`.
  - `Smb3Probe --map-music` adds 1-2 as a panel into SMB1's 1-1. The trip
    plays none of the map's music, and the map has it back after.
  - Each was A/B-proven: with its fix taken out, its check fails.
  - `--ui-shot` pictures show the pane on each level tab and the picker in
    the map inspector.
  - The state-digest A/B, `--map-ab`, PackCheck and `RandomizerCheck --only
    detour` still pass.

### E4, step 6: the done-when (2026-10-01) -- E4 complete

- **Every sound effect over an SMW Central file -- `MusicCheck --spc
  FILE...`:** run on three of them:
  - two versions of one song (`shopwave`, `vapourwave`);
  - and Tectonic Complex.

  All are AddmusicK `.spc`s with their own samples, kept out of the repo.
  - **The setup:** each file replaces SMB1's overworld song. Every ID from
    `$01` to `$7E` is then sent on each sound port (`$2140`, `$2141`,
    `$2143`).
  - **What counts as an effect:** an ID that takes a voice (`$1A`). That
    makes 282 per file: port 0's table runs to `$47` and port 3's to `$4E`,
    and past a table the engine plays whatever it reads. 204 of them are
    audible with SMB1's samples; the rest are silent even with no
    replacement.
  - **The check:** for every one, the mix less the file alone is exactly
    the engine's effect with its music muted, voice for voice. The worst
    difference is 0.00% of an effect, and no sample clipped.
  - **A/B:** with a replacement no longer muting the engine's music, 0 of
    282 match.
- **The game cannot tell -- `Smb1PlayerProbe --music-report
  --state-digest`:** a pack giving 1-1's area each file, against the same
  pack with none:
  - over the scripted 1-1 run, the song `$02` is replaced for 304 frames,
    with a sound effect over it on 58 of them;
  - the trace and the state digest are identical (895 lines) for all three
    files.
- **The rest, from the steps:**
  - the voice mask splits the mix exactly (step 1);
  - the provider's ports are the same with and without a replacement (2);
  - every game's 76 tracks rip and play (3);
  - the hurry, the engine's own and AddmusicK's (4a);
  - SMB3's map and levels and SMB2's areas, with WRAM identical (4b, 4c);
  - the dropdowns and the preview (5).

**E4 is complete.** Its done-when holds: a level plays an imported SMW
Central `.spc` with custom samples while every sound effect still plays,
and the same run with and without it has the same state digest. SMB2's
dropdowns come with E8's SMB2 tab; the format and runtime already carry
its areas' music.

### E5: what the research found (2026-10-01)

**An area's format** (as `CODE_04C041`/`CODE_0EC3BD` and the decoders
`CODE_03A5CC`/`CODE_0DA316` read it):

- **Two header bytes:**
  - byte 0: foreground scenery (bits 0-2; 4-7 set the background colour,
    and SMB1 folds them all to 4), entrance (3-5), timer (6-7);
  - byte 1: terrain (0-3), background scenery (4-5; SMB1 folds 1 to 0),
    area style (6-7; 3 is the cloud override).
- **Objects:** two bytes, three when byte 0's row nibble is `$F`.
  - byte 0: column (high nibble), row (low nibble);
  - the page flag is bit 7 of the object's last byte;
  - rows 0-`$B`: byte 1 = type (bits 4-6) and size (0-3). Type 0 is a
    single block picked by the size, 7 a pipe, 1-6 platforms, rows and
    columns of bricks, stones and coins;
  - row `$C`: holes, rope, bridges, water, coin-block rows;
  - row `$D`: a page skip (byte 1 bit 6 clear: page = bits 0-4), or one of
    the fixed objects (J-pipe, flagpole, axe, chain, bridge, scroll stops,
    generators, the loop command; SMBLL adds wind on and off);
  - row `$E`: a scenery or terrain change;
  - row `$F`: the SMAS alternate objects (48 in SMB1, 64 in SMBLL; a
    table of which do something);
  - `$FD` at an object's start ends the stream.
- **Sprites:** two bytes (column/row; page flag, hard-mode bit, ID), three
  for a row-`$E` area change (area byte, world in bits 5-7, page), a
  row-`$F` page jump, `$FF` at an entry's start ends the list.
- **Round-trip hazards:** several encodings mean the same thing, and
  vanilla uses them, so the editor keeps every object's raw bytes and
  writes them back unless the object was edited:
  - header values the games fold;
  - unused bits in scenery changes;
  - column nibbles on page skips;
  - a page flag versus an explicit skip;
  - SMB1's single-block aliases.

  Objects must stay in stream order: the decoder never sorts, and a maze's
  loop command restarts at fixed stream offsets.
- **Caps:** five objects decoding at once, a sprite list of 256 bytes.

**Two bugs this found, both fixed in step 1:**

- **`Packs::ReadObjects` stepped two bytes per object**, so a row-`$F`
  object could hide the real `$FD`. It got the stream's end wrong for 15
  of SMB1's 34 areas and 32 of The Lost Levels' 71, reading on into other
  data (the copy still held the real stream, which is why E0's relocation
  A/B played the same).
- **A warp zone skipped `Options::levelEntry`.** The warp writes the area
  byte from the ROM tables, and only a randomizer slot re-read it, so a
  pack level in a warped-to slot started with the cartridge's area. The
  warp now re-reads through the hook when one is set (both games).

**The campaign** (what a world-advance hook must cover):

- **Picking a level:** `ReadLevelIDByte` (the level-ID tables, wrapping
  worlds past 8 / D to 1-1) is where `levelEntry` already sits.
- **Advancing a world:**
  - SMB1: `Cutscene_Finish` (`CODE_038B15`), whose `world >= 7` test
    chooses the ending, and the Peach-or-Toad choice;
  - SMBLL: `AdvanceToNextWorld` (`CODE_0D885C`), the ending menu
    (`CODE_0E819D`), the `$0EC4` final-castle flag, and 9-4's roll into A
    (`CODE_0DB0B0`);
  - both: the warp zones' world tables, and the randomizer's
    `Foreign.cpp` copies of the cleared-boss step.
- **Behaviour keyed by world:** about 40 comparisons and world-indexed
  tables (Bowser's fire and hammers, the fake Bowsers, the loops, the
  hidden 1-up, the preview's sprites, the Toad scene). A pack world needs
  a "counts as world N", as SMB3's maps have `levelsWorld`.
- **The shown world:** one tile on the status bar and the preview
  (`$0A-$0D` are A-D), all of it already through
  `RandoShownWorld`/`RandoShownLevel`.
- **The save:** world, shown level and level index per file, kept only if
  ahead. Game select draws worlds up to 13, and a world byte with bit 7
  set means an empty file. Pack progress needs its own store, as SMB3's
  pack maps have (`Packs/MapProgress.h`).

### E5: the steps

1. **The format and its round trip.** `Packs/SmbArea` decodes an area into
   its header fields, objects and sprites, each named per game and keeping
   its raw bytes, and encodes it back. Checks: every vanilla area of both
   games re-encodes byte-identically, and an edited object re-encodes to
   what the decoder reads back. Plus the two fixes above.
2. **The level editor.** The canvas with its objects and sprites marked;
   pick, drag, resize, add from a palette of thumbnails the real loader
   draws, delete; the header's fields; the level's areas and their links
   (pipes, vines, `$xE`); undo; a new level from a vanilla one or a
   template; meters (sprite list, objects per column). It saves into the
   pack's levels and slots, and F5 plays the level being edited. Check: an
   edited area renders the same in the editor as in the game.
3. **The campaign format.** A pack's SMB1 / The Lost Levels worlds: each an
   ordered list of levels (the pack's or the cartridge's), what it counts
   as for world-keyed behaviour, the name it shows, and Replace or Add.
4. **The campaign runtime.** The world-advance hook at the sites above,
   more worlds than the cartridge has, the shown world, warps into pack
   worlds, and the pack's own progress store.
5. **Add mode and the done-when.** The pack's worlds after the
   cartridge's: SMB1's after Peach's 8-4 (instead of the second quest),
   The Lost Levels' after D-4. A new level plays, and an Add pack's world
   9 follows vanilla 8-4.

### E5, step 1: the format and its round trip (2026-10-01)

- **The codec (`Packs/SmbArea.h`):**
  - `DecodeSmbArea` reads a `Pack::SmbArea` into its header
    (`SmbHeader`, each field a getter/setter), its objects (`SmbObject`)
    and its sprite entries (`SmbSprite`). Each keeps its own bytes,
    because several encodings mean the same thing and vanilla uses them;
    `ObjectBytes`/`SpriteBytes` write them back. A byte past a terminator
    is an error, not data.
  - `Place` works out each entry's page and stream offset as the games'
    parsers do.
  - `DescribeSmbObject` / `DescribeSmbSprite` name them per game.
- **The rule the check found:** the sprite list's guard (`$073B`)
  outlives a page jump. `CODE_03C51F` steps past the jump and parses the
  next entry at once, so that entry's page flag is swallowed, and a jump
  straight after a jump is no jump. The research had missed it. Areas in
  both games depend on it (SMB1's `$40` and `$65`, The Lost Levels' `$40`,
  `$26` and `$63` among them), and the codec put their later sprites a page
  late until it was modelled.
- **The games' own word on it:** a debug hook in each game reports every
  object the decoder claims (`CODE_03A78D`) and every sprite entry the
  parser positions (`CODE_03C541`), with its stream offset, page and
  column (`Game::SetDebugPlacementHooks`). `Game::DebugParseSpriteList`
  runs the parser alone, the screen's edges set from Layer 1 first.
- **The two fixes** from the research (`ReadObjects`, the warp's
  `levelEntry`). The warp's check comes with step 4, which plays warps
  into pack worlds.
- **Checks -- `Tools/SmbAreaCheck`:** every area each game's level table
  and its areas' `$xE` entries reach, in the worlds they apply in.
  - **Round trip:** SMB1's 34 and The Lost Levels' 70 areas decode and
    encode back byte-identically. The old two-byte reader got 15 and 31
    of those stream ends wrong.
  - **Placement:** each area entered with the game's own loader and
    scrolled through. Every object (1,948 and 4,317) and every sprite
    entry (456 and 881) the game places is where the codec says, page
    and column.
  - **Ten objects are never placed**, all in The Lost Levels. They are
    vanilla objects the cartridge itself never draws: five objects are
    already decoding (the five slots), and the page passes them by. For
    example, area `$00` has four rows of stone 16 wide at column 0, so its
    objects at columns 9, 13 and 15 are dropped. Step 2's meter for
    objects at once is for exactly this.
  - `SMBAREACHECK_DUMP=AA` lists an area's entries with both positions.
- **Unchanged:** the pack-mode relocation A/B with a fresh vanilla pack
  made by the fixed reader (152/152 IDENTICAL, both controls holding),
  SMB1's state digest, PackCheck and `RandomizerCheck --only detour`.

### E5, step 2: the level editor (2026-10-02)

- **What it edits.** A pack's SMB1 / The Lost Levels levels, one area at a
  time (`Editor/LevelEditor.h`). The levels tab lists "The pack's levels".
  - "Copy this level into the pack" takes a cartridge level with the
    areas it reaches (`Packs::SmbVanillaLevelReached`).
  - "New level" starts from the template (`Packs::SmbTemplateLevel`): 1-1
    emptied to its header, scenery, terrain, fixed objects and castle, so
    the ground runs unbroken to the flagpole.
- **The canvas is drawn by the game.** `Editor::BuildSmbAreaCanvas` maps
  the area's own bytes into the last free bank and hands them to the
  loader through `Options::levelSource`. It then enters the area as a pipe
  would (`DebugEnterArea`) and reads BG1 the way `BuildCanvas` does.
  - Each object is marked yellow and each sprite entry red, where the
    codec places it.
  - A click picks an entry, a drag moves it, and Delete removes it.
  - The palette ("Add", grouped as the listing groups them) places a kind
    at the next click.
- **The inspector:**
  - the picked entry's fields: kind, row, width or height, an area
    change's target, world and page, and hard-mode only;
  - the header;
  - every object and sprite entry in a list;
  - the area combo, with "Add an area" and "Remove this area". A new
    area takes the lowest index of its type the level does not define,
    so its byte stays inside the cartridge's tables;
  - "Plays", the slot the level takes the place of (`Pack::slots`), or
    none.
- **Undo and redo** work per level, 200 deep, and cover every change,
  areas included.
- **Writing the streams again (`SmbAreaData::Repage`).** After a move, an
  addition or a removal, every entry goes in column order. A page flag is
  set when an entry is one page on, and a skip (objects) or jump (sprites)
  is inserted when it is further. Pages run 0-31.
  - Every vanilla area keeps its positions, and the game places the
    repaged streams where the codec says: SMB1 2,015 entries in 31 areas,
    The Lost Levels 4,666 in 65.
  - A/B: without the skips, 9 and 19 areas move.
  - The 8 maze areas are left out, because their area-loop command
    restarts the stream at fixed offsets. The editor warns on them.
- **The meters.**
  - The sprite list's bytes, against its 256.
  - Objects at once, against the decoder's five slots
    (`SmbForecastDecode`): it runs the decoder's own rule column by
    column, including a blocked object dropping the rest of its page.
    Dropped objects get a red X.
  - The forecast matches all 10 objects the cartridge itself never
    draws. Counting overlapping spans finds 4 of them.
- **F5 / "Play this level"** lays the pack on the machine before a fresh
  power-on and plays the level from its test start
  (`Packs::RequestForLevel`): its first slot, or by content ID. The pack's
  options are set before every frame (`SetPackOptions`, shared with map
  play).
- **The runtime keys a pack's SMB areas by bits 0-6** (`Packs::Installed`).
  Bit 7 is the sprite list's page flag, which an area change carries into
  `$0750`. The first area with a given key wins.
- **Checks:**
  - `SMASEditor --self-test`: each game's 1-1 copied into a pack with a ?
    block added. The editor's canvas of that area matches the game's own
    canvas of the pack's level in 1-1's slot, with 0 pixels different. It
    differs from the cartridge's 1-1 by 252 pixels, which is the block.
    A/B: without the pack's options on each frame, 252 pixels differ and
    the check fails.
  - `SMASEditor --self-test`: the template plays in both games, loads its
    area from the pack, and running and jumping clears it.
  - `Tools/EditorScripts/level_edit.txt` (22 checks): pick, move, undo
    and redo, delete, add, play (Mario in normal play), a new level, and
    adding, removing and undoing an area.
    - New verbs: `add-object`, `add-sprite`, `move-picked`,
      `delete-picked`, `level-undo`/`level-redo`, `play`, `run-game N`
      (a script's waits are host frames, so the game runs on the clock),
      `stop`, `new-level`, `add-area`, `remove-area`.
    - New checks: `expect-playing`, `expect-areas`.
  - `SmbAreaCheck` adds the repage pass and the forecast against the
    game.
- **Unchanged:** the map scripts, PackCheck, and the pack-mode relocation
  A/B with fresh vanilla and tampered packs (152/152 IDENTICAL, both
  controls holding).
- **Left from the step's list:**
  - The palette is names, not thumbnails the loader draws.
  - A size is changed with its slider, not by dragging an edge.

### E5, step 3: the campaign format (2026-10-02)

- **The format (`Packs/Pack.h`, pack format 6):** a `SEQ ` chunk per game,
  `Pack::campaigns`, at most one each for SMB1 and The Lost Levels.
  - **Mode:** `Replace` means its worlds are the game, and a new game
    starts in the first. `Add` means the cartridge's game, with these
    worlds after its last: after SMB1's 8-4 (in place of the second
    quest), after The Lost Levels' D-4.
  - **A world (`CampaignWorld`):**
    - `label`: one character, 1-9 or A-Z, the font's tiles
      (`CampaignLabelTile`). If empty, its place shows instead
      (`CampaignShownLabel`), counted on from the cartridge's last world
      in Add mode, so an SMB1 Add pack's first world shows as 9.
    - `countsAs`: the cartridge world the games' world-keyed behaviour
      sees. SMB1 0-7; The Lost Levels 0-12, where 8 is world 9 and 9-12
      are A-D.
    - `hard`: the second quest, or hard mode.
    - its levels in order.
  - **A level (`CampaignLevel`):** the cartridge's, as people name it
    ("1-2", intro included; `CartridgeLevelName`), or the pack's by name.
    A cartridge entry plays the cartridge's level, whatever the pack
    slots there.
  - **pack.json** summarises each campaign as names ("1-2", "New level").
  - **Load refuses:**
    - a pack level the pack lacks, or one of another game;
    - a cartridge level the game lacks;
    - a `countsAs` past the game's worlds;
    - a label that is not one tile;
    - two campaigns for one game.
  - Older packs load with no campaign.
- **`Packs::CartridgeCampaign`** is the cartridge's worlds as a campaign:
  each world counts as itself, has its four levels, and The Lost Levels'
  A-D are hard. It is where the editor's "Start from the cartridge's
  worlds" begins.
- **The editor (`Editor/CampaignEditor.h`):** the SMB tabs' "Campaign"
  button, beside "New level".
  - The middle shows each world as a row of its levels in play order; the
    pack's own levels are in yellow.
  - The inspector has the mode, the worlds (add, remove, earlier, later)
    and the picked world: its label, "Counts as", the second quest or hard
    mode, and its levels (reorder, remove, add from the pack's levels and
    every cartridge level).
  - Undo and redo cover every change.
  - **A fix along the way:** opening or starting a pack now clears the
    level editor's undo history too (`LevelEditor::Forget`). Before, an
    undo after opening another pack put the old pack's level into it.
- **Checks:**
  - **PackCheck `--io`:** the sample pack carries an Add campaign with a
    pack level, a cartridge level and a labelled hard world. It round-trips
    equal, and Load refuses each of the five spoilt campaigns and a second
    campaign for the same game.
  - **`Tools/EditorScripts/campaign_edit.txt`** (24 checks): an empty
    campaign showing as world 9 in Add mode, levels of both kinds added and
    moved, a labelled second world, undo and redo across a removal, then
    saved and loaded back equal. Its verbs are `campaign` and the
    `campaign-*` family.
  - **Unchanged:** the editor self-test, PackCheck, `level_edit.txt` and
    the map scripts. Every target builds.
- **Not yet played:** nothing reads a campaign at run time until step 4.

### E5, step 4: the campaign runtime (2026-10-02)

- **The model (`Games/Common/LevelSource.h`'s `SmbCampaign`, set as
  `Options::campaign`; each game's `Campaign.cpp`).**
  - Each player has a place in the campaign: a world and a level of it,
    and whether its worlds are reached yet (an Add campaign starts in the
    cartridge's own). `Packs::Installed::SmbCampaign` builds it once:
    labels become tiles, pack levels become content IDs, and empty worlds
    are dropped.
  - While a level plays, the counters (`$075F`, `$075C`, `$0760`) hold
    the content's coordinates, as the randomizer's level shuffle does. A
    cartridge level gets its own, so it plays exactly as at home, intro
    walk included. A pack level gets the world its campaign world counts
    as, on that world's main area index, since a pack level never has an
    intro.
  - Hard mode is the world's. For The Lost Levels it is also always on
    for a cartridge level of A-D, whose areas are worlds 1-4's in hard
    mode.
- **The level sources (`QueryPackLevel`):**
  - a test start's pack level, else the campaign's;
  - for a campaign's cartridge level, `kCartridgeLevelOnly`, so the
    pack's slots never replace it.
- **Where the place moves on:**
  - **The flagpole:** the next level, or the next world after a world's
    last. The hidden 1-up is armed as the cartridge arms it.
  - **A castle's end:** at the axe the world counter becomes what the
    world counts as, so the cutscene is Toad's, or Peach's for one that
    counts as 8. `Cutscene_Finish` then moves the place on as the
    flagpole does. After Peach it goes through `StartNextLevelAfterDeath`,
    as the cartridge does after its ending.
  - **A warp:** "world N" is the campaign's Nth world, clamped to its
    last.
  - **A game over:** a continue restarts the place's world.
  - Past the last world it starts again at the first. SMB1's Add
    campaign is entered at the cartridge's 8-4 `Cutscene_Finish`, in place
    of the second quest. The Lost Levels' Add entry, after D-4, is step 5's.
- **"WORLD x-y"** shows the place: the world's label (or its place) and
  its level.
- **The save:** the place goes in the file's Enhanced Save section
  (`EnhancedSave::kCampaignValid`/`In`/`World`/`Level`), whatever the
  option, as SMB3's pack maps do. That is SMB1's section, and a new one at
  `$20` for The Lost Levels, which the shell now clears with the file.
  - The file's own world byte records the place's world, capped at 8 or
    D (an Add campaign's worlds all record 8-4 or D-4), so game select
    shows it.
  - Picking the file's own world in game select resumes the exact place.
    Picking another world starts that world of the campaign (in Add mode,
    the cartridge's).
- **The app:** `UI::ApplyGameOptions` hands each game its campaign
  wherever the pack's levels play (Custom mode). A test start never uses
  it.
- **The editor:** "Play the campaign from here" in the campaign
  inspector launches as game select would, a new game picked at that
  world (`PlayCampaign`). The editor's F5 is a test start, which a
  campaign never plays in.
- **A cartridge limit, not the runtime's:** Peach's ending replaces the
  room with 8-4's last one. A castle counting as 8 that isn't built like
  8-4's last room loses its floor under the ending, and the player falls.
  The campaign moves on correctly once the ending reaches its last state.
- **Checks:**
  - **PackCheck `--campaign`**, per game, from game select on a fresh
    machine. A Replace campaign of three template levels, told apart by
    their header timer (`$0715`):
    - a new game starts at the campaign's 1-1, with "WORLD 1-1" showing;
    - four staged flagpoles step A, B, C (world "Q", counting as 4: the
      status bar shows tile 26), A, then wrap to the start, with the
      counters holding each world's counts-as value;
    - a game over in world Q continues there;
    - the pause menu's SAVE writes the place;
    - a fresh machine from that file resumes at world 1's B, where game
      select's pick alone would start A;
    - the control, with no campaign, plays the cartridge's 1-1 with
      nothing from the pack.
    - A pack castle, the player dropped onto its axe: Toad's whole
      cutscene (counting as 2), and Peach's from its last state (counting
      as 8). Either way the campaign's next world follows.
    - A staged warp, through a pack level's enterable pipe, reaches the
      campaign's fourth world.
    - A/B: with the saved place ignored, the resume fails; with
      `CampaignCutsceneFinish` off, both castle checks fail; with
      `CampaignWarp` off, both warps fail.
  - **`campaign_edit.txt`** (27 checks) adds a play from world 1. It
    plays the cartridge's 1-2, as at home, as the campaign's 1-1.
  - **The faithful path:** `wram_gate.py --probe` with this tree's probe
    is IDENTICAL on all 154 runs. RandomizerCheck (700 checks), PackCheck,
    the editor self-test and the other editor scripts all pass.
- **Left for later:**
  - The Lost Levels' Add entry after D-4 (step 5).
  - Game select showing a campaign's worlds past 8 / D.
  - A world counting as D in The Lost Levels, whose ending may hand back
    to the shell before `Cutscene_Finish`; untested.

### E5, step 5: Add mode and the done-when -- E5 complete (2026-10-02)

- **SMB1:** an Add campaign is entered where the cartridge would start its
  second quest. Peach's ending menu runs `RestartInHardMode` (world 1,
  second quest) and then `Cutscene_Finish` with `$1680` set. Keying the
  entry on `$1680` as well as world 8 starts the campaign's first world
  instead, out of the second quest.
- **The Lost Levels:** after D-4 the ending's menu (CODE_0E819D) would
  hand back to the shell. `CampaignAfterLastCastle` treats D-4 as the
  cartridge treats 8-4: `$1680 = $10`, so CONTINUE and SAVE return to the
  cutscene, whose `Cutscene_Finish` starts the campaign's first world.
- **A general rule this needed:** `Cutscene_Finish` moves a place on only
  when a level of it was being played (`inContent`), never a place just
  entered.
- **The done-when (PackCheck `--campaign`):**
  - **"A new level plays":** the template and every staged step play a
    pack level; the castle checks walk Toad's whole cutscene.
  - **"An Add pack's world 9 follows vanilla 8-4":** from the cartridge's
    own 8-4, at the ending menu's last state, the campaign's first world
    plays, shown as world 9, out of the second quest. The Lost Levels', at
    D-4, shows as world E.
  - **Controls:** without the campaign, SMB1 starts its second quest at
    1-1, and The Lost Levels' menu does not hand back to the cutscene. An
    Add campaign's new game is the cartridge's own 1-1, with nothing from
    the pack.
  - **Staging:** both endings are staged at the menu. Its own opening
    waits for the sound ports to fall quiet, which only the ending's
    silence gives, and a level's music never does.
- **Step 1's warp fix, checked:** with no campaign, a warp to world 4
  starts the pack's level slotted in 4-1, not the cartridge's.
- **Unchanged:** `wram_gate.py --probe` 154/154 IDENTICAL, RandomizerCheck,
  PackCheck, SmbAreaCheck, the editor self-test and the editor scripts.
- **E5 is complete.** Left over from its steps:
  - The palette is names, not thumbnails the loader draws.
  - A size is set with its slider, not by dragging an edge.
  - Game select does not show a campaign's worlds past 8 / D.
  - A world counting as 8 needs a castle built like 8-4's last room for
    Peach's ending.

### §9a: the editor's internal mode (2026-10-01)

`SMASEditor --randomizer-maps` edits the randomizer's own SMB3 maps:
- the folder is `Source/Randomizer/Maps/hub`;
- it opens on the maps tab;
- a panel may be "A randomizer slot" (`PanelContent::Kind::RandomizerSlot`),
  and never a pack's level.

Played in the editor, a slot panel opens a stand-in level. Dealing levels
into slots, the hub's progress in the run's file and its Archipelago logic
are §9a's items 2-4, still to come.

### The map editor, from play-testing (2026-10-02)

- **Pipes to other worlds.** A panel's "Opens" has "A pipe to another
  world", which is both a link to a map and the warp zone's own pipes.
  - "Goes to" lists the pack's maps, the cartridge's worlds 1-8 and "World
    N, by the warp zone's rule" (the warp zone's pipes, which a copied hub
    starts with; a note says what the rule does in each mode).
  - A cartridge world the pack has no node for is added as one, and
    reused the next time.
  - "Comes out at" (its start or a square) and "On the way" (straight
    there or a pipe level) are radio choices.
  - The SMB3 level list leaves the warp zone's pipes out.
  - **A crash came with it:** adding the node mid-draw moved the pack's
    maps under the inspector's pointer to the current one. It is now added
    at the next frame's inspector. `Tools/EditorScripts/map_pipes.txt`
    takes the list's path, and segfaulted on the old placement.
- **Screen edges** (the canvas toolbar's "Screen edges", on by default):
  a line where each 16-column screen meets the next and each screen's
  number, from 0 as the panel inspector counts them, on pack maps and on
  the cartridge's worlds (`Editor::DrawScreenEdges`).
- **Script verbs:** `pick-panel N`, `link-world W`, `expect-maps N`,
  `zoom N`.

### E4, after: a report that a song "uses the wrong samples" (2026-10-02)

Nothing wrong was found, and nothing changed in what plays:

- **Every game's songs use the same samples.** Each game's music bank
  writes only songs (`$C000`); the samples are the shell's (`$3C00`
  directory, `$4000` data), and no game uploads more.
- **A ripped track is the engine's own song.** `MusicCheck` now reports
  each rip against the engine that made it, carried on (it is a report,
  not a check). The tempo never drifts, and the rip's engine RAM stays
  the engine's apart from scratch bytes, its echo buffer at a shifted
  position and its random numbers.
  - What still differs is what an `.spc` cannot hold: the rip runs a few
    samples off, keeps no voice mid-note and no echo history, and the
    songs that roll the engine's random numbers (`$18`/`$19`, stepped in
    its idle loop) roll them differently: Bowser's battles, the airship,
    Hammer Bros, Battle Mode. 64 of 76 are within 5% on loudness.
- **One real fix on the way:** `SpcSongProvider::ExportSpc` wrote RAM
  `$F0-$FF` as RAM, where an `.spc` keeps the SMP's registers (the timer
  targets, the control register, the timers' counters). It now writes
  them as blargg's `save_spc` does: `Snes_Spc::save_spc_ram`, a local
  change to the vendored core recorded in its README.

### More from play-testing (2026-10-02)

- **Importing an `.spc` said "cannot open"** for a path pasted with
  Explorer's "Copy as path" quotes, and `std::fopen` could not open a name
  outside the ANSI code page. The picker now trims the quotes and spaces,
  opens through a UTF-8 `std::filesystem::path`, says whether the file is
  missing or will not open, and has a Browse... button
  (`SDL_ShowOpenFileDialog`, `.spc` filtered). The editor self-test pastes
  a quoted path into a folder named `smas editor é test`; without the quote
  handling it fails.
- **`--randomizer-maps` opened on the cartridge's World 1**, whose read-only
  view has no inspector, so the hub looked as if its menu had gone. It opens
  on the hub's first map. (`--ui-shot` without `--ui-select` now leaves the
  selection as it opens.)
- **"Play this map" played its sound seconds late.** Getting onto the map
  runs SMB3's title and a new game at once, and every one of those frames
  queued its audio. `Platform::AudioOut::Flush` drops it once the map is
  reached (the engine still ran every frame, so it stays where the game is).

### E1, steps 4 and 5: test from here, results on the canvas, packs (2026-10-08) -- E1 complete

- **"Play from here"** (`Games::ForeignStart::startHere`, `startX`/`startY`):
  a right-click on a level's canvas -- a cartridge level's, the level
  editor's, an SMB3 pack level's -- plays it from there. R takes the same
  spot again.
  - **SMB1 / The Lost Levels** take the screen as the level's starting
    screen (`$075B`, set in `FinishForeignStart`): the game's own restart
    past a checkpoint builds the columns and places the player, so nothing
    else is written.
  - **A start can only use a screen an object starts on**
    (`Packs::SmbStartScreens`), and the menu offers the last one at or before
    the click. The restart sets the decoder's backloading flag (`$0728`),
    and only an object on exactly that page clears it (`CODE_03A769`); from
    any other screen `DecodeObjectStream` loops for good, as the cartridge's
    would. Its checkpoints are all on such pages. Found by the script below:
    the template level (no object between its start and the flagpole) hung
    on screen 5.
  - **SMB3** (`Game::StartHere`): in the level's first load, after the
    loader and before the first screen's columns, the player at the spot (X
    on a metatile's middle), the camera `$80` to his left (`CODE_29E1A9`'s
    arithmetic), Layer 2 at half, the loaders' start column from the camera
    with the pipe exit's step back (`CODE_29E1CD`, `PipeExit_CODE_208E81`),
    and no header entrance (`$0545`). Before the loader, `$0211` gets the
    camera's screen, which picks the header's alternate-area groups. His first
    frame (`CODE_23C0CD`) would write the header's X back: `LevelEngine::
    keepStartX` keeps his. The camera's Y stays the header's; vertical levels
    start as usual (their canvas is refused anyway).
- **Results on the canvas** (`Editor/TestMarks.h`): the editor follows the
  player through a test, and each death or clear is marked where he last was
  in normal play -- a skull or a flag, with its time -- in the area it
  happened in. Marks stay until the level is edited (the level editor's
  every change), or "Clear the marks".
  - Areas are told apart by SMB1/SMBLL's object stream address (`$FA-$FC`,
    which only an area's load sets) and SMB3's kept pointer (`$1EBB-$1EBD`,
    with the tileset and the bonus room's flag). Not `$0750`: SMB1's sprite
    list writes a pipe's destination area into it as it passes the pipe, so
    a death on 1-1's screen 5 read as the bonus room `$42`. A pack level's
    marks are kept by area byte, read as the area loaded, since the level
    editor draws its areas at other addresses.
- **Packs in the editor** (most of step 5 came with E2-E5): SMB3's tab now
  lists the pack's SMB3 levels with the panel each takes the place of, plays
  them (F5, Play) and draws them through the installed pack (`BuildCanvas`'s
  `eachFrame` now reaches SMB3 too). **"Open in the port"** starts
  `SMASPort` beside the editor: `--pack <absolute folder> --play level:NAME`
  for a pack's level (the pack saved first), `--play SPEC` for a cartridge
  level.
- **Verified:**
  - `SMASEditor --self-test --start-only`: 1-1 from screen 5 in SMB1 and The
    Lost Levels (on screen 5, standing on the ground; a death marked there,
    in 1-1's area); SMB3 1-1 from X `$2C0`, on the ? block the canvas shows
    there (his X `$2C8`, the camera `$248`, alive, and the screen showing
    the canvas at the camera: 1911 of its drawn pixels, 33 at the level's
    start); an SMB3 pack level (1-1's copy) drawing as the cartridge's 1-1
    and playing from here; "Open in the port"'s command line.
  - A/B: without the `$075B` write SMB1 starts on screen 0; without
    `keepStartX` SMB3 starts at `$218`; without the camera, the camera check
    fails; with the camera but no start column, the screen matches 107 pixels.
  - `Tools/EditorScripts/test_marks.txt` (14 checks): the template's snap to
    screen 0, a block on screen 5 making it a start, two deaths marked on
    their screens, and an edit clearing them.
  - The full self-test also requires the template level's clear marked past
    its middle.
- **Not tried in a window:** "Open in the port" launching a real SMASPort
  (its command line is checked, and the port's `--pack --play` is E0's).


### E7: what the research found (2026-10-08)

**An area's level data** (`SMB3_LoadLevelDataAndHeader`, `LevelLoad.cpp`;
the disassembly's `Notes.txt` 306-467 has the same bit by bit):

- **The header, 13 bytes:**
  - 0-2 / 3-5: the second area's level and sprite pointers (a pipe or door
    with `$0414` 1 or 3 swaps them in, `CODE_29E02E`; that area's header
    points back);
  - 6: start Y (bits 5-7, ignored on a pipe's arrival), screens - 1 (0-3);
  - 7: `$073B` (0-1), background colour (2-4), the start X `$0426` (5-6),
    `$0562` (7);
  - 8: `$0379` (7, the door's second entrance), vertical scroll (5-6),
    vertical level (4), the second area's tileset (0-3);
  - 9: entrance (5-7), graphics and palette (0-4); 10: more of the palette
    (4-5), time (6-7), music (0-3); 11: Layer 3 and colours 8-15; 12: Layer 2.
  - The area's own tileset is not in it: a panel's comes from the map's
    per-world table, a second area's from the first area's byte 8.
- **The stream:** at most one alternate-area group first (`$C0 | screen`,
  then `$073B`/background colour, then a tileset: applied only when the
  area is entered on that screen); then three-byte entries -- byte 0 row
  (0-4) and bank (5-7), byte 1 screen and column, byte 2 the ID (high
  nibble 0: a static object 0-15; else a resizable one, type and size) --
  until `$FF` at an entry's start. Bank 7 is a screen exit (pipe and door
  destinations, `CODE_23BED4`).
- **Some objects are 4 or 5 bytes:** their handler reads on and steps the
  pointer itself, so the size depends on (tileset, object) alone, never a
  flag. Bank 2 types 6-13 in every tileset (`CODE_23AF2A`, a width), plus
  each object set's own; three read a fifth byte when their size is 0.
- **Ten object sets** (`DATA_209C0C` resizable, `DATA_209C4C` static, by
  `$070A`): 1; 2; 3/`$E`; 4/`$C`; 5/`$B`/`$D`; 6/7/8; 9; `$A`; the
  minigames; Battle Mode. A resizable object's slot is `15 * bank + type -
  1`, a static one's `16 * bank + ID`; resizable banks 1-2 and static
  `$10-$29` are shared by every level tileset.
- **Order matters:** objects draw over earlier ones, and several read what
  is already there.
- **The sprite list:** one byte nothing reads, three-byte entries (ID, then
  X and Y: screen/column and row, swapped round in a vertical level), `$FF`;
  sorted by screen, at most 48. A Toad house has none: its sprite pointer is
  the chest's contents (`CODE_208710`).
- **Names:** the disassembly names tileset 1's resizable objects only (31 of
  48), and none of the static ones; the tilesets (`DATA_209BCC`) and nearly
  every sprite (`Misc_Defines_SMB3.asm`, `Notes.txt` for the rest) are named.
  The rest of the object catalogue has to be named from what each draws.
- **Address-keyed behaviour:** `CODE_22E134` (Layer 3 water heights for 14
  areas) and `CODE_20E742` compare level addresses, which is why a pack's
  copy carries `Smb3Area::identity`.
- **What existed:** pack levels and their placement (`Installed::PlaceSmb3`,
  the `alternate` link), and no reader of a stream's length: every tool
  copied 8 KB past an area's start.

### E7: the steps

1. **The format and its round trip.** `Packs/Smb3Area`: the header, the
   group, the objects with their sizes, the sprite list; byte-identical
   encoding; the stream's real length. Checked against the loader itself.
2. **The catalogue.** Every slot of every object set named, with what its
   size and extra bytes mean and a thumbnail the real loader draws; the
   sprites and the header's fields named.
3. **The canvas from the area's own bytes**, as E5's: the area fed to the
   game's loader, every object's footprint read from the cells its handler
   writes (so the marks are exact), the sprites marked.
4. **The level editor:** pick, drag, resize, add, delete; the header; the
   second area and the screen exits; the sprite list; a Toad house's chest;
   undo; a new level from a vanilla one or a template; meters (48 sprites,
   15 screens); saved into the pack's levels and slots, F5 and "Play from
   here". A pack made before step 1 holds 8 KB past each area's `$FF`, which
   the editor trims when it opens it.
5. **The done-when:** step 1's round trip, and an edited area that renders
   the same in the editor as in the game; a new SMB3 level plays.

### E7, step 1: the format and its round trip (2026-10-08)

- **The codec (`Packs/Smb3Area.h`):** `DecodeSmb3Area` reads an area into
  its header, group, objects (`Smb3Object`: its own 3-5 bytes, bank, row,
  screen, column, ID, its slot in the set's table) and sprite entries;
  `LevelBytes`/`SpriteBytes` write them back. `Smb3ObjectSize` is the size
  table; `Smb3LevelLength` reads a stream's length off the cartridge.
- **The game's word on it:** a debug log in the loader of `[$2B]` at the top
  of `CODE_209AA5`'s loop (`Game::DebugLogObjectStream`), so every entry's
  start is the game's own. And a debug write budget for a register-level
  unit (`RegisterMachine::SetDebugWriteBudget`, `Game::
  DebugLoaderWriteBudget`), since some objects fed made-up data loop for
  good in the game's own code.
- **Checks -- `Tools/Smb3AreaCheck`:**
  - **The 211 areas** (`Smb3Probe`'s set: every world's panels and the
    second areas their headers name): all decode (11,052 objects), encode
    back byte-identically (levels and sprite lists), and the loader reads
    every entry where the codec places it, to the same `$FF`.
  - **`--sweep`:** every object of every bank, type and size in each of the
    14 level tilesets fed to the loader alone: 2,244 measured, every one the
    size the codec says. The rest give no answer -- slots past a table's
    end, null slots, and a few that loop on the sweep's data (the budget
    stops them); vanilla's own uses of those are in the 211.
  - **A/B:** tileset 1's `$2E` dropped from the table, the loader check fails
    on the four areas that use it, one byte off each (the round trip alone
    still passes: why the loader is the check).
- **Exact lengths** replace the 8 KB copies: `Smb3Probe`'s vanilla pack and
  map-games pack, and the editor's self-test.

### E7, step 2: the catalogue (2026-10-08)

- **The game draws every object for us.** `Editor::StageSmb3` enters a real
  level of a tileset once (the test start with `Game::DebugForceLevel`) and
  keeps its WRAM and BG1 graphics; `Editor::LoadSmb3Layout` runs the loader
  alone on any bytes (`Game::DebugRunLoader`, the staging `Smb3AreaCheck`
  and the editor now share) and reads the layout back; `Editor::
  RenderSmb3Cells` draws any cells of it. Step 3's canvas and step 4's
  palette pictures are built on these three.
- **`SMASEditor --smb3-sheets DIR`** measures every slot of the 14 level
  tilesets two ways:
  - **alone:** in an empty level made from the tileset's own header, at size
    2 and 5 and with a fourth byte of 3 and 6 -- what it draws (its
    footprint: the cells that differ from the empty level's), what its size
    nibble and fourth byte stretch, its picture;
  - **in its areas:** every object of the 211 areas, the area loaded with
    and without it (vertical levels on the raw layout). This catches the
    slots that loop on the empty level (the grounded screw panels) and those
    that draw nothing anywhere (they set something else), and pictures each
    slot as a level uses it (`*_ctx.bmp`).
  - It writes `catalog.json`; `Tools/Smb3Catalog/make_tables.py` turns it
    and the disassembly's `Notes.txt` (the sprite names) into
    `Source/Packs/Generated/Smb3Catalog.inc`. Every tileset of a set measures
    the same, bar one slot in tileset 8 (staged from a vertical level, where
    water `$30` draws nothing).
- **`Packs/Smb3Catalog.h`:** a tileset's object set, every slot's measured
  facts, names, the palette (every drawn slot as an object to place), the
  sprites' names and the header's fields (`Smb3HeaderFields`, bytes 6-12 bit
  by bit with what each means).
  - **Names:** tileset 1's from the disassembly; the item blocks from what a
    head gets from the tile each places (`Packs::Smb3TileReward`:
    CODE_23D567's ranges into DATA_21EBC3), so "? block: mushroom or leaf"
    is the ROM's word, not a memory; the rest from their pictures, alone and
    in their levels. A slot nobody named is called by its shape and the
    metatile it places ("Row of tile $D8"): no object is nameless, and the
    editor shows each with its picture.
- **Checks -- `Smb3AreaCheck --catalog`:** every slot the 211 areas use is in
  the catalogue (511 of 511; 10,860 objects); every name of its own is a
  slot the game draws or a vanilla area uses; every sprite they place has a
  name (146 IDs). 327 of the 511 have names of their own, the rest their
  shape. A/B: a made-up name for a slot that does not exist fails the second.
- **Left for step 4's palette:** the shape-named slots get better names as
  they are seen in the editor; the five water-set slots `$03-$07` draw no
  tiles in their levels and are named for it.

### E7, step 3: the canvas from the area's own bytes (2026-10-08)

- **`Editor::BuildSmb3AreaCanvas`:** the area's bytes in the last free bank,
  its tileset staged from those bytes (so its own graphics and palette), the
  loader run on them alone, the layout drawn.
- **The outlines are the game's own:** a debug write watch for a
  register-level unit (`RegisterMachine::SetDebugWriteWatch`) lets the loader
  log every layout and page-plane write with the stream entry it was drawing
  (`Game::DebugLogLayoutWrites`), so an object's footprint is the cells its
  handler wrote -- some of which a later object may draw over -- in one load.
- **`Editor/Smb3LevelEditor`** (view-only until step 4) replaces the SMB3
  tab's played-through-the-pack picture for a pack's SMB3 levels: the area
  from its own bytes, every object outlined and named on hover (an object
  that draws nothing, or a screen exit, tagged at its place), the sprites
  marked and named, a click picks an entry (the picked object's own cells
  shaded), the inspector has the area's header fields, the picked entry and
  every object and sprite. Right-click "Play from here" and the tests' marks
  work as in the SMB1 editor (a pack SMB3 level's marks keyed by area: the
  one its test starts in is area 0). A level saved before step 1 is trimmed
  to its streams' ends when opened (`Packs::TrimSmb3Area`).
- **Checks -- `SMASEditor --self-test --smb3-only`:**
  - 1-1 drawn from its own bytes is the game's own picture of it
    (`BuildCanvas` through 1-1's panel): 0 pixels differ.
  - The outlines, over 207 horizontal vanilla areas: of 10,399 objects, 9,606
    lose exactly their visible cells (those no later object writes) when
    taken out; the other 793 lose only cells a later object writes with them
    or without them -- an object that reads the tiles already there draws
    differently once one before it is gone; 0 otherwise.
  - A/B: every write put one object back, 10,020 are unexplained.
  - The full self-test is unchanged (39 checks).

### E7, step 4: editing SMB3 levels (2026-10-08)

- **`Editor/Smb3LevelEditor`** edits a pack's SMB3 levels:
  - a click picks an entry and a drag moves it (whole cells); Delete removes
    it; the palette -- every slot of the area's object set that draws, each
    pictured by the game's own loader when the mouse is over it, plus a
    screen exit, and every sprite but the unused and the crashing -- adds
    one where the next click is (a new object goes last: drawn over what is
    there);
  - the inspector: the picked object's size nibble and fourth/fifth bytes
    (with what each stretches, and a five-byte object's length following its
    size), an exit's destination bytes, the header's fields, the level's
    areas (add, remove) and where an area's pipes and doors lead
    (`Smb3Area::alternate`), a Toad house's chest, the meters (48 sprites,
    15 screens, objects past the last screen);
  - the sprite list stays sorted by screen, as the spawner walks it (since
    "E7: vertical areas", only the sprite added or moved is slotted in);
    undo and redo cover every change.
- **The SMB3 tab:** "Copy this level into the pack" (`Packs::Smb3VanillaLevel`:
  the panel's area and the second area its header names, each at its real
  length and answering as its original address, linked both ways), "New
  level" (1-1's floor made one piece, its goal screen whole, the end card)
  and "Plays" (the panel a pack level takes the place of).
- **A Toad house's chest** is the pack's (`Smb3Area::chest`, pack format 7):
  its "sprite pointer" is the chest's settings, laid out as they are, where
  installing an area with no sprite list used to fail. `Smb3Probe`'s vanilla
  pack keeps Toad houses' chests too, where it read a "list" at the chest.
- **Checks:**
  - `Tools/EditorScripts/smb3_edit.txt` (22): 1-1 copied (2 areas, 79
    objects, 15 sprites), a row of bricks added, moved, resized and undone
    back to the bytes it started with, a Goomba added and moved (the list
    re-sorting under it) and deleted, the second area's link set, the pack
    saved and loading back equal, F5 in normal play.
  - `SMASEditor --self-test --smb3-only`: 1-1 with ? blocks added draws the
    same in the editor as the game plays it in 1-1's slot (0 pixels differ;
    531 from the cartridge's 1-1); a copied Toad house keeps its chest; a new
    level from the template plays and is cleared (walking under the card and
    jumping into it).
  - The full self-test (42), the five other editor scripts, `PackCheck`, and
    `Smb3Probe --panel-ab 60 --vanilla-pack` (77/77) are unchanged.
- **The goal, as the cartridge has it:** the stage end's right edge is an
  invisible wall until Mario collects the end card (the user, on the
  cartridge). The port does the same: a Mario who passed under the card
  stood at X 2792, the wall, with the timer running. So the template's check
  walks under the card and jumps into it.

### E7: vertical areas (2026-10-09)

The cartridge has four vertical areas, all tileset 8 and all second areas (a
pipe leads in: 4-3's shaft is one). The format and the catalogue already read
them; the canvas, the editing and "Play from here" were horizontal-only.

- **A vertical area's grid** (`Editor::Smb3Layout`): 16 columns, its screens
  of 15 rows stacked (`DATA_21823C`: screen *s* at `$7E2000 + s * $F0`),
  rows counted down the screens. `Packs::Smb3Object::CellColumn/CellRow/PlaceAt`
  and the sprite's put an entry on it either way: a vertical object's row is
  `screen * 15 + row`, a sprite's `page * 16 + row` -- the game's Y is the
  canvas pixel (`CODE_209F86` turns it into screen and offset). The canvas is
  one screen wide (`LevelCanvas::vertical`, its screens 240 pixels tall), the
  editor stacks a texture a screen and scrolls down, and the catalogue's
  canvas scrolls down too.
- **"Play from here" on a vertical area** (`Game::StartHere`): the cartridge
  enters one only on its top or bottom screen (`CODE_2099A0`). The start
  sets `$0376`, `$13` and the player's Y to the spot's screen and his Y
  offset in it, as the bottom start does, and `CODE_23C10B` turns them into
  his Y and the sprites' camera (`$0542/$0543`). The bottom start's camera
  for Layer 1 (`$0216/$0217`) is then copied from it by the scroll's clamp
  (`CODE_23D27D`); a middle screen never reaches the clamp, so the start
  runs `CODE_23D28C` there itself (`LevelEngine`'s `placedStart_`, set only
  when `keepStartX` was taken). Without it the sprites are drawn 32 pixels
  off the background.
- **The sprite list:** `CODE_29A188` counts each screen's entries walking the
  list, so an entry after a later screen's is never spawned. 4-3's shaft has
  one (a Goomba at page 2 after one at page 3), so re-sorting the whole list
  would change the level: a sprite added or moved now goes in before the
  first entry on a later screen (`Smb3LevelEditor::PlaceSprite`) and every
  other entry keeps its place, where step 4 sorted them all.
- **Marks** on a vertical area stop at its bottom, not row 27.
- **Checks:**
  - `SMASEditor --self-test` (`--smb3-only` / `--start-only`): the shaft as
    a pack level is drawn 5 screens tall and one wide, the same from its own
    bytes as the game draws it (0 pixels differ); from a pipe top on screen 2
    he is in normal play there, standing, both cameras at `$1E0`, the screen
    the canvas's there (17,035 pixels against 0 at the level's start), and
    his death marked where he stood. A/B: without the `CODE_23D28C` call the
    Layer 1 camera is `$000` and the check fails.
  - The outlines now cover all 211 areas, the four vertical ones included: of
    10,843 objects, 10,043 lose exactly their visible cells and 800 only cells
    a later object draws, 0 otherwise. 17 more are counted apart: without
    them the area no longer loads as itself (a later object runs on past
    where a floor was, over the level's settings), so there is nothing to
    compare.
  - `Tools/EditorScripts/smb3_vertical_edit.txt` (17): 4-3 copied, its second
    area vertical and 5 screens tall, an object added on screen 2 and moved
    onto screen 3 with the game's loader drawing it at the editor's cell both
    times, undone back to the bytes it started with, a Goomba added and moved
    across screens and deleted, the level byte-identical again.

### E7, step 5: the done-when -- E7 complete (2026-10-09)

- **Step 1's round trip:** `Smb3AreaCheck` -- all 211 areas decode (11,052
  objects), encode back byte-identically (levels and sprite lists), and the
  loader reads every entry where the codec places it, to the same `$FF`.
- **An edited area renders the same in the editor as in the game:**
  `SMASEditor --self-test` -- 1-1 with ? blocks added is the game's picture
  of it in 1-1's slot (0 pixels differ; 531 from the cartridge's 1-1), and
  4-3's vertical shaft drawn from its own bytes is the game's (0 differ).
  `smb3_vertical_edit.txt` checks an object moved across a vertical area's
  screens is drawn by the game's loader at the editor's cell.
- **A new SMB3 level plays:** the template, as a pack level, loads from the
  pack, and running and jumping clears it (into the end card).
- **Unchanged:** the full self-test (42), the seven editor scripts,
  `Smb3AreaCheck --sweep` / `--catalog`, `PackCheck` and `Smb3Probe
  --panel-ab 60 --vanilla-pack` (77/77).
- **E7 is complete.** Left over from its steps:
  - A size is set in the inspector, not by dragging an edge (as E5's).
  - "Play from here" is offered in the area a level starts in only.
  - 17 objects of the cartridge's areas are outlined by the loader's write
    log but not cross-checked: taking any of them out stops its area
    loading as itself, so the removal comparison has nothing to compare.

### E6: what the research found (2026-10-09)

**Every background graphic is raw, and DMAed from ROM through the bus.**
Neither game compresses character graphics: SMB1's are planar 4bpp (BG1/BG2)
and 2bpp (BG3), and SMB3's are planar 4bpp. SMB3's LZ decompressor unpacks
only tilemaps. Both games' DMA reads through `Bus::Read8`, which sees the
ROM-patch view. Map16 tables and palette tables are read from the bus too. So
a same-size patch over the ROM reskins tiles, recolours rows and rearranges
metatiles with **no hook in either game**.

- **SMB1 (1-1, area `$08`):**
  - BG1 and BG2 share a character base at word `$1000` (tile *n* is at
    `$1000 + 16n`). BG3 is 2bpp at `$5000`.
  - The tileset is chosen per area by its Layer 2 stream's command 4, and
    the upload tables are `SMB1_TilesetUploadTables` at `$05E762`.
  - 1-1's tiles come from these blobs:

    | Tiles | Blob | Notes |
    |---|---|---|
    | `$000-$0BF`, `$0F0-$0FF` | `$068000` GlobalTiles | bricks, ? blocks, coins, pipes, stairs |
    | `$0C0-$0EF` | `$06C000` | animated: 8 frames of `$800`, re-sent every 8 frames |
    | `$100-$1FF` | `$06A000` / `$06B000` | BG2 hills and the title logo, `$1C0-$1F6` |
    | `$200-$27F` | `$09C000` FG_Grassland | the ground (`$208/$209/$218/$219`) and the castle |
  - Grassland is the companion set of almost every overworld area, and SMBLL
    uses the same bytes.
  - Palettes: 1-1's rows are built from `$0497CD` (16 slot bytes per area)
    through `$04AE3F` into the colour pool at `$04AEC3`. Rows 0-5 and 7 are
    shared with other areas; row 6 (`$31`) is 1-1's alone. A level can be
    recoloured alone by repointing its slot bytes to new pool rows rather
    than editing shared ones.
  - SMB1's palette cycles (coins, ? blocks) are `constexpr` tables in the
    port, not ROM. They keep writing CGRAM `$05-$07`, `$13-$1B`, so art
    there flashes.
  - Map16: `SMB1_Map16Tables` at `$039438`, 8 bytes a metatile (TL, BL, TR,
    BR tilemap words).
- **SMB3 (Plains):**
  - The graphics files are picked by the header's **graphics setting**
    (`$1EBF`), not the tileset. 1-1 and 1-3 are setting `$01`; 1-2 is
    tileset 3 and setting `$13`.
  - BG1 and BG2 share a character base at word `$2000`.
  - 1-1's slots:

    | Tiles | Blob | Notes |
    |---|---|---|
    | `$000-$07F` | `$30C000` FG_ConstructedPlains | settings `$01 $1C $1F $20 $21 $29` |
    | `$080-$0FF` | `$368000-$36BFFF` | animated: four `$1000` sets streamed `$200` a frame, plus the ? block and coin `$80`-byte DMAs every VBlank; the P-switch set is `$33F000` |
    | `$100-$13F` | `$3A9800` FG_GrassPlain2 | |
    | `$140-$1FF` | | BG2 |
    | `$200-$23F` | `$3AA800` EndOfLevelDecor | |
    | `$240-$27F` | `$32B800` StandardTiles | every level |
  - The status bar is on BG1, from `$35B000`, which only the title uploads.
  - Palettes are all in bank `$3C`:
    - row 0 is `$3CA100`;
    - BG2's rows 1-2 come from `DATA_29C9EB`;
    - rows 3-5 come from `DATA_29C799[tileset]` (`$3C9000`, shared with
      tileset `$0B`);
    - rows 6-7 are `$3C9060`, picked by header byte 7.
  - Map16 for tileset 1 is at `$248000` (`$918` bytes), in the same format
    as SMB1's.
- **A patched file reskins everything that loads it.** In SMB3 that means
  the other graphics settings sharing the file, some sprite slots (several
  settings DMA the first `$800` bytes of an FG file into OBJ VRAM) and the
  ending's roll call. In SMB1 it means every area with the same companion
  set, the level preview and the title screen.
- **The bus has one patch slot.** `SetRomPatches` replaces the whole set.
  SMB3's pack maps set and clear it, and so does SMB3's `Game` destructor.
  `MapROMRegion` (the pack layout, `ClearExpansion`, the editor canvas's
  scratch writes) drops it too. Guest machines copy the unpatched ROM, and
  machine snapshots do not hold the patch view.
- **Where pack hooks may apply:** only where `packPlays` holds (Custom mode
  outside demos, or a test) and in the editor's play path, never at
  `Install`, which runs in every mode (the randomizer rule).
- **SMW ExGFX:**
  - Lunar Magic's `ExGFX*.bin` files are 4bpp, usually `$1000` bytes (128
    tiles), stored either raw or LC_LZ2.
  - Palettes come as `.pal` (256 x RGB, 768 bytes) or `.mw3` (256 SNES
    colours + the back colour, 514 bytes).
  - SMW's layouts line up with no SMAS tileset, as §12 says, hence the
    remapper.

### E6: the steps

1. **Patch layers on the bus.**
   - `Soup::Bus` keeps named patch layers (the map overlay and the pack's
     graphics), merged into one view.
   - `MapROMRegion` re-applies the layers instead of dropping them.
   - SMB3's map code sets only its own layer.
   - Checks: with no layers, `RomPatched()` is false and every gate is
     unchanged. `Smb3Probe --map-ab` and `--map-e3` are identical.
2. **The format and the runtime, per level** (the user's choice: a reskin
   reaches only the levels it names).
   - `Packs/Graphics.h`: a per-game registry of what a pack may patch. It
     covers the graphics files, palette tables and Map16 tables, each named
     and sized from the manifest, and never code.
   - A `'GFX '` chunk holds a reskin: its game, the levels it applies to
     (pack levels by name, cartridge levels by spec, or all of the game's),
     and runs of `{address, bytes}`. Only the tiles, colours and Map16 words
     that change are stored, so a pack carries no Nintendo bytes. Pack
     format 8.
   - **No table is repointed.** A reskin is a patch layer that is on only
     while one of its levels is loaded. Each game switches it at the point
     where an area's data is chosen, before its graphics are uploaded:
     - SMB1/SMBLL: the area's object-stream address (`$FA-$FC`);
     - SMB3: the level pointer (`$1EBB`) in `LoadLevelScreen`, before the
       loader runs.
     - A pack level's areas are found where `Installed` laid them.
   - So the shared files, the shared palette rows and the shared Map16 table
     change for that level alone, animated tiles included (they stream from
     the same view). On the map, on another level or in another game the
     layer is off. A game re-asserts its layer when a detour hands back to
     it.
   - Only in Custom mode and tests (editor and port).
   - Checks:
     - a generated reskin of SMB1 1-1 reaches VRAM there and not in 1-2;
     - an SMB3 1-1 reskin reaches VRAM there and not in 1-3, which shares
       the setting;
     - Normal, Randomizer and Archipelago modes see nothing;
     - `wram_gate.py`, `--panel-ab` and `--map-ab` are unchanged without the
       pack.
3. **Importing ExGFX.**
   - Raw and LC_LZ2 `.bin` (a standalone decompressor, checked against
     SMB3's on the cartridge's own compressed tilemaps).
   - `.pal` and `.mw3` palettes.
   - The tiles shown as a sheet, under any palette row.
4. **The remap view** (the editor's graphics tab):
   - The target game and tileset's tiles, labelled by use from Map16 and
     the catalogues (ground, pipe, ? block...), and which levels load each
     file.
   - Drag ExGFX tiles (or 2x2 blocks) onto them. Set a row's colours from
     the ExGFX palette.
   - Map16 edits for metatiles the new art lays out differently.
   - The level canvas as the live preview, since it is the game's own
     VRAM.
   - Animated slots take a tile into every frame, or each frame on its own.
5. **The done-when:** an ExGFX ground set reskins SMB1 1-1 and SMB3's grass
   levels (the levels it names), and nothing changes without the pack. It is checked with a
   generated ExGFX file (the repo ships none of SMW's) and, when the user
   has one, a real SMW Central set.

### E6, step 1: patch layers on the bus (2026-10-09)

- **`Soup::RomLayer`:** `Map` (a pack's SMB3 map) and `Graphics` (a pack's
  reskin, step 2). Each is set and cleared whole by its owner
  (`Bus::SetRomPatchLayer` / `ClearRomPatchLayer`) and laid over the image
  in that order. `SetRomPatches` / `ClearRomPatches` remain the map layer's,
  so SMB3's map code and the probes are unchanged; `RomPatched()` is "any
  layer".
- **Mapping a region keeps the layers.** It used to drop the patched view
  ("whoever patched patches again"); now the new bytes go into the view too,
  with the layers laid back over them (`Bus::LayPatches`).
- **Checks:** unchanged -- `Smb3Probe --map-ab 60` and `--panel-ab 60
  --vanilla-pack` (77/77 identical), the twelve map probes (`--map-e3`
  through `--map-styles`), the editor self-test and `PackCheck`.

### E6, step 2: the format and the runtime, per level (2026-10-09)

- **`Packs/Graphics.h`**, what a reskin may patch, from the manifest by name:
  - SMB1 and The Lost Levels: each game's background, foreground, animated
    and Layer 3 blobs (not the player's, the sprites' or the ending's; the
    shared ones are either's), its palette pool and back-area colours, and
    its Map16 table;
  - SMB3: its graphics banks, `SMB3_Palettes`, and the Map16 tables of
    tilesets 1-14, each up to the label after it (code follows).
- **Pack format 8:**
  - `Reskin` (`'GFX '`: a name, a game and `{address, bytes}` runs);
  - `SmbArea::reskin` / `Smb3Area::reskin` name a pack area's;
  - `Pack::areaReskins` (`'ARSK'`) the cartridge's areas', keyed as
    `areaMusic` is.
  - `Load` refuses a run outside its game's regions, a name used twice, and
    an area naming a reskin the pack does not have for its game.
  - `pack.json` lists them.
- **The runtime:** `Installed::SmbReskin` / `Smb3Reskin` find an area's
  reskin as its music is found. They answer with a shared pointer that the
  game keeps while the area is loaded; its address tags the bus's graphics
  layer (`Bus::RomLayerTag`). `Games::ApplyAreaReskin` sets or clears the
  layer:
  - SMB1/SMBLL: in `ApplyLevelSource` (`LoadLevelHeader`), before anything
    of the area is uploaded;
  - SMB3: in `LoadLevelScreen_CODE_208753`, before the loader; and off in
    `MapLoad_CODE_2080E5`;
  - every module also re-asserts its own at the top of each frame, so a
    detour's guest game cannot leave its reskin on the host's levels, and
    drops it when it is destroyed.
  - With no pack the call is a comparison that does nothing.
- **Where it applies:** `UI::ApplyGameOptions`, inside the existing
  `packPlays` blocks (Custom mode and tests) beside `areaMusic`, so Normal,
  Randomizer and Archipelago modes never see a reskin. The editor gives it
  in `SetPackOptions`, and a cartridge level played in the editor gets the
  pack's reskins as it gets its music.
- **Checks:**
  - `SMASEditor --self-test`: a generated reskin of SMB1 1-1's ground tiles
    and a colour is in VRAM and CGRAM in 1-1, while 4-1, which loads the
    same file into the same tiles, has the cartridge's. A tile of SMB3 1-1
    is reskinned and 1-3 (the same graphics setting) is not. Nothing is
    left on the ROM after. A/B: with the layer kept off, 1-1 shows 0 of 4
    reskinned tiles and the check fails.
  - `PackCheck`: the sample pack's reskins round-trip, and six spoiled
    packs are refused. Its truncation check now cuts inside the last
    chunk: 100 bytes landed exactly on a chunk boundary once the reskin
    chunks were added.
  - The faithful path is unchanged: `wram_gate.py --probe` 154/154
    IDENTICAL, `Smb3Probe --map-ab` and `--panel-ab` 77/77, `--map-e3`,
    `--map-games`, the editor self-test, the seven editor scripts and
    `PackCheck`.

### E6, step 3: importing ExGFX (2026-10-09)

- **`Packs/ExGfx.h`:**
  - `DecompressLz2`: a standalone LC_LZ2 decoder, refusing a stream that
    is cut short, reaches back past its start or grows past 64 KB.
  - `ReadExGfx` / `LoadExGfx`: raw or LC_LZ2, 4bpp or 2bpp (a Layer 3
    file). LZ2 is taken when the whole file is one stream ending at its
    `$FF` and decompresses to whole tiles.
  - `ReadExPalette` / `LoadExPalette`: `.mw3` (514 bytes, with the
    back-area colour), raw `.pal` (768 bytes of RGB) and JASC text.
  - `DecodeTile` / `EncodeTile` (planar 4bpp/2bpp to 64 indexes and back)
    and `Rgba` / `SnesColour`, which the remap view's sheet is drawn with
    (step 4).
- **Checks:**
  - `PackCheck --exgfx` (12):
    - each LZ2 command, the long form included;
    - a cut stream and a copy from the future refused;
    - raw, LZ2 and 2bpp files, and a file of neither refused;
    - the three palette formats;
    - BGR555 to RGBA;
    - tiles decoded and encoded back.
  - `SMASEditor --self-test`: the decoder reads SMB3's eight compressed
    tilemaps (`SMB3_CompressedTilemaps`, each after `$FF` padding)
    identically to the game's own decompressor (`Game::DebugDecompress`),
    71,680 bytes.

### E6, step 4: the remap view (2026-10-09)

- **4a, where the bytes come from** (`Editor::GfxSources`,
  `CaptureGfxSources`):
  - The level is entered and played on for 80 frames while a new libSoup
    debug hook, `Soup::DMA::SetDebugByteHook`, sees every byte DMAed to the
    VRAM port. `PPU::DebugVramWriteAddress` says where each one lands.
  - Until normal play each VRAM byte keeps only its latest ROM source (the
    title's graphics come and go). From then on every source is kept: an
    animated tile's frames. A byte from WRAM or a fill has none.
  - Palettes: each game records each palette-mirror byte's ROM source as
    its palette load copies it (`DebugPaletteSources`: SMB1/SMBLL in the
    pool loop, SMB3 in `BlockMove`, which every palette arm uses).
  - Map16: `Map16EntryAddress`, per game as its column builder finds an
    entry.
- **4b, the draft** (`Packs::ReskinDraft`): a map of changed bytes over the
  cartridge's (`Bus::RomImageByte`, the image under any layer). A byte set
  back to the cartridge's is dropped. Writes outside the regions are
  refused. It saves as runs that never cross a region and loads back.
- **4c, the view** (`Editor/ReskinEditor`, the "ExGFX" button under a
  cartridge level's Music pane):
  - the level's BG1/BG2 tiles as its load put them (tiles not from the ROM
    greyed, a tooltip naming each one's blob and frames, a frame slider);
  - the ExGFX sheet (raw or LZ2, 4bpp or 2bpp, under any palette row);
  - click and shift-click a block, click a level tile to put it there (into
    every frame of an animated tile, or one), right-click to put the
    cartridge's back;
  - the level's rows 0-7 (each ROM colour editable), copy a row from the
    ExGFX palette;
  - a metatile's four Map16 words;
  - the areas to give it to, ticked; "Use this reskin here" shares one of
    the pack's;
  - Undo and Redo, Save to the pack.
  - Preview: the catalogue canvas is the game loading the level with the
    draft as its reskin, and a cartridge level's canvas otherwise shows the
    pack's own reskin.
- `SMASEditor --make-exgfx DIR` writes a generated stand-in for a ground
  set (`ground.bin`, `ground_lz2.bin`, `ground.mw3`): the repo ships none
  of SMW's.
- **Checks:**
  - The self-test, for SMB1, The Lost Levels and SMB3 1-1:
    - every traced VRAM byte holds its last source's byte (0 wrong);
    - 640 / 640 / 896 BG tiles traced;
    - the animated tiles' frames (48 x 8 / 48 x 8 / 128 x 4);
    - CGRAM from the ROM but for the cycled colours (13 / 13 / 0);
    - SMB1's ground metatile `$56` is its Grassland tiles.
  - `PackCheck --exgfx`: the draft (8 more checks).
  - `Tools/EditorScripts/reskin_edit.txt` (19), on SMB1 1-1:
    - the ground's 2x2 block and an animated tile in its 8 frames;
    - a row, a colour and a Map16 word, then an undo;
    - saved and given to 1-1's three areas;
    - the canvas reskinned, the pack loading back equal;
    - F5 playing 1-1 with VRAM's tile `$208` the ExGFX tile.
  - The script's `play` now plays a selected cartridge level (it fell
    through to the map).

### E6, step 5: the done-when -- E6 complete (2026-10-09)

- **`SMASEditor --self-test`:**
  - The generated ground set, read through its LC_LZ2 file, is made into
    two reskins in the remap view: SMB1 1-1's ground and a row, and SMB3
    1-1's first four plains tiles (FG_ConstructedPlains), which 1-3 takes up
    too.
  - Played: SMB1 1-1 is reskinned and 4-1 (the same file) is not. SMB3 1-1
    and 1-3 are reskinned, and 3-1 (found by its header: the same graphics
    setting, `$01`) is not.
  - Without the pack, SMB1 1-1 and SMB3 1-1 are the cartridge's.
- **Unchanged:**
  - `wram_gate.py --probe` 154/154 IDENTICAL;
  - `Smb3Probe --map-ab` and `--panel-ab` 77/77, `--map-e3`, `--map-games`;
  - the self-test, the eight editor scripts and `PackCheck`.
- **E6 is complete.** Left over:
  - The view shows the level's start area. Its other areas take the reskin
    when ticked, but are not shown.
  - Pack levels: the format and the runtime give each of their areas a
    reskin (`SmbArea::reskin`, `Smb3Area::reskin`), and the view's host
    captures them, but only cartridge levels have a button that opens it.
  - Tiles are labelled by their file and frames, not yet by use (ground,
    pipe...) as §7 planned.
  - Layer 3 (2bpp) and sprite tiles are not in the view; sprites are E9.
  - SMB1's and The Lost Levels' palette cycles are the port's `constexpr`
    tables, so art in those colours still flashes.
  - An ExGFX palette is copied a row at a time; there is no colour
    matching.

### E8: what the research found (2026-10-09)

**The format** (checked against all 115 sublevels: every stream ends on its
`$FF` at the next block's start, every sprite list parses into whole page
records):

- **Organisation:**
  - 20 levels (`$00-$13`); world = level / 3, except levels `$12-$13`,
    which are world 7.
  - Each level has up to 10 sublevels; `DATA_11CF30` holds each level's
    highest, 115 sublevels in all.
  - Every per-area table is indexed by `level * 10 + sublevel`.
  - The header pointers are `DATA_11D0AD` / `DATA_11D17F` (210 entries),
    bank `$11` always (`RegisterMachine::LdaInd`).
  - All of a level's sublevels are decoded at entry, each into its own
    `$0B00` buffer at `$7E2000`.
- **A block:**
  - A block is a 4-byte header, a stream and `$FF`, at most 256 bytes (an
    8-bit index). The vanilla maximum is 218.
  - The header holds: horizontal (byte 0 bit 7), the background and sprite
    palettes, the starting ground set, screens - 1 (at most 9), two tile
    variants and the ground type. Unread bits must be preserved.
  - Music, graphics sets, the gradient, the terrain kind (`DATA_15A400`:
    normal, cave templates, or a vase interior), the Layer 2 background,
    the Layer 2/3 Map16 sets and boss rooms are side tables by area.
- **The stream:**
  - Position bytes `RC` (row advance R, column C), each followed by an
    object byte `TL`. T = 0 is single objects, 1 special objects, 2 one-tile
    items, 3-F sized objects of length L.
  - Commands: `$F0/$F1` (new ground set), `$F2/$F3` (pages), `$F4`
    (back to page 0), `$F5 LL AA` (the page's exit), `$F6` (ground type).
  - **A door is 4 bytes in worlds 1-5** (its destination inline) and 2
    bytes in worlds 6-7, so an entry's size depends on the world.
  - Three readers walk the same syntax, the terrain pass among them, which
    reads a door's destination level byte as a row advance (so it must stay
    below `$10`).
- **Enemies:**
  - Per sublevel, through per-level pointer tables at `$11F4BB-$11F4FA`.
  - Pages of records: a count byte N (counting itself), then (N - 1) / 2
    `ID, XY` pairs; no terminator. The record count must be kept.
  - Always 256 bytes copied to `$1B00`.
  - A vertical area's enemy pages are 256 pixels; its object pages are 15
    rows.
- **Links:**
  - One exit per screen, `$051F + 2 * screen`: `[level, sublevel << 4 |
    page]`, written by doors' inline bytes and `$F5`, and read by doors,
    warp vases and vines.
  - A generic vase plays the level's sublevel 4, which must hold no `$FF`
    inside. Subspace mirrors the screen and has no data.
  - The level ends at the Hawkmouth or a type-4 door.
- **Aliases:** one in-use alias (2-1 sublevel 3 is sublevel 2's block), so
  the cartridge has 114 distinct blocks and 114 distinct lists.

**Where a level becomes an address:**

- **Four writers of `$D9/$DA`:**
  - `CODE_12F4F1` (every sublevel at the preview);
  - `CODE_12FAD5` (the current one at load);
  - the palette's `CODE_12F5D2`;
  - the generic vase's `CODE_14E425`.
  - Bank `$11` is hard-coded in `LdaInd` and two `LevelGraphics.cpp` reads.
- **The enemy list:** `SMB2U_BufferSpriteListData`, bank `$11`.
- **Layer 2's stream:** `$139E00...`, its bank one byte, `$139E15`.
- **About ten side tables by area, and more by world** (graphics,
  palettes, ground tiles, object variants, quicksand, door format).
- **Hard-coded level and sublevel checks:** about 90 in code (55 in
  `LevelLoad.cpp` alone), plus the level-data hacks (`HandleLevelDataHacks`:
  152 single tiles, fixed columns, per-level lists) and the whole-level
  passes in `CODE_12F4F1`. Level IDs `$09` (4-1) and `$10` (6-2) are the
  only ones no code checks.
- **The flow:** the randomizer's `RandoEnterSlot` / `RandoLeaveToSlot`
  already swap content into a slot at the preview and back at a clear, a
  game over and a save. The area-music hook keys on `$0533 << 8 | $0534`.

**The editor:** no SMB2 tab, canvas or Music pane yet. But
`Game::DebugDecodeLevel` decodes alone, the layout is `$7E2000` (16 x 15
metatiles a screen, a flag layer at `+$7000`), each metatile is four
tilemap words through `DATA_11AD64/68` (bank `$11`, flagged cells through
`DATA_15A4C8`), and `decode_sweep.py` checks the port's decoder against the
cartridge's on all 115 cases. SMB2U's `RegisterMachine` has no write watch,
and `ForeignStart` names no sublevel.

### E8: the steps

1. **The format and its round trip.** `Packs/Smb2Area.h`:
   - A level is its sublevels: header, entries (raw bytes, the world's
     door size), the enemy page records, and each sublevel's side-table
     record (song, graphics sets, gradient, terrain kind, Layer 2 and its
     Map16 sets, Layer 3's set, boss room).
   - Checked against the ROM: all 114 blocks and lists encode back
     byte-identically, and every entry is where the decoder reads it.
2. **Repointing: a pack level plays in a host level ID.**
   - It plays as a host level ID: a copy of a cartridge level keeps its
     own (its identity, so it plays as that level: the relocation A/B); a
     new level plays as `$09`, which no code checks, with the cartridge's
     per-level hack lists emptied for it.
   - While it plays, a new ROM patch layer lays its rows of the area tables
     (header and enemy pointers, the side tables) over the host's.
   - Its data's bank is the one hook the tables cannot carry: `LdaInd`, the
     two graphics reads, the enemy copy and Layer 2's bank byte.
   - The slot's flow is the randomizer's: enter at the preview, the next
     slot at a clear, restore at a game over and a save.
   - A link names "this level" by the host's ID, written at install.
   - **The relocation A/B:** every vanilla level as a pack copy in its own
     slot decodes and plays with WRAM identical (`decode_sweep`'s 115
     cases).
3. **The canvas from a level's own bytes:**
   - the game's decoder run over them, the layout read through
     `DATA_11AD64`'s tables with the level's own graphics and palette;
   - object outlines from a write watch added to SMB2U's `RegisterMachine`.
4. **The editor:** an SMB2 tab with the catalogue, play, the Music pane and
   "Copy into the pack", and the SMB2 level editor:
   - objects, enemies and the header;
   - the sublevels and their links (each screen's exit);
   - the side-table fields;
   - a template, undo, the meters (256 bytes, 10 screens, 10 sublevels).
5. **Campaign hooks** (§9): extra levels after a world's last, or extra
   worlds after 7-2, in the E5 manner.
6. **The done-when:** the relocation A/B and the round trip over all 115
   cases; a new SMB2 level plays.

### E8, step 1: the format and its round trip (2026-10-09)

- **`Packs/Smb2Area.h`** reads a sublevel as the decoder does:
  - the 4-byte header;
  - entries in stream order, each with its own bytes (position and object,
    four bytes for a door that carries its destination in worlds 1-5, or a
    `$Fx` command);
  - the `$FF`;
  - the enemy list's page records.
  - It writes them back. `Smb2EntrySize` is the size rule.
  - `ReadSmb2VanillaArea` takes a sublevel off the cartridge at its real
    lengths: the level data to its `$FF`, the enemy list to the next
    list's start (every level's ten pointers, used or not, mark them).
- **`Game::DebugLogObjectStream`** (SMB2U): every entry the object pass
  (`CODE_12F610`) starts, as the stream's pointer and its first byte's
  offset.
- **`Tools/Smb2AreaCheck`:**
  - All 115 sublevels decode (4,010 entries, the largest 218 bytes) and
    encode back byte-identically, level data and enemy lists.
  - With the game decoding every level, the decoder starts every entry
    where the codec does, to the same `$FF`, on all 114 distinct streams.
  - A/B: with every door taken as two bytes, the round trip still passes
    (the bytes are kept as they were), but 60 streams disagree with the
    decoder. The log is what checks the size rule.

### E8, step 2: repointing -- SMB2 pack levels play (2026-10-09)

- **The format** (pack format 9). An SMB2 `Level` holds:
  - its sublevels (`Smb2Sublevel`: level data, enemy records, and the tail
    of the 256-byte window the game copies);
  - its ten rows of the area tables (`Smb2Row`: song, graphics sets,
    gradient, terrain kind, Layer 2 / Layer 3 sets, Layer 2 header);
  - the world it counts as;
  - its identity: the cartridge level it copies, or -1.
  - `Packs::Smb2VanillaLevel` copies a cartridge level.
  - An SMB2 slot is a level ID (`SlotName`: "4-2").
- **The runtime** (`Installed::PlaceSmb2`, `Smb2Source`):
  - A level's sublevels and their 256-byte enemy windows go in one
    reservation, so one bank.
  - Its rows are laid over its host's as ROM patches: the header and enemy
    pointers, the highest sublevel, every side table, Layer 2's header.
  - The host is the identity, or 6-2 (`$10`) for a new level. A new level
    also gets 6-2's one data hack, its `$15B3F8` tile list, pointed at the
    empty one.
- **The game** (`SMB2U/PackLevels.cpp`, `Options::levelSource`):
  - At the preview the slot becomes the host. The tables go on as
    `Soup::RomLayer::Level` (a new bus layer), re-asserted every frame, and
    the data is read in its bank: `RegisterMachine::dataBank` for
    `LdaInd`, plus the two `LevelGraphics.cpp` reads and the enemy copy.
    `Game::LevelDataBank`; a pointer below `$8000`, a vase's `$1A00`, is
    low WRAM either way; `$02` keeps the cartridge's `$11`.
  - A clear, a death, a game over or a warp jar puts the slot back, and a
    cleared pack level goes on to the slot's next level, as the
    randomizer's shuffle does.
  - A start's pack level (`ForeignStart::packLevel`) plays whatever the
    slot is.
- **Checks** (`Tools/Smb2AreaCheck`):
  - **The relocation A/B:** each cartridge level as a pack copy in the free
    banks against the cartridge's, every sublevel streamed in
    (`DebugStreamLevel`) and its enemy list buffered: 115 of 115 identical
    in WRAM and VRAM.
    - The only bytes set aside are the two stream pointers (`$00/$01`,
      `$D9/$DA`) and their copies, which the loader DMAs from WRAM page 0
      into VRAM. Each is accepted only as a pair: a cartridge pointer of
      that level on one side, the copy's of the same sublevel on the other.
    - Seven enemy windows (7-2's last lists) run past bank `$11`'s end, and
      the game's read wraps into low WRAM there. Those windows are compared
      to the bank's end.
    - A/B: with the bank hook off, the decoder hits garbage and stops.
  - A copy of 1-1 and the same bytes as a new level, started by content ID,
    reach normal play as `$00` and `$10`.
  - In a game launched from game select: 1-1's slot plays the pack's new
    level as `$10`, and its clear goes on to 1-2, the cartridge's, with the
    layer gone.
  - "Normal play" is the level loop's frame hook having run
    (`PlayerInNormalPlay`'s third argument). The player's state alone reads
    normal while a level still loads, which is how a first version of these
    checks passed vacuously.
- **Unchanged:**
  - `decode_sweep.py` against the cartridge's own decoder: 115/115, and
    `--stream` 115/115;
  - `wram_gate.py` 154/154;
  - `Smb3Probe --map-ab` and `--panel-ab` 77/77;
  - `RandomizerCheck`, the editor self-test and scripts, and `PackCheck`
    (whose sample pack now has an SMB2 level and slot).

### E8, step 3: the canvas from a level's own bytes (2026-10-09)

- **The layout** (`Editor::ReadSmb2Layout`). The decoder leaves each
  sublevel in its own buffer. Screen s of sublevel n is at
  `DATA_11AAF0/11AAFB/11AB06[s]`, plus `DATA_11AB11[n]` in the high byte:
  15 rows of 16 metatiles (`row << 4 | column`), with a flag plane `$7000`
  on. A horizontal sublevel's screens lie side by side, a vertical one's
  stacked (`LevelCanvas::vertical`, 240 pixels a screen).
- **The drawing** (`Smb2CellWords`, `RenderSmb2Layout`), as the column and
  row builders (`CODE_14F24C`, `CODE_14EC4C`) pick a cell's four words:
  - an unflagged tile from `DATA_11AD64`/`DATA_11AD68`'s table for its top
    two bits, in bank `$11`;
  - a flagged one from `DATA_15A4C8`'s, in bank `$15`;
  - the words in the order top-left, top-right, bottom-left, bottom-right
    (not SMB1's or SMB3's order);
  - world 4's flagged cells recoloured (horizontal levels only), and the
    pyramid's flagged cells given their own tiles (`$0773`).
  - A vase's flips are not drawn: the editor never shows the inside of a
    vase.
- **A pack level's sublevel** (`Editor::BuildSmb2AreaCanvas`):
  1. 1-1's test start, played to normal play.
  2. The level installed alone, as a pack's.
  3. Its host, world and sublevel written.
  4. `DebugUsePackLevel`, then `DebugStreamLevel`: the decoder, the
     graphics, the Layer 2 header and the hacks, all from its own bytes.
  5. One VBlank, for the palette.
- **The outlines.** SMB2U's `RegisterMachine` has a write watch now
  (`SetDebugWriteWatch`, null in play). While the object pass
  (`CODE_12F610`) runs, `Game::DebugLogLayoutWrites` records each write
  against the entry being drawn. An entry's footprint is the cells it wrote
  in its sublevel's last pass: the decoder passes over every sublevel
  first, so earlier passes are not counted.
- **Checks** (`SMASEditor --self-test`; `--smb2-only` runs these alone):
  - 1-1 (vertical) and 1-2 (horizontal), read from the layout once in normal
    play, are what the screen shows at the camera (`$04BF/$04C1`,
    `$CA/$CB`; the screen's top row is a pixel below it), at that exact
    offset:
    - 1-1: 1,560 of its 1,560 drawn pixels there;
    - 1-2: 26,954 of 27,192 (the rest are under sprites).
  - 1-1 copied into a pack and drawn from its own bytes has the game's
    layout, with 0 pixels different. All 9 of its objects have a footprint.
    The three `$10` objects have none, and that is right: small clouds
    draw only in 3-1's sky cliff (`CODE_12EACF`).

### E8, step 4: the editor (2026-10-09)

- **Positions** (`Smb2AreaData::Locate` / `Reposition` / `InsertionIndex`).
  A stream's positions are relative: an object's row advance moves a cursor
  on (15 rows a page, wrapping), and `$F2` / `$F3` move it to the start of
  the next page or the one after. The terrain pass counts pages the same
  way. So every entry gets an absolute place (`Smb2Entry::at`), and an edit
  writes every position byte and page skip again from those places:
  - an object's advance is at most 14 (15 would make the position byte
    `$Fx`, a command);
  - a moved object leaves the stream and goes back in before the first
    entry past its row (the object pass draws in stream order);
  - a command is read at the start of its page.
  - **Checked** (`Smb2AreaCheck`): every cartridge sublevel re-encoded plays
    as the cartridge's, 115/115 identical in WRAM and VRAM, with 12 streams'
    bytes changed by it. The control, 1-1 with its first object a row lower,
    differs in all 6 of its cases (the game decodes every sublevel).
- **New levels play as 4-1 (`$09`) in worlds 1-5** (`Smb2NewLevelHost`), 6-2
  (`$10`) after. In worlds 1-5 a door carries its destination inline, and the
  terrain pass reads those two bytes as an entry, so a level byte of `$10`
  or more would move the ground after a door a row on. A door linking "this
  level" in a new level names the host, which must stay below `$10`. 4-1 is
  the other ID no code tests (the research above); its fix list is emptied
  as 6-2's was.
- **The catalogue** (`Smb2ObjectName`, `Smb2SpriteName`,
  `Smb2CommandName`): the object handlers' names from `LevelLoad.cpp`, the
  one-tile items from `DATA_11B69F`'s notes, the sprites from `Notes.txt`.
  The palette lists names; it has no pictures yet.
- **`Editor/Smb2LevelEditor`:**
  - the canvas of the chosen sublevel (`BuildSmb2AreaCanvas`), with objects
    outlined by their footprints, commands tagged on their pages, and
    enemies marked;
  - pick, drag, add (objects, `$F5` / `$F0` / `$F1` / `$F6` commands,
    enemies) and delete;
  - a sized object's length, a ground command's column and set;
  - a door's or exit's destination: "this level" (the host), any cartridge
    level, sublevel and page. It warns when a door names a level past 6-1;
  - the header's fields, the sublevel's row of the area tables, its music;
  - sublevels added (the shown one's header, its row) and removed (links
    into the level renumbered);
  - undo / redo; meters for the level data's and enemies' 256 bytes, 10
    screens and 10 sublevels.
- **The SMB2 tab** (`kGames` now has all four games): the catalogue with
  Play, the canvas, the Music pane (a level's sublevels, keyed
  `level << 8 | sublevel`), "Copy this level into the pack", "New level"
  (1-1 as a level of its own), the pack's SMB2 levels, and "Plays" (a level
  ID, whose place it takes). SMB2 has no "play from here": `ForeignStart`
  names no sublevel or screen.
- **A pack level's sublevel music** plays: `Smb2PackLevel::music`, filled by
  `Installed::Smb2Source`, which `PackAreaMusic` asks in place of the host's
  areas.
- **Fixes on the way:** the editor's `PlayPackLevel` took an SMB2 level for
  SMB1's (so a test never saw normal play), and SMB2's level loop now feeds
  the editor's `levelFrameRan`.
- **Checks:**
  - `Tools/EditorScripts/smb2_edit.txt` (27 checks): copy 1-2, add and move
    a mushroom block across pages (the game draws it at the editor's cell
    each time), undo to the copy byte for byte, a sized ground run, an enemy
    moved and deleted, a page exit into sublevel 1, a sublevel added and
    removed, save, and F5 into normal play.
  - The self-test runs its per-game checks on SMB2 too: the character
    toggle, every level starting where it says (`$0533`), and 1-1's and all
    20 levels' canvases. The invincibility walk and "play from here" skip
    SMB2.

### E8, step 5: campaigns (2026-10-09)

- **The format** (pack format 10): `Pack::campaigns` takes an SMB2 one.
  `CampaignWorlds` / `CampaignWorldLevels` give each game's own worlds and
  their levels (SMB2: 7, three each, world 7 two), for Load's checks,
  `CartridgeCampaign` and the editor. An SMB2 world's label, "counts as" and
  hard mode are kept but not used: SMB2 shows a world's place, and a pack
  level brings its own world (`Level::smb2World`).
- **The runtime** (`SMB2U/Campaign.cpp`, `Options::campaign`, set wherever
  the pack's levels play): SMB1's scheme on SMB2's flow.
  - The file has a place in the campaign: a world, a level, and whether
    the campaign's worlds are reached (an Add campaign starts in the
    cartridge's own).
  - Beside it the counters hold a **shown slot**, a cartridge level the
    game's own logic and the file see: the place's world (capped at 7; an
    Add campaign's, 7-1) and its level. The shown level is the world's last
    only for the campaign world's last level, so the Hawkmouth (`$0629`)
    and the clear's "next world?" test act on what the campaign means.
  - **In:** at the preview, before the pack's slot. A pack level plays
    through the pack's source by its content ID (`QueryPackLevel`), as its
    host. A cartridge level is written in as itself, and
    `kCartridgeLevelOnly` keeps any slot from replacing it.
  - **A clear** (`CampaignCleared`, at the top of `LevelCleared`): the next
    level, or the next world (the cartridge's world clear), or the ending
    after the campaign's last level (by putting 7-2 in the counter). An
    Add campaign is entered at the cartridge's 7-2, in place of the ending.
  - **A game over:** the continue replays the place's world.
  - **A warp jar:** the world the cartridge works out is the campaign's
    Nth.
  - **Shown:** the preview's world number and squares, and the pause
    screen's, are the place's. At most 9; at most four squares, the
    stripe's room.
  - **Saved:** the place in a new Enhanced Save section, `kSmb2Section`
    (`$30`, cleared with the file), whatever the option, as SMB1's. The
    file's own bytes get the shown slot, back as well as on. A new game
    from the file's own world resumes the place; another world picked in
    game select starts that world of the campaign.
- **The editor:** the SMB2 tab's "Campaign" button; `CampaignEditor` uses
  each game's own counts ("Add after 7-2"; no label, counts-as or hard mode
  for SMB2), and "Play the campaign from here" launches SMB2 as game select
  would.
- **Checks:**
  - `Smb2AreaCheck` (`--campaign` skips the relocation A/B). A Replace
    campaign, world 1 the pack's A then the cartridge's 2-1, world 2 the
    pack's B, played from game select with staged clears:
    - A plays as `$09` with its tables laid over, and the preview shows
      world 1;
    - 2-1 plays as itself with nothing laid over;
    - `SaveGame` records the place;
    - B follows as world 2;
    - a game over's continue replays it;
    - the last clear starts the ending;
    - a new game from the file's world resumes at 2-1;
    - the control, without the campaign, plays the cartridge's 1-1.
    - A/B: with the clear's move-on and the resume off, six of the eight
      fail.
  - `Tools/EditorScripts/smb2_campaign.txt` (16 checks): a campaign built in
    the editor (Add shows world 8), saved, and played from world 1 into
    the cartridge's 2-1.
  - PackCheck: the sample pack carries an SMB2 campaign through the round
    trip, and one naming 7-3 is refused.

### E8, step 6: the done-when -- E8 complete (2026-10-09)

- **The relocation A/B:** every cartridge level as a pack copy plays its
  sublevels as the cartridge's, 115 of 115 identical in WRAM and VRAM; and
  again with every position re-encoded (step 4).
- **The round trip:** all 115 sublevel cases decode and encode back
  byte-identically, every entry where the game's decoder starts it.
- **A new SMB2 level plays:** the template made as the tab's "New level"
  makes it plays as F5 plays it (as 4-1, from the pack), and its clear ends
  the test as Cleared (`SMASEditor --self-test`). In a game, a new level in
  1-1's slot plays and its clear goes on to 1-2 (`Smb2AreaCheck`).
- **Unchanged against the cartridge's own code** (SMB2's oracle gates, for
  the paths E8 touched): a level's exit with a warp, a game over with save
  and continue (SRAM included), the pause menu's save, and a whole level
  change into the next level's play -- all identical. The full
  `Smb2AreaCheck`, the editor self-test and scripts, PackCheck and
  RandomizerCheck pass.
- **A fix on the way:** the SMB3 template check set `gameTab = 2` for "the
  SMB3 tab", which SMB2's tab now is; it is the tab's own index now.
- **E8 is complete.** Left over from its steps:
  - the palette is names, not pictures the decoder draws;
  - no "play from here" in SMB2 (`ForeignStart` names no sublevel or
    screen);
  - a level's world (`smb2World`) is not editable, as it decides a door's
    size;
  - an SMB2 campaign shows at most world 9 and four level squares.

### E9: what the research found (2026-10-09)

**The VRAM budget.** A level's BG1/BG2 characters share one base (SMB1
word `$1000`, SMB3 `$2000`), so a level has at most 1,024 BG tiles and in
practice far fewer free: E6 can only *replace* tiles, and a replaced tile
changes every metatile and every level that loads it. The way past is
the one GuGFX took for sprites: tiles read from somewhere other than VRAM.

- **`Soup::PPU` already has the pieces:**
  - guest banks (`SetGuestBank`): whole 64 KB VRAM images, read with real
    VRAM's addresses, with optional OBJ colours;
  - a bank tag per OAM entry (`SetObjGuestTags`);
  - BG tints: a tint per **tilemap word**, latched as a set each frame by
    the game, read in `DecodeBGLayer` from the word the pixel came from.
  A BG guest tag is the tint's twin: the tagged word's characters (and,
  optionally, its palette row) come from a bank, at the tile number the
  word already holds. Untagged words read VRAM as ever.
- **Which words to tag is the game's business**, as for check tints: each
  frame, every visible cell whose metatile uses banked tiles. Each game
  already maps a cell to its BG1 tilemap words for the check tints:
  - SMB1 / The Lost Levels: the `$0500` Map16 ring, absolute column C at
    map tile column `(2C) & 63`, row r at tile row `4 + 2r`
    (`Guest/SmbPickups.inc`);
  - SMB3: the layout at `$7E2000`, level pixel (x, y) at map pixel
    `(x mod 512, y mod 512)` (`SMB3/Randomizer.cpp`);
  - SMB2: the sublevel's buffer and the camera against Layer 1's position
    (`SMB2U/Randomizer.cpp`).
  The game writes the metatile's Map16 words into VRAM itself (E6's
  reskin layer patches the Map16 table), so a banked metatile's words hold
  tile numbers that mean one thing in VRAM and another in its bank. Two
  metatiles can use tile `$123` with different art.
- **Bank numbers:** 1-63 are taken (the enemy shuffle 1-11, guest games
  12-54, guest players 56-59, the counted box and the AP icon 60-63).
  Packs need their own, and never run where those do, but a separate range
  keeps them apart: `kGuestBankCount` goes to 127 and packs take 64-127.
- **Sprites:** the OBJ tags exist; what tags them is per game. SMB3
  brackets each sprite slot (`LevelEngine::SetSlotHook`) and SMB2 diffs
  OAM around each slot (`RandoBeforeSlot` / `RandoAfterSlot`), both for
  the enemy shuffle. SMB1 and The Lost Levels have no slot bracket (their
  enemy shuffle keeps a class's graphics, and guest enemies are guest
  objects).

### E9: the steps

1. **BG guest tags in `Soup::PPU`** (`SetBgGuestTags`, latched as a set
   like the tints), optional BG colours in a bank, the bank count raised to
   127. With no tag, the PPU's output is bit-identical: rendered frames
   of each game hashed before and after.
2. **The format and the runtime:** a reskin's **pages** (each a bank: up to
   1,024 tiles at the BG's tile numbers, and up to eight palette rows) and
   its **banked metatiles** (per metatile, each of its four words' page).
   `Games::ReskinPatches` becomes the reskin as a whole (patches, pages,
   banked metatiles); applying it installs its pages as banks 64 on.
3. **The taggers:** each game, each frame of a level, tags the visible
   cells' words for the area's reskin.
4. **Sprite ExGFX:** a reskin's sprite pages, per sprite ID, through the
   OBJ tags: SMB3's and SMB2's slot brackets, and a new one for SMB1 and
   The Lost Levels.
5. **The editor:** the remap view's pages (place ExGFX tiles past the
   level's VRAM, give a metatile's quadrants a page) and a sprite's tiles.
6. **SMB2's reskins:** E6 covered SMB1, The Lost Levels and SMB3. SMB2 gets
   its graphics regions, a reskin per sublevel (pack levels and the
   cartridge's), and its tagger.
7. **The done-when:** a pack past the VRAM budget -- more distinct BG
   tiles than VRAM holds -- plays and draws right; untagged PPU output is
   bit-identical.

### E9, step 1: BG guest tags in `Soup::PPU` (2026-10-09)

- **`SetBgGuestTags`** (`BgGuestTag {word, bank}`, latched as a set like the
  tints): a tagged tilemap word's characters are read from its bank's VRAM
  image, at the BG's own character base and the tile number the word holds;
  the word's palette, flips and priority are VRAM's. `ClearBgGuestTags`,
  `BgGuestTagAt`, `DebugBgGuestTagAtScreen`.
- **A bank's own BG colours** (`SetGuestBankBgColors`: 128 colours for CGRAM
  `$00-$7F`), used by its tagged words only.
- **127 banks** (`kGuestBankCount`, was 63): packs take 64-127.
- A character read now wraps at 64 KB, as VRAM's address does; before, a
  high character base with a high tile number read past the array.
- **Checks:**
  - `Tools/BgGuestSmoke` (9): a tagged word draws the bank's art and no
    other pixel changes; the bank's colours, and CGRAM's for untagged
    words; cleared tags and a tag naming an empty bank give the untagged
    picture exactly; bank 128 refused, 127 set; tags latched as a set.
  - The untagged picture is bit-identical: `SMASEditor --shot` from a build
    without the change and one with it, on 17 levels of all four games
    (SMB1 1-1, 1-2, 2-2, 4-4, 8-4; The Lost Levels 1-1, 3-2, A-4; SMB2 1-1,
    1-2, 3-1, 4-1, 6-2, 7-2; SMB3 1-1, 1-2, 1-4), 17 of 17 identical.

### E9, steps 2-3: pages, banked metatiles and the taggers (2026-10-09)

- **The format** (pack format 11): a `Reskin` gains `pages` (`GfxPage`: up
  to 1,024 4bpp tiles and up to 128 colours) and `banked`
  (`BankedMetatile`: a metatile and, per tilemap word -- top-left,
  top-right, bottom-left, bottom-right -- the page it draws from, 0 for
  VRAM). The key is the game's metatile: SMB1 / The Lost Levels the Map16
  byte, SMB3 `tileset << 16 | metatile` with the page plane as `$100`, SMB2
  `flag << 8 | tile`. Load refuses more than 64 pages, a page past 1,024
  tiles, part of a tile or past 128 colours, a page number the reskin does
  not have, and a metatile its game does not have.
- **The runtime:** `Games::ReskinPatches` now points at a `GfxPatchSet`,
  which is still the vector of ROM patches (the bus layer is unchanged) and
  carries the pages, each a guest bank's VRAM image with its tiles at the
  game's BG character base (SMB1 / The Lost Levels word `$1000`, SMB2 and
  SMB3 `$2000`) and its colours as the bank's BG colours, and the banked
  table. The 4-argument `ApplyAreaReskin` installs the pages as banks
  `kPackBankFirst` (64) on when the area's reskin changes
  (`InstallReskinBanks`), at every point a game already applied its reskin.
  A game switch clears the BG guest tags with the others.
- **The taggers** (`UpdateReskinTags`, after `UpdateCheckTints` each frame):
  every cell on screen whose metatile is banked has its BG1 words tagged.
  SMB1 / The Lost Levels read the Map16 ring as the check tints do
  (`Guest/SmbReskinTags.inc`); SMB3 reads the layout through the guest
  host's address arithmetic (`SMB3/ReskinTags.cpp`). With no banked metatile
  no tag is ever set. A cell whose metatile changes is re-tagged the next
  frame, when its new words reach VRAM.
- **Checks:**
  - PackCheck: the sample pack's reskins carry a page with colours and
    banked metatiles through the round trip; six spoiled reskins refused.
  - `SMASEditor --self-test` (`--e9-only`): a page of solid colour-1 tiles
    in magenta banks every metatile of SMB1 1-1 and of SMB3 1-1's tileset.
    SMB1 1-1: 832 words tagged, 49,270 of 49,408 tagged pixels the page's
    (the rest under sprites), none elsewhere. SMB3 1-1: 1,024 words, 48,828
    page pixels above the status bar and none in it. 4-1 and 1-3 have no
    tag. A/B: with the taggers off, every count is 0 and the check fails.
  - SMB3's status bar is a raster split, so at the frame's end BG1's scroll
    registers are the bar's, and `DebugBgGuestTagAtScreen` cannot name the
    level rows' words there; its check counts page pixels instead.

### E9, step 4: sprite pages (2026-10-09)

- **The format:** a `Reskin` also has `objPages` (`GfxPage`s of up to 512
  tiles at the OAM's tile numbers, the name bit as 256, and up to 128 OBJ
  colours) and `sprites` (`SpriteSkin`: a sprite ID, as the slot holds it,
  and its page). BG and OBJ pages share the 64 pack banks; Load refuses
  more, a page past 512 tiles, an ID past `$FF` and a page the reskin does
  not have.
- **The runtime:** the sprite pages come after the BG pages
  (`GfxPatchSet::ObjPageBank`), built for the game's OBSEL when their tags
  are first sent (`InstallObjPages`: tiles 0-255 at the name base, 256-511
  at the name select's second table) and again if OBSEL changes.
- **Which OAM entries:** a slot's, as the enemy shuffle finds them: OAM
  compared before and after the slot's code, every entry that changed
  being the slot's (each frame's OAM reset parks every entry first).
  - SMB1 / The Lost Levels have no bracket of their own, so one goes
    around `ProcessNormalSprite(slot)` in the level engine's slot loop
    (`SkinBeforeSlot` / `SkinAfterSlot`, `Guest/SmbReskinTags.inc`), the
    tags cleared at `ResetSpriteOAM` and sent right after the OAM DMA
    (`SkinSendTags`). The sprite ID is `$1C`. With no sprite page none of
    it runs.
  - SMB3's slot hook (`EngineSlotHook`) is installed for a reskin with
    sprite pages too, and a normal slot's ID (`$0671`) picks its page when
    the enemy shuffle has not; `RandoSendGuestTags` sends the pack's tags
    with its own.
- **Checks** (`SMASEditor --self-test`, `--e9-only`): SMB1 1-1's Goomba
  (`$06`) and SMB3 1-1's (`$72`) skinned with a magenta page, each level
  played holding Right: at most 384 and 256 page pixels on a frame, 6 and
  4 OAM entries tagged; without the pack, none. A/B: with the bracket and
  SMB3's pack branch off, both counts are 0 and the check fails.
  PackCheck: the sample reskin carries a sprite page and a skinned Goomba
  through the round trip; four spoiled ones refused.

### E9, step 5: the editor (2026-10-09)

- **One builder:** `Packs::BuildReskinPatches(const Reskin&)`
  (`Packs/Runtime.h`) turns a reskin into what a game applies -- the ROM
  runs, the BG pages as bank images at the game's character base, the
  sprite pages, the banked table and the skins. The installed pack and the
  remap view's preview both use it, so the preview is what the pack plays.
- **The draft** (`Packs::ReskinDraft`) holds pages, sprite pages, banked
  metatiles and skins beside its bytes, round-trips them through
  `Load`/`Save`, and is undone and redone with them. `Empty()` counts all of
  it: a reskin of pages alone, with no ROM byte changed, is still saved
  (it was dropped as empty at first).
- **The remap view** (`Editor/ReskinEditor`):
  - The left sheet picks the level's tiles or a page ("Add BG page", "Add
    sprite page"; 64 between them). On a page a click puts the ExGFX
    selection at those tile numbers (no ROM restriction: a page is not the
    ROM's), a right-click clears the tile.
  - "Copy into the page" sets a page's colour row from the ExGFX palette;
    the page's other rows start as the level's (all 128 apply together,
    `PageRow`).
  - Under Map16, each of the metatile's four words gets a page combo
    (`Bank`): the editor's quadrants are Map16's order (top-left,
    bottom-left, top-right, bottom-right) and the banked table's are the
    screen's (top-left, top-right, bottom-left, bottom-right), converted in
    one table. SMB3's key carries the area's tileset (`$070A`).
  - "Sprites": a sprite ID (its own game's slot byte) onto a sprite page.
  - The canvas does not draw banked tiles (it reads BG1's VRAM); the game
    does, so a page is previewed by playing (F5).
- **Script verbs:** `reskin-page-add`, `reskin-page-assign`,
  `reskin-page-row`, `reskin-bank`, `reskin-skin`, `reskin-show` (the
  window's sheet, metatile and ID, for a shot), `expect-reskin-pages` and
  `expect-bg-tags`. `Tools/EditorScripts/reskin_pages.txt` builds a page
  with 1-1's ground (`$56`) banked onto it and a skinned Goomba, saves the
  pack and plays 1-1: tilemap words drawn from the page. A/B: without the
  `reskin-bank` lines the play check fails (0 words).

### E9, step 6: SMB2's reskins (2026-10-09)

- **Regions** (`Packs/Graphics.h`): SMB2's graphics banks `$16-$1D` (raw,
  DMAed as they are; `$16`/`$17` sprites, `$18` backgrounds, `$19-$1D`
  both) and Layer 3's 2bpp tiles, but not the player's; its palettes
  (`BufferLevelPalette`'s sets, interleaved from `$14801C` to the fixed
  colours at `$14B9CC`, the area rows `$14BF00-$14BF9F`, and bank `$11`'s
  rows `$90-$CF` at `$11BB1C`); and its Map16 tables (`DATA_11AD64`'s four
  classes, `$11AD6C-$11B563`, and the flagged tiles' `DATA_15A4C8` table
  from `$15A4CE` up to its second table at `$15A7AE`, which tile * 8 can
  reach).
- **A reskin per sublevel** (pack format 12): `Smb2Sublevel::reskin` for a
  pack level's sublevels (`Smb2PackLevel::reskin`), `Pack::areaReskins` for
  the cartridge's, keyed as their music is (`$0533 << 8 | $0534`,
  `Installed::Smb2Reskin`, `Options::areaReskin`). `ApplyPackReskin`
  (`SMB2U/ReskinTags.cpp`) sets it on the graphics layer at the preview
  (after the pack's level is in the slot, before its uploads) and at each
  sublevel's load (`LoadSublevel_CODE_1181B5`), and `RunFrame` re-asserts
  it. The preview's per-level uploads (the world's set at VRAM `$2000`,
  the enemy sets) therefore take sublevel 0's reskin.
- **The tagger** (`UpdateReskinTags`): a level frame's visible cells, read
  from the level buffer as the check colours read them (`$11AAF0`/`$11AAFB`/
  `$11AB06` plus the sublevel's offset), keyed by the tile with the flag
  byte as `$100`, placed in BG1 as the check colours place them (a
  horizontal level's map X is the screen X plus Layer 1's; a vertical
  level's Y the same way). Not inside a vase or subspace. SMB2's Map16
  words are in the screen's order, so its banked words need no
  conversion.
- **Sprites:** the enemy shuffle's slot bracket (`RandoBeforeSlot` /
  `RandoAfterSlot`) also runs for a reskin with sprite pages; a slot with
  no guest bank takes its ID's page (`$0090 + slot`, alive), and
  `RandoSendGuestTags` installs the pages for this OBSEL.
- **The remap view:** SMB2's tab has the ExGFX button. `CaptureGfxSources`
  traces SMB2 (its frame hook; `Game::DebugPaletteSources`, recorded by
  `BufferLevelPalette` and its helpers), `Map16EntryAddress` answers SMB2
  (a flagged tile as `$100` + its tile), and the Map16 section labels
  SMB2's words in its own order.
- **Checks:**
  - `SMASEditor --self-test` (`--e9-only`): every tile of every 1-1
    sublevel banked onto a magenta page, with Shy Guys and Tweeters on a
    sprite page. 1-1 tags 1,088 words, and 56,791 of the 57,344 tagged
    pixels are the page's, with none elsewhere. Sprite entries are tagged.
    1-2 has nothing.
  - **Placement:** with only the tiles whose four Map16 words no other
    tile has banked, every tagged word holds one of theirs (348, 0 not).
    A/B: with the tagger shifted one cell, 0 and 348. The first form of
    this check, everything but the sky banked, passed the shifted tagger
    too, because many tiles share the sky's blank words.
  - `Tools/EditorScripts/smb2_reskin.txt`: the remap view on 1-1 (a world
    set tile, a colour row, a page with the sky banked), saved and played.
  - PackCheck: an SMB2 reskin through the round trip, with three spoiled
    ones refused.

### E9, step 7: the done-when -- E9 complete (2026-10-09)

- **A pack past the VRAM budget** (`SMASEditor --self-test`, `--e9-only`):
  four BG pages of 1,024 tiles, every tile's pixels its own (4,096
  distinct tiles; VRAM holds 2,048 4bpp tiles at most), each page in its
  own colours. Every metatile of SMB1 1-1, SMB2 1-1 and SMB3 1-1 is banked
  word by word across the four. In play:
  - SMB1 and SMB2: every tagged BG1 pixel is checked against a model (the
    word's tile and flips, the page's pixel there, through the new
    `Soup::PPU::DebugBgPixelSourceAtScreen`). SMB1: 49,234 of 49,408 right,
    0 wrong, the rest under sprites or the status bar. SMB2: 56,791 of
    57,344, 0 wrong. No page pixel is untagged, and all four pages show.
  - SMB3, whose BG1 scroll at a frame's end is its status bar's, is held
    to its pages' colours: all four show above the bar, none in it.
  - Controls: the same runs without the pack show no page colour. The page
    colours' blue of 3 is there because the first scheme, blue 0, matched
    real colours: 7 of Mario's pixels and SMB3's status bar.
- **Where, for SMB1 and SMB3:** as SMB2's step 6 check, banking only the
  metatiles whose Map16 words are their own. A frame's tags are held to the
  next frame's VRAM, because the columns its camera brings in arrive in the
  next VBlank. SMB1: 15,976 tagged words theirs, 0 not. SMB3 at first had
  45,984 not, and **this found a real bug**: SMB3's tagger covered 240
  rows below the camera, but only 192 show above the status bar. The level
  map wraps below that onto the rows the bar draws from, so its words got
  tagged (464 page pixels in the bar). The tagger now stops at 192
  (`SMB3/ReskinTags.cpp`): 151,756 theirs, 0 not. SMB3's check colours
  (`Randomizer.cpp`, `UpdateCheckTints`) had the same 240 rows, and with
  the camera moved up 1-1 tinted 9 of 9 pickups under the bar. They stop
  at 192 too (2026-10-09; the Toad house chests' scan with them), and
  `RandomizerCheck --only tints` now moves 1-1's camera up and requires
  none tinted there (0 of 9) and all above (15 of 15).
- **Untagged output bit-identical:** `SMASEditor --shot` from a build of
  `fc783d9` (before E9; a worktree in `build/e9base`) and from this one, on
  the 17 levels of step 1: 17 of 17 identical. The whole-state gate
  (154/154), map-ab and panel-ab (77/77), RandomizerCheck and every UI
  script are unchanged.

### The remap view's missing functions (2026-10-09)

E6 and E9 left the remap view without several things. This round adds
them, a step and a commit each:

1. **Pack levels.** The toolbar of each pack-level editor (SMB1 / The
   Lost Levels, SMB3, SMB2) has an "ExGFX" button. The target is the pack
   level, its areas being its own (`SmbArea` / `Smb3Area` /
   `Smb2Sublevel::reskin`). The capture host already entered a pack level
   through the pack, with the draft in place of its areas' reskin.
   `reskin-open` opens it when a pack level is selected.
   `Tools/EditorScripts/reskin_pack_level.txt` reskins SMB1's pack copy of
   1-1, checks its area names the reskin, and plays it. The view opens on
   all four games' pack levels.
2. **Colour matching.** "Match colours" (needs an ExGFX palette): Assign
   and PageAssign put each pixel in the left sheet's row colour nearest its
   own in the ExGFX row (`Packs::NearestColourMap`: BGR555, squared distance
   per channel, index 0 kept). PackCheck `--exgfx` tests the map (a row to
   itself, to itself reversed, near colours). `reskin_edit.txt` matches the
   ExGFX row 3 onto 1-1's row 1, where 14 of 15 colour numbers move.
3. **Any area.** The view's "Showing" picker captures the sheets and
   palettes in any of the target's areas (`ReskinEditor::ShowArea`,
   `Target::view`); the draft is one for all of them. `CaptureGfxSources`
   gained an `enterArea` step, run once the start is in normal play, after
   which it waits for normal play in the new area:
   - SMB1 / The Lost Levels: the area byte entered as a pipe enters it
     (`DebugEnterArea`; a pack level's areas answer through the pack's
     level sources).
   - SMB2: a real teleport. Entrance 0 of the level's table (`$051F`) is
     made the sublevel's page 0 and the teleport flag (`$0627`) raised, so
     the game's own sublevel load (`LoadSublevel_CODE_1181B5`) runs,
     graphics and palette included.
   - SMB3: the area forced in where the map's pick would be
     (`DebugForceLevel`), the cartridge's from `Packs::Smb3VanillaAreas`, a
     pack area's mapped at the scratch place (`Editor::MapSmb3Scratch`).
   `reskin-area N` checks the view switched and its VRAM is the new
   area's: on every game's cartridge 1-1 and a pack copy of each, area 1
   and back to 0 (`Tools/EditorScripts/reskin_areas.txt`).
4. **Layer 3 and sprite tiles.** The left sheet picks the level's BG,
   Layer 3 (2bpp, BG3's character base) or sprite tiles (OAM's numbers,
   512, at OBSEL's two tables); `GfxSources` knows each layer's bases
   (`ByteAt`, `TileByte(layer, ...)`), and Assign, TileBytes, the sheet and
   the matching follow the layer (a Layer 3 row is four colours; the
   sprites' palettes are rows 8-15). SMB1's and The Lost Levels' sprite and
   player graphics are patchable regions now (the ending's still are not).
   **A real gap came out of it:** SMB1 and The Lost Levels upload three
   blobs only at boot -- the FG global tiles at VRAM `$1000`, the sprite
   global tiles at `$6000`, Layer 3 at `$5000` -- before any area's reskin
   is applied, so a reskin of them never reached the screen (E6's tests
   only ever used per-level tiles; the sprite tiles happen to be re-sent at
   each reset). `ReskinBootGraphics` (`Guest/SmbReskinTags.inc`) copies the
   three again from the ROM as the reskin has it whenever the area's
   reskin changes (`ApplyLevelSource`), through `Soup::PPU::WriteVramBytes`
   (a host write: no port, no register). With no pack the reskin never
   changes, so it never runs. `reskin_layers.txt` reskins a global sprite
   tile and a Layer 3 tile and plays 1-1: both in VRAM (the Layer 3 one
   failed before the fix).
5. **Palette cycles.** SMB1's and The Lost Levels' palette engine reads its
   tables from ROM now, not from the port's transcription: two new
   manifest entries per game (`SMB1_PaletteCycleTables` / `...B`,
   `SMBLL_...`; **re-import the ROM once**), byte-checked against the
   transcription they replace, and the whole-state gate is IDENTICAL
   (154/154). They are palette regions, and the view's "Palette cycles"
   section edits every step's colours (`Packs::PaletteCycles`: coins, the
   ? block, the cave, the bonus room, the storm). `reskin_cycles.txt`
   makes the coin's colour `$13` magenta in its three steps and sees CGRAM
   cycle to it in 1-1.
6. **The canvas draws banked tiles.** Every level canvas draws a banked
   cell's words from its reskin's pages, on the backdrop, as the game's
   guest tags draw them (`DrawBanked` in `Editor/Canvas.cpp`): SMB1 / The
   Lost Levels' builder records each column's metatiles (`$0500`) beside
   its words; SMB3's cells and SMB2's layout know theirs. The reskin is the
   one the game applied (`Game::DebugReskin` in all four games), carried
   in `Smb3Stage` and `Smb2AreaCanvas` for later redraws. **And the pack
   levels' canvases now apply their area's reskin at all**: the level
   editors load an area at the scratch place, where the pack's lookup by
   address never matched, so a pack area was always drawn bare. Their
   builders take the area's reskin (`BuildSmbAreaCanvas` /
   `BuildSmb3AreaCanvas` / `BuildSmb2AreaCanvas`, from `Smb*Area::reskin`
   through `Packs::BuildReskinPatches`), and the view's save redraws them
   (`Redraw`). (SMB2's pack canvas keeps 1-1's tiles, its graphics not
   reloaded: the reskin's palette, Map16 and pages show.) Checks:
   `reskin_pages.txt` previews a reskin of pages alone (no ROM byte) and
   the cartridge canvas changes (53,353 pixels); the E9 self-test builds
   SMB1's, SMB3's and SMB2's 1-1 as pack areas with a page banking every
   metatile: 772,096 / 1,216,512 / 245,760 page pixels, none without.
7. **Tiles by use.** A BG tile's tooltip names the metatiles whose Map16
   words (the draft's) draw it (`ReskinEditor::TileUsers`); ctrl-click
   steps the Map16 section through them, and the section's metatile has
   its four tiles outlined on the sheet. `reskin_edit.txt`: tile `$208` is
   drawn by the ground, `$56`.

### The editors' leftovers (2026-10-09)

What E5, E7 and E8 left over, taken in turn, a commit each:

1. **SMB2: a level's world is editable.** The SMB2 inspector's "World"
   picker moves the level (`Smb2LevelEditor::SetWorld`, as an edit).
   Across worlds 5 / 6 every sublevel's doors are re-encoded
   (`Packs::Smb2SetWorld`): out of 1-5 a door's destination becomes its
   page's `$F5` exit (one added where the page has none), into 1-5 a door
   takes its page's `$F5` (else its level's sublevel 0) inline, and a new
   level's own host ID ($09 / $10) moves with it. It refuses a page whose
   doors lead to different places, since worlds 6-7 give a page one exit.
   `Smb2AreaCheck --set-world`: all 20 cartridge levels moved across and
   back, all 139 doors leading where they did both times (2 of the 20
   byte-identical after the round trip: an `$F5` added for a door stays).
   `Tools/EditorScripts/smb2_world.txt` moves a copy of 1-1 to world 6 and
   plays it.
2. **"Play from here" in any SMB3 area, and in SMB2.** `ForeignStart`
   gained `startArea`.
   - SMB3: the right-click is offered in every area. The pack's level
     source keeps every area's placed pointers
     (`Installed::Smb3Level::areas`) and answers a test start's area
     (`Smb3LevelQuery::area`), and `StartHere` places the player in it as
     before.
   - SMB2: a right-click in the SMB2 editor plays the sublevel shown from
     the page clicked. After the preview the game is put in that sublevel
     and page, checkpoint included (`StartForeignLevel`'s path, before the
     first sublevel load), and the level's own start (entrance 0) drops
     the player at X `$78` to the ground there: the page is chosen, the X
     within it is the game's.
   - `expect-start-area` checks where the game really began (SMB3 by its
     area pointer at `$1EBB`, as test marks read it; SMB2 by `$0534` and
     the player's page). `play_from_smb3.txt` plays a copy of 1-1 from its
     second area and its first; `play_from_smb2.txt` from vertical
     sublevel 1's page 1 and horizontal sublevel 2's page 1. The other
     play-from checks (`test_marks.txt`, `--self-test --start-only`) and
     RandomizerCheck pass.
3. **A size by dragging an edge.** The picked object shows a handle on the
   edge its size grows (a small cyan square, the cursor turning to a
   resize arrow), and dragging it shows the new box before letting go.
   - SMB1 / The Lost Levels: the length (`SmbObjectInfo::extent`, width or
     height, 1-16 or 1-8) is set to reach where the edge is let go
     (`LevelEditor::ResizePickedTo`).
   - SMB3: its size nibble moves a step for each cell the edge moved
     (`Smb3LevelEditor::ResizePickedTo`), on the edge the catalogue
     measured the nibble growing (`Smb3ObjectInfo::size`: the right edge,
     the bottom or the corner). A nibble's step is not always one cell, so
     the drag counts cells rather than aiming at a length; the area is
     drawn again from the game when it is let go.
   - Scripts: `resize-picked-to X Y`, `resize-picked-by DX DY` (SMB3), and
     `expect-picked-length`. `resize_edges_smb1.txt` drags a brick row's
     width (5 to 8) and a pipe's height (3 to 5, undone);
     `resize_edges_smb3.txt` moves an object's nibble 2 to 4 and undoes it.
4. **The palettes as pictures.** Hovering a palette entry in the SMB1 /
   The Lost Levels and SMB2 editors shows the object as the game draws it
   (as SMB3's palette always did), drawn once per kind of area and kept.
   One area per object would mean loading an area each time, about a
   second apiece, so the objects are laid out together in a few scratch
   areas built by the game, and each picture is cut out of the canvas
   (`Editor::CutPicture`, `PalettePicture`):
   - SMB1 / The Lost Levels: a page apart from page 1, 28 to an area, with
     the shown area's header and world; each cut by its box. Rows `$D` /
     `$E` (page skips, area commands, terrain and scenery) have none:
     33 of 47 entries.
   - SMB2: two to a page (columns 2 and 9, row 10), 20 to a horizontal
     sublevel of ten pages with the shown sublevel's header; each cut by
     the cells its object pass wrote: 53 of 59.
   - `palette-pictures FILE MIN` builds them and writes them side by side
     (`Tools/EditorScripts/palette_pictures.txt`).
5. **Game select past world 8 / D, and SMB2's past world 9** (the user's
   choice, 2026-10-10: numbers where the shell's font has no letter).
   - **The shell** (`Boot::Options::campaigns`, set by the app in Custom
     mode from the pack's SMB1 / The Lost Levels / SMB2 campaigns): a file
     in a campaign -- an Add campaign's once it reached the campaign's
     worlds, a Replace campaign's always -- shows and picks its *place*
     (1-based, an Add campaign's cartridge worlds first), read from its
     Enhanced Save section. Its world is drawn as what the game itself
     shows for it (`SmbCampaignWorld::shown`) where the shell's tall font
     has that glyph (1-9, A-D), else as its place in two digits ("12-1"),
     in four columns of the file's row (tens, units, dash, level; The Lost
     Levels' window too). Left / Right step through every level of the
     places up to the furthest saved (`GameSelectAdjustCampaign`), with no
     hard-mode loop: a campaign keeps hard mode per world.
   - **The pick** reaches the game through the file's section
     (`EnhancedSave::kCampaignPickValid/World/Level`: a campaign world, or
     `$FF` for an Add campaign's cartridge world), which each game's
     `CampaignStart` takes and clears; the file's own bytes get a cartridge
     world they can hold.
   - **SMB2's preview** draws a campaign world's own label, since its font
     has A-Z (`$8A`-`$A3`) as well as the digits (`CampaignShown::tile`,
     `$80` + shown + 1, as SMB1's and The Lost Levels' status bars), and up
     to seven squares, side by side when a world has five to seven levels
     (four or fewer stay every other tile, as on the cartridge). The pause
     menu's sprite digits have no letters, so it keeps its capped number.
   - Checks: `RandomizerCheck --only campaignselect` (a twelve-world SMB1
     Replace campaign saved at world 12: "12-1" in tiles, Left to 11 and to
     10 drawn as its own A, Start plays world 10 and the pick is taken);
     `Smb2AreaCheck --campaign` (a world labelled K of six levels: tile
     `$94`, six squares side by side; the earlier campaign checks
     unchanged).

Left as it is: E7's 17 SMB3 objects outlined by the loader's write log but
not cross-checked (taking one out stops its area loading as itself, so the
removal comparison has nothing to compare). It is a check that cannot be
made, not a function the editor lacks.
6. **The campaign editor's warning** for a world whose clear is Peach's
   ending (SMB1's counting as 8; The Lost Levels' as 8 or D) but whose last
   level has no castle for her: no Peach-and-Toad sprite (`$35`) in any of
   its areas (`Packs::CampaignPeachWithoutCastle`; a pack level's areas, or
   the cartridge level's as `SmbVanillaLevelReached` reads them). Shown in
   orange above the worlds, checked again when the campaign changes; the
   editor reads the cartridge through `CampaignEditor::Host::rom`.
   `campaign_edit.txt`: a world counting as 8 that ends with 8-4 has no
   warning, one that ends with 1-2 has one, gone with the world.

### The map tile animation (2026-10-15)

Two reports from using the map editor: its maps never animated, and some of
World 8's tiles and the sky's (world 5's upper half) turned to garbage when
they did, in the game.

**What the game does** (`SMB3_OverworldTileAnimations`, `$29BD35`): the
map's characters 0-127 (VRAM words `$2000-$27FF`) cycle through four
frames, each `$1000` bytes uploaded in eight `$200`-byte pieces, every
world with its own frame lengths (`DATA_21E8E9`). The normal look's frames
are `$31A000` (the map load's own bytes) and `$378000`-`$37A000`; the sky's
are `$39C000`-`$39F000`. World 8 stops the cycle on its last screen
(`XPosHi == 3`).

**Why those tiles garble:** the cartridge keeps tiles in that range only
where they never move.
- World 8's last screen draws characters `$50-$7F` (tiles `$61-$64`,
  `$CA-$CD`, `$E1`) from frame 0, which the other frames overwrite with
  other pictures.
- The sky's clouds (`$57-$5D`, characters `$48-$4F`) are still in the
  sky's frames, and frame 0 of the normal look has them too, but its
  frames 1-3 have something else there.

A pack map can place them where the cycle runs.

**The fix:**
- `Packs/MapTiles.h` classifies a map's tiles against where the cartridge's
  nine maps show each one (look, and moving or still):
  - a tile shown as somewhere in the cartridge is left alone;
  - one shown right only if it keeps still has its moving characters put
    in `Smb3MapOverlay::stillChars`;
  - one its look cannot draw at all (most of the sky's ground under the
    normal look, e.g. `$D3`) is reported.
- The SMB3 VBlank (`Game::KeepPackMapCharsStill`, after `CODE_20F7CD`'s
  queued upload, pack maps only) copies those characters' frame 0 back
  over each animation upload.
- A tile that would animate but shares a still character stops animating
  ("stopped"), since frozen beats garbled.
- The cartridge's nine maps, copied, keep nothing still, so the overlay
  A/B is untouched.

**The editor animates:**
- `MapGraphics` carries the look's four frames and the preset's lengths.
- `RenderMap(map, look, frame, still)` draws a frame as the game shows it:
  still characters and Dark Land's last screen from frame 0.
- The map editor keeps a picture per frame (the canvas and the tile picker)
  and shows them in turn on the game's clock.
- Its warnings name the tiles the map's look cannot draw and the ones that
  stop animating.

Checks:
- `Smb3Probe --map-still`: World 1's map with the sixteen tiles along its
  bottom row and `$D3` in a corner. The classifier keeps the sixteen still
  and names `$D3`. Played, VRAM keeps the 37 still characters at frame 0
  over 600 map frames, and without the mask (the control) they are garbled
  on 493. The nine cartridge maps keep nothing still.
- `SMASEditor --self-test --maps-only`: the editor's drawing of each frame
  is the game's picture once the game has uploaded that frame, for that
  map (198 frames) and world 5's (the sky, 258). Without the mask on the
  editor's side, 144 of the 198 differ.
