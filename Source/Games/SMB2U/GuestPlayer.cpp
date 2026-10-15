// SMB2U's Mario, Luigi, Toad and Peach as guest players in another game's
// level (Games/Guest/Player.h, R6.3). Not in the cartridge.
//
// A second SMB2U on a machine of its own (the cartridge's ROM and the
// host's SRAM copied in), set up as GuestEngine.cpp's enemy engine is
// (Game::GuestInitialize) and then as the character's own level start
// (CODE_12FA14: his palette and his stats). Each frame this file writes
// the host's scene in as a horizontal level, as the enemy engine does:
//  - a window of the level: X less a whole number of pages, Y less a whole
//    number of rows (a horizontal level is one 240-line screen tall);
//  - the level buffer ($7E2000) for the pages around the camera, from the
//    host's terrain: nothing $40, a floor only $22 (a platform), solid $2C,
//    a coin a cherry ($4E), a block solid ($2D), a climbable cell a vine
//    ($80); an invisible block is nothing here (see below);
//  - the camera, the player's on-screen position (CODE_14E0A8's), the
//    controllers as SMB2U_PollJoypadInputs leaves them;
// then runs the player's frame (Player_CODE_128008: the nine states, the
// character's physics, SMB2U_CombineButtonInputs, the tile collision) and
// CODE_14DF9F's timers, and steps the frame counter as the VBlank does.
//
// SMB2U's player bumps nothing and has no coins: a cherry he takes (the
// collision erases it, CODE_128BF4) is the host's coin; a rise stopped under
// a host block, or his head in a host invisible block while he rises, is the
// host's bump. His damage is CODE_129A52 (a heart, or death); a host item is
// a heart container, the pickup table's (plan §8). His "power-up" is his
// heart containers (0-2), which is what an SMB2U profile has to carry.
//
// Drawing: SMB2U_DrawPlayerSprite's two OAM entries ($20/$21) from a GuGFX
// bank holding the four rows CODE_138B2A would DMA to VRAM $6000/$6100 and
// the palette mirror's sprite half (row 8 is the character's, flashing with
// his star or a hit).

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/Guest/Player.h"
#include "Games/SMB2U/Game.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

struct Machine {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
};

constexpr uint8_t kTileEmpty = 0x40, kTileFloor = 0x22, kTileSolid = 0x2C;
constexpr uint8_t kTileBlock = 0x2D;  // solid to every probe (DATA_11CDA8's class 2, page 0: $2C on), and nothing special
constexpr uint8_t kTileCherry = 0x4E; // CODE_128B82's cherry
constexpr uint8_t kTileVine = 0x80;   // in DATA_119B50's climbable list; solid to no player probe
constexpr int kPages = 11;            // DATA_119BB6: a horizontal level's screens
constexpr int kRows = 15;             // 240 lines
constexpr uint8_t kObsel = 0x03;      // Game.cpp's OBSEL: base $6000
constexpr uint32_t kPlayerGfxBank = 0x2F; // SMB2U_UncompressedGFX_Player
constexpr uint32_t kPaletteMirror = 0x0B00;
// The hearts (R6.5): SMB2U_DrawHealthCounter's tiles $80/$82 are in the
// second global sprite set (VRAM word $6800, as Guest.cpp's banks load it),
// in sprite rows 9 and 10 of DATA_11BB1C.
constexpr uint32_t kSpriteGlobal2 = 0x16C000, kSpriteGlobal2Size = 0x1800;
constexpr uint32_t kDATA_11BB1C = 0x11BB1C;
constexpr uint32_t kHeartEntries = 4; // OAM entries 0-3: two hearts and two upgrades at most
constexpr uint32_t kDATA_119B79 = 0x119B79; // the walk's bobbing poses
constexpr uint8_t kPoseClimb = 0x0A, kPoseDead = 0x07;
constexpr int kWalkFrameLength = 6;
// A host springboard's launch: SMB2U has none; its power jump's speed, and
// half again for the tall one.
constexpr uint8_t kSpringYSpeed = 0xA8, kSpringTallYSpeed = 0x80;
constexpr uint8_t kStarTimer = 0x3F;  // CODE_129945's star: ticks every 8 frames
// What he holds, as this machine sees it: a stand-in in the last normal slot,
// an enemy (a Shy Guy: under the vegetables' IDs, so CODE_128423's enemy
// caps and CODE_12830B's carrying jump), which only his own code touches.
constexpr uint8_t kHeldSlot = 0x08;
constexpr uint8_t kHeldID = 0x01;

} // namespace

