# SMBLL port plan (Super Mario Bros.: The Lost Levels)

Status: **not started.** This is the plan, written 2026-09-20 after a
measured survey of `SMBLL/` in the disassembly checkout (see the
`disassembly-checkout-location` memory note). SMB1 is faithfully complete
as of 2026-09-19 except the open Layer 2 compositor defect (see
`docs/SMB1_RENDERING_PLAN.md` R1) -- read "Working alongside the open SMB1
defect" below before touching anything in `Source/Core/`.

Source of truth: `SMBLL/Routine_Macros_SMBLL.asm` (39,439 lines, vs SMB1's
38,765), `SMBLL/RAM_Map_SMBLL.asm` (**only 133 lines** -- see 2.2, this is
the single biggest reading trap in the file), `SMBLL/Misc_Defines_SMBLL.asm`,
and `SMAS/RomMap/ROM_Map_SMAS_U.asm` for placement.

---

## 1. What SMBLL is inside this cart

In a SMAS cart SMBLL occupies:

| Region | Contents |
| --- | --- |
| `$0D8000`-`$0DFFFF` | The engine core: init, main loop, VBlank, IRQ, level engine, player, sprites. SMB1's bank `$03` equivalent. |
| `$0E8000`-`$0EFFFF` | HDMA/palettes/Layer 3/level pointers/level data. SMB1's bank `$04` equivalent, but smaller. |
| `$0F8000`-`$0FFFFF` | Map16 generation, joypad, music, pause menu, animations, tileset upload. SMB1's bank `$05` equivalent. |
| `$108000`-`$10FFFF` | Graphics only: SMBLL's own FG global tiles, title logo and animated tiles, plus the shared hills/trees. |
| `$00C000`-`$00E5C4` | The ending sequence (the "THANK YOU" screens). Roughly SMB1's `Cutscene.cpp` relocated. |
| `$0090AC` | `SMBLL_SaveGame`, in the SMAS shell's own bank. |

Every `CODE_0Dxxxx` / `DATA_0Exxxx` label in the disassembly is therefore a
real SMAS(USA) address -- **subject to the shift map in 2.3** -- and drops
into the sparse ROM without relocation, exactly like SMB1's.

As with SMB1, only the `== $00` arm of every
`if ...(!ROM_SMBLL_U|!ROM_SMBLL_E|!ROM_SMBLL_J)` applies: no standalone
reset prologue, no own SPC upload, no own splash/file/world select. Those
arms are what `%SMBLLBank04Macros` and `%SMBLLBank07..0C/1A/1E/1F/2F Macros`
exist for, and `ROM_Map_SMAS_U.asm` skips all of them when SMB1 is
assembled -- **do not port anything out of those macros.** The two
opposite-sense build arms recorded in the `smas_smb1_m3_sprite_engine`
memory note apply here unchanged.

### 1.1 What SMBLL shares with SMB1 at the ROM level

`%SetDuplicateOrNullPointer` in `Routine_Macros_SMB1.asm` (lines
35696-35857) aliases **every** `SMBLL_UncompressedGFX_*` label onto SMB1's,
and `Routine_Macros_SMAS.asm` does the same for the pause-menu graphics and
the circle HDMA table. Consequences:

- **No new graphics assets are needed.** The manifest already carries
  `SMB1_GFX_FG_SMBLL_GlobalTiles` (`$108000`), `SMB1_GFX_FG_SMBLL_TitleLogo`
  (`$10B000`) and `SMB1_GFX_SMBLL_AnimatedTiles` (`$10C000`) alongside the
  shared tilesets, players, Layer 3, end-screen tilemap (`$1AE800`),
  Peach and Toad sprites (`$1EC000`) and ending graphics (`$2FD000`).
- `SMAS_UploadSMB1MusicBank_Main` **is** `SMAS_UploadSMBLLMusicBank_Main`:
  the same music bank, and `Boot::UploadMusicBank` already handles game
  index 1 (`Boot.cpp:2605`).
- SMBLL calls into SMB1's code exactly **twice**, both annotated "Call to
  SMB1 function" in the disassembly: `SMB1_InitializeGradientHDMA_Main`
  (two sites) and `SMB1_AdjustUnderwaterHDMAGradient_Main` (one). Port a
  private copy in the SMBLL module and say in the comment that the ROM JSLs
  into bank `$04`; both are self-contained over `$1400-$15FF`.
