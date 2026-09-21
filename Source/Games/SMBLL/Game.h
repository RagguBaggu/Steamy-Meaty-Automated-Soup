#pragma once

#include <array>
#include <cstdint>

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
class IRQ;
} // namespace Soup

namespace Games::SMBLL {

// Super Mario Bros.: The Lost Levels as it runs inside Super Mario
// All-Stars, hand-translated from SMBLL/Routine_Macros_SMBLL.asm in the
// disassembly checkout. Launched by the SMAS shell's GameMode08 with
// RAM_SMAS_Global_CurrentGameX2 = 4 and returned from via
// SMAS_ResetToSMASTitleScreen -- see Games::SMAS::Cartridge.
//
// **Status: M0 skeleton.** Only the boot path, the main loop's frame
// bookkeeping, the VBlank routine and the IRQ handler are translated.
// Every game-mode leaf is a stub marked `TODO M<n>`, so launching SMBLL
// gets a running main loop and a black screen, not a game. See
// docs/SMBLL_PORT_PLAN.md.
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

    uint8_t GameMode() const { return gameMode_; }
    uint8_t CurrentState() const { return currentState_; }
    uint8_t FrameCounter() const { return frameCounter_; }
    uint8_t CurrentWorld() const { return currentWorld_; }
    uint8_t CurrentLevel() const { return currentLevel_; }
    uint8_t ScreenDisplayMirror() const { return screenDisplayRegisterMirror_; }

private:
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

    // -- leaves later milestones fill in ------------------------------------
    void LevelTileAnimations();       // TODO M4: CODE_0FF000
    void CheckForPauseButton();       // TODO M4: CODE_0FD94F
    void UpdateTopScore();            // TODO M1: CODE_0D98F2
    void UpdateUnderwaterWaveTable(); // TODO M1: CODE_0E834E
    void FadeStep();                  // TODO M1: CODE_0DC089
    void HandlePaletteAnimations();   // TODO M3: CODE_0FE26D
    void ProcessGameMode();           // TODO M1: CODE_0D83D8
    void ProcessPauseMenu();          // TODO M4: CODE_0FDA33

    void RunDMA(int channel, uint8_t parameters, uint8_t destination,
                uint32_t source, uint16_t size);
    void SetVRAMAddress(uint16_t wordAddress);

    Soup::Bus& bus_;
    Soup::PPU& ppu_;
    Soup::APU& apu_;
    Soup::Input& input_;
    Soup::IRQ& irq_;

    bool exitToShellRequested_ = false;

    // WRAM mirrors, named after RAM_Map_SMB1.asm where SMBLL's own map is
    // silent (which is nearly everywhere -- see Constants.h).
    uint8_t frameCounter_ = 0;                  // $0009
    uint8_t gameMode_ = 0;                      // $0770
    uint8_t currentState_ = 0;                  // $0772
    uint8_t currentWorld_ = 0;                  // $075F
    uint8_t currentLevel_ = 0;                  // $0760
    uint8_t currentCharacter_ = 0;              // $0753
    uint8_t stripeImageToUpload_ = 0;           // $0773
    uint8_t fadeDirection_ = 0;                 // $0E7F
    uint8_t displayPauseMenuFlag_ = 0;          // $0776
    uint8_t currentLevelType_ = 0;              // $005C
    uint8_t layer1XPosLo_ = 0;                  // $073F
    uint8_t layer1XPosHi_ = 0;                  // $071A
    uint8_t layer1YPosLo_ = 0;                  // $0740

    // PPU register mirrors the VBlank flushes.
    uint8_t bgModeAndTileSizeSettingMirror_ = 0;   // $120D
    uint8_t mosaicSizeAndBGEnableMirror_ = 0;      // $0E7E
    uint8_t mainScreenLayersMirror_ = 0;           // $120B
    uint8_t subScreenLayersMirror_ = 0;            // $120C
    uint8_t hdmaEnableMirror_ = 0;                 // $1203
    uint8_t screenDisplayRegisterMirror_ = 0;      // $1201
    uint8_t updateEntirePaletteFlag_ = 0;          // $1200
    std::array<uint8_t, 3> fixedColorDataMirror_{}; // $0EE0-$0EE2

