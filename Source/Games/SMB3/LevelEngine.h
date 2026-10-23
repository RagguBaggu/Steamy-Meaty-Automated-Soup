#pragma once

#include "Games/SMB3/BoxOffer.h"
#include <utility>
#include <vector>

// The level engine, register level (M4 on): CODE_23BFA7, the player's
// frame -- the first frame's placement, the controls, the four physics
// modes (ground, water, the Kuribo's shoe, climbing), the tile collision,
// the power-ups and their transformations, the tail and the P-meter, the
// death, the pipes and doors -- and CODE_20E237, the player's drawing
// (CODE_22E000 picks the graphics, then the OAM).
//
// M5's sprites join the same class: the player and the sprites call into
// each other throughout (holding a shell, the throw blocks, the bank-$27
// helpers the sprites share), so they are one unit, not two.
//
// Translated at register level, like LevelLoader (see LevelLoader.h for the
// style, RegisterMachine.h for the helpers, including DiscardCallerReturn()
// for the routines that end `PLA / PLA / RTS`). Game calls it through Run()
// once a frame from the level loop; `Smb3Probe --oracle-player` checks it
// against the cartridge's code frame by frame along scripted trajectories.

#include <cstdint>
#include <optional>

#include "Games/Common/LevelSource.h"
#include "Games/Common/MapStyle.h"
#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class LevelEngine : public RegisterMachine {
public:
    explicit LevelEngine(Soup::Bus& bus) : RegisterMachine(bus, "LevelEngine") {}

    // `JSL`/`JSR routine` as main code calls it: 8-bit A/X/Y, D = 0, DB =
    // $21. `address` is any routine in LevelEngineRoutines.inc (SMAS (USA)
    // address; CODE_23BFA7 is the level loop's); returns false for an
    // address it does not know.
    bool Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY);
    // The X Run() left: the spade intro's glitched JSR reads it.
    uint16_t RegX() const { return x; }
    // Game::Options::enhancedSave, for CODE_238BA7: a cleared level panel
    // can be entered again. Game sets it on the engines it runs; every
    // other LevelEngine keeps the cartridge's behaviour.
    bool enhancedSaveReentry = false;
    // Not in the cartridge: the editor's "Play from here" (ForeignStart::
    // startHere, Game::StartHere). While it points at true, CODE_23C0CD --
    // the level's first frame -- keeps the X the start placed the player at,
    // where it would write the header's, and clears it; in a vertical level
    // CODE_23C10B then brings the camera to the screen he starts on as the
    // scroll would (CODE_23D28C). Null for every engine but the ones Game
    // runs for such a start.
    bool* keepStartX = nullptr;
    // Not in the cartridge: a guest player (Guest/Player.h, GuestPlayer.cpp),
    // SMB3's player in another game's level, whose camera is the host's --
    // CODE_23CFCA, the scroll with its screen-edge clamp and vertical follow,
    // does nothing, the right-edge death (CODE_23C324) is the host's, and
    // the quicksand test (CODE_23DD23) runs whatever the tileset. False for
    // every engine the cartridge's own run makes.
    bool guestPlayer = false;
    // And the fireball's flight cull (CODE_27B52E: from $20 above the camera
    // to $C0 below it): a guest player's extended sprites' pass runs with
    // the host's camera in $0216, so all it draws is in the host's screen,
    // and culls his fireballs against that screen $20 lower -- SMB3's $C0
    // being the host's $E0, all the lines it shows (GuestPlayer.cpp). Below
    // 0, as for every engine the cartridge's own run makes: $0216.
    int guestCullCameraY = -1;
    // And what his collision did to the host's level (R6.1): a bumped block
    // (CODE_23D61C, whose reward is the host's) and a touched coin
    // (CODE_23D4C9), each as the probe's $0C-$0F. Null but for a guest player.
    struct GuestPlayerHits {
        std::vector<std::pair<int, int>> bumped, coins; // (X, Y), level pixels
    };
    GuestPlayerHits* guestPlayerHits = nullptr;
    // The randomizer's GuGFX (Game::EngineSlotHook): called before and after
    // each normal (kind 0) and extended (kind 1) sprite slot's routines, so
    // the OAM entries a slot writes can be told apart. Null for every
    // engine but the ones Game runs with the enemy shuffle on.
    // Not in the cartridge: another game's character playing SMB3's level
    // (R6.3, Guest/Player.h; Game::EngineProxyHook, GuestPlayerHost.cpp).
    // SMB3's player is his proxy. In CODE_23C33D, at Step (where the controls
    // and the P-meter run, CODE_23C4FA and CODE_23C3DE), the hook steps him
    // and writes the proxy; true skips those two, the tile collision
    // (CODE_23D364) and the tail's block hit (CODE_23D810), and adds
    // AfterScroll (after CODE_23CFCA and CODE_27A93D: the screen's edge, a
    // platform's carry) and BeforeDraw/AfterDraw around the player's drawing
    // (whose on-screen position the sprites read; its OAM is not shown).
    // Hurt, in CODE_27A4C7 once nothing protects the player: true when his
    // own game's damage took the hit (it did not kill him), false for
    // SMB3's own (his death). BeforeProbe/AfterProbe bracket SMB3's own tile
    // collision run on the proxy for its probes alone ($0603-$060B, which
    // CODE_23DAF9's pipes and special tiles read), with its touches
    // (CODE_23D4C9) off; the hook puts back what it moved. StandOn, in
    // CODE_2799D9 once SMB3 has decided the player came down on the sprite
    // in slot $9B (and it is not a spiky one): true when he stands on it
    // instead of stomping it (SMB2's characters). Null for every engine the
    // cartridge's own run makes.
    enum class ProxyPoint : uint8_t { Step, AfterScroll, BeforeDraw, AfterDraw, Hurt, BeforeProbe, AfterProbe, StandOn, Untouchable };
    using ProxyHook = bool (*)(void* context, ProxyPoint point);
    void SetProxyHook(ProxyHook hook, void* context) {
        proxyHook_ = hook;
        proxyContext_ = context;
    }
    using SlotHook = void (*)(void* context, uint8_t kind, uint8_t slot, bool after);
    void SetSlotHook(SlotHook hook, void* context) {
        slotHook_ = hook;
        slotContext_ = context;
    }

    // Guest enemies (Game::EngineSpawnHook): asked where the spawner is about
    // to put an ordinary list entry into a slot (CODE_299BB7, or CODE_299E3F
    // in a vertical level), with the entry's ID offset in the list; true
    // means a guest took the entry, which is then marked spawned without a
    // slot. Null for every engine but the ones Game runs with guests on.
    // Guest mode (GuestEngine.cpp): CODE_27A4C7's hurt and CODE_27A547's
    // death are the host's, so with this set they only report.
    struct GuestReport {
        bool hurt = false;
        bool killed = false;
    };
    void SetGuestReport(GuestReport* report) { guestReport_ = report; }
    using SpawnHook = bool (*)(void* context, uint16_t idOffset, bool vertical);
    void SetSpawnHook(SpawnHook hook, void* context) {
        spawnHook_ = hook;
        spawnContext_ = context;
    }

    // Not in the cartridge: a Toad house's chests (Game::Options::
    // toadHouseAllChests and the check catalogue). CODE_23DD8F reports the
    // chest it opens (0-2, left to right, by the player's third of the
    // room, as SMB3_GetToadHouseChestItem_Main places the item). With
    // allChests, it opens no chest while the last one's item is still out
    // nor one already open (the player still stands on its tiles), and the
    // item's wait (SMB3_NorSpr035_ToadHouseChestItem_Status02_Main) closes
    // the item box and lets the player go on while a closed chest remains,
    // where the cartridge leaves the house. `chestClosed` answers for chest
    // 0-2, or -1 for any. Null for every engine but the ones Game runs with
    // either on.
    //
    // With apItems (Archipelago: the chest's item is another world's), the
    // chest gives nothing here: no item box, no inventory slot. The item
    // sprite rises straight out of the chest as the Archipelago icon
    // (Randomizer/ApIcon.h, 24x24), drawn at OAM entries 0-8 with
    // kApIconTile/kApIconAttr, which Game draws from a guest bank in the
    // chest's class colour while `iconDrawn` says so. It holds there until
    // the item's wait runs out.
    static constexpr uint8_t kApIconTile = 0x00;  // name table 0: tiles $00-$02, $10-$12, $20-$22
    static constexpr int kApIconEntries = 9;
    static constexpr uint8_t kApIconAttr = 0x2E;  // priority 2, OBJ palette 7
    struct ToadHouse {
        bool allChests = false;
        bool apItems = false;
        bool iconDrawn = false; // the icon's OAM entries were written this pass
        int8_t opened = -1; // the chest just opened, for Game to report; -1: none
        bool (*chestClosed)(void* context, int chest) = nullptr;
        void* context = nullptr;
    };
    void SetToadHouse(ToadHouse* house) { toadHouse_ = house; }

    // Not in the cartridge: Archipelago's power-up items (docs/AP1_PLAN.md
    // §10.7, §10.9, §10.11), from Game::Options. A power-up is $BB's number:
    // 0 small, 1 big, 2 fire, 3 raccoon, 4 frog, 5 tanooki, 6 hammer. An
    // unlock is a cap: a pickup or an inventory item may give a tier up to
    // `cap` and a suit that is held; a hurt that would land above the cap
    // lands on it. Null -- every engine but the ones Game runs in Archipelago
    // mode -- leaves every routine as the cartridge's.
    struct PowerUpRules {
        int8_t cap = -1;        // the progressive tier held (0-3); -1 none
        uint8_t suits = 0x07;   // bit 0 frog, 1 tanooki, 2 hammer
        int16_t starTime = -1;  // $0553 for a Starman, 0 none; -1 the cartridge's $E0
        // $0553 is eight bits and counts down every other frame, so a Starman
        // at 1.5x its time starts at $E0 and skips every third count.
        bool starSlow = false;

        bool Allows(int power) const {
            if (power >= 1 && power <= 3) return cap < 0 || power <= cap;
            if (power >= 4 && power <= 6) return (suits >> (power - 4) & 1) != 0;
            return true;
        }
        // What a change from `current` to `next` becomes: `next`, the cap for
        // a hurt past it, or -1 to keep `current` (a pickup it may not give).
        int Adjust(int next, int current) const {
            if (Allows(next)) return next;
            auto rank = [](int p) { return p >= 4 && p <= 6 ? 4 : p; };
            if (rank(next) < rank(current) && next >= 1 && next <= 3) return cap;
            return -1;
        }
        uint8_t StarTime() const { return starTime >= 0 ? static_cast<uint8_t>(starTime) : 0xE0; }
    };
    void SetPowerUpRules(const PowerUpRules* rules) { powerUpRules_ = rules; }
    // Not in the cartridge: world 3's drawbridges held (Game::Options::
    // drawbridges): 1 none passable, 2 every one, whatever $07BC says. 0,
    // the default, is CODE_238ED1's own test.
    void SetDrawbridges(uint8_t mode) { drawbridges_ = mode; }
    // Not in the cartridge: while `*again` holds, the coin ship may come
    // again -- CODE_29B279's once-per-file $7E3971 is not asked
    // (Game::Options::coinShipAgain, read live). Null: the cartridge's.
    void SetCoinShipAgain(const bool* again) { coinShipAgain_ = again; }
    // Not in the cartridge: the active pack map's style (Games/Common/
    // MapStyle.h, docs/EDITOR_PLAN.md §3). Set, it answers the map engine's
    // `world == N` tests: StyleZ, after the CMP, sets Z to whether the map
    // has the behaviour that world number stands for. Unset, the default,
    // the CMP's own Z stands.
    std::optional<uint32_t> packMapFeatures;
    void StyleZ(uint32_t feature) {
        if (packMapFeatures) zf = (*packMapFeatures & feature) != 0;
    }
    // And its start (screen, X low byte): the game over's walk back
    // (CODE_23860B, CODE_29AAFE, CODE_29ABE7, CODE_29AC4C, CODE_29AC61) goes
    // there instead of the cartridge's screen 0, X $20. Unset: the
    // cartridge's.
    struct PackStart {
        uint8_t screen = 0, xLo = 0x20;
    };
    std::optional<PackStart> packMapStart;
    // And whether it is wider than 4 screens: its cleared bitmap is then at
    // Smb3MapOverlay::kWideClears, a player's own half $100 on (wideHalf_),
    // where the cartridge's is $1D00, player 2's $40 on (added to the offset).
    bool wideClears = false;
    uint8_t wideHalf_ = 0;
    // And a pack map's pipe being travelled: the pipe level's controller
    // (SMB3_NorSpr025_..._Status02_Main) leaves the player there instead of
    // at its table's end -- any screen, where the table's camera has 3 bits.
    std::optional<Smb3MapOverlay::PipeExit> packPipeExit;
    uint32_t ClearsAt(uint16_t offset) const {
        return wideClears ? Smb3MapOverlay::kWideClears + wideHalf_ * 0x100u + offset : 0x001D00u + offset;
    }
    uint32_t ClearsOtherAt(uint16_t offset) const { // the cartridge's `+ $40`: both players' at once
        return wideClears ? Smb3MapOverlay::kWideClears + 0x100u + offset : 0x001D40u + offset;
    }
    uint8_t StartScreen() const { return packMapStart ? packMapStart->screen : 0x00; }
    uint8_t StartXLo() const { return packMapStart ? packMapStart->xLo : 0x20; }
    // With the rules: where the box marks Archipelago's offer (BoxOffer.h).
    void SetBoxOffer(BoxOffer* offer) { boxOffer_ = offer; }
    // Not in the cartridge: the counted item box's other games' items
    // (docs/ITEM_BOX_PLAN.md). Box item ids from `first` up are placeholders
    // the cartridge has none of: drawn as an empty slot (Game draws the
    // icon over it), the cursor's copy hidden, and a use asked of `use` --
    // true: used, the slot taken out and the box closed, as a Starman's;
    // false: the "wrong" buzz, the item kept. Null or `first` 0: none.
    struct BoxGuests {
        uint8_t first = 0;
        std::function<bool(uint8_t)> use;
        // A Toad house chest (0-2, the third of the room) that holds another
        // game's item instead of its own: that item's placeholder id, or 0
        // (Record::chestMap). Null: every chest its own.
        std::function<uint8_t(uint8_t)> chestItem;
    };
    void SetBoxGuests(const BoxGuests* guests) { boxGuests_ = guests; }
    bool BoxGuestId(uint8_t id) const { return boxGuests_ != nullptr && boxGuests_->first != 0 && id >= boxGuests_->first; }
    // Not in the cartridge: the check catalogue's pickups. A touched coin
    // (CODE_23D4FC), the coin a bump collects (CODE_23D7ED) and a bumped
    // block that gives something (CODE_23D61C) are added here as kind << 28
    // | tile Y << 12 | tile X (world pixels / 16), for Game to name. Null
    // unless Game::Options::reportChecks.
    void SetPickupHits(std::vector<uint32_t>* hits) { pickupHits_ = hits; }
    static constexpr uint32_t kPickupCoin = 5, kPickupBlock = 6; // Randomizer::CheckKind's values
    // A giant ?-block (a sprite, CODE_29992B), at the sprite's cell: a Block
    // with the variant bit (Game::ReportPickupHits).
    static constexpr uint32_t kPickupGiantBlock = 14;

