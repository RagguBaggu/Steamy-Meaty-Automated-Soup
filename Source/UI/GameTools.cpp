#include "UI/GameTools.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "Core/Bus.h"
#include "Core/Input.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/Guest/Player.h"
#include "Games/SMAS/Cartridge.h"
#include "Randomizer/Characters.h"
#include "UI/CVar.h"
#include "UI/GameOptions.h"
#include "UI/UIContext.h"

namespace UI {
namespace {

constexpr uint32_t kWramBase = 0x7E0000;

uint16_t Read16(UIContext& ctx, uint32_t hi, uint32_t lo) {
    return static_cast<uint16_t>((PeekWram(ctx, hi) << 8) | PeekWram(ctx, lo));
}

void Write16(UIContext& ctx, uint32_t hi, uint32_t lo, int32_t value) {
    PokeWram(ctx, hi, static_cast<uint8_t>((value >> 8) & 0xFF));
    PokeWram(ctx, lo, static_cast<uint8_t>(value & 0xFF));
}

// Set by the SMB2U/SMB3 level-frame hooks (Game::SetDebugFrameHook) when
// the level engine's frame work finishes; cleared before every frame.
bool g_levelFrameRan = false;

// --- SMB1 and SMBLL ------------------------------------------------------------
// The Lost Levels is a modified copy of SMB1 and keeps every one of these
// addresses (compare the two Game.h files), so one class serves both.
class Smb1FamilyTools final : public GameTools {
public:
    explicit Smb1FamilyTools(GameID id) : id_(id) {}
    GameID Id() const override { return id_; }
    uint8_t GameX2() const { return id_ == GameID::LostLevels ? 4 : 2; }

    bool PlayerActive(UIContext& ctx) const override {
        return Games::PlayerInNormalPlay(GameX2(), ctx.bus->Wram(), false); // (Games/Common/PlayerCheats.h)
    }
    bool EditsAllowed(UIContext& ctx) const override {
        return PeekWram(ctx, 0x0770) == 0x01 && PeekWram(ctx, 0x0772) == 0x03;
    }
    Pos ReadPos(UIContext& ctx) const override {
        return {Read16(ctx, 0x0078, 0x0219), Read16(ctx, 0x00BB, 0x0237)};
    }
    void WritePos(UIContext& ctx, Pos pos) const override {
        Write16(ctx, 0x0078, 0x0219, pos.x);
        Write16(ctx, 0x00BB, 0x0237, pos.y);
    }
    Pos ClampNoClip(UIContext&, Pos pos) const override {
        // CODE_03B189 kills a player whose Y page reaches 2 (fallen out of
        // the level), so stay on pages 0-1.
        pos.x = std::clamp(pos.x, 0, 0xFFFF);
        pos.y = std::clamp(pos.y, 0, 0x01CF);
        return pos;
    }
    void ZeroSpeed(UIContext& ctx) const override {
        PokeWram(ctx, 0x005D, 0x00); // Player_XSpeed
        PokeWram(ctx, 0x00A0, 0x00); // Player_YSpeed
    }
    Pos NoClipStep(UIContext& ctx, Pos from, int, int dy) const override {
        // Only Y is NoClip's. The camera scrolls by the distance the
        // physics moved the player this frame ($03A1 into $06FF, then
        // ScrollLevel), never by his position, so a teleported X leaves the
        // screen behind and the player walks off its edge. X stays the
        // game's own walk and run -- with $0716 set there is no wall to stop
        // it -- and the scroll and screen-edge clamp work as in play.
        Pos to = ClampNoClip(ctx, {ReadPos(ctx).x, from.y + dy});
        Write16(ctx, 0x00BB, 0x0237, to.y);
        PokeWram(ctx, 0x00A0, 0x00); // Player_YSpeed
        return to;
    }
    void KeepInvulnerable(UIContext& ctx) const override { Games::KeepInvulnerable(GameX2(), ctx.bus->Wram()); }
    void NoClipBegin(UIContext& ctx) const override {
        // $0716: the flag the SMAS debug mode's free movement sets, which
        // makes HandlePlayerLevelCollision return straight away.
        PokeWram(ctx, 0x0716, 0x01);
    }
    void NoClipEnd(UIContext& ctx) const override { PokeWram(ctx, 0x0716, 0x00); }

