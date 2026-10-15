#include "Editor/Canvas.h"

#include <algorithm>
#include <array>
#include <functional>
#include <map>

#include "Core/DMA.h"
#include "Core/Input.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/SMB1/Game.h"
#include "Games/SMB2U/Game.h"
#include "Games/SMB3/Game.h"
#include "Games/SMBLL/Game.h"
#include "Packs/Graphics.h"
#include "Packs/Library.h"
#include "Packs/MapTiles.h"
#include "Packs/PlaySpec.h"
#include "Packs/Runtime.h"
#include "Packs/Smb2Area.h"
#include "Packs/Smb3Area.h"
#include "Platform/Machine.h"

namespace Editor {

namespace {

constexpr int kRingSlots = 32;      // SMB1's $0500 metatile ring: two screens of columns
constexpr int kSmbHeight = 240;     // 30 tile rows: the status bar's and the level's 13 metatile rows
constexpr int kSmbTileRows = kSmbHeight / 8;
constexpr int kMaxScreens = 48;     // the longest SMB1/SMBLL area is well short of it
constexpr int kMarginColumns = 16;  // a screen past the stream's end, for its last objects
// Where BuildSmbAreaCanvas puts an area's streams: the last free bank (Packs'
// layout clears it with the rest, Packs::ClearExpansion).
constexpr uint32_t kScratchObjectsAt = 0x7D8000;
constexpr uint32_t kScratchSpritesAt = 0x7DC000;

constexpr uint32_t kDATA_218200 = 0x218200; // a horizontal level's layout per screen
constexpr uint32_t kDATA_21CE5A = 0x21CE5A; // the Map16 tiles per tileset
constexpr uint32_t kDATA_21CE80 = 0x21CE80; // and their banks
constexpr uint32_t kDATA_21E8E9 = 0x21E8E9; // the map tile animation's frame lengths, four a world

uint32_t Rgba(uint16_t bgr555) {
    const uint32_t r = (bgr555 & 0x1F) << 3, g = ((bgr555 >> 5) & 0x1F) << 3, b = ((bgr555 >> 10) & 0x1F) << 3;
    return (r | (r >> 5)) | ((g | (g >> 5)) << 8) | ((b | (b >> 5)) << 16) | 0xFF000000u;
}

// BG1 as the level shows it: mode 1 (4bpp), its characters' base.
struct Bg1 {
    const uint8_t* vram;
    const uint8_t* cgram;
    uint32_t chrBase; // words
    uint32_t mapBase; // words
};

std::optional<Bg1> ReadBg1(Platform::Machine& machine, std::string& error) {
    const std::array<uint8_t, 14> regs = machine.ppu.DebugLayerRegisters();
    if ((regs[0] & 0x07) != 1) {
        error = "BG mode " + std::to_string(regs[0] & 0x07) + ", not the level's mode 1";
        return std::nullopt;
    }
    return Bg1{machine.ppu.DebugVRAM(), machine.ppu.DebugCGRAM(), (regs[13] & 0x0Fu) * 0x1000u,
               ((regs[1] >> 2) & 0x3Fu) * 0x400u};
}

uint32_t Color(const Bg1& bg, int index) {
    return Rgba(static_cast<uint16_t>(bg.cgram[index * 2] | (bg.cgram[index * 2 + 1] << 8)));
}

// One BG1 tilemap word's 8x8 tile at (px, py); colour 0 is transparent.
void DrawTile(LevelCanvas& canvas, const Bg1& bg, int px, int py, uint16_t word) {
    const uint32_t tile = word & 0x03FFu;
    const int palette = (word >> 10) & 7;
    const bool hflip = (word & 0x4000) != 0, vflip = (word & 0x8000) != 0;
    const uint32_t chr = ((bg.chrBase + tile * 16u) & 0x7FFFu) * 2u; // 4bpp: 16 words a character
    const int width = canvas.Width();
    for (int y = 0; y < 8; ++y) {
        const int ty = vflip ? 7 - y : y;
        const uint8_t p0 = bg.vram[(chr + ty * 2) & 0xFFFF], p1 = bg.vram[(chr + ty * 2 + 1) & 0xFFFF];
        const uint8_t p2 = bg.vram[(chr + 16 + ty * 2) & 0xFFFF], p3 = bg.vram[(chr + 16 + ty * 2 + 1) & 0xFFFF];
        for (int x = 0; x < 8; ++x) {
            const int bit = hflip ? x : 7 - x;
            const int pixel =
                ((p0 >> bit) & 1) | (((p1 >> bit) & 1) << 1) | (((p2 >> bit) & 1) << 2) | (((p3 >> bit) & 1) << 3);
            if (pixel == 0) continue; // transparent: the backdrop shows
            canvas.rgba[static_cast<size_t>(py + y) * static_cast<size_t>(width) + static_cast<size_t>(px + x)] =
                Color(bg, palette * 16 + pixel);
        }
    }
}

// A banked metatile's words (E9: a reskin's tiles past VRAM), over what VRAM
// drew: each word whose page is set, from the page's own characters (and
// colours, when it has them) on the backdrop, as the game's guest tags
// draw it. `words` are the screen's order: top-left, top-right, bottom-left,
// bottom-right.
void DrawBanked(LevelCanvas& canvas, const Bg1& bg, const Games::GfxPatchSet* reskin, uint32_t key, int px, int py,
                const std::array<uint16_t, 4>& words) {
    if (!reskin || reskin->banked.empty()) return;
    const auto it = reskin->banked.find(key);
    if (it == reskin->banked.end()) return;
    const int width = canvas.Width();
    for (size_t k = 0; k < 4; ++k) {
        const uint8_t page = it->second[k];
        if (page == 0 || page > reskin->pages.size()) continue;
        const Games::GfxPatchSet::Page& p = reskin->pages[page - 1];
        const Bg1 pageBg{p.vram.data(), p.bgColors.empty() ? bg.cgram : p.bgColors.data(), bg.chrBase, bg.mapBase};
        const int x0 = px + static_cast<int>(k & 1) * 8, y0 = py + static_cast<int>(k >> 1) * 8;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const size_t at = static_cast<size_t>(y0 + y) * static_cast<size_t>(width) + static_cast<size_t>(x0 + x);
                if (at < canvas.rgba.size()) canvas.rgba[at] = Color(bg, 0);
            }
        }
        DrawTile(canvas, pageBg, x0, y0, words[k]);
    }
}

// The test start, run until `ready` says the level is in place.
template <typename Ready>
bool EnterLevel(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                const Games::ForeignStart& start, Ready ready, const std::function<void()>& eachFrame = {}) {
    cart.StartTestLevel(gameX2, start);
    for (int f = 0; f < 2000; ++f) {
        machine.input.DebugSetState(0, 0);
        machine.input.DebugSetState(1, 0);
        if (eachFrame) eachFrame();
        cart.RunFrame();
        if (cart.ActiveGameX2() == gameX2 && ready()) return true;
    }
    return false;
}

