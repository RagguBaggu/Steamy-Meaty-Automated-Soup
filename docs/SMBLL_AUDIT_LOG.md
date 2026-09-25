# SMBLL audit log

SMBLL's port was produced from SMB1's audited files (see
[SMB1_AUDIT_LOG.md](SMB1_AUDIT_LOG.md)) plus deltas read from SMBLL's own
listing, so the SMB1 audits carry over to every routine the aligner matches
as identical. They cannot reach three things, which is what this log
covers:

1. **Conversion mistakes** -- an SMB1 address or value left behind an SMBLL
   name by the relabel.
2. **SMBLL's own deltas** -- written from the listing but never
   independently re-read.
3. **M0/M1's files** (`GameModes`, `LevelLoad`, `LevelGraphics`,
   `LevelText`, `Layer2`), which predate the audit-first method in both
   games and are covered only by screen compares and sweeps.

## 1. The mechanical address check (2026-09-24)

`Tools/SmbllAlign/addrcheck.py`: every 24-bit ROM literal, every `$70xxxx`
SRAM literal and every `constexpr` table in `Source/Games/SMBLL` against the
cartridge (method in `Tools/SmbllAlign/README.md`).

**Result:** 136 ROM addresses, 11 SRAM addresses and 217 tables pass; 33
tables are too short or built from named constants to place.

### Divergences (fixed)

- **`kBagStateRoutine`** (`CutsceneToad.cpp`, `DATA_00E2A7`): still SMB1's
  routine addresses `$FAAF/$FB18/$FB5E/$FB77`. SMBLL's bank-`$00` copy is
  SMB1's bank-`$04` code relocated `$1800` lower, and the ROM holds
  `$E2AF/$E318/$E35E/$E377`. The file's relabel moved every other address;
  these four are values, not labels, so it passed them by. Only visible in
  `$00/$01`, where the dispatch leaves the routine address.
- **`kPaletteDispatch`** (`LevelGraphics.cpp`, `DATA_0FEE00`): the
  listing's label values `$EE44/$EE08/$EE71/$EF53`. The table lives in bank
  `$0F`'s `-$51` region (at `$0FEDAF`), so the words the cartridge copies
  into `$E4/$E5` are `$EDF3/$EDB7/$EE20/$EF02`. Only visible in `$E4/$E5`.

Neither table exists in SMB1's port in this form (SMB1's bag routine
addresses are right for bank `$04`, and SMB1's palette engine tests area
numbers instead of dispatching through a table), so SMB1 needs no change.

### Accepted by hand

31 tables the byte search could not place were read against the listing
one by one -- operand-built stripes and OAM writes (`CODE_00E574`,
`CODE_0D8495`, `CODE_0D83EC`, `CODE_0E8F43`, `CODE_0E87FF`, `CODE_0FFA9E`,
`CODE_0DF538`), RAM-address lists, a word table kept as low bytes, a
pointer table kept as scene indexes, and tables whose comment names a
neighbour. Each is in `addrcheck.py`'s `VERIFIED` with its reason and its
bytes.

### Regressions

SMBLL's three hardware traces, the 6-4/8-4/1-4 ending replays, and the
Toad-scene model compare (13 world indexes x both sizes) are unchanged.

## 3. SMBLL's own deltas (2026-09-24)

Seven background agents read every routine the aligner classes as not
identical to SMB1's, 3,600 changed instructions in 23 port files. Each
read the routine against SMBLL's listing and followed it into whatever
it falls through into or calls. `CutsceneToad.cpp` was left out: it is
SMB1's code relocated byte for byte, and the Toad model and step 1 cover
it. Every finding below was re-read in the listing, and where it
mattered in the ROM bytes, before it was fixed. Six are in code SMB1
shares; see SMB1_AUDIT_LOG.md's "From the SMBLL audit".

### Behavioural (fixed)

