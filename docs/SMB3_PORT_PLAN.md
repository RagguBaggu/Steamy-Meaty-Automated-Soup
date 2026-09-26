# SMB3 port plan (Super Mario Bros. 3)

Status: **P0.0 done 2026-09-24** (`Tools/Smb3Index`, `CHECK: PASS`; see
"P0.0 results" in section 9). The four open design questions were decided
the same day (section 11). **P0.1 done 2026-09-24** (the libSoup work;
A/B byte-identical for every other game). **P0.2 and P0.3 done
2026-09-24**: the game skeleton and the shell handoff, with the VBlank and
IRQ routines checked register write for register write against the
cartridge's own code (section 9). **P0.4 done the same day**
(`Tools/Smb3Probe`). **M1, the title screen, is code-complete** (section 9,
"M1 results"): every title routine checked against the cartridge's code,
the Mesen compare still to run. **M2, world 1's map, is code-complete**
(section 9, "M2 results"): the whole map load checked against the
cartridge's code for all eight worlds. **M3, a level on screen, is
code-complete** (section 9, "M3 results"): the level loader for every
tileset, the Layer 2 backgrounds and the whole level entry, each checked
against the cartridge's code on every level. **M4, the player, is
code-complete** (section 9, "M4 results"): every routine the player's
frame reaches, checked frame by frame against the cartridge's own player
on over 310,000 frames -- and its gate, the Mesen physics trace, passed on
the cartridge on 2026-09-25 (300 frames IDENTICAL). **M5, world 1's sprites,
is code-complete** ("M5 results") and its gate, the same trace with the
sprites live, passed on the cartridge the same day. M6, the map, is next.
Written while the
SMBLL port (M4) and the SMB2U port (M2) are in flight in the same working
tree. Section 10 covers how to start without getting in their way.

Source of truth: `SMB3/Routine_Macros_SMB3.asm` (128,828 lines),
`SMB3/RAM_Map_SMB3.asm` (1,339), `SMB3/Misc_Defines_SMB3.asm` (506), and
`SMAS/RomMap/ROM_Map_SMAS_U.asm` for placement, in the checkout named by
the `disassembly-checkout-location` memory note.

Every number below was measured against that checkout and the user's
cartridge in `rom/` on 2026-09-24. Nothing here is carried over from the
SMB1, SMBLL or SMB2U plans without being re-measured.

---

## 0. What kind of port this is

