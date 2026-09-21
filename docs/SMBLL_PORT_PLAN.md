# SMBLL port plan (Super Mario Bros.: The Lost Levels)

Status: **M0 in progress, 2026-09-20.** Done: the tooling
(`Tools/SmbllAlign/`), the shift map, the first asset-manifest entries,
`Games::Common::Arithmetic`, and the `Games::SMBLL::Game` skeleton --
boot path, main loop, VBlank and IRQ -- with `Cartridge` dispatching
`$7FFF00 == 4` to it and `Smb1PlayerProbe --smbll` confirming the boot
DMAs land byte-exact in VRAM. Not done: the rest of the manifest, which
grows per milestone.

**This plan is being reworked around SMB1's new status as a release
candidate.** It was drafted while SMB1 still had an open Layer 2 defect
that was believed to be a `Source/Core/` bug, so several sections are
written to work *around* an unstable reference -- §8 was the clearest
case and has been rewritten already. That premise is gone: SMB1 is
code-complete Phase 0 through M4, byte-exact wherever a compare exists,
and every defect found by playing it is fixed, so `Source/Games/SMB1/`
is now a settled baseline to align and diff against rather than a moving
one. Treat anything in here dated before 2026-09-20 as awaiting that
rework, and re-read it against the current SMB1 sources before acting on
it. The release-candidate rule applies to this game too when its time
comes: SMBLL is not "complete" until people outside the project have
played it.

Written after a measured survey of `SMBLL/` in the disassembly checkout
(see the `disassembly-checkout-location` memory note). SMB1 is faithfully
complete as of 2026-09-19 and a release candidate as of 2026-09-20: the
Layer 2 defect this plan was written alongside turned out to be game code,
not the compositor, and is fixed (see `docs/SMB1_RENDERING_PLAN.md` §R1,
and §8 below for what SMBLL inherits from it).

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
| `$00C000`-`$00E5C4` | The ending sequence (the "THANK YOU" screens). SMB1's bank-`$04` cutscene code relocated by a constant `$1800` -- Toad's per-world scenes included; see 7. |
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
- SMBLL calls into SMB1's bank `$04` at **11 sites, reaching 7 distinct
  routines**, every one annotated "Call to SMB1 function" in the
  disassembly. (An earlier draft of this plan said "exactly twice"; that
  came from grepping for `SMB1_`-prefixed labels, and five of the seven are
  called by bare address.) All seven are already translated:

  | SMB1 routine | sites | port |
  | --- | ---: | --- |
  | `CODE_048596` (one more life, capped at `$7F`) | 4 | `LevelEnd.cpp` |
  | `SMB1_InitializeGradientHDMA_Main` | 2 | `LevelGraphics.cpp` |
  | `SMB1_AdjustUnderwaterHDMAGradient_Main` | 1 | `LevelGraphics.cpp` |
  | `CODE_048000` `ClearTilemapsAfterFadeOut` | 1 | `GameModes.cpp` |
  | `CODE_0480AE` `ClearLayer3Tilemap` | 1 | `Game.cpp` |
  | `CODE_0480EF` `ClearTilemapsForPreview` | 1 | `LevelGraphics.cpp` |
  | `CODE_048163` `WriteSoundRequestsToAPU` | 1 | `Game.cpp` |

  **Duplicate all seven into the SMBLL module rather than calling SMB1's.**
  They are `Games::SMB1::Game` member functions and several act on
  per-game state (the lives counter, the sound mirrors), which in this
  port lives in `Game`'s members rather than in bus WRAM. On hardware the
  `JSL` runs against the one WRAM the one running game owns; in the port
  the faithful equivalent is SMBLL's copy acting on SMBLL's members. Only
  one game runs at a time, so nothing is lost. `Game.cpp`'s comment on
  `CODE_048163` already says "also called by SMBLL".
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

Those whole-bank figures are a **lower bound**, because a whole-bank
sequence diff loses alignment once the two banks' sizes drift. The
routine-level aligner in section 3 now supersedes them. Its answer, over
the 910 routines and 22,820 instructions SMBLL has in-cart:

