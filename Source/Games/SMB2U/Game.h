#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <array>
#include <vector>

#include "Games/Guest/Guest.h"
#include "Games/Guest/Player.h"
#include "Games/SMB2U/RegisterMachine.h"
#include "Games/Common/Foreign.h"
#include "Games/Common/LevelSource.h"
#include "Games/Common/PauseItems.h"
#include "Core/PPU.h"
#include "Randomizer/CheckTints.h"

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
class Fiber;
} // namespace Soup

namespace Games::SMB2U {

// Super Mario Bros. 2 (USA) as it runs inside Super Mario All-Stars,
// hand-translated from SMB2U/Routine_Macros_SMB2U.asm in the disassembly
// checkout. Launched by the SMAS shell's GameMode08 ($7FFF00 == 6) and
// returned from via SMAS_ResetToSMASTitleScreen -- see
// Games::SMAS::Cartridge. The plan is docs/SMB2U_PORT_PLAN.md; read its
// sections 1, 2 and 4 before changing anything here.
//
// How this module differs from SMB1's and SMBLL's, deliberately:
//
// 1. **It runs on a Soup::Fiber.** SMB2U is not a per-frame state machine:
//    its screens are straight-line code with "wait for VBlank" spin loops
//    in the middle. The translated code keeps that shape; the four
//    WaitForVBlank variants are the only places it yields. RunFrame()
//    resumes the fiber until it next waits, then runs SMB2U_VBlankRoutine
//    on the host stack if NMI is enabled. Consequences for anyone writing
//    code here:
//      - Never keep an object with a non-trivial destructor alive *across
//        a wait* (a call that can yield): if the game exits to the shell
//        while suspended there, the fiber is destroyed without unwinding
//        (Soup::Fiber's class comment). A std::string that is built and
//        destroyed between two waits is fine.
//      - Exiting to the shell is ExitToShell(), which never returns.
//      - Do not add a yield anywhere else. Loops that spin on something
//        other than the VBlank flag (the layer loaders' `$13` loops run
//        with NMI off) terminate on their own.
//
// 2. **All game RAM lives in Soup::Bus WRAM at its real address** -- there
//    are no C++ members shadowing RAM bytes and no RamMap registry (user
//    decision 2026-09-23; memory note `smb2u-ram-in-bus-wram`). Addresses
//    come from Generated/Defs.h, generated from the disassembly's own maps
//    by Tools/Smb2uIndex/gen_defs.py. `Ram::NorSpr_XPosLo + x` is
//    `LDA $29,x`. Members hold only host-side state: the fiber, NMI enable,
//    counters for the debug panel.
//
// 3. **Addresses come from Tools/Smb2uIndex/labels.json, not from label
//    names.** The listing's CODE_xxxxxx names are SMASW (USA) addresses;
//    whole regions of banks $00, $11 and $12 sit elsewhere in SMAS (USA).
//    Every routine comment below gives the name *and* the cartridge
//    address. Constants are evaluated left to right, as asar does (plan
//    section 2.6): write them with explicit parentheses in that order.
//
// Translation rules otherwise as SMB1's: every
// `if ...(!ROM_SMB2U_U|!ROM_SMB2U_E|!ROM_SMB2U_J)` takes its `== $00` (SMAS)
// arm, USA is the `else` of the PAL/Japanese ifdefs, and the SRAM
// copy-detection check is deliberately not translated (memory note
// `smas_anti_piracy_sram_check`). Direct page: main code runs with D =
// $0000, so `.b $xx` is $00xx; the VBlank routine and init temporarily set
// D = $2100 (PPU registers) or $4300 (DMA registers), and a `.b` operand
// there is a register.
//
// Status (P0.2): init (CODE_11803C's SMAS arm), the four WaitForVBlank
// variants, the joypad poll, SMB2U_VBlankRoutine with its OAM/Mode 2/
// palette DMA, the stripe-image loader and the APU port writer, the IRQ
// routine, and the Mode 2 offset table builder are translated, plus the
// head of the title screen (TitleScreen.cpp) up to its first three waits --
// the real NMI enable. The rest of the title screen (M1) and everything
// from CODE_11817F on (M2+) are stubs that log once; the title stub blocks,
// waiting for VBlank forever, so the fiber and the VBlank path keep running.
class LevelFrameEngine;
class SpriteEngine;
class EndingEngine;

class Game {
    friend class LevelFrameEngine; // LevelFrame.cpp: the frame calls the units' wrappers
    friend class SpriteEngine;     // Sprites.cpp: collisions reach the player's door and death
    friend class EndingEngine;     // Ending.cpp: the ending borrows the waits, uploads and player

public:
    // Where the fiber starts. PowerOn is the cartridge's own path.
    // AfterTitleScreen runs the same init and then skips
    // SMB2U_ProcessTitleScreen, continuing with whatever world/level the
    // $7FFB00 unpack produced and the RAM the title screen would otherwise
    // have written left at its init values -- the debug launcher's way into
    // the level code without M1. (Plan section 4, rule 3.)
    enum class Entry { PowerOn, AfterTitleScreen, ForeignLevel };

    Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // SMB2U_InitAndMainLoop_Main ($118000: JMP CODE_11803C). Creates the
    // fiber; nothing runs until the first RunFrame().
    void Init(Entry entry = Entry::PowerOn);

    // Not in the cartridge: levels from other games (Games/Common/Foreign.h,
    // plan §4.4). As a guest: Init with Entry::ForeignLevel, straight from
    // the reset into the level the save buffer names (Boot::PrepareDetourLaunch
    // put the content's world and level there) -- no title, no character
    // select -- and the first way out of it a result (Foreign.cpp).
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
    // SMB2U_VBlankRoutine_Main ($1191C2) if NMI is enabled.
    void RunFrame();
    // SMB2U_IRQRoutine_Main ($11956C): the V-count raster split.
    void HandleIRQ(Soup::Bus& bus);

    // Set by ExitToShell(); Cartridge consumes it after the frame.
    bool TakeExitToShellRequest();
    // Not in the cartridge: the exit is Archipelago's access sending the game
    // back to game select (not the title). Taken once, with the exit.
    bool TakeExitToGameSelect() { return std::exchange(exitToGameSelect_, false); }

