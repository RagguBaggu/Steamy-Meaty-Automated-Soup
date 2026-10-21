#include "Games/SMAS/Boot.h"

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMAS/EnhancedSave.h"

namespace Games::SMAS {

Boot::Boot(Soup::Bus& bus, Soup::PPU& ppu, Soup::APU& apu, Soup::Input& input, Soup::IRQ& irq)
    : bus_(bus), ppu_(ppu), apu_(apu), input_(input), irq_(irq) {
    // stripeUploadQueue_ starts empty -- a $FFFF terminator at offset 0,
    // matching SMAS_LoadStripeImage_Main's own "no entries" convention,
    // rather than the array's default zero-fill (which would look like a
    // real, harmless-but-wasteful zero-size entry instead of "empty").
    stripeUploadQueue_[0] = 0xFF;
    stripeUploadQueue_[1] = 0xFF;

    // SMAS_IRQ (Routine_Macros_SMAS.asm:811-822): on real hardware this IRQ
    // handler waits for VTIME's own HBlank, then overwrites BG1HOFS with
    // Layer1XPosBelowCursor -- the raster split that makes the game-select
    // screen's carousel/file-select window scroll independently of
    // whatever's above the split. Soup::IRQ has no CPU to interrupt, so
    // this callback stands in for the real IRQ vector jump, same rationale
    // as RunFrame()'s NMI-equivalent block below.
    // (Games::SMAS::Cartridge re-points this at a per-game dispatcher once
    // a subgame module exists alongside the shell.)
    irq_.SetHandler([this](Soup::Bus& irqBus) { HandleIRQ(irqBus); });
}

void Boot::SetPremadeSaveFileData(const uint8_t* data, size_t size) {
    if (size != premadeSaveFileData_.size()) {
        return;
    }
    std::memcpy(premadeSaveFileData_.data(), data, size);
    hasPremadeSaveFileData_ = true;
}

void Boot::SetTitleScreenAssets(const TitleScreenAssets& assets) {
    titleScreenAssets_ = assets;
    hasTitleScreenAssets_ = true;
}

void Boot::SetAudioSampleData(const AudioSampleData& data) {
    audioSampleData_ = data;
    hasAudioSampleData_ = true;
}

void Boot::DebugForceGamemodeInit(uint8_t mode) {
    if (mode == 0) {
        // Reset GameMode00's own state machine too -- otherwise a repeated
        // click resumes mid-sequence with whatever titleScreenState_ was
        // last left at, e.g. skipping past IntroProcess03 (which is what
        // actually uploads the real logo graphics, overwriting
        // SplashScreenGFX at the same VRAM address) and leaving stale
        // SplashScreenGFX-era content on screen. Confirmed via a tile
        // editor: this is exactly what was happening.
        titleScreenState_ = 0;
        titleScreenStartButtonPressed_ = 0;
        titleScreenPhaseTimer_ = 0;
        splashScreenDisplayTimer_ = 0x81; // matches Init()'s own real boot-time value.
        splashScreenDisplayMarioCoinShineFlag_ = 0;
        splashScreenPaletteAnimationTimer_ = 0;
        splashScreenPaletteAnimationIndex_ = 0;
        screenDisplayRegister_ = 0;
        triangleTransitionEffectIndex_ = 0;
    }
    InitializeCurrentGamemode(mode);
    UpdateVariousRegisters();
    gameMode_ = mode;
}

void Boot::Init() {
    bus_.Write8(0x4200, 0x00); // NMITIMEN: disable NMI + auto-joypad-read
    bus_.Write8(0x420C, 0x00); // HDMAEN: disable HDMA
    bus_.Write8(0x420B, 0x00); // MDMAEN: disable DMA
    bus_.Write8(0x2140, 0x00); // APU ports: clear
    bus_.Write8(0x2141, 0x00);
    bus_.Write8(0x2142, 0x00);
    bus_.Write8(0x2143, 0x00);
    bus_.Write8(0x2100, 0x80); // INIDISP: force blank, brightness 0

    InitializeMostRAMAndUploadSPCEngine();

    // CODE_00803B: the attract demo's counter and running flag in SRAM
    // ($701FF0, $701FF2; STA.l), so the first demo after power-on is demo 0
    // and nothing thinks a demo is running. Skipped, a session closed during
    // a demo left $701FF2 set in Save/ and the next session's first level
    // fade-out (SMB1's CODE_03C2B8) took the "demo over" exit to the shell.
    bus_.Write8(0x701FF0, 0x00); // SRAM_SMAS_TitleScreen_CurrentGameDemo
    bus_.Write8(0x701FF2, 0x00); // SRAM_SMAS_Global_RunningDemoFlag
    // Then REP #$20 / LDA #$8000 / STA.w $0150 / STA.w $0152, and (the USA
    // build's arm) STZ.w $0154. The labels say SRAM, but .w with DB = $00
    // stores to low WRAM.
    bus_.Write8(0x000150, 0x00);
    bus_.Write8(0x000151, 0x80);
    bus_.Write8(0x000152, 0x00);
    bus_.Write8(0x000153, 0x80);
    bus_.Write8(0x000154, 0x00);
    bus_.Write8(0x000155, 0x00);

    bus_.Write8(0x4200, 0x81); // NMITIMEN: enable NMI + auto-joypad-read
    splashScreenDisplayTimer_ = 0x81; // same loaded value, reused for both stores in the original.

    VerifySaveDataIsValid();
}

void Boot::RunFrame() {
    PollJoypadInputs();
    ++frameCounter_; // RAM_SMAS_Global_FrameCounter

    if (kAllowSpritesFlags[gameMode_]) {
        ResetSpriteOAM();
    }
    RunCurrentGameMode(); // CODE_0080C7
    if (kAllowSpritesFlags[gameMode_]) {
        CompressOAMTileSizeBuffer();
    }

    // SMAS_NMI (Routine_Macros_SMAS.asm line 513): everything from here on
    // stands in for the original's vblank-time NMI handler, run once per
    // host frame instead of at exact vblank timing (see the class
    // comment's note on CLI/WaitForVBlankFlag).
    bus_.Write8(0x2100, screenDisplayRegister_); // flush the brightness/force-blank mirror.
    bus_.Write8(0x420C, 0x00);                   // HDMAEN: the original clears this every NMI too.
    UploadDataDuringVBlank();
    UpdateVariousRegisters();
    PlaySoundEffectsAndMusic();

    // SMAS_NMI's own IRQ-arming tail (Routine_Macros_SMAS.asm:532-545): arm
    // the V-count raster-split IRQ (see the constructor's SetHandler
    // comment) whenever InitializeCurrentGamemode turned it on for this
    // game mode, matching the original's LDX #$81 / conditional LDX #$A1
    // dance exactly. (Not translated: the original's own
    // AND #$FE / STA RAM_SMAS_Global_UnknownRAM side effect here -- an
    // unnamed WRAM mirror nothing reads yet.)
    uint8_t nmitimen = 0x81; // NMI enable + auto-joypad-read, no IRQ.
    if (irqEnableFlag_ != 0) {
        bus_.Write8(0x4209, vCountTimerLo_);
        bus_.Write8(0x420A, 0x00);
        bus_.Write8(0x4207, 0x00);
        bus_.Write8(0x4208, 0x00);
        nmitimen = 0xA1; // + V-count IRQ enable.
    }
    bus_.Write8(0x4200, nmitimen);
}

void Boot::InitializeMostRAMAndUploadSPCEngine() {
    // SMAS_UploadSMASSPCEngine_Main: DMAs Engine.bin + the music bank +
    // random chatter samples into a WRAM staging buffer, then streams
    // them to the APU via the SPC700 IPL upload protocol (see the
    // smas_apu_comm_protocol / snes_spc_backend_decision memory notes).
    // This port's provider already holds Tools/ExtractAudio's pre-
    // extracted image of exactly that end state (loaded once by
    // Source/Platform/main.cpp via SpcSongProvider::LoadEngine, before
    // Init() runs); StopAll() is the power-cycle that restarts the engine
    // from it -- so a debug restart of the shell restarts the sound
    // engine too, the same as the console re-uploading it.
    apu_.SongProvider().StopAll();

    // SMAS_InitializeSelectedRAM_Main x4 (zeroing the WRAM mirror region
    // and banks $7E/$7F): a no-op here -- Soup::Bus's WRAM array starts
    // zeroed, and the app's restart zeroes it again before it builds a new
    // cartridge (Source/Platform/main.cpp, ResetBoot). A caller that powers
    // a cartridge on over a used bus has to do the same: this shell's own
    // $7FFF00 is never cleared otherwise.

    InitializeCurrentGamemode(0); // JSL SMAS_InitializeCurrentGamemode_Main, X=0
    UpdateVariousRegisters();     // JSR SMAS_UpdateVariousRegisters_Main
    // RAM_SMAS_Global_UpdateEntirePaletteFlag = 1: TODO, needs a real
    // palette-upload path (UpdateVariousRegisters and friends) first.
}

void Boot::InitializeCurrentGamemode(uint8_t mode) {
    // SMAS_TurnOffIO_Main.
    bus_.Write8(0x2100, 0x80); // INIDISP: force blank, brightness 0
    bus_.Write8(0x420C, 0x00); // HDMAEN: disable HDMA

    if (mode != 0) {
        // Only reachable once GameMode01_InitializeGameSelectScreen (still
        // a stub) calls InitializeCurrentGamemode(1) itself -- nothing
        // does yet.
        irqEnableFlag_ = 1;    // RAM_SMAS_Global_IRQEnableFlag -- inert, see Boot.h.
        vCountTimerLo_ = 0x37; // RAM_SMAS_Global_VCountTimerLo -- inert, see Boot.h.

        size_t windowIndex = currentlyOpenedFileSelectWindow_ & (kLayer1XPosBelowCursorTable.size() - 1);
        layer1XPosBelowCursor_ = kLayer1XPosBelowCursorTable[windowIndex];

        // MVN block-move of SMAS_GameSelectScreenTilemap_Main into
        // RAM_SMAS_GameSelect_TilemapBuffer ($7F1000) -- a WRAM staging
        // copy distinct from the direct-to-VRAM upload in
        // UploadGraphicsAndTilemaps below (this one presumably backs
        // cursor/redraw logic in GameMode02, not yet ported).
        if (hasTitleScreenAssets_) {
            const auto& tilemap = titleScreenAssets_.gameSelectScreenTilemap;
            for (size_t i = 0; i < tilemap.size(); ++i) {
                bus_.Write8(0x7F1000 + static_cast<uint32_t>(i), tilemap[i]);
            }
        }
    }

    size_t idx = (mode == 0) ? 0 : 1;
    layer1YPos_ = static_cast<uint16_t>(kInitialYPosLo[idx] | (kInitialYPosHi[idx] << 8));
    oamSizeAndDataAreaDesignation_ = kOAMSizeAndDataAreaDesignation[idx];
    bgModeAndMosaic_ = kBGModeAndTileSizeSetting[idx]; // high byte (MosaicSizeAndBGEnable) stays 0 -- STZ in the original.
    bg1And2AddressAndSize_ = static_cast<uint16_t>(kBG1AddressAndSize[idx] | (kBG2AddressAndSize[idx] << 8));
    bg3AddressAndSize_ = kBG3AddressAndSize[idx];
    bg1And2TileDataDesignation_ = kBG1And2TileDataDesignation[idx];
    bus_.Write8(0x210C, kBG3And4TileDataDesignation[idx]); // written straight to hardware in the original, not mirrored.
    fixedColorData1_ = 0x20;
    fixedColorData2_ = 0x40;
    fixedColorData3_ = 0x80;
    mainAndSubScreenLayers_ = static_cast<uint16_t>(kMainScreenLayers[idx] | (kSubScreenLayers[idx] << 8));
    colorMathSettings_ = static_cast<uint16_t>(kColorMathInitialSettings[idx] | (kColorMathSelectAndEnable[idx] << 8));
    mainAndSubScreenWindowMask_ = 0;
    bgWindowMaskSettings_ = 0;
    objectAndColorWindowSettings_ = 0;

    UploadGraphicsAndTilemaps(mode);

    // Palette pointer selection (SMAS_GameModeSettings_Palette) + copy into
    // the WRAM palette mirror (RAM_SMAS_Global_PaletteMirror, $7F9200) via
    // SMAS_DMADataBlockToRAM_Main. NOT flushed to real CGRAM here -- that's
    // a separate, not-yet-traced routine (see Boot.h).
    if (mode == 0) {
        // SMAS_BlankPalette_Main: fixed 512 bytes of $FF, not extracted
        // content -- see Tools/ExtractTitleScreenAssets.
        for (uint32_t i = 0; i < 0x200; ++i) {
            bus_.Write8(0x7F9200 + i, 0xFF);
        }
    } else if (hasTitleScreenAssets_) {
        const auto& palette = titleScreenAssets_.gameSelectScreenPalette;
        for (size_t i = 0; i < palette.size(); ++i) {
            bus_.Write8(0x7F9200 + static_cast<uint32_t>(i), palette[i]);
        }
    }
}

void Boot::SetVRAMAddress(uint16_t vramWordAddress) {
    bus_.Write8(0x2115, 0x80); // VMAIN: word access, increment by 1 after $2119 write.
    bus_.Write16(0x2116, vramWordAddress);
}

void Boot::WriteVRAMBytes(const uint8_t* data, size_t size) {
    // Alternates $2118 (low byte)/$2119 (high byte), matching DMA transfer
    // mode 1 ("2 registers, write once each") which is what every upload
    // in this routine uses on real hardware -- see HDMA.h's note that
    // one-shot, non-H-Blank DMA is translated as a plain Bus::Write8 loop
    // rather than modeled as a real DMA channel.
    for (size_t i = 0; i < size; ++i) {
        bus_.Write8((i & 1) ? 0x2119 : 0x2118, data[i]);
    }
}

void Boot::QueueStripeUpload(uint16_t vramWordAddress, const uint8_t* data, uint16_t size, bool wideIncrement) {
    if (static_cast<size_t>(stripeUploadQueueIndex_) + 4u + size + 2u > stripeUploadQueue_.size()) {
        return; // would overflow the queue -- drop rather than corrupt.
    }
    uint8_t* entry = &stripeUploadQueue_[stripeUploadQueueIndex_];
    entry[0] = static_cast<uint8_t>(vramWordAddress >> 8);
    entry[1] = static_cast<uint8_t>(vramWordAddress & 0xFF);
    entry[2] = static_cast<uint8_t>((wideIncrement ? 0x80 : 0x00) | ((size >> 8) & 0x7F));
    entry[3] = static_cast<uint8_t>(size & 0xFF);
    std::memcpy(entry + 4, data, size);
    stripeUploadQueueIndex_ = static_cast<uint16_t>(stripeUploadQueueIndex_ + 4 + size);
    // Fresh terminator sentinel at the new end, matching the original's own
    // $FFFF write (ProcessStripeUploads' own reset does the same at index 0).
    stripeUploadQueue_[stripeUploadQueueIndex_] = 0xFF;
    stripeUploadQueue_[stripeUploadQueueIndex_ + 1] = 0xFF;
}

void Boot::ProcessStripeUploads() {
    size_t offset = 0;
    while (offset + 4 <= stripeUploadQueue_.size()) {
        uint8_t hi = stripeUploadQueue_[offset];
        if ((hi & 0x80) != 0) {
            break; // terminator.
        }
        uint8_t lo = stripeUploadQueue_[offset + 1];
        uint8_t sizeFlagByte = stripeUploadQueue_[offset + 2];
        uint8_t sizeLowByte = stripeUploadQueue_[offset + 3];
        bool wideIncrement = (sizeFlagByte & 0x80) != 0;
        uint16_t size = static_cast<uint16_t>(((sizeFlagByte & 0x7F) << 8) | sizeLowByte);

        bus_.Write8(0x2115, wideIncrement ? 0x81 : 0x80); // VMAIN
        bus_.Write16(0x2116, static_cast<uint16_t>((hi << 8) | lo));
        WriteVRAMBytes(&stripeUploadQueue_[offset + 4], size);

        offset += 4u + size;
    }
    stripeUploadQueueIndex_ = 0;
    stripeUploadQueue_[0] = 0xFF;
    stripeUploadQueue_[1] = 0xFF;
}

void Boot::DMAPaletteToMirror(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        bus_.Write8(0x7F9200 + static_cast<uint32_t>(i), data[i]);
    }
    // Every GameMode00 call site follows its palette DMA with
    // `LDA #$0000; STA PaletteMirror[$00].LowByte` in 16-bit accumulator
    // mode (REP #$20) -- a 16-bit store, so it clears BOTH bytes of color
    // 0 (the backdrop), not just the low one. Confirmed 2026-09-17 against
    // the disassembly (e.g. Routine_Macros_SMAS.asm:4821-4823) after
    // spotting this exact spot was only clearing byte 0 -- leaving
    // whichever palette had just been DMA'd in's own native color-0 high
    // byte (blue channel) intact, which is what was producing a
    // persistent blue tint/backdrop instead of true black.
    bus_.Write8(0x7F9200, 0x00);
    bus_.Write8(0x7F9201, 0x00);
}

void Boot::UploadGraphicsAndTilemaps(uint8_t mode) {
    if (!hasTitleScreenAssets_) {
        return; // Nothing extracted yet -- see SetTitleScreenAssets.
    }
    const TitleScreenAssets& a = titleScreenAssets_;
    if (mode == 0) {
        // CODE_0085BE.
        SetVRAMAddress(0x0000);
        WriteVRAMBytes(a.titleScreenGfxSection1.data(), a.titleScreenGfxSection1.size());
        WriteVRAMBytes(a.titleScreenGfxSection2.data(), a.titleScreenGfxSection2.size()); // continues via auto-increment, no address reset.
        SetVRAMAddress(0x5000);
        WriteVRAMBytes(a.triangleTransitionalEffectGfx.data(), a.triangleTransitionalEffectGfx.size());
        SetVRAMAddress(0x6000);
        WriteVRAMBytes(a.splashScreenGfx.data(), a.splashScreenGfx.size());
        SetVRAMAddress(0x7000);
        WriteVRAMBytes(a.triangleTransitionalEffectTilemap.data(), a.triangleTransitionalEffectTilemap.size());
        SetVRAMAddress(0x7800);
        WriteVRAMBytes(a.titleScreenTilemap.data(), a.titleScreenTilemap.size());
    } else {
        // CODE_008643.
        SetVRAMAddress(0x0000);
        WriteVRAMBytes(a.boxArtGfxSection1.data(), a.boxArtGfxSection1.size());
        WriteVRAMBytes(a.boxArtGfxSection2.data(), a.boxArtGfxSection2.size()); // continues via auto-increment, no address reset.
        SetVRAMAddress(0x6C00);
        WriteVRAMBytes(a.triangleTransitionalEffectTilemap.data(), a.triangleTransitionalEffectTilemap.size());
        SetVRAMAddress(0x7000);
        // SMAS_BlankGameSelectScreenGFXFile_Main: fixed 2048 bytes of $00,
        // not extracted content -- see Tools/ExtractTitleScreenAssets.
        for (size_t i = 0; i < 2048; ++i) {
            bus_.Write8((i & 1) ? 0x2119 : 0x2118, 0x00);
        }
        SetVRAMAddress(0x7800);
        WriteVRAMBytes(a.gameSelectScreenTilemap.data(), a.gameSelectScreenTilemap.size());
    }
}

void Boot::UpdateVariousRegisters() {
    bus_.Write8(0x2101, oamSizeAndDataAreaDesignation_);
    bus_.Write16(0x2107, bg1And2AddressAndSize_); // BG1SC + BG2SC
    bus_.Write8(0x2109, bg3AddressAndSize_);
    bus_.Write8(0x210B, bg1And2TileDataDesignation_);

    // BGxHOFS/VOFS: two writes to the SAME port per hardware's shared
    // write-latch (low byte, then high byte) -- not Write16, since both
    // bytes target one address rather than adjacent ones.
    bus_.Write8(0x210D, static_cast<uint8_t>(layer1XPos_ & 0xFF));
    bus_.Write8(0x210D, static_cast<uint8_t>(layer1XPos_ >> 8));
    bus_.Write8(0x210E, static_cast<uint8_t>(layer1YPos_ & 0xFF));
    bus_.Write8(0x210E, static_cast<uint8_t>(layer1YPos_ >> 8));
    bus_.Write8(0x210F, static_cast<uint8_t>(layer2XPos_ & 0xFF));
    bus_.Write8(0x210F, static_cast<uint8_t>(layer2XPos_ >> 8));
    bus_.Write8(0x2110, static_cast<uint8_t>(layer2YPos_ & 0xFF));
    bus_.Write8(0x2110, static_cast<uint8_t>(layer2YPos_ >> 8));
    bus_.Write8(0x2111, static_cast<uint8_t>(layer3XPos_ & 0xFF));
    bus_.Write8(0x2111, static_cast<uint8_t>(layer3XPos_ >> 8));
    bus_.Write8(0x2112, static_cast<uint8_t>(layer3YPos_ & 0xFF));
    bus_.Write8(0x2112, static_cast<uint8_t>(layer3YPos_ >> 8));

    bus_.Write8(0x2132, fixedColorData1_);
    bus_.Write8(0x2132, fixedColorData2_);
    bus_.Write8(0x2132, fixedColorData3_);

    bus_.Write16(0x212C, mainAndSubScreenLayers_);     // TM + TS
    bus_.Write16(0x212E, mainAndSubScreenWindowMask_); // TMW + TSW
    bus_.Write16(0x2123, bgWindowMaskSettings_);       // W12SEL + W34SEL
    bus_.Write8(0x2125, objectAndColorWindowSettings_);
    bus_.Write16(0x2130, colorMathSettings_); // CGWSEL + CGADSUB
    bus_.Write16(0x2105, bgModeAndMosaic_);   // BGMODE + MOSAIC
}

void Boot::UploadDataDuringVBlank() {
    // CODE_00891D: checked first, matching the original's own order. Also
    // pre-empts the triangle-transition branch below (its own STZ of the
    // same pointer in the original), and returns immediately -- the
    // original's own early RTS, skipping every other upload this frame.
    if (gameSelectUploadFileSelectGfxFlag_) {
        SetVRAMAddress(0x6C00);
        WriteVRAMBytes(titleScreenAssets_.fileSelectGfx.data(), kFileSelectGfxDmaSize);
        gameSelectUploadFileSelectGfxFlag_ = false;
        triangleTransitionEffectPending_ = false;
        return;
    }

    // CODE_008941: fixed VRAM destination ($5000 during the title screen,
    // $7000 otherwise -- USA/E/J1/J2 branch), sliding source offset from
    // triangleTransitionEffectOffset_ (see its own comment in Boot.h).
    if (triangleTransitionEffectPending_) {
        SetVRAMAddress(gameMode_ == 0 ? 0x5000 : 0x7000);
        WriteVRAMBytes(&titleScreenAssets_.triangleTransitionalEffectGfx[triangleTransitionEffectOffset_],
                       kTriangleTransitionEffectDmaSize);
        triangleTransitionEffectPending_ = false;
    }

    if (titleScreenUpdateTilemapFlag_) {
        SetVRAMAddress(0x7800);
        WriteVRAMBytes(titleScreenTilemapBuffer_.data(), titleScreenTilemapBuffer_.size());
        titleScreenUpdateTilemapFlag_ = false;
    }

    if (updateEntirePaletteFlag_) {
        bus_.Write8(0x2121, 0x00); // CGADD: start at CGRAM color 0.
        for (uint32_t i = 0; i < 0x200; ++i) {
            bus_.Write8(0x2122, bus_.Read8(0x7F9200 + i)); // RAM_SMAS_Global_PaletteMirror
        }
        updateEntirePaletteFlag_ = false;
    }

    // OAM flush: unconditional every frame in the original. $2102/$2103
    // reset the OAM address to 0, then 544 sequential $2104 writes cover
    // both the low table (oamBuffer_, 512 bytes) and the high table
    // (upperOAMBuffer_, 32 bytes) in one sweep -- matches Soup::PPU's own
    // unified 272-word OAM address space (WriteOAMPort's `% 272`).
    bus_.Write8(0x2102, 0x00);
    bus_.Write8(0x2103, 0x00);
    for (uint8_t byte : oamBuffer_) {
        bus_.Write8(0x2104, byte);
    }
    for (uint8_t byte : upperOAMBuffer_) {
        bus_.Write8(0x2104, byte);
    }

    ProcessStripeUploads();
}