    std::vector<const char*> PowerUpNames() const override { return {"Small", "Super", "Fire"}; }
    int PowerUp(UIContext& ctx) const override { return std::min<int>(PeekWram(ctx, 0x0756), 2); }
    void SetPowerUp(UIContext& ctx, int level) const override {
        Games::SMAS::Cartridge* cart = ctx.Cart();
        if (!cart) {
            return;
        }
        const uint8_t value = static_cast<uint8_t>(std::clamp(level, 0, 2));
        if (id_ == GameID::SMB1) {
            cart->Smb1().DebugSetPowerUp(value);
        } else {
            cart->Smbll().DebugSetPowerUp(value);
        }
    }

    int Lives(UIContext& ctx) const override { return PeekWram(ctx, 0x075A); }
    void SetLives(UIContext& ctx, int lives) const override {
        PokeWram(ctx, 0x075A, static_cast<uint8_t>(std::clamp(lives, 0, 0x7F)));
    }
    const char* LivesNote() const override { return "The status bar shows one more than the byte holds."; }

    std::vector<WatchVar> Watches() const override {
        return {
            {"GameMode ($0770)", 0x0770, 1},       {"CurrentState ($0772)", 0x0772, 1},
            {"Player state ($000F)", 0x000F, 1},   {"Pause menu flag ($0776)", 0x0776, 1},
            {"World ($075F)", 0x075F, 1},          {"Level ($0760)", 0x0760, 1},
            {"Character ($0753)", 0x0753, 1},      {"X page ($0078)", 0x0078, 1},
            {"X ($0219)", 0x0219, 1},              {"Y page ($00BB)", 0x00BB, 1},
            {"Y ($0237)", 0x0237, 1},              {"X speed ($005D)", 0x005D, 1},
            {"Y speed ($00A0)", 0x00A0, 1},        {"Size ($0754)", 0x0754, 1},
            {"Power-up ($0756)", 0x0756, 1},       {"Lives ($075A)", 0x075A, 1},
            {"Hurt timer ($07AE)", 0x07AE, 1},     {"Star timer ($07AF)", 0x07AF, 1},
            {"Timer digits ($07E9)", 0x07E9, 3},   {"No-collision flag ($0716)", 0x0716, 1},
        };
    }

private:
    GameID id_;
};

// --- SMB2U -----------------------------------------------------------------------
// Addresses from Source/Games/SMB2U/Generated/Defs.h. The player is slot 0
// of the object tables ($14/$1E/$28/$32/...).
class Smb2Tools final : public GameTools {
public:
    GameID Id() const override { return GameID::SMB2; }
    bool PlayerActive(UIContext& ctx) const override {
        // The level frame ran (Game::SetDebugFrameHook) and the player has HP left.
        return Games::PlayerInNormalPlay(6, ctx.bus->Wram(), g_levelFrameRan);
    }
    Pos ReadPos(UIContext& ctx) const override {
        return {Read16(ctx, 0x0014, 0x0028), Read16(ctx, 0x001E, 0x0032)};
    }
    void WritePos(UIContext& ctx, Pos pos) const override {
        Write16(ctx, 0x0014, 0x0028, pos.x);
        Write16(ctx, 0x001E, 0x0032, pos.y);
    }
    void ZeroSpeed(UIContext& ctx) const override {
        PokeWram(ctx, 0x003C, 0x00); // Player_XSpeed
        PokeWram(ctx, 0x0046, 0x00); // Player_YSpeed
        PokeWram(ctx, 0x0407, 0x00); // Player_SubXPos
        PokeWram(ctx, 0x0411, 0x00); // Player_SubYPos
    }
    void KeepInvulnerable(UIContext& ctx) const override { Games::KeepInvulnerable(6, ctx.bus->Wram()); }

    int Lives(UIContext& ctx) const override { return PeekWram(ctx, 0x04EE); }
    void SetLives(UIContext& ctx, int lives) const override {
        PokeWram(ctx, 0x04EE, static_cast<uint8_t>(std::clamp(lives, 0, 0x7F)));
    }

