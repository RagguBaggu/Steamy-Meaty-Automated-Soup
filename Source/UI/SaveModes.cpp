#include "UI/SaveModes.h"

#include <imgui.h>

#include <algorithm>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "Core/Bus.h"
#include "Core/Input.h"
#include "Games/SMAS/ArchipelagoItems.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMAS/SaveModeOverlay.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Generator.h"
#include "Randomizer/Seeds.h"
#include "Randomizer/Inventory.h"
#include "UI/CVar.h"
#include "UI/GameOptions.h"
#include "UI/Menu.h"
#include "UI/PauseCarousel.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace UI {

namespace {

using Games::SMAS::SaveMode;

const char* const kGameNames[Randomizer::kGameCount] = {"Super Mario Bros.", "The Lost Levels",
                                                        "Super Mario Bros. 2", "Super Mario Bros. 3"};

// --- The no-seed notice -------------------------------------------------------

// A Randomizer-mode start on a file with no seed for its game: the shell
// waits (Boot::PendingRecordRequest) while this says where seeds are made.
struct Prompt {
    bool open = false;
    uint8_t chunk = 0;           // file * 4 + game
    uint64_t openedAtFrame = 0;  // pad answers count from the frame after
};
Prompt g_prompt;

// --- Archipelago mode's stopped start ------------------------------------------

std::string g_roomSeed; // SetArchipelagoRoomSeed

struct ArchipelagoPrompt {
    bool open = false;
    uint8_t chunk = 0;
    uint64_t openedAtFrame = 0; // pad answers count from the frame after
    bool back = false;
    int startOverHeld = 0;
};
ArchipelagoPrompt g_apPrompt;

std::optional<SeedPanelTarget> g_panelTarget;

// The chunk's SRAM world byte: bit 7 set while the file is NEW.
constexpr uint16_t kSaveChunkOffsets[Randomizer::kGameCount] = {0x0000, 0x0009, 0x0011, 0x001A};
bool FileHasProgress(UIContext& ctx, int file, int game) {
    const uint32_t chunk = 0x700010 + static_cast<uint32_t>(file) * 0x120 + kSaveChunkOffsets[game];
    return (ctx.bus->Read8(chunk) & 0x80) == 0;
}

// Back to the file window; with `toPanel`, the Randomizer menu opens on the
// seed panel with this file and game picked.
void CloseNotice(UIContext& ctx, bool toPanel) {
    if (toPanel) {
        g_panelTarget = SeedPanelTarget{g_prompt.chunk >> 2, g_prompt.chunk & 3};
        Menu::Get().OpenAt("Randomizer", "Seeds");
    }
    ctx.Cart()->Shell().AnswerRecordRequest(false);
    g_prompt.open = false;
}

// The records changed: the shell's copy of which files have seeds, and game
// select's tables that show them.
void RefreshShell(UIContext& ctx) {
    ApplyGameOptions(ctx);
    ctx.Cart()->Shell().RefreshSaveTables();
}

// Erases `file`'s seeds for `games` (bit n: game n): the records, and each
// game's file on the slot unless `except` (the one the erase menu already
// did).
void EraseSeeds(UIContext& ctx, int file, uint8_t games, int except = -1) {
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (!(games & (1u << g))) continue;
        ctx.saveData->Records().Erase(file, g);
        if (g != except) ctx.Cart()->Shell().EraseChunk(file * 4 + g);
    }
}

} // namespace

std::optional<SeedPanelTarget> TakeSeedPanelTarget() {
    return std::exchange(g_panelTarget, std::nullopt);
}

