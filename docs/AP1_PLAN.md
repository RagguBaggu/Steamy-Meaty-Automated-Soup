# AP1: Archipelago end to end -- plan

Draft, 2026-09-29. AP1 is the milestone after AP0 (the check catalogue) in
`docs/RANDOMIZER_PLAN.md` §9: **Archipelago mode end to end with same-game
shuffles**. That means the client, the APWorld and the items. This plan
turns §7 of that document into work, says what already exists, and lists
the decisions only the user can make (§10).

## 1. What "done" means

A player can:

1. make an Archipelago YAML for the SMAS world, choosing its games and
   options;
2. generate a multiworld with other people's games in it;
3. connect the port to the room from the Network tab;
4. play, with every check they make sent to the server, and every item
   anyone finds for them arriving in the right game;
5. reach their goal, which the server records.

It must survive quitting and reconnecting, playing offline and syncing
later, and a second machine picking up the same slot.

AP1 covers the same-game shuffles (R2 levels, R3 enemies) and the native
characters (R4 unit 6). Levels from other games (R4), guest enemies (R5)
and guest players (R6) join the APWorld later, as **AP2**. The logic for
those is a larger design of its own (§9).

## 2. What already exists (AP0 and the modes)

- **Archipelago mode**: its own save set, per slot name (`Save/ap/<slot>/`),
  Enhanced Save always on, and SMB3 levels always re-enterable.
- **Every location, named by its original place**, never by the slot it is
  played in:

  | Game | Locations |
  |---|---|
  | SMB1 | 679 |
  | The Lost Levels | 1,496 |
  | SMB2 | 358 |
  | SMB3 | 2,753 |
  | **Total** | **5,286** |

  The kinds are level clears, SMB3's Toad house chests (white and secret
  houses too) and Hammer Bros, every coin and item block, and SMB2's grass.
  IDs are `MakeLocation(game, kind, place, sub)` (`Randomizer/Checks.h`).
- **Reporting**: each game queues its checks (`Game::TakeChecks`, on in
  Archipelago mode), and the app keeps them per file (`CHKD` chunk).
- **The catalogue as JSON** (`Source/Randomizer/Catalog.json`, from
  `Tools/CatalogExport`, checked for staleness by RandomizerCheck). It holds
  the levels in slot order, every location and the enemy classes. **This is
  what the APWorld reads.**
- **Item-class colours on unchecked locations** (`SCOU` chunk,
  `Randomizer/CheckTints.h`), and the Archipelago icon for another world's
  item in an SMB3 chest.
- **Golden tables from a Python model of the generator**, pinned in
  RandomizerCheck. The model itself was never committed, so the APWorld does
  not reuse it: it makes its own level shuffle and the port deals the rest
  (§3, §11a AP1.2).

Missing at the start of AP1: the network client, the APWorld itself, items
arriving in the games, level access as progression, the goal, and the
`APST` chunk. (§11a says what has landed since.)

## 3. Shape

```
  Archipelago server  <--websocket-->  port (client, Network tab)
          ^                                   |
          | slot_data: the shuffle tables     | Record built from slot_data
          |                                   v
  APWorld (Python)                      the games, unchanged hooks
  reads Catalog.json                    (levelMap, enemyMap, characters)
```

- **The APWorld decides what its logic needs; the port deals the rest.**
  The level shuffle is decided at multiworld generation (Archipelago's
  logic places locations by it) and sent as each game's `level_map`. The
  options and a seed go in `slot_data` too, and the port's own generator
  deals what the logic never looks at -- enemies, characters -- from them
  (AP1.2, §11a). The port builds a `Randomizer::Record` per game, stored in
  the file, and every existing hook (level map, enemy map, characters,
  profiles) runs as it does in Randomizer mode. That is the main reason
  Archipelago stays cheap on the C++ side.
- **One catalogue.** The APWorld reads the exported `Catalog.json`, never a
  hand copy. A new table exported from C++ reaches both sides at once.

## 4. The client (in the port)

- **Library:** `apclientpp` (MIT), with `websocketpp` (BSD-3), `asio`
  (BSL-1.0), `nlohmann-json` (MIT), `valijson` (BSD-2) and OpenSSL 3
  (Apache-2.0) for `wss://`. All of those licences are GPL-3.0-compatible,
  but each is **verified from its own licence file and recorded in
  NOTICES.md** before it is added (the project's rule). Through vcpkg where
  a port exists, vendored otherwise.
- **Where:** `Source/Archipelago/` (new): the connection, the queues in both
  directions, and the `APST` state. It knows nothing of the games. The
  games know nothing of it: they already report checks, and they get a
  small "apply this item" entry point (§6).
- **The connection runs off the game thread**, and hands messages to the
  game thread once a frame. The game clock never waits on the network.
- **Protocol subset:** `RoomInfo`, `Connect` / `Connected` (`slot_data`),
  `ConnectionRefused`, `ReceivedItems`, `LocationChecks`, `LocationScouts`
  (for the item-class colours: this replaces the debug preview),
  `StatusUpdate` (the goal), `PrintJSON` (a message log), and `Bounce` for
  DeathLink.
- **The Network tab:**
  - server, port, slot name and password;
  - connect and disconnect;
  - the status and a message log;
  - DeathLink on or off.

  Connecting sets the slot, and with it the save set (already built). The
  Randomizer page's Archipelago field moves here, as §9 of the randomizer
  plan already says.
- **The `APST` chunk** (per file):
  - the server;
  - the slot;
  - the room's seed name (a file connected to one multiworld refuses
    another);
  - the index of the last item received;
  - the locations sent and not yet acknowledged (offline play: they go out
    on the next connection).

## 5. The APWorld (Python, for the Archipelago project)

- **Games and options (the YAML):**
  - the games in the run;
  - each game's level shuffle and enemy shuffle (§4-§5 options);
  - The Lost Levels' worlds;
  - the Mario randomizer, **within each game only** (decided 2026-09-29,
    §10.0);
  - access by world, level or both (§10.1);
  - "Everything", then each game's location kinds (§10.2);
  - the goal: all the run's games, any N, or chosen ones (§10.5);
  - DeathLink.
- **Generation:** it shuffles each game's levels itself (the rules the
  port's `ValidLevelMap` checks: kinds and pools kept, worlds kept for
  "within world"), creates regions and locations from `Catalog.json`, and
  writes `slot_data` format 1 (`Randomizer/ArchipelagoRun.h`): a seed, each
  game's options, and its `level_map`. The port deals enemies and characters
  from the seed.
- **Regions** (§7): a world of a game is a region, entered with that
  world's access item. A level's locations sit in the world of the *slot*
  the level plays in, which is how the level shuffle enters the logic.
- **Where it lives:** `APWorld/` in this repository (§10.8).

## 6. Items and where they land

Items arrive in any order, at any time, for any game in the run, including
one that is not running. Each is written at a **clean point**: a level's
start or the SMB3 map, never mid-jump. If its game is not running, it is
kept, persisted, until it is.

**Progression: access.** With the level shuffle on, access *is* the
progression (randomizer plan §7). The proposal is one item per world per
game, "SMB1 World 3" and so on: 8 + 13 + 7 + 8 = 36 progression items for
all four games. Levels are the alternative (§10.1).

How access shows in each game:

- **SMB1, The Lost Levels, SMB2 (linear games).**
  - Game select's level choice (Enhanced Save's, already built for SMB1 and
    SMB2; The Lost Levels needs it added) offers only the worlds the player
    holds.
  - Clearing the last level of a held world goes on to the next world if it
    is held. Otherwise it goes back to game select, where the player picks
    another held world or another game.
  - Starting worlds: world 1 of each game, or a random one (an option).
- **SMB3.** A world's map can be entered only if held. The throne room's
  "next world" goes to the next held world, else back to game select.
  Inside a world, SMB3's own locks and fortresses work as always.
