// CODE_0DF700 (line 21354) and the pose machinery under it: pick the
// player's animation frame from their state, speed and physics, write
// the eight OAM tiles it needs, and queue the 256-byte graphics upload
// that puts that frame's tiles in VRAM.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// This is also where the scroll trigger comes from: CODE_0DFB6E copies
// the player's on-screen X into $0755, which CODE_0DAC76 compares
// against $50 and $70 to decide whether the level scrolls. Nothing else
// in the game writes it.
//
// **Produced from SMB1's PlayerGraphics.cpp.** The aligner classes every
// routine here identical to SMB1's but two: CODE_0DF700 adds two early
// exits to the swimming-tile patch (a climbing or a dead player keeps
// the normal tiles), and CODE_0DFCCC is SMB1's CODE_03FCB6 under another
// label. The row writer, the OAM pair writer and the graphics-upload
// setup are in LevelGraphics.cpp, because the level-preview screen was
// their first caller. Two SMB1 port divergences were fixed on the way:
// the swim stroke animates on the *jump* button (`ASL / BCS` tests bit
// 7), and CODE_0DFB94's loop leaves the second tile in $01.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// DATA_0DF61E (line 21317), byte-identical to SMB1's DATA_03F62E: the
// tile number each animation frame starts at. 0-7 are the big player's
// frames, 8-15 the small player's (CODE_0DFC57 adds the 8 when $0754,
// "small", is set).
constexpr uint8_t kPoseBaseTile[16] = {
    0x20, 0x28, 0xC8, 0x18, 0x00, 0x40, 0x50, 0x58,
    0x80, 0x88, 0xB8, 0x78, 0x60, 0xA0, 0xB0, 0xB8,
};

// DATA_0DFC62 (line 22107), byte-identical to SMB1's DATA_03FC4C: the
// two ten-step grow/shrink animations.
constexpr uint8_t kSizeChangeFrames[20] = {
    0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x02, 0x00, 0x01, 0x02,
    0x02, 0x00, 0x02, 0x00, 0x02, 0x00, 0x02, 0x00, 0x02, 0x00,
};

// The pipe poses CODE_0DF7BC forces, big and small.
constexpr uint8_t kPose_InPipeBig = 0xD8;
constexpr uint8_t kPose_InPipeSmall = 0xE0;

inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DFBB8: the animation frame for the player's current physics.
// Returns the pose (a tile number from DATA_0DF61E).
// ---------------------------------------------------------------------------

uint8_t Game::ComputePlayerPose() {
    uint8_t frame;
    switch (playerCurrentPhysicsType_) {
        case 0x03: { // on a vine
            if (playerYSpeed_ == 0) {
                return SimplePose(0x05);
            }
            return AnimatedPose(0x05, 0x02);
        }
        case 0x02: // falling
            return AnimatedPose(0x04, 0x00);
        case 0x01: // jumping
            if (underwaterLevelFlag_ != 0) {
                // The swimming stroke: animated while the stroke timer or
                // the sub-frame runs, or while the jump button is held --
                // `LDA ControllerABXYHeld / ASL / BCS` tests bit 7, which
                // the controller remap makes the jump button. (SMB1's port
                // tested bit 6, the run button, until 2026-09-23.)
                frame = 0x01;
                if (timers0788_[0x02] != 0 || unknownRAM070D_ != 0) {
                    return AnimatedPose(frame, 0x03);
                }
                if ((controllerABXYHeld_ & 0x80) != 0) {
                    return AnimatedPose(frame, 0x03);
                }
                return AnimatedPose(frame, 0x00);
            }
            frame = (playerIsDuckingFlag_ != 0) ? 0x06 : 0x00;
            return SimplePose(frame);
        default: { // on the ground
            if (playerIsDuckingFlag_ != 0) {
                return SimplePose(0x06);
            }
            if (playerXSpeed_ == 0 && controllerLeftRightHeld_ == 0) {
                return SimplePose(0x02); // standing still
            }
            // The *skid* is the frame that does not animate: moving at $09
            // or more (the USA arm; the E builds use $0A) against the
            // facing. Anything else is the walk/run cycle.
            if (absoluteXSpeed_ >= 0x09 &&
                (movementDirection_ & playerFacingDirection_) == 0) {
                return SimplePose(0x03);
            }
            return AnimatedPose(0x04, 0x03);
        }
    }
}

// A frame that does not animate -- the walk cycle resets.
uint8_t Game::SimplePose(uint8_t frame) {
    uint8_t index = ApplySizeToPose(frame);
    unknownRAM070D_ = 0x00;
    return kPoseBaseTile[index & 0x0F];
}

