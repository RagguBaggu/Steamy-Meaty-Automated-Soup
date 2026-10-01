// The level and overworld editor (docs/EDITOR_PLAN.md), its own program
// beside the port: the same Assets/ folder, the same machine
// (Platform/Machine.h) and the same window code (Platform/Host.h).
//
// E1, step 1: the shell and in-editor play. A list of every level of SMB1,
// The Lost Levels and SMB3 on the left; F5 (or a level's Play) plays the
// selected one right here, on the editor's own machine, with sound; R starts
// it again; Esc comes back to editing. Each end of a test (cleared, a boss
// beaten, a death) is listed with its time. The editor writes nothing: no
// saves, no settings, no ImGui layout file.
//
// `--self-test` drives that same path with no input and a hidden window: in
// each game it plays the first level, waits for the player to be in control
// with a picture on screen, kills him and requires the death to be listed,
// retries, and comes back to editing. Exit 1 on a failure.

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Assets/AssetManifest.h"
#include "Assets/AssetStore.h"
#include "Assets/RomImporter.h"
#include "Games/SMAS/Cartridge.h"
#include "Packs/PlaySpec.h"
#include "Platform/Host.h"
#include "Platform/Machine.h"
#include "Randomizer/Catalog.h"

namespace {

// The games the editor edits (E8 adds SMB2), in the randomizer's numbering.
struct EditorGame {
    uint8_t index;    // Randomizer::Levels(index)
    const char* name; // the tab
    const char* spec; // Packs::ParsePlaySpec's game
};
constexpr std::array<EditorGame, 3> kGames = {{
    {0, "Super Mario Bros.", "smb1"},
    {1, "The Lost Levels", "smbll"},
    {3, "Super Mario Bros. 3", "smb3"},
}};

// "1-1", with The Lost Levels' worlds 10-13 as A-D.
std::string LevelName(uint8_t game, const Randomizer::LevelEntry& entry) {
    std::string world = std::to_string(entry.world + 1);
    if (game == 1 && entry.world >= 9) world = std::string(1, static_cast<char>('A' + entry.world - 9));
    return world + "-" + std::to_string(entry.level + 1);
}

// What Packs::ParsePlaySpec takes for a catalogue level: SMB3's by its map
// panel, the others by world and level.
std::string PlaySpecFor(const EditorGame& game, const Randomizer::LevelEntry& entry) {
    if (game.index == 3) {
        char text[24];
        std::snprintf(text, sizeof text, "smb3:#%04X", entry.id);
        return text;
    }
    return std::string(game.spec) + ":" + LevelName(game.index, entry);
}

const char* KindName(const Randomizer::LevelEntry& entry) {
    switch (entry.kind) {
        case Randomizer::LevelKind::MidBoss: return "fortress";
        case Randomizer::LevelKind::WorldBoss: return entry.theme == Randomizer::Theme::Castle ? "castle" : "boss";
        default: break;
    }
    switch (entry.theme) {
        case Randomizer::Theme::Underground: return "underground";
        case Randomizer::Theme::Underwater: return "underwater";
        case Randomizer::Theme::Athletic: return "athletic";
        case Randomizer::Theme::Castle: return "castle";
        default: return "overworld";
    }
}

const char* ResultName(Games::ForeignResult result) {
    switch (result) {
        case Games::ForeignResult::Cleared: return "Cleared";
        case Games::ForeignResult::ClearedBoss: return "Cleared (boss)";
        case Games::ForeignResult::Died: return "Died";
        case Games::ForeignResult::Quit: return "Quit";
        default: return "?";
    }
}

struct TestLine {
    std::string level;
    Games::ForeignResult result;
    double seconds;
};

} // namespace

