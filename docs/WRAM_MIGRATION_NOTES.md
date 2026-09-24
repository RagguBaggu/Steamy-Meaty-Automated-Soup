# WRAM migration: working notes

Hand-off notes between the SMB1 session and the SMBLL session for
[WRAM_MIGRATION_PLAN.md](WRAM_MIGRATION_PLAN.md). Each session writes only
its own section; append rather than edit the other's. Newest entries at
the bottom of each section.

## Status

| Phase | SMB1 | SMBLL |
| --- | --- | --- |
| 0.1 gate script + baselines | done, 154 runs | inputs delivered |
| 0.2 `Bus::Wram()` | done | -- |
| 0.3 `WramView.h` | done | reviewed: OK |
| 0.4 `wram_` members | done, gate identical | done (by SMB1 session) |
| mechanical checker | -- | done (`Tools/SmbllAlign/wram_check.py`) |
| 1 `$0008-$00FF` | done: 41 members, gate identical, check OK | done: 40 members, check OK, gate identical bar `smb1.demo` (SMB3 WIP, see notes) |
| 2 `$0000-$0007` | done (3267b71): gate identical bar the raw scratch column, by design; re-baselined | done: 10 hand-converted views, check OK; 94 SMBLL runs identical with --ignore-scratch |
| 3 `$0100-$07FF` | done (651e9c2): 172 members, gate identical | done: 161 converted + `$07C7` by hand; only `$07C7`'s debug view moved (logged) |
| 4 `$0800-$1FFF` | done (07db1a9): 136 members, gate identical; all 349 converted | done: 122 converted + six `$16xx` by hand; all 323 converted; only `$160C`/`$1606`'s debug view moved (logged) |
| 5 registry out | done for both games (30ce171): gate identical, 0 registered | reviewed: check + selftest OK, names up to date, SMBLL gate 94/94 identical, comments accurate |
| 6 documents | CLAUDE.md (7c8b326), probe README, memory notes | audit log entries |

## Split of work (agreed 2026-09-24)

- **SMB1 session:** `wram_gate.py`, the baselines
  (`Tools/Smb1PlayerProbe/wram_baseline/`, gitignored: `inputs/` and
  `out/`), `Bus::Wram()`, `Source/Games/Common/WramView.h`, the `wram_`
  members and the converter script.
- **SMBLL session:** the independent mechanical checker, the registry
  snapshot, the SMBLL gate inputs and argument lines, and a read-only
  survey of SMBLL's hazards ahead of Phases 2-4. No SMBLL code edits until
  the SMB1 session says "baseline captured".

## SMBLL session

### The mechanical checker (2026-09-24)

`Tools/SmbllAlign/wram_check.py`, written independently of the converter.

- `snapshot` has already been run. It read both games' `RamMap.cpp` and
  `Game.h` **at 4b8d1f6** (through `git show`, not the working tree) into
  `Tools/SmbllAlign/wram_registry.json`: 349 SMB1 and 323 SMBLL members,
  with address, size and label. Do not re-run it after the conversion
  starts, because the snapshot is the reference.
- `check` compares the working tree against the snapshot. Each member must
  be one of two things:
  - still registered at its old address, which counts as pending;
  - a view at its old address and size, with the old label in its
    trailing comment and no leftover `Reg` line.

  It also fails on any of these:
  - a new view not in `EXPECTED_NEW`;
  - two views sharing a byte that aren't in `ALIASES`;
  - a member that went back to being a plain value.

  Exit 1 on any problem. Run it after every conversion step.
- `selftest` converts `Game.h` in memory into the plan's view syntax and
  plants six kinds of mistakes: an address off by one, a lost label, a
  shortened array, a member reverted to a plain value, a member both a
  view and still registered, and a stray view. All are caught in both
  games, and the clean conversion passes.
- **The view syntax it parses** is the plan's table, one declaration per
  line:
  - `uint8_t& name_ = wram_[0xADDR];`
  - `Le16 name_{wram_ + 0xADDR};` and `Le24 name_{wram_ + 0xADDR};`
  - `WramArray<N> name_{wram_ + 0xADDR};`

  Each is followed by `// Label`. If the converter emits anything else,
  tell me and I'll widen `VIEW_RE`.
