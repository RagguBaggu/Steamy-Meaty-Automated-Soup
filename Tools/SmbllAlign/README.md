# SMBLL alignment tools (SMBLL port, M0)

SMBLL inside SMAS is not a variant of SMB1's engine — it is a *modified
copy* of it, in banks `$0D`–`$0F` plus the ending in `$00C000`–`$00E5C4`.
**81% of its instructions are verbatim identical to a line the port has
already translated in `Source/Games/SMB1/`.** These tools turn that fact
into a work list, so porting a file means copying its SMB1 counterpart and
applying a listed set of deltas rather than translating 23,000
instructions from scratch.

| file | what it does |
| --- | --- |
| `asmlib.py` | reads a `Routine_Macros_*.asm` into normalised routines; everything else builds on it |
| `align.py` | matches every SMBLL routine to its SMB1 counterpart and reports the diff |
| `shiftmap.py` | finds where the disassembly's label addresses drift from the cartridge's |
| `addrcheck.py` | checks every ROM/SRAM address and inline table in `Source/Games/SMBLL` against the cartridge |

## addrcheck.py

```
py -3.13 Tools/SmbllAlign/addrcheck.py          # summary + anything wrong; exit 1 if so
py -3.13 Tools/SmbllAlign/addrcheck.py --all    # every item and why it passed
```

The relabel from SMB1's port has put an SMB1 address behind an SMBLL name
before, so this checks, without reading code, that every 24-bit ROM
literal is where the cartridge keeps what it claims to be -- inside a
table `shiftmap.py` located by its bytes, or equal to a listing label
plus its region's shift, or inside an asset-manifest blob; that every
`$70xxxx` literal is a named SRAM define; and that every `constexpr` byte
or word array is found in the ROM where a label in its comment really is.
SMB1's bank `$04` (the sky gradient SMBLL `JSL`s into) and the shell's bank
`$00` are included. Tables the byte search cannot place (operand-built
stripes, pointer tables kept as indexes, RAM-address lists) are in
`VERIFIED`, each with the reason it was accepted by hand **and its current
bytes**, so editing one flags it again.

**Result, 2026-09-24:** 136 ROM addresses, 11 SRAM addresses and 217
tables pass (33 too short or built from named constants to place). The
first run found **two real divergences**, both relabel leftovers and both
only visible in scratch RAM: `kBagStateRoutine` still held SMB1's `$FAAF`
routine addresses where SMBLL's relocated code is at `$E2AF`, and
`kPaletteDispatch` held the listing's labels where the table sits in the
`-$51` region (`$EDF3...`, not `$EE44...`). See `docs/SMBLL_AUDIT_LOG.md`.

They need the disassembly checkout, which is deliberately **not** part of
this repo. Pass `--disasm <path>`, set `SMAS_DISASM`, or rely on the
default in `asmlib.py`. `shiftmap.py` also needs `rom/` (the user's own
SMAS (USA) dump, gitignored).

Python is `py -3.13` on this machine (see the
`python-invocation-on-this-machine` memory note).

## Why a plain diff of the two files does not work

Two reasons, and both are worth knowing before reading any similarity
number about these games:

1. **`RAM_Map_SMBLL.asm` names about forty addresses; `RAM_Map_SMB1.asm`
   names thousands.** So the same instruction reads
   `LDA.w !RAM_SMB1_BreathSpr_YPosLo,x` in one file and `LDA.w $0251,x`
   in the other. Comparing the raw text scores SMBLL bank `$0D` against
   SMB1 bank `$03` at 67%; resolving the defines to addresses first
   scores it at 83%. `asmlib.py` does the resolution, honouring the
   operand's `.b`/`.w`/`.l` width.

2. **A whole-bank sequence diff loses alignment** as soon as the two
   banks' sizes drift, and then scores genuinely-near-identical routines
   as different. `align.py` matches routine by routine instead.

`asmlib.py` also **evaluates the build conditionals** rather than keeping
both arms, so PAL and Japanese code never enters the comparison.
`!Define_Global_ROMToAssemble` is `!ROM_SMAS_U` = `$0400`, which is why
`if ...&(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)` takes its `else` arm while
`if ...&(!ROM_SMAS_U|!ROM_SMAS_J1)` takes its `if` arm. Those two really do
point opposite ways; evaluating the expression gets both right without a
special case.

## align.py

```
py -3.13 Tools/SmbllAlign/align.py                 # summary, writes report.md/.json
py -3.13 Tools/SmbllAlign/align.py --file Player.cpp    # one port file's work list
py -3.13 Tools/SmbllAlign/align.py --diff 0DB52F        # one routine's instruction diff
```

Matching runs four passes to a fixpoint, because no single one is enough:

| pass | what it uses |
| --- | --- |
| `name` | the two routines SMBLL still names the way SMB1 does |
| `similarity` | greedy best-match on normalised bodies, strongest claim first, several candidates each so a loser gets its second choice |
| `callgraph` | for a matched pair, align their callee lists and pair those off — this is what recovers routines that moved |
| `neighbour` | both banks keep ROM order, so the routine after a matched one is very likely the routine after its counterpart; this is what rescues short routines, which have no distinctive body but do have a position |
| `exact` | short routines whose normalised text is identical and unique |