void Boot::PlaySoundEffectsAndMusic() {
    // ROUTINE_SMAS_PlaySoundEffectsAndMusic (Routine_Macros_SMAS.asm line
    // 711). Each port: a pending nonzero request is written out and
    // remembered; with nothing pending, the port is cleared to 0 only once
    // the engine has echoed the remembered value back (i.e. accepted it)
    // -- the engine reacts to port changes, so this is what lets the same
    // command be sent twice in a row. Music (port 2) remembers only real
    // tracks, not the >= $F0 control codes.
    uint8_t music = musicCh1_;
    if (music != 0) {
        bus_.Write8(0x2142, music);
        if (music < 0xF0) { // !Define_SMB1_LevelMusic_StopMusicCommand
            musicRegisterBackup_ = music;
        }
    } else if (bus_.Read8(0x2142) == musicRegisterBackup_) { // CODE_008865
        bus_.Write8(0x2142, 0);
    }

    auto flushSoundChannel = [this](uint8_t pending, uint8_t& backup, uint16_t port) {
        if (pending != 0 || bus_.Read8(port) == backup) {
            bus_.Write8(port, pending);
            backup = pending;
        }
    };
    flushSoundChannel(soundCh1_, soundCh1Backup_, 0x2140); // CODE_00881F
    flushSoundChannel(soundCh2_, soundCh2Backup_, 0x2141); // CODE_008832
    flushSoundChannel(soundCh3_, soundCh3Backup_, 0x2143); // CODE_008845

    musicCh1_ = 0;
    soundCh1_ = 0;
    soundCh2_ = 0;
    soundCh3_ = 0;
}

void Boot::VerifySaveDataIsValid() {
    // SRAM_SMAS_Global_EnableSMASDebugModeFlag = 0: TODO, needs a debug-
    // mode concept in this port first.

    if (bus_.SRAMSize() < 0x2000) {
        return; // no SRAM allocated yet -- nothing to validate
    }
    uint8_t* sram = bus_.SRAMData();

    // ValidSaveData1Lo/Hi ($700002) == $9743 and ValidSaveData2Lo/Hi
    // ($701FFC) == $5321 (both little-endian) -- see the
    // smas_sram_save_layout memory note.
    bool valid = sram[0x0002] == 0x43 && sram[0x0003] == 0x97 &&
                 sram[0x1FFC] == 0x21 && sram[0x1FFD] == 0x53;

    // SRAM_SMAS_Global_SaveFileBaseOffset ($700010): base of the 16
    // (file x subgame) chunks, walked as one continuous run of bytes --
    // matches CODE_008CC7/CODE_008D41 indexing X as a plain running offset
    // rather than recomputing file*0x120+subgameOffset each iteration
    // (the two are equivalent since kSaveChunkSizes[0..3] sums to exactly
    // 0x120, one file's stripe, every 4 chunks).
    constexpr uint32_t kSaveFileBaseOffset = 0x0010;

    if (!valid) {
        // CODE_008C88: SMAS_InitializeSelectedRAM_Main over the whole SRAM
        // bank, then unconditionally repair all 16 chunks (no checksum
        // check on this path -- CODE_008C9D just loops X=0..15).
        std::memset(sram, 0, bus_.SRAMSize());
        uint32_t offset = kSaveFileBaseOffset;
        for (int chunk = 0; chunk < 16; ++chunk) {
            int subgame = chunk & 3;
            RepairSaveFileChunk(sram, offset, subgame);
            offset += kSaveChunkSizes[subgame];
        }
        sram[0x0002] = 0x43;
        sram[0x0003] = 0x97;
        sram[0x1FFC] = 0x21;
        sram[0x1FFD] = 0x53;
        return;
    }

    // CODE_008CBF/CODE_008CC7: verify each of the 16 chunks already in
    // SRAM, repairing only the ones that fail. A chunk is valid when the
    // 16-bit sum of its (size-2) data bytes plus its own trailing 16-bit
    // checksum comes out to 0 mod 65536 -- RepairSaveFileChunk is what
    // establishes that invariant when writing a chunk.
    uint32_t offset = kSaveFileBaseOffset;
    for (int chunk = 0; chunk < 16; ++chunk) {
        int subgame = chunk & 3;
        uint16_t size = kSaveChunkSizes[subgame];
        uint16_t dataSize = static_cast<uint16_t>(size - 2);
        uint16_t sum = 0;
        for (uint16_t i = 0; i < dataSize; ++i) {
            sum = static_cast<uint16_t>(sum + sram[offset + i]);
        }
        uint16_t storedChecksum = static_cast<uint16_t>(
            sram[offset + dataSize] | (sram[offset + dataSize + 1] << 8));
        sum = static_cast<uint16_t>(sum + storedChecksum);
        if (sum != 0) {
            RepairSaveFileChunk(sram, offset, subgame);
        }
        offset += size;
    }
}

void Boot::RepairSaveFileChunk(uint8_t* sram, uint32_t sramOffset, int subgame) {
    if (!hasPremadeSaveFileData_) {
        return; // nothing to repair from yet -- see SetPremadeSaveFileData.
    }
    uint16_t size = kSaveChunkSizes[subgame];
    uint16_t dataSize = static_cast<uint16_t>(size - 2);
    uint16_t srcOffset = kSaveChunkOffsets[subgame];

    uint16_t sum = 0;
    for (uint16_t i = 0; i < dataSize; ++i) {
        uint8_t b = premadeSaveFileData_[srcOffset + i];
        sram[sramOffset + i] = b;
        sum = static_cast<uint16_t>(sum + b);
    }
    uint16_t checksum = static_cast<uint16_t>(0 - sum);
    sram[sramOffset + dataSize] = static_cast<uint8_t>(checksum & 0xFF);
    sram[sramOffset + dataSize + 1] = static_cast<uint8_t>((checksum >> 8) & 0xFF);
}

void Boot::PollJoypadInputs() {
    // STZ REGISTER_JoypadSerialPort1 ($4016): the original's classic-
    // style joypad strobe register. Preserved for register-write fidelity
    // even though nothing in libSoup's auto-joypad-read path (which is
    // what Soup::Input actually implements) reads it.
    bus_.Write8(0x4016, 0x00);

    // Same "newly pressed = raw AND NOT previous" edge detection as the
    // original, just computed on the combined 16-bit value instead of
    // separate high/low bytes -- an 8-bit-CPU width artifact the
    // original's two near-identical copies of this logic (once per byte)
    // don't need replicating here.
    uint16_t rawP1 = input_.ControllerState(0);
    pressedP1_ = static_cast<uint16_t>(rawP1 & ~previousHeldP1_);
    previousHeldP1_ = rawP1;
    heldP1_ = rawP1;

    uint16_t rawP2 = input_.ControllerState(1);
    pressedP2_ = static_cast<uint16_t>(rawP2 & ~previousHeldP2_);
    previousHeldP2_ = rawP2;
    heldP2_ = rawP2;
}

void Boot::ResetSpriteOAM() {
    for (int i = 0; i < 128; ++i) {
        oamBuffer_[i * 4 + 0] = 0x00; // XDisp
        oamBuffer_[i * 4 + 1] = 0xF0; // YDisp -- off the visible 224-line screen
    }
}

void Boot::RunCurrentGameMode() {
    switch (gameMode_) {
        case 0: GameMode00_SplashAndTitleScreen(); break;
        case 1: GameMode01_InitializeGameSelectScreen(); break;
        case 2: GameMode02_GameSelectScreen(); break;
        case 3: GameMode03_InitializeEraseFileMenu(); break;
        case 4: GameMode04_ShowEraseFileMenu(); break;
        case 5: GameMode05_CloseEraseFileMenu(); break;
        case 6: GameMode06_FadeOutAfterGameSelect(); break;
        case 7: GameMode07_InitializeSelectedGame(); break;
        case 8: GameMode08_LoadSelectedGame(); break;
        case 9: GameMode09_LoadGameDemo(); break;
        default: break; // DATA_0080A6/B1/BC's unused mode-10 null slot
    }
}

void Boot::GameMode00_SplashAndTitleScreen() {
    switch (titleScreenState_) {
        case 0x00: IntroProcess00_InitializeSplashScreen(); break;
        case 0x01: IntroProcess01_FadeIntoSplashScreen(); break;
        case 0x02: IntroProcess02_ShowSplashScreen(); break;
        case 0x03: IntroProcess03_FadeOutToAndInitializeTitleScreen(); break;
        case 0x04: IntroProcess04_FadeIntoTitleScreen(); break;
        case 0x05: IntroProcess05_CharacterChatterOnTitleScreen(); break;
        case 0x06: case 0x07: case 0x08: case 0x09:
            IntroProcessPauseTitleScreen();
            break;
        case 0x0A: IntroProcess0A_PlayTitleScreenMusic(); break;
        case 0x0B: IntroProcess0B_Unknown(); break;
        case 0x0C: case 0x0E: case 0x10: case 0x12:
            IntroProcessTurnOnTitleScreenLights();
            break;
        case 0x0D: case 0x0F: case 0x11: case 0x13:
            IntroProcessTurnOffTitleScreenLights();
            break;
        case 0x14: case 0x15: case 0x16: case 0x17: case 0x18:
            IntroProcessPauseTitleScreen();
            break;
        case 0x19: IntroProcess19_ResumeChattering(); break;
        case 0x1A: IntroProcess1A_CharacterChatterOnTitleScreenAgain(); break;
        case 0x1B: IntroProcess1B_CharactersForgetToPause(); break;
        case 0x1C: IntroProcess1C_CharactersRealizeLightsAreOn(); break;
        case 0x1D: IntroProcess1D_FadeOutToDemo(); break;
        case 0x1E: IntroProcess1E_PlayerPressedStart(); break;
        case 0x1F: IntroProcess1F_FadeOutToGameSelectionScreen(); break;
        default: break; // unused table slot.
    }

    if (titleScreenState_ < 0x04) {
        return;
    }
    TitleScreenLogoGFXRt();

    if (titleScreenState_ < 0x05 || titleScreenState_ >= 0x1E) {
        return;
    }

    // Sticky Start-button latch: ORing the previous flag value back in
    // before re-masking to the Start bit is what makes this stay set once
    // pressed, rather than resetting every frame Start isn't held.
    uint16_t held = static_cast<uint16_t>(heldP1_ | heldP2_);
    titleScreenStartButtonPressed_ = static_cast<uint8_t>(
        ((held & Soup::Input::kStart) != 0 || titleScreenStartButtonPressed_ != 0) ? 1 : 0);
    if (titleScreenStartButtonPressed_ == 0) {
        return;
    }

    // Non-J-region branch: DMA the Light palette in, set the (buggy-on-
    // retail-USA, per Misc_Defines_SMAS.asm's own comment) FixedColorData
    // values, reinitialize the title tilemap buffer, and jump straight to
    // IntroProcess1E.
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    fixedColorData1_ = 0x25; // Define_SMAS_TitleScreen_BGFixedColorData1 (USA)
    fixedColorData2_ = 0x4D; // Define_SMAS_TitleScreen_BGFixedColorData2 (USA)
    fixedColorData3_ = 0x95; // Define_SMAS_TitleScreen_BGFixedColorData3 (USA)
    updateEntirePaletteFlag_ = true;
    InitializeTitleScreenTilemap();
    titleScreenPhaseTimer_ = 0x50;
    splashScreenPaletteAnimationTimer_ = 0x0C;
    splashScreenPaletteAnimationIndex_ = 0;
    titleScreenState_ = 0x1E;
    // USA/E arm: cut the music and play the "Correct" chime; the menu
    // fade-out SFX comes from IntroProcess1E once its $50-frame timer runs
    // out. (J1/J2 queue SMASMenuFadeOut on SoundCh3 here instead -- an
    // earlier translation had taken that arm, so Start played the fade-out
    // twice and never the chime.)
    soundCh1_ = 0x11; // Define_SMAS_Sound0060_TurnOffMusic
    soundCh3_ = 0x29; // Define_SMAS_Sound0063_Correct
}

void Boot::IntroProcess00_InitializeSplashScreen() {
    // SMAS_IntroProcessXX_InitializeAndFadeIntoSplashScreen_Main's "Main:"
    // entry. SRAM_SMAS_Global_RunningDemoFlag = 0 and
    // TriangleTransitionEffectPtrBank = 0: no demo/transition-effect
    // system exists yet in this port, harmless to skip.
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    mainAndSubScreenLayers_ = static_cast<uint16_t>((mainAndSubScreenLayers_ & 0xFF00) | 0x10);
    colorMathSettings_ = static_cast<uint16_t>((colorMathSettings_ & 0x00FF) | (0x20 << 8));
    updateEntirePaletteFlag_ = true;
    screenDisplayRegister_ = 0;
    titleScreenState_ = 0x01;
    IntroProcess01_FadeIntoSplashScreen(); // IntroProcess01Entry: falls straight through, same frame.
}

void Boot::IntroProcess01_FadeIntoSplashScreen() {
    // SMAS_IntroProcessXX_InitializeAndFadeIntoSplashScreen_IntroProcess01Entry.
    SplashScreenGFXRt();
    ++screenDisplayRegister_;
    if (screenDisplayRegister_ == 0x0F) { // ScreenDisplayRegister_MaxBrightness0F
        ++titleScreenState_;
    }
}

void Boot::IntroProcess02_ShowSplashScreen() {
    if (splashScreenDisplayTimer_ == 0x61) {
        soundCh3_ = 0x01; // Define_SMAS_Sound0063_Coin
        splashScreenDisplayMarioCoinShineFlag_ = 0x01; // reuses the sound ID's nonzero-ness as a flag, per the original.
        splashScreenPaletteAnimationTimer_ = 0x02;
        splashScreenPaletteAnimationIndex_ = 0;
    }
    SplashScreenGFXRt();
    if (splashScreenDisplayMarioCoinShineFlag_ != 0) {
        HandleSplashScreenMarioCoinShine();
    }
    --splashScreenDisplayTimer_;
    if (splashScreenDisplayTimer_ != 0) {
        return;
    }
    ++titleScreenState_;
    // RAM_SMAS_SplashScreen_UnknownRAM00001D/000021: not translated -- no
    // reader found for either yet.
    IntroProcess03_FadeOutToAndInitializeTitleScreen(); // tail call, same frame, matching the original's BRA/JMP.
}

void Boot::IntroProcess03_FadeOutToAndInitializeTitleScreen() {
    // The dead "ADDR_009C70" checksum block ahead of this Main: in the
    // disassembly (non-J ROMs only) is explicitly commented there as
    // unused/unreachable -- skipped entirely, consistent with this
    // project's policy of not relying on or replicating anti-piracy checks.
    splashScreenPaletteAnimationTimer_ = 0;
    splashScreenDisplayMarioCoinShineFlag_ = 0x01;
    SplashScreenGFXRt();
    // DEC ScreenDisplayRegister; BNE CODE_009AB3 -- and CODE_009AB3 is an
    // RTS, so this is one brightness step per frame, leaving until it
    // reaches 0: the splash screen's 15-frame fade-out (a Mesen trace of
    // the real ROM has state $03 spanning frames 193-207). An earlier
    // translation misread the BNE as a same-frame spin and dropped straight
    // to 0, cutting to black instead of fading.
    --screenDisplayRegister_;
    if (screenDisplayRegister_ != 0) {
        return;
    }
    // Force blank while the title tilemap/palette/VRAM go in (the original
    // writes $80 to the register and its mirror here); the mirror is
    // zeroed again below before the fade-in starts.
    bus_.Write8(0x2100, 0x80);
    InitializeTitleScreenTilemap();
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteDark.data(),
                            titleScreenAssets_.titleScreenPaletteDark.size());
        SetVRAMAddress(0x6000);
        WriteVRAMBytes(titleScreenAssets_.titleScreenTextGfx.data(), titleScreenAssets_.titleScreenTextGfx.size());
    }
    mainAndSubScreenLayers_ = static_cast<uint16_t>(0x02 | (0x11 << 8));
    colorMathSettings_ = static_cast<uint16_t>(0x02 | (0x20 << 8));
    fixedColorData1_ = 0x21; // Define_SMAS_TitleScreen_BGFixedColorData1 -- USA retail value (see Misc_Defines_SMAS.asm's "glitch" comment).
    fixedColorData2_ = 0x49;
    fixedColorData3_ = 0x91;
    soundCh1_ = 0x3E; // Define_SMAS_Sound0060_RandomChatter
    updateEntirePaletteFlag_ = true;
    screenDisplayRegister_ = 0;
    ++titleScreenState_;
    IntroProcess04_FadeIntoTitleScreen(); // IntroProcess04Entry: falls straight through, same frame (no RTS in between).
}

void Boot::IntroProcess04_FadeIntoTitleScreen() {
    // SMAS_IntroProcessXX_FadeOutToAndInitializeTitleScreen_IntroProcess04Entry.
    ++screenDisplayRegister_;
    if (screenDisplayRegister_ != 0x0F) { // ScreenDisplayRegister_MaxBrightness0F
        return;
    }
    titleScreenPhaseTimer_ = 0x011A;
    ++titleScreenState_;
}

void Boot::IntroProcess05_CharacterChatterOnTitleScreen() {
    if (titleScreenPhaseTimer_ >= 0x20) {
        HandleTitleScreenCharactersAnimation();
    }
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    InitializeTitleScreenTilemap();
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    fixedColorData1_ = 0x25; // Define_SMAS_TitleScreen_BGFixedColorData1 (USA)
    fixedColorData2_ = 0x4D;
    fixedColorData3_ = 0x95;
    updateEntirePaletteFlag_ = true;
    titleScreenPhaseTimer_ = 0x0445;
    // RAM_SMAS_TitleScreen_FrameToRestartLogoPaletteAnimationLo, non-J1/J2
    // branch: (phaseTimer>>1)+0x10 (Routine_Macros_SMAS.asm:5591-5599) --
    // was missing entirely (found 2026-09-17). Without it,
    // HandleTitleLogoShineAnimation's "sweep finished, waiting to restart"
    // check compares titleScreenPhaseTimer_ against a stale/default 0,
    // which this state's own large countdown never matches -- so once the
    // shine ramp finishes its first pass during the later "lights on/off"
    // states (0x0C-0x12, which run before IntroProcess1B ever sets this
    // field for real), it gets stuck frozen on whatever colors that pass
    // ended on instead of restarting, until IntroProcess1B finally
    // computes a real value.
    frameToRestartLogoPaletteAnimationLo_ = static_cast<uint16_t>((titleScreenPhaseTimer_ >> 1) + 0x10);
    ++titleScreenState_;
    soundCh1_ = 0x11; // Define_SMAS_Sound0060_TurnOffMusic
}

void Boot::IntroProcessPauseTitleScreen() {
    // Shared by states 06-09 and 14-18 (SMAS_IntroProcessXX_PlayTitleScreenMusicOrPause's
    // "PauseEntry" label in the original): every one of those slots is a
    // pure one-frame wait.
    ++titleScreenState_;
}

void Boot::IntroProcess0A_PlayTitleScreenMusic() {
    UploadMainSampleDataTitleScreenEntry();
    musicCh1_ = 0x01; // Define_SMB1_MenuMusic_TitleScreen
    ++titleScreenState_;
}

void Boot::IntroProcess0B_Unknown() {
    HandleTitleLogoShineAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    InitializeTitleScreenTilemap();
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteDark.data(),
                            titleScreenAssets_.titleScreenPaletteDark.size());
    }
    fixedColorData1_ = 0x21; // USA retail ("glitch") values, same as IntroProcess03.
    fixedColorData2_ = 0x49;
    fixedColorData3_ = 0x91;
    updateEntirePaletteFlag_ = true;
    titleScreenPhaseTimer_ = 0x0002;
    ++titleScreenState_;
}

void Boot::IntroProcessTurnOnTitleScreenLights() {
    // Shared by states 0C, 0E, 10, 12.
    HandleTitleLogoShineAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    titleScreenPhaseTimer_ = 0x0004;
    fixedColorData1_ = 0x25; // Define_SMAS_TitleScreen_BGFixedColorData1 (USA)
    fixedColorData2_ = 0x4D;
    fixedColorData3_ = 0x95;
    updateEntirePaletteFlag_ = true;
    ++titleScreenState_;
}

void Boot::IntroProcessTurnOffTitleScreenLights() {
    // Shared by states 0D, 0F, 11, 13.
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteDark.data(),
                            titleScreenAssets_.titleScreenPaletteDark.size());
    }
    titleScreenPhaseTimer_ = 0x0002;
    if (titleScreenState_ == 0x13) {
        soundCh1_ = 0x11; // Define_SMAS_Sound0060_TurnOffMusic
    }
    updateEntirePaletteFlag_ = true;
    ++titleScreenState_;
    fixedColorData1_ = 0x21; // USA retail ("glitch") values, same as IntroProcess03/0B.
    fixedColorData2_ = 0x49;
    fixedColorData3_ = 0x91;
}

void Boot::IntroProcess19_ResumeChattering() {
    HandleTitleScreenCharactersAnimation();
    UploadRandomTitleScreenChatteringSample();
    titleScreenPhaseTimer_ = 0x00FA;
}

void Boot::IntroProcess1A_CharacterChatterOnTitleScreenAgain() {
    HandleTitleScreenCharactersAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    splashScreenPaletteAnimationTimer_ = 0x60;
    splashScreenPaletteAnimationIndex_ = 0;
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    titleScreenPhaseTimer_ = 0x003E;
    fixedColorData1_ = 0x25; // Define_SMAS_TitleScreen_BGFixedColorData1 (USA)
    fixedColorData2_ = 0x4D;
    fixedColorData3_ = 0x95;
    updateEntirePaletteFlag_ = true;
    ++titleScreenState_;
}

void Boot::IntroProcess1B_CharactersForgetToPause() {
    HandleTitleLogoShineAnimation();
    HandleTitleScreenCharactersAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    if (hasTitleScreenAssets_) {
        DMAPaletteToMirror(titleScreenAssets_.titleScreenPaletteLight.data(),
                            titleScreenAssets_.titleScreenPaletteLight.size());
    }
    fixedColorData1_ = 0x25; // Define_SMAS_TitleScreen_BGFixedColorData1 (USA)
    fixedColorData2_ = 0x4D;
    fixedColorData3_ = 0x95;
    titleScreenPhaseTimer_ = 0x0390; // non-(SMASW_E|SMAS_E) branch value.
    // RAM_SMAS_TitleScreen_FrameToRestartLogoPaletteAnimationLo, non-J1/J2
    // branch: (phaseTimer>>1)+0x20, computed from the value just set above.
    frameToRestartLogoPaletteAnimationLo_ = static_cast<uint16_t>((titleScreenPhaseTimer_ >> 1) + 0x20);
    updateEntirePaletteFlag_ = true;
    titleScreenAnimationTimer4_ = 0x80;
    UploadMainSampleDataTitleScreenEntry();
}

void Boot::IntroProcess1C_CharactersRealizeLightsAreOn() {
    HandleTitleLogoShineAnimation();
    HandleExtraTitleScreenMarioAndYoshiAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    ++titleScreenState_;
    musicCh1_ = 0x80; // Define_SMAS_LevelMusic_MusicFade
}

void Boot::IntroProcess1D_FadeOutToDemo() {
    --screenDisplayRegister_;
    if (screenDisplayRegister_ != 0) {
        return;
    }
    UploadMainSampleData();
    titleScreenState_ = 0;
    gameMode_ = 0x09;
}

