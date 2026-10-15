#pragma once

// Guest players (docs/R6_GUEST_PLAYERS_PLAN.md, R6): a character playing
// another game's level as himself. The level stays its own game's (the
// host); the host's player becomes a proxy -- its own physics, tile
// collision and drawing off, its position and state written each frame from
// the guest player, the character's own game running only its player code on
// a second machine against a band of terrain copied from the host. The
// host's camera, enemies and triggers see the proxy as their own player.
//
// R6.0: the machinery for one pairing (SMB3 Mario in SMB1 levels): walking,
// running, jumping, landing and falling, the host's camera following, the
// guest drawn, his power-up in and out. Contact, pickups and transitions
// are R6.1 and R6.2.
//
// Coordinates are the host's world pixels (Guest.h): X right, Y down. A
// player's position is the left of his 16-pixel-wide body and the top of a
// 32-pixel box, feet at y + 32, whatever his size -- the convention SMB1
// and SMB3 share.
//
// None of this exists in the cartridge. A host only reaches it with its
// Options naming a guest player, which only the app (and the checks) set.

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "Core/PPU.h"
#include "Games/Guest/Guest.h"

namespace Games::Guest {

struct PlayerHostView {
    GameId host = kSmb1;
    int cameraX = 0, cameraY = 0; // the screen's top-left, world pixels
    // The host's terrain at a world pixel (Guest.h's Tile).
    std::function<Tile(int x, int y)> tileAt;
    // This frame's controller 1, as $4219 and $4218 read it: B Y Sel St U D
    // L R, and A X L R.
    uint8_t padHi = 0, padLo = 0;
    bool water = false; // the whole level is underwater
    // The floor's surface at a world pixel (Guest.h's Surface); unset is
    // plain everywhere.
    std::function<Surface(int x, int y)> surfaceAt;
    // The OAM entry the host draws its own player from: he is drawn at its
    // rank (GuestObj::before), in front of what the host's player would be
    // in front of. 0xFF: behind every OAM entry.
    uint8_t oamOrder = 0xFF;
};

// The surface under a player at (x, y) (the convention above: feet at
// y + 32), under either foot; ice over a conveyor.
inline Surface SurfaceUnder(const PlayerHostView& view, int x, int y) {
    if (!view.surfaceAt) return Surface::Plain;
    const Surface left = view.surfaceAt(x + 3, y + 32), right = view.surfaceAt(x + 12, y + 32);
    if (left == Surface::Ice || right == Surface::Ice) return Surface::Ice;
    return left != Surface::Plain ? left : right;
}

// A 16x16 cell of the host's level, its top-left in world pixels.
struct Cell {
    int x = 0, y = 0;
};

struct PlayerState {
    int x = 0, y = 0;         // world pixels (see above)
    int dx = 0;               // whole pixels moved right this frame
    int xSpeed = 0, ySpeed = 0; // 1/16 pixel a frame, + right and down
    bool onGround = true;
    // His own game stops the world for him (a power-up's grow or shrink, the
    // flower's flash): the host holds its enemies still too.
    bool freezesWorld = false;
    // He would pick up a shell he touches now: his own game's grab button is
    // held and nothing stops him carrying (R6.x carry). For SMB2's
    // characters: he holds what he lifted.
    bool wantsCarry = false;
    // His own game lets him hold something now -- SMB3's: not a Tanooki
    // statue, not in the Kuribo's shoe, not a frog. A host's hands for him
    // (SMB2U's lift, pull and carry) stay closed while it is false.
    bool canHold = true;
    // His game's contact rules (R6.3): SMB2's characters stand on an enemy
    // from above instead of stomping it (`ridesEnemies`), lift the one they
    // stand on with their grab button (`wantsLift`, pressed this frame), and
    // throw what they hold (`threw`, this frame, at `throwXSpeed` and
    // `throwYSpeed`, 1/16 pixel a frame).
    bool ridesEnemies = false;
    bool wantsLift = false;
    bool threw = false;
    int throwXSpeed = 0, throwYSpeed = 0;
    bool facingRight = true;
    bool big = false;
    bool ducking = false;
    bool star = false;
    bool invulnerable = false;
    uint8_t powerUp = 0;      // his own game's number
    // His sound-effect requests this frame, for ports $2140, $2141 and
    // $2143 (Events::sound's rule: SMAS numbers them alike in every game).
    uint8_t sound[3] = {0, 0, 0};
    uint8_t frame = 0;        // his game's frame counter (a harness aligns a native run's with it)
    // What his own collision did to the host's level this frame (R6.1):
    // blocks he bumped from below and coins he touched. The host bumps and
    // collects them its own way.
    std::vector<Cell> bumped, coins;
    // His attacks this frame, world boxes (Guest.h's Attack; `id` is his
    // engine's, for AttackUsed): fireballs, hammers, the tail's swipe.
    std::vector<Attack> attacks;
};

// A guest player's power-up for his profile: his game (0-3), his number in
// it (0 Mario, 1 Luigi, 2 Toad, 3 Peach) and the power-up in its numbering.
struct PlayerReport {
    uint8_t game = 0, character = 0, powerUp = 0;
};

// An item the host gives him (R6.1: its own collect routine for the proxy
// hands it over), by what it is in the host -- his engine applies the
// pickup table (docs/R6_GUEST_PLAYERS_PLAN.md §8) in his own terms.
enum class Item : uint8_t { Mushroom, FireFlower, Star };

// One character's game running his player.
class PlayerEngine {
public:
    virtual ~PlayerEngine() = default;
    // A new session: his power-up (his own game's number, from his profile)
    // and the frame counter's phase, which his physics may read.
    virtual void Begin(uint8_t powerUp, uint8_t frameCounter) = 0;
    // Put him at (x, y), standing, facing that way: a level's start, or a
    // host-owned state (a pipe, the flagpole, the death) moving the proxy.
    // How a host-owned state shows him: in a pose of his own (standing,
    // walking, climbing a pole or vine, dying), and `behind` the level's
    // foreground (going into a pipe).
    enum class Pose : uint8_t { Stand, Walk, Climb, Dying };
    struct PlaceStyle {
        Pose pose = Pose::Stand;
        bool behind = false;
    };
    virtual void Place(int x, int y, bool facingRight, const PlayerHostView& view, PlaceStyle style = {}) = 0;
    // One frame of his own code: controls, physics, the host's terrain.
    virtual void Step(const PlayerHostView& view) = 0;
    // The host moved the proxy sideways (its screen edge): follow, and lose
    // the X speed if the host stopped it.
    virtual void PushX(int x, bool stop) = 0;
    // The host's camera moved after his last Step or Place (SMB2's vertical
    // camera, which moves with its player locked, 4 pixels a frame): he is
    // drawn against the camera it is now, where he is in the world.
    virtual void FollowCamera(const PlayerHostView& view) = 0;
    virtual void SetPowerUp(uint8_t powerUp) = 0;
    // R6.1, contact. The host decides that a touch hurts, stomps or collects;
    // he answers by his own game's rules. Hurt: his own damage (a power level
    // lost, or death), true if it killed him. Bounce: his own stomp bounce.
    // Give: his own collect routine for the item. Each leaves its sound in
    // the next State().
    virtual bool Hurt() = 0;
    virtual void Bounce() = 0;
    virtual void Give(Item item) = 0;
    // One of his attacks hit something: a fireball bursts, as his own do.
    virtual void AttackUsed(int id) = 0;
    // R6.2's host motions. Spring: a springboard launched him -- his own
    // bounce, `tall` when the host's player timed the jump for its tall one.
    // Ride: standing at (x, y) on something of the host's his band cannot
    // hold (a moving platform). HitCeiling: his head stopped by a block that
    // appeared there (an invisible block bumped).
    virtual void Spring(bool tall) = 0;
    // Carrying a host object: his carrying poses while `carrying`; where the
    // object goes this frame (the top-left of a 16x16 box, world pixels);
    // and the kick that lets it go.
    virtual void SetCarrying(bool carrying) = 0;
    virtual Cell CarryPosition() const = 0;
    virtual void KickPose() = 0;
    virtual void Ride(int x, int y) = 0;
    virtual void HitCeiling() = 0;
    virtual PlayerState State() const = 0;
    // This frame's sprites, host screen coordinates.
    virtual void Draw(std::vector<Soup::PPU::GuestObj>& out) = 0;
    virtual uint8_t PowerUp() const = 0;
    // For a harness: a byte of his game's machine; whether each terrain kind
    // his band is built from reads back as that kind in his own game.
    virtual uint8_t DebugPeek(uint32_t address) const = 0;
    virtual bool DebugSelfCheck() { return true; }
};

// The GuGFX bank a guest player's graphics go in: one per character's game.
constexpr uint8_t PlayerBankFor(uint8_t game) { return static_cast<uint8_t>(56 + game); }
// The GuGFX bank a guest player's gauge goes in when his own bank has no
// room for it (R6.5: SMB3's P-meter): 55, between SMB2U's enemy banks
// (48-54) and the players'.
constexpr uint8_t kPlayerGaugeBank = 55;

// SMB3's (SMB3/GuestPlayer.cpp): `character` 0 Mario, 1 Luigi.
std::unique_ptr<PlayerEngine> MakeSmb3PlayerEngine(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character);
// SMB1's or The Lost Levels' (Guest/SmbPlayerEngine.cpp, R6.3): `game` kSmb1
// or kSmbll, `character` 0 Mario, 1 Luigi.
std::unique_ptr<PlayerEngine> MakeSmbPlayerEngine(uint8_t game, uint8_t character, Soup::Bus& hostBus, Soup::PPU& ppu);
// SMB2U's (SMB2U/GuestPlayer.cpp): `character` 0 Mario, 1 Luigi, 2 Toad,
// 3 Peach (Randomizer::CharacterIndex).
std::unique_ptr<PlayerEngine> MakeSmb2uPlayerEngine(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character);

} // namespace Games::Guest
