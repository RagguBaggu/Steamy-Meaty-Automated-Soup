# WRAM migration: SMB1 and SMBLL onto real WRAM

Plan written 2026-09-24, for the SMB1 and SMBLL sessions to carry out
together. **Done the same day, Phases 0-6** (462b504 through 3a01f4a):
every step gated byte-identical. The working record is
[WRAM_MIGRATION_NOTES.md](WRAM_MIGRATION_NOTES.md). The gate took a
different shape from the one below: it builds from a pinned worktree,
uses `--overlay`, and has a 55-field digest (see the notes' "The gate,
second shape"). The plan is kept as written.

## The decision

SMB1 and SMBLL keep game RAM in about 350 C++ members per game. Each
member is registered by hand to its address in `RamMap.cpp`, and every
byte without a member lives in `Soup::Bus` WRAM. SMB2U and SMB3 keep all
of it in bus WRAM at the real address. After this migration **every byte
of SMB1's and SMBLL's RAM lives in bus WRAM**, so all four games use the
same model: WRAM is the game's state, and nothing else is.

The reasons, in the order they have cost us:

- **Two homes per byte is a bug class of its own.** SMBLL M1's registry
  bugs: the graphics-upload mirrors registered at SMB1's label names
  instead of the addresses, two members for `$075C` with one registered,
  and `ClearRAMPages` wiping the bus while every member kept its value
  (before `RamMap.cpp` existed). SMB1 had the same shape in §R7.5.
- **The ROM depends on adjacency, and members do not have it.** Over-reads
  into the next table, and 16-bit loads under `REP #$20` that take the
  next label's byte, recur in both audit logs. With real WRAM they are
  faithful without any special handling.
- **Every tool has to translate.** Mesen dumps, `--replay`'s low-WRAM
  restore, `--poke` and the debug panel all go through the registry.
  Afterwards they are plain reads and writes.
- **The post-vanilla work needs it.** Cross-game levels need a game's state
  to be suspendable, and guest players and enemies need a game's code to
  run against memory other than the live bus. Archipelago items are
  writes to known addresses. See `docs/POST_VANILLA_ROADMAP.md`.

**What is kept:** the call sites. SMB1 and SMBLL together reference their
members about 7,700 times, and `playerXSpeed_ += 2` stays exactly as it is.
Only the declaration changes, from a value to a view onto WRAM. Rewriting
the call sites in SMB2U's `R8`/`W8` style was considered and rejected: it
is a large diff for no gain in faithfulness.

## Where things stand

| | SMB1 | SMBLL |
| --- | --- | --- |
| members registered in `RamMap.cpp` | 349 | 323 |
| member declarations in `Game.h` | 361 | 343 |
| references to registered members | ~3,970 | ~3,740 |
| `ReadRam`/`WriteRam` call sites | 701 | 793 |

How the registry works now (`Source/Games/SMB1/RamMap.cpp`; SMBLL's is the
same):

- `Reg`/`Reg16`/`Reg24`/`Reg<N>` push a `RamVar{address, size, data*, name}`
  into `ramMap_`, from `RegisterRamMap()` in the constructor.
- `ReadRam`/`WriteRam` search `ramMap_` linearly and fall back to `bus_`.
- `WipeWRAM(begin, end)` zeroes the member bytes in range, then the bus
  bytes.
- `DebugPeekRam`/`DebugPokeRam` are `ReadRam`/`WriteRam`.

Consumers outside the game directories:

- `Source/Platform/main.cpp`: the debug panel's `DebugPeekRam` calls
  (around lines 792-798 and 853), its iteration of `RamMap()` for names
  (around 920), and the comment near 1077 that says to read SMB1 "through
  DebugPeekRam, NOT through the bus". That comment becomes wrong after
  Phase 5.
- `Tools/Smb1PlayerProbe/main.cpp`: `--ram`, `--poke` and the trace
  columns, all through `DebugPeekRam`/`DebugPokeRam`.

Members declared but **not** registered:

- **Both games, deliberately:** `scratch00_`-`scratch07_` ($00-$07) and
  `layer2Column00_`/`01_` ($00/$01 again, as a 16-bit VRAM column).
  `Game.h` explains why: "DMA sources are staged at bus $0000 by the fade
  code, so these must not shadow the bus there." See hazard 1.
- **Both games, port state rather than RAM:** `playerRelativeCarry_` and
  SMBLL's `startGameCarry_` (both are the CPU's carry flag, not a RAM
  byte), and `exitToShellRequested_`.
