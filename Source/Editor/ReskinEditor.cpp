#include "Editor/ReskinEditor.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "Packs/Graphics.h"
#include "Packs/Runtime.h"
#include "Platform/Host.h"

namespace Editor {

namespace {

constexpr int kSheetWide = 16; // tiles to a sheet row
constexpr float kScale = 2.0f;
constexpr int kUndoDepth = 100;

uint8_t GameX2(Packs::Game game) {
    return game == Packs::Game::Smb1 ? 2 : game == Packs::Game::Smbll ? 4 : game == Packs::Game::Smb3 ? 8 : 6;
}

uint32_t Checker(int x, int y) {
    return ((x / 4 + y / 4) & 1) ? 0xFF303030u : 0xFF202020u;
}

} // namespace

ReskinEditor::~ReskinEditor() {
    if (levelTexture_) Platform::DestroyTexture(levelTexture_);
    if (exTexture_) Platform::DestroyTexture(exTexture_);
}

bool ReskinEditor::Open(Packs::Pack* pack, const Target& target, const Soup::Bus& rom, std::string& error) {
    Close();
    if (!pack) {
        error = "a reskin goes in a pack: Open one, or New";
        return false;
    }
    pack_ = pack;
    rom_ = &rom;
    target_ = target;
    draft_.emplace(target.game, rom);
    // The reskin its areas already have (the first one named), else a new one.
    name_.clear();
    bound_.assign(target.areas.size(), false);
    for (size_t i = 0; i < target.areas.size(); ++i) {
        std::string named;
        if (target.packLevel >= 0 && target.packLevel < static_cast<int>(pack->levels.size())) {
            const Packs::Level& level = pack->levels[static_cast<size_t>(target.packLevel)];
            const size_t a = target.areas[i].key;
            if (a < level.smbAreas.size()) named = level.smbAreas[a].reskin;
            if (a < level.smb3Areas.size()) named = level.smb3Areas[a].reskin;
            if (a < level.smb2Areas.size()) named = level.smb2Areas[a].reskin;
        } else {
            for (const Packs::Pack::AreaReskin& r : pack->areaReskins) {
                if (r.game == target.game && r.area == target.areas[i].key) named = r.reskin;
            }
        }
        if (!named.empty() && name_.empty()) name_ = named;
        bound_[i] = !named.empty() && named == name_;
    }
    if (name_.empty()) {
        name_ = std::string(Packs::GameName(target.game)) + " " + target.label;
        std::fill(bound_.begin(), bound_.end(), true);
    } else if (const Packs::Reskin* existing = pack->FindReskin(name_)) {
        draft_->Load(*existing);
    }
    undo_.clear();
    redo_.clear();
    Refresh();
    if (!sources_) {
        error = status_;
        draft_.reset();
        return false;
    }
    return true;
}

void ReskinEditor::Close() {
    draft_.reset();
    sources_.reset();
    undo_.clear();
    redo_.clear();
    pack_ = nullptr;
    dirty_ = true;
}

Games::ReskinPatches ReskinEditor::Patches() const {
    if (!draft_ || draft_->Empty()) return nullptr;
    return Packs::BuildReskinPatches(draft_->Save(name_)); // (pages and all, as the pack will have it)
}

void ReskinEditor::Refresh() {
    if (!draft_) return;
    std::string error;
    std::optional<GfxSources> captured = host_.capture ? host_.capture(target_, Patches(), error) : std::nullopt;
    if (!captured) {
        status_ = "The level did not load: " + error;
    } else {
        sources_ = std::move(captured);
        tiles_ = LayerTiles();
        status_.clear();
    }
    if (host_.preview) host_.preview(target_, Patches());
    dirty_ = true;
}

bool ReskinEditor::ShowArea(int index) {
    if (!draft_ || index < 0 || index >= static_cast<int>(target_.areas.size())) return false;
    const int was = target_.view;
    target_.view = index;
    Refresh();
    if (!status_.empty()) {
        target_.view = was; // (it did not load: the area shown before, again)
        const std::string why = status_;
        Refresh();
        status_ = why;
        return false;
    }
    return true;
}

bool ReskinEditor::LoadExGfx(const std::string& path, int bpp, std::string& error) {
    std::optional<Packs::ExGfx> gfx = Packs::LoadExGfx(path, bpp, error);
    if (!gfx) return false;
    ex_ = std::move(gfx);
    exPath_ = path;
    exBpp_ = bpp;
    pickX_ = pickY_ = -1;
    exDirty_ = true;
    return true;
}

bool ReskinEditor::LoadPalette(const std::string& path, std::string& error) {
    std::optional<Packs::ExPalette> pal = Packs::LoadExPalette(path, error);
    if (!pal) return false;
    exPal_ = *pal;
    exPalLoaded_ = true;
    palPath_ = path;
    exDirty_ = true;
    return true;
}

void ReskinEditor::Change() {
    if (!draft_) return;
    undo_.push_back(*draft_);
    if (static_cast<int>(undo_.size()) > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

void ReskinEditor::Undo() {
    if (undo_.empty() || !draft_) return;
    redo_.push_back(*draft_);
    draft_ = undo_.back();
    undo_.pop_back();
    dirty_ = true;
}

void ReskinEditor::Redo() {
    if (redo_.empty() || !draft_) return;
    undo_.push_back(*draft_);
    draft_ = redo_.back();
    redo_.pop_back();
    dirty_ = true;
}

int ReskinEditor::LayerTiles() const {
    if (!sources_) return 0;
    const int most = layer_ == GfxLayer::Sprites ? 0x200 : 0x400;
    int tiles = 0;
    for (int n = 0; n < most; ++n) {
        if (sources_->Frames(layer_, n) > 0) tiles = n + 1;
    }
    return (tiles + kSheetWide - 1) / kSheetWide * kSheetWide;
}

uint16_t ReskinEditor::LayerColour(int index) const {
    if (layer_ == GfxLayer::Layer3) {
        const int c = viewRow_ * 4 + (index & 3); // (a 2bpp row: four colours)
        return RowColour(c / 16, c % 16);
    }
    return RowColour(PaletteBase() + viewRow_, index);
}

bool ReskinEditor::TileFromRom(int n) const {
    if (!sources_) return false;
    for (int k = 0; k < GfxSources::TileSize(layer_); ++k) {
        if (!sources_->TileByte(layer_, n, k)) return false;
    }
    return true;
}

std::vector<uint8_t> ReskinEditor::TileBytes(int n, int frame) const {
    std::vector<uint8_t> out(static_cast<size_t>(GfxSources::TileSize(layer_)), 0);
    if (!sources_ || !draft_) return out;
    for (int k = 0; k < GfxSources::TileSize(layer_); ++k) {
        const uint32_t at = sources_->TileByte(layer_, n, k, static_cast<size_t>(std::max(frame, 0)));
        const size_t v = sources_->ByteAt(layer_, n, k);
        out[static_cast<size_t>(k)] = at ? draft_->Byte(at) : (v < sources_->vramBytes.size() ? sources_->vramBytes[v] : 0);
    }
    return out;
}

bool ReskinEditor::Assign(int exTile, int tile, int w, int h, int frame) {
    if (!ex_ || !draft_ || !sources_ || w < 1 || h < 1) return false;
    // Every target tile first: all of the ROM's, every ExGFX tile there.
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const int e = exTile + dy * kSheetWide + dx, t = tile + dy * kSheetWide + dx;
            if (e < 0 || e >= static_cast<int>(ex_->Tiles()) || t < 0 || !TileFromRom(t)) return false;
        }
    }
    Change();
    const std::array<uint8_t, 16> map = MatchMap();
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const int e = exTile + dy * kSheetWide + dx, t = tile + dy * kSheetWide + dx;
            // The ExGFX tile in the layer's depth (a 2bpp file's indexes 0-3;
            // a 4bpp tile into Layer 3 keeps its indexes' low two bits), matched.
            const int size = GfxSources::TileSize(layer_);
            std::vector<uint8_t> bytes(32);
            std::array<uint8_t, 64> px = Packs::DecodeTile(ex_->tiles.data() + static_cast<size_t>(e) * ex_->TileBytes(), ex_->bpp);
            for (uint8_t& v : px) v = map[v & 15];
            Packs::EncodeTile(px, LayerBpp(), bytes.data());
            const int frames = sources_->Frames(layer_, t);
            for (int f = frame < 0 ? 0 : frame; f < (frame < 0 ? frames : frame + 1); ++f) {
                for (int k = 0; k < size; ++k) draft_->SetByte(sources_->TileByte(layer_, t, k, static_cast<size_t>(f)), bytes[static_cast<size_t>(k)]);
            }
        }
    }
    dirty_ = true;
    return true;
}