// A frame that steps through `frameCount` sub-frames at the animation
// speed in $070C; 0 means "no stepping, just the current sub-frame".
uint8_t Game::AnimatedPose(uint8_t frame, uint8_t frameCount) {
    uint8_t index = ApplySizeToPose(frame);
    if (frameCount == 0) {
        return PoseWithSubFrame(unknownRAM070D_, index);
    }
    scratch00_ = frameCount;
    uint8_t pose = PoseWithSubFrame(unknownRAM070D_, index);
    if (timers0788_[0x01] == 0) { // $0789
        timers0788_[0x01] = unknownRAM070C_;
        uint8_t next = static_cast<uint8_t>(unknownRAM070D_ + 1);
        if (next >= scratch00_) {
            next = 0x00;
        }
        unknownRAM070D_ = next;
    }
    return pose;
}

// The small player's frames live 8 entries further in.
uint8_t Game::ApplySizeToPose(uint8_t frame) {
    if (playerCurrentSize_ != 0) {
        return static_cast<uint8_t>(frame + 0x08);
    }
    return frame;
}

// Base tile + sub-frame * 8.
uint8_t Game::PoseWithSubFrame(uint8_t subFrame, uint8_t index) {
    return static_cast<uint8_t>((subFrame << 3) + kPoseBaseTile[index & 0x0F]);
}

// ---------------------------------------------------------------------------
// CODE_0DFC76: the grow/shrink animation.
// ---------------------------------------------------------------------------

uint8_t Game::ComputeSizeChangePose() {
    uint8_t step = unknownRAM070D_;
    if ((frameCounter_ & 0x03) == 0) {
        ++step;
        if (step >= 0x0A) {
            step = 0x00;
            playerSizeChangeAnimationFlag_ = 0x00;
        }
        unknownRAM070D_ = step;
    }
    if (playerCurrentSize_ == 0) {
        return PoseWithSubFrame(kSizeChangeFrames[step % 20], 0x0F);
    }
    uint8_t index = (kSizeChangeFrames[(step + 0x0A) % 20] != 0) ? 0x09 : 0x01;
    return kPoseBaseTile[index];
}

// ---------------------------------------------------------------------------
// CODE_0DFB6E: write `rows` pairs of OAM tiles for the current pose, and
// record the player's screen X in $0755 on the way.
// ---------------------------------------------------------------------------

void Game::DrawPlayerTiles(uint8_t rows) {
    scratch07_ = rows;
    const uint8_t screenX = ReadRam(0x03AD);
    unknownRAM0755_ = screenX; // the scroll trigger CODE_0DAC76 reads
    scratch05_ = screenX;
    scratch02_ = ReadRam(0x03B8);
    scratch03_ = playerFacingDirection_;
    SetupPlayerGraphicsUpload(); // JSL CODE_00C000
    scratch04_ = unknownRAM0256_;
    DrawPlayerTileRows(static_cast<uint8_t>(playerCurrentPose_ & 0x07),
                       bus_.Read8(kSpriteOAMIndexTable));
}

// ---------------------------------------------------------------------------
// CODE_0DF700 (line 21354): the whole per-frame player draw.
// ---------------------------------------------------------------------------

void Game::UploadPlayerPose() {
    if (unknownRAM0E41_ != 0) {
        RunSkidDustAnimation(); // JSL CODE_0FE5A4
    } else if (playerCurrentPose_ == 0x18 || playerCurrentPose_ == 0x78) {
        ++unknownRAM0E41_;
        unknownRAM0E40_ = 0x00;
        RunSkidDustAnimation();
    }
    // CODE_0DF726: after being hurt the player flickers every other frame.
    if (playerCurrentState_ != 0x03 && timers0788_[0x26] != 0 && (frameCounter_ & 0x01) != 0) {
        return;
    }
    // CODE_0DF736
    if (playerCurrentState_ == 0x0B) {
        playerCurrentPose_ = kPoseBaseTile[0x0E]; // CODE_0DF7B7: the death frame
        DrawPlayerAndHideOffscreenTiles();
        return;
    }
    if (playerSizeChangeAnimationFlag_ != 0) {
        playerCurrentPose_ = ComputeSizeChangePose(); // CODE_0DF7B2
        DrawPlayerAndHideOffscreenTiles();
        return;
    }
    if (underwaterLevelFlag_ != 0 && playerCurrentPhysicsType_ != 0x00) {
        // Swimming draws normally first, then patches the small player's
        // lower tiles into the one-tile swim frame.
        playerCurrentPose_ = ComputePlayerPose();
        DrawPlayerAndHideOffscreenTiles();
        uint16_t y = bus_.Read8(kSpriteOAMIndexTable);
        if ((playerFacingDirection_ & 0x01) == 0) {
            y = static_cast<uint16_t>(y + 4);
        }
        // CODE_0DF75D. SMBLL adds the second and third exits: a player on
        // a vine or dead keeps the tiles just drawn.
        if (playerCurrentSize_ != 0 || playerCurrentPhysicsType_ == 0x03 ||
            playerCurrentState_ == 0x0B) {
            return;
        }
        const uint32_t oam = kOAMBuffer + y;
        uint8_t size = 0x02;
        if (playerFacingDirection_ != 0x02) {
            uint8_t x = bus_.Read8(oam + 0x04 * 4); // $0810,y
            if (x < 0x08) {
                size = 0x03;
            }
            bus_.Write8(oam + 0x04 * 4, static_cast<uint8_t>(x - 0x08));
        }
        bus_.Write8(kOAMTileSizeBuffer + 0x04 * 4 + y, size); // $0C10,y
        bus_.Write8(oam + 0x04 * 4 + 2,                       // $0812,y
                    // 8-bit: `SEC / SBC #$28 / LSR / LSR / CLC / ADC #$08`, so a
                    // pose below $28 wraps (0 gives $3E; as an int it gave $FE).
                    static_cast<uint8_t>((static_cast<uint8_t>(playerCurrentPose_ - 0x28) >> 2) + 0x08));
        const uint8_t lower = bus_.Read8(oam + 0x06 * 4 + 1); // $0819,y
        if (lower >= 0xF0) {
            bus_.Write8(oam + 0x04 * 4 + 1, 0xF0);
        }
        bus_.Write8(oam + 0x06 * 4 + 1, 0xF0);
        return;
    }
    playerCurrentPose_ = ComputePlayerPose(); // CODE_0DF7AD
    DrawPlayerAndHideOffscreenTiles();
}

