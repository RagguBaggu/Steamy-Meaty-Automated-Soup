// A content pack's reskin in SMB2 (docs/EDITOR_PLAN.md, E9 step 6;
// Games/Common/LevelSource.h's GfxPatchSet). Not in the cartridge: with no
// pack nothing here does anything.
//  - ApplyPackReskin: the sublevel's reskin -- a pack level's own
//    (Smb2PackLevel::reskin) or a cartridge area's (Options::areaReskin,
//    keyed $0533 << 8 | $0534) -- on the ROM's graphics layer before the
//    sublevel's uploads. The preview's per-level uploads (the world's tiles,
//    the sprite sets) take sublevel 0's.
//  - UpdateReskinTags: each level frame, every cell on screen whose metatile
//    the reskin banks -- keyed by its tile with the flag byte as $100 (the
//    flagged tiles' Map16 table, DATA_15A4C8) -- has its BG1 tilemap words
//    tagged with the reskin's pages (Soup::PPU::SetBgGuestTags). The cells
//    are read and placed in BG1 as the check colours place them
//    (Randomizer.cpp's UpdateCheckTints): a horizontal level's map X is the
//    screen X plus Layer 1's, its Y the level's; a vertical level's the
//    other way round. Not inside a vase or subspace.

#include "Games/SMB2U/Game.h"

#include <vector>

#include "Core/PPU.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

void Game::ApplyPackReskin() {
    const uint8_t sublevel = R8(Ram::Level_CurrentSublevelOfLevel);
    if (packLevel_) {
        reskin_ = packLevel_->reskin ? packLevel_->reskin(sublevel) : nullptr;
    } else if (options_.areaReskin) {
        reskin_ = options_.areaReskin(static_cast<uint16_t>((R8(Ram::Level_CurrentLevel) << 8) | sublevel));
    } else {
        reskin_ = nullptr;
    }
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
}

void Game::UpdateReskinTags() {
    const bool levelFrame = std::exchange(reskinLevelFrame_, false);
    std::vector<Soup::PPU::BgGuestTag> tags;
    if (reskin_ && !reskin_->banked.empty() && levelFrame && R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0) {
        const uint8_t sublevel = R8(Ram::Level_CurrentSublevelOfLevel);
        const bool horizontal = R8(Ram::Level_IsHorizontalLevelFlag) != 0;
        const int screens = R8(Ram::Level_ScreensInLvl) + 1;
        const int cameraX = R8(Ram::Global_CameraXPosHi) * 256 + R8(Ram::Global_CameraXPosLo);
        const int cameraY = R8(Ram::Global_CameraYPosHi) * 256 + R8(Ram::Global_CameraYPosLo);
        const int layer1X = R8(Ram::Global_Layer1XPosHi) * 256 + R8(Ram::Global_Layer1XPosLo);
        const int layer1Y = R8(Ram::Global_Layer1YPosHi) * 256 + R8(Ram::Global_Layer1YPosLo);
        for (int y = (cameraY & ~15) - 16; y < cameraY + 240; y += 16) {
            for (int x = (cameraX & ~15) - 16; x < cameraX + 256; x += 16) {
                if (x < 0 || y < 0) continue;
                // The cell's screen of the level buffer and its place in it.
                const int screen = horizontal ? x / 256 : y / 240;
                const int column = (x & 0xFF) >> 4, row = horizontal ? y >> 4 : (y % 240) >> 4;
                if (screen >= screens || row >= 15 || (horizontal && y >= 240) || (!horizontal && x >= 256)) continue;
                const uint8_t cell = static_cast<uint8_t>((row << 4) | column);
                // The cell as CODE_1287F5 reads it (the scanner's rule).
                const uint32_t address =
                    0x7E0000u | static_cast<uint32_t>((((R8(0x11AB11 + sublevel) + R8(0x11AAFB + static_cast<uint32_t>(screen))) << 8) |
                                                       R8(0x11AAF0 + static_cast<uint32_t>(screen))) + cell);
                const uint32_t metatile = R8(address) | (R8(address + 0x7000) != 0 ? 0x100u : 0u);
                const auto it = reskin_->banked.find(metatile);
                if (it == reskin_->banked.end()) continue;
                const int sx = x - cameraX, sy = y - cameraY;
                const int bgX = horizontal ? (sx + layer1X) & 0x1FF : x;
                const int bgY = horizontal ? y : (sy + layer1Y) & 0x1FF;
                for (int k = 0; k < 4; ++k) {
                    const uint8_t page = it->second[static_cast<size_t>(k)];
                    if (page == 0) continue;
                    const uint16_t word = ppu_.BgTilemapWordAddress(0, ((bgX >> 3) + (k & 1)) & 63, ((bgY >> 3) + (k >> 1)) & 63);
                    tags.push_back({word, static_cast<uint8_t>(Games::kPackBankFirst + page - 1)});
                }
            }
        }
    }
    if (!tags.empty() || reskinTagsSent_) ppu_.SetBgGuestTags(tags);
    reskinTagsSent_ = !tags.empty();
}

} // namespace Games::SMB2U
