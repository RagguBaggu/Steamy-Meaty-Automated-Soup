# Post-vanilla roadmap

Written 2026-09-24. **Review this once all four games are ported
faithfully and audited, and not before.** Nothing here has started, and
nothing here should start early. The reasons for that gate are in
`docs/ARCHITECTURE.md`, "Cross-game enhancements" → "Sequencing".

ARCHITECTURE.md's "Cross-game enhancements" section already covers the
four cross-game modes (foreign enemies, level shuffle within a game and
across games, random player character) and their shared prerequisites:
the OBJ tile atlas, OBJ palette allocation, per-sprite assets, and
relaxing the hardware ceiling. This document adds what the user asked for
since then: native-behaviour guest players, GuGFX, randomizers with
same-game and cross-game pools, Archipelago, music replacement, and ExGFX
with a remapping tool. Where the two documents overlap, reconcile them
during the review rather than keeping both.

**2026-09-27: the randomizer work has started.** `docs/RANDOMIZER_PLAN.md`
merges §1, §2, §3's character half, §5 and F3 with the user's spec (three
save modes, per-file seeds, the level/enemy/character options) and
supersedes them where they differ. F3 is decided: port-side, in each save
mode's own files, with SRAM left byte-exact.

## Principles

1. **The faithful path stays the default and stays byte-exact.** Every
   enhancement is opt-in and gets its own labelled CVar, so a bug report
   can say which one was on.
2. **WRAM is the game; everything else is ours.** In the faithful path,
   game RAM holds exactly what the cartridge's would. Randomizer seeds,
   Archipelago state, guest-player profiles, GuGFX and music mappings all
   live in port-side structures outside WRAM. The migration in
   `docs/WRAM_MIGRATION_PLAN.md` is what makes that line visible for SMB1
   and SMBLL.
3. **Every hook defaults to the faithful routine.** A hook point calls the
   original translated routine unless an enhancement replaces it, so the
   probes' traces stay byte-identical when the hooks exist but are
   unused. It is the same idea as "the faithful path is the atlas's
   identity mapping".

## Foundations

These come first, because nearly every feature below depends on at least
one of them.

### F1. A WRAM instance per game, and suspend/resume

On the cartridge each game owns all 128 KB of WRAM while it runs.
Cross-game levels need one game paused while another plays, so:

- Each game gets its own WRAM block. `Soup::Bus` maps the active game's
  block into `$7E0000-$7FFFFF`, and DMA and the WRAM port follow the
  mapping. After the WRAM migration every game already reaches its RAM
  through one pointer, so this is a change at that pointer.
- **A suspend is more than WRAM.** VRAM, CGRAM, OAM, the PPU registers, the
  sound engine's state and, for SMB2U and SMB3, the fiber's stack are
  also state. So only suspend at *clean points*, where the game's own code
  rebuilds all of that. The obvious one is "about to enter a level".
  SMB3 redraws its world map from RAM when a level ends, so restoring
  SMB3's WRAM from just before it entered 1-3 and reporting "the level was
  cleared" lets SMB3's own code bring the map back.
- Carrying the run across games (lives, score, power-up, character) is a
  translation table per game pair, applied at the clean point.

### F2. The hook surface

Record the hook points *while porting* SMB3, and while auditing: the
places where the player code touches level tiles, objects, sound and the
camera. That costs almost nothing during the faithful port. How cleanly
SMB3's player code separates from its engine cannot be known before then.
The note-block bounce and P-switch interactions, for example, may live
inside the player's own tile collision.

### F3. Where randomizer and Archipelago state is kept

The original plan was to use the SRAM that SMW's saves would have taken.
Tracking every coin and ? block across four games may not fit there.
Keeping this state in a port-side save file next to the `.sav` files
removes the size limit and leaves the SRAM image byte-exact. **Decide this
before designing either feature.**

### F4. The CVar and UI layer

`Source/UI/` has not been started. Every enhancement's switch lives there,
as do the music menu and possibly the ExGFX tool.

### F5. Atlas, palettes, ceiling

These are already specified in ARCHITECTURE.md. GuGFX (below) is where they
get used.

## 1. Level randomizer

- **Same game.** The level→sublevel mapping is permuted, and the header
  and the inter-level links (pipes, vines, warp zones) have to follow the
  permutation. ARCHITECTURE.md mode 2 covers this.
- **Across games** (SMB3's 1-3 loads SMB1's 2-1). Each level runs under
  its own game's engine, so this is an engine switch at a clean point
  (F1). SMB1 is launched straight into 2-1 with the run's state
  translated in. When 2-1 ends, the result (cleared, died, quit) goes back
  to SMB3 as the outcome of 1-3.