| | routines | instructions | share |
| --- | ---: | ---: | ---: |
| identical (normalised text matches exactly) | 525 | 7,804 | 34.2% |
| near (>=90%) | 94 | 5,213 | 22.8% |
| diverged (60-90%) | 178 | 7,361 | 32.3% |
| rewritten (counterpart found, little survives) | 27 | 888 | 3.9% |
| new (no counterpart at all) | 86 | 1,554 | 6.8% |

**18,942 of 22,820 instructions -- 83.0% -- are verbatim identical to a line
the port has already translated in `Source/Games/SMB1/`.** Only 1,554
instructions, 6.8%, have no SMB1 counterpart and must be translated from
the disassembly the long way.

Per port file, which is how the work actually divides (`verbatim` =
instructions already translated, `to edit` = the rest):

| port file (SMB1 side) | instrs | verbatim | % | to edit |
| --- | ---: | ---: | ---: | ---: |
| `CutsceneToad.cpp` | 1,748 | 1,432 | 82% | 316 |
| `SpritesScenery.cpp` | 2,393 | 2,158 | 90% | 235 |
| `LevelLoad.cpp` | 1,938 | 1,712 | 88% | 226 |
| `Cutscene.cpp` | 1,847 | 1,627 | 88% | 220 |
| `LevelGraphics.cpp` | 1,969 | 1,760 | 89% | 209 |
| `GameModes.cpp` | 1,452 | 1,252 | 86% | 200 |
| `SpriteGraphics.cpp` | 1,093 | 897 | 82% | 196 |
| `Pause.cpp` | 720 | 561 | 78% | 159 |
| `Sprites.cpp` | 1,078 | 965 | 90% | 113 |
| `Player.cpp` | 1,727 | 1,617 | 94% | 110 |
| `Collision.cpp` | 592 | 491 | 83% | 101 |
| `SpritesBowser.cpp` | 938 | 845 | 90% | 93 |
| `Blocks.cpp` | 937 | 852 | 91% | 85 |
| `SpritesEnemies.cpp` | 1,212 | 1,132 | 93% | 80 |
| `SpriteCollision.cpp` | 1,091 | 1,013 | 93% | 78 |
| `LevelText.cpp` | 512 | 453 | 88% | 59 |
| `Layer2.cpp` | 1,756 | 1,703 | 97% | 53 |
| `Game.cpp` | 757 | 706 | 93% | 51 |
| `LevelEnd.cpp` | 352 | 310 | 88% | 42 |
| `SpritesEffects.cpp` | 325 | 284 | 87% | 41 |
| `PlayerGraphics.cpp` | 516 | 479 | 93% | 37 |
| `Fireballs.cpp` | 452 | 432 | 96% | 20 |
| (no SMB1 counterpart) | 1,554 | 0 | 0% | 1,554 |

Regenerate this table with `py -3.13 Tools/SmbllAlign/align.py` whenever
`Source/Games/SMB1/` changes.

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
`smas_smb1_m2_level_engine` memory note), and a table transcribed from the
wrong address produces plausible-looking garbage. `Tools/SmbllAlign/
shiftmap.py` signature-searches every literal `DATA_*` block against
`rom/Super Mario All-Stars (USA).sfc`: **317 of 317 blocks located, 316 of
them with a unique signature**, giving the whole map before a line is
ported.

| From | To | Delta |
| --- | --- | --- |
| `$00C083` | `$00E263` | 0 |
| `$0D88B1` | `$0DFE21` | 0 |
| `$0E83D8` | `$0EF3EF` | 0 |
| `$0F8256` | `$0FE475` | 0 |
| `$0FEADE` | `$0FEAF2` | **-75** (`-$4B`) |
| `$0FEB8C` | `$0FFC82` | **-81** (`-$51`) |

