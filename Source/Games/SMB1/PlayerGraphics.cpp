// CODE_03F710 (line 17569) and the pose machinery under it: pick the
// player's animation frame from their state, speed and physics, write
// the eight OAM tiles it needs, and queue the 256-byte graphics upload
// that puts that frame's tiles in VRAM.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
//
// This is also where the scroll trigger comes from: CODE_03FB58 copies
// the player's on-screen X into $0755, which CODE_03AE4E compares
// against $50 and $70 to decide whether the level scrolls. Nothing else
// in the game writes it.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

// DATA_03F62E (line 17543), verified byte-exact against rom/: the tile
// number each animation frame starts at. 0-7 are the small player's
// frames, 8-15 the big player's (CODE_03FC41 adds the 8).
constexpr uint8_t kPoseBaseTile[16] = {
    0x20, 0x28, 0xC8, 0x18, 0x00, 0x40, 0x50, 0x58,
    0x80, 0x88, 0xB8, 0x78, 0x60, 0xA0, 0xB0, 0xB8,
};

// DATA_03FC4C (line 18321), verified against rom/: the two ten-step
// grow/shrink animations (small player first, then big).
constexpr uint8_t kSizeChangeFrames[20] = {
    0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x02, 0x00, 0x01, 0x02,
    0x02, 0x00, 0x02, 0x00, 0x02, 0x00, 0x02, 0x00, 0x02, 0x00,
};

// SMB1_UncompressedGFX_Player_Mario ($0A8000, in the manifest). Luigi's
// block is $4000 higher, which is what CODE_04D800's `ORA #$40` on the
// pointer's middle byte does.
constexpr uint32_t kROM_PlayerGraphics = 0x0A8000;
constexpr uint32_t kLuigiGraphicsOffset = 0x4000;
constexpr uint16_t kPlayerVRAMAddress = 0x6000;
constexpr uint16_t kPlayerGraphicsUploadSize = 0x0100;

constexpr uint8_t kSound0061_TurnAround = 0x02;

inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_03FBA2 (line 18196): the animation frame for the player's current
// physics. Returns the pose (a tile number from DATA_03F62E).
// ---------------------------------------------------------------------------

uint8_t Game::ComputePlayerPose() {
    uint8_t frame;
    switch (playerCurrentPhysicsType_) {
        case 0x03: { // CODE_03FBF6: on a vine
            if (playerYSpeed_ == 0) {
                return SimplePose(0x05);
            }
            return AnimatedPose(0x05, 0x02); // CODE_03FC1D
        }
        case 0x02: // CODE_03FBE8: falling
            return AnimatedPose(0x04, 0x00);
        case 0x01: // jumping
            if (underwaterLevelFlag_ != 0) {
                // CODE_03FC01: the swimming stroke.
                frame = 0x01;
                if (timers0788_[0x02] != 0 || unknownRAM070D_ != 0) {
                    return AnimatedPose(frame, 0x03);
                }
                // `LDA ControllerABXYHeld / ASL / BCS`: the ASL moves bit 7
                // into the carry, and bit 7 is the jump button after the
                // controller remap. This tested bit 6 (run) until
                // 2026-09-23; found porting SMBLL's identical CODE_0DFBB8.
                if ((controllerABXYHeld_ & 0x80) != 0) {
                    return AnimatedPose(frame, 0x03);
                }
                return AnimatedPose(frame, 0x00); // CODE_03FC13
            }
            frame = (playerIsDuckingFlag_ != 0) ? 0x06 : 0x00;
            return SimplePose(frame);
        default: { // CODE_03FBC0: on the ground
            if (playerIsDuckingFlag_ != 0) {
                return SimplePose(0x06);
            }
            if (playerXSpeed_ == 0 && controllerLeftRightHeld_ == 0) {
                return SimplePose(0x02); // standing still
            }
            // CODE_03FBC0's tail. Note which way round these go: the
            // *skid* is the one that does not animate. The ROM falls to
            // CODE_03FBEF (frame 4, animated over three sub-frames via
            // CODE_03FC19) whenever the speed is under $09 *or* the
            // facing agrees with the direction of travel -- that is the
            // ordinary walk/run cycle -- and only reaches `INY` (frame
            // 3, CODE_03FBDE's SimplePose) when he is moving at $09 or
            // more against his facing.
            if (absoluteXSpeed_ >= 0x09 &&
                (movementDirection_ & playerFacingDirection_) == 0) {
                return SimplePose(0x03); // the turn-around frame
            }
            return AnimatedPose(0x04, 0x03); // CODE_03FBEF -> CODE_03FC19
        }
    }
}

