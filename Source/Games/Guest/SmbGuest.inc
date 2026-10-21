// Guest mode for SMB1 and The Lost Levels (Games/Guest/Guest.h): this
// game's enemies in another game's level. Included into each game's
// namespace by its Guest.cpp -- the two games' sprite engines have the same
// RAM layout and the same routine names, so one text serves both.
//
// A guest Game runs on its own Soup::Bus. Nothing here runs the level
// engine: each frame the host's scene is written into this game's RAM as
// if it were its own level --
//  - the camera ($071A/$071C, the right edge, $0042);
//  - a band of level the height of the screen, which follows the camera
//    (SMB1's levels are one screen tall: Y high byte 1 is the screen, 0
//    above it, 2 below, where a sprite falls out and is erased). Its top is
//    the camera's Y rounded down to a whole metatile, so its rows are the
//    host's rows, and its sprites are drawn the remainder higher;
//  - the $0500 metatile buffer, filled from the host's terrain for the two
//    pages the camera covers: a floor or a wall becomes a solid metatile,
//    anything else nothing, so a guest walks the host's ground and falls in
//    its pits;
//  - the player: position, size, the speed sign the stomp test reads, and
//    the star and hurt timers, then the screen position and hitbox
//    (CODE_03B12C's own calls);
// -- and then only the enemy half of the frame runs: each slot's routine
// (RunSpriteMain, which moves, collides, touches the player and draws), the
// score popups, the contact puffs and the Hammer Bros' hammers.
//
// What the guest does to its player goes to the host: HurtOrKillPlayer,
// AddScoreAndBufferStripe and GiveExtraLife report instead of acting while
// guestMode_ is set (their own code, not this file), a stomp is the player's
// Y speed turned upward, a kick is the kick sound. The host's attacks are
// tested against each slot's hitbox: a fireball kills as SMB1's fireballs
// do, anything else (a hammer, a tail, a shell) as a shell does.

namespace {

// BuildLevelPalette's area for the guest: $08, 1-1's ($00DB there) -- an
// overworld's sprite colours, the Goombas brown and the Koopas green and red.
constexpr uint8_t kGuestPaletteArea = 0x08;
// The metatile the host's floors and walls become: solid to every sprite
// probe (CODE_03E933 lets only 0 and its pass-through tiles through).
constexpr uint8_t kGuestSolidMetatile = 0x54;
constexpr uint8_t kGuestObsel = 0x03; // Game.cpp's $2101: 8x8/16x16, base $6000
constexpr uint8_t kGuestSlots = 9;    // the enemy slots (9 is the power-up's)

// The points in the add-to-score buffer ($0145-$014A): digit i is worth
// 10^(6-i) (DATA_038B31: $41 is 100, $31 is 1000).
int GuestBufferPoints(const uint8_t* digits) {
    int points = 0;
    int weight = 1000000;
    for (int i = 0; i < 6; ++i) {
        points += digits[i] * weight;
        weight /= 10;
    }
    return points;
}

} // namespace

void Game::GuestSeedOAMIndexTable() {
    // Level_State02_EnterLevel's three fixed entries and the table.
    bus_.Write8(0x000B43, 0x38);
    bus_.Write8(0x000B42, 0x48);
    bus_.Write8(0x000B41, 0x58);
    for (uint32_t x = 0; x <= 0x1C; ++x) {
        bus_.Write8(kSpriteOAMIndexTable + x, kGuestInitialSpriteOAMIndexTable[x]);
    }
}

void Game::GuestInitialize() {
    // A level in play, as far as the sprite code can tell: an overworld,
    // world 1, the first quest, nothing frozen.
    currentLevelType_ = 0x01;
    underwaterLevelFlag_ = 0x00;
    currentWorld_ = 0x00;
    useHardModeEnemyBehaviorFlag_ = 0x00;
    useLateStageSpriteBehaviorFlag_ = 0x00;
    freezeSpritesTimer_ = 0x00;
    unknownRAM0E67_ = 0x00;
    randomBytes_[0] = 0xA5;
    playerCurrentState_ = 0x08;
    playerYPosHi_ = 0x01;
    GuestSeedOAMIndexTable();
    unknownRAM00DB_ = kGuestPaletteArea;
    BuildLevelPalette();
    guestCameraY_ = 0;
    guestCameraSet_ = false;
}

