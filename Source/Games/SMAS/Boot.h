#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Games/Common/LevelSource.h"

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
} // namespace Soup

namespace Games::SMAS {

// Hand-translated from ROUTINE_SMAS_InitAndMainLoop in the disassembly
// (Routine_Macros_SMAS.asm) -- the real SMAS cart's boot entry point and
// main loop. Ported ahead of any subgame per the 2026-09-16 porting-order
// change (see CLAUDE.md): the shell is genuinely the cart's own entry
// point on real hardware, so this follows that real control flow instead
// of proving a subgame standalone first.
//
// Deliberately preserves the original's call structure and ordering
// ("overflow") even where a callee is still a stub -- each private
// method below names the exact disassembly routine it stands in for, so
// the shape of the boot sequence is visible in this class today, filled
// in incrementally as those routines get traced and translated.
//
// Deliberately NOT translated at all, per established project policy:
// - 65816 CPU/stack/direct-page/bank-register setup (SEI, CLC/XCE, the
//   stack-pointer and direct-page loads, PHK/PLB) -- artifacts of
//   resetting a CPU, not applicable to a C++ program.
// - The anti-piracy SRAM-mirroring check -- see the smas_anti_piracy_
//   sram_check memory note and Games::SMAS::SaveData.h: skipped outright
//   rather than relied on by Bus's incidental index-wrapping.
// - The console-region check (BIT PPUStatusFlag2 / region error screen)
//   -- no region-locking desired.
// - "CLI" / "wait for RAM_SMAS_Global_WaitForVBlankFlag": both exist to
//   synchronize the original's main loop with real hardware's NMI
//   timing. RunFrame() being called once per host frame already gives us
//   that synchronization for free.
class Boot {
public:
    Boot(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);

    // The 288-byte premade default save-file template (Tools/ExtractSaveTemplate's
    // output -- SMAS_PremadeSaveFileData_Main in the disassembly), consumed
    // by VerifySaveDataIsValid's repair mechanism (RepairSaveFileChunk).
    // Optional the same way SetTitleScreenAssets is: if never called, a
    // freshly-initialized or corrupt save chunk is left as VerifySaveDataIsValid's
    // own zeroing leaves it, rather than Nintendo's intended defaults --
    // Source/Platform/main.cpp calls this before Init() when
    // Assets/SaveTemplate/SMAS_PremadeSaveFileData.bin is present. `data`
    // must point to exactly 288 bytes; this copies it.
    void SetPremadeSaveFileData(const uint8_t* data, size_t size);

    // Tools/ExtractTitleScreenAssets's output -- the SMAS shell's own
    // title-screen/game-select graphics, tilemaps, and palette, used by
    // InitializeCurrentGamemode's UploadGraphicsAndTilemaps (mode 0 =
    // splash/title screen, mode 1 = game-select screen init). Each array
    // is exactly the size the corresponding ROM table occupies (see the
    // extractor's comments for how each size was derived), so unlike
    // SetPremadeSaveFileData there's no separate size parameter to
    // validate. Optional the same way SpcSongProvider::LoadEngine is: if
    // this is never called, UploadGraphicsAndTilemaps stays a no-op.
    struct TitleScreenAssets {
        std::array<uint8_t, 0x8000> titleScreenGfxSection1{};
        std::array<uint8_t, 0x1400> titleScreenGfxSection2{};
        std::array<uint8_t, 0x1000> splashScreenGfx{};
        // 0xC00, not the naive 0x800: the real DMA (confirmed via Mesen,
        // see kTriangleTransitionEffectDmaSize) reads up to offset 0x400
        // plus a 0x800-byte transfer, i.e. up to byte 0xBFF -- 0x800 alone
        // would let the last few animation frames read past the end.
        std::array<uint8_t, 0xC00> triangleTransitionalEffectGfx{};
        std::array<uint8_t, 0x800> triangleTransitionalEffectTilemap{};
        std::array<uint8_t, 0x800> titleScreenTilemap{};
        std::array<uint8_t, 0x8000> boxArtGfxSection1{};
        std::array<uint8_t, 0x5800> boxArtGfxSection2{};
        std::array<uint8_t, 0x1000> gameSelectScreenTilemap{};
        std::array<uint8_t, 0x200> gameSelectScreenPalette{};

        // Used by GameMode00_SplashAndTitleScreen's IntroProcess family, not
        // by InitializeCurrentGamemode: the real title/splash colors
        // (Dark loads first, Light is faded into once lights come on) and
        // the "SUPER MARIO ALL-STARS" logo's own character graphics
        // (uploaded to VRAM $6000 once the splash fades out).
        std::array<uint8_t, 0x200> titleScreenPaletteDark{};
        std::array<uint8_t, 0x200> titleScreenPaletteLight{};
        std::array<uint8_t, 0x2000> titleScreenTextGfx{};

        // SMAS_FileSelectGFX_Main (Routine_Macros_SMAS.asm:8812), USA/E ROM
        // address $2CD800: the file-select window's controller-icon tile
        // graphics, uploaded by GameMode02's wipe-in-finished setup (see
        // gameSelectUploadFileSelectGfxFlag_). Extracted as the whole
        // bank-tail (real controller-icon data followed by the
        // disassembly's own "blank fallback" data, concatenated) since the
        // exact split isn't determinable from the source alone -- the real
        // DMA transfer size (SMAS_FileSelectGFX_Main_ControllerEnd-Main in
        // the original) needs pinning down by inspecting tile content
        // against the real ROM once this is visually testable.
        std::array<uint8_t, 0x2800> fileSelectGfx{};
    };
    void SetTitleScreenAssets(const TitleScreenAssets& assets);

    // Tools/ExtractAudio's two sample-bank upload streams (SPC700/
    // RandomChatterSamples.bin and SPC700/MainSamples.bin, in the ROM's
    // own upload-block wire format), which the shell streams into APU RAM
    // at runtime to swap the title screen between the character-chatter
    // voice clips and the real instruments -- see
    // UploadRandomTitleScreenChatteringSample / UploadMainSampleData.
    // Optional the same way SetTitleScreenAssets is: if never called,
    // those routines skip the upload and only apply their state/sound
    // side effects (the engine then keeps whatever bank it booted with).
    struct AudioSampleData {
        std::vector<uint8_t> randomChatterSamples;
        std::vector<uint8_t> mainSamples;
        // SMB1Bank1FMacros' SMB1MusicBank (shared by SMB1 and SMBLL), the
        // upload stream GameMode07 streams into APU RAM before launching
        // either game. SMB2U/SMB3 banks arrive with their own ports.
        std::vector<uint8_t> smb1MusicBank;
        // SMB2U_UploadMusicBank_MusicBank ($1FC000), for
        // SMAS_UploadSMB2UMusicBank.
        std::vector<uint8_t> smb2uMusicBank;
        // SMB3_UploadMusicBank_LevelMusicBank ($0C8000), for
        // SMAS_UploadSMB3LevelMusicBank ($008B37). SMB3 swaps it for the
        // overworld bank ($07C000) itself on the way to the map and back
        // (docs/SMB3_PORT_PLAN.md 2.4); that one rides along here so the
        // app loads both in one place, and Cartridge hands it to SMB3.
        std::vector<uint8_t> smb3LevelMusicBank;
        std::vector<uint8_t> smb3OverworldMusicBank;
    };
    void SetAudioSampleData(const AudioSampleData& data);

    // ROUTINE_SMAS_InitAndMainLoop's "Main:" body, from CODE_00803B
    // onward (everything before it is CPU reset/anti-piracy/region-check,
    // excluded per the class comment above).
    void Init();

    // One iteration of ROUTINE_SMAS_InitAndMainLoop's main loop body
    // (CODE_00807D onward), called once per host frame in place of the
    // original's vblank-flag spin.
    void RunFrame();

    uint32_t FrameCounter() const { return frameCounter_; }
    uint8_t GameMode() const { return gameMode_; }
    uint8_t TitleScreenState() const { return titleScreenState_; } // probe/debug view

    // SMAS_ResetToSMASTitleScreen_Main (Routine_Macros_SMAS.asm:154-194):
    // what every subgame jumps to when it hands control back (X+Y quit,
    // game over without continue, pause-menu exit, demo end). The original
    // rewinds the stack, zeroes WRAM and re-uploads the SPC engine
    // (SMAS_InitializeMostRAM_UploadSPCEngine), then re-enters the main
    // loop with GameMode 0 / title-screen state 3 so the title fades back
    // in over the already-resident title graphics. Games::SMAS::Cartridge
    // calls this on a FRESHLY CONSTRUCTED Boot (its members are the WRAM
    // the original zeroes); this method does the rest: the register/APU
    // resets and the handful of fields the original sets afterwards.
    void ResetToTitleScreen();
    // Not in the cartridge: ResetToTitleScreen, then game select instead of
    // the title -- GameMode01's own set-up (its sample upload included),
    // as the title's Start leads there.
    void ResetToGameSelect();

    // SMAS_IRQ (Routine_Macros_SMAS.asm:811-822), the shell's V-count
    // raster-split handler; Cartridge routes Soup::IRQ here while the
    // shell is the active game (see the constructor).
    void HandleIRQ(Soup::Bus& bus);

    // RAM_SMAS_Global_Controller{Hold1,Hold2}CopyP{1,2} combined into one
    // 16-bit value per player, in Soup::Input::ControllerState's bit
    // layout -- the current frame's raw held-button state. Exposed the
    // same way the original RAM mirrors are: other ported routines
    // (menus, gameplay) read these rather than re-deriving them.
    uint16_t HeldP1() const { return heldP1_; }
    uint16_t HeldP2() const { return heldP2_; }

    // RAM_SMAS_Global_Controller{Press1,Press2}CopyP{1,2} combined the
    // same way: bits that transitioned 0->1 this frame ("just pressed").
    uint16_t PressedP1() const { return pressedP1_; }
    uint16_t PressedP2() const { return pressedP2_; }

    // TEST-ONLY, not part of any traced disassembly routine: directly runs
    // InitializeCurrentGamemode(mode)'s graphics/palette-mirror upload and
    // marks `mode` as current. For mode 0, also resets GameMode00's own
    // state machine (titleScreenState_ and friends) back to a fresh boot,
    // so repeated clicks always replay the splash/title sequence from the
    // start via the real, now-translated GameMode00_SplashAndTitleScreen
    // (driven every frame by RunFrame() as usual) rather than resuming
    // mid-sequence with stale VRAM content from a previous run -- this
    // was a real, confirmed bug (a tile editor showed stale
    // SplashScreenGFX sitting where IntroProcess03's real logo upload
    // should have landed). Lets a test harness put real title-screen/
    // game-select content on screen for visual verification -- see
    // Source/Platform/main.cpp.
    //
    // Known limitation for mode 1 (noted 2026-09-17, deliberately not
    // fixed): this skips GameMode01_InitializeGameSelectScreen, which is
    // where the real game calls UploadMainSampleData() -- so the APU is
    // still holding the boot-time chatter voice bank, and game-select
    // music/SFX play with the wrong "instruments". Nothing in the original
    // game ever reaches game select without passing through the title
    // screen, so this only affects the debug jump. If a "skip title
    // screen at boot" player setting is ever added, route it through
    // GameMode01 proper (or upload the main sample bank explicitly) rather
    // than through this method.
    void DebugForceGamemodeInit(uint8_t mode);

    // Debug, for the app's Level Select: what game select does to launch
    // `game` (0 SMB1, 1 SMBLL, 2 SMB2U, 3 SMB3) at `world`/`level`
    // (0-based) from the save file SRAM says is current -- the choices
    // GameMode02 would have written to SRAM, GameMode01's main samples,
    // then the real GameMode07 (the game's music bank) and GameMode08 (the
    // SRAM commit, the WRAM wipes, $7FFF00 and the $7FFB00 save buffer the
    // games read their starting world, lives and options from). Call on a
    // freshly reset shell (after ResetToTitleScreen), as the real path is;
    // Cartridge then starts the module $7FFF00 names.
    void DebugLaunchFromGameSelect(uint8_t game, uint8_t world, uint8_t level);
    // Game select's world and level for chunk file * 4 + game ($FF: NEW), as
    // its file window shows them.
    uint8_t DebugSelectedWorld(int chunk) const { return selectedWorldTable_[chunk & 0x0F]; }
    uint8_t DebugSelectedLevel(int chunk) const { return selectedLevelTable_[chunk & 0x0F]; }
    // Not in the cartridge: the randomizer's levels from other games
    // (Cartridge::BeginDetour). While another game is frozen, what game
    // select does for `game` (0-3) from the current save file: its music
    // bank (GameMode07) and GameMode08's SRAM commit, WRAM wipes, $7FFF00 and
    // $7FFB00 save buffer. The main samples are already resident, and the
    // frozen game's machine snapshot puts SRAM back afterwards.
    void PrepareDetourLaunch(uint8_t game, uint8_t world, uint8_t level);

