#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "Games/Guest/Guest.h"
#include "Games/Guest/Player.h"
#include "Games/Common/Foreign.h"
#include "Games/Common/LevelSource.h"
#include "Games/Common/PauseItems.h"
#include "Randomizer/CheckTints.h"
#include "Randomizer/Checks.h"
#include "Games/Common/WramView.h"

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
} // namespace Soup

namespace Games::SMBLL {

// The WRAM views (Games/Common/WramView.h) the RAM variables are declared as.
using Common::Le16;
using Common::Le24;
using Common::WramArray;

enum class Layer2Handler : uint8_t; // Layer2.cpp: the CODE_0F8000 object handlers

// Super Mario Bros.: The Lost Levels as it runs inside Super Mario
// All-Stars, hand-translated from SMBLL/Routine_Macros_SMBLL.asm in the
// disassembly checkout. Launched by the SMAS shell's GameMode08 with
// RAM_SMAS_Global_CurrentGameX2 = 4 and returned from via
// SMAS_ResetToSMASTitleScreen -- see Games::SMAS::Cartridge.
//
// **Status: M0 and M1 complete (2026-09-22); M1's Mesen gate still to
// run.** The boot path, the main loop's frame bookkeeping, the VBlank
// routine and the IRQ handler are translated and audited line-by-line
// against the disassembly (2026-09-21, one bug found -- see
// PollJoypadInputs). M1 added GameModes.cpp (the mode dispatcher, the
// title-screen state machine, the sixteen loader sub-states),
// LevelLoad.cpp (the column pipeline and both object dispatch tables),
// Layer2.cpp (the background interpreter and the BG2 column producer),
// LevelGraphics.cpp (the tileset uploads, the sky gradient, the
// tile-behaviour map, the level music and the preview screen) and
// LevelText.cpp (the Layer 3 cloud columns, the water surface and the
// game-over image). So the title screen, the level preview and a level's
// first screen all draw. Everything still stubbed `TODO M<n>` belongs to
// a later milestone. See docs/SMBLL_PORT_PLAN.md.
//
// Why this is its own module rather than a parameter on Games::SMB1:
// SMBLL is a modified *copy* of SMB1's engine in the cartridge, not a
// variant of it -- banks $0D-$0F plus an ending in $00C000-$00E5C4, about
// 23,200 instructions against SMB1's 22,800. 83% of those instructions are
// verbatim identical to a line already translated in Source/Games/SMB1,
// and `Tools/SmbllAlign/align.py` says which, so each file here is its
// SMB1 counterpart copied and edited against that report. Keeping the two
// modules separate is what lets each stay byte-exact against Mesen on its
// own, and keeps every routine answering to one place in the disassembly.
//
// Translation rules, the same as Games::SMB1::Game's:
// - SMBLL is INSIDE SMAS, so every `if ...(!ROM_SMBLL_U|!ROM_SMBLL_E|
//   !ROM_SMBLL_J)` takes its `== $00` arm: no standalone reset prologue,
//   no own SPC upload, no own splash/file/world select. USA is the `else`
//   of the PAL (`ROM_SMASW_E|ROM_SMAS_E|ROM_SMBLL_E`) ifdefs -- but watch
//   the ones testing `!ROM_SMAS_U`, which point the opposite way.
// - SMBLL's WRAM layout is SMB1's (see Constants.h), so the members here
//   keep SMB1's names.
// - Seven SMB1 bank-$04 routines are called from SMBLL's code at 11
//   sites, every one annotated "Call to SMB1 function" in the
//   disassembly. They are duplicated into this module rather than called
//   on Games::SMB1::Game, because several act on per-game state that this
//   port keeps in members: on hardware the JSL runs against the one WRAM
//   the one running game owns, and only one game runs at a time.
class Game {
public:
    Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);
    ~Game(); // takes its reskin off the ROM (Options::areaReskin)
    // Not in the cartridge (the editor's reskins, docs/EDITOR_PLAN.md E6):
    // the ROM address each byte of the palette mirror was last copied from
    // by the level's palette load, 0 for one that was not.
    const std::array<uint32_t, 0x200>& DebugPaletteSources() const { return paletteSource_; }

    // SMBLL_InitAndMainLoop_Main -> SMASSMBLLReset (line 4151), SMAS arm.
    void Init();
    // One iteration of the main loop (CODE_0D8062..CODE_0D8186) followed
    // by SMBLL_VBlankRoutine (line 4390).
    void RunFrame();
    // SMBLL_IRQRoutine (line 4669). Byte-identical to SMB1's.
    void HandleIRQ(Soup::Bus& bus);

    // Set by every `JML SMAS_ResetToSMASTitleScreen_Main` site; Cartridge
    // consumes it after the frame.
    bool TakeExitToShellRequest();
    // Not in the cartridge: the exit is Archipelago's access sending the game
    // back to game select (not the title). Taken once, with the exit.
    bool TakeExitToGameSelect() { return std::exchange(exitToGameSelect_, false); }

    // Not in the cartridge: levels from other games (Games/Common/Foreign.h,
    // plan §4.4). As a guest, after Init: straight into the level the save
    // buffer names (Boot::PrepareDetourLaunch put the content's world and
    // level there) -- the title's own RAM set-up, then its Start -- with no
    // title, no level shuffle of its own, and the first way out of the
    // level a result (Foreign.cpp).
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

    uint8_t GameMode() const { return gameMode_; }
    uint8_t CurrentState() const { return currentState_; }
    uint8_t FrameCounter() const { return frameCounter_; }
    uint8_t CurrentWorld() const { return currentWorld_; }
    uint8_t CurrentLevel() const { return currentLevel_; }
    uint8_t ScreenDisplayMirror() const { return screenDisplayRegisterMirror_; }

    // A name for `size` bytes of WRAM at `address`, for the debug panel:
    // one per view below, generated by Tools/SmbllAlign/wram_names.py.
    struct RamVar {
        uint16_t address;
        uint16_t size;
        const char* name;
    };
    static const std::vector<RamVar>& RamMap();
    // Reads a byte of WRAM, the way a memory dump would show it.
    uint8_t DebugPeekRam(uint16_t address) const;
    void DebugPokeRam(uint16_t address, uint8_t value);
    // Debug: as SMB1's -- power-up 0 small, 1 super, 2 fire, with the size
    // and the palette rebuilt the way CODE_0FDEFE's debug keys do it.
    void DebugSetPowerUp(uint8_t powerUp);
    // The guest player (R6) this level shows in its player's place, or null.
    Guest::PlayerEngine* DebugGuestPlayer() const { return guestPlayer_; }

    // The check catalogue's pickup scanner (Guest/SmbPickups.inc, used by
    // Tools/RandomizerCheck --scan-pickups): enter `area` as a pipe would,
    // with the world, level (the area-table index), level shown and hard
    // mode the level that reaches it has; then the column pipeline's next
    // column and its slot in the two-screen ring.
    void DebugEnterArea(uint8_t area, uint8_t world, uint8_t level, uint8_t display, bool hard);
    // A metatile as the player's collision takes it (Guest/SmbPlayerHost.inc),
    // for the schematics (RandomizerCheck --smb1-/--smbll-schematics) too.
    static Guest::Tile PlayerTileKind(uint8_t tile, bool water);
    // As SMB1's: scroll one metatile right and run the column pipeline.
    void DebugScrollOneMetatile();
    uint16_t DebugPipelineColumn() const;
    uint8_t DebugPipelineRingSlot() const;
    // The area and variant pickups are keyed on now (ReportPickup), for the check tints' harness.
    uint8_t DebugPickupArea() const { return static_cast<uint8_t>(pickupArea_ & 0x7F); }
    bool DebugPickupVariant() const { return pickupVariant_; }

    // Opt-in changes from the cartridge's behaviour, as SMB1's Options:
    // every field defaults to the faithful behaviour, the app sets them
    // before each frame, and the game never reads a setting itself.
    struct Options {
        // As SMB1's: big Mario falls straight away after breaking a brick.
        bool nesBrickBounce = false;
        // The counted item box (docs/ITEM_BOX_PLAN.md): a Starman used from
        // this game's slot in another game's box waits for its next level,
        // which starts with star power; TakeStartEffectsUsed says it was taken.
        bool pendingStar = false;
        // As SMB1's: a hit on fire Mario only takes the flower.
        bool forgivingDamage = false;
        // The randomizer (docs/RANDOMIZER_PLAN.md, Randomizer.cpp). The level
        // shuffle: 52 entries, slot world * 4 + level -> the level played
        // there (worlds 1-8, 9, A-D as 0-12). Empty: every slot plays its own.
        std::vector<uint16_t> levelMap;
        // Which worlds the run plays (Randomizer::LostLevelsWorlds): 0 worlds
        // 1-8, the 8-4 ending ending the game as D-4's does; 1 and 2 world 9
        // always open (a warp no longer locks it away). -1: the cartridge's
        // own rules.
        int8_t worldsPlayed = -1;
        // The enemy shuffle: Record::enemyMap (Randomizer/Catalog.h). Empty:
        // every enemy spawns as itself.
        std::vector<uint16_t> enemyMap;
        // The check catalogue (Randomizer/Checks.h): keep each location
        // checked -- a level left by any exit but death -- for TakeChecks.
        bool reportChecks = false;
        // Archipelago's power-up items (docs/AP1_PLAN.md §10.7, §10.9), from
        // the file's unlocks. powerUpCap: the most a mushroom or flower found
        // in a level may make the player -- 0 small (it gives only its
        // points), 1 big, 2 fire; -1, the default, the cartridge's (no cap).
        // starTime: the Starman's $07AF, 0 for none (it gives only its
        // points); -1, the default, the cartridge's $23.
        int8_t powerUpCap = -1;
        int16_t starTime = -1;
        // Archipelago's access (docs/AP1_PLAN.md §10.1): per slot (world << 2
        // | level), whether the file may play it. A level about to load in a
        // slot that is not open -- the next one after a clear, a warp's --
        // sends the game back to game select instead, which offers only open
        // slots. Empty, the default: every slot.
        std::vector<bool> slotAccess;
        // Archipelago: what each location shows until it is checked
        // (Randomizer/CheckTints.h). Empty in the faithful path: no tints.
        Randomizer::ItemClassLookup itemClasses;
        // A randomized file's characters (R4 unit 6, plan §6).
        // `characterProfiles`: the playing character's power-up is his
        // profile's -- loaded at the session's first level and whenever he
        // changes, and reported (TakeProfileReports) when he hands over or the
        // game is left. `slotCharacters`: who plays each slot
        // (Randomizer::CharacterIndex, by the level shuffle's slot numbering;
        // empty: whoever plays now). `powerUps`: the profiles, by character.
        bool characterProfiles = false;
        std::vector<uint8_t> slotCharacters;
        std::array<uint8_t, 4> powerUps{};
        // "Always play as" (R6.4): the chosen character, whichever game's (a
        // Randomizer::Character), or -1. When he is this game's own, a level
        // from another game plays him as its guest player, and his power-up
        // goes there and back through his profile (Foreign.cpp).
        int8_t playAs = -1;
        // Guest players (R6, Games/Guest/Player.h, GuestPlayer.cpp): another
        // game's character plays this game's levels as himself -- a
        // Randomizer::Character, or -1 for SMB1's own player, as the
        // cartridge. `guestPlayerPowerUp`: his profile's, in his game's
        // numbering. R6.0: SMB3's Mario only.
        int8_t guestPlayer = -1;
        uint8_t guestPlayerPowerUp = 0;
        // The Mario randomizer from every game's cast (R6.4): each of this
        // game's own slots' guest player (a Character, or -1; empty: none),
        // and every character's profile power-up to begin one with.
        std::vector<int8_t> slotGuests;
        std::array<uint8_t, 10> guestPowerUps{};
        // A content pack's levels (docs/EDITOR_PLAN.md §2,
        // Games/Common/LevelSource.h): consulted by LoadLevelHeader for every
        // area, it may point the object and sprite streams elsewhere. Unset:
        // the cartridge's own tables.
        SmbLevelSource levelSource;
        // And the area a level slot starts in (ReadLevelIDByte), so a pack's
        // level can take a slot with its own area and type. Unset: the
        // cartridge's level-ID table.
        SmbLevelEntry levelEntry;
        // And the music it gives an area in place of its own song
        // (SetLevelMusic). Unset: the cartridge's.
        SmbAreaMusic areaMusic;
        // And the reskin it gives an area (docs/EDITOR_PLAN.md, E6): laid
        // over the ROM from LoadLevelHeader until the next area. Unset: none.
        SmbAreaReskin areaReskin;
        // And its campaign (docs/EDITOR_PLAN.md, E5 step 4; Campaign.cpp):
        // the worlds as the pack plays them. Unset: the cartridge's.
        SmbCampaignPtr campaign;
    };
    void SetOptions(const Options& options) { options_ = options; }
    // Where the current player is in Options::campaign (`in` false: not in
    // its worlds -- none, or an Add campaign's start in the cartridge's).
    struct CampaignPlaceInfo {
        bool in = false;
        uint8_t world = 0, level = 0;
    };
    CampaignPlaceInfo DebugCampaignPlace() const;
    // The locations checked since the last call (Options::reportChecks).
    std::vector<uint32_t> TakeChecks() { return std::exchange(checks_, {}); }
    // Not in the cartridge (AP2 2c, UI's character picker): whether a level
    // intro showed since the last take -- the level preview -- taken once a
    // frame.
    bool TakeLevelIntro() { return std::exchange(levelIntro_, false); }
    // The counted box's start effects taken since the last call (their
    // Randomizer::InventoryPendingKind): Options::pendingStar.
    std::vector<uint16_t> TakeStartEffectsUsed() { return std::exchange(startEffectsUsed_, {}); }
    // Not in the cartridge: an Archipelago item that acts once
    // (Randomizer/Items.h, docs/AP1_PLAN.md §6) -- a 1-up -- done at a
    // clean point (the player in control in a level). False: not now, ask again next frame. (A
    // power-up tier never comes here: it only unlocks, as a cap.)
    bool ApplyArchipelagoItem(uint32_t item);
    // Not in the cartridge: DeathLink (docs/AP1_PLAN.md §7). The lives this
    // game took since the last call -- its own deaths, and a detour's it
    // hosted (the guest's level takes none) -- and the kills KillForDeathLink
    // carried out, which Cartridge keeps from being sent back out.
    int TakeDeaths() { return std::exchange(deaths_, 0); }
    int TakeDeathLinkKills() { return std::exchange(deathLinkKills_, 0); }
    // Another slot's death: the player dies now, as a run-out timer kills
    // him, if he is in control in a level outside a coin heaven (where a fall
    // leaves the area and costs no life). False: not now, ask again.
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
    // The characters' power-ups to keep in their profiles since the last call
    // (Options::characterProfiles).
    std::vector<ForeignPlayer> TakeProfileReports() { return std::exchange(profileReports_, {}); }
    // A guest player's power-ups for his profile since the last call
    // (Options::guestPlayer): each change.
    std::vector<Guest::PlayerReport> TakeGuestPlayerReports() { return std::exchange(guestPlayerReports_, {}); }
    // After each frame (Cartridge): tint the tilemap entries of the checks on
    // screen by their item class (Options::itemClasses; Randomizer/CheckTints.h).
    void UpdateCheckTints();
    // Not in the cartridge: a pack reskin's banked metatiles on screen,
    // tagged with its pages (docs/EDITOR_PLAN.md, E9).
    void UpdateReskinTags();
    // The graphics the game uploads only at boot -- the FG global tiles at
    // VRAM $1000, the sprite global tiles at $6000, Layer 3 at $5000 --
    // copied again from the ROM as the area's reskin has it, when that
    // reskin changes (ApplyLevelSource). Not in the cartridge: with no pack
    // the reskin never changes.
    void ReskinBootGraphics();
    // And its skinned sprites' OAM entries (E9 step 4): bracketing each
    // sprite slot, and sent with the OAM.
    void SkinBeginSpriteFrame();
    void SkinBeforeSlot();
    void SkinAfterSlot(uint8_t slot);
    void SkinSendTags();

    // --- Guest mode (Games/Guest/Guest.h, Games/Guest/SmbGuest.inc) ---
    // This game's enemies in another game's level: a second Game on its own
    // Bus runs only its sprite slots, against the scene the host describes
    // each frame. The cartridge's own run never calls these.
    void GuestInitialize();
    void GuestGraphics(std::vector<uint8_t>& vram, std::vector<uint8_t>& objColors);
    int GuestSpawn(uint8_t id, int x, int y, const Guest::HostView& view); // the slot, or -1
    void GuestStep(const Guest::HostView& view, Guest::Events& events);
    void GuestDraw(std::vector<Soup::PPU::GuestObj>& out, uint8_t bank) const;
    void GuestHazards(std::vector<Guest::Attack>& out) const; // kicked shells, host world pixels
    bool GuestHolding() const { return guestMode_ && guestCarrySlot_ >= 0; } // a shell in the host player's hands
    void GuestHeldShell(const Guest::HostView& view, Guest::Events& events); // (SmbGuest.inc)
    void GuestHeldShellHits();
    void GuestFollowSlopes(const Guest::HostView& view, int bandTop); // the host's slopes (HostView::slopeAt)
    bool GuestSlotLive(uint8_t slot) const;
    int GuestSlotX(uint8_t slot) const; // world X
    void GuestClear();

