// SMB3 as a host for guest enemies (Games/Guest/Guest.h): the randomizer's
// "enemies from all games" puts another game's enemy in a list entry, and
// this is SMB3's side of it. Not in the cartridge: nothing here runs unless
// the list shuffle (Randomizer.cpp) handed an entry to a guest, which only
// a Randomizer-mode record with that setting does.
//
//  - The entry keeps its SMB3 ID in the list, so the spawner walks to it as
//    to any enemy; at CODE_299BB7 / CODE_299E3F (LevelEngine's spawn hook)
//    the guest takes it instead, and it is marked spawned without a slot.
//    When the guest goes off screen for good its spawned bit is cleared,
//    as CODE_279C34 clears a culled sprite's, so it comes back.
//  - Each frame, after the sprite passes, the guests are stepped against
//    the camera, the player (its hitbox is CODE_27A322's), the terrain
//    (CODE_209FA5 / CODE_209F2E's tile read and the Map16 floor and wall
//    thresholds) and the player's fireballs and tail (CODE_27B8B9's and
//    CODE_27A5E1's boxes).
//  - What they did: a hurt is CODE_27A4C7 (which checks every protection
//    itself), a stomp CODE_279A76's bounce, points go to PointsToGive, a
//    1UP to the player's lives, a fireball that hit bursts.
//  - A guest's kicked shell that runs into a brick or a ? block hits it
//    as SMB3's own shells do (GuestShellHit).
//  - Their sprites go to the PPU with the OAM (Director::Present).

#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Catalog.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_218200 = 0x218200;  // a horizontal level's layout rows per screen
constexpr uint32_t kDATA_21821E = 0x21821E;  // and its $7E4000 flag rows
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's layout rows, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes
constexpr uint32_t kDATA_21CEB2 = 0x21CEB2;  // the vertical-level row wrap per screen
constexpr uint32_t kDATA_21AB57 = 0x21AB57;  // the per-tileset Map16 remap tables
constexpr uint32_t kDATA_21AAD0 = 0x21AAD0;  // the slope shapes per tile page (dw), CODE_27B827
constexpr uint32_t kDATA_21AC0B = 0x21AC0B;  // the slope heights, 16 columns per shape
constexpr uint32_t kDATA_21B016 = 0x21B016;  // the player's hitbox: small or ducking, big
constexpr uint32_t kDATA_21B02D = 0x21B02D;  // the tail's X offset by facing
constexpr uint32_t kDATA_21AFC3 = 0x21AFC3;  // a held sprite's X from him, by facing (CODE_279671)
constexpr uint8_t kSoundContact = 0x02;      // Define_SMAS_Sound0060_Contact
constexpr uint8_t kStompYSpeed = 0xC0;       // CODE_279A76
constexpr uint32_t kCODE_23D83B = 0x23D83B;  // a kicked shell's block hit (CODE_2793E1's walls)
constexpr uint32_t kDATA_21AF92 = 0x21AF92;  // the Map16 tiles a P-switch changes
constexpr uint32_t kDATA_21AF96 = 0x21AF96;  // what each one becomes
constexpr uint32_t kDATA_21AF9A = 0x21AF9A;  // and the $B4 value that goes with it

} // namespace

void Game::SetGuestDirector(Guest::Director* director) {
    guestDirector_ = director;
}

uint8_t Game::GuestLevelTile(int x, int y) const {
    // CODE_209FA5 / CODE_209F2E without the slope byte.
    if (x < 0 || y < 0) return 0;
    uint16_t flags = 0;
    const uint16_t address = GuestLevelTileAddress(x, y, &flags);
    const uint8_t tile = R8(0x7E0000u | address);
    if (R8(0x7E0000u | flags) != 0) {
        const uint32_t remap = R16(kDATA_21AB57 + R8(Ram::Global_TilesetFromHeader) * 2u);
        return R8(0x210000u | ((remap + tile) & 0xFFFF));
    }
    return tile;
}

bool Game::DebugVerticalLevel() const { return R8(Ram::Level_IsVerticalLevelFlag) != 0; }

