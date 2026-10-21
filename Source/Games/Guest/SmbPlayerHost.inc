// SMB1 or The Lost Levels as the host of a guest player (Games/Guest/
// Player.h, R6): another game's character plays the level as himself.
// Included into each game's namespace by its GuestPlayer.cpp, after its
// traits: kGuestHostGame, kGuestCoinA/B (its coin tiles), kGuestVineTile
// (the column a vine sprite writes) and kGuestVineInWater (false where that
// tile is also the water's surface). The two games' routines are one
// another's under their own labels; the comments name SMB1's. Not in the
// cartridge: nothing here runs unless Options::guestPlayer names a
// character, which only the app and the checks set.
//
// The host's player becomes the proxy. In the normal state ($0F = 8) its
// controls, physics and tile collision are the guest's: PlayerNormalBody
// steps him instead of RunPlayerPhysics and runs HandlePlayerLevelCollision
// for its triggers only, and the proxy takes his position, speeds, facing,
// size and whether he is in the air -- so ScrollLevel scrolls by his
// movement ($06FF), the screen's edges hold him (and push him back), and the
// enemies see him (R6.1). In every other state -- the level's entry, a pipe,
// the flagpole, the death -- the host moves its player as ever and he is put
// where it is. The host's player is never drawn: UploadPlayerPose is
// skipped, bar the scroll trigger it writes ($0755); he is drawn instead, a
// GuGFX guest object.
//
// A fall out of the level is the host's: once the proxy is below it ($B5 >=
// 2) the host's own physics take the proxy the rest of the way to the
// restart, he is hidden, and he is small again, as a death leaves him in his
// own game.

Guest::PlayerHostView Game::GuestPlayerView() {
    Guest::PlayerHostView v;
    v.host = static_cast<Guest::GameId>(kGuestHostGame);
    v.cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    v.cameraY = 0; // the level is the screen: Y high byte 1
    v.tileAt = [this](int x, int y) { return GuestPlayerTileAt(x, y); };
    // Controller 1 as PollJoypadInputs read it this frame.
    v.padHi = p1CtrlDisableLo_;
    v.padLo = p1CtrlDisableHi_;
    v.water = currentLevelType_ == 0x00;
    v.oamOrder = static_cast<uint8_t>(bus_.Read8(kSpriteOAMIndexTable) >> 2); // CODE_03FB58's first entry
    return v;
}

// The $0500 metatile at world (x, y), as ProbeLevelTile reads it -- with
// its $06/$07/$02 and the check catalogue's cell left behind for SMB1's own
// routines -- or false off the buffer (only the camera's page and the next
// are in it) and off the level's rows.
bool Game::GuestPlayerProbe(int x, int y, uint8_t& tile) {
    if (x < 0 || y < 0x20 || y >= 0xF0) {
        return false;
    }
    const int page = x >> 8;
    if (page != layer1XPosHi_ && page != layer1XPosHi_ + 1) {
        return false;
    }
    const uint16_t column = static_cast<uint16_t>(((page & 0x01) << 8 | (x & 0xFF)) >> 4);
    const uint16_t pointer = static_cast<uint16_t>(0x0500 + (column >= 0x10 ? 0xD0 : 0x00) + (column & 0x0F));
    const uint8_t row = static_cast<uint8_t>((y & 0xF0) - 0x20);
    scratch06_ = static_cast<uint8_t>(pointer & 0xFF);
    scratch07_ = static_cast<uint8_t>(pointer >> 8);
    scratch02_ = row;
    lastProbeColumn_ = static_cast<uint16_t>(x >> 4);
    lastProbeRow_ = static_cast<uint8_t>(row >> 4);
    tile = wram_[pointer + row];
    return true;
}

// His band: SMB1's metatiles as he needs them. A coin; a vine; a tile at or
// above its class's land limit, which SMB1's player neither stands on nor is
// stopped by (the flagpole, the top of a vine: HandlePlayerLevelCollision's
// floor and side probes), nothing; a tile a head hit would hand to
// BumpBlock (below its class's bump limit -- CODE_03E360) a block; anything
// else solid.
Guest::Tile Game::GuestPlayerTileAt(int x, int y) {
    // An underwater level's water ends at the level's top row: SMB1 keeps
    // its swimmer below it, so above it is a ceiling for him.
    if (currentLevelType_ == 0x00 && y < 0x20) {
        return Guest::Tile::Solid;
    }
    uint8_t tile = 0;
    if (!GuestPlayerProbe(x, y, tile)) {
        return Guest::Tile::Empty;
    }
    return PlayerTileKind(tile, currentLevelType_ == 0x00);
}

