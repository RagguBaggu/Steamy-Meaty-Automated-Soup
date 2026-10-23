// SMB1 or The Lost Levels as a host for guest enemies (Games/Guest/Guest.h):
// the randomizer's "enemies from all games" names another game's enemy in a
// sprite-list entry, and this is the host's side of it. Included into each
// game's namespace by its GuestHost.cpp, after kGuestHostGame and
// kGuestStompBounce. Not in the cartridge: nothing here runs unless
// SpawnFromSpriteList's pick is another game's, which only a Randomizer-mode
// record with that setting gives.
//
//  - The entry is consumed where SpawnFromSpriteList would have filled the
//    slot (its position already written), and the guest takes it; the list
//    only ever moves forward, so there is nothing to put back.
//  - Each frame, after the sprite loop, the guests are stepped against the
//    camera (no vertical scroll: the world's Y is the screen's), the player
//    (its hitbox, CODE_03B12C's $0F9C), the $0500 metatiles (0 and the
//    pass-through tiles are nothing, anything else solid, as for the
//    game's own sprites) and the fireballs (their $0FC8 boxes).
//  - What they did: a hurt is HurtOrKillPlayer (as HurtPlayerFromSprite
//    gates it), a stomp the game's own bounce, points go through the
//    add-to-score buffer, a 1UP is GiveExtraLife, a fireball that hit
//    explodes (FireballEnemyCollision's $80).

void Game::SetGuestDirector(Guest::Director* director) {
    guestDirector_ = director;
}

Guest::Tile Game::GuestTileAt(int x, int y) {
    if (x < 0 || y < 0x20 || y >= 0xF0) {
        return Guest::Tile::Empty;
    }
    // Only the camera's page and the next are in the buffer.
    const int page = x >> 8;
    const int cameraPage = layer1XPosHi_;
    if (page != cameraPage && page != cameraPage + 1) {
        return Guest::Tile::Empty;
    }
    const uint32_t index = ((page & 1) != 0 ? 0xD0u : 0x00u) + ((static_cast<uint32_t>(y) & 0xF0u) - 0x20u) +
                           ((static_cast<uint32_t>(x) >> 4) & 0x0Fu);
    const uint8_t tile = wram_[0x0500 + index];
    return (tile == 0x00 || IsPassthroughTile(tile)) ? Guest::Tile::Empty : Guest::Tile::Solid;
}

Guest::HostView Game::GuestHostView() {
    Guest::HostView v;
    v.host = static_cast<Guest::GameId>(kGuestHostGame);
    v.cameraX = (layer1XPosHi_ << 8) | unknownRAM071C_;
    v.cameraY = 0; // the level is the screen: Y high byte 1
    v.screenHeight = 224;
    // The player's hitbox, screen space (ComputeHitbox(0, 0) this frame).
    const uint8_t* box = wram_ + kTblHitboxLeft;
    Guest::PlayerView& p = v.player;
    p.x = v.cameraX + box[0];
    p.width = static_cast<uint8_t>(box[2] - box[0]);
    p.y = (playerYPosHi_ - 1) * 256 + box[1];
    p.height = static_cast<uint8_t>(box[3] - box[1]);
    p.big = playerCurrentSize_ == 0;
    p.ducking = playerIsDuckingFlag_ != 0;
    p.facingRight = playerFacingDirection_ == 0x01;
    p.ySpeed = static_cast<int8_t>(playerYSpeed_);
    p.onGround = playerCurrentPhysicsType_ == 0;
    p.star = timers0788_[kTimerStarPower] != 0;
    p.invulnerable = timers0788_[kTimerHurt] != 0;
    p.present = playerCurrentState_ == 0x08;
    v.frozen = freezeSpritesTimer_ != 0;
    v.water = currentLevelType_ == 0x00;
    for (uint32_t i = 0; i < 2; ++i) {
        const uint8_t state = fireballState_[i];
        if (state == 0 || (state & 0x80) != 0) continue;
        const uint8_t* fb = wram_ + kTblHitboxLeft + (kSlotFireSpr + i) * 4;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Fireball;
        a.x = v.cameraX + fb[0];
        a.y = fb[1];
        a.width = static_cast<uint8_t>(fb[2] - fb[0]);
        a.height = static_cast<uint8_t>(fb[3] - fb[1]);
        a.id = static_cast<int>(i);
        v.attacks.push_back(a);
    }
    // The enemies a guest's shell can knock over: every live slot not
    // already dying, by its hitbox.
    for (uint8_t slot = 0; slot < 9; ++slot) {
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 || wram_[0x03D9 + slot] != 0 ||
            SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_BowserFireGenerator) {
            continue;
        }
        const uint8_t* box = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        Guest::HostEnemy e;
        e.x = v.cameraX + box[0];
        e.y = box[1];
        e.width = static_cast<uint8_t>(box[2] - box[0]);
        e.height = static_cast<uint8_t>(box[3] - box[1]);
        e.id = slot;
        v.enemies.push_back(e);
    }
    // Kicked shells (a kick sets status bit 7): their hitboxes, screen space.
    for (uint8_t slot = 0; slot < 9; ++slot) {
        const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x80) == 0 ||
            (id != kSpriteID_GreenKoopa && id != kSpriteID_RedKoopa && id != kSpriteID_BuzzyBeetle)) {
            continue;
        }
        const uint8_t* box = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = v.cameraX + box[0];
        a.y = box[1];
        a.width = static_cast<uint8_t>(box[2] - box[0]);
        a.height = static_cast<uint8_t>(box[3] - box[1]);
        a.id = 0x100 + slot; // not used up
        v.attacks.push_back(a);
    }
    v.tileAt = [this](int x, int y) { return GuestTileAt(x, y); };
    return v;
}