1. **The level card and the game-over wait could not be skipped.** The
   main loop read `unknownRAM07B0_`, a member never registered or written,
   where the listing reads `$07B0` (`timers0788_[0x28]`). So A/B/Start
   never cut the wait short, and `$0ED6` cleared on the card's first
   frame. SMB1's port had it right. Verified: Start at frame 150 now
   starts 1-1 at frame 183 rather than 290. (`Game.cpp`)
2. **Worlds A-D restarted at a mid-level checkpoint.**
   `kResumeScreenByWorld[index & 0x0F]`: the table has 26 entries, and
   A-D read its all-zero tail. The mask wrapped them onto worlds 2-5's
   checkpoints. (`Player.cpp`)
3. **The super springboard was missing.** CODE_0DB767's world test gives
   worlds 2, 3, 7 and C a tall bounce of `$E0`. The port always used
   `$F4`. ROM bytes `A9 F4 AC 5F 07 C0 0B ... A9 E0 8D DB 06`.
   (`SpritesScenery.cpp`)
4. **A defeated Bowser's revealed enemy fell straight down.**
   CODE_0DC5E1 is two `STZ`s and keeps A, so CODE_0DDC36's `STA $5E,x`
   stores the `$FF` just written to `$0F4C`. The port kept SMB1's 0. Two
   agents found this one independently. (`SpriteCollision.cpp`)
5. **The pulley's speeds.** The same shape: CODE_0DDA2A stores A, not 0.
   After a snap-back the partner gets `$2F`, and on the settle path it
   gets the `$043D + 5` value. On the rope snap, CODE_0DFDE1 returns
   Y = 1, so sprite slot 1 gets 1 and the partner is untouched.
   (`SpritesScenery.cpp`)
6. **The title demo did not restart when its player died.** State 6
   falls from `STZ $0EC8` into CODE_0D85EC's title restart, and the port
   stopped at the `STZ`. (`GameModes.cpp`)
7. **The level preview's sprites in worlds 9 and A-D.** CODE_0DF999
   returns Y = 5 x (image - `$21`), and CODE_0DF883 indexes
   DATA_0FF900 with it. The port read the comment's "nothing reads that Y"
   as true and used the unreduced image, past the table. (`LevelGraphics.cpp`)
8. **Shared with SMB1:**
   - the springboard screen creep;
   - the swim tile below pose `$28`;
   - `$06A0` from the screen's low bit only;
   - column rows past 12 reaching `$06AE`;
   - the block coin's carry.

### OAM-visible (fixed)

- **The skid dust's hide Y.** It is `$F8`: SMBLL's CODE_0FE608 has no
  build arm, only SMB1's has one.
- **The coin-heaven platform's final redraw.** Its size bits come from
  the slot in `$9E` (`LDX $9E`), not from the caller.

### Latent (fixed anyway)

- Luigi's bonus-room palette test sees `$02F9` too (a 16-bit `LDA`).
- The ceiling-probe table reads on into `$AD` for index 2.

### Scratch (fixed)

- The stripe uploader's `$03-$07` (both games).
- The OAM size compressor: exact ROM arithmetic with no mask, and its
  `$0C01` work byte.
- The Peach movement dispatch's `$01`: `$C4`, not SMB1's `$DC`. This is
  a third relabel leftover, the same kind as step 1's two.
- The tileset companion's `$00/$01`, from DATA_0FF0A2. That table is
  transcribed inline: its ROM address, `$0FF051`, is in no manifest
  blob. That gap is why `addrcheck.py` now also fails any ROM address
  outside a manifest blob.
- The preview Lakitu's `$03` and the tile-row loop's `$07`, which the ROM
  leaves at 0.

### Left alone, with the reason