// One metatile as GuestPlayerTileAt takes it, wherever it is: also the
// randomizer's schematics' (RandomizerCheck --smb-schematics).
Guest::Tile Game::PlayerTileKind(uint8_t tile, bool water) {
    if (tile == 0x00) {
        return Guest::Tile::Empty;
    }
    if (tile == kGuestCoinA || tile == kGuestCoinB) {
        return Guest::Tile::Coin;
    }
    // A vine: the $2A column a vine sprite writes (its top is GrabFlagpole's
    // screen exit).
    if (tile == kGuestVineTile && (kGuestVineInWater || !water)) {
        return Guest::Tile::Climb;
    }
    // The invisible blocks, $62/$63 (IsClimbableTile, which is CODE_03E5FA's
    // test for them): ProbeLevelTile hides them from every probe but the
    // head's, so they are passed through and bumped from below.
    if (IsClimbableTile(tile)) {
        return Guest::Tile::Hidden;
    }
    if (TileAtOrAboveLandLimit(tile)) {
        return Guest::Tile::Empty;
    }
    return TileAtOrAboveBumpLimit(tile) ? Guest::Tile::Solid : Guest::Tile::Block;
}

// PlayerNormalBody, for HandlePlayerLevelCollision (R6.2): SMB1's own tile
// collision on the proxy, for its triggers only -- a pipe entered down or
// sideways, the warp zones, the flagpole, a vine's top, the axe -- with
// SMB1's own conditions. Coins, bumps and wall pushes are his
// (guestTriggersOnly_ stops CollectCoinTile, BumpBlock and
// PushPlayerOutOfWall), and when nothing triggered, whatever the collision
// did to the proxy's position, speeds and physics is undone: his move
// stands. A trigger keeps it all, and SMB1's state carries him from there.
void Game::GuestPlayerTriggers() {
    uint8_t* const fields[] = {&playerXPosLo_, &playerXPosHi_, &playerYPosLo_, &playerYPosHi_, &playerXSpeed_,
                               &playerYSpeed_, &playerSubXSpeed_, &playerSubYSpeed_, &playerCurrentPhysicsType_,
                               &enabledJoypadMask_, &timers0788_[0x05], &timers0788_[0x06], &currentGravity_,
                               &unknownRAM06DB_, &unknownRAM070E_, &unknownRAM0284_, &soundCh1_, &soundCh3_};
    uint8_t saved[std::size(fields)];
    for (size_t i = 0; i < std::size(fields); ++i) saved[i] = *fields[i];
    const uint8_t state = playerCurrentState_, mode = gameMode_, task = currentState_;
    const uint8_t springBefore = unknownRAM070E_;
    // SMB1's own player walks a pixel into a wall before CODE_03E4C2 pushes
    // him out, so its side probes see the wall's tile (a side pipe's mouth);
    // his own collision stops him flush against it. Standing and pressing
    // into something, the proxy leans two pixels that way for the probes.
    if (const Guest::PlayerState s = guestPlayer_->State(); s.dx == 0 && s.onGround) {
        const int lean = (p1CtrlDisableLo_ & 0x01) != 0 ? 2 : (p1CtrlDisableLo_ & 0x02) != 0 ? -2 : 0;
        const int x = ((playerXPosHi_ << 8) | playerXPosLo_) + lean;
        playerXPosLo_ = static_cast<uint8_t>(x);
        playerXPosHi_ = static_cast<uint8_t>(x >> 8);
    }
    guestTriggersOnly_ = true;
    HandlePlayerLevelCollision();
    guestTriggersOnly_ = false;
    // A springboard (StartSpringboard's $070E) is a trigger too: SMB1's
    // springboard sprite holds the proxy and launches it.
    if (playerCurrentState_ != state || gameMode_ != mode || currentState_ != task ||
        (unknownRAM070E_ != 0 && springBefore == 0)) {
        return;
    }
    for (size_t i = 0; i < std::size(fields); ++i) *fields[i] = saved[i];
}

