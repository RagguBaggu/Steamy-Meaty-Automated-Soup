# SMB1 port audits against its own listing

This is the record of every audit of `Source/Games/SMB1/` against
`SMB1/Routine_Macros_SMB1.asm` done during the SMBLL port. Each one was run
**before** writing SMBLL's copy of the same file, which follows the rule
that "SMBLL inherits SMB1's problems, not its solutions". Every divergence
listed here was fixed in SMB1 in its own commit, and none of them changed
any of the eight scripted traces. That is expected: the traces all run
1-1, and none of them reaches these paths. The traces show that each fix
broke nothing on the traced paths. They do not show that the fix itself
is right.

For the play-test defects found before this (the nineteen rendering and
behaviour bugs of 2026-09-20), see `docs/SMB1_RENDERING_PLAN.md` §R1-§R7.

## Method

- **The build arms.** The port is the USA build of SMAS. For
  `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)` it takes the **else** arm,
  because the if arm is PAL. For `(!ROM_SMAS_U|!ROM_SMAS_J1)` it takes the
  **if** arm.
- **Instruction by instruction.** Each port function is compared against
  its routine and against everything the routine falls through into or
  branches to.
- **Tables.** Every transcribed table is byte-checked against `rom/`, a
  headerless LoROM image where file offset = (bank & $7F) * $8000 +
  (addr & $7FFF).
- **Bank shifts.** Bank $05's labels are shifted in regions (-$51 and
  -$4B), and bank $03 is shifted by -8 around $03BB8x. A table that does
  not match at its label address is searched for nearby.
- **Scratch bytes.** Stores to direct page $00-$0F, and to the few other
  scratch bytes, are "scratch". The port writes them too, so RAM stays
  comparable against Mesen.
- **Who audited.** The M3 audits (SpriteCollision, SpriteGraphics,
  SpritesEnemies) were done by a subagent. Every behavioural finding was
  re-verified against the listing, and against ROM bytes where it
  mattered, before it was fixed. The M2 audits were done by hand while
  porting.

### The shapes that keep turning up

These are the patterns to check first in any file not yet audited:

1. **A JSR the port treated as ending the routine,** or a JMP the port
   continued past. Examples: a bumped Goomba's kill; the floor probe's
   wall push; the Podoboo's tile cycle, which falls through.
2. **A value left in A that the next routine tests.** The port
   substitutes the ID, or a recomputed value. Examples: CODE_03E789
   testing CODE_03E07E's return; the Spiny's lost X speed after
   CODE_03C707.
3. **Carry threading.** An `ADC` or `SBC` with no `CLC`/`SEC` takes its
   carry from an earlier compare or shift. Examples: the Piranha kill's
   +$19; the Blooper's `ADC #$10`; the column trigger that caused the
   Layer 2 hills bug (§R1).
4. **Tables indexed past their end.** The ROM reads on into the next
   table or into code; the port clamped them or wrapped with `%`.
   Examples: the ledge status table; the touched-bit tables; the Bullet
   Bill's tile table; the flying Cheep-Cheep's tables.
5. **Loops with `DEX / BMI` before the compare,** which never compare
   slot 0.
6. **Inverted comparisons.** Examples: CODE_03F0DD's world test;
   CODE_03A094's `>=`.
7. **ASL/BCS tests bit 7.** The swim stroke tested bit 6 instead.
8. **A retail quirk the port "corrected",** such as the coin popup's
   right-hand edge check.

---

## M2 (2026-09-23): the player files

### Player.cpp

**7abc503: resuming at the checkpoint.** CODE_03A094 is `CMP $071A /
BEQ keep / BCC keep / LDA #$00`. The checkpoint screen is kept when it is
at or behind the screen the camera reached. The port compared with `>=`,
so a death with the camera exactly on the checkpoint screen restarted
the level from the beginning.

**1cf87ca: two divergences.**
- CODE_03AF96 is `STA $0E4E` with whatever A holds. That is the IntoPipe
  sound ID on the $B0 frame, and the player's Y on every other frame of
  the rise out of a pipe. The port only wrote it on the $B0 frame.
- CODE_03AFF7's underwater check is `LDY YPosHi / DEY / BNE
  zero-the-pad`, so the pad is ignored on every Y page but 1. The port
  only tested `YPosLo >= $D0`.

**077c961: three physics-dispatcher divergences.**
- CODE_03B3BA, the falling handler, is `LDA $070A / STA $0709 / JMP
  CODE_03B3FC`, joining the jump body **past** the underwater block. The
  port ran the whole body, so a player falling underwater turned to face
  the d-pad. That body's tail is now PlayerPhysicsAirborneTail.
- CODE_03B373 clears a small player's ducking flag every frame. The port
  skipped the store for a small player in the air.
- CODE_03B3C3's release test is `SEC / SBC YPosLo / CMP $0706 / BCC`.
  The CMP decides and the SBC's borrow is discarded. The port required
  both.

**3ac1250: the springboard jump gate.** CODE_03B4E3 is `LDA $070E /
BNE skip`, which tests the compression flag. The port read $078E, the
timer. They differ on the one frame where $078E has reached 0 but has not
yet been reset.

**d568410: the score cap.** CODE_039D40 fills every digit with 9 when
the leading digit overflows. The port rolled the score over to zero. The
fill always writes Mario's digit run, even for Luigi's award; that is the
original's own quirk and is reproduced.

**f28cca5: the star palette below the level.** CODE_03AD74's
`LDA YPosHi / CMP #$02 / BPL CODE_03AE00` cycles the star palette with no
test of the star timer. The port gated it on the timer.

### Collision.cpp

**26e6643: four divergences.**
- CODE_03E3DC's wall case is `JMP CODE_03E6B5` (ROM bytes `4C B5 E6` at
  $03E3F0). A floor probe that lands inside a wall ends the routine. The
  port pushed the player out and went on into the side probes.
- CODE_03E6C8's `CPY #$01 / BPL` is a sign test of XSpeed - 1, so an X
  speed of exactly $80 is not pushed. The port pushed it.