So banks `$0D` and `$0E` are unshifted throughout, bank `$00`'s ending is
unshifted, and bank `$0F`'s tail carries the same `-$4B`/`-$51` pair SMB1's
bank `$05` does. Running the tool with `--game SMB1` reproduces SMB1's three
known regions (`-13` from `$038B19`, `-8` at `$03BF8F`, `-75`/`-81` in bank
`$05`), which is how the method was validated.

**The uniqueness check is not optional, and this is the evidence.** A first
pass without it reported four shift regions that do not exist: a `-383` in
bank `$0D` and `-164`/`-342`/`-506` in bank `$00`. All four were short or
repetitive signatures matching the wrong copy of themselves -- bank `$00`'s
are the four near-identical "THANK YOU" text tables. The probe now widens a
signature when it is ambiguous, and reports what stays ambiguous rather
than inventing a delta. One SMBLL table still does: `DATA_0D8D8E` is ten
bytes of text that occur ten times in the ROM (`shiftmap.py --at 0D8D8E`
lists every occurrence).

This map covers data blocks only; code inside a shifted region shifts with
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

## 3. The aligner -- **built, 2026-09-20**

`Tools/SmbllAlign/` exists; see its `README.md`. It is M0's highest-value
deliverable and the rest of the plan reads off it.

- `asmlib.py` reads a `Routine_Macros_*.asm` into normalised routines:
  **evaluates the build conditionals** (so PAL and Japanese arms never enter
  the comparison, and the two opposite-sense `!ROM_SMAS_U` rules come out
  right without a special case), **resolves the RAM defines** to addresses
  at the operand's `.b`/`.w`/`.l` width, and anonymises branch and data
  targets.
- `align.py` matches SMBLL routines to SMB1 routines and reports the
  per-routine diff and the per-file work list, keyed to the
  `Source/Games/SMB1/*.cpp` that already holds each counterpart.
- `shiftmap.py` is 2.3.

Matching runs five passes to a fixpoint, because a call-graph walk alone
cannot work here: SMBLL names only two of the routines SMB1 names, so there
is almost nothing to anchor on. Greedy body similarity finds the big
distinctive routines first; the call graph and address-order neighbourhood
then propagate outwards from those into the short routines that similarity
alone cannot score.

**The check that matters is not the matcher's own score.** Both games lay
routines out in ROM order, so a correct match set is mostly monotonic, and
`align.py` reports that independently:

```
SMBLL $00 -> SMB1 $04: 62/62 pairs (commonest low-word delta $1800 x61)
  order inversions: 0 of 61
SMBLL $0D -> SMB1 $03: 542/544 pairs    order inversions: 2 of 541
SMBLL $0E -> SMB1 $04: 52/54 pairs      order inversions: 0 of 51
SMBLL $0F -> SMB1 $05: 160/163 pairs    order inversions: 3 of 159
```

Sixty-one of the sixty-two bank-`$00` pairs sharing a single address delta
is what a relocated copy looks like, and it is independent confirmation
that the matching is right.

Usage: `align.py` for the summary, `--file Player.cpp` for one file's work
list, `--diff 0DB52F` for one routine's instruction diff. Regenerate after
every SMB1 bug fix: any SMBLL routine whose counterpart is the fixed
routine and whose class is `identical` or `near` inherited the same bug.
That is the answer to section 4's one real cost.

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

**The manifest grows per milestone, not all at once.** That was the plan's
first instinct and it is wrong: until a routine is ported, there is nothing
to check an entry's address and size against, so enumerating twenty-five
entries up front produces guesses. SMB1's manifest was built the same way,
one milestone at a time, each entry located by signature.

Four entries are in as of M0, every address produced by `shiftmap.py`
rather than taken from a label:

| entry | address | why now |
| --- | --- | --- |
| `SMBLL_GFX_BG_HillsAndTrees` | `$10A000` | the boot DMA reads straight through it |
| `SMBLL_WorldLevelIndexTable` | `$0FE06D` | `CODE_0E8000` reads it |
| `SMBLL_StripeImagePointers` | `$0FF340` (-`$51`) | the VBlank indexes it |
| `SMBLL_StripeImages` | `$0FF384` (-`$51`) | the VBlank uploads from it |

