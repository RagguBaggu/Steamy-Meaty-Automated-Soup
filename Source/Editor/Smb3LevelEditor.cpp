#include "Editor/Smb3LevelEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Editor/MapEditor.h"
#include "Packs/Smb3Catalog.h"
#include "Platform/Host.h"

namespace Editor {

namespace {

constexpr int kTagHeight = 14; // a mark with nothing drawn: a tag at its place

std::string Hex(const std::vector<uint8_t>& bytes) {
    std::string out;
    char b[4];
    for (size_t i = 0; i < bytes.size(); ++i) {
        std::snprintf(b, sizeof b, i ? " %02X" : "%02X", bytes[i]);
        out += b;
    }
    return out;
}

const char* ExtentName(Packs::Smb3Extent e) {
    switch (e) {
        case Packs::Smb3Extent::Width: return "its width";
        case Packs::Smb3Extent::Height: return "its height";
        case Packs::Smb3Extent::Both: return "its width and height";
        default: return "nothing";
    }
}

} // namespace

Smb3LevelEditor::~Smb3LevelEditor() {
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
}

void Smb3LevelEditor::Edit(Packs::Pack* pack, int level) {
    if (pack == pack_ && level == level_) return;
    pack_ = pack;
    level_ = level;
    area_ = 0;
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
    // A pack saved before E7 step 1 holds 8 KB past each area's $FF.
    if (Packs::Level* l = Current()) {
        for (size_t i = 0; i < l->smb3Areas.size(); ++i) {
            std::string why;
            if (!Packs::DecodeSmb3Area(l->smb3Areas[i], TilesetOf(static_cast<int>(i)), why)) {
                Packs::TrimSmb3Area(l->smb3Areas[i], TilesetOf(static_cast<int>(i)));
            }
        }
    }
}

void Smb3LevelEditor::SetArea(int area) {
    if (area == area_) return;
    area_ = area;
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
}

Packs::Level* Smb3LevelEditor::Current() {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return nullptr;
    Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    return level.game == Packs::Game::Smb3 ? &level : nullptr;
}

uint8_t Smb3LevelEditor::TilesetOf(int area) const {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return 1;
    const Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    if (area <= 0) return level.smb3Tileset;
    for (const Packs::Smb3Area& a : level.smb3Areas) {
        if (a.alternate == area && a.level.size() > 8) return static_cast<uint8_t>(a.level[8] & 0x0F);
    }
    return level.smb3Tileset;
}

void Smb3LevelEditor::Rebuild() {
    stale_ = false;
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
    screens_.clear();
    data_.reset();
    canvas_.reset();
    note_.clear();
    Packs::Level* level = Current();
    if (!level || level->smb3Areas.empty()) return;
    area_ = std::clamp(area_, 0, static_cast<int>(level->smb3Areas.size()) - 1);
    const Packs::Smb3Area& area = level->smb3Areas[static_cast<size_t>(area_)];
    std::string why;
    data_ = Packs::DecodeSmb3Area(area, TilesetOf(area_), why);
    if (!data_) {
        note_ = "The area's data does not read: " + why;
        return;
    }
    if (!host_.build) return;
    canvas_ = host_.build(area, TilesetOf(area_), why);
    if (!canvas_) {
        note_ = "The game did not draw it: " + why;
        return;
    }
    const LevelCanvas& picture = canvas_->picture;
    std::vector<uint32_t> screen(static_cast<size_t>(LevelCanvas::kScreenWidth) * static_cast<size_t>(picture.height));
    for (int s = 0; s < picture.screens; ++s) {
        for (int y = 0; y < picture.height; ++y) {
            std::copy_n(picture.rgba.begin() + static_cast<ptrdiff_t>(y) * picture.Width() + s * LevelCanvas::kScreenWidth,
                        LevelCanvas::kScreenWidth, screen.begin() + static_cast<ptrdiff_t>(y) * LevelCanvas::kScreenWidth);
        }
        screens_.push_back(Platform::MakeTexture(screen.data(), LevelCanvas::kScreenWidth, picture.height));
    }
}

Smb3LevelEditor::Box Smb3LevelEditor::ObjectBox(size_t index) const {
    Box box;
    if (canvas_ && index < canvas_->objects.size() && !canvas_->objects[index].Empty()) {
        const Smb3Footprint& f = canvas_->objects[index];
        box.x = f.x0 * 16, box.y = f.y0 * 16, box.w = (f.x1 - f.x0 + 1) * 16, box.h = (f.y1 - f.y0 + 1) * 16;
        return box;
    }
    if (data_ && index < data_->objects.size()) {
        const Packs::Smb3Object& o = data_->objects[index];
        box.tag = true;
        box.x = o.IsExit() ? (o.b[0] & 0x0F) * 256 : (o.Screen() * 16 + o.Column()) * 16;
        box.y = o.IsExit() ? 0 : std::min<int>(o.Row(), Smb3Layout::kRows - 1) * 16;
        box.h = kTagHeight;
    }
    return box;
}

Smb3LevelEditor::Box Smb3LevelEditor::SpriteBox(const Packs::Smb3Sprite& s) {
    Box box;
    box.x = (s.x >> 4) * 256 + (s.x & 0x0F) * 16;
    box.y = (s.y >> 4) * 256 + (s.y & 0x0F) * 16;
    return box;
}

void Smb3LevelEditor::DrawCanvas(int zoom) {
    Packs::Level* level = Current();
    if (!level) {
        ImGui::TextDisabled("Pick a level.");
        return;
    }
    if (stale_) Rebuild();
    if (!note_.empty()) {
        ImGui::TextWrapped("%s", note_.c_str());
        return;
    }
    if (screens_.empty() || !data_ || !canvas_) {
        ImGui::TextDisabled("Drawing the area...");
        return;
    }
    const int height = canvas_->picture.height;
    const float available = ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize - 4.0f;
    const float scale = zoom == 0 ? std::max(1.0f, std::floor(available / static_cast<float>(height))) : static_cast<float>(zoom);
    ImGui::BeginChild("smb3scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered()) {
        if (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f) {
            ImGui::SetScrollX(ImGui::GetScrollX() - (io.MouseWheel + io.MouseWheelH) * 64.0f * scale);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
    }
    const ImVec2 size(LevelCanvas::kScreenWidth * scale, static_cast<float>(height) * scale);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    for (size_t s = 0; s < screens_.size(); ++s) {
        if (s > 0) ImGui::SameLine(0.0f, 0.0f);
        ImGui::Image(static_cast<ImTextureID>(screens_[s]), size);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    DrawScreenEdges(draw, origin, scale, static_cast<int>(screens_.size()), height);
    auto at = [&](int x, int y) { return ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + static_cast<float>(y) * scale); };
    const int mx = static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale));
    const int my = static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale));
    const bool hovering = ImGui::IsWindowHovered();
    auto inside = [&](const Box& b) { return hovering && mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h; };
    std::string tooltip;
    const uint8_t tileset = TilesetOf(area_);
    auto mark = [&](const Box& box, ImU32 colour, bool picked, const std::string& name, const std::string& where) {
        const ImVec2 a = at(box.x, box.y), b = at(box.x + box.w, box.y + box.h);
        if (box.tag) draw->AddRectFilled(a, b, (colour & 0x00FFFFFF) | 0x60000000, 2.0f);
        draw->AddRect(a, b, picked ? IM_COL32(255, 255, 255, 255) : colour, 0.0f, 0, picked ? 3.0f : 1.5f);
        if (picked) {
            const ImVec2 t(a.x + 2.0f, box.tag ? b.y + 1.0f : a.y - ImGui::GetTextLineHeight());
            const ImVec2 s = ImGui::CalcTextSize(name.c_str());
            draw->AddRectFilled(ImVec2(t.x - 2.0f, t.y), ImVec2(t.x + s.x + 2.0f, t.y + s.y), IM_COL32(0, 0, 0, 170));
            draw->AddText(t, IM_COL32(255, 255, 255, 255), name.c_str());
        }
        if (inside(box)) tooltip = name + "\n" + where;
    };
    auto objectWhere = [](const Packs::Smb3Object& o) {
        char text[96];
        if (o.IsExit()) {
            std::snprintf(text, sizeof text, "screen %d's exit", o.b[0] & 0x0F);
        } else {
            std::snprintf(text, sizeof text, "screen %d, column %d, row %d -- %s slot $%02X", o.Screen(), o.Column(), o.Row(),
                          o.Resizable() ? "resizable" : "static", o.Index());
        }
        return std::string(text);
    };
    // The picked object's own cells, shaded under the marks.
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(canvas_->objects.size())) {
        for (const auto& [column, row] : canvas_->objects[static_cast<size_t>(pick_)].cells) {
            draw->AddRectFilled(at(column * 16, row * 16), at(column * 16 + 16, row * 16 + 16), IM_COL32(255, 255, 255, 70));
        }
    }
    for (size_t i = 0; i < data_->objects.size(); ++i) {
        const Packs::Smb3Object& o = data_->objects[i];
        const Box box = ObjectBox(i);
        const bool picked = pickKind_ == PickKind::Object && pick_ == static_cast<int>(i);
        mark(box, box.tag ? IM_COL32(200, 140, 255, 255) : IM_COL32(255, 220, 60, 230), picked,
             Packs::DescribeSmb3Object(tileset, o).name, objectWhere(o));
    }
    for (size_t i = 0; i < data_->sprites.size(); ++i) {
        const Packs::Smb3Sprite& s = data_->sprites[i];
        char where[64];
        std::snprintf(where, sizeof where, "screen %d, column %d, row %d -- sprite $%02X", s.x >> 4, s.x & 0x0F,
                      (s.y >> 4) * 16 + (s.y & 0x0F), s.id);
        mark(SpriteBox(s), IM_COL32(255, 90, 90, 255), pickKind_ == PickKind::Sprite && pick_ == static_cast<int>(i),
             Packs::Smb3SpriteName(s.id), where);
    }
    // A click picks what is under it: a sprite before an object, the last
    // drawn first.
    if (hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        pickKind_ = PickKind::None;
        pick_ = -1;
        for (int i = static_cast<int>(data_->sprites.size()) - 1; i >= 0 && pick_ < 0; --i) {
            if (inside(SpriteBox(data_->sprites[static_cast<size_t>(i)]))) Pick(PickKind::Sprite, i);
        }
        for (int i = static_cast<int>(data_->objects.size()) - 1; i >= 0 && pick_ < 0; --i) {
            if (inside(ObjectBox(static_cast<size_t>(i)))) Pick(PickKind::Object, i);
        }
    }
    if (host_.overlay) host_.overlay(draw, origin, scale, area_);
    // A right-click: "Play from here", in the area the level starts in.
    if (hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        playFromX_ = std::max(0, mx);
        playFromY_ = (std::clamp(my, 0, height - 1) / 16 + 1) * 16;
        ImGui::OpenPopup("playfrom");
    }
    if (ImGui::BeginPopup("playfrom")) {
        tooltip.clear();
        char label[64];
        std::snprintf(label, sizeof label, "Play from here (screen %d)", playFromX_ / LevelCanvas::kScreenWidth);
        if (area_ == 0) {
            if (ImGui::MenuItem(label) && host_.playFrom) host_.playFrom(level_, playFromX_, playFromY_);
        } else {
            ImGui::MenuItem("Play from here: only in the area the level starts in", nullptr, false, false);
        }
        ImGui::EndPopup();
    }
    if (!tooltip.empty()) ImGui::SetTooltip("%s", tooltip.c_str());
    ImGui::EndChild();
}