// CODE_03FBDE: a frame that does not animate -- the walk cycle resets.
uint8_t Game::SimplePose(uint8_t frame) {
    uint8_t index = ApplySizeToPose(frame);
    unknownRAM070D_ = 0x00;
    return kPoseBaseTile[index & 0x0F];
}

// CODE_03FC1F/CODE_03FC13: a frame that steps through `frameCount` sub-
// frames at the animation speed in $070C.
uint8_t Game::AnimatedPose(uint8_t frame, uint8_t frameCount) {
    uint8_t index = ApplySizeToPose(frame);
    if (frameCount == 0) {
        // CODE_03FC13: no stepping, just the current sub-frame.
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

// CODE_03FC41: the big player's frames live 8 entries further in.
uint8_t Game::ApplySizeToPose(uint8_t frame) {
    if (playerCurrentSize_ != 0) {
        return static_cast<uint8_t>(frame + 0x08);
    }
    return frame;
}

// CODE_03FC80: base tile + sub-frame * 8.
uint8_t Game::PoseWithSubFrame(uint8_t subFrame, uint8_t index) {
    return static_cast<uint8_t>((subFrame << 3) + kPoseBaseTile[index & 0x0F]);
}

// ---------------------------------------------------------------------------
// CODE_03FC60 (line 18327): the grow/shrink animation.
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
        // CODE_03FC76: the small player's half of the table, scaled off
        // frame $0F.
        return PoseWithSubFrame(kSizeChangeFrames[step % 20], 0x0F);
    }
    // CODE_03FC87: the big player's half picks between two whole frames.
    uint8_t index = (kSizeChangeFrames[(step + 0x0A) % 20] != 0) ? 0x09 : 0x01;
    return kPoseBaseTile[index];
}

// ---------------------------------------------------------------------------
// CODE_03FB58 (line 18160): write `rows` pairs of OAM tiles for the
// current pose, and record the player's screen X in $0755 on the way.
// ---------------------------------------------------------------------------

void Game::DrawPlayerTiles(uint8_t rows) {
    scratch07_ = rows;
    const uint8_t screenX = ReadRam(0x03AD);
    unknownRAM0755_ = screenX; // the scroll trigger CODE_03AE4E reads
    scratch05_ = screenX;
    scratch02_ = ReadRam(0x03B8);
    scratch03_ = playerFacingDirection_;
    SetupPlayerGraphicsUpload(); // CODE_04D800
    scratch04_ = unknownRAM0256_;
    DrawPlayerTileRows(static_cast<uint8_t>(playerCurrentPose_ & 0x07),
                       bus_.Read8(kSpriteOAMIndexTable));
}

// CODE_03FB7E: the loop on its own. DATA_03F63E is `00 01 02 03 04 05 06
// 07` repeated, so the pair for each row is just (index & 7) and
// (index + 1 & 7); the pose's own eight tiles are uploaded to a fixed
// VRAM slot, so the OAM tile numbers never leave 0-7. The level-preview
// screen jumps straight in here with its own X and Y (SMB1_DrawLevel
// PreviewSprites), which is why this is not folded into the caller.
uint16_t Game::DrawPlayerTileRows(uint8_t tileIndex, uint16_t oamOffset) {
    uint8_t tile = tileIndex;
    uint16_t y = oamOffset;
    for (uint8_t row = 0; row < scratch07_; ++row) {
        scratch00_ = static_cast<uint8_t>(tile & 0x07);
        const uint8_t second = static_cast<uint8_t>((tile + 1) & 0x07);
        scratch01_ = second; // CODE_03F30E: `STA $01` (unwritten until 2026-09-23)
        WriteOAMTilePair(y, scratch00_, second);
        y = static_cast<uint16_t>(y + 0x08);
        tile = static_cast<uint8_t>(tile + 2);
    }
    // CODE_03FB8E: the player standing at the very right of the screen
    // gets their lower half forced to the small OAM size.
    if (scratch05_ >= 0xF8) {
        for (uint32_t slot = 0x34; slot <= 0x3A; slot += 2) {
            bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x01);
        }
    }
    // CODE_03FB7E leaves Y past the rows it drew; CODE_03F885 reads it.
    return y;
}