void Game::GuestGraphics(std::vector<uint8_t>& vram, std::vector<uint8_t>& objColors) {
    // The sprite tiles every enemy draws from, where Init and UploadSpriteGFX
    // put them (VRAM word $6000), and CGRAM's sprite half from the palette
    // mirror BuildLevelPalette filled.
    vram.assign(0x10000, 0x00);
    for (uint32_t i = 0; i < 0x4000; ++i) {
        vram[0xC000 + i] = bus_.Read8(kROM_GFX_Sprite_GlobalTiles + i);
    }
    objColors.resize(0x100);
    for (uint32_t i = 0; i < 0x100; ++i) {
        objColors[i] = bus_.Read8(kPaletteMirror + 0x100 + i);
    }
}

int Game::GuestSpawn(uint8_t id, int x, int y, const Guest::HostView& view) {
    // The band's Y: 1:00 is the top of the screen -- the screen as the band
    // last followed it, which the next step moves on from.
    if (!guestCameraSet_) {
        guestCameraY_ = GuestBandTop(view);
        guestCameraSet_ = true;
    }
    // A host's entry is the cell the enemy stands in; SMB1's list row is the
    // top of a 24-pixel enemy whose foot probe (+$18) is two rows down, so
    // the guest starts a row higher to stand on the host's floor.
    const int bandY = 0x100 + (y - 0x10 - guestCameraY_);
    if (x < 0 || x > 0xFFFF || bandY < 0 || bandY > 0x1FF) {
        return -1;
    }
    for (uint8_t slot = 0; slot < kGuestSlots - 1; ++slot) {
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0) {
            continue;
        }
        // SpawnFromSpriteList's writes, then its InitializeSprite (which
        // adds 8 to a walker's Y, as for a list entry's tile top).
        EraseSprite(slot);
        SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(x >> 8));
        SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(x));
        SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>(bandY >> 8));
        SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(bandY));
        SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
        InitializeSprite(slot);
        return SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0 ? slot : -1;
    }
    return -1;
}

bool Game::GuestSlotLive(uint8_t slot) const {
    return wram_[kRAM_NorSpr_SpriteSlotExistsFlag + slot] != 0;
}

int Game::GuestSlotX(uint8_t slot) const {
    return (wram_[kRAM_NorSpr_XPosHi + slot] << 8) | wram_[kRAM_NorSpr_XPosLo + slot];
}

void Game::GuestClear() {
    // Every sprite, popup, puff and hammer gone: the zero page and the
    // pages above it, then the level state again.
    std::fill(wram_, wram_ + 0x0800, uint8_t{0});
    guestCarrySlot_ = -1; // (port state: nothing in the host player's hands)
    GuestInitialize();
}

int Game::GuestBandTop(const Guest::HostView& view) {
    // The band's 13 terrain rows (Y $20-$EF) end a row below the host's
    // playfield: SMB1's and The Lost Levels' own rows exactly (camera 0,
    // 224 lines), and all of SMB3's shorter one.
    return (view.cameraY + view.screenHeight + 0x10 - 0xF0) & ~0x0F;
}

