#include "UI/SaveModes.h"

#include <imgui.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Core/Bus.h"
#include "Core/Input.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMAS/SaveModeOverlay.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Generator.h"
#include "UI/CVar.h"
#include "UI/GameOptions.h"
#include "UI/UIContext.h"

namespace UI {

namespace {

using Games::SMAS::SaveMode;

const char* const kGameKeys[Randomizer::kGameCount] = {"SMB1", "SMBLL", "SMB2U", "SMB3"};
const char* const kGameNames[Randomizer::kGameCount] = {"Super Mario Bros.", "The Lost Levels",
                                                        "Super Mario Bros. 2", "Super Mario Bros. 3"};

// --- The new-file prompt ------------------------------------------------------

struct Prompt {
    bool open = false;
    uint8_t chunk = 0;           // file * 4 + game
    uint64_t openedAtFrame = 0;  // pad answers count from the frame after
    char code[96] = {};
    std::string error;
};
Prompt g_prompt;

// The lock notice (Boot::TakeBlockedChunk): a start a randomized run refused.
struct Locked {
    bool open = false;
    uint8_t chunk = 0;    // file * 4 + game
    uint8_t runGames = 0; // the file's run's games; 0: the file has no run yet
};
Locked g_locked;

// The run the menu would start: its games and each one's settings.
std::vector<uint8_t> RunSettingsForNewFile() {
    Randomizer::GameSettings settings[Randomizer::kGameCount];
    for (int g = 0; g < Randomizer::kGameCount; ++g) settings[g] = SettingsForNewFile(g);
    return Randomizer::EncodeRunSettings(RunGamesForNewFile(), settings);
}

// A file's run's games (bit n: game n); 0 if it has no run (no records, or
// only records from before runs).
uint8_t FileRunGames(const Randomizer::Store& store, int file) {
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        if (const Randomizer::Record* r = store.Find(file, g)) {
            if (const uint8_t games = Randomizer::RunGames(r->settingsVersion, r->settings)) return games;
        }
    }
    return 0;
}

void GenerateAndProceed(UIContext& ctx, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed) {
    const int file = g_prompt.chunk >> 2;
    const uint8_t game = static_cast<uint8_t>(g_prompt.chunk & 3);
    if (settingsVersion == Randomizer::kRunSettingsVersion) {
        // A run: every game's record at once, so the levels dealt across them
        // (levels from other games) are fixed together.
        for (const Randomizer::Record& r : Randomizer::GenerateRun(settings, seed)) {
            ctx.saveData->Records().Put(file, r);
        }
    } else {
        ctx.saveData->Records().Put(file, Randomizer::Generate(game, settingsVersion, settings, seed));
    }
    ctx.Cart()->Shell().AnswerRecordRequest(true);
    g_prompt.open = false;
}

// A file with records from before runs keeps them: its new game gets a record
// of its own, as then, rather than a run generated over the others.
bool FileHasRecords(const Randomizer::Store& store, int file) {
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (store.Find(file, g)) return true;
    }
    return false;
}

void AcceptRandomSeed(UIContext& ctx) {
    const int file = g_prompt.chunk >> 2;
    if (FileHasRecords(ctx.saveData->Records(), file)) {
        GenerateAndProceed(ctx, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(SettingsForNewFile(g_prompt.chunk & 3)),
                           Randomizer::RandomSeed());
        return;
    }
    GenerateAndProceed(ctx, Randomizer::kRunSettingsVersion, RunSettingsForNewFile(), Randomizer::RandomSeed());
}