- SMBLL's ending reads `!SRAM_SMB1_Cutscene_HeartEyesFlag` -- SMB1's "beat
  the game" flag -- in four places. That byte already exists.

### 1.2 What is genuinely SMBLL's own

Thirteen worlds: 1-8, then 9 and A-D (`SMBLL_LevelIDsAndTileset` at
`$0EC4A6`, four or five areas each), gated by `!RAM_SMBLL_Level_NoWorld9Flag`
(`$0F2B`) and `!RAM_SMBLL_Global_InitialNoWorld9` (`$7FFB04`), with
`SMBLL_LoadWorldAToDOverworldLevelHack` (`$0EC396`) remapping level IDs for
A-D. Wind (`!Define_SMAS_Sound0061_TurnOffWind`), the poison mushroom, the
high-bounce springboard, backwards warp zones, red Piranha Plants and
Luigi's own physics all live inside otherwise-familiar routines. The level
format itself is unchanged: the same object stream, the same `ExtObj`
handler set, the same Map16 pipeline, the same `$0500` buffer, the same
sprite-list format.

---

## 2. The four measurements that shape this plan

### 2.1 SMBLL is a modified *copy* of SMB1's engine, ~80% instruction-identical

Normalising both files (comments and labels stripped, branch and data
targets made anonymous, **RAM defines resolved to addresses**) and running a
sequence diff over the instruction stream:

| SMBLL region | SMB1 region | SMBLL instrs | SMB1 instrs | identical |
| --- | --- | --- | --- | --- |
| bank `$0D` | bank `$03` | 13,209 | 13,122 | **83.1%** |
| bank `$0E` | bank `$04` | 2,138 | 4,917 | **79.7%** |
| bank `$00` (ending) | banks `$04`+`$05` | 2,542 | 9,680 | **80.9%** |
| bank `$0F` | bank `$05` | 5,295 | 4,763 | **>=66.5%** |

Total in-cart SMBLL: ~23,200 instructions, against SMB1's ~22,800. This is a
whole second engine, but four fifths of it is text the port has already
translated once.

The bank `$0F` figure is a **lower bound**: a whole-bank sequence diff loses
alignment once the two banks' sizes drift, and spot checks confirm routines
that are near-identical get scored as differing (SMBLL's pause window setup
at `CODE_0FDE22` is SMB1's, but sits at a different offset than the global
alignment assumed). Do not use these numbers to estimate any individual
file; use the aligner in section 3.

### 2.2 The reading trap: SMBLL's RAM map is nearly empty

`RAM_Map_SMB1.asm` is 25,439 bytes of named defines. `RAM_Map_SMBLL.asm` is
5,294 bytes and names about forty addresses. So the *same* instruction reads

```
SMB1 :  LDA.w !RAM_SMB1_BreathSpr_YPosLo,x        ; $0251
SMBLL:  LDA.w $0251,x
```