// What his collision did to SMB1's level: each block he bumped goes through
// BumpBlock (CODE_03BE7D) and each coin through CollectCoinTile, as SMB1's
// own collision would (CODE_03E360's gate included). BumpBlock places the
// bounce sprite from the player's position: the proxy is put under the
// block for it.
void Game::GuestPlayerLevelHits(const Guest::PlayerState& s) {
    for (const Guest::Cell& c : s.coins) {
        uint8_t tile = 0;
        if (GuestPlayerProbe(c.x, c.y, tile) && IsCoinTile(tile)) {
            CollectCoinTile();
        }
    }
    for (const Guest::Cell& c : s.bumped) {
        uint8_t tile = 0;
        if (!GuestPlayerProbe(c.x, c.y, tile) || tile == 0x00 || tile == kGuestCoinA || tile == kGuestCoinB || TileAtOrAboveBumpLimit(tile) ||
            currentLevelType_ == 0x00 || timers0788_[0x04] != 0) {
            continue;
        }
        const uint8_t xLo = playerXPosLo_, xHi = playerXPosHi_, yLo = playerYPosLo_, yHi = playerYPosHi_;
        const int bx = c.x - 0x08;
        playerXPosLo_ = static_cast<uint8_t>(bx);
        playerXPosHi_ = static_cast<uint8_t>(bx >> 8);
        const uint8_t offset = (playerIsDuckingFlag_ != 0 || playerCurrentSize_ != 0) ? 0x12 : 0x04; // DATA_03BE7B
        playerYPosLo_ = static_cast<uint8_t>(c.y - offset);
        playerYPosHi_ = 0x01;
        BumpBlock(tile);
        if (IsClimbableTile(tile)) {
            guestPlayer_->HitCeiling(); // an invisible block, now there
        }
        playerXPosLo_ = xLo;
        playerXPosHi_ = xHi;
        playerYPosLo_ = yLo;
        playerYPosHi_ = yHi;
    }
}

// Gameplay, first: the guest for this frame, and where he is in a state
// SMB1 moves its player itself.
// Options::guestPlayer's engine, begun on first use; null without one.
Guest::PlayerEngine* Game::GuestPlayerAcquire() {
    const int8_t who = GuestPlayerWho();
    if (who < 0 || guestDirector_ == nullptr || guestMode_) {
        return nullptr;
    }
    const auto character = static_cast<Randomizer::Character>(who);
    Guest::PlayerEngine* player = guestDirector_->PlayerFor(Randomizer::CharacterGame(character), Randomizer::CharacterIndex(character));
    if (player != nullptr && (!guestPlayerBegun_ || guestPlayerBegunAs_ != who)) {
        guestPlayerBegunAs_ = who;
        player->Begin(options_.guestPlayer >= 0 ? options_.guestPlayerPowerUp : options_.guestPowerUps[static_cast<size_t>(who)], frameCounter_);
        guestPlayerBegun_ = true;
        guestPlayerReported_ = player->PowerUp();
    }
    return player;
}

void Game::GuestPlayerFrame() {
    // Once a frame: the end-of-castle cutscene calls it as well as Gameplay.
    if (guestPlayer_ != nullptr && guestPlayerFrameAt_ == frameCounter_) {
        return;
    }
    guestPlayerFrameAt_ = frameCounter_;
    guestPlayerStepped_ = false;
    guestPlayerStomped_ = false;
    guestPlayer_ = GuestPlayerAcquire();
    if (guestPlayer_ == nullptr) {
        return;
    }
    // The level preview has him standing on it (GuestPlayerPreview) until
    // the level itself runs.
    if (guestPlayerPreview_) {
        if (gameMode_ != 0x01 || currentState_ != 0x03) {
            return;
        }
        guestPlayerPreview_ = false;
        // Off the preview and onto the level's start, where the proxy is.
        guestPlayer_->Place((playerXPosHi_ << 8) | playerXPosLo_, (playerYPosHi_ - 1) * 256 + playerYPosLo_,
                            playerFacingDirection_ == 0x01, GuestPlayerView());
    }
    const auto character = static_cast<Randomizer::Character>(GuestPlayerWho());
    // SMB1's springboard let go of the proxy (SpringboardMain set the launch
    // speed from $06DB and cleared $070E): he bounces his own way, the tall
    // bounce when SMB1 chose its tall one ($F4, not $F9).
    if (guestPlayerSpring_ && unknownRAM070E_ == 0) {
        guestPlayer_->Spring(static_cast<int8_t>(playerYSpeed_) <= -0x0A);
    }
    guestPlayerSpring_ = unknownRAM070E_ != 0;
    // SMB1's death (the fall is in GuestPlayerStep): small again.
    if (playerCurrentState_ == 0x0B && guestPlayerState_ != 0x0B) {
        guestPlayer_->SetPowerUp(0);
    }
    guestPlayerState_ = playerCurrentState_;
    // Out of the level he stays SMB1's until its death or restart is over.
    if (playerCurrentState_ != 0x08 && playerCurrentState_ != 0x0B) {
        guestPlayerFallen_ = false;
    }
    if (!GuestPlayerSteps()) {
        const int x = (playerXPosHi_ << 8) | playerXPosLo_;
        const int y = (playerYPosHi_ - 1) * 256 + playerYPosLo_;
        // His pose for SMB1's state: climbing the flagpole or a vine up out
        // of the level, dying, walking wherever SMB1 walks its player (the
        // castle, the cutscene, a level's entrance), else standing. Into a
        // pipe SMB1 draws its player behind the foreground ($0256's priority
        // bits cleared: EnterPipeDownwards, EnterPipeSideways).
        using Pose = Guest::PlayerEngine::Pose;
        Guest::PlayerEngine::PlaceStyle style;
        if (playerCurrentState_ == 0x0B) {
            style.pose = Pose::Dying;
        } else if (playerCurrentState_ == 0x04 || playerCurrentState_ == 0x01) {
            style.pose = Pose::Climb;
        } else if (x != guestPlaceX_ && playerCurrentState_ != 0x02 && playerCurrentState_ != 0x03) {
            style.pose = Pose::Walk;
        }
        style.behind = (unknownRAM0256_ & 0x30) == 0;
        guestPlaceX_ = x;
        guestPlayer_->Place(x, y, playerFacingDirection_ == 0x01, GuestPlayerView(), style);
    }
    // His power-up into his profile whenever it changes.
    if (const uint8_t now = guestPlayer_->PowerUp(); now != guestPlayerReported_) {
        guestPlayerReported_ = now;
        guestPlayerReports_.push_back({Randomizer::CharacterGame(character), Randomizer::CharacterIndex(character), now});
    }
}

