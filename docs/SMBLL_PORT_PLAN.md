# SMBLL port plan (Super Mario Bros.: The Lost Levels)

Status: **M0 done and audited; M1 in progress -- title screen and the
column pipeline done, `LevelGraphics`/`LevelText`/`Layer2` left. Second
revision, 2026-09-20, with M1 notes added 2026-09-21.**

The first revision was written on the morning of 2026-09-20, while SMB1
was "faithfully complete" on paper but had not yet been played. It then
was, and nineteen defects came out of one day: one in libSoup, one in
`Cartridge`, and seventeen in SMB1's own game code
(`docs/SMB1_RENDERING_PLAN.md` §R1-§R7.13). **That changes this plan more
than anything on the SMBLL side has**, because the porting method here is
*copy the SMB1 file and edit it* -- so what gets copied, and which
routines were wrong when, is now load-bearing. Section 6 is new and is
the heart of this revision; sections 7 (verification) and 10 (open
questions) are substantially rewritten; the survey in 1-5 stands as
measured and is refreshed against the finished SMB1.

SMB1 is a **release candidate** as of 2026-09-20, not "complete" -- the
faithful port is code-complete Phase 0 through M4 and byte-exact wherever
a compare exists, but that word is held until people other than the
author have played it. **The same rule applies here**: SMBLL is not
complete when its stubs are gone, and 6.4 is why.

Done in M0: the tooling (`Tools/SmbllAlign/`), the shift map, four
asset-manifest entries, `Games::Common::Arithmetic`, and the
`Games::SMBLL::Game` skeleton -- boot path, main loop, VBlank and IRQ --
with `Cartridge` dispatching `$7FFF00 == 4` to it and
`Smb1PlayerProbe --smbll` confirming the boot DMAs land byte-exact in
VRAM. Eight game-mode leaves are stubbed `// TODO M<n>`; the manifest
grows per milestone.

Written after a measured survey of `SMBLL/` in the disassembly checkout
(see the `disassembly-checkout-location` memory note).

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
| `$00C000`-`$00E5C4` | The ending sequence (the "THANK YOU" screens). SMB1's bank-`$04` cutscene code relocated by a constant `$1800` -- Toad's per-world scenes included; see 9. |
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

  One of the seven, `SMB1_InitializeGradientHDMA_Main`, was **fixed on
  2026-09-20** (§R5: the HDMA was armed on window 1's edge registers where
  the ROM uses window 2's, so the colour window was empty and `CGWSEL $10`
  suppressed colour math over the whole screen -- the water levels had no
  background gradient). Duplicate the fixed version; see 6.1.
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

### 2.1 SMBLL is a modified *copy* of SMB1's engine, ~83% instruction-identical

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
routine-level aligner in section 3 supersedes them. Its answer, re-run
2026-09-20 against the finished SMB1, over the 910 routines and 22,820
instructions SMBLL has in-cart:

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
| `SpritesScenery.cpp` | 2,475 | 2,238 | 90% | 237 |
| `LevelLoad.cpp` | 1,938 | 1,712 | 88% | 226 |
| `Cutscene.cpp` | 1,847 | 1,627 | 88% | 220 |
| `LevelGraphics.cpp` | 1,969 | 1,760 | 89% | 209 |
| `GameModes.cpp` | 1,564 | 1,356 | 87% | 208 |
| `SpriteGraphics.cpp` | 1,150 | 942 | 82% | 208 |
| `Pause.cpp` | 720 | 561 | 78% | 159 |
| `Player.cpp` | 1,833 | 1,714 | 94% | 119 |
| `Sprites.cpp` | 1,078 | 965 | 90% | 113 |
| `Collision.cpp` | 592 | 491 | 83% | 101 |
| `SpritesBowser.cpp` | 938 | 845 | 90% | 93 |
| `Blocks.cpp` | 937 | 852 | 91% | 85 |
| `SpritesEnemies.cpp` | 1,245 | 1,163 | 93% | 82 |
| `SpriteCollision.cpp` | 1,091 | 1,013 | 93% | 78 |
| `LevelText.cpp` | 512 | 453 | 88% | 59 |
| `PlayerGraphics.cpp` | 652 | 599 | 92% | 53 |
| `Layer2.cpp` | 1,756 | 1,703 | 97% | 53 |
| `Game.cpp` | 757 | 706 | 93% | 51 |
| `LevelEnd.cpp` | 352 | 310 | 88% | 42 |
| `SpritesEffects.cpp` | 325 | 284 | 87% | 41 |
| `Fireballs.cpp` | 452 | 432 | 96% | 20 |
| (no SMB1 counterpart) | 1,554 | 0 | 0% | 1,554 |

Regenerate this table with `py -3.13 Tools/SmbllAlign/align.py` whenever
`Source/Games/SMB1/` changes. The per-file column is derived from where
each SMB1 label appears in the port, so it moves when SMB1's files do --
between the first revision and this one, the bug fixes shifted about 400
instructions between files without changing a single SMBLL measurement.
Some routines list two to four files; treat the column as a pointer, not
an assignment.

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

That last sentence has a second payoff, new in this revision: it means the
**Mesen-side Lua trace scripts carry over almost unchanged.**
`smb1_player_probe.lua` reads WRAM by address, so its column list is
already right for SMBLL; only the entry conditions (which bank is
executing, which game-mode values count as "in a level") need retargeting.
See 7.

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

`Games::SMAS::Boot` ports `SMAS_DisplaySMBLLFileSelectWindow`, the SMBLL
branch of the file-select formatter, and the music-bank upload for game
index 1. `Games::SMAS::Cartridge` dispatches `kGameX2SMBLL == 4` to
`SMBLL::Game` for both `RunFrame` and the IRQ
(`Cartridge.cpp:47`/`:87`/`:108`), re-`emplace`s the module on every launch
(`Cartridge.cpp:113` -- see 6.3 item 12 for why that matters), and exposes
`DebugLaunchSMBLL`. `Assets::Game::SMBLL` exists in the manifest enum.
Nothing in the shell needs designing.

---

## 3. The aligner

`Tools/SmbllAlign/` exists; see its `README.md`. It was M0's
highest-value deliverable and the rest of the plan reads off it.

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
SMBLL $0F -> SMB1 $05: 161/164 pairs    order inversions: 3 of 160
```

Sixty-one of the sixty-two bank-`$00` pairs sharing a single address delta
is what a relocated copy looks like, and it is independent confirmation
that the matching is right.

Usage: `align.py` for the summary, `--file Player.cpp` for one file's work
list, `--diff 0DB52F` for one routine's instruction diff, `--refs
<routine>` for both sides' label references while editing, and `--tables`
for the SMB1 -> SMBLL table correspondence (it finds about half of them;
the rest reach their table through a pointer built in scratch RAM, so no
instruction names it and there is nothing for the tool to match).

**One query this revision leans on**, answering "which SMBLL routine
inherits this SMB1 routine, and how far has it drifted?":

```
py -3.13 -c "import json,sys; d=json.load(open('Tools/SmbllAlign/report.json')); \
  [print(r['smbll'], r['class'], r['similarity'], r['smb1']) \
   for r in d if r['smb1'] and sys.argv[1] in r['smb1']]" CODE_03EA6F
