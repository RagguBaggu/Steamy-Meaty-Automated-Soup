# SMB1 physics compare (milestones M2f and M3h)

Physics is where a one-bit transcription error is invisible on screen but
wrong within a few frames, so M2 ends with a frame-by-frame comparison of
the ported level engine against the real cartridge running in Mesen.

Three pieces, all driven by the **same fixed input script**:

| piece | where | what it does |
| --- | --- | --- |
| `main.cpp` (this directory) | `Smb1PlayerProbe` target | boots the cart headlessly into 1-1, runs the script, prints one line of player state per frame |
| `smb1_player_probe.lua` | the Mesen scripts folder (not this repo — see below) | the same script on the real ROM, printing the identical layout |
| `compare.py` (this directory) | — | diffs the two traces |

The input script and the dumped column list are duplicated in `main.cpp`
and in the Lua probe. **They have to stay in sync**; `compare.py` refuses
to run if the two `HDR` lines disagree.

## Running it

The Lua half lives with the project's other Mesen scripts
(`D:\SMAS Disassembly\tools\mesen\smb1_player_probe.lua` on this machine)
because it is a reference-side tool, not part of the port.

1. **Port side**, from the repo root (so `Assets/` and `Save/` resolve):

   ```
   cmake --build --preset windows-debug --target Smb1PlayerProbe
   build\windows-debug\Debug\Smb1PlayerProbe.exe > port.txt
   ```

2. **Mesen side**: load the real SMAS (USA) ROM, open *Tools > Script
   Window*, paste `smb1_player_probe.lua`, hit Run. Pick Super Mario
   Bros. from game select and press Start on 1 PLAYER GAME, then let go
   of the controller — the script drives port 1 from the moment 1-1
   starts until it logs `TRACE COMPLETE`. Mesen mirrors the log pane to
   `log.txt` / `log2.txt` next to the script.

3. **Compare**:

   ```
   py -3.13 Tools\Smb1PlayerProbe\compare.py port.txt "D:\SMAS Disassembly\tools\mesen\log.txt"
   ```

## `--state-digest` and `wram_gate.py`: the whole-state A/B

`--state-digest` works in any mode. After every frame the probe runs, it
adds one line:

```
D <frame> <game> <$0000-$0007 raw> <32 page hashes> | <16 VRAM hashes> <CGRAM> <OAM>
```

- `<game>` is `$7FFF00` (`02` SMB1, `04` SMBLL).
- Low WRAM is read through the running game's `DebugPeekRam`. The page
  hashes are FNV-1a per `$100` page, and page 0 starts at `$0008`.
- The VRAM hashes are per 4 KB.

The digest has no Mesen counterpart. It exists so an A/B of two port
builds covers every byte of state, not only the columns a mode prints.

`wram_gate.py` is the WRAM migration's gate
(`docs/WRAM_MIGRATION_PLAN.md`).

- **What it runs:** 154 probe runs, each with `--state-digest`:
  - every trace and replay in both games' audit logs, and the Toad
    scenes;
  - every level, driven for 1500 frames;
  - the attract loop;
  - `smbll_m1_compare.py` and `smbll_sweep.py`.
- **What it compares against:** a frozen baseline in the gitignored
  `wram_baseline/`. That directory also holds the console replay inputs
  and a copy of `Save/` passed as `--save`.
- **How it builds the probe:** in a git worktree pinned at
  `wram_baseline/PIN`, with only the migration's directories overlaid
  from the working tree. Other sessions' shell work therefore can't move
  it.
- **Running it:** `--overlay smb1|smbll` gives each game its own worktree
  and build dir. `--capture` records a new baseline and pins HEAD.
  `--only` selects runs.

### `relocation_ab.py`: levels played from somewhere else

Content packs put levels in the ROM image's free banks and point the game at
them through `Options::levelSource` (`docs/EDITOR_PLAN.md` §2,
`Source/Games/Common/LevelSource.h`). `--relocate-levels` does that to the
cartridge's own levels: SMB1's and SMBLL's level-data bank halves
(`$04`/`$0E:8000-FFFF`) are copied `$40` banks up, and every area is pointed
there. `--digest-mask F5,FC,FF` leaves the three bytes that hold the
streams' bank out of the digest. `--relocate-blank` is the same with the copy
left `$FF`.

`relocation_ab.py --probe PATH` runs every probe run of `wram_gate.py` twice,
with and without `--relocate-levels`, and requires the outputs identical.
The level sweeps' `--ram` columns and `--map16`'s `PIPE` line print the
pointers outright, so a line there may differ only by a level bank on one
side and the same bank `$40` up on the other. It also runs two controls
first:

- without the mask, the digests must differ, and only in page 0;
- with the copy blanked, play must change.

The Toad scenes load no level, so they're compared but counted as not
covering the hook. As of 2026-09-30: 152/152 identical, 216 area loads
relocated. SMB3's counterpart is `Smb3Probe --panel-ab`.

**Pack mode.** `--pack DIR` installs a content pack
(`Source/Packs/`) and hands both games its level entry and source.
`Tools/PackCheck --make-vanilla DIR` builds a pack of SMB1's and The Lost
Levels' own levels, every slot. With `--tamper`, every area's first header
byte is changed, which makes the control pack. Then:

```
PackCheck --make-vanilla build/packs/vanilla-smb
PackCheck --make-vanilla build/packs/vanilla-smb-tampered --tamper
py -3.13 Tools/Smb1PlayerProbe/relocation_ab.py --probe PROBE \
    --pack build/packs/vanilla-smb --tampered build/packs/vanilla-smb-tampered
```

- The pack puts its streams wherever its layout does, so whole pointers
  differ. The mask covers `$F3-$F5` and `$FA-$FF`.
- The level sweeps' `--ram` pointer columns are dropped on both sides.
- `PIPE` may differ only in `$FA-$FC`.

As of 2026-09-30: 152/152 identical, with all 216 area loads coming from the
pack. The probe's stderr lists any area a pack level asked for but doesn't
define (`pack fell through`), and any slot the pack doesn't play
(`pack other slot`); both were empty. Such a pack holds the cartridge's
bytes, so keep it under `build/`.

## `--entry`: the level-entry trace

`Smb1PlayerProbe --entry` is a second, input-free trace of the level-entry
sequence -- the fades, the shared loader's sub-states, the preview screen
and the hand-off to gameplay -- matching `smb1_level_entry_probe.lua` on
the Mesen side. It exists because the physics compare left `$0009`, the
frame counter, disagreeing, and settling that needed the sequence around
level entry rather than the 300 frames after it.

Two things it established, both worth knowing before reading a
disagreement here as a bug:

- **The main loop stalls on real hardware and the port does not.** Loader
  sub-states 06 and 09 take 3 and 13 extra *video* frames on the console,
  with `$0009` frozen throughout -- the work overruns a frame, so the loop
  misses NMIs. The port does the same work instantly. Sixteen video frames
  of difference, zero logical frames.
- **The preview screen's length is not fixed.** Its wait is on `$07B0`,
  which `DecrementTimers` only touches on the frame the free-running
  `$0709` generic timer wraps -- every 21st frame. So the preview lasts
  126 + (that timer's phase) frames, and the phase depends on how long the
  player sat on the title screen. `--start-frame N` moves when the probe
  presses Start; sweeping it produces 129-147 frames. Anything in that
  range matches.

## The sprite modes

These have no Mesen counterpart yet (that is M3h) -- they exist so a
sprite's behaviour and its drawing can be read off a real run of the
game instead of inferred.

| flag | what it dumps |
| --- | --- |
| `--sprites` | normal-sprite slots 0-5: exists flag, ID, status, X hi/lo, Y |
| `--oam <slot>` | that slot's ID, its OAM index, `$0F49`, its six OAM entries and their six tile-size bytes, plus the thrown hammer's own entry |

and three flags that shape the run itself:

| flag | what it does |
| --- | --- |
| `--world N --level N` | 1-based, via `DebugLaunchSMB1` |
| `--run [--frames N]` | replaces the physics script with "run right, jumping every 40 frames", which is how to get the camera far enough into a level for its later sprites to spawn. A survey tool -- **not** part of the M2f compare |
| `--poke ADDR:VAL@T` | writes one byte (both hex) at the start of trace frame T, repeatable. For staging a state the script cannot reach: a kicked shell, a hammer already in flight, a save file that already holds a later world. An address wider than 16 bits goes straight to the bus, which is how SRAM (`70xxxx`) is staged |
| `--pad2` | mirrors the script onto port 2, which the pause menu needs when `$0753` says Luigi |
| `--script F:BTNS[,F:BTNS...]` | replaces the physics script with an explicit one, same button letters (`S` is Start). How the pause menu is driven: `--script 20:S,25:,60:D,65:,80:S` opens it, moves the cursor down and confirms |
| `--ram ADDR[,ADDR...]` | extra memory columns (hex) appended to whichever mode is running, `--entry` included, for watching bookkeeping the fixed column sets do not cover -- `$0739` (the sprite-list index), `$079B` (the generator delay), a sprite's own timers. An address wider than 16 bits is read straight off the bus, which is the only way to reach the `$7E`/`$7F` buffers (`7F2000` for a water level's HDMA wave table, `7E2000` for the Layer 2 tiles) |