// CODE_0DF7BC..CODE_0DF858: the shared tail -- the forced and pipe poses,
// the four tile rows, the fireball pose, and hiding whatever is off screen.
void Game::DrawPlayerAndHideOffscreenTiles() {
    // `LDA $03CE / BNE CODE_0DF7D7`, and CODE_0DF7D7 is the store the pipe
    // arm falls into, so a non-zero $03CE *is* the pose.
    const uint8_t forcedPose = ReadRam(0x03CE);
    if (forcedPose != 0) {
        playerCurrentPose_ = forcedPose;
    } else if (ReadRam(0x0218) != 0) {
        // Inside a pipe, the player is drawn crouched.
        playerCurrentPose_ = (playerCurrentSize_ != 0) ? kPose_InPipeSmall : kPose_InPipeBig;
    }
    // CODE_0DF7DA. CODE_0DFCAF follows, and does nothing: a LDY and a
    // chain of compares that all reach its RTS.
    DrawPlayerTiles(0x04);

    // At the camera's left edge the player's lower tiles are forced small
    // so they do not wrap around the screen.
    if (scratch02_ == 0x03) {
        const bool carry = playerXPosLo_ >= static_cast<uint8_t>(scratch0042_ & 0xFF);
        const uint8_t high = static_cast<uint8_t>(playerXPosHi_ -
                                                  static_cast<uint8_t>(scratch0042_ >> 8) - (carry ? 0 : 1));
        if (high != 0) {
            for (uint32_t slot = 0x34; slot <= 0x3A; slot += 2) {
                bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x01);
            }
        }
    }
    // CODE_0DF802: the frames just after a fireball is thrown.
    if (unknownRAM0711_ != 0) {
        const uint8_t remaining = timers0788_[0x01]; // $0789
        const uint8_t pose = unknownRAM0711_;
        unknownRAM0711_ = 0x00;
        if (remaining < pose) {
            unknownRAM0711_ = remaining;
            if (playerCurrentPhysicsType_ != 0x01) {
                playerCurrentPose_ = kPoseBaseTile[0x07];
            }
            uint8_t rows = 0x04;
            if (playerXSpeed_ != 0 || controllerLeftRightHeld_ != 0) {
                rows = 0x03;
            }
            DrawPlayerTiles(rows);
        }
    }
    // CODE_0DF832: hide the rows the offscreen bits say are outside the
    // screen, from the bottom row upwards.
    uint8_t bits = static_cast<uint8_t>(ReadRam(0x03D0) >> 4);
    uint16_t y = static_cast<uint16_t>(bus_.Read8(kSpriteOAMIndexTable) + 0x18);
    for (int row = 3; row >= 0; --row) {
        const bool hide = (bits & 0x01) != 0; // `LSR $00`
        bits = static_cast<uint8_t>(bits >> 1);
        scratch00_ = bits;
        if (hide) {
            // CODE_0DEB8A: both tiles of the pair go off screen.
            bus_.Write8(kOAMBuffer + y + 0x05, 0xF0);
            bus_.Write8(kOAMBuffer + y + 0x01, 0xF0);
        }
        y = static_cast<uint16_t>(y - 0x08);
    }
    CopyPlayerOAMForPipe();
}

