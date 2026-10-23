#include "UI/GameOptions.h"

#include "Core/Bus.h"
#include "Games/SMAS/ArchipelagoItems.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Packs/MapProgress.h"
#include "Packs/Runtime.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"
#include "UI/CVar.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"

namespace UI {

void ApplyGameOptions(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart) {
        return;
    }
    // Every frame, not on change: Cartridge constructs a fresh module per
    // launch, which starts with the faithful defaults.
    // Archipelago mode's files always use it (UI/SaveModes.h).
    const bool forced = EnhancedSaveForced(ctx);
    const bool smb1EnhancedSave = forced || CVarGetBool(kCVarSmb1EnhancedSave, false);
    const bool smb2EnhancedSave = forced || CVarGetBool(kCVarSmb2EnhancedSave, false);

    // The shell's half of Enhanced Save: game select's level choice.
    Games::SMAS::Boot::Options shell;
    shell.enhancedSaveSmb1 = smb1EnhancedSave;
    shell.enhancedSaveSmb2 = smb2EnhancedSave;
    // The save-mode switcher (UI/SaveModes.h): on in the app, which is the
    // one place that can carry out a switch.
    if (ctx.saveData) {
        shell.saveModeSwitcher = true;
        shell.saveMode = static_cast<uint8_t>(ctx.saveData->Mode());
        shell.randomizerRecordMask = ctx.saveData->Records().PresenceMask(); // which files have seeds
        // Archipelago: the starts the app has to answer (another multiworld's
        // file, an untied one, a game outside the run).
        shell.archipelagoAskMask = Randomizer::ArchipelagoStartsToAsk(ctx.saveData->Records(), ArchipelagoRoomSeed());
        // And which slots each tied file's unlocks open (docs/AP1_PLAN.md §10.1).
        if (ctx.saveData->Mode() == Games::SMAS::SaveMode::Archipelago) {
            Games::SMAS::ArchipelagoAccessFor(ctx.saveData->Records(), shell);
        }
    }
    // A content pack's levels (Source/Packs/) play in its own save set,
    // Custom mode, and in a level the Packs tab or --play started -- never
    // in the other modes' files, nor in the attract demos, whose canned
    // inputs are for the cartridge's levels (SRAM_SMAS_Global_RunningDemoFlag).
    const bool packPlays = ctx.pack && ctx.bus &&
                           (cart->Testing() || (ctx.saveData && ctx.saveData->Mode() == Games::SMAS::SaveMode::Custom &&
                                                ctx.bus->Read8(0x701FF2) == 0));
    if (packPlays) {
        // Its campaigns' places in game select (the editors' leftovers).
        shell.campaigns = {ctx.pack->SmbCampaign(Packs::Game::Smb1), ctx.pack->SmbCampaign(Packs::Game::Smbll),
                           ctx.pack->SmbCampaign(Packs::Game::Smb2u)};
    }
    cart->Shell().SetOptions(shell);

    // Archipelago's item-class colours on the checks (Randomizer/CheckTints.h).
    const Randomizer::ItemClassLookup itemClasses = ItemClasses(ctx);
    // And its items' unlocks (Randomizer/Items.h): each game's caps.
    const std::optional<Randomizer::Unlocks> unlocks = ActiveUnlocks(ctx);
    auto items = [&unlocks](uint8_t game) {
        return unlocks ? Randomizer::ItemOptionsFor(*unlocks, game) : Randomizer::GameItemOptions{};
    };
    // And the access (§10.1): the slots each game may play.
    const std::optional<Randomizer::AccessMode> access = ActiveAccessMode(ctx);
    auto slots = [&unlocks, access](uint8_t game) {
        return unlocks && access ? Randomizer::SlotAccess(*unlocks, game, *access) : std::vector<bool>{};
    };