Worked example -- the spinning-shell overlay, which needs a shell that
has been kicked:

```
Smb1PlayerProbe.exe --oam 0 --poke 1C:00@130 --poke 29:80@130 --poke 29:80@131 ...
```

turns 1-1's Goomba into a green Koopa with the "kicked" status bit held
on, and the dump then shows `$0F49` = 1 and the shell's four tiles in OAM
entries 2-5.

## M3h: the same compare, with the enemies in it

Until M3 the port had no sprite engine, so the real ROM's first Goomba
would reach the player partway through the script's scrolling section
and make everything after it diverge for a reason that was not a physics
bug. The Lua probe therefore cleared every normal-sprite slot each frame
(`SUPPRESS_SPRITES`).

M3 landed, so **`SUPPRESS_SPRITES` is now `false`** and both traces carry
six more column groups -- `$0010`/`$001C`/`$0029`/`$0079`/`$021A`/`$0238`
for normal-sprite slots 0-5, in that order. 1-1's Goomba spawns at trace
frame 126 and walks left; the script never reaches it, so the 29 player
columns are byte-identical to the M2f-era trace and any disagreement
lands in the sprite columns instead. `compare.py` needs no change -- it
matches columns by the name in the `HDR` line, so the two sides only have
to agree with each other.

Setting `SUPPRESS_SPRITES` back to `true` still logs the sprite columns,
it just zeroes them on the Mesen side every frame -- so the player
columns reproduce an M2f-era trace while all 36 sprite columns disagree.
Only do that to re-check a physics-only question.

**Frame alignment.** Both probes anchor on the same in-game condition —
the first frame with `$0770` = 1, `$0772` = 3 and `$000F` = 8 — but they
apply the scripted input at slightly different points in the frame (the
port writes `$4218` before its main loop; Mesen's `inputPolled` fires
around the real auto-joypad read). `compare.py` picks the shift in
[-3, +3] that lines up the controller-mirror columns `$000A`/`$000B`/
`$000C` and reports it, so a constant one-frame offset shows up as a
labelled shift rather than as 240 bogus differences.

## M3i: `--stomp`, the contact compare

M3h's compare watches the Goomba but never touches it -- the m2f script
runs at full speed and sails clean over its head, so every *contact*
path stayed unverified. `--stomp` is a second 300-frame input script
that walks toward 1-1's first Goomba, **stops**, and jumps as it walks
in underneath:

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --stomp > port.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py port.txt "D:\SMAS Disassembly\tools\mesen\logN.txt"
```

On the Lua side set `SCRIPT_SET = "stomp"` (it ships that way); `"m2f"`
restores the verified physics script. The two script tables are
duplicated exactly as before and **must stay in sync** -- `SCRIPTS.m2f`
/ `SCRIPTS.stomp` in the Lua against `kScript` / `kStompScript` in
`main.cpp`, with `SCRIPT_LENGTHS` against `kScriptLength` /
`kStompScriptLength` (both 300). The column list is unchanged, so
`compare.py` needs no changes and the sprite columns already carry the
Goomba.

**Why it stops instead of walking into it.** The first version closed
head-on, and at a combined ~1.7px per frame the window in which the
jump actually stomps was only 8 frames wide (185-192). That is narrow
enough that the console missed it on the first run, landing just past
the Goomba -- the two sides need only disagree by a handful of frames
somewhere in the 190-frame approach. Standing still drops the closing
speed to ~0.7px/frame and widens the window to roughly **frames
186-238**, so small divergences no longer decide whether contact
happens at all. The jump at 210 sits near its centre, with ~24 frames of
margin either side.

Outside that window the failure modes are: too early, the player lands
before the Goomba arrives and is killed on the ground (state `$000F`
goes `$08` -> `$0B`); too late (239+), the Goomba reaches him before the
jump starts, same death.

What a clean run looks like: at t=244 the Goomba's status (`$0029`)
becomes `$04`, the player's Y speed (`$00A0`) flips to `$FB` (the
bounce), the Goomba **stops moving** -- its X freezes at `$120` -- the
player lands at t=268, and the slot-exists flag (`$0010`) clears at
t=270. No death anywhere in the trace.

**This script found a real bug.** `CODE_03E7ED`'s two comparisons were
inverted in the port: the ROM tests `CMP #$05` *before* `CMP #$03 /
BCS`, so `$05` is the only status at or above `$03` that reaches
`CODE_03E814`, and `$01` -- not `$03`/`$04` -- is what falls through to
it. The port had status `$04` (flattened) falling into `CODE_03E814`,
which reaches `CODE_03E83C`'s tail and clears the status to `$00`, so a
stomped Goomba stood straight back up and kept walking. Invisible to
every earlier check, because nothing had ever stomped anything.

## M3j: the interaction scripts (`--set power|damage|shell`)

M3i reaches a stomp. These three reach the rest of the contact code: a
power-up, taking damage, and kicking a shell.

| set | level | events |
| --- | --- | --- |
| `power` | 1-1 | t=487 block `$E8`->`$27` (`$FC` t=500), t=640 collected, t=647 `$0754` 1->0, grow ends t=684 |
| `damage` | 1-1 | t=238 hurt (`$07AE`, player Y `$B0`), t=253 `$0754` 0->1 |
| `shell` | **3-2** | t=228 `$0029` `$04` (shell), t=252 `$84` + `$005E` `$30` (kicked), t=325 gone |

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --set power > port.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py port.txt "D:\SMAS Disassembly\tools\mesen\logN.txt"
```

On the Lua side set `SCRIPT_SET` to the same name. **`shell` runs in 3-2** --
set the starting world/level in the SMAS file-select first; the Lua reads
`$075F`/`$0760` and prints `WRONG LEVEL` rather than arming anywhere else.

## Bowser (`--set bowser`)

Bowser is the one major subsystem with no execution coverage at all, and
he cannot be reached by play: `--run` cannot survive a castle (1-4 gets
to X `$167`, 8-4 to `$124`), and the file-select picks a **world, not a
level**, so no console run can start in an x-4 either.

So he is **staged**. Writing his ID to `$06CD`
(`Level_SpriteToSpawnFromGeneratorObject`) makes the next empty slot
spawn him through `CODE_03C4C7` and run the real initialisation
dispatch, exactly as a generator object would -- this is a spawn path
the game itself uses, not a hand-built sprite. The script is the
verified stomp: its first 244 frames clear 1-1's Goomba out of the way,
and Bowser is staged at frame 280 once that slot is free.

His main routine then runs for real, and **compares IDENTICAL against
the cartridge** (240 frames, 79 columns). A clean run shows HP
(`$0283`) `$05`, `$0363` toggling `00`/`01` as he turns, `$0364`
counting `$20` down to `$00` and reloading, and `$014C` cycling his
three tile rows while he walks right and bobs.

**The RNG is staged too** (`$07B7`-`$07BD`, all seven bytes of one
shift register). Bowser is the first thing any script reads the RNG
through -- his wander range and jump delay are both
`DATA_03D55A[RandomByte1,x & 3]` -- and the two sides reach the anchor
with the register at different points in the *same* sequence (the first
run measured the cartridge 86 frames behind, a 100% match at that
offset), because the console stalls during level entry. Staging it is
the same move as `damage`'s bigness: the RNG is not under test.

**What this does not reach:** the bridge, the axe and the lava check all
need castle geometry, so they stay unverified. Closing that gap needs a
run that can *start* in an x-4 -- which the file-select cannot do, so it
would need either a save staged into 8-4 or the level staged before the
loader runs. That is its own piece of work.

Bowser's ten columns are kept in their own list (`kBowserColumns` /
`BOWSER_COLS`) rather than added to `kInteractionColumns`, so
`power`/`damage`/`shell` keep the exact 77 columns their console logs
hold and stay comparable.

### Align the frame-counter phase before reading a diff

`$0009`'s absolute value depends on how long the title screen was up, so
`compare.py` rebases it to a delta -- which means a *phase* difference is
invisible, while anything the game gates on `frameCounter & N` runs on
that phase. `compare.py` prints a `NOTE` when the two sides' phases
differ; `--start-frame` shifts the port's.

