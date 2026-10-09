#include "Games/SMB1/Game.h"

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {


Game::Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq), wram_(bus.Wram()) {}

bool Game::TakeExitToShellRequest() {
    bool requested = exitToShellRequested_;
    exitToShellRequested_ = false;
    // Not in the cartridge: leaving the game, the character's power-up goes
    // to his profile (R4 unit 6, Options::characterProfiles).
    if (requested && options_.characterProfiles && !foreign_ && profileLoaded_ && twoPlayerGameFlag_ == 0) {
        profileReports_.push_back({currentCharacter_, playerCurrentPowerUp_});
    }
    return requested;
}

void Game::RunDMA(int channel, uint8_t parameters, uint8_t destination, uint32_t source, uint16_t size) {
    // DMA[n].Parameters/Destination/SourceLo/SourceHi/SourceBank/SizeLo/
    // SizeHi followed by REGISTER_DMAEnable -- the register sequence every
    // SMB1 DMA site writes (Core/DMA.h runs it).
    uint16_t base = static_cast<uint16_t>(0x4300 + channel * 0x10);
    bus_.Write8(base + 0, parameters);
    bus_.Write8(base + 1, destination);
    bus_.Write8(base + 2, static_cast<uint8_t>(source & 0xFF));
    bus_.Write8(base + 3, static_cast<uint8_t>((source >> 8) & 0xFF));
    bus_.Write8(base + 4, static_cast<uint8_t>((source >> 16) & 0xFF));
    bus_.Write8(base + 5, static_cast<uint8_t>(size & 0xFF));
    bus_.Write8(base + 6, static_cast<uint8_t>(size >> 8));
    bus_.Write8(0x420B, static_cast<uint8_t>(1 << channel));
}

void Game::SetVRAMAddress(uint16_t wordAddress) {
    bus_.Write8(0x2116, static_cast<uint8_t>(wordAddress & 0xFF));
    bus_.Write8(0x2117, static_cast<uint8_t>(wordAddress >> 8));
}

