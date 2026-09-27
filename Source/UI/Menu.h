#pragma once

#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "UI/GameID.h"

namespace UI {

struct UIContext;

using PageFn = std::function<void(UIContext&)>;
using GamePageFn = std::function<void(UIContext&, GameID)>;

// One entry in a top tab's sidebar. A section has a common page, per-game
// pages, or both:
//
//  - Only a common page: the content area shows it directly, with no game
//    tabs (Settings > Video, say -- nothing about it differs per game).
//  - Per-game pages: the content area shows a tab per game that has one,
//    in kAllGames order, plus an "All Games" tab first if there is also a
//    common page. When the menu opens, the running game's tab is picked.
//
// Sections are built with the fluent calls below from a UI_REGISTER
// function in the file that owns them; nothing else needs editing to add
// one. `order` sorts a tab's sidebar (ties break by name).
class MenuSection {
public:
    MenuSection(std::string tab, std::string name, int order);

    MenuSection& Keywords(std::string words);
    MenuSection& Common(PageFn fn);
    MenuSection& Game(GameID game, PageFn fn);
    // The same page function for several games; it is passed the game.
    MenuSection& Games(GamePageFn fn, std::initializer_list<GameID> games = {GameID::SMB1, GameID::LostLevels,
                                                                             GameID::SMB2, GameID::SMB3});

    const std::string& Tab() const { return tab_; }
    const std::string& Name() const { return name_; }
    int Order() const { return order_; }
    bool HasCommon() const { return static_cast<bool>(common_); }
    bool HasGamePage(GameID game) const;
    bool HasGamePages() const;
    void DrawCommon(UIContext& ctx) const;
    void DrawGame(UIContext& ctx, GameID game) const;
    // `query` must already be lower case.
    bool Matches(std::string_view query) const;

private:
    std::string tab_;
    std::string name_;
    int order_;
    std::string keywords_; // lower case
    PageFn common_;
    GamePageFn games_[5]; // indexed by GameID
};

// Adds a section; the returned reference stays valid for the program's
// life. A tab not in the built-in list (Settings, Enhancements,
// Randomizer, Network, Dev Tools) is appended after them.
MenuSection& RegisterSection(std::string tab, std::string name, int order = 100);

// A floating window the Dev Tools can open: the old debug panels, and the
// tools that are more useful beside the game than inside the paused menu
// (a RAM viewer, the player's live state). Each one's visibility is the
// CVar gDevWindow.<id>, so a window left open comes back next run, and
// every one starts closed on a fresh install.
struct DevWindow {
    std::string id;          // stable, used in the CVar and ImGui's ID
    std::string title;       // shown in the title bar and the Windows page
    std::string description; // one line for the Windows page
    GameID game = GameID::None; // a game-only window says so while that game is not running
    PageFn draw;
    float defaultWidth = 520.0f;
    float defaultHeight = 380.0f;
};
void RegisterDevWindow(DevWindow window);
const std::vector<DevWindow>& DevWindows();
bool IsDevWindowOpen(const std::string& id);
void SetDevWindowOpen(const std::string& id, bool open);

// Registration is deferred to Menu::Init so a registering file never
// depends on static-initialisation order. Use it at namespace scope:
//
//     UI_REGISTER(RegisterVideoSection) {
//         UI::RegisterSection("Settings", "Video", 10).Common([](UI::UIContext& ctx) { ... });
//     }
//
// Files that register must be compiled into the executable itself (they
// are, see CMakeLists.txt), not a static library, or the linker drops them.
using RegisterFn = void (*)();
bool AddRegistrar(RegisterFn fn);
#define UI_REGISTER(fnName)                                                       \
    static void fnName();                                                         \
    [[maybe_unused]] static const bool fnName##Registered_ = ::UI::AddRegistrar(&fnName); \
    static void fnName()

// The full-screen menu overlay (Escape) and the floating dev windows.
class Menu {
public:
    static Menu& Get();

    // Runs every registrar, loads the font and applies the style. Call
    // once, after ImGui and its backends are initialised.
    void Init();
    // Re-applies the style when gUI.Scale changes. Call before NewFrame.
    void UpdateStyle();

    bool IsOpen() const { return open_; }
    void SetOpen(bool open);
    void Toggle() { SetOpen(!open_); }
    // Opens the menu on a given page.
    void OpenAt(std::string_view tab, std::string_view section);

    // F1: hides every dev window (the menu is unaffected).
    bool DevWindowsHidden() const { return devWindowsHidden_; }
    void SetDevWindowsHidden(bool hidden) { devWindowsHidden_ = hidden; }

    // Draws the overlay; nothing when closed.
    void Draw(UIContext& ctx);
    // Draws whichever dev windows are open.
    void DrawDevWindows(UIContext& ctx);

private:
    Menu() = default;
    void DrawTopBar(UIContext& ctx);
    void DrawSidebar(UIContext& ctx, float width);
    void DrawContent(UIContext& ctx);
    std::vector<const MenuSection*> SectionsInTab(std::string_view tab) const;
    std::vector<const MenuSection*> SearchResults() const;
    void SelectTab(const std::string& tab);

    bool initialized_ = false;
    bool open_ = false;
    bool justOpened_ = false;
    bool pickGameTab_ = false;
    bool devWindowsHidden_ = false;
    float appliedScale_ = 0.0f;
    std::string currentTab_;
    const MenuSection* currentSection_ = nullptr;
    char search_[128] = {};
};

} // namespace UI
