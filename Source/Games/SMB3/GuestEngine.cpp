// SMB3's enemies as guests in another game's level (Games/Guest/Guest.h).
// Not in the cartridge.
//
// A second SMB3 on a Soup::Bus of its own (the cartridge's ROM copied in),
// whose LevelEngine runs only the level loop's sprite passes -- $278FC1 (the
// normal sprites, the generators), $27BE7E (the score popups), $27B299 (the
// extended sprites) and $27DC9E -- against a level this file writes into
// its RAM each frame from the host's scene:
//  - the camera: X is the host's (the level buffer's sixteen screens wrap);
//    Y is a band of SMB3's 27-row level, its top the host camera's Y less a
//    whole number of rows, so the rows are the host's, with the screen near
//    the band's middle. $0542:$0543 stays $8F: SMB3 draws a sprite at its Y
//    less $0543, and lands one on rows counted from $0543 + 1
//    (CODE_278B67), which at rest in its own levels is $EF -- a row's last
//    line, as $8F is. The drawing is then moved to the host's screen.
//  - the level: tileset 1's floor and wall thresholds (SetMap16TileAttribute-
//    DataTable), and three screens of the level buffer around the camera
//    filled from the host's terrain with a tile of each kind -- nothing, a
//    floor only, solid -- chosen from those thresholds;
//  - the player: position, on-screen position, size, ducking, the facing
//    and in-air bits, the speed sign CODE_27A322's stomp test reads, and
//    the star and hurt timers; a player who is not there is $0583.
// CODE_27A4C7 (the hurt) and CODE_27A547 (the death) report to the host
// instead (LevelEngine::SetGuestReport); a stomp is the player's Y speed
// turned upward (CODE_279A76's $C0); points are what reached PointsToGive,
// in tens; a kick is the kick sound. The host's attacks hit as SMB3's own
// of their kind (the attack loop below).
//
// Graphics: SMB3's enemies need their level's sprite graphics setting
// (SpriteHomes.h). Each enemy draws from a bank of its own home setting:
// the global sprite sets and rows, with that setting's regions and rows
// over them, one bank per setting the guests use (Guest::kSmb3BankFirst on).
// A slot's OAM entries are found by the slot hook's diff, as in the enemy
// shuffle; an extended sprite takes its owner's bank, anything else (a
// score popup, a puff) the first bank's, which holds the globals too.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <vector>

#include "Core/Bus.h"
#include "Core/PPU.h"
#include "Games/Guest/Guest.h"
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
constexpr uint32_t kDATA_21B0FB = 0x21B0FB; // a sprite ID's tile-detect set, high nibble
constexpr uint32_t kDATA_21AD84 = 0x21AD84; // the water tiles' thresholds, per tile group ($0560) * 4 + page
constexpr uint32_t kDATA_21AE78 = 0x21AE78; // a sprite ID's property bits ($80: a kicked shell passes it)
constexpr uint32_t kDATA_21B033 = 0x21B033; // per status: nonzero, nothing hits it
// The screen's top in the band: rows 13 on, so the 14-row screen ends at the
// band's last row. It puts an SMB1 floor (screen $D0) at $1A0, a level's
// lowest ground: a Bro standing there has Y $180, and the Bros read Y's low
// byte to pick a jump (CODE_22B2B8) -- from $80 up only the high one. With
// the screen at row 9 they took the short hop, whose 40 frames of passing
// through the ground carried them through SMB1's floor and off the stage.
constexpr int kScreenTopRow = 13;
constexpr uint8_t kSpawnSlots = 5;          // CODE_299BBF: slots 4 down to 0
constexpr uint8_t kSlots = 8;
constexpr uint8_t kObsel = 0x03;            // Game.cpp's OBSEL mirror: 8x8/16x16, base $6000
constexpr uint8_t kStartingLives = 4;
constexpr int kLevelCamera = kScreenTopRow * 16 - 1; // $0542:$0543, a row's last line

} // namespace

class GuestEngine final : public Guest::Engine {
public:
    GuestEngine(Soup::Bus& hostBus, Soup::PPU& hostPpu) : bus_(std::make_unique<Soup::Bus>()), ppu_(hostPpu) {
        bus_->CopyRomFrom(hostBus);
        homes_ = SpriteHomes::Scan(Reader());
        Initialize();
    }