void AcceptSeedCode(UIContext& ctx) {
    const std::optional<Randomizer::SeedCode> code = Randomizer::ParseSeedCode(g_prompt.code);
    if (!code) {
        g_prompt.error = "That is not a seed code (a letter may be mistyped).";
        return;
    }
    const uint8_t game = static_cast<uint8_t>(g_prompt.chunk & 3);
    if (code->settingsVersion == Randomizer::kRunSettingsVersion) {
        if (FileHasRecords(ctx.saveData->Records(), g_prompt.chunk >> 2)) {
            g_prompt.error = "This file already has seeds from before runs: a run's code needs a new file.";
            return;
        }
        // A run's code: this game must be in it, and every game's options built.
        const uint8_t games = Randomizer::RunGames(code->settingsVersion, code->settings);
        if (games == 0) {
            g_prompt.error = "That seed code was made by a newer version of the port.";
            return;
        }
        if (!(games & (1u << game))) {
            g_prompt.error = "That seed code's run does not include this game.";
            return;
        }
        for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
            Randomizer::GameSettings part;
            if ((games & (1u << g)) && (!Randomizer::DecodeSettingsForGame(code->settingsVersion, code->settings, g, part) ||
                                        !Randomizer::SettingsAvailable(g, part))) {
                g_prompt.error = "That seed code asks for options this version cannot do yet.";
                return;
            }
        }
        GenerateAndProceed(ctx, code->settingsVersion, code->settings, code->seed);
        return;
    }
    Randomizer::GameSettings decoded;
    if (!Randomizer::DecodeSettings(code->settingsVersion, code->settings, decoded)) {
        g_prompt.error = "That seed code was made by a newer version of the port.";
        return;
    }
    if (!Randomizer::SettingsAvailable(game, decoded)) {
        g_prompt.error = "That seed code asks for options this version cannot do for this game yet.";
        return;
    }
    GenerateAndProceed(ctx, code->settingsVersion, code->settings, code->seed);
}

void Cancel(UIContext& ctx) {
    ctx.Cart()->Shell().AnswerRecordRequest(false);
    g_prompt.open = false;
}

} // namespace

const char* RandomizerCVar(int game, const char* setting) {
    static std::map<std::string, std::string> names;
    std::string key = std::string("gRandomizer.") + kGameKeys[game & 3] + "." + setting;
    return names.emplace(key, key).first->second.c_str();
}

uint8_t RunGamesForNewFile() {
    const uint8_t games = static_cast<uint8_t>(CVarGetInt(kCVarRunGames, 0x0F) & 0x0F);
    return games != 0 ? games : 0x0F;
}

uint16_t RandomizerBlockedMask(UIContext& ctx) {
    if (!ctx.saveData || ctx.saveData->Mode() != SaveMode::Randomizer) {
        return 0;
    }
    const Randomizer::Store& store = ctx.saveData->Records();
    uint16_t mask = 0;
    for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
        bool anyRecord = false;
        for (int g = 0; g < Randomizer::kGameCount; ++g) anyRecord = anyRecord || store.Find(file, g) != nullptr;
        uint8_t games = FileRunGames(store, file);
        if (!anyRecord) {
            games = RunGamesForNewFile(); // a new run, as the menu would make it
        } else if (games == 0) {
            continue; // records from before runs: every game on its own
        }
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            if (!(games & (1u << g))) mask = static_cast<uint16_t>(mask | (1u << (file * 4 + g)));
        }
    }
    return mask;
}

