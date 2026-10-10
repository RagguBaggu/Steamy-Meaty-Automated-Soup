#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "Editor/Canvas.h"
#include "Packs/Pack.h"
#include "Packs/Smb3Area.h"
#include "Packs/Smb3Catalog.h"

// The SMB3 level editor (docs/EDITOR_PLAN.md, E7): one of a pack's SMB3
// levels, an area at a time.
//  - The canvas (step 3): the area as the game builds it from its own bytes
//    (Editor::BuildSmb3AreaCanvas), every object outlined by the cells its
//    handler wrote, the sprites marked, each named (Packs/Smb3Catalog.h).
//  - Editing (step 4): a click picks an entry and a drag moves it; the
//    palette -- every object of the area's tileset and every sprite, the
//    objects pictured by the game's own loader -- adds one where the next
//    click is; Delete removes the picked one. The inspector edits the picked
//    entry (its size and extra bytes, an exit's destination), the header's
//    fields, the level's areas and their link, a Toad house's chest, and
//    shows the meters (48 sprites, 15 screens). Objects keep their stream
//    order (later ones draw over earlier ones; a new one goes last); a sprite
//    added or moved goes in at its screen's place in the list, as the
//    spawner needs (the others keep theirs: PlaceSprite).
// Undo and redo cover every change, each level its own. The pack itself
// (opening, saving) is the caller's.
namespace Editor {

// A palette picture: `w` x `h` pixels, row-major; empty when the object
// draws nothing alone.
struct Smb3Picture {
    std::vector<uint32_t> rgba;
    int w = 0, h = 0;
};

class Smb3LevelEditor {
public:
    struct Host {
        // `area` in `tileset` as the game builds it (BuildSmb3AreaCanvas, the
        // machine put back after): nothing, with `error`, when it does not load.
        std::function<std::optional<Smb3AreaCanvas>(const Packs::Smb3Area& area, uint8_t tileset, std::string& error)> build;
        // The palette's pictures: each of `objects` alone after `stage`'s
        // header (LoadSmb3Layout on the stage), the cells it writes drawn; an
        // empty canvas for one that draws nothing. The machine put back after.
        std::function<std::vector<Smb3Picture>(const Smb3Stage& stage, const std::vector<Packs::Smb3Object>& objects)> pictures;
        // After every change: the pack is now unsaved.
        std::function<void()> edited;
        // "Play from here" from the canvas's right-click: the level (its
        // index), in its area `area`, from canvas pixel (x, y), the bottom of
        // the square clicked.
        std::function<void(int level, int area, int x, int y)> playFrom;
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
    // The canvas drawn again (the pack changed under it: a reskin saved).
    void Redraw() {
        if (Level() >= 0) Rebuild();
    }
    // Edit(nullptr, -1) and the undo history gone (the pack's levels moved).
    void Forget();
    int Level() const { return level_; }

    void DrawCanvas(int zoom);
    void DrawInspector();
    // Ctrl+Z / Ctrl+Y, Delete and Escape, while the editor has the keyboard.
    void HandleKeys();

    // For a script or a check, and the edits a person makes with the mouse.
    int Area() const { return area_; }
    void SetArea(int area);
    const std::optional<Packs::Smb3AreaData>& Data() const { return data_; }
    const std::optional<Smb3AreaCanvas>& Canvas() const { return canvas_; }
    enum class PickKind { None, Object, Sprite };
    PickKind Picked() const { return pickKind_; }
    int PickedIndex() const { return pick_; }
    void Pick(PickKind kind, int index) { pickKind_ = kind, pick_ = index; }
    // Cells of the area's grid (Packs::Smb3Object::CellColumn/CellRow):
    // horizontal, columns across the screens and rows 0-26; vertical,
    // columns 0-15 and rows down the screens.
    bool MovePicked(int column, int row);
    bool DeletePicked();
    bool AddObject(const Packs::Smb3Object& kind, int column, int row);
    bool AddSprite(uint8_t id, int column, int row);
    // The picked object's size nibble, and its 4th/5th bytes (k = 3, 4); its
    // length follows what the size now needs (Packs::Smb3ObjectSize).
    bool SetPickedSize(int size);
    // The picked resizable object's edge dragged to canvas pixel (x, y): its
    // size nibble moved one step for each cell the edge moved (what the
    // nibble grows, Packs::Smb3ObjectInfo::size: its right edge for a width,
    // its bottom for a height, its corner for both). False when it does not
    // change.
    bool ResizePickedTo(int x, int y);
    // The picked object's box on the canvas (x, y, w, h in pixels), as its
    // marks and handle are drawn; zeros when none is picked.
    std::array<int, 4> PickedBox() const;
    bool SetPickedByte(int k, uint8_t value);
    bool SetHeaderField(size_t field, uint8_t value);
    // A new area (its header the shown one's, no objects or sprites), shown;
    // the shown area out of the level (never the first). Links to a removed
    // area are dropped; links past it move down.
    bool AddArea();
    bool RemoveArea();
    // Where the shown area's pipes and doors lead (Smb3Area::alternate):
    // another area of the level, or -1 for its header's own pointers.
    bool LinkArea(int target);
    bool SetChest(uint32_t chest);
    void Undo();
    void Redo();
    // The tileset area `area` of the level is entered in: the level's own
    // for its first, the one a linking area's header names for a second.
    uint8_t TilesetOf(int area) const;

    // Where an entry is marked, in canvas pixels.
    struct Box {
        int x = 0, y = 0, w = 16, h = 16;
        bool tag = false; // nothing drawn for it (a screen exit, an object that sets something else): a tag at its place
    };
    Box ObjectBox(size_t index) const;
    Box SpriteBox(const Packs::Smb3Sprite& sprite) const;
    // The shown area is vertical (its header's byte 8, bit 4): its screens
    // stacked, 16 columns wide.
    bool Vertical() const { return data_ && data_->Vertical(); }
    // How far an entry may go, in cells: 15 screens of 16 columns by 27 rows,
    // or 16 columns by 16 screens of 15 rows (DATA_21823C).
    int MaxColumns() const { return Vertical() ? 16 : kMaxScreens * 16; }
    int MaxRows() const { return Vertical() ? kMaxVerticalScreens * Smb3Layout::kVerticalScreenRows : Smb3Layout::kRows; }

    static constexpr size_t kMaxSprites = 48;        // $1B10's spawned flags (CODE_29A162)
    static constexpr int kMaxScreens = 15;           // DATA_218200's screens
    static constexpr int kMaxVerticalScreens = 16;   // DATA_21823C's

private:
    Packs::Level* Current();
    void Rebuild();
    void Change();                // before an edit: the undo point
    void Commit(bool keepPick);   // after one: the area's bytes written, drawn again
    // The sprite at `index` moved to its screen's place in the list; its new index.
    int PlaceSprite(size_t index);
    void DrawPalette(uint8_t tileset);
    void DrawPickedFields(uint8_t tileset);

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
    std::map<int, std::vector<Packs::Level>> undo_, redo_; // by level
    // A drag under way, and the palette's entry waiting for its click.
    bool dragging_ = false;
    bool resizing_ = false; // a drag of the picked object's size handle
    ImVec2 dragFrom_{0, 0};
    std::optional<Packs::Smb3Object> placingObject_;
    std::optional<uint8_t> placingSprite_;
    std::string placingName_;
    // The palette's pictures, for the tileset they were drawn in.
    int paletteTileset_ = -1;
    std::vector<Packs::Smb3ObjectKind> palette_;
    std::vector<uint64_t> paletteTextures_;
    std::vector<ImVec2> paletteSizes_;
};

} // namespace Editor
