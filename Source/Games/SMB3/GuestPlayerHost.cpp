// SMB3 as the host of a guest player (Games/Guest/Player.h, R6.3): another
// game's character plays SMB3's level as himself. Not in the cartridge:
// nothing here runs unless Options::guestPlayer names a character, which
// only the app and the checks set.
//
// SMB3's player becomes the proxy. In CODE_23C33D (LevelEngine::ProxyHook)
// his step replaces SMB3's controls and P-meter, and the proxy takes his
// position, speeds, facing, size, whether he is in the air, his star and
// his blinking -- so CODE_23CFCA's scroll follows him, the sprites see him,
// and CODE_23DAF9 (the pipes and the special tiles) reads him as its own
// player. SMB3's tile collision and the tail's block hit are his own game's
// instead. The screen's edge and a platform's carry (CODE_23CFCA,
// CODE_27A93D) move him with the proxy. SMB3's player is drawn as ever, for
// the on-screen position its sprites read, and its OAM entries hidden: he is
// drawn instead, at their rank. In every state CODE_23C08F runs instead (a
// pipe, a death, a size change, the level's entrance) SMB3 moves its player
// and he is put where it is.

#include "Games/SMB3/Game.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "Core/Bus.h"
#include "Games/Guest/Player.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Characters.h"