// ---------------------------------------------------------------------------
// SMASSMB1Reset (line 23), the `(!ROM_SMB1_U|!ROM_SMB1_E|!ROM_SMB1_J) == $00`
// arms throughout. The standalone build's SEI/XCE/stack/DP setup, region
// check and own SPC/splash/save routines don't exist in the SMAS build.
// The SRAM copy-detection check at the top is deliberately not
// translated (see the smas_anti_piracy_sram_check memory note).
// ---------------------------------------------------------------------------
void Game::Init() {
    exitToShellRequested_ = false;

    // PHK/PLB; then the handful of globals the SMAS arm seeds.
    unknownRAM028C_ = 0x01;
    unknownRAM0F0B_ = 0x03;
    unknownRAM028E_ = 0;
    unknownRAM0E67_ = 0;

    // World/level from the shell (SMAS-build arm): the game-select level
    // is only a display number; UNK_05D272 maps world*4+level to the real
    // sublevel index, which is written back to SRAM and the save buffer.
    uint8_t initialLevel = bus_.Read8(kSRAM_InitialSelectedLevel);
    unknownRAM0E24_ = initialLevel;
    bus_.Write8(0x7FFB01, initialLevel); // RAM_SMB1_Global_SaveBuffer_CurrentLevel
    uint8_t initialWorld = bus_.Read8(kSRAM_InitialSelectedWorld);
    currentWorld_ = initialWorld;
    bus_.Write8(0x7FFB00, initialWorld); // RAM_SMB1_Global_SaveBuffer_CurrentWorld
    uint8_t x = static_cast<uint8_t>((initialWorld << 2) + initialLevel);
    uint8_t sublevel = bus_.Read8(kROM_WorldLevelIndexTable + x);
    bus_.Write8(kSRAM_InitialSelectedLevel, sublevel);
    bus_.Write8(0x7FFB02, sublevel);
    currentLevel_ = sublevel;

    // PPU layout: OBJ 8x8/16x16 at $6000 (+$1000 for the second half),
    // BG1 tilemap $0000 (32x64), BG2 $0800 (32x64), BG3 $5800 (32x64),
    // BG1/2 chr $1000, BG3 chr $5000, no overscan (PAL-only otherwise).
    bus_.Write8(0x2101, 0x03);
    bus_.Write8(0x2107, 0x01);
    bus_.Write8(0x2108, 0x09);
    bus_.Write8(0x2109, 0x59);
    bus_.Write8(0x210A, 0x00);
    bus_.Write8(0x210B, 0x11);
    bus_.Write8(0x210C, 0x05);
    bus_.Write8(0x2133, 0x00);
    unknownRAM1681_ = 0;
    gameMode_ = 0;
    currentState_ = 0;
    bus_.Write8(0x7FFFFF, 0x00);
    ResetLayerPositions();

    bgModeAndTileSizeSettingMirror_ = 0x09; // Mode 1 + BG3 priority
    mosaicSizeAndBGEnableMirror_ = 0;
    mainScreenLayersMirror_ = 0x10;          // OBJ only until a level loads
    subScreenLayersMirror_ = 0;
    bg1And2WindowMaskSettingsMirror_ = 0;
    bg3And4WindowMaskSettingsMirror_ = 0;
    objectAndColorWindowSettingsMirror_ = 0;
    colorMathInitialSettingsMirror_ = 0;
    colorMathSelectAndEnableMirror_ = 0x20;
    fixedColorDataMirror_ = {0x20, 0x40, 0x80};
    hdmaEnableMirror_ = 0;
    screenDisplayRegisterMirror_ = 0x80;
    // STZ $0154 (VBlank flag: not modelled)
    frameAdvanceDebugActiveFlag_ = 0;
    fadeDirection_ = 0;
    displayPauseMenuFlag_ = 0;
    copyOfDisableSpriteOAMResetFlag_ = 0x80; // `STA` of the $80 still in A
    unknownRAM0E67_ = 0;
    unknownRAM00BA_ = 0;
    unknownRAM0ED6_ = 0;
    layer1QueuePendingFlag_ = 0;
    layer2QueuePendingFlag_ = 0;
    updateEntirePaletteFlag_ = 0;
    stripeImageToUpload_ = 0;
    unknownRAM028D_ = 0;
    bus_.Write16(kPaletteMirror + 0x000, 0x0000);        // SMB1_PaletteMirror[$00]
    bus_.Write16(kPaletteMirror + 0x100, 0x0000);        // SMB1_PaletteMirror[$80]
    bus_.Write16(kStripeImageUploadIndex + 2, 0xFFFF);   // SMB1_StripeImageUploadTable[$00]: empty
    bus_.Write16(kLayer1TilemapQueue + 2, 0xFFFF);
    bus_.Write16(kLayer2TilemapQueue + 2, 0xFFFF);

    // The three boot DMAs (channel 0, mode 1 to $2118/$2119, VRAM
    // increment after the high byte): FG global tiles + BG hills + title
    // logo (one contiguous $068000-$06BFFF run, "TitleLogo_End -
    // GlobalTiles") to $1000, the sprite global tiles to $6000, and the
    // Layer 3 tiles to $5000.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x1000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_FG_GlobalTiles, 0x4000);
    SetVRAMAddress(0x6000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Sprite_GlobalTiles, 0x4000);
    SetVRAMAddress(0x5000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Layer3, 0x0800);
    ClearLayer3Tilemap();

    unknownRAM1608_ = 0;
    unknownRAM1609_ = 0;
    soundCh3PanToggle160F_ = 0;
    unknownRAM160E_ = 0;
    soundRetry160A_[0] = 0;
    // `STA $160D` stores whatever A holds after ClearLayer3Tilemap -- the
    // $19 (REGISTER_WriteToVRAMPortHi) it loaded last. Faithfully odd.
    soundRetry160A_[3] = 0x19;
    soundRetry160A_[2] = 0x01;              // $160C = 1
    frameCounter_ = 0x81;
    bus_.Write8(0x4200, 0x81);              // NMI + auto-joypad; CLI
}

void Game::ResetLayerPositions() {
    // CODE_04FDC4: Layer 1 position mirrors and all six BG scroll registers to 0.
    layer1XPosLo_ = 0;
    layer1YPosLo_ = 0;
    for (uint16_t reg = 0x210D; reg <= 0x2112; ++reg) {
        bus_.Write8(reg, 0x00);
        bus_.Write8(reg, 0x00);
    }
}

void Game::ClearLayer3Tilemap() {
    // CODE_0480AE: fill the BG3 tilemap at VRAM $5800 (512 words) with
    // tile $0028 -- two fixed-source DMAs of the byte at $000000, first
    // $28 into the low bytes (VRAM increments after the low-byte write)
    // then $00 into the high bytes.
    bus_.Write8(0x000000, 0x28);
    bus_.Write8(0x2115, 0x00);
    SetVRAMAddress(0x5800);
    RunDMA(0, 0x08, 0x18, 0x000000, 0x0200);
    SetVRAMAddress(0x5800);
    bus_.Write8(0x000000, 0x00);
    bus_.Write8(0x2115, 0x80);
    RunDMA(0, 0x08, 0x19, 0x000000, 0x0200);
}

