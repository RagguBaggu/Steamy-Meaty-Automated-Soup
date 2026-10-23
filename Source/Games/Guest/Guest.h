#pragma once

// Guest enemies (docs/RANDOMIZER_PLAN.md §5.3, R5): an enemy from another
// game, loose in this one's level, running its own game's translated code.
//
// Each guest game has an Engine: a second copy of that game (its own
// Soup::Bus and WRAM, the cartridge's ROM copied in) whose sprite slots are
// stepped once a frame against a scene the host describes -- the camera,
// the player, the terrain around the camera, and the player's attacks. The
// guest's own code moves the enemy, lands it on the host's terrain, and
// decides what touching the player means (a stomp, a hurt, a kicked shell);
// the host is told what happened (Events) and does it in its own terms. The
// guest's sprites are drawn from the guest's own graphics, a GuGFX guest
// bank, as Soup::PPU guest objects outside the host's OAM.
//
// The host's coordinate frame is the common one: world pixels, X right, Y
// down, (0, 0) the level's top-left. A guest maps it onto its own (SMB1's
// one-screen-tall levels see a band the height of the screen, following
// the camera).
//
// None of this exists in the cartridge. A host only reaches it through the
// randomizer's enemy shuffle with "enemies from all games" (Options set by
// the app), so the faithful path never constructs an Engine.

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "Core/PPU.h"

namespace Soup {
class Bus;
}

