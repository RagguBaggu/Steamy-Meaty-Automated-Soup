#include "Editor/MapEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <span>

#include "Core/Bus.h"
#include "Packs/MapOverlay.h"
#include "Packs/Vanilla.h"
#include "Platform/Host.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"

namespace Editor {

namespace {

constexpr int kUndoDepth = 200;
// The panels' room: one map's panel tables share the block every world's
// had (Packs/MapOverlay.h), less the warp zone's: 4 + 8 a panel.
constexpr int kPanelRoom = (0x21E385 - 0x21D8C5 - 4) / 8;

const char* const kWorldNames[] = {"World 1", "World 2", "World 3", "World 4", "World 5",
                                   "World 6", "World 7", "World 8", "World 9 (warp zone)"};

// Misc_Defines_SMB3.asm's OverworldMusic_*, by value (1-16).
const char* const kMusicNames[] = {"(none)",      "Peach rescued", "World 1",     "World 2",   "World 3",
                                   "World 4",     "World 5",       "Victory",     "World 6",   "World 7",
                                   "World 8",     "Warp whistle",  "Toad house",  "Minigame",  "Music box",
                                   "Underground", "Cloud bonus room"};

// Map sprites (Misc_Defines_SMB3.asm's SpriteID_OWSprXX), $00-$10.
const char* const kSpriteNames[] = {"(empty)",   "Help",          "Airship",       "Hammer Bro", "Boomerang Bro",
                                    "Sledge Bro", "Fire Bro",     "Muncher",       "(unused $08)", "N-Spade",
                                    "Toad house (white)", "Coin ship", "Airship fleet (unused)", "Boat", "Tank",
                                    "Battleship", "Canoe"};

// The items a Hammer Bro can carry (the inventory's numbers).
const char* const kPrizeNames[] = {"(nothing)", "Mushroom", "Fire Flower", "Super Leaf", "Frog Suit",
                                   "Tanooki Suit", "Hammer Suit", "Jugem's Cloud", "P-Wing", "Starman",
                                   "Anchor", "Hammer", "Warp Whistle", "Music Box"};

struct Feature {
    uint32_t bit;
    const char* name;
};
const Feature kFeatures[] = {
    {Packs::kFeatureDrawbridges, "Drawbridges that flip after each level (world 3)"},
    {Packs::kFeatureCanoe, "The canoe back at its dock on a reload (world 3)"},
    {Packs::kFeatureSkyLook, "The sky's look: graphics, sky palette, cloud (world 5)"},
    {Packs::kFeatureCloudMusic, "Cloud music past screen 1 (world 5)"},
    {Packs::kFeatureNoEdgeScroll, "No scrolling at the screen's edge (worlds 5 and 8)"},
    {Packs::kFeatureDarkLandLook, "Dark Land's look (world 8)"},
    {Packs::kFeatureNoNSpade, "No N-Spade for points (world 8)"},
    {Packs::kFeatureWarpZone, "Warp zone: pipes, no pause (loads into world 9)"},
};

std::string LevelName(uint8_t game, const Randomizer::LevelEntry& entry) {
    std::string world = std::to_string(entry.world + 1);
    if (game == 1 && entry.world >= 9) world = std::string(1, static_cast<char>('A' + entry.world - 9));
    return world + "-" + std::to_string(entry.level + 1);
}

const char* GameShortName(Packs::Game game) {
    switch (game) {
        case Packs::Game::Smb1: return "SMB1";
        case Packs::Game::Smbll: return "Lost Levels";
        case Packs::Game::Smb2u: return "SMB2";
        case Packs::Game::Smb3: return "SMB3";
    }
    return "?";
}

bool InputString(const char* label, std::string& value, size_t max = 63) {
    char buffer[128];
    std::snprintf(buffer, sizeof buffer, "%s", value.c_str());
    if (!ImGui::InputText(label, buffer, std::min(sizeof buffer, max + 1))) return false;
    value = buffer;
    return true;
}

} // namespace

void DrawScreenEdges(ImDrawList* draw, ImVec2 origin, float scale, int screens, int height) {
    const ImU32 line = IM_COL32(255, 220, 0, 170), text = IM_COL32(255, 230, 90, 255), shade = IM_COL32(0, 0, 0, 150);
    const float bottom = origin.y + static_cast<float>(height) * scale;
    for (int s = 0; s < screens; ++s) {
        const float x = origin.x + static_cast<float>(s * LevelCanvas::kScreenWidth) * scale;
        if (s > 0) draw->AddLine(ImVec2(x, origin.y), ImVec2(x, bottom), line, 2.0f);
        char label[16];
        std::snprintf(label, sizeof label, "screen %d", s);
        const ImVec2 at(x + 4.0f, origin.y + 3.0f), size = ImGui::CalcTextSize(label);
        draw->AddRectFilled(ImVec2(at.x - 2.0f, at.y - 1.0f), ImVec2(at.x + size.x + 2.0f, at.y + size.y + 1.0f), shade, 2.0f);
        draw->AddText(at, text, label);
    }
}

MapEditor::~MapEditor() { DestroyTextures(); }

void MapEditor::DestroyTextures() {
    for (std::vector<uint64_t>& frame : screens_) {
        for (uint64_t t : frame) Platform::DestroyTexture(t);
        frame.clear();
    }
    for (uint64_t& t : tiles_) {
        if (t) Platform::DestroyTexture(t);
        t = 0;
    }
}

int MapEditor::Frame() const {
    // The game's clock (60.0988 Hz) through the four frame lengths.
    int total = 0;
    for (int f = 0; f < frames_; ++f) total += times_[static_cast<size_t>(f)] + 1;
    if (frames_ <= 1 || total <= 0) return 0;
    int t = static_cast<int>(std::fmod(ImGui::GetTime() * 60.0988, static_cast<double>(total)));
    for (int f = 0; f < frames_; ++f) {
        t -= times_[static_cast<size_t>(f)] + 1;
        if (t < 0) return f;
    }
    return 0;
}

void MapEditor::Edit(Packs::Pack* pack, int map) {
    if (pack == pack_ && map == map_) return;
    if (pack && pack != lastPack_) {
        undo_.clear();
        redo_.clear();
        lastPack_ = pack;
    }
    pack_ = pack;
    map_ = map;
    panel_ = lock_ = -1;
    stale_ = true;
    if (!pack) return;
    if (pickingArrival_ && map != pickingArrival_->target) pickingArrival_.reset(); // another map picked by hand
    if (map == returnMap_) {
        panel_ = returnPanel_;
        tool_ = Tool::Panels;
    }
    returnMap_ = -1;
}

void MapEditor::Forget() {
    Edit(nullptr, -1);
    undo_.clear();
    redo_.clear();
    lastPack_ = nullptr;
    pickingArrival_.reset();
    returnMap_ = -1;
}

bool MapEditor::PickArrival() {
    const Packs::Map* map = Current();
    if (!map || panel_ < 0 || panel_ >= static_cast<int>(map->panels.size())) return false;
    const Packs::PanelContent& content = map->panels[static_cast<size_t>(panel_)].content;
    const Packs::Map* target = content.kind == Packs::PanelContent::Kind::MapLink ? pack_->FindMap(content.level) : nullptr;
    if (!target) return false;
    pickingArrival_ = ArrivalPick{map_, panel_, static_cast<int>(target - pack_->maps.data())};
    if (host_.show) host_.show(pickingArrival_->target);
    return true;
}

void MapEditor::AddPendingNode() {
    // A cartridge world picked as a pipe's destination: added to the pack as
    // a node (as the maps list's "Add it as a node" does), and the pipe
    // linked to it.
    if (!pendingNode_ || !pack_ || !host_.cartridge) return;
    const PendingNode pending = *pendingNode_;
    pendingNode_.reset();
    // The world's node if the pack has one already, else a new one.
    std::string name;
    for (const Packs::Map& m : pack_->maps) {
        if (m.Node() && m.cartridgeWorld == pending.world) name = m.name;
    }
    std::optional<Packs::Map> node;
    if (name.empty()) {
        name = "World " + std::to_string(pending.world + 1) + " (the cartridge's)";
        for (int n = 2; pack_->FindMap(name); ++n) {
            name = "World " + std::to_string(pending.world + 1) + " (the cartridge's, " + std::to_string(n) + ")";
        }
        node = Packs::Smb3VanillaMap(*host_.cartridge, pending.world, name);
        if (!node) return;
        node->cartridgeWorld = static_cast<int8_t>(pending.world);
    }
    if (pending.map < 0 || pending.map >= static_cast<int>(pack_->maps.size())) return;
    Packs::Map& from = pack_->maps[static_cast<size_t>(pending.map)];
    if (pending.panel < 0 || pending.panel >= static_cast<int>(from.panels.size())) return;
    Change();
    Packs::PanelContent& content = from.panels[static_cast<size_t>(pending.panel)].content;
    const bool viaPipe = content.kind == Packs::PanelContent::Kind::MapLink && content.viaPipe;
    content = {};
    content.kind = Packs::PanelContent::Kind::MapLink;
    content.level = name;
    content.viaPipe = viaPipe;
    if (node) pack_->maps.push_back(std::move(*node)); // (the map being edited keeps its index)
    Edited();
}

void MapEditor::EndArrivalPick() {
    // Back to the link's own map, the link picked again.
    if (!pickingArrival_) return;
    returnMap_ = pickingArrival_->map;
    returnPanel_ = pickingArrival_->panel;
    pickingArrival_.reset();
    if (host_.show) host_.show(returnMap_);
}

Packs::Map* MapEditor::Current() {
    if (!pack_ || map_ < 0 || map_ >= static_cast<int>(pack_->maps.size())) return nullptr;
    return &pack_->maps[static_cast<size_t>(map_)];
}

void MapEditor::Change() {
    if (Packs::Map* map = Current()) {
        std::vector<Packs::Map>& undo = undo_[map_];
        undo.push_back(*map);
        if (static_cast<int>(undo.size()) > kUndoDepth) undo.erase(undo.begin());
        redo_[map_].clear();
    }
}

void MapEditor::Edited() {
    dirty_ = true;
    stale_ = true;
}

void MapEditor::Undo() {
    Packs::Map* map = Current();
    std::vector<Packs::Map>& undo = undo_[map_];
    if (!map || undo.empty()) return;
    redo_[map_].push_back(*map);
    *map = undo.back();
    undo.pop_back();
    panel_ = lock_ = -1;
    Edited();
}

void MapEditor::Redo() {
    Packs::Map* map = Current();
    std::vector<Packs::Map>& redo = redo_[map_];
    if (!map || redo.empty()) return;
    undo_[map_].push_back(*map);
    *map = redo.back();
    redo.pop_back();
    panel_ = lock_ = -1;
    Edited();
}

void MapEditor::Rename(Packs::Map& map, const std::string& name) {
    Change();
    const std::string old = map.name;
    map.name = name;
    // Links to it follow it.
    for (Packs::Map& other : pack_->maps) {
        for (Packs::MapPanel& p : other.panels) {
            if (p.content.kind == Packs::PanelContent::Kind::MapLink && p.content.level == old) p.content.level = name;
        }
    }
    Edited();
}

void MapEditor::HandleKeys() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        pickingPipeEnd_ = false;
        EndArrivalPick();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) Undo();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) Redo();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete) && tool_ == Tool::Panels && panel_ >= 0) {
        if (Packs::Map* map = Current(); map && panel_ < static_cast<int>(map->panels.size())) {
            Change();
            map->panels.erase(map->panels.begin() + panel_);
            panel_ = -1;
            Edited();
        }
    }
}