class GuestPlayer final : public Guest::PlayerEngine {
public:
    GuestPlayer(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character)
        : machine_(std::make_unique<Machine>()), ppu_(ppu), character_(character) {
        machine_->bus.CopyRomFrom(hostBus);
        // The shell's settings SMB2U_CombineButtonInputs reads from SRAM.
        machine_->bus.AllocateSRAM(hostBus.SRAMSize());
        for (uint32_t i = 0; i < hostBus.SRAMSize(); ++i) machine_->bus.Write8(0x700000 + i, hostBus.Read8(0x700000 + i));
        game_ = std::make_unique<Game>(machine_->bus, machine_->ppu, machine_->apu, machine_->input, machine_->irq);
        game_->GuestPlayerEngineInit(Game::CharacterGfxSet(character));
        for (uint32_t i = 0; i < kPages * 0xF0; ++i) W8(0x7E2000 + i, kTileEmpty);
        vram_.assign(0x10000, 0x00);
        for (uint32_t i = 0; i < kSpriteGlobal2Size; ++i) vram_[0xD000 + i] = R8(kSpriteGlobal2 + i);
        colors_.assign(0x100, 0x00);
    }

    void Begin(uint8_t powerUp, uint8_t frameCounter) override {
        SetPowerUp(powerUp);
        W8(Ram::Global_FrameCounter, frameCounter);
    }

    void Place(int x, int y, bool facingRight, const Guest::PlayerHostView& view, PlaceStyle style) override {
        SetWindow(view);
        SetXY(x, y);
        W8(Ram::Player_XSpeed, 0x00);
        W8(Ram::Player_YSpeed, 0x00);
        W8(Ram::Player_CurrentState, 0x00);
        W8(Ram::Player_DuckingFlag, 0x00);
        // In the air: on the ground his own collision lands him next frame.
        W8(Ram::Player_InAirFlag, 0x01);
        if (style.pose != Pose::Climb) W8(Ram::Player_FacingDirection, facingRight ? 0x01 : 0x00);
        switch (style.pose) {
            case Pose::Stand:
                W8(Ram::Player_BasePose, 0x00);
                W8(0x078C, 0x00);
                break;
            case Pose::Walk:
                walkTick_ = (walkTick_ + 1) % (kWalkFrameLength * 2);
                W8(0x078C, 0x02);
                if (walkTick_ % kWalkFrameLength == 0) {
                    W8(0x078B, static_cast<uint8_t>(R8(0x078B) == 0 ? 0x02 : R8(0x078B) - 1));
                }
                W8(Ram::Player_BasePose, R8(kDATA_119B79 + static_cast<uint32_t>(walkTick_ / kWalkFrameLength)));
                break;
            case Pose::Climb: W8(Ram::Player_BasePose, kPoseClimb); break;
            case Pose::Dying: W8(Ram::Player_BasePose, kPoseDead); break;
        }
        behind_ = style.behind;
        dx_ = 0;
        sound_.fill(0);
        hits_ = {};
        SetCamera(view);
    }