- **SMBLL only, and probably bugs:** `unknownRAM07C7_`,
  `soundShadow1604_` ($1604-$1607), `unknownRAM1608_`, `unknownRAM1609_`,
  `soundRetry160A_` ($160A-$160D), `unknownRAM160E_` and
  `soundCh3PanToggle160F_`. SMB1 registers its counterparts. See hazard 3.

## Target design

### Storage

Each `Game` holds one pointer, `uint8_t* const wram_`, taken from the bus
once in the constructor through a new `Soup::Bus::Wram()` accessor. **This
is the only path to WRAM storage.** Nothing else calls `bus_.Wram()`. That
keeps the post-vanilla per-game WRAM instance (see the roadmap) a change
in one place.

`wram_` must be declared before every view in the class, because views
are initialized in declaration order.

### Views (`Source/Games/Common/WramView.h`, new)

| was | becomes |
| --- | --- |
| `uint8_t playerXSpeed_ = 0;` + `Reg(0x005D, …)` | `uint8_t& playerXSpeed_ = wram_[0x005D]; // Player_XSpeed` |
| `uint16_t scratchE2_` + `Reg16` | `Le16 scratchE2_{wram_ + 0x00E2};` |
| `uint32_t levelDataPointer_` + `Reg24` | `Le24 levelDataPointer_{wram_ + 0x00FA};` |
| `std::array<uint8_t, N>` + `Reg<N>` | `WramArray<N> name_{wram_ + 0xADDR};` |

- 8-bit members are plain references. Default member initializers keep
  each address next to its name, so **`Game.h` becomes the RAM map**. Keep
  the listing label in the trailing comment the way the `Reg` line's name
  string has it now.
- `Le16`/`Le24` read and write little-endian through the pointer. They
  support conversion to `uint16_t`/`uint32_t`, assignment from it, the
  compound operators the code already uses (`+= -= |= &= ^= <<= >>=`,
  `++`, `--`), and `lo()`/`hi()` byte access. `Le24` masks to 24 bits.
  Do not reinterpret the WRAM bytes as `uint16_t&`: that is undefined
  behaviour even where MSVC tolerates it.
- `WramArray<N>` offers `operator[]` returning `uint8_t&`, `size()`,
  `data()`, `begin()`/`end()` and `fill()`. That covers what the code does
  with `std::array` today.
- **Delete the views' copy constructors.** `auto saved = scratchE2_;`
  would otherwise copy the *binding*, and `saved` would change when the
  member does. With the constructor deleted that line fails to compile,
  and the fix is `uint16_t saved = scratchE2_;`. Copy *assignment*
  between views copies the value.
- Reference members already make `Game` non-assignable. Check that nothing
  copies a `Game`; `Cartridge` only ever `emplace`s one.

### What happens to the registry

- `ReadRam`/`WriteRam` become one-line `bus_.Read8`/`bus_.Write8`. Keep the
  names so their ~1,500 call sites do not move.
- `WipeWRAM` becomes a fill of `wram_[begin..end]`.
- `DebugPeekRam`/`DebugPokeRam` become bus reads and writes.
- `ramMap_`, `RamVar`, `Reg*` and `RegisterRamMap` are deleted. The debug
  panel's names come from a static `{address, size, name}` table, only
  for display. Generating it from `RAM_Map_SMB1.asm`/`RAM_Map_SMBLL.asm`
  the way `Tools/Smb2uIndex/gen_defs.py` does for SMB2U is a welcome
  follow-up, but not required.

### Port state stays members

`playerRelativeCarry_`, `startGameCarry_`, `exitToShellRequested_` and
anything else that is not a RAM byte stay ordinary members. Group them
under a `// --- port state, not WRAM ---` heading so the boundary is
visible. If a member in that group turns out to be a real RAM byte, it
moves.

