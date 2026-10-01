// Packs: the content packs in Packs/ (docs/EDITOR_PLAN.md §4 and §5) -- which
// one is in use, adding one, and a Play button for every level a pack puts
// in a game. The platform does the installing (UIContext::setActivePack,
// and a folder dropped on the window); this page only asks.

#include <imgui.h>

#include <SDL3/SDL.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Games/SMAS/Cartridge.h"
#include "Packs/Library.h"
#include "Packs/Runtime.h"
#include "UI/GameOptions.h"
#include "UI/Menu.h"
#include "UI/PackReload.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

constexpr const char* kPacksRoot = "Packs";

std::vector<Packs::Listing> gListings;
bool gScanned = false;
// The pack in use, read again whenever UIContext::packSource changes or the
// pack is installed again (live reload): the page needs its slots and names,
// which the installed runtime does not keep.
std::string gActiveSource;
uint32_t gActiveGeneration = 0;
std::optional<Packs::Pack> gActive;
// Live reload's "Not now": the install it was said for.
uint32_t gReloadPostponedAt = 0;

void Rescan() {
    gListings = Packs::ScanLibrary(kPacksRoot);
    gScanned = true;
}

void RefreshActive(const UI::UIContext& ctx) {
    if (ctx.packSource == gActiveSource && ctx.packGeneration == gActiveGeneration) return;
    gActiveSource = ctx.packSource;
    gActiveGeneration = ctx.packGeneration;
    gActive.reset();
    if (gActiveSource.empty()) return;
    // A folder in the library, or the path --pack gave.
    std::filesystem::path dir = std::filesystem::path(kPacksRoot) / gActiveSource;
    if (!std::filesystem::exists(dir / "pack.json")) dir = gActiveSource;
    std::string error;
    gActive = Packs::Load(dir, error);
}

std::string LevelCounts(const Packs::Pack& pack) {
    int counts[4] = {};
    for (const Packs::Level& level : pack.levels) ++counts[static_cast<int>(level.game)];
    static const char* const kShort[] = {"SMB1", "The Lost Levels", "SMB2", "SMB3"};
    std::string out;
    for (int g = 0; g < 4; ++g) {
        if (counts[g] == 0) continue;
        if (!out.empty()) out += ", ";
        out += std::to_string(counts[g]) + " " + kShort[g];
    }
    return out.empty() ? "no levels" : out + (pack.levels.size() == 1 ? " level" : " levels");
}