    // Opt-in changes from the cartridge's behaviour (the app's Enhancements
    // menu), as the subgames' Options: faithful defaults, set by the app
    // before each frame, never read from a setting by the shell itself.
    struct Options {
        // Enhanced Save: game select offers SMB1's and SMB2U's files a level
        // as well as a world, up to the furthest reached, the way it does
        // The Lost Levels'. SMB1's furthest level comes from the file's
        // Enhanced Save block (Games/SMAS/EnhancedSave.h); SMB2U already
        // saves its level in the vanilla file and the shell ignored it.
        bool enhancedSaveSmb1 = false;
        bool enhancedSaveSmb2 = false;

        // Save modes (docs/RANDOMIZER_PLAN.md §2): L and R on game select
        // ask the app to switch between the Normal, Randomizer and
        // Archipelago save sets (TakeSaveModeStep). Off, L and R do nothing
        // there, as on the cartridge; the headless tools leave it off.
        bool saveModeSwitcher = false;
        // The active save mode (Games::SMAS::SaveMode's value).
        uint8_t saveMode = 0;
        // Randomizer mode: which (file, game) chunks already have a
        // randomizer record (a seed), bit file * 4 + game. Starting one
        // without asks the app for one first (PendingRecordRequest). One
        // with a seed whose file is still NEW shows as world 1 (1-1 in The
        // Lost Levels) and starts as a NEW file does, at the first level.
        uint16_t randomizerRecordMask = 0;
        // Archipelago mode: chunks (bit file * 4 + game) that cannot simply
        // start (Randomizer::ArchipelagoStartsToAsk) -- a file of another
        // multiworld, one not yet tied to one, a game outside the run.
        // Starting one asks the app first (PendingRecordRequest), which ties
        // the file or explains why not.
        uint16_t archipelagoAskMask = 0;
        // Archipelago mode (docs/AP1_PLAN.md §10.1): per chunk, which of its
        // game's slots the file's unlocks let it play -- bit n is slot n of
        // Randomizer::Levels (world-major: SMB1 and The Lost Levels four a
        // world, SMB2U three, world 7 two); for SMB3, bit w is world w (its
        // map decides the levels). Only for the chunks in
        // archipelagoAccessKnown (a file tied to its multiworld): game select
        // then offers only those slots, starts a new file at the first, and
        // buzzes a Start on a locked one.
        uint16_t archipelagoAccessKnown = 0;
        std::array<uint64_t, 16> archipelagoSlots{};
        // A content pack's campaigns (Custom mode; docs/EDITOR_PLAN.md, the
        // editors' leftovers): SMB1's, The Lost Levels' and SMB2's (game
        // select's subgames 0-2). A file in one shows and picks its place in
        // the campaign -- its worlds by what the game shows for them where
        // the shell's font has it (1-9, A-D), else by their place as a
        // number -- and its pick goes to the game through the file's
        // Enhanced Save section (EnhancedSave::kCampaignPick*). Null: none.
        std::array<Games::SmbCampaignPtr, 3> campaigns{};
    };
    void SetOptions(const Options& options) { options_ = options; }

    // --- The save-mode switcher and the randomizer's requests ------------
    // Port state, not the cartridge's: nothing here runs unless
    // Options::saveModeSwitcher is on.

    // A NEW file's $120-byte stripe: SMAS_PremadeSaveFileData's four chunks
    // with their checksums, exactly what VerifySaveDataIsValid's repair
    // writes. Games::SMAS::SaveData fills a missing file with it.
    static std::array<uint8_t, 0x120> BlankFileStripe(const std::array<uint8_t, 288>& premade);

    // +1 (R) or -1 (L) once, when the player asked to change save mode on
    // game select; 0 otherwise. The app switches SaveData, then calls
    // OnSaveModeSwitched.
    int TakeSaveModeStep();
    // Re-reads game select's tables from the new mode's SRAM.
    void OnSaveModeSwitched();
    // Re-reads them after the app changed which files have seeds, or erased
    // a file (EraseChunk). A file window already open shows its rows as they
    // were until it is opened again.
    void RefreshSaveTables() { ReadGameSelectSaveTables(); }
    // Erases chunk `x` (file * 4 + game) as the erase menu's YES does --
    // the file back to NEW, its Enhanced Save section cleared -- without the
    // menu: the other games of a multi-game seed go with the one erased.
    void EraseChunk(int x);
    // Which cartridge's file window is open and still (its four rows on
    // screen, none being chosen): its game, 0-3. nullopt otherwise.
    std::optional<int> FileWindowGame() const;
    // The file the game-select cursor is on (0-3).
    int SelectedFile() const { return currentlySelectedSaveFile_ & 3; }
    // Game select is up and settled (wiped in, no file chosen yet): the
    // mode label belongs on screen.
    bool GameSelectOverlayVisible() const;
    // ...and L/R would switch right now: no file window open or moving, no
    // cartridge sliding, no request pending. The L/R hints show only then.
    bool SaveModeSwitchAvailable() const;

    // The chunk (file * 4 + game) whose start is waiting for the app, if any:
    // a randomizer record in Randomizer mode, or, in Archipelago mode, what
    // Options::archipelagoAskMask names. Game select holds still until
    // AnswerRecordRequest.
    std::optional<uint8_t> PendingRecordRequest() const;
    // true: the file can start now (its record made, or it was started over).
    // false: back to the file window. Acted on in the next frame, like a
    // button press.
    void AnswerRecordRequest(bool proceed);
    // The chunk the erase menu just erased, once, so the app can drop its
    // record.
    std::optional<uint8_t> TakeErasedChunk();

private:
    Soup::Bus& bus_;
    Soup::PPU& ppu_;
    Soup::APU& apu_;
    Soup::Input& input_;
    Soup::IRQ& irq_;

    uint8_t gameMode_ = 0;      // RAM_SMAS_Global_GameMode
    uint32_t frameCounter_ = 0; // RAM_SMAS_Global_FrameCounter

    uint16_t heldP1_ = 0;
    uint16_t heldP2_ = 0;
    uint16_t pressedP1_ = 0;
    uint16_t pressedP2_ = 0;
    // RAM_SMAS_Global_P{1,2}CtrlDisable{Hi,Lo} combined: despite the
    // "disable" name (likely dual-purposed/aliased RAM in the original),
    // this routine only ever uses them as last frame's raw held state,
    // purely to compute PressedP1_/PressedP2_ -- not exposed, since
    // nothing outside this edge-detection computation reads them.
    uint16_t previousHeldP1_ = 0;
    uint16_t previousHeldP2_ = 0;

    // SMAS_GameModeSettings_AllowSpritesFlags (Routine_Macros_SMAS.asm's
    // DATATABLE_SMAS_GameModeSettings): whether RunFrame() should reset/
    // recompress the OAM staging buffer for the current game mode. Small
    // enough, and load-bearing enough for this routine's own control
    // flow, to transcribe directly rather than treat as an extractable
    // asset (unlike graphics/audio/palette/tilemap content).
    static constexpr std::array<uint8_t, 32> kAllowSpritesFlags = {
        1, 1, 1, 1, 1, 1, 1, 1,
        1, 0, 0, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, 1,
    };

    // --- SMAS_UpdateVariousRegisters_Main's backing WRAM mirrors ---
    // (Routine_Macros_SMAS.asm line 929). The original stores these as
    // individually-addressed bytes laid out to match adjacent hardware
    // register pairs exactly, so a single 16-bit store flushes two
    // registers at once (e.g. BG1AddressAndSize + BG2AddressAndSize in
    // one shot, since $2107/$2108 are adjacent) -- combined into uint16_t
    // pairs here rather than replicating that layout trick, and written
    // out via Soup::Bus::Write16. Nothing sets these to anything but 0
    // yet (see InitializeCurrentGamemode's TODO), so UpdateVariousRegisters
    // currently flushes an all-zero, but real and correctly-wired, state.
    uint8_t oamSizeAndDataAreaDesignation_ = 0; // $2101
    uint16_t bg1And2AddressAndSize_ = 0;        // $2107 (BG1SC) + $2108 (BG2SC)
    uint8_t bg3AddressAndSize_ = 0;             // $2109 (BG3SC)
    uint8_t bg1And2TileDataDesignation_ = 0;    // $210B
    uint16_t layer1XPos_ = 0, layer1YPos_ = 0;  // BG1HOFS/VOFS ($210D/$210E)
    uint16_t layer2XPos_ = 0, layer2YPos_ = 0;  // BG2HOFS/VOFS ($210F/$2110)
    uint16_t layer3XPos_ = 0, layer3YPos_ = 0;  // BG3HOFS/VOFS ($2111/$2112)
    uint8_t fixedColorData1_ = 0, fixedColorData2_ = 0, fixedColorData3_ = 0; // $2132 x3
    uint16_t mainAndSubScreenLayers_ = 0;       // $212C (TM) + $212D (TS)
    uint16_t mainAndSubScreenWindowMask_ = 0;   // $212E (TMW) + $212F (TSW)
    uint16_t bgWindowMaskSettings_ = 0;         // $2123 (W12SEL) + $2124 (W34SEL)
    uint8_t objectAndColorWindowSettings_ = 0;  // $2125 (WOBJSEL)
    uint16_t colorMathSettings_ = 0;            // $2130 (CGWSEL) + $2131 (CGADSUB)
    uint16_t bgModeAndMosaic_ = 0;              // $2105 (BGMODE) + $2106 (MOSAIC)

    // RAM_SMAS_Global_OAMBuffer: 128 sprites x 4 bytes (XDisp, YDisp,
    // TileNum, Attr), matching Soup::PPU's own OAM low-table layout --
    // staged here rather than written straight to the PPU's OAM port,
    // same as the original (something not yet translated DMAs this to
    // real OAM during VBlank).
    std::array<uint8_t, 512> oamBuffer_{};

    // RAM_SMAS_Global_OAMTileSizeBuffer: one byte per sprite (only bits
    // 0-1 meaningful -- size/X-MSB code 0-3); RAM_SMAS_Global_UpperOAMBuffer:
    // the same 128 values packed 4-per-byte into real hardware's OAM
    // high-table format (32 bytes), by CompressOAMTileSizeBuffer.
    std::array<uint8_t, 128> oamTileSizeBuffer_{};
    std::array<uint8_t, 32> upperOAMBuffer_{};

    // SMAS_PremadeSaveFileData_Main, set via SetPremadeSaveFileData; see
    // VerifySaveDataIsValid's comment for why it's not applied yet.
    std::array<uint8_t, 288> premadeSaveFileData_{};
    bool hasPremadeSaveFileData_ = false;

    // Set via SetTitleScreenAssets; see InitializeCurrentGamemode.
    TitleScreenAssets titleScreenAssets_{};
    bool hasTitleScreenAssets_ = false;

    // Set via SetAudioSampleData; see UploadMainSampleData.
    AudioSampleData audioSampleData_{};
    bool hasAudioSampleData_ = false;

    Options options_; // SetOptions
    // Options::enhancedSave*: whether `subgame`'s file window offers a level.
    bool EnhancedLevelSelect(int subgame) const;
    // A pack campaign's game select (Options::campaigns), not in the
    // cartridge: a place is 1-based, an Add campaign's cartridge worlds
    // first.
    const Games::SmbCampaign* CampaignOf(int subgame) const;
    int CampaignCartridgeWorlds(int subgame) const; // before the campaign's: Add's 8 / 13 / 7, Replace's 0
    int CampaignPlaceLevels(int subgame, int place) const;
    std::array<uint16_t, 2> CampaignPlaceTiles(int subgame, int place) const; // the tens and units tiles (top halves)
    void GameSelectAdjustCampaign(int x);
    void UpdateCampaignPlaceDisplay(int x);
    void BufferCampaignPlaces(int subgame);
    std::array<bool, 16> campaignFile_{}; // a chunk shown and picked by its campaign place

