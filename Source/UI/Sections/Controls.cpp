// Settings > Controls: each SNES button down the left, and everything
// bound to it on the right -- keys and gamepad inputs alike, each with its
// own remove button, and a "+" that listens for the next input. A binding
// lights up while it is held, so the page doubles as an input tester.

#include <SDL3/SDL.h>
#include <imgui.h>

#include <string>

#include "Core/Input.h"
#include "UI/InputBindings.h"
#include "UI/Menu.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

using Binding = Soup::Input::Binding;

// Indices into Soup::Input::kAllButtons (B Y Select Start Up Down Left
// Right A X L R), grouped the way the controller is.
struct ButtonGroup {
    const char* title;
    int buttons[4];
    int count;
};
constexpr ButtonGroup kGroups[] = {
    {"D-Pad", {4, 5, 6, 7}, 4},
    {"Face buttons", {8, 0, 9, 1}, 4},
    {"Shoulders", {10, 11, 0, 0}, 2},
    {"Start and Select", {3, 2, 0, 0}, 2},
};

// The Super Famicom's face-button colours make the four easy to tell apart
// at a glance; everything else is the pad's grey.
ImVec4 ButtonColour(int index) {
    switch (index) {
        case 8: return ImVec4(0.78f, 0.16f, 0.18f, 1.0f); // A
        case 0: return ImVec4(0.86f, 0.68f, 0.10f, 1.0f); // B
        case 9: return ImVec4(0.18f, 0.36f, 0.82f, 1.0f); // X
        case 1: return ImVec4(0.16f, 0.58f, 0.28f, 1.0f); // Y
        default: return ImVec4(0.34f, 0.36f, 0.42f, 1.0f);
    }
}

ImVec4 Brighten(ImVec4 c, float amount) {
    return ImVec4(c.x + (1.0f - c.x) * amount, c.y + (1.0f - c.y) * amount, c.z + (1.0f - c.z) * amount, c.w);
}

// A coloured, non-interactive label; `lit` shows it held.
void Chip(const char* label, ImVec4 colour, bool lit, float width, bool darkText = false) {
    const ImVec4 face = lit ? Brighten(colour, 0.45f) : colour;
    ImGui::PushStyleColor(ImGuiCol_Button, face);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, face);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, face);
    ImGui::PushStyleColor(ImGuiCol_Text, darkText ? ImVec4(0.08f, 0.08f, 0.08f, 1.0f) : ImVec4(1, 1, 1, 1));
    ImGui::Button(label, ImVec2(width, 0.0f));
    ImGui::PopStyleColor(4);
}

bool AnyHeld(const Soup::Input& input, int player, int index) {
    for (const Binding& b : input.Bindings(player)[index]) {
        if (input.IsBindingHeld(player, b)) {
            return true;
        }
    }
    return false;
}

void DrawButtonRow(UI::UIContext& ctx, int player, int index) {
    Soup::Input& input = *ctx.input;
    SDL_Gamepad* gamepad = input.Gamepad(player);
    ImGui::PushID(index);

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    Chip(UI::SnesButtonName(index), ButtonColour(index), AnyHeld(input, player, index), -FLT_MIN, index == 0);

    ImGui::TableNextColumn();
    const std::vector<Binding> bindings = input.Bindings(player)[index];
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    for (size_t i = 0; i < bindings.size(); ++i) {
        const Binding& b = bindings[i];
        const bool isKey = b.kind == Binding::Kind::Key;
        const std::string label = std::string(isKey ? "Key  " : "Pad  ") + UI::BindingLabel(b, gamepad);
        const ImVec4 colour = isKey ? ImVec4(0.45f, 0.30f, 0.16f, 1.0f) : ImVec4(0.10f, 0.26f, 0.55f, 1.0f);
        ImGui::PushID(static_cast<int>(i));
        // Wrap onto a new line rather than run off the page.
        const float width = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFrameHeight() * 1.6f + spacing * 2.0f;
        if (i != 0) {
            if (ImGui::GetContentRegionAvail().x > width) {
                ImGui::SameLine();
            }
        }
        Chip(label.c_str(), colour, input.IsBindingHeld(player, b), 0.0f);
        ImGui::SameLine(0.0f, 2.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, colour);
        if (ImGui::Button("x")) {
            Soup::Input::BindingSet set = input.Bindings(player);
            set[index].erase(set[index].begin() + static_cast<std::ptrdiff_t>(i));
            input.SetBindings(player, set);
            UI::SaveInputBindings(input, player);
        }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) {
            UI::Tooltip("Remove");
        }
        ImGui::PopID();
    }

    if (!bindings.empty()) {
        ImGui::SameLine();
    }
    if (UI::IsCapturing(player, index)) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Press a key or a gamepad button (Esc cancels)...");
        ImGui::SameLine();
        if (ImGui::SmallButton("Cancel")) {
            UI::CancelCapture();
        }
    } else {
        ImGui::BeginDisabled(UI::InputCaptureActive());
        if (ImGui::Button("+")) {
            UI::BeginCapture(input, player, index);
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) {
            UI::Tooltip((std::string("Add a key or gamepad input for ") + UI::SnesButtonName(index)).c_str());
        }
    }
    ImGui::PopID();
}

