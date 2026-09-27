#include "UI/Menu.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <deque>
#include <filesystem>

#include "UI/CVar.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace UI {
namespace {

// The top bar's categories, in order. RegisterSection appends any other.
const char* const kBuiltInTabs[] = {"Settings", "Enhancements", "Randomizer", "Network", "Dev Tools"};

struct Registry {
    std::deque<MenuSection> sections; // deque: RegisterSection hands out references
    std::vector<std::string> tabs{std::begin(kBuiltInTabs), std::end(kBuiltInTabs)};
    std::vector<DevWindow> devWindows;
    std::vector<RegisterFn> registrars;
};

Registry& GetRegistry() {
    static Registry registry;
    return registry;
}

std::string ToLower(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// SoH's look: flat blue controls on a dark, see-through backdrop.
constexpr ImVec4 kBlue(0.00f, 0.25f, 0.80f, 1.00f);
constexpr ImVec4 kBlueHover(0.12f, 0.38f, 0.95f, 1.00f);
constexpr ImVec4 kBlueActive(0.00f, 0.18f, 0.62f, 1.00f);
constexpr ImVec4 kRed(0.62f, 0.05f, 0.05f, 1.00f);
constexpr ImVec4 kRedHover(0.80f, 0.12f, 0.12f, 1.00f);
constexpr ImVec4 kRunningGreen(0.45f, 0.95f, 0.50f, 1.00f);

void BuildStyle(float scale) {
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    style.WindowRounding = 4.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.PopupRounding = 3.0f;
    style.ScrollbarRounding = 3.0f;
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.WindowPadding = ImVec2(10.0f, 10.0f);
    style.ButtonTextAlign = ImVec2(0.5f, 0.5f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.06f, 0.11f, 0.95f);
    c[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.07f, 0.13f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.30f, 0.34f, 0.50f, 0.50f);
    c[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.12f, 0.30f, 0.90f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.12f, 0.20f, 0.45f, 0.90f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.14f, 0.26f, 0.60f, 0.90f);
    c[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.06f, 0.16f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.00f, 0.16f, 0.50f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab] = kBlueHover;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.40f, 0.60f, 1.00f, 1.00f);
    c[ImGuiCol_Button] = kBlue;
    c[ImGuiCol_ButtonHovered] = kBlueHover;
    c[ImGuiCol_ButtonActive] = kBlueActive;
    c[ImGuiCol_Header] = ImVec4(0.00f, 0.25f, 0.80f, 0.55f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.12f, 0.38f, 0.95f, 0.80f);
    c[ImGuiCol_HeaderActive] = kBlue;
    c[ImGuiCol_Separator] = ImVec4(0.40f, 0.44f, 0.60f, 0.60f);
    c[ImGuiCol_Tab] = ImVec4(0.00f, 0.17f, 0.52f, 1.00f);
    c[ImGuiCol_TabHovered] = kBlueHover;
    c[ImGuiCol_TabSelected] = kBlue;
    c[ImGuiCol_TabSelectedOverline] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    c[ImGuiCol_TabDimmed] = ImVec4(0.00f, 0.12f, 0.36f, 1.00f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.00f, 0.20f, 0.62f, 1.00f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.06f, 0.12f, 0.32f, 1.00f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.04f);
    c[ImGuiCol_NavCursor] = ImVec4(1.00f, 1.00f, 1.00f, 0.90f);

    style.ScaleAllSizes(scale);
    style.FontScaleMain = scale;
    ImGui::GetStyle() = style;
}

// A top-bar or sidebar entry: filled blue when selected, text only when
// not, so the current page reads at a glance.
bool NavButton(const char* label, bool selected, const ImVec2& size = ImVec2(0.0f, 0.0f)) {
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? kBlue : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected ? kBlue : ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kBlueActive);
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return pressed;
}

bool DangerButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button, kRed);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kRedHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kRed);
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return pressed;
}

float ButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

} // namespace

// --- MenuSection ------------------------------------------------------------

MenuSection::MenuSection(std::string tab, std::string name, int order)
    : tab_(std::move(tab)), name_(std::move(name)), order_(order) {}

MenuSection& MenuSection::Keywords(std::string words) {
    keywords_ = ToLower(words);
    return *this;
}

MenuSection& MenuSection::Common(PageFn fn) {
    common_ = std::move(fn);
    return *this;
}

MenuSection& MenuSection::Game(GameID game, PageFn fn) {
    games_[static_cast<size_t>(game)] = [fn = std::move(fn)](UIContext& ctx, GameID) { fn(ctx); };
    return *this;
}