Randomizer::GameSettings SettingsForNewFile(int game) {
    Randomizer::GameSettings s;
    s.levels = static_cast<Randomizer::LevelShuffle>(CVarGetInt(RandomizerCVar(game, "LevelShuffle"), 0) & 3);
    s.matchThemes = CVarGetBool(RandomizerCVar(game, "MatchThemes"), false);
    s.enemies = static_cast<Randomizer::EnemyShuffle>(CVarGetInt(RandomizerCVar(game, "EnemyShuffle"), 0) % 3);
    s.waterEnemiesAnywhere = CVarGetBool(RandomizerCVar(game, "WaterEnemiesAnywhere"), false);
    s.randomCharacter = CVarGetBool(RandomizerCVar(game, "RandomCharacter"), false);
    // Only what this build can do for this game goes into a seed; the menu
    // greys out the rest, and a value left in settings.ini is not trusted.
    if (!Randomizer::LevelShuffleAvailable(static_cast<uint8_t>(game), s.levels)) {
        s.levels = Randomizer::LevelShuffle::Off;
    }
    if (s.levels != Randomizer::LevelShuffle::OtherGames) {
        s.matchThemes = false; // themes are for levels from other games
    }
    {
        Randomizer::GameSettings probe;
        probe.enemies = s.enemies;
        if (!Randomizer::SettingsAvailable(static_cast<uint8_t>(game), probe)) {
            s.enemies = Randomizer::EnemyShuffle::Off;
        }
    }
    if (s.enemies == Randomizer::EnemyShuffle::Off) {
        s.waterEnemiesAnywhere = false;
    }
    s.randomCharacter = false;                     // R4
    if (game == 1) {
        s.lostLevelsWorlds =
            static_cast<Randomizer::LostLevelsWorlds>(CVarGetInt(RandomizerCVar(game, "Worlds"), 0) % 3);
    }
    // NES brick bounce changes which bricks a small player can break through
    // from below, so it is part of what a seed means.
    if ((game == 0 && CVarGetBool(kCVarSmb1NesBrickBounce, false)) ||
        (game == 1 && CVarGetBool(kCVarSmbllNesBrickBounce, false))) {
        s.logicEnhancements |= 0x01;
    }
    return s;
}

// The running save file, outside Normal mode and the attract demos.
static std::optional<int> RunningFile(UIContext& ctx) {
    if (!ctx.saveData || !ctx.bus || ctx.saveData->Mode() == SaveMode::Normal) {
        return std::nullopt;
    }
    if (ctx.bus->Read8(0x701FF2) != 0) { // SRAM_SMAS_Global_RunningDemoFlag
        return std::nullopt;
    }
    return ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
}

bool ChecksActive(UIContext& ctx, int game) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file) {
        return false;
    }
    return ctx.saveData->Mode() == SaveMode::Archipelago || ctx.saveData->Records().Find(*file, game) != nullptr;
}

bool EnhancedSaveForced(UIContext& ctx) {
    return ctx.saveData != nullptr && ctx.saveData->Mode() == SaveMode::Archipelago;
}

bool RandomizedRun(UIContext& ctx, int game) {
    return ChecksActive(ctx, game); // the same files: Archipelago's, or a Randomizer record's
}

bool ArchipelagoActive(UIContext& ctx) {
    return RunningFile(ctx) && ctx.saveData->Mode() == SaveMode::Archipelago;
}

Randomizer::ItemClassLookup ItemClasses(UIContext& ctx) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file || ctx.saveData->Mode() != SaveMode::Archipelago) {
        return {};
    }
    const Randomizer::Store* store = &ctx.saveData->Records();
    const bool preview = CVarGetBool(kCVarArchipelagoPreviewClasses, false);
    return [store, f = *file, preview](uint32_t id) {
        if (store->IsChecked(f, id)) {
            return Randomizer::ItemClass::None;
        }
        const Randomizer::ItemClass c = store->LocationClass(f, id);
        if (c != Randomizer::ItemClass::None || !preview) {
            return c;
        }
        uint32_t h = id * 0x9E3779B1u;
        h ^= h >> 15;
        return static_cast<Randomizer::ItemClass>(1 + h % 3);
    };
}

const Randomizer::Record* ActiveRecord(UIContext& ctx, int game) {
    if (!ctx.saveData || !ctx.bus || ctx.saveData->Mode() != SaveMode::Randomizer) {
        return nullptr;
    }
    // SRAM_SMAS_Global_RunningDemoFlag: the attract demos play their own
    // canned inputs on the vanilla levels.
    if (ctx.bus->Read8(0x701FF2) != 0) {
        return nullptr;
    }
    const int file = ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
    return ctx.saveData->Records().Find(file, game);
}

std::vector<uint16_t> ActiveLevelMap(UIContext& ctx, int game) {
    const Randomizer::Record* record = ActiveRecord(ctx, game);
    return record ? record->levelMap : std::vector<uint16_t>{};
}

