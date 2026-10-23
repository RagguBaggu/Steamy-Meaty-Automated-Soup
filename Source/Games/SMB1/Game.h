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

namespace Games::SMB1 {

// The WRAM views (Games/Common/WramView.h) the RAM variables are declared as.
using Common::Le16;
using Common::Le24;
using Common::WramArray;

enum class Layer2Handler : uint8_t; // Layer2.cpp: the CODE_058000 object handlers

// Super Mario Bros. 1 as it runs inside Super Mario All-Stars, hand-
// translated from SMB1/Routine_Macros_SMB1.asm in the disassembly
// checkout (one 38k-line file: bank $03 = init/main loop/NMI/IRQ/level
// engine/player/sprites, $04 = HDMA/palettes/Layer 3/level pointers/
// cutscenes, $05 = Map16 generation/joypad/music/pause menu/animations/
// tileset upload). Launched by the SMAS shell's GameMode08 and returned
// from via SMAS_ResetToSMASTitleScreen -- see Games::SMAS::Cartridge.
//
// Translation rules (same as Games::SMAS::Boot):
// - SMB1 is INSIDE SMAS, so every `if ...(!ROM_SMB1_U|!ROM_SMB1_E|!ROM_SMB1_J)`
//   takes its `== $00` arm; the standalone-ROM arms (own reset/NMI
//   prologue, own SPC upload, own splash/file/world select) don't exist
//   here. USA is the `else` of the 112 PAL (`ROM_SMASW_E|ROM_SMAS_E|
//   ROM_SMB1_E`) and 36 Japanese ifdefs.
// - Anything the original keeps in WRAM that hardware or the shell also
//   touches stays in Bus WRAM at its original address, because DMA and
//   the shell read it there: the OAM buffer ($0800) + upper table ($0A00)
//   + tile-size buffer ($0C00), the palette mirror ($1000), the stripe-
//   upload tables ($1700/$1A00), the HDMA gradient tables ($1400-$15FF),
//   the Layer 1/2 tilemap queues ($7F0000/$7F2000), the Layer 2 tables
//   ($7E2000/$7ED000), the tile-behaviour map ($7F3000), the save buffer
//   ($7FFB00) and RAM_SMAS_Global_CurrentGameX2 ($7FFF00).
// - Every other RAM variable lives in bus WRAM too: each is a view onto
//   its real address (uint8_t&, Le16, Le24, WramArray -- see
//   Games/Common/WramView.h), declared below at that address and named
//   after its RAM_Map_SMB1.asm label, so this file is the RAM map. Every
//   byte has one home, so the original's address-range wipes (CODE_039F3E
//   clears WRAM pages 0-7 up to a bound, CODE_039ED8 clears $0300-$03FF,
//   ...) are plain WRAM fills (WipeWRAM), ReadRam/WriteRam are bus
//   accesses, and a Mesen memory dump compares directly with bus WRAM.
// - The original's main loop spins on the NMI-set $0154 flag and its NMI
//   handler skips the upload half when the main loop hasn't finished
//   (a lag frame). This port runs one main-loop iteration followed by the
//   full VBlank routine per RunFrame(), so $0154 never needs modelling.
// - DMA is done exactly as the original does it: the six $43n0-$43n6
//   register writes plus MDMAEN, with ROM sources resolving through the
//   bus's sparse ROM (Core/DMA.h, Core/Bus.h).
// - Level code runs with the direct page at $0700 (`TCD`), so a `$xx`
//   operand there is $07xx; the member comments give the absolute address.
//
// Status (M1 done, M2 in progress): the boot path, main loop, VBlank and
// IRQ, the fade, the title/level/game-over state machines, the shared
// level loader and all of its leaves (column pipeline, graphics,
// palettes, screen setup, text stripes, Layer 2) are translated -- SMB1's
// title screen, the level-preview screen and 1-1's first screen are
// verified byte-exact against the real ROM. The level engine
// (CODE_03AD74) and the player's own state machine and physics are
// translated too (Player.cpp, M2a). What is left before 1-1 is playable:
// SMB1_HandlePlayerLevelCollision's body (M2c -- only its prologue is
// here, so the player falls through the floor) and CODE_03F710 (M2d --
// the player has no graphics yet). The sprite engine is M3.
class Game {
public:
    Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);
    ~Game(); // takes its reskin off the ROM (Options::areaReskin)
    // Not in the cartridge (the editor's reskins, docs/EDITOR_PLAN.md E6):
    // the ROM address each byte of the palette mirror was last copied from
    // by the level's palette load, 0 for one that was not.
    const std::array<uint32_t, 0x200>& DebugPaletteSources() const { return paletteSource_; }

    // SMB1_InitAndMainLoop_Main -> SMASSMB1Reset (line 23), SMAS arm.
    void Init();
    // One iteration of the main loop (CODE_0381A9..CODE_0382D4, line 234)
    // followed by SMB1_VBlankRoutine (line 438).
    void RunFrame();
    // SMB1_IRQRoutine (line 711): the BG2/BG3 raster split.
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
    uint8_t LoaderSubState() const { return unknownRAM073C_; }
    uint8_t FrameCounter() const { return frameCounter_; }
    uint8_t CurrentWorld() const { return currentWorld_; }
    uint8_t CurrentLevel() const { return currentLevel_; }
    uint8_t FadeDirection() const { return fadeDirection_; }
    uint8_t ScreenDisplayMirror() const { return screenDisplayRegisterMirror_; }

    // Debug: scroll the level one metatile (16 px) to the right and run
    // the column pipeline for it -- the shape of the M2 scroll trigger
    // (CODE_03AE2C) without the player. Only meaningful once a level has
    // loaded (GameMode 1, state 3).
    void DebugScrollOneMetatile();

    // Debug: stage `tile` into the two-screen Map16 buffer at (column,
    // row) and bump it the way CODE_03E4C8 would, so the bounce sprite,
    // the coin and the brick shatter can be exercised without landing a
    // jump under a real block. `row` is a metatile row 0-12.
    void DebugBumpBlock(uint8_t column, uint8_t row, uint8_t tile);

    // The check catalogue's pickup scanner (Guest/SmbPickups.inc, used by
    // Tools/RandomizerCheck --scan-pickups): enter `area` as a pipe would,
    // with the world, level (the area-table index), level shown and hard
    // mode the level that reaches it has; then the column pipeline's next
    // column and its slot in the two-screen ring.
    void DebugEnterArea(uint8_t area, uint8_t world, uint8_t level, uint8_t display, bool hard);
    // A metatile as the player's collision takes it (Guest/SmbPlayerHost.inc),
    // for the schematics (RandomizerCheck --smb1-/--smbll-schematics) too.
    static Guest::Tile PlayerTileKind(uint8_t tile, bool water);
    // The VBlank routine on its own (the scanner's queues drained as a frame's would be).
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
    uint16_t DebugPipelineColumn() const;
    uint8_t DebugPipelineRingSlot() const;
    // The area and variant pickups are keyed on now (ReportPickup), for the check tints' harness.
    uint8_t DebugPickupArea() const { return static_cast<uint8_t>(pickupArea_ & 0x7F); }
    bool DebugPickupVariant() const { return pickupVariant_; }

    // Debug: set the player's power-up (0 small, 1 super, 2 fire) the way
    // the SMAS debug mode's A/X/B keys do in CODE_03B03E -- size and
    // power-up together, then the level palette rebuilt to match. For the
    // UI's Dev Tools; call between frames.
    void DebugSetPowerUp(uint8_t powerUp);
    // The guest player (R6) this level shows in its player's place, or null.
    Guest::PlayerEngine* DebugGuestPlayer() const { return guestPlayer_; }

    // Opt-in changes from the cartridge's behaviour (the app's Enhancements
    // menu). Every field defaults to the faithful behaviour, and the app
    // sets them from its settings before each frame -- the game never
    // reads a setting itself, so with all of them off the port stays
    // byte-exact against the cartridge.
    struct Options {
        // Big Mario falls straight away after breaking a brick, as on the
        // NES, instead of rising into the gap it leaves (see BreakBrick).
        bool nesBrickBounce = false;
        // The counted item box (docs/ITEM_BOX_PLAN.md): a Starman used from
        // this game's slot in another game's box waits for its next level,
        // which starts with star power; TakeStartEffectsUsed says it was taken.
        bool pendingStar = false;
        // Enhanced Save: every save also records the furthest world and
        // level reached in the file's port-only block
        // (Games/SMAS/EnhancedSave.h), which the shell's game select then
        // lets the player pick from, as it does for The Lost Levels.
        bool enhancedSave = false;
        // Forgiving Damage: a hit on fire Mario takes the flower and leaves
        // him super, as in later Mario games, instead of making him small.
        bool forgivingDamage = false;
        // The randomizer's level shuffle (docs/RANDOMIZER_PLAN.md §4): 32
        // entries, slot world * 4 + level -> the level played there, same
        // numbering. Empty: every slot plays its own level. See
        // Randomizer.cpp.
        std::vector<uint16_t> levelMap;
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
    // Debug, for a harness: SMB1's own sprite `id` in `slot` at world (x, y)
    // (Y high byte 1), as SpawnFromSpriteList fills a slot, then its init.
    void DebugSpawnSprite(uint8_t slot, uint8_t id, int x, int y);
    // Debug: the player collects a power-up of $020C type `type` (0/1 a
    // mushroom or flower, 2 a star), as CollectPowerup does from slot `slot`.
    void DebugCollectPowerup(uint8_t slot, uint8_t type);

    // A name for `size` bytes of WRAM at `address`, for the debug panel:
    // one per view below, generated by Tools/SmbllAlign/wram_names.py.
    struct RamVar {
        uint16_t address;
        uint16_t size;
        const char* name;
    };
    static const std::vector<RamVar>& RamMap();
    // Reads a byte of WRAM, the way a Mesen memory dump would show it.
    uint8_t DebugPeekRam(uint16_t address) const;
    // Debug: the same write, for staging a state a scripted run cannot
    // reach on its own (a kicked shell, say).
    void DebugPokeRam(uint16_t address, uint8_t value);

    // Debug: stage and then step CODE_04EE26 on its own, which is the
    // only way to see a world's Toad scene without playing that world's
    // castle to the end. `DebugStageToadScene` puts the pair sprite
    // where the cutscene would have left it and clears the scene's RAM
    // so the next step runs CODE_04FBA4; each `DebugStepToadScene(n)`
    // then sets the frame counter to `n` and runs one frame of the
    // scene. The RNG is left wherever the caller put it.
    void DebugStageToadScene(uint8_t world);
    void DebugStepToadScene(uint8_t frame);

private:
    bool exitToGameSelect_ = false; // TakeExitToGameSelect
    // --- RAM by address (RamMap.cpp) ---
    // Clears WRAM [begin, end] (inclusive), within $0000-$1FFF.
    void WipeWRAM(uint16_t begin, uint16_t end);

    // --- main loop pieces (Game.cpp) ---
    void PollJoypadInputs();          // SMB1_PollJoypadInputs (line 31059)
    void AdvanceRNG();                // the 7-byte LFSR at CODE_0381A9+
    void WriteSoundRequestsToAPU();   // CODE_048163 (line 19068)
    void DecrementTimers();           // CODE_038269..CODE_038293
    void ResetSpriteOAM();            // SMB1_ResetSpriteOAMRt (line 840)
    void CompressOAMTileSizeBuffer(); // ROUTINE_SMB1_CompressOAMTileSizeBuffer (line 35911)
    void VBlankRoutine();             // SMB1_VBlankRoutine (line 438)
    void UploadStripeImage(uint32_t pointer); // SMB1_UploadStripeImage (line 3300)
    void UploadOAMAndGraphics();      // CODE_039B2A (line 3226)
    void UploadPlayerGraphics();      // CODE_039BA2
    void ResetLayerPositions();       // CODE_04FDC4 (line 27046)
    void ClearLayer3Tilemap();        // CODE_0480AE (line 18982)
    void RunDMA(int channel, uint8_t parameters, uint8_t destination, uint32_t source, uint16_t size);
    void SetVRAMAddress(uint16_t wordAddress);

    // --- fades, wipes and shared helpers (GameModes.cpp) ---
    void FadeStep();                  // CODE_03C29E (line 9535)
    void ClearTilemapsAfterFadeOut(); // CODE_048000 (line 18905)
    void ClearOAMBuffer();            // CODE_03C343
    void HideMosaicFadeSprites();     // CODE_03C35C
    void ResetAfterFadeOut();         // CODE_03C36E
    void UploadSpriteGFX();           // SMB1_UploadSpriteGFX (line 24928)
    void HideAllSprites();            // CODE_0385F3 (line 868) incl. the $0E67 short form
    void HideAllSpritesUnconditionally(); // CODE_0385F8
    void ClearRAMPages(uint8_t upTo); // CODE_039F3E (line 3919)
    void UpdateTopScore();                      // CODE_05EE8B (line 35601)
    void CopyTopScoreFromSRAM();      // CODE_05C994 (line 31263)
    void LoadSaveBufferIntoPlayerRAM();// CODE_05C95B (line 31243)
    void CheckWhichControllersArePluggedIn(); // SMAS_CheckWhichControllersArePluggedIn (SMAS, line 2555)
    uint8_t SplitByTens(uint8_t value);       // CODE_03883A: tens into $E4, returns ones
    uint16_t StripeIndex() const;             // RAM_SMB1_Global_StripeImageUploadIndexLo/Hi
    void SetStripeIndex(uint16_t index);

    // --- game modes (GameModes.cpp) ---
    void ProcessGameMode();           // SMB1_ProcessGameMode (line 765)
    void GameMode00_TitleScreen();    // SMB1_GameMode00_TitleScreen (line 947)
    void GameMode01_Level();          // SMB1_GameMode01_Level (line 6188)
    void GameMode02_Cutscene();       // SMB1_GameMode02_Cutscene (line 1394)
    void GameMode03_GameOverScreen(); // SMB1_GameMode03_GameOverScreen (line 4144)

