// SMB2U_ProcessTitleScreen: the title screen and the story crawl (M1),
// one blocking routine on the game fiber. Character select is NOT part of
// it -- on Start this returns, and the per-life character select runs later
// on the level path.
//
// This is also the SMAS attract demo for SMB2: the shell's GameMode09 sets
// RAM_SMAS_Global_RunningDemoFlag and launches SMB2U, and the only places
// SMB2U reads that flag are here -- the title runs, and its timeout (or
// Start) hands control back to the shell.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json. The macro is placed at
// $128F48 (a shift-0 region). The routine is a web of BRL jumps between
// its labels, so it is translated with gotos on those labels rather than
// restructured -- the labels are the map back to the listing.
//
// Scratch $14-$16 are the player's position bytes in a level; here they
// hold the story text's next VRAM address ($14:$15) and a stripe header
// byte ($16).

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

// Graphics sources, read from the cartridge's own upload code (see the
// SMB2U_GFX_* manifest entries).
constexpr uint32_t kGFX_TitleScreenBorder = 0x198000;
constexpr uint32_t kGFX_TitleScreenLogo = 0x19A000;
constexpr uint32_t kGFX_TitleScreenCharacters = 0x199000;
constexpr uint32_t kGFX_GameOverTiles = 0x19F000;
constexpr uint32_t kGFX_Curtain = 0x19B000;
constexpr uint32_t kGFX_CharacterSelectCharacters = 0x19A800;
constexpr uint32_t kGFX_ErrorMessageFont = 0x199800;

// SMB2U_TitleScreenSlotMachineAndWarpZoneBGPaletteData ($15E715), rows of
// 16 colours; Row02 has a title-screen and a slot-machine variant.
constexpr uint32_t kPal_Row00 = 0x15E715;
constexpr uint32_t kPal_Row01 = 0x15E735;
constexpr uint32_t kPal_Row03 = 0x15E775;
constexpr uint32_t kPal_Row04 = 0x15E795;
constexpr uint32_t kPal_Row05 = 0x15E7B5;
constexpr uint32_t kPal_Row06 = 0x15E7D5;
constexpr uint32_t kPal_Row07 = 0x15E7F5;
constexpr uint32_t kPal_Row02_TitleScreen = 0x15E815;

// SMB2U_TitleScreenStoryTextStripeImages ($15E835).
constexpr uint32_t kStory_Header = 0x15E835;      // dw "STORY"
constexpr uint32_t kStory_LinePtrsHi = 0x15E83F;
constexpr uint32_t kStory_LinePtrsLo = 0x15E850;
constexpr uint8_t kStory_Bank = 0x15;             // #SMB2U_TitleScreenStoryTextStripeImages_Main>>16

// SMB2U_LevelPreviewTilemaps_Ptrs ($15EF00), 3-byte long pointers.
constexpr uint32_t kLevelPreviewTilemapPtrs = 0x15EF00;

} // namespace

void Game::ProcessTitleScreen() {
    // SMB2U_ProcessTitleScreen_Main ($128F48).
    UploadTitleScreenGraphics();
    UploadCharacterSelectScreenGraphics();

CODE_128F50:
    W8(StripeImageUploadTable::LowByte(0), 0xFF);
    W8(0x7F0002, 0xFF);
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Ram::Global_BG1AddressAndSize, 0x03);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode02Enable));
    ClearVram_CODE_14F953();
    BufferTitleScreenPaletteData();
    // $0100 = $40: the VBlank routine's "not in a level" path (stripes
    // only). Screen blanked, NMI on.
    W8(0x0100, 0x40);
    W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, 0x80);
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80);
    WriteNmiTimen(0x81);
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    W8(Ram::Global_StripeImageToUpload, 0x01); // DATA_15E000[1]: the border
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    W8(Ram::Global_StripeImageToUpload, 0x02); // DATA_15E000[2]: the logo
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    UploadTitleStripesAndPreview_CODE_14D84E();
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_TitleScreen));
    FadeIn_CODE_11962D();
    W8(Ram::Global_FrameCounter, 0x03);
    W8(Ram::TitleScreen_CurrentStateTimer, 0x25); // USA: the else of the PAL ifdef ($1E)
    W8(0x14, 0x0C);
    W8(0x15, 0xA7); // USA: the else of the Japanese ifdef ($87)
    W8(0x16, 0x62);
    W8(Ram::TitleScreen_DoneDisplayingTextFlag, 0x00);
    W8(Ram::TitleScreen_ClearTitleScreenFlag, 0x00);
    W8(Ram::TitleScreen_StoryTextDisplayIndex, 0x00);
    W8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer, 0x00);