bool Game::GuestPlayerSteps() const {
    // Not in the end-of-castle cutscene (game mode 2), whose walk is SMB1's,
    // nor on a springboard ($070E), which holds SMB1's player until it lets go.
    return guestPlayer_ != nullptr && playerCurrentState_ == 0x08 && !guestPlayerFallen_ && gameMode_ == 0x01 &&
           unknownRAM070E_ == 0;
}

// PlayerNormalBody, for RunPlayerPhysics: his frame, and the proxy set from it.
void Game::GuestPlayerStep() {
    guestPlayer_->Step(GuestPlayerView());
    const Guest::PlayerState s = guestPlayer_->State();
    playerXPosHi_ = static_cast<uint8_t>(s.x >> 8);
    playerXPosLo_ = static_cast<uint8_t>(s.x);
    playerYPosHi_ = static_cast<uint8_t>(1 + (s.y >> 8));
    playerYPosLo_ = static_cast<uint8_t>(s.y);
    playerXSpeed_ = static_cast<uint8_t>(std::clamp(s.xSpeed, -0x80, 0x7F));
    // SMB1's Y speed is whole pixels; a falling guest is falling to it too.
    playerYSpeed_ = static_cast<uint8_t>(s.ySpeed > 0 ? std::max(1, s.ySpeed >> 4) : s.ySpeed >> 4);
    playerFacingDirection_ = s.facingRight ? 0x01 : 0x02;
    playerCurrentPhysicsType_ = s.onGround ? 0x00 : (s.ySpeed < 0 ? 0x01 : 0x02);
    playerCurrentSize_ = s.big ? 0x00 : 0x01;
    playerCurrentPowerUp_ = static_cast<uint8_t>(std::min<int>(s.powerUp, 2));
    playerIsDuckingFlag_ = (s.big && s.ducking) ? 0x01 : 0x00;
    // SMB1 scrolls by the player's own displacement, so a move that was not
    // his step (a ride, a placing) would leave its camera behind for good --
    // further right on the screen than SMB1's player can be ($70, where its
    // scroll holds him), and with the columns past his right edge never
    // loaded. From there the camera catches up, a few pixels a frame.
    // Measured where SMB1's own scroll does ($0755, his screen X before this
    // move), and only well past $70: measured after the move, every running
    // frame looked a few pixels past, and the camera stepped 4, 1, 4, 1.
    const int screenX = unknownRAM0755_;
    unknownRAM06FF_ = static_cast<uint8_t>(s.dx + (s.dx >= 0 && screenX > 0x78 ? std::min(screenX - 0x78, 4) : 0));
    guestPlayerX_ = s.x;
    guestPlayerY_ = s.y;
    guestPlayerYSpeed_ = playerYSpeed_;
    guestPlayerAirborne_ = !s.onGround;
    guestPlayerStepped_ = true;
    GuestPlayerSounds(s);
    GuestPlayerLevelHits(s);
    GuestPlayerCarry(s);
    // His blinking after a hit and his star, as SMB1's own timers, so its
    // enemies leave him alone or die at his touch. The hurt timer is exactly
    // his blinking: it is one of SMB1's slow timers (a step every 21
    // frames), so left to run down it would outlast his by up to 40 frames.
    // SMB1's star music ends at 4 (Gameplay): held above it while his star
    // lasts, brought down to it when it ends.
    timers0788_[kTimerHurt] = s.invulnerable ? 0x02 : 0x00;
    if (s.star && timers0788_[kTimerStarPower] < 0x05) timers0788_[kTimerStarPower] = 0x05;
    if (!s.star && guestPlayerStar_ && timers0788_[kTimerStarPower] > 0x04) timers0788_[kTimerStarPower] = 0x04;
    guestPlayerStar_ = s.star;
    // His own game's freeze (growing, shrinking, the flower's flash) holds
    // SMB1's enemies and timers as its own size changes do: $0747 above zero
    // stops them (DecrementTimers, the sprite loop), and runs down after.
    if (s.freezesWorld && freezeSpritesTimer_ < 0x02) freezeSpritesTimer_ = 0x02;
    // Out of the level: the rest is SMB1's.
    if ((static_cast<uint8_t>(playerYPosHi_ - 0x02) & 0x80) == 0) {
        guestPlayerFallen_ = true;
        guestPlayer_->SetPowerUp(0);
    }
}