const MapGraphics* MapEditor::Look(const Packs::Map& map) {
    const bool sky = (map.style.features & Packs::kFeatureSkyLook) != 0;
    const int key = map.style.preset << 1 | (sky ? 1 : 0);
    if (const auto found = composed_.find(key); found != composed_.end()) return &found->second;
    const MapGraphics* graphics = host_.look ? host_.look(sky ? 4 : map.style.preset) : nullptr;
    const MapGraphics* palette = host_.look ? host_.look(map.style.preset) : nullptr;
    if (!graphics || !palette) return nullptr;
    MapGraphics look = *graphics;
    look.cgram = palette->cgram; // the preset's map palette (Packs/MapOverlay.h gives the slot the same)
    look.times = palette->times; // and its tile animation's timing
    return &composed_.emplace(key, std::move(look)).first->second;
}

void MapEditor::Rebuild() {
    DestroyTextures();
    stale_ = false;
    const Packs::Map* map = Current();
    const MapGraphics* look = map ? Look(*map) : nullptr;
    if (!look) {
        stale_ = map != nullptr; // try again once the graphics are there
        return;
    }
    tileReport_ = host_.cartridge ? Packs::ClassifyMapTiles(*map, *host_.cartridge) : Packs::MapTileReport{};
    const bool animated = !look->frames[0].empty();
    frames_ = animated ? 4 : 1;
    times_ = look->times;
    for (int f = 0; f < frames_; ++f) {
        const LevelCanvas picture = RenderMap(*map, *look, animated ? f : -1, &tileReport_.stillChars);
        std::vector<uint32_t> screen(static_cast<size_t>(LevelCanvas::kScreenWidth) * static_cast<size_t>(picture.height));
        for (int s = 0; s < picture.screens; ++s) {
            for (int y = 0; y < picture.height; ++y) {
                std::copy_n(picture.rgba.begin() + static_cast<ptrdiff_t>(y) * picture.Width() + s * LevelCanvas::kScreenWidth,
                            LevelCanvas::kScreenWidth, screen.begin() + static_cast<ptrdiff_t>(y) * LevelCanvas::kScreenWidth);
            }
            screens_[static_cast<size_t>(f)].push_back(Platform::MakeTexture(screen.data(), LevelCanvas::kScreenWidth, picture.height));
        }
        screensHeight_ = picture.height;
        const LevelCanvas tiles = RenderMapTiles(*look, animated ? f : -1);
        tiles_[static_cast<size_t>(f)] = Platform::MakeTexture(tiles.rgba.data(), 256, 256);
    }
}

void MapEditor::SortPanels() {
    Packs::Map* map = Current();
    if (!map) return;
    // The order CODE_29BF84 looks them up in: screen, row, column (a moved or
    // new panel; the cartridge's own order is kept until then).
    const Packs::MapCell picked = panel_ >= 0 ? map->panels[static_cast<size_t>(panel_)].cell : Packs::MapCell{};
    std::stable_sort(map->panels.begin(), map->panels.end(),
                     [](const Packs::MapPanel& a, const Packs::MapPanel& b) { return a.cell < b.cell; });
    if (panel_ >= 0) panel_ = PanelAt(picked);
}