// ---------------------------------------------------------------------------
// Main loop, CODE_0381A9..CODE_0382D4 (line 234).
// ---------------------------------------------------------------------------
Game::~Game() {
    // Not in the cartridge: this module's reskin goes with it (E6).
    Games::DropAreaReskin(bus_, reskin_);
}

void Game::RunFrame() {
    // Not in the cartridge: the loaded area's reskin on the ROM (E6), put
    // back if another module changed it while this one was frozen (a
    // detour). With no pack, no layer: nothing happens.
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
    // (LDA $0154 / BEQ: the wait for NMI -- see the class comment.)
    PollJoypadInputs();
    AdvanceRNG();
    WriteSoundRequestsToAPU();

    bool skipGameLogic = false;
    if (bus_.Read8(kSRAM_EnableSMASDebugModeFlag) != 0) {
        // Frame-advance debug: L toggles it, R steps while it's on.
        uint8_t pad = unknownRAM0EC3_ & 1;
        if (controllerPress2_[pad] & 0x20) { // !Joypad_L
            ++frameAdvanceDebugActiveFlag_;
        }
        if (!(controllerPress2_[pad] & 0x10) && (frameAdvanceDebugActiveFlag_ & 1)) { // !Joypad_R
            skipGameLogic = true; // JMP CODE_0382D4
        }
    }

    if (!skipGameLogic) {
        // CODE_038205
        LevelTileAnimations(); // SMB1_LevelTileAnimations ($05E685)
        CheckForPauseButton(); // CODE_038555
        UpdateTopScore();      // CODE_05EE8B
        if (currentLevelType_ == 0) {
            UpdateUnderwaterWaveTable(); // CODE_0488BF
        }

        bool fellThroughToTimers = true;
        if (unknownRAM0ED6_ & 0x80) {
            // CODE_03823B (SMAS-build arm): X or Y on either pad while fully
            // faded in quits to the shell.
            bool xy1 = ((controllerPress2_[0] | controllerPress1_[0]) & 0x40) != 0; // X (low byte) | Y (high byte)
            bool xy2 = ((controllerPress2_[1] | controllerPress1_[1]) & 0x40) != 0;
            if ((xy1 || xy2) && screenDisplayRegisterMirror_ == 0x0F) {
                musicCh1_ = kLevelMusic_MusicFade;
                exitToShellRequested_ = true; // JML SMAS_ResetToSMASTitleScreen_Main
                return;
            }
        } else if (unknownRAM0ED6_ != 0 && timers0788_[0x28] != 0) {
            uint8_t pad = currentCharacter_ & 1;
            if ((controllerPress2_[pad] & 0x80) ||           // A ("Note: !Joypad_A")
                (controllerPress1_[pad] & 0x90)) {           // Start | B
                timers0788_[0x28] = 0;
                unknownRAM0ED6_ = 0;
            }
        }

        // CODE_03825F
        bool runPauseMenu = false;
        if (fadeDirection_ != 0) {
            FadeStep(); // CODE_03C29E
            fellThroughToTimers = false;
        } else if (displayPauseMenuFlag_ & 1) {
            // CODE_0382CD: the pause menu runs instead of the game.
            runPauseMenu = true;
            fellThroughToTimers = false;
        }

        if (fellThroughToTimers) {
            DecrementTimers();
            // CODE_038293
            if (timers0788_[0x28] == 0) {
                unknownRAM0ED6_ &= 0x80;
            }
            ++frameCounter_;
            ++podobooAnimationFrameCounter_;
            if ((podobooAnimationFrameCounter_ & 0x18) == 0x18) {
                podobooAnimationFrameCounter_ = 0;
            }
            CheckIfBowserTouchedLava(); // also drives the palette animations
            if (copyOfDisableSpriteOAMResetFlag_ != 0 && !(disableSpriteOAMResetFlag_ & 1)) {
                ResetSpriteOAM();
            }
            ProcessGameMode();
            if (unknownRAM1680_ & 0x80) {
                // CODE_0382CD again: at the ending the menu runs *after*
                // the cutscene's own state machine, not instead of it.
                runPauseMenu = true;
            }
        }

        if (runPauseMenu) {
            // CODE_0382CD
            HideAllSprites();  // CODE_0385F3
            ProcessPauseMenu(); // CODE_05DE9D
            if (exitToShellRequested_) {
                return; // "END": JML SMAS_ResetToSMASTitleScreen_Main
            }
        }
    }

    // CODE_0382D4
    CompressOAMTileSizeBuffer();
    // (STZ $0154; JMP CODE_0381A9)
    VBlankRoutine();
}

