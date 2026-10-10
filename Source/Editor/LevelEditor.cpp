#include "Editor/LevelEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <tuple>

#include "Editor/MapEditor.h"
#include "Platform/Host.h"

namespace Editor {

namespace {

constexpr int kUndoDepth = 200;
constexpr int kObjectTop = 32;   // a level object's row 0 (Y $20, under the status bar's rows)
constexpr int kTagHeight = 14;   // a command's tag along the top
constexpr int kSpriteTagY = 16;  // and a sprite-list command's, under the objects'

// Row $C's objects sit at rows of their own (CODE_03A693's fixed Y): a
// hole and water through the ground (rows 11-12), the pulley's rope at the
// top, the bridges at rows 7, 8 and 10, the coin ? rows at 3 and 7.
constexpr int kRowCRow[8] = {11, 0, 7, 8, 10, 11, 3, 7};
constexpr int kRowCHeight[8] = {2, 1, 1, 1, 1, 2, 1, 1};

const char* const kAreaTypes[4] = {"water", "ground", "underground", "castle"};

std::string Hex(const uint8_t* bytes, int n) {
    std::string out;
    char b[4];
    for (int i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, i ? " %02X" : "%02X", bytes[i]);
        out += b;
    }
    return out;
}

// An entry as an edit finds it again after the streams are written anew: its
// kind, its column and its bytes with the page flag cleared.
using Identity = std::tuple<int, int, uint8_t, uint8_t, uint8_t>;
Identity IdentityOf(Packs::SmbObject o) {
    const int x = o.X();
    o.SetPageFlag(false);
    return {0, x, o.b[0], o.b[1], o.Size() == 3 ? o.b[2] : uint8_t{0}};
}
Identity IdentityOf(Packs::SmbSprite s) {
    const int x = s.X();
    s.SetPageFlag(false);
    return {1, x, s.b[0], s.b[1], s.Size() == 3 ? s.b[2] : uint8_t{0}};
}

} // namespace

LevelEditor::~LevelEditor() {
    for (uint64_t t : paletteTextures_) Platform::DestroyTexture(t);
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
}

void LevelEditor::Edit(Packs::Pack* pack, int level) {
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
}

void LevelEditor::Forget() {
    Edit(nullptr, -1);
    undo_.clear();
    redo_.clear();
}

void LevelEditor::SetArea(int area) {
    if (area == area_) return;
    area_ = area;
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
}

Packs::Level* LevelEditor::Current() {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return nullptr;
    Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    if (level.game != Packs::Game::Smb1 && level.game != Packs::Game::Smbll) return nullptr;
    return &level;
}

uint8_t LevelEditor::World() const {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return 0;
    const Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    for (const Packs::Slot& slot : pack_->slots) {
        if (slot.game == level.game && slot.level == level.name) return static_cast<uint8_t>(slot.slot >> 4);
    }
    return 0;
}

void LevelEditor::Rebuild() {
    stale_ = false;
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
    screens_.clear();
    data_.reset();
    note_.clear();
    Packs::Level* level = Current();
    if (!level || level->smbAreas.empty()) return;
    area_ = std::clamp(area_, 0, static_cast<int>(level->smbAreas.size()) - 1);
    const Packs::SmbArea& area = level->smbAreas[static_cast<size_t>(area_)];
    std::string why;
    data_ = Packs::DecodeSmbArea(area, why);
    if (!data_) {
        note_ = "The area's data does not read: " + why;
        return;
    }
    if (!host_.build) return;
    const std::optional<LevelCanvas> canvas = host_.build(level->game, area, World(), why);
    if (!canvas) {
        note_ = "The game did not draw it: " + why;
        return;
    }
    height_ = canvas->height;
    std::vector<uint32_t> screen(static_cast<size_t>(LevelCanvas::kScreenWidth) * static_cast<size_t>(canvas->height));
    for (int s = 0; s < canvas->screens; ++s) {
        for (int y = 0; y < canvas->height; ++y) {
            std::copy_n(canvas->rgba.begin() + static_cast<ptrdiff_t>(y) * canvas->Width() + s * LevelCanvas::kScreenWidth,
                        LevelCanvas::kScreenWidth, screen.begin() + static_cast<ptrdiff_t>(y) * LevelCanvas::kScreenWidth);
        }
        screens_.push_back(Platform::MakeTexture(screen.data(), LevelCanvas::kScreenWidth, canvas->height));
    }
}

void LevelEditor::Change() {
    if (Packs::Level* level = Current()) {
        std::vector<Packs::Level>& undo = undo_[level_];
        undo.push_back(*level);
        if (static_cast<int>(undo.size()) > kUndoDepth) undo.erase(undo.begin());
        redo_[level_].clear();
    }
}