SlotCheck CheckSeedSlot(UIContext& ctx, const SeedRequest& request) {
    SlotCheck check;
    if (!ctx.saveData || !ctx.bus || !ctx.Cart() || ctx.saveData->Mode() != SaveMode::Randomizer) {
        check.reason = "Seeds are made for Randomizer mode's files: switch to it on game select (L or R).";
        return check;
    }
    if (ctx.bus->Read8(0x7FFF00) != 0) { // RAM_SMAS_Global_CurrentGameX2: a game is running
        check.reason = "Return to the SMAS title or game select first.";
        return check;
    }
    if (request.games == 0) {
        check.reason = "Pick a game.";
        return check;
    }
    check.allowed = true;
    const int file = request.file & 3;
    uint8_t played = 0;
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (FileHasProgress(ctx, file, g)) played = static_cast<uint8_t>(played | (1u << g));
    }
    const Randomizer::SlotPlan plan =
        Randomizer::PlanSeed(ctx.saveData->Records(), file, request.games, request.multi, played);
    check.multiExists = plan.multiExists;
    check.overwrites = plan.overwrites;
    check.alsoErases = plan.alsoErases;
    if (check.multiExists) {
        check.reason = std::string("File ") + static_cast<char>('A' + file) +
                       " already has a multi-game seed. Erase the file of one of its games on game select to remove "
                       "it; then this slot can take another.";
        return check;
    }
    if (check.overwrites != 0) {
        std::string names;
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            if ((check.overwrites | check.alsoErases) & (1u << g)) names += std::string(names.empty() ? "" : ", ") + kGameNames[g];
        }
        check.reason = std::string("File ") + static_cast<char>('A' + file) + " already has " + names +
                       ". Generating here erases " + (check.alsoErases ? "them" : "it") +
                       ": the saved progress and the seed are lost.";
    }
    return check;
}

std::vector<uint8_t> RequestSettings(const SeedRequest& request) {
    if (request.codeSettings) {
        return request.codeSettings->second;
    }
    // NES brick bounce changes which bricks a small player can break through
    // from below, so it is part of what a seed means.
    const uint8_t brickBounce = static_cast<uint8_t>((CVarGetBool(kCVarSmb1NesBrickBounce, false) ? 0x01 : 0x00) |
                                                     (CVarGetBool(kCVarSmbllNesBrickBounce, false) ? 0x02 : 0x00));
    return Randomizer::SeedSettings(request.games, request.multi, request.options, brickBounce, request.chestShare,
                                    request.countedBox);
}

bool GenerateSeed(UIContext& ctx, const SeedRequest& request, std::string& error) {
    const SlotCheck check = CheckSeedSlot(ctx, request);
    if (!check.allowed || check.multiExists) {
        error = check.reason;
        return false;
    }
    uint8_t version = Randomizer::kRunSettingsVersion;
    std::vector<uint8_t> settings = RequestSettings(request);
    if (request.codeSettings) version = request.codeSettings->first;
    // A seed code from before runs names no games: it is this game's alone.
    if (version != Randomizer::kRunSettingsVersion) {
        Randomizer::GameSettings decoded;
        if (!Randomizer::DecodeSettings(version, settings, decoded)) {
            error = "That seed code was made by a newer version of the port.";
            return false;
        }
        Randomizer::GameSettings each[Randomizer::kGameCount];
        for (auto& e : each) e = decoded;
        settings = Randomizer::EncodeRunSettings(request.games, each);
        version = Randomizer::kRunSettingsVersion;
    }
    const uint8_t games = Randomizer::RunGames(version, settings);
    if (games == 0) {
        error = "That seed code was made by a newer version of the port.";
        return false;
    }
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        Randomizer::GameSettings part;
        if ((games & (1u << g)) &&
            (!Randomizer::DecodeSettingsForGame(version, settings, g, part) || !Randomizer::SettingsAvailable(g, part))) {
            error = std::string("This version cannot do those options for ") + kGameNames[g] + " yet.";
            return false;
        }
    }
    const int file = request.file & 3;
    EraseSeeds(ctx, file, static_cast<uint8_t>(check.overwrites | check.alsoErases));
    const uint64_t seed = request.seed ? *request.seed : Randomizer::RandomSeed();
    for (const Randomizer::Record& r : Randomizer::GenerateRun(settings, seed)) {
        ctx.saveData->Records().Put(file, r);
    }
    RefreshShell(ctx);
    return true;
}