This is not hypothetical: `shell` compares `IDENTICAL` at
`--start-frame 79` and disagrees from the stomp frame onward at 78.
**Check the NOTE and align the phase before reading any diff as a port
bug.** It is also why the event frames quoted above move by a frame or
two between runs.

### What these three found

All three compare `IDENTICAL` against the cartridge (`log8`/`log9`/
`log10`). Getting there cost three real bugs, none of which any earlier
script could reach:

| bug | why nothing caught it |
| --- | --- |
| `CODE_03DF44`/`CODE_03E034` are mirror images; the port tested `!= 1` in both, turning an enemy round when the cartridge leaves it walking | needs contact *from the left* while big |
| `CODE_03B580`'s airborne arm pre-set the speed index to 1 and then fell into `CODE_03B5A8`'s own `INY`, landing on 2 and clamping to `$10`/`$F0` | needs a jump taken below `$19`; M2f jumps at `$28` or from rest |
| `CODE_03AEF9`'s screen-edge clamp tested `==` where the ROM's `BEQ` means "zero unless" | needs the player pinned against the camera's left edge |

The last one is worth a note for diagnosis: `power` stopped moving at
X `$143`, which looked exactly like a tile collision, but `$0755`
(screen X) was `$15` -- the player was against the *camera's* left edge,
and SMB1 never scrolls back. Instrumenting `PushPlayerOutOfWall`, the
side-probe loop and the landing probe printed nothing at all, which is
what ruled the tile path out. **When the player stops moving, check
`$0755` before assuming geometry.**

### Aim with walls, not with timing

A jump only bumps the `$E8` block at level X `$150` for a **12-frame
window** of jump frames (474-483 as scripted); a few frames either side
hits a brick instead. The first version of `power` took that jump on the
way past, ~300 frames into the level, and **the console bumped a brick.**

The fix is not a better guess at the frame. The player now walks *past*
the blocks into the first pipe, which stops him at exactly X `$1B2`
however he got there -- a wall is the one position that cannot drift --
and only then turns back left to jump. That cuts the drift-exposed
stretch from ~300 frames to ~78 without touching the window's width.
Collection reuses the same wall: the mushroom walks right off the brick
row, and the player, wedged at the pipe again, is stood where it has to
arrive.

The same rule is why `damage` works standing still and why `shell` waits
for the Koopa. **If an event's outcome depends on a frame count, the
compare is measuring the harness.**

### Staged starting state

`damage` needs a big player. Reaching that by play costs ~700 frames of
pipe-jumping whose jump *phase* decides whether the third Goomba is
stomped or walked into -- a coin flip the compare would report as a
divergence. So bigness is **staged**: `$0754` = 0 and `$0756` = 1 at
trace frame 0, written by both sides at the same frame (the port's
`ScriptPoke`, the Lua's `POKES`), exactly as the M3e/M3f checks staged
their states. `damage` is then the stomp script's own approach with the
jump removed -- identical input through t=180, which is verified
byte-exact against the cartridge.

This stages a *precondition*, never the behaviour under test.

### The reporting window

The Script Window's log pane is a ring buffer that drops the **oldest**
lines, so logging a 720-frame script would cost the `HDR` line and with
it the comparison. Each set carries a window -- the trace frames it
actually logs. Frames outside it still run:

| set | script length | logged rows |
| --- | --- | --- |
| `m2f` / `stomp` | 300 | 300 |
| `power` | 720 | 260 |
| `damage` | 320 | 120 |
| `shell` | 400 | 141 |

### Extra columns

The three interaction sets append 12 columns to the 65 (`m2f` and
`stomp` keep exactly the 65, so `log6`/`log7` stay comparable): slot
`$09`'s exists/ID/status/X/Y, `$0754` size, `$0756` power-up, `$070B`
grow, `$07AE` hurt timer, `$005E` slot 0's X speed (a kicked shell's
`$30`/`$D0`), and `$0645`, the Map16 byte of the `$150` block.

**Slot `$09` is the trap.** `Blocks.cpp` puts a power-up in sprite slot
`$09`, outside slots 0-5 -- the mushroom looked like it spawned nowhere
until those columns went in. A green Koopa's ID is `$00`, identical to
"empty", so scan slots by the **exists flag** (`$0010`), never by a
non-zero ID.

### Keeping the two halves in sync

Five scripts, lengths, windows, staged pokes and two column lists are
duplicated across `main.cpp` and the Lua, and `compare.py` only ever
sees the finished traces -- a script differing by one frame produces a
plausible-looking diff that is really a harness bug:

```
py -3.13 Tools\Smb1PlayerProbe\check_sync.py
```

Run it after touching either side.

## `--gfx`: the graphics compare

The six state compares cover **no rendering at all** -- not OAM, not
VRAM, not palettes. A graphics bug is invisible to them, which is how
the player's pose could sit on the wrong frame through six byte-exact
traces. `--gfx` closes that gap.

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --gfx vram --at 200 > port.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py port.txt "D:\SMAS Disassembly\tools\mesen\logN.txt"
```

On the Lua side set `GFX_MODE` to the same area and `GFX_AT` to the same
frame. Both run the chosen script set silently to that frame, dump once,
and stop -- so this is a *snapshot*, not a trace, and `compare.py` reads
it unchanged (the row index stands in for the frame).

| area | rows | what a row is |
| --- | --- | --- |
| `vram` | 256 | one 256-byte block, as 16 rolling checksums |
| `cgram` | 32 | 16 raw bytes |
| `oam` | 34 | 16 raw bytes |
| `screen` | 224 | one **scanline of rendered pixels**, as 16 checksums |

VRAM is checksummed rather than dumped raw so all 64K fits in 256 lines,
under the log pane's ~300-line ring buffer. A differing row names the
block and the column narrows it to 16 bytes; `--at` can then be pointed
at the interesting frame. The checksum is `h = h*31 + byte` kept 8-bit --
arithmetic only, so the Lua half needs no bitwise operators.

**The probe had no DMA controller until this went in.** It only ever
read WRAM, so nothing missed it: with no `Soup::DMA` on the bus every
`$420B` write was dropped and not a single transfer ran, leaving VRAM,
CGRAM and OAM permanently empty -- which is exactly what the first
`--gfx` dump showed. All six state compares stay IDENTICAL with DMA
attached, so none of them depended on it.

### A caveat for `--gfx vram`: the probe never runs the shell

Every `--set` script reaches SMB1 through `Cartridge::DebugLaunchSMB1`,
which writes the SRAM selection and `$7FFF00` and calls `Game::Init()`
directly. It does **not** run the shell's splash, title screen or game
select, so none of `InitializeCurrentGamemode`'s VRAM uploads happen.

On a console the player always arrives through those screens, so any
VRAM region the shell fills and SMB1 does **not** overwrite holds shell
graphics on hardware and zeroes under the probe. `--gfx vram` reports
that as a differing block, and it is not a port bug.

This cost a whole entry in `docs/SMB1_RENDERING_PLAN.md` (§R0.3/§R4):
words `$3800-$4FFF` and `$5400-$57FF` looked like ranges the port never
wrote, and they are in fact `SMAS_BoxArtGFX` left over from game select,
which the port reproduces byte-for-byte when it boots normally.

**So before reading a `--gfx vram` difference as a bug**, check whether
SMB1 writes that region at all. The quick test is a capture from the app
(which does boot through the shell) rather than from the probe: if the
app matches the console and only the probe is empty, the region is
shell-era and there is nothing to fix.

### `--gfx screen`: the pixel compare

`vram`/`cgram`/`oam` close the gap between "the state is right" and "the
right bytes were uploaded". They do **not** close the gap to "the right
picture came out": all three can be byte-exact while the compositor
still puts a layer one line out, picks the wrong colour-math operand, or
drops a sprite that should have kept its per-scanline slot. `screen` is
the only compare in this tool that looks at rendered pixels.

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --gfx screen --at 200 --set power --ppm frame.ppm > port.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py port.txt "D:\SMAS Disassembly\tools\mesen\logN.txt"
```

Lua side: `GFX_MODE = "screen"`, same `GFX_AT` and `SCRIPT_SET`. It reads
`emu.getScreenBuffer()`.

**Compared in BGR555, not RGB888.** Both sides shift each channel down to
the 5 bits CGRAM actually holds before checksumming, so the two
emulators' 5->8 bit expansions can't disagree. The checksum is the VRAM
mode's `h = h*31 + v` kept 8-bit, folded over R, G and B separately so
two channels can't cancel out.

Four non-data lines come out ahead of the 224 rows (`compare.py` skips
them -- they have their own field counts, so read them by eye):

