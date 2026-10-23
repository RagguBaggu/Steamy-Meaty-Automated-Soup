#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Games/SMB3/BoxOffer.h"
#include "Games/Guest/Guest.h"
#include "Games/Guest/Player.h"
#include "Games/Common/Foreign.h"
#include "Games/Common/LevelSource.h"
#include "Games/Common/PauseItems.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Randomizer/CheckTints.h"

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
class Fiber;
} // namespace Soup

namespace Games::SMB3 {

// Super Mario Bros. 3 as it runs inside Super Mario All-Stars,
// hand-translated from SMB3/Routine_Macros_SMB3.asm in the disassembly
// checkout. Launched by the SMAS shell's GameMode08 ($7FFF00 == 8) and
// returned from via SMAS_ResetToSMASTitleScreen -- see
// Games::SMAS::Cartridge. The plan is docs/SMB3_PORT_PLAN.md; read its
// sections 1, 2 and 4 before changing anything here.
//
// The module follows SMB2U's model, deliberately (plan section 2.1):
//
// 1. **It runs on a Soup::Fiber.** SMB3's code is straight-line: title,
//    then map, then level, with "wait for VBlank" spin loops in the middle.
//    There are exactly three of those loops (plan 1.1): CODE_20801F's
//    (the game's ordinary wait), the title screen's own (CODE_20B583, M1)
//    and SMB3_WaitForVBlankDuringCutscene. They are the only places the
//    fiber yields. RunFrame() resumes it until it next waits, then runs
//    SMB3_VBlankRoutine on the host stack if NMI is enabled. The VBlank
//    releases a wait only when the waiter armed `$1C`, and the minigames'
//    VBlank path ($40) never releases one at all -- the main code sits in
//    CODE_20801F's loop for the whole sliding-picture game -- so a wait is a
//    loop around the yield, never a single yield. Consequences:
//      - Never keep an object with a non-trivial destructor alive across a
//        call that can wait: a return to the shell destroys the fiber
//        without unwinding (Soup::Fiber's class comment).
//      - Exiting to the shell is ExitToShell(), which never returns.
//      - Do not add a yield anywhere else.
//
// 2. **All game RAM lives in Soup::Bus WRAM at its real address.** No C++
//    member shadows a RAM byte and there is no RamMap (plan section 4, user
//    decision 2026-09-24). Addresses come from Generated/Defs.h, generated
//    from the disassembly's own maps by Tools/Smb3Index/gen_defs.py.
//    Members hold only host-side state: the fiber, NMI enable, counters.
//
// 3. **Addresses come from Tools/Smb3Index/labels.json, not from label
//    names.** The listing's CODE_xxxxxx names are SMAS+World (USA)
//    addresses, and parts of banks $20 and $27 sit elsewhere in SMAS (USA)
//    (plan 1.2). Every routine comment gives the name and the cartridge
//    address; where they differ, both. Constants are evaluated left to
//    right, as asar does.
//
// 4. **The IRQ handler spans scanlines.** The status bar split waits for
//    HBlank three times (force blank, switch the BG mode, restore the
//    brightness). Cartridge switches Soup::IRQ to fiber-backed handlers
//    while SMB3 runs, and each `BIT $4212 / BVC -` is
//    Soup::IRQ::WaitForHBlank() (plan section 3).
//
// Build arms: SMAS (USA) takes the `else` of every
// `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E) != $00`, the `if` of every
// `(!ROM_SMAS_U|!ROM_SMAS_J1) != $00` (the opposite sense), and neither arm
// of the standalone-only `(!ROM_SMB3_U|!ROM_SMB3_E|!ROM_SMB3_J) != $00`
// (plan 2.7; the twelve arms where SMAS (USA) and the names' revision
// differ are in Tools/Smb3Index/README.md). The SRAM copy-detection check
// is deliberately not translated (memory note `smas_anti_piracy_sram_check`).
//
// Direct page and data bank: main code runs with D = $0000 and DB = $21
// (SMB3_MainDataBank), so `.b $xx` is $00xx and `.w DATA_21xxxx` reads bank
// $21. The shell's NMI/IRQ wrappers enter with D = $0000 and DB = $00.
// Routines that move D to $2100 or $4300 make their `.b` operands
// registers; the comments say so where it happens.
//
// Status (M2): the SMAS reset path and init, the three waits, the joypad
// poll, GetRand, the OAM reset, the whole VBlank and IRQ routines, the
// stripe uploader, the DMA helpers, the decompressor and the H/V counter
// stand-in (P0); the title screen (M1, TitleScreen.cpp/TitleSprites.cpp);
// and the map load and its frame loop (M2, Overworld.cpp, StatusBar.cpp,
// LevelGraphics.cpp). The map engine (M6), leaving the map for a level
// (M3) and the minigames' NMI-side code (M6) are stubs that log once (the
// ending, M8, is in: Ending.cpp; Battle Mode, M9, is BattleMode.cpp and
// LevelEntry.cpp's duel); the blocking
// ones wait for VBlank forever, so the fiber, the VBlank and the IRQ keep
// running.
class Game {
public:
    // Not in the cartridge (the editor's reskins, docs/EDITOR_PLAN.md E6):
    // the ROM address each byte of the palette mirror was last copied from
    // by the level's palette load, 0 for one that was not.
    const std::array<uint32_t, 0x200>& DebugPaletteSources() const { return paletteSource_; }
    // Where the fiber starts. PowerOn is the cartridge's own path.
    // AfterTitleScreen runs the same init and then skips
    // SMB3_ProcessTitleScreen, continuing at CODE_2080B9 with the menu
    // index left at its init value (0: a one-player game) -- the debug
    // launcher's way into the map and level code without M1 (SMB2U plan
    // 4.3).
    enum class Entry { PowerOn, AfterTitleScreen, ForeignLevel };

    Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // SMB3_InitAndMainLoop_Main ($208000: JMP SMASSMB3Reset). Creates the
    // fiber and installs the H/V counter stand-in; nothing runs until the
    // first RunFrame().
    void Init(Entry entry = Entry::PowerOn);

    // Not in the cartridge: levels from other games (Games/Common/Foreign.h,
    // plan §4.4). As a guest: Init with Entry::ForeignLevel, straight from
    // the reset into the level on the map panel `start.id` names -- no
    // title, and the map loaded but never shown -- and the first way out of
    // it a result (Foreign.cpp).
    void StartForeignLevel(const ForeignStart& start);
    ForeignResult TakeForeignResult();
    // The guest's player now (R4 unit 6): his character and power-up, read as
    // the detour ends (Cartridge keeps them in his profile).
    ForeignPlayer ForeignPlayerNow() const;
    bool Foreign() const { return foreign_; }
    // As a host (R4 unit 4): a slot whose level is another game's asks
    // Cartridge for it, and takes back how it ended (Foreign.cpp).
    std::optional<ForeignRequest> TakeForeignRequest() { return std::exchange(hostRequest_, std::nullopt); }
    void SetForeignResult(ForeignResult result) { hostResult_ = result; }
    // Resume the game until it next waits for VBlank, then run
    // SMB3_VBlankRoutine_Main ($20F000) if NMI is enabled.
    void RunFrame();
    // SMB3_IRQRoutine_Main ($20F304). Runs on Soup::IRQ's fiber (see point
    // 4 above), so it may call Soup::IRQ::WaitForHBlank().
    void HandleIRQ(Soup::Bus& bus);

    // Set by ExitToShell(); Cartridge consumes it after the frame.
    bool TakeExitToShellRequest();
    // Not in the cartridge: the exit is Archipelago's access sending the game
    // back to game select (not the title). Taken once, with the exit.
    bool TakeExitToGameSelect() { return std::exchange(exitToGameSelect_, false); }