std::array<uint8_t, 16> ReskinEditor::MatchMap() const {
    std::array<uint8_t, 16> map{};
    for (int i = 0; i < 16; ++i) map[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
    if (!Matching()) return map;
    std::array<uint16_t, 16> from{}, to{};
    for (int i = 0; i < 16; ++i) {
        from[static_cast<size_t>(i)] = exPal_.colours[static_cast<size_t>(exViewRow_ * 16 + i)];
        to[static_cast<size_t>(i)] = LayerColour(i);
    }
    return Packs::NearestColourMap(from, to, layer_ == GfxLayer::Layer3 ? 4 : 16);
}

int ReskinEditor::AddPage(bool sprites) {
    if (!draft_) return 0;
    Change();
    const int page = draft_->AddPage(sprites);
    if (page == 0) undo_.pop_back();
    dirty_ = true;
    return page;
}

bool ReskinEditor::PageAssign(bool sprites, int page, int exTile, int tile, int w, int h) {
    if (!ex_ || !draft_ || w < 1 || h < 1 || page < 1 || page > draft_->Pages(sprites)) return false;
    const int limit = static_cast<int>(sprites ? Packs::kObjPageTiles : Packs::kGfxPageTiles);
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const int e = exTile + dy * kSheetWide + dx, t = tile + dy * kSheetWide + dx;
            if (e < 0 || e >= static_cast<int>(ex_->Tiles()) || t < 0 || t >= limit) return false;
        }
    }
    Change();
    std::array<uint8_t, 16> map = MatchMap();
    if (Matching()) {
        // (to the page's colours, not the level's)
        std::array<uint16_t, 16> from{}, to{};
        for (int i = 0; i < 16; ++i) {
            from[static_cast<size_t>(i)] = exPal_.colours[static_cast<size_t>(exViewRow_ * 16 + i)];
            to[static_cast<size_t>(i)] = PageColour(sprites, page, viewRow_, i);
        }
        map = Packs::NearestColourMap(from, to);
    }
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const int e = exTile + dy * kSheetWide + dx, t = tile + dy * kSheetWide + dx;
            std::vector<uint8_t> bytes(32);
            std::array<uint8_t, 64> px = Packs::DecodeTile(ex_->tiles.data() + static_cast<size_t>(e) * ex_->TileBytes(), ex_->bpp);
            for (uint8_t& v : px) v = map[v & 15];
            Packs::EncodeTile(px, 4, bytes.data());
            draft_->SetPageTile(sprites, page, t, bytes);
        }
    }
    dirty_ = true;
    return true;
}

uint16_t ReskinEditor::PageColour(bool sprites, int page, int row, int index) const {
    const std::vector<uint16_t> colours = draft_ ? draft_->PageColours(sprites, page) : std::vector<uint16_t>();
    const size_t at = static_cast<size_t>(row * 16 + index);
    return at < colours.size() ? colours[at] : RowColour(row + (sprites ? 8 : 0), index);
}