namespace Games::SMB3 {

namespace {

constexpr int kProxyStep = 0, kProxyAfterScroll = 1, kProxyBeforeDraw = 2, kProxyAfterDraw = 3, kProxyHurt = 4, // LevelEngine::ProxyPoint
              kProxyBeforeProbe = 5, kProxyAfterProbe = 6, kProxyStandOn = 7, kProxyUntouchable = 8;
// SMB3's bosses (Misc_Defines_SMB3.asm): the Koopalings, Bowser, Big Bertha
// and both Boom Booms. SMB2's characters stomp them as SMB3's player does,
// rather than standing on them, and never lift them.
bool IsBoss(uint8_t id) { return id == 0x0E || id == 0x18 || id == 0x2D || id == 0x4B || id == 0x4C; }
// What SMB3's tile collision may move on the proxy, put back after its probe
// pass: the position, the speeds, in the air, the walk counter, the stomp
// chain and the big-in-a-small-space push.
constexpr uint32_t kProbeRestored[] = {Ram::Level_Player_XPosLo, Ram::Level_Player_XPosHi, Ram::Level_Player_YPosLo,
                                       Ram::Level_Player_YPosHi, Ram::Level_Player_XSpeed, Ram::Level_Player_YSpeed,
                                       0xA6, Ram::Level_Player_WalkingAnimationFrameCounter,
                                       Ram::Level_ConsecutiveEnemiesStompedCounter, Ram::Level_Player_BigInSmallSpaceFlag};
constexpr uint8_t kTileCoin = 0x40;         // CODE_23D4FC's coin, in every tileset
constexpr uint32_t kDATA_21EC03 = 0x21EC03; // CODE_23D567's bumpable ranges: lengths,
constexpr uint32_t kDATA_21AD84 = 0x21AD84; // CODE_23C4BA's water thresholds: per tile group ($0560) * 4 + page
constexpr uint32_t kDATA_21AF48 = 0x21AF48; // CODE_23DBF3's conveyor tile per tile group (0: none)
constexpr uint32_t kDATA_21EC47 = 0x21EC47; // and its push, per tile below it
constexpr uint32_t kDATA_21EC13 = 0x21EC13; // first tiles,
constexpr uint32_t kDATA_21EC1B = 0x21EC1B; // and the probes each answers
constexpr uint32_t kDATA_21EC23 = 0x21EC23; // (the probe's bit)
constexpr uint32_t kCODE_23D4C9 = 0x23D4C9; // what the player touched at probe X
constexpr uint8_t kHeadProbe = 0x01;        // CODE_23D3BB's probe over his head
constexpr uint8_t kInAir = 0xA6;       // Level_Player_InAirFlag
constexpr uint8_t kFacing = 0xBD;      // $40: facing right
constexpr uint32_t kOamSize = 0x0A20;  // the OAM tile-size buffer, an entry a byte

} // namespace

bool Game::EngineProxyHook(void* context, int point) {
    Game& game = *static_cast<Game*>(context);
    switch (point) {
        case kProxyStep: return game.GuestPlayerStep();
        case kProxyAfterScroll: game.GuestPlayerAfterScroll(); return true;
        case kProxyBeforeDraw: game.GuestPlayerBeforeDraw(); return true;
        case kProxyAfterDraw: game.GuestPlayerAfterDraw(); return true;
        case kProxyHurt: return game.GuestPlayerHurt();
        case kProxyBeforeProbe:
            for (size_t i = 0; i < std::size(kProbeRestored); ++i) game.guestProbeSaved_[i] = game.R8(kProbeRestored[i]);
            return true;
        case kProxyStandOn: return game.GuestPlayerStandsOn();
        case kProxyUntouchable: return game.GuestPlayerUntouchable();
        case kProxyAfterProbe:
            for (size_t i = 0; i < std::size(kProbeRestored); ++i) game.W8(kProbeRestored[i], game.guestProbeSaved_[i]);
            return true;
        default: return false;
    }
}

Guest::PlayerEngine* Game::GuestPlayerAcquire() {
    const int8_t who = GuestPlayerWho();
    if (who < 0 || guestDirector_ == nullptr) {
        return nullptr;
    }
    const auto character = static_cast<Randomizer::Character>(who);
    Guest::PlayerEngine* player =
        guestDirector_->PlayerFor(Randomizer::CharacterGame(character), Randomizer::CharacterIndex(character));
    if (player != nullptr && (!guestPlayerBegun_ || guestPlayerBegunAs_ != who)) {
        guestPlayerBegunAs_ = who;
        player->Begin(options_.guestPlayer >= 0 ? options_.guestPlayerPowerUp : options_.guestPowerUps[static_cast<size_t>(who)], R8(Ram::Global_FrameCounter));
        guestPlayerBegun_ = true;
        guestPlayerReported_ = player->PowerUp();
    }
    return player;
}

// The host's terrain for his band: SMB3's floor and wall thresholds
// (GuestTileAt). A tile only its top stops (a floor tile below the wall
// threshold: the semisolid platforms) is ground under his feet and nothing
// above them, so he jumps up through it as SMB3's player does.
//
// A coin is CODE_23D4FC's $40; a block is a solid tile CODE_23D567 would
// bump from below with the head's probe (X = 1): its ranges from the
// from-below entry down, and that probe's bit.
//
// Water (R6.5) is CODE_23C4BA's: a tile below its page's floor threshold,
// other than $D7, above DATA_21AD84's threshold for this tile group and page
// (the $E0/$E1 currents too).
Guest::Tile Game::GuestPlayerTileAt(int x, int y) const {
    const uint8_t tile = GuestLevelTile(x, y);
    if (tile == kTileCoin) {
        return Guest::Tile::Coin;
    }
    const Guest::Tile t = GuestTileAt(x, y);
    if (t == Guest::Tile::Empty && tile != 0xD7 && tile > R8(kDATA_21AD84 + R8(0x0560) * 4u + (tile >> 6))) {
        return Guest::Tile::Water;
    }
    if (t == Guest::Tile::Top && (y & ~0x0F) < guestPlayerFeet_ - 4) {
        return Guest::Tile::Empty;
    }
    if (t == Guest::Tile::Solid) {
        for (int index = R8(0x0560) == 0x08 ? 7 : 6; index >= 0; --index) {
            const auto i = static_cast<uint32_t>(index);
            if (static_cast<uint8_t>(tile - R8(kDATA_21EC13 + i)) < R8(kDATA_21EC03 + i) &&
                (R8(kDATA_21EC23 + kHeadProbe) & R8(kDATA_21EC1B + i)) != 0) {
                return Guest::Tile::Block;
            }
        }
    }
    return t;
}

// The floor's surface (R6.5), as the feet's two probes find it:
//  - ice is CODE_23DC98's, in tile group $0B only: $22-$24 and $4A-$4C
//    slippery, $36-$3A, $55 and $56 more so (one kind here);
//  - a conveyor is CODE_23DBF3's, unless a P-switch is running: the tile
//    group's DATA_21AF48 tile and the one before it, pushing by
//    DATA_21EC47's $10 (right) and $F0 (left).
Guest::Surface Game::GuestPlayerSurfaceAt(int x, int y) const {
    const Guest::Tile t = GuestTileAt(x, y);
    if (t != Guest::Tile::Solid && t != Guest::Tile::Top) return Guest::Surface::Plain;
    const uint8_t tile = GuestLevelTile(x, y);
    const uint8_t group = R8(0x0560);
    if (group == 0x0B) {
        if (static_cast<uint8_t>(tile - 0x22) < 3 || static_cast<uint8_t>(tile - 0x4A) < 3 ||
            static_cast<uint8_t>(tile - 0x36) < 5 || tile == 0x55 || tile == 0x56) {
            return Guest::Surface::Ice;
        }
    }
    const uint8_t first = R8(kDATA_21AF48 + group);
    if (first != 0 && R8(Ram::Level_PSwitchTimer) == 0) {
        const auto index = static_cast<uint8_t>(first - tile);
        if (index < 2) {
            return static_cast<int8_t>(R8(kDATA_21EC47 + index)) < 0 ? Guest::Surface::ConveyorLeft
                                                                      : Guest::Surface::ConveyorRight;
        }
    }
    return Guest::Surface::Plain;
}

Guest::PlayerHostView Game::GuestPlayerView() const {
    Guest::PlayerHostView v;
    v.host = Guest::kSmb3;
    v.cameraX = R8(0x0210) | (R8(0x12) << 8);
    // The level Y of the screen's top: CODE_20E237 draws the player at his
    // Y less $0542:$0543.
    v.cameraY = R8(0x0543) | (R8(0x0542) << 8);
    v.tileAt = [this](int x, int y) { return GuestPlayerTileAt(x, y); };
    v.padHi = guestPadHi_;
    v.padLo = guestPadLo_;
    v.water = R8(0x0584) == 0xFF; // (CODE_23C4BA: every probe in water)
    v.surfaceAt = [this](int x, int y) { return GuestPlayerSurfaceAt(x, y); };
    v.oamOrder = guestPlayerOamFirst_;
    return v;
}

// The level loop, before CODE_23BFA7: his engine for this frame, and the
// controller as SMB3_PollJoypadInputs read it (CODE_23DF67 remaps it in
// place, inside the player's frame).
void Game::GuestPlayerFrame() {
    guestPlayer_ = GuestPlayerAcquire();
    guestPlayerStepped_ = false;
    if (guestPlayer_ == nullptr) {
        return;
    }
    const uint8_t character = R8(Ram::Level_Player_CurrentCharacter) & 0x01;
    guestPadHi_ = R8(Ram::Global_ControllerHold1P1 + character);
    guestPadLo_ = R8(Ram::Global_ControllerHold2P1 + character);
    // The level's first frame: CODE_23C0CD sets the start ($B9) from 0.
    if (R8(0xB9) == 0) guestPlayerAtStart_ = true;
}

// ProxyPoint::Step: his frame, and the proxy set from it.
bool Game::GuestPlayerStep() {
    // SMB3 drives its player itself at the goal (the walk off the level)
    // and while its controls are off: then it moves the proxy, and he is put
    // where it is.
    if (guestPlayer_ == nullptr || R8(Ram::Level_Player_GoalWalkAnimationTimer) != 0 ||
        R8(Ram::Level_Player_DisableControlsTimer) != 0) {
        return false;
    }
    // At the level's start he is where CODE_23C0CD has put SMB3's player.
    // His engine still holds wherever he last was -- the last level's end, or
    // another game's level before this detour, whose coordinates are its own
    // (from SMB2's 1-1 he fell from far below the screen, unseen, and SMB3's
    // player with him).
    if (std::exchange(guestPlayerAtStart_, false)) {
        const int x = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
        const int y = static_cast<int16_t>(R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8));
        guestPlayer_->Place(x, y, (R8(kFacing) & 0x40) != 0, GuestPlayerView());
    }
    guestPlayer_->Step(GuestPlayerView());
    const Guest::PlayerState s = guestPlayer_->State();
    W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(s.x));
    W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(s.x >> 8));
    W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(s.y));
    W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(s.y >> 8));
    W8(Ram::Level_Player_XSpeed, static_cast<uint8_t>(std::clamp(s.xSpeed, -0x80, 0x7F)));
    guestPlayerYSpeed_ = static_cast<uint8_t>(std::clamp(s.ySpeed, -0x80, 0x7F));
    W8(Ram::Level_Player_YSpeed, guestPlayerYSpeed_);
    W8(kInAir, s.onGround ? 0x00 : 0x01);
    W8(kFacing, s.facingRight ? 0x40 : 0x00);
    W8(Ram::Level_Player_CurrentPowerUp, static_cast<uint8_t>(std::min<int>(s.powerUp, 2)));
    W8(Ram::Level_Player_DuckingFlag, (s.big && s.ducking) ? 0x01 : 0x00);
    // His blinking and his star, as SMB3's own timers (every frame: they are
    // his, not SMB3's to run down).
    W8(Ram::Level_Player_HurtTimer, s.invulnerable ? 0x02 : 0x00);
    if (s.star) {
        if (R8(Ram::Level_Player_StarPowerTimer) < 0x02) W8(Ram::Level_Player_StarPowerTimer, 0x02);
    } else if (guestPlayerStar_) {
        // His star ended, on his own game's clock. SMB3 brings the level's
        // music back when its timer reads $20 (CODE_20E2A0, not during a
        // P-switch): if it is still above, that is done here, as it would
        // be -- or the star music played on for good.
        if (R8(Ram::Level_Player_StarPowerTimer) > 0x20 && R8(Ram::Level_PSwitchTimer) == 0) {
            W8(Ram::Global_MusicCh1, R8(0x1062));
        }
        W8(Ram::Level_Player_StarPowerTimer, 0x00);
    }
    guestPlayerStar_ = s.star;
    guestPlayerX_ = s.x;
    guestPlayerY_ = s.y;
    guestPlayerFeet_ = s.y + 0x20;
    guestPlayerAirborne_ = !s.onGround;
    guestPlayerStepped_ = true;
    guestPlayerHits_ = {s.coins, s.bumped};
    GuestPlayerSounds(s);
    return true;
}

