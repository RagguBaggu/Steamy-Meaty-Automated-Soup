// SMB2U's enemies as guests in another game's level (Games/Guest/Guest.h).
// Not in the cartridge.
//
// A second SMB2U on a machine of its own (Guest.cpp sets its RAM up), whose
// sprite engine alone runs each frame (CODE_129C6B's slots) against the
// host's scene, written in as a horizontal level:
//  - a window of the level: X less a whole number of pages (the buffer has
//    eleven 256-pixel screens), Y less a whole number of rows (a horizontal
//    level is one 240-line screen tall; the sprite code takes any camera Y);
//  - the level buffer ($7E2000, $F0 bytes a screen) for the pages around the
//    camera, from the host's terrain: nothing $40, a floor only $22 (solid
//    to the sprites' foot probes, class 1, not their sides, class 2), solid
//    $2C;
//  - the player: position, box (entry 0, or 1 ducking), speeds' signs, the
//    in-air, ducking and facing bits, HP, the hurt and star timers, state 0
//    (7 when he is not there), no controller -- so nothing is ever picked up
//    (and the collision types that grab from below are off, Guest.cpp).
// What comes back: a hit (SpriteEngine::DamagePlayer and KillPlayer report,
// Game::GuestReportsHurt); standing on an enemy (CODE_12E169's $20 in the
// slot's $5B), the host's ride: its top, and how far it moved. The host's
// attacks knock an enemy dead (status 02) for 100 points -- SMB2U kills by
// thrown things, and gives no score of its own.
//
// Graphics: each enemy draws from a bank of one of its home worlds (the
// world's two enemy sets with the global sets and sprite rows,
// Game::GuestBankImage), one bank per world (Guest::kSmb2uBankFirst on);
// an OAM entry takes the bank of the slot that drew it (the slot brackets'
// diff, Game::GuestOamOwners), else of the enemy it is drawn beside.
// Sprites SMB2 spawns itself are adopted as guests (AdoptSpawned).

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/Guest/Guest.h"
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
constexpr int kPages = 11;           // DATA_119BB6: a horizontal level's screens
constexpr int kRows = 15;            // 240 lines
constexpr uint8_t kSpawnSlots = 5;   // FreeSlot: 4 down to 0
constexpr uint8_t kSlots = 9;        // MaxNormalSpriteSlot + 1
constexpr uint8_t kObsel = 0x03;     // Game.cpp's OBSEL
constexpr uint32_t kHitboxX = 0x1100, kHitboxY = 0x1114, kHitboxWidth = 0x1128, kHitboxHeight = 0x113C;
constexpr uint32_t kSlotHitboxEntry = 0x0489;
constexpr uint32_t kCollisionBits = 0x005B; // NorSpr's $5A, +1
// CODE_12DDAD's probe points: DATA_11CAFD by a sprite's $0492 collision set
// indexes DATA_11CB56's Y offsets, the second of the pair the one below.
constexpr uint32_t kProbeSets = 0x11CAFD, kProbeY = 0x11CB56;

} // namespace

class GuestEngine final : public Guest::Engine {
public:
    GuestEngine(Soup::Bus& hostBus, Soup::PPU& hostPpu) : machine_(std::make_unique<Machine>()), ppu_(hostPpu) {
        machine_->bus.CopyRomFrom(hostBus);
        game_ = std::make_unique<Game>(machine_->bus, machine_->ppu, machine_->apu, machine_->input, machine_->irq);
        game_->GuestInitialize();
        for (uint32_t i = 0; i < kPages * 0xF0; ++i) W8(0x7E2000 + i, kTileEmpty);
    }

