# AP2: the cross-game features in Archipelago's logic

AP1 (`docs/AP1_PLAN.md`) made Archipelago mode play everything a
Randomizer-mode seed can within one game, and its gate passed on
2026-10-01: a real local multiworld, played by the user. AP2 brings in what
crosses games, which AP1 deliberately refused (AP1 §9):

1. **Levels from other games (R4)** -- a slot playing another game's level.
2. **Guest enemies (R5) and guest players (R6)** -- what is reachable may
   depend on who plays a level (SMB2's characters and bricks, for example).
3. **Characters as items** -- receiving "SMB2 Peach" unlocks her (randomizer
   plan §7).

Each part is its own unit, in that order. Part 1 is below; parts 2 and 3
were designed with the user on 2026-10-08 ("2-3" below).

## 1. Levels from other games

**What already worked** (R4, `docs/RANDOMIZER_PLAN.md` §4.4): a level-map
entry naming another game's level (`Catalog.h`'s `ForeignContent`: `$8000 |
game << 12 | index`) makes the host start a detour into it, played by that
game's own character; its result moves the host on as its own level's end of
that kind would. Checks made inside a detour reach the file through
`Cartridge::TakeChecks` (AP1.2b), and the item caps reach the detour's module
because `UI::ApplyGameOptions` runs every frame.

**The option.** The APWorld's `level_shuffle` gains `other_games`: the run's
games share one pool. Every level the run plays is dealt to one slot, once,
by kind (`normal`, `world_boss`, and SMB3's `mid_boss`, which no other game
has, so fortresses only trade among themselves -- their Boom Boom locks
always work). Themes are not matched (the APWorld does not offer it).
This is the port's own `GenerateRun` pool rule.

**slot_data.** Every game's `level_shuffle` is `"other_games"` and its
`level_map` holds `ForeignContent` values for other games' levels. The port
checks the maps as one pool (`Randomizer::ValidSharedLevelMaps`: each level
once, by kind, a slot outside the run's worlds left alone, every game of the
pool with a map) and deals the Mario randomizer's characters again over them
(`DealRunCharacters`), so a slot playing another game's level gets one of
that game's characters.

**The logic.** A level's locations sit in the region of the slot it plays
in, whichever game's (`SMASWorld.host_of`): that game's world region, or its
SMB3 map cell, behind that slot's own unlock. SMB3's map events for a slot
playing another game's level need only the slot's unlock (no other game has
needs). SMB3's own location needs travel with its levels (flight, a tail, two
Starmen), since the item caps reach a detour.

**The P-Wing.** SMB3's P-Wing is used from the map's inventory, and a detour
starts straight in its level, so an SMB3 level played from another game's
slot can never have it. Its P-Wing spots (5-6's coins, 5-Tower's blocks when
they are locations) are then left out as locations. (The alternative would be
a port enhancement: start the detour with the P-Wing's effect when the file
holds it.)

**1-3's secret house** is a location only where SMB3 plays 1-3. It is
reached by sprite `$07`'s warp, an in-level area change (exit `$05`,
`CODE_29E228`, into the tileset-7 room), which a detour should follow like any
pipe -- but that was never checked. **Open:** staging the warp (the sprite's
own writes, poked) killed Mario at once in the house -- natively in SMB3 as
well as in a detour -- by a time-up: `CODE_209B19` zeroes a tileset-7 room's
timer, an exit skips the header's time setting (which would set
`Level_FreezeTimeLimitFlag` for a house entered from the map), and the house's
Toad (sprite `$34`, whose init sets the flag) never spawned. Either the
staging misses something the real path has, or the port's exit-`$05` path has
a bug. Pinning Mario onto the sprite to let it fire for real did not trigger
it. The way to settle it is the cartridge's own code on the 65816 oracle
(`Tools/Smb3Probe`), as its own task; until then the logic keeps the house
where the native path has always taken it.

**Checks.** `RandomizerCheck --only apothergames` (a shared pool's maps from
slot_data, characters of each content's game, five refused maps), the
APWorld's `TestLevelsFromOtherGames` (one pool by kind, the slot_data
encoding, a level located in its host slot behind its unlock, the P-Wing spots
and the secret house -- both over seeds until the level has played at home and
away, since the test base's seed is random) with Archipelago's generic checks,
and the fixture player "Fifth" (all four games, `other_games`, the Mario
randomizer) through the real generator into records. A/B: without the
character re-deal, without the cross-game placement, without the P-Wing rule
and without the secret-house rule, their checks fail.

**An SMB3 level in another game's slot reported the wrong clear (fixed
2026-10-22).** A tester's report: SMB2's 1-2 slot held SMB3's 4-6, and 4-6's
clear never reached the server. In a detour SMB3 plays the level it is given
(`RandoPanelSlot` is -1 when `foreign_`), but `CheckEnterLevel` still ran the
panel through SMB3's own level map, so the check was whatever SMB3's shuffle
had dealt 4-6's panel -- another level's location, and 4-6's never. It now
skips that map in a detour, as the pick does. SMB1, The Lost Levels and SMB2
report from the content's own coordinates and never had this.
`RandomizerCheck --only detourguest` (`CheckDetourSmb3ClearCheck`: SMB2's 1-1
holding 4-6, SMB3's own 4-6 panel dealt 1-1; without the fix 1-1's clear is
reported).