int MapEditor::PanelAt(const Packs::MapCell& cell) {
    const Packs::Map* map = Current();
    if (!map) return -1;
    for (size_t i = 0; i < map->panels.size(); ++i) {
        if (map->panels[i].cell == cell) return static_cast<int>(i);
    }
    return -1;
}

std::vector<Packs::MapCell> MapEditor::WhistleSquares() const {
    std::vector<Packs::MapCell> squares;
    if (!host_.cartridge) return squares;
    for (uint32_t world = 0; world < 8; ++world) {
        const Packs::MapCell cell{0, static_cast<uint8_t>(host_.cartridge->Read8(0x21E5A7 + world) >> 4),
                                  static_cast<uint8_t>(host_.cartridge->Read8(0x21E595 + world) >> 4)};
        if (std::find(squares.begin(), squares.end(), cell) == squares.end()) squares.push_back(cell);
    }
    return squares;
}

const Packs::Map* MapEditor::CartridgeWarpZone() {
    if (!warpZone_ && host_.cartridge) warpZone_ = Packs::Smb3VanillaMap(*host_.cartridge, 8, "");
    return warpZone_ ? &*warpZone_ : nullptr;
}

bool MapEditor::Enterable(uint8_t tile) const {
    // CODE_238E15's test: one of DATA_218CD9's eleven tiles, or at or past
    // its 64-tile page's threshold (DATA_29BE00).
    if (!host_.cartridge) return true;
    for (uint32_t i = 0; i < 11; ++i) {
        if (host_.cartridge->Read8(0x218CD9 + i) == tile) return true;
    }
    return tile >= host_.cartridge->Read8(0x29BE00 + (tile >> 6));
}

std::string MapEditor::PanelName(const Packs::PanelContent& content) const {
    char text[96];
    switch (content.kind) {
        case Packs::PanelContent::Kind::Vanilla: {
            const uint8_t world = static_cast<uint8_t>(content.vanilla >> 12);
            for (const Randomizer::LevelEntry& entry : Randomizer::Levels(3)) {
                if (entry.id == content.vanilla) return "SMB3 " + LevelName(3, entry);
            }
            if (world == 8 && host_.cartridge) {
                uint8_t to = 0;
                uint32_t ignored = 0;
                std::string why;
                if (Packs::VanillaPanels(*host_.cartridge)(content, to, ignored, ignored, why)) {
                    std::snprintf(text, sizeof text, "the warp zone's pipe to world %u", to + 1u);
                    return text;
                }
            }
            for (uint16_t house : Randomizer::Smb3ToadHouses()) {
                if (house == content.vanilla) {
                    std::snprintf(text, sizeof text, "world %u's Toad house", world + 1u);
                    return text;
                }
            }
            // By what it loads: a Toad house (tileset $07), a spade game ($0F,
            // its intro room), else a panel the catalogue does not list (a
            // Hammer Bro's battle squares, a pipe).
            uint8_t tileset = 0xFF;
            if (host_.cartridge) {
                uint32_t ignored = 0;
                std::string why;
                Packs::VanillaPanels(*host_.cartridge)(content, tileset, ignored, ignored, why);
            }
            const char* kind = tileset == 0x07 ? "Toad house" : tileset == 0x0F ? "spade game" : "panel";
            std::snprintf(text, sizeof text, "world %u's %s at row %u, column %u", world + 1u, kind,
                          (content.vanilla >> 8) & 0x0Fu, content.vanilla & 0xFFu);
            if (tileset != 0x07 && tileset != 0x0F && tileset != 0xFF) {
                std::snprintf(text + std::strlen(text), sizeof text - std::strlen(text), " (tileset $%02X)", tileset);
            }
            return text;
        }
        case Packs::PanelContent::Kind::PackLevel: return "the pack's level \"" + content.level + "\"";
        case Packs::PanelContent::Kind::OtherGame: {
            const uint8_t game = static_cast<uint8_t>(content.game);
            for (const Randomizer::LevelEntry& entry : Randomizer::Levels(game)) {
                if (entry.world == content.world && entry.level == content.levelIndex) {
                    return std::string(GameShortName(content.game)) + " " + LevelName(game, entry);
                }
            }
            return std::string(GameShortName(content.game)) + " (a level it does not have)";
        }
        case Packs::PanelContent::Kind::MapLink:
            return "the map \"" + content.level + "\"" + (content.arrive ? " at a square" : "") +
                   (content.viaPipe ? ", through a pipe level" : "");
        case Packs::PanelContent::Kind::Pipe:
            std::snprintf(text, sizeof text, "a pipe to screen %u, column %u, row %u", content.to.screen, content.to.column,
                          content.to.row);
            return text;
        case Packs::PanelContent::Kind::RandomizerSlot: return "a randomizer slot";
    }
    return "?";
}