void Game::PollJoypadInputs() {
    // SMB1_PollJoypadInputs (line 31059). (LDA $4212 / LSR / BCS: the
    // auto-joypad busy wait -- Soup::Input's latch is always ready.)
    bus_.Write8(0x4016, 0x00);
    // SRAM_SMAS_Global_Controller{1,2}PluggedInFlag double as the
    // $4218-relative offset of the port each player reads (0 or 2).
    const uint32_t portOffset[2] = {bus_.Read8(kSRAM_Controller1PluggedInFlag), bus_.Read8(kSRAM_Controller2PluggedInFlag)};
    uint8_t* previousLow[2] = {&p1CtrlDisableHi_, &p2CtrlDisableHi_};
    uint8_t* previousHigh[2] = {&p1CtrlDisableLo_, &p2CtrlDisableLo_};
    for (int player = 0; player < 2; ++player) {
        uint8_t low = bus_.Read8(0x4218 + portOffset[player]);  // A X L R
        controllerHold2_[player] = low;
        controllerPress2_[player] = static_cast<uint8_t>((low ^ *previousLow[player]) & low);
        *previousLow[player] = low;
        uint8_t high = bus_.Read8(0x4219 + portOffset[player]); // B Y Sel St U D L R
        controllerHold1_[player] = high;
        controllerPress1_[player] = static_cast<uint8_t>((high ^ *previousHigh[player]) & high);
        *previousHigh[player] = high;
    }
    // Not in the cartridge: a one-player game played as Luigi (the
    // randomizer's characters, plan §6) takes Luigi's pad, controller 2's
    // slot -- which is pad 2's when one is plugged in. Luigi is player 1 here.
    if (twoPlayerGameFlag_ == 0 && currentCharacter_ != 0) {
        controllerHold1_[1] = controllerHold1_[0];
        controllerPress1_[1] = controllerPress1_[0];
        controllerHold2_[1] = controllerHold2_[0];
        controllerPress2_[1] = controllerPress2_[0];
    }
}

void Game::AdvanceRNG() {
    // The 7-byte shift register: carry in = bit 1 of byte 1 XOR bit 1 of
    // byte 2, then ROR through all seven bytes.
    rngScratch07C7_ = static_cast<uint8_t>(randomBytes_[0] & 0x02);
    bool carry = ((randomBytes_[1] & 0x02) ^ rngScratch07C7_) != 0;
    for (uint8_t& byte : randomBytes_) {
        bool nextCarry = (byte & 0x01) != 0;
        byte = static_cast<uint8_t>((byte >> 1) | (carry ? 0x80 : 0x00));
        carry = nextCarry;
    }
}

void Game::WriteSoundRequestsToAPU() {
    // CODE_048163 (line 19068; "also called by SMBLL"). Each port: a
    // pending request is written and remembered; with nothing pending the
    // port is cleared once the engine's echo matches what was sent, or
    // after three frames of mismatch. Music keeps a countdown ($160C)
    // before clearing, and four SFX on port 3 alternate a $80 "pan" bit.
    uint8_t request = soundCh1_;
    bool write = true;
    if (request == 0 && bus_.Read8(0x2140) != soundShadow1604_[0]) {
        write = ++soundRetry160A_[0] >= 3;
    }
    if (write) {
        bus_.Write8(0x2140, request);
        soundShadow1604_[0] = request;
        soundRetry160A_[0] = 0;
    }

    request = soundCh2_;
    write = true;
    if (request == 0 && (bus_.Read8(0x2141) & 0x0F) != soundShadow1604_[1]) {
        write = ++soundRetry160A_[1] >= 3;
    }
    if (write) {
        bus_.Write8(0x2141, request);
        soundShadow1604_[1] = static_cast<uint8_t>(request & 0x0F);
        soundRetry160A_[1] = 0;
    }

    request = musicCh1_;
    if (request != 0) {
        soundRetry160A_[2] = 0x04; // $160C
        bus_.Write8(0x2142, request);
        if (request < kLevelMusic_StopMusicCommand) {
            soundShadow1604_[2] = request;
        }
    } else if (bus_.Read8(0x2142) == soundShadow1604_[2]) { // CODE_048226
        if (--soundRetry160A_[2] == 0) {
            soundRetry160A_[2] = 1;
            bus_.Write8(0x2142, 0x00);
        }
    }

    // CODE_0481BF
    request = soundCh3_;
    if (request == 0) {
        if ((bus_.Read8(0x2143) & 0x7F) == soundShadow1604_[3] || ++soundRetry160A_[3] >= 3) {
            bus_.Write8(0x2143, 0x00);
            soundShadow1604_[3] = 0;
            soundRetry160A_[3] = 0;
        }
    } else {
        soundShadow1604_[3] = request;
        if (request == kSound0063_Coin || request == kSound0063_1up ||
            request == kSound0063_ShootFireball || request == kSound0063_CannonShoot) {
            bus_.Write8(0x2143, static_cast<uint8_t>(request | soundCh3PanToggle160F_));
            soundCh3PanToggle160F_ ^= 0x80;
            soundRetry160A_[3] = 0;
        } else {
            bus_.Write8(0x2143, request); // CODE_048216 (retry counter left alone)
        }
    }
    soundCh1_ = 0;
    soundCh2_ = 0;
    musicCh1_ = 0;
    soundCh3_ = 0;
}