- **Open questions:**
  - What counts as "cleared" for levels with several exits: SMB1 warp
    zones, SMB2's multi-area levels, SMB3's fortresses and airships?
  - What does a host world map do with a foreign level's result, e.g.
    SMB3's map locks and fortress doors?
  - Do world-ending levels (castles, bosses) stay in their slots?

## 2. Enemy randomizer

- **Same game.** The sprite lists are permuted under constraints:
  - don't put a swimming enemy on dry land;
  - keep an enemy that progression needs where it is (SMB2's enemies to
    carry and throw, keys, bosses);
  - keep the per-screen sprite budget.
- **Across games.** These are guest enemies: either the enemy's own game's
  code running against its own guest memory through an adapter (see
  ARCHITECTURE.md mode 1), or an actor reimplemented in the enhancement
  layer. Many enemies are tied to their engine (SMB2's carry-and-throw,
  SMB3's slopes), so expect a mix of both. Decide per enemy.

## 3. Guest players with native behaviour

The goal: SMB3 raccoon Mario in an SMB2 level still builds P-speed and
flies, and keeps his power-up state. That means running the guest's own
translated player code, not an imitation of it. What it takes:

1. **Guest memory.** The guest's player routines run each frame against a
   small guest WRAM holding the guest game's player state. It is the same
   translated code as the faithful port.
2. **Collision questions go to the host.** The guest's tile probes (a few
   routines, found in F2) are hooked to an adapter that asks the host and
   answers in the guest's terms: solid, jump-through platform, climbable,
   water, harmful. Host tile types the guest has never heard of need a
   chosen approximation: quicksand and conveyors for an SMB3 guest, slopes
   for an SMB1 guest in an SMB3 level.
3. **A shared set of interaction actions.** This is the largest piece of
   work, and mostly design. From the guest to the host: stomp, tail swipe,
   projectile hit, pick up, throw, stand on, enter a door, pipe or jar,
   hit a tile at (x, y). From the host to the guest: hurt, bounce, carry
   this object, ride this platform. Each host decides how its enemies
   react to each action. For example, does SMB3 Mario's stomp kill a Shy
   Guy, or does he stand on it the way SMB2's characters do? Each player
   engine decides which actions its inputs produce, so SMB3's hold-B grab
   might become SMB2's pluck. With a shared set, the work grows as players
   plus hosts, not players times hosts: roughly five player engines
   (SMB1, SMBLL, SMB2U's four characters, SMB3) against four hosts.
4. **Power-ups and damage.** The guest keeps its own damage model. SMB3's
   ladder and SMB2's life meter don't translate into each other. Its
   power-up lives in a port-side profile that carries between levels. A
   table maps each host pickup (an SMB2 mushroom, a heart) to its effect
   on each guest, and the host's HUD is hidden or replaced.
5. **The camera.** SMB1's levels are one screen tall, and as far as we know
   so are SMB2's horizontal areas, so a flying guest leaves the top of the
   screen and walks over the level. The options are a camera that follows
   the guest (an enhancement) or a height cap. Either way, the
   randomizer's logic must know that "raccoon can bypass X".
6. **Graphics and sound.** The guest is drawn with GuGFX from its own
   game's poses, tiles and palettes. Its sound effects (the P-meter whine,
   the tail swipe) are not in the host's sound engine, so a second SPC
   instance runs the guest game's sound program and is mixed with the
   host's.
7. **Host transitions.** Doors, jars, vines and pipes map to the guest's
   closest state. SMB3 already has vines, pipe entry and doors, so that
   pairing maps well; others will map less cleanly.

## 4. GuGFX (Guest Graphics)

Graphics for guest players and enemies, drawn outside the SNES's OAM,
VRAM and palette limits. In the renderer that means an extra sprite source
that `Soup::PPU` composites with the real OBJ layer. It must honour BG
priority, so a guest can still walk behind a pipe, and color math. It is
built on the atlas and palette work in ARCHITECTURE.md, and each game's
tile and palette tables (house style: never inline) are its input. Since
libSoup is meant to ship on its own one day, keep the extra layer a
general PPU feature rather than something specific to SMAS.

## 5. Archipelago

- **Checks** across all four games: individual coins and ? blocks, level
  clears, boss clears, SMB3 Hammer Bro clears, and more to be listed at
  the review (SMB3's Toad houses, SMB2's mushrooms?).