- **Unwritten scratch in `$00-$07`,** listed per routine in the agents'
  reports: the firebar, the pulley, girders, the power-up, the vine,
  cannon smoke, the Podoboo, the draw engine's `$EB-$F0`, the `JMP
  ($0004)` dispatchers, the score digits, the Layer 2 `$E4/$E5`, and
  `$F3/$F4` in CODE_0E8B11. `scratch00_`-`scratch07_` are **not
  registered in `RamMap.cpp`** in either game, so they cannot show in any
  RAM compare, and no later code was found to read these. The
  registered direct-page ones are left for a scratch pass of their own.
- **Register-only writes:** the reset's `STZ $4200/$420B/$420C` and
  force blank, and the VBlank that still runs on the frame the game
  exits to the shell.
- **Suspected, needs a Mesen OAM dump:** the draw engine reloads X from
  `$9E` partway through, and the preview never sets `$9E`. So on the
  cartridge the post-draw fix-ups for preview slots 1-4 may land on slot
  0's OAM. SMB1 has the same shape.
  **Settled 2026-09-24: the port matches the cartridge.** The check was a
  bridge dump on 3-2's preview, which fills all five slots (green and red
  Cheep-Cheep, Blooper, green and red Koopa; the user confirmed the
  Blooper). The console and `--smbll --world 3 --level 2 --frames 200`
  agree byte for byte on OAM `$0800-$0A1F` and the tile-size buffer
  `$0C00-$0DFF`. `$9E` is 0 on both. Whatever the fix-ups do with that
  `$9E`, the port does the same. The rest of the dumped RAM differs only
  where the two runs arrived differently (the frame counter, RNG, timers,
  lives, top score, the palette phase and the loader's scratch), none of
  which the preview's sprites read.
  (A note for next time: the preview table is indexed by
  world x 5 + the *area* number `$0760`, not the displayed level `$075C`.
  1-4 is area 4 and shows Bowser through its fireworks-slot ID `$16`.)
- **Latent, unreachable in retail:**
  - IDs `$2E/$2F/$36` never appear in any of the 71 sprite lists;
  - the level decoder's row clamps (no level data reaches them);
  - the `% 7`/cursor clamps;
  - CODE_0D9BD4 and the CODE_0D9AF0 family are dead code, reached only
    from unreferenced labels.

### Regressions

Every step: SMB1's eight traces, SMBLL's three hardware traces, the
6-4/8-4/1-4 ending replays and the Toad model (26/26) are all unchanged,
and `addrcheck.py` passes. The fixes above sit off the paths those runs
exercise, which is why they survived.

## WRAM migration Phase 2: the scratch bytes $00-$07 (2026-09-24)

`scratch00_`-`scratch07_` and `layer2Column00_`/`01_` became views onto
WRAM `$0000-$0007` (see `docs/WRAM_MIGRATION_PLAN.md`, hazard 1). Before
this, the members were separate from the bus bytes that the DMA fills
stage at `$0000`, that the controller remap and the wind write through
`WriteRam(0x0000)`, and that CODE_0FF784's page-0 wipe clears.

**No behavioural finding.** With the raw `$0000-$0007` column blanked,
all 94 SMBLL gate runs are identical: every state digest, VRAM, CGRAM,
OAM and printed column.

The raw column moved in every run, as expected. It used to show the bus's
staging bytes (all zero) and now shows the real scratch. For example,
`$02 = $0F` on every frame of the 1-1 trace, which is the value SMBLL's
VBlank leaves there. The survey's 44 routines that read a scratch byte
before writing it all read values their callers stage, so the merge
changed none of them.

## WRAM migration Phase 3: $0100-$07FF (2026-09-24)

`wram_convert.py` converted 161 members. `$07C7` (`unknownRAM07C7_`) was
converted by hand, because the old registry never had it (hazard 3).

**One finding, in the debug view only.** 66 of the 94 gate runs differ,
and only in the hash of WRAM page `$07xx`. No printed column, VRAM,
CGRAM, OAM or other page moved. A byte dump of low WRAM from the
baseline probe and the new one at frame 40 of 1-1 differs in exactly one
byte: `$07C7` is `$00` in the baseline and `$02` now.

The member was never registered, so `DebugPeekRam($07C7)` read a bus
byte the port never writes, while the RNG kept the real value in the
member. Now both are the same byte.

It is not a behaviour change. `$07C7` has two references in SMBLL's
listing, both in the RNG just above CODE_0D807E: `LDA $07B7 / AND #$02 /
STA $07C7 / LDA $07B8 / AND #$02 / EOR $07C7`. It is written before it is
read on every call, and the port's `AdvanceRNG` does the same. Only dumps
and `--replay`'s restore saw the stale byte, and the replay restore's
poke is overwritten before it is read.

