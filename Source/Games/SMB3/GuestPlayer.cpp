// SMB3's player as a guest in another game's level (Games/Guest/Player.h,
// docs/R6_GUEST_PLAYERS_PLAN.md). Not in the cartridge.
//
// A second SMB3 on a Soup::Bus of its own (the cartridge's ROM copied in),
// whose LevelEngine runs CODE_23BFA7 -- the player's whole frame: the
// controller remap, the power-up changes, the controls and physics, the
// P-meter, the tile collision, the pose and the drawing -- with the scroll
// (CODE_23CFCA) switched off (LevelEngine::guestPlayer). Around it, each
// frame, this file writes:
//  - the camera: X is the host's. Y is SMB3's own, following him (the host
//    has none that he needs): the band's row he is on less $70, never above
//    the band's top, so his on-screen Y never reaches CODE_23C261's pit line
//    ($C0) and Level_Player_IsAboveTopOfLevelFlag means what it means in
//    SMB3 -- above the level's top. A fall into a pit is the host's: its
//    proxy falls out of its level.
//  - the level: tileset 1's floor and wall thresholds and the band of
//    SMB3's 27-row level around the camera, filled from the host's terrain
//    as the guest enemy engine fills it (GuestEngine.cpp). The host's screen
//    top is band row 9, so he has nine rows of sky above it.
//  - the controllers, as SMB3_PollJoypadInputs writes them; the timer full,
//    so the time-out death never comes (the host's timer is the level's);
//    $B9 set, so CODE_23C0CD's first-frame placement never runs.
// The frame counter steps after his frame, as SMB3's VBlank steps it after
// the main loop.
//
// Drawing: CODE_20E237's OAM entries, converted to the host's screen, from
// a GuGFX bank holding the pose tiles the VBlank would upload (CODE_20F671:
// $0220-$022A to VRAM $6000, $022C-$0236 to $6100) and the player's palette
// row ($F0, which CODE_23C467 and the star cycle write) over SMB3's global
// sprite colours.

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/Guest/Player.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Games/SMB3/LevelEngine.h"
#include "Games/SMB3/SpriteHomes.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_218200 = 0x218200; // a horizontal level's layout rows per screen
constexpr uint32_t kDATA_21821E = 0x21821E; // and its $7E4000 flag rows
constexpr uint32_t kDATA_209607 = 0x209642; // the Map16 floor attributes per tileset, `dl`
constexpr uint8_t kGuestTileset = 0x01;     // the plains
constexpr int kLevelRows = 27;              // a horizontal level, $1B0 lines
constexpr int kScreenTopRow = 9;            // the host screen's top in the band
constexpr int kCameraFollow = 0x70;         // his on-screen Y under the camera that follows him
constexpr uint8_t kObsel = 0x03;            // Game.cpp's OBSEL mirror: 8x8/16x16, base $6000
constexpr uint32_t kPaletteRowF0 = 0x7E14E0; // SMB3_PaletteMirror[$F0], the player's
constexpr uint8_t kPlainsSpriteSetting = 0x01;  // 1-1's graphics setting ($1EBF), for his fireball's tiles
constexpr uint32_t kPoseVram = 0x6000;      // CODE_20F671's two rows of pose tiles, words
constexpr uint8_t kInAir = 0xA6;
constexpr uint8_t kDeathPose = 0x96;        // CODE_20EEE9's
constexpr uint8_t kItemSlot = 0x07;         // a normal sprite slot, for the collect routines
// Tileset 1's tiles for a host's coin and bumpable block: $40 is below page
// 1's floor threshold (walked through; CODE_23D4C9's coin), $60 above its
// wall threshold and in CODE_23D567's head-bump range ($60-$70, probe 1).
constexpr uint8_t kTileCoin = 0x40;
constexpr uint8_t kTileBlock = 0x60;
constexpr uint8_t kTileClimb = 0x85;        // CODE_23C704's climbable tile (below page 2's floor)
constexpr uint8_t kTileHidden = 0x03;       // below page 0's floor, in CODE_23D567's head-bump range ($03, probe 1)
constexpr uint8_t kTileQuicksand = 0x49;    // CODE_23DD34's quicksand (below page 1's floor: sunk into)
constexpr uint32_t kDATA_21E958 = 0x21E958; // the walking poses, power-up * 4 + frame (2 is standing)
// His P-meter (R6.5), as CODE_29E86A puts it in the status bar: six arrows
// (BG tiles $29E filled, $29F empty) and the P ($28C/$28D, lit $28E/$28F),
// 4bpp in the status bar's palette (CODE_29C82B's row 0). The host has no
// status bar for it, so they are drawn as sprites from their ROM bytes, in
// the gauge bank, along the bottom of the screen.
constexpr uint32_t kGaugeArrowFull = 0x35B3C0, kGaugeArrowEmpty = 0x35B3E0;
constexpr uint32_t kGaugeP = 0x35B180, kGaugePLit = 0x35B1C0; // two tiles each, left then right
constexpr uint32_t kStatusBarPalette = 0x3CA100;               // UnknownPaletteData01_Row00
constexpr uint16_t kGaugeTileArrowFull = 0, kGaugeTileArrowEmpty = 1, kGaugeTileP = 2, kGaugeTilePLit = 4;
constexpr int kGaugeX = 16, kGaugeY = 0xCE;                    // the screen's bottom-left, in OAM terms
constexpr uint8_t kGaugeAttr = 0x30;                           // priority 3, palette 0
constexpr uint32_t kDATA_21E9DE = 0x21E9DE; // the climbing pose per power-up
constexpr int kWalkFrameLength = 6;         // frames per step of a host-owned walk
constexpr uint8_t kSpring = 0xC8;           // the note block's bounce
constexpr uint8_t kPowerUpFrog = 0x04;
constexpr uint32_t kDATA_21AFC3 = 0x21AFC3; // a held sprite's X from him, by facing
constexpr uint8_t kSpringTall = 0x90;       // and its timed one
constexpr uint32_t kDATA_21B02D = 0x21B02D; // the tail's box, X from him, by facing
constexpr int kTailAttack = 2;

} // namespace

