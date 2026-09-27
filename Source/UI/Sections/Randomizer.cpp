// Randomizer and Network (docs/RANDOMIZER_PLAN.md). The Randomizer page is
// the settings a NEW randomized file is generated with, one tab per game,
// and the active save mode's records: what each file was generated with.
// A file's record never changes after it is made, so these settings only
// matter for files started after they change.
//
// Only what is built can be picked (the same-game level shuffle, for the
// games Randomizer/Catalog.h lists); the rest is shown greyed, so the page
// says what is coming without offering switches that do nothing.

#include <imgui.h>

#include <string>

#include "Games/SMAS/SaveData.h"
#include "Randomizer/Catalog.h"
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
        UI::Notice("Archipelago is not connected yet: files in this mode play the normal games for now.");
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
    UI::HelpMarker("Which level each slot plays. Castles, fortresses and airships only trade with each other. "
                   "Levels from other games come later.");

    if (game == 1) {
        static const char* const kWorlds[] = {"Worlds 1-8", "Worlds 1-9, then A-D", "Worlds 1-D together"};
        UI::CVarCombo("Worlds played", UI::RandomizerCVar(game, "Worlds"), 0, kWorlds, 3,
                      "Worlds 1-8: the game is complete after 8-4's ending.\n"
                      "Worlds 1-9, then A-D: world 9 is always open (warping no longer locks it); levels from any "
                      "world shuffle among 1-9 and among A-D.\n"
                      "Worlds 1-D together: world 9 is always open, and every world shuffles as one.");
    }

    UI::Notice("Coming later: the enemy randomizer, then levels, enemies and characters from the other games.");
    ImGui::BeginDisabled(true);
    UI::CVarCheckbox("Match themes", UI::RandomizerCVar(game, "MatchThemes"), false,
                     "With levels from other games: an underground slot gets an underground level, a castle a castle.");
    static const char* const kEnemies[] = {"Off", "Enemies from this game", "Enemies from all games"};
    UI::CVarCombo("Enemy randomizer", UI::RandomizerCVar(game, "EnemyShuffle"), 0, kEnemies, 3,
                  "Bosses, and enemies a level cannot be finished without, stay where they are.");
    UI::CVarCheckbox("Water enemies anywhere", UI::RandomizerCVar(game, "WaterEnemiesAnywhere"), false,
                     "Let swimming enemies appear on land and land enemies in water.");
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
