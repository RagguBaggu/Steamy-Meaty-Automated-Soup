#include "Editor/Smb3LevelEditor.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "Editor/MapEditor.h"
#include "Platform/Host.h"

namespace Editor {

namespace {

constexpr int kUndoDepth = 200;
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
        default: return "nothing seen";
    }
}

// The sprites a palette offers: every named one but the unused and the
// crashing (Notes.txt's "Unknown"/"Crashes" entries).
std::vector<uint8_t> SpritePalette() {
    std::vector<uint8_t> ids;
    for (int id = 0; id <= 0xD6; ++id) {
        const std::string name = Packs::Smb3SpriteName(static_cast<uint8_t>(id));
        std::string lower = name;
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lower.rfind("unknown", 0) == 0 || lower.find("crash") != std::string::npos || lower.rfind("sprite $", 0) == 0) continue;
        ids.push_back(static_cast<uint8_t>(id));
    }
    return ids;
}

} // namespace

Smb3LevelEditor::~Smb3LevelEditor() {
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
    for (uint64_t t : paletteTextures_) Platform::DestroyTexture(t);
}

void Smb3LevelEditor::Edit(Packs::Pack* pack, int level) {
    if (pack == pack_ && level == level_) return;
    pack_ = pack;
    level_ = level;
    area_ = 0;
    pickKind_ = PickKind::None;
    pick_ = -1;
    dragging_ = false;
    placingObject_.reset();
    placingSprite_.reset();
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

void Smb3LevelEditor::Forget() {
    Edit(nullptr, -1);
    undo_.clear();
    redo_.clear();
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
    if (canvas_->layout.vertical) {
        // A texture a screen, top to bottom (15 rows of 16 pixels each).
        constexpr int kScreenHeight = Smb3Layout::kVerticalScreenRows * 16;
        for (int y0 = 0; y0 < picture.height; y0 += kScreenHeight) {
            const int h = std::min(kScreenHeight, picture.height - y0);
            screens_.push_back(Platform::MakeTexture(picture.rgba.data() + static_cast<ptrdiff_t>(y0) * picture.Width(),
                                                     picture.Width(), h));
        }
        return;
    }
    std::vector<uint32_t> screen(static_cast<size_t>(LevelCanvas::kScreenWidth) * static_cast<size_t>(picture.height));
    for (int s = 0; s < picture.screens; ++s) {
        for (int y = 0; y < picture.height; ++y) {
            std::copy_n(picture.rgba.begin() + static_cast<ptrdiff_t>(y) * picture.Width() + s * LevelCanvas::kScreenWidth,
                        LevelCanvas::kScreenWidth, screen.begin() + static_cast<ptrdiff_t>(y) * LevelCanvas::kScreenWidth);
        }
        screens_.push_back(Platform::MakeTexture(screen.data(), LevelCanvas::kScreenWidth, picture.height));
    }
}

void Smb3LevelEditor::Change() {
    if (Packs::Level* level = Current()) {
        std::vector<Packs::Level>& undo = undo_[level_];
        undo.push_back(*level);
        if (static_cast<int>(undo.size()) > kUndoDepth) undo.erase(undo.begin());
        redo_[level_].clear();
    }
}

int Smb3LevelEditor::PlaceSprite(size_t index) {
    // CODE_29A188's per-screen index walks the list in order, counting each
    // screen's entries ($1B41's screen; a vertical area's $1B42, its Y's
    // page) until one is on another screen: an entry after a later screen's
    // is never spawned. So the sprite goes before the first entry on a later
    // screen than its own. Only it moves: a cartridge list out of that order
    // keeps its own (4-3's pipe shaft has a Goomba it never spawns).
    const bool vertical = Vertical();
    auto screen = [vertical](const Packs::Smb3Sprite& s) { return (vertical ? s.y : s.x) >> 4; };
    const Packs::Smb3Sprite moved = data_->sprites[index];
    data_->sprites.erase(data_->sprites.begin() + static_cast<ptrdiff_t>(index));
    size_t at = 0;
    while (at < data_->sprites.size() && screen(data_->sprites[at]) <= screen(moved)) ++at;
    data_->sprites.insert(data_->sprites.begin() + static_cast<ptrdiff_t>(at), moved);
    return static_cast<int>(at);
}

void Smb3LevelEditor::Commit(bool keepPick) {
    Packs::Level* level = Current();
    if (!level || !data_ || area_ >= static_cast<int>(level->smb3Areas.size())) return;
    data_->Place();
    Packs::Smb3Area& area = level->smb3Areas[static_cast<size_t>(area_)];
    area.level = data_->LevelBytes();
    area.sprites = data_->SpriteBytes();
    if (!keepPick) {
        pickKind_ = PickKind::None;
        pick_ = -1;
    }
    stale_ = true;
    if (host_.edited) host_.edited();
}

bool Smb3LevelEditor::MovePicked(int column, int row) {
    if (!data_ || column < 0 || column >= MaxColumns() || row < 0 || row >= MaxRows()) return false;
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
        if (o.IsExit()) return false; // (an exit belongs to a screen, not a place)
        Change();
        o.PlaceAt(Vertical(), column, row);
    } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        Change();
        data_->sprites[static_cast<size_t>(pick_)].PlaceAt(Vertical(), column, row);
        pick_ = PlaceSprite(static_cast<size_t>(pick_));
    } else {
        return false;
    }
    Commit(true);
    return true;
}

