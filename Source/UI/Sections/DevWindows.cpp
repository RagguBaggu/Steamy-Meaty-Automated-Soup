// The floating dev windows: the panels that used to be drawn on every
// launch, each now opened from Dev Tools > Windows, plus the tools that are
// most useful beside a running game (the RAM viewer, the player readout).

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Core/Bus.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMAS/Cartridge.h"
#include "UI/GameTools.h"
#include "UI/Menu.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

void DrawPerformance(UI::UIContext& ctx) {
    ImGui::Text("Host: %.3f ms/frame (%.1f FPS), vsync %s", ctx.stats.hostFps > 0.0f ? 1000.0f / ctx.stats.hostFps : 0.0f,
                ctx.stats.hostFps, ctx.stats.vsync ? "on" : "off");
    ImGui::Text("Game clock: %.3f Hz measured (target %.4f Hz)", ctx.stats.measuredGameHz, ctx.stats.targetGameHz);
    ImGui::Text("Game frames this host frame: %d", ctx.stats.gameFramesThisHostFrame);
    ImGui::Text("Game frames run: %llu", static_cast<unsigned long long>(ctx.stats.totalGameFrames));
}

void DrawButtons(uint16_t pad) {
    ImGui::Text("Up=%d Down=%d Left=%d Right=%d Start=%d Select=%d", (pad & Soup::Input::kUp) != 0,
                (pad & Soup::Input::kDown) != 0, (pad & Soup::Input::kLeft) != 0, (pad & Soup::Input::kRight) != 0,
                (pad & Soup::Input::kStart) != 0, (pad & Soup::Input::kSelect) != 0);
    ImGui::Text("A=%d B=%d X=%d Y=%d L=%d R=%d", (pad & Soup::Input::kA) != 0, (pad & Soup::Input::kB) != 0,
                (pad & Soup::Input::kX) != 0, (pad & Soup::Input::kY) != 0, (pad & Soup::Input::kL) != 0,
                (pad & Soup::Input::kR) != 0);
}

void DrawInput(UI::UIContext& ctx) {
    // $4218-$421B, as the games read them: the latch from the last frame.
    for (int player = 0; player < 2; ++player) {
        const uint8_t lo = ctx.bus->Read8(static_cast<uint32_t>(0x4218 + player * 2));
        const uint8_t hi = ctx.bus->Read8(static_cast<uint32_t>(0x4219 + player * 2));
        ImGui::Text("P%d raw ($%04X): $%02X %02X", player + 1, 0x4218 + player * 2, hi, lo);
        DrawButtons(static_cast<uint16_t>((hi << 8) | lo));
        ImGui::Separator();
    }
    UI::Notice("The buttons are bound in Settings > Controls. The latch only updates while the game runs.");
}

void DrawAudio(UI::UIContext& ctx) {
    ImGui::Text("Audio device: %s", ctx.stats.audioDeviceOpen ? "open" : "FAILED TO OPEN (see console)");
    if (ctx.stats.audioDeviceOpen) {
        ImGui::Text("Queued ahead of device: %.1f game frames (target %.0f), playback ratio %.4f",
                    ctx.stats.audioQueuedFrames, ctx.stats.audioTargetQueuedFrames, ctx.stats.audioPlaybackRatio);
    }
    ImGui::TextWrapped("Provider: %s", ctx.stats.haveSpcEngine
                                            ? "SpcSongProvider -- real Snes_Spc core running Assets/Audio/SMAS_SPCEngine.bin"
                                            : "SilentSongProvider (the SPC engine image is missing)");
    ImGui::Text("Runtime sample banks: %s", ctx.stats.haveAudioSampleData ? "loaded" : "NOT loaded");
    ImGui::Text("Ports as the CPU reads them (engine echo): $2140=%02X $2141=%02X $2142=%02X $2143=%02X",
                ctx.bus->Read8(0x2140), ctx.bus->Read8(0x2141), ctx.bus->Read8(0x2142), ctx.bus->Read8(0x2143));
    ImGui::Separator();
    UI::Notice("Manual port writes (ROUTINE_SMAS_PlaySoundEffectsAndMusic mapping: $2142 = music, $2140/$2141/$2143 "
               "= SFX). The engine reacts to port CHANGES, so the same id twice needs a 0 in between -- the game's "
               "own flush handles that; here, write 0 by hand.");
    static uint8_t musicId = 1;
    static uint8_t sfxId = 1;
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputScalar("music id ($2142)", ImGuiDataType_U8, &musicId);
    ImGui::SameLine();
    if (ImGui::Button("Write music port")) {
        ctx.bus->Write8(0x2142, musicId);
    }
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputScalar("SFX id ($2140)", ImGuiDataType_U8, &sfxId);
    ImGui::SameLine();
    if (ImGui::Button("Write SFX port")) {
        ctx.bus->Write8(0x2140, sfxId);
    }
}