class GuestPlayer final : public Guest::PlayerEngine {
public:
    GuestPlayer(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character)
        : bus_(std::make_unique<Soup::Bus>()), ppu_(ppu), character_(character) {
        bus_->CopyRomFrom(hostBus);
        // The shell's settings his code reads from SRAM: the controller type
        // (CODE_23DF67) and the SMAS debug mode (CODE_23C33D, CODE_23C4FA).
        // Without SRAM those reads are open bus.
        bus_->AllocateSRAM(hostBus.SRAMSize());
        W8(Smas::SRAM_SMAS_Global_ControllerTypeX, hostBus.Read8(Smas::SRAM_SMAS_Global_ControllerTypeX));
        W8(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag, hostBus.Read8(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag));
        Initialize();
        vram_.assign(0x10000, 0x00);
        colors_.assign(0x100, 0x00);
        SpriteHomes::Globals([this](uint32_t a) { return R8(a); }, vram_.data(), colors_.data());
        // And a plains level's six regions (1-1's setting): his fireball's
        // tiles ($64-$67) are in the first, which the globals do not cover --
        // without it they drew blank. (His own machine's setting is never
        // set: it loads no level.)
        SpriteHomes::Overlay([this](uint32_t a) { return R8(a); }, kPlainsSpriteSetting, vram_.data(), colors_.data());
        // The P-meter's bank: its six tiles at OBJ tiles 0-5 (OBSEL $03's
        // base, $6000), the status bar's palette as OBJ row 0.
        gaugeVram_.assign(0x10000, 0x00);
        gaugeColors_.assign(0x100, 0x00);
        const uint32_t tiles[6] = {kGaugeArrowFull, kGaugeArrowEmpty, kGaugeP, kGaugeP + 0x20, kGaugePLit, kGaugePLit + 0x20};
        for (uint32_t t = 0; t < 6; ++t) {
            for (uint32_t b = 0; b < 0x20; ++b) gaugeVram_[0xC000 + t * 0x20 + b] = R8(tiles[t] + b);
        }
        for (uint32_t b = 0; b < 0x20; ++b) gaugeColors_[b] = R8(kStatusBarPalette + b);
    }

    void Begin(uint8_t powerUp, uint8_t frameCounter) override {
        W8(Ram::Level_Player_CurrentPowerUp, powerUp);
        W8(0x0747 + character_, powerUp);
        W8(Ram::Global_FrameCounter, frameCounter);
        Run(0x23C467); // the palette for the power-up
    }

    void Place(int x, int y, bool facingRight, const Guest::PlayerHostView& view, PlaceStyle style) override {
        const int oldTop = bandTop_;
        SetBand(view);
        if (bandTop_ != oldTop) ShiftBand(bandTop_ - oldTop);
        // Deaths are the host's: none of his own is left running.
        W8(Ram::Level_Player_DeathState, 0x00);
        // Nor his star's somersault: a host-owned state (a vine, a pipe, a
        // door) ends it, as landing does in SMB3 (CODE_279091) -- his own game
        // never climbs or enters a pipe mid-somersault (CODE_23DAF9 skips its
        // special tiles while it lasts). Left set, the somersault's frames
        // shifted him from side to side up a vine, and he fell from it still
        // spinning.
        W8(Ram::Level_Player_SomersaultJumpFlag, 0x00);
        const int movedY = y - bandTop_ - Y();
        SetX(x);
        SetY(y - bandTop_);
        W8(Ram::Level_Player_XSpeed, 0x00);
        W8(Ram::Level_Player_YSpeed, 0x00);
        if (style.pose != Pose::Climb) W8(Ram::Level_Player_FacingDirection, facingRight ? 0x40 : 0x00);
        // In the air: the host may put him anywhere (a room's drop-in), and
        // on the ground his own collision lands him on his next frame -- a
        // jump pressed then is not a jump from thin air.
        W8(kInAir, 0x01);
        dx_ = 0;
        sound_.fill(0);
        SetPose(style.pose, movedY != 0);
        SetCamera(view);
        ParkOam();
        Run(0x20E237);
        if (style.behind) {
            for (uint32_t e = 0; e < 128; ++e) {
                const uint32_t attr = OAMBuffer::Base + e * 4 + 3;
                W8(attr, static_cast<uint8_t>(R8(attr) & 0xCF)); // OBJ priority 0
            }
        }
    }