bool Smb3LevelEditor::DeletePicked() {
    if (!data_) return false;
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        Change();
        data_->objects.erase(data_->objects.begin() + pick_);
    } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        Change();
        data_->sprites.erase(data_->sprites.begin() + pick_);
    } else {
        return false;
    }
    Commit(false);
    return true;
}

bool Smb3LevelEditor::AddObject(const Packs::Smb3Object& kind, int column, int row) {
    if (!data_ || column < 0 || column >= MaxColumns() || row < 0 || row >= MaxRows()) return false;
    Change();
    Packs::Smb3Object o = kind;
    if (o.IsExit()) {
        // An exit is its screen's: the one across, or down a vertical area.
        const int screen = Vertical() ? row / Smb3Layout::kVerticalScreenRows : column / 16;
        o.b[0] = static_cast<uint8_t>(0xE0 | (screen & 0x0F));
    } else {
        o.PlaceAt(Vertical(), column, row);
    }
    data_->objects.push_back(o); // last: drawn over what is there
    Pick(PickKind::Object, static_cast<int>(data_->objects.size()) - 1);
    Commit(true);
    return true;
}

bool Smb3LevelEditor::AddSprite(uint8_t id, int column, int row) {
    if (!data_ || !data_->hasSprites || data_->sprites.size() >= kMaxSprites || column < 0 || column >= MaxColumns() || row < 0 ||
        row >= MaxRows()) {
        return false;
    }
    Change();
    Packs::Smb3Sprite s{id, 0, 0};
    s.PlaceAt(Vertical(), column, row);
    data_->sprites.push_back(s);
    Pick(PickKind::Sprite, PlaceSprite(data_->sprites.size() - 1));
    Commit(true);
    return true;
}

std::array<int, 4> Smb3LevelEditor::PickedBox() const {
    if (!data_ || pickKind_ != PickKind::Object || pick_ < 0 || pick_ >= static_cast<int>(data_->objects.size())) return {};
    const Box box = ObjectBox(static_cast<size_t>(pick_));
    return {box.x, box.y, box.w, box.h};
}

bool Smb3LevelEditor::ResizePickedTo(int x, int y) {
    if (!data_ || pickKind_ != PickKind::Object || pick_ < 0 || pick_ >= static_cast<int>(data_->objects.size())) return false;
    const Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
    if (!o.Resizable()) return false;
    const Packs::Smb3Extent extent = Packs::DescribeSmb3Object(TilesetOf(area_), o).size;
    const Box box = ObjectBox(static_cast<size_t>(pick_));
    const int dx = static_cast<int>(std::lround(static_cast<float>(x - (box.x + box.w)) / 16.0f));
    const int dy = static_cast<int>(std::lround(static_cast<float>(y - (box.y + box.h)) / 16.0f));
    const int delta = extent == Packs::Smb3Extent::Height ? dy : extent == Packs::Smb3Extent::Both ? (std::abs(dx) >= std::abs(dy) ? dx : dy) : dx;
    const int size = std::clamp((o.b[2] & 0x0F) + delta, 0, 15);
    if (size == (o.b[2] & 0x0F)) return false;
    return SetPickedSize(size);
}

