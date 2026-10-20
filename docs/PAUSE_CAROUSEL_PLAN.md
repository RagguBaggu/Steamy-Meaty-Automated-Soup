# The pause item carousel

The user's design (2026-10-19): in Archipelago mode, each game's in-level
pause menu shows a carousel of the counted items (docs/ITEM_BOX_PLAN.md) the
player has been sent for the game whose character is playing, and using one
takes one away and gives its power-up to him -- with his palette -- as his own
game would.

## Decisions (the user's, 2026-10-19)

- **Archipelago mode only**, on a running Archipelago file.
- **Whose items:** the playing character's own game's. SMB1 shows SMB1's
  Super Mushroom, Fire Flower and Starman; The Lost Levels its own three;
  SMB2 its Mushroom and Starman; SMB3 only SMB3's items, and of those only
  the power-ups (Super Mushroom, Fire Flower, Super Leaf, the three suits,
  Starman), never the map's items (P-Wing, Jugem's Cloud, Anchor, Hammer,
  Warp Whistle, Music Box). A guest character (another game's character in
  this level, R6) sees his own game's items, which act on him by his own
  game's code.
- **Only kinds the file holds** (a count above 0) are shown. With none, no
  carousel.
- **A use needs its unlock** (the file's Progressive Power-Up tier, the suit,
  a Starman tier: `Randomizer::ItemOptionsFor`), and **a weaker item is
  refused**: one that would not raise him. The order is SMB3's own
  `PowerUpRules` rank -- small 0, big 1, fire 2, raccoon 3, any suit 4 -- so
  a Mushroom only helps a small player, a Flower one below fire, a Leaf one
  below raccoon, and a suit anyone but himself in that suit. A suit is not
  above a Flower or Leaf, though (the user, 2026-10-19): either may replace
  one, asking first; a Mushroom, which only makes him big, may not. A
  Starman is refused while his star lasts, SMB2's Mushroom at four hearts.
- **Taking off an SMB3 suit warns first** (the user, 2026-10-19): a Flower,
  a Leaf or another suit used while he wears one. Putting a suit on from
  small, Super, Fire or Raccoon does not ask -- he loses nothing. A prompt
  says what he will be and which suit he will lose, with a "Don't ask me
  again" tick box
  (`gArchipelago.PauseSuitWarning`; the Archipelago page turns it back on).
- **SMB2's Mushroom acts at once** (not at the next level, as the box's
  does): a heart container, filled, kept for the rest of the level as the
  box's are (`Game::boxHearts_`).
- **SMB3's map box is not touched.** The carousel is the level pause only.

## Design

- **Controls:** L / R move, A uses. None of the four pause menus reads L, R
  or A (SMB1/The Lost Levels: Up/Down/Select/Start; SMB2 the same, plus its
  L+R+Select retail kill, which a press of L or R alone never makes; SMB3:
  Up/Down/Select/Start). The suit prompt answers to A (yes), B (no) and Y
  (the tick box), which no pause menu reads either, so the game's pads are
  left alone; Start still closes the pause, and the prompt with it.
- **The rules are `Randomizer/PauseCarousel.h`**, testable alone: the kinds a
  game shows, the verdict for a use against the player and the caps, and the
  carousel's state -- its cursor, and the uses waiting. A second use in the
  same pause is judged against the first (a Mushroom then a Flower: fire).
- **Each game reports its pause and applies a use** (Games/Common/
  PauseItems.h): `PauseMenuOpen()` while its level pause menu takes input,
  `PauseNativePlayer()` for its own player's power-up and star, and
  `ApplyPauseItem(kind)` at its first clean frame after the pause -- the
  player in normal control, the menu shut -- which is when he changes. The
  power-up sound plays as the use is chosen. `Cartridge::PauseCarouselPlayer` and
  `Cartridge::ApplyPauseItem` pick the native player or the guest
  (`DebugGuestPlayer`), whose engine is changed through
  `Guest::PlayerEngine::SetPowerUp` / `Give`.
- **Consumed when applied**, not when chosen: a use waiting when the game
  ends (SAVE & QUIT) costs nothing. The carousel shows each count less what
  waits.
