# SMB1 rendering defects — diagnosis and fix plan

Three reported defects, from playing the release build:

1. **Sprite graphics corrupted or wrong** — the score popups (100/200/1000/
   5000/1UP), the coin-collect sparkle, and Mario on the flagpole.
2. **Power-ups invisible** — mushroom, fire flower, star.
3. **Layer 2's green hills break apart** — disjointed, split, discontinuous.

This is a separate plan from `HARDWARE_FIDELITY_PLAN.md` because the
evidence so far points at game code and at a compare that has never been
aimed at the thing it would catch -- not at the compositor. The one
exception is §R0.4a, the BG2 raster split, which straddles both.

**Read §R0.4 before trusting any earlier summary of the hills defect: the
first revision of this plan diagnosed it wrongly and the correction
matters.**

---

## Status (2026-09-20)

| # | Defect | State |
| --- | --- | --- |
| 1 | Sprite graphics corrupted (§R2) | **Fixed** -- one libSoup bug, see below |
| 2 | Power-ups invisible (§R3) | **Fixed** -- drawn 64 OAM entries low |
| 3 | Layer 2's hills split apart (§R1) | **Fixed** -- a carry-flag bug in the column trigger |
| 4 | Water levels have no background gradient (§R5) | **Fixed** -- HDMA armed on the wrong window |
| 5 | Power-up ghosts after leaving the camera (§R6) | **Fixed** -- missing `JMP CODE_03F2AF` |
| 6 | Power-ups fall into a hole and reappear at the top (§R7) | **Fixed** -- the offscreen hide used the wrong OAM base |
| 7 | No peace sign in the castle doorway (§R7) | **Fixed** -- `$03CE`'s value was read and thrown away |
| 8 | Player drawn over the pipe he rises out of (§R7) | **Fixed** -- entrance $08's property read past DATA_039FB1 |
| 9 | A bonus-room pipe warps to a world visited earlier (§R7) | **Fixed** -- the subgame module was never reconstructed |
| 10 | Bullet Bill launchers fire twice too often (§R7.5) | **Fixed** -- the level-load RAM wipe under-cleared pages 0-6 |
| 11 | Hammer Bros throw far too early (§R7) | **Fixed** -- the wrong one of two delay tables |
| 12 | Enemies sometimes fall through the floor (§R7.7) | **Fixed** -- a JSR taken for a JMP, so the shell never snapped to the ground |
| 13 | Bullet Bill launchers inside pipes (§R7.8) | **Fixed** -- same wipe; the ring buffer is in page 2 |
| 14 | Player's palette stuck black after a castle | **Fixed** -- same wipe; `$0254` is in page 2, so the deliberate deviation is gone |
| 15 | Something invisible near a Hammer Bro kills the player (§R7.9) | **Fixed** -- an inverted sign test in the hitbox screen clamp |
| 16 | Bowser's fire flies off the top-left instead of levelling out (§R7.10) | **Fixed** -- the drift direction was chosen away from the target |
| 17 | Bowser's fire is missing its front tile until it reaches the left edge (§R7.11) | **Fixed** -- X's ninth bit taken from the level-space page |
| 18 | A cannon's muzzle smoke appears at the far left of the screen (§R7.12) | **Fixed** -- same substitution; the rest of the ninth-bit sites audited |
| 19 | The muzzle smoke is on the wrong side when a cannon fires left (§R7.13) | **Fixed** -- an 8-bit read of a 16-bit `LDA`; I called it retail first, wrongly |

Six bugs were fixed on 2026-09-20, each with the six `--set` state traces
byte-identical afterwards and the cartridge pixel compare steady at
216/224 scanlines:

1. Layer 3's cloud columns were written into **BG1's** tilemap --
   `CODE_048C77` has no `RTS` and falls through into `CODE_048C85`
   (`LevelText.cpp`). Game code.
2. The flagpole stall: `PlayerPhysics03_ClimbingVine`'s side-step index
   read the facing direction, but the ROM's `LSR` shifts **A**, the held
   direction (`Player.cpp`). Game code.
3. The goal object's dispatch was shifted by one and `CODE_03D883` was
   missing, so `$0746` never reached 5 and the level never ended
   (`SpritesScenery.cpp`). Game code.
4. **libSoup:** `PPU::DecodeSprite` folded OAM byte 3's name bit into the
   tile number *and* selected the name table with it, applying the
   second table's $1000-word offset twice. This was the single root
   cause of the garbled pause menu, the score popups, the coin sparkle,
   the bumped block and flagpole Mario. §R0.2's "OBJ tile data is not
   the problem" was correct and pointed at the right place -- the tiles
   were right, the *fetch* was wrong.
5. The IRQ vector was stolen back on every `ReturnToShell()`: `Boot`'s
   constructor points `Soup::IRQ` at itself, so the dispatcher's
   `SetHandler` had to move out of `Cartridge`'s constructor and into
   the end of `ConstructShell()`. This is why BG1/BG3 stopped scrolling
   after watching an attract demo. Game code.
6. The power-up was drawn at `kOAMBuffer + oam` where the index from
   `SpriteOAMIndexTable+$0A` is relative to OAM entry `$40`
   (`kSpriteOAMBase`, per `CODE_03FF96`), so it landed 64 entries low,
   underneath the player (`SpritesScenery.cpp`). Game code.

**Nothing here is open.** §R7.8 is waiting on a cartridge check rather
than on a fix. Every section is kept as written for the record -- they
describe how their defects were found, not work that remains.

Two user-reported leads on the hills are still unverified: the split is
reported to worsen after a fire flower or a starman appears, and to
worsen when backtracking. `$0B76` (the multi-frame graphics upload) is
**not** involved -- only the pause menu and the ending set it. What a
fire flower and a star do share is forcing `updateEntirePaletteFlag_`,
which makes the VBlank re-upload all 512 palette bytes every frame; that
would *reveal* pre-existing palette-mirror corruption rather than cause
it. `ApplyStarPowerPalette` itself is clean (it writes mirror
`$01E0-$01FF` only, CGRAM 240-255, sprite palette 7).

---

## R0 — What is already established

Evidence, gathered 2026-09-19. These are measurements, not hypotheses.