    // Opt-in changes from the cartridge's behaviour (the app's Enhancements
    // menu): faithful defaults, set by the app before each frame, never read
    // from a setting by the game itself.
    struct Options {
        // Keep Extra Hearts: the health upgrades from subspace mushrooms stay
        // from level to level (each level starting with the meter full),
        // and only a death takes them away.
        bool keepExtraHearts = false;
        // Bonus Chance wagers: before a spin's first reel is stopped, Up and
        // Down move coins onto the bet (any number, held to go faster), and
        // its lives won are multiplied by the bet, still capped at 99. For
        // Archipelago's coins: 99 of them otherwise take 99 spins.
        bool bonusWager = false;
        // The randomizer's level shuffle (docs/RANDOMIZER_PLAN.md,
        // Randomizer.cpp): 20 entries, slot level -> the level played there
        // (Level_CurrentLevel's numbering, 1-1 = 0 to 7-2 = 19). Empty: every
        // slot plays its own.
        std::vector<uint16_t> levelMap;
        // The enemy shuffle: Record::enemyMap (Randomizer/Catalog.h). Empty:
        // every enemy spawns as itself. An enemy from another world draws
        // from a GuGFX guest bank with that world's enemy graphics.
        std::vector<uint16_t> enemyMap;
        // The check catalogue (Randomizer/Checks.h): keep each location
        // checked -- a level left by a clear or a warp -- for TakeChecks.
        bool reportChecks = false;
        // Archipelago's items (docs/AP1_PLAN.md §10.7, §10.10), from the
        // file's unlocks. healthUpgrades: the life meter's extra hearts (0-2),
        // set whenever a level loads the meter (LoadCheckpointHP), and a
        // subspace mushroom then only refills it and is its check; -1, the
        // default, the cartridge's (a mushroom adds a heart). starTime: the
        // Starman's $04E1, 0 for none (it only vanishes); -1, the cartridge's
        // $3F.
        int8_t healthUpgrades = -1;
        // The counted item box (docs/ITEM_BOX_PLAN.md): a Starman used from
        // SMB2's slot in another game's box waits for SMB2's next level, which
        // starts with star power; TakeStartEffectsUsed says it was taken.
        bool pendingStar = false;
        // And SMB2's Mushrooms used from the box: each one a heart container
        // for the next level only, filled, up to the two extra SMB2 allows.
        uint8_t pendingMushrooms = 0;
        int16_t starTime = -1;
        // Archipelago's access (docs/AP1_PLAN.md §10.1): per slot
        // (Level_CurrentLevel's numbering), whether the file may play it. A
        // slot that is not open -- the next one after a clear, a warp jar's --
        // goes back to game select at its preview. Empty: every slot.
        std::vector<bool> slotAccess;
        // Archipelago: what each location shows until it is checked
        // (Randomizer/CheckTints.h). Empty in the faithful path: no tints.
        Randomizer::ItemClassLookup itemClasses;
        // A randomized file's characters (R4 unit 6, plan §6): who plays each
        // slot (Randomizer::CharacterIndex: 0 Mario, 1 Luigi, 2 Toad, 3
        // Peach). Empty: the character select, as ever; otherwise the select
        // picks the slot's at once.
        std::vector<uint8_t> slotCharacters;
        // Guest players (R6.3, Games/Guest/Player.h, GuestPlayerHost.cpp):
        // another game's character (a Randomizer::Character; -1: none,
        // SMB2U's own player) plays SMB2U's levels as himself, his power-up
        // from his profile. Only the app and the checks set it.
        int8_t guestPlayer = -1;
        uint8_t guestPlayerPowerUp = 0;
        // The Mario randomizer from every game's cast (R6.4): each of this
        // game's own slots' guest player (a Character, or -1; empty: none),
        // and every character's profile power-up to begin one with.
        std::vector<int8_t> slotGuests;
        std::array<uint8_t, 10> guestPowerUps{};
        // The characters as Archipelago items (AP2 2c): which of the select's
        // four may be chosen (bit Randomizer::CharacterIndex; 0: every one,
        // as ever), and where the picker wants its cursor (a CharacterIndex;
        // -1: wherever it is).
        uint8_t selectable = 0;
        int8_t selectWanted = -1;
        // A content pack's music for an area in place of its own song
        // (docs/EDITOR_PLAN.md §8, E4; SetLevelMusic). Unset: the cartridge's.
        Smb2AreaMusic areaMusic;
        // A content pack's reskin for a cartridge area (docs/EDITOR_PLAN.md,
        // E9 step 6; ApplyPackReskin). Unset: the cartridge's graphics.
        Smb2AreaReskin areaReskin;
        // A content pack's levels (docs/EDITOR_PLAN.md, E8; LevelSource.h):
        // asked at the preview for the slot about to play. Unset: the
        // cartridge's.
        Smb2LevelSource levelSource;
        // A content pack's campaign (E8 step 5; Campaign.cpp): its worlds in
        // place of the cartridge's (Replace) or after 7-2 (Add). Unset: the
        // cartridge's.
        SmbCampaignPtr campaign;
    };
    void SetOptions(const Options& options) { options_ = options; }
    // Not in the cartridge: the bank the level data and enemy lists are
    // read in -- the cartridge's $11, or a pack level's (Options::levelSource).
    uint8_t LevelDataBank() const { return packLevel_ ? packLevel_->bank : uint8_t{0x11}; }
    // Debug: play `level` as a pack level from here (its tables on the ROM,
    // its bank), or the cartridge's again for none -- the relocation A/B.
    void DebugUsePackLevel(const std::optional<Smb2PackLevel>& level);
    // Debug: where the file is in Options::campaign (Campaign.cpp).
    struct CampaignPlaceInfo {
        bool in = false;
        int world = 0, level = 0;
        bool inContent = false;
    };
    CampaignPlaceInfo DebugCampaignPlace() const;
    // Debug: SMB2U_SaveGame_Main now (the pause menu's SAVE), and whether
    // the ending has started since the module was made.
    void DebugSaveGame() { SaveGame(); }
    bool DebugEndingStarted() const { return endingStarted_; }
    // Debug: SMB2U_BufferSpriteListData alone (the sublevel's enemy list
    // into $1B00), for the same A/B.
    void DebugBufferSpriteListData() { BufferSpriteListData(); }
    // A Randomizer::CharacterIndex as Player_CharacterGFXSet numbers him (its
    // palettes at $11BA9C are Mario's, Peach's, Toad's and Luigi's), and
    // back: the swap is its own inverse.
    static uint8_t CharacterGfxSet(uint8_t character) {
        constexpr uint8_t kTable[4] = {0x00, 0x03, 0x02, 0x01};
        return kTable[character & 3];
    }
    // The locations checked since the last call (Options::reportChecks).
    std::vector<uint32_t> TakeChecks() { return std::exchange(checks_, {}); }
    // Not in the cartridge (AP2 2c, UI's character picker): whether a level
    // intro showed since the last take -- the character select -- taken once a
    // frame.
    bool TakeLevelIntro() { return std::exchange(levelIntro_, false); }
    // The counted box's start effects taken since the last call (their
    // Randomizer::InventoryPendingKind): Options::pendingStar.
    std::vector<uint16_t> TakeStartEffectsUsed() { return std::exchange(startEffectsUsed_, {}); }
    // Not in the cartridge: an Archipelago item that acts once
    // (Randomizer/Items.h, docs/AP1_PLAN.md §6) -- a 1-up -- done at a
    // clean point (a frame a level ran). False: not now, ask again next frame. (A
    // power-up tier never comes here: it only unlocks, as a cap.)
    bool ApplyArchipelagoItem(uint32_t item);
    // Not in the cartridge: DeathLink (docs/AP1_PLAN.md §7). The lives this
    // game took since the last call -- its own deaths, and a detour's it
    // hosted (a guest's level takes none of the host's) -- and the kills
    // KillForDeathLink carried out, which Cartridge keeps from being sent
    // back out.
    int TakeDeaths() { return std::exchange(deaths_, 0); }
    int TakeDeathLinkKills() { return std::exchange(deathLinkKills_, 0); }
    // Another slot's death: the player dies now, as the pause menu's
    // L+R+Select kills him, at a level frame the pause menu would allow and
    // outside a vase, the Hawkmouth or a screen exit. False: not now.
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
    // Not in the cartridge: subspace mushroom `which` (0 or 1) of the level
    // playing -- the content's, under the level shuffle -- was collected
    // (Sprites.cpp, the $3F mushroom's pickup). A check with
    // Options::reportChecks.
    void ReportMushroom(uint8_t which);
    // The characters' power-ups to keep in their profiles since the last call
    // (Options::characterProfiles; R4 unit 6).
    std::vector<ForeignPlayer> TakeProfileReports() { return std::exchange(profileReports_, {}); }
    // A guest player's power-ups for his profile since the last call
    // (Options::guestPlayer): each change.
    std::vector<Guest::PlayerReport> TakeGuestPlayerReports() { return std::exchange(guestPlayerReports_, {}); }
    // After each frame (Cartridge): tint the tilemap entries of the checks on
    // screen by their item class (Options::itemClasses; Randomizer/CheckTints.h).
    void UpdateCheckTints();
    // A pack reskin's banked metatiles on screen, as BG1 guest tags (E9;
    // ReskinTags.cpp). Not in the cartridge.
    void UpdateReskinTags();
    // Where each CGRAM byte of the level palette came from in ROM (0: not
    // the ROM's), as BufferLevelPalette and its helpers built it: the
    // editor's remap view (E9 step 6), as the other games' do.
    const std::array<uint32_t, 0x200>& DebugPaletteSources() const { return paletteSource_; }
    // Options::keepExtraHearts: a subspace mushroom found with the meter
    // already at its four-heart most is a green 1-up mushroom instead --
    // drawn green from its spawn and paying a life (and a refill) when
    // collected. Always false with the option off.
    bool GreenOneUpMushroom() const;