    // --- Guest player engine (Games/Guest/SmbPlayerGuest.inc, R6.3) ---
    // This game's Mario or Luigi playing another game's level: a second Game
    // on its own Bus runs only its player, against the band of terrain the
    // host describes each frame. The cartridge's own run never calls these.
    void GuestPlayerEngineInit(uint8_t character);
    void GuestPlayerEngineBegin(uint8_t powerUp, uint8_t frameCounter);
    void GuestPlayerEnginePlace(int x, int y, bool facingRight, const Guest::PlayerHostView& view,
                                Guest::PlayerEngine::PlaceStyle style);
    void GuestPlayerEngineStep(const Guest::PlayerHostView& view);
    bool GuestPlayerEngineHurt();
    void GuestPlayerEngineBounce();
    void GuestPlayerEngineGive(Guest::Item item);
    void GuestPlayerEngineAttackUsed(int id);
    void GuestPlayerEngineSpring(bool tall);
    void GuestPlayerEngineRide(int x, int y);
    void GuestPlayerEngineHitCeiling();
    void GuestPlayerEnginePushX(int x, bool stop);
    void GuestPlayerEngineFollowCamera(const Guest::PlayerHostView& view);
    void GuestPlayerEngineSetPowerUp(uint8_t powerUp);
    Guest::PlayerState GuestPlayerEngineState();
    uint8_t GuestPlayerEnginePowerUp() const { return playerCurrentPowerUp_; }
    void GuestPlayerEnginePose(uint8_t* vram, uint8_t* objColors); // the pose upload and the sprite colours
    void GuestPlayerEngineObjs(std::vector<Soup::PPU::GuestObj>& out, uint8_t bank) const;
    bool GuestPlayerEngineSelfCheck(); // each terrain kind's metatile reads back as that kind
    uint8_t GuestPlayerEnginePeek(uint32_t address) const;

    // --- Guest enemies in this game's levels (Games/Guest/SmbHost.inc) ---
    // The Director that runs other games' enemies here. Cartridge sets it;
    // only an enemy shuffle with "enemies from all games" ever uses it.
    void SetGuestDirector(Guest::Director* director);
    // Debug: a guest `game`/`id` at world (x, y) -- the top-left of the cell
    // it stands in -- as if a list entry had named it.
    bool DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y);
    // For the checks: every sound the guests handed this host, in order.
    const std::vector<uint8_t>& DebugGuestSounds() const { return debugGuestSounds_; }
    // Debug, for a harness: The Lost Levels' own sprite `id` in `slot` at world (x, y)
    // (Y high byte 1), as SpawnFromSpriteList fills a slot, then its init.
    void DebugSpawnSprite(uint8_t slot, uint8_t id, int x, int y);
    // Debug: the player collects a power-up of $020C type `type` (0/1 a
    // mushroom or flower, 2 a star), as CollectPowerup does from slot `slot`.
    void DebugCollectPowerup(uint8_t slot, uint8_t type);
    // The --toad probe mode (as SMB1's): stage Toad's scene, then step it.
    void DebugStageToadScene(uint8_t world);
    void DebugStepToadScene(uint8_t frame);
    // The --replay probe mode: the VBlank routine on its own, for the NMI
    // that follows the pass a console snapshot was taken after.
    void DebugRunVBlank() { VBlankRoutine(); }
    // Not in the cartridge: the editor's area checks (Packs/SmbArea.h, E5).
    // Each object the decoder claims a slot for (its offset in the stream past
    // the header, the page $072A and column $0726 it is placed at) and each
    // sprite entry the parser positions (its offset in the list, the page
    // and column it spawns at). Unset, nothing is called.
    using DebugPlacementHook = std::function<void(uint16_t offset, uint8_t page, uint8_t column)>;
    // The sprite-list parser on its own (the sprite engine without the
    // player): slot 0 emptied before each try, until the list waits for the
    // camera or ends.
    void DebugParseSpriteList();
    void SetDebugPlacementHooks(DebugPlacementHook objects, DebugPlacementHook sprites) {
        debugObjectHook_ = std::move(objects);
        debugSpriteHook_ = std::move(sprites);
    }