- The **goal game's final world** (8-4, D-4, 7-2, world 8) needs its access
  item like any other.

**Useful and filler items:**

| Item | Where it lands |
|---|---|
| Power-up unlocks (§10.7, §10.9-12: SMB1/SMBLL progressive big/fire; SMB3 progressive big/fire/raccoon and the frog, tanooki and hammer suits; SMB2's two permanent hearts; every game's three Starman tiers) | The file's unlocks, which cap what a power-up found in a level gives; a received tier also goes into the current character's profile (profiles already persist per character between games, so this works even for a game that is not running). |
| 1-up / lives | The game's own lives count, at a clean point. |
| SMB3 inventory items (P-wing, warp whistle, clouds, music box, anchor, hammer) | SMB3's inventory, when a slot is free. The P-wing is in the pool; the whistle only goes to unlocked worlds (§10.6). |
| Coins | The game's coin counter (and its 1-up at 100). |
| Traps (optional) | A poison mushroom where The Lost Levels has one, a lost power-up elsewhere. The "Traps" option, default off. |

**Filler count.** With every pickup a location, 5,286 locations need about
5,250 filler items. Archipelago handles that, but it floods the other
players' worlds with this world's coins. §10.2 decides the default.

**The application layer:** one table per game of what an item does, as
(address, operation) entries where possible, which the WRAM migration
makes practical (roadmap §5). Code only where an item needs it (SMB3's
inventory, the profiles).

## 7. Checks, the goal and DeathLink

- **Checks:** already reported. Now they are also sent, and kept until
  acknowledged. A location already checked is not sent twice. The item
  colours come from real `LocationScouts` instead of the debug preview.
- **The goal (§10.4):** reported with `StatusUpdate` when met, and shown on
  the Network tab.
- **DeathLink:** a death in any game sends a `Bounce`. The foreign-level
  result protocol already has `died`, and each game already reports its
  deaths. A received one kills the current character at a clean point:
  SMB1's `HurtOrKillPlayer` with the kill path, SMB2's death, SMB3's death
  state.

## 8. Testing

- **A mock server in RandomizerCheck.** A small in-process stand-in speaks
  the protocol subset over a loopback socket, so the client is tested
  headlessly. It checks:
  - connect, `slot_data` and the record built from it;
  - items arriving, in and out of order, with the game running and not;
  - checks sent, and offline play resent on reconnect;
  - a different room refused;
  - DeathLink both ways.
- **The APWorld's own tests** (Archipelago's framework): every location
  reachable, generation deterministic, and `slot_data` round-tripped
  against the port through a fixture file.
- **Several SMAS players in one multiworld** (the user asked, 2026-09-29:
  other APWorlds have broken when their game appears more than once). A
  generation with two and three SMAS slots on different options must give
  each its own locations, rules and `slot_data`, and be deterministic. The
  APWorld keeps no per-player state in class attributes or module globals,
  never mutates the shared catalogue, and draws only from `self.random`.
  The port side needs nothing: the server tells slots apart, names are
  unique per multiworld, and saves are per slot name.
- **One real session** against a local Archipelago server, then one real
  multiworld. Those are the user's.
- **The faithful path stays byte-exact:** nothing runs outside Archipelago
  mode. `wram_gate.py`, `Smb3Probe --check` and the SMB2 frame check stay
  identical.

## 9. What waits for AP2

- **Levels from other games (R4)** in the logic: a slot's access is still
  its world's, and its content's locations move with it. The model already
  names every location by its original place, so this is logic work in the
  APWorld.
- **Guest enemies (R5) and guest players (R6):** a location's reachability
  may depend on the character. A guest who cannot break bricks, SMB2's
  characters and bricks, and so on. Of everything here, this needs the most
  design.
- **Characters as items** ("SMB2 Peach" unlocking her), from randomizer
  plan §7.

## 10. Decisions

**Decided (2026-09-29):**

0. **Characters stay in their own games.** In Archipelago mode the Mario
   randomizer deals only each game's own characters (SMB1's Mario or Luigi
   in SMB1, SMB2's four in SMB2, and so on). Characters between games --
   every game's cast (`GameSettings::anyCast`) and "always play as" another
   game's character (`playAs`) -- are not offered: they are still being
   play-tested and have shown heavy bugs. The APWorld has no option for
   them, and the port enforces it: the records it builds from `slot_data`
   (AP1.2) drop both settings whatever the server sends, and a check says
   so. This can be revisited once the cross-game characters are stable.
   **Revisited 2026-10-08 (AP2 2c):** other games' characters play in
   Archipelago mode as items, picked at a level's intro; slot_data's cross-game
   cast and "always play as" are still refused (docs/AP2_PLAN.md, 2c).
00. **The client is built into the port**, on the ImGui overlay, as the
    Network tab's Archipelago page, on `apclientpp` (was open question 7).

**Decided (2026-09-29, the user's answers to the rest):**

1. **Access: world unlocks, level unlocks, or both** -- a YAML option. World
   unlocks are one item per world per game (36 for all four); level unlocks
   one per level (185); "both" needs a level's world and the level itself.
2. **Locations: an "Everything" switch, then options per game**, which
   "Everything" overrides. Since 2026-10-02 each kind is its own on/off
   option (`smb1_coins`, `smb3_toad_houses`, ...), under a per-game "All
   Locations" switch (`smb1_all_locations`, ...) that overrides that game's
   kinds; a game not in the run has no locations whatever its options say.
   The defaults are the earlier per-game lists' (every game's clears, plus
   SMB2's Mushrooms and SMB3's Toad houses and Hammer Bros). The kinds each
   game offers:
   - SMB1 and The Lost Levels: coins, blocks, level clears;
   - SMB2: grass tufts, **Mushrooms** (new: the two per level that raise
     the life meter, AP0 did not have them), level clears;
   - SMB3: coins, blocks, level clears, Toad houses, Hammer Bros, and **1-3's
     secret house** (its own check; levels can be re-entered, so it is
     always reachable).
   - **White Toad houses:** the check fires when the house's condition is
     met in its level's content, wherever that content is played (its own
     panel, another SMB3 panel, or a detour from another game), and the file
     keeps a flag so the house then appears on that world's map the next
     time it is shown. The check never depends on the house spawning.
   - A Mushroom check's cap takes its item class's colour, like the other
     checks' tiles (a sprite, so it needs OBJ tints -- `PPU::SetBgTints` is
     BG only).
3. **Games in the run** -- a YAML option. It decides which games' checks
   exist and which games' levels the level shuffle covers.
4. **Start:** world 1 of every game in the run. (To revisit.)
5. **Goal:** beat all the run's games, any N of them, or chosen games. Each
   game's win is its final boss: SMB1's and The Lost Levels' last Bowser,
   SMB2's Wart, SMB3's Bowser.
6. **SMB3's warp whistle** only goes to unlocked worlds; the **P-wing** is in
   the item pool.
7. **Power-ups are items** (the user's list):
   - SMB1 and The Lost Levels: *progressive* power-up (1st: big, 2nd: fire).
   - SMB3: *progressive* power-up (big, fire, raccoon); *useful*: the frog,
     tanooki and hammer suits.
   - SMB2: *useful*: up to two permanent extra hearts (four in all once both
     arrive).
   - Every game: **the Starman starts unusable**, then three *useful*
     upgrades: half its normal time, normal, one and a half times.
8. **Where the APWorld lives: in this repository** (`APWorld/`), packaged
   as an `.apworld` per release -- one commit changes the catalogue, the
   port and the APWorld together, and the `slot_data` fixture is shared by
   both sides' tests. It can move to its own repository later (for
   submitting to Archipelago, whose repository is MIT: the folder would be
   relicensed then).

**Decided (2026-09-29, the items -- the user confirmed the proposals, with
two changes):**