// The area the game is in, built ahead and read: its columns, as BG1 holds
// them after each step's VBlank, to a screen past its stream's end.
template <typename GameT>
std::optional<LevelCanvas> CollectSmb(GameT& game, Platform::Machine& machine, std::string& error) {
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;
    auto word = [&](uint32_t address) {
        address &= 0x7FFF;
        return static_cast<uint16_t>(bg->vram[address * 2] | (bg->vram[address * 2 + 1] << 8));
    };

    // Build ahead, reading every column the ring holds that has not been read
    // yet: after a step's VBlank, BG1 holds what the step built.
    std::map<int, std::array<uint16_t, 2 * kSmbTileRows>> columns; // metatile column -> its two tile columns
    std::map<int, std::array<uint8_t, 13>> metatiles;              // and its 13 metatiles ($0500, as the ring holds them)
    int endColumn = -1;
    for (int step = 0; step < kMaxScreens * 16; ++step) {
        const int next = game.DebugPipelineColumn();
        const uint8_t slotNext = game.DebugPipelineRingSlot();
        for (int back = 1; back <= kRingSlots; ++back) {
            const int column = next - back;
            if (column < 0) break;
            if (columns.count(column)) continue;
            const int slot = (slotNext - back) & (kRingSlots - 1);
            std::array<uint16_t, 2 * kSmbTileRows>& tiles = columns[column];
            std::array<uint8_t, 13>& cells = metatiles[column];
            for (int row = 0; row < 13; ++row) cells[static_cast<size_t>(row)] = machine.bus.Wram()[0x0500 + ((column >> 4) & 1) * 0xD0 + (column & 15) + row * 0x10];
            for (int half = 0; half < 2; ++half) {
                const int tileColumn = slot * 2 + half; // 0-63
                for (int row = 0; row < kSmbTileRows; ++row) {
                    tiles[static_cast<size_t>(half * kSmbTileRows + row)] =
                        word(bg->mapBase + (tileColumn >= 32 ? 0x400u : 0u) + static_cast<uint32_t>(row) * 32u +
                             static_cast<uint32_t>(tileColumn & 31));
                }
            }
        }
        // The object stream's end: the byte its parser reads next is $FD
        // (ReadLevelData at Level_LevelDataPtr $FA-$FC + Level_LevelDataIndex $072C).
        const uint8_t* wram = machine.bus.Wram();
        const uint32_t pointer = wram[0x00FA] | (wram[0x00FB] << 8) | (static_cast<uint32_t>(wram[0x00FC]) << 16);
        const uint16_t index = static_cast<uint16_t>(wram[0x072C] | (wram[0x072D] << 8));
        if (endColumn < 0 && machine.bus.Read8((pointer + index) & 0xFFFFFF) == 0xFD) endColumn = next;
        if (endColumn >= 0 && next > endColumn + kMarginColumns) break; // its margin built and read
        game.DebugScrollOneMetatile();
        game.DebugRunVBlank(); // the column stripes into VRAM, as between frames
    }
    if (columns.empty()) {
        error = "no columns were built";
        return std::nullopt;
    }
    int lastColumn = columns.rbegin()->first;
    if (endColumn >= 0) lastColumn = std::min(lastColumn, endColumn + kMarginColumns - 1);

    LevelCanvas canvas;
    canvas.screens = lastColumn / 16 + 1;
    canvas.height = kSmbHeight;
    canvas.rgba.assign(static_cast<size_t>(canvas.Width()) * static_cast<size_t>(canvas.height), Color(*bg, 0));
    const Games::GfxPatchSet* reskin = game.DebugReskin().get();
    for (const auto& [column, tiles] : columns) {
        if (column > lastColumn) continue;
        for (int half = 0; half < 2; ++half) {
            for (int row = 0; row < kSmbTileRows; ++row) {
                DrawTile(canvas, *bg, column * 16 + half * 8, row * 8, tiles[static_cast<size_t>(half * kSmbTileRows + row)]);
            }
        }
        // A banked metatile's words, from its pages (metatile row r at tile rows 4 + 2r).
        const std::array<uint8_t, 13>& cells = metatiles[column];
        for (int row = 0; row < 13 && reskin; ++row) {
            const size_t top = static_cast<size_t>(4 + 2 * row);
            DrawBanked(canvas, *bg, reskin, cells[static_cast<size_t>(row)], column * 16, static_cast<int>(top) * 8,
                       {tiles[top], tiles[kSmbTileRows + top], tiles[top + 1], tiles[kSmbTileRows + top + 1]});
        }
    }
    return canvas;
}

template <typename GameT>
std::optional<LevelCanvas> BuildSmb(GameT& game, Games::SMAS::Cartridge& cart, Platform::Machine& machine,
                                    uint8_t gameX2, const Games::ForeignStart& start, std::string& error,
                                    const std::function<void()>& eachFrame = {}) {
    if (!EnterLevel(cart, machine, gameX2, start, [&] { return game.GameMode() == 0x01 && game.CurrentState() == 0x03; }, eachFrame)) {
        error = "the level did not load";
        return std::nullopt;
    }
    return CollectSmb(game, machine, error);
}

// BuildSmbAreaCanvas: the game started in its 1-1, then `area` entered as a
// pipe enters an area, its streams read from the scratch place.
template <typename GameT>
std::optional<LevelCanvas> BuildSmbArea(GameT& game, Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                        const Packs::SmbArea& area, uint8_t world, bool hard, std::string& error,
                                        const Games::ReskinPatches& reskin) {
    auto inLevel = [&] { return game.GameMode() == 0x01 && game.CurrentState() == 0x03; };
    if (!EnterLevel(cart, machine, gameX2, Games::ForeignStart{}, inLevel)) {
        error = "the game did not start";
        return std::nullopt;
    }
    if (area.objects.size() > kScratchSpritesAt - kScratchObjectsAt || area.sprites.size() > 0x4000) {
        error = "the area is too long to draw";
        return std::nullopt;
    }
    machine.bus.MapROMRegion(kScratchObjectsAt, area.objects.data(), area.objects.size());
    machine.bus.MapROMRegion(kScratchSpritesAt, area.sprites.data(), area.sprites.size());
    typename GameT::Options options;
    const uint8_t key = static_cast<uint8_t>(area.areaByte & 0x7F);
    options.levelSource = [key](const Games::SmbAreaQuery& q, Games::SmbAreaStreams& streams) {
        if ((q.area & 0x7F) == key) streams = {kScratchObjectsAt, kScratchSpritesAt};
    };
    if (reskin) options.areaReskin = [reskin](const Games::SmbAreaQuery&) { return reskin; };
    game.SetOptions(options);
    game.DebugEnterArea(area.areaByte, world, 0, 0, hard);
    bool in = false;
    for (int f = 0; f < 900 && !in; ++f) {
        machine.input.DebugSetState(0, 0);
        machine.input.DebugSetState(1, 0);
        cart.RunFrame();
        in = inLevel();
    }
    if (!in) {
        error = "the area did not load";
        return std::nullopt;
    }
    return CollectSmb(game, machine, error);
}

// Every metatile of rows [firstRow, firstRow + rows) of an SMB3 horizontal
// layout's first `canvas.screens` screens, through `tileset`'s Map16 table
// (the world maps' canvas).
void DrawSmb3Layout(LevelCanvas& canvas, const Bg1& bg, Soup::Bus& bus, uint8_t tileset, int firstRow, int rows) {
    const uint8_t* wram = bus.Wram();
    auto rom16 = [&](uint32_t address) { return static_cast<uint16_t>(bus.Read8(address) | (bus.Read8(address + 1) << 8)); };
    const uint32_t map16 = (static_cast<uint32_t>(bus.Read8(kDATA_21CE80 + tileset)) << 16) | rom16(kDATA_21CE5A + tileset * 2u);
    for (int screen = 0; screen < canvas.screens; ++screen) {
        const uint32_t base = rom16(kDATA_218200 + static_cast<uint32_t>(screen) * 2u); // in bank $7E
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < 16; ++column) {
                const uint32_t at =
                    (base + static_cast<uint32_t>(firstRow + row) * 16u + static_cast<uint32_t>(column)) & 0xFFFF;
                uint32_t metatile = wram[at];
                if (wram[(at + 0x2000) & 0xFFFF] != 0) metatile += 0x100; // the page flag ($7E4000...)
                const uint32_t tiles = map16 + metatile * 8u; // top-left, bottom-left, top-right, bottom-right
                const int px = screen * LevelCanvas::kScreenWidth + column * 16, py = row * 16;
                DrawTile(canvas, bg, px, py, rom16(tiles));
                DrawTile(canvas, bg, px, py + 8, rom16(tiles + 2));
                DrawTile(canvas, bg, px + 8, py, rom16(tiles + 4));
                DrawTile(canvas, bg, px + 8, py + 8, rom16(tiles + 6));
            }
        }
    }
}