- **Label check:** every registry name either resolves in
  `RAM_Map_<game>.asm` (SMB1's map is the fallback for SMBLL) to the
  registered address, or is a `$xxxx`/`$xxxx-$yyyy` name that matches.
  - SMB1: 337 of 349 pass and 12 are not RAM-map labels.
  - SMBLL: 317 of 323 pass and 6 are not.
  - Neither game has a mismatch. The old registry's addresses are right,
    so any address error after the migration is the conversion's own.
- `EXPECTED_NEW` holds the views the registry never had. For SMBLL that
  is `scratch00_`-`07_`, `layer2Column00_`/`01_`, and hazard 3's seven
  members. The seven addresses were checked against SMB1's
  registrations of the same members.

### SMBLL gate lines (sent to the SMB1 session)

`P` is the probe and `I` is `wram_baseline/inputs/`.

- `P --smbll --trace`, `--trace --luigi` and `--trace --live-sprites`.
- `P --smbll --replay I/ending64b.txt`, `I/ending84_run.txt` and
  `I/ending14_run.txt`. The `_run` files **are** the console logs.
  `ending84.txt`/`ending14.txt` are appended multi-run bridge logs; don't
  use them.
- 26 Toad runs: `P --smbll --toad --world 1..13 --frames 400`, each also
  with `--poke 754:00@0`.
- `P --smbll --frames 3`, `P --smbll --frames 30 --map16` and
  `P --smbll --world 1 --level 1 --frames 301`.
- `SMAS_PROBE=P smbll_m1_compare.py I/log_probe_m1.txt`, capturing all of
  its output.
- `SMAS_PROBE=P smbll_sweep.py`. `SMAS_PROBE` is new; both scripts
  hard-coded a preset.
- `smbll_save_check.py` runs no port code, so it can't catch a
  regression.
- **Outputs that read the bus will change by design:** `--raw-dump`'s
  `.wram` file, and any bus dump. `.smbllram` goes through `DebugPeekRam`
  and has to stay identical.

### SMBLL hazard survey (read-only, at 4b8d1f6)

**Hazard 1: `$0000-$0007`.** The port writes bus `$0000` directly in
three places: the two DMA-fill sites in `Game.cpp:175-182` and
`GameModes.cpp:715-722`, and the palette fill in
`LevelGraphics.cpp:388-403`. Each stages the fill byte at `$0000`, DMAs
it, then writes `$00`. That matches the ROM's `STA $00` / DMA, so after
Phase 2 `scratch00_` will hold what the ROM leaves there.

Two `WriteRam(0x0000, …)` sites also bypass `scratch00_` today:
- `Player.cpp:169`, the controller remap, which leaves press2's A/X bits;
- `Wind.cpp:80`, the wind mask (`STY $0000`).

`ClearRAMPages` wipes page 0 in full and does reach the bus bytes, but
it misses the unregistered `scratch00_`-`07_` members. So any routine
that reads `$00-$07` before writing it can change after Phase 2. That is
a finding to prove against the listing, not a regression. No probe
column reads `$00-$07`, so the traces can only move indirectly.

**Hazard 2: members in `$0000-$000F` and `$0100-$01FF`.** There are 11:
- `$0009-$000F`: frame counter, pad bytes, `$000E`, player state;
- `$0109`, `$010B`, `$010D`;
- `$0145-$014A`, the add-to-score buffer.

`$0009` is set by `Init` (`STA $09` = `$81`). Check the rest against the
reset if a diff lands there.

No registered member in either game has a nonzero default initializer, so
dropping the initializers loses nothing.

**Hazard 3: the seven unregistered members.**
- **`$07C7`** is the RNG's scratch. `AdvanceRNG` writes it before reading
  it every frame, so nothing observable changes. Today
  `DebugPeekRam(0x07C7)` reads a bus byte the port never writes, so
  `.smbllram` shows a stale `$07C7` until Phase 3.
- **`$1604-$160F`** are the sound shadows and retry counters. `Init` sets
  them, and `GameMode08`'s `$0200-$1FFF` wipe zeroes them first, so they
  start the same either way.
- **The one real exposure is `--replay`.** Its low-WRAM restore pokes
  `$1604-$160F` through `DebugPokeRam`. Today those pokes land on the bus
  and the members keep the port's values. After Phase 4 the shadows take
  the console's values, which is more faithful. They only affect which
  port writes are retried. The replay rows print `$1600-$1603` and
  `$1680`, all already registered, so a diff is unlikely but possible. If
  one appears in Phase 4, this is the cause.

**Hazard 5: 16-bit reads across a member boundary.** Not surveyed yet;
the traces will show it.

**Hazard 6: by-reference parameters.** SMBLL has none to fix. Every
argument passed to these functions is a local:
- `StoreSaveByte`, `L2NextCell`, `BufferGameOverPaletteRows`,
  `EmitShellSpinTilePair`.

There are also no `auto x = member_;` copies, no address-of on a
multi-byte member, and no `std::array` calls outside the planned
`WramArray` API (`at`/`front`/`back`/`swap`, array `==`).

### Phase 0 review (2026-09-24)

No problems found.
- `WramView.h`: copy construction is deleted and copy assignment copies
  the value; the compound operators cover every use.
- `wram_` comes before every data member in SMBLL's `Game.h`, and the
  constructor initializes it first.
- `using Common::...` at namespace scope is fine.
- The SMB1 session's two traps (printf varargs, and `sizeof`/`memcpy` on
  a view) don't occur in SMBLL. The one `fprintf` in `Layer2.cpp` passes
  8-bit references, which decay to values.
