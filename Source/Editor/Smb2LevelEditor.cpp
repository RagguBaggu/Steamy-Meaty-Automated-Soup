#include "Editor/Smb2LevelEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Editor/MapEditor.h"
#include "Platform/Host.h"

namespace Editor {

namespace {

constexpr int kUndoDepth = 200;
constexpr int kTagHeight = 14;

std::string Hex(const std::vector<uint8_t>& bytes) {
    std::string out;
    char b[4];
    for (size_t i = 0; i < bytes.size(); ++i) {
        std::snprintf(b, sizeof b, i ? " %02X" : "%02X", bytes[i]);
        out += b;
    }
    return out;
}

// A level ID's name: worlds of three levels, 7-1 and 7-2 last ($12, $13).
std::string LevelIdName(uint8_t level) {
    if (level >= Packs::kSmb2Levels) {
        char text[16];
        std::snprintf(text, sizeof text, "$%02X", level);
        return text;
    }
    const int world = level >= 0x12 ? 7 : level / 3 + 1;
    const int n = level >= 0x12 ? level - 0x12 + 1 : level % 3 + 1;
    return std::to_string(world) + "-" + std::to_string(n);
}

// The entry's destination bytes (a door's inline pair, or an exit's), at
// b[first] and b[first + 1]: none when it carries none.
size_t DestinationAt(const Packs::Smb2Entry& e) {
    if (!e.HasDestination()) return 0;
    return e.IsCommand() ? 1 : 2;
}

// The side-table fields of a sublevel's row (Packs::Smb2Row).
struct RowField {
    const char* name;
    const char* note;
};
const RowField kRowFields[] = {
    {"Song", "DATA_11B839: the sublevel's song (its music below plays in its place)"},
    {"Graphics 1 (high)", "DATA_13812A: the first graphics set's address, high byte"},
    {"Graphics 2 (high)", "DATA_1381F2"},
    {"Graphics 3 (high)", "DATA_1382BA"},
    {"Graphics 1 (bank)", "DATA_138382"},
    {"Graphics 2 (bank)", "DATA_13844A"},
    {"Graphics 3 (bank)", "DATA_138512"},
    {"Sky gradient", "DATA_11CF52: $FF none"},
    {"Terrain kind", "DATA_15A400: 0 normal, 1 a cave template, else a vase interior"},
    {"Layer 2 Map16 set", "DATA_13A61D"},
    {"Layer 3 Map16 set", "DATA_15916B"},
    {"Layer 2 header (low)", "DATA_139E16: one of the cartridge's Layer 2 backgrounds"},
    {"Layer 2 header (high)", "DATA_139EE8"},
};
constexpr size_t kRowFieldCount = sizeof kRowFields / sizeof kRowFields[0];

uint8_t& RowByte(Packs::Smb2Row& r, size_t field) {
    switch (field) {
        case 0: return r.song;
        case 1: case 2: case 3: return r.graphicsHi[field - 1];
        case 4: case 5: case 6: return r.graphicsBank[field - 4];
        case 7: return r.gradient;
        case 8: return r.terrain;
        case 9: return r.layer2Map16;
        case 10: return r.layer3Map16;
        case 11: return r.layer2Lo;
        default: return r.layer2Hi;
    }
}

} // namespace

const std::vector<Smb2LevelEditor::HeaderField>& Smb2LevelEditor::HeaderFields() {
    static const std::vector<HeaderField> kFields = {
        {"Horizontal", 0, 7, 1, "Byte 0 bit 7: screens side by side (1) or stacked (0)"},
        {"Background palette", 0, 3, 3, "Byte 0 bits 3-5"},
        {"Sprite palette", 0, 0, 2, "Byte 0 bits 0-1"},
        {"Starting ground set", 1, 0, 5, "Byte 1 bits 0-4 ($0543; 31: no ground)"},
        {"Screens - 1", 2, 4, 4, "Byte 2's high nibble (at most 9)"},
        {"Tile variant A", 2, 0, 2, "Byte 2 bits 0-1 ($0544)"},
        {"Tile variant B", 2, 2, 2, "Byte 2 bits 2-3 ($0545)"},
        {"Ground type", 3, 3, 3, "Byte 3 bits 3-5 ($0560)"},
    };
    return kFields;
}

Smb2LevelEditor::~Smb2LevelEditor() {
    for (const auto& [b, t] : paletteTextures_) Platform::DestroyTexture(t);
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
}

void Smb2LevelEditor::Edit(Packs::Pack* pack, int level) {
    if (pack == pack_ && level == level_) return;
    pack_ = pack;
    level_ = level;
    sublevel_ = 0;
    pickKind_ = PickKind::None;
    pick_ = -1;
    dragging_ = false;
    placingObject_.reset();
    placingCommand_.reset();
    placingEnemy_.reset();
    error_.clear();
    stale_ = true;
}

void Smb2LevelEditor::Forget() {
    Edit(nullptr, -1);
    undo_.clear();
    redo_.clear();
}

void Smb2LevelEditor::SetSublevel(int sublevel) {
    if (sublevel == sublevel_) return;
    sublevel_ = sublevel;
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
}

bool Smb2LevelEditor::SetWorld(uint8_t world) {
    Packs::Level* level = Current();
    if (!level) return false;
    Packs::Level changed = *level;
    std::string why;
    if (!Packs::Smb2SetWorld(changed, world, why)) {
        worldNote_ = "Not moved to world " + std::to_string(world + 1) + ": " + why;
        return false;
    }
    Change();
    *level = std::move(changed);
    worldNote_.clear();
    pickKind_ = PickKind::None;
    pick_ = -1;
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

Packs::Level* Smb2LevelEditor::Current() {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return nullptr;
    Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    return level.game == Packs::Game::Smb2u ? &level : nullptr;
}

uint8_t Smb2LevelEditor::HostId() const {
    if (!pack_ || level_ < 0 || level_ >= static_cast<int>(pack_->levels.size())) return 0x10;
    const Packs::Level& level = pack_->levels[static_cast<size_t>(level_)];
    return level.smb2Identity >= 0 ? static_cast<uint8_t>(level.smb2Identity) : Packs::Smb2NewLevelHost(level.smb2World);
}

void Smb2LevelEditor::Rebuild() {
    stale_ = false;
    for (uint64_t t : screens_) Platform::DestroyTexture(t);
    screens_.clear();
    data_.reset();
    canvas_.reset();
    note_.clear();
    Packs::Level* level = Current();
    if (!level || level->smb2Areas.empty()) return;
    sublevel_ = std::clamp(sublevel_, 0, static_cast<int>(level->smb2Areas.size()) - 1);
    const Packs::Smb2Sublevel& area = level->smb2Areas[static_cast<size_t>(sublevel_)];
    std::string why;
    data_ = Packs::DecodeSmb2Area(area.level, area.enemies, level->smb2World, why);
    if (!data_) {
        note_ = "The sublevel's data does not read: " + why;
        return;
    }
    if (!host_.build) return;
    canvas_ = host_.build(*level, sublevel_, why);
    if (!canvas_) {
        note_ = "The game did not draw it: " + why;
        return;
    }
    const LevelCanvas& picture = canvas_->picture;
    if (picture.vertical) {
        for (int y0 = 0; y0 < picture.height; y0 += LevelCanvas::kVerticalScreenHeight) {
            const int h = std::min(LevelCanvas::kVerticalScreenHeight, picture.height - y0);
            screens_.push_back(Platform::MakeTexture(picture.rgba.data() + static_cast<ptrdiff_t>(y0) * picture.Width(), picture.Width(), h));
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

void Smb2LevelEditor::Change() {
    if (Packs::Level* level = Current()) {
        std::vector<Packs::Level>& undo = undo_[level_];
        undo.push_back(*level);
        if (static_cast<int>(undo.size()) > kUndoDepth) undo.erase(undo.begin());
        redo_[level_].clear();
    }
}

bool Smb2LevelEditor::Commit(bool keepPick) {
    Packs::Level* level = Current();
    if (!level || !data_ || sublevel_ >= static_cast<int>(level->smb2Areas.size())) return false;
    // The picked entry, counted among the entries a re-encoding keeps.
    int kept = -1;
    if (pickKind_ == PickKind::Entry && pick_ >= 0 && pick_ < static_cast<int>(data_->entries.size())) {
        kept = 0;
        for (int i = 0; i < pick_; ++i) kept += !data_->entries[static_cast<size_t>(i)].IsPageSkip();
    }
    std::string why;
    Packs::Smb2AreaData trial = *data_;
    bool ok = trial.Reposition(why);
    const std::vector<uint8_t> bytes = trial.LevelBytes(), enemies = trial.EnemyBytes();
    if (ok && bytes.size() > kMaxBytes) ok = false, why = "the sublevel would be " + std::to_string(bytes.size()) + " bytes (256 at most)";
    if (ok && enemies.size() > kMaxBytes) ok = false, why = "its enemies would be " + std::to_string(enemies.size()) + " bytes (256 at most)";
    if (!ok) {
        // As it was before the edit.
        error_ = "Not made: " + why + ".";
        if (!undo_[level_].empty()) {
            *level = undo_[level_].back();
            undo_[level_].pop_back();
        }
        stale_ = true;
        return false;
    }
    error_.clear();
    Packs::Smb2Sublevel& area = level->smb2Areas[static_cast<size_t>(sublevel_)];
    area.level = bytes;
    area.enemies = enemies;
    data_ = std::move(trial);
    if (!keepPick) {
        pickKind_ = PickKind::None;
        pick_ = -1;
    } else if (kept >= 0) {
        for (int i = 0; i < static_cast<int>(data_->entries.size()); ++i) {
            if (data_->entries[static_cast<size_t>(i)].IsPageSkip()) continue;
            if (kept-- == 0) {
                pick_ = i;
                break;
            }
        }
    }
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

int Smb2LevelEditor::EntryColumn(const Packs::Smb2Entry& e) const {
    if (e.IsCommand()) return Vertical() ? 0 : e.Page() * 16;
    return Vertical() ? e.Column() : e.Page() * 16 + e.Column();
}

int Smb2LevelEditor::EntryRow(const Packs::Smb2Entry& e) const {
    if (e.IsCommand()) return Vertical() ? e.Page() * Packs::kSmb2PageRows : 0;
    return Vertical() ? e.at : e.PageRow();
}

int Smb2LevelEditor::AtOf(int column, int row) const {
    if (Vertical()) return row;
    return (column / 16) * Packs::kSmb2PageRows + std::clamp(row, 0, Packs::kSmb2PageRows - 1);
}

void Smb2LevelEditor::EnsurePages(int pages) {
    while (static_cast<int>(data_->pages.size()) < pages) data_->pages.emplace_back();
}

bool Smb2LevelEditor::MovePicked(int column, int row) {
    if (!data_ || column < 0 || column >= MaxColumns() || row < 0) return false;
    if (pickKind_ == PickKind::Entry && pick_ >= 0 && pick_ < static_cast<int>(data_->entries.size())) {
        if (row >= MaxRows()) return false;
        Packs::Smb2Entry e = data_->entries[static_cast<size_t>(pick_)];
        if (e.IsPageSkip() || (e.IsCommand() && e.Command() == 4)) return false;
        Change();
        data_->entries.erase(data_->entries.begin() + pick_);
        size_t at = 0;
        if (e.IsCommand()) {
            // On the page at the cell, read before anything else on it.
            const int page = Vertical() ? row / Packs::kSmb2PageRows : column / 16;
            e.at = page * Packs::kSmb2PageRows;
            at = data_->InsertionIndex(e.at - 1);
        } else {
            e.at = AtOf(column, row);
            e.b[0] = static_cast<uint8_t>((e.b[0] & 0xF0) | (column % 16));
            at = data_->InsertionIndex(e.at);
        }
        data_->entries.insert(data_->entries.begin() + static_cast<ptrdiff_t>(at), e);
        pick_ = static_cast<int>(at);
        return Commit(true);
    }
    if (pickKind_ == PickKind::Enemy && pick_ >= 0) {
        const int fromPage = pick_ >> 8, index = pick_ & 0xFF;
        if (fromPage >= static_cast<int>(data_->pages.size()) || index >= static_cast<int>(data_->pages[static_cast<size_t>(fromPage)].enemies.size())) {
            return false;
        }
        const int page = Vertical() ? row / 16 : column / 16;
        if (page >= kMaxScreens) return false;
        Change();
        Packs::Smb2Enemy enemy = data_->pages[static_cast<size_t>(fromPage)].enemies[static_cast<size_t>(index)];
        auto& from = data_->pages[static_cast<size_t>(fromPage)].enemies;
        from.erase(from.begin() + index);
        enemy.xy = static_cast<uint8_t>(Vertical() ? (column << 4) | (row % 16) : ((column % 16) << 4) | std::min(row, 15));
        EnsurePages(page + 1);
        auto& to = data_->pages[static_cast<size_t>(page)].enemies;
        to.push_back(enemy);
        pick_ = page << 8 | static_cast<int>(to.size() - 1);
        return Commit(true);
    }
    return false;
}

bool Smb2LevelEditor::DeletePicked() {
    if (!data_) return false;
    if (pickKind_ == PickKind::Entry && pick_ >= 0 && pick_ < static_cast<int>(data_->entries.size())) {
        if (data_->entries[static_cast<size_t>(pick_)].IsPageSkip()) return false; // (the re-encoding's own)
        Change();
        data_->entries.erase(data_->entries.begin() + pick_);
    } else if (pickKind_ == PickKind::Enemy && pick_ >= 0) {
        const int page = pick_ >> 8, index = pick_ & 0xFF;
        if (page >= static_cast<int>(data_->pages.size()) || index >= static_cast<int>(data_->pages[static_cast<size_t>(page)].enemies.size())) {
            return false;
        }
        Change();
        auto& list = data_->pages[static_cast<size_t>(page)].enemies;
        list.erase(list.begin() + index);
    } else {
        return false;
    }
    return Commit(false);
}

bool Smb2LevelEditor::AddObject(uint8_t object, int column, int row) {
    Packs::Level* level = Current();
    if (!level || !data_ || column < 0 || column >= MaxColumns() || row < 0 || row >= MaxRows()) return false;
    Change();
    Packs::Smb2Entry e;
    e.b = {static_cast<uint8_t>(column % 16), object};
    // A door in worlds 1-5 carries its destination: this level's sublevel 0.
    if (Packs::Smb2DoorCarriesDestination(level->smb2World, object)) e.b.insert(e.b.end(), {HostId(), 0x00});
    e.at = AtOf(column, row);
    const size_t at = data_->InsertionIndex(e.at);
    data_->entries.insert(data_->entries.begin() + static_cast<ptrdiff_t>(at), e);
    Pick(PickKind::Entry, static_cast<int>(at));
    return Commit(true);
}

bool Smb2LevelEditor::AddCommand(uint8_t command, int column, int row) {
    if (!data_ || column < 0 || column >= MaxColumns() || row < 0 || row >= MaxRows()) return false;
    Packs::Smb2Entry e;
    switch (command) {
        case 0xF0: case 0xF1: e.b = {command, 0x00}; break;
        case 0xF6: e.b = {command, 0x00}; break;
        case 0xF5: e.b = {command, HostId(), 0x00}; break;
        default: return false;
    }
    Change();
    const int page = Vertical() ? row / Packs::kSmb2PageRows : column / 16;
    e.at = page * Packs::kSmb2PageRows;
    const size_t at = data_->InsertionIndex(e.at - 1);
    data_->entries.insert(data_->entries.begin() + static_cast<ptrdiff_t>(at), e);
    Pick(PickKind::Entry, static_cast<int>(at));
    return Commit(true);
}

bool Smb2LevelEditor::AddEnemy(uint8_t id, int column, int row) {
    if (!data_ || column < 0 || column >= MaxColumns() || row < 0) return false;
    const int page = Vertical() ? row / 16 : column / 16;
    if (page >= kMaxScreens) return false;
    Change();
    EnsurePages(page + 1);
    auto& list = data_->pages[static_cast<size_t>(page)].enemies;
    list.push_back({id, static_cast<uint8_t>(Vertical() ? (column << 4) | (row % 16) : ((column % 16) << 4) | std::min(row, 15))});
    Pick(PickKind::Enemy, page << 8 | static_cast<int>(list.size() - 1));
    return Commit(true);
}

bool Smb2LevelEditor::SetPickedSize(int size) {
    if (!data_ || pickKind_ != PickKind::Entry || pick_ < 0 || pick_ >= static_cast<int>(data_->entries.size())) return false;
    Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(pick_)];
    if (e.IsCommand() || !Packs::Smb2ObjectSized(e.Object()) || size < 0 || size > 15) return false;
    Change();
    e.b[1] = static_cast<uint8_t>((e.b[1] & 0xF0) | size);
    return Commit(true);
}

bool Smb2LevelEditor::SetPickedParameter(uint8_t value) {
    if (!data_ || pickKind_ != PickKind::Entry || pick_ < 0 || pick_ >= static_cast<int>(data_->entries.size())) return false;
    Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(pick_)];
    if (!e.IsCommand() || e.b.size() != 2) return false;
    Change();
    e.b[1] = value;
    return Commit(true);
}

bool Smb2LevelEditor::SetPickedDestination(uint8_t level, uint8_t sublevel, uint8_t page) {
    if (!data_ || pickKind_ != PickKind::Entry || pick_ < 0 || pick_ >= static_cast<int>(data_->entries.size())) return false;
    Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(pick_)];
    const size_t first = DestinationAt(e);
    if (first == 0 || sublevel > 9 || page > 9) return false;
    Change();
    e.b[first] = level;
    e.b[first + 1] = static_cast<uint8_t>(sublevel << 4 | page);
    return Commit(true);
}

bool Smb2LevelEditor::SetHeaderField(size_t field, int value) {
    const std::vector<HeaderField>& fields = HeaderFields();
    if (!data_ || field >= fields.size()) return false;
    if (field == 4 && (value < 0 || value >= kMaxScreens)) return false;
    Change();
    fields[field].Set(data_->header, value);
    return Commit(true);
}

bool Smb2LevelEditor::SetRowField(size_t field, int value) {
    Packs::Level* level = Current();
    if (!level || field >= kRowFieldCount || sublevel_ >= static_cast<int>(level->smb2Rows.size())) return false;
    Change();
    RowByte(level->smb2Rows[static_cast<size_t>(sublevel_)], field) = static_cast<uint8_t>(std::clamp(value, 0, 255));
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

bool Smb2LevelEditor::AddSublevel() {
    Packs::Level* level = Current();
    if (!level || !data_ || static_cast<int>(level->smb2Areas.size()) >= kMaxSublevels) return false;
    Change();
    // Its header the shown one's, nothing in it, an empty record a screen;
    // its row of the tables the shown one's.
    Packs::Smb2Sublevel area;
    area.level.assign(data_->header.begin(), data_->header.end());
    area.level.push_back(0xFF);
    area.enemies.assign(static_cast<size_t>((data_->header[2] >> 4) + 1), 0x01);
    const size_t index = level->smb2Areas.size();
    level->smb2Rows[index] = level->smb2Rows[static_cast<size_t>(sublevel_)];
    level->smb2Areas.push_back(std::move(area));
    SetSublevel(static_cast<int>(index));
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

bool Smb2LevelEditor::RemoveSublevel() {
    Packs::Level* level = Current();
    if (!level || sublevel_ <= 0 || sublevel_ >= static_cast<int>(level->smb2Areas.size())) return false;
    Change();
    const int gone = sublevel_;
    level->smb2Areas.erase(level->smb2Areas.begin() + gone);
    for (size_t r = static_cast<size_t>(gone); r + 1 < level->smb2Rows.size(); ++r) level->smb2Rows[r] = level->smb2Rows[r + 1];
    // Links into this level: past the one gone move down, to it go to the start.
    const uint8_t host = HostId();
    for (Packs::Smb2Sublevel& area : level->smb2Areas) {
        std::string why;
        std::optional<Packs::Smb2AreaData> d = Packs::DecodeSmb2Area(area.level, area.enemies, level->smb2World, why);
        if (!d) continue;
        for (Packs::Smb2Entry& e : d->entries) {
            const size_t first = DestinationAt(e);
            if (first == 0 || e.b[first] != host) continue;
            const int sub = e.b[first + 1] >> 4, page = e.b[first + 1] & 0x0F;
            if (sub == gone) e.b[first + 1] = 0x00;
            else if (sub > gone) e.b[first + 1] = static_cast<uint8_t>((sub - 1) << 4 | page);
        }
        area.level = d->LevelBytes();
    }
    SetSublevel(gone - 1);
    stale_ = true;
    if (host_.edited) host_.edited();
    return true;
}

void Smb2LevelEditor::Undo() {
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

void Smb2LevelEditor::Redo() {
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

void Smb2LevelEditor::HandleKeys() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        placingObject_.reset();
        placingCommand_.reset();
        placingEnemy_.reset();
        dragging_ = false;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) Undo();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) Redo();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) DeletePicked();
}

Smb2LevelEditor::Box Smb2LevelEditor::EntryBox(size_t index) const {
    Box box;
    if (!data_ || index >= data_->entries.size()) return box;
    const Packs::Smb2Entry& e = data_->entries[index];
    if (!e.IsCommand() && canvas_ && index < canvas_->entries.size() && !canvas_->entries[index].Empty()) {
        const Smb3Footprint& f = canvas_->entries[index];
        box.x = f.x0 * 16, box.y = f.y0 * 16, box.w = (f.x1 - f.x0 + 1) * 16, box.h = (f.y1 - f.y0 + 1) * 16;
        return box;
    }
    box.tag = true;
    box.x = EntryColumn(e) * 16;
    box.y = std::min(EntryRow(e), MaxRows() - 1) * 16;
    box.h = kTagHeight;
    if (e.IsCommand()) {
        // Commands on a page are tagged one under another.
        int above = 0;
        for (size_t i = 0; i < index; ++i) {
            const Packs::Smb2Entry& o = data_->entries[i];
            above += o.IsCommand() && !o.IsPageSkip() && o.Page() == e.Page();
        }
        box.y += above * kTagHeight;
        box.w = 64;
    }
    return box;
}

Smb2LevelEditor::Box Smb2LevelEditor::EnemyBox(int page, const Packs::Smb2Enemy& enemy) const {
    Box box;
    if (Vertical()) {
        box.x = (enemy.xy >> 4) * 16;
        box.y = page * 256 + (enemy.xy & 0x0F) * 16;
    } else {
        box.x = page * 256 + (enemy.xy >> 4) * 16;
        box.y = (enemy.xy & 0x0F) * 16;
    }
    return box;
}

void Smb2LevelEditor::DrawCanvas(int zoom) {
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
        ImGui::TextDisabled("Drawing the sublevel...");
        return;
    }
    const int height = canvas_->picture.height;
    const bool vertical = canvas_->picture.vertical;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float fit = vertical ? std::floor((room.x - ImGui::GetStyle().ScrollbarSize - 4.0f) / LevelCanvas::kScreenWidth)
                               : std::floor((room.y - ImGui::GetStyle().ScrollbarSize - 4.0f) / static_cast<float>(height));
    const float scale = zoom == 0 ? std::max(1.0f, fit) : static_cast<float>(zoom);
    ImGui::BeginChild("smb2scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered()) {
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
        for (size_t s = 0; s < screens_.size(); ++s) {
            const int h = std::min(LevelCanvas::kVerticalScreenHeight, height - static_cast<int>(s) * LevelCanvas::kVerticalScreenHeight);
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
        for (size_t s = 0; s < screens_.size(); ++s) {
            const float y = origin.y + static_cast<float>(s) * LevelCanvas::kVerticalScreenHeight * scale;
            if (s > 0) draw->AddLine(ImVec2(origin.x, y), ImVec2(origin.x + LevelCanvas::kScreenWidth * scale, y), IM_COL32(255, 200, 0, 200), 1.5f);
            draw->AddText(ImVec2(origin.x + 4.0f, y + 2.0f), IM_COL32(255, 200, 0, 230), ("page " + std::to_string(s)).c_str());
        }
    } else {
        DrawScreenEdges(draw, origin, scale, static_cast<int>(screens_.size()), height);
    }
    auto at = [&](int x, int y) { return ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + static_cast<float>(y) * scale); };
    const int mx = static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale));
    const int my = static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale));
    const bool hovering = ImGui::IsWindowHovered();
    const int cellX = std::clamp(mx / 16, 0, MaxColumns() - 1);
    const int cellRow = std::clamp(my / 16, 0, (vertical ? MaxRows() : 16) - 1);
    auto inside = [&](const Box& b) { return hovering && mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h; };
    std::string tooltip;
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
    if (pickKind_ == PickKind::Entry && pick_ >= 0 && pick_ < static_cast<int>(canvas_->entries.size())) {
        for (const auto& [column, row] : canvas_->entries[static_cast<size_t>(pick_)].cells) {
            draw->AddRectFilled(at(column * 16, row * 16), at(column * 16 + 16, row * 16 + 16), IM_COL32(255, 255, 255, 70));
        }
    }
    for (size_t i = 0; i < data_->entries.size(); ++i) {
        const Packs::Smb2Entry& e = data_->entries[i];
        if (e.IsPageSkip() || (e.IsCommand() && e.Command() == 4)) continue; // (the stream's own bookkeeping)
        const Box box = EntryBox(i);
        const bool picked = pickKind_ == PickKind::Entry && pick_ == static_cast<int>(i);
        char where[96];
        if (e.IsCommand()) std::snprintf(where, sizeof where, "page %d -- command $%02X", e.Page(), e.b[0]);
        else std::snprintf(where, sizeof where, "page %d, column %d, row %d -- object $%02X", e.Page(), e.Column(), e.PageRow(), e.Object());
        mark(box, e.IsCommand() ? IM_COL32(120, 200, 255, 255) : box.tag ? IM_COL32(200, 140, 255, 255) : IM_COL32(255, 220, 60, 230), picked,
             e.IsCommand() ? Packs::Smb2CommandName(e.b[0]) : Packs::Smb2ObjectName(e.Object()), where);
    }
    for (size_t p = 0; p < data_->pages.size(); ++p) {
        for (size_t i = 0; i < data_->pages[p].enemies.size(); ++i) {
            const Packs::Smb2Enemy& enemy = data_->pages[p].enemies[i];
            char where[64];
            std::snprintf(where, sizeof where, "page %zu, column %d, row %d -- enemy $%02X", p, enemy.xy >> 4, enemy.xy & 0x0F, enemy.id);
            mark(EnemyBox(static_cast<int>(p), enemy), IM_COL32(255, 90, 90, 255),
                 pickKind_ == PickKind::Enemy && pick_ == static_cast<int>(p << 8 | i), Packs::Smb2SpriteName(enemy.id), where);
        }
    }
    auto ghost = [&](Box box) {
        draw->AddRectFilled(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 60));
        draw->AddRect(at(box.x, box.y), at(box.x + box.w, box.y + box.h), IM_COL32(255, 255, 255, 220), 0.0f, 0, 2.0f);
    };
    if (placingObject_ || placingCommand_ || placingEnemy_) {
        if (hovering) {
            ghost(Box{cellX * 16, cellRow * 16, 16, 16, false});
            tooltip = "Click to place: " + placingName_ + "\n(Esc: cancel)";
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (placingObject_) AddObject(*placingObject_, cellX, cellRow);
                else if (placingCommand_) AddCommand(*placingCommand_, cellX, cellRow);
                else AddEnemy(*placingEnemy_, cellX, cellRow);
                placingObject_.reset();
                placingCommand_.reset();
                placingEnemy_.reset();
            }
        }
    } else {
        if (hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            pickKind_ = PickKind::None;
            pick_ = -1;
            for (int p = static_cast<int>(data_->pages.size()) - 1; p >= 0 && pick_ < 0; --p) {
                const auto& list = data_->pages[static_cast<size_t>(p)].enemies;
                for (int i = static_cast<int>(list.size()) - 1; i >= 0 && pick_ < 0; --i) {
                    if (inside(EnemyBox(p, list[static_cast<size_t>(i)]))) Pick(PickKind::Enemy, p << 8 | i);
                }
            }
            for (int i = static_cast<int>(data_->entries.size()) - 1; i >= 0 && pick_ < 0; --i) {
                const Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(i)];
                if (e.IsPageSkip() || (e.IsCommand() && e.Command() == 4)) continue;
                if (inside(EntryBox(static_cast<size_t>(i)))) Pick(PickKind::Entry, i);
            }
            dragging_ = pick_ >= 0;
            dragFrom_ = io.MousePos;
        }
        const float dx = io.MousePos.x - dragFrom_.x, dy = io.MousePos.y - dragFrom_.y;
        const bool dragged = dx * dx + dy * dy > 16.0f;
        if (dragging_ && pick_ >= 0) {
            int column = 0, row = 0;
            Box box;
            if (pickKind_ == PickKind::Entry && pick_ < static_cast<int>(data_->entries.size())) {
                const Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(pick_)];
                column = EntryColumn(e), row = EntryRow(e);
                box = EntryBox(static_cast<size_t>(pick_));
            } else if (pickKind_ == PickKind::Enemy) {
                const int p = pick_ >> 8, i = pick_ & 0xFF;
                if (p < static_cast<int>(data_->pages.size()) && i < static_cast<int>(data_->pages[static_cast<size_t>(p)].enemies.size())) {
                    box = EnemyBox(p, data_->pages[static_cast<size_t>(p)].enemies[static_cast<size_t>(i)]);
                    column = box.x / 16, row = box.y / 16;
                }
            }
            const int toColumn = column + static_cast<int>(std::lround(dx / (16.0f * scale)));
            const int toRow = row + static_cast<int>(std::lround(dy / (16.0f * scale)));
            if (dragged) {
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
    // A right-click: "Play from here", the page clicked in the sublevel shown.
    if (hovering && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        playFromPage_ = std::max(0, vertical ? my / LevelCanvas::kVerticalScreenHeight : mx / LevelCanvas::kScreenWidth);
        ImGui::OpenPopup("playfrom");
    }
    if (ImGui::BeginPopup("playfrom")) {
        tooltip.clear();
        char label[64];
        std::snprintf(label, sizeof label, "Play from here (sublevel %d, page %d)", sublevel_, playFromPage_);
        if (ImGui::MenuItem(label) && host_.playFrom) host_.playFrom(level_, sublevel_, playFromPage_);
        ImGui::EndPopup();
    }
    if (!tooltip.empty()) ImGui::SetTooltip("%s", tooltip.c_str());
    ImGui::EndChild();
}