A raw textual diff of the two files reports 67% similarity for bank `$0D`;
resolving the defines first reports 83%. **Any tool, and any human, reading
these two files side by side must resolve `!RAM_SMB1_*` to addresses before
comparing**, and the SMBLL module's C++ should keep SMB1's member names
(which came from SMB1's RAM map) rather than inventing new ones from bare
addresses -- SMBLL's WRAM layout is SMB1's.

### 2.3 The shift map, measured up front

The disassembly's label addresses drift from real ROM addresses in places
(SMB1 has documented `-13`, `-8` and `-$51` regions -- see the
`smas_smb1_m2_level_engine` memory note). Signature-searching every
spelled-out `DATA_*` block in `SMBLL/` against
`rom/Super Mario All-Stars (USA).sfc` located **292 of 292** tables in banks
`$0D`-`$0F` and 25 of 25 in bank `$00`, giving a complete shift map before a
single line is ported:

| From | Delta | Note |
| --- | --- | --- |
| `$0D8000` | 0 | whole bank unshifted... |
| `$0D8D8E` | -383 | ...except this one table; verify by hand, it may be a false match |
| `$0D8D98` | 0 | |
| `$0E8000` | 0 | whole bank unshifted |
| `$0F8000` | 0 | |
| `$0FEADE` | -75 | |
| `$0FEB8C` | -81 | the `-$51` region, exactly as in SMB1's bank `$05` |
| `$0FF3FC` / `$0FF490` / `$0FF6C5` | -118 | three short islands... |
| `$0FF421` / `$0FF4B5` / `$0FF6EA` | -81 | ...each followed by a return to -81 |
| `$00C083` | 0 | |
| `$00C1D2` / `$00C284` / `$00C328` | -164 / -342 / -506 | the "THANK YOU" text tables |
| `$00C44F` | 0 | |

Cross-checking the same tool against SMB1 reproduces its three known shift
regions, so the method is sound. Two cautions: the tool must report whether
a match was *unique* in its search window (a handful of SMB1 probes returned
implausible deltas from short, non-distinctive patterns), and this map
covers data blocks only -- code addresses inside a shifted region shift with
it.

### 2.4 The shell is already ready for SMBLL

`Games::SMAS::Boot` ports `SMAS_DisplaySMBLLFileSelectWindow`
(`Boot.cpp:2235`), the SMBLL branch of the file-select formatter
(`Boot.h:1175`), and the music-bank upload for game index 1.
`Games::SMAS::Cartridge` already dispatches on `$7FFF00` and has the
`kGameX2SMBLL == 4` case stubbed to bounce back to the title
(`Cartridge.cpp:89`). `Assets::Game::SMBLL` exists in the manifest enum.
Nothing in the shell needs designing; M0 fills in seams that are already
cut.

---

## 3. The first thing to build: the aligner

**`Tools/SmbllAlign/` (Python, alongside the existing probe scripts) is M0's
highest-value deliverable and everything else depends on it.** It does three
jobs:

1. **Resolve and normalise.** Parse `RAM_Map_SMB1.asm`, `RAM_Map_SMBLL.asm`,
   `RAM_Map_SMAS.asm` and `SRAM_Map_SMAS.asm` into a define table; rewrite
   every `!RAM_*` operand to `$xx` / `$xxxx` / `$xxxxxx` according to the
   mnemonic's `.b`/`.w`/`.l` width; anonymise branch and data targets.
2. **Align at routine granularity, not file position.** Anchor on the call
   graph -- start from the two entry points (`SMBLL_InitAndMainLoop_Main`,
   `SMBLL_VBlankRoutine`) and SMB1's, walk `JSR`/`JSL`/jump-table targets in
   parallel, and match callees by position-in-caller plus body similarity.
   This is what fixes the bank `$0F` under-measurement in 2.1 and what turns
   "80% identical" into a usable per-routine work list.
3. **Emit a per-routine report** keyed to the port's own files: for each
   SMBLL routine, its SMB1 counterpart, the similarity, a unified diff of
   the normalised instruction streams, and the `Source/Games/SMB1/*.cpp`
   file that holds the counterpart's translation (the port tags every
   routine with its `CODE_` address, so this mapping is mechanical).

Add a fourth mode, the shift mapper from 2.3, since it shares the parser.

The report is the porting worklist for M1-M4: each entry is either "copy the
SMB1 function unchanged, retarget addresses" or "copy it and apply these N
instruction deltas". Regenerate it after every SMB1 bug fix to find which
SMBLL routines inherited the bug.

---

## 4. Architecture

**`Source/Games/SMBLL/` is its own module -- `Games::SMBLL::Game`, seeded by
copying `Source/Games/SMB1/`'s files and then edited against the aligner's
report.** Decided 2026-09-20 with the user.

Rationale: the disassembly really is two independent copies, and this port's
whole value is that every routine answers to one place in it; each game must
stay independently byte-exact against Mesen; and SMB1 is finished and
verified, so it should not be reopened. The ~20% that differs is spread
across every subsystem, so a templated single engine would put 200+
`if constexpr` blocks *inside* routines, and a shared base class would force
whole-routine overrides anyway (divergences frequently sit mid-routine).

Accepted costs, stated plainly:

- ~700 KB of C++ is duplicated.
- A bug found later in a routine the two games share must be fixed twice.
  Mitigation: the aligner's report tells you exactly which routines are
  identical, so "which SMBLL routines share this SMB1 routine's text?" is
  one command.

What *is* shared, and stays shared:

- All of `Source/Core/` (libSoup) and `Source/Assets/`.
- The graphics/tilemap/music manifest entries (1.1) -- SMBLL reads them at
  SMB1's addresses because the ROM aliases them there.
- Genuinely game-independent helpers currently in
  `Source/Games/SMB1/Constants.h` (`AddWithCarry`, `SubWithBorrow`, the OAM
  and stripe struct bases). Move these to a small `Source/Games/Common/`
  header in M0 and have both modules include it; do **not** move anything
  whose value differs between the games.