// ProxyPoint::Hurt: SMB3 has decided a touch hurts him (its own protections
// -- his blinking, his star, the freeze -- have passed). The damage is his
// own game's: a power level down, or death, which is SMB3's from here on.
bool Game::GuestPlayerHurt() {
    if (guestPlayer_ == nullptr || !guestPlayerStepped_) {
        return false;
    }
    const bool died = guestPlayer_->Hurt();
    GuestPlayerSounds(guestPlayer_->State());
    if (!died) {
        W8(Ram::Level_Player_HurtTimer, 0x02); // until his own blinking takes over
        return true;
    }
    guestPlayer_->SetPowerUp(0);
    W8(Ram::Level_Player_CurrentPowerUp, 0x00); // SMB3's death, not its power-down
    return false;
}

// What his collision did to SMB3's level: each coin and each block he
// bumped goes through CODE_23D4C9, SMB3's own "what the player touched",
// with its probe at the cell ($0C-$0F, the tile in $0603 and its page in
// $0608) as the head's probe (X = 1) of a player rising. Run after the
// player's frame, not inside it: a nested engine would share its stack.
void Game::GuestPlayerLevelHits() {
    const auto touch = [this](const Guest::Cell& c) {
        const uint8_t tile = GuestLevelTile(c.x + 8, c.y + 8);
        W8(0x0C, static_cast<uint8_t>(c.y >> 8));
        W8(0x0D, static_cast<uint8_t>(c.y));
        W8(0x0E, static_cast<uint8_t>(c.x >> 8));
        W8(0x0F, static_cast<uint8_t>(c.x));
        W8(0x0603 + kHeadProbe, tile);
        W8(0x0608 + kHeadProbe, static_cast<uint8_t>(tile >> 6));
        const uint8_t ySpeed = R8(Ram::Level_Player_YSpeed);
        W8(Ram::Level_Player_YSpeed, 0xFF); // rising: CODE_23D567's from-below entry
        RunLevelEngine(kCODE_23D4C9, tile, kHeadProbe, 0x00);
        W8(Ram::Level_Player_YSpeed, ySpeed);
        return tile;
    };
    for (const Guest::Cell& c : guestPlayerHits_.coins) {
        if (GuestLevelTile(c.x + 8, c.y + 8) == kTileCoin) touch(c);
    }
    for (const Guest::Cell& c : guestPlayerHits_.bumped) {
        if (GuestPlayerTileAt(c.x + 8, c.y + 8) == Guest::Tile::Block) touch(c);
    }
    guestPlayerHits_ = {};
}

