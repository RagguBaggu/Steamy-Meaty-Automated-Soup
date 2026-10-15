// SMB2U as the host of a guest player (Games/Guest/Player.h, R6.3): another
// game's character plays SMB2's level as himself. Not in the cartridge:
// nothing here runs unless Options::guestPlayer names a character, which
// only the app and the checks set.
//
// SMB2U's player becomes the proxy. In the normal state (Player_CODE_128008
// with state 0, the player neither locked nor hidden) his step replaces the
// player's frame, and the proxy takes his position, speeds, facing, whether
// he is in the air or ducking, his size (two hearts or one) and his blinking
// and star -- so the scroll follows him and the sprites see him. Then
// SMB2U's own tile collision runs on the proxy for its triggers alone (a
// door, a vase, a vine grabbed with Up, spikes, a cherry): when one fires,
// SMB2U carries him from there; when none does, what it did to the proxy's
// position and speeds is put back. The screen's edges hold him as they hold
// SMB2U's player (CheckIfPlayerIsTouchingTheScreenEdge's $08/$E8). In every
// other state SMB2U moves its player and he is put where it is.
//
// What SMB2U's sprites do to the proxy after his step: DamagePlayer is his
// own damage (a death is SMB2U's); standing on one is his ride; his own
// attacks knock SMB2U's enemies dead; an item's heart or container is one
// step of his own power-up, a star his star (the pickup table, plan §8).
//
// His hands are SMB2U's (AP2 2b, the user's call of 2026-10-08: other games'
// characters must be able to finish SMB2U's levels -- keys, Birdo's eggs,
// Mouser's bombs, Wart's vegetables). Its run button, Y (and X, folded in as
// its own frame folds it), reaches SMB2U's own code: its collision on the
// proxy pulls grass, digs sand and lifts a mushroom block or POW
// (CODE_12877B), and its sprites lift what he stands on (CODE_12E169) --
// each into SMB2U's pick-up state, which carries him as any of its states
// does. While he carries something, SMB2U's own throw (CODE_128468) throws
// it, and the locked door opens to the key he holds. This reverses R6.3's
// "other games' characters do not carry SMB2U's enemies".
//
// SMB2U's player is not drawn (its OAM entries $20-$23 stay hidden); he is
// drawn instead, at $20's rank.

#include "Games/SMB2U/Game.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>

#include "Core/Bus.h"
#include "Games/Guest/Player.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Randomizer/Characters.h"