- `Le24` masks to 24 bits. None of SMBLL's five 24-bit members do
  wrapping arithmetic that would reach bit 24.

### Phase 1 (2026-09-24)

`wram_convert.py --game SMBLL --range 0008-00FF` converted 40 members.
- It built with no hand edits, and `wram_check.py check` is OK.
- The gate was run from a scratch git worktree: HEAD, plus the probe from
  HEAD, plus the SMB3 session's uncommitted shell files as they stood
  then. All 153 runs other than `smb1.demo` were identical, SMB1's and
  every `smbll.*` included.
- **`smb1.demo` differs at frame 11414, and it isn't this change.** At
  that frame the shell launches game `$08`, where the baseline returned
  to the title. That's the SMB3 session's uncommitted `Cartridge.cpp`,
  which now runs SMB3's attract demo instead of bouncing. `smbll.demo`,
  which covers the loop through SMBLL's own demo, is identical.
- That run's baseline is stale until the next re-capture, which picks up
  the SMB3 shell as it is by then.
- **Lesson:** the baseline depends on the other sessions' uncommitted
  shell work. Before re-capturing, note which of those files are dirty,
  or the demo runs will move for reasons outside this migration.

## SMB1 session

### Phase 0 (2026-09-24)

- **The gate:** `py -3.13 Tools/Smb1PlayerProbe/wram_gate.py`. Pass
  `--capture` to record, `--only smb1,smbll.trace` to run a subset, and
  `--jobs N` to set parallelism. It runs 154 runs in about 105 s.
  - Every probe run gets the new **`--state-digest`**. After every frame
    it prints a `D` line: FNV-1a of low WRAM `$0000-$1FFF` per `$100`
    page (through the active game's `DebugPeekRam`), then VRAM per 4 KB,
    CGRAM and OAM. The A/B therefore covers the whole state, not only
    the printed columns. A `DIFFERS` on a `D` line names the pages that
    moved.
  - Frozen inputs: `wram_baseline/save/` (a copy of `Save/`, passed as
    `--save`, and as `SMAS_SAVE` to the two Python checkers) and
    `wram_baseline/inputs/`.
  - Runs beyond the audit list:
    - `smb1.level.W-L` and `smbll.level.wN-L`: every level, 1500 frames,
      a run/jump script and star pokes;
    - `smbll.demo`: the shell's attract loop up to SMB2U's demo;
    - `smb1.demo`: the whole loop, 20000 frames. SMB2U's and SMB3's code
      is still moving under the other sessions, so it is compared only
      on `D` lines where the game is `$02`/`$04` (`FILTERED` in the
      script).
  - Probe binary: `build/wram-release/Release/Smb1PlayerProbe.exe`, a
    private Release dir so other sessions' rebuilds can't swap it
    mid-run. Configure it once with the windows-release preset's
    toolchain and `-DVCPKG_INSTALLED_DIR=build/windows-release/vcpkg_installed`,
    then `cmake --build build/wram-release --config Release --target Smb1PlayerProbe`.
  - Baseline captured at 4b8d1f6 plus the probe flag; a second pass was
    0 differ.
- **`Bus::Wram()`** returns `uint8_t*`, index 0 = `$7E:0000`.
- **`Source/Games/Common/WramView.h`:**
  - `Le16`/`Le24` read and write byte by byte. They provide
    `+= -= |= &= ^= <<= >>=` and `++`/`--` (the postfix forms return the
    old value), `lo()`/`hi()`, and `bank()` on `Le24`. Copy construction
    is deleted; copy assignment copies the value.
  - `WramArray<N>` provides `[]`, `size()`, `data()`, `begin()`/`end()`
    and `fill()`.
  - `Game.h` pulls them in with `using Common::Le16;` (and the others) at
    namespace scope.
- **`wram_`** is `uint8_t* const`, declared right after `irq_` and
  initialized in `Game.cpp`'s constructor (`Bus` is only
  forward-declared in `Game.h`). Every view is declared after it.

### The converter

`py -3.13 Tools/SmbllAlign/wram_convert.py --game SMB1|SMBLL --range FIRST-LAST [--dry-run]`,
with the range in hex, inclusive.

- For every `Reg*` line whose bytes lie wholly in the range, it rewrites
  the member's declaration in place to the checker's view syntax and
  deletes the `Reg` line.
- The comment becomes `// <Reg name> -- <old comment>`. The name is
  dropped when the old comment already contains it.
- It refuses and changes nothing if a member straddles the range, is
  registered twice, or has an unrecognised declaration or a type that
  doesn't match its `Reg` form.
