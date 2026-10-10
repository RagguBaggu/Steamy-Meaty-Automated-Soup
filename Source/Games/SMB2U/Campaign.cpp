// A content pack's campaign for SMB2 (docs/EDITOR_PLAN.md, E8 step 5;
// Games/Common/LevelSource.h's SmbCampaign). Not in the cartridge: none of
// this runs unless Options::campaign is set, which only a pack in use does.
//
// The scheme is SMB1's (Games/SMB1/Campaign.cpp) on SMB2's flow, the one the
// randomizer's level shuffle and the pack's slots use (Randomizer.cpp,
// PackLevels.cpp). The file has a place in the campaign -- a world and a
// level of it, and whether the campaign's worlds are reached yet (an Add
// campaign starts in the cartridge's own). Beside it the counters hold a
// "shown slot", a cartridge level the game's own logic and the file see:
// the place's world (capped at 7; an Add campaign's, 7-1) and its level --
// the world's last only for the campaign world's last level, so the
// Hawkmouth ($0629) and the clear's "next world?" test (LevelCleared) see
// what the campaign means.
//
//  - In: the level preview (CODE_118921), before the pack's slot. A pack
//    level plays through the pack's source by its content ID
//    (QueryPackLevel), as its host; a cartridge level is written into the
//    counters as itself (kCartridgeLevelOnly: no pack slot replaces it).
//  - A clear (LevelCleared): the next level, or the next world after a
//    world's last (the cartridge's world clear), and the ending after the
//    campaign's last level. An Add campaign is entered at the cartridge's
//    7-2, in place of the ending.
//  - A game over: the continue restarts the place's world.
//  - A warp jar: the world the cartridge works out ("world N") is the
//    campaign's Nth world.
//  - Shown: the preview's world number and squares, and the pause screen's,
//    are the place's (its world counted on after 7 in Add mode, at most 9;
//    at most four squares, the last standing for the rest).
//  - Saved: the place in the file's Enhanced Save section (kSmb2Section),
//    whatever the option, as SMB1's; the file's own bytes get the shown
//    slot. Starting from the file's own world resumes the saved place;
//    another world picked in game select starts that world of the campaign
//    (in Add mode, the cartridge's).

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

namespace Ex = Games::SMAS::EnhancedSave;

constexpr uint32_t kDATA_11C9B4 = 0x11C9B4; // each world's first level, and one past the last
constexpr uint32_t kLevelInWorld = 0x0629;
constexpr uint8_t kLevel7_1 = 0x12, kLevel7_2 = 0x13;

} // namespace

bool Game::CampaignOn() const {
    return options_.campaign && !options_.campaign->worlds.empty() && !foreign_ && !RandoLevelShuffleOn();
}

int16_t Game::QueryPackLevel() const {
    if (foreign_) return foreignStart_.packLevel;
    if (CampaignOn() && campaign_.in && campaign_.inContent) return campaignPackLevel_;
    return -1;
}

uint8_t Game::CampaignShownSlot(const CampaignSlot& slot) const {
    if (options_.campaign->add) return kLevel7_1;
    const std::vector<SmbCampaignWorld>& worlds = options_.campaign->worlds;
    const uint8_t world = slot.world < 6 ? slot.world : 6;
    const uint8_t first = R8(kDATA_11C9B4 + world);
    const uint8_t count = static_cast<uint8_t>(R8(kDATA_11C9B4 + world + 1u) - first);
    const bool last = slot.world < worlds.size() && slot.level + 1u >= worlds[slot.world].levels.size();
    if (last) return static_cast<uint8_t>(first + count - 1);
    return static_cast<uint8_t>(first + (slot.level + 1u < count ? slot.level : count - 2));
}

void Game::CampaignWriteSlot(uint8_t slot) {
    const uint8_t world = RandoWorldOfLevel(slot);
    W8(Ram::Level_CurrentLevel, slot);
    W8(Ram::Level_CurrentWorld, world);
    W8(kLevelInWorld, static_cast<uint8_t>(slot - R8(kDATA_11C9B4 + world)));
    W8(Ram::Player_CheckpointLevel, slot);
}