void Boot::IntroProcess1E_PlayerPressedStart() {
    HandleTitleLogoShineAnimation();
    --titleScreenPhaseTimer_;
    if (titleScreenPhaseTimer_ != 0) {
        return;
    }
    soundCh3_ = 0x40; // Define_SMAS_Sound0063_SMASMenuFadeOut
    ++titleScreenState_;
}

void Boot::IntroProcess1F_FadeOutToGameSelectionScreen() {
    if ((frameCounter_ & 1) != 0) {
        return; // LSR+BCS: the original only proceeds on even frame counts.
    }
    // Arm this frame's wipe-out source offset from the CURRENT
    // (pre-increment) index, then step it.
    triangleTransitionEffectOffset_ = kTriangleTransitionEffectOffsets[triangleTransitionEffectIndex_ / 2];
    triangleTransitionEffectPending_ = true;
    triangleTransitionEffectIndex_ = static_cast<uint16_t>(triangleTransitionEffectIndex_ + 2);
    if (triangleTransitionEffectIndex_ != 0x46) {
        return;
    }
    ++gameMode_;
    titleScreenState_ = 0;
    triangleTransitionEffectIndex_ = 0;
    // 16-bit store spanning ScreenDisplayRegister (low byte) and
    // OAMSizeAndDataAreaDesignation (high byte), matching the original's
    // adjacent-field trick (see UpdateVariousRegisters' own comment on
    // this pattern) -- pre-sets what GameMode01's InitializeCurrentGamemode(1)
    // call will set again itself once GameMode01 is translated.
    screenDisplayRegister_ = 0x80; // ScreenDisplayRegister_SetForceBlank
    oamSizeAndDataAreaDesignation_ = 0x00;
}

void Boot::SplashScreenGFXRt() {
    // 5 rows (Y=$50..$90 step $10) x 4 cols (X=$60..$90 step $10) = 20
    // 16x16 sprites, matching Tiles' 20 entries exactly.
    static constexpr std::array<uint8_t, 20> kTiles = {
        0x00, 0x02, 0x04, 0x06, 0x20, 0x22, 0x24, 0x26,
        0x08, 0x0A, 0x0C, 0x0E, 0x28, 0x2A, 0x2C, 0x2E,
        0x40, 0x42, 0x44, 0x46,
    };
    size_t spriteIndex = 0;
    for (uint16_t yPos = 0x50; yPos < 0xA0; yPos += 0x10) {
        for (uint16_t xPos = 0x60; xPos < 0xA0; xPos += 0x10) {
            oamBuffer_[spriteIndex * 4 + 0] = static_cast<uint8_t>(xPos);
            oamBuffer_[spriteIndex * 4 + 1] = static_cast<uint8_t>(yPos);
            oamBuffer_[spriteIndex * 4 + 2] = kTiles[spriteIndex];
            oamBuffer_[spriteIndex * 4 + 3] = 0x2E;
            oamTileSizeBuffer_[spriteIndex] = 0x02;
            ++spriteIndex;
        }
    }
}

void Boot::HandleSplashScreenMarioCoinShine() {
    // CODE_009EB1 (Routine_Macros_SMAS.asm:5233): `STA.l
    // SMAS_Global_PaletteMirror[$F6].LowByte,x` -- $F6/$FD are COLOR
    // indices into the labeled palette-mirror array, not raw byte
    // offsets, so they need *2 to become byte addresses (colors
    // $F6-$F8 and $FD-$FF, both inside the coin sprite's own OBJ
    // palette group 7 / $F0-$FF). Missing that *2 (found 2026-09-17)
    // meant this was writing into unrelated BG-palette colors
    // ~$7B-$81 instead of the coin's actual palette, so the shine
    // never visibly did anything.
    size_t offset = static_cast<size_t>(splashScreenPaletteAnimationIndex_) * 6;
    for (int i = 0; i < 6; ++i) {
        bus_.Write8(0x7F9200 + 0xF6 * 2 + static_cast<uint32_t>(i), kSplashCoinShineColorsA[offset + static_cast<size_t>(i)]);
        bus_.Write8(0x7F9200 + 0xFD * 2 + static_cast<uint32_t>(i), kSplashCoinShineColorsB[offset + static_cast<size_t>(i)]);
    }
    updateEntirePaletteFlag_ = true;
    --splashScreenPaletteAnimationTimer_;
    if (splashScreenPaletteAnimationTimer_ != 0) {
        return;
    }
    ++splashScreenPaletteAnimationIndex_;
    if (splashScreenPaletteAnimationIndex_ >= 4) {
        splashScreenPaletteAnimationIndex_ = 0;
        splashScreenPaletteAnimationTimer_ = 0;
        splashScreenDisplayMarioCoinShineFlag_ = 0;
        return;
    }
    splashScreenPaletteAnimationTimer_ = 0x02; // ShineAnimationTimer is $02 x4 for USA/E/J1/J2.
}

void Boot::TitleScreenLogoGFXRt() {
    uint8_t xPos = 0x48; // non-SMASW_E branch (USA and others).
    for (int i = 0; i < 7; ++i) {
        // "OAMBuffer[$60].XDisp,Y" indexes sprite $60 (96 decimal) directly,
        // not a byte offset needing /4 -- confirmed 2026-09-18 via a real
        // emulator's live sprite debugger: sprite index 96 is exactly this
        // loop's first sprite (X=72, Y=200, tile $C0), showing the real
        // "(c)" copyright glyph. This bug meant these 7 sprites landed at
        // indices 24-30 instead, which DrawTitleScreenLogoTiles's first
        // loop (indices 0-39) then overwrote every single call -- so they
        // never actually reached the screen. See the
        // smas_gamemode00_title_screen memory note.
        size_t spriteIndex = 0x60 + static_cast<size_t>(i);
        oamBuffer_[spriteIndex * 4 + 0] = xPos;
        oamBuffer_[spriteIndex * 4 + 1] = 0xC8;
        // USA/E branch: TYA;LSR;ORA #$C0, where Y is the OAM byte offset (4*i).
        oamBuffer_[spriteIndex * 4 + 2] = static_cast<uint8_t>((i * 2) | 0xC0);
        oamBuffer_[spriteIndex * 4 + 3] = 0x22;
        oamTileSizeBuffer_[spriteIndex] = 0x02;
        xPos = static_cast<uint8_t>(xPos + 0x10);
    }
    DrawTitleScreenLogoTiles();
}

void Boot::DrawTitleScreenLogoTiles() {
    size_t spriteIndex = 0;
    for (const LogoSpriteDesc& d : kTitleLogoSprites) {
        oamBuffer_[spriteIndex * 4 + 0] = static_cast<uint8_t>(d.x - 8); // SEC;SBC #$08 in the original.
        oamBuffer_[spriteIndex * 4 + 1] = d.y;
        oamBuffer_[spriteIndex * 4 + 2] = d.tile;
        oamBuffer_[spriteIndex * 4 + 3] = d.attr;
        oamTileSizeBuffer_[spriteIndex] = 0x02; // large (16x16).
        ++spriteIndex;
    }
    // label_00A167 bumps Y/ScratchRAM00 at the TOP of each iteration, so the
    // small sprites occupy OAM 41-71 and index 40 is left untouched
    // (confirmed by a live OAM dump: sprite 40 sits at its ResetSpriteOAM
    // default, the "TM" run starts at 41).
    ++spriteIndex;
    for (const LogoSpriteDesc& d : kTitleLogoTrademarkSprites) {
        oamBuffer_[spriteIndex * 4 + 0] = static_cast<uint8_t>(d.x - 8);
        oamBuffer_[spriteIndex * 4 + 1] = d.y;
        oamBuffer_[spriteIndex * 4 + 2] = d.tile;
        oamBuffer_[spriteIndex * 4 + 3] = d.attr;
        oamTileSizeBuffer_[spriteIndex] = 0x00; // small (8x8).
        ++spriteIndex;
    }
}

void Boot::InitializeTitleScreenTilemap() {
    if (hasTitleScreenAssets_) {
        titleScreenTilemapBuffer_ = titleScreenAssets_.titleScreenTilemap;
    }
    titleScreenAnimationTimer1_ = 0x0B;
    titleScreenAnimationTimer2_ = 0x08;
    titleScreenAnimationTimer3_ = 0x10;
    titleScreenAnimationTimer4_ = 0x20;
    titleScreenUpdateTilemapFlag_ = true;
    titleScreenAnimationTimer5_ = 0;
    splashScreenPaletteAnimationTimer_ = 0x60;
    splashScreenPaletteAnimationIndex_ = 0;
}

void Boot::WriteToTitleScreenBuffer(const uint16_t* data, uint16_t rowBase) {
    // SMAS_WriteToTitleScreenBuffer_Main (Routine_Macros_SMAS.asm:2830): a
    // 0 word does `ScratchRAM04 += $40` and reloads X from it -- every row
    // restarts at the SAME column as the first, one tilemap row down. An
    // earlier translation here added $40 to the running write offset
    // instead, shifting each successive row right by the previous row's
    // width (cascading diagonally, wrapping to the next row's left edge) --
    // confirmed against a live Mesen dump of the real ROM's tilemap buffer
    // (Peach's frame-1 rows at +$392/+$3D2/+$412, Bowser's at +$40E/+$44E/
    // +$48E/+$4CE: base + n*$40, not base + widths).
    uint16_t destOffset = rowBase;
    for (size_t i = 0;; ++i) {
        uint16_t word = data[i];
        if (word & 0x8000) {
            break; // terminator.
        }
        if (word == 0) {
            rowBase = static_cast<uint16_t>(rowBase + 0x40);
            destOffset = rowBase;
            continue;
        }
        titleScreenTilemapBuffer_[destOffset] = static_cast<uint8_t>(word & 0xFF);
        titleScreenTilemapBuffer_[destOffset + 1] = static_cast<uint8_t>(word >> 8);
        destOffset = static_cast<uint16_t>(destOffset + 2);
    }
}

void Boot::AnimateTitleScreenLuigiHead() {
    static constexpr uint16_t kFrame0[] = {0x01D6, 0x01D7, 0x01D8, 0x0000, 0x01D9, 0x01DA, 0x01DB, 0x01DC, 0x0000,
                                            0x01DD, 0x01DE, 0x01DF, 0x0240, 0x0000, 0x01E0, 0x01E1, 0x01E2, 0xFFFF};
    static constexpr uint16_t kFrame1and3[] = {0x0111, 0x0112, 0x0113, 0x0000, 0x0121, 0x0122, 0x0123, 0x0124, 0x0000,
                                                0x0106, 0x0107, 0x0108, 0x0109, 0x0000, 0x0116, 0x0117, 0x0118, 0xFFFF};
    static constexpr uint16_t kFrame2[] = {0x01E3, 0x01E4, 0x01E5, 0x0000, 0x01E6, 0x01E7, 0x01E8, 0x01E9, 0x0000,
                                            0x01EA, 0x01EB, 0x01EC, 0x01ED, 0x0000, 0x01EE, 0x01EF, 0x01F0, 0xFFFF};
    static const uint16_t* const kFrames[4] = {kFrame0, kFrame1and3, kFrame2, kFrame1and3};
    WriteToTitleScreenBuffer(kFrames[luigisHeadAnimationIndex_ & 0x03], 0x03A6);
    ++luigisHeadAnimationIndex_;
}

void Boot::AnimateTitleScreenLuigiArm() {
    // Confirmed against the disassembly's own per-frame jump table
    // (Routine_Macros_SMAS.asm:1940-1950 -> LuigiArm:'s three separate data
    // blocks at line 9535): frames 0-1, 2-5+7-10, and 6 are three genuinely
    // distinct tile sets, not two -- an earlier pass here had wrongly
    // collapsed frames 0-1's data across the whole 0-5,7-10 range.
    static constexpr uint16_t kFrame0and1[] = {0x0115, 0x0000, 0x0125, 0x0126, 0x0000, 0x0105, 0x010A, 0xFFFF};
    static constexpr uint16_t kFrame2to10[] = {0x01F1, 0x0000, 0x01F2, 0x01F3, 0x0000, 0x01F4, 0x01F5, 0xFFFF};
    static constexpr uint16_t kFrame6[] = {0x01F6, 0x0000, 0x01F7, 0x01F8, 0x0000, 0x01F9, 0x01FA, 0xFFFF};
    static const uint16_t* const kFrames[11] = {kFrame0and1,  kFrame0and1,  kFrame2to10, kFrame2to10, kFrame2to10,
                                                 kFrame2to10, kFrame6,      kFrame2to10, kFrame2to10, kFrame2to10,
                                                 kFrame2to10};
    WriteToTitleScreenBuffer(kFrames[luigisArmAnimationIndex_], 0x0464);
    ++luigisArmAnimationIndex_;
    if (luigisArmAnimationIndex_ >= 0x0B) {
        luigisArmAnimationIndex_ = 0;
    }
}

void Boot::AnimateTitleScreenPeach() {
    static constexpr uint16_t kFrame0[] = {0x0019, 0x001A, 0x001B, 0x001C, 0x0000, 0x0029, 0x002A, 0x002B,
                                            0x002C, 0x0000, 0x0039, 0x003A, 0x003B, 0x003C, 0xFFFF};
    static constexpr uint16_t kFrame1[] = {0x021A, 0x021B, 0x021C, 0x021D, 0x0000, 0x021E, 0x021F, 0x0220,
                                            0x0221, 0x0000, 0x0222, 0x0223, 0x0224, 0x0225, 0xFFFF};
    static const uint16_t* const kFrames[2] = {kFrame0, kFrame1};
    WriteToTitleScreenBuffer(kFrames[peachAnimationIndex_ & 0x01], 0x0392);
    ++peachAnimationIndex_;
}

void Boot::AnimateTitleScreenToad() {
    // USA/E/J1/J2 only -- SMASW's extra DATA_00B876 write + Yoshi-talking
    // call is out of scope.
    static constexpr uint16_t kFrame0[] = {0x010D, 0x010E, 0x010F, 0x0131, 0x0000, 0x011D, 0x011E, 0x011F, 0x0141, 0x0000,
                                            0x012D, 0x012E, 0x012F, 0x0151, 0x0000, 0x000D, 0x000E, 0x000F, 0x00E5, 0x0000,
                                            0x001D, 0x001E, 0x001F, 0x00F4, 0x0000, 0x002D, 0x002E, 0x002F, 0xFFFF};
    static constexpr uint16_t kFrame1[] = {0x0200, 0x0201, 0x0202, 0x0203, 0x0000, 0x0204, 0x0205, 0x0206, 0x0207, 0x0000,
                                            0x0208, 0x0209, 0x020A, 0x020B, 0x0000, 0x020C, 0x020D, 0x020E, 0x020F, 0x0000,
                                            0x0210, 0x0211, 0x0212, 0x0213, 0x0000, 0x002D, 0x0214, 0x0215, 0xFFFF};
    static const uint16_t* const kFrames[2] = {kFrame0, kFrame1};
    WriteToTitleScreenBuffer(kFrames[toadAnimationIndex_ & 0x01], 0x04EC);
    ++toadAnimationIndex_;
}

void Boot::AnimateTitleScreenBirdoClaw() {
    static constexpr uint16_t kFrame0[] = {0x0152, 0x0000, 0x0136, 0x0137, 0x0000, 0x0146, 0x0147, 0xFFFF};
    static constexpr uint16_t kFrame1[] = {0x019F, 0x0000, 0x01A0, 0x01A1, 0x0000, 0x01A2, 0x01A3, 0xFFFF};
    static const uint16_t* const kFrames[2] = {kFrame0, kFrame1};
    WriteToTitleScreenBuffer(kFrames[birdoClawAnimationIndex_ & 0x01], 0x04B4);
    ++birdoClawAnimationIndex_;
}

void Boot::AnimateTitleScreenBirdoTail() {
    static constexpr uint16_t kFrame0[] = {0x0139, 0x013A, 0x0000, 0x0149, 0x014A, 0x0000, 0x0159, 0x015A, 0xFFFF};
    static constexpr uint16_t kFrame1and3[] = {0x0139, 0x01A4, 0x0000, 0x01A5, 0x01A6, 0x0000, 0x0159, 0x01A7, 0xFFFF};
    static constexpr uint16_t kFrame2[] = {0x0139, 0x01A8, 0x0000, 0x01A9, 0x01AA, 0x0000, 0x0159, 0x01AB, 0xFFFF};
    static const uint16_t* const kFrames[4] = {kFrame0, kFrame1and3, kFrame2, kFrame1and3};
    WriteToTitleScreenBuffer(kFrames[birdoTailAnimationIndex_ & 0x03], 0x04FA);
    ++birdoTailAnimationIndex_; // USA/E/J1/J2 never resets this -- the &3 mask above is enough.
}

void Boot::AnimateTitleScreenPidgit() {
    static constexpr uint16_t kFrame0[] = {0x015B, 0x015C, 0x015D, 0x0000, 0x015E, 0x015F, 0x0160, 0x0161, 0x0000,
                                            0x0162, 0x0163, 0x0164, 0x0165, 0x0166, 0x0000, 0x0167, 0x0168, 0x0169,
                                            0x016A, 0x016B, 0xFFFF};
    static constexpr uint16_t kFrame1[] = {0x016C, 0x016D, 0x016E, 0x0000, 0x016F, 0x0170, 0x0171, 0x0172, 0x0000,
                                            0x0173, 0x0174, 0x0175, 0x0176, 0x0177, 0x0000, 0x0178, 0x0179, 0x017A,
                                            0x017B, 0x017C, 0xFFFF};
    static constexpr uint16_t kFrame2[] = {0x017D, 0x017E, 0x017F, 0x0000, 0x0180, 0x0181, 0x0182, 0x0183, 0x0000,
                                            0x0184, 0x0185, 0x0186, 0x0187, 0x0188, 0x0000, 0x0189, 0x018A, 0x018B,
                                            0x018C, 0x018D, 0xFFFF};
    static constexpr uint16_t kFrame3[] = {0x018E, 0x018F, 0x0190, 0x0000, 0x0191, 0x0192, 0x0193, 0x0194, 0x0000,
                                            0x0195, 0x0196, 0x0197, 0x0198, 0x0199, 0x0000, 0x019A, 0x019B, 0x019C,
                                            0x019D, 0x019E, 0xFFFF};
    static const uint16_t* const kFrames[4] = {kFrame0, kFrame1, kFrame2, kFrame3};
    WriteToTitleScreenBuffer(kFrames[pidgitAnimationIndex_ & 0x03], 0x00B2);
    ++pidgitAnimationIndex_;
}

void Boot::AnimateTitleScreenMarioHeadAndArm() {
    static constexpr uint16_t kFace0[] = {0x004C, 0x004D, 0x004E, 0x004F, 0x0000, 0x005C, 0x005D, 0x005E,
                                           0x005F, 0x0000, 0x006C, 0x006D, 0x006E, 0x006F, 0xFFFF}; // frames 0,4
    static constexpr uint16_t kFace1[] = {0x01B4, 0x01B5, 0x01B6, 0x01B7, 0x0000, 0x01B8, 0x01B9, 0x01BA,
                                           0x01BB, 0x0000, 0x01BC, 0x01BD, 0x01BE, 0x01BF, 0xFFFF}; // frames 1,3,5
    static constexpr uint16_t kFace2[] = {0x01C4, 0x01C5, 0x01C6, 0x01C7, 0x0000, 0x01C8, 0x01C9, 0x01CA,
                                           0x01CB, 0x0000, 0x01CC, 0x01CD, 0x01CE, 0x01CF, 0xFFFF}; // frames 2,6
    static constexpr uint16_t kFace7[] = {0x01C4, 0x01C5, 0x01C6, 0x01C7, 0x0000, 0x01C8, 0x01C9, 0x01CA,
                                           0x01D0, 0x0000, 0x01CC, 0x01CD, 0x01CE, 0x01D2, 0xFFFF}; // frames 7,8,9
    static const uint16_t* const kFaceFrames[10] = {kFace0, kFace1, kFace2, kFace1, kFace0,
                                                      kFace1, kFace2, kFace7, kFace7, kFace7};
    static constexpr uint16_t kHat0[] = {0x003D, 0x003E, 0x003F, 0xFFFF}; // frames 0,4
    static constexpr uint16_t kHat1[] = {0x01B1, 0x01B2, 0x01B3, 0xFFFF}; // frames 1,3,5
    static constexpr uint16_t kHat2[] = {0x01C1, 0x01C2, 0x01C3, 0xFFFF}; // frames 2,6,7,8,9
    static const uint16_t* const kHatFrames[10] = {kHat0, kHat1, kHat2, kHat1, kHat0, kHat1, kHat2, kHat2, kHat2, kHat2};

    uint8_t idx = mariosHeadAnimationIndex_;
    WriteToTitleScreenBuffer(kFaceFrames[idx], 0x0458);
    WriteToTitleScreenBuffer(kHatFrames[idx], 0x041A);

    if (idx == 0) {
        AnimateTitleScreenMarioArm();
        marioArmAnimationIndex_ = 0;
    } else if (idx >= 0x06) {
        AnimateTitleScreenMarioArm();
    }

    ++mariosHeadAnimationIndex_;
    if (mariosHeadAnimationIndex_ >= 0x0A) {
        mariosHeadAnimationIndex_ = 0;
    }
}

void Boot::AnimateTitleScreenMarioArm() {
    static constexpr uint16_t kRawWord[4] = {0x007F, 0x01D4, 0x01D4, 0x01D4}; // DATA_00B9C6, patched directly.
    static constexpr uint16_t kHand0[] = {0x0150, 0x0000, 0x013B, 0x0104, 0x0000, 0x013C, 0xFFFF};
    static constexpr uint16_t kHand1[] = {0x01D1, 0x0000, 0x01D3, 0x01D3, 0x0000, 0x01D5, 0xFFFF};
    static const uint16_t* const kHandFrames[4] = {kHand0, kHand1, kHand1, kHand1};

    uint8_t idx = marioArmAnimationIndex_ & 0x03;
    uint16_t raw = kRawWord[idx];
    titleScreenTilemapBuffer_[0x051E] = static_cast<uint8_t>(raw & 0xFF);
    titleScreenTilemapBuffer_[0x051F] = static_cast<uint8_t>(raw >> 8);
    WriteToTitleScreenBuffer(kHandFrames[idx], 0x04A0);
    ++marioArmAnimationIndex_;
}

void Boot::AnimateTitleScreenMarioEyes() {
    titleScreenTilemapBuffer_[0x045C] = 0xB0;
    titleScreenTilemapBuffer_[0x045D] = 0x01;
    titleScreenTilemapBuffer_[0x049C] = 0xC0;
    titleScreenTilemapBuffer_[0x049D] = 0x01;
}

void Boot::AnimateTitleScreenBowser() {
    static constexpr uint16_t kFrame0[] = {0x0037, 0x0038, 0x0000, 0x0047, 0x0048, 0x0049, 0x0000,
                                            0x0057, 0x0058, 0x0059, 0x0000, 0x0067, 0x0068, 0x0069, 0xFFFF}; // frames 0-2
    static constexpr uint16_t kFrame3and7[] = {0x0226, 0x0227, 0x0000, 0x0228, 0x0229, 0x022A, 0x0000,
                                                0x022B, 0x022C, 0x022D, 0x0000, 0x0067, 0x022F, 0x0230, 0xFFFF};
    static constexpr uint16_t kFrame4[] = {0x0231, 0x0232, 0x0000, 0x0233, 0x0234, 0x0235, 0x0000,
                                            0x0236, 0x0237, 0x0238, 0x0000, 0x0067, 0x023A, 0x023B, 0xFFFF}; // frames 4-6
    static const uint16_t* const kFrames[8] = {kFrame0, kFrame0, kFrame0, kFrame3and7,
                                                kFrame4, kFrame4, kFrame4, kFrame3and7};
    WriteToTitleScreenBuffer(kFrames[bowserAnimationIndex_], 0x040E);
    ++bowserAnimationIndex_;
    if (bowserAnimationIndex_ >= 0x08) {
        bowserAnimationIndex_ = 0;
    }
}

