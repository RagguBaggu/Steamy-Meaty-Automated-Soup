# snes_spc

Shay Green's SNES SPC-700+DSP emulator (`Snes_Spc`/`Spc_Dsp`/`Spc_Cpu`/
`Spc_Filter`), vendored from
[game-music-emu](https://bitbucket.org/mpyne/game-music-emu/) 0.6.3.
LGPL-2.1-or-later (see `LICENSE.txt`).

## Why vendored instead of a vcpkg dependency

game-music-emu is available via vcpkg (`libgme`), but that package only
installs `gme/gme.h` -- a high-level "media player" API (`gme_open_file`,
`gme_start_track`, `gme_play`) built around loading and playing a complete
track linearly. It has no way to feed live port writes into a running
SPC700 instance, which is what `Soup::APU` needs to drive the emulated APU
the same way real hardware's $2140-$2143 ports work (see
`Source/Core/APU.h` and the `smas_apu_comm_protocol` memory note).

The actual live-port-driven core (`Snes_Spc::read_port`/`write_port`,
direct `smp_ram()` access for loading the engine binary + samples) exists
in game-music-emu's source tree but isn't part of what vcpkg's package
exposes -- so these files are vendored directly instead, trimmed to just
the SNES-specific classes (not the other console emulators or the
high-level `gme.h`/`Music_Emu` wrapper bundled in the same source tree).

## Files

- `Snes_Spc.h/.cpp` -- the SPC700 CPU + APU port emulator itself.
- `Spc_Cpu.h/.cpp` -- SPC700 CPU core (included by `Snes_Spc.cpp`).
- `Spc_Dsp.h/.cpp` -- S-DSP (the sound chip) emulator.
- `Spc_Filter.h/.cpp` -- output filter matching real hardware's DAC.
- `blargg_common.h`, `blargg_config.h`, `blargg_endian.h`,
  `blargg_source.h` -- shared support headers these files depend on.

## Local changes

- `Snes_Spc::dsp_register(addr)`: a read-only accessor for a DSP register
  (`Spc_Dsp::read` on the private `dsp` member), so the port can write an
  `.spc` of the running engine (`SpcSongProvider::ExportSpc`); this copy
  leaves out blargg's `save_spc`/`copy_state`. Re-add it after an update.
- `Snes_Spc::save_spc_ram(out)`: the 64KB RAM image an `.spc` stores, as
  blargg's `save_spc` writes it -- `$F0-$FF` as the SMP's registers (the
  last values written and the timers' counters, which RAM there does not
  hold) and the RAM under the IPL ROM. Without it an exported `.spc` loaded
  stale bytes as its timer targets and control register, and played at the
  wrong rate (E4; `MusicCheck`'s "every rip plays as the engine that made
  it"). Re-add it after an update.

## Updating

Re-copy the same file list from a newer game-music-emu release's `gme/`
directory (e.g. via a fresh `vcpkg install libgme` build tree, or the
upstream repo directly) and diff against these before overwriting --
`blargg_config.h` in particular has project-editable options that upstream
changes could clobber (currently left at its unmodified defaults here).
