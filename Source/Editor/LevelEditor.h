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
#include "Packs/SmbArea.h"

// The SMB1 / The Lost Levels level editor (docs/EDITOR_PLAN.md, E5 step 2):
// one of a pack's levels, an area at a time. The canvas is the area as the
// game builds it from the area's own bytes (Editor::BuildSmbAreaCanvas),
// with every object and sprite-list entry marked where the game places it
// (Packs::SmbAreaData::Place). A click picks the entry under it; dragging
// the picked one moves it; the palette adds one where the next click is;
// Delete removes it. The inspector beside it has the area's header, the
// picked entry's fields, the palette and every entry in a list. A move, an
// addition or a removal writes the area's streams again
// (Packs::SmbAreaData::Repage); an edit in place changes that entry's bytes
// alone. Undo and redo cover every change, each level its own. The pack
// itself (opening, saving) is the caller's.
namespace Editor {

class LevelEditor {
public:
    struct Host {
        // `area` as the game builds it in `world` (BuildSmbAreaCanvas, the
        // machine put back after): nothing, with `error`, when it does not
        // load.
        std::function<std::optional<LevelCanvas>(Packs::Game game, const Packs::SmbArea& area, uint8_t world, std::string& error)> build;
        // After every change: the pack is now unsaved.
        std::function<void()> edited;
        // "Play from here" (E1 step 4), from the canvas's right-click on the
        // area the level starts in: the level (its index) from canvas pixel
        // (x, y), the bottom of the square clicked.
        std::function<void(int level, int x, int y)> playFrom;
        // Drawn over the canvas after the entries' marks (the tests' results,
        // Editor/TestMarks.h): canvas pixel (0, 0) at `origin`, `scale`
        // screen pixels to one, the shown area's byte.
        std::function<void(ImDrawList* draw, ImVec2 origin, float scale, uint8_t areaByte)> overlay;
        // The palette's pictures: each of `objects` as the game draws it in
        // an area like `area` (its header, in `world`), one per entry (empty
        // for one with nothing to show: a command).
        std::function<std::vector<PalettePicture>(Packs::Game game, const Packs::SmbArea& area, uint8_t world,
                                                  const std::vector<Packs::SmbObject>& objects)>
            pictures;
    };
    explicit LevelEditor(Host host) : host_(std::move(host)) {}
    ~LevelEditor();

    // The pack being edited and the level in it (an index in Pack::levels;
    // -1: none). The pack must outlive the editor's use of it.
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

    // For a script or a check: the area shown, what is picked, and the edits
    // a person makes with the mouse.
    int Area() const { return area_; }
    void SetArea(int area);
    enum class PickKind { None, Object, Sprite };
    PickKind Picked() const { return pickKind_; }
    int PickedIndex() const { return pick_; }
    void Pick(PickKind kind, int index) { pickKind_ = kind, pick_ = index; }
    const std::optional<Packs::SmbAreaData>& Data() const { return data_; }
    bool MovePicked(int x, int row);    // to absolute metatile column `x`, metatile row `row`
    // The picked object's far edge dragged to canvas pixel (x, y): its width
    // or height (Packs::SmbObjectInfo::extent) set to reach it, as an edit.
    // False when it has no size or it does not change.
    bool ResizePickedTo(int x, int y);
    bool DeletePicked();
    bool AddObject(const Packs::SmbObject& kind, int x, int row);
    bool AddSprite(const Packs::SmbSprite& kind, int x, int row);
    // A new area of `type` (0 water, 1 ground, 2 underground, 3 castle) in
    // the level, shown: the lowest index of that type the level does not
    // define, its header the level's first of that type's (else its start's),
    // no objects or sprites. An area byte the cartridge also has keeps
    // whatever the game does by that number (SMB1's $C2 coin heaven, a maze),
    // which an index past the cartridge's would read past its tables for.
    bool AddArea(int type);
    // The shown area out of the level (never its start, area 0). A pipe or
    // vine still naming its byte then reaches the cartridge's area.
    bool RemoveArea();
    void Undo();
    void Redo();

    // Where an entry is marked, in canvas pixels (x from the area's start,
    // y from the top of the 240-pixel picture).
    struct Box {
        int x = 0, y = 0, w = 16, h = 16;
        bool tag = false; // a command with no place in the level (a row-$D/$E object, an area change): a tag along the top
    };
    static Box ObjectBox(Packs::Game game, const Packs::SmbObject& object);
    static Box SpriteBox(const Packs::SmbSprite& sprite);

private:
    Packs::Level* Current();
    uint8_t World() const; // the world the level is drawn in: its first slot's, else 1's
    void Rebuild();
    void Change();                       // before an edit: the undo point
    void Commit(bool repage, bool keepPick); // after one: the area's bytes written, the canvas redrawn
    void DrawPickedFields(Packs::Game game);
    void DrawPalette(Packs::Game game);

    Host host_;
    Packs::Pack* pack_ = nullptr;
    int level_ = -1;
    int area_ = 0;
    PickKind pickKind_ = PickKind::None;
    int pick_ = -1;
    std::optional<Packs::SmbAreaData> data_; // the shown area, decoded
    std::string note_;                       // why it is not drawn
    bool stale_ = true;
    std::vector<uint64_t> screens_;
    int height_ = 0;
    std::map<int, std::vector<Packs::Level>> undo_, redo_; // by level
    // A drag of the picked entry under way, and the palette's kind waiting
    // for the click that places it.
    bool dragging_ = false;
    bool resizing_ = false; // a drag of the picked object's edge (its handle)
    // The palette's pictures (host's pictures), for the area they were drawn
    // for (game, area byte, header, world), and their textures.
    std::string paletteKey_;
    std::vector<uint64_t> paletteTextures_;
    std::vector<ImVec2> paletteSizes_;
    ImVec2 dragFrom_{0, 0};
    std::optional<Packs::SmbObject> placingObject_;
    std::optional<Packs::SmbSprite> placingSprite_;
    std::string placingName_;
    int playFromX_ = 0, playFromY_ = 0; // the right-click's spot, for its menu
};

} // namespace Editor