// The layout as the loader left it in WRAM (Smb3Layout).
Smb3Layout ReadSmb3Layout(const Soup::Bus& bus) {
    const uint8_t* wram = const_cast<Soup::Bus&>(bus).Wram();
    Smb3Layout layout;
    layout.vertical = wram[0x0425] != 0; // Level_IsVerticalLevelFlag
    layout.screens = std::min((wram[0x0022] & 0x0F) + 1, layout.vertical ? 16 : 15); // Level_ScreensInLvl; DATA_218200 has 15
    layout.columns = layout.vertical ? 16 : layout.screens * 16;
    layout.rows = layout.vertical ? layout.screens * Smb3Layout::kVerticalScreenRows : Smb3Layout::kRows;
    layout.cells.resize(static_cast<size_t>(layout.columns) * static_cast<size_t>(layout.rows));
    auto rom16 = [&](uint32_t address) { return static_cast<uint32_t>(bus.Read8(address) | (bus.Read8(address + 1) << 8)); };
    for (int row = 0; row < layout.rows; ++row) {
        for (int column = 0; column < layout.columns; ++column) {
            const uint32_t at = layout.vertical ? 0x2000u + static_cast<uint32_t>(row) * 16u + static_cast<uint32_t>(column)
                                                : rom16(kDATA_218200 + static_cast<uint32_t>(column / 16) * 2u) +
                                                      static_cast<uint32_t>(row) * 16u + static_cast<uint32_t>(column % 16);
            uint16_t metatile = wram[at & 0xFFFF];
            if (wram[(at + 0x2000) & 0xFFFF] != 0) metatile = static_cast<uint16_t>(metatile + 0x100);
            layout.cells[static_cast<size_t>(row) * static_cast<size_t>(layout.columns) + static_cast<size_t>(column)] = metatile;
        }
    }
    return layout;
}

// Cells of `layout` drawn into `canvas` from its top-left, through `tileset`'s
// Map16 table with `bg`'s characters and palettes.
void DrawSmb3Cells(LevelCanvas& canvas, const Bg1& bg, const Soup::Bus& bus, uint8_t tileset, const Smb3Layout& layout, int column,
                   int row, int columns, int rows, const Games::GfxPatchSet* reskin = nullptr) {
    auto rom16 = [&](uint32_t address) { return static_cast<uint16_t>(bus.Read8(address) | (bus.Read8(address + 1) << 8)); };
    const uint32_t map16 = (static_cast<uint32_t>(bus.Read8(kDATA_21CE80 + tileset)) << 16) | rom16(kDATA_21CE5A + tileset * 2u);
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const int c = column + x, r = row + y;
            if (c < 0 || c >= layout.Columns() || r < 0 || r >= layout.Rows()) continue;
            const uint32_t tiles = map16 + layout.At(c, r) * 8u; // top-left, bottom-left, top-right, bottom-right
            DrawTile(canvas, bg, x * 16, y * 16, rom16(tiles));
            DrawTile(canvas, bg, x * 16, y * 16 + 8, rom16(tiles + 2));
            DrawTile(canvas, bg, x * 16 + 8, y * 16, rom16(tiles + 4));
            DrawTile(canvas, bg, x * 16 + 8, y * 16 + 8, rom16(tiles + 6));
            DrawBanked(canvas, bg, reskin, static_cast<uint32_t>(tileset) << 16 | layout.At(c, r), x * 16, y * 16,
                       {rom16(tiles), rom16(tiles + 4), rom16(tiles + 2), rom16(tiles + 6)});
        }
    }
}

std::optional<LevelCanvas> BuildSmb3(Games::SMAS::Cartridge& cart, Platform::Machine& machine,
                                     const Games::ForeignStart& start, std::string& error, const std::function<void()>& eachFrame) {
    // In place once the level engine has run a frame (its debug frame hook).
    bool levelRan = false;
    const bool in = EnterLevel(cart, machine, 8, start, [&] {
        const bool ran = levelRan;
        cart.Smb3().SetDebugFrameHook([&levelRan](bool after) {
            if (after) levelRan = true;
        });
        return ran;
    }, eachFrame);
    cart.Smb3().SetDebugFrameHook(nullptr);
    if (!in) {
        error = "the level did not load";
        return std::nullopt;
    }
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;
    const Smb3Layout layout = ReadSmb3Layout(machine.bus);
    LevelCanvas canvas;
    canvas.screens = layout.vertical ? 1 : layout.screens;
    canvas.height = layout.Rows() * 16;
    canvas.vertical = layout.vertical;
    canvas.rgba.assign(static_cast<size_t>(canvas.Width()) * static_cast<size_t>(canvas.height), Color(*bg, 0));
    DrawSmb3Cells(canvas, *bg, machine.bus, machine.bus.Wram()[0x070A] /* Global_TilesetFromHeader */, layout, 0, 0, layout.Columns(),
                  layout.Rows(), cart.Smb3().DebugReskin().get());
    return canvas;
}

std::optional<LevelCanvas> BuildSmb2(Games::SMAS::Cartridge& cart, Platform::Machine& machine,
                                     const Games::ForeignStart& start, std::string& error, const std::function<void()>& eachFrame) {
    bool levelRan = false;
    const bool in = EnterLevel(cart, machine, 6, start, [&] {
        const bool ran = levelRan;
        levelRan = false;
        cart.Smb2u().SetDebugFrameHook([&levelRan](bool after) {
            if (after) levelRan = true;
        });
        return Games::PlayerInNormalPlay(6, machine.bus.Wram(), ran);
    }, eachFrame);
    cart.Smb2u().SetDebugFrameHook(nullptr);
    if (!in) {
        error = "the level did not load";
        return std::nullopt;
    }
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;
    return RenderSmb2Layout(ReadSmb2Layout(machine.bus), machine.bus, bg->vram, bg->cgram, bg->chrBase, cart.Smb2u().DebugReskin().get());
}

} // namespace