void Game::GuestPlayerSounds(const Guest::PlayerState& s) {
    if (soundCh1_ == 0) soundCh1_ = s.sound[0];
    if (soundCh2_ == 0) soundCh2_ = s.sound[1];
    if (soundCh3_ == 0) soundCh3_ = s.sound[2];
}

// HurtOrKillPlayer: SMB1 has decided a touch hurts him (its own tests --
// his hurt timer, a stomp -- have already passed). The damage is his own
// game's: a power level down with his own blinking, or death, which is
// SMB1's death from here on (its kill arm: the hop, the music, the restart).
bool Game::GuestPlayerHurt() {
    if (guestPlayer_ == nullptr || playerCurrentState_ != 0x08) {
        return false;
    }
    const bool died = guestPlayer_->Hurt();
    GuestPlayerSounds(guestPlayer_->State());
    if (!died) {
        timers0788_[kTimerHurt] = 0x08; // until his own blinking takes over
        return true;
    }
    guestPlayer_->SetPowerUp(0);
    playerCurrentPowerUp_ = 0x00; // SMB1's kill arm, not its shrink
    return false;
}

// Gameplay, after the sprite loop: SMB1's stomp turned the proxy's Y speed
// upward (StompSprite's $FB/$FD, a guest enemy's bounce): his own bounce.
void Game::GuestPlayerAfterContact() {
    if (!guestPlayerStepped_ || playerCurrentState_ != 0x08) {
        return;
    }
    // SMB1's stomp (StompSprite, which leaves the proxy's Y speed $FB/$FD):
    // his own bounce. Its speed alone cannot say so -- a Bullet Bill counts
    // as stomped while he is still rising above it, and a rise that was
    // already $FD looked like no stomp at all.
    if (guestPlayerStomped_ || (playerYSpeed_ != guestPlayerYSpeed_ && (playerYSpeed_ & 0x80) != 0)) {
        guestPlayer_->Bounce();
    }
    guestPlayerStomped_ = false;
    // A platform or lift has the proxy (SMB1's rider pass, ResolvePlayer-
    // OnPlatform, set it standing though his own frame had him in the air;
    // or CarryPlayerHorizontally and SnapPlayerToY moved it): he rides it,
    // standing where SMB1 put him, since his band cannot hold a moving
    // sprite.
    const int x = (playerXPosHi_ << 8) | playerXPosLo_;
    const int y = (playerYPosHi_ - 1) * 256 + playerYPosLo_;
    if (playerCurrentPhysicsType_ == 0x00 && (playerYSpeed_ == 0x00 || (playerYSpeed_ & 0x80) == 0) &&
        (guestPlayerAirborne_ || x != guestPlayerX_ || y != guestPlayerY_)) {
        guestPlayer_->Ride(x, y);
    }
    GuestPlayerAttacks();
    GuestPlayerCarryHits();
    GuestPlayerRideStep();
    GuestPlayerThrownHits();
}

// StompSprite, once SMB1 has decided he came down on this enemy: SMB2's
// characters stand on it instead (their game's rule, plan §2.3), riding it
// from here (GuestPlayerRideStep).
bool Game::GuestPlayerStandsOn(uint8_t slot) {
    // (Bowser, the one boss, never reaches StompSprite: his touch hurts.
    // He is refused here all the same.)
    if (guestPlayer_ == nullptr || !GuestPlayerSteps() || !guestPlayer_->State().ridesEnemies ||
        static_cast<int>(slot) == guestCarrySlot_ || SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Bowser) {
        guestPlayerStomped_ = guestPlayer_ != nullptr; // a stomp: his bounce (GuestPlayerAfterContact)
        return false;
    }
    if (guestRideSlot_ != static_cast<int>(slot)) {
        guestRideSlot_ = slot;
        guestRideX_ = (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8) | SlotRead(kRAM_NorSpr_XPosLo, slot);
    }
    return true;
}