    void Step(const Guest::PlayerHostView& view) override {
        SetWindow(view);
        SetCamera(view);
        FillTerrain(view);
        behind_ = false;
        // SMB2U_PollJoypadInputs: Hold1/Press1 the high byte (B Y Sel St U
        // D L R), Hold2/Press2 the low (A X L R).
        const uint8_t press1 = static_cast<uint8_t>((view.padHi ^ lastHi_) & view.padHi);
        const uint8_t press2 = static_cast<uint8_t>((view.padLo ^ lastLo_) & view.padLo);
        lastHi_ = view.padHi;
        lastLo_ = view.padLo;
        W8(Ram::Global_ControllerHold1, view.padHi);
        W8(Ram::Global_ControllerPress1, press1);
        W8(Ram::Global_ControllerHold2, view.padLo);
        W8(Ram::Global_ControllerPress2, press2);
        for (uint32_t a = 0x1DE0; a <= 0x1DE3; ++a) W8(a, 0x00);

        const int x0 = X();
        const int8_t ySpeed0 = static_cast<int8_t>(R8(Ram::Player_YSpeed));
        const bool carrying0 = R8(Ram::Player_CarryingSomethingFlag) != 0;
        liftPressed_ = (press1 & 0x40) != 0;
        hits_ = {};
        game_->GuestPlayerEngineFrame();
        Swim(view, static_cast<uint8_t>(press1 | (press2 & 0x80))); // (A folded onto B, as SMB2U_CombineButtonInputs folds it)
        // The host's floor (R6.5), as CODE_128565's landing would have taken
        // its own: ice is $0624 = $0F (friction one frame in 16), a conveyor
        // DATA_119B9A's offset, both read in his next frame (the controls,
        // and the move).
        if (R8(Ram::Player_InAirFlag) == 0) {
            switch (Guest::SurfaceUnder(view, X(), Y())) {
                case Guest::Surface::Ice: W8(0x0624, 0x0F); break;
                case Guest::Surface::ConveyorLeft: W8(Ram::Player_XSpeedOffset, 0xF0); break;
                case Guest::Surface::ConveyorRight: W8(Ram::Player_XSpeedOffset, 0x10); break;
                default: break;
            }
        }
        // CODE_1284BE threw the stand-in: the host throws its own.
        threw_ = carrying0 && R8(Ram::Player_CarryingSomethingFlag) == 0;
        throwXSpeed_ = static_cast<int8_t>(R8(Ram::NorSpr_XSpeed + kHeldSlot));
        throwYSpeed_ = static_cast<int8_t>(R8(Ram::NorSpr_YSpeed + kHeldSlot));
        if (threw_) W8(Ram::NorSpr_CurrentStatus + kHeldSlot, 0x00);
        W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
        dx_ = X() - x0;
        SetCamera(view); // CODE_14E0A8's on-screen position, for the draw and the next frame
        CollectHits(view, ySpeed0);
        TakeSounds();
    }

    void PushX(int x, bool stop) override {
        SetX(x);
        if (stop) W8(Ram::Player_XSpeed, 0x00);
    }

    // Draw's offset is the host's camera against his window's; the window
    // moves with his next Step.
    void FollowCamera(const Guest::PlayerHostView& view) override { hostCameraY_ = view.cameraY; }

    // Water (R6.5): SMB2 has no swimming, so the host's water is swum as
    // SMB1's is -- the jump button strokes upward (2 px a frame), the fall is
    // a slow sink (1 px), a jump off the bottom is no more than a stroke --
    // and leaving it rising with the button held is his own standing jump,
    // out onto the bank.
    void Swim(const Guest::PlayerHostView& view, uint8_t press1) {
        const bool water = view.water || (view.tileAt && view.tileAt(X() + 8, Y() + 0x18) == Guest::Tile::Water);
        if (water) {
            // His own speed, not SMB2's: its gravity would eat a stroke.
            if (press1 & 0x80) {
                swimSpeed_ = -0x20;
                W8(Ram::Player_InAirFlag, 0x01);
            } else if (R8(Ram::Player_InAirFlag) == 0) {
                swimSpeed_ = 0; // (on the bottom)
            } else if (swimSpeed_ < 0x10) {
                ++swimSpeed_;
            }
            if (R8(Ram::Player_InAirFlag) != 0) W8(Ram::Player_YSpeed, static_cast<uint8_t>(swimSpeed_));
        } else {
            if (inWater_ && swimSpeed_ < 0 && ((view.padHi | view.padLo) & 0x80) != 0) {
                W8(Ram::Player_YSpeed, R8(Ram::Player_StandingJumpSpeed));
            }
            swimSpeed_ = static_cast<int8_t>(R8(Ram::Player_YSpeed));
        }
        inWater_ = water;
    }