namespace Games::Guest {

// The games, in Randomizer order.
enum GameId : uint8_t { kSmb1 = 0, kSmbll = 1, kSmb2u = 2, kSmb3 = 3, kGameCount = 4 };

// What a guest's enemy finds at a point of the host's level.
enum class Tile : uint8_t {
    Empty,
    Solid, // a wall and a floor
    Top,   // a floor only (a semisolid platform)
    Water,
    Hurt,  // spikes, lava: not a floor
    // A guest player's band only (Player.h): the host's enemies never see
    // these, and a guest enemy engine takes any kind it does not know as
    // nothing.
    Coin,  // collected by touching it (reported, the host collects)
    Block, // solid, and bumped from below (reported, the host bumps)
    Climb, // a vine or ladder: climbed with Up
    Hidden, // an invisible block: passed through, bumped from below (reported)
    Quicksand, // sunk into slowly, jumped out of (SMB2U's $92/$93)
};

// What a floor does to a guest player standing on it (R6.5), beside its Tile
// (which stays Solid or Top): SMB2U's and SMB3's ice, and their conveyors,
// which carry him a pixel a frame.
enum class Surface : uint8_t { Plain, Ice, ConveyorLeft, ConveyorRight };

struct PlayerView {
    // The player's hitbox, world pixels.
    int x = 0, y = 0, width = 16, height = 16;
    // Where his feet stand (world Y: the top of the ground under him), when
    // the hitbox does not end there -- SMB3's ends 2 pixels above them. A
    // guest engine standing its own player on the host's ground uses it.
    std::optional<int> feet;
    bool big = false;
    bool ducking = false;
    bool facingRight = true;
    int ySpeed = 0;         // its sign is what matters: + is falling
    bool onGround = false;
    bool star = false;      // touching an enemy kills it
    bool invulnerable = false; // blinking after a hit, or anything else that ignores enemies
    bool present = true;    // false: dying, in a pipe, a cutscene -- guests leave the player alone
    // SMB3's grab: his grab button is held and his hands are free (or hold a
    // guest). A guest he touches that his game would let him carry -- a
    // still shell, an SMB2 enemy -- he picks up instead of kicking it or
    // being hurt; it is held at carryX/carryY (its 16x16's top-left, world)
    // and kicked or thrown when he lets go. Only SMB3's host sets it.
    bool wantsCarry = false;
    int carryX = 0, carryY = 0;
};

// Something of the host player's that hurts enemies.
struct Attack {
    // Quake: a POW's (SMB2's Level_ShakeLayer1Timer) -- not a box: every
    // guest standing on the host's ground is knocked over.
    enum class Kind : uint8_t { Fireball, Hammer, Tail, Shell, Quake };
    Kind kind = Kind::Fireball;
    int x = 0, y = 0, width = 8, height = 8; // world pixels
    int id = 0;                              // the host's own handle, handed back in Events::attacksUsed
};

// One of the host's own enemies, which a guest's kicked shell can knock over.
struct HostEnemy {
    int x = 0, y = 0, width = 16, height = 16; // world pixels
    int id = 0;                                // the host's handle (its slot)
};

struct HostView {
    GameId host = kSmb1;
    int cameraX = 0, cameraY = 0; // the screen's top-left, world pixels
    int screenHeight = 224;       // the playfield's height on screen
    PlayerView player;
    bool frozen = false;          // the host's enemies are frozen this frame (a size change, a pause)
    bool water = false;           // the whole level is underwater
    std::vector<Attack> attacks;
    std::vector<HostEnemy> enemies;
    // The host's terrain at a world pixel. Called a few hundred times a
    // frame, only for points near the camera.
    std::function<Tile(int x, int y)> tileAt;
    // The host's slopes, which a guest's 16-pixel grid cannot hold: for the
    // cell holding (x, y), the world Y of its floor at column x if that cell
    // is a slope, else -1. tileAt still answers Solid or Top for the cell.
    // Empty: the host has no slopes (SMB3 is the only one).
    std::function<int(int x, int y)> slopeAt;
};

// For a guest whose ground is a 16-pixel grid: the floor's world Y at column
// x in the cell holding (x, y), if that cell is a slope (HostView::slopeAt)
// or the flat cell a slope rises to -- a solid cell with open air above and
// a slope beside it, whose top is level with the slope's end, where the
// grid would see a wall. -1: neither, or the host has no slopes. A guest
// opens these cells (and the ground under a slope) in its grid and sets its
// walkers onto the floor itself.
int SlopeFloor(const HostView& view, int x, int y);

// A guest gone for good: its Spawn cookie, and whether it left the screen
// (its entry may spawn again, as a culled sprite's does) or was killed.
struct Despawn {
    uint32_t cookie = 0;
    bool offscreen = false;
};

// What the guests did to the host this frame.
struct Events {
    bool hurt = false;   // the player was hit (the host decides what that costs)
    bool bounce = false; // the player stomped a guest: bounce the way the host bounces off its own
    bool kick = false;   // the player kicked a guest's shell
    int points = 0;      // score to award
    int lives = 0;       // extra lives to award
    // The player stands on a guest (an SMB2U enemy, as in SMB2): put his
    // feet on `rideTop` (world Y), grounded, and move him `rideDX` with it.
    bool ride = false;
    int rideTop = 0;
    int rideDX = 0;
    // PlayerView::wantsCarry: a guest is in his hands (the host shows its
    // carry pose); `letGo`, he let go of it this frame (its kick pose).
    bool carrying = false;
    bool letGo = false;
    // The guests' sound-effect requests for ports $2140, $2141 and $2143.
    // SMAS numbers its effects the same in all four games (Contact $02,
    // KickShell $03...), so a host plays them as its own -- on a channel
    // it has not used this frame. Music is never passed on.
    uint8_t sound[3] = {0, 0, 0};
    std::vector<int> attacksUsed;      // Attack::id of each attack a guest absorbed
    std::vector<Despawn> despawned;
    std::vector<int> enemiesHit; // HostEnemy::id of each host enemy a guest's shell hit
    // The cells a guest's kicked shell ran into this frame (a world point in
    // each). A host whose own shells break bricks and bump blocks from the
    // side (SMB3) treats each as its own shell's hit; the others ignore them.
    struct Point {
        int x = 0, y = 0;
    };
    std::vector<Point> shellHits;
};

// One guest game's copy of itself.
class Engine {
public:
    virtual ~Engine() = default;
    // A guest `id` (the guest game's own sprite ID) for a list entry at
    // world (x, y): the top-left of the 16x16 cell the enemy stands in, its
    // feet on the cell's bottom edge (an SMB2U or SMB3 entry's own cell; an
    // SMB1 entry's row plus one, its row being a 24-pixel enemy's top).
    // `cookie` comes back in Events::despawned. False: no free slot.
    virtual bool Spawn(uint8_t id, int x, int y, uint32_t cookie, const HostView& view) = 0;
    virtual void Step(const HostView& view, Events& events) = 0;
    // This frame's sprites, in host screen coordinates.
    virtual void Draw(std::vector<Soup::PPU::GuestObj>& out) = 0;
    virtual void Clear() = 0;
    virtual bool Empty() const = 0;
    // This frame's kicked shells and the like, host world pixels: what
    // knocks over the host's own enemies.
    virtual void Hazards(std::vector<Attack>&) {}
    // Whether a guest of this engine is in the host player's hands
    // (PlayerView::wantsCarry).
    virtual bool Holding() const { return false; }
};

// The guests of the level being played: every guest game's Engine, made on
// first use. A host keeps one pointer to it (Cartridge owns it) and calls,
// from its own code:
//  - Spawn, where its sprite list names a guest (the entry is consumed);
//  - Step, once a frame, after its player has moved and before its OAM is
//    sent, then applies the Events;
//  - Present, where it sends its OAM, so the guests' sprites go with it;
//  - Clear, when the level (or sublevel) it holds them for ends.
class PlayerEngine; // Player.h: a guest player (R6)

class Director {
public:
    Director(Soup::Bus& hostBus, Soup::PPU& ppu);
    ~Director();
    Director(const Director&) = delete;
    Director& operator=(const Director&) = delete;