int main(int argc, char** argv) {
    // `--rom <path>`: import the assets from that ROM first when any are
    // missing, as the port's own `--rom` does.
    const char* romPathArg = nullptr;
    bool selfTest = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--rom") == 0 && i + 1 < argc) romPathArg = argv[++i];
        if (std::strcmp(argv[i], "--self-test") == 0) selfTest = true;
    }

    Platform::HostWindow host;
    if (!host.Open("SMAS Level Editor v" SMASPORT_VERSION, 1440, 840, selfTest)) {
        return 1;
    }
    SDL_GL_SetSwapInterval(1); // vsync paces the loop; the game keeps its own clock below
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // a fixed layout: nothing to remember
    ImGui::StyleColorsDark();

    Platform::Machine machine;
    machine.bus.AllocateSRAM(0x2000); // never saved: a test puts back what it changes anyway
    Assets::AssetStore assets("Assets");
    Platform::GameAssets gameAssets;
    std::string assetsError;
    if (romPathArg && !assets.MissingEntries().empty()) {
        for (const std::string& message : Assets::ImportRomFile(romPathArg, assets.Root()).messages) {
            SDL_Log("Import ROM: %s", message.c_str());
        }
    }
    const bool assetsReady = Platform::LoadGameAssets(assets, machine, gameAssets, assetsError);
    std::optional<Games::SMAS::Cartridge> cart;
    if (assetsReady) {
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame(); // a frame of the shell, as the port's cartridge has had before a test
    } else {
        SDL_Log("Assets not ready: %s", assetsError.c_str());
    }

    Platform::AudioOut audio;
    if (!selfTest) audio.Open();
    Platform::PictureTexture picture;
    picture.Create();
    std::array<uint32_t, Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight> framebuffer{};

    int gameTab = 0;
    int selected = 0;               // in Randomizer::Levels(kGames[gameTab].index)
    bool playing = false;           // the viewport shows the game and the pads drive it
    std::string playingName;        // "SMB1 1-2"
    std::optional<Games::ForeignRequest> playingRequest;
    std::vector<TestLine> results;  // newest last
    std::string status;

    auto Play = [&](const EditorGame& game, const Randomizer::LevelEntry& entry) {
        if (!cart) return;
        std::string error;
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(PlaySpecFor(game, entry), error);
        if (!request) {
            status = "Can't play it: " + error;
            return;
        }
        cart->StartTestLevel(request->gameX2, request->start);
        playingRequest = request;
        playingName = std::string(game.spec) + " " + LevelName(game.index, entry);
        playing = true;
        status.clear();
    };
    auto Retry = [&]() {
        if (cart && playingRequest) cart->StartTestLevel(playingRequest->gameX2, playingRequest->start);
    };
    // Back to editing: the test dropped with a fresh power-on, so nothing of
    // it carries into the next.
    auto StopPlaying = [&]() {
        playing = false;
        if (cart) {
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
        }
    };

    // One game frame while playing: the pads (`pads`: the keyboard and
    // gamepads; else released), the cartridge, its audio, and each end of the
    // test into the list. The pause menu's END (or X/Y) ends the testing:
    // back to editing.
    auto GameFrame = [&](bool pads) {
        if (pads) {
            machine.input.Poll();
        } else {
            machine.input.DebugSetState(0, 0);
            machine.input.DebugSetState(1, 0);
        }
        cart->RunFrame();
        audio.PumpFrame(machine.apu);
        for (const auto& test : cart->TakeTestResults()) {
            results.push_back({playingName, test.result, static_cast<double>(test.frames) / Platform::kSnesFrameHz});
        }
        if (!cart->Testing()) StopPlaying();
    };

    if (selfTest) {
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
            if (!ok) ++failures;
        };
        check(assetsReady, "the assets load" + (assetsReady ? std::string() : " (" + assetsError + ")"));
        for (const EditorGame& game : kGames) {
            if (!cart) break;
            const std::span<const Randomizer::LevelEntry> levels = Randomizer::Levels(game.index);
            if (levels.empty()) {
                check(false, std::string(game.name) + ": the catalogue lists its levels");
                continue;
            }
            Play(game, levels[0]);
            const bool started = playing && playingRequest && cart->ActiveGameX2() == playingRequest->gameX2;
            // Each frame's picture, as the viewport shows it; `lit` is the most
            // pixels other than black on any one of them. (Not the last frame's:
            // SMB1 puts the player in control while the screen is still dark
            // between the preview's fade-out and the level's fade-in.)
            int inControlAt = -1;
            size_t lit = 0;
            for (int f = 0; f < 4000 && playing && inControlAt < 0; ++f) {
                GameFrame(false);
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                lit = std::max(lit, static_cast<size_t>(std::count_if(framebuffer.begin(), framebuffer.end(), [](uint32_t px) {
                                   return (px & 0x00FFFFFFu) != 0;
                               })));
                if (cart->KillForDeathLink()) inControlAt = f; // in control: and now dying
            }
            const size_t before = results.size();
            for (int f = 0; f < 2000 && playing && results.size() == before; ++f) GameFrame(false);
            const bool died = results.size() > before && results.back().result == Games::ForeignResult::Died;
            Retry();
            for (int f = 0; f < 120 && playing; ++f) GameFrame(false);
            const bool retried = playing && cart->Testing() && cart->ActiveGameX2() == playingRequest->gameX2;
            StopPlaying();
            const bool back = !playing && cart && !cart->Testing() && cart->ActiveGameX2() == 0;
            char what[256];
            std::snprintf(what, sizeof what,
                          "%s %s: plays in the editor (in control after %d frames, %zu pixels lit), the death is "
                          "listed, R starts it again, Esc comes back",
                          game.name, LevelName(game.index, levels[0]).c_str(), inControlAt, lit);
            check(started && inControlAt >= 0 && lit > 1000 && died && retried && back, what);
        }
        std::printf("\nEDITOR SELF-TEST: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures,
                    failures == 1 ? "" : "s");
        picture.Destroy();
        host.Close();
        return failures ? 1 : 0;
    }

    const Uint64 perfFrequency = SDL_GetPerformanceFrequency();
    const double gameFramePeriodSec = 1.0 / Platform::kSnesFrameHz;
    Uint64 lastTick = SDL_GetPerformanceCounter();
    double accumulator = 0.0;

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(host.Window()))) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !io.WantTextInput) {
                const SDL_Keycode key = event.key.key;
                const std::span<const Randomizer::LevelEntry> levels = Randomizer::Levels(kGames[gameTab].index);
                if (key == SDLK_F5 && !playing && selected < static_cast<int>(levels.size())) {
                    Play(kGames[gameTab], levels[static_cast<size_t>(selected)]);
                } else if (key == SDLK_ESCAPE && playing) {
                    StopPlaying();
                } else if (key == SDLK_R && playing) {
                    Retry();
                }
            }
        }

        // The game, at the SNES's own rate, only while playing.
        const Uint64 now = SDL_GetPerformanceCounter();
        const double delta = static_cast<double>(now - lastTick) / static_cast<double>(perfFrequency);
        lastTick = now;
        int framesRun = 0;
        if (playing && cart) {
            accumulator += std::min(delta, 0.25);
            while (accumulator >= gameFramePeriodSec && framesRun < 4 && playing) {
                GameFrame(!io.WantTextInput);
                accumulator -= gameFramePeriodSec;
                ++framesRun;
            }
            if (framesRun == 4) accumulator = 0.0;
        } else {
            accumulator = 0.0;
        }
        if (framesRun > 0) {
            machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
            picture.Upload(framebuffer.data());
        }

        host.NewFrame();
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        constexpr float kListWidth = 360.0f;

        // The level list.
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(ImVec2(kListWidth, vp->WorkSize.y));
        ImGui::Begin("Levels", nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoTitleBar);
        if (!assetsReady) {
            ImGui::TextWrapped("The game's assets aren't imported yet (%s). Run the port once and import your "
                               "ROM, or start the editor with --rom <path>.",
                               assetsError.c_str());
        }
        ImGui::BeginDisabled(playing);
        if (ImGui::BeginTabBar("games")) {
            for (int g = 0; g < static_cast<int>(kGames.size()); ++g) {
                if (ImGui::BeginTabItem(kGames[g].spec)) {
                    if (gameTab != g) selected = 0;
                    gameTab = g;
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        ImGui::TextDisabled("%s", kGames[gameTab].name);
        const std::span<const Randomizer::LevelEntry> levels = Randomizer::Levels(kGames[gameTab].index);
        ImGui::BeginChild("list", ImVec2(0, -260.0f), ImGuiChildFlags_Borders);
        for (size_t i = 0; i < levels.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::SmallButton("Play")) {
                selected = static_cast<int>(i);
                Play(kGames[gameTab], levels[i]);
            }
            ImGui::SameLine();
            const std::string label = LevelName(kGames[gameTab].index, levels[i]) + "  " + KindName(levels[i]);
            if (ImGui::Selectable(label.c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndDisabled();

        ImGui::SeparatorText("Tests");
        ImGui::BeginChild("results", ImVec2(0, -60.0f), ImGuiChildFlags_Borders);
        for (const TestLine& line : results) {
            ImGui::Text("%s: %s after %.1f s", line.level.c_str(), ResultName(line.result), line.seconds);
        }
        if (!results.empty() && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
        ImGui::TextDisabled(playing ? "Esc: back to editing   R: start again" : "F5: play the selected level");
        ImGui::End();

        // The viewport: the game while playing, otherwise what will be the
        // level canvas (E1 step 3).
        const ImVec2 viewPos(vp->WorkPos.x + kListWidth, vp->WorkPos.y);
        const ImVec2 viewSize(vp->WorkSize.x - kListWidth, vp->WorkSize.y);
        if (playing) {
            ImVec2 topLeft, bottomRight;
            Platform::PictureRect(viewPos, viewSize, 0, true, topLeft, bottomRight);
            ImGui::GetBackgroundDrawList()->AddImage(picture.Id(), topLeft, bottomRight);
        } else {
            const char* text = "Pick a level and press F5 to play it here.\nThe level canvas comes in E1's step 3.";
            const ImVec2 size = ImGui::CalcTextSize(text);
            ImGui::GetBackgroundDrawList()->AddText(
                ImVec2(viewPos.x + (viewSize.x - size.x) * 0.5f, viewPos.y + (viewSize.y - size.y) * 0.5f),
                IM_COL32(170, 170, 170, 255), text);
        }

        ImGui::Render();
        host.Present();
        // Without a game frame due, rest a display frame's worth.
        if (framesRun == 0 && !playing) SDL_DelayNS(16'000'000);
    }

    picture.Destroy();
    audio.Close();
    host.Close();
    return 0;
}