    bool Hurt() override {
        Run(0x27A4C6); // CODE_27A4C7: the power level down, or CODE_27A547's death
        TakeSounds();
        W8(Ram::Global_MusicCh1, 0x00);
        return R8(Ram::Level_Player_DeathState) != 0;
    }

    void Bounce() override {
        // CODE_279A76's: a stomped enemy turns his Y speed to $C0.
        W8(Ram::Level_Player_YSpeed, 0xC0);
        W8(kInAir, 0x01);
    }

    void Give(Guest::Item item) override {
        // His own collect routines, on a normal sprite slot nothing uses
        // (they give points through it and then free it).
        switch (item) {
            case Guest::Item::Mushroom: Run(0x288E94, kItemSlot); break;   // CODE_288E94
            case Guest::Item::FireFlower: Run(0x289058, kItemSlot); break; // CODE_289058
            case Guest::Item::Star:
                // The star's writes, as CODE_23BFA7's reserve star makes them.
                W8(Ram::Level_Player_StarPowerTimer, 0xE0);
                W8(0x02C7, 0x00);
                W8(0x02C6, 0x03);
                break;
        }
        TakeSounds();
        W8(Ram::Global_MusicCh1, 0x00);
    }

    void Spring(bool tall) override {
        // His own bouncy block's launch (CODE_288952's note block): $C8, and
        // $90 for the timed jump.
        W8(Ram::Level_Player_YSpeed, tall ? kSpringTall : kSpring);
        W8(kInAir, 0x01);
    }

    void SetCarrying(bool carrying) override { carrying_ = carrying; }

    Guest::Cell CarryPosition() const override {
        // CODE_279671: in front of him by DATA_21AFC3 (by facing), $0D below
        // his box's top ($0F when small).
        const bool right = (R8(Ram::Level_Player_FacingDirection) & 0x40) != 0;
        const int dx = static_cast<int8_t>(R8(kDATA_21AFC3 + (right ? 0u : 1u)));
        const int dy = R8(Ram::Level_Player_CurrentPowerUp) != 0 ? 0x0D : 0x0F;
        return {X() + dx, Y() + bandTop_ + dy};
    }

    void KickPose() override { W8(Ram::Level_Player_KickAnimationTimer, 0x0C); } // CODE_27960x's kick

    void Ride(int x, int y) override {
        SetX(x);
        SetY(y - bandTop_);
        W8(Ram::Level_Player_YSpeed, 0x00);
        W8(kInAir, 0x00);
    }

    void HitCeiling() override {
        // CODE_23D42D's answer to a solid tile over his head.
        if ((R8(Ram::Level_Player_YSpeed) & 0x80) != 0) W8(Ram::Level_Player_YSpeed, 0x01);
        W8(Ram::Level_Player_HitCeilingFlag, 0x01);
    }