bool ReskinEditor::PageRow(bool sprites, int page, int row, int exRow) {
    if (!draft_ || !exPalLoaded_ || page < 1 || page > draft_->Pages(sprites) || row < 0 || row > 7 || exRow < 0 || exRow > 15) return false;
    // The page's first colours are the level's (all 128 apply together).
    std::vector<uint16_t> colours(128);
    for (int i = 0; i < 128; ++i) colours[static_cast<size_t>(i)] = PageColour(sprites, page, i / 16, i % 16);
    for (int c = 1; c < 16; ++c) colours[static_cast<size_t>(row * 16 + c)] = exPal_.colours[static_cast<size_t>(exRow * 16 + c)];
    Change();
    draft_->SetPageColours(sprites, page, colours);
    dirty_ = true;
    return true;
}

uint32_t ReskinEditor::MetatileKey(uint16_t m) const {
    if (target_.game == Packs::Game::Smb3) return (sources_ ? static_cast<uint32_t>(sources_->tileset) << 16 : 0u) | m;
    return m;
}

// Map16's quadrant order (top-left, bottom-left, top-right, bottom-right;
// SMB2's is the screen's) to a banked metatile's (top-left, top-right,
// bottom-left, bottom-right).
static int BankedWord(Packs::Game game, int q) {
    static constexpr int kColumns[4] = {0, 2, 1, 3};
    return game == Packs::Game::Smb2u ? q : kColumns[q];
}

bool ReskinEditor::Bank(uint16_t m, int q, int page) {
    if (!draft_ || q < 0 || q > 3 || m > (target_.game == Packs::Game::Smb3 || target_.game == Packs::Game::Smb2u ? 0x1FF : 0xFF)) return false;
    if (page < 0 || page > draft_->Pages(false)) return false;
    Change();
    draft_->SetBanked(MetatileKey(m), BankedWord(target_.game, q), page);
    return true;
}

int ReskinEditor::BankedPage(uint16_t m, int q) const {
    if (!draft_ || q < 0 || q > 3) return 0;
    return draft_->Banked(MetatileKey(m))[static_cast<size_t>(BankedWord(target_.game, q))];
}

bool ReskinEditor::Skin(uint16_t id, int page) {
    if (!draft_ || id > 0xFF || page < 0 || page > draft_->Pages(true)) return false;
    Change();
    draft_->SetSpriteSkin(id, page);
    return true;
}

uint16_t ReskinEditor::CycleColour(int cycle, int row, int column) const {
    const std::vector<Packs::PaletteCycle>& cycles = Packs::PaletteCycles(target_.game);
    if (!draft_ || cycle < 0 || cycle >= static_cast<int>(cycles.size())) return 0;
    return draft_->Word(cycles[static_cast<size_t>(cycle)].At(row, column));
}

bool ReskinEditor::SetCycleColour(int cycle, int row, int column, uint16_t colour) {
    const std::vector<Packs::PaletteCycle>& cycles = Packs::PaletteCycles(target_.game);
    if (!draft_ || cycle < 0 || cycle >= static_cast<int>(cycles.size())) return false;
    const Packs::PaletteCycle& c = cycles[static_cast<size_t>(cycle)];
    if (row < 0 || row >= c.rows || column < 0 || column >= c.columns) return false;
    Change();
    const bool ok = draft_->SetColour(c.At(row, column), colour);
    dirty_ = true;
    return ok;
}

uint16_t ReskinEditor::RowColour(int row, int index) const {
    const size_t at = static_cast<size_t>(row * 16 + index) * 2;
    if (!sources_ || at + 1 >= 0x200) return 0;
    if (const uint32_t src = sources_->palette[at]; src && draft_) return draft_->Word(src);
    return static_cast<uint16_t>(sources_->cgramBytes[at] | sources_->cgramBytes[at + 1] << 8);
}

bool ReskinEditor::SetColour(int row, int index, uint16_t colour) {
    const size_t at = static_cast<size_t>(row * 16 + index) * 2;
    if (!sources_ || !draft_ || at >= 0x200 || !sources_->palette[at]) return false;
    Change();
    const bool ok = draft_->SetColour(sources_->palette[at], colour);
    dirty_ = true;
    return ok;
}

bool ReskinEditor::SetRow(int row, int exRow) {
    if (!sources_ || !draft_ || !exPalLoaded_ || row < 0 || row > 15 || exRow < 0 || exRow > 15) return false;
    for (int c = 1; c < 16; ++c) {
        if (!sources_->palette[static_cast<size_t>(row * 16 + c) * 2]) return false;
    }
    Change();
    for (int c = 1; c < 16; ++c) {
        draft_->SetColour(sources_->palette[static_cast<size_t>(row * 16 + c) * 2], exPal_.colours[static_cast<size_t>(exRow * 16 + c)]);
    }
    dirty_ = true;
    return true;
}

std::vector<uint16_t> ReskinEditor::TileUsers(int n) const {
    std::vector<uint16_t> users;
    if (!sources_ || !draft_ || !rom_) return users;
    const int count = target_.game == Packs::Game::Smb3 || target_.game == Packs::Game::Smb2u ? 0x200 : 0x100;
    for (int m = 0; m < count; ++m) {
        const uint32_t at = Map16EntryAddress(*rom_, GameX2(target_.game), sources_->tileset, static_cast<uint16_t>(m));
        if (!at) continue;
        for (uint32_t q = 0; q < 4; ++q) {
            if ((draft_->Word(at + q * 2) & 0x3FF) == static_cast<uint16_t>(n)) {
                users.push_back(static_cast<uint16_t>(m));
                break;
            }
        }
    }
    return users;
}

bool ReskinEditor::SetMap16(uint16_t m, int q, uint16_t word) {
    if (!sources_ || !draft_ || !rom_ || q < 0 || q > 3) return false;
    const uint32_t at = Map16EntryAddress(*rom_, GameX2(target_.game), sources_->tileset, m);
    if (!at || !Packs::GfxRegionOf(target_.game, at + static_cast<uint32_t>(q) * 2, 2)) return false;
    Change();
    draft_->SetWord(at + static_cast<uint32_t>(q) * 2, word);
    dirty_ = true;
    return true;
}

