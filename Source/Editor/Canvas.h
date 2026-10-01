#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Games/Common/Foreign.h"

namespace Games::SMAS {
class Cartridge;
}
namespace Platform {
struct Machine;
}

// The level canvas (docs/EDITOR_PLAN.md, E1 step 3): a level drawn whole,
// left to right, as its own game decodes it -- read-only for now.
namespace Editor {

struct LevelCanvas {
    static constexpr int kScreenWidth = 256;
    static constexpr int kHeight = 240; // 30 tile rows: the status bar's and the level's 13 metatile rows
    int screens = 0;
    std::vector<uint32_t> rgba; // Width() x kHeight, row-major, as Soup::PPU's framebuffer
    int Width() const { return screens * kScreenWidth; }
};

// SMB1 and The Lost Levels (`gameX2` 2 or 4): the level `start` names,
// entered on `machine`'s cartridge by its own test start
// (Cartridge::StartTestLevel), then built ahead a metatile at a time by the
// game's own column pipeline (Game::DebugScrollOneMetatile, the same steps
// the camera triggers). After each step's VBlank the new columns are read
// out of BG1's tilemap in VRAM -- the game's own Map16 conversion -- and
// drawn with VRAM's 4bpp characters and CGRAM's palettes over the backdrop
// colour. The canvas stops a screen past the column where the game's object
// stream reaches its $FD (its parser's own test), so a level's last objects
// are whole. It shows the area the level starts in; Layers 2 and 3 (hills,
// clouds) and sprites are not drawn. Leaves the cartridge mid-level: the
// caller powers it on again.
std::optional<LevelCanvas> BuildSmbCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                          const Games::ForeignStart& start, std::string& error);

} // namespace Editor