void DrawPlayer(UI::UIContext& ctx, int player) {
    Soup::Input& input = *ctx.input;
    input.RefreshGamepads();
    SDL_Gamepad* gamepad = input.Gamepad(player);
    const char* name = gamepad ? SDL_GetGamepadName(gamepad) : nullptr;
    ImGui::Text("Keyboard, and gamepad: %s", gamepad ? (name ? name : "connected") : "none connected");
    UI::HelpMarker("Gamepads go to players in the order they were connected: the first to player 1, the "
                   "second to player 2. The keyboard can be bound for either player.");

    if (ImGui::Button("Reset to defaults")) {
        UI::CancelCapture();
        input.SetBindings(player, Soup::Input::DefaultBindings(player));
        UI::SaveInputBindings(input, player);
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear all")) {
        UI::CancelCapture();
        input.SetBindings(player, Soup::Input::BindingSet{});
        UI::SaveInputBindings(input, player);
    }
    if (!UI::CaptureMessage().empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", UI::CaptureMessage().c_str());
    }

    for (const ButtonGroup& group : kGroups) {
        UI::SectionHeader(group.title);
        if (ImGui::BeginTable(group.title, 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
            ImGui::TableSetupColumn("button", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.0f);
            ImGui::TableSetupColumn("bindings", ImGuiTableColumnFlags_WidthStretch);
            for (int i = 0; i < group.count; ++i) {
                DrawButtonRow(ctx, player, group.buttons[i]);
            }
            ImGui::EndTable();
        }
    }
}

void DrawHotkeys() {
    UI::SectionHeader("Port hotkeys");
    if (ImGui::BeginTable("hotkeys", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        static const char* const kRows[][2] = {
            {"Esc", "Open or close this menu (a level pauses itself with the game's own pause menu)"},
            {"F1", "Hide or show the dev windows"},
            {"F11", "Fullscreen"},
            {"F12", "Capture the current frame (Dev Tools > Frame Capture)"},
        };
        for (const auto& row : kRows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row[0]);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row[1]);
        }
        ImGui::EndTable();
    }
    UI::Notice("These are fixed and can't be bound to game buttons.");
}

void DrawControls(UI::UIContext& ctx) {
    UI::UpdateCapture(*ctx.input);
    if (ImGui::BeginTabBar("##players")) {
        for (int player = 0; player < 2; ++player) {
            const std::string label = "Player " + std::to_string(player + 1);
            if (ImGui::BeginTabItem(label.c_str())) {
                DrawPlayer(ctx, player);
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    DrawHotkeys();
}

} // namespace

UI_REGISTER(RegisterControlsSection) {
    UI::RegisterSection("Settings", "Controls", 30)
        .Keywords("keyboard gamepad controller keys buttons bindings rebind remap hotkeys input")
        .Common(DrawControls);
}