| line | what it is |
| --- | --- |
| `BUF <n> <height> <rowOffset>` | Mesen only. **Mesen hands back the full 239-line field with the 224-line display centred in it**, so the Lua reads from row `(height - 224) / 2` = 7, not row 0. Getting this wrong costs exactly 7 scanlines of alignment and makes the whole diff meaningless -- it is what the first run did |
| `BRI <v>` | `$1201`, the game's own INIDISP mirror. The two emulators apply master brightness at different points (this port scales the 8-bit value, hardware the 5-bit one), so a frame mid-fade can differ for that reason alone. `$0F` for all of gameplay |
| `TIME <digits> frame9 <xx>` | Both sides. The level timer and `$0009`, so the dump proves the two runs are at the same point in the level. Added after a mismatched pair was read as a behavioural gap for a year's worth of a note |
| `PIX 112 <16 words>` | 16 raw BGR555 pixels from mid-screen. **Read this first if everything disagrees:** matching colours but differing checksums means alignment, differing colours means the two sides' pixel format or palette handling disagrees -- most likely the Lua reading ARGB where Mesen handed back ABGR, which shows up as swapped red and blue |

### Three phases have to be aligned, not one

A graphics compare is only as good as its phase alignment, and there are
**three** independent phases. Every one of them has been mistaken for a
rendering bug at least once.

**1. The trace frame itself can be off by one.** The console reaches the
arming condition a frame later than the port does -- the same level-entry
main-loop stalls `--entry` already documents. Symptom: the *ground* (the
only full-width, high-contrast BG1 content) differs on every row while
the sky and the status-bar text match, because everything else on BG1
early in a level is blank sky and is scroll-invariant. Diagnosis: read
`BG1 ... HOFS` out of `--raw-dump`'s `.regs` and compare the port at
`--at N` and `--at N-1`. In the frame-77 run the console's frame 77 lined
up with the port's frame **76** (HOFS `$0A`, not `$0B`), which alone took
the compare from 171 to 187 rows.

**2. The animated-tile frame is `(FC & $38) >> 3`, a 64-frame period --
NOT `FC & 7`.** `SMB1_LevelTileAnimations` uploads on `frameCounter & 7
== 0`, but *which* of the eight `$0800`-byte frames it uploads comes from
`frameCounter & $38`. So two `FC` values that agree mod 8 can still be on
different animation frames: `$E8` and `$E0` are both `0 mod 8` and are
animation frames 5 and 4. `--start-frame` is the knob, but it does **not**
move `FC` by a predictable amount -- the level-entry sequence's length
changes with it too -- so sweep it and read `FC` back rather than
computing it.

**3. The palette animation runs off `$0E74`, not `$0009`.**
`SMB1_HandlePaletteAnimations` keeps its own frame counter at `$0E74`,
with the coin's step at `$0E75` (advancing every 8 frames) and the
question block's at `$0E76` (every 4). `$0E74` counts from the level
load, so it carries the *whole* level-entry gap: in the frame-77 run the
console was **16 frames ahead** of the port on it. Nothing about
`--start-frame` fixes that, so poke it directly:

```
--poke E74:37@76 --poke E75:01@76 --poke E76:01@76
```

`$0E74` is poked to one short of a multiple of 8 so that the snapshot
frame is the one the coin branch fires on -- **poking `$0E75` alone does
nothing**, because the step counter only picks a colour set when its
trigger fires; between triggers the palette mirror holds the last set
written. With this done, `--gfx cgram` came back **IDENTICAL, all 512
bytes**, which is what proved the palette animation itself correct: before
it, 12 entries differed, and every one of them was a legitimate entry of
the right table (`kCoinPalette`, `kCoinPaletteB`, `kCoinPaletteC`,
`kQuestionBlockPalette`) at a different step. **That is the shape to look
for**: if a differing colour is still a valid entry of the table that owns
it, the code is right and the phase is wrong.

**Also: `GFX_AT` on the Lua side and `--start-frame` on the port side are
not the same thing.** `GFX_AT` / `--at` is the snapshot frame and has to
agree on both sides; `--start-frame` is only when the port presses Start
on the title screen, and exists to move `FC`.

**Only 217 of 224 rows were comparable in the first run**, because the
Lua dumped buffer rows 0-223 while the visible window starts at 7 -- the
bottom 7 scanlines fell off the end. Fixed by the `rowOffset` above.

**The checksum is weak where a row has few colours.** It is `h = h*31 + v`
kept to 8 bits over 48 values, so a row drawn in three colours -- the
status bar's digits, say -- visits very little of the state space and
collides freely: three *consecutive* rows of a legible glyph came out
`00 00 00`. Differing checksums still prove differing pixels, which is
what the compare is for; equal checksums in a low-colour region prove
much less than they look like they do. Read `--ppm` before concluding
anything about such a band.

**Reading a value back out of a band, without the console's pixels.**
When a band differs and you want to know *what* the console drew, splice:
the port can render the same glyphs at the same place with different
content by being run at a different frame, and the cells are a pure
function of the 8x8 blocks in them (verified -- the same digit extracted
from two different columns is pixel-identical, because the status bar's
backdrop is uniform across those rows). Extract each digit's block from
runs at frames where the port shows it, paste candidate triples into the
band, recompute the two cells and compare. That is how the console's TIME
was read off as **384** against the port's `398` -- which is also the
proof that the port draws those digits *correctly*, since its own glyphs
reproduce the console's checksums exactly.

### The frame-77 run, for reference

The best alignment found for the 2026-09-19 logs (`GFX_AT = 77`):

```
Smb1PlayerProbe --gfx screen --at 76 --set power --start-frame 51 \
    --poke E74:37@76 --poke E75:00@76 --poke E76:01@76
```

**216 of 224 rows byte-identical**, and the remaining 8 are one 32px-wide
band holding the TIME display, explained above. `--gfx cgram` at the same
alignment is **IDENTICAL, all 512 bytes**.

**The TIME difference was not a finding at all -- the two runs were at
different frames.** This paragraph used to read that the console's timer
showed 384 against the port's 398, "~16 timer ticks more level time
behind it at the same arming point", and pointed at the level-entry
length gap. `smb1_timer_probe.lua` settled it on 2026-09-20 by logging
both sides' timer from the frame `$0770` becomes 1:

| | starts at | first drop | period |
| --- | --- | --- | --- |
| console | `401` | anchor + 1 | 24 frames |
| port | `401` | anchor + 0 | 24 frames |

Identical apart from a one-frame phase, which is the level-entry stall
`--entry` already documents. Both sides read **398** at anchor + 76 and
+ 77; `384` only occurs between anchor + 399 and + 422. So the run that
produced 384 was about 400 frames into the level, not 77 -- and note
`GFX_AT` in the Lua is edited per run and is easy to leave at a stale
value.

Both halves now print a `TIME <digits>  frame9 <xx>` line in every
`--gfx` dump for exactly this reason. **Check it agrees before reading a
single differing row as a bug.**

With it in place the compare closed the same day: the console at
`GFX_AT = 76` reports `TIME 398  frame9 D5`, and

```
Smb1PlayerProbe --gfx screen --at 75 --set power --start-frame 70     --poke E74:37@75 --poke E75:00@75 --poke E76:01@75
```

is **`IDENTICAL` -- 224 of 224 rows**. Two corrections to the older
recipe got it there: `--start-frame 70` rather than 51, which is what
lines the frame-counter phase up (51 gives `frame9 E8`, 19 out), and
`--at 75` against the console's 76, the one-frame trace offset this
section already describes. `--at` 74, 76 and 77 each leave 25 rows
differing, so the alignment is sharp rather than lucky.

**`--start-frame` is not monotonic in the phase.** 48 gives `D6` and 51
gives `E8`, because changing it changes the *preview screen's length* --
whose wait is gated on the free-running generic timer. Sweep it and read
`frame9`; do not interpolate.

`--ppm <file>` writes the same frame as a plain P6 image (no encoder, no
dependency). A checksum mismatch says "scanline 98, pixels 64-79"; the
image says what that actually looked like.

The two checksum implementations are duplicated across C++ and Lua the
same way the script tables are, and carry the same keep-in-sync risk.
They were verified equal at the time of writing by running the Lua
arithmetic over the port's own `--ppm` pixels: all 224 rows and the
`PIX` line matched.

### `--hide-bg` and `--raw-dump`: reading a pixel back to its cause

A row of differing checksums says *where* the picture is wrong. These two
say *what drew it*, without touching game code.

