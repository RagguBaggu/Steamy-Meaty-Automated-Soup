// The pause item carousel (UI/PauseCarousel.h).

#include "UI/PauseCarousel.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "Core/Input.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/PauseCarousel.h"
#include "Games/SMAS/SaveData.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Inventory.h"
#include "Randomizer/Items.h"
#include "Randomizer/PauseCarousel.h"
#include "Randomizer/Record.h"
#include "UI/CVar.h"
#include "UI/ItemIcons.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"

namespace UI {

namespace {

Randomizer::PauseCarousel g_carousel;
uint16_t g_lastPad = 0;

// What the last frame saw, for the drawing.
struct Shown {
    bool open = false;
    Randomizer::PausePlayer player;
    std::vector<Randomizer::PauseCarousel::Entry> entries;
    int cursor = -1;
} g_shown;

// The suit prompt: open while `kind` waits on an answer. It listens once the
// buttons are let go, so the A that chose the suit does not answer it too.
struct Prompt {
    uint16_t kind = 0;
    bool armed = false;
    bool dontAsk = false;
} g_prompt;
bool g_closePrompt = false; // answered or dropped outside the modal: closed at its next drawing

// Ends the prompt: its modal closes when next drawn.
void EndPrompt() {
    if (g_prompt.kind != 0) g_closePrompt = true;
    g_prompt = {};
}

// The catalogue item a kind is drawn as: its InventoryItem, or SMB3's suit.
uint32_t IconItem(uint16_t kind) {
    const uint8_t game = Randomizer::InventoryKindGame(kind), item = Randomizer::InventoryKindItem(kind);
    if (game == 3 && item >= 4 && item <= 6) {
        return Randomizer::MakeItem(3, Randomizer::ItemKind::Suit, static_cast<uint16_t>(item - 4));
    }
    return Randomizer::MakeItem(game, Randomizer::ItemKind::InventoryItem, item);
}

// "Fire Flower": InventoryKindName without its game.
std::string KindName(uint16_t kind) {
    const std::string full = Randomizer::InventoryKindName(kind);
    static const char* const kPrefix[] = {"SMB1 ", "Lost Levels ", "SMB2 ", "SMB3 "};
    const std::string prefix = kPrefix[Randomizer::InventoryKindGame(kind) & 3];
    return full.rfind(prefix, 0) == 0 ? full.substr(prefix.size()) : full;
}

// "Luigi": CharacterName without its game.
std::string Who(const Randomizer::PausePlayer& p) {
    const std::string full = Randomizer::CharacterName(Randomizer::CharacterAt(p.game, p.character));
    const size_t space = full.rfind(' ');
    return space == std::string::npos ? full : full.substr(space + 1);
}

// The prompt's yes.
void Confirm(UIContext& ctx) {
    if (Games::SMAS::Cartridge* cart = ctx.Cart()) {
        if (g_prompt.dontAsk) CVarSetBool(kCVarPauseSuitWarning, false);
        Games::SMAS::UsePauseItem(*cart, g_carousel, g_prompt.kind);
    }
}

} // namespace

void ServicePauseCarousel(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    const uint16_t pad = ctx.input ? static_cast<uint16_t>(ctx.input->ControllerState(0) | ctx.input->ControllerState(1)) : 0;
    const uint16_t pressed = static_cast<uint16_t>(pad & ~g_lastPad);
    g_lastPad = pad;
    const std::optional<int> file = cart && ArchipelagoActive(ctx) ? RunningSaveFile(ctx) : std::nullopt;
    if (!file) {
        g_carousel.ClearPending();
        g_shown = {};
        EndPrompt();
        return;
    }
    // While the suit prompt asks, the controller is its: A uses, B keeps, Y
    // ticks -- none of which any pause menu reads.
    uint16_t forCarousel = pressed;
    if (g_prompt.kind != 0) {
        forCarousel = 0;
        if (!g_prompt.armed) {
            g_prompt.armed = pad == 0;
        } else if (pressed & Soup::Input::kY) {
            g_prompt.dontAsk = !g_prompt.dontAsk;
        } else if (pressed & Soup::Input::kA) {
            Confirm(ctx);
            EndPrompt();
        } else if (pressed & Soup::Input::kB) {
            EndPrompt();
        }
    }
    const Games::SMAS::PauseCarouselView view = Games::SMAS::ServicePauseCarousel(
        *cart, ctx.saveData->Records(), *file, g_carousel, forCarousel, CVarGetBool(kCVarPauseSuitWarning, true));
    if (!view.player) {
        g_shown = {};
        EndPrompt();
        return;
    }
    if (view.ask != 0) g_prompt = {view.ask, false, false};
    g_shown.open = true;
    g_shown.player = *view.player;
    g_shown.entries = view.entries;
    g_shown.cursor = view.cursor;
}

void DrawPauseCarousel(UIContext& ctx) {
    if (g_closePrompt && ImGui::BeginPopupModal("###pausesuit", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    g_closePrompt = false;
    if (!g_shown.open || ctx.pictureMaxX <= ctx.pictureMinX) {
        return;
    }
    const float px = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float fontSize = std::max(13.0f, 7.0f * px);

    if (!g_shown.entries.empty()) {
        // A row of cells under the pause panel, the cursor's framed; then the
        // chosen item's name and what A does with it. SMB1's, The Lost
        // Levels' and SMB3's panels end at scanline 136 (SMB3's status bar
        // starts at 192), SMB2's at 158.
        const float cell = 22.0f * px, icon = 16.0f * px, pad = 4.0f * px;
        const int n = static_cast<int>(g_shown.entries.size());
        const Randomizer::PauseCarousel::Entry* chosen =
            g_shown.cursor >= 0 ? &g_shown.entries[static_cast<size_t>(g_shown.cursor)] : nullptr;
        std::string name = chosen ? KindName(chosen->kind) : std::string();
        std::string note = "L / R    A: use";
        ImU32 noteColour = IM_COL32(170, 200, 255, 230);
        if (chosen && chosen->verdict == Randomizer::PauseVerdict::Locked) {
            note = "Not unlocked yet";
            noteColour = IM_COL32(255, 150, 140, 235);
        } else if (chosen && chosen->verdict == Randomizer::PauseVerdict::NoGain) {
            const Randomizer::PausePlayer as = g_carousel.Projected(g_shown.player);
            note = Randomizer::InventoryKindItem(chosen->kind) == Randomizer::kInventoryStarman
                       ? std::string("Star power is on")
                       : std::string("Already ") + Randomizer::PausePowerUpName(as.game, as.powerUp);
            noteColour = IM_COL32(255, 150, 140, 235);
        }
        const float nameW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.c_str()).x;
        const float noteW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, note.c_str()).x;
        const float width = std::max(n * cell, nameW + noteW + 12.0f * px) + 2.0f * pad;
        const float centre = (ctx.pictureMinX + ctx.pictureMaxX) / 2.0f;
        const Games::SMAS::Cartridge* cart = ctx.Cart();
        const float top = cart && cart->ActiveGameX2() == 0x06 ? 164.0f : 142.0f;
        const ImVec2 lo(centre - width / 2.0f, ctx.pictureMinY + top * px);
        const ImVec2 hi(centre + width / 2.0f, lo.y + cell + fontSize + 3.0f * pad);
        dl->AddRectFilled(lo, hi, IM_COL32(16, 18, 30, 215), 4.0f * px);
        dl->AddRect(lo, hi, IM_COL32(120, 180, 255, 220), 4.0f * px, 0, std::max(1.0f, 0.75f * px));
        const float rowX = centre - n * cell / 2.0f, rowY = lo.y + pad;
        for (int i = 0; i < n; ++i) {
            const Randomizer::PauseCarousel::Entry& e = g_shown.entries[static_cast<size_t>(i)];
            const ImVec2 cLo(rowX + i * cell, rowY), cHi(cLo.x + cell, cLo.y + cell);
            if (i == g_shown.cursor) {
                dl->AddRectFilled(cLo, cHi, IM_COL32(60, 90, 150, 200), 3.0f * px);
                dl->AddRect(cLo, cHi, IM_COL32(255, 255, 255, 235), 3.0f * px, 0, std::max(1.0f, 0.75f * px));
            }
            const ImVec2 iLo(cLo.x + (cell - icon) / 2.0f, cLo.y + (cell - icon) / 2.0f);
            const ImU32 tint = e.verdict == Randomizer::PauseVerdict::Use ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 80);
            if (const uint64_t texture = ItemIconTexture(ctx, IconItem(e.kind)); texture != 0) {
                dl->AddImage(static_cast<ImTextureID>(texture), iLo, ImVec2(iLo.x + icon, iLo.y + icon), ImVec2(0, 0), ImVec2(1, 1), tint);
            }
            char countText[8];
            std::snprintf(countText, sizeof countText, "%d", std::min(e.count, 999));
            const float small = std::max(11.0f, 5.5f * px);
            const ImVec2 size = font->CalcTextSizeA(small, FLT_MAX, 0.0f, countText);
            const ImVec2 at(cHi.x - size.x - 1.0f * px, cHi.y - size.y);
            dl->AddText(font, small, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 220), countText);
            dl->AddText(font, small, at, IM_COL32(255, 255, 255, 245), countText);
        }
        const float textY = rowY + cell + pad;
        dl->AddText(font, fontSize, ImVec2(lo.x + pad, textY), IM_COL32(255, 255, 255, 240), name.c_str());
        dl->AddText(font, fontSize, ImVec2(hi.x - pad - noteW, textY), noteColour, note.c_str());
    }

    // The suit prompt.
    if (g_prompt.kind == 0) {
        return;
    }
    if (!ImGui::IsPopupOpen("###pausesuit")) ImGui::OpenPopup("###pausesuit");
    const std::string title = "Use the " + KindName(g_prompt.kind) + "?###pausesuit";
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const Randomizer::PausePlayer as = g_carousel.Projected(g_shown.player);
        const std::string who = Who(as);
        const int next = Randomizer::PauseUsePowerUp(g_prompt.kind);
        ImGui::PushTextWrapPos(460.0f);
        ImGui::TextWrapped("%s will become %s %s.", who.c_str(), Randomizer::PausePowerUpName(as.game, static_cast<uint8_t>(next)),
                           who.c_str());
        ImGui::TextWrapped("He will lose his %s Suit.", Randomizer::PausePowerUpName(as.game, as.powerUp)); // (only a suit asks)
        ImGui::PopTextWrapPos();
        ImGui::Checkbox("Don't ask me again  (Y)", &g_prompt.dontAsk);
        ImGui::Separator();
        bool use = ImGui::Button("Use it  (A)");
        ImGui::SameLine();
        const bool keep = ImGui::Button("Keep it  (B)");
        if (use || keep) {
            if (use) Confirm(ctx);
            g_prompt = {};
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace UI
