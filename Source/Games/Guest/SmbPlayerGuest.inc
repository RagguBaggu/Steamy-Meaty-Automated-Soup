// SMB1 or The Lost Levels as a guest player's game (Games/Guest/Player.h,
// R6.3): this game's Mario or Luigi playing another game's level as
// himself. Included into each game's namespace by its GuestPlayer.cpp,
// after its traits (SmbPlayerHost.inc's, and kGuestSolidTile,
// kGuestBlockTile, kGuestHiddenTile, kGuestStompBounce). The two games'
// player code has the same RAM layout and routine names, so one text serves
// both; the comments name SMB1's routines. Not in the cartridge: only
// Guest/SmbPlayerEngine.cpp's second machine calls any of it.
//
// A Game on a Soup::Bus of its own (the cartridge's ROM copied in) runs the
// player's half of Gameplay with guestPlayerEngine_ set, which in its own
// code does three things: PlayerNormalBody skips ScrollLevel and the fall
// out of the level (the camera and the pits are the host's), CollectCoinTile
// reports the coin instead of counting it, and BumpBlock reports the block
// instead of bumping it (the host bumps its own). Around it, each frame:
//  - the camera: X is the host's, written where ScrollScreenBy leaves it;
//    Y is the band's top, a whole metatile, which SMB1's one-screen levels
//    never had -- 0 in an SMB1 or Lost Levels host.
//  - the level: the $0500 metatile buffer for the camera's two pages,
//    filled from the host's terrain with this game's own metatiles for each
//    kind (a used block for solid ground, a ? block, a coin, the vine, an
//    invisible block), so its own collision does the native thing;
//  - the controllers, into both players' halves, then the controller-type
//    remap (ApplyControllerTypeRemap);
//  - the main loop's own bookkeeping first (DecrementTimers, the frame
//    counter), then the player's state (normal, grow, shrink, the size
//    change's tail), his fireballs and breath, his pose (UploadPlayerPose:
//    the OAM and the per-frame pose upload) and the star's palette cycle.
// Drawing: the OAM, converted to the host's screen, from a GuGFX bank with
// the global sprite tiles, the pose's 256 bytes at VRAM $6000 (where the
// VBlank puts them) and the palette mirror's sprite half.

namespace {

// DATA_03F62E's frame indexes, as ComputePlayerPose uses them.
constexpr uint8_t kGuestPoseStand = 0x02;
constexpr uint8_t kGuestPoseWalk = 0x04;
constexpr uint8_t kGuestPoseClimb = 0x05;
constexpr uint8_t kGuestPoseDeath = 0x0E; // CODE_03F7B9's
constexpr int kGuestWalkFrameLength = 6;  // frames per step of a host-owned walk
constexpr uint8_t kGuestSpring = 0xF9;    // StartSpringboard's $06DB, and SpringboardMain's tall launch
constexpr uint8_t kGuestSpringTall = 0xF4;
constexpr uint8_t kGuestPlayerOam = 0x2E; // $0256: priority 2, palette 7 (SetPlayerColorMath)
constexpr uint32_t kGuestPoseVram = 0x6000; // CODE_04D800's upload: VRAM word $6000, 256 bytes
constexpr uint32_t kGuestPoseBytes = 0x100;
constexpr uint8_t kGuestPlayerObsel = 0x03; // Game.cpp's $2101: 8x8/16x16, base $6000

} // namespace

void Game::GuestPlayerEngineInit(uint8_t character) {
    // A level in play (the guest enemies' GuestInitialize), with its player
    // handed control: PlayerState00_EnterLevelSetup's and CODE_03AFCF's
    // writes.
    GuestInitialize();
    currentCharacter_ = character; // his palette (SetLevelPalette), The Lost Levels' Luigi's physics
    unknownRAM0EC2_ = character;   // his graphics (SetupPlayerGraphicsUpload)
    playerCurrentState_ = 0x08;
    playerCurrentPhysicsType_ = 0x00;
    playerFacingDirection_ = 0x01;
    playerYPosHi_ = 0x01;
    playerYPosLo_ = 0xB0;
    fallingGravity_ = 0x28;
    enabledJoypadMask_ = 0xFF;
    unknownRAM0256_ = kGuestPlayerOam;
    playerCurrentSize_ = 0x01;
    playerCurrentPowerUp_ = 0x00;
    SetLevelPalette();
}