CODE_128FBE:
    // The title's wait, before the story starts.
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    if (R8(Ram::TitleScreen_ClearTitleScreenFlag) != 0) {
        goto CODE_12900E;
    }
CODE_128FC6:
    W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
    if ((R8(Ram::Global_FrameCounter) & 0x0F) != 0) {
        goto CODE_129069;
    }
    // CODE_128FD1: every 16 frames, count the state timer down; at 6, start
    // clearing the title away.
    W8(Ram::TitleScreen_CurrentStateTimer, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentStateTimer) - 1));
    if (R8(Ram::TitleScreen_CurrentStateTimer) != 0x06) {
        goto CODE_129069;
    }
    W8(Ram::TitleScreen_ClearTitleScreenFlag, static_cast<uint8_t>(R8(Ram::TitleScreen_ClearTitleScreenFlag) + 1));
    W8(StripeImageUploadTable::LowByte(0), R8(0x14));
    W8(StripeImageUploadTable::HighByte(0), R8(0x15));
    W8(StripeImageUploadTable::LowByte(1), static_cast<uint8_t>(R8(0x16) & 0xC0));
    W8(StripeImageUploadTable::HighByte(1), static_cast<uint8_t>(R8(0x16) & 0x3F));
    W8(0x15, 0xC6);
    W8(0x16, 0x66);
    W8(StripeImageUploadTable::LowByte(2), 0xBD);
    W8(StripeImageUploadTable::HighByte(2), 0x09);
    W8(StripeImageUploadTable::LowByte(3), 0xFF);
    goto CODE_129069;

CODE_12900E:
    // One fill stripe per frame, walking down the screen, clearing it.
    W8(StripeImageUploadTable::LowByte(0), R8(0x14));
    W8(StripeImageUploadTable::HighByte(0), R8(0x15));
    W8(StripeImageUploadTable::LowByte(1), static_cast<uint8_t>(R8(0x16) & 0xC0));
    W8(StripeImageUploadTable::HighByte(1), static_cast<uint8_t>(R8(0x16) & 0x3F));
    W8(StripeImageUploadTable::LowByte(2), 0xBD);
    W8(StripeImageUploadTable::HighByte(2), 0x09);
    W8(StripeImageUploadTable::LowByte(3), 0xFF);
    if (R8(0x14) == 0x0D && R8(0x15) < 0xE0) { // CMP #$0D / BNE; CMP #$E0 / BCS
        W8(StripeImageUploadTable::HighByte(1), 0x28);
    }
    // CODE_129046: $14:$15 += $20
    {
        const unsigned sum = R8(0x15) + 0x20u;
        W8(0x15, static_cast<uint8_t>(sum));
        W8(0x14, static_cast<uint8_t>(R8(0x14) + (sum >> 8)));
    }
    if (R8(0x14) == 0x0E && (R8(0x15) & 0xF0) == 0xE0) {
        W8(Ram::Global_FrameCounter, 0x20);
        WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
        goto CODE_12908D;
    }

CODE_129069:
    if (R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8)) {
        goto CODE_12916C;
    }
    W8(0x0712, static_cast<uint8_t>(R8(Ram::Global_ControllerPress2) & Joy::X));
    if (static_cast<uint8_t>((R8(Ram::Global_ControllerPress1) & (Joy::Y >> 8)) | R8(0x0712)) != 0) {
        // X or Y: back to the SMAS title (the standalone build's
        // SMB2U_ResetGame is the other arm).
        FadeOut_CODE_11961C();
        ExitToShell();
    }
    goto CODE_128FBE;

