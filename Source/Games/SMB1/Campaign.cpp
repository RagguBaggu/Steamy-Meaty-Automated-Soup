// A content pack's campaign for SMB1 (docs/EDITOR_PLAN.md, E5 step 4;
// Games/Common/LevelSource.h's SmbCampaign). Not in the cartridge: none of
// this runs unless Options::campaign is set, which only a pack in use does.
//
// Each player has a place in the campaign -- a world and a level of it, and
// whether the campaign's worlds are reached yet (an Add campaign starts in
// the cartridge's own). As with the randomizer's level shuffle
// (Randomizer.cpp), while a level plays the counters ($075F world, $075C the
// level shown, $0760 the area) hold the content's coordinates: a cartridge
// level its own, so it plays exactly as at home; a pack level the world its
// campaign world counts as, whose behaviour (Bowser's fire and hammers, the
// loops, the late-stage enemies, Toad or Peach at a castle's end) it takes.
// The place moves on where the game moves the run on:
//
//  - the flagpole walk (PlayerState05_LevelEndWalk): the next level, or the
//    next world after a world's last;
//  - a castle's end (Cutscene_Finish), the same -- Peach and the ending when
//    the world counts as the eighth, after which the next world follows;
//  - a warp pipe: "world N" is the campaign's Nth world;
//  - a game over: a continue restarts the place's world.
//
// Past the campaign's last world it starts again at its first. An Add
// campaign is entered after the cartridge's 8-4, in place of the second
// quest: when the ending's menu closes, Cutscene_Finish starts the
// campaign's first world where the cartridge would start world 1 again. A death keeps the content, as the counters already say where it
// restarts. "WORLD x-y" shows the place: its world's label and its level.
//
// The place is saved in the file's Enhanced Save section
// (EnhancedSave::kCampaignValid...), which the shell clears with the file;
// the file's own world byte gets the place's world, capped at 8, so game
// select shows it. Starting from the file's own furthest world resumes the
// saved place; picking an earlier world in game select starts that world of
// the campaign (in Add mode, the cartridge's).

#include "Core/Bus.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMB1/Game.h"

