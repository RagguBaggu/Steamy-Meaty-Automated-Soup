#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "Editor/Canvas.h"
#include "Editor/MusicPicker.h"
#include "Packs/Pack.h"
#include "Packs/Smb2Area.h"

// The SMB2 level editor (docs/EDITOR_PLAN.md, E8 step 4): one of a pack's
// SMB2 levels, a sublevel at a time.
//  - The canvas: the sublevel as the game builds it from its own bytes
//    (Editor::BuildSmb2AreaCanvas), every object outlined by the cells its
//    handler wrote, the commands tagged on their pages, the enemies marked.
//  - Editing: a click picks an entry and a drag moves it; the palette adds
//    an object, a command or an enemy where the next click is; Delete
//    removes the picked one. Positions in the stream are relative, so a
//    move takes the object out and puts it back where its row comes in the
//    stream (Smb2AreaData::InsertionIndex), and every position byte and
//    page skip is written again (Smb2AreaData::Reposition).
//  - The inspector: the picked entry (a sized object's length, a door's or
//    an exit's destination), the header's fields, the sublevel's row of the
//    area tables, its music, the level's sublevels, and the meters (256
//    bytes, 10 screens, 10 sublevels, a 256-byte enemy window).
// Undo and redo cover every change, each level its own. The pack itself is
// the caller's.
namespace Editor {

class Smb2LevelEditor {
public:
    struct Host {
        // Sublevel `sublevel` of `level` as the game builds it
        // (BuildSmb2AreaCanvas, the machine put back after).
        std::function<std::optional<Smb2AreaCanvas>(const Packs::Level& level, int sublevel, std::string& error)> build;
        // After every change: the pack is now unsaved.
        std::function<void()> edited;
        // "Play from here" from the canvas's right-click: the level (its
        // index) in its sublevel `sublevel`, on page `page` (the level's own
        // start's entrance places the player there).
        std::function<void(int level, int sublevel, int page)> playFrom;
        // The Music dropdown's (its pack is set by the caller each frame).
        MusicPickerHost* music = nullptr;
        // The palette's pictures: each object byte of `objects` as the game
        // draws it in a sublevel like `level`'s `sublevel` (its header, the
        // level's world), one per byte.
        std::function<std::vector<PalettePicture>(const Packs::Level& level, int sublevel, const std::vector<uint8_t>& objects)> pictures;
    };
    explicit Smb2LevelEditor(Host host) : host_(std::move(host)) {}
    ~Smb2LevelEditor();

    void Edit(Packs::Pack* pack, int level);
    // The canvas drawn again (the pack changed under it: a reskin saved).
    void Redraw() {
        if (Level() >= 0) Rebuild();
    }
    void Forget();
    int Level() const { return level_; }
    // The level moved to world `world` (0-based; Packs::Smb2SetWorld, its
    // doors re-encoded across worlds 5 / 6), as an edit. False (and the
    // reason shown) when it cannot be.
    bool SetWorld(uint8_t world);

    void DrawCanvas(int zoom);
    void DrawInspector();
    void HandleKeys();

    // For a script or a check, and the edits made with the mouse.
    int Sublevel() const { return sublevel_; }
    void SetSublevel(int sublevel);
    const std::optional<Packs::Smb2AreaData>& Data() const { return data_; }
    const std::optional<Smb2AreaCanvas>& Canvas() const { return canvas_; }
    enum class PickKind { None, Entry, Enemy };
    PickKind Picked() const { return pickKind_; }
    int PickedIndex() const { return pick_; } // an entry's index, or an enemy's (page << 8 | its index in the page)
    void Pick(PickKind kind, int index) { pickKind_ = kind, pick_ = index; }
    // Cells of the sublevel's grid: horizontal, columns across the screens
    // and rows 0-14; vertical, columns 0-15 and rows down the screens (15 a
    // screen). An enemy's rows are 16 a page in a vertical sublevel.
    bool MovePicked(int column, int row);
    bool DeletePicked();
    bool AddObject(uint8_t object, int column, int row);
    bool AddCommand(uint8_t command, int column, int row); // $F0, $F1, $F5, $F6: on the page at the cell
    bool AddEnemy(uint8_t id, int column, int row);
    bool SetPickedSize(int size);                   // a sized object's low nibble (length - 1)
    bool SetPickedParameter(uint8_t value);         // a ground-set or ground-type command's byte
    // A door's or an exit's destination: level ID, sublevel, page.
    bool SetPickedDestination(uint8_t level, uint8_t sublevel, uint8_t page);
    bool SetHeaderField(size_t field, int value);
    bool SetRowField(size_t field, int value);
    bool AddSublevel();
    bool RemoveSublevel();
    void Undo();
    void Redo();

