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

void GenerateAndProceed(UIContext& ctx, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed) {
    const int file = g_prompt.chunk >> 2;
    const uint8_t game = static_cast<uint8_t>(g_prompt.chunk & 3);
    ctx.saveData->Records().Put(file, Randomizer::Generate(game, settingsVersion, settings, seed));
    ctx.Cart()->Shell().AnswerRecordRequest(true);
    g_prompt.open = false;
}

void AcceptRandomSeed(UIContext& ctx) {
    const Randomizer::GameSettings settings = SettingsForNewFile(g_prompt.chunk & 3);
    GenerateAndProceed(ctx, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(settings), Randomizer::RandomSeed());
}

void AcceptSeedCode(UIContext& ctx) {
    const std::optional<Randomizer::SeedCode> code = Randomizer::ParseSeedCode(g_prompt.code);
    if (!code) {
        g_prompt.error = "That is not a seed code (a letter may be mistyped).";
        return;
    }
    Randomizer::GameSettings decoded;
    if (!Randomizer::DecodeSettings(code->settingsVersion, code->settings, decoded)) {
        g_prompt.error = "That seed code was made by a newer version of the port.";
        return;
    }
    if (!Randomizer::SettingsAvailable(static_cast<uint8_t>(g_prompt.chunk & 3), decoded)) {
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
    s.matchThemes = false;                         // R4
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
        ctx.saveData->Records().Erase(*erased >> 2, *erased & 3);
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

void DrawRandomizerPrompt(UIContext& ctx) {
    constexpr const char* kTitle = "New randomized game";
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
    ImGui::Text("Settings: %s", Randomizer::DescribeSettings(SettingsForNewFile(game), static_cast<uint8_t>(game)).c_str());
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