9. **An unlock is a cap.** A power-up found in a level gives at most the
   tier unlocked (below the first unlock a mushroom gives nothing more than
   its points), and receiving an unlock also grants that tier at the next
   clean point. After a hit, power-ups work again up to the cap.
10. **SMB2's in-level Mushrooms are checks only;** the life meter's extra
    hearts come from the two items alone.
11. **SMB3's suits are three separate items**, not tiers of the progressive
    power-up (which stays big, fire, raccoon). Each works like a tier: found
    in a level or a chest it works only once held, and receiving one puts
    it in the inventory.
12. **An unlock applies to every character of its game:** SMB3's to SMB3
    Mario and Luigi, SMB2's to its four, SMB1's and The Lost Levels' to
    their Mario and Luigi. Never to another game's characters.

## 11a. Progress

**AP1.0 and the first half of AP1.1 (2026-09-29).** The user's calls: the
client is built into the port, on the ImGui overlay, as its own page --
**Network > Archipelago** in the menu's sidebar -- on top of the existing C++
client, `apclientpp`.

- **Dependencies**, each a pinned submodule under `ThirdParty/`:
  `apclientpp` and `wswrap` (MIT), WebSocket++ 0.8.1 and standalone Asio
  1.12.2 (the pair `ap-soeclient` pins as working together); from vcpkg,
  nlohmann-json, OpenSSL 3 and zlib; curl's CA bundle for `wss://`, copied
  beside the executable. Licences read from each component's own file and
  recorded in `NOTICES.md`. Schema validation is off (`AP_NO_SCHEMA`), so
  valijson is not needed.
- **`Source/Archipelago/Client`**: the connection (the slot connected as soon
  as `RoomInfo` arrives), a message log, the seed and `slot_data`, received
  items queued in order, checks sent. apclientpp stays inside `Client.cpp`
  (the `smas_archipelago` library, C++17, which this WebSocket++ needs).
  `poll()` is non-blocking -- name lookup, socket and protocol all run in it --
  so it runs once a frame from the UI (`UI::ServiceArchipelago`), not on a
  thread of its own as §4 first proposed.
- **The page** (`Source/UI/Sections/Archipelago.cpp`): server, slot name and
  password (the password is not saved), Connect/Disconnect, the status,
  the server's messages; then the slot's save folder and the locations
  checked, moved from the old Network > Main. Connecting switches to the
  slot's save set (the only way now: the separate slot box, and the check
  colours' ID-picked preview, were removed after the user tried the page).
- **`Tools/ApClientCheck`**: the client against a mock server (WebSocket++
  on localhost): connect, seed and `slot_data`, an item arriving, checks
  sent, reconnecting by itself after the server drops it, Disconnect, a
  refused slot left disconnected, and retrying with no server. 9/9. It
  caught a use-after-free: a refused slot's teardown ran inside apclientpp's
  own callback; it now waits until `poll()` returns.

**AP1.1 is done (2026-09-29)** with each file's multiworld:

- **`'APST'`** (`Randomizer::ArchipelagoLink`, in the file's tail beside
  `'CHKD'`): server, slot, the room's seed and the item index (the next
  `ReceivedItems` index wanted; AP1.3 advances it). A file is tied to a
  multiworld the first time it plays while the slot is connected
  (`UI::ServiceArchipelago`). A re-hosted room keeps its seed, so only the
  seed is compared, and the server and slot follow it. Unacknowledged checks
  need no list of their own: the file's `'CHKD'` has every check, and on
  connecting the ones missing from the server's `checked_locations` are
  resent (AP1.2).
- **A room with another seed** (the user's call): game select stops the file
  (`Boot::Options::archipelagoForeignMask`, from
  `Randomizer::ForeignArchipelagoFiles`, through the no-seed notice's
  `PendingRecordRequest`) and a notice explains it -- which multiworld the
  file is, why playing it here would mix the two -- with **Back (B)** and
  **Delete file X and start over** (a click, or Y held for a second). Starting
  over erases the file in all four games as the erase menu does, clears the
  store's file (`Store::ClearFile`) and ties it to the new seed, then the
  start goes ahead as a NEW file. Offline (no room), every file plays. A
  mismatched file already running when a room connects is not tied or synced
  (`UI::ArchipelagoFileSyncs`), and the Messages window says so once.
- The page lists which multiworld each file belongs to.
- `RandomizerCheck --only apfiles`: the chunk round trip, the mask, a file
  stopped and left unchanged on Back, and started over (every game NEW, the
  new seed, then SMB3 from world 1). A/B: with the shell's gate off, four of
  its checks fail.

**AP1.2 is done (2026-09-29): the slot's run, checks out, colours in.**

- **`slot_data` format 1** is written down in `Randomizer/ArchipelagoRun.h`:
  a decimal seed, and per game in the run its options by name
  (`level_shuffle`, `enemy_shuffle`, `random_character`,
  `lost_levels_worlds`, ...) plus an optional `level_map`. Unknown keys are
  ignored. `Archipelago::ParseSlotData` reads it (C++17, beside the client),
  and `Randomizer::RecordsFromArchipelago` makes the records: the options as
  one run blob, `GenerateRun` with the seed, so enemies and characters are
  exactly what a Randomizer-mode seed with the same settings deals.
- **The level map comes from the APWorld when it sends one**, because its
  logic places locations by it; the port only checks it
  (`ValidLevelMap`: every level once, kinds and pools kept, worlds kept for
  "within world", unplayed worlds untouched). This replaces §3's "the
  APWorld runs a Python model of our generator": that model was never
  committed (only its golden tables are, in RandomizerCheck), and the
  APWorld only needs to own the logic-relevant shuffle.
- **§10.0 enforced:** a cross-game character setting cannot be expressed in
  format 1, and `ArchipelagoSettings` forces `anyCast` off and `playAs` 0
  anyway. A/B: forcing every cast on fails both of its checks.
- **Game select** now starts an Archipelago file by itself only when it is
  tied to the connected room's multiworld (or offline) and has a record for
  that game (`Randomizer::ArchipelagoStartsToAsk`). Otherwise the app
  answers: a new file is tied to the slot and gets its records, then starts;
  or a notice says to connect first, that the game is not in this run, that
  the slot's settings cannot be played (a newer APWorld), or that the file is
  another multiworld's (AP1.1's notice). Every record hook
  (`UI::ActiveRecord` and the rest) now applies in Archipelago mode too.
- **A location's Archipelago ID is its catalogue ID** (`Randomizer/Checks.h`,
  a 32-bit `MakeLocation`), so no table maps between them.
- **Checks out:** while the running file is this multiworld's, every check it
  has that the server still lists as missing is sent -- new ones as they
  come, and on each (re)connection the ones made offline or never
  confirmed. A location outside the slot (a kind the YAML left out) is never
  sent.
- **Colours in:** on connecting, the slot's missing locations are scouted
  and each one's class (progression, useful, filler; a trap as progression or
  useful, fixed per location) goes into the file's `'SCOU'` chunk.
- Tests: `RandomizerCheck --only apfiles` (slot_data into records: the same
  run as a Randomizer seed, the character rule, the level map taken, and
  eleven refusals), `ApClientCheck` (the mock now answers `LocationScouts`
  and confirms checks with `RoomUpdate`: 12/12).