// A content pack's test level (Cartridge::Testing, docs/EDITOR_PLAN.md §2
// item 5) is no file's: the randomizer never considers pack levels, so while
// one plays no record applies, no check is taken and nothing reaches
// Archipelago.
static bool TestingPackLevel(UIContext& ctx) {
    return ctx.Cart() != nullptr && ctx.Cart()->Testing();
}

// The running save file, in the modes with records and outside the attract
// demos and test levels.
static std::optional<int> RunningFile(UIContext& ctx) {
    if (!ctx.saveData || !ctx.bus || !Games::SMAS::ModeHasRecords(ctx.saveData->Mode()) || TestingPackLevel(ctx)) {
        return std::nullopt;
    }
    if (ctx.bus->Read8(0x701FF2) != 0) { // SRAM_SMAS_Global_RunningDemoFlag
        return std::nullopt;
    }
    return ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
}

std::optional<int> RunningSaveFile(UIContext& ctx) {
    return RunningFile(ctx);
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

std::optional<int> InventoryFile(UIContext& ctx) {
    if (!ctx.saveData || !ctx.bus || TestingPackLevel(ctx) || ctx.bus->Read8(0x701FF2) != 0) { // (a demo)
        return std::nullopt;
    }
    return ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
}

bool PendingStar(UIContext& ctx, uint8_t game) {
    const std::optional<int> file = InventoryFile(ctx);
    return file && ctx.saveData->Records().InventoryCount(*file, Randomizer::InventoryPendingKind(game, Randomizer::kInventoryStarman)) > 0;
}

uint8_t PendingMushrooms(UIContext& ctx) {
    const std::optional<int> file = InventoryFile(ctx);
    if (!file) return 0;
    const uint16_t n = ctx.saveData->Records().InventoryCount(*file, Randomizer::InventoryPendingKind(2, Randomizer::kInventoryMushroom));
    return static_cast<uint8_t>(n > 255 ? 255 : n);
}

std::optional<bool> SeedCountedBox(UIContext& ctx) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file || ctx.saveData->Mode() != SaveMode::Randomizer) return std::nullopt;
    const Randomizer::Record* smb3 = ctx.saveData->Records().Find(*file, 3);
    if (smb3 == nullptr) return std::nullopt;
    // A multi-game seed always has it (the user, 2026-10-01): its other
    // games' items have nowhere else to go.
    if ((ctx.saveData->Records().MultiGames(*file) & 0x07) != 0) return true;
    Randomizer::GameSettings settings;
    return Randomizer::DecodeSettingsForGame(smb3->settingsVersion, smb3->settings, 3, settings) &&
           Randomizer::CountedBox(settings);
}