// CODE_03FF4E (line 18797): one row of the player -- two 8x8 tiles side
// by side, mirrored when the player faces left.
void Game::WriteOAMTilePair(uint16_t y, uint8_t leftTile, uint8_t rightTile) {
    // `SMB1_OAMBuffer[$n].Field,y` is $0800 + n*4 + field + y: the
    // struct index scales by four, the register offset does not.
    const uint32_t oam = kOAMBuffer + y;
    uint8_t properties;
    if ((scratch03_ & 0x02) != 0) { // LSR LSR: facing left
        bus_.Write8(oam + 0x04 + 2, leftTile);  // slot+1 tile
        bus_.Write8(oam + 0x00 + 2, rightTile); // slot+0 tile
        properties = 0x40;                      // horizontal flip
    } else {
        bus_.Write8(oam + 0x00 + 2, leftTile);
        bus_.Write8(oam + 0x04 + 2, rightTile);
        properties = 0x00;
    }
    properties = static_cast<uint8_t>(properties | scratch04_);
    bus_.Write8(oam + 0x00 + 3, properties);
    bus_.Write8(oam + 0x04 + 3, properties);
    bus_.Write8(oam + 0x00 + 1, scratch02_);
    bus_.Write8(oam + 0x04 + 1, scratch02_);
    bus_.Write8(oam + 0x00 + 0, scratch05_);
    bus_.Write8(oam + 0x04 + 0, static_cast<uint8_t>(scratch05_ + 0x08));
    scratch02_ = static_cast<uint8_t>(scratch02_ + 0x08);
}

// ---------------------------------------------------------------------------
// CODE_04D800 (line 23487): point the per-frame graphics upload at this
// pose's 256 bytes of tiles.
// ---------------------------------------------------------------------------

void Game::SetupPlayerGraphicsUpload() {
    if (unknownRAM0BA5_ != 0) {
        return;
    }
    if (playerCurrentPose_ == 0x18 || playerCurrentPose_ == 0x78) {
        // The skid frame asks for its sound every eight frames.
        if ((frameCounter_ & 0x07) == 0 && soundCh2_ == 0) {
            soundCh2_ = kSound0061_TurnAround;
        }
    }
    unknownRAM028E_ = 0x01;
    uint32_t pointer = kROM_PlayerGraphics +
                       (static_cast<uint32_t>(playerCurrentPose_ >> 3) << 8);
    if (unknownRAM0EC2_ != 0) {
        pointer |= kLuigiGraphicsOffset;
    }
    playerGraphicsPointer_ = pointer;
    playerVRAMAddress_ = kPlayerVRAMAddress;
    playerGraphicsUploadSize_ = kPlayerGraphicsUploadSize;
}

// ---------------------------------------------------------------------------
// CODE_03F710 (line 17569): the whole per-frame player draw.
// ---------------------------------------------------------------------------