| | SMB1 | SMB2U | **SMB3** |
| --- | --- | --- | --- |
| Listing lines | 38,765 | 54,571 | **128,828** |
| Instruction lines (same count for each game) | 24,080 | 32,050 | **82,072** |
| `macro` definitions / macro placements | 44 / 31 | 163 / 148 | **286 / 275** |
| Build-arm conditionals | 201 | 247 | **454** |
| Control flow | per-frame state machine | blocking | **blocking** |
| Label names = SMAS (USA) addresses? | yes, with shift regions | no (SMASW's) | **no** (1.2) |
| Code banks | `$03`-`$05` | `$11`-`$15` | **`$20`-`$2A`** (11 banks) |

SMB3 is about **3.4 times SMB1's code**. SMB1's faithful port came to
about 23,000 lines of C++, so SMB3's is likely to land around 75-80,000.
It has an overworld engine, a level engine, about 186 normal-sprite
routine families, 25 extended sprites, shooter and generator sprites,
three minigames (the Spade game, the card-flip game and the sliding
picture), a two-part ending (the Peach rescue and the world roll call), and
a complete second game engine for **Battle Mode** with its own sprite
tables at `$1800` (banks `$23`/`$25`/`$26`).

Where the code lives, by which RAM tags each bank touches:

| Bank | Instr. lines | Mostly |
| --- | --- | --- |
| `$20` | 8,646 | init, main flow, title, VBlank, IRQ, loaders |
| `$21` | 0 | **pure data** (9,582 lines of tables) |
| `$22` | 4,052 | level sprites (bosses, Chain Chomp, Lakitu, Thwomp) |
| `$23` | 14,247 | level engine **and** Battle Mode sprites |
| `$24` | 382 | level data plus tileset initialisers |
| `$25` | 3,234 | Battle Mode; tileset initialisers and level data |
| `$26` | 6,231 | Battle Mode |
| `$27` | 8,265 | sprite engine spine, extended/shooter sprites |
| `$28` | 4,181 | normal sprites |
| `$29` | 10,201 | normal sprites, overworld, generators, status bar |
| `$2A` | 6,123 | overworld layout, minigames, BG tilemaps |
| placed bodies | 16,510 | the 275 macro-placed routines, spread over all of the above |

---

## 1. The findings that shape everything

### 1.1 Blocking control flow: reuse `Soup::Fiber`

SMB3's SNES code keeps the NES game's shape: straight-line code that goes
title, then map, then level, with VBlank waits in the middle.
`CODE_208051` runs init, calls `SMB3_ProcessTitleScreen_Main`
inline, jumps to Battle Mode if the menu index is 3, and otherwise carries
on into the map setup at `CODE_2080E5`. This is SMB2U's execution model,
so **`Soup::Fiber` (P0.1 of the SMB2U plan) is already the answer.** Read
`docs/SMB2U_PORT_PLAN.md` §1.1 and §4 before writing any of this. The
four fiber rules there apply unchanged: no non-trivial destructors in
translated routines, exit is a request and not a jump, debug launch is an
alternate fiber entry, and measure the stack.

**There are exactly three yield sites.** Found by scanning the whole listing
for tight self-loops. All three have the same shape:

| Site | Loop label | Stripe pointer source | Tail |
| --- | --- | --- | --- |
| `CODE_20801F` (and `CODE_20804D`, its `JSL` wrapper) | `CODE_208044` | `DATA_228B5C`, 3 bytes per `$28` | `STZ $1C` / `CLI` / `RTS` |
| `CODE_20B583` (the title's own) | `CODE_20B59C` | constant `DATA_2AF1B1` | carries on into the title |
| `SMB3_WaitForVBlankDuringCutscene` (`$20A4B6`) | `CODE_20A4D1` | `DATA_20D2FE`, 2 bytes per `$28` | `STZ $1C` / `CLI` / `RTS` |

Each is `LDA #$01 / STA $1C / STZ WaitForVBlankFlag / - LDA WaitForVBlankFlag
/ BPL -`. **The release is conditional**, as in SMB2U. The VBlank routine
(`$20F000`) runs the joypad poll, `GetRand` and the `DEC WaitForVBlankFlag`
at `CODE_20F0B7` only when `$1C` is nonzero. So translate the wait as a
loop (`while (!(flag & 0x80)) YieldToHost();`), not as a single yield.

Every other self-loop in the listing is either a counted fill, the SPC
handshake (the shell's, reached through `UploadApuData`), or one of the
IRQ routine's HBlank waits (1.3). None of them gets a yield.

**Exits to the shell: 17 sites** (`JML SMAS_ResetToSMASTitleScreen_Main`
and the `CopyOf` variant). Five of them are the attract demo's
`RunningDemoFlag` checks (2.9). Each one becomes "set the exit request,
then yield", in SMB2U's `TakeExitToShellRequest()` shape.

### 1.2 The listing's addresses are not SMAS (USA)'s, and the fix already exists

SMB3's listing is **more** macro-placed than SMB2U's (286 macros and 275
placements, against 163 and 148). A routine's file position tells you
nothing about its address.

**Trial run, 2026-09-24.** A scratch copy of `Tools/Smb2uIndex` was pointed
at SMB3. The only change was the game's file names; nothing in
`Tools/Smb2uIndex` itself was edited. Results:

- **10,555 labels sized, 188 ROM anchors agree with the sizer (0
  disagree), and 9,782 labels were checked against the cartridge's bytes
  with 0 failures** (773 are too short to check).
- **The names drift from the cartridge**, exactly as SMB2U's did:

  | Bank | Label shift (count of labels) |
  | --- | --- |
  | `$00` (relocated `SMB3_SaveGame`) | +`$42` (all 9) |
  | `$20` | 0 (404), **+3** (469), **+`$3B`** (238), **−1** (90), plus strays |
  | `$23` | 0, with three odd single labels to look at |
  | `$27` | 0 (618), **−1** (325), **−3** (127), **−9** (47) |
  | `$29` | 0, with four odd single labels |
  | `$21`, `$22`, `$24`-`$26`, `$28`, `$2A`, `$3C` | 0 |

  So `SMB3_ProcessTitleScreen` is `$20B0EF` in the listing and `$20B0F2` in
  the cartridge, and `LoadLevelDataAndHeader` is `$2098D0` against
  `$20990B`. Reading an address off a label's name in bank `$20` or `$27`
  is wrong more often than it is right.
- It reported `CHECK: FAIL` only because some things never resolved, not
  because anything mismatched. There were 59 points where the PC was lost:
  graphics and music `incbin`s absent from the checkout, a
  `base $000000` at line 100737, `%InsertVersionExclusiveFile` at line
  8063, and `incbin "...":6-` offset syntax the sizer does not parse yet.
  Placements: 187 verified, 9 verified by region, 27 inferred, 23 weak
  signatures, 2 ambiguous (`UploadGraphicsFiles`, `CopyOfDMADataToVRAM`).

**Rule, as in SMB2U: take every address from `Tools/Smb3Index/labels.json`,
never from a label's name.** P0.0 turned the trial into that tool and closed
every gap above; its results are in section 9 and its README. In short: the
names are **SMAS+World (USA)** addresses, as SMB2U's were (11,072 of 11,083
land on their names under that build), and there are **twelve places where
SMAS (USA) runs different code** from the revision the names come from
(`Tools/Smb3Index/README.md` lists them; `revision.py --arms` regenerates
the list). Several are retail bugs the later revision fixed, and the port
keeps them.

### 1.3 The IRQ routine needs two things `Soup::IRQ` does not do

`SMB3_IRQRoutine` (`$20F304`, 361 lines) dispatches on
`CurrentRasterEffect` into nine arms (`$80` none, `$40`, `$20`, `$60`,
`$A0`, `$55`, `$75`, `$95`, and the default status-bar split). Two
properties of those arms matter:

1. **It re-arms VTIME from inside the handler** to get a second split in the
   same frame (`CODE_20F408` loads `DATA_21CEE4,x`, `CODE_20F529` loads
   `DATA_21CEE8,x`, and three more arms write VTIME directly).
   `Soup::IRQ` latches `firedThisFrame_` after the first IRQ
   (`Source/Core/IRQ.cpp:18`), so every second split would be silently
   dropped.
2. **One handler spans several scanlines.** The status-bar split does
   `BIT $4212 / BVC -` (wait for HBlank), force-blanks, waits again,
   switches BG mode, main-screen layers, colour math and scroll, then waits
   a third time and restores brightness. There are 15 of these waits, all in
   this routine. `Soup::IRQ` runs a handler at one scanline boundary.
   SMB2U's handler has one wait and treats the boundary as that wait
   (`Source/Games/SMB2U/Game.cpp:452`), which is right for SMB2U and wrong
   here: collapsing three waits into one removes the black lines the
   force-blank really produces, and the pixel compare will see it.

HTIME is always written as 0 and `NMITIMEN` is `$A1`, so every IRQ is
**V-count only**. No H-IRQ mode is needed.

Both arms of the IRQ and VBlank routines use SMB2U's **direct-page register
window** (`TCD` to `$2100`, then `STA.b !REGISTER_...`). See SMB2U plan §2.4.

Proposed design, P0.1: see section 3.

### 1.4 The player's arrays sit beside the sprites' (like SMB1, not SMB2U)

`Player_XPosHi = $0043` with `NorSpr_XPosHi = $0044`, and likewise for X
low (`$5E`/`$5F`) and X speed (`$8B`/`$8C`): the player is index 0 of a
table whose other entries are the normal sprites. That is **SMB1's layout**,
where the player also has its own code, so SMB1's "player first, enemies
later" milestone split should work here. (SMB2U can't do that; see its
§1.2.) Still, confirm that the player code really is separate during M4's
survey before relying on it. Register the arrays as arrays whatever the
answer.

Battle Mode has its own parallel set at `$1800` (`MariosState`,
`LuigisState`, then `BattleNorSpr_*` at `+$02`, stride `$11`), with Mario
and Luigi as indices 0 and 1 of the same arrays.

---

## 2. Structural facts, and things not to assume

### 2.1 Nothing transfers at the code level

SMB3 is its own engine. There is no SMB1-derived code to align against, so
**do not run `Tools/SmbllAlign`**, **do not seed files from another game's
module**, and expect **no `docs/SMB1_AUDIT_LOG.md` entries**. What *does*
transfer:

- **Execution model and shell integration** from SMB2U: `Soup::Fiber`, the
  exit request, the debug alternate entry, the `Cartridge` wiring.
- **Tooling** from SMB2U: the placement index, `gen_defs.py`'s generated
  `Defs.h`, the `cpu65816.py` oracle and its reachability tool (in flight
  in the SMB2U session; see section 10).
- **Process** from all three games; see section 7.

### 2.2 Levels

- **Whole-level Map16 buffer** at `RAM_SMB3_Global_LevelDataMap16Lo =
  $7E2000`, as in SMB2U. The disassembly itself marks the high-byte half
  (`+$7000`) as a guess, so confirm it in M3. There is no SMB1-style column
  pipeline, so SMB1's §R1 anxieties and its `--l2check` do not apply.
- **Horizontal and vertical levels** (`IsVerticalLevelFlag = $0425`) and
  **sublevels** (`SublevelLevelData*` at `$1DFE`, `PreviousLevelData*` at
  `$1EBB`).
- **Level data is interleaved with per-tileset code.** Banks `$24`-`$27`
  alternate `InitializeTilesetNN*` routines with `LevelData` blocks (the
  NES game's per-tileset PRG banks). Each tileset brings its own object
  generators, so "the level decoder" is really about 15 of them.
  `LoadLevelDataAndHeader` (`$20990B`) and `LoadLevelRoutine` (`$209C00`)
  are the entry points.
- `SMB3/Levels/` in the checkout (655 KB, 32 folders) is useful as a
  cross-check on the manifest's level-data bounds and for nothing else. No
  asset bytes go in this repo.

### 2.3 Compression: translate the decompressor, don't pre-decompress

`SMB3_GraphicsDecompressionRoutines` (`$20A1BE`, 187 lines) is a
command-byte LZ variant terminated by `$FF`, with four entry points (the
general buffer at `$7FA500`, the two world-roll-call tilemaps, and an
unreferenced `$7F0000` one) and 11 call sites. Its inputs are the eight
`CompressedTilemaps` blocks at `$3CC600`-`$3CEF00`, among others.

**Translate it like any other routine**, and import the compressed bytes
exactly as they are in the ROM. The alternative, decompressing inside
`RomImporter`, would make SMB3 the only game whose assets differ from the
cartridge's bytes, break the "tables are where `LDA.l` reads them" rule, and
give mods two formats to deal with. The port has no decompressor today (the
manifest's comment at line 69 says so for SMB1), so this is new code, but
it is a normal translation job.

### 2.4 Two music banks, swapped at runtime

The level bank is at `$0C8000` and the overworld bank at `$07C000`, both as
SPC upload streams. `SMB3_UploadMusicBank_Level` (`$008B47`) uploads
straight from ROM; `_Overworld` (`$008B63`) first copies the bank into
`$7F0000` and then **wipes `$7F0000`-`$7FBFFF`** afterwards. That wipe stops
short of `$7FFB00` and `$7FFF00`, but it is not harmless to anything else
that lives in that range. There are four call sites in the SMAS build (a
fifth, at listing line 3841, is in the standalone-only reset path next to
its own splash screen), on the map-to-level and level-to-map paths. `ISongProvider::UploadApuData` (the handshake
the title screen's sample swaps use) already covers this.

The shell's half is `Boot.cpp:2647`'s TODO:
`SMAS_UploadSMB3LevelMusicBank_Main` (`$008B37`) in `GameMode07`'s
`default` arm.

### 2.5 The H counter as a random number

`NorSpr09E_Podoboo_Status02` (`$298010`, listing line ~120548) latches
the H/V counter (`$2137`) and uses `$213C & 7` to jitter where its flame
spawns. A translated port has no cycle count, so **this cannot be
byte-exact.** It needs a decision (open question 2), a pending-Mesen-checks
entry, and the Podoboo's flame X masked out of any compare that goes near
a castle. Look for other `HCounter`/`VCounter` reads during P0.0; this was
the only one a grep found.

### 2.6 Save data

`SMB3_SaveGame` is **placed in the shell's bank `$00` at `$00922D`**, with
its labels at +`$42`, and has four call sites. It writes the world byte, the
128-byte `LevelsClearedBits` and more into the SRAM slot. On the way into
the game, `CODE_2081B5` unpacks the `$7FFB00` save buffer (lives, the
reserve/card items at `$7FFBBC`, the overworld sprites at `$7FFB04`, the
cleared bits at `$7FFB3C`) and then masks the cleared bits by world with
`DATA_218000`. The SRAM layout is in the `smas_sram_save_layout` memory
note. SMB3's slot is the big one, with a 262-byte template.

### 2.7 Build arms: read CLAUDE.md's rule, then these counts

| Conditional | Count | SMAS (USA) takes |
| --- | --- | --- |
| `(!ROM_SMASW_E\|!ROM_SMAS_E\|!ROM_SMB3_E) != $00` | 234 | **the `else` arm** (the `if` arm holds PAL code) |
| `(!ROM_SMB3_U\|!ROM_SMB3_E\|!ROM_SMB3_J) != $00` | 25 | **neither**: standalone-SMB3 only (reset prologue, `RTI` epilogues, own SPC upload) |
| `(... ) == $00` of the same | 12 | the `if` arm, which is the SMAS code (the demo exits, for one) |
| `(!ROM_SMAS_U\|!ROM_SMAS_J1) != $00` | 9 | **the `if` arm**, the opposite sense from the first row |
| `(!ROM_SMAS_U) != $00` | 4 | the `if` arm |

SMB1's M3e found the opposite-sense family the hard way. SMB3 has 13
instances of it.

### 2.8 `NULLROM` placements and padding

As in SMB2U: a `%ROUTINE_...(NULLROM)` means "at the current position", with
the USA address in the trailing comment, and `%FREE_BYTES` is padding. The
index handles both. A human reading the listing by eye will not.

### 2.9 The attract demo is SMB3's own title screen

SMAS's fourth demo launches SMB3, which runs its own curtain and scripted
title sequence. Pressing Start (three sites) or reaching the end of the
sequence exits with `JML SMAS_ResetToSMASTitleScreen_Main` or its `CopyOf`
twin when `RunningDemoFlag` is set. **So M1 (the title screen) also
completes the shell's attract-demo cycle.** `Cartridge` currently bounces
demo 3 back to the title.

---

## 3. libSoup work

Every item here goes in its own commit, before any SMB3 code, with **A/B
traces of SMB1, SMBLL and SMB2U byte-identical** against the previous build.
These are shared files; see section 10.

| Item | Why SMB3 needs it | Size |
| --- | --- | --- |
| **Re-armable V-IRQ** | 1.3 item 1. Instead of latching after the first IRQ, fire whenever the scanline counter passes the *current* VTIME and VTIME has been re-armed since the last fire. That is what the hardware does. | small |
| **An IRQ handler that spans scanlines** | 1.3 item 2 | medium; see below |
| **`$2180`-`$2183` WRAM port** | `SMB3_DMADataBlockToRAM` DMAs ROM to WRAM through the B bus (listing line 127246). The shell's version was translated as a copy, but this makes the DMA work as written. | small |
| **`$4202`/`$4203` multiplier (and `$4204`-`$4206` divider)** | one call site (listing line 100179) | small |
| **`$2137`/`$213C` H/V counter latch** | 2.5. It can only return a deterministic stand-in, so document it as such. | trivial |

Already there: offset-per-tile (SMB2U P0.4), the `$2134` product that the
`InitializeSelectedRAM` fill uses (`23efebb`), mosaic, windows, full colour
math, HDMA and general DMA in both directions.

**The scanline-spanning handler: proposed design.** Run the IRQ handler on
its own `Soup::Fiber`, and translate each `BIT $4212 / BVC -` as
`WaitForHBlank()`, which yields back to `PPU::RenderFrame`. The renderer
draws one more scanline, then resumes the handler. The fiber object already
exists, the translated handler keeps the listing's shape (three waits stay
three calls), and handlers that never wait behave exactly as they do today.
The cost is a new optional API on `Soup::IRQ` (register a *fiber-backed*
handler), so this is a libSoup contract change. It needs the user's go-ahead
(open question 4) and has to be additive: SMB1's, SMBLL's, SMB2U's and the
shell's handlers stay plain callbacks.

The first check for it is `Tools/OffsetPerTileSmoke`'s style: a synthetic
handler that force-blanks on one line and restores two lines later, with
the rendered rows asserted.

**Two more gaps found while building it** (both done in P0.1, see section
9). The status-bar split is useless without them:

- **`PPU::RenderFrame` read INIDISP, BGMODE, TM and TS once per frame.**
  A mid-frame force blank drew nothing black, brightness was applied to
  the whole finished frame, and a mid-frame BG-mode or layer switch waited
  for the next frame. All four are now sampled per scanline. A frame that
  *starts* force-blanked is still skipped whole, and a switch between Mode 7
  and Modes 0-6 mid-frame is still not modelled; SMB3 needs neither.
- **The IRQ runs once per *rendered* frame, not once per game frame.** The
  app renders once per host frame, after 0-4 catch-up game frames. That is
  fine for SMB3: its IRQ writes only PPU registers, a counter nothing reads
  (`$021C`), and its own split index (`$037C`), which the last split of each
  frame resets. But anything added later that makes an IRQ carry game
  state across frames would need the IRQ run on every game frame.

---

## 4. RAM model

SMB2U keeps all game RAM in Bus WRAM at real addresses, with generated
address constants (`Source/Games/SMB2U/Generated/Defs.h` from
`gen_defs.py`). SMB1 and SMBLL use C++ members plus a `RamMap.cpp`
registry. **Recommend SMB2U's model for SMB3**, for three reasons:

- it is blocking code, like SMB2U's;
- the RAM map is 1,339 lines, with named structures (`SMB3_IndividualPlayerData`,
  `SMB3_StripeImageUploadTable`, `SMB3_OAMTileSizeBuffer`), so a
  generated header saves a large amount of hand transcription;
- SMBLL's M1 lost days to registry bugs (a member registered at a label
  *name*, two members on one byte, an unregistered wipe), and SMB2U's model
  makes that whole class impossible.

**Decided 2026-09-24: SMB2U's model** (section 11, question 1).

---

## 5. Assets

New `AssetManifest.cpp` entries, **appended as a new SMB3 section at the
end** and never reordering anything. Run `ExtractAssets` again right away,
so the other sessions' builds don't stop on a missing asset.
`Game::SMB3` already exists in the enum (`AssetManifest.cpp:509`).

| Group | Where (placement addresses from `ROM_Map_SMAS_U.asm`) |
| --- | --- |
| Music banks | `$07C000` (overworld, `$1CFE` bytes) and `$0C8000` (level, `$3475`), `Kind::SpcUploadStream`. **Done at P0.3.** |
| Pure data bank | bank `$21`, all of it (9,582 lines, no code): one entry, sized from the index |
| Level data | the `LevelData` blocks in banks `$24`-`$27`, sized from the index, *not* from the gap to the next label (2.8) |
| Graphics | `$0CD000`, `$2D8000`, `$2E8000`, `$308000`-`$378000` (8 banks), `$388000`/`$38C000`, `$398000`, `$3A8000`, `$3D8000`/`$3DB000`/`$3DE000`, `$3E8000`, `$3F8000` |
| Palettes | `$3C8800`, `$3C9000` |
| Compressed tilemaps | `$3CC600`-`$3CEF00` (eight blocks) |
| Battle Mode results tilemap | `$38B800` |
| ~~Data tails of the code banks~~ | **Done at P0.2 as whole banks** (`SMB3_Bank20`-`SMB3_Bank2A`): SMB3's tables sit between its routines everywhere (the waits' stripe pointers in `$20` and `$22`, the level data between the tileset code in `$24`-`$27`), so per-tail entries would have meant hundreds. Whole banks also make every over-read land on the cartridge's own bytes. |

Several of these banks (`$38`, `$3C`, `$3D`) also hold SMB1/SMBLL/SMAS
content that already has entries. Check for overlaps before adding a
range, since the manifest is a flat table.

---

## 6. File layout

```
Source/Games/SMB3/
  Game.h / Game.cpp          init (CODE_208051), the fiber body, joypad, GetRand
  VBlank.cpp                 SMB3_VBlankRoutine, all seven path arms
  IRQ.cpp                    SMB3_IRQRoutine, all nine raster effects
  Generated/Defs.h           from Tools/Smb3Index/gen_defs.py (section 4)
  Common.cpp                 stripe upload, DMA helpers, decompressor, OAM reset
  TitleScreen.cpp            title, curtain, demo sequence, menu          M1
  Overworld*.cpp             map load, movement, OW sprites, map events   M2/M6
  LevelLoad.cpp              header, the per-tileset object generators    M3
  LevelGraphics.cpp          tilesets, palettes, tile animations          M3
  StatusBar.cpp              status bar, timer, cards, world/player text  M3
  Player*.cpp                physics, power-ups, collision, drawing       M4
  Sprites*.cpp               spine, status dispatch, collision, drawing   M5
  Enemies*/Bosses*.cpp       the ~186 families, by bank                   M5/M7
  Minigames.cpp              spade, card flip, sliding picture            M6
  Ending.cpp                 Peach rescue, world roll call                M8
  BattleMode*.cpp            the second engine                            M9
Tools/Smb3Index/             placement index + gen_defs                   P0.0
Tools/Smb3Probe/             headless probe, SMB3's own                   P0.4
```

**Give SMB3 its own probe** (`Tools/Smb3Probe`), as SMB2U did, rather than
adding modes to `Tools/Smb1PlayerProbe/main.cpp`. That file is the most
contended one in the repo.

---

## 7. Method

Read SMB2U plan §7 first, because all six points apply. Four SMB3-specific
additions:

1. **Build independent models early, and start with the pure ones.** Good
   first candidates, each of which is pure arithmetic with an obvious
   oracle: the decompressor (run it on all eight compressed tilemaps and
   compare the output with a Python model); `GetRand` (`$22E103`); the
   stripe-image uploader (`$29E8AB`); the IRQ's VTIME re-arm tables. The
   SMB2U session's `cpu65816.py` oracle (in flight, untracked; see
   section 10) runs listing code directly. Once it lands, it may be the
   cheapest oracle of all.