void CountedBoxCheckbox(const char* label, const char* tooltip) {
    static const char* s_askFor = nullptr; // the checkbox whose Off waits on the prompt
    constexpr const char* kTitle = "Turn off the Counted Item Box?";
    ImGui::PushID(label);
    bool on = CVarGetBool(kCVarSmb3CountedBox, false);
    if (ImGui::Checkbox(label, &on)) {
        if (on) {
            CVarSetBool(kCVarSmb3CountedBox, true);
        } else {
            s_askFor = label; // (stays on until Yes)
        }
    }
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) Tooltip(tooltip);
    if (s_askFor == label) {
        ImGui::OpenPopup(kTitle);
        s_askFor = nullptr;
    }
    if (ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(
            "SMB3's item box goes back to 28 single items. The next time each file reaches SMB3's map, its "
            "counts are put back into the box one item per slot, in this order, until the 28 slots are full:");
        ImGui::Spacing();
        ImGui::TextUnformatted("Warp Whistle, Hammer, P-Wing, Anchor, Jugem's Cloud, Music Box, Hammer Suit, "
                               "Tanooki Suit, Frog Suit, Starman, Super Leaf, Fire Flower, Super Mushroom.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Anything that does not fit is lost, and so is every other game's item in the box. "
                               "Files whose seed fixes the box are not changed.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button("Yes", ImVec2(120.0f, 0.0f))) {
            CVarSetBool(kCVarSmb3CountedBox, false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("No", ImVec2(120.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

bool CountedBoxOn(UIContext& ctx) {
    if (EnhancedSaveForced(ctx)) return true;
    // A seeded file keeps the box its seed was made with (the user,
    // 2026-10-01): switching it mid-run makes too many problems.
    if (const std::optional<bool> seeded = SeedCountedBox(ctx)) return *seeded;
    return CVarGetBool(kCVarSmb3CountedBox, false);
}

bool RandomizedRun(UIContext& ctx, int game) {
    return ChecksActive(ctx, game); // the same files: Archipelago's, or a Randomizer record's
}

std::optional<Randomizer::Unlocks> ActiveUnlocks(UIContext& ctx) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file || ctx.saveData->Mode() != SaveMode::Archipelago) {
        return std::nullopt;
    }
    return Randomizer::UnlocksFrom(ctx.saveData->Records().ArchipelagoItems(*file));
}

std::optional<Randomizer::AccessMode> ActiveAccessMode(UIContext& ctx) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file || ctx.saveData->Mode() != SaveMode::Archipelago) return std::nullopt;
    const std::optional<Randomizer::ArchipelagoLink>& link = ctx.saveData->Records().Archipelago(*file);
    if (!link) return std::nullopt;
    return static_cast<Randomizer::AccessMode>(link->access);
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
    return [store, f = *file](uint32_t id) {
        return store->IsChecked(f, id) ? Randomizer::ItemClass::None : store->LocationClass(f, id);
    };
}

// Randomizer mode's seeds, or Archipelago mode's run from slot_data.
static bool HasRecords(UIContext& ctx) {
    return ctx.saveData && ctx.bus && Games::SMAS::ModeHasRecords(ctx.saveData->Mode()) && !TestingPackLevel(ctx);
}

const Randomizer::Record* ActiveRecord(UIContext& ctx, int game) {
    if (!HasRecords(ctx)) {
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

CharacterOptions ActiveCharacters(UIContext& ctx, int game) {
    CharacterOptions out;
    const Randomizer::Record* record = ActiveRecord(ctx, game);
    if (!record) {
        return out;
    }
    const int file = ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
    out.profiles = true;
    const uint8_t g = static_cast<uint8_t>(game);
    for (Randomizer::Character c : Randomizer::CharactersOf(g)) {
        out.powerUps[Randomizer::CharacterIndex(c)] = ctx.saveData->Records().PowerUp(file, c);
    }
    out.slots = Randomizer::SlotCharacters(*record);
    out.slotGuests = Randomizer::SlotGuests(*record);
    for (int c = 0; c < Randomizer::kCharacterCount; ++c) {
        out.guestPowerUps[static_cast<size_t>(c)] = ctx.saveData->Records().PowerUp(file, static_cast<Randomizer::Character>(c));
    }
    // AP2 2c: the pick plays every slot -- natively when he is this game's,
    // else this game's Mario under him (a guest: ActiveGuestPlayer). SMB2's
    // select chooses for itself (ActiveSmb2Select), so it gets no slots.
    if (const std::optional<Randomizer::Character> pick = PickedCharacter(ctx, game)) {
        const uint8_t native = Randomizer::CharacterGame(*pick) == g ? Randomizer::CharacterIndex(*pick) : uint8_t{0};
        out.slots.assign(game == 2 ? 0 : Randomizer::Levels(g).size(), native);
        out.slotGuests.clear();
    }
    return out;
}

GuestPlayerOptions ActiveGuestPlayer(UIContext& ctx, int game) {
    GuestPlayerOptions out;
    if (!HasRecords(ctx) || ctx.bus->Read8(0x701FF2) != 0) {
        return out; // (SRAM_SMAS_Global_RunningDemoFlag: the attract demos are the games' own)
    }
    const int file = ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
    // AP2 2c: the pick, when he is another game's.
    if (const std::optional<Randomizer::Character> pick = PickedCharacter(ctx, game)) {
        if (Randomizer::CharacterGame(*pick) != game) {
            out.character = static_cast<int8_t>(*pick);
            out.powerUp = ctx.saveData->Records().PowerUp(file, *pick);
        }
        return out;
    }
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        const Randomizer::Record* record = ctx.saveData->Records().Find(file, g);
        if (!record || !record->DecodedSettings() || record->DecodedSettings()->playAs == 0) continue;
        if (const std::optional<Randomizer::Character> c = Randomizer::GuestPlayer(*record, static_cast<uint8_t>(game))) {
            out.character = static_cast<int8_t>(*c);
            out.powerUp = ctx.saveData->Records().PowerUp(file, *c);
        }
        break;
    }
    return out;
}

int8_t ActivePlayAs(UIContext& ctx) {
    if (!HasRecords(ctx) || ctx.bus->Read8(0x701FF2) != 0) {
        return -1;
    }
    const int file = ctx.bus->Read8(0x70000E) & 0x03; // SRAM_SMAS_Global_CurrentSaveFile
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        const Randomizer::Record* record = ctx.saveData->Records().Find(file, g);
        const std::optional<Randomizer::GameSettings> settings = record ? record->DecodedSettings() : std::nullopt;
        if (settings && settings->playAs != 0 && settings->playAs <= Randomizer::kCharacterCount) {
            return static_cast<int8_t>(settings->playAs - 1);
        }
    }
    return -1;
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

// --- AP2 2c: the character picker -------------------------------------------------

namespace {

Randomizer::CharacterPicker g_picker{std::random_device{}()};
uint16_t g_pickerPad = 0; // both pads last frame, for L and R's presses

struct PickerFile {
    int file = 0;
    Randomizer::ArchipelagoLink link;
    Randomizer::CharacterPicker::File f;
};
std::optional<PickerFile> ActivePicker(UIContext& ctx) {
    const std::optional<int> file = RunningFile(ctx);
    if (!file || ctx.saveData->Mode() != SaveMode::Archipelago) return std::nullopt;
    const std::optional<Randomizer::ArchipelagoLink>& link = ctx.saveData->Records().Archipelago(*file);
    if (!link || link->characterItems == 0) return std::nullopt;
    return PickerFile{*file, *link,
                      {link->characterItems, link->playingAs, Randomizer::UnlocksFrom(ctx.saveData->Records().ArchipelagoItems(*file))}};
}

} // namespace

void ServiceCharacterPicker(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart) return;
    const std::optional<uint8_t> intro = cart->TakeLevelIntro(); // taken every frame, so none goes stale
    const uint16_t pad = ctx.input ? static_cast<uint16_t>(ctx.input->ControllerState(0) | ctx.input->ControllerState(1)) : 0;
    const uint16_t pressed = static_cast<uint16_t>(pad & ~g_pickerPad);
    g_pickerPad = pad;
    const std::optional<PickerFile> p = ActivePicker(ctx);
    if (!p) {
        g_picker = Randomizer::CharacterPicker{std::random_device{}()};
        return;
    }
    const int step = (pressed & Soup::Input::kR) ? 1 : (pressed & Soup::Input::kL) ? -1 : 0;
    int8_t cursor = -1;
    if (intro == 2) {
        cursor = static_cast<int8_t>(
            Games::SMB2U::Game::CharacterGfxSet(ctx.bus->Read8(0x7E0000u | Games::SMB2U::Ram::Player_CharacterGFXSet) & 0x03));
    }
    if (const std::optional<int8_t> keep = g_picker.Frame(p->f, intro, step, cursor, ctx.stats.totalGameFrames)) {
        Randomizer::ArchipelagoLink link = p->link;
        link.playingAs = *keep;
        ctx.saveData->Records().SetArchipelago(p->file, link);
    }
}

std::optional<Randomizer::Character> PickedCharacter(UIContext& ctx, int game) {
    const std::optional<PickerFile> p = ActivePicker(ctx);
    if (!p || game < 0 || game >= Randomizer::kGameCount) return std::nullopt;
    return static_cast<Randomizer::Character>(g_picker.Picked(p->f, static_cast<uint8_t>(game)));
}

std::optional<Randomizer::Character> PickForDetour(UIContext& ctx, int game) {
    const std::optional<PickerFile> p = ActivePicker(ctx);
    if (!p || game < 0 || game >= Randomizer::kGameCount) return std::nullopt;
    return static_cast<Randomizer::Character>(g_picker.ForDetour(p->f, static_cast<uint8_t>(game), ctx.stats.totalGameFrames));
}

std::optional<Randomizer::Character> PickerShowing(UIContext& ctx) {
    const std::optional<uint8_t> game = g_picker.IntroGame();
    if (!game) return std::nullopt;
    return PickedCharacter(ctx, *game);
}

Smb2SelectControl ActiveSmb2Select(UIContext& ctx) {
    Smb2SelectControl out;
    const std::optional<PickerFile> p = ActivePicker(ctx);
    if (!p) return out;
    out.selectable = Randomizer::CharacterPicker::Smb2Selectable(p->f);
    out.wanted = g_picker.Smb2Wanted();
    return out;
}

void ServiceShellRequests(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart || !ctx.saveData) {
        return;
    }
    ServiceCharacterPicker(ctx); // AP2 2c, once a game frame
    ServicePauseCarousel(ctx);   // and the pause item carousel (UI/PauseCarousel.h)
    Games::SMAS::Boot& shell = cart->Shell();

    // The frame's checks (Randomizer/Checks.h), into the running file. The
    // games only report with Options::reportChecks, which ChecksActive set.
    // (Cartridge::TakeChecks: every game's, a dropped module's included.)
    const std::vector<uint32_t> checks = cart->TakeChecks();
    if (const std::optional<int> file = RunningFile(ctx)) {
        for (uint32_t id : checks) {
            if (Randomizer::IsLocation(id)) {
                ctx.saveData->Records().MarkChecked(*file, id);
            }
        }
    }

    // Archipelago's items that act once (Games/SMAS/ArchipelagoItems.h): the
    // running file's, offline too -- they are in the file.
    if (const std::optional<int> file = RunningFile(ctx); file && ctx.saveData->Mode() == SaveMode::Archipelago) {
        Games::SMAS::ApplyArchipelagoItems(*cart, ctx.saveData->Records(), *file);
    }

    if (const int step = shell.TakeSaveModeStep(); step != 0) {
        const SaveMode next = Games::SMAS::StepSaveMode(ctx.saveData->Mode(), step, ctx.pack != nullptr);
        ctx.saveData->SwitchMode(*ctx.bus, next);
        CVarSetInt(kCVarSaveMode, static_cast<int32_t>(next));
        shell.OnSaveModeSwitched();
    }

    // Who plays a level from another game, and his power-up (R4 unit 6, plan
    // §6): the running file's slot character and his profile; back into the
    // profile as the detour ends.
    cart->SetForeignPlayerSource([&ctx](uint8_t hostGame, uint16_t slot, uint8_t guestGame) {
        Games::ForeignPlayer player;
        const std::optional<int> file = RunningFile(ctx);
        const Randomizer::Record* record = file ? ctx.saveData->Records().Find(*file, hostGame) : nullptr;
        if (!record) return player;
        // AP2 2c: the pick -- the content's game's own character, or its Mario
        // under another game's.
        if (const std::optional<Randomizer::Character> pick = PickForDetour(ctx, guestGame)) {
            const bool native = Randomizer::CharacterGame(*pick) == guestGame;
            const Randomizer::Character c = native ? *pick : Randomizer::CharacterAt(guestGame, 0);
            player.character = Randomizer::CharacterIndex(c);
            player.powerUp = ctx.saveData->Records().PowerUp(*file, c);
            if (!native) player.guest = static_cast<int8_t>(*pick);
            return player;
        }
        const Randomizer::Character c = Randomizer::SlotCharacter(*record, slot, guestGame);
        player.character = Randomizer::CharacterIndex(c);
        player.powerUp = ctx.saveData->Records().PowerUp(*file, c);
        // Every game's cast (R6.4): another game's pick plays over him.
        if (const std::optional<Randomizer::Character> guest = Randomizer::SlotGuest(*record, slot, guestGame)) {
            player.guest = static_cast<int8_t>(*guest);
        }
        return player;
    });
    // The counted item box's changes (an item used, one a chest put in).
    for (const auto& [kind, delta] : cart->TakeInventoryChanges()) {
        if (const std::optional<int> file = InventoryFile(ctx)) ctx.saveData->Records().AddInventory(*file, kind, delta);
    }
    for (uint16_t kind : cart->TakeInventoryUses()) { // another game's item used from the box
        if (const std::optional<int> file = InventoryFile(ctx)) Randomizer::ApplyInventoryUse(ctx.saveData->Records(), *file, kind);
    }
    for (uint16_t kind : cart->TakeStartEffectsUsed()) { // and a game took its waiting Starman
        if (const std::optional<int> file = InventoryFile(ctx)) ctx.saveData->Records().AddInventory(*file, kind, -1);
    }
    for (const auto& back : cart->TakeProfileReports()) {
        if (const std::optional<int> file = RunningFile(ctx)) {
            ctx.saveData->Records().SetPowerUp(*file, Randomizer::CharacterAt(back.game, back.player.character),
                                               back.player.powerUp);
        }
    }

    if (const std::optional<uint8_t> erased = shell.TakeErasedChunk()) {
        // A multi-game seed's games were generated together: erasing one
        // erases them all, files and seeds. A single-game seed goes alone.
        const int file = *erased >> 2, game = *erased & 3;
        const uint8_t games = Randomizer::ErasedWith(ctx.saveData->Records(), file, game);
        // The counted item box's kinds of those games go with them, in any
        // mode (docs/ITEM_BOX_PLAN.md): a new game there starts with none.
        for (uint16_t kind : Randomizer::InventoryKinds()) {
            if (games & (1u << Randomizer::InventoryKindGame(kind))) ctx.saveData->Records().SetInventoryCount(file, kind, 0);
        }
        EraseSeeds(ctx, file, games, game);
        RefreshShell(ctx);
    }

    const std::optional<uint8_t> pending = shell.PendingRecordRequest();
    if (!pending) {
        g_prompt.open = false;
        g_apPrompt.open = false;
        return;
    }
    // Archipelago mode: a file of another multiworld. UI/Archipelago.cpp
    // explains it; the pad is read here, once a game frame.
    if (ctx.saveData->Mode() == SaveMode::Archipelago) {
        g_prompt.open = false;
        if (!g_apPrompt.open || g_apPrompt.chunk != *pending) {
            g_apPrompt = ArchipelagoPrompt{};
            g_apPrompt.open = true;
            g_apPrompt.chunk = *pending;
            g_apPrompt.openedAtFrame = ctx.stats.totalGameFrames;
            return; // the Start that asked is still this frame's press
        }
        if (ctx.stats.totalGameFrames <= g_apPrompt.openedAtFrame) {
            return;
        }
        const uint16_t pressed = static_cast<uint16_t>(shell.PressedP1() | shell.PressedP2());
        const uint16_t held = static_cast<uint16_t>(shell.HeldP1() | shell.HeldP2());
        g_apPrompt.back = g_apPrompt.back || (pressed & Soup::Input::kB) != 0;
        g_apPrompt.startOverHeld = (held & Soup::Input::kY) ? g_apPrompt.startOverHeld + 1 : 0;
        return;
    }
    g_apPrompt.open = false;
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
        CloseNotice(ctx, true);
    } else if (pressed & Soup::Input::kB) {
        CloseNotice(ctx, false);
    }
}