    // The save-mode switcher and the randomizer's requests (port state, see
    // the public half above).
    int8_t saveModeStep_ = 0;
    uint8_t pendingRecordChunk_ = 0xFF;  // 0xFF: none
    uint8_t recordAnswer_ = 0;           // 0 none, 1 proceed, 2 back
    uint8_t erasedChunk_ = 0xFF;         // 0xFF: none
    // Archipelago's access (Options::archipelagoSlots): whether chunk x's
    // game select position (world, level: 1-based, as the tables hold them)
    // is a slot its file may play; the next such position (step +1 or -1,
    // wrapping) into the tables; and the first, when the one shown is not.
    bool ArchipelagoAccessKnown(int x) const;
    bool ArchipelagoSlotOpen(int x, int world, int level) const;
    // An open slot, or the file's saved position even while locked: what game
    // select may show and step to.
    bool ArchipelagoSelectable(int x, int world, int level) const;
    bool ArchipelagoStep(int x, int step);
    void GameSelectAdjustArchipelago(int x);
    // Randomizer mode, and `x` has no record: its start waits for one. Or
    // Archipelago mode, and `x` is in Options::archipelagoAskMask.
    bool NeedsRandomizerRecord(int x) const;
    // GameSelectConfirmFile, unless the app has to answer first.
    void ConfirmFileOrRequestRecord(int x);
    // SMAS_ClearSaveData_Main's writes for chunk x (the erase menu's YES and
    // EraseChunk), before VerifySaveDataIsValid restores it as NEW.
    void ClearSaveChunk(int x);

    // DATATABLE_SMAS_GameModeSettings (Routine_Macros_SMAS.asm line 9372,
    // ROM $00883D in the USA ROM). InitializeCurrentGamemode is only ever
    // called with mode 0 (splash/title screen) or mode 1 (game-select
    // screen init) -- confirmed by checking every JSL
    // SMAS_InitializeCurrentGamemode_Main call site in the disassembly --
    // so despite the source's tables nominally being indexed by game mode
    // (0-9), only 2 entries of each ever get read; UploadGraphicsAndTilemaps'
    // own jump table (DATA_0085A5) likewise only has 2 entries. Small,
    // load-bearing, region-specific (USA ROM) structural constants, same
    // rationale as kAllowSpritesFlags above -- transcribed directly rather
    // than extracted.
    static constexpr std::array<uint8_t, 2> kOAMSizeAndDataAreaDesignation = {0x03, 0x00};
    static constexpr std::array<uint8_t, 2> kBGModeAndTileSizeSetting = {0x03, 0x03};
    static constexpr std::array<uint8_t, 2> kBG1AddressAndSize = {0x78, 0x73};
    static constexpr std::array<uint8_t, 2> kBG2AddressAndSize = {0x72, 0x6C};
    static constexpr std::array<uint8_t, 2> kBG3AddressAndSize = {0x00, 0x00};
    static constexpr std::array<uint8_t, 2> kBG1And2TileDataDesignation = {0x50, 0x70};
    // Written straight to hardware in the original (STA REGISTER_BG3And4TileDataDesignation),
    // not through a WRAM mirror like the others -- see InitializeCurrentGamemode.
    static constexpr std::array<uint8_t, 2> kBG3And4TileDataDesignation = {0x00, 0x05};
    static constexpr std::array<uint8_t, 2> kMainScreenLayers = {0x13, 0x02};
    static constexpr std::array<uint8_t, 2> kSubScreenLayers = {0x00, 0x11};
    static constexpr std::array<uint8_t, 2> kColorMathInitialSettings = {0x00, 0x02};
    static constexpr std::array<uint8_t, 2> kColorMathSelectAndEnable = {0x20, 0x20};
    static constexpr std::array<uint8_t, 2> kInitialYPosLo = {0x00, 0x00};
    static constexpr std::array<uint8_t, 2> kInitialYPosHi = {0x00, 0x01};

    // DATA_00859B (USA/European ROM values -- other regions use a
    // differently-sized table per the source's region `if`, not
    // transcribed since this port doesn't target those ROMs). Indexed by
    // RAM_SMAS_GameSelect_CurrentlyOpenedFileSelectWindow, masked to this
    // table's 4 entries; only meaningful once GameMode01_InitializeGameSelectScreen
    // sets that field to something other than 0.
    static constexpr std::array<uint16_t, 4> kLayer1XPosBelowCursorTable = {0x0000, 0x0078, 0x00F8, 0x017C};

    // RAM_SMAS_GameSelect_CurrentlyOpenedFileSelectWindow: now also set (and
    // consumed) by GameMode01/02, not just InitializeCurrentGamemode -- see
    // GameMode01_InitializeGameSelectScreen.
    uint16_t currentlyOpenedFileSelectWindow_ = 0;
    uint16_t layer1XPosBelowCursor_ = 0;

    // GameMode01/02 state (RAM_Map_SMAS.asm): which save file is currently
    // highlighted ($0000D1), the top-level game-select cursor's cartridge
    // position ($000218, copied from LastPlayedGame at Mode 1 entry same as
    // currentlyOpenedFileSelectWindow_), and a short input-gating counter
    // used while the fade-in transition into game select is still playing.
    uint8_t currentlySelectedSaveFile_ = 0;
    uint16_t cursorPosIndex_ = 0;
    uint8_t gameSelectUnknownRAM0000E1_ = 0;

    // RAM_SMAS_GameSelect_{Max,Selected}{World,Level}Table, NoWorld9Table,
    // HardModeWorldSelectedTable ($000080/90/A0/B0/C0/70): one entry per
    // (file, subgame) save chunk, same 16-entry enumeration as
    // VerifySaveDataIsValid/RepairSaveFileChunk (index = file*4+subgame,
    // subgame order SMB1/LostLevels/SMB2U/SMB3) -- populated by
    // ReadGameSelectSaveTables (CODE_00A13C) from real SRAM save data, this
    // is what makes the game-select screen show each file's actual world/
    // level progress instead of always-empty placeholders.
    std::array<uint8_t, 16> maxWorldTable_{};
    std::array<uint8_t, 16> selectedWorldTable_{};
    std::array<uint8_t, 16> maxLevelTable_{};
    std::array<uint8_t, 16> selectedLevelTable_{};
    std::array<uint8_t, 16> noWorld9Table_{};
    std::array<uint8_t, 16> hardModeWorldSelectedTable_{};

    // GameMode02_GameSelectScreen state (RAM_Map_SMAS.asm), read directly
    // from Routine_Macros_SMAS.asm:6661-7583 (not just a research summary --
    // this routine has several details a first pass gets wrong, see its own
    // comment on GameMode02_GameSelectScreen below).
    //
    // Wipe-in gate + top-level cartridge-cursor slide:
    uint16_t moveCursorRightTimer_ = 0;
    uint16_t moveCursorLeftTimer_ = 0;
    // File-select window (the per-cartridge 4-file popup) open/close state:
    uint16_t fileSelectMenuActiveFlag_ = 0;
    uint16_t activeFileSelectTransitionFlag_ = 0;
    // Confirm-and-load-game sequencing:
    uint16_t selectedAFileFlag_ = 0;
    uint16_t waitAfterSelectingFileTimer_ = 0;
    // Set to 4 when the hidden "press A while adjusting a file" gesture
    // opens the erase-file menu (GameMode03-05); cleared by GameMode05 on
    // return to this mode. See label_00A7D6's comment on
    // GameMode02_GameSelectScreen for the still-not-fully-explained control
    // flow this participates in.
    uint8_t canDisplayEraseFileMenuFlag_ = 0;

    // GameMode03/05 (RAM_SMAS_GameSelect_EraseFileMenuAnimationIndex/CursorPos):
    // the popup's 4-frame open/close slide counter (signed -- GameMode05
    // counts it down past 0 to detect "closed") and the YES/NO cursor (0 or
    // 4, XOR-toggled).
    int16_t eraseFileMenuAnimationIndex_ = 0;
    uint8_t eraseFileMenuCursorPos_ = 0;
    // RAM_SMAS_GameSelect_UnknownRAM00001A: cleared by GameMode05 when the
    // erase menu fully closes -- not yet read anywhere this project has
    // traced (likely paired with the other UnknownRAM fields' raster-split
    // rendering, see below), so stored for state fidelity only.
    uint8_t gameSelectUnknown1A_ = 0;

    // RAM_SMAS_GameSelect_UnknownRAM000014/15/16/19/1A/1B/1C/20: written once
    // (fixed literal values) when the wipe-in transition finishes, never
    // read anywhere this project has traced yet -- almost certainly
    // parameters for the box-art cursor's raster-split rendering (see
    // irqEnableFlag_/vCountTimerLo_'s own comment: no IRQ subsystem exists
    // yet). Stored for state fidelity, not consumed.
    uint16_t gameSelectUnknown14_ = 0;
    uint16_t gameSelectUnknown16_ = 0;
    uint16_t gameSelectUnknown19_ = 0;
    uint16_t gameSelectUnknown1B_ = 0;
    uint16_t gameSelectUnknown1C_ = 0;
    uint16_t gameSelectUnknown20_ = 0;

    // Per-character title-screen idle-chatter animation indices
    // (RAM_SMAS_TitleScreen_*AnimationIndex), each free-running and masked
    // down to its own frame count at read time, matching
    // HandleTitleScreenCharactersAnimation/HandleExtraTitleScreenMarioAndYoshiAnimation's
    // own per-character reset points (see Boot.cpp for each one's exact
    // wraparound -- they differ per character, e.g. Luigi's arm resets at
    // 11, Bowser's at 8, most others just rely on an AND mask and never
    // reset the stored value at all).
    uint8_t luigisHeadAnimationIndex_ = 0;
    uint8_t luigisArmAnimationIndex_ = 0;
    uint8_t peachAnimationIndex_ = 0;
    uint8_t toadAnimationIndex_ = 0;
    uint8_t birdoClawAnimationIndex_ = 0;
    uint8_t birdoTailAnimationIndex_ = 0;
    uint8_t pidgitAnimationIndex_ = 0;
    uint8_t mariosHeadAnimationIndex_ = 0;
    uint8_t marioArmAnimationIndex_ = 0;
    uint8_t bowserAnimationIndex_ = 0;

    // DATA_00A196 (Routine_Macros_SMAS.asm line 6673), USA/E branch: how many
    // frames the top-level cartridge cursor takes to slide one position,
    // indexed by the cursor's post-move position (masked to 4 entries for
    // solo-SMAS carts, unlike SMASW's 5-entry table -- out of scope).
    static constexpr std::array<uint8_t, 4> kCursorSlideSpeed = {0x1F, 0x21, 0x22, 0x22};

    // DATA_00B714 (line 9335): signed delta applied to currentlySelectedSaveFile_
    // per D-pad Down/Up press, indexed by ((pressed&(Down|Up))>>2): neither
    // pressed -> 0, Down -> +1, Up -> -1 (0xFF wraps under the AND #3 that
    // follows).
    // DATA_00B714 -- really at $00B5EA, since bank $00 is one of the
    // shifted regions; the disassembly's own UNK_00B5ED sitting at
    // $00B5EA+3 is what pins the offset, and the bytes are verified
    // against rom/. Three real entries, indexed by the Up/Down press
    // bits shifted down twice. Index 3 (both on the same frame) reads
    // the first byte of the table that follows, $07 -- reproduced rather
    // than clamped, so with the `AND #$03` it steps the cursor +3, one
    // file backwards.
    static constexpr std::array<uint8_t, 4> kFileCursorDelta = {0x00, 0x01, 0xFF, 0x07};

