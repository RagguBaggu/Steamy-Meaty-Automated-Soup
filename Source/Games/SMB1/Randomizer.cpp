// The randomizer's level shuffle for SMB1 (docs/RANDOMIZER_PLAN.md §4.3).
// Not in the cartridge: none of this runs unless Options::levelMap is set,
// which only the app does, for a Randomizer-mode file.
//
// A *slot* is a place in the run -- world 3, level 2 -- and the *content*
// is the level that plays there. SMB1 reads its world and level counters
// ($075F world, $075C the level shown, $0760 the area) all through a level:
// 7-4's and 8-4's maze loops, Bowser's fire and hammers, the bonus rooms'
// exits (each picks its return pipe by world), the checkpoint table, the
// world-5-3-onward enemy behaviour. So while a level plays the counters
// hold the content's own coordinates, and the level behaves exactly as it
// does at home. The slot is kept here and goes back into the counters at
// every point where the game moves the run on:
//
//  - the flagpole walk (PlayerState05_LevelEndWalk), before it counts on;
//  - the axe (ReachedCastleAxe), so the cutscene is the slot's: Toad in
//    world 1-7, Peach and the ending only in the eighth world's castle;
//  - a warp pipe (EnterPipeDownwards), whose destination world is a slot;
//  - a game over (PlayerState06_ShowLevelIntro), so a continue restarts the
//    slot's world, and GameOver_Confirm for the other player;
//  - a save (SaveGame), which records slots, then puts the content back.
//
// Loading a level (LoadLevelID, from the start of a game, the flagpole, a
// death, the castle) translates the other way. A death keeps the content:
// the counters already say where it restarts. The "WORLD x-y" text shows
// the slot throughout. In a two-player game each player's slot swaps along
// with the counters (SwapToOtherPlayer).
//
// A content level starts at its first area, which is the intro walk into a
// pipe where its home world has one (1-2, 2-2, 4-2, 7-2), so it plays as it
// does at home too. UNK_05D272 gives each level's main area; the intro is
// there when the gap to the previous level's main area is two.

#include "Core/Bus.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Items.h"
#include "Randomizer/Inventory.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMB1/Game.h"