    // --- debug / headless verification ---
    bool NmiEnabled() const { return nmiEnabled_; }
    unsigned long long VBlankCount() const { return vblankCount_; }
    unsigned long long FrameCount() const { return frameCount_; }
    unsigned long long IrqCount() const { return irqCount_; }
    std::size_t FiberStackHighWater() const;
    unsigned long long FiberYields() const;
    // Every stub reached so far, as "name (milestone)".
    const std::set<std::string>& StubsHit() const { return stubsHit_; }
    // The character the player looks like in a level (R4 unit 6): 0 Mario, 1 Luigi.
    uint8_t DebugLookCharacter() const { return LookCharacter(); }
    // Debug: run SMB3_GraphicsDecompressionRoutines_Main ($20A1BE) on the
    // compressed data at `source` (a 24-bit ROM address), exactly as the
    // game's callers do, into $7FA500. Returns the number of bytes it wrote.
    // Host side only -- for checking the decompressor against a model.
    uint32_t DebugDecompress(uint32_t source);
    // Debug: run the translation of the routine at SMAS (USA) address
    // `address`, now, on the host stack, without resuming the fiber -- so a
    // harness can run the cartridge's own routine from the same state and
    // compare (Tools/Smb3Probe --oracle-title). Only routines that never
    // wait for VBlank are listed. Returns false for an address it does not
    // know. Host side only.
    // `a` is the accumulator for the few routines that take one (the low
    // byte; the routines that read it are all 8-bit on entry).
    bool DebugCallRoutine(uint32_t address, uint8_t a = 0);
    // Debug: the level loader alone ($209C00) on the level data at `level`
    // in `tileset`, staged as the map's exit leaves a level's load
    // (CODE_208691's and CODE_20873C's clears, the pointers, the world;
    // Smb3Probe --oracle-levels stages the same). The layout at $7E2000 is
    // then the area's. False when the loader stopped short
    // (DebugLastUntranslated). E7's codec check and the editor's object
    // pictures use it.
    bool DebugRunLoader(uint32_t level, uint32_t sprites, uint8_t tileset, uint8_t world);
    bool DebugCallRoutineInner(uint32_t address, uint8_t a);
    // After DebugCallRoutine: the routine a register-level unit reached
    // untranslated (its NotTranslated), or nullptr if it ran to the end.
    const char* DebugLastUntranslated() const { return debugUntranslated_; }
    // Debug: X and Y for the next DebugCallRoutine of a LevelEngine routine
    // (the default is X = 0 and Y = $03, as the oracle enters a routine).
    void DebugSetEntryXY(uint8_t x, uint8_t y) {
        debugEntryX_ = x;
        debugEntryY_ = y;
    }
    // Debug: run SMB3_VBlankRoutine once, now, without resuming the fiber,
    // so a harness can run the cartridge's own $20F000 from the same state
    // and compare. Host side only.
    void DebugRunVBlank() { VBlankRoutine(); }
    // Debug: while set, every CPU write this module makes to an I/O
    // register ($2100-$21FF, $4000-$43FF) is appended here, in order. DMA
    // transfers' own data writes are Soup::DMA's and are not included.
    struct RegisterWrite {
        uint16_t address;
        uint8_t value;
    };
    void DebugTraceRegisterWrites(std::vector<RegisterWrite>* sink) { registerTrace_ = sink; }
    // The register-level units' I/O-write sink (RegisterMachine::SetIoHook):
    // appends to the trace DebugTraceRegisterWrites installed, if any, and
    // keeps nmiEnabled_ in step with a unit's own $4200 writes.
    static void TraceIo(void* context, uint16_t address, uint8_t value);
    // A register-level unit's wait for the VBlank (RegisterMachine::SetWaitHook)
    // and its calls into Game's own routines (SetHostHook).
    static void EngineWait(void* context);
    static void EngineHostCall(void* context, uint32_t address);
    void SaveGame_CODE_00922D();                // SMB3_SaveGame_Main ($00922D)
    // Debug: the level loader skips the Layer 2 background buffer (for the
    // oracle's --hook-bg level states).
    void DebugSkipBgBuffer(bool skip) { debugSkipBg_ = skip; }
    // Debug: the next level entered from the map is this one, whatever
    // panel CODE_29BF84 found -- a way into sublevels and levels the map
    // engine (M6) cannot reach yet. `level` 0 turns it off.
    void DebugForceLevel(uint32_t level, uint32_t sprites, uint8_t tileset) {
        debugForceLevel_ = level;
        debugForceSprites_ = sprites;
        debugForceTileset_ = tileset;
    }
    // Debug: called with false just before and true just after the level
    // loop's per-frame engine work (CODE_208CE5: the player and the sprite
    // passes), as SMB2U's is. The app's Dev Tools use it to know a level
    // frame ran (NoClip, the cheats); nothing in the game reads it.
    void SetDebugFrameHook(std::function<void(bool after)> hook) { debugFrameHook_ = std::move(hook); }
    // The guest player (R6) this level shows in its player's place, or null.
    Guest::PlayerEngine* DebugGuestPlayer() const { return guestPlayer_; }
    // Debug: every level load's object-stream entries as the loader reaches
    // them (LevelLoader::SetDebugStreamLog), appended to `log`; null stops.
    void DebugLogObjectStream(std::vector<uint32_t>* log) { debugStreamLog_ = log; }
    // Debug: the level loader's writes, at most `budget` per load (null: no
    // limit) -- RegisterMachine::SetDebugWriteBudget.
    void DebugLoaderWriteBudget(uint64_t budget) { debugLoaderBudget_ = budget; }
    // Debug: every write the level loader makes to the layout and its page
    // plane ($7E2000-$7E5FFF), with the object-stream entry it was drawing
    // (its index in DebugLogObjectStream's log, which must be set too; the
    // tileset's own fill before the first entry is left out). The cells each
    // object's handler writes: the editor's object outlines (E7 step 3).
    struct LayoutWrite {
        uint32_t entry;   // the stream entry
        uint16_t offset;  // from $7E2000: 0-$1FFF the layout, $2000-$3FFF its page plane
    };
    void DebugLogLayoutWrites(std::vector<LayoutWrite>* log) { debugLayoutWrites_ = log; }