void Boot::HandleTitleScreenCharactersAnimation() {
    // SMAS_HandleTitleScreenCharactersAnimation_Main (Routine_Macros_SMAS.asm
    // line 1825), USA/E/J1/J2 (Bob-omb/Goomba/Birdo-eyes are J1/J2-only).
    --titleScreenAnimationTimer1_;
    if (titleScreenAnimationTimer1_ == 0) {
        AnimateTitleScreenLuigiArm();
        AnimateTitleScreenToad();
        AnimateTitleScreenBirdoTail();
        AnimateTitleScreenPidgit();
        AnimateTitleScreenMarioHeadAndArm();
        titleScreenAnimationTimer1_ = 0x09;
        titleScreenUpdateTilemapFlag_ = true;
    }
    --titleScreenAnimationTimer3_;
    if (titleScreenAnimationTimer3_ == 0) {
        AnimateTitleScreenLuigiHead();
        AnimateTitleScreenBowser();
        titleScreenAnimationTimer3_ = 0x10;
        titleScreenUpdateTilemapFlag_ = true;
    }
    --titleScreenAnimationTimer4_;
    if (titleScreenAnimationTimer4_ == 0) {
        AnimateTitleScreenPeach();
        AnimateTitleScreenBirdoClaw();
        titleScreenAnimationTimer4_ = 0x20;
        titleScreenUpdateTilemapFlag_ = true;
    }
}

void Boot::HandleExtraTitleScreenMarioAndYoshiAnimation() {
    // SMAS_HandleExtaTitleScreenMarioAndYoshiAnimation_Main
    // (Routine_Macros_SMAS.asm line 1790). Yoshi-licking (SMW-only) skipped;
    // reuses titleScreenAnimationTimer4_ (safe -- see this field's own
    // comment in Boot.h).
    if (titleScreenAnimationTimer4_ != 0) {
        --titleScreenAnimationTimer4_;
        if (titleScreenAnimationTimer4_ == 0) {
            AnimateTitleScreenMarioEyes();
            titleScreenUpdateTilemapFlag_ = true;
        }
    }
}

void Boot::HandleTitleLogoShineAnimation() {
    // SMAS_HandlTitleLogoShineAnimation_Main (Routine_Macros_SMAS.asm line
    // 5943), USA/E branch -- see kTitleLogoShineRamp's comment in Boot.h.
    if (splashScreenPaletteAnimationTimer_ != 0) {
        --splashScreenPaletteAnimationTimer_;
        return;
    }

    if (splashScreenPaletteAnimationIndex_ == 0x1C) {
        // CODE_00BF57: sweep finished, waiting for the precomputed restart
        // frame -- no timer decrement while paused, matching the original's
        // direct RTS on both the match and no-match paths here.
        if (titleScreenPhaseTimer_ == frameToRestartLogoPaletteAnimationLo_) {
            splashScreenPaletteAnimationTimer_ = 0xF0;
            splashScreenPaletteAnimationIndex_ = 0;
        }
        return;
    }

    splashScreenPaletteAnimationTimer_ = 0x04;
    uint8_t index = splashScreenPaletteAnimationIndex_;
    uint32_t destColor;
    uint32_t sourceWord;
    uint32_t wordCount;
    if (index < 0x0E) {
        // CODE_00BEFD: a widening run, starting near palette color $8E and
        // growing toward $80 as index increases, revealing one more ramp
        // entry from the front each step.
        destColor = 0x80 + (0x1C - index) / 2;
        sourceWord = 0;
        wordCount = static_cast<uint32_t>(index) / 2 + 1;
    } else {
        // CODE_00BF1E: a fixed-width (8-word) window sliding along the back
        // half of the same ramp table, always written at palette color $87.
        destColor = 0x87;
        sourceWord = (static_cast<uint32_t>(index) - 0x0C) / 2;
        wordCount = 8;
    }
    for (uint32_t i = 0; i < wordCount; ++i) {
        uint16_t color = kTitleLogoShineRamp[sourceWord + i];
        uint32_t dest = 0x7F9200 + (destColor + i) * 2;
        bus_.Write8(dest, static_cast<uint8_t>(color & 0xFF));
        bus_.Write8(dest + 1, static_cast<uint8_t>(color >> 8));
    }
    updateEntirePaletteFlag_ = true;
    splashScreenPaletteAnimationIndex_ = static_cast<uint8_t>(index + 2);
}

void Boot::HandleSPCUploads(const std::vector<uint8_t>& stream) {
    // The three callers' shared prologue (SEI / STZ $4200 / STZ $420C, then
    // port 0 = 0, port 1 = $FF -- the engine's "enter upload receiver"
    // trigger, Engine.asm CODE_14C1 -> CODE_0768 -- ports 2/3 = 0), the
    // handshake itself, and the shared epilogue ($81 -> $4200: NMI + auto-
    // joypad back on). The IRQ-arming tail of RunFrame's NMI block rewrites
    // $4200 every frame anyway, so the $4200 writes are for fidelity only.
    bus_.Write8(0x4200, 0x00);
    bus_.Write8(0x420C, 0x00);
    bus_.Write8(0x2140, 0x00);
    bus_.Write8(0x2141, 0xFF);
    bus_.Write8(0x2142, 0x00);
    bus_.Write8(0x2143, 0x00);
    apu_.SongProvider().UploadApuData(stream.data(), stream.size()); // SMAS_HandleSPCUploads_Main
    bus_.Write8(0x4200, 0x81);
}

void Boot::UploadRandomTitleScreenChatteringSample() {
    // SMAS_UploadRandomTitleScreenChatteringSample_Main (see Boot.h).
    if (hasAudioSampleData_) {
        HandleSPCUploads(audioSampleData_.randomChatterSamples);
    }
    ++titleScreenState_;
    soundCh1_ = 0x3E; // Define_SMAS_Sound0060_RandomChatter
}

void Boot::UploadMainSampleDataTitleScreenEntry() {
    // SMAS_UploadMainSampleData_TitleScreenEntry (see Boot.h). Callers that
    // also increment titleScreenState_ themselves right after this call
    // (e.g. IntroProcess0A) are faithfully double-incrementing, matching
    // the real ROM.
    if (hasAudioSampleData_) {
        HandleSPCUploads(audioSampleData_.mainSamples);
    }
    ++titleScreenState_;
    soundCh1_ = 0x12; // Define_SMAS_Sound0060_ResumeMusic
}

void Boot::UploadMainSampleData() {
    // SMAS_UploadMainSampleData_Main (see Boot.h): the upload alone, no
    // state/sound side effects. Its prologue additionally clears $420B
    // (general DMA enable) -- inert here, nothing is mid-DMA.
    if (hasAudioSampleData_) {
        bus_.Write8(0x420B, 0x00);
        HandleSPCUploads(audioSampleData_.mainSamples);
    }
}

void Boot::GameMode01_InitializeGameSelectScreen() {
    currentlySelectedSaveFile_ = bus_.Read8(0x70000E); // SRAM_SMAS_Global_CurrentSaveFile
    uint8_t lastPlayedGame = bus_.Read8(0x70000F);     // SRAM_SMAS_Global_LastPlayedGame
    currentlyOpenedFileSelectWindow_ = lastPlayedGame;
    cursorPosIndex_ = lastPlayedGame;

    InitializeCurrentGamemode(1);
    UploadMainSampleData();

    // USA/J1/J2 branch (not SMASW_E|SMAS_E, which instead defers this pair
    // of writes until after an hblank wait via a different code path this
    // port doesn't target).
    screenDisplayRegister_ = 0x0F; // ScreenDisplayRegister_MaxBrightness0F
    updateEntirePaletteFlag_ = true;

    ++gameMode_;
    gameSelectUnknownRAM0000E1_ = 0;
    triangleTransitionEffectIndex_ = 0x44;
    // USA/J1/J2 don't resolve triangleTransitionEffectOffset_ here (only
    // SMASW_E|SMAS_E do, immediately) -- this build instead tail-calls into
    // GameMode02_GameSelectScreen below, whose own wipe-in gate resolves it
    // this same frame.
    frameCounter_ = 0;

    ReadGameSelectSaveTables();

    soundCh3_ = 0x41; // Define_SMAS_Sound0063_SMASMenuFadeIn
    GameMode02_GameSelectScreen(); // tail call, same frame -- matches the original's JMP (not JSR/RTS).
}

void Boot::ReadGameSelectSaveTables() {
    for (int chunk = 0; chunk < 16; ++chunk) {
        int file = chunk / 4;
        int subgame = chunk & 3;
        uint32_t chunkOffset = 0x700010 + static_cast<uint32_t>(file) * 0x120 + kSaveChunkOffsets[subgame];

        uint8_t worldByte = bus_.Read8(chunkOffset);
        // Not in the cartridge: in Randomizer (and Archipelago) mode a file
        // with a seed that has not been played yet is shown at the first
        // level (world 0, level 0 saved), and starts as a NEW file does, there.
        const bool seededNew = options_.saveModeSwitcher && (options_.saveMode == 1 || options_.saveMode == 2) &&
                               ((options_.randomizerRecordMask >> chunk) & 1) != 0 && (worldByte & 0x80) != 0;
        if (seededNew) {
            worldByte = 0x00;
        }
        uint8_t world = (worldByte & 0x80) ? worldByte : static_cast<uint8_t>(worldByte + 1);
        maxWorldTable_[chunk] = world;
        selectedWorldTable_[chunk] = world;

        // Only Lost Levels (subgame 1) tracks a separate level select;
        // SMB1/SMB2U/SMB3 (subgames 0/2/3) always show $FF -- confirmed
        // directly from CODE_00A13C's AND #$01/#$02 bit tests on the chunk
        // index, not assumed from real-game behavior.
        if (subgame == 1) {
            uint8_t levelByte = seededNew ? 0x00 : bus_.Read8(chunkOffset + 1);
            uint8_t level = (levelByte & 0x80) ? levelByte : static_cast<uint8_t>(levelByte + 1);
            maxLevelTable_[chunk] = level;
            selectedLevelTable_[chunk] = level;
        } else {
            maxLevelTable_[chunk] = 0xFF;
            selectedLevelTable_[chunk] = 0xFF;
        }

        // Options::enhancedSave*: SMB1 and SMB2U get a level select too, up
        // to the furthest level saved, for any file that is not empty.
        if (EnhancedLevelSelect(subgame) && (worldByte & 0x80) == 0) {
            uint8_t maxLevel = 1;
            if (subgame == 2) {
                // SMB2U_SaveGame_Main already keeps the furthest level in the
                // world, 0-based, in the byte after the world.
                const int levels = world == 7 ? 2 : 3;
                maxLevel = static_cast<uint8_t>((seededNew ? 0x00 : bus_.Read8(chunkOffset + 1)) + 1);
                if (maxLevel < 1 || maxLevel > levels) {
                    maxLevel = 1;
                }
            } else {
                // SMB1's comes from its Enhanced Save block, as long as that
                // is at least as far on as the file's own world.
                namespace Ex = EnhancedSave;
                const uint32_t block = Ex::Block(static_cast<uint8_t>(file));
                if (bus_.Read8(block + Ex::kSmb1Valid) == 0x01) {
                    const uint8_t exWorld = static_cast<uint8_t>(bus_.Read8(block + Ex::kSmb1World) + 1);
                    const uint8_t exLevel = static_cast<uint8_t>(bus_.Read8(block + Ex::kSmb1Level) + 1);
                    if (exWorld >= world && exWorld <= 8 && exLevel >= 1 && exLevel <= 4) {
                        maxWorldTable_[chunk] = exWorld;
                        selectedWorldTable_[chunk] = exWorld;
                        maxLevel = exLevel;
                    }
                }
            }
            maxLevelTable_[chunk] = maxLevel;
            selectedLevelTable_[chunk] = maxLevel;
        }

        // Not in the cartridge: a pack campaign's file shows its place in the
        // campaign (Options::campaigns) -- an Add campaign's once it has
        // reached the campaign's worlds, a Replace campaign's always.
        campaignFile_[chunk] = false;
        if (const Games::SmbCampaign* campaign = CampaignOf(subgame); campaign && (worldByte & 0x80) == 0) {
            namespace Ex = EnhancedSave;
            const uint32_t section = Ex::Block(static_cast<uint8_t>(file)) +
                                     (subgame == 0 ? Ex::kSmb1Section : subgame == 1 ? Ex::kSmbllSection : Ex::kSmb2Section);
            const int before = CampaignCartridgeWorlds(subgame), count = static_cast<int>(campaign->worlds.size());
            int place = 0, level = 1;
            if (bus_.Read8(section + Ex::kCampaignValid) == 0x01 && bus_.Read8(section + Ex::kCampaignIn) != 0) {
                place = before + 1 + std::min<int>(bus_.Read8(section + Ex::kCampaignWorld), count - 1);
                level = bus_.Read8(section + Ex::kCampaignLevel) + 1;
            } else if (!campaign->add) {
                place = std::clamp<int>(world, 1, count); // (a file from before its first save in it)
            }
            if (place > 0) {
                level = std::clamp(level, 1, CampaignPlaceLevels(subgame, place));
                campaignFile_[chunk] = true;
                maxWorldTable_[chunk] = selectedWorldTable_[chunk] = static_cast<uint8_t>(place);
                maxLevelTable_[chunk] = selectedLevelTable_[chunk] = static_cast<uint8_t>(level);
            }
        }

        noWorld9Table_[chunk] = bus_.Read8(chunkOffset + 4);
        uint8_t hardModeSelected = bus_.Read8(chunkOffset + 5);
        hardModeWorldSelectedTable_[chunk] = hardModeSelected;
        bus_.Write8(0x700490 + static_cast<uint32_t>(chunk), hardModeSelected); // SRAM_SMAS_GameSelect_CanSelectHardModeWorldTable

        // Not in the cartridge: Archipelago's access. The position shown is
        // one it may select -- the file's saved one if so, else the first.
        if (ArchipelagoAccessKnown(chunk) && selectedWorldTable_[chunk] != 0xFF &&
            !ArchipelagoSelectable(chunk, selectedWorldTable_[chunk], selectedLevelTable_[chunk])) {
            selectedWorldTable_[chunk] = 1;
            selectedLevelTable_[chunk] = subgame == 3 ? 0xFF : 1;
            if (!ArchipelagoSelectable(chunk, 1, selectedLevelTable_[chunk])) ArchipelagoStep(chunk, +1);
        }
    }
}

// --- Archipelago's access (Options::archipelagoSlots) ---------------------------------
// Not in the cartridge (docs/AP1_PLAN.md §10.1).

namespace {

// A game's slots per world (Randomizer::Levels' layout) and its worlds.
int SlotsInWorld(int subgame, int world) { // world 1-based
    if (subgame == 2) return world == 7 ? 2 : 3;
    return 4;
}
int WorldsOf(int subgame) {
    switch (subgame) {
        case 0: return 8;
        case 1: return 13;
        case 2: return 7;
        default: return 8;
    }
}
int SlotIndex(int subgame, int world, int level) { // both 1-based
    if (subgame == 2) return (world - 1) * 3 + (level - 1);
    return (world - 1) * 4 + (level - 1);
}

} // namespace

bool Boot::ArchipelagoAccessKnown(int x) const {
    return options_.saveModeSwitcher && options_.saveMode == 2 && ((options_.archipelagoAccessKnown >> (x & 0x0F)) & 1) != 0;
}

bool Boot::ArchipelagoSlotOpen(int x, int world, int level) const {
    const int subgame = x & 3;
    const uint64_t bits = options_.archipelagoSlots[static_cast<size_t>(x & 0x0F)];
    if (world < 1 || world > WorldsOf(subgame)) return false;
    if (subgame == 3) return ((bits >> (world - 1)) & 1) != 0;
    if (level < 1 || level > SlotsInWorld(subgame, world)) return false;
    return ((bits >> SlotIndex(subgame, world, level)) & 1) != 0;
}

bool Boot::ArchipelagoSelectable(int x, int world, int level) const {
    // The file's saved position too, locked or not: every game saves the slot
    // it reached before a locked one sends it here (SMB3: the throne room's
    // next world), so the file shows where it is; Start there waits for its
    // unlock.
    // (A file with no level saved -- a new one, or a game without a level
    // select -- has no such position: $FF is not a level.)
    return ArchipelagoSlotOpen(x, world, level) ||
           (world == maxWorldTable_[x] && ((x & 3) == 3 || (level != 0xFF && level == maxLevelTable_[x])));
}

bool Boot::ArchipelagoStep(int x, int step) {
    const int subgame = x & 3;
    // Every position in order, world-major; SMB3's are its worlds.
    std::vector<std::pair<int, int>> order;
    for (int w = 1; w <= WorldsOf(subgame); ++w) {
        if (subgame == 3) {
            order.emplace_back(w, 0xFF);
            continue;
        }
        for (int l = 1; l <= SlotsInWorld(subgame, w); ++l) order.emplace_back(w, l);
    }
    const int count = static_cast<int>(order.size());
    int at = 0;
    for (int i = 0; i < count; ++i) {
        if (order[i].first == selectedWorldTable_[x] && (subgame == 3 || order[i].second == selectedLevelTable_[x])) at = i;
    }
    for (int k = 1; k <= count; ++k) {
        const auto& [w, l] = order[static_cast<size_t>((at + step * k + count * k) % count)];
        if (ArchipelagoSelectable(x, w, l)) {
            selectedWorldTable_[x] = static_cast<uint8_t>(w);
            selectedLevelTable_[x] = static_cast<uint8_t>(l);
            return true;
        }
    }
    return false;
}

void Boot::GameSelectAdjustArchipelago(int x) {
    const uint16_t dpad = static_cast<uint16_t>((pressedP1_ | pressedP2_) &
        (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB));
    if (dpad == 0) {
        return;
    }
    const uint8_t world = selectedWorldTable_[x], level = selectedLevelTable_[x];
    ArchipelagoStep(x, (dpad & Soup::Input::kLeft) ? -1 : +1);
    const bool moved = selectedWorldTable_[x] != world || selectedLevelTable_[x] != level;
    soundCh3_ = moved ? 0x4C : 0x2A; // FinishAddTimerToScore, or Wrong: nothing else is open
    UpdateStartingAreaDisplayWorld();
    // (Its own window's digit: with no game named, the cartridge's routine
    // draws The Lost Levels', and SMB1's and SMB2's stayed as they were.)
    if ((x & 3) != 3 && selectedLevelTable_[x] != 0xFF) UpdateStartingAreaDisplayLevel(x & 3);
}