- The single-block stripe goes at `$1701 + (uint8)(lo + 1)`. The port
  used `$1702 + lo`, which differs only at the wrap.
- Scratch: the probe's $05, the push's $00, the vine snap's $E4/$E5, and
  the stripe writer's $00/$01/$03/$04/$05.

### PlayerGraphics.cpp

**fd0e188: the swim stroke.** CODE_03FC01's `LDA ControllerABXYHeld /
ASL / BCS` tests bit 7. After the controller remap that bit is the
**jump** button. The port tested bit 6, the run button, so a player
holding jump froze on one swim frame once the stroke timer ran out.
Also $01 in CODE_03FB7E's row loop.

### Fireballs.cpp

**825b714: the breath bubble.** CODE_03B793 has no RTS. `STA $079E` runs
straight into CODE_03B7BF's rise step (ROM bytes `8D 9E 07 A4 07` at
$03B7BC). The port split them, so a water level's first bubble didn't
rise on its first frame. Also scratch: the fireball's $00/$02, the
hitbox clamp's $01/$02, the contact test's $06/$07, and the fireball
loop's $01.

### Blocks.cpp

**3eb49da: the coin popup's edge check.** CODE_05DB89's USA arm calls
CODE_05DCBA twice with Y still at the popup's base. CODE_05DCBA only
writes the first two size entries (ROM bytes `99 00 0C 99 04 0C` at
$05DC6F). So when the right pair nears the screen edge, the *left* pair
is shrunk again: a retail quirk. The port had corrected it.

UpdateYPosition now records the scratch its callers stage ($00, $02,
$01, $07). Also CODE_03BE7D's $00, the coin's $01 and the popup's $04.

### LevelEnd.cpp

**4991c61:** scratch only. SMB1_DrawFlagSpriteTile's $E4-$E9 and $DD,
CODE_05CBE5's $E4/$E5, and CODE_05CC6C's last colour. The rest matched.

---

## M3 Unit 1 (2026-09-23): Sprites.cpp

**5186d78:** scratch only. CODE_03C4FA leaves the spawn limit in
$07/$06. CODE_03CB2B leaves the multi-spawn's ID, Y and next X in $01,
$00 and $02/$03. The rest matched, including the castle-maze check and
both dispatch tables.

---

## M3 Unit 2 (2026-09-23): SpriteCollision.cpp

Fixed in **540aac8**. All behavioural items were confirmed against the
listing.

### Behavioural

1. **A Goomba on a bumped block** (`HandleNormalSpriteLevelCollision`;
   CODE_03E768 → CODE_03E784).
   - The asm is `CMP #$06 / BNE CODE_03E784 / JSR CODE_03E90C`, then
     `LDA #$01 / JSR CODE_03E07E`, falling into CODE_03E789/CODE_03E79D.
   - CODE_03E90C is a JSR ending in RTS. After the kill (Y speed $FC)
     the ROM re-queues score 1 and runs the bounce. That moves the Goomba
     up 2 more and **overwrites the Y speed with $FD** ($FF on a water
     level). The status stays dead.
   - The port returned after the kill.
2. **The A that CODE_03E789 tests.**
   - Below ID $15, A is not the sprite ID. It is what CODE_03E07E
     returns: 1 if the score was not raised, otherwise the low byte of
     (XPos16 - $42), because CODE_03E084 ends `SEP #$20 / STA
     ScoreSpr_XPosLo,x / PLY / RTS`.
   - A distance byte of $09 or $0D-$10 therefore turns the enemy into a
     Koopa (`AND #$01 / STA SpriteID,x`). That is a rare retail quirk.
   - SetScoreSprite now returns A.
3. **The Piranha kill adds $19** (SMB1_KillSprite). `CMP #$0D / BNE /
   LDA YPosLo,x / ADC #$18` has no CLC, and the CMP just matched, so the
   carry is set. The port added $18.
4. **Bowser's defeat never spawns the contact puff.** The routine opens
   with the USA *if* arm, `LDA #KickShell / STA SoundCh1`. The defeat
   path then reaches `JSR CODE_03E07E / LDA SoundCh1 / CMP #KickShell /
   BEQ CODE_03DDBD`. The sound is already KickShell, so it branches past
   `SMB1_InitializeContactSprite`. The port set the sound and spawned
   the puff unconditionally.
5. **The second-Bowser search never compares slot 0** (CODE_03DD56).
   `LDX #$08 / LDA ID,x / DEX / BMI / CMP #$2D / BNE`: for slot 0 the
   BMI exits before the CMP. The port looped 8..0 inclusive.
6. **The ledge status table is indexed by the whole status** (CODE_03E85B
   `TAY` of $29,x). For statuses of 8 and up (bit 7 clear) the ROM reads
   the code after DATA_03E72C. Indices 0-$10 are `01 01 02 02 02 05 10
   F0 B5 29 29 20 D0 F1 20 D8 E8`. The table itself produces status $10
   (from status 6), which then reads **$E8**. The port masked with
   `& 7`. It is now transcribed through index $10.
7. **The sprite-vs-sprite overlap test had its sides swapped** (the
   CODE_03E0E6 loop). The asm is `TXA / ASL / ASL / ADC #$04 / TAX / JSR
   CODE_03EAB9`: X is the *other* slot's hitbox, and Y is this slot's
   (from CODE_03E2F7). The port passed them the other way round. The
   test is not symmetric when a box wraps, and it also left the wrong
   value in `scratch06_`.
8. **The touched-bit tables are indexed by the raw slot.** `AND.w
   DATA_03E0B6,x` / `DATA_03E0BD,x` with X = $9E. Slots 7 and 8 read on:
   the bit table into the clear table ($7F, $BF), and the clear table
   into CODE_03E0C4's `LDA $09` ($A5, $09). The port wrapped with `% 7`.
   A multi-spawn can fill slots 7 and 8, so this is reachable.

### Scratch (fixed)

- The hitbox's $00/$01.
- The cull's $00-$03.
- The wall probe's $EB counter, which ends at 0.
- The Hammer Bro arm's $00 = 0.
- The score sprite's $E4/$E5 and $ED/$EE.

