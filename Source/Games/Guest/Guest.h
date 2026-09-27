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

#include <cstdint>
#include <functional>
#include <memory>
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
};

struct PlayerView {
    // The player's hitbox, world pixels.
    int x = 0, y = 0, width = 16, height = 16;
    bool big = false;
    bool ducking = false;
    int ySpeed = 0;         // its sign is what matters: + is falling
    bool onGround = false;
    bool star = false;      // touching an enemy kills it
    bool invulnerable = false; // blinking after a hit, or anything else that ignores enemies
    bool present = true;    // false: dying, in a pipe, a cutscene -- guests leave the player alone
};

// Something of the host player's that hurts enemies.
struct Attack {
    enum class Kind : uint8_t { Fireball, Hammer, Tail, Shell };
    Kind kind = Kind::Fireball;
    int x = 0, y = 0, width = 8, height = 8; // world pixels
    int id = 0;                              // the host's own handle, handed back in Events::attacksUsed
};

struct HostView {
    GameId host = kSmb1;
    int cameraX = 0, cameraY = 0; // the screen's top-left, world pixels
    int screenHeight = 224;       // the playfield's height on screen
    PlayerView player;
    bool frozen = false;          // the host's enemies are frozen this frame (a size change, a pause)
    bool water = false;           // the whole level is underwater
    std::vector<Attack> attacks;
    // The host's terrain at a world pixel. Called a few hundred times a
    // frame, only for points near the camera.
    std::function<Tile(int x, int y)> tileAt;
};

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
    std::vector<int> attacksUsed;      // Attack::id of each attack a guest absorbed
    std::vector<Despawn> despawned;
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
};

// The guests of the level being played: every guest game's Engine, made on
// first use. A host keeps one pointer to it (Cartridge owns it) and calls,
// from its own code:
//  - Spawn, where its sprite list names a guest (the entry is consumed);
//  - Step, once a frame, after its player has moved and before its OAM is
//    sent, then applies the Events;
//  - Present, where it sends its OAM, so the guests' sprites go with it;
//  - Clear, when the level (or sublevel) it holds them for ends.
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
    void Clear();
    bool Empty() const;

private:
    Engine* EngineFor(uint8_t game);

    Soup::Bus& hostBus_;
    Soup::PPU& ppu_;
    std::unique_ptr<Engine> engines_[kGameCount];
    bool presented_ = false;
};

// The GuGFX bank each guest game's graphics go in: 12-15, above the ones a
// host's own enemy shuffle uses (SMB2U 1-7, SMB3 1-11).
constexpr uint8_t BankFor(uint8_t game) { return static_cast<uint8_t>(12 + game); }

// The Engine for SMB1 or The Lost Levels (SmbEngine.cpp).
std::unique_ptr<Engine> MakeSmbEngine(uint8_t game, Soup::Bus& hostBus, Soup::PPU& ppu);

} // namespace Games::Guest