void MapEditor::DrawCanvas(int zoom) {
    Packs::Map* map = Current();
    if (!map) {
        ImGui::TextDisabled("Pick a map.");
        return;
    }
    if (stale_) Rebuild();
    if (screens_[0].empty()) {
        ImGui::TextDisabled("Loading the map's graphics...");
        return;
    }
    const float available = ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize - 4.0f;
    const float scale = zoom == 0 ? std::max(1.0f, std::floor(available / static_cast<float>(screensHeight_)))
                                  : static_cast<float>(zoom);
    ImGui::BeginChild("mapscroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered()) {
        if (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f) {
            ImGui::SetScrollX(ImGui::GetScrollX() - (io.MouseWheel + io.MouseWheelH) * 64.0f * scale);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
    }
    if (pickingArrival_ && pickingArrival_->target == map_) {
        ImGui::TextColored(ImVec4(0.5f, 0.85f, 1.0f, 1.0f), "Click the square the link arrives on (Esc: cancel).");
    } else if (map->Node()) {
        ImGui::TextDisabled("The cartridge's own World %d, as it is: a node, not edited.", map->cartridgeWorld + 1);
    }
    const ImVec2 size(LevelCanvas::kScreenWidth * scale, static_cast<float>(screensHeight_) * scale);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    lastOrigin_ = origin;
    lastScale_ = scale;
    const std::vector<uint64_t>& shown = screens_[static_cast<size_t>(Frame())];
    for (size_t s = 0; s < shown.size(); ++s) {
        if (s > 0) ImGui::SameLine(0.0f, 0.0f);
        ImGui::Image(static_cast<ImTextureID>(shown[s]), size);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (screenEdges_) DrawScreenEdges(draw, origin, scale, static_cast<int>(shown.size()), screensHeight_);
    // Map pixels (x from the left edge, y from row 0) to the screen.
    auto at = [&](int x, int y) {
        return ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + static_cast<float>(y - MapCanvas::kTopY) * scale);
    };
    auto cellAt = [&](const Packs::MapCell& c) { return std::pair<int, int>(c.screen * 256 + c.column * 16, c.row * 16); };
    for (size_t i = 0; i < map->panels.size(); ++i) {
        const auto [x, y] = cellAt(map->panels[i].cell);
        const bool picked = static_cast<int>(i) == panel_;
        const bool link = map->panels[i].content.kind == Packs::PanelContent::Kind::MapLink;
        const ImU32 colour = picked ? IM_COL32(255, 230, 0, 255) : link ? IM_COL32(120, 200, 255, 220) : IM_COL32(255, 255, 255, 140);
        draw->AddRect(at(x, y), at(x + 16, y + 16), colour, 0.0f, 0, picked ? 3.0f : 1.0f);
    }
    for (const Packs::MapPanel& panel : map->panels) {
        if (panel.content.kind != Packs::PanelContent::Kind::Pipe) continue;
        const auto [x0, y0] = cellAt(panel.cell);
        const auto [x1, y1] = cellAt(panel.content.to);
        draw->AddLine(at(x0 + 8, y0 + 8), at(x1 + 8, y1 + 8), IM_COL32(120, 255, 120, 200), 2.0f);
        draw->AddCircleFilled(at(x1 + 8, y1 + 8), 3.0f * scale, IM_COL32(120, 255, 120, 220));
    }
    for (const Packs::MapLock& lock : map->locks) {
        const auto [x, y] = cellAt(lock.cell);
        draw->AddRect(at(x + 2, y + 2), at(x + 14, y + 14), IM_COL32(80, 160, 255, 255), 0.0f, 0, 2.0f);
        char label[8];
        std::snprintf(label, sizeof label, "L%u", lock.number);
        draw->AddText(at(x + 2, y + 2), IM_COL32(150, 200, 255, 255), label);
    }
    for (size_t slot = 0; slot < map->sprites.size(); ++slot) {
        const Packs::MapSprite& sprite = map->sprites[slot];
        if (sprite.id == 0) continue;
        const ImU32 colour = static_cast<int>(slot) == spriteSlot_ && tool_ == Tool::Sprites ? IM_COL32(255, 230, 0, 255)
                                                                                          : IM_COL32(255, 80, 80, 255);
        draw->AddRect(at(sprite.x, sprite.y), at(sprite.x + 16, sprite.y + 16), colour, 0.0f, 0, 2.0f);
        const char* name = sprite.id < std::size(kSpriteNames) ? kSpriteNames[sprite.id] : "?";
        draw->AddText(at(sprite.x, sprite.y + 16), IM_COL32(255, 120, 120, 255), name);
    }
    if (map->hasStart) {
        const auto [x, y] = cellAt(map->start);
        draw->AddCircle(at(x + 8, y + 8), 9.0f * scale, IM_COL32(80, 255, 80, 255), 0, 2.0f);
    }
    if (map->style.features & Packs::kFeatureWarpZone) {
        // The whistle's landing squares.
        for (const Packs::MapCell& square : WhistleSquares()) {
            const auto [x, y] = cellAt(square);
            draw->AddCircle(at(x + 8, y + 8), 9.0f * scale, IM_COL32(200, 120, 255, 255), 0, 2.0f);
            draw->AddText(at(x + 5, y + 4), IM_COL32(220, 160, 255, 255), "W");
        }
    }

    // The square under the mouse, and what a click there does.
    const int mx = static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale));
    const int my = static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale));
    const bool inside = ImGui::IsWindowHovered() && mx >= 0 && my >= 0 && mx < map->screens * 256 &&
                        my < MapCanvas::kRows * 16;
    if (inside) {
        const Packs::MapCell cell{static_cast<uint8_t>(mx / 256), static_cast<uint8_t>((mx % 256) / 16),
                                  static_cast<uint8_t>(my / 16 + MapCanvas::kTopRow)};
        const auto [cx, cy] = cellAt(cell);
        draw->AddRect(at(cx, cy), at(cx + 16, cy + 16), IM_COL32(255, 255, 255, 255));
        const size_t layoutAt = static_cast<size_t>(cell.screen) * Packs::Map::kScreenBytes +
                                static_cast<size_t>(cell.row - MapCanvas::kTopRow) * 16 + cell.column;
        const int panelHere = PanelAt(cell);
        ImGui::SetTooltip("screen %u, column %u, row %u: tile $%02X%s%s", cell.screen, cell.column, cell.row,
                          map->layout[layoutAt], panelHere >= 0 ? "\npanel: " : "",
                          panelHere >= 0 ? PanelName(map->panels[static_cast<size_t>(panelHere)].content).c_str() : "");
        if (pickingArrival_ && pickingArrival_->target == map_) {
            // A link's arrival: set on the link's own map (its undo), and back there.
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const ArrivalPick pick = *pickingArrival_;
                if (pick.map < static_cast<int>(pack_->maps.size()) &&
                    pick.panel < static_cast<int>(pack_->maps[static_cast<size_t>(pick.map)].panels.size())) {
                    Packs::Map& source = pack_->maps[static_cast<size_t>(pick.map)];
                    undo_[pick.map].push_back(source);
                    redo_[pick.map].clear();
                    Packs::PanelContent& link = source.panels[static_cast<size_t>(pick.panel)].content;
                    link.to = cell;
                    link.arrive = true;
                    dirty_ = true;
                }
                EndArrivalPick();
            }
        } else if (map->Node()) {
            // The cartridge's own world: shown, not edited.
        } else switch (tool_) {
            case Tool::Tiles:
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) brush_ = map->layout[layoutAt];
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    if (!stroke_) {
                        Change();
                        stroke_ = true;
                    }
                    if (map->layout[layoutAt] != brush_) {
                        map->layout[layoutAt] = brush_;
                        Edited();
                    }
                }
                break;
            case Tool::Panels:
                if (pickingPipeEnd_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && panel_ >= 0 &&
                    panel_ < static_cast<int>(map->panels.size())) {
                    Change();
                    map->panels[static_cast<size_t>(panel_)].content.to = cell;
                    pickingPipeEnd_ = false;
                    Edited();
                    break;
                }
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    panel_ = panelHere;
                    if (panel_ < 0) {
                        // A new panel: the cartridge's 1-1 until its content is picked.
                        Change();
                        Packs::MapPanel panel;
                        panel.cell = cell;
                        panel.content.vanilla = 0x0204;
                        map->panels.push_back(panel);
                        panel_ = static_cast<int>(map->panels.size()) - 1;
                        SortPanels();
                        Edited();
                    } else {
                        draggingPanel_ = true;
                    }
                }
                if (draggingPanel_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && panel_ >= 0 && panelHere < 0) {
                    Change();
                    map->panels[static_cast<size_t>(panel_)].cell = cell;
                    SortPanels();
                    Edited();
                }
                break;
            case Tool::Sprites:
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    Change();
                    Packs::MapSprite& sprite = map->sprites[static_cast<size_t>(spriteSlot_)];
                    sprite.x = static_cast<uint16_t>(cx);
                    sprite.y = static_cast<uint8_t>(cy);
                    if (sprite.id == 0) sprite.id = 0x03; // a Hammer Bro until picked
                    Edited();
                }
                break;
            case Tool::Start:
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    Change();
                    map->start = cell;
                    map->hasStart = true;
                    Edited();
                }
                break;
            case Tool::Locks:
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && lock_ >= 0 && lock_ < static_cast<int>(map->locks.size())) {
                    Change();
                    map->locks[static_cast<size_t>(lock_)].cell = cell;
                    Edited();
                }
                break;
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        stroke_ = false;
        draggingPanel_ = false;
    }
    ImGui::EndChild();
}

