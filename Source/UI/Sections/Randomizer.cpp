// Randomizer and Network (docs/RANDOMIZER_PLAN.md). The Randomizer page is
// the seed panel: one game or several, one set of options for all of them,
// a file slot and a seed, and Generate -- which makes the records then and
// there, so game select shows the file at its first level. Below it, the
// active save mode's seeds. A record never changes once made, so the panel's
// settings only matter for seeds made after they change.
//
// Only what is built can be picked (Randomizer/Catalog.h says what is); the
// rest is shown greyed, so the page says what is coming without offering
// switches that do nothing.
//
// The Network tab's Main page holds everything Archipelago's: the slot's
// save set, the check colours and the checked locations.

#include <imgui.h>

#include <algorithm>
#include <bit>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>

#include "Games/SMAS/SaveData.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Record.h"
#include "UI/CVar.h"
#include "UI/Menu.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

// The panel's choices, kept between runs.
constexpr const char* kCVarMulti = "gRandomizer.Seed.Multi";
constexpr const char* kCVarSingleGame = "gRandomizer.Seed.Game";
constexpr const char* kCVarMultiGames = "gRandomizer.Seed.Games";
constexpr const char* kCVarLevels = "gRandomizer.Seed.Levels";
constexpr const char* kCVarMatchThemes = "gRandomizer.Seed.MatchThemes";
constexpr const char* kCVarEnemies = "gRandomizer.Seed.Enemies";
constexpr const char* kCVarWater = "gRandomizer.Seed.WaterEnemiesAnywhere";
constexpr const char* kCVarWorlds = "gRandomizer.Seed.LostLevelsWorlds";
// 0: each game's Mario; 1: the Mario randomizer; 2 + a Randomizer::Character:
// always play as him (R4 unit 6).
constexpr const char* kCVarCharacter = "gRandomizer.Seed.Character";
constexpr const char* kCVarFile = "gRandomizer.Seed.File";
constexpr const char* kCVarManualSeed = "gRandomizer.Seed.Manual";

const char* GameName(int g) { return UI::GameTabName(UI::kAllGames[static_cast<size_t>(g & 3)]); }

std::string GameList(uint8_t games) {
    std::string names;
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (games & (1u << g)) names += std::string(names.empty() ? "" : ", ") + GameName(g);
    }
    return names;
}

int Count(uint8_t games) {
    int n = 0;
    for (int g = 0; g < Randomizer::kGameCount; ++g) n += (games >> g) & 1;
    return n;
}

// The manual seed box, and what it holds.
struct ManualSeed {
    char text[96] = {};
    std::optional<uint64_t> seed;                // a bare seed
    std::optional<Randomizer::SeedCode> code;     // or a whole seed code
};
ManualSeed g_manual;

void ParseManual() {
    g_manual.seed.reset();
    g_manual.code.reset();
    if (g_manual.text[0] == '\0') return;
    if (const auto seed = Randomizer::ParseSeed(g_manual.text)) {
        g_manual.seed = seed;
    } else if (const auto code = Randomizer::ParseSeedCode(g_manual.text)) {
        g_manual.code = code;
    }
}

// The last Generate's outcome, shown under the button until the next.
struct Outcome {
    bool ok = false;
    std::string text;
};
Outcome g_outcome;

void Generate(UI::UIContext& ctx, const UI::SeedRequest& request) {
    std::string error;
    if (UI::GenerateSeed(ctx, request, error)) {
        g_outcome = {true, "Made. Game select shows " + GameList(request.games) + " on file " +
                               static_cast<char>('A' + request.file) + " at the first level."};
    } else {
        g_outcome = {false, error};
    }
}
bool g_confirmOverwrite = false;

// The request the panel describes now. A seed code's own games and settings
// win over the controls (which show them, greyed).
constexpr int kCharacterEveryCast = 2 + Randomizer::kCharacterCount; // the "Mario randomizer" choice after the ten "always"s