    bool Spawn(uint8_t id, int x, int y, uint32_t cookie, const Guest::HostView& view) override {
        const int home = FirstHome(homes_[id]);
        if (home < 0 || x < 0) {
            return false; // no level says which graphics it needs
        }
        if (!bandSet_) {
            SetBand(view);
        }
        // (x, y) is the cell a 16-pixel enemy stands in. A 32-pixel one (the
        // Bros, the giants: tile-detect set 2 in DATA_21B0FB) stands a row
        // higher, as SMB3's own lists place it, or it lands half in the floor.
        const int guestY = y - bandTop_ - ((R8(kDATA_21B0FB + id) >> 4) == 0x2 ? 0x10 : 0);
        if (guestY < 0 || guestY >= kLevelRows * 16) {
            return false;
        }
        for (uint8_t slot = 0; slot < kSpawnSlots; ++slot) {
            if (R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0) continue;
            // CODE_299BCC's writes, with the entry index none.
            const uint8_t xLo = static_cast<uint8_t>(x), xHi = static_cast<uint8_t>(x >> 8);
            const uint8_t yLo = static_cast<uint8_t>(guestY), yHi = static_cast<uint8_t>(guestY >> 8);
            for (uint32_t a : {Ram::Level_NorSpr_XPosLo, 0x7FC532u, 0x7FC53Au}) W8(a + slot, xLo);
            for (uint32_t a : {Ram::Level_NorSpr_XPosHi, 0x7FC542u, 0x7FC54Au}) W8(a + slot, xHi);
            for (uint32_t a : {Ram::Level_NorSpr_YPosLo, 0x7FC552u, 0x7FC55Au}) W8(a + slot, yLo);
            for (uint32_t a : {Ram::Level_NorSpr_YPosHi, 0x7FC562u, 0x7FC56Au}) W8(a + slot, yHi);
            W8(Ram::Level_NorSpr_SpriteID + slot, id);
            W8(0x7FC572 + slot, 0x04);
            W8(0x7FC57A + slot, 0x00);
            W8(0x0659 + slot, 0xFF);
            W8(Ram::Level_NorSpr_CurrentStatus + slot, 0x01); // init next frame
            const uint8_t bank = BankForHome(home);
            slotBank_[slot] = bank;
            idBank_[id] = bank;
            cookies_[slot] = cookie;
            live_[slot] = true;
            lastX_[slot] = x;
            return true;
        }
        return false;
    }

