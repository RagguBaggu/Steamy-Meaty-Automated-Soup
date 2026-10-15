// Dev Tools: the old debug panels, reorganised, plus the per-game tools.
// A game's tool page only does anything while that game is running
// (UI::RequireGameRunning); Level Select is the exception, since
// launching a game is how you get it running.

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include "Games/SMAS/Cartridge.h"
#include "UI/CVar.h"
#include "UI/FrameCapture.h"
#include "UI/GameTools.h"
#include "UI/Menu.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

// --- General -------------------------------------------------------------------

void DrawGeneral(UI::UIContext& ctx) {
    UI::SectionHeader("Emulation");
    ImGui::Checkbox("Pause the game (even with the menu closed)", &ctx.emulation.paused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!ctx.emulation.paused);
    if (ImGui::Button("Advance one frame")) {
        ++ctx.emulation.stepFrames;
    }
    ImGui::EndDisabled();
    ImGui::Text("Game frames run: %llu", static_cast<unsigned long long>(ctx.stats.totalGameFrames));
    UI::Notice("The Emulation dev window has the same controls, for stepping with the menu closed.");

    UI::SectionHeader("Cartridge");
    ImGui::BeginDisabled(!ctx.assets.ready);
    if (ImGui::Button("Restart at the title screen") && ctx.restartAtTitle) {
        ctx.restartAtTitle();
        UI::Menu::Get().SetOpen(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart at game select") && ctx.restartAtGameSelect) {
        ctx.restartAtGameSelect();
        UI::Menu::Get().SetOpen(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Synthetic PPU test pattern") && ctx.showSyntheticPattern) {
        ctx.showSyntheticPattern();
        UI::SetDevWindowOpen("synthetic", true);
        UI::Menu::Get().SetOpen(false);
    }
    ImGui::EndDisabled();
    UI::Notice("Both restarts rebuild the cartridge from scratch (a power cycle) and re-clear VRAM, CGRAM and "
               "OAM; Save/ is untouched. \"Game select\" skips the splash and title but still runs "
               "InitializeCurrentGamemode for real. The test pattern stops the cartridge and pokes the PPU "
               "directly; its toggles are in the PPU Test Pattern window.");

    UI::SectionHeader("Dev windows");
    bool hidden = UI::Menu::Get().DevWindowsHidden();
    if (ImGui::Checkbox("Hide every dev window (F1)", &hidden)) {
        UI::Menu::Get().SetDevWindowsHidden(hidden);
    }
}

// --- Windows -------------------------------------------------------------------

void DrawWindows(UI::UIContext&) {
    UI::Notice("Floating tools that stay up beside the game after the menu closes. Each one remembers "
               "whether it was open; all start closed on a fresh install. F1 hides them all at once.");
    UI::GameID group = static_cast<UI::GameID>(0xFF);
    for (const UI::DevWindow& w : UI::DevWindows()) {
        if (w.game != group) {
            group = w.game;
            UI::SectionHeader(group == UI::GameID::None ? "Any game" : UI::GameTabName(group));
        }
        bool open = UI::IsDevWindowOpen(w.id);
        if (ImGui::Checkbox(w.title.c_str(), &open)) {
            UI::SetDevWindowOpen(w.id, open);
        }
        if (!w.description.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("- %s", w.description.c_str());
        }
    }
}

// --- Level Select --------------------------------------------------------------

std::string LevelCVar(UI::GameID game, const char* what) {
    return std::string("gDevTools.LevelSelect.") + UI::GameFileTag(game) + "." + what;
}

void DrawLevelSelect(UI::UIContext& ctx, UI::GameID game) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart) {
        ImGui::TextDisabled("Import the ROM first (Settings > ROM & Assets).");
        return;
    }
    const int maxWorld = game == UI::GameID::SMB2 ? 7 : 8;
    const bool hasLevel = game != UI::GameID::SMB3;
    const std::string worldCVar = LevelCVar(game, "World");
    const std::string levelCVar = LevelCVar(game, "Level");
    UI::CVarSliderInt("World", worldCVar.c_str(), 1, 1, maxWorld);
    const int worldPicked = std::clamp(UI::CVarGetInt(worldCVar, 1), 1, maxWorld);
    // SMB2 has three levels a world, except world 7's two.
    int maxLevel = 4;
    if (game == UI::GameID::SMB2) {
        maxLevel = worldPicked == 7 ? 2 : 3;
    }
    if (hasLevel) {
        UI::CVarSliderInt("Level", levelCVar.c_str(), 1, 1, maxLevel);
    }
    const uint8_t world = static_cast<uint8_t>(worldPicked - 1);
    const uint8_t level = hasLevel ? static_cast<uint8_t>(std::clamp(UI::CVarGetInt(levelCVar, 1), 1, maxLevel) - 1) : 0;
    if (ImGui::Button("Launch")) {
        static constexpr uint8_t kGameX2[] = {0x00, 0x02, 0x04, 0x06, 0x08};
        cart->DebugLaunchFromGameSelect(kGameX2[static_cast<size_t>(game)], world, level);
        UI::Menu::Get().SetOpen(false);
    }
    UI::Notice("Launches through the shell's own game-select path, from the current save file: the shell "
               "resets (WRAM wiped, the sound engine restarted), uploads the main samples and this game's "
               "music bank, commits the pick to SRAM and fills the $7FFB00 save buffer with the file and the "
               "chosen world and level, then the game starts from its title screen. Whatever was running is "
               "abandoned.");
    if (game == UI::GameID::SMB3) {
        UI::Notice("SMB3 starts from its title screen onto the chosen world's map.");
    }
}

