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
- **A Python model of the generator** (the seed stream and the shuffles),
  pinned against the C++ by RandomizerCheck. The APWorld can build on it.

Missing: the network client, the APWorld itself, items arriving in the
games, level access as progression, the goal, and the `APST` chunk.

## 3. Shape

```
  Archipelago server  <--websocket-->  port (client, Network tab)
          ^                                   |
          | slot_data: the shuffle tables     | Record built from slot_data
          |                                   v
  APWorld (Python)                      the games, unchanged hooks
  reads Catalog.json                    (levelMap, enemyMap, characters)
```

- **The APWorld generates.** Level and enemy shuffles are decided at
  multiworld generation (Archipelago's logic has to know them) and sent in
  `slot_data`. The port never regenerates. It builds one in-memory
  `Randomizer::Record` per game from `slot_data`, and every existing hook
  (level map, enemy map, characters, profiles) runs as it does in
  Randomizer mode. That is the main reason Archipelago stays cheap on the
  C++ side.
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
  - which location kinds count (§10.2);
  - the goal (§10.4);
  - DeathLink.
- **Generation:** it builds the shuffle tables with the Python model of our
  generator, with the same stream and settings version, so a table from
  `slot_data` is exactly what the port would have made from those settings.
  RandomizerCheck already pins that model to the C++. It then creates
  regions and locations from `Catalog.json`, and puts the tables, the
  settings and the catalogue's format version in `slot_data`.
- **Regions** (§7): a world of a game is a region, entered with that
  world's access item. A level's locations sit in the world of the *slot*
  the level plays in, which is how the level shuffle enters the logic.
- **Where it lives:** its own repository, or `Tools/APWorld/` here. §10.6
  decides. Archipelago's own contribution rules apply if it is submitted to
  their repository.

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
| Power-up (mushroom, fire flower, SMB3's leaf, tanooki, frog and hammer suits, SMB2 heart container) | The current character's profile. Profiles already persist per character between games, so this works even for a game that is not running. |
| 1-up / lives | The game's own lives count, at a clean point. |
| SMB3 inventory items (P-wing, warp whistle, clouds, music box, anchor, hammer) | SMB3's inventory, when a slot is free. The whistle and the P-wing need logic care: §10.5. |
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

## 10. Decisions for the user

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
00. **The client is built into the port**, on the ImGui overlay, as the
    Network tab's Archipelago page, on `apclientpp` (was open question 7).

**Open:**

1. **Access granularity.** Worlds (36 items, proposed), levels (185), or
   both as an option.
2. **Which locations by default.** Everything (5,286); the "major" ones
   only (185 level clears, 66 Toad house chests, 8 white and secret
   houses, 15 Hammer Bros: 274); or
   majors plus blocks without coins. An option either way. The proposed
   default is majors.
3. **Starting access.** World 1 of every game in the run, or one random
   world of one game.
4. **The goal.** Beat every game in the run (its final boss), N of them, or
   a chosen game.
5. **SMB3's warp whistle and P-wing.** As items they can skip access.
   Either leave them out of the pool, or make a whistle go only to held
   worlds.
6. **Where the APWorld lives.** `Tools/APWorld/` in this repo, a separate
   repository, or submitted to Archipelago. The APWorld is Python and
   distributes no Nintendo data. It needs the catalogue, which is ours.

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
  the server's messages; then the slot's save set, the check colours and the
  locations checked, moved from the old Network > Main. Connecting also
  switches to the slot's save set, where switching by hand is allowed.
- **`Tools/ApClientCheck`**: the client against a mock server (WebSocket++
  on localhost): connect, seed and `slot_data`, an item arriving, checks
  sent, reconnecting by itself after the server drops it, Disconnect, a
  refused slot left disconnected, and retrying with no server. 9/9. It
  caught a use-after-free: a refused slot's teardown ran inside apclientpp's
  own callback; it now waits until `poll()` returns.

Still to do in AP1.1: the `APST` chunk (server, slot, seed, the item index,
unacknowledged checks) and a room with another seed refused for a file.

AP1.2 also carries §10.0: records built from `slot_data` never hold a
cross-game character setting (`anyCast`, a `playAs` from another game),
checked by a test that feeds them in.

## 11. Order of work

| Step | What | Done when |
|---|---|---|
| **AP1.0** | Licences checked and recorded; `apclientpp` and its dependencies building in both presets | A connect to a local Archipelago server logs `RoomInfo` |
| **AP1.1** | `Source/Archipelago/`: the connection, the queues, `APST`; the Network tab | Connect, reconnect and room refusal against the mock server |
| **AP1.2** | Records from `slot_data`; checks sent; `LocationScouts` into the colours | The mock's `slot_data` plays the same tables as the Randomizer-mode seed made from the same settings; checks round-trip |
| **AP1.3** | Items: the per-game application tables, the clean points, the pending queue | Every item kind lands in every game, running and not (mock) |
| **AP1.4** | Access: game select's held worlds, the next-world rule, SMB3's map and throne room | A run with worlds withheld cannot enter them; receiving one opens it |
| **AP1.5** | The APWorld: options, regions, rules, `slot_data`, its tests | Archipelago's generator makes a seed the port plays |
| **AP1.6** | Goal and DeathLink | Both through the mock; then a real local multiworld, played by the user |

AP1.0-AP1.4 are all C++ and can be checked headlessly. AP1.5 is the Python
side. The steps before it can use a hand-written `slot_data` fixture, so the
two halves can go in parallel.