void Game::GuestPlayerEngineBegin(uint8_t powerUp, uint8_t frameCounter) {
    playerCurrentPowerUp_ = static_cast<uint8_t>(std::min<int>(powerUp, 2));
    playerCurrentSize_ = playerCurrentPowerUp_ != 0 ? 0x00 : 0x01;
    frameCounter_ = frameCounter;
    SetLevelPalette();
}

void Game::GuestPlayerEngineBand(const Guest::PlayerHostView& view) {
    // The band's top follows the host's camera by whole metatiles; he keeps
    // his world Y when it moves.
    const int bandTop = view.cameraY & ~0x0F;
    if (bandTop != gpeBandTop_) {
        const int y = ((playerYPosHi_ << 8) | playerYPosLo_) - (bandTop - gpeBandTop_);
        playerYPosHi_ = static_cast<uint8_t>(y >> 8);
        playerYPosLo_ = static_cast<uint8_t>(y);
        // And his fireballs, in flight or bursting, keep theirs: left alone,
        // one thrown just before SMB2's vertical camera moved jumped the whole
        // move.
        for (uint8_t i = 0; i < 2; ++i) {
            if (fireballState_[i] == 0x00) continue;
            const auto slot = static_cast<uint8_t>(kSlotFireSpr + i);
            const int fy = ((SlotRead(kTblYPosHi, slot) << 8) | SlotRead(kTblYPosLo, slot)) - (bandTop - gpeBandTop_);
            SlotWrite(kTblYPosHi, slot, static_cast<uint8_t>(fy >> 8));
            SlotWrite(kTblYPosLo, slot, static_cast<uint8_t>(fy));
        }
        gpeBandTop_ = bandTop;
    }
    gpeHostCameraY_ = view.cameraY;
    gpeOamOrder_ = view.oamOrder;
    // The camera, as ScrollScreenBy and ComputeRightEdgeScreen leave it.
    const int cameraX = std::clamp(view.cameraX, 0, 0xFF00);
    const int rightEdge = cameraX + 0xFF;
    layer1XPosHi_ = static_cast<uint8_t>(cameraX >> 8);
    unknownRAM071C_ = static_cast<uint8_t>(cameraX);
    layer1XPosLo_ = static_cast<uint8_t>(cameraX);
    unknownRAM071B_ = static_cast<uint8_t>(rightEdge >> 8);
    unknownRAM071D_ = static_cast<uint8_t>(rightEdge);
    scratch0042_ = static_cast<uint16_t>(cameraX);
    // A whole level underwater swims (SetJumpAndGravityValues, the pose) --
    // and so does a water cell of the host's, where his body is (R6.5: an
    // SMB3 host's water). Rising out of it with the jump button held, he
    // takes his own jump off the surface (SMB1 has no surface to leave; this
    // is the nearest, as SMB3's player hops out).
    const int px = (playerXPosHi_ << 8) | playerXPosLo_;
    const int py = ((playerYPosHi_ << 8) | playerYPosLo_) - 0x100 + gpeBandTop_; // (as State() reports him)
    const bool water = view.water || (view.tileAt && view.tileAt(px + 8, py + 0x18) == Guest::Tile::Water);
    if (gpeInWater_ && !water && static_cast<int8_t>(playerYSpeed_) < 0 && ((view.padHi | view.padLo) & 0x80) != 0) { // (B or A)
        playerYSpeed_ = 0xFC; // a standing jump's (DATA_03B4A4's first)
    }
    gpeInWater_ = water;
    currentLevelType_ = water ? 0x00 : 0x01;
    underwaterLevelFlag_ = water ? 0x01 : 0x00;
}

