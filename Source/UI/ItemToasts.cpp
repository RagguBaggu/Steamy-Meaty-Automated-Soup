// Received-item notices (UI/ItemToasts.h).

#include "UI/ItemToasts.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <optional>
#include <cstdlib>
#include <deque>
#include <string>
#include <vector>

#include "Randomizer/Characters.h"
#include "Randomizer/Items.h"
#include "UI/ItemIcons.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"

namespace UI {

namespace {

constexpr double kShowSeconds = 4.0;
constexpr double kFadeSeconds = 0.25;
constexpr size_t kVisible = 3;
constexpr size_t kQueueLimit = 6; // past this, the rest are one "and N more"

struct Shown {
    ItemToast toast;
    double started = -1.0; // ImGui time it appeared; -1 while queued
    int more = 0;          // a summary of this many further items
};

std::deque<Shown> g_toasts;

// Archipelago's item-class colours (Randomizer/CheckTints.h's, and the
// server's own): progression, useful, filler, trap.
ImU32 ClassColour(unsigned flags, float alpha) {
    const int a = static_cast<int>(alpha * 255.0f);
    if (flags & 1) return IM_COL32(0xAF, 0x99, 0xEF, a);
    if (flags & 2) return IM_COL32(0x6C, 0x89, 0xE5, a);
    if (flags & 4) return IM_COL32(0xFA, 0x80, 0x72, a);
    return IM_COL32(0x00, 0xEE, 0xEE, a);
}

} // namespace

void PushItemToast(ItemToast toast) {
    size_t queued = 0;
    for (const Shown& s : g_toasts) queued += s.started < 0.0 ? 1 : 0;
    if (queued >= kQueueLimit) {
        // Fold into the last queued notice's count.
        ++g_toasts.back().more;
        return;
    }
    g_toasts.push_back({std::move(toast), -1.0, 0});
}

void PushSampleItemToasts() {
    using Randomizer::ItemKind;
    using Randomizer::MakeItem;
    PushItemToast({MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Randomizer::Smb3Suit::Tanooki)), "from Player2", 2});
    PushItemToast({MakeItem(0, ItemKind::ProgressivePowerUp), "found by you", 1});
    PushItemToast({MakeItem(2, ItemKind::OneUp), "from a friend", 0});
}