// The level loop, after the sprite passes: what SMB3's sprites did to the
// proxy. A stomp's bounce (CODE_279A76 turned its Y speed up) is his own
// bounce; a platform standing it is his ride; a power-up SMB3 handed it
// ($0578, with its grow, flash or puff) is his own collect, by the pickup
// table (plan §8): a mushroom is the mushroom, anything better one step;
// a star is his star.
void Game::GuestPlayerAfterSprites() {
    if (guestPlayer_ == nullptr || !guestPlayerStepped_ || R8(Ram::Level_Player_DeathState) != 0) {
        return;
    }
    const uint8_t ySpeed = R8(Ram::Level_Player_YSpeed);
    if (ySpeed != guestPlayerYSpeed_ && (ySpeed & 0x80) != 0) {
        guestPlayer_->Bounce();
    }
    const int x = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
    const int y = static_cast<int16_t>(R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8));
    if (R8(kInAir) == 0 && (ySpeed & 0x80) == 0 && (guestPlayerAirborne_ || x != guestPlayerX_ || y != guestPlayerY_)) {
        guestPlayer_->Ride(x, y);
    }
    const uint8_t pending = R8(0x0578);
    if (pending != 0) {
        const int power = pending < 0x0F ? (pending & 0x0F) - 1 : 0;
        if (power >= 1) {
            guestPlayer_->Give(power == 1 ? Guest::Item::Mushroom : Guest::Item::FireFlower);
        }
        // SMB3's own change and its animation: none of it for him.
        W8(0x0578, 0x00);
        W8(Ram::Level_Player_SizeChangeAnimationTimer, 0x00);
        W8(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer, 0x00);
        W8(Ram::Level_Player_SmokePuffAnimationTimer, 0x00);
        W8(Ram::Level_Player_IsTanookiStatueTimer, 0x00);
    }
    if (R8(Ram::Level_Player_StarPowerTimer) > 0x02 && !guestPlayerStar_) {
        guestPlayer_->Give(Guest::Item::Star);
        guestPlayerStar_ = true;
    }
    GuestPlayerAttacks();
    GuestPlayerCarry();
    GuestPlayerThrownStep();
    GuestPlayerRideStep();
    GuestPlayerSounds(guestPlayer_->State());
}