namespace Games::SMB2U {

namespace {

constexpr uint8_t kPlayerOam = 0x20;        // SMB2U_DrawPlayerSprite's first entry
constexpr uint32_t kHitboxX = 0x1100, kHitboxY = 0x1114, kHitboxWidth = 0x1128, kHitboxHeight = 0x113C;
constexpr uint32_t kSlotHitboxEntry = 0x0489;
constexpr uint32_t kCollisionBits = 0x005B; // NorSpr's $5A, +1: $20 is CODE_12E169's "stood on"
// What SMB2U's collision may move on the proxy when no trigger fires.
constexpr uint32_t kProbeRestored[] = {Ram::Player_XPosLo, Ram::Player_XPosHi, Ram::Player_YPosLo, Ram::Player_YPosHi,
                                       Ram::Player_XSpeed, Ram::Player_YSpeed, Ram::Player_InAirFlag,
                                       Ram::Player_XSpeedOffset, Ram::Player_YSpeedOffset, Ram::Player_SubXPos,
                                       Ram::Player_SubYPos, Ram::Player_DuckingFlag, Ram::Player_BasePose};

} // namespace

Guest::PlayerEngine* Game::GuestPlayerAcquire() {
    const int8_t who = GuestPlayerWho();
    if (who < 0 || guestDirector_ == nullptr || guestMode_) {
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

// His band: SMB2U's own solidity (GuestTileAt: class 2 a wall, class 1 a
// floor). A floor only its top stops (a platform, a log, a cloud) is ground
// under his feet and nothing above them, so he jumps up through it as
// SMB2U's player does. SMB2U's vines are nothing to him: Up there, SMB2U's
// own collision grabs one (the triggers) and its climbing carries him.
Guest::Tile Game::GuestPlayerTileAt(int x, int y) const {
    // Quicksand: $92 and $93, in worlds 2 and 6 only (CODE_128596 calls
    // CODE_129A0E there); a floor to nothing else.
    if (const uint8_t world = R8(Ram::Level_CurrentWorld); world == 0x01 || world == 0x05) {
        if (const uint8_t tile = GuestLevelTile(x, y); tile == 0x92 || tile == 0x93) {
            return Guest::Tile::Quicksand;
        }
    }
    const Guest::Tile t = GuestTileAt(x, y);
    if (t == Guest::Tile::Top && (y & ~0x0F) < guestPlayerFeet_ - 4) {
        return Guest::Tile::Empty;
    }
    return t;
}

Guest::PlayerHostView Game::GuestPlayerView() const {
    Guest::PlayerHostView v;
    v.host = Guest::kSmb2u;
    v.cameraX = R8(Ram::Global_CameraXPosLo) | (R8(Ram::Global_CameraXPosHi) << 8);
    v.cameraY = R8(Ram::Global_CameraYPosLo) | (R8(Ram::Global_CameraYPosHi) << 8);
    v.tileAt = [this](int x, int y) { return GuestPlayerTileAt(x, y); };
    // CODE_128620's floor tiles: ice ($26, its $0C) and the conveyors ($60
    // left, $61 right: DATA_119B9A's $F0/$10, its $0A), on any floor.
    v.surfaceAt = [this](int x, int y) {
        const Guest::Tile t = GuestTileAt(x, y);
        if (t != Guest::Tile::Solid && t != Guest::Tile::Top) return Guest::Surface::Plain;
        switch (GuestLevelTile(x, y)) {
            case 0x26: return Guest::Surface::Ice;
            case 0x60: return Guest::Surface::ConveyorLeft;
            case 0x61: return Guest::Surface::ConveyorRight;
            default: return Guest::Surface::Plain;
        }
    };
    // SMB2U_PollJoypadInputs' bytes, before SMB2U_CombineButtonInputs (which
    // only its own player's frame runs).
    v.padHi = R8(Ram::Global_ControllerHold1);
    v.padLo = R8(Ram::Global_ControllerHold2);
    v.oamOrder = kPlayerOam;
    return v;
}

// Player_CODE_128008, first: in the normal state, his frame instead.
bool Game::GuestPlayerHostFrame() {
    guestPlayer_ = GuestPlayerAcquire();
    guestPlayerStepped_ = false;
    guestFreezesWorld_ = false;
    guestHandsTied_ = false;
    if (guestPlayer_ == nullptr || R8(Ram::Player_CurrentState) != 0x00 || R8(Ram::Player_HideAndFreezePlayerFlag) != 0 ||
        R8(Ram::Player_PlayerLocked) != 0) {
        return false;
    }
    const Regs saved = cpu_;
    Guest::PlayerHostView view = GuestPlayerView();
    // SMB2U put its player somewhere new while no player code ran (a vase's
    // room, subspace, the way back out): he starts from there.
    const int px = R8(Ram::Player_XPosLo) | (R8(Ram::Player_XPosHi) << 8);
    const int py = static_cast<int16_t>(R8(Ram::Player_YPosLo) | (R8(Ram::Player_YPosHi) << 8));
    if (std::abs(px - guestPlayerX_) > 0x30 || std::abs(py - guestPlayerY_) > 0x30) {
        guestPlayer_->Place(px, py, R8(Ram::Player_FacingDirection) != 0, view);
    }
    // On the magic carpet he stands, as SMB2U's player does (CODE_12829B
    // skips its walk and its duck): the d-pad steers the carpet, which
    // carries him (GuestPlayerRideStep). His step keeps his facing and a
    // jump, which lets go of it.
    const bool onCarpet = R8(Ram::Player_RidingMagicCarpetFlag) != 0;
    const int carpetX = guestPlayer_->State().x;
    // What SMB2U's hands hold, for his own carrying poses (SMB3's; SMB1's
    // have none).
    const bool carrying = R8(Ram::Player_CarryingSomethingFlag) != 0;
    guestPlayer_->SetCarrying(carrying);
    if (onCarpet) view.padHi = static_cast<uint8_t>(view.padHi & ~(Joy::DPadD >> 8));
    guestPlayer_->Step(view);
    if (onCarpet) guestPlayer_->PushX(carpetX, true);
    Guest::PlayerState s = guestPlayer_->State();
    guestFreezesWorld_ = s.freezesWorld;
    guestHandsTied_ = !s.canHold;
    // The screen's edges (CheckIfPlayerIsTouchingTheScreenEdge): on-screen X
    // $08 to $E7 on a horizontal level.
    if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        const int sx = s.x - view.cameraX;
        if (sx < 0x08 || sx >= 0xE8) {
            guestPlayer_->PushX(view.cameraX + (sx < 0x08 ? 0x08 : 0xE7), true);
            s = guestPlayer_->State();
        }
    } else if (s.x < 0 || s.x > 0xFF) {
        // A vertical area wraps around across, as SMB2U's player's one-byte
        // X does: off one side, in at the other.
        guestPlayer_->PushX(s.x & 0xFF, false);
        s = guestPlayer_->State();
    }
    GuestPlayerWriteProxy(s);
    // His hands: the run button as SMB2U's own frame folds it, and the throw
    // of what he carries (CODE_128272 runs it before the collision).
    GuestPlayerCombineButtons();
    if (guestHandsTied_) {
        W8(Ram::Global_ControllerPress1, static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) & ~0x40));
        W8(Ram::Global_ControllerHold1, static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) & ~0x40));
    }
    if (carrying) {
        GuestPlayerThrow_CODE_128468();
        if (R8(Ram::Player_CarryingSomethingFlag) == 0) guestPlayer_->KickPose(); // (his own game's throw, SMB3's kick)
    }
    // SMB2U's own collision on the proxy, for its triggers -- and his hands.
    uint8_t saved2[std::size(kProbeRestored)];
    for (size_t i = 0; i < std::size(kProbeRestored); ++i) saved2[i] = R8(kProbeRestored[i]);
    const uint8_t hp = R8(Ram::Player_CurrentHP), door = R8(Ram::Player_DoorTypeBeingEntered),
                  vase = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag), exit = R8(Ram::Level_ExitLevelAction),
                  teleport = R8(Ram::Player_TeleportFlag);
    // Down on the ground is SMB2U's duck, which a vase asks for: to the
    // probe he is ducking then, whether his own game lets him or not (small
    // SMB1 Mario cannot). The flag is put back unless the vase takes him.
    if (s.onGround && (R8(Ram::Global_ControllerHold1) & (Joy::DPadD >> 8)) != 0) W8(Ram::Player_DuckingFlag, 0x01);
    GuestPlayerCollision_CODE_128565();
    const bool hurt = R8(Ram::Player_CurrentHP) < hp;
    // Quicksand swallowing the proxy (CODE_129A0E's kill, a cell sunk): what
    // quicksand does to him is his own game's -- SMB3's sinks him until he
    // drops out of the level, SMB1's is a floor (GuestPlayerTileAt) -- so
    // not this death.
    if (!hurt && R8(Ram::Player_CurrentState) == Def::PlayerState07_Dead && R8(Ram::Player_InQuicksandDepth) != 0) {
        W8(Ram::Player_CurrentState, 0x00);
        W8(Ram::Global_MusicCh1, 0x00);
    }
    const bool fired = R8(Ram::Player_CurrentState) != 0x00 || R8(Ram::Player_DoorTypeBeingEntered) != door ||
                       R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != vase || R8(Ram::Level_ExitLevelAction) != exit ||
                       R8(Ram::Player_TeleportFlag) != teleport || R8(Ram::Player_PlayerLocked) != 0;
    if (hurt) {
        // Spikes (CODE_129A52 on the proxy): his own damage; its death is
        // SMB2U's, which the proxy's state already says.
        const bool died = guestPlayer_->Hurt();
        GuestPlayerSounds(guestPlayer_->State());
        if (!died && R8(Ram::Player_CurrentState) == Def::PlayerState07_Dead) {
            W8(Ram::Player_CurrentState, 0x00);
            W8(Ram::Global_MusicCh1, 0x00);
        }
    }
    if (!fired || (hurt && R8(Ram::Player_CurrentState) == 0x00)) {
        for (size_t i = 0; i < std::size(kProbeRestored); ++i) W8(kProbeRestored[i], saved2[i]);
    }
    guestPlayerStepped_ = true;
    guestPlayerAirborne_ = !s.onGround;
    cpu_ = saved;
    // A trigger that took him (a vine, a vase, a pipe): from this frame he
    // is where SMB2U's player is, in his pose for its state.
    if (fired && R8(Ram::Player_CurrentState) != 0x00) {
        guestPlayerStepped_ = false;
        GuestPlayerHostPlace();
    }
    return true;
}