CODE_12908D:
    // The story crawl's per-frame loop.
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    if (R8(Ram::TitleScreen_DoneDisplayingTextFlag) != 0) {
        goto CODE_129166;
    }
    if (R8(Ram::TitleScreen_StoryTextDisplayIndex) == 0x09) {
        goto CODE_1290D1;
    }
    if (R8(Ram::TitleScreen_StoryTextDisplayIndex) != 0x00) {
        goto CODE_1290E2;
    }
    W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) - 1));
    if (!(R8(Ram::Global_FrameCounter) & 0x80)) { // DEC / BMI CODE_1290A9
        goto CODE_129166;
    }
    // CODE_1290A9: the "STORY" header, a 5-character stripe at VRAM $0C8E.
    W8(StripeImageUploadTable::LowByte(0), 0x0C);
    W8(StripeImageUploadTable::HighByte(0), 0x8E);
    W8(StripeImageUploadTable::LowByte(1), 0x00);
    W8(StripeImageUploadTable::HighByte(1), 0x09);
    for (int x = 0x08; x >= 0; x -= 2) { // 16-bit copy, X 8-bit, BPL
        W16(StripeImageUploadTable::LowByte(2) + static_cast<uint32_t>(x), R16(kStory_Header + static_cast<uint32_t>(x)));
    }
    W8(StripeImageUploadTable::LowByte(7), 0xFF);

CODE_1290D1:
    W8(Ram::TitleScreen_StoryTextDisplayIndex, static_cast<uint8_t>(R8(Ram::TitleScreen_StoryTextDisplayIndex) + 1));
    W8(0x14, 0x0C);
    W8(0x15, 0xE6);
    W8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer, 0x40); // USA ($36 PAL)
    goto CODE_129166;

CODE_1290E2:
    W8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer,
       static_cast<uint8_t>(R8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer) - 1));
    if (!(R8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer) & 0x80)) { // BPL
        goto CODE_129166;
    }
    W8(Ram::TitleScreen_WaitBeforeDisplayingNextLineOfTextTimer, 0x40);
    // The next story line: a 20-character stripe at $14:$15.
    W8(StripeImageUploadTable::LowByte(0), R8(0x14));
    W8(StripeImageUploadTable::HighByte(0), R8(0x15));
    W8(StripeImageUploadTable::LowByte(1), 0x00);
    W8(StripeImageUploadTable::HighByte(1), 0x27);
    {
        const uint8_t x = static_cast<uint8_t>(R8(Ram::TitleScreen_StoryTextDisplayIndex) - 1);
        W8(Ram::Global_ScratchRAM00 + 0x05, kStory_Bank);
        W8(Ram::Global_ScratchRAM00 + 0x04, R8(kStory_LinePtrsHi + x));
        W8(Ram::Global_ScratchRAM00 + 0x03, R8(kStory_LinePtrsLo + x));
        const uint32_t ptr = static_cast<uint32_t>(R8(Ram::Global_ScratchRAM00 + 0x03) |
                                                   (R8(Ram::Global_ScratchRAM00 + 0x04) << 8) |
                                                   (R8(Ram::Global_ScratchRAM00 + 0x05) << 16));
        uint8_t y = 0;
        for (int n = 0x13; n >= 0; --n) { // LDX #$13 ... DEX / BPL: 20 words
            W16(StripeImageUploadTable::LowByte(2) + y, R16(ptr + y));
            y = static_cast<uint8_t>(y + 2);
        }
        W8(StripeImageUploadTable::LowByte(2) + y, 0xFF);
    }
    W8(Ram::TitleScreen_StoryTextDisplayIndex, static_cast<uint8_t>(R8(Ram::TitleScreen_StoryTextDisplayIndex) + 1));
    {
        const unsigned sum = R8(0x15) + 0x40u; // two rows further down
        W8(0x15, static_cast<uint8_t>(sum));
        W8(0x14, static_cast<uint8_t>(R8(0x14) + (sum >> 8)));
    }
    if (R8(Ram::TitleScreen_StoryTextDisplayIndex) < 0x09) {
        goto CODE_129166;
    }
    if (R8(Ram::TitleScreen_StoryTextDisplayIndex) == 0x09) {
        // The first page is full: wipe it the way the title was wiped.
        W8(Ram::TitleScreen_CurrentStateTimer, 0x09);
        W8(Ram::Global_FrameCounter, 0x03);
        W8(0x14, 0x0C);
        W8(0x15, 0xA7);
        W8(0x16, 0x62);
        W8(Ram::TitleScreen_ClearTitleScreenFlag, 0x00);
        goto CODE_128FC6;
    }
    // CODE_129157
    if (R8(Ram::TitleScreen_StoryTextDisplayIndex) < 0x12) {
        goto CODE_129166;
    }
    W8(Ram::TitleScreen_DoneDisplayingTextFlag, static_cast<uint8_t>(R8(Ram::TitleScreen_DoneDisplayingTextFlag) + 1));
    W8(Ram::TitleScreen_CurrentStateTimer, 0x25);
    W8(Ram::Global_FrameCounter, 0x03);