### Left as they are

- `kBowserRevealedEnemy[world & 7]` and `kStompedShellWakeTime[flag ? 1
  : 0]`. The ROM masks neither, but the world is always 0-7 and the flag
  only 0 or 1.
- CODE_03FD39's `STX $00`. It lives in the shared screen-position
  primitive in Player.cpp, so it belongs to a Player.cpp pass.

### Faithful

- CODE_03E9CC/CODE_03E9DB (masks $48/$44), CODE_03EA0D, CODE_03EA1A and
  CODE_03E2ED.
- The level collision's entry checks, CODE_03E7D6-CODE_03E84A,
  CODE_03E851 (apart from item 6), CODE_03E86D, CODE_03E894,
  CODE_03E8CA, CODE_03E8D8, CODE_03E8E1, CODE_03E903-CODE_03E925 and
  CODE_03E92C.
- The dispatch, HP and woozy logic of CODE_03DCD5; CODE_03DD1F,
  CODE_03DD65 and CODE_03DD75.
- CODE_03DDFA-CODE_03DE42 and CODE_03DF6C.
- CODE_03DE55/CODE_03DE90/CODE_03DEA4, including the kick path and the
  USA arm of DATA_03DE51.
- CODE_03DF15/CODE_03DF1E/CODE_03DF2F/CODE_03DF44, CODE_03E034,
  CODE_03E03D and CODE_03DF4D.
- CODE_03DFA6/CODE_03DFD4/CODE_03DFF1/CODE_03E012/CODE_03E02F (USA $FB)
  and CODE_03E043.
- CODE_03E04F/CODE_03E07E/CODE_03E084.
- CODE_03E143-CODE_03E1D8.
- CODE_03DC03: the CPY-carry threading and the exempt IDs.

---

## M3 Unit 3 (2026-09-23): SpriteGraphics.cpp

Fixed in **1a403bc**. All six tables match the ROM byte for byte. None
of the three divergences is reachable in retail.

### Behavioural (latent)

1. **CODE_03F0DD's world test was inverted.**
   - The ROM bytes at $03F0F1 are `C9 15 D0 10 C8 AD 5F 07 C9 07 B0 1D
     A2 A2 A9 03 85 EC D0 15`, that is: `CMP #$15 / BNE / INY / LDA
     world / CMP #$07 / BCS CODE_03F11A / LDX #$A2 / LDA #$03 / STA $EC /
     BNE CODE_03F11A`.
   - Effective ID $15 (what Peach and Toad are drawn as) keeps its tiles
     from world 8 on and gets Toad's tiles ($A2, frame 3) below that.
     **Neither** path is animated, and the `INY` there is dead.
   - The port did the opposite, and animated the low worlds through
     DATA_03EEC4[1].
   - It can't be reached: ID $35 is diverted by CODE_03EF27, and the $15
     generator is never drawn.
2. **The Podoboo's tile cycle falls through** (CODE_03F142-CODE_03F188).
   After the six tiles it does `LDX $9E` and falls into the flip, the
   mirror and the size bits. The erase check there even names the
   Podoboo. The port returned. It can't be reached: the Podoboo draws
   through CODE_05EA89, and the level preview's tables ($05EB9C,
   $05EC41) contain no Podoboo.
3. **The Bullet Bill's tile index reaches 15.** `LDA DATA_05CB38,x` with
   X = `($0F4F,x >> 2) & $0F`. Frames 10-15 read CODE_05CB42's own
   opcodes (`8B 4B AB 5A BD 46`). The port wrapped with `% 10`. It can't
   be reached, because the counter resets at $24.

### Scratch (fixed)

- $00-$05 from the tile-pair writer, including the final advanced $02.
- `STZ $04` and $0E12-$0E15 from the size-bit routines (only those
  routines read them).
- The shell overlay's $E0 and $E4.
- The Peach/Toad bob's $DD.
- The Podoboo's $E4-$E7 and the Bullet Bill's $E4/$E5.

### Left as they are

- The port does not wrap OAM offsets at 8 bits. The slot offsets from
  DATA_039D70 are at most $D8, so it makes no difference.
- The bank-$05 comments give label addresses, not ROM addresses:
  CODE_05EA89 is really at $05EA38 and CODE_05E8CA at $05E879 (both
  -$51). CODE_05CB42 is unshifted.

### Faithful

- The dispatch in SMB1_GenericSpriteGraphicsRt, CODE_03EF1E and
  CODE_03EF27.
- CODE_03EF3C through CODE_03F11A, apart from item 1.
- CODE_03F12D, including the carry from CODE_05E8CA and the `$F9`→`$F0`
  clamp.
- CODE_03F188 through CODE_03F295.
- The size bits in CODE_03F2AF, and the row hides in CODE_03F313 (slot
  10 uses slot 9's entry).
- CODE_05E8CA, CODE_05EA10, CODE_05E9AB, CODE_05EA89 and CODE_05CB42.

---

## M3 Unit 4 (2026-09-23): SpritesEnemies.cpp

Fixed in **8908f6a**. Every table matches the ROM. Items 1-5 are
reachable in play.

### Behavioural

1. **A Lakitu's Spiny has X speed 0, facing 1** (CODE_03C7F9, around
   listing line 10389).
   - `JSR CODE_03C707` ends in CODE_03C726's `LDA #$00 / STA $A1,x / STA
     $043D,x / RTS`, so the following `STA XSpeed,x` stores 0, and the
     `CMP #$00 / BMI` leaves facing 1.
   - The listing flags this itself: "lakitus throw spinies with no X
     speed".
   - The port's comment said it kept the bug, but its code wrote the
     computed speed.
   - SMBLL differs: its CODE_0DC5E1 clears with `STZ`, so A keeps the
     facing's 2 and SMBLL's Spinies get X speed **2**.
2. **The slow-player branch uses the wrong value.** `LDY PlayerXSpeed /
   CPY #$08 / BCS / TAY / ...` makes `TAY` take the *chase speed* in A,
   so the branch gives ± the chase speed. The port used ± the player's
   speed. It was hidden behind item 1.