void Game::DecrementTimers() {
    // CODE_038269..CODE_038293 with DP = $0700. The $0788 table counts
    // down every frame up to index $18; every $15th frame (GenericTimer
    // wrapping from 0 -- the PAL build uses $11) the walk extends to $2B,
    // covering the slow timers. FreezeSpritesTimer gates the whole walk.
    if (freezeSpritesTimer_ != 0) {
        if (--freezeSpritesTimer_ != 0) {
            return;
        }
    }
    int x = 0x18;
    if (static_cast<uint8_t>(--genericTimer_) & 0x80) {
        genericTimer_ = 0x14;
        x = 0x2B;
    }
    for (; x >= 0; --x) {
        uint8_t& timer = (x == 0x28) ? timers0788_[0x28] : timers0788_[static_cast<size_t>(x)];
        if (timer != 0) {
            --timer;
        }
    }
}

void Game::ResetSpriteOAM() {
    SkinBeginSpriteFrame(); // not in the cartridge: a pack's skinned sprites (E9)
    // SMB1_ResetSpriteOAMRt (line 840): reseed the per-sprite OAM index
    // table's fixed slots, then hide sprites -- all 128 normally, slots
    // 16-127 only when $96 is set, or just a handful when $0E67 is set.
    static constexpr uint8_t kFixedOAMIndexes[9] = {0x90, 0x94, 0x98, 0x9C, 0xA0, 0xA4, 0xA8, 0xAC, 0x58};
    for (uint32_t i = 0; i < 9; ++i) {
        bus_.Write8(kSpriteOAMIndexTable + 0x1D + i, kFixedOAMIndexes[i]);
    }
    if (unknownRAM0096_ != 0) {
        // CODE_038635: slots 16-127.
        for (uint32_t slot = 16; slot < 128; ++slot) {
            bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
            bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x00);
        }
        return;
    }
    // CODE_0385F3
    if (unknownRAM0E67_ != 0) {
        // CODE_03866C
        static constexpr uint8_t kSlots[10] = {0x14, 0x15, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33};
        for (uint8_t slot : kSlots) {
            bus_.Write8(kOAMBuffer + slot * 4u + 1, 0xF0);
        }
        return;
    }
    // CODE_0385F8: all 128.
    for (uint32_t slot = 0; slot < 128; ++slot) {
        bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
        bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x00);
    }
}

void Game::CompressOAMTileSizeBuffer() {
    // ROUTINE_SMB1_CompressOAMTileSizeBuffer (line 35911): each sprite's
    // 2-bit size/X-high-bit entry (byte 0 of its 4-byte tile-size slot)
    // packed four per byte into the 32-byte upper OAM table.
    for (uint32_t group = 0; group < 32; ++group) {
        uint8_t packed = 0;
        for (uint32_t i = 0; i < 4; ++i) {
            uint8_t entry = bus_.Read8(kOAMTileSizeBuffer + (group * 4 + i) * 4);
            packed |= static_cast<uint8_t>((entry & 0x03) << (i * 2));
        }
        bus_.Write8(kUpperOAMBuffer + group, packed);
    }
}