uint16_t Game::GuestLevelTileAddress(int x, int y, uint16_t* flagAddress) const {
    // The address arithmetic of CODE_209FA5 / CODE_209F2E.
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    uint32_t row = 0, flags = 0, index = 0;
    if (R8(Ram::Level_IsVerticalLevelFlag) == 0) {
        const uint32_t screen = static_cast<uint32_t>(x >> 8) & 0x0F;
        row = R16(kDATA_218200 + screen * 2);
        flags = R16(kDATA_21821E + screen * 2);
        if ((y >> 8) != 0) {
            row += 0x100;
            flags += 0x100;
        }
        index = (static_cast<uint32_t>(y) & 0xF0) | ((static_cast<uint32_t>(x) & 0xFF) >> 4);
    } else {
        uint8_t screen = static_cast<uint8_t>(y >> 8);
        uint8_t lo = static_cast<uint8_t>(y);
        if (screen < 0x80) {
            const int sum = lo + R8(kDATA_21CEB2 + screen);
            lo = static_cast<uint8_t>(sum);
            if (sum > 0xFF || lo >= 0xF0) {
                lo = static_cast<uint8_t>(lo + 0x10);
                ++screen;
            }
        }
        row = R8(kDATA_21823C + screen) | (R8(kDATA_21824C + screen) << 8);
        flags = row + 0x2000;
        index = (static_cast<uint32_t>(lo) & 0xF0) | ((static_cast<uint32_t>(x) & 0xFF) >> 4);
    }
    if (flagAddress != nullptr) *flagAddress = static_cast<uint16_t>((flags + index) & 0xFFFF);
    return static_cast<uint16_t>((row + index) & 0xFFFF);
}

Guest::Tile Game::GuestTileAt(int x, int y) const {
    const uint8_t tile = GuestLevelTile(x, y);
    const uint8_t page = static_cast<uint8_t>(tile >> 6);
    if (tile >= R8(Ram::Global_Map16WallTileAttributeTable + page)) return Guest::Tile::Solid;
    if (tile >= R8(Ram::Global_Map16FloorTileAttributeTable + page)) return Guest::Tile::Top;
    return Guest::Tile::Empty;
}

int Game::GuestSlopeAt(int x, int y) const {
    // CODE_27B827's lookup, as a fireball finds a slope: in a level with
    // slopes ($0563), a floor tile's shape (DATA_21AAD0's table for its page,
    // indexed from the page's floor threshold) picks sixteen column heights
    // in DATA_21AC0B, the floor's offset in the cell. A slope is a shape
    // whose heights differ; flat floors and blocks are all one height.
    if (x < 0 || y < 0) return -1;
    const uint8_t tile = GuestLevelTile(x, y);
    const uint8_t page = static_cast<uint8_t>(tile >> 6);
    const uint8_t floor = R8(Ram::Global_Map16FloorTileAttributeTable + page);
    if (tile < floor) return -1;
    const uint32_t shapes = 0x210000u | R16(kDATA_21AAD0 + page * 2u);
    const uint8_t shape = R8(shapes + static_cast<uint8_t>(tile - floor));
    const uint32_t heights = kDATA_21AC0B + static_cast<uint8_t>(shape << 4); // an 8-bit ASL, as the ROM's
    const uint8_t first = R8(heights) & 0x0F;
    bool slope = false;
    for (uint32_t c = 1; c < 16 && !slope; ++c) slope = (R8(heights + c) & 0x0F) != first;
    if (!slope) return -1;
    return (y & ~0x0F) + (R8(heights + (static_cast<uint32_t>(x) & 0x0F)) & 0x0F);
}

