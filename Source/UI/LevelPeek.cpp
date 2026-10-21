#include "UI/LevelPeek.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <optional>
#include <string>

#include "Games/SMAS/Boot.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMB3/Game.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Record.h"
#include "UI/CVar.h"
#include "UI/UIContext.h"

namespace UI {

namespace {

constexpr const char* kGameLabels[Randomizer::kGameCount] = {"SMB1", "The Lost Levels", "SMB2", "SMB3"};
constexpr uint8_t kGameX2Smb3 = 0x08;

// A level of `game`'s catalogue (Randomizer::Levels' index), by its own name:
// "4-1", "D-4", "World 1 Fortress".
std::string LevelName(uint8_t game, uint16_t index) {
    const auto levels = Randomizer::Levels(game);
    if (index >= levels.size()) return "?";
    const Randomizer::LevelEntry& e = levels[index];
    return Randomizer::LocationName(game == 3 ? Randomizer::Smb3LevelClearLocation(e.id)
                                              : Randomizer::LevelClearLocation(game, e.world, e.level));
}

// What a level-map entry of `slotGame`'s plays: its game and level.
std::string ContentName(uint8_t slotGame, uint16_t entry) {
    const bool foreign = Randomizer::IsForeignContent(entry);
    const uint8_t game = foreign ? Randomizer::ForeignContentGame(entry) : slotGame;
    const uint16_t index = foreign ? Randomizer::ForeignContentIndex(entry) : entry;
    if (game >= Randomizer::kGameCount) return "?";
    return std::string(kGameLabels[game]) + " " + LevelName(game, index);
}

// A rounded box with `text`, its bottom centre at (x, bottom) in screen
// pixels, kept inside the picture; `arrow` adds a small point under it.
void DrawBox(UIContext& ctx, float x, float bottom, const std::string& text, bool arrow) {
    const float px = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f;
    ImFont* font = ImGui::GetFont();
    const float fontSize = std::max(13.0f, 7.0f * px), pad = 3.0f * px;
    const ImVec2 size = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
    const float w = size.x + 2.0f * pad, h = size.y + 2.0f * pad, tip = arrow ? 3.0f * px : 0.0f;
    const float left = std::clamp(x - w / 2.0f, ctx.pictureMinX + 2.0f, ctx.pictureMaxX - 2.0f - w);
    const float top = std::max(bottom - tip - h, ctx.pictureMinY + 2.0f);
    const ImVec2 lo(left, top), hi(left + w, top + h);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImU32 fill = IM_COL32(16, 18, 30, 225), edge = IM_COL32(120, 180, 255, 230);
    dl->AddRectFilled(lo, hi, fill, 3.0f * px);
    dl->AddRect(lo, hi, edge, 3.0f * px, 0, std::max(1.0f, 0.75f * px));
    if (arrow) {
        const float ax = std::clamp(x, lo.x + 3.0f * px, hi.x - 3.0f * px);
        dl->AddTriangleFilled(ImVec2(ax - tip, hi.y), ImVec2(ax + tip, hi.y), ImVec2(ax, hi.y + tip), fill);
    }
    dl->AddText(font, fontSize, ImVec2(lo.x + pad, lo.y + pad), IM_COL32(255, 255, 255, 240), text.c_str());
}

// SMB3's map: the panel under the player.
void DrawMapPeek(UIContext& ctx, Games::SMAS::Cartridge& cart) {
    if (cart.ActiveGameX2() != kGameX2Smb3 || cart.InDetour()) return;
    const std::optional<Games::SMB3::Game::MapPanelPeek> peek = cart.Smb3().MapPanelUnderPlayer();
    if (!peek || peek->screenX < -8 || peek->screenX > 0xF8) return;
    const float sx = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f, sy = (ctx.pictureMaxY - ctx.pictureMinY) / 224.0f;
    const float x = ctx.pictureMinX + (static_cast<float>(peek->screenX) + 8.0f) * sx;
    const float bottom = ctx.pictureMinY + (static_cast<float>(peek->screenY) - 1.0f) * sy;
    DrawBox(ctx, x, bottom, ContentName(3, peek->content), true);
}

// Game select: the open SMB1, The Lost Levels or SMB2 window's selection.
void DrawFileSelectPeek(UIContext& ctx, Games::SMAS::Cartridge& cart) {
    if (cart.ActiveGameX2() != 0 || ctx.saveData == nullptr) return;
    Games::SMAS::Boot& shell = cart.Shell();
    const std::optional<int> window = shell.FileWindowGame();
    if (!window || *window > 2) return;
    const uint8_t game = static_cast<uint8_t>(*window);
    const int file = shell.SelectedFile();
    const Randomizer::Record* record = ctx.saveData->Records().Find(file, game);
    if (record == nullptr || record->levelMap.empty()) return;
    const int chunk = file * 4 + game;
    const int world = shell.DebugSelectedWorld(chunk), level = shell.DebugSelectedLevel(chunk);
    const auto levels = Randomizer::Levels(game);
    for (size_t i = 0; i < levels.size() && i < record->levelMap.size(); ++i) {
        if (levels[i].world + 1 != world || levels[i].level + 1 != level) continue;
        const std::string text = LevelName(game, static_cast<uint16_t>(i)) + " plays " + ContentName(game, record->levelMap[i]);
        const float px = (ctx.pictureMaxX - ctx.pictureMinX) / 256.0f;
        DrawBox(ctx, (ctx.pictureMinX + ctx.pictureMaxX) / 2.0f, ctx.pictureMinY + 26.0f * px, text, false);
        return;
    }
}

} // namespace

void DrawLevelPeek(UIContext& ctx) {
    Games::SMAS::Cartridge* cart = ctx.Cart();
    if (cart == nullptr || ctx.pictureMaxX <= ctx.pictureMinX || !CVarGetBool(kCVarLevelPeek, true)) return;
    DrawMapPeek(ctx, *cart);
    DrawFileSelectPeek(ctx, *cart);
}

} // namespace UI
