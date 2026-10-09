#include "Editor/TestMarks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Editor {

namespace {

// From a player's Y to his feet: both games keep the top of a big player's
// 32-pixel box, whatever his size (small SMB1 Mario stands on 1-1's ground,
// Y $D0, at Y $B0).
constexpr int kFeetBelowY = 0x20;

} // namespace

std::optional<PlayerSpot> PlayerSpotNow(uint8_t gameX2, const uint8_t* wram) {
    PlayerSpot spot;
    if (gameX2 == 2 || gameX2 == 4) {
        spot.x = wram[0x0078] << 8 | wram[0x0219];
        spot.y = (wram[0x00BB] - 1) * 0x100 + wram[0x0237] + kFeetBelowY;
        spot.area = static_cast<uint32_t>(wram[0x00FA] | wram[0x00FB] << 8 | wram[0x00FC] << 16);
        return spot;
    }
    if (gameX2 == 8) {
        spot.x = wram[0x0043] << 8 | wram[0x005E];
        spot.y = (wram[0x0055] << 8 | wram[0x0070]) + kFeetBelowY;
        spot.area = static_cast<uint32_t>(wram[0x1EBB] | wram[0x1EBC] << 8 | wram[0x1EBD] << 16) |
                    static_cast<uint32_t>(wram[0x070A] & 0x3F) << 24 | (wram[0x1EB8] != 0 ? 0x40000000u : 0u);
        return spot;
    }
    return std::nullopt;
}

int StartYForFeet(uint8_t, int feetY) {
    return feetY - kFeetBelowY;
}

std::string ClockText(double seconds) {
    char text[32];
    if (seconds < 60.0) {
        std::snprintf(text, sizeof text, "%.1f s", seconds);
    } else {
        const int whole = static_cast<int>(seconds);
        std::snprintf(text, sizeof text, "%d:%02d", whole / 60, whole % 60);
    }
    return text;
}

void DrawTestMarks(ImDrawList* draw, ImVec2 origin, float scale, const std::vector<TestMark>& marks, uint32_t area) {
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    std::string hovered;
    for (const TestMark& mark : marks) {
        if (mark.area != area) continue;
        const bool died = mark.result == Games::ForeignResult::Died;
        const ImVec2 at(origin.x + (static_cast<float>(mark.x) + 8.0f) * scale, origin.y + static_cast<float>(mark.y) * scale);
        const float r = std::max(6.0f, 5.0f * scale);
        const ImVec2 centre(at.x, at.y - r);
        std::string label;
        if (died) {
            // A skull: a red disc with two eyes.
            draw->AddCircleFilled(centre, r, IM_COL32(200, 30, 30, 230));
            draw->AddCircle(centre, r, IM_COL32(255, 255, 255, 230), 0, 1.5f);
            draw->AddCircleFilled(ImVec2(centre.x - r * 0.35f, centre.y - r * 0.1f), r * 0.22f, IM_COL32(255, 255, 255, 255));
            draw->AddCircleFilled(ImVec2(centre.x + r * 0.35f, centre.y - r * 0.1f), r * 0.22f, IM_COL32(255, 255, 255, 255));
            label = "died at " + ClockText(mark.seconds);
        } else {
            // A flag: a pole and a green pennant.
            const ImVec2 top(at.x, at.y - r * 3.0f);
            draw->AddLine(top, at, IM_COL32(255, 255, 255, 255), 2.0f);
            draw->AddTriangleFilled(top, ImVec2(top.x + r * 1.8f, top.y + r * 0.6f), ImVec2(top.x, top.y + r * 1.2f),
                                    IM_COL32(40, 210, 70, 240));
            label = std::string(mark.result == Games::ForeignResult::ClearedBoss ? "boss beaten in " : "cleared in ") +
                    ClockText(mark.seconds);
        }
        const ImVec2 size = ImGui::CalcTextSize(label.c_str());
        const ImVec2 text(at.x + r + 3.0f, centre.y - size.y * 0.5f);
        draw->AddRectFilled(ImVec2(text.x - 2.0f, text.y), ImVec2(text.x + size.x + 2.0f, text.y + size.y), IM_COL32(0, 0, 0, 170));
        draw->AddText(text, died ? IM_COL32(255, 160, 160, 255) : IM_COL32(160, 255, 170, 255), label.c_str());
        const float dx = mouse.x - centre.x, dy = mouse.y - centre.y;
        if (dx * dx + dy * dy <= r * r * 2.0f) hovered = label;
    }
    if (!hovered.empty() && ImGui::IsWindowHovered()) ImGui::SetTooltip("%s", hovered.c_str());
}

} // namespace Editor