void Game::GuestFillTerrain(const Guest::HostView& view, int bandTop) {
    // The two pages from the camera's, each into its half of $0500 by the
    // page's parity: 13 rows from screen Y $20, 16 columns. Each metatile
    // is sampled at its centre.
    const int cameraX = std::max(0, view.cameraX);
    const int firstPage = cameraX >> 8;
    for (int page = firstPage; page <= firstPage + 1; ++page) {
        const uint32_t half = (page & 1) != 0 ? 0xD0 : 0x00;
        for (int row = 0; row < 13; ++row) {
            const int worldY = bandTop + 0x20 + row * 16 + 8;
            for (int column = 0; column < 16; ++column) {
                const int worldX = page * 256 + column * 16 + 8;
                uint8_t metatile = 0x00;
                if (view.tileAt) {
                    const Guest::Tile t = view.tileAt(worldX, worldY);
                    if (t == Guest::Tile::Solid || t == Guest::Tile::Top) {
                        metatile = kGuestSolidMetatile;
                    }
                }
                // A slope, the flat cell at its top end and the ground under
                // a slope are open to the grid: GuestFollowSlopes puts a
                // walker on their floor instead, so none of them is a wall.
                if (metatile != 0x00 && view.slopeAt &&
                    (Guest::SlopeFloor(view, worldX, worldY) >= 0 || view.slopeAt(worldX, worldY - 16) >= 0)) {
                    metatile = 0x00;
                }
                wram_[0x0500 + half + static_cast<uint32_t>(row) * 16 + static_cast<uint32_t>(column)] = metatile;
            }
        }
    }
}