bool CanSwitchArchipelagoSlot(UIContext& ctx) {
    // RAM_SMAS_Global_CurrentGameX2: 0 while the shell runs.
    return ctx.saveData != nullptr && ctx.bus != nullptr && ctx.Cart() != nullptr && ctx.bus->Read8(0x7FFF00) == 0;
}

bool SwitchArchipelagoSlot(UIContext& ctx, const std::string& slot) {
    if (!CanSwitchArchipelagoSlot(ctx)) {
        return false;
    }
    const bool reload = ctx.saveData->Mode() == SaveMode::Archipelago && slot != ctx.saveData->ArchipelagoSlot();
    ctx.saveData->SwitchArchipelagoSlot(*ctx.bus, slot);
    CVarSetString(kCVarArchipelagoSlot, slot);
    if (reload) {
        ctx.Cart()->Shell().OnSaveModeSwitched(); // the new set's files, as after an L/R switch
    }
    return true;
}

void ServiceShellRequests(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart || !ctx.saveData) {
        return;
    }
    Games::SMAS::Boot& shell = cart->Shell();

    // The frame's checks (Randomizer/Checks.h), into the running file. The
    // games only report with Options::reportChecks, which ChecksActive set.
    const std::vector<uint32_t> checks[Randomizer::kGameCount] = {
        cart->Smb1().TakeChecks(), cart->Smbll().TakeChecks(), cart->Smb2u().TakeChecks(), cart->Smb3().TakeChecks()};
    if (const std::optional<int> file = RunningFile(ctx)) {
        for (const auto& list : checks) {
            for (uint32_t id : list) {
                if (Randomizer::IsLocation(id)) {
                    ctx.saveData->Records().MarkChecked(*file, id);
                }
            }
        }
    }

    if (const int step = shell.TakeSaveModeStep(); step != 0) {
        const SaveMode next = Games::SMAS::StepSaveMode(ctx.saveData->Mode(), step);
        ctx.saveData->SwitchMode(*ctx.bus, next);
        CVarSetInt(kCVarSaveMode, static_cast<int32_t>(next));
        shell.OnSaveModeSwitched();
    }

    if (const std::optional<uint8_t> erased = shell.TakeErasedChunk()) {
        const int file = *erased >> 2;
        if (FileRunGames(ctx.saveData->Records(), file) != 0) {
            // A run's games were generated together: erasing one ends the run.
            for (int g = 0; g < Randomizer::kGameCount; ++g) ctx.saveData->Records().Erase(file, g);
        } else {
            ctx.saveData->Records().Erase(file, *erased & 3);
        }
    }
    if (const std::optional<uint8_t> blocked = shell.TakeBlockedChunk()) {
        g_locked = {true, *blocked, FileRunGames(ctx.saveData->Records(), *blocked >> 2)};
    }

    const std::optional<uint8_t> pending = shell.PendingRecordRequest();
    if (!pending) {
        g_prompt.open = false;
        return;
    }
    if (!g_prompt.open || g_prompt.chunk != *pending) {
        g_prompt = Prompt{};
        g_prompt.open = true;
        g_prompt.chunk = *pending;
        g_prompt.openedAtFrame = ctx.stats.totalGameFrames;
        return; // the Start that asked is still this frame's press
    }
    if (ctx.stats.totalGameFrames <= g_prompt.openedAtFrame) {
        return;
    }
    const uint16_t pressed = static_cast<uint16_t>(shell.PressedP1() | shell.PressedP2());
    if (pressed & (Soup::Input::kA | Soup::Input::kStart)) {
        AcceptRandomSeed(ctx);
    } else if (pressed & Soup::Input::kB) {
        Cancel(ctx);
    }
}