void Game::GuestPlayerWriteProxy(const Guest::PlayerState& s) {
    W8(Ram::Player_XPosLo, static_cast<uint8_t>(s.x));
    W8(Ram::Player_XPosHi, static_cast<uint8_t>(s.x >> 8));
    W8(Ram::Player_YPosLo, static_cast<uint8_t>(s.y));
    W8(Ram::Player_YPosHi, static_cast<uint8_t>(s.y >> 8));
    W8(Ram::Player_XSpeed, static_cast<uint8_t>(std::clamp(s.xSpeed, -0x80, 0x7F)));
    W8(Ram::Player_YSpeed, static_cast<uint8_t>(std::clamp(s.ySpeed, -0x80, 0x7F)));
    W8(Ram::Player_InAirFlag, s.onGround ? 0x00 : 0x01);
    W8(Ram::Player_FacingDirection, s.facingRight ? 0x01 : 0x00);
    W8(Ram::Player_DuckingFlag, s.ducking ? 0x01 : 0x00);
    // His size as SMB2U's hearts: two for big, one for small.
    W8(Ram::Player_CurrentHP, s.big ? 0x1F : 0x0F);
    W8(0x06C2, s.big ? 0x00 : 0x01);
    // His blinking and his star, as SMB2U's own timers (every frame: his).
    W8(Ram::Player_HurtTimer, s.invulnerable ? 0x02 : 0x00);
    if (s.star) {
        if (R8(Ram::Player_StarPowerTimer) < 0x02) W8(Ram::Player_StarPowerTimer, 0x02);
    } else if (guestPlayerStar_) {
        // His star ended, on his own game's clock. SMB2U brings the level's
        // music back only as its timer steps down from 8 (CODE_14DF9F): if
        // it has not got there yet, that is done here, as it would be --
        // or the star music played on for good.
        if (R8(Ram::Player_StarPowerTimer) >= 0x08 && R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) == 0) {
            W8(0x0547, R8(0x0546));
            W8(Ram::Global_MusicCh1, R8(0x0546));
        }
        W8(Ram::Player_StarPowerTimer, 0x00);
    }
    guestPlayerStar_ = s.star;
    guestPlayerX_ = s.x;
    guestPlayerY_ = s.y;
    guestPlayerFeet_ = s.y + 0x20;
    guestPlayerHP_ = R8(Ram::Player_CurrentHP);
    guestPlayerUpgrades_ = R8(Ram::Player_NumberOfHealthUpgrades);
    guestPlayerStarTimer_ = R8(Ram::Player_StarPowerTimer);
    GuestPlayerSounds(s);
}