void Game::GuestStep(const Guest::HostView& view, Guest::Events& events) {
    guestMode_ = true;
    guestEvents_ = &events;
    guestView_ = &view;

    // The band follows the camera: a vertical scroll moves every sprite the
    // other way.
    const int bandTop = GuestBandTop(view);
    if (!guestCameraSet_) {
        guestCameraY_ = bandTop;
        guestCameraSet_ = true;
    }
    const int dy = bandTop - guestCameraY_;
    guestCameraY_ = bandTop;
    if (dy != 0) {
        for (uint8_t slot = 0; slot < kGuestSlots; ++slot) {
            if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0) continue;
            int bandY = (SlotRead(kRAM_NorSpr_YPosHi, slot) << 8 | SlotRead(kRAM_NorSpr_YPosLo, slot)) - dy;
            if (bandY < 0 || bandY > 0x2FF) {
                EraseSprite(slot);
                continue;
            }
            SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>(bandY >> 8));
            SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(bandY));
        }
    }

    // The camera, as ScrollScreenBy and ComputeRightEdgeScreen leave it.
    const int cameraX = std::clamp(view.cameraX, 0, 0xFF00);
    const int rightEdge = cameraX + 0xFF;
    layer1XPosHi_ = static_cast<uint8_t>(cameraX >> 8);
    unknownRAM071C_ = static_cast<uint8_t>(cameraX);
    layer1XPosLo_ = static_cast<uint8_t>(cameraX);
    unknownRAM071B_ = static_cast<uint8_t>(rightEdge >> 8);
    unknownRAM071D_ = static_cast<uint8_t>(rightEdge);
    scratch0042_ = static_cast<uint16_t>(cameraX);

    // The player: its hitbox's bottom centre is SMB1's 16-pixel-wide,
    // 32-pixel-tall player's (feet at Y + $20).
    const Guest::PlayerView& p = view.player;
    const int playerX = std::clamp(p.x + p.width / 2 - 8, 0, 0xFFFF);
    const int playerY = std::clamp(0x100 + (p.y + p.height - bandTop) - 0x20, 0, 0x2FF);
    playerXPosHi_ = static_cast<uint8_t>(playerX >> 8);
    playerXPosLo_ = static_cast<uint8_t>(playerX);
    playerYPosHi_ = static_cast<uint8_t>(playerY >> 8);
    playerYPosLo_ = static_cast<uint8_t>(playerY);
    playerCurrentSize_ = p.big ? 0x00 : 0x01;
    playerCurrentPowerUp_ = p.big ? 0x01 : 0x00;
    playerIsDuckingFlag_ = (p.big && p.ducking) ? 0x01 : 0x00;
    playerHitboxSizeIndex_ = !p.big ? 0x01 : (p.ducking ? 0x02 : 0x00);
    playerFacingDirection_ = p.facingRight ? 0x01 : 0x02;
    // StompOrHurtPlayer stomps on any downward speed.
    const uint8_t ySpeed = p.onGround ? 0x00 : (p.ySpeed > 0 ? 0x04 : (p.ySpeed < 0 ? 0xFC : 0x00));
    playerYSpeed_ = ySpeed;
    playerCurrentPhysicsType_ = p.onGround ? 0x00 : (p.ySpeed < 0 ? 0x01 : 0x02);
    playerCurrentState_ = p.present ? 0x08 : 0x00;
    timers0788_[kTimerStarPower] = p.star ? 0x10 : 0x00;
    timers0788_[kTimerHurt] = p.invulnerable ? 0x08 : 0x00;
    if (p.onGround) {
        unknownRAM0284_ = 0x00; // the kill chain ends on landing (HandlePlayerLevelCollision)
    }

    GuestFillTerrain(view, bandTop);
    guestDrawOffset_ = bandTop - view.cameraY;

    // The frame: timers, the RNG, and the sprites frozen with the host's.
    ++frameCounter_;
    AdvanceRNG();
    if (view.frozen) {
        freezeSpritesTimer_ = 0x01;
    } else {
        freezeSpritesTimer_ = 0x00;
        DecrementTimers();
    }
    ComputeOffscreenFlags(0, 0);
    ComputeScreenPosition(0, 0);
    ComputeHitbox(0, 0);

    GuestHeldShell(view, events);

    ResetSpriteOAM();
    for (uint8_t slot = 0; slot < kGuestSlots; ++slot) {
        unknownRAM009E_ = slot;
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0) {
            RunSpriteMain(slot);
        }
        DrawScoreSprite(slot);
    }
    GuestHeldShellHits();
    events.carrying = events.carrying || guestCarrySlot_ >= 0;
    ProcessContactSprites();
    ProcessCoinAndHammerSprites();
    if (view.slopeAt) {
        GuestFollowSlopes(view, bandTop);
    }

    // The host's attacks, against each live slot's hitbox (screen space,
    // CODE_03E9CC's), as a fireball would kill.
    for (const Guest::Attack& attack : view.attacks) {
        const int left = attack.x - cameraX, top = attack.y - bandTop;
        const int right = left + attack.width, bottom = top + attack.height;
        for (uint8_t slot = 0; slot < kGuestSlots - 1; ++slot) {
            if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
                (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 ||
                wram_[0x03D9 + slot] != 0) {
                continue;
            }
            const uint32_t box = kTblHitboxLeft + (slot + 1u) * 4u;
            if (attack.kind == Guest::Attack::Kind::Quake) {
                // Not a box: standing on the host's ground (its box's bottom,
                // world space, on a floor or a slope within 8 px: SMB1's
                // enemy boxes stop short of their feet, a Goomba's by 4).
                const int x = cameraX + (wram_[box] + wram_[box + 2]) / 2, feet = bandTop + wram_[box + 3];
                bool grounded = false;
                for (int y = feet; y <= feet + 8 && !grounded; ++y) {
                    const Guest::Tile t = view.tileAt ? view.tileAt(x, y) : Guest::Tile::Empty;
                    grounded = t == Guest::Tile::Solid || t == Guest::Tile::Top ||
                               (view.slopeAt && Guest::SlopeFloor(view, x, y) >= 0 && Guest::SlopeFloor(view, x, y) <= y);
                }
                if (!grounded) continue;
            } else if (left > wram_[box + 2] || right < wram_[box] || top > wram_[box + 3] || bottom < wram_[box + 1]) {
                continue;
            }
            // A fireball kills as SMB1's own (the Buzzy Beetle is fireproof); a
            // hammer, a tail or a shell as a shell or a star does (KillSprite).
            if (attack.kind == Guest::Attack::Kind::Fireball) {
                KillSpriteWithFireball(slot);
            } else {
                KillSprite(slot);
            }
            events.attacksUsed.push_back(attack.id);
            if (attack.kind == Guest::Attack::Kind::Fireball) {
                break; // a fireball bursts on the first
            }
        }
    }

    // A stomp turned the player's speed upward; a kick made its sound.
    if (playerYSpeed_ != ySpeed && (playerYSpeed_ & 0x80) != 0) {
        events.bounce = true;
    }
    if (soundCh1_ == kSound0060_KickShell) {
        events.kick = true;
    }
    if (soundCh1_ != 0) events.sound[0] = soundCh1_;
    if (soundCh2_ != 0) events.sound[1] = soundCh2_;
    if (soundCh3_ != 0) events.sound[2] = soundCh3_;
    soundCh1_ = 0;
    soundCh2_ = 0;
    soundCh3_ = 0;
    musicCh1_ = 0;

    guestEvents_ = nullptr;
    guestView_ = nullptr;
    guestMode_ = false;
}