void DrawItemToasts(UIContext& ctx) {
    static const bool preview = [] {
        if (std::getenv("SOUP_TOAST_PREVIEW") != nullptr) PushSampleItemToasts();
        return true;
    }();
    (void)preview;
    const double now = ImGui::GetTime();
    // Retire the finished; start the queued while there is room.
    while (!g_toasts.empty() && g_toasts.front().started >= 0.0 && now - g_toasts.front().started > kShowSeconds) {
        g_toasts.pop_front();
    }
    size_t showing = 0;
    for (Shown& s : g_toasts) {
        if (s.started >= 0.0) {
            ++showing;
        } else if (showing < kVisible) {
            s.started = now;
            ++showing;
        }
    }
    if (showing == 0 || ctx.pictureMaxX <= ctx.pictureMinX) {
        return;
    }

    // Sized by the picture: one SNES pixel is `px` window pixels.
    const float px = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f;
    const float icon = 16.0f * px;
    const float pad = 4.0f * px;
    const float fontSize = std::max(13.0f, 7.0f * px);
    const float width = 124.0f * px;
    const float height = icon + 2.0f * pad;
    // Bottom right, off the centre, clear of SMB3's status bar (its last 32
    // lines) and the picture's edge.
    const float right = ctx.pictureMaxX - 8.0f * px;
    float bottom = ctx.pictureMinY + 184.0f * px;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* font = ImGui::GetFont();
    // Newest at the bottom: draw the showing ones from last to first.
    std::vector<const Shown*> order;
    for (const Shown& s : g_toasts) {
        if (s.started >= 0.0) order.push_back(&s);
    }
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const Shown& s = **it;
        const double age = now - s.started;
        float alpha = 1.0f;
        if (age < kFadeSeconds) alpha = static_cast<float>(age / kFadeSeconds);
        if (age > kShowSeconds - kFadeSeconds) alpha = static_cast<float>(std::max(0.0, (kShowSeconds - age) / kFadeSeconds));
        const ImVec2 lo(right - width, bottom - height), hi(right, bottom);
        const float round = 4.0f * px;
        dl->AddRectFilled(lo, hi, IM_COL32(16, 18, 30, static_cast<int>(alpha * 215.0f)), round);
        dl->AddRect(lo, hi, ClassColour(s.toast.flags, alpha * 0.9f), round, 0, std::max(1.0f, 0.75f * px));
        // The item's own sprite, or its class colour's disc.
        const ImVec2 iconLo(lo.x + pad, lo.y + pad), iconHi(lo.x + pad + icon, lo.y + pad + icon);
        if (const uint64_t texture = ItemIconTexture(ctx, s.toast.item); texture != 0) {
            dl->AddImage(static_cast<ImTextureID>(texture), iconLo, iconHi, ImVec2(0, 0), ImVec2(1, 1),
                         IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f)));
        } else {
            dl->AddCircleFilled(ImVec2((iconLo.x + iconHi.x) / 2, (iconLo.y + iconHi.y) / 2), icon * 0.35f,
                                ClassColour(s.toast.flags, alpha));
        }
        // The name, then who sent it (or "and N more").
        const float textX = iconHi.x + pad;
        const float lineGap = (height - 2.0f * fontSize) / 3.0f;
        const std::string name = Randomizer::ItemName(s.toast.item);
        const std::string from = s.more > 0 ? "and " + std::to_string(s.more) + (s.more == 1 ? " more item" : " more items")
                                            : s.toast.from;
        dl->PushClipRect(lo, hi, true);
        dl->AddText(font, fontSize, ImVec2(textX, lo.y + lineGap), ClassColour(s.toast.flags, alpha), name.c_str());
        dl->AddText(font, fontSize, ImVec2(textX, lo.y + 2.0f * lineGap + fontSize),
                    IM_COL32(235, 235, 240, static_cast<int>(alpha * 255.0f)), from.c_str());
        dl->PopClipRect();
        bottom -= height + 3.0f * px;
    }
}

void DrawCharacterPicker(UIContext& ctx) {
    const std::optional<Randomizer::Character> pick = PickerShowing(ctx);
    if (!pick || ctx.pictureMaxX <= ctx.pictureMinX) {
        return;
    }
    const float px = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f;
    const float icon = 16.0f * px, pad = 4.0f * px;
    const std::string name = std::string("Playing as ") + Randomizer::CharacterName(*pick);
    const char* const hint = "L  /  R";
    ImFont* font = ImGui::GetFont();
    const float fontSize = std::max(13.0f, 7.0f * px);
    const float nameW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.c_str()).x;
    const float hintW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, hint).x;
    const float width = pad * 4 + icon + nameW + hintW + 4.0f * px;
    const float centre = (ctx.pictureMinX + ctx.pictureMaxX) / 2.0f;
    const ImVec2 lo(centre - width / 2.0f, ctx.pictureMinY + 6.0f * px), hi(centre + width / 2.0f, lo.y + icon + 2.0f * pad);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(lo, hi, IM_COL32(16, 18, 30, 215), 4.0f * px);
    dl->AddRect(lo, hi, IM_COL32(120, 180, 255, 220), 4.0f * px, 0, std::max(1.0f, 0.75f * px));
    const uint32_t item =
        Randomizer::MakeItem(Randomizer::CharacterGame(*pick), Randomizer::ItemKind::Character, Randomizer::CharacterIndex(*pick));
    const ImVec2 iconLo(lo.x + pad, lo.y + pad);
    if (const uint64_t texture = ItemIconTexture(ctx, item); texture != 0) {
        dl->AddImage(static_cast<ImTextureID>(texture), iconLo, ImVec2(iconLo.x + icon, iconLo.y + icon));
    }
    const float textY = lo.y + (hi.y - lo.y - fontSize) / 2.0f;
    dl->AddText(font, fontSize, ImVec2(iconLo.x + icon + pad, textY), IM_COL32(255, 255, 255, 240), name.c_str());
    dl->AddText(font, fontSize, ImVec2(hi.x - pad - hintW, textY), IM_COL32(170, 200, 255, 230), hint);
}

} // namespace UI