void Smb2LevelEditor::DrawDestination(const Packs::Smb2Entry& e, size_t first) {
    const uint8_t level = e.b[first];
    int sub = e.b[first + 1] >> 4, page = e.b[first + 1] & 0x0F;
    const uint8_t host = HostId();
    char current[48];
    if (level == host) std::snprintf(current, sizeof current, "this level (as %s)", LevelIdName(host).c_str());
    else std::snprintf(current, sizeof current, "%s", LevelIdName(level).c_str());
    ImGui::SetNextItemWidth(180.0f);
    if (ImGui::BeginCombo("Leads to", current)) {
        if (ImGui::Selectable("this level", level == host)) SetPickedDestination(host, static_cast<uint8_t>(sub), static_cast<uint8_t>(page));
        for (uint8_t l = 0; l < Packs::kSmb2Levels; ++l) {
            if (l == host) continue;
            if (ImGui::Selectable(LevelIdName(l).c_str(), l == level)) SetPickedDestination(l, static_cast<uint8_t>(sub), static_cast<uint8_t>(page));
        }
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderInt("Sublevel", &sub, 0, 9)) SetPickedDestination(level, static_cast<uint8_t>(sub), static_cast<uint8_t>(page));
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderInt("Page", &page, 0, 9)) SetPickedDestination(level, static_cast<uint8_t>(sub), static_cast<uint8_t>(page));
    if (!e.IsCommand() && level >= 0x10) {
        // The terrain pass reads a door's two destination bytes as an entry of
        // their own: a level byte of $10 or more moves its ground a row on.
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "A door's destination past 6-1 shifts the ground\nafter it by a row (the terrain pass reads it).");
    }
}