## Hazards known in advance

Each one can make a trace differ from the baseline. A difference that
traces back to one of these is a *finding*, not a regression, but it
still has to be proven against the listing (see the gate).

1. **Direct-page scratch `$00-$07`.** Today the level engine's scratch
   members and the fade code's DMA staging at bus `$0000` are kept apart.
   On the cartridge they are the same bytes, separated only by timing.
   After the migration they share storage again. Check every port-side
   use of bus `$0000-$0007` against the ROM's own use of those bytes at
   that point. `layer2Column00_`/`01_` also become the same bytes as
   `scratch00_`/`01_`, which is faithful. This hazard gets its own phase.
2. **Members no longer start at zero.** A freshly constructed `Game` has
   every member zero. After the migration its views read whatever WRAM
   holds. The shell's `GameMode08` wipes `$0010-$00FF` and `$0200-$1FFF`
   (`Boot.cpp` around 2695), so `$0000-$000F` and `$0100-$01FF` arrive
   holding the shell's leftovers. That is also true on the cartridge. If
   a diff comes from a member in those ranges, read the game's reset code
   before deciding anything.
3. **SMBLL's registry gaps.** The seven unregistered SMBLL members listed
   above hold real RAM. Anything that reads those addresses through
   `ReadRam` or the bus today sees a stale byte. Log each diff in
   `docs/SMBLL_AUDIT_LOG.md`.
4. **Code that relied on the separation.** A member read, then the same
   address written through `WriteRam` or DMA, then the member read again:
   before the migration the second read was stale, afterwards it is
   current. By definition this exposes a bug, but confirm it against the
   listing.
5. **16-bit accesses across a member boundary** now see the real
   neighbouring byte. Faithful; it may still move a trace.
6. **By-reference parameters.** `StoreSaveByte(uint16_t&, uint16_t&, …)`,
   `L2NextCell(uint16_t&)` and `EmitShellSpinTilePair(…, uint32_t&)`
   cannot bind a `Le16`/`Le24`. The compiler will list every such call.
   Fix each one with an explicit load and store at the call site, and
   keep the routine's signature.

## The gate

Traces cover only the paths they run, so the gate has two halves.

**The mechanical half covers every member.** Do the conversion with a
script, not by hand. For each `Reg*` line, the script rewrites the matching
declaration in `Game.h` to its view form, using that line's address, and
deletes the line. A second script then checks that every view's address
equals the old `Reg` address and names the same label in
`RAM_Map_SMB1.asm`/`RAM_Map_SMBLL.asm` (in the disassembly checkout).
`Tools/SmbllAlign/addrcheck.py` is the model to follow. This is what makes
a wrong address on an untraced path unlikely; the traces cannot do that.

**The behavioural half is an A/B against a frozen baseline.** Phase 0 records the
output of every probe mode from `HEAD` before anything changes. Every
later step must reproduce those outputs byte for byte. Build the baseline
and every comparison with the same preset; Release is faster (a Debug
trace takes about 19 s).

- **SMB1:** the eight scripted traces the audit logs run after every fix
  (the `--set m2f|stomp|power|damage|shell|bowser` traces among them),
  plus `--entry`, `--sprites`, `--toad`, `--demo`, `--gfx vram`,
  `--gfx screen` and `--l2check`.
- **SMBLL:** the runs its audit log's "Regressions" section already uses
  (the three hardware traces, the 6-4/8-4/1-4 ending replays, the Toad
  model), plus `--smbll --frames N` (the title, the preview and the first
  screen), `--smbll --map16`, `--smbll --trace --luigi`, `smbll_sweep.py`
  and `smbll_save_check.py`.
- Take each mode's exact arguments from `Tools/Smb1PlayerProbe/README.md`.
  Put the whole list in one script, `Tools/Smb1PlayerProbe/wram_gate.py`,
  that runs everything and diffs it against the baseline directory, so
  every step runs the same gate.

