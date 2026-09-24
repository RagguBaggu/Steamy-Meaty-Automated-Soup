# Smb3Probe: the SMB3 port's headless check

SMB3's own instrument (`docs/SMB3_PORT_PLAN.md`, P0.4), kept apart from
`Tools/Smb1PlayerProbe` (SMB1/SMBLL's) and `Tools/Smb2uProbe` (SMB2U's).
Run everything from the repo root, since `Assets/` and `rom/` resolve
relative to it. Nothing reads `Save/`, so every run starts from fresh SRAM.

```
Smb3Probe --check                      # the P0/M1 gate; exit code 1 on a failure
Smb3Probe --demo3                      # the attract cycle's SMB3 demo, both ways out
Smb3Probe --oracle-dump D              # VBlank/IRQ/decompressor states for oracle_check.py
Smb3Probe --oracle-title D             # title-screen routine states (M1)
py -3.13 Tools/Smb3Probe/oracle_check.py D
Smb3Probe [--shell] [--skip-title] [--frames N] [--render] [--shot N]
          [--shot-dir D] [--ram A:LEN] [--poke A:V@F] [--press F:BTN] [-v]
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

Last run (2026-09-24): 9 of 9 decompressions, 40 of 40 VBlank/IRQ states
and 233 of 233 title-routine states identical. A planted one-bit VRAM
difference and a changed register value were both caught.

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