    // Opt-in changes from the cartridge's behaviour (the app's Enhancements
    // menu): faithful defaults, set by the app before each frame, never read
    // from a setting by the game itself.
    struct Options {
        // Enhanced Save: a reloaded file keeps its cleared levels (not just
        // the fortresses and locks DATA_218000 lets through; toad houses and
        // spade panels still come back), a cleared level panel can be
        // entered again, and each player's power-up is saved and restored
        // (in the file's port-only block, Games/SMAS/EnhancedSave.h).
        bool enhancedSave = false;
        // The randomizer's level shuffle (docs/RANDOMIZER_PLAN.md,
        // Randomizer.cpp): one entry per slot of Randomizer::Levels(3), slot
        // -> the level played there. Empty: every panel plays its own.
        std::vector<uint16_t> levelMap;
        // The randomizer's enemy shuffle (Randomizer::Record::enemyMap):
        // each sprite-list entry's enemy, picked from this. Empty: every
        // enemy is itself.
        std::vector<uint16_t> enemyMap;
        // The check catalogue (Randomizer/Checks.h): keep each location
        // checked -- a level panel cleared, a Toad house chest opened -- for
        // TakeChecks.
        bool reportChecks = false;
        // A randomized file's characters (R4 unit 6, plan §6).
        // `characterProfiles`: the map's player's power-up ($0747) is his
        // profile's -- reported (TakeProfileReports) at each level and when
        // the game is left. `slotCharacters`: who plays each of SMB3's own
        // slots (Randomizer::CharacterIndex; empty: player 1). A slot Luigi
        // plays when Mario plays the map is Luigi's looks and his profile's
        // power-up for that level, over player 1's map, lives and cards.
        // `powerUps`: the profiles, by character.
        bool characterProfiles = false;
        std::vector<uint8_t> slotCharacters;
        std::array<uint8_t, 4> powerUps{};
        // "Always play as" (R6.4): the chosen character, whichever game's (a
        // Randomizer::Character), or -1. When he is this game's own, a level
        // from another game plays him as its guest player, and his power-up
        // goes there and back through his profile (Foreign.cpp).
        int8_t playAs = -1;
        // Archipelago: what each location shows until it is checked
        // (Randomizer/CheckTints.h). Empty in the faithful path: no tints.
        Randomizer::ItemClassLookup itemClasses;
        // Every chest of a Toad house opens before the house lets the
        // player go (each one a check), where the cartridge leaves after the
        // first (LevelEngine::ToadHouse).
        bool toadHouseAllChests = false;
        // Archipelago: a Toad house chest's item is another world's, so it
        // gives nothing here and shows the Archipelago icon in its item's
        // class colour instead (LevelEngine::ToadHouse::apItems).
        bool toadHouseApItems = false;
        // Archipelago: the white Toad houses the file has earned -- each
        // trigger level's panel (Randomizer::Smb3WhiteHouseTriggers) whose
        // location it has checked, wherever that level was played (its own
        // panel, another SMB3 panel, or another game's slot). The map raises
        // an earned house when it shows the house's world, if that world has
        // not raised one yet (RandoRaiseWhiteHouse). Only with
        // toadHouseApItems, whose chests give nothing here: a house raised
        // again on a later visit is harmless.
        std::vector<uint16_t> whiteHousesEarned;
        // Archipelago's power-up items (docs/AP1_PLAN.md §10.7, §10.9,
        // §10.11), from the file's unlocks: LevelEngine::PowerUpRules, on
        // when powerUpCap is 0 or more. powerUpCap: the progressive tier held
        // (0 small, 1 big, 2 fire, 3 raccoon); suits: bit 0 frog, 1 tanooki,
        // 2 hammer; starTime: $0553 for a Starman, 0 none, -1 the cartridge's.
        int8_t powerUpCap = -1;
        uint8_t suits = 0x07;
        int16_t starTime = -1;
        bool starSlow = false; // the 1.5x Starman: $E0 counted down two frames in three
        // Archipelago (docs/AP1_PLAN.md §10.6): the reusable box items
        // received (bit n: inventory item n -- the P-Wing, the Hammer, the
        // Warp Whistle), each put back in a box that has none of it, on the
        // map with the box closed.
        uint16_t restock = 0;
        // The counted item box (docs/ITEM_BOX_PLAN.md, Randomizer/Inventory.h),
        // an enhancement: on, the map's box is a view of the file's inventory --
        // one slot per kind held (a reusable kind of `restock`'s whenever
        // received), in both players' boxes -- and every change the box sees
        // (an item used, one a chest or the king put in) comes back through
        // TakeInventoryChanges. Off, the box is the cartridge's 28 slots.
        bool countedBox = false;
        std::map<uint16_t, uint16_t> inventory; // Randomizer::InventoryKind -> count
        // Another game's item in the box (its slot a placeholder id): may it
        // be used? Per game, the power-up tier held (-1: any) and whether its
        // Starman works -- Archipelago's caps for that game.
        std::array<int8_t, 4> boxGuestPowerUpCap{-1, -1, -1, -1};
        std::array<bool, 4> boxGuestStar{true, true, true, true};
        // In a multi-game Randomizer seed: the Toad house chests holding
        // another game's item (Randomizer::Record::chestMap). Empty: none.
        std::vector<uint16_t> chestMap;
        // Archipelago's drawbridge option (Randomizer::Smb3MapKey): 0 the
        // cartridge's (world 3's bridges flip on every level entered and
        // left), 1 all raised, 2 all lowered for good (the Controller
        // received). Both the step (LevelEngine::SetDrawbridges) and the
        // bridges' graphics (the VBlank) follow it.
        uint8_t drawbridges = 0;
        // Archipelago: a coin ship location of the seed is still unchecked
        // (UI::ApplyGameOptions), so the coin ship may come again --
        // CODE_29B279's once-per-file $7E3971 is not asked (docs/AP1_PLAN.md,
        // "Coin ships").
        bool coinShipAgain = false;
        // Archipelago's access (docs/AP1_PLAN.md §10.1): per level panel
        // (Randomizer::Levels(3)'s order) and per world, whether the file may
        // play it. Entering a panel that is not open, or a warp zone pipe to
        // a world that is not, buzzes and puts the map back; the throne room
        // goes on to the next open world, or back to game select when none
        // is left. Empty, the default: every panel and world.
        std::vector<bool> slotAccess;
        std::vector<bool> worldAccess;
        // A randomized run: a cleared level panel can be entered again, as
        // with Enhanced Save, whatever that option says (CODE_238BA7's
        // re-entry; the cleared bits themselves are Enhanced Save's).
        bool levelReentry = false;
        // Guest players (R6.3, Games/Guest/Player.h, GuestPlayerHost.cpp):
        // another game's character (a Randomizer::Character; -1: none, SMB3's
        // own player) plays SMB3's levels as himself, his power-up from his
        // profile. Only the app and the checks set it.
        int8_t guestPlayer = -1;
        uint8_t guestPlayerPowerUp = 0;
        // The Mario randomizer from every game's cast (R6.4): each of this
        // game's own slots' guest player (a Character, or -1; empty: none),
        // and every character's profile power-up to begin one with.
        std::vector<int8_t> slotGuests;
        std::array<uint8_t, 10> guestPowerUps{};
        // A content pack's levels (docs/EDITOR_PLAN.md §2,
        // Games/Common/LevelSource.h): consulted for every level entered
        // from the map, after the randomizer's pick, it may point the level
        // and its sprite list elsewhere. Unset: the cartridge's own pick.
        Smb3LevelSource levelSource;
        // And which level the address-keyed checks take a moved level for
        // (Games/Common/LevelSource.h). Unset: its own address.
        Smb3LevelIdentity levelIdentity;
        // And the music it gives an area in place of its own song. Unset:
        // the cartridge's.
        Smb3AreaMusic areaMusic;
        // And the reskin it gives an area (docs/EDITOR_PLAN.md, E6): laid
        // over the ROM from LoadLevelScreen, before the loader, until the
        // next area or the map. Unset: none.
        Smb3AreaReskin areaReskin;
        // A content pack's maps (docs/EDITOR_PLAN.md §3, E2), in campaign
        // order, and the one a new game starts on (-1: the cartridge's world
        // 1). Each way into a world lays the active map into its slot's
        // tables (EnterPackMap). Unset: the cartridge's worlds. Add mode
        // (Packs::MapMode): a node is the cartridge's own world, as the
        // cartridge plays it.
        Smb3Maps maps;
        int mapStart = 0;
        bool mapsAdd = false;
        // Where this file's save left the pack's maps (the pack's own file:
        // the map and every map's clears), used when the file's Enhanced Save
        // block says it saved with them; else a new game, on mapStart.
        // And where each save of a pack map's progress goes.
        std::optional<Smb3MapProgress> mapProgress;
        std::function<void(const Smb3MapProgress&)> mapProgressSaved;
    };
    void SetOptions(const Options& options) { options_ = options; }
    // A guest player's power-ups for his profile since the last call
    // (Options::guestPlayer): each change.
    std::vector<Guest::PlayerReport> TakeGuestPlayerReports() { return std::exchange(guestPlayerReports_, {}); }
    // The locations checked since the last call (Options::reportChecks).
    std::vector<uint32_t> TakeChecks() { return std::exchange(checks_, {}); }
    // Not in the cartridge (AP2 2c, UI's character picker): whether a level
    // intro showed since the last take -- the map -- taken once a
    // frame.
    bool TakeLevelIntro() { return std::exchange(levelIntro_, false); }
    // The counted box's changes since the last call (Options::countedBox):
    // (kind, +n) for items that went in, (kind, -n) for items used.
    std::vector<std::pair<uint16_t, int>> TakeInventoryChanges() { return std::exchange(inventoryChanges_, {}); }
    // Another game's items used from the box since the last call (their
    // kinds), for the app to carry out: that game's profiles, or a start
    // effect for its next level (docs/ITEM_BOX_PLAN.md).
    std::vector<uint16_t> TakeInventoryUses() { return std::exchange(inventoryUses_, {}); }
    // The pack's maps as they stand (Options::maps): the map being played and
    // every map's clears, for the pack's own save. Unset when no pack map has
    // been entered.
    std::optional<Smb3MapProgress> PackMapProgress() const;
    // Not in the cartridge: an Archipelago item that acts once
    // (Randomizer/Items.h, docs/AP1_PLAN.md §6) -- a 1-up, an inventory item or a suit into the box -- done at a
    // clean point (on the map, the box closed). False: not now, ask again next frame. (A
    // power-up tier never comes here: it only unlocks, as a cap.)
    bool ApplyArchipelagoItem(uint32_t item);
    // Not in the cartridge: DeathLink (docs/AP1_PLAN.md §7). The lives this
    // game took since the last call -- its own deaths and a detour's it
    // hosted, both at ReturnToMap's decrement (a guest's level never reaches
    // it; the 2-player duel skips it) -- and the kills KillForDeathLink
    // carried out, which Cartridge keeps from being sent back out.
    int TakeDeaths() { return std::exchange(deaths_, 0); }
    int TakeDeathLinkKills() { return std::exchange(deathLinkKills_, 0); }
    // Another slot's death. The level's own loop kills the player
    // (CODE_27A547, which no star, shoe or statue stops) on its next frame
    // with him in control (DeathLinkCanKill); true once it has.
    bool KillForDeathLink();
    // Not in the cartridge: the pause item carousel (Games/Common/PauseItems.h,
    // docs/PAUSE_CAROUSEL_PLAN.md). Whether a level's pause menu is taking
    // input; the game's own player (his power-up and star); a use, done at
    // the first clean frame after the pause -- to a guest player through his
    // engine -- false until then; and the carousel's sounds.
    bool PauseMenuOpen() const;
    Randomizer::PausePlayer PauseNativePlayer() const;
    bool ApplyPauseItem(uint16_t kind);
    void PlayPauseSound(PauseSound sound);
    // Archipelago's offer from the map's box (BoxOffer.h): pending until
    // answered. true: use the item up for the tier; false: keep it.
    const BoxOffer& PendingBoxOffer() const { return boxOffer_; }
    void AnswerBoxOffer(bool use);
    // The characters' power-ups to keep in their profiles since the last call
    // (Options::characterProfiles; R4 unit 6).
    std::vector<ForeignPlayer> TakeProfileReports() { return std::exchange(profileReports_, {}); }
    // After each frame (Cartridge): tint the tilemap entries of the checks on
    // screen by their item class (Options::itemClasses; Randomizer/CheckTints.h).
    void UpdateCheckTints();
    // Not in the cartridge: a pack reskin's banked metatiles on screen,
    // tagged with its pages (docs/EDITOR_PLAN.md, E9).
    void UpdateReskinTags();
    // Guest enemies (Games/Guest, GuestHost.cpp): the Director that runs
    // other games' enemies in this game's levels. Cartridge sets it; only
    // an enemy shuffle with "enemies from all games" ever uses it.
    void SetGuestDirector(Guest::Director* director);
    // Debug: a guest enemy `game`/`id` at world (x, y) (a list entry's tile
    // top-left), as if a list entry had named it. False: no director, or no
    // room.
    bool DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y);
    // Debug: the scene this game hands its guests (GuestHost.cpp).
    Guest::HostView DebugGuestHostView() const { return GuestHostView(); }
    // The randomizer's map popup (UI/LevelPeek.cpp): the level slot of the
    // panel the player stands on, the content the file's level map puts
    // there (Randomizer::Levels(3)'s index, or another game's ForeignContent),
    // and where his map figure is on screen. nullopt off the map, moving, in
    // the warp zone, or with no level map.
    struct MapPanelPeek {
        int slot = -1;
        uint16_t content = 0;
        int screenX = 0, screenY = 0;
    };
    std::optional<MapPanelPeek> MapPanelUnderPlayer() const;
    // Debug, for the pickup scanner: the level's tile at world (x, y), its
    // cell (tile memory address less $2000), and the loaded area's data.
    uint8_t DebugLevelTile(int x, int y) const { return GuestLevelTile(x, y); }
    int DebugSlopeAt(int x, int y) const { return GuestSlopeAt(x, y); } // (the schematics)
    // Debug: one level-engine routine by its address, X = `x`, with the
    // check catalogue's hooks (RunLevelEngine), between frames.
    void DebugRunLevelEngine(uint32_t address, uint8_t x) { RunLevelEngine(address, 0x00, x, 0x00); }
    uint16_t DebugLevelTilePosition(int x, int y) const {
        return static_cast<uint16_t>((GuestLevelTileAddress(x, y) - 0x2000) & 0x7FFF);
    }
    bool DebugVerticalLevel() const;
    uint32_t DebugAreaData() const { return pickupAreaData_; }

private:
    bool exitToGameSelect_ = false; // TakeExitToGameSelect
    bool saveForGameSelect_ = false; // the throne room's next world is locked: save it, then game select
    // --- WRAM and registers, through the bus (see point 2 above) ---
    uint8_t R8(uint32_t address) const;
    void W8(uint32_t address, uint8_t value);
    uint16_t R16(uint32_t address) const;
    void W16(uint32_t address, uint16_t value);
    uint32_t R24(uint32_t address) const;
    // $4200 writes go through here so the host knows whether an NMI (and so
    // the VBlank routine) happens at the end of the frame.
    void WriteNmiTimen(uint8_t value);