    // --- debug / headless verification ---
    bool NmiEnabled() const { return nmiEnabled_; }
    unsigned long long VBlankCount() const { return vblankCount_; }
    unsigned long long FrameCount() const { return frameCount_; }
    std::size_t FiberStackHighWater() const;
    unsigned long long FiberYields() const;
    // Every stub reached so far, as "name (milestone)".
    const std::set<std::string>& StubsHit() const { return stubsHit_; }
    // Debug: run SMB2U_UpdateMode2ScreenScrollingData for a given screen
    // index (0/2/4) and frame index, as the title's story crawl would, so
    // Tools/Smb2uIndex/mode2_model.py can check every input, not just the
    // one the title's head leaves behind. Host side only.
    void DebugRunMode2Update(uint8_t screen, uint16_t frame);
    // Debug: the level decoder's three steps on the current WRAM, exactly
    // as Tools/Smb2uIndex/oracle_level.py runs them in the cartridge's own
    // code -- CODE_12F240 once per fade step (with $FE = 15/13/11/9 and
    // restored after), CODE_12F4F1, CODE_12FAD5, then the level-data hacks
    // (on the cartridge SMB2U_LoadLayer2BGHeader runs between those two;
    // it writes nothing the hacks read). `beforeSublevel` is written to
    // WRAM just before CODE_12FAD5 -- state that only exists on a sublevel
    // load, such as being inside a vase. Host side only.
    void DebugDecodeLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeSublevel = {});
    // Debug (the editor's SMB2 codec, docs/EDITOR_PLAN.md E8): while set,
    // every entry the object pass (CODE_12F610) starts, as the stream's
    // pointer ($D9/$DA) and the offset of its first byte. Null stops it.
    using StreamLog = std::vector<std::pair<uint16_t, uint8_t>>;
    void DebugLogObjectStream(StreamLog* log) { debugStreamLog_ = log; }
    // Debug (E8 step 3, the editor's object outlines): while set with
    // DebugLogObjectStream, every write the object pass makes, as the index
    // in the stream log of the entry being drawn and the address written.
    struct LayoutWrite {
        uint32_t entry;
        uint32_t address;
    };
    void DebugLogLayoutWrites(std::vector<LayoutWrite>* log) { debugLayoutLog_ = log; }
    // Debug: M2 Unit 2's gate -- the terrain pass, then the level loader
    // CODE_1181A8 from CODE_1181E0 to SMB2U_UploadLayer3Graphics, exactly
    // as oracle_level.py's run_loader runs it in the cartridge's code
    // (the sprite list, the NMI enable and the VBlank wait are left out on
    // both sides). `beforeLoad` is written just before the loader part.
    void DebugLoadLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeLoad = {});
    // Debug: M2 Unit 3a's gate -- CODE_12FD9A on the current WRAM, as
    // oracle_level.py's run_layer2 runs it in the cartridge's code.
    void DebugDecodeLayer2() { DecodeLayer2Backgrounds_CODE_12FD9A(); }
    // Debug: M2 Unit 3b's gate -- the Layer 2 decode, DebugLoadLevel, then
    // (horizontal levels) the streaming loop, as oracle_level.py's
    // run_stream runs them. `beforeLoad` as for DebugLoadLevel.
    void DebugStreamLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeLoad = {});
    // Debug: M2 Unit 4's gate -- CODE_118921 and CODE_1181A8 up to the
    // main loop, every VBlank wait released at once with no VBlank routine,
    // as oracle_level.py's run_entry runs them. Called from the host at the
    // point SOUP_SMB2U_HOLD_BEFORE_LEVEL=1 holds the fiber (before CODE_118921).
    void DebugEnterLevel();
    // Debug: Unit 6's gate -- CODE_1185F8's load (up to its frame loop) and
    // CODE_1186E8's return (up to JMP CODE_1182CE), each with every VBlank
    // wait released at once, as oracle_level.run_subspace runs them.
    void DebugSubspaceEnter();
    // Debug: M4 Unit 1's gate -- CODE_118B8D (the level left) up to the jump
    // back into the level start, VBlank waits released at once, `pad(n)` the
    // controller at the n-th wait (oracle_level.run_level_exit feeds the same).
    // thenLoad: carry on into CODE_1181A8 (the next level's load and its
    // main loop) instead of stopping at the jump back into the level start.
    uint8_t DebugWager() const { return wager_; } // the Bonus Chance's bet (Options::bonusWager)
    void DebugLeaveLevel(std::function<uint16_t(unsigned)> pad, bool thenLoad = false);
    // Debug: M4 Unit 3's gate -- the pause menu, as DebugLeaveLevel
    // (oracle_level.run_pause).
    void DebugPause(std::function<uint16_t(unsigned)> pad);
    // Debug: called at each instant VBlank wait (DebugLeaveLevel/DebugPause)
    // with its count, before the release; M5's gate dumps the state there
    // and throws to stop.
    void DebugSetWaitHook(std::function<void(unsigned)> hook) { debugWaitHook_ = std::move(hook); }
    void DebugSubspaceLeave();
    // Debug: one VBlank routine as the NMI would run it (its wait armed:
    // WaitForVBlankFlag = 0 first), for Tools/Smb2uIndex/vblank_check.py.
    void DebugVBlank();
    // Debug: called with false just before and true just after every level
    // frame routine (CODE_14DF1F/CODE_14DFCB) -- M3's frame check.
    void SetDebugFrameHook(std::function<void(bool after)> hook) { debugFrameHook_ = std::move(hook); }
    // The guest player (R6) this level shows in its player's place, or null.
    Guest::PlayerEngine* DebugGuestPlayer() const { return guestPlayer_; }
    // Debug: the level frame's shared registers (the frame check dumps them).
    const Regs& DebugRegs() const { return cpu_; }
    // Guest enemies (Games/Guest, GuestHost.cpp): the Director that runs
    // other games' enemies in this game's levels. Cartridge sets it; only
    // an enemy shuffle with "enemies from all games" ever uses it.
    void SetGuestDirector(Guest::Director* director);
    // Debug: a guest `game`/`id` at world (x, y) -- the top-left of the cell
    // it stands in -- as if a list entry had named it.
    bool DebugSpawnGuest(uint8_t game, uint8_t id, int x, int y);

    // --- Guest mode (Games/Guest; SMB2U/Guest.cpp) ---
    // This game's enemies in another game's level: a second Game on its own
    // Bus runs only its sprite engine, against the scene GuestEngine.cpp
    // writes into its RAM. The cartridge's own run never calls these.
    void GuestInitialize();
    void GuestSpawnSlot(uint8_t slot, uint8_t id, uint16_t x, uint16_t y); // Sprites.cpp
    // Another game's attack on a slot: whether it hits, as a thrown thing
    // would, and the hit itself (SpriteEngine::GuestHit).
    bool GuestCanHitSlot(uint8_t slot) const;
    void GuestHitSlot(uint8_t slot);
    void GuestRunSprites();                                                // Sprites.cpp: one sprite frame
    // After GuestRunSprites: the slot that drew each OAM entry ($FF: none).
    const std::array<uint8_t, 128>& GuestOamOwners() const { return guestOamOwner_; }
    bool TakeGuestHurt() {
        const bool hurt = guestHurt_;
        guestHurt_ = false;
        return hurt;
    }
    // The worlds an enemy appears in (bit n: world n+1; Randomizer.cpp's
    // table), and a GuGFX bank of a world's sprite graphics: the global
    // sets, the world's two enemy sets, the Albatoss, and the fixed, level
    // and world sprite rows.
    static uint8_t HomeWorlds(uint8_t id);
    void GuestBankImage(uint8_t world, std::vector<uint8_t>& vram, std::vector<uint8_t>& objColors) const;

    // --- Guest player engine (SMB2U/GuestPlayer.cpp, R6.3) ---
    // This game's Mario, Luigi, Toad or Peach playing another game's level: a
    // second Game runs only its player, against the band GuestPlayer.cpp
    // writes into its RAM. The cartridge's own run never calls these.
    void GuestPlayerEngineInit(uint8_t gfxSet); // GuestInitialize, then the character's palette and stats
    void GuestPlayerEngineFrame();              // the player, then CODE_14DF9F's timers
    void GuestPlayerEngineDraw();               // SMB2U_DrawPlayerSprite
    void GuestPlayerEngineHurt();               // CODE_129A52