- A `--dry-run` over `0000-1FFF` recognises all 349 SMB1 and 323 SMBLL
  members.

Per step: convert, build `build/wram-release`, run `wram_check.py check
--game X`, then run `wram_gate.py`.

### Phase 1, SMB1 (2026-09-24)

41 members in `$0008-$00FF` became views. The build was clean with no
source edits: no by-ref parameters, `auto` copies or `sizeof` in range.
`wram_check.py`: OK, 41 converted. **Gate: 154/154 identical.** The
compiler cannot see two traps, so check both by hand in later phases:
- a view passed through printf varargs (the debug `fprintf`s);
- `sizeof` or `memcpy` on a member.

In `$0008-$00FF` all of those are 8-bit or unrelated.

### The gate, second shape (2026-09-24)

- **Pinned build.** The first baseline had captured the SMB3 session's
  uncommitted shell work, so `smb1.demo` drifted as that work moved.
  `wram_gate.py` now builds its probe in a git worktree at the commit in
  `wram_baseline/PIN`, and overlays only the migration's paths from the
  working tree. `--capture` pins HEAD. Re-capture only at a committed
  state, and tell the other session first.
- **`--overlay smb1|smbll`** (c04b751). Each game gets its own worktree,
  build dir and `current-<game>/` output, with the other game taken from
  the PIN. Two sessions can then convert and gate at once. The default
  `all` is for `--capture`.
- **The `D` line has 55 fields** since 8c94c31. `$0000-$0007` come raw
  right after the game byte, and page 0's hash starts at `$0008`. Use
  `--ignore-scratch` for Phase 2, where that column moves by design.
- **Baselines so far:**
  - `out_v1_dirtyshell`: the first capture, old format;
  - `out_v2_pin55a705c`: both games' Phase 1;
  - `out`: PIN 3267b71, SMB1 Phase 2.

  Each re-capture was checked against the one before: the non-digest
  output was identical, and v2 to v3 was identical outside the scratch
  column.

### Phases 2-4, SMB1 (2026-09-24)

- **Phase 2** (3267b71): converted by hand. Findings and the one scratch
  gap are in `SMB1_AUDIT_LOG.md`, under "WRAM migration Phase 2". A
  background survey of every read-before-write of `$00-$07` predicted no
  behaviour change, and the gate agreed.
  - The raw scratch column moved in exactly the 60 SMB1 runs. It had been
    showing the bus's DMA-fill staging.
  - `playerRelativeCarry_` joined `exitToShellRequested_` under
    `// --- port state, not WRAM ---`.
- **Phase 3** (651e9c2): 172 members, converter only.
- **Phase 4** (07db1a9): 136 members.
  - `WramView.h` gained `WramArray::operator=(std::initializer_list)`,
    which works like `std::array`'s: the listed bytes, the rest zeroed.
    It was for `fixedColorDataMirror_ = {0x20, 0x40, 0x80};`, and SMBLL
    probably has the same line.
- **No wide view reaches a printf vararg, sizeof, memcpy or memset.**
  Checked by grep on each phase's new `Le16`/`Le24`/`WramArray` names,
  including the multi-line debug `fprintf`s.
- **Every phase gated identical.** None of the four hazards produced a
  difference in SMB1. Phase 5 (registry out) waits for SMBLL's Phase 4.

### Phases 5-6 (2026-09-24)

- **Phase 5** (30ce171), both games:
  - `ReadRam`/`WriteRam`/`DebugPeekRam`/`DebugPokeRam` are bus accesses.
    `WipeWRAM` fills `wram_` (`$0000-$1FFF`).
  - `ramMap_`, the `Reg*` helpers and `RegisterRamMap` are deleted.
  - `RamVar` is `{address, size, name}`, and `static RamMap()` returns a
    table generated by `Tools/SmbllAlign/wram_names.py` from `Game.h`'s
    views. **Rerun it after adding a view**; `--check` flags a stale table.
  - `main.cpp`'s RAM panel reads through `DebugPeekRam`, and its two
    "bus vs members" comments are rewritten.
  - Gate: 154/154 identical at PIN 1bd8b69. wram_check: 0 registered in
    both games.
  - SMASPort was built in the gate worktree, because the working tree's
    build was broken by the SMB3 session's in-progress work at the time.
- **Phase 6:**
  - `CLAUDE.md` has a "keep their RAM in bus WRAM" paragraph in the
    layout section (7c8b326).
  - The probe README documents `--state-digest` and the gate (6e73614).
  - The memory notes `smb2u-ram-in-bus-wram`, `wram-migration` and
    `smas-smb1-m2-level-engine`'s harness gotcha are updated.
- **Still open, optional:** re-running the Mesen compares on hardware
  with the user, through the bridge. The plan does not gate on it.