3. **ResetLakitu (CODE_03C74E) is `LDA #$00 / STA $06D1 / JSR
   CODE_03C700 / JMP CODE_03CBFA`.** CODE_03CBFA is `LDA #$03 / STA
   HitboxSizeIndex,x / RTS`. The port applied CODE_03CA32's respawn
   state instead (hitbox 8, Y high 1, exists, $0402 and the status), so
   a Lakitu from the sprite list had the wrong hitbox. The respawn path
   does those writes itself.
4. **A failed hammer spawn still counts the timer down.** `STA $03A2,x /
   JSR SMB1_SpawnThrownHammerRt / BCC CODE_03CE9B`, where CODE_03CE9B is
   `DEC $03A2,x`. The port left the timer at the full delay.
5. **The Blooper's `ADC #$10` has no CLC** (CODE_03D0C6). The carry is:
   - 0 when the facing was not re-picked (the dispatch's `ASL` of ID $07
     cleared it);
   - 1 on an odd slot that re-picked (`TXA / LSR`);
   - on an even slot that re-picked, the high-byte borrow of
     CheckPlayerPositionRelativeToSprite.

   The port always used 0.
6. **The flying Cheep-Cheep's tables are indexed by the whole nibble**
   (CODE_03D3A5). Y is 0-15 but the tables have 5 entries, so the ROM
   reads on. Real bytes:
   - DATA_03D38D: `F8 A0 70 BD 00 00 00 00 20 20 B5 29 29 20 F0 08`
   - DATA_03D392: `00 00 00 20 20 B5 29 29 20 F0 08 A9 20 9D 57 02`

   The `ADC #$10` is 8-bit, so SubYSpeed ≥ $F0 wraps to index 0. The
   port used `% 5` and an int add. The stored byte is dead, because the
   chain rewrites $0257 before drawing.
7. **The hammer's speed table is indexed unmasked.** `LDX $47,y / DEX /
   LDA DATA_03BB94,x`, so a facing of 0 would read the previous byte,
   $06. The port masked with `& 1`. It can't be reached.

### Scratch (fixed)

- ChaseSpeedTowardsPlayer's $00 (the step count) and $01-$03 (the
  speeds).
- The Hammer Bro's hop $00.
- PiranhaPlantMain's $00 (the stop point).
- The Parakoopas' $00/$01. ParakoopaMoveHorizontally's `STA $00` is read
  back by CODE_03DB8A.
- DrawHammerSprite's $E4/$E5.

### Not yet written (low priority)

- The Swimming Cheep-Cheep's $02/$03.
- InitGeneratorSprite's `JMP ($0004)` pointer in $04/$05.
- The Podoboo draw routines' $00-$04 and $EB-$F2.

### Faithful

- **Inits:** InitHammerBro, InitBulletBill, InitSwimmingCheepCheep,
  InitPodoboo, InitPiranhaPlant, InitBouncingParakoopa (USA $F8),
  InitVerticalParakoopa (its carry-less `ADC` enters with carry 0),
  InitHorizontalParakoopa, InitGeneratorSprite and InitRemoveGenerators.
- **ThrowSpinyFromLakitu**, apart from items 1-2.
- **ChaseSpeedTowardsPlayer**, including the Lakitu turn-around's early
  return and the USA `CMP #$19`.
- **Mains:** HammerBroMain (apart from item 4), HammerBroStartHop,
  HammerBroWalk, SpawnThrownHammer, ProcessHammerSprite (apart from
  item 7), HammerPlayerContact, BlooperMain/BlooperFloat (apart from
  item 5), BulletBillMain, SwimmingCheepCheepMain, PodobooMain,
  PiranhaPlantMain, all three Parakoopas and LakituMain.
- **Drawing:** DrawHammerSprite and all three Podoboo lava routines.
- **Tables:**
  - DATA_03BB8B/94 is really at $03BB83/$03BB8C (-8).
  - The hammer tables are really at $05DCEB (-$51).
  - The lava tables are unshifted.

---

## M3 Unit 5 (2026-09-23): SpritesScenery.cpp

Audited in two halves by two subagents (lines 1-1117 and 1118-end),
every behavioural item re-verified against the listing and, where noted,
the ROM bytes. One more (the vine probe) was found by hand while reading
SMBLL's copy -- the part-B audit had classed VineMain faithful. All
tables match the ROM.

### Behavioural

1. **The pulley's rope snap acts on the running slot** (CODE_03DB17).
   `TYX / JSR CODE_03FDCB` -- and CODE_03FDCB ends `LDX $9E / RTS`, so
   only the offscreen call uses the partner. The score sprite, its X/Y,
   `$47 = 1` and one speed clear land on the running slot; CODE_03DB30's
   `STA ...,y` clears the partner's. The next frame the running slot sees
   `$47 != 0` and CODE_03DB3A drops **both** halves. The port wrote all
   of it to the partner (whose main exits on its status bit 7), so
   nothing fell and the snap re-fired every frame. Reachable on every
   pulley level.
2. **The rope stripe's window uses the camera X's low byte**
   (CODE_03D9B0, `LDA.b $42 / LSR x3 / STA $F3`). The port shifted the
   16-bit `$42/$43`, corrupting the window start, the `& $20` wrap test
   (and so whether `$F6` is written) and the skip compare past the first
   256 pixels. Reachable on any pulley past the first screen.
3. **The rope row steps down 8 for a *negative* sign** (CODE_03DAC2,
   `PLA / BPL CODE_03DAEC / TXA / ADC #$08`). The port had it inverted,
   so every rope stripe landed a tile row off.
4. **The cannon smoke's hide uses the six-entry stride** (CODE_03C26A,
   ROM `8A 0A 0A 0A 85 E8 0A 18 65 E8` at $03C265): X*8 + X*16 = X*24
   bytes. The port used slot*12 and parked the wrong OAM entry for
   launcher slots 1 and 2.
5. **The vine's two loops run nine times** (CODE_05DAFF `LDX #$09 ...
   DEX / BNE`, CODE_05DAC3 `LDX #$08 ... DEX / BPL`; ROM confirmed). The
   port ran ten and wrote a tenth entry belonging to the next sprite's
   OAM block.