The hills/trees entry is the one worth remembering: its *content* is SMB1's
and is already mapped at `$06A000`, but SMBLL's boot DMA reads one
contiguous `$4000`-byte run from `$108000`, straight through SMBLL's copy,
so the bytes have to exist at SMBLL's address too. Leaving the hole made
the sparse ROM feed `$FF` into VRAM `$2000-$2FFF`, and only the probe's
checksum caught it. **Expect more of these**: any DMA whose length spans
more than one manifest entry needs the whole run mapped.

Two independent confirmations of the shift map fell out of adding these:
the extracted `SMBLL_StripeImagePointers` bytes read `$F64E`, which is
exactly the disassembly's `DATA_0FF69F` minus `$51`; and
`SMBLL_WorldLevelIndexTable` came out as thirteen worlds x 4 entries,
matching `DATA_0FE06D` row for row.

### What the later milestones will need

No new graphics at all (1.1). Everything below is data, found by walking
the aligner's data-block list with the shift map applied:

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

`align.py --tables` prints the SMB1 -> SMBLL table correspondence with a
vote count and finds about half of them; the rest reach their table through
a pointer built in scratch RAM, so no instruction names it and there is
nothing for the tool to match. `align.py --refs <routine>` is the one to
use while editing: it lists every label reference in a matched routine,
both sides side by side.

---

## 6. Milestones

Coarser than SMB1's M0-M4 because this is editing a translation, not writing
one. Each milestone ends with a Mesen byte-comparison, same as SMB1.

### M0 -- aligner, shift map, assets, skeleton

- ~~`Tools/SmbllAlign/` (section 3) and its report~~ **done 2026-09-20**;
  `report.md`/`report.json` are gitignored and regenerate in ~3 s.
- ~~The shift map (2.3)~~ **done 2026-09-20**; spot-check each table against
  it as manifest entries are added, and settle open questions 1-2.
- ~~`Source/Games/Common/` factored out of `SMB1/Constants.h`~~ **done**;
  `AddWithCarry`/`SubWithBorrow` only. Nothing else from that file moves:
  every address and ID in it is one game's.
- ~~`Source/Games/SMBLL/`~~ **skeleton done 2026-09-20**: `Game.h`,
  `Game.cpp`, `Constants.h`, with `SMASSMBLLReset`, `CODE_0E8000`, the
  main loop, `SMBLL_VBlankRoutine` and `SMBLL_IRQRoutine` translated and
  every game-mode leaf stubbed `// TODO M<n>`.
- ~~`Cartridge` gains an `SMBLL::Game` member, the `kGameX2SMBLL` launch
  case and IRQ dispatch~~ **done**; `DebugLaunchSMB1` generalised to
  `DebugLaunchGame` so SMBLL gets the same headless entry point.
- ~~`Tools/Smb1PlayerProbe` generalised to drive either game~~ **done**
  for the boot path: `--smbll` boots the cart into SMBLL and checksums the
  VRAM windows. It will need the state columns when M1 starts.
- **Still open:** the rest of the asset manifest. Four entries are in (see
  section 5); the remainder grows per milestone.

**Not done the way this plan first described it, deliberately.** The
original M0 said to copy SMB1's 23 files, rename them, and retarget every
address up front. That would put ~700 KB of C++ in the tree that claims to
be SMBLL while still reading SMB1's addresses, and it buys nothing:
`align.py` already says which SMB1 function to copy, so copying a file at
the moment its milestone starts is just as cheap and never leaves untrue
code behind. SMB1's own Phase 0 was scoped the same way.

