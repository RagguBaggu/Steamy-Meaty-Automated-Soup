#include "Games/SMBLL/Game.h"

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {

Game::Game(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq) {
    RegisterRamMap();
}

bool Game::TakeExitToShellRequest() {
    bool requested = exitToShellRequested_;
    exitToShellRequested_ = false;
    return requested;
}

void Game::RunDMA(int channel, uint8_t parameters, uint8_t destination, uint32_t source, uint16_t size) {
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
// SMASSMBLLReset (line 4151), the `(!ROM_SMBLL_U|!ROM_SMBLL_E|!ROM_SMBLL_J)
// == $00` arms throughout: no SEI/XCE/stack/DP setup, no region check, no
// own SPC/splash/save routines. The SRAM copy-detection check at the top is
// deliberately not translated (see the smas_anti_piracy_sram_check note).
//
// Unlike SMB1, whose reset does all of this inline in bank $03, SMBLL puts
// the bulk in CODE_0E8000 over in bank $0E and then calls SMB1's own
// CODE_0480AE.
// ---------------------------------------------------------------------------
void Game::Init() {
    exitToShellRequested_ = false;

    InitializeGameState();  // JSL CODE_0E8000
    ClearLayer3Tilemap();   // JSL CODE_0480AE ("Call to SMB1 function")
    HideAllSprites();       // JSR CODE_0D841C

    // The USA arm of `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMBLL_E) == $00`.
    unknownRAM1608_ = 0;
    unknownRAM1609_ = 0;
    soundCh3PanToggle160F_ = 0;
    unknownRAM160E_ = 0;
    soundRetry160A_[0] = 0;
    // `STA $160D` stores whatever A holds on return from CODE_0D841C,
    // which is the $F0 its hide loop was storing. (SMB1's equivalent site
    // stores $19 instead, because its reset calls nothing in between --
    // the same faithful oddity, a different leftover.)
    soundRetry160A_[3] = 0xF0;
    soundRetry160A_[2] = 0x01;  // $160C
    frameCounter_ = 0x81;       // STA $09
    bus_.Write8(0x4200, 0x81);  // NMI + auto-joypad; CLI
}

// ---------------------------------------------------------------------------
// CODE_0E8000 (line 22710). SMB1's counterpart is the inline block in
// SMASSMB1Reset; the two agree except where noted.
// ---------------------------------------------------------------------------
void Game::InitializeGameState() {
    unknownRAM028C_ = 0x01;
    unknownRAM0F0B_ = 0x03;
    unknownRAM028E_ = 0;
    unknownRAM0E67_ = 0;

    // World/level from the shell: the game-select level is only a display
    // number, and DATA_0FE06D maps world*4+level to the real sublevel
    // index. SMBLL has thirteen worlds (1-8, then 9 and A-D), so this
    // table is longer than SMB1's.
    uint8_t initialLevel = bus_.Read8(kSRAM_InitialSelectedLevel);
    unknownRAM0E24_ = initialLevel;
    bus_.Write8(0x7FFB01, initialLevel);
    uint8_t initialWorld = bus_.Read8(kSRAM_InitialSelectedWorld);
    currentWorld_ = initialWorld;
    bus_.Write8(0x7FFB00, initialWorld);
    uint8_t x = static_cast<uint8_t>((initialWorld << 2) + initialLevel);
    uint8_t sublevel = bus_.Read8(kROM_WorldLevelIndexTable + x);
    bus_.Write8(kSRAM_InitialSelectedLevel, sublevel);
    bus_.Write8(0x7FFB02, sublevel);
    currentLevel_ = sublevel;

    // PPU layout: identical to SMB1's -- OBJ 8x8/16x16 at $6000, BG1
    // tilemap $0000 (32x64), BG2 $0800, BG3 $5800, BG1/2 chr $1000,
    // BG3 chr $5000, no overscan (PAL-only otherwise).
    bus_.Write8(0x2101, 0x03);
    bus_.Write8(0x2107, 0x01);
    bus_.Write8(0x2108, 0x09);
    bus_.Write8(0x2109, 0x59);
    bus_.Write8(0x210A, 0x00);
    bus_.Write8(0x210B, 0x11);
    bus_.Write8(0x210C, 0x05);
    bus_.Write8(0x2133, 0x00);

    gameMode_ = 0;
    currentState_ = 0;
    bus_.Write8(0x7FFFFF, 0x00);
    layer1XPosLo_ = 0;
    layer1YPosLo_ = 0;
    for (uint16_t reg = 0x210D; reg <= 0x2112; ++reg) {
        bus_.Write8(reg, 0x00);
        bus_.Write8(reg, 0x00);
    }

    bgModeAndTileSizeSettingMirror_ = 0x09;  // Mode 1 + BG3 priority
    mosaicSizeAndBGEnableMirror_ = 0;
    mainScreenLayersMirror_ = 0x10;          // OBJ only until a level loads
    subScreenLayersMirror_ = 0;
    bus_.Write8(0x1204, 0x00);
    bus_.Write8(0x1205, 0x00);
    bus_.Write8(0x1206, 0x00);
    bus_.Write8(0x1209, 0x00);
    bus_.Write8(0x120A, 0x20);
    fixedColorDataMirror_ = {0x20, 0x40, 0x80};
    hdmaEnableMirror_ = 0;
    screenDisplayRegisterMirror_ = 0x80;
    // STZ $0154 (VBlank flag: not modelled -- see the class comment).

    // SMBLL zeroes a handful of globals SMB1's reset does not touch here.
    unknownRAM15E5_ = 0;
    fadeDirection_ = 0;
    displayPauseMenuFlag_ = 0;
    copyOfDisableSpriteOAMResetFlag_ = 0x80;  // `STA $0722` with the $80 still in A
    unknownRAM0E67_ = 0;     // a second `STZ $0E67`; nothing has written it since
    unknownRAM00BA_ = 0;
    unknownRAM0EC9_ = 0;
    unknownRAM0ED6_ = 0;
    layer1QueuePendingFlag_ = 0;
    layer2QueuePendingFlag_ = 0;
    updateEntirePaletteFlag_ = 0;
    stripeImageToUpload_ = 0;
    unknownRAM028D_ = 0;

    bus_.Write16(kPaletteMirror + 0x000, 0x0000);
    bus_.Write16(kPaletteMirror + 0x100, 0x0000);
    bus_.Write16(kStripeImageUploadIndex + 2, 0xFFFF);
    bus_.Write16(kLayer1TilemapQueue + 2, 0xFFFF);
    bus_.Write16(kLayer2TilemapQueue + 2, 0xFFFF);

    // The three boot DMAs (channel 0, mode 1 to $2118/$2119, VRAM
    // increment after the high byte). The first source is SMBLL's *own*
    // FG tiles and title logo in bank $10, one contiguous $108000-$10BFFF
    // run; the sprite tiles and Layer 3 tiles are SMB1's, which the ROM
    // map aliases onto SMBLL's labels.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x1000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_FG_GlobalTiles, kROM_GFX_FG_GlobalTilesSize);
    SetVRAMAddress(0x6000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Sprite_GlobalTiles, 0x4000);
    SetVRAMAddress(0x5000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Layer3, 0x0800);
}

void Game::ClearLayer3Tilemap() {
    // CODE_0480AE, duplicated from SMB1's bank $04 (see the class
    // comment): fill the BG3 tilemap at VRAM $5800 (512 words) with tile
    // $0028 -- two fixed-source DMAs of the byte at $000000, first $28
    // into the low bytes then $00 into the high bytes.
    bus_.Write8(0x000000, 0x28);
    bus_.Write8(0x2115, 0x00);
    SetVRAMAddress(0x5800);
    RunDMA(0, 0x08, 0x18, 0x000000, 0x0200);
    SetVRAMAddress(0x5800);
    bus_.Write8(0x000000, 0x00);
    bus_.Write8(0x2115, 0x80);
    RunDMA(0, 0x08, 0x19, 0x000000, 0x0200);
}

void Game::HideAllSprites() {
    // CODE_0D841C: with $0E67 set only the fixed player/status slots are
    // hidden. Byte-identical to SMB1's CODE_0385F3.
    if (unknownRAM0E67_ != 0) {
        static constexpr uint8_t kSlots[10] = {0x14, 0x15, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33};
        for (uint8_t slot : kSlots) {
            bus_.Write8(kOAMBuffer + slot * 4u + 1, 0xF0);
        }
        return;
    }
    HideAllSpritesUnconditionally();
}

void Game::HideAllSpritesUnconditionally() {
    // CODE_0D8421: every OAM slot's Y to $F0 and its tile-size byte to 0.
    for (uint32_t slot = 0; slot < 128; ++slot) {
        bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
        bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x00);
    }
}

// ---------------------------------------------------------------------------
// Main loop, CODE_0D8062..CODE_0D8186 (line 4234). The shape is SMB1's
// CODE_0381A9 with SMBLL's own leaves; the differences are marked.
// ---------------------------------------------------------------------------
void Game::RunFrame() {
    // (LDA $0154 / BEQ: the wait for NMI -- one main-loop iteration plus
    // the VBlank routine per RunFrame, so $0154 is never modelled.)
    PollJoypadInputs();
    AdvanceRNG();
    WriteSoundRequestsToAPU();  // JSL CODE_048163 ("Call to SMB1 function")

    bool skipGameLogic = false;
    if (bus_.Read8(kSRAM_EnableSMASDebugModeFlag) != 0) {
        // Frame-advance debug: L toggles it, R steps while it's on.
        // SMBLL reads $0FFA directly where SMB1 indexes by the current
        // player -- it has no second-pad path here.
        if (controllerPress2_[0] & 0x20) {  // !Joypad_L
            ++unknownRAM15E5_;
        }
        if (!(controllerPress2_[0] & 0x10) && (unknownRAM15E5_ & 0x01)) {  // !Joypad_R
            skipGameLogic = true;  // JMP CODE_0D817F
        }
    }

    if (!skipGameLogic) {
        // CODE_0D80B8
        if (unknownRAM0B76_ == 0) {
            LevelTileAnimations();  // JSL CODE_0FF000
        }
        CheckForPauseButton();      // JSL CODE_0FD94F
        UpdateTopScore();           // JSR CODE_0D98F2
        if (currentLevelType_ == 0) {
            UpdateUnderwaterWaveTable();  // JSL CODE_0E834E
        }

        // CODE_0D80D0
        if (unknownRAM0ED6_ & 0x80) {
            // The SMAS-build arm: `LDA $0FFA / ORA $0FF6 / AND #$40` --
            // bit 6 of *either half* of the one controller (X in the
            // $4218 half, Y in the $4219 half), while fully faded in,
            // quits to the shell. Not two pads; see the mirrors' comment
            // in Game.h.
            bool xy = ((controllerPress2_[0] | controllerPress1_[0]) & 0x40) != 0;
            if (xy && screenDisplayRegisterMirror_ == 0x0F) {
                musicCh1_ = kLevelMusic_MusicFade;
                exitToShellRequested_ = true;  // JML SMAS_ResetToSMASTitleScreen_Main
                return;
            }
        } else if (unknownRAM0ED6_ != 0 && unknownRAM07B0_ != 0) {
            if ((controllerPress2_[0] & 0x80) ||        // A
                (controllerPress1_[0] & 0x90)) {        // Start | B
                unknownRAM07B0_ = 0;
                unknownRAM0ED6_ = 0;
            }
        }

        // CODE_0D810A
        bool runPauseMenu = false;
        bool fellThroughToTimers = true;
        if (fadeDirection_ != 0) {
            FadeStep();  // JSR CODE_0DC089
            fellThroughToTimers = false;
        } else if (displayPauseMenuFlag_ & 1) {
            runPauseMenu = true;
            fellThroughToTimers = false;
        }

        if (fellThroughToTimers) {
            DecrementTimers();
            // CODE_0D813E
            if (unknownRAM07B0_ == 0) {
                unknownRAM0ED6_ &= 0x80;
            }
            ++frameCounter_;
            ++unknownRAM0E68_;
            if ((unknownRAM0E68_ & 0x18) == 0x18) {
                unknownRAM0E68_ = 0;
            }
            HandlePaletteAnimations();  // JSL CODE_0FE26D
            if (copyOfDisableSpriteOAMResetFlag_ != 0 && !(disableSpriteOAMResetFlag_ & 1)) {
                ResetSpriteOAM();       // JSR CODE_0D83EC
            }
            ProcessGameMode();          // JSR CODE_0D83D8
            if (unknownRAM1680_ & 0x80) {
                runPauseMenu = true;
            }
        }

        if (runPauseMenu) {
            // CODE_0D8178
            HideAllSprites();   // JSR CODE_0D841C
            ProcessPauseMenu(); // JSL CODE_0FDA33
            if (exitToShellRequested_) {
                return;
            }
        }
    }

    // CODE_0D817F
    CompressOAMTileSizeBuffer();
    // (STZ $0154; JMP CODE_0D8062)
    VBlankRoutine();
}

void Game::PollJoypadInputs() {
    // CODE_0D96A8. (LDA $4212 / LSR / BCS: the auto-joypad busy wait --
    // Soup::Input's latch is always ready.)
    bus_.Write8(0x4016, 0x00);
    // SRAM_SMAS_Global_Controller1PluggedInFlag doubles as the
    // $4218-relative offset of the port to read (0 or 2).
    //
    // **One controller, read once.** SMB1's poll runs this block a second
    // time for player 2 off $701FF6 into $0FF5/$0FF7/$0FF9/$0FFB; SMBLL's
    // does not -- CODE_0D96A8 ends at the RTS below. The skeleton first
    // copied SMB1's two-player loop, which polled a controller the
    // cartridge never reads and stored the edge masks in the wrong bytes.
    const uint32_t portOffset = bus_.Read8(kSRAM_Controller1PluggedInFlag);
    uint8_t low = bus_.Read8(0x4218 + portOffset);   // A X L R
    controllerHold2_[0] = low;
    controllerPress2_[0] = static_cast<uint8_t>((low ^ p1CtrlDisableHi_) & low);
    p1CtrlDisableHi_ = low;
    uint8_t high = bus_.Read8(0x4219 + portOffset);  // B Y Sel St U D L R
    controllerHold1_[0] = high;
    controllerPress1_[0] = static_cast<uint8_t>((high ^ p1CtrlDisableLo_) & high);
    p1CtrlDisableLo_ = high;
}

void Game::AdvanceRNG() {
    // CODE_0D807E: the 7-byte shift register -- carry in = bit 1 of byte 1
    // XOR bit 1 of byte 2, then ROR through all seven bytes.
    unknownRAM07C7_ = static_cast<uint8_t>(randomBytes_[0] & 0x02);
    bool carry = ((randomBytes_[1] & 0x02) ^ unknownRAM07C7_) != 0;
    for (uint8_t& byte : randomBytes_) {
        bool nextCarry = (byte & 0x01) != 0;
        byte = static_cast<uint8_t>((byte >> 1) | (carry ? 0x80 : 0x00));
        carry = nextCarry;
    }
}

void Game::WriteSoundRequestsToAPU() {
    // CODE_048163, duplicated from SMB1's bank $04 -- the disassembly
    // notes it is "also called by SMBLL". Each port: a pending request is
    // written and remembered; with nothing pending the port is cleared
    // once the engine's echo matches what was sent, or after three frames
    // of mismatch. Music keeps a countdown ($160C) before clearing, and
    // four SFX on port 3 alternate a $80 "pan" bit.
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
        soundRetry160A_[2] = 0x04;
        bus_.Write8(0x2142, request);
        if (request < kLevelMusic_StopMusicCommand) {
            soundShadow1604_[2] = request;
        }
    } else if (bus_.Read8(0x2142) == soundShadow1604_[2]) {
        if (--soundRetry160A_[2] == 0) {
            soundRetry160A_[2] = 1;
            bus_.Write8(0x2142, 0x00);
        }
    }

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
            bus_.Write8(0x2143, request);
        }
    }
    soundCh1_ = 0;
    soundCh2_ = 0;
    musicCh1_ = 0;
    soundCh3_ = 0;
}