bool Game::GuestSpawnFromList(uint8_t game, uint8_t id, uint8_t slot) {
    if (guestDirector_ == nullptr) {
        return false;
    }
    // SpawnFromSpriteList has written the slot's position: the entry's row
    // is the top of a 24-pixel enemy, so the cell it stands in is the next.
    const int x = (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8) | SlotRead(kRAM_NorSpr_XPosLo, slot);
    const int y = SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x10;
    return guestDirector_->Spawn(game, id, x, y, 0, GuestHostView());
}

bool Game::DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y) {
    return guestDirector_ != nullptr && guestDirector_->Spawn(game, id, x, y, 0, GuestHostView());
}

void Game::GuestFrame() {
    if (guestDirector_ == nullptr || guestDirector_->Empty()) {
        return;
    }
    const Guest::HostView view = GuestHostView();
    Guest::Events events;
    guestDirector_->Step(view, events);
    // The guests' sounds, on channels this frame left free.
    if (soundCh1_ == 0) soundCh1_ = events.sound[0];
    if (soundCh2_ == 0) soundCh2_ = events.sound[1];
    if (soundCh3_ == 0) soundCh3_ = events.sound[2];
    for (const uint8_t sound : events.sound) {
        if (sound != 0) debugGuestSounds_.push_back(sound);
    }
    if (events.hurt && playerCurrentState_ == 0x08 && timers0788_[kTimerHurt] == 0) {
        HurtOrKillPlayer();
    }
    if (events.bounce) {
        playerYSpeed_ = kGuestStompBounce;
        soundCh1_ = kSound0060_Contact;
    }
    if (events.kick) {
        soundCh1_ = kSound0060_KickShell;
    }
    if (events.points > 0) {
        // Digit i of the add-to-score buffer is worth 10^(6-i).
        int weight = 1000000;
        for (size_t i = 0; i < 6; ++i) {
            addToScoreBuffer_[i] = static_cast<uint8_t>((events.points / weight) % 10);
            weight /= 10;
        }
        AddScoreAndBufferStripe();
    }
    for (int i = 0; i < events.lives; ++i) {
        GiveExtraLife();
    }
    if (events.ride && playerCurrentState_ == 0x08 && (playerYSpeed_ & 0x80) == 0) {
        // Standing on a guest: the player's feet (Y + $20) on its top,
        // grounded, carried along -- the way a lift carries him.
        const int y = events.rideTop - 0x20;
        playerYPosHi_ = static_cast<uint8_t>(1 + (y >> 8));
        playerYPosLo_ = static_cast<uint8_t>(y);
        playerYSpeed_ = 0x00;
        playerCurrentPhysicsType_ = 0x00;
        const int x = ((playerXPosHi_ << 8) | playerXPosLo_) + events.rideDX;
        playerXPosHi_ = static_cast<uint8_t>(x >> 8);
        playerXPosLo_ = static_cast<uint8_t>(x);
    }
    for (int id : events.attacksUsed) {
        if (id >= 0 && id < 2) {
            fireballState_[static_cast<size_t>(id)] = 0x80;
        }
    }
    for (int slot : events.enemiesHit) {
        KillSpriteWithFireball(static_cast<uint8_t>(slot)); // knocked over, with its points
    }
}

void Game::GuestPresent() {
    if (guestDirector_ == nullptr) {
        return;
    }
    // The pause menu: the game's own sprites are all hidden while it is up.
    if ((displayPauseMenuFlag_ & 0x01) != 0) {
        guestDirector_->Hide();
        return;
    }
    guestDirector_->Present();
}

void Game::GuestForget() {
    if (guestDirector_ != nullptr) {
        guestDirector_->Clear();
    }
}
