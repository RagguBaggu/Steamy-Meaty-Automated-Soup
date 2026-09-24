# Smb3Index: where SMB3's code really is (P0.0)

SMB3's listing does not tell you its addresses. This tool does, and checks
every answer against the cartridge. It is a fork of `Tools/Smb2uIndex`
(game-specific names live in `game.py`), extended for what SMB3's listing
needs. See `docs/SMB3_PORT_PLAN.md` §1.2.

```
py -3.13 Tools/Smb3Index/index.py --check      # ~2 s; needs rom/*.sfc
py -3.13 Tools/Smb3Index/explain.py CODE_20801F # one label vs the ROM's bytes
py -3.13 Tools/Smb3Index/revision.py            # which revision the names are
py -3.13 Tools/Smb3Index/revision.py --arms     # where SMAS (USA) and SMASW (USA) differ
py -3.13 Tools/Smb3Index/gen_defs.py            # -> Source/Games/SMB3/Generated/Defs.h
```

Outputs, all regenerated (**never edit by hand**):

| File | What |
| --- | --- |
| `labels.json` | **every** SMB3 label -> its SMAS (USA) address, the address in its name, and the shift between them. One label per line. Labels inside a `base` block carry `"base_offset": true`: their value is an offset, not a ROM address. **The file to consult while translating.** |
| `PLACEMENT.md` | the 248 placed routines and tables, paper vs ROM, with how each was confirmed, plus the explained paper disagreements |
| `index.json` | all of the above plus the shift regions, gaps and check results |
| `Source/Games/SMB3/Generated/Defs.h` | the RAM map, defines, registers and structs as C++ constants, evaluated the way asar evaluates them |

## Last run (2026-09-24): `CHECK: PASS`

- **11,221 of 11,221** address-named labels on a live SMAS (USA) build arm
  have an address. (Before the SMB3 extensions below: 9,125. `--check` now
  fails if any live label is never reached, because a label behind a lost
  PC is simply absent, and absence fails nothing else.)
- **12,369 labels checked against the cartridge's bytes, 0 failures**
  (1,323 are too short to form a signature).
- **196 ROM-verified routine entries agree with the sizer, 0 disagree.**
- **159 missing graphics files sized from the disassembly's extraction
  table, and all 159 start exactly where the sizer put them** -- an
  independent check on the walk through the graphics banks.
- Placements: 187 verified by signature, 9 by region, 2 by the sizer
  (signature ambiguous, sizer's address among the hits), 50 sized (bodies
  that open with an `incbin` or a pointer table, which no signature can
  find). 27 more bodies are `CUSTOM_` routines for the standalone SMB3
  build and are correctly absent from SMAS.
- 0 problems; 12 notes, every one a paper disagreement the cartridge
  settles (PLACEMENT.md, "Notes").

## The names are SMAS+World (USA) addresses

`revision.py` re-sizes the listing under each build, without ROM anchors,
and counts how many labels in banks `$20`-`$2A` land on their own names:

| Build | On their names |
| --- | --- |
| **SMASW (USA)** | **11,072 / 11,083** |
| SMAS (USA) -- this cartridge | 9,729 / 11,082 |
| SMASW (E) / SMAS (E) | 8,341 / 11,095 |
| SMAS (J1) | 7,237 / 11,083 |
| SMAS (J2) | 7,455 / 11,084 |

Same finding as SMB2U. Where they differ, SMAS (USA) slides against the
names:

| Bank | Paper range | Shift |
| --- | --- | --- |
| `$00` | `SaveGame` (placed at `$00922D`) | entry 0, labels **+`$42`** |
| `$20` | `$2098D0`-`$20A183` (level load, tile animations, decompressor) | **+`$3B`** |
| `$20` | `$20B010`-`$20E061` (title, cutscene sprites, ending roll call) | **+3** |
| `$20` | `$20A4B6`-`$20A4DA`, `$20F000`-`$20F304` (waits, VBlank, IRQ) | 0 |
| `$27` | `$27983C`-`$27A807` | **-1** |
| `$27` | `$27D178`-`$27D675`, `$27D840`-`$27DBE7` | **-3** |
| `$27` | `$27DFF5`-`$27E17C` | **-9** |
| `$21`-`$26`, `$28`-`$2A`, `$3C` | everything | 0 |

Regions are not the unit to work in -- use `labels.json`, which gives every
label its own address.

## The twelve places the two revisions run different code

`revision.py --arms`. All are the `(!ROM_SMAS_U|!ROM_SMAS_J1)` family, the
one whose USA sense is **the `if` arm** (the opposite of the PAL family --
see CLAUDE.md). The rest of the differing arms are `%FREE_BYTES` pad sizes.
**Translate the SMAS (USA) arm at every one**, including the retail bugs:

| Listing line | SMAS (USA) does | SMASW (USA) does instead |
| --- | --- | --- |
| 1516 | sets up an HDMA on BG2's H scroll (`DATA_2AF860`) for some Layer 2 backgrounds outside world 7 (26 lines) | nothing |
| 4152 | `LDA #$6000 / JSR DMADataToVRAM_Main` | `JSR DMADataToVRAM_Entry2` |
| 64342 | `ORA $05F5,y` (the stomp-chain sound; a retail bug, `,y` for `,x`) | `CLC / ADC $05F5,x` |
| 71595 | -- | also writes `$0234`/`$0236` |
| 85498 | `CMP #$00E0` | `CMP #$00E1` |
| 102539-102558 | the status-bar IRQ writes BG1's scroll **without** the extra HBlank wait, via `.w` | waits for one more HBlank, then writes via the `$2100` window |
| 122206-122242 | tiles `$B0`/`$B1` via `INC` (two draws) | `$B1`/`$B0` via `DEC` |
| 123088 | -- (the high byte leaks into X: a retail bug) | `AND #$00FF` before `TAX` |

## What SMB3 needed beyond SMB2U's tool

All in `sizer.py` unless noted:

1. **`incbin "f":start-end` with open ends and HEX bounds.** `:6-` means
   "from 6 to the end of the file". The bounds are hex without a `$`: the
   overworld layout has `:120-1B0`, and `World1.bin` is `$90`+1 bytes. The
   SMB2U tool evaluated bounds as decimal and did not accept an open end.
2. **`base X` / `base off`.** The world roll call's sprite tables use
   `base $000000` so their labels are offsets for `db World1`-style tables.
   Those labels are recorded as offsets and kept out of the ROM check.
3. **`..Screen00` second-level sublabels** (the overworld layout), named
   `Parent_Sub_SubSub` the way asar does. Also in `romverify.py`.
4. **`%InsertVersionExclusiveFile`**, expanded to the `incbin` it pastes.
5. **`ADDR_` and `UNK_` labels** are address names too (`game.ADDR_PREFIXES`);
   without that they were namespaced like local labels and never checked.
6. **Files the checkout does not have.** The disassembly extracts ~200
   graphics files from the user's ROM with
   `SMAS/AsarScripts/AssetPointersAndFiles.asm`, a table of per-revision
   start/end addresses; `assetsizes.py` reads it (with its own revision
   bits, `!ROM_SMAS_U = $0001` there) and gives the sizer each missing
   file's size **and start address** -- a check when the PC is known, an
   anchor when it is lost. The two SPC music banks are per-song in that
   table, so their whole-bank `incbin`s are sized by walking the upload
   stream's block headers in the ROM to the zero-size terminator
   (`OverworldMusicBankEnd` comes out at `$07E800`, which matches the
   listing's own `$07DCFE` note plus its 2,818-byte pad).
7. **Reconciling placements with the sizer** (`index.py`). A placement the
   signature search could not settle takes the sizer's address; where the
   region guess and the sizer disagree, the sizer wins and the
   disagreement becomes a note. The one case: `RT08_SMB3_LevelData`, where
   the region guess (`$27E5A7`) is `$FF` padding in the cartridge and the
   data -- and the body's own `;$27E5B0` -- are at the sizer's `$27E5B0`.
   Region guesses borrow a neighbour's shift, and shift regions end at
   `%FREE_BYTES` pads, which is exactly where they go wrong.
8. **Paper disagreements settled by the cartridge become notes.** SMB3's
   graphics banks carry the other revision's `;$408000`-style head
   comments beside a `($308000)` argument; three routines have two paper
   comments that disagree. Where the ROM search (or the sizer, confirming
   a literal argument) says where the thing is, the disagreement is
   explained, not open.

## Things found on the way

- **Only one H/V counter read in the whole game:** the Podoboo
  (`NorSpr09E_Podoboo_Status02`, `$298010`, listing line 120548) latches
  `$2137` and uses `$213C & 7` to jitter its flame. It cannot be
  byte-exact in a translated port; see the plan's open question 2. The
  `$213F` read at line 3826 is the standalone build's region check.
- The SMB2U tool evaluates incbin bounds as decimal (item 1 above). SMB2U's
  listing has no ranged `incbin` at all, so nothing there is affected; it
  matters only for a merge.

## How it works

Unchanged from `Tools/Smb2uIndex` (read its README): `index.py` finds every
placement on a live SMAS (USA) build arm, `romverify.py` finds each body's
leading bytes in the ROM, `sizer.py` walks `ROM_Map_SMAS_U.asm` the way asar
does and records the PC at every label, and `check_labels` compares each
label's bytes at its computed address. asar has no operator precedence and
its defines are text; `asarmath.py` does both. Translated constants must be
parenthesised in asar's left-to-right order.

**Merging with Tools/Smb2uIndex** is the right end state (the two differ
only by `game.py` and the SMB3 extensions above, which are all
backward-compatible), but it waits until the SMB2U session's in-flight
changes to that tree have landed. Don't edit `Tools/Smb2uIndex` from an
SMB3 session.