Guest::HostView Game::GuestHostView() const {
    Guest::HostView v;
    v.host = Guest::kSmb3;
    // The screen's top line shows world Y $0542:$0543 + 1: with it at 239,
    // 1-1's ground (GuestLevelTile's floor at world 416) is drawn from line
    // 176, and small Mario's 32-line frame from line 145 (his Y 384 less
    // 239) stands on it. The player's and the attacks' boxes are world Y
    // from $0542:$0543.
    const int levelCameraY = R8(0x0543) | (R8(0x0542) << 8);
    v.cameraX = R8(0x0210) | (R8(0x12) << 8);
    v.cameraY = levelCameraY + 1;
    v.screenHeight = 192; // the status bar takes the bottom
    const uint8_t screenX = R8(Ram::Level_Player_OnScreenXPos);
    const uint8_t screenY = R8(Ram::Level_Player_OnScreenYPos);
    // CODE_27A322's box: small or ducking, else big.
    const bool big = R8(Ram::Level_Player_CurrentPowerUp) != 0;
    const bool ducking = R8(Ram::Level_Player_DuckingFlag) != 0;
    const uint32_t box = kDATA_21B016 + ((big && !ducking) ? 4u : 0u);
    Guest::PlayerView& p = v.player;
    p.x = v.cameraX + static_cast<uint8_t>(screenX + R8(box));
    p.width = R8(box + 1);
    p.y = levelCameraY + static_cast<uint8_t>(screenY + R8(box + 2));
    p.height = R8(box + 3);
    // His 32-line frame stands on the ground (Y + $20); the box ends at $1E.
    p.feet = (R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8)) + 0x20;
    p.big = big;
    p.ducking = ducking;
    p.facingRight = (R8(0xBD) & 0x40) != 0; // $40 on entering a level, facing right
    p.ySpeed = static_cast<int8_t>(R8(Ram::Level_Player_YSpeed));
    p.onGround = R8(0xA6) == 0; // Level_Player_InAirFlag
    p.star = R8(Ram::Level_Player_StarPowerTimer) != 0;
    p.invulnerable = R8(Ram::Level_Player_HurtTimer) != 0 || R8(Ram::Level_Player_IsTanookiStatueTimer) != 0;
    p.present = R8(Ram::Level_Player_DeathState) == 0 && R8(0x0583) == 0 && R8(Ram::Level_Player_BehindLayer1Flag) == 0;
    // SMB3's grab (a tester's report, 2026-10-19: he could not pick up other
    // games' enemies): Y held ($40 of the held buttons, as SMB3 tests it),
    // his hands free or holding a guest, not a frog, not in a shoe. What he
    // holds is at CODE_279671's spot: in front of him by DATA_21AFC3 (by
    // facing), $0D below his Y ($0F small).
    const bool handsFree = guestCarrying_ || (R8(Ram::Level_Player_CarryingSomethingFlag) == 0 &&
                                              R8(Ram::Level_Player_ShowCarryingAnimationFlag) == 0);
    p.wantsCarry = (R8(Ram::Global_ControllerHold1) & 0x40) != 0 && handsFree && p.present &&
                   R8(Ram::Level_Player_CurrentPowerUp) != 0x04 && R8(Ram::Level_Player_InKuriboShoeFlag) == 0;
    const int marioX = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
    const int marioY = R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8);
    p.carryX = marioX + static_cast<int8_t>(R8(kDATA_21AFC3 + (p.facingRight ? 0u : 1u)));
    p.carryY = marioY + (big ? 0x0D : 0x0F);
    v.frozen = R8(0x9C) != 0;
    // The fireballs (CODE_27B8B9 tests the point (X+8, Y+$0E)) and, on its
    // swipe frames, the tail (CODE_27A5E1).
    for (uint32_t i = 0; i < 2; ++i) {
        const uint8_t state = R8(Ram::Level_FireSpr_CurrentState + i);
        if (state != 1 && state != 2) continue;
        Guest::Attack a;
        a.kind = state == 2 ? Guest::Attack::Kind::Hammer : Guest::Attack::Kind::Fireball;
        a.x = (R8(Ram::Level_FireSpr_XPosLo + i) | (R8(Ram::Level_FireSpr_XPosHi + i) << 8)) + 4;
        a.y = (R8(Ram::Level_FireSpr_YPosLo + i) | (R8(Ram::Level_FireSpr_YPosHi + i) << 8)) + 0x0A;
        a.width = 8;
        a.height = 8;
        a.id = static_cast<int>(i);
        v.attacks.push_back(a);
    }
    const uint8_t swipe = R8(Ram::Level_Player_TailSwipeTimer);
    if (swipe == 0x0C || swipe == 0x09) {
        const uint8_t facing = (R8(0xBD) & 0x40) != 0 ? 1 : 0;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Tail;
        a.x = v.cameraX + static_cast<uint8_t>(screenX + R8(kDATA_21B02D + facing));
        a.y = levelCameraY + screenY + 0x10;
        a.width = 0x0A;
        a.height = 0x0F;
        a.id = 2;
        v.attacks.push_back(a);
    }
    // The enemies a guest's shell can knock over: slots 0-4 in their normal
    // status, 16x16 at their position.
    for (uint8_t slot = 0; slot < 5; ++slot) {
        if (R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0x02) continue;
        Guest::HostEnemy e;
        e.x = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
        e.y = R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8);
        e.id = slot;
        v.enemies.push_back(e);
    }
    // A held (status 4) or kicked (5) sprite -- a shell, a stunned enemy --
    // knocks over what it meets, as SMB3's own sprite-to-sprite pass has it
    // do to SMB3's enemies: its 16x16 box. (A tester's report, 2026-10-19:
    // SMB3's shells passed through the guests.)
    for (uint8_t slot = 0; slot < 8; ++slot) {
        const uint8_t status = R8(Ram::Level_NorSpr_CurrentStatus + slot);
        if (status != 0x04 && status != 0x05) continue;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
        a.y = R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8);
        a.width = 0x10;
        a.height = 0x10;
        a.id = 0x100 + slot; // not used up
        v.attacks.push_back(a);
    }
    // A block knocked sideways (sprite $1B, CODE_289112): CODE_27A5BC's
    // 16x16 box, its on-screen X at $07B4 and Y at $07B3 ($FF: none).
    if (R8(0x07B3) != 0xFF) {
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = v.cameraX + R8(0x07B4);
        a.y = levelCameraY + R8(0x07B3);
        a.width = 0x0F;
        a.height = 0x0F;
        a.id = 3;
        v.attacks.push_back(a);
    }
    v.tileAt = [this](int x, int y) { return GuestTileAt(x, y); };
    if (R8(0x0563) != 0) {
        v.slopeAt = [this](int x, int y) { return GuestSlopeAt(x, y); };
    }
    return v;
}