```

`report.json` is one record per SMBLL routine: `smbll`, `smb1`, `class`,
`similarity`, `same_instrs`/`instrs`, `port_files`. The matcher pairs 824
distinct SMB1 routines; an SMB1 label with no row is one SMBLL inlined,
merged, or that the matcher gave to a neighbour -- look it up from the
SMBLL side with `--diff` rather than concluding SMBLL lacks it.

**Regenerate after every SMB1 change.** That is not housekeeping: section 6
is entirely about the consequences of not doing it.

---

## 4. Architecture

**`Source/Games/SMBLL/` is its own module -- `Games::SMBLL::Game`, seeded by
copying `Source/Games/SMB1/`'s files and then edited against the aligner's
report.** Decided 2026-09-20 with the user.

Rationale: the disassembly really is two independent copies, and this port's
whole value is that every routine answers to one place in it; each game must
stay independently byte-exact against Mesen; and SMB1 is a settled baseline,
so it should not be reopened. The ~17% that differs is spread across every
subsystem, so a templated single engine would put 200+ `if constexpr` blocks
*inside* routines, and a shared base class would force whole-routine
overrides anyway (divergences frequently sit mid-routine).

Accepted costs, stated plainly:

- ~700 KB of C++ is duplicated.
- A bug found later in a routine the two games share must be fixed twice.
  Mitigation: the aligner's report tells you exactly which routines are
  identical, so "which SMBLL routines share this SMB1 routine's text?" is
  one command (section 3).

That second cost is no longer hypothetical. Nineteen bugs were found in
SMB1 *after* it was declared complete, and section 6 is what that means in
practice.

What *is* shared, and stays shared:

- All of `Source/Core/` (libSoup) and `Source/Assets/`.
- The graphics/tilemap/music manifest entries (1.1) -- SMBLL reads them at
  SMB1's addresses because the ROM aliases them there.
- `Source/Games/Common/Arithmetic.h` (`AddWithCarry`, `SubWithBorrow`).
  Nothing else from `SMB1/Constants.h` moves: every address and ID in it is
  one game's.

---

## 5. Assets

**The manifest grows per milestone, not all at once.** That was the plan's
first instinct and it is wrong: until a routine is ported, there is nothing
to check an entry's address and size against, so enumerating twenty-five
entries up front produces guesses. SMB1's manifest was built the same way,
one milestone at a time, each entry located by signature.

Four entries are in as of M0 (`AssetManifest.cpp:271-283`), every address
produced by `shiftmap.py` rather than taken from a label:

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

---

## 6. Porting against a *fixed* SMB1

New in this revision, and the reason for it. SMB1 was declared faithfully
complete on 2026-09-19 and then, on 2026-09-20, nineteen defects were found
by playing the Release build. Seventeen are in SMB1's own game code. The
porting method here is to copy an SMB1 file and edit it, so **which copy,
and which routines were wrong, decides whether SMBLL starts out with
seventeen known bugs.**

### 6.1 Seed every file from today's `Source/Games/SMB1/`, never from the listing

The rule, stated once:

> When M*n* starts on a file, take the SMB1 file fresh from `main`, copy
> it, and edit it against `align.py --file <name>.cpp`. Never re-translate
> a routine from the disassembly because "the listing is the source of
> truth" -- for these seventeen routines the listing is exactly what
> produced the bug, and the port's version is the corrected reading.

Three of the nineteen fixes are outside SMB1's module and SMBLL **already
has them**, because they are shared code:

- **libSoup, `PPU::DecodeSprite`** (§R2): OAM byte 3's name bit was folded
  into the tile number *and* used to select the name table, applying the
  second table's `$1000`-word offset twice. Single root cause of the
  garbled pause menu, score popups, coin sparkle, bumped block and flagpole
  Mario. `Source/Core/` is shared, so SMBLL never sees it.
- **`Cartridge`'s IRQ handler registration** (§R2 item 5): `Boot`'s
  constructor points `Soup::IRQ` at itself, so the dispatcher's
  `SetHandler` had to move to the end of `ConstructShell()`. Shared.
- **Per-launch module reconstruction** (§R7.4): `Game`'s C++ members *are*
  the game's WRAM, and the shell's `GameMode08` wipe only reaches
  `Soup::Bus`, so a long-lived module inherits the previous playthrough's
  RAM -- a stale warp-zone flag is exactly how a 1-1 pipe ends up loading
  3-1. `smbll_` is already a `std::optional` re-`emplace`d per launch
  (`Cartridge.cpp:113`). **Keep it that way** -- if SMBLL ever grows a
  restart path that does not go through `Cartridge`, this defect comes
  straight back.

One of the seven cross-game calls in 1.1 was also fixed:
`SMB1_InitializeGradientHDMA_Main` (§R5). Duplicate the *fixed* version
into SMBLL, per 1.1's rule.

**One SMB1 defect is still open and SMBLL will inherit it**: the
level-preview screen's enemy sprites are drawn into OAM correctly and then
cleared before the screen is shown, narrowed to a `ResetSpriteOAM` running
afterwards (`SOUP_SMB1_PREVIEW=1` logs it). SMBLL's preview is the same
code -- `SMB1_DrawLevelPreviewSprites` -> `CODE_0DF85F`, *identical*. If
M1's preview shows no enemies, that is this, not a translation error.

### 6.2 Which SMBLL routine inherits which fix

Every 2026-09-20 fix in SMB1 game code, with the SMBLL routine the aligner
pairs it to. **The class column is the whole point**: `identical` means the
copy carries the fix for free; `near`/`diverged` means M*n* will be
hand-editing the very routine that was wrong, so re-check the fix survived
the edit.

| SMB1 fix | SMB1 routine | SMBLL | class |
| --- | --- | --- | --- |
| §R1 hills: `SBC #$20` with carry clear | `CODE_03AE2C` | `CODE_0DAC52` | diverged 0.90 |
| §R1 the column emitter | `CODE_049B35` | `CODE_0E9970` | near 0.90 |
| §R2 Layer 3's clouds into BG1's tilemap (no `RTS`) | `CODE_048C77` | `CODE_0E8706` | **identical** |
| §R2 goal dispatch shifted by one | `CODE_03D883` | `CODE_0DD772` | **identical** |
| §R2 flagpole stall: `LSR` shifts A, not the facing | `SMB1_PlayerPhysics03_ClimbingVine` | `CODE_0DB197` | **identical** |
| §R3 power-up drawn 64 OAM entries low | `CODE_03FF96` | `CODE_0DFFAC` | diverged 0.72 |
| §R6 power-up ghost: missing `JMP` on both exits | `CODE_03ED03` | `CODE_0DEC50` | diverged 0.83 |
| §R6 the `JMP`'s target | `CODE_03F2AF` | `CODE_0DF29F` | **identical** |
| §R7.1 hide base rebuilt from the index table | `CODE_03F313` | `CODE_0DF303` | diverged 0.73 |
| §R7.1 the `$F9 -> $F0` guard writes back | `CODE_03F2FF` | `CODE_0DF2EF` | **identical** |
| §R7.2 `$03CE` is the forced pose, still live in A | `CODE_05CBE5` | `CODE_0FD2CD` | **identical** |
| §R7.5 the RAM wipe bounds page 7 only | `CODE_039F3E` | `CODE_0FF784` | diverged 0.82 |
| §R7.6 the Hammer Bro's first-hammer table | `SMB1_NorSpr005_HammerBro_Initialization` | `CODE_0DC5A1` | diverged 0.82 |
| §R7.7 shells through the floor (`JSR`, not `JMP`) | `SMB1_HandleNormalSpriteLevelCollision` | `CODE_0DE68D` | diverged 0.88 |
| §R7.7 the snap to the tile top | `CODE_03E8CA` | `CODE_0DE836` | **identical** |
| §R7.7 the wrong callee | `CODE_03E851` | `CODE_0DE7BE` | diverged 0.89 |
| §R7.9 the hitbox clamp's sign test | `CODE_03EA6F` | `CODE_0DE9EB` | **identical** |
| §R7.10 Bowser's fire drift direction | `CODE_05CCB1` | `CODE_0FD399` | **identical** |
| §R7.12/13 muzzle smoke: side and ninth bit | `CODE_03C202` | `CODE_0DBFED` | diverged 0.88 |
| holes punched through Layer 2's cave BG | `CODE_058000` | `CODE_0F8000` | diverged 0.83 |
| the preview's player head | `SMB1_DrawLevelPreviewSprites` | `CODE_0DF85F` | **identical** |
| the preview's sprite rows | `CODE_03F922` | `CODE_0DF920` | diverged 0.88 |
| the player's tile rows | `CODE_03F710` | `CODE_0DF700` | diverged 0.87 |

