#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "Editor/Canvas.h"
#include "Packs/Pack.h"
#include "Packs/Smb3Area.h"

// The SMB3 level editor (docs/EDITOR_PLAN.md, E7): one of a pack's SMB3
// levels, an area at a time. Step 3, the canvas: the area as the game builds
// it from its own bytes (Editor::BuildSmb3AreaCanvas), every object outlined
// by the cells its handler wrote, the sprites marked, each named
// (Packs/Smb3Catalog.h) when the mouse is over it. A click picks an entry --
// the picked object's own cells shaded -- and the inspector beside it shows
// the area's header, the picked entry and every entry in a list. Editing
// comes with step 4.
namespace Editor {

class Smb3LevelEditor {
public:
    struct Host {
        // `area` in `tileset` as the game builds it (BuildSmb3AreaCanvas, the
        // machine put back after): nothing, with `error`, when it does not load.
        std::function<std::optional<Smb3AreaCanvas>(const Packs::Smb3Area& area, uint8_t tileset, std::string& error)> build;
        // "Play from here" from the canvas's right-click on the area the
        // level starts in: the level (its index) from canvas pixel (x, y),
        // the bottom of the square clicked.
        std::function<void(int level, int x, int y)> playFrom;
        // Drawn over the canvas after the entries' marks (the tests' results):
        // canvas pixel (0, 0) at `origin`, `scale` screen pixels to one, the
        // shown area's index in the level.
        std::function<void(ImDrawList* draw, ImVec2 origin, float scale, int area)> overlay;
    };
    explicit Smb3LevelEditor(Host host) : host_(std::move(host)) {}
    ~Smb3LevelEditor();

    // The pack and its level (an index in Pack::levels; -1: none). A level
    // saved before E7 step 1 is trimmed to its streams' ends here.
    void Edit(Packs::Pack* pack, int level);
    void Forget() { Edit(nullptr, -1); }
    int Level() const { return level_; }

    void DrawCanvas(int zoom);
    void DrawInspector();

    // For a script or a check: the area shown, its decoded entries, its
    // canvas, and what is picked.
    int Area() const { return area_; }
    void SetArea(int area);
    const std::optional<Packs::Smb3AreaData>& Data() const { return data_; }
    const std::optional<Smb3AreaCanvas>& Canvas() const { return canvas_; }
    enum class PickKind { None, Object, Sprite };
    PickKind Picked() const { return pickKind_; }
    int PickedIndex() const { return pick_; }
    void Pick(PickKind kind, int index) { pickKind_ = kind, pick_ = index; }
    // The tileset area `area` of the level is entered in: the level's own
    // for its first, the one a linking area's header names for a second.
    uint8_t TilesetOf(int area) const;

    // Where an entry is marked, in canvas pixels.
    struct Box {
        int x = 0, y = 0, w = 16, h = 16;
        bool tag = false; // nothing drawn for it (a screen exit, an object that sets something else): a tag at its place
    };
    Box ObjectBox(size_t index) const;
    static Box SpriteBox(const Packs::Smb3Sprite& sprite);

private:
    Packs::Level* Current();
    void Rebuild();

    Host host_;
    Packs::Pack* pack_ = nullptr;
    int level_ = -1;
    int area_ = 0;
    PickKind pickKind_ = PickKind::None;
    int pick_ = -1;
    std::optional<Packs::Smb3AreaData> data_;
    std::optional<Smb3AreaCanvas> canvas_;
    std::vector<uint64_t> screens_;
    std::string note_;
    bool stale_ = true;
    int playFromX_ = 0, playFromY_ = 0;
};

} // namespace Editor