MenuSection& MenuSection::Games(GamePageFn fn, std::initializer_list<GameID> games) {
    for (GameID game : games) {
        games_[static_cast<size_t>(game)] = fn;
    }
    return *this;
}

bool MenuSection::HasGamePage(GameID game) const {
    return game != GameID::None && static_cast<bool>(games_[static_cast<size_t>(game)]);
}

bool MenuSection::HasGamePages() const {
    return std::any_of(kAllGames.begin(), kAllGames.end(), [this](GameID g) { return HasGamePage(g); });
}

void MenuSection::DrawCommon(UIContext& ctx) const {
    if (common_) {
        common_(ctx);
    }
}

void MenuSection::DrawGame(UIContext& ctx, GameID game) const {
    if (HasGamePage(game)) {
        games_[static_cast<size_t>(game)](ctx, game);
    }
}

bool MenuSection::Matches(std::string_view query) const {
    return ToLower(name_).find(query) != std::string::npos || ToLower(tab_).find(query) != std::string::npos ||
           keywords_.find(query) != std::string::npos;
}

// --- registration -------------------------------------------------------------

MenuSection& RegisterSection(std::string tab, std::string name, int order) {
    Registry& registry = GetRegistry();
    if (std::find(registry.tabs.begin(), registry.tabs.end(), tab) == registry.tabs.end()) {
        registry.tabs.push_back(tab);
    }
    return registry.sections.emplace_back(std::move(tab), std::move(name), order);
}

void RegisterDevWindow(DevWindow window) {
    GetRegistry().devWindows.push_back(std::move(window));
}

const std::vector<DevWindow>& DevWindows() {
    return GetRegistry().devWindows;
}

bool IsDevWindowOpen(const std::string& id) {
    return CVarGetBool("gDevWindow." + id, false);
}

void SetDevWindowOpen(const std::string& id, bool open) {
    CVarSetBool("gDevWindow." + id, open);
}

bool AddRegistrar(RegisterFn fn) {
    GetRegistry().registrars.push_back(fn);
    return true;
}

// --- Menu ---------------------------------------------------------------------

Menu& Menu::Get() {
    static Menu menu;
    return menu;
}

void Menu::Init() {
    if (initialized_) {
        return;
    }
    initialized_ = true;
    Registry& registry = GetRegistry();
    for (RegisterFn fn : registry.registrars) {
        fn();
    }
    std::stable_sort(registry.devWindows.begin(), registry.devWindows.end(),
                     [](const DevWindow& a, const DevWindow& b) {
                         return static_cast<int>(a.game) < static_cast<int>(b.game);
                     });

    // A proportional font reads far better in a menu than ProggyClean.
    // Segoe UI ships with every Windows install (loaded from there at
    // run time, never redistributed); anywhere else, the built-in font.
    ImGuiIO& io = ImGui::GetIO();
    const char* const kSystemFont = "C:\\Windows\\Fonts\\segoeui.ttf";
    std::error_code ec;
    if (CVarGetBool("gUI.SystemFont", true) && std::filesystem::exists(kSystemFont, ec)) {
        io.Fonts->AddFontFromFileTTF(kSystemFont, 18.0f);
    } else {
        io.Fonts->AddFontDefault();
    }
    UpdateStyle();
    currentTab_ = registry.tabs.front();
    const auto sections = SectionsInTab(currentTab_);
    currentSection_ = sections.empty() ? nullptr : sections.front();
}

void Menu::UpdateStyle() {
    const float scale = std::clamp(CVarGetFloat("gUI.Scale", 1.0f), 0.5f, 3.0f);
    if (scale != appliedScale_) {
        BuildStyle(scale);
        appliedScale_ = scale;
    }
}

void Menu::SetOpen(bool open) {
    if (open && !open_) {
        justOpened_ = true;
        pickGameTab_ = true;
    }
    open_ = open;
}

void Menu::OpenAt(std::string_view tab, std::string_view section) {
    for (const MenuSection& s : GetRegistry().sections) {
        if (s.Tab() == tab && s.Name() == section) {
            currentTab_ = s.Tab();
            currentSection_ = &s;
            search_[0] = '\0';
            break;
        }
    }
    SetOpen(true);
}

std::vector<const MenuSection*> Menu::SectionsInTab(std::string_view tab) const {
    std::vector<const MenuSection*> out;
    for (const MenuSection& s : GetRegistry().sections) {
        if (s.Tab() == tab) {
            out.push_back(&s);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const MenuSection* a, const MenuSection* b) {
        return a->Order() != b->Order() ? a->Order() < b->Order() : a->Name() < b->Name();
    });
    return out;
}