    // --- the end-of-castle cutscene (Cutscene.cpp): CODE_0388D0's two
    // state tables, DATA_0388EC (Toad) and DATA_0388FA (Peach), plus
    // their bank-$04 halves. ---
    void CutsceneStateDispatch();                  // CODE_0388D0
    void PeachCutscene_State01_LoadPeachGraphics();// line 1614 -> CODE_04DE54
    void ToadCutscene_State01_LoadToadGraphics();  // line 1620 -> CODE_04ECCA/CODE_04ED07
    void Cutscene_LatchWalkTarget();               // CODE_0389E8
    void Cutscene_WalkRight();                     // line 1641 (shared)
    void BumpCutsceneScrollFlag();                 // INC $0204
    uint8_t CutsceneScriptedInput();               // CODE_04DBDA: returns the buttons
    void QueueEndingGraphicsChunk();               // CODE_04DD55
    void StartEndingGraphicsUpload();              // CODE_04DE54
    void ToadCutscene_State03_WaitForToadToBreakOutOfBag(); // line 1713
    void ToadCutscene_State04_SayFamousLine();     // line 1729
    void ToadCutscene_FinishSpeech();              // CODE_038AD3's tail
    void PeachCutscene_State03_CheckIfPlayerIsSmall();        // line 1455
    void SpawnMushroomDuringPeachCutscene();                  // $04DE2D
    void PeachCutscene_State04_WaitForPlayerToFinishGrowing();// line 1471
    void PeachCutscene_State06_PreparePeachToStandUp();       // line 1493
    void PeachCutscene_State07_PeachRunsTowardsPlayer();      // line 1502
    void ProcessPeachMovement();                   // SMB1_ProcessPeachMovement ($04DC5F)
    void PeachCutscene_State08_InitializeCloseupImage();      // line 1515
    void LoadEndingPaletteAndText();               // CODE_04D860
    void BufferEndingText();                       // CODE_04D8C3
    void PeachCutscene_State09_ProcessCloseupImage();         // line 1527
    void DrawCloseupImage(uint8_t variant);        // $04DE94/$04DFC9/$04E0F6
    uint16_t EmitCloseupTiles(uint16_t source, uint16_t y, bool offsetByCharacter); // CODE_04DED5
    void DrawCutsceneHeart();                      // CODE_04DF64's tail
    void FixUpLuigiCloseupTiles();                 // CODE_04E221
    void ScrollEndingLayer3();                     // CODE_04FD43
    void EndingWaitForStart();                     // CODE_048600
    void BufferPushStartText();                    // CODE_04FD74
    void Cutscene_AddTimerToScore();               // line 1581 (shared)
    void Cutscene_Finish();                        // line 1795 (shared)
    void SetUpCutsceneWindow();                    // CODE_05DE63
    void FillCutsceneWindowTable();                // CODE_05E282
    void ArmCutsceneWindowHDMA();                  // CODE_05E21F
    void GrowCutsceneWindow();                     // CODE_04871F
    void DrawToadAndRelatedSprites();              // SMB1_DrawToadAndRelatedSprites ($04ED7A)
    void DrawCutscenePairColumn(uint16_t position, uint8_t y); // CODE_04FCFD
    void DrawPeachInFinalCastle();                 // CODE_04DCBB

    // --- Toad out of the bag (CutsceneToad.cpp): CODE_04EE26's seven
    // per-world scenes and the chassis they share. ---
    void DrawToadBreakingOutOfBag();               // CODE_04EE26
    void InitializeToadScene();                    // CODE_04FBA4 + DATA_04FBE4
    void AdvanceBagBreakout();                     // CODE_04FA7B + DATA_04FAA7
    void ToadJumpSoundOnce();                      // CODE_04FD66
    void StepToadLanding();                        // CODE_04FD29
    void FinishToadScene();                        // CODE_04F9D5
    void DrawToadPose(uint8_t pose, uint8_t band); // CODE_04F9FC
    void ApplyToadGravity();                       // the shared JSL CODE_03C18F
    void ToadScene_World1();                       // CODE_04EE61
    void ToadScene_World2();                       // CODE_04EEE4
    void ToadScene_World3();                       // CODE_04EF85
    void ToadScene_World3_DrawOne();               // CODE_04F017
    void ToadScene_World3_DrawThree();             // CODE_04F031
    void ToadScene_World3_ArmsWide(uint8_t band);  // CODE_04F091
    void ToadScene_World3_ArmsMid(uint8_t band);   // CODE_04F0ED
    void ToadScene_World3_ArmsNarrow(uint8_t band);// CODE_04F124
    void ToadScene_World4();                       // CODE_04F15A
    void ToadScene_World4_RaiseStack();            // CODE_04F1D7
    void ToadScene_World4_DrawBanner();            // CODE_04F2AB
    void ToadScene_World5();                       // CODE_04F3A1
    void ToadScene_World5_DrawSpin();              // CODE_04F586
    void ToadScene_World5_DrawFinale();            // CODE_04F412
    void ToadScene_World6();                       // CODE_04F5FA
    void ToadScene_World6_DrawJump(uint8_t band);  // CODE_04F6F9
    void ToadScene_World6_DrawSwim();              // CODE_04F74C
    void ToadScene_World7();                       // CODE_04F896
    void ToadScene_World7_Draw(uint8_t phase);     // CODE_04F8DC
    void EndingPauseMenuInitialize();              // CODE_04862A
    void EndingPauseMenuProcess();                 // CODE_048640
    void RestartInHardMode();                      // CODE_05EBAB

    // Game over (DATA_03A0B0).
    void GameOver_State00_InitializeRAM();         // $03A0B6
    void GameOver_State02_Process();               // CODE_03A0CF
    void DrawGameOverCursor();                     // CODE_03A142
    void GameOver_Confirm();                       // CODE_03A181
    void GameOver_StartNextTurn();                 // CODE_03A1EF
    void TwoPlayerGameOver();                      // CODE_03A1E4 -> CODE_048650

    // --- the pause menu and the save file (Pause.cpp) ---
    void CheckForPauseButton();        // CODE_038555 (line 781)
    void OpenPauseMenu();              // CODE_05DE82 (line 33899)
    void InitializePauseWindow();      // CODE_05DEB6
    void QueuePauseMenuGraphics();     // CODE_05DE25
    void QueueSpriteGraphicsRestore(); // CODE_05DE44
    void ProcessPauseMenu();           // CODE_05DE9D (line 33915) + DATA_05DEAE
    void PauseMenu_State00_OpenWindow();  // CODE_05E104
    void PauseMenu_State01_Menu();        // CODE_05DEE8
    void PauseMenu_State02_WaitToClose();  // CODE_05E200
    void PauseMenu_State03_CloseWindow(); // CODE_05E16E
    void FinishPauseMenu();               // CODE_05E1D1
    void RewriteWindowSpan();             // the shared tail of CODE_05E104/CODE_05E16E
    void DrawPauseMenuLetters();          // SMB1_DrawPauseMenuLetters ($05E04E)
    void DrawPauseMenuCursor();           // CODE_05E0D9/CODE_05DF5E
    void SaveGame();                      // SMB1_SaveGame_Main ($008ECF)
    void RecordEnhancedSaveProgress(uint8_t world, uint8_t level); // Options::enhancedSave
    void StoreSaveByte(uint16_t& index, uint16_t& checksum, uint8_t value); // SMB1_StoreDataToSaveFileAndUpdateTempChecksum
    void StoreTopScoreToSRAM();           // CODE_009041

    // Title screen (DATA_0386AC).
    void TitleScreen_State00_Initialize();      // CODE_039D91 (line 3738)
    void TitleScreen_State02_StartTitleMusic(); // CODE_039EBA (line 3882)
    void TitleScreen_State03_Menu();            // CODE_0386B4 (line 976)
    void TitleScreen_StartGame();               // CODE_0387D3 (line 1187)
    void TitleScreen_RestartTitle();            // CODE_0387C1
    void TitleScreen_ResetTopScore();           // CODE_0386E6
    bool TitleScreen_ReadDemoInput();           // CODE_038883 (line 1360): true = demo over (carry set)
    void SetCurrentWorld(uint8_t world);        // CODE_038846
    void BufferTitleScreenMenuCursor();         // CODE_038861 (line 1326)
    void BufferPlayerSelectMarker();            // CODE_038EBD (line 2340)
    void BufferTitleScreenLogo();               // CODE_038E7A.. (line 2294)

    // Level (DATA_03AD68).
    void Level_State00_InitializeLevelPreview(); // SMB1_Level_State00_InitializeLevelPreview (line 3793)
    void Level_State02_EnterLevel();             // CODE_039ED8 (line 3899)
    void Level_State03_Gameplay();               // CODE_03AD70 (line 6199)
    void Gameplay();                             // CODE_03AD74 (line 6203): the per-frame level engine
    uint8_t ReadLevelIDByte();                   // CODE_04C01F (line 23327)
    void LoadLevelID();                          // CODE_04C00B (line 23312)

    // --- The randomizer's level shuffle (Randomizer.cpp) ---
    // Not in the cartridge. While a level plays, the world/level counters
    // hold the *content's* coordinates, so every world check inside it
    // (maze loops, Bowser, the bonus rooms' exits, checkpoints) behaves as it
    // does at home; the slot is kept here and put back at each exit.
    struct RandoSlot {
        bool inContent = false; // the counters hold the content's coordinates
        uint8_t world = 0;      // the slot, while they do
        uint8_t display = 0;
    };
    bool RandoLevelShuffleOn() const;
    // Counters in slot coordinates -> the content's first area. True if it
    // translated (the caller reloads the level ID).
    bool RandoEnterSlot();
    // Options::slotAccess: the counters name a slot the file may not play
    // (not while they hold a content's coordinates: a death replays it).
    bool RandoSlotLocked() const;
    // Player 0 (current) or 1 (other): counters back to the slot, at the
    // level's last area, as the game's own exits expect.
    void RandoLeaveToSlot(int player);
    // The check catalogue: the level the counters name (the content's, in a
    // shuffled level) was left by the flagpole, the axe or a warp pipe.
    void ReportLevelClear();
    // What the "WORLD x-y" text shows for a player: the slot.
    uint8_t RandoShownWorld(int player) const;
    uint8_t RandoShownLevel(int player) const;
    // SaveGame: both players' slots into the counters, and back.
    void RandoSlotCountersForSave();
    void RandoRestoreAfterSave();
    uint8_t RandoFirstArea(uint8_t world, uint8_t display) const;
    uint8_t RandoMainArea(uint8_t world, uint8_t display) const;

    // --- A content pack's campaign (Campaign.cpp) ---
    // Not in the cartridge. Each player's place in Options::campaign; the
    // counters hold the content's coordinates while a level plays, as the
    // randomizer's do.
    struct CampaignSlot {
        bool in = false;        // in the campaign's worlds
        bool inContent = false; // the counters hold the place's content
        uint8_t world = 0, level = 0;
    };
    bool CampaignOn() const;
    // The level sources' `packLevel`: a test start's pack level, else the
    // campaign's (kCartridgeLevelOnly for its cartridge levels), else -1.
    int16_t QueryPackLevel() const;
    void CampaignNext(CampaignSlot& slot) const;
    // LoadLevelID: the place -> its content's counters. True if it did.
    bool CampaignEnter();
    // The flagpole: the place moved on (true inside: into its world's
    // fourth level, for the hidden 1-up); nothing: no campaign.
    std::optional<bool> CampaignFlagpole();
    void CampaignAtAxe();          // ReachedCastleAxe: the world counter -> what the world counts as
    bool CampaignCutsceneFinish(); // Cutscene_Finish: true when it moved the run on
    bool CampaignWarp(uint8_t world); // a warp to world `world`: the campaign's; true: reload the level ID
    void CampaignGameOver();       // GameOver_Confirm: a continue restarts the place's world
    void CampaignStart();          // TitleScreen_StartGame: the file's place, or game select's pick
    std::array<uint8_t, 2> CampaignPlace(const CampaignSlot& slot) const; // the file's world and level for it
    void CampaignSaveStart();      // SaveGame: the place into the file, and its counters
    void CampaignSaveEnd();
    void LoadLevelHeader();                      // CODE_04C041 (line 23349)
    void ApplyLevelSource();                     // not in the cartridge: Options::levelSource
    void SetGrowVineAtLevelEntranceFlag();       // CODE_04C10B
    uint8_t ComputeRightEdgeScreen();            // CODE_03AF0F (line 6421)

    // The shared level loader, CODE_038C25 (line 1975) -> DATA_038C2D,
    // stepping on $073C. Used by the title screen and every level.
    void LevelLoader();
    void LevelLoader_Sub00();         // CODE_038C4B
    void LevelLoader_Sub01_Palette(); // CODE_038C5D
    void LevelLoader_Sub02_StatusBarText(); // CODE_038C90
    void LevelLoader_Sub03_WorldNumber();   // CODE_038C98
    void LevelLoader_Sub04_PreviewText();   // CODE_038D0C
    void LevelLoader_Sub05_Wait();          // CODE_039220 (also sub 07)
    void LevelLoader_Sub06_LevelPreview();  // CODE_038D88
    void LevelLoader_Sub08_BufferColumns(); // CODE_038E44
    void LevelLoader_Sub09_ScreenSetup();   // CODE_038C7C
    void LevelLoader_Sub0A_BackAreaColor(); // CODE_038C87
    void LevelLoader_Sub0C_TitleLogo();     // CODE_038E72
    void LevelLoader_Sub0D_TitleMenu();     // CODE_038EFE
    void LevelLoader_Sub0E_Finish();        // CODE_038F1E
    void LevelLoader_InitializePreviewText(uint8_t which); // CODE_038DAA
    void LevelLoader_AdvanceAfterWait();    // CODE_039231
    void LevelLoader_GameOverText();        // CODE_038DDC
    void BufferWorldNumberStripe(uint16_t index, uint8_t world, uint8_t level, uint8_t hardMode); // the $7258 stripe shared by CODE_038C98/CODE_038D0C/CODE_0492E7

    // --- the column pipeline (LevelLoad.cpp): CODE_03A295 and everything
    // it reaches -- the object-stream decoder, the 47 SMB1_ExtObjXX
    // handlers, the alternate-object loader, the Map16 -> tile converter.
    void BufferLevelColumn();                   // CODE_03A295 (line 4445): one of the 8 pipeline steps + the Layer 2/3 triggers
    void ColumnPipelineStep(uint8_t index);     // CODE_03A300 -> DATA_03A305
    void AdvanceColumnPosition();               // CODE_03A315
    void LayColumnFramework();                  // CODE_03A436 (line 4586): scenery, decorations, ground, then the objects
    void DecodeObjectStream();                  // CODE_03A5CC (line 4829): the 5 object slots over the current column
    void SkipObject();                          // CODE_03A675
    void ProcessObject(uint8_t slot);           // CODE_03A693
    void DispatchExtendedObject(uint8_t index, uint8_t slot); // CODE_03A7B3 -> DATA_03A7C9 + SMB1_ExtObj00..2E (lines 5186-6015)
    void StoreColumnRun(uint8_t tile, uint8_t row, uint8_t count); // CODE_03AC78 (line 6015): the "don't overwrite" filter
    bool ClaimObjectSlot(uint8_t slot, uint8_t size);   // CODE_03ACB6: true = newly claimed (carry set)
    uint8_t ReadObjectHeader(uint8_t slot);             // CODE_03ACC2: row -> $07, returns the size nibble
    bool ReadObjectHeaderAndClaimSlot(uint8_t slot, uint8_t& size); // CODE_03ACB3
    uint8_t ObjectXPositionInScreen() const;    // CODE_03ACE0
    uint8_t ObjectYPosition() const;            // CODE_03ACE8
    uint16_t Map16BufferOffset(uint8_t column) const; // CODE_03ACF6: $06A0 -> offset into $0500
    void CopyColumnToMap16Buffer(uint16_t offset);    // CODE_03A59F
    bool FindFreeSpriteSlotFromStart(uint8_t& slot); // CODE_03AA5E (slot = 8 when none)
    bool FindFreeSpriteSlotFromEnd(uint8_t& slot);   // CODE_03AA6B
    void RemoveSpritesOfID(uint8_t id);         // CODE_03A885
    void InitializePiranhaPlant(uint8_t slot);  // SMB1_NorSpr00D_PiranhaPlant_InitializationRt (line 10944)
    void ClearLevelDataForEnding();             // CODE_048817 (line 19823)
    void ConvertColumnToTiles();                // CODE_03923A (line 2766): one 8px half-column -> the $1A02 stripe
    void BufferWaterSurfaceStripe();            // CODE_048D71
    void LoadAlternateObject(uint16_t index, uint8_t slot); // CODE_048E15 (line 20440) -> DATA_048E43 handlers
    uint8_t ReadAlternateObjectHeader(uint8_t slot);   // CODE_0491C0
    uint8_t ReadLevelData(uint16_t index) const;       // LDA [RAM_SMB1_Level_LevelDataPtrLo],y
    uint16_t ObjectSlotIndex(uint8_t slot) const;      // $1305,x (word per slot)
    void SetObjectSlotIndex(uint8_t slot, uint16_t index);
    uint8_t ColumnTile(uint8_t row) const;             // $06A1,x (reads past row 12 return 0)
    void SetColumnTile(uint8_t row, uint8_t tile);     // $06A1,x (writes past row 12 are dropped)
    uint8_t ReadRam(uint16_t address) const;           // WRAM by address (a bus read)
    void WriteRam(uint16_t address, uint8_t value);