2. **Sweep over tilesets, not just levels.** The level decoder is really
   about 15 tileset-specific decoders (2.2). A level sweep that happens to
   stay in world 1 exercises three of them. Assert that each tileset's
   generator actually ran, which is SMB2U §7.2's "reaches the path" check.
3. **Label the non-byte-exact points before comparing.** The Podoboo's H
   counter (2.5) and anything else P0.0 finds that has no cycle-accurate
   translation need a mask in `compare.py`'s successor, set up before the
   first trace. Otherwise the first diff hides every real one behind it.
4. **Every tile number and palette literal goes in a named table**
   (CLAUDE.md, "Future goals"), so the faithful path is the future OBJ
   atlas's identity mapping. SMB3 has more sprites than the other three
   games combined, so this matters more here than anywhere else.

---

## 8. Verification

| Milestone | Gate |
| --- | --- |
| P0.0 | `Tools/Smb3Index/index.py --check` passes with every placement resolved and every PC gap closed (or each remaining gap listed with its reason). |
| P0.1 | The synthetic multi-split and HBlank-wait checks pass; A/B traces of SMB1 (`--set` traces, M2f), SMBLL and SMB2U are byte-identical. |
| P0.2-3 | Headless: game select → SMB3 → Start reaches `SMB3::Game::Init()`, `$7FFF00 == 8`, the level music bank goes through the SPC handshake, and the fiber survives a few hundred frames. |
| M1 | Title VRAM/CGRAM byte-exact against Mesen at fixed frames; the demo's length matches; both exits reach the shell. |
| M2 | World 1's map: BG tilemaps, CGRAM and the status bar byte-exact. |
| M3 | 1-1's `$7E2000` buffer and tilemaps byte-exact, for one horizontal and one vertical level. |
| M4 | A physics trace in the M2f shape, player columns only, over a scripted run of 1-1. |
| M5 onward | The trace grows sprite columns (SMB1's M3h shape); population sweeps per tileset (7.2). |

Ground truth comes from Mesen Lua traces (the `mesen_lua_trace_workflow`
memory note). The user runs them.

**The Mesen bridge** (`D:\SMAS Disassembly\tools\mesen\smas_bridge.lua`,
written by the SMBLL session on 2026-09-24; memory note `mesen-bridge`) lets
a session drive the user's running Mesen through files. Write
`bridge/cmd.txt` (first line `id <new id>`, then one verb per line) and read
`bridge/out.txt` and `bridge/status.txt`. The verbs are fixed data, never
run as Lua: `pad`, `wait`, `waitram`, `save`/`load` (savestates), `dump`,
`poke`, `shot`, `echo`, `stop`. It turns many of the checks above from
"write a Lua, ask the user to run it" into something a session can do
itself, **while the user has it running**. Four rules for SMB3's use of it:

1. **Ask first, and share it.** It is one channel. Check `status.txt`
   (`queue=0 busy=false`) before writing, use ids that say whose they are
   (`smb3-1`, `smb3-2`, ...), and never overwrite a queue another session
   is running.
2. **`dump` reads the CPU bus only** (WRAM, SRAM, ROM). VRAM, CGRAM and OAM
   are out of reach, so compare what SMB3 keeps in WRAM instead: the
   palette mirror (`SMB3_PaletteMirror`), the stripe-image buffers, the OAM
   buffer and the whole-level Map16 buffer at `$7E2000`. For anything only
   visible on screen, use `shot`.
3. **Its built-in probes are SMBLL's** (the always-on save probe, the
   `ending` verb, and the fields in the heartbeat line). Leave them alone.
   If SMB3 needs a probe of its own, propose a new verb to the SMBLL
   session or write a separate SMB3 script, rather than editing theirs.
4. **Script the inputs, then diff.** The M2f-style compare works unchanged:
   the same `pad` script into the port's probe and into the bridge, and
   `waitram` on SMB3's own state bytes to line the two up.

First SMB3 uses, in the order they become testable:

- **The status bar's two black lines** (P0.1's fiber IRQ): a `shot` of
  any level on the cartridge next to the port's render of the same frame.
  This is the check that settles whether the one-scanline-per-wait model
  is exact. It becomes testable at M3.