**SMB2's generic vases (fixed 2026-10-22).** A tester's report: the 1-up
grass in 1-2's first vase was not tinted and never sent. SMB2 builds a level's
generic vase -- its sublevel entry 4 -- into the first sublevel's region at
buffer screen `$0A` and plays it as sublevel 4 (`LoadGenericVaseLevelData`,
`SublevelID_X_X_GenericVase`); the scan decodes entry 4 as a sublevel of its
own, so the catalogue has that grass as "Area 5", screen 0. A pull inside a
vase was never recorded (only outside vases and subspace), would have been
screen `$0A`, and the tints skipped vases. Now a pull in a generic vase is
recorded and reported as sublevel 4's screen 0 (`Game::ReportPlucks`), and the
vase's frames are tinted from the room's own cells (`UpdateCheckTints`).
Subspace's grass, the level's copy, is still no check. `RandomizerCheck
--only vasegrass`: every level with a `$6E` vase top whose first area has one
(1-2, 2-1, 6-1) entered the game's way, its room's grass the catalogue's
sublevel 4; and 1-2's 1-up grass tinted and, pulled, sent -- both failing
without the fix. A vase entered from a level's start (no vase there) can loop
in SMB2's loader: a staging trap, not a path the game takes.

**AP1.2b is done (2026-09-29): the catalogue's additions.**

- **SMB2's subspace Mushrooms are checks** (`CheckKind::Mushroom`,
  `Smb2MushroomLocation(level, which)`: place = world << 8 | level, sub =
  which). `--scan-pickups` finds their tiles ($41, $42) with the grass, so
  they sit in `Pickups.inc` and `Catalog.json` (kind `"mushroom"`): 38 of
  them -- every level has two but 2-1 and 6-2, which have one. Collecting one
  reports it (`SMB2U::Game::ReportMushroom`, from the $3F pickup).
- **A Mushroom's cap shows its item's class.** libSoup has **OBJ tints**
  (`PPU::SetObjTints`: a tint and a 16-colour mask per OAM entry, drawn as
  BG tints are; nothing tinted by default). SMB2 notes which OAM entries each
  sprite slot drew (the GuGFX hooks, now also on with the check colours) and
  tints an uncollected Mushroom's entries on its palette's bright reds and
  orange -- the cap -- leaving the face, spots and outline alone. The tint
  colours are set with the sprite tints too (`CheckTints::SetColors`):
  subspace has no BG tint that would set them, and without it the cap drew
  toward black.