    // --- the Layer 2 background (Layer2.cpp) ---
    void GenerateLayer2Map();                   // CODE_058000 (line 27078): command stream -> $7ED000 cells
    void Layer2SideCommand(uint16_t id);        // CODE_058F19 -> DATA_058F25
    void Layer2ModifyCaveBG();                  // CODE_058E85
    void Layer2Object(Layer2Handler handler);   // the per-area handlers (DATA_0580E1 tables)
    uint8_t L2TransformHillTile(uint8_t v, uint16_t x); // CODE_058874
    template <typename NextRow, typename Transform>
    void L2WalkRuns(uint32_t table, uint16_t y, uint16_t x, NextRow onNextRow, Transform transform); // the $00/$FE/$FF run walker
    uint8_t L2Cell(int32_t offset) const;       // RAM_SMB1_Global_Layer2BGData[x]
    void SetL2Cell(int32_t offset, uint8_t value);
    void SetL2Cell16(int32_t offset, uint16_t value);
    static void L2NextCell(uint16_t& x);        // the "next column, wrapping to the next screen" idiom
    void L2FillColumnAllScreens(uint16_t x, uint16_t value, bool wide); // CODE_058EDC
    void GenerateLayer2Map16();                 // SMB1_GenerateLayer2Map16 (line 29399): cells -> $7E2000 tiles
    void ResetLayer2ColumnQueue();              // CODE_049B96: column pointers for the current position
    void BufferLayer2Column();                  // CODE_049B35 (line 21860): the pipeline's trigger
    void EmitLayer2Columns();                   // CODE_049BBC (line 21963): 4/8 tile columns into the $7F0002 queue

    // --- graphics, palettes and screen setup (LevelGraphics.cpp) ---
    void UploadTilesetGraphics();               // CODE_05E702 (line 34863) + DATA_05E72C companions (+ the M1 animated-tiles frame 0)
    void UploadTilesetGraphicsRt(uint8_t index);// SMB1_UploadTilesetGraphicsRt (line 34995)
    void ClearTilemapsForPreview();             // CODE_0480EF (line 18927), quirks included
    void InitializeLevelIntroPosition();        // CODE_03F98F (line 17941): $0E21/$0E22 from the world table, park the scroll in $9B-$9D
    void DrawLevelPreviewSprites();             // SMB1_DrawLevelPreviewSprites (line 17763)
    void DrawPreviewSpriteRow(uint16_t parkFrom); // CODE_03F885 (line 17785)
    bool SetUpPreviewSprite(uint8_t slot, uint16_t entry); // CODE_03F922 (line 17876)
    void DrawHammerAbovePreviewBro(uint8_t slot);         // CODE_03FB36
    void DrawFireworksInPreview(uint8_t slot);            // CODE_03FA6E (line 18055)
    void DrawLakituAboveSpinyInPreview(uint8_t slot);     // SMB1_DrawLakituAboveSpinyInLevelPreview (line 18004)
    // --- palette animations (LevelGraphics.cpp) ---
    void HandlePaletteAnimations();        // SMB1_HandlePaletteAnimations ($05E410)
    void QuestionBlockPaletteAnimation();  // CODE_05E492
    void BonusRoomPaletteAnimation();      // CODE_05E4C9
    void CavePaletteAnimation();           // CODE_05E4F6
    void ThunderEffect();                  // CODE_05E5D8

    void UpdateUnderwaterWaveTable();                     // CODE_0488BF (line 19909)
    void LoadLevelPreviewGraphics();            // CODE_0492E7 (line 21065)
    void PrimeLayer2();                         // CODE_0494EA
    void InitializeLevelScreen();               // CODE_04956B (line 21380)
    void BuildLevelPalette();                   // CODE_0495E2 (line 21407): ends with UpdateEntirePaletteFlag = 1, INC $073C
    void BufferLayer3CloudRows();               // CODE_048C85 + CODE_048B49 -- M4
    void ExpandTileBehaviorMap();               // CODE_04973C (line 21617) -> $7F3000
    void SetLevelPalette();                     // CODE_049A88 (line 21762)
    bool SetLevelPaletteIfNotPending();         // CODE_049A7D: false while $0E22 is set
    void InitializeGradientHDMA(uint8_t index); // SMB1_InitializeGradientHDMA (line 19188): $FF = off, 2 = underwater (+ window)
    void SetLevelMusic();                       // SMB1_SetLevelMusic (line 31181)

    // --- text, digits and the title logo (LevelText.cpp) ---
    void BufferStatusBarText(uint8_t which);    // CODE_039109 (line 2575) + CODE_039150/0391AF/0391E7 + CODE_048895
    void BufferScoreDigitsEntry(uint8_t a);     // CODE_039C9A: one of the six digit stripes
    void BufferScoreDigits(uint8_t which);      // CODE_039C8F (line 3437): two entries from a packed nibble pair
    void BufferScoreStripe(uint8_t which);      // CODE_03BD6C: BufferScoreDigits + leading-zero blanking
    void BufferScoreStripeForCharacter();       // CODE_03BD66
    void BufferGameOverText();                  // CODE_0491DD (line 20935): the game-over screen image
    void BufferGameOverPlayerText();            // CODE_038E1B: one-player game-over text (DATA_03903D)
    void BufferTwoPlayerGameOverText();         // CODE_0486DF: two-player game-over text (DATA_0486FD)
    void BufferLayer3Tilemap();                 // SMB3_BufferLayer3Tilemap (line 20021): the Layer 3 trigger (CODE_048C77 + the body)
    void BufferLayer3TilemapBody();             // CODE_048B49/CODE_048B59: the body without the position setup
    void ComputeLayer3Column();                 // CODE_048C77: $F3/$F4 from CurrentLayer3XPos + $120
    void Layer3ColumnVRAMAddress();             // CODE_048C85: $F3 = page ($58/$5C), $F4 = $80 + column
    void BufferLayer3CloudTilemap();            // SMB3_BufferLayer3CloudTilemap (line 20060): two cloud columns into the $7F2002 queue
    void BufferAnimatedWaterSurfaceTiles();     // SMB1_BufferAnimatedWaterSurfaceTiles (line 20139): the rippling water surface
    void LevelTileAnimations();                 // SMB1_LevelTileAnimations ($05E685, line 34792): the per-frame ?-block/coin and water-surface graphics requests

    // --- the level engine (Player.cpp): CODE_03AD74 and everything the
    // player itself reaches -- the 13-state player machine, the four
    // physics handlers, the scroll trigger, the screen-position and
    // offscreen bookkeeping, the level timer and the score adder.
    void ApplyControllerTypeRemap();            // CODE_05C860 (line 31102)
    void PlayerStateMachine();                  // CODE_03AF21 (line 6441) -> DATA_03AF28
    void PlayerState00_EnterLevelSetup();       // CODE_039FBD (line 4024)
    void PlayerState01_ClimbVine();             // CODE_03B1E3
    void PlayerState02_EndOfVineClimb();        // CODE_03B233
    void PlayerState03_InPipe();                // CODE_03B205
    void PlayerState04_GrabbedFlagpole();       // CODE_03B309
    void PlayerState05_LevelEndWalk();          // CODE_03B32B
    void PlayerState06_ShowLevelIntro();        // CODE_03A060 (line 4101)
    void PlayerState07_EnterLevel();            // CODE_03AF42
    void PlayerState08_Normal();                // CODE_03AFF4
    void PlayerState09_Grow();                  // CODE_03B26E
    void PlayerState0A_Shrink();                // CODE_03B280
    void PlayerState0B_Dead();                  // CODE_03B2A4
    void PlayerState0C_SizeChangeTail();        // CODE_03B2BA
    void DriveControllerFromEngine(uint8_t buttons); // CODE_03AFEA
    void PlayerNormalBody();                    // CODE_03AFF7: the shared tail of states 08/0A/0B
    void FinishSizeChange();                    // CODE_03B2AE
    void TriggerScreenExit();                   // CODE_03B1FD
    void FadeOutAndRestartState();              // CODE_03B248
    void LoadNextSublevel();                    // CODE_03B368
    void WalkIntoPipe();                        // CODE_03B259
    void MovePlayerY(uint8_t delta);            // CODE_03B22B
    void RunPlayerPhysics();                    // CODE_03B373
    void SetJumpAndGravityValues();             // CODE_03B4AD
    void PlayerPhysics00_OnGround();            // SMB1_PlayerPhysics00_OnGround (line 7112)
    void PlayerPhysics01_Jumping();             // CODE_03B3C3
    void PlayerPhysics01_JumpBody();            // CODE_03B3E1: what both airborne handlers share
    void PlayerPhysics02_Falling();             // CODE_03B3BA
    void PlayerPhysicsAirborneTail();           // CODE_03B3FC: where the falling handler joins the jump body
    void PlayerPhysics03_ClimbingVine();        // SMB1_PlayerPhysics03_ClimbingVine (line 7185)
    void UpdateSkidState();                     // CODE_03B5F0
    void AccelerateHorizontally(uint8_t held);  // CODE_03B62B
    uint8_t UpdateXPosition(uint8_t slot);      // CODE_03C0BC/CODE_03C0C2: returns the scroll amount
    void ApplyPlayerGravity();                  // CODE_03C105 -> CODE_03C164
    void UpdateYPosition(uint8_t slot, uint8_t applyFriction, uint8_t accel, uint8_t friction, uint8_t maxSpeed); // CODE_03C193
    void ScrollLevel();                         // CODE_03AE4E
    void ScrollScreenBy(uint8_t amount);        // CODE_03AE82: ScrollLevel's second half
    void ClampPlayerToScreenEdges();    // CODE_03AED8
    void TriggerColumnPipeline();               // CODE_03AE2C: the tail of CODE_03AD74
    void ComputeScreenPosition(uint8_t slot, uint8_t entry);  // CODE_03FD58, reached via CODE_03FD13 and friends
    void ComputeOffscreenFlags(uint8_t slot, uint8_t entry);  // CODE_03FDDB, reached via CODE_03FD9C and friends
    uint8_t ComputeHorizontalOffscreenBits(uint8_t slot);     // CODE_03FE1E
    uint8_t ComputeVerticalOffscreenBits(uint8_t slot);       // CODE_03FE62
    uint8_t RefineOffscreenIndex(uint8_t distance, uint8_t limit, uint8_t bias, uint8_t fallback,
                                 int y) const;                // CODE_03FE97
    void ComputeHitbox(uint8_t slot, uint8_t entry);          // CODE_03EA2D
    void DecrementLevelTimer();                 // CODE_03B7DE
    void AddToScore(uint8_t digitOffset);       // CODE_039D06 (line 3662)
    void GivePlayerCoin();                      // CODE_03BD34
    void AddScoreAndBufferStripe();             // CODE_03BD5D
    void HurtOrKillPlayer();                    // CODE_03DF52 (line 14119)
    void ApplyStarPowerPalette(uint8_t step);   // CODE_03B2C4
    void SetPlayerColorMath();                  // CODE_03B2FD
    bool SwapToOtherPlayer();                   // CODE_03A22B (line 4365): true = carry set (no swap happened)
    void StartNextLevelAfterDeath();            // CODE_03A204
    // Slot-indexed reads/writes of the parallel player+sprite tables
    // ($0219,x and friends). Slot 0 is the player, 1-9 the normal
    // sprites; the player's bytes and the sprite tables are the same
    // WRAM table, read and written by address.
    uint8_t SlotRead(uint16_t base, uint8_t slot) const { return ReadRam(static_cast<uint16_t>(base + slot)); }
    void SlotWrite(uint16_t base, uint8_t slot, uint8_t value) { WriteRam(static_cast<uint16_t>(base + slot), value); }

    // --- player/level collision (Collision.cpp) ---
    void HandlePlayerLevelCollision();          // SMB1_HandlePlayerLevelCollision (line 14698)
    uint8_t ProbeLevelTile(uint8_t probe, uint8_t horizontal, uint8_t slot = 0); // CODE_03EB83 (line 16053)
    static uint8_t TileClass(uint8_t tile);     // CODE_03E71D
    static bool TileAtOrAboveBumpLimit(uint8_t tile);  // CODE_03E6FB (DATA_03E6F7)
    static bool TileAtOrAboveLandLimit(uint8_t tile);  // CODE_03E706 (DATA_03E702)
    bool IsCoinTile(uint8_t tile);              // CODE_03E70D (also asks for the sound)
    static bool IsClimbableTile(uint8_t tile);  // CODE_03E5FA
    static bool IsSpringboardTile(uint8_t tile);// CODE_03E61A
    void StartSpringboard(uint8_t tile);        // CODE_03E601
    void EnterPipeSideways();                   // CODE_03E486
    void EnterPipeDownwards();                  // CODE_03E625
    void PushPlayerOutOfWall();                 // CODE_03E6B5
    void GrabFlagpole(uint8_t tile);            // CODE_03E526
    void CollectCoinTile();                     // CODE_03E4C8
    void EraseCollidedTile();                   // CODE_03E514
    void ReachedCastleAxe();                    // CODE_03E4D1
    void QueueErasedTileStripe(uint8_t x = 0);  // CODE_039380; x = the X register it parks in $00
    void QueueRevertedBlockStripe(uint8_t tile, uint8_t x = 0); // CODE_03939B/CODE_03939D
    void BufferChangedBlockStripe(uint8_t group, uint8_t x = 0); // CODE_0393CE (line 2970)
    void BufferStripeAtAddress(uint16_t address, uint8_t group); // CODE_039400
    void AdvanceStripeIndex();                  // CODE_0393BF

    // --- the player's pose, OAM and graphics upload (PlayerGraphics.cpp) ---
    void UploadPlayerPose();                    // CODE_03F710 (line 17569)
    void DrawPlayerAndHideOffscreenTiles();     // CODE_03F7BE..CODE_03F859
    uint8_t ComputePlayerPose();                // CODE_03FBA2 (line 18196)
    uint8_t ComputeSizeChangePose();            // CODE_03FC60 (line 18327)
    uint8_t SimplePose(uint8_t frame);          // CODE_03FBDE
    uint8_t AnimatedPose(uint8_t frame, uint8_t frameCount); // CODE_03FC1F/CODE_03FC13
    uint8_t ApplySizeToPose(uint8_t frame);     // CODE_03FC41
    uint8_t PoseWithSubFrame(uint8_t subFrame, uint8_t index); // CODE_03FC80
    void DrawPlayerTiles(uint8_t rows);         // CODE_03FB58 (line 18160): also sets $0755
    uint16_t DrawPlayerTileRows(uint8_t tileIndex, uint16_t oamOffset); // CODE_03FB7E, the loop alone (returns Y)
    void WriteOAMTilePair(uint16_t y, uint8_t leftTile, uint8_t rightTile); // CODE_03FF4E
    void SetupPlayerGraphicsUpload();           // CODE_04D800 (line 23487)
    void CopyPlayerOAMForPipe();                // CODE_03FCB6 (line 18370)
    void RunSkidDustAnimation();                // CODE_05D7A1 (line 33060)
    uint8_t PlaceSkidDustPuff(uint8_t index);   // CODE_05D815: returns the puff's Y, as A