void DrawCartridge(UI::UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (!cart) {
        ImGui::TextDisabled("No cartridge (assets not imported).");
        return;
    }
    const uint8_t gameX2 = cart->ActiveGameX2();
    const UI::GameID game = UI::GameIDFromGameX2(gameX2);
    ImGui::Text("RAM_SMAS_Global_CurrentGameX2 ($7FFF00) = %u -> %s", gameX2,
                game == UI::GameID::None ? "SMAS shell" : UI::GameTabName(game));
    ImGui::Separator();
    Games::SMAS::Boot& shell = cart->Shell();
    ImGui::Text("Shell: frame counter %u, game mode %u", shell.FrameCounter(), shell.GameMode());
    ImGui::Text("Shell P1 held=$%04X pressed=$%04X  P2 held=$%04X pressed=$%04X", shell.HeldP1(), shell.PressedP1(),
                shell.HeldP2(), shell.PressedP2());
    switch (game) {
        case UI::GameID::SMB1: {
            const Games::SMB1::Game& g = cart->Smb1();
            ImGui::Text("SMB1: frame counter $%02X, game mode %u, state %u, world %u, level %u", g.FrameCounter(),
                        g.GameMode(), g.CurrentState(), g.CurrentWorld(), g.CurrentLevel());
            break;
        }
        case UI::GameID::LostLevels: {
            const Games::SMBLL::Game& g = cart->Smbll();
            ImGui::Text("SMBLL: frame counter $%02X, game mode %u, state %u, world %u, level %u", g.FrameCounter(),
                        g.GameMode(), g.CurrentState(), g.CurrentWorld(), g.CurrentLevel());
            break;
        }
        case UI::GameID::SMB2: {
            const Games::SMB2U::Game& g = cart->Smb2u();
            ImGui::Text("SMB2U: frames %llu, VBlanks %llu, NMI %s, fiber stack high-water %zu bytes", g.FrameCount(),
                        g.VBlankCount(), g.NmiEnabled() ? "on" : "off", g.FiberStackHighWater());
            ImGui::Text("Stubs reached: %zu", g.StubsHit().size());
            for (const std::string& stub : g.StubsHit()) {
                ImGui::BulletText("%s", stub.c_str());
            }
            break;
        }
        case UI::GameID::SMB3: {
            const Games::SMB3::Game& g = cart->Smb3();
            ImGui::Text("SMB3: frames %llu, VBlanks %llu, IRQs %llu, NMI %s, fiber stack high-water %zu bytes",
                        g.FrameCount(), g.VBlankCount(), g.IrqCount(), g.NmiEnabled() ? "on" : "off",
                        g.FiberStackHighWater());
            ImGui::Text("Stubs reached: %zu", g.StubsHit().size());
            for (const std::string& stub : g.StubsHit()) {
                ImGui::BulletText("%s", stub.c_str());
            }
            break;
        }
        case UI::GameID::None: break;
    }
}