    void Step(const Guest::PlayerHostView& view) override {
        const int oldTop = bandTop_;
        SetBand(view);
        if (bandTop_ != oldTop) {
            SetY(Y() - (bandTop_ - oldTop));
            ShiftBand(bandTop_ - oldTop);
        }
        SetCamera(view);
        FillTerrain(view);
        // A whole level underwater: every probe reads as water
        // (CODE_23C4BA's $0584 test).
        W8(0x0584, view.water ? 0xFF : 0x00);

        // SMB3_PollJoypadInputs, the one controller in both players' halves:
        // his player code reads its own (CODE_23DFDE and CODE_23DD8F index
        // them by the character, so Luigi's is P2's).
        const uint8_t press1 = static_cast<uint8_t>((view.padHi ^ lastHi_) & view.padHi);
        const uint8_t press2 = static_cast<uint8_t>((view.padLo ^ lastLo_) & view.padLo);
        lastHi_ = view.padHi;
        lastLo_ = view.padLo;
        for (uint32_t p = 0; p < 2; ++p) {
            W8(Ram::Global_ControllerHold2P1 + p, view.padLo);
            W8(Ram::Global_ControllerPress2P1 + p, press2);
            W8(Ram::Global_ControllerHold1P1 + p, view.padHi);
            W8(Ram::Global_ControllerPress1P1 + p, press1);
        }
        W8(Ram::Global_ControllerHold1, view.padHi);
        W8(Ram::Global_ControllerPress1, press1);

        // The level loop's own writes before CODE_23BFA7 (CODE_208EE6), and
        // what keeps the timer's deaths away.
        W8(0x0781, 0x00);
        W8(0x0780, 0x00);
        W8(Ram::Level_TimerHundreds, 0x09);
        W8(Ram::Level_TimerTens, 0x09);
        W8(Ram::Level_TimerOnes, 0x09);
        // What the held sprite's routine (CODE_279671) sets each frame for
        // the carrying poses, the host's object being the held one.
        W8(Ram::Level_Player_ShowCarryingAnimationFlag, carrying_ ? 0x01 : 0x00);
        W8(Ram::Level_Player_CarryingSomethingFlag, carrying_ ? 0x01 : 0x00);
        ParkOam();

        const int before = X();
        hits_ = {};
        Run(0x23BFA7);
        dx_ = X() - before;
        // The host's floor (R6.5): his band's plains have no ice or conveyor,
        // so what CODE_23DC98 and CODE_23DBF3 would have found under him is
        // put where they put it, for his next frame's physics to read (the
        // slippery tables; the push added around CODE_23DE53's move).
        if (R8(kInAir) == 0) {
            switch (Guest::SurfaceUnder(view, X(), Y() + bandTop_)) {
                case Guest::Surface::Ice: W8(Ram::Level_Player_OnSlipperyGroundFlag, 0x01); break;
                case Guest::Surface::ConveyorLeft: W8(0x0569, 0xF0); break;
                case Guest::Surface::ConveyorRight: W8(0x0569, 0x10); break;
                default: break;
            }
        }
        // CODE_279091, in the level loop's sprite pass (CODE_278FC1), which a
        // guest does not run: the star's somersault ends on landing, in water
        // or in quicksand. Without it the spin never ended, level to level.
        if (R8(Ram::Level_Player_SomersaultJumpFlag) != 0 &&
            ((R8(Ram::Level_Player_IsSwimmingFlag) | R8(Ram::Level_Player_InQuicksandFlag)) != 0 || R8(kInAir) == 0)) {
            W8(Ram::Level_Player_SomersaultJumpFlag, 0x00);
        }
        // His fireballs and hammers (the throw, the flight, the burst), his
        // skid dust and the rest of the extended sprites' pass the level loop
        // runs after the sprites -- drawn against the host's own camera, in
        // $0216/$0217 and $0543/$0542 both (the pass's routines draw against
        // one or the other: the burst and the dust against $0216, a fireball
        // in flight against $0543), so all of it is where the host shows it,
        // and Draw takes the entries it wrote as such (passEntry_). Against
        // his own following camera the burst and the dust were drawn as far
        // off as he is from it. The pass's one cull that matters, a
        // fireball's (CODE_27B52E: from $20 above to $C0 below), is against
        // the host's screen $20 lower, so SMB3's $C0 is the host's $E0 --
        // against his own camera a fireball on the ground ended as soon as he
        // jumped well above it.
        const int hostTop = hostCameraY_ - bandTop_;
        std::array<uint8_t, 128> yBefore{};
        for (uint32_t e = 0; e < 128; ++e) yBefore[e] = R8(OAMBuffer::Base + e * 4 + 1);
        const uint8_t camera0216 = R8(0x0216), camera0217 = R8(0x0217), camera0543 = R8(0x0543), camera0542 = R8(0x0542);
        W8(0x0216, static_cast<uint8_t>(hostTop));
        W8(0x0217, static_cast<uint8_t>(hostTop >> 8));
        W8(0x0543, static_cast<uint8_t>(hostTop));
        W8(0x0542, static_cast<uint8_t>(hostTop >> 8));
        Run(0x27B299, 0x00, hostTop + 0x20);
        W8(0x0216, camera0216);
        W8(0x0217, camera0217);
        W8(0x0543, camera0543);
        W8(0x0542, camera0542);
        passCameraY_ = hostCameraY_;
        for (uint32_t e = 0; e < 128; ++e) passEntry_[e] = R8(OAMBuffer::Base + e * 4 + 1) != yBefore[e];
        W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
        sound_.fill(0);
        TakeSounds();
        W8(Ram::Global_MusicCh1, 0x00);
    }

    void PushX(int x, bool stop) override {
        SetX(x);
        if (stop) W8(Ram::Level_Player_XSpeed, 0x00);
    }

    // Draw's offset is the host's camera against his band's; the band moves
    // with his next Step.
    void FollowCamera(const Guest::PlayerHostView& view) override { hostCameraY_ = view.cameraY; }

    void SetPowerUp(uint8_t powerUp) override {
        W8(Ram::Level_Player_CurrentPowerUp, powerUp);
        W8(0x0747 + character_, powerUp);
        Run(0x23C467);
    }