    // SMAS_FileSelectMenuData_DATA_00B421/2B (Routine_Macros_SMAS.asm line
    // 9190), USA/E branch: the erase-menu popup box's top-/bottom-edge VRAM
    // word addresses, indexed by subgame (cursorPosIndex_ & 3). The open/
    // close slide adds/subtracts eraseFileMenuAnimationIndex_*32 from these
    // (one tilemap row per animation frame) -- see
    // GameMode03_InitializeEraseFileMenu/GameMode05_CloseEraseFileMenu.
    static constexpr std::array<uint16_t, 4> kEraseMenuTopRowAddr = {0x7AEF, 0x7AFE, 0x7EEE, 0x7EFF};
    static constexpr std::array<uint16_t, 4> kEraseMenuBottomRowAddr = {0x7B0F, 0x7B1E, 0x7F0E, 0x7F1F};

    // DATA_00B435/DATA_00B43F (same table region), USA/E branch: each row's
    // primary write size, and (for Lost Levels/SMB3 -- the two-column
    // subgames, same split DisplayFileSelectWindow already encodes) a
    // second write size for the tilemap-half-toggled continuation. Both are
    // byte counts, matching QueueStripeUpload's own size units; SMB1/SMB2U
    // (subgames 0/2) have a size-0 second write, i.e. no continuation.
    static constexpr std::array<uint16_t, 4> kEraseMenuRowSize1 = {0x0016, 0x0004, 0x0016, 0x0002};
    static constexpr std::array<uint16_t, 4> kEraseMenuRowSize2 = {0x0000, 0x0012, 0x0000, 0x0014};

    // SMAS_TriangleTransitionEffectGFXPointers_Main (Routine_Macros_SMAS.asm
    // line 8762): 35 entries, each an offset into
    // titleScreenAssets_.triangleTransitionalEffectGfx, indexed by
    // triangleTransitionEffectIndex_/2.
    static constexpr std::array<uint16_t, 35> kTriangleTransitionEffectOffsets = {
        0x0000, 0x0020, 0x0040, 0x0060, 0x0080, 0x00A0, 0x00C0, 0x00E0, 0x0100, 0x0120,
        0x0140, 0x0160, 0x0180, 0x01A0, 0x01C0, 0x01E0, 0x0200, 0x0220, 0x0240, 0x0260,
        0x0280, 0x02A0, 0x02C0, 0x02E0, 0x0300, 0x0320, 0x0340, 0x0360, 0x0380, 0x03A0,
        0x03C0, 0x03E0, 0x0400, 0x0400, 0x0400,
    };
    // Transfer size per DMA (SMAS_TriangleTransitionalEffectGFX_End-Main in
    // the original) -- confirmed 2026-09-17 via live Mesen tracing against
    // the real ROM (breakpoint on the CODE_008941 branch's STX $2116 at
    // ROM $008913: LDY #$0800 is a fixed immediate right there in the
    // disassembly, not data-dependent). Max offset ($0x400) + this size
    // means the real game reads up to byte $0xBFF into the blob -- see
    // titleScreenAssets_.triangleTransitionalEffectGfx's own comment for
    // why its extracted size grew to match.
    static constexpr uint16_t kTriangleTransitionEffectDmaSize = 0x0800;

    // SMAS_FileSelectGFX_Main_ControllerEnd - Main: confirmed 2026-09-17 via
    // live Mesen tracing against the real ROM (CODE_00891D, ROM $0088C3 for
    // the plain SMAS_U build: LDX #$1000 / STX $05 [DAS0L] is a fixed
    // immediate right there in the disassembly). The same trace also
    // confirmed the source address ($2CD800, LDX #$D800/LDA #$2C into
    // DMA[$00].SourceLo/Bank) and destination ($6C00) this port already
    // used were both already right -- only this size was a guess.
    static constexpr uint16_t kFileSelectGfxDmaSize = 0x1000;

    // SMAS_PremadeSaveFileDataOffsets_DATA_008D91/99 (Routine_Macros_SMAS.asm
    // line 9470), SMB1/Lost Levels/SMB2U/SMB3 order: each subgame's base
    // offset within both premadeSaveFileData_ and every save file's
    // 0x120-byte SRAM stripe, and each subgame's total on-disk chunk size.
    // A chunk is (size-2) bytes of real save data followed by a trailing
    // 16-bit checksum (chosen so data+checksum always sums to 0 mod 65536)
    // -- confirmed by reading CODE_008CC7/CODE_008D41 directly: the
    // checksum add/subtract there runs under REP #$21/#$20 (16-bit
    // accumulator), not the 8-bit single-byte checksum a first read of the
    // routine might suggest. Used by VerifySaveDataIsValid/RepairSaveFileChunk.
    static constexpr std::array<uint16_t, 4> kSaveChunkOffsets = {0x0000, 0x0009, 0x0011, 0x001A};
    static constexpr std::array<uint16_t, 4> kSaveChunkSizes = {0x0009, 0x0008, 0x0009, 0x0106};

    // RAM_SMAS_Global_IRQEnableFlag / _VCountTimerLo: set by
    // InitializeCurrentGamemode for mode != 0, and live as of the
    // Soup::IRQ raster-split subsystem (RunFrame()'s NMI-tail arms
    // Soup::IRQ from these each frame; the registered handler applies
    // layer1XPosBelowCursor_ to BG1HOFS, matching real SMAS_IRQ -- see
    // Routine_Macros_SMAS.asm:811-822/532-545).
    uint8_t irqEnableFlag_ = 0;
    uint8_t vCountTimerLo_ = 0;

    // --- GameMode00_SplashAndTitleScreen state (Routine_Macros_SMAS.asm
    // line 2929) --- RAM_SMAS_TitleScreen_CurrentState drives a ~18-routine
    // state machine (many of the 30 dispatch-table slots share one
    // underlying routine in the original -- see the kIntroProcess* comment
    // on GameMode00_SplashAndTitleScreen below).
    uint8_t titleScreenState_ = 0;
    uint8_t titleScreenStartButtonPressed_ = 0; // sticky latch, see IntroProcess dispatcher
    uint16_t titleScreenPhaseTimer_ = 0;        // generic countdown reused by most IntroProcess states
    uint8_t splashScreenDisplayTimer_ = 0;
    uint8_t splashScreenDisplayMarioCoinShineFlag_ = 0;
    // RAM_SMAS_SplashScreen_PaletteAnimationTimer/Index: reused (same
    // backing RAM in the original) by two mutually-exclusive effects --
    // HandleSplashScreenMarioCoinShine (splash screen, states 0-2) and
    // HandleTitleLogoShineAnimation (title screen, state>=4) -- never both
    // live at once, matching real hardware's RAM economy.
    uint8_t splashScreenPaletteAnimationTimer_ = 0;
    uint8_t splashScreenPaletteAnimationIndex_ = 0;
    // RAM_SMAS_TitleScreen_FrameToRestartLogoPaletteAnimationLo: computed
    // once by IntroProcess1B ((titleScreenPhaseTimer_>>1)+0x20 at the
    // moment it sets that timer to 0x390) and compared against
    // titleScreenPhaseTimer_ by HandleTitleLogoShineAnimation to know when
    // to restart its sweep after a long pause.
    uint16_t frameToRestartLogoPaletteAnimationLo_ = 0;
    // RAM_SMAS_Global_ScreenDisplayRegister used as a brightness-fade
    // counter/mirror (distinct from its other use as the GameModeSettings
    // struct's base field, see InitializeCurrentGamemode). SMAS_NMI (the
    // real NMI handler, Routine_Macros_SMAS.asm line 513) flushes this to
    // $2100 at the top of every vblank -- RunFrame() does the same once
    // per host frame, right before the rest of its NMI-equivalent work.
    uint8_t screenDisplayRegister_ = 0;
    // RAM_SMAS_TitleScreen_AnimationTimer1-5: reset by InitializeTitleScreenTilemap.
    // Timer1/3/4 drive HandleTitleScreenCharactersAnimation's three
    // independent per-character groups; timer4 is ALSO reused by
    // HandleExtraTitleScreenMarioAndYoshiAnimation for Mario's eye-blink
    // (safe -- the two are only ever called from mutually exclusive
    // IntroProcess states, see those methods' own comments). Timer2 backs
    // the SMW-only Yoshi-licking animation and timer5 has no reader this
    // project has traced -- both genuinely unconsumed for this USA-only
    // build, not a translation gap.
    uint8_t titleScreenAnimationTimer1_ = 0;
    uint8_t titleScreenAnimationTimer2_ = 0;
    uint8_t titleScreenAnimationTimer3_ = 0;
    uint8_t titleScreenAnimationTimer4_ = 0;
    uint8_t titleScreenAnimationTimer5_ = 0;
    // RAM_SMAS_TitleScreen_TilemapBuffer ($7F...): a WRAM staging tilemap
    // distinct from RAM_SMAS_GameSelect_TilemapBuffer (InitializeCurrentGamemode's).
    // InitializeTitleScreenTilemap resets it to a plain copy of the static
    // SMAS_TitleScreenTilemap; the character-animation routines and logo-
    // drawing routine patch individual tiles into it via
    // SMAS_WriteToTitleScreenBuffer_Main; UploadDataDuringVBlank DMAs it to
    // VRAM $7800 whenever titleScreenUpdateTilemapFlag_ is set.
    std::array<uint8_t, 0x800> titleScreenTilemapBuffer_{};
    bool titleScreenUpdateTilemapFlag_ = false;

    // RAM_SMAS_Global_UpdateEntirePaletteFlag: set by (almost) every
    // IntroProcess routine after DMA'ing a new palette into
    // paletteMirror_ (see InitializeCurrentGamemode's $7F9200 writes);
    // consumed by UploadDataDuringVBlank, which is what actually reaches
    // real CGRAM. NOT exposed/reused elsewhere -- InitializeCurrentGamemode
    // itself still writes the palette mirror directly via Bus, since this
    // flag/flush pair didn't exist yet when that method was translated.
    bool updateEntirePaletteFlag_ = false;

    // RAM_SMAS_Global_TriangleTransitionEffectPtrLo/Hi/Bank: which frame of
    // SMAS_TriangleTransitionalEffectGFX_Main to DMA next, advanced by
    // IntroProcess1F's (fade-out) and GameMode02's (wipe-in) index-
    // stepping, and initially armed by GameMode01. The real pointer table
    // (SMAS_TriangleTransitionEffectGFXPointers_Main, Routine_Macros_SMAS.asm
    // line 8762) is 35 words, each `triangleTransitionalEffectGfx`'s own
    // base plus one of $00,$20,$40,...,$3E0,$400,$400,$400 -- i.e. a source
    // window sliding forward through the blob by 0x20 bytes every other
    // frame, sticking at the end for the last few steps. `index` is the
    // BYTE offset into that table (stepped by 2, table entries are words),
    // not the offset into the GFX blob itself -- see
    // triangleTransitionEffectOffset_/Pending_ below for what actually
    // feeds UploadDataDuringVBlank's DMA.
    uint16_t triangleTransitionEffectIndex_ = 0;

    // RAM_SMAS_Global_TriangleTransitionEffectPtrLo/Hi: in the original, a
    // raw ROM pointer whose exact-zero value doubles as "nothing pending"
    // (safe there since the real pointer is never literally $0000). This
    // port stores the table lookup's *offset* into
    // titleScreenAssets_.triangleTransitionalEffectGfx instead of a raw
    // pointer, and 0 is a legitimate offset -- so pending-ness needs its
    // own separate flag rather than overloading zero. Set by
    // IntroProcess1F/GameMode01/GameMode02's index-stepping (see
    // triangleTransitionEffectIndex_ above), consumed and cleared by
    // UploadDataDuringVBlank.
    uint16_t triangleTransitionEffectOffset_ = 0;
    bool triangleTransitionEffectPending_ = false;

    // RAM_SMAS_GameSelect_UploadFileSelectGFXFlag: set once by
    // GameMode02_GameSelectScreen's wipe-in-finished setup, consumed and
    // cleared by UploadDataDuringVBlank (which also, on that branch,
    // returns immediately -- see its own comment).
    bool gameSelectUploadFileSelectGfxFlag_ = false;

