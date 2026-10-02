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

**Still to do:** Unit 4 onward -- other games' slots (their icons drawn as
guest objects, a placeholder id the engine never dispatches, the use
intercepted into the profiles and start effects) and the sources (Archipelago
filler per game, multi-game chests).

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
