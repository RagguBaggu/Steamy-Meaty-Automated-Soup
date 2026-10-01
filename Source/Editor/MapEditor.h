#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>

#include "Editor/Canvas.h"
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
// every change. The pack itself (opening, saving) is the caller's.
namespace Editor {

class MapEditor {
public:
    struct Host {
        // A world's map graphics (cached by the caller; null while unavailable).
        std::function<const MapGraphics*(int world)> look;
        // The cartridge (its ROM: the cartridge's panels for the content
        // picker, and which tiles a panel can stand on).
        const Soup::Bus* cartridge = nullptr;
    };
    explicit MapEditor(Host host) : host_(std::move(host)) {}
    ~MapEditor();

    // The pack being edited and the map in it (-1: none). The pack must
    // outlive the editor's use of it.
    void Edit(Packs::Pack* pack, int map);
    int Map() const { return map_; }
    // True once anything was changed since the last MarkSaved.
    bool Dirty() const { return dirty_; }
    void MarkSaved() { dirty_ = false; }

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
    bool SquareOnScreen(const Packs::MapCell& cell, ImVec2& centre) const;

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
    void DrawPanelInspector(Packs::Map& map);
    void DrawStyleInspector(Packs::Map& map);
    void DrawSpriteInspector(Packs::Map& map);
    void DrawLockInspector(Packs::Map& map);
    void DrawWarnings(const Packs::Map& map);
    const MapGraphics* Look(const Packs::Map& map);

    Host host_;
    Packs::Pack* pack_ = nullptr;
    int map_ = -1;
    bool dirty_ = false;
    std::vector<Packs::Map> undo_, redo_;
    bool stroke_ = false;      // a drag that is one undo step
    Tool tool_ = Tool::Tiles;
    uint8_t brush_ = 0x4F;
    int panel_ = -1;           // the picked panel (an index in map.panels)
    bool draggingPanel_ = false;
    bool pickingPipeEnd_ = false; // the next click on the map is the picked pipe's other end
    int spriteSlot_ = 2;
    int lock_ = -1;
    // The drawn map and the tile picker, and what they were drawn from.
    std::vector<uint64_t> screens_;
    uint64_t tiles_ = 0;
    int screensHeight_ = 0;
    ImVec2 lastOrigin_{0, 0};
    float lastScale_ = 0.0f;
    bool stale_ = true;
    std::map<int, MapGraphics> composed_; // preset << 1 | sky look -> graphics with the preset's palette
};

} // namespace Editor