    // --- player fireballs and breath bubbles (Fireballs.cpp) ---
    void ProcessPlayerFireballsAndBreath();     // CODE_03B680 (line 7599)
    void ProcessPlayerFireball(uint8_t slot);   // SMB1_ProcessPlayerFireballs.Main ($03B6E6)
    void FireballLevelCollision(uint8_t slot);  // CODE_03E946
    static bool IsPassthroughTile(uint8_t tile); // CODE_03E933: the five tiles sprites and fireballs fall through
    void ClampHitboxToScreen(uint8_t slot);     // CODE_03EA6F
    bool HitboxesOverlap(uint8_t slotA, uint8_t slotB);  // CODE_03EAB9 (SMB1_CheckForContact)
    void FireballEnemyCollision(uint8_t slot);  // CODE_03DC70
    void DrawBouncingFireball(uint8_t slot);    // SMB1_DrawBouncingPlayerFireball ($03F443)
    void DrawExplodingFireball(uint8_t slot);   // SMB1_DrawExplodingPlayerFireball ($03F4A8)
    void MovePlayerBreathBubble(uint8_t slot);  // CODE_03B780
    void RaisePlayerBreathBubble(uint8_t slot); // CODE_03B7BF
    void StartPlayerBreathBubble(uint8_t slot); // CODE_03B793
    void DrawPlayerBreathBubble(uint8_t slot);  // SMB1_DrawPlayerBreathBubbleSprite ($05E2FB)

    // --- the flagpole, the walk into the castle and the 1up (LevelEnd.cpp) ---
    void ProcessFlagpole();                     // CODE_03B8F5 (line 7978)
    void DrawFlagSpriteTile(uint8_t slot);      // SMB1_DrawFlagSpriteTile ($05EAF1)
    bool LevelEndWalkStep();                    // CODE_05CBE5 (line 31572): true = keep walking right
    void DarkenSpritePaletteStep();             // CODE_05CC6C
    void GiveExtraLife();                       // CODE_048596 (line 19490)

    // --- bumping a block, and the bounce/coin sprites it makes (Blocks.cpp) ---
    void BumpBlock(uint8_t tile);               // CODE_03BE7D (line 8847)
    void SpawnBlockBounceSprite(uint8_t slot);  // CODE_03BF15
    void BumpItemBlock(uint8_t slot);           // CODE_03BF34
    void BreakBrick(uint8_t slot);              // CODE_03BFA9
    void CollectCoinAboveBumpedBlock(uint8_t slot); // CODE_03BFCE
    void StartBrickShatter(uint8_t slot);       // CODE_03BFF5
    static bool FindBumpableBlockTile(uint8_t tile, uint8_t& index); // CODE_03BF9D (DATA_03BF8F)
    void SpawnPowerupFromBlock(uint8_t slot);   // CODE_03BD88
    void InitializePowerupSprite();             // SMB1_NorSpr02E_Powerup_InitializationRt
    void ProcessBouncedBlockSprite(uint8_t slot);   // CODE_03C027 (line 9104)
    void RevertBouncedBlocks();                 // CODE_03C08C
    void ApplyBounceSpriteGravity(uint8_t slot);// CODE_03C15B
    void ComputeBounceSpritePositions(uint8_t slot);  // CODE_03FD40
    void DrawBumpedBlockSprite(uint8_t slot);   // CODE_03F358
    void DrawBrickShatterSprites(uint8_t slot); // CODE_03F3AC
    void ProcessCoinAndHammerSprites();         // CODE_03BCC1 (line 8569)
    uint8_t FindFreeCoinSlot(bool& carry);      // CODE_03BCAF
    void SpawnCoinSpriteFromBounce(uint8_t slot);   // CODE_03BC61
    void SpawnCoinSpriteFromBlock(uint8_t slot);    // CODE_03BC7B
    void StartCoinSprite(uint8_t coinSlot, uint8_t blockSlot); // CODE_03BC96
    void QueueCoinScoreSprite(uint8_t slot);    // CODE_05DCC9
    void DrawSpinningCoinSprite(uint8_t slot);  // SMB1_DrawSpinningCoinSprite ($05DCEB)
    void DrawSettlingCoinSprite(uint8_t slot, uint32_t y); // CODE_05DBC6
    void DrawCoinScorePopup();                  // CODE_05DB49
    void SpawnCastleTilesWithPriority();        // SMB1_SpawnCastleTilesWithPriority ($048CEE)

    // --- the normal-sprite engine's spine (Sprites.cpp) ---
    void ProcessNormalSprite(uint8_t slot);     // CODE_03C3B0 (line 9686)
    void CheckLevelLoopBack();                  // CODE_03C43C: the W4-4/W7-4/W8-4 maze check
    void RestartLevelLoop(uint8_t entry);       // CODE_03C3F5: shift everything back four screens
    void SpawnFromSpriteList(uint8_t slot);     // CODE_03C4C7/CODE_03C4DA: the sprite-list parser
    void SpawnMultipleSprites(uint8_t id);      // CODE_03CB2B: the $37-$3E "two/three of these" entries
    void FinishSpriteListEntry();               // CODE_03C5F1: decides by re-reading the entry
    void AdvanceSpriteListEntryWide();          // CODE_03C5FC: past a three-byte $XE entry
    void AdvanceSpriteListEntry();              // CODE_03C5FF: past a two-byte entry
    void ApplySublevelChangeEntry();            // CODE_03C5D3: the $XE entry that redirects a sublevel
    void SpawnRandomlyGeneratedSprite(uint8_t slot); // CODE_03C5B6
    void InitializeSprite(uint8_t slot);        // CODE_03C60B -> DATA_03C62F
    void RunSpriteMain(uint8_t slot);           // CODE_03CCA8 -> DATA_03CCC4
    void RunWalkerSpriteMain(uint8_t slot);     // SMB1_NorSprXXX_Sprites00To14_MainRt ($03CD12)
    void DispatchWalkerSpriteMain(uint8_t slot);// CODE_03CD37 -> DATA_03CD48
    void EraseSprite(uint8_t slot);             // CODE_03CDE2 (with the $07A2 clear)
    void EraseSpriteKeepingTimer(uint8_t slot); // CODE_03CDE5
    void EraseAllSprites();                     // CODE_03D56B
    void SpriteWalkerMain(uint8_t slot);        // CODE_03CF08: every ID $00-$06/$12 shares this
    void ClearSpriteYSpeed(uint8_t slot);       // CODE_03C726
    void InitWalkingEnemy(uint8_t slot);        // CODE_03C6D3 (DATA_03C6D1)
    void InitSpriteHitboxAndDirection(uint8_t slot, uint8_t hitbox); // CODE_03C71D/CODE_03C71F
    void ApplySpriteGravity(uint8_t slot, uint8_t accel, uint8_t maxSpeed); // CODE_03C14C -> CODE_03C164
    uint8_t MoveSpriteHorizontally(uint8_t slot); // CODE_03C0B5: returns the pixels moved
    // SMB1_CheckPlayerPositionRelativeToSprite_X. Also leaves the low
    // byte in $00 (scratch00_) and its carry in playerRelativeCarry_,
    // both of which callers read back.
    int8_t PlayerXRelativeToSprite(uint8_t slot);

    // --- the per-enemy routines of DATA_03C62F/DATA_03CD48
    //     (SpritesEnemies.cpp) ---
    void InitHammerBro(uint8_t slot);           // SMB1_NorSpr005_..._InitializationRt
    void InitBulletBill(uint8_t slot);          // SMB1_NorSpr008_..._InitializationRt
    void InitSwimmingCheepCheep(uint8_t slot);  // SMB1_NorSpr00A/00B_..._InitializationRt
    void InitPodoboo(uint8_t slot);             // CODE_03C6A4 (also each jump)
    void InitPiranhaPlant(uint8_t slot);        // SMB1_NorSpr00D_..._InitializationRt
    void InitBouncingParakoopa(uint8_t slot);   // SMB1_NorSpr00E_..._InitializationRt
    void InitVerticalParakoopa(uint8_t slot);   // SMB1_NorSpr00F_..._InitializationRt
    void InitHorizontalParakoopa(uint8_t slot); // CODE_03C700
    void InitLakitu(uint8_t slot);              // SMB1_NorSpr011_..._InitializationRt
    void ResetLakitu(uint8_t slot);             // CODE_03C74E -> CODE_03CBFA (hitbox 3)
    void InitGeneratorSprite(uint8_t slot);     // CODE_03CBB5 -> DATA_03CBCC
    void InitRemoveGenerators(uint8_t slot);    // SMB1_NorSpr018_..._InitializationRt
    void ThrowSpinyFromLakitu(uint8_t slot);    // CODE_03C768
    uint8_t ChaseSpeedTowardsPlayer(uint8_t slot, const uint8_t (&speeds)[3]); // CODE_03D420
    void HammerBroMain(uint8_t slot);           // SMB1_NorSpr005_..._MainRt
    // CODE_03CEC7 and CODE_03CEE9, the two halves of the Hammer Bro's
    // tail. CODE_03E894 jumps straight into the first of them when a
    // thrown Hammer Bro hits a block, which is why they are separate.
    void HammerBroStartHop(uint8_t slot, uint8_t jumpSpeed, uint8_t downwards);
    void HammerBroWalk(uint8_t slot);
    bool SpawnThrownHammer(uint8_t slot);       // SMB1_SpawnThrownHammerRt
    void ProcessHammerSprite(uint8_t slot);     // CODE_03BBC5
    void DrawHammerSprite(uint8_t slot);        // SMB1_DrawHammerSprite ($05DD58)
    void HammerPlayerContact(uint8_t slot);     // CODE_03DDBE
    void BlooperMain(uint8_t slot);             // SMB1_NorSpr007_..._MainRt
    void BlooperFloat(uint8_t slot, bool carry);            // CODE_03D07B
    void BulletBillMain(uint8_t slot);          // SMB1_NorSpr008_..._MainRt
    void SwimmingCheepCheepMain(uint8_t slot);  // SMB1_NorSpr00A/00B_..._MainRt
    void PodobooMain(uint8_t slot);             // SMB1_NorSpr00C_..._MainRt
    void DrawPodobooLavaSplash(uint8_t slot);   // CODE_05D614
    void DrawPodobooFlameTiles(uint8_t frame, uint8_t tile, uint16_t screenX,
                               uint32_t oam);   // CODE_05D73C
    void DrawPodobooSplashTiles(uint8_t slot);  // CODE_05D69D
    void PiranhaPlantMain(uint8_t slot);        // SMB1_NorSpr00D_..._MainRt
    void BouncingParakoopaMain(uint8_t slot);   // SMB1_NorSpr00E_..._MainRt
    void VerticalParakoopaMain(uint8_t slot);   // SMB1_NorSpr00F_..._MainRt
    void HorizontalParakoopaMain(uint8_t slot); // SMB1_NorSpr010_..._MainRt
    void ParakoopaAccelerate(uint8_t slot, uint8_t limit); // CODE_03CFDD
    // CODE_03CFFC: returns the pixels moved, which the original leaves in $00.
    uint8_t ParakoopaMoveHorizontally(uint8_t slot);
    void LakituMain(uint8_t slot);              // SMB1_NorSpr011_..._MainRt
    void FlyingCheepCheepMain(uint8_t slot);    // SMB1_NorSpr014_..._MainRt

    // --- the scenery sprites (SpritesScenery.cpp) ---
    void AllocatePartnerSprite(uint8_t slot);   // CODE_03C946
    void InitFirebar(uint8_t slot);             // $03C81E and the four sharing its tail
    uint8_t AdvanceFirebarAngle(uint8_t slot, uint8_t speed);  // CODE_03D8F1
    void DecomposeFirebarAngle(uint8_t angle, uint8_t segment, uint8_t& dx, uint8_t& dy,
                               uint8_t& signs);                // CODE_03D346
    void FirebarMain(uint8_t slot);             // CODE_03D1E1
    uint32_t DrawFirebarSegment(uint32_t oam, uint8_t dx, uint8_t dy, uint8_t signs); // CODE_03D25E
    uint32_t DrawFirebarTileAndTestPlayer(uint32_t oam, uint8_t tileX, uint8_t tileY); // CODE_03D2BB

    void NudgePlatformX(uint8_t slot, uint8_t index);       // CODE_03CC95
    void FinishPlatformInit(uint8_t slot);                  // CODE_03CC50
    void FinishLiftInit(uint8_t slot);                      // CODE_03CC84
    void InitPulleyGirderPlatform(uint8_t slot);            // SMB1_NorSpr024_..._InitializationRt
    void InitWeighedDownGirderPlatform(uint8_t slot);       // SMB1_NorSpr029_...
    void InitHorizontalGirderPlatform(uint8_t slot);        // SMB1_NorSpr028/02A_...
    void InitVerticalGirderPlatform(uint8_t slot);          // SMB1_NorSpr025_...
    void InitScreenWrappingUpPlatform(uint8_t slot);        // SMB1_NorSpr026_...
    void InitScreenWrappingDownPlatform(uint8_t slot);      // SMB1_NorSpr027_...
    void InitUpMovingLift(uint8_t slot);                    // CODE_03CC6F
    void InitDownMovingLift(uint8_t slot);                  // CODE_03CC7B
    void GirderLiftMain(uint8_t slot);                      // $03CD8B
    void GirderPlatformMain(uint8_t slot);                  // $03CDA3
    void DispatchGirderPlatform(uint8_t slot);              // CODE_03CDC0 -> DATA_03CDD4
    void PlatformHitbox(uint8_t slot);                      // CODE_03EA04
    void PlatformRiderCheck(uint8_t slot);                  // CODE_03E1E7
    void PlatformRiderTest(uint8_t owner, uint8_t tested);  // CODE_03E201
    void LiftRiderCheck(uint8_t slot);                      // CODE_03E21E
    void ResolvePlayerOnPlatform(uint8_t owner, uint8_t tested, uint8_t table,
                                uint8_t half);              // CODE_03E25F
    void SnapPlayerToPlatformHalf(uint8_t slot, uint8_t half); // CODE_03E2BC
    void SnapPlayerToPlatform(uint8_t slot);                // CODE_03E2CB
    void SnapPlayerToY(uint8_t slot, uint8_t y);            // CODE_03E2CE
    void MovePlatformVertically(uint8_t slot);              // CODE_03DBDE
    void CarryPlayerWithLift(uint8_t slot);                 // CODE_03DBF6
    void CarryPlayerOnPlatformTop(uint8_t slot);            // CODE_03DB81
    void ScreenWrappingPlatformMain(uint8_t slot);          // CODE_03DBD3
    void PlatformGravity(uint8_t slot, uint8_t applyFriction); // CODE_03C16B/CODE_03C16F
    void VerticalPlatformMain(uint8_t slot);                // CODE_03DB54
    void CarryPlayerHorizontally(uint8_t displacement);     // CODE_03DB97
    void HorizontalPlatformMain(uint8_t slot);              // CODE_03DB8A
    void WeighedDownPlatformMain(uint8_t slot);             // CODE_03DBB5
    void RightMovingPlatformMain(uint8_t slot);             // CODE_03DBC1
    void PulleyPlatformMain(uint8_t slot);                  // CODE_03D914
    void PulleyRopeSnaps(uint8_t slot, uint8_t partner);    // CODE_03DB17
    void StopPulleyPair(uint8_t slot, uint8_t partner);     // CODE_03DB30
    void PulleyPlatformFalling(uint8_t slot, uint8_t partner); // CODE_03DB3A
    uint16_t ComputePulleyRopeAddress(uint8_t slot, uint8_t sign); // CODE_03DAC2
    void QueuePulleyRopeStripe(uint8_t slot, uint8_t sign, bool drawRope,
                               bool secondHalf = false);    // CODE_03D9B0/CODE_03DA68
    void DrawGirderPlatform(uint8_t slot);                  // CODE_03EC5E
    void DrawGirderLift(uint8_t slot);                      // CODE_03F5B2
    void DrawCoinHeavenPlatform(uint8_t slot);              // CODE_05CDEB