namespace {

// A new game at `world`: SMB3's title menu taken with Start, then the map is
// up once the map engine idles ($0729 = $0D) in that world ($0727).
bool EnterWorldMap(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t world) {
    constexpr uint32_t kTitleDone = 0x0103, kProcess = 0x0729, kWorld = 0x0727;
    const uint8_t* wram = machine.bus.Wram();
    machine.bus.Write8(0x70000E, 0x00); // the save file the launch reads (as RandomizerCheck's Smb3ToMap)
    cart.DebugLaunchFromGameSelect(8, world, 0x00);
    for (int f = 0; f < 3000; ++f) {
        const bool title = cart.ActiveGameX2() == 8 && wram[kTitleDone] == 0;
        machine.input.DebugSetState(0, title && (f % 40) < 3 ? Soup::Input::kStart : 0);
        machine.input.DebugSetState(1, 0);
        cart.RunFrame();
        if (cart.ActiveGameX2() == 8 && wram[kTitleDone] != 0 && wram[kProcess] == 0x0D && wram[kWorld] == world) return true;
    }
    return false;
}

// `look`'s VRAM with characters 0-127 from animation frame `frame`, those
// marked in `still` from frame 0 (`frame` -1: as captured).
std::vector<uint8_t> MapFrameVram(const MapGraphics& look, int frame, const std::array<uint8_t, 16>* still) {
    std::vector<uint8_t> vram = look.vram;
    if (frame < 0 || look.frames[0].size() < Packs::kMapAnimatedChars * 32u) return vram;
    const uint32_t chars = look.chrBase * 2u; // (byte address of character 0)
    for (int c = 0; c < Packs::kMapAnimatedChars; ++c) {
        const bool kept = still && (((*still)[static_cast<size_t>(c) >> 3] >> (c & 7)) & 1) != 0;
        const std::vector<uint8_t>& from = look.frames[static_cast<size_t>(kept ? 0 : frame & 3)];
        if (from.size() < Packs::kMapAnimatedChars * 32u) continue;
        std::copy_n(from.begin() + c * 32, 32, vram.begin() + ((chars + static_cast<uint32_t>(c) * 32u) & 0xFFFFu));
    }
    return vram;
}

// One metatile's four tiles at (px, py), from `look` (`vram`: in place of its VRAM).
void DrawMetatile(LevelCanvas& canvas, const MapGraphics& look, int px, int py, uint32_t metatile,
                  const std::vector<uint8_t>* vram = nullptr) {
    const Bg1 bg{vram ? vram->data() : look.vram.data(), look.cgram.data(), look.chrBase, 0};
    auto word = [&](uint32_t at) { return static_cast<uint16_t>(look.map16[at] | (look.map16[at + 1] << 8)); };
    const uint32_t tiles = (metatile & 0x1FF) * 8u;
    DrawTile(canvas, bg, px, py, word(tiles));
    DrawTile(canvas, bg, px, py + 8, word(tiles + 2));
    DrawTile(canvas, bg, px + 8, py, word(tiles + 4));
    DrawTile(canvas, bg, px + 8, py + 8, word(tiles + 6));
}

} // namespace

std::optional<MapGraphics> CaptureMapGraphics(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t world,
                                              std::string& error) {
    if (!EnterWorldMap(cart, machine, world)) {
        error = "the map did not load";
        return std::nullopt;
    }
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;
    MapGraphics look;
    look.vram.assign(bg->vram, bg->vram + 0x10000);
    look.cgram.assign(bg->cgram, bg->cgram + 512);
    look.chrBase = bg->chrBase;
    Soup::Bus& bus = machine.bus;
    const uint32_t table = (static_cast<uint32_t>(bus.Read8(kDATA_21CE80)) << 16) | bus.Read8(kDATA_21CE5A) |
                           (static_cast<uint32_t>(bus.Read8(kDATA_21CE5A + 1)) << 8);
    for (uint32_t i = 0; i < 512u * 8u; ++i) look.map16.push_back(bus.Read8(table + i));
    // The tile animation's frames, of the look this world's map loads with
    // (world 5's: the sky's), and the world's frame lengths.
    for (int f = 0; f < 4; ++f) {
        const uint32_t source = Packs::MapFrameSource(bus, world == 4, f);
        for (uint32_t i = 0; i < Packs::kMapAnimatedChars * 32u; ++i) look.frames[static_cast<size_t>(f)].push_back(bus.Read8(source + i));
        look.times[static_cast<size_t>(f)] = bus.Read8(kDATA_21E8E9 + world * 4u + static_cast<uint32_t>(f));
    }
    return look;
}

LevelCanvas RenderMap(const Packs::Map& map, const MapGraphics& look, int frame, const std::array<uint8_t, 16>* still) {
    const std::vector<uint8_t> moving = MapFrameVram(look, frame, still), stopped = MapFrameVram(look, frame < 0 ? -1 : 0, still);
    LevelCanvas canvas;
    canvas.screens = map.screens;
    canvas.height = MapCanvas::kRows * 16;
    canvas.rgba.assign(static_cast<size_t>(canvas.Width()) * static_cast<size_t>(canvas.height),
                       Rgba(static_cast<uint16_t>(look.cgram[0] | (look.cgram[1] << 8))));
    const bool darkLand = (map.style.features & Packs::kFeatureDarkLandLook) != 0;
    for (int screen = 0; screen < map.screens; ++screen) {
        for (int row = 0; row < MapCanvas::kRows; ++row) {
            for (int column = 0; column < 16; ++column) {
                const size_t at = static_cast<size_t>(screen) * Packs::Map::kScreenBytes + static_cast<size_t>(row) * 16 +
                                  static_cast<size_t>(column);
                uint32_t metatile = at < map.layout.size() ? map.layout[at] : 0;
                if (darkLand && screen == 0 && metatile < 3) metatile += 0x100;
                DrawMetatile(canvas, look, screen * LevelCanvas::kScreenWidth + column * 16, row * 16, metatile,
                             Packs::MapScreenAnimates(map, screen) ? &moving : &stopped);
            }
        }
    }
    return canvas;
}

LevelCanvas RenderMapTiles(const MapGraphics& look, int frame) {
    const std::vector<uint8_t> vram = MapFrameVram(look, frame, nullptr);
    LevelCanvas canvas;
    canvas.screens = 1;
    canvas.height = 256;
    canvas.rgba.assign(256u * 256u, Rgba(static_cast<uint16_t>(look.cgram[0] | (look.cgram[1] << 8))));
    for (uint32_t tile = 0; tile < 256; ++tile) {
        DrawMetatile(canvas, look, static_cast<int>(tile % 16) * 16, static_cast<int>(tile / 16) * 16, tile, &vram);
    }
    return canvas;
}

std::optional<MapCanvas> BuildMapCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t world,
                                        std::string& error) {
    const uint8_t* wram = machine.bus.Wram();
    if (!EnterWorldMap(cart, machine, world)) {
        error = "the map did not load";
        return std::nullopt;
    }
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;

    // The map's width: its layout's screens of $90 bytes before the $FF
    // (SMB3_OverworldLayoutDataAndPointers_Ptrs, words into bank $2A).
    constexpr uint32_t kOverworldLayoutPtrs = 0x2AE256;
    Soup::Bus& bus = machine.bus;
    const uint32_t layout = 0x2A0000u | bus.Read8(kOverworldLayoutPtrs + world * 2u) |
                            (static_cast<uint32_t>(bus.Read8(kOverworldLayoutPtrs + world * 2u + 1)) << 8);
    int screens = 0;
    while (screens < 15 && bus.Read8(layout + static_cast<uint32_t>(screens) * 0x90u) != 0xFF) ++screens;

    MapCanvas map;
    map.world = world;
    map.picture.screens = std::max(screens, 1);
    map.picture.height = MapCanvas::kRows * 16;
    map.picture.rgba.assign(static_cast<size_t>(map.picture.Width()) * static_cast<size_t>(map.picture.height), Color(*bg, 0));
    // Map row r is layout row 15 + r: the layout starts $F0 into each screen
    // (CODE_29BE21 writes from DATA_218200 + $110, map row 2).
    DrawSmb3Layout(map.picture, *bg, bus, 0x00, 15 + MapCanvas::kTopRow, MapCanvas::kRows);

    // The start (CODE_29A700: X $20, Y SMB3_StartingOverworldPlayerYPos)
    // and the map sprites InitOverworld placed (ID 0: an empty slot).
    map.startX = 0x20;
    map.startY = bus.Read8(0x21C96D + world);
    map.hasStart = map.startY != 0xFF;
    for (int slot = 0; slot < 9; ++slot) {
        const uint8_t id = wram[0x1F17 + slot]; // Overworld_OWSpr_SpriteID
        if (id == 0) continue;
        map.sprites.push_back({slot, id, wram[0x1F09 + slot] * 256 + wram[0x1EFB + slot], wram[0x1EED + slot]});
    }
    return map;
}