UI::SeedRequest CurrentRequest() {
    UI::SeedRequest r;
    r.multi = UI::CVarGetBool(kCVarMulti, false);
    r.games = r.multi ? static_cast<uint8_t>(UI::CVarGetInt(kCVarMultiGames, 0x0F) & 0x0F)
                      : static_cast<uint8_t>(1u << (UI::CVarGetInt(kCVarSingleGame, 0) & 3));
    r.options.levels = static_cast<Randomizer::LevelShuffle>(UI::CVarGetInt(kCVarLevels, 0) & 3);
    r.options.matchThemes = UI::CVarGetBool(kCVarMatchThemes, false);
    r.options.enemies = static_cast<Randomizer::EnemyShuffle>(UI::CVarGetInt(kCVarEnemies, 0) % 3);
    r.options.waterEnemiesAnywhere = UI::CVarGetBool(kCVarWater, false);
    r.options.lostLevelsWorlds = static_cast<Randomizer::LostLevelsWorlds>(UI::CVarGetInt(kCVarWorlds, 0) % 3);
    const int character = UI::CVarGetInt(kCVarCharacter, 0);
    // 0 each game's Mario, 1 random from the level's own game, 2 + a
    // Character always him, kCharacterEveryCast random from every game's cast.
    r.options.randomCharacter = character == 1 || character == kCharacterEveryCast;
    r.options.anyCast = character == kCharacterEveryCast;
    // "Always play as" (R6.4): 2 + the Character.
    r.options.playAs = character >= 2 && character < 2 + Randomizer::kCharacterCount ? static_cast<uint8_t>(character - 1) : 0;
    r.file = UI::CVarGetInt(kCVarFile, 0) & 3;
    if (UI::CVarGetBool(kCVarManualSeed, false)) {
        if (g_manual.seed) {
            r.seed = g_manual.seed;
        } else if (g_manual.code) {
            r.seed = g_manual.code->seed;
            r.codeSettings = std::make_pair(g_manual.code->settingsVersion, g_manual.code->settings);
            // A run's code names its games; one from before runs is the
            // single game picked above.
            if (const uint8_t games = Randomizer::RunGames(g_manual.code->settingsVersion, g_manual.code->settings)) {
                r.games = games;
                r.multi = Count(games) >= 2;
            } else {
                r.multi = false;
            }
            Randomizer::GameSettings shown;
            const int first = static_cast<int>(std::countr_zero(static_cast<unsigned>(r.games)));
            if (Randomizer::DecodeSettingsForGame(g_manual.code->settingsVersion, g_manual.code->settings,
                                                  static_cast<uint8_t>(first), shown) ||
                Randomizer::DecodeSettings(g_manual.code->settingsVersion, g_manual.code->settings, shown)) {
                r.options = shown;
            }
            Randomizer::GameSettings lostLevels;
            if (Randomizer::DecodeSettingsForGame(g_manual.code->settingsVersion, g_manual.code->settings, 1, lostLevels)) {
                r.options.lostLevelsWorlds = lostLevels.lostLevelsWorlds;
            }
        }
    }
    return r;
}