- **Drawn over the game picture** with ImGui, as AP2's character picker is
  (UI/ItemToasts.cpp): each item's own sprite (`ItemIconTexture`), its count,
  the cursor, greyed when it may not be used, under each game's pause panel.
- **Archipelago filler:** the APWorld dealt another game's box items only
  with SMB3 in the run, the map box being their only view; every game's own
  carousel is one now, so they are dealt in any run with their game.

## Units

1. `Randomizer/PauseCarousel.{h,cpp}`: kinds, verdicts, carousel state.
2. Each game's hooks and `Cartridge`'s two calls.
3. The UI: the service (input, uses, the inventory), the drawing, the suit
   prompt and its setting.
4. `RandomizerCheck --only pausecarousel`: in each game, natively and as a
   guest -- the kinds shown, the refusals, a use taking at the clean point
   with his palette, the count, nothing taken on a quit.
5. The APWorld: the filler rule, its tests, the fixtures.

## Progress

**Units 1-5, 2026-10-19.**

- `Randomizer/PauseCarousel.h`: `PauseKinds`, `JudgePauseUse` (Use, NoGain,
  Locked), `AfterPauseUse`, `PauseUseWarns`, and `PauseCarousel` (a cursor
  per game that stays on its kind, the uses waiting, `Projected`).
- `Games/SMAS/PauseCarousel.h`: the frame (`ServicePauseCarousel`), shared
  by the app and the checks: the uses waiting applied in order and only
  then counted down (dropped when the game they were chosen in is left),
  then L / R / A against the file's caps.
- Each game (`Randomizer.cpp`): `PauseMenuOpen` (SMB1 / The Lost Levels:
  `$0776` with `$0B75` in its menu state; SMB2: `pauseMenuInput_`, set
  around `CODE_118515`'s loop; SMB3: `$028C` 2 off the map, not the
  world-select menu), `PauseNativePlayer`, `ApplyPauseItem` and
  `PlayPauseSound`. A use goes through the game's own pickup: SMB1 / The
  Lost Levels' grow (state `$09`, whose end loads the palette for `$0756`)
  or, a Flower on big, `SetLevelPalette` and the flashing tail (`$0C`);
  SMB3's `$0578` (`CODE_23C261`: `$BB`, `$0747` and `CODE_23C467`'s
  palette) with the grow or the puff; SMB2's container and HP
  (`DATA_11CBEE`), kept in `boxHearts_`. SMB3's runs on the fiber, as
  DeathLink's does (`DoPauseItem`; `PlayerUnderControl` is
  `DeathLinkCanKill` without its tileset and guest tests). A guest's goes
  to his engine (`SetPowerUp`, `Give`).
- `UI/PauseCarousel.h`: the service (`ServiceShellRequests`), the drawing
  (under each pause panel: row 142, SMB2's 164) and the suit prompt; the
  Archipelago page's "Ask before using an SMB3 suit from the pause menu"
  (`gArchipelago.PauseSuitWarning`).
- The APWorld deals every game's box items in any run with that game
  (`get_filler_item_name`; `TestBoxItemsWithoutSmb3` now expects them).
  The fixtures came out unchanged.
- Check: `RandomizerCheck --only pausecarousel` (and the default run) --
  the rules; SMB1's Mario (only SMB1's items, a Mushroom then a Flower in
  one pause, nothing taken until the pause closes, the Flower refused once
  fire, a Starman), with the colours SMB1's own Flower gives; END with a
  use waiting costs nothing; The Lost Levels' own copy; SMB3's Mario and
  SMB2's Peach as guests in SMB1, SMB1's Mario as one in SMB3; SMB2's
  Mushroom and Starman; SMB3's Leaf (with the colours `$0578` gives), the
  Tanooki Suit on raccoon (and later fire) Mario not asking, a Fire Flower
  over it allowed and asking first, and the Frog Suit over the Tanooki Suit
  not once told (Mario kept invulnerable there: 1-1's Goombas reach him). A/B: without
  SMB1's "menu shut" test the use lands mid-pause and two checks fail.
  With `--shots`, each game's pause screen.
- Not seen on screen yet: the ImGui drawing and the prompt (the checks
  drive the engine half; the placement was checked against the shots).