void LevelEditor::Commit(bool repage, bool keepPick) {
    Packs::Level* level = Current();
    if (!level || !data_ || area_ >= static_cast<int>(level->smbAreas.size())) return;
    std::optional<Identity> picked;
    if (keepPick && pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        picked = IdentityOf(data_->objects[static_cast<size_t>(pick_)]);
    } else if (keepPick && pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        picked = IdentityOf(data_->sprites[static_cast<size_t>(pick_)]);
    }
    if (repage) {
        data_->Repage();
    } else {
        data_->Place(); // (the offsets and pages, for an edit that changed a size)
    }
    Packs::SmbArea& area = level->smbAreas[static_cast<size_t>(area_)];
    area.objects = data_->ObjectBytes();
    area.sprites = data_->SpriteBytes();
    pickKind_ = PickKind::None;
    pick_ = -1;
    if (picked) {
        for (size_t i = 0; i < data_->objects.size() && pick_ < 0; ++i) {
            if (IdentityOf(data_->objects[i]) == *picked) Pick(PickKind::Object, static_cast<int>(i));
        }
        for (size_t i = 0; i < data_->sprites.size() && pick_ < 0; ++i) {
            if (IdentityOf(data_->sprites[i]) == *picked) Pick(PickKind::Sprite, static_cast<int>(i));
        }
    }
    // Drawn again next frame (this one may already show the old canvas's
    // textures); its decode of the bytes just written gives these entries in
    // this order, so the pick stands.
    stale_ = true;
    if (host_.edited) host_.edited();
}

bool LevelEditor::AddArea(int type) {
    Packs::Level* level = Current();
    if (!level || level->smbAreas.empty() || type < 0 || type > 3) return false;
    int index = 0;
    auto used = [&](int i) {
        return std::any_of(level->smbAreas.begin(), level->smbAreas.end(),
                           [&](const Packs::SmbArea& a) { return (a.areaByte & 0x7F) == ((type << 5) | i); });
    };
    while (index < 32 && used(index)) ++index;
    if (index == 32) return false;
    const Packs::SmbArea* like = &level->smbAreas[0];
    for (const Packs::SmbArea& a : level->smbAreas) {
        if (((a.areaByte >> 5) & 3) == type) {
            like = &a;
            break;
        }
    }
    Packs::SmbArea area;
    area.areaByte = static_cast<uint8_t>((type << 5) | index);
    area.objects.assign(like->objects.begin(), like->objects.begin() + std::min<size_t>(2, like->objects.size()));
    area.objects.resize(2, 0);
    area.objects.push_back(0xFD);
    area.sprites = {0xFF};
    Change();
    level->smbAreas.push_back(std::move(area));
    SetArea(static_cast<int>(level->smbAreas.size()) - 1);
    if (host_.edited) host_.edited();
    return true;
}

bool LevelEditor::RemoveArea() {
    Packs::Level* level = Current();
    if (!level || area_ <= 0 || area_ >= static_cast<int>(level->smbAreas.size())) return false;
    Change();
    level->smbAreas.erase(level->smbAreas.begin() + area_);
    SetArea(area_ - 1);
    if (host_.edited) host_.edited();
    return true;
}

void LevelEditor::Undo() {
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

void LevelEditor::Redo() {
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

bool LevelEditor::MovePicked(int x, int row) {
    if (!data_) return false;
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        Change();
        Packs::SmbPlace(data_->objects[static_cast<size_t>(pick_)], x, row);
    } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        Change();
        Packs::SmbPlace(data_->sprites[static_cast<size_t>(pick_)], x, row);
    } else {
        return false;
    }
    Commit(true, true);
    return true;
}

bool LevelEditor::DeletePicked() {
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
    Commit(true, false);
    return true;
}

bool LevelEditor::AddObject(const Packs::SmbObject& kind, int x, int row) {
    if (!data_) return false;
    Change();
    Packs::SmbObject o = kind;
    Packs::SmbPlace(o, x, row);
    data_->objects.push_back(o);
    Pick(PickKind::Object, static_cast<int>(data_->objects.size()) - 1);
    Commit(true, true);
    return true;
}

bool LevelEditor::AddSprite(const Packs::SmbSprite& kind, int x, int row) {
    if (!data_) return false;
    Change();
    Packs::SmbSprite s = kind;
    Packs::SmbPlace(s, x, row);
    data_->sprites.push_back(s);
    Pick(PickKind::Sprite, static_cast<int>(data_->sprites.size()) - 1);
    Commit(true, true);
    return true;
}