    // RAM_SMAS_Global_StripeImageUploadIndexLo/StripeImageUploadTable
    // (RAM_Map_SMAS.asm lines 225-227): a per-frame queue of small VRAM
    // writes appended by GameMode01-06's UI-redraw routines (file-select
    // window open/close, cursor moves, world/level digit updates, the
    // erase-file popup) and drained every frame by ProcessStripeUploads
    // (SMAS_LoadStripeImage_Main). Sized to match the original's own WRAM
    // extent for this table ($7F8002-$7F8FFF, up to the next used label
    // RAM_SMAS_GameSelect_UnusedPaletteBuffer at $7F9000).
    static constexpr size_t kStripeUploadQueueCapacity = 0x0FFE;
    std::array<uint8_t, kStripeUploadQueueCapacity> stripeUploadQueue_{};
    uint16_t stripeUploadQueueIndex_ = 0;

    // RAM_SMAS_GameSelect_FileSelectWindowBuffer ($000400-$0007FF, RAM_Map_SMAS.asm
    // line 213): a WRAM staging area for the file-select popup's entire
    // static content (border decoration, blank "FILE   NEW" text for all 4
    // slots, the controller-type icon, its dual 1P/2P label text), built
    // once by InitializeFileSelectMenuWindowBuffer when the window starts
    // opening, then streamed to VRAM a row per frame by
    // BufferFileSelectWindowRow/TwoColumnRow as the window slides open.
    std::array<uint8_t, 0x400> fileSelectWindowBuffer_{};
    // RAM_SMAS_GameSelect_FileSelectWindowBufferIndexLo ($21E): read cursor
    // into the buffer above, advanced as each row streams out.
    uint16_t fileSelectWindowBufferIndex_ = 0;
    // RAM_SMAS_GameSelect_CurrentFileSelectMenuVRAMAddressLo: this frame's
    // destination VRAM word address, advanced by one tilemap row (+-0x20)
    // per call.
    uint16_t currentFileSelectMenuVRAMAddress_ = 0;
    // RAM_SMAS_GameSelect_TilemapBufferIndexLo: read cursor into the WRAM
    // game-select tilemap ($7F1000, InitializeCurrentGamemode's own copy)
    // used by the CLOSING animation to restore what the window was covering.
    uint16_t gameSelectTilemapBufferIndex_ = 0;
    // RAM_SMAS_GameSelect_FileSelectTransitionTimer: per-subgame open/close
    // slide countdown (distinct from activeFileSelectTransitionFlag_, which
    // is just "some transition is in progress" -- this is the actual frame
    // counter each DisplaySubgameFileSelectWindow decrements).
    uint16_t fileSelectTransitionTimer_ = 0;

    // RAM_SMAS_Global_{Music,Sound}Ch{1,2,3}: pending-sound-request WRAM
    // mirrors, flushed to the already-verified $2140-2143 APU ports by
    // PlaySoundEffectsAndMusic (called every frame, like the original's
    // NMI does), plus the RAM_SMAS_Global_{MusicRegister,SoundCh1-3}Backup
    // ack-tracking bytes it uses to decide when to clear a port back to
    // 0: the real engine only reacts to port *changes* and echoes each
    // accepted command back, and Soup::APU now delivers that echo for
    // real when the SPC provider is active (see ISongProvider::
    // EmulatesPorts), so the dance is translated faithfully.
    uint8_t musicCh1_ = 0;
    uint8_t soundCh1_ = 0;
    uint8_t soundCh2_ = 0;
    uint8_t soundCh3_ = 0;
    uint8_t musicRegisterBackup_ = 0;
    uint8_t soundCh1Backup_ = 0;
    uint8_t soundCh2Backup_ = 0;
    uint8_t soundCh3Backup_ = 0;

    // SMAS_HandleSplashScreenMarioCoinShine_Main's two 12-color cycling
    // tables (Routine_Macros_SMAS.asm's DATA_009E75/DATA_009E8D), stored
    // byte-wise (not as uint16_t) since the original indexes them as raw
    // bytes via 8-bit A. Small, fully self-contained, load-bearing for this
    // one animation -- transcribed directly, same rationale as
    // kAllowSpritesFlags.
    static constexpr std::array<uint8_t, 24> kSplashCoinShineColorsA = {
        0xFF, 0x7F, 0xBC, 0x2B, 0xFF, 0x43, 0x1C, 0x17,
        0xFF, 0x7F, 0xBC, 0x2B, 0x1C, 0x17, 0xBC, 0x2B,
        0xFF, 0x7F, 0x59, 0x0A, 0x1C, 0x17, 0xBC, 0x2B,
    };
    static constexpr std::array<uint8_t, 24> kSplashCoinShineColorsB = {
        0xFF, 0x53, 0x1C, 0x17, 0x59, 0x0A, 0xFF, 0x53,
        0x1C, 0x17, 0x59, 0x0A, 0xFF, 0x53, 0xFF, 0x7F,
        0xBC, 0x2B, 0xFF, 0x53, 0x1C, 0x17, 0x59, 0x0A,
    };

    // SMAS_HandlTitleLogoShineAnimation_Main's USA/E brightness-ramp table
    // (Routine_Macros_SMAS.asm:6121, DATA_00BF6E's `if ROM_SMAS_U|ROM_SMAS_E`
    // arm -- the J1/J2 branch uses a completely different multi-highlight
    // effect with its own 8 tables, out of scope for this USA-only build).
    // An earlier transcription took the table's `else` arm ($7F52...$7ECF,
    // the non-USA values), which left the logo's shine range $87-$8E resting
    // on $7ECF (cyan) instead of $025F (orange) -- caught by a live Mesen
    // CGRAM dump of the real ROM settling at $025F. Native BGR555 words,
    // unlike kSplashCoinShineColorsA/B, since the original reads this one
    // with a 16-bit accumulator (REP #$20 throughout the caller).
    static constexpr std::array<uint16_t, 15> kTitleLogoShineRamp = {
        0x1EDF, 0x435F, 0x5FBF, 0x7FFF, 0x5FBF, 0x435F, 0x1EDF, 0x025F,
        0x025F, 0x025F, 0x025F, 0x025F, 0x025F, 0x025F, 0x025F,
    };

    // One entry of DATA_00A1A7/DATA_00A248 (INLINEROUTINE_SMAS_U_DrawTitleScreenLogo,
    // Routine_Macros_SMAS.asm ~line 3441): a literal (X, Y, tile, attribute)
    // OAM sprite descriptor. `x` is stored as written in the ROM table --
    // the original subtracts 8 from it (SEC;SBC #$08) at placement time,
    // which DrawTitleScreenLogoTiles replicates rather than baking in here,
    // so this struct matches the ROM bytes exactly.
    struct LogoSpriteDesc {
        uint8_t x, y, tile, attr;
    };

    // DATA_00A1A7: the "SUPER MARIO ALL-STARS" logo itself, 40 large
    // (16x16) sprites. DATA_00A248: 31 small (8x8) sprites immediately
    // after it in the same OAM range -- almost certainly the "TM" mark and
    // the "(c)1993 Nintendo" line, going by size and position (this is
    // also the piece that turned out to explain a user-reported "garbled
    // copyright text" -- see the smas_gamemode00_title_screen memory
    // note). Both use tile numbers that resolve through OBSEL's real
    // char-base formula into TitleScreenGFX_Section1's own uploaded data
    // (a deliberate VRAM-reuse trick, not a bug -- see
    // smas_boot_call_graph's corrected cross-check note), so no new asset
    // extraction was needed for this. Transcribed directly from the
    // disassembly's own `db` literals -- same rationale as
    // kAllowSpritesFlags: small, self-contained, and this IS the content
    // (there's no separate incbin'd binary backing it).
    static constexpr std::array<LogoSpriteDesc, 40> kTitleLogoSprites = {{
        {0x38,0x20,0x00,0x02}, {0x48,0x20,0x02,0x02}, {0x58,0x20,0x04,0x02}, {0x68,0x20,0x06,0x02},
        {0x78,0x20,0x08,0x02}, {0x38,0x38,0x44,0x00}, {0x48,0x30,0x22,0x00}, {0x58,0x30,0x24,0x00},
        {0x68,0x30,0x26,0x00}, {0x78,0x30,0x28,0x00}, {0x38,0x48,0x68,0x00}, {0x48,0x40,0x46,0x00},
        {0x58,0x40,0x48,0x00}, {0x68,0x40,0x4A,0x02}, {0x78,0x40,0x4C,0x00}, {0x28,0x58,0x80,0x00},
        {0x38,0x58,0x82,0x00}, {0x48,0x50,0x6A,0x00}, {0x58,0x50,0x6C,0x00}, {0x68,0x50,0x6E,0x00},
        {0x98,0x10,0x8A,0x02}, {0xA8,0x10,0x8C,0x02}, {0xB8,0x10,0x8E,0x02}, {0x88,0x20,0x0A,0x02},
        {0x98,0x20,0x0C,0x02}, {0xA8,0x20,0x0E,0x02}, {0xB8,0x20,0x20,0x02}, {0x88,0x30,0x2A,0x00},
        {0x98,0x30,0x2C,0x00}, {0xA8,0x30,0x2E,0x00}, {0xB8,0x30,0x40,0x00}, {0xC8,0x30,0x42,0x00},
        {0x88,0x40,0x4E,0x00}, {0x98,0x40,0x60,0x00}, {0xA8,0x40,0x62,0x00}, {0xB8,0x40,0x64,0x00},
        {0xC8,0x40,0x66,0x00}, {0xB8,0x50,0x84,0x00}, {0xC8,0x50,0x86,0x00}, {0xD8,0x50,0x88,0x02},
    }};
    static constexpr std::array<LogoSpriteDesc, 31> kTitleLogoTrademarkSprites = {{
        {0x38,0x18,0xA0,0x02}, {0x40,0x18,0xA1,0x02}, {0x48,0x18,0xA2,0x02}, {0x50,0x18,0xA3,0x02},
        {0x58,0x18,0xA4,0x02}, {0x60,0x18,0xA5,0x02}, {0x68,0x18,0xA6,0x02}, {0x70,0x18,0xA7,0x02},
        {0x78,0x18,0xA8,0x02}, {0x80,0x18,0xA9,0x02}, {0x38,0x30,0xAF,0x02}, {0x40,0x30,0xB0,0x02},
        {0x30,0x38,0xB1,0x00}, {0x30,0x40,0xB2,0x00}, {0x30,0x48,0xB3,0x00}, {0x30,0x50,0xB4,0x00},
        {0x78,0x50,0xB6,0x00}, {0x80,0x50,0xB7,0x00}, {0x48,0x60,0xBE,0x00}, {0x88,0x18,0xAA,0x02},
        {0x90,0x18,0xAB,0x02}, {0xC8,0x18,0xAC,0x02}, {0xC8,0x20,0xAD,0x02}, {0xC8,0x28,0xAE,0x02},
        {0xD8,0x48,0xB5,0x00}, {0x88,0x50,0xB8,0x00}, {0x90,0x50,0xB9,0x00}, {0x98,0x50,0xBA,0x00},
        {0xA0,0x50,0xBB,0x00}, {0xA8,0x50,0xBC,0x00}, {0xB0,0x50,0xBD,0x00},
    }};

    // SMAS_InitializeMostRAM_UploadSPCEngine's "UploadSPCEngine:" entry
    // point + its own "Main:" fallthrough. The engine upload itself is
    // ISongProvider::StopAll (a power-cycle back to the pre-extracted boot
    // image, see Soup::APU's class comment).
    void InitializeMostRAMAndUploadSPCEngine();