    Games::SMB1::Game::Options smb1;
    smb1.nesBrickBounce = CVarGetBool(kCVarSmb1NesBrickBounce, false);
    smb1.pendingStar = PendingStar(ctx, 0); // the counted item box's Starman for SMB1's next level
    smb1.enhancedSave = smb1EnhancedSave;
    smb1.forgivingDamage = CVarGetBool(kCVarSmb1ForgivingDamage, false);
    smb1.levelMap = ActiveLevelMap(ctx, 0); // the randomizer's level shuffle (UI/SaveModes.h)
    if (const Randomizer::Record* record = ActiveRecord(ctx, 0)) {
        smb1.enemyMap = record->enemyMap; // and its enemy shuffle
    }
    smb1.reportChecks = ChecksActive(ctx, 0); // the check catalogue (Randomizer/Checks.h)
    smb1.itemClasses = itemClasses;
    {
        // The characters (R4 unit 6): who plays each slot, and their profiles.
        const CharacterOptions characters = ActiveCharacters(ctx, 0);
        smb1.characterProfiles = characters.profiles;
        smb1.slotCharacters = characters.slots;
        smb1.powerUps = characters.powerUps;
        smb1.slotGuests = characters.slotGuests;
        smb1.guestPowerUps = characters.guestPowerUps;
    }
    {
        // "Always play as" another game's character (R6.4): a guest player.
        const GuestPlayerOptions guest = ActiveGuestPlayer(ctx, 0);
        smb1.guestPlayer = guest.character;
        smb1.guestPlayerPowerUp = guest.powerUp;
    }
    smb1.playAs = ActivePlayAs(ctx);
    smb1.powerUpCap = items(0).powerUpCap;
    smb1.starTime = items(0).starTime;
    smb1.slotAccess = slots(0);
    if (packPlays) { // a content pack's levels (Source/Packs/)
        smb1.levelEntry = ctx.pack->SmbEntry(Packs::Game::Smb1);
        smb1.levelSource = ctx.pack->SmbSource(Packs::Game::Smb1);
        smb1.areaMusic = ctx.pack->SmbMusic(Packs::Game::Smb1);
        smb1.areaReskin = ctx.pack->SmbReskin(Packs::Game::Smb1); // its reskins (E6)
        smb1.campaign = ctx.pack->SmbCampaign(Packs::Game::Smb1); // its worlds (E5 step 4)
    }
    cart->Smb1().SetOptions(smb1);

    Games::SMBLL::Game::Options smbll;
    smbll.nesBrickBounce = CVarGetBool(kCVarSmbllNesBrickBounce, false);
    smbll.pendingStar = PendingStar(ctx, 1);
    smbll.forgivingDamage = CVarGetBool(kCVarSmbllForgivingDamage, false);
    // The randomizer (UI/SaveModes.h): the file's level shuffle, and which
    // worlds it plays -- a record from before that setting existed (settings
    // version 1) keeps the cartridge's own rules.
    if (const Randomizer::Record* record = ActiveRecord(ctx, 1)) {
        smbll.levelMap = record->levelMap;
        smbll.enemyMap = record->enemyMap;
        const auto settings = record->DecodedSettings();
        if (settings && record->settingsVersion >= 2) {
            smbll.worldsPlayed = static_cast<int8_t>(settings->lostLevelsWorlds);
        }
    }
    smbll.reportChecks = ChecksActive(ctx, 1);
    smbll.itemClasses = itemClasses;
    {
        // The characters (R4 unit 6): who plays each slot, and their profiles.
        const CharacterOptions characters = ActiveCharacters(ctx, 1);
        smbll.characterProfiles = characters.profiles;
        smbll.slotCharacters = characters.slots;
        smbll.powerUps = characters.powerUps;
        smbll.slotGuests = characters.slotGuests;
        smbll.guestPowerUps = characters.guestPowerUps;
    }
    {
        const GuestPlayerOptions guest = ActiveGuestPlayer(ctx, 1);
        smbll.guestPlayer = guest.character;
        smbll.guestPlayerPowerUp = guest.powerUp;
    }
    smbll.playAs = ActivePlayAs(ctx);
    smbll.powerUpCap = items(1).powerUpCap;
    smbll.starTime = items(1).starTime;
    smbll.slotAccess = slots(1);
    if (packPlays) { // a content pack's levels (Source/Packs/)
        smbll.levelEntry = ctx.pack->SmbEntry(Packs::Game::Smbll);
        smbll.levelSource = ctx.pack->SmbSource(Packs::Game::Smbll);
        smbll.areaMusic = ctx.pack->SmbMusic(Packs::Game::Smbll);
        smbll.areaReskin = ctx.pack->SmbReskin(Packs::Game::Smbll); // its reskins (E6)
        smbll.campaign = ctx.pack->SmbCampaign(Packs::Game::Smbll); // its worlds (E5 step 4)
    }
    cart->Smbll().SetOptions(smbll);