private:
    bool placedStart_ = false; // keepStartX was taken this frame: CODE_23C10B's camera (not in the cartridge)
    std::vector<uint32_t>* pickupHits_ = nullptr;
    // The tile at world ($0E:$0F, $0C:$0D) with `dy` added to Y.
    void PickupHit(uint32_t kind, int dy) {
        if (pickupHits_ == nullptr) return;
        const int x = (R8(0x7E000E) << 8) | R8(0x7E000F);
        const int y = ((R8(0x7E000C) << 8) | R8(0x7E000D)) + dy;
        pickupHits_->push_back((kind << 28) | ((static_cast<uint32_t>(y >> 4) & 0xFFF) << 12) |
                               (static_cast<uint32_t>(x >> 4) & 0xFFF));
    }
    // Sprite slot `slot`'s cell (its top-left, the list's row: Status01 lifts
    // a giant block a pixel, so the Y is rounded).
    void PickupHitSprite(uint32_t kind, uint32_t slot) {
        if (pickupHits_ == nullptr) return;
        // (Level_NorSpr_XPosHi $44, XPosLo $5F, YPosHi $56, YPosLo $71: Defs.h is not included here.)
        const int x = (R8(0x7E0044u + slot) << 8) | R8(0x7E005Fu + slot);
        const int y = ((R8(0x7E0056u + slot) << 8) | R8(0x7E0071u + slot)) + 8;
        pickupHits_->push_back((kind << 28) | ((static_cast<uint32_t>(y >> 4) & 0xFFF) << 12) |
                               (static_cast<uint32_t>(x >> 4) & 0xFFF));
    }
    ToadHouse* toadHouse_ = nullptr;
    const PowerUpRules* powerUpRules_ = nullptr; // SetPowerUpRules
    uint8_t drawbridges_ = 0;                    // SetDrawbridges
    const bool* coinShipAgain_ = nullptr;        // SetCoinShipAgain
    void CoinShipAtBeatenBro();                  // CODE_29B279's with no Bro left (LevelEngineMap29a.cpp)
    BoxOffer* boxOffer_ = nullptr;               // SetBoxOffer
    const BoxGuests* boxGuests_ = nullptr;       // SetBoxGuests
    // The chest item's main routine with ToadHouse::apItems (LevelEngineSprites28a.cpp).
    void ApChestItem();
    // SMB3_GetToadHouseChestItem_Main's pick: the player's third of the room.
    int ToadHouseChestUnderPlayer() const {
        const uint8_t playerX = R8(0x7E0000 | 0x005E); // Level_Player_XPosLo
        return playerX < 0x60 ? 0 : playerX < 0x90 ? 1 : 2;
    }
    GuestReport* guestReport_ = nullptr;
    SpawnHook spawnHook_ = nullptr;
    void* spawnContext_ = nullptr;
    // (Y is at the entry's X byte in CODE_299BB7 and at its Y byte in
    // CODE_299E3F: the ID is one or two back.)
    bool SpawnHookCall(bool vertical) {
        return spawnHook_ != nullptr && spawnHook_(spawnContext_, static_cast<uint16_t>(y - (vertical ? 2 : 1)), vertical);
    }
    ProxyHook proxyHook_ = nullptr;
    void* proxyContext_ = nullptr;
    bool ProxyCall(ProxyPoint point) { return proxyHook_ != nullptr && proxyHook_(proxyContext_, point); }
    bool proxyStepped_ = false;
    bool proxyProbeOnly_ = false; // CODE_23D3BB without CODE_23D4C9 (the proxy's probes)
    SlotHook slotHook_ = nullptr;
    void* slotContext_ = nullptr;
    void SlotHookCall(uint8_t kind, bool after) {
        if (slotHook_ != nullptr) slotHook_(slotContext_, kind, static_cast<uint8_t>(x), after);
    }

#include "Games/SMB3/LevelEngineRoutines.inc"
};

} // namespace Games::SMB3