    // Tilemap-queue and upload bookkeeping.
    uint8_t layer1QueuePendingFlag_ = 0;        // $0EF9
    uint8_t layer2QueuePendingFlag_ = 0;        // $0ED4
    uint8_t unknownRAM028C_ = 0;
    uint8_t unknownRAM028D_ = 0;
    uint8_t unknownRAM028E_ = 0;
    uint8_t unknownRAM0B76_ = 0;
    uint8_t unknownRAM0E67_ = 0;
    uint8_t unknownRAM0E24_ = 0;
    uint8_t unknownRAM0ED6_ = 0;
    uint8_t unknownRAM0F0B_ = 0;
    uint8_t unknownRAM00BA_ = 0;
    uint8_t unknownRAM0EC9_ = 0;
    uint8_t unknownRAM0722_ = 0;
    uint8_t disableSpriteOAMResetFlag_ = 0;      // $001B (DP $0000, not $0700)
    uint8_t unknownRAM15E5_ = 0;
    uint8_t unknownRAM1680_ = 0;
    uint8_t unknownRAM0E68_ = 0;
    uint8_t unknownRAM0096_ = 0;
    uint16_t playerVRAMAddress_ = 0;
    uint32_t playerGraphicsPointer_ = 0;
    uint16_t playerGraphicsUploadSize_ = 0;
    uint32_t graphicsUploadPointer_ = 0;        // $0E1D-$0E1F
    uint16_t graphicsUploadSize_ = 0;           // $0E20
    uint16_t graphicsUploadVRAMAddress_ = 0;    // $0E1B

    // Layer 2 / Layer 3 scroll, flushed by the VBlank and the IRQ.
    uint8_t unknownRAM0ED1_ = 0;
    uint8_t layer2XPosLo_ = 0;                  // $0EFD
    uint8_t layer2XPosHi_ = 0;                  // $0EFE
    uint8_t layer2YPosLo_ = 0;                  // $0ED2
    uint8_t layer2YPosHi_ = 0;                  // $0ED3
    // Layer 3 cloud mode puts these on BG2, and the IRQ re-points BG3
    // below the split -- the same odd pairing SMB1 has.
    uint8_t layer3XPosLo_ = 0;                  // $0EEE
    uint8_t layer3XPosHi_ = 0;                  // $0EEF
    uint8_t irqEnableFlag_ = 0;                 // $0EDE
    uint8_t scanlineToTriggerIRQ_ = 0;          // $0EF2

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
    std::array<uint8_t, 2> controllerHold1_{};   // $0FF4/$0FF5
    std::array<uint8_t, 2> controllerPress1_{};  // $0FF6/$0FF7
    std::array<uint8_t, 2> controllerHold2_{};   // $0FF8/$0FF9
    std::array<uint8_t, 2> controllerPress2_{};  // $0FFA/$0FFB
    // The edge-detection masks are NOT a player pair: the ROM uses Hi for
    // the $4218 half and Lo for the $4219 half, of the same controller.
    uint8_t p1CtrlDisableLo_ = 0;                // $0FFC
    uint8_t p1CtrlDisableHi_ = 0;                // $0FFD

    // The RNG chain at CODE_0D807E ($07B7-$07BD) and the timer block.
    std::array<uint8_t, 7> randomBytes_{};       // $07B7-$07BD
    uint8_t unknownRAM07C7_ = 0;
    uint8_t unknownRAM07B0_ = 0;
    uint8_t generalTimer0747_ = 0;               // $0747
    uint8_t timerDivider0787_ = 0;               // $0787
    std::array<uint8_t, 0x2C> timers0788_{};     // $0788-$07B3

    // Sound request mirrors ($1600-$1603), the echo shadows ($1604-$1607)
    // and the retry state CODE_048163 keeps beside them ($1608-$160F).
    uint8_t soundCh1_ = 0;   // $1600
    uint8_t soundCh2_ = 0;   // $1601
    uint8_t musicCh1_ = 0;   // $1602
    uint8_t soundCh3_ = 0;   // $1603
    std::array<uint8_t, 4> soundShadow1604_{};
    uint8_t unknownRAM1608_ = 0;
    uint8_t unknownRAM1609_ = 0;
    uint8_t soundCh3PanToggle160F_ = 0;
    uint8_t unknownRAM160E_ = 0;
    std::array<uint8_t, 4> soundRetry160A_{};
};

} // namespace Games::SMBLL