    Guest::PlayerState State() const override {
        Guest::PlayerState s;
        s.x = X();
        s.y = Y() + bandTop_;
        s.dx = dx_;
        s.xSpeed = static_cast<int8_t>(R8(Ram::Level_Player_XSpeed));
        s.ySpeed = static_cast<int8_t>(R8(Ram::Level_Player_YSpeed));
        s.onGround = R8(kInAir) == 0;
        s.facingRight = (R8(Ram::Level_Player_FacingDirection) & 0x40) != 0;
        s.powerUp = R8(Ram::Level_Player_CurrentPowerUp);
        s.big = s.powerUp != 0;
        s.ducking = R8(Ram::Level_Player_DuckingFlag) != 0;
        s.star = R8(Ram::Level_Player_StarPowerTimer) != 0;
        s.invulnerable = R8(Ram::Level_Player_HurtTimer) != 0;
        // CODE_23BFA7's $9C: a death, a pipe, the smoke puff, the flower's
        // flash, a size change. The death and pipes are the host's.
        s.freezesWorld = R8(0x9C) != 0 && R8(Ram::Level_Player_DeathState) == 0 && R8(0x0571) == 0;
        // SMB3 grabs with the run button held (Hold1 bit 6, after CODE_23DF67's
        // remap); not swimming, climbing, in the shoe, or as a frog.
        s.canHold = R8(Ram::Level_Player_IsTanookiStatueTimer) == 0 && R8(Ram::Level_Player_InKuriboShoeFlag) == 0 &&
                    R8(Ram::Level_Player_CurrentPowerUp) != kPowerUpFrog;
        s.wantsCarry = (R8(Ram::Global_ControllerHold1) & 0x40) != 0 && R8(Ram::Level_Player_IsSwimmingFlag) == 0 &&
                       R8(Ram::Level_Player_IsClimbingFlag) == 0 && R8(Ram::Level_Player_InKuriboShoeFlag) == 0 &&
                       R8(Ram::Level_Player_CurrentPowerUp) != kPowerUpFrog;
        std::copy(sound_.begin(), sound_.end(), s.sound);
        for (const auto& [x, y] : hits_.bumped) s.bumped.push_back({x & ~0x0F, (y & ~0x0F) + bandTop_});
        for (const auto& [x, y] : hits_.coins) s.coins.push_back({x & ~0x0F, (y & ~0x0F) + bandTop_});
        // Fireballs (state 1) and hammers (state 2) in flight: CODE_27B3A3
        // throws a hammer with the hammer suit; 3 on is a burst. SMB3 tests
        // one against an enemy at the point (X+8, Y+$0E) (CODE_27B8B9): the
        // box is the 8x8 around it, as SMB3's host gives its guest enemies
        // (GuestHost.cpp) -- not the top-left tile of the two drawn.
        for (uint8_t i = 0; i < 2; ++i) {
            const uint8_t state = R8(Ram::Level_FireSpr_CurrentState + i);
            if (state != 0x01 && state != 0x02) continue;
            const bool hammer = state == 0x02;
            Guest::Attack a;
            a.kind = hammer ? Guest::Attack::Kind::Hammer : Guest::Attack::Kind::Fireball;
            a.x = ((R8(Ram::Level_FireSpr_XPosHi + i) << 8) | R8(Ram::Level_FireSpr_XPosLo + i)) + 0x04;
            a.y = static_cast<int16_t>((R8(Ram::Level_FireSpr_YPosHi + i) << 8) | R8(Ram::Level_FireSpr_YPosLo + i)) + bandTop_ + 0x0A;
            a.width = a.height = 0x08;
            a.id = i;
            s.attacks.push_back(a);
        }
        // The tail on its swipe's two hitting frames, CODE_27A5E1's box.
        if (const uint8_t swipe = R8(Ram::Level_Player_TailSwipeTimer); swipe == 0x0C || swipe == 0x09) {
            Guest::Attack a;
            a.kind = Guest::Attack::Kind::Tail;
            a.x = s.x + static_cast<int8_t>(R8(kDATA_21B02D + (s.facingRight ? 1 : 0)));
            a.y = s.y + 0x10;
            a.width = 0x0A;
            a.height = 0x0F;
            a.id = kTailAttack;
            s.attacks.push_back(a);
        }
        s.frame = R8(Ram::Global_FrameCounter);
        return s;
    }

    uint8_t PowerUp() const override { return R8(Ram::Level_Player_CurrentPowerUp); }

    void AttackUsed(int id) override {
        // CODE_27B6A8: a fireball bursts; a hammer flies on.
        if (id >= 0 && id < 2 && R8(Ram::Level_FireSpr_CurrentState + static_cast<uint32_t>(id)) == 0x01) {
            W8(Ram::Level_FireSpr_CurrentState + static_cast<uint32_t>(id), 0x03);
        }
    }
    uint8_t DebugPeek(uint32_t address) const override { return R8(address); }