// After the sprite loop: on the enemy he rides -- his feet on its hitbox's
// top, carried by what it moved -- while he is not rising, still over it and
// it is alive; his grab button there lifts it. Else off it.
void Game::GuestPlayerRideStep() {
    if (guestRideSlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint8_t>(guestRideSlot_);
    const Guest::PlayerState s = guestPlayer_->State();
    const uint8_t* box = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
    const int cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    const int left = cameraX + box[0], right = cameraX + box[2], top = box[1];
    const int enemyX = (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8) | SlotRead(kRAM_NorSpr_XPosLo, slot);
    const int x = ((playerXPosHi_ << 8) | playerXPosLo_) + (enemyX - guestRideX_);
    const int feet = s.y + 0x20;
    guestRideX_ = enemyX;
    if (!GuestPlayerSteps() || SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
        (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 || s.ySpeed < 0 || x + 0x0E < left || x + 0x02 > right ||
        feet < top - 0x08 || feet > top + 0x08) {
        guestRideSlot_ = -1;
        return;
    }
    if (s.wantsLift && guestCarrySlot_ < 0 && SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_Bowser) {
        guestRideSlot_ = -1;
        guestCarrySlot_ = slot;
        guestLifted_ = true;
        guestPlayer_->SetCarrying(true);
        return;
    }
    const int y = top - 0x20;
    playerXPosLo_ = static_cast<uint8_t>(x);
    playerXPosHi_ = static_cast<uint8_t>(x >> 8);
    playerYPosLo_ = static_cast<uint8_t>(y);
    playerYPosHi_ = static_cast<uint8_t>(1 + (y >> 8));
    playerYSpeed_ = 0x00;
    playerCurrentPhysicsType_ = 0x00;
    guestPlayer_->Ride(x, y);
    guestPlayerX_ = x;
    guestPlayerY_ = y;
}

// What he threw flies at his throw's speeds, falling (SMB2U's sprite gravity,
// 4/16 a frame to 3.9 pixels) onto the ground and sliding along it, over
// SMB1's own motion (its routine still runs; this puts it back).
// The first enemy it touches is knocked over, and so is it (SMB1's own
// kill, the knock-over); a wall or the screen's edge is the end of it too.
void Game::GuestPlayerThrownHits() {
    if (guestThrownSlot_ < 0) {
        return;
    }
    const auto thrown = static_cast<uint8_t>(guestThrownSlot_);
    if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, thrown) == 0 || (SlotRead(kRAM_NorSpr_SpriteStatusFlags, thrown) & 0x20) != 0) {
        guestThrownSlot_ = -1;
        return;
    }
    guestThrownX_ += guestThrownSpeed_;
    guestThrownYSpeed_ = std::min(guestThrownYSpeed_ + 0x04, 0x3E);
    guestThrownY_ += guestThrownYSpeed_;
    const int x = guestThrownX_ >> 4;
    int y = guestThrownY_ >> 4;
    const auto solidAt = [this](int px, int py) {
        uint8_t tile = 0;
        return GuestPlayerProbe(px, py, tile) && GuestPlayerTileAt(px, py) != Guest::Tile::Empty &&
               GuestPlayerTileAt(px, py) != Guest::Tile::Climb && GuestPlayerTileAt(px, py) != Guest::Tile::Coin;
    };
    // An SMB1 enemy stands where its Y + $18 meets the ground (a Goomba on
    // 1-1's floor is at $B8).
    if (guestThrownYSpeed_ > 0 && solidAt(x + 0x08, y + 0x18)) { // landed: on the cell's top
        y = ((y + 0x18) & ~0x0F) - 0x18;
        guestThrownY_ = y << 4;
        guestThrownYSpeed_ = 0;
    }
    const int cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    SlotWrite(kRAM_NorSpr_XPosLo, thrown, static_cast<uint8_t>(x));
    SlotWrite(kRAM_NorSpr_XPosHi, thrown, static_cast<uint8_t>(x >> 8));
    SlotWrite(kRAM_NorSpr_YPosLo, thrown, static_cast<uint8_t>(y));
    SlotWrite(kRAM_NorSpr_YPosHi, thrown, static_cast<uint8_t>(1 + (y >> 8)));
    SlotWrite(kRAM_NorSpr_YSpeed, thrown, 0x00);
    const bool wall = solidAt(x + (guestThrownSpeed_ < 0 ? 0 : 0x0F), y + 0x10);
    if (wall || x < cameraX - 0x10 || x > cameraX + 0x100 || y > 0xF0) {
        KillSprite(thrown);
        guestThrownSlot_ = -1;
        return;
    }
    // Its whole 16x16 body where it now is (an SMB1 enemy's own hitbox is a
    // few pixels tall -- a thrown one would pass through Bowser's legs),
    // against each enemy's hitbox, in screen X as SMB1 keeps them.
    const int a[4] = {x - cameraX + 1, y + 0x08, x - cameraX + 0x0E, y + 0x17};
    for (uint8_t slot = 0; slot < 9; ++slot) {
        const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
        if (slot == thrown || SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 ||
            (id >= kSpriteID_PulleyGirderPlatform && id != kSpriteID_Bowser)) {
            continue;
        }
        const uint8_t* b = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        if (a[0] > b[2] || a[2] < b[0] || a[1] > b[3] || a[3] < b[1]) continue;
        // A boss takes it as SMB1's own hit on him (a fireball's: Bowser's
        // hit points), as SMB2's bosses take what is thrown at them.
        if (id == kSpriteID_Bowser) {
            KillSpriteWithFireball(slot);
        } else {
            KillSprite(slot);
        }
        KillSprite(thrown);
        guestThrownSlot_ = -1;
        return;
    }
}