void DrawLockedNotice() {
    constexpr const char* kTitle = "File locked";
    if (!g_locked.open) {
        return;
    }
    if (!ImGui::IsPopupOpen(kTitle)) {
        ImGui::OpenPopup(kTitle);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const int file = g_locked.chunk >> 2;
    const int game = g_locked.chunk & 3;
    std::string games;
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        const uint8_t in = g_locked.runGames != 0 ? g_locked.runGames : RunGamesForNewFile();
        if (in & (1u << g)) games += std::string(games.empty() ? "" : ", ") + kGameNames[g];
    }
    ImGui::Text("%s, file %c", kGameNames[game], 'A' + file);
    ImGui::Spacing();
    if (g_locked.runGames != 0) {
        ImGui::TextUnformatted("This file slot is locked: a randomized run that does not include");
        ImGui::Text("%s is using it.", kGameNames[game]);
        ImGui::Spacing();
        ImGui::Text("The run plays: %s.", games.c_str());
        ImGui::TextUnformatted("Pick another file for this game, or erase the run's file to free the slot.");
    } else {
        ImGui::Text("The Randomizer menu's run leaves out %s,", kGameNames[game]);
        ImGui::TextUnformatted("so a new randomized file cannot start with it.");
        ImGui::Spacing();
        ImGui::Text("New runs play: %s.", games.c_str());
        ImGui::TextUnformatted("Add the game under Randomizer > Games in the run to start it here.");
    }
    ImGui::Spacing();
    if (ImGui::Button("OK", ImVec2(120.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        g_locked.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawRandomizerPrompt(UIContext& ctx) {
    constexpr const char* kTitle = "New randomized game";
    DrawLockedNotice();
    if (!g_prompt.open || !ctx.Cart() || !ctx.saveData) {
        return;
    }
    if (!ImGui::IsPopupOpen(kTitle)) {
        ImGui::OpenPopup(kTitle);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const int file = g_prompt.chunk >> 2;
    const int game = g_prompt.chunk & 3;
    ImGui::Text("%s, file %c", kGameNames[game], 'A' + file);
    ImGui::Spacing();
    ImGui::TextUnformatted("This file has no seed yet. Its seed and settings are fixed now,");
    ImGui::TextUnformatted("and later changes to the Randomizer menu will not affect it.");
    ImGui::Spacing();
    // The run the menu makes: every game in it is generated now.
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (RunGamesForNewFile() & (1u << g)) {
            ImGui::Text("%s: %s", kGameNames[g], Randomizer::DescribeSettings(SettingsForNewFile(g), static_cast<uint8_t>(g)).c_str());
        }
    }
    if (Randomizer::Levels(static_cast<uint8_t>(game)).empty()) {
        ImGui::TextDisabled("No shuffle is built for this game yet: its seeds play the normal layout for now.");
    }
    ImGui::Separator();

    if (ImGui::Button("Random seed  (A)")) {
        AcceptRandomSeed(ctx);
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Or enter a seed code (its settings come with it):");
    ImGui::SetNextItemWidth(360.0f);
    const bool enter = ImGui::InputText("##seedcode", g_prompt.code, sizeof(g_prompt.code),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Use seed code") || enter) {
        AcceptSeedCode(ctx);
    }
    if (!g_prompt.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", g_prompt.error.c_str());
    }
    ImGui::Separator();
    if (ImGui::Button("Back  (B)")) {
        Cancel(ctx);
    }
    if (!g_prompt.open) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawFrameOverlay(UIContext& ctx, uint32_t* framebuffer) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart || !ctx.saveData || !ctx.findAsset || ctx.syntheticPatternActive || ctx.ActiveGame() != GameID::None) {
        return;
    }
    Games::SMAS::Boot& shell = cart->Shell();
    if (!shell.GameSelectOverlayVisible()) {
        return;
    }
    const std::vector<uint8_t>* tiles = ctx.findAsset("SMB1_GFX_FG_SMB1_GlobalTiles");
    if (!tiles) {
        return;
    }
    Games::SMAS::DrawSaveModeOverlay(framebuffer, *tiles, ctx.saveData->Mode(), shell.SaveModeSwitchAvailable());
}

} // namespace UI
