#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "Editor/Canvas.h"
#include "Editor/MusicPicker.h"
#include "Packs/MapTiles.h"
#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// The map editor (docs/EDITOR_PLAN.md, E2 step 5): one of a pack's SMB3 maps,
// edited in place. The canvas draws the map from its own data
// (Editor::RenderMap) as each edit happens, with its panels, map sprites,
// start and locks marked; a tool picks what a click does:
//   Tiles    paint the brush tile (drag to paint, right-click to pick one up);
//   Panels   pick a panel, or place one on an empty square; drag to move it;
//   Sprites  put the picked map-sprite slot where you click;
//   Start    where the player starts;
//   Locks    put the picked lock where you click.
// The inspector beside it has the map's settings (name, label, style, music,
// screens), the picked panel's content, the sprite slots and the locks, and
// meters and warnings for what the game cannot take. Undo and redo cover
// every change, each map its own. A node (the cartridge's own world, E3) is
// shown but not edited. The pack itself (opening, saving) is the caller's.
namespace Editor {

// Where a map's screens meet (each 16 columns, 256 map pixels): a line at
// every edge and each screen's number (from 0, as the panel inspector counts
// them), over a map drawn from `origin` at `scale`, `height` map pixels tall.
void DrawScreenEdges(ImDrawList* draw, ImVec2 origin, float scale, int screens, int height);

class MapEditor {
public:
    struct Host {
        // A world's map graphics (cached by the caller; null while unavailable).
        std::function<const MapGraphics*(int world)> look;
        // The cartridge (its ROM: the cartridge's panels for the content
        // picker, and which tiles a panel can stand on).
        const Soup::Bus* cartridge = nullptr;
        // Shows another of the pack's maps (the caller's list picks it, and
        // Edit follows): a link's arrival is picked on its target map.
        std::function<void(int map)> show;
        // The music pickers' resolve and preview (its pack is the editor's).
        MusicPickerHost music;
        // The randomizer's own maps (docs/EDITOR_PLAN.md §9a, internal): a
        // panel may be a randomizer slot, and never a level of the pack's.
        bool randomizerMaps = false;
    };
    explicit MapEditor(Host host) : host_(std::move(host)) {}
    ~MapEditor();

    // The pack being edited and the map in it (-1: none). The pack must
    // outlive the editor's use of it.
    void Edit(Packs::Pack* pack, int map);
    // Edit(nullptr, -1), and the undo history gone: the pack's maps were
    // moved or removed, or another pack is opened.
    void Forget();
    int Map() const { return map_; }
    // True once anything was changed since the last MarkSaved.
    bool Dirty() const { return dirty_; }
    void MarkSaved() { dirty_ = false; }
    void MarkDirty() { dirty_ = true; } // a change of the caller's (the pack's map mode)

    // The canvas (fills the current window's content region) and the
    // inspector (into the current window).
    void DrawCanvas(int zoom);
    void DrawInspector();
    // Ctrl+Z / Ctrl+Y and Delete, while the editor has the keyboard.
    void HandleKeys();