void LevelEditor::HandleKeys() {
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

LevelEditor::Box LevelEditor::ObjectBox(Packs::Game game, const Packs::SmbObject& o) {
    Box box;
    box.x = o.X() * 16;
    const uint8_t row = o.Row();
    if (row <= 0x0B) {
        const Packs::SmbObjectInfo info = Packs::DescribeSmbObject(game, o);
        box.y = kObjectTop + row * 16;
        if (o.Type() == 7) box.w = 32; // a pipe is two metatiles wide
        if (info.extent == Packs::SmbObjectInfo::Extent::Width) box.w = info.length * 16;
        if (info.extent == Packs::SmbObjectInfo::Extent::Height) box.h = info.length * 16;
    } else if (row == 0x0C) {
        box.y = kObjectTop + kRowCRow[o.Type()] * 16;
        box.w = (o.Length() + 1) * 16;
        box.h = kRowCHeight[o.Type()] * 16;
    } else if (row == 0x0F && (o.b[1] >> 4) <= 12) {
        box.y = kObjectTop + (o.b[1] >> 4) * 16; // the row it draws at
    } else {
        box.tag = true;
        box.y = 0;
        box.h = kTagHeight;
    }
    return box;
}

LevelEditor::Box LevelEditor::SpriteBox(const Packs::SmbSprite& s) {
    Box box;
    box.x = s.X() * 16;
    if (s.IsAreaChange() || s.IsPageJump()) {
        box.tag = true;
        box.y = kSpriteTagY;
        box.h = kTagHeight;
    } else {
        box.y = s.Row() * 16;
    }
    return box;
}

bool LevelEditor::ResizePickedTo(int x, int y) {
    Packs::Level* level = Current();
    if (!level || !data_ || pickKind_ != PickKind::Object || pick_ < 0 || pick_ >= static_cast<int>(data_->objects.size())) return false;
    Packs::SmbObject& o = data_->objects[static_cast<size_t>(pick_)];
    const Packs::SmbObjectInfo info = Packs::DescribeSmbObject(level->game, o);
    if (info.extent == Packs::SmbObjectInfo::Extent::None) return false;
    const Box box = ObjectBox(level->game, o);
    const bool width = info.extent == Packs::SmbObjectInfo::Extent::Width;
    // The cells from the box's near edge to the point, rounded.
    const int most = o.Row() <= 0x0B && o.Type() == 7 ? 8 : 16;
    const int length = std::clamp(((width ? x - box.x : y - box.y) + 8) / 16, 1, most);
    if (length == info.length) return false;
    Change();
    Packs::SmbSetLength(o, length);
    Commit(false, true);
    return true;
}

void LevelEditor::DrawCanvas(int zoom) {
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
    if (screens_.empty() || !data_) {
        ImGui::TextDisabled("Drawing the area...");
        return;
    }
    const float available = ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize - 4.0f;
    const float scale = zoom == 0 ? std::max(1.0f, std::floor(available / static_cast<float>(height_))) : static_cast<float>(zoom);
    ImGui::BeginChild("levelscroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered()) {
        if (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f) {
            ImGui::SetScrollX(ImGui::GetScrollX() - (io.MouseWheel + io.MouseWheelH) * 64.0f * scale);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
    }
    const ImVec2 size(LevelCanvas::kScreenWidth * scale, static_cast<float>(height_) * scale);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    for (size_t s = 0; s < screens_.size(); ++s) {
        if (s > 0) ImGui::SameLine(0.0f, 0.0f);
        ImGui::Image(static_cast<ImTextureID>(screens_[s]), size);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    DrawScreenEdges(draw, origin, scale, static_cast<int>(screens_.size()), height_);
    auto at = [&](int x, int y) { return ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + static_cast<float>(y) * scale); };
    const int mx = static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale));
    const int my = static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale));
    const bool hovering = ImGui::IsWindowHovered();
    // The cell under the mouse: its metatile column, and its row for a level
    // object (rows 0-11 from Y $20) and for a sprite (rows 0-13 from the top).
    const int cellX = std::max(0, mx / 16);
    const int objectRow = std::clamp((my - kObjectTop) / 16, 0, 11);
    const int spriteRow = std::clamp(my / 16, 0, 13);
    auto inside = [&](const Box& b) { return hovering && mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h; };
    std::string tooltip; // the name of what the mouse is over (the last drawn: what a click picks)
    // An entry's mark: an outline (a command's tag shaded along the top), the
    // picked one white with its name.
    auto mark = [&](const Box& box, ImU32 colour, bool picked, const std::string& name, int page, int column, int row) {
        const ImVec2 a = at(box.x, box.y), b = at(box.x + box.w, box.y + box.h);
        if (box.tag) draw->AddRectFilled(a, b, (colour & 0x00FFFFFF) | 0x60000000, 2.0f);
        draw->AddRect(a, b, picked ? IM_COL32(255, 255, 255, 255) : colour, 0.0f, 0, picked ? 3.0f : 1.5f);
        if (picked) {
            const ImVec2 t(a.x + 2.0f, box.tag ? b.y + 1.0f : a.y - ImGui::GetTextLineHeight());
            const ImVec2 s = ImGui::CalcTextSize(name.c_str());
            draw->AddRectFilled(ImVec2(t.x - 2.0f, t.y), ImVec2(t.x + s.x + 2.0f, t.y + s.y), IM_COL32(0, 0, 0, 170));
            draw->AddText(t, IM_COL32(255, 255, 255, 255), name.c_str());
        }
        if (inside(box)) {
            char where[48];
            std::snprintf(where, sizeof where, "\npage %d, column %d, row %d", page, column, row);
            tooltip = name + where;
        }
    };
    const Packs::Game game = level->game;
    for (size_t i = 0; i < data_->objects.size(); ++i) {
        const Packs::SmbObject& o = data_->objects[i];
        if (o.IsPageSkip()) continue;
        const bool picked = pickKind_ == PickKind::Object && pick_ == static_cast<int>(i);
        const Box box = ObjectBox(game, o);
        mark(box, box.tag ? IM_COL32(200, 140, 255, 255) : IM_COL32(255, 220, 60, 230), picked,
             Packs::DescribeSmbObject(game, o).name, o.page, o.Column(), o.Row());
    }
    // The objects the game will never draw (Packs::SmbForecastDecode): crossed out.
    for (const int i : Packs::SmbForecastDecode(game, *data_).dropped) {
        const Box box = ObjectBox(game, data_->objects[static_cast<size_t>(i)]);
        const ImVec2 a = at(box.x, box.y), b = at(box.x + box.w, box.y + box.h);
        draw->AddLine(a, b, IM_COL32(255, 60, 60, 255), 3.0f);
        draw->AddLine(ImVec2(a.x, b.y), ImVec2(b.x, a.y), IM_COL32(255, 60, 60, 255), 3.0f);
    }
    for (size_t i = 0; i < data_->sprites.size(); ++i) {
        const Packs::SmbSprite& s = data_->sprites[i];
        if (s.IsPageJump()) continue;
        const bool picked = pickKind_ == PickKind::Sprite && pick_ == static_cast<int>(i);
        const Box box = SpriteBox(s);
        mark(box, box.tag ? IM_COL32(255, 140, 220, 255) : IM_COL32(255, 90, 90, 255), picked, Packs::DescribeSmbSprite(game, s),
             s.page, s.Column(), s.Row());
    }
    // Where a placement or a drag would put the entry: its mark, dashed by
    // a fill.
    auto ghost = [&](const Box& box) {
        draw->AddRectFilled(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 60));
        draw->AddRect(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 220), 0.0f, 0, 2.0f);
    };
    if (placingObject_ || placingSprite_) {
        if (hovering) {
            if (placingObject_) {
                Packs::SmbObject o = *placingObject_;
                Packs::SmbPlace(o, cellX, objectRow);
                ghost(ObjectBox(game, o));
            } else {
                Packs::SmbSprite s = *placingSprite_;
                Packs::SmbPlace(s, cellX, spriteRow);
                ghost(SpriteBox(s));
            }
            tooltip = "Click to place: " + placingName_ + "\n(Esc: cancel)";
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (placingObject_) AddObject(*placingObject_, cellX, objectRow);
                else AddSprite(*placingSprite_, cellX, spriteRow);
                placingObject_.reset();
                placingSprite_.reset();
            }
        }
    } else {
        // The picked object's size handle: its right edge (a width) or its
        // bottom (a height), dragged to resize it.
        bool onHandle = false;
        if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size()) && !dragging_) {
            const Packs::SmbObject& o = data_->objects[static_cast<size_t>(pick_)];
            const Packs::SmbObjectInfo info = Packs::DescribeSmbObject(game, o);
            if (info.extent != Packs::SmbObjectInfo::Extent::None) {
                const Box box = ObjectBox(game, o);
                const bool width = info.extent == Packs::SmbObjectInfo::Extent::Width;
                const int hx = width ? box.x + box.w : box.x + box.w / 2, hy = width ? box.y + box.h / 2 : box.y + box.h;
                draw->AddRectFilled(at(hx - 3, hy - 3), at(hx + 3, hy + 3), IM_COL32(0, 220, 255, 255));
                onHandle = hovering && std::abs(mx - hx) <= 4 && std::abs(my - hy) <= 4;
                if (onHandle || resizing_) {
                    ImGui::SetMouseCursor(width ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
                    tooltip = width ? "Drag to set its width" : "Drag to set its height";
                }
                if (resizing_) {
                    // Where letting go puts the edge: the box at that length.
                    Packs::SmbObject ghostObject = o;
                    const int most = o.Row() <= 0x0B && o.Type() == 7 ? 8 : 16;
                    Packs::SmbSetLength(ghostObject, std::clamp(((width ? mx - box.x : my - box.y) + 8) / 16, 1, most));
                    ghost(ObjectBox(game, ghostObject));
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
                const Packs::SmbSprite& s = data_->sprites[static_cast<size_t>(i)];
                if (!s.IsPageJump() && inside(SpriteBox(s))) Pick(PickKind::Sprite, i);
            }
            for (int i = static_cast<int>(data_->objects.size()) - 1; i >= 0 && pick_ < 0; --i) {
                const Packs::SmbObject& o = data_->objects[static_cast<size_t>(i)];
                if (!o.IsPageSkip() && inside(ObjectBox(game, o))) Pick(PickKind::Object, i);
            }
            dragging_ = pick_ >= 0;
            dragFrom_ = io.MousePos;
        }
        // A drag, not a click: the mouse went more than a few pixels.
        auto dragged = [&] {
            const float dx = io.MousePos.x - dragFrom_.x, dy = io.MousePos.y - dragFrom_.y;
            return dx * dx + dy * dy > 16.0f;
        };
        if (dragging_ && pick_ >= 0) {
            const bool object = pickKind_ == PickKind::Object;
            if (object && pick_ < static_cast<int>(data_->objects.size())) {
                Packs::SmbObject o = data_->objects[static_cast<size_t>(pick_)];
                const int before = o.X(), beforeRow = o.Row();
                Packs::SmbPlace(o, cellX, objectRow);
                const bool moved = o.X() != before || o.Row() != beforeRow || (o.Row() == 0x0F);
                if (dragged()) ghost(ObjectBox(game, o));
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                    dragging_ = false;
                    if (moved && dragged()) MovePicked(cellX, objectRow);
                }
            } else if (!object && pick_ < static_cast<int>(data_->sprites.size())) {
                Packs::SmbSprite s = data_->sprites[static_cast<size_t>(pick_)];
                const int before = s.X(), beforeRow = s.Row();
                Packs::SmbPlace(s, cellX, spriteRow);
                const bool moved = s.X() != before || s.Row() != beforeRow;
                if (dragged()) ghost(SpriteBox(s));
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                    dragging_ = false;
                    if (moved && dragged()) MovePicked(cellX, spriteRow);
                }
            } else {
                dragging_ = false;
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = false;
        }
    }
    if (host_.overlay) host_.overlay(draw, origin, scale, level->smbAreas[static_cast<size_t>(area_)].areaByte);
    // A right-click: "Play from here" (E1 step 4), in the area the level
    // starts in -- a start goes through the level's own entrance.
    if (hovering && !placingObject_ && !placingSprite_ && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        playFromX_ = std::max(0, mx);
        playFromY_ = (std::clamp(my, 0, height_ - 1) / 16 + 1) * 16;
        ImGui::OpenPopup("playfrom");
    }
    if (ImGui::BeginPopup("playfrom")) {
        tooltip.clear();
        // The game starts a level on a screen where an object is placed
        // (Packs::SmbStartScreens): the last one at or before the click.
        const int clicked = playFromX_ / LevelCanvas::kScreenWidth;
        const int screen = Packs::SmbStartScreenAtOrBefore(Packs::SmbStartScreens(*data_), clicked);
        char label[96];
        if (screen == clicked) {
            std::snprintf(label, sizeof label, "Play from here (screen %d)", screen);
        } else {
            std::snprintf(label, sizeof label, "Play from screen %d (the nearest a start can use)", screen);
        }
        if (area_ == 0) {
            if (ImGui::MenuItem(label) && host_.playFrom) host_.playFrom(level_, screen * LevelCanvas::kScreenWidth, playFromY_);
        } else {
            ImGui::MenuItem("Play from here: only in the area the level starts in", nullptr, false, false);
        }
        ImGui::EndPopup();
    }
    if (!tooltip.empty()) ImGui::SetTooltip("%s", tooltip.c_str());
    ImGui::EndChild();
}