bool Smb3LevelEditor::SetPickedSize(int size) {
    if (!data_ || pickKind_ != PickKind::Object || pick_ < 0 || pick_ >= static_cast<int>(data_->objects.size())) return false;
    Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
    if (o.IsExit() || !o.Resizable() || size < 0 || size > 15) return false;
    Change();
    o.b[2] = static_cast<uint8_t>((o.b[2] & 0xF0) | size);
    // A five-byte object at size 0 (CODE_2A8674) takes a byte more.
    const size_t n = Packs::Smb3ObjectSize(TilesetOf(area_), o.b[0], o.b[2]);
    while (o.b.size() < n) o.b.push_back(0x03);
    o.b.resize(n);
    Commit(true);
    return true;
}

bool Smb3LevelEditor::SetPickedByte(int k, uint8_t value) {
    if (!data_ || pickKind_ != PickKind::Object || pick_ < 0 || pick_ >= static_cast<int>(data_->objects.size())) return false;
    Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
    if (k < 1 || k >= static_cast<int>(o.b.size()) || (k < 3 && !o.IsExit())) return false;
    Change();
    o.b[static_cast<size_t>(k)] = value;
    Commit(true);
    return true;
}

bool Smb3LevelEditor::SetHeaderField(size_t field, uint8_t value) {
    const std::vector<Packs::Smb3HeaderField>& fields = Packs::Smb3HeaderFields();
    if (!data_ || field >= fields.size()) return false;
    Change();
    fields[field].Set(data_->header, value);
    Commit(true);
    return true;
}

bool Smb3LevelEditor::AddArea() {
    Packs::Level* level = Current();
    if (!level || !data_) return false;
    Change();
    Packs::Smb3Area area;
    area.level.assign(data_->header.begin(), data_->header.end());
    area.level.push_back(0xFF);
    area.sprites = {0x00, 0xFF};
    level->smb3Areas.push_back(std::move(area));
    SetArea(static_cast<int>(level->smb3Areas.size()) - 1);
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

bool Smb3LevelEditor::RemoveArea() {
    Packs::Level* level = Current();
    if (!level || area_ <= 0 || area_ >= static_cast<int>(level->smb3Areas.size())) return false;
    Change();
    level->smb3Areas.erase(level->smb3Areas.begin() + area_);
    for (Packs::Smb3Area& a : level->smb3Areas) {
        if (a.alternate == area_) a.alternate = -1;
        else if (a.alternate > area_) --a.alternate;
    }
    SetArea(area_ - 1);
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

bool Smb3LevelEditor::LinkArea(int target) {
    Packs::Level* level = Current();
    if (!level || target < -1 || target >= static_cast<int>(level->smb3Areas.size()) || target == area_) return false;
    Change();
    level->smb3Areas[static_cast<size_t>(area_)].alternate = static_cast<int16_t>(target);
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

bool Smb3LevelEditor::SetChest(uint32_t chest) {
    Packs::Level* level = Current();
    if (!level || !data_ || data_->hasSprites) return false;
    Change();
    level->smb3Areas[static_cast<size_t>(area_)].chest = chest & 0xFFFFFF;
    if (host_.edited) host_.edited();
    return true;
}

void Smb3LevelEditor::Undo() {
    Packs::Level* level = Current();
    if (!level || undo_[level_].empty()) return;
    redo_[level_].push_back(*level);
    *level = undo_[level_].back();
    undo_[level_].pop_back();
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
    if (host_.edited) host_.edited();
}

void Smb3LevelEditor::Redo() {
    Packs::Level* level = Current();
    if (!level || redo_[level_].empty()) return;
    undo_[level_].push_back(*level);
    *level = redo_[level_].back();
    redo_[level_].pop_back();
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
    if (host_.edited) host_.edited();
}

void Smb3LevelEditor::HandleKeys() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        placingObject_.reset();
        placingSprite_.reset();
        dragging_ = false;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) Undo();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) Redo();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) DeletePicked();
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
        const bool vertical = Vertical();
        box.tag = true;
        if (o.IsExit()) { // at its screen's top-left
            box.x = vertical ? 0 : (o.b[0] & 0x0F) * 256;
            box.y = vertical ? (o.b[0] & 0x0F) * Smb3Layout::kVerticalScreenRows * 16 : 0;
        } else {
            box.x = o.CellColumn(vertical) * 16;
            box.y = std::min(o.CellRow(vertical), MaxRows() - 1) * 16;
        }
        box.h = kTagHeight;
    }
    return box;
}