- **White Toad houses are checked on their condition** -- the level's coins
  ($7E3966) at least its $D4 controller's count ($7E3965), at the clear
  (`SMB3::Game::CheckLeaveLevel`) -- wherever the level is played: its own
  panel, another SMB3 panel, or a detour from another game. The chest no
  longer reports it again. **The file's check is the flag:** in Archipelago
  mode the map raises an earned house when it shows the house's world and
  that world has raised none (`RandoRaiseWhiteHouse`, `$7E3970`), on the
  panel holding its level (the shuffle's slot, or its own panel when another
  game's slot holds it). Only in Archipelago mode, whose chests give nothing
  in the game; in Randomizer mode a raised-again house would hand out its
  item again. A house raised again on a later visit is empty.
- **A real bug the detour test found:** a detour's guest module is dropped
  on the frame its level ends, so every check it queued then -- the level's
  clear too -- was lost. `Cartridge::TakeChecks` now carries each module's
  checks across a rebuild (`CarryChecks`), and the app and RandomizerCheck
  take checks from the cartridge, not from each game.
- 1-3's secret house was already its own check (AP0).

**AP1.3 is done (2026-09-29): items land in every game.**

- **The item catalogue** (`Randomizer/Items.h`): 237 items, each with a
  32-bit ID (game, `ItemKind`, argument), a name, a pool count and a
  suggested classification, exported in `Catalog.json` (format 4, each
  game's `"items"`). Per game: a world unlock per world (36 in all), a level
  unlock per level (185), a progressive power-up (SMB1/SMBLL 2 tiers, SMB3
  3), SMB3's three suits and the P-wing, a progressive Starman (3 tiers),
  SMB2's two extra hearts, and a 1-up as filler.
- **The file keeps what it received** (`'APIT'`): the items in the server's
  order, each with an applied flag, so games apply out of each other's
  order. The app takes the connection's full list (ReceivedItems restarts at
  0 on every connect) and copies what the running file lacks.
- **Unlocks are caps**, counted from the list (`UnlocksFrom`) and handed to
  each game's Options every frame (`ItemOptionsFor`):
  - SMB1/SMBLL: `CollectPowerup` grows the player only below the tier held;
    the Starman gives nothing before its first tier, then $07AF at half,
    normal, 1.5x ($11, $23, $34).
  - SMB2: the life meter's hearts are the items' (`healthUpgrades`, set
    whenever a level loads the meter); a subspace mushroom refills it and is
    its check. The Starman's $04E1 likewise.
  - SMB3: `LevelEngine::PowerUpRules` at `CODE_23C261`, the choke point every
    in-level change passes -- an upgrade past the cap or a suit not held is
    kept out, a hurt past the cap lands on it. Its Starman is $0553, eight
    bits, so 1.5x is $E0 counted down two frames in three.
  - **SMB3's box** (the user's call): a power-up past what is unlocked --
    a tier above the cap, or a suit not held -- is *offered* for the highest
    tier held when that would raise the player (`Games/SMB3/BoxOffer.h`): the
    box marks the offer, the game's controllers read as released while it
    waits (and until the answering buttons are let go), and the app's popup
    names the item, the form it would give and the tier held ("Use the Super
    Leaf up to become Fire Mario?"), answered with the mouse or the
    controller (A or Start: use it; B: keep it). Used, the map's own loop
    rewrites the slot to the tier's item and runs the box's use routine on
    it. With nothing to gain, the box buzzes and keeps the item, as does a
    Starman not held.
- **What acts once** (`Games::SMAS::ApplyArchipelagoItems`, after every
  frame, offline too): a 1-up, a suit or an inventory item waits for its
  game. Each game's `ApplyArchipelagoItem` says when it is clean: SMB1/SMBLL
  the player in control in a level, SMB2 a frame a level ran, SMB3 the map
  with the box closed (both players' boxes for a suit, tanooki = item 5, or
  the P-wing, item 8, once both have room; a suit is never worn by itself).
  **A power-up tier only unlocks** (the user, 2026-09-30: growing someone in
  the middle of play could hurt them): it raises the cap, so that tier's
  pickups can be had, and nobody grows. (Until then a tier also grew the
  running game's player and raised the profiles.)
- Tests: `RandomizerCheck --only apcaps` (the caps in all four games and
  Normal mode untouched; the items landing: SMB1 two tiers raising the cap
  and leaving him small, and a life; SMB3's tier only counted while SMB1
  runs, its P-wing waiting; SMB3's map: tiers leaving both players small, box
  items and a life; SMB2 a life), `--only apfiles`
  (the catalogue and `'APIT'`). A/B: with `ItemOptionsFor` returning the
  cartridge's defaults all eight cap checks fail; with the games' hooks
  stubbed the three landing checks do.
- The world and level unlocks themselves are AP1.4.

**AP1.4 (2026-09-29): the world and level unlocks.**

- `slot_data` has `"access": "worlds" | "levels" | "both"` (default worlds),
  kept in the file's `'APST'` (layout 2; layout 1 reads as worlds) so
  offline play knows it. `Randomizer::SlotAccess` / `WorldAccess` turn the
  unlocks into the open slots. Only a file tied to its multiworld is gated.
- **Game select** (`Boot::Options::archipelagoSlots`, filled by
  `Games::SMAS::ArchipelagoAccessFor` for every tied file): the position
  shown is an open slot (the saved one if open, else the first), Left/Right
  step through the open slots only -- worlds and levels in SMB1, The Lost
  Levels and SMB2, worlds in SMB3 -- and a Start where nothing is open
  buzzes. The "furthest reached" limit does not apply: the items decide.
- **In the games**, a level about to load in a locked slot goes back to
  game select (the user's call; `Boot::ResetToGameSelect`, the reset then
  GameMode01's own set-up and sample upload, never the title), which offers
  the open ones: SMB1's and The Lost Levels' `LoadLevelID` and their warp
  zones (`RandoSlotLocked`), SMB2's level preview. A death replays the
  content, never gated. The pause menu's END still goes to the title.
- **SMB3**: a panel that is not open -- its slot as the map position names it,
  before the shuffle -- buzzes and the map comes back with the player on it
  (process 1, straight to the map's control: nothing cleared -- process 6,
  used until 2026-10-19, is CODE_2090EC's "cleared" and flipped the panel;
  R6 plan §21.13); so does a warp zone pipe to a locked world
  (the whistle's way into a world). The throne room goes on to the next open
  world, or back to game select when none is left.
- Tests: `RandomizerCheck --only apaccess` (the three modes; game select
  stepping past a locked world; a locked 2-1 sending SMB1, The Lost Levels
  and SMB2 back and an open one playing; SMB3's locked 1-2 panel
  refused), each locked case landing on game select. A/B: with every slot
  open all six fail; with the reset going to the title the three game-select
  landings do.
- Not covered by a run yet: the throne room's next open world and the warp
  zone's locked pipe (both reached only after a world's boss or a whistle).
- Tests: `--only mushrooms` (a report per Mushroom, the cap tinted in the
  useful colour and only its reds, untinted once collected; the PPU's OBJ
  tint unit check), `--only white` (the house's check at the clear with 44
  coins and not with 43, the earned house raised on 1-4's panel in
  Archipelago mode and not in Randomizer mode, and the detour case). A/B:
  each fix off fails its checks, the detour's included.

**AP1.5 (2026-09-29): the APWorld.** `APWorld/smas/`, for Archipelago 0.6.8
(game "Super Mario All-Stars"):

- `catalog.py` reads `data/catalog.json` -- the port's own
  `Source/Randomizer/Catalog.json`, copied by `APWorld/build_apworld.py`, never
  edited. Locations are named `"<game> <catalogue name>"` (a level clear adds
  " Clear"); a name twice stops the world loading, and the port's
  `Checks.cpp` gives each of a clash its area (The Lost Levels' A-1 bonus coins).
- `options.py`: the games, access, level and enemy shuffle, the Mario
  randomizer, The Lost Levels' worlds, "Everything", then each game's "All
  Locations" switch and one option per location kind, the goal (all, any N,
  chosen) and DeathLink.
- `world.py`: regions Menu -> each game -> each world, a world entered with
  its world item (worlds or both); a location sits in the region of the slot
  its level plays in (the `level_map`) and needs that slot's level item
  (levels or both) -- in SMB3 every level item of the world, because the map's
  paths open as panels are cleared. Coins and blocks need the power-ups that
  break bricks (one tier in SMB1/The Lost Levels, all three in SMB3). Each
  game's last boss is an event; the goal is reaching the chosen ones. World 1
  of every game is the start; the pool fills with 1-Ups. The level shuffle is
  the APWorld's own, on the rules `ValidLevelMap` checks. `slot_data` is
  format 1.
- Tests: the APWorld's own (`worlds/smas/test` in an Archipelago checkout:
  Archipelago's generic fill and reachability tests over four option sets plus
  ours -- 24 tests, 5705 subtests), and `APWorld/make_fixtures.py`, which
  generates a real multiworld with Archipelago's `Generate.py` from
  `APWorld/fixtures/players/` -- four SMAS players on different options beside
  another game, §8's "the same game more than once" -- twice on one seed,
  requires the two identical, and keeps each SMAS slot's `slot_data` in
  `APWorld/fixtures/slot_data/`. `RandomizerCheck --only apworld` reads those
  through `ParseSlotData` and `RecordsFromArchipelago` (each becomes one
  record per game, on exactly the APWorld's level map) and checks the
  APWorld's catalogue copy and the names. A/B: a cross-world swap in a
  within-world fixture, an edited catalogue copy and the dedupe turned off
  each fail.
- Environment (not committed): Archipelago 0.6.8 cloned at
  `build/Archipelago`, a venv at `build/ap-venv` with its requirements and
  `setuptools<81`. `make_fixtures.py` skips `Generate.py`'s module updater,
  which wants every bundled world's requirements.
- The goal and DeathLink are read by the port as of AP1.6.

**AP1.6 (2026-09-29): the goal and DeathLink.**

- `slot_data` format 1 gains `goal` ("all_games" | "any_count" |
  "chosen_games"), `goal_count`, `goal_games` (the APWorld's option names)
  and `death_link`, all parsed by `ParseSlotData` (unknown names refused).
- **The goal** (`Randomizer::GoalMet`, `ArchipelagoRecords.h`): a game is
  beaten when its final boss's level-clear check is among the file's checks,
  wherever the shuffle put the level -- SMB1 8-4, The Lost Levels 8-4 when it
  plays worlds 1-8 and D-4 otherwise, SMB2 7-2, SMB3 Bowser's Castle, the
  same locations the APWorld's "Beaten" events sit on (a test on each side
  names them). The file's checks hold every level clear, sent or not, so the
  goal counts even when level clears are not locations. The app sends
  `StatusUpdate` (CLIENT_GOAL) once per connection when any file tied to the
  room meets it; the Network page shows the goal and which games are beaten.
- **DeathLink**, both ways (`Client::SetDeathLink` / `SendDeath` /
  `TakeDeaths`). On, the slot carries the "DeathLink" tag -- by
  `ConnectUpdate` now and in every reconnection's `Connect` -- and the page's
  checkbox overrides the slot's own setting for as long as the slot stays.
  The server bounces a death back to its sender too; the client knows its
  own by the time it stamped.
  - **A death out** is a life lost, counted by the game that takes the life:
    SMB1/The Lost Levels at `PlayerState06` (after a detour's guest has
    handed its result over) and in their host's `Died` arm; SMB2 at
    `PlayerState07_Dead`'s decrement (not as a guest) and in
    `HostPlayForeignLevel`; SMB3 at `ReturnToMap`'s decrement, which native
    and hosted deaths both reach and a guest never does. So a detour's death
    is its host's, once. `Cartridge::TakeDeaths` gathers them every frame
    (dropped outside this multiworld's file, so nothing old goes out later).
  - **A death in** is kept (several are one) until the running game -- a
    detour's guest while one runs -- reaches a clean point
    (`Cartridge::KillForDeathLink`): SMB1/The Lost Levels as a run-out timer
    kills (power-up 0, `HurtOrKillPlayer`), in control and outside a coin
    heaven; SMB2 through `CODE_14E39F`, where the pause menu's own kill is
    allowed and outside vases, the Hawkmouth and screen exits; SMB3 through
    `CODE_27A547` on the level loop's next frame with the player in control
    in a real level (not a Toad house, bonus room, spade game or duel). No
    star, hurt timer, shoe or statue saves him. Dropped when no file of this
    multiworld is running.
  - **No echo:** each kill a game carries out cancels the next life lost
    within 20 seconds (`Cartridge::kDeathLinkWindow`), in whichever game
    takes it, so a received death is never sent back out.
- Tests: `ApClientCheck` (the mock now has two slots, tags, `Bounce` to every
  tagged connection including the sender, and `StatusUpdate`): the goal
  reaches the server, the tag on and off, a death reaching the other slot
  with its source and cause and not coming back as the sender's, and the tag
  again after a reconnection. `RandomizerCheck --only deathlink`: in each of
  the four games a received death costs a life and sends nothing, and a
  death of his own (a pit, SMB2's death state, SMB3's level ending in death)
  sends one; a death in a detour is sent once by SMB1, SMB2 and SMB3 as
  hosts; and a received death in a detour kills the guest's player, the host
  taking the life without sending it. `--only apworld` adds the goal:
  the final bosses by name, the three goal kinds, the APWorld's fallback when
  no chosen game is in the run, and a fixture's goal fields. The APWorld's
  suite adds the same final bosses (32 tests). A/B: with the echo
  cancellation off the five received deaths are sent; with SMB1's kill off it
  never dies; with the hosts' counts off both detour deaths vanish; with the
  client's echo test off the sender takes its own death.
- **Done (2026-10-01): a real local multiworld, played by the user** -- the
  plan's AP1.6 done-when. Archipelago 0.6.8's own generator and server, three
  players on one machine: SMAS in the port, APQuest (Archipelago's demo game,
  its own client) and Ship of Harkinian (`oot_soh.apworld` 1.4.1) as the
  DeathLink partner. The user reported everything working. The kit
  (`build/ap-test/`, not committed: the player YAMLs, `run.py` running the
  checkout's scripts without its module updater, `generate`/`server`/
  `apquest.bat`, a `smoke.py` that connects as the SMAS slot and prints its
  `slot_data`) is described in its `README.txt`.

**The location logic (2026-09-30).** The user read every level of all four
games: SMB1, The Lost Levels and SMB2 need no power-up anywhere, and SMB3's
list of what does was turned into locations and reviewed on the level maps.
(Corrected 2026-10-08: some SMB1, Lost Levels and SMB3 locations are behind
bricks only a big player breaks -- "Bricks and frozen coins" below.)

- **The APWorld:** the flat "coins and blocks need power-ups" rule is gone.
  `APWorld/smas/logic_smb3.py` lists SMB3's locations by need -- flight and a
  tail strike (the Raccoon unlock: the third Progressive Power-Up), the P-Wing,
  and the few never reachable (2-3's far-right column), which are left out --
  and three level clears: 6-5 and World 7 Fortress 1 need flight, 7-7 (and all
  of it) two Starmen. (A clear's need applied to its whole map world until
  the maps were modelled, below.) 6-3's beanstalk brick needs a tail when
  enemies are shuffled (no shell may be left). Two options,
  `smb3_tower_pwing_blocks` and `smb3_tower_descent_block`, keep 5-Tower's
  three P-Wing 1-ups and its descent's tail-strike 1-up to filler by default.
- **The port:** the P-Wing restocks in Archipelago mode (now
  `Game::RestockBoxItems`, `Options::restock`, with the Hammer and the Warp
  Whistle, below): once received, each return to the map puts one in a box
  that has none, so it is a lasting key and now progression. SMB3's
  Progressive Starman is progression too (7-7).
- **Giant ? blocks are checks.** SMB3's giant ?-blocks are sprites ($94-$9A),
  which the tile scan never saw: the scanner now reads each area's sprite
  list for them (and gives the per-world bonus and end-of-level rooms their
  own sprite lists, `$21EF6E`/`$21EFB6`), and `CODE_29992B` reports the hit
  (`LevelEngine::PickupHitSprite`). Each is a Block pickup with the ID's
  variant bit, at the sprite's cell. In Archipelago mode each takes its check's
  colour as OBJ tints on the entries its sprite slot drew (the slot bracket,
  `Game::GiantBlockSlotTint`), like SMB2's Mushroom caps.
- **How the picks were made:** `RandomizerCheck --smb3-schematics DIR` writes
  every SMB3 area as a text map (solid, floor, slope, and each location with
  its ID). `APWorld/tools/` has the scripts: `reach.py` (a location's height
  above the nearest floor, and crops), `resolve.py` (the picks -- area, need,
  cells, why -- into `logic_smb3.py`) and `review_page.py` (the review page).
  Rerun the schematics and `resolve.py` whenever the pickup scan changes.
- Tests: the APWorld's `test_logic.py` (every listed ID is in the catalogue;
  no power-up in the other games; flight, the impossible blocks, the tower
  options, 7-7 and world 7, 6-5 and world 6, the beanstalk brick);
  `RandomizerCheck --only pwing` (restocked when received, never otherwise);
  `--only pickups` (a giant block's hit reports the scanned ID, once) and
  `--only tints` (one on screen tinted in its class, none without a class).
  The hit test runs `CODE_29992B` directly: a force-loaded bonus room stays
  in its entry with nothing spawning, so a real jump into one is unplayed.
  A/B: without the flight need the flight tests fail; without the restock the
  P-Wing never comes back; without the hit hook or the slot's tint, their
  checks fail.

**Received items, announced (2026-09-30).** A power-up tier only unlocks now
(nobody grows mid-play; suits and the P-Wing were only ever put in the box),
and each item new to the file gets a notice (`UI/ItemToasts`): a rounded box
in the bottom right of the game picture, clear of SMB3's status bar, with the
item's own sprite, its name in its class colour and "from <player>" ("found
by you", "a starting item"), about four seconds, three at a time, a flood
folded into "and N more". It is drawn behind the menu, and F1 keeps it.

- **The sprites are the games' own**, decoded from the imported ROM on the
  bus (`Randomizer/ItemSprites`), none of them in the repository: SMB1's and
  The Lost Levels' power-up tiles (mushroom, star, green 1-up) in each game's
  own palette rows, SMB2's life-meter heart, Starman and 1-up, SMB3's map
  inventory icons (mushroom, the suits, P-Wing, star) and its 1-up; a world
  unlock shows SMB3's Warp Whistle, a level unlock SMB2's key.
- The Network > Archipelago page has a "Preview a received item" button
  (and `SOUP_TOAST_PREVIEW=1` shows three at startup).
- Tests: `RandomizerCheck --only itemsprites` (every kind of item decodes to
  a sprite with visible pixels on a transparent ground; with `--shots`, a
  sheet of them, checked by eye); `--only apcaps` (tiers leave SMB1 and both
  SMB3 players small). The notice itself was not seen by the author: screen
  captures of the app's OpenGL window come back black here.

**SMB3's maps, modelled (2026-09-30).** The user's calls: the Hammer is one
reusable, required item like the P-Wing (a player could spend hammers on
boulders that only open side paths -- world 2's hidden corner with the Frog
Suit house and the Fire Bros); Hammer Bros stay world-wide; the Warp Whistle
is one reusable convenience item, never in logic; and the drawbridges get an
opt-in item, one for all of them, the **Water Land Drawbridge Controller**.

- **The graph** comes from the port's own map engine:
  `RandomizerCheck --smb3-map DIR` writes `Source/Randomizer/Smb3Map.json`
  (the APWorld's `data/smb3_map.json`, copied by `build_apworld.py`) and a
  grid per world into DIR. Each cell Mario can stop on is a node (`blocks`: a
  level or fortress panel, left only the way he came until cleared); each
  step an edge with its need -- a boulder (`hammer`), a lock (`lock <cell>`),
  a drawbridge (`bridge across`: `$B2`, passable at `$07BC` 0; `bridge
  updown`: `$B1`, at 1), `pipe` (`$21BC38`'s two ends) or `canoe` (a dock to
  any dock on the same water, world 3). The locks are the 17 Boom Boom events
  (`$218C29`), each on the fortress (or world 8 tank, ship) whose Boom Boom
  carries its number, in its first or second area. The other `$9D` tiles
  (worlds 1, 6-8) no event opens: retail's own dead ends, never passable.
- **Checked against the engine:** `--only smb3mapcheck` drives every step of
  every world through the map engine in three states (as loaded; locks and
  boulders open; the drawbridges flipped) -- 8,256 steps, all where the graph
  says (world 8's hands grab 33 times; the map is reloaded). `--only smb3map`
  fails when the committed graph is stale.
- **A level-shuffle bug came out of it:** a fortress played in another
  fortress's slot opened its content's lock, not the slot's. `RandoPickLevel`
  now keeps the slot's own Boom Boom lock (`RandoState::slotLock`) and
  `RandoLeaveLevel` opens that one (`--only smb3lock`; A/B: without it,
  Fortress 2's lock opened).
- **The APWorld:** each map cell is a region; the world's region leads to its
  start. A step needs its own condition (the Hammer; a lock's owner cleared;
  the Controller under its option) and, leaving a level or fortress panel,
  that panel's "Cleared" event -- the slot's unlock plus its content's clear
  needs, so 6-5's flight now gates only what lies past 6-5 (a Toad house), and
  7-7 is a dead end. World 8's tanks and ships (map sprites on the path, not
  slots) get their own events and block like panels; the hands do not. A
  location sits on its slot's panel (or its own: Toad houses, Bowser's
  castle); Hammer Bros and the world rooms need every clear of their world.
- **The items:** "SMB3 Hammer" (progression) and "SMB3 Warp Whistle"
  (useful), one copy each, restocked like the P-Wing (`kSmb3Reusable`).
- **The drawbridges** (`smb3_drawbridges`: vanilla, the default, or
  controller). With the controller, slot_data sets SMB3's
  `logic_enhancements` bit 1, the item "SMB3 Water Land Drawbridge
  Controller" (`ItemKind::MapKey`) joins the pool, and every bridge edge needs
  it. In the port, `Options::drawbridges` (1 raised, 2 lowered) holds the
  step (`LevelEngine::SetDrawbridges`, at `CODE_238ED1`) and the graphics: the
  VBlank's drawbridge upload takes each half from the frame that shows it
  that way (the first `$80` bytes are `$B1`'s tiles `$32-$35`, the second
  `$B2`'s `$36-$39`). Its notice shows the lowered bridge in world 3's colours.
- Tests: `test_logic.py` (6-5 and what lies past it, 7-7 a dead end, a
  boulder and the Hammer, a lock's entrance, the drawbridges both ways);
  `--only drawbridges` (12 bridge steps driven per mode and state, and the
  VRAM halves); the fixture "Third" has the controller on. A/B: without the
  Hammer or lock rule, without the bridge rule, and without the engine hook
  or the upload, their tests fail.

**Bricks and frozen coins (2026-10-08).** The user found checks in SMB3,
SMB1 and likely The Lost Levels that need at least a Super Mushroom: with the
power-up cap a player without the first Progressive Power-Up stays small, and
a small player bumps a brick but never breaks it (SMB1's `BumpBlock`, SMB3's
`CODE_23D6D2`). They also asked for World 6's frozen coins, which only a
fireball thaws, with a logic need.

- **Schematics for all three games.** `RandomizerCheck --smb1-schematics DIR`
  and `--smbll-schematics DIR` (new; the pickup scanner's area visitor) write
  SMB1's and The Lost Levels' areas in SMB3's format, each metatile as the
  player's collision takes it -- `Game::PlayerTileKind`, factored out of the
  guest-player host so there is one classifier: `#` solid, `B` breakable, `h`
  an invisible block, `v` a vine, and the locations `o`, `?` and `H` (an
  invisible one). `B` is every head-bumped tile that holds nothing, which is
  what `BumpBlock` breaks when big, so floor and castle tiles below the bump
  limit count too (they are almost never hit from below). The header gives
  the area's kind (water) and the cell the player is in once it loads.
  `--smb3-schematics` now marks SMB3's bricks (`B`: rewards 6 and `$0B`), the
  frozen coins (`f`, kind `ice`) and frozen Munchers (`m`), and the start cell.
- **The model, `APWorld/tools/bigreach.py`:** a one-cell player on the
  16-pixel grid who walks, falls, jumps and swims, run twice per area, small
  (a brick is a wall) and big (a brick hit from below breaks; again and again,
  as each opens a way). An invisible block he hits becomes a floor to stand
  on, and a coin on a bumped block is collected (any block in SMB1/The Lost
  Levels, a brick in SMB3: `CODE_23D7ED`). The jump was measured on the port:
  SMB1's small Mario rises 66 px standing and 83 px at full speed (about
  96 px forward on the way up); SMB3's 71 px standing and 86 px running -- 5
  cells up, 6 across, for all three. It knows no sprites (lifts, springs,
  shells, coin-heaven clouds) and no flight, so it reports tiers: `big`
  (only the big run reaches it from the area's start), `big-open` (the same
  once every cell open to the sky and every large open space is a start too:
  beyond a lift or a pipe inside the area), `unreached`, `water` and `fire`.
  Each area also says whether a power-up block is reached small before.
- **`APWorld/tools/resolve_big.py`** writes `APWorld/smas/logic_big.py`:
  every `big` and `big-open` candidate, less a reviewed `REJECT` list, plus
  an `ACCEPT` list for ones the model cannot see. Taking all of them keeps the
  logic conservative -- a location wrongly needing a mushroom only narrows
  where items go. `BIG` needs the game's first Progressive Power-Up (its own
  game's, wherever the level plays: the caps reach a detour). First run: SMB1
  4 (1-2's three bricks sealed in by bricks, 4-2's ceiling brick), The Lost
  Levels 13, SMB3 46 (2-1's sealed chambers, 1-4's 1-up brick on bricks, 2-3's
  blocks resting on bricks, 3-7, 4-2, 5-1, 5-5, 7-9, World 7 Fortress 1 and
  the World 8 Fortress). `--check` fails when `logic_big.py` is stale.
- **The user's review (2026-10-11)** confirmed every candidate but these:
  - **rejected** (reachable small): 4-2's disguised star ? block, which the
    P-switch at row 21, column 69 frees by turning its brick into a coin; and
    5-1's wood block, which is bumped from the side, not from below;
  - **accepted** (big, which the model missed): 1-2's four coins over the star
    brick's row (row 3, columns 41-44) and the two walled in by bricks (row 6,
    columns 40 and 45);
  - **big unless a Koopa's shell is sure** (`SHELL_KICK`/`SHELL_GRAB`): 3-7's
    vine and coin bricks, kicked into by the green Koopa below (by SMB1's,
    The Lost Levels' or SMB3's characters), and six of 2-3's ? blocks resting
    on bricks. Two of those six were candidates; the four nearer the level's
    start the model missed. A Koopa's shell is carried to them, which only
    SMB3's characters can do; SMB1's and The Lost Levels' cannot grab. The
    shell is sure (`world._shell_sure`) with no enemy shuffle and no random
    character, where the level plays in its own game or with no Character
    Items. A detour with Character Items plays as whoever the host's intro
    picked, which may be SMB2's. In every sure case the character is SMB3's
    own, so both tables share the rule.

  `logic_big.py` now has SMB1 10 big (the 4, plus 1-2's six coins), The Lost
  Levels 13, and SMB3 40 big and 8 shell. Number 26 (2-1's coin 3365), missed from
  the first answer, was confirmed big the same day. `ACCEPT` and
  the shell lists may now name any location in an analysed area, not only an
  `unreached` one.
- **6-3's beanstalk** (`tail_if_enemy_shuffle`: the vine brick and the
  Tanooki suit's giant ? block behind it) keeps its rule: nothing, or the
  tail with enemy shuffle on. The shell has to be picked up and kicked into
  the brick in mid-air, so it and the tail are SMB3's own characters' alone.
  Where the player may be another game's character
  (`world._own_character_sure`: a random character, or a detour with
  Character Items), the two are excluded: filler only, nothing important
  (the user, 2026-10-11).
- **7-9's coins, reviewed (2026-10-11).** The model reaches nearly all of its
  108 locations small. `review_big.py --area smb3 7-9_76` drew every location
  numbered: red where the logic needs big, blue where it does not
  (`build/big-review/7-9_76_review.png`, `7-9_76_numbers.txt`). The user's
  answer put 56 more in `ACCEPT`, which with the three candidates makes 59
  big: #4-24, #26-48 (the hidden 1-up block among them), #57-59, #69-76, #78,
  #80, #82 and #84. The other 49 are small. #1-24 are slow and tricky
  without flight, but flight is not needed.
- **The review sheets:** `APWorld/tools/review_big.py` draws every candidate
  on its schematic, boxed and numbered (1-63 across the three games), one PNG
  per game in `build/big-review/`, with `numbers.txt` giving each number's ID;
  the user answers by number, and the answers go into `REJECT`/`ACCEPT`. In
  SMB1's and The Lost Levels' schematics `B` is now only a plain brick
  (`DATA_03AB5E`'s tiles) and `b` any other tile `BumpBlock` would break
  (ground and the like, never hit from below): the model breaks both, the
  sheets draw `b` as ground.
- **The Lost Levels' water blocks.** 9-1's bonus room is a water area with six
  coin ?-blocks, and no head hit bumps anything in a water area (the head
  probe's `currentLevelType_ != 0` test, `CODE_0DE2ED`, as in SMB1). They can
  never be checked, so `logic_big.NEVER` leaves them out as locations, like
  SMB3's impossible blocks, until the cartridge confirms it (below).
- **The frozen coins were mis-scanned.** The scanner took tile `$56` as the ice
  tileset's frozen coin. The fireball code (`CODE_27B777`) thaws `$56` into
  kind `$10` and `$55` into kind `$11`, and `DATA_2184E6` makes those `$66`
  (a Muncher) and `$40` (a coin): the frozen coin is `$55`. So the 24 "6-10
  Coin" locations were frozen Munchers, which never become coins (an item
  placed there was lost), and the real ones were not in the catalogue. Now
  there are 94: 61 in 6-10 and 33 in 6-7's bonus area (SMB3's pickups 2589 to
  2659; `Pickups.inc` and `Catalog.json` regenerated, the fixtures too --
  only their seeds moved). `$0560`'s group `$0B` is tileset 12
  (`DATA_21E945` is tileset - 1), the only one where they thaw.
  `Game::UpdateCheckTints` keeps a coin location tinted once it has thawed to
  `$40`.
- **Fire.** `resolve.py` puts every `ice` location under `logic_smb3.py`'s new
  `fire` need, the second Progressive Power-Up (which a big need is part of).
  A location may now be on two need lists (`SMB3_NEED_OF` keeps a list).
- **Decided (the user, 2026-10-08):** "big" and "fire" are the unlocks alone.
  The logic never looks for a mushroom or a flower in the level, since the
  player carries Mario's power-up state between levels; the tools no longer
  report power-up blocks.
- **Decided (the user, 2026-10-08):** 9-1's water-area blocks stay excluded
  until someone confirms on the cartridge that they cannot be hit. **To
  confirm later.** If they can be, drop them from `NEVER` (`resolve_big.py`'s
  water tier).
- Tests: `test_logic.py` (every listed ID in the catalogue; SMB1's world 1 free
  but for its bricks, which open with one Progressive Power-Up; each game's
  brick locations' rule false with none and true with one; each frozen coin
  false with one and true with two; the water blocks gone with world 9 in the
  run); `RandomizerCheck --only pickups` adds Fire Mario's fireball thawing a
  scanned frozen coin in 6-10 and the coin reporting its ID. A/B: with the
  big, fire and never rules removed from the installed world, all four logic
  tests fail.

### A white house raised under the player (2026-10-22)

A tester cleared 4-2 on World 1's 1-6 panel with its 24 coins: the check was
sent, but no house stood on the map. The app keeps the check a frame after
the clear, so on the way back to the map `RandoRaiseWhiteHouse` already saw
the house earned and raised it on the panel holding 4-2 -- the one the player
stood on -- setting `$7E3970`. Process 7 (`CODE_29AF05`) then took the map
sprite under him for the one he fought and removed it, and `$7E3970` kept
`CODE_29B22C` from raising the cartridge's own house beside the panel. Every
white house earned on a map in Archipelago mode met this. Now the raise does
nothing while the player stands on the house's panel: the cartridge's own
house comes at process 9, and a map loaded with him on the panel raises it at
the next load. Check: `RandomizerCheck --only white` (`--only whiteshuffled`
alone) -- 4-2 on 1-6's panel, first clear and a clear after one without the
coins, the checks going into the file each frame as the app's do; both failed
before the fix. (The earlier `--only white` cases never put the check into
the file, so they took the cartridge's path.)

### Coin ships (2026-10-22)

The cartridge's rule (`CODE_29B279`, the map's process 9 after a level
beaten -- any level of the map, a shuffled or another game's included): the
coin counter's two digits (`$1F48`/`$1F49`) and the score's second-to-last
digit (`$1F51`, the last of its six stored digits; a seventh, 0, is only
drawn) all equal, so 11, 22 ... 99 coins; a plain Hammer Bro (map sprite
`$03`) on the map to become the ship -- only worlds 1, 3, 5 and 6 start one
(1, 2, 3 and 3: `CODE_29A700`'s tables); and `$7E3971` clear. `$7E3971` is
cleared at every world's start and saved with the file, coming back only when
the file resumes its furthest world, whose beaten Bros stay gone too. Every
world's ship is one area (`$26C7B3`), so its 169 coin locations are "World 1
Coin Ship".

- **Again while its checks remain** (the user, 2026-10-22). In Archipelago
  mode, while a coin ship location of the seed (scouted: it has an item class)
  is unchecked, `$7E3971` is not asked (`Game::Options::coinShipAgain`, read
  live by `LevelEngine::SetCoinShipAgain`). With no Hammer Bro left on the map,
  the ship comes in the slot of a Bro the world's tables start, if free, on
  his starting square (`LevelEngine::CoinShipAtBeatenBro`, placed as
  `CODE_29B1DE` places the N-Spade). Check: `RandomizerCheck --only coinship`
  -- the cartridge's own ship, its once per file, again with a location
  unchecked and not once it is checked, and with World 1's Bro beaten; each
  ship entered. A/B: the cases differ only in the rule.
- **The logic** (the user, 2026-10-22). The ship's locations are in the first
  of worlds 1, 3, 5 and 6 with a slot playing an SMB3 level (the coins and
  score are only lined up there), needing that world's clears
  (`SMASWorld._coin_ship_world`). With none -- possible only with levels from
  other games -- they are excluded: filler only. Tests: `TestCoinShip`,
  `TestCoinShipOtherGames`. The fixtures are unchanged.

## 11. Order of work

| Step | What | Done when |
|---|---|---|
| **AP1.0** | Licences checked and recorded; `apclientpp` and its dependencies building in both presets | A connect to a local Archipelago server logs `RoomInfo` |
| **AP1.1** | `Source/Archipelago/`: the connection, the queues, `APST`; the Network tab | Connect, reconnect and room refusal against the mock server |
| **AP1.2** | Records from `slot_data` (the games in the run, the shuffles, no cross-game characters); checks sent, only the slot's own, and resent on connecting; `LocationScouts` into the colours | The mock's `slot_data` plays the same tables as the Randomizer-mode seed made from the same settings; checks round-trip |
| **AP1.2b** | The catalogue's additions (§10.2): SMB2's Mushrooms, white Toad houses checked on their condition wherever their level plays (and the house flagged for the map), OBJ tints for a Mushroom's cap | Each new location reported where it is earned, in its own game and in a detour; the cap takes its class's colour |
| **AP1.3** | Items: the per-game application tables, the clean points, the pending queue; the power-up caps and Starman tiers, SMB2's hearts, SMB3's suits and P-wing (§10.7) | Every item kind lands in every game, running and not (mock) |
| **AP1.4** | Access (§10.1, worlds, levels or both): game select's held worlds and levels, the next-world rule, SMB3's map, throne room and warp whistle | A run with worlds withheld cannot enter them; receiving one opens it |
| **AP1.5** | The APWorld: options, regions, rules, `slot_data`, its tests | Archipelago's generator makes a seed the port plays |
| **AP1.6** | Goal and DeathLink | Both through the mock; then a real local multiworld, played by the user |

AP1.0-AP1.4 are all C++ and can be checked headlessly. AP1.5 is the Python
side. The steps before it can use a hand-written `slot_data` fixture, so the
two halves can go in parallel.