void Game::GuestPlayerSounds(const Guest::PlayerState& s) {
    const uint32_t ports[3] = {Ram::Global_SoundCh1, Ram::Global_SoundCh2, Ram::Global_SoundCh3};
    for (int i = 0; i < 3; ++i) {
        if (s.sound[i] != 0 && R8(ports[i]) == 0) W8(ports[i], s.sound[i]);
    }
}

// Player_CODE_128008, after SMB2U's own player: in a state it moves its
// player itself, he is put where it is, in his pose for that state.
void Game::GuestPlayerHostPlace() {
    if (guestPlayer_ == nullptr || guestPlayerStepped_) {
        return;
    }
    using Pose = Guest::PlayerEngine::Pose;
    const int x = R8(Ram::Player_XPosLo) | (R8(Ram::Player_XPosHi) << 8);
    const int y = static_cast<int16_t>(R8(Ram::Player_YPosLo) | (R8(Ram::Player_YPosHi) << 8));
    const uint8_t state = R8(Ram::Player_CurrentState);
    Guest::PlayerEngine::PlaceStyle style;
    if (state == Def::PlayerState07_Dead) {
        style.pose = Pose::Dying;
    } else if (state == Def::PlayerState01_Climbing || state == Def::PlayerState03_ClimbingScreenExit) {
        style.pose = Pose::Climb;
    } else if (x != guestPlaceX_) {
        style.pose = Pose::Walk;
    }
    style.behind = state == Def::PlayerState04_EnterVase || state == Def::PlayerState05_ExitVase ||
                   state == Def::PlayerState06_InHawkmouth;
    guestPlayer_->SetCarrying(R8(Ram::Player_CarryingSomethingFlag) != 0);
    guestPlaceX_ = x;
    guestPlayerX_ = x;
    guestPlayerY_ = y;
    guestPlayerFeet_ = y + 0x20;
    const Regs saved = cpu_;
    guestPlayer_->Place(x, y, R8(Ram::Player_FacingDirection) != 0, GuestPlayerView(), style);
    // SMB2U's death: small again.
    if (state == Def::PlayerState07_Dead && guestPlayer_->PowerUp() != 0) guestPlayer_->SetPowerUp(0);
    cpu_ = saved;
}