    // --- Bowser (SpritesBowser.cpp) ---
    void InitBowser(uint8_t slot);                          // SMB1_NorSpr02D_Bowser_InitializationRt
    void BowserMain(uint8_t slot);                          // SMB1_NorSpr02D_Bowser_MainRt
    void BowserJumpOrLand(uint8_t slot, bool frozen);       // CODE_03D60B
    void BowserBreatheFire(uint8_t slot);                   // CODE_03D647
    void BowserDrawAndBreathe(uint8_t slot);                // CODE_03D679
    void BowserDrawPass(uint8_t slot);                      // CODE_03D6D4
    uint8_t NextBowserFireDelay();                          // CODE_03D6F9
    void InitializeBridgeSegmentSprite(uint8_t column, uint8_t page); // SMB1_InitializeBridgeSegmentSprite
    void BridgeDestructionState();                          // SMB1_ToadCutscene_State00_BridgeDestruction
    void BridgeDestructionFinished();                       // CODE_03D4EA
    void SpawnBowserFire(uint8_t slot);                     // CODE_03C976
    void SpawnBowserFireFromMouth(uint8_t slot, uint8_t bowserSlot); // CODE_05CCB1
    void BowserFireMain(uint8_t slot);                      // CODE_03D70B
    void BowserFireGeneratorMain(uint8_t slot);             // SMB1_NorSpr015_..._MainRt
    void DrawBowserFireSprite(uint8_t slot);                // CODE_05CD01
    void DrawBowser(uint8_t slot);                          // SMB1_BowserGFXRt ($05D053)
    void DrawBowserWoozyStars();                            // CODE_05CFE8
    void DrawCrumblingBridgeSegments(uint8_t slot);         // SMB1_DrawCrumblingBridgeSegment ($05C9D3)
    void DrawOneBridgeSegment(uint8_t segment, uint8_t oamOffset); // CODE_05CA2E
    uint8_t WriteBridgeColumnX(uint8_t value, uint8_t y);   // CODE_05CAD3
    void WriteBridgeColumnY(uint8_t value, uint8_t y);      // CODE_05CABD
    void CheckIfBowserTouchedLava();                        // SMB1_CheckIfBowserTouchedLava ($05D472)
    void DrawLavaSplash();                                  // CODE_05D4F2

    void PeachAndToadMain(uint8_t slot);                    // $03CD09
    void WarpZoneMain(uint8_t slot);                        // SMB1_NorSpr034_..._MainRt
    void DragPlayerIntoWhirlpool(uint8_t index);            // CODE_03B890
    void SpringboardMain(uint8_t slot);                     // SMB1_NorSpr032_..._MainRt
    void VineMain(uint8_t slot);                            // SMB1_NorSpr02F_Vine_MainRt
    void DrawVineSprite(uint8_t vineIndex);                 // CODE_05DA72
    void PowerupMain();                                     // SMB1_NorSpr02E_Powerup_MainRt
    void DrawAndTestPowerup(uint8_t slot, bool wrapped);    // CODE_03BE29/CODE_03BE68
    void DrawPowerupSprite();                               // CODE_03ED03
    void SpawnBulletShooter(uint8_t slot, uint8_t shooter); // CODE_03BAD5
    void BulletShooterMain(uint8_t slot);                   // CODE_03BB20
    void DrawBulletShooter(uint8_t slot);                   // CODE_03BB78
    void StartCannonSmoke(uint8_t slot, uint8_t state);     // CODE_03C283
    void DrawCannonSmoke(uint8_t slot);                     // CODE_03C202
    void GoalObjectMain(uint8_t slot);                      // SMB1_NorSpr031_..._MainRt
    void GoalObjectFinish(uint8_t slot);                    // CODE_03D883: $0746 4 -> 5
    void CountTimerIntoScoreStart(uint8_t slot);            // CODE_03D7C6
    void CountTimerIntoScore();                             // CODE_03D7FE
    void CountTimerIntoScoreStep();                         // CODE_03D809: its unconditional tail
    void AwardFiftyPoints();                                // CODE_03D818
    void RaiseCastleFlag(uint8_t slot);                     // CODE_03D830
    void DrawCastleFlag(uint8_t slot);                      // CODE_03D84C
    void FireworksGeneratorMain(uint8_t slot);              // SMB1_NorSpr016_..._MainRt
    void DrawFireworkSprite(uint8_t slot, uint8_t frame);   // CODE_03F548
    void SpawnFlyingCheepCheep(uint8_t slot);               // CODE_03C870
    void SpawnFirework(uint8_t slot);                       // CODE_03CA50
    void SpawnGeneratedSwimmerOrBullet(uint8_t slot);       // CODE_03CAB1
    void SpawnGeneratedSprite(uint8_t slot, uint8_t id);    // CODE_03CAD7
    void PlaceGeneratedSprite(uint8_t slot, uint8_t y);     // CODE_03C9E8
    void FinishGeneratedSprite(uint8_t slot);               // CODE_03CA32
    void ProcessBulletShooters();                           // SMB1_ProcessBulletShooters
    void ProcessWhirlpools();                               // SMB1_ProcessWhirlpools
    void AdjustUnderwaterHDMAGradient();                    // SMB1_AdjustUnderwaterHDMAGradient
    void InitializeVineSprite(uint8_t bounceSlot);          // SMB1_NorSpr02F_Vine_InitializationRt

    // --- the shared per-frame sprite services (SpriteCollision.cpp) ---
    void ComputeSpriteHitboxAndOffscreen(uint8_t slot);  // CODE_03E9CC
    void SpriteHitboxFromOffscreenBits(uint8_t slot, uint8_t visibleMask, uint8_t offscreenMask); // CODE_03E9DB
    void BuildSpriteHitbox(uint8_t slot);       // CODE_03EA0D
    void BlankSpriteHitbox(uint8_t slot);       // CODE_03EA1A
    void HandleNormalSpriteLevelCollision(uint8_t slot); // SMB1_HandleNormalSpriteLevelCollision (line 15365)
    void SpriteHitWallOrLedge(uint8_t slot);    // CODE_03E851
    void SpriteWallProbe(uint8_t slot);         // CODE_03E86D
    void BumpAndTurnSprite(uint8_t slot);       // CODE_03E894
    void TurnSpriteAround(uint8_t slot);        // CODE_03E1D8 (reached through CODE_03E1BE)
    void ReverseSpriteIfNotImmune(uint8_t slot);// CODE_03E1BE
    void SnapSpriteToGround(uint8_t slot);      // CODE_03E8CA
    bool SpriteIsNearGroundRow(uint8_t slot);   // CODE_03E8D8 (returns the carry)
    void BounceParakoopa(uint8_t slot);         // CODE_03E8E1
    void HammerBroLevelCollision(uint8_t slot); // CODE_03E903
    void KillSpriteFromBelow(uint8_t slot);     // CODE_03E90C
    uint8_t ProbeSpriteFootTile(uint8_t slot);  // CODE_03E92C
    void KillSprite(uint8_t slot);              // SMB1_KillSprite
    void BounceSpriteUpwards(uint8_t slot, uint8_t a);   // CODE_03E789 -> CODE_03E79D
    void KillSpriteWithFireball(uint8_t slot);  // CODE_03DCD5
    void PlayerSpriteContact(uint8_t slot);     // CODE_03DE55
    void KickShell(uint8_t slot, uint8_t status); // CODE_03DEE9 (split out for a guest player's release)
    void CollectPowerup(uint8_t slot);          // CODE_03DDFA
    void StompOrHurtPlayer(uint8_t slot);       // CODE_03DF15
    void HurtPlayerFromSprite(uint8_t slot);    // CODE_03DF4D
    void StompSprite(uint8_t slot);             // CODE_03DFA6
    uint8_t FaceSpriteAwayFromPlayer(uint8_t slot);  // CODE_03E043 (its Y is the return value)
    void PlayKillChainSound(uint8_t chain);     // CODE_03E1A7
    void StartPlayerSizeChange(uint8_t state);  // CODE_03DF6C
    void SetScoreSpriteUnconditionally(uint8_t slot, uint8_t id); // CODE_03E04F
    uint8_t SetScoreSprite(uint8_t slot, uint8_t id);             // CODE_03E07E: returns A
    void SpriteToSpriteCollision(uint8_t slot); // CODE_03E0C4
    void ResolveSpriteCollision(uint8_t slotA, uint8_t slotB);    // CODE_03E143
    void CullSpriteOffCamera(uint8_t slot);     // CODE_03DC03
    bool SpriteIsFullyOffscreen() const;        // CODE_03E2ED
    bool SpriteIsPastLimit(uint8_t slot, uint8_t limitLo, uint8_t limitHi) const; // the CMP/SBC/BMI pairs in CODE_03DC03

    // --- the sprite draw engine (SpriteGraphics.cpp) ---
    void DrawGenericSprite(uint8_t slot);       // SMB1_GenericSpriteGraphicsRt ($03EEEF)
    void DrawSpriteFromID(uint8_t slot);        // CODE_03EF1E: its tail, and the preview's entry point
    void DrawSpriteTiles(uint8_t slot);         // CODE_03EF3C: pick tiles, palette and flips
    void EmitSpriteOAM(uint8_t slot, uint8_t tileIndex, uint8_t frame, uint8_t effectiveID,
                       uint8_t statusForFlips, uint8_t flipOrPriority, uint8_t facing,
                       uint8_t property, uint8_t yPos, uint8_t xPos, uint32_t oam); // CODE_03F12D
    void FinishSpriteOAM(uint8_t slot, uint8_t effectiveID, uint32_t oam); // CODE_03F295/CODE_03F2AF
    void FinishPowerupOAM(uint32_t oam);                                  // CODE_03ED82 -> CODE_03F2AF
    void DrawPodobooSprite(uint8_t slot);       // CODE_05EA89
    void DrawBulletBillSprite(uint8_t slot);    // CODE_05CB42
    // CODE_05E8CA: true is the carry that makes CODE_03F12D skip its own tiles.
    bool DrawSpinningShellOverlay(uint8_t slot, uint8_t& property, uint32_t oam);
    void EmitShellSpinTilePair(uint8_t& tileIndex, uint8_t rowY, uint32_t& entry); // CODE_05EA10
    void DrawPeachAndToadWobble(uint8_t slot, uint32_t oam);  // CODE_05E9AB

    // --- the score popup and the contact puff (SpritesEffects.cpp) ---
    void DrawScoreSprite(uint8_t slot);         // CODE_038B3D (line 1843)
    void InitializeContactSprite(uint8_t slot); // SMB1_InitializeContactSprite ($05D2B1)
    void ProcessContactSprites();               // SMB1_ProcessContactSprites (line 32451)
    void LoadContactSpritePosition(uint8_t entry);                      // CODE_05D458
    void AdvanceContactSpriteFrame(uint8_t entry);                      // the shared INC
    void ContactSpriteStage0(uint8_t entry, uint32_t oam, uint32_t size); // CODE_05D339
    void ContactSpriteStage1(uint8_t entry, uint32_t oam, uint32_t size); // CODE_05D374
    void ContactSpriteStage2(uint8_t entry, uint32_t oam, uint32_t size); // CODE_05D3B4

    // Leaves owned by later milestones (named stubs until then).
    void RunDebugMovement();                    // CODE_03B03E (the SMAS debug flag's arm)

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
    bool playerRelativeCarry_ = false;          // the carry SMB1_CheckPlayerPositionRelativeToSprite_X returns
    // The level shuffle (Randomizer.cpp): [0] the current player, [1] the
    // other, swapped along with the counters. Armed once a game starts, so
    // the title screen's 1-1 is never shuffled.
    std::array<RandoSlot, 2> rando_{};
    bool randoArmed_ = false;
    std::array<std::array<uint8_t, 3>, 2> randoSaveStash_{}; // RandoSlotCountersForSave
    std::array<bool, 2> randoSaveStashed_{};
    // The campaign (Campaign.cpp): [0] the current player, [1] the other,
    // swapped with the counters.
    std::array<CampaignSlot, 2> campaign_{};
    int16_t campaignPackLevel_ = -1;
    std::array<uint8_t, 6> campaignSaveStash_{}; // CampaignSaveStart
    bool campaignSaveStashed_ = false;