    // $04C3 Player_CurrentHP is $10 per heart minus one ($0F one heart,
    // $1F two, $3F four); the maximum comes from the cartridge's own table
    // DATA_11CBEE, indexed by $04C4 Player_NumberOfHealthUpgrades.
    bool HasHealth() const override { return true; }
    int Health(UIContext& ctx) const override {
        const uint8_t hp = PeekWram(ctx, 0x04C3);
        return hp == 0 ? 0 : (hp >> 4) + 1;
    }
    int MaxHealth(UIContext& ctx) const override {
        const uint8_t upgrades = std::min<uint8_t>(PeekWram(ctx, 0x04C4), 2);
        return (ctx.bus->Read8(0x11CBEE + upgrades) >> 4) + 1;
    }
    void SetHealth(UIContext& ctx, int hearts) const override {
        hearts = std::clamp(hearts, 1, 4);
        PokeWram(ctx, 0x04C3, static_cast<uint8_t>(hearts * 0x10 - 1));
    }

    std::vector<WatchVar> Watches() const override {
        return {
            {"World ($0635)", 0x0635, 1},           {"Level ($0533)", 0x0533, 1},
            {"Sublevel ($0534)", 0x0534, 1},        {"Character GFX set ($008F)", 0x008F, 1},
            {"Player state ($0050)", 0x0050, 1},    {"X hi ($0014)", 0x0014, 1},
            {"X lo ($0028)", 0x0028, 1},            {"Y hi ($001E)", 0x001E, 1},
            {"Y lo ($0032)", 0x0032, 1},            {"X speed ($003C)", 0x003C, 1},
            {"Y speed ($0046)", 0x0046, 1},         {"In air ($0099)", 0x0099, 1},
            {"HP ($04C3)", 0x04C3, 1},              {"Health upgrades ($04C4)", 0x04C4, 1},
            {"Lives ($04EE)", 0x04EE, 1},           {"Hurt timer ($0085)", 0x0085, 1},
            {"Star timer ($04E1)", 0x04E1, 1},      {"Exit level action ($04ED)", 0x04ED, 1},
        };
    }
};

// --- SMB3 ------------------------------------------------------------------------
// Addresses from Source/Games/SMB3/Generated/Defs.h.
class Smb3Tools final : public GameTools {
public:
    GameID Id() const override { return GameID::SMB3; }
    bool PlayerActive(UIContext& ctx) const override {
        // The level loop's engine ran (Game::SetDebugFrameHook) and the player is alive.
        return Games::PlayerInNormalPlay(8, ctx.bus->Wram(), g_levelFrameRan);
    }
    Pos ReadPos(UIContext& ctx) const override {
        return {Read16(ctx, 0x0043, 0x005E), Read16(ctx, 0x0055, 0x0070)};
    }
    void WritePos(UIContext& ctx, Pos pos) const override {
        Write16(ctx, 0x0043, 0x005E, pos.x);
        Write16(ctx, 0x0055, 0x0070, pos.y);
    }
    void ZeroSpeed(UIContext& ctx) const override {
        PokeWram(ctx, 0x008B, 0x00); // Level_Player_XSpeed
        PokeWram(ctx, 0x009D, 0x00); // Level_Player_YSpeed
    }
    void KeepInvulnerable(UIContext& ctx) const override { Games::KeepInvulnerable(8, ctx.bus->Wram()); }

    // $BB Level_Player_CurrentPowerUp: the values SMB3's own debug mode
    // cycles through (CODE_23C35B: INC, wrapping at 7).
    std::vector<const char*> PowerUpNames() const override {
        return {"Small", "Super", "Fire", "Raccoon", "Frog", "Tanooki", "Hammer"};
    }
    int PowerUp(UIContext& ctx) const override { return std::min<int>(PeekWram(ctx, 0x00BB), 6); }
    void SetPowerUp(UIContext& ctx, int level) const override {
        PokeWram(ctx, 0x00BB, static_cast<uint8_t>(std::clamp(level, 0, 6)));
    }

    // $0736/$0737: Mario's and Luigi's lives; $0726 says whose turn it is.
    int Lives(UIContext& ctx) const override { return PeekWram(ctx, 0x0736 + (PeekWram(ctx, 0x0726) & 1)); }
    void SetLives(UIContext& ctx, int lives) const override {
        PokeWram(ctx, 0x0736 + (PeekWram(ctx, 0x0726) & 1), static_cast<uint8_t>(std::clamp(lives, 0, 99)));
    }
    const char* LivesNote() const override { return "The current player's (Mario's or Luigi's, from $0726)."; }

