#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Editor/Canvas.h"
#include "Games/Common/LevelSource.h"
#include "Packs/ExGfx.h"
#include "Packs/Pack.h"
#include "Packs/ReskinDraft.h"

// The remap view (docs/EDITOR_PLAN.md, E6 step 4): a level's background as
// the game loads it, beside an ExGFX file, and a reskin made by putting the
// file's tiles over the level's, setting its palette rows and its Map16.
//  - The level's side is what its own load put in VRAM and CGRAM, traced to
//    the ROM bytes behind it (Editor::GfxSources), so a change lands where
//    the game reads -- an animated tile's every frame.
//  - The change is a Packs::ReskinDraft: only the bytes that differ, saved
//    into the pack as a Packs::Reskin and given to the level's areas
//    (Pack::areaReskins for the cartridge's, SmbArea/Smb3Area::reskin for a
//    pack level's), as music is.
//  - The preview is the game loading the level with the draft as its
//    reskin (the host's).
namespace Editor {

class ReskinEditor {
public:
    // What is being reskinned: a cartridge level (its play spec, and the
    // areas it reaches, keyed as Pack::areaReskins keys them) or a pack
    // level (its index in Pack::levels; its areas are its own).
    struct Target {
        Packs::Game game = Packs::Game::Smb1;
        std::string label;   // as the list shows it ("1-1", a pack level's name)
        std::string spec;    // a cartridge level's play spec ("smb1:1-1")
        int view = 0;        // the area the capture enters (an index in `areas`; 0: the start)
        int packLevel = -1;  // or a pack level
        struct Area {
            std::string label;
            uint32_t key = 0; // Pack::AreaReskin::area, or the pack level's area index
        };
        std::vector<Area> areas;
    };
    struct Host {
        // The target entered with `reskin` as its areas' reskin, and where
        // its background's bytes came from (Editor::CaptureGfxSources).
        std::function<std::optional<GfxSources>(const Target&, const Games::ReskinPatches& reskin, std::string& error)> capture;
        // And its canvas, shown as the preview.
        std::function<void(const Target&, const Games::ReskinPatches& reskin)> preview;
        // After a change to the pack.
        std::function<void()> edited;
    };
    explicit ReskinEditor(Host host) : host_(std::move(host)) {}
    ~ReskinEditor();

    // Open `target` of `pack` (the cartridge's bytes read off `rom`): its
    // areas' reskin, if they have one, as the draft. Close forgets it.
    bool Open(Packs::Pack* pack, const Target& target, const Soup::Bus& rom, std::string& error);
    void Close();
    bool IsOpen() const { return draft_.has_value(); }
    const Target& Opened() const { return target_; }
    // The window; `open` false when it is closed.
    void Draw(bool* open);