## WRAM migration Phase 4: $0800-$1FFF (2026-09-24)

`wram_convert.py` converted 122 members. The six `$1604-$160F` sound
members that the old registry never had (hazard 3) were converted by
hand. Every SMBLL member is now a view: 323 converted, 17 new, none
registered.

**One finding, in the debug view only.** 92 of the 94 gate runs differ,
and only in the hash of WRAM page `$16xx`. No printed line moved in any
run. That includes the three console ending replays (their rows and
final saves), which were the one path the survey thought might move.

A low-WRAM dump of 1-1 differs in two bytes, which the port always held
in its unregistered members while the debug view read bus zeros:
- `$160C = $01` from the reset's `STA.w $160C` (listing line 4217). The
  retry logic at lines 3744-3747 counts it down.
- `$1606 = $02`, the last music request, from SMBLL's APU port writer
  (`STA.w $1606`, line 3689, which later compares against it with
  `CPY.w $1606`).

Neither value changed, only its visibility. `--replay`'s low-WRAM
restore now reaches these bytes as well. The replay outputs are
identical, so the console's values and the port's agree at every restore
point the three logs use.

## Play-found: every pipe intro loaded garbage (2026-09-24)

The user reported 1-2's intro "completely broken" and saved a capture:
the sky was solid cloud blocks. That area is the enter-pipe cutscene,
area `$29`, which every pipe intro uses (1-2, and the intros in worlds
2-6, A and B).

**Cause:** its object stream `DATA_0EC316` sits in a small block at
`$0EC300-$0EC34B`, between free space and CODE_0EC34C. That's outside the
`SMBLL_LevelData` blob, which starts at `$0EC499`. The port's sparse ROM
reads unmapped addresses as `$FF`. So the header parse got `$FF $FF`:
terrain `$F`, scenery 3, and the cloud bonus-room style (`$0743 = 3`),
which filled the sky.

The same block also holds two more streams read as `$FF`: area `$34`
(the 1-2/5-2 vine bonus and warp zone) and area `$3B` (the exit
sublevel). The empty sprite list at `$0EC300` read correctly only because
it *is* `$FF`.

**Fix:** a manifest entry, `SMBLL_LevelDataLow` (`$0EC300`, `$4C`
bytes). The ROM has to be re-imported once.

**Verified:** with area `$29` loaded in the probe, the header now parses
as `$38 $11` (terrain 1, scenery 1, no bonus style). The cutscene renders
the castle, the hill and the sideways pipe, and hands over to area `$40`,
1-2's underground. The SMBLL gate is 94/94 identical.

**Not the WRAM migration:** a probe built from b42f7ef, before any
conversion, shows the same wrong bytes. No sweep or gate run ever loads
area `$29`: `--world 1 --level 2` enters at area 2, past the intro.

**Why the checks missed it:** `addrcheck.py` checks ROM addresses
*written in the source*, and these pointers are ROM data. It now has a
fourth check: every stream the level pointer tables name, in both games,
must lie inside a manifest blob up to its terminator. All 210 streams
pass with the fix. Without the new entry, it reports all six streams in
the block (three object streams and three sprite lists).

## Still to do

2. The level decoder checked against the cartridge itself, running the
   ROM's own routine on the port's RAM (the SMB2U session's
   `Tools/Smb2uIndex/cpu65816.py` did this for SMB2U, 115/115).