void Boot::GameMode02_GameSelectScreen() {
    uint16_t pressed = static_cast<uint16_t>(pressedP1_ | pressedP2_);

    // --- 1. Wipe-in gate (Main: through CODE_00A1DD) ---
    if (gameSelectUnknownRAM0000E1_ == 0) {
        if ((frameCounter_ & 1) != 0) {
            return;
        }
        // CODE_00A1A4: arm this frame's wipe-in source offset from the
        // CURRENT (pre-decrement) index, then step it.
        triangleTransitionEffectOffset_ = kTriangleTransitionEffectOffsets[triangleTransitionEffectIndex_ / 2];
        triangleTransitionEffectPending_ = true;
        uint16_t newIndex = static_cast<uint16_t>(triangleTransitionEffectIndex_ - 2);
        triangleTransitionEffectIndex_ = newIndex;
        if (newIndex < 0x8000) {
            return; // still non-negative -- wipe still playing.
        }
        // Wipe-in finished: one-time setup.
        musicCh1_ = 0x02; // Define_SMB1_MenuMusic_GameSelect
        gameSelectUnknownRAM0000E1_ = 1;
        gameSelectUploadFileSelectGfxFlag_ = true;
        bg1And2AddressAndSize_ = static_cast<uint16_t>(bg1And2AddressAndSize_ & 0x00FF); // BG2AddressAndSize=0
        bg1And2TileDataDesignation_ = 0;
        gameSelectUnknown14_ = 0x0032;
        gameSelectUnknown16_ = 0x00C0;
        gameSelectUnknown19_ = 0x0000;
        mainAndSubScreenLayers_ = static_cast<uint16_t>((mainAndSubScreenLayers_ & 0xFF00) | 0x01);
        gameSelectUnknown1B_ = 0x0020;
        gameSelectUnknown1C_ = 0x0061;
        gameSelectUnknown20_ = 0x0040;
        return;
    }

    // Not in the cartridge: a start is waiting for the app -- a Randomizer
    // file's record, or an Archipelago file that is not ready to play here
    // (ConfirmFileOrRequestRecord). Game select holds still until the
    // answer, then acts on it as the Start press would have.
    if (pendingRecordChunk_ != 0xFF) {
        if (recordAnswer_ == 0) {
            return;
        }
        const int x = pendingRecordChunk_;
        const bool proceed = recordAnswer_ == 1;
        pendingRecordChunk_ = 0xFF;
        recordAnswer_ = 0;
        if (proceed) {
            GameSelectConfirmFile(x);
        } else {
            soundCh3_ = 0x22; // Define_SMAS_Sound0063_MessageBox
        }
        return;
    }

    // --- 2. Top-level cartridge-cursor slide (CODE_00A1E0-CODE_00A26A) ---
    if (moveCursorRightTimer_ != 0) {
        --moveCursorRightTimer_;
        if (moveCursorRightTimer_ != 0) {
            layer1XPosBelowCursor_ = static_cast<uint16_t>((layer1XPosBelowCursor_ + 4) & 0x01FF);
        }
    } else if (moveCursorLeftTimer_ != 0) {
        --moveCursorLeftTimer_;
        if (moveCursorLeftTimer_ != 0) {
            layer1XPosBelowCursor_ = static_cast<uint16_t>((layer1XPosBelowCursor_ - 4) & 0x01FF);
        }
    } else if (activeFileSelectTransitionFlag_ == 0 && fileSelectMenuActiveFlag_ == 0) {
        // Not in the cartridge (Options::saveModeSwitcher): the shoulders,
        // which game select never reads, step the save mode -- R forward,
        // L back. The app does the switch between frames.
        if (options_.saveModeSwitcher && selectedAFileFlag_ == 0) {
            const uint16_t shoulders = static_cast<uint16_t>(pressed & (Soup::Input::kL | Soup::Input::kR));
            if (shoulders != 0) {
                saveModeStep_ = (shoulders & Soup::Input::kR) != 0 ? 1 : -1;
                soundCh3_ = 0x01; // Define_SMAS_Sound0063_Coin, as the cartridges' slide
                return;
            }
        }
        uint16_t lr = static_cast<uint16_t>(pressed & (Soup::Input::kLeft | Soup::Input::kRight));
        if (lr & Soup::Input::kRight) {
            uint8_t idx = static_cast<uint8_t>(cursorPosIndex_ & 3);
            moveCursorRightTimer_ = kCursorSlideSpeed[idx];
            ++cursorPosIndex_;
            soundCh3_ = 0x01; // Define_SMAS_Sound0063_Coin
            --moveCursorRightTimer_;
            if (moveCursorRightTimer_ != 0) {
                layer1XPosBelowCursor_ = static_cast<uint16_t>((layer1XPosBelowCursor_ + 4) & 0x01FF);
            }
        } else if (lr & Soup::Input::kLeft) {
            --cursorPosIndex_;
            uint8_t idx = static_cast<uint8_t>(cursorPosIndex_ & 3);
            moveCursorLeftTimer_ = kCursorSlideSpeed[idx];
            soundCh3_ = 0x01;
            --moveCursorLeftTimer_;
            if (moveCursorLeftTimer_ != 0) {
                layer1XPosBelowCursor_ = static_cast<uint16_t>((layer1XPosBelowCursor_ - 4) & 0x01FF);
            }
        }
    }
    if (moveCursorRightTimer_ != 0 || moveCursorLeftTimer_ != 0) {
        return; // JMP CODE_00A576 -- mid-slide, no other input read this frame.
    }

    // --- 3. Confirm-pending (CODE_00A275) ---
    if (selectedAFileFlag_ != 0) {
        --waitAfterSelectingFileTimer_;
        if (waitAfterSelectingFileTimer_ == 0) {
            gameMode_ = 0x06;
        }
        return; // CODE_00A295: the SMW Yoshi-blink branch here is out of scope.
    }

    // --- 4. File-select window open/close (CODE_00A298-CODE_00A2CC) ---
    uint8_t windowFlag = 0; // ScratchRAM00
    if (fileSelectMenuActiveFlag_ != 0) {
        uint16_t xy = static_cast<uint16_t>(pressed & (Soup::Input::kX | Soup::Input::kY));
        windowFlag = (xy != 0) ? 0x40 : 0x00;
        if (xy == 0 && activeFileSelectTransitionFlag_ == 0) {
            goto perFileEditingGate;
        }
    } else {
        if (activeFileSelectTransitionFlag_ != 0) {
            // keep driving the closing animation, windowFlag stays 0.
        } else {
            uint16_t start = static_cast<uint16_t>(pressed & Soup::Input::kStart);
            if (start == 0) {
                goto perFileEditingGate;
            }
            windowFlag = 0x40;
            InitializeFileSelectMenuWindowBuffer(windowFlag);
        }
    }
    DisplayFileSelectWindow(cursorPosIndex_ & 3, windowFlag);
    return; // JMP CODE_00A576

perFileEditingGate:
    // --- 5. Per-file editing (CODE_00A2D7 onward) ---
    if (fileSelectMenuActiveFlag_ == 0) {
        return; // window fully closed, nothing else to do this frame.
    }
    currentlyOpenedFileSelectWindow_ = cursorPosIndex_ & 3;

    {
        uint16_t select = static_cast<uint16_t>(pressed & Soup::Input::kSelect);
        if (select != 0) {
            uint8_t ct = bus_.Read8(0x700006); // SRAM_SMAS_Global_ControllerTypeX
            bus_.Write8(0x700006, ct ^ 0x01);
            soundCh3_ = 0x01; // Coin
            UpdateControllerTypeDisplay();
            return;
        }
    }

    // CODE_00A321: D-pad Up/Down moves currentlySelectedSaveFile_.
    {
        // `LDA ControllerPress1CopyP1 / ORA ...P2 / AND #$0C / LSR / LSR`.
        // Those press mirrors hold the joypad's HIGH byte, where Down is
        // $04 and Up is $08, so the two shifts land the index on 0-3.
        // Shifting the whole 16-bit word instead put Down at $0100 and Up
        // at $0200, and the `> 2` guard that used to be here turned both
        // into "no movement" -- so the file cursor never moved and files
        // 2, 3 and 4 could not be selected at all.
        const uint16_t ud = static_cast<uint16_t>((pressed >> 8) & 0x0C);
        const int deltaIndex = ud >> 2;
        currentlySelectedSaveFile_ = static_cast<uint8_t>((currentlySelectedSaveFile_ + kFileCursorDelta[deltaIndex]) & 0x03);
        if (deltaIndex != 0 && activeFileSelectTransitionFlag_ == 0 && fileSelectMenuActiveFlag_ != 0) {
            UpdateFileSelectCursorPosition();
            soundCh3_ = 0x23; // Define_SMAS_Sound0063_StepOnLevelTile
            return;
        }
    }

    // CODE_00A34D: shared file/subgame index + erase-flag/empty-file gate.
    int x = (currentlySelectedSaveFile_ << 2) | (currentlyOpenedFileSelectWindow_ & 3);

    if (canDisplayEraseFileMenuFlag_ != 0) {
        // label_00A7D6 -- see GameMode02_GameSelectScreen's own comment in
        // Boot.h for why this branch's necessity isn't fully explained yet.
        uint16_t start = static_cast<uint16_t>(pressed & Soup::Input::kStart);
        if (start != 0) {
            ++gameMode_;
        }
        return;
    }

    if (selectedWorldTable_[x] == 0xFF) {
        // Empty ("NEW") file: Start confirms immediately; L/R/B/A play a
        // wrong-input buzz; anything else is silently ignored.
        uint16_t start = static_cast<uint16_t>(pressed & Soup::Input::kStart);
        if (start != 0) {
            ConfirmFileOrRequestRecord(x);
            return;
        }
        uint16_t wrong = static_cast<uint16_t>(
            pressed & (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB | Soup::Input::kA));
        if (wrong != 0) {
            soundCh3_ = 0x2A; // Define_SMAS_Sound0063_Wrong
        }
        return;
    }

    if (ArchipelagoAccessKnown(x)) {
        GameSelectAdjustArchipelago(x); // not in the cartridge: the file's open slots
    } else if (campaignFile_[x]) {
        GameSelectAdjustCampaign(x); // not in the cartridge: a pack campaign's places
    } else if ((x & 3) == 1) {
        GameSelectAdjustWorldAndLevel(x); // Lost Levels: world+level cycling.
    } else if (EnhancedLevelSelect(x & 3) && maxLevelTable_[x] != 0xFF) {
        GameSelectAdjustWorldAndLevelEnhanced(x); // Options::enhancedSave*
    } else {
        GameSelectAdjustWorld(x); // SMB1/SMB2U/SMB3: world-only.
    }

    // CODE_00A51F epilogue, reached unconditionally by both adjust paths.
    {
        uint16_t a = static_cast<uint16_t>(pressed & Soup::Input::kA);
        if (a != 0) {
            GameSelectOpenEraseFileMenu();
            return;
        }
        uint16_t start = static_cast<uint16_t>(pressed & Soup::Input::kStart);
        if (start == 0) {
            return;
        }
        if (ArchipelagoAccessKnown(x) && !ArchipelagoSlotOpen(x, selectedWorldTable_[x], selectedLevelTable_[x])) {
            soundCh3_ = 0x2A; // not in the cartridge: nothing of this file is open (Wrong)
            return;
        }
        ConfirmFileOrRequestRecord(x);
    }
}

void Boot::GameSelectAdjustWorld(int x) {
    // CODE_00A390-CODE_00A519 (SMB1/SMB2U/SMB3 -- world-only; MaxLevelTable
    // is always $FF for these subgames, see ReadGameSelectSaveTables).
    uint16_t dpad = static_cast<uint16_t>((pressedP1_ | pressedP2_) &
        (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB));
    if (dpad == 0) {
        return; // CODE_00A390: no change.
    }
    bool hardModeRelevant = (currentlyOpenedFileSelectWindow_ == 0) && (bus_.Read8(0x700490 + x) != 0);

    if (dpad & Soup::Input::kLeft) {
        // CODE_00A426: decrement.
        if (selectedWorldTable_[x] < 2) {
            soundCh3_ = 0x2A; // Wrong
        }
        if (!hardModeRelevant && maxWorldTable_[x] == 1) {
            return; // CODE_00A43A: no change at all.
        }
        soundCh3_ = 0x4C; // Define_SMAS_Sound0063_FinishAddTimerToScore
        --selectedWorldTable_[x];
        if (hardModeRelevant && selectedWorldTable_[x] == 0) {
            if (hardModeWorldSelectedTable_[x] != 0) {
                hardModeWorldSelectedTable_[x] = 0;
                selectedWorldTable_[x] = 0x08;
            } else {
                hardModeWorldSelectedTable_[x] = bus_.Read8(0x700490 + x);
            }
        }
        if (selectedWorldTable_[x] == 0) {
            selectedWorldTable_[x] = maxWorldTable_[x];
        }
        UpdateStartingAreaDisplayWorld();
        return;
    }

    // CODE_00A3AC: increment (Right or B).
    if (selectedWorldTable_[x] < 2) {
        soundCh3_ = 0x2A; // Wrong
    }
    if (hardModeRelevant || maxWorldTable_[x] != 1) {
        soundCh3_ = 0x4C;
    }
    ++selectedWorldTable_[x];
    if (hardModeRelevant) {
        if (hardModeWorldSelectedTable_[x] == 0) {
            if (selectedWorldTable_[x] >= 9) {
                hardModeWorldSelectedTable_[x] = 1;
                selectedWorldTable_[x] = 1;
                selectedLevelTable_[x] = 1;
            }
        } else if (selectedWorldTable_[x] > maxWorldTable_[x]) {
            hardModeWorldSelectedTable_[x] = 0;
            selectedWorldTable_[x] = 1;
        } else if (selectedWorldTable_[x] == maxWorldTable_[x]) {
            selectedLevelTable_[x] = 1;
        }
    } else if (selectedWorldTable_[x] > maxWorldTable_[x]) {
        selectedWorldTable_[x] = 1;
    } else if (selectedWorldTable_[x] == maxWorldTable_[x]) {
        selectedLevelTable_[x] = 1;
        if ((cursorPosIndex_ & 3) == 1) {
            UpdateStartingAreaDisplayLevel();
        }
    }
    UpdateStartingAreaDisplayWorld();
}

void Boot::GameSelectAdjustWorldAndLevel(int x) {
    // CODE_00A477-CODE_00A519 (Lost Levels only).
    uint16_t dpad = static_cast<uint16_t>((pressedP1_ | pressedP2_) &
        (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB));
    if (dpad == 0) {
        return; // CODE_00A477: no change.
    }
    if (maxWorldTable_[x] == 1 && maxLevelTable_[x] == 1) {
        soundCh3_ = 0x2A; // Wrong
    } else {
        soundCh3_ = 0x4C; // FinishAddTimerToScore
    }

    if (dpad & (Soup::Input::kB | Soup::Input::kRight)) {
        // CODE_00A4D9: increment, cascading level -> world.
        ++selectedLevelTable_[x];
        bool overflow = (selectedWorldTable_[x] == maxWorldTable_[x])
            ? (selectedLevelTable_[x] > maxLevelTable_[x])
            : (selectedLevelTable_[x] >= 5);
        if (overflow) {
            ++selectedWorldTable_[x];
            if (selectedWorldTable_[x] > maxWorldTable_[x]) {
                selectedWorldTable_[x] = 1;
            }
            selectedLevelTable_[x] = 1;
        }
        if (noWorld9Table_[x] != 0 && selectedWorldTable_[x] == 9) {
            ++selectedWorldTable_[x];
        }
    } else {
        // CODE_00A4B4/B6: decrement, cascading level -> world.
        --selectedLevelTable_[x];
        if (selectedLevelTable_[x] == 0) {
            selectedLevelTable_[x] = 4;
            --selectedWorldTable_[x];
            if (selectedWorldTable_[x] == 0) {
                selectedWorldTable_[x] = maxWorldTable_[x];
                selectedLevelTable_[x] = maxLevelTable_[x];
            }
        }
        if (noWorld9Table_[x] != 0 && selectedWorldTable_[x] == 9) {
            --selectedWorldTable_[x];
        }
    }
    UpdateStartingAreaDisplayWorld();
    UpdateStartingAreaDisplayLevel();
}

bool Boot::EnhancedLevelSelect(int subgame) const {
    return (subgame == 0 && options_.enhancedSaveSmb1) || (subgame == 2 && options_.enhancedSaveSmb2);
}

// --- The save-mode switcher and the randomizer's requests --------------------
// Not in the cartridge; see Boot.h and docs/RANDOMIZER_PLAN.md §2-§3.

std::array<uint8_t, 0x120> Boot::BlankFileStripe(const std::array<uint8_t, 288>& premade) {
    // RepairSaveFileChunk's loop, for all four chunks of one file.
    std::array<uint8_t, 0x120> stripe{};
    for (int subgame = 0; subgame < 4; ++subgame) {
        const uint16_t offset = kSaveChunkOffsets[subgame];
        const uint16_t dataSize = static_cast<uint16_t>(kSaveChunkSizes[subgame] - 2);
        uint16_t sum = 0;
        for (uint16_t i = 0; i < dataSize; ++i) {
            const uint8_t b = premade[offset + i];
            stripe[offset + i] = b;
            sum = static_cast<uint16_t>(sum + b);
        }
        const uint16_t checksum = static_cast<uint16_t>(0 - sum);
        stripe[offset + dataSize] = static_cast<uint8_t>(checksum & 0xFF);
        stripe[offset + dataSize + 1] = static_cast<uint8_t>(checksum >> 8);
    }
    return stripe;
}

int Boot::TakeSaveModeStep() {
    const int step = saveModeStep_;
    saveModeStep_ = 0;
    return step;
}

void Boot::OnSaveModeSwitched() {
    // What GameMode01 reads on the way in, from the new mode's SRAM. The
    // carousel stays on the cartridge it is showing.
    currentlySelectedSaveFile_ = static_cast<uint8_t>(bus_.Read8(0x70000E) & 0x03); // SRAM_SMAS_Global_CurrentSaveFile
    ReadGameSelectSaveTables();
}

std::optional<int> Boot::FileWindowGame() const {
    if (!options_.saveModeSwitcher || gameMode_ != 2 || fileSelectMenuActiveFlag_ == 0 ||
        activeFileSelectTransitionFlag_ != 0 || selectedAFileFlag_ != 0) {
        return std::nullopt;
    }
    return cursorPosIndex_ & 3;
}

bool Boot::GameSelectOverlayVisible() const {
    return options_.saveModeSwitcher && gameMode_ >= 2 && gameMode_ <= 5 && gameSelectUnknownRAM0000E1_ != 0 &&
           selectedAFileFlag_ == 0;
}

bool Boot::SaveModeSwitchAvailable() const {
    return GameSelectOverlayVisible() && gameMode_ == 2 && moveCursorRightTimer_ == 0 && moveCursorLeftTimer_ == 0 &&
           activeFileSelectTransitionFlag_ == 0 && fileSelectMenuActiveFlag_ == 0 && pendingRecordChunk_ == 0xFF;
}

std::optional<uint8_t> Boot::PendingRecordRequest() const {
    if (pendingRecordChunk_ == 0xFF) {
        return std::nullopt;
    }
    return pendingRecordChunk_;
}

void Boot::AnswerRecordRequest(bool proceed) {
    if (pendingRecordChunk_ != 0xFF) {
        recordAnswer_ = proceed ? 1 : 2;
    }
}

std::optional<uint8_t> Boot::TakeErasedChunk() {
    if (erasedChunk_ == 0xFF) {
        return std::nullopt;
    }
    const uint8_t x = erasedChunk_;
    erasedChunk_ = 0xFF;
    return x;
}

bool Boot::NeedsRandomizerRecord(int x) const {
    if (!options_.saveModeSwitcher) {
        return false;
    }
    if (options_.saveMode == 1) {
        return ((options_.randomizerRecordMask >> (x & 0x0F)) & 1) == 0;
    }
    return options_.saveMode == 2 && ((options_.archipelagoAskMask >> (x & 0x0F)) & 1) != 0;
}

void Boot::ConfirmFileOrRequestRecord(int x) {
    if (NeedsRandomizerRecord(x)) {
        pendingRecordChunk_ = static_cast<uint8_t>(x);
        recordAnswer_ = 0;
        soundCh3_ = 0x22; // Define_SMAS_Sound0063_MessageBox
        return;
    }
    GameSelectConfirmFile(x);
}

void Boot::GameSelectAdjustWorldAndLevelEnhanced(int x) {
    // Options::enhancedSave*, not in the cartridge: GameSelectAdjustWorldAndLevel's
    // cascade for SMB1 and SMB2U. Every level of the worlds before the
    // furthest one, and the furthest one up to the furthest level. SMB1's
    // hard-mode loop is GameSelectAdjustWorld's: once the file is eligible,
    // wrapping past either end switches between the normal and hard runs.
    uint16_t dpad = static_cast<uint16_t>((pressedP1_ | pressedP2_) &
        (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB));
    if (dpad == 0) {
        return;
    }
    const int subgame = x & 3;
    auto levelsIn = [subgame](int world) { return subgame == 2 ? (world == 7 ? 2 : 3) : 4; };
    const bool hardModeRelevant = subgame == 0 && bus_.Read8(0x700490 + x) != 0;
    if (!hardModeRelevant && maxWorldTable_[x] == 1 && maxLevelTable_[x] == 1) {
        soundCh3_ = 0x2A; // Wrong: there is only 1-1
        return;
    }
    soundCh3_ = 0x4C; // FinishAddTimerToScore
    auto wrap = [&]() {
        if (hardModeRelevant) {
            hardModeWorldSelectedTable_[x] = hardModeWorldSelectedTable_[x] != 0 ? 0 : 1;
        }
    };
    int world = selectedWorldTable_[x];
    int level = selectedLevelTable_[x];
    if (dpad & (Soup::Input::kB | Soup::Input::kRight)) {
        ++level;
        const int limit = world == maxWorldTable_[x] ? maxLevelTable_[x] : levelsIn(world);
        if (level > limit) {
            level = 1;
            if (++world > maxWorldTable_[x]) {
                world = 1;
                wrap();
            }
        }
    } else {
        if (--level == 0) {
            if (--world == 0) {
                world = maxWorldTable_[x];
                level = maxLevelTable_[x];
                wrap();
            } else {
                level = levelsIn(world);
            }
        }
    }
    selectedWorldTable_[x] = static_cast<uint8_t>(world);
    selectedLevelTable_[x] = static_cast<uint8_t>(level);
    UpdateStartingAreaDisplayWorld();
    UpdateStartingAreaDisplayLevel(subgame);
}

void Boot::GameSelectConfirmFile(int x) {
    soundCh3_ = 0x29; // Define_SMAS_Sound0063_Correct
    selectedAFileFlag_ = 1;
    waitAfterSelectingFileTimer_ = 0x10;
    bg1And2AddressAndSize_ = static_cast<uint16_t>((bg1And2AddressAndSize_ & 0x00FF) | (0x70 << 8));
    bg1And2TileDataDesignation_ = 0x50;
    triangleTransitionEffectIndex_ = 0;

    if (selectedWorldTable_[x] == 0xFF) {
        bus_.Write8(0x700008, 0x00); // SRAM_SMAS_Global_InitialSelectedWorld
        bus_.Write8(0x700009, 0x00); // SRAM_SMAS_Global_InitialSelectedLevel
        if (canDisplayEraseFileMenuFlag_ == 0x04) {
            soundCh3_ = 0x2A; // Wrong
            --gameMode_;
            canDisplayEraseFileMenuFlag_ = 0;
        }
    } else {
        // canDisplayEraseFileMenuFlag_==4 also sets
        // RAM_SMAS_Global_ColorMathInitialSettings=0x40 in the original (a
        // screen-flash effect for the mismatched-erase-attempt case) --
        // skipped, purely cosmetic, no color-math consumer wired to this
        // screen yet.
        if (canDisplayEraseFileMenuFlag_ == 0x04) {
            soundCh3_ = 0x22; // Define_SMAS_Sound0063_MessageBox
        }
        // CODE_00A59C: `LDA table,x / DEC / BPL + / LDA #$00 / +: STA`.
        // The BPL tests bit 7 of the EIGHT-BIT result, so $FF decrements to
        // $FE and clamps to zero. Doing this in `int` does not: $FF - 1 is
        // 254, which is not negative, and the clamp never fires.
        //
        // That mattered for SMB1 specifically. Only Lost Levels tracks a
        // level select, so ReadGameSelectSaveTables leaves
        // selectedLevelTable_ at $FF for subgames 0/2/3 -- and this branch
        // is the one an EXISTING file takes (a "NEW" file is caught by the
        // $FF world check above and writes 0/0 correctly). So loading a
        // saved SMB1 file wrote $FE into SRAM_SMAS_Global_InitialSelectedLevel.
        //
        // SMB1's own init then reads it: $0E24 and CurrentLevelNumberDisplay
        // become $FE, so the status bar and the level preview draw tile
        // $FF where the level digit belongs -- "WORLD 1-" with nothing after
        // it -- and `(world << 2) + $FE` indexes UNK_05D272 224 bytes past
        // its end, which is the invalid level data the game-select is known
        // to be coaxable into loading.
        uint8_t world = static_cast<uint8_t>(selectedWorldTable_[x] - 1);
        if ((world & 0x80) != 0) {
            world = 0;
        }
        bus_.Write8(0x700008, world);
        uint8_t level = static_cast<uint8_t>(selectedLevelTable_[x] - 1);
        if ((level & 0x80) != 0) {
            level = 0;
        }
        bus_.Write8(0x700009, level);
    }

    int file = x >> 2;
    int subgame = x & 3;
    if (campaignFile_[x] && selectedWorldTable_[x] != 0xFF) {
        // Not in the cartridge: a pack campaign's place, for the game's
        // CampaignStart (EnhancedSave::kCampaignPick*), and the file's own
        // bytes a cartridge world it can hold (a cartridge world's itself).
        namespace Ex = EnhancedSave;
        const uint32_t section = Ex::Block(static_cast<uint8_t>(file)) +
                                 (subgame == 0 ? Ex::kSmb1Section : subgame == 1 ? Ex::kSmbllSection : Ex::kSmb2Section);
        const int place = selectedWorldTable_[x], level = selectedLevelTable_[x], before = CampaignCartridgeWorlds(subgame);
        bus_.Write8(section + Ex::kCampaignPickValid, 0x01);
        bus_.Write8(section + Ex::kCampaignPickWorld, place <= before ? 0xFF : static_cast<uint8_t>(place - before - 1));
        bus_.Write8(section + Ex::kCampaignPickLevel, static_cast<uint8_t>(level - 1));
        const int lastWorld = subgame == 0 ? 7 : subgame == 1 ? 12 : 6, lastLevel = subgame == 2 ? 1 : 3;
        bus_.Write8(0x700008, static_cast<uint8_t>(std::min(place - 1, lastWorld)));
        bus_.Write8(0x700009, static_cast<uint8_t>(place <= before ? level - 1 : std::min(level - 1, lastLevel)));
    }
    uint16_t relativeOffset = static_cast<uint16_t>(file * 0x120 + kSaveChunkOffsets[subgame]);
    bus_.Write8(0x700004, static_cast<uint8_t>(relativeOffset & 0xFF));        // SRAM_SMAS_Global_SaveFileIndexLo
    bus_.Write8(0x700005, static_cast<uint8_t>((relativeOffset >> 8) & 0xFF)); // SaveFileIndexHi
}

void Boot::GameSelectOpenEraseFileMenu() {
    // CODE_00A56B (USA/E/J1/J2 skip the SMW-only Yoshi/MarioB-location check
    // CODE_00A552 itself gates on).
    selectedAFileFlag_ = 0;
    canDisplayEraseFileMenuFlag_ = 0x04;
    ++gameMode_;
    soundCh3_ = 0x22; // Define_SMAS_Sound0063_MessageBox
}

void Boot::UpdateFileSelectCursorPosition() {
    // SMAS_UpdateFileSelectCursorPosition_Main (Routine_Macros_SMAS.asm line
    // 5712), USA/E branch: highlights the currently-selected file's row (a
    // background-tile overlay, not an OAM sprite) and blanks the other 3.
    // Reduces directly to one QueueStripeUpload call once decoded --
    // confirmed the wide-increment flag (VMAIN 32-word step, one write per
    // tilemap row) is genuinely used here, not just theoretically possible.
    static constexpr uint16_t kAddr[4] = {0x7989, 0x7998, 0x7D88, 0x7D99}; // DATA_00B1AD.
    uint16_t tiles[7] = {0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF};
    tiles[(currentlySelectedSaveFile_ & 3) * 2] = 0x034F;
    uint8_t payload[14];
    for (int i = 0; i < 7; ++i) {
        payload[i * 2] = static_cast<uint8_t>(tiles[i] & 0xFF);
        payload[i * 2 + 1] = static_cast<uint8_t>(tiles[i] >> 8);
    }
    QueueStripeUpload(kAddr[cursorPosIndex_ & 3], payload, sizeof(payload), /*wideIncrement=*/true);
}