// ProxyPoint::Untouchable, at CODE_27997B (the player's contact with the
// sprite in $9B): what he holds or threw never touches him.
bool Game::GuestPlayerUntouchable() {
    const int slot = R8(0x9B);
    return guestPlayer_ != nullptr && (slot == guestCarrySlot_ || slot == guestThrownSlot_);
}

// The held enemy in his hands, its own motion stopped: before the sprite
// passes, so it is drawn there, and after them, over what its routine did.
void Game::GuestPlayerHold() {
    if (guestCarrySlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint32_t>(guestCarrySlot_);
    const Guest::Cell at = guestPlayer_->CarryPosition();
    W8(Ram::Level_NorSpr_XPosLo + slot, static_cast<uint8_t>(at.x));
    W8(Ram::Level_NorSpr_XPosHi + slot, static_cast<uint8_t>(at.x >> 8));
    W8(Ram::Level_NorSpr_YPosLo + slot, static_cast<uint8_t>(at.y));
    W8(Ram::Level_NorSpr_YPosHi + slot, static_cast<uint8_t>(at.y >> 8));
    W8(Ram::Level_NorSpr_XSpeed + slot, 0x00);
    W8(Ram::Level_NorSpr_YSpeed + slot, 0x00);
}

// Held until he throws it (his game's throw, at its speeds), or dropped
// when he can no longer hold it (hurt, a pipe) or it is gone.
void Game::GuestPlayerCarry() {
    if (guestCarrySlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint32_t>(guestCarrySlot_);
    const Guest::PlayerState s = guestPlayer_->State();
    const bool held = R8(Ram::Level_NorSpr_CurrentStatus + slot) == 0x02;
    if (!held || !s.wantsCarry) {
        guestCarrySlot_ = -1;
        if (held && s.threw) {
            guestThrownSlot_ = static_cast<int>(slot);
            guestThrownX_ = (R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8)) << 4;
            guestThrownY_ = (R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8)) << 4;
            guestThrownSpeed_ = s.throwXSpeed;
            guestThrownYSpeed_ = s.throwYSpeed;
        } else {
            guestPlayer_->SetCarrying(false);
        }
        return;
    }
    GuestPlayerHold();
}