**The report's headline is the instruction count, not the routine class.**
A routine that is 95% shared is classed `diverged`, which is right for
"you must read this one", but wrong as a measure of work: the per-file
table reports verbatim instructions and instructions-to-edit instead.

### Reading the classes

| class | meaning |
| --- | --- |
| `identical` | normalised text matches exactly — copy the SMB1 function, retarget addresses |
| `near` | ≥90% — copy it and apply the listed deltas |
| `diverged` | 60–90% — read both, then edit |
| `rewritten` | a counterpart was found by position or the call graph, but little survives |
| `new` | no counterpart: translate from the disassembly the long way |

### The consistency check

`align.py` ends with a check that does not depend on its own scores. Both
games lay routines out in ROM order, so a correct match set is mostly
monotonic. It reports, per bank pair, how many matches landed in the
expected bank, the commonest low-word address delta, and how many order
inversions there are. As of the first run:

```
SMBLL $00 -> SMB1 $04: 62/62 pairs (commonest low-word delta $1800 x61)
  order inversions: 0 of 61
SMBLL $0D -> SMB1 $03: 542/544 pairs
  order inversions: 2 of 541
SMBLL $0E -> SMB1 $04: 52/54 pairs
  order inversions: 0 of 51
SMBLL $0F -> SMB1 $05: 160/163 pairs
  order inversions: 3 of 159
```

61 of the 62 bank-`$00` pairs sharing one address delta is what a
relocated copy looks like, and it is independent evidence that the
matching is right: **SMBLL's ending is SMB1's bank-`$04` cutscene code
moved by `$1800`.**

The handful of cross-bank matches it prints are worth a look each: some
are false matches, but some are real relocations (SMBLL's joypad poll and
its pause check sit in different banks from SMB1's).

### Regenerating after an SMB1 change

Re-run `align.py` after fixing a bug in `Source/Games/SMB1/`. Any SMBLL
routine whose counterpart is that routine and whose class is `identical`
or `near` inherited the same bug. This is the answer to the one real cost
of porting SMBLL as its own module.

`report.md` and `report.json` are generated, and gitignored: they are
derived from a checkout that is not in this repo, and regenerating takes
about three seconds.

## shiftmap.py

```
py -3.13 Tools/SmbllAlign/shiftmap.py              # SMBLL
py -3.13 Tools/SmbllAlign/shiftmap.py --game SMB1  # cross-check against known answers
py -3.13 Tools/SmbllAlign/shiftmap.py --at 0D8D8E  # one table, whole-ROM occurrences
```

The disassembly's `DATA_0FEB8C:` is usually at `$0FEB8C` in a real cart —
but not always, and a table transcribed from the wrong address produces
plausible-looking garbage. SMB1's port found its three shift regions one
table at a time; this finds them all at once by signature-searching every
literal data block against `rom/`.

**SMBLL's shift map** (317 blocks probed, 316 unique, 0 unlocated):

| from | to | delta |
| --- | --- | --- |
| `$00C083` | `$00E263` | 0 |
| `$0D88B1` | `$0DFE21` | 0 |
| `$0E83D8` | `$0EF3EF` | 0 |
| `$0F8256` | `$0FE475` | 0 |
| `$0FEADE` | `$0FEAF2` | **−75** (−`$4B`) |
| `$0FEB8C` | `$0FFC82` | **−81** (−`$51`) |

So banks `$0D`/`$0E` and most of `$0F` are unshifted, and bank `$0F`'s tail
carries the same −`$4B`/−`$51` pair SMB1's bank `$05` does.

Running it with `--game SMB1` reproduces SMB1's three known regions
(−13 from `$038B19`, −8 at `$03BF8F`, −75/−81 in bank `$05`), which is how
the method was validated.

**Read the ambiguity report, do not skip it.** A short or repetitive
signature can match in several places, and the delta is then meaningless.
The probe widens the signature when that happens, but one SMBLL table
stays ambiguous: `DATA_0D8D8E` is ten bytes of text that occurs ten times
in the ROM. `--at` shows every occurrence, which is how to settle one by
hand.

This matters because the first pass of this analysis, before the
uniqueness check existed, reported four spurious shift regions — a `-383`
in bank `$0D` and `-164`/`-342`/`-506` in bank `$00` (the four
near-identical "THANK YOU" tables matching each other). None of them are
real.

## relabel.py

```
py -3.13 Tools/SmbllAlign/relabel.py Source/Games/SMB1/X.cpp Source/Games/SMBLL/X.cpp
```

Copies an SMB1 port file to SMBLL with its comments' labels mapped to
SMBLL's: routine starts through `report.json`; inner labels by their
offset inside an identical routine, or else by the nearest SMBLL label
(within $30 of the expected offset) whose first three instructions have
the same mnemonics and immediates. Anything it cannot resolve is left as
`(SMB1 CODE_xxxxxx)` and listed, so nothing is silently guessed. It does
**not** touch the code, the tables' byte values or their ROM addresses --
re-check every table at SMBLL's own address, and edit the deltas in by
hand. First used for M3 Unit 5's SpritesScenery.cpp (14 of ~90 labels
left to resolve by hand).