void Smb3LevelEditor::DrawInspector() {
    Packs::Level* level = Current();
    if (!level) {
        ImGui::TextDisabled("Pick an SMB3 level.");
        return;
    }
    ImGui::Text("Level: %s", level->name.c_str());
    const uint8_t tileset = TilesetOf(area_);
    ImGui::TextDisabled("Super Mario Bros. 3, %s (tileset $%X)", Packs::Smb3TilesetName(tileset), tileset);
    // The level's areas: the first is the one its panel enters.
    if (level->smb3Areas.size() > 1) {
        char current[48];
        std::snprintf(current, sizeof current, area_ == 0 ? "area 1 (the start)" : "area %d", area_ + 1);
        if (ImGui::BeginCombo("Area", current)) {
            for (int i = 0; i < static_cast<int>(level->smb3Areas.size()); ++i) {
                char label[48];
                std::snprintf(label, sizeof label, i == 0 ? "area 1 (the start)" : "area %d", i + 1);
                if (ImGui::Selectable(label, i == area_)) SetArea(i);
            }
            ImGui::EndCombo();
        }
    }
    if (!data_) {
        ImGui::TextDisabled("%s", note_.empty() ? "Drawing the area..." : note_.c_str());
        return;
    }
    ImGui::TextDisabled("%zu objects, %zu sprites%s", data_->objects.size(), data_->sprites.size(),
                        data_->hasSprites ? "" : " (a Toad house: its chest, no sprite list)");
    if (ImGui::CollapsingHeader("Picked", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
            const Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
            const Packs::Smb3ObjectInfo info = Packs::DescribeSmb3Object(tileset, o);
            ImGui::TextWrapped("Object %d: %s", pick_ + 1, info.name.c_str());
            if (!o.IsExit()) {
                ImGui::Text("Screen %d, column %d, row %d", o.Screen(), o.Column(), o.Row());
                ImGui::TextDisabled("%s slot $%02X; its size stretches %s%s%s", o.Resizable() ? "Resizable" : "Static", o.Index(),
                                    o.Resizable() ? ExtentName(info.size) : "nothing", o.b.size() > 3 ? ", its 4th byte " : "",
                                    o.b.size() > 3 ? ExtentName(info.extra) : "");
                const Smb3Footprint& f = canvas_ && static_cast<size_t>(pick_) < canvas_->objects.size()
                                             ? canvas_->objects[static_cast<size_t>(pick_)]
                                             : Smb3Footprint{};
                ImGui::TextDisabled("It writes %zu cells%s", f.cells.size(), f.Empty() ? " (it sets something else)" : "");
            }
            ImGui::TextDisabled("Bytes: %s  (offset %u in the stream)", Hex(o.b).c_str(), o.offset);
        } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
            const Packs::Smb3Sprite& s = data_->sprites[static_cast<size_t>(pick_)];
            ImGui::TextWrapped("Sprite %d: %s", pick_ + 1, Packs::Smb3SpriteName(s.id).c_str());
            ImGui::Text("Screen %d, column %d, row %d", s.x >> 4, s.x & 0x0F, (s.y >> 4) * 16 + (s.y & 0x0F));
            ImGui::TextDisabled("Bytes: %02X %02X %02X", s.id, s.x, s.y);
        } else {
            ImGui::TextDisabled("Click an object or a sprite on the canvas.");
        }
    }
    if (ImGui::CollapsingHeader("Header")) {
        for (const Packs::Smb3HeaderField& field : Packs::Smb3HeaderFields()) {
            ImGui::Text("%s: %u", field.name, field.Get(data_->header));
            if (field.note[0] != '\0' && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", field.note);
        }
        if (data_->group) {
            ImGui::TextDisabled("Its alternate-area group: on screen %d, tileset $%X", (*data_->group)[0] & 0x0F, (*data_->group)[2]);
        }
    }
    if (ImGui::CollapsingHeader("Objects")) {
        for (int i = 0; i < static_cast<int>(data_->objects.size()); ++i) {
            ImGui::PushID(i);
            const std::string label = std::to_string(i + 1) + ". " + Packs::DescribeSmb3Object(tileset, data_->objects[static_cast<size_t>(i)]).name;
            if (ImGui::Selectable(label.c_str(), pickKind_ == PickKind::Object && pick_ == i)) Pick(PickKind::Object, i);
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("Sprites")) {
        for (int i = 0; i < static_cast<int>(data_->sprites.size()); ++i) {
            ImGui::PushID(10000 + i);
            const std::string label = std::to_string(i + 1) + ". " + Packs::Smb3SpriteName(data_->sprites[static_cast<size_t>(i)].id);
            if (ImGui::Selectable(label.c_str(), pickKind_ == PickKind::Sprite && pick_ == i)) Pick(PickKind::Sprite, i);
            ImGui::PopID();
        }
    }
}

} // namespace Editor