    // ---- Direct page / low WRAM ($0000-$00FF) ----
    uint8_t& frameCounter_ = wram_[0x0009];     // RAM_SMB1_Global_FrameCounter $0009
    uint8_t& unknownRAM000E_ = wram_[0x000E];   // $000E: fade-in ran the level engine once
    uint8_t& controllerABXYHeld_ = wram_[0x000A]; // RAM_SMB1_Global_ControllerABXYHeld $000A
    uint8_t& controllerUpDownHeld_ = wram_[0x000B]; // RAM_SMB1_Global_ControllerUpDownHeld $000B
    uint8_t& controllerLeftRightHeld_ = wram_[0x000C]; // RAM_SMB1_Global_ControllerLeftRightHeld $000C
    uint8_t& copyOfControllerABXYHeld_ = wram_[0x000D]; // RAM_SMB1_Global_CopyOfControllerABXYHeld $000D
    uint8_t& playerCurrentState_ = wram_[0x000F]; // RAM_SMB1_Player_CurrentState $000F
    uint8_t& disableSpriteOAMResetFlag_ = wram_[0x001B]; // RAM_SMB1_Global_DisableSpriteOAMResetFlag $001B
    uint8_t& playerCurrentPhysicsType_ = wram_[0x0028]; // RAM_SMB1_Level_Player_CurrentPhysicsType $0028 (0 ground, 1 jumping, 2 falling, 3 vine)
    WramArray<2> fireballState_{wram_ + 0x0033}; // $0033 (fireball slots) -- $0033/$0034: the two player-fireball slots
    uint8_t& movementDirection_ = wram_[0x0046]; // $0046: the direction the player is actually moving
    uint8_t& playerXSpeed_ = wram_[0x005D];     // RAM_SMB1_Player_XSpeed $005D (signed)
    uint8_t& playerXPosHi_ = wram_[0x0078];     // RAM_SMB1_Player_XPosHi $0078
    uint8_t& unknownRAM009A_ = wram_[0x009A];   // $009A: the pipe sound has already been requested
    uint8_t& playerYSpeed_ = wram_[0x00A0];     // RAM_SMB1_Player_YSpeed $00A0 (signed)
    uint8_t& playerYPosHi_ = wram_[0x00BB];     // RAM_SMB1_Player_YPosHi $00BB
    Le16 scratch0042_{wram_ + 0x0042};          // $0042/$0043
    uint8_t& currentLevelType_ = wram_[0x005C]; // RAM_SMB1_Level_CurrentLevelType $005C (0 water, 1 overworld, 2 underground, 3 castle)
    uint8_t& unknownRAM0096_ = wram_[0x0096];   // $0096: keeps OAM slots 0-15 across the reset when set
    uint8_t& unknownRAM0099_ = wram_[0x0099];   // $0099: tileset graphics index
    uint8_t& unknownRAM00BA_ = wram_[0x00BA];   // $00BA: area class 0-3 (from $DB)
    uint8_t& unknownRAM00DB_ = wram_[0x00DB];   // $00DB: area number (object-stream index; palettes/music key)
    Le16 scratchE2_{wram_ + 0x00E2};            // RAM_SMB1_Global_ScratchRAME2/E3: the Layer 2 run walker's row start
    uint8_t& scratch00E4_ = wram_[0x00E4];      // RAM_SMB1_Global_ScratchRAME4
    uint8_t& scratch00E5_ = wram_[0x00E5];      // RAM_SMB1_Global_ScratchRAME5 (the high byte of $E4's 16-bit uses)
    uint8_t& scratchE6_ = wram_[0x00E6];        // RAM_SMB1_Global_ScratchRAME6
    uint8_t& scratchE8_ = wram_[0x00E8];        // RAM_SMB1_Global_ScratchRAME8
    Le16 scratchEB_{wram_ + 0x00EB};            // RAM_SMB1_Global_ScratchRAMEB/EC: the Layer 2 object's cell offset
    Le16 scratchED_{wram_ + 0x00ED};            // RAM_SMB1_Global_ScratchRAMED/EE: its row/column within the screen
    Le16 scratchEF_{wram_ + 0x00EF};            // RAM_SMB1_Global_ScratchRAMEF/F0: its object id
    Le16 scratchF1_{wram_ + 0x00F1};            // RAM_SMB1_Global_ScratchRAMF1/F2: its parameter
    uint8_t& unknownRAM009B_ = wram_[0x009B];   // $009B: a parked scroll position is waiting in $9C/$9D
    uint8_t& unknownRAM009C_ = wram_[0x009C];   // $009C: parked $071C / Layer 1 X low
    uint8_t& unknownRAM009D_ = wram_[0x009D];   // $009D: parked Layer 1 X high
    Le16 unknownRAM009E_{wram_ + 0x009E};       // $009E/$009F: the object slot being decoded (16-bit X)
    Le24 scratchF3_{wram_ + 0x00F3};            // ScratchRAMF3-F5 -- RAM_SMB1_Global_ScratchRAMF3/F4/F5: the alternate-object loader's copy of the level pointer
    uint8_t& useAlternateObjectsFlag_ = wram_[0x00F6]; // RAM_SMB1_Level_UseAlternateObjectsFlag $00F6
    Le16 scratchF7_{wram_ + 0x00F7};            // ScratchRAMF7-F8 -- RAM_SMB1_Global_ScratchRAMF7/F8: the object's stream index (16-bit Y)
    uint8_t& scratchF9_ = wram_[0x00F9];        // RAM_SMB1_Global_ScratchRAMF9: castle ceiling run counter
    Le24 levelDataPointer_{wram_ + 0x00FA};     // RAM_SMB1_Level_LevelDataPtrLo/Hi/Bank $00FA-$00FC
    Le24 spriteListDataPointer_{wram_ + 0x00FD}; // RAM_SMB1_Level_SpriteListDataLo/Hi/Bank $00FD-$00FF
    // The direct-page scratch bytes $00-$07. The same bytes the DMA fills
    // stage their source at (ClearLayer3Tilemap, ClearTilemapsAfterFadeOut,
    // ClearTilemapsForPreview), and the same bytes CODE_039F3E's page-0
    // wipe zeroes -- one home each, as on the cartridge.
    uint8_t& scratch00_ = wram_[0x0000];        // ScratchRAM00
    uint8_t& scratch01_ = wram_[0x0001];        // ScratchRAM01
    uint8_t& scratch02_ = wram_[0x0002];        // ScratchRAM02
    uint8_t& scratch03_ = wram_[0x0003];        // ScratchRAM03
    uint8_t& scratch04_ = wram_[0x0004];        // ScratchRAM04
    uint8_t& scratch05_ = wram_[0x0005];        // ScratchRAM05
    uint8_t& scratch06_ = wram_[0x0006];        // ScratchRAM06
    uint8_t& scratch07_ = wram_[0x0007];        // ScratchRAM07
    // $00/$01 again, as CODE_049BBC's 16-bit VRAM column address (+$800).
    uint8_t& layer2Column00_ = wram_[0x0000];   // ScratchRAM00
    uint8_t& layer2Column01_ = wram_[0x0001];   // ScratchRAM01

    // ---- $0100-$01FF ----
    uint8_t& unknownRAM0109_ = wram_[0x0109];   // $0109: a gap was seen in this column's ground mask
    uint8_t& threeByteObjectFlag_ = wram_[0x010B]; // RAM_SMB1_Level_3ByteObjectFlag $010B (shares the byte with GoalFlagScoreYPosHi)
    uint8_t& goalFlagScoreYPosLo_ = wram_[0x010D]; // RAM_SMB1_Level_GoalFlagScoreYPosLo $010D
    uint8_t& goalFlagScoreSubYPos_ = wram_[0x010E]; // RAM_SMB1_Level_GoalFlagScoreSubYPos $010E
    uint8_t& goalFlagScoreAmountIndex_ = wram_[0x010F]; // RAM_SMB1_Level_GoalFlagScoreAmountIndex $010F
    WramArray<10> scoreSprSpriteID_{wram_ + 0x0110}; // RAM_SMB1_Level_ScoreSpr_SpriteID $0110
    WramArray<10> scoreSprXPosLo_{wram_ + 0x011A}; // RAM_SMB1_Level_ScoreSpr_XPosLo $011A
    WramArray<10> scoreSprYPosLo_{wram_ + 0x0124}; // RAM_SMB1_Level_ScoreSpr_YPosLo $0124
    WramArray<10> scoreSprDisplayTimer_{wram_ + 0x0138}; // RAM_SMB1_Level_ScoreSpr_DisplayTimer $0138
    uint8_t& unknownRAM0144_ = wram_[0x0144];   // $0144: the byte below the add-to-score buffer (CODE_039D06 borrows into it)
    WramArray<6> addToScoreBuffer_{wram_ + 0x0145}; // RAM_SMB1_Level_ScoreSpr_AddToScoreBuffer $0145-$014A

    // ---- $0200-$02FF ----
    uint8_t& playerFacingDirection_ = wram_[0x0202]; // RAM_SMB1_Level_Player_FacingDirection $0202 (1 right, 2 left)
    uint8_t& playerXPosLo_ = wram_[0x0219];     // RAM_SMB1_Player_XPosLo $0219
    uint8_t& growVineAtLevelEntranceFlag_ = wram_[0x0236]; // RAM_SMB1_Level_GrowVineAtLevelEntranceFlag $0236
    uint8_t& playerYPosLo_ = wram_[0x0237];     // RAM_SMB1_Player_YPosLo $0237
    uint8_t& disableAutoPaletteUpdate_ = wram_[0x0254]; // RAM_SMB1_Player_DisableAutoPaletteUpdate $0254
    uint8_t& unknownRAM0256_ = wram_[0x0256];   // $0256: the player's OAM property/priority byte
    uint8_t& unknownRAM026A_ = wram_[0x026A];   // $026A: next bullet-shooter / whirlpool table entry
    WramArray<6> bulletShooterXPosHi_{wram_ + 0x026B}; // RAM_SMB1_Level_BulletShooterXPosHi $026B (= WhirlpoolXPosHi)
    WramArray<6> bulletShooterXPosLo_{wram_ + 0x0271}; // RAM_SMB1_Level_BulletShooterXPosLo $0271 (= WhirlpoolXPosLoLeftBoundary)
    WramArray<6> bulletShooterYPosLo_{wram_ + 0x0277}; // RAM_SMB1_Level_BulletShooterYPosLo $0277 (= WhirlpoolXPosLoRightBoundary)
    uint8_t& unknownRAM0284_ = wram_[0x0284];   // $0284: the score sprite being shown above the player
    uint8_t& unknownRAM028C_ = wram_[0x028C];   // $028C: "graphics upload pending" (CODE_039B2A)
    uint8_t& unknownRAM028D_ = wram_[0x028D];   // $028D
    uint8_t& unknownRAM028E_ = wram_[0x028E];   // $028E: player-graphics upload pending
    Le24 graphicsUploadPointer_{wram_ + 0x0285}; // RAM_SMB1_Global_GraphicsUploadPointerLo/Hi/Bank $0285-$0287
    Le16 graphicsUploadSize_{wram_ + 0x0288};   // GraphicsUploadSize -- $0288/$0289
    Le16 graphicsUploadVRAMAddress_{wram_ + 0x028A}; // GraphicsUploadVRAMAddress -- $028A/$028B
    Le24 playerGraphicsPointer_{wram_ + 0x028F}; // RAM_SMB1_Player_GraphicsPointerLo/Hi/Bank $028F-$0291
    Le16 playerGraphicsUploadSize_{wram_ + 0x0293}; // Player_GraphicsUploadSize -- $0293/$0294
    Le16 playerVRAMAddress_{wram_ + 0x0295};    // Player_VRAMAddress -- $0295/$0296
    uint8_t& unknownRAM02F7_ = wram_[0x02F7];   // $02F7: frames left of the flagpole-to-castle pause (also hides the breath bubble)
    uint8_t& unknownRAM02F8_ = wram_[0x02F8];   // $02F8: the bonus-room tileset was substituted (Luigi palette patch)
    uint8_t& unknownRAM02FD_ = wram_[0x02FD];   // $02FD: how far past the flagpole the level-end walk goes
    uint8_t& unknownRAM02FE_ = wram_[0x02FE];   // $02FE: its high byte (CODE_05CBE5 zeroes it before the 16-bit compare)

    // ---- $0300-$04FF: sprite tables (bus WRAM until M3 needs them) ----
    uint8_t& unknownRAM03A0_ = wram_[0x03A0];   // $03A0
    uint8_t& playerSubYPos_ = wram_[0x041C];    // RAM_SMB1_Player_SubYPos $041C
    uint8_t& playerSubYSpeed_ = wram_[0x043C];  // RAM_SMB1_Player_SubYSpeed $043C
    uint8_t& minimumXSpeed_ = wram_[0x045D];    // $045D: the most negative X speed allowed (signed)
    uint8_t& maximumXSpeed_ = wram_[0x0463];    // $0463: the most positive X speed allowed (signed)
    uint8_t& enabledJoypadMask_ = wram_[0x0480]; // $0480: ANDed into every d-pad read ($FF once the level runs)
    uint8_t& playerHitboxSizeIndex_ = wram_[0x048F]; // RAM_SMB1_Player_HitboxSizeIndex $048F