// ProcessCarriedSprite: an SMB3 character holds what SMB2U's hands carry
// where SMB3 holds a carried sprite (his engine's CarryPosition, CODE_279671:
// in front of him by his facing, at his hands), not above the head of
// SMB2U's 32-pixel player. SMB1's and The Lost Levels' characters carry
// nothing in their own games, so theirs stays where SMB2U puts it.
bool Game::GuestCarrySpot(int& x, int& y) const {
    if (guestPlayer_ == nullptr || GuestPlayerWho() < 0 ||
        Randomizer::CharacterGame(static_cast<Randomizer::Character>(GuestPlayerWho())) != Guest::kSmb3) {
        return false;
    }
    const Guest::Cell at = guestPlayer_->CarryPosition();
    x = at.x;
    y = at.y;
    return true;
}

// SMB2U_DamagePlayer: his own damage. A death is SMB2U's (the proxy at one
// heart, its own path takes it).
bool Game::GuestPlayerHostHurt() {
    if (guestPlayer_ == nullptr || !guestPlayerStepped_) {
        return false;
    }
    if (R8(Ram::Player_HurtTimer) != 0) return true;
    const bool died = guestPlayer_->Hurt();
    GuestPlayerSounds(guestPlayer_->State());
    if (!died) {
        W8(Ram::Player_HurtTimer, 0x02);
        return true;
    }
    guestPlayer_->SetPowerUp(0);
    W8(Ram::Player_CurrentHP, 0x0F); // one heart: SMB2U's own hit kills
    return false;
}

// SMB2U_DrawPlayerSprite: he is drawn instead.
bool Game::GuestPlayerHostHides() {
    if (guestPlayer_ == nullptr) {
        return false;
    }
    for (uint32_t e = kPlayerOam; e < kPlayerOam + 4u; ++e) W8(0x0800 + e * 4 + 1, 0xF0);
    return true;
}

// R6.5: SMB2U's hearts are its own player's, which a guest player is not --
// his damage is his own game's, and his gauge his engine's to draw. The
// counter's entries (0 up, CODE_13FB47) are hidden; the rest of
// SMB2U_DrawHealthCounter (the hurt flash, the POW's shake) still runs.
void Game::GuestPlayerHostHidesHearts() {
    if (guestPlayer_ == nullptr) return;
    for (uint32_t e = 0; e < 4u; ++e) W8(0x0800 + e * 4 + 1, 0xF0);
}

// The level loop, after the frame: what SMB2U's sprites did to the proxy,
// his attacks on them, his profile, and his drawing.
void Game::GuestPlayerHostAfterFrame() {
    if (guestPlayer_ == nullptr) {
        if (guestDirector_ != nullptr && guestShown_) {
            guestDirector_->ShowPlayer(nullptr);
            guestShown_ = false;
        }
        return;
    }
    const Regs saved = cpu_;
    if (guestPlayerStepped_ && R8(Ram::Player_CurrentState) == 0x00) {
        // Standing on a sprite: CODE_12E169 marks it ($20 in its collision
        // bits); SMB2U's own player code keeps its rider on top, and his
        // does not, so this does. The mark stays: the sprite's own routine
        // reads it next frame, before its collision clears and remakes it
        // (CheckForSpriteToSpriteCollision) -- the magic carpet steers only
        // while it is set.
        for (uint8_t slot = 0; slot < 9; ++slot) {
            if ((R8(kCollisionBits + slot) & 0x20) == 0) continue;
            if (guestRideSlot_ != slot) {
                guestRideSlot_ = slot;
                guestRideX_ = R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8);
            }
        }
        GuestPlayerRideStep();
        // An item: a heart container or a heart is one step of his own; a
        // star his star.
        if (R8(Ram::Player_NumberOfHealthUpgrades) > guestPlayerUpgrades_ || R8(Ram::Player_CurrentHP) > guestPlayerHP_) {
            guestPlayer_->Give(Guest::Item::FireFlower);
        }
        if (R8(Ram::Player_StarPowerTimer) > guestPlayerStarTimer_ && R8(Ram::Player_StarPowerTimer) > 0x02) {
            guestPlayer_->Give(Guest::Item::Star);
        }
        W8(Ram::Player_NumberOfHealthUpgrades, guestPlayerUpgrades_);
        GuestPlayerAttacks();
        GuestPlayerSounds(guestPlayer_->State());
    }
    const auto character = static_cast<Randomizer::Character>(GuestPlayerWho());
    if (const uint8_t now = guestPlayer_->PowerUp(); now != guestPlayerReported_) {
        guestPlayerReported_ = now;
        guestPlayerReports_.push_back({Randomizer::CharacterGame(character), Randomizer::CharacterIndex(character), now});
    }
    // SMB2U's vertical camera moves after his step, and on through frames
    // with its player locked and no step at all (CODE_14E754): he is drawn
    // where he is against it, as SMB2U draws its own player (CODE_14E0A8),
    // not left on the screen until the move ends.
    guestPlayer_->FollowCamera(GuestPlayerView());
    const bool shown = R8(Ram::Player_HideAndFreezePlayerFlag) == 0;
    guestDirector_->ShowPlayer(shown ? guestPlayer_ : nullptr, R8(Ram::Level_IsHorizontalLevelFlag) == 0);
    guestShown_ = shown;
    cpu_ = saved;
}