bool Game::GuestSlopeUnderFoot(uint8_t slot) const {
    // In guest mode, whether a host slope's floor (Guest::SlopeFloor) is
    // within a tile of the sprite's feet: the open cell SMB1's grid shows
    // there is a slope, not a ledge. False outside guest mode.
    if (!guestMode_ || guestView_ == nullptr || !guestView_->slopeAt) return false;
    const int bandY = (wram_[kRAM_NorSpr_YPosHi + slot] << 8) | wram_[kRAM_NorSpr_YPosLo + slot];
    const int feet = guestCameraY_ + (bandY - 0x100) + 0x18;
    const int x = GuestSlotX(slot) + 8;
    for (int probe : {feet, feet + 0x08, feet - 0x10}) {
        const int floor = Guest::SlopeFloor(*guestView_, x, probe);
        if (floor >= 0 && floor >= feet - 0x10 && floor <= feet + 0x10) return true;
    }
    return false;
}

bool Game::GuestFloorBelow(uint8_t slot) const {
    // In guest mode, whether the hop down (a Hammer Bro's $FD, which passes
    // through the floor it stands on) has a floor to land on: below the
    // floor under its feet (Y + $18), past that floor's solid rows, a cell of
    // air and then a floor again. True outside guest mode.
    if (!guestMode_ || guestView_ == nullptr || !guestView_->tileAt) return true;
    const int bandY = (wram_[kRAM_NorSpr_YPosHi + slot] << 8) | wram_[kRAM_NorSpr_YPosLo + slot];
    const int feet = guestCameraY_ + (bandY - 0x100) + 0x18;
    const int x = GuestSlotX(slot) + 8;
    auto floor = [&](int y) {
        const Guest::Tile t = guestView_->tileAt(x, y);
        return t == Guest::Tile::Solid || t == Guest::Tile::Top;
    };
    int y = (feet & ~0x0F) + 8;
    while (y < feet + 0x100 && floor(y)) y += 0x10; // the floor it stands on
    bool air = false;
    for (; y < feet + 0x100; y += 0x10) {
        if (!floor(y)) {
            air = true;
        } else if (air) {
            return true;
        }
    }
    return false;
}