    // ---- $0500-$07FF ----
    WramArray<0x1A0> levelDataMap16_{wram_ + 0x0500}; // RAM_SMB1_Level_LevelDataMap16Lo $0500: two screens x 13 rows x 16 columns of metatiles
    uint8_t& unknownRAM06A0_ = wram_[0x06A0];   // $06A0
    WramArray<13> nextColumnOfLevelData_{wram_ + 0x06A1}; // RAM_SMB1_Level_NextColumnOfLevelDataTable $06A1
    uint8_t& unknownRAM06BB_ = wram_[0x06BB];   // $06BB
    uint8_t& blockSlotIndex_ = wram_[0x03F0];   // RAM_SMB1_Level_BlockSlotIndex $03F0 (which of the two bounce slots is next)
    uint8_t& blocksThatChangedStateCounter_ = wram_[0x03F2]; // RAM_SMB1_Level_BlocksThatChangedStateCounter $03F2
    uint8_t& tenCoinBlockHasBeenHitFlag_ = wram_[0x06BC]; // RAM_SMB1_Level_10CoinBlockHasBeenHitFlag $06BC
    uint8_t& unknownRAM06C9_ = wram_[0x06C9];   // $06C9
    uint8_t& spriteToRandomlyGenerate_ = wram_[0x06CB]; // RAM_SMB1_Level_SpriteToRandomlyGenerate $06CB
    uint8_t& useLateStageSpriteBehaviorFlag_ = wram_[0x06CC]; // RAM_SMB1_Global_UseLateStageSpriteBehaviorFlag $06CC
    uint8_t& spriteToSpawnFromGeneratorObject_ = wram_[0x06CD]; // RAM_SMB1_Level_SpriteToSpawnFromGeneratorObject $06CD
    uint8_t& unknownRAM06CE_ = wram_[0x06CE];   // $06CE: which fireball slot the next shot uses
    uint8_t& playerCurrentPose_ = wram_[0x06D5]; // RAM_SMB1_Player_CurrentPose $06D5
    uint8_t& unknownRAM06DB_ = wram_[0x06DB];   // $06DB: the Y speed a springboard will launch the player with
    uint8_t& playerWaitBeforeWarpingInPipe_ = wram_[0x06DE]; // RAM_SMB1_Player_WaitBeforeWarpingInPipe $06DE
    uint8_t& unknownRAM06FF_ = wram_[0x06FF];   // $06FF: this frame's scroll amount, from the physics
    uint8_t& absoluteXSpeed_ = wram_[0x0700];   // $0700: |XSpeed|, what the acceleration tables are keyed on
    uint8_t& xAccelerationHi_ = wram_[0x0701];  // $0701: the integer half of this frame's X acceleration
    uint8_t& xAccelerationLo_ = wram_[0x0702];  // $0702: its fractional half
    uint8_t& unknownRAM0703_ = wram_[0x0703];   // $0703: the player is skidding
    uint8_t& underwaterLevelFlag_ = wram_[0x0704]; // RAM_SMB1_Level_UnderwaterLevelFlag $0704
    uint8_t& playerSubXSpeed_ = wram_[0x0705];  // $0705: the fractional half of XSpeed
    uint8_t& unknownRAM0706_ = wram_[0x0706];   // $0706: the jump's minimum height before B can be released
    uint8_t& unknownRAM0707_ = wram_[0x0707];   // $0707: the Y page the jump started on
    uint8_t& unknownRAM0708_ = wram_[0x0708];   // $0708: the Y position the jump started at
    uint8_t& currentGravity_ = wram_[0x0709];   // $0709: this frame's downward acceleration
    uint8_t& fallingGravity_ = wram_[0x070A];   // $070A: the gravity used once the jump is released
    uint8_t& playerSizeChangeAnimationFlag_ = wram_[0x070B]; // RAM_SMB1_Level_Player_SizeChangeAnimationFlag $070B
    uint8_t& unknownRAM070C_ = wram_[0x070C];   // $070C: the animation-speed index (also the fireball's pose)
    uint8_t& unknownRAM070D_ = wram_[0x070D];   // $070D
    uint8_t& unknownRAM070E_ = wram_[0x070E];   // $070E: a springboard is compressing under the player
    uint8_t& unknownRAM070F_ = wram_[0x070F];   // $070F: the Y position the flagpole was grabbed at
    uint8_t& warpZoneActiveFlag_ = wram_[0x06D6]; // RAM_SMB1_Level_WarpZoneActiveFlag $06D6
    uint8_t& levelEntrancePositionIndex_ = wram_[0x0710]; // RAM_SMB1_Player_LevelEntrancePositionIndex $0710
    uint8_t& unknownRAM0711_ = wram_[0x0711];   // $0711: frames left of the fireball-throwing pose
    uint8_t& unknownRAM0712_ = wram_[0x0712];   // $0712: the death jingle has already been requested
    uint8_t& unknownRAM0713_ = wram_[0x0713];   // $0713: the flagpole has been grabbed
    uint8_t& playerIsDuckingFlag_ = wram_[0x0714]; // RAM_SMB1_Level_Player_IsDuckingFlag $0714
    uint8_t& playerDisableObjectInteractionFlag_ = wram_[0x0716]; // RAM_SMB1_Level_Player_DisableObjectInteractionFlag $0716
    uint8_t& unknownRAM0715_ = wram_[0x0715];   // $0715: timer setting from the level header
    uint8_t& layer1XPosHi_ = wram_[0x071A];     // RAM_SMB1_Global_CurrentLayer1XPosHi $071A
    uint8_t& unknownRAM071B_ = wram_[0x071B];   // $071B: screen of the right edge
    uint8_t& unknownRAM071C_ = wram_[0x071C];   // $071C
    uint8_t& unknownRAM071D_ = wram_[0x071D];   // $071D
    uint8_t& unknownRAM071E_ = wram_[0x071E];   // $071E: columns left to pre-buffer
    uint8_t& unknownRAM071F_ = wram_[0x071F];   // $071F: column-pipeline step (8..0)
    uint8_t& unknownRAM0720_ = wram_[0x0720];   // $0720: VRAM tilemap page select ($00/$04)
    uint8_t& unknownRAM0721_ = wram_[0x0721];   // $0721: tile column within the page
    uint8_t& copyOfDisableSpriteOAMResetFlag_ = wram_[0x0722]; // CopyOfDisableSpriteOAMResetFlag -- $0722
    uint8_t& disableScrollingFlag_ = wram_[0x0723]; // RAM_SMB1_Level_DisableScrollingFlag $0723
    uint8_t& unknownRAM0725_ = wram_[0x0725];   // $0725: screen being decoded
    uint8_t& unknownRAM0726_ = wram_[0x0726];   // $0726: column within the screen being decoded
    uint8_t& unknownRAM0727_ = wram_[0x0727];   // $0727: ground/ceiling shape index (header)
    uint8_t& unknownRAM0728_ = wram_[0x0728];   // $0728
    uint8_t& unknownRAM0729_ = wram_[0x0729];   // $0729: an object was skipped for a later screen this pass
    uint8_t& unknownRAM072A_ = wram_[0x072A];   // $072A: screen number the object stream has reached
    uint8_t& unknownRAM072B_ = wram_[0x072B];   // $072B: a screen-skip command was consumed
    Le16 levelDataIndex_{wram_ + 0x072C};       // RAM_SMB1_Level_LevelDataIndex $072C/$072D (16-bit)
    uint8_t& unknownRAM0733_ = wram_[0x0733];   // $0733: platform variant (header)
    uint8_t& unknownRAM0734_ = wram_[0x0734];   // $0734: staircase step counter (alternate object $18)
    uint8_t& unknownRAM0735_ = wram_[0x0735];   // $0735: CODE_03AC78's remaining-rows counter
    uint8_t& unknownRAM073C_ = wram_[0x073C];   // $073C: level-loader sub-state
    uint8_t& layer1XPosLo_ = wram_[0x073F];     // RAM_SMB1_Global_CurrentLayer1XPosLo $073F
    uint8_t& layer1YPosLo_ = wram_[0x0740];     // RAM_SMB1_Global_CurrentLayer1YPosLo $0740
    uint8_t& unknownRAM0741_ = wram_[0x0741];   // $0741: scenery/background type (header)
    uint8_t& unknownRAM0742_ = wram_[0x0742];   // $0742: decoration index (header)
    uint8_t& unknownRAM0743_ = wram_[0x0743];   // $0743: bonus-room flag (header)
    uint8_t& unknownRAM06D3_ = wram_[0x06D3];   // $06D3: how many sprites a $37-$3E list entry still owes
    uint8_t& unknownRAM06D9_ = wram_[0x06D9];   // $06D9: correct maze rooms walked so far (world 7 only)
    uint8_t& unknownRAM06DA_ = wram_[0x06DA];   // $06DA: maze rooms walked so far
    uint8_t& unknownRAM0EDB_ = wram_[0x0EDB];   // $0EDB: the maze's right/wrong jingle already played
    uint8_t& unknownRAM0F4C_ = wram_[0x0F4C];   // $0F4C: Bowser's hit flash / "defeated" counter
    uint8_t& unknownRAM0744_ = wram_[0x0744];   // $0744: header bit 2 / "special" flag
    uint8_t& unknownRAM0745_ = wram_[0x0745];   // $0745: set by a type-$0D object with value $4B
    uint8_t& spriteListDataIndex_ = wram_[0x0739]; // RAM_SMB1_Level_SpriteListDataIndex $0739
    uint8_t& initialXPosHiOfSpriteListSprite_ = wram_[0x073A]; // RAM_SMB1_Level_InitialXposHiOfSpriteListSprite $073A
    uint8_t& unknownRAM073B_ = wram_[0x073B];   // $073B: this sprite-list entry already bumped the screen
    uint8_t& freezeSpritesTimer_ = wram_[0x0747]; // RAM_SMB1_Level_FreezeSpritesTimer $0747
    uint8_t& unknownRAM0746_ = wram_[0x0746];   // $0746: the level-end walk's sub-state
    uint8_t& unknownRAM0748_ = wram_[0x0748];   // $0748: blocks/coins that changed state this level
    uint8_t& levelLoadScratch074F_ = wram_[0x074F]; // RAM_SMB1_LevelLoad_ScratchRAM7E074F
    uint8_t& sublevelIDAndTileset_ = wram_[0x0750]; // RAM_SMB1_Level_SublevelIDAndTileset $0750
    uint8_t& sublevelStartingScreen_ = wram_[0x0751]; // RAM_SMB1_Level_SublevelStartingScreen $0751
    uint8_t& triggeredScreenExitFlag_ = wram_[0x0752]; // RAM_SMB1_Level_Player_TriggeredScreenExitFlag $0752
    uint8_t& currentCharacter_ = wram_[0x0753]; // RAM_SMB1_Player_CurrentCharacter $0753 (0 Mario, 1 Luigi)
    uint8_t& playerCurrentSize_ = wram_[0x0754]; // RAM_SMB1_Player_CurrentSize $0754
    uint8_t& playerCurrentPowerUp_ = wram_[0x0756]; // RAM_SMB1_Player_CurrentPowerUp $0756
    uint8_t& unknownRAM0757_ = wram_[0x0757];   // $0757
    uint8_t& vineScreenExitFlag_ = wram_[0x0758]; // RAM_SMB1_Player_VineScreenExitFlag $0758
    uint8_t& unknownRAM0759_ = wram_[0x0759];   // $0759: show the level-preview text box
    uint8_t& playerCurrentLifeCount_ = wram_[0x075A]; // RAM_SMB1_Player_CurrentLifeCount $075A
    uint8_t& currentStartingScreen_ = wram_[0x075B]; // RAM_SMB1_Player_CurrentStartingScreen $075B
    uint8_t& unknownRAM0755_ = wram_[0x0755];   // $0755: the player's X within the screen, for the scroll trigger
    uint8_t& currentLevelNumberDisplay_ = wram_[0x075C]; // RAM_SMB1_Player_CurrentLevelNumberDisplay $075C
    uint8_t& canFindHidden1upFlag_ = wram_[0x075D]; // RAM_SMB1_Level_CanFindHidden1upFlag $075D
    uint8_t& playerCurrentCoinCount_ = wram_[0x075E]; // RAM_SMB1_Player_CurrentCoinCount $075E
    uint8_t& currentWorld_ = wram_[0x075F];     // RAM_SMB1_Player_CurrentWorld $075F
    uint8_t& currentLevel_ = wram_[0x0760];     // RAM_SMB1_Player_CurrentLevel $0760
    uint8_t& otherPlayersLifeCount_ = wram_[0x0761]; // RAM_SMB1_Player_OtherPlayersLifeCount $0761
    uint8_t& otherPlayersStartingScreen_ = wram_[0x0762]; // Player_OtherPlayersStartingScreen -- $0762
    uint8_t& otherPlayersLevelNumberDisplay_ = wram_[0x0763]; // Player_OtherPlayersLevelNumberDisplay -- $0763
    uint8_t& unknownRAM0764_ = wram_[0x0764];   // $0764 (the other player's $075D)
    uint8_t& otherPlayersCoinCount_ = wram_[0x0765]; // Player_OtherPlayersCoinCount -- $0765
    uint8_t& otherPlayersWorld_ = wram_[0x0766]; // RAM_SMB1_Player_OtherPlayersWorld $0766
    uint8_t& otherPlayersLevel_ = wram_[0x0767]; // RAM_SMB1_Player_OtherPlayersLevel $0767
    uint8_t& unknownRAM0769_ = wram_[0x0769];   // $0769
    uint8_t& useHardModeEnemyBehaviorFlag_ = wram_[0x076A]; // RAM_SMB1_Global_UseHardModeEnemyBehaviorFlag $076A
    uint8_t& gameMode_ = wram_[0x0770];         // RAM_SMB1_Global_GameMode $0770
    uint8_t& currentState_ = wram_[0x0772];     // RAM_SMB1_{TitleScreen,Level,Cutscene,GameOver}_CurrentState $0772
    uint8_t& stripeImageToUpload_ = wram_[0x0773]; // RAM_SMB1_Global_StripeImageToUpload $0773
    uint8_t& unknownRAM0774_ = wram_[0x0774];   // $0774: fade bookkeeping (1 = faded out and cleared)
    uint8_t& unknownRAM0775_ = wram_[0x0775];   // $0775: how far the screen scrolled this frame
    uint8_t& displayPauseMenuFlag_ = wram_[0x0776]; // RAM_SMB1_Global_DisplayPauseMenuFlag $0776
    uint8_t& unknownRAM0777_ = wram_[0x0777];   // $0777: pause debounce timer
    uint8_t& unknownRAM0778_ = wram_[0x0778];   // $0778
    uint8_t& twoPlayerGameFlag_ = wram_[0x077A]; // RAM_SMB1_Level_TwoPlayerGameFlag / TitleScreen_MenuSelectionIndex $077A
    uint8_t& unknownRAM077F_ = wram_[0x077F];   // $077F: other player's size
    uint8_t& unknownRAM0780_ = wram_[0x0780];   // $0780: other player's power-up
    uint8_t& unknownRAM0781_ = wram_[0x0781];   // $0781: other player's hard-mode flag
    uint8_t& genericTimer_ = wram_[0x0787];     // RAM_SMB1_Global_GenericTimer $0787
    WramArray<0x2C> timers0788_{wram_ + 0x0788}; // RAM7E0788 timers -- RAM_SMB1_Global_RAM7E0788.. $0788-$07B3, the per-frame countdown table ([$28] = $07B0, [$2A] = TitleScreen_WaitBeforePlayingDemo)
    WramArray<7> randomBytes_{wram_ + 0x07B7};  // RAM_SMB1_Global_RandomByte1-7 $07B7-$07BD
    uint8_t& rngScratch07C7_ = wram_[0x07C7];   // RNGRoutineScratchRAM07C7 -- $07C7
    WramArray<6> topScoreDigits_{wram_ + 0x07C8}; // TitleScreen_TopScore digits -- RAM_SMB1_TitleScreen_TopScoreMillionsDigit.. $07C8-$07CD
    WramArray<12> scoreDigits_{wram_ + 0x07CE}; // Player score digits -- RAM_SMB1_Player_MariosScore..Digit (6) + LuigisScore (6) $07CE-$07D9
    WramArray<12> unknownRAM07DA_{wram_ + 0x07DA}; // $07DA digits -- $07DA-$07E5: status-bar digit buffers (coins at +4/+5, $06BB split at +A/+B)
    WramArray<3> timerDigits_{wram_ + 0x07E9};  // Level_Timer digits -- RAM_SMB1_Level_TimerHundreds/Tens/Ones $07E9-$07EB
    uint8_t& unknownRAM07FB_ = wram_[0x07FB];   // $07FB
    uint8_t& hardModeActiveFlag_ = wram_[0x07FC]; // RAM_SMB1_Player_HardModeActiveFlag $07FC
    uint8_t& unknownRAM07FF_ = wram_[0x07FF];   // $07FF: $A5 once the RAM has been initialised