void DrawPpuRegisters(UI::UIContext& ctx) {
    const Soup::PPU::DebugBGConfig cfg = ctx.ppu->DebugBG();
    ImGui::Text("BGMODE $%02X (mode %u%s)  OBSEL $%02X", cfg.bgMode, cfg.bgMode & 0x07,
                (cfg.bgMode & 0x08) ? ", BG3 priority" : "", cfg.obsel);
    ImGui::Text("TM $%02X  TS $%02X  CGWSEL $%02X  CGADSUB $%02X", cfg.mainScreen, cfg.subScreen, cfg.cgwsel, cfg.cgadsub);
    ImGui::Text("W12SEL $%02X  W34SEL $%02X  WOBJSEL $%02X  WBGLOG $%02X  WOBJLOG $%02X", cfg.w2123, cfg.w2124, cfg.w2125,
                cfg.bgWindowLogic, cfg.objColorWindowLogic);
    ImGui::Text("Window 1 %02X-%02X  Window 2 %02X-%02X", cfg.win1Left, cfg.win1Right, cfg.win2Left, cfg.win2Right);
    if (ImGui::BeginTable("bgs", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("BG");
        ImGui::TableSetupColumn("SC");
        ImGui::TableSetupColumn("NBA");
        ImGui::TableSetupColumn("HOFS");
        ImGui::TableSetupColumn("VOFS");
        ImGui::TableHeadersRow();
        for (int b = 0; b < 4; ++b) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("BG%d", b + 1);
            ImGui::TableNextColumn();
            ImGui::Text("$%02X", cfg.sc[b]);
            ImGui::TableNextColumn();
            ImGui::Text("$%X", (cfg.nba[b / 2] >> ((b % 2) * 4)) & 0x0F);
            ImGui::TableNextColumn();
            ImGui::Text("$%04X", cfg.hofs[b]);
            ImGui::TableNextColumn();
            ImGui::Text("$%04X", cfg.vofs[b]);
        }
        ImGui::EndTable();
    }
}

// A hex view of all 128 KB of WRAM. Bytes that changed since the previous
// draw are highlighted; clicking one selects it for editing.
void DrawRamViewer(UI::UIContext& ctx) {
    static char gotoText[8] = "0000";
    static int selected = -1;
    static std::vector<uint8_t> previous(0x20000, 0);
    static int scrollToRow = -1;

    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::InputText("Go to", gotoText, sizeof(gotoText),
                         ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
        selected = static_cast<int>(std::strtoul(gotoText, nullptr, 16) & 0x1FFFF);
        scrollToRow = selected / 16;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("WRAM offset ($7E0000 + offset)");
    if (selected >= 0) {
        uint8_t value = UI::PeekWram(ctx, static_cast<uint32_t>(selected));
        ImGui::SetNextItemWidth(70.0f);
        char label[32];
        std::snprintf(label, sizeof(label), "$%02X:%04X", 0x7E + (selected >> 16), selected & 0xFFFF);
        if (ImGui::InputScalar(label, ImGuiDataType_U8, &value, nullptr, nullptr, "%02X",
                               ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
            UI::PokeWram(ctx, static_cast<uint32_t>(selected), value);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Freeze")) {
            UI::RamFreezes().push_back({static_cast<uint32_t>(selected), value, true});
        }
    }

    const UI::GameTools* tools = UI::ToolsFor(ctx.ActiveGame());
    std::vector<UI::WatchVar> watches = tools ? tools->Watches() : std::vector<UI::WatchVar>{};

    ImGui::BeginChild("##hex", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
    if (scrollToRow >= 0) {
        ImGui::SetScrollY(scrollToRow * rowHeight);
        scrollToRow = -1;
    }
    const float byteWidth = ImGui::CalcTextSize("FF ").x;
    ImGuiListClipper clipper;
    clipper.Begin(0x20000 / 16, rowHeight);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int base = row * 16;
            ImGui::TextDisabled("%02X:%04X", 0x7E + (base >> 16), base & 0xFFFF);
            for (int i = 0; i < 16; ++i) {
                const int offset = base + i;
                const uint8_t value = UI::PeekWram(ctx, static_cast<uint32_t>(offset));
                ImGui::SameLine(0.0f, i == 8 ? byteWidth * 0.5f : 0.0f);
                const bool changed = value != previous[static_cast<size_t>(offset)];
                previous[static_cast<size_t>(offset)] = value;
                char text[8];
                std::snprintf(text, sizeof(text), "%02X##%d", value, offset);
                ImGui::PushStyleColor(ImGuiCol_Text, changed ? ImVec4(1.0f, 0.85f, 0.3f, 1.0f)
                                                             : (value == 0 ? ImVec4(0.55f, 0.55f, 0.6f, 1.0f)
                                                                           : ImVec4(1.0f, 1.0f, 1.0f, 1.0f)));
                if (ImGui::Selectable(text, selected == offset, ImGuiSelectableFlags_None,
                                      ImVec2(byteWidth * 0.8f, 0.0f))) {
                    selected = offset;
                    std::snprintf(gotoText, sizeof(gotoText), "%04X", offset);
                }
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) {
                    for (const UI::WatchVar& w : watches) {
                        if (static_cast<uint32_t>(offset) >= w.address &&
                            static_cast<uint32_t>(offset) < w.address + w.size) {
                            UI::Tooltip(w.name);
                            break;
                        }
                    }
                }
            }
        }
    }
    ImGui::EndChild();
}