6. **The vine's Map16 probe had its arguments swapped** (CODE_03BA7F,
   `LDX #$0A / LDA #$01 / LDY #$1B / JSR CODE_03EB83`; CODE_03EB83 is
   `PHA / STY $04 / LDA DATA_03EB42,y`, so Y is the probe index). The
   port called `ProbeLevelTile(0x01, 0x1B, 0x0A)` -- probe 1 -- and
   wrote the climbable tile into the wrong cell.
7. **A generated sprite's SubYPos is 0** (CODE_03CAF7, `JSR CODE_03C9E8
   / STA SubYPos,x`; CODE_03CA32 ends `LDA #$01 / ... / LSR / STA $0402,x
   / STA status,x / RTS`, A = 0). The port wrote the row's Y. Every
   generated swimming Cheep-Cheep and Bullet Bill.
8. **The springboard's plate table is indexed unmasked** (`LDA $070E /
   TAY / DEY / ... ADC DATA_03B98D,y`). A freeze during a squash lets
   $070E climb past 4 and the ROM reads on (`20 CB FD AD 47 07 ...`);
   the port wrapped with `& 3`. Low.

### Scratch

Fixed: the rope window's `$F3`/`$F4`/`$F5`; the side hit's `$00` even
without a push. Still unwritten (low): the firebar routines' `$00`-`$07`,
`$ED`, `$EF`; CODE_03D8F1's `$07`; CODE_03E201's and CODE_03E21E's `$00`;
CODE_03D958's and CODE_03D922's `$00`; CODE_03DAC2's `$00`-`$02`;
CODE_03DBC1's `STA $00`; the dead CODE_03FE1E call's `$04`-`$07` and
CODE_03FEC5's `$04`/`$0E12`-`$0E15` in DrawGirderPlatform; the coin-heaven
cloud's `$DD`-`$E0`/`$E4`-`$EA`; DrawPowerupSprite's `$00`-`$05`/`$07`;
the whirlpools' `$01`/`$02`; the cannon smoke's `$E4`-`$E6`; the vine
draw's `$00`/`$02`/`$DD`/`$E4`/`$E5`; SpawnFlyingCheepCheep's
`$00`/`$01`; SpawnFirework's `$00`.

### Left as they are

- `DecomposeFirebarAngle` masks `DATA_03D1CF`'s index with `& 3`. Only a
  frozen firebar whose reused slot carried a Y speed over `$1F` could
  read past it.
- `kPlatformFallOffset`'s fourth byte is now the ROM's `$A8`, but the
  `& 3` mask stays: a lift's `$03A2` is only ever 1 or 2 here.
- `DrawAndTestPowerup`'s `wrapped` arm (CODE_03BE29) has no caller.
- `DrawPowerupSprite` masks the power-up type with `& 3` -- equivalent in
  SMB1, where the type is 0-3 (SMBLL's is not).
- ProcessBulletShooters' comment says the `SBC #$00` runs with the carry
  set; it is clear (the `CMP #$06 / BCS` fell through). The result is
  right.

### Faithful

The firebars (CODE_03C946, $03C81E, CODE_03D8F1, CODE_03D1E1,
CODE_03D25E, CODE_03D2BB/CODE_03F48B); every platform and lift init;
GirderLiftMain, GirderPlatformMain, DATA_03CDD4; CODE_03EA04, the rider
checks CODE_03E1E7/E201/E21E, CODE_03E25F/E298; the snaps
CODE_03E2BC/E2CB/E2CE; CODE_03DBDE, CODE_03DBF6, CODE_03DB81,
CODE_03DBD3, CODE_03C16B/C16F, CODE_03DB54, CODE_03DB97, CODE_03DB8A,
CODE_03DBB5, CODE_03DBC1; the pulley apart from items 1-3; the girder
and lift drawing; the coin-heaven cloud (the overlapping 16-bit stores
re-derived); Peach/Toad and the warp zone; the whirlpools and
$048378's gradient; the springboard apart from item 8; the vine's init
and growth; the power-up's main, draw and exit; the bullet shooters and
their smoke's draw path (the 16-bit `LDA $0EB5`); the whole goal object
(timer into score, the castle flag); the fireworks; and the generators
apart from item 7.

## M3 Unit 6 (2026-09-23): SpritesBowser.cpp and SpritesEffects.cpp