void Boot::UpdateStartingAreaDisplayWorld() {
    // SMAS_UpdateStartingAreaDisplay_World (Routine_Macros_SMAS.asm line
    // 5789), USA/E branch: writes the 2-tile-tall world-number digit, plus
    // (SMB1 only, subgame/window 0) a small hard-mode indicator tile.
    static constexpr uint16_t kSlotBaseAddr[4] = {0x7971, 0x797F, 0x7D70, 0x7961}; // DATA_00B29F.
    static constexpr uint16_t kHardModeIndicatorTile[2] = {0x0351, 0x039B};        // DATA_00B2A7.

    int slot = cursorPosIndex_ & 3;
    uint16_t baseAddr = static_cast<uint16_t>(kSlotBaseAddr[slot] + currentlySelectedSaveFile_ * 64);
    int x = (currentlySelectedSaveFile_ & 3) * 4 + slot;

    uint16_t digit = static_cast<uint16_t>((selectedWorldTable_[x] & 0xFF) + 0x0341);
    uint16_t bottom = static_cast<uint16_t>(digit | 0x0010);
    uint8_t payload[4] = {
        static_cast<uint8_t>(digit & 0xFF), static_cast<uint8_t>(digit >> 8),
        static_cast<uint8_t>(bottom & 0xFF), static_cast<uint8_t>(bottom >> 8),
    };
    QueueStripeUpload(baseAddr, payload, sizeof(payload), /*wideIncrement=*/true);

    if (slot == 0) {
        uint16_t hmTile = kHardModeIndicatorTile[hardModeWorldSelectedTable_[x] & 1];
        uint16_t hmAddr = static_cast<uint16_t>(baseAddr + 0x1F);
        uint8_t hmPayload[2] = {static_cast<uint8_t>(hmTile & 0xFF), static_cast<uint8_t>(hmTile >> 8)};
        QueueStripeUpload(hmAddr, hmPayload, sizeof(hmPayload));
    }
}

void Boot::UpdateStartingAreaDisplayLevel(int subgame) {
    // SMAS_UpdateStartingAreaDisplay_Level (Routine_Macros_SMAS.asm line
    // 5869), USA/E branch: same 2-tile digit pattern as World, but always
    // targets Lost Levels' own chunk (file*4+1) regardless of which window
    // is actually open -- callers only invoke this when window==1 anyway
    // (see GameSelectAdjustWorld/AndLevel).
    //
    // Options::enhancedSave* adds SMB1's and SMB2U's windows: their level
    // digit sits two tiles right of their world digit (DATA_00B29F's
    // $7971 / $7D70), in the fourth column BufferSaveFileDisplayInformation
    // fills for them.
    static constexpr uint16_t kLevelDigitAddr[4] = {0x7973, 0x7D62, 0x7D72, 0x7D62};
    uint16_t addr = static_cast<uint16_t>(kLevelDigitAddr[subgame & 3] + currentlySelectedSaveFile_ * 64);
    int x = (currentlySelectedSaveFile_ & 3) * 4 + (subgame & 3);
    uint16_t digit = static_cast<uint16_t>((selectedLevelTable_[x] & 0xFF) + 0x0341);
    uint16_t bottom = static_cast<uint16_t>(digit | 0x0010);
    uint8_t payload[4] = {
        static_cast<uint8_t>(digit & 0xFF), static_cast<uint8_t>(digit >> 8),
        static_cast<uint8_t>(bottom & 0xFF), static_cast<uint8_t>(bottom >> 8),
    };
    QueueStripeUpload(addr, payload, sizeof(payload), /*wideIncrement=*/true);
}

void Boot::UpdateControllerTypeDisplay() {
    // SMAS_UpdateControllerTypeDisplay_Main (Routine_Macros_SMAS.asm line
    // 8334), USA/E branch: redraws the 2-row controller-type icon toggled
    // by Select.
    static constexpr uint16_t kRow1Addr[4] = {0x7B2C, 0x7B3B, 0x7F2B, 0x7F3C}; // DATA_00B138.
    static constexpr uint16_t kRow2Addr[4] = {0x7B4B, 0x7B5A, 0x7F4A, 0x7F5B}; // DATA_00B140.
    static constexpr uint16_t kRow1Base[2] = {0x0378, 0x0368};                 // DATA_00B148.

    int slot = cursorPosIndex_ & 3;
    uint8_t ct = static_cast<uint8_t>(bus_.Read8(0x700006) & 0x01); // SRAM_SMAS_Global_ControllerTypeX

    uint16_t base = kRow1Base[ct];
    uint8_t row1[6] = {
        static_cast<uint8_t>(base & 0xFF),       static_cast<uint8_t>(base >> 8),
        static_cast<uint8_t>((base + 1) & 0xFF), static_cast<uint8_t>((base + 1) >> 8),
        static_cast<uint8_t>((base + 2) & 0xFF), static_cast<uint8_t>((base + 2) >> 8),
    };
    QueueStripeUpload(kRow1Addr[slot], row1, sizeof(row1));

    uint16_t row2Base = static_cast<uint16_t>(0x0384 + ct * 2);
    uint8_t row2[4] = {
        static_cast<uint8_t>(row2Base & 0xFF),       static_cast<uint8_t>(row2Base >> 8),
        static_cast<uint8_t>((row2Base + 1) & 0xFF), static_cast<uint8_t>((row2Base + 1) >> 8),
    };
    QueueStripeUpload(kRow2Addr[slot], row2, sizeof(row2));
}

void Boot::InitializeFileSelectMenuWindowBuffer(uint8_t openOrCloseFlag) {
    (void)openOrCloseFlag; // preserved across the call by the caller only -- not read here.

    auto put = [this](uint16_t offset, uint16_t value) {
        fileSelectWindowBuffer_[offset] = static_cast<uint8_t>(value & 0xFF);
        fileSelectWindowBuffer_[offset + 1] = static_cast<uint8_t>(value >> 8);
    };

    // CODE_00A675: blank the whole buffer.
    for (uint16_t x = 0; x <= 0x80; x += 2) {
        put(x, 0x02FF);
        put(x + 0x80, 0x02FF);
        put(x + 0x100, 0x02FF);
        put(x + 0x180, 0x02FF);
        put(x + 0x200, 0x02FF);
        put(x + 0x280, 0x02FF);
        put(x + 0x300, 0x02FF);
    }

    // Per-file cursor position: DATA_00A81B, read as a plain 8-bit-indexed
    // byte table (X/Y are 8-bit at this routine's entry -- confirmed by
    // cross-checking the resulting offsets {0xDA,0x12E,0x182,0x1D6} land
    // exactly 2 bytes before each file's own "FILE...NEW" text row below,
    // not by the (wrong) 16-bit-word-indexed reading a first pass suggests).
    static constexpr uint8_t kCursorOffset[4] = {0x00, 0x54, 0xA8, 0xFC};
    put(static_cast<uint16_t>(0xDA + kCursorOffset[currentlySelectedSaveFile_ & 3]), 0x034F);

    // CODE_00A69B: blank "FILE   NEW" text, all 4 slots.
    static constexpr uint16_t kBlankFileText[] = {0x02F2, 0x02F3, 0x02F4, 0x0351, 0x0351,
                                                   0x0351, 0x0370, 0x0371, 0x0372, 0x0373};
    for (uint16_t i = 0; i < 10; ++i) {
        uint16_t x = static_cast<uint16_t>(i * 2);
        put(static_cast<uint16_t>(0xDC + x), kBlankFileText[i]);
        put(static_cast<uint16_t>(0x130 + x), kBlankFileText[i]);
        put(static_cast<uint16_t>(0x184 + x), kBlankFileText[i]);
        put(static_cast<uint16_t>(0x1D8 + x), kBlankFileText[i]);
    }

    // CODE_00A6B8: 4-tile decorative sequence, all 4 rows.
    for (uint16_t i = 0; i < 4; ++i) {
        uint16_t x = static_cast<uint16_t>(i * 2);
        uint16_t word = static_cast<uint16_t>(0x0360 + i);
        put(static_cast<uint16_t>(0xBE + x), word);
        put(static_cast<uint16_t>(0x112 + x), word);
        put(static_cast<uint16_t>(0x166 + x), word);
        put(static_cast<uint16_t>(0x1BA + x), word);
    }

    // CODE_00A6D5: 8-tile vertical border sequence, spaced 0x2A apart.
    {
        uint16_t value = 0x02F5;
        for (uint16_t x = 0; x != 0x150; x = static_cast<uint16_t>(x + 0x2A)) {
            put(static_cast<uint16_t>(0xB8 + x), value);
            ++value;
        }
    }

    // USA/E/J1/J2 skip the SMASW-only Yoshi-icon alternate content entirely.

    // CODE_00A70D: 10-tile decorative row.
    for (uint16_t i = 0; i < 10; ++i) {
        put(static_cast<uint16_t>(0x222 + i * 2), static_cast<uint16_t>(0x038B + i));
    }

    // CODE_00A71E: controller-icon graphic, 4 rows of 4 tiles.
    static constexpr uint16_t kIconTopRow[4] = {0x0364, 0x0365, 0x0366, 0x0367};
    static constexpr uint16_t kIconUpperMiddle[4] = {0x0374, 0x0375, 0x0376, 0x0377};
    static constexpr uint16_t kIconLowerMiddle[4] = {0x036B, 0x036C, 0x036D, 0x036E};
    static constexpr uint16_t kIconBottom[4] = {0x037B, 0x037C, 0x037D, 0x037E};
    for (uint16_t i = 0; i < 4; ++i) {
        uint16_t x = static_cast<uint16_t>(i * 2);
        put(static_cast<uint16_t>(0x27C + x), kIconTopRow[i]);
        put(static_cast<uint16_t>(0x2A6 + x), kIconUpperMiddle[i]);
        put(static_cast<uint16_t>(0x2D0 + x), kIconLowerMiddle[i]);
        put(static_cast<uint16_t>(0x2FA + x), kIconBottom[i]);
    }

    // CODE_00A748: dual 1P/2P-style controller-type label (both renderings
    // built; UpdateControllerTypeDisplay's own separate VRAM targets pick
    // which is visible).
    {
        uint16_t a = 0x0368;
        uint16_t b = 0x0378;
        for (uint16_t i = 0; i < 3; ++i) {
            uint16_t x = static_cast<uint16_t>(i * 2);
            put(static_cast<uint16_t>(0x284 + x), a);
            put(static_cast<uint16_t>(0x2CA + x), a);
            put(static_cast<uint16_t>(0x2AE + x), b);
            put(static_cast<uint16_t>(0x302 + x), b);
            ++a;
            ++b;
        }
    }

    // CODE_00A767: 6-tile decorative row.
    for (uint16_t i = 0; i < 6; ++i) {
        put(static_cast<uint16_t>(0x322 + i * 2), static_cast<uint16_t>(0x0380 + i));
    }

    // Override the controller-type label with the alternate rendering if
    // SRAM_SMAS_Global_ControllerTypeX is set.
    if (bus_.Read8(0x700006) != 0) {
        put(0x302, 0x0368);
        put(0x304, 0x0369);
        put(0x306, 0x036A);
        put(0x32A, 0x0386);
        put(0x32C, 0x0387);
    }
}

void Boot::BufferFileSelectWindowRow() {
    // SMAS_BufferFileSelectWindow_Main, SMB1/SMB2U variant (Routine_Macros_SMAS.asm
    // line 7925): stream 21 tiles from fileSelectWindowBuffer_ to VRAM.
    uint8_t payload[0x15 * 2];
    std::memcpy(payload, &fileSelectWindowBuffer_[fileSelectWindowBufferIndex_], sizeof(payload));
    QueueStripeUpload(currentFileSelectMenuVRAMAddress_, payload, sizeof(payload));
    fileSelectWindowBufferIndex_ = static_cast<uint16_t>(fileSelectWindowBufferIndex_ + sizeof(payload));
    currentFileSelectMenuVRAMAddress_ = static_cast<uint16_t>(currentFileSelectMenuVRAMAddress_ + 0x20);
    --fileSelectTransitionTimer_;
}

void Boot::ClearFileSelectWindowRow() {
    // SMAS_ClearFileSelectWindow_Main, SMB1/SMB2U variant (line 8047):
    // mirror of BufferFileSelectWindowRow, restoring from the WRAM game-
    // select tilemap ($7F1000) instead.
    uint8_t payload[0x15 * 2];
    for (size_t i = 0; i < sizeof(payload); ++i) {
        payload[i] = bus_.Read8(0x7F1000 + gameSelectTilemapBufferIndex_ + static_cast<uint32_t>(i));
    }
    QueueStripeUpload(currentFileSelectMenuVRAMAddress_, payload, sizeof(payload));
    currentFileSelectMenuVRAMAddress_ = static_cast<uint16_t>(currentFileSelectMenuVRAMAddress_ - 0x20);
    gameSelectTilemapBufferIndex_ = static_cast<uint16_t>(gameSelectTilemapBufferIndex_ - 0x40);
    --fileSelectTransitionTimer_;
    if (fileSelectTransitionTimer_ == 0) {
        activeFileSelectTransitionFlag_ = 0;
        fileSelectMenuActiveFlag_ = 0;
    }
}

void Boot::BufferFileSelectWindowTwoColumnRow(uint8_t width1, uint8_t width2) {
    // SMAS_BufferFileSelectWindow_Main, Lost Levels/SMB3 variant (line
    // 7970): the on-screen layout splits each row across two 32-tile
    // tilemap halves, so this pushes two separate stripe entries per row.
    uint8_t payload[64];
    uint16_t n1 = static_cast<uint16_t>(width1 * 2);
    std::memcpy(payload, &fileSelectWindowBuffer_[fileSelectWindowBufferIndex_], n1);
    QueueStripeUpload(currentFileSelectMenuVRAMAddress_, payload, n1);
    fileSelectWindowBufferIndex_ = static_cast<uint16_t>(fileSelectWindowBufferIndex_ + n1);

    uint16_t addr2 = static_cast<uint16_t>((currentFileSelectMenuVRAMAddress_ & 0x7FE0) ^ 0x0400);
    uint16_t n2 = static_cast<uint16_t>(width2 * 2);
    std::memcpy(payload, &fileSelectWindowBuffer_[fileSelectWindowBufferIndex_], n2);
    QueueStripeUpload(addr2, payload, n2);
    fileSelectWindowBufferIndex_ = static_cast<uint16_t>(fileSelectWindowBufferIndex_ + n2);

    currentFileSelectMenuVRAMAddress_ = static_cast<uint16_t>(currentFileSelectMenuVRAMAddress_ + 0x20);
    --fileSelectTransitionTimer_;
}

void Boot::ClearFileSelectWindowTwoColumnRow(uint8_t width1, uint8_t width2) {
    // SMAS_ClearFileSelectWindow_Main, Lost Levels/SMB3 variant (line 8116).
    // NOT a simple sequential read like the open direction: after the first
    // half, the read cursor jumps by +0x7C0 (mod 0x1000) to reach the
    // second half's actual position in the $7F1000 game-select tilemap,
    // rather than just continuing from where the first half left off --
    // confirmed directly from the disassembly's own TYA;ADC #$07C0;AND
    // #$0FFF sequence, not assumed from the (different) open-direction
    // shape. gameSelectTilemapBufferIndex_ itself still only steps by a
    // flat -0x40 per call, same as the single-column variant.
    uint8_t payload[64];
    uint16_t n1 = static_cast<uint16_t>(width1 * 2);
    uint16_t y1 = gameSelectTilemapBufferIndex_;
    for (uint16_t i = 0; i < n1; ++i) {
        payload[i] = bus_.Read8(0x7F1000 + y1 + i);
    }
    QueueStripeUpload(currentFileSelectMenuVRAMAddress_, payload, n1);

    uint16_t addr2 = static_cast<uint16_t>((currentFileSelectMenuVRAMAddress_ & 0x7FE0) ^ 0x0400);
    uint16_t y2 = static_cast<uint16_t>((y1 + n1 + 0x07C0) & 0x0FFF);
    uint16_t n2 = static_cast<uint16_t>(width2 * 2);
    for (uint16_t i = 0; i < n2; ++i) {
        payload[i] = bus_.Read8(0x7F1000 + y2 + i);
    }
    QueueStripeUpload(addr2, payload, n2);

    currentFileSelectMenuVRAMAddress_ = static_cast<uint16_t>(currentFileSelectMenuVRAMAddress_ - 0x20);
    gameSelectTilemapBufferIndex_ = static_cast<uint16_t>(gameSelectTilemapBufferIndex_ - 0x40);
    --fileSelectTransitionTimer_;
    if (fileSelectTransitionTimer_ == 0) {
        activeFileSelectTransitionFlag_ = 0;
        fileSelectMenuActiveFlag_ = 0;
    }
}

void Boot::BufferSaveFileDisplayInformation(int subgame) {
    auto put = [this](uint16_t offset, uint16_t value) {
        fileSelectWindowBuffer_[offset] = static_cast<uint8_t>(value & 0xFF);
        fileSelectWindowBuffer_[offset + 1] = static_cast<uint8_t>(value >> 8);
    };

    if (subgame != 1) {
        // SMB1/SMB2U/SMB3 shared branch (CODE_00ADCE).
        for (int file = 0; file < 4; ++file) {
            uint16_t x = static_cast<uint16_t>(file * 0x54);
            uint8_t raw = selectedWorldTable_[file * 4 + subgame];
            if (raw == 0xFF) {
                continue;
            }
            uint16_t worldTile = static_cast<uint16_t>((raw + 1) | 0x0340);
            put(static_cast<uint16_t>(0xC0 + x), worldTile);
            put(static_cast<uint16_t>(0xEA + x), static_cast<uint16_t>(worldTile | 0x0010));
            put(static_cast<uint16_t>(0xEC + x), 0x02FD);
            put(static_cast<uint16_t>(0xE8 + x), 0x0351);
            put(static_cast<uint16_t>(0xEE + x), 0x0351);
            put(static_cast<uint16_t>(0xBE + x), 0x02FF);
            put(static_cast<uint16_t>(0xC2 + x), 0x02FF);
            put(static_cast<uint16_t>(0xC4 + x), 0x02FF);
            // Options::enhancedSave*: "WORLD n-m", with the dash and the
            // level digit in the columns the Lost Levels' window uses for
            // them ($02FE, and the digit in the fourth).
            const uint8_t rawLevel = selectedLevelTable_[file * 4 + subgame];
            if (EnhancedLevelSelect(subgame) && rawLevel != 0xFF) {
                const uint16_t levelTile = static_cast<uint16_t>((rawLevel + 1) | 0x0340);
                put(static_cast<uint16_t>(0xEC + x), 0x02FE);
                put(static_cast<uint16_t>(0xC4 + x), levelTile);
                put(static_cast<uint16_t>(0xEE + x), static_cast<uint16_t>(levelTile | 0x0010));
            }
        }
        // CODE_00AE19: hard-mode "A" indicator -- only ever meaningful when
        // this call is SMB1's own (SMB2U/SMB3 always mask to 2/3), reading
        // SMB1's hard-mode slots (fixed subgame index 0) regardless.
        if ((cursorPosIndex_ & 3) < 2) {
            uint16_t y = 0;
            for (int file = 0; file < 4; ++file) {
                if (hardModeWorldSelectedTable_[file * 4 + 0] != 0) {
                    put(static_cast<uint16_t>(0xE8 + y), 0x039B);
                }
                y = static_cast<uint16_t>(y + 0x54);
            }
        }
        BufferCampaignPlaces(subgame); // not in the cartridge
        return;
    }

    // SMBLL branch (CODE_00AE3A).
    for (int file = 0; file < 4; ++file) {
        uint16_t x = static_cast<uint16_t>(file * 0x54);
        uint8_t rawWorld = selectedWorldTable_[file * 4 + 1];
        if (rawWorld == 0xFF) {
            continue;
        }
        uint16_t worldTile = static_cast<uint16_t>((rawWorld + 1) | 0x0340);
        put(static_cast<uint16_t>(0xBE + x), worldTile);
        put(static_cast<uint16_t>(0xE8 + x), static_cast<uint16_t>(worldTile | 0x0010));
        put(static_cast<uint16_t>(0xEA + x), 0x02FD);
        put(static_cast<uint16_t>(0xEC + x), 0x02FE);
        put(static_cast<uint16_t>(0xC0 + x), 0x02FF);
        put(static_cast<uint16_t>(0xC2 + x), 0x02FF);

        uint8_t rawLevel = selectedLevelTable_[file * 4 + 1];
        uint16_t levelTile = static_cast<uint16_t>((rawLevel + 1) | 0x0340);
        put(static_cast<uint16_t>(0xC4 + x), levelTile);
        put(static_cast<uint16_t>(0xEE + x), static_cast<uint16_t>(levelTile | 0x0010));
    }
    BufferCampaignPlaces(1); // not in the cartridge
}

// --- A pack campaign's game select (Options::campaigns) ---------------------------------
// Not in the cartridge. The place is drawn in four columns of the file's
// row, both halves: the tens (or blank), the units -- the world's own shown
// character where the font has it (1-9, A-D), else its place as a number --
// the dash, and the level. The Lost Levels' window puts its world a column
// further left than the others', so its columns start at its world digit.

const Games::SmbCampaign* Boot::CampaignOf(int subgame) const {
    return subgame >= 0 && subgame < 3 && options_.campaigns[static_cast<size_t>(subgame)] &&
                   !options_.campaigns[static_cast<size_t>(subgame)]->worlds.empty()
               ? options_.campaigns[static_cast<size_t>(subgame)].get()
               : nullptr;
}

int Boot::CampaignCartridgeWorlds(int subgame) const {
    const Games::SmbCampaign* campaign = CampaignOf(subgame);
    if (!campaign || !campaign->add) return 0;
    return subgame == 0 ? 8 : subgame == 1 ? 13 : 7;
}

int Boot::CampaignPlaceLevels(int subgame, int place) const {
    const Games::SmbCampaign* campaign = CampaignOf(subgame);
    const int before = CampaignCartridgeWorlds(subgame);
    if (!campaign) return 1;
    if (place <= before) return subgame == 2 ? (place == 7 ? 2 : 3) : 4;
    const size_t k = static_cast<size_t>(place - before - 1);
    return k < campaign->worlds.size() ? std::max<int>(1, static_cast<int>(campaign->worlds[k].levels.size())) : 1;
}

std::array<uint16_t, 2> Boot::CampaignPlaceTiles(int subgame, int place) const {
    constexpr uint16_t kBlank = 0x02FF;
    auto digit = [](int n) { return static_cast<uint16_t>(0x0341 + n); }; // 0-9, then A-D at 10-13
    const Games::SmbCampaign* campaign = CampaignOf(subgame);
    const int before = CampaignCartridgeWorlds(subgame);
    if (campaign && place > before) {
        const size_t k = static_cast<size_t>(place - before - 1);
        const int shown = k < campaign->worlds.size() ? campaign->worlds[k].shown + 1 : 0;
        if (shown >= 1 && shown <= 13) return {kBlank, digit(shown)};
    } else if (place <= 13) {
        return {kBlank, digit(place)};
    }
    if (place < 10) return {kBlank, digit(place)};
    return {digit((place / 10) % 10), digit(place % 10)};
}

void Boot::BufferCampaignPlaces(int subgame) {
    auto put = [this](uint16_t offset, uint16_t value) {
        fileSelectWindowBuffer_[offset] = static_cast<uint8_t>(value & 0xFF);
        fileSelectWindowBuffer_[offset + 1] = static_cast<uint8_t>(value >> 8);
    };
    for (int file = 0; file < 4; ++file) {
        const int x = file * 4 + subgame;
        if (!campaignFile_[x] || selectedWorldTable_[x] == 0xFF) continue;
        const uint16_t o = static_cast<uint16_t>(file * 0x54);
        const std::array<uint16_t, 2> world = CampaignPlaceTiles(subgame, selectedWorldTable_[x]);
        const uint16_t level = static_cast<uint16_t>(0x0341 + std::min<int>(selectedLevelTable_[x], 13));
        const std::array<uint16_t, 4> top{world[0], world[1], 0x02FF, level};
        const std::array<uint16_t, 4> bottom{static_cast<uint16_t>(world[0] == 0x02FF ? 0x0351 : world[0] | 0x0010),
                                             static_cast<uint16_t>(world[1] | 0x0010), 0x02FE, static_cast<uint16_t>(level | 0x0010)};
        for (int c = 0; c < 4; ++c) {
            put(static_cast<uint16_t>(0xBE + o + c * 2), top[static_cast<size_t>(c)]);
            put(static_cast<uint16_t>(0xE8 + o + c * 2), bottom[static_cast<size_t>(c)]);
        }
    }
}