uint8_t Game::GuestPlayerEngineMetatile(Guest::Tile kind) const {
    switch (kind) {
        case Guest::Tile::Solid:
        case Guest::Tile::Top:
        case Guest::Tile::Quicksand: return kGuestSolidTile; // (no quicksand of their own: a floor)
        case Guest::Tile::Coin: return kGuestCoinA;
        case Guest::Tile::Block: return kGuestBlockTile;
        case Guest::Tile::Climb: return kGuestVineTile;
        case Guest::Tile::Hidden: return kGuestHiddenTile;
        default: return 0x00;
    }
}

void Game::GuestPlayerEngineFill(const Guest::PlayerHostView& view) {
    // The two pages from the camera's, each into its half of $0500 by the
    // page's parity: 13 rows from band Y $20, 16 columns, sampled at each
    // metatile's centre.
    const int firstPage = std::max(0, view.cameraX) >> 8;
    for (int page = firstPage; page <= firstPage + 1; ++page) {
        const uint32_t half = (page & 1) != 0 ? 0xD0 : 0x00;
        for (int row = 0; row < 13; ++row) {
            const int worldY = gpeBandTop_ + 0x20 + row * 16 + 8;
            for (int column = 0; column < 16; ++column) {
                const int worldX = page * 256 + column * 16 + 8;
                const Guest::Tile kind = view.tileAt ? view.tileAt(worldX, worldY) : Guest::Tile::Empty;
                wram_[0x0500 + half + static_cast<uint32_t>(row) * 16 + static_cast<uint32_t>(column)] =
                    GuestPlayerEngineMetatile(kind);
            }
        }
    }
}

void Game::GuestPlayerEnginePads(const Guest::PlayerHostView& view) {
    // The one controller in both players' halves (Gameplay copies the
    // current character's into player 1's), as the joypad poll leaves them.
    const uint8_t press1 = static_cast<uint8_t>((view.padHi ^ gpeLastHi_) & view.padHi);
    const uint8_t press2 = static_cast<uint8_t>((view.padLo ^ gpeLastLo_) & view.padLo);
    gpeLastHi_ = view.padHi;
    gpeLastLo_ = view.padLo;
    for (int p = 0; p < 2; ++p) {
        controllerHold1_[p] = view.padHi;
        controllerHold2_[p] = view.padLo;
        controllerPress1_[p] = press1;
        controllerPress2_[p] = press2;
    }
    ApplyControllerTypeRemap();
}

void Game::GuestPlayerEngineTakeSounds() {
    uint8_t* const channels[3] = {&soundCh1_, &soundCh2_, &soundCh3_};
    for (size_t i = 0; i < 3; ++i) {
        if (*channels[i] != 0) gpeSound_[i] = *channels[i];
        *channels[i] = 0x00;
    }
    musicCh1_ = 0x00;
}