namespace Games::SMB1 {

namespace Ex = Games::SMAS::EnhancedSave;

bool Game::CampaignOn() const {
    return options_.campaign && !options_.campaign->worlds.empty() && !foreign_ && !RandoLevelShuffleOn();
}

int16_t Game::QueryPackLevel() const {
    if (foreignPackLevel_ >= 0) return foreignPackLevel_;
    if (CampaignOn() && campaign_[0].in && campaign_[0].inContent) return campaignPackLevel_;
    return -1;
}

void Game::CampaignNext(CampaignSlot& slot) const {
    const std::vector<SmbCampaignWorld>& worlds = options_.campaign->worlds;
    if (slot.level + 1u < worlds[slot.world].levels.size()) {
        ++slot.level;
    } else {
        slot.level = 0;
        slot.world = static_cast<uint8_t>(slot.world + 1u < worlds.size() ? slot.world + 1 : 0);
    }
    slot.inContent = false;
}

bool Game::CampaignEnter() {
    if (!CampaignOn()) return false;
    CampaignSlot& slot = campaign_[0];
    if (!slot.in || slot.inContent) return false;
    const std::vector<SmbCampaignWorld>& worlds = options_.campaign->worlds;
    slot.world = static_cast<uint8_t>(slot.world < worlds.size() ? slot.world : 0);
    const SmbCampaignWorld& world = worlds[slot.world];
    slot.level = static_cast<uint8_t>(slot.level < world.levels.size() ? slot.level : 0);
    const SmbCampaignLevel& level = world.levels[slot.level];
    slot.inContent = true;
    hardModeActiveFlag_ = world.hard ? 0x01 : 0x00; // the second quest; $076A follows at the level's RAM wipe
    if (level.packLevel >= 0) {
        // A pack level never has an intro walk (a copy of 1-2 starts at its
        // main area), so it takes the main area's index, not an intro's.
        campaignPackLevel_ = level.packLevel;
        currentWorld_ = static_cast<uint8_t>(world.countsAs & 0x07);
        currentLevelNumberDisplay_ = static_cast<uint8_t>(slot.level < 3 ? slot.level : 3);
        currentLevel_ = RandoMainArea(currentWorld_, currentLevelNumberDisplay_);
    } else {
        // The cartridge's level from its first area: its intro walk too.
        campaignPackLevel_ = kCartridgeLevelOnly;
        currentWorld_ = static_cast<uint8_t>(level.world & 0x07);
        currentLevelNumberDisplay_ = static_cast<uint8_t>(level.display & 0x03);
        currentLevel_ = RandoFirstArea(currentWorld_, currentLevelNumberDisplay_);
    }
    return true;
}

std::optional<bool> Game::CampaignFlagpole() {
    if (!CampaignOn() || !campaign_[0].in) return std::nullopt;
    CampaignSlot& slot = campaign_[0];
    const bool sameWorld = slot.level + 1u < options_.campaign->worlds[slot.world].levels.size();
    CampaignNext(slot);
    return sameWorld && slot.level == 3;
}

void Game::CampaignAtAxe() {
    if (!CampaignOn() || !campaign_[0].in) return;
    // The cutscene is the campaign world's: Toad, or Peach and the ending
    // for one that counts as the eighth.
    currentWorld_ = static_cast<uint8_t>(options_.campaign->worlds[campaign_[0].world].countsAs & 0x07);
}

bool Game::CampaignCutsceneFinish() {
    if (!CampaignOn()) return false;
    CampaignSlot& slot = campaign_[0];
    // Peach's table: world 8, or the ending's menu ($1680), which has put
    // the world back to 1 already (RestartInHardMode).
    const bool ending = unknownRAM1680_ != 0 || currentWorld_ >= 0x07;
    if (slot.in) {
        if (slot.inContent) CampaignNext(slot); // (a place just entered stays)
    } else if (options_.campaign->add && ending) {
        slot = {true, false, 0, 0}; // the cartridge's 8-4: on into the campaign, not the second quest
    } else {
        return false;
    }
    if (ending) {
        StartNextLevelAfterDeath(); // CODE_03A204, as the cartridge does after the ending
        return true;
    }
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    currentState_ = 0x00;
    unknownRAM0BA5_ = 0x01;
    SwapToOtherPlayer();
    LoadLevelID();
    ++unknownRAM0757_;
    gameMode_ = 0x01;
    return true;
}

bool Game::CampaignWarp(uint8_t world) {
    if (!CampaignOn() || !campaign_[0].in) return false;
    const size_t worlds = options_.campaign->worlds.size();
    campaign_[0] = {true, false, static_cast<uint8_t>(world < worlds ? world : worlds - 1), 0};
    return CampaignEnter();
}

void Game::CampaignGameOver() {
    if (!CampaignOn()) return;
    for (CampaignSlot& slot : campaign_) {
        if (!slot.in) continue;
        slot.level = 0;
        slot.inContent = false;
    }
    if (campaign_[0].in) currentWorld_ = CampaignPlace(campaign_[0])[0]; // what the file's selected world records
}

std::array<uint8_t, 2> Game::CampaignPlace(const CampaignSlot& slot) const {
    // The file's world and level for a place: its own, capped at 8-4 (an
    // Add campaign's worlds all record 8-4, after the cartridge's).
    if (options_.campaign->add) return {0x07, 0x03};
    return {static_cast<uint8_t>(slot.world < 7 ? slot.world : 7), static_cast<uint8_t>(slot.level < 3 ? slot.level : 3)};
}

void Game::CampaignStart() {
    campaign_ = {};
    campaignPackLevel_ = -1;
    if (!CampaignOn()) return;
    const SmbCampaign& campaign = *options_.campaign;
    // What game select picked, from the save buffer (LoadSaveBufferIntoPlayerRAM).
    const uint8_t pickedWorld = currentWorld_, pickedLevel = currentLevelNumberDisplay_;
    const uint32_t block = Ex::Block(bus_.Read8(kSRAM_CurrentSaveFile)) + Ex::kSmb1Section;
    const CampaignSlot saved{bus_.Read8(block + Ex::kCampaignIn) != 0, false, bus_.Read8(block + Ex::kCampaignWorld),
                             bus_.Read8(block + Ex::kCampaignLevel)};
    // The file's saved place, when game select's pick is the world the file
    // records for it; any other pick is that world: the campaign's, or in
    // Add mode the cartridge's own.
    CampaignSlot slot;
    if (bus_.Read8(block + Ex::kCampaignPickValid) == 0x01) {
        // Game select's pick of a place (Boot::Options::campaigns): a
        // campaign world, or ($FF) a cartridge world of an Add campaign.
        bus_.Write8(block + Ex::kCampaignPickValid, 0x00);
        const uint8_t world = bus_.Read8(block + Ex::kCampaignPickWorld);
        if (world != 0xFF) slot = {true, false, world, bus_.Read8(block + Ex::kCampaignPickLevel)};
    } else if (bus_.Read8(block + Ex::kCampaignValid) == 0x01 && saved.in && CampaignPlace(saved)[0] == pickedWorld) {
        slot = saved;
    } else if (!campaign.add) {
        slot = {true, false, pickedWorld, pickedLevel};
    }
    if (slot.in) {
        slot.world = static_cast<uint8_t>(slot.world < campaign.worlds.size() ? slot.world : campaign.worlds.size() - 1);
        const size_t levels = campaign.worlds[slot.world].levels.size();
        slot.level = static_cast<uint8_t>(slot.level < levels ? slot.level : 0);
    }
    campaign_[0] = campaign_[1] = slot;
}

void Game::CampaignSaveStart() {
    campaignSaveStashed_ = false;
    if (!CampaignOn()) return;
    const uint32_t block = Ex::Block(bus_.Read8(kSRAM_CurrentSaveFile)) + Ex::kSmb1Section;
    const CampaignSlot& slot = campaign_[0];
    bus_.Write8(block + Ex::kCampaignValid, 0x01);
    bus_.Write8(block + Ex::kCampaignIn, slot.in ? 0x01 : 0x00);
    bus_.Write8(block + Ex::kCampaignWorld, slot.world);
    bus_.Write8(block + Ex::kCampaignLevel, slot.level);
    // The file's own bytes record the place, not the content being played.
    campaignSaveStash_ = {currentWorld_, currentLevelNumberDisplay_, currentLevel_,
                          otherPlayersWorld_, otherPlayersLevelNumberDisplay_, otherPlayersLevel_};
    campaignSaveStashed_ = true;
    for (int player = 0; player < 2; ++player) {
        const CampaignSlot& s = campaign_[static_cast<size_t>(player)];
        if (!s.in) continue;
        const std::array<uint8_t, 2> place = CampaignPlace(s);
        (player == 0 ? currentWorld_ : otherPlayersWorld_) = place[0];
        (player == 0 ? currentLevelNumberDisplay_ : otherPlayersLevelNumberDisplay_) = place[1];
        (player == 0 ? currentLevel_ : otherPlayersLevel_) = RandoMainArea(place[0], place[1]);
    }
}

void Game::CampaignSaveEnd() {
    if (!campaignSaveStashed_) return;
    campaignSaveStashed_ = false;
    currentWorld_ = campaignSaveStash_[0];
    currentLevelNumberDisplay_ = campaignSaveStash_[1];
    currentLevel_ = campaignSaveStash_[2];
    otherPlayersWorld_ = campaignSaveStash_[3];
    otherPlayersLevelNumberDisplay_ = campaignSaveStash_[4];
    otherPlayersLevel_ = campaignSaveStash_[5];
}

Game::CampaignPlaceInfo Game::DebugCampaignPlace() const {
    return {CampaignOn() && campaign_[0].in, campaign_[0].world, campaign_[0].level};
}

} // namespace Games::SMB1