    // SMAS_InitializeCurrentGamemode_Main (Routine_Macros_SMAS.asm line
    // 2580). Only ever called with mode 0 or 1 in the original (verified
    // by checking every call site) -- see kOAMSizeAndDataAreaDesignation
    // etc above.
    //
    // Translated: SMAS_TurnOffIO_Main; the mode!=0 setup (inert IRQ/
    // VCount fields, the Layer1XPosBelowCursor lookup, the game-select
    // tilemap's block-move into a WRAM staging buffer at $7F1000); the
    // per-mode PPU settings-table loading (including
    // BG3And4TileDataDesignation's original direct-to-hardware write,
    // preserved as such rather than folded into UpdateVariousRegisters'
    // mirrors); UploadGraphicsAndTilemaps' VRAM DMA sequence for both
    // modes (translated as plain Bus::Write8 loops against
    // $2115/$2116/$2118/$2119, per HDMA.h's documented convention that
    // one-shot, non-H-Blank DMA isn't modeled as real DMA channels); and
    // the final palette-pointer DMA into the WRAM palette mirror at
    // $7F9200 (mode 0 uses SMAS_BlankPalette_Main, a fixed 512-byte $FF
    // fill reproduced inline rather than extracted; mode 1 uses the real
    // extracted SMAS_GameSelectScreenPalette_Main).
    //
    // Writes the WRAM palette mirror directly rather than going through
    // updateEntirePaletteFlag_/UploadDataDuringVBlank -- this method predates
    // finding that mechanism, and its own DMA already targets the mirror
    // directly on real hardware too (the flag/flush pair is what makes any
    // WRAM palette mirror write visible, including this one, once RunFrame
    // reaches UploadDataDuringVBlank -- see its own comment).
    void InitializeCurrentGamemode(uint8_t mode);

    // UploadGraphicsAndTilemaps (Routine_Macros_SMAS.asm line 2694):
    // dispatches to CODE_0085BE (mode 0) or CODE_008643 (mode 1), each a
    // fixed sequence of VRAM uploads. No-op if SetTitleScreenAssets hasn't
    // been called yet.
    void UploadGraphicsAndTilemaps(uint8_t mode);

    // SMAS_DMADataBlockToRAM_Main's specific "DMA a 512-byte palette into
    // RAM_SMAS_Global_PaletteMirror" usage -- repeated verbatim (DMA, then
    // an extra STA clearing color 0's low byte specifically) at every
    // GameMode00 palette-swap call site this pass translates, so factored
    // out here instead of copy-pasted. Does NOT set updateEntirePaletteFlag_
    // itself (callers do, since a couple of sites batch it with other
    // per-state work first).
    void DMAPaletteToMirror(const uint8_t* data, size_t size);

    // Sets up $2115 (VMAIN: word access, increment-after-high-byte -- the
    // original's fixed setup for every upload in this routine) and the
    // $2116/$2117 VRAM word address, matching real hardware's own
    // increment-on-$2119-write behavior once WriteVRAMBytes starts
    // alternating $2118/$2119 writes.
    void SetVRAMAddress(uint16_t vramWordAddress);
    void WriteVRAMBytes(const uint8_t* data, size_t size);

    // Appends one entry to stripeUploadQueue_ (SMAS_Global_StripeImageUploadTable):
    // a 4-byte header (VRAM word address, a size/wide-increment flag byte
    // pair) followed by `size` payload bytes, reverse-derived from
    // SMAS_LoadStripeImage_Main's consumer side (Routine_Macros_SMAS.asm
    // line 8719) cross-checked against a real producer
    // (SMAS_MakeFileSelectYoshiBlink, line 993) to pin down byte order --
    // the consumer alone is ambiguous about which byte is which.
    // `wideIncrement` selects VMAIN's 32-word-per-write mode instead of the
    // usual 1-word mode (matches byte2's bit7 in the original). Silently
    // drops the entry if the queue is full rather than corrupting adjacent
    // WRAM the way real hardware would.
    void QueueStripeUpload(uint16_t vramWordAddress, const uint8_t* data, uint16_t size, bool wideIncrement = false);

    // SMAS_LoadStripeImage_Main: drains every entry queued via
    // QueueStripeUpload since the last call, DMA'ing each straight to VRAM,
    // then resets the queue to empty. Called once per frame from
    // UploadDataDuringVBlank, matching the original's own per-NMI call site
    // (Routine_Macros_SMAS.asm line 698).
    void ProcessStripeUploads();

    // SMAS_UpdateVariousRegisters_Main: applies the WRAM mirrors above to
    // the real hardware registers. Standard SNES pattern: game code
    // writes to WRAM mirrors during the frame, then one routine flushes
    // them to PPU registers at a safe point (here, at boot; also called
    // every frame from the VBlank handler in the original, which this
    // port doesn't have yet).
    void UpdateVariousRegisters();

    // SMAS_UploadDataDuringVBlank_Main (Routine_Macros_SMAS.asm line 582):
    // the real per-frame flush of pending WRAM state to hardware --
    // discovered while tracing GameMode00 (everything in it depends on
    // this running every frame; without it, palette/tilemap/OAM writes
    // stay correct in WRAM but never reach the screen). Runs at the end of
    // RunFrame(), standing in for the original's NMI-time call -- this
    // port doesn't model vblank timing precisely, so "flush what this
    // frame produced before presenting it" gives the same steady-state
    // result.
    //
    // Translated: the file-select-GFX DMA (gated by
    // gameSelectUploadFileSelectGfxFlag_, checked first, matching the
    // original's own order -- returns immediately after, skipping every
    // other branch below for that one frame, a real quirk not an
    // optimization to drop); the triangle-transition-effect DMA (gated by
    // triangleTransitionEffectPending_ -- see its own comment); the
    // titleScreenUpdateTilemapFlag_-gated DMA of titleScreenTilemapBuffer_
    // to VRAM $7800; the updateEntirePaletteFlag_-gated DMA of the WRAM
    // palette mirror ($7F9200) to real CGRAM ($2121/$2122); the OAM flush
    // (oamBuffer_ + upperOAMBuffer_, 544 bytes total, matching the
    // original's own $0220 size exactly) to real OAM via $2102-$2104; and
    // SMAS_LoadStripeImage_Main (ProcessStripeUploads), called at the tail.
    void UploadDataDuringVBlank();

    // SMAS_PlaySoundEffectsAndMusic_Main (Routine_Macros_SMAS.asm line
    // 711), also called every frame from the real NMI handler: flushes
    // musicCh1_/soundCh1_/soundCh2_/soundCh3_ to $2142/$2140/$2141/$2143
    // via Bus (Soup::APU is already attached there and does the real
    // dispatch), then zeroes all four mirrors.
    void PlaySoundEffectsAndMusic();

    // SMAS_VerifySaveDataIsValid_Main (Routine_Macros_SMAS.asm line 9894).
    // Fully translated (2026-09-18): the top-level check (SRAM's two
    // validity magic words, $9743/$5321 -- see the smas_sram_save_layout
    // memory note), and both the fresh-SRAM path (CODE_008C88: zero
    // everything, then unconditionally repair all 16 (file x subgame)
    // chunks from premadeSaveFileData_) and the verify-existing path
    // (CODE_008CBF/CODE_008CC7: sum each chunk's stored data bytes plus its
    // trailing 16-bit checksum, repair via RepairSaveFileChunk only on
    // mismatch). No dedicated "fresh vs. corrupt" flag exists in the
    // original, and none is needed: every real code path that can leave a
    // chunk all-zero (this fresh-init path, and GameMode04's file-erase
    // path once ported) always runs the repair write immediately after, so
    // a chunk is never observably "valid by accident" in practice, even
    // though the checksum scheme alone can't distinguish the two cases.
    // The SMW-specific branch (SMAS_ClearSMWSaveData_Main) is correctly out
    // of scope entirely -- see CLAUDE.md's SMAS-only scope note.
    void VerifySaveDataIsValid();

    // CODE_008D41 (Routine_Macros_SMAS.asm line 10091): (re)writes one
    // (file, subgame) save-data chunk at absolute SRAM offset `sramOffset`
    // from premadeSaveFileData_[kSaveChunkOffsets[subgame]], computing and
    // appending the matching 2-byte checksum. No-op if SetPremadeSaveFileData
    // hasn't been called (leaves the chunk at whatever VerifySaveDataIsValid
    // already zeroed it to), same optionality pattern as SetTitleScreenAssets.
    void RepairSaveFileChunk(uint8_t* sram, uint32_t sramOffset, int subgame);

    // SMAS_PollJoypadInputs_Main.
    void PollJoypadInputs();

    // SMAS_ResetSpriteOAMRt_Main: moves every sprite off the visible
    // 224-line screen (Y=$F0) in the OAM staging buffer, the classic
    // SNES "hide all sprites" trick, before the current game mode's
    // per-frame logic writes real sprites into it.
    void ResetSpriteOAM();

    // CODE_0080C7: the real per-game-mode dispatcher, an indirect jump
    // through a 3-table (low/mid/high address byte) construction in the
    // original; DATA_0080A6/B1/BC name the 10 routines it can reach
    // (mode 10 is an unused null-pointer table slot). Translated as a
    // plain switch reaching 10 correspondingly-named stub methods below
    // -- none of the 10 game-mode routines themselves are translated yet,
    // so this only proves the dispatch shape, not any actual mode.
    void RunCurrentGameMode();

    // SMAS_GameMode00_SplashAndTitleScreen_Main (Routine_Macros_SMAS.asm
    // line 2929): dispatches on titleScreenState_ through DATA_009980, a
    // 30-entry table where many slots share one underlying routine in the
    // original (confirmed via %SetDuplicateOrNullPointer aliasing) -- the
    // switch below reproduces that sharing with repeated case labels
    // rather than inventing 30 separate methods. After the dispatch: calls
    // TitleScreenLogoGFXRt once state>=4 (title screen visible), then (for
    // state in [5, 0x1D], i.e. the idle/chatter loop) checks for a sticky
    // Start-button press that jumps state straight to 0x1E.
    //
    // Translated: every state's own mechanical bookkeeping (palette DMAs,
    // FixedColorData/timer/state updates, VRAM uploads it does directly),
    // the per-character idle-chatter animations, and the logo shine/
    // sparkle overlay's tile placement -- no remaining logic stubs in this
    // routine's own state machine. The sample-data upload calls only set
    // state/sound side effects, not real audio -- this port's audio asset
    // pipeline doesn't extract SMAS's music bank yet, so there's nothing
    // for them to trigger regardless.
    void GameMode00_SplashAndTitleScreen();
    void IntroProcess00_InitializeSplashScreen();
    void IntroProcess01_FadeIntoSplashScreen();
    void IntroProcess02_ShowSplashScreen();
    void IntroProcess03_FadeOutToAndInitializeTitleScreen();
    void IntroProcess04_FadeIntoTitleScreen();
    void IntroProcess05_CharacterChatterOnTitleScreen();
    void IntroProcessPauseTitleScreen(); // shared by states 06-09, 14-18
    void IntroProcess0A_PlayTitleScreenMusic();
    void IntroProcess0B_Unknown(); // named "Unknown" in the disassembly itself
    void IntroProcessTurnOnTitleScreenLights();  // shared by states 0C,0E,10,12
    void IntroProcessTurnOffTitleScreenLights(); // shared by states 0D,0F,11,13
    void IntroProcess19_ResumeChattering();
    void IntroProcess1A_CharacterChatterOnTitleScreenAgain();
    void IntroProcess1B_CharactersForgetToPause();
    void IntroProcess1C_CharactersRealizeLightsAreOn();
    void IntroProcess1D_FadeOutToDemo();
    void IntroProcess1E_PlayerPressedStart();
    void IntroProcess1F_FadeOutToGameSelectionScreen();

    // SMAS_SplashScreenGFXRt_Main: lays out the splash screen's 20-sprite
    // (5x4 grid, 16x16 each) Mario-coin-shine graphic into the OAM staging
    // buffers. Fully translated -- self-contained, no leaf dependencies.
    void SplashScreenGFXRt();

    // SMAS_HandleSplashScreenMarioCoinShine_Main: cycles 2 small hardcoded
    // 12-color tables into the palette mirror to animate the coin-shine
    // sparkle. Fully translated (see kSplashCoinShineColorsA/B above).
    void HandleSplashScreenMarioCoinShine();

    // SMAS_TitleScreenLogoGFXRt_Main (Routine_Macros_SMAS.asm line 3056):
    // lays out 7 OAM sprites at indices 24-30 first, then calls
    // INLINEROUTINE_SMAS_U_DrawTitleScreenLogo (region-specific; USA is
    // the only region this port targets), which unconditionally
    // overwrites OAM indices 0-70 with the real logo -- so those first 7
    // sprites are always immediately superseded before any frame's OAM
    // ever reaches hardware. Translated faithfully anyway (matches the
    // original's own apparent redundancy).
    void TitleScreenLogoGFXRt();