- **The Podoboo's alternating H-counter reads** (2.5 and P0.1): `waitram`
  on a Podoboo's spawn, then `dump` its flame's X over several flames. The
  alternation between the low byte and bit 8 should show as a pattern in
  `X & 7`. Testable at M7 (world 2's fortress).
- **The attract demo's length** (M1): `waitram $7FFF00 08` from power-on,
  then count frames until it returns to `00`.

---

## 9. Milestones

Ordered by the cartridge's own control flow, which is how the shell and the
other three games were done: title, then map, then level.

### P0: index, libSoup, skeleton, handoff

- **P0.0 `Tools/Smb3Index`.** Fork `Tools/Smb2uIndex` with the game as a
  parameter (the trial needed only file-name changes), and don't edit the
  SMB2U tree (section 10). Close the trial's gaps: the `incbin
  "...":6-` syntax, `base $000000`, `%InsertVersionExclusiveFile`, and the
  two ambiguous and 23 weak placements. Measure which revision the names
  are. Scan for every H/V-counter read. Port `gen_defs.py` to emit
  `Source/Games/SMB3/Generated/Defs.h`. **Needs no shared files**, so it can
  start while the other two sessions are busy. **Done 2026-09-24**, below.
- **P0.1 libSoup** (section 3): the re-armable IRQ, the scanline-spanning
  handler, `$2180`, the multiplier/divider, and the counter latch. Each is
  its own commit with A/B traces. **Done 2026-09-24**, below, together with
  the per-scanline INIDISP/BGMODE/TM/TS that the status bar needs.
- **P0.2 `Games::SMB3::Game` skeleton:** `CODE_208051`'s SMAS arm up to
  the title call; the three waits; `SMB3_PollJoypadInputs`; `GetRand`;
  `ResetSpriteOAMRt`; the full VBlank routine (seven paths); the full IRQ
  routine (nine raster effects); the stripe uploader; the DMA helpers;
  the decompressor; and the debug alternate entry (SMB2U §4.3).
- **P0.3 Shell handoff:** `kGameX2SMB3 = 8` in `Cartridge`'s four places
  plus `DebugLaunchSMB3`; `Boot.cpp:2647`'s TODO becomes the `$008B37`
  upload; `Boot::AudioSampleData` gains both SMB3 music banks, and
  `main.cpp` loads them.
- **P0.4 `Tools/Smb3Probe`:** `--shell`, `--frames`, `--shot`, `--ram`,
  `--poke`, in the shape of `Smb2uProbe`.

### P0.0 results (2026-09-24)

`py -3.13 Tools/Smb3Index/index.py --check` passes. Everything below is
reproduced by that command and by `revision.py`; details in
`Tools/Smb3Index/README.md`.

- **Every live label has an address: 11,221 of 11,221** address-named
  labels on a live SMAS (USA) arm (the trial reached 9,125). `--check`
  now fails if any is missed, because a missed label is simply absent from
  `labels.json` and absence failed nothing before.
- **12,369 labels checked against the cartridge's bytes, 0 failures;**
  196 ROM-verified routine entries and **159 asset-table file starts** all
  agree with the sizer.
- All 248 placements are confirmed: 198 found in the ROM, 50 sized (bodies
  that open with an `incbin` or a pointer table). The 27 unplaced bodies are
  the standalone build's `CUSTOM_` routines.
- The trial's gaps turned out to be five things SMB2U's listing never used:
  open-ended `incbin` ranges with **hex** bounds, a `base $000000` block
  (the roll call's sprite tables, whose labels are offsets), `..` sublabels,
  `%InsertVersionExclusiveFile`, and ~160 files the checkout lacks, which
  are sized from the disassembly's own extraction table
  (`SMAS/AsarScripts/AssetPointersAndFiles.asm`) or, for the two music
  banks, by walking the SPC upload stream in the ROM.
- **One region guess was wrong**, and the sizer caught it:
  `RT08_SMB3_LevelData` sits at `$27E5B0`, not the `$27E5A7` a neighbour's
  shift suggested (that address is `$FF` padding). Region inference is now
  subordinate to the sizer.
- **The names are SMAS+World (USA)'s** (1.2), and **twelve build arms run
  different code in SMAS (USA)**, all of them the opposite-sense
  `(!ROM_SMAS_U|!ROM_SMAS_J1)` family (2.7). Among them are three retail
  bugs the port keeps: the stomp-chain sound's `ORA $05F5,y` (listing
  line 64342), a 16-bit index missing its `AND #$00FF` (line 123088), and a
  status-bar IRQ arm with one HBlank wait fewer than the later revision's
  (line 102554). That last one feeds straight into section 3's IRQ design.
- **The Podoboo is the only H/V-counter reader** in the game (2.5).
- `Source/Games/SMB3/Generated/Defs.h`: 876 RAM addresses, 221 shell
  RAM/SRAM addresses, 489 constants, 104 registers and 17 structs. It
  compiles cleanly under MSVC `/W4`. It isn't in any CMake target yet;
  P0.2 adds it.

### P0.1 results (2026-09-24)

All in `Source/Core`, checked by the new `Tools/RasterAndIoSmoke` (39
checks, each against documented hardware behaviour):

- **`Soup::IRQ`** fires when the scanline counter reaches `VTIME + 1` and
  fires again if the handler re-arms VTIME to a later line; a passed line
  waits for the next frame. A match while a handler is suspended is latched
  and taken when it returns. **`SetHandlerMayWaitForHBlank(true)`** runs
  handlers on one long-lived `Soup::Fiber`, and **`IRQ::WaitForHBlank()`**
  inside them costs one scanline per call after the first (the first is
  the HBlank the IRQ fired in). `FinishFrame` finishes a handler still
  waiting at the bottom of the screen, so none carries into the next
  frame. The smoke test's model of SMB3's status bar blanks exactly two
  lines. With the mode off (the default, and every existing game),
  handlers run as before and `WaitForHBlank()` does nothing.
- **`PPU::RenderFrame`** samples INIDISP (force blank and brightness),
  BGMODE, TM and TS per scanline (section 3).
- **`Soup::Bus`** owns `$2180`-`$2183` (the WRAM port, including DMA into
  it) and the multiply/divide unit (`$4202`-`$4206` in, `$4214`-`$4217`
  out). `Bus` is now non-copyable, because its own registers capture
  `this`. Nothing in the repo copied one.
- **`PPU::SetHVCounterSource`** backs `$2137`/`$213C`/`$213D`/`$213F`,
  including the read flip-flops. One finding for P0.2: a latch does *not*
  reset the flip-flop, only `$213F` does, and SMB3 never reads `$213F`. So
  on the console the Podoboo, which latches and reads `$213C` once per
  flame, gets the low byte and bit 8 **on alternate flames**. The port
  reproduces that, and the frame-counter stand-in (question 2) only
  supplies the values.

**A/B: byte-identical.** Clean `HEAD` (a separate worktree) against `HEAD`
plus these changes, over 21 outputs: SMB1's M2f trace and its four `--set`
traces, SMBLL's live-sprite trace and `--frames` checksums, the SMB2U shell
run with four screenshots, and a new scratch harness that drives the real
shell menus into SMB1, SMBLL and SMB2U and hashes **every rendered frame**
(976, 1,103 and 279 distinct frames respectively) plus all of WRAM every
30 frames. The baseline was checked reproducible first. Every target
builds, the app included, and `FiberSmoke` and `OffsetPerTileSmoke` still
pass.

Found on the way, not SMB3's: the probes' shell screenshots (`--demo --at
N --ppm`) are always black, because the probes never load the title-screen
assets (`ShellAssets::hasTitleScreen` stays false) while the app does. The
harness loads them the way `main.cpp` does.

### P0.2 and P0.3 results (2026-09-24)

`Source/Games/SMB3/`, in SMB2U's shape (fiber, Bus WRAM, generated
`Defs.h`):

- `Game.cpp`: `SMASSMB3Reset`'s SMAS arm, `CODE_208051` up to the title
  call, `CODE_20801F`'s wait and the cutscene wait, the joypad poll,
  `GetRand`, `ResetSpriteOAM`, the H/V counter stand-in, and the debug
  entry (`Entry::AfterTitleScreen`).
- `VBlank.cpp`: all seven paths and everything under them.
  - `CODE_20F651`'s uploads: animated tiles, Battle Mode, the BG3 fill,
    the `$023E` queue and the palette, then the OAM compress and DMA.
  - Both scroll writers, with every Layer 2/3 variant.
  - Bank `$29`'s row and block uploaders, the stripe uploader and the APU
    port writer.
- `IRQ.cpp`: all nine raster effects.
- `Common.cpp`: the VRAM fills, the VRAM DMA helper and the decompressor.

The stubs are:

| Stub | Milestone |
| --- | --- |
| The title screen past its first wait | M1 |
| `CODE_2080B9`, the map | M2 |
| Battle Mode's boot | M9 |
| The spade/sliding-picture games' NMI half, and `CODE_29EAA5` | M6 |
| The roll call's uploads | M8 |

On the shell side:

- `Cartridge` has `case 8` everywhere, plus `DebugLaunchSMB3`.
- `LaunchGame` turns fiber-backed IRQ handlers on for SMB3 only, and
  `ReturnToShell` turns them off.
- SMB3's attract demo still bounces back to the title, because the demo
  *is* SMB3's title screen (M1).
- `Boot`'s GameMode07 does the `$008B37` level-bank upload, and
  `AudioSampleData` carries both banks.
- The manifest gains the code banks and the two music banks (re-import the
  ROM once).

Verification. All of it is scratch harnesses for now; P0.4's probe is
where the lasting ones go.

- **The gate.**
  - Game select → SMB3 → Start reaches the fiber with `$7FFF00 = 8`.
  - GameMode07 hands the SPC the level bank (seen at `UploadApuData`).
  - Over 400 frames there is a VBlank and a yield each frame, the stack
    high water is 12 KB, and exactly one stub is reached (the title).
  - Checked against expected values: the init's VRAM fill, the OAM reset
    (the buffer, then OAM itself via the VBlank's DMA), and the title
    music reaching port 2.
  - `GetRand` matches an LFSR model for 50 VBlanks from the title's seed.
- **The raster IRQ.**
  - The status bar split blanks exactly two lines (193 and 194).
  - The airship takes five IRQs in one frame (four re-armed parallax
    splits and the status bar).
- **The decompressor.** All nine compressed sources (eight tilemaps in
  bank `$3C` and Battle Mode's in `$25`) are byte-identical to an
  independent Python model, and to the cartridge's own `$20A1BE` run on the
  SMB2U session's 65816 oracle (`Tools/Smb2uIndex/cpu65816.py`, imported
  read-only). The final source pointers match too.
- **The VBlank and IRQ against the cartridge's code.**
  - Tested on 40 staged states, run through `$20F000`/`$20F304` on the
    oracle and through the port from the same WRAM/VRAM/CGRAM/OAM. They
    cover every VBlank path, each upload queue, the drawbridge, the
    P-switch branch, the BG3 fill, every Layer 3 scroll variant, the
    Battle Mode uploads, `$7E3955`, `$0427`, and every IRQ arm and split.
  - All 40 are identical in WRAM, VRAM, CGRAM, OAM, and **the ordered list
    of every CPU register write**.
  - The compare catches a planted one-bit VRAM change and a changed
    register value. The port-side hooks are
    `Game::DebugTraceRegisterWrites` and `DebugRunVBlank`.
- **A/B: byte-identical.** The comparison was:
  - baseline: the working tree with only these shared-file hunks
    reverted, so the other sessions' pending edits are on both sides;
  - against: the same tree with them.

  All 21 outputs match: SMB1's M2f and four `--set` traces, its two
  screenshots, SMBLL's live-sprite trace and checksums, the SMB2U shell
  run with its screenshots, and the scratch harness's hash of every
  rendered frame through the real menus into SMB1, SMBLL and SMB2U. The
  attract cycle reaching demo 3 was checked separately: GameMode09 picks
  it, it bounces straight back to the title, and SMB3's module never runs.
  `FiberSmoke`, `OffsetPerTileSmoke` and `RasterAndIoSmoke` pass.

Findings worth keeping:

- **The minigames' VBlank path (`$40`) never releases a wait.** The main
  code sits in `CODE_20801F`'s loop for the whole sliding-picture game,
  until the game's exit clears `$0427`. So the three-yield model holds, and
  the watchdog only warns.
- **`CODE_20CFD9`'s gate is `CMP #$FF / BEQ / BPL`.** The BPL tests
  `$02D3 + 1`, so `$7F`-`$FE` go on, not "bit 7 set".
- **Battle Mode's second and third uploads start with `STX $420B`**, using
  whatever X the sprite-tile block left, truncated by `SEP #$10`. That is
  channel 0 only when that block didn't run. It is translated with X
  tracked.
- **`Soup::DMA`'s `$43x0`-`$43x4` are write-only** (they read back 0).
  An oracle compare must stage states where every DMA that fires has been
  fully set.
- **The title screen seeds the RNG** (`$0782 = $88`). Until M1 the RNG is
  all zero, and an LFSR at zero stays there.

### P0.4 results (2026-09-24)

`Tools/Smb3Probe` now holds the checks P0.2-3 were verified with, moved out
of scratch files:

- `--check` asserts the gate;
- `--demo3` checks the attract cycle's SMB3 demo;
- `--oracle-dump` plus `oracle_check.py` run the cartridge's own
  decompressor, VBlank and IRQ code on the 65816 oracle and compare;
- the default run has `--shell`, `--skip-title`, `--frames`, `--shot`,
  `--ram`, `--poke` and `--press`.

All pass (see its README). From M1 on, every milestone should add oracle
states for the routines it translates, not only end-to-end traces.

### M1 results (2026-09-24)

The title screen is complete. It is in two files.

`TitleScreen.cpp` (Unit 1) holds `SMB3_ProcessTitleScreen` and its eight
states. These cover:
- the screen: the graphics DMAs (one of them carrying the listing's own
  "Glitch" size), the curtain tilemap, the backdrop rows, the palettes and
  the copyright;
- the fade in and the curtain;
- the two brothers' input scripts and the sequencer: the logo drawn a stripe
  a frame, the drop, the shake, then bank `$29`'s fade;
- the "3" flash;
- the 1P/2P/Battle menu, with its pad-2 and Battle Mode rules and idle
  restart;
- the skip-to-menu path through the title's own wait (the third yield
  site);
