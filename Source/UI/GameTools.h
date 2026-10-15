#pragma once

#include <cstdint>
#include <vector>

#include "UI/GameID.h"

namespace Games::Guest {
class PlayerEngine;
}

namespace UI {

struct UIContext;

// A named piece of a game's RAM, for the player readout, the RAM page and
// the frame capture's info.txt. `address` is the offset into WRAM
// ($7E0000 + address on the bus); every game in this port keeps all of its
// RAM there (see CLAUDE.md, "All four games keep their RAM in bus WRAM").
struct WatchVar {
    const char* name;
    uint32_t address;
    uint8_t size; // bytes, shown lowest address first
};

// What the Dev Tools know about one game's player, from that game's own
// RAM map -- the addresses are the ones its Game.h / Generated/Defs.h
// name. One subclass per game in GameTools.cpp; the UI only ever sees
// this interface, so a tool page is written once for all four games.
class GameTools {
public:
    struct Pos {
        int32_t x = 0;
        int32_t y = 0;
    };

    virtual ~GameTools() = default;
    virtual GameID Id() const = 0;

    // True when the game's level engine ran this frame with the player
    // under normal control -- not on a title or map, not dying, not in a
    // pipe or a pause menu. NoClip and the invincibility cheat only act
    // then. Only meaningful after a frame (see AfterGameFrame).
    virtual bool PlayerActive(UIContext& ctx) const = 0;
    // Whether the Player page may write position and power-up right now.
    // Plain RAM writes are harmless anywhere in a running game, so the
    // default is yes; SMB1/SMBLL's power-up rebuilds the level palette and
    // is held to a level (paused or not).
    virtual bool EditsAllowed(UIContext&) const { return true; }

    virtual Pos ReadPos(UIContext& ctx) const = 0;
    virtual void WritePos(UIContext& ctx, Pos pos) const = 0;
    virtual Pos ClampNoClip(UIContext&, Pos pos) const;
    virtual void ZeroSpeed(UIContext& ctx) const = 0;
    // One frame of NoClip: move the player from `from` by (dx, dy) pixels
    // and cancel the game's own motion; returns where the player now is.
    // The default writes both axes; SMB1/SMBLL leave X to the game.
    virtual Pos NoClipStep(UIContext& ctx, Pos from, int dx, int dy) const;
    // One frame of the game's own post-hit invulnerability timer.
    virtual void KeepInvulnerable(UIContext& ctx) const = 0;
    // NoClip's extras beyond position: SMB1/SMBLL turn off the player's
    // level collision with the flag the SMAS debug mode uses.
    virtual void NoClipBegin(UIContext&) const {}
    virtual void NoClipEnd(UIContext&) const {}

    // Power-up levels, index = the value SetPowerUp takes. Empty for a
    // game without them (SMB2 has health instead).
    virtual std::vector<const char*> PowerUpNames() const { return {}; }
    virtual int PowerUp(UIContext&) const { return 0; }
    virtual void SetPowerUp(UIContext&, int) const {}

    // Lives, as the RAM byte holds them.
    virtual int Lives(UIContext& ctx) const = 0;
    virtual void SetLives(UIContext& ctx, int lives) const = 0;
    virtual const char* LivesNote() const { return nullptr; }

    // Health, in hearts (SMB2 only).
    virtual bool HasHealth() const { return false; }
    virtual int Health(UIContext&) const { return 0; }
    virtual int MaxHealth(UIContext&) const { return 0; }
    virtual void SetHealth(UIContext&, int) const {}

    virtual std::vector<WatchVar> Watches() const = 0;
};

// The tools for a game, or nullptr for GameID::None.
const GameTools* ToolsFor(GameID game);

// Another game's character playing the running game's level as himself (a
// guest player, docs/R6_GUEST_PLAYERS_PLAN.md): the host's own player is
// only his stand-in, so the Player page's power-up is his -- in his own
// game's terms, set through his own game's code. The host reports the change
// to his profile as it reports a pickup.
class GuestPlayerTools {
public:
    // The guest the running game shows, or false when its own player plays.
    bool Find(UIContext& ctx);
    const char* Name() const;
    std::vector<const char*> PowerUpNames() const; // index = his game's number
    int PowerUp() const;
    void SetPowerUp(int level) const;

private:
    Games::Guest::PlayerEngine* engine_ = nullptr;
    uint8_t game_ = 0, character_ = 0;
};

// Reads/writes a byte of WRAM through the bus. `address` is a WRAM offset
// ($00000-$1FFFF).
uint8_t PeekWram(UIContext& ctx, uint32_t address);
void PokeWram(UIContext& ctx, uint32_t address, uint8_t value);
// A watch variable's value, little-endian, for sizes up to 4.
uint32_t ReadWatch(UIContext& ctx, const WatchVar& var);

// The platform calls these around every game frame (cart->RunFrame()).
// Before: hands the game its Enhancements options (UI/GameOptions.h) and
// arms the SMB2U/SMB3 level-frame hooks. After: applies NoClip,
// the cheats (CVars gCheats.<game>.*) and the RAM freezes. None of it runs
// unless the user switched it on, so the faithful path is untouched.
void BeforeGameFrame(UIContext& ctx);
void AfterGameFrame(UIContext& ctx);

// True when the running game's player is in normal play (see PlayerActive):
// the platform presses the game's own Start for it when the menu opens.
bool PlayerActiveNow(UIContext& ctx);

// NoClip: the D-pad moves the player freely (hold Y to go faster),
// through walls, with the game's own hurt timer kept running. Runtime
// only -- never saved, so a restart always comes back normal.
bool NoClipEnabled();
void SetNoClipEnabled(bool enabled);

// RAM freezes: each enabled entry is written after every game frame.
struct RamFreeze {
    uint32_t address = 0; // WRAM offset
    uint8_t value = 0;
    bool enabled = true;
};
std::vector<RamFreeze>& RamFreezes();

} // namespace UI