Two subagents: one on Bowser's behaviour, the bridge and the fire
(SpritesBowser.cpp lines 1-610), one on his drawing, the lava splash,
the score popup, the contact puff, and the two Cutscene.cpp draws the
sprite engine reaches (Toad's bag and `DrawPeachInFinalCastle`). Bowser's
behaviour half came back with no behavioural divergence at all.

### Behavioural

1. **The lava splash's last step reads past its tables** (shape 4).
   CODE_05D4F2 draws steps 0-5 (`LSR / LSR / CMP #$06 / BCS`) from index
   step*8, so step 5 reads indices 40-47 of the 40-byte DATA_05D563 and
   DATA_05D58B. The tables are contiguous in the ROM ($05D563, $05D58B,
   $05D5B3), so that step's X offsets are DATA_05D58B[0-7] (`F5 F5 F8 F8
   F1 F1 F4 F4`) and its Y bytes DATA_05D5B3[0-7] (`28 68 ...`, drawn at
   `+$D8`: Y $00 and $40). The port wrapped with `% 40` and drew step 0's
   geometry again. Reachable: every castle's first splash (Bowser falling
   after the axe, or anything else `$02FC` names). `$02F9` is never reset
   by the routine, so later splashes in the same level stay past step 5.
   **Mesen check:** what tile `$37` at Y `$00`/`$40` looks like there.

### Scratch (fixed)

The bridge step's `$04` (column) and `$05` (2), with
`SMB1_InitializeBridgeSegmentSprite`'s `$E4`; CODE_03D70B's `$00` (the
step); CODE_05CD01's `$E4`-`$E9` (frame, the two screen-X words, the size
bit, and the trail's overwrite); `SMB1_BowserGFXRt`'s `$DD`, `$DE` and
the three column words `$E4`-`$E9`; the bridge draw's `$E4`-`$E8`
(`$E7` the running OAM offset); the lava splash's `$DD`, `$E4` counting
down, `$E7`/`$E8` and `$E9`; CODE_038B3D's `$E0`, `$DD` and `$DE`/`$DF`;
the bag's `$00` and CODE_04FCFD's 16-bit `$01`.

### Left as they are

- `kBridgeSegmentColumn[broken % 15]`: unbounded in the ROM, unreachable
  past 14 -- at `$0F` the status becomes `$40` and the segment step is
  never taken again.
- `kBowserFireTile[frame % 3]`, `kBowserFireTrailTile[frame % 6]`: `$0F58`
  is written only by CODE_05CD01, which resets it at frame 3.
- `kBridgeRowOffset[... % 11]`, `kBridgeTiles[... % 72]`,
  `kPeachCastleTile[state % 7]`: the frames and states never pass the
  tables.
- `unknownRAM009E_` is registered 16-bit, so `= slot` also zeroes `$9F`
  where the ROM's `STX.b $9E` does not. The same convention runs through
  the whole port and nothing reads `$9F`. `scratchF1_` likewise.
- CODE_03D679's momentary `$9E` = partner slot is not modelled; nothing
  runs in between that could see it.
- `DATA_038B19`/`DATA_038B31` actually sit at `$038B0C`/`$038B24` (this
  stretch of bank $03 is `-$0D`). The bytes were right; the comments are
  now corrected.

### Faithful

Bowser's init and CODE_03C946; his main (the killed branch and its
`$E0` wipe, the turn timer, the charge test, the pace step with its
unsigned `$06DC` compare); CODE_03D60B/CODE_03D639 (hammers from world
index 5, the hop); CODE_03D647 (fire in worlds 1-5 and 8, checked
against ROM bytes); CODE_03D679/CODE_03D6D4/CODE_03D6F9; the bridge
init and destruction and CODE_03D4EA; the fire's spawn CODE_03C976, the
mouth spawn CODE_05CCB1 (its `BCC`/`INY` drift pick), the flight
CODE_03D70B and the generator main; CODE_05CD01's geometry and size
bits; `SMB1_BowserGFXRt` (the asymmetric row pick, the six entries, the
`+$2A` facing half, the ninth-X bits, the mouth-at-phase-6 launch, the
on-his-back flip); the woozy stars; the crumbling bridge's copy and
segment draw; `SMB1_CheckIfBowserTouchedLava`'s exits and search;
the score popup (the `$0B` cap with its `CPX #$09`, the `CMP #$2B` on
the pre-DEC timer, the OAM pair search, the size bits); the contact
puff's init and its three stages; Toad's bag and CODE_04FCFD; Peach's
castle draw (the discarded carry in the size byte is right). Three
comments were wrong and are corrected (the hammer and fire worlds, and
CODE_05CCB1 named as CODE_03C9FE).

## M3 Unit 7 (2026-09-23): the palette engine (LevelGraphics.cpp)

`SMB1_HandlePaletteAnimations` ($05E410, the -$51 region) and the four
routines under it, audited by a subagent against the listing *and* the
cartridge's own code bytes at $05E3BF-$05E4D7 and $05E587-$05E634.
**No behavioural divergence.**

### Scratch (fixed)

CODE_05E65F's `$E4`/`$E5`: 8-4's thunder assembles the flash colour
there before storing it.

### Left as they are

- The coin and question-block counters wrap only at exactly 3, as the
  ROM does. A value of 3 or more on entry would have the ROM read past
  its tables where the port's C++ array index is out of range. Nothing
  but this routine writes `$0E74`-`$0E76`, and the WRAM wipe zeroes
  them, so that value is unreachable.
- The `% 64` / `% 32` / `% 16` on the cave and thunder indices never
  wrap (their largest indices are 61, 31 and 15).
- One comment named the coin tables in the wrong order. The code was
  right; the comment is fixed.

### Faithful

The entry, the coin cycle, the `$0E20` gate, the area dispatch (`$00`
and `$1B` skip even the question block; `$21` thunder; `$09` bonus room;
`$19`/`$1A` cave), CODE_05E492, the bonus room, the cave, and the whole
thunder path (the Peach exit, the RNG test on `$07B8`, the sound only in
player state 8, the fade, and the packing with blue ORed in as a word).
The update-entire-palette flag is written in exactly the ROM's cases.
All twelve tables were byte-checked at their shifted addresses.

## M4 Unit 2 (2026-09-23): Pause.cpp

Two subagents, one on the pause check, the window and the menu, one on
the letters, the ending's copy of the menu, the hard-mode restart and
the save. Both decoded the cartridge's own code bytes as well as reading
the listing. **No behavioural divergence.**

### Scratch (fixed)

The menu's `$F2` (the pad byte); `SMB1_DrawPauseMenuLetters`'s `$00`/`$01`
counters (`$C0`/`$80` on exit); `SMB1_SaveGame_Main`'s running sum in
`$00`/`$01`, the raw life counts in `$04`/`$05` and the hard-mode byte in
`$02`.

### Left as they are