void LevelEditor::DrawPickedFields(Packs::Game game) {
    // An edit in place: the slider or box changes the entry at once, the
    // streams are written (and the area drawn again) as it is let go -- one
    // undo step a change.
    auto track = [&](bool changed) {
        if (ImGui::IsItemActivated()) Change();
        if (ImGui::IsItemDeactivatedAfterEdit()) Commit(false, true);
        return changed;
    };
    if (pickKind_ == PickKind::Object && pick_ >= 0 && pick_ < static_cast<int>(data_->objects.size())) {
        Packs::SmbObject& o = data_->objects[static_cast<size_t>(pick_)];
        const Packs::SmbObjectInfo info = Packs::DescribeSmbObject(game, o);
        ImGui::Text("Object %d: %s", pick_, info.name.c_str());
        ImGui::Text("Page %u, column %u, row %u", o.page, o.Column(), o.Row());
        ImGui::TextDisabled("Bytes: %s  (offset %u in the stream)", Hex(o.b.data(), o.Size()).c_str(), o.offset);
        // Its kind: anything of the palette that keeps its place.
        if (ImGui::BeginCombo("Kind", info.name.c_str())) {
            for (const Packs::SmbObjectKind& kind : Packs::SmbObjectPalette(game)) {
                if (ImGui::Selectable((kind.name + "##" + kind.group).c_str(), false)) {
                    Change();
                    const int x = o.X(), row = o.Row() <= 0x0B ? o.Row() : 8;
                    const bool flag = o.PageFlag();
                    o.b = kind.object.b;
                    Packs::SmbPlace(o, x, row);
                    if (info.extent != Packs::SmbObjectInfo::Extent::None) Packs::SmbSetLength(o, info.length);
                    o.SetPageFlag(flag);
                    Commit(false, false);
                    Pick(PickKind::Object, pick_);
                }
            }
            ImGui::EndCombo();
        }
        if (o.Row() <= 0x0B) {
            int row = o.Row();
            if (track(ImGui::SliderInt("Row", &row, 0, 11))) o.b[0] = static_cast<uint8_t>((o.b[0] & 0xF0) | row);
        }
        if (info.extent != Packs::SmbObjectInfo::Extent::None) {
            int length = info.length;
            const int most = o.Row() <= 0x0B && o.Type() == 7 ? 8 : 16;
            if (track(ImGui::SliderInt(info.extent == Packs::SmbObjectInfo::Extent::Width ? "Width" : "Height", &length, 1, most))) {
                Packs::SmbSetLength(o, length);
            }
        }
        if (o.Row() == 0x0E) {
            const bool scenery = (o.b[1] & 0x40) != 0;
            if (scenery) {
                int v = o.b[1] & 0x07;
                if (track(ImGui::SliderInt("Foreground scenery", &v, 0, 7))) o.b[1] = static_cast<uint8_t>((o.b[1] & ~0x07) | v);
            } else {
                int t = o.b[1] & 0x0F, bg = (o.b[1] >> 4) & 0x03;
                if (track(ImGui::SliderInt("Terrain", &t, 0, 15))) o.b[1] = static_cast<uint8_t>((o.b[1] & ~0x0F) | t);
                if (track(ImGui::SliderInt("Background scenery", &bg, 0, 3))) o.b[1] = static_cast<uint8_t>((o.b[1] & ~0x30) | (bg << 4));
            }
        }
        if (o.Row() == 0x0F) {
            int row = o.b[1] >> 4, sizeField = o.b[1] & 0x0F;
            if (track(ImGui::SliderInt("Row it draws at", &row, 0, 15))) o.b[1] = static_cast<uint8_t>((row << 4) | (o.b[1] & 0x0F));
            if (track(ImGui::SliderInt("Size field", &sizeField, 0, 15))) o.b[1] = static_cast<uint8_t>((o.b[1] & 0xF0) | sizeField);
        }
    } else if (pickKind_ == PickKind::Sprite && pick_ >= 0 && pick_ < static_cast<int>(data_->sprites.size())) {
        Packs::SmbSprite& s = data_->sprites[static_cast<size_t>(pick_)];
        ImGui::Text("Sprite entry %d: %s", pick_, Packs::DescribeSmbSprite(game, s).c_str());
        ImGui::Text("Page %u, column %u, row %u", s.page, s.Column(), s.Row());
        ImGui::TextDisabled("Bytes: %s  (offset %u in the list)", Hex(s.b.data(), s.Size()).c_str(), s.offset);
        if (s.IsAreaChange()) {
            int area = s.AreaByte() & 0x7F, world = s.AreaWorld() + 1, page = s.AreaPage();
            if (track(ImGui::InputInt("To area (hex)", &area, 1, 16, ImGuiInputTextFlags_CharsHexadecimal))) {
                s.b[1] = static_cast<uint8_t>((s.b[1] & 0x80) | (std::clamp(area, 0, 0x7F)));
            }
            if (track(ImGui::SliderInt("In world", &world, 1, 8))) s.b[2] = static_cast<uint8_t>(((world - 1) << 5) | (s.b[2] & 0x1F));
            if (track(ImGui::SliderInt("Starting on page", &page, 0, 31))) s.b[2] = static_cast<uint8_t>((s.b[2] & 0xE0) | page);
            ImGui::TextDisabled("Where a pipe or vine on its page leads, in that world.");
        } else {
            if (ImGui::BeginCombo("Kind", Packs::SmbSpriteName(game, s.Id()).c_str())) {
                for (const Packs::SmbSpriteKind& kind : Packs::SmbSpritePalette(game)) {
                    if (kind.sprite.IsAreaChange()) continue;
                    if (ImGui::Selectable((kind.name + "##" + std::to_string(kind.sprite.Id())).c_str(), kind.sprite.Id() == s.Id())) {
                        Change();
                        s.b[1] = static_cast<uint8_t>((s.b[1] & 0xC0) | kind.sprite.Id());
                        Commit(false, true);
                    }
                }
                ImGui::EndCombo();
            }
            int row = s.Row();
            if (track(ImGui::SliderInt("Row", &row, 0, 13))) s.b[0] = static_cast<uint8_t>((s.b[0] & 0xF0) | row);
            bool hard = s.HardOnly();
            if (ImGui::Checkbox(game == Packs::Game::Smbll ? "Hard mode only" : "Second quest only", &hard)) {
                Change();
                s.b[1] = static_cast<uint8_t>(hard ? (s.b[1] | 0x40) : (s.b[1] & ~0x40));
                Commit(false, true);
            }
        }
    } else {
        ImGui::TextDisabled("Click an object (yellow) or a sprite (red) on the canvas, or one\nin the lists below. Drag it to move it; Delete removes it.");
        return;
    }
    if (ImGui::Button("Delete")) DeletePicked();
}

