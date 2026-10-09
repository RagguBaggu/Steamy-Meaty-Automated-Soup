// A content pack's banked metatiles in SMB3 (docs/EDITOR_PLAN.md, E9;
// Games/Common/LevelSource.h's GfxPatchSet): each frame of a level, every
// cell on screen whose metatile the area's reskin banks -- keyed by the
// tileset ($070A) and the metatile with the page plane as $100 -- has its
// BG1 tilemap words tagged with the reskin's pages
// (Soup::PPU::SetBgGuestTags), so they draw tiles past VRAM. Not in the
// cartridge: with no banked metatile no tag is ever set.
//
// BG1 is a 64x64 map at VRAM $0000 holding level pixel (x, y) at map pixel
// (x mod 512, y mod 512), horizontal and vertical levels alike (as the check
// tints read it, Randomizer.cpp); a cell's metatile is read as the guest
// host reads it (GuestLevelTileAddress: CODE_209FA5 / CODE_209F2E).

#include "Games/SMB3/Game.h"

#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

void Game::UpdateReskinTags() {
    std::vector<Soup::PPU::BgGuestTag> tags;
    if (reskin_ && !reskin_->banked.empty() && tintInLevel_) {
        const int cameraX = R8(0x0211) * 256 + R8(0x0210), cameraY = R8(0x0217) * 256 + R8(0x0216);
        const uint32_t tileset = R8(Ram::Global_TilesetFromHeader);
        // Only the rows above the status bar (its raster split blanks rows
        // 192-193 and draws the bar from BG1's own map below them): a cell
        // further down would tag the bar's words, the level's map wrapping
        // onto them.
        for (int y = cameraY & ~15; y < cameraY + 192; y += 16) {
            for (int x = cameraX & ~15; x < cameraX + 256; x += 16) {
                if (x < 0 || y < 0) continue;
                uint16_t flags = 0;
                const uint16_t address = GuestLevelTileAddress(x, y, &flags);
                const uint32_t metatile = R8(0x7E0000u | address) + (R8(0x7E0000u | flags) != 0 ? 0x100u : 0u);
                const auto it = reskin_->banked.find(tileset << 16 | metatile);
                if (it == reskin_->banked.end()) continue;
                for (int k = 0; k < 4; ++k) {
                    const uint8_t page = it->second[static_cast<size_t>(k)];
                    if (page == 0) continue;
                    const uint16_t word = ppu_.BgTilemapWordAddress(0, ((x & 0x1FF) >> 3) + (k & 1), ((y & 0x1FF) >> 3) + (k >> 1));
                    tags.push_back({word, static_cast<uint8_t>(Games::kPackBankFirst + page - 1)});
                }
            }
        }
    }
    if (!tags.empty() || reskinTagsSent_) ppu_.SetBgGuestTags(tags);
    reskinTagsSent_ = !tags.empty();
}

} // namespace Games::SMB3