std::optional<LevelCanvas> BuildSmbAreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, Packs::Game game,
                                              const Packs::SmbArea& area, uint8_t world, std::string& error,
                                              const Games::ReskinPatches& reskin) {
    const bool lost = game == Packs::Game::Smbll;
    const bool hard = lost && world >= 9; // worlds A-D are hard mode's
    return lost ? BuildSmbArea(cart.Smbll(), cart, machine, 0x04, area, world, hard, error, reskin)
                : BuildSmbArea(cart.Smb1(), cart, machine, 0x02, area, world, hard, error, reskin);
}

std::optional<LevelCanvas> BuildCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                       const Games::ForeignStart& start, std::string& error, const std::function<void()>& eachFrame) {
    if (gameX2 == 2) return BuildSmb(cart.Smb1(), cart, machine, gameX2, start, error, eachFrame);
    if (gameX2 == 4) return BuildSmb(cart.Smbll(), cart, machine, gameX2, start, error, eachFrame);
    if (gameX2 == 6) return BuildSmb2(cart, machine, start, error, eachFrame);
    if (gameX2 == 8) return BuildSmb3(cart, machine, start, error, eachFrame);
    error = "no canvas for this game yet";
    return std::nullopt;
}

std::optional<Smb3Stage> StageSmb3(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint32_t level, uint32_t sprites,
                                   uint8_t tileset, uint8_t world, std::string& error, const Games::ReskinPatches& reskin) {
    // 1-1's test start, the level forced in where the map's pick would be.
    const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb3:1-1", error);
    if (!request) return std::nullopt;
    const Games::ForeignStart& start = request->start;
    bool levelRan = false;
    bool forced = false;
    const bool in = EnterLevel(cart, machine, 8, start, [&] {
        const bool ran = levelRan;
        cart.Smb3().SetDebugFrameHook([&levelRan](bool after) {
            if (after) levelRan = true;
        });
        return ran;
    }, [&] {
        if (!forced && cart.ActiveGameX2() == 8) {
            if (reskin) {
                Games::SMB3::Game::Options options;
                options.areaReskin = [reskin](uint32_t) { return reskin; };
                cart.Smb3().SetOptions(options);
            }
            cart.Smb3().DebugForceLevel(level, sprites, tileset);
            forced = true;
        }
    });
    cart.Smb3().SetDebugFrameHook(nullptr);
    if (!in) {
        error = "the level did not load";
        return std::nullopt;
    }
    const uint8_t* wram = machine.bus.Wram();
    if (wram[0x070A] != tileset) {
        error = "another tileset came in";
        return std::nullopt;
    }
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;
    Smb3Stage stage;
    stage.tileset = tileset;
    stage.world = world;
    stage.sprites = sprites;
    for (uint32_t k = 0; k < 13; ++k) stage.header[k] = machine.bus.Read8(level + k);
    stage.wram.assign(wram, wram + 0x20000);
    stage.vram.assign(bg->vram, bg->vram + 0x10000);
    stage.cgram.assign(bg->cgram, bg->cgram + 512);
    stage.chrBase = bg->chrBase;
    stage.reskin = reskin;
    return stage;
}

std::optional<Smb3Layout> LoadSmb3Layout(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Smb3Stage& stage,
                                         const std::vector<uint8_t>& level, std::string& error, std::vector<uint8_t>* raw) {
    std::copy(stage.wram.begin(), stage.wram.end(), machine.bus.Wram());
    machine.bus.MapROMRegion(kScratchObjectsAt, level.data(), level.size());
    Games::SMB3::Game& game = cart.Smb3();
    game.DebugSkipBgBuffer(true);
    game.DebugLoaderWriteBudget(4000000); // (a whole level's load writes far fewer)
    const bool ran = game.DebugRunLoader(kScratchObjectsAt, stage.sprites, stage.tileset, stage.world);
    game.DebugLoaderWriteBudget(0);
    game.DebugSkipBgBuffer(false);
    if (!ran) {
        const char* where = game.DebugLastUntranslated();
        error = std::string("the loader stopped: ") + (where ? where : "?");
        return std::nullopt;
    }
    const uint8_t* wram = machine.bus.Wram();
    if (raw) raw->assign(wram + 0x2000, wram + 0x6000);
    return ReadSmb3Layout(machine.bus);
}

bool Smb3CellOfOffset(const Smb3Layout& layout, uint32_t offset, int& column, int& row) {
    const uint32_t at = offset >= 0x2000 ? offset - 0x2000u : offset; // (the page plane: the same cell)
    if (layout.vertical) {
        column = static_cast<int>(at % 16), row = static_cast<int>(at / 16);
    } else {
        const int screen = static_cast<int>(at / 0x1B0), rem = static_cast<int>(at % 0x1B0);
        column = screen * 16 + rem % 16, row = rem / 16;
    }
    return column < layout.Columns() && row < layout.Rows();
}

LevelCanvas RenderSmb3Cells(const Smb3Layout& layout, const Smb3Stage& stage, const Soup::Bus& bus, int column, int row,
                            int columns, int rows) {
    const Bg1 bg{stage.vram.data(), stage.cgram.data(), stage.chrBase, 0};
    LevelCanvas canvas;
    canvas.screens = std::max(1, (columns * 16 + LevelCanvas::kScreenWidth - 1) / LevelCanvas::kScreenWidth);
    canvas.height = rows * 16;
    canvas.rgba.assign(static_cast<size_t>(canvas.Width()) * static_cast<size_t>(canvas.height), Color(bg, 0));
    DrawSmb3Cells(canvas, bg, bus, stage.tileset, layout, column, row, columns, rows, stage.reskin.get());
    return canvas;
}

bool MapSmb3Scratch(Soup::Bus& bus, const Packs::Smb3Area& area, uint32_t& level, uint32_t& sprites) {
    // A Toad house has no list: any list does for the load ($00, $FF).
    static const std::vector<uint8_t> kNoSprites{0x00, 0xFF};
    const std::vector<uint8_t>& list = area.sprites.empty() ? kNoSprites : area.sprites;
    if (area.level.size() > kScratchSpritesAt - kScratchObjectsAt || list.size() > 0x4000) return false;
    bus.MapROMRegion(kScratchObjectsAt, area.level.data(), area.level.size());
    bus.MapROMRegion(kScratchSpritesAt, list.data(), list.size());
    level = kScratchObjectsAt, sprites = kScratchSpritesAt;
    return true;
}