private:
    bool exitToGameSelect_ = false; // TakeExitToGameSelect
    // --- RAM by address (RamMap.cpp): every RAM variable is a view onto
    // bus WRAM (Games/Common/WramView.h), so these are bus accesses ---
    uint8_t ReadRam(uint16_t address) const;
    void WriteRam(uint16_t address, uint8_t value);
    // One slot of a parallel player+sprite table (Constants.h's kTbl*),
    // by address -- exactly SMB1's pair.
    uint8_t SlotRead(uint16_t base, uint8_t slot) const { return ReadRam(static_cast<uint16_t>(base + slot)); }
    void SlotWrite(uint16_t base, uint8_t slot, uint8_t value) { WriteRam(static_cast<uint16_t>(base + slot), value); }
    // Clears WRAM [begin, end] (inclusive), within $0000-$1FFF.
    void WipeWRAM(uint16_t begin, uint16_t end);

    // -- boot ---------------------------------------------------------------
    void InitializeGameState();       // CODE_0E8000 (line 22710)
    void ClearLayer3Tilemap();        // CODE_0480AE, duplicated from SMB1
    void HideAllSprites();            // CODE_0D841C (identical to SMB1's CODE_0385F3)
    void HideAllSpritesUnconditionally();

    // -- per-frame ----------------------------------------------------------
    void PollJoypadInputs();          // CODE_0D96A8
    void AdvanceRNG();                // the ROR chain at CODE_0D807E
    void WriteSoundRequestsToAPU();   // CODE_048163, duplicated from SMB1
    void DecrementTimers();           // CODE_0D8114's timer block
    void ResetSpriteOAM();            // CODE_0D83EC
    void CompressOAMTileSizeBuffer(); // SMBLL_CompressOAMTileSizeBuffer_Main
    void VBlankRoutine();             // SMBLL_VBlankRoutine_Main (line 4390)
    void UploadStripeImage(uint32_t pointer); // CODE_0D977C
    void UploadOAMAndGraphics();      // CODE_0D96DD
    // DATA_0FF391/DATA_0FF3B3, the $22-entry pointer table the VBlank
    // indexes. SMB1's equivalent has 19 entries and lives in bank $03.
    uint16_t StripeImagePointer(uint8_t index) const;

    // -- game modes and the title screen (GameModes.cpp, M1) ----------------
    void ProcessGameMode();                  // CODE_0D83D8, identical to SMB1's
    void GameMode00_TitleScreen();           // CODE_0D84B6, identical
    void TitleScreen_State00_Initialize();   // CODE_0D9D11
    void TitleScreen_State02_StartTitleMusic(); // CODE_0D9E3F
    void TitleScreen_State03_Menu();         // CODE_0D84DD
    void TitleScreen_StartGame();            // CODE_0D85FE
    void TitleScreen_ResetTopScore();        // CODE_0D8524
    void TitleScreen_RestartTitle();         // CODE_0D85EC
    void MenuCursorStep();                   // CODE_0D858F
    void RunTitleScreenEngine();             // CODE_0D85D2's tail
    void SetCurrentWorld(uint8_t world);     // CODE_0D8663
    uint8_t SplitByTens(uint8_t value);      // CODE_0D8657, identical
    void ClearRAMPages(uint8_t upTo);        // CODE_0FF784 -- bounds page 7 only
    uint8_t ComputeRightEdgeScreen();        // CODE_0DAD3E, identical
    void Level_State00_InitializeLevelPreview(); // CODE_0D9D90
    void Level_State02_EnterLevel();         // CODE_0D9E5A -- turns the wind off
    void Level_State03_Gameplay();
    void FadeStep();                         // CODE_0DC089
    void LevelLoader();                      // CODE_0D89BD -> DATA_0D89C5
    uint8_t ReadLevelIDByte();               // CODE_0EC374
    void LoadLevelID();                      // CODE_0EC34C

    // --- The randomizer (Randomizer.cpp) ---
    // Not in the cartridge. As SMB1's: while a level plays the counters hold
    // the content's coordinates, and hard mode ($07FB/$076A) is the
    // content's too -- on for A-D, off otherwise -- so it plays as at home.
    // The slot and the run's own flags come back at each exit.
    struct RandoSlot {
        bool inContent = false;
        uint8_t world = 0;
        uint8_t display = 0;
        uint8_t runHardMode = 0;  // $07FB and $076A while the content's are in
        uint8_t runHardEnemies = 0;
    };
    bool RandoLevelShuffleOn() const;
    bool RandoEnterSlot();
    // Options::slotAccess: the counters name a slot the file may not play
    // (not while they hold a content's coordinates: a death replays it).
    bool RandoSlotLocked() const;
    void RandoLeaveToSlot(int player);
    // The check catalogue: the level the counters name (the content's, in a
    // shuffled level) was left by the flagpole, the axe or a warp pipe.
    void ReportLevelClear();
    // The warp: its world is a slot. Drops the content without touching the
    // counters the warp has just written.
    void RandoAbandonContent();
    uint8_t RandoShownWorld(int player) const;
    uint8_t RandoShownLevel(int player) const;
    void RandoSlotCountersForSave();
    void RandoRestoreAfterSave();
    uint8_t RandoFirstArea(uint8_t world, uint8_t display) const;
    uint8_t RandoMainArea(uint8_t world, uint8_t display) const;

    // --- A content pack's campaign (Campaign.cpp; SMB1's is the model) ---
    struct CampaignSlot {
        bool in = false;        // in the campaign's worlds
        bool inContent = false; // the counters hold the place's content
        uint8_t world = 0, level = 0;
    };
    bool CampaignOn() const;
    int16_t QueryPackLevel() const; // the level sources' `packLevel`
    void CampaignNext(CampaignSlot& slot) const;
    void CampaignHardMode(const CampaignSlot& slot); // $07FB/$076A for the place's content
    bool CampaignEnter();
    std::optional<bool> CampaignFlagpole();
    void CampaignAtAxe();
    bool CampaignCutsceneFinish();
    bool CampaignAfterLastCastle(); // the ending's menu after D-4: an Add campaign's start
    bool CampaignWarp(uint8_t world);
    void CampaignGameOver();
    void CampaignStart();
    std::array<uint8_t, 2> CampaignPlace(const CampaignSlot& slot) const;
    void CampaignSaveStart();
    void CampaignSaveEnd();
    // Options::worldsPlayed.
    bool RandoWorld9AlwaysOpen() const { return options_.worldsPlayed == 1 || options_.worldsPlayed == 2; }
    bool RandoEndsAfterWorld8() const { return options_.worldsPlayed == 0; }
    void LoadLevelHeader();                  // CODE_0EC3BD
    void ApplyLevelSource();                 // not in the cartridge: Options::levelSource
    uint8_t LoadWorldAToDOverworldLevelHack(uint8_t a); // SMBLL_LoadWorldAToDOverworldLevelHack ($0EC396)
    void SetGrowVineAtLevelEntranceFlag();   // CODE_0EC47E

    // -- the column pipeline and the object decoder (LevelLoad.cpp) --------
    void BufferLevelColumn();                   // CODE_0DA054 (line 8220): one of the 8 pipeline steps + the Layer 2/3 triggers
    void ColumnPipelineStep(uint8_t index);     // CODE_0DA0BF -> DATA_0DA0C4
    void AdvanceColumnPosition();               // CODE_0DA0D4
    void LayColumnFramework();                  // CODE_0DA165 (line 8354): scenery, decorations, ground, then the objects
    void DecodeObjectStream();                  // CODE_0DA316 (line 8610): the 5 object slots over the current column
    void SkipObject();                          // CODE_0DA3BF
    void ProcessObject(uint8_t slot);           // CODE_0DA3DD
    void DispatchExtendedObject(uint8_t index, uint8_t slot); // DATA_0DA513's **55** handlers ($00-$36)
    // Returns the row the run stopped on (X on the RTS), which
    // CODE_0DAACC needs and SMB1's counterpart never reads.
    uint8_t StoreColumnRun(uint8_t tile, uint8_t row, uint8_t count); // CODE_0DAA15: the "don't overwrite" filter
    bool ClaimObjectSlot(uint8_t slot, uint8_t size);   // CODE_0DAA4F: true = newly claimed (carry set)
    uint8_t ReadObjectHeader(uint8_t slot);             // CODE_0DAA5B: row -> $07, returns the size nibble
    bool ReadObjectHeaderAndClaimSlot(uint8_t slot, uint8_t& size); // CODE_0DAA4C
    uint8_t ObjectXPositionInScreen() const;    // CODE_0DAA79
    uint8_t ObjectYPosition() const;            // CODE_0DAA81
    uint16_t Map16BufferOffset(uint8_t column) const; // CODE_0DAA8F: $06A0 -> offset into $0500
    void CopyColumnToMap16Buffer(uint16_t offset);    // CODE_0DA2E6
    bool FindFreeSpriteSlotFromStart(uint8_t& slot); // CODE_0DA7F1 (slot = 8 when none)
    bool FindFreeSpriteSlotFromEnd(uint8_t& slot);   // CODE_0DA7FE
    void RemoveSpritesOfID(uint8_t id);         // CODE_0DA61A
    void InitializePiranhaPlant(uint8_t slot);  // CODE_0DCA79
    void ClearLevelDataForEnding();             // CODE_0E82EE
    void ConvertColumnToTiles();                // CODE_0D8EF0 (line 6369): one 8px half-column -> the $1A02 stripe
    void BufferWaterSurfaceStripe();            // CODE_0E87FF
    void LoadAlternateObject(uint16_t index, uint8_t slot); // CODE_0E88C0 -> DATA_0E88EE's 64 handlers
    uint8_t ReadAlternateObjectHeader(uint8_t slot);   // CODE_0E8D11
    uint8_t AlternateObjectPipeWithSprite(uint8_t row, uint8_t slot);  // CODE_0DAACC
    uint8_t ReadLevelData(uint16_t index) const;       // LDA [$FA],y
    uint16_t ObjectSlotIndex(uint8_t slot) const;      // $1305,x (word per slot)
    void SetObjectSlotIndex(uint8_t slot, uint16_t index);
    uint8_t ColumnTile(uint8_t row) const;             // $06A1,x (reads past row 12 return 0)
    void SetColumnTile(uint8_t row, uint8_t tile);     // $06A1,x (writes past row 12 are dropped)

    // -- leaves later milestones fill in ------------------------------------
    void LevelTileAnimations();       // CODE_0FF000 (LevelGraphics.cpp)
    void CheckForPauseButton();       // CODE_0FD94F (Pause.cpp)
    void UpdateTopScore();            // CODE_0D98F2 (GameModes.cpp)
    void CheckIfBowserTouchedLava();  // CODE_0FE26D, which ends in the palette engine
    void HandlePaletteAnimations();   // CODE_0FED86 (LevelGraphics.cpp)
    void QuestionBlockPaletteAnimation(); // CODE_0FEE0D
    void BonusRoomPaletteAnimation(); // CODE_0FEE44
    void CavePaletteAnimation();      // CODE_0FEE71
    void ThunderEffect();             // CODE_0FEF53
    void ProcessPauseMenu();          // CODE_0FDA33 (Pause.cpp)
    // Pause.cpp's own (M4 Unit 2).
    void OpenPauseMenu();                   // CODE_0FDA18
    void InitializePauseWindow();           // CODE_0FDA4C
    void QueuePauseMenuGraphics();          // CODE_0FD9BB
    void QueueSpriteGraphicsRestore();      // CODE_0FD9DA
    void FillWindowTable();                 // CODE_0FDE85
    void ArmWindowHDMA();                   // CODE_0FDE22
    void PauseMenu_State00_OpenWindow();    // CODE_0FDD00
    void PauseMenu_State01_Menu();          // CODE_0FDA6F
    void PauseMenu_State02_WaitToClose();   // CODE_0FDDFC
    void PauseMenu_State03_CloseWindow();   // CODE_0FDD6A
    void RewriteWindowSpan();
    bool PauseMenuIsTwoRow() const;
    void FinishPauseMenu();                 // CODE_0FDDCD
    void DrawPauseMenuLetters();            // CODE_0FDC34
    void DrawPauseMenuCursor();
    void StoreSaveByte(uint16_t& index, uint16_t& checksum, uint8_t value);
    void SaveGame();                        // SMBLL_SaveGame_Main ($0090AC)
    void StoreTopScoreToSRAM();             // CODE_0090E7
    void GameMode01_Level();          // CODE_0DAB70 -> DATA_0DAB78
    void GameMode02_Cutscene();       // CODE_0D8667 (Cutscene.cpp)
    void GameMode03_GameOverScreen(); // CODE_0D9FC6 (Cutscene.cpp)
    // Cutscene.cpp: the end-of-castle cutscene (M4 Unit 4).
    void CutsceneStateDispatch();                           // CODE_0D867C
    void PeachCutscene_State01_LoadPeachGraphics();         // CODE_0D876D
    void ToadCutscene_State01_LoadToadGraphics();           // CODE_0D8773
    void Cutscene_LatchWalkTarget();                        // CODE_0D877C
    void Cutscene_WalkRight();                              // CODE_0D878B
    void BumpCutsceneScrollFlag();
    uint8_t CutsceneScriptedInput();                        // CODE_00C3DA
    void QueueEndingGraphicsChunk();                        // CODE_00C555
    void StartEndingGraphicsUpload();                       // CODE_00C654
    void ToadCutscene_State03_WaitForToadToBreakOutOfBag(); // CODE_0D87FA
    void ToadCutscene_State04_SayFamousLine();              // CODE_0D8810
    void ToadCutscene_FinishSpeech();
    void PeachCutscene_State03_CheckIfPlayerIsSmall();      // CODE_0D86B9
    void SpawnMushroomDuringPeachCutscene();                // CODE_00C62D
    void PeachCutscene_State04_WaitForPlayerToFinishGrowing(); // CODE_0D86CD
    void PeachCutscene_State06_PreparePeachToStandUp();     // CODE_0D86F6
    void PeachCutscene_State07_PeachRunsTowardsPlayer();    // CODE_0D86FD
    void ProcessPeachMovement();                            // CODE_00C45F
    void PeachCutscene_State08_InitializeCloseupImage();    // CODE_0D870C
    void LoadEndingPaletteAndText();                        // CODE_00C060
    void BufferEndingText();                                // CODE_00C0C3
    void PeachCutscene_State09_ProcessCloseupImage();       // CODE_0D871D -> CODE_00C68B
    void DrawCloseupImage(uint8_t variant);
    uint16_t EmitCloseupTiles(uint16_t source, uint16_t y, bool offsetByCharacter);
    void DrawCutsceneHeart();
    void FixUpLuigiCloseupTiles();                          // CODE_00CA21
    void ScrollEndingLayer3();                              // CODE_00E543
    void EndingWaitForStart();                              // CODE_0E8171
    void BufferPushStartText();                             // CODE_00E574
    void Cutscene_AddTimerToScore();                        // CODE_0D8734
    void Cutscene_Finish();                                 // CODE_0D8857
    void AdvanceToNextWorld();                              // CODE_0D885C
    void SetUpCutsceneWindow();                             // CODE_0FD9F9
    void GrowCutsceneWindow();                              // CODE_0E81F6
    void EndingPauseMenuInitialize();                       // CODE_0E819D
    void EndingPauseMenuProcess();                          // CODE_0E81E3
    void GameOver_State00_InitializeRAM(); // CODE_0D9FD4
    void GameOver_State02_Process();  // CODE_0D9980
    void GameOver_Confirm();          // CODE_0D9A11
    void ClearTilemapsAfterFadeOut(); // CODE_048000, duplicated from SMB1
    void ClearOAMBuffer();            // CODE_0DC124
    void ResetAfterFadeOut();         // CODE_0DC14F
    void HideMosaicFadeSprites();     // CODE_0DC13D
    void ApplyControllerTypeRemap();  // CODE_0FD000 (Player.cpp)
    void Gameplay();                  // CODE_0DAB9D, the level engine (Player.cpp)
    // DATA_0D89C5's **sixteen** sub-states -- one more than SMB1's, with
    // CODE_0D9A4C inserted at $07. Named for SMBLL's own labels because
    // five of them have no SMB1 counterpart.
    void Loader00_Begin();           // CODE_0D89E5
    void Loader01_Palette();         // CODE_0D89EE
    void Loader07_PreviewStripe();   // CODE_0D9A4C (new)
    void Loader0A_ScreenSetup();     // CODE_0D8A0D
    void Loader0B_BackAreaColor();   // CODE_0D8A23
    void Loader0F_Finish();          // CODE_0D8BCB
    void Loader02_StatusBarText();   // CODE_0D8A32 (new) -- the LUIGI patch
    void Loader03_WorldNumber();     // CODE_0D8A56 (new)
    void BufferScoreStripeForCharacter(); // CODE_0DBB2D
    void BufferScoreStripe(uint8_t which); // CODE_0DBB30
    void BufferScoreDigits(uint8_t which); // CODE_0D983D, USA arm
    void BufferScoreDigitsEntry(uint8_t a); // CODE_0D9848
    void Loader04_PreviewText();     // CODE_0D8ABF (new)
    void Loader_Wait();              // CODE_0D8ED6, identical
    void LoaderAdvanceAfterWait();   // CODE_0D8EE7
    void InitializePreviewText(uint8_t which); // CODE_0D8B02
    void Loader0D_TitleLogo();       // CODE_0D8B9D (new)
    void Loader0E_TitleMenu();       // CODE_0D8BB3
    // These reach into LevelLoad/LevelGraphics/LevelText.
    void Loader06_LevelPreview();    // CODE_0D8AE0 -- skips to $09, not $08
    void Loader09_BufferColumns();   // CODE_0D8B6F
    void BufferStatusBarText(uint8_t which); // CODE_0D8DBF
    void BufferGameOverStripe(uint8_t which); // CODE_0D8EB3
    void BufferGameOverText();       // CODE_0E8D2E (LevelText.cpp)
    void BufferTitleScreenLogo();    // CODE_0FE893 (new)
    void SetLevelPalette();          // CODE_0E98C3
    bool SetLevelPaletteIfNotPending(); // CODE_0E98B8, identical
    void InitializeLevelScreen();    // CODE_0E9147
    void PrimeLayer2();              // CODE_0E90CB
    void BuildLevelPalette();        // CODE_0E91C1
    void ExpandTileBehaviorMap();    // CODE_0E9327, identical to SMB1's CODE_04973C
    void LoadLevelPreviewGraphics(); // CODE_0E8F43: the preview screen's image and palette
    void ClearTilemapsForPreview();  // CODE_0480EF, duplicated from SMB1
    uint8_t InitializeLevelIntroPosition(); // returns CODE_0DF999's Y // CODE_0DF999: $0E21/$0E22 and the parked scroll
    void BufferGameOverPaletteRows(uint32_t source, uint32_t& paletteOffset,
                                   uint32_t& sourceOffset); // CODE_0E930F
    void BufferGameOverCursor();     // CODE_0D99CA (new; M4's menu shares it)
    void DrawGameOverCursor();       // CODE_0D99D2, its tail
    void DrawLevelPreviewSprites();  // CODE_0DF85F
    void DrawPreviewSpriteRow(uint16_t parkFrom); // CODE_0DF883
    bool SetUpPreviewSprite(uint8_t slot, uint16_t entry); // CODE_0DF920
    void DrawHammerAbovePreviewBro(uint8_t slot); // CODE_0DFB4C
    void DrawLakituAboveSpinyInPreview(uint8_t slot); // CODE_0DFA2D
    void DrawFireworksInPreview(uint8_t slot);   // CODE_0DFA84
    uint16_t DrawPlayerTileRows(uint8_t tileIndex, uint16_t oamOffset); // CODE_0DFB94
    void WriteOAMTilePair(uint16_t oamOffset, uint8_t left, uint8_t right); // CODE_0DFF64
    // The three leaves the preview shares with the player and sprite
    // engines. They stay stubbed until their own milestones, exactly as
    // SMB1's M1 left its counterparts.
    void SetupPlayerGraphicsUpload();     // CODE_00C000 (bank $00), identical to SMB1's CODE_04D800
    void UploadSpriteGFX();               // CODE_00D52E (bank $00)
    void SetLevelMusic();            // CODE_0FD8F6 (the caller's LDA $5C is dead)
    void UpdateUnderwaterWaveTable();// CODE_0E834E, identical to SMB1's CODE_0488BF
    // --- the Layer 3 background (LevelText.cpp) ----------------------------
    // Pulled forward out of M4, as SMB1's M1 pulled its counterpart: the
    // title screen reaches BufferLayer3Tilemap every column build, and
    // without it BG3 keeps the boot fill and renders a checkerboard over
    // the whole screen.
    void BufferLayer3CloudRows();    // CODE_0E92D3's tail: 19 columns at once
    void BufferLayer3Tilemap();      // CODE_0E85DD: the pipeline's Layer 3 trigger
    void BufferLayer3TilemapBody();  // CODE_0E85E8, which CODE_0E85D8 enters
    void ComputeLayer3Column();      // CODE_0E8706: $F3/$F4 from the Layer 3 position + $120
    void Layer3ColumnVRAMAddress();  // CODE_0E8714: $F3 = page ($58/$5C), $F4 = $80 + column
    void BufferLayer3CloudTilemap(); // CODE_0E8616: two cloud columns into $7F2002
    void BufferAnimatedWaterSurfaceTiles(); // CODE_0E86B7
    // The two LevelGraphics leaves the Layer 2 interpreter's side
    // commands call. CODE_0F9156/CODE_0F917F reach the first through
    // SMB1's bank-$04 routine (one of the eighteen annotated call sites),
    // so it is duplicated in LevelGraphics.cpp like the other cross-game
    // calls; CODE_0F91BA/CODE_0F91C3 reach the second.
    void InitializeGradientHDMA(uint8_t index); // SMB1_InitializeGradientHDMA_Main, duplicated
    void UploadTilesetGraphics();               // CODE_0FF078
    void UploadTilesetGraphicsRt(uint8_t index); // CODE_0FF200: one tileset's DMA

    // --- the Layer 2 background (Layer2.cpp) -------------------------------
    void GenerateLayer2Map();                   // CODE_0F8000: command stream -> $7ED000 cells
    void SetAreaLayer2Variant();                // CODE_0E8F35: DATA_0E8E37[$DB] -> $0F26
    void Layer2SideCommand(uint16_t id);        // CODE_0F8FB5 -> DATA_0F8FC1
    void Layer2ModifyCaveBG();                  // CODE_0F8F1D
    void Layer2Object(Layer2Handler handler);   // the per-area handlers (DATA_0F810A tables)
    uint8_t L2TransformHillTile(uint8_t v, uint16_t x); // CODE_0F88E9
    template <typename NextRow, typename Transform>
    void L2WalkRuns(uint32_t table, uint16_t y, uint16_t x, NextRow onNextRow, Transform transform); // the $00/$FE/$FF run walker
    uint8_t L2Cell(int32_t offset) const;       // the $7ED000 cell map
    void SetL2Cell(int32_t offset, uint8_t value);
    void SetL2Cell16(int32_t offset, uint16_t value);
    static void L2NextCell(uint16_t& x);        // CODE_0F8A66: "next column, wrapping to the next screen"
    void L2FillColumnAllScreens(uint16_t x, uint16_t value, bool wide); // CODE_0F8F74
    void GenerateLayer2Map16();                 // CODE_0F91CF: cells -> $7E2000 tiles
    void ResetLayer2ColumnQueue();              // CODE_0E99E0: column pointers for the current position
    void BufferLayer2Column();                  // CODE_0E9970: the pipeline's trigger
    void EmitLayer2Columns();                   // CODE_0E9A06: 4/8 tile columns into the $7F0002 queue
    void CheckWhichControllersArePluggedIn(); // SMAS_CheckWhichControllersArePluggedIn, duplicated
    void LoadSaveBufferIntoPlayerRAM();       // CODE_0FD051 (GameModes.cpp)
    void CopyTopScoreFromSRAM();              // CODE_0FD085, which CODE_0FD051 falls into
    // --- the player's pose and OAM (PlayerGraphics.cpp, M2 Unit 3) ------
    void UploadPlayerPose();                  // CODE_0DF700
    uint8_t ComputePlayerPose();              // CODE_0DFBB8
    uint8_t SimplePose(uint8_t frame);        // CODE_0DFBF4
    uint8_t AnimatedPose(uint8_t frame, uint8_t frameCount); // CODE_0DFC35/CODE_0DFC29
    uint8_t ApplySizeToPose(uint8_t frame);   // CODE_0DFC57
    uint8_t PoseWithSubFrame(uint8_t subFrame, uint8_t index); // CODE_0DFC96
    uint8_t ComputeSizeChangePose();          // CODE_0DFC76
    void DrawPlayerTiles(uint8_t rows);       // CODE_0DFB6E: also writes $0755
    void DrawPlayerAndHideOffscreenTiles();   // CODE_0DF7BC..CODE_0DF858
    void CopyPlayerOAMForPipe();              // CODE_0DFCCC
    void RunSkidDustAnimation();              // CODE_0FE5A4
    uint8_t PlaceSkidDustPuff(uint8_t index); // CODE_0FE618
    // The four routines the title screen needs that have **no SMB1
    // counterpart at all** (align.py classes them `new`), so there is
    // nothing to copy and 6.3's checklist is the only defence:
    void UpdateTitleScreenMenuOptions();      // CODE_0FFB9A (new)
    void BufferTitleScreenMenuCursor();       // CODE_0FF368 (new)
    bool AdvanceAttractDemo();                // CODE_0FF760 (new), returns carry
    // CODE_0DAB80: a title-screen entry that jumps *into* the level
    // engine at CODE_0DAB9D, past CODE_0DAB99's `JSL CODE_0FD000`. The
    // fall-through matters -- entering at CODE_0DAB99 instead would run
    // the controller-type merge the title screen deliberately skips.
    void TitleScreenLevelEngineEntry();       // CODE_0DAB80 (Player.cpp)

    // --- the level engine and the player (Player.cpp, M2 Unit 1) ---------
    // SMB1's Player.cpp with SMBLL's deltas; the declarations follow
    // SMB1's Game.h, relabelled.
    void PlayerStateMachine();                  // CODE_0DAD50 -> DATA_0DAD57
    void PlayerState00_EnterLevelSetup();       // CODE_0D9ED1
    void PlayerState01_ClimbVine();             // CODE_0DAF29
    void PlayerState02_EndOfVineClimb();        // CODE_0DAF7A
    void PlayerState03_InPipe();                // CODE_0DAF4B
    void PlayerState04_GrabbedFlagpole();       // CODE_0DB05B
    void PlayerState05_LevelEndWalk();          // CODE_0DB07D
    void PlayerState06_ShowLevelIntro();        // CODE_0D9F7E
    void PlayerState07_EnterLevel();            // CODE_0DAD71
    void PlayerState08_Normal();                // CODE_0DAE1C
    void PlayerState09_Grow();                  // CODE_0DAFC2
    void PlayerState0A_Shrink();                // CODE_0DAFD4
    void PlayerState0B_Dead();                  // CODE_0DAFF8
    void PlayerState0C_SizeChangeTail();        // CODE_0DB00E
    void DriveControllerFromEngine(uint8_t buttons); // CODE_0DAE12
    void PlayerNormalBody();                    // CODE_0DAE1F: the shared tail of states 08/0A/0B
    void FinishSizeChange();                    // CODE_0DB002
    void TriggerScreenExit();                   // CODE_0DAF43
    void FadeOutAndRestartState();              // CODE_0DAF8F
    void AdvanceToNextLevel();                  // CODE_0DB0B0 (new): SMB1's CODE_03B35F + the 9-4 roll-over
    void WalkIntoPipe();                        // CODE_0DAFAD
    void MovePlayerY(uint8_t delta);            // CODE_0DAF72
    void RunPlayerPhysics();                    // CODE_0DB0E5
    void SetJumpAndGravityValues();             // CODE_0DB236
    void PlayerPhysics00_OnGround();            // CODE_0DB118
    void MovePlayerWithWind();                  // CODE_0DB125 (new)
    void PlayerPhysics01_Jumping();             // CODE_0DB13E
    void PlayerPhysics01_JumpBody();            // CODE_0DB15C: what both airborne handlers share
    void PlayerPhysics02_Falling();             // CODE_0DB135
    void PlayerPhysicsAirborneTail();           // CODE_0DB177
    void PlayerPhysics03_ClimbingVine();        // CODE_0DB197
    void UpdateSkidState();                     // CODE_0DB39D
    void AccelerateHorizontally(uint8_t held);  // CODE_0DB3D8
    uint8_t UpdateXPosition(uint8_t slot);      // CODE_0DBEA7/CODE_0DBEAD: returns the scroll amount
    void ApplyPlayerGravity();                  // CODE_0DBEF0
    void UpdateYPosition(uint8_t slot, uint8_t applyFriction, uint8_t accel, uint8_t friction, uint8_t maxSpeed); // CODE_0DBF7E
    void ScrollLevel();                         // CODE_0DAC76
    void ScrollScreenBy(uint8_t amount);        // CODE_0DACAA: ScrollLevel's second half
    void ClampPlayerToScreenEdges();    // CODE_0DAD07
    void TriggerColumnPipeline();               // CODE_0DAC52: the tail of CODE_0DAB9D
    void ComputeScreenPosition(uint8_t slot, uint8_t entry);  // CODE_0DFD6E
    void ComputeOffscreenFlags(uint8_t slot, uint8_t entry);  // CODE_0DFDF1
    uint8_t ComputeHorizontalOffscreenBits(uint8_t slot);     // CODE_0DFE34
    uint8_t ComputeVerticalOffscreenBits(uint8_t slot);       // CODE_0DFE78
    uint8_t RefineOffscreenIndex(uint8_t distance, uint8_t limit, uint8_t bias, uint8_t fallback,
                                 int y) const;                // CODE_0DFEAD
    void ComputeHitbox(uint8_t slot, uint8_t entry);          // CODE_0DE9A9
    void DecrementLevelTimer();                 // CODE_0DB58D
    void AddToScore(uint8_t digitOffset);       // CODE_0D98AA
    void GivePlayerCoin();                      // CODE_0DBAFF
    void AddScoreAndBufferStripe();             // CODE_0DBB27
    void GiveExtraLife();                       // CODE_048596, SMB1's, JSL'd from SMBLL
    void HurtOrKillPlayer();                    // CODE_0DDE8A
    void ApplyStarPowerPalette(uint8_t step);   // CODE_0DB018
    void SetPlayerColorMath();                  // CODE_0DB050
    bool SwapToOtherPlayer();                   // CODE_0DA026: true = carry set (no swap happened)
    void StartNextLevelAfterDeath();            // CODE_0DA009
    bool RunDebugMovement();                    // CODE_0FDEFE: true = carry set (run the physics)

    // --- the wind (Wind.cpp, M2 Unit 7; no SMB1 counterpart) -----------
    void TurnWindOn();                          // CODE_0FF32A, level object $34
    void TurnWindOff();                         // CODE_0FF34D, level object $35
    void WindPushPlayer();                      // CODE_0FF24F
    void WindUpdate();                          // CODE_0FF2A8: the twelve leaves

    // --- the end of a level (LevelEnd.cpp, M2 Unit 6) ------------------
    void ProcessFlagpole();                     // CODE_0DB6A1
    void DrawFlagSpriteTile(uint8_t slot);      // CODE_0FFC91
    bool LevelEndWalkStep();                    // CODE_0FD2CD: true = keep walking right
    void DarkenSpritePaletteStep();             // CODE_0FD354

    // --- blocks, bounce sprites and coins (Blocks.cpp, M2 Unit 5) --------
    void BumpBlock(uint8_t tile);               // CODE_0DBC49
    void SpawnBlockBounceSprite(uint8_t slot);  // CODE_0DBCE2
    bool FindBumpableBlockTile(uint8_t tile, uint8_t& index); // CODE_0DBD83
    void BumpItemBlock(uint8_t slot);           // CODE_0DBD01 -> DATA_0DBD33
    void CollectCoinAboveBumpedBlock(uint8_t slot); // CODE_0DBDB4
    void BreakBrick(uint8_t slot);              // CODE_0DBD8F
    void StartBrickShatter(uint8_t slot);       // CODE_0DBDDB
    void SpawnPowerupFromBlock(uint8_t slot);   // CODE_0DBB4C
    void InitializePowerupSprite();             // CODE_0DBB67
    void ProcessBouncedBlockSprite(uint8_t slot); // CODE_0DBE0F
    void ApplyBounceSpriteGravity(uint8_t slot);  // CODE_0DBF46
    void ComputeBounceSpritePositions(uint8_t slot); // CODE_0DFD56
    void RevertBouncedBlocks();                 // CODE_0DBE77
    void DrawBumpedBlockSprite(uint8_t slot);   // CODE_0DF348
    void DrawBrickShatterSprites(uint8_t slot); // CODE_0DF39C
    void ProcessCoinAndHammerSprites();         // CODE_0DBA8C
    uint8_t FindFreeCoinSlot(bool& carry);      // CODE_0DBA7A
    void SpawnCoinSpriteFromBounce(uint8_t slot); // CODE_0DBA2C
    void SpawnCoinSpriteFromBlock(uint8_t slot);  // CODE_0DBA46
    void StartCoinSprite(uint8_t coinSlot, uint8_t blockSlot); // CODE_0DBA61
    void QueueCoinScoreSprite(uint8_t slot);    // CODE_0FEB15
    void DrawSpinningCoinSprite(uint8_t slot);  // CODE_0FEB37
    void DrawSettlingCoinSprite(uint8_t slot, uint32_t y); // CODE_0FEA12
    void DrawCoinScorePopup();                  // CODE_0FE995
    void SpawnCastleTilesWithPriority();        // CODE_0E877D

    // --- fireballs and breath bubbles (Fireballs.cpp, M2 Unit 4) --------
    void ProcessPlayerFireballsAndBreath();     // CODE_0DB42F
    void ProcessPlayerFireball(uint8_t slot);   // CODE_0DB495
    void FireballLevelCollision(uint8_t slot);  // CODE_0DE8C2
    static bool IsPassthroughTile(uint8_t tile);// CODE_0DE89F
    void ClampHitboxToScreen(uint8_t slot);     // CODE_0DE9EB
    bool HitboxesOverlap(uint8_t slotA, uint8_t slotB); // CODE_0DEA35: the carry
    void FireballEnemyCollision(uint8_t slot);  // CODE_0DDB80
    void DrawBouncingFireball(uint8_t slot);    // CODE_0DF433
    void DrawExplodingFireball(uint8_t slot);   // CODE_0DF498
    void MovePlayerBreathBubble(uint8_t slot);  // CODE_0DB52F
    void StartPlayerBreathBubble(uint8_t slot); // CODE_0DB542, falls into the rise step
    void RaisePlayerBreathBubble(uint8_t slot); // CODE_0DB56E
    void DrawPlayerBreathBubble(uint8_t slot);  // CODE_0FEC71

    // --- player/level collision (Collision.cpp, M2 Unit 2) ---------------
    void HandlePlayerLevelCollision();          // CODE_0DE263
    uint8_t ProbeLevelTile(uint8_t probe, uint8_t horizontal, uint8_t slot = 0); // CODE_0DEAFF
    static uint8_t TileClass(uint8_t tile);     // CODE_0DE67C
    static bool TileAtOrAboveBumpLimit(uint8_t tile);  // CODE_0DE65A (DATA_0DE656)
    static bool TileAtOrAboveLandLimit(uint8_t tile);  // CODE_0DE665 (DATA_0DE661)
    bool IsCoinTile(uint8_t tile);              // CODE_0DE66C (also asks for the sound)
    static bool IsClimbableTile(uint8_t tile);  // CODE_0DE55A: $5C-$61
    static bool IsSpringboardTile(uint8_t tile);// CODE_0DE58D
    void StartSpringboard(uint8_t tile);        // CODE_0DE571
    void EnterPipeSideways();                   // CODE_0DE3DE
    void EnterPipeDownwards();                  // CODE_0DE598
    void PushPlayerOutOfWall();                 // CODE_0DE614
    void GrabFlagpole(uint8_t tile);            // CODE_0DE47C
    void CollectCoinTile();                     // CODE_0DE420
    void EraseCollidedTile();                   // CODE_0DE46A
    void ReachedCastleAxe();                    // CODE_0DE429
    void QueueErasedTileStripe(uint8_t x = 0);  // CODE_0D9046; x = the X register it parks in $00
    void QueueRevertedBlockStripe(uint8_t tile, uint8_t x); // CODE_0D9061/CODE_0D9063
    void BufferChangedBlockStripe(uint8_t group, uint8_t x = 0); // CODE_0D9094
    void BufferStripeAtAddress(uint16_t address, uint8_t group, uint8_t y); // CODE_0D90C6
    void AdvanceStripeIndex();                  // CODE_0D9085

    // What Unit 1's engine calls that later units own. Stubs in Game.cpp,
    // each tagged with the milestone that replaces it.
    // Sprites.cpp: the normal-sprite engine's spine (M3 Unit 1).
    void ProcessNormalSprite(uint8_t slot);     // CODE_0DC250
    void CheckLevelLoopBack();                  // CODE_0DC2E9: the twelve maze checkpoints
    void RestartLevelLoop(uint8_t entry);       // CODE_0DC2A4: shift everything back four screens
    void SpawnFromSpriteList(uint8_t slot);     // CODE_0DC354/CODE_0DC367: the sprite-list parser
    void SpawnMultipleSprites(uint8_t id);      // CODE_0DCA0B: the $37-$3E "two/three of these" entries
    void FinishSpriteListEntry();               // CODE_0DC48D: decides by re-reading the entry
    void AdvanceSpriteListEntryWide();          // CODE_0DC498: past a three-byte $XE entry
    void AdvanceSpriteListEntry();              // CODE_0DC49B: past a two-byte entry
    void ApplySublevelChangeEntry();            // CODE_0DC46A: the $XE entry that redirects a sublevel
    void SpawnRandomlyGeneratedSprite(uint8_t slot); // CODE_0DC44D
    void InitializeSprite(uint8_t slot);        // CODE_0DC4B9 -> DATA_0DC4DD
    void RunSpriteMain(uint8_t slot);           // CODE_0DCBB0 -> DATA_0DCBCC
    void RunWalkerSpriteMain(uint8_t slot);     // CODE_0DCC1A
    void DispatchWalkerSpriteMain(uint8_t slot);// CODE_0DCC3F -> DATA_0DCC50
    void EraseSprite(uint8_t slot);             // CODE_0DCCEA (with the $07A2 clear)
    void EraseSpriteKeepingTimer(uint8_t slot); // CODE_0DCCED
    void EraseAllSprites();                     // CODE_0DD462
    void SpriteWalkerMain(uint8_t slot);        // CODE_0DCE10: every ID $00-$03/$06/$12 shares this
    void ClearSpriteYSpeed(uint8_t slot);       // CODE_0DC5DA
    void InitWalkingEnemy(uint8_t slot);        // CODE_0DC587 (DATA_0DC585)
    void InitSpriteHitboxAndDirection(uint8_t slot, uint8_t hitbox); // CODE_0DC5C2/CODE_0DC5D8
    void ApplySpriteGravity(uint8_t slot, uint8_t accel, uint8_t maxSpeed); // CODE_0DBF06 -> CODE_0DBF4F
    uint8_t MoveSpriteHorizontally(uint8_t slot); // CODE_0DBEA0: returns the pixels moved
    // CODE_0DE828: the high byte of sprite X - player X, with the low
    // byte in $00 (scratch00_) and its carry in playerRelativeCarry_.
    int8_t PlayerXRelativeToSprite(uint8_t slot);

    // The per-sprite halves of both dispatch tables and the chain's
    // services: stubs in Game.cpp, each tagged with the M3 unit that
    // replaces it.
    void InitHammerBro(uint8_t slot);                // CODE_0DC5A1
    void InitBulletBill(uint8_t slot);               // CODE_0DC5E7
    void InitSwimmingCheepCheep(uint8_t slot);       // CODE_0DC5F1
    void InitPodoboo(uint8_t slot);                  // CODE_0DC552
    void InitBouncingParakoopa(uint8_t slot);        // CODE_0DCAFE
    void InitVerticalParakoopa(uint8_t slot);        // CODE_0DC5C6
    void InitHorizontalParakoopa(uint8_t slot);      // CODE_0DC5BB
    void InitLakitu(uint8_t slot);                   // CODE_0DC602
    void InitGeneratorSprite(uint8_t slot);          // CODE_0DCAC3
    void InitRemoveGenerators(uint8_t slot);         // CODE_0DCAE7
    void HammerBroMain(uint8_t slot);                // CODE_0DCD6F
    void BlooperMain(uint8_t slot);                  // CODE_0DCF25
    void BulletBillMain(uint8_t slot);               // CODE_0DCFD5
    void SwimmingCheepCheepMain(uint8_t slot);       // CODE_0DCFE9
    void PodobooMain(uint8_t slot);                  // CODE_0DCD22
    void PiranhaPlantMain(uint8_t slot);             // CODE_0DD780
    void RedPiranhaPlantMain(uint8_t slot);          // CODE_0DAB1F
    void BouncingParakoopaMain(uint8_t slot);        // CODE_0DCE92
    void VerticalParakoopaMain(uint8_t slot);        // CODE_0DCE98
    void HorizontalParakoopaMain(uint8_t slot);      // CODE_0DCEC1
    void LakituMain(uint8_t slot);                   // CODE_0DD2CE
    void FlyingCheepCheepMain(uint8_t slot);         // CODE_0DD289
    void InitFirebar(uint8_t slot);                  // CODE_0DC6E7
    void FirebarMain(uint8_t slot);                  // CODE_0DD0DF
    void InitPulleyGirderPlatform(uint8_t slot);     // CODE_0DCB0C
    void InitVerticalGirderPlatform(uint8_t slot);   // CODE_0DCB40
    void InitScreenWrappingUpPlatform(uint8_t slot); // CODE_0DCB6E
    void InitScreenWrappingDownPlatform(uint8_t slot); // CODE_0DCB74
    void InitHorizontalGirderPlatform(uint8_t slot); // CODE_0DCB39
    void InitWeighedDownGirderPlatform(uint8_t slot); // CODE_0DCB31
    void InitUpMovingLift(uint8_t slot);             // CODE_0DCB7A
    void InitDownMovingLift(uint8_t slot);           // CODE_0DCB86
    void GirderLiftMain(uint8_t slot);               // CODE_0DCC93
    void GirderPlatformMain(uint8_t slot);           // CODE_0DCCAB
    void FireworksGeneratorMain(uint8_t slot);       // CODE_0DD652
    void PowerupMain();                              // CODE_0DBB8F
    void VineMain(uint8_t slot);                     // CODE_0DB7FB
    void GoalObjectMain(uint8_t slot);               // CODE_0DD6A0
    void SpringboardMain(uint8_t slot);              // CODE_0DB744
    void WarpZoneMain(uint8_t slot);                 // CODE_0DB5E8
    void PeachAndToadMain(uint8_t slot);             // CODE_0DCC11

    // SpritesBowser.cpp: Bowser, his bridge and his fire (M3 Unit 6).
    void InitBowser(uint8_t slot);                   // CODE_0DC7DE
    void BowserMain(uint8_t slot);                   // CODE_0DD448
    void BowserFireGeneratorMain(uint8_t slot);      // CODE_0DCC7B
    void BowserJumpOrLand(uint8_t slot, bool frozen);       // CODE_0DD500
    void BowserBreatheFire(uint8_t slot);                   // CODE_0DD53C
    void BowserDrawAndBreathe(uint8_t slot);                // CODE_0DD56E
    void BowserDrawPass(uint8_t slot);                      // CODE_0DD5C5
    uint8_t NextBowserFireDelay();                          // CODE_0DD5EA
    void InitializeBridgeSegmentSprite(uint8_t column, uint8_t page); // CODE_0DD38A
    void BridgeDestructionState();                          // CODE_0DD3BA
    void BridgeDestructionFinished();                       // CODE_0DD3D4
    void SpawnBowserFireFromMouth(uint8_t slot, uint8_t bowserSlot); // CODE_0FD399
    void BowserFireMain(uint8_t slot);                      // CODE_0DD5FC
    void DrawBowserFireSprite(uint8_t slot);                // CODE_0FD3E9
    void DrawBowserWoozyStars();                            // CODE_0FD6D0
    void DrawCrumblingBridgeSegments(uint8_t slot);         // CODE_0FD0BB
    void DrawOneBridgeSegment(uint8_t segment, uint8_t oamOffset); // CODE_0FD116
    uint8_t WriteBridgeColumnX(uint8_t value, uint8_t y);   // CODE_0FD1BB
    void WriteBridgeColumnY(uint8_t value, uint8_t y);      // CODE_0FD1A5
    void DrawLavaSplash();                                  // CODE_0FE2ED

    // Cutscene.cpp: the Peach-and-Toad sprite's own drawing (M3 Unit 6;
    // the cutscene itself is M4's).
    void DrawPeachInFinalCastle();                   // CODE_00C4BB
    void DrawToadAndRelatedSprites();                // CODE_00D57A
    void DrawCutscenePairColumn(uint16_t position, uint8_t y); // CODE_00E4FD
    // CutsceneToad.cpp: Toad's per-world scenes (M4 Unit 5).
    void DrawToadBreakingOutOfBag();                 // CODE_00D626
    void InitializeToadScene();                      // CODE_00E3A4 + DATA_00E3E4
    void AdvanceBagBreakout();                       // CODE_00E27B + DATA_00E2A7
    void ToadJumpSoundOnce();                        // CODE_00E566
    void StepToadLanding();                          // CODE_00E529
    void FinishToadScene();                          // CODE_00E1D5
    void DrawToadPose(uint8_t pose, uint8_t band);   // CODE_00E1FC
    void ApplyToadGravity();                         // the shared JSL CODE_0DBF7A
    void ToadScene_World1();                         // CODE_00D661
    void ToadScene_World2();                         // CODE_00D6E4
    void ToadScene_World3();                         // CODE_00D785
    void ToadScene_World3_DrawOne();                 // CODE_00D817
    void ToadScene_World3_DrawThree();               // CODE_00D831
    void ToadScene_World3_ArmsWide(uint8_t band);    // CODE_00D891
    void ToadScene_World3_ArmsMid(uint8_t band);     // CODE_00D8ED
    void ToadScene_World3_ArmsNarrow(uint8_t band);  // CODE_00D924
    void ToadScene_World4();                         // CODE_00D95A
    void ToadScene_World4_RaiseStack();              // CODE_00D9D7
    void ToadScene_World4_DrawBanner();              // CODE_00DAAB
    void ToadScene_World5();                         // CODE_00DBA1
    void ToadScene_World5_DrawSpin();                // CODE_00DD86
    void ToadScene_World5_DrawFinale();              // CODE_00DC12
    void ToadScene_World6();                         // CODE_00DDFA
    void ToadScene_World6_DrawJump(uint8_t band);    // CODE_00DEF9
    void ToadScene_World6_DrawSwim();                // CODE_00DF4C
    void ToadScene_World7();                         // CODE_00E096
    void ToadScene_World7_Draw(uint8_t phase);       // CODE_00E0DC


    // SpriteGraphics.cpp: the sprite draw engine (M3 Unit 3).
    void DrawGenericSprite(uint8_t slot);       // CODE_0DEE40
    void DrawSpriteFromID(uint8_t slot);        // CODE_0DEE6F: its tail, and the preview's entry point
    void DrawSpriteTiles(uint8_t slot);         // CODE_0DEE91: pick tiles, palette and flips
    void EmitSpriteOAM(uint8_t slot, uint8_t tileIndex, uint8_t frame, uint8_t effectiveID,
                       uint8_t statusForFlips, uint8_t flipOrPriority, uint8_t facing,
                       uint8_t property, uint8_t yPos, uint8_t xPos, uint32_t oam); // CODE_0DF0CD
    void FinishSpriteOAM(uint8_t slot, uint8_t effectiveID, uint32_t oam); // CODE_0DF247/CODE_0DF29F
    void DrawPodobooSprite(uint8_t slot);       // CODE_0FF964
    void DrawBulletBillSprite(uint8_t slot);    // CODE_0FD22A
    // CODE_0FF9BD: true is the carry that makes CODE_0DF0CD skip its own tiles.
    bool DrawSpinningShellOverlay(uint8_t slot, uint8_t& property, uint32_t oam);
    void EmitShellSpinTilePair(uint8_t& tileIndex, uint8_t rowY, uint32_t& entry); // CODE_0FFB01
    void DrawPeachAndToadWobble(uint8_t slot, uint32_t oam); // CODE_0FFA9E
    void InitializeContactSprite(uint8_t slot);      // CODE_0FE0AC
    void HammerBroStartHop(uint8_t slot, uint8_t jumpSpeed, uint8_t downwards); // CODE_0DCDCF
    void HammerBroWalk(uint8_t slot);                // CODE_0DCDF1

    // SpritesEnemies.cpp's own helpers (M3 Unit 4).
    void ResetLakitu(uint8_t slot);             // CODE_0DC607
    void ThrowSpinyFromLakitu(uint8_t slot);    // CODE_0DC61F
    uint8_t ChaseSpeedTowardsPlayer(uint8_t slot, const uint8_t (&speeds)[3]); // CODE_0DD30E
    void PlaceGeneratedSprite(uint8_t slot, uint8_t y); // CODE_0DC8C9
    void FinishGeneratedSprite(uint8_t slot);   // CODE_0DC912
    bool SpawnThrownHammer(uint8_t slot);       // CODE_0DB961: returns the carry
    void ProcessHammerSprite(uint8_t slot);     // CODE_0DB990
    void HammerPlayerContact(uint8_t slot);     // CODE_0DDCD9
    void DrawHammerSprite(uint8_t slot);        // CODE_0FEBA4
    void BlooperFloat(uint8_t slot, bool carry);// CODE_0DCF81: carry is what CODE_0DCFC6's ADC sees
    void ParakoopaAccelerate(uint8_t slot, uint8_t limit); // CODE_0DCEE5
    uint8_t ParakoopaMoveHorizontally(uint8_t slot);       // CODE_0DCF04
    void DrawPodobooLavaSplash(uint8_t slot);   // CODE_0FE40F
    void DrawPodobooFlameTiles(uint8_t frame, uint8_t tile, uint16_t screenX, uint32_t oam); // CODE_0FE537
    void DrawPodobooSplashTiles(uint8_t slot);  // CODE_0FE467
    void SpawnFlyingCheepCheep(uint8_t slot);   // CODE_0DC736
    void SpawnFirework(uint8_t slot);           // CODE_0DC930
    void SpawnGeneratedSwimmerOrBullet(uint8_t slot); // CODE_0DC991
    void SpawnBowserFire(uint8_t slot);         // CODE_0DC857

    // SpritesScenery.cpp's own helpers (M3 Unit 5).
    uint16_t StripeIndex() const;               // $1700/$1701, the stripe list's write index
    void SetStripeIndex(uint16_t index);
    void AllocatePartnerSprite(uint8_t slot);   // CODE_0DC827
    uint8_t AdvanceFirebarAngle(uint8_t slot, uint8_t speed);  // CODE_0DD7E4
    void DecomposeFirebarAngle(uint8_t angle, uint8_t segment, uint8_t& dx, uint8_t& dy,
                               uint8_t& signs);                // CODE_0DD23C
    uint32_t DrawFirebarSegment(uint32_t oam, uint8_t dx, uint8_t dy, uint8_t signs); // CODE_0DD15A
    uint32_t DrawFirebarTileAndTestPlayer(uint32_t oam, uint8_t tileX, uint8_t tileY); // CODE_0DD1B5
    void NudgePlatformX(uint8_t slot, uint8_t index);       // CODE_0DCB9E
    void FinishPlatformInit(uint8_t slot);                  // CODE_0DCB5B
    void FinishLiftInit(uint8_t slot);                      // CODE_0DCB8D
    void DispatchGirderPlatform(uint8_t slot);              // CODE_0DCCC8 -> DATA_0DCCDC
    void PlatformHitbox(uint8_t slot);                      // CODE_0DE980
    void PlatformRiderCheck(uint8_t slot);                  // CODE_0DE137
    void PlatformRiderTest(uint8_t owner, uint8_t tested);  // CODE_0DE151
    void LiftRiderCheck(uint8_t slot);                      // CODE_0DE16E
    void ResolvePlayerOnPlatform(uint8_t owner, uint8_t tested, uint8_t table,
                                uint8_t half);              // CODE_0DE1AF
    void SnapPlayerToPlatformHalf(uint8_t slot, uint8_t half); // CODE_0DE20C
    void SnapPlayerToPlatform(uint8_t slot);                // CODE_0DE21B
    void SnapPlayerToY(uint8_t slot, uint8_t y);            // CODE_0DE21E
    void MovePlatformVertically(uint8_t slot);              // CODE_0DDAD6
    void CarryPlayerWithLift(uint8_t slot);                 // CODE_0DDAEE
    void CarryPlayerOnPlatformTop(uint8_t slot);            // CODE_0DDA79
    void ScreenWrappingPlatformMain(uint8_t slot);          // CODE_0DDACB
    void PlatformGravity(uint8_t slot, uint8_t applyFriction); // CODE_0DBF56/CODE_0DBF5A
    void VerticalPlatformMain(uint8_t slot);                // CODE_0DDA4C
    void CarryPlayerHorizontally(uint8_t displacement);     // CODE_0DDA8F
    void HorizontalPlatformMain(uint8_t slot);              // CODE_0DDA82
    void WeighedDownPlatformMain(uint8_t slot);             // CODE_0DDAAD
    void RightMovingPlatformMain(uint8_t slot);             // CODE_0DDAB9
    void PulleyPlatformMain(uint8_t slot);                  // CODE_0DD807
    void PulleyRopeSnaps(uint8_t slot, uint8_t partner);    // CODE_0DDA11
    void StopPulleyPair(uint8_t slot, uint8_t target, uint8_t a);     // CODE_0DDA2A
    void PulleyPlatformFalling(uint8_t slot, uint8_t partner); // CODE_0DDA34
    uint16_t ComputePulleyRopeAddress(uint8_t slot, uint8_t sign); // CODE_0DD9BC
    void QueuePulleyRopeStripe(uint8_t slot, uint8_t sign, bool drawRope,
                               bool secondHalf = false);    // CODE_0DD8AA/CODE_0DD962
    void DrawGirderPlatform(uint8_t slot);                  // CODE_0DEBA6
    void DrawGirderLift(uint8_t slot);                      // CODE_0DF5A2
    void AdjustUnderwaterHDMAGradient();                    // SMB1_AdjustUnderwaterHDMAGradient
    void DragPlayerIntoWhirlpool(uint8_t index);            // CODE_0DB63C
    void DrawVineSprite(uint8_t vineIndex);                 // CODE_0FE8BE
    void DrawAndTestPowerup(uint8_t slot, bool wrapped);    // CODE_0DBBF5/CODE_0DBC34
    void DrawPowerupSprite();                               // CODE_0DEC50
    void FinishPowerupOAM(uint32_t oam);                                  // CODE_0DECD3 -> CODE_0DF29F
    void SpawnBulletShooter(uint8_t slot, uint8_t shooter); // CODE_0DB8A0
    void BulletShooterMain(uint8_t slot);                   // CODE_0DB8EB
    void DrawBulletShooter(uint8_t slot);                   // CODE_0DB943
    void StartCannonSmoke(uint8_t slot, uint8_t state);     // CODE_0DC06E
    void DrawCannonSmoke(uint8_t slot);                     // CODE_0DBFED
    void GoalObjectFinish(uint8_t slot);                    // CODE_0DD772: $0746 4 -> 5
    void CountTimerIntoScoreStart(uint8_t slot);            // CODE_0DD6B7
    void CountTimerIntoScore();                             // CODE_0DD6F4
    void CountTimerIntoScoreStep();                         // CODE_0DD6FF: its unconditional tail
    void AwardFiftyPoints();                                // CODE_0DD70E
    void RaiseCastleFlag(uint8_t slot);                     // CODE_0DD71F
    void DrawCastleFlag(uint8_t slot);                      // CODE_0DD73B
    void DrawFireworkSprite(uint8_t slot, uint8_t frame);   // CODE_0DF538
    void SpawnGeneratedSprite(uint8_t slot, uint8_t id);    // CODE_0DC9B7

    // SpriteCollision.cpp: the shared per-frame sprite services (M3 Unit 2).
    void ComputeSpriteHitboxAndOffscreen(uint8_t slot);  // CODE_0DE948
    void SpriteHitboxFromOffscreenBits(uint8_t slot, uint8_t aheadMask, uint8_t behindMask); // CODE_0DE957
    void BuildSpriteHitbox(uint8_t slot);       // CODE_0DE989
    void BlankSpriteHitbox(uint8_t slot);       // CODE_0DE996
    void HandleNormalSpriteLevelCollision(uint8_t slot); // CODE_0DE68D
    void SpriteHitWallOrLedge(uint8_t slot);    // CODE_0DE7BE
    void SpriteWallProbe(uint8_t slot);         // CODE_0DE7D9
    void BumpAndTurnSprite(uint8_t slot);       // CODE_0DE800
    void TurnSpriteAround(uint8_t slot);        // CODE_0DE128
    void ReverseSpriteIfNotImmune(uint8_t slot);// CODE_0DE10A
    void SnapSpriteToGround(uint8_t slot);      // CODE_0DE836
    bool SpriteIsNearGroundRow(uint8_t slot);   // CODE_0DE844 (returns the carry)
    void BounceParakoopa(uint8_t slot);         // CODE_0DE84D
    void HammerBroLevelCollision(uint8_t slot); // CODE_0DE86F
    void KillSpriteFromBelow(uint8_t slot);     // CODE_0DE878
    uint8_t ProbeSpriteFootTile(uint8_t slot);  // CODE_0DE898
    void KillSprite(uint8_t slot);              // CODE_0DDC98
    void FinishKillSound(uint8_t a);            // CODE_0DDCCC's tail
    void BounceSpriteUpwards(uint8_t slot);     // CODE_0DE6E7
    void BounceSpriteFrom(uint8_t slot, uint8_t a); // CODE_0DE706
    void KillSpriteWithFireball(uint8_t slot);  // CODE_0DDBEC
    void PlayerSpriteContact(uint8_t slot);     // CODE_0DDD7D
    void KickShell(uint8_t slot, uint8_t status); // the shell kick (split out for a guest player's release)
    void CollectPowerup(uint8_t slot);          // CODE_0DDD18
    void StompOrHurtPlayer(uint8_t slot);       // CODE_0DDE4A
    void HurtPlayerFromSprite(uint8_t slot);    // CODE_0DDE82
    void StompSprite(uint8_t slot);             // CODE_0DDEDE
    void SetPlayerStompBounce(uint8_t slot);    // CODE_0DDF66
    uint8_t FaceSpriteAwayFromPlayer(uint8_t slot);  // CODE_0DDF88 (its Y is the return value)
    void PlayKillChainSound(uint8_t chain);     // CODE_0DE0F3
    void StartPlayerSizeChange(uint8_t state, uint8_t physicsType); // CODE_0DDEA4
    void SetScoreSpriteUnconditionally(uint8_t slot, uint8_t id); // CODE_0DDF94
    uint8_t SetScoreSprite(uint8_t slot, uint8_t id);             // CODE_0DDFC3: returns A
    void SpriteToSpriteCollision(uint8_t slot); // CODE_0DE003
    void ResolveSpriteCollision(uint8_t slotA, uint8_t slotB);    // CODE_0DE08B
    void CullSpriteOffCamera(uint8_t slot);     // CODE_0DDAFC
    bool SpriteIsFullyOffscreen() const;        // CODE_0DE247
    bool SpriteIsPastLimit(uint8_t slot, uint8_t limitLo, uint8_t limitHi) const; // the CMP/SBC/BMI pairs in CODE_0DDAFC

    void DrawScoreSprite(uint8_t slot);         // CODE_0D88D5 (SpritesEffects.cpp)
    void ProcessContactSprites();               // CODE_0FE0FB (SpritesEffects.cpp)
    void LoadContactSpritePosition(uint8_t entry);                      // CODE_0FE253
    void AdvanceContactSpriteFrame(uint8_t entry);                      // the shared INC
    void ContactSpriteStage0(uint8_t entry, uint32_t oam, uint32_t size); // CODE_0FE134
    void ContactSpriteStage1(uint8_t entry, uint32_t oam, uint32_t size); // CODE_0FE16F
    void ContactSpriteStage2(uint8_t entry, uint32_t oam, uint32_t size); // CODE_0FE1AF
    void ProcessBulletShooters();               // CODE_0DB875
    void ProcessWhirlpools();                   // CODE_0DB5FA
    void InitializeVineSprite(uint8_t bounceSlot); // CODE_0DB7C9
    void DrawCoinHeavenPlatform(uint8_t slot);  // CODE_0FD4D3
    void DrawBowser(uint8_t slot);              // CODE_0FD73D (SpritesBowser.cpp)

    void RunDMA(int channel, uint8_t parameters, uint8_t destination,
                uint32_t source, uint16_t size);
    void SetVRAMAddress(uint16_t wordAddress);

    Soup::Bus& bus_;
    Soup::PPU& ppu_;
    Soup::APU& apu_;
    Soup::Input& input_;
    Soup::IRQ& irq_;
    // Bus WRAM, index 0 = $7E:0000. The only path to WRAM storage: every
    // RAM variable below is a view onto it (docs/WRAM_MIGRATION_PLAN.md),
    // so it must stay declared before all of them.
    uint8_t* const wram_;
    // --- guest mode (SmbGuest.inc): port state, not WRAM ---
    void GuestSeedOAMIndexTable();
    static int GuestBandTop(const Guest::HostView& view);
    void GuestFillTerrain(const Guest::HostView& view, int bandTop);
    bool GuestReportsHurt();
    bool GuestReportsScore();
    bool GuestReportsExtraLife();
    bool GuestKickedShell(uint8_t slot) const; // a Koopa's or Buzzy Beetle's shell, kicked
    void GuestReportsShellHit(uint8_t slot);   // SpriteWallProbe: a kicked shell ran into a wall
    bool guestMode_ = false;
    // --- as a host (SmbHost.inc): port state, not WRAM ---
    Guest::Director* guestDirector_ = nullptr;
    Guest::Tile GuestTileAt(int x, int y);
    Guest::HostView GuestHostView();
    bool GuestSpawnFromList(uint8_t game, uint8_t id, uint8_t slot);
    void GuestFrame();   // Gameplay, after the sprite loop
    void GuestPresent(); // with the OAM
    void GuestForget();  // a level is entered
    Guest::Events* guestEvents_ = nullptr;
    std::vector<uint8_t> debugGuestSounds_; // DebugGuestSounds
    const Guest::HostView* guestView_ = nullptr; // GuestStep's scene, while it runs
    bool GuestSlopeUnderFoot(uint8_t slot) const; // SpriteHitWallOrLedge: a host slope is not a ledge
    bool GuestFloorBelow(uint8_t slot) const;     // the Hammer Bro's hop down: a floor to land on
    int guestCameraY_ = 0;
    bool guestCameraSet_ = false;
    int guestDrawOffset_ = 0;

    // --- a guest player engine (SmbPlayerGuest.inc, R6.3): port state, not WRAM ---
    bool GuestPlayerEngineCoin();         // CollectCoinTile: reported, not counted
    bool GuestPlayerEngineBump();         // BumpBlock: reported, not bumped
    void GuestPlayerEngineBand(const Guest::PlayerHostView& view);
    void GuestPlayerEngineFill(const Guest::PlayerHostView& view);
    void GuestPlayerEnginePads(const Guest::PlayerHostView& view);
    void GuestPlayerEngineTakeSounds();
    uint8_t GuestPlayerEngineMetatile(Guest::Tile kind) const;
    bool guestPlayerEngine_ = false;      // this machine runs a guest player
    int gpeBandTop_ = 0, gpeHostCameraY_ = 0, gpeDx_ = 0;
    uint8_t gpeOamOrder_ = 0xFF, gpeLastHi_ = 0, gpeLastLo_ = 0;
    std::array<uint8_t, 3> gpeSound_{};
    std::vector<Guest::Cell> gpeBumped_, gpeCoins_;
    int gpeWalkTick_ = 0, gpeClimbTick_ = 0;
    bool gpeStarShown_ = false;

    // --- a guest player (GuestPlayer.cpp, R6): port state, not WRAM ---
    Guest::PlayerHostView GuestPlayerView();
    void GuestPlayerFrame();              // Gameplay, first
    bool GuestPlayerSteps() const;        // PlayerNormalBody: his frame instead of SMB1's physics
    void GuestPlayerStep();
    void GuestPlayerAfterScroll();        // the screen's edge moved the proxy
    void GuestPlayerPresent();            // with the OAM
    bool GuestPlayerHurt();               // HurtOrKillPlayer: his own damage; false: SMB1's own (or its kill)
    void GuestPlayerAfterContact();       // Gameplay, after the sprite loop: a stomp's bounce
    bool GuestPlayerCollect(uint8_t type); // CollectPowerup: his own collect; false: SMB1's own
    void GuestPlayerSounds(const Guest::PlayerState& s);
    bool GuestPlayerProbe(int x, int y, uint8_t& tile);
    Guest::Tile GuestPlayerTileAt(int x, int y);
    void GuestPlayerLevelHits(const Guest::PlayerState& s);
    void GuestPlayerAttacks();
    void GuestPlayerTriggers();           // PlayerNormalBody: SMB1's collision, for its triggers only
    bool GuestPlayerGrabs(uint8_t slot);  // PlayerSpriteContact: he picks the shell up instead of kicking it
    void GuestPlayerCarry(const Guest::PlayerState& s); // GuestPlayerStep: the carried shell follows him, or is let go
    void GuestPlayerCarryHits();          // after the sprite loop: the carried shell against SMB1's enemies
    bool GuestPlayerStandsOn(uint8_t slot); // StompSprite: SMB2's characters ride it instead
    void GuestPlayerRideStep();           // after the sprite loop: on top of the enemy he rides, or off it
    void GuestPlayerThrownHits();         // after the sprite loop: what he threw against the others
    int guestRideSlot_ = -1, guestRideX_ = 0; // the enemy he stands on, and its X last frame
    bool guestLifted_ = false;            // guestCarrySlot_ is an enemy he lifted (SMB2), not a shell
    int guestThrownSlot_ = -1, guestThrownX_ = 0, guestThrownY_ = 0, guestThrownSpeed_ = 0, guestThrownYSpeed_ = 0; // what he threw, 1/16 pixels
    int guestCarrySlot_ = -1;             // the SMB1 sprite slot he carries
    bool guestTriggersOnly_ = false;
    uint8_t guestPlayerFrameAt_ = 0;      // the frame counter GuestPlayerFrame last ran at
    Guest::PlayerEngine* GuestPlayerAcquire();
    bool GuestPlayerPreview();            // DrawLevelPreviewSprites: he stands in for SMB1's player
    bool guestPlayerPreview_ = false;
    bool guestPlayerSpring_ = false;      // SMB1's springboard held the proxy last frame
    int guestPlayerY_ = 0;                // where the guest left the proxy
    bool guestPlayerAirborne_ = false;    // and whether he was in the air
    int guestPlaceX_ = 0;                 // the proxy's X at the last Place (a walk moves it)
    bool guestPlayerStepped_ = false;     // this frame
    bool guestPlayerStomped_ = false;     // StompSprite ran on his contact this frame
    uint8_t guestPlayerYSpeed_ = 0;       // the Y speed GuestPlayerStep gave the proxy
    bool guestPlayerStar_ = false;
    Guest::PlayerEngine* guestPlayer_ = nullptr; // this frame's, or none
    // Who is the guest player now (R6.4): Options::guestPlayer ("always play
    // as"), else this level's slot's (Options::slotGuests, or a detour's
    // ForeignPlayer::guest), else nobody (-1).
    int8_t GuestPlayerWho() const { return options_.guestPlayer >= 0 ? options_.guestPlayer : slotGuest_; }
    int8_t slotGuest_ = -1, guestPlayerBegunAs_ = -1;
    bool guestPlayerBegun_ = false;
    bool guestPlayerFallen_ = false;      // out of the level: SMB1's physics finish the fall
    uint8_t guestPlayerState_ = 0;        // $0F last frame
    uint8_t guestPlayerReported_ = 0;
    int guestPlayerX_ = 0;                // where the guest left the proxy, before ScrollLevel
    std::vector<Guest::PlayerReport> guestPlayerReports_;

    // --- port state, not WRAM ---
    ReskinPatches reskin_; // the loaded area's (Options::areaReskin), or null