Ten `identical`, one `near`, twelve `diverged`. Regenerate this table after
any further SMB1 change; it is one query per row (section 3).

Note `CODE_039F3E -> CODE_0FF784`: **SMBLL's level-load RAM wipe is in bank
`$0F`**, not `$0D`. It is one of seven cross-bank relocations (10, settled
question 1) and it is the routine whose misreading caused four separate
SMB1 symptoms. Read §R7.5 before touching it.

### 6.3 The recurring mistake shapes

Seventeen bugs in one day is a sample, and the sample has a shape. Each of
these is a real SMB1 defect; each will recur in the ~17% of SMBLL that gets
hand-edited, and the `diverged` rows above are where to expect them.
**Run this list against every routine you edit.**

1. **Fall-through is not `RTS`.** `CODE_048C77` has no `RTS` and falls into
   `CODE_048C85`; `CODE_03E814`'s Spiny branch falls into `CODE_03E83C`'s
   `JSR CODE_03E8CA`. Read the bytes that physically follow the last
   instruction, not the next label.
2. **The accumulator's width at a load.** `LDA $0EB5` under `REP #$20` is a
   *sixteen-bit* read of `$0EB5/$0EB6` -- the whole §R7.13 wrong turn.
   `$0EEC` is 16-bit for the same reason. Check the `REP`/`SEP` state; a
   three-byte immediate nearby is the proof.
3. **A value still live in A across a branch.** `CODE_03F7C1` is
   `LDA $03CE / BNE`, and the target's `STA Player_CurrentPose` consumes
   that same A. Branching on a value and discarding it threw away every
   forced pose in the game.
4. **The carry on entry to `ADC`/`SBC`.** `CODE_03AE2C`'s `SBC #$20` runs
   after a `CMP` that always leaves carry set -- one pixel per column
   build, and it accumulates into a blank band every ~1024 pixels
   travelled. `CODE_03DC03`'s `CPY` is load-bearing the same way.
5. **Sprite OAM indices are relative to entry `$40`** (`kSpriteOAMBase`,
   per `CODE_03FF96`). And a hide base must be *rebuilt* from
   `SpriteOAMIndexTable` the way `CODE_03F313` does, not reused from the
   caller's Y.
6. **X's ninth bit comes from the post-camera high byte** (`$E5`/`$E6`
   after `SBC $42`), never from the level-space page. libSoup sign-extends
   a 9-bit OBJ X, so getting this wrong parks the tile at `screenX - 256`.
7. **A table read one past its end is reachable, and is the cartridge's own
   behaviour.** `DATA_039FB1` is eight bytes and index `$08` is reachable;
   the ROM reads `DATA_039FB9`'s first byte. Reproduce the overrun. Do not
   clamp it.
8. **A block wipe no label search can see.** `CODE_039F3E`'s bound covers
   page 7 *alone*, because Y is never reloaded per page. "Nothing in the
   disassembly writes this address" says nothing about whether a wipe
   clears it -- and a bound set up outside the outer loop applies to one
   iteration only.
9. **Sign tests in the hitbox clamp.** `CODE_03EA6F` zeroes the right edge
   when it is *negative*. Inverted, it leaves boxes 220 pixels wide that
   kill the player from offscreen.
10. **Which of two similar tables.** The Hammer Bro's init writes
    `DATA_03C6EB` (`$80`/`$50`), not `DATA_03CE5D`'s throw delay
    (`$30`/`$1C`).
11. **A dispatch table shifted by one, or one entry short.** The goal
    object's, with `CODE_03D883` missing, so `$0746` never reached 5 and no
    level could end. **Diff the tables before trusting the handlers** --
    SMBLL adds the poison mushroom and the red Piranha Plants, so its
    tables genuinely differ and the diff is not optional.
12. **State that outlives a launch.** `Game`'s members are WRAM; only
    reconstructing the module clears them.

Two method notes worth carrying over verbatim:

- **"Nothing writes this address" is a fact about stores.** It says nothing
  about what the *load* reads. Before calling anything retail, check the
  accumulator width at the load, and prefer the user's description of the
  original's behaviour over a derivation from the listing -- that is what
  broke §R7.13 open after it had been written up as a retail glitch twice.
- **A content-matching check can pass a positional bug forever.**
  `--l2check` cleared the hills defect five separate times by matching
  emitted columns against a table of *every* Map16 column; Layer 2 is full
  of duplicates, so a column in the wrong place matched something
  legitimate. Checks must be positional. `SOUP_L2_EMIT=1`, watching the
  producer directly, is the instrument to reach for first -- the scripted
  runs scroll almost nowhere (22 emits over 3,000 frames), so no VRAM-side
  check could have caught it at all.

### 6.4 Play the build at the end of every milestone

The single biggest lesson of 2026-09-19/20: **SMB1 passed every automated
compare it had and still had seventeen bugs, because the compares had never
been aimed at them.** §R0.1 is blunt about it -- all four graphics compares
had only ever run at one frame of one level, on the one script whose entire
720-frame sprite population is a single Goomba.

So each milestone below ends with *two* gates, not one: the Mesen
byte-comparison it already had, and a session actually playing the Release
build through the content that milestone unlocked. Do not defer the second
to the end of the port. And, per the status line, SMBLL reaches "release
candidate" when its stubs are gone and both gates pass -- not "complete",
which waits on players outside the project.

---

## 7. Verification: what already exists, and what SMBLL needs

`Tools/Smb1PlayerProbe` grew a great deal during SMB1's M2-M4 and the bug
hunt, and almost all of it is reusable. Its README is the reference; this
is the map from SMBLL milestone to instrument.

Already generalised to SMBLL:

- `--smbll` boots the cart into SMBLL and checksums the four VRAM windows
  the boot path fills. This is M0's gate and it passes.
- `Cartridge::DebugLaunchGame` / `DebugLaunchSMBLL` -- the headless entry
  point, already game-agnostic.

Reusable once the probe's state columns take a game selector:

| instrument | what it is | SMBLL milestone |
| --- | --- | --- |
| `--world`/`--level` sweep | spawn a level and dump its sprite population | M1, M3 |
| `--entry` | the level-entry phase trace | M1 |
| `--l2check`, `l2_model.py`, `SOUP_L2_EMIT=1` | Layer 2, positionally (6.3) | M1 |
| `--gfx vram\|cgram\|oam\|screen` | the four byte/pixel compares | M1, M3 |
| the player state columns + `compare.py` | M2f's physics trace | M2 |
| `--set power\|damage\|shell\|bowser`, `--stomp` | the interaction scripts | M2, M3 |
| `--sprites`, `--oam <slot>` | per-slot sprite and OAM dumps | M3 |
| `--poke ADDR:VAL@T`, `--script`, `--run`/`--frames`, `--ram` | staging state the probe cannot reach by playing | all |
| `--pad2` | the second controller | M4, and question 3 |
| `tile_anim_check.py` | the animated-tile model | M4 |
| `--demo` | the shell idling into an attract demo | M4 |

**The Mesen half needs less work than it looks.** SMBLL's WRAM layout is
SMB1's (2.2), so `smb1_player_probe.lua`'s column list is already correct;
what changes is where it hooks (SMBLL executes in banks `$0D`/`$0E`/`$0F`)
and the game-mode values it gates on. Budget an SMBLL variant of
`smb1_player_probe.lua` and `smb1_level_entry_probe.lua`, not a rewrite.
The user runs these -- see the `mesen_lua_trace_workflow` memory note for
the hand-off, and `smas_pending_mesen_checks` for the standing queue.

**What has no counterpart yet** and must be built in its milestone: a model
for anything genuinely SMBLL's own -- the wind, the poison mushroom, the
world A-D level-ID remap. SMB1's pattern (an independent second
transcription in Python, diffed against the port frame for frame) found
real bugs through `toad_model.py` and `l2_model.py` and is worth repeating
for the wind, which perturbs every physics frame in the levels that have
it and so would otherwise poison M2's whole trace.

---

## 8. Milestones