// CODE_27A615, SMB3's knock-over (a kicked shell's, the tail's), on `slot`
// with the 16x16 box of `by` -- SMB3 decides what shrugs it off
// (DATA_21B1AF's $80).
void Game::GuestKnockOver(uint8_t slot, uint8_t by) {
    const int levelCameraY = R8(0x0543) | (R8(0x0542) << 8);
    const int cameraX = R8(0x0210) | (R8(0x12) << 8);
    const int bx = R8(Ram::Level_NorSpr_XPosLo + by) | (R8(Ram::Level_NorSpr_XPosHi + by) << 8);
    const int byy = R8(Ram::Level_NorSpr_YPosLo + by) | (R8(Ram::Level_NorSpr_YPosHi + by) << 8);
    W8(0x02, static_cast<uint8_t>(bx - cameraX));
    W8(0x03, 0x10);
    W8(0x06, static_cast<uint8_t>(byy - levelCameraY));
    W8(0x07, 0x10);
    RunLevelEngine(0x27A614, 0x00, slot, 0x00);
}

// What he threw flies at his throw's speeds, falling (SMB2U's sprite
// gravity, 4/16 a frame to 3.9 pixels) onto the ground and sliding along it,
// over SMB3's own motion (its routine still runs; this puts it back). The
// first enemy it meets is knocked over, and so is it; so is it at a wall or
// off the screen.
void Game::GuestPlayerThrownStep() {
    if (guestThrownSlot_ < 0) {
        return;
    }
    const auto thrown = static_cast<uint8_t>(guestThrownSlot_);
    if (R8(Ram::Level_NorSpr_CurrentStatus + thrown) != 0x02) {
        guestThrownSlot_ = -1;
        return;
    }
    guestThrownX_ += guestThrownSpeed_;
    guestThrownYSpeed_ = std::min(guestThrownYSpeed_ + 0x04, 0x3E);
    guestThrownY_ += guestThrownYSpeed_;
    const int x = guestThrownX_ >> 4;
    int y = guestThrownY_ >> 4;
    const auto solidAt = [this](int px, int py) {
        const Guest::Tile t = GuestTileAt(px, py);
        return t == Guest::Tile::Solid || t == Guest::Tile::Block || t == Guest::Tile::Top;
    };
    if (guestThrownYSpeed_ > 0 && solidAt(x + 0x08, y + 0x10)) { // landed: on the cell's top
        y = ((y + 0x10) & ~0x0F) - 0x10;
        guestThrownY_ = y << 4;
        guestThrownYSpeed_ = 0;
    }
    W8(Ram::Level_NorSpr_XPosLo + thrown, static_cast<uint8_t>(x));
    W8(Ram::Level_NorSpr_XPosHi + thrown, static_cast<uint8_t>(x >> 8));
    W8(Ram::Level_NorSpr_YPosLo + thrown, static_cast<uint8_t>(y));
    W8(Ram::Level_NorSpr_YPosHi + thrown, static_cast<uint8_t>(y >> 8));
    W8(Ram::Level_NorSpr_XSpeed + thrown, 0x00);
    W8(Ram::Level_NorSpr_YSpeed + thrown, 0x00);
    const int cameraX = R8(0x0210) | (R8(0x12) << 8);
    const int cameraY = R8(0x0543) | (R8(0x0542) << 8);
    const bool wall = guestThrownYSpeed_ == 0 && solidAt(x + (guestThrownSpeed_ < 0 ? 0 : 0x0F), y + 0x08) &&
                      GuestTileAt(x + (guestThrownSpeed_ < 0 ? 0 : 0x0F), y + 0x08) != Guest::Tile::Top;
    // It goes the way SMB3's contact knocks a sprite out (CODE_27997B:
    // status 6, a hop, falling off the screen).
    const auto knockItself = [&] {
        guestThrownSlot_ = -1;
        W8(Ram::Level_NorSpr_CurrentStatus + thrown, 0x06);
        W8(Ram::Level_NorSpr_YSpeed + thrown, 0xC0);
        W8(Ram::Level_NorSpr_XSpeed + thrown, 0x00);
    };
    if (wall || x < cameraX - 0x10 || x > cameraX + 0x110 || y > cameraY + 0x100) {
        knockItself();
        return;
    }
    for (uint8_t slot = 0; slot < 5; ++slot) {
        if (slot == thrown || R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0x02) continue;
        const int ex = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
        const int ey = R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8);
        if (x > ex + 0x0F || x + 0x0F < ex || y > ey + 0x0F || y + 0x0F < ey) continue;
        GuestKnockOver(slot, thrown);
        knockItself();
        return;
    }
}