- the five SMAS exits (Start, X, Y, the menu's timeout, a demo's Start).

`TitleSprites.cpp` (Unit 2) holds the scene's sprite engine. Mario and Luigi
run, jump, glide with the tail, skid, look up (which launches the other
brother), kick, carry and turn with the shell, and shrink. The six title
sprites are there (the leaf, the Goomba, the Buzzy, the shell), as are the
menu's walking Koopas and `SMB3_DrawCutscenePlayerSprites` /
`SetPointersForCutscenePlayerGraphics`, which the ending will reuse.

The graphics, palette and compressed-tilemap banks were added to the
manifest (re-import). SMAS's attract demo for SMB3 now runs the real title
and leaves by itself after 3,507 frames.

**A shell bug found on the way:** `SMAS_LoadSaveFileData` copies `$120`
bytes into `$7FFB00`, not `$20`. It stores `$20` at `$0E` and `$01` at
`$0F`, then compares with `CPX.b $0E` while X is 16-bit. The port copied
`$20`, so SMB3 never received the rest of its save slot. It reads its menu
option set from `$7FFC03` and showed a cursor at index `$FF`. The fix is in
`Boot::GameMode08`. No other game reads past `$7FFB1F`.

**Verified against the cartridge's own code.** `Smb3Probe --oracle-title`
samples a real title run at the states each routine sees. It dumps the
state, runs the port's routine (`Game::DebugCallRoutine`) and puts WRAM
back. `oracle_check.py` then runs the ROM's routine from the same state on
the 65816 oracle. **233 of 233 samples are identical** in WRAM, VRAM, CGRAM,
OAM and ordered register writes. They cover:
- the screen loads;
- the curtain, scene and menu states, including cursor movement and a
  staged state 4;
- 30 sequencer steps;
- both halves of the fade;
- the "3" flash;
- both input scripts;
- 60 frames of the scene's sprite engine, 6 behind the curtain and 20 of
  the menu's enemies.

The oracle was first run with the sprite engine stubbed on both sides (for
Unit 1 alone), then with it real.

- **Two things are excused, both register leftovers.**
  - `SMB3_ExecutePtr` leaves the caller's Y in `$03`, and the port does not
    carry registers between routines, so routine states mask `$03`. It is
    the one byte excused, and nothing reads it before rewriting it.
  - The port does write `$00`-`$02` (the jump target and its bank),
    through `Game::ExecutePtrAbsoluteScratch`.
- **`Tools/Smb3Index/reach.py`** (a fork of SMB2U's, resolving `namespace`
  labels) measured the title at about 2,900 listing lines. That count stops
  at state 7 (`CODE_20B940`, the debug mode), which the SMAS arm made
  unreachable with `NOP #5`.

Still to do for M1's gate, on the cartridge:
- the title's VRAM/CGRAM at fixed frames against Mesen (the bridge can take
  the CGRAM mirror at `$1300`; VRAM needs a Lua or a `shot`);
- the demo's length (3,507 frames here).

### M2 results (2026-09-24)