void Game::GuestFollowSlopes(const Guest::HostView& view, int bandTop) {
    // Not in SMB1: the host's slopes. A walker (the Koopas, the Buzzy
    // Beetle, the Goomba, the bouncing Parakoopa, the Spiny, the Hammer Bro)
    // whose feet (Y + $18, where SMB1 lands it on a tile) are in or just
    // above a slope's cell (or the flat cell at its top) stands on its floor: moved there, its fall
    // stopped, and this frame's OAM entries (six from its $0B45 index)
    // moved with it. One rising or well above the floor is left to fall.
    static constexpr uint8_t kWalkers[] = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x0E, 0x12};
    for (uint8_t slot = 0; slot < kGuestSlots - 1; ++slot) {
        const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 ||
            std::find(std::begin(kWalkers), std::end(kWalkers), id) == std::end(kWalkers)) {
            continue;
        }
        const int bandY = (SlotRead(kRAM_NorSpr_YPosHi, slot) << 8) | SlotRead(kRAM_NorSpr_YPosLo, slot);
        const int feet = bandTop + (bandY - 0x100) + 0x18;
        const int x = GuestSlotX(slot) + 8;
        int floor = -1;
        for (int probe : {feet, feet - 0x10, feet + 0x08}) {
            floor = Guest::SlopeFloor(view, x, probe);
            if (floor >= 0) break;
        }
        if (floor < 0) continue;
        const int8_t ySpeed = static_cast<int8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot));
        const int delta = floor - feet;
        if (delta > 0 && (ySpeed < 0 || delta > 4)) continue; // above it: rising, or falling onto it
        if (delta < -0x10) continue;                          // well under it: in a wall, not on a slope
        SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>((bandY + delta) >> 8));
        SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(bandY + delta));
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
        const uint32_t oam = kOAMBuffer + wram_[kSpriteOAMIndexTable + slot];
        for (uint32_t e = 0; e < 6; ++e) {
            uint8_t& entryY = wram_[oam + e * 4 + 1];
            if (entryY != 0xF0) entryY = static_cast<uint8_t>(entryY + delta);
        }
    }
}

bool Game::GuestKickedShell(uint8_t slot) const {
    // Status bit 7: kicked (BumpAndTurnSprite's thrown sprite). Both red
    // Koopas, the green one and the Buzzy Beetle have shells.
    const uint8_t id = wram_[kRAM_NorSpr_SpriteID + slot];
    return wram_[kRAM_NorSpr_SpriteSlotExistsFlag + slot] != 0 && (wram_[kRAM_NorSpr_SpriteStatusFlags + slot] & 0x80) != 0 &&
           (id == kSpriteID_GreenKoopa || id == kSpriteID_RedKoopa || id == kSpriteID_RedKoopaNoLedgeWalk ||
            id == kSpriteID_BuzzyBeetle);
}

void Game::GuestReportsShellHit(uint8_t slot) {
    // Not in SMB1: SpriteWallProbe found a wall in front of a kicked shell,
    // at the cell ProbeLevelTile just read -- a column of the level, a row
    // of the $0500 band, which GuestFillTerrain filled from the host's world
    // from 32 pixels under the band's top. The host decides what the hit
    // does to its own level (SMB3's shells break bricks). Outside guest
    // mode, nothing.
    if (!guestMode_ || guestEvents_ == nullptr || slot == 0x09 || !GuestKickedShell(slot)) return;
    Guest::Events::Point p;
    p.x = lastProbeColumn_ * 16 + 8;
    p.y = guestCameraY_ + 0x20 + lastProbeRow_ * 16 + 8;
    guestEvents_->shellHits.push_back(p);
}

// The shell in the host player's hands (GuestPlayerGrabs): held at his carry
// spot, its own motion stopped; kicked (SMB1's own kick, away from him) when
// he lets go; dropped when it cannot be held (he is hurt or gone, or it woke
// up and walked off).
void Game::GuestHeldShell(const Guest::HostView& view, Guest::Events& events) {
    if (guestCarrySlot_ < 0) return;
    const auto slot = static_cast<uint8_t>(guestCarrySlot_);
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    const bool stillShell = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0 && (status & 0xA0) == 0 &&
                            (status & 0x07) >= 0x02;
    const Guest::PlayerView& p = view.player;
    if (!stillShell || !p.present || p.invulnerable) {
        guestCarrySlot_ = -1;
        return;
    }
    // (An SMB1 shell's Y is its 24-pixel Koopa's top, the shell drawn in the
    // lower 16.)
    const int y = 0x100 + (p.carryY - 0x08 - guestCameraY_);
    SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(p.carryX));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(p.carryX >> 8));
    SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(y));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, static_cast<uint8_t>(y >> 8));
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
    if (!p.wantsCarry) {
        guestCarrySlot_ = -1;
        KickShell(slot, status);
        events.kick = true;
        events.letGo = true;
    }
}

