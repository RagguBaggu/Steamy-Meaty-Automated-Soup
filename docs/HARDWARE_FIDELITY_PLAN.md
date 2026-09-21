# libSoup hardware fidelity plan

Derived from a full pass over the two SNES Development Manual scans in
`docs/` (Book I, 240 pages; Book II, 413 pages), checked against the
current `Source/Core/` implementation.

Citations are given as *(§manual-section, `bookN.pdf` pNNN)* — the
section number is the manual's own (`2-27-17`), the page number is the
PDF's. `Tools/ManualIndex/` regenerates a searchable text index so these
stay checkable; its README carries the full section → page map.

**Read the page image before acting on any citation below.** The index is
OCR of a scan, and it mangles exactly the register bit tables that matter
most. Every specific claim in this document was confirmed against the
page image, but re-confirm when you implement.

---

## 0. What the two books actually give us

**Book I is the whole prize.** §2 is the PPU, §3 is the APU/SPC700/S-DSP,
Appendix A is the PPU's data-format tables, Appendix D is the CPU↔APU
upload protocol. This is the primary source for everything this plan
touches.

**Book II is almost entirely out of scope.** SA-1, Super FX and DSP1 are
cartridge coprocessors SMAS doesn't use. Careful: its §3 "DSP/DSP1" is
the *maths* coprocessor, nothing to do with the sound DSP — that's Book I
§3-7.

**One real gap.** Book II's own table of contents lists a *Super NES
Video Timing Information* supplement, which is the one thing in Book II
that would have mattered here (dot-clock-level H/V timing). It is **not
in this scan** — the file ends at the parts list and index. §H5 below
plans around its absence rather than waiting on it.

### What the manual confirms is already right

Worth recording so this doesn't get re-litigated later:

- **General DMA and H-DMA transfer modes 0–7.** `DMA.cpp`'s
  `kRegisterPattern` and `HDMA::DoTransfer`'s switch both match Tables
  2-17-1 and 2-17-2 exactly, duplicate modes 5–7 included *(`book1.pdf`
  p85, p87)*.
- **H-DMA table format.** Line-counter byte with bit 7 = repeat, `00`
  terminates, absolute vs. indirect per channel — `HDMA::LoadNextEntry`
  matches Appendix B-2 *(`book1.pdf` p220)*.
- **Colour math's second operand when the sub-screen is empty.** "When
  there is no screen data on the sub screen, the color constant will be
  added or subtracted" *(§2-7-2, `book1.pdf` p70)* — which is the
  behaviour the SMAS title screen's sky depends on, already implemented
  and already verified against a live register dump.
- **CGWSEL's Main SW / Sub SW fields.** The manual presents D7/D6 and
  D5/D4 as 2-bit fields (`00` = on always, `01` = inside only, `10` =
  outside only, `11` = off always) *(§2-27-16, `book1.pdf` p130)*. The
  PPU's independent-bit reading (`0x40`/`0x80` = clip outside/inside,
  `0x10`/`0x20` = prevent outside/inside) is algebraically the same
  thing. No change needed.