std::optional<Smb3AreaCanvas> BuildSmb3AreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Packs::Smb3Area& area,
                                                  uint8_t tileset, std::string& error, const Games::ReskinPatches& reskin) {
    const std::optional<Packs::Smb3AreaData> data = Packs::DecodeSmb3Area(area, tileset, error);
    if (!data) return std::nullopt;
    // A Toad house has no list: any list does for the load ($00, $FF).
    static const std::vector<uint8_t> kNoSprites{0x00, 0xFF};
    const std::vector<uint8_t>& sprites = area.sprites.empty() ? kNoSprites : area.sprites;
    if (area.level.size() > kScratchSpritesAt - kScratchObjectsAt || sprites.size() > 0x4000) {
        error = "the area is too long to draw";
        return std::nullopt;
    }
    machine.bus.MapROMRegion(kScratchObjectsAt, area.level.data(), area.level.size());
    machine.bus.MapROMRegion(kScratchSpritesAt, sprites.data(), sprites.size());
    std::optional<Smb3Stage> stage = StageSmb3(cart, machine, kScratchObjectsAt, kScratchSpritesAt, tileset, 0, error, reskin);
    if (!stage) return std::nullopt;
    // (StageSmb3's play may have left the bank as it found it; map it again.)
    machine.bus.MapROMRegion(kScratchObjectsAt, area.level.data(), area.level.size());
    std::vector<uint32_t> stream;
    std::vector<Games::SMB3::Game::LayoutWrite> writes;
    Games::SMB3::Game& game = cart.Smb3();
    game.DebugLogObjectStream(&stream);
    game.DebugLogLayoutWrites(&writes);
    std::optional<Smb3Layout> layout = LoadSmb3Layout(cart, machine, *stage, area.level, error);
    game.DebugLogLayoutWrites(nullptr);
    game.DebugLogObjectStream(nullptr);
    if (!layout) return std::nullopt;
    Smb3AreaCanvas canvas;
    canvas.objects.resize(data->objects.size());
    // Each stream entry is an object, by its offset.
    std::map<uint32_t, size_t> byOffset;
    for (size_t i = 0; i < data->objects.size(); ++i) byOffset[kScratchObjectsAt + data->objects[i].offset] = i;
    std::vector<std::vector<bool>> seen(data->objects.size());
    for (const Games::SMB3::Game::LayoutWrite& w : writes) {
        if (w.entry >= stream.size()) continue;
        const auto it = byOffset.find(stream[w.entry]);
        if (it == byOffset.end()) continue; // (the $FF: what follows the stream)
        int column = 0, row = 0;
        if (!Smb3CellOfOffset(*layout, w.offset, column, row)) continue;
        std::vector<bool>& mark = seen[it->second];
        const size_t cell = static_cast<size_t>(row) * static_cast<size_t>(layout->Columns()) + static_cast<size_t>(column);
        if (mark.empty()) mark.assign(static_cast<size_t>(layout->Columns()) * static_cast<size_t>(layout->Rows()), false);
        if (mark[cell]) continue;
        mark[cell] = true;
        Smb3Footprint& f = canvas.objects[it->second];
        if (f.Empty()) f.x0 = f.x1 = column, f.y0 = f.y1 = row;
        f.x0 = std::min(f.x0, column), f.x1 = std::max(f.x1, column), f.y0 = std::min(f.y0, row), f.y1 = std::max(f.y1, row);
        f.cells.emplace_back(column, row);
    }
    canvas.picture = RenderSmb3Cells(*layout, *stage, machine.bus, 0, 0, layout->Columns(), layout->Rows());
    canvas.picture.vertical = layout->vertical;
    canvas.stage = std::move(*stage);
    canvas.layout = std::move(*layout);
    return canvas;
}

namespace {

constexpr uint32_t kDATA_11AAF0 = 0x11AAF0; // a buffer screen's address, low
constexpr uint32_t kDATA_11AAFB = 0x11AAFB; // high (plus the sublevel's offset)
constexpr uint32_t kDATA_11AB06 = 0x11AB06; // bank
constexpr uint32_t kDATA_11AB11 = 0x11AB11; // each sublevel's offset
constexpr uint32_t kDATA_11AD64 = 0x11AD64; // an unflagged tile's Map16 table, by its top two bits: low
constexpr uint32_t kDATA_11AD68 = 0x11AD68; // high (bank $11)
constexpr uint32_t kDATA_15A4C8 = 0x15A4C8; // the flagged tiles' table (bank $15)
constexpr int kSmb2MaxScreens = 11;         // DATA_11AAF0's

uint32_t Smb2Map16Entry(const Soup::Bus& bus, uint8_t tile, bool flagged) {
    if (flagged) {
        const uint32_t table = 0x150000u | bus.Read8(kDATA_15A4C8) | (static_cast<uint32_t>(bus.Read8(kDATA_15A4C8 + 1)) << 8);
        return table + tile * 8u;
    }
    const uint32_t table = 0x110000u | bus.Read8(kDATA_11AD64 + (tile >> 6u)) |
                           (static_cast<uint32_t>(bus.Read8(kDATA_11AD68 + (tile >> 6u))) << 8);
    return table + (tile & 0x3Fu) * 8u;
}

} // namespace

Smb2Layout ReadSmb2Layout(const Soup::Bus& bus) {
    Smb2Layout layout;
    layout.vertical = bus.Read8(0x7E00EB) == 0; // Level_IsHorizontalLevelFlag
    layout.screens = std::min(bus.Read8(0x7E0541) + 1, kSmb2MaxScreens); // Level_ScreensInLvl
    layout.world = bus.Read8(0x7E0635);
    layout.pyramid = (bus.Read8(0x7E0773) & 0x0F) != 0;
    const uint8_t offset = bus.Read8(kDATA_11AB11 + bus.Read8(0x7E0534));
    const size_t cells = static_cast<size_t>(layout.Columns()) * static_cast<size_t>(layout.Rows());
    layout.tiles.resize(cells);
    layout.flags.resize(cells);
    layout.addresses.resize(cells);
    for (int s = 0; s < layout.screens; ++s) {
        const uint32_t at = static_cast<uint32_t>(s);
        const uint32_t base = bus.Read8(kDATA_11AAF0 + at) |
                              (static_cast<uint32_t>(static_cast<uint8_t>(bus.Read8(kDATA_11AAFB + at) + offset)) << 8) |
                              (static_cast<uint32_t>(bus.Read8(kDATA_11AB06 + at)) << 16);
        for (int r = 0; r < Smb2Layout::kScreenRows; ++r) {
            for (int c = 0; c < 16; ++c) {
                const uint32_t address = base + static_cast<uint8_t>((r << 4) | c);
                const uint32_t flag = (base & 0xFF0000u) | ((address + 0x7000u) & 0xFFFFu);
                const size_t i = layout.vertical ? layout.Index(c, s * Smb2Layout::kScreenRows + r) : layout.Index(s * 16 + c, r);
                layout.tiles[i] = bus.Read8(address);
                layout.flags[i] = bus.Read8(flag);
                layout.addresses[i] = address;
            }
        }
    }
    return layout;
}

std::array<uint16_t, 4> Smb2CellWords(const Soup::Bus& bus, const Smb2Layout& layout, int column, int row) {
    const size_t i = layout.Index(column, row);
    const bool flagged = layout.flags[i] != 0;
    const uint32_t entry = Smb2Map16Entry(bus, layout.tiles[i], flagged);
    std::array<uint16_t, 4> w{};
    for (uint32_t k = 0; k < 4; ++k) w[k] = static_cast<uint16_t>(bus.Read8(entry + k * 2) | (bus.Read8(entry + k * 2 + 1) << 8));
    for (uint16_t& v : w) {
        if (flagged && !layout.vertical && layout.world == 0x03) {
            v = static_cast<uint16_t>((v & 0x00FF) ^ 0x0A00); // CODE_14F370 (horizontal levels only)
        } else if (flagged && layout.pyramid) {
            v = static_cast<uint16_t>((v & 0x01FF) | 0x1800); // CODE_14F3A5 / CODE_14ECFE
        }
    }
    return w;
}

bool Smb2CellOfAddress(const Smb2Layout& layout, uint32_t address, int& column, int& row) {
    for (size_t i = 0; i < layout.addresses.size(); ++i) {
        const uint32_t a = layout.addresses[i];
        const uint32_t flag = (a & 0xFF0000u) | ((a + 0x7000u) & 0xFFFFu);
        if (address != a && address != flag) continue;
        column = static_cast<int>(i % static_cast<size_t>(layout.Columns()));
        row = static_cast<int>(i / static_cast<size_t>(layout.Columns()));
        return true;
    }
    return false;
}