public:
    const ReskinPatches& DebugReskin() const { return reskin_; } // (the editor's canvas: its banked tiles)
private:
    ReskinPatches reskinBanks_; // the reskin whose pages are the PPU's pack banks (E9)
    bool reskinTagsSent_ = false; // UpdateReskinTags: tags are set and must be cleared
    const void* reskinBoot_ = nullptr; // the reskin the boot graphics in VRAM are of (ReskinBootGraphics)
    // The skinned sprites (SmbReskinTags.inc): port state, not WRAM.
    bool skinLive_ = false, skinTagsSent_ = false;
    std::array<uint8_t, 512> skinOamBefore_{};
    std::array<uint8_t, 128> skinTags_{};
    const GfxPatchSet* skinPagesFor_ = nullptr; // the reskin whose sprite pages are built
    uint8_t skinObsel_ = 0xFF;                  // and the OBSEL they were built for
    std::array<uint32_t, 0x200> paletteSource_{}; // DebugPaletteSources
    bool levelIntro_ = false; // TakeLevelIntro
    bool gpeInWater_ = false; // SmbPlayerGuest.inc: a guest player engine in water last frame (R6.5)
    void LevelPreviewIntro(); // GameModes.cpp: the preview as AP2 2c's intro
    bool exitToShellRequested_ = false;
    DebugPlacementHook debugObjectHook_, debugSpriteHook_; // SetDebugPlacementHooks
    Options options_;                           // SetOptions
    std::vector<uint32_t> checks_;              // TakeChecks
    int deaths_ = 0;                            // TakeDeaths
    int deathLinkKills_ = 0;                    // TakeDeathLinkKills
    std::vector<ForeignPlayer> profileReports_; // TakeProfileReports
    bool profileLoaded_ = false;                // the session's character has his profile's power-up
    void RandoCharacterAtLevelStart();          // Randomizer.cpp (R4 unit 6)
    Randomizer::CheckTints checkTints_;         // UpdateCheckTints
    std::optional<ForeignStart> foreignPending_; // StartForeignLevel's start, until the title's own load is done
    bool foreignStar_ = false;                   // ForeignStart::star, until the level's play begins
    std::vector<uint16_t> startEffectsUsed_;     // TakeStartEffectsUsed
    int16_t foreignPackLevel_ = -1;              // ForeignStart::packLevel, for the level sources
    void ForeignStarAtStart();                   // Level_State03_Gameplay: that star (Foreign.cpp)
    void FinishForeignStart();
    bool foreign_ = false;                      // a guest in another game's run (StartForeignLevel)
    ForeignResult foreignResult_ = ForeignResult::None;
    // As a guest: the level ended this way; the game does no more of its own.
    bool EndForeignLevel(ForeignResult result);
    std::optional<ForeignRequest> hostRequest_;  // TakeForeignRequest
    ForeignResult hostResult_ = ForeignResult::None;
    // The level preview's first step: a slot holding another game's level
    // asks for it, and on the frame its result is back, moves the run on as
    // the result says. True when it did either (the preview does no more).
    bool HostForeignLevel();
    // The check catalogue's pickups (Guest/SmbPickups.inc): the area as it
    // loaded, and the last level probe's column and row.
    uint8_t pickupArea_ = 0;
    bool pickupVariant_ = false;
    int lastProbeColumn_ = -1, lastProbeRow_ = -1;
    void ReportPickup(Randomizer::CheckKind kind, int column, int row);
    void DebugSetHardMode(bool hard);
    bool playerRelativeCarry_ = false;          // the carry CODE_0DE828 returns
    // The randomizer (Randomizer.cpp): [0] the current player, [1] the other,
    // swapped along with the counters; armed once a game starts.
    std::array<RandoSlot, 2> rando_{};
    bool randoArmed_ = false;
    std::array<std::array<uint8_t, 3>, 2> randoSaveStash_{};
    std::array<bool, 2> randoSaveStashed_{};
    // The campaign (Campaign.cpp): [0] the current player, [1] the other.
    std::array<CampaignSlot, 2> campaign_{};
    int16_t campaignPackLevel_ = -1;
    std::array<uint8_t, 6> campaignSaveStash_{};
    bool campaignSaveStashed_ = false;
    // The carry CODE_0D85FE's `ASL` tests, threaded from its caller the
    // way the port threads every other carry.
    bool startGameCarry_ = false;

    // WRAM mirrors, named after RAM_Map_SMB1.asm where SMBLL's own map is
    // silent (which is nearly everywhere -- see Constants.h).
    uint8_t& frameCounter_ = wram_[0x0009];     // $0009
    uint8_t& gameMode_ = wram_[0x0770];         // $0770
    uint8_t& currentState_ = wram_[0x0772];     // $0772
    uint8_t& currentWorld_ = wram_[0x075F];     // $075F
    uint8_t& currentLevel_ = wram_[0x0760];     // $0760
    uint8_t& currentCharacter_ = wram_[0x0753]; // $0753
    uint8_t& stripeImageToUpload_ = wram_[0x0773]; // $0773
    uint8_t& fadeDirection_ = wram_[0x0E7F];    // $0E7F
    uint8_t& displayPauseMenuFlag_ = wram_[0x0776]; // $0776
    uint8_t& currentLevelType_ = wram_[0x005C]; // $005C
    uint8_t& layer1XPosLo_ = wram_[0x073F];     // $073F
    uint8_t& layer1XPosHi_ = wram_[0x071A];     // $071A
    uint8_t& layer1YPosLo_ = wram_[0x0740];     // $0740

    // Title screen and the game-mode bookkeeping under it.
    WramArray<6> topScoreDigits_{wram_ + 0x07C8}; // $07C8-$07CD
    WramArray<12> unknownRAM07DA_{wram_ + 0x07DA}; // $07DA-$07E5
    uint8_t& menuSelectionIndex077A_ = wram_[0x077A]; // $077A, the 1P/2P cursor
    uint8_t& hardModeActiveFlag_ = wram_[0x07FB]; // $07FB
    uint8_t& useHardModeEnemyBehaviorFlag_ = wram_[0x076A]; // $076A
    uint8_t& canFindHidden1upFlag_ = wram_[0x075D]; // $075D
    uint8_t& playerCurrentCoinCount_ = wram_[0x075E]; // $075E
    uint8_t& playerCurrentSize_ = wram_[0x0754]; // $0754
    uint8_t& freeMovementDebugFlag_ = wram_[0x0E73]; // $0E73
    uint8_t& playerCurrentState_ = wram_[0x000F]; // $000F
    uint8_t& scratch00E4_ = wram_[0x00E4];      // $00E4
    uint8_t& scratch00E5_ = wram_[0x00E5];      // $00E5
    uint8_t& scratch00E6_ = wram_[0x00E6];      // $00E6
    uint8_t& scratchF9_ = wram_[0x00F9];        // ScratchRAMF9 -- $00F9
    uint8_t& playerCurrentLifeCount_ = wram_[0x075A]; // $075A
    uint8_t& otherPlayersLifeCount_ = wram_[0x0761]; // $0761
    uint8_t& unknownRAM009B_ = wram_[0x009B];   // $009B
    uint8_t& unknownRAM009C_ = wram_[0x009C];   // $009C
    uint8_t& unknownRAM009D_ = wram_[0x009D];   // $009D
    uint8_t& unknownRAM0ED7_ = wram_[0x0ED7];   // $0ED7
    uint8_t& unknownRAM0EFC_ = wram_[0x0EFC];   // $0EFC
    uint8_t& unknownRAM0EF3_ = wram_[0x0EF3];   // $0EF3
    uint8_t& unknownRAM0E65_ = wram_[0x0E65];   // $0E65
    uint8_t& unknownRAM02F8_ = wram_[0x02F8];   // $02F8
    uint8_t& unknownRAM0F26_ = wram_[0x0F26];   // $0F26
    uint8_t& enableLayer3BGFlag_ = wram_[0x0EDC]; // $0EDC -- $0ED1 is the split, this is the enable
    Le16 unknownRAM0EEC_{wram_ + 0x0EEC};       // $0EEC -- 16-bit: CODE_0E834E reads it with REP #$30
    Le16 unknownRAM0ED9_{wram_ + 0x0ED9};       // $0ED9
    uint8_t& unknownRAM0757_ = wram_[0x0757];   // $0757
    uint8_t& unknownRAM0764_ = wram_[0x0764];   // $0764
    uint8_t& unknownRAM0774_ = wram_[0x0774];   // $0774
    uint8_t& unknownRAM07FF_ = wram_[0x07FF];   // $07FF
    uint8_t& unknownRAM0BA5_ = wram_[0x0BA5];   // $0BA5
    uint8_t& unknownRAM0E1A_ = wram_[0x0E1A];   // $0E1A
    uint8_t& unknownRAM0EC2_ = wram_[0x0EC2];   // $0EC2
    uint8_t& unknownRAM0EC8_ = wram_[0x0EC8];   // $0EC8
    uint8_t& unknownRAM0EF6_ = wram_[0x0EF6];   // $0EF6
    uint8_t& unknownRAM0EF7_ = wram_[0x0EF7];   // $0EF7
    uint8_t& unknownRAM0EF8_ = wram_[0x0EF8];   // $0EF8
    uint8_t& unknownRAM0F08_ = wram_[0x0F08];   // $0F08
    uint8_t& unknownRAM0F09_ = wram_[0x0F09];   // $0F09
    // Level preview / enter-level bookkeeping.
    Le16 scratch0042_{wram_ + 0x0042};          // $0042/$0043
    uint8_t& unknownRAM000E_ = wram_[0x000E];   // $000E
    uint8_t& unknownRAM00DB_ = wram_[0x00DB];   // $00DB -- area number
    uint8_t& unknownRAM03A0_ = wram_[0x03A0];   // $03A0
    uint8_t& unknownRAM06A0_ = wram_[0x06A0];   // $06A0
    uint8_t& unknownRAM06C9_ = wram_[0x06C9];   // $06C9
    uint8_t& useLateStageSpriteBehaviorFlag_ = wram_[0x06CC]; // $06CC
    uint8_t& levelEntrancePositionIndex_ = wram_[0x0710]; // $0710
    uint8_t& unknownRAM071B_ = wram_[0x071B];   // $071B
    uint8_t& unknownRAM071C_ = wram_[0x071C];   // $071C
    uint8_t& unknownRAM071D_ = wram_[0x071D];   // $071D
    uint8_t& unknownRAM071E_ = wram_[0x071E];   // $071E -- columns left to pre-buffer
    uint8_t& unknownRAM0720_ = wram_[0x0720];   // $0720 -- VRAM tilemap page select
    uint8_t& unknownRAM0721_ = wram_[0x0721];   // $0721
    uint8_t& unknownRAM0725_ = wram_[0x0725];   // $0725 -- screen being decoded
    uint8_t& unknownRAM0728_ = wram_[0x0728];   // $0728
    uint8_t& unknownRAM073C_ = wram_[0x073C];   // $073C -- level-loader sub-state
    uint8_t& sublevelStartingScreen_ = wram_[0x0751]; // $0751
    uint8_t& triggeredScreenExitFlag_ = wram_[0x0752]; // $0752
    uint8_t& unknownRAM0759_ = wram_[0x0759];   // $0759
    uint8_t& currentStartingScreen_ = wram_[0x075B]; // $075B
    uint8_t& currentLevelNumberDisplay_ = wram_[0x075C]; // $075C
    // The "other player" halves CODE_0FD051 writes alongside them.
    uint8_t& otherPlayersWorld_ = wram_[0x0766]; // $0766
    uint8_t& otherPlayersLevelNumberDisplay_ = wram_[0x0763]; // $0763
    uint8_t& otherPlayersLevel_ = wram_[0x0767]; // $0767
    uint8_t& unknownRAM0769_ = wram_[0x0769];   // $0769
    uint8_t& unknownRAM0B75_ = wram_[0x0B75];   // $0B75
    uint8_t& unknownRAM0E66_ = wram_[0x0E66];   // $0E66
    uint8_t& enableMosaicFadesFlag_ = wram_[0x0E4F]; // $0E4F
    uint8_t& unknownRAM0F02_ = wram_[0x0F02];   // $0F02
    uint8_t& unknownRAM0F04_ = wram_[0x0F04];   // $0F04
    uint8_t& unknownRAM0F05_ = wram_[0x0F05];   // $0F05
    uint8_t& unknownRAM0F07_ = wram_[0x0F07];   // $0F07
    uint8_t& noWorld9Flag_ = wram_[0x0F2B];     // $0F2B
    uint8_t& unknownRAM0744_ = wram_[0x0744];   // $0744
    uint8_t& playerCurrentPowerUp_ = wram_[0x0756]; // $0756
    uint8_t& unknownRAM0743_ = wram_[0x0743];   // $0743
    uint8_t& unknownRAM0E22_ = wram_[0x0E22];   // $0E22
    uint8_t& disableAutoPaletteUpdate_ = wram_[0x0254]; // $0254
    WramArray<5> unknownRAM1300_{wram_ + 0x1300}; // $1300-$1304 -- object-decoder slot countdowns

    // -- the Layer 2 interpreter (Layer2.cpp) -----------------------------
    // Its direct-page scratch, mirrored so the RAM map stays comparable
    // with Mesen, plus the two bytes SMB1's port has no counterpart for.
    Le16 scratchE2_{wram_ + 0x00E2};            // ScratchRAME2-E3 -- $00E2/$00E3: the run walker's row start
    uint8_t& scratchE8_ = wram_[0x00E8];        // ScratchRAME8 -- $00E8
    Le16 scratchEB_{wram_ + 0x00EB};            // ScratchRAMEB-EC -- $00EB/$00EC: the Layer 2 object's cell offset
    Le16 scratchED_{wram_ + 0x00ED};            // ScratchRAMED-EE -- $00ED/$00EE: its row/column within the screen
    Le16 scratchEF_{wram_ + 0x00EF};            // ScratchRAMEF-F0 -- $00EF/$00F0: its object id
    Le16 scratchF1_{wram_ + 0x00F1};            // ScratchRAMF1-F2 -- $00F1/$00F2: its parameter
    uint8_t& unknownRAM0099_ = wram_[0x0099];   // $0099: tileset graphics index
    Le16 unknownRAM0EC0_{wram_ + 0x0EC0};       // $0EC0/$0EC1: the interpreter's screen counter
    uint8_t& unknownRAM0ED0_ = wram_[0x0ED0];   // $0ED0: the held Layer 2 screen byte (CODE_0E9970)
    uint8_t& unknownRAM0F35_ = wram_[0x0F35];   // $0F35: the area, saved across the interpreter
    // $00/$01 as CODE_0E9A06's 16-bit VRAM column address (+$800): the
    // same bytes as scratch00_/01_, as on the cartridge.
    uint8_t& layer2Column00_ = wram_[0x0000];   // ScratchRAM00
    uint8_t& layer2Column01_ = wram_[0x0001];   // ScratchRAM01
    Le16 unknownRAM0EFA_{wram_ + 0x0EFA};       // $0EFA/$0EFB: tile columns left to emit

    // -- the column pipeline and the object decoder (LevelLoad.cpp) -------
    // Every address here is SMB1's, and every one was re-confirmed in the
    // SMBLL listing rather than assumed: SMBLL's own RAM map names almost
    // none of them, but the instructions that touch them are the same
    // addresses (e.g. `$06A1,x`, `[$FA],y`, `$1305,x`, `STZ $06BC`).
    //
    // The 65816 scratch bytes $00-$07 that the decoder and its handlers
    // pass values through. They are the same WRAM bytes the DMA fills
    // stage at $0000 and CODE_0FF784's page-0 wipe clears, as on the
    // cartridge.
    uint8_t& scratch00_ = wram_[0x0000];        // ScratchRAM00
    uint8_t& scratch01_ = wram_[0x0001];        // ScratchRAM01
    uint8_t& scratch02_ = wram_[0x0002];        // ScratchRAM02
    uint8_t& scratch03_ = wram_[0x0003];        // ScratchRAM03
    uint8_t& scratch04_ = wram_[0x0004];        // ScratchRAM04
    uint8_t& scratch05_ = wram_[0x0005];        // ScratchRAM05
    uint8_t& scratch06_ = wram_[0x0006];        // ScratchRAM06
    uint8_t& scratch07_ = wram_[0x0007];        // ScratchRAM07
    Le24 scratchF3_{wram_ + 0x00F3};            // ScratchRAMF3-F5 -- $00F3-$00F5: the alternate-object loader's copy of the level pointer
    uint8_t& useAlternateObjectsFlag_ = wram_[0x00F6]; // Level_UseAlternateObjectsFlag -- $00F6
    Le16 scratchF7_{wram_ + 0x00F7};            // ScratchRAMF7-F8 -- $00F7/$00F8: the object's stream index (16-bit Y)
    Le24 levelDataPointer_{wram_ + 0x00FA};     // Level_LevelDataPtr -- $00FA-$00FC
    Le24 spriteListDataPointer_{wram_ + 0x00FD}; // Level_SpriteListDataPtr -- $00FD-$00FF
    Le16 unknownRAM009E_{wram_ + 0x009E};       // $009E/$009F: the object slot being decoded (16-bit X)
    uint8_t& growVineAtLevelEntranceFlag_ = wram_[0x0236]; // Level_GrowVineAtLevelEntranceFlag -- $0236
    uint8_t& unknownRAM0715_ = wram_[0x0715];   // $0715: timer setting from the level header
    uint8_t& levelLoadScratch074F_ = wram_[0x074F]; // $074F: the sublevel index within its level type
    uint8_t& sublevelIDAndTileset_ = wram_[0x0750]; // Level_SublevelIDAndTileset -- $0750
    // CODE_0DCA79's two Piranha Plant bytes, which SMB1 does not have.
    // $0F24 is its OAM property -- $2C, or $2A (a different palette) in
    // worlds 1-3 outside hard mode -- which the draw engine uses as the
    // palette and CODE_0DD780 tests to move the $2C plant every frame and
    // the other every second one. $0F25 is its pause between rises.
    uint8_t& unknownRAM0F24_ = wram_[0x0F24];   // $0F24
    uint8_t& unknownRAM0F25_ = wram_[0x0F25];   // $0F25
    uint8_t& unknownRAM0109_ = wram_[0x0109];   // $0109: a gap was seen in this column's ground mask
    uint8_t& threeByteObjectFlag_ = wram_[0x010B]; // Level_3ByteObjectFlag -- $010B
    uint8_t& goalFlagScoreYPosLo_ = wram_[0x010D]; // Level_GoalFlagScoreYPosLo -- $010D
    uint8_t& unknownRAM026A_ = wram_[0x026A];   // $026A: next bullet-shooter / whirlpool table entry
    WramArray<6> bulletShooterXPosHi_{wram_ + 0x026B}; // Level_BulletShooterXPosHi -- $026B (= WhirlpoolXPosHi)
    WramArray<6> bulletShooterXPosLo_{wram_ + 0x0271}; // Level_BulletShooterXPosLo -- $0271
    WramArray<6> bulletShooterYPosLo_{wram_ + 0x0277}; // Level_BulletShooterYPosLo -- $0277
    WramArray<0x1A0> levelDataMap16_{wram_ + 0x0500}; // Level_LevelDataMap16 -- $0500: two screens x 13 rows x 16 columns of metatiles
    WramArray<13> nextColumnOfLevelData_{wram_ + 0x06A1}; // Level_NextColumnOfLevelDataTable -- $06A1
    uint8_t& tenCoinBlockHasBeenHitFlag_ = wram_[0x06BC]; // Level_10CoinBlockHasBeenHitFlag -- $06BC
    uint8_t& spriteToSpawnFromGeneratorObject_ = wram_[0x06CD]; // Level_SpriteToSpawnFromGeneratorObject -- $06CD
    uint8_t& spriteToRandomlyGenerate_ = wram_[0x06CB]; // Level_SpriteToRandomlyGenerate -- $06CB
    uint8_t& unknownRAM0284_ = wram_[0x0284];   // $0284: the stomp chain's score step
    uint8_t& unknownRAM06DB_ = wram_[0x06DB];   // $06DB: the Y speed a springboard will launch the player with
    WramArray<3> sceneryPaletteSelect_{wram_ + 0x0F30}; // $0F30-$0F32: CODE_0DEE91's per-world scenery palette
    uint8_t& unknownRAM06D3_ = wram_[0x06D3];   // $06D3: how many sprites a $37-$3E list entry still owes
    uint8_t& unknownRAM06D9_ = wram_[0x06D9];   // $06D9: maze rooms walked the right way
    uint8_t& unknownRAM06DA_ = wram_[0x06DA];   // $06DA: maze rooms walked so far
    uint8_t& spriteListDataIndex_ = wram_[0x0739]; // Level_SpriteListDataIndex -- $0739
    uint8_t& initialXPosHiOfSpriteListSprite_ = wram_[0x073A]; // Level_InitialXposHiOfSpriteListSprite -- $073A
    uint8_t& unknownRAM073B_ = wram_[0x073B];   // $073B: this sprite-list entry already bumped the screen
    uint8_t& unknownRAM0F4C_ = wram_[0x0F4C];   // $0F4C: Bowser's hit flash / "defeated" counter
    uint8_t& warpZoneActiveFlag_ = wram_[0x06D6]; // Level_WarpZoneActiveFlag -- $06D6
    uint8_t& unknownRAM071F_ = wram_[0x071F];   // $071F: column-pipeline step (8..0)
    uint8_t& disableScrollingFlag_ = wram_[0x0723]; // Level_DisableScrollingFlag -- $0723
    uint8_t& unknownRAM0726_ = wram_[0x0726];   // $0726: column within the screen being decoded
    uint8_t& unknownRAM0727_ = wram_[0x0727];   // $0727: ground/ceiling shape index (header)
    uint8_t& unknownRAM0729_ = wram_[0x0729];   // $0729: an object was skipped for a later screen this pass
    uint8_t& unknownRAM072A_ = wram_[0x072A];   // $072A: screen number the object stream has reached
    uint8_t& unknownRAM072B_ = wram_[0x072B];   // $072B: a screen-skip command was consumed
    Le16 levelDataIndex_{wram_ + 0x072C};       // Level_LevelDataIndex -- $072C/$072D (16-bit)
    uint8_t& unknownRAM0733_ = wram_[0x0733];   // $0733: platform variant (header)
    uint8_t& unknownRAM0734_ = wram_[0x0734];   // $0734: staircase step counter (alternate object $18)
    uint8_t& unknownRAM0735_ = wram_[0x0735];   // $0735: CODE_0DAA15's remaining-rows counter
    uint8_t& unknownRAM0741_ = wram_[0x0741];   // $0741: decoration index (header)
    uint8_t& unknownRAM0742_ = wram_[0x0742];   // $0742: scenery type (header)
    uint8_t& unknownRAM0745_ = wram_[0x0745];   // $0745: set by a type-$0D object with value $4B
    uint8_t& unknownRAM0ECA_ = wram_[0x0ECA];   // $0ECA: platform object's slot
    uint8_t& unknownRAM0ECB_ = wram_[0x0ECB];   // $0ECB: platform object's remaining width
    Le16 unknownRAM0ECC_{wram_ + 0x0ECC};       // $0ECC/$0ECD: VRAM column address of the column being converted
    Le16 unknownRAM0ECE_{wram_ + 0x0ECE};       // $0ECE/$0ECF: water-surface stripe state (lo = emitted, hi = surface seen)
    uint8_t& unknownRAM0EDD_ = wram_[0x0EDD];   // $0EDD: Layer 3 column-trigger toggle
    uint8_t& unknownRAM0EE6_ = wram_[0x0EE6];   // $0EE6
    uint8_t& unknownRAM0EE7_ = wram_[0x0EE7];   // $0EE7: goal object spawned in this column (1-2)
    uint8_t& unknownRAM0EE8_ = wram_[0x0EE8];   // $0EE8: columns laid so far (ground-tile alternation)
    uint8_t& unknownRAM0EE9_ = wram_[0x0EE9];   // $0EE9: $0EE8 + row, for the castle checkerboard
    uint8_t& unknownRAM0EF0_ = wram_[0x0EF0];   // $0EF0: water-level decoration alternation
    uint8_t& unknownRAM0EF4_ = wram_[0x0EF4];   // $0EF4: VRAM column after the goal object
    uint8_t& unknownRAM0EF5_ = wram_[0x0EF5];   // $0EF5: its tilemap page
    uint8_t& cutsceneToadLineToDisplay_ = wram_[0x0719]; // $0719
    uint8_t& cutsceneToadTextTimer_ = wram_[0x0749]; // $0749
    uint8_t& cutsceneToadInitializedFlag_ = wram_[0x0B9C]; // $0B9C
    uint8_t& cutsceneRustlingBagFrame_ = wram_[0x0F7D]; // $0F7D: Toad's bag, before he breaks out
    uint8_t& cutsceneToadPoppedOutFlag_ = wram_[0x0F7E]; // $0F7E
    uint8_t& cutsceneToadBreakoutTimer_ = wram_[0x0F7F]; // $0F7F
    uint8_t& cutsceneCloseupFrame_ = wram_[0x0F80]; // $0F80
    uint8_t& cutsceneCloseupTimer_ = wram_[0x0F81]; // $0F81
    uint8_t& unknownRAM0F82_ = wram_[0x0F82];   // $0F82: freeze the level data (ending)
    uint8_t& endingGfxChunkIndex_ = wram_[0x0F83]; // $0F83
    uint8_t& cutsceneInputIndex_ = wram_[0x0F84]; // $0F84
    uint8_t& cutsceneInputHoldTimer_ = wram_[0x0F85]; // $0F85
    uint8_t& cutsceneInputButtons_ = wram_[0x0F86]; // $0F86
    uint8_t& cutscenePeachState_ = wram_[0x0F87]; // $0F87: Peach's state in the last castle
    uint8_t& cutscenePeachStateTimer_ = wram_[0x0F88]; // $0F88
    uint8_t& cutsceneHeartCounter_ = wram_[0x0F89]; // $0F89
    WramArray<4> unknownRAM0FB4_{wram_ + 0x0FB4}; // $0FB4-$0FB7: set to $FF by the flagpole object
    WramArray<10> unknownRAM1305_{wram_ + 0x1305}; // $1305-$130E: per-slot object stream index (5 words)
    WramArray<5> unknownRAM130F_{wram_ + 0x130F}; // $130F-$1313: per-slot alternation (platform edges, bridge ropes)
    WramArray<5> unknownRAM1314_{wram_ + 0x1314}; // $1314-$1318: per-slot half-width (platform variant 1)

    // PPU register mirrors the VBlank flushes.
    uint8_t& bgModeAndTileSizeSettingMirror_ = wram_[0x120D]; // $120D
    uint8_t& mosaicSizeAndBGEnableMirror_ = wram_[0x0E7E]; // $0E7E
    uint8_t& mainScreenLayersMirror_ = wram_[0x120B]; // $120B
    uint8_t& subScreenLayersMirror_ = wram_[0x120C]; // $120C
    uint8_t& hdmaEnableMirror_ = wram_[0x1203]; // $1203
    uint8_t& screenDisplayRegisterMirror_ = wram_[0x1201]; // $1201
    uint8_t& updateEntirePaletteFlag_ = wram_[0x1200]; // $1200
    WramArray<3> fixedColorDataMirror_{wram_ + 0x0EE0}; // $0EE0-$0EE2

    // Tilemap-queue and upload bookkeeping.
    uint8_t& layer1QueuePendingFlag_ = wram_[0x0EF9]; // $0EF9
    uint8_t& layer2QueuePendingFlag_ = wram_[0x0ED4]; // $0ED4
    uint8_t& unknownRAM028C_ = wram_[0x028C];   // $028C
    uint8_t& unknownRAM028D_ = wram_[0x028D];   // $028D
    uint8_t& unknownRAM028E_ = wram_[0x028E];   // $028E
    uint8_t& unknownRAM0B76_ = wram_[0x0B76];   // $0B76
    uint8_t& unknownRAM0E67_ = wram_[0x0E67];   // $0E67
    uint8_t& unknownRAM0E24_ = wram_[0x0E24];   // $0E24
    uint8_t& unknownRAM0F03_ = wram_[0x0F03];   // $0F03: CODE_0FD051 takes CODE_0FD096 when set
    uint8_t& levelPreviewImageToUse_ = wram_[0x0E21]; // $0E21
    uint8_t& playerCurrentPose_ = wram_[0x06D5]; // Player_CurrentPose -- $06D5
    // --- the player and the level engine (M2), declared as SMB1's Game.h
    // declares them: same WRAM, same names (Constants.h's rule).
    uint8_t& absoluteXSpeed_ = wram_[0x0700];   // $0700: |XSpeed|, what the acceleration tables are keyed on
    WramArray<6> addToScoreBuffer_{wram_ + 0x0145}; // RAM_SMB1_Level_ScoreSpr_AddToScoreBuffer $0145-$014A
    uint8_t& controllerABXYHeld_ = wram_[0x000A]; // RAM_SMB1_Global_ControllerABXYHeld $000A
    uint8_t& controllerLeftRightHeld_ = wram_[0x000C]; // RAM_SMB1_Global_ControllerLeftRightHeld $000C
    uint8_t& controllerUpDownHeld_ = wram_[0x000B]; // RAM_SMB1_Global_ControllerUpDownHeld $000B
    uint8_t& copyOfControllerABXYHeld_ = wram_[0x000D]; // RAM_SMB1_Global_CopyOfControllerABXYHeld $000D
    uint8_t& currentGravity_ = wram_[0x0709];   // $0709: this frame's downward acceleration
    uint8_t& enabledJoypadMask_ = wram_[0x0480]; // $0480: ANDed into every d-pad read ($FF once the level runs)
    uint8_t& fallingGravity_ = wram_[0x070A];   // $070A: the gravity used once the jump is released
    uint8_t& maximumXSpeed_ = wram_[0x0463];    // $0463: the most positive X speed allowed (signed)
    uint8_t& minimumXSpeed_ = wram_[0x045D];    // $045D: the most negative X speed allowed (signed)
    uint8_t& movementDirection_ = wram_[0x0046]; // $0046: the direction the player is actually moving
    uint8_t& otherPlayersCoinCount_ = wram_[0x0765]; // Player_OtherPlayersCoinCount -- $0765
    uint8_t& otherPlayersStartingScreen_ = wram_[0x0762]; // Player_OtherPlayersStartingScreen -- $0762
    uint8_t& playerCurrentPhysicsType_ = wram_[0x0028]; // RAM_SMB1_Level_Player_CurrentPhysicsType $0028 (0 ground, 1 jumping, 2 falling, 3 vine)
    uint8_t& playerDisableObjectInteractionFlag_ = wram_[0x0716]; // RAM_SMB1_Level_Player_DisableObjectInteractionFlag $0716
    uint8_t& playerFacingDirection_ = wram_[0x0202]; // RAM_SMB1_Level_Player_FacingDirection $0202 (1 right, 2 left)
    uint8_t& playerHitboxSizeIndex_ = wram_[0x048F]; // RAM_SMB1_Player_HitboxSizeIndex $048F
    uint8_t& playerIsDuckingFlag_ = wram_[0x0714]; // RAM_SMB1_Level_Player_IsDuckingFlag $0714
    uint8_t& playerSizeChangeAnimationFlag_ = wram_[0x070B]; // RAM_SMB1_Level_Player_SizeChangeAnimationFlag $070B
    uint8_t& playerSubXSpeed_ = wram_[0x0705];  // $0705: the fractional half of XSpeed
    uint8_t& playerSubYPos_ = wram_[0x041C];    // RAM_SMB1_Player_SubYPos $041C
    uint8_t& playerSubYSpeed_ = wram_[0x043C];  // RAM_SMB1_Player_SubYSpeed $043C
    uint8_t& playerWaitBeforeWarpingInPipe_ = wram_[0x06DE]; // RAM_SMB1_Player_WaitBeforeWarpingInPipe $06DE
    uint8_t& playerXPosHi_ = wram_[0x0078];     // RAM_SMB1_Player_XPosHi $0078
    uint8_t& playerXSpeed_ = wram_[0x005D];     // RAM_SMB1_Player_XSpeed $005D (signed)
    uint8_t& playerYPosHi_ = wram_[0x00BB];     // RAM_SMB1_Player_YPosHi $00BB
    uint8_t& playerYSpeed_ = wram_[0x00A0];     // RAM_SMB1_Player_YSpeed $00A0 (signed)
    WramArray<3> timerDigits_{wram_ + 0x07E9};  // Level_Timer digits -- RAM_SMB1_Level_TimerHundreds/Tens/Ones $07E9-$07EB
    uint8_t& underwaterLevelFlag_ = wram_[0x0704]; // RAM_SMB1_Level_UnderwaterLevelFlag $0704
    uint8_t& unknownRAM0256_ = wram_[0x0256];   // $0256: the player's OAM property/priority byte
    uint8_t& unknownRAM06FF_ = wram_[0x06FF];   // $06FF: this frame's scroll amount, from the physics
    uint8_t& unknownRAM0703_ = wram_[0x0703];   // $0703: the player is skidding
    uint8_t& unknownRAM0706_ = wram_[0x0706];   // $0706: the jump's minimum height before B can be released
    uint8_t& unknownRAM0707_ = wram_[0x0707];   // $0707: the Y page the jump started on
    uint8_t& unknownRAM0708_ = wram_[0x0708];   // $0708: the Y position the jump started at
    uint8_t& unknownRAM070C_ = wram_[0x070C];   // $070C: the animation-speed index (also the fireball's pose)
    uint8_t& unknownRAM070D_ = wram_[0x070D];   // $070D
    uint8_t& unknownRAM070E_ = wram_[0x070E];   // $070E: a springboard is compressing under the player
    uint8_t& unknownRAM0712_ = wram_[0x0712];   // $0712: the death jingle has already been requested
    uint8_t& unknownRAM0713_ = wram_[0x0713];   // $0713: the flagpole has been grabbed
    uint8_t& unknownRAM0746_ = wram_[0x0746];   // $0746: the level-end walk's sub-state
    uint8_t& unknownRAM0748_ = wram_[0x0748];   // $0748: blocks/coins that changed state this level
    uint8_t& unknownRAM0755_ = wram_[0x0755];   // $0755: the player's X within the screen, for the scroll trigger
    uint8_t& unknownRAM0775_ = wram_[0x0775];   // $0775: how far the screen scrolled this frame
    uint8_t& unknownRAM0778_ = wram_[0x0778];   // $0778
    uint8_t& unknownRAM077F_ = wram_[0x077F];   // $077F: other player's size
    uint8_t& unknownRAM0780_ = wram_[0x0780];   // $0780: other player's power-up
    uint8_t& unknownRAM0781_ = wram_[0x0781];   // $0781: other player's hard-mode flag
    uint8_t& unknownRAM0B7A_ = wram_[0x0B7A];   // $0B7A: the level engine is driving the controller, not the player
    uint8_t& unknownRAM0E4E_ = wram_[0x0E4E];   // $0E4E: the player is inside a pipe
    uint8_t& unknownRAM0EB6_ = wram_[0x0EB6];   // $0EB6: the integer part of this frame's X movement
    uint8_t& unknownRAM0EC3_ = wram_[0x0EC3];   // $0EC3: which pad the frame-advance debug reads
    uint8_t& vineScreenExitFlag_ = wram_[0x0758]; // RAM_SMB1_Player_VineScreenExitFlag $0758
    uint8_t& xAccelerationHi_ = wram_[0x0701];  // $0701: the integer half of this frame's X acceleration
    uint8_t& xAccelerationLo_ = wram_[0x0702];  // $0702: its fractional half
    uint8_t& playerXPosLo_ = wram_[0x0219];     // Player_XPosLo -- $0219, one before the sprite slots
    uint8_t& playerYPosLo_ = wram_[0x0237];     // Player_YPosLo -- $0237
    uint8_t& unknownRAM03AD_ = wram_[0x03AD];   // $03AD: the X to re-enter at
    uint8_t& unknownRAM03B8_ = wram_[0x03B8];   // $03B8: the Y to re-enter at
    uint8_t& unknownRAM0E40_ = wram_[0x0E40];   // $0E40
    uint8_t& unknownRAM0E41_ = wram_[0x0E41];   // $0E41
    WramArray<4> skidDustFrame_{wram_ + 0x0E42}; // SkidDustFrame -- $0E42-$0E45: CODE_0FE5A4's four puff counters
    WramArray<4> skidDustXPos_{wram_ + 0x0E46}; // SkidDustXPos -- $0E46-$0E49
    WramArray<4> skidDustYPos_{wram_ + 0x0E4A}; // SkidDustYPos -- $0E4A-$0E4D
    uint8_t& unknownRAM0711_ = wram_[0x0711];   // $0711: the frames the fireball-throw pose lasts
    WramArray<2> fireballState_{wram_ + 0x0033}; // $0033 (fireball slots) -- $0033/$0034: 0 free, 2 thrown, 1 flying, $80+ exploding
    uint8_t& unknownRAM02F7_ = wram_[0x02F7];   // $02F7: hides the breath bubbles
    uint8_t& unknownRAM06CE_ = wram_[0x06CE];   // $06CE: which fireball slot is thrown next
    uint8_t& blockSlotIndex_ = wram_[0x03F0];   // Level_BlockSlotIndex -- $03F0: which of the two bounce slots is next
    uint8_t& blocksThatChangedStateCounter_ = wram_[0x03F2]; // $03F2
    uint8_t& unknownRAM0EC4_ = wram_[0x0EC4];   // $0EC4: set in worlds 8 and D
    uint8_t& gameOverBlinkingCursorPos_ = wram_[0x0F06]; // $0F06
    uint8_t& blinkingCursorFrameCounter_ = wram_[0x0B78]; // $0B78
    uint8_t& attractDemoScriptIndex_ = wram_[0x0717]; // $0717
    uint8_t& attractDemoHoldCounter_ = wram_[0x0718]; // $0718
    uint8_t& unknownRAM0EDB_ = wram_[0x0EDB];   // $0EDB
    uint8_t& unknownRAM0B9A_ = wram_[0x0B9A];   // $0B9A
    uint8_t& unknownRAM0ED6_ = wram_[0x0ED6];   // $0ED6
    uint8_t& unknownRAM0F0B_ = wram_[0x0F0B];   // $0F0B
    uint8_t& unknownRAM00BA_ = wram_[0x00BA];   // $00BA
    uint8_t& unknownRAM0EC9_ = wram_[0x0EC9];   // $0EC9
    uint8_t& copyOfDisableSpriteOAMResetFlag_ = wram_[0x0722]; // $0722
    uint8_t& disableSpriteOAMResetFlag_ = wram_[0x001B]; // $001B (DP $0000, not $0700)
    uint8_t& unknownRAM15E5_ = wram_[0x15E5];   // $15E5
    uint8_t& unknownRAM1680_ = wram_[0x1680];   // $1680
    uint8_t& unknownRAM0E68_ = wram_[0x0E68];   // $0E68
    uint8_t& unknownRAM0096_ = wram_[0x0096];   // $0096
    // CODE_0D9714 and CODE_0D9755 read these straight out of page $02,
    // at the same addresses SMB1's RAM map names. They were $0E1B/$0E1D/
    // $0E20 here until M1's LevelGraphics unit -- copied from a stale
    // comment in SMB1's port rather than from SMBLL's own instructions,
    // and $0E1B is an indexed counter in SMBLL, so the old registration
    // also squatted on somebody else's byte.
    Le16 playerVRAMAddress_{wram_ + 0x0295};    // Player_VRAMAddress -- $0295-$0296
    Le24 playerGraphicsPointer_{wram_ + 0x028F}; // Player_GraphicsPointer -- $028F-$0291
    Le16 playerGraphicsUploadSize_{wram_ + 0x0293}; // Player_GraphicsUploadSize -- $0293-$0294
    Le24 graphicsUploadPointer_{wram_ + 0x0285}; // GraphicsUploadPointer -- $0285-$0287 (lo, hi, bank)
    Le16 graphicsUploadSize_{wram_ + 0x0288};   // GraphicsUploadSize -- $0288-$0289
    Le16 graphicsUploadVRAMAddress_{wram_ + 0x028A}; // GraphicsUploadVRAMAddress -- $028A-$028B

    // Layer 2 / Layer 3 scroll, flushed by the VBlank and the IRQ.
    uint8_t& unknownRAM0ED1_ = wram_[0x0ED1];   // $0ED1
    uint8_t& layer2XPosLo_ = wram_[0x0EFD];     // $0EFD
    uint8_t& layer2XPosHi_ = wram_[0x0EFE];     // $0EFE
    uint8_t& layer2YPosLo_ = wram_[0x0ED2];     // $0ED2
    uint8_t& layer2YPosHi_ = wram_[0x0ED3];     // $0ED3
    // Layer 3 cloud mode puts these on BG2, and the IRQ re-points BG3
    // below the split -- the same odd pairing SMB1 has.
    uint8_t& layer3XPosLo_ = wram_[0x0EEE];     // $0EEE
    uint8_t& layer3XPosHi_ = wram_[0x0EEF];     // $0EEF
    uint8_t& irqEnableFlag_ = wram_[0x0EDE];    // $0EDE
    uint8_t& unknownRAM0EDF_ = wram_[0x0EDF];   // $0EDF: the music CODE_0FD8F6 latches in area $07
    uint8_t& scanlineToTriggerIRQ_ = wram_[0x0EF2]; // $0EF2

    // Input, as the main loop keeps it. **These are one controller's two
    // halves, not two players** -- SMBLL's own RAM map names them
    // singular ($0FF4/$0FF6/$0FF8/$0FFA) and CODE_0D96A8 polls one port
    // into them: $4219's buttons into ControllerHold1 and $4218's into
    // ControllerHold2. CODE_0FD000 confirms the reading by merging
    // $0FF8's A/X bits into $0FF4 for the controller-type remap.
    //
    // SMB1's are per-player pairs ($0FF4 = P1, $0FF5 = P2) and its poll
    // runs twice; SMBLL's does not. The array-of-2 shape is kept only
    // because CODE_0FDEFE reads `$0FFA,x` with X from $0EC3, so index 1
    // is reachable by *some* other writer -- the poll below never writes
    // it. Settling who does is plan question 3, an M2 item.
    WramArray<2> controllerHold1_{wram_ + 0x0FF4}; // $0FF4/$0FF5
    WramArray<2> controllerPress1_{wram_ + 0x0FF6}; // $0FF6/$0FF7
    WramArray<2> controllerHold2_{wram_ + 0x0FF8}; // $0FF8/$0FF9
    WramArray<2> controllerPress2_{wram_ + 0x0FFA}; // $0FFA/$0FFB
    // The edge-detection masks are NOT a player pair: the ROM uses Hi for
    // the $4218 half and Lo for the $4219 half, of the same controller.
    uint8_t& p1CtrlDisableLo_ = wram_[0x0FFC];  // $0FFC
    uint8_t& p1CtrlDisableHi_ = wram_[0x0FFD];  // $0FFD

    // The RNG chain at CODE_0D807E ($07B7-$07BD) and the timer block.
    WramArray<7> randomBytes_{wram_ + 0x07B7};  // $07B7-$07BD
    uint8_t& unknownRAM07C7_ = wram_[0x07C7];   // RNGRoutineScratchRAM07C7 -- CODE_0D807E's feedback bit
    uint8_t& freezeSpritesTimer_ = wram_[0x0747]; // $0747
    uint8_t& genericTimer_ = wram_[0x0787];     // $0787
    WramArray<0x2C> timers0788_{wram_ + 0x0788}; // $0788-$07B3

    // Sound request mirrors ($1600-$1603), the echo shadows ($1604-$1607)
    // and the retry state CODE_048163 keeps beside them ($1608-$160F).
    uint8_t& soundCh1_ = wram_[0x1600];         // $1600
    uint8_t& soundCh2_ = wram_[0x1601];         // $1601
    uint8_t& musicCh1_ = wram_[0x1602];         // $1602
    uint8_t& soundCh3_ = wram_[0x1603];         // $1603
    WramArray<4> soundShadow1604_{wram_ + 0x1604}; // $1604-$1607: the last request written to each APU port
    uint8_t& unknownRAM1608_ = wram_[0x1608];   // $1608
    uint8_t& unknownRAM1609_ = wram_[0x1609];   // $1609
    WramArray<4> soundRetry160A_{wram_ + 0x160A}; // $160A-$160D: per-port retry counters
    uint8_t& unknownRAM160E_ = wram_[0x160E];   // $160E
    uint8_t& soundCh3PanToggle160F_ = wram_[0x160F]; // $160F: the $2143 pan bit, toggled per write
};

} // namespace Games::SMBLL
