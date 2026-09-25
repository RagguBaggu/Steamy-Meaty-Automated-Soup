# Smb3Probe: the SMB3 port's headless check

SMB3's own instrument (`docs/SMB3_PORT_PLAN.md`, P0.4), kept apart from
`Tools/Smb1PlayerProbe` (SMB1/SMBLL's) and `Tools/Smb2uProbe` (SMB2U's).
Run everything from the repo root, since `Assets/` and `rom/` resolve
relative to it. Nothing reads `Save/`, so every run starts from fresh SRAM.

```
Smb3Probe --check                      # the P0-M3 gate; exit code 1 on a failure
Smb3Probe --demo3                      # the attract cycle's SMB3 demo, both ways out
Smb3Probe --oracle-dump D              # VBlank/IRQ/decompressor states for oracle_check.py
Smb3Probe --oracle-title D             # title-screen routine states (M1)
Smb3Probe --oracle-map D               # the map load's routine states (M2)
Smb3Probe --oracle-levels D [--load-phase] [--hook-bg] [--tileset T] [--level ADDR:T]
                                       # the level loader / whole level load (M3)
Smb3Probe --oracle-bg D --from LEVELSWEEP          # the Layer 2 background buffer (M3)
Smb3Probe --oracle-setup D --from-levels LEVELSWEEP --from-bg BGSWEEP
                                       # the level entry's register-level leaves (M3)
Smb3Probe --oracle-loop D --from LOADSWEEP         # the level loop's leaves (M3)
Smb3Probe --oracle-replay D            # the port's routine on states another tool wrote (M4)
py -3.13 Tools/Smb3Probe/player_trajectory.py D --from LOADSWEEP [...]
                                       # the cartridge's player, frame by frame (M4)
py -3.13 Tools/Smb3Probe/player_targets.py D --from LOADSWEEP
                                       # ... at every enterable pipe and throw block (M4)
py -3.13 Tools/Smb3Probe/oracle_check.py D [--prime]
Smb3Probe --trace [SCRIPT] [--frames N] [--cols A,B,...]
                                       # M4's physics trace; trace_compare.py vs Mesen
Smb3Probe [--shell] [--skip-title] [--frames N] [--render] [--shot N]
          [--shot-dir D] [--ram A:LEN] [--poke A:V@F] [--press F:BTN] [-v]
          [--force-level L:S:T] [--dump F:DIR] [--hide M] [--bgconfig F] [--regs F]
```

The option reference is the comment at the top of `main.cpp`. Quote any
`--press` that uses `<` or `>` (the d-pad), because the shell reads them as
redirects.

## The oracle check

`--oracle-dump` starts SMB3 through the shell's menus and maps the whole
cartridge from `rom/`, so both sides read the same bytes. It then writes:

- **`decomp_XXXXXX.bin`**: the port's decompression of each of the game's
  nine compressed sources (eight tilemaps in bank `$3C`, and Battle Mode's
  Layer 2 at `$25FE00`).
- **`vb_*/`**: 40 staged states, each run through the port's VBlank or
  IRQ routine. Each directory holds WRAM, VRAM, CGRAM and OAM before and
  after, what the oracle can't know (the APU ports, the joypads, the DMA
  registers, SRAM), and the port's ordered list of CPU register writes
  (`Game::DebugTraceRegisterWrites`).

`oracle_check.py` runs the **cartridge's own code** from each state on
`Tools/Smb2uIndex/cpu65816.py`, the SMB2U port's 65816 interpreter,
imported read-only. It requires:

- the same WRAM, VRAM, CGRAM and OAM after;
- the same register writes in the same order;
- for the decompressor, the same output and the same final source pointer.

It also checks the decompressor against an independent Python model of the
compression format.

`--oracle-title` does the same for single routines. It samples a real
title run at the states each routine sees; each sample is dumped, run
through `Game::DebugCallRoutine`, dumped again, and WRAM is put back. Those
are the `rt_*/` directories, run on the cartridge side as main code
(DB = `$21`). A new milestone adds its routines to `DebugCallRoutine` and
its samplers to `TitleSamplers()`'s successor.

`--oracle-map` covers the map load (M2). The whole load runs inside one
fiber resume, so it cannot be sampled at frame boundaries. The probe drives
the title into world 1's map instead, then calls each routine from the map
loop's state with a staged variation on top: another world, tileset,
cleared level, card, score or timer. The samples include the whole load,
from `CODE_2080E5` and from `CODE_208251`, for all eight worlds. Their
`kind.txt` names two hooks, `CODE_20843B` and `CODE_208452`, where the
cartridge side returns. A routine that takes the accumulator has an `A=xx`
token in its `kind.txt`.

**The level sweeps (M3).** `--oracle-levels` stages every map panel's
level for worlds 1-8, and every sublevel their headers lead to, as the
map's exit leaves RAM (211 states; world 3's panel #41, a dead table entry
the cartridge itself cannot load, is left out). It runs the loader
(`$209C00`), or with `--load-phase` the whole load from `CODE_208753` up to
the iris, which the cartridge side ends at `CODE_208A75`/`CODE_208BD5`
through hooks. `--hook-bg` replaces the background buffer with an immediate
RTL on both sides; that sweep's cached results are the states `--oracle-bg`
starts from. The register-level units' states say `exact` in their
`kind.txt`, so `$03` is compared too. A state whose port run reaches an
untranslated routine (or, under `DebugCallRoutine`, a blocking stub) names
it in `untranslated.txt` and is reported as SKIP.