CODE_129166:
    if (!(R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8))) {
        goto CODE_129192;
    }
CODE_12916C:
    // Start. The SMAS arm fades the music and, in the attract demo, goes
    // back to the shell instead of starting a game.
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
        goto CODE_1291A2;
    }
    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Correct));
    for (uint8_t y = 0; y < 0xF0; ++y) { // clear $00-$EF
        W8(Ram::Global_ScratchRAM00 + y, 0x00);
    }
    HideOam_CODE_14F9F0();
    return;

CODE_129192:
    W8(0x0712, static_cast<uint8_t>(R8(Ram::Global_ControllerPress2) & Joy::X));
    if (static_cast<uint8_t>((R8(Ram::Global_ControllerPress1) & (Joy::Y >> 8)) | R8(0x0712)) == 0) {
        goto CODE_1291AA;
    }
CODE_1291A2:
    FadeOut_CODE_11961C();
    ExitToShell(); // JML SMAS_ResetToSMASTitleScreen_Main

CODE_1291AA:
    // After the story: count down to the title restarting (or, in the
    // attract demo, to returning to the shell).
    if (R8(Ram::TitleScreen_DoneDisplayingTextFlag) == 0) {
        goto CODE_12908D;
    }
    W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
    if ((R8(Ram::Global_FrameCounter) & 0x0F) != 0) {
        goto CODE_12908D;
    }
    W8(Ram::TitleScreen_CurrentStateTimer, static_cast<uint8_t>(R8(Ram::TitleScreen_CurrentStateTimer) - 1));
    if (R8(Ram::TitleScreen_CurrentStateTimer) != 0x14) { // USA ($17 PAL)
        goto CODE_12908D;
    }
    // CODE_1291C5
    FadeOut_CODE_11961C();
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::TurnOn);
    WriteNmiTimen(0x00);
    if (R8(Smas::SRAM_SMAS_Global_RunningDemoFlag) != 0) {
        // JML SMAS_CopyOfResetToSMASTitleScreen_Main. The port treats it
        // as SMAS_ResetToSMASTitleScreen, as SMB1 does: Boot's
        // ResetToTitleScreen does the shell's side of both.
        ExitToShell();
    }
    goto CODE_128F50;
}

void Game::UploadTitleScreenGraphics() {
    // SMB2U_UploadTitleScreenGraphics_Main ($1387D8).
    UploadVram(kGFX_TitleScreenBorder, 0x0800, 0x2000);
    UploadVram(kGFX_TitleScreenLogo, 0x0800, 0x2400);
    UploadVram(kGFX_TitleScreenCharacters, 0x0800, 0x2800);
    UploadVram(kGFX_GameOverTiles, 0x0800, 0x2C00);
}

void Game::UploadCharacterSelectScreenGraphics() {
    // SMB2U_UploadCharacterSelectScreenGraphics_Main ($138846).
    UploadVram(kGFX_Curtain, 0x1000, 0x3000);
    UploadVram(kGFX_CharacterSelectCharacters, 0x0800, 0x3800);
    UploadVram(kGFX_ErrorMessageFont, 0x0800, 0x3C00);
}

