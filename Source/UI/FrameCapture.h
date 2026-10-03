#pragma once

#include <string>

namespace UI {

struct UIContext;

// Everything needed to study one frame offline, for whichever program is
// running (SMAS shell included). Written to
// Captures/<game>_<date>-<time>_f<frame>/:
//
//   vram.bin (64 KB)  cgram.bin (512)  oam.bin (544)
//   wram.bin (128 KB, $7E0000-$7FFFFF)  sram.bin (8 KB)
//   screen.bmp        the rendered picture
//   regs.txt          the PPU's BG/OBJ/colour-math/window registers
//   info.txt          game, frame counts, input, the game's watch list
//                     (UI/GameTools.h), and for SMB2U/SMB3 every stub
//                     reached so far
//   ram_names.txt     SMB1/SMBLL only: every named RAM variable and its
//                     bytes, from the game's RamMap()
//
// SMB1 can also write the legacy flat set (capture.vram, capture.wram,
// capture.smb1ram, capture.ppm, ...) into the working directory, which
// Tools/Smb1PlayerProbe/l2_model.py and l2_stream.py read.
struct CaptureResult {
    bool ok = false;
    std::string directory; // where it went
    std::string message;   // for the UI and the log
};
CaptureResult CaptureFrame(UIContext& ctx, bool alsoWriteLegacySmb1Files);

// The "also write capture.*" setting's default: on in a development build,
// off in a portable one, whose working directory is the player's install
// folder (Platform/DataRoot.h).
bool LegacySmb1CaptureDefault();

// The last capture's result, for the page that shows it.
const CaptureResult& LastCapture();

} // namespace UI