**R0.1 The graphics compares have almost no coverage.** All four
(`--gfx vram|cgram|oam|screen`) have only ever been run at **one frame of
one level** — 1-1, `--set power`, frame 200 (and later frame 77). Worse,
`power` is the only script they have used, and a sprite-slot sweep of its
entire 720 frames finds **exactly one sprite in it: a Goomba**. No
power-up, no score popup, no coin sparkle, no flagpole, no castle. So
*not one of the three reported defects has ever been inside a compare's
coverage.* This is the single most important fact in this plan: the
machinery to find these bugs exists and simply has not been aimed at them.

**R0.2 OBJ tile data is not the problem.** OBJ character data lives at
VRAM word `$7000`+ (tile *n* at `$7000 + n*$10`, confirmed against the
Mesen Sprite Viewer's own tile addresses: index `$26` → `$7260`, `$22` →
`$7220`, `$0E` → `$70E0`). In the port that whole region is populated
(`$7000-$73FF` 705/1024 words non-zero, `$7400-$77FF` 645/1024,
`$7800-$7FFF` 1445/2048), and the 1-1 frame-200 VRAM compare reported
**no differing block anywhere in `$7xxx`** — the port's sprite tiles
matched the cartridge byte-for-byte. Decoding tile `$00` (the bumped
block) by hand gives a clean, correct 16x16 block.

So for the sprites in §1 the fault is **not the tile bytes**. It is one of:
- the OAM entry the game writes (tile index, palette, size, priority, or
  the high-table X bit), or
- a per-sprite graphics upload that swaps tiles into a shared slot on
  demand and is not running, or is running with the wrong source or size.

**R0.3 Two VRAM ranges are never written by the port**, while the
cartridge fills them: words **`$3800-$4FFF`** (6144 words) and
**`$5400-$57FF`** (1024). With BG1/BG2's character base at word `$1000`
and 4bpp tiles, `$3800-$4FFF` is BG tiles `$280-$3FF`; with BG3's base at
`$5000` and 2bpp, `$5400-$57FF` is BG3 tiles `128-255`.