    // --- Game.cpp: the fiber body ---
    void FiberMain();
    void SMASSMB3Reset();               // SMASSMB3Reset ($20A0DB), SMAS arm
    void Init_CODE_208051();            // $208051 up to the title call
    void AfterTitleScreen_CODE_2080AE(); // the menu check, then CODE_2080B9
    [[noreturn]] void ExitToShell();     // JML SMAS_ResetToSMASTitleScreen_Main

    // --- TitleScreen.cpp (M1 Unit 1) ---
    void ProcessTitleScreen();              // SMB3_ProcessTitleScreen_Main ($20B0FE)
    void ExitIfXOrYHeld_CODE_20B1E1();      // the SMAS arm's X/Y exits to the shell
    void SkipToMenuOnStart();               // Start during the curtain (CODE_20B3DE)
    void LoadTitleScreenGraphics();         // SMB3_LoadTitleScreenGraphics_Main ($20A4DA)
    void FillBackdropRows_CODE_20B2EB();    // $20B2EE
    void UploadCurtainTilemap();            // SMB3_UploadCurtainTilemap_Main ($20B328)
    void BlockMove(uint32_t source, uint32_t destination, uint32_t count); // MVN
    void BufferInitialTitleScreenPalettes(); // SMB3_BufferInitialTitleScreenPalettes_Main ($20B039)
    void BufferTitleScreenSpritePalettes();  // SMB3_BufferTitleScreenSpritePalettes_Main ($29CDE5)
    void BufferTitlePaletteRows_CODE_22E65F(); // $22E65F
    void DrawCopyrightInfo();               // SMB3_DrawCopyrightInfo_Main ($20B25E)
    void HandleCurrentTitleScreenProcess(); // SMB3_HandleCurrentTitleScreenProcess_Main ($20B3A5)
    void TitleState00_CurtainRise();        // SMB3_TitleScreenState00_CurtainRise_Main ($20B3C0)
    void TitleState01_Scene_CODE_20B512();  // $20B515
    void MarioScriptStep_CODE_20B5F0();     // $20B5F3
    void LuigiScriptStep_CODE_20B625();     // $20B628
    void TitleSequencer_CODE_20B646();      // $20B649: logo, drop, shake, fade
    void BackdropToFixedColour_CODE_20B70B(); // $20B70E
    void HandleTitleScreen3PaletteAnimation(); // SMB3_HandleTitleScreen3PaletteAnimation_Main ($20B49D)
    void TitleState02_InitMenu_CODE_20B76C(); // $20B76F
    void TitleState03_Menu_CODE_20B79B();   // $20B79E
    void TitleState04_StartGame_CODE_20B8DE(); // $20B8E1
    void TitleState06_SkipToMenu_CODE_20B583(); // $20B586: the title's own wait
    void MenuStripe_CODE_20B5DA();          // $20B5DD
    void MenuSprites_CODE_20C51D();         // $20C520
    void BufferTitleScreenPalettes();       // SMB3_BufferTitleScreenPalettes_Main ($29CF62)
    void BuildFadeMask_CODE_29D09A();       // the first half of $29D09A
    void FadeColour(uint16_t x);            // CODE_29D12D / CODE_29D1C3's body
    void FadePalette_CODE_29D09A();         // $29D09A
    void FadeLogoPalette_CODE_29D1BB();     // $29D1BB

    // --- TitleSprites.cpp (M1 Unit 2) ---
    void TitleSprites_CODE_20BB4A();        // $20BB4D: the Mario/Luigi scene's sprites
    void PlayerRun_CODE_20BBD0(uint8_t x);  // $20BBD3
    void PlayerJump_CODE_20BC5F(uint8_t x); // $20BC62
    void MoveObject_CODE_20BCDC(uint8_t i); // $20BCDF: index 0-7 moves X, 8-15 Y
    void MovePlayerY_CODE_20BD0B(uint8_t x); // $20BD0E
    void PlayerPose_CODE_20BD2C(uint8_t x); // $20BD2F
    void CheckWhichTitleScreenPlayerTilesAreOffScreen(uint8_t x); // $20C027
    void DrawTitleScreenPowerUpPoofAnimation(uint8_t x);          // $20C059
    void SetPlayerGraphicsPointers(uint8_t page, uint32_t pose, uint32_t firstPointer);
    void SetPointersForCutscenePlayerGraphics(bool endingEntry);  // $20E0A2 / $20E07C
    void DrawCutscenePlayerSprites_TitleScreenEntry(uint8_t x);   // $20BE94
    void DrawCutscenePlayerSprites(uint8_t x);                    // CODE_20BE96 ($20BE99)
    void TitleSpritesMain_CODE_20C0E4();    // $20C0E7
    void TitleSpriteInit_CODE_20C109(uint8_t x); // $20C10C
    void TitleSpriteMain_CODE_20C13D(uint8_t x); // $20C140
    bool TitleSpriteFall_CODE_20C3AF(uint8_t x); // $20C3B2: true = landed
    void TitleSpriteMoveY_CODE_20C505(uint8_t x); // $20C508
    void TitleSpriteKillIfOffscreen_CODE_20C3CB(uint8_t x); // $20C3CE
    void TitleSpriteAnimate_CODE_20C33F(uint8_t x); // $20C342
    void TitleSpriteLeaf_CODE_20C177(uint8_t x);    // $20C17A
    void TitleSpriteGoomba_CODE_20C1DA(uint8_t x);  // $20C1DD
    void TitleSpriteBuzzy_CODE_20C226(uint8_t x);   // $20C229
    void TitleSpriteShell_CODE_20C270(uint8_t x);   // $20C273
    void TitleSpriteCarried_CODE_20C36C(uint8_t x, uint8_t carrier); // $20C36F
    void TitleSpriteDraw_CODE_20C415(uint8_t x);    // $20C418
    void TitleSpriteDrawAt_CODE_20C419(uint8_t x, uint8_t oam); // $20C41C
    void TitleSpriteSizes_CODE_20C4CD(uint8_t x, uint32_t y);  // $20C4D0
    void MenuEnemy_CODE_20C565(uint8_t x);          // $20C568

    // The waits (plan 1.1). Each is `LDA #$01 / STA $1C / STZ flag /
    // -: LDA flag / BPL - / STZ $1C / CLI`, after picking the stripe image
    // the VBlank uploads from its own pointer table.
    void WaitForVBlank_CODE_20801F();      // $20801F (and CODE_20804D, its JSL wrapper)
    void WaitForVBlankDuringCutscene();    // SMB3_WaitForVBlankDuringCutscene_Main ($20A4B6)
    void SpinUntilVBlankReleases();        // the `$1C` arm, the loop and the tail

    void PollJoypadInputs();                 // SMB3_PollJoypadInputs_Main ($20FB5E)
    void CheckWhichControllersArePluggedIn(); // SMAS_CheckWhichControllersArePluggedIn ($0086F9)
    void GetRand();                          // SMB3_GetRand_Main ($22E103)
    void ResetSpriteOAM();                   // SMB3_ResetSpriteOAMRt_Main ($22E0A9)

    // --- Common.cpp: helpers every screen shares ---
    void ResetLayerPositions_CODE_20F9EC();  // $20F9EB
    void ForceBlank_CODE_20FA03();           // $20FA02
    // CODE_20FA0B ($20FA0A): an empty stripe table, then CODE_20FA18 --
    // force blank, then CODE_20FA1B's VRAM fill (the word at $00 over VRAM
    // $0000-$1FFF, $01FF over $5000-$57FF).
    void ClearStripesAndVram_CODE_20FA0B();
    void ClearVram_CODE_20FA18();            // $20FA17
    void FillVram_CODE_20FA1B();             // $20FA1A
    void FillVramFrom0739_CODE_20FA98();     // $20FA97
    void FillLayer1Rows_CODE_20FAD7();       // $20FAD6
    void FillLayer1Rows_CODE_20FAF8(uint16_t count); // $20FAF7; Y = count
    // SMB3_DMADataToVRAM ($20B013 Entry2, $20B016 Main) and its duplicate
    // SMB3_CopyOfDMADataToVRAM_Main ($20AFF0): VRAM address in A, source
    // at $0D-$0F, size at $0B. Entry2 is Main with A = $6000.
    void DmaDataToVram(uint16_t vramAddress);
    // SMB3_ExecutePtr_Absolute's scratch writes ($00-$02) for a dispatch on
    // `index` through the pointer table at `table` (see Common.cpp).
    void ExecutePtrAbsoluteScratch(uint32_t table, uint8_t index);
    // SMB3_GraphicsDecompressionRoutines ($20A1BE/$20A1D2/$20A1E6/$20A1FA):
    // A/X/Y = source low/high/bank; the entry picks the destination.
    void Decompress(uint32_t source, uint32_t destination);
    void Decompress_CODE_20A1CF();           // $20A20A: the command loop (sets lastDecompressedSize_)
    uint8_t DecompressReadByte_CODE_20A26A(); // $20A2A5
    uint16_t DecompressReadWord_CODE_20A279(); // $20A2B4: big-endian