// ProxyPoint::StandOn: SMB2's characters stand on the enemy in slot $9B
// instead of stomping it (their game's rule), riding it from here.
bool Game::GuestPlayerStandsOn() {
    if (guestPlayer_ == nullptr || !guestPlayerStepped_ || !guestPlayer_->State().ridesEnemies) {
        return false;
    }
    const uint8_t slot = R8(0x9B);
    if (IsBoss(R8(Ram::Level_NorSpr_SpriteID + slot)) || static_cast<int>(slot) == guestCarrySlot_) {
        return false;
    }
    if (guestRideSlot_ != slot) {
        guestRideSlot_ = slot;
        guestRideX_ = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
    }
    return true;
}

// After the sprite passes: on the enemy he rides -- his feet on its top,
// carried by what it moved -- while he is not rising, still over it and it
// is in its normal status. Else off it.
void Game::GuestPlayerRideStep() {
    if (guestRideSlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint32_t>(guestRideSlot_);
    const Guest::PlayerState s = guestPlayer_->State();
    const int ex = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
    const int top = R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8);
    const int x = s.x + (ex - guestRideX_);
    const int feet = s.y + 0x20;
    guestRideX_ = ex;
    if (R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0x02 || s.ySpeed < 0 || x + 0x0E < ex || x + 0x02 > ex + 0x10 ||
        feet < top - 0x08 || feet > top + 0x08) {
        guestRideSlot_ = -1;
        return;
    }
    // His grab button there lifts it (not a boss: IsBoss).
    if (s.wantsLift && guestCarrySlot_ < 0 && !IsBoss(R8(Ram::Level_NorSpr_SpriteID + slot))) {
        guestRideSlot_ = -1;
        guestCarrySlot_ = static_cast<int>(slot);
        guestPlayer_->SetCarrying(true);
        GuestPlayerHold();
        return;
    }
    const int y = top - 0x20;
    W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
    W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
    W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y));
    W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(y >> 8));
    W8(Ram::Level_Player_YSpeed, 0x00);
    W8(kInAir, 0x00);
    guestPlayer_->Ride(x, y);
    guestPlayerX_ = x;
    guestPlayerY_ = y;
}

// His fireballs against SMB3's enemies, as SMB3's own fireball hits them
// (CODE_27B890): staged in fireball slot 0, which SMB3's player never throws
// from while he plays (CODE_27B299), the sprite's DATA_21AE78 bits decide --
// passed through, its fireball hit points, or knocked off for points -- and
// it bursts on what it hits. Its X speed is the side a knocked sprite goes
// (CODE_27B939): away from him. (It was the tail's knock-over until
// 2026-10-20, which left 1-1's Goomba standing.)
void Game::GuestPlayerAttacks() {
    const Guest::PlayerState s = guestPlayer_->State();
    for (const Guest::Attack& a : s.attacks) {
        if (a.kind != Guest::Attack::Kind::Fireball && a.kind != Guest::Attack::Kind::Hammer) continue;
        const uint8_t state = a.kind == Guest::Attack::Kind::Hammer ? 0x02 : 0x01;
        const int x = std::max(a.x, 0), y = std::max(a.y, 0);
        W8(Ram::Level_FireSpr_XPosLo, static_cast<uint8_t>(x));
        W8(Ram::Level_FireSpr_XPosHi, static_cast<uint8_t>(x >> 8));
        W8(Ram::Level_FireSpr_YPosLo, static_cast<uint8_t>(y));
        W8(Ram::Level_FireSpr_YPosHi, static_cast<uint8_t>(y >> 8));
        W8(Ram::Level_FireSpr_XSpeed, x + a.width / 2 >= s.x + 8 ? 0x30 : 0xD0);
        W8(Ram::Level_FireSpr_YSpeed, 0x00);
        W8(Ram::Level_FireSpr_CurrentState, state);
        W8(0x9B, 0x00);
        RunLevelEngine(0x27B890, 0x00, 0x00, 0x00);
        const bool burst = R8(Ram::Level_FireSpr_CurrentState) != state;
        W8(Ram::Level_FireSpr_CurrentState, 0x00);
        if (burst) guestPlayer_->AttackUsed(a.id);
    }
}

void Game::GuestPlayerSounds(const Guest::PlayerState& s) {
    const uint32_t channels[3] = {Ram::Global_SoundCh1, Ram::Global_SoundCh2, Ram::Global_SoundCh3};
    for (int i = 0; i < 3; ++i) {
        if (s.sound[i] != 0 && R8(channels[i]) == 0) W8(channels[i], s.sound[i]);
    }
}