void Game::CampaignStart() {
    campaign_ = {};
    campaignPackLevel_ = -1;
    campaignNextSlot_.reset();
    if (!CampaignOn()) return;
    const SmbCampaign& campaign = *options_.campaign;
    // What game select picked (the save buffer, unpacked just before).
    const uint8_t pickedWorld = R8(Ram::Level_CurrentWorld);
    const uint8_t pickedLevel = static_cast<uint8_t>(R8(Ram::Level_CurrentLevel) - R8(kDATA_11C9B4 + pickedWorld));
    const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile)) + Ex::kSmb2Section;
    const CampaignSlot saved{R8(block + Ex::kCampaignIn) != 0, false, R8(block + Ex::kCampaignWorld), R8(block + Ex::kCampaignLevel)};
    // The file's saved place, when game select's pick is the world the file
    // records for it; any other pick is that world: the campaign's, or in
    // Add mode the cartridge's own.
    CampaignSlot slot;
    if (R8(block + Ex::kCampaignPickValid) == 0x01) {
        // Game select's pick of a place (Boot::Options::campaigns): a
        // campaign world, or ($FF) a cartridge world of an Add campaign.
        W8(block + Ex::kCampaignPickValid, 0x00);
        const uint8_t world = R8(block + Ex::kCampaignPickWorld);
        if (world != 0xFF) slot = {true, false, world, R8(block + Ex::kCampaignPickLevel)};
    } else if (R8(block + Ex::kCampaignValid) == 0x01 && saved.in && saved.world < campaign.worlds.size() &&
        RandoWorldOfLevel(CampaignShownSlot(saved)) == pickedWorld) {
        slot = saved;
    } else if (!campaign.add) {
        slot = {true, false, pickedWorld, pickedLevel};
    }
    if (slot.in) {
        slot.world = static_cast<uint8_t>(slot.world < campaign.worlds.size() ? slot.world : campaign.worlds.size() - 1);
        const size_t levels = campaign.worlds[slot.world].levels.size();
        slot.level = static_cast<uint8_t>(slot.level < levels ? slot.level : 0);
    }
    campaign_ = slot;
}

void Game::CampaignEnter() {
    if (!CampaignOn() || !campaign_.in || campaign_.inContent) return;
    const std::vector<SmbCampaignWorld>& worlds = options_.campaign->worlds;
    campaign_.world = static_cast<uint8_t>(campaign_.world < worlds.size() ? campaign_.world : 0);
    const SmbCampaignWorld& world = worlds[campaign_.world];
    campaign_.level = static_cast<uint8_t>(campaign_.level < world.levels.size() ? campaign_.level : 0);
    const SmbCampaignLevel& level = world.levels[campaign_.level];
    campaign_.inContent = true;
    if (level.packLevel >= 0) {
        // The shown slot: the pack's source (PackEnterSlot, next) swaps it
        // for the pack level's host and keeps it for the way out.
        campaignPackLevel_ = level.packLevel;
        CampaignWriteSlot(CampaignShownSlot(campaign_));
    } else {
        // The cartridge's level as itself, from its start.
        campaignPackLevel_ = kCartridgeLevelOnly;
        const uint8_t id = static_cast<uint8_t>(R8(kDATA_11C9B4 + level.world) + level.display);
        CampaignWriteSlot(id);
    }
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(0x0535, 0x00); // the page
    W8(Ram::Player_CheckpointSublevel, 0x00);
    W8(Ram::Player_CheckpointScreen, 0x00);
    // CODE_118921 decodes a level only when it is not the one last decoded
    // ($02E6), and the last may have been a pack level played as this ID.
    W8(0x02E6, 0xFF);
}

void Game::CampaignLeave(uint8_t action) {
    // A clear or a game over moves on from the shown slot, not the level
    // played in it (a pack level's, PackLeaveToSlot puts back). A warp works
    // out its world from the level played, as at home (CampaignWarp).
    if (!CampaignOn() || !campaign_.in || !campaign_.inContent) return;
    if (action == 0x02) {
        // A game over: the continue restarts the place's world.
        campaign_.level = 0;
        campaign_.inContent = false;
        if (campaignPackLevel_ == kCartridgeLevelOnly) CampaignWriteSlot(CampaignShownSlot(campaign_));
    } else if (action == 0x03 && campaignPackLevel_ == kCartridgeLevelOnly) {
        CampaignWriteSlot(CampaignShownSlot(campaign_));
    }
}