    // His heart containers (0-2): two hearts and one more each, full.
    void SetPowerUp(uint8_t powerUp) override {
        const uint8_t upgrades = static_cast<uint8_t>(std::min<int>(powerUp, 2));
        W8(Ram::Player_NumberOfHealthUpgrades, upgrades);
        W8(Ram::Player_CurrentHP, static_cast<uint8_t>(0x1F + upgrades * 0x10));
        W8(0x06C2, 0x00); // big: CODE_128008 has no size change to make
    }

    bool Hurt() override {
        // CODE_129A52's knock-back is from the sprite's on-screen X: his own,
        // none (the host's enemy is not in this machine).
        W8(Ram::NorSpr_CurrentSlotID, 0xFF);
        W8(Ram::Level_SpriteTileXDispLo, R8(Ram::Player_OnScreenPosXLo));
        game_->GuestPlayerEngineHurt();
        TakeSounds();
        const bool died = R8(Ram::Player_CurrentState) == Def::PlayerState07_Dead;
        if (died) W8(Ram::Player_CurrentState, 0x00); // the death is the host's (it places him, dying)
        return died;
    }

    void Bounce() override {
        // SMB2U's player stomps nothing; the host's own bounce off an enemy,
        // a small hop.
        W8(Ram::Player_YSpeed, 0xE0);
        W8(Ram::Player_InAirFlag, 0x01);
    }

    void Give(Guest::Item item) override {
        if (item == Guest::Item::Star) {
            W8(Ram::Player_StarPowerTimer, kStarTimer);
            return;
        }
        // The pickup table: a heart container (up to four hearts), then a
        // heal -- SMB2U's own mushroom (CODE_12E3xx's $4C4 and $4C3).
        uint8_t upgrades = R8(Ram::Player_NumberOfHealthUpgrades);
        if (upgrades < 2) W8(Ram::Player_NumberOfHealthUpgrades, ++upgrades);
        W8(Ram::Player_CurrentHP, static_cast<uint8_t>(0x1F + upgrades * 0x10));
    }

    void AttackUsed(int) override {}

    void Spring(bool tall) override {
        W8(Ram::Player_YSpeed, tall ? kSpringTallYSpeed : kSpringYSpeed);
        W8(Ram::Player_InAirFlag, 0x01);
    }

