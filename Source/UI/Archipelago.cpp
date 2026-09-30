// The app's Archipelago client (UI/Archipelago.h).

#include "UI/Archipelago.h"

#include <SDL3/SDL_filesystem.h>
#include <imgui.h>

#include <cstdio>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "Archipelago/SlotData.h"
#include "Core/Bus.h"
#include "Games/SMAS/SaveData.h"
#include "Randomizer/ArchipelagoRecords.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"

namespace UI {

namespace {

const char* const kGameNames[Randomizer::kGameCount] = {"Super Mario Bros.", "The Lost Levels",
                                                        "Super Mario Bros. 2", "Super Mario Bros. 3"};

std::string CertStorePath() {
    // Beside the executable (the build copies it there), else the tree's.
    if (const char* base = SDL_GetBasePath()) {
        const std::filesystem::path besideExe = std::filesystem::path(base) / "cacert.pem";
        std::error_code ec;
        if (std::filesystem::exists(besideExe, ec)) return besideExe.string();
    }
    return (std::filesystem::path("ThirdParty") / "cacert" / "cacert.pem").string();
}

std::string UuidFilePath() {
    const std::filesystem::path dir = std::filesystem::path("Save") / "ap";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / "client_uuid.txt").string();
}

// The room's seed while the server has answered (RoomInfo on), else "".
std::string RoomSeed(Archipelago::Client& client) {
    const Archipelago::State state = client.GetState();
    return state == Archipelago::State::RoomInfo || state == Archipelago::State::Connected ? client.SeedName() : std::string();
}

// --- The slot's run: slot_data, as records ------------------------------------

struct Run {
    std::string slotData; // the text these came from
    std::vector<Randomizer::Record> records;
    std::string error;    // why slot_data cannot be played, or ""
};
Run g_run;

// The connected slot's run, read once per slot_data (a reconnect sends it
// again, identical). Empty records while not connected.
const Run& SlotRun(Archipelago::Client& client) {
    if (client.GetState() != Archipelago::State::Connected) {
        g_run = Run{};
        return g_run;
    }
    if (client.SlotData() != g_run.slotData || (g_run.records.empty() && g_run.error.empty())) {
        g_run = Run{};
        g_run.slotData = client.SlotData();
        Randomizer::ArchipelagoRun run;
        std::string error;
        if (!Archipelago::ParseSlotData(g_run.slotData, run, error)) {
            g_run.error = error;
        } else {
            g_run.records = Randomizer::RecordsFromArchipelago(run, error);
            g_run.error = error;
        }
        if (!g_run.error.empty()) {
            client.AddLog(Archipelago::LogLine::Kind::Error, "This slot's settings cannot be played here: " + g_run.error);
        }
    }
    return g_run;
}

bool RunHasGame(const Run& run, int game) {
    for (const Randomizer::Record& r : run.records) {
        if (r.game == game) return true;
    }
    return false;
}

// --- A file running while a room is connected -----------------------------------

// The warning already given for a running file of another multiworld, so it
// is said once, not every frame.
int g_warnedFile = -1;
std::string g_warnedSeed;

// A file tied to this multiworld follows a re-hosted room's address; one of
// another multiworld (started offline, then connected) says so once, and
// nothing syncs for it (ArchipelagoFileSyncs).
void WatchRunningFile(UIContext& ctx, Archipelago::Client& client, const std::string& seed) {
    if (!ctx.saveData || !ctx.bus || ctx.saveData->Mode() != Games::SMAS::SaveMode::Archipelago ||
        client.GetState() != Archipelago::State::Connected || seed.empty() ||
        ctx.bus->Read8(0x7FFF00) == 0) { // RAM_SMAS_Global_CurrentGameX2: 0 while the shell runs
        return;
    }
    const std::optional<int> file = RunningSaveFile(ctx);
    if (!file) {
        return;
    }
    Randomizer::Store& store = ctx.saveData->Records();
    const std::optional<Randomizer::ArchipelagoLink>& link = store.Archipelago(*file);
    if (!link) {
        return; // game select ties a file before it starts; nothing untied runs
    }
    if (link->seed == seed) {
        if (link->server != client.Server() || link->slot != client.Slot()) {
            Randomizer::ArchipelagoLink moved = *link; // a re-hosted room: same multiworld, new address
            moved.server = client.Server();
            moved.slot = client.Slot();
            store.SetArchipelago(*file, moved);
        }
        return;
    }
    if (g_warnedFile != *file || g_warnedSeed != seed) {
        g_warnedFile = *file;
        g_warnedSeed = seed;
        client.AddLog(Archipelago::LogLine::Kind::Error,
                      std::string("File ") + static_cast<char>('A' + *file) + " belongs to another multiworld (seed " +
                          link->seed + "), so nothing is sent or received for it here. Return to game select and pick "
                          "it again to start it over for this one, or pick another file.");
    }
}

// --- Checks out, item classes in (docs/AP1_PLAN.md §7) ---------------------------

// Per connection: what has gone out for the running file. A location's
// Archipelago ID is its catalogue ID (Randomizer/Checks.h).
struct Sync {
    int file = -1;
    std::string seed;
    size_t checkedSeen = static_cast<size_t>(-1);
    bool scouted = false;
    std::set<int64_t> sent;
};
Sync g_sync;
bool g_wasConnected = false;

Randomizer::ItemClass ClassOf(const Archipelago::ScoutedItem& item) {
    if (item.flags & 1) return Randomizer::ItemClass::Progression;
    if (item.flags & 2) return Randomizer::ItemClass::Useful;
    if (item.flags & 4) {
        // A trap shows as what it passes for (randomizer plan §9): progression
        // or useful, fixed by the location so it never flickers.
        return (static_cast<uint64_t>(item.location) * 0x9E3779B1u >> 7) & 1 ? Randomizer::ItemClass::Progression
                                                                             : Randomizer::ItemClass::Useful;
    }
    return Randomizer::ItemClass::Filler;
}

void SyncChecks(UIContext& ctx, Archipelago::Client& client, const std::string& seed) {
    const bool connected = client.GetState() == Archipelago::State::Connected;
    if (connected && !g_wasConnected) {
        g_sync = Sync{}; // a new connection: resend what it has not confirmed, scout again
    }
    g_wasConnected = connected;
    if (!ArchipelagoFileSyncs(ctx)) {
        return;
    }
    const int file = *RunningSaveFile(ctx);
    if (g_sync.file != file || g_sync.seed != seed) {
        g_sync = Sync{};
        g_sync.file = file;
        g_sync.seed = seed;
    }
    Randomizer::Store& store = ctx.saveData->Records();

    // Every check the file has and the server is still missing -- new ones as
    // they come, and on connecting, those made offline or never confirmed.
    const std::vector<uint32_t>& checked = store.Checked(file);
    if (checked.size() != g_sync.checkedSeen) {
        g_sync.checkedSeen = checked.size();
        const std::set<int64_t> missing = client.ServerMissing();
        std::vector<int64_t> send;
        for (uint32_t id : checked) {
            if (missing.count(id) != 0 && g_sync.sent.insert(id).second) send.push_back(id);
        }
        client.SendChecks(send);
    }

    // What the slot's unchecked locations hold, for their colours.
    if (!g_sync.scouted) {
        g_sync.scouted = true;
        std::vector<int64_t> scout;
        for (int64_t id : client.ServerMissing()) {
            if (id > 0 && id <= 0xFFFFFFFF && !store.IsChecked(file, static_cast<uint32_t>(id))) scout.push_back(id);
        }
        client.Scout(scout);
    }
    for (const Archipelago::ScoutedItem& item : client.TakeScouts()) {
        if (item.location > 0 && item.location <= 0xFFFFFFFF) {
            store.SetLocationClass(file, static_cast<uint32_t>(item.location), ClassOf(item));
        }
    }
}

// --- Game select's stopped starts ----------------------------------------------

enum class StartIssue { None, Foreign, NotConnected, NotInRun, RunError };

void DrawStartNotice(UIContext& ctx, Archipelago::Client& client, const std::string& seed) {
    const std::optional<ArchipelagoStartRequest> request = PendingArchipelagoStart(ctx);
    if (!request) {
        return;
    }
    Randomizer::Store& store = ctx.saveData->Records();
    const std::optional<Randomizer::ArchipelagoLink> link = store.Archipelago(request->file);
    const Run& run = SlotRun(client);
    const bool slotReady = client.GetState() == Archipelago::State::Connected && !run.records.empty();
    const char letter = static_cast<char>('A' + request->file);
    const Randomizer::ArchipelagoLink here{client.Server(), client.Slot(), seed, 0};

    // What is wrong -- or nothing, once the file can be tied to this slot's
    // run: a new file, or one of this multiworld without its records.
    StartIssue issue = StartIssue::None;
    bool hasRecords = false;
    for (int g = 0; g < Randomizer::kGameCount; ++g) hasRecords = hasRecords || store.Find(request->file, g);
    if (link && !seed.empty() && link->seed != seed) {
        issue = StartIssue::Foreign;
    } else if (!link || !hasRecords) {
        if (!run.error.empty()) {
            issue = StartIssue::RunError;
        } else if (!slotReady) {
            issue = StartIssue::NotConnected;
        } else if (TieArchipelagoFile(ctx, request->file, link ? *link : here, run.records)) {
            client.AddLog(Archipelago::LogLine::Kind::Info,
                          std::string("File ") + letter + " now belongs to this multiworld (seed " + seed + ").");
            if (RunHasGame(run, request->game)) {
                AnswerArchipelagoStart(ctx, true);
                return;
            }
            issue = StartIssue::NotInRun;
        } else {
            issue = StartIssue::NotConnected;
        }
    } else if (!store.Find(request->file, request->game)) {
        issue = StartIssue::NotInRun;
    } else {
        AnswerArchipelagoStart(ctx, true); // nothing wrong any more (the room changed under the notice)
        return;
    }

    bool back = request->back;
    bool startOver = issue == StartIssue::Foreign && slotReady && request->startOverHeld >= kArchipelagoStartOverHold;
    const char* title = issue == StartIssue::Foreign        ? "This file belongs to another multiworld###apstart"
                        : issue == StartIssue::NotInRun     ? "Not part of this multiworld###apstart"
                        : issue == StartIssue::RunError     ? "This slot cannot be played###apstart"
                                                            : "Connect to Archipelago first###apstart";
    if (!ImGui::IsPopupOpen("###apstart")) {
        ImGui::OpenPopup("###apstart");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s, file %c", kGameNames[request->game], letter);
        ImGui::Spacing();
        ImGui::PushTextWrapPos(540.0f);
        switch (issue) {
            case StartIssue::Foreign:
                ImGui::TextWrapped("File %c was played in a different Archipelago multiworld (seed %s%s%s%s) from the "
                                   "one you are connected to (seed %s).",
                                   letter, link->seed.c_str(), link->slot.empty() ? "" : ", slot \"", link->slot.c_str(),
                                   link->slot.empty() ? "" : "\"", seed.c_str());
                ImGui::Spacing();
                ImGui::TextWrapped("Playing it here would mix the two games: what it unlocked in the old multiworld "
                                   "would stay unlocked, this multiworld's items would be skipped or given twice, and "
                                   "the locations it already checked would be sent to this room as if you had just "
                                   "found them, handing other players items for nothing. So it has not been started, "
                                   "and nothing has been changed.");
                ImGui::Spacing();
                ImGui::TextWrapped("You can go back and pick another file, or delete file %c and start it fresh for "
                                   "this multiworld.",
                                   letter);
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), "%s",
                                   "Deleting erases this file in all four games -- their progress, Enhanced Save data, "
                                   "checked locations and item colours. It cannot be undone.");
                if (!slotReady) {
                    ImGui::TextDisabled("(Starting over needs the slot connected, to read its settings.)");
                }
                break;
            case StartIssue::NotInRun:
                ImGui::TextWrapped("%s is not one of the games in this multiworld's run, so it has nothing to play "
                                   "here. Pick one of the run's games.",
                                   kGameNames[request->game]);
                break;
            case StartIssue::RunError:
                ImGui::TextWrapped("The server's settings for this slot cannot be played by this version of the port: "
                                   "%s",
                                   run.error.c_str());
                ImGui::Spacing();
                ImGui::TextWrapped("The slot was probably generated for a newer version. Nothing has been changed.");
                break;
            default:
                ImGui::TextWrapped("File %c has not joined a multiworld yet. Its levels, enemies and checks come from "
                                   "the server, so connect first: Escape, then Network > Archipelago. This notice "
                                   "goes away by itself once the slot is connected.",
                                   letter);
                if (client.GetState() != Archipelago::State::Disconnected) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("Connecting: %s", Archipelago::StateName(client.GetState()));
                }
                break;
        }
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        if (issue == StartIssue::Foreign) {
            ImGui::BeginDisabled(!slotReady);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.16f, 0.14f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.78f, 0.22f, 0.18f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.88f, 0.28f, 0.22f, 1.0f));
            char label[64];
            std::snprintf(label, sizeof label, "Delete file %c and start over  (hold Y)", letter);
            if (ImGui::Button(label)) {
                startOver = true;
            }
            ImGui::PopStyleColor(3);
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (ImGui::Button("Back  (B)")) {
            back = true;
        }
        if (issue == StartIssue::Foreign && slotReady && request->startOverHeld > 0 && !startOver) {
            ImGui::ProgressBar(static_cast<float>(request->startOverHeld) / kArchipelagoStartOverHold, ImVec2(-1.0f, 0.0f),
                               "Keep holding Y to delete");
        }
        if (startOver || back) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (startOver) {
        if (StartArchipelagoFileOver(ctx, request->file, here, run.records)) {
            client.AddLog(Archipelago::LogLine::Kind::Info, std::string("File ") + letter +
                                                                " was deleted and started over for this multiworld (seed " +
                                                                seed + ").");
            AnswerArchipelagoStart(ctx, RunHasGame(run, request->game));
        } else {
            AnswerArchipelagoStart(ctx, false);
        }
    } else if (back) {
        AnswerArchipelagoStart(ctx, false);
    }
}

} // namespace

Archipelago::Client& ApClient() {
    static Archipelago::Client client(CertStorePath(), UuidFilePath());
    return client;
}

void ServiceArchipelago(UIContext& ctx) {
    Archipelago::Client& client = ApClient();
    client.Poll();
    const std::string seed = RoomSeed(client);
    SetArchipelagoRoomSeed(seed);
    SlotRun(client);
    WatchRunningFile(ctx, client, seed);
    SyncChecks(ctx, client, seed);
    DrawStartNotice(ctx, client, seed);
}

bool ArchipelagoFileSyncs(UIContext& ctx) {
    Archipelago::Client& client = ApClient();
    const std::string seed = RoomSeed(client);
    const std::optional<int> file = RunningSaveFile(ctx);
    if (seed.empty() || !file || !ctx.saveData || ctx.saveData->Mode() != Games::SMAS::SaveMode::Archipelago ||
        client.GetState() != Archipelago::State::Connected || !ctx.bus || ctx.bus->Read8(0x7FFF00) == 0) {
        return false;
    }
    const std::optional<Randomizer::ArchipelagoLink>& link = ctx.saveData->Records().Archipelago(*file);
    return link && link->seed == seed;
}

} // namespace UI