    bool Spawn(uint8_t id, int x, int y, uint32_t cookie, const Guest::HostView& view) override {
        const uint8_t homes = Game::HomeWorlds(id);
        if (homes == 0) return false;
        int world = 0;
        while ((homes & (1u << world)) == 0) ++world;
        if (!windowSet_) SetWindow(view);
        const int gx = x - windowLeft_, gy = y - windowTop_;
        if (gx < 0 || (gx >> 8) >= kPages || gy < 0 || gy >= kRows * 16) return false;
        for (uint8_t slot = 0; slot < kSpawnSlots; ++slot) {
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0) continue;
            game_->GuestSpawnSlot(slot, id, static_cast<uint16_t>(gx), static_cast<uint16_t>(gy));
            if (R8(Ram::NorSpr_CurrentStatus + slot) == 0) return false;
            // (x, y) is the cell a 16-pixel enemy stands in; a taller one
            // (Ostro) starts as far above it as its feet are further down,
            // or it would land with its lower half in the floor. Pokey has
            // no gravity and its feet are its head's: it starts where SMB2's
            // lists put it, its head over the three segments Pokey_InitRt
            // gives it (it stood buried to the neck).
            const int taller = id == Def::SpriteID_NorSpr1A_Pokey ? 0x30 : FeetOffset(slot) - 0x10;
            if (taller > 0) {
                const int top = gy - taller;
                W8(Ram::NorSpr_YPosLo + slot, static_cast<uint8_t>(top));
                W8(Ram::NorSpr_YPosHi + slot, static_cast<uint8_t>(top >> 8));
            }
            slotBank_[slot] = BankForWorld(world);
            cookies_[slot] = cookie;
            live_[slot] = true;
            lastX_[slot] = x;
            return true;
        }
        return false;
    }

    void Step(const Guest::HostView& view, Guest::Events& events) override {
        // The window, moved by whole pages and rows.
        const int oldLeft = windowLeft_, oldTop = windowTop_;
        SetWindow(view);
        if (windowLeft_ != oldLeft || windowTop_ != oldTop) Shift(oldLeft - windowLeft_, oldTop - windowTop_);
        const int cameraX = view.cameraX - windowLeft_, cameraY = view.cameraY - windowTop_;
        W8(Ram::Global_CameraXPosLo, static_cast<uint8_t>(cameraX));
        W8(Ram::Global_CameraXPosHi, static_cast<uint8_t>(cameraX >> 8));
        W8(Ram::Global_CameraYPosLo, static_cast<uint8_t>(cameraY));
        W8(Ram::Global_CameraYPosHi, static_cast<uint8_t>(cameraY >> 8));

        // The player: box entry 0 is +2 wide $0B, +$0B tall $16, ending a
        // pixel below his feet at Y + $20. On the host's feet when it gives
        // them -- SMB3's box ends 2 pixels above his, and 3 pixels too high
        // turned a touch from the side into a landing (CODE_12E37E's $0427):
        // no hurt, and a ride the host never took up -- else box on box.
        const Guest::PlayerView& p = view.player;
        const int px = std::clamp(p.x + p.width / 2 - 7 - windowLeft_, 0, 0xFFFF);
        const int feetY = p.feet ? *p.feet - 0x20 : p.y + p.height - 0x21;
        const int py = std::clamp(feetY - windowTop_, -0x100, 0x2FF);
        W8(Ram::Player_XPosLo, static_cast<uint8_t>(px));
        W8(Ram::Player_XPosHi, static_cast<uint8_t>(px >> 8));
        W8(Ram::Player_YPosLo, static_cast<uint8_t>(py));
        W8(Ram::Player_YPosHi, static_cast<uint8_t>(py >> 8));
        W8(Ram::Player_OnScreenPosXLo, static_cast<uint8_t>(px - cameraX));
        W8(Ram::Player_OnScreenPosYLo, static_cast<uint8_t>(py - cameraY));
        W8(Ram::Player_OnScreenPosYHi, static_cast<uint8_t>((py - cameraY) >> 8));
        W8(Ram::Player_XSpeed, 0x00);
        W8(Ram::Player_YSpeed, p.onGround ? 0x00 : (p.ySpeed > 0 ? 0x10 : (p.ySpeed < 0 ? 0xF0 : 0x00)));
        W8(0x04CC, 0x00); // Player_XSpeedOffset
        W8(0x04D6, 0x00); // Player_YSpeedOffset
        W8(Ram::Player_InAirFlag, p.onGround ? 0x00 : 0x01);
        W8(Ram::Player_DuckingFlag, (p.big && p.ducking) ? 0x01 : 0x00);
        W8(Ram::Player_FacingDirection, p.facingRight ? 0x01 : 0x00);
        W8(Ram::Player_CurrentHP, p.big ? 0x2F : 0x1F);
        W8(Ram::Player_HurtTimer, p.invulnerable ? 0x7F : 0x00);
        W8(Ram::Player_StarPowerTimer, p.star ? 0x20 : 0x00);
        W8(Ram::Player_CurrentState, p.present ? 0x00 : Def::PlayerState07_Dead);
        W8(Ram::Player_CarryingSomethingFlag, 0x00);
        W8(Ram::Player_HideAndFreezePlayerFlag, 0x00);
        W8(Ram::Player_PlayerLocked, 0x00);
        W8(Ram::Global_ControllerPress1, 0x00);
        W8(Ram::Global_ControllerHold1, 0x00);

        FillTerrain(view, cameraX);

        // The frame: OAM hidden (HideOam_CODE_14F9F0), the OAM rotation
        // (CODE_14DEB1), the frame counter the VBlank steps.
        for (uint32_t e = 0; e < 128; ++e) {
            W8(0x0800 + e * 4 + 1, 0xF0);
            W8(0x0A20 + e, 0x00);
        }
        W8(0x0400, R8(0x0400) == 0 ? 0x08 : static_cast<uint8_t>(R8(0x0400) - 1));
        W8(0x10, static_cast<uint8_t>(R8(0x10) + 1));
        std::array<int, kSlots> xBefore{};
        std::array<uint8_t, kSlots> idBefore{};
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            xBefore[slot] = SlotX(slot);
            idBefore[slot] = R8(Ram::NorSpr_SpriteID + slot);
        }

        HoldEnemy(view, events, px, py);
        if (!view.frozen) {
            game_->GuestRunSprites();
            AdoptSpawned(idBefore);
            if (view.slopeAt) FollowSlopes(view);
            TurnPokeysAtWalls(view);
            KeepPokeysOnFloor(view);
        }
        // (After a rider lifted off an Ostro, liftGrace_: no hurt while the
        // new Ostro runs out from beside him, HoldEnemy.)
        const bool hurt = game_->TakeGuestHurt();
        if (liftGrace_ > 0) {
            --liftGrace_;
        } else {
            events.hurt = events.hurt || hurt;
        }
        events.carrying = events.carrying || held_ >= 0;

        // Stood on: CODE_12E169's mark in the slot's collision bits starts a
        // ride. SMB2U keeps its rider a pixel into the sprite so the landing
        // repeats every frame; the host puts its player exactly on top, so
        // the ride holds while he is not rising, still over the enemy, and
        // his feet are at its top.
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if ((R8(kCollisionBits + slot) & 0x20) == 0) continue;
            W8(kCollisionBits + slot, static_cast<uint8_t>(R8(kCollisionBits + slot) & ~0x20));
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0 && ridingSlot_ < 0) ridingSlot_ = slot;
        }
        if (ridingSlot_ >= 0) {
            const uint8_t slot = static_cast<uint8_t>(ridingSlot_);
            const uint8_t entry = R8(kSlotHitboxEntry + slot);
            const int left = SlotX(slot) + static_cast<int8_t>(R8(kHitboxX + entry)) + windowLeft_;
            const int top = SlotY(slot) + static_cast<int8_t>(R8(kHitboxY + entry)) + windowTop_;
            const int feet = p.y + p.height;
            const bool over = p.x + p.width > left && p.x < left + R8(kHitboxWidth + entry);
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || p.ySpeed < 0 || !p.present || !over ||
                feet < top - 6 || feet > top + 8) {
                ridingSlot_ = -1;
            } else {
                events.ride = true;
                events.rideTop = top;
                events.rideDX = SlotX(slot) - xBefore[slot];
            }
        }

        // The host's attacks: an enemy in the box is hit as a thrown thing
        // hits it (Game::GuestHitSlot, CODE_12E04C) -- a boss loses a hit
        // point; anything else is knocked out, and SMB2's next frame gives
        // it its kill sound and its death -- for 100 points. (A quake is
        // SMB2's own POW, which never hosts SMB2's guests.) (Until
        // 2026-10-20 it was set dead here: silent, and a boss died at once.)
        for (const Guest::Attack& attack : view.attacks) {
            if (attack.kind == Guest::Attack::Kind::Quake) continue;
            for (uint8_t slot = 0; slot < kSlots; ++slot) {
                if (!game_->GuestCanHitSlot(slot)) continue;
                const uint8_t entry = R8(kSlotHitboxEntry + slot);
                const int left = SlotX(slot) + static_cast<int8_t>(R8(kHitboxX + entry)) + windowLeft_;
                const int top = SlotY(slot) + static_cast<int8_t>(R8(kHitboxY + entry)) + windowTop_;
                if (attack.x > left + R8(kHitboxWidth + entry) || attack.x + attack.width < left ||
                    attack.y > top + R8(kHitboxHeight + entry) || attack.y + attack.height < top) {
                    continue;
                }
                game_->GuestHitSlot(slot);
                if ((R8(0x005B + slot) & 0x10) != 0) events.points += 100; // knocked out
                events.attacksUsed.push_back(attack.id);
                if (attack.kind == Guest::Attack::Kind::Fireball) break;
            }
        }
        // Sounds ($1DE0-$1DE3: ports $2140-$2143), passed on; not the music.
        if (R8(0x1DE0) != 0) events.sound[0] = R8(0x1DE0);
        if (R8(0x1DE1) != 0) events.sound[1] = R8(0x1DE1);
        if (R8(0x1DE3) != 0) events.sound[2] = R8(0x1DE3);
        for (uint32_t a = 0x1DE0; a <= 0x1DE3; ++a) W8(a, 0x00);

        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (!live_[slot]) continue;
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0) {
                lastX_[slot] = SlotX(slot) + windowLeft_;
                continue;
            }
            live_[slot] = false;
            const bool offscreen = lastX_[slot] < view.cameraX - 0x30 || lastX_[slot] > view.cameraX + 0x100 + 0x30;
            events.despawned.push_back({cookies_[slot], offscreen});
        }
    }

    void Draw(std::vector<Soup::PPU::GuestObj>& out) override {
        const int cameraX = (R8(Ram::Global_CameraXPosHi) << 8) | R8(Ram::Global_CameraXPosLo);
        const int cameraY = (R8(Ram::Global_CameraYPosHi) << 8) | R8(Ram::Global_CameraYPosLo);
        for (uint32_t e = 0; e < 128; ++e) {
            const uint32_t entry = 0x0800 + e * 4;
            const uint8_t y = R8(entry + 1);
            if (y == 0xF0) continue;
            const uint8_t size = R8(0x0A20 + e);
            int x = R8(entry) | ((size & 0x01) != 0 ? 0x100 : 0);
            if (x >= 256) x -= 512;
            // The slot that drew it gives it its bank (Game::GuestOamOwners);
            // anything else, the enemy it is drawn beside. (By nearness
            // alone, a tall Pokey's lower segments, or a falling one's, were
            // past the reach and drew from the first bank: another world's
            // graphics, Pidgit's -- a tester's report, 2026-10-22.)
            const uint8_t owner = game_->GuestOamOwners()[e];
            int best = 0x60;
            uint8_t bank = owner < kSlots && R8(Ram::NorSpr_CurrentStatus + owner) != 0 ? slotBank_[owner] : 0;
            uint8_t nearest = 0;
            for (uint8_t slot = 0; slot < kSlots && bank == 0; ++slot) {
                if (R8(Ram::NorSpr_CurrentStatus + slot) == 0 || slotBank_[slot] == 0) continue;
                const int d = std::abs(x - (SlotX(slot) - cameraX)) + std::abs(y - (SlotY(slot) - cameraY));
                if (d < best) {
                    best = d;
                    nearest = slotBank_[slot];
                }
            }
            if (bank == 0) bank = nearest;
            if (bank == 0) bank = firstBank_;
            if (bank == 0) continue;
            Soup::PPU::GuestObj o;
            o.x = static_cast<int16_t>(x);
            // SMB2U writes its OAM a line above SMB1's and SMB3's for the
            // same world Y (its own background scroll matches): on SMB1's and
            // SMB3's ground a Shy Guy stood a pixel high.
            o.y = static_cast<uint8_t>(y + 1);
            o.tile = static_cast<uint16_t>(R8(entry + 2) | ((R8(entry + 3) & 0x01) << 8));
            o.attr = R8(entry + 3);
            o.large = (size & 0x02) != 0;
            o.bank = bank;
            o.obsel = kObsel;
            out.push_back(o);
        }
    }

    void Clear() override {
        for (uint8_t slot = 0; slot < kSlots; ++slot) W8(Ram::NorSpr_CurrentStatus + slot, 0x00);
        live_.fill(false);
        windowSet_ = false;
        ridingSlot_ = -1;
        held_ = -1;
        liftGrace_ = 0;
    }

    bool Holding() const override { return held_ >= 0; }

    void Hazards(std::vector<Guest::Attack>& out) override {
        // What SMB2 throws knocks over what it meets (CODE_12E04C's hit):
        // an enemy on its way (its tossed timer running), and one in the
        // host player's hands (SMB3's held shell's rule), and a bomb's blast
        // (status 04, which CODE_12E020 counts as thrown) -- for the other
        // games' guests and the host's own enemies. Their boxes, world.
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            const uint8_t status = R8(Ram::NorSpr_CurrentStatus + slot);
            if (status != 0x01 && status != Def::NorSprStatus04_Explosion) continue;
            if (status == 0x01 && R8(Ram::NorSpr_HasBeenTossedTimer + slot) == 0 && static_cast<int>(slot) != held_) continue;
            const uint8_t entry = R8(kSlotHitboxEntry + slot);
            Guest::Attack a;
            a.kind = Guest::Attack::Kind::Shell;
            a.x = SlotX(slot) + static_cast<int8_t>(R8(kHitboxX + entry)) + windowLeft_;
            a.y = SlotY(slot) + static_cast<int8_t>(R8(kHitboxY + entry)) + windowTop_;
            a.width = R8(kHitboxWidth + entry);
            a.height = R8(kHitboxHeight + entry);
            out.push_back(a);
        }
    }

    bool Empty() const override {
        return std::none_of(live_.begin(), live_.end(), [](bool b) { return b; });
    }