    // For a script driving the editor (SMASEditor --ui-script): the map being
    // edited, the tool and brush, and where a square was on the screen when
    // the canvas was last drawn (false: not drawn, or not on it).
    const Packs::Map* EditedMap() { return Current(); }
    void SetTool(int tool) { tool_ = static_cast<Tool>(tool); }
    void SetBrush(uint8_t tile) { brush_ = tile; }
    void SetScreenEdges(bool on) { screenEdges_ = on; } // DrawScreenEdges over the canvas
    void SelectPanel(int panel) { panel_ = panel; }
    // The picked panel made a pipe to cartridge world `world` (0-7), as its
    // "Goes to" list does: the world's node added to the pack if it has none.
    // (Queued as the list queues it: applied by the next DrawInspector.)
    void LinkPickedPanelToWorld(uint8_t world) { pendingNode_ = PendingNode{map_, panel_, world}; }
    bool SquareOnScreen(const Packs::MapCell& cell, ImVec2& centre) const;
    // The picked panel's link: pick the square it arrives on, on its target
    // map (the inspector's "Pick it on that map"). False: no link picked.
    bool PickArrival();

private:
    enum class Tool { Tiles, Panels, Sprites, Start, Locks };
    Packs::Map* Current();
    void Change();             // before an edit: the undo point
    void Edited();             // after one: redraw, dirty
    void Undo();
    void Redo();
    void Rebuild();            // the canvas and tile textures
    void SortPanels();
    int PanelAt(const Packs::MapCell& cell);
    bool Enterable(uint8_t tile) const;
    std::string PanelName(const Packs::PanelContent& content) const;
    void Rename(Packs::Map& map, const std::string& name);
    void DrawPanelInspector(Packs::Map& map);
    void DrawStyleInspector(Packs::Map& map);
    void DrawSpriteInspector(Packs::Map& map);
    void DrawLockInspector(Packs::Map& map);
    void DrawWarnings(const Packs::Map& map);
    // Where the whistle drops the player on a warp-zone map (the cartridge's
    // World9PlayerStarting tables, by the world it was blown in: screen 0),
    // and the cartridge's own warp zone, to compare a hub's squares with.
    std::vector<Packs::MapCell> WhistleSquares() const;
    const Packs::Map* CartridgeWarpZone();
    std::optional<Packs::Map> warpZone_;
    const MapGraphics* Look(const Packs::Map& map);

    Host host_;
    Packs::Pack* pack_ = nullptr;
    int map_ = -1;
    bool dirty_ = false;
    std::map<int, std::vector<Packs::Map>> undo_, redo_; // by map
    Packs::Pack* lastPack_ = nullptr; // the pack the undo history is of
    bool stroke_ = false;      // a drag that is one undo step
    Tool tool_ = Tool::Tiles;
    uint8_t brush_ = 0x4F;
    int panel_ = -1;           // the picked panel (an index in map.panels)
    bool draggingPanel_ = false;
    bool pickingPipeEnd_ = false; // the next click on the map is the picked pipe's other end
    // A link's arrival being picked on its target map: the link's map and
    // panel, and the target; then the panel to pick again on coming back.
    struct ArrivalPick {
        int map = -1, panel = -1, target = -1;
    };
    std::optional<ArrivalPick> pickingArrival_;
    int returnMap_ = -1, returnPanel_ = -1;
    void EndArrivalPick();
    // A cartridge world picked as a pipe's destination that the pack has no
    // node for yet: added (and the panel linked to it) at the start of the
    // next frame's inspector, since adding a map moves the pack's maps and
    // the rest of this frame's drawing holds a pointer into them.
    struct PendingNode {
        int map = -1, panel = -1;
        uint8_t world = 0;
    };
    std::optional<PendingNode> pendingNode_;
    void AddPendingNode();
    int spriteSlot_ = 2;
    int lock_ = -1;
    // The drawn map and the tile picker, and what they were drawn from: one
    // picture per frame of the map tile animation (Packs/MapTiles.h), shown
    // in turn for the preset's frame lengths, as the game shows them.
    std::array<std::vector<uint64_t>, 4> screens_;
    std::array<uint64_t, 4> tiles_{};
    int frames_ = 1;                 // pictures drawn (1: the graphics have no animation)
    std::array<uint8_t, 4> times_{}; // each one's length, DATA_21E8E9's (+ 1 game frames)
    int Frame() const;               // the one showing now
    void DestroyTextures();
    Packs::MapTileReport tileReport_; // its tiles kept still, stopped, or not drawable in its look
    int screensHeight_ = 0;
    ImVec2 lastOrigin_{0, 0};
    float lastScale_ = 0.0f;
    bool stale_ = true;
    bool screenEdges_ = true;
    std::map<int, MapGraphics> composed_; // preset << 1 | sky look -> graphics with the preset's palette
};

} // namespace Editor
