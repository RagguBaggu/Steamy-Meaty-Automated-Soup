# R6: Guest players -- design

**Status: design reviewed by the user 2026-09-28 (their decisions are §10).
R6.0 (SMB3 Mario in SMB1 levels), R6.1 (contact) and R6.2 (transitions)
are done, the same day (§13-§15); R6.3, the other hosts and characters, is
under way (§16).**

R6 lets any of the ten characters play any game's levels **as himself**:
SMB3 Mario in an SMB1 level still runs, flies and throws hammers the way SMB3
does, takes damage the way SMB3 does, and keeps his power-up. It is what the
seed panel's **"Always play as"** means (greyed out until R6 lands; see
`docs/RANDOMIZER_PLAN.md` §6), and later a Mario randomizer that picks from
every game's cast rather than the level's own.

Background: `docs/POST_VANILLA_ROADMAP.md` §3 (the original sketch),
`docs/RANDOMIZER_PLAN.md` §5.3 (guest enemies, whose machinery this reuses)
and §6 (characters and profiles, R4 unit 6).

## 1. The idea in one paragraph

Each level keeps being played by **its own game** (the host): its terrain,
enemies, camera, blocks, goal, timer and HUD are the host's translated code,
unchanged. The host's player object becomes a **proxy**: hidden, its own
physics switched off, and its position, size, speed and status written every
frame from the **guest player** -- the character's own game running only its
player code on a second machine, against a copy of the host's terrain. The
host's enemies, platforms, triggers, camera and checks see the proxy exactly
as they would see their own player, so almost everything the host does needs
no change. What passes between them is a small set of **events**: the guest
tells the host "I bumped this block", "I threw a hammer here", "I want to
enter this pipe"; the host tells the guest "you were hurt", "bounce", "you
got a mushroom", "you are on this platform".

This is the guest-enemy design (R5) turned around. There, a guest enemy runs
its own code and the host describes its player to it; here, the guest player
runs his own code and the host describes its enemies, terrain and events to
him.

## 2. Pieces

### 2.1 The guest player engine (one per character's game)

A second machine for the character's game, exactly like the guest enemy
engines (`Guest/SmbEngine.cpp`, `SMB2U/GuestEngine.cpp`,
`SMB3/GuestEngine.cpp`): a `Soup::Bus` with `CopyRomFrom(host)`, a fresh
`Game` (or `LevelEngine` for SMB3), and a guest mode that runs **only the
player half** of the game's frame:

| Game | Per-frame player path it runs | Left out (the host does it) |
|---|---|---|
| SMB1 / SMBLL | `PlayerStateMachine` → `PlayerNormalBody` → physics, `HandlePlayerLevelCollision`; `ProcessPlayerFireballsAndBreath`; `UploadPlayerPose` (Player.cpp:181-209) | `ScrollLevel`/`ScrollScreenBy`, `TriggerColumnPipeline`, the sprite loop, the timer |
| SMB2U | `Player_CODE_128008` (the state machine, gravity, controls, `CODE_128565` collision), the throw, `DrawPlayerSprite` | the scroll (`CODE_14E137`/`CODE_14EE7A`), the sprite engine except the carried item |
| SMB3 | `CODE_23BFA7` → `CODE_23C33D` (controls, P-meter, collision, tail, special tiles, pose, draw), `CODE_27B299`'s fire/hammer throw | `CODE_23CFCA` (scroll), `CODE_278FC1` (sprites) |

It is given, each frame: the host's camera, a terrain band rebuilt from the
host (§3), and the player's pad. It gives back: the player's world box,
speeds, facing, size/power, status flags, his projectiles and attack boxes,
his OAM and graphics for drawing, his sound requests, and events from hooks
in his own collision and damage routines (§4).

A new interface next to `Guest::Engine`:

```cpp
class PlayerEngine {
    virtual void Begin(Character who, uint8_t powerUp, int x, int y, Facing) = 0;
    virtual void Step(const PlayerHostView& view, uint16_t pad, PlayerEvents& out) = 0;
    virtual void Apply(const HostToPlayer& in) = 0;   // hurt, bounce, pickup, carry, push, script
    virtual PlayerState State() const = 0;            // box, speeds, flags -- what the proxy mirrors
    virtual void Draw(std::vector<Soup::PPU::GuestObj>& out) const = 0;
    virtual uint8_t PowerUp() const = 0;              // for his profile (R4 unit 6)
};
```

### 2.2 The proxy (one per host game)

The host's own player, kept alive but emptied:

- **Its physics and collision are switched off.** Each host already has the
  switch nearby: SMB1/SMBLL's debug free movement (`RunDebugMovement`
  replaces `RunPlayerPhysics`; `$0716` disables level collision), SMB2U's
  `Player_HideAndFreezePlayerFlag`/`PlayerLocked`, SMB3's `$023D` debug
  movement. The proxy is a cleaner cousin of these: a port-side flag that
  skips the player's own controls, physics and tile collision.
- **Its state is written every frame from the guest** (the same fields the
  guest *enemy* engines already copy the other way, which is the proof of
  what each game's code reads about its player):
  - SMB1/SMBLL: X/Y (`$78/$0219`, `$BB/$0237`), speeds `$5D/$A0`, facing
    `$0202`, size/power `$0754/$0756` (as the guest's "big"/"has a
    projectile"), ducking `$0714`, hitbox index `$048F`, star `$07AF`, hurt
    timer `$07AE`, physics type `$28` (on ground or not), and `$06FF`/`$0755`
    so `ScrollLevel` scrolls by the guest's movement.
  - SMB2U: X/Y `$14/$28`, `$1E/$32`, in-air `$99`, ducking `$9A`, HP `$04C3`
    (big/small), star `$04E1`, hurt `$85`, state `$50`.
  - SMB3: X/Y `$43/$5E`, `$55/$70`, speeds `$8B/$9D`, in-air `$A6`, power-up
    `$BB`, facing `$BD`, star `$0553`, hurt `$0552`, ducking `$056F`.
- **It is not drawn.** Its OAM entries are parked; the guest is drawn instead
  (§6).
- **The host's triggers read it as ever**: SMB1's flagpole and axe, SMB2U's
  doors, jars, vines and Hawkmouth, SMB3's goal card and pipes. Where a
  trigger also wants a button (Down on a pipe, Up at a door), the host's
  check reads the guest's pad (§5).
- **The host's camera follows it** with its own code, fed by the proxy's
  position and per-frame movement.

### 2.3 Where it runs in the frame

Per host frame, in the host's player slot of its frame order:

1. The host builds the `PlayerHostView`: camera, terrain band, its enemies'
   boxes, platforms, water, the level's bounds.
2. The guest player **steps** with the pad: controls, physics, tile
   collision against the band, projectiles, pose.
3. The guest's events go to the host (§4): blocks bumped, coins taken, tiles
   entered, projectile boxes.
4. The **proxy is written** from the guest's state.
5. The host runs the rest of its frame as usual: camera, enemies (their
   contact with the proxy), platforms, triggers, HUD.
6. What happened to the proxy comes back as **host-to-player events**:
   hurt, killed, bounced, standing on or lifting an enemy, a pickup, carried
   by a platform, pushed by the screen edge, a scripted state (flagpole,
   pipe, door).
7. Drawing: the guest's objects go to the PPU as guest objects.

**Who decides a touch** (decision 1, §10): the **character decides the
action**, the **host decides its enemy's reaction**. The host's own
player-contact routine (`PlayerSpriteContact`/`StompOrHurtPlayer` in SMB1,
`CODE_12E0A3`/`CODE_12E169` in SMB2U, `CODE_2799D9` in SMB3) is replaced,
for a guest player, by one that asks the character's rule set what the touch
is -- a stomp (SMB1, SMBLL, SMB3 characters from above), a stand-on or a
lift (SMB2 characters from above, the pick-up button held), a grab or a kick
(SMB3 with a shell), or a hurt (from the side, unless star) -- and then runs
the host's own routine for that action on its enemy: SMB1's `StompSprite`
turns a Koopa into a shell exactly as it would for Mario; a lifted Goomba
becomes a carried host sprite that the guest's throw turns into a thrown
object. Items the proxy touches (power-ups, coins, 1UPs) stay the host's
collect routines, and come back through the pickup table (§8).

## 3. Terrain

The guest's collision code reads its own tile buffer (SMB1/SMBLL `$0500`,
SMB2U `$7E2000`, SMB3 `$7E2000`/`$7E4000`), so the band is rebuilt from the
host each frame, as the guest enemy engines already do -- but players need
far more than "solid or not":

| Kind (host → guest) | Why the player needs it |
|---|---|
| Empty, Solid, Top (semisolid) | walking, walls, platforms |
| Slope (+ floor height) | SMB3 hosts; an SMB1/SMB2 guest has no slopes and follows them the way guest enemies do (`FollowSlopes`) |
| Water | swimming physics |
| Hurt (spikes, munchers), Lava/pit | damage, death |
| Climbable (vine, ladder, chain) | climbing |
| Coin | collection (reported to the host, §4) |
| Bumpable block (with the host's reward), brick | head bumps |
| Pipe mouth (down / side), door, jar, flagpole, axe, goal | the host's triggers (§5) |
| Conveyor, ice, quicksand, spring | host-specific physics, where the guest's game has an equivalent |

Each guest game gets a table from these kinds to its own metatiles (SMB1:
coin `$E9`, ? block `$58`, brick `$51`, vine `$62`...; SMBLL's differ; SMB2U
and SMB3 likewise), so its own collision code does the native thing. A kind
the guest's game does not have maps to the nearest (SMB1 has no ice: plain
ground; SMB2 has no slopes: followed as a guest enemy follows them).

The band is the host's rows around the camera, with the guest's own row
numbering; SMB3's 27-row band leaves headroom above a one-screen host (§7).

## 4. Guest to host: what the player does

Hooks in the guest's own routines report instead of acting (as the guest
enemy engines' `GuestReportsHurt` do today):

| Event | Guest hooks (examples) | Host does |
|---|---|---|
| Bumped a block at (x, y), big or small | SMB1 `BumpBlock`, SMB3 `CODE_23D567`/`23D61C`, SMB2U none | its own bump at that cell: reward, bounce sprite, brick break, **its check** |
| Took a coin at (x, y) | SMB1 `CollectCoinTile`, SMB3 `CODE_23D4C9` | its own coin routine at that cell (counter, sound, **its check**) |
| Plucked / pulled at (x, y) | SMB2U `CODE_1286CF` | SMB2U host: its own pluck; other hosts: nothing to pluck |
| Attack box (fireball, hammer, tail, kicked or thrown object) | the guest's projectile slots, SMB3's tail box, SMB2U's thrown slot | tests its enemies against it (the Director's `Hazards` → `enemiesHit` path, already built for guest enemies' shells) |
| Wants a transition (Down on a pipe, Up at a door or vine top) | the pad, at the proxy's cell | its own trigger (§5) |
| Died on his own (pit, time) | the guest's kill routine | its own death and restart |

## 5. Host to guest: what happens to the player

| Event | From | Guest does |
|---|---|---|
| Hurt | the host's hurt routine entered for the proxy | his own damage routine (SMB3's ladder, SMB1's shrink, SMB2's heart) |
| Killed | the host's kill | his own death animation, then the host's death flow |
| Bounce (a stomp) | the proxy's Y speed set to the host's bounce | his own stomp bounce (and his stomp chain) |
| Pickup (mushroom, flower, leaf, star, 1UP, heart...) | the host's collect routine for the proxy | the effect table (§8) |
| Carried / pushed | a host platform or lift moving the proxy; the screen edge clamping it | moved by the same amount |
| Scripted | the host puts the proxy in a scripted state (flagpole, pipe, door, walk into the castle, goal walk) | follows the proxy's position with a mapped pose (walk, climb, stand, front) until the host lets go |

Transitions are therefore **the host's**, always: the host's own pipe,
door, jar, vine and flagpole code moves the proxy, and the guest is drawn
following it. This keeps every level exit, warp and sublevel change exactly
as the host has them -- including R4's level ends and the checks.

## 6. Graphics and sound