void Game::CampaignCleared() {
    campaignNextSlot_.reset();
    if (!CampaignOn()) return;
    const SmbCampaign& campaign = *options_.campaign;
    if (!campaign_.in) {
        // An Add campaign: the cartridge's 7-2 leads into it, not the ending.
        if (campaign.add && R8(Ram::Level_CurrentLevel) == kLevel7_2) {
            campaign_ = {true, false, 0, 0};
            W8(Ram::Level_CurrentLevel, kLevel7_1); // (the same world: no world clear, no ending)
            campaignNextSlot_ = CampaignShownSlot(campaign_);
        }
        return;
    }
    const std::vector<SmbCampaignWorld>& worlds = campaign.worlds;
    const bool worldsLast = campaign_.level + 1u >= worlds[campaign_.world].levels.size();
    const bool campaignsLast = worldsLast && campaign_.world + 1u >= worlds.size();
    // On: the next level, or the next world's first; past the last, the first.
    if (!worldsLast) {
        ++campaign_.level;
    } else {
        campaign_.level = 0;
        campaign_.world = static_cast<uint8_t>(campaignsLast ? 0 : campaign_.world + 1);
    }
    campaign_.inContent = false;
    if (campaignsLast) {
        W8(Ram::Level_CurrentLevel, kLevel7_2); // the ending (LevelCleared's 7-2 test)
        return;
    }
    // A world's last level: the counters already say so (the shown slot is
    // its world's last), and the cartridge goes on to the next world -- but
    // not past world 7, where the next shown world is 7 again.
    const uint8_t shown = R8(Ram::Level_CurrentLevel);
    if (!worldsLast) {
        campaignNextSlot_ = CampaignShownSlot(campaign_);
    } else if (campaign.add || shown >= kLevel7_1) {
        W8(Ram::Level_CurrentLevel, kLevel7_1);
        campaignNextSlot_ = CampaignShownSlot(campaign_);
    }
}

void Game::CampaignWarp() {
    if (!CampaignOn() || !campaign_.in) return;
    // The world the warp found ("world N"): the campaign's Nth.
    const size_t worlds = options_.campaign->worlds.size();
    const uint8_t world = R8(Ram::Level_CurrentWorld);
    campaign_ = {true, false, static_cast<uint8_t>(world < worlds ? world : worlds - 1), 0};
}

std::optional<Game::CampaignShown> Game::CampaignDisplay() const {
    if (!CampaignOn() || !campaign_.in) return std::nullopt;
    const std::vector<SmbCampaignWorld>& worlds = options_.campaign->worlds;
    const size_t number = campaign_.world + 1u + (options_.campaign->add ? 7u : 0u);
    const size_t levels = campaign_.world < worlds.size() ? worlds[campaign_.world].levels.size() : 1;
    CampaignShown shown;
    shown.world = static_cast<uint8_t>(number < 9 ? number - 1 : 8); // (the pause menu's sprite digits)
    // The preview's font has 0-9 at $80 and A-Z at $8A: the world's own
    // label, as SMB1's and The Lost Levels' status bars show theirs
    // (SmbCampaignWorld::shown, 10 on as A on).
    const uint8_t label = campaign_.world < worlds.size() ? static_cast<uint8_t>(worlds[campaign_.world].shown + 1) : 1;
    shown.tile = static_cast<uint8_t>(0x80 + (label < 35 ? label : 35));
    shown.levels = static_cast<uint8_t>(levels < 7 ? levels : 7); // (the preview's seven square tiles)
    shown.inWorld = static_cast<uint8_t>(campaign_.level < shown.levels ? campaign_.level : shown.levels - 1);
    return shown;
}

void Game::CampaignSave() {
    if (!CampaignOn()) return;
    const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile)) + Ex::kSmb2Section;
    W8(block + Ex::kCampaignValid, 0x01);
    W8(block + Ex::kCampaignIn, campaign_.in ? 0x01 : 0x00);
    W8(block + Ex::kCampaignWorld, campaign_.world);
    W8(block + Ex::kCampaignLevel, campaign_.level);
}

Game::CampaignPlaceInfo Game::DebugCampaignPlace() const {
    return {CampaignOn() && campaign_.in, campaign_.world, campaign_.level, campaign_.inContent};
}

} // namespace Games::SMB2U
