# SMB2U port plan (Super Mario Bros. 2, USA)

Status: **Phase 0 and M1 done 2026-09-24** -- the title, story crawl,
attract demo and character select all run (section 9). M2 (the level
preview's own routine and the level loader) is next. Second revision, 2026-09-23. The first revision was
written 2026-09-18, before SMB1 became a release candidate and before SMBLL's
M0-M3. This revision re-measures every claim the first one made against the
disassembly (all of them held; two were understated), adds four findings the
first survey missed, and re-draws the milestones around what the SMB1 and
SMBLL ports actually taught.

Source of truth: `SMB2U/Routine_Macros_SMB2U.asm` (54,571 lines, vs SMB1's
38,765), `SMB2U/RAM_Map_SMB2U.asm` (835 lines),
`SMB2U/Misc_Defines_SMB2U.asm` (509), and `SMAS/RomMap/ROM_Map_SMAS_U.asm`
for placement, in the checkout named by the `disassembly-checkout-location`
memory note.

As with SMB1 and SMBLL, only the `== $00` arm of every
`if ...(!ROM_SMB2U_U|!ROM_SMB2U_E|!ROM_SMB2U_J)` applies: no standalone reset
prologue, no own SPC engine upload, no own splash or file select. **Re-read
the build-arm rule in CLAUDE.md before trusting any conditional**; SMB1's M3e
found a second conditional family whose sense is the *opposite* of the first,
and SMB2U has more ifdefs than either game ported so far.

---

## 0. What changed in this revision

| Revision 1 said | Re-measured 2026-09-23 |
| --- | --- |
| 152 `WaitForVBlank` call sites | 141 lines reference them, across 4 variants (86 `_Global`, 23 `_TitleWarpZoneAndGameOverScreen`, 19 `_EndingPart3`, 13 `_EndingPart1And2`). The count was high, **but the conclusion was understated in the other direction**: there are only **four** yield *sites*, one spin loop per variant. See 1.1. |
| Player is sprite slot 0 | Confirmed verbatim from `RAM_Map_SMB2U.asm:35-49`. Stride `$0A`, index 0 = player, 1-9 = sprites. |
| Offset-per-tile needed, `Soup::PPU` lacks it | Confirmed still absent (`PPU.cpp:407`, `BppForBG` returns -1 for BG3 in modes 2/4/6 and nothing consumes the table). Mode 2 is entered in **six** places, not just the title screen. |
| Open Q1: does the SMAS build show SMB2U's own title/character select? | **Answered: yes.** `SMB2U_ProcessTitleScreen_Main` is called unconditionally at line 212; only `SMB2U_ProcessFileSelect_Main` sits inside the standalone-only arm. M1 is on the critical path. |
| "every `CODE_11xxxx` label *is* a real SMAS address, no relocation" | **False** (found by P0.0). The labels are SMASW (USA) addresses; SMAS (USA) differs in whole regions of banks `$00`, `$11` and `$12` (2.6). Separately, two SMB2U routines are placed in the shell's bank `$00` (`SaveGame` at `$009152`, `UnknownRoutine` at `$0091F9`), and the music-bank uploader is `%ROUTINE_SMAS_UploadSMB2UMusicBank($008B27)`. |

New in this revision: 2.3 (the macro listing), 2.4 (direct page as a register
window), 2.5 (nothing transfers from SMB1/SMBLL), 4 (the fiber contract
written out), 7 (method), and a concrete ordering in 9.

---

## 1. The two findings that shape everything

### 1.1 SMB2U's control flow is blocking, not a per-frame state machine

SMB1's and SMBLL's main loops are game-mode/state tables, which is why
`Games::SMB1::Game::RunFrame()` can be "one main-loop iteration, then the
VBlank routine". SMB2U is not written that way. Whole screens are
straight-line code with waits in the middle: `SMB2U_ProcessTitleScreen`
(defined at line 45993, placed at `$128F48`) runs the entire title screen,
story crawl and character select inside one call that does not return until
the player has picked a character. The level loader at `CODE_1181A8`
force-blanks, loads, waits for VBlank, loads more, and only then enters the
gameplay loop.

Three ways to handle that:

| Approach | Verdict |
| --- | --- |
| Hand-restructure each blocking routine into an explicit state machine | **No.** Every wait becomes an invented state variable with no counterpart in the disassembly. It destroys the 1:1 property the whole port is built on and makes every future bug a "did we translate it or did we restructure it?" question. |
| C++20 coroutines | **No.** `co_await` has to propagate through every caller, so the entire `JSL` call graph becomes coroutine-typed -- including routines shared with non-blocking callers. |
| Run the game module on its own stack (fiber), the wait loop yields to the host | **Yes.** The translated code keeps the original's shape exactly; the yield is confined to one primitive. |

**Decision stands: a fiber-based execution model, `Soup::Fiber`, in
`Source/Core/`.**

**The anatomy, read off the source rather than assumed.** All four variants
are the same shape. `SMB2U_WaitForVBlankRt_Global` (line 16) is the model:

```
.TurnOnFBlank:   STZ HDMAEnableMirror / LDA #$80 / BRA +
.TurnOffFBlank:  LDA #$0F
+:               STA ScreenDisplayRegisteMirror
.Main:           <reload the stripe-image pointer from DATA_11C1D0,x>
                 STZ WaitForVBlankFlag
-:               LDA WaitForVBlankFlag
                 BPL -                    ; <-- THE ONLY YIELD POINT
                 JSL SMB2U_PollJoypadInputs_Main
                 CLI
                 RTL
```

So the fiber work is **four small functions containing one `Yield()` each**,
not 141 rewrites. Everything around the yield -- the force-blank mirror, the
pointer reload, the joypad poll -- is ordinary translated code.

The four differ only in what surrounds the yield, and the differences are
real and must be kept:

| Variant | Placed at | Stripe pointer table | Stride | Bank byte | Tail |
| --- | --- | --- | --- | --- | --- |
| `_Global` | `$118009` | `DATA_11C1D0` | 3 | from the table | `CLI` / `RTL` |
| `_EndingPart1And2` | `$1291E4` | `DATA_119C17` | 2 | constant `DATA_119C17>>16` | `CLI` / **`RTS`** |
| `_EndingPart3` | `$13E700` | `DATA_11BDA6` | 2 | constant **`DATA_11BDBA>>16`** (a different label to the table; same bank, so harmless -- transcribe it as written) | `CLI` / **`RTS`** |
| `_TitleWarpZoneAndGameOverScreen` | `$14F900` | `DATA_15E000` (long) | 3 | from the table | **no `CLI`** / `RTL` |

**The release side is the VBlank routine, and it is conditional.**
`SMB2U_VBlankRoutine` (line 42123; the listing says `$1191F0`, the
cartridge has it at `$119194` with `Main` at `$1191C2` -- see 2.6) reads the flag and
`BNE CODE_119216` -- if the flag is *nonzero*, i.e. nobody armed a wait, it
takes a short path that does **not** `DEC` the flag. Only the two arming
paths (lines 42136 and 42230) release the waiter. So the faithful
translation of the spin loop is a loop, not a single yield:

```cpp
while (!(ReadWaitForVBlankFlag() & 0x80)) { fiber.Yield(); }
```

That matters: it is what makes a wait taken with NMI disabled hang exactly
the way the cartridge hangs, instead of silently running on. Add a debug-only
watchdog (e.g. assert after ~600 consecutive yields with no release) so a
translation bug shows up as a diagnosable stall rather than a frozen window.

**Two flags on this routine** (the second settled by P0.0). The disassembly's own comment reads
"Glitch: This routine uses non-VBlank safe scratch RAM addresses!" -- a
retail defect, so it belongs in the faithful path and on the list for the
eventual retail-bug-toggle CVar (see the `smas_retail_bug_toggle_idea`
memory note). And `SMB2U_WaitForVBlankRt_EndingPart3.TurnOnFBlank` does
`LDA #$80` then `BEQ +`, which the disassembly annotates "Note: This will
always branch" -- with A = `$80` the Z flag is *clear*, so it does not
branch and falls into `.TurnOffFBlank`. **Do not trust the comment.**
The cartridge settles it without Mesen: `$13E700` is `A9 80 F0 02 A9 0F`,
so `TurnOnFBlank` falls through and stores brightness `$0F` -- the screen
comes *on*, not blanked. Translate the instructions, not the comment. This is the same "read, don't infer" shape that produced
SMBLL's `DATA_0D89C5` 16-entry finding.

**Known cost, flagged again:** a fiber's stack is not serializable. If the
project ever wants save states or rewind, SMB2U is the hard case. The
alternative -- restructuring by hand -- trades a save-state problem for a
fidelity problem, which is the worse trade for this port. Revisit only if
save states become a real requirement.

**Loops that do not get a yield.** Loops that spin on `$13` (e.g. the
layer-loader loop at `CODE_118257`) run with NMI disabled and are terminated
by the loader routines themselves, not by VBlank. They need no yield -- do
not "helpfully" add one.

### 1.2 The player is sprite slot 0

`RAM_Map_SMB2U.asm:35-49`: `Player_XPosHi = $0014`, `NorSpr_XPosHi = $0015`,
`Player_YPosHi = $001E`, `Player_XPosLo = $0028`, `Player_XSpeed = $003C`,
`Player_CurrentState = $0050`, `NorSpr_CurrentStatus = $0051` -- one set of
parallel arrays with stride `$0A`, index 0 = player, indices 1-9 = the nine
normal sprite slots. Position, speed, state, facing and timers all share the
layout.

Consequence: **the SMB1/SMBLL milestone shape does not transfer.** Those
games could ship "player physics, no enemies" as their M2 because their
player is a separate subsystem. In SMB2U the player's movement, the
carry/throw system and the sprite engine read and write the same tables
through the same helpers, so slot machinery has to exist before the player
does anything interesting. The milestones below are ordered accordingly:
slot management comes first, and "playable" and "enemies" sit much closer
together than they did in SMB1.

Practical consequence for `RamMap.cpp`: these are ten-element arrays with the
player at index 0, so register them as arrays, not as a scalar plus a
separate nine-entry table. SMBLL's M1 lost time to exactly this class of
error twice (`$075C` with two C++ members and one registration; the
graphics-upload mirrors registered at SMB1's label *names* rather than both
games' addresses).

---

## 2. Structural differences from SMB1/SMBLL -- things not to assume

### 2.1 Level and layer layout

- **Whole-level Map16 buffer.** `RAM_SMB2U_Level_LevelDataMap16Lo = $7E2000`
  / `...Hi = $7E9000`: the loader decodes the *entire* sublevel up front,
  then the layer routines stream tilemap out of it. Nothing like SMB1's
  two-screen sliding buffer and per-column pipeline. Layer 2 Map16 lives at
  `$7F2000`, Layer 3 at `$7FC000`.
  **This removes the single largest source of SMB1 defects.** The hills bug,
  the `$073D` carry-flag bug and the §R1 method note were all properties of
  the column pipeline. SMB2U has no column pipeline, so do not import that
  anxiety -- but do not import the `--l2check` instrument either; it answers
  a question SMB2U does not ask.
- **Horizontal and vertical levels.** `RAM_SMB2U_Level_IsHorizontalLevelFlag`
  forks the main loop into two near-duplicate paths (`CODE_118257` vs
  `CODE_11833B`) with two sets of layer loaders: horizontal
  `CODE_14ED60`/`CODE_13F000`/`CODE_158000` (layers 1/2/3), vertical
  `CODE_14E6B0`/`CODE_13F500`/`CODE_158500`. Both must be ported; 1-1 alone
  exercises both, because its vase interiors are vertical.
- **Sublevels.** Levels are split into up to 6 sublevels each. Confirmed in
  the listing at line 5972 onward: `DATA_11D251` is 1-1 sublevel 0, and the
  sublevels are contiguous `incbin`s from there, addressed by a split
  low-byte/high-byte pointer pair (lines 5927 and 5950) with bank `$11`
  implied. Vase interiors have their own pointer table
  (`SMB2U_VaseInteriorLevelDataPtrs`) and checkpoint state
  (`SMB2U_StoreNewCheckpointInformation` / `...LoadCheckpointInformation`).
- **Four playable characters** with different physics (`SMB2U_CharacterStats`)
  chosen on a per-life character-select screen. The nine player states are a
  proper `dw` dispatch table at line 6380
  (`PlayerState00_Normal` .. `PlayerState08_HasBeenHurt`) -- **read it, do
  not infer it from the `!Define_SMB2U_PlayerStateNN_*` constants**, which is
  the trap SMBLL's 16-entry loader table set.
- **BG Mode 1 for gameplay, BG Mode 2 for the title screen and five other
  places.** See section 3.

### 2.2 Sprites

71 unique `SMB2U_NorSprNN_*` IDs (SMB1's engine has roughly half that), on
top of a separate nine-entry *status* dispatch (`NorSprStatus00_EmptySlot`
.. `NorSprStatus09_DrawDeadMiniFryguy`, table at line 10449). So SMB2U has
**two orthogonal sprite dispatches**, ID and status, where SMB1 has one ID
dispatch plus a handful of special cases. Budget M4 accordingly.

### 2.3 The listing is macro-placed, not linear (new)

SMB2U's listing has **163 `macro` definitions and 148
`InsertMacroAtXPosition` sites**, against SMB1's 44 macros. A routine's body
is defined in one place in the file and *placed* at a ROM address somewhere
else entirely -- `ROUTINE_SMB2U_ProcessTitleScreen` is defined at line 45993
and placed by a `%ROUTINE_SMB2U_ProcessTitleScreen(NULLROM) ; $128F48` at
line 8705, inside a build-arm `if/elseif/else`.

Three consequences, all of them address-correctness hazards of exactly the
kind that produced SMB1's bank-`$05` shift regions:

1. **A routine's real address is on its invocation line (as a comment) or on
   its first inner `CODE_xxxxxx` label -- never its position in the file.**
   `ProcessTitleScreen`'s body begins `Main:` with no address, and the very
   next label is `CODE_128F50`, which is the truth.
2. **Reading the file top to bottom gives you the wrong order and the wrong
   neighbours**, so the usual "size a table by the gap to the next label"
   technique is unsafe here. Size tables from the invocation sites, or by
   reading the bytes out of the user's ROM at `rom/`.
3. **`NULLROM` invocations are real.** A `%ROUTINE_...(NULLROM)` inside a
   build arm means "placed at the current assembly position in this bank",
   and the trailing comment carries the address for the USA build. A
   `%FREE_BYTES(NULLROM, n, $FF)` next to it is padding, not code.

**Build a placement index first (P0.0) -- done, and it found more than
this section predicted; see 2.6.** One pass over the listing
extracting every `%ROUTINE_*`/`%DATATABLE_*` invocation with its build arm
and its address comment, written to a checked-in table, is a few hours and
removes an entire bug class. `Tools/ManualIndex` already exists as a
precedent for a small index-building utility.

### 2.4 Direct page is used as a register window (new)

`CODE_11803C` and `SMB2U_VBlankRoutine` both do `PHD / TCD` to `$2100` and
then address PPU registers with **direct-page** instructions:

```
LDA.b #!REGISTER_ScreenDisplayRegister>>8 / XBA
LDA.b #!REGISTER_ScreenDisplayRegister    / TCD
...
STA.b !REGISTER_BG1HorizScrollOffset      ; this is $2110, not zero page
```

The main code otherwise runs with `TCD` to `$0000`, where `.b` addressing
*is* zero page. **Any mechanical "`.b` means WRAM" reading of this listing is
wrong**, and it is wrong in the VBlank routine, once per frame, on the
scroll registers. SMB1's init has a similar block; SMB2U does it in the hot
path. When translating, check what `D` is before reading any `.b` operand.

### 2.5 Nothing transfers from SMB1 or SMBLL at the code level (new)

SMBLL was a modified *copy* of SMB1's engine, ~83% instruction-identical,
which is why `Tools/SmbllAlign` and the seed-from-SMB1 method worked and why
auditing SMB1 first paid for itself eight times over.

**SMB2U shares none of that.** It is a different game (Doki Doki Panic's
engine), with its own RAM map, its own object format, its own sprite engine
and its own control-flow model. Concretely:

- **Do not run the aligner against it.** `Tools/SmbllAlign` answers "which
  SMB1 routine is this a copy of", and the answer here is "none".
- **Do not seed files from `Source/Games/SMB1/`.** Section 6.1 of the SMBLL
  plan is specific to SMBLL and does not generalise.
- **`docs/SMB1_AUDIT_LOG.md` gets no new entries from this port.** The
  audit-first discipline existed because SMBLL inherited SMB1's *bugs*;
  there is nothing to inherit here.

What *does* transfer is the process, and it is most of the value -- see
section 7.

### 2.6 What P0.0 found: the listing's addresses are SMASW (USA)'s (new)

`Tools/Smb2uIndex/` (README there) finds every placed routine in the
cartridge, sizes the whole listing for SMAS (USA), and checks every label
against the ROM's bytes: 5,496 labels, 4,937 checked, **0 failures**. It
turned the macro-placement worry of 2.3 into something bigger:

- **The disassembly's `CODE_xxxxxx` names are SMASW (USA) addresses**, not
  SMAS (USA)'s -- measured by sizing one stretch of bank `$11` under every
  build the disassembly knows; only SMASW (USA) / SMAS J2 reproduce the
  cartridge's `-$5C`. 40 of 121 placed routines, and whole stretches of
  plain code between them, sit at a different address from their name:
  bank `$11` has three regions (0, `-$12`, `-$5C`), bank `$12` five (0,
  `-7`, `-6`, 0, `-4`), bank `$00`'s relocated `SaveGame` has its internal
  labels `+$42` off. Banks `$13`-`$15` are clean. **Rule: take every address
  from `Tools/Smb2uIndex/labels.json`, never from a label's name.** The
  cartridge's own NMI/IRQ vectors (`$118003: JMP $91C2`, `$118006:
  JMP $956C`) independently confirm the bank-`$11` numbers.
- **The later revision has code SMAS (USA) does not**, and it sits on build
  arms a by-eye reading will not notice: a 16/32-frame level-entry **pause
  delay** (`AllowPauseFlag`/`PreventPauseTimer`, in both main-loop paths and
  their shared helper `CODE_118550`) and an extra `JSL
  SMB2U_BufferSpriteListData` in the main loop. **Do not translate them.**
- **asar has no operator precedence** (nothing in the disassembly enables
  `math pri`), and its defines are text. `#(!REGISTER_WriteToVRAMPortLo&$0000FF<<8)+$01`
  is `$1801` in the cartridge; C++ precedence gives `$2101`. There are 45
  precedence-sensitive expressions in SMB2U. **Parenthesise every translated
  constant in asar's left-to-right order**, and check it against the ROM
  with `Tools/Smb2uIndex/explain.py` when in doubt.
- Smaller asar syntax the translation must read correctly: ` : ` separates
  two statements on one line (`db $F0 : dw !RAM_X` is 3 bytes); `dw "STORY"`
  is two bytes per character; a bare `.Main` is a sublabel and a bare row of
  dashes is an anonymous label, not a comment.

---

## 3. libSoup gap: offset-per-tile

`SMB2U_InitializeMode2ScreenScrolling` (placed at `$14D78D`) sets
`!BGModeAndTileSizeSetting_Mode02Enable`, points at VRAM `$4800` with a
`$0080`-byte table, and calls `SMB2U_UpdateMode2ScreenScrollingData`
(`$14D7BD`), which builds the 4x32-entry table at
`RAM_SMB2U_TitleScreen_Mode2LayerScrollingDataTable`. That is genuine
**SNES Mode 2 offset-per-tile scrolling**, used to slide the title screen's
story-text columns.

It is entered from **six** sites (lines 188, 1262, 1509, 1606, 1639, 31060),
not one, so it is not a title-screen curiosity that can be special-cased.

`Soup::PPU` does not implement it. `PPU::BppForBG` (Source/Core/PPU.cpp:407)
returns `-1` for BG3 in modes 2/4/6 with the comment "repurposed as an
offset-per-tile table", but nothing consumes that table -- BG1/BG2 render
with plain BG1HOFS/BG1VOFS in those modes.

Work item **P0.4**: implement offset-per-tile in `PPU::DecodeBGPixel`'s
tilemap lookup for modes 2, 4 and 6 -- per 8-pixel column, fetch the BG3
tilemap entries at the current H position and apply the H and/or V offset to
BG1/BG2 per the mode's rules (mode 4 packs both into one entry, modes 2/6 use
two). Real-hardware feature with fiddly edge cases: the leftmost column is
never offset, and the offset applies to the *tile fetch*, not the pixel.
Book I has the register-level description; the `smas_snes_dev_manuals` memory
note has the OCR search workflow.

**This is the one piece of libSoup that SMB2U needs and that has no consumer
today, so it also has no test today.** Write it against a Mesen capture of
the SMB2U title screen before trusting it, and treat it as a `libSoup`
contribution in its own right (the `libsoup_reusable_library_goal` memory
note): it is a generic PPU feature, not an SMB2U workaround.

Everything else SMB2U leans on is already in libSoup: HDMA (wavy screen,
sky gradients, the vase-interior window), windows + colour math (pause menu),
the V-count raster IRQ, general DMA, the SPC ports.

---

## 4. The fiber contract

`Source/Core/Fiber.h/.cpp`. Small: create / switch / destroy, a Win32
`CreateFiber`/`SwitchToFiber`/`ConvertThreadToFiber` backend behind a thin
interface so a `ucontext` or thread-handshake backend can be dropped in later
without touching game code. The build is Windows-only today (CLAUDE.md,
"Build"), so ship Win32 first and leave the seam.

The per-frame protocol:

```
Cartridge::RunFrame()
  -> SMB2U::Game::RunFrame()
       resume the game fiber          // returns when the fiber yields
       run SMB2U_VBlankRoutine        // ordinary function, HOST stack
       return
```

Because it is a fiber, not a thread, exactly one context is runnable at a
time and nothing needs locking.

Four rules that fall out of the design, all of them load-bearing:

1. **No non-trivial destructors in translated routines.** Exiting to the
   shell is `JML.l SMAS_ResetToSMASTitleScreen_Main` from deep inside the
   call stack (lines 31225, 31324, 46154, 46320, and a `CopyOf...` variant at
   46350) -- it never returns. `Cartridge::ReturnToShell` destroys the module
   and therefore the suspended fiber, and a destroyed fiber's frames are
   **not** unwound. Keep translated locals POD, which is what a faithful
   65816 translation produces anyway. Make this a rule in the module's header
   comment so it survives the sessions that come later.
2. **Exit is a request, not a jump.** Translate the `JML` as "set
   `exitToShellRequested_`, then yield", and have `RunFrame` check it after
   the resume returns -- the same `TakeExitToShellRequest()` shape SMB1 and
   SMBLL already use (`Source/Games/SMB1/Game.h:85`), so `Cartridge` needs no
   new concept.
3. **Debug launch starts the fiber at a different entry point.** SMB1 and
   SMBLL have a jump-to-level debug panel, and it is the single biggest
   productivity tool in this port. With blocking control flow the equivalent
   is "run the fiber body from `CODE_11817F` with world/level pre-set"
   instead of from `CODE_11803C` -- cheap, because the fiber entry is just a
   function pointer. Build it in P0.2, not later; it is what lets M2 be
   worked on without M1 being finished.
4. **Stack size: start at 1 MB and measure.** The original's stack is a few
   hundred bytes of 65816 stack; what matters is the translated C++ call
   depth, which is unknown until the deep paths (level load inside the main
   loop inside the title handoff) exist. Instrument it once in P0.1 by
   filling the stack with a pattern and reporting the high-water mark in the
   debug panel.

---

## 5. Assets

New `AssetManifest.cpp` entries, all `Kind::RomRange` except the music bank.
`Game::SMB2U` already exists in the manifest's enum
(`Source/Assets/AssetManifest.cpp:440`), so this is purely additive.
**Append a new SMB2U section at the end of the table; never reorder existing
entries.**

Banks, confirmed from `SMAS/RomMap/ROM_Map_SMAS_U.asm`: `$11`-`$1E`
(`%SMB2UBank11Macros` .. `%SMB2UBank1EMacros`), graphics at
`%DATATABLE_SMB2U_Bank1AGraphics($1A8000)`, `$2F` (`%SMB2UBank2FMacros`),
**(every other address in this section: from `Tools/Smb2uIndex/labels.json`,
not from label names -- 2.6)**
the music bank at `%ROUTINE_RT01_SMB2U_UploadMusicBank($1FC000)`, **plus two
routines in the shell's own bank `$00`**: `%ROUTINE_SMB2U_SaveGame($009152)`
and `%ROUTINE_SMB2U_UnknownRoutine($0091F9)`.

| Group | Where |
| --- | --- |
| Level data | contiguous `incbin`s from `DATA_11D251` (1-1 sublevel 0) through the end of the region, plus the split lo/hi pointer tables that precede it (listing lines 5927 / 5950) |
| Sprite data | `DATATABLE_SMB2U_LevelSpriteData` |
| Uncompressed graphics | ~351 `SMB2U_UncompressedGFX_*` label references across banks `$18`, `$19`, `$1A`, `$1B`, `$1C`, `$1D` -- FG/BG tilesets, per-world enemy sets, boss sets, title/character-select/ending/slot-machine/pause tiles. Group them by tileset, not one entry per label. |
| Palettes | the tables inside the `SMB2U_Buffer*PaletteData` routines (title, level preview, subspace, boss flash, ice crystal, Layer 3 stars, ending parts 1-3) |
| Tilemaps / stripe images | mostly `db`-inline in the code (title border/logo, character select, level-preview border, game over, warp zone, ending) -- transcribe into C++ and byte-check against `rom/`, per CLAUDE.md's manifest rule, except the big ones (`DATATABLE_SMB2U_LevelPreviewTilemaps`, `DATATABLE_SMB2U_CastListOAMData`, `DATATABLE_SMB2U_VaseInteriorWindowHDMAData`) |
| Music bank | `$1FC000`, `Kind::SpcUploadStream` (`ROUTINE_RT01_SMB2U_UploadMusicBank`) |
| Stripe-pointer tables | `DATA_11C1D0`, `DATA_119C17`, `DATA_11BDA6`, `DATA_15E000` -- needed by the four wait variants, so needed in P0.2, before anything renders |

Note the disassembly's `SMB2U/Graphics/` folder is a placeholder; graphics
live in the ROM and come out through `RomImporter` like everything else. The
`SMB2U/Levels/*.bin` files (291 of them) are useful as a cross-check on the
level-data manifest entry's bounds, nothing more -- **no asset bytes go in
this repo.**

---

## 6. Suggested file layout

Mirrors `Source/Games/SMB1/` and `Source/Games/SMBLL/`:

```
Source/Games/SMB2U/
  Game.h / Game.cpp        init, main loop, VBlank, IRQ, joypad, the 4 waits
  Constants.h              Misc_Defines_SMB2U transcriptions
  RamMap.cpp               the $00xx / $02xx-$07xx registry (see 1.2!)
  TitleScreen.cpp          title, story crawl, character select        M1
  LevelLoad.cpp            object stream -> the $7E2000 whole-level map M2
  LevelGraphics.cpp        tilesets, palettes, HDMA gradient, Layer 3   M2
  Layers.cpp               the six layer 1/2/3 loaders (H and V)        M2
  LevelText.cpp            preview screen, health counter, stripes      M2
  Player.cpp               the nine player states + per-character stats M3
  Sprites.cpp              slot management, off-screen, spawn, status   M3
  Collision.cpp            tile probes against $7E2000                  M3
  Vases.cpp                doors, vase interiors, subspace              M3
  Enemies.cpp / Bosses.cpp bank $12's 71 IDs                            M4
  Menus.cpp                pause, game over, warp zone, slot machine    M4
  Ending.cpp                                                            M5
Source/Core/Fiber.h / Fiber.cpp                                         P0.1
Tools/Smb2uIndex/          the placement index (2.3)                    P0.0
```

---

## 7. Method: what transfers from SMB1 and SMBLL

Code does not transfer (2.5). Process does, and it is what turned SMBLL's M1
from "32/32 levels pass" into "32/32 levels pass *and* three of those passes
were vacuous". Carry these over:

1. **Build an independent model, in Python, from the listing, and diff it.**
   Every SMBLL unit that found a real bug found it this way, not by the port
   failing. SMB2U's first candidates: the offset-per-tile table
   (`UpdateMode2ScreenScrollingData` is 4x32 entries of pure arithmetic --
   an ideal first model, and it validates P0.4 at the same time), the level
   object decoder, and the stripe-image upload engine.
2. **Distrust a sweep that passes.** The `probe_sweep_runtime` memory note
   and the vacuous-sweep section of `Tools/Smb1PlayerProbe/README.md` both
   exist because a 32/32 pass meant nothing while three subsystems were dead.
   Before believing a sweep, **check that the sweep reaches the changed
   path** -- add a counter to the thing under test and assert it moved.
3. **Never conclude from "nothing writes this address."** Two SMB1
   conclusions were retracted for exactly that (`smb1_rep20_16bit_lda_trap`):
   a 16-bit `LDA` under `REP #$20` reads the next label too, and a block wipe
   is invisible to a label grep.
4. **Read dispatch tables; never infer them.** SMBLL's loader has 16
   sub-states where SMB1 has 15, and its extended-object handler bases are
   `$18`/`$28`/`$36` -- copying the shape would have mis-dispatched
   everything. SMB2U has two orthogonal sprite dispatches and a nine-entry
   player-state table. Read all three.
5. **Play the Release build at the end of every milestone.** Nineteen SMB1
   defects came from the user playing it, none from the compares, and the
   compares stayed byte-identical through all nineteen
   (`smas_rc_not_complete`). The compares prove the thing they measure and
   nothing else.
6. **Record what only the cartridge can settle.** The
   `smas_pending_mesen_checks` memory note is the queue; add to it as
   questions come up rather than guessing. SMB2U starts with one: whether
   the story crawl really runs in the SMAS build or is skipped by a timing
   path. (`EndingPart3`'s always-branch comment was settled by the ROM's
   bytes -- often the cartridge answers without Mesen; try that first.)

---

## 8. Verification

The port half of every compare lives in `Tools/Smb1PlayerProbe` -- which,
despite its name, is now the universal probe (it grew `--smbll` modes for the
whole SMBLL port). SMB2U should add `--smb2u` modes there rather than start a
new tool: `compare.py`, `stripe_check.py` and the Mesen-side workflow are all
already built around it.

**Coordination caveat**: `Tools/Smb1PlayerProbe/main.cpp` is one of the files
the SMBLL session currently has open (section 10). Do not add `--smb2u` modes
until SMBLL's changes land; P0.0-P0.2 need no probe changes, so this is not
on the critical path.

Ground truth comes from Mesen Lua traces (`mesen_lua_trace_workflow` memory
note: the script goes in the disassembly checkout's `tools/mesen`, the user
runs it, output lands in `log.txt`).

Per-milestone gates, in the SMB1/SMBLL shape:

| Milestone | Gate |
| --- | --- |
| P0 | Headless: game select -> Start on "Super Mario Bros. 2" reaches `SMB2U::Game::Init()`, `$7FFF00 == 6`, the boot DMAs land byte-exact in VRAM, and the fiber survives a few hundred frames of yields with a stable stack high-water mark. |
| P0.4 | The Python model of `UpdateMode2ScreenScrollingData` matches the port's `$4800` table on every frame of the title crawl, **and** a Mesen pixel capture of the title screen matches the PPU's output. |
| M1 | BG1/BG2/BG3 tilemaps, the `$4800` offset table and CGRAM byte-exact against Mesen at fixed frame counts. |
| M2 | The `$7E2000`/`$7E9000` whole-level Map16 buffer and the three tilemaps byte-exact, for a horizontal *and* a vertical area. |
| M3 | A physics trace in the SMB1 M2f shape -- but note 1.2: the player's columns come out of the same slot arrays as the sprites, so build the trace slot-aware from the start rather than retrofitting it the way SMB1 did at M3h. |
| M4 | A population sweep in `smbll_sweep.py`'s shape over all levels *and* sublevels, with the reaches-the-path check from 7.2. |

---

## 9. Milestones

### P0 -- index, execution model, skeleton, handoff

Do these in this order; P0.4 is independent and can go in parallel.

- **P0.0 The placement index** (2.3) -- **done 2026-09-23**,
  `Tools/Smb2uIndex/`. Grew from "one pass over the listing" into a
  ROM-verified address for every label once it turned out the listing's
  addresses are another revision's (2.6). `index.py --check` passes.
- **P0.1 `Soup::Fiber`** (`Source/Core/Fiber.h/.cpp`): create/switch/destroy,
  Win32 backend, stack high-water instrumentation, a smoke test. ~200 lines.
- **P0.2 `Games::SMB2U::Game` skeleton**: `Init()` = `CODE_11803C`'s SMAS arm
  (the `$7FFB00` save-buffer unpack at line 190, the PPU register block,
  **none of the later revision's pause-delay code** (2.6),
  `SMB2U_InitializeMode2ScreenScrolling`,
  `CheckWhichControllersArePluggedIn`); `RunFrame()` = resume fiber + run
  VBlank; `HandleIRQ()` = `SMB2U_IRQRoutine` (`$1195C8`); the four wait
  variants with their four stripe-pointer tables; `SMB2U_PollJoypadInputs`;
  the full `SMB2U_VBlankRoutine` (`$1191F0`, lines 42123-42458 -- **mind the
  direct-page register window**, 2.4); `RamMap.cpp` with the slot arrays
  registered as arrays (1.2); the debug alternate entry point (4.3).
- **P0.3 Shell handoff**: `Cartridge` gains `kGameX2SMB2U = 6` in all four
  places SMB1 and SMBLL appear (construct, `RunFrame` dispatch, `LaunchGame`,
  the IRQ lambda) plus a `DebugLaunchSMB2U`;
  `Boot::GameMode07_InitializeSelectedGame`'s `case 2` replaces the TODO at
  `Source/Games/SMAS/Boot.cpp:2641` with the `$1FC000` upload;
  `Boot::AudioSampleData` gains `smb2uMusicBank`; `main.cpp` loads it.
  The shell is otherwise already SMB2U-aware -- the file-select window
  variant (`DisplaySMB2UFileSelectWindow`) and the game-select arms are
  translated and live.
- **P0.4 Offset-per-tile in `Soup::PPU`** (section 3). Independent; commit it
  on its own.

### P0 results (2026-09-24)

Everything below is checked headlessly; `Tools/Smb2uProbe`,
`Tools/FiberSmoke` and `Tools/OffsetPerTileSmoke` reproduce it.

- **P0.0** `Tools/Smb2uIndex/index.py --check` passes: 5,496 labels sized
  for SMAS (USA), 4,937 checked against the cartridge's bytes, 0 failures;
  117/117 ROM-verified routine entries agree with the sizer. Its companion
  `gen_defs.py` generates `Source/Games/SMB2U/Generated/Defs.h` (RAM,
  defines, registers, struct fields) with asar's own arithmetic.
- **P0.1** `Soup::Fiber` (`Source/Core/Fiber.h/.cpp`): 26/26 smoke checks,
  Debug and Release, including a model of the WaitForVBlank loop and its
  conditional release, exception transport, abandonment without unwinding,
  and a real stack high-water mark (the TIB's committed stack). The yield
  is `YieldToHost()`, not `Yield()`: `<winbase.h>` defines a `Yield()` macro.
- **P0.2** `Games::SMB2U::Game` (`Game.cpp`, `VBlank.cpp`,
  `TitleScreen.cpp`): init, the four waits, the joypad poll, the whole
  VBlank routine (OAM/Mode 2/palette DMA, the stripe-image loader, the APU
  port writer), the IRQ routine and the Mode 2 table builder. Game RAM
  lives in Bus WRAM at real addresses (user decision; memory note
  `smb2u-ram-in-bus-wram`). The head of `ProcessTitleScreen` is translated
  too, because that is where NMI is first switched on -- without it the
  game (correctly) spins in its first wait forever with no VBlank.
- **P0.3** The real handoff, driven through the shell's own menus (title ->
  game select -> SMB2 -> file): GameMode07 uploads the SMB2U music bank
  ($1FC000, 11,478 bytes = exactly the listing's `$2CD6`) through the SPC
  handshake, GameMode08 commits, `$7FFF00 = 6`, and SMB2U runs 300 frames
  with 300 VBlanks. The Mode 2 table lands in VRAM $4800 byte-identical to
  WRAM; the fiber peaks at 12 KB of stack. SMB1's M2f trace is IDENTICAL
  to the cartridge (log6.txt) with all of this in.
- **The Mode 2 table builder is checked by an independent model**
  (`Tools/Smb2uIndex/mode2_model.py`): 99 inputs (screens 0/2/4 x frames
  0-32), 99 distinct tables, 0 mismatches -- including the two bytes it
  writes *before* the table and the 24-bit carry into bank $80 (ROM, so
  dropped) for frames above 16.
- **P0.4** offset-per-tile in `Soup::PPU` (`ApplyOffsetPerTile`): 15/15
  rule checks in `OffsetPerTileSmoke` (H and V entries, the exempt left
  column, the per-BG enable bits, fine-scroll retention, BG3's own scroll,
  Mode 4's single entry, and no effect outside modes 2/4/6). An A/B render
  with HEAD's PPU is byte-identical for SMB1, so the refactor changed
  nothing for existing modes. **Still owed: the check against a real
  capture** -- that needs M1's title graphics, and is M1's gate.

Two things found on the way that are not SMB2U's:

- `SMB1PlayerProbe --gfx screen --at 77 --set power` does **not** match
  `logscreen.txt` at HEAD either (first difference at scanline 23; the
  mid-screen `PIX` pixels differ outright, and the capture predates the
  `TIME` line). So that capture no longer describes today's probe run --
  worth a fresh Mesen capture before trusting the "224/224" claim again.
- `asmlib.py` (Tools/SmbllAlign) evaluates with Python's operator
  precedence and pre-evaluated defines; asar does neither (2.6). Harmless
  for alignment, wrong for reading constants.

### M1 -- title screen, story crawl and character select

**Re-scoped 2026-09-24 after reading the whole routine.** Two corrections
to what this section first said:

- **Character select is not part of `SMB2U_ProcessTitleScreen`.** On Start
  the title fades the music, clears `$00-$EF`, hides OAM and returns;
  character select is `CODE_118983` ($118927), which runs on the way into
  every level from `CODE_11817F`.
- **The Mode 2 offset-per-tile table is the character-select curtain, not
  the story text.** The title is in Mode 2 with a static table (frame index
  16, every entry `$2100`); `CODE_118983`'s `CODE_1189CB` loop animates the
  frame index 16 -> 0 to slide the curtain open, and `CODE_118AB9` closes it
  (screen index 2). So P0.4's real-game check belongs to M1b.

Split accordingly: **M1a** the title and story, **M1b** character select.

**M1a done 2026-09-24.** `TitleScreen.cpp` (the whole of
`SMB2U_ProcessTitleScreen`, translated with gotos on its own labels because
it is a web of BRLs, plus the graphics uploads, the palette buffer,
`CODE_14D84E` and `UploadLevelPreviewLevelTilemap`) and `Screens.cpp` (the
VRAM clear `CODE_14F953`/`CODE_14F9B0`, the OAM hide `CODE_14F9F0`, the VRAM
DMA helper `CODE_138AC4`, the two fades). Nine new manifest entries: the
data-only tails of banks `$11` (`$119780-$11FFFF`) and `$15`
(`$15E000-$15FFFF`), which replace P0's four pointer-table entries, and
seven title/character-select graphics, their addresses read from the
upload routines' own operands in the cartridge. Verified headlessly with
`Smb2uProbe --shot`: the title screen renders complete (border, logo,
copyright, the characters), the story crawl writes "STORY" and its lines,
wipes page one and writes page two. The exits: **the SMAS attract demo for
SMB2 is SMB2U's own title** (the only reads of `RunningDemoFlag` are here)
-- `Smb2uProbe --demo` shows the shell launch it and SMB2U hand back after
1,938 frames; X/Y fade out to the shell; Start returns into `CODE_11817F`.
Still owed: a Mesen comparison (title VRAM/CGRAM and the demo's length).

**M1b done 2026-09-24.** `CharacterSelect.cpp`: `CODE_118983` in full (the
curtain opening, the Left/Right/Select loop, A/B/Start to choose, the
raised hand, the curtain closing), `CODE_12FA39`'s per-character data load
(direct page moved to `$1100`/`$1200` mid-routine), `CODE_118812`'s world,
life and progress-square stripes, the highlight/unhighlight/arrow stripes,
the preview palette and the colour/layer resets; `VBlank.cpp` gains
`SMB2U_UploadLevelPreviewOrPauseMenuGraphics` (16 $200-byte chunks into
VRAM $2000-$2FFF, and the pause menu's graphics for M4). Eight manifest
entries, addresses again read from the cartridge's own tables and operands.
**The curtain is `Soup::PPU`'s offset-per-tile on a real game**: mid-wipe
the title splits down the centre and its halves slide outward while the
selection screen appears between them. Selections map to SMB2's internal
order (Mario 0, Peach 1, Toad 2, Luigi 3; Left increments, so Left from
Mario wraps to Peach); the chosen character raises a hand; through the
shell the life counter reads the save file's 5. After the curtain closes,
the level-preview screen ("WORLD 1-1", progress squares, the preview
tilemap) is already on screen from what M1 drew, and the game stops in
the `CODE_118921` stub (M2). Two retail side effects kept: the preview
upload's 16-bit `STA.b $0F` overwrites the frame counter at `$10` each
upload frame, and the preview palette tables are read through the bus
(mapped with the code after them) so an out-of-range world over-reads as
on hardware instead of wrapping.

Still owed for M1: the Mesen captures (title VRAM/CGRAM, the demo's
1,938 frames, and above all the curtain -- the first real-game check of
offset-per-tile). All three are on the pending-Mesen-checks list.

The original M1 list, kept for reference:

`SMB2U_ProcessTitleScreen` (`$128F48`) plus
`SMB2U_UploadTitleScreenGraphics`, `SMB2U_UploadCharacterSelectScreenGraphics`,
`SMB2U_BufferTitleScreenPaletteData`, `SMB2U_UpdateMode2ScreenScrollingData`,
the stripe-image upload engine, `SMB2U_HighlightCurrentlySelectedPlayer`,
`SMB2U_BufferCharacterSelectLifeCounterText`, and the title /
character-select tile and stripe data.

First, and now known to be **on the critical path** rather than a possible
detour (0, open Q1): it is the smallest complete thing that exercises *both*
pieces of new infrastructure -- the fiber model and offset-per-tile -- on
real translated code, and it is the game's actual entry point.

### M2 units (surveyed 2026-09-24)

Read off the listing after M1, in dependency order. Every address below is
from `Tools/Smb2uIndex/labels.json`.

- **Unit 1 -- the level data decoder** (~3,800 listing lines). `CODE_12FAD5`
  ($12FAD1: the sublevel header from `DATA_11D098`/`DATA_11D0AD`/`DATA_11D17F`
  -> the `$D9/$DA` pointer, horizontal/vertical, screen count),
  `CODE_12F263` (the buffer clear, through the SMAS shell's
  `InitializeSelectedRAM_Entry2` -- translate that too), the object-stream
  parser `CODE_12FBA8` ($12FBA4) with its 27-entry special-object table
  `DATA_12FB8D`, the four object dispatchers `CODE_12E460`/`CODE_12E47F`/
  `CODE_12E4A4`/`CODE_12EBA8` and everything under them (bank $12
  $E000-$F2xx), `CODE_12F720` (the ground), `CODE_12FC45`/`CODE_12FCA5`, the
  helpers `CODE_12F67C`/`CODE_12F690`/`CODE_12F8A7`, and
  `SMB2U_HandleLevelDataHacks`. The buffer is 16 x 15 metatiles per screen
  (`$F0` bytes; `DATA_11AAF0`/`AAFB`/`AB06` are the per-screen pointers
  `$7E2000 + n*$F0`), low bytes at `$7E2000`, high bytes `$7000` above.
  **Gate:** 1-1 sublevel 0's `$7E2000`/`$7E9000` byte-exact against a Mesen
  dump.
  **Done 2026-09-24** -- `Source/Games/SMB2U/LevelLoad.cpp`. The survey
  undercounted: `reach.py` puts the unit at ~600 routines and ~4,700
  listing lines (~390 in bank $12, ~200 in bank $15 -- the cave terrain
  generator `CODE_159400`, vase interiors, 5-3's tree, Wart's room, the boss
  rooms' checkered walls -- and bank $14's door frames), plus
  `SMB2U_HandleLevelDataHacks` (~350 more). Corrections to the survey:
  the buffer clear is `CODE_12F240` (spread over the preview's fade by
  `CODE_12F4D0`), not `CODE_12F263`, which only zeroes the layer and camera
  positions; and decoding is two-phase -- `CODE_12F4F1` lays down *every*
  sublevel's terrain, `CODE_12FAD5` the current sublevel's load-time
  objects. It is the one SMB2U file translated at register level (A/X/Y/C
  as members, `goto` for branches): the routines pass values in registers
  and the carry far more than in RAM. Three new manifest entries
  (re-import the ROM once): bank $15's two data regions
  (`SMB2U_Bank15PreCaveTables`, `SMB2U_Bank15LevelData`) and
  `SMB2U_TowerRoofTileTables` -- `CODE_12F1F3` indexes `DATA_12F1E3` with
  `$076A >> 1`, and `$076A` is only ever INCed, so on 4-3's tower roof the
  read runs past the table into the next one and the routine's own code;
  the port reads those bytes from the ROM. The other 43 small tables
  between code are transcribed and byte-checked by
  `Tools/Smb2uIndex/check_tables.py`. **`$0768` is not a rare flag**:
  `CODE_118921` INCs it on entering a new level, right before
  `CODE_12F4D0`, and clears it after -- so the terrain pass always runs
  with it set (it switches on `CODE_12E5B4`'s cliff shaping and the tower
  roof), and `CODE_12FAD5` with it clear. Both sides of the gate mirror
  that.
  **The gate was replaced by a stronger one that needs no Mesen**:
  `Tools/Smb2uIndex/cpu65816.py` runs the cartridge's own decoder from the
  port's RAM, and `decode_sweep.py` compares all 128 KB of WRAM for every
  level and sublevel -- **115/115 identical** under the cartridge's own
  sequence, and again with the flags the loader-start state leaves clear
  (Layer 3 screen 4, `$0776`, an unlocked door, a sublevel loaded from
  inside a vase): 3 x 115, 0 differing. The routines are not yet called by
  the game: the loader that calls them is Unit 4.
- **Unit 2 -- level graphics, palettes, header side effects.** `CODE_1385DA`
  ($1385DA, the per-sublevel tileset uploads), the giant-tree/ice-rock
  graphics hack, `SMB2U_BufferLevelPalette`, `CODE_14D0F2`,
  `SMB2U_UploadBossSpriteGraphics`, `SMB2U_UploadLayer3Graphics`,
  `CODE_14F500`/`CODE_14F64A` (Layer 3), `SMB2U_LoadLayer2BGHeader`,
  `SMB2U_CheckIfLevelUsesAnHDMAGradient`/`BufferHDMAGradient`,
  `SMB2U_SetLevelMusic`. **Gate:** CGRAM and the uploaded VRAM character
  data for 1-1.
  **Done 2026-09-24** -- `Source/Games/SMB2U/LevelGraphics.cpp`, the
  loader's graphics half in `CODE_1181A8`'s order: the ice rock / giant
  tree and brick building (`$4000`/`$4400`), `CODE_1385DA`'s per-sublevel
  foreground and background sets (`$2C00`-`$3C00`, the pyramid over
  `$3000`), the Layer 3 Map16 clear `CODE_14F64A`, the Layer 2 header
  flags, the Layer 3 background `CODE_14F500` (its block copy and patches
  from bank $15), the level palette (`SMB2U_BufferLevelPalette` and its
  four bank-$13 helpers), the fixed colour and colour math
  (`CODE_14D0F2`), the boss graphics and the Layer 3 tiles. About 1,000
  listing lines; ordinary `Game` members, not register level. Not here
  after all: `SMB2U_SetLevelMusic` and the HDMA gradient check, which run
  in the loader's tail (`CODE_118257`, after the layer streamers), so they
  go with Units 3-4; and `SMB2U_BufferSpriteListData` (M3). Manifest: SMB2U's graphics are now mapped as whole banks
  (`SMB2U_GFX_Bank16`-`1D`, `SMB2U_GFX_Layer3`), replacing thirteen `$800`
  pieces, plus bank $13's three data regions and bank $14's palettes --
  **re-import the ROM**. The graphics' addresses come from the
  cartridge's operands; the listing's graphics are placeholder incbins, so
  no label past each bank's first has an address. `CODE_14F52C`'s jump
  table has one entry, so a header with bits 7-6 = 1 or 2 would jump into
  RAM on the cartridge; the port stops there instead (no level has one).
  **Gate:** the oracle again, extended with a VRAM/CGRAM model --
  `oracle_level.run_loader` runs the loader's sequence in the cartridge's
  code, `Smb2uProbe --load-sweep` the port's, `decode_sweep.py --load`
  compares WRAM *and* VRAM on every level and sublevel: **115/115
  identical**, as the cartridge runs it and in two flag variants (a vase
  with warp type 2; the subspace flags with warp type 1). One exclusion,
  measured rather than assumed: 65 of the 115 sublevels have a zero
  graphics pick, so `CODE_1385DA` DMAs WRAM `$0000-$07FF` -- the live stack
  page included -- into a tile slot, and the 16-17 VRAM bytes that are
  images of the stack are skipped (the interpreter tracks exactly which).
  On the console those bytes are whatever the stack held; presumably the
  slot is unused in those sublevels, which the Unit 4 play-through will
  show.
- **Unit 3 -- the layer streamers.** The horizontal loaders
  `CODE_14ED60`/`CODE_13F000`/`CODE_158000`, `CODE_119451`, and the VBlank's
  `SMB2U_UpdateLayer2Tilemap`/`UpdateLayer3Tilemap` (currently stubs).
  **Gate:** BG1/BG2/BG3 tilemaps of 1-1's first screen byte-exact.
  **Done 2026-09-24, in two parts.**
  *3a* -- `Layer2Decode.cpp`: the Layer 2 background decoder `CODE_12FD9A`
  (listed under Unit 4 above, but it is what the Layer 2 streamer reads):
  clear `$7F2000`, then every sublevel's background stream through the
  bank-$13 interpreter `CODE_139729` (~1,500 listing lines, register level,
  93-entry object table). **20/20 levels identical** in WRAM against the
  cartridge's code (`decode_sweep.py --layer2`), first run.
  *3b* -- `LayerStreamers.cpp`: `CODE_118257`, the loader's horizontal
  tail loop -- the three stripe uploads (`CODE_119451`,
  `SMB2U_UpdateLayer2Tilemap`/`UpdateLayer3Tilemap`, now also live in the
  VBlank routine) and the three column streamers, with the player's
  entrance placement (`CODE_128DB6`, the six entrance types through
  `SMB2U_ExecutePtr`, and the potion door's sprite) and
  `SMB2U_SetLevelMusic`. Streamers at register level, uploads as `Game`
  members. Two findings: `SMB2U_ExecutePtr` builds its jump in scratch
  `$0A`-`$0D` and those bytes outlive the call, so the port writes them
  too; and `CODE_15832E` can index `DATA_15832A` at -1, reading the RTL
  before it. A `SOUP_SMB2U_STRIPES=1` log lists every record the uploads
  send. **Gate:** `oracle_level.run_stream` (Layer 2 decode, terrain,
  loader, stream loop, stopping at `$11829F`) against `Smb2uProbe
  --stream-sweep`: **115/115 identical in WRAM and VRAM** (78 of them
  horizontal, so running the loop), in five variants -- as the cartridge
  runs it, entering by a door, from a vase back to the return point, by a
  potion door (the door sprite spawns), and in subspace. Getting there
  found one harness defect worth knowing: the loader's `CODE_14F9A0` fills
  VRAM by DMA without setting channel 1's source bank, so it inherits the
  last DMA's (`$7F` after a level's VBlank); the sweep passed every case
  alone and failed in sequence until snapshots carried the DMA registers.
  On the cartridge that inheritance is real and the port reproduces it,
  because its DMA is register-level. Not covered: a vase (flag 1) on a
  horizontal sublevel, where `CODE_119451`'s record stride ($44) and the
  Layer 1 builder's ($40) disagree and the scan runs on into bank $11 code
  looking for a terminator -- the port now addresses that scan exactly
  (DB = $11, 16-bit X), but bank $11's code is not mapped, so it would
  stop at a different byte. Whether any real load reaches that state is
  Unit 5's question (vase interiors look vertical).
- **Unit 4 -- the level-entry sequence.** `CODE_118921` (the preview's hold
  and exit: `LoadCheckpointInformation`, `CODE_12FD9A`, `CODE_12F4D0`,
  `CODE_118B2E`, `CODE_1190FE`, `CODE_138062`, `CODE_12FA14`,
  `CODE_11913B`), `CODE_1181A8`'s own body and `CODE_14E35A`, with the
  per-frame main loop `CODE_118257` present but its sprite/player calls
  stubbed for M3. **Gate:** Start through character select to 1-1 on
  screen, headlessly and in the app.
  **Done 2026-09-24** -- `Source/Games/SMB2U/LevelEntry.cpp`, and the
  blocking stub in `Game.cpp` is gone: character select now runs on into
  the level. `CODE_118921` holds the preview (`$80` frames or a button),
  fades out through `CODE_12F4D0` (whose fade steps clear the level buffer
  a quarter at a time, then the terrain pass) and uploads the global
  sprite graphics (`CODE_138062`, whose addresses are the cartridge's
  operands -- the listing's are placeholder incbins) and the character's
  palette (`CODE_12FA14`). `CODE_1181A8` is the loader Units 1-3 were
  checked in pieces, now called in its own order, then its two tails (the
  vertical one sets Layers 1-3's Y pages), the HDMA sky gradient
  (`SMB2U_CheckIfLevelUsesAnHDMAGradient`/`BufferHDMAGradient`, new
  manifest entry `SMB2U_HDMAGradientTables`) and the fade-in; then both
  main loops (`CODE_1182CE`, `CODE_1183F9`), with the SMAS debug mode's
  frame advance. Not in this unit, stubbed with their milestone: the
  sprite list, the fade-in's three draws (the health counter -- it calls
  the layer-shake code -- `CODE_129B00`, the player's first frame, and the
  Bob-omb door), the main loops' per-frame work (`CODE_14DF1F`,
  `CODE_14DFCB`), the vase window HDMA, pause, leaving the level and
  teleports (M3/M4). The survey missed two VBlank pieces that are M2:
  `CODE_138B2A`, stubbed as "dynamic sprite graphics" since P0, also
  carries the level's animated tiles and the conveyor belt in its tail, and
  `SMB2U_LevelTileAnimations` computes them; both are now in `VBlank.cpp`,
  the player's half included (manifest `SMB2U_GFX_Player`, bank `$2F`).
  `CODE_138B2A` opens with a retail glitch that decides its behaviour: it
  tests the screen mirror as `LDY.b $FE` with D = `$4300`, i.e. open bus
  at `$43FE`, which returns the operand byte `$FE` -- so its force-blank
  test can never pass; the port models the read as that constant.
  **Re-import the ROM** (two new manifest entries).
  **Gate:** `oracle_level.run_entry` runs `CODE_118921` and `CODE_1181A8`
  in the cartridge's code up to either main loop, with each WaitForVBlank's
  spin (`$11802D`) released as the NMI's `DEC` would and no VBlank routine
  -- and `Smb2uProbe --entry-sweep` runs the port's the same way
  (`DebugEnterLevel`, `debugInstantVBlank_`): **115/115 identical in WRAM and VRAM**, first full run. Headlessly
  with the real VBlank, `Smb2uProbe --shell --frames 1000 --press 250:S
  --press 470:A --shot 850` shows 1-1's opening: the red door in the sky
  above the clouds, under the gradient. The in-app run and a Mesen compare
  are the user's.
  The VBlank routine is checked the same way (`vblank_check.py`): three
  VBlanks from each case's state at the main loop, in the cartridge's code
  and the port's -- **115/115 identical** in WRAM, VRAM and CGRAM, with the APU
  ports echoing the CPU on both sides (the real engine's echo is the one
  input the oracle cannot supply).
  Since the game no longer stops at `CODE_118921`, `Smb2uProbe` sets
  `SOUP_SMB2U_HOLD_BEFORE_LEVEL=1` for every dump and sweep, which parks
  the fiber there as the old stub did.
- **Unit 5 (M2b) -- vertical levels.** `CODE_11833B`, `CODE_14E6B0`/
  `CODE_13F500`/`CODE_158500`. 1-1's vase interiors need them.
  **Done 2026-09-24**, before Unit 4 because 1-1's first sublevel is
  vertical. `LayerStreamers.cpp` gained the three row streamers --
  `CODE_14E6B0` (Layer 1: the row pointers for all three layers, the
  camera's Y through `CODE_128F1F`, the entrance), `CODE_13F500` (Layer 2)
  and `CODE_158500` (Layer 3) with their builders, which write 16
  metatiles' top or bottom halves as one `$40`-byte record, alternating
  per call -- and `CODE_11833B`'s loop shares the horizontal loop's body.
  Deltas from the column streamers worth knowing: Layer 1's row builder
  has no vase case for the level buffer's screen (`CODE_14EBCF`, unlike
  `CODE_14F203`) and tests the vase *warp type* `$04EF`, not `$0628`,
  for tile `$AB`; the Layer 2/3 half-row toggles `$02C1`/`$074F` are not
  reset on the first call, so they carry over from the last load.
  **Gate:** `run_stream` now runs `CODE_11833B` to `$118371` on a vertical
  sublevel: **115 cases x 7 variants, 0 differing** in WRAM and VRAM (37
  of them vertical) -- the five Unit 3b variants plus `--poke-late
  04EF:01` and `04EF:02` for the vase-tile branch (the level buffer holds
  tile `$AB` in 15 of the 37 vertical sublevels). First run, no fixes.

### M2 -- a level on screen (1-1, first screen)

The level-load half of the main loop (`CODE_1181A8`-`CODE_1182C1`):
`SMB2U_LoadLayer2BGHeader`, `SMB2U_HandleLevelDataHacks`, the object-stream
to Map16 decoder, the horizontal layer 1/2/3 loaders
(`CODE_14ED60`/`CODE_13F000`/`CODE_158000`), `SMB2U_BufferLevelPalette`,
`SMB2U_CheckIfLevelUsesAnHDMAGradient` + `SMB2U_BufferHDMAGradient`,
`SMB2U_UploadLayer3Graphics`, `SMB2U_SetLevelMusic`, the level-preview screen
and `SMB2U_DrawHealthCounter`.

**M2b**: the vertical variants (`CODE_14E6B0`/`CODE_13F500`/`CODE_158500` and
`CODE_11833B`) -- 1-1 needs them for its vase interiors, so M2 is not really
done without them.

### M3 -- 1-1 playable

Slot infrastructure first (`SMB2U_FindFreeNormalSpriteSlot`,
`SMB2U_SubOffScreen`, `SMB2U_BufferSpriteListData`,
`SMB2U_UpdatePlayerSpritePosition`,
`SMB2U_CheckIfGeneratorShouldSpawnNewSprite`, and the nine-entry
`NorSprStatus` dispatch), then the player: the nine `PlayerStateNN_*`
handlers off the line-6380 table, per-character stats, tile collision,
`SMB2U_DrawPlayerSprite`, `SMB2U_CheckIfPlayerIsTouchingTheScreenEdge`,
scrolling, pick-up and throw, veggies, doors and vases
(`SMB2U_ProcessBobOmbDoor`, `SMB2U_LoadVaseInteriorLevelData`,
`SMB2U_InitializeVaseInteriorWindowHDMA`,
`SMB2U_GoToReturnPointUponLeavingVaseOrSubspace`), subspace, and checkpoints.

Biggest milestone by a distance, and the one where 1.2 bites -- budget for it
accordingly and expect it to subdivide the way SMB1's M2 and M3 did.

#### M3 units (surveyed 2026-09-24)

The level's frame is `CODE_14DF1F` (horizontal) / `CODE_14DFCB` (vertical),
bank `$14`: the player (`CODE_128000`/`CODE_128008`, the state machine off
`DATA_12803F`), the scroll (`CODE_14EE7A` / `CODE_14E754`), the on-screen
position and screen-exit checks (`CODE_14E0A8`), the player's draw, then
`CODE_14DF7D`: the sprites (`CODE_129B00`, whose first frame initialises
and whose every later frame is `CODE_129C6B`), the health counter, four
palette animations, `CODE_14E44F`, `CODE_14E2B1` and the Bob-omb door.
`reach.py` sizes (each with the others as leaves; macro-placed routines
are not followed, so these undercount): the player ~2,200 lines, the two
scrolls ~1,000 each (much of it the streamers already ported), the sprite
engine ~6,200 with every sprite (M4's included).

- **Unit 0 -- the frame check.** The M2 gates' shape, per frame: the probe
  plays a level with scripted input and dumps the state before and after
  each call of the frame routine; `frame_check.py` runs the cartridge's
  frame routine from each "before" and compares with the "after". Routines
  the port still stubs are hooked to return at once on the oracle side
  too, so each unit is checked in place as it lands.
  **Done 2026-09-24** -- `Smb2uProbe --frame-check DIR` (the hook is
  `Game::SetDebugFrameHook`; the run uses `SilentSongProvider`, since the
  frame reads `$2142` and the dump now carries the four APU ports) and
  `Tools/Smb2uIndex/frame_check.py`. With it, `LevelFrame.cpp`: both frame
  routines and their small leaves translated (`CODE_14DEB1`, `CODE_14E137`,
  `CODE_14E0A8` with the screen exits and `CODE_14E39F`, `CODE_14E2C9`,
  `CODE_14E2B1`/`CODE_14E2F8`, `CODE_14E44F`, the timers), and every
  unit-sized piece a named stub the units replace. 233 frames of 1-1,
  0 differing. Two retail details: the vertical frame's world-clear branch
  runs the *horizontal* frame's tail, horizontal scroll included, and the
  frames test the door type differently (`BCC` vs `BNE` against 5).
  Open: `CODE_14E39F` saves the caller's X to `$0D` when the player dies
  carrying something; X there is the scroll routine's, unknown until Unit
  2, so the port leaves that store out for now.
- **Unit 1 -- the player.** `CODE_128008` and everything under it: the
  nine states, the per-character physics (`SMB2U_CharacterStats`), tile
  collision against the level buffer, climbing, doors (`CODE_128932`),
  and the hurt/grow checks.
  **Done 2026-09-24** -- `Source/Games/SMB2U/Player.cpp`, register level,
  ~1,900 lines: the state dispatch (through `SMB2U_ExecutePtr`, whose
  scratch the port writes), all nine states, jump/gravity/hover, walking
  and the speed caps, throwing, tile collision (`CODE_128565`: the probe
  `CODE_13F900` and the solidity test `CODE_13F99C`), vines, cherries and
  the star, quicksand, spikes, pulling items, vases, doors (orange,
  locked, the brown door with its palette fade) and the tile writer
  `CODE_128BF4`. The bank-$12 slot helpers the streamers already had moved
  into `SpriteSlots.h`, shared. Stubbed: 6-3's Bob-omb door
  (`SMB2U_ProcessBobOmbDoor`, M4). New manifest entry
  `SMB2U_FlaggedTileTable` ($14CCBD, mapped $100: the probe indexes it by
  any tile and reads on into code). Two things the translation had to
  get right that are easy to miss: the vine grab's `PLA` x4 returns out of
  the whole normal state, and in the jump the power-jump branch's
  `LDA #Joypad_None` also zeroes A before the `ROL` that picks the jump
  table's row. USA arms throughout (charge $3C, the plain movement add).
- **Unit 2 -- scrolling.** `CODE_14EE7A` and `CODE_14E754` with the
  streamers' scroll-direction halves (the row/column pointers going up and
  left), `CODE_14E137`, `CODE_14E0A8`, `CODE_14E2C9`, `CODE_14E2B1`.
  **Done 2026-09-24** -- in `LayerStreamers.cpp` beside the streamers it
  drives: the vertical camera (18-frame, 72-pixel moves in 4-pixel steps
  that lock everything, rows streamed every 8 pixels and the entered row
  redrawn on the first frame) and the horizontal one (a pixel at a time,
  Layer 2 at half speed, Layer 3 at a quarter, columns at every 16), with
  the up/left halves of all three layers' pointer steps. The small
  leaves were Unit 0's.
  **Units 0-2's gate:** `frame_check.py` over 1-1 from the level's first
  frame -- 233 frames with no input, and 933 with a script (walk, jump,
  run, a charged power jump, walking off the hill into the next screen) --
  **0 differing**, with the draws and the sprites hooked on both sides.
  Not yet exercised: pulling, climbing, doors, vases, throwing.
- **Unit 3 -- the player's draw and the HUD.** `SMB2U_DrawPlayerSprite`,
  `SMB2U_DrawHealthCounter` (with the layer shake it calls), the four
  palette animations, `CODE_14E44F`, the Bob-omb door.
  **Done 2026-09-24** -- `Source/Games/SMB2U/PlayerGraphics.cpp`: the
  player's two OAM entries (with the vertical level's wrap copy and the
  hurt flicker) and `CODE_14E57C`, which picks the four 32-byte tile rows
  the VBlank's `CODE_138B2A` uploads; the star/hurt flash and the
  power-jump flash palettes; the candle, Giant Phanto, ice-crystal and
  Layer 3 star palette animations; the health counter with the POW's
  layer shake (`CODE_12BAB4`'s A = 0 half); 6-3's Bob-omb door. Two new
  manifest entries (`SMB2U_Bank13PaletteAnimData`,
  `SMB2U_PlayerTilePointerTables`). Frame check: the same 933-frame
  scripted run of 1-1, **0 differing** with all of it live; the player
  and the hearts now show.
- **Unit 4 -- the sprite engine's spine.** `CODE_129B00`/`CODE_129C6B`,
  `SMB2U_BufferSpriteListData`, slot management, the status dispatch, and
  the shared services (sprite vs tiles, vs player, carrying and throwing,
  the draw).
  **4a done 2026-09-24** -- `Source/Games/SMB2U/Sprites.cpp`: the first
  frame (`CODE_129B00`: the sublevel's sprite state, a sprite carried
  through the transition, the sprite-list sweep around the camera), the
  per-frame engine (`CODE_129C6B`: sprite-list spawning at the edge moved
  toward, the stopwatch, each slot's OAM index, timers, random numbers and
  screen position, the status dispatch, the generator), the default init
  (`CODE_129F9D`, used by 34 IDs) and `SMB2U_BufferSpriteListData`. The
  dispatch reads the cartridge's own tables and switches on the target;
  `oracle_level.sprite_hooks` hooks the complement (its `IMPLEMENTED` must
  match). SMB2U's code banks $11-$15 are now mapped whole (bank $12's
  shifted regions make sizing tables one by one error-prone): **re-import**.
  **The level frame now shares one register file** (`RegisterMachine`'s
  `Regs`, `Game::cpu_`): the sprites' first frame reads the carry the
  health counter left, the sprite list's ExecutePtr saves the Y the draw
  left, the death routine saves the X the scroll left. `LevelFrame.cpp`
  moved to register level, HideOam leaves A = X = $80 with the carry, and
  the frame-check dumps carry the registers so both sides enter each frame
  with the same ones. Gate: the 1-1 entry (now including the sprites'
  first frame) and its VBlank identical; the 933-frame run identical, with
  1-1's two blue Shy Guys spawning (their status routine is 4b's).
  **4b done 2026-09-24** -- the rest of the spine, all in `Sprites.cpp`:
  `NorSprStatus01_Normal` and its per-frame chain, the generic draw
  (`SMB2U_GenericSpriteGraphicsRt` with Entry2, `CODE_12C041`/`CODE_12C105`,
  the vertical level's wrap copy, `CODE_14E483`'s free-OAM search, the boss
  flash and the spinning coin), sprite-to-sprite collision with all five
  collision types and `SMB2U_DamagePlayer`, carrying
  (`SMB2U_ProcessCarriedSprite`, the bomb fuse), statuses 02-09 (the
  explosion's flash and bombable rocks, the boss puff that opens the light
  door, the mini Fryguy that beats Fryguy), `SMB2U_FindFreeNormalSpriteSlot`
  and `SMB2U_SpawnMagicCarpet`. The twenty sprites with their own drawing
  are logged and hooked at their `JMP` targets (`SPRITE_OWN_DRAW`).
  `SpriteEngine` holds a `Game&` (a friend) for the door, the return point,
  the death and the HP refill. `Smb2uProbe --level-poke N:ADDR:VAL` stages
  WRAM before level frame N (the frame check's frame numbering). Gate: the
  933-frame run identical, plus staged runs, each identical: a thrown Shy
  Guy into another, a side hit, standing on one and picking it up, a fatal
  hit, a mushroom block stood on, every status 02-09 in turn, a boss puff,
  and a Pidgit's carpet. **Not yet exercised**: carrying (it runs from each
  sprite's own status-1 routine, so it waits for Unit 5's walker), the
  explosion actually breaking a rock, and collision types 01 and 04.
- **Unit 5 -- 1-1's sprites.** Whatever 1-1 spawns (Shy Guys, Tweeters,
  Trouters, Birdo and her egg, the vegetables and other pluckables, the
  potion and its door, the mushroom, the crystal ball, the Hawkmouth),
  taken from the level's sprite list, not guessed.
  **Done 2026-09-24** (five commits, `Sprites.cpp`): the sprite-vs-tile
  collision (`SMB2U_HandleNormalSpriteLevelCollision`), the walkers
  (`$12B4D1`: Shy Guys, Tweeter, Porcupo, Snifits and their bullets), both
  Ninjis, the Hoopster, the falling log, the Trouter, Birdo with her draw
  and her egg/the bullet, the Beezos, every item (vegetables, coin, 1-up,
  crystal, mushroom, stopwatch, key, bomb, potion, heart, star, mushroom
  block, POW) and the door, and the Hawkmouth with its draw. The tile probe
  (`CODE_13F900` and its helpers) moved into `SpriteSlots.h`; the door's
  and the block's tile writes reach `PlayerEngine` through `Game` wrappers
  on the shared registers. 1-1's sprite lists hold IDs `$01-$03`, `$0E`,
  `$14` and `$3B`; everything else was staged. Gate: each routine staged
  beside the player with `--level-poke` (property bytes from the ROM tables
  where a staged ID needs them), 933/933 identical per run. **Not yet
  exercised**: the Hawkmouth's swallow (it ends the level, which blocks in
  the port until Unit 6), Birdo's fire (types 1/2) and the fireball
  (`$12AACE`, still hooked), carrying a Pidgit's carpet (`$12C4F6`).
- **Unit 6 -- the level's transitions** (added 2026-09-24; without these
  1-1 cannot be finished): the teleport through doors
  (`CODE_118321`/`CODE_118445` with `CODE_14E30F` and
  `SMB2U_StoreNewCheckpointInformation`; **done**, `Game::Teleport_CODE_118321`),
  a death (`CODE_118B8D` with `ExitLevelAction` 1: the character-select
  screen again with the life count, `CODE_14DA0A`/`CODE_1187ED`, then the
  preview and the level from its checkpoint through the full
  `SMB2U_LoadCheckpointInformation`), the level cleared (action 3,
  `CODE_118D14`; its bonus chance is M4's, so a stub there), game over
  (action 2, M4), and the vase/subspace loop (`CODE_1185F8`: subspace from
  a potion's door, vase interiors, their own streamers and frame routine
  `CODE_14DEBC`).
  **Done 2026-09-24 except the vase path**: the teleport; a death
  (`LeaveLevel_CODE_118B8D`: the "EXTRA LIFE" character select rebuilt by
  `CODE_14DA0A`, `CODE_1189EC` split out of the character select, the
  preview, the checkpoint); subspace (`VaseOrSubspace_CODE_1185F8`:
  `SMB2U_GenerateSubspaceLevelData` in `LevelDecoder`, the six layer
  save/restore routines in `LayerStreamer`, `CODE_14DEBC` in
  `LevelFrameEngine`, the return through `CODE_1186E8`). Game over and the
  level cleared block as M4 stubs; a vase blocks as an M3 stub (1-1 has
  none). Gate: `Smb2uProbe --subspace-check N` + `subspace_check.py` run the
  cartridge's `CODE_1185F8` and `CODE_1186E8` from the port's state
  (`oracle_level.run_subspace`, VBlanks released as in `run_entry`) --
  WRAM and VRAM identical both ways; `frame_check.py` runs `CODE_14DEBC`
  inside subspace; staged runs, all identical: a forced teleport (915
  frames), a death and the restart (1702), a door entered into subspace and
  the kick-out (1544, 376 inside), and the Hawkmouth swallowing the player
  up to the level exit (790).
  **M3's gate passed 2026-09-25**: the user played 1-1 start to finish in
  the Release build ("played well and looked fine"). The one defect found,
  a shell pulled from the grass never appearing, was the untranslated
  `SMB2U_NorSpr35_KoopaShell_Status01`; translated (9bdee81) and confirmed
  in play, wall puff included.
  **Gate for M3:** 1-1 played start to finish in the app, and the frame
  check clean over scripted runs of it.

### M4 -- enemies, bosses, the rest of the loop

Bank `$12`'s 71 sprite IDs, generator sprites, the bosses and
`SMB2U_UploadBossSpriteGraphics`, the pause menu
(`SMB2U_HandleLevelPauseMenuWindowingAndColorMath`), game over, warp zones,
and the slot-machine bonus game.

#### M4 progress (2026-09-25)

- **M3's leftover, the vase path** (`CODE_1185F8` with the flag 1):
  `CODE_14E425` (the vase header to `$1A00`), `SMB2U_LoadGenericVaseLevelData`
  in `LevelDecoder` (buffer screen `$0A` filled with `$40`, the level's vase
  built into it, the stream through `CODE_12F610`), the vase's foreground
  (`CODE_138AAB`), Layer 2 (`CODE_139D53`/`CODE_1397F3`, 6-1's entrance vase
  included) and Layer 3 (`CODE_14F666`/`CODE_14F6F8`, through
  `CODE_14F538`'s `CODE_14F555` random-area entry), and the window:
  `SMB2U_InitializeVaseInteriorWindowHDMA`, `CODE_14D8EC`'s colours and the
  per-frame `CODE_14D8A2`. Gate: `--subspace-check N:1:LEVEL` (the flag and
  the level set before the load) against `oracle_level.run_subspace` --
  identical for the load in all six vase levels (1-2, 2-1, 2-2, 2-3, 5-2,
  6-1) and for the way back out in the first five; 6-1's way out, staged
  over 1-1's buffers, runs the cartridge itself into a `BRK`, so it is a
  staging artefact, not a check. A live staged run (a vase entered from
  1-1 with 1-2's number) is frame-check identical over 1182 frames, 440 of
  them inside.
- **Unit 1, leaving a level**: the level cleared and the bonus chance
  (3271ce0), and the warp zone (`CODE_118D1A`: the wave out, the WARP
  screen, the wave in; `SMB2U_InitializeWavyScreenEfffectRAM`,
  `CODE_14D3A4` through the multiplier, `SMB2U_InitializeHDMAWaveEffectTable`).
  Gate: `--exit-check N:4:0` from worlds 1, 3, 4 and 5 -- identical, the
  world change and its stripe included.
- **Unit 2, game over** (`CODE_118C0F`): the screen, its blinking cursor,
  and the menu shared with the pause menu -- `SMB2U_MovePauseAndGameOverMenuCursor`,
  `SMB2U_ProcessPauseAndGameOverMenuOptions`, `CODE_14D2FA` and
  `SMB2U_SaveGame` (bank `$00`, `$009152`). SAVE & QUIT goes to the SMAS
  title through `ExitToShell`. Gate: `--exit-check N:2:0:PAD` (pads 1 and
  2: save and continue, continue) -- WRAM, VRAM and now **SRAM** identical;
  `exit_check.py` compares SRAM too since this unit.
- **Unit 3, the pause menu** (`CODE_11848F`): the allow checks, the iris
  (`SMB2U_HandleLevelPauseMenuWindowingAndColorMath` over the `$7FF000`/
  `$7FF200` window tables, `SMB2U_InitializePauseMenuWindowingAndColorMathParameters`),
  the letters and digits (`CODE_14D269`), the menu, L+R with Select killing
  the player, and the restore; `CODE_13FB47` (the hearts) split out of
  `SMB2U_DrawHealthCounter`. A pause that finds the vase/subspace flag
  already set lands in `CODE_1186D4`'s frame loop, as the ROM does. Gate:
  `--pause-check N:PAD` + `exit_check.py D PAD --pause`
  (`oracle_level.run_pause`), pads 3-5.
- **Unit 4, every remaining sprite** (2026-09-25): all 71 IDs' init,
  status and draw routines and all four generators are now translated --
  no dispatch target is left to `Untranslated`. Four files included inside
  `SpriteEngine` (no CMake change): `SpritesM4A.inc` (world 1: the Yellow
  Beezo's init, Phanto, the Sparks, both Cobrats, the fireball, the
  Bob-omb, Pidgit and the magic carpet with bank $15's `CODE_15D21F`),
  `SpritesM4B.inc` (Mouser, Tryclyde, Pokey, the Pansers, generators $47
  and $48), `SpritesM4C.inc` (Ostro, Porcupo's draw, the Albatosses with
  bank $13's `CODE_139110`, Flurry, the spawning vases, the Autobomb and
  its fireball, the water spout) and `SpritesM4D.inc` (Fryguy and the Mini
  Fryguys, Clawgrip and his rock, the Hawkmouth boss, Wart and his bubbles,
  the rocket, the veggie generator). Three entry points into the middle of
  existing routines were split out for them: `CODE_12BED6`/`CODE_12BEFD`
  (the tail of `GenericSpriteGraphicsRt_Entry2`, entered by the rocket and
  the Albatosses), `CODE_12B4DA` (the walker after its level collision,
  Flurry) and `CODE_12B013` (Birdo's spit, shared with the Autobomb). The
  Hawkmouth boss's swallow ends `PLA` x4 -- out of the whole sprite frame to
  `CODE_129B00`'s `RTL` -- through `unwindSpriteFrame_`, checked after
  `CODE_12A93D` and `CODE_129D57`.
  **Staging through the sprite list:** `build/smb2u-scratch/stage_spawn.py`
  inserts entries into the RAM copy of the level's sprite list at the
  camera's spawn column, so the ROM's own parser spawns each sprite and runs
  its init under the frame check (1-1 after the teleport poke, slots 0-4
  cleared first; one spawn per frame). Every group was run that way, with
  pokes to reach the rare paths (a Bob-omb's short fuse, the Phanto woken,
  Fryguy at 1 HP, Wart at 0, the Hawkmouth boss's stage mouth opened).

### M5 -- endings, save, polish

`SMB2U_ProcessEndingPart1/2/3`, the cast list, `SMB2U_ProcessTheEnding`,
`SMB2U_SaveGame` (**note: placed at `$009152`, in bank `$00`**), level tile
animations and the remaining palette animations.

#### M5 progress (2026-09-25)

`Ending.cpp` (new; `class EndingEngine`, register level on the shared
register file) has the whole ending: `SMB2U_ProcessTheEnding` and its
graphics uploads; part 1 (the player freeing the Subcons: states 00-04, the
cork, the flying Subcons and their shared position helpers, the fades --
`UpdateEndingSpritePosition_X/_Y`'s `LSR $01` that drops the carry is kept);
part 2 (the heroes waving, Wart carried off and pummelled, the
contributions and the top contributor's name); part 3 (Mario asleep under
the thought bubble, his stirring, the cast list's eleven states with its
three rising rows, Tryclyde last, Wart's rise, snicker and fade, THE END);
and the ending's pause menu (`SMB2U_HandleEndingPauseMenu`, PUSH START,
the two-row menu over the level menu's window tables, its row 0 fading
into `ExitToShell` and row 1 jumping into the shared save-and-quit path).
Game-side: `SaveAndQuit_CODE_14DB29` split out of the menu options,
`DrawEndingMenuCursor_CODE_14DC1B`, `SetSleepingMariosAnimationFrame` and
the VBlank's `CODE_138C7D` (the sleeping Mario's $800-byte frame).
`DATA_138C09` is now read off the mapped bank `$13`, so no stubs are left
in SMB2U.

Two register leaks the gate found: `PollJoypadInputs` leaves X = the port,
Y = the held high byte and A = the new presses, and `CODE_14DC1B` leaves Y
= the cursor's blink phase; the cast list's `SMB2U_ExecutePtr` saves that
Y into `$0D`, so both now write the shared registers.

Gate: `Smb2uProbe --frame-check D --ending-check N:W1,... [--ending-pad S]`
(7-2 cleared, then the ending with instant VBlanks, dumps at waits W1...)
against `Tools/Smb2uIndex/ending_check.py D W1,... [S]`, which runs the
cartridge's own code (`oracle_level.run_level_exit` with checkpoints).
WRAM, SRAM and VRAM identical at every checkpoint: part 1 (waits 5-850),
part 2 (860-2700, with three sets of contribution counts: one
leader, a three-way tie at the `$63` cap, and a two-digit lead with a tie
below it), part 3 (2700-10675: the dream, the whole cast list,
Wart, THE END, PUSH START), and the menu with pads 6 (Down, SAVE & QUIT:
the save's SRAM included) and 7 (Select twice, row 0, the fade). THE END is
drawn by wait ~10500; ExitToShell is past the last checkpoint because it
never returns.

### Play-testing fixes

**The split's one-shot IRQ (2026-10-03).** A tester saw 6-2's boss room
keep the outside area's night sky and stars in its top background rows.

The cause:
1. The outside area has a raster split (`Global_VCountTimerLo = $4F`).
2. Leaving it, `CODE_118B31` sets the V-count to `$FF`. That asks for one
   more IRQ, `CODE_1195F2`, which turns the split off: V-count 0,
   NMITIMEN `$81`.
3. On the console that IRQ fires at scanline 255 of the frame the
   teleport's last wait ends on, about 30 lines after the NMI, while the
   loader is already running. So the next area's Layer 2 streams with the
   split off.
4. The port runs a frame's main code apart from its scanline IRQs, so the
   IRQ came only after the load. `CODE_13F277` saw a split and took
   `CODE_13F3E0`'s ten-metatile columns (tile rows 10-29), leaving rows
   0-9 to the previous area.

`Game::FinishSplitOneShot` finishes a pending one-shot at the start of
each area load, as the console's IRQ would have. It is always on, with no
toggle: the console never shows the glitch.

Proof: the cpu65816 oracle reproduced the leftover rows only because it
models no IRQs either. `RandomizerCheck --only smb2wager` checks the room
renders the same from the cave and through the outside area (A/B: 10,706
pixels differ without the fix). Two BG2 words still hold the outside's
stars, both behind the room's foreground, because the room's own Layer 2
never writes them from either side.

**Watch for:** an area's top background going missing or stale after an
area with a split. Look at `FinishSplitOneShot` first. The same timing gap
(a scanline IRQ the console delivers mid-main-code) could show elsewhere.

---

## 10. Working alongside the other sessions

A separate session is actively porting SMBLL and currently has uncommitted
changes in `Source/Games/SMBLL/{Game.cpp,Game.h,LevelGraphics.cpp}`,
`Source/Games/SMAS/Boot.h`, `Tools/Smb1PlayerProbe/main.cpp` and
`Tools/Smb1PlayerProbe/smbll_m1_compare.py`.

Everything in this plan lives in new files except these touchpoints:

| File | Why | How to keep it clean |
| --- | --- | --- |
| `Tools/Smb1PlayerProbe/main.cpp` | `--smb2u` modes | **Currently open in the other session.** Not needed before M1; wait for it to land. |
| `Source/Games/SMAS/Boot.h` / `.cpp` | `smb2uMusicBank`, the GameMode07 arm | **`Boot.h` is currently open in the other session.** `Boot.cpp:2641` is one `case` and is not currently modified there, but coordinate before touching the header. |
| `Source/Core/PPU.cpp/.h` | offset-per-tile (P0.4) | Self-contained inside `DecodeBGPixel`/`BppForBG`. Commit it alone. |
| `Source/Assets/AssetManifest.cpp` | SMB2U blobs | Append a new SMB2U section at the end; never reorder existing entries. |
| `Source/Games/SMAS/Cartridge.h/.cpp` | `case 6` dispatch | Small and additive; four sites. |
| `CMakeLists.txt`, `Source/Platform/main.cpp` | new sources, debug panel | Additive; expect to re-merge if the other session adds files at the same time. |

Do the P0.3 / P0.4 shared-file edits as their own small commits, early,
before the SMB2U tree grows -- not bundled into a large feature commit.

---

## 11. Open questions

1. ~~Character select in a SMAS cart.~~ **Answered 2026-09-23**: the SMAS
   build does run SMB2U's own title and character select
   (`ProcessTitleScreen` is unconditional at line 212, `ProcessFileSelect` is
   not). Confirm on the cartridge when M1 is testable, but plan for it.
2. **Level-data region bounds.** The `incbin`s are contiguous from
   `DATA_11D251`, but the exact end, and whether sprite data is interleaved,
   needs reading off the bank `$11` macro before writing manifest entries.
   Cross-check against the 291 `SMB2U/Levels/*.bin` files' total size.
3. **Fiber stack size.** Start at 1 MB and measure (4.4).
4. ~~`EndingPart3.TurnOnFBlank`'s "always branch" comment.~~ **Settled
   2026-09-23 from the ROM's bytes**: it falls through; brightness `$0F`.
5. **PAL / Japanese ifdefs.** USA-only for now, same as SMB1 and SMBLL, but
   SMB2U has noticeably more of them (timers, text). If region support is
   ever wanted, decide before the translation calcifies.
6. **Does the whole-level Map16 buffer overlap anything libSoup cares
   about?** `$7E2000`-`$7E9000` plus `$7F2000` and `$7FC000` is a lot of
   WRAM, and `$7FFF00` (`CurrentGameX2`) and `$7FFB00` (the save buffer) live
   in the same bank. Check for collisions before M2, not after.