void Smb2LevelEditor::DrawPickedFields() {
    if (pickKind_ == PickKind::Entry && pick_ >= 0 && pick_ < static_cast<int>(data_->entries.size())) {
        const Packs::Smb2Entry e = data_->entries[static_cast<size_t>(pick_)];
        if (e.IsCommand()) {
            ImGui::TextWrapped("Command: %s", Packs::Smb2CommandName(e.b[0]));
            ImGui::Text("Page %d", e.Page());
            if (e.Command() == 0 || e.Command() == 1) {
                // CODE_12F6EE: the ground so far runs to this column (top
                // three bits; $F1 adds 8), then the set in the low five.
                int column = e.b[1] >> 5, set = e.b[1] & 0x1F;
                ImGui::SetNextItemWidth(140.0f);
                if (ImGui::SliderInt("From column", &column, 0, 7)) SetPickedParameter(static_cast<uint8_t>(column << 5 | set));
                if (e.Command() == 1) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(+8)");
                }
                ImGui::SetNextItemWidth(140.0f);
                if (ImGui::SliderInt("Ground set", &set, 0, 31)) SetPickedParameter(static_cast<uint8_t>(column << 5 | set));
            } else if (e.Command() == 6) {
                int type = e.b[1] & 0x0F;
                ImGui::SetNextItemWidth(140.0f);
                if (ImGui::SliderInt("Ground type", &type, 0, 15)) SetPickedParameter(static_cast<uint8_t>((e.b[1] & 0xF0) | type));
            } else if (e.Command() == 5) {
                ImGui::TextDisabled("Where a door, vase or vine on this page leads:");
                DrawDestination(e, 1);
            }
        } else {
            ImGui::TextWrapped("Object: %s", Packs::Smb2ObjectName(e.Object()).c_str());
            ImGui::Text("Page %d, column %d, row %d", e.Page(), e.Column(), e.PageRow());
            if (Packs::Smb2ObjectSized(e.Object())) {
                int size = e.Object() & 0x0F;
                ImGui::SetNextItemWidth(140.0f);
                if (ImGui::SliderInt("Length - 1", &size, 0, 15)) SetPickedSize(size);
            }
            if (e.HasDestination()) {
                ImGui::TextDisabled("Its destination (worlds 1-5 carry it):");
                DrawDestination(e, 2);
            }
            const Smb3Footprint f = canvas_ && static_cast<size_t>(pick_) < canvas_->entries.size() ? canvas_->entries[static_cast<size_t>(pick_)]
                                                                                                    : Smb3Footprint{};
            ImGui::TextDisabled("It writes %zu cells%s", f.cells.size(), f.Empty() ? " (here, nothing)" : "");
        }
        ImGui::TextDisabled("Bytes: %s  (offset %u)", Hex(e.b).c_str(), e.offset);
        if (ImGui::Button("Delete")) DeletePicked();
    } else if (pickKind_ == PickKind::Enemy && pick_ >= 0) {
        const int p = pick_ >> 8, i = pick_ & 0xFF;
        if (p < static_cast<int>(data_->pages.size()) && i < static_cast<int>(data_->pages[static_cast<size_t>(p)].enemies.size())) {
            const Packs::Smb2Enemy enemy = data_->pages[static_cast<size_t>(p)].enemies[static_cast<size_t>(i)];
            ImGui::TextWrapped("Enemy: %s", Packs::Smb2SpriteName(enemy.id).c_str());
            ImGui::Text("Page %d, column %d, row %d", p, enemy.xy >> 4, enemy.xy & 0x0F);
            ImGui::TextDisabled("Bytes: %02X %02X", enemy.id, enemy.xy);
            if (ImGui::Button("Delete")) DeletePicked();
        }
    } else {
        ImGui::TextDisabled("Click an object, a command or an enemy on the canvas,\nor pick one from the palette to add.");
    }
}