    // Lifting a host enemy he stands on: CODE_12E169's lift and
    // CODE_13F9D7's pick-up state, on the stand-in (his own state 2 then
    // counts its carried flag down, and his throw, CODE_128423, sends it).
    // Let go by the host (he was hurt, or left the normal state): dropped.
    void SetCarrying(bool carrying) override {
        if (carrying && R8(Ram::Player_CarryingSomethingFlag) == 0) {
            W8(Ram::NorSpr_CurrentStatus + kHeldSlot, 0x01);
            W8(Ram::NorSpr_SpriteID + kHeldSlot, kHeldID);
            W8(Ram::NorSpr_XSpeed + kHeldSlot, 0x00);
            W8(Ram::Player_CarriedSpriteIndex, kHeldSlot);
            W8(Ram::NorSpr_DisableHorizontalMovement + kHeldSlot, 0x00);
            W8(Ram::NorSpr_IsBeingCarriedFlag + kHeldSlot, 0x07);
            W8(Ram::Player_InAirFlag, 0x00);
            W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState02_PickupSomething));
            W8(0x078C, 0x00);
            W8(Ram::Player_PickupAnimationTimer, 0x06);
            W8(Ram::Player_BasePose, 0x08);
            W8(Ram::Player_CarryingSomethingFlag, static_cast<uint8_t>(R8(Ram::Player_CarryingSomethingFlag) + 1));
            sound_[2] = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_SMB2UPickupItem);
        } else if (!carrying && R8(Ram::Player_CarryingSomethingFlag) != 0) {
            W8(Ram::Player_CarryingSomethingFlag, 0x00);
            W8(Ram::NorSpr_CurrentStatus + kHeldSlot, 0x00);
            if (R8(Ram::Player_CurrentState) == Def::PlayerState02_PickupSomething) W8(Ram::Player_CurrentState, 0x00);
        }
    }
    // ProcessCarriedSprite's place for it: on his head.
    Guest::Cell CarryPosition() const override { return {X(), Y() - 0x0E}; }
    void KickPose() override {}

    void Ride(int x, int y) override {
        SetXY(x, y);
        W8(Ram::Player_YSpeed, 0x00);
        W8(Ram::Player_InAirFlag, 0x00);
    }

    void HitCeiling() override {
        if ((R8(Ram::Player_YSpeed) & 0x80) != 0) W8(Ram::Player_YSpeed, 0x00);
    }

    Guest::PlayerState State() const override {
        Guest::PlayerState s;
        s.x = X();
        s.y = Y();
        s.dx = dx_;
        s.xSpeed = static_cast<int8_t>(R8(Ram::Player_XSpeed));
        s.ySpeed = static_cast<int8_t>(R8(Ram::Player_YSpeed));
        s.onGround = R8(Ram::Player_InAirFlag) == 0;
        s.facingRight = R8(Ram::Player_FacingDirection) != 0;
        s.big = R8(Ram::Player_CurrentHP) >= 0x10;
        s.ducking = R8(Ram::Player_DuckingFlag) != 0;
        s.star = R8(Ram::Player_StarPowerTimer) != 0;
        s.invulnerable = R8(Ram::Player_HurtTimer) != 0;
        s.powerUp = R8(Ram::Player_NumberOfHealthUpgrades);
        s.ridesEnemies = true;
        s.wantsCarry = R8(Ram::Player_CarryingSomethingFlag) != 0;
        // (On the ground as the host sees it: riding its enemy, which his own
        // band has no floor for.)
        s.wantsLift = liftPressed_ && !s.wantsCarry && !s.ducking && R8(Ram::Player_CurrentState) == 0x00;
        s.threw = threw_;
        s.throwXSpeed = throwXSpeed_;
        s.throwYSpeed = throwYSpeed_;
        std::copy(sound_.begin(), sound_.end(), s.sound);
        s.frame = R8(Ram::Global_FrameCounter);
        s.bumped = hits_.bumped;
        s.coins = hits_.coins;
        return s;
    }

    uint8_t PowerUp() const override { return R8(Ram::Player_NumberOfHealthUpgrades); }
    uint8_t DebugPeek(uint32_t address) const override { return R8(address); }

    void Draw(std::vector<Soup::PPU::GuestObj>& out) override {
        game_->GuestPlayerEngineDraw();
        // CODE_138B2A's rows: head and body, $40 bytes each, to VRAM $6000
        // (top) and $6100 (bottom).
        const uint32_t rows[2][2] = {{Ram::Player_TopHeadTileSourceAddressLo, Ram::Player_TopBodyTileSourceAddressLo},
                                     {Ram::Player_BottomHeadTileSourceAddressLo, Ram::Player_BottomBodyTileSourceAddressLo}};
        for (uint32_t row = 0; row < 2; ++row) {
            const uint32_t to = (0x6000u + row * 0x100u) * 2u;
            for (uint32_t part = 0; part < 2; ++part) {
                const uint32_t from = (kPlayerGfxBank << 16) | R16(rows[row][part]);
                for (uint32_t b = 0; b < 0x40; ++b) vram_[to + part * 0x40 + b] = R8(from + b);
            }
        }
        for (uint32_t i = 0; i < 0x100; ++i) colors_[i] = R8(kPaletteMirror + 0x100 + i);
        const uint8_t bank = Guest::PlayerBankFor(Guest::kSmb2u);
        ppu_.SetGuestBank(bank, vram_.data(), colors_.data(), true);
        for (uint32_t e = 0x20; e <= 0x21; ++e) {
            const uint32_t entry = 0x0800 + e * 4;
            const uint8_t oy = R8(entry + 1);
            if (oy >= 0xF0) continue;
            const uint8_t size = R8(0x0A20 + e);
            int x = R8(entry) | ((size & 0x01) != 0 ? 0x100 : 0);
            if (x >= 256) x -= 512;
            // (SMB2U draws a line above SMB1 and SMB3 for the same world Y:
            // GuestEngine.cpp.)
            const int y = oy + 1 + (windowTop_ + cameraY_ - hostCameraY_);
            if (y <= -32 || y >= 0xF0) continue;
            Soup::PPU::GuestObj o;
            o.x = static_cast<int16_t>(x);
            o.y = static_cast<uint8_t>(y);
            o.tile = static_cast<uint16_t>(R8(entry + 2) | ((R8(entry + 3) & 0x01) << 8));
            o.attr = behind_ ? static_cast<uint8_t>(R8(entry + 3) & 0xCF) : R8(entry + 3);
            o.large = (size & 0x02) != 0;
            o.bank = bank;
            o.obsel = kObsel;
            o.before = oamOrder_;
            out.push_back(o);
        }
        // His hearts, where SMB2U draws them (down the screen's left edge),
        // in front of everything: NumberOfHealthUpgrades + 2 entries.
        const uint32_t hearts = std::min<uint32_t>(R8(Ram::Player_NumberOfHealthUpgrades) + 2u, kHeartEntries);
        for (uint32_t e = 0; e < hearts; ++e) {
            const uint32_t entry = 0x0800 + e * 4;
            Soup::PPU::GuestObj o;
            o.x = static_cast<int16_t>(R8(entry));
            o.y = R8(entry + 1);
            o.tile = static_cast<uint16_t>(R8(entry + 2) | ((R8(entry + 3) & 0x01) << 8));
            o.attr = R8(entry + 3);
            o.large = (R8(0x0A20 + e) & 0x02) != 0;
            o.bank = bank;
            o.obsel = kObsel;
            o.before = 0x00;
            out.push_back(o);
        }
    }