## 2-3. Other games' enemies and characters: the decisions (the user, 2026-10-08)

What the logic could not see decided the shape. The port deals each slot's
character from the seed, so the APWorld never knows who plays a level; and
another game's character in an SMB2 level can pluck nothing, carry no key,
dig no sand and throw nothing, while every SMB2 boss (Birdo's eggs, Mouser's
bombs, Wart's vegetables) is beaten by throwing.

1. **Characters: pick from the received ones.** Each game's own Mario is
   always playable. The other characters, any game's, are items; at a level's
   start the player picks among the ones received. The logic never needs a
   character other than Mario, so nothing about what each character can do
   enters it: the characters are useful items, never progression. This
   replaces AP1's §10.0 (characters stay in their own games) once it lands.
2. **Enemies from every game** become an option (part 2a below), with the
   same conservative logic as the same-game shuffle.
3. **SMB2's levels: build the abilities.** Other games' characters get
   SMB2's pluck, carry, throw and dig in SMB2's levels (SMB2's guest host), so
   they can finish them -- keys, bosses and all.
4. **Order:** the enemies, then the characters.

Units:

| # | What | State |
|---|---|---|
| 2a | Enemies from every game in Archipelago | done 2026-10-08 |
| 2b | SMB2's abilities for other games' characters (pluck, carry, throw, dig) | done 2026-10-08: R6 plan §20 |
| 2c | Character items and the picker; AP1 §10.0 lifted | done 2026-10-08 |

### 2a. Enemies from every game (done 2026-10-08)

The port's generator already dealt them (`EnemyShuffle::AllGames`, R5);
only Archipelago refused. Now:

- **APWorld:** `enemy_shuffle` is a choice -- `off`, `own_game`,
  `all_games` -- and an older YAML's `true`/`false` still means own game/off.
  slot_data sends it per game.
- **Port:** `Archipelago::ParseSlotData` reads `"all_games"`, and
  `RecordsFromArchipelago` no longer refuses it: the records are the
  Randomizer-mode run of the same settings, guests flagged in each enemy map
  (`kEnemyFlagAllGames` and the guest games of this build). Archipelago mode
  reads them through the same `ActiveRecord` as Randomizer mode, so the
  guests spawn exactly as R5's checks have them.
- **Logic:** unchanged, and the same for both shuffles. What the shuffle must
  not take is never shuffled (SMB2's Trouters and other rides, bosses and
  what their fights need: `ProgressionEnemies`), and the one location a
  shell could be needed for, 6-3's beanstalk brick, needs a tail under
  either.
- Tests: `RandomizerCheck --only apfiles` (slot_data's `all_games` is the
  Randomizer-mode run with guests in its enemy maps; it used to be on the
  refused list), `--only apworld` (fixture "Fifth" has all four games on
  `all_games`), the APWorld's `TestEnemiesFromAllGames` and
  `TestEnemyShuffleTrueIsOwnGame`.

### 2c. The characters as items (done 2026-10-08)

The user's calls (2026-10-08): a stored default plus L/R at each level's
intro; SMB2's Luigi, Toad and Peach locked until received like everyone else;
and with the random character, a random received one at each level start.

- **Items** (`Randomizer/Items.h`, `ItemKind::Character`, the argument the
  character's `CharacterIndex`): one per character, in his own game's list,
  named as `CharacterName` ("SMB1 Luigi", "SMB2 Peach", "SMB3 Mario"), useful.
  `Unlocks::characters` holds them. Each has a notice sprite from the ROM
  (`Randomizer/ItemSprites.cpp`): SMB1's and The Lost Levels' small standing
  pose, SMB2's head, SMB3's map figure -- each source read off the running
  game where the tables were not enough.
- **Who may play** (`PickableCharacters`): a level of game G allows G's own
  Mario and every character received, any game's.
- **The picker's rules** (`Randomizer::CharacterPicker`, in the engine so the
  checks can drive it): at an intro's first frame the pick is the file's
  "playing as", or with the random character a random allowed one; L and R
  step through the allowed; the pick then holds for the level that follows,
  a detour included (a pick not allowed there plays as its game's Mario). A
  choice is kept as the file's "playing as" -- its own Mario as "each level's
  own" -- except under the random character. A detour long after any intro
  (SMB1's foreign slot, which shows no preview) rolls its own.
- **Intros** (`Game::TakeLevelIntro`, `Cartridge::TakeLevelIntro`, nothing in
  a detour): SMB1's and The Lost Levels' level preview (`Level_State00` and
  the preview's wait, where `LevelPreviewIntro` plays the pick and redraws
  the preview's player when he changed), SMB2's character select, SMB3's map.
- **SMB2's select** (`Options::selectable`, `selectWanted`): its d-pad
  passes over locked characters, the picker can move its cursor, and its own
  move picks the character under it. It is never forced to a character.
- **The file** (APST layout 3): `ArchipelagoLink::characterItems` (0 none, 1
  picked, 2 picked at random, from slot_data's `character_items` and the
  games' `random_character`) and `playingAs`. A file tied before this takes
  the mode when it next connects.
- **Who plays** (`UI/SaveModes.cpp`): `ActiveCharacters` (the pick's game:
  every slot his; another game's: its Mario), `ActiveGuestPlayer` (another
  game's pick as the guest player) and the detour's `ForeignPlayerSource`
  read the pick. `ServiceCharacterPicker` runs it once a game frame;
  `DrawCharacterPicker` (`UI/ItemToasts.cpp`) shows "Playing as ..." with the
  pick's sprite at the top of the picture during an intro.
- **slot_data:** `character_items` (format 1, an added key: an older APWorld
  sends none, which plays as before). With it the records deal no
  characters (`RecordsFromArchipelago` turns the random character off in
  their settings).
- **APWorld:** `character_items` (on by default), the characters in the pool
  -- a game's own Mario only in a run of more than one game, where his item
  lets him into the others' levels -- never progression. `random_character`
  means a random received character when the items are on.
- **AP1 §10.0 lifted:** other games' characters play in Archipelago mode,
  but only through the picker; slot_data's cross-game cast and "always play
  as" are still refused.

Tests: `RandomizerCheck --only characteritems` -- the catalogue and the
unlocks, the picker's rules (first pick, L/R round both ways and what is
kept, a not-received "playing as", the random roll over 200 intros and never
kept, a detour's roll and the map's pick held, SMB2's cursor both ways),
slot_data and APST, and the games: SMB1's preview and SMB3's map as intros,
SMB2's select passing over locked characters and following the picker, and
Luigi picked during SMB1's preview being the level's. The APWorld's
`TestCharacterItems`, `TestCharacterItemsOneGame` and
`TestCharacterItemsOff`. Not yet seen in the app: the banner and the L/R
feel at each intro, and a run played through with the picker.

## Filler (2026-10-01)

The user's SMB3-only test seed was nearly all 1-Ups: the pool's real items
are about a hundred, and every other location got one. The user's call:
SMB3's box items, any kind whatever the tiers held (using one stays capped,
the box offer), some 1-ups, and single coins and coin bundles.

- New catalogue items (filler, count 0): `<game> Coin` and `<game> 10 Coins`
  (`ItemKind::Coins`, the argument the amount) for every game, and SMB3's
  Super Mushroom, Fire Flower, Super Leaf, Starman, Jugem's Cloud, Anchor and
  Music Box (`InventoryItem`, `kSmb3BoxFiller`; not the suits, which are their
  own unlocks, nor the three reusable items).
- Each game counts coins its own way: SMB1 and The Lost Levels as a coin is
  picked up (`GivePlayerCoin`: the score, a life at 100), SMB2 into the
  level's Bonus Chance count (kept to 99), SMB3 into `$0422`, which
  `CODE_29E6E0` pays out on the map as in a level. A box item goes into both
  players' boxes once, like a suit.
- The APWorld's filler: a game of the run, then weighted 1-up 2, coin 3, ten
  coins 2, and SMB3's box items 3 between them. The notice for a coin item is
  SMB1's spinning coin (The Lost Levels' colours for its own; SMB2 and SMB3
  borrow SMB1's for now).
- Checks: `--only apcaps` (coins counted in SMB1, SMB2 and SMB3; a filler Fire
  Flower one in each box with no tier for it), `--only itemsprites`, the
  APWorld's `TestFillerMix` (an SMB3-only seed with coins: under a third
  1-Ups, every filler kind dealt).

**Found on the way** (the user's SMB3-only test, 2026-10-01): a reusable box
item (the P-Wing, the Hammer, the Warp Whistle) arrived twice -- the restock
put one in, and the one-time delivery every box item goes through put
another. `Game::ApplyArchipelagoItem` now leaves the reusable ones to the
restock alone, and `--only pwing` counts copies (it counted "has one"): 12
copies with the fix off, 6 with it on.