    std::vector<WatchVar> Watches() const override {
        return {
            {"World ($0727)", 0x0727, 1},             {"Character ($0726)", 0x0726, 1},
            {"X hi ($0043)", 0x0043, 1},              {"X lo ($005E)", 0x005E, 1},
            {"Y hi ($0055)", 0x0055, 1},              {"Y lo ($0070)", 0x0070, 1},
            {"X speed ($008B)", 0x008B, 1},           {"Y speed ($009D)", 0x009D, 1},
            {"Power-up ($00BB)", 0x00BB, 1},          {"Death state ($00BF)", 0x00BF, 1},
            {"Mario's lives ($0736)", 0x0736, 1},     {"Luigi's lives ($0737)", 0x0737, 1},
            {"Hurt timer ($0552)", 0x0552, 1},        {"Star timer ($0553)", 0x0553, 1},
            {"P-meter segments ($0413)", 0x0413, 1},  {"Pipe exit ($0414)", 0x0414, 1},
        };
    }
};

const Smb1FamilyTools kSmb1Tools(GameID::SMB1);
const Smb1FamilyTools kSmbllTools(GameID::LostLevels);
const Smb2Tools kSmb2Tools;
const Smb3Tools kSmb3Tools;

struct NoClipState {
    bool enabled = false;
    bool tracking = false;  // `pos` follows the player
    bool begun = false;     // NoClipBegin ran and NoClipEnd has not
    GameID game = GameID::None;
    GameTools::Pos pos;
    GameTools::Pos written;
};
NoClipState g_noClip;
std::vector<RamFreeze> g_freezes;

std::string CheatCVar(GameID game, const char* cheat) {
    return std::string("gCheats.") + GameFileTag(game) + "." + cheat;
}

void RunNoClip(UIContext& ctx, const GameTools& tools, bool active) {
    if (!g_noClip.enabled || !active) {
        if (g_noClip.begun && (!g_noClip.enabled || g_noClip.game != tools.Id())) {
            if (g_noClip.game == tools.Id()) {
                tools.NoClipEnd(ctx);
            }
            g_noClip.begun = false;
        }
        g_noClip.tracking = false;
        return;
    }
    const GameTools::Pos now = tools.ReadPos(ctx);
    // Re-sync whenever the game itself moved the player a long way (a
    // pipe, a door, a restart): the tracked position is only worth
    // holding against the small nudges of gravity and collision.
    if (!g_noClip.tracking || g_noClip.game != tools.Id() || std::abs(now.x - g_noClip.written.x) > 48 ||
        std::abs(now.y - g_noClip.written.y) > 48) {
        g_noClip.pos = now;
        g_noClip.tracking = true;
        g_noClip.game = tools.Id();
    }
    // Every frame, not once: a level load clears SMB1's $0716 behind us.
    tools.NoClipBegin(ctx);
    g_noClip.begun = true;
    const uint16_t pad = ctx.input->ControllerState(0);
    const int step = (pad & Soup::Input::kY) ? 6 : 2;
    int dx = 0;
    int dy = 0;
    if (pad & Soup::Input::kLeft) dx -= step;
    if (pad & Soup::Input::kRight) dx += step;
    if (pad & Soup::Input::kUp) dy -= step;
    if (pad & Soup::Input::kDown) dy += step;
    g_noClip.pos = tools.NoClipStep(ctx, g_noClip.pos, dx, dy);
    tools.KeepInvulnerable(ctx);
    g_noClip.written = g_noClip.pos;
}

} // namespace

GameTools::Pos GameTools::ClampNoClip(UIContext&, Pos pos) const {
    pos.x = std::clamp(pos.x, 0, 0xFFFF);
    pos.y = std::clamp(pos.y, 0, 0xFFFF);
    return pos;
}

GameTools::Pos GameTools::NoClipStep(UIContext& ctx, Pos from, int dx, int dy) const {
    const Pos to = ClampNoClip(ctx, {from.x + dx, from.y + dy});
    WritePos(ctx, to);
    ZeroSpeed(ctx);
    return to;
}

bool GuestPlayerTools::Find(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    engine_ = cart ? cart->DebugGuestPlayer(game_, character_) : nullptr;
    return engine_ != nullptr;
}

const char* GuestPlayerTools::Name() const {
    return Randomizer::CharacterName(Randomizer::CharacterAt(game_, character_));
}

std::vector<const char*> GuestPlayerTools::PowerUpNames() const {
    switch (game_) {
        case Games::Guest::kSmb3: return {"Small", "Super", "Fire", "Raccoon", "Frog", "Tanooki", "Hammer"}; // $BB
        // SMB2's is his heart containers (Player_NumberOfHealthUpgrades);
        // setting it fills them.
        case Games::Guest::kSmb2u: return {"2 hearts", "3 hearts", "4 hearts"};
        default: return {"Small", "Super", "Fire"}; // $0756
    }
}

int GuestPlayerTools::PowerUp() const {
    return engine_ ? std::min<int>(engine_->PowerUp(), static_cast<int>(PowerUpNames().size()) - 1) : 0;
}

void GuestPlayerTools::SetPowerUp(int level) const {
    if (engine_) {
        engine_->SetPowerUp(static_cast<uint8_t>(std::clamp(level, 0, static_cast<int>(PowerUpNames().size()) - 1)));
    }
}

const GameTools* ToolsFor(GameID game) {
    switch (game) {
        case GameID::SMB1: return &kSmb1Tools;
        case GameID::LostLevels: return &kSmbllTools;
        case GameID::SMB2: return &kSmb2Tools;
        case GameID::SMB3: return &kSmb3Tools;
        case GameID::None: break;
    }
    return nullptr;
}

uint8_t PeekWram(UIContext& ctx, uint32_t address) {
    return ctx.bus->Read8(kWramBase + (address & 0x1FFFF));
}

void PokeWram(UIContext& ctx, uint32_t address, uint8_t value) {
    ctx.bus->Write8(kWramBase + (address & 0x1FFFF), value);
}

uint32_t ReadWatch(UIContext& ctx, const WatchVar& var) {
    uint32_t value = 0;
    for (uint8_t i = 0; i < var.size && i < 4; ++i) {
        value |= static_cast<uint32_t>(PeekWram(ctx, var.address + i)) << (8 * i);
    }
    return value;
}

void BeforeGameFrame(UIContext& ctx) {
    g_levelFrameRan = false;
    ApplyGameOptions(ctx);
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart) {
        return;
    }
    // Re-armed every frame: Cartridge constructs a fresh module per launch,
    // which would drop a hook installed once.
    auto hook = [](bool after) {
        if (after) {
            g_levelFrameRan = true;
        }
    };
    switch (ctx.ActiveGame()) {
        case GameID::SMB2: cart->Smb2u().SetDebugFrameHook(hook); break;
        case GameID::SMB3: cart->Smb3().SetDebugFrameHook(hook); break;
        default: break;
    }
}