// --- Player --------------------------------------------------------------------

void DrawWatchTable(UI::UIContext& ctx, const UI::GameTools& tools, const char* id) {
    if (ImGui::BeginTable(id, 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("WRAM", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (const UI::WatchVar& var : tools.Watches()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(var.name);
            ImGui::TableNextColumn();
            ImGui::Text("$%05X", var.address);
            ImGui::TableNextColumn();
            std::string bytes;
            for (uint8_t i = 0; i < var.size; ++i) {
                char buf[4];
                std::snprintf(buf, sizeof(buf), "%02X ", UI::PeekWram(ctx, var.address + i));
                bytes += buf;
            }
            ImGui::TextUnformatted(bytes.c_str());
        }
        ImGui::EndTable();
    }
}

void DrawPlayer(UI::UIContext& ctx, UI::GameID game) {
    if (!UI::RequireGameRunning(ctx, game)) {
        return;
    }
    const UI::GameTools& tools = *UI::ToolsFor(game);
    const bool active = tools.PlayerActive(ctx);
    const bool editable = tools.EditsAllowed(ctx);
    if (active) {
        ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.5f, 1.0f), "In a level, player under normal control.");
    } else if (editable) {
        ImGui::TextDisabled("Not in normal play (paused, a pipe, dying...): NoClip and the cheats wait for it.");
    } else {
        ImGui::TextDisabled("Not in a level: position and power-up are locked.");
    }

    UI::SectionHeader("NoClip");
    bool noClip = UI::NoClipEnabled();
    if (ImGui::Checkbox("NoClip (fly through walls)", &noClip)) {
        UI::SetNoClipEnabled(noClip);
    }
    UI::HelpMarker("While on, the D-pad moves the player freely (hold Y to go faster) with no gravity and no "
                   "collision, and the game's post-hit timer keeps enemies from hurting. In SMB1 and The Lost "
                   "Levels only up and down are free: left and right stay the game's own walk and run, because "
                   "their camera scrolls by how far the player moved, not by where he is. It acts only in normal "
                   "play, and is never saved: a restart turns it off.");

    UI::SectionHeader("State");
    ImGui::BeginDisabled(!editable);
    UI::GameTools::Pos pos = tools.ReadPos(ctx);
    int xy[2] = {pos.x, pos.y};
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::InputInt2("Position (X, Y)", xy, ImGuiInputTextFlags_EnterReturnsTrue)) {
        tools.WritePos(ctx, {xy[0], xy[1]});
    }
    ImGui::SameLine();
    ImGui::TextDisabled("$%04X, $%04X", pos.x & 0xFFFF, pos.y & 0xFFFF);
    // Another game's character playing this level as himself: the game's own
    // player is his stand-in, so the power-up is his, in his own game's terms.
    UI::GuestPlayerTools guest;
    const bool guestPlays = guest.Find(ctx);
    const std::vector<const char*> powerUps = guestPlays ? guest.PowerUpNames() : tools.PowerUpNames();
    if (!powerUps.empty()) {
        int powerUp = guestPlays ? guest.PowerUp() : tools.PowerUp(ctx);
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::Combo("Power-up", &powerUp, powerUps.data(), static_cast<int>(powerUps.size()))) {
            if (guestPlays) {
                guest.SetPowerUp(powerUp);
            } else {
                tools.SetPowerUp(ctx, powerUp);
            }
        }
        if (guestPlays) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s, the guest player)", guest.Name());
            UI::HelpMarker("Another game's character is playing this level as himself, so this is his power-up, "
                           "set through his own game's code; his profile keeps it. For SMB2's characters it is "
                           "their heart containers, and setting it fills them.");
        }
    }
    if (tools.HasHealth() && !guestPlays) { // (with a guest, SMB2's hearts are his stand-in's)
        int hearts = tools.Health(ctx);
        const int max = std::max(1, tools.MaxHealth(ctx));
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderInt("Health (hearts)", &hearts, 1, max)) {
            tools.SetHealth(ctx, hearts);
        }
    }
    ImGui::EndDisabled();
    int lives = tools.Lives(ctx);
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::InputInt("Lives", &lives)) {
        tools.SetLives(ctx, lives);
    }
    if (const char* note = tools.LivesNote()) {
        UI::HelpMarker(note);
    }

    UI::SectionHeader("RAM watch");
    DrawWatchTable(ctx, tools, "playerwatch");
}

