// SMB2U as a host for guest enemies (Games/Guest/Guest.h): the randomizer's
// "enemies from all games" puts another game's enemy in a list entry, and
// this is SMB2U's side of it. Not in the cartridge: nothing here runs unless
// RandoSpawnEnemy's pick is another game's, which only a Randomizer-mode
// record with that setting gives.
//
//  - The entry is taken at CODE_129EE3, where the slot already holds its
//    position and the list entry is marked spawned: a guest takes it and
//    the slot stays empty. A guest that leaves the screen clears the
//    entry's spawned bit, as SubOffScreen_EraseSprite does for a sprite.
//  - Each frame, after the level frame, the guests are stepped against the
//    camera, the player (its box from the $1100 hitbox tables, entry =
//    the ducking flag) and the terrain (CODE_13F900's tile read; a floor
//    by solidity class 1's thresholds, a wall by class 2's -- the ones the
//    sprites' own foot and side probes use).
//  - What they did: a hurt is SMB2U_DamagePlayer, a stomp a bounce, and a
//    kill counts toward the next heart as SMB2U's own kills do. SMB2U has
//    no score or 1UPs to pay points into.
//  - Their sprites go to the PPU with the OAM.

#include "Games/SMB2U/Game.h"

#include <utility>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Randomizer/Catalog.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11AAF0 = 0x11AAF0; // a buffer screen's address, low
constexpr uint32_t kDATA_11AAFB = 0x11AAFB; // high (plus the sublevel's offset)
constexpr uint32_t kDATA_11AB06 = 0x11AB06; // bank
constexpr uint32_t kDATA_11AB11 = 0x11AB11; // each sublevel's offset
constexpr uint32_t kDATA_119BB6 = 0x119BB6; // the level's bounds by orientation
constexpr uint32_t kDATA_14CCBD = 0x14CCBD; // a flagged cell's tile remap
constexpr uint32_t kDATA_11CDA8 = 0x11CDA8; // the solidity thresholds by class and page
constexpr uint32_t kHitboxX = 0x1100, kHitboxY = 0x1114, kHitboxWidth = 0x1128, kHitboxHeight = 0x113C;
// DATA_119B9C's bases for classes 1 and 2: the sprites' own foot probes use
// class 1 (top-solid), their head and side probes class 2 (DATA_11AB31).
constexpr uint8_t kClassFloor = 0x04, kClassWall = 0x08;
constexpr uint8_t kBounceYSpeed = 0xC0;

} // namespace

void Game::SetGuestDirector(Guest::Director* director) {
    guestDirector_ = director;
}

uint8_t Game::GuestLevelTile(int x, int y) const {
    // CODE_13F900 for a point: its cell through CODE_128B6D, then the tile
    // from the buffer screen CODE_1299E8 picks.
    const uint8_t horizontal = R8(Ram::Level_IsHorizontalLevelFlag) != 0 ? 1 : 0;
    if (!horizontal) x &= 0xFF; // a vertical area wraps around across: X is one byte
    if (x < 0 || y < 0) return 0x00;
    const uint8_t column = static_cast<uint8_t>((x & 0xF0) >> 4);
    const uint8_t xHi = horizontal ? static_cast<uint8_t>(x >> 8) : 0;
    // CODE_128B56: a page and pixel to a 240-line screen and row.
    uint8_t screen = static_cast<uint8_t>(y >> 8);
    uint8_t row = static_cast<uint8_t>(y & 0xF0);
    if (screen < 0x80) {
        const int sum = ((screen << 4) & 0xFF) + row;
        row = static_cast<uint8_t>(sum);
        if (sum > 0xFF || row >= 0xF0) {
            row = static_cast<uint8_t>(row + 0x10);
            ++screen;
        }
    }
    if (xHi >= R8(kDATA_119BB6 + 1 + horizontal) || screen >= R8(kDATA_119BB6 + horizontal)) {
        return 0x00; // outside the level
    }
    const uint8_t bufferScreen = horizontal ? xHi : screen;
    const uint8_t sublevel =
        R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0 ? 0 : R8(kDATA_11AB11 + R8(Ram::Level_CurrentSublevelOfLevel));
    const uint32_t base = R8(kDATA_11AAF0 + bufferScreen) |
                          (static_cast<uint32_t>(static_cast<uint8_t>(R8(kDATA_11AAFB + bufferScreen) + sublevel)) << 8) |
                          (static_cast<uint32_t>(R8(kDATA_11AB06 + bufferScreen)) << 16);
    const uint32_t cell = static_cast<uint8_t>(row + column);
    const uint8_t tile = R8(base + cell);
    const uint32_t flags = (base & 0xFF0000) | ((base + 0x7000) & 0xFFFF);
    return R8(flags + cell) != 0 ? R8(kDATA_14CCBD + tile) : tile;
}