Coarser than SMB1's M0-M4 because this is editing a translation, not writing
one. Each milestone ends with a Mesen byte-comparison **and** a play session
(6.4).

### M0 -- aligner, shift map, assets, skeleton (**done 2026-09-20**)

- `Tools/SmbllAlign/` (section 3) and its report; `report.md`/`report.json`
  are gitignored and regenerate in ~3 s.
- The shift map (2.3).
- `Source/Games/Common/Arithmetic.h` factored out of `SMB1/Constants.h` --
  `AddWithCarry`/`SubWithBorrow` only. Nothing else from that file moves:
  every address and ID in it is one game's.
- `Source/Games/SMBLL/`: `Game.h`, `Game.cpp`, `Constants.h`, with
  `SMASSMBLLReset`, `CODE_0E8000`, the main loop, `SMBLL_VBlankRoutine` and
  `SMBLL_IRQRoutine` translated and eight game-mode leaves stubbed
  `// TODO M<n>`.
- `Cartridge` gains an `SMBLL::Game` member, the `kGameX2SMBLL` launch case
  and IRQ dispatch; `DebugLaunchSMB1` generalised to `DebugLaunchGame`.
- `Smb1PlayerProbe --smbll` checksums the four VRAM windows the boot path
  fills -- the FG+logo run, the Layer 3 tiles, the sprite tiles, and
  `CODE_0480AE`'s fill of the BG3 tilemap with tile `$0028`. All four match
  the ROM byte for byte. SMB1's 300-frame M2f trace is byte-identical
  before and after, checked against a stashed baseline build.

Left open from M0, deliberately: the rest of the asset manifest, which
grows per milestone (section 5).

**M0 re-audited 2026-09-21, after SMB1 became a release candidate**, on
the reasoning in 6.1: the skeleton was hand-translated on the morning of
2026-09-20, *before* the seventeen game-code bugs taught 6.3's checklist,
so its own hand-written instructions had never been read against it. What
the audit settled:

- The aligner, the shift map, `Common/Arithmetic.h` and the four manifest
  entries are unaffected by anything SMB1 did -- `align.py` reads the
  disassembly, not the port, so only its `port_files` column moved.
- SMB1's `Game.cpp` was **never touched** by the fix wave, and its three
  `Game.h` changes are all M2/M3, so the text the skeleton was seeded
  from is still current.
- `Cartridge` already carries §R7.4's per-launch `emplace` on the SMBLL
  path (`Cartridge.cpp:113`).
- The gate's expected checksums were nowhere on paper, so "all four
  matched" rested on memory. They are now derived from `rom/` in
  `Tools/Smb1PlayerProbe/README.md`, with the snippet that reproduces
  them, and all four still match.
- Every hand-written routine was read against the disassembly line by
  line: `CODE_0E8000` (136 instrs, class `new`), the main loop and its
  timer block, the whole VBlank, `CODE_0D96DD`, `CODE_0D977C`,
  `CODE_0D83EC` and both hide variants. All clean, including several
  places the checklist would have caught: `STA $0722` with `$80` still
  live in A, the 16-bit `LDA [$00],y`/`XBA` that builds the stripe
  count, the 16-bit `STZ $2102`, the asymmetric `STZ $0ED4` sitting
  *outside* the Layer 2 guard where `$0EF9`'s sits inside, and both
  `CLC`-ed adds in the multi-frame graphics walk. `DATA_0D8189` was
  byte-checked against the ROM (`dw $0000,$0300`).
- `$0154` -- the frame-sync guard the main loop clears and spins on, and
  the VBlank increments -- is deliberately not modelled: `RunFrame` is
  fixed lockstep and cannot lag, so the VBlank's lag-frame skip is
  unreachable. Same treatment as SMB1's.

**One real bug, found and fixed.** `PollJoypadInputs` had copied SMB1's
two-player loop. SMBLL's `CODE_0D96A8` polls **one** controller and ends
at its first `RTS`; SMB1's runs the block again for player 2 off
`$701FF6`. Worse, `$0FFC`/`$0FFD` are `P1CtrlDisableLo`/`Hi` -- one
controller's two halves, as SMB1's own RAM map says -- and the skeleton
had modelled them as a player array, so P1's low path used `$0FFC` where
the ROM uses `$0FFD`, its high path used `$0FFE` (not an SMBLL address at
all), and the phantom P2 pass wrote over `$0FFD`. `CODE_0FD000` settles
the reading independently: it merges `$0FF8`'s A/X bits into `$0FF4` for
the controller-type remap, so `ControllerHold1`/`Hold2` are `$4219`'s and
`$4218`'s halves of one pad. This also answers half of question 3.

Two smaller fidelity gaps closed in the same pass: a missing second
`STZ $0E67` (behaviourally dead), and a bounds check in
`StripeImagePointer` that the ROM does not have -- 6.3 item 7.

**Not done the way this plan first described it, deliberately.** The
original M0 said to copy SMB1's 23 files, rename them, and retarget every
address up front. That would put ~700 KB of C++ in the tree that claims to
be SMBLL while still reading SMB1's addresses, and it buys nothing:
`align.py` already says which SMB1 function to copy, so copying a file at
the moment its milestone starts is just as cheap and never leaves untrue
code behind. SMB1's own Phase 0 was scoped the same way. The rule in 6.1 --
seed from *today's* SMB1 -- is a second, independent reason not to copy
early.

### M1 -- title screen, level preview, 1-1's first screen (**code-complete 2026-09-22**)

**Done so far (2026-09-21).** `GameModes.cpp` has the dispatcher, the
whole title-screen state machine, the loader's sixteen sub-states and the
text/stripe surfaces; `RamMap.cpp` is SMBLL's own address map;
`LevelLoad.cpp` is the column pipeline in full -- `CODE_0DA054`'s eight
steps, `CODE_0DA165`'s framework, `CODE_0DA316`'s object decoder, all 55
`DATA_0DA513` handlers, all 64 `DATA_0E88EE` alternate objects,
`CODE_0D8EF0`'s Map16 conversion and `CODE_0E87FF`'s water surface -- plus
`CODE_0EC34C`/`CODE_0EC3BD` (the sublevel pick and the level header) in
`GameModes.cpp`, where SMB1 keeps its counterparts, and the two loader
sub-states that drive the pipeline (`CODE_0D8AE0`, `CODE_0D8B6F`).