void Game::UploadPlayerPose() {
    if (unknownRAM0E41_ != 0) {
        RunSkidDustAnimation();
    } else if (playerCurrentPose_ == 0x18 || playerCurrentPose_ == 0x78) {
        ++unknownRAM0E41_;
        unknownRAM0E40_ = 0x00;
        RunSkidDustAnimation();
    }
    // CODE_03F736: after being hurt the player flickers every other frame.
    if (playerCurrentState_ != 0x03 && timers0788_[0x26] != 0 && (frameCounter_ & 0x01) != 0) {
        return;
    }
    // CODE_03F746
    if (playerCurrentState_ == 0x0B) {
        playerCurrentPose_ = kPoseBaseTile[0x0E]; // CODE_03F7B9: the death frame
        DrawPlayerAndHideOffscreenTiles();
        return;
    }
    if (playerSizeChangeAnimationFlag_ != 0) {
        playerCurrentPose_ = ComputeSizeChangePose(); // CODE_03F7B4
        DrawPlayerAndHideOffscreenTiles();
        return;
    }
    if (underwaterLevelFlag_ != 0 && playerCurrentPhysicsType_ != 0x00) {
        // CODE_03F75B: swimming draws normally first, then patches the
        // small player's lower tiles into the one-tile swim frame.
        playerCurrentPose_ = ComputePlayerPose();
        DrawPlayerAndHideOffscreenTiles();
        if (playerCurrentSize_ != 0) {
            return;
        }
        uint16_t y = bus_.Read8(kSpriteOAMIndexTable);
        if ((playerFacingDirection_ & 0x01) == 0) {
            y = static_cast<uint16_t>(y + 4);
        }
        const uint32_t oam = kOAMBuffer + y;
        uint8_t size = 0x02;
        if (playerFacingDirection_ != 0x02) {
            uint8_t x = bus_.Read8(oam + 0x04 * 4);       // [$04].XDisp,y
            if (x < 0x08) {
                size = 0x03;
            }
            bus_.Write8(oam + 0x04 * 4, static_cast<uint8_t>(x - 0x08));
        }
        bus_.Write8(kOAMTileSizeBuffer + 0x04 * 4 + y, size); // [$04].Slot,y
        bus_.Write8(oam + 0x04 * 4 + 2,                       // [$04].Tile,y
                    // 8-bit: `SEC / SBC #$28 / LSR / LSR / CLC / ADC #$08`, so a
                    // pose below $28 wraps (0 gives $3E; as an int it gave $FE).
                    static_cast<uint8_t>((static_cast<uint8_t>(playerCurrentPose_ - 0x28) >> 2) + 0x08));
        uint8_t lower = bus_.Read8(oam + 0x06 * 4 + 1);       // [$06].YDisp,y
        if (lower >= 0xF0) {
            bus_.Write8(oam + 0x04 * 4 + 1, 0xF0);
        }
        bus_.Write8(oam + 0x06 * 4 + 1, 0xF0);
        return;
    }
    playerCurrentPose_ = ComputePlayerPose(); // CODE_03F7AF
    DrawPlayerAndHideOffscreenTiles();
}

// CODE_03F7BE..CODE_03F859: the shared tail -- the pipe override, the
// four tile rows, the fireball pose, and hiding whatever is off screen.
void Game::DrawPlayerAndHideOffscreenTiles() {
    // CODE_03F7C1: `LDA $03CE / BNE CODE_03F7D9`, and CODE_03F7D9 is the
    // `STA Player_CurrentPose` the pipe arm falls into -- so A is still
    // $03CE's own value there and the byte *is* the pose. Treating the
    // branch as "leave the pose alone" threw away every forced pose in
    // the game: the peace sign the player throws in the castle doorway
    // (CODE_05CBE5 drives $03CE from $F8 to $F0, $E8/$E0 when big) and
    // the poses Toad's per-world scenes set from bank $04.
    const uint8_t forcedPose = ReadRam(0x03CE);
    if (forcedPose != 0) {
        playerCurrentPose_ = forcedPose;
    } else if (ReadRam(0x0218) != 0) {
        // CODE_03F7C9: inside a pipe, the player is drawn crouched.
        playerCurrentPose_ = (playerCurrentSize_ != 0) ? 0xE0 : 0xD8;
    }
    // CODE_03F7DC
    DrawPlayerTiles(0x04);

    // CODE_03F7E9: at the camera's left edge the player's lower tiles
    // are forced small so they do not wrap around the screen.
    if (scratch02_ == 0x03) {
        bool carry = true;
        uint8_t low = static_cast<uint8_t>(playerXPosLo_ - static_cast<uint8_t>(scratch0042_ & 0xFF));
        carry = playerXPosLo_ >= static_cast<uint8_t>(scratch0042_ & 0xFF);
        uint8_t high = static_cast<uint8_t>(playerXPosHi_ -
                                            static_cast<uint8_t>(scratch0042_ >> 8) - (carry ? 0 : 1));
        (void)low;
        if (high != 0) {
            for (uint32_t slot = 0x34; slot <= 0x3A; slot += 2) {
                bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x01);
            }
        }
    }
    // CODE_03F804: the frames just after a fireball is thrown.
    if (unknownRAM0711_ != 0) {
        uint8_t remaining = timers0788_[0x01]; // $0789
        uint8_t pose = unknownRAM0711_;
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
    // CODE_03F834: hide the rows the offscreen bits say are outside the
    // screen, from the bottom row upwards.
    uint8_t bits = static_cast<uint8_t>(ReadRam(0x03D0) >> 4);
    uint16_t y = static_cast<uint16_t>(bus_.Read8(kSpriteOAMIndexTable) + 0x18);
    for (int row = 3; row >= 0; --row) {
        if ((bits & 0x01) != 0) {
            // CODE_03EC42: both tiles of the pair go off screen.
            bus_.Write8(kOAMBuffer + y + 0x01, 0xF0); // [$00].YDisp,y
            bus_.Write8(kOAMBuffer + y + 0x05, 0xF0); // [$01].YDisp,y
        }
        bits = static_cast<uint8_t>(bits >> 1);
        y = static_cast<uint16_t>(y - 0x08);
    }
    CopyPlayerOAMForPipe();
}

