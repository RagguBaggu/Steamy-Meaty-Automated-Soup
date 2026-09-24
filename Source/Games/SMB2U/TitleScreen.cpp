// SMB2U_ProcessTitleScreen: the title screen, story crawl and character
// select, as one blocking routine on the game fiber (plan milestone M1).
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json. The macro is defined at line
// 45993 and placed at $128F48 (a shift-0 region, so its CODE_1289xx/
// CODE_1290xx labels are cartridge addresses).
//
// Status: only the head is translated -- far enough to switch NMI on, which
// is what makes the VBlank path run at all. Everything from CODE_14D84E on
// is still a blocking stub.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

void Game::ProcessTitleScreen() {
    // SMB2U_ProcessTitleScreen_Main ($128F48).
    Stub("SMB2U_UploadTitleScreenGraphics_Main", "M1");
    Stub("SMB2U_UploadCharacterSelectScreenGraphics_Main", "M1");

    // CODE_128F50: an empty stripe table, the title's layers and Mode 2.
    W8(StripeImageUploadTable::LowByte(0), 0xFF);
    W8(0x7F0002, 0xFF);
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Ram::Global_BG1AddressAndSize, 0x03);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode02Enable));
    Stub("CODE_14F953", "M1");
    Stub("SMB2U_BufferTitleScreenPaletteData_Main", "M1");

    // $0100 = $40: the VBlank routine's "not in a level" path (bit 7 clear:
    // stripes only). Screen blanked and NMI on -- the first $4200 write with
    // bit 7 set anywhere on the power-on path.
    W8(0x0100, 0x40);
    W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, 0x80);
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80);
    WriteNmiTimen(0x81);
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    // Stripe images 1 and 2 of DATA_15E000 (the title's border and logo --
    // bank $15, mapped with M1; until then the bus's open-bus $FF ends each
    // list at once).
    W8(Ram::Global_StripeImageToUpload, 0x01);
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
    W8(Ram::Global_StripeImageToUpload, 0x02);
    WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);

    BlockingStub("SMB2U_ProcessTitleScreen from JSL CODE_14D84E ($128F9A)", "M1");
}

} // namespace Games::SMB2U