`oracle_check.py` caches the cartridge's side in each state directory
(`cart_*`) under a hash of the state, the ROM, the interpreter and
`CACHE_VERSION`, so a rerun only compares; `--prime` fills the cache for
skipped states too. It runs states in parallel processes. Its Oracle
models the CPU's multiply/divide unit (`$4202-$4206`, `$4214-$4217`), which
the interpreter leaves out.

### The player (M4)

The player can't be checked from states the port produces, because a
standing start exercises almost none of him. So the cartridge produces
them:

- **`player_trajectory.py OUT --from LOADSWEEP`** runs the cartridge's
  player frame by frame on the oracle, starting from each level's state
  after the load (a `--load-phase` sweep's `cart_*`). Each frame runs the
  joypad poll with the script's buttons, `GetRand`, the frame counter, the
  OAM reset and `CODE_23BFA7`. Every `--every`-th frame is written as
  `rt_player_*` with the cartridge's result already cached. There are five
  control scripts, plus `--powers` (0-6, or 8 for the P-wing). `--scatter N`
  drops the player at random spots with random controls and star power
  instead. `--hold B` holds one input from just above the ground (D for
  pipes, U for doors and vines, RY/LY for throw blocks). `--shoe 1` puts
  him in the Kuribo's shoe.
- **`player_targets.py`** asks the cartridge's own tile reader
  (`CODE_209FA5`) for every enterable pipe top, side pipe, vine and throw
  block, then puts the player on each with the input it needs. It keeps
  every frame, because these are one-frame events.
- **`Smb3Probe --oracle-replay OUT`** loads each `pre_*` into the rig (WRAM
  on the bus, VRAM/CGRAM/OAM through their ports, SRAM from `io.bin`), runs
  the port's routine from `kind.txt`, and writes `post_*`, `trace.txt` and
  `untranslated.txt`. `kind.txt` also takes `X=xx` and `Y=xx` for entry
  registers, so any `LevelEngine` routine can be checked on its own.
- A state set is large (about 400 KB a frame). Give each checker its own
  hard-linked copy (`cp -al SET COPY`: instant and no disk) rather than
  writing into a shared one.

Measure what a set covers before trusting it. Subclass the oracle's
`step()` to record routine entries, and count over **every** frame: a block
bump is a one-frame event, and a sampled count reported it unreached.

**`--trace`** is M4's gate, M2f's shape. It enters 1-1 as the map's exit
leaves it and starts at t = 0, the engine's first frame (`$B9` goes
nonzero). It then prints a scripted pad's frames as HDR / rows / TRACE
COMPLETE, one row of player RAM per frame. `smb3_player_probe.lua` (in the
disassembly checkout's `tools/mesen`) prints the same rows on the
cartridge, with the normal sprites cleared each frame. `trace_compare.py
port.txt log.txt` diffs them. Run the port with `--fc HH`, the Mesen log's
t = 0 frame counter plus one: the counter's phase feeds the acceleration.
The port feeds each pad a frame early (the console polls before the main
code, the port after), so `$0017`/`$0018` are one frame apart by design and
left out of the diff. Passed 2026-09-25: 300 frames IDENTICAL (`--fc C0`).

M5's gate is the same trace with the sprites live: `--sprite-cols` adds the
eight sprite slots (status, ID, X, Y, speeds), and `--seed-from LOG` takes
the frame counter and the ten RNG bytes from the Lua's `SEED` line (the
sprites read the RNG) in place of `--fc`. `--suppress-sprites` reproduces
M4's enemy-free run. `--shot N` also dumps the frame's WRAM, VRAM, CGRAM
and OAM to `<shot-dir>/smb3_trace_N/`. Passed 2026-09-25: 300 frames x 94
columns IDENTICAL, M4's run still IDENTICAL on the M5 tree.

`player_trajectory.py --sprites 1 --sample all` runs the whole loop body
(the player, the four sprite passes, the scroll sprites, the drawing) and
writes each sampled frame once per call, as
`rt_frame_<level>_<script>_p<power>_<frame>_<call>`.

Last run (2026-09-25):
- 9 of 9 decompressions identical;
- 40 of 40 VBlank/IRQ states identical;
- 233 of 233 title-routine states identical;
- 148 of 148 map states identical;
- 211 of 211 level loads (`--oracle-levels`), 211 of 211 whole level loads
  (`--load-phase`), 201 of 201 background buffers, 805 of 805 level-entry
  leaves and 844 of 844 level-loop leaves identical.
- the player (M4): 314,260 frames identical -- the dev set 12,760, random
  drops 60,768, held inputs 162,048, the Kuribo's shoe 30,384, the pipe
  and throw-block targets 47,104, the exit's swaps 780 and the return to
  the map 416.

A planted one-bit VRAM difference and a changed register value were both
caught.

Things to know when adding states:

- **`Soup::DMA`'s `$43x0`-`$43x4` are write-only** (they read back 0), so
  the oracle is seeded with zeros for them. Stage only states where every
  DMA that fires has been fully set by the code under test.
- **The oracle has no HBlank.** `$4212` reads `$40`, so every
  `BIT $4212 / BVC -` falls through. That matches the port when
  `HandleIRQ` is called outside a rendered frame, where
  `Soup::IRQ::WaitForHBlank()` does nothing. What the waits do *across
  scanlines* is `--check`'s job (the status bar's two blanked lines).
- **The oracle's stack lives at `$01xx`**, so WRAM `$01C0`-`$01FF` is not
  compared.
- **The pokes accumulate.** Each state is staged on top of the previous
  one's result.
- **`$03` is not compared in routine states.** `SMB3_ExecutePtr` saves the
  caller's Y there, and the port does not carry registers between routines.
  `$00`-`$02` (the jump target and its bank) are compared, and the port
  writes them.