// ---------------------------------------------------------------------------
// SMB1_VBlankRoutine (line 438): the NMI handler, SMAS-build arm.
// ---------------------------------------------------------------------------
void Game::VBlankRoutine() {
    // (PHB/PHK/PLB; LDA $4210 acks the NMI.)
    uint8_t brightness = screenDisplayRegisterMirror_;
    if (brightness == 0) {
        brightness = 0x80; // force blank rather than "brightness 0"
    }
    bus_.Write8(0x2100, brightness);
    bus_.Write8(0x420C, 0x00);
    // (LDA $0154 / BNE CODE_038448: the lag-frame skip -- never taken here.)

    // Stripe images: the one StripeImageToUpload selects, plus the base
    // WRAM table when it's entry 6.
    uint8_t stripe = static_cast<uint8_t>(stripeImageToUpload_ % 19);
    // `LDA #DATA_0399C5>>16 / STA $02`: the stripe tables' bank goes
    // through $02, and nothing between here and the next frame's code
    // rewrites it -- the SMAS shell's NMI wrapper restores only $00/$01.
    // World 6's Toad scene (CODE_04F605) runs its fall clamp against it,
    // which the disassembly flags ("Changing this will also affect the
    // world 6 toad cutscene!"); without it the clamp read the player
    // draw's leftover and Toad shot upward.
    scratch02_ = 0x03;
    UploadStripeImage(kStripeImageBank | kStripeImagePointers[stripe]);
    if (stripeImageToUpload_ == 0x06) {
        UploadStripeImage(kStripeImageBank | kStripeImagePointers[0]);
    }
    // (PAL-only: JSR CODE_039D6A.)

    // The Layer 1 and Layer 2 tilemap queues at $7F0002/$7F2002: each
    // entry is {u16 VRAM word address, data...} with a stride of $42/$3A
    // bytes; a negative address ends the list. VRAM increments after the
    // high byte, 32 words per step ($2115 = $81: one tile column).
    bus_.Write8(0x2115, 0x81);
    if (layer1QueuePendingFlag_ != 0) {
        uint32_t x = 0;
        uint16_t address = bus_.Read16(kLayer1TilemapQueue + 2 + x);
        while (!(address & 0x8000)) {
            SetVRAMAddress(address);
            RunDMA(0, 0x01, 0x18, kLayer1TilemapQueue + 4 + x, 0x0040); // the data follows the address word
            x += 0x42;
            address = bus_.Read16(kLayer1TilemapQueue + 2 + x);
        }
        layer1QueuePendingFlag_ = 0;
    }
    if (layer2QueuePendingFlag_ != 0) {
        uint32_t x = 0;
        uint16_t address = bus_.Read16(kLayer2TilemapQueue + 2 + x);
        while (!(address & 0x8000)) {
            SetVRAMAddress(address);
            RunDMA(0, 0x01, 0x18, kLayer2TilemapQueue + 4 + x, 0x0038);
            x += 0x3A;
            address = bus_.Read16(kLayer2TilemapQueue + 2 + x);
        }
        bus_.Write8(0x2000, 0x00); // "Glitch: Write to open bus."
        layer2QueuePendingFlag_ = 0;
    }
    bus_.Write8(0x2115, 0x80);
    UploadOAMAndGraphics();

    if (updateEntirePaletteFlag_ != 0) {
        if (updateEntirePaletteFlag_ & 0x80) {
            updateEntirePaletteFlag_ = 0x01; // CODE_03840B: defer one frame
        } else {
            bus_.Write8(0x2121, 0x00);
            RunDMA(0, 0x00, 0x22, kPaletteMirror, 0x0200);
            updateEntirePaletteFlag_ = 0;
        }
    }

    // CODE_038410: reset whichever WRAM stripe table was just consumed
    // (DATA_038304: $0000 for the base table at $1700, $0300 for the
    // secondary one at $1A00 used by stripe 6) and the tilemap queues.
    uint32_t tableOffset = (stripeImageToUpload_ == 0x06) ? 0x0300 : 0x0000;
    bus_.Write16(kStripeImageUploadIndex + tableOffset, 0x0000);
    bus_.Write16(kStripeImageUploadIndex + 2 + tableOffset, 0xFFFF);
    bus_.Write16(kLayer1TilemapQueue, 0x0000);
    if (currentLevelType_ != 0) {
        bus_.Write16(kLayer2TilemapQueue, 0x0000);
    }
    stripeImageToUpload_ = 0;

    // CODE_038448: the register mirrors, DP = $2100.
    bus_.Write8(0x2128, window2LeftPositionMirror_);
    bus_.Write8(0x2129, window2RightPositionMirror_);
    bus_.Write8(0x2132, unknownRAM1210_);
    bus_.Write8(0x2130, colorMathInitialSettingsMirror_);
    bus_.Write8(0x2131, colorMathSelectAndEnableMirror_);
    bus_.Write8(0x2123, bg1And2WindowMaskSettingsMirror_);
    bus_.Write8(0x2124, bg3And4WindowMaskSettingsMirror_);
    bus_.Write8(0x2125, objectAndColorWindowSettingsMirror_);
    bus_.Write8(0x212C, mainScreenLayersMirror_);
    bus_.Write8(0x212D, subScreenLayersMirror_);
    bus_.Write8(0x212E, mainScreenWindowMaskMirror_);
    bus_.Write8(0x212F, subScreenWindowMaskMirror_);
    bus_.Write8(0x2132, fixedColorDataMirror_[0]);
    bus_.Write8(0x2132, fixedColorDataMirror_[1]);
    bus_.Write8(0x2132, fixedColorDataMirror_[2]);
    bus_.Write8(0x2105, bgModeAndTileSizeSettingMirror_);
    bus_.Write8(0x2106, mosaicSizeAndBGEnableMirror_);
    bus_.Write8(0x2111, 0x00);
    bus_.Write8(0x2111, 0x00);
    if (unknownRAM0ED1_ != 0) {
        // Layer 3 cloud mode: BG2 shows the cloud layer's position; the
        // IRQ handler re-points BG3 below the split.
        bus_.Write8(0x210F, layer3XPosLo_);
        bus_.Write8(0x210F, layer3XPosHi_);
    }
    if (fadeDirection_ == 0) {
        bus_.Write8(0x210D, layer1XPosLo_);
        bus_.Write8(0x210D, layer1XPosHi_);
        if (unknownRAM0ED1_ == 0) {
            bus_.Write8(0x210F, layer2XPosLo_);
            bus_.Write8(0x210F, layer2XPosHi_);
        }
        bus_.Write8(0x210E, layer1YPosLo_);
        bus_.Write8(0x210E, 0x00);
        bus_.Write8(0x2110, layer2YPosLo_);
        bus_.Write8(0x2110, layer2YPosHi_);
    }
    // CODE_0384E6
    bus_.Write8(0x420C, hdmaEnableMirror_);
    uint8_t nmitimen = 0x81;
    if (irqEnableFlag_ != 0) {
        // (LDA $4211 acks any pending IRQ.)
        bus_.Write8(0x4209, scanlineToTriggerIRQ_);
        bus_.Write8(0x420A, 0x00);
        bus_.Write8(0x4207, 0x00);
        bus_.Write8(0x4208, 0x00);
        nmitimen = 0xA1;
    }
    bus_.Write8(0x4200, nmitimen);
}