- **Drawing.** The guest's OAM becomes `Soup::PPU` guest objects from a
  GuGFX bank holding the guest machine's VRAM and OBJ colours. Players
  stream their pose tiles every frame (SMB1 `$0A8000` pages, SMB2U bank
  `$2F` rows, SMB3's six rows), so the player's bank is refreshed each frame
  (only the OBJ half of VRAM and the player's palette row need copying). The
  host's own player entries are parked.
- **Sprite order.** Guest objects draw after the 128 OAM entries (lowest
  priority), so host enemies draw in front of the guest player. Acceptable
  first; a later PPU option can put a guest object at a chosen OAM position.
- **Sound.** Guest effects go out on the host's free channels, as guest
  enemies' do: SMAS numbers its effects the same in all four games. Music
  (the star, the P-switch) is the host's. A second SPC for effects the host's
  sound program lacks (roadmap §3.6) waits until one is found missing in
  practice.

## 7. Camera and height

- Horizontal: the host's own camera code, following the proxy.
- Vertical levels (SMB2U, SMB3): the same, following the proxy's Y.
- **One-screen-tall hosts (SMB1, SMBLL, SMB2U horizontal areas) and flight.**
  SMB3's raccoon and tanooki can fly far above. SMB1 itself lets the player
  go above the top of the screen and walk over the level, so the proxy's Y
  can be there too; the camera does not follow. Decision needed (§10).

## 8. Power-ups, damage, profiles

- The guest keeps his own damage model and power-ups, carried between levels
  by his profile (R4 unit 6: `Record::profiles`, `ForeignPlayer`).
- **The pickup table** (the user's, 2026-09-28) says what a host item does
  to each character. "One step" is the character's own power-up routine:
  small to big, big to fire -- and for SMB3 Mario, fire to raccoon.

| Host item | SMB1/SMBLL guest | SMB2U guest | SMB3 guest |
|---|---|---|---|
| SMB1/SMBLL mushroom, fire flower | native | a heart container (up to 4), then heals | native: mushroom is the mushroom, flower the flower |
| SMB2 mushroom, recovery heart | one step: small to big, big to fire | native | one step: small, big, fire, raccoon |
| SMB3 mushroom, fire flower | mushroom big, flower fire | a heart container (up to 4), then heals | native |
| SMB3 leaf, tanooki, frog, hammer suit | one step, as SMB1's own routine does (small to big, big to fire) | a heart container (up to 4), then heals | native |
| Star, 1UP | star, life | star, life | star, life |
| Poison mushroom (SMBLL) | hurt | hurt | hurt |

- **HUD.** The host's status bar stays. The guest's own essential gauge (SMB2's
  life meter, SMB3's P-meter) is drawn as guest objects in a corner.

## 9. What stays hard

- **Carrying** (decided: the character's rules). SMB2's characters stand
  on any host enemy and lift it over their head with the pick-up button, then
  throw it -- an SMB1 Goomba carried by Peach is a host sprite that follows
  her and becomes a thrown object hurting what it hits. SMB3 Mario grabs as
  SMB3 does. Characters without a carry (SMB1/SMBLL Mario and Luigi) carry
  nothing.
- **SMB2's bosses without a carry.** Some SMB2 bosses are beaten only with
  thrown objects (mushroom blocks, eggs, Mouser's bombs) and cannot be
  stomped. An SMB1/SMBLL character cannot throw, so either the game makes
  sure he can get a fire flower there (and his fireballs hurt the boss as a
  thrown object would), or he never meets those bosses -- which for a seed
  with "Always play as" SMB1 Mario means SMB2's boss levels are left out of
  the run or of his path. Decided at R6.3, when SMB2 levels get guests.
- **Water and host-only physics** (SMB2U quicksand, SMB3 ice and conveyors)
  map to the guest's nearest or nothing.
- **Randomizer logic.** A flying SMB3 Mario skips what an SMB1 level expects;
  an SMB2 character cannot break SMB1 bricks from below. Nothing in the
  randomizer checks beatability yet (no solver), so R6 changes nothing there
  until one exists.

## 10. Decisions (the user, 2026-09-28)

1. **The character's rules win.** SMB2 Peach stands on an SMB1 Goomba, and
   can lift it over her head and throw it; SMB3 Mario stomps an SMB2 Shy Guy
   as SMB3 would. The exception is SMB2's throw-only bosses (§9): a character
   without a carry must be able to get a fire flower there, or never meet
   them.
2. **Carrying** follows from 1: each character carries as his own game lets
   him, host objects included.
3. **Above the top of one-screen levels:** he may jump and fly above the
   screen. The camera follows him horizontally only, and he never wraps from
   the top of the screen to the bottom (SMB1's Y must not roll over).
4. **The pickup table** is the user's own, as in §8.
5. **The first pairing is SMB3 Mario in SMB1 levels.** (SMB1 and The Lost
   Levels' Mario are the same engine, so a smoke test between them would
   prove little.)

## 11. Milestones

| # | What | Done when |
|---|---|---|
| **R6.0** | `PlayerEngine`, the proxy switch in each host, terrain v1 (empty, solid, top, pit), the camera, drawing, profiles in and out. One pairing. | The guest walks, runs, jumps, lands and falls into a pit in a host level, the camera follows, and his own game's trajectory on flat host ground matches a native run of the same inputs frame for frame. |
| **R6.1** | Contact: the host's enemies against the proxy (stomp, hurt, star), attack boxes against the host's enemies, the pickup table, bumps and coins through the host (with checks). | Scripted runs: stomp a host Goomba, get hurt, fireball/hammer a host enemy, bump a ? block for the host's mushroom and grow. |
| **R6.2** | Transitions and ends: pipes, vines, doors, jars, flagpole, axe, goal, death and restart, through the host's own code. | Every exit of the pairing's host levels reached by the guest in a sweep, R4 detours and checks unchanged. |
| **R6.3** | The other hosts for the first character, then the other characters (SMB1/SMBLL Mario and Luigi, SMB3 Luigi, SMB2's four), with their terrain tables and hooks. | Each character × host pair passes R6.0-R6.2's scripts. |
| **R6.4** | The seed panel's "Always play as" enabled; a Mario randomizer "from every game's cast" option. | A run played through with a chosen character. |
| **R6.5** | Polish: sprite order, HUD gauges, a second SPC if an effect is missing, water and host-only physics. | Play-testing. In progress: §21. |

## 12. Verification

- **Same code, same trajectory.** A guest player on flat host ground, with
  scripted inputs, must move exactly as his own game moves him on flat
  ground of its own. Each game's player trace tools (`Smb1PlayerProbe`,
  `Smb3Probe --trace`) already record that; R6.0 compares the two.
- **The host is unchanged without R6.** With no guest player, the proxy
  switch is off and every host runs as today: `wram_gate.py`,
  `Smb3Probe --check`, the SMB2U decode sweeps and RandomizerCheck stay
  identical.
- **Scripted pairings** in `Tools/RandomizerCheck`, one per milestone, as R4
  and R5 were tested.

## 13. R6.0 as built (2026-09-28)

SMB3 Mario plays SMB1's levels as himself. The pieces, as §2 planned them:

- **`Guest::PlayerEngine`** (`Games/Guest/Player.h`): `Begin` (his profile's
  power-up and the frame counter's phase), `Place` (put him where a
  host-owned state has the proxy, standing), `Step` (one frame of his own
  code against a `PlayerHostView`: camera, terrain, controller 1 raw),
  `PushX` (the host's screen edge moved the proxy), `SetPowerUp`, `State`,
  `Draw`, `PowerUp`. The Director owns one per character's game
  (`Director::PlayerFor`) and draws the one a host shows (`ShowPlayer`),
  in front of the guest enemies; `Clear` hides it.
- **SMB3's engine** (`SMB3/GuestPlayer.cpp`): a second machine (ROM copied,
  and **SRAM** -- the controller type and the SMAS debug flag are read from
  it; without it, open bus turned A into the debug free-flight toggle) that
  runs `CODE_23BFA7` whole, with one switch in the cartridge's code:
  `LevelEngine::guestPlayer` makes `CODE_23CFCA` (the scroll, its edge clamp
  and vertical follow) a no-op. Around it: the host's camera X; a camera Y
  of his own that follows him ($70 above, never above the band's top), so
  `CODE_23C261`'s pit line never fires and "above the level" still means
  above the band; tileset 1's thresholds and the band filled from the host
  as the guest enemies' is (`$30 = $7E`, the level buffer's bank, which the
  loader would have set); the timer full; `$B9` set, so the first-frame
  placement never runs. Drawing emulates `CODE_20F671`'s pose-tile upload
  into a GuGFX bank (56 + game) over SMB3's global sprite graphics, with
  palette row $F0 from his machine each frame.
- **SMB1's proxy** (`SMB1/GuestPlayer.cpp`, `Options::guestPlayer`): in
  state 8, `PlayerNormalBody` steps him instead of `RunPlayerPhysics`, skips
  `HandlePlayerLevelCollision`, and writes his position, speeds (Y as whole
  pixels), facing, size, power-up, ducking and `$06FF` into SMB1's player;
  `ScrollLevel` then scrolls by his movement and its edge clamp pushes him
  back. SMB1's player is never drawn (`$0755` still written). Other states
  are SMB1's, and he is `Place`d at the proxy. A fall out of the level is
  SMB1's: once `$BB` >= 2 SMB1's own physics finish it, he is hidden and
  small; SMB1's death state makes him small too. Power-up changes go out as
  `Guest::PlayerReport`s, which Cartridge collects into its profile reports.
- **Coordinates:** SMB1 and SMB3 share the convention (X the left of a
  16-pixel body, Y the top of a 32-pixel box), so the proxy's position is
  his; the band's top is 144 pixels above SMB1's screen.

**Verified** (`RandomizerCheck --only guestplayer`, in the full run):
walking, a walking jump, a run into P-speed, a running jump and a hop on
SMB1's flat ground (1-1 with the rows above the ground cleared) are SMB3's
own trajectory frame for frame -- position, both speeds, the in-air flag
and the pose, 240/240 frames -- against native SMB3 on 1-1 made flat the
same way, as small, big and raccoon Mario, and so is a raccoon flight that
takes him 219 pixels up and 29 frames above SMB1's screen with the proxy
above it too (never wrapped). The native run is given the guest's frame
counter and the six bytes that are only history (the speed fractions
`$074E`/`$0760`, the acceleration's carry phase `$055C`, the walk
animation's `$0574`/`$057F`/`$BA`), and the pad a frame earlier, since
SMB3 polls in its VBlank. He stands where SMB1's Mario stands ($B0), SMB1's
player follows him every frame and its camera scrolls; he falls into 1-1's
first pit, is hidden, small, reported to his profile, SMB1 takes a life and
he is back in the restarted level; without the option nothing is drawn.
`wram_gate.py --probe`, `Smb3Probe --check` and EnhancementsCheck
unchanged.

**Left for later milestones:** contact with SMB1's enemies (SMB1's own
contact code sees the proxy, so a Goomba walking into him kills him the
SMB1 way -- R6.1 makes the touch the character's), blocks and coins (the
band has no ? blocks or coins yet: SMB1's coins are pass-through, its blocks
solid), his fireballs and tail, pipes, vines and the flagpole (R6.2: the
host's states already carry him), sounds beyond his own effects, the level
preview's SMB1 Mario, SMBLL as a host (its `SmbHost.inc` twin) and the app
setting (R6.4).

## 14. R6.1 as built (2026-09-28)

SMB3 Mario touches SMB1's enemies, blocks, coins and items. The rule of §2.3
held without exception: SMB1's own contact code decides what a touch is
(it sees the proxy), SMB3's code decides what it does to him, and SMB1's
code what it does to its enemy.

- **Hurt and death.** `HurtOrKillPlayer` hands the proxy's hurt to
  `PlayerEngine::Hurt`, which runs SMB3's own `CODE_27A4C7` on his machine:
  a power level down (the suit flying off, his blinking, `$0578`'s change on
  his next frame) or death. A loss sets SMB1's hurt timer and returns; a
  death runs SMB1's kill arm (the hop, the music, the restart) with him in
  SMB3's death pose ($96). His blinking and his star are mirrored into
  SMB1's hurt and star timers every frame, so SMB1's enemies leave him
  alone or die at his touch; SMB1's star music ends when his star does.
- **Stomps.** SMB1's stomp turns the proxy's Y speed upward; after the
  sprite loop that becomes his own bounce, SMB3's `$C0`
  (`PlayerEngine::Bounce`).
- **Items.** `CollectPowerup` hands SMB1's mushroom and flower to his own
  collect routines (`CODE_288E94`, `CODE_289058`: the grow, the flower's
  palette flash) and the star to SMB3's star; SMB1 keeps the sprite, the
  score, the sound, the star music and the 1UP.
- **Blocks and coins.** His band gains two kinds (`Guest::Tile::Coin`,
  `Block`, a guest player's only): SMB1's coins become tileset 1's `$40`
  (walked through) and every tile a head hit would hand to `BumpBlock` (below
  its class's bump limit) becomes `$60` (solid, in `CODE_23D567`'s head-bump
  range). `LevelEngine::guestPlayerHits` makes `CODE_23D61C` (the reward) and
  `CODE_23D4C9`'s coin report the cell instead of acting; SMB1 then runs
  `BumpBlock` there (the proxy put under the block for its bounce sprite)
  and `CollectCoinTile`, so the rewards, bricks, coin counts and the check
  catalogue's reports are SMB1's own.
- **Attacks.** His machine runs `CODE_27B299` after his frame (the throw,
  the fireballs' and hammers' flight and bounces). Fireballs (state 1),
  hammers (state 2) and the tail on its hitting frames (`CODE_27A5E1`'s
  box) come out as attack boxes; SMB1 tests them against its enemies with
  `FireballEnemyCollision`'s filters and kills with `KillSpriteWithFireball`
  (Bowser's hit points, the fireproof Buzzy Beetle -- which a hammer or the
  tail does kill), and a fireball that hits bursts. SMB1's own fireball
  throw is off for him (the proxy's power-up reads fire whenever he is).

**Verified** (`RandomizerCheck --only guestplayer`, in the full run):
dropped onto SMB1's Goomba he squashes it and bounces at `$C0`; big, a
Goomba shrinks him by SMB3's rules and he blinks, still playing; small,
the next one kills him and SMB1 takes a life; his head pays out 1-1's coin
? block, and the mushroom block's mushroom grows him when he walks into
it; a loose coin is collected and erased; fire Mario's fireball and
raccoon Mario's tail knock a Goomba over with its points, SMB1 throwing
nothing of its own. R6.0's native comparisons are unchanged with the
extended-sprite pass in his frame; `wram_gate.py --probe` 154/154
IDENTICAL, `Smb3Probe --check` and EnhancementsCheck pass.

**Left:** shells (kicking and SMB3's grab-and-carry of SMB1's shells, which
needs the carry of §9), SMB1's springboard, platforms and lifts (riding),
hidden blocks and vines (R6.2), and the size-change freeze (SMB3 freezes
the world while he grows or shrinks; SMB1's enemies keep moving).

## 15. R6.2 as built (2026-09-28)

Every transition is SMB1's own, fired by SMB1's own conditions:

- **Triggers.** For the proxy, `PlayerNormalBody` now runs SMB1's
  `HandlePlayerLevelCollision` in a triggers-only mode
  (`GuestPlayerTriggers`): coins, bumps and wall pushes stay his
  (`guestTriggersOnly_` stops `CollectCoinTile`, `BumpBlock` and
  `PushPlayerOutOfWall`), and if nothing triggered, whatever it did to the
  proxy's position, speeds and physics is put back. A trigger -- a pipe
  entered down (Down on the seam of its top tiles) or sideways, a warp
  pipe, the flagpole, a vine's top, the axe -- keeps it all, and SMB1's
  states move him from there while he is put where the proxy is. SMB1's
  own player leans a pixel into a wall before being pushed out, so its
  side probes see a side pipe's mouth; his collision stops him flush, so
  standing and pressing into something the proxy leans two pixels that
  way for the probes.
- **His band** follows SMB1's rules for its player: a tile at or above
  its class's land limit (the flagpole, the vine's top) is nothing; SMB1's
  vine column (`$2A`, which a vine sprite writes and `GrabFlagpole`
  climbs) and `$62`/`$63` are `Guest::Tile::Climb`, SMB3's `$85`, which
  his own `CODE_23C704` climbs with Up.
- **Drawing.** Going into a pipe SMB1 clears its player's priority bits
  (`$0256`); he is drawn behind the foreground too (`PlaceStyle::behind`).
  In the end-of-castle cutscene (game mode 2) he walks in SMB1's player's
  place (`GameMode02_Cutscene` calls `GuestPlayerFrame` instead of
  `UploadPlayerPose`; SMB1's walk moves the proxy).
- **A fix:** `Place` now leaves him in the air (`$A6` = 1): SMB1 puts its
  player anywhere (a room's drop-in), and a jump pressed on the first
  frame back in control was a jump from thin air. On the ground, his own
  collision lands him on that frame.

**Verified** (`RandomizerCheck --only guestplayer`, in the full run):
Down on 1-1's fourth pipe takes him in (state 3, drawn behind the pipe)
and into the bonus room, and walking into its side pipe takes him back out
to 1-1; running 1-1 he grabs the flagpole, SMB1 walks him into the castle
and on to 1-2; a vine SMB1 grows out of a bumped block, he climbs by
SMB3's rules; running 1-4 he reaches the axe and walks the cutscene, drawn
once. `wram_gate.py --probe` 154/154 IDENTICAL, `Smb3Probe --check` and
EnhancementsCheck pass.

**The sweep** (`RandomizerCheck --only guestsweep`, a diagnostic, not a
gate): a naive auto-runner (SMB1's enemies cleared, run right, jump at a
wall or a gap) as big SMB3 Mario reaches an exit in 8 of SMB1's 32 levels
(1-1, 3-1, 3-2, 4-1 by the flagpole; 1-4, 2-4, 5-4, 6-4 by the axe); the
rest end in the runner's own limits (mushroom platforms, lava timing,
Hammer Bros' hammers, a swimmer that needs taps, not a held button). Every
kind of exit is checked by its own staged run; a sweep that plays each
level to its end needs a real planner, left for later.

**Finished the same day** (the gaps R6.2 first left):

- **Invisible blocks.** SMB1's `$62`/`$63` (the port's `IsClimbableTile`,
  which is `CODE_03E5FA`'s invisible-block test -- `ProbeLevelTile` hides
  them from all but the head probe) are `Guest::Tile::Hidden`, SMB3's `$03`
  (below page 0's floor, in `CODE_23D567`'s head-bump range): walked
  through, bumped from below; SMB1's `BumpBlock` reveals it and his head
  stops there (`PlayerEngine::HitCeiling`). R6.2 had them as vines.
- **Springboards.** Landing on SMB1's springboard (`StartSpringboard`'s
  `$070E`) is a trigger: SMB1's springboard holds the proxy while its plate
  squashes, and when it lets go he bounces his own way -- SMB3's note-block
  bounce, `$C8`, or `$90` when SMB1 chose its tall one because the jump was
  timed (`PlayerEngine::Spring`).
- **Platforms and lifts.** When SMB1's rider pass has the proxy standing on
  one (it set it grounded though his frame had him in the air, or carried
  and snapped it), he rides it where SMB1 put him (`PlayerEngine::Ride`):
  his band cannot hold a moving sprite.
- **Water.** SMB1's underwater levels set SMB3's whole-level water
  (`$0584`, which `CODE_23C4BA` reads as water on every probe), so he swims
  by SMB3's rules; above the level's top row is a ceiling, since SMB1 keeps
  its swimmer below it.
- **Poses.** In SMB1's scripted states he takes a pose of his own
  (`PlaceStyle::pose`): SMB3's climb on the flagpole and a vine's exit, the
  walk cycle (`DATA_21E958`) where SMB1 walks its player (into the castle,
  the cutscene, a level's entrance), the death frame, else standing.
- **The level preview.** "WORLD 1-1" shows him where SMB1's player stands
  (`DATA_03F85B`'s screen `$60`, `$40`), its OAM entries parked, until the
  level runs.

Verified by staged runs on 1-1 and 2-2 (`CheckGuestPlayerHostMotions`): an
invisible block walked through and bumped for its coin; a springboard's
timed bounce launching him above the screen; 172 of 200 frames riding a
moving girder, carried 50 pixels; strokes lifting him in 2-2 but not out of
the water; SMB3's climb pose on 1-1's pole and a four-frame walk into the
castle; the preview showing him in SMB1's player's place. A new
`Game::DebugSpawnSprite` (SMB1) stages sprites the way the sprite list
does.

**The three leftovers, closed the same day:**

- **His game's freeze.** SMB3 stops the world while he grows, shrinks or
  takes the flower (`$9C`, less a death or a pipe: `PlayerState::
  freezesWorld`); SMB1 holds its sprites and timers still for it with its
  own `$0747` freeze timer, as its own size changes do. His hurt blinking
  is mirrored into SMB1's hurt timer exactly (set while he blinks, clear
  otherwise): it is one of SMB1's slow timers, and left to run down it
  outlasted his blinking by up to 40 frames, long enough for a Goomba's
  touch to be spent on nothing.
- **Carrying SMB1's shells.** Where SMB1 would kick a still shell
  (`CODE_03DEE9`, split out as `Game::KickShell`), he picks it up if his
  grab button is held (`PlayerState::wantsCarry`: SMB3's run button, not
  swimming, climbing, in the shoe or a frog). The shell is held where SMB3
  holds things (`CarryPosition`, `CODE_279671`'s offsets), its own motion
  stopped, out of SMB1's contact with him, with SMB3's carrying poses
  (`$06A4`/`$06A5`, which the held sprite's routine sets in SMB3); letting
  go kicks it SMB1's way with SMB3's kick pose, and it is dropped if he is
  hurt, leaves the normal state or the Koopa wakes. A held shell that
  touches an enemy knocks both over, SMB3's rule.
- **His sprite rank.** libSoup's `GuestObj::before` (new; the default,
  0xFF, keeps every existing guest behind all of OAM): a guest object drawn
  at OAM entry N's rank, in front of what N is in front of. SMB1 hands him
  its own player's first entry (`$0B45 >> 2`, `PlayerHostView::oamOrder`),
  so he is in front of the vine he climbs, as SMB1's player is.

Verified: a guest object behind OAM by default, in front of entry 0 at its
rank and behind it at entry 1's (a PPU-level check); shrinking freezes
SMB1's Goomba for all 45 frames of it, and it walks on after; a staged
Koopa stomped, its shell picked up with the run button, carried 90 frames
in his hands with the carrying pose and kicked on letting go; his objects
at SMB1's player's OAM entry. RandomizerCheck 361/361, `wram_gate.py
--probe` 154/154 IDENTICAL, `Smb3Probe --check` and EnhancementsCheck
pass.

## 16. R6.3 as built

R6.3 goes in five steps: The Lost Levels as a host for SMB3 Mario; SMB3
Luigi; SMB1/SMBLL Mario and Luigi as guest engines; SMB3 as a host; SMB2's
four characters and SMB2 as a host.

### 16.1 The Lost Levels as a host (2026-09-28)

The Lost Levels is SMB1's twin, and its hooks sit in the same routines
under its own labels, so SMB1's host half moved whole into
`Games/Guest/SmbPlayerHost.inc`, included into each game's namespace by its
`GuestPlayer.cpp` after a few traits: the host's game ID, its two coin
tiles (SMB1 `$E9/$EA`, SMBLL `$EA/$EB`), the column a vine sprite writes
(SMB1 `$2A`, SMBLL `$2F`), and whether that tile is a vine in water too
(not in SMBLL, where `$2F` is also the water's surface). SMBLL's hooks are
SMB1's, one for one (`Player.cpp`, `SpriteCollision.cpp` with its own
`KickShell` split, `Fireballs.cpp`, `Collision.cpp`, `Blocks.cpp`,
`Cutscene.cpp`, `LevelGraphics.cpp`, `Game.cpp`, `Sprites.cpp`). Its own
additions carry over without new code: the wind blows him (its push,
`CODE_0FF24F`, runs after his step and moves the proxy he follows), and
the poison mushroom hurts him (SMBLL's collect path sends it to
`HurtPlayerFromSprite`, which is his own damage).

Verified (`RandomizerCheck --only guestplayer`, "R6.3"): small and big, on
The Lost Levels' flat ground his trajectory is native SMB3's, 240/240
frames; a stomp on its Goomba; its wind moving him; its poison mushroom
taking him from big to small; a pit's death and restart (a life gone,
small again, drawn); and the auto-runner (now with The Lost Levels' land
limits, and an optional lift out of a pit, since its jumps fall short of
1-1's first wide gap) reaches 1-1's flagpole and SMBLL moves on to 1-2.
SMB1's own R6 checks are unchanged. RandomizerCheck 368/368, `wram_gate.py
--probe` 154/154 IDENTICAL.

### 16.2 SMB3 Luigi (2026-09-28)

SMB3's Luigi is SMB3's player engine with the character byte (`$0726`)
set to 1, which is everything SMB3 itself changes for him: his palette
(`CODE_23C467` picks Luigi's `DATA_23C451` entry), his graphics
(`CODE_22E000` adds its `$09` page offset), his controller half
(`CODE_23DFDE` and `CODE_23DD8F` read `...P1 + character`, so the engine
now writes the one pad into both players' halves) and his power-up's slot
(`$0747 + character`). His physics are Mario's, as in SMB3.
`MakeSmb3PlayerEngine` takes the character, and `Director::PlayerFor(game,
character)` keeps an engine per character (`players_[game][character]`);
a host asks for `CharacterIndex` of its option's character, and its
profile reports already carried it.

Verified in both SMB1 and The Lost Levels: SMB3's character byte is 1, his
palette row is the ROM's Luigi entry and not Mario's, big lives in `$0748`;
on flat ground his trajectory is native SMB3's, 240/240 frames (reading
P2's half); after the same frames as an SMB3 Mario session, in the same pose,
his pose graphics come from other sources; hurt while big, he is small and
the report goes to SMB3 Luigi's profile. RandomizerCheck 375/375,
`wram_gate.py --probe` 154/154 IDENTICAL, `Smb3Probe --check` and
EnhancementsCheck pass.

Not yet wired to the app: `Options::guestPlayer` is set only by the checks
until R6's characters and hosts are all in and "Always play as" is enabled.

### 16.3 SMB1's and The Lost Levels' Mario and Luigi (2026-09-28)

`Guest/SmbPlayerEngine.cpp` is the `PlayerEngine` for all four: a second
copy of the game on its own machine (the ROM and the host's SRAM copied
in), stepped through `Guest/SmbPlayerGuest.inc`, which each game's
`GuestPlayer.cpp` includes after its traits, beside the host half. Each
frame it writes the camera, fills the `$0500` metatile buffer for the
camera's two pages with the game's own tiles for each terrain kind (the
used block for solid ground -- `$FC`/`$FD`, at the bump limit, so never
bumped -- a `$C0` ? block, the coins, the vine, the invisible block), puts
the pad in both players' halves and runs the controller remap, then the
main loop's bookkeeping (`DecrementTimers`, the frame counter, the OAM
reset) and Gameplay's player half: the state (normal, grow, shrink, the
size change's tail), fireballs and breath, `UploadPlayerPose` and the star
palette cycle. A flag, `guestPlayerEngine_`, does the rest in the game's
own code: `PlayerNormalBody` skips `ScrollLevel` and the fall out of the
level (both the host's), and `CollectCoinTile` and `BumpBlock` report their
cell instead of acting (the host collects and bumps its own). The
character is `$0753` (palette, and The Lost Levels' Luigi's physics) and
`$0EC2` (graphics). Host-owned states are drawn through the game's own
forced pose (`$03CE`, which the castle doorway uses): the standing frame, a
walk cycle, the climbing frame, the death frame. Drawing is the OAM from a
GuGFX bank (56 for SMB1's player, 57 for The Lost Levels') with the global
sprite tiles, the pose's 256 bytes at VRAM `$6000` and the palette mirror.
SMB1's characters carry nothing, so `wantsCarry` stays false and a still
shell is kicked.

Verified: for all four characters, small and big, each terrain kind's tile
reads back as that kind through the game's own host classification
(`GuestPlayerEngineSelfCheck`); in the other game's 1-1 on flat ground his
run is his own game's native run, 240/240 frames (448 px, 75 px high; The
Lost Levels' Luigi 437 px, 84 px high, and a control shows his run is not
its Mario's). Then R6.1's and R6.2's checks and the leftovers ran again
with The Lost Levels' Mario in SMB1 (stomp, hurt, death, coin, blocks,
mushroom, fireball, both pipes, the flagpole with his own poses, a vine,
the axe, the preview, an invisible block, the springboard, a platform, 2-2's
water, the freeze, the rank) and The Lost Levels' checks with SMB1's Mario
(stomp, wind, poison, a pit, the flagpole), all passing. The check helpers
now take the guest from `g_guestWho` and read his pose, climbing and
swimming his own game's way. RandomizerCheck 411/411, `wram_gate.py
--probe` 154/154 IDENTICAL, `Smb3Probe --check` and EnhancementsCheck
pass.

### 16.4 SMB3 as a host (2026-09-28)

`SMB3/GuestPlayerHost.cpp`. SMB3's player is the proxy, driven through a
new `LevelEngine::ProxyHook` with seven points (null for every engine the
cartridge's own run makes, so every hook is a no-op there):

- **Step**, in `CODE_23C33D` where the controls and the P-meter run
  (`CODE_23C4FA`, `CODE_23C3DE`): he steps and the proxy takes his
  position, speeds, in-air flag, facing, size, ducking, blinking and star.
  SMB3 keeps its own controls at the goal and while they are off
  (`GoalWalkAnimationTimer`, `DisableControlsTimer`): it walks the proxy and
  he is placed walking. The pad is SMB3's as polled, captured before the
  player's frame (`CODE_23DF67` remaps it in place).
- **AfterScroll**: `CODE_23CFCA`'s screen edge or `CODE_27A93D`'s platform
  carry moved the proxy, so he follows (`PushX`, `Ride`).
- **BeforeProbe/AfterProbe**: SMB3's own tile collision `CODE_23D364` runs
  on the proxy for its probes alone, with `CODE_23D4C9` (the touches) off
  and the position, speeds and in-air flag put back. `CODE_23DAF9`'s pipes
  and special tiles read those probes (`$0603`-`$0605`). This is the SMB1
  host's triggers-only idea.
- **BeforeDraw/AfterDraw**: SMB3's player is still drawn, for the on-screen
  position its sprites' contact reads (`CODE_27A322`). The OAM entries it
  wrote (found by a diff) are hidden, and he is drawn at the first one's
  rank.
- **Hurt**, in `CODE_27A4C7` once nothing protects the player: his own
  game's damage, or SMB3's death if it kills him.

After the player's frame, his coins and bumps go through SMB3's own
`CODE_23D4C9` at the cell as the head's probe (X = 1). This runs outside the
hook, because a nested engine would share the stack. His game's freeze sets
`$9C`. After the sprite passes, a stomp's bounce (`CODE_279A76`'s `$C0`) is
his own bounce. A sprite standing the proxy is his ride. A power-up SMB3
handed the proxy (`$0578`, with its grow, flash or puff) becomes his own
collect by the pickup table (a mushroom is the mushroom; anything better
is one step), and SMB3's own change and animation are cleared. A star is his
star, and his fireballs knock SMB3's enemies over (`CODE_27A615`, as a guest
shell's do). His terrain is SMB3's floor and wall thresholds (`GuestTileAt`);
a semisolid is ground only below his feet, the coin is `$40`, and a block is
a solid tile `CODE_23D567` would bump from below with the head's probe
(`DATA_21EC13`/`DATA_21EC03`/`DATA_21EC1B`/`DATA_21EC23`).

Verified with SMB1's Mario in SMB3:

- In 1-1 he stands on SMB3's ground, runs 351 px with the camera following
  223 px, and is drawn at SMB3's player's rank.
- On flattened 1-1 his run is native SMB1's, 240/240 frames small and big.
  SMB3 polls the pad in its VBlank, so its script leads by a frame.
- Contact:
  - an SMB3 coin taken;
  - both of 1-1's low ? blocks bumped by SMB3 (bounce sprite, coin);
  - 1-1's power-up block (`$61`, upper row) gives SMB3's mushroom, which
    grows him with SMB3 keeping none of its change;
  - his fireball knocks a Goomba over;
  - a stomp;
  - hurt big to small (blinking, still playing), then SMB3's death.
- A level with an enterable pipe (content 1, played in 1-1's slot): SMB3
  takes him in and he plays on in the next area.
- 1-1's goal: he jumps into the card, SMB3's goal walk carries him off (his
  own walk cycle), and the level is over.

Staging lessons, for the next host:

- A `Place` far ahead of SMB3's camera only meets its screen-edge clamp.
  Carry him a little past the scroll point each frame so the camera moves a
  few pixels a frame: SMB3 spawns each column's sprites as it passes, and a
  fast carry skipped the goal card.
- A block's item sits in slot 5.
- SMB3's items walk away from the player.
- The end card is `$41`, not the fortress's `$4A`.

RandomizerCheck 424/424, `Smb3Probe --check` and EnhancementsCheck pass,
`wram_gate.py --probe` 154/154 IDENTICAL.


### 16.5 SMB2's four characters, and SMB2 as a host (2026-09-29)

**The guest engine** is `SMB2U/GuestPlayer.cpp`: a second SMB2U on its own
machine, set up as the enemy engine is and then as the character's own
level start (`CODE_12FA14`: his palette and stats). Each frame it writes
the host's scene in as a horizontal level (a window of pages and rows; the
level buffer from the host's terrain: nothing `$40`, a floor only `$22`,
solid `$2C`, a block `$2D`, a coin a cherry `$4E`, a climbable cell a vine
`$80`), then runs `Player_CODE_128008` and `CODE_14DF9F`'s timers.

- SMB2's player bumps nothing and has no coins. A cherry his collision
  erases is the host's coin; a rise stopped under a host block is the
  host's bump.
- His damage is `CODE_129A52` without the knockback (a heart, or death).
- His "power-up" is his heart containers, 0-2, which is what an SMB2
  profile carries. A host item is one container (the pickup table).
- He is drawn from a GuGFX bank: the four rows `CODE_138B2A` would DMA to
  VRAM `$6000`/`$6100`, and the palette mirror's sprite half. SMB2's OAM Y
  is one line above SMB1's and SMB3's.

`PlayerState` gained what only SMB2's characters do: `ridesEnemies` (an
enemy under him is ground, not a stomp), `wantsLift` (the run button over
one, hands free, standing), and `threw` with the throw's speeds. The hosts
answer them:

- **SMB1 and The Lost Levels** (`SmbPlayerHost.inc`): `StompSprite` asks
  `GuestPlayerStandsOn` first, so a rider rides. `GuestPlayerRideStep`
  keeps his feet on the enemy's box and carries him by what it moved. A
  lift holds the enemy at `CarryPosition`. A throw flies it with gravity
  (+4 a frame, capped at `$3E`); it lands and slides, and kills the first
  enemy it touches and itself, or dies at a wall, off screen or below the
  level. Player contact skips the lifted or thrown slot.
- **SMB3**: a new `ProxyPoint::StandOn` in `CODE_279A33` does the same
  standing. Lifting in SMB3 is not done.

**SMB2 as a host** is `SMB2U/GuestPlayerHost.cpp`. It is the SMB1 host's
shape on SMB2's routines, and the file's header has the whole list. In
state 0 (not locked, not hidden), his step replaces `Player_CODE_128008`.
The proxy takes his state, and the screen edges `$08`/`$E7` hold him. Then
SMB2's collision runs triggers-only (`kProbeRestored` is put back unless a
state, door, vase, exit, teleport or lock fired). Spikes are his own
damage. `DamagePlayer` is his own damage, and a death is SMB2's.
`CODE_12E169`'s "stood on" mark (`$5B` bit `$20`) is his ride. A heart or
a container is one step, and a star is his star. His attacks knock SMB2's
enemies dead (status 02, `$E0`). His run button never reaches SMB2, so he
never lifts: the user's call, other games' characters do not carry SMB2's
enemies. In every other state SMB2 moves its player, and he is placed
there in the pose for that state (climbing, dying, behind a vase).

Three things only SMB2 needed:

- **Down on the ground is SMB2's duck, for the probe.** A vase asks for
  the ducking flag, and small SMB1 Mario cannot duck. The flag is in the
  restored set, so it only sticks when the vase takes him.
- **A trigger places him the frame it fires.** Before this, the vine's
  grab frame left him where his own step put him, one frame out of
  159.
- **SMB2 moving its player far while no player code ran is a teleport.**
  This covers the level's entrance, a vase's room, subspace, and the far
  side of a door. When the proxy is more than `$30` from where he was last
  put, he is placed there before stepping. Without this he began 4-1 where
  his own engine began (x 39) instead of at the entrance (120,80). He also
  entered a vase's room from his old position, and the screen-edge clamp
  pushed him into the room's wall.

Verified:

- **SMB2's four characters in SMB1's 1-1:** each stands and is drawn, and
  on flat ground his run is native SMB2's (4-1, which is horizontal from
  its start; 1-1 opens vertical), 240/240 frames each.
- **SMB2's Mario against SMB1:** he rides a Goomba (99 frames, carried 49
  px), and lifts and throws one. A Goomba hurts him, down to one heart.
  Death, a coin, a block bump and a mushroom all work. SMB1's
  pipe/vine/flagpole transition suites also pass as SMB2's Mario.
- **SMB2's Mario in SMB3's flattened 1-1:** his run is SMB2's own
  (240/240), he rides a Goomba (113 frames), and a touch from the side
  costs him a heart.
- **SMB1's Mario in SMB2's 4-1:** he stands, runs and scrolls. Flattened,
  his run is SMB1's own, small and big, 240/240 each.
- **SMB1's Mario against SMB2's enemies and items:** he rides a Shy Guy
  (108 frames, carried 54 px) and cannot lift it. A Shy Guy's touch makes
  him small. His fireball kills one. A heart makes him big, and a star
  gives him his star.
- **SMB1's Mario through SMB2's transitions:**
  - a vine grabbed with Up and climbed (157/157 frames in his own climbing
    pose);
  - a door with Up, running on the other side;
  - a vase with Down, standing in its room (2-1);
  - a pit, which is SMB2's death, with him small again.
- **The other games' characters in SMB2's 4-1:** SMB3's Mario and Luigi
  and The Lost Levels' Luigi stand, run and scroll it.

Staging lessons, for the next host:

- `FlattenSmb2` clears the sprite slots by default. Pass `false` whenever
  a sprite matters, including through a door: the door's own sprite drives
  the transition, and clearing it leaves the player locked for good.
- A vase needs a level with vases. One staged in 4-1 never finishes
  loading its room, for SMB2's own Mario too, so it is not guest code. It
  was not traced against the cartridge, which cannot reach it.
- SMB2's recovery heart rises: spawn it on him.
- A door staged in 4-1 leads back into 4-1 at (120,16), above its real,
  unflattened terrain. Keep flattening through the door.

RandomizerCheck 465/465, `Smb3Probe --check` and EnhancementsCheck pass,
`wram_gate.py --probe` 154/154 IDENTICAL. SMB2's frame check against the
cartridge (`Smb2uProbe --frame-check` through character select into 1-1,
running and jumping, then `frame_check.py`) is 1421/1421 frames identical.

### 16.6 The matrix: every character in every other game (2026-09-29)

R6.3's done-when is that each character × host pair passes R6.0-R6.2's
scripts. Until §16.5, only a few pairs ran whole scripts. The rest had a
movement check at most. `RandomizerCheck --only guestmatrix`
(`CheckGuestPlayerMatrix`) runs all ten characters through every other
game's scripts:

- **SMB1:** contact (or SMB2's contact), the fireball, the transitions and
  the host motions.
- **The Lost Levels:** flat run, stomp or ride, wind, poison, pit, flagpole.
- **SMB3:** host, contact, pipe and goal.
- **SMB2:** host, contact, and vine, door, vase and pit.

That is 456 checks, all passing, in about a minute. It is not in the
default run.

To make that possible, the host scripts take their guest from `g_guestWho`
(the default run sets it to SMB1's Mario for them). Their expectations are
now the guest's own game's:

- `GuestFlatRun` compares a flat run against the guest's own game's native
  run (SMB1/SMBLL, SMB2 or SMB3, with SMB3's one-frame pad lead), with the
  native runs cached.
- `GuestHurtSince`: a power-up lost, or blinking (SMB2's hearts are not its
  power-up).
- A rider rides where a stomper stomps.
- SMB2's characters, who have no fireball, skip the fireball checks.
- Poses go through `GuestPose`.

**A real host fix came out of it.** SMB1 and The Lost Levels scroll by the
player's own displacement (`$06FF`), and past `$70` on the screen only by
exactly that. So a move that was not his own step (a ride, a placing) left
the camera behind for good, further right than SMB1's own player can ever
be. With the camera lagging, the columns past his right edge were never
loaded. At 1-1's flagpole that meant the side probe read stale ring-buffer
data after the grab locked the scroll, re-grabbed a phantom pole, and
snapped him back every `$18` frames, so the level never ended.
`GuestPlayerStep` now lets the camera catch up from there, up to 4 pixels a
frame. The faithful path is untouched.

Harness fixes, none of them in the port:

- The auto-runner spares the fireworks generator (`$16`). The level end
  waits on it, so a run that happened to trigger fireworks never finished.
- The wall rescue keeps him below a castle's ceiling (`$40`), not on 1-4's
  roof.
- SMB2 Luigi is dropped onto a Goomba from lower. He falls slowly, and the
  Goomba walked out from under him.
- SMB3's run check clears 1-1's Goombas. A small guest's jumps can meet one
  from the side, which is a death, not a scroll failure.
- 1-4's run is carried past its first lava pit when the runner keeps
  falling in (The Lost Levels' Mario and Luigi), and the result says so.

Two methods lessons:

- **Keep debug output on the stream the test's own lines use.** Debugging
  to stderr while the checks write to buffered stdout put each trace ahead
  of its section header in the combined file, so traces were read as the
  wrong character's. That briefly looked like nondeterminism. The same
  binary is fully deterministic, even under load.
- **Test-runner teleports hide themselves.** A sideways teleport in SMB1 is
  not free: every one is permanent camera lag. Four rounds of runner
  tweaks moved failures between characters before the cause was found in
  the host.

## 17. R6.4 as built (2026-09-29)

### 17.1 Always play as

The seed panel's "Always play as" entries are live. A code asking for one is
no longer refused (`SettingsAvailable`). The chosen character plays his own
game natively (`SlotCharacter`, unchanged). In every other game he is the
guest player: `Randomizer::GuestPlayer(record, hostGame)`, which the app
hands each game as `Options::guestPlayer` (`UI::ActiveGuestPlayer`).

Any of the running file's records names him, since one run has one choice.
So a level from a game outside the run hosts him too. This matters in a
detour: the detour's module is the same `Cartridge` slot that
`ApplyGameOptions` sets every frame.

His power-up needs a home when his own game is not in the run. A
character's profile lives in his game's record (`Record::profiles`,
`1 + index`). When the file has no record for his game, it goes in the
file's first record, after its own characters, at
`1 + own count + Character`. That is still layout 1: an older reader never
reaches the extra bytes.

### 17.2 Random from every game's cast

A new setting, `GameSettings::anyCast`, is stored in byte 2, bit 6. It is
only valid with `randomCharacter`, so an older build refuses a code using
it. The panel lists it as "Random from every game's cast". The deal
(`DealCharacters`) draws from all ten characters instead of the content's
own game. Without the option, a seed deals exactly as before.

A slot whose pick is another game's character:

- has that character as its guest (`SlotGuest`/`SlotGuests`);
- has a native stand-in underneath, his persona's version in the level's
  own game (`SlotCharacter`: SMB3 Luigi's SMB1 slot is SMB1 Luigi's), so
  the host's own character logic is unchanged.

Each game takes its slots' guests as `Options::slotGuests`, plus every
character's profile power-up as `Options::guestPowerUps`. It sets
`slotGuest_` where it already applies its slot's character: SMB1's and The
Lost Levels' `RandoCharacterAtLevelStart`, SMB3's
`RandoCharacterAtLevelStart(slot)`, and SMB2's character select
(`RandoSetSlotGuest`). A detour carries the guest in `ForeignPlayer::guest`
(the app's player source fills it from `SlotGuest`), and `StartForeignLevel`
sets it. `GuestPlayerWho()` is `Options::guestPlayer` if set, else
`slotGuest_`. An engine is begun again whenever the character changes
(`guestPlayerBegunAs_`), and his power-up reports go to whoever it is.

The deal is uniform over the ten characters, so SMB2's four get 40% of the
picks. An SMB1 seed checked here dealt 29 of its 32 slots to other games.
Weighting by game is a possible later setting.

### 17.3 Verified

In `RandomizerCheck` (`CheckAlwaysPlayAs` and `CheckEveryCast`, in the
default run and `--only players`):

- **Always play as:**
  - the setting is accepted everywhere;
  - `GuestPlayer` and `SlotCharacter` agree;
  - a file without SMB3 keeps SMB3 Mario's power-up in its SMB1 record's
    guest part, and SMB1 Mario's own byte is untouched;
  - in play, SMB3 Mario plays SMB1's 1-1 as himself, big from his profile,
    and a change of his power-up goes back into it;
  - SMB3's own 1-1 has no guest.
- **Every game's cast:**
  - the setting's encoding round-trips, and it is refused without the
    random character;
  - an SMB1 seed deals from all four games, and every foreign pick is its
    slot's guest over the right stand-in;
  - without the option, no guests;
  - in play, SMB3 Mario plays 1-1 of a seed that dealt him there, and 1-2,
    dealt SMB1's own Mario, has no guest.

The "done when" of §11, a whole run played through with a chosen
character, is a play session and waits on the user.

## 18. SMB2's lift and throw in every host, never a boss (2026-09-29)

SMB2's characters stand on, lift and throw the other games' enemies, as in
SMB2. Bosses are the exception. Standing on a boss would stop a guest from
ever stomping it, so a boss is stomped by the host's own rules, never
ridden, and never lifted:

- SMB1 and The Lost Levels: Bowser (`$2D`).
- SMB3: the Koopalings (`$0E`), Bowser (`$18`), Big Bertha (`$2D`) and both
  Boom Booms (`$4B`/`$4C`).

**SMB1 and The Lost Levels** (`SmbPlayerHost.inc`) already lifted and threw
(§16.5). Bowser never reaches `StompSprite`, since his touch always hurts;
he is now refused explicitly as well. A thrown enemy that meets Bowser is a
hit on him, SMB1's own (`KillSpriteWithFireball`, his hit points), as
SMB2's bosses take what is thrown at them.

Two fixes to the thrown flight came from checking against Bowser:

- It landed 16 pixels too low. An SMB1 enemy stands where its Y + `$18`
  meets the ground (a Goomba on 1-1's floor is at `$B8`), not + `$10`.
- It now hits with its whole 16x16 body. An SMB1 enemy's own hitbox is a
  few pixels tall, so a thrown one passed through Bowser's legs.

**SMB3** (`SMB3/GuestPlayerHost.cpp`) is new:

- The ride's grab button lifts the enemy. It is held at the guest's
  `CarryPosition`, before the sprite passes (so it is drawn in his hands)
  and after them (over what its own routine did).
- A new `ProxyPoint::Untouchable`, at the top of `CODE_27997B` (the
  player's contact with the sprite in `$9B`), keeps what he holds or threw
  from touching him. His own attacks skip them too.
- The throw flies at his game's speeds with SMB2's gravity. SMB2 throws an
  enemy downward, at Y speed `$18` (`DATA_119B84`).
- The first enemy it meets is knocked over by SMB3's own `CODE_27A615`,
  which respects each sprite's immunity (`DATA_21B1AF` `$80`). The thrown
  enemy goes the way `CODE_27997B` knocks a sprite out: status 6 and a hop.
- A wall or the screen's edge ends it the same way. A pipe or a death drops
  what he holds.

Verified (`RandomizerCheck --only lifts`, and in the default run):

- The Lost Levels: stand, lift, and a throw that knocks over the next
  Goomba.
- SMB1's Bowser: never stood on or lifted; a Goomba thrown at him costs him
  a hit point (5 -> 4).
- SMB3: stand on 1-1's Goomba and lift it (59 frames in his hands,
  unhurt); a throw at a second Goomba knocks both over.
- SMB3: a real Boom Boom (spawned with status 1, held on 1-1's floor
  because his own collision expects his arena) is stomped by SMB3's
  contact, never stood on, and never lifted.

Staging lessons:

- An SMB2 pickup is an animation. A throw pressed during it is ignored, so
  wait about 30 frames.
- A Boom Boom left alone in 1-1 falls through the floor. An early version
  of the check dropped the guest after him, into the ground, which looked
  like a one-touch kill. Changing a ridden Goomba's ID to Boom Boom's runs
  his routine on a Goomba's data and walks off the end of a table. Spawn
  the real one instead.

## 19. R6.4 play-testing fixes (2026-09-29)

The user played a multi-game run (SMB1, SMB2 and SMB3; levels from other
games; enemies from all games; always SMB3 Mario) in the Release build.
Twenty-two reports: twenty fixed (the inventory one as its Starman case),
and two not reproduced -- the Bullet Bill hop (a wider stomp test in its
place) and the Bloopers. Each is now a check in
`RandomizerCheck --only r64` (`CheckR64Playtest`, also in the default run's
detour group) or in the group it belongs to.

| Report | Cause | Fix |
| --- | --- | --- |
| SMB1's level preview garbled when reached from SMB3's map | The detour started SMB1 past title state 2, whose `Level_State02_EnterLevel` resets (`$0774` and the rest) are what let the loader's sub-state 0 clear BG1/BG3 | `StartForeignLevel` runs the title's state 0 and loader (dark), and `FinishForeignStart` does state 2's reset and the rest once `$0772` reaches 2 (SMB1 and The Lost Levels) |
| Game over in an SMB1 detour: music on a black screen | SMB3 raises `$7E3955` at `CODE_208683` and only the level load (`CODE_208A53`) clears it; while set, VBlank never releases a wait, so `CODE_29E29D`'s fade waited forever | `HostForeignLevel` clears it on the way back |
| SMB3 Mario choppy in SMB1 | The camera catch-up (§16.6) measured his screen X after his move, so every running frame looked a few pixels past `$70`, and it added up to 4 on top: steps of 4, 1, 4, 1 | Measured at `$0755` (his screen X before the move, where SMB1's own scroll looks), and only past `$78` (`SmbPlayerHost.inc`): steady 3-4 at a run |
| SMB3 Mario's fireballs invisible | His bank had only `SpriteHomes::Globals`; the fireball tiles `$64`-`$67` are region 0 of a setting | `Overlay(setting 1)`, plains, after `Globals` (`SMB3/GuestPlayer.cpp`) |
| The SMB3 map's Mario not showing his power-up after a guest level; the power-up not carried into another game's level | With "always play as", nothing moved `$0747` to his profile and back | `Options::playAs` (`UI::ActivePlayAs`); each host's `HostForeignLevel` reports his power-up before the detour and restores it from the profile after (SMB1, SMBLL, SMB3) |
| All guest sprites invisible when a level is revisited | A detour's end restores the machine snapshot, PPU included, which put back the guest banks as they were; the Director's engines outlive it and upload a bank once, so the next visit drew from empty banks | `PPU::SetGuestBank(..., outsideSnapshots)`: the Director's banks (12 up) survive a restore; hosts' own shuffle banks (1-11, 63) stay machine state |
| SMB3 Mario drawn inside SMB1's pause menu | SMB1 hides every sprite while the menu is up; guests were still presented | `Director::Hide` while `$0776` bit 0 is set (`SmbHost.inc`) |
| SMB3's Hammer Bros jumping off the stage in SMB1 | The Bros pick a jump from Y's low byte (`CODE_22B2B8`): from `$80` up, only the high one. The guest band put SMB1's floor at `$160`, so a Bro on it took the short hop, whose 40 frames of passing through the ground carried it through the floor | The band's screen top is row 13 (was 9): SMB1's floor is at `$1A0`, a level's lowest ground, and a Bro standing there has Y `$180` |
| SMB2's Pokey half in the ground | Pokey has no gravity and its feet probe is its head's; its three segments hang below the head | The guest spawn lifts it `$30`, as SMB2's lists place it |
| SMB3 Mario falling through SMB2's quicksand | No terrain kind for it | `Guest::Tile::Quicksand` (SMB2's `$92`/`$93`, worlds 2 and 6). SMB3's band maps it to its own `$49`, and `CODE_23DD23`'s tileset test is skipped for a guest (`LevelEngine::guestPlayer`), so SMB3's own quicksand runs. SMB1's and The Lost Levels' guests stand on it. SMB2's own quicksand kill on the proxy is undone for a guest: what quicksand does to him is his own game's |
| Touching the screen's left edge kills (SMB1's 7-1 from SMB3) | SMB3's scroll clamp (`CODE_23CFCA`) is off for a guest, so a step past the host's left edge put his on-screen X at `$F8`+, and SMB3's right-edge death (`CODE_23C324`) killed him: his death pose, a pause, his own slow fall | `CODE_23C324` is the host's for a guest (`LevelEngine::guestPlayer`); both SMB3 bands also fill any screen left of the level's start with nothing, where they left an earlier screen's terrain |
| The SMB1 title visible while an SMB1 level loads, and Y there quitting to the SMAS title | `Level_State02_EnterLevel` (called at the start for its resets) asks for a fade-in, which lit the title the loader drew under the level's first state, with `$0ED6`'s title bit still set -- and X or Y at full brightness quits (`CODE_03823B`) | The start cancels that fade-in and makes the fade-out's own clears (`CODE_03C2B8`) itself; the screen stays blank until the preview (and reaches it ~30 frames sooner). The preview check now compares the preview proper: it had matched the title's fade frames on both sides |
| No stomp hop off an SMB1 Bullet Bill | Not reproduced (every staged stomp bounced, small and big, falling or launched). The host detected a stomp by the proxy's Y speed changing, which misses a stomp whose speed was already the stomp's `$FD` | `StompSprite` now flags the stomp for him (`guestPlayerStomped_`), a strictly wider test |
| SMB2's Pokeys walking through pipes | Its only probe is its head's, over a pipe its segments cross (SMB2 gives it open ground) | The guest engine turns a Pokey at a wall at any body row |
| SMB3 Mario's fireballs vanishing in SMB1 | `CODE_27B52E` ends a fireball more than `$C0` under `$0216/$0217`, which for a guest is his own following camera: a running jump ended the ones on the ground | The extended-sprite pass runs with the host's screen as `$0216/$0217` (its top `$20` up, so SMB3's `$C0` is the host's `$E0`) |
| A garbled SMB2 enemy (File A's seed) | Flurry's home worlds were 3 and 4 (a world 3 list names one); world 3's enemy graphics hold none of its tiles, and a guest draws from its first home | Flurry's home is world 4 alone (also fixes SMB2's own shuffle in worlds 1, 3 and 5). Every other SMB2 enemy was rendered as a guest and draws correctly |
| SMB1's Hammer Bros falling off the stage in SMB3 | As SMB3's did in SMB1: a Bro with Y's low byte under `$80` hops down through its floor, and a guest's Y is the host camera's | In guest mode the hop down needs a floor under its own (`GuestFloorBelow`), else the high jump |
| SMB3 Mario's star somersault never ending in SMB1, even into the next level | The somersault ends on landing in `CODE_279091`, inside the level loop's sprite pass (`CODE_278FC1`), which the guest never runs -- and his engine outlives a level | The guest's step makes that clear after his frame (landed, swimming or in quicksand) |
| A power-up from SMB3's inventory not reaching a level from another game | Every power-up (mushroom to hammer suit) carried, on generated runs and on the user's own File A seed; the one that did not was the Starman, which sets no power-up but `Overworld_UsedReserveStarFlag`, spent by SMB3's own player frame (`CODE_23BFA7`) as a level starts -- a detour never runs it, and the flag waited for a later SMB3 level | `ForeignStart::star`: SMB3's host passes the Starman on and spends the flag; SMB1, The Lost Levels and SMB2 start the level's play with star power (a guest player's own game's, and the level's timer and music) |
| Stomped SMB1 Cheep-Cheeps turning into Koopas | A swimming Cheep-Cheep the enemy shuffle put on land (in water every touch hurts): `StompSprite` files IDs `$09` on with the Parakoopas, which lose their "wings" as `id & 3` | With the enemy shuffle on, a swimming Cheep-Cheep is knocked out as the flying one is |
| SMB1 Bloopers that only drift and sink | Not reproduced: staged, shuffled into 1-1, and as guests in SMB3 and SMB2, they sink until level with the player and then squeeze and rise. One far above the player sinks slowly for a long time, as SMB1's own do | Needs where it was seen |
| Saving in a shuffled SMB3 level saved the content's world (a world 1 fortress playing world 7's unlocked world 7) | `SMB3_SaveGame_Main` saves `Global_CurrentWorld`, the content's until the level's exit restores the slot's; the pause menu's save came first | The save records `RandoShownWorld()`, the slot's. (A file already saved this way keeps its world) |

Notes:

- **Walking into quicksand from the ground beside it stops the player at
  its edge in SMB3 itself.** Staged in native 1-1 (tileset 3's group, `$49`
  flush with the floor), Mario's X speed halves to 0 once a foot probe
  touches it. The guest does the same; he has to jump in, and he climbs
  out a hop a press, as in SMB3.
- The detour check for "the title never runs" now checks that the title is
  never shown and its menu never runs: its set-up and loader run, dark, on
  purpose.
- The Bros check spawns all four (`$81`, `$82`, `$86`, `$87`) and holds
  1800 frames; with the old band the Hammer Bro was gone within 84.
- `CheckR64Playtest` keeps its rigs on the heap: MSVC reserves stack for
  every block's local at once, and with a dozen `Rig`s the group overflowed
  the stack on entry (the process exits with nothing flushed).
- Seen while tracing the fireballs, not reported: at a level's very start
  (SMB1's 7-1 from SMB3's map) a fireball thrown on the first frame stays
  put, undrawn, for about 15 frames before flying. It looks like SMB1's
  level-entry freeze holding the guest's step; left alone.
- The two diagnostics that stood in for checks while tracing (native SMB3
  quicksand, SMB2 enemies as a contact sheet) were run once and removed;
  their findings are the notes above.

Verified: RandomizerCheck (default run and `--only guestmatrix`, where the
quicksand case runs for all six guests), `Smb3Probe --check`,
EnhancementsCheck, `wram_gate.py --probe` 154/154 IDENTICAL, and SMB2's
frame check against the cartridge 1421/1421 frames identical.

## 20. SMB2's hands for other games' characters (AP2 2b, 2026-10-08)

The user's AP2 decision: other games' characters must be able to finish
SMB2's levels -- keys, Birdo's eggs, Mouser's bombs, Wart's vegetables -- so
they get SMB2's pluck, carry, throw and dig in SMB2's levels. This reverses
§16.5's "other games' characters do not carry SMB2's enemies": SMB2's hands
lift what SMB2's own player lifts.

How (`SMB2U/GuestPlayerHost.cpp`): SMB2's own code does all of it, on the
proxy. The host used to clear the run button's pick-up bit (`$F7` bit `$40`)
before SMB2's collision ran on the proxy and again before its sprites; now it
does not.

- **The collision** (`CODE_128565`, already run on the proxy for its
  triggers) lands him through `CODE_12877B`: Y on grass pulls it
  (`CODE_1287F5`), Y on sand, a mushroom block or a POW pulls that
  (`CODE_1287CE`), and Up at a locked door with the key in hand opens it.
- **The sprites** lift what he stands on with Y (`CODE_12E169`): an enemy, a
  key, an egg, a bomb, a vegetable -- each into SMB2's pick-up state
  (`PlayerState02`), which, like every state but 0, SMB2 moves him through
  (`GuestPlayerHostPlace`).
- **The throw** is SMB2's `CODE_128468`, run for him while he carries
  something, before the collision as `CODE_128272` runs it. It was the tail
  of `CODE_128423` (the speed caps, which his own physics replace); it is
  now its own member, called from there unchanged.
- **The button** is folded as SMB2's frame folds it
  (`SMB2U_CombineButtonInputs`: X with Y).
- **Grass he pulls is a check:** the pull's report (`Game::ReportPlucks`)
  now runs on the guest's collision too. Before, it ran only in SMB2's own
  player frame, so a guest's pull would never have been reported.

What is SMB2's and stays so: the pick-up pause, the carried object's place
(SMB2's 32-pixel player's head, so it floats above a 16-pixel small Mario),
Phanto chasing the key. His own pose does not change while he carries.

Tests: `RandomizerCheck --only smb2hands` -- for each of the six other
characters: Y on grass pulls it (SMB2's pick-up state, in his hands, the
grass check reported) and Y again throws it; Y on sand digs it out (he is put
at a cell's left edge: `CODE_1287CE` digs only within its first 12 pixels);
standing on a key, Y lifts it. `--only smb2host`'s Shy Guy now asserts the
lift and the throw (it asserted neither). Part of `--only guestmatrix`. A/B:
with the old masks back, every hands case fails.

Not yet seen: a whole SMB2 level, boss included, finished by another game's
character. The pieces are SMB2's own routines, but a level may still ask for
something only SMB2's characters have -- the power jump's height, Peach's
float -- which only a playthrough will show.

## 21. R6.5 polish

What R6.5 listed, and where each stands:

- **Sprite order:** done in R6.2 (`GuestObj::before`, his OAM rank).
- **A second SPC:** parked. Every guest effect so far plays on the host's
  free channels, and no missing effect has been reported.
- **Water:** done (21.1).
- **Host-only physics:** quicksand was done in §19, and ice and conveyors
  are done (21.2).
- **HUD gauges** (SMB2's hearts, SMB3's P-meter): done (21.3).

### 21.1 Water (2026-10-09)

Until now only whole-level water reached a guest (SMB1's underwater
levels, §15). SMB3's levels have water by the cell, and SMB2's characters
had no swim at all.

- **SMB3 as a host reports its water** (`SMB3/GuestPlayerHost.cpp`). A
  cell is water by `CODE_23C4BA`'s own test: a tile below its page's floor,
  other than `$D7`, above `DATA_21AD84`'s threshold for the level's tile
  group (`$0560`) and page. The `$E0/$E1` currents count too. A whole
  water level (`$0584 == $FF`) is `PlayerHostView::water`.
- **SMB1's and The Lost Levels' characters** (`Guest/SmbPlayerGuest.inc`)
  swim wherever the cell at their body is water, not just in a whole water
  level. Coming out of the top rising, with the jump button held, they take
  their own standing jump (`$FC`, `DATA_03B4A4`'s first). SMB1 has no surface
  to leave, so this is the nearest thing to SMB3's player hopping out.
  `gpeInWater_` is the last frame's answer.
- **SMB2's characters** (`SMB2U/GuestPlayer.cpp`, `Swim`) get a swim of the
  host side's making, because SMB2 has none:
  - the jump button (A folded onto B, as SMB2 folds it) strokes upward at 2
    px a frame;
  - the speed eases back toward a 1 px sinking speed;
  - it is held in the port's own `swimSpeed_` because SMB2's gravity would
    eat a stroke;
  - leaving the water rising, with the button held, is his own standing jump
    (`$054E`).

  This also applies in SMB1's underwater levels, which SMB2's characters
  used to walk along the bottom of.
- SMB3's own characters never play SMB3 as guests, and no other host has
  water by the cell, so the SMB3 guest's band has no water tile.

Tests:

- `RandomizerCheck --only guestwater`, also part of `--only guestmatrix`
  for every character from another game in an SMB3 host. On SMB3's
  flattened 1-1 with six rows of the plains' `$DB` water over the floor,
  each character swims (by his own game's rules where it has them), his
  strokes lift him, and stroking up out of the surface lifts his feet clear
  of it by at least a tile. A stroke alone never does.
- SMB1's 2-2 check now covers SMB2's characters too.
- A/B: with the host's water cells off, all four `guestwater` characters
  fail.

### 21.2 Ice and conveyors (2026-10-09)

SMB2's and SMB3's ice and conveyors now work on other games' characters.
SMB1 and The Lost Levels have neither.

A floor's effect is a **surface** (`Guest::Surface`: plain, ice, conveyor
left or right), reported by `PlayerHostView::surfaceAt` alongside its
`Tile`, which stays Solid or Top. New `Tile` kinds would have reached every
host's own tile comparisons. `Guest::SurfaceUnder` reads it under either
foot.

What the hosts report:

- **SMB2** (`SMB2U/GuestPlayerHost.cpp`), from `CODE_128620`'s floor
  tiles: `$26` ice, and the conveyors `$60` (left) and `$61` (right),
  whose pushes are `DATA_119B9A`'s `$F0`/`$10`.
- **SMB3** (`SMB3/GuestPlayerHost.cpp`, `GuestPlayerSurfaceAt`):
  - Ice is `CODE_23DC98`'s, in tile group `$0B` only: `$22-$24` and
    `$4A-$4C`, and the more slippery `$36-$3A`, `$55` and `$56`, as one
    kind.
  - A conveyor is `CODE_23DBF3`'s, unless a P-switch is running:
    `DATA_21AF48`'s tile for the tile group and the one before it, pushed
    by `DATA_21EC47`'s `$10`/`$F0`.
  - `$0560`, the tile group, is set every frame from the header's tileset
    through `DATA_21E945` (the tileset less one).

What each guest does with them:

- **SMB3's characters:** after his frame, the slippery flag
  (`$0589 = 1`, ordinary ice) or the conveyor push (`$0569`), where his own
  collision would have put them. His next frame's physics read them, as
  SMB3's own frames do.
- **SMB2's characters:** after his frame, `$0624 = $0F` (friction one frame
  in 16, and slower acceleration) or `Player_XSpeedOffset`. Again, his next
  frame reads them.
- **SMB1's and The Lost Levels' characters:** neither game has these, so the
  host side models them:
  - a conveyor moves him a pixel a frame before his own move. His collision
    keeps him out of walls, and the pixel counts in his displacement, which
    SMB1 scrolls by;
  - on ice, his X speed (with `$0705`, its fraction) changes at a quarter
    of its own rate, both starting and stopping. A stop at a wall stays a
    stop.

Tests:

- `RandomizerCheck --only guestsurfaces`, also part of `--only
  guestmatrix` for every character from another game in both hosts. On a
  flattened level, a staged floor row (and, in SMB3, the tileset) is used
  to measure two things:
  - stopping on ice: frames to a standstill per px/frame at release must be
    over 1.4x the ground's. Observed ratios: SMB1's characters about 4.7x,
    SMB2's about 20x on SMB3's ice, SMB3's own ordinary ice about 1.6x;
  - conveyors: each carries him 60 px in 60 frames, either way, and plain
    ground carries him nothing.
- A/B: with no surface reported, all twelve cases fail.

### 21.3 Gauges (2026-10-09)

A guest player brings the gauge his own game shows. His engine draws it in
`Draw` with the rest of him, in front of everything (`GuestObj::before =
0`), so every host shows it without host changes. SMB1's and The Lost
Levels' characters have no gauge (their power-up is their size).

- **SMB2's hearts** (`SMB2U/GuestPlayer.cpp`):
  - `SMB2U_DrawHealthCounter` runs on his own machine after his pose, as
    SMB2's level frame runs it. This gives `NumberOfHealthUpgrades + 2`
    16x16 hearts in OAM entries 0 and up, at X 8 and Y `$28` down the left
    edge, `$82` full and `$80` empty, with its hurt flash on his palette.
  - His bank now also holds the second global sprite set (`$16C000`, VRAM
    word `$6800`), where the hearts' tiles are.
  - His machine's palette mirror holds `DATA_11BB1C`'s sprite rows, the
    hearts' palettes 1 and 2, as the enemy engine's banks take them.
- **SMB3's P-meter** (`SMB3/GuestPlayer.cpp`, `DrawPMeter`), from
  `CODE_29E86A`'s rules:
  - six arrows by `$0413`'s six low bits (BG tiles `$29E` lit, `$29F`
    unlit), then the two-tile P (`$28C`/`$28D`, lit `$28E`/`$28F`), which
    flashes every 8 frames on `$0714` once the seventh bit is set;
  - the host has no status bar for it, so it is drawn as sprites along the
    bottom-left (X 16, OAM Y `$CE`);
  - the tiles' ROM bytes (`$35B3C0`/`$35B3E0`, `$35B180`, `$35B1C0`: the
    status bar's 4bpp tiles, as BG1 uses them under SMB3's IRQ split) and
    the status bar's palette (`$3CA100`, `CODE_29C82B`'s row 0) are in
    their own bank, `Guest::kPlayerGaugeBank` (55, the one free bank
    between SMB2's enemy banks and the players'), because SMB3's player
    bank has no free OBJ tiles.
- **SMB2 as the host** hides its own hearts while a guest plays: they are
  its proxy's, not his (`GuestPlayerHostHidesHearts`, after
  `DrawHealthCounter` and `CODE_13FB47`). The rest of that routine, the
  hurt flash and the POW's shake, still runs.
- **SMB3 as the host hides its whole status bar** while a guest plays (the
  user's call, 2026-10-09): its P-meter, lives, coins, score, timer and
  cards are the proxy's. Every in-level status-bar split in `SMB3/IRQ.cpp`
  (the plain one and the parallax and airship ones; not the map's or the
  bonus games') leaves the screen force-blanked from there down, and the
  VBlank puts the display back each frame. The guest's own gauge is drawn
  above it.

Tests: `RandomizerCheck --only guestgauges`, also the end of `--only
guestmatrix`:

- Peach in SMB3's 1-1 shows `$82 $82`, drawn from her bank's tiles, and a
  hit makes them `$82 $80`;
- SMB3 Mario on SMB2's flattened 4-1 shows eight meter tiles with no arrow
  lit while standing; running fills all six, and the P lights (50 of 200
  frames);
- SMB2's own hearts are hidden;
- SMB3's status bar rows have no lit pixel while Peach plays 1-1 (the play
  area is drawn), and are drawn without a guest. This is rendered after a
  frame: a render's split leaves the display blanked until the next VBlank.

A/B: with the hearts, the meter, SMB2's hiding or SMB3's off, each of the
four fails.
Rendered shots show all three.

### 21.4 Play-testing: SMB3's Mario in SMB2 (2026-10-11)

Four reports from the user, all fixed. Each has a check in `RandomizerCheck
--only smb2playtest` (`CheckSmb2HostPlaytest`, also in `--only smb2host`
and the default run).

| Report | Cause | Fix |
| --- | --- | --- |
| In vertical areas he does not scroll down or up properly | Not the scroll itself: `CODE_14E2C9`'s verdict and `CODE_14E754`'s move run the same for him as for SMB2's player (a per-frame trace of 1-1's opening drop is identical). But the move lasts 36 frames, 4 pixels a frame, with the player locked, so he is neither stepped nor placed. Every guest engine draws against the host camera Y kept at its last step, so he stayed where he was on the screen while the level slid by, then jumped 144 pixels | `PlayerEngine::FollowCamera(view)`: the host's camera now, for drawing only (the band moves at the next step). SMB2's after-frame calls it every frame, for SMB3's, SMB1's / The Lost Levels' and SMB2's engines alike |
| Skid puffs in the wrong places | SMB3 draws the dust (`CODE_27DDD1`, through `CODE_27B39A`) at the end of the extended sprites' pass. The guest runs that pass with `$0216` set to the host's screen (§19's fireball fix), but `Draw` converts from his own following camera, so the dust was off by his height on the screen less `$90` | At first `LevelEngine::guestSkipSkidDust` deferred the dust until after the pass; §21.8 replaced that with one rule for the whole pass. His `SetCamera` also writes `$0217`, the camera's high byte, which it never did |
| He can grab Pidgit, but cannot use the carpet | The carpet steers only while its "stood on" bit is set (`$5B` bit `$20`, from `CODE_12E169`). A sprite's own routine runs before its collision, so it reads the bit the last frame's collision left. The host's after-frame cleared that bit on every slot, so the carpet never saw him. And had it, the generic ride ("carried by what the sprite moved") would have fed back: the carpet puts itself at his X less 8 before it moves | The bit stays; the collision clears and remakes it each frame (`CheckForSpriteToSpriteCollision`). On the carpet (`Player_RidingMagicCarpetFlag`) he goes to its X + 8 and its Y less `$1A`, as `MagicCarpet_Status01` places SMB2's player. He stands there as SMB2's player does (`CODE_12829B` skips its walk and duck): Down is kept from him, and his walk is undone after his step, keeping his facing and a jump, which lets go |
| He is drawn over the pause menu, the Bonus Chance, character select and the level preview | SMB2's VBlank presents the guests every frame, and the shown player stays set from the last level frame | `guestLevelFrame_`, set by every level frame (horizontal, vertical, and the vase / subspace room), as `tintLevelFrame_` is; `GuestPresent` hides the guests (`Director::Hide`) after a VBlank with no level frame. The pause menu hides SMB2's own sprites the same way (`HideOam_CODE_14F9F0`) |

Checks, each A/B-proven (with its fix off, each fails: 132 pixels of drift,
the dust 64 pixels above his feet, the carpet never ridden, 265 frames drawn
with no level frame):

- 1-1's opening drop: his drawn top keeps its offset from the proxy's
  on-screen Y through 68 moving frames (0 pixels of drift).
- A skid on flattened 4-1: 24 frames with dust, every sprite within `$28`
  pixels above his feet.
- A magic carpet staged on flattened 4-1 (`GuestSpawnSlot(0, $41)`): ridden
  80 frames without leaving it, steered right 52 pixels and up 27, and a jump
  lets go.
- The pause menu (open), then a death from it (L+R, Select) through the
  preview and back in: no guest sprite on any frame without a level frame,
  and his on every level frame.

`--only guestmatrix`, `guestplayer`, `smb2host`, `smb2hands`, `guestgauges`,
`guestwater`, `guestsurfaces`, `r64`, `lifts`, `smb2uguest` and `players` all
pass. The faithful paths are untouched: the guest-only pass settings and the new
flag's hide only act with a guest present.

Not yet seen: a real Pidgit level played through with the carpet (the check
stages the carpet), and the Bonus Chance and character select screens
themselves. They are covered by the same rule as the pause menu and the
preview.

### 21.5 The Dev Tools edit a guest's power-up (2026-10-11)

The Dev Tools' Player page set the running game's own power-up, which with
a guest player is only his stand-in's: the next step rewrote it from him.
Now, while a guest plays, its Power-up list is his (`UI::GuestPlayerTools`,
`Source/UI/GameTools.h`): his own game's names (SMB1 and The Lost Levels:
Small to Fire; SMB3: Small to Hammer; SMB2: 2 to 4 hearts, his heart
containers, which setting fills), read from and written to his engine
(`PlayerEngine::PowerUp`/`SetPowerUp`, so his own game's code applies it).
The host reports the change to his profile on the next frame, as it reports
a pickup. The game's own controls come back as soon as its own player plays.

- `Cartridge::DebugGuestPlayer(game, character)` finds him: the running
  game's `DebugGuestPlayer()` (its `guestPlayer_`), named by
  `Director::Identify`.
- SMB2's hearts slider and its full-health cheat step aside while a guest
  plays: those hearts are his stand-in's.

Check: `RandomizerCheck --only devtoolsguest` (`CheckDevToolsGuestPowerUp`,
also with `--only smb2host` and the default run). In each host (SMB3 Mario
in SMB1, SMB2 Peach in The Lost Levels, SMB3 Mario in SMB2, SMB1 Luigi in
SMB3) the guest is named, a power-up set through his engine takes, and the
profile report follows. With SMB1's own Mario there is no guest. The ImGui
page itself was not driven headlessly.

### 21.6 Play-testing: attacks and carrying in SMB2 (2026-10-11)

Three more reports, all fixed. Each has a case in `RandomizerCheck --only
smb2playtest`, and each case fails with its fix taken out.

| Report | Cause | Fix |
| --- | --- | --- |
| SMB3 Mario's fireballs, tail and hammers kill what they should not: the waterfall logs, POW blocks, potions, vegetables (and SMB1's fireballs too) | `GuestPlayerAttacks` hit every slot in its normal status, and wrote "dead" (status 02) straight in. The guest enemies' kicked shells (`GuestHostView`'s enemy list) did the same | `Game::GuestCanHitSlot`, SMB2's own rule for a thrown thing: a sprite that takes part in sprite collisions (`$046E` bit 2 clear, `OtherTakesPart`), not carried, thrown or knocked out, and below `$32`. `CODE_12E091` and `CODE_12E28A` spare `$32` and up: the vegetables, shells, POW, logs, potions, keys, mushroom blocks, Birdo's crystal and the items. Wart is left alone too: only a vegetable in his open mouth hurts him (`CODE_12E266`). Used for both the guest player's attacks and the guest enemies' shells |
| Birdo does not react to his attacks: her crystal died to the tail at once, and she took no visible hits until a last one knocked her off screen; no damage animation or sounds | The same direct "dead", with no hit points, flashing or sound. The crystal is `$44`, past the vegetables | The hit is SMB2's own, `CODE_12E04C` (split out of `SpriteCollisionType00_StandardCollision`, unchanged, and called as `SpriteEngine::GuestHit`): a hit point off with the stun sound and `$21` frames of flashing, or knocked out (`$5B` bit 4). On its next frame SMB2's `CODE_12BB1C` plays the kill sound, makes it dead and has a Pidgit drop its carpet; a boss goes on to SMB2's own defeat |
| What he pulls from the ground should use SMB3's carry graphics, held where SMB3's Mario and Luigi hold things | §20 kept SMB2's place, over a 32-pixel player's head, and his own pose | For SMB3's characters, `ProcessCarriedSprite` puts the object at his engine's `CarryPosition` (SMB3's `CODE_279671`: in front of him by facing, at his hands), through `Game::GuestCarrySpot`. While SMB2's lift is still rising, it comes up from the ground in front of him and stops at his hands. The host calls `SetCarrying` every frame he holds something, so SMB3's carrying poses draw, and SMB2's throw gives him SMB3's kick (`KickPose`). SMB1's and The Lost Levels' characters carry nothing in their own games, so theirs stays where SMB2 puts it |

Found while testing it: **SMB3's guest fireball box was misplaced in every
host.** SMB3 tests a fireball against an enemy at the point `(X+8, Y+$0E)`
(`CODE_27B8B9`), and SMB3's host already gives guest enemies the 8x8 around
it. The guest-player engine reported the 8x8 at `(X, Y)`, the top-left tile
of the two it draws, 10 pixels high. His fireballs missed whatever sat low,
including Birdo standing on the floor. It now reports the same box as the
host (hammers too).

Checks (each A/B-proven with the old attack code back: the POW, log,
mushroom block, key and crystal hit, no kill sound, no flash on Birdo):

- SMB3's fire Mario and SMB1's: their fireballs pass through a POW, a falling
  log, a potion, a vegetable, a mushroom block, a key and Birdo's crystal; a
  Shy Guy is knocked out and dies with SMB2's kill sound (read from `$1DE4`,
  what SMB2 last sent to port 0, since the request byte is cleared in the
  same frame); Birdo goes from 2 hit points to 0 with the stun sound and 66
  frames of flashing, and the first hit does not kill her.
- SMB3 Mario, small and big, pulls a turnip: it rises in front of him without
  going over his head, sits at SMB3's carry spot on every frame, switches
  sides when he turns, shows his own carrying pose throughout, and his throw
  shows his kick. SMB1 Mario keeps SMB2's place on every frame.

### 21.7 The star music that never stopped (2026-10-11)

Reported: in SMB2, as SMB3's Mario, a Starman near its end, a hit (Fire to
Big), and the star music kept playing. The hit was right: his star had
already ended, on his own game's clock. The music was the bug.

A host keeps its own star timer topped up while his star lasts, and its
enemies treat the stand-in as starred. When his star ends, SMB2's and SMB3's
hosts simply zeroed that timer. But each game brings its level music back at
one point of its own countdown: SMB2 as its timer steps down from 8
(`CODE_14DF9F`), SMB3 when its timer reads `$20` (`CODE_20E2A0`). A host star
longer than his skipped that point, and the star music played on for good.
SMB2 gives longer stars with Archipelago's Starman setting
(`options_.starTime`).

SMB1's and The Lost Levels' host already did this right: it sets SMB1's timer
to 4, where SMB1 ends the star music itself. SMB2's and SMB3's hosts now do
what their own countdown would have done when his star ends before the host's
music point:

- SMB2: `$0546` into `$0547` and the music port, unless its
  music-restore timer is running.
- SMB3: `$1062` to the music port, unless a P-switch is on.

They then end their own star.

Checks in `--only smb2playtest`, both A/B-proven (without the fix the music
never comes back):

- SMB3 Mario takes SMB2's Starman with SMB2's timer lengthened. When his star
  ends, SMB2 sends the level's music (`$1DE6`, port 2's last value) and its
  star is over.
- SMB1 Mario in SMB3 is given his star with SMB3's star music on and SMB3's
  timer held above `$20`. When his ends, `$1206` (port 2's last music) is the
  level's `$1062`.

### 21.8 The fireball's burst two tiles too high (2026-10-12)

Reported: when SMB3 Mario's fireballs hit an enemy or Birdo, the burst
appears about two tiles above it.

Same cause as the skid dust (§21.4), in more places. SMB3's extended sprites'
pass draws some things against `$0216` (the fireball's burst, `CODE_27B95E`;
the skid dust, `CODE_27DE58`; the splash, coins and brick pieces) and others
against `$0543` (a fireball in flight, `CODE_27B52E`). The guest ran the pass
with only `$0216` swapped to the host's screen (§19, for the fireball's
cull), while `Draw` converted every entry from his own following camera. So
whatever drew against `$0216` was off by `$20` plus the distance between his
camera and the host's. The dust deferral fixed one routine of this kind; the
burst was another.

The fix is one rule for the whole pass:

- It runs with the host's own camera in both `$0216`/`$0217` and
  `$0543`/`$0542`, so everything it draws is in host-screen terms, whichever
  variable a routine uses.
- `Draw` takes the entries the pass wrote (`passEntry_`: their Y changed
  during the pass) with the host camera's offset, as it was at his step. His
  own frame's entries keep his camera's.
- The one cull that needed the lower screen, a fireball's flight
  (`CODE_27B52E`), takes it from `LevelEngine::guestCullCameraY`, a guest-only
  value (below 0, as in every cartridge run, it reads `$0216`).
- `guestSkipSkidDust` and the dust deferral are gone: the dust is drawn in the
  pass like the rest.

Check: `--only smb2playtest`'s SMB3 fireball against a Shy Guy now also
requires the burst (`DATA_21C71D`'s tiles) to be drawn within 16 pixels of
where the Shy Guy was hit; 7 burst frames, all there. A/B with the old pass
(only `$0216` swapped, no pass entries): the burst fails with 28 sprites off,
and the skid-dust check fails too (42 off), so one change covers both. Every
guest suite passes (`guestmatrix`, `guestplayer`, `r64` with its fireball
checks, the SMB2 and SMB3 hosts).

### 21.9 A vine grabbed mid-somersault (2026-10-12)

Reported: SMB3 Mario grabbing an SMB2 vine during a Starman's somersault
shifts from side to side as he climbs, even after the star runs out, and
falls off the vine still spinning until he lands.

In SMB3 the somersault never meets a vine. Its special tiles are skipped while
the somersault lasts (`CODE_23DAF9`), and the flag (`$054F`) is cleared only on
landing, in water or in quicksand (`CODE_279091`, run for him by his step,
§19). SMB2's own collision grabs the vine and carries him (`Place`, the
climbing pose, every frame), so nothing cleared the flag. SMB3's drawing kept
using the somersault's frames instead of the climbing animation, and after
the vine he fell spinning.

Fix: SMB3's `Place`, which every host calls when it carries him through a
state of its own (a vine, a pipe, a door, the flagpole), ends the somersault,
as landing does. It already ended his own death states there.

Check (`--only smb2playtest`): big SMB3 Mario with a star makes a running jump
into a staged vine. The somersault is on before the grab; while climbing (78
frames) it is off and he is in his climbing pose; stepping off to the right,
he falls without it. A/B: without the fix he spins on all 78 climbing frames
and for 133 frames of the fall, as reported. (SMB3's climbing animation itself
moves the sprite's left edge 8 pixels every 8 frames, with or without a star,
so that is not a usable measure of the shift.)

### 21.10 Fireballs across SMB2's vertical camera, and the power-up pause (2026-10-12)

Two reports, both fixed, each with a check in `--only smb2playtest` that is
A/B-proven.

**A fireball thrown just before SMB2's camera moved vertically jumped up when
the move ended.** A guest engine keeps a band of the host's level in its own
coordinates, re-based to follow the host's camera at each step. SMB2's camera
moves 144 pixels with its player locked, so the next step re-based the band
by the whole move. The player's own Y was carried across (§16), but his
fireballs, kept in the same band coordinates, were not: their place in the
level jumped by the move. In an SMB3 level that scrolls vertically, the same
gap made them drift with the camera.

- SMB3's engine now has `ShiftBand`, called whenever the band moves (`Step`
  and `Place`). It carries his fireballs and hammers and his skid dust.
- SMB1's and The Lost Levels' engine (`GuestPlayerEngineBand`) carries its two
  fireball slots.

Check: fire Mario (SMB3's, and SMB1's) falls down 1-1's opening shaft
throwing fireballs. Across 70 fireball-frames of camera movement, no fireball
moves more than 4 pixels between frames. A/B: a 148-pixel jump (SMB3) and a
147-pixel jump (SMB1).

**SMB3 Mario's power-up and power-down animations did not pause SMB2.** His
engine reports when his own game stops the world (`PlayerState::freezesWorld`:
growing, shrinking, the flower's flash), and the SMB1 and SMB3 hosts already
honour it. SMB2's host did not.

- `Game::guestFreezesWorld_`, set from his step, sends SMB2's normal-status
  sprites down the path its camera's row move uses: drawn, not run, no
  collisions (`NorSprStatus01_Normal`, `CODE_12A8B6`).
- The guest enemies' view gets `HostView::frozen` from it.

Check: a Shy Guy walks beside small SMB3 Mario on flattened 4-1. It holds
still for all 46 frames while he grows from a mushroom, and again while he
shrinks from a hit, and walks on after each. A/B: it moves on 23 of the 46
frames.

### 21.11 SMB2's vertical areas wrap around across (2026-10-12)

Reported: SMB3 Mario does not wrap horizontally in SMB2's vertical areas that
allow it.

SMB2's player X is one byte in a vertical area (`CODE_1287BC` and the
movement only carry into `Player_XPosHi` on a horizontal level). Walking off
one side brings him in at the other, and the area's 16 columns wrap with it.
A guest's X is his own game's 16-bit position, so he walked out of the
256-pixel area. He was drawn off the screen, stood on nothing there, and fell
out of the area.

Fix:

- After his step in a vertical area, SMB2's host wraps his X into 0-255
  (`PushX(x & $FF)`, keeping his speed).
- SMB2's terrain lookup (`GuestLevelTile`) wraps X in a vertical area,
  negatives included. Guest enemies there use it too.
- While his sprites cross an edge, the Director draws them at the other edge
  as well (`ShowPlayer(player, wrapsX)`), as SMB2's own one-byte sprite X does.
  Every host's `ShowPlayer` call sets it, so it never outlives SMB2.

**A wrong turn worth knowing:** the first version also let SMB3's band fill
"screen −1" from the host's wrapped terrain. A horizontal SMB3 level has only
15 screens, and `DATA_218200`'s sixteenth entry (the slot `screen & $0F`
gives −1) is `$4000`, screen 0's tile-flag table. Filling it overwrote screen
0's flags, and he fell through 1-1's first floor. It is not needed: the host
re-wraps him each step, and his probes past the right edge read screen 1,
which holds the host's wrapped terrain. The band comment says so now.

Check (`--only smb2playtest`): from where SMB2's own Mario lands in 1-1's
opening vertical area, both walk left for 400 frames. SMB2's Mario wraps
twice and goes down the area's drops (Y 448 to 898). SMB3 Mario wraps twice
down the same floors (448 to 896), his X never leaves 0-255 or the proxy's,
and he is drawn where he is on every frame. A/B: without the wrap his X is out
of range on 294 frames, he is drawn off the screen on 236, and he falls out of
the area.

### 21.12 A Tanooki statue holds nothing (2026-10-12)

Reported: as a Tanooki statue in SMB2, SMB3 Mario or Luigi caught something
liftable that came near, such as Mouser's bomb, and was drawn as Tanooki
Mario holding it. A statue should never hold anything.

The way in: SMB2 carries off a type-1 sprite (vegetables, shells, Mouser's
bomb) that touches a player from below, with no button at all
(`SpriteCollisionType01_HurtSpriteOnContact`). "From below" is any touch on a
player who is not falling (`CODE_12E3F5`: Y speed 0 or rising). So a bomb
landing on a standing statue's head was caught.

Fix:

- `PlayerState::canHold`: his own game lets him hold something now. SMB3's
  is false as a Tanooki statue, in the Kuribo's shoe, or as a frog.
- While it is false, SMB2's host keeps its hands closed for him
  (`Game::guestHandsTied_`):
  - the type-1 carry is skipped, and he is simply touched;
  - the run button's press and hold are masked for the frame, so the Y-press
    lifts and pulls (`CODE_12E169`, `CODE_1287CE`) do nothing either.

Check (`--only smb2playtest`), A/B-proven for the bomb:

- Mouser's bomb (lit as Mouser lights it) drops straight onto Tanooki
  Mario's head. As a statue he does not carry it off; standing (the control)
  he does. Without the fix the statue carries it off, as reported.
- Y pressed again while the statue lasts pulls no grass, and Raccoon Mario's
  same buttons pull it (the control). This half also passes without the fix:
  SMB3 reports a statue as ducking, the stand-in ducks, and SMB2 never lifts
  or pulls while ducking. It stays as a guard.

### 21.13 Play-testing guest enemies in every host (2026-10-19)

Reports from the user, all fixed but the carousel one (still open, seen once
on an SMB3 airship). Each has a check; each check fails with its fix taken
out.

| Report | Cause | Fix | Check (`--only`) |
| --- | --- | --- | --- |
| SMB2's enemies in SMB3 pass through big Mario's lower half | SMB2's engine stood its player by box bottoms; SMB3's box ends 2 px above his feet, so SMB2's player was 3 px high and a side touch read as a landing (`CODE_12E37E`'s `$0427`): no hurt, no ride | `PlayerView::feet`, set by SMB3's host; SMB2's engine stands its player on it | `guesttouch` |
| A refused (locked) SMB3 level counts as cleared | The refusal returned with map process 6, `CODE_2090EC`'s "cleared" (process 7 flips the panel, 8 sets the bit) | Process 1 (`CODE_238631`): straight back to the map's control | `apaccess` |
| SMB2's Pokeys float in SMB3 levels | SMB2 gives a Pokey no gravity: its lists stand it on sand | `KeepPokeysOnFloor`: its body falls to the host's floor at 4 px a frame, climbs slopes, a pit takes it | `slopes` |
| Kicked shells pass through other games' guests (SMB2's and SMB3's levels) | Each engine collided only its own game's sprites, and SMB3's host never reported its own shells (`$07B3` is sprite `$1B`'s box, a block knocked sideways) | The Director gives each engine the other engines' shells (last frame's) as attacks; SMB3's host reports its held and kicked sprites (status 4/5) | `guestshells` |
| POW blocks leave guests alone in SMB2 | Nothing told the guests | `Attack::Kind::Quake` while `Level_ShakeLayer1Timer` runs: each engine knocks over its grounded guests | `guestshells` |
| SMB1/Lost Levels Mario dies to SMB3 Para-Beetles | SMB3 put its stand-in on the beetle (`$0797,x`), but the host never heard: its Mario fell into it | SMB3's engine reports a ride (`rideTop`, `rideDX`) when its player was set on a sprite | `parabuzzy` |
| SMB3 Mario cannot grab SMB1's or SMB2's enemies | No way for a host's player to hold a guest | `PlayerView::wantsCarry`/`carryX`/`carryY`, `Events::carrying`/`letGo`, `Engine::Holding`. SMB3's side grab (the user's choice): Y held, walk into a still SMB1 shell (kicked with SMB1's `KickShell`) or an SMB2 enemy (SMB2's carried flags; thrown with `CODE_1284BE`'s speeds for an enemy, `$01` = 2); one at a time, held things knock over what they touch | `guestgrab` |
| SMB3 Bloopers cannot swim up in SMB1/Lost Levels water | `CODE_28E654` moves one up only with `$06B7` (in water), from a water tile; the guest's level was air. A water fill first failed: `DATA_218200` has 15 screens, its 16th entry is `DATA_21821E`'s first (screen 0's flag rows), and the fill's screen −1 wrote water there, sending all of screen 0 through the remap | An underwater host's empty cells are an SMB3 water tile, except in screen 15 | `guestswim` |

Not changed, noted: in a host level longer than 15 screens, the ground
written for screen 15 lands in screen 0's flag rows too.

### 21.14 A guest who starts an SMB3 level where he last was (2026-10-20)

Reported: an SMB2 file playing as The Lost Levels' Mario, with a slot holding
an SMB3 level. In the detour he was not seen, and the level's Hammer Bros
threw at someone off the screen.

Cause: SMB3's host put him where SMB3's player is only in a state SMB3 moves
its player itself. A level's first frame is not one: `CODE_23C0CD` puts SMB3's
player at the start, then he was stepped from wherever his engine last was,
and SMB3's player was moved to match him. Usually that is nearby. After SMB2's
1-1 it is SMB2's coordinates (Y about 800): he fell from far below the screen,
and took SMB3's player with him. Every SMB3 host had the gap: even a fresh
engine started 1-1 at its own default X ($59), not SMB3's start ($71).

Fix: on the frame `$B9` is still 0 (`CODE_23C0CD`'s first-frame arm), he is
placed at SMB3's start before his step (`guestPlayerAtStart_`). Check:
`--only detourguest`, The Lost Levels' and SMB1's Mario from SMB2's slot 1-1
and, after SMB2's 1-1 is played, slot 1-2. The second pair fails without the
fix.

The fix moved `guestplayer`'s SMB3 coin. It is placed $30 ahead of him, and
from his true start ($18) that is a 1-1 screen-0 cell its flag rows send
through the tileset's remap (`$03` reads as `$98`). A `$40` written there is
no coin to SMB3 either, and he walked into it as a wall. The check now takes
the first cell ahead that reads as written.

### 21.15 Fireballs, blasts and the pause, across the guests (2026-10-20)

Reports from playing The Lost Levels' Mario (SMB1's Mario is the same
engine) and from SMB1's levels with every game's enemies:

| Report | Cause | Fix | Check (`--only guestfire`) |
| --- | --- | --- | --- |
| In SMB3's levels one press throws two fireballs | SMB3's player, standing in for him, holds his fire as power-up 2, and `CODE_27B299` threw SMB3's own (`CODE_27B3A3`) on the same press as his | No SMB3 throw while a guest plays (the proxy hook is set: `Game::RunLevelEngine` makes a fresh engine per call, so `proxyStepped_` is no use there) | `CheckGuestFireAndPause` |
| He stays up while SMB3 is paused | The level loop hides SMB3's sprites while `$037A` is set, but the VBlank still presented the guests | SMB3's `GuestPresent` hides them then, as SMB1's host does for its pause menu | `CheckGuestFireAndPause` |
| His fireballs leave SMB3's enemies standing (in SMB3's levels) | They went through the tail's knock-over (`CODE_27A615`), which did nothing to 1-1's Goomba. `guestplayer`'s check passed only because SMB3's own second fireball hit it | SMB3's own fireball contact, `CODE_27B890`, with his fireball staged in fireball slot 0 (free now that the proxy throws none): `DATA_21AE78` decides, as for SMB3's fireballs | `guestplayer` |
| SMB3's Koopas, guests elsewhere, only turn over, whatever hits them, and get up again | Every host attack went through the same tail's knock-over, which turns a Koopa over (`CODE_27A69E`) | Each kind as SMB3's own: a fireball or a hammer through `CODE_27B890`; a kicked shell, a thrown thing, a blast and a POW as SMB3's kicked shell kills (`CODE_27945B`: `$80` of `DATA_21AE78` spares it; else the stomp sound, a push the shell's way (none for a POW, which has no side: in SMB2 it knocks things out where they stand), `CODE_279527` -- which is at `$279526` -- and 100 points); only the tail keeps the knock-over | `CheckSmb3GuestsTakeFireballs` |
| SMB2's enemies die silently to SMB1's fireballs | SMB2's engine set a hit enemy dead itself | `Game::GuestHitSlot` (`CODE_12E04C`), as SMB2's host already did: a boss loses a hit point, anything else is knocked out and SMB2's next frame gives the kill sound | `CheckSmb2GuestHitsInSmb1` |
| SMB2's Bob-ombs' blasts hurt nothing outside SMB2 | Its hazards were only thrown and held enemies; `CODE_12E020` counts a blast (status 04) as thrown | SMB2's engine's `Hazards` and SMB2's host's attacks include a blast's box, so the Director passes it to the other games' guests and the host's own enemies | `CheckSmb2GuestHitsInSmb1` |

`guestshells`' POW scene now waits 400 frames, not 150: a killed SMB3 sprite hops and falls out of the band for some 260 before it is gone.

Each check failed before its fix (the Goomba under SMB1's fireballs died
either way: only the Koopas tell). For the checks the Director now counts
kills per game (`Director::DebugKilled(game)`), and SMB1's and The Lost
Levels' hosts keep the guests' sounds (`Game::DebugGuestSounds`).
Staging traps found on the way: a guest knocked off past X 0 wraps to
`$FFxx` and counts as gone off screen; one that walks off the left within
`$30` counts as killed; a guest spawned at the screen's edge waits in the
Director until its spot is nearer; and in SMAS's SMB1 the enemy tables are
`$0010+k` (there), `$001C+k` (ID), `$0029+k` (status), not the NES's.

### 21.16 What SMB2 spawns itself: the lifted Ostro, a Pokey's graphics (2026-10-22)

| Report | Cause | Fix | Check (`--only guestgrab`) |
| --- | --- | --- | --- |
| SMB3's Mario grabs the Shy Guy off an SMB2 Ostro: the Ostro stops, its graphics go wrong, and it vanishes once the Shy Guy is gone | In SMB2 an Ostro and its rider are one sprite: lifted, its slot becomes the Shy Guy and a new riderless Ostro starts in a free slot from its place at its speed (`Ostro_Status01`). The grab had moved the slot to his hands and stopped it first, so the new one stood there, still. It was never tracked: no bank of its own, and once the Shy Guy (the last tracked slot) went, the engine was empty and stopped | The grab of a ridden Ostro only marks it carried, so SMB2 converts it in place; `AdoptSpawned` tracks every sprite SMB2 spawns itself (any of the nine slots: the bank of the guest beside it, no list entry), the new Ostro taking the old one's list entry; and $20 frames after the lift no SMB2 guest hurts him (`liftGrace_`: in SMB2 the rider is lifted from on top, the Ostro running out from under him; from the side it is against him, and he died) | `CheckSmb2OstroRiderGrab` |
| SMB2 Pokeys in SMB3's levels draw parts from another world's graphics (Pidgit's) when falling or losing segments | An OAM entry took the bank of the nearest guest within `$60`; a tall Pokey's lower segments, and its lost ones, took a nearer guest's bank or the engine's first | Each entry takes the bank of the slot that drew it (`Game::GuestOamOwners`), nearness only for the rest | `CheckSmb2PokeyBanks` |

Both checks fail without the fixes (the Pokey drew two of its entries from a
world-1 Shy Guy's bank). A staging note: an SMB2 Pidgit spawned as a guest
stopped every SMB2 guest from appearing; Pidgits are not in the enemy shuffle
(they carry a ridable carpet), so it was left alone.