// SMB3's held shell knocks over an enemy it touches, and goes itself (the
// guest player's rule, GuestPlayerCarryHits).
void Game::GuestHeldShellHits() {
    if (guestCarrySlot_ < 0) return;
    const auto shell = static_cast<uint8_t>(guestCarrySlot_);
    const uint8_t* a = wram_ + kTblHitboxLeft + (shell + 1u) * 4u;
    for (uint8_t slot = 0; slot < kGuestSlots - 1; ++slot) {
        if (slot == shell || SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0 ||
            (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 ||
            SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_PulleyGirderPlatform) {
            continue;
        }
        const uint8_t* b = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        if (a[0] > b[2] || a[2] < b[0] || a[1] > b[3] || a[3] < b[1]) continue;
        KillSprite(slot);
        KillSprite(shell);
        guestCarrySlot_ = -1;
        return;
    }
}

void Game::GuestHazards(std::vector<Guest::Attack>& out) const {
    // Kicked shells, and one in the host player's hands: their hitboxes,
    // band screen space.
    for (uint8_t slot = 0; slot < kGuestSlots; ++slot) {
        if (!GuestKickedShell(slot) && static_cast<int>(slot) != guestCarrySlot_) {
            continue;
        }
        const uint8_t* box = wram_ + kTblHitboxLeft + (slot + 1u) * 4u;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = scratch0042_ + box[0];
        a.y = guestCameraY_ + box[1];
        a.width = static_cast<uint8_t>(box[2] - box[0]);
        a.height = static_cast<uint8_t>(box[3] - box[1]);
        out.push_back(a);
    }
}

void Game::GuestDraw(std::vector<Soup::PPU::GuestObj>& out, uint8_t bank) const {
    // Every OAM entry this frame drew (ResetSpriteOAM parked them all at
    // $F0), with its size and X-high bits from the tile-size buffer, moved
    // up by the band top's remainder.
    for (uint32_t e = 0; e < 128; ++e) {
        const uint8_t* entry = wram_ + kOAMBuffer + e * 4;
        if (entry[1] == 0xF0) continue;
        const uint8_t size = wram_[kOAMTileSizeBuffer + e * 4];
        Soup::PPU::GuestObj o;
        int x = entry[0] | ((size & 0x01) != 0 ? 0x100 : 0);
        if (x >= 256) x -= 512;
        o.x = static_cast<int16_t>(x);
        o.y = static_cast<uint8_t>(entry[1] + guestDrawOffset_);
        o.tile = static_cast<uint16_t>(entry[2] | ((entry[3] & 0x01) << 8));
        o.attr = entry[3];
        o.large = (size & 0x02) != 0;
        o.bank = bank;
        o.obsel = kGuestObsel;
        out.push_back(o);
    }
}

// Called first by HurtOrKillPlayer, AddScoreAndBufferStripe and
// GiveExtraLife: in guest mode the player they would change is the host's,
// so they report to it and the caller returns. False outside guest mode.
bool Game::GuestReportsHurt() {
    if (!guestMode_) return false;
    if (guestEvents_ != nullptr) guestEvents_->hurt = true;
    return true;
}

bool Game::GuestReportsScore() {
    if (!guestMode_) return false;
    uint8_t digits[6];
    for (int i = 0; i < 6; ++i) {
        digits[i] = addToScoreBuffer_[static_cast<size_t>(i)];
        addToScoreBuffer_[static_cast<size_t>(i)] = 0;
    }
    if (guestEvents_ != nullptr) guestEvents_->points += GuestBufferPoints(digits);
    return true;
}

bool Game::GuestReportsExtraLife() {
    if (!guestMode_) return false;
    if (guestEvents_ != nullptr) ++guestEvents_->lives;
    return true;
}