private:
    uint8_t R8(uint32_t a) const { return machine_->bus.Read8(a & 0xFFFFFF); }
    void W8(uint32_t a, uint8_t v) { machine_->bus.Write8(a & 0xFFFFFF, v); }
    int SlotX(uint8_t slot) const { return R8(Ram::NorSpr_XPosLo + slot) | (R8(Ram::NorSpr_XPosHi + slot) << 8); }
    int SlotY(uint8_t slot) const {
        return static_cast<int16_t>(static_cast<uint16_t>(R8(Ram::NorSpr_YPosLo + slot) | (R8(Ram::NorSpr_YPosHi + slot) << 8)));
    }
    // Sprites SMB2 spawned itself this frame (FindFreeNormalSpriteSlot, into
    // any of the nine slots): the riderless Ostro left when its Shy Guy is
    // lifted, a stomped Ostro's rider, a Pokey's lost segment, Birdo's eggs.
    // They are guests too -- the bank of the guest that made them (the
    // nearest), no list entry -- so they draw from their own world's
    // graphics and play on after it is gone. Until 2026-10-22 they were not
    // tracked: drawn from whatever bank was near, or the first; and once
    // their maker went, the engine was empty and they froze, unseen.
    // A lifted Ostro's rider: SMB2 turns its slot into the Shy Guy and puts
    // a new Ostro in a free one, with its list index (Ostro_Status01); the
    // Ostro is the list's enemy, so it takes the cookie.
    void AdoptSpawned(const std::array<uint8_t, kSlots>& idBefore) {
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (live_[slot] || R8(Ram::NorSpr_CurrentStatus + slot) == 0) continue;
            const int x = SlotX(slot), y = SlotY(slot);
            uint8_t bank = 0;
            int best = 0x7FFFFFFF;
            for (uint8_t other = 0; other < kSlots; ++other) {
                if (!live_[other] || slotBank_[other] == 0) continue;
                const int d = std::abs(x - SlotX(other)) + std::abs(y - SlotY(other));
                if (d < best) {
                    best = d;
                    bank = slotBank_[other];
                }
            }
            slotBank_[slot] = bank != 0 ? bank : firstBank_;
            cookies_[slot] = 0;
            live_[slot] = true;
            lastX_[slot] = x + windowLeft_;
            if (R8(Ram::NorSpr_SpriteID + slot) != Def::SpriteID_NorSpr08_Ostro) continue;
            for (uint8_t rider = 0; rider < kSlots; ++rider) {
                if (rider == slot || !live_[rider] || idBefore[rider] != Def::SpriteID_NorSpr08_Ostro ||
                    R8(Ram::NorSpr_SpriteID + rider) != Def::SpriteID_NorSpr01_RedShyGuy) {
                    continue;
                }
                cookies_[slot] = cookies_[rider];
                cookies_[rider] = 0;
                slotBank_[slot] = slotBank_[rider];
                break;
            }
        }
    }

    // SMB3's grab of an SMB2 enemy (PlayerView::wantsCarry; a tester's report,
    // 2026-10-19), from the side as SMB3 grabs a shell -- one a thrown thing
    // could hit (GuestCanHitSlot) that he touches with his feet below its
    // top, so landing on one is still a ride. Held, it is SMB2's carried
    // sprite (its flag, and the player's), at his carry spot; let go, it is
    // thrown as SMB2's player throws (CODE_128506: DATA_119B84's Y speed,
    // DATA_119B7C's X speed by facing, the tossed timer); hurt or gone, he
    // drops it.
    void HoldEnemy(const Guest::HostView& view, Guest::Events& events, int px, int py) {
        const Guest::PlayerView& p = view.player;
        if (held_ < 0 && p.wantsCarry && p.present && !p.invulnerable) {
            for (uint8_t slot = 0; slot < kSlots && held_ < 0; ++slot) {
                if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || R8(Ram::NorSpr_IsBeingCarriedFlag + slot) != 0 ||
                    R8(Ram::NorSpr_HasBeenTossedTimer + slot) != 0 || !game_->GuestCanHitSlot(slot)) {
                    continue;
                }
                const uint8_t entry = R8(kSlotHitboxEntry + slot);
                const int left = SlotX(slot) + static_cast<int8_t>(R8(kHitboxX + entry)) + windowLeft_;
                const int top = SlotY(slot) + static_cast<int8_t>(R8(kHitboxY + entry)) + windowTop_;
                const int right = left + R8(kHitboxWidth + entry), bottom = top + R8(kHitboxHeight + entry);
                // (SMB2's own player box, entry 0 at the staged player -- what
                // its collision would touch first and hurt him by -- and a
                // pixel more.)
                const int boxL = px + 2 + windowLeft_ - 1, boxT = py + 0x0B + windowTop_ - 1;
                const int boxR = boxL + 0x0B + 2, boxB = boxT + 0x16 + 2;
                if (boxL > right || boxR < left || boxT > bottom || boxB < top) continue;
                if (p.y + p.height < top + 4) continue; // on top of it: a ride, not a grab
                held_ = slot;
                if (R8(Ram::NorSpr_SpriteID + slot) == Def::SpriteID_NorSpr08_Ostro &&
                    R8(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + slot) == 0) {
                    // An Ostro with its rider: what is lifted is the Shy
                    // Guy. Carried, the Ostro's own routine this frame makes
                    // its slot the Shy Guy and runs a new riderless Ostro on
                    // from its place at its speed (Ostro_Status01) -- so not
                    // moved to his hands or stopped first, or the new one
                    // stood where he was, still (a tester's report,
                    // 2026-10-22). Held from the next frame. In SMB2 the
                    // rider is lifted from on top, the Ostro running out from
                    // under him; from the side it is against him, so it hurts
                    // nobody while it runs clear: $20 frames.
                    liftGrace_ = 0x20;
                    W8(Ram::NorSpr_IsBeingCarriedFlag + slot, 0x01);
                    W8(Ram::Player_CarryingSomethingFlag, 0x01);
                    W8(Ram::Player_CarriedSpriteIndex, slot);
                    return;
                }
            }
        }
        if (held_ < 0) return;
        const auto slot = static_cast<uint8_t>(held_);
        if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || !p.present || p.invulnerable) {
            W8(Ram::NorSpr_IsBeingCarriedFlag + slot, 0x00);
            held_ = -1;
            return;
        }
        if (!p.wantsCarry) {
            // CODE_1284BE's $01 for an enemy (lighter than a coin: bit 1) from
            // a standing throw (bit 0 clear): Y speed $18, X speed $30 by
            // facing, and the standing throw's nudge ahead (DATA_119B88).
            const uint8_t facing = p.facingRight ? 0x01 : 0x00;
            constexpr uint8_t kThrow = 0x02;
            const int nudged = SlotX(slot) + static_cast<int8_t>(R8(0x119B88 + facing));
            W8(Ram::NorSpr_XPosLo + slot, static_cast<uint8_t>(nudged));
            W8(Ram::NorSpr_XPosHi + slot, static_cast<uint8_t>(nudged >> 8));
            W8(Ram::NorSpr_YSpeed + slot, R8(0x119B84 + kThrow));
            W8(Ram::NorSpr_XSpeed + slot, R8(0x119B7C + ((kThrow << 1) | facing)));
            W8(Ram::NorSpr_HasBeenTossedTimer + slot, 0x01);
            W8(Ram::NorSpr_IsBeingCarriedFlag + slot, 0x00);
            W8(0x5B + slot, 0x00);
            events.letGo = true;
            held_ = -1;
            return;
        }
        // In his hands: its 16x16 (its feet a cell down: taller ones higher).
        const int x = p.carryX - windowLeft_, y = p.carryY + 0x10 - FeetOffset(slot) - windowTop_;
        W8(Ram::NorSpr_XPosLo + slot, static_cast<uint8_t>(x));
        W8(Ram::NorSpr_XPosHi + slot, static_cast<uint8_t>(x >> 8));
        W8(Ram::NorSpr_YPosLo + slot, static_cast<uint8_t>(y));
        W8(Ram::NorSpr_YPosHi + slot, static_cast<uint8_t>(y >> 8));
        W8(Ram::NorSpr_XSpeed + slot, 0x00);
        W8(Ram::NorSpr_YSpeed + slot, 0x00);
        W8(Ram::NorSpr_IsBeingCarriedFlag + slot, 0x01);
        W8(Ram::Player_CarryingSomethingFlag, 0x01);
        W8(Ram::Player_CarriedSpriteIndex, slot);
    }

    // Where the slot's feet are below its Y: its floor probe ($10 for a Shy
    // Guy, $20 for Ostro, two tiles tall).
    // Not in SMB2U: a Pokey walking into a wall at any of its body's rows
    // turns round. Its only probe is its head's, which passes over a pipe
    // its segments walk through (SMB2's own levels give it open ground).
    void TurnPokeysAtWalls(const Guest::HostView& view) {
        if (!view.tileAt) return;
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || R8(Ram::NorSpr_SpriteID + slot) != Def::SpriteID_NorSpr1A_Pokey) continue;
            const int8_t xSpeed = static_cast<int8_t>(R8(Ram::NorSpr_XSpeed + slot));
            if (xSpeed == 0) continue;
            const int x = SlotX(slot) + windowLeft_, top = SlotY(slot) + windowTop_;
            const int ahead = xSpeed > 0 ? x + 0x10 : x - 1;
            const int segments = R8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + slot);
            bool wall = false;
            for (int row = 0; row <= segments && !wall; ++row) wall = view.tileAt(ahead, top + row * 16 + 8) == Guest::Tile::Solid;
            if (!wall) continue;
            W8(Ram::NorSpr_XSpeed + slot, static_cast<uint8_t>(-xSpeed));
            W8(Ram::NorSpr_FacingDirection + slot, xSpeed > 0 ? 0x02 : 0x01);
        }
    }

    // Not in SMB2U: a Pokey has no gravity (SMB2's lists stand it on sand
    // and its sand has no edges), but another game's list puts an enemy in
    // the air to fall, and its levels have ledges and slopes. Its body's
    // bottom (head and segments, $10 each) falls to the host's floor under
    // its middle -- $04 a frame, as SMB2's fall caps -- and climbs a slope
    // it walks up; one that falls out of the bottom of the screen is gone.
    void KeepPokeysOnFloor(const Guest::HostView& view) {
        if (!view.tileAt) return;
        constexpr int kFall = 4;
        auto floorAt = [&](int x, int y) {
            const int slope = view.slopeAt ? Guest::SlopeFloor(view, x, y) : -1;
            if (slope >= 0) return slope;
            const Guest::Tile t = view.tileAt(x, y);
            return (t == Guest::Tile::Solid || t == Guest::Tile::Top) ? (y & ~0x0F) : -1;
        };
        const auto& owners = game_->GuestOamOwners();
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || R8(Ram::NorSpr_SpriteID + slot) != Def::SpriteID_NorSpr1A_Pokey ||
                R8(Ram::NorSpr_HasBeenTossedTimer + slot) != 0) {
                continue;
            }
            const int y = SlotY(slot);
            const int height = (R8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + slot) + 1) * 0x10;
            const int base = y + windowTop_ + height, x = SlotX(slot) + 8 + windowLeft_;
            int newBase = base + kFall;
            // Up a slope it walks into (its floor within a cell above), else
            // down to the first floor within this frame's fall.
            const int up = view.slopeAt ? Guest::SlopeFloor(view, x, base - 1) : -1;
            if (up >= 0 && up < base && up >= base - 0x10) {
                newBase = up;
            } else {
                for (int probe = base; probe <= base + kFall; ++probe) {
                    const int f = floorAt(x, probe);
                    if (f < 0) continue;
                    newBase = std::max(base, std::min(f, base + kFall)); // (in a solid cell: stays put)
                    break;
                }
            }
            if (newBase == base) continue;
            if (newBase - height > view.cameraY + view.screenHeight + 0x20) { // into a pit
                W8(Ram::NorSpr_CurrentStatus + slot, 0x00);
                continue;
            }
            const int delta = newBase - base;
            W8(Ram::NorSpr_YPosLo + slot, static_cast<uint8_t>(y + delta));
            W8(Ram::NorSpr_YPosHi + slot, static_cast<uint8_t>((y + delta) >> 8));
            for (uint32_t e = 0; e < 128; ++e) {
                if (owners[e] != slot) continue;
                const uint32_t entryY = 0x0800 + e * 4 + 1;
                if (R8(entryY) != 0xF0) W8(entryY, static_cast<uint8_t>(R8(entryY) + delta));
            }
        }
    }

    int FeetOffset(uint8_t slot) const {
        const uint8_t probe = static_cast<uint8_t>(R8(kProbeSets + R8(Ram::NorSpr_PropertyBits0492 + slot)) + 1);
        return static_cast<int8_t>(R8(kProbeY + probe));
    }

    void SetWindow(const Guest::HostView& view) {
        // The camera in the window's second page; the rows the host's.
        windowLeft_ = std::max(0, (view.cameraX >> 8) - 1) << 8;
        windowTop_ = view.cameraY & ~0x0F;
        windowSet_ = true;
    }

    void Shift(int dx, int dy) {
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            if (R8(Ram::NorSpr_CurrentStatus + slot) == 0) continue;
            const int x = SlotX(slot) + dx, y = SlotY(slot) + dy;
            if (x < 0 || (x >> 8) >= kPages) {
                W8(Ram::NorSpr_CurrentStatus + slot, 0x00);
                continue;
            }
            W8(Ram::NorSpr_XPosLo + slot, static_cast<uint8_t>(x));
            W8(Ram::NorSpr_XPosHi + slot, static_cast<uint8_t>(x >> 8));
            W8(Ram::NorSpr_YPosLo + slot, static_cast<uint8_t>(y));
            W8(Ram::NorSpr_YPosHi + slot, static_cast<uint8_t>(y >> 8));
        }
    }

    void FollowSlopes(const Guest::HostView& view) {
        // Not in SMB2U: the host's slopes (Guest::SlopeFloor). A walker --
        // the land pool but the Beezos, which fly -- alive, not thrown, whose
        // feet (its floor probe, FeetOffset) are in or just above a slope's
        // cell stands on its floor: moved there, its fall stopped, and the
        // OAM entries it drew this frame moved with it.
        // (Not Pokey, $1A: its probe is its head's; KeepPokeysOnFloor.)
        static constexpr uint8_t kWalkers[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                                               0x09, 0x0D, 0x0E, 0x23, 0x24, 0x25, 0x29};
        const auto& owners = game_->GuestOamOwners();
        for (uint8_t slot = 0; slot < kSlots; ++slot) {
            const uint8_t id = R8(Ram::NorSpr_SpriteID + slot);
            if (R8(Ram::NorSpr_CurrentStatus + slot) != 0x01 || R8(Ram::NorSpr_HasBeenTossedTimer + slot) != 0 ||
                std::find(std::begin(kWalkers), std::end(kWalkers), id) == std::end(kWalkers)) {
                continue;
            }
            const int y = SlotY(slot);
            const int feet = y + FeetOffset(slot) + windowTop_;
            const int x = SlotX(slot) + 8 + windowLeft_;
            int floor = -1;
            for (int probe : {feet, feet - 0x10, feet + 0x08}) {
                floor = Guest::SlopeFloor(view, x, probe);
                if (floor >= 0) break;
            }
            if (floor < 0) continue;
            const int8_t ySpeed = static_cast<int8_t>(R8(Ram::NorSpr_YSpeed + slot));
            const int delta = floor - feet;
            if (delta > 0 && (ySpeed < 0 || delta > 4)) continue; // above it: rising, or falling onto it
            if (delta < -0x10) continue;                          // well under it: in a wall
            W8(Ram::NorSpr_YPosLo + slot, static_cast<uint8_t>(y + delta));
            W8(Ram::NorSpr_YPosHi + slot, static_cast<uint8_t>((y + delta) >> 8));
            W8(Ram::NorSpr_YSpeed + slot, 0x00);
            for (uint32_t e = 0; e < 128; ++e) {
                if (owners[e] != slot) continue;
                const uint32_t entryY = 0x0800 + e * 4 + 1;
                if (R8(entryY) != 0xF0) W8(entryY, static_cast<uint8_t>(R8(entryY) + delta));
            }
        }
    }

    void FillTerrain(const Guest::HostView& view, int cameraX) {
        const int first = std::max(0, (cameraX >> 8) - 1), last = std::min(kPages - 1, (cameraX >> 8) + 2);
        for (int page = first; page <= last; ++page) {
            for (int row = 0; row < kRows; ++row) {
                for (int column = 0; column < 16; ++column) {
                    uint8_t tile = kTileEmpty;
                    const int wx = windowLeft_ + page * 256 + column * 16 + 8, wy = windowTop_ + row * 16 + 8;
                    if (view.tileAt) {
                        switch (view.tileAt(wx, wy)) {
                            case Guest::Tile::Solid: tile = kTileSolid; break;
                            case Guest::Tile::Top: tile = kTileFloor; break;
                            default: break;
                        }
                    }
                    // A slope, the flat cell at its top and the ground under
                    // a slope are open (Guest::SlopeFloor): FollowSlopes puts
                    // a walker on their floor instead.
                    if (tile != kTileEmpty && view.slopeAt &&
                        (Guest::SlopeFloor(view, wx, wy) >= 0 || view.slopeAt(wx, wy - 0x10) >= 0)) {
                        tile = kTileEmpty;
                    }
                    W8(0x7E2000 + static_cast<uint32_t>(page) * 0xF0 + static_cast<uint32_t>(row) * 16 +
                           static_cast<uint32_t>(column),
                       tile);
                }
            }
        }
    }

    uint8_t BankForWorld(int world) {
        const uint8_t bank = static_cast<uint8_t>(Guest::kSmb2uBankFirst + world);
        if ((banksBuilt_ & (1u << world)) == 0) {
            std::vector<uint8_t> vram, colors;
            game_->GuestBankImage(static_cast<uint8_t>(world), vram, colors);
            ppu_.SetGuestBank(bank, vram.data(), colors.data(), true); // the Director's: kept through a detour's restore
            banksBuilt_ = static_cast<uint8_t>(banksBuilt_ | (1u << world));
        }
        if (firstBank_ == 0) firstBank_ = bank;
        return bank;
    }

    std::unique_ptr<Machine> machine_;
    std::unique_ptr<Game> game_;
    Soup::PPU& ppu_;
    uint8_t banksBuilt_ = 0;
    uint8_t firstBank_ = 0;
    std::array<uint8_t, kSlots> slotBank_{};
    std::array<uint32_t, kSlots> cookies_{}; // (every slot: SMB2 spawns into all nine, AdoptSpawned)
    std::array<bool, kSlots> live_{};
    std::array<int, kSlots> lastX_{};
    int windowLeft_ = 0, windowTop_ = 0;
    bool windowSet_ = false;
    int ridingSlot_ = -1;
    int held_ = -1; // the slot in the host player's hands (HoldEnemy)
    int liftGrace_ = 0; // frames left in which the guests hurt nobody (HoldEnemy's Ostro lift)
};

} // namespace Games::SMB2U

namespace Games::Guest {

std::unique_ptr<Engine> MakeSmb2uEngine(Soup::Bus& hostBus, Soup::PPU& ppu) {
    return std::make_unique<SMB2U::GuestEngine>(hostBus, ppu);
}

} // namespace Games::Guest