    // --- VBlank.cpp ---
    void VBlankRoutine();                  // SMB3_VBlankRoutine_Main ($20F000)
    void VBlankTail_CODE_20F0AC();         // $20F0AC: joypad/RNG/release if `$1C`
    void VBlankTail_CODE_20F0B7();         // $20F0B7: the release
    void VBlankTail_CODE_20F0BA();         // $20F0BA: frame counter, INIDISP, HDMA
    void VBlankTail_CODE_20F0C7();         // $20F0C7: the APU ports
    void ArmStatusBarIrq(uint8_t vtime);   // the shared VTIME/HTIME/$4200 = $A1 block
    void ClearStripeTableIfDone();         // `LDA $28 / BNE / STZ index / DEC / STA table[0]`
    void VBlankPath_CODE_20F05E();         // default (paths $C0 and the rest)
    void VBlankPath_CODE_20F0CF();         // $80
    void VBlankPath_CODE_20F11A();         // $00
    void VBlankPath_CODE_20F141();         // $A0
    void VBlankPath_CODE_20F18C();         // $20
    void VBlankPath_CODE_20F1C0();         // $95
    void VBlankPath_CODE_20F25A();         // $40 (the minigames)
    void WriteColorAndLayerRegisters_CODE_20F20B(); // $20F20B
    void UploadOamAndGraphics_CODE_20F651(); // $20F650: animated tiles, palette, OAM
    void UploadOam_CODE_20F64D();          // $20F64C: OAM only
    void CompressOamAndUpload_CODE_20F94C(); // $20F94B
    void UploadAnimatedTiles_CODE_20F9C5();  // $20F9C4
    void WriteLayerScroll_CODE_20FBC6();   // $20FBC5
    void WriteLayerScroll_CODE_20FCC0();   // $20FCBF
    void Layer3Scroll_CODE_20FEEE();       // $20FEED
    void UploadLevelColumn_CODE_20FF07();  // $20FF06
    void ScrollLayer2_CODE_20FF4B();       // $20FF4A
    void UpdateApuPorts_CODE_22E677();     // $22E677
    void UploadStripeImage();              // SMB3_UploadStripeImage_Main ($29E8AB)
    void UploadTileRow_CODE_29E953();      // $29E953
    void UploadTileRow_CODE_29E9A3();      // $29E9A3
    void UploadTileRow_CODE_29E9F8();      // $29E9F8
    void UploadTileRow_CODE_29EA32();      // $29EA32
    void UploadBlockTile_CODE_29EA69();    // $29EA69
    void RollcallGraphics_CODE_20CFD9();   // $20CFDC (listing CODE_20CFD9)
    void RollcallTilemap_CODE_20CF66();    // $20CF69 (listing CODE_20CF66), M8
    void RollcallCurtainRow_CODE_20D117(); // $20D11A, with CODE_20D2BE ($20D2C1)

    // --- the ending (Ending.cpp, M8) ---
    // Both flows wait; they end in the world-select pause menu's
    // JML SMAS_ResetToSMASTitleScreen, so they never return.
    [[noreturn]] void ProcessPart1OfEnding();     // SMB3_ProcessPart1OfEnding_Main ($20C617)
    void Part1OfEndingSetup_20C621();             // $20C621-$20C7BA: Peach's room, up to CODE_20C7B8
    void EndingFrame_CODE_20C7C7();               // $20C7CA: the timers, the scene, the two sprites
    void EndingState_CODE_20C806();               // $20C809: DATA_20C80C by PeachRescued_CurrentState
    void EndingTextBox_CODE_20C9E0();             // $20C9E3: DATA_20C9E6 by the text box's state
    [[noreturn]] void ProcessEndingWorldRollcallScreen(); // SMB3_ProcessEndingWorldRollcallScreen_Main ($20CB96)
    void RollcallSetup_20CBA1();                  // $20CBA1-$20CDFC: the roll call's screen, up to CODE_20CDFA
    void RollcallTheEndSetup_20CE52();            // $20CE52-$20CE87: after world 8, up to CODE_20CE85
    void RollcallFrame_CODE_20D0B7();             // $20D0BA: DATA_20D0C1 by WorldRollcall_CurrentState
    void RollcallTileAnimations_CODE_20D09D();    // $20D0A0
    void RollcallDrawSprites_20D162();            // SMB3_WorldRollCallState07_DrawSprites_Main ($20D162)
    void RollcallFadeIn_CODE_20D1E6();            // $20D1E9
    void RollcallLoadLayer2BG_20D206();           // SMB3_WorldRollCallState09_LoadLayer2BGAndWait_Main ($20D206)
    void RollcallFadeOut_CODE_20D265();           // $20D268
    void DrawTheEnd_CODE_20CEAB();                // $20CEAE
    void DrawPushStartText();                     // SMB3_DrawPushStartText_Main ($2AFE63)
    void ClearPalettes_CODE_20B097();             // $20B09A
    void BackdropToFixedColour_CODE_29CE10();     // $29CE10
    void RollcallPalettes_CODE_29CE95();          // $29CE95
    void TheEndPalette_CODE_29CFB6();             // $29CFB6
    void FadeRows_CODE_29D232();                  // $29D232
    void RunBGTilemapBuffer(uint8_t a, uint8_t x, uint8_t y); // JSL SMB3_BufferBGTilemap_Main ($2A8DB6)

    // --- Battle Mode from the title menu (BattleMode.cpp, M9) ---
    // The flow waits and ends in JML SMAS_ResetToSMASTitleScreen, so it
    // never returns.
    [[noreturn]] void BattleModeBootUp();         // SMB3_BattleMode_BootUpBattleMode_Main ($20A2D0)
    void BattleModeSetup_20A2D0();                // $20A2D0 up to its JSL CODE_29E29D (no waits)
    void BattleModeRoundWon_20A39C();             // $20A39C: CODE_20A351's exit, the round's score
    void BattleModeResultsStripes_20A3CE();       // $20A3CE: CODE_20A387's exit, the stripe table

    // --- the map (Overworld.cpp, M2) ---
    // The entry points the map and level phases JMP to, for MainFlow's
    // trampoline (the cartridge's JMPs never grow its stack; nested C++
    // calls would, for the length of a play session).
    enum class Next : uint8_t {
        Map_2080B9,   // a new game: CODE_29A700 and the resets, then the map
        Map_2080E5,   // every return to the map
        Map_208251,   // the map reloaded (a warp, a pipe)
        Map_2084A1,   // leaving the map other than into a level
        Level_208516, // leaving the map for a level: the iris
        Level_208691, // which level, then its load
        Level_208753, // the load itself (a spade game's restart re-enters here)
        Level_208F76, // after a level
        Level_208F7C, // CODE_208F76 past its two stores (the map duel's exit, CODE_209571)
    };
    [[noreturn]] void MainFlow(Next at);
    bool onMap_ = false; // not in the cartridge: the map's frame loop is running (ApplyArchipelagoItem)
    bool levelIntro_ = false; // TakeLevelIntro
    BoxOffer boxOffer_;            // not in the cartridge: Archipelago's box offer (BoxOffer.h)
    // Not in the cartridge: the counted box's mirror (Inventory.cpp) -- what
    // was last written into each player's 28 slots -- and its changes.
    std::array<uint8_t, 0x1C> boxMirror_{};
    bool boxMirrored_ = false;
    bool boxNumbersShown_ = false; // the overlay is up (DrawCountedBoxNumbers)
    bool boxIconsBuilt_ = false;   // the other games' icons' bank is set up
    std::vector<uint16_t> inventoryUses_;
    static constexpr int kBoxNumbersBank = 62; // Soup::PPU guest banks no other GuGFX user takes
    static constexpr int kBoxIconsBank = 61;
    static constexpr int kBoxOutlinesBank = 60; // the icons' outlines and their games' badges
    std::vector<uint8_t> boxOutlineVram_;       // that bank's characters, built with the icons
    int boxOutlineColor_ = -1;                  // the outline colour the bank has (-1: none yet)
    std::vector<std::pair<uint16_t, int>> inventoryChanges_;
    uint8_t boxOfferAnswer_ = 0;   // 0 none, 1 use it, 2 keep it: the map loop acts on it
    bool padMutedUntilRelease_ = false; // the answer's buttons are not the game's
    // Not in the cartridge: the active pack map into its slot's tables
    // (Options::maps; Packs/MapOverlay.h), on every way into a world, and its
    // start after CODE_29A700's.
    void EnterPackMap();
    void PlacePackMapStart();
    // The panel under the player leads to another pack map: the link. Or
    // plays another game's level: the trip's request.
    std::optional<Smb3MapOverlay::Link> PackMapLink() const;
    std::optional<ForeignRequest> PackMapForeign() const;
    uint16_t PackMapPanelKey() const;
    // Or is one of its pipes: where it leaves the player.
    std::optional<Smb3MapOverlay::PipeExit> PackMapPipe() const;
    // A pack map's cleared bitmap as the pack keeps it ($1D00-$1D7F, or a
    // wide map's two halves at Smb3MapOverlay::kWideClears), out of RAM and
    // back in; and whether the map being played is a wide one.
    bool WideClears() const;
    std::vector<uint8_t> PackClearsOut() const;
    void PackClearsIn(const std::vector<uint8_t>& clears);
    static size_t PackClearsSize(const Smb3MapOverlay& map) { return map.Wide() ? 0x200 : 0x80; }
    // And its map sprites' lasting state ($1EED-$1F24, what the cartridge's
    // save keeps of them), out of RAM and back in after CODE_29A700.
    std::vector<uint8_t> PackSpritesOut() const;
    void PackSpritesIn();
    // CODE_29BE21's cleared pass for one cell's bit (the cartridge's offset
    // in $00, its bit in $01): the cell's screen and the player's half.
    void ClearedPassCell(uint8_t screen, bool secondHalf);
    // The world digit the status bar and the "WORLD n" box show, 0-based.
    uint8_t ShownWorld() const;
    // A `world == N` test that gives a world its behaviour: the active pack
    // map's style answers it (Smb3MapFeature), else the cartridge's test. And
    // whether a map screen is in darkness, the same way.
    bool MapStyle(uint32_t feature, bool cartridge) const;
    bool MapDark(uint8_t screen, bool cartridge) const;
    // The pack map laid over the ROM, if one is (a node is the cartridge's).
    const Smb3MapOverlay* PackMapLaid() const;
    // Not in the cartridge: after the VBlank's queued upload to VRAM word
    // `vram` (`bytes` long), a pack map's still characters put back to frame
    // 0 when the upload was the map's tile animation (Smb3MapOverlay::stillChars).
    void KeepPackMapCharsStill(uint16_t vram, uint16_t bytes);
    // A pack's music (E4): for the area whose song is about to start, and
    // for the map being loaded (its own, or none -- a level's replacement
    // ends on the way back).
    void PackAreaMusic(uint8_t song);
    void PackMapMusic();
    // The campaign's next map after the one being played (the throne room,
    // Bowser), or kLeavePack past its end.
    int NextPackMap() const;
    // The whistle's wind has set world 9: the pack's hub (its first map in
    // the warp zone's slot) for the reload, else the cartridge's warp zone.
    void PackMapWhistle();
    void NewGame_CODE_2080B9();                 // $2080B9: a new game's map, up to CODE_2080E5
    // The two loads return whether they fall into CODE_20843B (true) or
    // branch past it to CODE_208452; MapLoop_CODE_20843B starts there.
    bool MapLoad_CODE_2080E5();                 // $2080E5: every return to the map, up to the loop
    void UnpackSaveBuffer_CODE_2081B5();        // $2081B5: $7FFB00 into the game's RAM
    bool MapLoad_CODE_208251();                 // $208251: the load proper, up to the loop
    // --- every world's clears (Enhanced Save; Overworld.cpp): port state ---
    // Each world's $1D00-$1D7F as it was left, but only its clearable cells
    // (EnhancedSaveMap::ClearableCells): loaded from the file's block once,
    // kept as worlds are left, written back at every save.
    void WorldClearsLoad();            // from the block, once a game
    void WorldClearsKeep();            // $1D00 into the world it belongs to
    void WorldClearsWrite();           // every world into the block
    const std::vector<EnhancedSaveMap::Cell>& ClearableCells(uint8_t world);
    std::array<std::array<uint8_t, 0x80>, 8> worldClears_{};
    std::array<std::vector<EnhancedSaveMap::Cell>, 8> clearableCells_{};
    bool worldClearsLoaded_ = false;
    int8_t clearsWorld_ = -1; // the world $1D00 holds, or -1
    Next MapLoop_CODE_20843B(bool fromHead);    // $20843B: the map's frame loop, until it leaves