void SetArchipelagoRoomSeed(const std::string& seed) {
    g_roomSeed = seed;
}

const std::string& ArchipelagoRoomSeed() {
    return g_roomSeed;
}

std::optional<ArchipelagoStartRequest> PendingArchipelagoStart(UIContext& ctx) {
    if (!g_apPrompt.open || !ctx.Cart() || !ctx.saveData || ctx.saveData->Mode() != SaveMode::Archipelago) {
        return std::nullopt;
    }
    ArchipelagoStartRequest request;
    request.file = g_apPrompt.chunk >> 2;
    request.game = g_apPrompt.chunk & 3;
    request.back = g_apPrompt.back;
    request.startOverHeld = g_apPrompt.startOverHeld;
    return request;
}

void AnswerArchipelagoStart(UIContext& ctx, bool proceed) {
    if (!g_apPrompt.open || !ctx.Cart()) {
        return;
    }
    ctx.Cart()->Shell().AnswerRecordRequest(proceed);
    g_apPrompt.open = false;
}

bool TieArchipelagoFile(UIContext& ctx, int file, const Randomizer::ArchipelagoLink& link,
                        const std::vector<Randomizer::Record>& records) {
    if (!CanSwitchArchipelagoSlot(ctx) || ctx.saveData->Mode() != SaveMode::Archipelago || file < 0 ||
        file >= Randomizer::Store::kFileCount || records.empty()) {
        return false;
    }
    Randomizer::Store& store = ctx.saveData->Records();
    store.SetArchipelago(file, link);
    for (const Randomizer::Record& r : records) {
        if (!store.Find(file, r.game)) store.Put(file, r);
    }
    RefreshShell(ctx);
    return true;
}