    // INLINEROUTINE_SMAS_U_DrawTitleScreenLogo (Routine_Macros_SMAS.asm
    // ~line 3363): writes kTitleLogoSprites (the "SUPER MARIO ALL-STARS"
    // logo, 40 large sprites, OAM indices 0-39) then
    // kTitleLogoTrademarkSprites (the "TM"/copyright line, 31 small
    // sprites, indices 40-70) directly into the OAM staging buffers --
    // NOT into titleScreenTilemapBuffer_ as originally assumed; the logo
    // is OAM-based, not a tilemap patch. That earlier assumption is what
    // led to a whole investigation into a user-reported "garbled
    // copyright text" turning out to be TitleScreenLogoGFXRt's own
    // (harmless, always-overwritten) placeholder sprites -- see the
    // smas_gamemode00_title_screen memory note.
    void DrawTitleScreenLogoTiles();

    // SMAS_InitializeTitleScreenTilemap_Main (Routine_Macros_SMAS.asm line
    // 1747): resets titleScreenTilemapBuffer_ to a fresh copy of the
    // static titleScreenTilemap asset, resets the (currently-unconsumed)
    // per-character animation timers, and flags the buffer for its next
    // VBlank flush.
    void InitializeTitleScreenTilemap();

    // SMAS_WriteToTitleScreenBuffer_Main (Routine_Macros_SMAS.asm line
    // 2826): the tile-patch-stream decoder every per-character animation
    // leaf below uses. Reads 16-bit words from `data` until a negative
    // (high-bit-set) terminator: 0 means "advance to the next tilemap row
    // (+0x40 bytes), same column start", anything else is written as a
    // literal tile+attribute word at the current destination offset (+2
    // bytes each). Matches the original's own row/terminator convention
    // exactly (see SMAS_TitleScreenAnimationData_Main's own `dw` layout,
    // which this port's data tables below transcribe verbatim, trailing
    // $FFFF included).
    void WriteToTitleScreenBuffer(const uint16_t* data, uint16_t rowBase);

    // SMAS_HandleTitleScreenCharactersAnimation_Main (Routine_Macros_SMAS.asm
    // line 1825): Luigi's arm/head, Toad, Birdo's tail/claw, Pidgit,
    // Mario's head+hat+hand, and Bowser all chatter on independent timers
    // (titleScreenAnimationTimer1_/3_/4_). J1/J2-only leaves (Bob-omb,
    // Goomba, Birdo's eyes) are out of scope for this USA-only build.
    void HandleTitleScreenCharactersAnimation();

    // SMAS_HandleExtaTitleScreenMarioAndYoshiAnimation_Main
    // (Routine_Macros_SMAS.asm line 1790): Mario's eye-blink, on its own
    // timer (titleScreenAnimationTimer4_ -- same field
    // HandleTitleScreenCharactersAnimation uses for Peach/Birdo's claw,
    // safe since the two leaves are only ever called from mutually
    // exclusive IntroProcess states). The Yoshi-licking half is SMW-only,
    // out of scope.
    void HandleExtraTitleScreenMarioAndYoshiAnimation();

    // One animation step per body part, each a direct translation of its
    // own disassembly routine (Routine_Macros_SMAS.asm lines 1886-2467,
    // 2280-2467, 2318-2424): masks/advances its own animation index,
    // writes this frame's tile data via WriteToTitleScreenBuffer, and
    // applies whatever per-character wraparound the original uses (see
    // Boot.cpp for each one's exact reset point).
    void AnimateTitleScreenLuigiHead();
    void AnimateTitleScreenLuigiArm();
    void AnimateTitleScreenPeach();
    void AnimateTitleScreenToad();
    void AnimateTitleScreenBirdoClaw();
    void AnimateTitleScreenBirdoTail();
    void AnimateTitleScreenPidgit();
    void AnimateTitleScreenMarioHeadAndArm();
    void AnimateTitleScreenMarioArm(); // CODE_00B967, Mario's own sub-step.
    void AnimateTitleScreenMarioEyes();
    void AnimateTitleScreenBowser();

    // SMAS_HandlTitleLogoShineAnimation_Main (Routine_Macros_SMAS.asm line
    // 5943, USA/E branch -- see kTitleLogoShineRamp's comment). Translated:
    // a two-phase sweep across palette colors $80-$8E using
    // splashScreenPaletteAnimationTimer_/Index_ (reused from the splash-
    // screen coin-shine effect, see that field's own comment) and
    // frameToRestartLogoPaletteAnimationLo_ (set once by IntroProcess1B).
    void HandleTitleLogoShineAnimation();

    // SMAS_UploadRandomTitleScreenChatteringSample_Main /
    // SMAS_UploadMainSampleData_{TitleScreenEntry,Main} (Routine_Macros_SMAS.asm
    // lines 1211/1245): each disables NMI/HDMA, drops the engine into its
    // resident upload receiver (port 1 = $FF), streams a sample bank into
    // APU RAM through SMAS_HandleSPCUploads_Main -- the two banks share
    // the same APU RAM addresses, so the title screen genuinely swaps
    // between the chatter voice clips and the real instruments -- and
    // re-enables NMI. The register writes are done here through the bus;
    // the handshake itself is HandleSPCUploads. Each variant's own state/
    // sound side effects are translated too: RandomChatteringSample and
    // TitleScreenEntry each increment titleScreenState_ (confirmed real,
    // not a bug -- IntroProcess0A's own call site ALSO increments state
    // right after calling TitleScreenEntry, a genuine double-increment the
    // retail ROM does) and set soundCh1_; the plain Main variant
    // (GameMode00's IntroProcess1D and GameMode01) does neither.
    void UploadRandomTitleScreenChatteringSample();    // SMAS_UploadRandomTitleScreenChatteringSample_Main
    void UploadMainSampleDataTitleScreenEntry();       // SMAS_UploadMainSampleData_TitleScreenEntry
    void UploadMainSampleData();                       // SMAS_UploadMainSampleData_Main

    // SMAS_HandleSPCUploads_Main: the CPU side of the SPC700 upload
    // protocol, delegated to ISongProvider::UploadApuData (which runs the
    // real byte-acknowledged handshake against the emulated engine). On
    // the console the CPU is stuck in here for ~50 frames per sample bank
    // with NMIs off; this port completes it within the calling frame.
    void HandleSPCUploads(const std::vector<uint8_t>& stream);

    // SMAS_GameMode01_InitializeGameSelectScreen_Main (Routine_Macros_SMAS.asm
    // line 8224). Not a multi-frame state machine -- always finishes by
    // advancing gameMode_ and, for USA/J1/J2 (not SMASW_E|SMAS_E, which
    // instead waits one hblank and calls a different entry point,
    // CODE_00A1A4, next -- not ported, SMASW/SMAS_E out of scope), tail-
    // calling GameMode02_GameSelectScreen() directly in the same frame
    // (matching the original's own JMP, not a JSR/RTS).
    void GameMode01_InitializeGameSelectScreen();

    // CODE_00A13C (Routine_Macros_SMAS.asm line 8278, called only from
    // GameMode01): populates maxWorldTable_/selectedWorldTable_/etc from
    // real SRAM save data for all 16 (file,subgame) chunks, using $FF as
    // "no data" (matches the disassembly's own BMI/INC pattern: a stored
    // world byte with its high bit set means "no save data here," left as
    // $FF; otherwise the raw 0-based stored value is incremented for
    // display). Also reads/writes SRAM_SMAS_GameSelect_CanSelectHardModeWorldTable
    // directly at $700490+chunkIndex (cartridge-wide, not per-file -- see
    // smas_sram_save_layout memory note), unlike the other tables which are
    // plain WRAM working copies.
    void ReadGameSelectSaveTables();

    // SMAS_GameMode02_GameSelectScreen_Main (Routine_Macros_SMAS.asm line
    // 6661-7583, USA/E/J1/J2 branches only -- SMASW's combined-cart-specific
    // paths, e.g. its 5th "SMW" window slot and Yoshi-mascot animations, are
    // out of scope). Not a single linear state machine -- several
    // independent flags gate what runs each frame, in this priority order:
    //
    // 1. Wipe-in gate (gameSelectUnknownRAM0000E1_): steps
    //    triangleTransitionEffectIndex_ down every other frame until it goes
    //    negative, then does one-time setup (BG2/tile-data reset, inert
    //    UnknownRAM fields, MainScreenLayers=1) and never re-checks this
    //    gate again this session.
    // 2. Top-level cartridge-cursor slide (moveCursorRightTimer_/LeftTimer_):
    //    D-pad L/R (checked only once neither timer is already counting)
    //    starts a slide using kCursorSlideSpeed; while either timer is
    //    nonzero, layer1XPosBelowCursor_ (BG1 scroll below the raster-split
    //    IRQ's target scanline -- see Soup::IRQ) steps by +-4/frame and no
    //    other input is read.
    // 3. Confirm-pending (selectedAFileFlag_): sits here counting
    //    waitAfterSelectingFileTimer_ down to 0, then sets gameMode_=6; no
    //    other input read while pending.
    // 4. File-select window open/close (fileSelectMenuActiveFlag_/
    //    activeFileSelectTransitionFlag_): X/Y (window open) or Start
    //    (window closed) toggles it via InitializeFileSelectMenuWindowBuffer
    //    + DisplayFileSelectWindow's per-subgame dispatch (DATA_00A664) --
    //    both real now.
    // 5. Per-file editing (window fully open, no transition in flight):
    //    Select toggles SRAM_SMAS_Global_ControllerTypeX; D-pad U/D moves
    //    currentlySelectedSaveFile_ (kFileCursorDelta); D-pad L/R (or B/A)
    //    adjusts that file's world (SMB1/SMB2U/SMB3, GameSelectAdjustWorld)
    //    or world+level (Lost Levels specifically, GameSelectAdjustWorldAndLevel)
    //    with hard-mode wraparound; A (either controller) while adjusting
    //    opens the erase-file menu (GameMode 2->3); Start confirms
    //    (GameSelectConfirmFile).
    //
    // One piece deliberately left exactly as traced without full
    // explanation, not guessed through: label_00A7D6, reached instead of
    // the normal per-file editing whenever canDisplayEraseFileMenuFlag_ is
    // already nonzero when this section is reached. Translated faithfully
    // (Start -> INC gameMode_, then the same box-art scratch setup as the
    // normal path, then return) even though it's not yet clear from static
    // reading alone why gameMode_ would still be 2 with this flag set at
    // this point, given GameMode05 is expected to clear the flag in the same
    // step it sets gameMode_ back to 2 -- worth revisiting once GameMode05
    // is translated and this can be checked by actually running the erase
    // flow rather than reading it.
    void GameMode02_GameSelectScreen();

    // CODE_00A390-CODE_00A519: D-pad L/R (or B to decrement) adjusts
    // selectedWorldTable_[x] alone (maxLevelTable_[x] is always $FF for
    // these three subgames -- see ReadGameSelectSaveTables), with
    // hard-mode-world wraparound via SRAM_SMAS_GameSelect_CanSelectHardModeWorldTable
    // and hardModeWorldSelectedTable_. `x` is the file*4+subgame chunk index
    // (same convention as ReadGameSelectSaveTables).
    void GameSelectAdjustWorld(int x);

    // CODE_00A477-CODE_00A519: Lost Levels' own combined world+level cycling
    // (D-pad L/R decrements/increments the level, rolling over into the
    // world once the level wraps, with its own hard-mode/world-9 handling).
    void GameSelectAdjustWorldAndLevel(int x);
    // Options::enhancedSave*: the same cascade for SMB1 and SMB2U, with each
    // game's own levels per world and SMB1's hard-mode loop.
    void GameSelectAdjustWorldAndLevelEnhanced(int x);

    // CODE_00A527/CODE_00A577: Start pressed on the currently highlighted
    // file (or A pressed on an empty one) -- arms selectedAFileFlag_/
    // waitAfterSelectingFileTimer_, resets BG2/tile-data registers for the
    // upcoming fade, and (empty file only) zeroes
    // SRAM_SMAS_Global_InitialSelectedWorld/Level and clears a pending
    // erase-flag mismatch. Also resolves and stores
    // SRAM_SMAS_Global_SaveFileIndexLo/Hi for whichever game loading step
    // (GameMode07+, out of scope) eventually reads it.
    void GameSelectConfirmFile(int x);

