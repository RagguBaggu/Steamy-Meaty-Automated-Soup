#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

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
// Status (P0.2): the SMAS reset path and CODE_208051 up to the title
// call, the three waits' shared shape (CODE_20801F and the cutscene wait;
// the title's own is M1's), the joypad poll, GetRand, the OAM reset, the
// whole VBlank routine (all seven paths and the helpers under them), the
// whole IRQ routine (all nine raster effects), the stripe uploader, the
// DMA helpers, the decompressor and the H/V counter stand-in. The title
// screen past its first wait (M1), the map (M2), Battle Mode (M9), the
// minigames' NMI-side code (M6) and the ending's roll-call uploads (M8)
// are stubs that log once; the blocking ones wait for VBlank forever, so
// the fiber, the VBlank and the IRQ keep running.
class Game {
public:
    // Where the fiber starts. PowerOn is the cartridge's own path.
    // AfterTitleScreen runs the same init and then skips
    // SMB3_ProcessTitleScreen, continuing at CODE_2080B9 with the menu
    // index left at its init value (0: a one-player game) -- the debug
    // launcher's way into the map and level code without M1 (SMB2U plan
    // 4.3).
    enum class Entry { PowerOn, AfterTitleScreen };

    Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq);
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // SMB3_InitAndMainLoop_Main ($208000: JMP SMASSMB3Reset). Creates the
    // fiber and installs the H/V counter stand-in; nothing runs until the
    // first RunFrame().
    void Init(Entry entry = Entry::PowerOn);
    // Resume the game until it next waits for VBlank, then run
    // SMB3_VBlankRoutine_Main ($20F000) if NMI is enabled.
    void RunFrame();
    // SMB3_IRQRoutine_Main ($20F304). Runs on Soup::IRQ's fiber (see point
    // 4 above), so it may call Soup::IRQ::WaitForHBlank().
    void HandleIRQ(Soup::Bus& bus);

    // Set by ExitToShell(); Cartridge consumes it after the frame.
    bool TakeExitToShellRequest();

    // --- debug / headless verification ---
    bool NmiEnabled() const { return nmiEnabled_; }
    unsigned long long VBlankCount() const { return vblankCount_; }
    unsigned long long FrameCount() const { return frameCount_; }
    unsigned long long IrqCount() const { return irqCount_; }
    std::size_t FiberStackHighWater() const;
    unsigned long long FiberYields() const;
    // Every stub reached so far, as "name (milestone)".
    const std::set<std::string>& StubsHit() const { return stubsHit_; }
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
    bool DebugCallRoutine(uint32_t address);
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

private:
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
    std::set<std::string> stubsHit_;
};

} // namespace Games::SMB3