    // ---- $0B00-$0FFF ----
    Le16 unknownRAM0B6B_{wram_ + 0x0B6B};       // $0B6B: frames left in the pause window's open/close animation
    Le16 unknownRAM0B6D_{wram_ + 0x0B6D};       // $0B6D: the window's left edge, 2 pixels a frame
    Le16 unknownRAM0B6F_{wram_ + 0x0B6F};       // $0B6F: its right edge
    Le16 unknownRAM0B71_{wram_ + 0x0B71};       // $0B71: the first scanline of the open span, as a $7FF000 byte offset
    Le16 unknownRAM0B73_{wram_ + 0x0B73};       // $0B73: one past its last
    uint8_t& unknownRAM0B75_ = wram_[0x0B75];   // $0B75: the pause menu's own state (DATA_05DEAE)
    uint8_t& unknownRAM0B76_ = wram_[0x0B76];   // $0B76: remaining $800-byte chunks of a multi-frame graphics upload
    uint8_t& unknownRAM0B9A_ = wram_[0x0B9A];   // $0B9A
    uint8_t& unknownRAM0BA5_ = wram_[0x0BA5];   // $0BA5
    uint8_t& unknownRAM0B77_ = wram_[0x0B77];   // PauseMenuCursorIndex -- $0B77: the pause menu's cursor index (0 continue, 1 save, 2 end)
    uint8_t& unknownRAM0B78_ = wram_[0x0B78];   // RAM_SMB1_Global_BlinkingCursorFrameCounter $0B78
    uint8_t& unknownRAM0B7A_ = wram_[0x0B7A];   // $0B7A: the level engine is driving the controller, not the player
    uint8_t& unknownRAM0E1A_ = wram_[0x0E1A];   // $0E1A
    uint8_t& unknownRAM0E20_ = wram_[0x0E20];   // $0E20
    uint8_t& levelPreviewImageToUse_ = wram_[0x0E21]; // RAM_SMB1_Level_LevelPreviewImageToUse $0E21 (1-based, from DATA_05ED64)
    uint8_t& unknownRAM0E22_ = wram_[0x0E22];   // $0E22: level-intro flags (DATA_05ED37); nonzero also blocks CODE_049A7D
    uint8_t& unknownRAM0E23_ = wram_[0x0E23];   // $0E23: the preview image's tileset flag bits (CODE_0492C6 & $E0)
    uint8_t& unknownRAM0E24_ = wram_[0x0E24];   // $0E24
    uint8_t& unknownRAM0E40_ = wram_[0x0E40];   // $0E40: the skid dust puff has been started
    uint8_t& unknownRAM0E41_ = wram_[0x0E41];   // $0E41: the player turned around this frame
    WramArray<4> skidDustFrame_{wram_ + 0x0E42}; // SkidDustFrame -- $0E42-$0E45: CODE_05D7A1's four puff animation counters
    WramArray<4> skidDustXPos_{wram_ + 0x0E46}; // SkidDustXPos -- $0E46-$0E49
    WramArray<4> skidDustYPos_{wram_ + 0x0E4A}; // SkidDustYPos -- $0E4A-$0E4D
    uint8_t& unknownRAM0E4E_ = wram_[0x0E4E];   // $0E4E: the player is inside a pipe
    uint8_t& enableMosaicFadesFlag_ = wram_[0x0E4F]; // RAM_SMB1_Global_EnableMosaicFadesFlag $0E4F
    uint8_t& unknownRAM0E65_ = wram_[0x0E65];   // $0E65: the real area number while area $0C borrows another's palette
    uint8_t& unknownRAM0E66_ = wram_[0x0E66];   // $0E66
    uint8_t& unknownRAM0E67_ = wram_[0x0E67];   // $0E67
    uint8_t& podobooAnimationFrameCounter_ = wram_[0x0E68]; // RAM_SMB1_NorSpr00C_Podoboo_AnimationFrameCounter $0E68
    uint8_t& freeMovementDebugFlag_ = wram_[0x0E73]; // RAM_SMB1_Level_FreeMovementDebugFlag $0E73
    uint8_t& unknownRAM0EB6_ = wram_[0x0EB6];   // $0EB6: the integer part of this frame's X movement
    uint8_t& unknownRAM0EC2_ = wram_[0x0EC2];   // RAM_SMB1_Global_UseLuigisPlayerGraphics $0EC2
    uint8_t& mosaicSizeAndBGEnableMirror_ = wram_[0x0E7E]; // MosaicSizeAndBGEnableMirror -- $0E7E
    uint8_t& fadeDirection_ = wram_[0x0E7F];    // RAM_SMB1_Global_FadeDirection $0E7F (1 = out, 2 = in)
    Le16 unknownRAM0EC0_{wram_ + 0x0EC0};       // $0EC0/$0EC1: the Layer 2 interpreter's screen counter
    uint8_t& unknownRAM0EC3_ = wram_[0x0EC3];   // $0EC3: which pad the frame-advance debug reads
    uint8_t& unknownRAM0EC8_ = wram_[0x0EC8];   // $0EC8: title screen is showing
    uint8_t& unknownRAM0EC9_ = wram_[0x0EC9];   // $0EC9: level data frozen for the ending (CODE_048817)
    uint8_t& unknownRAM0ECA_ = wram_[0x0ECA];   // $0ECA: platform object's slot
    uint8_t& unknownRAM0ECB_ = wram_[0x0ECB];   // $0ECB: platform object's remaining width
    Le16 unknownRAM0ECC_{wram_ + 0x0ECC};       // $0ECC/$0ECD: VRAM column address of the column being converted
    Le16 unknownRAM0ECE_{wram_ + 0x0ECE};       // $0ECE/$0ECF: water-surface stripe state (lo = emitted, hi = surface seen)
    uint8_t& unknownRAM0ED1_ = wram_[0x0ED1];   // $0ED1: nonzero = Layer 3 cloud mode (BG2 carries the cloud layer)
    uint8_t& layer2YPosLo_ = wram_[0x0ED2];     // CurrentLayer2YPosLo -- $0ED2
    uint8_t& layer2YPosHi_ = wram_[0x0ED3];     // CurrentLayer2YPosHi -- $0ED3
    uint8_t& layer2QueuePendingFlag_ = wram_[0x0ED4]; // $0ED4: $7F2002 queue has entries
    uint8_t& unknownRAM0ED6_ = wram_[0x0ED6];   // $0ED6
    Le16 unknownRAM0ED7_{wram_ + 0x0ED7};       // $0ED7/$0ED8: parked Layer 3 position
    Le16 unknownRAM0ED9_{wram_ + 0x0ED9};       // $0ED9/$0EDA: Layer 3 cloud tilemap offset
    uint8_t& unknownRAM0EDF_ = wram_[0x0EDF];   // $0EDF: music request already made for area $21
    uint8_t& enableLayer3BGFlag_ = wram_[0x0EDC]; // EnableLayer3BGFlag -- $0EDC
    uint8_t& unknownRAM0EDD_ = wram_[0x0EDD];   // $0EDD: Layer 3 column-trigger toggle
    uint8_t& irqEnableFlag_ = wram_[0x0EDE];    // $0EDE
    WramArray<3> fixedColorDataMirror_{wram_ + 0x0EE0}; // FixedColorData1-3Mirror -- $0EE0-$0EE2
    uint8_t& unknownRAM0EE6_ = wram_[0x0EE6];   // $0EE6
    Le16 unknownRAM0EEC_{wram_ + 0x0EEC};       // $0EEC/$0EED: the underwater wave table's phase (CODE_0488BF reads it 16-bit)
    uint8_t& unknownRAM0EE7_ = wram_[0x0EE7];   // $0EE7: goal object spawned in this column (1-2)
    uint8_t& unknownRAM0EE8_ = wram_[0x0EE8];   // $0EE8: columns laid so far (ground-tile alternation)
    uint8_t& unknownRAM0EE9_ = wram_[0x0EE9];   // $0EE9: $0EE8 + row, for the castle checkerboard
    uint8_t& layer3XPosLo_ = wram_[0x0EEE];     // CurrentLayer3XPosLo -- $0EEE
    uint8_t& layer3XPosHi_ = wram_[0x0EEF];     // CurrentLayer3XPosHi -- $0EEF
    uint8_t& unknownRAM0EF0_ = wram_[0x0EF0];   // $0EF0: water-level decoration alternation
    uint8_t& unknownRAM0EF3_ = wram_[0x0EF3];   // $0EF3: underwater Layer 2 HDMA bookkeeping
    uint8_t& scanlineToTriggerIRQ_ = wram_[0x0EF2]; // RAM_SMB1_Global_ScanlineToTriggerIRQ $0EF2
    uint8_t& unknownRAM0EF4_ = wram_[0x0EF4];   // $0EF4: VRAM column after the goal object
    uint8_t& unknownRAM0EF5_ = wram_[0x0EF5];   // $0EF5: its tilemap page
    uint8_t& unknownRAM0EF6_ = wram_[0x0EF6];   // $0EF6
    uint8_t& unknownRAM0EF7_ = wram_[0x0EF7];   // $0EF7
    uint8_t& unknownRAM0EF8_ = wram_[0x0EF8];   // $0EF8
    uint8_t& layer1QueuePendingFlag_ = wram_[0x0EF9]; // $0EF9: $7F0002 queue has entries (the BG2 tile columns)
    Le16 unknownRAM0EFA_{wram_ + 0x0EFA};       // $0EFA/$0EFB: tile columns left to emit
    uint8_t& unknownRAM0EFC_ = wram_[0x0EFC];   // $0EFC: Layer 2 column-trigger toggle
    uint8_t& layer2XPosLo_ = wram_[0x0EFD];     // CurrentLayer2XPosLo -- $0EFD
    uint8_t& layer2XPosHi_ = wram_[0x0EFE];     // CurrentLayer2XPosHi -- $0EFE
    uint8_t& unknownRAM0F03_ = wram_[0x0F03];   // $0F03: this player has finished the game
    uint8_t& unknownRAM0F0B_ = wram_[0x0F0B];   // $0F0B
    uint8_t& unknownRAM0F8A_ = wram_[0x0F8A];   // $0F8A: the game-over menu's confirmation timer
    uint8_t& gameOverBlinkingCursorPos_ = wram_[0x0F06]; // RAM_SMB1_GameOverScreen_BlinkingCursorPos $0F06
    uint8_t& unknownRAM0F82_ = wram_[0x0F82];   // $0F82: freeze the level data (ending)
    // The cutscene's own bytes. $0719/$0749 pace Toad's speech, $0B9C
    // and $0F7D-$0F89 belong to the ending.
    uint8_t& cutsceneToadLineToDisplay_ = wram_[0x0719]; // RAM_SMB1_Cutscene_ToadLineToDisplay $0719
    uint8_t& cutsceneToadTextTimer_ = wram_[0x0749]; // RAM_SMB1_Cutscene_ToadTextTimer $0749
    uint8_t& cutsceneToadInitializedFlag_ = wram_[0x0B9C]; // RAM_SMB1_Cutscene_ToadHasBeenInitializedFlag $0B9C
    uint8_t& cutsceneRustlingBagFrame_ = wram_[0x0F7D]; // RAM_SMB1_Cutscene_RustlingBagAnimationFrame $0F7D
    uint8_t& cutsceneToadPoppedOutFlag_ = wram_[0x0F7E]; // RAM_SMB1_Cutscene_ToadPoppedOutOfBagFlag $0F7E
    uint8_t& cutsceneToadBreakoutTimer_ = wram_[0x0F7F]; // RAM_SMB1_Cutscene_WaitBeforeToadBreaksOutOfBag $0F7F
    uint8_t& cutsceneCloseupFrame_ = wram_[0x0F80]; // RAM_SMB1_Cutscene_PeachCloseUpAnimationFrame $0F80
    uint8_t& cutsceneCloseupTimer_ = wram_[0x0F81]; // $0F81: frames the current close-up frame has been up
    uint8_t& endingGfxChunkIndex_ = wram_[0x0F83]; // $0F83: which of CODE_04DD55's ten chunks is next
    uint8_t& cutsceneInputIndex_ = wram_[0x0F84]; // $0F84: which scripted (hold, buttons) pair is next
    uint8_t& cutsceneInputHoldTimer_ = wram_[0x0F85]; // $0F85: frames left of the current one
    uint8_t& cutsceneInputButtons_ = wram_[0x0F86]; // $0F86: the buttons it holds
    uint8_t& cutscenePeachState_ = wram_[0x0F87]; // RAM_SMB1_Cutscene_PeachCurrentState $0F87
    uint8_t& cutscenePeachStateTimer_ = wram_[0x0F88]; // RAM_SMB1_Cutscene_PeachStateTimer $0F88
    uint8_t& cutsceneHeartCounter_ = wram_[0x0F89]; // $0F89: the floating heart's animation counter
    WramArray<4> unknownRAM0FB4_{wram_ + 0x0FB4}; // $0FB4-$0FB7: set to $FF by the flagpole object
    // RAM_SMB1_Global_Controller{Hold1,Hold2,Press1,Press2}P{1,2}
    // ($0FF4-$0FFB): index 0 = player 1, 1 = player 2, exactly the
    // original's consecutive-byte layout (it indexes them by
    // CurrentCharacter). "1" = the $4219 byte (B Y Sel St U D L R),
    // "2" = the $4218 byte (A X L R).
    WramArray<2> controllerHold1_{wram_ + 0x0FF4}; // ControllerHold1P1/P2
    WramArray<2> controllerPress1_{wram_ + 0x0FF6}; // ControllerPress1P1/P2
    WramArray<2> controllerHold2_{wram_ + 0x0FF8}; // ControllerHold2P1/P2
    WramArray<2> controllerPress2_{wram_ + 0x0FFA}; // ControllerPress2P1/P2
    uint8_t& p1CtrlDisableLo_ = wram_[0x0FFC];  // P1CtrlDisableLo -- $0FFC: previous frame's $4219 byte
    uint8_t& p1CtrlDisableHi_ = wram_[0x0FFD];  // P1CtrlDisableHi -- $0FFD: previous frame's $4218 byte
    uint8_t& p2CtrlDisableHi_ = wram_[0x0FFE];  // P2CtrlDisableHi -- $0FFE
    uint8_t& p2CtrlDisableLo_ = wram_[0x0FFF];  // P2CtrlDisableLo -- $0FFF

    // ---- $1200-$121F PPU register mirrors, flushed by VBlankRoutine ----
    uint8_t& updateEntirePaletteFlag_ = wram_[0x1200]; // UpdateEntirePaletteFlag -- $1200
    uint8_t& screenDisplayRegisterMirror_ = wram_[0x1201]; // ScreenDisplayRegisterMirror -- $1201
    uint8_t& hdmaEnableMirror_ = wram_[0x1203]; // HDMAEnableMirror -- $1203
    uint8_t& bg1And2WindowMaskSettingsMirror_ = wram_[0x1204]; // BG1And2WindowMaskSettingsMirror -- $1204
    uint8_t& bg3And4WindowMaskSettingsMirror_ = wram_[0x1205]; // BG3And4WindowMaskSettingsMirror -- $1205
    uint8_t& objectAndColorWindowSettingsMirror_ = wram_[0x1206]; // ObjectAndColorWindowSettingsMirror -- $1206
    uint8_t& mainScreenWindowMaskMirror_ = wram_[0x1207]; // MainScreenWindowMaskMirror -- $1207
    uint8_t& subScreenWindowMaskMirror_ = wram_[0x1208]; // SubScreenWindowMaskMirror -- $1208
    uint8_t& colorMathInitialSettingsMirror_ = wram_[0x1209]; // ColorMathInitialSettingsMirror -- $1209
    uint8_t& colorMathSelectAndEnableMirror_ = wram_[0x120A]; // ColorMathSelectAndEnableMirror -- $120A
    uint8_t& mainScreenLayersMirror_ = wram_[0x120B]; // MainScreenLayersMirror -- $120B
    uint8_t& subScreenLayersMirror_ = wram_[0x120C]; // SubScreenLayersMirror -- $120C
    uint8_t& bgModeAndTileSizeSettingMirror_ = wram_[0x120D]; // BGModeAndTileSizeSettingMirror -- $120D
    uint8_t& window2LeftPositionMirror_ = wram_[0x120E]; // Window2LeftPositionMirror -- $120E
    uint8_t& window2RightPositionMirror_ = wram_[0x120F]; // Window2RightPositionMirror -- $120F
    uint8_t& unknownRAM1210_ = wram_[0x1210];   // $1210: a 4th fixed-color byte written before the mirrors
    WramArray<5> unknownRAM1300_{wram_ + 0x1300}; // $1300-$1304: object-decoder slot countdowns ($FF = free)
    WramArray<10> unknownRAM1305_{wram_ + 0x1305}; // $1305-$130E: per-slot object stream index (5 words)
    WramArray<5> unknownRAM130F_{wram_ + 0x130F}; // $130F-$1313: per-slot alternation (platform edges, bridge ropes)
    WramArray<5> unknownRAM1314_{wram_ + 0x1314}; // $1314-$1318: per-slot half-width (platform variant 1)

    // ---- $1600-$160F: sound requests + the APU port writer's bookkeeping ----
    uint8_t& soundCh1_ = wram_[0x1600];         // RAM_SMB1_Global_SoundCh1 $1600 -> $2140
    uint8_t& soundCh2_ = wram_[0x1601];         // SoundCh2 -- $1601 -> $2141
    uint8_t& musicCh1_ = wram_[0x1602];         // MusicCh1 -- $1602 -> $2142
    uint8_t& soundCh3_ = wram_[0x1603];         // SoundCh3 -- $1603 -> $2143
    WramArray<4> soundShadow1604_{wram_ + 0x1604}; // $1604-$1607: last value sent per port
    uint8_t& unknownRAM1608_ = wram_[0x1608];   // $1608
    uint8_t& unknownRAM1609_ = wram_[0x1609];   // $1609
    WramArray<4> soundRetry160A_{wram_ + 0x160A}; // $160A-$160D: frames the echo has mismatched
    uint8_t& unknownRAM160E_ = wram_[0x160E];   // $160E
    uint8_t& soundCh3PanToggle160F_ = wram_[0x160F]; // $160F: alternates $00/$80 on coin/1up/fireball/cannon
    uint8_t& frameAdvanceDebugActiveFlag_ = wram_[0x15E5]; // FrameAdvanceDebugActiveFlag -- $15E5
    uint8_t& unknownRAM1680_ = wram_[0x1680];   // $1680
    uint8_t& unknownRAM1681_ = wram_[0x1681];   // $1681
};

} // namespace Games::SMB1