**This is almost certainly NOT the cause of any of the three defects**,
and the plan deliberately does not start there. In 1-1 the highest tile
any visible tilemap cell references is BG1 `$300` → word `$4000`, and the
only cells that reference it sit in tilemap **row 30**, which is off the
bottom of the 28-row display — it is the one junk word at the end of every
column stripe (the stripe is 31 words: 4 blank status rows + 26 level
rows + 1 trailing byte pair, faithful to `CODE_03923A`'s `$3D80`). BG2
tops out at tile `$15C` and BG3 at `$05C`. So nothing visible in 1-1 reads
from either empty range. Keep it on the list for other levels; do not
chase it for these bugs.

**R0.4 Layer 2's tilemap, cell map and Map16 expansion are all CLEAN.**
An earlier revision of this plan claimed BG2's tilemap was half-written
(cols 48-63 all `$0000`) and called the hills "already localised". **That
was wrong, twice, for the same reason: a BG2 column is only written once
the camera has scrolled near it, so sampling a single frame shows large
unwritten spans that are entirely normal.** What the measurements actually
show, across 37 sampled frames at several `--start-screen` positions:

- the **cell map** (`$7ED000`) holds clean, coherent hills -- a proper
  triangle per screen, `12 13` left slope, `16` interior, `18 1A 1C` right
  slope, `03 04 05` peak. The interpreter (`CODE_058000`) is fine.
- the **Map16 expansion** (`$7E2000`, `GenerateLayer2Map16`) is a clean
  triangular expansion of it, screen after screen.
- **every visible BG2 tilemap column matches a real Map16 column**, and
  adjacent columns come from *consecutive* Map16 columns (the apparent
  jumps are blank columns that match several screens).
- **no visible column ever still holds the level loader's clear value**
  (`$0024`, palette 0 -- distinguishable from BG2's real blank `$1024`,
  palette 4). The only run where it did was one where the player had died
  and the level was reloading.

So the hills defect is **not** in the cell map, the Map16 expansion, the
column emitter, or the tilemap. It could not be reproduced from a static
frame dump at all.

**R0.4a 1-1 is NOT in Layer 3 cloud mode, so BG2 is not split.** Measured:
`$0ED1 = 00` for the whole level. A second wrong hypothesis went here --
that BG2 carried clouds above the raster split and hills below it -- and
it is retracted. In non-cloud mode the VBlank puts the **Layer 2**
position in `$210F` (BG2HOFS) for the whole frame, and the IRQ at scanline
`$1F` rewrites `$2111` (BG3HOFS) so BG3 carries the status bar above line
31 and the clouds below. Both the split line (`$1F`, or `$AF` in cloud
mode, with `$0EDE = 2`) and the routine's shape are faithful to
`CODE_0495C0` / `SMB1_IRQRoutine`.

One real but small difference found there: the ROM spins on
`BIT $4212 / BVC` (wait for H-blank) before writing the scroll register;
`Game::HandleIRQ` writes immediately. Since `Soup::IRQ` runs once per
scanline the port is already at a line boundary, so this is worth about
one scanline at the split -- worth fixing for fidelity, not the cause of
anything reported.

A third wrong hypothesis, also retracted: that the Layer 2 column producer
never runs in 1-1 because `CODE_03A2B5` gates it on `$0ED1 == 0`. The gate
is in the ROM too **and** `$0ED1` is 0 here, so the producer does run, and
`$0EFC` was observed toggling as the trigger fires.

**R0.4b What the defect actually looks like (from the user's paired
screenshots, port vs. Mesen at the same spot in 1-1).** The cartridge
draws one clean triangular hill with its peak at real x≈97. The port draws
what looks like the same hill split down the middle: **a vertical band of
sky roughly 2 tile columns wide (real x≈88-104, i.e. at the peak) running
from the peak all the way down to the ground**, with the slopes on either
side pushed outward, so it reads as two overlapping peaks. Not a missing
hill, not a wrong tile -- a narrow vertical seam *through* it.

**And it does not reproduce after a level reload.** Rendering BG2 alone
(`--hide-bg 1,3,obj`) at `--start-screen 12`, which loads 1-1 right at the
flagpole where the screenshot was taken, gives a clean triangular hill
with no seam. Combined with the user's report that it is motion-only and
worsens with depth, that confirms **the defect accumulates over a
continuous scroll** -- so every mode this tool has is blind to it, because
`--start-screen` reloads and an input script cannot scroll far enough.

**R0.5 The tooling is now in place.** Added while fixing the Layer 3
cloud bug and the flagpole stall:
- `--hide-bg 1|2|3|4|obj` — re-composite the finished frame with layers
  masked, to attribute a defect to a layer.
- `--raw-dump PREFIX` — raw `.vram`/`.cgram`/`.oam`/`.wram` plus `.regs`
  (BGMODE, TM/TS, per-BG tilemap base, char base, scroll), so a bad pixel
  decodes offline to a tilemap word and then to a tile number.
- `--start-screen N` — load a level at screen N via the checkpoint
  mechanism (`$075B`). **This is what makes the back half of every level
  reachable**, flagpoles and castles included; teleporting cannot, because
  the level is a sequential object stream with no seek.
- `--window FIRST:LAST` — override a script's print window.
- The three-phase alignment recipe in `Tools/Smb1PlayerProbe/README.md`
  (trace-frame off-by-one, `(FC & $38) >> 3`, and `$0E74`/`$0E75`/`$0E76`).

---

## The method

Four steps, which found both of today's bugs:

1. **Reproduce headlessly** — a script (plus `--start-screen`) that puts
   the defect on screen at a known frame.
2. **Attribute** — `--gfx screen --hide-bg` to establish which layer, or
   `--gfx oam` filtered to `Y != $F0` for sprites.
3. **Decode** — `--raw-dump`, then read the bad pixel back to a tilemap
   word / tile number / OAM entry, and that back to the ROM routine that
   should have written it.
4. **Fix and prove** — read the routine against the disassembly, fix, then
   A/B all seven state traces (`m2f stomp power damage shell bowser` plus
   `--entry`) to show the change is drawing-only.

---

## R1 — Layer 2's hills (FIXED 2026-09-20)

**The cause was not in Layer 2 at all.** `TriggerColumnPipeline`
(`CODE_03AE2C`) ran the ROM's `SBC #$20` with the carry clear. It is
always set: the `CMP #$20` two instructions earlier sets carry whenever
A >= $20 unsigned, and the only way to reach the SBC is for the `BMI` not
to have been taken, which means A is in `$20..$9F`. The port therefore
drained `$073D` by **33** pixels per column build instead of 32.

One pixel, cumulative. `CODE_03A295` samples the Layer 2 position only at
the *end* of each 8-step build, and `CODE_049B35` rounds that sample down
with `(lo + $20) & $F0`, which absorbs at most 15 pixels of lateness.
Once the drift passes 16 Layer-2 pixels the emitter starts two tile
columns further along than it should, and the two it skipped keep the
loader's `$1024` fill forever. That is one blank band per ~1024 pixels of
travel, which explains every property of the report: deeper into a level,
worse with backtracking, present in 2-2 as well, absent from short
scripted runs.

The user's frame capture settled it. Two columns is the signature -- the
emitter writes four per call, so this was never a *missed* trigger, only
a late one:

```
BG2 tilemap col 8  rows 0-23 = $1024   Map16 abs col 200 row 6 = $1502
BG2 tilemap col 9  rows 0-23 = $1024   Map16 abs col 201 row 6 = $1503
```

**`--l2check` had been lying, and this was the fifth false negative on
this one defect.** It keyed each visible column by its CONTENT and looked
that up in a table of every Map16 column. Layer 2 is full of duplicated
columns (plain sky, plain hillside), so a column emitted in the *wrong
place* matched a legitimate entry and passed. Worse, duplicated content
was marked ambiguous (`-1`), which skipped that column's own test *and*
reset `previous`, disabling the sequence test for its neighbour. It is
now a **positional** check -- BG2 column *n* against Map16 column *n*, no
lookup, nothing to be ambiguous about -- with `SOUP_L2_SELFTEST=1` to
corrupt a column on purpose and prove the check can still report. The
first version of that self-test silently passed because it happened to
write the value that was already correct there: *a positive control has
to write something the check cannot mistake for valid.*

`SOUP_L2_EMIT=1` (`Layer2.cpp`) is the better instrument and the one that
should be reached for first next time. It watches the producer rather
than its output: consecutive `EmitLayer2Columns` calls must tile exactly,
so a gap is caught the instant it is created, with no dependence on
gameplay coverage. That coverage turned out to be the real problem --
the scripted runs scroll almost nowhere (22 emits over 3000 frames,
nearly all of them the level-load prefill), so no amount of fixing the
VRAM-side check would have found this.

**Retracted, for the record**, everything below this line in this section
described the defect as a compositing problem on the strength of the
tilemap being "definitively cleared by measurement". The tilemap was
never cleared; the measurement was broken. The original text is kept
because the reasoning it contains about BG2 being sub-screen only is
still true and still useful.

---

## R1 (original text) — Layer 2's hills

**Everything on the data side is now ruled out by measurement, not
argument.** `Smb1PlayerProbe --l2check` (added 2026-09-20) verifies BG2's
**visible** columns against the Layer 2 Map16 table on *every frame* and
reports only failures, in three distinguishable kinds: `CLEAR` (a visible
column still holds the loader's `$0024` fill, so the producer never wrote
it), `ALIEN` (a column matching no Map16 column), and `JUMP` (adjacent
visible columns from non-consecutive Map16 columns -- the shape of a
seam). Across `--set power`, `--set m2f` and `--set stomp`, every frame:
**zero failures** -- and, more importantly, **zero at every
`--start-screen` from 0 to 12**, i.e. the whole length of 1-1 including
the end where the user reports the defect is worst.

**The check is gated to live gameplay** (`GameMode()==1 &&
CurrentState()==3` and a player state of `$08`/`$05`/`$04`/`$01`). Without
that gate it reported ~350 failures per run at start-screens 4 and 6,
which looked like a reproduction and was not: they were level *reloads*
(the whole visible window `CLEAR`, then `hofs` snapping to `$0000`),
because the `power` script is authored for start-screen 0 and kills the
player elsewhere. Fourth false positive on this defect; the gate exists so
it cannot happen a fifth time.

Together with §R0.4 that clears the cell map, the Map16 expansion,
`EmitLayer2Columns`, the tilemap and the scroll. What is left is the
**compositor**.

**The clue that reframes it: BG2 is on the SUB screen only.** In an SMB1
level `TM = $11` (BG1 + OBJ) and `TS = $06` (BG2 + BG3), so the hills
never reach the screen as a main-screen layer -- they arrive *through
colour math*. A vertical seam through the hills is therefore as likely to
be a colour-math or window artifact as anything about BG2 itself, and that
is a subsystem the manuals review already touched (CGWSEL's main/sub
enables and clip-to-black bits, CGADSUB's add/sub/half and per-layer
enables, and the rule that the sub-screen's backdrop is never halved).

Next steps, in order:
1. **Render BG2's contribution in isolation and compare against the
   cartridge.** `--hide-bg` masks layers, but because BG2 is sub-screen
   only, masking BG1/BG3/OBJ does not leave "just the hills" -- it changes
   what colour math has to work with. Establish what the isolation
   actually shows before drawing conclusions from it.
2. **Check the colour-math registers per scanline.** `--raw-dump`'s
   `.regs` reports CGWSEL/CGADSUB only as of the snapshot; the seam may
   coincide with a window range or a mid-frame change.
3. **Then get a cartridge `--gfx screen` at a frame where the seam is
   visible.** With the tilemap proven clean every frame, any pixel
   difference in the hill band is compositing, and that is a libSoup
   question rather than a game-code one -- the first of these defects that
   would be.

**Method note, earned expensively:** three hypotheses were retracted here
(a half-written tilemap, a BG2 raster split, and the `$0ED1` producer
gate), and two of the three came from reading "this region is empty" or
"these frames match" as a positive finding without first checking the test
could detect a failure. Before believing a null result: compute what the
correct answer would look like, and confirm the measurement can tell the
two apart. `--l2check` exists so this particular question never has to be
re-litigated by eye.

## R2 — Score popups, coin sparkle, flagpole Mario (FIXED)

Fixed 2026-09-20 by the libSoup OBJ name-table bug in the Status table
above; all five symptoms had that one cause. The plan below is what
pointed at it and is kept for the method.

Per §R0.2 the tile bytes are right, so this is OAM or an on-demand upload.

1. **Build the scripts first.** Each defect needs a frame where the sprite
   is alive:
   - score popup + coin sparkle: `--set stomp` already stomps a Goomba;
     confirm the popup slot is populated and extend the window.
   - flagpole Mario and the flag: `--start-screen 12` reaches 1-1's
     flagpole in ~90 frames (proven today).
   - 1UP: stage with `--poke`.
2. `--gfx oam --at <frame>` against the same frame in Mesen. **Filter by
   `Y != $F0`** — the port leaves stale `$F0` in a hidden sprite's
   tile/attr bytes where the cartridge leaves `$00`, so an unfiltered OAM
   diff shows ~96 meaningless slots.
3. If OAM matches, the fault is an upload: check the per-sprite graphics
   routines and their sizes, and re-run `--gfx vram` **at that frame**
   (not frame 200) to see whether `$7xxx` still matches once these sprites
   are live.
4. The Mesen Sprite Viewer captures supplied with the report are the
   reference for tile index, palette index, size and priority
   (e.g. sparkle: index `$26`/`$27`/`$36`/`$38`, palette 4 `$C0`, 8x8,
   priority 2; flagpole Mario: tile `$22`, palette 5 `$D0`, 16x16).
   Compare the port's OAM fields against those directly.

## R3 — Invisible power-ups (FIXED)

Fixed 2026-09-20: the draw wrote to `kOAMBuffer + oam`, but that index is
relative to OAM entry `$40`, so the power-up was drawn 64 entries low --
present, on-screen, and hidden under the player. Step 2's three-way split
below is exactly the question that separated it.

Never exercised at all (§R0.1), so this starts one step further back.

1. Write a script that bumps a `?`-block holding a power-up and watch
   sprite ID `$2E` (`kSpriteID_Powerup`) appear in a slot. 1-1's first
   power-up block is reachable early; `Blocks.cpp`'s `DATA_03BF64` reward
   dispatch is what spawns it.
2. Once it spawns, the question splits cleanly:
   - **Does the sprite exist in a slot with a sane X/Y?** If not, it is
     `Blocks.cpp`'s reward dispatch, not drawing.
   - **Does OAM get an entry for it?** If not, it is the draw engine
     (`SpriteGraphics.cpp`'s `CODE_03EF3C`-`CODE_03F2F6`) or the
     per-sprite tile/attribute tables.
   - **Is the OAM entry hidden (`Y = $F0`) or off-screen?** That points at
     `ComputeScreenPosition`/`ComputeOffscreenFlags` for that sprite.
3. Only if all three are right does this become a tile-data question.

## R5 — The water levels' missing gradient (FIXED)

Reported 2026-09-20: in a swimming level the background is flat black
from the bottom of the status bar down, where the cartridge ramps black
at the bottom through dark blue to a lighter blue just under Layer 3's
animated water surface.

`InitializeGradientHDMA`'s underwater branch armed HDMA channel 4 on
B-address `$26` -- `$2126`/`$2127`, window **1**'s edges -- where the ROM
writes `!REGISTER_Window2LeftPositionDesignation`, `$2128`. One byte in
`LevelGraphics.cpp`.

It blanked the entire background rather than merely displacing a curve
because the same branch enables the colour window on **window 2 only**
(`$2125 = $80`) and sets `CGWSEL = $10`, *prevent colour math outside the
colour window*. Animating window 1 leaves window 2's edges at their
power-on `0/0`, so the colour window is empty, colour math is prevented
on every pixel, and the COLDATA gradient on channels 5-7 -- which was
always correct -- never reaches the picture. `CGADSUB = $33` also puts
the tint on BG1/BG2/OBJ, so the terrain was brown instead of blue too.

A/B, `Smb1PlayerProbe --world 2 --level 2 --gfx screen --at 60 --ppm`,
sampling x=8 down the frame:

| y | before | after |
| --- | --- | --- |
| 0-32 | `#84ADE7` | `#84ADE7` (status bar, unaffected) |
| 40 | `#000000` | `#4273CE` |
| 96 | `#000000` | `#002984` |
| 168 | `#000000` | `#001873` |

The break at y=40 is exactly where the report said the black "cuts off
right where layer 3 starts".

**The invariant to carry forward:** an HDMA channel's B-address must
agree with *which window number* the `$2123`-`$2125` enable bits turn on.
A sweep of every other HDMA setup in the port found one other window
channel -- `CODE_05E21F`, the cutscene/pause iris -- and it is consistent
(`$2126` with `$2125 |= $03`, OBJ window 1) and matches the ROM.

This is **not** the same fault as §R1: the hills are a sub-screen layer
under `CGADSUB $20` with no window enabled at all. It does show that a
colour-math region error can erase a whole area silently, which is worth
holding onto while §R1 is open.

Related, and now closed by the same afternoon's reading: the SMAS shell's
title-screen gradient was suspected of needing an HDMA table `Boot.cpp`
never arms. It does not -- the shell writes
`!RAM_SMAS_Global_HDMAEnable` in three places, one VBlank flush and two
`STZ`s, and never loads an HDMA channel. The shell runs with HDMA off.

## R6 — Power-up ghosts after leaving the camera (FIXED)

Reported 2026-09-20: a mushroom left alone until it walks off the screen
reappears briefly at the opposite edge while the camera scrolls, then
vanishes.

`CODE_03ED03` ends with `JMP CODE_03F2AF` on **both** of its exits -- the
`BEQ CODE_03ED82` a mushroom takes, and the fall-through after the
flower/star palette cycling. The port's `DrawPowerupSprite` simply
returned. `CODE_03F2AF` is the shared tail every other sprite's drawing
runs: it writes the per-tile size / X-bit-8 bytes (`CODE_03FEAC` ->
`CODE_03FEE5`/`CODE_03FF3B`) and applies `$03D1`'s offscreen mask.

So the power-up's four entries in the OAM tile-size buffer were **never
written at all**. A sprite whose distance from the camera goes negative
has its 8-bit OAM X wrap, and it is bit 8 of X -- carried in that buffer
-- that pushes it off screen instead. Without it the mushroom is drawn
at the opposite edge: a ghost.

Verified by staging the mushroom 18 px behind the camera's left edge with
`--poke`. The OAM X wraps to `$EE..$F3` either way; the size bytes go
`00 00 00 00` -> `01 01 01 01`.

A second, smaller bug in the same routine: the flashing-palette store was
written as `type == 1 ? 4 : 2` entries. `CODE_03ED56` writes all four
unconditionally -- only the *extra*, redundant pair of stores after it is
conditional -- so the star's bottom half was left on the base palette.

## R4 — The two empty VRAM ranges (background, not blocking)

`$3800-$4FFF` and `$5400-$57FF` (§R0.3). Nothing in the port *or* in the
disassembly's literal VRAM-address writes targets either, so the cartridge
must reach them from a computed address or from a DMA whose size runs past
its start. Harmless in 1-1; sweep other levels with `--gfx vram` and
`--start-screen` before spending time here. BG3 tiles 128-255 being empty
is the more suspicious of the two, since the status bar and Layer 3 both
live in BG3's character set.

---

## Sequencing

1. **R1 (hills).** Already localised; likely one wrong expression.
2. **R2's scripts.** Building them unlocks R2 *and* gives the pixel
   compare real coverage for the first time. Do this before reading any
   more sprite code.
3. **R2 (sprite graphics)**, then **R3 (power-ups)** — R3 reuses R2's
   harness.
4. **R4** last, and only if a level sweep shows a visible tile
   referencing an empty range.

## What this plan deliberately does not do

- **It does not rework the renderer.** Every defect here is either a
  tilemap that was not written (R1), an OAM field or upload (R2/R3), or
  absent tile data (R4) — all game-code or upload questions. A renderer
  that drew from a scene description instead of VRAM would not prevent any
  of them, and would remove the byte-exact cartridge compare that found
  both of today's bugs. See "Cross-game enhancements" in `ARCHITECTURE.md`
  for where relaxing hardware limits *does* belong: the enhancement path,
  as flags over this same compositor.
- **It does not touch libSoup**, unless a compare proves otherwise. The
  evidence so far runs the other way: CGRAM byte-identical, OBJ tile data
  byte-identical, and 216/224 scanlines of 1-1 byte-identical to the
  cartridge.

  **This one did not hold**, and the correction is worth keeping: §R2's
  defect *was* a libSoup bug (the OBJ second-name-table fetch). The
  byte-identical evidence was all about what was *in* VRAM and CGRAM;
  none of it constrained how the PPU *read* VRAM, which is where the
  fault was. "The data matches" is not "the renderer is right" -- and
  §R1's remaining suspect is now the compositor for the same reason.

---

## R7 — The 2026-09-20 second pass (six fixed, one open, one deferred)

Everything here came out of the user playing the Release build, and each
fix left all six `--set` state traces byte-identical.

### R7.1 A power-up that falls into a hole reappears at the top

Two separate defects on the same sprite.

`CODE_03F313` rebuilds the OAM index it parks a tile row at *from the
slot's own entry in `SpriteOAMIndexTable`* — it does not reuse the Y its
caller handed it. For every other sprite that is the same number, but
`CODE_03ED03` starts the power-up's tiles eight bytes in (`ADC #$08`),
so hiding relative to the Y passed in moved all three rows down by one
and the bottom row's hide landed on OAM the power-up does not own. The
size bits *do* use the Y that was passed, which is why the horizontal
ghost (§R6) went away and the vertical one did not.
`FinishSpriteOAM` now derives the hide base the way `CODE_03F313` does.

Second, `CODE_03F2FF`'s `$02 == $F9 -> $F0` guard writes the corrected
value **back to `$02`**, and the next row is built from that, so the
second row of a power-up caught on that scanline lands at `$F8`.
`DrawPowerupSprite` recomputed row 2 as `y + 8` from the original, which
put the bottom half of the mushroom on scanline 1. The generic sprite
engine already threaded this correctly; only the power-up's own copy did
not.

### R7.2 No peace sign before the palette fades in the castle doorway

`CODE_03F7C1` is `LDA $03CE / BNE CODE_03F7D9`, and `CODE_03F7D9` is the
`STA Player_CurrentPose` that the pipe arm below it falls into — so **A
still holds `$03CE`'s value there** and the byte *is* the pose. The port
read `$03CE`, branched on it and discarded it, which threw away every
forced pose in the game: the peace sign `CODE_05CBE5` drives from `$F8`
to `$F0` (`$E8`/`$E0` when big) over its 52-frame doorway pause, and the
poses Toad's per-world scenes set from bank $04. `$03CE` had also been
named "the forced on-screen player Y" in `CutsceneToad.cpp`; it is a
pose, and the values written there ($B8, $C8, $D0, $E0) are tile bases.

### R7.3 The player is drawn over the pipe he rises out of

`DATA_039FB1` (the entrance's OAM property) is eight bytes, but entrance
index `$08` is reachable — `DATA_039FA4+2`, which screen-exit kind 2
selects — so the ROM reads one byte past it into `DATA_039FB9` and gets
`$0E`: priority bits 0, the player composited *behind* BG1. Wrapping the
index back to 0 gave `$2E` and put him in front. Same family as the
`kEntryXPosByExit` overlap fixed earlier the same day.

### R7.4 A bonus-room pipe warping to a world visited earlier

`Games::SMB1::Game`'s C++ members **are** SMB1's WRAM, and the shell's
`GameMode08` wipe (`$0200-$1FFF`) only reaches `Soup::Bus`, so it cannot
clear them. `Cartridge` held one long-lived module for the whole session,
so every launch after the first inherited the previous playthrough's RAM
— a stale warp-zone flag is exactly how a 1-1 pipe ends up loading 3-1.
The modules are now `std::optional` and reconstructed per launch, the
same treatment `Boot` already had and for the same reason. This also
covers the "wrong momentum entering the bonus room" half of the report,
and any other stale-state symptom across a debug jump or a game over.

### R7.5 The level-load RAM wipe under-cleared pages 0-6

This one went through a wrong answer first, and the wrong answer is worth
recording because it was self-consistent.

`UseLateStageSpriteBehaviorFlag` (`$06CC`) is `INC`'d once per
level-preview entry from 5-3 on (`CODE_039E95`) and never stored to
directly, and `SMB1_Level_State00_InitializeLevelPreview` calls the wipe
with `LDY #$4B`. Reading that as "the wipe stops at `$064B`" makes
`$06CC` a *counter*, which would mean the cartridge reads past the
two-byte tables it indexes. The four such tables were duly widened to
256-byte windows from their labels — and the cannons then fired hardly
at all, because `$06CC` had reached 5 and index 5 of the mask table is
`$6F`.

The user's report is what broke it open: index 2 of `DATA_03CE5D` (a
Hammer Bro's delay between hammers) is `$00`, which would make every
Hammer Bro from world 6 on throw a hammer every single frame. That does
not happen on the cartridge, so the counter cannot exceed 1, so the
wipe must reach `$06CC`.

It does. `CODE_039F3E`'s outer loop body is

```
CODE_039F4E:
	STX $07
CODE_039F50:
	CPX #$01 / BNE / CPY #$50 / BCS
	STA ($06),y
	DEY / CPY #$FF / BNE CODE_039F50
	DEX / BPL CODE_039F4E
```

and **Y is never reloaded per page**. The inner loop exits when Y wraps
to `$FF`, so every page after the first starts at `$FF` and is wiped in
full; `upTo` bounds **page 7 alone**. That is precisely why `#$4B` is
safe on a level load — the lives, world and level the load has to keep
live at `$075A-$0760`, in page 7 above the bound. The NES original's
`InitializeMemory` has the identical shape, with `cpy #$60` where SMAS
uses `#$50`.

The port applied `upTo` to every page, so `$xx4C-$xxFF` of pages 0-6
survived every level load. That one defect is the root cause of four
separate reports:

- `$06CC` stayed at 1 once any level from 5-3 on had been loaded, so
  earlier levels got the late-stage mask `$07` — the cannons firing at
  twice their rate (§R7.10's first symptom).
- `$026B-$0282`, the bullet-shooter ring buffer, kept the previous
  level's entries — launchers appearing inside pipes (§R7.8).
- `$0254` (`DisableAutoPaletteUpdate`), set by `CODE_05CC46` when the
  player walks into a castle and never cleared explicitly anywhere in
  the disassembly, stayed set for the rest of the run — the player's
  palette stuck pitch black after the first castle, and a star or fire
  flower leaving its flashing colour behind. The deliberate deviation
  that used to zero it is removed; the wipe *is* the ROM's clear.
- `$0250-$02FF`'s player and pipe bookkeeping — part of the "wrong
  momentum entering the bonus room" half of §R7.4.

**Method note.** "Nothing in the disassembly ever writes this address"
is not the same as "nothing ever clears it". Both wrong turns here came
from taking a `grep` for the label as proof, when the clear was a block
wipe that no label search can see. Check what a wipe loop actually
covers before concluding an address is never cleared — and in a wipe
whose bound is set up *outside* the outer loop, the bound applies to one
iteration only.

All four tables are back to two entries, indexed by the flag directly.

### R7.6 A Hammer Bro's first hammer used the wrong table

`SMB1_NorSpr005_HammerBro_InitializationRt` writes `DATA_03C6EB`
(`$80`/`$50`) to `$07A2,x`; the port wrote `DATA_03CE5D`'s throw delay
(`$30`/`$1C`) there instead, so every Hammer Bro started throwing two to
three times too early.

### R7.7 Enemies falling through the floor (FIXED)

A user capture of a thrown Spiny egg settled it: slot 1 was ID `$12`,
status `$05`, `$01E5` with `$00A1` = 3, while the Spiny beside it rested
on the floor at `$01B8` -- 45 pixels above. The player was at `$0420`,
the egg at `$045C`, so the player was to its **left**.

`CODE_03E814`'s Spiny branch forces `$47,x` to 1 every frame, then
`CODE_03E82C` compares that against which side the player is on
(`SMB1_CheckPlayerPositionRelativeToSprite_X` returns sprite X minus
player X, so a player to the left gives `BPL` and `Y = 1`). When the two
agree the ROM does `JSR CODE_03E894` -- and then **falls straight
through into `CODE_03E83C`'s `JSR CODE_03E8CA`**, the snap to the top of
the tile. It is a JSR, not a JMP, and nothing branches over the snap.

The port called `CODE_03E851` there instead ("nothing solid under me")
and returned. `CODE_03E851` re-derives the status from `DATA_03E726`,
which maps status 5 to 5, so the sprite kept both its status and its
fall speed and never landed; the next frame repeated it, and once past
`YPosLo $C1` `CODE_03E8D8` stops testing the level at all, so nothing
could recover it. That is why it looked intermittent: the path needs a
status-`$05` or status-`$01` sprite (a kicked shell, a thrown Spiny egg)
whose forced facing happens to match the player's side, and it needs
`FrameCounter & $07` to be non-zero on the landing frame.

Reproduced and fixed under the probe, staging the egg to the right of
the player in 1-1:

```
--sprites --poke 1C:12@150 --poke 29:05@150 --poke 79:00@150           --poke 21A:C8@150 --poke BC:01@150 --poke 238:88@150 --poke 10:01@150
```

Before, `$0238` runs `BA BD C0 C4 C7 ... F3` with the status stuck at
`$05`; after, it lands on `$B8` with the status cleared and the egg
turns around. Mirroring the poke to the *left* of the player takes the
other branch and lands cleanly either way, which is why the first
staging attempt showed nothing.

### R7.8 Bullet Bill launchers inside pipes (FIXED)

The six launcher slots (`$026B`/`$0271`/`$0277`) are a ring buffer the
cannon object writes as columns are built (`CODE_03ABB5`, `$026A` the
index), and nothing clears them explicitly — so a level with fewer than
six cannons kept the previous level's entries, and one whose screen
number landed near the camera could spawn a launcher out of nowhere.
This was first written up here as probably-retail on the strength of the
`$4B` misreading; §R7.5 has the correction. Page 2 is wiped in full on
every level load, so the ring buffer starts empty, and a capture in 8-3
that showed all six slots holding a mix of screen numbers from two
different levels was the port's bug, not the cartridge's.

### R7.9 An invisible hitbox near a Hammer Bro (FIXED)

A capture taken as the player died in 8-3 had two of the nine hammer
hitboxes reading `L $00 / R $DC` and `L $00 / R $C7` -- boxes nearly as
wide as the screen -- with `$06BE+1` set, so one of them had indeed hit
the player. The hammers themselves were drawn correctly (OAM `$25`,
`$27`, `$28`, `$29`, `$2B`, tile `$44`, sane Y), which is what made the
killer invisible.

`CODE_03EA6F` collapses a hitbox whose screen X has wrapped. Its
left-half arm is

```
	LDA #$00
	LDX HitboxRightBoundary,y
	BPL CODE_03EAB1            ; right edge POSITIVE -> skip this store
	STA HitboxRightBoundary,y  ; right edge NEGATIVE -> also $00
CODE_03EAB1:
	STA HitboxLeftBoundary,y
```

so the right edge is zeroed when it is **negative** -- both edges have
wrapped, and the whole box collapses onto the screen's left edge. The
port tested it the other way round, so a box with both edges past `$80`
kept its right edge: `L $00 / R $DC`, which overlaps the player wherever
he stands. The `$FF` arm above it was already correct.

Two details are worth recording because they look like bugs and are not.
`CODE_03E9BF` enters the clamp with X = hammer slot + `$0D` (the hitbox
index), while the hammer's own position lives at index `$11`, so the
"which half of the screen" comparison reads a *different* sprite's X --
`$0226+slot` against `$0085+slot`. Those are zero for hammer slots 0-4,
which is why the left-half arm is the one that runs. That is the
cartridge's own behaviour and the port reproduces it. And a hammer's
screen X of `$D4` is on the right of the screen, not the left; it is
only the 8-bit sign that makes the clamp treat it as wrapped.

Reproduced under the probe by staging a hammer at screen X `$D4` in 1-1:

```
--ram FD4,FD6,3A --poke 3A:81@150 --poke 49D:07@150 --poke 8A:00@150       --poke 22B:D4@150 --poke CD:01@150 --poke 249:B0@150 --poke 6AF:00@150
```

Before, hitbox 1 reads `L $00 / R $AA` -- 170 pixels of invisible death.
After, `L $00 / R $00`. The clamp is shared with the fireballs and the
bounce sprites, so this was not only a hammer problem.

### R7.10 Bowser's fire flying off the top-left corner (FIXED)

`CODE_05CCB1` picks one of four flight heights for each fireball
(`DATA_05CCAB` = `$90 $80 $70 $90`, indexed by `RandomByte1 & 3` and
stashed in `SubYPos`), then chooses which way it has to drift to get
there:

```
	LDA DATA_05CCAB,y      ; the target height
	LDY #$00
	CMP YPosLo,x           ; carry set when target >= the mouth
	BCC +                  ; target ABOVE the mouth -> keep Y = 0
	INY                    ; target at or below      -> Y = 1
+	LDA DATA_05CCAF,y      ; $FF = drift up, $01 = drift down
```

The `BCC` skips the `INY`, so index 0 (`$FF`, upwards) is the
target-is-above case. The port had the comparison the other way round,
so every fireball drifted *away* from its target. `CODE_03D70B` only
stops the drift on `YPosLo == target`, so it never arrives and never
stops -- and with Bowser's mouth sitting above three of the four target
heights, three fireballs in four climbed while the X movement carried
them left.

Bowser is out of the probe's reach, so this was confirmed by staging the
fireball itself (ID `$15`, `SubYPos` = 1 for target `$80`, starting at
`$78`) and driving `CODE_03D70B` with each drift value:

```
--sprites --ram 23D --poke 15:01@150 --poke 21:15@150 --poke 2E:00@150   --poke 7E:00@150 --poke 21F:C0@150 --poke C1:01@150 --poke 23D:78@150   --poke 422:01@150 --poke 442:<01 or FF>@150
```

With `$01` -- what the ROM picks here -- `$0238+5` climbs `$78` to `$80`
and stops. With `$FF` it runs `$77 $6D $63 $59 $45` and keeps going.

### R7.11 Bowser's fire missing its front tile (FIXED)

`CODE_05CD65` builds the fireball's two tile-size bytes, whose bit 0 is
X's ninth bit, from `$E5/$E6` -- the sprite's X **after** `SBC $42`, so
the high byte of its *screen* X. The port took the first one from
`NorSpr_XPosHi` instead, the level-space page, which is non-zero
everywhere on 8-4's bridge. libSoup sign-extends a 9-bit OBJ X
(`PPU.cpp:234`), so the leading tile was composited at `screenX - 256`
and sat off the left edge for the whole flight. It reappeared only once
the fireball had crossed the left edge and `$03AE` wrapped, because
`screenX - 256` then lands at about -1 -- which is where it belongs by
that point, so the tile looked like it "arrived late".

The trail tile (`CODE_05CDCE`) had the same substitution, reading
`$0F6B` where the ROM reads the same post-subtraction `$E6`.

Confirmed under the probe by staging a fireball at level X `$023B` with
the camera at `$01BB` (screen X `$80`), using `--oam 5`:

```
--run --frames 430 --oam 5 --poke 15:01@400 --poke 21:15@400   --poke 2E:00@400 --poke 7E:02@400 --poke 21F:3B@400 --poke C1:01@400   --poke 23D:80@400 --poke 422:01@400 --poke 442:01@400
```

Before, the two size bytes read `03 02` -- the leading tile carrying
bit 0 and the trailing one not. After, `02 02`, and both tiles sit at
their real screen X (`$7A` and `$82`).

### R7.12 The cannons' muzzle smoke at the far left (FIXED)

The user spotted this as the same shape as §R7.11 before I looked, and
it was. `CODE_03C25E` reads `$E6` -- the high byte of the 16-bit value
`CODE_03C23D` has just stored, so the puff's *screen* X after both
`SBC $42` and the +/-$0C drift -- while the port took bit 0 from
`$0EA7`'s stored page. Everywhere the level runs past `$0100` the puff
therefore carried X bit 8 and libSoup drew it at `screenX - 256`.

Confirmed by staging a launcher and a puff in 1-1 with the camera at
`$01BB`:

```
--run --frames 430 --oam 0 --poke 10:01@400 --poke 1C:33@400   --poke 29:01@400 --poke 79:02@400 --poke 21A:3B@400 --poke BC:01@400   --poke 238:A0@400 --poke E9D:01@400 --poke EAC:3B@400 --poke EA7:02@400   --poke EB1:A0@400 --poke EA2:00@400 --poke EB5:00@400
```

Size byte `$03` before, `$02` after, with the puff at its real screen X
of `$89`.

**The rest of the ninth bit, audited.** Every place the port writes a
tile-size byte was checked against its ROM site. The other computed ones
already take the high byte of a post-camera value: the Podoboo, the
Bullet Bill, the hammer (through `$0E93`, which is already
camera-relative), the girder platforms, Bowser's own six tiles and the
flagpole's flag and score. Two look wrong and are not -- the spinning
coin tests `$03B3 - 4 >= $F0` as an 8-bit screen X (`CODE_05DD11`), and
the firebar decides its size byte from its tile's **Y** against `$F0`
(`CODE_03D2A8`), which really is what the cartridge does. Everything
else writes a literal the ROM also writes.

### R7.13 The muzzle smoke's side -- an 8-bit read of a 16-bit LDA

**I got this wrong first and said so confidently; the record of the wrong
turn matters more than the fix.**

`CODE_03C202` picks which side of the muzzle the puff sits on with
`LDA $0EB5 / BMI`. Nothing in the ROM writes `$0EB5` -- verified against
`rom/` for every encoding -- so reading it as a byte gives zero forever
and the `BMI` never takes. I concluded the cartridge had an off-by-one,
wrote it up as retail, and asked the user to confirm it on hardware.

They did, and the readings killed the theory: `$7E0EB5` is `$00`
throughout and `$7E0EB6` is `$01` firing right, `$FE` firing left --
**and the original puts the smoke on the correct side both ways.** So
the cartridge is using `$0EB6`, and the only way `LDA $0EB5` reaches it
is if the load is sixteen bits wide.

It is. The ROM bytes at that point are

```
c2 20        REP #$20          ; A -> 16 bits
a5 e5        LDA $E5
38 e5 42     SEC : SBC $42
48           PHA
ad b5 0e     LDA $0EB5         ; 16-BIT: low $0EB5, high $0EB6
30 07        BMI +7            ; tests bit 15 = bit 7 of $0EB6
68 18 69 0c 00   PLA : CLC : ADC #$000C
80 05        BRA +5
68 38 e9 0c 00   PLA : SEC : SBC #$000C
85 e5        STA $E5
e2 20        SEP #$20
```

The two three-byte `#$000C` immediates are the proof: a 16-bit immediate
only assembles that way with M clear, so the accumulator is still 16 bits
at `ad b5 0e`. The test is therefore on the **sign of `$0EB6`** -- the
integer part of the X movement `CODE_03C0D6` stored for whichever sprite
moved last, which for a launcher is `$01` firing right and `$FE` firing
left (`DATA_03BB1E`'s `$18`/`$E8` shifted down four). `$0EB5` is the
low half of that word and is meant to be ignored.

Fixed by reading the 16-bit word and testing bit 15. Verified with a
staged launcher in 1-1 at camera `$01BB`:

| launcher XSpeed | `$0EB6` | smoke X before | after |
| --- | --- | --- | --- |
| `$18` (right) | `$01` | `$87` | `$87` |
| `$E8` (left) | `$FE` | `$87` | `$6F` |

`$87 - $6F = $18`, exactly the two-sided `$0C`. No retail-glitch toggle
candidate after all, and `$0EB5` needs no further investigation.

**Method note.** Two conclusions today came from stopping at "nothing
writes this address": this one and §R7.5's counter. "Nothing writes it"
is a fact about stores; it says nothing about whether the *load* reads
the byte you think it does. Before calling anything retail, check the
accumulator width at the load, and prefer the user's description of the
original's behaviour over a derivation from the listing -- they had said
plainly that firing right worked and firing left did not, which a
never-taken branch cannot produce.