void Game::GuestPlayerEngineStep(const Guest::PlayerHostView& view) {
    guestPlayerEngine_ = true;
    gpeSound_.fill(0);
    gpeBumped_.clear();
    gpeCoins_.clear();
    GuestPlayerEngineBand(view);
    GuestPlayerEngineFill(view);
    GuestPlayerEnginePads(view);

    // The main loop's bookkeeping before the game mode runs.
    DecrementTimers();
    ++frameCounter_;
    ResetSpriteOAM();

    // Gameplay's player half.
    if (playerCurrentPhysicsType_ == 0) {
        unknownRAM0E67_ = 0;
    }
    // The host's floor (R6.5). Neither game has ice or a conveyor: a
    // conveyor moves him a pixel a frame before his own move (his collision
    // still keeps him out of a wall), and on ice his X speed changes at a
    // quarter of its own rate, starting and stopping alike -- the nearest
    // to SMB2U's and SMB3's, whose ice is a slow start and a long slide. A
    // stop at a wall stays a stop.
    const int before = (playerXPosHi_ << 8) | playerXPosLo_; // (the conveyor's pixel is his move too: SMB1 scrolls by it)
    const Guest::Surface surface = playerCurrentPhysicsType_ == 0x00
                                       ? Guest::SurfaceUnder(view, before, ((playerYPosHi_ << 8) | playerYPosLo_) - 0x100 + gpeBandTop_)
                                       : Guest::Surface::Plain;
    if (surface == Guest::Surface::ConveyorLeft || surface == Guest::Surface::ConveyorRight) {
        const int x = before + (surface == Guest::Surface::ConveyorLeft ? -1 : 1);
        playerXPosHi_ = static_cast<uint8_t>(x >> 8);
        playerXPosLo_ = static_cast<uint8_t>(x);
    }
    const int speed0 = static_cast<int8_t>(playerXSpeed_) * 0x100 + playerSubXSpeed_;
    switch (playerCurrentState_) {
        case 0x09: PlayerState09_Grow(); break;
        case 0x0A: PlayerState0A_Shrink(); break;
        case 0x0C: PlayerState0C_SizeChangeTail(); break;
        default:
            playerCurrentState_ = 0x08;
            PlayerState08_Normal();
            break;
    }
    gpeDx_ = ((playerXPosHi_ << 8) | playerXPosLo_) - before;
    if (surface == Guest::Surface::Ice && playerCurrentState_ == 0x08 && !(playerXSpeed_ == 0 && (speed0 >= 0x200 || speed0 <= -0x200))) {
        const int speed1 = static_cast<int8_t>(playerXSpeed_) * 0x100 + playerSubXSpeed_;
        const int speed = speed0 + (speed1 - speed0) / 4;
        playerXSpeed_ = static_cast<uint8_t>(speed >> 8);
        playerSubXSpeed_ = static_cast<uint8_t>(speed);
    }
    ProcessPlayerFireballsAndBreath();
    ComputeOffscreenFlags(0, 0);
    ComputeScreenPosition(0, 0);
    UploadPlayerPose();
    // The star's palette cycle (Gameplay's tail), the music its own game's.
    if (timers0788_[kTimerStarPower] != 0) {
        uint8_t step = frameCounter_;
        if (timers0788_[kTimerStarPower] < 0x08) step = static_cast<uint8_t>(step >> 2);
        ApplyStarPowerPalette(step);
    } else {
        if (gpeStarShown_) SetLevelPalette();
        SetPlayerColorMath();
    }
    gpeStarShown_ = timers0788_[kTimerStarPower] != 0;
    copyOfControllerABXYHeld_ = controllerABXYHeld_;
    controllerLeftRightHeld_ = 0;
    GuestPlayerEngineTakeSounds();
    guestPlayerEngine_ = false;
}