Four new manifest entries carry the data: `SMBLL_Map16Tables`
($0D910B), `SMBLL_ColumnFrameworkTables` ($0DA0F0),
`SMBLL_AlternateObjectTable` ($0E89DC) and `SMBLL_LevelData` ($0EC499,
$302F bytes to where bank $0E's FREE_BYTES pad starts).

The title screen's background is decoded and in the Map16 buffer,
verified object by object against `$0ECC84`'s own bytes through the
probe's new `--map16` dump (see `Tools/Smb1PlayerProbe/README.md`); SMB1's
three traces are byte-identical against a stashed baseline build.

`Layer2.cpp` followed the same day and is the cheapest file in the game:
the aligner matches all 57 object handlers one-to-one with SMB1's and
classes **56 of them identical**, so it was produced by transforming
`Source/Games/SMB1/Layer2.cpp` -- handler names from the aligner's own
pairing, data labels from one `--refs` pass, inner comment labels from a
positional pairing of each routine pair's bodies -- and then editing the
seven real deltas. Two more manifest entries carry the data
(`SMBLL_Layer2InterpreterTables` at $0F8256, `SMBLL_Layer2Tables` at
$0F92CC).

The deltas, all marked DELTA in the file: the cell map is 19 screens deep
where SMB1's is 13 (so the clear, `L2FillColumnAllScreens` and the Map16
expansion's extent all grow); the interpreter saves `$DB` in `$0F35` and
redirects area $23 to $47 when `$43` holds $0C; `CODE_0E8F35` runs first
and drops `DATA_0E8E37[$DB]` into `$0F26`; world 2 forces Layer 3 cloud
mode outside its underground areas; `CODE_0F9033` walks eight screens not
six; the 6x6 hill block wraps rows through `CODE_0F8A66` where SMB1's
runs off the screen edge; `CODE_0E9970` derives an effective Layer 2
screen byte through `$0ED0` (`$7F` means "hold what you had"); and the
column emitter's wrap mask is `$16C0` against SMB1's `$1400`.

`LevelGraphics.cpp` opened the next day with the two stubs the Layer 2
interpreter was already calling. The tileset uploads are `CODE_0FF078`
and `CODE_0FF200`, and the trap is `DATA_0FF0A2`: SMB1's port encodes the
companion dispatch as a byte table of enumerators, SMBLL's is a table of
**code pointers**, and index `$08` points at `CODE_0FF0E2` -- an arm with
no SMB1 counterpart at all, which uploads set `$11` in world 9 -- so
copying SMB1's array would have silently dropped it. The cave arm tests
`$DB` against `$13`/`$19`/`$2F` where SMB1's tests `$16`/`$14`/`$0D`. The
sky gradient is not SMBLL's code: its listing reaches SMB1's
`SMB1_InitializeGradientHDMA_Main` through one of the eighteen
`; Note: Call to SMB1 function` sites, so it is duplicated from SMB1's
*port* (which carries the window-2 fix the listing cannot), as
`ClearTilemapsAfterFadeOut` (`CODE_048000`) is in the same pass.

Only one manifest entry was needed (`SMBLL_TilesetTables` at `$0FF0E7`):
all 21 distinct graphics blobs the tables name are already mapped,
because SMBLL shares SMB1's banks `$08`/`$09` outright.

**A real bug fell out of the same reading.** SMBLL's graphics-upload
mirrors were registered at `$0E1B`/`$0E1D`/`$0E20`, which are SMB1's
*label names* and not its addresses -- both games put them at
`$0285`-`$028B`, and `$0E1B` is an indexed counter in SMBLL, so the
registration also squatted on another variable's byte. The player-graphics
block at `$028F`-`$0296` was not registered at all. Nothing misbehaved
yet, because `UploadOAMAndGraphics` reaches the members directly; the
first page-`$02` wipe or bus-side write would have found it.

**Verified**: every tileset the title screen uploads is byte-identical in
VRAM to the ROM blob its table entry names, the six gradient tables match
an independent model of both copy loops, and SMB1's three traces are
byte-identical against a stashed baseline build. `--smbll --raw-dump`
(VRAM, low WRAM and a rendered frame) and `--hide-bg` in that mode are
what made those checks possible.

The unit after finished `LevelGraphics.cpp`'s level leaves and pulled the
**Layer 3 background forward out of M4**, which is where SMB1's M1 put
its counterpart and for the same reason: the title screen calls
`BufferLayer3Tilemap` on every column build, so with it stubbed BG3 kept
the boot fill and rendered a checkerboard over the whole screen.
`LevelText.cpp` opened with that chain -- `CODE_0E85DD`'s trigger,
`CODE_0E8616`'s two cloud columns, `CODE_0E8706`/`CODE_0E8714` and
`CODE_0E86B7`'s water surface -- all classed identical to SMB1's, and
seeded from SMB1's port rather than the listing because
`ComputeLayer3Column` is one of the routines SMB1 shipped wrong and
fixed: `CODE_0E8706` has no `RTS` and falls through into `CODE_0E8714`,
and missing that puts the cloud columns in BG1's tilemap.

With them: `ExpandTileBehaviorMap` (`CODE_0E9327`, identical),
`SetLevelMusic` (`CODE_0FD8F6` -- three bonus-room areas `$39`/`$3B`/`$3D`
where SMB1 has one, and area `$07` rather than `$21` latches the music
into `$0EDF`; the caller's `LDA $5C` is dead, so it takes no argument),
`UpdateUnderwaterWaveTable` (`CODE_0E834E`, identical) and
`UpdateTopScore` (`CODE_0D98F2`, which unlike SMB1's has **no
per-character base** -- it sets the direct page to `$0700` and reads
`$07CE,x` flat). Three more manifest entries carry the tables.

**Verified**: an independent transcription of the whole Layer 3 chain
from the listing -- expand `DATA_0EB4E7` into `$7F3000`, walk 19 columns
of 14 cells through `DATA_0EBB6D` -- reproduces all 1064 BG3 tilemap
words in VRAM exactly, which covers the behaviour map, the column walk's
page flip, the queue writes and the VBlank's vertical DMA at once. The
title screen now renders correctly end to end. SMB1's three traces stay
byte-identical.

The probe grew `--smbll --world N --level N`, which holds Start on the
menu and reaches game mode 1, plus `--poke`/`--ram` in that mode and a
`LOADER` column (`$073C`).

**Finishing that unit's verification turned up three more bugs, and the
way it turned them up is the lesson.** `UpdateTopScore` and
`UpdateUnderwaterWaveTable` were checkable by staging (20 score/top-score
pairs against the ROM's own SBC chain; all 512 wave bytes against a model
of `CODE_0E834E`, at the exact phase `$0EEC` predicted). `SetLevelMusic`
needed a real level, and reaching one meant porting `GameMode01_Level`
(`CODE_0DAB70`) -- a five-line dispatcher whose four targets were all
already translated, so with it stubbed *the entire level state machine
was dead*. Then a 32-level sweep of the music choice passed 32/32 -- and
was **worthless**, because every level came out as area `$0E`, class 1.
Three bugs were hiding under that uniformity:

1. `kSRAM_InitialSelectedWorld`/`Level` were `$701FF2`/`$701FF3`.
   `SRAM_Map_SMAS.asm` puts them at `$700008`/`$700009`; `$701FF2` is
   `RunningDemoFlag`. Every game started as 1-1, and one started from a
   demo would have started world 2.
2. `$075C` had **two** C++ members, `unknownRAM075C_` and
   `currentLevelNumberDisplay_`, with only the second registered -- so
   the Start branch's `LDA $0E24 / STA $075C` went into a dead byte. The
   same duplicate-byte shape as `$F3` and `$E6`, and the RAM-map check
   cannot see it because only one of the pair is in the map.
3. `LoadSaveBufferIntoPlayerRAM` (`CODE_0FD051`) was stubbed, so nothing
   read the save chunk at all. Its `$0F03` arm is **not** an early exit:
   `CODE_0FD096` starts a fresh game from the game-select screen's own
   world and level instead of from a save.

With all three fixed the sweep spans 32 distinct areas and all four area
classes (underwater `$03`, overworld `$02`, underground `$06`, castle
`$08`), still 32/32. The bonus-room delta (`$39`/`$3B`/`$3D`) stays
unexercised -- those are pipe sublevels. A level now runs the loader end
to end and reaches state 3, where `Gameplay` is M2's stub.

**The level-preview screen** landed next: `CODE_0E8F43`'s image and
palette, `CODE_0480EF`'s tilemap clear (another of SMB1's routines SMBLL
`JSL`s into), `CODE_0DF999`'s image pick, and `CODE_0DF85F`'s sprite
chain down to but not including the draw engine -- `CODE_0DEE6F` stays
M3, exactly as SMB1's M1 left `CODE_03EF1E`. Three manifest entries carry
the tables.

Four deltas from SMB1's `CODE_0492E7`: SMBLL calls `CODE_0E8F35` first to
re-pick the area's Layer 2 variant, keeps no `$0E23` (SMB1 stashes the
tileset byte's top three bits there), draws **no score or WORLD stripe**
here at all, and adds an area-`$08` case that forces back-area colour 1.
`CODE_0DF920` picks its sprite table by the **world** (`$075F >= 8`)
where SMB1's picks by hard mode, and `CODE_0DFA84` is classed *rewritten*
(0.51), so it was transcribed from the listing -- which caught a mistake
worth recording: the OAM base is `$0900,y` with Y = `$90`, i.e. entry
`$64`, not entry `$24`, and the tile-size writes land at three different
offsets into the same buffer.

Two leaves came forward with it because the preview is their first
caller. `CODE_00C000` (the player's pose into the graphics-upload
mirrors) and the three fade routines `CODE_0DC124`/`CODE_0DC13D`/
`CODE_0DC14F`: with `ResetAfterFadeOut` stubbed, `$0BA5` stayed 1 from
`TitleScreen_StartGame` and `CODE_00C000` returned immediately, so the
preview's OAM entries pointed at tiles nothing had uploaded and Mario's
head rendered as fragments of text. `CODE_0DC14F` has two deltas of its
own: worlds 8 and D set `$0EC4`, and it writes `$0ECE`/`$0ECF` where
SMB1 does neither.

**Verified** over all 32 levels: `$0E21` (the image) and `$0744` (the
back-area colour, which is the only lasting trace of `$0E22`) match the
ROM's own tables indexed by `$075F * 5 + $0760`, and the **whole tileset
upload sequence** -- the image's own set plus whatever `DATA_0FF0A2`'s
arm adds, layered in order -- matches VRAM byte for byte. That last check
exercises five of the seven companion arms and retroactively covers the
tileset work of the first unit across 32 selections rather than one.
`Sets16And12` and `Set15` are still unexercised: no world-1-8 preview
image uses them.

**The game-over screen's image** followed: `CODE_0E8D2E` and its tail at
`CODE_0E8D72`, the palette helper `CODE_0E930F`, the blinking cursor
`CODE_0D99CA` (which has no SMB1 counterpart -- SMB1 draws its cursor
from inside GameMode03), and the loader's `CODE_0D8B34` arm, which was a
two-line placeholder and is the one loader exit that advances the **level
state** rather than the sub-state. Three deltas: the character comes from
`$0753` where SMB1 reads `$0EC3`, SMBLL zeroes `$0F26` and does not store
`$0A` into `$0E20`, and the palette rows go through a helper instead of
being inlined. Two manifest entries carry the images and the 48 colours.

The blink is worth knowing: it is not a Y move. Bit 4 of `$0B78` goes
into bit 0 of the tile-size byte, which carries OBJ X bit 8, so the
cursor jumps off the right-hand edge every sixteen frames.

**Verified** by decoding the stripe images straight out of ROM and
comparing every tile word against VRAM -- 85 words for Mario's screen, 97
for Luigi's, and the same tool over the preview screens (155 for 1-1, 310
for 8-4), all 0 differ. The 48 palette colours match at `$10A0`. The
screen is reachable because `CODE_0D8ABF`, the loader's sub-state `$04`,
calls `CODE_0E8D2E` too when `$0759` is set -- the continue path -- so a
single `--poke 759:01` stages it without M4's game-over mode.