**The rule for a difference:** either the step is byte-identical, or every
differing line is explained by one of the hazards above, with asm
evidence. That evidence goes into the game's audit log (`docs/SMB1_AUDIT_LOG.md`
or `docs/SMBLL_AUDIT_LOG.md`), the fix is made, and only then is the
baseline re-captured, in its own labelled commit. "Probably fine" is never
enough to accept a diff.

**On hardware, at the end:** re-running the Mesen compares (SMB1's M2f and
M3h, SMBLL's M2/M3 traces and the M4 replay) is worth one session with
the user through the bridge. It is not a gate for each step.

## Phases and ownership

Phases 1-4 touch only `Source/Games/SMB1/` or `Source/Games/SMBLL/`, so the
two sessions can work in parallel. Shared files are touched only in
Phases 0 and 5, each by a single owner. Follow the coexistence rules
already in force: stage explicit paths, and leave other sessions' hunks
alone.

**Phase 0: foundation.** Owned by the SMB1 session; the SMBLL session
reviews it.
- 0.1 `wram_gate.py` and the baselines for both games, captured at one
  commit, before anything else.
- 0.2 `Soup::Bus::Wram()`: an add-only change to `Source/Core/Bus.h`. The
  SMB3 session also works in `Source/Core/`, so tell it first.
- 0.3 `Source/Games/Common/WramView.h` (`Le16`, `Le24`, `WramArray<N>`).
- 0.4 The `wram_` member in both `Game` classes, with nothing converted
  yet. The gate must be trivially identical.

**Phase 1: pilot, `$0008-$00FF`.** The SMB1 session goes first. The SMBLL
session starts its own pilot once SMB1's has passed the gate, and brings
over anything the pilot changed in the scripts or in `WramView.h`.

**Phase 2: `$0000-$0007`,** the scratch bytes, `layer2Column00_/01_` and
the fade code's DMA staging (hazard 1). Each game on its own.

**Phase 3: `$0100-$07FF`.**

**Phase 4: `$0800-$1FFF`,** including the `$16xx` sound bytes and, in
SMBLL, the seven unregistered members (hazard 3).

**Phase 5: take the registry out.** Owned by the SMB1 session, after both
games finish Phase 4. `ReadRam`/`WriteRam`/`WipeWRAM`/`DebugPeekRam`
become bus operations, `ramMap_` and the `Reg*` helpers are deleted, the
name tables take over, and `main.cpp`'s debug panel is updated, including
the comment near line 1077. The probe needs no changes beyond
recompiling, since it only calls `DebugPeekRam`/`DebugPokeRam`.

**Phase 6: documents.** A short paragraph in `CLAUDE.md`'s layout section
(SMB1/SMBLL keep their RAM in bus WRAM through views; `Game.h` is the RAM
map), audit-log entries for every finding, and updates to the memory notes
that describe the old model (`smb2u-ram-in-bus-wram` says not to
retrofit SMB1/SMBLL without asking; this plan is that ask).

**Commits:** one per phase per game, e.g. `WRAM migration 3 (SMBLL):
$0100-$07FF onto WRAM`. Put the gate's result in the message: identical,
or the findings.

## Out of scope

- **SMB2U and SMB3.** They already keep their RAM in bus WRAM. Their
  `R8`/`W8` style stays, and converting them to views is not needed for
  uniformity: the model is the same, only the syntax differs.
- **The SMAS shell** (`Games::SMAS::Boot`) also keeps its state in
  members. It is not a subgame and it is not suspended between levels, so
  it can wait. It is worth revisiting when Archipelago or the randomizer
  need anything from the shell.
- **Per-game WRAM instances, suspending a game, and running guest code.**
  These are post-vanilla work (`docs/POST_VANILLA_ROADMAP.md`). This plan
  only makes sure that nothing blocks them (the single `wram_` path).

## Done when

- No `Reg*`, `RamVar` or `ramMap_` remains in either game.
- Every RAM byte has exactly one home, in bus WRAM, and `Game.h` names it.
- The mechanical check passes for both games.
- The gate is byte-identical, or every difference is logged with its asm
  evidence and fixed.
- `CLAUDE.md`, both audit logs and the memory notes describe the new
  model.