void DrawPacks(UI::UIContext& ctx) {
    if (!gScanned) Rescan();
    RefreshActive(ctx);

    UI::SectionHeader("In use");
    if (ctx.pack && gActive) {
        ImGui::Text("%s", gActive->name.empty() ? gActiveSource.c_str() : gActive->name.c_str());
        if (!gActive->author.empty()) ImGui::TextDisabled("by %s", gActive->author.c_str());
    } else {
        ImGui::TextWrapped("None: the original games, exactly as the cartridge plays them.");
    }
    if (!ctx.packNotice.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", ctx.packNotice.c_str());
    }
    ImGui::Spacing();
    if (ctx.pack && ImGui::Button("Stop using it") && ctx.setActivePack) {
        ctx.packNotice.clear();
        ctx.setActivePack("");
    }
    if (ctx.pack) ImGui::SameLine();
    if (ImGui::Button("Look for new packs")) Rescan();
    ImGui::SameLine();
    if (ImGui::Button("Open the Packs folder")) {
        std::error_code ec;
        std::filesystem::create_directories(kPacksRoot, ec);
        const std::string url = "file:///" + std::filesystem::absolute(kPacksRoot).generic_string();
        SDL_OpenURL(url.c_str());
    }
    UI::Notice("A pack is a folder holding a pack.json and a content.bin. Put pack folders in the Packs folder "
               "beside Save, or drop one onto this window to add it and use it. Changing packs restarts the "
               "game at the title.");
    UI::Notice("A pack's levels play in CUSTOM mode, with save files of their own for each pack. Using a pack "
               "switches to it; L and R at game select switch back. NORMAL mode is always the original games.");

    UI::SectionHeader("Your packs");
    if (gListings.empty()) {
        ImGui::TextDisabled("No packs yet.");
    }
    for (const Packs::Listing& listing : gListings) {
        ImGui::PushID(listing.folder.c_str());
        const bool inUse = ctx.pack && listing.folder == gActiveSource;
        if (listing.pack) {
            ImGui::Text("%s%s", listing.pack->name.empty() ? listing.folder.c_str() : listing.pack->name.c_str(),
                        inUse ? "  (in use)" : "");
            const std::string where = "in Packs/" + listing.folder;
            ImGui::TextDisabled("%s", listing.pack->author.empty()
                                          ? where.c_str()
                                          : ("by " + listing.pack->author + "  |  " + where).c_str());
            ImGui::TextDisabled("%s", LevelCounts(*listing.pack).c_str());
            if (!listing.pack->credits.empty()) {
                ImGui::TextWrapped("Credits: %s", listing.pack->credits.c_str());
            }
            ImGui::BeginDisabled(inUse || !ctx.setActivePack);
            if (ImGui::Button("Use this pack")) {
                ctx.packNotice.clear();
                ctx.setActivePack(listing.folder);
            }
            ImGui::EndDisabled();
        } else {
            ImGui::Text("%s", listing.folder.c_str());
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "Can't be used: %s", listing.error.c_str());
        }
        ImGui::Separator();
        ImGui::PopID();
    }

    if (!ctx.pack || !gActive) return;
    Games::SMAS::Cartridge* cart = ctx.Cart();
    UI::SectionHeader("Play a level");
    UI::Notice("Play starts the level straight away, and starts it again each time it ends; the pause menu's "
               "END stops. Nothing is saved while you test: your files are put back as they were. A level in "
               "no slot plays in its game's 1-1.");
    for (size_t i = 0; i < gActive->levels.size(); ++i) {
        const Packs::Level& level = gActive->levels[i];
        ImGui::PushID(static_cast<int>(i));
        // By its content ID: in the first slot that plays it, else 1-1.
        const std::optional<Games::ForeignRequest> request =
            Packs::RequestForLevel(*ctx.bus, *gActive, static_cast<int>(i));
        ImGui::BeginDisabled(!request || !cart);
        if (ImGui::Button("Play")) {
            cart->StartTestLevel(request->gameX2, request->start);
            // The test's options on its module before the level loads: the
            // pack's, and no randomized file's (UI/SaveModes.h, testing).
            UI::ApplyGameOptions(ctx);
            UI::Menu::Get().SetOpen(false);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        std::string where;
        for (const Packs::Slot& slot : gActive->slots) {
            if (slot.game != level.game || slot.level != level.name) continue;
            where += (where.empty() ? "in " : ", ") + Packs::SlotName(*ctx.bus, slot);
        }
        ImGui::Text("%s: %s", Packs::GameName(level.game), level.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", where.empty() ? "in no slot" : where.c_str());
        ImGui::PopID();
    }
}

} // namespace

namespace UI {

void DrawPackReloadNotice(UIContext& ctx) {
    if (!ctx.packReloadPending || !ctx.reloadPack) {
        gReloadPostponedAt = 0;
        return;
    }
    // "Not now" holds until the pack is next installed -- when the player
    // leaves the game (the app reloads it then) or uses another -- however
    // often the files are saved meanwhile.
    if (gReloadPostponedAt != 0 && gReloadPostponedAt == ctx.packGeneration) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + 12.0f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::Begin("##PackReload", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted("The pack you're playing changed on disk.");
    ImGui::TextDisabled("Reloading starts again at the title. Your saves are kept.");
    if (ImGui::Button("Reload")) {
        ctx.reloadPack();
    }
    ImGui::SameLine();
    if (ImGui::Button("Not now")) {
        gReloadPostponedAt = ctx.packGeneration;
    }
    ImGui::End();
}

} // namespace UI

UI_REGISTER(RegisterPacksSection) {
    UI::RegisterSection("Packs", "Content packs", 0)
        .Keywords("pack packs level levels custom mod editor play")
        .Common(DrawPacks);
}