void Game::DecrementTimers() {
    // CODE_0D8114's timer block, DP = $0700. The $0788 table counts down
    // every frame up to index $18; every $15th frame (the PAL build uses
    // $11) the walk extends to $2B, covering the slow timers. The
    // freeze-sprites timer at $0747 gates the whole walk.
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
        uint8_t& timer = timers0788_[static_cast<size_t>(x)];
        if (timer != 0) {
            --timer;
        }
    }
}

void Game::ResetSpriteOAM() {
    // CODE_0D83EC: reseed the per-sprite OAM index table's fixed slots,
    // then hide sprites. SMBLL writes the slots as bare direct-page
    // offsets ($62..$68) where SMB1 writes them as $45+$1D..$45+$23; the
    // addresses are the same.
    static constexpr uint8_t kFixedOAMIndexes[9] = {0x90, 0x94, 0x98, 0x9C, 0xA0, 0xA4, 0xA8, 0xAC, 0x58};
    for (uint32_t i = 0; i < 9; ++i) {
        bus_.Write8(kSpriteOAMIndexTable + 0x1D + i, kFixedOAMIndexes[i]);
    }
    if (unknownRAM0096_ != 0) {
        for (uint32_t slot = 16; slot < 128; ++slot) {
            bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
            bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x00);
        }
        return;
    }
    HideAllSprites();
}