Smb3LevelEditor::Box Smb3LevelEditor::SpriteBox(const Packs::Smb3Sprite& s) const {
    Box box;
    box.x = s.CellColumn(Vertical()) * 16;
    box.y = s.CellRow() * 16;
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
    const bool vertical = canvas_->layout.vertical;
    // Fit: a horizontal area's height in the pane, a vertical one's width.
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float fit = vertical ? std::floor((room.x - ImGui::GetStyle().ScrollbarSize - 4.0f) / LevelCanvas::kScreenWidth)
                               : std::floor((room.y - ImGui::GetStyle().ScrollbarSize - 4.0f) / static_cast<float>(height));
    const float scale = zoom == 0 ? std::max(1.0f, fit) : static_cast<float>(zoom);
    ImGui::BeginChild("smb3scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered()) {
        // The wheel scrolls along the area: sideways, or (ImGui's own) down.
        if (!vertical && (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f)) {
            ImGui::SetScrollX(ImGui::GetScrollX() - (io.MouseWheel + io.MouseWheelH) * 64.0f * scale);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            if (vertical) ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
            else ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
        }
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    if (vertical) {
        constexpr int kScreenHeight = Smb3Layout::kVerticalScreenRows * 16;
        for (size_t s = 0; s < screens_.size(); ++s) {
            const int h = std::min(kScreenHeight, height - static_cast<int>(s) * kScreenHeight);
            ImGui::Image(static_cast<ImTextureID>(screens_[s]), ImVec2(LevelCanvas::kScreenWidth * scale, static_cast<float>(h) * scale));
        }
    } else {
        const ImVec2 size(LevelCanvas::kScreenWidth * scale, static_cast<float>(height) * scale);
        for (size_t s = 0; s < screens_.size(); ++s) {
            if (s > 0) ImGui::SameLine(0.0f, 0.0f);
            ImGui::Image(static_cast<ImTextureID>(screens_[s]), size);
        }
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (vertical) {
        // Where its screens meet: a line across at every 15 rows, and each
        // screen's number.
        for (size_t s = 0; s < screens_.size(); ++s) {
            const float y = origin.y + static_cast<float>(s) * Smb3Layout::kVerticalScreenRows * 16.0f * scale;
            if (s > 0) {
                draw->AddLine(ImVec2(origin.x, y), ImVec2(origin.x + LevelCanvas::kScreenWidth * scale, y), IM_COL32(255, 200, 0, 200), 1.5f);
            }
            draw->AddText(ImVec2(origin.x + 4.0f, y + 2.0f), IM_COL32(255, 200, 0, 230), ("screen " + std::to_string(s)).c_str());
        }
    } else {
        DrawScreenEdges(draw, origin, scale, static_cast<int>(screens_.size()), height);
    }
    auto at = [&](int x, int y) { return ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + static_cast<float>(y) * scale); };
    const int mx = static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale));
    const int my = static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale));
    const bool hovering = ImGui::IsWindowHovered();
    const int cellX = std::clamp(mx / 16, 0, MaxColumns() - 1), cellRow = std::clamp(my / 16, 0, MaxRows() - 1);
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
    auto objectWhere = [vertical](const Packs::Smb3Object& o) {
        char text[96];
        if (o.IsExit()) {
            std::snprintf(text, sizeof text, "screen %d's exit", o.b[0] & 0x0F);
        } else {
            std::snprintf(text, sizeof text, "screen %d, column %d, row %d -- %s slot $%02X", o.Screen(), o.Column(),
                          vertical ? o.Row() & 0x0F : o.Row(), o.Resizable() ? "resizable" : "static", o.Index());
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
        std::snprintf(where, sizeof where, "column %d, row %d -- sprite $%02X", s.CellColumn(vertical), s.CellRow(), s.id);
        mark(SpriteBox(s), IM_COL32(255, 90, 90, 255), pickKind_ == PickKind::Sprite && pick_ == static_cast<int>(i),
             Packs::Smb3SpriteName(s.id), where);
    }
    // Where a placement or a drag would put the entry: its mark at the cell.
    auto ghost = [&](Box box) {
        draw->AddRectFilled(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 60));
        draw->AddRect(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 220), 0.0f, 0, 2.0f);
    };
    if (placingObject_ || placingSprite_) {
        if (hovering) {
            ghost(Box{cellX * 16, cellRow * 16, 16, 16, false});
            tooltip = "Click to place: " + placingName_ + "\n(Esc: cancel)";
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (placingObject_) AddObject(*placingObject_, cellX, cellRow);
                else AddSprite(*placingSprite_, cellX, cellRow);
                placingObject_.reset();
                placingSprite_.reset();
            }
        }
    } else {
        // The picked resizable object's size handle: its right edge, its
        // bottom or its corner (what its size nibble grows), dragged to
        // resize it -- a step of the nibble for each cell.
        bool onHandle = false;
        if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size()) && !dragging_ &&
            data_->objects[static_cast<size_t>(pick_)].Resizable()) {
            const Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
            const Packs::Smb3Extent extent = Packs::DescribeSmb3Object(TilesetOf(area_), o).size;
            if (extent != Packs::Smb3Extent::None) {
                const Box box = ObjectBox(static_cast<size_t>(pick_));
                const bool right = extent != Packs::Smb3Extent::Height, down = extent != Packs::Smb3Extent::Width;
                const int hx = right ? box.x + box.w : box.x + box.w / 2, hy = down ? box.y + box.h : box.y + box.h / 2;
                draw->AddRectFilled(at(hx - 3, hy - 3), at(hx + 3, hy + 3), IM_COL32(0, 220, 255, 255));
                onHandle = hovering && std::abs(mx - hx) <= 4 && std::abs(my - hy) <= 4;
                if (onHandle || resizing_) {
                    ImGui::SetMouseCursor(right && down ? ImGuiMouseCursor_ResizeNWSE : right ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
                    tooltip = "Drag to resize (its size: a step a cell)";
                }
                if (resizing_) {
                    Box g = box;
                    if (right) g.w = std::max(16, (mx - box.x + 8) / 16 * 16);
                    if (down) g.h = std::max(16, (my - box.y + 8) / 16 * 16);
                    ghost(g);
                    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                        resizing_ = false;
                        ResizePickedTo(mx, my);
                    }
                    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) resizing_ = false;
                }
            }
        }
        if (onHandle && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            resizing_ = true;
        } else if (!resizing_ && hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            pickKind_ = PickKind::None;
            pick_ = -1;
            for (int i = static_cast<int>(data_->sprites.size()) - 1; i >= 0 && pick_ < 0; --i) {
                if (inside(SpriteBox(data_->sprites[static_cast<size_t>(i)]))) Pick(PickKind::Sprite, i);
            }
            for (int i = static_cast<int>(data_->objects.size()) - 1; i >= 0 && pick_ < 0; --i) {
                if (inside(ObjectBox(static_cast<size_t>(i)))) Pick(PickKind::Object, i);
            }
            dragging_ = pick_ >= 0;
            dragFrom_ = io.MousePos;
        }
        const float dx = io.MousePos.x - dragFrom_.x, dy = io.MousePos.y - dragFrom_.y;
        const bool dragged = dx * dx + dy * dy > 16.0f;
        if (dragging_ && pick_ >= 0) {
            // The entry's own place, moved by the drag in whole cells.
            int column = 0, row = 0;
            if (pickKind_ == PickKind::Object && pick_ < static_cast<int>(data_->objects.size())) {
                const Packs::Smb3Object& o = data_->objects[static_cast<size_t>(pick_)];
                column = o.CellColumn(vertical), row = o.CellRow(vertical);
            } else if (pickKind_ == PickKind::Sprite && pick_ < static_cast<int>(data_->sprites.size())) {
                const Packs::Smb3Sprite& s = data_->sprites[static_cast<size_t>(pick_)];
                column = s.CellColumn(vertical), row = s.CellRow();
            }
            const int toColumn = column + static_cast<int>(std::lround(dx / (16.0f * scale)));
            const int toRow = row + static_cast<int>(std::lround(dy / (16.0f * scale)));
            if (dragged) {
                Box box = pickKind_ == PickKind::Object ? ObjectBox(static_cast<size_t>(pick_))
                                                        : SpriteBox(data_->sprites[static_cast<size_t>(pick_)]);
                box.x += (toColumn - column) * 16, box.y += (toRow - row) * 16;
                ghost(box);
            }
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                dragging_ = false;
                if (dragged && (toColumn != column || toRow != row)) MovePicked(toColumn, toRow);
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = false;
        }
    }
    if (host_.overlay) host_.overlay(draw, origin, scale, area_);
    // A right-click: "Play from here", in the area shown.
    if (hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        playFromX_ = std::max(0, mx);
        playFromY_ = (std::clamp(my, 0, height - 1) / 16 + 1) * 16;
        ImGui::OpenPopup("playfrom");
    }
    if (ImGui::BeginPopup("playfrom")) {
        tooltip.clear();
        char label[64];
        std::snprintf(label, sizeof label, "Play from here (screen %d)",
                      Vertical() ? (playFromY_ - 1) / LevelCanvas::kVerticalScreenHeight : playFromX_ / LevelCanvas::kScreenWidth);
        if (ImGui::MenuItem(label) && host_.playFrom) host_.playFrom(level_, area_, playFromX_, playFromY_);
        ImGui::EndPopup();
    }
    if (!tooltip.empty()) ImGui::SetTooltip("%s", tooltip.c_str());
    ImGui::EndChild();
}