    void Draw(std::vector<Soup::PPU::GuestObj>& out) override {
        const uint8_t bank = Guest::PlayerBankFor(Guest::kSmb3);
        UploadPose();
        ppu_.SetGuestBank(bank, vram_.data(), colors_.data(), true);
        // Guest OAM Y is his band Y less the camera; the host's screen is
        // bandTop_ + ... less its own. The extended sprites' pass drew
        // against the host's camera at his step (passEntry_).
        const int offset = cameraY_ + bandTop_ - hostCameraY_;
        const int passOffset = passCameraY_ - hostCameraY_;
        for (uint32_t e = 0; e < 128; ++e) {
            const uint32_t entry = OAMBuffer::Base + e * 4;
            const uint8_t oy = R8(entry + 1);
            if (oy == 0xF0) continue;
            const int y = oy + (passEntry_[e] ? passOffset : offset);
            if (y <= -32 || y >= 0xF0) continue;
            const uint8_t size = R8(0x0A20 + e);
            Soup::PPU::GuestObj o;
            int x = R8(entry) | ((size & 0x01) != 0 ? 0x100 : 0);
            if (x >= 256) x -= 512;
            o.x = static_cast<int16_t>(x);
            o.y = static_cast<uint8_t>(y);
            o.tile = static_cast<uint16_t>(R8(entry + 2) | ((R8(entry + 3) & 0x01) << 8));
            o.attr = R8(entry + 3);
            o.large = (size & 0x02) != 0;
            o.bank = bank;
            o.obsel = kObsel;
            o.before = oamOrder_;
            out.push_back(o);
        }
        DrawPMeter(out);
    }

private:
    // CODE_29E86A: an arrow per lit segment of $0413's six, then the P,
    // flashing every 8 frames by $0714 once the seventh is lit -- in front
    // of everything.
    void DrawPMeter(std::vector<Soup::PPU::GuestObj>& out) {
        ppu_.SetGuestBank(Guest::kPlayerGaugeBank, gaugeVram_.data(), gaugeColors_.data(), true);
        const uint8_t filled = R8(Ram::Global_FilledInPMeterSegments);
        auto put = [&](int column, uint16_t tile) {
            Soup::PPU::GuestObj o;
            o.x = static_cast<int16_t>(kGaugeX + column * 8);
            o.y = static_cast<uint8_t>(kGaugeY);
            o.tile = tile;
            o.attr = kGaugeAttr;
            o.bank = Guest::kPlayerGaugeBank;
            o.obsel = kObsel;
            o.before = 0x00;
            out.push_back(o);
        };
        for (int i = 0; i < 6; ++i) put(i, (filled & (1 << i)) != 0 ? kGaugeTileArrowFull : kGaugeTileArrowEmpty);
        uint16_t p = kGaugeTileP;
        if ((filled & 0x40) != 0) {
            W8(Ram::Global_FullPMeterFrameCounter, static_cast<uint8_t>(R8(Ram::Global_FullPMeterFrameCounter) - 1));
            if ((R8(Ram::Global_FullPMeterFrameCounter) & 0x08) == 0) p = kGaugeTilePLit;
        }
        put(6, p);
        put(7, static_cast<uint16_t>(p + 1));
    }

    uint8_t R8(uint32_t a) const { return bus_->Read8(a & 0xFFFFFF); }
    uint16_t R16(uint32_t a) const { return static_cast<uint16_t>(R8(a) | (R8(a + 1) << 8)); }
    void W8(uint32_t a, uint8_t v) { bus_->Write8(a & 0xFFFFFF, v); }