private:
    uint8_t R8(uint32_t a) const { return machine_->bus.Read8(a & 0xFFFFFF); }
    uint16_t R16(uint32_t a) const { return static_cast<uint16_t>(R8(a) | (R8(a + 1) << 8)); }
    void W8(uint32_t a, uint8_t v) { machine_->bus.Write8(a & 0xFFFFFF, v); }

    int X() const { return ((R8(Ram::Player_XPosHi) << 8) | R8(Ram::Player_XPosLo)) + windowLeft_; }
    int Y() const {
        return static_cast<int16_t>(static_cast<uint16_t>((R8(Ram::Player_YPosHi) << 8) | R8(Ram::Player_YPosLo))) + windowTop_;
    }
    void SetX(int x) {
        const int gx = x - windowLeft_;
        W8(Ram::Player_XPosLo, static_cast<uint8_t>(gx));
        W8(Ram::Player_XPosHi, static_cast<uint8_t>(gx >> 8));
    }
    void SetXY(int x, int y) {
        SetX(x);
        const int gy = y - windowTop_;
        W8(Ram::Player_YPosLo, static_cast<uint8_t>(gy));
        W8(Ram::Player_YPosHi, static_cast<uint8_t>(gy >> 8));
    }

    void SetWindow(const Guest::PlayerHostView& view) {
        // The camera in the window's second page; the rows the host's. He
        // keeps his world position when it moves.
        const int wx = X(), wy = Y();
        windowLeft_ = std::max(0, (view.cameraX >> 8) - 1) << 8;
        windowTop_ = view.cameraY & ~0x0F;
        hostCameraY_ = view.cameraY;
        oamOrder_ = view.oamOrder;
        if (windowSet_) {
            SetXY(wx, wy);
        }
        windowSet_ = true;
    }

    void SetCamera(const Guest::PlayerHostView& view) {
        const int cameraX = view.cameraX - windowLeft_;
        cameraY_ = view.cameraY - windowTop_;
        W8(Ram::Global_CameraXPosLo, static_cast<uint8_t>(cameraX));
        W8(Ram::Global_CameraXPosHi, static_cast<uint8_t>(cameraX >> 8));
        W8(Ram::Global_CameraYPosLo, static_cast<uint8_t>(cameraY_));
        W8(Ram::Global_CameraYPosHi, static_cast<uint8_t>(cameraY_ >> 8));
        // CODE_14E0A8: his position less the camera.
        const int sx = X() - view.cameraX, sy = Y() - view.cameraY;
        W8(Ram::Player_OnScreenPosXLo, static_cast<uint8_t>(sx));
        W8(Ram::Player_OnScreenPosYLo, static_cast<uint8_t>(sy));
        W8(Ram::Player_OnScreenPosYHi, static_cast<uint8_t>(sy >> 8));
    }

    void FillTerrain(const Guest::PlayerHostView& view) {
        cherries_.clear();
        const int cameraPage = (view.cameraX - windowLeft_) >> 8;
        const int first = std::max(0, cameraPage - 1), last = std::min(kPages - 1, cameraPage + 2);
        for (int page = first; page <= last; ++page) {
            for (int row = 0; row < kRows; ++row) {
                for (int column = 0; column < 16; ++column) {
                    const int wx = windowLeft_ + page * 256 + column * 16, wy = windowTop_ + row * 16;
                    uint8_t tile = kTileEmpty;
                    if (view.tileAt) {
                        switch (view.tileAt(wx + 8, wy + 8)) {
                            case Guest::Tile::Solid: tile = kTileSolid; break;
                            case Guest::Tile::Top: tile = kTileFloor; break;
                            case Guest::Tile::Block: tile = kTileBlock; break;
                            case Guest::Tile::Climb: tile = kTileVine; break;
                            case Guest::Tile::Coin:
                                tile = kTileCherry;
                                cherries_.push_back({wx, wy});
                                break;
                            default: break;
                        }
                    }
                    W8(CellAddress(wx, wy), tile);
                }
            }
        }
    }

    uint32_t CellAddress(int wx, int wy) const {
        const int gx = wx - windowLeft_, gy = wy - windowTop_;
        return 0x7E2000u + static_cast<uint32_t>(gx >> 8) * 0xF0u + static_cast<uint32_t>(gy & 0xF0) +
               static_cast<uint32_t>((gx >> 4) & 0x0F);
    }

    // What his frame did to the host's level: a cherry erased is a coin; a
    // rise stopped under a host block, or his head in an invisible one while
    // rising, a bump (CODE_128565's head probes, (6,7) and (9,7)).
    void CollectHits(const Guest::PlayerHostView& view, int8_t ySpeed0) {
        for (const Guest::Cell& c : cherries_) {
            if (R8(CellAddress(c.x, c.y)) != kTileCherry) hits_.coins.push_back(c);
        }
        if (ySpeed0 >= 0 || !view.tileAt) return;
        const int8_t ySpeed = static_cast<int8_t>(R8(Ram::Player_YSpeed));
        const int headY = Y() + 0x07 - (ySpeed == 0 ? 1 : 0);
        for (int dx : {0x06, 0x09}) {
            const int hx = X() + dx;
            const Guest::Tile t = view.tileAt(hx, headY);
            if ((t == Guest::Tile::Block && ySpeed == 0) || t == Guest::Tile::Hidden) {
                hits_.bumped.push_back({hx & ~0x0F, headY & ~0x0F});
                if (t == Guest::Tile::Hidden) HitCeiling();
                return;
            }
        }
    }

    void TakeSounds() {
        const uint32_t ports[3] = {0x1DE0, 0x1DE1, 0x1DE3};
        for (size_t i = 0; i < 3; ++i) {
            if (const uint8_t v = R8(ports[i]); v != 0) sound_[i] = v;
            W8(ports[i], 0x00);
        }
        W8(0x1DE2, 0x00); // the music is the host's
    }

    struct Hits {
        std::vector<Guest::Cell> bumped, coins;
    };

    std::unique_ptr<Machine> machine_;
    std::unique_ptr<Game> game_;
    Soup::PPU& ppu_;
    uint8_t character_;
    std::vector<uint8_t> vram_, colors_;
    std::vector<Guest::Cell> cherries_;
    Hits hits_;
    std::array<uint8_t, 3> sound_{};
    int windowLeft_ = 0, windowTop_ = 0, cameraY_ = 0, hostCameraY_ = 0, dx_ = 0, walkTick_ = 0;
    bool windowSet_ = false, behind_ = false, liftPressed_ = false, threw_ = false, inWater_ = false;
    int8_t swimSpeed_ = 0;
    int throwXSpeed_ = 0, throwYSpeed_ = 0;
    uint8_t lastHi_ = 0, lastLo_ = 0, oamOrder_ = 0xFF;
};