// --- Level Tools (SMB1) ----------------------------------------------------------

void DrawSmb1LevelTools(UI::UIContext& ctx) {
    if (!UI::RequireGameRunning(ctx, UI::GameID::SMB1)) {
        return;
    }
    Games::SMB1::Game& g = ctx.Cart()->Smb1();
    UI::SectionHeader("Loader and column pipeline");
    ImGui::Text("GameMode %u  state %u  loader sub-state $%02X  fade %u  INIDISP mirror $%02X", g.GameMode(),
                g.CurrentState(), g.LoaderSubState(), g.FadeDirection(), g.ScreenDisplayMirror());
    ImGui::Text("Pipeline: screen $%02X col $%02X  buffer col $%02X  VRAM page $%02X col $%02X", g.DebugPeekRam(0x0725),
                g.DebugPeekRam(0x0726), g.DebugPeekRam(0x06A0), g.DebugPeekRam(0x0720), g.DebugPeekRam(0x0721));
    ImGui::Text("Stream idx $%04X  groups left $%02X  step $%02X",
                g.DebugPeekRam(0x072C) | (g.DebugPeekRam(0x072D) << 8), g.DebugPeekRam(0x071E), g.DebugPeekRam(0x071F));
    ImGui::Text("Object slots $1300: %02X %02X %02X %02X %02X", g.DebugPeekRam(0x1300), g.DebugPeekRam(0x1301),
                g.DebugPeekRam(0x1302), g.DebugPeekRam(0x1303), g.DebugPeekRam(0x1304));
    ImGui::Text("Layer 1 X $%02X%02X  Layer 2 X $%02X%02X  area $%02X class %u type %u", g.DebugPeekRam(0x071A),
                g.DebugPeekRam(0x073F), g.DebugPeekRam(0x0EFE), g.DebugPeekRam(0x0EFD), g.DebugPeekRam(0x00DB),
                g.DebugPeekRam(0x00BA), g.DebugPeekRam(0x005C));

    UI::SectionHeader("Staging");
    if (ImGui::Button("Scroll +16 px")) {
        g.DebugScrollOneMetatile();
    }
    UI::HelpMarker("Scrolls the level one metatile right and runs the column pipeline for it, without the player.");
    static int bumpColumn = 4;
    static int bumpRow = 6;
    static int bumpTile = 0xE7;
    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputInt("Column", &bumpColumn);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputInt("Row", &bumpRow);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputInt("Tile", &bumpTile, 1, 16, ImGuiInputTextFlags_CharsHexadecimal);
    bumpColumn = std::clamp(bumpColumn, 0, 31);
    bumpRow = std::clamp(bumpRow, 0, 12);
    bumpTile = std::clamp(bumpTile, 0, 255);
    ImGui::SameLine();
    if (ImGui::Button("Bump block")) {
        g.DebugBumpBlock(static_cast<uint8_t>(bumpColumn), static_cast<uint8_t>(bumpRow), static_cast<uint8_t>(bumpTile));
    }
    UI::HelpMarker("Stages the tile into the Map16 buffer and bumps it the way CODE_03E4C8 would: the bounce sprite, "
                   "the coin, the brick shatter.");
}