`stripe_check.py` had to be written twice for the same reason the tileset
check did: comparing each stripe entry against VRAM on its own reports
the preview's sky fill as corrupt, because the image is drawn over it.
Entries layer; apply them in order and compare once.

**The last unit** was the three routines with no SMB1 counterpart at all,
plus the duplicate of `SMAS_CheckWhichControllersArePluggedIn`.
`CODE_0FFB9A` cycles four colours from four parallel tables into palette
mirror `$CC`/`$CE`/`$D0`/`$DA` on bits 3-4 of the frame counter, so the
menu options shimmer. `CODE_0FF368` copies the cursor's whole stripe
image over `$1700` -- index word included, so the stripe index is *set*
by the copy rather than added to -- and swaps the cursor tile from the
entry's first word to its third when the menu is on LUIGI GAME.
`CODE_0FF760` is SMBLL's own attract-demo script, a button value and a
hold length per entry, returning the carry: set means the script ran out
and the title restarts.

Both `CODE_0FF368` and `CODE_0FF760` have a build conditional whose
**visible arm is the wrong one**; this port takes the `else` in each.
`DATA_0FF73D`/`DATA_0FF74D` are read at their ROM addresses rather than
transcribed, on purpose: entry `$11`'s button fetch runs one byte past
`DATA_0FF73D`'s sixteen into `DATA_0FF74D`'s first, which a C++ array
would not reproduce.

**Verified**: the menu palette over 372 title frames against the ROM's
own four tables, all four phases, 0 mismatches; both cursor positions
byte-exact in VRAM; and the demo script over 960 frames, all eighteen
entries, ending exactly where `DATA_0FF74D[18] = 0` says it should,
0 mismatches.

**M1 is code-complete.** What is left is the byte-exact Mesen compare
that M1's gate actually is, which is the user's to run, and playing the
Release build per 6.4. Three named stubs remain in the area, all
deliberately somebody else's milestone: the preview screen's enemies wait
on M3's draw engine (`CODE_0DEE6F`), the level's own entry setup on M2's
`CODE_0D9ED1`, and the game-over *menu* on M4's
`GameMode03_GameOverScreen` -- which is also why `CODE_0D99CA` and the
`CODE_0D8B34` arm are translated but not yet exercised by any run.

**M1's Mesen gate, run 2026-09-23** (`log_probe_m1.txt`): Map16, BG1,
BG2 and BG3 are IDENTICAL on every visible word of the title, the preview
and 1-1's first screen. `smbll_m1_compare.py` now separates out what is
not the port's fault. It counts, rather than fails, off-screen tilemap
words the port holds at 0 (neither side has written them). It annotates
the shell's box art, the M4 tile animations (the `$1C00` block *and* the
Layer 3 tiles at `$5160`) and BG2's unwritten second screen. It also
seeds `$7FFB03` (the life count the shell's save chunk carries, which
the direct launch skips; the preview's "x 5" came out "x 1" without it).
What remains is CGRAM `$05-$07`/`$13-$1B`, which is exactly what
`CODE_0FED86` writes (mirror words `$100A-$100E` and `$1026-$1036`), so
it closes with M3 Unit 7. Rerun the compare on the same log then.

**One thing to check on hardware**: on the probe's debug-launch path the
preview reads one life, because `$7FFB03` arrives as zero. The routine
that reads it is verified correct by staging -- poking `$7FFB03` moves
the count -- so the question is which save chunk the shell's
`SMAS_LoadSaveFileData` copies when a game is launched that way, not
anything in SMBLL.


`Game.cpp`, `GameModes.cpp`, `LevelLoad.cpp`, `LevelGraphics.cpp`,
`LevelText.cpp`, `Layer2.cpp`. `LevelLoad` and `Layer2` are among the
most-identical files, so most of this is address retargeting; `GameModes`
and `LevelGraphics` carry real deltas (the extra worlds, the different
tilesets, SMBLL's own title logo and animated tiles).

Four of M0's eight stubs are M1's: `ProcessGameMode` (`CODE_0D83D8`),
`FadeStep` (`CODE_0DC089`), `UpdateTopScore` (`CODE_0D98F2`) and
`UpdateUnderwaterWaveTable` (`CODE_0E834E`). Two of those four are
cross-bank relocations (10, settled question 1).

Fixes in scope (6.2): the hills' carry, the column emitter, Layer 3's
clouds, the Layer 2 cave-BG holes, the preview's player head and sprite
rows, and -- from 1.1 -- the water gradient's HDMA window. The preview's
missing *enemies* are the one open SMB1 defect (6.1) and are expected.

**Done when:** the Map16 buffer and the BG1/BG2/BG3 tilemaps for SMBLL 1-1's
first screen are byte-exact against Mesen, as SMB1's M1 was; `--l2check`
has been run **positionally** and `SOUP_L2_EMIT=1` watched across a real
traversal rather than a scripted stand-still (6.3); and the title screen
and preview look right in the Release build.

### M2 -- 1-1 playable

`Player.cpp`, `Collision.cpp`, `PlayerGraphics.cpp`, `Fireballs.cpp`,
`Blocks.cpp`, `LevelEnd.cpp`. The physics deltas -- Luigi's jump and
traction, the high-bounce springboard, wind -- live here, which is the
reason to run the compare early rather than at the end.

Fixes in scope (6.2): the flagpole stall, the hitbox clamp's sign test, the
player's tile rows, the forced pose in the castle doorway, and the RAM wipe
(`CODE_0FF784`), which in SMB1 was the single root cause of four separate
symptoms including momentum carried through a pipe.

**Done when:** a scripted-input trace matches the real cartridge in Mesen
over 300+ frames, the way `Smb1PlayerProbe` plus `compare.py` verified
SMB1's M2f. Run it for **both** characters; Luigi is not a palette swap in
this game. Then play 1-1 through 1-4.

### M3 -- the sprite engine

`Sprites.cpp`, `SpriteCollision.cpp`, `SpriteGraphics.cpp`,
`SpritesEnemies.cpp`, `SpritesScenery.cpp`, `SpritesBowser.cpp`,
`SpritesEffects.cpp`. These score among the most-identical in the game, so
expect this to be the fastest milestone despite its size -- but the poison
mushroom and the red Piranha Plants are new entries in the dispatch tables,
so **diff the tables before trusting the handlers** (6.3 item 11).

Fixes in scope (6.2): the power-up's OAM base and both of its ghosts, the
hide base, the `$F9 -> $F0` guard, shells through the floor, the Hammer
Bro's first-hammer table, the muzzle smoke, Bowser's fire drift and the
goal object's dispatch. Nine of the twelve `diverged` rows are in this
milestone's files -- this is where 6.3 earns its keep.

`HandlePaletteAnimations` (`CODE_0FE26D`) is M3's remaining M0 stub.

**Done when:** a sprite-aware trace passes on hardware, as SMB1's M3h did;
a sweep of all 13 worlds' levels spawns a plausible population (SMB1's M3c
found a real sprite-list parser bug exactly this way -- one that hid for
two milestones because only each level's *first* enemy had ever been
checked); and a play session reaches a castle and kills a Bowser.

**Units (agreed 2026-09-23), with a check-in after Unit 1 as in M1/M2.**
The method that worked in M2 carries over: for each file, audit SMB1's
port against *SMB1's* listing first (M2 found fourteen SMB1 divergences
that way), then write SMBLL's from its own listing with SMB1's file as the
skeleton, byte-check every table, and verify by staging.