---

## 5. Assets

No new graphics. What M0 must add to `AssetManifest.cpp` as `Game::SMBLL`
entries, all found by walking the aligner's data-block list with the shift
map applied:

- The level data: `SMBLL_LevelIDsAndTileset` (`$0EC4A6`), the level-ID
  relative pointer and sprite-list pointer tables (`DATA_0EC4EC` onward,
  `$0EC4F0` / `$0EC537` / `$0EC57E`), and the object and sprite streams
  themselves (the two largest blocks in bank `$0E`, `DATA_0EAD27` ~1,888 B
  and `DATA_0EB4E7` ~1,670 B, plus their neighbours).
- Bank `$0F`'s Map16 tables, stripe images, text stripes, tile-behaviour
  map, palette pool and palette index tables -- SMBLL's counterparts of the
  ten SMB1 entries at `AssetManifest.cpp:109-172`.
- `SMBLL_LevelPreviewStripeImages` (bank `$0E`),
  `SMBLL_TitleScreenMenuCursorStripeImage` (bank `$0F`), and bank `$00`'s
  ending text tables (`DATA_00C12E` onward, the four "THANK YOU" variants,
  and `DATA_00CAFA` at ~2,512 B).

Total spelled-out data in SMBLL's in-cart banks is ~38.6 KB across 405
blocks; expect roughly 20-25 manifest entries, in the same style as SMB1's.
Follow CLAUDE.md's rule: blocks over a few dozen bytes get a manifest entry,
small inline constants get transcribed into C++ and byte-checked against
`rom/`.

---

## 6. Milestones

Coarser than SMB1's M0-M4 because this is editing a translation, not writing
one. Each milestone ends with a Mesen byte-comparison, same as SMB1.

### M0 -- aligner, shift map, assets, skeleton

- `Tools/SmbllAlign/` (section 3) and its report checked in or reproducible.
- The shift map (2.3) validated table-by-table as entries are added.
- Manifest entries (section 5); `RomImporter` extracts them; `AssetStore`
  maps them into the sparse ROM.
- `Source/Games/Common/` factored out of `SMB1/Constants.h`.
- `Source/Games/SMBLL/` created by copying SMB1's 23 files, renamed to
  `Games::SMBLL`, with every ROM address retargeted and every routine that
  the aligner reports as *new* stubbed with a `// TODO M<n>` naming the
  SMBLL routine. It must compile and link.
- `Cartridge` gains an `SMBLL::Game` member, the `kGameX2SMBLL` launch case
  and IRQ dispatch; `Boot::GameMode07/08` already do the rest.
- `Tools/Smb1PlayerProbe` generalised (or copied) to drive either game.

**Done when:** selecting SMBLL in game select and pressing Start reaches
`SMBLL::Game::Init()` and its boot DMAs land byte-exact in VRAM, the way
SMB1's Phase 0 was verified.

### M1 -- title screen, level preview, 1-1's first screen

`Game.cpp`, `GameModes.cpp`, `LevelLoad.cpp`, `LevelGraphics.cpp`,
`LevelText.cpp`, `Layer2.cpp`. The whole-file alignment puts `LevelLoad` and
`Layer2` among the most-identical files, so most of this is address
retargeting; `GameModes` and `LevelGraphics` carry real deltas (the extra
worlds, the different tilesets, SMBLL's own title logo and animated tiles).

**Done when:** the Map16 buffer and the BG1/BG2/BG3 tilemaps for SMBLL 1-1's
first screen are byte-exact against Mesen, as SMB1's M1 was.

### M2 -- 1-1 playable

`Player.cpp`, `Collision.cpp`, `PlayerGraphics.cpp`, `Fireballs.cpp`,
`Blocks.cpp`, `LevelEnd.cpp`. The physics deltas -- Luigi's jump and
traction, the bounce springboard, wind -- live here, which is the reason to
run the compare early rather than at the end.

**Done when:** a scripted-input trace matches the real cartridge in Mesen
over 300+ frames, the way `Tools/Smb1PlayerProbe` plus `compare.py` verified
SMB1's M2f. Run it for **both** characters; Luigi is not a palette swap in
this game.

### M3 -- the sprite engine

`Sprites.cpp`, `SpriteCollision.cpp`, `SpriteGraphics.cpp`,
`SpritesEnemies.cpp`, `SpritesScenery.cpp`, `SpritesBowser.cpp`,
`SpritesEffects.cpp`. These score among the most-identical in the game, so
expect this to be the fastest milestone despite its size -- but the poison
mushroom and the red Piranha Plants are new entries in the dispatch tables,
so diff the **tables** before trusting the handlers.

**Done when:** a sprite-aware trace passes on hardware, as SMB1's M3h did,
and a sweep of all 13 worlds' levels spawns a plausible population (SMB1's
M3c found a real parser bug exactly this way -- see the
`smas_smb1_m3_sprite_engine` note).