bool Game::EngineSpawnHook(void* context, uint16_t idOffset, bool vertical) {
    Game& game = *static_cast<Game*>(context);
    if (idOffset >= game.guestEntry_.size() || game.guestEntry_[idOffset] == 0 || game.guestDirector_ == nullptr) {
        return false;
    }
    const uint16_t entry = game.guestEntry_[idOffset];
    const uint8_t guestGame = static_cast<uint8_t>((entry >> 8) - 1);
    const uint8_t guestId = static_cast<uint8_t>(entry);
    // The entry's position: [X][Y] after the ID, as CODE_299BCC and
    // CODE_299E4C read them.
    const uint8_t xByte = game.R8(Ram::Level_SpriteListData + idOffset + 1);
    const uint8_t yByte = game.R8(Ram::Level_SpriteListData + idOffset + 2);
    int x = 0, y = 0;
    if (!vertical) {
        x = ((xByte >> 4) << 8) | ((xByte & 0x0F) << 4);
        y = ((yByte >> 4) << 8) | ((yByte & 0x0F) << 4);
    } else {
        x = (xByte & 0x0F) << 4;
        y = ((yByte >> 4) << 8) | ((yByte & 0x0F) << 4);
    }
    const Guest::HostView view = game.GuestHostView();
    return game.guestDirector_->Spawn(guestGame, guestId, x, y, idOffset, view);
}