1. `Sprites.cpp` -- `CODE_0DC250`'s spine: the sprite-list parser, both
   dispatch tables (diffed entry by entry against SMB1's), and the shared
   per-frame chain. Per-enemy handlers stay stubbed. **Done 2026-09-23.**
2. `SpriteCollision.cpp` -- the collision passes, `KillSprite`, contact.
   **Done 2026-09-23.**
3. `SpriteGraphics.cpp` -- the draw engine (twelve of its sixteen routines
   diverge) and `DrawSpriteFromID`, so the preview's enemies appear too.
   **Done 2026-09-23.**
4. `SpritesEnemies.cpp` -- the per-enemy halves of both tables.
   **Done 2026-09-23.**
5. `SpritesScenery.cpp` -- platforms, lifts, firebars, the power-up (and
   the poison mushroom), the vine, the goal object, springboards, warp
   zones, whirlpools, bullet shooters.
   **Done 2026-09-23.**
6. `SpritesBowser.cpp` and `SpritesEffects.cpp`, plus the Peach-and-Toad
   draws (the first of SMBLL's `Cutscene.cpp`). **Done 2026-09-23.** The
   bridge destruction is translated but waits on M4's cutscene state
   machine to be reached; Toad's per-world scenes are M4's.
7. `HandlePaletteAnimations`, the coin-heaven platform, and the gate: the
   sprite-aware Mesen trace and the 13-world population sweep.
   **Code done 2026-09-23** (the coin-heaven platform was already in from
   Units 1 and 5). The sweep (`Tools/Smb1PlayerProbe/smbll_sweep.py`)
   passes 52/52 levels, and the sprite-aware Mesen trace came back
   IDENTICAL on hardware (300 frames x 65 columns; Mario jumps into 1-1's
   Parakoopa and dies at t=148 on both sides). **M3 is complete.** The
   castle-and-Bowser play session is the user's.

### M4 -- worlds 9 and A-D, the ending, pause and save

Bank `$00`'s ending (~2,542 instructions, ~81% shared with SMB1's
`Cutscene.cpp` and `CutsceneToad.cpp`), `Pause.cpp`, `SMBLL_SaveGame` at
`$0090AC`, the `NoWorld9Flag` unlock path and
`LoadWorldAToDOverworldLevelHack`, plus SMBLL's animated tiles.
`LevelTileAnimations` (`CODE_0FF000`), `CheckForPauseButton` (`CODE_0FD94F`)
and `ProcessPauseMenu` (`CODE_0FDA33`) are M4's M0 stubs.

The SMAS shell's attract demo 1 is SMBLL, so `Boot::GameMode09` stops
bouncing that index and the demo becomes reachable -- verify it with the
probe's `--demo` mode.

**Done when:** SMBLL has no named stubs and the ending, the save and the
world-9/A-D unlocks are verified against the cartridge.

**Units (2026-09-23)**, the same method as M3 (audit SMB1's file against
its listing first, then SMBLL's from it):

1. `LevelTileAnimations` and the shell's demo 1. **Done 2026-09-23.** The
   routine is SMB1's without its `$0B76` gate, on SMBLL's frames at
   `$10C000`. Demo 1 needed nothing new: `Cartridge` already launches
   SMBLL for `$7FFF00 == 4`. `--demo` reaches it at frame 2819 (the
   shell's title idles longer than the mode's 2000-frame default), and
   all 16 timed script entries match `DATA_0FF73D`/`DATA_0FF74D`.
   `Boot.cpp`'s comment that demos 1-3 bounce back and `Cartridge.cpp`'s
   "only the M0 skeleton" are stale; they are left for a quiet moment in
   the shell files.
2. `Pause.cpp`: `CheckForPauseButton`, `ProcessPauseMenu`, `SMBLL_SaveGame`.
   **Done 2026-09-23.** SMB1's file audited clean (scratch only, 6628d71).
   SMBLL's deltas: one controller; a two-row layout (QUIT / SAVE & QUIT)
   while `$1680` is non-zero and not `$10`; only `$1680 == $10` hands back
   to the cutscene; the hold returns to the shell for END or `$1680 == 1`;
   and SMBLL's own six-byte save (world, level display, level, lives,
   `NoWorld9Flag`, the title menu index) with a world-then-level "only
   moves forward" rule. A new manifest entry,
   `SMBLL_PauseWindowHDMATable` ($0FDE7E, 7 bytes), carries the HDMA
   table channel 3 reads by address -- re-import the ROM once. **Staging
   trap:** `$700004` is whatever the loaded `global.sav` last picked, and
   the file offsets are relative to `$700010` (SMBLL's slot in file N is
   `$700010 + SMAS_SaveFileLocations[N][1]`, e.g. file 3 at `$700259`);
   point the index at an SMBLL slot before testing a save.
3. `GameMode03_GameOverScreen` (the demo ends in it too). **Done
   2026-09-23.** SMBLL's is SMB1's one-player path only (no two-player
   screen, no pad merging, no world-9 skip), and its init also zeroes the
   cursor. The cursor drawing and the loader's game-over arms were
   already in from M1. SMB1's audit found its two-player score wipe
   running off two arrays (33abeaf). Staging recipe: `--poke 075A:00@300
   --poke 00BB:02@400` on 1-1 gives a game over at frame 617 and the menu
   at 639.
4. `Cutscene.cpp`: `GameMode02_Cutscene`, the ending, the world 9/A-D
   unlocks. **Done 2026-09-24.** SMB1's cutscene audited first: one latent
   gap -- the scroll step `CODE_03AE82` ends `BRA CODE_03AED8`, the
   screen-edge clamp, which the cutscene's direct call skipped -- fixed in
   both games (b95ba49). SMBLL's deltas: `$0EC4` picks Peach's table;
   worlds 8 and D script the walk; Toad's speech is stripes `$0C`/`$0D`
   with an `$08` hold; the finish (`CODE_0D8857`) is SMBLL's world advance
   with the `NoWorld9Flag` skip; PUSH START sets `$07FC`; the ending's menu
   (`CODE_0E819D`) moves the file on to world 9 or A. **Trap:** SMBLL's
   `hardModeActiveFlag_` is `$07FB`; `$07FC` has no member. Three manifest
   entries carry the relocated bank-`$00` tables. **Staging recipe** (1-4):
   `--poke 0EC4:01@340 --poke 0770:02@340 --poke 0772:01@340 --poke
   0754:00@344 --poke 0772:03@365`, Start after `$0BA3` reaches `$C0`, and
   `--poke 002140:00@2470` -- the probe has no SPC engine, so APU port 0
   echoes the last sound and `CODE_0E81E3`'s "music done" wait never ends.
   Drop the `$0EC4` poke for the Toad path. The walk itself cannot be
   staged at a level's start (the walls stop it).
5. `CutsceneToad.cpp`: `CODE_00D626`, Toad's per-world scenes. **Done
   2026-09-24.** Byte-identical to SMB1's `CODE_04EE26` once relocated, so
   the file is SMB1's relabelled. SMB1's audit found world 6's fall clamp
   reading `$02` that the port's VBlank never wrote (the ROM's VBlank
   leaves the stripe bank there: `$03` SMB1, `$0F` SMBLL); fixed in both
   (33850c6), along with the `--toad` staging and `toad_model.py`, which
   shared the blind spot. `--smbll --toad` matches the model over 13 world
   indices x both sizes. **SMBLL has no named stubs left.**