private:
    bool exitToGameSelect_ = false; // TakeExitToGameSelect
    // --- WRAM, through the bus (see point 2 above) ---
    uint8_t R8(uint32_t address) const;
    void W8(uint32_t address, uint8_t value);
    uint16_t R16(uint32_t address) const;
    void W16(uint32_t address, uint16_t value);
    // $4200 writes go through here so the host knows whether an NMI (and so
    // the VBlank routine) happens at the end of the frame.
    void WriteNmiTimen(uint8_t value);

    // --- the fiber body (Game.cpp) ---
    void FiberMain();
    void Reset_CODE_11803C();           // $11803C, SMAS arm
    void AfterTitleScreen_CODE_11815B(); // INC $06BF .. BRA CODE_11817F
    [[noreturn]] void ExitToShell();    // JML SMAS_ResetToSMASTitleScreen_Main

    // The four WaitForVBlank variants (plan section 1.1 table). Each has the
    // disassembly's three entry points; `.TurnOffFBlank` is unused by the
    // EndingPart1And2 and TitleWarpZone variants but translated anyway.
    enum class FBlank { TurnOn, TurnOff, Keep };
    void WaitForVBlank_Global(FBlank mode);                        // $118009/$118010/$118014
    void WaitForVBlank_EndingPart1And2(FBlank mode);               // $1291E4
    void WaitForVBlank_EndingPart3(FBlank mode);                   // $13E700
    void WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank mode); // $14F900
    // The spin loop shared by all four: `STZ flag / -: LDA flag / BPL -`.
    void SpinUntilVBlankReleases();

    // --- TitleScreen.cpp (M1) ---
    void ProcessTitleScreen();               // SMB2U_ProcessTitleScreen_Main ($128F48)
    void UploadTitleScreenGraphics();        // SMB2U_UploadTitleScreenGraphics_Main ($1387D8)
    void UploadCharacterSelectScreenGraphics(); // ..._UploadCharacterSelectScreenGraphics_Main ($138846)
    void BufferTitleScreenPaletteData();     // SMB2U_BufferTitleScreenPaletteData_Main ($13DC5E)
    void UploadTitleStripesAndPreview_CODE_14D84E(); // $14D84E
    void UploadLevelPreviewLevelTilemap();   // SMB2U_UploadLevelPreviewLevelTilemap_Main ($12F9BF)

    // --- CharacterSelect.cpp (M1b) ---
    void CharacterSelect_CODE_118983();           // $118927
    void LoadCharacterData_CODE_12FA39();         // $12FA35
    void WorldAndLifeStripes_CODE_118812(uint8_t x, uint8_t y); // $1187B6; X = world, Y = level
    // CODE_1191DB ($11917F) / CODE_1191B1 ($119155): A -> ones tile, `y`
    // <- tens tile or $BF; the two differ only in their digit tiles.
    uint8_t Digits_CODE_1191DB(uint8_t a, uint8_t& y);
    uint8_t Digits_CODE_1191B1(uint8_t a, uint8_t& y);
    void BufferCharacterSelectLifeCounterText();  // SMB2U_BufferCharacterSelectLifeCounterText_Main ($138D67)
    void CopyCharacterStripe(uint32_t table);
    void HighlightCurrentlySelectedPlayer();      // SMB2U_HighlightCurrentlySelectedPlayer_Main ($118A84)
    void UnhighlightPlayer_CODE_118B07();         // $118AAB
    void Arrow_CODE_14D1D3();                     // $14D1D3
    void BufferLevelPreviewPaletteData();         // SMB2U_BufferLevelPreviewPaletteData_Main ($13DCF6)
    void ResetColorSettings_CODE_14D194();        // $14D194
    void ResetBGLayerPositions();                 // SMB2U_ResetBGLayerPositions_Main ($14F92E)
    void ResetSublevelState_CODE_118896();        // $11883A

    // --- LevelLoad.cpp (M2 Unit 1): the level data decoder ---
    void ClearLevelBuffer_CODE_12F240();       // $12F240; X = $FE ^ $0F
    void DecodeAllSublevels_CODE_12F4F1();     // $12F4F1
    void LoadCurrentSublevel_CODE_12FAD5();    // $12FAD1 (JSL target, RTL)
    void HandleLevelDataHacks();               // SMB2U_HandleLevelDataHacks_Main ($12FF1A)

    // --- Layer2Decode.cpp (M2 Unit 3a): the Layer 2 background decoder ---
    void DecodeLayer2Backgrounds_CODE_12FD9A();  // $12FD9A (JSL target, RTL)

    // --- LayerStreamers.cpp (M2 Unit 3b) ---
    void UploadLevelStripes_CODE_119451();     // $1193F5
    void UpdateLayer2Tilemap();                // SMB2U_UpdateLayer2Tilemap_Main ($11945A)
    void UpdateLayer3Tilemap();                // SMB2U_UpdateLayer3Tilemap_Main ($158419)
    void StreamLevel_CODE_118257();            // $118257, the loader's horizontal tail loop
    void StreamLevelVertical_CODE_11833B();    // $118329, the vertical one
    void StreamLevelPasses(bool vertical);     // their shared body

    // --- LevelEntry.cpp (M2 Unit 4): the preview's exit, the loader, the main loops ---
    void LevelPreviewHoldAndExit_CODE_118921();  // $1188C5

    // --- The randomizer's level shuffle (Randomizer.cpp) ---
    // Not in the cartridge. While a level plays, Level_CurrentLevel, its
    // world, $0629 and the checkpoint hold the content's; the slot comes back
    // at a clear, a game over and a save.
    bool RandoLevelShuffleOn() const;
    void RandoEnterSlot();
    bool RandoSlotLocked() const; // Options::slotAccess: Level_CurrentLevel names a slot not open        // top of CODE_118921: the slot -> its level
    void RandoLeaveToSlot();      // a clear or a game over
    uint8_t RandoShownLevel() const;  // the level the screens name: the slot
    uint8_t RandoWorldOfLevel(uint8_t level) const;

    // --- The enemy shuffle, and GuGFX for its guests (Randomizer.cpp) ---
    // CODE_129EE3: slot `slot`'s new enemy from list entry `listIndex`.
    uint8_t RandoSpawnEnemy(uint8_t slot, uint8_t id, uint8_t listIndex);
    // The sprite engine's frame (CODE_129C6B): tags cleared, then each
    // slot's OAM entries noted before and after it runs.
    void RandoBeginSpriteFrame();
    void RandoBeforeSlot();
    void RandoAfterSlot(uint8_t slot);
    // The character the randomizer names for the slot about to be played
    // (Options::slotCharacters), as Player_CharacterGFXSet; nullopt: the
    // player chooses.
    std::optional<uint8_t> RandoSlotCharacter() const;
    void RandoSetSlotGuest(); // R6.4: slotGuest_ for the level being entered
    // CODE_11937D's OAM DMA: the tags go to the PPU with the OAM, and so do
    // the OBJ tints of Archipelago's check colours (a subspace mushroom's
    // cap: MushroomTints).
    void RandoSendGuestTags();
    std::array<Soup::PPU::ObjTint, 128> MushroomTints() const;
    // A new sublevel: its VRAM and palettes change, so the banks are rebuilt.
    void RandoForgetGuestBanks();
    // The guest bank an enemy draws from here: 0 when this world's enemy
    // graphics already hold it, else its home world's bank (built on need).
    uint8_t RandoGuestBank(uint8_t id);
    void LoadCheckpointHP_CODE_14E098();         // SMB2U_LoadCheckpointInformation's $14E098 entry
    void FadeOutAndDecodeTerrain_CODE_12F4D0();  // $12F4D0
    void FadeOutStep_CODE_14D1B2();              // $14D1B2
    void FadeInStep_CODE_14D1C2();               // $14D1C2
    void FadeOut_CODE_118B2E();                  // $118AD2
    void FadeIn_CODE_118B5A();                   // $118AFE
    void DisableNmi_CODE_1190FE();               // $1190A2
    void EnableNmi_CODE_11913B();                // $1190DF
    void UploadSpriteGraphics_CODE_138062();     // $138062
    void LoadCharacterPaletteAndData_CODE_12FA14(); // $12FA10
    void ClearSpriteSlots_CODE_14E35A();         // $14E35A
    void LoadLevel_CODE_1181A8();                // $1181A8; returns only in DebugEnterLevel
    bool LoadSublevel_CODE_1181B5();             // $1181B5 to the main loop; true = horizontal
    void HorizontalTail_CODE_11829F();           // after CODE_118257's loop
    void VerticalTail_CODE_118371();             // after CODE_11833B's loop
    void CheckIfLevelUsesAnHDMAGradient();       // SMB2U_CheckIfLevelUsesAnHDMAGradient_Main ($13FC89)
    void BufferHDMAGradient(uint8_t gradient);   // SMB2U_BufferHDMAGradient_Main ($14FAE8)
    void InitializeVaseInteriorWindowHDMA();     // SMB2U_InitializeVaseInteriorWindowHDMA_Main ($14D874)
    void UpdateVaseInteriorWindowHDMA_CODE_14D8A2(); // $14D8A2
    // --- A vase's interior (CODE_1185F8's flag-1 path; LevelGraphics.cpp) ---
    void CopyVaseLevelData_CODE_14E425();        // $14E425: the vase header to $1A00
    void LoadGenericVaseLevelData();             // SMB2U_LoadGenericVaseLevelData_Main ($12F44F) (LevelLoad.cpp)
    void UploadVaseGraphics_CODE_138AAB();       // $138AAB
    void VaseLayer2_CODE_139D53();               // $139D53
    void VaseLayer2Row_CODE_1397F3();            // $1397F3
    void VaseLayer3_CODE_14F666();               // $14F666
    void VaseLayer3Row_CODE_14F6F8();            // $14F6F8
    void VaseWindowColours_CODE_14D8EC();        // $14D8EC
    bool FrameAdvanceSkipsFrame();               // the SMAS debug mode's frame advance
    bool MainLoopHorizontal_CODE_1182CE();       // $1182CE; true = teleport
    bool MainLoopVertical_CODE_1183F9();         // $1183E7; true = teleport
    void Teleport_CODE_118321(bool vertical);    // $118321 / $118433 (the vertical one ends a vase warp)
    void FinishSplitOneShot();                   // not in the cartridge: the split one-shot IRQ the console fires mid-load
    void LeaveLevel_CODE_118B8D();               // $118B31: a death, game over (M4), the level cleared (M4)
    void LoadCheckpointInformation();            // SMB2U_LoadCheckpointInformation_Main ($14E061)
    void CharacterSelectScreen_CODE_14DA0A();    // $14DA0A: the character select screen after a death
    void CharacterSelect_CODE_1189EC();          // $118990: the character select from the preview graphics on
    bool VaseOrSubspace_CODE_1185F8();           // $1185A0: false if the level was left from inside
    void SubspaceEnter_CODE_1185F8();            // $1185A0 up to the frame loop CODE_1186D4
    void SubspaceLeave_CODE_1186E8();            // $118690 up to JMP CODE_1182CE
    void SubspaceFrame_CODE_14DEBC();            // $14DEBC (LevelFrame.cpp)
    void GenerateSubspaceLevelData();            // SMB2U_GenerateSubspaceLevelData_Main ($12F394) (LevelLoad.cpp)
    void SetLevelMusic();                        // SMB2U_SetLevelMusic_Main ($14E32E) (LayerStreamers.cpp)
    void SetLevelMusic_CODE_14E341();            // its second half, $0546 already set
    void PackAreaMusic();                        // not in the cartridge: a pack's music for the area (E4)
    void ApplyPackReskin();                      // and its reskin (E9; ReskinTags.cpp)
    void SubspaceStreamersEnter();               // CODE_14F0F7 / CODE_13F143 / CODE_158141
    void SubspaceStreamersLeave();               // CODE_14F139 / CODE_13F184 / CODE_158182
    void SubspaceStreamStep(bool allLayers);     // CODE_14F19A (+ CODE_13F1BF / CODE_1581BD)
    // --- LevelEntry.cpp (M4 Unit 1): the level cleared and the bonus chance ---
    enum class AfterLevel { CharacterSelect_CODE_118192, FirstLevelOfWorld_CODE_118172 };
    AfterLevel LevelCleared_CODE_118DF9();       // $118D9D
    void HandleNoSlotMachineBonus();             // SMB2U_HandleNoSlotMachineBonus_Main ($119015)
    void WaitFrames_CODE_1190AB(uint8_t frames); // $1190AB (CODE_1190A5/CODE_1190A9's loop)
    void SlotMachineSpin_CODE_118F1A();          // $118EBE: one coin's spin and payout
    void AdjustBonusWager();                     // not in the cartridge: Options::bonusWager's Up/Down
    void UploadBonusChanceGraphics_CODE_138A68(); // $138A68
    void BufferSlotMachineAndWarpZonePaletteData(); // $13DE8C
    void CoinAndLifeText_CODE_119149();          // $1190ED
    void InitializeSlotMachineReelRAMAndPayoutText(); // $14CD7D
    void InitializeSlotMachineReelRAMForNewSpin(); // $14CD50
    void HandleSlotMachineButtonPresses();       // $14CDA7
    void HandleSlowedDownSlotMachineReels();     // $14CE08
    void MoveSlotMachineReels();                 // $14CDD4
    void UpdateSlotMachineReelYPosition(uint8_t x); // $1390D7
    void DrawSlotMachineReels();                 // $14CF46
    void SlotMachinePalette_CODE_14D012();       // $14D012
    void SlotMachinePalette_CODE_14D021();       // $14D021
    void SlotMachinePaletteTail_CODE_14D0BB();   // $14D0BB
    void SlotMachineFlash_CODE_14D0C7();         // $14D0C7
    void HandleSlotMachine3CoinService();        // $15A2E6
    void ServiceTextColours_CODE_15A3D4(uint8_t x); // $15A3D4
    void Destination_CODE_14E30F();              // $14E30F: the level/sublevel/page of entrance $0537
    void WarpZone_CODE_118D1A();                 // $118CBE
    void GameOver_CODE_118C0F();                 // $118BB3
    // --- LevelEntry.cpp (M4 Unit 3): the pause menu ---
    enum class PauseResult { NotAllowed, Done, IntoVaseOrSubspaceLoop };
    PauseResult PauseMenu_CODE_11848F();         // $11846B
    void InitializePauseMenuWindowHDMATable();   // SMB2U_InitializePauseMenuWindowHDMATable_Main ($138FD5)
    void InitializePauseMenuWindowingAndColorMathParameters();
    void HandleLevelPauseMenuWindowingAndColorMath(); // ..._Main ($138EEB)
    void DrawPauseMenuSprites_CODE_14D269();     // $14D269
    void DrawHearts_CODE_13FB47();               // $13FB47 (PlayerGraphics.cpp)
    bool VaseOrSubspaceFrames_CODE_1186D4();     // $11867C
    void MovePauseAndGameOverMenuCursor();       // SMB2U_MovePauseAndGameOverMenuCursor_Main ($14DAB8)
    void ProcessPauseAndGameOverMenuOptions();   // SMB2U_ProcessPauseAndGameOverMenuOptions_Main ($14DAF4)
    void DrawMenuCursor_CODE_14D2FA();           // $14D2FA
    void DrawEndingMenuCursor_CODE_14DC1B();     // $14DC1B
    [[noreturn]] void SaveAndQuit_CODE_14DB29(); // $14DB29
    void SetSleepingMariosAnimationFrame();      // SMB2U_SetSleepingMariosAnimationFrame_Main ($138CCE)
    void SaveGame();                             // SMB2U_SaveGame_Main ($009152)
    void InitializeWavyScreenEffectRAM(uint8_t x); // SMB2U_InitializeWavyScreenEfffectRAM_Main ($14D345)
    void InitializeHDMAWaveEffectTable();        // SMB2U_InitializeHDMAWaveEffectTable_Main ($14D4C4)
    void WavyScreen_CODE_14D3A4();               // $14D3A4
    void StoreNewCheckpointInformation();        // SMB2U_StoreNewCheckpointInformation_Main ($14E02E)

    // --- LevelFrame.cpp (M3): the level's frame and its small leaves ---
    void LevelFrameHorizontal_CODE_14DF1F();      // $14DF1F
    void LevelFrameVertical_CODE_14DFCB();        // $14DFCB
    void KillPlayer_CODE_14E39F();                // $14E39F
    // The unit-sized pieces (stubs until their M3 unit lands).
    void PlayerNoInput_CODE_128000();             // $128000 (Unit 1)
    void Player_CODE_128008();                    // $128008 (Unit 1)
    void GuestPlayerHurt_CODE_129A52();           // $129A52: a guest player engine's damage (GuestPlayer.cpp)
    void GuestPlayerTimers_CODE_14DF9F();         // $14DF9F: and its timers
    void EnterDoor_CODE_128932();                 // $128932 (Unit 1)
    void DoorEntered_CODE_128B20();               // $128B20: a door sprite's collision (Unit 4b)
    // The player routines the ending's part 1 borrows (Player.cpp).
    void Player_CODE_1283D1();
    void Player_CODE_1280D2();
    void Player_CODE_12830B();
    void Player_UpdatePlayerSpritePosition_Y();
    // --- Ending.cpp (M5): SMB2U_ProcessTheEnding ($11905A) ---
    void ProcessTheEnding();
    void SetReturnPoint_CODE_13FA42();            // SMB2U_SetReturnPointForWhenLeavingVaseOrSubspace_Main
    void WriteTileAtSprite_CODE_13FA0D();         // $13FA0D: tile A under slot X (a mushroom block landing)
    void ScrollHorizontal_CODE_14EE7A();          // $14EE7A (Unit 2)
    void ScrollVertical_CODE_14E754();            // $14E754 (Unit 2)
    void DrawPlayerSprite();                      // SMB2U_DrawPlayerSprite_Main ($14E14A) (Unit 3)
    void DrawHealthCounter();                     // SMB2U_DrawHealthCounter ($13FB12) (Unit 3)
    void BufferCandleFlamePaletteAnimationData(); // (Unit 3)
    void BufferGiantPhantoBGPaletteAnimationData(); // (Unit 3)
    void BufferIceCrystalBGPaletteAnimationData(); // (Unit 3)
    void BufferLayer3StarBGPaletteAnimationData(); // (Unit 3)
    void DrawStationaryBobOmbDoor();              // SMB2U_DrawStationaryBobOmbDoor_Main ($15D11D) (Unit 3)
    void Sprites_CODE_129B00();                   // $129B00 (Unit 4)
    void BufferSpriteListData();                  // SMB2U_BufferSpriteListData_Main ($14E3DE) (Unit 4)

    // --- LevelGraphics.cpp (M2 Unit 2): the loader's graphics half ---
    void UploadGiantTreeOrIceRockFGGraphicsHack();   // SMB2U_UploadGiantTreeOrIceRockFGGraphicsHack_Main ($13873D)
    void UploadLevelGraphics_CODE_1385DA();          // $1385DA
    void UploadBossSpriteGraphics();                 // SMB2U_UploadBossSpriteGraphics_Main ($138780)
    void UploadLayer3Graphics();                     // SMB2U_UploadLayer3Graphics_Main ($1389A3)
    void ClearMode2TableAreaAndHideOam_CODE_14F9A0(uint8_t x); // $14F9A0; x = caller's X
    void PointAtLayer2Header_CODE_12F5EF();          // $12F5EB
    void LoadLayer2BGHeader();                       // SMB2U_LoadLayer2BGHeader_Main ($12FCF7)
    void PointAtLayer3Map16_CODE_14F634(uint8_t x);  // $14F634
    void ClearLayer3Map16Table_CODE_14F64A();        // $14F64A
    // SMAS_InitializeSelectedRAM_Entry2: fill bank:dest, $00 bytes, with $02.
    void InitializeSelectedRAM_Entry2(uint16_t dest, uint8_t bank);
    void Layer3Background_CODE_14F500();             // $14F500
    void Layer3Layout_CODE_14F538(bool randomArea = false); // $14F538 (true: CODE_14F555)
    void Layer3Block_CODE_14F5CF(uint8_t x);         // $14F5CF; x = caller's X
    void Layer3Patches_CODE_14F777();                // $14F777
    void Layer3Patches_CODE_14F782();                // $14F782
    void PointAtSublevelHeader_CODE_12F5D2();        // $12F5CE
    void BufferLevelPalette();                       // SMB2U_BufferLevelPalette_Main ($12F2EF)
    void BufferFixedBgRows_CODE_13DD50();            // $13DD50
    void BufferSpriteRowD0_CODE_13DC00();            // $13DC00
    void BufferAreaSpriteRows_CODE_13E457();         // $13E457
    void BufferVasePalette_CODE_12FF53();            // $12FF4F
    void SetFixedColorAndColorMath_CODE_14D0F2();    // $14D0F2

    // INC/DEC on a WRAM byte; returns the new value (for the flags).
    uint8_t Inc8(uint32_t address) {
        const uint8_t v = static_cast<uint8_t>(R8(address) + 1);
        W8(address, v);
        return v;
    }
    uint8_t Dec8(uint32_t address) {
        const uint8_t v = static_cast<uint8_t>(R8(address) - 1);
        W8(address, v);
        return v;
    }

    // `.b operand,x` with the direct page at `d`: D + the operand's low byte
    // + X, wrapping in bank 0 (native mode never wraps within the page).
    static constexpr uint32_t DirectPage(uint16_t d, uint32_t operand, uint16_t x) {
        return static_cast<uint16_t>(d + (operand & 0xFF) + x);
    }

    // --- Screens.cpp: helpers the title, preview, game over and ending share ---
    void ClearVram_CODE_14F953();                         // $14F953
    void ClearMode2TableAreaAndHideOam_CODE_14F9B0(uint8_t x); // $14F9B0; x = caller's X
    void HideOam_CODE_14F9F0();                           // $14F9F0
    void UploadVram_CODE_138AC4(uint16_t vramAddress);    // $138AC4: source $0D-$0F, size $0B
    // The callers' `LDA #src / STA $0D ... / JSR CODE_138AC4` prologue.
    void UploadVram(uint32_t source, uint16_t size, uint16_t vramAddress);
    void FadeOut_CODE_11961C();                           // $1195C0
    void FadeIn_CODE_11962D();                            // $1195D1

    void PollJoypadInputs();                 // SMB2U_PollJoypadInputs_Main ($14FA99)
    void CheckWhichControllersArePluggedIn(); // SMAS_CheckWhichControllersArePluggedIn ($0086F9)
    // SMB2U_InitializeMode2ScreenScrolling_Main ($14D78D). `a` is the A
    // register on entry -- the routine's only argument, stored as the
    // screen index (0, 2 or 4; an index into word tables).
    void InitializeMode2ScreenScrolling(uint8_t a);
    void UpdateMode2ScreenScrollingData();   // SMB2U_UpdateMode2ScreenScrollingData_Main ($14D7CF)

    // --- VBlank.cpp ---
    void VBlankRoutine();          // SMB2U_VBlankRoutine_Main ($1191C2)
    void VBlank_CODE_1192B7();     // $11925B: scroll/window/colour registers, IRQ arm, tail
    void UploadOamMode2AndPalette_CODE_11937D(); // $119321
    void CompressOamHighTable_CODE_1193F8();     // $11939C
    void UploadStripeImages_CODE_119523();       // $1194C7
    void UploadLevelPreviewOrPauseMenuGraphics(); // SMB2U_UploadLevelPreviewOrPauseMenuGraphics_Main ($138A10)
    void UpdateApuPorts_CODE_119640();           // $1195E4
    void DynamicGraphicsDma_CODE_138B2A();       // $138B2A: player/dynamic sprites, animated tiles
    void LevelTileAnimations();                  // SMB2U_LevelTileAnimations_Main ($138C0B)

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
    StreamLog* debugStreamLog_ = nullptr; // DebugLogObjectStream: port state, not WRAM.
    std::vector<LayoutWrite>* debugLayoutLog_ = nullptr; // DebugLogLayoutWrites: port state, not WRAM.
    // A content pack's level being played (Options::levelSource, Pack.cpp):
    // port state, not WRAM.
    std::optional<Smb2PackLevel> packLevel_;
    uint8_t packSlot_ = 0;
    bool packCleared_ = false; // the level just left was a pack level's, cleared: the next slot follows
    void PackEnterSlot();
    void PackLeaveToSlot(uint8_t action);
    // A content pack's campaign (Options::campaign, Campaign.cpp): the
    // file's place in it, port state, not WRAM.
    struct CampaignSlot {
        bool in = false;        // in the campaign's worlds (an Add campaign: not until the cartridge's 7-2)
        bool inContent = false; // its level entered (the preview has swapped it in)
        uint8_t world = 0, level = 0;
    };
    CampaignSlot campaign_;
    bool endingStarted_ = false; // DebugEndingStarted
    int16_t campaignPackLevel_ = -1;           // the place's pack level (content ID), or kCartridgeLevelOnly
    std::optional<uint8_t> campaignNextSlot_;  // a clear's next level, the campaign's (LevelCleared)
    struct CampaignShown {
        uint8_t world = 0, inWorld = 0, levels = 1; // the pause menu's world number - 1 (1-9), the preview's squares
        uint8_t tile = 0x81;                        // the preview's world tile: the world's shown label (1-9, A-Z)
    };
    bool CampaignOn() const;
    int16_t QueryPackLevel() const;            // the pack level the preview asks for: a start's, or the campaign's
    uint8_t CampaignShownSlot(const CampaignSlot& slot) const;
    void CampaignWriteSlot(uint8_t slot);
    void CampaignStart();
    void CampaignEnter();
    void CampaignLeave(uint8_t action);
    void CampaignCleared();
    void CampaignWarp();
    void CampaignSave();
    std::optional<CampaignShown> CampaignDisplay() const;
    // Options::bonusWager: port state, not WRAM.
    uint8_t wager_ = 1;      // coins on this spin
    uint8_t wagerHeld_ = 0;  // frames Up/Down has been held
    unsigned long long vblankCount_ = 0;
    unsigned long long frameCount_ = 0;
    // Consecutive yields inside one wait with no release: a watchdog for a
    // translation bug that leaves NMI off (the cartridge would hang too, but
    // silently; this makes it diagnosable).
    unsigned spinWithoutRelease_ = 0;
    bool spinWarned_ = false;
    std::set<std::string> stubsHit_;
    // DebugEnterLevel: WaitForVBlank returns at once (the NMI's DEC of the
    // flag, no VBlank routine), and the loader stops before the main loop.
    bool debugInstantVBlank_ = false;
    bool debugStopAtMainLoop_ = false;
    bool debugStopInSubspace_ = false; // return from CODE_1185F8 once its load is done
    bool debugStopAfterLevelExit_ = false; // CODE_118B8D returns before the level start
    Options options_;                      // SetOptions
    std::vector<uint32_t> checks_;         // TakeChecks
    int deaths_ = 0;                       // TakeDeaths
    int deathLinkKills_ = 0;               // TakeDeathLinkKills
    Randomizer::CheckTints checkTints_;         // UpdateCheckTints
    bool foreign_ = false;                      // a guest in another game's run (StartForeignLevel)
    std::vector<ForeignPlayer> profileReports_; // TakeProfileReports
    ForeignStart foreignStart_{};
    void ForeignStarAtStart(); // ForeignStart::star, on the level's first frame of play (Foreign.cpp)
    ForeignResult foreignResult_ = ForeignResult::None;
    void ForeignEnterLevel();                   // the guest's way in, in place of the character select
    // As a guest: the level ended this way. Parks the fiber: the game does no
    // more of its own, and Cartridge ends the detour after this frame.
    void EndForeignLevel(ForeignResult result);
    std::optional<ForeignRequest> hostRequest_;  // TakeForeignRequest
    ForeignResult hostResult_ = ForeignResult::None;
    std::optional<ForeignRequest> hostSlot_;     // the slot being played holds this other game's level
    void HostNoteForeignSlot();                  // CODE_118921's first step
    void HostPlayForeignLevel();                 // in place of the sublevel and its main loop
    bool tintLevelFrame_ = false;               // a level frame ran since the last UpdateCheckTints
    bool reskinLevelFrame_ = false;             // and since the last UpdateReskinTags
    bool guestLevelFrame_ = false;              // and since the last GuestPresent (else the guests are hidden)
    std::array<uint32_t, 0x200> paletteSource_{}; // DebugPaletteSources
    void NotePaletteSource(uint32_t colour, uint32_t rom, uint32_t bytes) { // (rom 0: not the ROM's)
        for (uint32_t k = 0; k < bytes && colour * 2 + k < 0x200; ++k) paletteSource_[colour * 2 + k] = rom ? rom + k : 0;
    }
    ReskinPatches reskin_;                      // the sublevel's pack reskin (E9), on the ROM's graphics layer