void Game::GuestPlayerEnginePlace(int x, int y, bool facingRight, const Guest::PlayerHostView& view,
                                  Guest::PlayerEngine::PlaceStyle style) {
    using Pose = Guest::PlayerEngine::Pose;
    guestPlayerEngine_ = true;
    GuestPlayerEngineBand(view);
    const int oldX = (playerXPosHi_ << 8) | playerXPosLo_;
    const int oldY = (playerYPosHi_ << 8) | playerYPosLo_;
    const int bandY = 0x100 + (y - gpeBandTop_);
    playerXPosHi_ = static_cast<uint8_t>(x >> 8);
    playerXPosLo_ = static_cast<uint8_t>(x);
    playerYPosHi_ = static_cast<uint8_t>(bandY >> 8);
    playerYPosLo_ = static_cast<uint8_t>(bandY);
    playerXSpeed_ = 0x00;
    playerYSpeed_ = 0x00;
    playerSubYSpeed_ = 0x00;
    if (style.pose != Pose::Climb) playerFacingDirection_ = facingRight ? 0x01 : 0x02;
    // Out of a host-owned state he is back to normal, in the air: on the
    // ground his own collision lands him next frame -- a jump pressed then
    // is not a jump from thin air.
    playerCurrentState_ = 0x08;
    playerCurrentPhysicsType_ = 0x02;
    playerSizeChangeAnimationFlag_ = 0x00;
    freezeSpritesTimer_ = 0x00;
    gpeDx_ = 0;
    gpeSound_.fill(0);
    // His own frame for the host's state, drawn through the forced pose
    // ($03CE) DrawPlayerAndHideOffscreenTiles already honours.
    uint8_t pose = 0;
    switch (style.pose) {
        case Pose::Stand: pose = SimplePose(kGuestPoseStand); break;
        case Pose::Walk:
            gpeWalkTick_ = (gpeWalkTick_ + 1) % (kGuestWalkFrameLength * 3);
            pose = PoseWithSubFrame(static_cast<uint8_t>(gpeWalkTick_ / kGuestWalkFrameLength), ApplySizeToPose(kGuestPoseWalk));
            break;
        case Pose::Climb:
            pose = SimplePose(kGuestPoseClimb);
            if ((x != oldX || bandY != oldY) && (++gpeClimbTick_ & 0x07) == 0) {
                playerFacingDirection_ = playerFacingDirection_ == 0x01 ? 0x02 : 0x01;
            }
            break;
        case Pose::Dying: pose = PoseWithSubFrame(0, kGuestPoseDeath); break;
    }
    const uint8_t oam = unknownRAM0256_;
    unknownRAM0256_ = static_cast<uint8_t>((oam & 0xCF) | (style.behind ? 0x00 : 0x20));
    ResetSpriteOAM();
    ComputeOffscreenFlags(0, 0);
    ComputeScreenPosition(0, 0);
    WriteRam(0x03CE, pose);
    DrawPlayerAndHideOffscreenTiles();
    WriteRam(0x03CE, 0x00);
    unknownRAM0256_ = oam;
    guestPlayerEngine_ = false;
}

// CollectCoinTile: the coin is the host's to count; it goes from his band.
bool Game::GuestPlayerEngineCoin() {
    if (!guestPlayerEngine_) return false;
    gpeCoins_.push_back({lastProbeColumn_ * 16, gpeBandTop_ + 0x20 + lastProbeRow_ * 16});
    WriteRam(static_cast<uint16_t>((scratch06_ | (scratch07_ << 8)) + scratch02_), 0x00);
    return true;
}

// BumpBlock: the block is the host's to bump; his rise stops, as a bumped
// block's own routine stops it (BumpItemBlock's $00).
bool Game::GuestPlayerEngineBump() {
    if (!guestPlayerEngine_) return false;
    gpeBumped_.push_back({lastProbeColumn_ * 16, gpeBandTop_ + 0x20 + lastProbeRow_ * 16});
    playerYSpeed_ = 0x00;
    return true;
}

bool Game::GuestPlayerEngineHurt() {
    guestPlayerEngine_ = true;
    HurtOrKillPlayer();
    const bool died = playerCurrentState_ == 0x0B;
    if (died) {
        // The death is the host's from here (it places him, dying).
        playerCurrentState_ = 0x08;
        freezeSpritesTimer_ = 0x00;
    }
    GuestPlayerEngineTakeSounds();
    guestPlayerEngine_ = false;
    return died;
}

void Game::GuestPlayerEngineBounce() {
    // StompSprite's bounce, his own game's.
    playerYSpeed_ = kGuestStompBounce;
    playerSubYSpeed_ = 0x00;
    playerCurrentPhysicsType_ = 0x01;
}

void Game::GuestPlayerEngineGive(Guest::Item item) {
    // CollectPowerup's tail, his own game's (the sprite, its score and its
    // sound are the host's). CODE_03DF6C's writes, with the physics type a
    // power-up passes.
    const auto grow = [this](uint8_t state) {
        playerCurrentState_ = state;
        playerCurrentPhysicsType_ = 0x00;
        freezeSpritesTimer_ = 0xFF;
        unknownRAM0775_ = 0x00;
    };
    guestPlayerEngine_ = true;
    if (item == Guest::Item::Star) {
        timers0788_[kTimerStarPower] = 0x23;
    } else if (playerCurrentPowerUp_ == 0x00) {
        playerCurrentPowerUp_ = 0x01;
        grow(0x09);
    } else if (playerCurrentPowerUp_ == 0x01 && item == Guest::Item::FireFlower) {
        playerCurrentPowerUp_ = 0x02;
        SetLevelPalette();
        grow(0x0C);
    }
    GuestPlayerEngineTakeSounds();
    guestPlayerEngine_ = false;
}

