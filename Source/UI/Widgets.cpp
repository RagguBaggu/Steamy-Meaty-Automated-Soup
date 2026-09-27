#include "UI/Widgets.h"

#include <imgui.h>

#include <algorithm>

#include "UI/CVar.h"
#include "UI/Menu.h"
#include "UI/UIContext.h"

namespace UI {
namespace {

void TooltipFor(const char* tooltip) {
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        Tooltip(tooltip);
    }
}

} // namespace

void Tooltip(const char* text) {
    if (!ImGui::BeginTooltip()) {
        return;
    }
    // About 32 characters wide, or less on a narrow window, so it always
    // fits; ImGui keeps the box itself on screen.
    const float wrap = std::min(ImGui::GetFontSize() * 32.0f, ImGui::GetMainViewport()->Size.x * 0.6f);
    ImGui::PushTextWrapPos(wrap);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

bool CVarCheckbox(const char* label, const char* cvar, bool defaultValue, const char* tooltip) {
    bool value = CVarGetBool(cvar, defaultValue);
    const bool changed = ImGui::Checkbox(label, &value);
    TooltipFor(tooltip);
    if (changed) {
        CVarSetBool(cvar, value);
    }
    return changed;
}

bool CVarSliderInt(const char* label, const char* cvar, int defaultValue, int min, int max, const char* format,
                   const char* tooltip) {
    int value = std::clamp(CVarGetInt(cvar, defaultValue), min, max);
    const bool changed = ImGui::SliderInt(label, &value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
    TooltipFor(tooltip);
    if (changed) {
        CVarSetInt(cvar, value);
    }
    return changed;
}

bool CVarSliderFloat(const char* label, const char* cvar, float defaultValue, float min, float max,
                     const char* format, const char* tooltip) {
    float value = std::clamp(CVarGetFloat(cvar, defaultValue), min, max);
    const bool changed = ImGui::SliderFloat(label, &value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
    TooltipFor(tooltip);
    if (changed) {
        CVarSetFloat(cvar, value);
    }
    return changed;
}

bool CVarCombo(const char* label, const char* cvar, int defaultValue, const char* const items[], int itemCount,
               const char* tooltip) {
    int value = std::clamp(CVarGetInt(cvar, defaultValue), 0, itemCount - 1);
    const bool changed = ImGui::Combo(label, &value, items, itemCount);
    TooltipFor(tooltip);
    if (changed) {
        CVarSetInt(cvar, value);
    }
    return changed;
}

void HelpMarker(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) {
        Tooltip(text);
    }
}

void SectionHeader(const char* text) {
    ImGui::Spacing();
    ImGui::TextUnformatted(text);
    ImGui::Separator();
}

void Notice(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool RequireGameRunning(UIContext& ctx, GameID game) {
    if (ctx.ActiveGame() == game) {
        return true;
    }
    ImGui::TextDisabled("%s is not running, so its tools are off.", GameTabName(game));
    if (ctx.Cart() && ImGui::Button("Go to Level Select")) {
        Menu::Get().OpenAt("Dev Tools", "Level Select");
    }
    return false;
}

void DrawRomImportForm(UIContext& ctx) {
    ImGui::SetNextItemWidth(std::max(200.0f, ImGui::GetContentRegionAvail().x - 220.0f));
    ImGui::InputText("ROM path", ctx.romPath, sizeof(ctx.romPath));
    ImGui::SameLine();
    if (ImGui::Button("Browse...") && ctx.browseForRom) {
        ctx.browseForRom();
    }
    ImGui::BeginDisabled(ctx.romPath[0] == '\0' || !ctx.importRom);
    if (ImGui::Button("Import")) {
        ctx.importRom();
    }
    ImGui::EndDisabled();
    if (!ctx.assets.error.empty() && !ctx.assets.ready) {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", ctx.assets.error.c_str());
    }
    if (!ctx.assets.importLog.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", ctx.assets.importLog.c_str());
    }
}

} // namespace UI