`--hide-bg <list>` (with `--gfx screen`) re-writes `$212C`/`$212D` with
the named layers masked off just before the render, so the same finished
frame is composited without them. The list takes `1`-`4` and `obj`,
comma-separated or run together (`--hide-bg 12obj`). The game has already
finished its frame, so this changes only what the compositor draws, never
what it computed; the effective masks are printed to stderr after the
render in case HDMA wrote them back mid-frame.

This is how the status bar's garbage columns were attributed. The status
bar's *text* is BG3, so BG3 was the obvious suspect -- but hiding BG3 left
the black/white blocks in place and hiding BG1 removed them, which pointed
at the level layer and, from there, at the real cause (Layer 3 cloud
columns landing in BG1's tilemap; see `docs/HARDWARE_FIDELITY_PLAN.md`).
**Check `TM`/`TS` before assuming which layer you are looking at**: in an
SMB1 level BG3 is on the *sub*-screen only (`TM $11`, `TS $06`), so the
status bar reaches the screen through colour math, not as a main-screen
layer.

`--raw-dump <prefix>` writes `<prefix>.vram` (64 KB), `.cgram`, `.oam`,
`.wram` (the low 128 KB) and `.regs` -- the BG config as text:

```
BGMODE 09          mode 1, BG3-priority bit set
TM 11  TS 06       main = BG1 + OBJ; sub = BG2 + BG3
BG1 SC 01 NBA 1 HOFS 00A1 VOFS 0000    tilemap word $0000, 64x32, chars $1000
BG2 SC 09 NBA 1 HOFS 0050 VOFS 00F8    tilemap word $0800
BG3 SC 59 NBA 5 HOFS 0000 VOFS 0000    tilemap word $5800, chars $5000
```

The `--gfx` dumps are checksums because Mesen's log pane is small; on this
side nothing stops us keeping the bytes. With the bases above, a bad pixel
decodes offline to a tilemap word, and a tilemap word to a tile number and
palette -- which is how `$0853` was identified as a cloud tile sitting in
BG1's tilemap rather than anything the status bar had done.

`--window FIRST:LAST` overrides a named script's own print window, for
when the question is "what did RAM look like at frame 130" rather than
"does this match the console". Note that a good deal of SMB1's RAM lives
in C++ members rather than in the `Bus`, so `--ram` cannot see it; a
one-off `std::fprintf` in the routine is still the way to trace those.

## `--toad`: the Toad scene on its own

`Smb1PlayerProbe --toad --world N [--frames N]` runs `CODE_04EE26` -- the
per-world scene Toad puts on after breaking out of the bag -- with nothing
else in the frame. The level underneath is only there to give the scene a
booted `Game` to live in: the trace stages the pair sprite by hand
(`Game::DebugStageToadScene`), drives the frame counter off the trace
index and holds the RNG at a fixed pattern, so the whole thing is a pure
function of (world, size) that a model can reproduce exactly.

`toad_model.py` in this directory is that model -- a second transcription
of $04EE26-$04FD28, written from the disassembly and the ROM's own tables
rather than from `CutsceneToad.cpp`. It prints the identical layout, so:

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --toad --world 2 --frames 400 > port.txt
py -3.13 Tools\Smb1PlayerProbe\toad_model.py --world 2 --frames 400 > model.txt
diff port.txt model.txt
```

`--world` is 1-based and goes up to 13 (`DATA_04EE45` has 13 entries for
seven scenes; 8-13 reuse the earlier ones). `--poke 754:00@0` makes the
player small, which is `CODE_04FBA4`'s only branch on anything -- pass
`--size 0` to the model to match.

This found one real bug: `CODE_04EF2B`, world 2's landing branch, does not
branch away at its end -- it falls straight into `CODE_04EF4C`'s
`DEC $0B9F`, so the `$28` it has just written is decremented on the same
frame. The port had translated the branch as if it ended there.

## M4: the animated tiles and the attract demo

Two more checks, both headless.

`tile_anim_check.py` models `SMB1_LevelTileAnimations` ($05E685), which
is a pure function of the frame counter, so it runs off an ordinary
player trace with the graphics-request bytes appended:

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --ram 9,285,286,287,288,289,28A,28B,28D > anim.txt
py -3.13 Tools\Smb1PlayerProbe\tile_anim_check.py anim.txt
```

**Watch the one-frame shift**: the main loop increments `$0009` *after*
this routine runs, so the frame it saw is the one the previous trace row
reported. The model shifts its input accordingly; without that it is
wrong from the first upload on.

`--demo` is the attract demo end to end. It boots the cart and holds no
buttons at all, so the SMAS shell's title screen times out into
`SMAS_GameMode09_LoadGameDemo` by itself, and the trace prints one line
per change of `$7FFF00` / the shell's game mode / the demo counter /
`SRAM_RunningDemoFlag` / SMB1's game mode and state / `$0717` / `$0718` /
`$07FB` / the controller mirror. The title takes about 2800 frames to
idle out, and each demo is roughly 2700 frames, so `--frames 20000` is
enough to see the counter go all the way round:

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --demo --frames 20000
```

Demos 1-3 are SMBLL/SMB2U/SMB3, which are not ported, so `Cartridge`
bounces those back to the title on the frame they launch -- expected,
not a bug. Demo 0 plays SMB1, and the twenty-one entries of
`DATA_05EE30`/`DATA_05EE45` show up in `$0718`/`$0FF4` one after another
(each `$0718` is the table value minus one, because the routine
decrements it on the frame it loads it).

## `--smbll`: the SMBLL boot check (SMBLL M0)

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll
```

Boots the cart headlessly, launches SMBLL through
`Cartridge::DebugLaunchSMBLL` (the same path game select takes: SRAM
world/level, the controller-plugged-in flags, `$7FFF00` = 4), runs eight
frames of `Games::SMBLL::Game` (`--frames N` for more), and checksums the
four VRAM windows SMBLL's boot path fills.

The per-frame columns are what show the title screen's state machine
walking. As of M1's third pass (the column pipeline), `--frames 30` gives
state 0 for one frame, state 1 for twenty-five while the level loader
steps `$073C` through `DATA_0D89C5`, state 2 for one, then state 3 with
the brightness ramping 0-7 as `CODE_0DC089` fades in. The frame counter
freezing once state 3 starts is correct, not a hang: the main loop runs
`CODE_0DC089` *instead of* its timer block while `$0E7F` is nonzero.

**State 1 grew from sixteen frames to twenty-five when `LevelLoad.cpp`
landed**, and that is the shape of the change rather than a regression:
sub-state `$06` now jumps straight to `$09` (`CODE_0D8B2E` stores `$09`,
it does not increment), and `$09` then runs the column pipeline once per
frame for the `$071E` = `$0B` groups `CODE_0D9DD5` asks for. Everything
downstream of it, the palette build included, moved that many frames
later.

The checksums catch the boot DMAs reading the wrong bytes, which is the
failure mode the sparse ROM makes easy. Check them against the cartridge
directly:

| window | source | expected sum |
| --- | --- | --- |
| `$1000` x`$2000` | `$108000`+`$4000` -- SMBLL's own FG tiles and title logo, in bank `$10`, **not** SMB1's bank `$06` | `57F22563` |
| `$5000` x`$0400` | `$0CF800`+`$0800` -- the Layer 3 tiles, shared with SMB1 | `81C8D81E` |
| `$5800` x`$0200` | `CODE_0480AE`'s fill: 512 words of `$0028` | `C6A50000` |
| `$6000` x`$2000` | `$078000`+`$4000` -- the sprite tiles, shared with SMB1 | `4D0BC5FD` |

**Check the boot windows with `--frames 3`.** From M1's text sub-states
on, the title screen draws over BG3's tilemap on frame 4 and over BG1's
on frame 16, so the default eight-frame run no longer measures the boot
path alone. The three ROM-derived graphics windows are unaffected -- they
are pure boot DMAs and hold at any frame count -- but `BG3tilemap` reads
`C6A50000` only up to frame 3 and `BC32C82F` after the status-bar stripe
lands. `BG1tilemap` is the reverse: empty until the logo arrives.

CGRAM is listed too, because the palette build lands there rather than in
VRAM. It holds fifteen non-zero colours from frame 3 -- `SetLevelPalette`'s
two eight-colour player rows, each starting with `$0000`, plus the `$7FFF`
that `TitleScreen_State00_Initialize` puts at mirror word `$81` -- and then
**243 from frame 27**, when loader sub-state `$0A` runs
`InitializeLevelScreen` and its `BuildLevelPalette` fills all fifteen rows
from the colour pool.

| frames | CGRAM | BG1tilemap | BG3tilemap | what that is |
| ---: | --- | --- | --- | --- |
| 3 | `43EEDBB6` (15) | `00000000` | `C6A50000` | the boot path alone -- this is the row `rom/` predicts |
| 4 | `43EEDBB6` | `00000000` | `BC32C82F` | + the status-bar text (loader sub-state `$02`) |
| 5 | `43EEDBB6` | `00000000` | `B547607D` | + the score stripe and the WORLD n-n stripe (sub-state `$03`) |
| 12 | `43EEDBB6` | `49D66442` (360) | `B547607D` | + the first of sub-state `$09`'s eleven column groups |
| 27 | `66D60943` (243) | `5C59EA05` (1440) | `BFE35304` | + the rest of the columns, the palette (`$0A`), the logo (`$0D`), the menu cursor (`$0E`) and the top score (`$0F`) |

The frame-27 BG1 and BG3 figures moved twice more after that. BG3 went
`B547607D` -> `BFE35304` when the Layer 3 cloud columns came forward out
of M4 (the tilemap held `ClearLayer3Tilemap`'s fill before), and BG1 went
`F0BC744F` -> `5C59EA05` when `CODE_0FF368` put the menu cursor on the
screen. Both are the intended change, not drift.

**Both CGRAM rows moved when `LevelLoad.cpp` landed**, because
`LoadLevelID`/`LoadLevelHeader` were stubs before it: `$5C` stayed 0 where
the real header makes it 1, and the palette chain is indexed by it. The
old numbers (one colour until frame 3, then fifteen; 244 from frame 12)
were measured against those stubs and are not a baseline to hold to.

Each jump is one loader sub-state's stripe reaching VRAM on the
following frame's VBlank, so the frame a window changes on identifies
which sub-state wrote it.

**The expected column is derived from `rom/`, not from a past run**, so
this gate checks itself. The sum is `sum = sum*31 + word` over
little-endian words; re-derive all four with:

```
py -3.13 -c "
rom=open('rom/Super Mario All-Stars (USA).sfc','rb').read()
lorom=lambda a:((a>>16)*0x8000)+(a&0x7FFF)
def s(snes,n):
    o=lorom(snes); v=0
    for i in range(n): v=(v*31+(rom[o+2*i]|rom[o+2*i+1]<<8))&0xFFFFFFFF
    return v
def c(val,n):
    v=0
    for _ in range(n): v=(v*31+val)&0xFFFFFFFF
    return v
print(f'{s(0x108000,0x2000):08X} {s(0x0CF800,0x400):08X} {c(0x28,0x200):08X} {s(0x078000,0x2000):08X}')"
```

All four matched on 2026-09-20, and again on 2026-09-21 after the M0
audit. The first one did not at first: SMBLL's
run spans its copy of the hills-and-trees graphics at `$10A000`, which was
missing from the asset manifest, so the sparse ROM was feeding `$FF` into
VRAM `$2000-$2FFF`. **Any DMA whose length spans more than one manifest
entry needs the whole run mapped** -- SMB1 never hit this because its
equivalent run in bank `$06` is mapped end to end.

### `--map16`: the column pipeline's output (SMBLL M1)

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll --frames 30 --map16
```

Adds a dump of `$0500`, the two-screen metatile buffer `CODE_0DA054`'s
eight-step pipeline fills -- 13 rows of 32 columns, the second screen's
half being the `$D0`-in region `CODE_0DAA8F` maps it to -- followed by one
`PIPE` line of the pipeline's own state (`$FA-$FC`, `$DB`, `$BA`, `$5C`,
`$072C`, `$0725`, `$0726`, `$06A0`, `$071E`, `$071F`, and the six header
fields `$0727`/`$0741`/`$0742`/`$0743`/`$0733`/`$0744`, then `$0750`,
`$074F`, `$0715`, `$0710`).

One `LAYER2 cells=N tiles=N` line comes with it: the two buffers the
Layer 2 chain passes through ($7ED000 cells, $7E2000 tiles), neither of
which is in VRAM, so no checksum window sees them. A run that reports
`cells=0` means `CODE_0F8000` never laid anything down. **`cells=56`
was the symptom of a real bug**: `Layer2.cpp`'s inline-table constants had
been renamed to SMBLL's labels while still holding SMB1's addresses, so
the interpreter read its run tables out of bank $05. The correct figure
for the title screen's area is 483.

It is the direct check on `LevelLoad.cpp`, because the buffer is decodable
from the cartridge by hand. On 2026-09-21 the title screen's background
(SMBLL 1-1, `$0ECC84`) was verified object by object this way:

| ROM bytes | object | expected | in the dump |
| --- | --- | --- | --- |
| `50 31` | the two header bytes | decoration 0, entrance 2, timer 1, ground shape 1, scenery 3, variant 0 | `PIPE` shows `$0741`=0, `$0710`=2, `$0715`=1, `$0727`=1, `$0742`=3, `$0733`=0 |
| (ground shape 1) | `DATA_0DA145[2..3]` = `$00 $18` -> rows 11 and 12 | `$4E` on row 11, `$4F` on row 12 (`CODE_0DA2C5`'s left-edge bump) | R11 all `4E`, R12 all `4F` |
| `0F F6 20` | alternate object `$20>>1` = 16 | rows 6-10 from `DATA_0E89DC`, all of which clamp to 0 in the buffer | R06-R10 empty |
| `13 E4` | a column of stone blocks, X=1, row 3, size 4 | `$62` on rows 3-7 of buffer column 17 | R03-R07 col 17 = `62` |
| `23 24` | a row of bricks, X=2, row 3, size 4 | `$49` on row 3, columns 18-22 | R03 cols 18-22 = `49` |
| `37 07` | a single-block object, X=3, row 7, value 7 | `kBlockTiles[7]` = `$50` at row 7, column 19 | R07 col 19 = `50` |
| `66 61` | a column of stone blocks, X=6, row 6, size 1 | `$62` on rows 6-7 of column 22 | R06/R07 col 22 = `62` |

Buffer column 17 rather than 1 because `CODE_0D9DD5` seeds `$06A0` from
`ComputeRightEdgeScreen`'s low bit, which starts this screen at 16.

This does not replace the Mesen compare M1's gate actually is -- it checks
the decode against the data, not against the console -- but it is what
catches a mis-indexed table or a handler on the wrong dispatch entry, and
it needs nothing but `rom/`.

### `--smbll --raw-dump PREFIX`: the tileset check

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll --frames 40 --raw-dump out
```

Writes `out.vram` (64KB), `out.wram` (both WRAM banks, `$7E0000` +
`$10000` for `$7F0000`) and `out.ppm` (the composited picture). `--hide-bg 1|2|3|4|obj` masks `$212C`/`$212D`
before that render, exactly as it does in the SMB1 modes, so one layer can
be taken out of the picture without touching what the game computed.

The three together are what `LevelGraphics.cpp`'s tileset uploads were
verified with, and the check needs nothing but `rom/`: read the four
parallel tables at `$0FF0E7`/`$0FF119`/`$0FF14B`/`$0FF17D`, and for each
tileset compare `out.vram[vram*2 .. +size]` against
`rom[bank:pointer .. +size]`. On 2026-09-21 the title screen's run came
out as tileset `$02` at VRAM `$2000` (`$2000` bytes from `$10A000`) plus
its `Cave` companion's `$17` at `$3000` (`$1000` bytes from `$09C000`),
both byte-exact, which is what `DATA_0FF0A2[2]` and `$00DB` = `$0E`
predict. The `$0600` animated-tile block at VRAM `$1C00` matches
`$10C000` the same way.

`out.wram` carries the gradient HDMA's own tables: the R/G/B scanline
tables at `$1520`/`$1560`/`$15A0` and the colour bytes at
`$1400`/`$1460`/`$14C0`. Modelling `SMB1_InitializeGradientHDMA`'s two
copy loops from the bank-`$04` tables (`$0483AC`/`$04840E`/`$048470` and
`$0484D2`/`$048512`/`$048552`) reproduces all six exactly for gradient
index 0, which is the one the title screen's Layer 2 side command `$01`
asks for.

`--hide-bg 3` is how the Layer 3 background was found to be missing: with
`BufferLayer3Tilemap` stubbed, BG3 kept its boot fill (tile `$28`
everywhere, from `ClearLayer3Tilemap`) and rendered as a checkerboard over
most of the title screen, with everything correct underneath it. Both it
and `BufferLayer3CloudRows` came forward out of M4 in the unit after.

### `--smbll --world N --level N`: into a level

Without either flag the run stays on the title screen, which is what M0
checked. With them the probe holds Start on the menu's MARIO GAME entry
from frame `--start-frame` (80 by default), the same way the SMB1 modes
press Start on SMB1's own title screen, and the run reaches game mode 1.
The trace's `LOADER` column is `$073C`, the level loader's sub-state, so a
run that stalls says which sub-state it stalled in. `--poke` and `--ram`
work in this mode too, for the same reason they do in the SMB1 modes:
several of SMBLL's leaves are reached only from states the title screen
never enters.

**Check that a sweep over levels is actually sweeping anything.** The
first 32-level sweep of `SetLevelMusic` passed 32 out of 32 and was
worthless: every level loaded as area `$0E`, class 1, because the world
and level never reached the loader. Three separate bugs were hiding under
that uniformity (the SRAM addresses for the selected world/level, a
duplicate `$075C` member, and a stubbed `CODE_0FD051`), and the sweep
reported clean through all of them. The cheap guard is to print the
distribution of whatever the code under test keys on -- here `$00DB` and
`$00BA` -- and look at it before believing the result. Same failure mode
as `--l2check` matching Layer 2 columns by content; see
`docs/SMB1_RENDERING_PLAN.md` §R1.

### The tileset sequence check, per level

Unit 1's tileset check compared one VRAM window against one ROM blob. The
stronger form, which the preview screen made possible, models the *whole*
upload sequence for a level -- the image's own set from `DATA_0E8E7F`,
then whatever arm `DATA_0FF0A2` selects, layered in the order
`CODE_0FF078` performs them -- and compares the result against
`out.vram`. Over 32 levels that is 0 mismatches and five of the seven
companion arms exercised.

The naive form of this check reports two false failures, at 6-3 and 8-4,
because those levels' companion uploads land *inside* the main set's VRAM
range and legitimately overwrite part of it. A check that compares only
the main set sees the overwrite as corruption. Layer the sequence.

### M1's gate: `smbll_m1_probe.lua` + `smbll_m1_compare.py`

The Mesen half is `smbll_m1_probe.lua` in the Mesen scripts folder. Run it
from game select, pick SMBLL, let the title sit a second, press Start on
MARIO GAME and wait for the level. It dumps three screens -- title,
preview, level -- each five frames after its trigger (title: `$0770` = 0,
`$0772` = 3; preview: mode 1, state 1, loader `$073C` = 8, brightness
`$1201` = `$0F`; level: mode 1, state 3), gated on `$7FFF00` = 4 so the
shell's own screens and its attract demo never trip it.

```
py -3.13 Tools\Smb1PlayerProbe\smbll_m1_compare.py "D:\SMAS Disassembly\tools\mesen\log.txt"
```

reruns the port to the same trigger for each screen (reading the world,
level and character out of the log's header line, so a save that starts
somewhere other than 1-1 still lines up) and compares the `$0500` Map16
buffer, all three BG tilemaps as full 16-bit words, all 512 bytes of CGRAM
and a hash of every `$400`-word VRAM block. The trigger arithmetic matches
the Lua's exactly: the probe prints row *i* before frame *i* runs, so the
first row showing the trigger is the Lua's frame *i*-1, and `--frames
i+5` ends on the same frame.

Differences that are expected at M1 are labelled rather than hidden: the
title's four menu-shimmer colours when the two frame counters sit in
different phases, and VRAM words `$1C00-$1FFF`, the animated tiles M4
ports. `--self-test` renders the port's own dumps in the Lua's format and
compares them back -- that proves the parser, the triggers and the hash,
not the port.

`--raw-dump` in `--smbll` mode writes `.smbllram` (low WRAM through
`DebugPeekRam`) and `.cgram` for this; `.wram` reads the bus, which does
not see member-backed addresses such as the `$0500` buffer.

### `stripe_check.py`: any screen built out of stripes

```
py -3.13 Tools\Smb1PlayerProbe\stripe_check.py out.vram 0E9A9F 0E9BA3
```

Decodes stripe images straight out of `rom/` and checks every tile word
reached VRAM. This is the only lasting check on a screen built into the
`$1A02` table, because the table itself is gone by the time a probe run
ends -- the VBlank consumes it and resets the index.

Several addresses are decoded as one run, which is what the copy loops
do: each copy stops **on** its `$FFFF` terminator and the next overwrites
it. So the game-over screen is `0E9A9F 0E9BA3` (Mario, then the logo) or
`0E9B11 0E9BA3` (Luigi), and a preview screen is `0E9C0F` (the sky fill)
plus `$0E9C4D + DATA_0E8DCF[image - 1]`.

**Entries layer, so apply them all before comparing.** The first version
of this checker compared each entry against VRAM on its own and reported
62 words of the 1-1 preview as corrupt -- they were the sky fill, which
the image is legitimately drawn over. Exactly the trap the per-level
tileset check has.

### The Layer 3 model

`ExpandTileBehaviorMap` (`CODE_0E9327`) and the cloud columns
(`CODE_0E92D3`'s tail through `CODE_0E8616`) are checkable end to end with
nothing but `rom/` and an `out.vram`, because the whole chain is
deterministic: expand `DATA_0EB4E7` into the `$7F3000` map, walk 19 columns
of 14 cells through `DATA_0EBB6D`, and every 2x2 cell lands at a known BG3
tilemap address. Transcribing that from the listing independently of
`Source/Games/SMBLL` and comparing gives 1064 words, and they matched on
the first run -- which covers `ExpandTileBehaviorMap`,
`BufferLayer3CloudRows`' page flip, `Layer3ColumnVRAMAddress`,
`BufferLayer3CloudTilemap`'s queue writes **and** the VBlank's vertical DMA
in one check.

### M2's gate: `--smbll --trace` + `smbll_player_probe.lua`

SMB1's M2f physics compare, run on the Lost Levels' 1-1, once per
brother -- Luigi is not a palette swap here (his own jump gravity, and no
doubled acceleration when he turns around).

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll --trace > port_mario.txt
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll --trace --luigi > port_luigi.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py port_mario.txt "D:\SMAS Disassembly\tools\mesen\log.txt"
```

Same anchor (`$0770=1 $0772=3 $000F=08`), same M2f input script and the
same 29 player columns as SMB1's trace -- every one is at the same address
in SMBLL -- so `compare.py` runs unchanged. On the console, set `LUIGI` in
`smbll_player_probe.lua`, pick The Lost Levels at game select, choose
MARIO GAME (or Select once, then LUIGI GAME) on its title menu, and let go.
The Lua refuses to arm if `$0753` does not match `LUIGI`.

The Lua clears every normal-sprite slot each frame (SMB1's M2f-era
`SUPPRESS_SPRITES`), and since M3 Unit 2 gave sprites contact the port side
does the same at the end of each level frame -- otherwise 1-1's Parakoopa
kills the player at t=230 and the compare stops being about physics.
`--live-sprites` turns the port's clearing off. The port reaches the
anchor with a different frame-counter phase than the console will (the
Luigi run is 10 frames later than Mario's on the port alone, from the
extra menu input); `compare.py` rebases `$0009` and prints a `NOTE`, and
1-1 has nothing gated on the phase that the player touches.

**Result, 2026-09-23: IDENTICAL for both brothers** over all 300 frames.

### M3's gate: the same trace with its enemies in it

The counterpart of SMB1's M3h. `smbll_player_probe.lua` now defaults to
`SUPPRESS_SPRITES = false` and appends the six sprite-slot column groups
(exists, ID, status, X hi, X lo, Y for slots 0-5); the port prints the
same 65 columns with `--live-sprites`:

```
build\windows-debug\Debug\Smb1PlayerProbe.exe --smbll --trace --live-sprites > port_live.txt
py -3.13 Tools\Smb1PlayerProbe\compare.py "D:\SMAS Disassembly\tools\mesen\log.txt" port_live.txt
```

The player jumps into 1-1's Parakoopa and dies at t=148. **Result,
2026-09-23: IDENTICAL on hardware**, all 300 frames x 65 columns. Set `SUPPRESS_SPRITES = true` again to rerun
the M2 gate.

### `--smbll --toad`: SMBLL's Toad scenes against the same model

SMBLL's CODE_00D626 is SMB1's CODE_04EE26 relocated byte for byte, so
`toad_model.py` checks both games. `--smbll --toad --world N` stages and
steps SMBLL's copy exactly as `--toad` does SMB1's (the trace header still
reads `smb1_toad_probe`):

```
for w in 1..13, size 1/0:  Smb1PlayerProbe --smbll --toad --world w --frames 400 [--poke 754:00@0]
                           toad_model.py --world w --frames 400 --size s
```

**Result, 2026-09-24: identical**, 13 world indices x both sizes x 400
frames. The staging now puts the pair at Y `$B8` (CODE_03C6C0 /
CODE_0DC56E) and sets `$02` each frame as each game's VBlank does (`$03`
SMB1, `$0F` SMBLL); with the old `$C0` and `$02 = 0`, world 6 landed on
its first frame and its fall clamp -- the one the M4 Unit 5 audit found
reading the wrong `$02` -- was never exercised.

### `smbll_sweep.py`: the sprite-list population sweep

```
py -3.13 Tools\Smb1PlayerProbe\smbll_sweep.py [report.txt]
```

Every world (1-8, 9, A-D) and level, run on the **Release** probe with six
run/jump cadences (star power refreshed every 100 frames), keeping the one
that gets furthest. It checks the port's sprite-list parser against an
independent decode of each level's list from the ROM: the list pointer
the port loaded must be the one the ROM tables give (worlds A-D's
overworld remap included), and every value the parser's index `$0739`
takes must be an entry boundary -- SMB1's M3c parser bug (3 bytes where
the ROM advances 2) lands between entries. The slot IDs seen are listed
next to the list IDs passed for a plausibility read.