// CODE_0DFCCC: while the player is inside a pipe their OAM slots are
// copied to the back of the table so the pipe draws over them. SMB1's
// CODE_03FCB6, the same slots ($34 -> $78) under SMBLL's raw addresses.
void Game::CopyPlayerOAMForPipe() {
    if (unknownRAM0E4E_ == 0) {
        return;
    }
    for (uint32_t i = 0; i < 0x20; ++i) {
        bus_.Write8(kOAMBuffer + 0x78 * 4 + i, bus_.Read8(kOAMBuffer + 0x34 * 4 + i));
    }
    for (uint32_t slot = 0x34; slot <= 0x3B; ++slot) {
        bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
    }
    for (uint32_t i = 0; i < 8; ++i) {
        bus_.Write8(kOAMTileSizeBuffer + (0x78 + i) * 4,
                    bus_.Read8(kOAMTileSizeBuffer + (0x34 + i) * 4));
    }
}

// ---------------------------------------------------------------------------
// CODE_0FE5A4: the four puffs of dust SMAS adds under a skidding player.
// Four independent counters staggered four frames apart, each running
// tile $D0 -> $E0 -> $E1 over twelve frames. Identical to SMB1's
// CODE_05D7A1; its tables DATA_0FE598/DATA_0FE59C/DATA_0FE5A0 are
// byte-identical too.
// ---------------------------------------------------------------------------

void Game::RunSkidDustAnimation() {
    if (unknownRAM0E40_ == 0) {
        // DATA_0FE5A0: only the first counter starts at zero.
        constexpr uint8_t kStagger[4] = {0x00, 0xFC, 0xF8, 0xF4};
        for (int x = 3; x >= 0; --x) {
            skidDustFrame_[x] = kStagger[x];
        }
        ++unknownRAM0E40_;
    }

    constexpr uint8_t kDustTiles[4] = {0xD0, 0xE0, 0xE1, 0xFC}; // DATA_0FE59C
    uint32_t y = 0x30; // OAM slots $0C-$0F
    for (int x = 3; x >= 0; --x) {
        uint8_t frame = skidDustFrame_[x];
        bool visible = false;
        if (!IsNegative(frame)) {
            if (frame == 0) {
                // CODE_0FE618 leaves the puff's Y in A, and the `LSR LSR`
                // after it works on *that*, not on the counter, so the
                // first frame of each puff is always hidden.
                frame = PlaceSkidDustPuff(static_cast<uint8_t>(x));
            }
            const uint8_t step = static_cast<uint8_t>(frame >> 2);
            if (step < 0x03) {
                bus_.Write8(kOAMBuffer + y + 2, kDustTiles[step]);
                bus_.Write8(kOAMBuffer + y + 3, 0x38);
                bus_.Write8(kOAMBuffer + y + 0,
                            static_cast<uint8_t>(skidDustXPos_[x] - unknownRAM071C_));
                bus_.Write8(kOAMBuffer + y + 1, skidDustYPos_[x]);
                visible = true;
            }
        }
        if (!visible) {
            // CODE_0FE608: SMBLL's is an unconditional `LDA #$F8` -- only
            // SMB1's copy has the USA $F0 / J $F8 arms.
            bus_.Write8(kOAMBuffer + y + 1, 0xF8);
        }
        y += 4;
        ++skidDustFrame_[x];
    }

    // Thirty-two frames after the first puff started, the whole animation
    // is over and can be re-armed.
    if ((skidDustFrame_[0] & 0x20) != 0) {
        unknownRAM0E40_ = 0;
        unknownRAM0E41_ = 0;
    }
}

// CODE_0FE618: where one puff appears -- just behind the player's feet,
// and only a genuine skid pose ($18 or $78) puts it on screen.
uint8_t Game::PlaceSkidDustPuff(uint8_t index) {
    constexpr uint8_t kDustYOffset = 0x18; // DATA_0FE598's first byte
    const uint8_t behind = ((playerFacingDirection_ & 0x01) != 0) ? 0x06 : 0x02;
    skidDustXPos_[index] = static_cast<uint8_t>(playerXPosLo_ + behind);

    if (playerCurrentPose_ != 0x18 && playerCurrentPose_ != 0x78) {
        skidDustYPos_[index] = 0xF8; // CODE_0FE64D: off screen
        return 0xF8;
    }
    // A couple of pixels of jitter from the RNG ($07B8), and two ADCs that
    // chain their carry.
    bool carry = true;
    uint8_t value = SubWithBorrow(static_cast<uint8_t>(randomBytes_[1] & 0x04), 0x02, carry);
    carry = false;
    value = AddWithCarry(value, ReadRam(kTblScreenY), carry);
    value = AddWithCarry(value, kDustYOffset, carry);
    skidDustYPos_[index] = value;
    return value;
}

} // namespace Games::SMBLL