6. The gate: Mesen checks of the ending, the save and the unlocks.
   Everything above is verified by staging; this is the only M4 item left,
   and it is the user's to run. **Tooling written 2026-09-24** (see the
   probe README): `smbll_ending_probe.lua` snapshots low WRAM when a
   castle's axe is touched and logs the cutscene with its own inputs;
   `Smb1PlayerProbe --smbll --replay` restores the snapshot and replays
   the console's pads and APU-port reads pass by pass, and
   `smbll_replay_compare.py` diffs the two. Replaying a port-recorded run
   of the staged ending reproduces all 2259 rows, save included, so low
   WRAM carries all the state the cutscene needs. `smbll_save_probe.lua` +
   `smbll_save_check.py` check every save against a model of
   `SMBLL_SaveGame_Main` taken from the listing. **Run 2026-09-24 through
   the Mesen bridge: 6-4 (Toad) and 8-4 (Peach, the ending menu's SAVE,
   world 9) both replay IDENTICAL**, and the ending's save matches the
   model. Still wanted: saves from the pause and game-over menus.

---

## 9. Suggested file layout

Mirror SMB1's exactly, so the aligner's per-file mapping stays one-to-one:

```
Source/Games/Common/Arithmetic.h      (done in M0; AddWithCarry etc.)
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
and the aligner scores them **identical**. `CODE_04FA7B`'s four-state bag is
identical too; `CODE_04FBA4`'s init is 0.97. At 82% verbatim it is one of
the cheapest files in the game to port, not an absent one.

Add each file to `CMakeLists.txt`'s `smas_engine` source list as its
milestone starts (`Source/Games/SMBLL/Game.cpp` is already there).

---

## 10. Open questions

**Question 1 of the first revision is settled.** All seven cross-bank
matches `align.py` prints are real relocations, not false positives --
checked one by one with `--diff` on 2026-09-20. SMBLL moved these routines
into different banks and wrapped them `PHB/PHK/PLB ... PLB/RTL`, or
unwrapped them to `RTS` where the caller became same-bank:

| SMBLL | SMB1 | what it is | sim |
| --- | --- | --- | ---: |
| `CODE_0D96A8` | `SMB1_PollJoypadInputs_Main` (`$05`) | the joypad poll, moved into the engine bank and `RTS` | 0.66 |
| `CODE_0D98F2` | `CODE_05EE8B` (`$05`) | the top score | 0.78 |
| `CODE_0E88A6` | `SMB1_ExtObj09_PulleyRope_Main` (`$03`) | the pulley rope, `JSR` -> `JSL` | 0.67 |
| `CODE_0E8F35` | `CODE_03AD23` (`$03`) | a wrapper that inlines what SMB1 called out to | 0.71 |
| `CODE_0FD94F` | `CODE_038555` (`$03`) | the main loop's pause check | 0.87 |
| `CODE_0FDEFE` | `CODE_03AFF4` (`$03`) | the tail of `PlayerState08_Normal`, made a cross-bank routine of its own | 0.81 |
| `CODE_0FF784` | `CODE_039F3E` (`$03`) | **the level-load RAM wipe** -- read §R7.5 first | 0.82 |

The remaining questions (1 and 3 are settled; kept in place so the
numbering in older commit messages still resolves):

1. ~~**`DATA_0D8D8E`.**~~ **Settled 2026-09-21, delta 0.** It came up while
   reading `CODE_0D8DBF`, which uses it as one of three consecutive
   ten-byte name tables. All five tables in that neighbourhood --
   `DATA_0D8D7A`, `DATA_0D8D84`, `DATA_0D8D8E`, `DATA_0D8DA3` and
   `DATA_0D8DAD` -- match the ROM byte for byte at their label addresses,
   and `DATA_0D8DA3`'s last pair reads `65 65`, the USA arm, where the
   Japanese arm has `7F 7F`. So the neighbourhood is unshifted and the
   build-arm selection is confirmed from the bytes as well.

   Its contents are `15 20 1E 20 12 20 10 20 12 20`: tiles
   `$15 $1E $12 $10 $12` with property `$20` interleaved -- **LUIGI**,
   which is why it occurs ten times across the cart's four games and why
   a ten-byte signature could not be unique. It is also an independent
   check on `CODE_0D8A32`, whose inline `LDA #$15 / STA $1706 ...` writes
   those same five tiles.
2. **The 86 routines with no SMB1 counterpart** (1,554 instructions) are
   the whole of SMBLL's genuinely new code. Read them early -- they are
   where the poison mushroom, the wind and the world 9/A-D machinery live,
   and they decide how much of M2 and M4 is real work. They are also the
   only part of the port where 6.3's checklist is the *sole* defence, since
   there is no corrected SMB1 routine to copy.
3. **The controller mirrors -- half settled by the M0 audit.** What is
   now certain: `$0FF4`/`$0FF6`/`$0FF8`/`$0FFA` are **one** controller's
   two halves, not a player pair. `CODE_0D96A8` polls a single port into
   them, `$0FFC`/`$0FFD` are that one pad's `P1CtrlDisableLo`/`Hi`, and
   `CODE_0FD000` merges `$0FF8`'s A/X bits into `$0FF4` for the SMAS
   controller-type remap. The port matched this on 2026-09-21; see M0's
   audit note.

   What is still open: **who writes index 1.** `CODE_0FDEFE` reads
   `$0FFA,x` with X from `$0EC3`, and `CODE_0D96A8` never writes `$0FFB`,
   so some other writer must -- `CODE_0FD000`'s other arm is the first
   place to look. Until that is found, the port keeps the mirrors as
   arrays with only index 0 written. This is an **M2** question, and the
   probe has `--pad2` for it.
4. **Two-player and hard mode.** SMB1 needed no new code for these (the
   character swap on death and the `$7FFB00` flags were already in). SMBLL
   has its own `!RAM_SMBLL_Global_InitialNoWorld9` at `$7FFB04` in the same
   save buffer -- audit the hard-mode sites the way SMB1's M3g did rather
   than assuming the same answer, and settle question 3 in the same pass.
5. **The retail-glitch CVar** (see the `smas_retail_bug_toggle_idea` note)
   still needs the `Source/UI/` CVar layer, which is its own milestone and
   is neither blocked by nor blocking this plan. Note that SMB1's own
   candidate for it -- the muzzle smoke's side -- **was retracted twice**:
   it turned out to be a port bug (an 8-bit read of a 16-bit `LDA`), not
   the cartridge's. Hold anything SMBLL turns up to the same standard,
   which means asking the user to check it on hardware before writing it
   down as retail.