    // --- the level entry (LevelEntry.cpp, M3 Unit 3) ---
    Next LeaveMap_CODE_2084A1();                // $2084A1
    Next EnterLevel_CODE_208516();              // $208516: the iris out of the map, the music
    Next LevelFromMap_CODE_208691();            // $208691: CODE_29BF84 and the RAM the level starts from
    Next LoadLevel_CODE_208753();               // $208753: the loader, graphics, setup, iris in, loop
    // What CODE_208753's part up to the iris leads to: a level (with the iris
    // or without, $0713), or one of the tileset-$10-$12 rooms, whose own
    // flows wait.
    enum class LevelScreen { Iris, NoIris, SlidingPicture, CardGame, BattleStage, ThroneRoom };
    LevelScreen LoadLevelScreen_CODE_208753();  // its part up to the iris (no waits)
    Next SlidingPictureGame_CODE_20878C();      // $20878C: the sliding picture spade game
    Next CardGame_CODE_2087F7();                // $2087F7: the N-spade card game
    Next SpadeIntro_CODE_208BED();              // $208BED: the spade panel's intro room
    Next ThroneRoom_CODE_208FC2();              // $208FFD (listing CODE_208FC2): the king after a boss, the next world
    Next LevelScreenOff_CODE_208F6A();          // $208F6A: blank, fade the music, then CODE_208F76
    Next EnterLevelScreen(bool iris);           // CODE_208A75 (the iris) or CODE_208BD5, then the loop
    Next LevelLoop_CODE_208CE5();               // $208D20 (listing CODE_208CE5): the level's frame loop
    Next LevelDone_CODE_208F76();               // $208F76 (listing): after a level
    Next LevelDone_CODE_208F7C();               // $208FB7 (listing CODE_208F7C): its part after the two stores
    // The map's 2-player duel (M9): CODE_2086C5's stage pick is in
    // LevelFromMap_CODE_208691; the stage itself, CODE_23E190 a frame at a
    // time, then the winner's swap.
    Next BattleStage_CODE_209473();             // $2094AE (listing CODE_209473), to CODE_209571
    void BattleStageSwap_CODE_2094E6(uint8_t x); // $209521 (listing CODE_2094E6): the map places and score swapped
    Next PipeExit_CODE_208E81();                // CODE_208E81: the loop's $0414 exit, to the reload
    Next ReturnToMap_CODE_2090BF();             // $2090FA (listing CODE_2090BF): the level's result, the map
    Next NextPlayersTurn_CODE_2084F8(uint8_t x);  // CODE_2084F8: the next player with lives, the map
    Next GameOver_CODE_20916F();                // $2091AA (listing CODE_20916F): a player out of lives
    Next GameOverScreen_CODE_209186();          // $2091C1 (listing CODE_209186): the map with the box
    void ClearMapBros_CODE_209594();            // $2095CF (listing CODE_209594)
    void RunLevelLoader(uint8_t a, uint8_t x, uint8_t y);            // JSL SMB3_LoadLevelRoutine_Main
    void RunLevelSetup(uint32_t address, uint8_t a, uint8_t x, uint8_t y); // a LevelSetup leaf
    void RunLevelEngine(uint32_t address, uint8_t a, uint8_t x, uint8_t y); // a LevelEngine routine (M4)
    uint16_t lastEngineX_ = 0;                  // the X RunLevelEngine's routine left
    void ClearIrisTable_CODE_20966F();          // $2096AA (listing CODE_20966F)
    void UploadMusicBankLevel();                // SMB3_UploadMusicBank_Level ($008B47)
    void UploadGraphicsFiles();                 // SMB3_UploadGraphicsFiles_Main ($20AC81)
    void LevelTileAnimations();                 // SMB3_LevelTileAnimations_Main ($20A07B)
    void TankLevelTileAnimations();             // SMB3_TankLevelTileAnimations_Main ($20A0C6)
    void ScrollColumns_CODE_209D1F();           // $209D5A (listing CODE_209D1F)
    void FadeOutOfLevel_CODE_29E2B6();          // $29E2B6
    void ClearPages_CODE_2097F2(uint8_t y);     // $20982D (listing CODE_2097F2)
    void BufferSpriteListData();                // SMB3_BufferSpriteListData_Main ($29EB42)
    void InitOverworld_CODE_29A700();           // $29A700
    void UploadMusicBankOverworld();            // SMB3_UploadMusicBank_Overworld ($008B63)
    void IdleThroughApuUpload();                // the frames the console spends in the upload's handshake
    void UploadStripeImageIndex_CODE_2095D5(uint8_t index); // $209610 (listing CODE_2095D5)
    void World8Stripe_CODE_20957E();            // $2095B9 (listing CODE_20957E)
    void SetMap16TileAttributeDataTable();      // SMB3_SetMap16TileAttributeDataTable_Main ($209683)
    void ColumnFromPosition_CODE_2097BA(uint8_t a); // $2097F5 (listing CODE_2097BA)
    void FillLayoutRow_CODE_209809(uint8_t& x, uint8_t a); // $209844: and INX
    void FillLayoutRow_CODE_20986D(uint8_t x, uint8_t a);  // $2098A8
    void LoadOverworldLayout_CODE_29BE21();     // $29BE21
    void LoadColumns_CODE_209C85();             // $209CC0 (listing CODE_209C85)
    void BuildColumn_CODE_209D7A();             // $209DB5
    void RowAddress_CODE_209E43();              // $209E7E
    void BuildRow_CODE_209E73();                // $209EAE
    void Map16Pointer_CODE_209EFC();            // $209F37
    void DrawMapBorders_CODE_2A8B4B();          // $2A8B4B
    void UploadStripeTable_CODE_2A8C9A();       // $2A8C9A
    void WorldIntroBox_CODE_238036();           // $238036
    void OverworldTileAnimations();             // SMB3_OverworldTileAnimations_Main ($29BD35)
    uint8_t tileAnimExitX_ = 0, tileAnimExitY_ = 0;  // the X and Y it leaves (the map loop's next JSL)

    // --- the status bar (StatusBar.cpp) ---
    void StatusBarCards_CODE_20F58D();          // $20F58C (listing CODE_20F58D)
    void StatusBarCard_CODE_20F5A7(uint8_t y);  // $20F5A6
    void StatusBar_CODE_29EAA5();               // $29EAA5
    void BufferLives_CODE_29E6AA();             // $29E6AA
    void BufferCoins_CODE_29E6E0();             // $29E6E0
    void BufferScore_CODE_29E7AA();             // $29E7AA
    void BufferPMeter_CODE_29E86A();            // $29E86A
    void UpdateLevelTimer();                    // SMB3_UpdateLevelTimer_Main ($29E5FE)
    void DrawPlayerLetterOnStatusBar();         // SMB3_DrawPlayerLetterOnStatusBar_Main ($29E766)
    void DrawWorldNumberOnStatusBar();          // SMB3_DrawWorldNumberOnStatusBar_Main ($29E730)