void Game::GuestPlayerEngineAttackUsed(int id) {
    // FireballEnemyCollision's burst.
    if (id >= 0 && id < 2 && fireballState_[static_cast<size_t>(id)] == 0x01) {
        fireballState_[static_cast<size_t>(id)] = 0x80;
    }
}

void Game::GuestPlayerEngineSpring(bool tall) {
    playerYSpeed_ = tall ? kGuestSpringTall : kGuestSpring;
    playerSubYSpeed_ = 0x00;
    playerCurrentPhysicsType_ = 0x01;
}

void Game::GuestPlayerEngineRide(int x, int y) {
    const int bandY = 0x100 + (y - gpeBandTop_);
    playerXPosHi_ = static_cast<uint8_t>(x >> 8);
    playerXPosLo_ = static_cast<uint8_t>(x);
    playerYPosHi_ = static_cast<uint8_t>(bandY >> 8);
    playerYPosLo_ = static_cast<uint8_t>(bandY);
    playerYSpeed_ = 0x00;
    playerSubYSpeed_ = 0x00;
    playerCurrentPhysicsType_ = 0x00;
}

void Game::GuestPlayerEngineHitCeiling() {
    // HandlePlayerLevelCollision's answer to a solid tile over his head.
    if ((playerYSpeed_ & 0x80) != 0) playerYSpeed_ = 0x01;
}

void Game::GuestPlayerEnginePushX(int x, bool stop) {
    playerXPosHi_ = static_cast<uint8_t>(x >> 8);
    playerXPosLo_ = static_cast<uint8_t>(x);
    if (stop) playerXSpeed_ = 0x00;
}

// GuestPlayerEngineObjs' offset is the host's camera against the band's top;
// the band moves with his next frame.
void Game::GuestPlayerEngineFollowCamera(const Guest::PlayerHostView& view) { gpeHostCameraY_ = view.cameraY; }

void Game::GuestPlayerEngineSetPowerUp(uint8_t powerUp) {
    guestPlayerEngine_ = true;
    playerCurrentPowerUp_ = static_cast<uint8_t>(std::min<int>(powerUp, 2));
    playerCurrentSize_ = playerCurrentPowerUp_ != 0 ? 0x00 : 0x01;
    SetLevelPalette();
    guestPlayerEngine_ = false;
}

Guest::PlayerState Game::GuestPlayerEngineState() {
    Guest::PlayerState s;
    s.x = (playerXPosHi_ << 8) | playerXPosLo_;
    s.y = ((playerYPosHi_ << 8) | playerYPosLo_) - 0x100 + gpeBandTop_;
    s.dx = gpeDx_;
    s.xSpeed = static_cast<int8_t>(playerXSpeed_);
    // Whole pixels and a 1/256 fraction, as 1/16 pixels.
    s.ySpeed = static_cast<int8_t>(playerYSpeed_) * 16 + (playerSubYSpeed_ >> 4);
    s.onGround = playerCurrentPhysicsType_ == 0x00;
    s.facingRight = playerFacingDirection_ == 0x01;
    s.powerUp = playerCurrentPowerUp_;
    s.big = playerCurrentSize_ == 0x00;
    s.ducking = playerIsDuckingFlag_ != 0;
    s.star = timers0788_[kTimerStarPower] != 0;
    s.invulnerable = timers0788_[kTimerHurt] != 0;
    // Growing, shrinking, the flower's flash: $0747 holds his whole game.
    s.freezesWorld = freezeSpritesTimer_ != 0 &&
                     (playerCurrentState_ == 0x09 || playerCurrentState_ == 0x0A || playerCurrentState_ == 0x0C);
    std::copy(gpeSound_.begin(), gpeSound_.end(), s.sound);
    s.frame = frameCounter_;
    s.bumped = gpeBumped_;
    s.coins = gpeCoins_;
    // His fireballs in flight (state 1).
    for (uint8_t i = 0; i < 2; ++i) {
        if (fireballState_[i] != 0x01) continue;
        const auto slot = static_cast<uint8_t>(kSlotFireSpr + i);
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Fireball;
        a.x = (SlotRead(kTblXPosHi, slot) << 8) | SlotRead(kTblXPosLo, slot);
        a.y = ((SlotRead(kTblYPosHi, slot) << 8) | SlotRead(kTblYPosLo, slot)) - 0x100 + gpeBandTop_;
        a.width = a.height = 0x08;
        a.id = i;
        s.attacks.push_back(a);
    }
    return s;
}