Two traps it hit on the way, both about *which* frames to read: the title
screen loads 1-1's list behind itself, so only game-mode-1 frames count
and the level's list is the pointer most of them run on; and the game can
move on by the last frame (a world-9 death goes to world A), so the world
and level come from the frames on that list. Castles are thinly covered --
the script stalls early in several.

**Result, 2026-09-23: 52 levels, 0 problems.**

### M4's gate: `--smbll --replay` + `smbll_ending_probe.lua`

```
Smb1PlayerProbe --smbll --replay log.txt > port.txt
py -3.13 Tools\Smb1PlayerProbe\smbll_replay_compare.py log.txt port.txt
```

A castle's cutscene -- and from 8-4 the whole ending: Peach, the close-up,
PUSH START, the ending's menu moving the file on to world 9 or A -- cannot
be staged faithfully by hand (the walk needs a castle's own geometry), so
the gate replays the cartridge's own starting point instead.
`smbll_ending_probe.lua` (Mesen scripts folder) waits for `$0770 = 2`,
dumps low WRAM `$0000-$1FFF`, the file's save slot and the top score,
then drives the pad itself (Start at PUSH START, then `MENU_CHOICE` in the
ending's menu) and logs rows of cutscene state plus what the four APU
ports read. `--replay` boots the logged level, overwrites low WRAM with
the snapshot, copies the slot and top score into the same SRAM file, and
runs pass by pass with the console's pad and port reads. The comparator
checks each console row (the Lua logs only rows where a key byte changes,
plus every 32nd) against the port's row for that pass, then the final
save slot and top score.

Three details the replay depends on:

- **A row is a pass of the main loop, not a video frame.** The Lua counts
  executions of `CODE_0D817F`'s `STZ $0154` (`$0D8183`) and skips an
  endFrame with no new pass, so a console lag frame does not shift the
  trace. It reports the count as `L lag_frames=N`.
- **The snapshot pass's VBlank.** Mesen's endFrame comes before the NMI,
  so by default the replay runs `DebugRunVBlank()` once after restoring.
  `--replay-no-vblank` skips it (this side's own snapshots are taken after
  `RunFrame`, VBlank included).
- **The APU ports.** The probe has no sound engine, and a port with no
  engine reads back the CPU's own last write -- `CODE_0E81E3`'s "music
  done" wait would never end. The replay installs a provider that returns
  the console's logged values. **Mesen's debug peek of `$2140-$2143`
  always returns 0**, so the Lua hooks the CPU's reads instead (a read
  callback in every bank the code runs from) and logs, per pass, what each
  port returned; a `ports=reads` header tells the replay to feed each value
  to the same pass. `split_reads` counts ports that returned two different
  values within one pass -- 0 so far, so one value per pass is exact.

**Result, 2026-09-24:** 6-4's Toad cutscene, driven through the Mesen
bridge (`smas_bridge.lua`, `ending 0`) from a savestate at the axe, replays
**IDENTICAL** -- all 40 console rows over 910 passes (19 console lag frames
skipped), through the world advance into 7-1, save slot and top score
included, with or without the snapshot pass's VBlank. **8-4** (Peach, the
heart close-up, PUSH START, the ending menu's SAVE moving the file to
world 9) replays **IDENTICAL** too -- 141 console rows over 1637 passes,
the ending's save matching `smbll_save_check.py`'s model -- once the
replay restored `$70000F`: SMBLL's close-up variant is picked by SMB1's
heart-eyes flag, which lives in SRAM outside the slot. The probes now log
the SMAS-global SRAM (`G 700000`, `G 701FE0`) and the replay restores it.
**1-4 with Bowser still alive** (the bridge collapse, `CODE_0DD3BA`)
replays **IDENTICAL** as well: 51 rows over 1208 passes, the collapse
state ending on pass 135 on both sides -- it waits for Bowser to fall off
screen, so that is his fall's timing, though no column follows his slot.

