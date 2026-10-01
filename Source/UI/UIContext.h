#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Games/Common/LevelSource.h"
#include "UI/GameID.h"

struct SDL_Window;

namespace Soup {
class Bus;
class PPU;
class APU;
class Input;
} // namespace Soup

namespace Games::SMAS {
class Cartridge;
class SaveData;
} // namespace Games::SMAS

namespace Packs {
class Installed;
}

namespace UI {

// Numbers the platform measures every host frame, for the pages and
// windows that show them. Written by Source/Platform/main.cpp only.
struct AppStats {
    float hostFps = 0.0f;
    bool vsync = false;
    double measuredGameHz = 0.0;
    double targetGameHz = 0.0;
    int gameFramesThisHostFrame = 0;
    uint64_t totalGameFrames = 0;
    bool audioDeviceOpen = false;
    double audioQueuedFrames = 0.0;
    double audioTargetQueuedFrames = 0.0;
    float audioPlaybackRatio = 1.0f;
    bool haveSpcEngine = false;
    bool haveAudioSampleData = false;
};

// Where the asset import stands (Source/Assets): the game does not start
// until every manifest entry is on disk.
struct AssetStatus {
    bool ready = false;
    size_t missing = 0;
    size_t total = 0;
    std::string error;
    std::string importLog;
};

// The synthetic PPU test pattern's register toggles; the platform applies
// them every frame while that pattern is on screen (see
// Source/Platform/SyntheticPattern.h).
struct SyntheticPatternToggles {
    bool bg3PriorityOnTop = false;
    bool mode7 = false;
    bool hdma = false;
    bool mosaic = false;
    bool window = false;
    bool colorMath = false;
    bool extBG = false;
};

// Emulation control the Dev Tools own and the platform's game clock
// obeys. Not persisted: a paused game must never survive a restart.
struct EmulationControl {
    bool paused = false;
    int stepFrames = 0; // frames still to run while paused
};

// Everything a menu page or a dev window can see and do. One instance,
// owned by the platform and handed to every draw call, so the UI never
// reaches for globals and the platform never reaches into the UI.
struct UIContext {
    Soup::Bus* bus = nullptr;
    Soup::PPU* ppu = nullptr;
    Soup::APU* apu = nullptr;
    Soup::Input* input = nullptr;
    SDL_Window* window = nullptr;
    std::optional<Games::SMAS::Cartridge>* cart = nullptr;
    // Save/ and the active save mode (Normal, Randomizer, Archipelago) with
    // its randomizer records; see UI/SaveModes.h.
    Games::SMAS::SaveData* saveData = nullptr;
    // The content pack installed on the bus (Source/Packs/, docs/EDITOR_PLAN.md
    // §5; the app's --pack), whose levels ApplyGameOptions hands each game.
    // Null: none, the faithful path.
    std::shared_ptr<const Packs::Installed> pack;
    // Where each save file left the pack's SMB3 maps (Packs/MapProgress.h),
    // and the folder that file lives in (the pack's Custom save set).
    std::array<std::optional<Games::Smb3MapProgress>, 4> packMapProgress;
    std::filesystem::path packSaveDir;
    // Which pack that is: its folder under Packs/ (the Packs tab's choice,
    // kept in the CVar gPacks.Active), or the --pack path; empty: none.
    std::string packSource;
    // The Packs tab's last word to the player: a pack dropped on the window
    // and added, or why it was not.
    std::string packNotice;
    // An imported asset by manifest name, or nullptr (before the import).
    std::function<const std::vector<uint8_t>*(const char* name)> findAsset;
    // The last rendered picture: 256x224 pixels, byte order R G B A.
    const uint32_t* framebuffer = nullptr;
    // Where the game picture is drawn in the window this frame (pixels).
    float pictureMinX = 0.0f, pictureMinY = 0.0f, pictureMaxX = 0.0f, pictureMaxY = 0.0f;
    // A texture of `rgba` (w x h, byte order R G B A, nearest filtering) for
    // ImGui to draw -- an ImTextureID; 0 when it cannot be made.
    std::function<uint64_t(const uint32_t* rgba, int w, int h)> makeTexture;

    AppStats stats;
    AssetStatus assets;
    bool syntheticPatternActive = false;
    SyntheticPatternToggles synthetic;
    EmulationControl emulation;

    // Actions only the platform can take.
    std::function<void()> restartAtTitle;
    std::function<void()> restartAtGameSelect;
    std::function<void()> showSyntheticPattern;
    std::function<void()> requestQuit;
    // Imports assets from the ROM at romPath; the result lands in `assets`.
    std::function<void()> importRom;
    // Opens the native file dialog; the chosen path lands in romPath.
    std::function<void()> browseForRom;
    // Uses the pack in Packs/<folder> from now on (empty: none) -- installed
    // on the bus, then the cartridge restarted, as a pack must be in place
    // before anything copies the ROM. Remembered across runs.
    std::function<void(const std::string& folder)> setActivePack;
    // Counts installs, so a page showing the pack can tell it was reloaded.
    uint32_t packGeneration = 0;
    // Live reload (docs/EDITOR_PLAN.md §4): the pack changed on disk while a
    // Custom-mode game was playing it; DrawPackReloadNotice offers
    // reloadPack, which restarts at the title with the new pack.
    bool packReloadPending = false;
    std::function<void()> reloadPack;
    char romPath[1024] = {};

    // The cartridge, or nullptr before the assets are imported.
    Games::SMAS::Cartridge* Cart() const;
    // What $7FFF00 says is running (None for the shell or no cartridge).
    GameID ActiveGame() const;
};

} // namespace UI
