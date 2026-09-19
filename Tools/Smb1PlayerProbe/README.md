# SMB1 physics compare (milestone M2f)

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
| `--poke ADDR:VAL@T` | writes one WRAM byte (both hex) at the start of trace frame T, repeatable. For staging a state the script cannot reach: a kicked shell, a hammer already in flight |
| `--ram ADDR[,ADDR...]` | extra WRAM columns (hex) appended to whichever mode is running, for watching bookkeeping the fixed column sets do not cover -- `$0739` (the sprite-list index), `$079B` (the generator delay), a sprite's own timers |

Worked example -- the spinning-shell overlay, which needs a shell that
has been kicked:

```
Smb1PlayerProbe.exe --oam 0 --poke 1C:00@130 --poke 29:80@130 --poke 29:80@131 ...
```

turns 1-1's Goomba into a green Koopa with the "kicked" status bit held
on, and the dump then shows `$0F49` = 1 and the shell's four tiles in OAM
entries 2-5.

## Two things the design has to work around

**Enemies.** The port has no sprite engine until M3, so the real ROM's
first Goomba would reach the player partway through the script's
scrolling section and make everything after it diverge for a reason that
is not a physics bug. The Lua probe therefore clears every normal-sprite
slot each frame (`SUPPRESS_SPRITES`), giving the reference machine the
same empty sprite population the port has. Turn it off once M3 lands.

**Frame alignment.** Both probes anchor on the same in-game condition —
the first frame with `$0770` = 1, `$0772` = 3 and `$000F` = 8 — but they
apply the scripted input at slightly different points in the frame (the
port writes `$4218` before its main loop; Mesen's `inputPolled` fires
around the real auto-joypad read). `compare.py` picks the shift in
[-3, +3] that lines up the controller-mirror columns `$000A`/`$000B`/
`$000C` and reports it, so a constant one-frame offset shows up as a
labelled shift rather than as 240 bogus differences.