World 1's map loads and sits on screen with its tiles animating. The map
engine (`CODE_2380AB`: the player, the map sprites, the processes, the
"WORLD 1" box's display) is M6's and is the one stub the map reaches, so
Mario is not drawn yet. Three new files:

- `Overworld.cpp`: `CODE_2080B9` (a new game's map) and `CODE_29A700`;
  `CODE_2080E5` (every return to the map) with the overworld music bank
  (`SMB3_UploadMusicBank_Overworld`, `$008B63`, a shell routine: DMA to
  `$7F0000`, the SPC handshake, then the `$2134` fill) and the `$7FFB00`
  unpack; `CODE_208251`, the load proper (the layout loader `CODE_29BE21`
  with its cleared-level pass, the floor attributes, the column loader
  `CODE_209C85` and both of its paths, the stripe images, the borders
  `CODE_2A8B4B`, the "WORLD n" box, the map music, the graphics DMAs); the
  frame loop `CODE_20843B`; and `SMB3_OverworldTileAnimations`.
- `StatusBar.cpp`: `CODE_29EAA5` (the P-meter, coins, lives, score and
  timer) with `SMB3_UpdateLevelTimer`, the cards `CODE_20F58D`, and the
  player letter and world number.
- `LevelGraphics.cpp`: the palette loader `CODE_29C82B`, every arm (the
  map, a level's tileset, the spade game, Battle Mode).

**Three retail details kept on the way**, each found by the oracle or by
reading for it:
- A coin 1-up shows " 5" on the coin counter for a frame: `CODE_29E6E0`
  makes the digits from A after `LDA #$05 / STA $1203` (the 1-up sound).
- The layout loader's world-8 attribute mark only reaches the first
  screen: after it, `$D8` is set to `$2E` itself, so the mark lands on the
  tile and is overwritten at once. Its cleared-panel check also reads
  `[$D8],y` with the search's Y, not the tile's offset.
- With no darkness, the load branches past `CODE_20843B` to `CODE_208452`,
  so the first pass of the frame loop skips the brightness write.

The overworld bank's DMA copies `$2800` bytes (the ROM's immediate), not
the stream's `$1CFE`; the tail is wiped with the rest.

**Verified against the cartridge's own code.** `Smb3Probe --oracle-map`
drives the title into world 1's map, then calls each routine from the map
loop's state with a staged variation on top. It covers:
- every world's layout, with and without cleared levels (the cleared pass
  rewrote 10-26 tiles in each of the four worlds staged with them);
- all 19 tilesets' floor attributes and palette arms;
- horizontal and vertical column loads;
- every stripe image the load sends;
- the status bar's digits, 1-ups and caps, and the timer's hurry-up, borrows,
  floor and both stop flags;
- the tile animation's frames and world 8's dark screen;
- **the whole load**, from `CODE_2080E5` (with and without the unpack) and
  from `CODE_208251`, for all eight worlds, up to the frame loop.

The cartridge side returns at `CODE_20843B`/`CODE_208452` through a hook.
**148 of 148 samples are identical** in WRAM, VRAM, CGRAM, OAM and ordered
register writes; a whole load is about 1,400 writes. Only the music upload
is outside the oracle, since it is the SPC700's handshake. `--check` covers
it end to end instead: the bank reaches the SPC, `$7F0000`-`$7FBFFF` is
zeroed, and the map music goes out.

Still to do for M2's gate, on the cartridge: world 1's map VRAM (BG1/BG3
tilemaps) and CGRAM against Mesen, once the title's compare is run.

### SMB3 release candidate 1 (2026-09-26)

With M8 and M9 in, SMB3 is code-complete: the only stubs left are two the
cartridge cannot reach (the title's debug mode, and a `CODE_20CF66` entry
past its table), plus M7's five retail-crash stops, which no level reaches.
On the merged tree: `--check` passes, M5's cartridge trace is IDENTICAL,
`sprite_dev` is 32,346/32,346 identical with nothing untranslated, and the
whole-level sweep reaches no stub in any of the 211 levels. It is a release
candidate, not complete: by the project's rule that word waits for outside
testers. The port as a whole is **version 0.8** (`project(SMASPort VERSION
0.8.0)`, shown in the window title).

### M9 results (2026-09-26)

Battle Mode, both ways in: the title menu's Battle, and the duel two players
start on the 2-player map.

- **The engine** (`LevelEngineM9a`-`d.cpp`, four agents): the per-frame
  spine (`SMB3_BattleMode_ProcessBattleMode`, the players, the rounds, the
  results screen, the cards), the Battle sprites and their statuses, the
  collisions, the POW, the spawner, and the five-coin win. M9d forwards
  two routines Game already has (`$29C82B`, `$008B47`) through `HostCall`;
  the decompressor and the WRAM DMA take register arguments, so they are
  register-level copies.
- **The Game side** (`BattleMode.cpp`, one agent): the boot and main loop
  (`SMB3_BattleMode_BootUpBattleMode`, `[[noreturn]]`: CONTINUE loops,
  QUIT is `ExitToShell`), the map duel (`CODE_2086C5` in `LevelFromMap`,
  `BattleStage_CODE_209473`, `LevelDone` split at `$208F7C`), and the
  loader's tileset `$12` arms (`LevelLoadBattle.cpp`, 14 members).
- **An engine the scope missed**: the map duel runs `CODE_23E190` every
  frame, a bank-`$23` engine of its own (`$23E000`-`$23FA2B`) the boot-rooted
  walk never reached. The Game-side agent scaffolded it
  (`LevelEngineM9Duel1`/`2.cpp`, 131 routines) and two more agents
  translated it.
- **Found on the way**: Battle Mode's graphics DMA reads `$3DA000`-`$3DBFFF`
  in one go, and the blank `$3DA800` block between two assets was unmapped
  (new manifest entry `SMB3_GFX_Bank3DBlank`: **re-import the ROM**); the
  map engine now gets the X and Y `OverworldTileAnimations` leaves
  (`SMB3_ExecutePtr_Long` stores Y into `$05`); and the boot's `$0500`
  clear is `DEY / BPL` from `$9D`, so it clears only `$059D` -- a retail
  quirk, kept.
- The probe grew `--press2`, `--hold F-T:BTN`, `--hold2` (both pads) and
  `--audio` (the SPC700 in lockstep: the results screen waits for the sound
  engine's echo on `$2142`).

**Verified against the cartridge's own code.** Each engine unit to coverage:
M9a 1,144 staged states plus 8,024 end-to-end frames (Mario's and Luigi's
match wins, the results screen, CONTINUE and QUIT), M9b 7,130 of 7,132
(the two are a table overrun no retail game reaches and a retail crash),
M9c 3,681, M9d 459, the duel engine 3,636 + 3,985 -- all identical. End to
end, the cartridge's own Battle Mode and duels run on the oracle from the
port's state with the real VBlank every frame, WRAM/VRAM/CGRAM/OAM/SRAM
compared: title to Battle, two matches, 2,908 frames; three duels, 9,206
frames; all identical.

### M8 results (2026-09-26)

The ending: after Bowser, Peach's room and her letter, the roll call of all
eight worlds, THE END, PUSH START, and the pause menu's QUIT / SAVE&QUIT back
to the SMAS title (`Ending.cpp`, `LevelEngineEnding.cpp`, the roll call's
two VBlank uploads in `VBlank.cpp`). Most of what it calls already existed
(the decompressor, the Layer 2 background buffer, the stripe uploader, the
pause menu); `LevelSetup::CODE_22E134` was split at `CODE_22E1C5`, which the
roll call enters with a 16-bit A. Verified: 5,692 routine states identical,
and the cartridge's whole ending run on the oracle frame by frame against the
port -- Mario 7,939 frames, Luigi 2,639, the menu's save and reset 195 -- with
0 differences.

### M7 results (2026-09-25)

Every sprite in SMB3 is translated. Worlds 2-8's enemies, bosses and
platforms join world 1's: the giant enemies, the Thwomps, the Sledge and
Fire Bros, Boo and the Hot Foots, the Stretches, Boss Bass, the Kuribo's
shoe, Chain Chomps, Big Bertha, the Lava Lotus, the Roto-Discs and fire
jets, Lakitu, the Angry Sun, the pea and outline platforms, the giant
?-blocks, the Bob-ombs, the Pile Drivers, the Metal Lugnut and Bowser.

- **Scope from the tables, not a list.** M5 named world 1's sprite IDs by
  hand and missed every sprite that is spawned rather than placed (the goal
  sphere, the Bullet Bill, the Rocky Wrench, the big cannonball), which is
  what play-testing found. M7 walked every entry of the three per-ID tables
  (Status01, Status02, `DATA_288438`) with `routines.py`, resolving the
  listing's `%SetDuplicateOrNullPointer` aliases (55 routines are reached
  only through them: the Hot Foots, Stretches, pea platforms, giant
  ?-blocks, air currents...). 600 members in `LevelEngineM7a`-`h.cpp`,
  translated by eight parallel agents; the declarations were appended to
  the generated `.inc` files (regenerating them would drop the hand-added
  entries) and every ID's case was filled in the three per-ID switches
  before the agents started, so no two edited the same switch.
- **Five deliberate stops**, each a retail crash: sprite `$02`'s RTS,
  `$1C`'s `CODE_288FAF` RTS into a JSL frame, the Wandering Hot Foot's
  (`$45`) `JSR` into an RTL (confirmed on the oracle: the cartridge returns
  into `$42:B6BB`), `$B3`'s `JSR` into an RTL, and the unused card items'
  (`$21`-`$23`) `CODE_20F58A`. No retail level places any of them and
  nothing spawns them (the only `LDA #$45` in the listing is a colour).
- One routine discards its caller's return (`CODE_28ED67`, `PLA / PLA /
  JMP`), and every call site of `CODE_28ED19` checks `Unwound()`.

**Verified against the cartridge's own code.** Each unit ran its sprites'
levels and staged the paths no level reaches, to coverage (every routine
entered): about 250,000 states, all identical except 26 in one level that
read the H/V counter (section 2.5, not modelled) and the five crash stops.
Then, on the merged tree:
- **The table audit**: all 180 Status01 and Status02 entries have a case;
  the 43 `DATA_288438` entries without one are `$00xxxx` data, not code.
- **Every level played**: `build/m7_sweep/sweep.py` forces each of the 211
  levels and sublevels in the load sweep, runs with star power and carries
  the camera through the whole level (the player poked a screen on every
  60 frames), and collects every stub reached: **none**. The sweep is shown
  able to fail: on the pre-M7 build it reports the Fire Snake in 2-1 (its
  first, start-of-level-only version reported nothing there either, so it
  was thrown out).
- **The regression**: `sprite_dev`, all **32,346 states identical**, 0
  SKIP -- the 267 `$64` skips are gone.
- `--check` passes, and M5's cartridge trace is still IDENTICAL.

### M6 results (2026-09-25)

World 1's map is a game. Mario and the Hammer Bros walk the map, the Toad
houses and the spade panels open, the item box works
(every item, the hammer breaking rocks, the whistle, the anchor, the music
box), the airship flies off and lands when a level is lost, the game over
screen runs, and a boss's wand leads to the king's throne room, Peach's
letter and world 2's map.

- **Eight more `LevelEngine` files, 368 routines**, by seven parallel
  agents: `LevelEngineMap20/23/29a/29b.cpp` (the map engine `CODE_2380AB`
  and its processes, the map sprites, the warp whistle, the canoe, the
  airship, world 8's darkness window, the item inventory `CODE_29D8E0`,
  world 5's cloud, the map's tile animations, and the pause menu
  `CODE_29EBB7`/`CODE_29EBF7`), `LevelEngineMinigames.cpp` (the sliding
  picture and N-spade card games), `LevelEngineSpadeIntro.cpp` (the spade
  panel's intro room), `LevelEngineGameOver.cpp` (the game over's map
  routines) and `LevelEngineThrone.cpp` (the throne room `CODE_29C280` and
  Peach's letter `CODE_29C6FA`).
- **Game's side**: the flows those rooms block in -- the two minigames,
  the spade intro, the game over (`CODE_20916F`/`CODE_209186`), the next
  player's turn, and the throne room `CODE_208FC2`, which returns to
  `CODE_2080B9` with the world one higher -- plus `SMB3_SaveGame_Main`
  ($00922D, with its retail quirk: the caller's `$00`/`$01` come back
  swapped, from a 16-bit push and two 8-bit pulls). The level loop's pause
  (`CODE_208DFE`/`CODE_208E19`) now runs the menu.
- **`RegisterMachine` grew two hooks**: `WaitForVBlank()` (a register-level
  routine's own wait, `JSR CODE_20801F`, yields Game's fiber through
  `Game::EngineWait`) and `HostCall()` (a call into a routine Game owns:
  the save, and the `JML` to `SMAS_ResetToSMASTitleScreen`, which is
  `ExitToShell`). Under `DebugCallRoutine` both stop the state
  (`DebugHostStop`) instead, since there is no fiber there.
- **A real bug the throne room exposed**: Game tracked NMI enable in
  `nmiEnabled_`, which only `WriteNmiTimen` set, so a register-level
  unit's own `$4200` write never reached it. `CODE_29E29D` (the fade in)
  turns the NMI on itself, and after the throne room's `STZ $4200` the
  first wait spun forever. The other three callers of `CODE_29E29D` had the
  NMI on already, which hid it. `Game::TraceIo`, which sees every unit's
  I/O writes, now keeps `nmiEnabled_` in step.
- More routines discard their caller's return: `CODE_29B6E0` (and
  `CODE_29B6DA`, which falls into it), `CODE_29B879` (a `PLA / PLA / JMP`),
  and the card game's row states. Every call site checks `Unwound()`.
  `CODE_2AFCE7` and `CODE_2AFD75` tail-call each other about 450 deep;
  that is left as plain C++ recursion.
- Entry 0 of the pause menu's `DATA_29EC0E` is `$0000`, a jump into low
  RAM; it stops with `Untranslated`, and an index past 3 with
  `DispatchOverrun`.
- **Not in M6**: the 2-player map's duel (`CODE_2086C5`) and a Battle Mode
  stage (`CODE_209473`) are Battle Mode code, so they moved to M9.

**Verified against the cartridge's own code.** `player_trajectory.py
--map 1` runs the map loop on the oracle for all eight worlds with a random
controller, starting from the cartridge's own `InitOverworld` and map load:
**52,000 states, all identical** (the map engine, the inventory, world 5's
cloud, its second inventory call, the tile animations and the status bar).
Each agent also staged the paths a random controller never reaches, as
multi-frame runs on the cartridge: every map process, the whistle's five
states, the airship, the Hammer Bros, the canoe, every item for both
characters, every pause-menu state, both minigames through a win, the spade
intro, the game over, and the throne room in every world. That is
**64,454 staged states, all identical** (14 more are expected stops:
12 staged pause states past `DATA_29EC0E`'s end and two waits a
single-frame state cannot cross). After integration all ten sets were
replayed on one build, M5's `sprite_dev` among them (32,079 identical,
the same 267 sprite-`$64` skips). `--check` now walks world 1's map for
real (the WORLD 1 box, Right, Right, Up, Up, A) into 1-1. M5's cartridge
trace is still IDENTICAL, 300 frames x 94 columns: its staging now walks
onto 1-1 too, since a poked process `$0F` reached the live map engine's
table before the loop's exit check. A headless run through the throne
room (1-1 entered with `$073D` set) shows the king's text, Peach's letter
and world 2's map.

**The harness** now compares SRAM (`cart_sram.bin`), and carries VMAIN
(`$2115`, write-only) through a state as `vmain.txt` and through the
generators' frame-to-frame runs as `cart_vmain.txt`. Before that, 415 of
the minigames' states differed only because the oracle started VMAIN at
0 and the port at `$80`.

**The gate** (world 1 end to end, airship included) is the user's to run
on the cartridge.

### M6 play-testing fixes (2026-09-25)

The user played world 1 in the Release build. Everything reported was
fixed the same day, each checked against the cartridge's own code:

- **"MARIO START!" flashed for one frame.** It is a loading screen
  (`SMB3_Bank47Graphics_Sprite_LoadingLetters`, drawn by `CODE_2A82EA`)
  that stays up while the level music bank goes to the SPC700 with the
  NMI off. The port's upload took no game time. `ISongProvider` now
  reports `LastUploadSeconds()` (the emulated handshake's time), and
  `Game::IdleThroughApuUpload()` spends it in frames without a VBlank after
  both music uploads: 27 frames for the level bank. (`SpcSongProvider`'s
  step is 32 SPC clocks, not the 64 its comment said; the Mesen
  calibration is 54 frames for the 31,900-byte main-sample bank.)
- **The spade panel went black.** `LevelLoad.cpp` still had the tileset
  `$0F`-`$11` arms of the loader's three tables as `Untranslated` from M3:
  `SMB3_InitializeTilesetXXLevel_Minigame_Main` and the spade rooms'
  resizable and static objects (13 routines, `LevelLoadBank23.cpp`). The
  five intro rooms' loads are identical to the cartridge's
  (`--oracle-levels --level 219649:15 ...`, with and without
  `--load-phase`). The M6 audit had grepped for `Stub(` only.
- **Boom Boom left no goal sphere.** ID `$4A`'s main
  (`SMB3_NorSpr04A_GoalSphere_Status02_Main`) was missing; 6,468 staged
  cartridge frames of the defeat through the level's end, identical.
- **A background row showed above the status bar.** `Soup::IRQ`'s
  fiber-backed handlers (SMB3 only) were resumed one row late: V-count
  line 0 is not displayed, so a VTIME match starts row VTIME - 1 and a
  handler's first HBlank wait releases at its end. A Mesen screenshot of
  world 1's Toad house shows rows 192-193 blanked for VTIME `$C0`; the port
  blanked 193-194. Now the split rows match the cartridge's screenshot
  exactly, on the map too. Run-to-completion handlers (SMB1, SMBLL, SMB2U)
  keep their pixel-checked boundary.
- **The airship: Bullet Bills and cannonballs missing, a ?-block stuck
  bumping, the boss room auto-scrolling.** One cause: the Bullet Bill's
  main (IDs `$78`/`$79`) was untranslated, and `Game::RunLevelEngine`
  turns an `Untranslated` into a silently shortened frame -- so from the
  first shot every frame's `CODE_278FC1` stopped at the Bill's slot: the
  Bills froze and filled the slots, the block-bump queue never ran, and
  the pass's tail (`CODE_2790DF`, `$055F`) never ran, so `CODE_23C1E7`
  never cleared the auto-scroll in the boss room. The Rocky Wrench (`$AD`)
  and the big cannonball (`$B0`) were missing too. Checked on 40,000 of
  world 1's airship frames, 39,522 on the other airships and tanks, 24,000
  on a tank, 25,200 with the big cannons and ~3,500 staged, all identical.
- **The Pile Driver Micro-Goomba (`$6B`)**, the same shape, followed.

**The lesson is M5's scope**: it listed world 1's sprite IDs by hand, and
the list missed every sprite that is spawned rather than placed ($4A, $78,
$AD, $B0). M7 takes every entry of the three per-ID tables instead.

### M5 results (2026-09-25)

World 1's enemies live. In 1-1 the Goombas walk and are stomped, the
?-blocks give their coins and power-ups, the Paratroopas bounce, the Venus
Fire Traps rise and spit; the fortress's Dry Bones, Boom Boom, Podoboos and
Roto-Discs, the airship's cannons, propellers, anchor and Larry, the Hammer
and Boomerang Bros, the platforms, the end-of-level card, the mini chest
and the Toad house are the cartridge's code, translated.

- **The sprite engine joins `LevelEngine`**: 617 routines and 130 crossings
  in `LevelEngineSprites22/27a/27b/27c/28a/28b/28c/29.cpp`, translated by
  eight parallel agents, for the loop's six sprite calls and, through the
  four per-ID dispatch tables (`Status01` init, `Status02` main,
  `SteppedOnRt`, and `DATA_279D95` by kind), world 1's ~40 sprite IDs and
  the items. An ID outside the unit stops with `Untranslated`, naming the
  table and the ID -- world 2-8's sprites are M7's.
- `routines.py` cannot follow a computed `JMP [$0000]`, so the per-ID
  tables' entries were given to it as roots.
- Six more routines discard their caller's return (`CODE_2797FA`,
  `CODE_279887`, `CODE_27DC88`, `CODE_29A0D2` and their tail-call entries);
  a whole-class audit (every non-tail call site of a routine that can reach
  `DiscardCallerReturn()`) finds every site checking `Unwound()`.
- **A caller bug the audit of the loop found**: `Game` called
  `RunLevelEngine(0x27DCA1)` from the label's *name*; the routine is at
  `$27DC9E`, so the fourth sprite pass silently never ran.
  `RunLevelEngine` now stops on an address it has no routine for.
- The port's I/O-write trace (`Game::W8`, `RegisterMachine`) now logs the
  whole I/O area as the oracle decodes it (`$2000-$7FFF` of banks
  `$00-$3F`/`$80-$BF`), not just the PPU and CPU registers.

**Verified against the cartridge's own code.** `player_trajectory.py
--sprites 1` runs the whole loop body on the oracle (the player, the four
sprite passes, the scroll sprites, the drawing), with world 1's sprites
spawning from their lists, and writes each sampled frame once per call:
**32,079 of 32,346** states identical on world 1's 19 levels and
sublevels, 0 differing; the 267 skips are all sprite ID `$64` (a
tileset-4 level's Cheep-Cheep, not in the unit). Each agent also staged
the paths world 1's runs never reach -- Boom Boom's every state, the
Roto-Discs, fireballs and hammers, every extended sprite and shooter ID,
every card and mini-chest state, the generators, the plants, the
throne room -- about 13,000 states, all identical.

**The gate passed on the cartridge (2026-09-25)**: `Smb3Probe --trace
--sprite-cols --seed-from <log>` against `smb3_player_probe.lua` with the
sprites live, **300 frames x 94 columns IDENTICAL** -- the player and all
eight sprite slots, through 1-1's Goomba being stomped, a ?-block's bounce
sprite and the Venus Fire Trap. The sprites draw on the RNG, so the Lua
now logs a SEED line (the frame counter and the ten RNG bytes at t = 0)
and the port starts one step ahead (the counter plus one, one GetRand), as
its VBlank runs after its main code. M4's enemy-free gate re-run on the M5
tree (`--suppress-sprites --fc C0` against the saved log) is still
IDENTICAL.

### M4 results (2026-09-25)

The player runs: in 1-1 he walks, runs, jumps, skids, ducks, fills the
P-meter and scrolls the level, drawn in his own pose. Every power-up, the
Kuribo's shoe, swimming, sliding, flying, the Tanooki statue, the blocks he
bumps and breaks, the coins, the throw blocks, pipes (both kinds of entry),
doors, the airship's boarding jump, death and the power-down are the
cartridge's code, translated.

- **`LevelEngine`** (`LevelEngine.h`), register level like M3's units: 147
  routines -- `CODE_23BFA7` (the level loop's call) and everything it
  reaches, plus `CODE_20E237` (the player's drawing) -- in
  `LevelEngineBank20/20b/23/23b/27.cpp`, one file per region of the
  listing, translated by five parallel agents. M5's sprites will join the
  same class: the player and the sprites call into each other throughout.
- **A new RegisterMachine convention**: five routines end `PLA / PLA /
  RTS|RTL`, throwing away their caller's JSR return. The host stack holds
  no return addresses, so they call `DiscardCallerReturn()` and each call
  site reads `CODE_x(); if (Unwound()) return;`. (`CODE_27A995`, a sprite
  routine, is M5's call site of `CODE_27A9B3` and must check it too.)
- **The loop's `$0414` exit** (`Game::PipeExit_CODE_208E81`): the pipe pose
  and the frozen game while the transition sprite counts `$034E` (M5), the
  fade, `CODE_29E01B`'s five sublevel swaps (`LevelEngineExit.cpp`:
  sublevel and back, the world's bonus room and back, the secondary
  entrance, the end-of-level pipe room, the tileset-7 room) and the
  reload.
- **The return to the map** (`Game::ReturnToMap_CODE_2090BF`): the score
  into the save slot, the music box's turn, a cleared level's new map
  position or a death's lost life, map process 6 or 2. At no lives left it
  stops at `CODE_20916F`, the game over, which is the map's (M6).

**Verified against the cartridge's own code.** The player can't be checked
from a standing start, so the states come from the cartridge:
`Tools/Smb3Probe/player_trajectory.py` runs the cartridge's player frame by
frame on the 65816 oracle, from each level's state after the load, and
writes sampled frames with the cartridge's result cached;
`Smb3Probe --oracle-replay` runs the port's `CODE_23BFA7` from each.
- the dev set, five control scripts x every power-up and the P-wing on 52
  levels: **12,760 of 12,760** frames identical;
- `--scatter`, the player dropped at random on all 211 levels and sublevels
  with random controls and star power: **60,768 of 60,768**;
- `--scatter --hold` (Down, Up, Right+Y, Left+Y held from just above the
  ground): **162,048 of 162,048** (40,512 each);
- `--scatter --shoe 1`, the same drops in the Kuribo's shoe (which only a
  sprite gives him in the game): **30,384 of 30,384**;
- `Tools/Smb3Probe/player_targets.py`, which asks the cartridge's own tile
  reader for every enterable pipe top, side pipe and throw block and puts
  the player on each with the input it needs: **47,104 of 47,104**;
- the exit's swaps (780 of 780) and the return to the map (416 of 416).

Coverage (the oracle's step hook, over every frame): 140 of the 147
routines. The seven no frame reaches were read against the listing
by hand: the climbing pose (`CODE_23CECA`) and the Toad house chest
(`CODE_27A8D9`), which need a grown vine and the chest sprite (M5), the
vertical autoscroll's follow (`CODE_23D10E`), the doorway overlay
(`CODE_20EADC`), `CODE_23C463` (a JSL wrapper), `CODE_20E983` (an empty
dispatch arm) and `CODE_27AA8E` (a 0-1-2-1 frame).

**Two lessons.** All five agents stopped on a rate limit before reporting;
their files were complete, and the coverage run is what showed it -- audit
a unit whose agents died rather than rerunning them. And measure coverage
over every frame, not a sample: a block bump is a one-frame event, and a
sampled run reported it unreached.

**The gate passed on the cartridge (2026-09-25)**: `Smb3Probe --trace --fc C0`
(1-1 entered as the map leaves it, a scripted pad, one row of player RAM per
frame) against `smb3_player_probe.lua` in Mesen (enemies suppressed), diffed
by `Tools/Smb3Probe/trace_compare.py`: **300 frames x 28 columns IDENTICAL**
-- small Mario walking, running, jumping, skidding and scrolling 1-1 from
X 24 to 332. Two alignment facts came out of the first diff, both about the
harness, not the physics: the console's NMI polls the pad *before* the
frame's main code and the port's VBlank *after* it, so the port's trace
feeds each pad a frame early (its `$0017`/`$0018` then show the next frame's
pad, and all 299 rows sit exactly one apart); and the frame counter's
*phase* feeds the acceleration, so `--fc` sets the port's to the Mesen
log's t = 0 value plus one (the port's main code sees the previous frame's
count). Without `--fc` the traces part at the fifth frame of acceleration.

### M3 results (2026-09-24)

Leaving the map for a level now works end to end: the iris closes on the
player, the level music bank goes up, CODE_29BF84 picks the level, the
loader builds it, the graphics, Layer 3, status bar, first screen and
background go up, and the iris opens on the level, whose frame loop runs
(scrolling, tile animations, the status bar and its split, the timer).
1-1 and a vertical level (a world 5 pipe interior) are on screen. The
player (M4) and the sprites (M5) are the loop's stubs; the map engine
(M6) is too, so a level is entered by staging what it leaves (the player
on the panel, process $0F), or by `Game::DebugForceLevel` for sublevels.

M3 was done in three units, by six parallel agents plus this session, on
disjoint files. The register-level units are new: a
`RegisterMachine` (`RegisterMachine.h`, SMB2U's model plus 16-bit REP/SEP
widths, N/Z/V flags, DB, a host-side stack, MVN and exact
`SMB3_ExecutePtr` scratch bytes) with one C++ member per listing routine,
read line by line with `goto`s. `Tools/Smb3Index/routines.py` lists a unit's
routines (called/jumped/tabled labels are functions; branch-only labels are
gotos; labels branched into from another routine are reported as crossings).

- **Unit 1, the level loader** (`LevelLoader.h`, `LevelLoad.cpp` and
  `LevelLoadBank23/24/25/26/2A.cpp`, ~490 routines): the tileset
  initialisers, the header, the object stream and every tileset's
  resizable and static object generators for tilesets 1-14.
- **Unit 2, the Layer 2 background buffer** (`BGTilemap.h/.cpp`, 177
  routines, all 37 background types).
- **Unit 3, the level entry**: `LevelEntry.cpp` (Game members: the map's
  exits, the iris out, the music bank, the load, the graphics upload, the
  Layer 3 dispatch, the iris in, the frame loop, the fade, the end of a
  level) and `LevelSetup.h/.cpp` (register level: the iris, CODE_29BF84,
  the loading letters, the twelve Layer 3 setups, CODE_2AB48E, the spade
  host).
- **The map and level alternate through `Game::MainFlow`**, a trampoline
  over `Next` entry points, because the cartridge's JMPs between them would
  otherwise nest C++ calls for a whole play session.

**Verified against the cartridge's own code** (oracle_check.py, every
state compared in WRAM, VRAM, CGRAM, OAM and ordered register writes):
- `--oracle-levels`: **211 of 211** levels and sublevels (every map panel
  of worlds 1-8 and every sublevel their headers lead to), the whole
  loader including the background buffer;
- `--oracle-bg`: **201 of 201** background buffers;
- `--oracle-setup`: **805 of 805** (the iris's setup and 28 steps, the level
  lookup on all 546 panel/variant cases, the letters, the spade host, each
  level's Layer 3 setup, each background's first screen);
- `--oracle-levels --load-phase`: **211 of 211**, the whole level load from
  CODE_208753 to the iris (the cartridge side returns at CODE_208A75 /
  CODE_208BD5 through hooks);
- `--oracle-loop`: **844 of 844** (tile animations, the column queue, the
  sprite list), 108 of the column states actually building a column.

**Two harness gaps closed on the way.** Register-level units wrote I/O
registers straight to the bus, past Game::W8's trace
(`RegisterMachine::SetIoHook` / `Game::TraceIo` now log them). And the
oracle's 65816 had no multiply/divide unit: the iris reads `$4216/$4217`
after `$4202/$4203`, so oracle_check.py's Oracle models `$4202-$4206` and
`$4214-$4217` as libSoup does (RDDIV takes the multiplier).

**A libSoup bug:** a 32x64 BG map (SC size 2) had its second screen at
`+$800` words, where the hardware has it at `+$400` (only 64x64 has a
bottom pair at `+$800`). SMB3's Layer 3 is 32x64, so its lower rows read
Layer 3's graphics as a tilemap and the sky filled with garbage.
`PPU::TilemapEntryAt` is fixed; SMB1, SMBLL, SMB2U and the shell are
byte-identical A/B over 21 outputs, and `--check` fails without the fix.

**Retail quirks kept** (each commented where it lives): a routine that
hangs the cartridge (`CODE_25DFAB`, desert static object 6, unreached);
loops of 256 passes on a zero count; reads one byte past a table
(`CODE_2A89DC`, `CODE_2A8598`, `CODE_2A85CF`, `CODE_2AF9A9`); tests of a
leftover A or $DA; the iris writing `$00FF` for `$FFFF` rows. In the USA
build only a Hammer Bro's panel (not the airship, the other Bros or the coin
ship, which are the European arms) takes the level-music path by sprite.

**Not reached by any real level, so checked only against the listing:** 10
bank-$23 routines (`CODE_23AE2E`, `CODE_23AE6F`, `CODE_23AE73`,
`CODE_23B06C`, `CODE_23B23D`, `CODE_23B26D`, `CODE_23B369`, `CODE_23BBAE`,
`CODE_23BCB5`, `CODE_23BD30`), 6 trivial bank-$26 ones, some bank-$25 and
bank-$2A generators (`CODE_2A8338`, `CODE_2A8483`, `CODE_2A838C`), and
CODE_29BF84's entered-sprite arms 9-12. `CODE_23BD06` with a nonzero type
leaves a byte on the stack and returns to a wrong address on the cartridge;
the port stops there (`Untranslated`) instead. `routines.py` skips table
entries without a `CODE_`/`SMB3_` prefix, so BGTilemap.cpp inlines
`LoadLayer2BG05_ScrewedPanels_Main` and three helpers it alone calls.

**Staging:** `Smb3Probe --force-level LEVEL:SPRITES:TILESET` enters any
level from the map. `--hide`, `--bgconfig`, `--regs` and `--dump` attribute
a rendering defect to a layer, a register or VRAM (how the 32x64 bug was
found).

Still to do for M3's gate, on the cartridge: 1-1's first frame against
Mesen (VRAM, CGRAM, the BG registers).

### M1: the title screen (and the fourth attract demo)

`SMB3_ProcessTitleScreen` (`$20B0F2`), `HandleCurrentTitleScreenProcess`
and its states (the curtain rise first), `LoadTitleScreenGraphics`,
`BufferInitialTitleScreenPalettes`, `BufferTitleScreenSpritePalettes`,
`DrawCopyrightInfo`, `UploadCurtainTilemap`, the scripted Mario/Luigi
sequence, the 1P/2P/Battle menu, and the five demo exits.

### M2: world 1's map on screen

From `CODE_2080E5` to the first map frame: the overworld bank upload, the
`$7FFB00` unpack (2.6), `OverworldLayoutDataAndPointers` (`$2AE256`), the
map's graphics, palettes and tile animations (`$29BD35`), the status bar
(`DrawWorldNumberOnStatusBar`, `DrawPlayerLetterOnStatusBar`), and the map
music. Mario stands on the start tile. Nothing moves yet.

### M3: a level on screen (1-1, then a vertical level)

Walking into 1-1 on the map (the minimum of map movement needed to get
there), the level bank upload, `LoadLevelDataAndHeader`, the tileset
initialiser and object generators for 1-1's tileset, the layer streaming,
the status bar and its IRQ split, and `LevelTileAnimations`. Then a
vertical level, and the tileset loaders one at a time as sweeps need them.

### M4: the player (1-1, no enemies)

Physics, collision against `$7E2000`, the power-ups (super, fire, raccoon,
tanooki, frog, hammer, P-wing, the Kuribo's shoe), sliding, flying, pipes,
blocks and coins, the timer, death and the return to the map. Gate: the
M2f-shaped physics trace.

### M5: the sprite engine and world 1's enemies

The spine (`NorSprStatus01_Init`/`02_Normal` in banks `$27` and `$28`,
`NorSprStatus04_Carried`, gravity, position, the off-screen and slot code),
the extended, shooter and generator sprites, sprite collision, and the
end-of-level card (`NorSpr041_EndOfLevelCard`, 502 lines). Gate: world 1
playable from its map, one level at a time.

### M6: the map as a game

Map movement in full, overworld sprites (Hammer Brothers and the rest),
Toad houses, the three minigames, the pipes and warp whistle, the canoe,
world 8's darkness, the airship's escape, the item inventory, and the
2-player map with the duel. Gate: world 1 playable end to end, airship
included.

### M7: worlds 2-8

The remaining sprite families by bank, the Koopalings (`NorSpr00E_KoopaKid`
and its three bodies), Boom Boom, the fortresses, the tank and ship levels,
the giant world, the sky, the pipe maze and Bowser. Budget for this to split
into units, as SMB1's M3 did.

### M8: ending, pause, save and fidelity

The Peach rescue, the world roll call (`ProcessEndingWorldRollcallScreen`,
all of its states), the pause menu, `SMB3_SaveGame` (placed in bank `$00`),
and the remaining palette and tile animations.

### M9: Battle Mode

The second engine (banks `$23`/`$25`/`$26`, `BattleNorSprStatus00`-`04`,
bounce and smoke sprites, the results screen and its tilemap at `$38B800`).
It is reached from the title menu (index 3), so the entry point already
exists after M1. It is last because nothing else depends on it, not because
it is optional. It is part of SMAS and part of the faithful port.

---

## 10. Working alongside the other sessions

As of 2026-09-24 the SMB2U session has uncommitted work in
`Tools/Smb2uProbe/main.cpp`, `Source/Games/SMB2U/LevelLoad.cpp` and four new
files under `Tools/Smb2uIndex/`. The SMBLL session is committing unit by
unit. The coordination memory notes (`coexist_with_other_agent`,
`coexist_with_parallel_sessions`) apply to an SMB3 session in full.

| File | Why SMB3 touches it | How |
| --- | --- | --- |
| `Tools/Smb2uIndex/*` | the index to fork | **Copy, never edit.** It has uncommitted files right now. Merging into a shared, game-parameterised tool is worth doing later, but only with the SMB2U session's work landed. |
| `Source/Core/IRQ.*`, `Bus.*` | section 3 | Additive APIs only, each its own commit, with A/B traces of all three other games. Check `git diff` first. |
| `Source/Games/SMAS/Cartridge.*` | `case 8` | Four small sites. |
| `Source/Games/SMAS/Boot.cpp` / `.h` | the `$008B37` upload, `AudioSampleData` | One `case` and one struct member. |
| `Source/Assets/AssetManifest.cpp` | section 5 | Append at the end, then run `ExtractAssets` right away. If the file holds the other sessions' hunks, stage only SMB3's lines (the index-write recipe in `coexist_with_other_agent`). |
| `CMakeLists.txt`, `Source/Platform/main.cpp` | sources, debug panel, music banks | Additive. |
| `CLAUDE.md` | status | Keep SMB3's status in this file while `CLAUDE.md` has other sessions' uncommitted edits. |

**P0.0 touches nothing shared**, which is why it comes first.

---

## 11. Open questions

Questions 1-4 were answered by the user on 2026-09-24; the answers are
kept here with the question so the reasoning survives.

1. ~~RAM model.~~ **Decided: SMB2U's model.** All game RAM lives in Bus
   WRAM at real addresses, and code uses the generated
   `Source/Games/SMB3/Generated/Defs.h`. No `RamMap.cpp`.
2. ~~The H-counter randomness (2.5).~~ **Decided: a deterministic value
   derived from the frame counter.** The flame still jitters, runs stay
   reproducible, and the compare masks that one byte. It lives behind the
   `$2137`/`$213C` latch in libSoup (section 3), documented as a stand-in.
3. ~~Start date.~~ **Decided: start now** ("let's begin", 2026-09-24).
   P0.0 is done. P0.1 onward touches shared files, so it follows section
   10's rules.
4. ~~The scanline-spanning IRQ handler.~~ **Decided: a fiber-backed handler**,
   added to `Soup::IRQ` as a new optional API. The existing handlers stay
   plain callbacks, and every other game's traces must stay byte-identical.
5. **The disassembly's guesses.** The RAM map marks some addresses as
   guesses (the level Map16 high-byte half, for one), and the sprite notes
   in `SMB3/Notes.txt` were found by poking a Goomba's ID. Treat both as
   leads, not facts, and settle each against the ROM or Mesen before
   building on it.