### M4 -- worlds 9 and A-D, the ending, pause and save

Bank `$00`'s ending (~2,542 instructions, ~81% shared with SMB1's
`Cutscene.cpp`), `Pause.cpp`, `SMBLL_SaveGame` at `$0090AC`, the
`NoWorld9Flag` unlock path and `LoadWorldAToDOverworldLevelHack`, plus
SMBLL's animated tiles. The SMAS shell's attract demo 1 is SMBLL, so
`Boot::GameMode09` stops bouncing that index and the demo becomes reachable
-- verify it with the probe's `--demo` mode.

**Done when:** SMBLL has no named stubs and the ending, the save and the
world-9/A-D unlocks are verified against the cartridge.

---

## 7. Suggested file layout

Mirror SMB1's exactly, so the aligner's per-file mapping stays one-to-one:

```
Source/Games/Common/Arithmetic.h      (new in M0; AddWithCarry etc.)
Source/Games/SMBLL/Game.h  Game.cpp  Constants.h  RamMap.cpp
                    GameModes.cpp  LevelLoad.cpp  LevelGraphics.cpp
                    LevelText.cpp  Layer2.cpp  LevelEnd.cpp
                    Player.cpp  PlayerGraphics.cpp  Collision.cpp
                    Fireballs.cpp  Blocks.cpp
                    Sprites.cpp  SpriteCollision.cpp  SpriteGraphics.cpp
                    SpritesEnemies.cpp  SpritesScenery.cpp
                    SpritesBowser.cpp  SpritesEffects.cpp
                    Cutscene.cpp   (bank $00's ending)
                    Pause.cpp
```

`CutsceneToad.cpp` has no SMBLL counterpart -- SMBLL's ending is a single
sequence in bank `$00`, not SMB1's seven per-world Toad scenes. Do not
create the file.

---

## 8. Working alongside the open SMB1 defect

`docs/SMB1_RENDERING_PLAN.md` R1 is open: Layer 2's hills break apart during
play, and the remaining suspect is libSoup's compositor (BG2 is sub-screen
only and reaches the picture through colour math; the data side is cleared
by `Smb1PlayerProbe --l2check`, zero failures over a 2,520-frame traversal
of 1-1). Two consequences for this port:

- **SMBLL will inherit it.** Its Layer 2 interpreter is a copy of SMB1's. If
  the hills look wrong in SMBLL M1, check R1 first and re-run `--l2check`
  before suspecting the translation.
- Fixing it is a `Source/Core/` change and will change both games'
  rendering. Land it before M1's Mesen comparison if possible, so M1's
  baseline is taken against a fixed compositor.

---

## 9. Open questions

1. **Does bank `$0D`'s lone `-383` shift at `$0D8D8E` survive scrutiny?** It
   is the only anomaly in an otherwise unshifted bank and smells like a
   short-pattern false match. Verify by hand in M0.
2. **Is `$0FF3FC` / `$0FF490` / `$0FF6C5`'s `-118` real, or three more false
   matches inside the `-81` region?** Same check.
3. **How much of SMBLL's bank `$0F` is genuinely different?** 2.1's 66.5% is
   a floor, not an estimate; the aligner will settle it, and the answer
   sizes M1 and M4.
4. **Two-player and hard mode.** SMB1 needed no new code for these (the
   character swap on death and the `$7FFB00` flags were already in). SMBLL
   has its own `!RAM_SMBLL_Global_InitialNoWorld9` at `$7FFB04` in the same
   save buffer -- audit the hard-mode sites the way SMB1's M3g did rather
   than assuming the same answer.
5. **The retail-glitch CVar** (see the `smas_retail_bug_toggle_idea` note)
   still needs the `Source/UI/` CVar layer, which is its own milestone and
   is neither blocked by nor blocking this plan.