bool ReskinEditor::SaveToPack(const std::string& name) {
    if (!pack_ || !draft_ || name.empty()) return false;
    const std::string old = name_;
    // The reskin itself: replaced (renamed) or added; an empty one removed.
    auto it = std::find_if(pack_->reskins.begin(), pack_->reskins.end(), [&](const Packs::Reskin& r) { return r.name == old; });
    if (const Packs::Reskin* clash = pack_->FindReskin(name); clash && name != old) return false;
    const bool empty = draft_->Empty();
    if (empty) {
        if (it != pack_->reskins.end()) pack_->reskins.erase(it);
    } else if (it != pack_->reskins.end()) {
        *it = draft_->Save(name);
    } else {
        pack_->reskins.push_back(draft_->Save(name));
    }
    // Renamed: every area that named it follows.
    auto follow = [&](std::string& named) {
        if (named == old) named = empty ? std::string() : name;
    };
    for (Packs::Level& level : pack_->levels) {
        for (Packs::SmbArea& a : level.smbAreas) follow(a.reskin);
        for (Packs::Smb3Area& a : level.smb3Areas) follow(a.reskin);
        for (Packs::Smb2Sublevel& a : level.smb2Areas) follow(a.reskin);
    }
    for (Packs::Pack::AreaReskin& a : pack_->areaReskins) follow(a.reskin);
    std::erase_if(pack_->areaReskins, [](const Packs::Pack::AreaReskin& a) { return a.reskin.empty(); });
    // The target's areas, as ticked.
    for (size_t i = 0; i < target_.areas.size(); ++i) {
        const bool on = !empty && i < bound_.size() && bound_[i];
        const uint32_t key = target_.areas[i].key;
        if (target_.packLevel >= 0 && target_.packLevel < static_cast<int>(pack_->levels.size())) {
            Packs::Level& level = pack_->levels[static_cast<size_t>(target_.packLevel)];
            std::string* named = key < level.smbAreas.size()    ? &level.smbAreas[key].reskin
                                 : key < level.smb3Areas.size() ? &level.smb3Areas[key].reskin
                                 : key < level.smb2Areas.size() ? &level.smb2Areas[key].reskin
                                                                : nullptr;
            if (named && (on || *named == name)) *named = on ? name : std::string();
            continue;
        }
        auto at = std::find_if(pack_->areaReskins.begin(), pack_->areaReskins.end(),
                               [&](const Packs::Pack::AreaReskin& a) { return a.game == target_.game && a.area == key; });
        if (on) {
            if (at != pack_->areaReskins.end()) {
                at->reskin = name;
            } else {
                pack_->areaReskins.push_back({target_.game, key, name});
            }
        } else if (at != pack_->areaReskins.end() && at->reskin == name) {
            pack_->areaReskins.erase(at);
        }
    }
    name_ = name;
    if (host_.edited) host_.edited();
    return true;
}

bool ReskinEditor::UseReskin(const std::string& name) {
    if (!pack_ || !draft_) return false;
    const Packs::Reskin* reskin = pack_->FindReskin(name);
    if (!reskin || reskin->game != target_.game) return false;
    Change();
    draft_->Load(*reskin);
    name_ = name;
    std::fill(bound_.begin(), bound_.end(), true);
    Refresh();
    return true;
}

std::vector<uint32_t> ReskinEditor::SheetRgba(int tiles, int wide, const std::function<std::array<uint8_t, 64>(int)>& pixels,
                                              const std::function<uint32_t(uint8_t)>& colour) const {
    const int rows = (tiles + wide - 1) / wide;
    const int w = wide * 8, h = std::max(rows, 1) * 8;
    std::vector<uint32_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h), 0xFF000000u);
    for (int n = 0; n < tiles; ++n) {
        const std::array<uint8_t, 64> px = pixels(n);
        const int x0 = (n % wide) * 8, y0 = (n / wide) * 8;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const uint8_t v = px[static_cast<size_t>(y * 8 + x)];
                rgba[static_cast<size_t>(y0 + y) * w + x0 + x] = v == 0 ? Checker(x0 + x, y0 + y) : colour(v);
            }
        }
    }
    return rgba;
}

void ReskinEditor::Rebuild() {
    if (dirty_ && sources_ && sheet_ != 0 && draft_) {
        if (levelTexture_) Platform::DestroyTexture(levelTexture_);
        const bool sprites = sheet_ < 0;
        const int page = std::abs(sheet_), tiles = static_cast<int>(sprites ? Packs::kObjPageTiles : Packs::kGfxPageTiles);
        const std::vector<uint32_t> rgba = SheetRgba(
            tiles, kSheetWide,
            [&](int n) {
                const std::vector<uint8_t> b = draft_->PageTile(sprites, page, n);
                return Packs::DecodeTile(b.data(), 4);
            },
            [&](uint8_t v) { return Packs::Rgba(PageColour(sprites, page, viewRow_, v)); });
        levelTexture_ = Platform::MakeTexture(rgba.data(), kSheetWide * 8, tiles / kSheetWide * 8);
        dirty_ = false;
    }
    if (dirty_ && sources_) {
        if (levelTexture_) Platform::DestroyTexture(levelTexture_);
        const std::vector<uint32_t> rgba = SheetRgba(
            tiles_, kSheetWide,
            [&](int n) {
                const std::vector<uint8_t> b = TileBytes(n, frame_);
                std::array<uint8_t, 64> px = Packs::DecodeTile(b.data(), LayerBpp());
                if (!TileFromRom(n)) {
                    for (uint8_t& v : px) v = v ? 0xFF : 0; // not the ROM's: drawn dim below
                }
                return px;
            },
            [&](uint8_t v) { return v == 0xFF ? 0xFF505050u : Packs::Rgba(LayerColour(v)); });
        levelTexture_ = Platform::MakeTexture(rgba.data(), kSheetWide * 8, std::max(tiles_ / kSheetWide, 1) * 8);
        dirty_ = false;
    }
    if (exDirty_ && ex_) {
        if (exTexture_) Platform::DestroyTexture(exTexture_);
        const int tiles = static_cast<int>(ex_->Tiles());
        const std::vector<uint32_t> rgba = SheetRgba(
            tiles, kSheetWide, [&](int n) { return Packs::DecodeTile(ex_->tiles.data() + static_cast<size_t>(n) * ex_->TileBytes(), ex_->bpp); },
            [&](uint8_t v) {
                if (!exPalLoaded_) return 0xFF000000u | (static_cast<uint32_t>(v * 17) * 0x010101u);
                return Packs::Rgba(exPal_.colours[static_cast<size_t>(exViewRow_ * 16 + v)]);
            });
        exTexture_ = Platform::MakeTexture(rgba.data(), kSheetWide * 8, std::max((tiles + kSheetWide - 1) / kSheetWide, 1) * 8);
        exDirty_ = false;
    }
}