void Boot::UpdateCampaignPlaceDisplay(int x) {
    // The window's columns in VRAM: from the world digit's
    // (UpdateStartingAreaDisplayWorld's DATA_00B29F), one column left of it
    // but in The Lost Levels' window.
    static constexpr uint16_t kSlotBaseAddr[4] = {0x7971, 0x797F, 0x7D70, 0x7961};
    const int subgame = x & 3, file = x >> 2;
    const uint16_t first = static_cast<uint16_t>(kSlotBaseAddr[subgame] + file * 64 - (subgame == 1 ? 0 : 1));
    const std::array<uint16_t, 2> world = CampaignPlaceTiles(subgame, selectedWorldTable_[x]);
    const uint16_t level = static_cast<uint16_t>(0x0341 + std::min<int>(selectedLevelTable_[x], 13));
    const std::array<uint16_t, 4> top{world[0], world[1], 0x02FF, level};
    for (int c = 0; c < 4; ++c) {
        const uint16_t t = top[static_cast<size_t>(c)];
        const uint16_t b = static_cast<uint16_t>(c == 2 ? 0x02FE : t == 0x02FF ? 0x0351 : t | 0x0010);
        const uint8_t payload[4] = {static_cast<uint8_t>(t & 0xFF), static_cast<uint8_t>(t >> 8), static_cast<uint8_t>(b & 0xFF),
                                    static_cast<uint8_t>(b >> 8)};
        QueueStripeUpload(static_cast<uint16_t>(first + c), payload, sizeof(payload), /*wideIncrement=*/true);
    }
}

void Boot::GameSelectAdjustCampaign(int x) {
    // GameSelectAdjustWorldAndLevelEnhanced's cascade over the campaign's
    // places: every level of the places before the furthest, the furthest up
    // to its level. No hard-mode loop: a campaign keeps hard mode per world.
    const uint16_t dpad = static_cast<uint16_t>((pressedP1_ | pressedP2_) & (Soup::Input::kLeft | Soup::Input::kRight | Soup::Input::kB));
    if (dpad == 0) return;
    const int subgame = x & 3;
    if (maxWorldTable_[x] == 1 && maxLevelTable_[x] == 1) {
        soundCh3_ = 0x2A; // Wrong: there is only the first
        return;
    }
    soundCh3_ = 0x4C;
    int world = selectedWorldTable_[x], level = selectedLevelTable_[x];
    if (dpad & (Soup::Input::kB | Soup::Input::kRight)) {
        const int limit = world == maxWorldTable_[x] ? maxLevelTable_[x] : CampaignPlaceLevels(subgame, world);
        if (++level > limit) {
            level = 1;
            if (++world > maxWorldTable_[x]) world = 1;
        }
    } else if (--level == 0) {
        if (--world == 0) {
            world = maxWorldTable_[x];
            level = maxLevelTable_[x];
        } else {
            level = CampaignPlaceLevels(subgame, world);
        }
    }
    selectedWorldTable_[x] = static_cast<uint8_t>(world);
    selectedLevelTable_[x] = static_cast<uint8_t>(level);
    UpdateCampaignPlaceDisplay(x);
}

void Boot::BufferPlayerCountOnFile(int subgame) {
    // SMAS_BufferPlayerCountOnFile_Main: DATA_00AEC7.
    static constexpr std::array<uint16_t, 6> kIconTable = {0x039C, 0x039E, 0x0000, 0x0000, 0x039C, 0x039E};
    uint32_t relOffset = (subgame == 0) ? 0x06u : 0x103u; // fixed offset within that subgame's own save chunk.
    uint16_t cursorMasked = static_cast<uint16_t>(cursorPosIndex_ & 3);
    for (int file = 0; file < 4; ++file) {
        uint32_t addr = 0x700010 + static_cast<uint32_t>(file) * 0x120 + kSaveChunkOffsets[subgame] + relOffset;
        uint8_t raw = bus_.Read8(addr);
        if (raw == 0xFF) {
            continue; // sentinel: no icon for this file.
        }
        uint16_t tile = kIconTable[raw + cursorMasked];
        uint16_t x = static_cast<uint16_t>(file * 0x54);
        fileSelectWindowBuffer_[0xF0 + x] = static_cast<uint8_t>(tile & 0xFF);
        fileSelectWindowBuffer_[0xF0 + x + 1] = static_cast<uint8_t>(tile >> 8);
        uint16_t tile2 = static_cast<uint16_t>(tile + 1);
        fileSelectWindowBuffer_[0xF2 + x] = static_cast<uint8_t>(tile2 & 0xFF);
        fileSelectWindowBuffer_[0xF2 + x + 1] = static_cast<uint8_t>(tile2 >> 8);
    }
}

void Boot::DisplaySMB1FileSelectWindow(uint8_t openOrCloseFlag) {
    // SMAS_DisplaySMB1FileSelectWindow_Main (Routine_Macros_SMAS.asm line
    // 3621).
    if (fileSelectMenuActiveFlag_ != 0) {
        if (fileSelectTransitionTimer_ != 0) {
            ClearFileSelectWindowRow();
            return;
        }
        if (openOrCloseFlag == 0) {
            activeFileSelectTransitionFlag_ = 0;
            fileSelectMenuActiveFlag_ = 0;
            return;
        }
        soundCh3_ = 0x3F; // Define_SMAS_Sound0063_ToggleFileWindow
        gameSelectTilemapBufferIndex_ = 0x070A;
        activeFileSelectTransitionFlag_ = 1;
        fileSelectTransitionTimer_ = 0x16;
        ClearFileSelectWindowRow();
        return;
    }
    if (fileSelectTransitionTimer_ != 0) {
        BufferFileSelectWindowRow();
        return;
    }
    if (openOrCloseFlag == 0) {
        fileSelectMenuActiveFlag_ = 1;
        activeFileSelectTransitionFlag_ = 0;
        return;
    }
    soundCh3_ = 0x3F;
    for (int i = 0; i < 8; ++i) {
        uint16_t v1 = static_cast<uint16_t>(0x0300 + i);
        uint16_t v2 = static_cast<uint16_t>(0x0310 + i);
        fileSelectWindowBuffer_[0x38 + i * 2] = static_cast<uint8_t>(v1 & 0xFF);
        fileSelectWindowBuffer_[0x38 + i * 2 + 1] = static_cast<uint8_t>(v1 >> 8);
        fileSelectWindowBuffer_[0x62 + i * 2] = static_cast<uint8_t>(v2 & 0xFF);
        fileSelectWindowBuffer_[0x62 + i * 2 + 1] = static_cast<uint8_t>(v2 >> 8);
    }
    fileSelectWindowBufferIndex_ = 0;
    BufferSaveFileDisplayInformation(0);
    BufferPlayerCountOnFile(0);
    currentFileSelectMenuVRAMAddress_ = 0x78E5;
    activeFileSelectTransitionFlag_ = 1;
    fileSelectTransitionTimer_ = 0x15;
    BufferFileSelectWindowRow();
}

void Boot::DisplaySMBLLFileSelectWindow(uint8_t openOrCloseFlag) {
    // SMAS_DisplaySMBLLFileSelectWindow_Main (Routine_Macros_SMAS.asm line
    // 3721), USA/E branch (two-column layout: widths 12/9).
    if (fileSelectMenuActiveFlag_ != 0) {
        if (fileSelectTransitionTimer_ != 0) {
            ClearFileSelectWindowTwoColumnRow(0x0C, 0x09);
            return;
        }
        if (openOrCloseFlag == 0) {
            activeFileSelectTransitionFlag_ = 0;
            fileSelectMenuActiveFlag_ = 0;
            return;
        }
        soundCh3_ = 0x3F;
        gameSelectTilemapBufferIndex_ = 0x0728;
        activeFileSelectTransitionFlag_ = 1;
        fileSelectTransitionTimer_ = 0x16;
        ClearFileSelectWindowTwoColumnRow(0x0C, 0x09);
        return;
    }
    if (fileSelectTransitionTimer_ != 0) {
        BufferFileSelectWindowTwoColumnRow(0x0C, 0x09);
        return;
    }
    if (openOrCloseFlag == 0) {
        fileSelectMenuActiveFlag_ = 1;
        activeFileSelectTransitionFlag_ = 0;
        return;
    }
    soundCh3_ = 0x3F;
    for (int i = 0; i < 8; ++i) {
        uint16_t v1 = static_cast<uint16_t>(0x0300 + i);
        uint16_t v2 = static_cast<uint16_t>(0x0310 + i);
        fileSelectWindowBuffer_[0x38 + i * 2] = static_cast<uint8_t>(v1 & 0xFF);
        fileSelectWindowBuffer_[0x38 + i * 2 + 1] = static_cast<uint8_t>(v1 >> 8);
        fileSelectWindowBuffer_[0x62 + i * 2] = static_cast<uint8_t>(v2 & 0xFF);
        fileSelectWindowBuffer_[0x62 + i * 2 + 1] = static_cast<uint8_t>(v2 >> 8);
    }
    // Lost Levels' own extra decorative row (USA/E: 8 tiles starting 0x02E0
    // at buffer offset +0x8C) -- distinct from SMB1/SMB2U, which have none.
    for (int i = 0; i < 8; ++i) {
        uint16_t v = static_cast<uint16_t>(0x02E0 + i);
        fileSelectWindowBuffer_[0x8C + i * 2] = static_cast<uint8_t>(v & 0xFF);
        fileSelectWindowBuffer_[0x8C + i * 2 + 1] = static_cast<uint8_t>(v >> 8);
    }
    fileSelectWindowBufferIndex_ = 0;
    BufferSaveFileDisplayInformation(1);
    currentFileSelectMenuVRAMAddress_ = 0x78F4;
    activeFileSelectTransitionFlag_ = 1;
    fileSelectTransitionTimer_ = 0x15;
    BufferFileSelectWindowTwoColumnRow(0x0C, 0x09);
}

void Boot::DisplaySMB2UFileSelectWindow(uint8_t openOrCloseFlag) {
    // SMAS_DisplaySMB2UFileSelectWindow_Main (Routine_Macros_SMAS.asm line
    // 3914), USA/E branch.
    if (fileSelectMenuActiveFlag_ != 0) {
        if (fileSelectTransitionTimer_ != 0) {
            ClearFileSelectWindowRow();
            return;
        }
        if (openOrCloseFlag == 0) {
            activeFileSelectTransitionFlag_ = 0;
            fileSelectMenuActiveFlag_ = 0;
            return;
        }
        soundCh3_ = 0x3F;
        gameSelectTilemapBufferIndex_ = 0x0F08;
        activeFileSelectTransitionFlag_ = 1;
        fileSelectTransitionTimer_ = 0x16;
        ClearFileSelectWindowRow();
        return;
    }
    if (fileSelectTransitionTimer_ != 0) {
        BufferFileSelectWindowRow();
        return;
    }
    if (openOrCloseFlag == 0) {
        fileSelectMenuActiveFlag_ = 1;
        activeFileSelectTransitionFlag_ = 0;
        return;
    }
    soundCh3_ = 0x3F;
    for (int i = 0; i < 8; ++i) {
        uint16_t v1 = static_cast<uint16_t>(0x0300 + i);
        uint16_t v2 = static_cast<uint16_t>(0x0310 + i);
        fileSelectWindowBuffer_[0x36 + i * 2] = static_cast<uint8_t>(v1 & 0xFF);
        fileSelectWindowBuffer_[0x36 + i * 2 + 1] = static_cast<uint8_t>(v1 >> 8);
        fileSelectWindowBuffer_[0x60 + i * 2] = static_cast<uint8_t>(v2 & 0xFF);
        fileSelectWindowBuffer_[0x60 + i * 2 + 1] = static_cast<uint8_t>(v2 >> 8);
    }
    // SMB2U's own extra pair of decorative tiles (USA/E only).
    fileSelectWindowBuffer_[0x46] = 0x0B;
    fileSelectWindowBuffer_[0x47] = 0x03;
    fileSelectWindowBuffer_[0x70] = 0x1B;
    fileSelectWindowBuffer_[0x71] = 0x03;
    fileSelectWindowBufferIndex_ = 0;
    BufferSaveFileDisplayInformation(2);
    currentFileSelectMenuVRAMAddress_ = 0x7CE4;
    activeFileSelectTransitionFlag_ = 1;
    fileSelectTransitionTimer_ = 0x15;
    BufferFileSelectWindowRow();
}

void Boot::DisplaySMB3FileSelectWindow(uint8_t openOrCloseFlag) {
    // SMAS_DisplaySMB3FileSelectWindow_Main (Routine_Macros_SMAS.asm line
    // 4077), USA/E branch (two-column layout: widths 11/10).
    if (fileSelectMenuActiveFlag_ != 0) {
        if (fileSelectTransitionTimer_ != 0) {
            ClearFileSelectWindowTwoColumnRow(0x0B, 0x0A);
            return;
        }
        if (openOrCloseFlag == 0) {
            activeFileSelectTransitionFlag_ = 0;
            fileSelectMenuActiveFlag_ = 0;
            return;
        }
        soundCh3_ = 0x3F;
        gameSelectTilemapBufferIndex_ = 0x0F2A;
        activeFileSelectTransitionFlag_ = 1;
        fileSelectTransitionTimer_ = 0x16;
        ClearFileSelectWindowTwoColumnRow(0x0B, 0x0A);
        return;
    }
    if (fileSelectTransitionTimer_ != 0) {
        BufferFileSelectWindowTwoColumnRow(0x0B, 0x0A);
        return;
    }
    if (openOrCloseFlag == 0) {
        fileSelectMenuActiveFlag_ = 1;
        activeFileSelectTransitionFlag_ = 0;
        return;
    }
    soundCh3_ = 0x3F;
    for (int i = 0; i < 8; ++i) {
        uint16_t v1 = static_cast<uint16_t>(0x0300 + i);
        uint16_t v2 = static_cast<uint16_t>(0x0310 + i);
        fileSelectWindowBuffer_[0x36 + i * 2] = static_cast<uint8_t>(v1 & 0xFF);
        fileSelectWindowBuffer_[0x36 + i * 2 + 1] = static_cast<uint8_t>(v1 >> 8);
        fileSelectWindowBuffer_[0x60 + i * 2] = static_cast<uint8_t>(v2 & 0xFF);
        fileSelectWindowBuffer_[0x60 + i * 2 + 1] = static_cast<uint8_t>(v2 >> 8);
    }
    fileSelectWindowBuffer_[0x46] = 0x0C;
    fileSelectWindowBuffer_[0x47] = 0x03;
    fileSelectWindowBuffer_[0x70] = 0x1C;
    fileSelectWindowBuffer_[0x71] = 0x03;
    fileSelectWindowBufferIndex_ = 0;
    BufferSaveFileDisplayInformation(3);
    BufferPlayerCountOnFile(3);
    currentFileSelectMenuVRAMAddress_ = 0x7CF5;
    activeFileSelectTransitionFlag_ = 1;
    fileSelectTransitionTimer_ = 0x15;
    BufferFileSelectWindowTwoColumnRow(0x0B, 0x0A);
}

void Boot::DisplayFileSelectWindow(int subgame, uint8_t openOrCloseFlag) {
    // DATA_00A664 (Routine_Macros_SMAS.asm line 7569): dispatches on
    // currentlyOpenedFileSelectWindow_/cursorPosIndex_'s subgame value
    // (0=SMB1, 1=Lost Levels, 2=SMB2U, 3=SMB3).
    switch (subgame & 3) {
        case 0: DisplaySMB1FileSelectWindow(openOrCloseFlag); break;
        case 1: DisplaySMBLLFileSelectWindow(openOrCloseFlag); break;
        case 2: DisplaySMB2UFileSelectWindow(openOrCloseFlag); break;
        case 3: DisplaySMB3FileSelectWindow(openOrCloseFlag); break;
    }
}

void Boot::UpdateEraseFileMenuDisplay(uint16_t vramAddress, const uint16_t* words, int wordCount,
                                       bool wideIncrement) {
    uint8_t payload[22]; // largest use is 11 words = 22 bytes.
    for (int i = 0; i < wordCount; ++i) {
        payload[i * 2] = static_cast<uint8_t>(words[i] & 0xFF);
        payload[i * 2 + 1] = static_cast<uint8_t>(words[i] >> 8);
    }
    QueueStripeUpload(vramAddress, payload, static_cast<uint16_t>(wordCount * 2), wideIncrement);
}

void Boot::EraseFileMenuDisplayBlock(uint16_t baseAddr, int16_t delta, const uint16_t* payloadWords) {
    uint16_t addr = static_cast<uint16_t>(baseAddr + delta);
    int masked = cursorPosIndex_ & 3;
    uint16_t size1 = kEraseMenuRowSize1[masked];
    UpdateEraseFileMenuDisplay(addr, payloadWords, size1 / 2);
    if (masked == 1 || masked == 3) {
        uint16_t addr2 = static_cast<uint16_t>((addr & 0x7FE0) ^ 0x0400);
        uint16_t size2 = kEraseMenuRowSize2[masked];
        UpdateEraseFileMenuDisplay(addr2, payloadWords + size1 / 2, size2 / 2);
    }
}

void Boot::UpdateEraseFileMenuCursor() {
    // GameMode04's inline cursor-highlight redraw (Routine_Macros_SMAS.asm
    // lines 6387-6419): DATA_00B6D6. The 3-word payload uses a WIDE VMAIN
    // increment (confirmed from the size-flag byte the original writes,
    // $80 -- bit7 set), so the 3 positions land one tilemap ROW apart, not
    // one column apart -- this is a vertical 3-row cursor (matching a
    // YES/gap/NO stacked layout), not a horizontal 3-tile one.
    static constexpr std::array<uint16_t, 4> kCursorRowAddr = {0x7B12, 0x7F01, 0x7F11, 0x7B02};
    uint16_t addr = kCursorRowAddr[cursorPosIndex_ & 3];
    uint16_t payload[3] = {0x02FF, 0x02FF, 0x02FF};
    payload[eraseFileMenuCursorPos_ / 2] = 0x034F; // see this method's Boot.h comment re: which slot is YES/NO.
    UpdateEraseFileMenuDisplay(addr, payload, 3, /*wideIncrement=*/true);
}

void Boot::RedrawErasedFileStats() {
    // Post-erase stats redraw, inlined in SMAS_GameMode04_ShowEraseFileMenu_Main
    // right after SMAS_ClearSaveData_Main's call site (Routine_Macros_SMAS.asm:
    // 6475-6617, USA/E branch). DATA_00B6E0/00B6EA/00B6F4.
    static constexpr std::array<uint16_t, 4> kAddrBase = {0x7970, 0x797F, 0x7D6F, 0x7960};
    static constexpr std::array<uint16_t, 4> kSize1 = {0x000C, 0x0002, 0x000C, 0x000C};
    static constexpr std::array<uint16_t, 12> kBlankTiles = {
        0x0360, 0x0361, 0x0362, 0x0363, 0x02FF, 0x02FF,
        0x0370, 0x0371, 0x0372, 0x0373, 0x02FF, 0x02FF,
    };

    int masked = cursorPosIndex_ & 3;
    uint16_t fileDelta = static_cast<uint16_t>((currentlySelectedSaveFile_ & 3) * 64);
    uint16_t addr1 = static_cast<uint16_t>(kAddrBase[masked] + fileDelta);
    uint16_t size1Words = static_cast<uint16_t>(kSize1[masked] / 2);
    uint16_t cursor = 0;

    UpdateEraseFileMenuDisplay(addr1, &kBlankTiles[cursor], size1Words);
    cursor = static_cast<uint16_t>(cursor + size1Words);

    if (masked == 1) { // Lost Levels only: its own extra Level-digit chunk.
        uint16_t addr2 = static_cast<uint16_t>(0x7D60 + fileDelta);
        UpdateEraseFileMenuDisplay(addr2, &kBlankTiles[cursor], 5);
        cursor = static_cast<uint16_t>(cursor + 5);
    }

    uint16_t addr3 = static_cast<uint16_t>(addr1 + 0x20); // second tilemap row.
    UpdateEraseFileMenuDisplay(addr3, &kBlankTiles[cursor], size1Words);
    cursor = static_cast<uint16_t>(cursor + size1Words);

    if (masked == 1) {
        uint16_t addr4 = static_cast<uint16_t>(0x7D80 + fileDelta);
        UpdateEraseFileMenuDisplay(addr4, &kBlankTiles[cursor], 5);
    }
}

void Boot::GameMode03_InitializeEraseFileMenu() {
    // SMAS_GameMode03_InitializeEraseFileMenu_Main (Routine_Macros_SMAS.asm:
    // 6182-6282): the popup's opening slide, 2 rows/frame, top row sliding
    // up (address decreasing) and bottom row sliding down (increasing) as
    // eraseFileMenuAnimationIndex_ advances -- DATA_00B449/451 (top/bottom
    // per-frame payload pointer tables) -> DATA_00B49B/485/46F/459 and
    // DATA_00B4B1/4C7/4DD/4F3 (all 11 words each).
    static constexpr std::array<uint16_t, 11> kTopFrame0 = {0x038A, 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF,
                                                             0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x438A};
    static constexpr std::array<uint16_t, 11> kTopFrame1 = {0x038A, 0x02FF, 0x02FF, 0x02FF, 0x0398, 0x0399,
                                                              0x039A, 0x0383, 0x02FF, 0x035F, 0x438A};
    static constexpr std::array<uint16_t, 11> kTopFrame2 = {0x038A, 0x0383, 0x0395, 0x0396, 0x0397, 0x0383,
                                                              0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x438A};
    static constexpr std::array<uint16_t, 11> kTopFrame3 = {0x0388, 0x0389, 0x0389, 0x0389, 0x0389, 0x0389,
                                                              0x0389, 0x0389, 0x0389, 0x0389, 0x4388};
    static constexpr std::array<const uint16_t*, 4> kTopFrames = {kTopFrame0.data(), kTopFrame1.data(),
                                                                    kTopFrame2.data(), kTopFrame3.data()};

    static constexpr std::array<uint16_t, 11> kBottomFrame0 = {0x038A, 0x02FF, 0x02FF, 0x034F, 0x036F, 0x037F,
                                                                 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x438A};
    static constexpr std::array<uint16_t, 11> kBottomFrame1 = {0x038A, 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF,
                                                                 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x438A};
    static constexpr std::array<uint16_t, 11> kBottomFrame2 = {0x038A, 0x02FF, 0x02FF, 0x02FF, 0x0381, 0x0383,
                                                                 0x0397, 0x02FF, 0x02FF, 0x02FF, 0x438A};
    static constexpr std::array<uint16_t, 11> kBottomFrame3 = {0x8388, 0x8389, 0x8389, 0x8389, 0x8389, 0x8389,
                                                                 0x8389, 0x8389, 0x8389, 0x8389, 0xC388};
    static constexpr std::array<const uint16_t*, 4> kBottomFrames = {kBottomFrame0.data(), kBottomFrame1.data(),
                                                                       kBottomFrame2.data(), kBottomFrame3.data()};

    int frame = eraseFileMenuAnimationIndex_ & 0xF;
    int16_t delta = static_cast<int16_t>(frame * 32);
    EraseFileMenuDisplayBlock(kEraseMenuTopRowAddr[cursorPosIndex_ & 3], static_cast<int16_t>(-delta), kTopFrames[frame]);
    EraseFileMenuDisplayBlock(kEraseMenuBottomRowAddr[cursorPosIndex_ & 3], delta, kBottomFrames[frame]);

    ++eraseFileMenuAnimationIndex_;
    if (eraseFileMenuAnimationIndex_ == 4) {
        ++gameMode_;
        eraseFileMenuCursorPos_ = 0;
    }
}