void AfterGameFrame(UIContext& ctx) {
    for (const RamFreeze& f : g_freezes) {
        if (f.enabled) {
            PokeWram(ctx, f.address, f.value);
        }
    }
    const GameID game = ctx.ActiveGame();
    const GameTools* tools = ToolsFor(game);
    if (!tools) {
        g_noClip.tracking = false;
        g_noClip.begun = false;
        return;
    }
    const bool active = tools->PlayerActive(ctx);
    if (CVarGetBool(CheatCVar(game, "InfiniteLives"), false) && tools->Lives(ctx) < 4) {
        tools->SetLives(ctx, 4);
    }
    if (active && CVarGetBool(CheatCVar(game, "Invincible"), false)) {
        tools->KeepInvulnerable(ctx);
    }
    // (Not while a guest player plays: SMB2's hearts are then his stand-in's,
    // rewritten from his own power-up every frame.)
    if (active && tools->HasHealth() && CVarGetBool(CheatCVar(game, "FullHealth"), false) && !GuestPlayerTools().Find(ctx)) {
        const int max = tools->MaxHealth(ctx);
        if (tools->Health(ctx) < max) {
            tools->SetHealth(ctx, max);
        }
    }
    RunNoClip(ctx, *tools, active);
}

bool PlayerActiveNow(UIContext& ctx) {
    const GameTools* tools = ToolsFor(ctx.ActiveGame());
    return tools && tools->PlayerActive(ctx);
}

bool NoClipEnabled() {
    return g_noClip.enabled;
}

void SetNoClipEnabled(bool enabled) {
    g_noClip.enabled = enabled;
}

std::vector<RamFreeze>& RamFreezes() {
    return g_freezes;
}

} // namespace UI