    // --- palettes (LevelGraphics.cpp) ---
    void LoadPalettes_CODE_29C82B();            // $29C82B (CODE_29C794 is its JSL wrapper)
    void TilesetPalettes_CODE_29CAA0(uint16_t x); // $29CAA0
    void TilesetPalettes_CODE_29CB7E();         // $29CB7E
    void TilesetPalettes_CODE_29CB36();         // $29CB36: the two sprite rows, then CODE_29CC7C
    void World8Palette_CODE_29CBC0();           // $29CBC0
    void OverworldPalettes_CODE_29CC14();       // $29CC14
    void PlayerPalette_CODE_29CC7C();           // $29CC7C
    void BattlePalettes_CODE_29CCB6();          // $29CCB6

    // --- stubs ---
    // Logs the first time `name` is reached; `milestone` is the plan's
    // milestone that replaces it.
    void Stub(const char* name, const char* milestone);
    // A stub for a routine that, on the cartridge, does not return for many
    // frames (a whole screen): logs, then waits for VBlank forever.
    [[noreturn]] void BlockingStub(const char* name, const char* milestone);

    Soup::Bus& bus_;
    Soup::PPU& ppu_;
    Soup::APU& apu_;
    Soup::Input& input_;
    Soup::IRQ& irq_;

    std::unique_ptr<Soup::Fiber> fiber_;
    Entry entry_ = Entry::PowerOn;
    bool nmiEnabled_ = false;
    bool exitToShellRequested_ = false;
    bool hvSourceInstalled_ = false;
    unsigned long long vblankCount_ = 0;
    unsigned long long frameCount_ = 0;
    unsigned long long irqCount_ = 0;
    // Consecutive yields inside one wait with no release: a watchdog for a
    // translation bug that leaves NMI off. The minigames legitimately spin
    // for a long time (VBlank path $40), so this only ever warns.
    unsigned spinWithoutRelease_ = 0;
    bool spinWarned_ = false;
    // Y when the decompressor last reached its $FF: the bytes it wrote.
    uint16_t lastDecompressedSize_ = 0;
    std::vector<RegisterWrite>* registerTrace_ = nullptr;
    const char* debugUntranslated_ = nullptr;
    int debugEntryX_ = -1, debugEntryY_ = -1;  // DebugSetEntryXY, for one call
    // DebugCallRoutine runs routines on the host stack; a blocking stub
    // reached there throws DebugHostStop instead of waiting for VBlank.
    struct DebugHostStop {};
    bool debugHostCall_ = false;
    bool debugSkipBg_ = false;
    std::function<void(bool after)> debugFrameHook_; // SetDebugFrameHook
    std::vector<uint32_t>* debugStreamLog_ = nullptr; // DebugLogObjectStream
    uint64_t debugLoaderBudget_ = 0;                  // DebugLoaderWriteBudget (0: none)
    std::vector<LayoutWrite>* debugLayoutWrites_ = nullptr; // DebugLogLayoutWrites
    static void DebugWatchLayoutWrite(void* context, uint32_t address, uint8_t value);
    uint64_t debugLoaderLeft_ = 0;
    Options options_;                                // SetOptions
    // The check catalogue (Randomizer.cpp): the map panel the level being
    // played comes from -- the content's, in a shuffled one; 0 for none (a
    // Hammer Bros battle, the warp zone).
    std::vector<uint32_t> checks_;                   // TakeChecks
    Randomizer::CheckTints checkTints_;         // UpdateCheckTints
    bool foreign_ = false;                      // a guest in another game's run (StartForeignLevel)
    int packMap_ = -1;                          // the pack map being played (Options::maps), or -1
    static constexpr int kNoPackMap = -1, kLeavePack = -2;
    int pendingPackMap_ = kNoPackMap;           // the map the next way into a world enters (a link, the throne room),
                                                // or kLeavePack: the cartridge's world $0727 names
    bool packEntered_ = false;                  // EnterPackMap has picked the game's first map
    std::optional<Smb3MapOverlay::PipeExit> arrival_;  // where a link puts the player on its map (PlacePackMapStart)
    std::optional<Smb3MapOverlay::Link> linkAfterLevel_; // a link through a pipe level, taken once it is cleared
    std::optional<Smb3MapOverlay::PipeExit> pipeExit_; // a pack map's pipe being travelled (PackMapPipe)
    std::vector<std::vector<uint8_t>> packClears_; // each pack map's $1D00-$1D7F while another is played
    std::vector<std::vector<uint8_t>> packSprites_; // each pack map's $1EED-$1F24 as it was left (empty: never left)
    std::vector<uint8_t> whistleSprites_;          // the map's sprites before the whistle's wind cleared them
    bool romPatched_ = false;                   // this module laid a pack map over the ROM (cleared with it)
    std::array<uint32_t, 0x200> paletteSource_{}; // DebugPaletteSources
    ReskinPatches reskin_; // the loaded area's (Options::areaReskin), or null
public:
    const ReskinPatches& DebugReskin() const { return reskin_; } // (the editor's canvas: its banked tiles)
private:
    ReskinPatches reskinBanks_; // the reskin whose pages are the PPU's pack banks (E9)
    bool reskinTagsSent_ = false; // UpdateReskinTags: tags are set and must be cleared
    const GfxPatchSet* skinPagesFor_ = nullptr; // the reskin whose sprite pages are built (E9 step 4)
    uint8_t skinObsel_ = 0xFF;                  // and the OBSEL they were built for
    std::vector<ForeignPlayer> profileReports_; // TakeProfileReports
    ForeignStart foreignStart_{};
    ForeignResult foreignResult_ = ForeignResult::None;
    void ForeignEnterLevel();                   // the guest's way in, in place of the title and the map
    // ForeignStart::startHere: the player and the camera placed at the start's
    // spot in the level's first load (LoadLevelScreen_CODE_208753), before
    // the loader (`beforeLoader`: the camera's screen, which picks an
    // alternate-area group) and before the first screen's columns; the
    // first frame then keeps his X (LevelEngine::keepStartX).
    void StartHere(bool beforeLoader);
    bool startHerePending_ = false;
    bool startHereFirstFrame_ = false;
    // As a guest: the level ended this way. Parks the fiber: the game does no
    // more of its own, and Cartridge ends the detour after this frame.
    void EndForeignLevel(ForeignResult result);
    std::optional<ForeignRequest> hostRequest_;  // TakeForeignRequest
    ForeignResult hostResult_ = ForeignResult::None;
    // CODE_208691, after the level's pick: a slot holding another game's
    // level plays it and returns where the level loop's end goes; nullopt
    // for SMB3's own levels.
    std::optional<Next> HostForeignLevel(bool battle);
    int RandoSlotBeingEntered(bool battle) const; // the level shuffle's slot for the panel entered (-1: none)
    int RandoPanelSlot(bool battle) const;        // the same, shuffle or not (the characters' slot)
    bool tintInLevel_ = false;                  // a level's frames run, until it is left
    int deaths_ = 0;                            // TakeDeaths
    int deathLinkKills_ = 0;                    // TakeDeathLinkKills
    bool levelFrame_ = false;       // the level loop reached the player's frame this RunFrame
    bool deathLinkPending_ = false; // KillForDeathLink asked; the loop kills at its next clean frame
    bool deathLinkApplied_ = false; // ... and has
    uint16_t pauseItemPending_ = 0; // ApplyPauseItem asked (an inventory kind); the loop does it at its next clean frame
    bool pauseItemApplied_ = false; // ... and has
    bool PlayerUnderControl() const; // Randomizer.cpp: no death, exit, pause, freeze or animation under way
    bool DeathLinkCanKill();        // Randomizer.cpp
    void DoPauseItem();             // Randomizer.cpp: the level loop's half of ApplyPauseItem
    void RestockBoxItems();         // Randomizer.cpp (Options::restock)
    void SyncCountedBox();          // Inventory.cpp (Options::countedBox)
    void UnpackCountedBox();        // Inventory.cpp: the box turned off, the counts back into 28 slots
    void DrawCountedBoxNumbers();   // Inventory.cpp: the counts, while the box is open
    bool UseGuestBoxItem(uint8_t id); // Inventory.cpp: another game's item used (LevelEngine::BoxGuests)
    uint8_t ChestGuestItem(uint8_t chest); // Inventory.cpp: a chest's other-game item (BoxGuests::chestItem)
    uint8_t BoomBoomLock(uint32_t spriteList) const; // Randomizer.cpp: a list's Boom Boom lock number, 0 none
    // Archipelago's chest icon (Options::toadHouseApItems): the class of the
    // chest opened last, taken as it opens (once checked, the lookup says
    // None), and whether the engine drew its icon since ResetSpriteOAM.
    Randomizer::ItemClass apIconClass_ = Randomizer::ItemClass::None;
    bool apIconDrawn_ = false;
    static constexpr int kApIconBank = 63; // Soup::PPU::kGuestBankCount: no other GuGFX user takes it
    uint16_t checkPanel_ = 0;
    uint16_t chestPanel_ = 0;    // the panel entered, as the map named it (ChestGuestItem: a Toad house's chests)
    uint8_t checkMapSprite_ = 0; // a Hammer Bros battle: the Bro's map-sprite slot + 1
    uint16_t checkWhiteHouse_ = 0;    // a white Toad house: the panel of the level that earned it
    uint16_t whiteHouseEarnedBy_ = 0; // the last level cleared with its $D4 controller set to the house
    uint32_t pickupAreaData_ = 0;     // the level data the loaded area came from (LoadLevelScreen_CODE_208753)
    void ReportPickupHits(const std::vector<uint32_t>& hits);
    void CheckEnterLevel(bool battle);               // CODE_2086FB, before RandoPickLevel
    void CheckLeaveLevel();                          // CODE_208F7C
    bool RandoPanelLocked(bool battle) const;        // Options::slotAccess, at CODE_2086FB
    void RandoRaiseWhiteHouse();                     // the map loaded (CODE_2080E5): an earned white house
    static bool ToadHouseChestClosed(void* context, int chest); // LevelEngine::ToadHouse::chestClosed
    uint32_t debugForceLevel_ = 0, debugForceSprites_ = 0;
    // The randomizer's level shuffle (Randomizer.cpp): while a shuffled level
    // plays, Global_CurrentWorld is the content's, and this is the slot's.
    struct RandoState {
        bool inContent = false;
        uint8_t slotWorld = 0;
        uint8_t slotLock = 0; // the slot's own Boom Boom's lock number (0: none)
    } rando_;
    // CODE_29BF84 has picked the panel's level: the slot's content instead.
    void RandoPickLevel(bool battle);
    // And then a content pack's level (Options::levelSource), in LevelEntry.cpp.
    void ApplyLevelSource();
    // The level is over (CODE_208F7C): the slot's world back.
    void RandoLeaveLevel();
    // The characters (R4 unit 6, Options::characterProfiles): at a level's
    // start (`slot`: RandoSlotBeingEntered's, taken before the pick) player
    // 1's power-up to his profile, and a slot Luigi plays when Mario plays
    // the map -- Luigi's looks (lookCharacter_) and his profile's power-up;
    // at its end, Luigi's to his profile and player 1's looks and power-up
    // back.
    void RandoCharacterAtLevelStart(int slot);
    void RandoCharacterAtLevelEnd();
    // The character the player looks like: lookCharacter_, or $0726's.
    uint8_t LookCharacter() const;
    int8_t lookCharacter_ = -1;     // port state: the level's looks, -1 for $0726's
    uint8_t playerPowerUpStash_ = 0; // port state: player 1's power-up while Luigi plays
    bool profileLoaded_ = false;      // port state: the session's player has his profile's power-up
    // The world the status bar names: the slot's.
    uint8_t RandoShownWorld() const;
    // The enemy shuffle, and GuGFX for its guests (Randomizer.cpp). An enemy
    // needs the sprite graphics of a level it appears in (its home graphics
    // settings, found by scanning every level); one away from them is drawn
    // from a guest bank holding a home setting's six sprite regions and
    // two sprite palette rows.
    struct RandoGuestGfx {
        bool homesBuilt = false;
        std::array<uint64_t, 256> homes{};    // sprite ID -> its graphics settings (bit n: setting n)
        std::array<uint8_t, 256> bankFor{};   // this sublevel: sprite ID -> its guest bank, 0 = VRAM
        std::array<uint8_t, 16> bankHome{};   // guest bank -> its home setting + 1 (0: unused)
        std::array<uint8_t, 128> tags{};      // this frame's OAM entries -> their guest bank
        std::array<uint8_t, 0x200> oamBefore{};
        bool live = false;                    // tags have been sent since the last clear
    } randoGfx_;
    // Archipelago's check colours on the giant ?-blocks (sprites): each OAM
    // entry a giant block's slot drew, with its check's item class (0: none),
    // from the last frame a sprite pass ran (GiantBlockSlotTint, sent as OBJ
    // tints by UpdateCheckTints).
    std::array<uint8_t, 128> giantTintClass_{};
    unsigned long long giantTintFrame_ = ~0ull;
    bool objTintsSent_ = false;
    void GiantBlockSlotTint(uint8_t slot); // Randomizer.cpp
    // BufferSpriteListData has copied the level's list: each entry's enemy
    // becomes its pick, and the guests' banks are decided.
    void RandoShuffleSpriteList();
    void RandoBuildHomes();
    uint8_t RandoGuestBankFor(uint8_t id, uint8_t setting);
    // The level engine's slot loop, around each normal (kind 0) or extended
    // (kind 1) sprite slot's routines: the OAM entries it wrote take its bank.
    static void EngineSlotHook(void* context, uint8_t kind, uint8_t slot, bool after);
    // At the OAM DMA: the tags, and the banks they name, to the PPU.
    void RandoSendGuestTags();
    // The OAM buffer was reset (ResetSpriteOAM): no entry is a guest's.
    void RandoClearGuestTags() { randoGfx_.tags.fill(0); }
    void RandoForgetGuestBanks();
    // Guest enemies (GuestHost.cpp): the list entries a guest takes (ID
    // offset in the list -> (game + 1) << 8 | its ID; 0: none), the scene
    // it is stepped against, and the hooks.
    Guest::Director* guestDirector_ = nullptr;
    bool guestCarrying_ = false; // a guest in Mario's hands (GuestHost.cpp: SMB3's grab of another game's enemy)
    std::array<uint16_t, 0x200> guestEntry_{};
    bool guestEntries_ = false;
    uint8_t GuestLevelTile(int x, int y) const;
    uint16_t GuestLevelTileAddress(int x, int y, uint16_t* flags = nullptr) const; // its cell in tile memory
    Guest::Tile GuestTileAt(int x, int y) const;
    int GuestSlopeAt(int x, int y) const; // HostView::slopeAt
    Guest::HostView GuestHostView() const;
    static bool EngineSpawnHook(void* context, uint16_t idOffset, bool vertical);
    void GuestFrame();   // the level loop, after the sprite passes
    void GuestShellHit(int x, int y); // a guest's kicked shell ran into a block
    void GuestPresent(); // with the OAM
    void GuestForget();  // a new list, or the level is over
    // A guest player (GuestPlayerHost.cpp, R6.3): port state, not WRAM.
    static bool EngineProxyHook(void* context, int point); // LevelEngine::ProxyHook, the point as an int
    Guest::PlayerEngine* GuestPlayerAcquire();
    Guest::Tile GuestPlayerTileAt(int x, int y) const;
    Guest::Surface GuestPlayerSurfaceAt(int x, int y) const; // (R6.5: ice and conveyors)
    Guest::PlayerHostView GuestPlayerView() const;
    void GuestPlayerFrame();      // the level loop, before CODE_23BFA7
    bool GuestPlayerStep();       // ProxyPoint::Step
    void GuestPlayerAfterScroll();
    void GuestPlayerBeforeDraw();
    void GuestPlayerAfterDraw();
    void GuestPlayerAfterFrame(); // the level loop, after CODE_23BFA7
    void GuestPlayerHide();
    void GuestPlayerSounds(const Guest::PlayerState& s);
    bool GuestPlayerHurt();         // ProxyPoint::Hurt
    void GuestPlayerLevelHits();    // his coins and bumps, through CODE_23D4C9
    void GuestPlayerAfterSprites(); // the level loop, after the sprite passes
    void GuestPlayerAttacks();      // his fireballs against SMB3's enemies
    bool GuestPlayerStandsOn();     // ProxyPoint::StandOn: SMB2's characters ride it
    void GuestPlayerRideStep();     // after the sprite passes: on top of what he rides, or off it
    int guestRideSlot_ = -1, guestRideX_ = 0;
    // SMB2's characters lift what they stand on and throw it (R6.3): the
    // slot he holds, and the one he threw with its flight (1/16 pixels).
    bool GuestPlayerUntouchable();  // ProxyPoint::Untouchable: SMB3's contact skips those two
    void GuestPlayerHold();         // the held one into his hands
    void GuestPlayerCarry();        // after the sprite passes: held, or thrown when he lets go
    void GuestPlayerThrownStep();   // after the sprite passes: its flight and what it hits
    void GuestKnockOver(uint8_t slot, uint8_t by); // CODE_27A615 on `slot`, with `by`'s box
    int guestCarrySlot_ = -1;
    int guestThrownSlot_ = -1, guestThrownX_ = 0, guestThrownY_ = 0, guestThrownSpeed_ = 0, guestThrownYSpeed_ = 0;
    struct GuestPlayerHits {
        std::vector<Guest::Cell> coins, bumped;
    } guestPlayerHits_;
    uint8_t guestPlayerYSpeed_ = 0;
    bool guestPlayerAirborne_ = false;
    std::array<uint8_t, 10> guestProbeSaved_{}; // the proxy's fields around SMB3's probe pass
    Guest::PlayerEngine* guestPlayer_ = nullptr;
    // Who is the guest player now (R6.4): Options::guestPlayer ("always play
    // as"), else this level's slot's (Options::slotGuests, or a detour's
    // ForeignPlayer::guest), else nobody (-1).
    int8_t GuestPlayerWho() const { return options_.guestPlayer >= 0 ? options_.guestPlayer : slotGuest_; }
    int8_t slotGuest_ = -1, guestPlayerBegunAs_ = -1;
    bool guestPlayerBegun_ = false, guestPlayerStepped_ = false, guestPlayerStar_ = false;
    uint8_t guestPlayerReported_ = 0, guestPadHi_ = 0, guestPadLo_ = 0, guestPlayerOamFirst_ = 0xFF;
    int guestPlayerX_ = 0, guestPlayerY_ = 0, guestPlayerFeet_ = 0, guestPlaceX_ = 0;
    bool guestPlayerAtStart_ = false; // the level's first frame ($B9 still 0): he is put at SMB3's start
    std::array<uint8_t, 0x200> guestOamBefore_{};
    std::vector<Guest::PlayerReport> guestPlayerReports_;
    uint8_t debugForceTileset_ = 0;
    std::string debugStopName_;
    std::set<std::string> stubsHit_;
};

} // namespace Games::SMB3