void Game::UploadStripeImage(uint32_t pointer) {
    // SMB1_UploadStripeImage (line 3300), SMW-style stripe images: per
    // entry {addrHi, addrLo, flags|sizeHi, sizeLo, data...}; flag $80 =
    // VRAM step of 32 words (vertical run), $40 = RLE (one word repeated,
    // written as two fixed-source DMAs, low bytes then high bytes); a
    // negative first byte ends the image. DMA channel 1's source bank is
    // hard-wired to DATA_0382DE's bank ($03) whatever the pointer says.
    uint32_t y = 0;
    // The scratch it leaves, as the next frame sees it (the shell's NMI
    // wrapper restores only $00/$01): `STZ $06` on every call; per entry
    // $04/$03 the VRAM address, $07 the increment bit, $05 the RLE flag,
    // then CODE_0D9800's 16-bit `STX $03` puts the bytes consumed in $03/$04.
    scratch06_ = 0x00;
    for (;;) {
        uint8_t first = bus_.Read8(pointer + y);
        if (first & 0x80) {
            return;
        }
        uint8_t addressHi = first;
        ++y;
        uint8_t addressLo = bus_.Read8(pointer + y);
        ++y;
        uint8_t flags = bus_.Read8(pointer + y);
        uint8_t incrementValue = (flags & 0x80) ? 0x01 : 0x00; // $07
        uint8_t rle = static_cast<uint8_t>(flags & 0x40);
        scratch04_ = addressHi;
        scratch03_ = addressLo;
        scratch07_ = incrementValue;
        scratch05_ = rle;        // $05
        bus_.Write8(0x4310, static_cast<uint8_t>((rle >> 3) | 0x01));
        bus_.Write8(0x4311, 0x18);
        uint16_t vramAddress = static_cast<uint16_t>((addressHi << 8) | addressLo);
        SetVRAMAddress(vramAddress);
        uint16_t count = static_cast<uint16_t>((((flags << 8) | bus_.Read8(pointer + y + 1)) & 0x3FFF) + 1);
        bus_.Write8(0x4315, static_cast<uint8_t>(count & 0xFF));
        bus_.Write8(0x4316, static_cast<uint8_t>(count >> 8));
        y += 2;
        uint16_t source = static_cast<uint16_t>((pointer & 0xFFFF) + y);
        bus_.Write8(0x4312, static_cast<uint8_t>(source & 0xFF));
        bus_.Write8(0x4313, static_cast<uint8_t>(source >> 8));
        bus_.Write8(0x4314, static_cast<uint8_t>(kStripeImageBank >> 16));
        uint16_t consumed = count;
        if (rle != 0) {
            uint16_t words = static_cast<uint16_t>((count + 1) >> 1);
            bus_.Write8(0x4315, static_cast<uint8_t>(words & 0xFF));
            bus_.Write8(0x4316, static_cast<uint8_t>(words >> 8));
            bus_.Write8(0x4310, static_cast<uint8_t>(rle >> 3)); // $08: fixed source, mode 0
            bus_.Write8(0x2115, incrementValue);                 // increment after the low byte
            bus_.Write8(0x420B, 0x02);
            bus_.Write8(0x4311, 0x19);
            uint16_t highSource = static_cast<uint16_t>(source + 1);
            bus_.Write8(0x4312, static_cast<uint8_t>(highSource & 0xFF));
            bus_.Write8(0x4313, static_cast<uint8_t>(highSource >> 8));
            SetVRAMAddress(vramAddress);
            bus_.Write8(0x4315, static_cast<uint8_t>(words & 0xFF));
            bus_.Write8(0x4316, static_cast<uint8_t>(words >> 8));
            consumed = 2;
        }
        // CODE_039C52
        y += consumed;
        scratch03_ = static_cast<uint8_t>(consumed & 0xFF);
        scratch04_ = static_cast<uint8_t>(consumed >> 8);
        bus_.Write8(0x2115, static_cast<uint8_t>(incrementValue | 0x80));
        bus_.Write8(0x420B, 0x02);
    }
}