LevelCanvas RenderSmb2Layout(const Smb2Layout& layout, const Soup::Bus& bus, const uint8_t* vram, const uint8_t* cgram,
                             uint32_t chrBase, const Games::GfxPatchSet* reskin) {
    const Bg1 bg{vram, cgram, chrBase, 0};
    LevelCanvas canvas;
    canvas.vertical = layout.vertical;
    canvas.screens = layout.vertical ? 1 : layout.screens;
    canvas.height = layout.Rows() * 16;
    canvas.rgba.assign(static_cast<size_t>(canvas.Width()) * static_cast<size_t>(canvas.height), Color(bg, 0));
    for (int r = 0; r < layout.Rows(); ++r) {
        for (int c = 0; c < layout.Columns(); ++c) {
            const std::array<uint16_t, 4> w = Smb2CellWords(bus, layout, c, r);
            DrawTile(canvas, bg, c * 16, r * 16, w[0]);
            DrawTile(canvas, bg, c * 16 + 8, r * 16, w[1]);
            DrawTile(canvas, bg, c * 16, r * 16 + 8, w[2]);
            DrawTile(canvas, bg, c * 16 + 8, r * 16 + 8, w[3]);
            const size_t i = layout.Index(c, r);
            DrawBanked(canvas, bg, reskin, (layout.flags[i] != 0 ? 0x100u : 0u) | layout.tiles[i], c * 16, r * 16, w);
        }
    }
    return canvas;
}

std::optional<Smb2AreaCanvas> BuildSmb2AreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Packs::Level& level,
                                                  int sublevel, std::string& error, const Games::ReskinPatches& reskin) {
    if (sublevel < 0 || static_cast<size_t>(sublevel) >= level.smb2Areas.size()) {
        error = "no such sublevel";
        return std::nullopt;
    }
    const Packs::Smb2Sublevel& area = level.smb2Areas[static_cast<size_t>(sublevel)];
    std::string why;
    const std::optional<Packs::Smb2AreaData> data = Packs::DecodeSmb2Area(area.level, area.enemies, level.smb2World, why);
    if (!data) {
        error = "the sublevel does not read: " + why;
        return std::nullopt;
    }
    // In a level to build from: the test start's 1-1, in normal play.
    const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb2:1-1", error);
    if (!request) return std::nullopt;
    bool levelRan = false;
    const bool in = EnterLevel(cart, machine, 6, request->start, [&] {
        const bool ran = levelRan;
        levelRan = false;
        cart.Smb2u().SetDebugFrameHook([&levelRan](bool after) {
            if (after) levelRan = true;
        });
        return Games::PlayerInNormalPlay(6, machine.bus.Wram(), ran);
    });
    if (cart.ActiveGameX2() == 6) cart.Smb2u().SetDebugFrameHook(nullptr);
    if (!in) {
        error = "SMB2 did not start";
        return std::nullopt;
    }
    Games::SMB2U::Game& game = cart.Smb2u();
    // The level alone, installed as a pack's.
    Packs::Pack pack;
    pack.id = "editor-canvas";
    pack.levels.push_back(level);
    Packs::ClearExpansion(machine.bus);
    const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(pack, machine.bus, why);
    const std::optional<Games::Smb2PackLevel> placed = installed ? installed->Smb2Source()(0xFF, 0) : std::nullopt;
    if (!placed) {
        error = "the level does not install: " + why;
        return std::nullopt;
    }
    Soup::Bus& bus = machine.bus;
    bus.Write8(0x7E0533, placed->host);                   // Level_CurrentLevel
    bus.Write8(0x7E0635, placed->world);                  // Level_CurrentWorld
    bus.Write8(0x7E0534, static_cast<uint8_t>(sublevel)); // Level_CurrentSublevelOfLevel
    game.DebugUsePackLevel(placed);
    const uint16_t stream = static_cast<uint16_t>(Packs::Smb2LevelDataAddress(bus, placed->host, static_cast<uint8_t>(sublevel)));
    Games::SMB2U::Game::StreamLog log;
    std::vector<Games::SMB2U::Game::LayoutWrite> writes;
    game.DebugLogObjectStream(&log);
    game.DebugLogLayoutWrites(&writes);
    Games::ApplyAreaReskin(bus, reskin); // (the sublevel's, while it streams: its palette and Map16)
    game.DebugStreamLevel();
    game.DebugLogLayoutWrites(nullptr);
    game.DebugLogObjectStream(nullptr);
    game.DebugVBlank(); // (the palette, into CGRAM)
    game.DebugUsePackLevel(std::nullopt);
    const std::optional<Bg1> bg = ReadBg1(machine, error);
    if (!bg) return std::nullopt;

    Smb2AreaCanvas canvas;
    canvas.layout = ReadSmb2Layout(bus);
    canvas.vram.assign(bg->vram, bg->vram + 0x10000);
    canvas.cgram.assign(bg->cgram, bg->cgram + 512);
    canvas.chrBase = bg->chrBase;
    canvas.reskin = reskin;
    canvas.picture = RenderSmb2Layout(canvas.layout, bus, canvas.vram.data(), canvas.cgram.data(), canvas.chrBase, reskin.get());
    Games::ApplyAreaReskin(bus, nullptr);
    // The sublevel's last pass: from the last time its first entry starts.
    const uint8_t first = data->entries.empty() ? uint8_t{4} : data->entries.front().offset;
    size_t pass = log.size();
    for (size_t k = log.size(); k-- > 0;) {
        if (log[k].first == stream && log[k].second == first) {
            pass = k;
            break;
        }
    }
    std::map<uint8_t, size_t> byOffset;
    for (size_t i = 0; i < data->entries.size(); ++i) byOffset[data->entries[i].offset] = i;
    canvas.entries.resize(data->entries.size());
    std::vector<std::vector<bool>> seen(data->entries.size());
    const size_t cells = static_cast<size_t>(canvas.layout.Columns()) * static_cast<size_t>(canvas.layout.Rows());
    for (const Games::SMB2U::Game::LayoutWrite& w : writes) {
        if (w.entry < pass || w.entry >= log.size() || log[w.entry].first != stream) continue;
        const auto it = byOffset.find(log[w.entry].second);
        if (it == byOffset.end()) continue; // (the $FF)
        int column = 0, row = 0;
        if (!Smb2CellOfAddress(canvas.layout, w.address, column, row)) continue;
        std::vector<bool>& mark = seen[it->second];
        if (mark.empty()) mark.assign(cells, false);
        const size_t cell = canvas.layout.Index(column, row);
        if (mark[cell]) continue;
        mark[cell] = true;
        Smb3Footprint& f = canvas.entries[it->second];
        if (f.Empty()) f.x0 = f.x1 = column, f.y0 = f.y1 = row;
        f.x0 = std::min(f.x0, column), f.x1 = std::max(f.x1, column), f.y0 = std::min(f.y0, row), f.y1 = std::max(f.y1, row);
        f.cells.emplace_back(column, row);
    }
    return canvas;
}

uint32_t GfxSources::TileByte(int n, int k, size_t frame) const {
    return TileByte(GfxLayer::Bg, n, k, frame);
}

int GfxSources::Frames(int n) const {
    return Frames(GfxLayer::Bg, n);
}

size_t GfxSources::ByteAt(GfxLayer layer, int n, int k) const {
    size_t words = charBase;
    if (layer == GfxLayer::Layer3) words = layer3Base;
    if (layer == GfxLayer::Sprites) words = n < 256 ? objBase : objSecond;
    const size_t tile = static_cast<size_t>(layer == GfxLayer::Sprites ? (n & 0xFF) : n);
    return (words * 2 + tile * static_cast<size_t>(TileSize(layer)) + static_cast<size_t>(k)) & 0xFFFF;
}