    void Step(const Guest::HostView& view, Guest::Events& events) override {
        // The band, moved by whole rows as the host's camera moves.
        const int oldTop = bandTop_;
        SetBand(view);
        if (const int dy = bandTop_ - oldTop; dy != 0) {
            ShiftY(-dy);
        }
        const int cameraX = std::max(0, view.cameraX);
        cameraX_ = cameraX;
        W8(0x0210, static_cast<uint8_t>(cameraX));
        W8(0x0211, static_cast<uint8_t>(cameraX >> 8));
        W8(0x12, static_cast<uint8_t>(cameraX >> 8));
        const int levelCamera = kLevelCamera;
        drawOffset_ = levelCamera - screenTop_; // guest OAM Y -> host screen Y
        W8(0x0543, static_cast<uint8_t>(levelCamera));
        W8(0x0542, static_cast<uint8_t>(levelCamera >> 8));
        W8(0x0216, static_cast<uint8_t>(levelCamera));

        // The player.
        const Guest::PlayerView& p = view.player;
        const int px = std::clamp(p.x + p.width / 2 - 8, 0, 0xFFFF);
        const int py = std::clamp(p.y + p.height - bandTop_ - 0x20, 0, 0x1FF);
        W8(Ram::Level_Player_XPosLo, static_cast<uint8_t>(px));
        W8(Ram::Level_Player_XPosHi, static_cast<uint8_t>(px >> 8));
        W8(Ram::Level_Player_YPosLo, static_cast<uint8_t>(py));
        W8(Ram::Level_Player_YPosHi, static_cast<uint8_t>(py >> 8));
        W8(Ram::Level_Player_OnScreenXPos, static_cast<uint8_t>(px - cameraX));
        W8(Ram::Level_Player_OnScreenYPos, static_cast<uint8_t>(py - levelCamera));
        W8(Ram::Level_Player_CurrentPowerUp, p.big ? 0x01 : 0x00);
        W8(Ram::Level_Player_DuckingFlag, (p.big && p.ducking) ? 0x01 : 0x00);
        W8(0xBD, p.facingRight ? 0x40 : 0x00);
        W8(0xA6, p.onGround ? 0x00 : 0x01);
        const uint8_t ySpeed = p.onGround ? 0x00 : (p.ySpeed > 0 ? 0x20 : (p.ySpeed < 0 ? 0xE0 : 0x00));
        W8(Ram::Level_Player_YSpeed, ySpeed);
        W8(Ram::Level_Player_XSpeed, 0x00);
        W8(Ram::Level_Player_StarPowerTimer, p.star ? 0x10 : 0x00);
        W8(Ram::Level_Player_HurtTimer, p.invulnerable ? 0x10 : 0x00);
        W8(0x0583, p.present ? 0x00 : 0x01);
        W8(0x9C, view.frozen ? 0x01 : 0x00);
        W8(Ram::Level_Player_TailSwipeTimer, 0x00);

        FillTerrain(view);

        // The frame: the counter the VBlank would step, the RNG, OAM parked.
        W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
        GetRand();
        for (uint32_t e = 0; e < 128; ++e) {
            W8(OAMBuffer::Base + e * 4, 0x00);
            W8(OAMBuffer::Base + e * 4 + 1, 0xF0);
            W8(0x0A20 + e, 0x00);
        }
        tags_.fill(0);
        W16(Ram::Global_PointsToGiveLo, 0x0000);
        W8(Ram::Level_Player_MariosLives, kStartingLives);

        LevelEngine::GuestReport report;
        bool ok = Run(0x278FC1, 0, &report) && Run(0x27BE7E, 0, &report) && Run(0x27B299, 0, &report) &&
                  Run(0x27DC9E, 0, &report);

        // The host's attacks, each as SMB3's own of its kind hits a sprite:
        //  - a fireball or a hammer through SMB3's fireball (CODE_27B890,
        //    FireballHits): the sprite's DATA_21AE78 bits decide -- passed
        //    through, its fireball hit points, or knocked off for points;
        //  - a kicked shell or a POW's quake as SMB3's kicked shell kills
        //    (CODE_27945B, ShellKills), unless DATA_21AE78's $80;
        //  - the tail through its knock-over (CODE_27A615), which turns a
        //    Koopa over, as SMB3's tail does.
        // (Everything went through the knock-over until 2026-10-20: a Koopa
        // only ever turned over, and got up again.)
        for (const Guest::Attack& attack : view.attacks) {
            using Kind = Guest::Attack::Kind;
            const bool quake = attack.kind == Kind::Quake;
            const int screenX = attack.x - cameraX;
            const int screenY = attack.y - bandTop_ - levelCamera;
            if (!ok || (!quake && (screenX < 0 || screenX > 0xFF || screenY < 0 || screenY > 0xFF))) continue;
            if (attack.kind == Kind::Fireball || attack.kind == Kind::Hammer) {
                bool burst = false;
                ok = FireballHits(attack, &report, burst);
                if (burst) events.attacksUsed.push_back(attack.id);
                continue;
            }
            for (uint8_t slot = 0; slot < kSlots; ++slot) {
                const uint8_t before = R8(Ram::Level_NorSpr_CurrentStatus + slot);
                if (!live_[slot] || before < 0x02 || R8(kDATA_21B033 + before) != 0) continue;
                const int sx = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
                const int sy = (R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8)) + bandTop_;
                if (attack.kind == Kind::Tail) {
                    W8(0x02, static_cast<uint8_t>(screenX));
                    W8(0x03, static_cast<uint8_t>(std::min(attack.width, 0xFF)));
                    W8(0x06, static_cast<uint8_t>(screenY));
                    W8(0x07, static_cast<uint8_t>(std::min(attack.height, 0xFF)));
                    ok = ok && Run(0x27A614, slot, &report);
                    if (R8(Ram::Level_NorSpr_CurrentStatus + slot) != before) events.attacksUsed.push_back(attack.id);
                    continue;
                }
                if (quake) {
                    // A POW's quake: each guest standing on the host's ground
                    // (under its 16x16 box, on a floor or a slope within 2 px).
                    bool grounded = false;
                    for (int y = sy + 0x10; y <= sy + 0x12 && !grounded; ++y) {
                        const Guest::Tile t = view.tileAt ? view.tileAt(sx + 8, y) : Guest::Tile::Empty;
                        grounded = t == Guest::Tile::Solid || t == Guest::Tile::Top ||
                                   (view.slopeAt && Guest::SlopeFloor(view, sx + 8, y) >= 0 && Guest::SlopeFloor(view, sx + 8, y) <= y);
                    }
                    const int qx = sx - cameraX, qy = sy - bandTop_ - levelCamera;
                    if (!grounded || qx < -0x10 || qx > 0xFF || qy < 0 || qy > 0xFF) continue;
                } else if (attack.x > sx + 0x0F || attack.x + attack.width <= sx || attack.y > sy + 0x0F ||
                           attack.y + attack.height <= sy) {
                    continue;
                }
                if ((R8(kDATA_21AE78 + R8(Ram::Level_NorSpr_SpriteID + slot)) & 0x80) != 0) continue; // a shell passes it
                ok = ok && ShellKills(slot, quake ? 0 : attack.x + attack.width / 2 < sx + 8 ? 1 : -1, &report);
                events.attacksUsed.push_back(attack.id);
            }
        }
        if (!ok) {
            Clear(); // a routine this port cannot run for a guest: they go
            return;
        }