- `RewriteWindowSpan`'s wrap: its comment said the run-off writes "land
  in ROM". They would not: `STA.l $7FF000,x` carries into bank `$80`,
  whose low half mirrors WRAM and the PPU/DMA registers. The port computes
  the same 24-bit addresses, and the audit traced the crossing as
  unreachable (the ending's fade clears `$0B75` and `$1680` first). The
  comment now says so.
- `DrawPauseMenuCursor`'s `% 3` and the save's `currentCharacter_ & 1`:
  guards the ROM does not have, on values every writer keeps in range.
- `RestartInHardMode`'s comment named `SwapToOtherPlayer` as `$0F0B`'s
  reader; its readers are the level loader's. Fixed.

### Faithful

The pause check (every early exit in order, the debounce and the hold);
`CODE_05DE82`'s four calls (decoded as `-$51` targets); the window's
initial rectangle, including the USA two-player-ending arm; both graphics
queues (`$38B000` and `$07B800`); the state dispatch; the iris open and
close; the span rewrite; the menu (the other-player pad at the ending,
Select before Up before Down, the sound only on a real move, the Start
exits and both `SaveGame` calls); the hold and the `JML` to the shell;
`FinishPauseMenu`; the letters and the panel; the ending's menu init and
its APU wait; `CODE_05EBAB`; the whole save (the player choice, the
"only moves forward" test, the checksum's carry chain); and the top score.
All three tables were byte-checked at their shifted addresses.

## M4 Unit 3 (2026-09-23): the game-over screen (Cutscene.cpp)

`SMB1_GameMode03_GameOverScreen` and its routines, audited by a subagent
against the listing and the cartridge's code bytes at `$03A0A8-$03A22B`
and `$048650-$0486DE`.

### Behavioural

1. **The two-player score wipe ran off its arrays** (shape 4).
   CODE_0486B8 (`LDA DATA_0486D9,y / TAX / LDY #$07 / STZ $07DA,x /
   STZ $07CE,x / INX / DEY / BNE`) runs X 6..12 when Luigi is out,
   zeroing `$07D4-$07DA` and `$07E0-$07E6`. The port indexed its two
   12-byte arrays with X, so index 12 was past both: a Debug build's
   checked `operator[]` aborts, and a Release build zeroed the timer's
   hundreds digit (`$07E9`, by member layout) instead of `$07E6`. Now
   written by flat address. Reachable in any two-player game where Luigi
   gets game over while Mario still has lives.

### Left as they are

- Save-and-quit sets `exitToShellRequested_` and returns, so the frame's
  OAM compress and VBlank still run once where the ROM's `JML` never
  returns. The shell's reset reinitialises the PPU; the demo's exit has
  the same shape. Not changed.

### Faithful

The dispatch, state 0, the one-player menu (the pad OR, Up winning over
Down, the silent edges, the `$0F8A` hold before Start, the sounds, the
world-9 skip), the cursor, the confirm (the clear order, the USA
`LDY #$11` wipe, the save before the quit), `CODE_03A1EF`, and the
two-player screen apart from the wipe. All four tables at their labels.

## M4 Unit 4 (2026-09-24): the cutscene (Cutscene.cpp)

Two subagents over the whole end-of-castle cutscene (the game-over screen
and the Peach/Toad draws were audited in Units 3 and M3 Unit 6), against
the listing and the cartridge's own code bytes. Both pointer tables were
decoded from the ROM (Toad's 7 states, Peach's 15 with no `$0F` in the USA
build).

### Behavioural (latent)

1. **The walk's scroll step skipped the screen-edge clamp.**
   `CODE_03AE82` does not return: it ends `LDA #$08 / STA $07A1 /
   BRA CODE_03AED8`, the tail that pins the player inside the screen and
   clears `$03A1`. The port had put that tail only in `ScrollLevel`, so
   the cutscene's direct call (`Cutscene_WalkRight`) never ran it. Now its
   own routine, `ClampPlayerToScreenEdges`, which the scroll step ends in
   and `ScrollLevel` runs only when nothing scrolled -- once per frame on
   every path, as in the ROM. Probably unreachable in retail (the camera
   moves at the walk's own top speed), but structurally wrong. The same
   split was made in SMBLL, whose `CODE_0DACAA` ends `BRA CODE_0DAD07`.

### Scratch (fixed)

`$00` in CODE_04D8C3 (character << 2), CODE_04DED5/CODE_04DF17 (the last
tile's palette bit) and the heart (`$0F89 >> 2`); `$00`/`$01` in
CODE_04DC7D (the dispatch's target address). Not written: CODE_04871F's
`$0B80-$0B99` and the `$4202/$4203` multiply (nothing else reads them),
and CODE_03AE82/CODE_03FE1E's own scratch.

### Faithful

Everything else: the dispatch and both tables, both graphics loads, the
walk's USA thresholds, the scripted input, the ending uploads, the Toad
states and speech, the Peach states, the mushroom, Peach's movement, the
close-up's three variants, the heart, the Luigi tile patch, the Layer 3
slide and PUSH START, the timer count, the finish, the window setup and
the circle generator (its 16-bit radius compare included). Every bank-$04
table, the SMAS circle data and the window HDMA table byte-checked. Two
comments about the window table's layout were wrong and are fixed.

## M4 Unit 5 (2026-09-24): Toad's per-world scenes (CutsceneToad.cpp)

Two subagents over the whole file, against the listing and a disassembly of
the cartridge's own bytes for `$04EE26-$04FD73`. This file had been
checked before only against an independent second transcription
(`toad_model.py`), which cannot catch a misreading both copies share --
and that is what the audit found.

### Behavioural

1. **World 6's fall clamp read the wrong `$02`.** CODE_04F605 sets only
   `$00`/`$01` before `JSL CODE_03C18F`, so CODE_03C193's `CMP $02 / BMI`
   clamps Toad's fall speed against whatever `$02` holds. On hardware that
   is `$03`: SMB1_VBlankRoutine's `LDA #DATA_0399C5>>16 / STA $02` (bytes
   `A9 03 85 02` at `$038333`, again at `$038346`) runs every non-lag
   frame, the SMAS NMI wrapper restores only `$00`/`$01`, and nothing
   between the NMI and the scene rewrites it. The disassembly flags the
   line itself ("Changing this will also affect the world 6 toad
   cutscene!"). The port's VBlank never wrote `scratch02_`, so the clamp
   ran against the previous frame's player-draw leftover (around
   `$C0-$E0`, a negative speed): Toad shot upward instead of making a
   49-frame arc. Reachable in every world-6 castle. VBlankRoutine now
   writes `$02 = $03`. Both the probe's `--toad` staging and the model
   had the same blind spots: `$02` staged at 0 and Toad at Y `$C0`, where
   CODE_03C6C0 puts him at `$B8`, so the staged world 6 landed on its first
   frame and never reached the clamp. Both now stage `$B8`, and set
   `$02 = $03` each frame as the VBlank does. Port vs model: identical
   over 400 frames x 13 world indices x both sizes. SMBLL's VBlank does
   the same with its own bank, `$0F`.

### Scratch (fixed)

CODE_04F9FC's `STA $02` (the pose) and CODE_04FA7B's `$00`/`$01` (the
bag state's routine address). Not written (never read before being
overwritten): the dispatch's and CODE_04FBA4's `$00`/`$01` pointers,
the banner's `JMP ($0000)` leftovers, `DrawSpin`'s final `$00 = 0` and
`DrawFinale`'s last sparkle tile in `$00`.

### Left as they are

- The world index clamp to 12 before the two 13-entry tables (the ROM
  would read past them; SMB1's worlds are 0-7, and world 8 never gets
  here). SMBLL reaches index 12 legitimately and it is in bounds.
- The `& 1` on `$0B9D` (only ever 0 or 1) and `DrawToadPose`'s unchecked
  pose index (every caller passes 0-7).
- One comment gave the wrong reason the fourth Toad's Y is unclamped
  (an explicit `LDA $0238 / SEC / SBC #$24` reload); behaviour is right.

### Faithful

The dispatch and init, the chassis (CODE_04FD66, CODE_04FD29,
CODE_04F9D5, CODE_04F9FC, all four bag states), and all seven scenes
apart from item 1. Every table byte-checked; the bank-$03 `JSL` resolves
to `$03C187` (the known -8 shift).

---

## From the SMBLL audit (2026-09-24): six shared divergences

SMBLL's own audit (`docs/SMBLL_AUDIT_LOG.md`, step 3) read SMBLL's
changed and new routines against its listing, following each into the
code it shares with SMB1. Six of its findings are in code both games
have, and SMB1's listing has the same instructions in each case.

### Behavioural (fixed)

1. **A springboard does not creep the screen.** `UpdateXPosition`
   returned 0 for slot 0 while `$070E` was set. CODE_03C0BC is
   `LDA $070E / BNE` to the `RTS`, so A = `$070E` (1-4), and the caller's
   `STA $06FF` scrolls by it: the retail creep on a springboard.
   (`Player.cpp`)
2. **The swim frame's tile, for a pose below `$28`.** `((pose - $28) >> 2)
   + 8` was computed as an `int`, so pose 0 gave `$FE`. The ROM's 8-bit
   `SEC / SBC #$28 / LSR / LSR / CLC / ADC #$08` gives `$3E`. This shows
   for a big player falling underwater. (`PlayerGraphics.cpp`)
3. **`$06A0` got the whole starting screen.** The ROM does `AND #$01`
   before the four `ASL`s (both listings), so it is `$00` or `$10`. An
   even starting screen of 2 or more put the first column in the wrong
   half of the Map16 buffer, so after a death past an even-page
   checkpoint the leftmost column had no collision. (`GameModes.cpp`)
4. **Column rows past 12 were dropped.** `ColumnTile`/`SetColumnTile`
   returned 0 or skipped the store, and the comment said "0 in
   practice". It isn't: row 13 is `$06AE`, the hammer-owner slot, and a
   tree-top stalk built at row 11 reaches it. Rows past 12 now go to
   real RAM. (`LevelLoad.cpp`)
5. **The pulley's rope snap cleared the wrong slot.** CODE_03FDCB
   returns Y = 1, and CODE_03E07E keeps it with `PHY/PLY`, so
   CODE_03DB30's `STA ...,y` zeroes sprite slot 1's speeds. The port
   zeroed the partner's. (`SpritesScenery.cpp`)
6. **The coin knocked out of a block took the wrong carry into its Y.**
   The four `ASL`s of `$06` run *after* the slot search (CODE_03BC7B), so
   the `ADC #$20` always takes bit 4 of `$06`. The port let the search's
   carry through when coin slot 8 was busy. (`Blocks.cpp`)

### Scratch (fixed)

- The stripe uploader (`UploadStripeImage`) leaves `$03-$07` as the next
  frame sees them. The shell's NMI wrapper restores only `$00/$01`.
  (`Game.cpp`)

### Regressions

The eight SMB1 traces are byte-identical. None of them reaches a
springboard, a swimming big player, an even checkpoint, a row-11 tree
top, a pulley snap or a busy coin slot, which is why these survived.

## WRAM migration Phase 2 (2026-09-24): the scratch bytes $00-$07

`scratch00_`-`07_` and `layer2Column00_`/`01_` became views onto bus
`$0000-$0007` (docs/WRAM_MIGRATION_PLAN.md, hazard 1). A read-before-write
survey of every use found no behaviour change, and the gate agrees: 154/154
identical with the raw `$00-$07` digest column masked. That column moved
in the 60 SMB1 runs, by design: it used to read the bus's DMA-fill staging,
and now reads the scratch bytes themselves (e.g. the VBlank's `$02 = $03`).

### Now faithful (no reader depended on the difference)

- **CODE_039F3E's page-0 wipe zeroes `$00-$07` on the cartridge.** The
  port's unregistered scratch members used to survive it. No read
  consumes the zeros before a write.
- **The three DMA fills leave `$00 = 0`** (`ClearLayer3Tilemap`,
  `ClearTilemapsAfterFadeOut`, `ClearTilemapsForPreview`, each
  `STA $00`/DMA). No `$00` read can follow one before a write.
- **`BufferLevelColumn` leaves the Layer 2 column address in `$00/$01`**,
  as the ROM does, where the port used to leave `$20`/`$40` and a stale
  `$01`. Nothing reads it afterwards.

### Scratch gap (left alone)

- `CODE_049BBC` also leaves `$02/$03` (`STA $02`, a 16-bit count down
  from `$0020`) and `$04/$05` (`STX $04`, the Map16 index), and the
  port's `EmitLayer2Columns` writes neither. Nothing reads them before
  writing them.

---

## Files not yet audited

The remaining SMB1 files will be audited the same way when their SMBLL
units come up:

- **Only partly read so far:** LevelLoad.cpp, LevelGraphics.cpp,
  LevelText.cpp, Layer2.cpp and GameModes.cpp.
