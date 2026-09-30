// The Network tab's Archipelago page (docs/AP1_PLAN.md §4): the connection
// to an Archipelago server -- server, slot name, password, Connect, the
// status and the server's messages -- then the slot's save set and the
// locations checked.
//
// Connecting also picks the slot's save set (Save/ap/<slot>/), which only
// happens at the SMAS title or game select.

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "Games/SMAS/SaveData.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Record.h"
#include "UI/Archipelago.h"
#include "UI/CVar.h"
#include "UI/Menu.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

const char* GameName(int g) { return UI::GameTabName(UI::kAllGames[static_cast<size_t>(g & 3)]); }

ImVec4 StateColour(Archipelago::State state) {
    switch (state) {
        case Archipelago::State::Connected: return ImVec4(0.45f, 0.95f, 0.50f, 1.0f);
        case Archipelago::State::Disconnected: return ImVec4(0.75f, 0.75f, 0.75f, 1.0f);
        default: return ImVec4(0.95f, 0.85f, 0.35f, 1.0f);
    }
}

void DrawConnection(UI::UIContext& ctx) {
    Archipelago::Client& client = UI::ApClient();
    UI::SectionHeader("Archipelago");

    static char server[128] = {};
    static char slot[64] = {};
    static char password[64] = {};
    static bool loaded = false;
    if (!loaded) {
        std::snprintf(server, sizeof server, "%s", UI::CVarGetString(UI::kCVarArchipelagoServer, "archipelago.gg:38281").c_str());
        std::snprintf(slot, sizeof slot, "%s", UI::CVarGetString(UI::kCVarArchipelagoSlot, "").c_str());
        loaded = true;
    }
    const Archipelago::State state = client.GetState();
    const bool idle = state == Archipelago::State::Disconnected;

    ImGui::BeginDisabled(!idle);
    ImGui::SetNextItemWidth(320.0f);
    ImGui::InputTextWithHint("Server", "archipelago.gg:38281", server, sizeof server);
    ImGui::SetNextItemWidth(320.0f);
    ImGui::InputText("Slot name", slot, sizeof slot);
    ImGui::SetNextItemWidth(320.0f);
    ImGui::InputText("Password", password, sizeof password, ImGuiInputTextFlags_Password);
    ImGui::EndDisabled();

    // The slot's save set goes with the connection: only switchable where
    // picking it by hand is (the SMAS title or game select).
    const bool sameSlot = ctx.saveData && ctx.saveData->ArchipelagoSlot() == slot;
    const bool canSwitch = sameSlot || UI::CanSwitchArchipelagoSlot(ctx);
    if (idle) {
        ImGui::BeginDisabled(server[0] == '\0' || slot[0] == '\0' || !canSwitch);
        if (ImGui::Button("Connect")) {
            UI::CVarSetString(UI::kCVarArchipelagoServer, server);
            if (!sameSlot && ctx.saveData) UI::SwitchArchipelagoSlot(ctx, slot);
            client.Connect(server, slot, password);
        }
        ImGui::EndDisabled();
        if (!canSwitch && slot[0] != '\0') {
            ImGui::SameLine();
            ImGui::TextDisabled("(return to the SMAS title or game select to switch to this slot's files)");
        }
    } else if (ImGui::Button("Disconnect")) {
        client.Disconnect();
    }
    ImGui::SameLine();
    ImGui::TextColored(StateColour(state), "%s", Archipelago::StateName(state));
    if (state == Archipelago::State::Connected) {
        ImGui::SameLine();
        ImGui::TextDisabled("slot \"%s\", player %d, seed %s", client.Slot().c_str(), client.PlayerNumber(), client.SeedName().c_str());
    }

    // The server's messages and the connection's own.
    ImGui::Spacing();
    ImGui::TextUnformatted("Messages");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) client.ClearLog();
    ImGui::BeginChild("##aplog", ImVec2(0.0f, 180.0f), ImGuiChildFlags_Borders);
    for (const Archipelago::LogLine& line : client.Log()) {
        switch (line.kind) {
            case Archipelago::LogLine::Kind::Error: ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", line.text.c_str()); break;
            default: ImGui::TextWrapped("%s", line.text.c_str()); break; // the connection's and the server's, in white
        }
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

void DrawArchipelago(UI::UIContext& ctx) {
    DrawConnection(ctx);
    ImGui::Spacing();
    UI::SectionHeader("This slot's files");
    UI::Notice("Archipelago mode's files play the normal games for now, keeping a record of the locations checked "
               "below; the items and the level access that make it a multiworld come next (docs/AP1_PLAN.md). SMB3's "
               "Toad houses let every chest be opened, and Enhanced Save is always on.");
    if (!ctx.saveData) {
        return;
    }
    if (ctx.saveData->Mode() == Games::SMAS::SaveMode::Archipelago) {
        ImGui::TextUnformatted("Archipelago mode is on (L or R on game select switches modes).");
    }

    // Archipelago mode's save set is the slot's (Games::SMAS::SaveData):
    // connecting picks it.
    const std::string slot = ctx.saveData->ArchipelagoSlot();
    ImGui::TextDisabled("Saves: %s", slot.empty() ? "no slot yet (Save/)"
                                                   : ("\"" + slot + "\" (Save/" +
                                                      Games::SMAS::SaveData::ArchipelagoSlotDirectory(slot).generic_string() +
                                                      "/)").c_str());
    // Which multiworld each file belongs to (Randomizer::ArchipelagoLink): a
    // file is tied to one the first time it plays connected.
    if (ctx.saveData->Mode() == Games::SMAS::SaveMode::Archipelago) {
        const std::string& roomSeed = UI::ArchipelagoRoomSeed();
        for (int file = 0; file < Randomizer::Store::kFileCount; ++file) {
            const std::optional<Randomizer::ArchipelagoLink>& link = ctx.saveData->Records().Archipelago(file);
            if (!link) {
                ImGui::TextDisabled("File %c: not tied to a multiworld yet", 'A' + file);
            } else if (roomSeed.empty()) {
                ImGui::Text("File %c: multiworld %s", 'A' + file, link->seed.c_str());
            } else if (link->seed == roomSeed) {
                ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.50f, 1.0f), "File %c: this multiworld (%s)", 'A' + file,
                                   link->seed.c_str());
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), "File %c: another multiworld (%s)", 'A' + file,
                                   link->seed.c_str());
            }
        }
    }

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

UI_REGISTER(RegisterArchipelagoSections) {
    UI::RegisterSection("Network", "Archipelago", 0)
        .Keywords("archipelago connect online multiworld server slot password locations")
        .Common(DrawArchipelago);
}