- **Direct colour bit layout.** Appendix A-17's `DIRECT SELECT COLOR
  DATA` row — B = `DA7 DA6 CL2 0 0`, G = `DA5 DA4 DA3 CL1 0`, R = `DA2
  DA1 DA0 CL0 0`, and CL0–CL2 forced to 0 in Mode 7 — matches
  `PPU::DirectColor` bit for bit *(`book1.pdf` p212)*.
- **OBJ colour math restricted to palettes 4–7** *(§2-27-17, `book1.pdf`
  p131)* and the 31/0 clamp on add/subtract *(§2-7-2, `book1.pdf` p70)*.
- **The APU port map.** Four write registers and four separate read
  registers behind the same four addresses, all reset to `00`
  *(§3-3-2, `book1.pdf` p161)* — which is exactly the pass-through
  `Soup::APU` implements in real-engine mode.

---

## H0 — Make the manual usable (do first; it's an afternoon)

1. `Tools/ManualIndex/` is added by this change: the OCR script plus the
   section → page map. Output stays uncommitted, same as the PDFs.
2. Add a short **Hardware reference** section to `ARCHITECTURE.md`
   pointing at `Tools/ManualIndex/README.md` and at this plan, so the
   next person porting a register knows a primary source exists.
3. Record the Book II video-timing gap (above) so nobody re-searches for
   it.

---

## H1 — Correctness fixes the manual exposes in code that already ships

These are small, they touch code paths the four games already exercise,
and each one ships with a Mesen compare — the project's existing method,
not a new one. **This is the only part of the plan I'd do before SMBLL.**

> **Status: landed 2026-09-19**, except H1.5's per-field OAM address
> reload (needs a frame-boundary hook this class doesn't have — see
> below) and H1.4 (turned out to be already correct).
>
> **Why the existing compares still pass, structurally.** No ported code
> reads any PPU register — the only `$21xx` reads anywhere in
> `Source/Games/` are the APU ports `$2140`-`$2143`, which belong to
> `Soup::APU` — and `Soup::PPU` never writes WRAM. So no change in this
> class can move a WRAM state trace, which is what every `Smb1PlayerProbe`
> compare dumps. Confirmed empirically anyway: the M2f physics trace and
> `--stomp` are both still byte-identical to the real ROM over 300
> frames, and `--gfx cgram` is identical. `--gfx vram`/`--gfx oam` and the
> `--entry`/`--set power`/`--set damage` traces do differ from their
> reference logs, but none of these changes writes `vram_`, `cgram_` or
> `oam_`, and the one path that could (H1.2) is provably inert below —
> those are the separately-tracked open rendering bugs.

### H1.1 Colour math: `1/2` must not apply to the substituted backdrop

*(§2-27-17, `book1.pdf` p131)* — CGADSUB D6's description ends: "**The
back (color constant) area on the Sub-screen, will not become '1/2'**."

`PPU::ApplyColorMath` applies the halve unconditionally
(`Source/Core/PPU.cpp:535`). When sub-screen mode is selected (CGWSEL
bit 1) and the sub composite has no opaque pixel, the fixed colour is
substituted as the operand — and on hardware, that substituted operand
is *not* halved. Fixed-colour mode (bit 1 = 0) halves normally.

This is the highest-confidence real bug in the current PPU, and it is
reachable: the SMAS title screen's whole sky runs through the
substituted-backdrop path.

**Done.** `ApplyColorMath` now takes an `allowHalve` argument, and both
call sites (Mode 7 and modes 0-6) pass `false` exactly where they
substituted the fixed colour for an empty sub-screen composite. Only
visible when a game sets CGADSUB bit 6 *and* CGWSEL bit 1, so it needs
an eyeball on the title screen rather than a trace.

### H1.2 VMAIN's address remap (bits 2–3) is not implemented

*(§2-27-6, `book1.pdf` p120; Appendix A-8, `book1.pdf` p203)*

`PPU::VRAMIncrement` decodes only VMAIN bits 0–1 (the step: 1 / 32 /
128). Bits 2–3 select the **full-graphic address rotation** — "increment
by 8, 32 times / 64 times / 128 times", which permutes the low address
bits so 2bpp/4bpp/8bpp character data can be written column-wise.
A-8 gives the exact permutation for all three modes.

Nothing in SMB1 uses it, which is why it hasn't bitten. Any of the
remaining three games that does will silently scramble VRAM.

**Done.** `PPU::TranslatedVRAMAddress()` applies the rotation to the
address the data port lands on, leaving the counter's own increment
alone. `Tools/ManualIndex/vmain_remap_check.py` reproduces all 24 rows
of A-8 plus each mode's "increment by 8, N times" property — run it
after touching either.

Provably inert for everything that ships today, which is why no compare
moved: `vmain_` has exactly one writer (`$2115`), and every `$2115` write
across `Source/Games/` is one of `{$00, $01, $80, $81}` — bits 2-3 are
never set, so the new path returns the old address unchanged.

### H1.3 OBJ per-scanline limits: selection order and what counts

*(§2-20-1, `book1.pdf` p91)*

Two details `PPU::BuildScanlineSprites` doesn't currently model:

- **Range-over and time-over drop different sprites.** For the 33-OBJ
  range limit the surviving 32 are "selected from smaller OBJ number";
  for the 35-cell time limit they are "selected from **larger** OBJ
  number". The current implementation walks OAM order from index 0 for
  both caps.
- **Off-screen-left sprites don't count.** "If H-position is minus, and
  the OBJ is not displayed on the screen area, 'the number of displayed
  OBJs' does not count them." Sprites hidden behind BG or other sprites
  *do* count.

This matters beyond fidelity: the authentic-flicker behaviour is exactly
what a future "retail glitches" CVar would toggle, and the enhancement
path's "relax the per-scanline caps" mode is only meaningful if the
faithful path's caps are right first.

**Done.** `BuildScanlineSprites` is now two passes — a forward range pass
keeping the first 32, then a reverse tile pass keeping the last
survivors within the 34-slice budget — and culls sprites that are
entirely off the left edge (except H-position `$100`, which A-4 note 3
says still counts). Survivors are emitted back in priority order so
`DecodeSpritePixel`'s first-hit-wins scan is unchanged.

Two notes rather than implementation work. The documented S-PPU1 ver.1
erratum *(§25-2, `book1.pdf` p113)*: OBJ 0 at size 16/32/64 with other
negative-H sprites present falsely sets the time-over flag. And H-position
`100H` is prohibited *(§2-24-2 caution #7, p105)*, but A-4 note 3 adds
that if a game uses it anyway the sprite still counts toward the limit
even though it isn't displayed.

### H1.4 `$213E` flag lifetime — no change needed

*(§2-27-23, `book1.pdf` p137)* — "The flag will be reset at the end of
the V-BLANK period."

**Already correct.** `RenderFrame` clears both flags before scanline 0,
which *is* the end of V-blank; the flags then accumulate across the
display period and stay readable until the next frame starts. Same
lifetime hardware gives them. Recorded here so it doesn't get "fixed"
later.

### H1.5 OAM priority rotation and the per-field address reload

*(§2-20-2, `book1.pdf` p92; §2-27-2, `book1.pdf` p116)*

`PPU::WriteOAMAddress` notes `$2103` bit 7 "isn't implemented yet". The
manual gives the whole algorithm: with bit 7 set, the OBJ number written
to `$2102` bits 1–7 becomes priority 1 and the rest rotate around it.

**Rotation is done.** `$2103` bit 7 is latched and
`PPU::SpritePriorityIndex` walks sprites from `$2102` bits 1-7 modulo
128, so both per-scanline caps now drop the sprites hardware would.

**The per-field address reload is NOT done, deliberately.** "The address
which has been set just before every field (beginning with V-BLANK) will
be set again to the registers automatically. **However, the address
cannot be set automatically during the Forced Blank period.**"

That needs a per-*field* hook, and `Soup::PPU` doesn't have one:
`RenderFrame()` is a per-*render* hook, and `main.cpp` skips it when no
game frame ran and calls it once after several during catch-up, so
hanging the reload there would fire the wrong number of times. The fix
is to give the class an explicit frame-boundary entry point driven from
where the game's field actually starts — worth doing alongside §H5's
scanline-count change, which wants the same hook. Harmless meanwhile:
SMAS and SMB1 both rewrite `$2102`/`$2103` every frame before their OAM
DMA.

### H1.6 The BG/OBJ one-line vertical gap

*(Appendix A-4 note 2, `book1.pdf` p199; Appendix A-10, `book1.pdf` p204)*

"The coordinate of the OBJ displayed is shifted down compared to the
coordinate of the BG displayed [Interlace: 2-dot / Non-Interlace:
1-dot]", and A-10 draws it explicitly: the same physical rows are
labelled 1–224 for BG and 0–223 for OBJ.

`PPU::DecodeSprite` set `info.y = byte1` raw and `RenderFrame` fed the
same `y` to both the BG samplers and the sprite test, so the port was
not resolving this gap at all.

**Done, and this is the one change here that alters what every frame
looks like.** A-10's labelling settles the direction: physical row *r*
carries OBJ coordinate *r* but BG coordinate *r+1*, so with `BGnVOFS = V`
the first displayed scanline shows BG row `V+1`. `DecodeBGPixel` now
adds the `+1`; sprite Y is left alone, because it was already right.

Every BG therefore moves up one pixel relative to before. No compare in
the repo could see that (they all dumped WRAM or raw VRAM/CGRAM/OAM,
never pixels), which is why `Smb1PlayerProbe --gfx screen` was added
alongside — it dumps the rendered frame one scanline per row, and
`--ppm` writes the same frame as an image.

**Confirmed against the cartridge, 2026-09-19.** With the +1 in place,
138 of the 217 comparable rows of 1-1 were byte-identical to Mesen —
sky gradient, clouds, hill, ground, bushes, status-bar text, Mario and
the Goomba all exact. The rows that differ are bands that have
nothing to do with vertical alignment; a one-line misalignment would
have shown up as *everything* differing. So the direction taken from
A-10 is right.

**The compare then paid for itself twice over: 138 rows became 177.**
Two additions to the probe — `--hide-bg`, which re-composites the
finished frame with a layer masked out, and `--raw-dump`, which keeps
raw VRAM/CGRAM/OAM/WRAM plus the BG config instead of checksums —
attributed the status bar's long-standing "garbage columns" to **BG1**,
not to BG3 where the status-bar text lives, and from there to their
cause: `CODE_048C77` (the Layer 3 column position) has **no `RTS`** and
falls straight through into `CODE_048C85`, which turns that position
into the BG3 tilemap address. `Game::ComputeLayer3Column()` returned
instead, so every Layer 3 cloud column kept the raw scroll position as
its VRAM address and wrote itself into BG1's tilemap (`$00xx`/`$04xx`)
instead of BG3's (`$58xx`/`$5Cxx`). Fixed in `LevelText.cpp`; all six
state compares are byte-identical across the change, since nothing about
it touches state. This is a game-code bug, not a libSoup one — noted
here because the `--gfx screen` compare and the two new probe modes are
§H1's own deliverables, and finding it is what they are for.

**Also done:** OBJ V-position is 8-bit and wraps at 256, so a tall sprite
near line 255 reappears at the top of the screen. The old scanline test
(`y < s.y || y >= s.y + s.height`) couldn't express that;
`SpriteTouchesScanline` now does it as `((y - s.y) & 0xFF) < s.height`,
with `DecodeSpritePixel` taking its row index the same way.

---

## H2 — Registers hardware has that the bus doesn't map at all

None of these are mapped anywhere in `Source/`. Some are genuinely
unused by SMAS; all of them are things a hand translation might want to
write literally.

**Rule to adopt:** map every register the disassembly touches, even if
the implementation is a stub that stores and returns the value. A
translation that has to route around an unmapped register is a
translation that has stopped being literal.

| Register(s) | What | Cite |
| --- | --- | --- |
| `$2134`–`$2136` | Signed 16×8 → 24-bit multiply result (input is `$211B`/`$211C`, shared with Mode 7) | §2-10-1 p76, §2-27-20 p134 |
| `$4202`–`$4206`, `$4214`–`$4217` | Unsigned 8×8 multiply and 16÷8 divide. Note the divide-by-zero result: quotient `FFFF`, remainder = dividend | §2-15-1 p82, §2-28-2 p141, §2-28-8 p147 |
| `$2137`, `$213C`, `$213D` | H/V counter software latch and read-back (low byte then high bit) | §2-11-1 p77, §2-27-22 p136 |
| `$213F` | STAT78: interlace field flag, NTSC/PAL bit, external-latch flag — and **reading it re-initialises the `$213C`/`$213D` read order** | §2-27-23 p137 |
| `$4210`, `$4212` | RDNMI (read-resets V-blank NMI flag) and HVBJOY (V-blank / H-blank / auto-joypad-busy). Appendix B-3 gives both the NMI-driven and flag-polling boot shapes | §2-28-6 p145, §2-28-7 p146, B-3 p221 |
| `$2180`–`$2183` | WRAM read/write port with 17-bit auto-incrementing address over `$7E0000`–`$7FFFFF` | §2-27-25 p139 |
| `$420D` | MEMSEL FastROM select | §2-28-5 p144 |

`$4210`/`$4212` are the interesting pair: the port currently fakes
V-blank detection structurally (`Boot::RunFrame` calls the NMI handler's
pieces directly). Mapping them lets a translated wait-loop stay a
wait-loop, which is a meaningful reduction in translation risk for the
three games still to port.

---

## H3 — PPU features not implemented, ordered by when a game needs them

Sequence these by demand, not by completeness. The next milestone is
SMBLL, and none of this blocks it.

### H3.1 Offset-change mode (BG modes 2, 4, 6)

*(§2-12-1, `book1.pdf` p78; Appendix A-13, `book1.pdf` p208)*

Not implemented at all. A-13 gives the complete data format: d15
selects H vs V offset (Mode 4 only), d14/d13 enable BG2/BG1, d0–d9 are
the offset — with the traps that **d0–d2 are invalid for an H-offset**,
that with 16×16 characters "d3 is effective every 3rd", and that **the
first column can't be offset at all**. The data lives in BG3's tilemap,
addressed by BG3 SC base + BG3's own scroll registers.

`docs/SMB2U_PORT_PLAN.md` already flags this as an SMB2U prerequisite.
Do it when SMB2U demands it, from A-13 rather than from inference.

### H3.2 Overscan — 239-line mode

*(§2-27-19, `book1.pdf` p133; Appendix A-20, `book1.pdf` p215)*

`$2133` bit 2 switches the display area from 224 to 239 lines.
`PPU::kScreenHeight` is a compile-time 224 and the framebuffer contract
is built on it, so this is the most invasive item on the list — it
reaches `main.cpp`, the render target, and the aspect-ratio handling in
`ARCHITECTURE.md`. Don't do it speculatively; confirm from the
disassembly whether any of the four games sets the bit.

### H3.3 Interlace, OBJ V-select, H-pseudo-512, and the Mode 5/6 pipeline

*(§2-9 p75, §2-18 p89, §2-19 p90, §2-27-19 p133, Appendix A-22 p217)*

`$2133`'s remaining bits (0 = interlace, 1 = OBJ V-select, 3 = pseudo-512)
are stored and ignored, and although the PPU claims BG modes 0–6, a
512-dot-wide mode can't be represented in a 256-wide framebuffer.

Treat these as **one item, not four** — they interact. Mode 5/6 change
the scroll ranges (A-22 tabulates all four combinations of BG size ×
interlace), they change the mosaic block sizes (A-7 — H-512 mosaic runs
2/4/6…32 dots, and size 0 gives a 2×2 block), and §2-19 forbids screen
add/subtract in these modes while requiring `$212C`/`$212D`/`$212E`/
`$212F` to carry identical main and sub settings. H-pseudo-512 is
implemented *on top of* colour math (it shifts the sub-screen half a dot
per field), so it can't be done before the sub-screen path is settled.

### H3.4 Mode 7 audit against the primary source

`PPU.h` admits the Mode 7 transform and priority tables were
"transcribed from general SNES hardware documentation rather than
verified". We now have the source:

- **The transform.** Appendix A-16 *(`book1.pdf` p211)* gives it exactly:
  `[X2;Y2] = [[A,B],[C,D]] · [[X1−X0],[Y1−Y0]] + [[X0],[Y0]]`, with
  A–D signed 8.8 fixed point (MP15 the sign bit, binary point between
  M7 and M8) and X0/Y0 13-bit two's complement *(§2-27-9/-10, p123–124)*.
- **Screen-over.** `$211A` bits 6–7 choose wrap / backdrop / character 0
  *(§2-27-8, `book1.pdf` p122)* — read that page and pin the encoding.
- **Tilemap and character interleave.** Appendix A-11 *(`book1.pdf`
  p206)* confirms the low-byte/high-byte split the PPU implements, and
  gives EXTBG's D15-is-priority layout.

Low priority — no in-scope game is known to lean on Mode 7 — but it's
cheap to check now that the tables exist, and `PPU.h`'s caveat can then
be deleted rather than carried forever.

### H3.5 Mosaic details

*(§2-27-3 p117, Appendix A-7 p202)* — the register table distinguishes
non-interlace from interlace vertical block sizes (e.g. 4×4 vs 4×2), and
A-7 confirms the block takes the colour of its top-left dot. Fold into
H3.3.

---

## H4 — APU / SPC700 / DSP

**The framing matters here, because the obvious reading of "make libSoup
replicate the APU/SPC700/DSP" would be wasted work.**

`ThirdParty/snes_spc` is Shay Green's SPC700 + S-DSP core. It already
implements everything Book I §3 documents — the SPC700 instruction set,
the three timers and the `$F1` control register, BRR decoding with all
four filters, ADSR and all five GAIN modes, pitch modulation, the noise
generator, the 8-tap FIR echo, and Gaussian interpolation — and it is
more accurate than a from-scratch reimplementation would be. **Do not
rewrite it.** Book I §3's value is (a) an acceptance checklist to *prove*
it, and (b) pinning down the parts libSoup itself owns on the CPU side.

### H4.1 Own-code work

**Install the IPL ROM and use the real boot handshake.**
*(Appendix D, `book1.pdf` p237–240; §3-1-3, p155)*

`Snes_Spc::init_rom()` takes the 64-byte IPL ROM but the port never calls
it: `SpcSongProvider::LoadEngine` injects the engine straight into APU
RAM and `APU.h` documents this as deliberate. The mid-game sample-bank
swaps already run the real byte-acknowledged handshake through
`ISongProvider::UploadApuData`, so the machinery exists — the boot path
is the one place still taking a shortcut.

Appendix D-1 gives the full protocol as a sequence diagram (`AA`/`BB`
handshake, `CC` to start, per-byte counter echo on port 0, the
`+2..127` block-advance, `00` to port 1 plus a start address to
finish), D-2 states it as eleven numbered steps, and D-3 gives the data
block layout (2-byte quantity, 2-byte address, then data; a zero-length
final block carries the entry point). Closing this means SMBLL/SMB2U/
SMB3's own upload routines port verbatim instead of needing a special
case each.

**Two porting rules to write down where the ports are written.**

- *Caution #9* *(§3-9-5, `book1.pdf` p193)*: the Sound CPU erases its
  acknowledgement code 300–400 µs after the termination code. A long
  interrupt in the transfer loop hangs the transfer forever. Doesn't
  affect us directly, but it explains defensive shapes you'll meet in
  the original code — don't "simplify" them away.
- *Caution #10* *(§3-9-6, `book1.pdf` p194)*: never write `$2140`/`$2141`
  in 16-bit accumulator mode — bus noise can corrupt `$2143`. If the
  disassembly ever does a 16-bit store here, that's a bug in the
  original worth a comment, not a faithful translation target.

**Check `$F1`'s port-clear bits aren't shadowed.** *(§3-4-1, `book1.pdf`
p162)* — writing PC10/PC32 clears port pairs 0/1 and 2/3 to `00` one
machine cycle later. `snes_spc` models this; just confirm nothing in
`Soup::APU`'s echo path re-asserts a stale value over it.

### H4.2 `Tools/SpcProbe` — deferred, and deliberately

This section used to call a DSP-register compare "the project's
established verification method applied to the one subsystem that has
never had it", and listed it as an open gap. **That was aimed at the
wrong target.** Reassessed 2026-09-20 after the user asked the obvious
question, which was the right one:

- **The DSP is not ours.** `ThirdParty/snes_spc` is Shay Green's
  `Snes_Spc`/`Spc_Dsp` from game-music-emu 0.6.3 — the reference
  SPC700+S-DSP implementation the emulation scene has validated for two
  decades. Diffing its register file against Mesen would mostly be
  comparing two third-party cores to each other, and a disagreement
  would be as likely to be one of *their* modelling choices as a bug of
  ours.
- **The engine is the real one.** `SpcSongProvider` runs SMAS's own
  extracted sound engine, not a reimplementation, so there is no
  translated audio code to get wrong.
- **What is ours is small and indirectly verified.** `Soup::APU`'s
  `$2140-$2143` mapping was read off `PlaySoundEffectsAndMusic` rather
  than guessed; every write including zero is forwarded because the
  engine triggers on port *changes*; reads return the engine's own echo,
  which is what the game's ack poll consumes — and if that echo were
  wrong the ack would never clear, which is a hang or a stuck note, not
  a subtle artefact. The mid-title sample-bank swaps go through the real
  byte-acknowledged upload handshake, and they work.
- **Extended play testing has turned up nothing.** Audio faults of the
  kind this boundary can produce (wrong track, missing SFX, a bank that
  never swaps, a stuck channel) are loud, not subtle.

So: **not planned work, and it blocks nothing.** The citations below are
kept for one specific future — if libSoup ever grows its own S-DSP
instead of vendoring one, so that it can ship standalone without the
LGPL component (see "libSoup as a reusable DLL" in ARCHITECTURE.md),
this becomes that implementation's acceptance test on day one. Same
standing as §H6's coprocessors.

The one genuinely untested thing that *is* ours, if it ever matters:
whether the same port writes land on the same frames as on hardware. A
Mesen write callback on `$2140-$2143` against the port's own log would
settle it in one run, and it is cheap — but nothing observed so far
suggests it needs doing, and lockstep rendering (one frame of samples
per `RunFrame`) means small timing differences are inaudible anyway.
Also already documented as a deliberate deviation: the one-time SPC700
IPL boot upload is not replayed — the boot image goes straight into
emulated APU RAM (`Soup::APU`'s class comment).

Book I §3-7 is the reference data:

| Check | Cite |
| --- | --- |
| DSP register map `$00`–`$7D`: per-voice VOL L/R, P(L)/P(H), SRCN, ADSR1/2, GAIN, ENVX, OUTX; global MVOL, EVOL, KON, KOF, FLG, ENDX, PMON, NON, EON, DIR, ESA, EDL, EFB, C0–C7 | §3-7-1, p168 |
| Pitch: 14 bits, `f = fo × P / 0x1000` (so `P = 0x1000` is unity), upper bound ≈ 4× source | §3-7-2, p169 |
| ADSR rate tables (AR 0–F, DR 0–7, SL 0–7, SR 00–1F) in milliseconds | §3-7-3, p170 |
| All five GAIN modes and their parameter table (linear/bent-line increase, linear/exponential decrease, direct) | §3-7-4/-5, p171–172 |
| BRR block: 9 bytes = 1 header + 8 data; header = range(4) filter(2) loop(1) end(1); range max 12; filter coefficients a = 0, 0.9375, 1.90625, 1.796875 and b = 0, 0, −0.9375, −0.8125 | §3-2, p157–158; §3-7-12, p179 |
| Source directory: `DIR × 0x100 + SRCN × 4` → SA(L/H), LSA(L/H) | §3-7-11, p178 |
| Noise clock table, NCK `00`–`1F`, 0 Hz to 32 kHz | §3-7-4, p175 |
| KON/KOF need ≥ 2 Ts (62.5 µs) separation; ENDX sets on end-block decode and is cleared by any CPU write | §3-7-7, p174; §3-7-9, p176 |
| Echo: `ESA × 0x100` base, EDL in 16 ms units up to 240 ms, 8-tap FIR shared by both channels, and the mandatory wait before enabling ECEN | §3-7-9/-10, p176–177; §3-9-2, p190 |

Two of these are worth flagging as things a *game* can get wrong and a
faithful port must therefore reproduce rather than fix: the echo buffer
overlaps program/sample RAM and a bad ESA/EDL will corrupt it *(§3-9-5,
p191)*, and eight-voice output can clip the DAC *(§3-9-1, p189)*.

---

## H5 — The timing model

Current shape: `PPU::RenderFrame` walks 224 scanlines, calling HDMA and
IRQ once each; the outer clock is a fixed 60.0988 Hz. The manual's
model differs in ways that are cheap to adopt and that the raster-IRQ
work already brushed against.

- **262 lines, not 224** *(Appendix A-20, `book1.pdf` p215; §2-28-3,
  p142)*. VTIME is specified as 0–261 and HTIME as 0–339. `Soup::IRQ`
  counts to 224, so any V-count IRQ armed for a V-blank line can never
  fire. Extend the scanline loop past the display area with HDMA/IRQ
  still ticking; only lines 0–223 produce pixels.
- **H-count and H+V IRQ modes** *(§2-28-1, `book1.pdf` p140)*. `IRQ.h`
  documents skipping these deliberately. Fine for now, but the moment a
  game arms `$4200` bit 4 the port will silently do nothing — add an
  assert rather than leaving it quiet.
- **HDMA's actual window** *(Appendix B-1, `book1.pdf` p219)*: init at
  the end of V-blank, then a transfer in every H-blank from line 0
  through the end of the display area. And it keeps running during
  forced blank, which `PPU.h` already records as a known deviation.
- **Auto-joypad read takes ~215 µs ≈ 3.4 lines** after V-blank starts
  *(§2-13-1, `book1.pdf` p79)*, during which the controller registers
  read garbage and `$4212` bit 0 is set. Worth modelling once `$4212` is
  mapped (§H2), because the original code's V-blank ordering is built
  around it.
- **The documented DMA/H-DMA collision erratum** *(§25-1, `book1.pdf`
  p112)* is a don't-care for this port — but it explains why the
  original may confine general DMA to V-blank, so don't "improve" that
  when translating.

**The missing piece.** Sub-scanline timing — dot clock, the exact
H-blank boundary, DMA cycle stealing — is what Book II's absent video
timing supplement would have given. This port doesn't emulate the 65816
cycle-by-cycle, so it has no consumer for that detail today, and nothing
here waits on it. If a future compare ever needs it, source it
separately rather than guessing.

---

## H6 — Cartridge coprocessors (deferred, not rejected)

SMAS uses no coprocessor, so **none of this is planned work and none of
it blocks anything**. It's recorded because libSoup is intended to ship
eventually as a standalone reusable library — see "libSoup as a reusable
library" in [ARCHITECTURE.md](ARCHITECTURE.md) — and a general-purpose
libSoup wants these. Book II documents three of them in full, which is
why this section exists at all: the reference material is already in the
repo, and it would be a waste to review it once and not write down what
it covers.

| Chip | Book II section | `book2.pdf` pages | What's documented |
| --- | --- | --- | --- |
| **SA-1** | §1 | 10–90 | System config, memory map, internal register map, multi-processor/message passing, interrupt identification and masking, character conversion (both modes), the arithmetic unit (multiply/divide/cumulative-sum) with cycle counts, variable-length bit processing, normal + character-conversion DMA, and the SA-1 timer |
| **Super FX (GSU)** | §2 | 91–280 | Bus and memory mapping, the 16 general registers, status flags, the full instruction set with a page per instruction, program execution and cache behaviour, plot/CMODE operations, and the 128/160/192-dot BG and OBJ character array layouts |
| **DSP1** | §3 | 281–326 | Command summary, parameter data types, the Mode 20/21 memory maps, status register, CPU↔DSP1 communication and operational timing, and every command's maths (trig, vector, 2D/3D rotation, projection, attitude) |

Not documented in Book II, and therefore not free: DSP2/3/4, S-DD1,
CX4, SPC7110, OBC1, Super Game Boy.

**What has to be true before any of this is tractable** — and this is
the part worth acting on now, because it's cheap now and expensive
later:

1. **The bus needs a real mapper abstraction.** `Soup::Bus` is LoROM
   plus a sparse ROM today. Every coprocessor above is fundamentally a
   *memory map* change first and a compute unit second. HiROM/ExHiROM
   support (§H2-adjacent, needed for a second consumer regardless) is
   the same work.
2. **Coprocessors are the one place a real CPU core becomes hard to
   avoid.** SA-1 is a second 65816 running the game's own code; Super FX
   is a RISC core executing from cartridge ROM. Neither can be
   hand-translated the way this port translates the main CPU — a
   consumer of libSoup would need actual interpreters. That's a
   different kind of component from anything in `Source/Core/` today,
   and it argues for keeping them as *optional, separately-linked*
   modules behind a narrow interface rather than growing the core.
3. **Keep `Source/Core/` free of `Games::` knowledge.** Already the
   rule; coprocessor support is the point at which breaking it would
   hurt most.

Nothing here should be started before all four games are ported
faithfully — the same gate `CLAUDE.md` puts on the cross-game
enhancement modes, and for the same reason.

## What this plan deliberately does *not* do

- **No 65816 core.** Book I §4 and Appendix C (SPC700) are reading aids
  for the disassembly. The port is hand-translated C++; that decision
  stands and nothing in the manual argues against it.
- **No coprocessor work now.** SA-1, Super FX and DSP1 are deferred to
  §H6, not dismissed — the distinction matters because libSoup is meant
  to become reusable.
- **No rewrite of `snes_spc`.** See §H4.
- **Nothing that delays SMBLL.** Only §H1 (and §H0, which is already
  done) is proposed as pre-SMBLL work. §H2 is opportunistic, §H3/§H5 are
  demand-driven by SMB2U/SMB3, and §H4 is a standalone verification
  milestone that can run at any point.

## Suggested sequencing

1. ~~**Now:** H0, then H1.~~ **Done 2026-09-19**, along with
   `Smb1PlayerProbe --gfx screen` / `--ppm`, which closes the "no
   compare covers rendered pixels" gap H1.1 and H1.6 fell into — see
   `Tools/Smb1PlayerProbe/README.md`. It has been run against the
   cartridge and H1.6 is confirmed. **The compare is now essentially
   clean.** `--hide-bg` / `--raw-dump` found the Layer 3 fall-through bug
   (§H1.6), and a second pass against fresh logs — with all three of the
   harness's phases aligned, which took correcting two of them — reached
   **216 of 224 rows byte-identical**, with `--gfx cgram` **IDENTICAL on
   all 512 bytes**. The 8 rows that remain are one 32px band holding the
   TIME digits, and the port draws those *correctly*: the console's level
   timer simply reads 384 where the port's reads 398 (~278 frames, ~4.6 s
   of extra level time on the console — the level-entry length gap
   `--entry` already flagged, now quantified). So there is no known
   rendering defect left in SMB1's 1-1 first screen.
   Still open from that pass: H1.1's title-screen sky, which this
   compare can now cover but hasn't been pointed at, and H1.5's
   per-field OAM reload, waiting on a frame-boundary hook §H5 also wants.
2. **Alongside SMBLL:** H2, adding registers as the translation asks for
   them.
3. **Standalone, any time:** H4 — `Tools/SpcProbe` and the §3-7
   checklist. Independent of the game ports, and it closes the one
   subsystem with no verification story at all.
4. **When SMB2U demands it:** H3.1 (offset-change), then H3.3 if the
   game needs hires, then H5's scanline-count change alongside whatever
   raster work that implies.
5. **Opportunistic:** H3.4 (Mode 7 audit), H3.2 (overscan) only if a
   game actually sets `$2133` bit 2.