// --- RAM -----------------------------------------------------------------------

struct PokeForm {
    char address[8] = "0000";
    char value[4] = "00";
};

void DrawPokeAndFreeze(UI::UIContext& ctx, PokeForm& form) {
    UI::SectionHeader("Poke and freeze");
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputText("WRAM offset", form.address, sizeof(form.address), ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(60.0f);
    ImGui::InputText("Value", form.value, sizeof(form.value), ImGuiInputTextFlags_CharsHexadecimal);
    const uint32_t address = static_cast<uint32_t>(std::strtoul(form.address, nullptr, 16)) & 0x1FFFF;
    const uint8_t value = static_cast<uint8_t>(std::strtoul(form.value, nullptr, 16));
    ImGui::SameLine();
    ImGui::TextDisabled("now $%02X", UI::PeekWram(ctx, address));
    ImGui::SameLine();
    if (ImGui::Button("Write")) {
        UI::PokeWram(ctx, address, value);
    }
    ImGui::SameLine();
    if (ImGui::Button("Freeze")) {
        UI::RamFreezes().push_back({address, value, true});
    }
    UI::HelpMarker("Offsets are into WRAM ($7E0000 on the bus, so $10000 and up is bank $7F). A freeze writes its "
                   "value after every frame until removed; freezes are not saved.");

    auto& freezes = UI::RamFreezes();
    if (freezes.empty()) {
        return;
    }
    if (ImGui::BeginTable("freezes", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("On");
        ImGui::TableSetupColumn("WRAM");
        ImGui::TableSetupColumn("Value");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < freezes.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Checkbox("##on", &freezes[i].enabled);
            ImGui::TableNextColumn();
            ImGui::Text("$%05X", freezes[i].address);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(60.0f);
            ImGui::InputScalar("##v", ImGuiDataType_U8, &freezes[i].value, nullptr, nullptr, "%02X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            ImGui::TableNextColumn();
            const bool remove = ImGui::SmallButton("Remove");
            ImGui::PopID();
            if (remove) {
                freezes.erase(freezes.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        ImGui::EndTable();
    }
}

// SMB1 and SMBLL name every RAM variable (their RamMap(), generated from
// the views in Game.h), so their page is the whole named table.
template <typename RamGame>
void DrawNamedRam(UI::UIContext& ctx, const RamGame& g, PokeForm& form) {
    static char filter[64] = "";
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##filter", "Filter by name...", filter, sizeof(filter));
    UI::HelpMarker("Click a row to load its address into the poke form below.");
    const float height = std::max(220.0f, ImGui::GetContentRegionAvail().y - 180.0f);
    if (ImGui::BeginTable("namedram", 3,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_SizingStretchProp,
                          ImVec2(0.0f, height))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Addr", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();
        for (const auto& var : RamGame::RamMap()) {
            if (filter[0] != '\0' && std::string_view(var.name).find(filter) == std::string_view::npos) {
                continue;
            }
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(var.name, false, ImGuiSelectableFlags_SpanAllColumns)) {
                std::snprintf(form.address, sizeof(form.address), "%04X", var.address);
            }
            ImGui::TableNextColumn();
            ImGui::Text("$%04X", var.address);
            ImGui::TableNextColumn();
            std::string bytes;
            for (uint16_t i = 0; i < var.size && i < 16; ++i) {
                char buf[4];
                std::snprintf(buf, sizeof(buf), "%02X ", g.DebugPeekRam(static_cast<uint16_t>(var.address + i)));
                bytes += buf;
            }
            if (var.size > 16) {
                bytes += "...";
            }
            ImGui::TextUnformatted(bytes.c_str());
        }
        ImGui::EndTable();
    }
}

void DrawRam(UI::UIContext& ctx, UI::GameID game) {
    if (!UI::RequireGameRunning(ctx, game)) {
        return;
    }
    static PokeForm forms[5];
    PokeForm& form = forms[static_cast<size_t>(game)];
    Games::SMAS::Cartridge& cart = *ctx.Cart();
    switch (game) {
        case UI::GameID::SMB1: DrawNamedRam(ctx, cart.Smb1(), form); break;
        case UI::GameID::LostLevels: DrawNamedRam(ctx, cart.Smbll(), form); break;
        default:
            UI::Notice("The player's variables are below; the RAM Viewer dev window shows every byte. (This game's "
                       "RAM names live in its Generated/Defs.h as constants, not a table.)");
            DrawWatchTable(ctx, *UI::ToolsFor(game), "ramwatch");
            break;
    }
    DrawPokeAndFreeze(ctx, form);
}

// --- Frame Capture -------------------------------------------------------------

void DrawLastCapture() {
    const UI::CaptureResult& last = UI::LastCapture();
    if (last.message.empty()) {
        return;
    }
    ImGui::TextWrapped("%s", last.message.c_str());
    if (!last.directory.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Open folder")) {
            std::error_code ec;
            const std::string url = "file:///" + std::filesystem::absolute(last.directory, ec).generic_string();
            SDL_OpenURL(url.c_str());
        }
    }
}

void DrawCaptureCommon(UI::UIContext& ctx) {
    UI::Notice("Writes everything needed to study one frame offline -- VRAM, CGRAM, OAM, all of WRAM, SRAM, the "
               "PPU registers, a screenshot, and the running game's state and watch list -- to "
               "Captures/<game>_<date>-<time>_f<frame>/. F12 captures from anywhere, the SMAS shell included, "
               "with the menu open or closed.");
    ImGui::BeginDisabled(!ctx.Cart());
    if (ImGui::Button("Capture now")) {
        UI::CaptureFrame(ctx, UI::CVarGetBool("gDevTools.LegacySmb1Capture", UI::LegacySmb1CaptureDefault()));
    }
    ImGui::EndDisabled();
    DrawLastCapture();
}

void DrawCaptureGame(UI::UIContext& ctx, UI::GameID game) {
    if (!UI::RequireGameRunning(ctx, game)) {
        return;
    }
    switch (game) {
        case UI::GameID::SMB1:
        case UI::GameID::LostLevels:
            UI::Notice("Adds ram_names.txt: every named RAM variable (the game's RamMap) with its bytes.");
            break;
        default:
            UI::Notice("Adds every stub the game has reached so far to info.txt, so an unported path shows up.");
            break;
    }
    if (game == UI::GameID::SMB1) {
        UI::CVarCheckbox("Also write capture.* to the working directory", "gDevTools.LegacySmb1Capture", UI::LegacySmb1CaptureDefault(),
                         "The flat capture.vram/.wram/.smb1ram/.ppm/... set the old SMB1 button wrote, which "
                         "Tools/Smb1PlayerProbe/l2_model.py and l2_stream.py read.");
    }
    if (ImGui::Button("Capture this frame")) {
        UI::CaptureFrame(ctx, UI::CVarGetBool("gDevTools.LegacySmb1Capture", UI::LegacySmb1CaptureDefault()));
    }
    DrawLastCapture();
}

} // namespace

UI_REGISTER(RegisterDevToolsSections) {
    UI::RegisterSection("Dev Tools", "General", 0)
        .Keywords("pause step frame advance restart title game select synthetic ppu test")
        .Common(DrawGeneral);
    UI::RegisterSection("Dev Tools", "Windows", 10)
        .Keywords("debug window panel ram viewer audio apu ppu registers input performance")
        .Common(DrawWindows);
    UI::RegisterSection("Dev Tools", "Level Select", 20).Keywords("warp jump launch world level").Games(DrawLevelSelect);
    UI::RegisterSection("Dev Tools", "Player", 30)
        .Keywords("noclip no clip fly power-up powerup health lives position state")
        .Games(DrawPlayer);
    UI::RegisterSection("Dev Tools", "Level Tools", 35)
        .Keywords("scroll bump block pipeline loader")
        .Game(UI::GameID::SMB1, DrawSmb1LevelTools);
    UI::RegisterSection("Dev Tools", "RAM", 40).Keywords("memory poke freeze inspector wram").Games(DrawRam);
    UI::RegisterSection("Dev Tools", "Frame Capture", 50)
        .Keywords("capture dump screenshot vram bug report")
        .Common(DrawCaptureCommon)
        .Games(DrawCaptureGame);
}