public:
    const ReskinPatches& DebugReskin() const { return reskin_; } // (the editor's canvas: its banked tiles)
private:
    ReskinPatches reskinBanks_;                 // whose pages are installed as guest banks
    bool reskinTagsSent_ = false;
    const void* skinPagesFor_ = nullptr;        // the reskin whose sprite pages are installed,
    uint8_t skinObsel_ = 0;                     // for this OBSEL
    bool apLevelFrame_ = false;                 // a level frame ran this RunFrame (ApplyArchipelagoItem)
    bool pendingStarArmed_ = false;             // Options::pendingStar taken: star power once he can move
    uint8_t boxHearts_ = 0;                     // Options::pendingMushrooms taken: this level's extra containers
    bool pauseMenuInput_ = false;               // the pause menu's CODE_118515 loop is running (PauseMenuOpen)
    std::vector<uint16_t> startEffectsUsed_;    // TakeStartEffectsUsed
    // The level shuffle (Randomizer.cpp): whether the level counters hold a
    // content level's, and the slot they stand in for. Armed once a game
    // starts (the save buffer unpacked).
    struct RandoState {
        bool armed = false;
        bool inContent = false;
        uint8_t slot = 0;
    } rando_;
    // The enemy shuffle's guests (Randomizer.cpp): per sprite slot, the ID
    // it was given and its bank; the OAM entries' banks for the PPU; the OAM
    // buffer before the slot now running; which worlds' banks are built.
    struct RandoGuest {
        uint8_t id = 0;
        uint8_t bank = 0;
    };
    std::array<RandoGuest, 9> randoGuests_{};
    std::array<uint8_t, 128> guestTags_{};
    std::array<uint8_t, 0x200> oamBefore_{};
    uint8_t guestBanksBuilt_ = 0; // bit per world
    bool guestTagsLive_ = false;
    // Archipelago's check colours on sprites (Options::itemClasses): the
    // slot that drew each OAM entry this frame (0xFF: none), and whether
    // OBJ tints were sent, so they are cleared once they stop.
    std::array<uint8_t, 128> tintOamOwner_{};
    bool tintOamLive_ = false;
    bool objTintsSent_ = false;
    std::function<uint16_t(unsigned)> debugInstantPad_; // DebugLeaveLevel's scripted pad
    std::function<void(unsigned)> debugWaitHook_;       // DebugSetWaitHook
    unsigned debugInstantVBlanks_ = 0;
    std::function<void(bool after)> debugFrameHook_;
    // The register file M3's register-level units share through the level
    // frame (RegisterMachine.h): what one leaves in A, X, Y and the carry,
    // the next reads.
    Regs cpu_;
    // Guest enemies (GuestHost.cpp): port state, not WRAM.
    Guest::Director* guestDirector_ = nullptr;
    // Guest mode (Guest.cpp): a hit on the host's player is reported, not
    // taken (SpriteEngine::DamagePlayer, KillPlayer_CODE_14E39F).
    bool guestMode_ = false;
    bool guestHurt_ = false;
    std::array<uint8_t, 128> guestOamOwner_{}; // GuestOamOwners
    bool GuestReportsHurt() {
        if (!guestMode_) return false;
        guestHurt_ = true;
        return true;
    }
    // A guest player (GuestPlayerHost.cpp, R6.3): port state, not WRAM.
    Guest::PlayerEngine* GuestPlayerAcquire();
    Guest::Tile GuestPlayerTileAt(int x, int y) const;
    Guest::PlayerHostView GuestPlayerView() const;
    bool GuestPlayerHostFrame();      // Player_CODE_128008, first: his frame in the normal state
    void GuestPlayerHostPlace();      // Player_CODE_128008, after: he is put where SMB2U put its player
    bool GuestPlayerHostHurt();       // SMB2U_DamagePlayer: his own damage; false: SMB2U's own (his death)
    bool GuestPlayerHostHides();      // SMB2U_DrawPlayerSprite: its player hidden
    void GuestPlayerHostHidesHearts(); // (R6.5)
    void GuestPlayerHostAfterFrame(); // the level loop, after the frame
    void GuestPlayerWriteProxy(const Guest::PlayerState& s);
    void GuestPlayerSounds(const Guest::PlayerState& s);
    void GuestPlayerAttacks();
    void GuestPlayerRideStep();       // on the sprite he rides, or off it
    int guestRideSlot_ = -1, guestRideX_ = 0;
    bool GuestPlayerCollision_CODE_128565(); // Player.cpp: the tile collision alone, on the proxy
    void GuestPlayerThrow_CODE_128468();     // Player.cpp: SMB2U's throw of what the proxy carries
    // Where a guest player holds what the proxy carries, if his own game
    // carries things (SMB3's characters), else false (GuestPlayerHost.cpp).
    bool GuestCarrySpot(int& x, int& y) const;
    void GuestPlayerCombineButtons();        // Player.cpp: SMB2U_CombineButtonInputs (X with Y)
    template <typename Engine>
    void ReportPlucks(const Engine& engine); // Player.cpp: pulled grass, as checks
    Guest::PlayerEngine* guestPlayer_ = nullptr;
    // Who is the guest player now (R6.4): Options::guestPlayer ("always play
    // as"), else this level's slot's (Options::slotGuests, or a detour's
    // ForeignPlayer::guest), else nobody (-1).
    int8_t GuestPlayerWho() const { return options_.guestPlayer >= 0 ? options_.guestPlayer : slotGuest_; }
    int8_t slotGuest_ = -1, guestPlayerBegunAs_ = -1;
    bool levelIntro_ = false; // TakeLevelIntro
    void SelectSkipLocked(int step); // CharacterSelect.cpp: AP2 2c's locked characters passed over
    void SelectPickerCursor();       // and the picker's cursor
    bool guestPlayerBegun_ = false, guestPlayerStepped_ = false, guestPlayerStar_ = false, guestPlayerAirborne_ = false,
         guestShown_ = false;
    // His own game stops the world this frame (a power-up's grow or shrink,
    // the flower's flash: PlayerState::freezesWorld): SMB2U's sprites hold
    // still and are only drawn, as while its camera moves a row
    // (NorSprStatus01_Normal), and so do the guest enemies.
    bool guestFreezesWorld_ = false;
    // His own game lets him hold nothing this frame (PlayerState::canHold:
    // SMB3's Tanooki statue, the shoe, the frog): SMB2U's hands lift, pull
    // and carry nothing for him -- the run button's press is masked, and a
    // sprite touching him from below is not carried off
    // (SpriteCollisionType01_HurtSpriteOnContact).
    bool guestHandsTied_ = false;
    uint8_t guestPlayerReported_ = 0, guestPlayerHP_ = 0, guestPlayerUpgrades_ = 0, guestPlayerStarTimer_ = 0;
    int guestPlayerX_ = 0, guestPlayerY_ = 0, guestPlayerFeet_ = 0, guestPlaceX_ = 0;
    std::vector<Guest::PlayerReport> guestPlayerReports_;
    struct GuestPending {
        bool pending = false;
        uint8_t game = 0, id = 0;
    } guestPending_; // RandoSpawnEnemy's pick from another game, for GuestTookEntry
    uint8_t GuestLevelTile(int x, int y) const;
    Guest::Tile GuestTileAt(int x, int y) const;
    Guest::HostView GuestHostView() const;
    void GuestDamagePlayer(); // SMB2U_DamagePlayer, from outside the sprite engine (Sprites.cpp)
    void GuestFrame();   // after the level frame
    void GuestPresent(); // with the OAM
    void GuestForget();  // a new sublevel, or into or out of a vase or subspace
public:
    // CODE_129EE3: whether a guest took the list entry the slot was about
    // to be filled from (the slot then stays empty).
    bool GuestTookEntry(uint8_t slot, uint8_t listIndex);
private:
};

} // namespace Games::SMB2U