    Games::SMB2U::Game::Options smb2;
    smb2.keepExtraHearts = CVarGetBool(kCVarSmb2KeepExtraHearts, false);
    smb2.bonusWager = forced || CVarGetBool(kCVarSmb2BonusWager, false); // (Archipelago mode: always)
    smb2.levelMap = ActiveLevelMap(ctx, 2); // the randomizer's level shuffle (UI/SaveModes.h)
    if (const Randomizer::Record* record = ActiveRecord(ctx, 2)) {
        smb2.enemyMap = record->enemyMap; // and its enemy shuffle (GuGFX for other worlds' enemies)
        const Smb2SelectControl select = ActiveSmb2Select(ctx); // AP2 2c: the characters as items
        smb2.selectable = select.selectable;
        smb2.selectWanted = select.wanted;
    }
    smb2.reportChecks = ChecksActive(ctx, 2);
    smb2.itemClasses = itemClasses;
    {
        const CharacterOptions characters = ActiveCharacters(ctx, 2); // the characters (R4 unit 6)
        smb2.slotCharacters = characters.slots;
        smb2.slotGuests = characters.slotGuests;
        smb2.guestPowerUps = characters.guestPowerUps;
    }
    {
        const GuestPlayerOptions guest = ActiveGuestPlayer(ctx, 2);
        smb2.guestPlayer = guest.character;
        smb2.guestPlayerPowerUp = guest.powerUp;
    }
    smb2.pendingStar = PendingStar(ctx, 2);
    smb2.pendingMushrooms = PendingMushrooms(ctx);
    smb2.healthUpgrades = items(2).healthUpgrades;
    smb2.starTime = items(2).starTime;
    smb2.slotAccess = slots(2);
    if (packPlays) {
        smb2.areaMusic = ctx.pack->Smb2Music();    // a content pack's music (E4)
        smb2.areaReskin = ctx.pack->Smb2Reskin();  // its reskins (E9)
        smb2.levelSource = ctx.pack->Smb2Source(); // and its levels (E8)
        smb2.campaign = ctx.pack->SmbCampaign(Packs::Game::Smb2u); // its worlds (E8 step 5)
    }
    cart->Smb2u().SetOptions(smb2);