    // For a script, a check, and the window's own controls.
    bool LoadExGfx(const std::string& path, int bpp, std::string& error);
    bool LoadPalette(const std::string& path, std::string& error);
    void SetExGfx(Packs::ExGfx gfx) { ex_ = std::move(gfx), exDirty_ = true; }
    void SetPalette(const Packs::ExPalette& pal) { exPal_ = pal, exPalLoaded_ = true, exDirty_ = true; }
    // The ExGFX tiles from `exTile` (w x h, 16 to a sheet row) onto the
    // level's tiles from `tile` (BG1's numbering, 16 to a row) -- every
    // frame of an animated one, or `frame` alone. False when a tile there
    // is not the ROM's (nothing is changed then).
    bool Assign(int exTile, int tile, int w = 1, int h = 1, int frame = -1);
    // Colour matching: while on (and an ExGFX palette is loaded), Assign and
    // PageAssign put each pixel in the colour of the sheet's row (`row`: the
    // level's row, or the page's) nearest its own in the ExGFX palette's row
    // `exRow` -- the index map (Packs::NearestColourMap) as it stands now.
    void SetMatch(bool on, int row, int exRow) { match_ = on, viewRow_ = row, exViewRow_ = exRow, dirty_ = exDirty_ = true; }
    bool Matching() const { return match_ && exPalLoaded_; }
    std::array<uint8_t, 16> MatchMap() const;
    // Row `row`'s colours 1-15 from the ExGFX palette's row `exRow`.
    bool SetRow(int row, int exRow);
    bool SetColour(int row, int index, uint16_t colour);
    // A palette cycle's colour (Packs::PaletteCycles: cycle `cycle`, its row
    // and column), as the draft has it, and set.
    uint16_t CycleColour(int cycle, int row, int column) const;
    bool SetCycleColour(int cycle, int row, int column, uint16_t colour);
    // Metatile `m`'s quadrant `q` (0 top-left, 1 bottom-left, 2 top-right,
    // 3 bottom-right; SMB2's in the screen's order: 1 top-right, 2
    // bottom-left) as tilemap word `word`. SMB2's `m` is its tile, a flagged
    // tile's plus $100.
    bool SetMap16(uint16_t m, int q, uint16_t word);
    // Tiles by use: the metatiles whose Map16 words (as the draft has them)
    // draw BG tile `n`, by number; and the Map16 section shown on one.
    std::vector<uint16_t> TileUsers(int n) const;
    void ShowMetatile(int m) { map16_ = m; }
    // E9: tiles past VRAM. A page added (its number; 0 when the pack's 64
    // are taken); the ExGFX tiles from `exTile` (w x h) onto a page's tiles
    // from `tile` (the tilemap's or OAM's tile numbers, 16 to a sheet row);
    // a page's colour row `row` (0-7: CGRAM rows 0-7 for a BG page, 8-15
    // for a sprite page) from the ExGFX palette's row `exRow`, its other
    // rows the level's as they stand; metatile `m`'s quadrant `q` (Map16's
    // order, as SetMap16) drawn from BG page `page` (0: VRAM); and every OAM
    // entry of sprite ID `id` from sprite page `page` (0: VRAM).
    int AddPage(bool sprites);
    bool PageAssign(bool sprites, int page, int exTile, int tile, int w = 1, int h = 1);
    bool PageRow(bool sprites, int page, int row, int exRow);
    bool Bank(uint16_t m, int q, int page);
    int BankedPage(uint16_t m, int q) const;
    bool Skin(uint16_t id, int page);
    // What the window shows: the left sheet (0 the level's tiles, N BG page
    // N, -N sprite page N), the Map16 metatile and the sprite ID.
    void Show(int sheet, int metatile, int spriteId) { sheet_ = sheet, map16_ = metatile, skinId_ = spriteId, dirty_ = true; }
    // The level's tile `n` as the draft has it (its 32 bytes, frame `frame`).
    std::vector<uint8_t> TileBytes(int n, int frame = 0) const;
    bool TileFromRom(int n) const;
    int Frames(int n) const { return sources_ ? sources_->Frames(layer_, n) : 0; }
    // Which of the level's tiles the left sheet shows, Assign changes and
    // TileBytes / TileFromRom / Frames read: BG (BG1's tile numbers), Layer 3
    // (2bpp, BG3's) or the sprites' (OAM's, 512). The palettes follow it:
    // rows 0-7, or 8-15 for the sprites (a Layer 3 row is four colours).
    void SetLayer(GfxLayer layer) { layer_ = layer, sheet_ = 0, dirty_ = true, tiles_ = LayerTiles(); }
    GfxLayer Layer() const { return layer_; }
    // Into the pack: the reskin named `name` (the draft as it stands), given
    // to the areas ticked (all of them by default).
    bool SaveToPack(const std::string& name);
    // Take up the pack's reskin `name` (of this game) as the draft, to give
    // to this level's areas too: the levels then share it.
    bool UseReskin(const std::string& name);
    void Undo();
    void Redo();
    void Refresh(); // capture again (the draft as its reskin) and preview
    // Show area `index` of the target's (its tiles and colours, captured in
    // it). False when there is no such area or it does not load.
    bool ShowArea(int index);
    int ShownArea() const { return target_.view; }
    size_t ChangedBytes() const { return draft_ ? draft_->ChangedBytes() : 0; }
    const std::optional<Packs::ReskinDraft>& Draft() const { return draft_; }
    const std::optional<GfxSources>& Sources() const { return sources_; }
    std::string Name() const { return name_; }
    const std::string& Status() const { return status_; }

private:
    Games::ReskinPatches Patches() const;
    void Change(); // before an edit: the undo point
    void Rebuild(); // the two sheets' textures
    uint16_t RowColour(int row, int index) const; // CGRAM, as the draft would make it
    uint16_t PageColour(bool sprites, int page, int row, int index) const; // a page's, or the level's
    int LayerTiles() const;                    // how many of the layer's tiles the sheet shows
    int LayerBpp() const { return layer_ == GfxLayer::Layer3 ? 2 : 4; }
    uint16_t LayerColour(int index) const;     // the sheet row's colour `index`, for the layer
    int PaletteBase() const { return layer_ == GfxLayer::Sprites ? 8 : 0; }
    uint32_t MetatileKey(uint16_t m) const; // as Packs::BankedMetatile keys it
    std::vector<uint32_t> SheetRgba(int tiles, int wide, const std::function<std::array<uint8_t, 64>(int)>& pixels,
                                    const std::function<uint32_t(uint8_t)>& colour) const;

    Host host_;
    Packs::Pack* pack_ = nullptr;
    const Soup::Bus* rom_ = nullptr;
    Target target_;
    std::string name_;
    std::optional<Packs::ReskinDraft> draft_;
    std::vector<Packs::ReskinDraft> undo_, redo_;
    std::optional<GfxSources> sources_;
    std::vector<bool> bound_;     // per target area: given the reskin on save
    std::optional<Packs::ExGfx> ex_;
    Packs::ExPalette exPal_{};
    bool exPalLoaded_ = false;
    std::string exPath_, palPath_, status_;
    int exBpp_ = 4;
    int viewRow_ = 1, exViewRow_ = 1, frame_ = 0, tiles_ = 0;
    int pickX_ = -1, pickY_ = -1, pickW_ = 1, pickH_ = 1; // the ExGFX selection, in tiles
    bool allFrames_ = true;
    bool match_ = false;
    int rowTarget_ = 1, rowSource_ = 1;
    int map16_ = 0;
    int sheet_ = 0;  // the left sheet: 0 the level's tiles, N BG page N, -N sprite page N
    GfxLayer layer_ = GfxLayer::Bg; // which of the level's tiles (sheet_ 0)
    int skinId_ = 0;
    uint64_t levelTexture_ = 0, exTexture_ = 0;
    bool dirty_ = true, exDirty_ = true;
};

} // namespace Editor
