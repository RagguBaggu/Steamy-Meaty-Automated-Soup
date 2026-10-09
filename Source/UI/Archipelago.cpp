// The app's Archipelago client (UI/Archipelago.h).

#include "UI/Archipelago.h"

#include <SDL3/SDL_filesystem.h>
#include <imgui.h>

#include <bit>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "Archipelago/SlotData.h"
#include "Core/Bus.h"
#include "Core/Input.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Randomizer/ArchipelagoRecords.h"
#include "UI/ItemToasts.h"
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
    uint8_t access = 0;   // Randomizer::AccessMode
    uint8_t characterItems = 0; // ArchipelagoLink::characterItems (AP2 2c)
    std::vector<Randomizer::Record> records;
    std::string error;    // why slot_data cannot be played, or ""
    Randomizer::ArchipelagoRun parsed; // the goal and DeathLink (with records: playable)
};
Run g_run;
// The player's DeathLink choice on the page, for this slot_data's slot.
std::optional<bool> g_deathLinkChoice;

// The connected slot's run, read once per slot_data (a reconnect sends it
// again, identical). Empty records while not connected.
const Run& SlotRun(Archipelago::Client& client) {
    if (client.GetState() != Archipelago::State::Connected) {
        g_run = Run{};
        return g_run;
    }
    if (client.SlotData() != g_run.slotData || (g_run.records.empty() && g_run.error.empty())) {
        if (client.SlotData() != g_run.slotData) g_deathLinkChoice.reset(); // another slot's settings
        g_run = Run{};
        g_run.slotData = client.SlotData();
        Randomizer::ArchipelagoRun run;
        std::string error;
        if (!Archipelago::ParseSlotData(g_run.slotData, run, error)) {
            g_run.error = error;
        } else {
            g_run.records = Randomizer::RecordsFromArchipelago(run, error);
            g_run.access = run.access;
            if (run.characterItems) {
                bool random = false;
                for (const Randomizer::ArchipelagoGame& g : run.games) random = random || (g.present && g.randomCharacter);
                g_run.characterItems = random ? 2 : 1;
            }
            g_run.error = error;
            g_run.parsed = run;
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
        const Run& run = SlotRun(client);
        const bool items = run.records.empty() || link->characterItems == run.characterItems;
        if (link->server != client.Server() || link->slot != client.Slot() || !items) {
            Randomizer::ArchipelagoLink moved = *link; // a re-hosted room: same multiworld, new address
            moved.server = client.Server();
            moved.slot = client.Slot();
            if (!run.records.empty()) moved.characterItems = run.characterItems; // (a file tied before AP2 2c)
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

// --- Items in (docs/AP1_PLAN.md §6) ----------------------------------------------

// The connection's items, index n at [n]: ReceivedItems starts again from 0
// on every (re)connection, so the list is rebuilt then, and an index already
// held is a repeat. Items for this slot are all this world's (Items.h).
std::vector<Archipelago::ReceivedItem> g_received;

void TakeItems(Archipelago::Client& client) {
    if (client.GetState() != Archipelago::State::Connected) {
        g_received.clear();
        return;
    }
    for (const Archipelago::ReceivedItem& item : client.TakeItems()) {
        if (item.index == 0) g_received.clear(); // a full list again
        if (item.index == static_cast<int>(g_received.size()) && item.item >= 0 && item.item <= 0xFFFFFFFF) {
            g_received.push_back(item);
        }
    }
}

// Who a received item came from, for its notice.
std::string FromWhom(Archipelago::Client& client, const Archipelago::ReceivedItem& item) {
    if (item.location < 0) return "a starting item"; // Archipelago's start inventory (-2) and cheats (-1)
    if (item.player == client.PlayerNumber()) return "found by you";
    const std::string name = client.PlayerName(item.player);
    return name.empty() ? "from player " + std::to_string(item.player) : "from " + name;
}

// The running file, this multiworld's, takes what it has not had yet -- in
// the server's order, so its list's index n is the server's n.
void SyncItems(UIContext& ctx) {
    if (!ArchipelagoFileSyncs(ctx)) {
        return;
    }
    const int file = *RunningSaveFile(ctx);
    Randomizer::Store& store = ctx.saveData->Records();
    while (store.ArchipelagoItems(file).size() < g_received.size()) {
        // A new one for this file: kept, and announced (UI/ItemToasts.h).
        const Archipelago::ReceivedItem& item = g_received[store.ArchipelagoItems(file).size()];
        store.AddArchipelagoItem(file, static_cast<uint32_t>(item.item));
        PushItemToast({static_cast<uint32_t>(item.item), FromWhom(ApClient(), item), item.flags});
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

// --- The goal and DeathLink (docs/AP1_PLAN.md §7) --------------------------------

bool g_goalSent = false;     // this connection's StatusUpdate
bool g_goalConnected = false;

void ServiceGoal(UIContext& ctx, Archipelago::Client& client) {
    const bool connected = client.GetState() == Archipelago::State::Connected;
    if (connected != g_goalConnected) {
        g_goalConnected = connected;
        g_goalSent = false; // a new connection is told again (the server keeps the first)
    }
    const ArchipelagoGoal goal = ArchipelagoGoalNow(ctx);
    if (goal.met && !g_goalSent) {
        g_goalSent = true;
        client.SendGoal();
    }
}

// A received death waiting for the running game's clean point.
bool g_killPending = false;

void ServiceDeathLink(UIContext& ctx, Archipelago::Client& client) {
    if (client.GetState() == Archipelago::State::Connected && !g_run.records.empty()) {
        client.SetDeathLink(ArchipelagoDeathLinkOn());
    }
    Games::SMAS::Cartridge* cart = ctx.Cart();
    // Taken every frame, so a death from before (another mode, another
    // multiworld's file, offline) never goes out later.
    const int lives = cart ? cart->TakeDeaths() : 0;
    std::vector<Archipelago::DeathLinkEvent> received = client.TakeDeaths();
    if (!cart || !client.DeathLink() || !ArchipelagoFileSyncs(ctx)) {
        g_killPending = false; // not playing this multiworld's file: nothing to die in
        return;
    }
    const uint8_t gameX2 = cart->ActiveGameX2();
    const char* game = gameX2 >= 2 && gameX2 <= 8 ? kGameNames[gameX2 / 2 - 1] : "Super Mario All-Stars";
    for (int i = 0; i < lives; ++i) {
        client.SendDeath(client.Slot() + " lost a life in " + game + ".");
    }
    if (!received.empty()) {
        g_killPending = true; // several at once are one death
    }
    if (g_killPending && cart->KillForDeathLink()) {
        g_killPending = false;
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
    Randomizer::ArchipelagoLink here{client.Server(), client.Slot(), seed, 0, run.access};
    here.characterItems = run.characterItems;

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

// --- SMB3's box: a power-up past the unlocks (Games/SMB3/BoxOffer.h) -----------

// The popup waits for the buttons to be let go before it listens, so the A
// that chose the item in the box does not answer it too.
bool g_offerArmed = false;
uint16_t g_offerLastPad = 0;

void DrawBoxOffer(UIContext& ctx) {
    constexpr const char* kTitle = "Use it for a lower power-up?###apboxoffer";
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart || cart->ActiveGameX2() != 0x08 || !cart->Smb3().PendingBoxOffer().pending) {
        g_offerArmed = false;
        return;
    }
    const Games::SMB3::BoxOffer& offer = cart->Smb3().PendingBoxOffer();
    const bool luigi = ctx.bus && (ctx.bus->Read8(0x7E0726) & 0x01) != 0; // Level_Player_CurrentCharacter
    const char* who = luigi ? "Luigi" : "Mario";
    static const char* const kItems[7] = {"?", "Super Mushroom", "Fire Flower", "Super Leaf", "Frog Suit", "Tanooki Suit",
                                          "Hammer Suit"};
    static const char* const kForms[7] = {"?", "Super", "Fire", "Raccoon", "Frog", "Tanooki", "Hammer"};
    const char* item = offer.item < 7 ? kItems[offer.item] : "item";
    const std::string wants = std::string(offer.item < 7 ? kForms[offer.item] : "?") + " " + who;
    const std::string tier = std::string(offer.tier < 4 ? kForms[offer.tier] : "?") + " " + who;

    // The controller: A or Start uses it, B keeps it (either pad).
    const uint16_t pad = ctx.input ? static_cast<uint16_t>(ctx.input->ControllerState(0) | ctx.input->ControllerState(1)) : 0;
    if (!g_offerArmed) {
        g_offerArmed = pad == 0;
        g_offerLastPad = pad;
    }
    const uint16_t pressed = g_offerArmed ? static_cast<uint16_t>(pad & ~g_offerLastPad) : 0;
    g_offerLastPad = pad;
    bool use = (pressed & (Soup::Input::kA | Soup::Input::kStart)) != 0;
    bool keep = (pressed & Soup::Input::kB) != 0;

    if (!ImGui::IsPopupOpen("###apboxoffer")) {
        ImGui::OpenPopup("###apboxoffer");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(460.0f);
        ImGui::TextWrapped("The %s would make you %s, which you have not unlocked yet.", item, wants.c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("Your highest unlocked power-up is %s.", tier.c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("Use the %s up to become %s?", item, tier.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        char label[96];
        std::snprintf(label, sizeof label, "Use it: become %s  (A)", tier.c_str());
        if (ImGui::Button(label)) use = true;
        ImGui::SameLine();
        if (ImGui::Button("Keep it  (B)")) keep = true;
        if (use || keep) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (use || keep) {
        cart->Smb3().AnswerBoxOffer(use);
        g_offerArmed = false;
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
    TakeItems(client);
    SyncItems(ctx);
    SyncChecks(ctx, client, seed);
    ServiceGoal(ctx, client);
    ServiceDeathLink(ctx, client);
    DrawStartNotice(ctx, client, seed);
    DrawBoxOffer(ctx);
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

ArchipelagoGoal ArchipelagoGoalNow(UIContext& ctx) {
    ArchipelagoGoal goal;
    Archipelago::Client& client = ApClient();
    const std::string seed = RoomSeed(client);
    if (client.GetState() != Archipelago::State::Connected || g_run.records.empty() || seed.empty()) {
        return goal;
    }
    const Randomizer::ArchipelagoRun& run = g_run.parsed;
    goal.known = true;
    for (int g = 0; g < Randomizer::kGameCount; ++g) {
        if (run.games[g].present) goal.inRun = static_cast<uint8_t>(goal.inRun | (1u << g));
    }
    const Randomizer::GoalNeed need = Randomizer::GoalNeeds(run);
    goal.counts = need.games;
    goal.need = need.count;
    // This slot's files (Save/ap/<slot>/) tied to this multiworld: one of
    // them is being played, and what any has beaten counts.
    if (ctx.saveData && ctx.saveData->Mode() == Games::SMAS::SaveMode::Archipelago) {
        const Randomizer::Store& store = ctx.saveData->Records();
        for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
            const std::optional<Randomizer::ArchipelagoLink>& link = store.Archipelago(file);
            if (link && link->seed == seed) {
                goal.beaten = static_cast<uint8_t>(goal.beaten | Randomizer::GamesBeaten(run, store.Checked(file)));
            }
        }
    }
    goal.met = goal.need > 0 && std::popcount(static_cast<uint8_t>(goal.beaten & goal.counts)) >= goal.need;
    goal.sent = g_goalSent;
    return goal;
}

bool ArchipelagoDeathLinkOn() { return g_deathLinkChoice.value_or(g_run.parsed.deathLink); }

void SetArchipelagoDeathLink(bool on) { g_deathLinkChoice = on; }

} // namespace UI