Guest::Tile Game::GuestTileAt(int x, int y) const {
    const uint8_t tile = GuestLevelTile(x, y);
    const uint8_t page = static_cast<uint8_t>(tile >> 6);
    if (tile >= R8(kDATA_11CDA8 + kClassWall + page)) return Guest::Tile::Solid;
    if (tile >= R8(kDATA_11CDA8 + kClassFloor + page)) return Guest::Tile::Top;
    return Guest::Tile::Empty;
}

Guest::HostView Game::GuestHostView() const {
    Guest::HostView v;
    v.host = Guest::kSmb2u;
    v.cameraX = R8(Ram::Global_CameraXPosLo) | (R8(Ram::Global_CameraXPosHi) << 8);
    v.cameraY = R8(Ram::Global_CameraYPosLo) | (R8(Ram::Global_CameraYPosHi) << 8);
    v.screenHeight = 224;
    const int px = R8(Ram::Player_XPosLo) | (R8(Ram::Player_XPosHi) << 8);
    const int py = R8(Ram::Player_YPosLo) | (R8(Ram::Player_YPosHi) << 8);
    const uint8_t entry = R8(Ram::Player_DuckingFlag); // the player's box (CODE_12DEFA)
    Guest::PlayerView& p = v.player;
    p.x = px + static_cast<int8_t>(R8(kHitboxX + entry));
    p.y = py + static_cast<int8_t>(R8(kHitboxY + entry));
    p.width = R8(kHitboxWidth + entry);
    p.height = R8(kHitboxHeight + entry);
    p.big = R8(Ram::Player_CurrentHP) >= 0x10;
    p.ducking = entry != 0;
    p.facingRight = R8(Ram::Player_FacingDirection) != 0; // the d-pad's right bit
    p.ySpeed = static_cast<int8_t>(R8(Ram::Player_YSpeed));
    p.onGround = R8(Ram::Player_InAirFlag) == 0;
    p.star = R8(Ram::Player_StarPowerTimer) != 0;
    p.invulnerable = R8(Ram::Player_HurtTimer) != 0;
    const uint8_t state = R8(Ram::Player_CurrentState);
    p.present = state <= Def::PlayerState02_PickupSomething && R8(Ram::Player_HideAndFreezePlayerFlag) == 0 &&
                R8(Ram::Player_PlayerLocked) == 0;
    // The enemies a guest's shell can knock over, by their boxes: the ones a
    // thrown thing hits (GuestCanHitSlot), not a log, a POW or a potion.
    for (uint8_t slot = 0; slot < 9; ++slot) {
        if (!GuestCanHitSlot(slot)) continue;
        const uint8_t e = R8(0x0489 + slot);
        Guest::HostEnemy enemy;
        enemy.x = (R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8)) + static_cast<int8_t>(R8(kHitboxX + e));
        enemy.y = (R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8)) + static_cast<int8_t>(R8(kHitboxY + e));
        enemy.width = R8(kHitboxWidth + e);
        enemy.height = R8(kHitboxHeight + e);
        enemy.id = slot;
        v.enemies.push_back(enemy);
    }
    // Thrown things: a slot with its tossed timer running is a vegetable, a
    // shell or an enemy on its way, and hits what it meets (its box from
    // the $1100 tables, entry $0489 + slot); so does a bomb's blast (status
    // 04, which CODE_12E020 counts as thrown).
    for (uint8_t slot = 0; slot < 9; ++slot) {
        const uint8_t status = R8(Ram::NorSpr_CurrentStatus + slot);
        const bool thrown = status == 0x01 && R8(Ram::NorSpr_HasBeenTossedTimer + slot) != 0;
        if (!thrown && status != Def::NorSprStatus04_Explosion) continue;
        const uint8_t e = R8(0x0489 + slot);
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = (R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8)) + static_cast<int8_t>(R8(kHitboxX + e));
        a.y = (R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8)) + static_cast<int8_t>(R8(kHitboxY + e));
        a.width = R8(kHitboxWidth + e);
        a.height = R8(kHitboxHeight + e);
        a.id = 0x100 + slot; // not used up
        v.attacks.push_back(a);
    }
    // A POW landed: while the screen shakes, CODE_12BAB4 knocks out every
    // sprite standing on something -- the guests on the ground too.
    if (R8(Ram::Level_ShakeLayer1Timer) != 0) {
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Quake;
        a.x = v.cameraX;
        a.y = v.cameraY;
        a.width = 0x100;
        a.height = v.screenHeight;
        a.id = 0x200; // not used up
        v.attacks.push_back(a);
    }
    v.tileAt = [this](int x, int y) { return GuestTileAt(x, y); };
    v.frozen = guestFreezesWorld_; // (a guest player's own freeze holds them too)
    return v;
}