    struct Box {
        int x = 0, y = 0, w = 16, h = 16;
        bool tag = false; // nothing drawn for it: a tag at its place
    };
    Box EntryBox(size_t index) const;
    Box EnemyBox(int page, const Packs::Smb2Enemy& enemy) const;
    bool Vertical() const { return data_ && !data_->Horizontal(); }
    int MaxColumns() const { return Vertical() ? 16 : kMaxScreens * 16; }
    int MaxRows() const { return Vertical() ? kMaxScreens * Packs::kSmb2PageRows : Packs::kSmb2PageRows; }
    // The level ID a link to this level names: the host it plays as.
    uint8_t HostId() const;

    static constexpr int kMaxScreens = 10;   // the header's nibble is screens - 1, and DATA_11AAF0 has 10 buffers a sublevel
    static constexpr int kMaxSublevels = 10; // a level's ten rows of the area tables
    static constexpr size_t kMaxBytes = 256; // an 8-bit index

    // The header's fields (CODE_12F55F and the codec's notes).
    struct HeaderField {
        const char* name;
        int byte, shift, bits;
        const char* note;
        int Get(const std::array<uint8_t, 4>& h) const { return (h[static_cast<size_t>(byte)] >> shift) & ((1 << bits) - 1); }
        void Set(std::array<uint8_t, 4>& h, int v) const {
            const int mask = ((1 << bits) - 1) << shift;
            h[static_cast<size_t>(byte)] = static_cast<uint8_t>((h[static_cast<size_t>(byte)] & ~mask) | ((v << shift) & mask));
        }
    };
    static const std::vector<HeaderField>& HeaderFields();

private:
    Packs::Level* Current();
    void Rebuild();
    void Change();
    // After an edit to data_: positions written again, the bytes back in the
    // level, drawn again. False (and the edit undone) when it cannot be
    // written: past 256 bytes, or an order the stream cannot hold.
    bool Commit(bool keepPick);
    // The cell an entry is at, and back.
    int EntryColumn(const Packs::Smb2Entry& e) const;
    int EntryRow(const Packs::Smb2Entry& e) const;
    int AtOf(int column, int row) const;
    void EnsurePages(int pages);
    void DrawPickedFields();
    void DrawPalette();
    void DrawDestination(const Packs::Smb2Entry& e, size_t first);

    Host host_;
    Packs::Pack* pack_ = nullptr;
    int level_ = -1;
    int sublevel_ = 0;
    PickKind pickKind_ = PickKind::None;
    int pick_ = -1;
    std::optional<Packs::Smb2AreaData> data_;
    std::optional<Smb2AreaCanvas> canvas_;
    std::vector<uint64_t> screens_;
    std::string note_;
    std::string worldNote_; // why the world did not change
    int playFromPage_ = 0;  // the right-click's page, for its menu
    // The palette's object pictures (host's pictures), by object byte, for
    // the sublevel they were drawn for (its header, the world), and textures.
    std::string paletteKey_;
    std::map<uint8_t, uint64_t> paletteTextures_;
    std::map<uint8_t, ImVec2> paletteSizes_;
    bool stale_ = true;
    std::map<int, std::vector<Packs::Level>> undo_, redo_;
    bool dragging_ = false;
    ImVec2 dragFrom_{0, 0};
    // The palette's choice waiting for its click: an object byte, a command
    // ($Fx) or an enemy.
    std::optional<uint8_t> placingObject_, placingCommand_, placingEnemy_;
    std::string placingName_;
    std::string error_; // the last edit that could not be made
};

} // namespace Editor