bool MapEditor::SquareOnScreen(const Packs::MapCell& cell, ImVec2& centre) const {
    if (lastScale_ <= 0.0f) return false;
    centre = ImVec2(lastOrigin_.x + static_cast<float>(cell.screen * 256 + cell.column * 16 + 8) * lastScale_,
                    lastOrigin_.y + static_cast<float>((cell.row - MapCanvas::kTopRow) * 16 + 8) * lastScale_);
    return true;
}

void MapEditor::DrawInspector() {
    // A cartridge world picked as a pipe's destination last frame, added
    // before anything here holds a map: adding one moves the pack's maps.
    AddPendingNode();
    Packs::Map* map = Current();
    if (!map) return;
    if (stale_) Rebuild();
    ImGui::Text("Map: %s", map->name.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_[map_].empty());
    if (ImGui::SmallButton("Undo")) Undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_[map_].empty());
    if (ImGui::SmallButton("Redo")) Redo();
    ImGui::EndDisabled();
    if (map->Node()) {
        ImGui::Separator();
        ImGui::TextWrapped("A node: the cartridge's own World %d, as it is -- nothing of it is laid out. It takes its "
                           "place in the campaign like any map, and links lead to it (at its start, or at any of its "
                           "squares). In Add mode, entering it is going back to the cartridge's own game.",
                           map->cartridgeWorld + 1);
        std::string name = map->name;
        if (InputString("Name", name) && !name.empty() && (name == map->name || !pack_->FindMap(name))) Rename(*map, name);
        return;
    }

    static const char* const kTools[] = {"Tiles", "Panels", "Sprites", "Start", "Locks"};
    int tool = static_cast<int>(tool_);
    for (int i = 0; i < 5; ++i) {
        if (i > 0) ImGui::SameLine();
        ImGui::RadioButton(kTools[i], &tool, i);
    }
    tool_ = static_cast<Tool>(tool);
    ImGui::Separator();

    switch (tool_) {
        case Tool::Tiles: {
            ImGui::Text("Brush: tile $%02X%s", brush_, Enterable(brush_) ? " (a panel can stand on it)" : "");
            ImGui::TextDisabled("Left: paint. Right on the map: pick its tile up.");
            if (const uint64_t tiles = tiles_[static_cast<size_t>(Frame())]) {
                const ImVec2 corner = ImGui::GetCursorScreenPos();
                const float s = 1.25f;
                ImGui::Image(static_cast<ImTextureID>(tiles), ImVec2(256 * s, 256 * s));
                if (ImGui::IsItemHovered()) {
                    const int tx = static_cast<int>((ImGui::GetIO().MousePos.x - corner.x) / (16 * s));
                    const int ty = static_cast<int>((ImGui::GetIO().MousePos.y - corner.y) / (16 * s));
                    const uint8_t tile = static_cast<uint8_t>(std::clamp(ty, 0, 15) * 16 + std::clamp(tx, 0, 15));
                    ImGui::SetTooltip("tile $%02X", tile);
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) brush_ = tile;
                }
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const ImVec2 a(corner.x + (brush_ % 16) * 16 * s, corner.y + (brush_ / 16) * 16 * s);
                draw->AddRect(a, ImVec2(a.x + 16 * s, a.y + 16 * s), IM_COL32(255, 230, 0, 255), 0.0f, 0, 2.0f);
            }
            break;
        }
        case Tool::Panels: DrawPanelInspector(*map); break;
        case Tool::Sprites: DrawSpriteInspector(*map); break;
        case Tool::Start:
            if (map->hasStart) {
                ImGui::Text("Start: screen %u, column %u, row %u", map->start.screen, map->start.column, map->start.row);
            } else {
                ImGui::TextDisabled(map->style.features & Packs::kFeatureWarpZone
                                        ? "No start (the warp zone's way): the whistle drops the player\non the squares marked W."
                                        : "No start (the warp zone's way).");
            }
            ImGui::TextDisabled("Click the map to put the start there.");
            break;
        case Tool::Locks: DrawLockInspector(*map); break;
    }
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Map", ImGuiTreeNodeFlags_DefaultOpen)) {
        std::string name = map->name;
        if (InputString("Name", name) && !name.empty() && (name == map->name || !pack_->FindMap(name))) Rename(*map, name);
        std::string label = map->label;
        if (InputString("World digit", label, 1)) {
            Change();
            map->label = label;
            Edited();
        }
        ImGui::TextDisabled("Shown on the status bar; empty: its world's number.");
        ImGui::Text("Screens: %u of %d", map->screens, Packs::Map::kMaxScreens);
        ImGui::SameLine();
        ImGui::BeginDisabled(map->screens >= Packs::Map::kMaxScreens);
        if (ImGui::SmallButton("Add one")) {
            Change();
            map->layout.resize(map->layout.size() + Packs::Map::kScreenBytes, map->bottomTile);
            ++map->screens;
            map->cameraCap = static_cast<uint8_t>(map->screens << 4); // the camera's right limit: a column count
            Edited();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(map->screens <= 1);
        if (ImGui::SmallButton("Remove the last")) {
            Change();
            --map->screens;
            map->cameraCap = static_cast<uint8_t>(map->screens << 4);
            map->layout.resize(static_cast<size_t>(map->screens) * Packs::Map::kScreenBytes);
            std::erase_if(map->panels, [&](const Packs::MapPanel& p) { return p.cell.screen >= map->screens; });
            for (Packs::MapSprite& sprite : map->sprites) {
                if (sprite.x >= map->screens * 256) sprite = {};
            }
            panel_ = -1;
            Edited();
        }
        ImGui::EndDisabled();
        ImGui::Text("Fill below the map: tile $%02X", map->bottomTile);
        ImGui::SameLine();
        if (ImGui::SmallButton("Use the brush")) {
            Change();
            map->bottomTile = brush_;
            Edited();
        }
        int music = map->music, back = map->returnMusic;
        if (ImGui::Combo("Music", &music, kMusicNames, static_cast<int>(std::size(kMusicNames)))) {
            Change();
            map->music = static_cast<uint8_t>(music);
            Edited();
        }
        if (ImGui::Combo("Music after a level", &back, kMusicNames, static_cast<int>(std::size(kMusicNames)))) {
            Change();
            map->returnMusic = static_cast<uint8_t>(back);
            Edited();
        }
        // E4: what plays in place of the map's song (and its after-a-level
        // song: the same music).
        ImGui::SeparatorText("The map's music, replaced");
        ImGui::PushID("musicChoice");
        Packs::MusicChoice choice = map->musicChoice;
        host_.music.pack = pack_;
        if (DrawMusicPicker(choice, host_.music, false)) {
            Change();
            map->musicChoice = choice;
            Edited();
        }
        ImGui::PopID();
    }
    if (ImGui::CollapsingHeader("Style", ImGuiTreeNodeFlags_DefaultOpen)) DrawStyleInspector(*map);
    if (ImGui::CollapsingHeader("Meters and warnings", ImGuiTreeNodeFlags_DefaultOpen)) DrawWarnings(*map);
}