// CODE_03FCB6 (line 18370): while the player is inside a pipe their OAM
// slots are copied to the back of the table so the pipe draws over them.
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
// CODE_05D7A1 (line 33060): the four puffs of dust SMAS adds under a
// skidding player. Four independent counters staggered four frames
// apart, each running tile $D0 -> $E0 -> $E1 over twelve frames.
// ---------------------------------------------------------------------------

void Game::RunSkidDustAnimation() {
    if (unknownRAM0E40_ == 0) {
        // CODE_05D7C2: DATA_05D79D ($05D79D, verified against rom/).
        // Only the first counter starts at zero; the others wait.
        constexpr uint8_t kStagger[4] = {0x00, 0xFC, 0xF8, 0xF4};
        for (int x = 3; x >= 0; --x) {
            skidDustFrame_[x] = kStagger[x];
        }
        ++unknownRAM0E40_;
    }

    // CODE_05D7D1: DATA_05D799 ($05D799, verified against rom/).
    constexpr uint8_t kDustTiles[4] = {0xD0, 0xE0, 0xE1, 0xFC};
    uint32_t y = 0x30; // OAM slots $0C-$0F
    for (int x = 3; x >= 0; --x) {
        uint8_t frame = skidDustFrame_[x];
        bool visible = false;
        if (!IsNegative(frame)) {
            if (frame == 0) {
                // CODE_05D815 leaves the puff's Y in A, and the `LSR LSR`
                // below then works on *that*, not on the counter. So the
                // first frame of each puff is always hidden. Faithful to
                // the ROM.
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
            bus_.Write8(kOAMBuffer + y + 1, 0xF0); // USA; the J builds use $F8
        }
        y += 4;
        ++skidDustFrame_[x];
    }

    // CODE_05D7AE: thirty-two frames after the first puff started, the
    // whole animation is over and can be re-armed.
    if ((skidDustFrame_[0] & 0x20) != 0) {
        unknownRAM0E40_ = 0;
        unknownRAM0E41_ = 0;
    }
}

// CODE_05D815: where one puff appears. It sits just behind the player's
// feet, and only a genuine skid pose ($18 or $78) puts it on screen.
uint8_t Game::PlaceSkidDustPuff(uint8_t index) {
    // DATA_05D795 ($05D795, verified against rom/): the puff sits $18
    // below the player's own screen row.
    constexpr uint8_t kDustYOffset = 0x18;
    const uint8_t behind = ((playerFacingDirection_ & 0x01) != 0) ? 0x06 : 0x02;
    skidDustXPos_[index] = static_cast<uint8_t>(playerXPosLo_ + behind);

    if (playerCurrentPose_ != 0x18 && playerCurrentPose_ != 0x78) {
        skidDustYPos_[index] = 0xF8; // CODE_05D84A: off screen
        return 0xF8;
    }
    // A couple of pixels of jitter from the RNG.
    bool carry = true;
    uint8_t value = SubWithBorrow(static_cast<uint8_t>(randomBytes_[1] & 0x04), 0x02, carry);
    carry = false;
    value = AddWithCarry(value, ReadRam(kTblScreenY), carry);
    value = AddWithCarry(value, kDustYOffset, carry);
    skidDustYPos_[index] = value;
    return value;
}

} // namespace Games::SMB1
