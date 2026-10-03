# The counted item box

The user's design (2026-10-01): an enhancement toggle that replaces SMB3's
item box -- 28 slots of single-use items -- with **one slot per kind, each
with a count**, and, in a multi-game run, **slots for the other games'
items**, which give that game's power-up when used. It is meant to work with
levels from other games (AP2) and with a future custom overworld for
multi-game modes, which will have its own view of the same inventory and
simply leave SMB3's items out when SMB3 is not in the run.

## Decisions (the user's, 2026-10-01)

- **Toggle:** an enhancement in every mode, off by default in Normal and
  Randomizer modes, always on in Archipelago files.
- **A seed fixes it** (the user, 2026-10-01: switching it mid-run makes too
  many problems): a Randomizer seed keeps the box as the toggle stood when
  it was made, and a multi-game seed with SMB3 always has it.
- **Other games' items come from** Archipelago filler (per-game box items)
  and, in multi-game Randomizer seeds, SMB3's Toad house chests.
- **A power-up used from another game's slot** goes to every character of
  that game (as unlocks do).
- **SMB2's items:** a Mushroom starts its next level with one more heart
  filled (not a new container); a Starman starts it with star power.

## Design

- **The inventory is the file's, not SMB3's**: `kind -> count`, kept with
  the file (Archipelago's store, or the EX block). SMB3's map box is its
  first view; the custom overworld will be a second.
- **Kinds:** SMB3's thirteen (its own item ids 1-$0D), SMB1's and The Lost
  Levels' Super Mushroom, Fire Flower and Starman, SMB2's Mushroom and
  Starman. The reusable three (P-Wing, Hammer, Warp Whistle, in Archipelago)
  are slots without a count.
- **SMB3's box stays the cartridge's.** Its 28 slots, cursor, paging, use
  dispatch and compaction run unchanged. The port mirrors the inventory into
  the slots -- one slot per kind held, in a fixed order -- and reads every
  change back as a count change (a kind's occurrences in the slots against
  what was mirrored): a use removes one, a Toad house chest or the king adds
  one. Both players' boxes show the same inventory.
- **Counts and other games' icons** are drawn as guest objects (libSoup
  `GuestObj`, sprites outside OAM, the enhancement path's tool): a count
  badge on each icon's corner, and another game's item in its own game's
  graphics (decoded from the ROM, as the item notices are). Another game's
  item sits in the slot as a placeholder id the engine never dispatches.
  Since a tester's report (2026-10-02) it is drawn the way SMB3 draws its own:
  outlined unless the cursor is on it, then in its colours, blinking while an
  item is in use. The outline is built from its sprite (its darkest colour and
  its silhouette's edge) in the colour of SMB3's own outline tiles. A badge in
  its top-right corner (1 SMB1, L The Lost Levels, 2 SMB2) tells SMB1's and
  The Lost Levels' alike-drawn items apart. Both are in guest bank 60.
- **Using another game's item** is intercepted before the dispatch (where
  the box offer already hooks in): its power-up goes into every character's
  profile of that game (`Store::SetPowerUp`), and a Starman (or SMB2's
  Mushroom) becomes a start effect for that game's next level. Archipelago's
  tier caps still apply.

## Progress

**Units 1-3 (SMB3's own items), 2026-10-01.**

- `Randomizer/Inventory.h`: the kinds (game << 8 | item), their order and
  names. The store keeps the file's counts as an `'INVT'` chunk after the EX
  block -- now loaded and saved in every mode, Normal included; an empty
  store writes no tail, so a file that never used the box is unchanged.
  Erasing a game's file on game select drops its kinds.
- The toggle: Enhancements > SMB3 > Item Box > Counted Item Box
  (`gEnhancements.SMB3.CountedItemBox`), shown on and locked in Archipelago
  mode (`UI::CountedBoxOn`). `UI::ApplyGameOptions` hands SMB3 the file's
  inventory every frame; `Cartridge::TakeInventoryChanges` hands the changes
  back (kept across a dropped module, as checks are).
- `SMB3/Inventory.cpp`, `Game::SyncCountedBox`: on the map, between the
  box's own steps, the slots are compared with what was last mirrored (each
  player's box against the mirror, summed: a use or a chest touches one box)
  and the differences become count changes; then the view is written back to
  both boxes, and an open box redraws its row (`CODE_29DB90`'s step). The
  first time -- a module just started, or the toggle just turned on -- only
  what is extra counts, the fuller of the two boxes (Archipelago used to put
  every item in both), which converts a cartridge box into counts. A reusable
  item (Archipelago's P-Wing, Hammer, Whistle) is shown whenever received and
  never counted down; `RestockBoxItems` stands aside.
- Archipelago's SMB3 box items and suits go straight into the file's
  inventory (`ApplyArchipelagoItems`), whatever is running.
- `Game::DrawCountedBoxNumbers`: while the box is open, each visible slot's
  count (to 999) in the status bar's own digits, centred under its icon in the
  box's bottom border -- guest objects on libSoup's new **overlay layer**
  (`PPU::SetOverlayObjs`: a second set beside the Director's, drawn in front
  of it within `kMaxGuestObjs`), from guest bank 62: this frame's VRAM with
  the digits ($290-$299, BG palette 0) copied in as sprite tiles. The
  cartridge clears the overlay with the tints on every game switch.
- Check: `RandomizerCheck --only countedbox` (Normal mode with the toggle:
  the cartridge's box counted when it turns on, a chest's item counted, items
  from the file shown, the counts drawn under the icons and gone when it
  closes, a real use -- X, Right, A -- making Fire Mario with the slot kept and
  3 left, the chunk round trip, and off again). A/B: without the write-back
  every one of them fails. With `--shots`, `counted_box_open.ppm`.

**Unit 4 (other games' slots) and Unit 5a (Archipelago filler), 2026-10-01.**

- Another game's kind sits in SMB3's box as a placeholder id the cartridge has
  none of: $0E up, in the inventory's order (SMB1's Mushroom, Fire Flower,
  Starman, The Lost Levels' three, SMB2's Mushroom and Starman).
  `LevelEngine::BoxGuests` (null unless the counted box is on) makes the
  cartridge's own box routines leave it alone: `CODE_29DA2A` draws it as an
  empty slot, `CODE_29DF1D` hides the cursor's copy over it, and
  `ProcessUsedReservePowerup` asks `Game::UseGuestBoxItem` instead of its
  dispatch -- allowed, it is used as a Starman is (sound, out of the box, the
  box closed); not, the "wrong" buzz.
- Its icon is drawn over the slot as a guest object from bank 61, built once
  from its own game's sprite (`Randomizer::ItemSpriteTiles`, decoded from the
  ROM: SMB1's and The Lost Levels' mushroom, Fire Flower ($D6/$D9 mirrored)
  and star, SMB2's red mushroom ($AC in the heart's palette) and Starman).
- A use is the app's to carry out (`Cartridge::TakeInventoryUses`,
  `Randomizer::ApplyInventoryUse`): a Mushroom or Fire Flower raises every
  character of its game in the file's profiles; a Starman waits for that
  game's next level (`InventoryPendingKind`), which SMB1 and The Lost Levels
  arm at `Level_State02_EnterLevel` and SMB2 at its checkpoint load, through
  each game's existing detour start-with-star; the game reports it taken
  (`TakeStartEffectsUsed`). Archipelago's caps for that game decide whether
  it may be used (`Options::boxGuestPowerUpCap` / `boxGuestStar`).
- **SMB2's Mushroom** (the user, 2026-10-01): each one a heart container for
  SMB2's next level, filled, up to the two extra SMB2 allows -- as many as fit
  are taken as the level is entered (after its preview), the rest wait.
  `Game::boxHearts_` holds them for the level: Archipelago's heart refill
  (`LoadCheckpointHP`, which rewrites the containers from the items) adds them
  on top; they last through a death's retry, as SMB2's own do, and go at the
  level's end (`CODE_118BED`) -- or on a death with Keep Extra Hearts, which
  the settings' tooltips point out makes them matter less.
- Archipelago filler: `<game> Super Mushroom` / `Fire Flower` / `Starman`
  (`InventoryItem` with the game's own number) go straight into the file's
  inventory; the APWorld deals them only with SMB3 in the run.
- Checks: `--only countedbox` (other games' items as placeholders, drawn in
  their own sprites with counts -- `counted_box_guests.ppm` with `--shots` --
  the cursor hidden, a Flower used into both SMB1 profiles, a Starman used
  into a waiting start; and SMB1's and SMB2's next levels starting with star
  power, or none when nothing waits), `--only apcaps` (an Archipelago SMB1
  Fire Flower in the inventory and SMB3's box), the APWorld's
  `TestBoxItemsWithSmb3`/`WithoutSmb3`.

**Unit 5b (multi-game chests), 2026-10-01.** The user's answers: a seed
setting decides how many chests trade (none, some -- a quarter --, half or
all), and a multi-game Randomizer file always has the counted box on.

- The setting is `Randomizer::ChestShare`, bits 2-3 of SMB3's
  `logicEnhancements` (`SeedSettings(..., chestShare)`, set only for a
  multi-game seed with SMB3 and another game); the seed panel shows it as
  "Other games' items in Toad houses" for such a seed.
- **Generator version 12** deals it: `DealChests`, its own stream (tag
  `$F2`) after the characters, into `Record::chestMap` -- a kind per chest,
  22 houses x 3 in `Smb3ToadHouses()` order, 0 for the chest's own item,
  only from the run's other games' box items. A record with chests is
  layout 2 (`kRecordLayoutChests`); one without stays layout 1, so older
  files read and write as before.
- In play, `CheckEnterLevel` takes the house's panel (`chestPanel_`) while
  the map still holds the player's position (the level clears it), and
  `BoxGuests::chestItem` answers `CODE_23DD8F`'s pick with the placeholder
  (`Game::ChestGuestItem`; never with Archipelago's own chest items). The
  chest sprite's tiles are hidden and the item rises in its own game's
  sprite on the overlay, blinking where the cartridge's does; the box's
  read-back puts it in the file's inventory.
- Checks: `--only countedbox`'s last section -- the shares (0, 14, 29 and
  66 of 66 chests on one seed), only the run's games, none for a one-game
  seed, the record's round trip and its seed code; then world 1's first
  house in a multi-game file, whose middle chest gives SMB1's Fire Flower
  (`multi_chest_rising.ppm`), counted on the map. Before the panel fix the
  same run gave SMB3's own item, drew nothing and counted 0 (the A/B).

**The seed fixes the box (2026-10-01).** `SeedSettings(..., countedBox)`
puts the toggle into SMB3's settings as `logicEnhancements` bit 4
(`Randomizer::kCountedBoxBit`, `CountedBox`; the description says "Counted
item box", and a seed code carries it). A multi-game seed with SMB3 and
another game has the box without the bit, so its settings bytes -- and so
its deal, which hashes them -- are unchanged. `UI::SeedCountedBox` reads the
running Randomizer file's SMB3 seed, and `CountedBoxOn` follows it over the
toggle; the Enhancements checkbox is greyed "(fixed by this file's seed)",
and the seed panel shows the same toggle for any seed with SMB3 (greyed on
for a multi-game one). Seeds made before the bit read as without the box.
Check: `--only countedbox`'s "fixed by the seed" section -- the bit in an
SMB3 seed only, and in play the four ways round (made with/without, toggle
on/off), the box following the seed each time.

**Unit 6 (switching), 2026-10-01.** Turning the box on counts what the
cartridge's box holds (the first-frame conversion). Turning it off asks
first: `UI::CountedBoxCheckbox`, the toggle on both the Enhancements page
and the seed panel, holds the box on until the player answers Yes to a
prompt that says what happens (the user's call). Then, the next time each
file reaches SMB3's map with the box idle and counts in its inventory,
`Game::UnpackCountedBox` writes them back as single items in the user's
order -- Warp Whistle, Hammer, P-Wing, Anchor, Jugem's Cloud, the suits,
Starman, Super Leaf, Fire Flower, Super Mushroom -- into both players'
boxes, as many as the 28 slots hold, and takes every box kind out of the
inventory: what does not fit, and every other game's item, is gone. A
waiting start (`InventoryPendingKind`) is not a box item and stays. Two
choices the user's list left open: the Music Box goes with the map's tools,
after Jugem's Cloud, and the suits go Hammer, Tanooki, Frog. Checks: `--only
countedbox`'s "turned off" (2 whistles, the two suits in order, a Starman,
5 Flowers and 18 of 20 Mushrooms in 28 slots, an SMB1 Fire Flower culled,
the waiting Starman kept) and the first section's own turn-off.

## Units

1. **The inventory model** (`Randomizer/Inventory.h`): kinds, counts, the
   file chunk, the toggle and its option plumbing.
2. **SMB3's box as its view**: the mirror and the read-back, both players,
   the reusable three, items entering from the cartridge's own routines.
3. **Drawing**: count badges and other games' icons as guest objects; the
   cursor's copy of the selected item.
4. **Other games' items used**: the hook, the profiles, the start effects in
   each game (SMB1/The Lost Levels Starman, SMB2's Mushroom and Starman).
5. **Sources**: Archipelago filler per game into the inventory; multi-game
   chests (a generator change, so a new version).
6. **Switching**: the toggle turned on with items in the old box, and off
   again.