void ReskinEditor::Draw(bool* open) {
    if (!draft_) return;
    Rebuild();
    ImGui::SetNextWindowSize(ImVec2(900, 760), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Reskin", open)) {
        ImGui::End();
        return;
    }
    ImGui::Text("%s %s: %zu bytes changed", Packs::GameName(target_.game), target_.label.c_str(), draft_->ChangedBytes());
    static char nameBuf[96];
    if (ImGui::IsWindowAppearing()) std::snprintf(nameBuf, sizeof nameBuf, "%s", name_.c_str());
    ImGui::SetNextItemWidth(260);
    ImGui::InputText("Name", nameBuf, sizeof nameBuf);
    ImGui::SameLine();
    if (ImGui::Button("Save to the pack")) status_ = SaveToPack(nameBuf) ? "In the pack (not saved to disk yet)." : "Not saved: the name is taken or empty.";
    ImGui::SameLine();
    if (ImGui::Button("Preview")) Refresh();
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_.empty());
    if (ImGui::Button("Undo")) Undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_.empty());
    if (ImGui::Button("Redo")) Redo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Revert all")) {
        Change();
        draft_.emplace(target_.game, *rom_);
        dirty_ = true;
    }
    // Another reskin of the pack's for this game, to share it.
    if (pack_) {
        std::vector<const char*> names;
        for (const Packs::Reskin& r : pack_->reskins) {
            if (r.game == target_.game && r.name != name_) names.push_back(r.name.c_str());
        }
        if (!names.empty()) {
            static int pick = 0;
            pick = std::min(pick, static_cast<int>(names.size()) - 1);
            ImGui::SetNextItemWidth(260);
            ImGui::Combo("##use", &pick, names.data(), static_cast<int>(names.size()));
            ImGui::SameLine();
            if (ImGui::Button("Use this reskin here") && UseReskin(names[static_cast<size_t>(pick)])) {
                std::snprintf(nameBuf, sizeof nameBuf, "%s", name_.c_str());
            }
        }
    }
    if (target_.areas.size() > 1) {
        // Which area the sheets and palettes are of (the draft is one for all).
        ImGui::SetNextItemWidth(260);
        if (ImGui::BeginCombo("Showing", target_.areas[static_cast<size_t>(target_.view)].label.c_str())) {
            for (size_t i = 0; i < target_.areas.size(); ++i) {
                if (ImGui::Selectable(target_.areas[i].label.c_str(), static_cast<int>(i) == target_.view)) ShowArea(static_cast<int>(i));
            }
            ImGui::EndCombo();
        }
    }
    ImGui::TextDisabled("Given the reskin when saved:");
    for (size_t i = 0; i < target_.areas.size(); ++i) {
        bool on = i < bound_.size() && bound_[i];
        if (ImGui::Checkbox(target_.areas[i].label.c_str(), &on) && i < bound_.size()) bound_[i] = on;
    }
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
    ImGui::TextDisabled("The level's tiles as its own load put them (the ROM's only: grey ones are not). Click one to put the\n"
                        "ExGFX selection there; right-click to put the cartridge's back.");

    // The level's tiles, or a page's (E9: tiles past VRAM).
    ImGui::BeginGroup();
    {
        // (The level's three layers are sheet 0 with layer_ set; a page is
        // its sheet number.)
        constexpr int kLayer3 = 0x10000, kSprites = 0x10001;
        std::vector<std::string> labels = {"The level's BG tiles", "Its Layer 3 tiles", "Its sprite tiles"};
        std::vector<int> values = {0, kLayer3, kSprites};
        for (int p = 1; p <= draft_->Pages(false); ++p) labels.push_back("BG page " + std::to_string(p)), values.push_back(p);
        for (int p = 1; p <= draft_->Pages(true); ++p) labels.push_back("Sprite page " + std::to_string(p)), values.push_back(-p);
        const int now = sheet_ != 0 ? sheet_ : layer_ == GfxLayer::Layer3 ? kLayer3 : layer_ == GfxLayer::Sprites ? kSprites : 0;
        int pick = 0;
        for (size_t i = 0; i < values.size(); ++i) pick = values[i] == now ? static_cast<int>(i) : pick;
        ImGui::SetNextItemWidth(170);
        if (ImGui::BeginCombo("##sheet", labels[static_cast<size_t>(pick)].c_str())) {
            for (size_t i = 0; i < labels.size(); ++i) {
                if (!ImGui::Selectable(labels[i].c_str(), static_cast<int>(i) == pick)) continue;
                if (values[i] == 0 || values[i] == kLayer3 || values[i] == kSprites) {
                    SetLayer(values[i] == kLayer3 ? GfxLayer::Layer3 : values[i] == kSprites ? GfxLayer::Sprites : GfxLayer::Bg);
                } else {
                    sheet_ = values[i], dirty_ = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add BG page")) {
            if (const int p = AddPage(false)) sheet_ = p;
            else status_ = "No page added: a pack's reskin has 64 pages at most.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Add sprite page")) {
            if (const int p = AddPage(true)) sheet_ = -p;
            else status_ = "No page added: a pack's reskin has 64 pages at most.";
        }
    }
    if (sheet_ != 0) {
        ImGui::TextDisabled("A page's tiles at the %s tile numbers: click to put the ExGFX selection there, right-click to clear.\n%s",
                            sheet_ > 0 ? "tilemap's" : "OAM's", sheet_ > 0 ? "Bank a metatile's words onto it under Map16 below." : "Skin a sprite ID with it under Sprites below.");
    }
    ImGui::SetNextItemWidth(120);
    ImGui::SliderInt("Row##level", &viewRow_, 0, 7);
    if (ImGui::IsItemEdited()) dirty_ = true;
    int mostFrames = 0;
    for (int n = 0; n < tiles_; ++n) mostFrames = std::max(mostFrames, Frames(n));
    if (mostFrames > 1 && sheet_ == 0) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        if (ImGui::SliderInt("Frame", &frame_, 0, mostFrames - 1)) dirty_ = true;
        ImGui::SameLine();
        ImGui::Checkbox("Into every frame", &allFrames_);
    }
    ImGui::BeginChild("level", ImVec2(kSheetWide * 8 * kScale + 20, 520), ImGuiChildFlags_Borders);
    if (levelTexture_ && sheet_ != 0) {
        const bool sprites = sheet_ < 0;
        const int page = std::abs(sheet_), tiles = static_cast<int>(sprites ? Packs::kObjPageTiles : Packs::kGfxPageTiles);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Image(static_cast<ImTextureID>(levelTexture_), ImVec2(kSheetWide * 8 * kScale, static_cast<float>(tiles / kSheetWide * 8) * kScale));
        if (ImGui::IsItemHovered()) {
            const ImVec2 m = ImGui::GetMousePos();
            const int n = static_cast<int>((m.y - at.y) / (8 * kScale)) * kSheetWide + static_cast<int>((m.x - at.x) / (8 * kScale));
            if (n >= 0 && n < tiles) {
                ImGui::SetTooltip("%s page %d, tile $%03X", sprites ? "Sprite" : "BG", page, n);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && pickX_ >= 0 && !PageAssign(sprites, page, pickY_ * kSheetWide + pickX_, n, pickW_, pickH_)) {
                    status_ = "Not there: the block runs past the page.";
                }
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                    Change();
                    draft_->SetPageTile(sprites, page, n, std::vector<uint8_t>(32, 0));
                    dirty_ = true;
                }
            }
        }
    } else if (levelTexture_) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 size(kSheetWide * 8 * kScale, static_cast<float>(std::max(tiles_ / kSheetWide, 1) * 8) * kScale);
        ImGui::Image(static_cast<ImTextureID>(levelTexture_), size);
        if (layer_ == GfxLayer::Bg && sources_ && rom_) {
            // The Map16 section's metatile: its four tiles outlined.
            const uint32_t entry = Map16EntryAddress(*rom_, GameX2(target_.game), sources_->tileset, static_cast<uint16_t>(map16_));
            for (uint32_t q = 0; q < 4 && entry; ++q) {
                const int t = draft_->Word(entry + q * 2) & 0x3FF;
                if (t >= tiles_) continue;
                const ImVec2 a(at.x + static_cast<float>(t % kSheetWide) * 8 * kScale, at.y + static_cast<float>(t / kSheetWide) * 8 * kScale);
                ImGui::GetWindowDrawList()->AddRect(a, ImVec2(a.x + 8 * kScale, a.y + 8 * kScale), IM_COL32(0, 220, 255, 255), 0, 0, 2.0f);
            }
        }
        if (ImGui::IsItemHovered()) {
            const ImVec2 m = ImGui::GetMousePos();
            const int n = static_cast<int>((m.y - at.y) / (8 * kScale)) * kSheetWide + static_cast<int>((m.x - at.x) / (8 * kScale));
            if (n >= 0 && n < tiles_) {
                const uint32_t src = sources_ ? sources_->TileByte(layer_, n, 0, static_cast<size_t>(frame_)) : 0;
                const Packs::GfxRegion* region = src ? Packs::GfxRegionOf(target_.game, src, 1) : nullptr;
                // By use: the metatiles drawing it (BG tiles only: Map16 is BG1's).
                std::string uses;
                const std::vector<uint16_t> users = layer_ == GfxLayer::Bg ? TileUsers(n) : std::vector<uint16_t>();
                for (size_t i = 0; i < users.size() && i < 24; ++i) {
                    char m[8];
                    std::snprintf(m, sizeof m, " $%02X", users[i]);
                    uses += m;
                }
                if (users.size() > 24) uses += " ...";
                ImGui::SetTooltip("Tile $%03X%s%s\n%s%s%s", n, region ? "  from " : "  not the ROM's", region ? region->name.c_str() : "",
                                  Frames(n) > 1 ? (std::to_string(Frames(n)) + " frames\n").c_str() : "",
                                  users.empty() ? (layer_ == GfxLayer::Bg ? "No metatile draws it." : "") : "Drawn by metatiles",
                                  users.empty() ? "" : (uses + "\n(Ctrl-click: the next one under Map16)").c_str());
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::GetIO().KeyCtrl) {
                    // The next metatile using it, in the Map16 section.
                    if (!users.empty()) {
                        const auto next = std::upper_bound(users.begin(), users.end(), static_cast<uint16_t>(map16_));
                        map16_ = next != users.end() ? *next : users.front();
                    }
                } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && pickX_ >= 0) {
                    if (!Assign(pickY_ * kSheetWide + pickX_, n, pickW_, pickH_, allFrames_ ? -1 : frame_)) status_ = "Not there: a tile there is not the ROM's.";
                }
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && TileFromRom(n)) {
                    Change();
                    for (int f = 0; f < Frames(n); ++f) {
                        for (int k = 0; k < GfxSources::TileSize(layer_); ++k) draft_->Revert(sources_->TileByte(layer_, n, k, static_cast<size_t>(f)), 1);
                    }
                    dirty_ = true;
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::EndGroup();
    ImGui::SameLine();

    // The ExGFX file.
    ImGui::BeginGroup();
    static char exBuf[260], palBuf[260];
    ImGui::SetNextItemWidth(170);
    ImGui::InputText("ExGFX", exBuf, sizeof exBuf);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    int bppChoice = exBpp_ == 2 ? 1 : 0;
    if (ImGui::Combo("##bpp", &bppChoice, "4bpp\0" "2bpp (Layer 3)\0")) exBpp_ = bppChoice == 1 ? 2 : 4;
    ImGui::SameLine();
    if (ImGui::Button("Load##gfx")) {
        std::string error;
        status_ = LoadExGfx(exBuf, exBpp_, error) ? "" : "Not loaded: " + error;
    }
    ImGui::SetNextItemWidth(170);
    ImGui::InputText("Palette", palBuf, sizeof palBuf);
    ImGui::SameLine();
    if (ImGui::Button("Load##pal")) {
        std::string error;
        status_ = LoadPalette(palBuf, error) ? "" : "Not loaded: " + error;
    }
    ImGui::SetNextItemWidth(120);
    if (ImGui::SliderInt("Row##ex", &exViewRow_, 0, 15)) exDirty_ = true;
    ImGui::SameLine();
    ImGui::BeginDisabled(!exPalLoaded_);
    ImGui::Checkbox("Match colours", &match_);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Put each pixel in the colour of the left sheet's row nearest its own in this row of the\n"
                          "ExGFX palette, instead of keeping its colour number. (Needs a palette.)");
    }
    ImGui::TextDisabled("Click a tile; shift-click another for a block.");
    ImGui::BeginChild("exgfx", ImVec2(kSheetWide * 8 * kScale + 20, 300), ImGuiChildFlags_Borders);
    if (exTexture_ && ex_) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const int rows = (static_cast<int>(ex_->Tiles()) + kSheetWide - 1) / kSheetWide;
        ImGui::Image(static_cast<ImTextureID>(exTexture_), ImVec2(kSheetWide * 8 * kScale, rows * 8 * kScale));
        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const ImVec2 m = ImGui::GetMousePos();
            const int x = static_cast<int>((m.x - at.x) / (8 * kScale)), y = static_cast<int>((m.y - at.y) / (8 * kScale));
            if (ImGui::GetIO().KeyShift && pickX_ >= 0) {
                pickW_ = std::max(1, x - pickX_ + 1), pickH_ = std::max(1, y - pickY_ + 1);
            } else {
                pickX_ = x, pickY_ = y, pickW_ = pickH_ = 1;
            }
        }
        if (pickX_ >= 0) {
            ImGui::GetWindowDrawList()->AddRect(ImVec2(at.x + pickX_ * 8 * kScale, at.y + pickY_ * 8 * kScale),
                                                ImVec2(at.x + (pickX_ + pickW_) * 8 * kScale, at.y + (pickY_ + pickH_) * 8 * kScale),
                                                IM_COL32(255, 220, 0, 255), 0, 0, 2.0f);
        }
    } else {
        ImGui::TextDisabled("No ExGFX loaded (raw or LC_LZ2 .bin).");
    }
    ImGui::EndChild();

    // Palettes: the level's rows 0-7, or the sprites' 8-15 (the ROM's
    // colours are editable), and the ExGFX palette's.
    ImGui::SeparatorText(layer_ == GfxLayer::Sprites && sheet_ == 0 ? "Palettes (the sprites' rows 8-15)" : "Palettes");
    const int base = sheet_ == 0 ? PaletteBase() : 0;
    for (int r = base; r < base + 8; ++r) {
        ImGui::Text("%2d", r);
        for (int c = 0; c < 16; ++c) {
            ImGui::SameLine(0, 1);
            const uint32_t rgba = Packs::Rgba(RowColour(r, c));
            const ImVec4 col(static_cast<float>(rgba & 0xFF) / 255.f, static_cast<float>((rgba >> 8) & 0xFF) / 255.f,
                             static_cast<float>((rgba >> 16) & 0xFF) / 255.f, 1.0f);
            ImGui::PushID(r * 16 + c);
            const bool fromRom = sources_ && sources_->palette[static_cast<size_t>(r * 16 + c) * 2];
            if (ImGui::ColorButton("##c", col, ImGuiColorEditFlags_NoTooltip, ImVec2(12, 12)) && fromRom && c > 0) {
                ImGui::OpenPopup("edit");
            }
            if (ImGui::BeginPopup("edit")) {
                float f[3] = {col.x, col.y, col.z};
                if (ImGui::ColorPicker3("##p", f)) {
                    SetColour(r, c, Packs::SnesColour(static_cast<uint8_t>(f[0] * 255), static_cast<uint8_t>(f[1] * 255), static_cast<uint8_t>(f[2] * 255)));
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }
    if (sheet_ != 0) {
        const bool sprites = sheet_ < 0;
        ImGui::BeginDisabled(!exPalLoaded_);
        ImGui::SetNextItemWidth(80);
        ImGui::SliderInt("Page row", &rowTarget_, 0, 7);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80);
        ImGui::SliderInt("from ExGFX row##page", &rowSource_, 0, 15);
        ImGui::SameLine();
        if (ImGui::Button("Copy into the page")) PageRow(sprites, std::abs(sheet_), rowTarget_, rowSource_);
        ImGui::EndDisabled();
        ImGui::TextDisabled("A page's colours replace the level's %s while its tiles draw.", sprites ? "sprite rows 8-15" : "rows 0-7");
    }
    ImGui::SetNextItemWidth(80);
    ImGui::SliderInt("Level row", &rowTarget_, 0, 7);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    ImGui::SliderInt("from ExGFX row", &rowSource_, 0, 15);
    ImGui::SameLine();
    ImGui::BeginDisabled(!exPalLoaded_);
    if (ImGui::Button("Copy colours 1-15")) {
        if (!SetRow(base + rowTarget_, rowSource_)) status_ = "Not that row: some of its colours are not the ROM's.";
    }
    ImGui::EndDisabled();

    // The palette engine's cycles (SMB1 / The Lost Levels): each step's
    // colours, editable as the rows are.
    const std::vector<Packs::PaletteCycle>& cycles = Packs::PaletteCycles(target_.game);
    if (!cycles.empty() && ImGui::CollapsingHeader("Palette cycles")) {
        ImGui::TextDisabled("The colours the game cycles through, step by step, in place of the rows' own.");
        for (size_t i = 0; i < cycles.size(); ++i) {
            const Packs::PaletteCycle& c = cycles[i];
            ImGui::PushID(static_cast<int>(1000 + i));
            ImGui::TextUnformatted(c.name.c_str());
            for (int r = 0; r < c.rows; ++r) {
                ImGui::Text("  %d", r + 1);
                for (int k = 0; k < c.columns; ++k) {
                    ImGui::SameLine(0, 1);
                    const uint32_t rgba = Packs::Rgba(CycleColour(static_cast<int>(i), r, k));
                    const ImVec4 col(static_cast<float>(rgba & 0xFF) / 255.f, static_cast<float>((rgba >> 8) & 0xFF) / 255.f,
                                     static_cast<float>((rgba >> 16) & 0xFF) / 255.f, 1.0f);
                    ImGui::PushID(r * 16 + k);
                    if (ImGui::ColorButton("##c", col, ImGuiColorEditFlags_NoTooltip, ImVec2(12, 12))) ImGui::OpenPopup("edit");
                    if (ImGui::BeginPopup("edit")) {
                        float f[3] = {col.x, col.y, col.z};
                        if (ImGui::ColorPicker3("##p", f)) {
                            SetCycleColour(static_cast<int>(i), r, k,
                                           Packs::SnesColour(static_cast<uint8_t>(f[0] * 255), static_cast<uint8_t>(f[1] * 255),
                                                             static_cast<uint8_t>(f[2] * 255)));
                        }
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
    }

    // Map16: a metatile's four tilemap words.
    ImGui::SeparatorText("Map16");
    ImGui::SetNextItemWidth(100);
    ImGui::InputInt("Metatile", &map16_, 1, 16, ImGuiInputTextFlags_CharsHexadecimal);
    map16_ = std::clamp(map16_, 0, target_.game == Packs::Game::Smb3 || target_.game == Packs::Game::Smb2u ? 0x1FF : 0xFF);
    if (target_.game == Packs::Game::Smb2u) {
        ImGui::SameLine();
        ImGui::TextDisabled("(a flagged tile: $100 + its tile)");
    }
    if (sources_ && rom_) {
        const uint32_t at = Map16EntryAddress(*rom_, GameX2(target_.game), sources_->tileset, static_cast<uint16_t>(map16_));
        static const char* const kColumns[] = {"top-left", "bottom-left", "top-right", "bottom-right"};
        static const char* const kRows[] = {"top-left", "top-right", "bottom-left", "bottom-right"}; // SMB2's
        const char* const* kQuad = target_.game == Packs::Game::Smb2u ? kRows : kColumns;
        for (int q = 0; q < 4 && at; ++q) {
            uint16_t word = draft_->Word(at + static_cast<uint32_t>(q) * 2);
            ImGui::SetNextItemWidth(80);
            ImGui::PushID(q);
            if (ImGui::InputScalar(kQuad[q], ImGuiDataType_U16, &word, nullptr, nullptr, "%04X", ImGuiInputTextFlags_CharsHexadecimal |
                                                                                             ImGuiInputTextFlags_EnterReturnsTrue)) {
                SetMap16(static_cast<uint16_t>(map16_), q, word);
            }
            ImGui::PopID();
            ImGui::SameLine();
            ImGui::TextDisabled("tile $%03X, row %d%s%s", word & 0x3FF, (word >> 10) & 7, (word & 0x4000) ? ", flipped" : "",
                                (word & 0x8000) ? ", upside down" : "");
            if (draft_->Pages(false) > 0) {
                ImGui::SameLine();
                int page = BankedPage(static_cast<uint16_t>(map16_), q);
                std::string items = "VRAM";
                items.push_back('\0');
                for (int p = 1; p <= draft_->Pages(false); ++p) items += "page " + std::to_string(p), items.push_back('\0');
                ImGui::SetNextItemWidth(90);
                ImGui::PushID(100 + q);
                if (ImGui::Combo("##page", &page, items.c_str())) Bank(static_cast<uint16_t>(map16_), q, page);
                ImGui::PopID();
            }
        }
    }

    // Sprites: an ID drawn from a sprite page.
    if (draft_->Pages(true) > 0) {
        ImGui::SeparatorText("Sprites");
        ImGui::SetNextItemWidth(100);
        ImGui::InputInt("Sprite ID", &skinId_, 1, 16, ImGuiInputTextFlags_CharsHexadecimal);
        skinId_ = std::clamp(skinId_, 0, 0xFF);
        ImGui::SameLine();
        int page = draft_->SpriteSkin(static_cast<uint16_t>(skinId_));
        std::string items = "its own tiles";
        items.push_back('\0');
        for (int p = 1; p <= draft_->Pages(true); ++p) items += "sprite page " + std::to_string(p), items.push_back('\0');
        ImGui::SetNextItemWidth(140);
        if (ImGui::Combo("##skin", &page, items.c_str())) Skin(static_cast<uint16_t>(skinId_), page);
        ImGui::TextDisabled("The ID its own game keeps in the slot (SMB1 / The Lost Levels $1C, SMB3 $0671).");
    }
    ImGui::EndGroup();
    ImGui::End();
}

} // namespace Editor