uint32_t GfxSources::TileByte(GfxLayer layer, int n, int k, size_t frame) const {
    const std::vector<uint32_t>& list = vram[ByteAt(layer, n, k)];
    if (list.empty()) return 0;
    return list[std::min(frame, list.size() - 1)];
}

int GfxSources::Frames(GfxLayer layer, int n) const {
    size_t most = 0;
    for (int k = 0; k < TileSize(layer); ++k) most = std::max(most, vram[ByteAt(layer, n, k)].size());
    return static_cast<int>(most);
}

std::optional<GfxSources> CaptureGfxSources(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                            const Games::ForeignStart& start, int frames, std::string& error,
                                            const std::function<void()>& eachFrame, const std::function<void()>& enterArea) {
    const Packs::Game game = gameX2 == 2   ? Packs::Game::Smb1
                             : gameX2 == 4 ? Packs::Game::Smbll
                             : gameX2 == 6 ? Packs::Game::Smb2u
                                           : Packs::Game::Smb3;
    GfxSources out;
    out.gameX2 = gameX2;
    out.vram.assign(0x10000, {});
    out.lastVram.assign(0x10000, 0);
    // Until the level is in normal play a byte keeps only its latest source
    // (the title's graphics, a loading screen's, come and go); from then on
    // every source is kept (an animated tile's frames). A byte written from
    // anywhere else (WRAM, a fill) has none.
    bool playing = false;
    machine.dma.SetDebugByteHook([&](uint32_t a, uint16_t b) {
        const uint16_t reg = static_cast<uint16_t>(b & 0x00FF);
        if (reg != 0x18 && reg != 0x19) return;
        const size_t at = (static_cast<size_t>(machine.ppu.DebugVramWriteAddress()) * 2 + (reg == 0x19 ? 1 : 0)) & 0xFFFF;
        std::vector<uint32_t>& list = out.vram[at];
        a &= 0xFFFFFF;
        if (!(a & 0x8000) || (a >> 16) >= 0x7E || !Packs::GfxRegionOf(game, a, 1)) {
            out.lastVram[at] = 0;
            if (!playing) list.clear();
            return;
        }
        if (!playing) list.clear();
        if (std::find(list.begin(), list.end(), a) == list.end()) list.push_back(a);
        out.lastVram[at] = a;
    });
    bool levelRan = false;
    auto armed = [&] {
        if (gameX2 == 8) {
            cart.Smb3().SetDebugFrameHook([&levelRan](bool after) {
                if (after) levelRan = true;
            });
        }
        if (gameX2 == 6 && cart.ActiveGameX2() == 6) {
            cart.Smb2u().SetDebugFrameHook([&levelRan](bool after) {
                if (after) levelRan = true;
            });
        }
    };
    bool in = EnterLevel(cart, machine, gameX2, start, [&] {
        armed();
        return Games::PlayerInNormalPlay(gameX2, machine.bus.Wram(), levelRan);
    }, eachFrame);
    if (in && enterArea) {
        // Into the area, and normal play there (after a few frames: the way
        // in -- a fade, a teleport -- starts on the next one).
        enterArea();
        in = false;
        for (int f = 0; f < 1500 && !in; ++f) {
            machine.input.DebugSetState(0, 0);
            machine.input.DebugSetState(1, 0);
            if (eachFrame) eachFrame();
            levelRan = false;
            armed();
            cart.RunFrame();
            in = f >= 10 && Games::PlayerInNormalPlay(gameX2, machine.bus.Wram(), levelRan);
        }
    }
    playing = true;
    for (int f = 0; in && f < frames; ++f) {
        machine.input.DebugSetState(0, 0);
        machine.input.DebugSetState(1, 0);
        if (eachFrame) eachFrame();
        armed();
        cart.RunFrame();
    }
    machine.dma.SetDebugByteHook(nullptr);
    if (gameX2 == 8) cart.Smb3().SetDebugFrameHook(nullptr);
    if (gameX2 == 6 && cart.ActiveGameX2() == 6) cart.Smb2u().SetDebugFrameHook(nullptr);
    if (!in) {
        error = "the level did not reach normal play";
        return std::nullopt;
    }
    const auto regs = machine.ppu.DebugLayerRegisters();
    out.charBase = (regs[13] & 0x0Fu) * 0x1000u; // BG12NBA's BG1 nibble
    const Soup::PPU::DebugBGConfig config = machine.ppu.DebugBG();
    out.layer3Base = (config.nba[1] & 0x0Fu) * 0x1000u; // BG34NBA's BG3 nibble
    out.objBase = static_cast<uint32_t>(config.obsel & 0x07) << 13;
    out.objSecond = out.objBase + ((static_cast<uint32_t>((config.obsel >> 3) & 0x03) + 1) << 12);
    out.vramBytes.assign(machine.ppu.DebugVRAM(), machine.ppu.DebugVRAM() + 0x10000);
    out.cgramBytes.assign(machine.ppu.DebugCGRAM(), machine.ppu.DebugCGRAM() + 0x200);
    if (gameX2 == 2) out.palette = cart.Smb1().DebugPaletteSources();
    if (gameX2 == 4) out.palette = cart.Smbll().DebugPaletteSources();
    if (gameX2 == 6) out.palette = cart.Smb2u().DebugPaletteSources();
    if (gameX2 == 8) {
        out.palette = cart.Smb3().DebugPaletteSources();
        out.tileset = machine.bus.Wram()[0x070A];
    }
    return out;
}

PalettePicture CutPicture(const LevelCanvas& canvas, int x, int y, int w, int h) {
    PalettePicture p;
    const int width = canvas.Width();
    x = std::max(0, x), y = std::max(0, y);
    w = std::min(w, width - x), h = std::min(h, canvas.height - y);
    if (w <= 0 || h <= 0) return p;
    p.w = w, p.h = h;
    p.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int row = 0; row < h; ++row) {
        std::copy_n(canvas.rgba.begin() + static_cast<ptrdiff_t>(y + row) * width + x, w, p.rgba.begin() + static_cast<ptrdiff_t>(row) * w);
    }
    return p;
}

uint32_t Map16EntryAddress(const Soup::Bus& bus, uint8_t gameX2, uint8_t tileset, uint16_t m) {
    if (gameX2 == 2 || gameX2 == 4) {
        // CODE_03927E / CODE_0D8F34: a pointer per class (m >> 6), in bank
        // $03 / $0D.
        const uint32_t lo = gameX2 == 2 ? 0x039438 : 0x0D910B, hi = lo + 4, bank = gameX2 == 2 ? 0x030000 : 0x0D0000;
        const uint8_t cls = static_cast<uint8_t>((m & 0xFF) >> 6);
        const uint16_t table = static_cast<uint16_t>(bus.Read8(lo + cls) | (bus.Read8(hi + cls) << 8));
        return bank | static_cast<uint16_t>(table + ((m & 0x3F) << 3));
    }
    if (gameX2 == 8) {
        const uint32_t base = (static_cast<uint32_t>(bus.Read8(kDATA_21CE80 + tileset)) << 16) |
                              static_cast<uint32_t>(bus.Read8(kDATA_21CE5A + tileset * 2u) | (bus.Read8(kDATA_21CE5A + tileset * 2u + 1) << 8));
        return base + static_cast<uint32_t>(m) * 8u;
    }
    if (gameX2 == 6) return Smb2Map16Entry(bus, static_cast<uint8_t>(m), m >= 0x100); // (a flagged tile as $100 + its tile)
    return 0;
}

} // namespace Editor