    // Whether `game`'s enemies can be guests in this build.
    static bool Available(uint8_t game);

    bool Spawn(uint8_t game, uint8_t id, int x, int y, uint32_t cookie, const HostView& view);
    void Step(const HostView& view, Events& events);
    void Present();
    // Nothing of the guests on screen this frame (a host's menu is up), though
    // they stay where they are.
    void Hide();
    void Clear();
    bool Empty() const;
    // For the checks: how many guests have gone other than off screen
    // (knocked over, stomped, burnt) since the Director was made.
    int DebugKilled() const { return debugKilled_; }
    int DebugKilled(uint8_t game) const { return game < kGameCount ? debugKilledBy_[game] : 0; } // (by that game's guests)

    // Guest players (Player.h, R6): the character's game's player engine,
    // made on first use and kept, like the enemy engines, for the session.
    // A host shows one (drawn at Present with the guests) while its proxy
    // stands in for him, and hides it (nullptr) when it does not.
    PlayerEngine* PlayerFor(uint8_t game, uint8_t character = 0);
    // Which character an engine PlayerFor made plays (his game, his number),
    // for the Dev Tools; false for any other pointer.
    bool Identify(const PlayerEngine* player, uint8_t& game, uint8_t& character) const;
    // `wrapsX`: the host's screen wraps around across (SMB2's vertical areas,
    // whose sprites' X is one byte), so his sprites over one edge are drawn
    // at the other too.
    void ShowPlayer(PlayerEngine* player, bool wrapsX = false) {
        shownPlayer_ = player;
        playerWrapsX_ = wrapsX;
    }

private:
    Engine* EngineFor(uint8_t game);
    // A host hands out an entry up to its own spawn distance past the
    // screen's edge (SMB1: $30 past the right), which can be further out
    // than the guest game spawns -- and culls: SMB3 would erase it at once.
    // Such a spawn waits here until its entry is within kSpawnMargin of the
    // screen; one the camera leaves behind is reported gone off screen.
    struct Pending {
        uint8_t game, id;
        int x, y;
        uint32_t cookie;
    };
    static constexpr int kSpawnMargin = 0x10;
    bool Near(const Pending& p, const HostView& view) const;

    Soup::Bus& hostBus_;
    Soup::PPU& ppu_;
    std::unique_ptr<Engine> engines_[kGameCount];
    std::unique_ptr<PlayerEngine> players_[kGameCount][4]; // by game, then its character (0 Mario, 1 Luigi, 2 Toad, 3 Peach)
    PlayerEngine* shownPlayer_ = nullptr;
    bool playerWrapsX_ = false;
    std::vector<Pending> pending_;
    bool presented_ = false;
    // Each engine's kicked shells as it left them last frame: attacks on the
    // other engines' guests this frame (they step in turn). Their ids are
    // kHazardId on, which no host hands out; they are taken back out of
    // Events::attacksUsed.
    static constexpr int kHazardId = 0x40000000;
    std::vector<Attack> hazards_[kGameCount];
    int debugKilled_ = 0;
    std::array<int, kGameCount> debugKilledBy_{};
};

// The GuGFX banks guest games' graphics go in, above the ones a host's own
// enemy shuffle uses (SMB2U 1-7, SMB3 1-11): SMB1's and The Lost Levels'
// one each (12, 13), SMB3's one per home graphics setting its guests need
// (16-47), and SMB2U's one per home world (48-54).
constexpr uint8_t BankFor(uint8_t game) { return static_cast<uint8_t>(12 + game); }
constexpr uint8_t kSmb3BankFirst = 16, kSmb3BankCount = 32;
// SMB2U's one per home world its guests draw from (48-54).
constexpr uint8_t kSmb2uBankFirst = 48;

// The Engine for SMB1 or The Lost Levels (SmbEngine.cpp), and for SMB3
// (SMB3/GuestEngine.cpp).
std::unique_ptr<Engine> MakeSmbEngine(uint8_t game, Soup::Bus& hostBus, Soup::PPU& ppu);
std::unique_ptr<Engine> MakeSmb3Engine(Soup::Bus& hostBus, Soup::PPU& ppu);
std::unique_ptr<Engine> MakeSmb2uEngine(Soup::Bus& hostBus, Soup::PPU& ppu); // SMB2U/GuestEngine.cpp

} // namespace Games::Guest