void MapEditor::DrawPanelInspector(Packs::Map& map) {
    ImGui::TextDisabled("Click a panel to pick it, an empty square to add one; drag\nto move it; Delete removes it.");
    ImGui::Text("Panels: %zu", map.panels.size());
    if (panel_ < 0 || panel_ >= static_cast<int>(map.panels.size())) return;
    Packs::MapPanel& panel = map.panels[static_cast<size_t>(panel_)];
    ImGui::Text("Screen %u, column %u, row %u", panel.cell.screen, panel.cell.column, panel.cell.row);
    ImGui::Text("Opens: %s", PanelName(panel.content).c_str());

    // What a panel may open. A pack's maps take its own levels; the
    // randomizer's maps take randomizer slots instead (§9a). "A pipe to
    // another world" is both a link to a map (the pack's, or a cartridge
    // world as a node) and the warp zone's own pipes, which go by the rule
    // the cartridge's warp zone has.
    using Kind = Packs::PanelContent::Kind;
    enum class Opens { Smb3, PackLevel, Slot, OtherGame, World, Square };
    struct KindOption {
        const char* label;
        Opens opens;
    };
    std::vector<KindOption> kinds = {{"An SMB3 level, Toad house or game", Opens::Smb3}};
    kinds.push_back(host_.randomizerMaps ? KindOption{"A randomizer slot", Opens::Slot}
                                         : KindOption{"A level of the pack's", Opens::PackLevel});
    kinds.insert(kinds.end(), {{"A level from another game", Opens::OtherGame},
                               {"A pipe to another world", Opens::World},
                               {"A pipe to a square on this map", Opens::Square}});
    const bool warpPipe = panel.content.kind == Kind::Vanilla && (panel.content.vanilla >> 12) == 8;
    Opens opens = Opens::Smb3;
    switch (panel.content.kind) {
        case Kind::Vanilla: opens = warpPipe ? Opens::World : Opens::Smb3; break;
        case Kind::PackLevel: opens = Opens::PackLevel; break;
        case Kind::RandomizerSlot: opens = Opens::Slot; break;
        case Kind::OtherGame: opens = Opens::OtherGame; break;
        case Kind::MapLink: opens = Opens::World; break;
        case Kind::Pipe: opens = Opens::Square; break;
    }
    const char* shown = "?";
    for (const KindOption& option : kinds) {
        if (option.opens == opens) shown = option.label;
    }
    // The warp zone's own pipes, one a world (the cartridge's World 9).
    auto warpPipes = [&]() {
        std::array<std::optional<uint16_t>, 8> byWorld{};
        const Packs::Map* zone = CartridgeWarpZone();
        if (!zone || !host_.cartridge) return byWorld;
        for (const Packs::MapPanel& p : zone->panels) {
            uint8_t to = 0;
            uint32_t ignored = 0;
            std::string why;
            if (Packs::VanillaPanels(*host_.cartridge)(p.content, to, ignored, ignored, why) && to < 8 && !byWorld[to]) {
                byWorld[to] = p.content.vanilla;
            }
        }
        return byWorld;
    };
    std::optional<Opens> picked;
    if (ImGui::BeginCombo("Opens", shown)) {
        for (const KindOption& option : kinds) {
            if (ImGui::Selectable(option.label, option.opens == opens)) picked = option.opens;
        }
        ImGui::EndCombo();
    }
    if (picked && *picked != opens) {
        Change();
        Packs::PanelContent content;
        switch (*picked) {
            case Opens::Smb3: content.vanilla = 0x0204; break;
            case Opens::Slot: content.kind = Kind::RandomizerSlot; break;
            case Opens::PackLevel:
                content.kind = Kind::PackLevel;
                for (const Packs::Level& level : pack_->levels) {
                    if (level.game == Packs::Game::Smb3) {
                        content.level = level.name;
                        break;
                    }
                }
                break;
            case Opens::OtherGame:
                content.kind = Kind::OtherGame;
                content.game = Packs::Game::Smb1;
                break;
            case Opens::World: {
                // Another of the pack's maps if there is one, else the warp
                // zone's own pipe to world 1.
                for (const Packs::Map& other : pack_->maps) {
                    if (other.name != map.name) {
                        content.kind = Kind::MapLink;
                        content.level = other.name;
                        break;
                    }
                }
                if (content.kind != Kind::MapLink) {
                    if (const auto pipe = warpPipes()[0]) content.vanilla = *pipe;
                }
                break;
            }
            case Opens::Square:
                content.kind = Kind::Pipe;
                content.to = panel.cell; // until its other end is picked
                pickingPipeEnd_ = true;
                break;
        }
        panel.content = content;
        Edited();
    }
    if (opens == Opens::World && !picked) {
        // Where it goes: the pack's maps, the cartridge's worlds (as nodes,
        // added to the pack when picked), or the warp zone's own rule.
        std::string current = panel.content.kind == Kind::MapLink ? panel.content.level : PanelName(panel.content);
        if (panel.content.kind == Kind::Vanilla && host_.cartridge) {
            uint8_t to = 0;
            uint32_t ignored = 0;
            std::string why;
            if (Packs::VanillaPanels(*host_.cartridge)(panel.content, to, ignored, ignored, why)) {
                current = "World " + std::to_string(to + 1) + ", by the warp zone's rule";
            }
        }
        if (ImGui::BeginCombo("Goes to", current.c_str())) {
            ImGui::SeparatorText("The pack's maps");
            for (const Packs::Map& other : pack_->maps) {
                if (&other == &map) continue;
                if (ImGui::Selectable(other.name.c_str(), panel.content.kind == Kind::MapLink && panel.content.level == other.name)) {
                    Change();
                    const bool wasLink = panel.content.kind == Kind::MapLink;
                    const bool viaPipe = wasLink && panel.content.viaPipe;
                    panel.content = {};
                    panel.content.kind = Kind::MapLink;
                    panel.content.level = other.name;
                    panel.content.viaPipe = viaPipe;
                    Edited();
                }
            }
            ImGui::SeparatorText("The cartridge's worlds");
            for (uint8_t world = 0; world < 8; ++world) {
                const Packs::Map* node = nullptr;
                for (const Packs::Map& other : pack_->maps) {
                    if (other.Node() && other.cartridgeWorld == world) node = &other;
                }
                char label[64];
                if (node) {
                    std::snprintf(label, sizeof label, "World %u (as \"%s\")", world + 1u, node->name.c_str());
                } else {
                    std::snprintf(label, sizeof label, "World %u (adds it to the pack)", world + 1u);
                }
                ImGui::PushID(world);
                if (ImGui::Selectable(label, node && panel.content.kind == Kind::MapLink && panel.content.level == node->name)) {
                    if (node) {
                        Change();
                        const bool viaPipe = panel.content.kind == Kind::MapLink && panel.content.viaPipe;
                        panel.content = {};
                        panel.content.kind = Kind::MapLink;
                        panel.content.level = node->name;
                        panel.content.viaPipe = viaPipe;
                        Edited();
                    } else {
                        pendingNode_ = PendingNode{map_, panel_, world};
                    }
                }
                ImGui::PopID();
            }
            ImGui::SeparatorText("As the warp zone's own pipes go");
            const auto pipes = warpPipes();
            for (uint8_t world = 0; world < 8; ++world) {
                if (!pipes[world]) continue;
                char label[48];
                std::snprintf(label, sizeof label, "World %u, by the warp zone's rule", world + 1u);
                ImGui::PushID(100 + world);
                if (ImGui::Selectable(label, panel.content.kind == Kind::Vanilla && panel.content.vanilla == *pipes[world])) {
                    Change();
                    panel.content = {};
                    panel.content.vanilla = *pipes[world];
                    Edited();
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (panel.content.kind == Kind::Vanilla) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled(pack_->mapMode == Packs::MapMode::Add
                                    ? "The warp zone's rule, in Add mode: the cartridge's own world."
                                    : "The warp zone's rule, in Replace mode: the first of the pack's maps that loads into that "
                                      "world (its \"Looks like\"); with none, nothing.");
            ImGui::PopTextWrapPos();
        } else {
            int arrive = panel.content.arrive ? 1 : 0;
            ImGui::Text("Comes out at:");
            ImGui::SameLine();
            bool changed = ImGui::RadioButton("its start", &arrive, 0);
            ImGui::SameLine();
            changed = ImGui::RadioButton("a square", &arrive, 1) || changed;
            if (changed) {
                Change();
                panel.content.arrive = arrive == 1;
                Edited();
            }
            if (panel.content.arrive) {
                ImGui::Text("  screen %u, column %u, row %u", panel.content.to.screen, panel.content.to.column, panel.content.to.row);
                ImGui::SameLine();
                if (ImGui::SmallButton(("Pick it on \"" + panel.content.level + "\"").c_str())) PickArrival();
            }
            int via = panel.content.viaPipe ? 1 : 0;
            ImGui::Text("On the way:");
            ImGui::SameLine();
            changed = ImGui::RadioButton("straight there", &via, 0);
            ImGui::SameLine();
            changed = ImGui::RadioButton("a pipe level", &via, 1) || changed;
            if (changed) {
                Change();
                panel.content.viaPipe = via == 1;
                Edited();
            }
            ImGui::TextDisabled(panel.content.viaPipe ? "One of SMB3's pipe levels plays first, as a pipe on a map does."
                                                      : "At once, as the warp zone's pipes go.");
        }
    }
    // (A kind just picked shows its own controls from the next frame; the
    // map links have theirs above, so MapLink has no case here.)
    switch (picked ? Kind::MapLink : panel.content.kind) {
        case Packs::PanelContent::Kind::Vanilla: {
            if (warpPipe) break; // (above: a pipe to another world)
            // Every level, house and game of the cartridge's eight worlds.
            if (ImGui::BeginCombo("Panel", PanelName(panel.content).c_str())) {
                for (uint8_t world = 0; world < 8 && host_.cartridge; ++world) {
                    const std::optional<Packs::Map> vanilla = Packs::Smb3VanillaMap(*host_.cartridge, world, "");
                    if (!vanilla) continue;
                    for (const Packs::MapPanel& p : vanilla->panels) {
                        const std::string name = PanelName(p.content);
                        ImGui::PushID(p.content.vanilla);
                        if (ImGui::Selectable(name.c_str(), p.content.vanilla == panel.content.vanilla)) {
                            Change();
                            panel.content = p.content;
                            Edited();
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case Packs::PanelContent::Kind::PackLevel: {
            if (ImGui::BeginCombo("Level", panel.content.level.c_str())) {
                for (const Packs::Level& level : pack_->levels) {
                    if (level.game != Packs::Game::Smb3) continue;
                    if (ImGui::Selectable(level.name.c_str(), level.name == panel.content.level)) {
                        Change();
                        panel.content.level = level.name;
                        Edited();
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case Packs::PanelContent::Kind::RandomizerSlot:
            ImGui::TextDisabled("The run deals it a level: any game's, played as a\ntrip into that game, or SMB3's own. Played here,\nit opens a stand-in level.");
            break;
        case Packs::PanelContent::Kind::OtherGame: {
            static const char* const kGames[] = {"Super Mario Bros.", "The Lost Levels", "Super Mario Bros. 2"};
            int game = static_cast<int>(panel.content.game);
            if (ImGui::Combo("Game", &game, kGames, 3)) {
                Change();
                panel.content.game = static_cast<Packs::Game>(game);
                panel.content.world = panel.content.levelIndex = 0;
                Edited();
            }
            const uint8_t g = static_cast<uint8_t>(panel.content.game);
            if (ImGui::BeginCombo("Level", PanelName(panel.content).c_str())) {
                for (const Randomizer::LevelEntry& entry : Randomizer::Levels(g)) {
                    const std::string name = LevelName(g, entry);
                    ImGui::PushID(entry.world * 16 + entry.level);
                    if (ImGui::Selectable(name.c_str(), entry.world == panel.content.world && entry.level == panel.content.levelIndex)) {
                        Change();
                        panel.content.world = entry.world;
                        panel.content.levelIndex = entry.level;
                        Edited();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::TextDisabled("Played as a trip into that game (E2 step 6).");
            break;
        }
        case Packs::PanelContent::Kind::Pipe: {
            if (ImGui::Button(pickingPipeEnd_ ? "Click its other end on the map..." : "Pick its other end on the map")) {
                pickingPipeEnd_ = !pickingPipeEnd_;
            }
            ImGui::TextDisabled("Through one of SMB3's pipe levels, one way: a pipe\nback is a pipe panel at the other end.");
            break;
        }
        default: break;
    }
    if (ImGui::Button("Remove this panel")) {
        Change();
        map.panels.erase(map.panels.begin() + panel_);
        panel_ = -1;
        Edited();
    }
}

void MapEditor::DrawStyleInspector(Packs::Map& map) {
    int preset = map.style.preset, world = map.style.levelsWorld;
    if (ImGui::Combo("Looks like", &preset, kWorldNames, 9)) {
        Change();
        map.style.preset = static_cast<uint8_t>(preset);
        Edited();
    }
    if (ImGui::Button("Take that world's features")) {
        Change();
        map.style.features = Packs::PresetFeatures(map.style.preset);
        map.style.darkScreens = Packs::PresetDarkScreens(map.style.preset);
        Edited();
    }
    const bool warp = (map.style.features & Packs::kFeatureWarpZone) != 0;
    ImGui::BeginDisabled(warp);
    if (ImGui::Combo("Levels count as", &world, kWorldNames, 8)) {
        Change();
        map.style.levelsWorld = static_cast<uint8_t>(world);
        Edited();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("Its levels' Koopa Kid, airship and king.");
    for (const Feature& feature : kFeatures) {
        bool on = (map.style.features & feature.bit) != 0;
        if (ImGui::Checkbox(feature.name, &on)) {
            Change();
            map.style.features = on ? (map.style.features | feature.bit) : (map.style.features & ~feature.bit);
            Edited();
        }
    }
    ImGui::Text("Dark screens:");
    for (int s = 0; s < map.screens; ++s) {
        ImGui::SameLine();
        bool dark = ((map.style.darkScreens >> s) & 1) != 0;
        char label[8];
        std::snprintf(label, sizeof label, "%d##dark", s + 1);
        if (ImGui::Checkbox(label, &dark)) {
            Change();
            map.style.darkScreens = static_cast<uint8_t>(dark ? (map.style.darkScreens | (1 << s)) : (map.style.darkScreens & ~(1 << s)));
            Edited();
        }
    }
}

void MapEditor::DrawSpriteInspector(Packs::Map& map) {
    ImGui::TextDisabled("Pick a slot, then click the map to put it there.");
    for (int slot = 0; slot < Packs::Map::kSpriteSlots; ++slot) {
        Packs::MapSprite& sprite = map.sprites[static_cast<size_t>(slot)];
        ImGui::PushID(slot);
        ImGui::RadioButton("##slot", &spriteSlot_, slot);
        ImGui::SameLine();
        int id = sprite.id;
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::Combo("##id", &id, kSpriteNames, static_cast<int>(std::size(kSpriteNames)))) {
            Change();
            sprite.id = static_cast<uint8_t>(id);
            Edited();
        }
        if (sprite.id >= 0x03 && sprite.id <= 0x06) {
            ImGui::SameLine();
            int prize = sprite.prize;
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::Combo("##prize", &prize, kPrizeNames, static_cast<int>(std::size(kPrizeNames)))) {
                Change();
                sprite.prize = static_cast<uint8_t>(prize);
                Edited();
            }
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("Slot 1 is the king's castle's Help, slot 2 the airship's\nonce it flies; the game puts earned sprites in from slot 3.");
}

void MapEditor::DrawLockInspector(Packs::Map& map) {
    ImGui::TextDisabled("A lock opens when the fortress whose Boom Boom has its\nnumber is beaten. Pick one, then click the map.");
    for (size_t i = 0; i < map.locks.size(); ++i) {
        Packs::MapLock& lock = map.locks[i];
        ImGui::PushID(static_cast<int>(i));
        char label[96];
        std::snprintf(label, sizeof label, "Lock %u: screen %u, column %u, row %u -> tile $%02X", lock.number, lock.cell.screen,
                      lock.cell.column, lock.cell.row, lock.tile);
        if (ImGui::Selectable(label, lock_ == static_cast<int>(i))) lock_ = static_cast<int>(i);
        ImGui::PopID();
    }
    if (lock_ >= 0 && lock_ < static_cast<int>(map.locks.size())) {
        Packs::MapLock& lock = map.locks[static_cast<size_t>(lock_)];
        int number = lock.number;
        if (ImGui::SliderInt("Number", &number, 1, 4)) {
            Change();
            lock.number = static_cast<uint8_t>(number);
            Edited();
        }
        if (ImGui::Button("Opens into the brush tile")) {
            Change();
            lock.tile = brush_;
            // Its reveal draws the tile's own picture (top-left, top-right,
            // bottom-left, bottom-right).
            if (const MapGraphics* look = Look(map)) {
                auto word = [&](uint32_t at) { return static_cast<uint16_t>(look->map16[at] | (look->map16[at + 1] << 8)); };
                const uint32_t t = brush_ * 8u;
                lock.picture = {word(t), word(t + 4), word(t + 2), word(t + 6)};
            }
            Edited();
        }
        if (ImGui::Button("Remove this lock")) {
            Change();
            map.locks.erase(map.locks.begin() + lock_);
            lock_ = -1;
            Edited();
        }
    }
    ImGui::BeginDisabled(map.locks.size() >= 4);
    if (ImGui::Button("Add a lock")) {
        Change();
        Packs::MapLock lock;
        for (uint8_t n = 1; n <= 4; ++n) {
            if (std::none_of(map.locks.begin(), map.locks.end(), [n](const Packs::MapLock& l) { return l.number == n; })) {
                lock.number = n;
                break;
            }
        }
        lock.cell = map.start;
        lock.tile = brush_;
        map.locks.push_back(lock);
        lock_ = static_cast<int>(map.locks.size()) - 1;
        Edited();
    }
    ImGui::EndDisabled();
}

void MapEditor::DrawWarnings(const Packs::Map& map) {
    int sprites = 0;
    for (const Packs::MapSprite& sprite : map.sprites) sprites += sprite.id != 0 ? 1 : 0;
    ImGui::Text("Panels: %zu of %d", map.panels.size(), kPanelRoom);
    ImGui::Text("Map sprites: %d of %d", sprites, Packs::Map::kSpriteSlots);
    std::vector<std::string> warnings;
    if (!map.hasStart) warnings.push_back("It has no start (a link or the campaign enters a map there).");
    if (static_cast<int>(map.panels.size()) > kPanelRoom) warnings.push_back("More panels than the game has room for.");
    int unenterable = 0;
    for (const Packs::MapPanel& panel : map.panels) {
        const size_t at = static_cast<size_t>(panel.cell.screen) * Packs::Map::kScreenBytes +
                          static_cast<size_t>(std::max(0, panel.cell.row - MapCanvas::kTopRow)) * 16 + panel.cell.column;
        if (at < map.layout.size() && !Enterable(map.layout[at])) ++unenterable;
    }
    if (unenterable > 0) {
        warnings.push_back(std::to_string(unenterable) + " panel(s) on tiles the player cannot enter (a Hammer Bro's"
                           " battle squares are, on purpose).");
    }
    for (const Packs::MapPanel& panel : map.panels) {
        if (panel.content.kind != Packs::PanelContent::Kind::Pipe) continue;
        if (panel.content.to == panel.cell) {
            warnings.push_back("A pipe still leads to itself: pick its other end.");
        } else if (panel.content.to.screen < map.screens && panel.content.to.row >= 2 && panel.content.to.row <= 10 &&
                   map.Tile(panel.content.to) != 0xBC) {
            warnings.push_back("A pipe's other end is not a pipe tile ($BC): the map marks where the player comes out.");
        }
    }
    for (const Packs::MapPanel& panel : map.panels) {
        if (panel.content.kind != Packs::PanelContent::Kind::MapLink || !panel.content.arrive) continue;
        const Packs::Map* target = pack_->FindMap(panel.content.level);
        if (target && panel.content.to.screen >= target->screens) {
            warnings.push_back("A link arrives off map \"" + target->name + "\": pick its square again.");
        }
    }
    if (map.style.features & Packs::kFeatureWarpZone) {
        const Packs::Map* cartridge = CartridgeWarpZone();
        for (const Packs::MapCell& square : WhistleSquares()) {
            if (cartridge && map.Tile(square) != cartridge->Tile(square)) {
                char text[160];
                std::snprintf(text, sizeof text, "The whistle drops the player on screen 0, column %u, row %u: its tile is "
                              "not the warp zone's ($%02X there).", square.column, square.row, cartridge->Tile(square));
                warnings.push_back(text);
            }
        }
    }
    for (size_t i = 0; i < map.locks.size(); ++i) {
        for (size_t j = i + 1; j < map.locks.size(); ++j) {
            if (map.locks[i].number == map.locks[j].number) warnings.push_back("Two locks share a number.");
        }
        if (map.locks[i].cell.row > 9) warnings.push_back("A lock on row 10 cannot be opened.");
    }
    // The map tile animation (Packs/MapTiles.h), as Rebuild classified this map.
    auto tileList = [](const std::vector<uint16_t>& tiles) {
        std::string out;
        for (uint16_t t : tiles) {
            char hex[8];
            std::snprintf(hex, sizeof hex, "%s$%02X", out.empty() ? "" : ", ", t & 0xFF);
            out += hex;
        }
        return out;
    };
    if (&map == Current() && !tileReport_.wrong.empty()) {
        warnings.push_back("Tile(s) " + tileList(tileReport_.wrong) + " cannot be drawn in this map's look: its graphics differ "
                           "from the world they come from (the sky's need \"The sky's look\", and the sky's look changes others).");
    }
    if (&map == Current() && !tileReport_.stopped.empty()) {
        warnings.push_back("Tile(s) " + tileList(tileReport_.stopped) + " stop animating here: they share graphics with " +
                           tileList(tileReport_.still) + ", kept still so they are not garbled.");
    }
    for (const std::string& warning : warnings) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", warning.c_str());
    if (warnings.empty()) ImGui::TextDisabled("No problems found.");
}

} // namespace Editor
