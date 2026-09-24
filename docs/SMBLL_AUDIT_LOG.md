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

## Still to do

2. The level decoder checked against the cartridge itself, running the
   ROM's own routine on the port's RAM (the SMB2U session's
   `Tools/Smb2uIndex/cpu65816.py` did this for SMB2U, 115/115).
3. An audit of SMBLL's own deltas against its listing.