std::vector<const MenuSection*> Menu::SearchResults() const {
    const std::string query = ToLower(search_);
    std::vector<const MenuSection*> out;
    for (const std::string& tab : GetRegistry().tabs) {
        for (const MenuSection* s : SectionsInTab(tab)) {
            if (s->Matches(query)) {
                out.push_back(s);
            }
        }
    }
    return out;
}

void Menu::SelectTab(const std::string& tab) {
    currentTab_ = tab;
    const auto sections = SectionsInTab(tab);
    currentSection_ = sections.empty() ? nullptr : sections.front();
    pickGameTab_ = true;
}

void Menu::Draw(UIContext& ctx) {
    if (!open_) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();

    // One undecorated window pinned over the whole viewport: it cannot be
    // moved, resized, collapsed or scrolled, and never saves a position,
    // so the backdrop stays put however it is clicked or dragged. Its
    // translucent background is the dimming over the game.
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    if (justOpened_) {
        ImGui::SetNextWindowFocus();
    }
    const float opacity = std::clamp(CVarGetFloat("gUI.MenuOpacity", 0.85f), 0.2f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.01f, 0.02f, 0.07f, opacity));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const ImGuiWindowFlags overlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("##SmasMenuOverlay", nullptr, overlayFlags);
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();

    const float scale = appliedScale_;
    const float margin = std::max(12.0f * scale, vp->Size.x * 0.03f);
    const ImVec2 panelSize(std::max(0.0f, vp->Size.x - 2.0f * margin), std::max(0.0f, vp->Size.y - 2.0f * margin));
    ImGui::SetCursorPos(ImVec2(margin, margin));
    const ImGuiWindowFlags fixedFlags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground;
    ImGui::BeginChild("##panel", panelSize, ImGuiChildFlags_None, fixedFlags);

    DrawTopBar(ctx);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y),
                                            IM_COL32(255, 255, 255, 230), 2.0f * scale);
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    }

    // The sidebar is as wide as its longest entry needs, within limits.
    float sidebarWidth = 180.0f * scale;
    for (const MenuSection* s : SectionsInTab(currentTab_)) {
        sidebarWidth = std::max(sidebarWidth, ImGui::CalcTextSize(s->Name().c_str()).x + 48.0f * scale);
    }
    sidebarWidth = std::min(sidebarWidth, 320.0f * scale);
    ImGui::BeginChild("##sidebar", ImVec2(sidebarWidth, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    DrawSidebar(ctx, sidebarWidth);
    ImGui::EndChild();

    ImGui::SameLine(0.0f, 10.0f * scale);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetContentRegionAvail().y;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y), ImVec2(p.x, p.y + height),
                                            IM_COL32(255, 255, 255, 200), 2.0f * scale);
        ImGui::Dummy(ImVec2(2.0f * scale, height));
    }
    ImGui::SameLine(0.0f, 12.0f * scale);
    ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, fixedFlags);
    DrawContent(ctx);
    ImGui::EndChild();

    ImGui::EndChild(); // ##panel
    ImGui::End();
    justOpened_ = false;
}

void Menu::DrawTopBar(UIContext& ctx) {
    const Registry& registry = GetRegistry();
    for (const std::string& tab : registry.tabs) {
        const bool selected = search_[0] == '\0' && tab == currentTab_;
        if (NavButton(tab.c_str(), selected)) {
            search_[0] = '\0';
            SelectTab(tab);
        }
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(220.0f * appliedScale_);
    ImGui::InputTextWithHint("##search", "Search...", search_, sizeof(search_));

    // Right-aligned: power-cycle, quit, close.
    const char* const kReset = "Reset";
    const char* const kQuit = "Quit";
    const char* const kClose = "Close (Esc)";
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float totalWidth = ButtonWidth(kReset) + ButtonWidth(kQuit) + ButtonWidth(kClose) + spacing * 2.0f;
    ImGui::SameLine();
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail > totalWidth) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - totalWidth);
    }
    ImGui::BeginDisabled(!ctx.restartAtTitle || !ctx.assets.ready);
    if (DangerButton(kReset) && ctx.restartAtTitle) {
        ctx.restartAtTitle();
        SetOpen(false);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        Tooltip("Power-cycle the cartridge back to the SMAS title screen. Save/ is kept, as a real cart's SRAM would be.");
    }
    ImGui::SameLine();
    if (DangerButton(kQuit) && ctx.requestQuit) {
        ctx.requestQuit();
    }
    ImGui::SameLine();
    if (ImGui::Button(kClose)) {
        SetOpen(false);
    }
}