// On the sprite he rides: his feet on its box's top, carried by what it
// moved, while he is not rising, still over it and it is alive.
void Game::GuestPlayerRideStep() {
    if (guestRideSlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint32_t>(guestRideSlot_);
    const Guest::PlayerState s = guestPlayer_->State();
    const uint8_t entry = R8(kSlotHitboxEntry + slot);
    const int sx = R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8);
    const int left = sx + static_cast<int8_t>(R8(kHitboxX + entry)), right = left + R8(kHitboxWidth + entry);
    const int top = static_cast<int16_t>(R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8)) +
                    static_cast<int8_t>(R8(kHitboxY + entry));
    // The magic carpet he rides (Player_RidingMagicCarpetFlag) puts itself
    // under him before it moves -- its X his less 8 -- and him $1A above its
    // Y (MagicCarpet_Status01): he goes where it went, or its snap to him
    // would carry him a second time.
    const bool carpet = R8(Ram::NorSpr_SpriteID + slot) == Def::SpriteID_NorSpr41_MagicCarpet &&
                        R8(Ram::Player_RidingMagicCarpetFlag) != 0;
    const int sy = static_cast<int16_t>(R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8));
    const int x = carpet ? sx + 0x08 : s.x + (sx - guestRideX_);
    const int feet = s.y + 0x20;
    guestRideX_ = sx;
    if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || s.ySpeed < 0 ||
        (!carpet && (x + 0x0E < left || x + 0x02 > right || feet < top - 0x08 || feet > top + 0x08))) {
        guestRideSlot_ = -1;
        return;
    }
    const int y = carpet ? sy - 0x1A : top - 0x20;
    W8(Ram::Player_XPosLo, static_cast<uint8_t>(x));
    W8(Ram::Player_XPosHi, static_cast<uint8_t>(x >> 8));
    W8(Ram::Player_YPosLo, static_cast<uint8_t>(y));
    W8(Ram::Player_YPosHi, static_cast<uint8_t>(y >> 8));
    W8(Ram::Player_YSpeed, 0x00);
    W8(Ram::Player_InAirFlag, 0x00);
    guestPlayer_->Ride(x, y);
    guestPlayerX_ = x;
    guestPlayerY_ = y;
}

// His fireballs, hammers and tail against SMB2U's enemies, by their boxes:
// hit as a thrown vegetable hits them (GuestCanHitSlot / GuestHitSlot) --
// a boss takes its hits, and a log, a POW, a potion or a vegetable is
// passed through.
void Game::GuestPlayerAttacks() {
    const Guest::PlayerState s = guestPlayer_->State();
    for (const Guest::Attack& a : s.attacks) {
        bool used = false;
        for (uint8_t slot = 0; slot < 9 && !used; ++slot) {
            if (!GuestCanHitSlot(slot)) continue;
            const uint8_t entry = R8(kSlotHitboxEntry + slot);
            const int left = (R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8)) +
                             static_cast<int8_t>(R8(kHitboxX + entry));
            const int top = static_cast<int16_t>(R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8)) +
                            static_cast<int8_t>(R8(kHitboxY + entry));
            if (a.x > left + R8(kHitboxWidth + entry) || a.x + a.width < left || a.y > top + R8(kHitboxHeight + entry) ||
                a.y + a.height < top) {
                continue;
            }
            GuestHitSlot(slot);
            used = true;
        }
        if (used) guestPlayer_->AttackUsed(a.id);
    }
}

} // namespace Games::SMB2U