- **Check identity.** Key each check on its *original* location (game,
  level, sublevel, tile or object), not on its slot in a shuffled order,
  so that level shuffling and Archipelago can be combined. Game RAM does
  not identify an individual coin, so checks fire from hooks at the pickup
  and bump routines. Coins that respawn (SMB1) mean "collected" has to be
  tracked port-side.
- **Items** are written into game state (SMB3's inventory, a power-up,
  lives) at a clean point in the frame. With every game's RAM in WRAM,
  one data-driven table of (game, address, value) entries covers all four
  games.
- **The count.** Nobody knows the check count yet. After the port, get it
  from a sweep over every level; the probes can already walk every level.
  The count sizes F3.
- **The client.** Either built in (a C++ Archipelago client library, after
  a GPL-3.0 licence check) or external. Separately, an APWorld (the
  Python world definition, including logic rules that know each guest
  player's abilities) has to be written for the Archipelago project
  itself.

## 6. Music replacement (SPC and NSF)

- **Files:** `mods/audio/music/<Game>/`, one subfolder per game, supplied
  by the user. An in-app menu lists every track each game uses, built from
  each game's music ID tables, and lets the user assign a file per track.
  A track with no file keeps the original. Line the `mods/` root up with
  `AssetStore`'s overlay search path so every mod lives under one tree.
- **How it works:** the game writes a music ID to the sound engine's port.
  The audio layer maps (game, ID) to the user's file and plays it through
  a new `ISongProvider`, while sound effects still go to the real engine.
  ARCHITECTURE.md's "Audio strategy" already plans providers per song
  slot; SPC and NSF are two more provider types.
- **SPC** can play on the vendored `Snes_Spc` core. **NSF** needs a NES
  sound emulator. Game_Music_Emu's is the obvious candidate; check that
  its licence is GPL-3.0-compatible and record it in NOTICES.md.
- **The catch:** a game sometimes waits on the sound engine, for example
  until a fanfare finishes, by reading the port's echo. A replacement track
  has to fake that "done" state at the right time, or the game stalls or
  cuts off early. Survey each game's port reads before building this.
- Loop points: SPC and NSF tracks loop by themselves. Fanfares need a
  length or an end detector.

## 7. ExGFX and HD graphics

- **Raw ExGFX files.** Lunar Magic's ExGFX files, as shared on SMW
  Central, are uncompressed SNES tile data. The bytes can go through
  `AssetStore`'s overlay directly, under the name of the manifest blob
  they replace.
- **The remapping tool.** ExGFX made for SMW is laid out for SMW's
  graphics slots, not for SMAS's, so the bytes alone won't line up. The
  tool:
  - loads an ExGFX file and asks which game it is for;
  - shows that game's tileset, labelled by use: which tiles are the
    ground, pipes, blocks and other foreground objects, and which belong
    to which background layer;
  - lets the user assign the ExGFX tiles to those slots, palettes
    included;
  - writes the result as a mod pack.
  
  The labels need a per-game catalogue of tile usage, which can be derived
  from the Map16 tables and the object handlers the port already has.
  Decide at the review whether the tool is an in-app ImGui panel, which
  gets a live preview from the real renderer for free, or a separate
  program.
- **HD PNGs.** SNES VRAM holds only 8×8 tiles, so HD art is swapped in at
  render time. The model is Mesen's HD Packs: a tile's data plus its
  palette selects a replacement image, and the screen renders at an
  integer multiple of 256×224. It is a `Soup::PPU` feature, shared with
  GuGFX's extra layer, and it must leave the faithful renderer's output
  unchanged when it is off.
- **Open:** whether the target games' tilesets are stored compressed in
  the ROM, and what that means for how the manifest names a replaceable
  tileset.

## Suggested order after vanilla

1. Foundations F3 and F4, then F1. F2 is collected during porting.
2. Music replacement and raw ExGFX loading: independent, low-risk, and
   useful without anything else.
3. Same-game level and enemy randomizers.
4. Archipelago, once the check catalogue exists.
5. Cross-game levels (F1).
6. GuGFX, then guest players and cross-game enemies.
7. The ExGFX remapping tool and HD PNGs, whenever the renderer work for
   GuGFX makes them cheap.

## Decisions to make at the review

- Port-side save file or SRAM for randomizer and Archipelago state (F3).
- Built-in or external Archipelago client.
- For each foreign enemy: run its original code or reimplement it.
- What "cleared" means for multi-exit levels in a cross-game shuffle.
- The camera rule for flying guests.
- The ExGFX tool: in-app panel or separate program.