**Done when:** selecting SMBLL in game select and pressing Start reaches
`SMBLL::Game::Init()` and its boot DMAs land byte-exact in VRAM, the way
SMB1's Phase 0 was verified. **Met 2026-09-20:** `Smb1PlayerProbe --smbll`
checksums the four VRAM windows the boot path fills -- the FG+logo run,
the Layer 3 tiles, the sprite tiles, and `CODE_0480AE`'s fill of the BG3
tilemap with tile `$0028` -- and all four match the ROM byte for byte.
SMB1's 300-frame M2f trace is byte-identical before and after, checked
against a stashed baseline build.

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
                    Cutscene.cpp  CutsceneToad.cpp   (both from bank $00)
                    Pause.cpp
```

**`CutsceneToad.cpp` does get an SMBLL counterpart**, contrary to what a
reading of the bank layout suggests. SMBLL's ending in bank `$00` is SMB1's
bank-`$04` cutscene code relocated by a constant `$1800`, Toad scenes
included: SMB1's `CODE_04EE26` -- the seven per-world scenes Toad puts on,
which CLAUDE.md records as its own day's work -- is SMBLL's `CODE_00D626`,
and the aligner scores them **byte-identical**. `CODE_04FA7B`'s four-state
bag is identical too; `CODE_04FBA4`'s init is 0.97. At 82% verbatim it is
one of the cheapest files in the game to port, not an absent one.

---

## 8. What SMBLL inherits from SMB1's Layer 2 defect (now fixed)

This section was written while `docs/SMB1_RENDERING_PLAN.md` §R1 was open
and the suspect was libSoup's compositor. It was not the compositor: the
column trigger's `SBC #$20` ran with the carry clear where the ROM's
`CMP #$20` leaves it set, draining `$073D` by 33 pixels per column build
instead of 32, and the error is cumulative. Fixed 2026-09-20. What carries
over to this port:

- **Carry the fix into SMBLL's own translation.** `Games::SMBLL` is a
  separate module, so it gets its own copy of the column trigger: when
  M1 translates it, make sure the `CMP`/`SBC` carry matches
  `TriggerColumnPipeline` in `Source/Games/SMB1/Player.cpp` rather than
  the literal `SBC` the listing suggests.
- **Do not trust `--l2check`-style content matching.** It passed this
  defect five separate times because it matched emitted columns against a
  table of every Map16 column, and Layer 2 is full of duplicates. Checks
  must be positional, and `SOUP_L2_EMIT=1` watching the producer is the
  instrument to reach for first -- scripted runs barely scroll, so no
  VRAM-side check can see the defect at all.

---

## 9. Open questions

*Questions 1-3 of the original draft are answered: the `-383` and `-118`
"shift regions" were false matches (2.3), and the aligner settled bank
`$0F` (2.1). What is left:*

1. **The seven cross-bank matches `align.py` prints.** Each is either a
   false match or a routine that genuinely moved banks. Two look real on
   their face -- SMBLL's joypad poll (`CODE_0D96A8` against
   `SMB1_PollJoypadInputs_Main` in bank `$05`) and its pause check
   (`CODE_0FD94F` against `CODE_038555` in bank `$03`, similarity 0.85).
   Settle each with `align.py --diff` in M0.
2. **`DATA_0D8D8E`.** Ten bytes of text occurring ten times in the ROM, the
   one table `shiftmap.py` cannot place. It sits inside an otherwise
   unshifted bank, so the likely answer is delta 0, but confirm it before
   transcribing anything near it.
3. **The 87 routines with no SMB1 counterpart** (1,571 instructions) are
   the whole of SMBLL's genuinely new code. Read them early -- they are
   where the poison mushroom, the wind and the world 9/A-D machinery
   live, and they decide how much of M2 and M4 is real work.
4. **Two-player and hard mode.** SMB1 needed no new code for these (the
   character swap on death and the `$7FFB00` flags were already in). SMBLL
   has its own `!RAM_SMBLL_Global_InitialNoWorld9` at `$7FFB04` in the same
   save buffer -- audit the hard-mode sites the way SMB1's M3g did rather
   than assuming the same answer.
5. **The retail-glitch CVar** (see the `smas_retail_bug_toggle_idea` note)
   still needs the `Source/UI/` CVar layer, which is its own milestone and
   is neither blocked by nor blocking this plan.