    int X() const { return (R8(Ram::Level_Player_XPosHi) << 8) | R8(Ram::Level_Player_XPosLo); }
    int Y() const { return static_cast<int16_t>((R8(Ram::Level_Player_YPosHi) << 8) | R8(Ram::Level_Player_YPosLo)); }
    void SetX(int x) {
        W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
        W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
    }
    void SetY(int y) {
        W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y));
        W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(y >> 8));
    }

    void Initialize() {
        // A plains level in play, as GuestEngine.cpp's, with the player's
        // first frame done.
        W8(Ram::Global_TilesetFromHeader, kGuestTileset);
        const uint32_t source = R8(kDATA_209607 + 3u * kGuestTileset) | (R8(kDATA_209607 + 3u * kGuestTileset + 1) << 8) |
                                (static_cast<uint32_t>(R8(kDATA_209607 + 3u * kGuestTileset + 2)) << 16);
        for (uint32_t i = 0; i < 8; ++i) W8(Ram::Global_Map16FloorTileAttributeTable + i, R8(source + i));
        ChooseTiles();
        W8(Ram::Level_IsVerticalLevelFlag, 0x00);
        W8(Ram::Level_ScreensInLvl, 0x0F);
        W8(0x0561, 0x01);
        W8(0xB9, 0x01);
        W8(0x30, 0x7E); // the level buffer's bank, for CODE_209FA5's [$2E] (the loader leaves it)
        W8(Ram::Global_CurrentWorld, 0x00);
        // Mario (0) or Luigi (1): his palette (CODE_23C467), his graphics
        // (CODE_22E000), his controller half and his power-up's $0747 slot.
        W8(Ram::Level_Player_CurrentCharacter, character_);
        W8(Ram::Level_Player_DeathState, 0x00);
        W8(Ram::Level_Player_FacingDirection, 0x40);
        for (uint32_t a = Ram::Global_RandomByte01; a <= Ram::Global_RandomByte0A; ++a) W8(a, 0x88);
        for (uint32_t screen = 0; screen < 16; ++screen) {
            const uint32_t flags = 0x7E0000u | R16(kDATA_21821E + screen * 2);
            for (uint32_t i = 0; i < 0x1B0; ++i) W8(flags + i, 0x00);
        }
    }

    void ChooseTiles() {
        // GuestEngine::ChooseTiles: nothing, a floor only, solid.
        const auto floorAt = [&](int page) { return R8(Ram::Global_Map16FloorTileAttributeTable + page); };
        const auto wallAt = [&](int page) { return R8(Ram::Global_Map16WallTileAttributeTable + page); };
        tileEmpty_ = 0x00;
        tileSolid_ = tileTop_ = 0xFF;
        for (int page = 3; page >= 0; --page) {
            const int first = page * 0x40, last = first + 0x3F;
            if (wallAt(page) >= first && wallAt(page) <= last) tileSolid_ = wallAt(page);
            if (floorAt(page) >= first && floorAt(page) < wallAt(page) && floorAt(page) <= last) tileTop_ = floorAt(page);
        }
        if (tileTop_ == 0xFF) tileTop_ = tileSolid_;
    }

    // The band moved `d` pixels down with the host's camera: what of his is
    // kept in band coordinates besides himself -- his fireballs and hammers,
    // his skid dust -- keeps its place in the host's level. (Left alone, a
    // fireball thrown just before SMB2's vertical camera moved jumped the
    // whole move when his next step re-based the band, and in a level that
    // scrolls vertically his fireballs went with the camera.)
    void ShiftBand(int d) {
        for (uint32_t i = 0; i < 2; ++i) {
            if (R8(Ram::Level_FireSpr_CurrentState + i) == 0) continue;
            const int y = static_cast<int16_t>((R8(Ram::Level_FireSpr_YPosHi + i) << 8) | R8(Ram::Level_FireSpr_YPosLo + i)) - d;
            W8(Ram::Level_FireSpr_YPosLo + i, static_cast<uint8_t>(y));
            W8(Ram::Level_FireSpr_YPosHi + i, static_cast<uint8_t>(y >> 8));
        }
        for (uint32_t i = 0; i < 2; ++i) { // CODE_27DDD1's two puffs: $7FC522 the timer, $7FC528/$7FC52A the Y
            if (R8(0x7FC522 + i) == 0) continue;
            const int y = static_cast<int16_t>((R8(0x7FC52A + i) << 8) | R8(0x7FC528 + i)) - d;
            W8(0x7FC528 + i, static_cast<uint8_t>(y));
            W8(0x7FC52A + i, static_cast<uint8_t>(y >> 8));
        }
    }

    void SetBand(const Guest::PlayerHostView& view) {
        bandTop_ = view.cameraY - kScreenTopRow * 16;
        hostCameraY_ = view.cameraY;
        oamOrder_ = view.oamOrder;
    }

    void SetCamera(const Guest::PlayerHostView& view) {
        const int cameraX = std::max(0, view.cameraX);
        W8(0x0210, static_cast<uint8_t>(cameraX));
        W8(0x0211, static_cast<uint8_t>(cameraX >> 8));
        W8(0x12, static_cast<uint8_t>(cameraX >> 8));
        cameraY_ = std::max(0, Y() - kCameraFollow);
        W8(0x0543, static_cast<uint8_t>(cameraY_));
        W8(0x0542, static_cast<uint8_t>(cameraY_ >> 8));
        W8(0x0216, static_cast<uint8_t>(cameraY_));
        W8(0x0217, static_cast<uint8_t>(cameraY_ >> 8));
        W8(0x13, static_cast<uint8_t>(cameraY_ >> 8));
    }

    void FillTerrain(const Guest::PlayerHostView& view) {
        // GuestEngine::FillTerrain: three screens around the camera, every
        // row of the band.
        const int firstScreen = std::max(0, view.cameraX >> 8) - 1;
        for (int screen = firstScreen; screen <= firstScreen + 2; ++screen) {
            // Left of the level's start: nothing (the band's screen there,
            // (screen & $0F), still held an earlier screen's terrain, which
            // his probes at X < 0 read -- a wall that lifted him and let
            // him sink through the floor at the screen's left edge).
            // (Not even in a host whose level wraps around across, SMB2's
            // vertical areas: a horizontal level has 15 screens, and the
            // sixteenth entry of DATA_218200 is $4000, screen 0's tile flags.
            // There the host keeps his X within 0-255 after each step, and
            // his probes across the right edge read screen 1, the host's
            // terrain wrapped.)
            const bool beforeStart = screen < 0;
            const uint32_t base = R16(kDATA_218200 + (static_cast<uint32_t>(screen) & 0x0F) * 2);
            for (int row = 0; row < kLevelRows; ++row) {
                const int worldY = bandTop_ + row * 16 + 8;
                const uint32_t rowBase = base + (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0);
                for (int column = 0; column < 16; ++column) {
                    uint8_t tile = tileEmpty_;
                    if (view.tileAt && !beforeStart) {
                        switch (view.tileAt(screen * 256 + column * 16 + 8, worldY)) {
                            case Guest::Tile::Solid: tile = tileSolid_; break;
                            case Guest::Tile::Top: tile = tileTop_; break;
                            case Guest::Tile::Coin: tile = kTileCoin; break;
                            case Guest::Tile::Block: tile = kTileBlock; break;
                            case Guest::Tile::Climb: tile = kTileClimb; break;
                            case Guest::Tile::Hidden: tile = kTileHidden; break;
                            case Guest::Tile::Quicksand: tile = kTileQuicksand; break;
                            default: break;
                        }
                    }
                    W8(0x7E0000u | ((rowBase + static_cast<uint32_t>(column)) & 0xFFFF), tile);
                }
            }
        }
    }

    // A host-owned state's pose: his own game's frames for it -- the walk
    // cycle and standing frame of CODE_23CCE2's table, CODE_23CECA's climb
    // (flipping as he moves), the death frame.
    void SetPose(Guest::PlayerEngine::Pose pose, bool moving) {
        const uint8_t powerUp = R8(Ram::Level_Player_CurrentPowerUp);
        switch (pose) {
            case Pose::Stand: W8(Ram::Level_Player_CurrentPose, R8(kDATA_21E958 + powerUp * 4u + 2u)); break;
            case Pose::Walk:
                walkTick_ = (walkTick_ + 1) % (kWalkFrameLength * 4);
                W8(Ram::Level_Player_CurrentPose, R8(kDATA_21E958 + powerUp * 4u + static_cast<uint32_t>(walkTick_ / kWalkFrameLength)));
                break;
            case Pose::Climb:
                W8(Ram::Level_Player_CurrentPose, R8(kDATA_21E9DE + powerUp));
                if (moving && (++climbTick_ & 0x07) == 0) {
                    W8(Ram::Level_Player_FacingDirection, static_cast<uint8_t>(R8(Ram::Level_Player_FacingDirection) ^ 0x40));
                }
                break;
            case Pose::Dying: W8(Ram::Level_Player_CurrentPose, kDeathPose); break;
        }
    }

    // His sound requests since the last State(), channel by channel.
    void TakeSounds() {
        const uint32_t channels[3] = {Ram::Global_SoundCh1, Ram::Global_SoundCh2, Ram::Global_SoundCh3};
        for (size_t i = 0; i < 3; ++i) {
            if (const uint8_t v = R8(channels[i]); v != 0) sound_[i] = v;
            W8(channels[i], 0x00);
        }
    }

    void ParkOam() {
        passEntry_.fill(false);
        for (uint32_t e = 0; e < 128; ++e) {
            W8(OAMBuffer::Base + e * 4, 0x00);
            W8(OAMBuffer::Base + e * 4 + 1, 0xF0);
            W8(0x0A20 + e, 0x00);
        }
    }

    void UploadPose() {
        // CODE_20F671's twelve $40-byte uploads, into the bank's VRAM.
        const uint8_t bank = R8(0x0238);
        if (bank != 0) {
            for (uint32_t i = 0; i < 6; ++i) {
                const uint32_t from = (static_cast<uint32_t>(bank) << 16) | R16(0x0220 + i * 2);
                for (uint32_t b = 0; b < 0x40; ++b) vram_[kPoseVram * 2 + i * 0x40 + b] = R8(from + b);
            }
            const uint8_t bank2 = R8(0x0239);
            for (uint32_t i = 0; i < 6; ++i) {
                const uint32_t from = (static_cast<uint32_t>(bank2) << 16) | R16(0x022C + i * 2);
                for (uint32_t b = 0; b < 0x40; ++b) vram_[(kPoseVram + 0x100) * 2 + i * 0x40 + b] = R8(from + b);
            }
            W8(0x0238, 0x00);
        }
        // The player's row, CGRAM $F0: OBJ colours $70-$7F.
        for (uint32_t b = 0; b < 0x20; ++b) colors_[0xE0 + b] = R8(kPaletteRowF0 + b);
    }

    static void IgnoreHostCall(void*, uint32_t) {}
    static void IgnoreWait(void*) {}

    bool Run(uint32_t address, uint8_t x = 0x00, int cullCameraY = -1) {
        LevelEngine engine(*bus_);
        engine.guestPlayer = true;
        engine.guestCullCameraY = cullCameraY;
        engine.guestPlayerHits = &hits_;
        engine.SetHostHook(&GuestPlayer::IgnoreHostCall, this);
        engine.SetWaitHook(&GuestPlayer::IgnoreWait, this);
        try {
            return engine.Run(address, 0x00, x, 0x00);
        } catch (const LevelEngine::NotTranslated&) {
            return false;
        }
    }

    std::unique_ptr<Soup::Bus> bus_;
    Soup::PPU& ppu_;
    std::vector<uint8_t> vram_, colors_;
    std::vector<uint8_t> gaugeVram_, gaugeColors_; // the P-meter's bank (kPlayerGaugeBank)
    int bandTop_ = -kScreenTopRow * 16, hostCameraY_ = 0, cameraY_ = 0, dx_ = 0;
    // The OAM entries the extended sprites' pass wrote this step, drawn
    // against the host's camera as it was then (Step).
    std::array<bool, 128> passEntry_{};
    int passCameraY_ = 0;
    uint8_t lastHi_ = 0, lastLo_ = 0;
    std::array<uint8_t, 3> sound_{};
    LevelEngine::GuestPlayerHits hits_;
    int walkTick_ = 0, climbTick_ = 0;
    uint8_t oamOrder_ = 0xFF;
    bool carrying_ = false;
    uint8_t tileEmpty_ = 0, tileTop_ = 0, tileSolid_ = 0;
    uint8_t character_ = 0;
};

} // namespace Games::SMB3

namespace Games::Guest {

std::unique_ptr<PlayerEngine> MakeSmb3PlayerEngine(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character) {
    return std::make_unique<SMB3::GuestPlayer>(hostBus, ppu, character);
}

} // namespace Games::Guest