**Self-test**: `--record-replay FILE` (in the `--smbll` boot mode) writes
the Lua's log format from a port run, and replaying it with
`--replay-no-vblank --replay-echo` (`--replay-echo` gives the ports this
side's instant echo, which a per-pass log cannot carry) must reproduce the
run exactly. The staged 1-4 ending -- `--frames 2600 --poke 0EC4:01@340
--poke 0770:02@340 --poke 0772:03@340 --poke 0754:00@340 --script
"0:,1571:S,1575:,1696:D,1699:,1704:S,1708:"` -- replays **2259 of 2259
rows identical**, the save slot and top score included (2026-09-24): low
WRAM is all the state the cutscene needs.

### `smbll_save_check.py`: every save the cartridge makes

```
py -3.13 Tools\Smb1PlayerProbe\smbll_save_check.py log.txt
py -3.13 Tools\Smb1PlayerProbe\smbll_save_check.py --selftest
```

`smbll_save_probe.lua` hooks `SMBLL_SaveGame_Main` (`$0090AC`) itself, so
it sees every caller -- the pause menu's SAVE and END, the game-over
screen's two saves and the ending's -- and logs the routine's inputs at
entry and the slot and top score a frame later. The checker recomputes
each from a model transcribed from the listing (not from `Pause.cpp`):
the keep-or-move comparison, the negative-lives 4, the 16-bit
two's-complement checksum and the six-digit top-score chain.

## The Layer 2 model (`l2_model.py`)

SMB1's Layer 2 background goes through five links:

```
level data -> interpreter (CODE_058000) -> cell map ($7ED000)
           -> Map16 table ($7E2000) -> BG2 tilemap -> VRAM
```

`--l2check` only covers **Map16 -> tilemap**. A wrong cell map produces a
tilemap that matches it perfectly and passes, so `--l2check` reporting zero
failures says nothing about the first two links. That gap hid a real bug:
`CODE_058E85` was laying down a drifting quad per column, punching holes
through every level's background, while `--l2check` reported a clean frame.

`l2_model.py` covers the front of the chain. Rather than transcribing the
interpreter's ~50 object handlers into Python -- which risks repeating
whatever misreading is being hunted -- it runs a small 65816 interpreter
over the **cartridge's own bytes**, entering at `$058000` with the few game
variables the routine reads seeded, and stops when the terminator writes
`$FFFF`. The only thing transcribed is the CPU, and an unimplemented opcode
raises rather than quietly producing plausible cells.

```
# one area, printed
py -3.13 l2_model.py <rom.sfc> --area 01 --level-type 0

# one area against a capture or a --raw-dump
py -3.13 l2_model.py <rom.sfc> --area 01 --level-type 0 --compare capture.wram

# every dump in a directory
py -3.13 l2_model.py <rom.sfc> --sweep <dir>
```

To regenerate the sweep's inputs:

```
for w in 1 2 3 4 5 6 7 8; do for l in 1 2 3 4; do
  Smb1PlayerProbe --world $w --level $l --gfx vram --at 40 --raw-dump <dir>/w${w}l${l}
done; done
```

Each set needs `.wram` (the cell map, at offset `$D000`) and `.smb1ram`
(the area at `$00DB` and the level type at `$005C`). **`.smb1ram` is the one
to read game state from** -- `.wram` goes through the bus, and SMB1 splits
its RAM between the bus and C++ members, so every member-backed address in
`.wram` is garbage.

Current state: **32 dumps, 27 distinct (area, level type) combinations, 0
differing.** The same sweep against the pre-fix build reports 238 differing
cells for 2-2 alone, so the check has a demonstrated positive control.

`l2_stream.py` is the companion: it decodes an area's command stream from
the cartridge and says which handler each command reaches, which is how a
failing area gets narrowed to one routine. Object ids `$10`+ all go to
`CODE_058E85` regardless of area; only `$00-$0F` use the per-area table.