void LevelEditor::DrawPalette(Packs::Game game) {
    if (placingObject_ || placingSprite_) {
        ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.4f, 1.0f), "Click the canvas to place: %s", placingName_.c_str());
        if (ImGui::SmallButton("Cancel")) {
            placingObject_.reset();
            placingSprite_.reset();
        }
    }
    ImGui::TextDisabled("Pick one, then click the canvas where it goes.");
    const std::vector<Packs::SmbObjectKind> kinds = Packs::SmbObjectPalette(game);
    // Its pictures, the game's own: every object drawn in an area like this
    // one (its header, its world), once per such area (host's pictures).
    Packs::Level* level = Current();
    if (level && host_.pictures && area_ < static_cast<int>(level->smbAreas.size())) {
        const Packs::SmbArea& area = level->smbAreas[static_cast<size_t>(area_)];
        char key[64];
        std::snprintf(key, sizeof key, "%d:%02X:%02X%02X:%d", static_cast<int>(game), area.areaByte & 0x7F,
                      area.objects.size() > 0 ? area.objects[0] : 0, area.objects.size() > 1 ? area.objects[1] : 0, World());
        if (paletteKey_ != key) {
            paletteKey_ = key;
            for (uint64_t t : paletteTextures_) Platform::DestroyTexture(t);
            paletteTextures_.clear();
            paletteSizes_.clear();
            std::vector<Packs::SmbObject> objects;
            for (const Packs::SmbObjectKind& k : kinds) objects.push_back(k.object);
            for (const PalettePicture& p : host_.pictures(game, area, World(), objects)) {
                paletteTextures_.push_back(p.rgba.empty() ? 0 : Platform::MakeTexture(p.rgba.data(), p.w, p.h));
                paletteSizes_.emplace_back(static_cast<float>(p.w), static_cast<float>(p.h));
            }
        }
    }
    std::string group;
    bool open = false;
    for (size_t i = 0; i < kinds.size(); ++i) {
        const Packs::SmbObjectKind& kind = kinds[i];
        if (kind.group != group) {
            if (open) ImGui::TreePop();
            group = kind.group;
            open = ImGui::TreeNode(("Objects: " + group).c_str());
        }
        if (open && ImGui::Selectable((kind.name + "##add" + group).c_str(), false)) {
            placingObject_ = kind.object;
            placingSprite_.reset();
            placingName_ = kind.name;
        }
        if (open && ImGui::IsItemHovered() && i < paletteTextures_.size() && paletteTextures_[i] != 0) {
            // The picture: at most 160 pixels across, twice its size at most.
            const ImVec2 sz = paletteSizes_[i];
            const float k = std::min(2.0f, 160.0f / std::max(sz.x, sz.y));
            ImGui::BeginTooltip();
            ImGui::Image(static_cast<ImTextureID>(paletteTextures_[i]), ImVec2(sz.x * k, sz.y * k));
            ImGui::EndTooltip();
        }
    }
    if (open) ImGui::TreePop();
    group.clear();
    open = false;
    for (const Packs::SmbSpriteKind& kind : Packs::SmbSpritePalette(game)) {
        if (kind.group != group) {
            if (open) ImGui::TreePop();
            group = kind.group;
            open = ImGui::TreeNode(("Sprites: " + group).c_str());
        }
        if (open && ImGui::Selectable((kind.name + "##adds" + std::to_string(kind.sprite.Id()) + group).c_str(), false)) {
            placingSprite_ = kind.sprite;
            placingObject_.reset();
            placingName_ = kind.name;
        }
    }
    if (open) ImGui::TreePop();
}