void Boot::GameMode04_ShowEraseFileMenu() {
    uint16_t pressed = static_cast<uint16_t>(pressedP1_ | pressedP2_);
    uint16_t relevant = static_cast<uint16_t>(pressed &
        (Soup::Input::kA | Soup::Input::kStart | Soup::Input::kSelect | Soup::Input::kDown | Soup::Input::kUp));
    if (relevant == 0) {
        return; // CODE_00B58F: nothing pressed.
    }
    uint16_t cursorToggle = static_cast<uint16_t>(relevant & (Soup::Input::kSelect | Soup::Input::kDown | Soup::Input::kUp));
    if (cursorToggle != 0) {
        eraseFileMenuCursorPos_ ^= 0x04;
        UpdateEraseFileMenuCursor();
        soundCh3_ = 0x23; // Define_SMAS_Sound0063_StepOnLevelTile
        return;
    }
    // Only Start or A remain possible here.
    soundCh3_ = 0x05; // Define_SMAS_Sound0063_1up
    ++gameMode_;
    if (eraseFileMenuCursorPos_ == 0) {
        // NO selected -- still close the menu, but overwrite the sound.
        soundCh3_ = 0x22; // Define_SMAS_Sound0063_MessageBox
        return;
    }
    // YES selected: SMAS_ClearSaveData_Main's own body (ClearSaveChunk), its
    // tail call into SMAS_VerifySaveDataIsValid_Main, and the redraw.
    int x = ((currentlySelectedSaveFile_ & 3) << 2) | (cursorPosIndex_ & 3);
    ClearSaveChunk(x);
    VerifySaveDataIsValid();
    RedrawErasedFileStats();
    erasedChunk_ = static_cast<uint8_t>(x); // TakeErasedChunk: the app drops its randomizer record
}

void Boot::EraseChunk(int x) {
    ClearSaveChunk(x & 0x0F);
    VerifySaveDataIsValid();
}

void Boot::ClearSaveChunk(int x) {
    selectedWorldTable_[x] = 0xFF;
    selectedLevelTable_[x] = 0xFF;
    hardModeWorldSelectedTable_[x] = 0;
    uint32_t chunkOffset = 0x700010 + static_cast<uint32_t>(x >> 2) * 0x120 + kSaveChunkOffsets[x & 3];
    bus_.Write8(chunkOffset, 0xFF);
    bus_.Write8(chunkOffset + 1, 0xFF);
    // Not in the cartridge: the file's Enhanced Save section for this game
    // (Games/SMAS/EnhancedSave.h) goes with it, so a new file never
    // inherits the erased one's progress. Port-only SRAM, all zero unless
    // Enhanced Save was ever used, so this changes nothing otherwise.
    {
        namespace Ex = EnhancedSave;
        const uint32_t block = Ex::Block(static_cast<uint8_t>(x >> 2));
        uint32_t start = 0;
        uint32_t size = 0;
        if ((x & 3) == 0) {
            start = Ex::kSmb1Section;
            size = Ex::kSmb1SectionSize;
        } else if ((x & 3) == 1) {
            start = Ex::kSmbllSection;
            size = Ex::kSmbllSectionSize;
        } else if ((x & 3) == 2) {
            start = Ex::kSmb2Section;
            size = Ex::kSmb2SectionSize;
        } else if ((x & 3) == 3) {
            start = Ex::kSmb3Section;
            size = Ex::kSmb3SectionSize;
        }
        for (uint32_t i = 0; i < size; ++i) {
            bus_.Write8(block + start + i, 0x00);
        }
    }
}

void Boot::GameMode05_CloseEraseFileMenu() {
    // SMAS_GameMode05_CloseEraseFileMenu_Main (Routine_Macros_SMAS.asm:
    // 5269-5367): the mirror-image closing slide -- same two rows, opposite
    // signs from GameMode03 (top row now slides down/increasing, bottom row
    // up/decreasing), and both rows read from one fixed all-blank table
    // (DATA_00B509) every frame rather than an animated one, since closing
    // just wipes the box away rather than reverse-animating it.
    static constexpr std::array<uint16_t, 11> kBlankFrame = {0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF,
                                                               0x02FF, 0x02FF, 0x02FF, 0x02FF, 0x02FF};

    int frame = eraseFileMenuAnimationIndex_ & 0xF;
    int16_t delta = static_cast<int16_t>(frame * 32);
    EraseFileMenuDisplayBlock(kEraseMenuTopRowAddr[cursorPosIndex_ & 3], delta, kBlankFrame.data());
    EraseFileMenuDisplayBlock(kEraseMenuBottomRowAddr[cursorPosIndex_ & 3], static_cast<int16_t>(-delta), kBlankFrame.data());

    --eraseFileMenuAnimationIndex_;
    if (eraseFileMenuAnimationIndex_ < 0) {
        eraseFileMenuAnimationIndex_ = 0;
        gameMode_ = 0x02;
        canDisplayEraseFileMenuFlag_ = 0;
        gameSelectUnknown1A_ = 0;
    }
}

void Boot::GameMode06_FadeOutAfterGameSelect() {
    --screenDisplayRegister_;
    if (screenDisplayRegister_ == 0) {
        ++gameMode_;
        gameSelectUnknownRAM0000E1_ = 0;
        triangleTransitionEffectIndex_ = 0;
        screenDisplayRegister_ = 0x80; // ScreenDisplayRegister_SetForceBlank|MinBrightness00
    }
}

void Boot::HandleIRQ(Soup::Bus& bus) {
    // SMAS_IRQ: on real hardware this waits for VTIME's own HBlank, then
    // overwrites BG1HOFS with Layer1XPosBelowCursor -- the raster split
    // that makes the game-select screen's carousel/file-select window
    // scroll independently of whatever's above the split.
    bus.Write8(0x210D, static_cast<uint8_t>(layer1XPosBelowCursor_ & 0xFF));
    bus.Write8(0x210D, static_cast<uint8_t>(layer1XPosBelowCursor_ >> 8));
}

void Boot::DebugLaunchFromGameSelect(uint8_t game, uint8_t world, uint8_t level) {
    // The state GameMode01-06 leave behind for the chosen game. The file is
    // whichever SRAM_SMAS_Global_CurrentSaveFile names; the hard-mode table
    // comes back from SRAM because GameMode08 writes it out again.
    currentlySelectedSaveFile_ = static_cast<uint8_t>(bus_.Read8(0x70000E) & 0x03);
    currentlyOpenedFileSelectWindow_ = static_cast<uint8_t>(game & 0x03);
    for (uint32_t x = 0; x < 16; ++x) {
        hardModeWorldSelectedTable_[x] = bus_.Read8(0x700490 + x);
    }
    // GameSelectConfirmFile's SRAM writes: the picked world and level, and
    // SRAM_SMAS_Global_SaveFileIndex for the chosen file's chunk.
    bus_.Write8(0x700008, world);
    bus_.Write8(0x700009, level);
    const uint16_t relativeOffset =
        static_cast<uint16_t>(currentlySelectedSaveFile_ * 0x120 + kSaveChunkOffsets[currentlyOpenedFileSelectWindow_]);
    bus_.Write8(0x700004, static_cast<uint8_t>(relativeOffset & 0xFF));
    bus_.Write8(0x700005, static_cast<uint8_t>(relativeOffset >> 8));

    // The real path spends seconds on the title screen between the engine's
    // power-cycle and GameMode01's upload, and more on game select before
    // GameMode07's. The engine answers an upload trigger only once it has
    // booted (or finished the previous upload) and sees port 1 change, so
    // back-to-back uploads time out and leave the APU without its samples
    // or its music. Half a second of APU time passes before each one -- 30
    // frames of audio, rendered and dropped, standing in for those frames.
    auto letApuRun = [this]() {
        std::vector<int16_t> scratch(532 * 2);
        for (int frame = 0; frame < 30; ++frame) {
            apu_.SongProvider().RenderAudio(scratch.data(), 532, 32000);
        }
    };
    letApuRun();
    UploadMainSampleData(); // GameMode01
    letApuRun();
    GameMode07_InitializeSelectedGame();
    GameMode08_LoadSelectedGame();
}

void Boot::PrepareDetourLaunch(uint8_t game, uint8_t world, uint8_t level) {
    currentlySelectedSaveFile_ = static_cast<uint8_t>(bus_.Read8(0x70000E) & 0x03);
    currentlyOpenedFileSelectWindow_ = static_cast<uint8_t>(game & 0x03);
    for (uint32_t x = 0; x < 16; ++x) {
        hardModeWorldSelectedTable_[x] = bus_.Read8(0x700490 + x);
    }
    bus_.Write8(0x700008, world);
    bus_.Write8(0x700009, level);
    const uint16_t relativeOffset =
        static_cast<uint16_t>(currentlySelectedSaveFile_ * 0x120 + kSaveChunkOffsets[currentlyOpenedFileSelectWindow_]);
    bus_.Write8(0x700004, static_cast<uint8_t>(relativeOffset & 0xFF));
    bus_.Write8(0x700005, static_cast<uint8_t>(relativeOffset >> 8));
    // The sound engine as the real path leaves it for GameMode07: the
    // frozen game's engine (its snapshot puts it back) power-cycled as
    // SMAS_ResetToSMASTitleScreen does, the ports as it leaves them, the
    // main samples (GameMode01), and time for the engine between uploads
    // (DebugLaunchFromGameSelect's comment). A busy engine that never sees
    // port 1 change would leave the guest without its music bank.
    // WRAM as the shell's reset leaves it (all of $7E-$7F zeroed): a game
    // reached from game select never sees another game's RAM.
    for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) bus_.Write8(addr, 0x00);
    apu_.SongProvider().StopAll();
    for (uint32_t port = 0x2140; port <= 0x2143; ++port) bus_.Write8(port, 0x00);
    bus_.Write8(0x2141, 0xF0);
    auto letApuRun = [this]() {
        std::vector<int16_t> scratch(532 * 2);
        for (int frame = 0; frame < 30; ++frame) {
            apu_.SongProvider().RenderAudio(scratch.data(), 532, 32000);
        }
    };
    letApuRun();
    UploadMainSampleData();
    letApuRun();
    GameMode07_InitializeSelectedGame();
    GameMode08_LoadSelectedGame();
}

void Boot::GameMode07_InitializeSelectedGame() {
    // SEI / STZ $4200 / STZ $420C, then the "enter upload receiver" port
    // pattern (0, $FF, 0, 0 -- see HandleSPCUploads) and the per-game
    // music-bank upload through DATA_008A2D's jump table.
    bus_.Write8(0x4200, 0x00);
    bus_.Write8(0x420C, 0x00);
    bus_.Write8(0x2140, 0x00);
    bus_.Write8(0x2142, 0x00);
    bus_.Write8(0x2143, 0x00);
    bus_.Write8(0x2141, 0xFF);
    switch (currentlyOpenedFileSelectWindow_) {
        case 0: // SMAS_UploadSMB1MusicBank_Main
        case 1: // SMAS_UploadSMBLLMusicBank_Main -- a duplicate pointer to the same bank
            if (hasAudioSampleData_ && !audioSampleData_.smb1MusicBank.empty()) {
                apu_.SongProvider().UploadApuData(audioSampleData_.smb1MusicBank.data(),
                    audioSampleData_.smb1MusicBank.size());
            }
            break;
        case 2: // SMAS_UploadSMB2UMusicBank_Main ($008B27)
            if (hasAudioSampleData_ && !audioSampleData_.smb2uMusicBank.empty()) {
                apu_.SongProvider().UploadApuData(audioSampleData_.smb2uMusicBank.data(),
                    audioSampleData_.smb2uMusicBank.size());
            }
            break;
        default: // SMAS_UploadSMB3LevelMusicBank_Main ($008B37)
            if (hasAudioSampleData_ && !audioSampleData_.smb3LevelMusicBank.empty()) {
                apu_.SongProvider().UploadApuData(audioSampleData_.smb3LevelMusicBank.data(),
                    audioSampleData_.smb3LevelMusicBank.size());
            }
            break;
    }

    // Blank the palette mirror: two SMAS_DMADataBlockToRAM copies of
    // SMAS_BlankPalette's size (0x200) from SMAS_GameModeSettings_Palette[1]
    // (the game-select palette pointer's low 16 bits, $B400) in bank $02 --
    // the disassembly flags that bank as a retail glitch ("should be
    // referencing bank 3C"), so the bytes actually copied are the middle
    // of SMAS_TitleScreenTextGFX at $02B400, reproduced here through the
    // bus's sparse ROM -- into RAM_SMAS_GameSelect_UnusedPaletteBuffer
    // ($7F9000) and RAM_SMAS_Global_PaletteMirror ($7F9200). Screen is
    // force-blanked throughout and the subgame reloads CGRAM itself.
    for (uint32_t i = 0; i < 0x200; ++i) {
        uint8_t byte = bus_.Read8(0x02B400 + i);
        bus_.Write8(0x7F9000 + i, byte);
        bus_.Write8(0x7F9200 + i, byte);
    }
    // RAM_SMAS_Global_StripeImageUploadIndex = 0, table[0] = $FFFF.
    stripeUploadQueueIndex_ = 0;
    stripeUploadQueue_[0] = 0xFF;
    stripeUploadQueue_[1] = 0xFF;
    bus_.Write8(0x4200, 0x81);
    ++gameMode_;
}

void Boot::GameMode08_LoadSelectedGame() {
    // Hard-mode eligibility table -> SRAM_SMAS_GameSelect_CanSelectHardModeWorldTable.
    for (uint32_t x = 0; x < 16; ++x) {
        bus_.Write8(0x700490 + x, hardModeWorldSelectedTable_[x]);
    }
    bus_.Write8(0x70000E, currentlySelectedSaveFile_);        // SRAM_SMAS_Global_CurrentSaveFile
    bus_.Write8(0x70000F, currentlyOpenedFileSelectWindow_);  // SRAM_SMAS_Global_LastPlayedGame

    // SMAS_InitializeSelectedRAM_Main over all of bank $7F.
    for (uint32_t addr = 0x7F0000; addr <= 0x7FFFFF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    // RAM_SMAS_Global_CurrentGameX2 = (game + 1) * 2: the index the shell's
    // NMI/IRQ vectors dispatch through every frame from now on.
    uint8_t currentGameX2 = static_cast<uint8_t>((currentlyOpenedFileSelectWindow_ + 1) * 2);
    bus_.Write8(0x7FFF00, currentGameX2);
    // (SMAS_GameInitAndMainPointers lookup into ScratchRAM03-05: the entry
    // point Cartridge selects from the same index -- nothing to store.)

    // Wipe $0010-$00FF and $000200-$001DFF (the subgame's direct page and
    // low WRAM). The shell's own state lives in C++ members, so only bus
    // WRAM is affected -- exactly what the original's loops touch.
    for (uint32_t addr = 0x000010; addr <= 0x0000FF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    // `LDA #(RAMBankMirrorEnd-$0200)-RAMBankMirrorStart` is $1E00 from
    // $0200, i.e. through $1FFF -- not $1DFF.
    for (uint32_t addr = 0x000200; addr <= 0x001FFF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    // (PLB x3: the original unwinds its stack here; the JMP below never
    // returns to the shell's main loop.)

    // SMAS_LoadSaveFileData_Main (line 5495): $120 bytes of the chosen save
    // chunk (SRAM_SMAS_Global_SaveFileBaseOffset + SaveFileIndex) into
    // RAM_SMAS_Global_InitialWorld ($7FFB00...), then the world/level the
    // player picked on top, and -- SMB1 only -- the hard-mode flag from the
    // eligibility table into RAM_SMB1_Global_SaveBuffer_HardModeActiveFlag.
    // $120, not $20: the routine stores $20 at $0E and $01 at $0F, then
    // compares with `CPX.b $0E` while X is 16-bit, so the bound is $0120 --
    // a whole save file's worth, which SMB3's 262-byte slot needs (its
    // title reads $7FFC03, the menu's option set, from it).
    uint16_t saveFileIndex = bus_.Read16(0x700004); // SRAM_SMAS_Global_SaveFileIndexLo/Hi
    for (uint32_t x = 0; x < 0x120; ++x) {
        bus_.Write8(0x7FFB00 + x, bus_.Read8(0x700010 + saveFileIndex + x));
    }
    bus_.Write8(0x7FFB00, bus_.Read8(0x700008)); // SRAM_SMAS_Global_InitialSelectedWorld
    bus_.Write8(0x7FFB01, bus_.Read8(0x700009)); // SRAM_SMAS_Global_InitialSelectedLevel
    uint8_t lastPlayedGame = bus_.Read8(0x70000F);
    if (lastPlayedGame == 0) {
        uint8_t x = static_cast<uint8_t>((bus_.Read8(0x70000E) << 2) | lastPlayedGame);
        bus_.Write8(0x7FFB05, bus_.Read8(0x700490 + x));
    }
    // SRAM_SMAS_Global_UnusedRAM701FF8/9, which SMB1's CODE_05EBAB uses
    // to park a finished game's progress while the ending's "continue"
    // restarts world 1 in hard mode. A new game clears them.
    bus_.Write8(0x701FF8, 0x00);
    bus_.Write8(0x701FF9, 0x00);
    // The !SMASGames_SMB3 arm: RAM_SMB3_Global_FurthestReachedWorld
    // ($7FFF02) from the chosen save chunk's first byte. SMB3 is not
    // ported, but the write is the shell's and costs nothing.
    bus_.Write8(0x7FFF02, bus_.Read8(0x700010 + saveFileIndex));
    // `JMP [ScratchRAM03]` -> SMB1_InitAndMainLoop_Main etc.: Cartridge
    // sees the nonzero $7FFF00 after this frame and starts that module.
}

// SMAS_GameMode09_LoadGameDemo_Main ($008238): the title screen's idle
// timeout, which launches one of the four games in attract mode. Almost
// the same hand-off as GameMode08, but the save file comes from a
// premade one in ROM rather than SRAM, and the game is picked by a
// counter in SRAM that advances every time.
//
// The USA build takes the *if* arm of (!ROM_SMAS_U|!ROM_SMAS_E|
// !ROM_SMAS_J1|!ROM_SMAS_J2), which skips the SEI / force-blank / HDMA
// preamble the other builds do and wraps the demo counter with `AND #$03`
// instead of `CMP #$05`.
void Boot::GameMode09_LoadGameDemo() {
    // The demo that runs is the *old* counter (PHA before the INC); the
    // stored one is already the next.
    const uint8_t demo = bus_.Read8(0x701FF0); // SRAM_SMAS_TitleScreen_CurrentGameDemo
    bus_.Write8(0x701FF0, static_cast<uint8_t>((demo + 1) & 0x03));
    currentlySelectedSaveFile_ = 0;
    bus_.Write8(0x701FF2, 0x01); // SRAM_SMAS_Global_RunningDemoFlag
    for (uint32_t x = 0; x < 16; ++x) {
        bus_.Write8(0x700490 + x, hardModeWorldSelectedTable_[x]);
    }
    // SMAS_InitializeSelectedRAM_Main over all of bank $7F.
    for (uint32_t addr = 0x7F0000; addr <= 0x7FFFFF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    // RAM_SMAS_Global_CurrentGameX2 = (demo + 1) * 2 -- the same index
    // Cartridge dispatches every frame on. Demos 1-3 are SMBLL/SMB2U/
    // SMB3, which are not ported: Cartridge bounces those straight back
    // to the title screen, exactly as picking them in game select does.
    bus_.Write8(0x7FFF00, static_cast<uint8_t>((demo + 1) * 2));
    // (SMAS_GameInitAndMainPointers into ScratchRAM03-05, and the
    // `JMP [ScratchRAM03]` at the end. The disassembly flags that jump
    // as a latent glitch: SMAS_InitializeSelectedRAM's `STZ.b $02` runs
    // with a 16-bit accumulator, so it clears $03 as well and the low
    // byte of the entry point is lost. It is harmless only because all
    // four games' InitAndMainLoop entries have a $00 low byte. Nothing
    // to reproduce here -- the port dispatches on $7FFF00.)
    for (uint32_t addr = 0x000010; addr <= 0x0000FF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    for (uint32_t addr = 0x000200; addr <= 0x001FFF; ++addr) {
        bus_.Write8(addr, 0x00);
    }

    // The premade save file: $106 bytes from SMAS_PremadeSaveFileData
    // ($008DE3) at this demo's offset. The four offsets are only 9, 8
    // and 9 bytes apart, so demos 0-2 read straight on through the ones
    // after them -- deliberate, the subgame only looks at its own head.
    static constexpr uint16_t kPremadeSaveFileOffsets[4] = {0x0000, 0x0009, 0x0011, 0x001A};
    const uint16_t offset = kPremadeSaveFileOffsets[demo & 0x03];
    for (uint32_t x = 0; x < 0x0106; ++x) {
        bus_.Write8(0x7FFB00 + x, bus_.Read8(0x008DE3 + offset + x));
    }
    bus_.Write8(0x7FFB00, 0x00); // RAM_SMAS_Global_InitialWorld
    bus_.Write8(0x7FFB01, 0x00); // RAM_SMAS_Global_InitialLevel
}

void Boot::ResetToTitleScreen() {
    // SMAS_TurnOffIO_Main + the explicit STZs: NMI/IRQ and HDMA off.
    bus_.Write8(0x4200, 0x00);
    bus_.Write8(0x420C, 0x00);
    // (TCS: stack rewound to RAM_SMAS_Global_StartOfStack -- no analogue.)
    soundCh1_ = 0;
    soundCh2_ = 0;
    musicCh1_ = 0;
    soundCh3_ = 0;
    bus_.Write8(0x2140, 0x00);
    bus_.Write8(0x2141, 0x00);
    bus_.Write8(0x2142, 0x00);
    bus_.Write8(0x2143, 0x00);
    bus_.Write8(0x2141, 0xF0);
    // SMAS_InitializeMostRAM_UploadSPCEngine: WRAM zeroed (this Boot was
    // just constructed, so its members already are; the bus's WRAM is
    // zeroed here) and the engine re-uploaded (power-cycle).
    for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) {
        bus_.Write8(addr, 0x00);
    }
    InitializeMostRAMAndUploadSPCEngine();
    gameMode_ = 0;
    titleScreenState_ = 0x03;
    screenDisplayRegister_ = 0x01;
    irqEnableFlag_ = 1;
    bus_.Write8(0x701FF2, 0x00); // SRAM_SMAS_Global_RunningDemoFlag
    bus_.Write8(0x7FFF00, 0x00); // RAM_SMAS_Global_CurrentGameX2
    bus_.Write8(0x4200, 0x81);
    splashScreenDisplayTimer_ = 0x81;
    // JMP SMAS_InitAndMainLoop_CODE_00807D: the main loop resumes with the
    // next RunFrame().
}

void Boot::ResetToGameSelect() {
    ResetToTitleScreen();
    gameMode_ = 0x01; // GameMode01_InitializeGameSelectScreen next frame
}

void Boot::CompressOAMTileSizeBuffer() {
    for (int i = 0; i < 32; ++i) {
        upperOAMBuffer_[i] = static_cast<uint8_t>(
            (oamTileSizeBuffer_[i * 4 + 0] & 0x03) |
            ((oamTileSizeBuffer_[i * 4 + 1] & 0x03) << 2) |
            ((oamTileSizeBuffer_[i * 4 + 2] & 0x03) << 4) |
            ((oamTileSizeBuffer_[i * 4 + 3] & 0x03) << 6));
    }
}

} // namespace Games::SMAS