void Smb3LevelEditor::DrawPickedFields(uint8_t tileset) {
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        const Packs::Smb3Object o = data_->objects[static_cast<size_t>(pick_)];
        const Packs::Smb3ObjectInfo info = Packs::DescribeSmb3Object(tileset, o);
        ImGui::TextWrapped("Object %d: %s", pick_ + 1, info.name.c_str());
        if (o.IsExit()) {
            // CODE_23BED4: byte 1 to Level_SubscreenExitProperties, byte 2 to
            // its entrance X, for the screen in byte 0's low nibble.
            ImGui::Text("Screen %d's exit", o.b[0] & 0x0F);
            ImGui::TextDisabled("Where a pipe or door on this screen leads (CODE_29E11A):");
            int properties = o.b[1], entrance = o.b[2];
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputInt("Properties", &properties, 1, 16, ImGuiInputTextFlags_CharsHexadecimal)) {
                SetPickedByte(1, static_cast<uint8_t>(std::clamp(properties, 0, 255)));
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Bits 0-3: the arrival's kind (3 and up: on a metatile's edge)\n"
                                  "bits 4-6: its height (DATA_21EF8E)\nbit 7: a vertical area");
            }
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputInt("Arrival X", &entrance, 1, 16, ImGuiInputTextFlags_CharsHexadecimal)) {
                SetPickedByte(2, static_cast<uint8_t>(std::clamp(entrance, 0, 255)));
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Screen in the low nibble, column in the high nibble");
        } else {
            ImGui::Text("Screen %d, column %d, row %d", o.Screen(), o.Column(), Vertical() ? o.Row() & 0x0F : o.Row());
            ImGui::TextDisabled("%s slot $%02X", o.Resizable() ? "Resizable" : "Static", o.Index());
            if (o.Resizable()) {
                int size = o.b[2] & 0x0F;
                if (ImGui::SliderInt("Size", &size, 0, 15)) SetPickedSize(size);
                ImGui::SameLine();
                ImGui::TextDisabled("(%s)", ExtentName(info.size));
            }
            for (int k = 3; k < static_cast<int>(o.b.size()); ++k) {
                int v = o.b[static_cast<size_t>(k)];
                char label[24];
                std::snprintf(label, sizeof label, k == 3 ? "4th byte" : "5th byte");
                if (ImGui::SliderInt(label, &v, 0, 255)) SetPickedByte(k, static_cast<uint8_t>(v));
                if (k == 3) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(%s)", ExtentName(info.extra));
                }
            }
            const Smb3Footprint f = canvas_ && static_cast<size_t>(pick_) < canvas_->objects.size()
                                        ? canvas_->objects[static_cast<size_t>(pick_)]
                                        : Smb3Footprint{};
            ImGui::TextDisabled("It writes %zu cells%s", f.cells.size(), f.Empty() ? " (it sets something else)" : "");
        }
        ImGui::TextDisabled("Bytes: %s  (offset %u in the stream)", Hex(o.b).c_str(), o.offset);
        if (ImGui::Button("Delete")) DeletePicked();
    } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        const Packs::Smb3Sprite s = data_->sprites[static_cast<size_t>(pick_)];
        ImGui::TextWrapped("Sprite %d: %s", pick_ + 1, Packs::Smb3SpriteName(s.id).c_str());
        ImGui::Text("Column %d, row %d", s.CellColumn(Vertical()), s.CellRow());
        ImGui::TextDisabled("Bytes: %02X %02X %02X", s.id, s.x, s.y);
        if (ImGui::Button("Delete")) DeletePicked();
    } else {
        ImGui::TextDisabled("Click an object or a sprite on the canvas,\nor pick one from the palette to add.");
    }
}