        events.hurt = events.hurt || report.hurt || report.killed;
        // Standing on a sprite that carries him (the Parabuzzy, $9F: $0797,x
        // marks the player on it): SMB3 put its player on top -- his Y the
        // sprite's less $1B, his Y speed 0, $A6 clear -- and moved him by
        // $074D. That is the host's ride: his feet there, carried as far.
        // (A tester's report, 2026-10-19: SMB1's Mario fell into Para-Beetles
        // and was hurt.)
        for (uint8_t slot = 0; slot < kSlots && !events.ride; ++slot) {
            if (!live_[slot] || R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0x02 || R8(0x0797 + slot) == 0) continue;
            const int newY = R8(Ram::Level_Player_YPosLo) | (R8(Ram::Level_Player_YPosHi) << 8);
            if (newY == py || R8(0xA6) != 0 || R8(Ram::Level_Player_YSpeed) != 0) continue;
            const int newX = R8(Ram::Level_Player_XPosLo) | (R8(Ram::Level_Player_XPosHi) << 8);
            events.ride = true;
            events.rideTop = newY + bandTop_ + 0x20;
            events.rideDX = newX - px;
        }
        if (R8(Ram::Level_Player_YSpeed) != ySpeed && (R8(Ram::Level_Player_YSpeed) & 0x80) != 0) {
            events.bounce = true;
        }
        if (R8(Ram::Global_SoundCh1) == Def::Define_SMAS_Sound0060_KickShell) {
            events.kick = true;
        }
        events.points += R16(Ram::Global_PointsToGiveLo) * 10;
        events.lives += std::max(0, R8(Ram::Level_Player_MariosLives) - kStartingLives);
        if (R8(Ram::Global_SoundCh1) != 0) events.sound[0] = R8(Ram::Global_SoundCh1);
        if (R8(Ram::Global_SoundCh2) != 0) events.sound[1] = R8(Ram::Global_SoundCh2);
        if (R8(Ram::Global_SoundCh3) != 0) events.sound[2] = R8(Ram::Global_SoundCh3);
        for (uint32_t a : {Ram::Global_SoundCh1, Ram::Global_SoundCh2, Ram::Global_SoundCh3, Ram::Global_MusicCh1}) {
            W8(a, 0x00);
        }

        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (!live_[slot]) continue;
            if (R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0) {
                lastX_[slot] = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
                continue;
            }
            live_[slot] = false;
            const bool offscreen = lastX_[slot] < view.cameraX - 0x30 || lastX_[slot] > view.cameraX + 0x100 + 0x30;
            events.despawned.push_back({cookies_[slot], offscreen});
        }
    }

    void Draw(std::vector<Soup::PPU::GuestObj>& out) override {
        const uint8_t fallback = firstBank_;
        // An entry no slot's pass wrote (a wing, drawn after the slot loop)
        // takes the bank of the guest it is drawn beside.
        auto nearest = [&](int x, int y) {
            int best = 32 * 2;
            uint8_t bank = fallback;
            for (uint8_t slot = 0; slot < kSlots; ++slot) {
                if (!live_[slot] || R8(Ram::Level_NorSpr_CurrentStatus + slot) == 0) continue;
                const int sx = (R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8)) - cameraX_;
                const int sy = (R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8)) - kLevelCamera;
                const int d = std::abs(x - sx) + std::abs(y - sy);
                if (d < best) {
                    best = d;
                    bank = slotBank_[slot];
                }
            }
            return bank;
        };
        for (uint32_t e = 0; e < 128; ++e) {
            const uint32_t entry = OAMBuffer::Base + e * 4;
            const uint8_t y = R8(entry + 1);
            if (y == 0xF0) continue;
            const uint8_t size = R8(0x0A20 + e);
            Soup::PPU::GuestObj o;
            int x = R8(entry) | ((size & 0x01) != 0 ? 0x100 : 0);
            if (x >= 256) x -= 512;
            o.x = static_cast<int16_t>(x);
            o.y = static_cast<uint8_t>(y + drawOffset_);
            o.tile = static_cast<uint16_t>(R8(entry + 2) | ((R8(entry + 3) & 0x01) << 8));
            o.attr = R8(entry + 3);
            o.large = (size & 0x02) != 0;
            o.bank = tags_[e] != 0 ? tags_[e] : nearest(x, y);
            o.obsel = kObsel;
            if (o.bank != 0) out.push_back(o);
        }
    }

    void Hazards(std::vector<Guest::Attack>& out) override {
        // A kicked shell: CODE_27A5BC's 16x16 box, on-screen X $07B4, Y $07B3.
        if (R8(0x07B3) == 0xFF) return;
        Guest::Attack a;
        a.kind = Guest::Attack::Kind::Shell;
        a.x = cameraX_ + R8(0x07B4);
        a.y = bandTop_ + kLevelCamera + R8(0x07B3);
        a.width = 0x0F;
        a.height = 0x0F;
        out.push_back(a);
    }

    void Clear() override {
        for (uint8_t slot = 0; slot < kSlots; ++slot) W8(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
        for (uint8_t i = 0; i < 10; ++i) W8(Ram::Level_ExtSpr_SpriteID + i, 0x00);
        for (uint8_t i = 0; i < 5; ++i) W8(0x079F + i, 0x00); // the score popups
        live_.fill(false);
        bandSet_ = false;
    }

    bool Empty() const override {
        return std::none_of(live_.begin(), live_.end(), [](bool b) { return b; });
    }

private:
    uint8_t R8(uint32_t a) const { return bus_->Read8(a & 0xFFFFFF); }
    uint16_t R16(uint32_t a) const { return static_cast<uint16_t>(R8(a) | (R8(a + 1) << 8)); }
    void W8(uint32_t a, uint8_t v) { bus_->Write8(a & 0xFFFFFF, v); }
    void W16(uint32_t a, uint16_t v) {
        W8(a, static_cast<uint8_t>(v));
        W8(a + 1, static_cast<uint8_t>(v >> 8));
    }
    SpriteHomes::Reader Reader() const {
        return [this](uint32_t a) { return R8(a); };
    }

    void Initialize() {
        // A plains level in play: tileset 1, sixteen screens, no list, no
        // generator, the first frame's sweep (CODE_29A100) already done.
        W8(Ram::Global_TilesetFromHeader, kGuestTileset);
        const uint32_t source = R8(kDATA_209607 + 3u * kGuestTileset) | (R8(kDATA_209607 + 3u * kGuestTileset + 1) << 8) |
                                (static_cast<uint32_t>(R8(kDATA_209607 + 3u * kGuestTileset + 2)) << 16);
        for (uint32_t i = 0; i < 8; ++i) W8(Ram::Global_Map16FloorTileAttributeTable + i, R8(source + i));
        ChooseTiles();
        W8(Ram::Level_IsVerticalLevelFlag, 0x00);
        W8(Ram::Level_ScreensInLvl, 0x0F);
        W8(0x0561, 0x01);
        for (uint32_t i = 0; i < 0x10; ++i) W8(0x1B00 + i, 0xFF);
        W8(Ram::Level_SpriteListData, 0x00);
        W8(Ram::Level_SpriteListData + 1, 0xFF);
        W8(Ram::Level_GenSpr_SpriteID, 0x00);
        W8(Ram::Global_CurrentWorld, 0x00);
        W8(Ram::Level_Player_CurrentCharacter, 0x00);
        W8(Ram::Level_Player_DeathState, 0x00);
        for (uint32_t a = Ram::Global_RandomByte01; a <= Ram::Global_RandomByte0A; ++a) W8(a, 0x88);
        // Every screen's flag row clear: no cell goes through a remap.
        for (uint32_t screen = 0; screen < 16; ++screen) {
            const uint32_t flags = 0x7E0000u | R16(kDATA_21821E + screen * 2);
            for (uint32_t i = 0; i < 0x1B0; ++i) W8(flags + i, 0x00);
        }
    }

    void ChooseTiles() {
        // From the thresholds: a floor is tile >= floor[page], a wall tile
        // >= wall[page]. Nothing is the page-0 tile below both; a floor only,
        // the first floor tile of a page whose walls start later; solid, the
        // first wall tile of a page.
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
        // Water, for a host's underwater level: CODE_278D06's test -- below
        // a page's floor, not $D7/$E0/$E1, and above DATA_21AD84's threshold
        // for the tile group ($0560) and page. None: the host's water is air.
        tileWater_ = tileEmpty_;
        for (int page = 3; page >= 0 && tileWater_ == tileEmpty_; --page) {
            const int threshold = R8(kDATA_21AD84 + R8(0x0560) * 4u + static_cast<uint32_t>(page));
            for (int t = std::max(page * 0x40, threshold + 1); t < std::min(page * 0x40 + 0x40, int{floorAt(page)}); ++t) {
                if (t == 0xD7 || t == 0xE0 || t == 0xE1) continue;
                tileWater_ = static_cast<uint8_t>(t);
                break;
            }
        }
    }

    void SetBand(const Guest::HostView& view) {
        // The screen's top kScreenTopRow rows into the band, keeping the
        // host camera's position within its row.
        screenTop_ = kScreenTopRow * 16 + (view.cameraY & 0x0F);
        bandTop_ = view.cameraY - screenTop_;
        bandSet_ = true;
    }

    void ShiftY(int dy) {
        auto shift = [&](uint32_t lo, uint32_t hi, uint8_t i) {
            const int y = ((R8(hi + i) << 8) | R8(lo + i)) + dy;
            W8(lo + i, static_cast<uint8_t>(y));
            W8(hi + i, static_cast<uint8_t>(y >> 8));
        };
        for (uint8_t slot = 0; slot < kSlots; ++slot) shift(Ram::Level_NorSpr_YPosLo, Ram::Level_NorSpr_YPosHi, slot);
        for (uint8_t i = 0; i < 10; ++i) shift(Ram::Level_ExtSpr_YPosLo, Ram::Level_ExtSpr_YPosHi, i);
    }

    void FillTerrain(const Guest::HostView& view) {
        // Three screens around the camera, every row of the band.
        const int firstScreen = std::max(0, view.cameraX >> 8) - 1;
        for (int screen = firstScreen; screen <= firstScreen + 2; ++screen) {
            // Left of the level's start: nothing (the band's screen there,
            // (screen & $0F), still held an earlier screen's terrain, which
            // his probes at X < 0 read -- a wall that lifted him and let
            // him sink through the floor at the screen's left edge).
            const bool beforeStart = screen < 0;
            const uint32_t base = R16(kDATA_218200 + (static_cast<uint32_t>(screen) & 0x0F) * 2);
            for (int row = 0; row < kLevelRows; ++row) {
                const int worldY = bandTop_ + row * 16 + 8;
                const uint32_t rowBase = base + (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0);
                for (int column = 0; column < 16; ++column) {
                    // An underwater host -- SMB1's and The Lost Levels' water
                    // levels -- is water wherever it is not ground: SMB3 swims
                    // a sprite only in a water tile ($06B7, CODE_28E654). Not
                    // in screen 15: SMB3's levels have 15 screens, and
                    // DATA_218200's 16th entry is DATA_21821E's first, screen
                    // 0's flag rows -- a water tile there sends every cell of
                    // screen 0 through the tileset's remap (CODE_278EA9).
                    const bool flagRows = (screen & 0x0F) == 0x0F;
                    uint8_t tile = view.water && !flagRows ? tileWater_ : tileEmpty_;
                    if (view.tileAt && !beforeStart) {
                        switch (view.tileAt(screen * 256 + column * 16 + 8, worldY)) {
                            case Guest::Tile::Solid: tile = tileSolid_; break;
                            case Guest::Tile::Top: tile = tileTop_; break;
                            default: break;
                        }
                    }
                    W8(0x7E0000u | ((rowBase + static_cast<uint32_t>(column)) & 0xFFFF), tile);
                }
            }
        }
    }

    void GetRand() {
        // SMB3_GetRand_Main, as Game::GetRand.
        const uint8_t b1 = static_cast<uint8_t>(R8(Ram::Global_RandomByte01) & 0x02);
        bool carry = ((R8(Ram::Global_RandomByte02) & 0x02) ^ b1) != 0;
        for (uint32_t address = Ram::Global_RandomByte01; address <= Ram::Global_RandomByte0A; ++address) {
            const uint8_t v = R8(address);
            W8(address, static_cast<uint8_t>((carry ? 0x80 : 0x00) | (v >> 1)));
            carry = (v & 0x01) != 0;
        }
    }

    static int FirstHome(uint64_t homes) {
        for (int h = 0; h < 64; ++h) {
            if ((homes & (uint64_t{1} << h)) != 0 && h != SpriteHomes::kSettingThroneRoom) return h;
        }
        return -1;
    }

    uint8_t BankForHome(int home) {
        if (bankOfHome_[static_cast<size_t>(home)] != 0) return bankOfHome_[static_cast<size_t>(home)];
        if (banksUsed_ >= Guest::kSmb3BankCount) return firstBank_;
        const uint8_t bank = static_cast<uint8_t>(Guest::kSmb3BankFirst + banksUsed_++);
        std::vector<uint8_t> vram(0x10000, 0x00), colors(0x100, 0x00);
        SpriteHomes::Globals(Reader(), vram.data(), colors.data());
        SpriteHomes::Overlay(Reader(), static_cast<uint8_t>(home), vram.data(), colors.data());
        ppu_.SetGuestBank(bank, vram.data(), colors.data(), true); // the Director's: kept through a detour's restore
        bankOfHome_[static_cast<size_t>(home)] = bank;
        if (firstBank_ == 0) firstBank_ = bank;
        return bank;
    }

    static void SlotHook(void* context, uint8_t kind, uint8_t slot, bool after) {
        GuestEngine& self = *static_cast<GuestEngine*>(context);
        if (!after) {
            for (uint32_t i = 0; i < self.oamBefore_.size(); ++i) self.oamBefore_[i] = self.R8(OAMBuffer::Base + i);
            return;
        }
        uint8_t bank = 0;
        if (kind == 0) {
            if (slot < kSlots && self.R8(Ram::Level_NorSpr_CurrentStatus + slot) != 0) bank = self.slotBank_[slot];
        } else if (const uint8_t owner = SpriteHomes::ExtendedSpriteOwner(self.R8(Ram::Level_ExtSpr_SpriteID + slot));
                   owner != 0) {
            bank = self.idBank_[owner];
        }
        if (bank == 0) return;
        for (uint32_t e = 0; e < 128; ++e) {
            for (uint32_t b = 0; b < 4; ++b) {
                if (self.R8(OAMBuffer::Base + e * 4 + b) != self.oamBefore_[e * 4 + b]) {
                    self.tags_[e] = bank;
                    break;
                }
            }
        }
    }

    // SMB3's fireball against the five sprites (CODE_27B890), the host's
    // fireball staged in fireball slot 0 (a hammer: state 2), which the
    // guests' stand-in player never throws from (his power-up is never fire
    // here). Its X speed is the side a knocked sprite goes (CODE_27B939):
    // away from the fireball, by the first sprite its box meets. `burst`: it
    // hit something and burst (CODE_27B6A8's state 3).
    bool FireballHits(const Guest::Attack& attack, LevelEngine::GuestReport* report, bool& burst) {
        const uint8_t state = attack.kind == Guest::Attack::Kind::Hammer ? 0x02 : 0x01;
        const int x = std::max(attack.x, 0), y = std::max(attack.y - bandTop_, 0);
        bool right = true;
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (!live_[slot] || R8(Ram::Level_NorSpr_CurrentStatus + slot) < 0x02) continue;
            const int sx = R8(Ram::Level_NorSpr_XPosLo + slot) | (R8(Ram::Level_NorSpr_XPosHi + slot) << 8);
            const int sy = R8(Ram::Level_NorSpr_YPosLo + slot) | (R8(Ram::Level_NorSpr_YPosHi + slot) << 8);
            if (x > sx + 0x0F || x + attack.width <= sx || y > sy + 0x0F || y + attack.height <= sy) continue;
            right = x + attack.width / 2 < sx + 8;
            break;
        }
        W8(Ram::Level_FireSpr_XPosLo, static_cast<uint8_t>(x));
        W8(Ram::Level_FireSpr_XPosHi, static_cast<uint8_t>(x >> 8));
        W8(Ram::Level_FireSpr_YPosLo, static_cast<uint8_t>(y));
        W8(Ram::Level_FireSpr_YPosHi, static_cast<uint8_t>(y >> 8));
        W8(Ram::Level_FireSpr_XSpeed, right ? 0x30 : 0xD0);
        W8(Ram::Level_FireSpr_YSpeed, 0x00);
        W8(Ram::Level_FireSpr_CurrentState, state);
        W8(0x9B, 0x00);
        const bool ok = Run(0x27B890, 0x00, report);
        burst = R8(Ram::Level_FireSpr_CurrentState) != state;
        W8(Ram::Level_FireSpr_CurrentState, 0x00);
        return ok;
    }

    // SMB3's kicked shell kills the sprite in `slot` (CODE_27945B, from the
    // shell's side): the stomp sound, pushed the shell's way (`push` +1 right,
    // -1 left; 0, a POW's quake, which has no side: it dies where it stood),
    // CODE_279527 (status 6, the hop, the hit star) and a fireball's 100
    // points (CODE_278A94's 5).
    bool ShellKills(uint8_t slot, int push, LevelEngine::GuestReport* report) {
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_Stomp1));
        W8(Ram::Level_NorSpr_XSpeed + slot, push > 0 ? 0x10 : push < 0 ? 0xF0 : 0x00);
        return Run(0x279526, slot, report) && Run(0x278A94, slot, report, 0x05); // (CODE_279527 is at $279526)
    }

    static void IgnoreHostCall(void*, uint32_t) {}
    static void IgnoreWait(void*) {}

    bool Run(uint32_t address, uint8_t x, LevelEngine::GuestReport* report, uint8_t a = 0x00) {
        LevelEngine engine(*bus_);
        engine.SetSlotHook(&GuestEngine::SlotHook, this);
        engine.SetGuestReport(report);
        engine.SetHostHook(&GuestEngine::IgnoreHostCall, this);
        engine.SetWaitHook(&GuestEngine::IgnoreWait, this);
        try {
            return engine.Run(address, a, x, 0x00);
        } catch (const LevelEngine::NotTranslated&) {
            return false;
        }
    }

    std::unique_ptr<Soup::Bus> bus_;
    Soup::PPU& ppu_;
    std::array<uint64_t, 256> homes_{};
    std::array<uint8_t, 64> bankOfHome_{};
    int banksUsed_ = 0;
    uint8_t firstBank_ = 0;
    std::array<uint8_t, kSlots> slotBank_{};
    std::array<uint8_t, 256> idBank_{};
    std::array<uint32_t, kSlots> cookies_{};
    std::array<bool, kSlots> live_{};
    std::array<int, kSlots> lastX_{};
    std::array<uint8_t, 128> tags_{};
    std::array<uint8_t, 0x200> oamBefore_{};
    int bandTop_ = 0, screenTop_ = 0, drawOffset_ = 0, cameraX_ = 0;
    bool bandSet_ = false;
    uint8_t tileEmpty_ = 0, tileTop_ = 0, tileSolid_ = 0, tileWater_ = 0;
};

} // namespace Games::SMB3

namespace Games::Guest {

std::unique_ptr<Engine> MakeSmb3Engine(Soup::Bus& hostBus, Soup::PPU& ppu) {
    return std::make_unique<SMB3::GuestEngine>(hostBus, ppu);
}

} // namespace Games::Guest