    // CODE_00A552-CODE_00A576: the hidden "press A while adjusting a file"
    // gesture that opens the erase-file menu (GameMode 2->3).
    void GameSelectOpenEraseFileMenu();

    // SMAS_UpdateFileSelectCursorPosition_Main/SMAS_UpdateStartingAreaDisplay_{World,Level}/
    // SMAS_UpdateControllerTypeDisplay_Main (Routine_Macros_SMAS.asm lines
    // 5712-5938, 8334-8413): translated -- each reduces to 1-2
    // QueueStripeUpload calls (see Boot.cpp).
    void UpdateFileSelectCursorPosition();
    void UpdateStartingAreaDisplayWorld();
    // `subgame` is the Lost Levels' (1) unless Enhanced Save gives SMB1 (0)
    // or SMB2U (2) a level digit too.
    void UpdateStartingAreaDisplayLevel(int subgame = 1);
    void UpdateControllerTypeDisplay();

    // SMAS_InitializeFileSelectMenuWindowBuffer_Main (Routine_Macros_SMAS.asm
    // line 7659), USA/E/J1/J2 branch (SMW's alternate Yoshi-icon content is
    // out of scope): builds fileSelectWindowBuffer_'s entire static content
    // -- blanks it, writes the per-file cursor position (via DATA_00A81B,
    // cross-checked against the "FILE...NEW" text offsets to resolve a real
    // ambiguity about the table's index width -- see Boot.cpp), the blank
    // "FILE   NEW" text for all 4 slots, and the controller-type icon +
    // its dual 1P/2P label text (both renderings are always built; which
    // one is visible is a separate, already-translated concern -- see
    // UpdateControllerTypeDisplay). Does NOT touch VRAM or the stripe queue
    // itself -- DisplayFileSelectWindow is what streams slices of this
    // buffer to VRAM.
    void InitializeFileSelectMenuWindowBuffer(uint8_t openOrCloseFlag);

    // SMAS_BufferFileSelectWindow_Main / SMAS_ClearFileSelectWindow_Main
    // (Routine_Macros_SMAS.asm lines 7921, 8043): the two shared row-
    // streaming shapes every per-subgame Display routine below uses.
    // "Row" (SMB1/SMB2U) streams one 21-tile row from
    // fileSelectWindowBuffer_/the WRAM game-select tilemap straight to
    // VRAM via QueueStripeUpload. "TwoColumnRow" (Lost Levels/SMB3, whose
    // on-screen layout splits each row across two 32-tile tilemap halves)
    // does the same in two pieces, the second at
    // `(addr & 0x7FE0) ^ 0x0400` -- the classic SNES tilemap-half toggle.
    // Both directions decrement fileSelectTransitionTimer_.
    void BufferFileSelectWindowRow();
    void ClearFileSelectWindowRow();
    void BufferFileSelectWindowTwoColumnRow(uint8_t width1, uint8_t width2);
    void ClearFileSelectWindowTwoColumnRow(uint8_t width1, uint8_t width2);

    // SMAS_BufferSaveFileDisplayInformation_{SMB1,SMB2U,SMB3} (shared code)
    // / _SMBLL (Routine_Macros_SMAS.asm:4458-4588): formats each file's real
    // world/level digits (+ SMB1's hard-mode indicator) into
    // fileSelectWindowBuffer_. Reads selectedWorldTable_/selectedLevelTable_
    // directly -- confirmed via RAM_Map_SMAS.asm that the pointer the
    // original sets up (`$00B0`/`B1`/`B2`/`B3` per subgame) IS exactly
    // RAM_SMAS_GameSelect_SelectedWorldTable's own base+subgame, i.e. this
    // port's own already-`raw+1` table, not a separate raw mirror -- the
    // routine's own further `+1` is tile-ID arithmetic on top of that value,
    // not a second raw-to-display decode (both increments are real).
    void BufferSaveFileDisplayInformation(int subgame);

    // SMAS_BufferPlayerCountOnFile_Main (Routine_Macros_SMAS.asm:9841-9889),
    // called for SMB1 (subgame 0) and SMB3 (subgame 3) only: reads a raw
    // per-file "last player count" byte straight from SRAM (0/1, or sentinel
    // 0xFF = no icon) at a fixed offset within that subgame's own save
    // chunk, and writes a 2-tile icon from a small fixed table.
    void BufferPlayerCountOnFile(int subgame);

    // DATA_00A664 (line 7569) + the 4 SMAS_Display{SMB1,SMBLL,SMB2U,SMB3}FileSelectWindow_Main
    // routines it dispatches to (Routine_Macros_SMAS.asm lines 3621-4252):
    // each is its own open/close state machine (distinct from GameMode02's
    // own fileSelectMenuActiveFlag_/activeFileSelectTransitionFlag_ gating,
    // which only decides *whether* to call this at all) driving
    // fileSelectTransitionTimer_ and calling the shared row-streaming
    // leaves above once per frame while a slide is in progress.
    void DisplayFileSelectWindow(int subgame, uint8_t openOrCloseFlag);
    void DisplaySMB1FileSelectWindow(uint8_t openOrCloseFlag);
    void DisplaySMBLLFileSelectWindow(uint8_t openOrCloseFlag);
    void DisplaySMB2UFileSelectWindow(uint8_t openOrCloseFlag);
    void DisplaySMB3FileSelectWindow(uint8_t openOrCloseFlag);

    // SMAS_UpdateEraseFileMenuDisplay_Main (Routine_Macros_SMAS.asm line
    // 6289): pushes one popup-box tile-run write onto the stripe-upload
    // queue. Thin wrapper over QueueStripeUpload -- takes a word payload
    // directly rather than replicating the original's own manual scratch-
    // RAM read-cursor byte-shuffling, which QueueStripeUpload already makes
    // unnecessary. `wideIncrement` forwards to QueueStripeUpload -- see
    // UpdateEraseFileMenuCursor's own comment for why its call needs it.
    void UpdateEraseFileMenuDisplay(uint16_t vramAddress, const uint16_t* words, int wordCount,
                                     bool wideIncrement = false);

    // One "row" of the erase-menu popup box (GameMode03/05 each drive two,
    // top and bottom): writes `payloadWords` at `baseAddr+delta`, plus --
    // only for Lost Levels/SMB3 (the two-column subgames, same split
    // DisplayFileSelectWindow already encodes) -- a second write of the
    // payload's continuation at the tilemap-half-toggled address
    // `(addr & 0x7FE0) ^ 0x0400`. `delta` is the caller's own
    // +/-(eraseFileMenuAnimationIndex_ & 0xF)*32 slide offset (sign differs
    // between GameMode03's open and GameMode05's close, and between the two
    // rows -- see their own bodies).
    void EraseFileMenuDisplayBlock(uint16_t baseAddr, int16_t delta, const uint16_t* payloadWords);

    // GameMode04's own YES/NO cursor-highlight redraw (inlined in the
    // original rather than a separately-named routine -- Routine_Macros_SMAS.asm
    // lines 6387-6421): pushes one 12-byte stripe-upload entry (3-word
    // payload, wide-VMAIN-increment -- confirmed from the size-flag byte
    // written at CODE_00B58F-6413, $80 = bit7 set -- so the 3 words land one
    // tilemap ROW apart, not one column apart) with tile 0x034F overwriting
    // whichever of the two outer words corresponds to eraseFileMenuCursorPos_
    // (0 or 4 -- the middle word always stays blank). GameMode04's own
    // confirm logic (CODE_00B598: BEQ on EraseFileMenuCursorPos skips the
    // erase with the cancel sound) confirms 0 = NO/cancel, 4 = YES/erase --
    // not verified which physical row is "YES" vs "NO" since the popup's own
    // tile content isn't transcribed yet, but the position logic itself
    // (payload[cursorPos/2]) is confirmed correct against the source.
    void UpdateEraseFileMenuCursor();

    // The post-erase stats redraw, inlined in the original right after
    // SMAS_ClearSaveData_Main's call site inside SMAS_GameMode04_ShowEraseFileMenu_Main
    // (Routine_Macros_SMAS.asm:6475-6617, its own CODE_00B679 sub-label):
    // always blanks the erased file's World row and a second copy 0x20
    // words below it (presumably shared with the Level row for subgames
    // without their own distinct one); Lost Levels additionally blanks two
    // more fixed-address chunks for its own extra Level digit display. All
    // calls share one continuous read cursor into a 12-word blank-tile
    // table -- confirmed self-consistent by hand-summing every subgame
    // branch's word counts against that table's exact size.
    void RedrawErasedFileStats();

    // SMAS_GameMode03_InitializeEraseFileMenu_Main (Routine_Macros_SMAS.asm
    // line 6182): a 4-frame popup-open slide via UpdateEraseFileMenuDisplay,
    // advancing eraseFileMenuAnimationIndex_; opens into GameMode04 once it
    // reaches 4.
    void GameMode03_InitializeEraseFileMenu();

    // SMAS_GameMode04_ShowEraseFileMenu_Main (Routine_Macros_SMAS.asm line
    // 6367): the real YES/NO interactive prompt. Select/D-pad U/D toggles
    // eraseFileMenuCursorPos_; Start or A (either controller) confirms --
    // always advances to GameMode05 regardless of choice, but on YES also
    // erases the highlighted (file,subgame) chunk for real: sets its world/
    // level to $FF, zeroes hard-mode, corrupts its on-disk checksum, and
    // calls VerifySaveDataIsValid() to force RepairSaveFileChunk to rewrite
    // it from premadeSaveFileData_ (this IS SMAS_ClearSaveData_Main's own
    // tail call in the original -- see Routine_Macros_SMAS.asm line 7588),
    // then calls RedrawErasedFileStats() to blank the now-erased file's
    // on-screen stats.
    void GameMode04_ShowEraseFileMenu();

    // SMAS_GameMode05_CloseEraseFileMenu_Main (Routine_Macros_SMAS.asm line
    // 5269): mirror-image 4-frame closing slide, decrementing
    // eraseFileMenuAnimationIndex_ back past 0, then returning to GameMode02
    // and clearing canDisplayEraseFileMenuFlag_/gameSelectUnknown1A_.
    void GameMode05_CloseEraseFileMenu();
    void GameMode06_FadeOutAfterGameSelect();
    // SMAS_GameMode07_InitializeSelectedGame_Main (Routine_Macros_SMAS.asm
    // 8418): NMI/HDMA off, the selected game's music bank streamed into
    // APU RAM (SMAS_UploadSMB1MusicBank etc. via HandleSPCUploads), the
    // palette mirror blanked, the stripe queue reset, NMI back on.
    void GameMode07_InitializeSelectedGame();
    // SMAS_GameMode08_LoadSelectedGame_Main (5423) + SMAS_LoadSaveFileData
    // (5490): commits the game-select choices to SRAM, wipes the WRAM the
    // subgame will own, sets RAM_SMAS_Global_CurrentGameX2 ($7FFF00) and
    // copies the chosen save chunk into the $7FFB00 save buffer. The
    // original then JMPs into the subgame's entry point; here the nonzero
    // $7FFF00 is the launch signal Games::SMAS::Cartridge acts on.
    void GameMode08_LoadSelectedGame();
    // SMAS_GameMode09_LoadGameDemo_Main (8574): the title screen's idle
    // timeout. The same hand-off as GameMode08, except the game comes
    // from a counter in SRAM that advances every time and the save file
    // is a premade one in ROM. Demos 1-3 are SMBLL/SMB2U/SMB3, which are
    // not ported, so Cartridge bounces those back to the title the same
    // way picking them in game select does.
    void GameMode09_LoadGameDemo();

    // SMAS_CompressOAMTileSizeBuffer_Main: packs oamTileSizeBuffer_'s 128
    // per-sprite 2-bit codes into upperOAMBuffer_'s 32-byte hardware OAM
    // high-table format (4 sprites/byte, matching Soup::PPU::DecodeSprite's
    // own (index%4)*2 bit-pair addressing) before it gets DMA'd to the PPU.
    void CompressOAMTileSizeBuffer();
};

} // namespace Games::SMAS