// --- The Game side ---

void Game::GuestPlayerEngineInit(uint8_t gfxSet) {
    // The enemy engine's level, then the character's own start: his palette
    // and stats (CODE_12FA14, as LevelPreviewHoldAndExit_CODE_118921 runs
    // it), in his level palette's row 8 (BufferLevelPalette's copy), at the
    // normal state with two hearts.
    GuestInitialize();
    W8(Ram::Player_CharacterGFXSet, gfxSet);
    LoadCharacterPaletteAndData_CODE_12FA14();
    for (uint32_t i = 0; i < 0x20; ++i) W8(0x0B00 + 0x100 + i, R8(Ram::Player_CurrentCharactersPalette + i));
    // Rows 9-12, the level's sprite rows (DATA_11BB1C, as the enemy engine's
    // banks take them): the hearts' two (R6.5).
    for (uint32_t i = 0; i < 0x80; ++i) W8(0x0B00 + 0x120 + i, R8(kDATA_11BB1C + i));
    W8(Ram::Player_CurrentState, 0x00);
    W8(Ram::Player_CurrentHP, 0x1F);
    W8(Ram::Player_FacingDirection, 0x01);
    W8(Ram::Player_InAirFlag, 0x01);
    W8(Ram::Player_PlayerLocked, 0x00);
    W8(Ram::Player_HideAndFreezePlayerFlag, 0x00);
    W8(Ram::Player_DoorTypeBeingEntered, 0x00);
}

void Game::GuestPlayerEngineFrame() {
    Player_CODE_128008();
    GuestPlayerTimers_CODE_14DF9F();
}

void Game::GuestPlayerEngineDraw() {
    for (uint32_t e = 0x20; e <= 0x21; ++e) W8(0x0800 + e * 4 + 1, 0xF0);
    DrawPlayerSprite();
    // His hearts (R6.5): SMB2U_DrawHealthCounter, as the level's frame runs
    // it -- OAM entries 0 up, and the hurt flash on his palette.
    DrawHealthCounter();
}

void Game::GuestPlayerEngineHurt() { GuestPlayerHurt_CODE_129A52(); }

} // namespace Games::SMB2U

namespace Games::Guest {

std::unique_ptr<PlayerEngine> MakeSmb2uPlayerEngine(Soup::Bus& hostBus, Soup::PPU& ppu, uint8_t character) {
    return std::make_unique<SMB2U::GuestPlayer>(hostBus, ppu, character);
}

} // namespace Games::Guest