void Game::BufferTitleScreenPaletteData() {
    // SMB2U_BufferTitleScreenPaletteData_Main ($13DC5E): palette rows 0-7
    // (row 2's title-screen variant), then BRL into
    // SMB2U_BufferSlotMachineAndWarpZonePaletteData's tail at CODE_13DEDC,
    // which flags the whole palette for upload.
    for (uint32_t x = 0; x != 0x20; x += 2) {
        W16(PaletteMirror::LowByte(0x00) + x, R16(kPal_Row00 + x));
        W16(PaletteMirror::LowByte(0x10) + x, R16(kPal_Row01 + x));
        W16(PaletteMirror::LowByte(0x30) + x, R16(kPal_Row03 + x));
        W16(PaletteMirror::LowByte(0x40) + x, R16(kPal_Row04 + x));
        W16(PaletteMirror::LowByte(0x50) + x, R16(kPal_Row05 + x));
        W16(PaletteMirror::LowByte(0x60) + x, R16(kPal_Row06 + x));
        W16(PaletteMirror::LowByte(0x70) + x, R16(kPal_Row07 + x));
    }
    for (uint32_t x = 0; x != 0x20; x += 2) { // CODE_13DC9B
        W16(PaletteMirror::LowByte(0x20) + x, R16(kPal_Row02_TitleScreen + x));
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01); // CODE_13DEDC
}

void Game::UploadTitleStripesAndPreview_CODE_14D84E() {
    // CODE_14D84E ($14D84E): DATA_11C1D0's stripe images 3 and 4 through the
    // global wait, then the level-preview tilemap.
    W8(Ram::Global_StripeImageToUpload, 0x03);
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::Global_StripeImageToUpload, 0x04);
    WaitForVBlank_Global(FBlank::Keep);
    UploadLevelPreviewLevelTilemap();
}

void Game::UploadLevelPreviewLevelTilemap() {
    // SMB2U_UploadLevelPreviewLevelTilemap_Main ($12F9BF; the listing's
    // $12F9C3, shift -4): the current world's 20 x 10 tile preview, written
    // straight to VRAM $0566-$06A5 through the data port. "Called on the
    // title screen and when advancing to a new level."
    const uint8_t actualWorld = static_cast<uint8_t>(R8(Ram::Level_CurrentWorld) & 0x0F);
    W8(Ram::Level_CurrentWorld, actualWorld);
    // Not in the cartridge: the picture of the randomizer's slot's world.
    const uint8_t world = rando_.inContent ? RandoWorldOfLevel(rando_.slot) : actualWorld;
    // ASL / CLC / ADC: the carry the loop's CLC-less ADC below starts with.
    const unsigned x3 = static_cast<unsigned>(world << 1) + world;
    bool carry = x3 > 0xFF;
    const uint8_t x = static_cast<uint8_t>(x3);
    W8(Ram::Global_ScratchRAM00 + 0x02, R8(kLevelPreviewTilemapPtrs + x));
    W8(Ram::Global_ScratchRAM00 + 0x03, R8(kLevelPreviewTilemapPtrs + x + 1));
    W8(Ram::Global_ScratchRAM00 + 0x04, R8(kLevelPreviewTilemapPtrs + x + 2));
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    // REP #$30
    const uint32_t ptr = static_cast<uint32_t>(R8(Ram::Global_ScratchRAM00 + 0x02) |
                                               (R8(Ram::Global_ScratchRAM00 + 0x03) << 8) |
                                               (R8(Ram::Global_ScratchRAM00 + 0x04) << 16));
    W16(Ram::Global_ScratchRAM00, 0x0566);
    uint16_t y = 0;
    uint16_t a;
    do { // CODE_12F9F2
        uint16_t count = 0x0026;
        W16(Reg::VRAMAddressLo, R16(Ram::Global_ScratchRAM00));
        do { // CODE_12F9FA
            W16(Reg::WriteToVRAMPortLo, R16((ptr + y) & 0xFFFFFF));
            y = static_cast<uint16_t>(y + 2);
            count = static_cast<uint16_t>(count - 2);
        } while (!(count & 0x8000));
        // ADC #$0020 with no CLC: the carry is whatever the last carry-
        // setting instruction left (see above, then CMP below).
        const unsigned sum = R16(Ram::Global_ScratchRAM00) + 0x20u + (carry ? 1u : 0u);
        a = static_cast<uint16_t>(sum);
        W16(Ram::Global_ScratchRAM00, a);
        carry = a >= 0x06A6; // CMP #$06A6
    } while (a != 0x06A6);
    // SEP #$30 / RTL
}

} // namespace Games::SMB2U