    Games::SMB3::Game::Options smb3;
    smb3.levelMap = ActiveLevelMap(ctx, 3); // the randomizer's level shuffle (UI/SaveModes.h)
    if (const Randomizer::Record* record = ActiveRecord(ctx, 3)) {
        smb3.enemyMap = record->enemyMap; // and its enemy shuffle (GuGFX for other levels' enemies)
    }
    smb3.enhancedSave = forced || CVarGetBool(kCVarSmb3EnhancedSave, false);
    smb3.levelReentry = RandomizedRun(ctx, 3); // a randomized run's levels can always be played again
    smb3.reportChecks = ChecksActive(ctx, 3);
    smb3.itemClasses = itemClasses;
    smb3.toadHouseAllChests = ArchipelagoActive(ctx); // every chest a check
    smb3.toadHouseApItems = ArchipelagoActive(ctx);   // and another world's item, shown as the AP icon
    if (ArchipelagoActive(ctx)) {
        // The coin ship again while any of its locations in the seed (scouted:
        // it has an item class) is unchecked (docs/AP1_PLAN.md, "Coin ships").
        if (const std::optional<int> file = RunningSaveFile(ctx)) {
            const Randomizer::Store& store = ctx.saveData->Records();
            for (uint32_t id : Randomizer::Smb3CoinShipLocations()) {
                if (!store.IsChecked(*file, id) && store.LocationClass(*file, id) != Randomizer::ItemClass::None) {
                    smb3.coinShipAgain = true;
                    break;
                }
            }
        }
    }
    if (ArchipelagoActive(ctx)) {
        // The white Toad houses the file has earned (their checks), for the
        // map to raise wherever their levels were played.
        if (const std::optional<int> file = RunningSaveFile(ctx)) {
            for (uint16_t trigger : Randomizer::Smb3WhiteHouseTriggers()) {
                if (ctx.saveData->Records().IsChecked(*file, Randomizer::Smb3WhiteHouseLocation(trigger))) {
                    smb3.whiteHousesEarned.push_back(trigger);
                }
            }
        }
    }
    {
        // The characters (R4 unit 6): who plays each slot, and their profiles.
        const CharacterOptions characters = ActiveCharacters(ctx, 3);
        smb3.characterProfiles = characters.profiles;
        smb3.slotCharacters = characters.slots;
        smb3.powerUps = characters.powerUps;
        smb3.slotGuests = characters.slotGuests;
        smb3.guestPowerUps = characters.guestPowerUps;
    }
    {
        const GuestPlayerOptions guest = ActiveGuestPlayer(ctx, 3);
        smb3.guestPlayer = guest.character;
        smb3.guestPlayerPowerUp = guest.powerUp;
    }
    smb3.playAs = ActivePlayAs(ctx);
    {
        const Randomizer::GameItemOptions o = items(3);
        smb3.powerUpCap = o.powerUpCap;
        smb3.suits = o.suits;
        smb3.starTime = o.starTime;
        smb3.starSlow = o.starSlow;
        smb3.restock = o.restock;
        if (const Randomizer::Record* record = ActiveRecord(ctx, 3)) smb3.chestMap = record->chestMap; // multi-game chests
        // The counted item box (docs/ITEM_BOX_PLAN.md): the file's inventory.
        smb3.countedBox = CountedBoxOn(ctx);
        // (Off, too: counts left over go back into the cartridge's box, UnpackCountedBox.)
        if (const std::optional<int> file = InventoryFile(ctx)) smb3.inventory = ctx.saveData->Records().Inventory(*file);
        if (smb3.countedBox) {
            for (uint8_t g = 0; g < 4; ++g) { // other games' items in it: their own caps
                const Randomizer::GameItemOptions gi = items(g);
                smb3.boxGuestPowerUpCap[g] = gi.powerUpCap;
                smb3.boxGuestStar[g] = gi.starTime != 0;
            }
        }
        // The drawbridge option (Randomizer::Smb3MapKey), frozen in the record's settings.
        if (const Randomizer::Record* record = ActiveRecord(ctx, 3)) {
            Randomizer::GameSettings s;
            if (Randomizer::DecodeSettingsForGame(record->settingsVersion, record->settings, 3, s) &&
                (s.logicEnhancements & 0x02)) {
                smb3.drawbridges = o.drawbridgesLowered ? 2 : 1;
            }
        }
        smb3.slotAccess = slots(3);
        if (unlocks && access) smb3.worldAccess = Randomizer::WorldAccess(*unlocks, 3, *access);
    }
    if (packPlays) { // a content pack's levels (Source/Packs/)
        smb3.levelSource = ctx.pack->Smb3Source();
        smb3.levelIdentity = ctx.pack->Smb3Identity();
        smb3.areaMusic = ctx.pack->Smb3Music();
        smb3.areaReskin = ctx.pack->Smb3Reskin(); // its reskins (E6)
        // And its maps (docs/EDITOR_PLAN.md §3), with where this file left
        // them; each save of them goes to the pack's own file -- not while
        // testing, which writes no saves.
        smb3.maps = ctx.pack->Smb3Maps();
        smb3.mapsAdd = ctx.pack->Smb3MapMode() == Packs::MapMode::Add;
        smb3.mapStart = smb3.mapsAdd ? -1 : 0; // Add: the cartridge's world 1
        if (smb3.maps && ctx.bus) {
            const uint8_t file = static_cast<uint8_t>(ctx.bus->Read8(0x70000E) & 0x03); // SRAM_SMAS_Global_CurrentSaveFile
            smb3.mapProgress = ctx.packMapProgress[file];
            if (!cart->Testing()) {
                smb3.mapProgressSaved = [&ctx, file](const Games::Smb3MapProgress& progress) {
                    ctx.packMapProgress[file] = progress;
                    Packs::SaveMapProgress(ctx.packSaveDir, ctx.packMapProgress);
                };
            }
        }
    }
    cart->Smb3().SetOptions(smb3);
}

} // namespace UI