void Game::GuestPlayerEnginePose(uint8_t* vram, uint8_t* objColors) {
    // The VBlank's pose upload (playerGraphicsPointer_ to VRAM $6000), and
    // the sprite colours from the palette mirror.
    for (uint32_t i = 0; i < kGuestPoseBytes; ++i) {
        vram[kGuestPoseVram * 2u + i] = bus_.Read8(playerGraphicsPointer_ + i);
    }
    for (uint32_t i = 0; i < 0x100; ++i) {
        objColors[i] = bus_.Read8(kPaletteMirror + 0x100 + i);
    }
}

void Game::GuestPlayerEngineObjs(std::vector<Soup::PPU::GuestObj>& out, uint8_t bank) const {
    // Every OAM entry the frame drew, moved from the band's screen to the
    // host's.
    const int offset = gpeBandTop_ - gpeHostCameraY_;
    for (uint32_t e = 0; e < 128; ++e) {
        const uint8_t* entry = wram_ + kOAMBuffer + e * 4;
        if (entry[1] >= 0xF0) continue;
        const int y = entry[1] + offset;
        if (y <= -32 || y >= 0xF0) continue;
        const uint8_t size = wram_[kOAMTileSizeBuffer + e * 4];
        Soup::PPU::GuestObj o;
        int x = entry[0] | ((size & 0x01) != 0 ? 0x100 : 0);
        if (x >= 256) x -= 512;
        o.x = static_cast<int16_t>(x);
        o.y = static_cast<uint8_t>(y);
        o.tile = static_cast<uint16_t>(entry[2] | ((entry[3] & 0x01) << 8));
        o.attr = entry[3];
        o.large = (size & 0x02) != 0;
        o.bank = bank;
        o.obsel = kGuestPlayerObsel;
        o.before = gpeOamOrder_;
        out.push_back(o);
    }
}

// For a harness: each terrain kind's metatile, read back through this
// game's own host classification (GuestPlayerTileAt) -- the band means to
// him what the host meant.
bool Game::GuestPlayerEngineSelfCheck() {
    const Guest::Tile kinds[] = {Guest::Tile::Empty, Guest::Tile::Solid, Guest::Tile::Coin,
                                 Guest::Tile::Block, Guest::Tile::Climb, Guest::Tile::Hidden};
    const uint8_t type = currentLevelType_;
    currentLevelType_ = 0x01;
    const int cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    const int x = cameraX + 0x48, y = 0x90;
    uint8_t tile = 0;
    bool ok = GuestPlayerProbe(x, y, tile);
    const uint32_t cell = 0x0500u + (((x >> 8) & 1) != 0 ? 0xD0u : 0u) + static_cast<uint32_t>((y & 0xF0) - 0x20) +
                          static_cast<uint32_t>((x >> 4) & 0x0F);
    const uint8_t saved = wram_[cell];
    for (Guest::Tile kind : kinds) {
        wram_[cell] = GuestPlayerEngineMetatile(kind);
        ok = ok && GuestPlayerTileAt(x, y) == kind;
    }
    wram_[cell] = saved;
    currentLevelType_ = type;
    return ok;
}

uint8_t Game::GuestPlayerEnginePeek(uint32_t address) const { return bus_.Read8(address); }