void Menu::DrawSidebar(UIContext& ctx, float width) {
    const bool searching = search_[0] != '\0';
    const std::vector<const MenuSection*> sections = searching ? SearchResults() : SectionsInTab(currentTab_);
    if (searching && sections.empty()) {
        ImGui::TextDisabled("No matches.");
    }
    for (const MenuSection* s : sections) {
        ImGui::PushID(s);
        const std::string label = searching ? s->Tab() + " > " + s->Name() : s->Name();
        if (NavButton(label.c_str(), s == currentSection_, ImVec2(width - 8.0f * appliedScale_, 0.0f))) {
            currentSection_ = s;
            currentTab_ = s->Tab();
            pickGameTab_ = true;
        }
        ImGui::PopID();
    }

    // Footer: what is running, pinned to the bottom when there is room.
    const float footerHeight = ImGui::GetTextLineHeightWithSpacing() * 2.0f;
    if (ImGui::GetContentRegionAvail().y > footerHeight) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - footerHeight);
    }
    const GameID running = ctx.ActiveGame();
    if (running == GameID::None) {
        ImGui::TextDisabled(ctx.Cart() ? "Running: SMAS shell" : "No cartridge");
    } else {
        ImGui::TextColored(kRunningGreen, "Running: %s", GameTabName(running));
    }
    ImGui::TextDisabled("Esc closes the menu");
}

void Menu::DrawContent(UIContext& ctx) {
    const MenuSection* s = currentSection_;
    if (!s) {
        ImGui::TextDisabled("Nothing here yet.");
        return;
    }
    ImGui::PushID(s);
    GameID page = GameID::None;
    if (s->HasGamePages()) {
        const GameID running = ctx.ActiveGame();
        // Opening the menu or changing section lands on the running game's
        // tab; otherwise ImGui keeps whichever tab was picked last.
        const bool pick = pickGameTab_ && s->HasGamePage(running);
        if (ImGui::BeginTabBar("##gametabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
            if (s->HasCommon() && ImGui::BeginTabItem("All Games")) {
                page = GameID::None;
                ImGui::EndTabItem();
            }
            for (GameID game : kAllGames) {
                if (!s->HasGamePage(game)) {
                    continue;
                }
                const bool isRunning = game == running;
                if (isRunning) {
                    ImGui::PushStyleColor(ImGuiCol_Text, kRunningGreen);
                }
                const ImGuiTabItemFlags flags = (pick && isRunning) ? ImGuiTabItemFlags_SetSelected : 0;
                const bool visible = ImGui::BeginTabItem(GameTabName(game), nullptr, flags);
                if (isRunning) {
                    ImGui::PopStyleColor();
                }
                if (ImGui::IsItemHovered()) {
                    Tooltip(isRunning ? "Running now" : "Not running");
                }
                if (visible) {
                    page = game;
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
    }
    pickGameTab_ = false;

    // Only the page itself scrolls; the tabs above it stay put.
    ImGui::BeginChild("##page", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    // Sliders and combos a readable width, not the whole panel.
    ImGui::PushItemWidth(std::min(ImGui::GetContentRegionAvail().x * 0.6f, 420.0f * appliedScale_));
    if (page == GameID::None) {
        s->DrawCommon(ctx);
    } else {
        s->DrawGame(ctx, page);
    }
    ImGui::PopItemWidth();
    ImGui::EndChild();
    ImGui::PopID();
}

void Menu::DrawDevWindows(UIContext& ctx) {
    if (devWindowsHidden_) {
        return;
    }
    const GameID running = ctx.ActiveGame();
    for (const DevWindow& w : GetRegistry().devWindows) {
        if (!IsDevWindowOpen(w.id)) {
            continue;
        }
        bool open = true;
        ImGui::SetNextWindowSize(ImVec2(w.defaultWidth, w.defaultHeight), ImGuiCond_FirstUseEver);
        const std::string title = w.title + "###dev." + w.id;
        if (ImGui::Begin(title.c_str(), &open)) {
            if (w.game != GameID::None && w.game != running) {
                ImGui::TextDisabled("%s is not running.", GameTabName(w.game));
            } else if (w.draw) {
                w.draw(ctx);
            }
        }
        ImGui::End();
        if (!open) {
            SetDevWindowOpen(w.id, false);
        }
    }
}

} // namespace UI