bool StartArchipelagoFileOver(UIContext& ctx, int file, const Randomizer::ArchipelagoLink& link,
                              const std::vector<Randomizer::Record>& records) {
    if (!CanSwitchArchipelagoSlot(ctx) || ctx.saveData->Mode() != SaveMode::Archipelago || file < 0 ||
        file >= Randomizer::Store::kFileCount || records.empty()) {
        return false;
    }
    ctx.saveData->Records().ClearFile(file);
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        ctx.Cart()->Shell().EraseChunk(file * 4 + g); // as the erase menu's YES: back to NEW
    }
    return TieArchipelagoFile(ctx, file, link, records);
}

void DrawRandomizerPrompt(UIContext& ctx) {
    constexpr const char* kTitle = "No seed on this file";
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
    ImGui::TextUnformatted("A Randomizer file needs a seed before it can start.");
    ImGui::TextUnformatted("Make one in the Randomizer menu: pick the games and their options,");
    ImGui::TextUnformatted("this file slot, and Generate.");
    ImGui::Separator();
    if (ImGui::Button("Open the Randomizer menu  (A)")) {
        CloseNotice(ctx, true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Back  (B)")) {
        CloseNotice(ctx, false);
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
    // The open file window's rows that belong to a multi-game seed.
    uint8_t multiRows = 0;
    if (const std::optional<int> game = shell.FileWindowGame(); game && ctx.saveData->Mode() == SaveMode::Randomizer) {
        for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
            if (ctx.saveData->Records().MultiGames(file) & (1u << *game)) multiRows = static_cast<uint8_t>(multiRows | (1u << file));
        }
    }
    Games::SMAS::DrawSaveModeOverlay(framebuffer, *tiles, ctx.saveData->Mode(), shell.SaveModeSwitchAvailable(), multiRows,
                                     ctx.pack != nullptr);
}

} // namespace UI