// PlayerSpriteContact, where SMB1 would kick a still shell: with his grab
// button held he picks it up instead (SMB3's rule, the character's).
bool Game::GuestPlayerGrabs(uint8_t slot) {
    if (guestMode_) {
        // As a guest enemy, in a host whose player grabs (SMB3's host): held
        // instead of kicked (GuestHeldShell keeps it in his hands).
        if (guestView_ == nullptr || !guestView_->player.wantsCarry || guestCarrySlot_ >= 0) return false;
        guestCarrySlot_ = slot;
        SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
        return true;
    }
    if (guestPlayer_ == nullptr || guestCarrySlot_ >= 0 || !GuestPlayerSteps() || !guestPlayer_->State().wantsCarry) {
        return false;
    }
    guestCarrySlot_ = slot;
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    guestPlayer_->SetCarrying(true);
    return true;
}

// The shell he carries: held where his game holds things, its own motion
// stopped; let go (a kick, SMB1's own) when he lets go of the grab button,
// and simply dropped when he cannot hold it any more (hurt, a pipe, the
// shell waking up and walking off).
void Game::GuestPlayerCarry(const Guest::PlayerState& s) {
    if (guestCarrySlot_ < 0) {
        return;
    }
    const auto slot = static_cast<uint8_t>(guestCarrySlot_);
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    const bool stillShell = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0 && (status & 0xA0) == 0 &&
                            (status & 0x07) >= 0x02;
    // A lifted enemy (SMB2's characters) is held until he throws it: then it
    // flies at his throw's speeds, falls onto the ground and slides along
    // it until it hits something (GuestPlayerThrownHits).
    if (guestLifted_) {
        const bool held = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0 && (status & 0x20) == 0;
        if (!held || !s.wantsCarry || playerCurrentState_ != 0x08) {
            guestCarrySlot_ = -1;
            guestLifted_ = false;
            if (held && s.threw) {
                guestThrownSlot_ = slot;
                guestThrownX_ = ((SlotRead(kRAM_NorSpr_XPosHi, slot) << 8) | SlotRead(kRAM_NorSpr_XPosLo, slot)) << 4;
                guestThrownY_ = SlotRead(kRAM_NorSpr_YPosLo, slot) << 4;
                guestThrownSpeed_ = s.throwXSpeed;
                guestThrownYSpeed_ = s.throwYSpeed;
            } else {
                guestPlayer_->SetCarrying(false);
            }
            return;
        }
        const Guest::Cell at = guestPlayer_->CarryPosition();
        SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(at.x));
        SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(at.x >> 8));
        SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(at.y));
        SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>(1 + (at.y >> 8)));
        SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
        return;
    }
    if (!stillShell || s.invulnerable || playerCurrentState_ != 0x08) {
        guestCarrySlot_ = -1;
        guestPlayer_->SetCarrying(false);
        return;
    }
    // In his hands: an SMB1 shell's Y is its 24-pixel Koopa's top, the shell
    // drawn in the lower 16.
    const Guest::Cell at = guestPlayer_->CarryPosition();
    SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(at.x));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(at.x >> 8));
    SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(at.y - 0x08));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>(1 + ((at.y - 0x08) >> 8)));
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
    if (!s.wantsCarry) {
        guestCarrySlot_ = -1;
        guestPlayer_->SetCarrying(false);
        guestPlayer_->KickPose();
        KickShell(slot, status);
    }
}