void Game::UploadOAMAndGraphics() {
    // CODE_039B2A (line 3226): the 544-byte OAM DMA, then whichever
    // graphics upload is queued -- the player's own tiles (CODE_039BA2)
    // and/or a general upload from GraphicsUploadPointer, which $0B76
    // can spread over several frames in $800-byte steps.
    bus_.Write8(0x4300, 0x00);
    bus_.Write8(0x2102, 0x00);
    bus_.Write8(0x2103, 0x00);
    RunDMA(0, 0x00, 0x04, kOAMBuffer, 0x0220);
    SkinSendTags(); // not in the cartridge: a pack's skinned sprites go with the OAM (E9)
    GuestPlayerPresent(); // not in the cartridge: a guest player (GuestPlayer.cpp)
    GuestPresent(); // not in the cartridge: guest enemies' sprites go with the OAM
    bus_.Write8(0x2103, 0x80);
    bus_.Write8(0x2102, 0x00);
    bool doGeneralUpload = true;
    if (unknownRAM0B76_ == 0) {
        UploadPlayerGraphics();
        doGeneralUpload = (unknownRAM028C_ == 0) && (unknownRAM028D_ != 0);
    }
    if (doGeneralUpload) {
        // CODE_039B61
        SetVRAMAddress(graphicsUploadVRAMAddress_);
        RunDMA(0, 0x01, 0x18, graphicsUploadPointer_, graphicsUploadSize_);
        if (unknownRAM0B76_ != 0 && --unknownRAM0B76_ != 0) {
            graphicsUploadPointer_ = (graphicsUploadPointer_ & 0xFF0000) |
                static_cast<uint16_t>((graphicsUploadPointer_ & 0xFFFF) + 0x0800);
            graphicsUploadVRAMAddress_ = static_cast<uint16_t>(graphicsUploadVRAMAddress_ + 0x0400);
        }
    }
    unknownRAM028C_ = 0; // CODE_039B9E
}

void Game::UploadPlayerGraphics() {
    // CODE_039BA2
    if (unknownRAM028E_ == 0) {
        return;
    }
    SetVRAMAddress(playerVRAMAddress_);
    RunDMA(0, 0x01, 0x18, playerGraphicsPointer_, playerGraphicsUploadSize_);
}

void Game::HandleIRQ(Soup::Bus& bus) {
    // SMB1_IRQRoutine (line 711): (LDA $4211 / BPL: acknowledged and
    // pending by the time Soup::IRQ calls us.) Below the split scanline,
    // BG2 carries the level's Layer 2 -- or, in Layer 3 cloud mode, BG3
    // gets the cloud layer's scroll instead.
    if (irqEnableFlag_ == 0) {
        return;
    }
    if (unknownRAM0ED1_ != 0) {
        bus.Write8(0x210F, layer2XPosLo_);
        bus.Write8(0x210F, layer2XPosHi_);
    } else {
        bus.Write8(0x2111, layer3XPosLo_);
        bus.Write8(0x2111, layer3XPosHi_);
    }
}

} // namespace Games::SMB1