void Smb2LevelEditor::DrawPalette() {
    // The objects' pictures, the game's own: each drawn in a sublevel like
    // this one (its header, the level's world), once per such sublevel.
    std::vector<uint8_t> objects;
    for (int b = 0; b < 0x30; ++b) {
        if (b != 0x0E && b != 0x2F) objects.push_back(static_cast<uint8_t>(b));
    }
    for (int type = 3; type <= 0xF; ++type) objects.push_back(static_cast<uint8_t>(type << 4 | 2));
    if (const Packs::Level* level = Current(); level && host_.pictures && sublevel_ < static_cast<int>(level->smb2Areas.size())) {
        const std::vector<uint8_t>& bytes = level->smb2Areas[static_cast<size_t>(sublevel_)].level;
        char key[48];
        std::snprintf(key, sizeof key, "%d:%02X%02X%02X%02X", level->smb2World, bytes.size() > 0 ? bytes[0] : 0, bytes.size() > 1 ? bytes[1] : 0,
                      bytes.size() > 2 ? bytes[2] : 0, bytes.size() > 3 ? bytes[3] : 0);
        if (paletteKey_ != key) {
            paletteKey_ = key;
            for (const auto& [b, t] : paletteTextures_) Platform::DestroyTexture(t);
            paletteTextures_.clear();
            paletteSizes_.clear();
            const std::vector<PalettePicture> pictures = host_.pictures(*level, sublevel_, objects);
            for (size_t i = 0; i < pictures.size() && i < objects.size(); ++i) {
                if (pictures[i].rgba.empty()) continue;
                paletteTextures_[objects[i]] = Platform::MakeTexture(pictures[i].rgba.data(), pictures[i].w, pictures[i].h);
                paletteSizes_[objects[i]] = ImVec2(static_cast<float>(pictures[i].w), static_cast<float>(pictures[i].h));
            }
        }
    }
    auto picture = [&](uint8_t b) {
        const auto it = paletteTextures_.find(b);
        if (!ImGui::IsItemHovered() || it == paletteTextures_.end()) return;
        const ImVec2 sz = paletteSizes_[b];
        const float k = std::min(2.0f, 160.0f / std::max(sz.x, sz.y));
        ImGui::BeginTooltip();
        ImGui::Image(static_cast<ImTextureID>(it->second), ImVec2(sz.x * k, sz.y * k));
        ImGui::EndTooltip();
    };
    ImGui::TextDisabled("Click one, then a square on the canvas.");
    ImGui::BeginChild("smb2palette", ImVec2(0, 240.0f), ImGuiChildFlags_Borders);
    auto choose = [&](const std::string& name, std::optional<uint8_t>& slot, uint8_t value) {
        const bool chosen = slot && *slot == value && placingName_ == name;
        if (ImGui::Selectable(name.c_str(), chosen)) {
            placingObject_.reset();
            placingCommand_.reset();
            placingEnemy_.reset();
            slot = value;
            placingName_ = name;
        }
    };
    ImGui::SeparatorText("Objects");
    for (int b = 0; b < 0x30; ++b) {
        if (b == 0x0E || b == 0x2F) continue; // (unused; past the one-tile table)
        ImGui::PushID(b);
        choose(Packs::Smb2ObjectName(static_cast<uint8_t>(b)), placingObject_, static_cast<uint8_t>(b));
        picture(static_cast<uint8_t>(b));
        ImGui::PopID();
    }
    for (int type = 3; type <= 0xF; ++type) {
        // The sized kinds at length 3 (Length - 1 in the inspector sizes them).
        const uint8_t b = static_cast<uint8_t>(type << 4 | 2);
        std::string name = Packs::Smb2ObjectName(b);
        if (const size_t comma = name.rfind(','); comma != std::string::npos) name.resize(comma);
        ImGui::PushID(0x100 + type);
        choose(name, placingObject_, b);
        picture(b);
        ImGui::PopID();
    }
    ImGui::SeparatorText("Commands");
    for (const uint8_t c : {uint8_t{0xF5}, uint8_t{0xF0}, uint8_t{0xF1}, uint8_t{0xF6}}) {
        ImGui::PushID(0x200 + c);
        choose(Packs::Smb2CommandName(c), placingCommand_, c);
        ImGui::PopID();
    }
    ImGui::SeparatorText("Enemies");
    for (int id = 0; id < Packs::kSmb2SpriteIds; ++id) {
        ImGui::PushID(0x300 + id);
        choose(Packs::Smb2SpriteName(static_cast<uint8_t>(id)), placingEnemy_, static_cast<uint8_t>(id));
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void Smb2LevelEditor::DrawInspector() {
    Packs::Level* level = Current();
    if (!level) {
        ImGui::TextDisabled("Pick an SMB2 level.");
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
    // Its world (its graphics, palettes, ground and object variants, and how
    // its doors are written: Packs::Smb2SetWorld re-encodes them across 5/6).
    {
        int world = level->smb2World;
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("World", &world, "World 1\0World 2\0World 3\0World 4\0World 5\0World 6\0World 7\0") && world != level->smb2World) {
            SetWorld(static_cast<uint8_t>(world));
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("The world it counts as: its graphics, palettes and ground. In worlds 1-5 a door carries its\n"
                              "destination; in 6-7 it takes its page's exit, so the doors are written again across 5/6.");
        }
        ImGui::SameLine();
        ImGui::TextDisabled("plays as %s%s", LevelIdName(HostId()).c_str(), level->smb2Identity >= 0 ? "" : " (a new level)");
        if (!worldNote_.empty()) ImGui::TextWrapped("%s", worldNote_.c_str());
    }
    {
        char current[48];
        std::snprintf(current, sizeof current, sublevel_ == 0 ? "sublevel 0 (the start)" : "sublevel %d", sublevel_);
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::BeginCombo("Sublevel", current)) {
            for (int i = 0; i < static_cast<int>(level->smb2Areas.size()); ++i) {
                char label[48];
                std::snprintf(label, sizeof label, i == 0 ? "sublevel 0 (the start)" : i == 4 ? "sublevel 4 (a vase's inside)" : "sublevel %d", i);
                if (ImGui::Selectable(label, i == sublevel_)) SetSublevel(i);
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(static_cast<int>(level->smb2Areas.size()) >= kMaxSublevels);
        if (ImGui::SmallButton("Add a sublevel")) AddSublevel();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(sublevel_ == 0);
        if (ImGui::SmallButton("Remove it")) RemoveSublevel();
        ImGui::EndDisabled();
    }
    if (!error_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", error_.c_str());
    if (!data_) {
        ImGui::TextDisabled("%s", note_.empty() ? "Drawing the sublevel..." : note_.c_str());
        return;
    }
    {
        // The meters.
        const size_t bytes = data_->LevelBytes().size(), enemyBytes = data_->EnemyBytes().size();
        const int screens = data_->Screens();
        char text[64];
        std::snprintf(text, sizeof text, "%zu of %zu bytes", bytes, kMaxBytes);
        ImGui::ProgressBar(static_cast<float>(bytes) / static_cast<float>(kMaxBytes), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Level data");
        std::snprintf(text, sizeof text, "%zu of %zu bytes", enemyBytes, kMaxBytes);
        ImGui::ProgressBar(static_cast<float>(enemyBytes) / static_cast<float>(kMaxBytes), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Enemies");
        std::snprintf(text, sizeof text, "%d of %d screens%s", screens, kMaxScreens, Vertical() ? " (vertical)" : "");
        ImGui::ProgressBar(static_cast<float>(screens) / static_cast<float>(kMaxScreens), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Screens");
        std::snprintf(text, sizeof text, "%zu of %d sublevels", level->smb2Areas.size(), kMaxSublevels);
        ImGui::ProgressBar(static_cast<float>(level->smb2Areas.size()) / static_cast<float>(kMaxSublevels), ImVec2(200.0f, 0), text);
        ImGui::SameLine();
        ImGui::TextDisabled("Sublevels");
        int beyond = 0;
        for (const Packs::Smb2Entry& e : data_->entries) beyond += !e.IsPageSkip() && e.Page() >= screens;
        if (beyond > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%d entr%s past the last screen: raise \"Screens - 1\".", beyond,
                               beyond == 1 ? "y" : "ies");
        }
    }
    if (ImGui::CollapsingHeader("Picked", ImGuiTreeNodeFlags_DefaultOpen)) DrawPickedFields();
    if (ImGui::CollapsingHeader("Add")) DrawPalette();
    if (ImGui::CollapsingHeader("Header")) {
        const std::vector<HeaderField>& fields = HeaderFields();
        for (size_t i = 0; i < fields.size(); ++i) {
            int v = fields[i].Get(data_->header);
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(140.0f);
            const int most = i == 4 ? kMaxScreens - 1 : (1 << fields[i].bits) - 1;
            if (ImGui::SliderInt(fields[i].name, &v, 0, most)) SetHeaderField(i, v);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", fields[i].note);
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("Area tables")) {
        ImGui::TextDisabled("This sublevel's row of the area tables (by level * 10 + sublevel):");
        Packs::Smb2Row& row = level->smb2Rows[static_cast<size_t>(sublevel_)];
        for (size_t i = 0; i < kRowFieldCount; ++i) {
            int v = RowByte(row, i);
            ImGui::PushID(0x400 + static_cast<int>(i));
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::InputInt(kRowFields[i].name, &v, 1, 16, ImGuiInputTextFlags_CharsHexadecimal)) SetRowField(i, v);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kRowFields[i].note);
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("Music") && host_.music) {
        Packs::Smb2Sublevel& area = level->smb2Areas[static_cast<size_t>(sublevel_)];
        Packs::MusicChoice choice = area.music;
        ImGui::PushID("smb2music");
        if (DrawMusicPicker(choice, *host_.music, false)) {
            Change();
            area.music = choice;
            if (host_.edited) host_.edited();
        }
        ImGui::PopID();
    }
    if (ImGui::CollapsingHeader("Entries")) {
        for (int i = 0; i < static_cast<int>(data_->entries.size()); ++i) {
            const Packs::Smb2Entry& e = data_->entries[static_cast<size_t>(i)];
            ImGui::PushID(i);
            const std::string label = std::to_string(i + 1) + ". " +
                                      (e.IsCommand() ? std::string(Packs::Smb2CommandName(e.b[0])) : Packs::Smb2ObjectName(e.Object()));
            if (ImGui::Selectable(label.c_str(), pickKind_ == PickKind::Entry && pick_ == i)) Pick(PickKind::Entry, i);
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("Enemies")) {
        for (size_t p = 0; p < data_->pages.size(); ++p) {
            for (size_t i = 0; i < data_->pages[p].enemies.size(); ++i) {
                const int key = static_cast<int>(p << 8 | i);
                ImGui::PushID(0x10000 + key);
                const std::string label = "page " + std::to_string(p) + ": " + Packs::Smb2SpriteName(data_->pages[p].enemies[i].id);
                if (ImGui::Selectable(label.c_str(), pickKind_ == PickKind::Enemy && pick_ == key)) Pick(PickKind::Enemy, key);
                ImGui::PopID();
            }
        }
    }
}

} // namespace Editor