void LevelEditor::DrawInspector() {
    Packs::Level* level = Current();
    if (!level) return;
    if (stale_) Rebuild();
    const Packs::Game game = level->game;
    ImGui::Text("Level: %s", level->name.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_[level_].empty());
    if (ImGui::SmallButton("Undo")) Undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_[level_].empty());
    if (ImGui::SmallButton("Redo")) Redo();
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s, drawn in world %d", game == Packs::Game::Smb1 ? "Super Mario Bros." : "The Lost Levels", World() + 1);
    auto areaLabel = [](const Packs::SmbArea& a) {
        char label[64];
        std::snprintf(label, sizeof label, "area $%02X (%s)", a.areaByte & 0x7F, kAreaTypes[(a.areaByte >> 5) & 3]);
        return std::string(label);
    };
    area_ = std::clamp(area_, 0, std::max(0, static_cast<int>(level->smbAreas.size()) - 1));
    if (!level->smbAreas.empty() &&
        ImGui::BeginCombo("Area", areaLabel(level->smbAreas[static_cast<size_t>(area_)]).c_str())) {
        for (size_t i = 0; i < level->smbAreas.size(); ++i) {
            const std::string label = areaLabel(level->smbAreas[i]) + (i == 0 ? "  (where it starts)" : "");
            if (ImGui::Selectable(label.c_str(), static_cast<int>(i) == area_)) SetArea(static_cast<int>(i));
        }
        ImGui::EndCombo();
    }
    // A new area (a room for a pipe or a vine to lead to), or this one gone.
    static int newType = 2;
    ImGui::SetNextItemWidth(130.0f);
    ImGui::Combo("##newareatype", &newType, kAreaTypes, 4);
    ImGui::SameLine();
    if (ImGui::SmallButton("Add an area")) AddArea(newType);
    ImGui::SameLine();
    ImGui::BeginDisabled(area_ == 0);
    if (ImGui::SmallButton("Remove this area")) RemoveArea();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(area_ == 0 ? "The level starts here." : "A pipe or vine still naming it reaches the cartridge's area.");
    }
    if (!data_) return;
    ImGui::TextDisabled("%zu objects, %zu sprite-list entries", data_->objects.size(), data_->sprites.size());
    if (data_->HasAreaLoop()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                           "A maze (an area-loop command): the game restarts its stream at fixed places, so moving, adding or "
                           "removing an entry here can break its loop.");
        ImGui::PopTextWrapPos();
    }

    if (ImGui::CollapsingHeader("Meters", ImGuiTreeNodeFlags_DefaultOpen)) {
        const ImVec4 warn(1.0f, 0.45f, 0.35f, 1.0f);
        const int spriteBytes = static_cast<int>(data_->SpriteBytes().size());
        char text[96];
        std::snprintf(text, sizeof text, "%d of %d bytes", spriteBytes, Packs::kSmbSpriteListBytes);
        ImGui::ProgressBar(static_cast<float>(spriteBytes) / Packs::kSmbSpriteListBytes, ImVec2(-120.0f, 0.0f), text);
        ImGui::SameLine();
        ImGui::Text("Sprite list");
        if (spriteBytes > Packs::kSmbSpriteListBytes) ImGui::TextColored(warn, "Too long: the game reads 256 bytes of it.");
        const Packs::SmbDecodeForecast forecast = Packs::SmbForecastDecode(game, *data_);
        const int busiest = forecast.busy.empty() ? 0 : *std::max_element(forecast.busy.begin(), forecast.busy.end());
        std::snprintf(text, sizeof text, "at most %d of %d", busiest, Packs::kSmbObjectSlots);
        ImGui::ProgressBar(static_cast<float>(busiest) / Packs::kSmbObjectSlots, ImVec2(-120.0f, 0.0f), text);
        ImGui::SameLine();
        ImGui::Text("Objects at once");
        if (!forecast.dropped.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(warn, "%zu object%s the game will never draw (crossed out): it works on five at once, and an "
                                     "object that comes up while all five are busy is skipped with the rest of its page.",
                               forecast.dropped.size(), forecast.dropped.size() == 1 ? "" : "s");
            ImGui::PopTextWrapPos();
            for (const int i : forecast.dropped) {
                const Packs::SmbObject& o = data_->objects[static_cast<size_t>(i)];
                char label[96];
                std::snprintf(label, sizeof label, "  %s at page %u, column %u##drop%d", Packs::DescribeSmbObject(game, o).name.c_str(),
                              o.page, o.Column(), i);
                if (ImGui::Selectable(label, pickKind_ == PickKind::Object && pick_ == i)) Pick(PickKind::Object, i);
            }
        }
    }
    if (ImGui::CollapsingHeader("Picked", ImGuiTreeNodeFlags_DefaultOpen)) DrawPickedFields(game);
    if (ImGui::CollapsingHeader("Header")) {
        Packs::SmbHeader& h = data_->header;
        auto field = [&](const char* label, int value, int most, auto set) {
            int v = value;
            const bool changed = ImGui::SliderInt(label, &v, 0, most);
            if (ImGui::IsItemActivated()) Change();
            if (changed) set(static_cast<uint8_t>(v));
            if (ImGui::IsItemDeactivatedAfterEdit()) Commit(false, true);
        };
        field("Foreground scenery", h.ForegroundScenery(), 7, [&](uint8_t v) { h.SetForegroundScenery(v); });
        field("Entrance", h.Entrance(), 7, [&](uint8_t v) { h.SetEntrance(v); });
        field("Timer", h.Timer(), 3, [&](uint8_t v) { h.SetTimer(v); });
        field("Terrain", h.Terrain(), 15, [&](uint8_t v) { h.SetTerrain(v); });
        field("Background scenery", h.BackgroundScenery(), 3, [&](uint8_t v) { h.SetBackgroundScenery(v); });
        field("Style", h.Style(), 3, [&](uint8_t v) { h.SetStyle(v); });
        ImGui::TextDisabled("Bytes: %s", Hex(h.bytes.data(), 2).c_str());
    }
    if (ImGui::CollapsingHeader("Add")) DrawPalette(game);
    if (ImGui::CollapsingHeader("Objects")) {
        for (size_t i = 0; i < data_->objects.size(); ++i) {
            const Packs::SmbObject& o = data_->objects[i];
            char label[128];
            std::snprintf(label, sizeof label, "%3zu  p%-2u c%-2u r%-2u  %s##o%zu", i, o.page, o.Column(), o.Row(),
                          Packs::DescribeSmbObject(game, o).name.c_str(), i);
            if (ImGui::Selectable(label, pickKind_ == PickKind::Object && pick_ == static_cast<int>(i))) Pick(PickKind::Object, static_cast<int>(i));
        }
    }
    if (ImGui::CollapsingHeader("Sprite list")) {
        for (size_t i = 0; i < data_->sprites.size(); ++i) {
            const Packs::SmbSprite& s = data_->sprites[i];
            char label[128];
            std::snprintf(label, sizeof label, "%3zu  p%-2u c%-2u r%-2u  %s##s%zu", i, s.page, s.Column(), s.Row(),
                          Packs::DescribeSmbSprite(game, s).c_str(), i);
            if (ImGui::Selectable(label, pickKind_ == PickKind::Sprite && pick_ == static_cast<int>(i))) Pick(PickKind::Sprite, static_cast<int>(i));
        }
    }
}

} // namespace Editor