namespace Games::SMB1 {

namespace {
constexpr size_t kSlotCount = 32;
constexpr uint8_t kPickupGame = 0;
} // namespace

#include "Games/Guest/SmbPickups.inc"
#include "Games/Guest/SmbReskinTags.inc"

void Game::DebugSetHardMode(bool) {} // SMB1's second quest changes enemies, not blocks or coins

void Game::ReportLevelClear() {
    if (options_.reportChecks) {
        checks_.push_back(Randomizer::LevelClearLocation(0, static_cast<uint8_t>(currentWorld_ & 0x07),
                                                         static_cast<uint8_t>(currentLevelNumberDisplay_ & 0x03)));
    }
}

bool Game::RandoLevelShuffleOn() const {
    return randoArmed_ && !foreign_ && options_.levelMap.size() == kSlotCount; // a guest plays the level it is given
}

uint8_t Game::RandoMainArea(uint8_t world, uint8_t display) const {
    return bus_.Read8(kROM_WorldLevelIndexTable + static_cast<uint32_t>(((world & 0x07) << 2) | (display & 0x03)));
}

uint8_t Game::RandoFirstArea(uint8_t world, uint8_t display) const {
    const uint8_t main = RandoMainArea(world, display);
    if ((display & 0x03) == 0) {
        return main;
    }
    const uint8_t previous = RandoMainArea(world, static_cast<uint8_t>(display - 1));
    return static_cast<uint8_t>(main - previous == 2 ? main - 1 : main);
}

bool Game::RandoSlotLocked() const {
    if (options_.slotAccess.empty() || foreign_ || rando_[0].inContent || currentWorld_ >= 8) {
        return false;
    }
    const size_t slot = static_cast<size_t>((currentWorld_ << 2) | (currentLevelNumberDisplay_ & 0x03));
    return slot < options_.slotAccess.size() && !options_.slotAccess[slot];
}

bool Game::RandoEnterSlot() {
    if (!RandoLevelShuffleOn() || rando_[0].inContent || currentWorld_ >= 8) {
        return false;
    }
    const uint8_t world = static_cast<uint8_t>(currentWorld_ & 0x07);
    const uint8_t display = static_cast<uint8_t>(currentLevelNumberDisplay_ & 0x03);
    const uint16_t content = options_.levelMap[static_cast<size_t>((world << 2) | display)];
    if (content >= kSlotCount) {
        return false;
    }
    rando_[0] = {true, world, display};
    currentWorld_ = static_cast<uint8_t>(content >> 2);
    currentLevelNumberDisplay_ = static_cast<uint8_t>(content & 0x03);
    currentLevel_ = RandoFirstArea(currentWorld_, currentLevelNumberDisplay_);
    return true;
}

void Game::RandoLeaveToSlot(int player) {
    RandoSlot& slot = rando_[static_cast<size_t>(player & 1)];
    if (!slot.inContent) {
        return;
    }
    uint8_t& world = player == 0 ? currentWorld_ : otherPlayersWorld_;
    uint8_t& display = player == 0 ? currentLevelNumberDisplay_ : otherPlayersLevelNumberDisplay_;
    uint8_t& area = player == 0 ? currentLevel_ : otherPlayersLevel_;
    world = slot.world;
    display = slot.display;
    area = RandoMainArea(slot.world, slot.display);
    slot.inContent = false;
}

uint8_t Game::RandoShownWorld(int player) const {
    const CampaignSlot& place = campaign_[static_cast<size_t>(player & 1)];
    if (CampaignOn() && place.in) return options_.campaign->worlds[place.world].shown; // Campaign.cpp
    const RandoSlot& slot = rando_[static_cast<size_t>(player & 1)];
    if (slot.inContent) {
        return slot.world;
    }
    return player == 0 ? currentWorld_ : otherPlayersWorld_;
}

uint8_t Game::RandoShownLevel(int player) const {
    const CampaignSlot& place = campaign_[static_cast<size_t>(player & 1)];
    if (CampaignOn() && place.in) return place.level; // Campaign.cpp
    const RandoSlot& slot = rando_[static_cast<size_t>(player & 1)];
    if (slot.inContent) {
        return slot.display;
    }
    return player == 0 ? currentLevelNumberDisplay_ : otherPlayersLevelNumberDisplay_;
}

void Game::RandoSlotCountersForSave() {
    for (int player = 0; player < 2; ++player) {
        const size_t p = static_cast<size_t>(player);
        randoSaveStashed_[p] = rando_[p].inContent;
        if (!rando_[p].inContent) {
            continue;
        }
        uint8_t& world = player == 0 ? currentWorld_ : otherPlayersWorld_;
        uint8_t& display = player == 0 ? currentLevelNumberDisplay_ : otherPlayersLevelNumberDisplay_;
        uint8_t& area = player == 0 ? currentLevel_ : otherPlayersLevel_;
        randoSaveStash_[p] = {world, display, area};
        world = rando_[p].world;
        display = rando_[p].display;
        area = RandoMainArea(rando_[p].world, rando_[p].display);
    }
}

void Game::RandoRestoreAfterSave() {
    for (int player = 0; player < 2; ++player) {
        const size_t p = static_cast<size_t>(player);
        if (!randoSaveStashed_[p]) {
            continue;
        }
        randoSaveStashed_[p] = false;
        (player == 0 ? currentWorld_ : otherPlayersWorld_) = randoSaveStash_[p][0];
        (player == 0 ? currentLevelNumberDisplay_ : otherPlayersLevelNumberDisplay_) = randoSaveStash_[p][1];
        (player == 0 ? currentLevel_ : otherPlayersLevel_) = randoSaveStash_[p][2];
    }
}

// --- Characters (R4 unit 6, plan §6) --------------------------------------------
//
// At each of this game's own levels, in a randomized file: the slot's
// character plays it (Options::slotCharacters, or whoever plays now), with
// his profile's power-up -- the one who played before handing his over
// (TakeProfileReports). The session's first level loads the profile too, so
// a character keeps his power-up between sessions and between games.
//
// Not in a two-player game, which swaps its own characters.

void Game::RandoCharacterAtLevelStart() {
    // This level's guest player (R6.4): the slot's, unless a detour's.
    if (!foreign_) {
        const size_t guestSlot = static_cast<size_t>((currentWorld_ & 0x07) << 2) | (currentLevelNumberDisplay_ & 0x03);
        slotGuest_ = guestSlot < options_.slotGuests.size() ? options_.slotGuests[guestSlot] : int8_t{-1};
    }
    if (!options_.characterProfiles || foreign_ || twoPlayerGameFlag_ != 0) {
        return; // (a two-player game's turns are its own: Luigi's turn must stay Luigi's)
    }
    uint8_t want = currentCharacter_ & 0x01;
    const size_t slot = static_cast<size_t>((currentWorld_ & 0x07) << 2) | (currentLevelNumberDisplay_ & 0x03);
    if (slot < options_.slotCharacters.size()) {
        want = options_.slotCharacters[slot] == 1 ? 0x01 : 0x00;
    }
    if (profileLoaded_ && want == currentCharacter_) {
        return;
    }
    if (profileLoaded_) {
        profileReports_.push_back({currentCharacter_, playerCurrentPowerUp_});
        options_.powerUps[currentCharacter_ & 0x01] = playerCurrentPowerUp_; // until the app's next options
    }
    // $0753, and $0EC2 for his graphics (his name, palette and pose follow $0753 in a one-player game: BufferStatusBarText, PollJoypadInputs).
    currentCharacter_ = want;
    unknownRAM0EC2_ = want;
    playerCurrentPowerUp_ = options_.powerUps[want] > 2 ? 0x02 : options_.powerUps[want];
    playerCurrentSize_ = playerCurrentPowerUp_ == 0 ? 0x01 : 0x00;
    profileLoaded_ = true;
}


// --- Archipelago's items that act once (docs/AP1_PLAN.md §6) ------------------------

bool Game::ApplyArchipelagoItem(uint32_t item) {
    // A clean point: OperMode 1 (a level), its task 3 (playing), the player
    // in control ($000F 8).
    if (ReadRam(0x0770) != 0x01 || ReadRam(0x0772) != 0x03 || ReadRam(0x000F) != 0x08) {
        return false;
    }
    switch (Randomizer::ItemKindOf(item)) {
        case Randomizer::ItemKind::OneUp:
            GiveExtraLife();
            soundCh3_ = kSound0063_1up;
            return true;
        case Randomizer::ItemKind::Coins:
            // As a coin is picked up (CODE_03BD34): the score, the count, and a
            // life at 100 -- whose sound wins over the coin's.
            soundCh3_ = kSound0063_Coin;
            for (uint16_t n = Randomizer::ItemArg(item); n > 0; --n) GivePlayerCoin();
            return true;
        default:
            return true;
    }
}

bool Game::KillForDeathLink() {
    // ApplyArchipelagoItem's clean point, outside a coin heaven ($0743), and
    // never over another game's player (no guest players in Archipelago mode).
    if (ReadRam(0x0770) != 0x01 || ReadRam(0x0772) != 0x03 || ReadRam(0x000F) != 0x08 || unknownRAM0743_ != 0x00 ||
        guestPlayer_ != nullptr) {
        return false;
    }
    // As DecrementLevelTimer's run-out: small, then HurtOrKillPlayer's kill
    // arm, which neither star power nor the hurt timer stops.
    timers0788_[kTimerStarPower] = 0x00;
    playerCurrentPowerUp_ = 0x00;
    HurtOrKillPlayer();
    ++deathLinkKills_;
    return true;
}

// --- The pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md) --------------------------

bool Game::PauseMenuOpen() const {
    // A level (OperMode 1, task 3) with the pause menu up and in its menu
    // state ($0B75 1: CODE_05DEE8 reads the pad), not the ending's copy.
    return gameMode_ == 0x01 && currentState_ == 0x03 && displayPauseMenuFlag_ != 0 && unknownRAM0B75_ == 0x01;
}

Randomizer::PausePlayer Game::PauseNativePlayer() const {
    Randomizer::PausePlayer p;
    p.game = 0;
    p.character = static_cast<uint8_t>(currentCharacter_ & 0x01);
    p.powerUp = playerCurrentPowerUp_ > 2 ? 0x02 : playerCurrentPowerUp_;
    p.star = timers0788_[kTimerStarPower] != 0;
    return p;
}

bool Game::ApplyPauseItem(uint16_t kind) {
    // ApplyArchipelagoItem's clean point, the menu shut.
    if (gameMode_ != 0x01 || currentState_ != 0x03 || playerCurrentState_ != 0x08 || displayPauseMenuFlag_ != 0) {
        return false;
    }
    if (Randomizer::InventoryKindItem(kind) == Randomizer::kInventoryStarman) {
        // As a Starman is touched (SpriteCollision.cpp), with Archipelago's
        // time; a guest's too, as ForeignStarAtStart gives one (his own star,
        // and this game's for its enemies' contact).
        if (guestPlayer_ != nullptr) guestPlayer_->Give(Guest::Item::Star);
        timers0788_[kTimerStarPower] = options_.starTime > 0 ? static_cast<uint8_t>(options_.starTime) : 0x23;
        musicCh1_ = kLevelMusic_HaveStar;
    } else if (guestPlayer_ != nullptr) {
        // His own game's item, by his own game's code.
        if (Randomizer::InventoryKindGame(kind) == 2) {
            guestPlayer_->Give(Guest::Item::Mushroom); // SMB2's: a heart container, filled
        } else {
            guestPlayer_->SetPowerUp(static_cast<uint8_t>(Randomizer::PauseUsePowerUp(kind)));
        }
    } else if (playerCurrentPowerUp_ == 0x01) {
        // A Flower on big: as one is touched (CollectPowerup) -- fire, its
        // palette (CODE_049A88) and the flashing tail.
        playerCurrentPowerUp_ = 0x02;
        SetLevelPalette();
        StartPlayerSizeChange(0x0C);
    } else {
        // Small: the grow (state $09), whose end (FinishSizeChange) loads the
        // palette for $0756 -- big for a Mushroom, fire for a Flower.
        playerCurrentPowerUp_ = static_cast<uint8_t>(Randomizer::PauseUsePowerUp(kind));
        StartPlayerSizeChange(0x09);
    }
    return true;
}

void Game::PlayPauseSound(PauseSound sound) {
    switch (sound) {
        case PauseSound::Move: soundCh3_ = kPauseSoundCoin; break;
        case PauseSound::Use: soundCh1_ = kPauseSoundGetPowerup; break;
        case PauseSound::Refuse: soundCh3_ = kPauseSoundWrong; break;
    }
}

} // namespace Games::SMB1