void Game::CompressOAMTileSizeBuffer() {
    // SMBLL_CompressOAMTileSizeBuffer_Main (line 35747), SMBLL's own copy
    // in bank $0F -- SMB1 has none in the cart, because it uses the
    // shell's at $008773 instead. The packing is the same: each sprite's
    // 2-bit size/X-high-bit entry, four per byte, into the upper OAM
    // table. (SMBLL builds the top pair with LSR/ROR/ROR rather than four
    // ASLs, which lands the same two bits in bits 7:6.)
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
// SMBLL_VBlankRoutine (line 4390): the NMI handler, SMAS-build arm.
// 88.7% of it is SMB1's; the two real differences are the stripe-index
// remap for SMBLL's extra tilesets and the long-addressed pointer tables.
// ---------------------------------------------------------------------------
void Game::VBlankRoutine() {
    // (PHB/PHK/PLB; LDA $4210 acks the NMI.)
    uint8_t brightness = screenDisplayRegisterMirror_;
    if (brightness == 0) {
        brightness = 0x80;  // force blank rather than "brightness 0"
    }
    bus_.Write8(0x2100, brightness);
    bus_.Write8(0x420C, 0x00);
    // (LDA $0154 / BNE CODE_0D82EA: the lag-frame skip -- never taken here.)

    // CODE_0D81A8. SMBLL's own step: with a second player active, three
    // stripe indexes are remapped onto the tilesets SMB1 does not have.
    uint8_t x = stripeImageToUpload_;
    if (currentCharacter_ != 0) {
        if (x == 0x0C) {
            x = 0x1F;
        }
        if (x == 0x10) {
            x = 0x20;
        }
        if (x == 0x13) {
            x = 0x21;
        }
    }
    UploadStripeImage(kStripeImageBank | StripeImagePointer(x));
    if (stripeImageToUpload_ == 0x06) {
        UploadStripeImage(kStripeImageBank | StripeImagePointer(0));
    }
    // (PAL-only: JSR CODE_0D98E3.)

    // The Layer 1 and Layer 2 tilemap queues at $7F0002/$7F2002: each
    // entry is {u16 VRAM word address, data...} with a stride of $42/$3A
    // bytes; a negative address ends the list. VRAM increments after the
    // high byte, 32 words per step ($2115 = $81: one tile column).
    bus_.Write8(0x2115, 0x81);
    if (layer1QueuePendingFlag_ != 0) {
        uint16_t index = 0;
        for (;;) {
            uint16_t vram = bus_.Read16(kLayer1TilemapQueue + 2 + index);
            if (vram & 0x8000) {
                break;
            }
            SetVRAMAddress(vram);
            RunDMA(0, 0x01, 0x18, kLayer1TilemapQueue + 4 + index, 0x0040);
            index = static_cast<uint16_t>(index + 0x42);
        }
        layer1QueuePendingFlag_ = 0;
    }
    if (layer2QueuePendingFlag_ != 0) {
        uint16_t index = 0;
        for (;;) {
            uint16_t vram = bus_.Read16(kLayer2TilemapQueue + 2 + index);
            if (vram & 0x8000) {
                break;
            }
            SetVRAMAddress(vram);
            RunDMA(0, 0x01, 0x18, kLayer2TilemapQueue + 4 + index, 0x0038);
            index = static_cast<uint16_t>(index + 0x3A);
        }
    }
    layer2QueuePendingFlag_ = 0;
    bus_.Write8(0x2115, 0x80);

    UploadOAMAndGraphics();  // JSR CODE_0D96DD

    // CGRAM: $80 defers a full upload to the next frame, anything else
    // non-zero does it now.
    if (updateEntirePaletteFlag_ != 0) {
        if (updateEntirePaletteFlag_ & 0x80) {
            updateEntirePaletteFlag_ = 0x01;
        } else {
            bus_.Write8(0x2121, 0x00);
            RunDMA(0, 0x00, 0x22, kPaletteMirror, 0x0200);
            updateEntirePaletteFlag_ = 0;
        }
    }

    // CODE_0D82B3: reset whichever stripe-upload list this frame used --
    // the second one (offset $300) when the index was 6.
    uint16_t listOffset = (stripeImageToUpload_ == 0x06) ? 0x0300 : 0x0000;
    bus_.Write16(kStripeImageUploadIndex + listOffset, 0x0000);
    bus_.Write16(kStripeImageUploadIndex + 2 + listOffset, 0xFFFF);
    bus_.Write16(kLayer1TilemapQueue, 0x0000);
    if (currentLevelType_ != 0) {
        // Water levels keep $7F2000: CODE_0488BF's wobble HDMA table
        // lives there.
        bus_.Write16(kLayer2TilemapQueue, 0x0000);
    }
    stripeImageToUpload_ = 0;

    // CODE_0D82EA: the register flush.
    bus_.Write8(0x420C, hdmaEnableMirror_);
    bus_.Write8(0x2130, bus_.Read8(0x1209));
    bus_.Write8(0x2131, bus_.Read8(0x120A));
    bus_.Write8(0x2123, bus_.Read8(0x1204));
    bus_.Write8(0x2124, bus_.Read8(0x1205));
    bus_.Write8(0x2125, bus_.Read8(0x1206));
    bus_.Write8(0x212C, mainScreenLayersMirror_);
    bus_.Write8(0x212D, subScreenLayersMirror_);
    bus_.Write8(0x212E, bus_.Read8(0x1207));
    bus_.Write8(0x212F, bus_.Read8(0x1208));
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

    // CODE_0D837F: arm the raster IRQ if this frame wants a split.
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

uint16_t Game::StripeImagePointer(uint8_t index) const {
    // DATA_0FF391 (lo) / DATA_0FF3B3 (hi), $22 entries.
    //
    // No bounds check, because `LDA.l DATA_0FF391,x` has none: an index
    // past $21 reads on into the hi table exactly as the cartridge does,
    // and the two tables are one contiguous $44-byte manifest entry, so
    // the bytes are there to read. The clamp that used to be here would
    // have turned a bad index into a silent upload of stripe 0 -- see
    // docs/SMBLL_PORT_PLAN.md 6.3 item 7. Anything past $0FF384 leaves
    // the blob and will read as an unmapped hole, which is the signal we
    // want rather than one we hide.
    uint8_t lo = bus_.Read8(kROM_StripeImagePointersLo + index);
    uint8_t hi = bus_.Read8(kROM_StripeImagePointersHi + index);
    return static_cast<uint16_t>((hi << 8) | lo);
}

void Game::UploadStripeImage(uint32_t pointer) {
    // CODE_0D977C, SMW-style stripe images: per entry {addrHi, addrLo,
    // flags|sizeHi, sizeLo, data...}; flag $80 = VRAM step of 32 words
    // (vertical run), $40 = RLE (one word repeated, written as two
    // fixed-source DMAs, low bytes then high bytes); a negative first byte
    // ends the image. DMA channel 1's source bank is hard-wired to
    // DATA_0FF69F's bank ($0F) whatever the pointer says.
    uint32_t y = 0;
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
        uint8_t incrementValue = (flags & 0x80) ? 0x01 : 0x00;
        uint8_t rle = static_cast<uint8_t>(flags & 0x40);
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
            bus_.Write8(0x4310, static_cast<uint8_t>(rle >> 3));
            bus_.Write8(0x2115, incrementValue);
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
        y += consumed;
        bus_.Write8(0x2115, static_cast<uint8_t>(incrementValue | 0x80));
        bus_.Write8(0x420B, 0x02);
    }
}

void Game::UploadOAMAndGraphics() {
    // CODE_0D96DD: the 544-byte OAM DMA, then whichever graphics upload is
    // queued -- the player's own tiles and/or a general upload from
    // GraphicsUploadPointer, which $0B76 can spread over several frames in
    // $800-byte steps.
    bus_.Write8(0x4300, 0x00);
    bus_.Write8(0x2102, 0x00);
    bus_.Write8(0x2103, 0x00);
    RunDMA(0, 0x00, 0x04, kOAMBuffer, 0x0220);
    bus_.Write8(0x2103, 0x80);
    bus_.Write8(0x2102, 0x00);
    bool doGeneralUpload = true;
    if (unknownRAM0B76_ == 0) {
        if (unknownRAM028E_ != 0) {
            SetVRAMAddress(playerVRAMAddress_);
            RunDMA(0, 0x01, 0x18, playerGraphicsPointer_, playerGraphicsUploadSize_);
        }
        doGeneralUpload = (unknownRAM028C_ == 0) && (unknownRAM028D_ != 0);
    }
    if (doGeneralUpload) {
        SetVRAMAddress(graphicsUploadVRAMAddress_);
        RunDMA(0, 0x01, 0x18, graphicsUploadPointer_, graphicsUploadSize_);
        if (unknownRAM0B76_ != 0 && --unknownRAM0B76_ != 0) {
            graphicsUploadPointer_ = (graphicsUploadPointer_ & 0xFF0000) |
                static_cast<uint16_t>((graphicsUploadPointer_ & 0xFFFF) + 0x0800);
            graphicsUploadVRAMAddress_ = static_cast<uint16_t>(graphicsUploadVRAMAddress_ + 0x0400);
        }
    }
    unknownRAM028C_ = 0;
}

void Game::HandleIRQ(Soup::Bus& bus) {
    // SMBLL_IRQRoutine (line 4669). The aligner scores it byte-identical
    // to SMB1's: below the split scanline BG2 carries the level's Layer 2,
    // or in Layer 3 cloud mode BG3 gets the cloud layer's scroll instead.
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

// ---------------------------------------------------------------------------
// Leaves later milestones fill in. Each one is a real routine in the
// disassembly; `py -3.13 Tools/SmbllAlign/align.py --diff <addr>` shows how
// far it is from the SMB1 translation to copy.
// ---------------------------------------------------------------------------
void Game::LevelTileAnimations() {}        // TODO M4: CODE_0FF000
void Game::CheckForPauseButton() {}        // TODO M4: CODE_0FD94F
void Game::HandlePaletteAnimations() {}    // TODO M3: CODE_0FE26D
void Game::ProcessPauseMenu() {}           // TODO M4: CODE_0FDA33

// ProcessGameMode and the whole title-screen chain are real as of M1;
// they live in GameModes.cpp. These are the leaves that chain still
// calls, each waiting on its own M1 file or on M2's level engine.
void Game::GameMode02_Cutscene() {}        // TODO M4: CODE_0D8667
void Game::GameMode03_GameOverScreen() {}  // TODO M4
// DATA_0D89C5's remaining sub-states; each lands with its own M1 file.
// The four marked (new) have no SMB1 counterpart to copy.
//
// **These are scaffolding, not translations.** Each advances $073C so the
// loader walks its sixteen states and the title screen reaches its menu,
// which is what proves the dispatch table above; none of them does the
// work its ROM routine does. Every one must be replaced, not merely
// filled in -- some of the real routines branch *past* the advance
// (CODE_0D8AE0 jumps straight to $08, CODE_0D9A4C's game-over arm bumps
// $0772 instead), so "it already increments" is not a reason to keep the
// line when the real body lands.
void Game::DrawSpriteFromID(uint8_t) {}              // TODO M3: CODE_0DEE6F

// What Player.cpp's engine reaches that later M2 units and M3 own. Each is
// a no-op until its file lands; LevelEndWalkStep's `false` holds the
// player still, which is what CODE_0FD2CD returns once the walk is over.
void Game::InitHammerBro(uint8_t) {}                 // TODO M3 Unit 4: CODE_0DC5A1
void Game::InitBulletBill(uint8_t) {}                // TODO M3 Unit 4: CODE_0DC5E7
void Game::InitSwimmingCheepCheep(uint8_t) {}        // TODO M3 Unit 4: CODE_0DC5F1
void Game::InitPodoboo(uint8_t) {}                   // TODO M3 Unit 4: CODE_0DC552
void Game::InitBouncingParakoopa(uint8_t) {}         // TODO M3 Unit 4: CODE_0DCAFE
void Game::InitVerticalParakoopa(uint8_t) {}         // TODO M3 Unit 4: CODE_0DC5C6
void Game::InitHorizontalParakoopa(uint8_t) {}       // TODO M3 Unit 4: CODE_0DC5BB
void Game::InitLakitu(uint8_t) {}                    // TODO M3 Unit 4: CODE_0DC602
void Game::InitGeneratorSprite(uint8_t) {}           // TODO M3 Unit 4: CODE_0DCAC3
void Game::InitRemoveGenerators(uint8_t) {}          // TODO M3 Unit 4: CODE_0DCAE7
void Game::HammerBroMain(uint8_t) {}                 // TODO M3 Unit 4: CODE_0DCD6F
void Game::BlooperMain(uint8_t) {}                   // TODO M3 Unit 4: CODE_0DCF25
void Game::BulletBillMain(uint8_t) {}                // TODO M3 Unit 4: CODE_0DCFD5
void Game::SwimmingCheepCheepMain(uint8_t) {}        // TODO M3 Unit 4: CODE_0DCFE9
void Game::PodobooMain(uint8_t) {}                   // TODO M3 Unit 4: CODE_0DCD22
void Game::PiranhaPlantMain(uint8_t) {}              // TODO M3 Unit 4: CODE_0DD780
void Game::RedPiranhaPlantMain(uint8_t) {}           // TODO M3 Unit 4: CODE_0DAB1F
void Game::BouncingParakoopaMain(uint8_t) {}         // TODO M3 Unit 4: CODE_0DCE92
void Game::VerticalParakoopaMain(uint8_t) {}         // TODO M3 Unit 4: CODE_0DCE98
void Game::HorizontalParakoopaMain(uint8_t) {}       // TODO M3 Unit 4: CODE_0DCEC1
void Game::LakituMain(uint8_t) {}                    // TODO M3 Unit 4: CODE_0DD2CE
void Game::FlyingCheepCheepMain(uint8_t) {}          // TODO M3 Unit 4: CODE_0DD289
void Game::InitFirebar(uint8_t) {}                   // TODO M3 Unit 5: CODE_0DC6E7
void Game::FirebarMain(uint8_t) {}                   // TODO M3 Unit 5: CODE_0DD0DF
void Game::InitPulleyGirderPlatform(uint8_t) {}      // TODO M3 Unit 5: CODE_0DCB0C
void Game::InitVerticalGirderPlatform(uint8_t) {}    // TODO M3 Unit 5: CODE_0DCB40
void Game::InitScreenWrappingUpPlatform(uint8_t) {}  // TODO M3 Unit 5: CODE_0DCB6E
void Game::InitScreenWrappingDownPlatform(uint8_t) {} // TODO M3 Unit 5: CODE_0DCB74
void Game::InitHorizontalGirderPlatform(uint8_t) {}  // TODO M3 Unit 5: CODE_0DCB39
void Game::InitWeighedDownGirderPlatform(uint8_t) {} // TODO M3 Unit 5: CODE_0DCB31
void Game::InitUpMovingLift(uint8_t) {}              // TODO M3 Unit 5: CODE_0DCB7A
void Game::InitDownMovingLift(uint8_t) {}            // TODO M3 Unit 5: CODE_0DCB86
void Game::GirderLiftMain(uint8_t) {}                // TODO M3 Unit 5: CODE_0DCC93
void Game::GirderPlatformMain(uint8_t) {}            // TODO M3 Unit 5: CODE_0DCCAB
void Game::FireworksGeneratorMain(uint8_t) {}        // TODO M3 Unit 5: CODE_0DD652
void Game::PowerupMain() {}                          // TODO M3 Unit 5: CODE_0DBB8F
void Game::VineMain(uint8_t) {}                      // TODO M3 Unit 5: CODE_0DB7FB
void Game::GoalObjectMain(uint8_t) {}                // TODO M3 Unit 5: CODE_0DD6A0
void Game::SpringboardMain(uint8_t) {}               // TODO M3 Unit 5: CODE_0DB744
void Game::WarpZoneMain(uint8_t) {}                  // TODO M3 Unit 5: CODE_0DB5E8
void Game::PeachAndToadMain(uint8_t) {}              // TODO M3 Unit 6: CODE_0DCC11
void Game::InitBowser(uint8_t) {}                    // TODO M3 Unit 6: CODE_0DC7DE
void Game::BowserMain(uint8_t) {}                    // TODO M3 Unit 6: CODE_0DD448
void Game::BowserFireGeneratorMain(uint8_t) {}       // TODO M3 Unit 6: CODE_0DCC7B
void Game::ComputeSpriteHitboxAndOffscreen(uint8_t) {} // TODO M3 Unit 2: CODE_0DE948
void Game::HandleNormalSpriteLevelCollision(uint8_t) {} // TODO M3 Unit 2: CODE_0DE68D
void Game::SpriteToSpriteCollision(uint8_t) {}       // TODO M3 Unit 2: CODE_0DE003
void Game::PlayerSpriteContact(uint8_t) {}           // TODO M3 Unit 2: CODE_0DDD7D
void Game::CullSpriteOffCamera(uint8_t) {}           // TODO M3 Unit 2: CODE_0DDAFC
void Game::DrawGenericSprite(uint8_t) {}             // TODO M3 Unit 3: CODE_0DEE40
void Game::DrawScoreSprite(uint8_t) {}               // TODO M3: CODE_0D88D5
void Game::ProcessContactSprites() {}                // TODO M3: CODE_0FE0FB
void Game::ProcessBulletShooters() {}                // TODO M3: CODE_0DB875
void Game::ProcessWhirlpools() {}                    // TODO M3: CODE_0DB5FA
void Game::InitializeVineSprite(uint8_t) {}          // TODO M3: CODE_0DB7C9
void Game::DrawCoinHeavenPlatform(uint8_t) {}        // TODO M3: CODE_0FD4D3
void Game::DrawBowser(uint8_t) {}                    // TODO M3: CODE_0FD73D
void Game::KillSpriteWithFireball(uint8_t) {}        // TODO M3: CODE_0DDBEC
void Game::ProcessHammerSprite(uint8_t) {}           // TODO M3: CODE_0DB990

} // namespace Games::SMBLL