void Game::GuestFrame() {
    if (guestDirector_ == nullptr || guestDirector_->Empty()) {
        return;
    }
    const Guest::HostView view = GuestHostView();
    Guest::Events events;
    guestDirector_->Step(view, events);
    // The guests' sounds, on channels this frame left free.
    const uint32_t channels[3] = {Ram::Global_SoundCh1, Ram::Global_SoundCh2, Ram::Global_SoundCh3};
    for (int i = 0; i < 3; ++i) {
        if (events.sound[i] != 0 && R8(channels[i]) == 0) W8(channels[i], events.sound[i]);
    }
    if (events.hurt) {
        RunLevelEngine(0x27A4C6, 0x00, 0x00, 0x00); // CODE_27A4C7
    }
    // A guest in his hands: SMB3's carrying poses (the flag CODE_278FF4 copies
    // into $06A5 next frame, as a held sprite of SMB3's own sets it), and
    // its kick when he lets go.
    guestCarrying_ = events.carrying;
    if (events.carrying) W8(Ram::Level_Player_ShowCarryingAnimationFlag, 0x01);
    if (events.letGo) W8(Ram::Level_Player_KickAnimationTimer, 0x0C);
    if (events.bounce) {
        W8(Ram::Level_Player_YSpeed, kStompYSpeed);
        W8(Ram::Global_SoundCh1, kSoundContact);
    }
    if (events.kick) {
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_KickShell));
    }
    if (events.points > 0) {
        const uint16_t points = static_cast<uint16_t>(R16(Ram::Global_PointsToGiveLo) + events.points / 10);
        W16(Ram::Global_PointsToGiveLo, points);
    }
    if (events.ride && R8(Ram::Level_Player_DeathState) == 0 && (R8(Ram::Level_Player_YSpeed) & 0x80) == 0) {
        // Standing on a guest: feet (Y + $20) on its top, grounded, carried.
        const int y = events.rideTop - 0x20;
        W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y));
        W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(y >> 8));
        W8(Ram::Level_Player_YSpeed, 0x00);
        W8(0xA6, 0x00); // Level_Player_InAirFlag
        const int x = (R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8)) + events.rideDX;
        W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
        W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
    }
    for (int i = 0; i < events.lives; ++i) {
        const uint32_t lives = Ram::Level_Player_MariosLives + R8(Ram::Level_Player_CurrentCharacter);
        if (R8(lives) < 99) W8(lives, static_cast<uint8_t>(R8(lives) + 1));
    }
    for (int id : events.attacksUsed) {
        if (id < 2 && R8(Ram::Level_FireSpr_CurrentState + static_cast<uint32_t>(id)) == 1) {
            W8(Ram::Level_FireSpr_CurrentState + static_cast<uint32_t>(id), 0x03); // CODE_27B6A8: it bursts
        }
    }
    for (int slot : events.enemiesHit) {
        // CODE_27A615, the tail's knock-over, with the enemy's own box.
        const int levelCameraY = R8(0x0543) | (R8(0x0542) << 8);
        const int cameraX = R8(0x0210) | (R8(0x12) << 8);
        W8(0x02, static_cast<uint8_t>((R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8)) - cameraX));
        W8(0x03, 0x10);
        W8(0x06, static_cast<uint8_t>((R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8)) - levelCameraY));
        W8(0x07, 0x10);
        RunLevelEngine(0x27A614, 0x00, static_cast<uint8_t>(slot), 0x00);
    }
    for (const Guest::Events::Point& hit : events.shellHits) {
        GuestShellHit(hit.x, hit.y);
    }
    for (const Guest::Despawn& d : events.despawned) {
        // Gone off screen: its entry may spawn again, as a culled sprite's
        // does (CODE_279C34). Killed: it stays spawned.
        if (d.offscreen && d.cookie >= 1) {
            const uint32_t index = (d.cookie - 1) / 3;
            W8(0x1B10 + index, static_cast<uint8_t>(R8(0x1B10 + index) & 0x7F));
        }
    }
}

// A guest's kicked shell ran into the cell at world (x, y): what SMB3's own
// kicked shell does there (CODE_2793E1's wall hit) -- the tile its probe
// reads (CODE_278EA9, with SMB3_ModifyMap16IDForPSwitchAffectedBlocks: a
// brick a P-switch made a coin is a coin), its cell in $0C-$0F as
// $1F78-$1F7B hold it, and CODE_23D83B, which breaks a brick, bumps a ?
// block for its item, and leaves any other wall alone. Only on screen, as
// CODE_279414 asks. Run after the sprite passes, as GuestPlayerLevelHits is.
void Game::GuestShellHit(int x, int y) {
    const int cameraX = R8(0x0210) | (R8(0x12) << 8);
    if (x < cameraX || x >= cameraX + 0x100 || y < 0) return;
    uint8_t tile = GuestLevelTile(x, y);
    if (R8(Ram::Level_PSwitchTimer) != 0) {
        for (uint32_t i = 0; i < 4; ++i) {
            if (tile == R8(kDATA_21AF92 + i)) {
                W8(0xB4, R8(kDATA_21AF9A + i));
                tile = R8(kDATA_21AF96 + i);
                break;
            }
        }
    }
    W8(0x0C, static_cast<uint8_t>(y >> 8));
    W8(0x0D, static_cast<uint8_t>(y & 0xF0));
    W8(0x0E, static_cast<uint8_t>(x >> 8));
    W8(0x0F, static_cast<uint8_t>(x));
    RunLevelEngine(kCODE_23D83B, tile, 0x00, 0x00);
}

bool Game::DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y) {
    return guestDirector_ != nullptr && guestDirector_->Spawn(game, id, x, y, 0, GuestHostView());
}

void Game::GuestPresent() {
    if (guestDirector_ == nullptr) {
        return;
    }
    // The pause menu ($037A): the level loop hides all of SMB3's own
    // sprites while it is up (CODE_208E19), so the guests too.
    if (R8(0x037A) != 0) {
        guestDirector_->Hide();
        return;
    }
    guestDirector_->Present();
}

void Game::GuestForget() {
    guestEntry_.fill(0);
    guestEntries_ = false;
    if (guestDirector_ != nullptr) {
        guestDirector_->Clear();
    }
}

} // namespace Games::SMB3
