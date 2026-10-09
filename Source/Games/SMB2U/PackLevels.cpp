// Not in the cartridge: a content pack's SMB2 levels (docs/EDITOR_PLAN.md,
// E8; Games/Common/LevelSource.h's Smb2PackLevel).
//
// SMB2 makes a level an address in four places and reads some ten tables
// by level * 10 + sublevel -- and tests level IDs in some 90 more. So a pack
// level is played *as* a level ID, its host: at the preview, the slot's
// level ID becomes the host's, the pack level's rows of the area tables are
// laid over the host's (Soup::RomLayer::Level), and its level data and
// enemy lists are read in its own bank (LevelDataBank). A clear, a death, a
// game over or a warp jar puts the slot back -- the randomizer's level
// shuffle does the same (Randomizer.cpp), and a cleared pack level's next
// level is the slot's next, as the shuffle's is.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11C9B4 = 0x11C9B4; // each world's first level
constexpr uint8_t kLevelCount = 20;
constexpr uint32_t kLevelInWorld = 0x0629;

} // namespace

void Game::PackEnterSlot() {
    if (!options_.levelSource || packLevel_) {
        return;
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    if (slot >= kLevelCount) {
        return;
    }
    const std::optional<Smb2PackLevel> level = options_.levelSource(slot, foreign_ ? foreignStart_.packLevel : int16_t{-1});
    if (!level) {
        return;
    }
    packLevel_ = level;
    packSlot_ = slot;
    Games::ApplyRomLayer(bus_, Soup::RomLayer::Level, level->tables);
    // The slot's place in its world ($0629: whether its Hawkmouth ends the
    // level), the host's ID and the pack level's world.
    const uint8_t slotWorld = RandoWorldOfLevel(slot);
    W8(Ram::Level_CurrentLevel, level->host);
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(0x0535, 0x00); // the page
    W8(Ram::Level_CurrentWorld, level->world);
    W8(kLevelInWorld, static_cast<uint8_t>(slot - R8(kDATA_11C9B4 + slotWorld)));
    W8(Ram::Player_CheckpointLevel, level->host);
    W8(Ram::Player_CheckpointSublevel, 0x00);
    W8(Ram::Player_CheckpointScreen, 0x00);
    // CODE_118921 decodes a level only when it is not the one last decoded
    // ($02E6): the host may be.
    W8(0x02E6, 0xFF);
}

void Game::PackLeaveToSlot(uint8_t action) {
    if (!packLevel_) {
        return;
    }
    const uint8_t world = RandoWorldOfLevel(packSlot_);
    W8(Ram::Level_CurrentLevel, packSlot_);
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(packSlot_ - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, packSlot_);
    packCleared_ = action == 0x03;
    packLevel_.reset();
    Games::ApplyRomLayer(bus_, Soup::RomLayer::Level, nullptr);
}

void Game::DebugUsePackLevel(const std::optional<Smb2PackLevel>& level) {
    packLevel_ = level;
    Games::ApplyRomLayer(bus_, Soup::RomLayer::Level, level ? level->tables : nullptr);
}

} // namespace Games::SMB2U
