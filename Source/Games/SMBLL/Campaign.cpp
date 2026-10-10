// A content pack's campaign for The Lost Levels (docs/EDITOR_PLAN.md, E5
// step 4). Not in the cartridge: none of this runs unless Options::campaign
// is set, which only a pack in use does.
//
// SMB1's Campaign.cpp is the model, and its comment explains the place and
// content scheme. The Lost Levels' deltas:
//
//  - thirteen worlds (1-8, 9, A-D), so a pack level counts as any of them,
//    and the file's world byte records up to D;
//  - hard mode ($07FB, and $076A for the enemies) is the campaign world's,
//    and always on for a cartridge level of A-D, whose areas are worlds 1-4's
//    in hard mode (as the randomizer's Randomizer.cpp brings it);
//  - the flagpole does not swap players (a two-player game swaps only on a
//    death), and a campaign level never rolls 9-4 over into A: the
//    campaign's next level is its own;
//  - a castle's end is CODE_0D8857's AdvanceToNextWorld, without its world
//    increment, NoWorld9Flag or the ending's $1680: the campaign's next
//    world follows. A world that counts as 8 or D sets $0EC4 (the final
//    castle) as those worlds do;
//  - an Add campaign is entered at D-4's ending: its menu (CODE_0E819D)
//    would hand back to the shell, and instead treats D-4 as it treats
//    8-4 -- CONTINUE and SAVE go back to the cutscene, whose
//    Cutscene_Finish starts the campaign's first world.

#include "Core/Bus.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMBLL/Constants.h"
#include "Games/SMBLL/Game.h"

namespace Games::SMBLL {

namespace Ex = Games::SMAS::EnhancedSave;

namespace {
constexpr uint8_t kLastWorld = 0x0C;      // D
constexpr uint8_t kFirstHardWorld = 0x09; // A
} // namespace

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

void Game::CampaignHardMode(const CampaignSlot& slot) {
    const SmbCampaignWorld& world = options_.campaign->worlds[slot.world];
    const SmbCampaignLevel& level = world.levels[slot.level];
    const bool hard = world.hard || (level.packLevel < 0 && level.world >= kFirstHardWorld);
    hardModeActiveFlag_ = hard ? 0x01 : 0x00;
    useHardModeEnemyBehaviorFlag_ = hardModeActiveFlag_;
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
    CampaignHardMode(slot);
    if (level.packLevel >= 0) {
        // A pack level never has an intro walk: its world's main area index.
        campaignPackLevel_ = level.packLevel;
        currentWorld_ = static_cast<uint8_t>(world.countsAs <= kLastWorld ? world.countsAs : kLastWorld);
        currentLevelNumberDisplay_ = static_cast<uint8_t>(slot.level < 3 ? slot.level : 3);
        currentLevel_ = RandoMainArea(currentWorld_, currentLevelNumberDisplay_);
    } else {
        campaignPackLevel_ = kCartridgeLevelOnly;
        currentWorld_ = static_cast<uint8_t>(level.world <= kLastWorld ? level.world : kLastWorld);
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
    const uint8_t countsAs = options_.campaign->worlds[campaign_[0].world].countsAs;
    currentWorld_ = static_cast<uint8_t>(countsAs <= kLastWorld ? countsAs : kLastWorld);
}

bool Game::CampaignCutsceneFinish() {
    if (!CampaignOn() || !campaign_[0].in) return false;
    if (campaign_[0].inContent) CampaignNext(campaign_[0]); // (a place just entered stays: CampaignAfterLastCastle)
    // CODE_0D885C without the world increment: the campaign's place is
    // the next world.
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    currentState_ = 0x00;
    LoadLevelID();
    ++unknownRAM0757_;
    gameMode_ = 0x01;
    return true;
}

bool Game::CampaignAfterLastCastle() {
    if (!CampaignOn() || !options_.campaign->add || campaign_[0].in || currentWorld_ != kLastWorld) return false;
    campaign_[0] = {true, false, 0, 0};
    // As the 8-4 branch moves the file on: CONTINUE and SAVE hand back to
    // the cutscene ($1680 = $10), whose Cutscene_Finish starts the place.
    unknownRAM1680_ = 0x10;
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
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
    if (campaign_[0].in) currentWorld_ = CampaignPlace(campaign_[0])[0];
}

std::array<uint8_t, 2> Game::CampaignPlace(const CampaignSlot& slot) const {
    if (options_.campaign->add) return {kLastWorld, 0x03};
    return {static_cast<uint8_t>(slot.world < kLastWorld ? slot.world : kLastWorld),
            static_cast<uint8_t>(slot.level < 3 ? slot.level : 3)};
}

void Game::CampaignStart() {
    campaign_ = {};
    campaignPackLevel_ = -1;
    if (!CampaignOn()) return;
    const SmbCampaign& campaign = *options_.campaign;
    const uint8_t pickedWorld = currentWorld_, pickedLevel = currentLevelNumberDisplay_;
    const uint32_t block = Ex::Block(bus_.Read8(kSRAM_CurrentSaveFile)) + Ex::kSmbllSection;
    const CampaignSlot saved{bus_.Read8(block + Ex::kCampaignIn) != 0, false, bus_.Read8(block + Ex::kCampaignWorld),
                             bus_.Read8(block + Ex::kCampaignLevel)};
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
    const uint32_t block = Ex::Block(bus_.Read8(kSRAM_CurrentSaveFile)) + Ex::kSmbllSection;
    const CampaignSlot& slot = campaign_[0];
    bus_.Write8(block + Ex::kCampaignValid, 0x01);
    bus_.Write8(block + Ex::kCampaignIn, slot.in ? 0x01 : 0x00);
    bus_.Write8(block + Ex::kCampaignWorld, slot.world);
    bus_.Write8(block + Ex::kCampaignLevel, slot.level);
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

} // namespace Games::SMBLL