bool Game::GuestTookEntry(uint8_t slot, uint8_t listIndex) {
    if (!guestPending_.pending) {
        return false;
    }
    guestPending_.pending = false;
    if (guestDirector_ == nullptr) {
        return false;
    }
    // The slot's position, as CODE_129E7D / CODE_129DF6 wrote it: an
    // entry's cell is the one the enemy stands in.
    const int x = R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8);
    const int y = R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8);
    return guestDirector_->Spawn(guestPending_.game, guestPending_.id, x, y, listIndex + 1u, GuestHostView());
}

bool Game::DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y) {
    return guestDirector_ != nullptr && guestDirector_->Spawn(game, id, x, y, 0, GuestHostView());
}

void Game::GuestFrame() {
    if (guestDirector_ == nullptr || guestDirector_->Empty()) {
        return;
    }
    const Regs saved = cpu_; // the main loop's registers, around a call its code never made
    const Guest::HostView view = GuestHostView();
    Guest::Events events;
    guestDirector_->Step(view, events);
    // The guests' sounds ($1DE0/$1DE1/$1DE3: ports $2140, $2141, $2143), on
    // channels this frame left free.
    const uint32_t channels[3] = {0x1DE0, 0x1DE1, 0x1DE3};
    for (int i = 0; i < 3; ++i) {
        if (events.sound[i] != 0 && R8(channels[i]) == 0) W8(channels[i], events.sound[i]);
    }
    if (events.hurt) {
        // SMB2U_DamagePlayer pushes the player away from the sprite's
        // screen X: from the side he faces.
        GuestDamagePlayer();
    }
    if (events.bounce) {
        W8(Ram::Player_YSpeed, kBounceYSpeed);
        W8(Ram::Player_InAirFlag, 0x01);
    }
    if (events.points > 0) {
        W8(Ram::NorSpr_EnemiesKilledCounter, static_cast<uint8_t>(R8(Ram::NorSpr_EnemiesKilledCounter) + 1));
    }
    for (int slot : events.enemiesHit) {
        // Hit as a thrown thing hits it: a boss takes its hits.
        if (!GuestCanHitSlot(static_cast<uint8_t>(slot))) continue;
        GuestHitSlot(static_cast<uint8_t>(slot));
    }
    for (const Guest::Despawn& d : events.despawned) {
        if (d.offscreen && d.cookie >= 1) {
            const uint32_t entry = 0x1B00 + (d.cookie - 1);
            W8(entry, static_cast<uint8_t>(R8(entry) & 0x7F));
        }
    }
    cpu_ = saved;
}

// With the OAM, each VBlank -- but only after a level frame: the pause menu,
// the Bonus Chance, character select and the level preview run none, and
// draw no level sprites (the pause menu hides them all, HideOam_CODE_14F9F0),
// so none of the guests either. They stay where they are.
void Game::GuestPresent() {
    if (guestDirector_ == nullptr) return;
    if (std::exchange(guestLevelFrame_, false)) {
        guestDirector_->Present();
    } else {
        guestDirector_->Hide();
    }
}

void Game::GuestForget() {
    guestPending_.pending = false;
    if (guestDirector_ != nullptr) {
        guestDirector_->Clear();
    }
}

} // namespace Games::SMB2U