void Smb3LevelEditor::DrawPalette(uint8_t tileset) {
    // Its pictures, the game's own: each object alone after this area's
    // header, drawn once per tileset (host's pictures).
    if (paletteTileset_ != tileset && canvas_ && host_.pictures) {
        paletteTileset_ = tileset;
        for (uint64_t t : paletteTextures_) Platform::DestroyTexture(t);
        paletteTextures_.clear();
        paletteSizes_.clear();
        palette_ = Packs::Smb3ObjectPalette(tileset);
        std::vector<Packs::Smb3Object> objects;
        for (const Packs::Smb3ObjectKind& k : palette_) objects.push_back(k.object);
        const std::vector<Smb3Picture> pictures = host_.pictures(canvas_->stage, objects);
        for (const Smb3Picture& p : pictures) {
            if (p.rgba.empty()) {
                paletteTextures_.push_back(0);
                paletteSizes_.emplace_back(0.0f, 0.0f);
                continue;
            }
            paletteTextures_.push_back(Platform::MakeTexture(p.rgba.data(), p.w, p.h));
            paletteSizes_.emplace_back(static_cast<float>(p.w), static_cast<float>(p.h));
        }
    }
    ImGui::TextDisabled("Click one, then a square on the canvas.");
    ImGui::BeginChild("smb3palette", ImVec2(0, 260.0f), ImGuiChildFlags_Borders);
    for (size_t i = 0; i < palette_.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const bool chosen = placingObject_ && placingName_ == palette_[i].name;
        if (ImGui::Selectable(palette_[i].name.c_str(), chosen)) {
            placingObject_ = palette_[i].object;
            placingSprite_.reset();
            placingName_ = palette_[i].name;
        }
        if (ImGui::IsItemHovered() && i < paletteTextures_.size() && paletteTextures_[i] != 0) {
            // The picture: up to 4 x its 16-pixel cells wide, at most 160 pixels.
            const ImVec2 s = paletteSizes_[i];
            const float k = std::min(2.0f, 160.0f / std::max(s.x, s.y));
            ImGui::BeginTooltip();
            ImGui::Image(static_cast<ImTextureID>(paletteTextures_[i]), ImVec2(s.x * k, s.y * k));
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }
    {
        // A screen exit: where a pipe or door on its screen leads.
        Packs::Smb3Object exit;
        exit.b = {0xE0, 0x00, 0x00};
        if (ImGui::Selectable("Screen exit", placingObject_ && placingName_ == "Screen exit")) {
            placingObject_ = exit;
            placingSprite_.reset();
            placingName_ = "Screen exit";
        }
    }
    ImGui::EndChild();
}

void Smb3LevelEditor::DrawInspector() {
    Packs::Level* level = Current();
    if (!level) {
        ImGui::TextDisabled("Pick an SMB3 level.");
        return;
    }
    ImGui::Text("Level: %s", level->name.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_[level_].empty());
    if (ImGui::SmallButton("Undo")) Undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_[level_].empty());
    if (ImGui::SmallButton("Redo")) Redo();
    ImGui::EndDisabled();
    const uint8_t tileset = TilesetOf(area_);
    ImGui::TextDisabled("Super Mario Bros. 3, %s (tileset $%X)", Packs::Smb3TilesetName(tileset), tileset);
    // The level's areas: the first is the one its panel enters.
    {
        char current[48];
        std::snprintf(current, sizeof current, area_ == 0 ? "area 1 (the start)" : "area %d", area_ + 1);
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::BeginCombo("Area", current)) {
            for (int i = 0; i < static_cast<int>(level->smb3Areas.size()); ++i) {
                char label[48];
                std::snprintf(label, sizeof label, i == 0 ? "area 1 (the start)" : "area %d", i + 1);
                if (ImGui::Selectable(label, i == area_)) SetArea(i);
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Add an area")) AddArea();
        ImGui::SameLine();
        ImGui::BeginDisabled(area_ == 0);
        if (ImGui::SmallButton("Remove it")) RemoveArea();
        ImGui::EndDisabled();
        // Where its pipes and doors lead: the header's bytes 0-5, laid out by
        // the pack (Smb3Area::alternate), or left as written.
        const int16_t alternate = level->smb3Areas[static_cast<size_t>(area_)].alternate;
        char link[48];
        if (alternate < 0) std::snprintf(link, sizeof link, "as its header has it");
        else std::snprintf(link, sizeof link, "area %d", alternate + 1);
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::BeginCombo("Pipes lead to", link)) {
            if (ImGui::Selectable("as its header has it", alternate < 0)) LinkArea(-1);
            for (int i = 0; i < static_cast<int>(level->smb3Areas.size()); ++i) {
                if (i == area_) continue;
                char label[24];
                std::snprintf(label, sizeof label, "area %d", i + 1);
                if (ImGui::Selectable(label, i == alternate)) LinkArea(i);
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("A pipe or door that leads to the second area ($0414 1 or 3) goes there;\n"
                              "its tileset is the header's \"The second area's tileset\".");
        }
    }
    if (!data_) {
        ImGui::TextDisabled("%s", note_.empty() ? "Drawing the area..." : note_.c_str());
        return;
    }
    // The meters.
    {
        const int screens = Packs::Smb3HeaderFields()[1].Get(data_->header) + 1;
        int beyond = 0;
        for (const Packs::Smb3Object& o : data_->objects) beyond += !o.IsExit() && o.Screen() >= screens;
        char text[64];
        std::snprintf(text, sizeof text, "%zu of %zu sprites", data_->sprites.size(), kMaxSprites);
        ImGui::ProgressBar(static_cast<float>(data_->sprites.size()) / static_cast<float>(kMaxSprites), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Sprites");
        const int maxScreens = Vertical() ? kMaxVerticalScreens : kMaxScreens;
        std::snprintf(text, sizeof text, "%d of %d screens%s", screens, maxScreens, Vertical() ? " (vertical)" : "");
        ImGui::ProgressBar(static_cast<float>(screens) / static_cast<float>(maxScreens), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Screens");
        if (beyond > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%d object%s past the last screen: raise \"Screens\".", beyond,
                               beyond == 1 ? "" : "s");
        }
        if (!data_->hasSprites) {
            // A Toad house: its chest is the "sprite pointer" itself.
            const uint32_t chest = level->smb3Areas[static_cast<size_t>(area_)].chest;
            int v = static_cast<int>(chest & 0xFFFF);
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputInt("Chest", &v, 1, 0x100, ImGuiInputTextFlags_CharsHexadecimal)) {
                SetChest((chest & 0xFF0000) | (static_cast<uint32_t>(std::clamp(v, 0, 0xFFFF))));
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("A Toad house's chest (CODE_208710): the low byte to $0420,\nthe high byte the chest's contents.");
            }
        }
    }
    if (ImGui::CollapsingHeader("Picked", ImGuiTreeNodeFlags_DefaultOpen)) DrawPickedFields(tileset);
    if (ImGui::CollapsingHeader("Add")) {
        DrawPalette(tileset);
        if (data_->hasSprites) {
            static const std::vector<uint8_t> kSprites = SpritePalette();
            ImGui::BeginChild("smb3sprites", ImVec2(0, 160.0f), ImGuiChildFlags_Borders);
            for (const uint8_t id : kSprites) {
                ImGui::PushID(0x1000 + id);
                const std::string name = Packs::Smb3SpriteName(id);
                if (ImGui::Selectable(name.c_str(), placingSprite_ && *placingSprite_ == id)) {
                    placingSprite_ = id;
                    placingObject_.reset();
                    placingName_ = name;
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        }
    }
    if (ImGui::CollapsingHeader("Header")) {
        const std::vector<Packs::Smb3HeaderField>& fields = Packs::Smb3HeaderFields();
        for (size_t i = 0; i < fields.size(); ++i) {
            int v = fields[i].Get(data_->header);
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::SliderInt(fields[i].name, &v, 0, (1 << fields[i].bits) - 1)) SetHeaderField(i, static_cast<uint8_t>(v));
            if (fields[i].note[0] != '\0' && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", fields[i].note);
            ImGui::PopID();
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