void DrawPlayerState(UI::UIContext& ctx) {
    const UI::GameID game = ctx.ActiveGame();
    const UI::GameTools* tools = UI::ToolsFor(game);
    if (!tools) {
        ImGui::TextDisabled("No game running (the SMAS shell has no player).");
        return;
    }
    ImGui::Text("%s -- %s", UI::GameTabName(game), tools->PlayerActive(ctx) ? "normal play" : "not in normal play");
    bool noClip = UI::NoClipEnabled();
    if (ImGui::Checkbox("NoClip", &noClip)) {
        UI::SetNoClipEnabled(noClip);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(D-pad moves, hold Y for speed)");
    if (ImGui::BeginTable("live", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        for (const UI::WatchVar& var : tools->Watches()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(var.name);
            ImGui::TableNextColumn();
            char bytes[16] = {};
            int used = 0;
            for (uint8_t i = 0; i < var.size && used < 12; ++i) {
                used += std::snprintf(bytes + used, sizeof(bytes) - used, "%02X ", UI::PeekWram(ctx, var.address + i));
            }
            ImGui::TextUnformatted(bytes);
        }
        ImGui::EndTable();
    }
}

void DrawEmulation(UI::UIContext& ctx) {
    ImGui::Checkbox("Paused", &ctx.emulation.paused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!ctx.emulation.paused);
    if (ImGui::Button("Step 1")) {
        ctx.emulation.stepFrames += 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step 10")) {
        ctx.emulation.stepFrames += 10;
    }
    ImGui::EndDisabled();
    ImGui::Text("Game frames run: %llu", static_cast<unsigned long long>(ctx.stats.totalGameFrames));
}

// The synthetic PPU pattern's toggles and expected pixel readouts (the old
// "Synthetic PPU test pattern debug" panel).
void DrawSyntheticPattern(UI::UIContext& ctx) {
    if (!ctx.syntheticPatternActive) {
        ImGui::TextDisabled("Only meaningful while the synthetic pattern is on screen.");
        if (ImGui::Button("Show the synthetic pattern") && ctx.showSyntheticPattern) {
            ctx.showSyntheticPattern();
        }
        return;
    }
    ImGui::TextUnformatted("Red bars = BG1 (transparent gaps), blue = BG2, yellow = BG3, white sprite at (100,50).");
    UI::SyntheticPatternToggles& t = ctx.synthetic;
    ImGui::Checkbox("BGMODE bit3: BG3 priority tiles draw above BG1/BG2", &t.bg3PriorityOnTop);
    ImGui::Checkbox("Mode 7 (identity matrix, cyan tile at map origin)", &t.mode7);
    ImGui::Checkbox("HDMA: shear BG1 via per-scanline BG1HOFS = Y", &t.hdma);
    ImGui::Checkbox("Mosaic: 8px blocks on BG1", &t.mosaic);
    ImGui::Checkbox("Window: hide BG1 for x<128", &t.window);
    ImGui::Checkbox("Color math: add fixed blue into the winning layer", &t.colorMath);
    ImGui::Checkbox("Mode 7 EXTBG: enable BG2 tile at (8,192)", &t.extBG);
    if (!ctx.framebuffer) {
        return;
    }
    const uint32_t* fb = ctx.framebuffer;
    auto at = [&](int x, int y) { return fb[y * Soup::PPU::kScreenWidth + x]; };
    for (int group = 0; group < 4; ++group) {
        const int base = group * 4;
        ImGui::Text("row0 x=%2d..%2d: $%08X $%08X $%08X $%08X", base, base + 3, fb[base], fb[base + 1], fb[base + 2],
                    fb[base + 3]);
    }
    ImGui::Text("sprite (100,50) inside=$%08X  left-edge(99,50)=$%08X  right-edge(108,50)=$%08X", at(100, 50),
                at(99, 50), at(108, 50));
    ImGui::Text("mode7 tile(3,195)=$%08X (expect cyan $FFFFFF00)  outside(20,20)=$%08X (expect backdrop $FF000000)",
                at(3, 195), at(20, 20));
    ImGui::Text("hdma (0,0)=$%08X  (0,5)=$%08X -- with HDMA on, (0,5) should differ from (0,0)", at(0, 0), at(0, 5));
    ImGui::Text("mosaic (4,0)=$%08X -- expect red $FF0000FF once enabled (was blue $FFFF0000)", at(4, 0));
    ImGui::Text("window (0,0)=$%08X (expect blue once enabled)  (200,0)=$%08X (expect unaffected)", at(0, 0), at(200, 0));
    ImGui::Text("colormath (0,0)=$%08X (expect magenta $FFFF00FF once enabled)", at(0, 0));
    ImGui::Text("extbg (11,195)=$%08X (needs Mode 7 + EXTBG; expect magenta $FFFF00FF, else backdrop)", at(11, 195));
    ImGui::Text("scanline limit: accepted sprite1 (0,63)=$%08X (expect white)", at(0, 63));
    // x=134 is in sprite 33's span [128,136) but outside sprite 32's [124,132).
    ImGui::Text("scanline limit: dropped sprite33 (134,63)=$%08X (expect BG1 red, NOT white)", at(134, 63));
    ImGui::Text("$213E status = $%02X (expect bit6/range-over set: $40-$7F range)", ctx.bus->Read8(0x213E));
}

} // namespace

UI_REGISTER(RegisterDevWindows) {
    UI::RegisterDevWindow({"perf", "Performance", "host frame rate and the game clock", UI::GameID::None,
                           DrawPerformance, 420.0f, 130.0f});
    UI::RegisterDevWindow({"emulation", "Emulation", "pause and frame-step with the menu closed", UI::GameID::None,
                           DrawEmulation, 320.0f, 110.0f});
    UI::RegisterDevWindow({"input", "Input Viewer", "both controllers' latched state", UI::GameID::None, DrawInput,
                           460.0f, 240.0f});
    UI::RegisterDevWindow({"audio", "Audio / APU", "the sound engine, its ports, manual port writes",
                           UI::GameID::None, DrawAudio, 560.0f, 280.0f});
    UI::RegisterDevWindow({"cartridge", "Cartridge State", "what $7FFF00 says is running, and that module's state",
                           UI::GameID::None, DrawCartridge, 560.0f, 260.0f});
    UI::RegisterDevWindow({"ppu", "PPU Registers", "BG modes, screens, scroll, colour math and windows",
                           UI::GameID::None, DrawPpuRegisters, 480.0f, 300.0f});
    UI::RegisterDevWindow({"ram", "RAM Viewer", "all of WRAM in hex, with editing and freezes", UI::GameID::None,
                           DrawRamViewer, 560.0f, 520.0f});
    UI::RegisterDevWindow({"player", "Player State", "the running game's player, live", UI::GameID::None,
                           DrawPlayerState, 380.0f, 460.0f});
    UI::RegisterDevWindow({"synthetic", "PPU Test Pattern", "toggles and readouts for the synthetic pattern",
                           UI::GameID::None, DrawSyntheticPattern, 640.0f, 460.0f});
}