// SMB3's held shell knocks over an enemy it touches, and goes itself.
void Game::GuestPlayerCarryHits() {
    if (guestCarrySlot_ < 0) {
        return;
    }
    const auto shell = static_cast<uint8_t>(guestCarrySlot_);
    const uint8_t* a = wram_ + kTblHitboxLeft + (shell + 1u) * 4u;
    for (uint8_t slot = 0; slot < 9; ++slot) {
        if (slot == shell || SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 ||
            SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_PulleyGirderPlatform) {
            continue;
        }
        const uint8_t* b = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        if (a[0] > b[2] || a[2] < b[0] || a[1] > b[3] || a[3] < b[1]) {
            continue;
        }
        KillSprite(slot);
        KillSprite(shell);
        guestCarrySlot_ = -1;
        guestPlayer_->SetCarrying(false);
        return;
    }
}

// His fireballs, hammers and tail against SMB1's enemies, by their hitboxes
// this frame (the sprite loop's). Which enemies an attack can touch is
// SMB1's fireball test's (FireballEnemyCollision: not a dying one, not the
// platforms); what it does to them is SMB1's fireball kill
// (KillSpriteWithFireball: Bowser's hit points, the fireproof ones), except
// that a hammer or the tail is not fire -- a Buzzy Beetle goes too. A
// fireball that hits bursts.
void Game::GuestPlayerAttacks() {
    const Guest::PlayerState s = guestPlayer_->State();
    if (s.attacks.empty()) {
        return;
    }
    const int cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    for (const Guest::Attack& a : s.attacks) {
        bool used = false;
        for (uint8_t slot = 0; slot < 9; ++slot) {
            const uint8_t status = ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteStatusFlags + slot));
            const uint8_t id = ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + slot));
            if ((status & 0x20) != 0 || ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + slot)) == 0 ||
                (id >= kSpriteID_PulleyGirderPlatform && id < kSpriteID_UpMovingGirderPlatformLift) ||
                (id == kSpriteID_Goomba && status >= 0x02) || ReadRam(static_cast<uint16_t>(0x03D9 + slot)) != 0) {
                continue;
            }
            const uint8_t* box = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
            const int left = cameraX + box[0], right = cameraX + box[2], top = box[1], bottom = box[3];
            if (a.x > right || a.x + a.width < left || a.y > bottom || a.y + a.height < top) {
                continue;
            }
            if (id == kSpriteID_BuzzyBeetle && a.kind != Guest::Attack::Kind::Fireball) {
                KillSprite(slot);
            } else {
                KillSpriteWithFireball(slot);
            }
            used = true;
        }
        if (used) {
            guestPlayer_->AttackUsed(a.id);
        }
    }
}

// CollectPowerup, type 0-3 (mushroom, flower, star, 1UP): SMB1's own item,
// his own collect (the pickup table, plan §8). SMB1 keeps the rest: the
// sprite's erase and score, the sound, the star's music and timer, the 1UP.
bool Game::GuestPlayerCollect(uint8_t type) {
    if (guestPlayer_ == nullptr) {
        return false;
    }
    switch (type) {
        case 0x00: guestPlayer_->Give(Guest::Item::Mushroom); return true;
        case 0x01: guestPlayer_->Give(Guest::Item::FireFlower); return true;
        case 0x02: guestPlayer_->Give(Guest::Item::Star); return false;
        default: return false;
    }
}

// PlayerNormalBody, after ScrollLevel: the screen's edge moved the proxy.
void Game::GuestPlayerAfterScroll() {
    const int x = (playerXPosHi_ << 8) | playerXPosLo_;
    if (x != guestPlayerX_) {
        guestPlayer_->PushX(x, playerXSpeed_ == 0);
        guestPlayerX_ = x;
    }
}

// DrawLevelPreviewSprites: the "WORLD 1-1" screen's player is him, standing
// where DATA_03F85B puts SMB1's (screen $60, $40), whose entries are parked.
bool Game::GuestPlayerPreview() {
    Guest::PlayerEngine* player = GuestPlayerAcquire();
    if (player == nullptr) {
        return false;
    }
    guestPlayer_ = player;
    guestPlayerPreview_ = true;
    const Guest::PlayerHostView view = GuestPlayerView();
    player->Place(view.cameraX + 0x60, 0x40, true, view);
    return true;
}

// With the OAM: he is shown while SMB1's level runs.
void Game::GuestPlayerPresent() {
    if (guestDirector_ == nullptr) {
        return;
    }
    // In the level, the level preview, and the end-of-castle cutscene's walk.
    const bool shown = guestPlayer_ != nullptr && !guestPlayerFallen_ &&
                       ((gameMode_ == 0x01 && (currentState_ == 0x03 || guestPlayerPreview_)) || gameMode_ == 0x02);
    guestDirector_->ShowPlayer(shown ? guestPlayer_ : nullptr);
}