// A combo over a CVar whose unavailable entries are greyed; `value` is what
// to show (a seed code's, when one is pasted).
void Choice(const char* label, const char* cvar, int value, const char* const items[], int count,
            const std::function<bool(int)>& available) {
    if (ImGui::BeginCombo(label, items[value])) {
        for (int i = 0; i < count; ++i) {
            ImGui::BeginDisabled(!available(i));
            if (ImGui::Selectable(items[i], i == value)) UI::CVarSetInt(cvar, i);
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
}

void DrawSeedPanel(UI::UIContext& ctx) {
    if (const auto target = UI::TakeSeedPanelTarget()) {
        // From the no-seed notice: that file, and its game.
        UI::CVarSetInt(kCVarFile, target->file);
        if (UI::CVarGetBool(kCVarMulti, false)) {
            UI::CVarSetInt(kCVarMultiGames, UI::CVarGetInt(kCVarMultiGames, 0x0F) | (1 << target->game));
        } else {
            UI::CVarSetInt(kCVarSingleGame, target->game);
        }
    }
    const UI::SeedRequest request = CurrentRequest();
    const bool fromCode = request.codeSettings.has_value();

    ImGui::TextWrapped("A seed is made for one of Randomizer mode's file slots (switch modes with L or R on game "
                       "select). Its settings are fixed when it is made; changing them here later only affects seeds "
                       "made afterwards.");
    if (fromCode) {
        UI::Notice("The games and options come from the seed code below: clear it to choose your own.");
    }

    // 1. One game or several.
    UI::SectionHeader("Games");
    ImGui::BeginDisabled(fromCode);
    if (ImGui::RadioButton("Single game", !request.multi)) UI::CVarSetBool(kCVarMulti, false);
    ImGui::SameLine();
    if (ImGui::RadioButton("Multi-game", request.multi)) UI::CVarSetBool(kCVarMulti, true);
    UI::HelpMarker("Single game: one game's seed. A file slot can hold one for each game.\n"
                   "Multi-game: one seed for several games at once, whose levels can be dealt between them. A file "
                   "slot holds one at most, and erasing any of its games' files erases them all.");
    ImGui::Indent();
    ImGui::BeginDisabled(request.multi);
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (g > 0) ImGui::SameLine();
        ImGui::PushID(g);
        if (ImGui::RadioButton(GameName(g), !request.multi && (request.games & (1u << g)) != 0)) {
            UI::CVarSetInt(kCVarSingleGame, g);
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!request.multi);
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (g > 0) ImGui::SameLine();
        ImGui::PushID(10 + g);
        bool in = request.multi && (request.games & (1u << g)) != 0;
        if (ImGui::Checkbox(GameName(g), &in)) {
            const int games = UI::CVarGetInt(kCVarMultiGames, 0x0F);
            UI::CVarSetInt(kCVarMultiGames, in ? (games | (1 << g)) : (games & ~(1 << g)));
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::Unindent();
    const bool enoughGames = !request.multi || Count(request.games) >= 2;
    if (!enoughGames) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "Tick at least two games for a multi-game seed.");
    }

    // 2. The options, one set for every game in the seed.
    UI::SectionHeader(request.multi ? "Options (for every game in the seed)" : "Options");
    ImGui::BeginDisabled(!enoughGames);
    static const char* const kLevels[] = {"Off", "Levels within their worlds", "Levels from any world",
                                          "Levels from other games"};
    const int levels = static_cast<int>(request.options.levels) & 3;
    Choice("Level randomizer", kCVarLevels, levels, kLevels, 4, [&](int i) {
        if (i == 3 && !request.multi) return false; // other games need other games in the seed
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            if ((request.games & (1u << g)) &&
                Randomizer::LevelShuffleAvailable(static_cast<uint8_t>(g), static_cast<Randomizer::LevelShuffle>(i))) {
                return true;
            }
        }
        return i == 0;
    });
    UI::HelpMarker("Which level each level slot plays. Castles, fortresses and airships only trade with each other.\n"
                   "Levels from other games (multi-game seeds): every game's levels join one pool, and each is dealt "
                   "to one slot of one of the games.");
    ImGui::Indent();
    ImGui::BeginDisabled(levels != static_cast<int>(Randomizer::LevelShuffle::OtherGames));
    bool themes = request.options.matchThemes;
    if (ImGui::Checkbox("Match themes", &themes)) UI::CVarSetBool(kCVarMatchThemes, themes);
    UI::HelpMarker("With levels from other games: an underground slot gets an underground level, a castle a castle.");
    ImGui::EndDisabled();
    ImGui::Unindent();

    static const char* const kEnemies[] = {"Off", "Enemies from their own game", "Enemies from all games"};
    const int enemies = static_cast<int>(request.options.enemies) % 3;
    Choice("Enemy randomizer", kCVarEnemies, enemies, kEnemies, 3, [&](int i) {
        Randomizer::GameSettings probe;
        probe.enemies = static_cast<Randomizer::EnemyShuffle>(i);
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            if ((request.games & (1u << g)) && Randomizer::SettingsAvailable(static_cast<uint8_t>(g), probe)) return true;
        }
        return i == 0;
    });
    UI::HelpMarker("Each enemy in a level's list becomes another of its kind, the same one every time: walkers, tall "
                   "walkers (the Bros, the giants, Ostro, Pokey), fliers, swimmers and enemies that stay put each "
                   "trade only among themselves. Bosses, rides, Lakitu, Piranha Plants and the like stay as they are.\n"
                   "Enemies from all games: every game's enemies join in, running by their own rules -- SMB2's can "
                   "be stood on and ridden. An enemy away from its graphics is drawn with its own.");
    ImGui::Indent();
    ImGui::BeginDisabled(enemies == 0);
    bool water = request.options.waterEnemiesAnywhere;
    if (ImGui::Checkbox("Water enemies anywhere", &water)) UI::CVarSetBool(kCVarWater, water);
    UI::HelpMarker("Swimming enemies (Bloopers, Cheep-Cheeps) can turn up on land, and walkers in water. SMB2 has no "
                   "swimming enemies, so it is unchanged.");
    ImGui::EndDisabled();
    ImGui::Unindent();

    // The characters (R4 unit 6): who plays each level.
    {
        const int shown = request.options.randomCharacter ? (request.options.anyCast ? kCharacterEveryCast : 1)
                          : request.options.playAs != 0 ? request.options.playAs + 1
                                                         : 0;
        std::string preview = shown == 0                     ? "Each game's Mario"
                              : shown == 1                   ? "Random for every level"
                              : shown == kCharacterEveryCast ? "Random from every game's cast"
                                                             : std::string("Always play as ") +
                                                                   Randomizer::CharacterName(static_cast<Randomizer::Character>(shown - 2));
        if (ImGui::BeginCombo("Mario randomizer", preview.c_str())) {
            if (ImGui::Selectable("Each game's Mario", shown == 0)) UI::CVarSetInt(kCVarCharacter, 0);
            if (ImGui::Selectable("Random for every level", shown == 1)) UI::CVarSetInt(kCVarCharacter, 1);
            if (ImGui::Selectable("Random from every game's cast", shown == kCharacterEveryCast)) {
                UI::CVarSetInt(kCVarCharacter, kCharacterEveryCast);
            }
            ImGui::Separator();
            // "Always play as" is the chosen character himself -- his own
            // game's moves, power-ups and graphics -- in every game's levels:
            // guest players (R6) in the other games'.
            for (int c = 0; c < Randomizer::kCharacterCount; ++c) {
                const std::string label = std::string("Always play as ") + Randomizer::CharacterName(static_cast<Randomizer::Character>(c));
                if (ImGui::Selectable(label.c_str(), shown == 2 + c)) UI::CVarSetInt(kCVarCharacter, 2 + c);
            }
            ImGui::EndCombo();
        }
        UI::HelpMarker("Who plays each level -- always one of its own game's characters, with his own power-up, which "
                       "he keeps between levels and games (SMB1 Mario and SMB3 Mario are two characters).\n"
                       "Each game's Mario: as the games have it (SMB2's character select, The Lost Levels' title "
                       "choice).\n"
                       "Random for every level: a character of the level's own game for each level, fixed by the seed. "
                       "In SMB3's own levels, Luigi takes over the level while the map stays Mario's.\n"
                       "Random from every game's cast: any of the ten characters for each level, fixed by the seed -- "
                       "one from another game plays it as himself, with his own game's moves.\n"
                       "Always play as: the chosen character himself, with his own game's moves, power-ups and "
                       "graphics, in every game's levels -- he keeps his power-up from game to game.");
    }

    if (request.games & 0x02) {
        static const char* const kWorlds[] = {"Worlds 1-8", "Worlds 1-9, then A-D", "Worlds 1-D together"};
        const int worlds = static_cast<int>(request.options.lostLevelsWorlds) % 3;
        Choice("The Lost Levels' worlds", kCVarWorlds, worlds, kWorlds, 3, [](int) { return true; });
        UI::HelpMarker("Worlds 1-8: the game is complete after 8-4's ending.\n"
                       "Worlds 1-9, then A-D: world 9 is always open (warping no longer locks it); levels from any "
                       "world shuffle among 1-9 and among A-D.\n"
                       "Worlds 1-D together: world 9 is always open, and every world shuffles as one.");
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled(); // fromCode

    // 3. The file slot, and what it already holds.
    UI::SectionHeader("File slot");
    const Randomizer::Store* store = ctx.saveData ? &ctx.saveData->Records() : nullptr;
    for (int f = 0; f < Randomizer::Store::kFileCount; ++f) {
        if (f > 0) ImGui::SameLine();
        char label[8];
        std::snprintf(label, sizeof label, "%c", 'A' + f);
        if (ImGui::RadioButton(label, request.file == f)) UI::CVarSetInt(kCVarFile, f);
    }
    if (store && ctx.saveData->Mode() == Games::SMAS::SaveMode::Randomizer) {
        const uint8_t multi = store->MultiGames(request.file);
        uint8_t singles = 0;
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            if (store->Find(request.file, g) && !(multi & (1u << g))) singles = static_cast<uint8_t>(singles | (1u << g));
        }
        if (multi == 0 && singles == 0) {
            ImGui::TextDisabled("File %c has no seeds yet.", 'A' + request.file);
        }
        if (multi != 0) ImGui::TextDisabled("File %c's multi-game seed: %s.", 'A' + request.file, GameList(multi).c_str());
        if (singles != 0) {
            ImGui::TextDisabled("File %c's single-game seeds: %s.", 'A' + request.file, GameList(singles).c_str());
        }
    }

    // 4. The seed.
    UI::SectionHeader("Seed");
    const bool manual = UI::CVarGetBool(kCVarManualSeed, false);
    if (ImGui::RadioButton("Random", !manual)) UI::CVarSetBool(kCVarManualSeed, false);
    ImGui::SameLine();
    if (ImGui::RadioButton("Enter one", manual)) UI::CVarSetBool(kCVarManualSeed, true);
    if (manual) {
        ImGui::SetNextItemWidth(380.0f);
        if (ImGui::InputTextWithHint("##seed", "XXXX-XXXX-XXXX-X  or  SMAS-XXXX-XXXX-...", g_manual.text,
                                     sizeof g_manual.text)) {
            ParseManual();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) {
            g_manual = ManualSeed{};
        }
        ImGui::TextDisabled("A seed: 13 characters -- 0-9 and A-Z but I, L, O and U -- in groups of four,");
        ImGui::TextDisabled("XXXX-XXXX-XXXX-X, used with the options above. Or a whole seed code, SMAS-XXXX-...,");
        ImGui::TextDisabled("which brings its own games and options (Copy one from the list below).");
        if (g_manual.text[0] != '\0') {
            if (g_manual.seed) {
                ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f), "Seed %s",
                                   Randomizer::FormatSeed(*g_manual.seed).c_str());
            } else if (g_manual.code) {
                ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f), "Seed code for %s",
                                   GameList(request.games).c_str());
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f),
                                   "Not a seed or a seed code (a character may be mistyped).");
            }
        }
    }

    // 5. Generate.
    ImGui::Spacing();
    const UI::SlotCheck check = UI::CheckSeedSlot(ctx, request);
    const bool seedOk = !manual || g_manual.seed || g_manual.code;
    if (!check.allowed || check.multiExists) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", check.reason.c_str());
    } else if (check.overwrites != 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "%s", check.reason.c_str());
    }
    ImGui::BeginDisabled(!check.allowed || check.multiExists || !enoughGames || !seedOk);
    char button[64];
    std::snprintf(button, sizeof button, "Generate on file %c", 'A' + request.file);
    if (ImGui::Button(button, ImVec2(220.0f, 0.0f))) {
        if (check.overwrites != 0) {
            g_confirmOverwrite = true;
        } else {
            Generate(ctx, request);
        }
    }
    ImGui::EndDisabled();

    // The overwrite, confirmed.
    constexpr const char* kConfirm = "Overwrite file?";
    if (g_confirmOverwrite) {
        ImGui::OpenPopup(kConfirm);
        g_confirmOverwrite = false;
    }
    if (ImGui::BeginPopupModal(kConfirm, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(check.reason.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Overwrite", ImVec2(120.0f, 0.0f))) {
            Generate(ctx, request);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!g_outcome.text.empty()) {
        ImGui::TextColored(g_outcome.ok ? ImVec4(0.55f, 0.9f, 0.55f, 1.0f) : ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s",
                           g_outcome.text.c_str());
    }
}

void DrawSeedList(UI::UIContext& ctx) {
    UI::SectionHeader("This mode's seeds");
    if (!ctx.saveData || ctx.saveData->Mode() != Games::SMAS::SaveMode::Randomizer) {
        UI::Notice("Seeds are Randomizer mode's: switch to it with L or R on game select.");
        return;
    }
    const Randomizer::Store& store = ctx.saveData->Records();
    if (store.PresenceMask() == 0) {
        UI::Notice("None yet.");
        return;
    }
    if (!ImGui::BeginTable("seeds", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        return;
    }
    ImGui::TableSetupColumn("File");
    ImGui::TableSetupColumn("Games");
    ImGui::TableSetupColumn("Seed code / hash");
    ImGui::TableSetupColumn("Settings", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
    for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
        const uint8_t multi = store.MultiGames(file);
        bool multiShown = false;
        for (int game = 0; game < Randomizer::kGameCount; ++game) {
            const Randomizer::Record* r = store.Find(file, game);
            if (!r) continue;
            const bool inMulti = (multi & (1u << game)) != 0;
            if (inMulti && multiShown) continue; // a multi-game seed is one row
            multiShown = multiShown || inMulti;
            ImGui::PushID(file * 4 + game);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%c", 'A' + file);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(inMulti ? ("Multi: " + GameList(multi)).c_str() : GameName(game));
            ImGui::TableNextColumn();
            const std::string code = r->Code();
            ImGui::TextUnformatted(code.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(code.c_str());
            ImGui::TextDisabled("hash %s, generator v%u", r->Hash().c_str(), r->generatorVersion);
            ImGui::TableNextColumn();
            const auto settings = r->DecodedSettings();
            ImGui::TextWrapped("%s", settings ? Randomizer::DescribeSettings(*settings, r->game).c_str()
                                              : "(made by a newer version of the port)");
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
    ImGui::TextDisabled("Erasing a file on game select erases its seed; erasing any game of a multi-game seed erases");
    ImGui::TextDisabled("every game in it.");
}

void DrawSeeds(UI::UIContext& ctx) {
    DrawSeedPanel(ctx);
    DrawSeedList(ctx);
}

// --- Network > Main: Archipelago ----------------------------------------------

void DrawArchipelago(UI::UIContext& ctx) {
    UI::SectionHeader("Archipelago");
    UI::Notice("Not connected yet: the server connection (host, slot name, password, status) comes here. Archipelago "
               "mode's files play the normal games for now, keeping a record of the locations checked below. SMB3's "
               "Toad houses let every chest be opened, and Enhanced Save is always on.");
    if (!ctx.saveData) {
        return;
    }
    if (ctx.saveData->Mode() == Games::SMAS::SaveMode::Archipelago) {
        ImGui::TextUnformatted("Archipelago mode is on (L or R on game select switches modes).");
    }

    // Archipelago mode's save set is the slot's (Games::SMAS::SaveData).
    ImGui::Spacing();
    ImGui::TextUnformatted("Slot");
    ImGui::TextWrapped("Each Archipelago slot name has its own save files, so several slots played from this copy "
                       "never share progress. Connecting will set this; for now, type it here.");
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
    ImGui::Spacing();
    ImGui::TextUnformatted("Check colours");
    ImGui::TextWrapped("Coins, item blocks, SMB2 grass and SMB3 Toad house chests take the colour of the item they "
                       "hold until they are collected: progression (purple), useful (blue) or filler (cyan). A trap "
                       "shows as progression or useful. Connecting will tell the port what each location holds.");
    UI::CVarCheckbox("Preview check colours", UI::kCVarArchipelagoPreviewClasses, false,
                     "Until Archipelago is connected: give every unchecked location a colour picked from its ID, "
                     "to see the tints in play.");

    // The check catalogue (Randomizer/Checks.h): what each file has checked.
    if (ctx.saveData->Mode() == Games::SMAS::SaveMode::Normal) {
        return;
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Locations checked");
    const Randomizer::Store& checks = ctx.saveData->Records();
    bool any = false;
    for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
        const std::vector<uint32_t>& checked = checks.Checked(file);
        if (checked.empty()) {
            continue;
        }
        any = true;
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
                if (ImGui::TreeNode("game", "%s: %zu of %zu", GameName(game), done, all.size())) {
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
    if (!any) {
        UI::Notice("None yet in this mode. Clearing a level, or opening an SMB3 Toad house chest, checks a location "
                   "(in Randomizer mode, in a game the file has a seed for).");
    }
}

} // namespace

UI_REGISTER(RegisterRandomizerSections) {
    UI::RegisterSection("Randomizer", "Seeds", 0)
        .Keywords("seed code random save mode level enemy character shuffle file slot generate multi")
        .Common(DrawSeeds);
    UI::RegisterSection("Network", "Main", 0)
        .Keywords("archipelago connect online multiworld slot check colours locations")
        .Common(DrawArchipelago);
}