// ProxyPoint::AfterScroll: the screen's edge (CODE_23CFCA) or a platform's
// carry (CODE_27A93D) moved the proxy.
void Game::GuestPlayerAfterScroll() {
    const int x = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
    const int y = static_cast<int16_t>(R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8));
    if (y != guestPlayerY_) {
        guestPlayer_->Ride(x, y);
    } else if (x != guestPlayerX_) {
        guestPlayer_->PushX(x, R8(Ram::Level_Player_XSpeed) == 0);
    }
    guestPlayerX_ = x;
    guestPlayerY_ = y;
}

// Around the player's drawing: the OAM entries it writes are SMB3's player,
// hidden; he is drawn at the first one's rank.
void Game::GuestPlayerBeforeDraw() {
    for (uint32_t i = 0; i < guestOamBefore_.size(); ++i) guestOamBefore_[i] = R8(OAMBuffer::Base + i);
}

void Game::GuestPlayerAfterDraw() {
    guestPlayerOamFirst_ = 0xFF;
    for (uint32_t e = 0; e < 128; ++e) {
        bool changed = false;
        for (uint32_t b = 0; b < 4; ++b) changed = changed || R8(OAMBuffer::Base + e * 4 + b) != guestOamBefore_[e * 4 + b];
        if (!changed) continue;
        if (guestPlayerOamFirst_ == 0xFF) guestPlayerOamFirst_ = static_cast<uint8_t>(e);
        W8(OAMBuffer::Base + e * 4 + 1, 0xF0);
        W8(kOamSize + e, 0x00);
    }
}

// The level loop, after CODE_23BFA7: in a state SMB3 moves its player
// itself (the step never ran) he is put where it is; his power-up to his
// profile whenever it changes; he is shown.
void Game::GuestPlayerAfterFrame() {
    if (guestPlayer_ == nullptr) {
        return;
    }
    if (!guestPlayerStepped_) {
        using Pose = Guest::PlayerEngine::Pose;
        const int x = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
        const int y = static_cast<int16_t>(R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8));
        Guest::PlayerEngine::PlaceStyle style;
        if (R8(Ram::Level_Player_DeathState) != 0) {
            style.pose = Pose::Dying;
        } else if (R8(Ram::Level_Player_IsClimbingFlag) != 0) {
            style.pose = Pose::Climb;
        } else if (x != guestPlaceX_) {
            style.pose = Pose::Walk;
        }
        style.behind = R8(Ram::Level_Player_BehindLayer1Flag) != 0 || R8(0x0571) != 0;
        guestPlayerAtStart_ = false; // (placed here instead)
        guestPlaceX_ = x;
        guestPlayerX_ = x;
        guestPlayerY_ = y;
        guestPlayerFeet_ = y + 0x20;
        guestPlayer_->Place(x, y, (R8(kFacing) & 0x40) != 0, GuestPlayerView(), style);
        // SMB3's death: small again.
        if (R8(Ram::Level_Player_DeathState) != 0 && guestPlayer_->PowerUp() != 0) {
            guestPlayer_->SetPowerUp(0);
        }
        // What he held is dropped (a pipe, a death: SMB3 moves him now).
        if (guestCarrySlot_ >= 0) {
            guestCarrySlot_ = -1;
            guestPlayer_->SetCarrying(false);
        }
    }
    if (guestPlayerStepped_) {
        GuestPlayerHold(); // (before the sprite passes: drawn in his hands)
        GuestPlayerLevelHits();
        // His own game's freeze (a size change, the flower's flash) holds
        // SMB3's sprites as its own do ($9C, which CODE_23BFA7 has just set).
        if (guestPlayer_->State().freezesWorld) W8(0x9C, 0x01);
    }
    const auto character = static_cast<Randomizer::Character>(GuestPlayerWho());
    if (const uint8_t now = guestPlayer_->PowerUp(); now != guestPlayerReported_) {
        guestPlayerReported_ = now;
        guestPlayerReports_.push_back({Randomizer::CharacterGame(character), Randomizer::CharacterIndex(character), now});
    }
    guestDirector_->ShowPlayer(guestPlayer_);
}

// The level is over (or not in one): he is not shown.
void Game::GuestPlayerHide() {
    if (guestDirector_ != nullptr) {
        guestDirector_->ShowPlayer(nullptr);
    }
}

} // namespace Games::SMB3
