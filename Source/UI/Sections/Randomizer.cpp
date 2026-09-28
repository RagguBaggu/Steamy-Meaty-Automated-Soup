// Randomizer and Network (docs/RANDOMIZER_PLAN.md). The Randomizer page is
// the settings a NEW randomized file is generated with, one tab per game,
// and the active save mode's records: what each file was generated with.
// A file's record never changes after it is made, so these settings only
// matter for files started after they change.
//
// Only what is built can be picked (the same-game level shuffle, and the
// same-game enemy shuffle where Randomizer/Catalog.h says each is built);
// the rest is shown greyed, so the page
// says what is coming without offering switches that do nothing.

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "Games/SMAS/SaveData.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Record.h"
#include "UI/CVar.h"
#include "UI/Menu.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

int GameIndex(UI::GameID game) {
    switch (game) {
        case UI::GameID::SMB1: return 0;
        case UI::GameID::LostLevels: return 1;
        case UI::GameID::SMB2: return 2;
        case UI::GameID::SMB3: return 3;
        case UI::GameID::None: break;
    }
    return 0;
}

void DrawSaveModes(UI::UIContext& ctx) {
    UI::SectionHeader("Save modes");
    ImGui::TextWrapped("Game select has three sets of save files: Normal (the cartridge's own), Randomizer and "
                       "Archipelago. Press L or R on game select, with no file window open, to switch between them. "
                       "Each set has its own files and its own top scores.");
    if (!ctx.saveData) {
        return;
    }
    const Games::SMAS::SaveMode mode = ctx.saveData->Mode();
    ImGui::Text("Current mode: %s", Games::SMAS::SaveModeName(mode));
    if (mode == Games::SMAS::SaveMode::Archipelago) {
        UI::Notice("Archipelago is not connected yet: files in this mode play the normal games for now, keeping a "
                   "record of the locations checked below. SMB3's Toad houses let every chest be opened, and "
                   "Enhanced Save is always on.");
    }

    // Archipelago mode's save set is the slot's (Games::SMAS::SaveData).
    UI::SectionHeader("Archipelago slot");
    ImGui::TextWrapped("Each Archipelago slot name has its own save files, so several slots played from this "
                       "copy never share progress. Connecting will set this; for now, type it here.");
    static char slotBuffer[64] = {};
    static bool slotBufferLoaded = false;
    if (!slotBufferLoaded) {
        const std::string current = ctx.saveData->ArchipelagoSlot();
        std::snprintf(slotBuffer, sizeof slotBuffer, "%s", current.c_str());
        slotBufferLoaded = true;
    }
    ImGui::InputText("Slot name", slotBuffer, sizeof slotBuffer);
    const bool canSwitch = UI::CanSwitchArchipelagoSlot(ctx);
    const bool changed = std::string(slotBuffer) != ctx.saveData->ArchipelagoSlot();
    ImGui::BeginDisabled(!canSwitch || !changed);
    if (ImGui::Button("Use this slot's saves")) {
        UI::SwitchArchipelagoSlot(ctx, slotBuffer);
    }
    ImGui::EndDisabled();
    if (!canSwitch && changed) {
        ImGui::SameLine();
        ImGui::TextDisabled("(return to the SMAS title or game select first)");
    }
    const std::string slot = ctx.saveData->ArchipelagoSlot();
    ImGui::TextDisabled("Using: %s", slot.empty() ? "no slot (Save/)"
                                                   : ("\"" + slot + "\" (Save/" +
                                                      Games::SMAS::SaveData::ArchipelagoSlotDirectory(slot).generic_string() +
                                                      "/)").c_str());

    // Archipelago's item-class colours on the world's checks (Randomizer/CheckTints.h).
    UI::SectionHeader("Check colours");
    ImGui::TextWrapped("In Archipelago mode, coins, item blocks, SMB2 grass and SMB3 Toad house chests take the "
                       "colour of the item they hold until they are collected: progression (purple), useful (blue) "
                       "or filler (cyan). A trap shows as progression or useful. Connecting will tell the port what "
                       "each location holds.");
    UI::CVarCheckbox("Preview check colours", UI::kCVarArchipelagoPreviewClasses, false,
                     "Until Archipelago is connected: give every unchecked location a colour picked from its ID, "
                     "to see the tints in play.");

    if (mode != Games::SMAS::SaveMode::Normal) {
        // The check catalogue (Randomizer/Checks.h): what each file has checked.
        UI::SectionHeader("Locations checked");
        const Randomizer::Store& checks = ctx.saveData->Records();
        for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
            const std::vector<uint32_t>& checked = checks.Checked(file);
            if (checked.empty()) {
                continue;
            }
            ImGui::PushID(1000 + file);
            if (ImGui::TreeNode("file", "File %c: %zu", 'A' + file, checked.size())) {
                for (int game = 0; game < Randomizer::kGameCount; ++game) {
                    const auto& all = Randomizer::Locations(static_cast<uint8_t>(game));
                    const size_t done = static_cast<size_t>(std::count_if(checked.begin(), checked.end(), [game](uint32_t id) {
                        return Randomizer::LocationGame(id) == game;
                    }));
                    if (done == 0) {
                        continue;
                    }
                    ImGui::PushID(game);
                    if (ImGui::TreeNode("game", "%s: %zu of %zu", UI::GameTabName(UI::kAllGames[static_cast<size_t>(game)]),
                                        done, all.size())) {
                        for (const Randomizer::Location& l : all) {
                            if (checks.IsChecked(file, l.id)) ImGui::BulletText("%s", l.name.c_str());
                        }
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (checks.Checked(0).empty() && checks.Checked(1).empty() && checks.Checked(2).empty() && checks.Checked(3).empty()) {
            UI::Notice("None yet. Clearing a level, or opening an SMB3 Toad house chest, checks a location (in "
                       "Randomizer mode, in a game the file has a seed for).");
        }
    }

    // A run's games (plan §4.1): new randomized files generate every one of
    // them together, and the file is locked for the rest.
    UI::SectionHeader("Games in the run");
    ImGui::TextWrapped("A NEW randomized file is a run of these games, generated together from one seed (so levels "
                       "from other games are dealt across them). A game left out is locked on that file: starting it "
                       "there is refused.");
    {
        const uint8_t games = UI::RunGamesForNewFile();
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            bool in = (games & (1u << g)) != 0;
            if (g > 0) ImGui::SameLine();
            // At least one game stays in.
            ImGui::BeginDisabled(in && (games & ~(1u << g)) == 0);
            if (ImGui::Checkbox(UI::GameTabName(UI::kAllGames[static_cast<size_t>(g)]), &in)) {
                UI::CVarSetInt(UI::kCVarRunGames, static_cast<int32_t>(in ? (games | (1u << g)) : (games & ~(1u << g))));
            }
            ImGui::EndDisabled();
        }
    }

    UI::SectionHeader("This mode's randomized files");
    if (mode != Games::SMAS::SaveMode::Randomizer) {
        UI::Notice("Only Randomizer mode has seeds so far.");
        return;
    }
    const Randomizer::Store& store = ctx.saveData->Records();
    if (store.PresenceMask() == 0) {
        UI::Notice("None yet. Starting a NEW file in Randomizer mode asks for a seed.");
        return;
    }
    if (ImGui::BeginTable("records", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("File");
        ImGui::TableSetupColumn("Game");
        ImGui::TableSetupColumn("Seed code / hash");
        ImGui::TableSetupColumn("Settings", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
            for (int game = 0; game < Randomizer::kGameCount; ++game) {
                const Randomizer::Record* r = store.Find(file, game);
                if (!r) {
                    continue;
                }
                ImGui::PushID(file * 4 + game);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%c", 'A' + file);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(UI::GameTabName(UI::kAllGames[static_cast<size_t>(game)]));
                ImGui::TableNextColumn();
                const std::string code = r->Code();
                ImGui::TextUnformatted(code.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Copy")) {
                    ImGui::SetClipboardText(code.c_str());
                }
                ImGui::TextDisabled("hash %s, generator v%u", r->Hash().c_str(), r->generatorVersion);
                ImGui::TableNextColumn();
                const auto settings = r->DecodedSettings();
                ImGui::TextWrapped("%s", settings ? Randomizer::DescribeSettings(*settings, r->game).c_str()
                                                  : "(made by a newer version of the port)");
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
}

void DrawNewFileSettings(UI::UIContext&, UI::GameID gameId) {
    const int game = GameIndex(gameId);
    UI::SectionHeader("Settings for new files");
    ImGui::TextWrapped("A NEW file started in Randomizer mode is generated with these. The file keeps them: changing "
                       "them later affects only files started afterwards.");
    const bool levelsBuilt = !Randomizer::Levels(static_cast<uint8_t>(game)).empty();
    if (!levelsBuilt) {
        UI::Notice("Not built yet for this game: its seeds play the normal layout for now.");
    }

    // The level randomizer: the options this build can do for this game are
    // selectable, the rest shown greyed.
    static const char* const kLevels[] = {"Off", "Levels match their worlds", "Levels from any world",
                                          "Levels from other games"};
    const char* cvar = UI::RandomizerCVar(game, "LevelShuffle");
    int current = UI::CVarGetInt(cvar, 0) & 3;
    if (!Randomizer::LevelShuffleAvailable(static_cast<uint8_t>(game), static_cast<Randomizer::LevelShuffle>(current))) {
        current = 0;
    }
    if (ImGui::BeginCombo("Level randomizer", kLevels[current])) {
        for (int i = 0; i < 4; ++i) {
            const bool available =
                Randomizer::LevelShuffleAvailable(static_cast<uint8_t>(game), static_cast<Randomizer::LevelShuffle>(i));
            ImGui::BeginDisabled(!available);
            if (ImGui::Selectable(kLevels[i], i == current)) {
                UI::CVarSetInt(cvar, i);
            }
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    UI::HelpMarker("Which level each slot plays. Castles, fortresses and airships only trade with each other.\n"
                   "Levels from other games: this game's levels join one pool with every other game in the run "
                   "set the same way, and each of those levels is dealt to one of their slots.");

    if (game == 1) {
        static const char* const kWorlds[] = {"Worlds 1-8", "Worlds 1-9, then A-D", "Worlds 1-D together"};
        UI::CVarCombo("Worlds played", UI::RandomizerCVar(game, "Worlds"), 0, kWorlds, 3,
                      "Worlds 1-8: the game is complete after 8-4's ending.\n"
                      "Worlds 1-9, then A-D: world 9 is always open (warping no longer locks it); levels from any "
                      "world shuffle among 1-9 and among A-D.\n"
                      "Worlds 1-D together: world 9 is always open, and every world shuffles as one.");
    }

    // The enemy randomizer: whatever SettingsAvailable says this build can do
    // (this game's enemies; with "all games", the guest games' too).
    static const char* const kEnemies[] = {"Off", "Enemies from this game", "Enemies from all games"};
    const bool enemiesBuilt = Randomizer::EnemyShuffleAvailable(static_cast<uint8_t>(game));
    auto enemyOptionAvailable = [&](int i) {
        Randomizer::GameSettings probe;
        probe.enemies = static_cast<Randomizer::EnemyShuffle>(i);
        return Randomizer::SettingsAvailable(static_cast<uint8_t>(game), probe);
    };
    const char* enemyCvar = UI::RandomizerCVar(game, "EnemyShuffle");
    int enemies = UI::CVarGetInt(enemyCvar, 0) % 3;
    if (!enemiesBuilt || !enemyOptionAvailable(enemies)) {
        enemies = 0;
    }
    ImGui::BeginDisabled(!enemiesBuilt);
    if (ImGui::BeginCombo("Enemy randomizer", kEnemies[enemies])) {
        for (int i = 0; i < 3; ++i) {
            ImGui::BeginDisabled(!enemyOptionAvailable(i));
            if (ImGui::Selectable(kEnemies[i], i == enemies)) {
                UI::CVarSetInt(enemyCvar, i);
            }
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    if (game == 2) {
        UI::HelpMarker("Each enemy in a level's list becomes another of its kind, the same one every time. An "
                       "enemy from another world is drawn with its own world's graphics (GuGFX). Bosses, rides "
                       "(Albatoss, Pidgit), Phanto, Cobrats, Hoopsters, Trouters, Sparks and Autobombs stay as "
                       "they are. With all games, every game's enemies join in, running by their own rules.");
    } else if (game == 3) {
        UI::HelpMarker("Each enemy in a level's list becomes another of its kind, the same one every time. An "
                       "enemy from another level is drawn with its own level's graphics (GuGFX). Bosses, Lakitu, "
                       "Piranha Plants, Thwomps, Podoboos, Rocky Wrenches, the Kuribo's shoe and the Hammer Bro "
                       "battles stay as they are. With all games, every game's enemies join in, running by "
                       "their own rules -- SMB2's can be stood on and ridden.");
    } else {
        UI::HelpMarker("Each enemy in a level's list becomes another of its kind, the same one every time. Bosses, "
                       "Lakitu, Piranha Plants, Podoboos, Bullet Bills, platforms and generators stay as they are. "
                       "With all games, every game's enemies join in, running by their own rules -- SMB2's can be "
                       "stood on and ridden.");
    }
    // SMB2 has no swimming enemies, so the water toggle would do nothing there.
    if (game != 2) {
        ImGui::BeginDisabled(enemies == 0);
        UI::CVarCheckbox("Water enemies anywhere", UI::RandomizerCVar(game, "WaterEnemiesAnywhere"), false,
                         "Swimming enemies (Bloopers, Cheep-Cheeps) can turn up on land, and land enemies in water.");
        ImGui::EndDisabled();
    }
    ImGui::EndDisabled();
    if (!enemiesBuilt) {
        UI::Notice("Enemies for this game come later: its enemy graphics load per world or level, so an enemy "
                   "from elsewhere needs its tiles loaded too.");
    }

    ImGui::BeginDisabled(current != static_cast<int>(Randomizer::LevelShuffle::OtherGames));
    UI::CVarCheckbox("Match themes", UI::RandomizerCVar(game, "MatchThemes"), false,
                     "With levels from other games: an underground slot gets an underground level, a castle a castle. "
                     "It applies when every game using levels from other games has it on.");
    ImGui::EndDisabled();
    UI::Notice("Coming later: characters from the other games.");
    ImGui::BeginDisabled(true);
    UI::CVarCheckbox("Random character", UI::RandomizerCVar(game, "RandomCharacter"), false,
                     "In levels from other games, play as one of that game's characters.");
    ImGui::EndDisabled();
}

void DrawNetwork(UI::UIContext&) {
    UI::Notice("Not started. This is where the Archipelago server connection (host, slot name, password, "
               "connection status) will go.");
}

} // namespace

UI_REGISTER(RegisterRandomizerSections) {
    UI::RegisterSection("Randomizer", "Seeds & Settings", 0)
        .Keywords("seed code random save mode archipelago level enemy character shuffle")
        .Common(DrawSaveModes)
        .Games(DrawNewFileSettings);
    UI::RegisterSection("Network", "Archipelago Server", 0).Keywords("connect online multiworld").Common(DrawNetwork);
}
