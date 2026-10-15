// The level and overworld editor (docs/EDITOR_PLAN.md), its own program
// beside the port: the same Assets/ folder, the same machine
// (Platform/Machine.h) and the same window code (Platform/Host.h).
//
// E1, step 1: the shell and in-editor play. A list of every level of SMB1,
// The Lost Levels and SMB3 on the left; F5 (or a level's Play) plays the
// selected one right here, on the editor's own machine, with sound; R starts
// it again; Esc comes back to editing. Each end of a test (cleared, a boss
// beaten, a death) is listed with its time. The editor writes nothing: no
// saves, no settings, no ImGui layout file.
//
// E1, step 2: the test toggles -- who plays (Mario or Luigi), his power-up,
// a star from the first frame (all three are ForeignStart's, which every
// game's level start already honours) and invincibility (the Dev Tools'
// cheat, Games/Common/PlayerCheats.h). There is no "infinite lives": a test
// never spends one, since a death starts the level again.
//
// E1, step 3: the level canvas (Editor/Canvas.h) -- the selected level drawn
// whole, scrolled sideways and zoomed, read-only: SMB1, The Lost Levels and
// SMB3's horizontal levels (its vertical ones come later).
//
// E1, step 4: test from here, and the results on the canvas. A right-click on
// a level's canvas plays it from there (ForeignStart::startHere: SMB1 and The
// Lost Levels from that screen, as their own restart past a checkpoint; SMB3
// standing on that square, the camera beside him). Each end of a test -- a
// death, a clear -- is left on the canvas where it happened, with its time
// (Editor/TestMarks.h), until the level is edited.
//
// E1, step 5: packs in the editor. Beside the SMB1 / The Lost Levels pack
// levels of E5, SMB3's tab lists the pack's SMB3 levels (drawn and played
// through the installed pack; editing them is E7's), and "Open in the port"
// starts SMASPort in the level (`--play`, and `--pack` for a pack's level,
// saved first).
//
// E2, step 1: the map canvas (Editor/Canvas.h's BuildMapCanvas) -- the
// "maps" tab lists SMB3's nine world maps; the selected one is drawn whole,
// read-only, with its level panels outlined (the catalogue's, so a hover
// names the level and a double-click, or F5 on the selected one, plays it),
// the start ringed and the map sprites labelled.
//
// E2, step 5: editing maps (Editor/MapEditor.h). The maps tab opens a pack
// (a folder; Open, New, Save or Ctrl+S) and lists its maps under the
// cartridge's worlds; a world can be copied into the pack to start from. A
// pack map is edited on the canvas, with its inspector on the right.
//
// E2, step 6: maps in play. F5 (or "Play this map") on a pack map lays the
// pack onto the editor's machine and plays a new game on that map: walk it,
// enter its panels -- SMB3's levels, the pack's, and other games' as trips
// into them -- and come back to it; Esc ends it, and a fresh power-on puts
// the cartridge back.
//
// `--self-test` drives that same path with no input and a hidden window: in
// each game it plays the first level, waits for the player to be in control
// with a picture on screen, kills him and requires the death to be listed,
// retries, and comes back to editing. It also checks that the toggles reach
// the game (as Luigi with a power-up and a star) and that invincibility
// works: walking right into 1-1's first enemy kills the player without it
// and does not with it (The Lost Levels' 1-1 has no enemy in the way, so
// there the hurt timer is checked instead). And it builds every level's
// canvas, and every world's map; `--canvas-dump DIR` writes each as a .bmp
// to look at (`--maps-only`: the maps alone; `--start-only`: E1 step 4-5's
// checks alone). Exit 1 on a failure.
//
// `--ui-shot FILE [--ui-tab TAB] [--ui-select N] [--ui-pack FOLDER]` runs the
// editor itself with a hidden window -- TAB (a game's spec or "maps") and its
// Nth entry picked (in the maps tab, 100 + i is the pack's map i), with the
// pack in FOLDER open -- and writes the window as a .bmp after a few frames:
// the UI, for a self-test to look at without taking the desktop.
// `--ui-copy-world N` copies world N into the pack first, as the maps tab's
// button does, and picks the copy. `--ui-script FILE` then drives it, a line
// a frame (after `wait N`, N frames): `tool N` (0 tiles, 1 panels, 2
// sprites, 3 start, 4 locks), `brush HEX`, `pick-panel N` (the panels tool, its Nth panel picked), `zoom N` (0 fit, 1-4), `level-area N` / `pick-object N` / `pick-sprite N` / `move-picked X ROW` / `delete-picked` /
// `add-object K X ROW` / `add-sprite K X ROW` (K: the palette's index) / `level-undo` / `level-redo` / `new-level` / `campaign` and `campaign-*` (main.cpp's handler: `campaign-play W`, `campaign-place W L CW CL`) / `add-area T` / `remove-area` / `remember-level` and the checks
// `expect-level-remembered`, `expect-areas N`,
// `expect-entries OBJECTS SPRITES` / `expect-picked-at X ROW` (the level editor), `click S C R` / `rclick S C R`
// (the map square at screen S, column C, row R), `key ctrl+z|ctrl+y|delete`,
// `save`, `play` (the map or the level, as F5), `run-game N` (game frames now), `stop` (Esc), `expect-playing`, `play-from X Y [SCREEN]` (the canvas's right-click at canvas pixel X, Y, starting on screen SCREEN), `kill` (a death where he stands), `shot FILE`, and the checks `expect-marks N [SCREEN]`, `expect-tile S C R HEX`,
// `expect-panels N`, `expect-dirty 0|1` and `expect-saved` (the folder loads
// back equal); it ends with the checks' tally and exit 1 on a failure.
//
// `--randomizer-maps` (internal, docs/EDITOR_PLAN.md §9a) edits the
// randomizer's own SMB3 maps, which ship with the port: the folder is
// Source/Randomizer/Maps/hub, and a panel may be a randomizer slot (the run
// deals it a level) but never a pack's level. It opens on the maps tab.
//
// `--shot SPEC FILE` (Packs/PlaySpec.h's forms) plays that level the editor's
// way with a hidden window, waits for normal play and a second more, and
// writes the screen as a .bmp: what a test start really plays.

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "Assets/AssetManifest.h"
#include "Assets/AssetStore.h"
#include "Assets/RomImporter.h"
#include "Core/Input.h"
#include "Games/Common/PlayerCheats.h"
#include "Editor/Canvas.h"
#include "Editor/ReskinEditor.h"
#include "Editor/CampaignEditor.h"
#include "Editor/LevelEditor.h"
#include "Editor/MapEditor.h"
#include "Editor/MusicPicker.h"
#include "Editor/Smb2LevelEditor.h"
#include "Editor/Smb3LevelEditor.h"
#include "Editor/TestMarks.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMB1/Game.h"
#include "Games/SMB3/Game.h"
#include "Games/SMBLL/Game.h"
#include "Packs/ExGfx.h"
#include "Packs/Pack.h"
#include "Packs/Library.h"
#include "Packs/PlaySpec.h"
#include "Packs/Smb2Area.h"
#include "Packs/Smb3Area.h"
#include "Packs/Runtime.h"
#include "Packs/MapOverlay.h"
#include "Packs/Music.h"
#include "Packs/Vanilla.h"
#include "Platform/DataRoot.h"
#include "Platform/Host.h"
#include "Platform/Machine.h"
#include "Randomizer/Catalog.h"

namespace {

// The games the editor edits, in the randomizer's numbering.
struct EditorGame {
    uint8_t index;    // Randomizer::Levels(index)
    const char* name; // the tab
    const char* spec; // Packs::ParsePlaySpec's game
};
constexpr std::array<EditorGame, 4> kGames = {{
    {0, "Super Mario Bros.", "smb1"},
    {1, "The Lost Levels", "smbll"},
    {2, "Super Mario Bros. 2", "smb2"},
    {3, "Super Mario Bros. 3", "smb3"},
}};

// The "maps" tab, after the games' tabs: SMB3's world maps, 1-8 and the
// warp zone.
constexpr int kMapsTab = static_cast<int>(kGames.size());
constexpr int kMapWorlds = 9;
// In the maps tab, `selected` from here on is a pack map's index.
constexpr int kPackMapBase = 100;
// In an SMB1 / The Lost Levels tab, `selected` from here on is a pack level's
// index in Pack::levels (E5 step 2).
constexpr int kPackLevelBase = 1000;
constexpr int kCampaignSelect = 900; // an SMB tab's "The pack's campaign"
constexpr const EditorGame& kSmb2 = kGames[2];
constexpr const EditorGame& kSmb3 = kGames[3];

// The map sprites' names (Misc_Defines_SMB3.asm's SpriteID_OWSprXX), as
// labels for the canvas. "Help" is the marker over the king's castle; the
// airship takes a slot only once it flies off.
const char* MapSpriteName(uint8_t id) {
    switch (id) {
        case 0x01: return "Help";
        case 0x02: return "Airship";
        case 0x03: return "Hammer Bro";
        case 0x04: return "Boomerang Bro";
        case 0x05: return "Sledge Bro";
        case 0x06: return "Fire Bro";
        case 0x07: return "Muncher";
        case 0x09: return "N-Spade";
        case 0x0A: return "Toad House";
        case 0x0B: return "Coin Ship";
        case 0x0D: return "Boat";
        case 0x0E: return "Tank";
        case 0x0F: return "Battleship";
        default: return nullptr;
    }
}

// "1-1", with The Lost Levels' worlds 10-13 as A-D.
std::string LevelName(uint8_t game, const Randomizer::LevelEntry& entry) {
    std::string world = std::to_string(entry.world + 1);
    if (game == 1 && entry.world >= 9) world = std::string(1, static_cast<char>('A' + entry.world - 9));
    return world + "-" + std::to_string(entry.level + 1);
}

// What Packs::ParsePlaySpec takes for a catalogue level: SMB3's by its map
// panel, the others by world and level.
std::string PlaySpecFor(const EditorGame& game, const Randomizer::LevelEntry& entry) {
    if (game.index == 3) {
        char text[24];
        std::snprintf(text, sizeof text, "smb3:#%04X", entry.id);
        return text;
    }
    return std::string(game.spec) + ":" + LevelName(game.index, entry);
}

const char* KindName(const Randomizer::LevelEntry& entry) {
    switch (entry.kind) {
        case Randomizer::LevelKind::MidBoss: return "fortress";
        case Randomizer::LevelKind::WorldBoss: return entry.theme == Randomizer::Theme::Castle ? "castle" : "boss";
        default: break;
    }
    switch (entry.theme) {
        case Randomizer::Theme::Underground: return "underground";
        case Randomizer::Theme::Underwater: return "underwater";
        case Randomizer::Theme::Athletic: return "athletic";
        case Randomizer::Theme::Castle: return "castle";
        default: return "overworld";
    }
}

const char* ResultName(Games::ForeignResult result) {
    switch (result) {
        case Games::ForeignResult::Cleared: return "Cleared";
        case Games::ForeignResult::ClearedBoss: return "Cleared (boss)";
        case Games::ForeignResult::Died: return "Died";
        case Games::ForeignResult::Quit: return "Quit";
        default: return "?";
    }
}

// The power-ups a start can give, by the game's own number
// (ForeignPlayer::powerUp: SMB1/SMBLL $0756, SMB3 $0747).
std::vector<const char*> PowerUpNames(const EditorGame& game) {
    if (game.index == 3) return {"Small", "Super", "Fire", "Raccoon", "Frog", "Tanooki", "Hammer"};
    if (game.index == 2) return {"(none kept)"}; // (SMB2's hearts are the level's own)
    return {"Small", "Super", "Fire"};
}

// RAM_SMAS_Global_CurrentGameX2 for an editor game.
uint8_t GameX2(const EditorGame& game) {
    return static_cast<uint8_t>((game.index + 1) * 2);
}

// The test toggles (E1 step 2).
struct TestToggles {
    int character = 0; // 0 Mario, 1 Luigi (SMB2: 2 Toad, 3 Peach)
    int powerUp = 0;   // PowerUpNames' index, clamped to the game's
    bool star = false;
    bool invincible = false;
};

// A canvas as a 24-bit .bmp, bottom row first (the self-test's dump).
void WriteBmp(const std::string& path, const Editor::LevelCanvas& canvas) {
    const int w = canvas.Width(), h = canvas.height;
    const int rowBytes = (w * 3 + 3) & ~3;
    const uint32_t size = 54u + static_cast<uint32_t>(rowBytes * h);
    std::vector<uint8_t> out(size, 0);
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) out[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, size);
    put32(10, 54);
    put32(14, 40);
    put32(18, static_cast<uint32_t>(w));
    put32(22, static_cast<uint32_t>(h));
    out[26] = 1;
    out[28] = 24;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint32_t px = canvas.rgba[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            const size_t at = 54u + static_cast<size_t>(h - 1 - y) * static_cast<size_t>(rowBytes) + static_cast<size_t>(x) * 3u;
            out[at] = static_cast<uint8_t>(px >> 16);
            out[at + 1] = static_cast<uint8_t>(px >> 8);
            out[at + 2] = static_cast<uint8_t>(px);
        }
    }
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
}

struct TestLine {
    std::string level;
    Games::ForeignResult result;
    double seconds;
};

// "Open in the port" (E1 step 5): SMASPort beside the editor, playing `spec`
// (Packs/PlaySpec.h's forms, or level:<name>) -- from the pack in `packFolder`
// when there is one, as its absolute path, since the port may take another
// folder as its working directory (Platform/DataRoot.h).
std::vector<std::string> PortCommand(const std::string& exe, const std::string& packFolder, const std::string& spec) {
    std::vector<std::string> args{exe};
    if (!packFolder.empty()) {
        std::error_code ec;
        const std::filesystem::path absolute = std::filesystem::absolute(packFolder, ec);
        const std::u8string u8 = (ec ? std::filesystem::path(packFolder) : absolute).u8string();
        args.insert(args.end(), {"--pack", std::string(u8.begin(), u8.end())});
    }
    args.insert(args.end(), {"--play", spec});
    return args;
}

// The port's executable, beside the editor's.
std::string PortExecutable() {
    const char* base = SDL_GetBasePath();
#ifdef _WIN32
    return std::string(base ? base : "") + "SMASPort.exe";
#else
    return std::string(base ? base : "") + "SMASPort";
#endif
}

// `--smb3-sheets DIR` (E7 step 2): every object of every level tileset (1-14)
// drawn by the game's own loader, alone, for the catalogue to be named from.
// Each tileset is staged from one of its horizontal levels (Editor::
// StageSmb3), then every slot -- resizable (15 * bank + type - 1) and static
// (16 * bank + ID) -- is loaded at screen 0, column 4, row $12, after the
// level's own header with nothing else in it: at size 2 and 5, and a 4- or
// 5-byte object with its extra bytes 3 and 6 too. Its footprint is the cells
// that differ from the empty level's. Written: DIR/tTT_rXX.bmp / _sXX.bmp
// (the footprint at size 2, a cell around it) and DIR/catalog.json, a line
// a slot, with each load's footprint box (column, row, width, height).
int RunSmb3Sheets(std::optional<Games::SMAS::Cartridge>& cart, Platform::Machine& machine, const Platform::GameAssets& gameAssets,
                  const std::string& dir) {
    std::filesystem::create_directories(dir);
    std::ofstream json(dir + "/catalog.json");
    const std::vector<Packs::Smb3VanillaAreaRef> areas = Packs::Smb3VanillaAreas(machine.bus);
    int written = 0, failed = 0;
    for (uint8_t tileset = 1; tileset <= 0x0E; ++tileset) {
        const Packs::Smb3VanillaAreaRef* rep = nullptr;
        for (const Packs::Smb3VanillaAreaRef& a : areas) {
            if (!rep && a.tileset == tileset && (machine.bus.Read8(a.level + 8) & 0x10) == 0) rep = &a;
        }
        for (const Packs::Smb3VanillaAreaRef& a : areas) {
            if (!rep && a.tileset == tileset) rep = &a; // (tileset 8 has vertical levels alone)
        }
        if (!rep) {
            std::printf("tileset $%02X: no horizontal level to stage it from\n", tileset);
            continue;
        }
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        std::string error;
        const std::optional<Editor::Smb3Stage> stage = Editor::StageSmb3(*cart, machine, rep->level, rep->sprites, tileset, rep->world, error);
        if (!stage) {
            std::printf("tileset $%02X: not staged from $%06X: %s\n", tileset, rep->level, error.c_str());
            continue;
        }
        std::vector<uint8_t> header(stage->header.begin(), stage->header.end());
        header[6] = static_cast<uint8_t>((header[6] & 0xF0) | 0x01); // two screens
        header[8] = static_cast<uint8_t>(header[8] & ~0x10);         // horizontal
        std::vector<uint8_t> emptyLevel = header;
        emptyLevel.push_back(0xFF);
        const std::optional<Editor::Smb3Layout> empty = Editor::LoadSmb3Layout(*cart, machine, *stage, emptyLevel, error);
        if (!empty) {
            std::printf("tileset $%02X: the empty level does not load: %s\n", tileset, error.c_str());
            continue;
        }
        struct Box {
            int x = 0, y = 0, w = 0, h = 0, cells = 0;
        };
        auto footprint = [&](const Editor::Smb3Layout& l) {
            int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1, n = 0;
            for (int c = 0; c < l.Columns() && c < empty->Columns(); ++c) {
                for (int r = 0; r < l.Rows() && r < empty->Rows(); ++r) {
                    if (l.At(c, r) == empty->At(c, r)) continue;
                    ++n;
                    x0 = std::min(x0, c), y0 = std::min(y0, r), x1 = std::max(x1, c), y1 = std::max(y1, r);
                }
            }
            return n ? Box{x0, y0, x1 - x0 + 1, y1 - y0 + 1, n} : Box{};
        };
        auto load = [&](uint8_t b0, uint8_t id, uint8_t extra, std::optional<Editor::Smb3Layout>& out, std::string& why) {
            std::vector<uint8_t> bytes = header;
            bytes.insert(bytes.end(), {b0, 0x04, id});
            const size_t n = Packs::Smb3ObjectSize(tileset, b0, id);
            for (size_t k = 3; k < n; ++k) bytes.push_back(extra);
            bytes.push_back(0xFF);
            out = Editor::LoadSmb3Layout(*cart, machine, *stage, bytes, why);
            return n;
        };
        auto boxText = [](const Box& b) {
            char t[48];
            std::snprintf(t, sizeof t, "[%d,%d,%d,%d,%d]", b.x, b.y, b.w, b.h, b.cells);
            return std::string(t);
        };
        for (int kind = 0; kind < 2; ++kind) {
            for (uint8_t bank = 0; bank < 7; ++bank) {
                for (int k = kind == 0 ? 1 : 0; k < (kind == 0 ? 16 : 16); ++k) {
                    const uint8_t b0 = static_cast<uint8_t>(bank << 5 | 0x12);
                    const uint8_t idAt2 = kind == 0 ? static_cast<uint8_t>(k << 4 | 2) : static_cast<uint8_t>(k);
                    const int index = kind == 0 ? 15 * bank + k - 1 : 16 * bank + k;
                    std::optional<Editor::Smb3Layout> at2, at5, wide;
                    std::string why;
                    const size_t n = load(b0, idAt2, 3, at2, why);
                    char name[32];
                    std::snprintf(name, sizeof name, "t%02X_%c%02X", tileset, kind == 0 ? 'r' : 's', index);
                    if (!at2) {
                        ++failed;
                        json << "{\"tileset\":" << int(tileset) << ",\"slot\":\"" << name << "\",\"index\":" << index << ",\"kind\":\""
                             << (kind == 0 ? "resizable" : "static") << "\",\"error\":\"" << why << "\"}\n";
                        continue;
                    }
                    const Box b2 = footprint(*at2);
                    Box b5{}, bw{};
                    if (kind == 0) {
                        std::string w5;
                        load(b0, static_cast<uint8_t>(k << 4 | 5), 3, at5, w5);
                        if (at5) b5 = footprint(*at5);
                    }
                    if (n > 3) {
                        std::string ww;
                        load(b0, idAt2, 6, wide, ww);
                        if (wide) bw = footprint(*wide);
                    }
                    json << "{\"tileset\":" << int(tileset) << ",\"slot\":\"" << name << "\",\"index\":" << index << ",\"kind\":\""
                         << (kind == 0 ? "resizable" : "static") << "\",\"bytes\":" << n << ",\"size2\":" << boxText(b2)
                         << ",\"size5\":" << boxText(b5) << ",\"extra6\":" << boxText(bw);
                    // The metatile at its place, and what a head gets from it.
                    const uint16_t tile = at2->At(4, 0x12);
                    json << ",\"tile\":" << tile << ",\"reward\":"
                         << (tile < 0x100 ? Packs::Smb3TileReward(machine.bus, static_cast<uint8_t>(tile)) : -1) << "}\n";
                    if (b2.cells == 0) continue;
                    const int w = std::min(b2.w + 2, 18), h = std::min(b2.h + 2, 16);
                    const Editor::LevelCanvas picture = Editor::RenderSmb3Cells(*at2, *stage, machine.bus, b2.x - 1, b2.y - 1, w, h);
                    Editor::LevelCanvas cropped;
                    cropped.screens = picture.screens;
                    cropped.height = picture.height;
                    cropped.rgba = picture.rgba;
                    WriteBmp(dir + "/" + name + ".bmp", cropped);
                    ++written;
                }
            }
        }
        // In context: every object of every horizontal vanilla area in this
        // tileset, its footprint being what the area loses without it (the
        // same load with the object's bytes taken out). A slot that loops on
        // the made-up level above is measured here, and each slot's first
        // use is pictured in its area (tTT_rXX_ctx.bmp).
        int contexts = 0;
        std::set<std::pair<int, int>> pictured;
        for (const Packs::Smb3VanillaAreaRef& a : areas) {
            if (a.tileset != tileset) continue;
            Packs::Smb3Area area;
            const size_t length = Packs::Smb3LevelLength(machine.bus, a.level, tileset);
            for (size_t k = 0; k < length; ++k) area.level.push_back(machine.bus.Read8(a.level + static_cast<uint32_t>(k)));
            area.sprites = {0x00, 0xFF};
            std::string why;
            const std::optional<Packs::Smb3AreaData> data = Packs::DecodeSmb3Area(area, tileset, why);
            if (!data) continue;
            // A group entered on screen 0 switches the tileset for the stream: its
            // objects are the switched-to set's. A vertical level (or a picture
            // past the horizontal reader) is measured on the raw layout alone.
            const uint8_t setTileset = data->group && ((*data->group)[0] & 0x0F) == 0 ? (*data->group)[2] : tileset;
            std::vector<uint8_t> wholeRaw;
            const std::optional<Editor::Smb3Layout> whole = Editor::LoadSmb3Layout(*cart, machine, *stage, area.level, error, &wholeRaw);
            if (wholeRaw.empty()) continue; // (the loader stopped)
            for (size_t i = 0; i < data->objects.size(); ++i) {
                const Packs::Smb3Object& o = data->objects[i];
                if (o.IsExit()) continue;
                Packs::Smb3AreaData without = *data;
                without.objects.erase(without.objects.begin() + static_cast<ptrdiff_t>(i));
                std::vector<uint8_t> lessRaw;
                const std::optional<Editor::Smb3Layout> less =
                    Editor::LoadSmb3Layout(*cart, machine, *stage, without.LevelBytes(), error, &lessRaw);
                if (lessRaw.empty()) continue;
                int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1, n = 0;
                if (whole && less && less->screens == whole->screens) {
                    for (int c = 0; c < whole->Columns(); ++c) {
                        for (int row = 0; row < whole->Rows(); ++row) {
                            if (whole->At(c, row) == less->At(c, row)) continue;
                            ++n;
                            x0 = std::min(x0, c), y0 = std::min(y0, row), x1 = std::max(x1, c), y1 = std::max(y1, row);
                        }
                    }
                } else {
                    for (size_t k = 0; k < wholeRaw.size(); ++k) n += wholeRaw[k] != lessRaw[k];
                    x0 = y0 = 0, x1 = y1 = -1; // (no box: the picture needs the horizontal reader)
                }
                const bool isStatic = !o.Resizable();
                const int index = o.Index();
                const bool vertical = data->Vertical();
                const int anchorColumn = o.CellColumn(vertical), anchorRow = o.CellRow(vertical);
                const uint16_t tile =
                    whole && anchorColumn < whole->Columns() && anchorRow < whole->Rows() ? whole->At(anchorColumn, anchorRow) : 0;
                char name[32];
                std::snprintf(name, sizeof name, "t%02X_%c%02X", setTileset, isStatic ? 's' : 'r', index);
                json << "{\"tileset\":" << int(setTileset) << ",\"slot\":\"" << name << "\",\"index\":" << index << ",\"kind\":\""
                     << (isStatic ? "static" : "resizable") << "\",\"context\":\"" << std::hex << a.level << std::dec << "\",\"bytes\":"
                     << o.b.size() << ",\"box\":[" << (n ? x0 : 0) << "," << (n ? y0 : 0) << "," << (n ? x1 - x0 + 1 : 0) << ","
                     << (n ? y1 - y0 + 1 : 0) << "," << n << "],\"anchor\":[" << anchorColumn << "," << anchorRow << "],\"tile\":" << tile
                     << "}\n";
                ++contexts;
                if (n == 0 || !whole || x1 < 0 || setTileset != tileset || !pictured.insert({isStatic ? 1 : 0, index}).second) continue;
                const int w = std::min(x1 - x0 + 5, 20), h = std::min(y1 - y0 + 5, 16);
                const Editor::LevelCanvas picture = Editor::RenderSmb3Cells(*whole, *stage, machine.bus, x0 - 2, y0 - 2, w, h);
                WriteBmp(dir + "/" + name + "_ctx.bmp", picture);
            }
        }
        std::printf("tileset $%02X: staged from $%06X; %d objects measured in their areas\n", tileset, rep->level, contexts);
        std::fflush(stdout);
        Packs::ClearExpansion(machine.bus);
    }
    std::printf("--smb3-sheets: %d pictures, %d slots the loader stopped on\n", written, failed);
    return 0;
}

// A generated stand-in for an SMW Central ExGFX ground set (E6): 128 4bpp
// tiles of the editor's own making and a 256-colour .mw3 palette, for the
// checks and `--make-exgfx` (the repo ships none of SMW's).
std::vector<uint8_t> SampleExGfx() {
    std::vector<uint8_t> tiles(128 * 32);
    for (int t = 0; t < 128; ++t) {
        std::array<uint8_t, 64> px{};
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const int edge = (y == 0 || x == 0) ? 8 : 0;
                px[static_cast<size_t>(y * 8 + x)] = static_cast<uint8_t>(std::min(15, 1 + ((x ^ y ^ t) & 7) + edge));
            }
        }
        Packs::EncodeTile(px, 4, tiles.data() + t * 32);
    }
    return tiles;
}
std::vector<uint8_t> SamplePaletteMw3() {
    std::vector<uint8_t> mw3(514, 0);
    for (int i = 0; i < 257; ++i) {
        const int r = i / 16, c = i % 16;
        const uint16_t colour = static_cast<uint16_t>((c * 2 & 31) | (r * 2 & 31) << 5 | ((31 - c * 2) & 31) << 10);
        mw3[static_cast<size_t>(2 * i)] = static_cast<uint8_t>(colour), mw3[static_cast<size_t>(2 * i + 1)] = static_cast<uint8_t>(colour >> 8);
    }
    return mw3;
}

} // namespace

int main(int argc, char** argv) {
    // `--rom <path>`: import the assets from that ROM first when any are
    // missing, as the port's own `--rom` does.
    const char* romPathArg = nullptr;
    const char* canvasDumpDir = nullptr;
    const char* shotSpec = nullptr;
    const char* shotFile = nullptr;
    const char* smb3SheetsDir = nullptr; // --smb3-sheets DIR (E7 step 2)
    const char* uiShotFile = nullptr;
    std::string uiTab;
    int uiSelect = -1; // (-1: no --ui-select, the selection left as it opens)
    const char* uiPack = nullptr;
    int uiCopyWorld = -1;
    const char* uiScript = nullptr;
    std::string uiScriptShot; // the script's next picture
    bool selfTest = false;
    bool mapsOnly = false; // --self-test's map checks alone
    bool startOnly = false; // --self-test's E1 step 4-5 checks alone ("Play from here", the marks, the port)
    bool smb3Only = false;  // --self-test's E7 checks alone (the SMB3 level editor)
    bool smb2Only = false;  // --self-test's E8 checks alone (SMB2)
    bool e9Only = false;    // --self-test's E9 checks alone (tiles past VRAM)
    bool randomizerMaps = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--rom") == 0 && i + 1 < argc) romPathArg = argv[++i];
        else if (std::strcmp(argv[i], "--canvas-dump") == 0 && i + 1 < argc) canvasDumpDir = argv[++i];
        else if (std::strcmp(argv[i], "--self-test") == 0) selfTest = true;
        else if (std::strcmp(argv[i], "--maps-only") == 0) mapsOnly = true;
        else if (std::strcmp(argv[i], "--start-only") == 0) startOnly = true;
        else if (std::strcmp(argv[i], "--smb3-only") == 0) smb3Only = true;
        else if (std::strcmp(argv[i], "--smb2-only") == 0) smb2Only = true;
        else if (std::strcmp(argv[i], "--e9-only") == 0) e9Only = true;
        else if (std::strcmp(argv[i], "--randomizer-maps") == 0) randomizerMaps = true;
        else if (std::strcmp(argv[i], "--ui-shot") == 0 && i + 1 < argc) uiShotFile = argv[++i];
        else if (std::strcmp(argv[i], "--ui-tab") == 0 && i + 1 < argc) uiTab = argv[++i];
        else if (std::strcmp(argv[i], "--ui-select") == 0 && i + 1 < argc) uiSelect = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--ui-pack") == 0 && i + 1 < argc) uiPack = argv[++i];
        else if (std::strcmp(argv[i], "--ui-copy-world") == 0 && i + 1 < argc) uiCopyWorld = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--ui-script") == 0 && i + 1 < argc) uiScript = argv[++i];
        else if (std::strcmp(argv[i], "--smb3-sheets") == 0 && i + 1 < argc) smb3SheetsDir = argv[++i];
        else if (std::strcmp(argv[i], "--make-exgfx") == 0 && i + 1 < argc) {
            // The generated ground set (SampleExGfx) as files: raw, LC_LZ2 and
            // its .mw3 palette.
            const std::filesystem::path dir = argv[++i];
            std::filesystem::create_directories(dir);
            const std::vector<uint8_t> raw = SampleExGfx(), lz = Packs::EncodeLz2Literal(raw), pal = SamplePaletteMw3();
            std::ofstream(dir / "ground.bin", std::ios::binary).write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
            std::ofstream(dir / "ground_lz2.bin", std::ios::binary).write(reinterpret_cast<const char*>(lz.data()), static_cast<std::streamsize>(lz.size()));
            std::ofstream(dir / "ground.mw3", std::ios::binary).write(reinterpret_cast<const char*>(pal.data()), static_cast<std::streamsize>(pal.size()));
            std::printf("wrote %s: ground.bin, ground_lz2.bin, ground.mw3\n", dir.string().c_str());
            return 0;
        }
        else if (std::strcmp(argv[i], "--shot") == 0 && i + 2 < argc) {
            shotSpec = argv[++i];
            shotFile = argv[++i];
        }
    }
    // A portable build's runtime files go beside the executable.
    Platform::EnterDataRoot({&romPathArg, &canvasDumpDir, &shotFile, &uiShotFile, &uiPack, &uiScript, &smb3SheetsDir});

    Platform::HostWindow host;
    const char* title = randomizerMaps ? "SMAS Level Editor v" SMASPORT_VERSION " - the randomizer's maps (internal)"
                                       : "SMAS Level Editor v" SMASPORT_VERSION;
    if (!host.Open(title, 1440, 840, selfTest || shotSpec || uiShotFile || uiScript || smb3SheetsDir)) {
        return 1;
    }
    SDL_GL_SetSwapInterval(1); // vsync paces the loop; the game keeps its own clock below
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // a fixed layout: nothing to remember
    ImGui::StyleColorsDark();

    Platform::Machine machine;
    machine.bus.AllocateSRAM(0x2000); // never saved: a test puts back what it changes anyway
    Assets::AssetStore assets("Assets");
    Platform::GameAssets gameAssets;
    std::string assetsError;
    if (romPathArg && !assets.MissingEntries().empty()) {
        for (const std::string& message : Assets::ImportRomFile(romPathArg, assets.Root()).messages) {
            SDL_Log("Import ROM: %s", message.c_str());
        }
    }
    const bool assetsReady = Platform::LoadGameAssets(assets, machine, gameAssets, assetsError);
    std::optional<Games::SMAS::Cartridge> cart;
    if (assetsReady) {
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame(); // a frame of the shell, as the port's cartridge has had before a test
    } else {
        SDL_Log("Assets not ready: %s", assetsError.c_str());
    }

    Platform::AudioOut audio;
    if (!selfTest && !shotSpec && !uiShotFile && !uiScript && !smb3SheetsDir) audio.Open();
    Platform::PictureTexture picture;
    picture.Create();
    std::array<uint32_t, Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight> framebuffer{};

    int gameTab = 0;
    int selected = 0;               // in Randomizer::Levels(kGames[gameTab].index)
    bool playing = false;           // the viewport shows the game and the pads drive it
    std::string playingName;        // "SMB1 1-2"
    std::optional<Games::ForeignRequest> playingRequest;
    bool playingCampaign = false; // PlayCampaign: a game's own run, not a test start
    const EditorGame* playingGame = nullptr;
    std::vector<TestLine> results;  // newest last
    std::string status;
    TestToggles toggles;
    bool levelFrameRan = false;     // this frame, from SMB3's debug frame hook (PlayerInNormalPlay)

    // The canvas of the selected level (Editor/Canvas.h): a texture a screen,
    // built when the selection changes while not playing.
    std::optional<Editor::LevelCanvas> canvas;
    std::vector<uint64_t> canvasScreens;
    int canvasKey = -1; // gameTab << 16 | selected, of what `canvas` shows
    std::string canvasNote;
    int zoom = 0;       // 0: fit the height
    bool screenEdges = true; // the maps tab: where the screens meet (Editor::DrawScreenEdges)
    // The "maps" tab: what the selected map's canvas has besides its picture,
    // and the panel picked on it (an index in Randomizer::Levels(3), or -1).
    std::optional<Editor::MapCanvas> map;
    int mapPanel = -1;
    // The pack being edited (E2 step 5), and the folder it lives in.
    std::optional<Packs::Pack> pack;
    std::string packFolder = "Packs/my-maps";
    std::string packStatus;
    std::array<std::optional<Editor::MapGraphics>, kMapWorlds> looks; // each world's, once needed
    // A pack map being played (step 6): the pack laid onto the machine, and
    // the map's index.
    std::shared_ptr<const Packs::Installed> playPack;
    // A cartridge level in play: the pack's music for its areas (E4) -- the
    // pack's music files and choices alone, so no level of it is laid out.
    std::shared_ptr<const Packs::Installed> musicPack;
    int playMap = -1;
    // The tests' results on the canvas (E1 step 4): each level's marks by its
    // key (a catalogue level's play spec; "pack:" and a pack level's name),
    // kept until the level is edited. The player is followed through the test
    // in play: his last position in normal play is where its end is marked.
    std::map<std::string, std::vector<Editor::TestMark>> marks;
    std::string playingKey; // the marks' key of the level under test ("": a map, a campaign)
    std::optional<Editor::PlayerSpot> lastSpot;
    int lastSpotBottom = 240; // the height of the canvas lastSpot is on (a pit's fall ends below it)
    // SMB1/SMBLL: the area byte ($0750) as the area now played was loaded --
    // read when its object stream's address changes, before the sprite list
    // can write a pipe's destination there -- for a pack level's marks, which
    // the level editor shows by area byte (the pack's areas are laid out at
    // other addresses there).
    uint32_t smbStream = 0;
    std::optional<uint32_t> smb3StartArea; // a pack SMB3 level's test: the area it started in (its marks' area 0)
    int smbAreaByte = -1;
    uint32_t canvasArea = 0;          // the area the catalogue canvas shows (Editor::PlayerSpot::area)
    std::vector<int> canvasStartScreens; // and, an SMB1/SMBLL level's, the screens a start can use (Packs::SmbStartScreens)
    int playFromX = 0, playFromY = 0; // the canvas's right-click, for its menu
    auto PackLevelKey = [&](int index) {
        return pack && index >= 0 && index < static_cast<int>(pack->levels.size())
                   ? "pack:" + pack->levels[static_cast<size_t>(index)].name
                   : std::string();
    };
    // "Play from here": a start at canvas pixel (x, y), the bottom of the
    // square clicked (ForeignStart::startHere).
    using Spot = std::optional<std::pair<int, int>>;
    auto StartFrom = [](Games::ForeignRequest& request, const Spot& from) {
        if (!from) return;
        request.start.startHere = true;
        request.start.startX = static_cast<uint16_t>(std::max(0, from->first));
        request.start.startY = static_cast<uint16_t>(std::max(0, Editor::StartYForFeet(request.gameX2, from->second)));
    };
    auto FromText = [](const Spot& from, bool vertical) {
        return from ? " from screen " + std::to_string(vertical ? from->second / Editor::LevelCanvas::kVerticalScreenHeight
                                                                 : from->first / Editor::LevelCanvas::kScreenWidth)
                    : std::string();
    };
    // An SMB1/SMBLL start's X moved back to the last screen at or before it
    // that a start can use (Packs::SmbStartScreens; `screens` empty: any X).
    auto SnapStartX = [](const std::vector<int>& screens, int x) {
        if (screens.empty()) return x;
        const int clicked = x / Editor::LevelCanvas::kScreenWidth;
        const int screen = Packs::SmbStartScreenAtOrBefore(screens, clicked);
        return screen == clicked ? x : screen * Editor::LevelCanvas::kScreenWidth;
    };

    // The toggles into a start: who plays, his power-up, the star.
    auto ApplyToggles = [&](const EditorGame& game, Games::ForeignStart& start) {
        start.player.character = static_cast<uint8_t>(std::min(toggles.character, game.index == 2 ? 3 : 1));
        start.player.powerUp = static_cast<uint8_t>(
            std::clamp(toggles.powerUp, 0, static_cast<int>(PowerUpNames(game).size()) - 1));
        start.star = toggles.star;
    };

    auto Play = [&](const EditorGame& game, const Randomizer::LevelEntry& entry, const Spot& from = std::nullopt) {
        if (!cart) return;
        std::string error;
        std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(PlaySpecFor(game, entry), error);
        if (!request) {
            status = "Can't play it: " + error;
            return;
        }
        ApplyToggles(game, request->start);
        StartFrom(*request, from);
        musicPack.reset();
        if (pack && (!pack->areaMusic.empty() || !pack->areaReskins.empty())) {
            Packs::Pack music;
            music.id = pack->id;
            music.musicFiles = pack->musicFiles;
            music.areaMusic = pack->areaMusic;
            music.reskins = pack->reskins;
            music.areaReskins = pack->areaReskins;
            Packs::ClearExpansion(machine.bus);
            musicPack = Packs::Installed::Install(music, machine.bus, error, &assets);
        }
        cart->StartTestLevel(request->gameX2, request->start);
        playingRequest = request;
        playingGame = &game;
        playingName = std::string(game.spec) + " " + LevelName(game.index, entry) + FromText(from, canvas && canvas->vertical);
        playingKey = PlaySpecFor(game, entry);
        lastSpot.reset();
        smbStream = 0;
        smb3StartArea.reset();
        playing = true;
        status.clear();
    };
    // Again, with the toggles as they are now.
    auto Retry = [&]() {
        if (!cart || !playingRequest || !playingGame) return;
        ApplyToggles(*playingGame, playingRequest->start);
        cart->StartTestLevel(playingRequest->gameX2, playingRequest->start);
        lastSpot.reset();
        smbStream = 0;
        smb3StartArea.reset();
    };
    // Back to editing: the test dropped with a fresh power-on, so nothing of
    // it carries into the next.
    auto StopPlaying = [&]() {
        playing = false;
        playingCampaign = false;
        playingKey.clear();
        lastSpot.reset();
        if (musicPack) {
            Packs::ClearExpansion(machine.bus);
            musicPack.reset();
        }
        if (playPack) {
            // The pack off the machine (the map's ROM view goes with SMB3's module).
            Packs::ClearExpansion(machine.bus);
            playPack.reset();
            playMap = -1;
        }
        if (cart) {
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
        }
    };

    // E6: the reskin a cartridge level's canvas is drawn with -- the remap
    // view's draft while it is open on that level (`reskinSpec`), else the
    // pack's own for the level's areas.
    std::string reskinSpec;
    Games::ReskinPatches reskinDraft;
    // Every game's areas given `smb` / `smb3` as their reskin, before each
    // frame of a canvas or a capture.
    auto SetReskinOptions = [&](const Games::SmbAreaReskin& smb1, const Games::SmbAreaReskin& smbll, const Games::Smb3AreaReskin& smb3,
                                const Games::Smb2AreaReskin& smb2 = nullptr) {
        Games::SMB1::Game::Options o1;
        o1.areaReskin = smb1;
        cart->Smb1().SetOptions(o1);
        Games::SMBLL::Game::Options o2;
        o2.areaReskin = smbll;
        cart->Smbll().SetOptions(o2);
        Games::SMB3::Game::Options o3;
        o3.areaReskin = smb3;
        cart->Smb3().SetOptions(o3);
        Games::SMB2U::Game::Options o4;
        o4.areaReskin = smb2;
        cart->Smb2u().SetOptions(o4);
    };
    auto OneReskin = [&](const Games::ReskinPatches& reskin) {
        SetReskinOptions([reskin](const Games::SmbAreaQuery&) { return reskin; }, [reskin](const Games::SmbAreaQuery&) { return reskin; },
                         [reskin](uint32_t) { return reskin; }, [reskin](uint16_t) { return reskin; });
    };

    // The canvas of `game`'s level `entry`, on the machine (a power-on after).
    auto BuildCanvas = [&](const EditorGame& game, const Randomizer::LevelEntry& entry) -> std::optional<Editor::LevelCanvas> {
        if (!cart) return std::nullopt;
        std::string error;
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(PlaySpecFor(game, entry), error);
        std::optional<Editor::LevelCanvas> built;
        std::function<void()> eachFrame;
        std::shared_ptr<const Packs::Installed> skins;
        if (!reskinSpec.empty() && reskinSpec == PlaySpecFor(game, entry)) {
            const Games::ReskinPatches draft = reskinDraft;
            eachFrame = [&, draft] { OneReskin(draft); };
        } else if (pack && !pack->areaReskins.empty()) {
            Packs::Pack skinsOnly;
            skinsOnly.id = pack->id;
            skinsOnly.reskins = pack->reskins;
            skinsOnly.areaReskins = pack->areaReskins;
            std::string why;
            Packs::ClearExpansion(machine.bus);
            skins = Packs::Installed::Install(skinsOnly, machine.bus, why, &assets);
            if (skins) {
                eachFrame = [&, skins] {
                    SetReskinOptions(skins->SmbReskin(Packs::Game::Smb1), skins->SmbReskin(Packs::Game::Smbll), skins->Smb3Reskin(), skins->Smb2Reskin());
                };
            }
        }
        if (request) built = Editor::BuildCanvas(*cart, machine, request->gameX2, request->start, error, eachFrame);
        // The area it shows, as the marks name theirs (the game is still in it).
        const std::optional<Editor::PlayerSpot> spot =
            built ? Editor::PlayerSpotNow(request->gameX2, machine.bus.Wram()) : std::nullopt;
        canvasArea = spot ? spot->area : 0;
        // The screens its start area can be started on, from the cartridge's own bytes.
        canvasStartScreens.clear();
        if (game.index <= 1) {
            const Packs::Game g = game.index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1;
            const std::optional<uint8_t> index = Packs::SmbLevelIndexOfShown(machine.bus, g, entry.world, entry.level);
            const std::optional<Packs::SmbArea> area =
                index ? Packs::SmbVanillaArea(machine.bus, g, Packs::SmbEntryArea(machine.bus, g, entry.world, *index) & 0x7F, entry.world)
                      : std::nullopt;
            std::string why;
            const std::optional<Packs::SmbAreaData> data = area ? Packs::DecodeSmbArea(*area, why) : std::nullopt;
            if (data) canvasStartScreens = Packs::SmbStartScreens(*data);
        }
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        if (skins) Packs::ClearExpansion(machine.bus);
        canvasNote = built ? std::string() : error;
        return built;
    };
    // World `world`'s map canvas, the same way.
    auto BuildMap = [&](int world) -> std::optional<Editor::MapCanvas> {
        if (!cart) return std::nullopt;
        std::string error;
        std::optional<Editor::MapCanvas> built = Editor::BuildMapCanvas(*cart, machine, static_cast<uint8_t>(world), error);
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        canvasNote = built ? std::string() : error;
        return built;
    };
    // World `world`'s map graphics (Editor::MapGraphics), the same way.
    auto CaptureLook = [&](int world) -> std::optional<Editor::MapGraphics> {
        if (!cart) return std::nullopt;
        std::string error;
        std::optional<Editor::MapGraphics> look = Editor::CaptureMapGraphics(*cart, machine, static_cast<uint8_t>(world), error);
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        return look;
    };
    // The music pickers (E4 step 5): a choice resolved as the game would play
    // it, and the preview that plays it while nothing else is.
    Editor::MusicPreview preview;
    Packs::MusicCache musicCache;
    Editor::MusicPickerHost musicHost{nullptr,
                                      [&](const Packs::MusicChoice& choice)
                                          -> std::optional<Soup::Audio::ISongProvider::SongReplacement> {
                                          if (!pack) return std::nullopt;
                                          return Packs::ResolveMusic(*pack, choice, &assets, musicCache);
                                      },
                                      &preview};
    // The map editor, drawing with each world's graphics as it first needs them.
    Editor::MapEditor mapEditor({[&](int world) -> const Editor::MapGraphics* {
                                     if (world < 0 || world >= kMapWorlds || playing) return nullptr;
                                     if (!looks[static_cast<size_t>(world)]) looks[static_cast<size_t>(world)] = CaptureLook(world);
                                     return looks[static_cast<size_t>(world)] ? &*looks[static_cast<size_t>(world)] : nullptr;
                                 },
                                 &machine.bus, [&](int m) { selected = kPackMapBase + m; }, musicHost, randomizerMaps});
    // The SMB1 / The Lost Levels level editor (E5 step 2): an area drawn by
    // the game from its own bytes, the machine put back after. An edit clears
    // the level's test marks; a right-click plays it from there (E1 step 4).
    std::function<void(int, const Spot&, int)> playPackLevel; // PlayPackLevel, below (the level, the spot, its area)
    // The SMB1 / The Lost Levels palette's pictures: the objects laid out a
    // page apart (from page 1, 28 to an area) in areas with `area`'s header,
    // drawn by the game (BuildSmbAreaCanvas) and each cut out by its box.
    // Rows $D and $E -- page skips, area commands, terrain and scenery --
    // have no picture.
    auto SmbPalettePictures = [&](Packs::Game game, const Packs::SmbArea& area, uint8_t world, const std::vector<Packs::SmbObject>& objects) {
        std::vector<Editor::PalettePicture> out(objects.size());
        if (!cart || playing) return out;
        std::string why;
        const std::optional<Packs::SmbAreaData> base = Packs::DecodeSmbArea(area, why);
        if (!base) return out;
        std::vector<size_t> todo;
        for (size_t i = 0; i < objects.size(); ++i) {
            if (objects[i].Row() != 0x0D && objects[i].Row() != 0x0E) todo.push_back(i);
        }
        constexpr size_t kPerArea = 28;
        for (size_t first = 0; first < todo.size(); first += kPerArea) {
            Packs::SmbAreaData d = *base;
            d.objects.clear();
            d.sprites.clear();
            std::vector<size_t> placed;
            for (size_t k = first; k < todo.size() && k < first + kPerArea; ++k) {
                Packs::SmbObject o = objects[todo[k]];
                Packs::SmbPlace(o, (1 + static_cast<int>(k - first)) * 16 + 4, o.Row() == 0x0F ? o.b[1] >> 4 : o.Row());
                d.objects.push_back(o);
                placed.push_back(todo[k]);
            }
            d.Repage();
            Packs::SmbArea a = area;
            a.objects = d.ObjectBytes();
            a.sprites = d.SpriteBytes();
            std::string error;
            const std::optional<Editor::LevelCanvas> canvas = Editor::BuildSmbAreaCanvas(*cart, machine, game, a, world, error);
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            if (!canvas) continue;
            for (size_t j = 0; j < placed.size() && j < d.objects.size(); ++j) {
                const Editor::LevelEditor::Box b = Editor::LevelEditor::ObjectBox(game, d.objects[j]);
                out[placed[j]] = Editor::CutPicture(*canvas, b.x - 8, b.y - 8, b.w + 16, b.h + 16);
            }
        }
        return out;
    };
    // A pack area's reskin, by the name it gives (the canvases draw it).
    auto PackReskin = [&](const std::string& name) -> Games::ReskinPatches {
        const Packs::Reskin* r = pack && !name.empty() ? pack->FindReskin(name) : nullptr;
        return r ? Packs::BuildReskinPatches(*r) : nullptr;
    };
    Editor::LevelEditor levelEditor({[&](Packs::Game game, const Packs::SmbArea& area, uint8_t world,
                                         std::string& error) -> std::optional<Editor::LevelCanvas> {
        if (!cart || playing) {
            error = "the game is busy";
            return std::nullopt;
        }
        std::optional<Editor::LevelCanvas> built = Editor::BuildSmbAreaCanvas(*cart, machine, game, area, world, error, PackReskin(area.reskin));
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        Packs::ClearExpansion(machine.bus); // (the area's scratch bytes)
        return built;
    },
                                     [&] {
                                         mapEditor.MarkDirty();
                                         marks.erase(PackLevelKey(levelEditor.Level()));
                                     },
                                     [&](int level, int x, int y) {
                                         if (playPackLevel) playPackLevel(level, Spot{{x, y}}, 0);
                                     },
                                     [&](ImDrawList* draw, ImVec2 origin, float scale, uint8_t areaByte) {
                                         const auto it = marks.find(PackLevelKey(levelEditor.Level()));
                                         if (it != marks.end()) Editor::DrawTestMarks(draw, origin, scale, it->second, areaByte & 0x7Fu);
                                     },
                                     [&](Packs::Game game, const Packs::SmbArea& area, uint8_t world, const std::vector<Packs::SmbObject>& objects) {
                                         return SmbPalettePictures(game, area, world, objects);
                                     }});
    // The SMB1 / The Lost Levels campaign editor (E5 step 3).
    // The SMB3 level editor (E7): an area drawn by the game from its own
    // bytes (Editor::BuildSmb3AreaCanvas), the machine put back after.
    // The palette's pictures: each object alone after the area's own header,
    // at screen 0, column 4, row $12, the cells it writes drawn (as
    // --smb3-sheets measures them).
    auto Smb3Pictures = [&](const Editor::Smb3Stage& stage, const std::vector<Packs::Smb3Object>& objects) {
        std::vector<Editor::Smb3Picture> out(objects.size());
        if (!cart || playing) return out;
        std::string error;
        std::vector<uint8_t> header(stage.header.begin(), stage.header.end());
        header[6] = static_cast<uint8_t>((header[6] & 0xF0) | 0x01); // two screens
        header[8] = static_cast<uint8_t>(header[8] & ~0x10);         // horizontal
        std::vector<uint8_t> emptyLevel = header;
        emptyLevel.push_back(0xFF);
        const std::optional<Editor::Smb3Layout> empty = Editor::LoadSmb3Layout(*cart, machine, stage, emptyLevel, error);
        for (size_t i = 0; i < objects.size() && empty; ++i) {
            Packs::Smb3Object o = objects[i];
            o.b[0] = static_cast<uint8_t>((o.b[0] & 0xE0) | 0x12);
            o.b[1] = 0x04;
            std::vector<uint8_t> bytes = header;
            bytes.insert(bytes.end(), o.b.begin(), o.b.end());
            bytes.push_back(0xFF);
            const std::optional<Editor::Smb3Layout> l = Editor::LoadSmb3Layout(*cart, machine, stage, bytes, error);
            if (!l) continue;
            int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
            for (int c = 0; c < l->Columns() && c < empty->Columns(); ++c) {
                for (int r = 0; r < l->Rows() && r < empty->Rows(); ++r) {
                    if (l->At(c, r) == empty->At(c, r)) continue;
                    x0 = std::min(x0, c), y0 = std::min(y0, r), x1 = std::max(x1, c), y1 = std::max(y1, r);
                }
            }
            if (x1 < 0) continue;
            const int w = std::min(x1 - x0 + 3, 18), h = std::min(y1 - y0 + 3, 16);
            const Editor::LevelCanvas picture = Editor::RenderSmb3Cells(*l, stage, machine.bus, x0 - 1, y0 - 1, w, h);
            Editor::Smb3Picture& p = out[i];
            p.w = w * 16, p.h = h * 16;
            p.rgba.resize(static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
            for (int y = 0; y < p.h; ++y) {
                std::copy_n(picture.rgba.begin() + static_cast<ptrdiff_t>(y) * picture.Width(), p.w,
                            p.rgba.begin() + static_cast<ptrdiff_t>(y) * p.w);
            }
        }
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        Packs::ClearExpansion(machine.bus);
        return out;
    };
    Editor::Smb3LevelEditor smb3Editor({[&](const Packs::Smb3Area& area, uint8_t tileset,
                                            std::string& error) -> std::optional<Editor::Smb3AreaCanvas> {
                                            if (!cart || playing) {
                                                error = "the game is busy";
                                                return std::nullopt;
                                            }
                                            Platform::PowerOnCartridge(machine, cart, gameAssets);
                                            cart->RunFrame();
                                            std::optional<Editor::Smb3AreaCanvas> built =
                                                Editor::BuildSmb3AreaCanvas(*cart, machine, area, tileset, error, PackReskin(area.reskin));
                                            Platform::PowerOnCartridge(machine, cart, gameAssets);
                                            cart->RunFrame();
                                            Packs::ClearExpansion(machine.bus); // (the area's scratch bytes)
                                            return built;
                                        },
                                        Smb3Pictures,
                                        [&] {
                                            mapEditor.MarkDirty();
                                            marks.erase(PackLevelKey(smb3Editor.Level()));
                                        },
                                        [&](int level, int area, int x, int y) {
                                            if (playPackLevel) playPackLevel(level, Spot{{x, y}}, area);
                                        },
                                        [&](ImDrawList* draw, ImVec2 origin, float scale, int area) {
                                            const auto it = marks.find(PackLevelKey(smb3Editor.Level()));
                                            if (it != marks.end()) Editor::DrawTestMarks(draw, origin, scale, it->second, static_cast<uint32_t>(area));
                                        }});
    // The SMB2 palette's pictures: the object bytes two to a page (columns 2
    // and 9, row 10; 20 to a sublevel) in a horizontal sublevel of ten pages
    // with `sublevel`'s header, drawn by the game (BuildSmb2AreaCanvas) and
    // each cut out by the cells its object pass wrote.
    auto Smb2PalettePictures = [&](const Packs::Level& level, int sublevel, const std::vector<uint8_t>& objects) {
        std::vector<Editor::PalettePicture> out(objects.size());
        if (!cart || playing || sublevel < 0 || sublevel >= static_cast<int>(level.smb2Areas.size())) return out;
        const Packs::Smb2Sublevel& area = level.smb2Areas[static_cast<size_t>(sublevel)];
        std::string why;
        const std::optional<Packs::Smb2AreaData> base = Packs::DecodeSmb2Area(area.level, area.enemies, level.smb2World, why);
        if (!base) return out;
        const uint8_t host = level.smb2Identity >= 0 ? static_cast<uint8_t>(level.smb2Identity) : Packs::Smb2NewLevelHost(level.smb2World);
        constexpr size_t kPerSublevel = 20;
        for (size_t first = 0; first < objects.size(); first += kPerSublevel) {
            Packs::Smb2AreaData d = *base;
            d.header[0] = static_cast<uint8_t>(d.header[0] | 0x80);                  // horizontal
            d.header[2] = static_cast<uint8_t>((d.header[2] & 0x0F) | (9 << 4));     // ten screens
            d.entries.clear();
            d.pages.assign(10, Packs::Smb2EnemyPage{});
            std::vector<size_t> order;
            for (size_t k = first; k < objects.size() && k < first + kPerSublevel; ++k) {
                const int slot = static_cast<int>(k - first);
                Packs::Smb2Entry e;
                e.b = {static_cast<uint8_t>(slot % 2 ? 9 : 2), objects[k]};
                if (Packs::Smb2DoorCarriesDestination(level.smb2World, objects[k])) e.b.insert(e.b.end(), {host, uint8_t{0x00}});
                e.at = (slot / 2) * Packs::kSmb2PageRows + 10;
                d.entries.push_back(e);
                order.push_back(k);
            }
            if (!d.Reposition(why)) continue;
            Packs::Level copy = level;
            copy.smb2Areas[static_cast<size_t>(sublevel)].level = d.LevelBytes();
            copy.smb2Areas[static_cast<size_t>(sublevel)].enemies = d.EnemyBytes();
            copy.smb2Areas[static_cast<size_t>(sublevel)].enemyTail.clear();
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            std::string error;
            const std::optional<Editor::Smb2AreaCanvas> canvas = Editor::BuildSmb2AreaCanvas(*cart, machine, copy, sublevel, error);
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            if (!canvas) continue;
            size_t j = 0;
            for (size_t i = 0; i < d.entries.size() && j < order.size(); ++i) {
                if (d.entries[i].IsCommand()) continue;
                const size_t k = order[j++];
                if (i >= canvas->entries.size() || canvas->entries[i].Empty()) continue;
                const Editor::Smb3Footprint& f = canvas->entries[i];
                out[k] = Editor::CutPicture(canvas->picture, f.x0 * 16 - 8, f.y0 * 16 - 8, (f.x1 - f.x0 + 1) * 16 + 16, (f.y1 - f.y0 + 1) * 16 + 16);
            }
        }
        return out;
    };
    // The SMB2 level editor (E8 step 4): a sublevel drawn by the game from the
    // level's own bytes, the machine put back after.
    Editor::Smb2LevelEditor smb2Editor({[&](const Packs::Level& level, int sublevel,
                                            std::string& error) -> std::optional<Editor::Smb2AreaCanvas> {
                                            if (!cart || playing) {
                                                error = "the game is busy";
                                                return std::nullopt;
                                            }
                                            Platform::PowerOnCartridge(machine, cart, gameAssets);
                                            cart->RunFrame();
                                            const std::string reskin = sublevel >= 0 && sublevel < static_cast<int>(level.smb2Areas.size())
                                                                           ? level.smb2Areas[static_cast<size_t>(sublevel)].reskin
                                                                           : std::string();
                                            std::optional<Editor::Smb2AreaCanvas> built =
                                                Editor::BuildSmb2AreaCanvas(*cart, machine, level, sublevel, error, PackReskin(reskin));
                                            Platform::PowerOnCartridge(machine, cart, gameAssets);
                                            cart->RunFrame();
                                            Packs::ClearExpansion(machine.bus); // (the level's bytes)
                                            return built;
                                        },
                                        [&] {
                                            mapEditor.MarkDirty();
                                            marks.erase(PackLevelKey(smb2Editor.Level()));
                                        },
                                        [&](int level, int sublevel, int page) {
                                            if (playPackLevel) playPackLevel(level, Spot{{page << 8, 0}}, sublevel);
                                        },
                                        &musicHost,
                                        [&](const Packs::Level& level, int sublevel, const std::vector<uint8_t>& objects) {
                                            return Smb2PalettePictures(level, sublevel, objects);
                                        }});
    std::function<void(Packs::Game, int)> playCampaign; // PlayCampaign, below
    Editor::CampaignEditor campaignEditor({[&] { mapEditor.MarkDirty(); },
                                           [&](Packs::Game game, int world) {
                                               if (playCampaign) playCampaign(game, world);
                                           },
                                           &machine.bus});
    // The selected cartridge level's areas, as Pack::areaMusic names them
    // (SMB1/SMBLL: the area byte; SMB3: its level data's address), with a
    // label each -- worked out once per selection.
    struct MusicArea {
        std::string label;
        uint32_t area;
    };
    std::vector<MusicArea> musicAreas;
    int musicAreasKey = -1;
    bool musicOpen = false; // its pane was drawn (last frame): the list makes room
    constexpr float kMusicPaneHeight = 250.0f;
    auto LevelMusicAreas = [&](const EditorGame& game, const Randomizer::LevelEntry& entry) {
        std::vector<MusicArea> areas;
        if (game.index == kSmb3.index) {
            Packs::PanelContent content;
            content.vanilla = entry.id;
            uint8_t tileset = 0;
            uint32_t level = 0, sprites = 0;
            std::string error;
            if (!Packs::VanillaPanels(machine.bus)(content, tileset, level, sprites, error) || level == 0) return areas;
            char label[64];
            std::snprintf(label, sizeof label, "The level ($%06X)", level);
            areas.push_back({label, level});
            // The second area the header names (a pipe's, a bonus room).
            const uint32_t second = machine.bus.Read8(level) | machine.bus.Read8(level + 1) << 8 | machine.bus.Read8(level + 2) << 16;
            if (second != 0 && second != level && (second & 0xFFFF) >= 0x8000) {
                std::snprintf(label, sizeof label, "Its second area ($%06X)", second);
                areas.push_back({label, second});
            }
            return areas;
        }
        if (game.index == kSmb2.index) {
            // Its sublevels, by level << 8 | sublevel (Games::Smb2AreaMusic).
            const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(kSmb2.index);
            const uint8_t id = static_cast<uint8_t>(&entry - list.data());
            for (uint8_t sub = 0; id < list.size() && sub <= Packs::Smb2HighestSublevel(machine.bus, id); ++sub) {
                areas.push_back({sub == 0 ? "Its start: sublevel 0" : "Sublevel " + std::to_string(sub), static_cast<uint32_t>(id << 8 | sub)});
            }
            return areas;
        }
        const Packs::Game g = game.index == 0 ? Packs::Game::Smb1 : Packs::Game::Smbll;
        const std::optional<uint8_t> index = Packs::SmbLevelIndexOfShown(machine.bus, g, entry.world, entry.level);
        if (!index) return areas;
        static const char* const kTypes[] = {"water", "ground", "underground", "castle"};
        const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(game.index);
        for (const uint8_t byte : Packs::SmbAreasReached(machine.bus, g, entry.world, *index)) {
            char label[96];
            std::snprintf(label, sizeof label, "%s area $%02X (%s)", areas.empty() ? "Its start:" : "Its", byte, kTypes[(byte >> 5) & 3]);
            std::string text = label;
            // A shared room can lead into another level of the world: say so,
            // since its music is that level's too.
            for (const Randomizer::LevelEntry& other : list) {
                if (other.world != entry.world || other.level == entry.level) continue;
                const std::optional<uint8_t> at = Packs::SmbLevelIndexOfShown(machine.bus, g, other.world, other.level);
                if (at && (Packs::SmbEntryArea(machine.bus, g, other.world, *at) & 0x7F) == byte) {
                    text += ", " + LevelName(game.index, other) + "'s start";
                }
            }
            areas.push_back({text, byte});
        }
        return areas;
    };
    // The pickers for the selected level's areas, bound to Pack::areaMusic
    // (an entry only while its choice is not the original).
    auto DrawLevelMusic = [&](const EditorGame& game, const Randomizer::LevelEntry& entry, int key) {
        if (key != musicAreasKey) {
            musicAreasKey = key;
            musicAreas = LevelMusicAreas(game, entry);
        }
        if (!pack) {
            ImGui::TextDisabled("Music goes in a pack: Open one, or New, above.");
            return;
        }
        if (musicAreas.empty()) ImGui::TextDisabled("No areas of its own to set.");
        const Packs::Game g = static_cast<Packs::Game>(game.index);
        ImGui::TextDisabled("Every level that uses an area takes its music.");
        for (const MusicArea& area : musicAreas) {
            ImGui::PushID(static_cast<int>(area.area));
            ImGui::SeparatorText(area.label.c_str());
            auto it = std::find_if(pack->areaMusic.begin(), pack->areaMusic.end(),
                                   [&](const Packs::Pack::AreaMusic& a) { return a.game == g && a.area == area.area; });
            Packs::MusicChoice choice = it != pack->areaMusic.end() ? it->music : Packs::MusicChoice{};
            musicHost.pack = &*pack;
            if (Editor::DrawMusicPicker(choice, musicHost, game.index <= 1)) {
                if (choice.kind == Packs::MusicChoice::Kind::Original) {
                    if (it != pack->areaMusic.end()) pack->areaMusic.erase(it);
                } else if (it != pack->areaMusic.end()) {
                    it->music = choice;
                } else {
                    pack->areaMusic.push_back({g, area.area, choice});
                }
                mapEditor.MarkDirty();
            }
            ImGui::PopID();
        }
    };
    auto SavePack = [&]() {
        if (!pack) return;
        std::string error;
        if (Packs::Save(*pack, packFolder, error)) {
            mapEditor.MarkSaved();
            packStatus = "Saved to " + packFolder + ".";
        } else {
            packStatus = "Not saved: " + error;
        }
    };
    if (uiPack) {
        std::string error;
        pack = Packs::Load(uiPack, error);
        packFolder = uiPack;
        if (!pack) std::printf("--ui-pack %s: %s\n", uiPack, error.c_str());
    }
    // The randomizer's maps: their folder, opened when it is there (a copy of
    // a world into it starts one).
    bool openOnMaps = randomizerMaps;
    int openOnMap = -1; // the map picked once the maps tab is up (switching to it picks its first entry)
    if (randomizerMaps && !uiPack) {
        packFolder = "Source/Randomizer/Maps/hub";
        std::string error;
        if (std::filesystem::exists(std::filesystem::path(packFolder) / "pack.json")) {
            pack = Packs::Load(packFolder, error);
            packStatus = pack ? "Opened " + packFolder + "." : "Not opened: " + error;
            if (pack && !pack->maps.empty()) openOnMap = kPackMapBase; // the hub's first map, its inspector open
        } else {
            packStatus = "No hub yet: copy a world (World 9 is the warp zone) into it to start one; Save writes " + packFolder + ".";
        }
    }
    if (uiCopyWorld >= 0 && uiCopyWorld < kMapWorlds) {
        if (!pack) {
            pack = Packs::Pack{};
            pack->id = pack->name = "ui-shot";
        }
        if (std::optional<Packs::Map> copy = Packs::Smb3VanillaMap(machine.bus, static_cast<uint8_t>(uiCopyWorld), "Copied world")) {
            pack->maps.push_back(std::move(*copy));
            uiSelect = kPackMapBase + static_cast<int>(pack->maps.size()) - 1;
        }
    }
    auto ShowCanvas = [&](std::optional<Editor::LevelCanvas> built) {
        for (uint64_t texture : canvasScreens) Platform::DestroyTexture(texture);
        canvasScreens.clear();
        canvas = std::move(built);
        if (!canvas) return;
        std::vector<uint32_t> screen(static_cast<size_t>(Editor::LevelCanvas::kScreenWidth) * static_cast<size_t>(canvas->height));
        for (int s = 0; s < canvas->screens; ++s) {
            for (int y = 0; y < canvas->height; ++y) {
                std::copy_n(canvas->rgba.begin() + static_cast<ptrdiff_t>(y) * canvas->Width() + s * Editor::LevelCanvas::kScreenWidth,
                            Editor::LevelCanvas::kScreenWidth,
                            screen.begin() + static_cast<ptrdiff_t>(y) * Editor::LevelCanvas::kScreenWidth);
            }
            canvasScreens.push_back(
                Platform::MakeTexture(screen.data(), Editor::LevelCanvas::kScreenWidth, canvas->height));
        }
    };

    // A pack's options on the cartridge's three games (its level sources,
    // its music, its maps): set before each frame of a pack's play.
    auto SetPackOptions = [&](const Packs::Installed& installed) {
        Games::SMB1::Game::Options smb1;
        smb1.levelEntry = installed.SmbEntry(Packs::Game::Smb1);
        smb1.levelSource = installed.SmbSource(Packs::Game::Smb1);
        smb1.areaMusic = installed.SmbMusic(Packs::Game::Smb1);
        smb1.areaReskin = installed.SmbReskin(Packs::Game::Smb1);
        smb1.campaign = installed.SmbCampaign(Packs::Game::Smb1);
        cart->Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        smbll.levelEntry = installed.SmbEntry(Packs::Game::Smbll);
        smbll.levelSource = installed.SmbSource(Packs::Game::Smbll);
        smbll.areaMusic = installed.SmbMusic(Packs::Game::Smbll);
        smbll.areaReskin = installed.SmbReskin(Packs::Game::Smbll);
        smbll.campaign = installed.SmbCampaign(Packs::Game::Smbll);
        cart->Smbll().SetOptions(smbll);
        Games::SMB3::Game::Options smb3;
        smb3.levelSource = installed.Smb3Source();
        smb3.levelIdentity = installed.Smb3Identity();
        smb3.areaMusic = installed.Smb3Music();
        smb3.areaReskin = installed.Smb3Reskin();
        smb3.maps = installed.Smb3Maps();
        Games::SMB2U::Game::Options smb2;
        smb2.levelSource = installed.Smb2Source();
        smb2.areaMusic = installed.Smb2Music();
        smb2.areaReskin = installed.Smb2Reskin();
        smb2.campaign = installed.SmbCampaign(Packs::Game::Smb2u); // (a test start never plays it)
        cart->Smb2u().SetOptions(smb2);
        smb3.mapStart = playMap;
        smb3.mapsAdd = installed.Smb3MapMode() == Packs::MapMode::Add;
        cart->Smb3().SetOptions(smb3);
    };

    // Pack level `index`'s canvas, entered through the installed pack as F5
    // plays it: SMB3's, which has no editor of its own yet (E7).
    auto BuildPackCanvas = [&](int index) -> std::optional<Editor::LevelCanvas> {
        if (!cart || !pack) return std::nullopt;
        std::string error;
        Packs::ClearExpansion(machine.bus);
        const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(*pack, machine.bus, error, &assets);
        const std::optional<Games::ForeignRequest> request =
            installed ? Packs::RequestForLevel(machine.bus, *pack, index) : std::nullopt;
        std::optional<Editor::LevelCanvas> built;
        if (request) {
            built = Editor::BuildCanvas(*cart, machine, request->gameX2, request->start, error, [&] { SetPackOptions(*installed); });
            const std::optional<Editor::PlayerSpot> spot =
                built ? Editor::PlayerSpotNow(request->gameX2, machine.bus.Wram()) : std::nullopt;
            canvasArea = spot ? spot->area : 0;
        } else if (installed) {
            error = "no start for it";
        }
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        Packs::ClearExpansion(machine.bus);
        canvasNote = built ? std::string() : error;
        return built;
    };

    // The remap view (E6 step 4): a cartridge level entered with the draft as
    // its reskin, or a pack level through the pack with the draft in place
    // of its areas' reskin; the canvas drawn the same way as the preview.
    Editor::ReskinEditor reskinEditor({
        [&](const Editor::ReskinEditor::Target& target, const Games::ReskinPatches& reskin, std::string& error) -> std::optional<Editor::GfxSources> {
            if (!cart) return std::nullopt;
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            std::optional<Editor::GfxSources> got;
            const bool other = target.view > 0 && target.view < static_cast<int>(target.areas.size());
            const uint32_t key = other ? target.areas[static_cast<size_t>(target.view)].key : 0;
            // SMB2: a teleport to sublevel `sub` of the level being played --
            // entrance 0 of its entrance table ($051F) made the sublevel's
            // page 0 (CODE_14E30F), and the teleport flag raised.
            auto teleport = [&](uint8_t sub) {
                return [&machine, sub] {
                    machine.bus.Write8(0x7E0537, 0x00);
                    machine.bus.Write8(0x7E051F, machine.bus.Read8(0x7E0533));
                    machine.bus.Write8(0x7E0520, static_cast<uint8_t>(sub << 4));
                    machine.bus.Write8(0x7E0627, 0x01); // Player_TeleportFlag
                };
            };
            // SMB1 / The Lost Levels: area byte `area` entered as a pipe enters one.
            auto pipe = [&](uint8_t gameX2, uint8_t area, const Games::ForeignStart& s) {
                return [&, gameX2, area, s] {
                    const bool hard = gameX2 == 4 && s.world >= 9; // (worlds A-D are hard mode's)
                    if (gameX2 == 2) cart->Smb1().DebugEnterArea(area, s.world, s.level, 0, hard);
                    if (gameX2 == 4) cart->Smbll().DebugEnterArea(area, s.world, s.level, 0, hard);
                };
            };
            if (target.packLevel < 0) {
                const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(target.spec, error);
                std::function<void()> enter;
                uint32_t level3 = 0, sprites3 = 0;
                uint8_t tileset3 = 0;
                if (request && other) {
                    if (request->gameX2 == 2 || request->gameX2 == 4) enter = pipe(request->gameX2, static_cast<uint8_t>(key), request->start);
                    if (request->gameX2 == 6) enter = teleport(static_cast<uint8_t>(key & 0xFF));
                    if (request->gameX2 == 8) {
                        // SMB3: the second area forced in where the map's pick would be.
                        for (const Packs::Smb3VanillaAreaRef& a : Packs::Smb3VanillaAreas(machine.bus)) {
                            if (a.level == key) level3 = a.level, sprites3 = a.sprites, tileset3 = a.tileset;
                        }
                        if (level3 == 0) {
                            error = "its second area is not one of the cartridge's";
                            return std::nullopt;
                        }
                    }
                }
                bool forced = false;
                if (request) {
                    got = Editor::CaptureGfxSources(*cart, machine, request->gameX2, request->start, 80, error, [&] {
                        OneReskin(reskin);
                        if (level3 != 0 && !forced && cart->ActiveGameX2() == 8) {
                            cart->Smb3().DebugForceLevel(level3, sprites3, tileset3);
                            forced = true;
                        }
                    }, enter);
                }
            } else if (pack && other && pack->levels[static_cast<size_t>(target.packLevel)].game == Packs::Game::Smb3) {
                // An SMB3 pack level's other area: its bytes at the scratch
                // place, forced in from 1-1's start, with the draft.
                const Packs::Level& level = pack->levels[static_cast<size_t>(target.packLevel)];
                const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb3:1-1", error);
                uint32_t level3 = 0, sprites3 = 0;
                if (request && key < level.smb3Areas.size() && Editor::MapSmb3Scratch(machine.bus, level.smb3Areas[key], level3, sprites3)) {
                    bool forced = false;
                    got = Editor::CaptureGfxSources(*cart, machine, 8, request->start, 80, error, [&] {
                        OneReskin(reskin);
                        if (!forced && cart->ActiveGameX2() == 8) {
                            cart->Smb3().DebugForceLevel(level3, sprites3, level.smb3Tileset);
                            forced = true;
                        }
                    });
                } else if (request) {
                    error = "the area is too long to load";
                }
            } else if (pack) {
                Packs::Pack copy = *pack;
                if (target.packLevel < static_cast<int>(copy.levels.size())) {
                    const std::string draftName = "\x01draft";
                    Packs::Reskin r{draftName, target.game, {}};
                    if (reskin) {
                        for (const Soup::RomPatch& patch : *reskin) r.runs.push_back({patch.address, patch.bytes});
                    }
                    copy.reskins.push_back(r);
                    Packs::Level& level = copy.levels[static_cast<size_t>(target.packLevel)];
                    for (const Editor::ReskinEditor::Target::Area& a : target.areas) {
                        if (a.key < level.smbAreas.size()) level.smbAreas[a.key].reskin = reskin ? draftName : std::string();
                        if (a.key < level.smb3Areas.size()) level.smb3Areas[a.key].reskin = reskin ? draftName : std::string();
                        if (a.key < level.smb2Areas.size()) level.smb2Areas[a.key].reskin = reskin ? draftName : std::string();
                    }
                }
                Packs::ClearExpansion(machine.bus);
                const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(copy, machine.bus, error, &assets);
                const std::optional<Games::ForeignRequest> request =
                    installed ? Packs::RequestForLevel(machine.bus, copy, target.packLevel) : std::nullopt;
                // Another area: SMB1 / The Lost Levels' by its area byte, as a
                // pipe enters it (the pack's level sources answer for it), and
                // SMB2's sublevel by a teleport.
                std::function<void()> enter;
                if (request && other) {
                    const Packs::Level& level = copy.levels[static_cast<size_t>(target.packLevel)];
                    if (key < level.smbAreas.size()) enter = pipe(request->gameX2, level.smbAreas[key].areaByte, request->start);
                    if (key < level.smb2Areas.size()) enter = teleport(static_cast<uint8_t>(key));
                }
                if (request) got = Editor::CaptureGfxSources(*cart, machine, request->gameX2, request->start, 80, error, [&] { SetPackOptions(*installed); }, enter);
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            return got;
        },
        [&](const Editor::ReskinEditor::Target& target, const Games::ReskinPatches& reskin) {
            if (target.packLevel >= 0) return; // a pack level's canvas is its own editor's
            reskinSpec = target.spec;
            reskinDraft = reskin;
            canvasKey = -1;
        },
        [&] {
            mapEditor.MarkDirty();
            // A pack level's canvas drawn again with the reskin as it now is.
            levelEditor.Redraw();
            smb3Editor.Redraw();
            smb2Editor.Redraw();
        }});
    // The selected cartridge level opened in it.
    auto OpenReskin = [&](const EditorGame& game, const Randomizer::LevelEntry& entry) {
        if (!pack) {
            pack = Packs::Pack{};
            pack->id = std::filesystem::path(packFolder).filename().string();
            pack->name = pack->id;
        }
        Editor::ReskinEditor::Target target;
        target.game = static_cast<Packs::Game>(game.index);
        target.label = LevelName(game.index, entry);
        target.spec = PlaySpecFor(game, entry);
        for (const MusicArea& a : LevelMusicAreas(game, entry)) target.areas.push_back({a.label, a.area});
        std::string error;
        if (!reskinEditor.Open(&*pack, target, machine.bus, error)) status = "Can't reskin it: " + error;
    };

    // And a pack level: its own areas, each given the reskin in the pack
    // (Packs::SmbArea / Smb3Area / Smb2Sublevel::reskin), captured through
    // the pack with the draft in place of theirs.
    auto OpenPackReskin = [&](int index) {
        if (!pack || index < 0 || index >= static_cast<int>(pack->levels.size())) return;
        const Packs::Level& level = pack->levels[static_cast<size_t>(index)];
        Editor::ReskinEditor::Target target;
        target.game = level.game;
        target.label = level.name;
        target.packLevel = index;
        char label[64];
        for (size_t i = 0; i < level.smbAreas.size(); ++i) {
            std::snprintf(label, sizeof label, "%s: area $%02X", i == 0 ? "Its start" : "Its area", level.smbAreas[i].areaByte);
            target.areas.push_back({label, static_cast<uint32_t>(i)});
        }
        for (size_t i = 0; i < level.smb3Areas.size(); ++i) {
            std::snprintf(label, sizeof label, i == 0 ? "Its start: area 1" : "Area %zu", i + 1);
            target.areas.push_back({label, static_cast<uint32_t>(i)});
        }
        for (size_t i = 0; i < level.smb2Areas.size(); ++i) {
            std::snprintf(label, sizeof label, i == 0 ? "Its start: sublevel 0" : "Sublevel %zu", i);
            target.areas.push_back({label, static_cast<uint32_t>(i)});
        }
        std::string error;
        if (!reskinEditor.Open(&*pack, target, machine.bus, error)) status = "Can't reskin it: " + error;
    };

    // "Open in the port" (E1 step 5): SMASPort started by itself in a level
    // -- a pack's level through the pack's folder (saved first when it has
    // changes), a cartridge level as the cartridge has it.
    auto OpenInPort = [&](const std::string& spec, bool withPack) {
        if (withPack) {
            if (!pack) return;
            if (mapEditor.Dirty() || !std::filesystem::exists(std::filesystem::path(packFolder) / "pack.json")) {
                SavePack();
                if (mapEditor.Dirty()) {
                    status = "Not opened: the pack did not save (" + packStatus + ").";
                    return;
                }
            }
        }
        const std::vector<std::string> args = PortCommand(PortExecutable(), withPack ? packFolder : std::string(), spec);
        const std::u8string exe(args[0].begin(), args[0].end());
        if (!std::filesystem::exists(std::filesystem::path(exe))) {
            status = "Not opened: SMASPort is not beside the editor (" + args[0] + ").";
            return;
        }
        std::vector<const char*> argv;
        for (const std::string& a : args) argv.push_back(a.c_str());
        argv.push_back(nullptr);
        if (SDL_Process* process = SDL_CreateProcess(argv.data(), false)) {
            SDL_DestroyProcess(process); // (only SDL's record of it: the port goes on running)
            status = "Opened in the port: " + spec + (withPack ? " (the pack in " + packFolder + ")" : std::string());
        } else {
            status = std::string("The port did not start: ") + SDL_GetError();
        }
    };
    auto PortTooltip = [&](const std::string& spec, bool withPack) {
        if (!ImGui::IsItemHovered()) return;
        std::string line;
        for (const std::string& a : PortCommand("SMASPort", withPack ? packFolder : std::string(), spec)) {
            line += (line.empty() ? "" : " ") + (a.find(' ') != std::string::npos ? "\"" + a + "\"" : a);
        }
        ImGui::SetTooltip("Starts the port in this level:\n%s%s", line.c_str(),
                          withPack && mapEditor.Dirty() ? "\n(The pack is saved first.)" : "");
    };

    // One game frame while playing: the pads (`pads`: the keyboard and
    // gamepads; else `held` on pad 1), the cartridge, invincibility, its
    // audio, and each end of the test into the list. The pause menu's END
    // (or X/Y) ends the testing: back to editing.
    auto GameFrame = [&](bool pads, uint16_t held = 0) {
        if (pads) {
            machine.input.Poll();
        } else {
            machine.input.DebugSetState(0, held);
            machine.input.DebugSetState(1, 0);
        }
        // A pack map or level in play: the pack's options, for whichever game
        // runs (a launch, or a trip into another game, builds a fresh module).
        if (playPack) {
            SetPackOptions(*playPack);
        } else if (musicPack) {
            // A cartridge level in play: the pack's music and reskins, nothing else.
            Games::SMB1::Game::Options smb1;
            smb1.areaMusic = musicPack->SmbMusic(Packs::Game::Smb1);
            smb1.areaReskin = musicPack->SmbReskin(Packs::Game::Smb1);
            cart->Smb1().SetOptions(smb1);
            Games::SMBLL::Game::Options smbll;
            smbll.areaMusic = musicPack->SmbMusic(Packs::Game::Smbll);
            smbll.areaReskin = musicPack->SmbReskin(Packs::Game::Smbll);
            cart->Smbll().SetOptions(smbll);
            Games::SMB3::Game::Options smb3;
            smb3.areaMusic = musicPack->Smb3Music();
            smb3.areaReskin = musicPack->Smb3Reskin();
            cart->Smb3().SetOptions(smb3);
            Games::SMB2U::Game::Options smb2;
            smb2.areaMusic = musicPack->Smb2Music();
            smb2.areaReskin = musicPack->Smb2Reskin();
            cart->Smb2u().SetOptions(smb2);
        }
        // Re-armed every frame: a launch builds a fresh module.
        levelFrameRan = false;
        cart->Smb3().SetDebugFrameHook([&levelFrameRan](bool after) {
            if (after) levelFrameRan = true;
        });
        cart->Smb2u().SetDebugFrameHook([&levelFrameRan](bool after) {
            if (after) levelFrameRan = true;
        });
        cart->RunFrame();
        const uint8_t running = cart->ActiveGameX2();
        if (toggles.invincible && Games::PlayerInNormalPlay(running, machine.bus.Wram(), levelFrameRan)) {
            Games::KeepInvulnerable(running, machine.bus.Wram());
        }
        audio.PumpFrame(machine.apu);
        // The player followed for the test's marks (E1 step 4): his last
        // position in normal play is where its end is left on the canvas.
        if (!playingKey.empty() && (running == 2 || running == 4)) {
            const uint8_t* wram = machine.bus.Wram();
            const uint32_t stream = static_cast<uint32_t>(wram[0x00FA] | wram[0x00FB] << 8 | wram[0x00FC] << 16);
            if (stream != smbStream) {
                smbStream = stream;
                smbAreaByte = wram[0x0750] & 0x7F;
            }
        }
        if (!playingKey.empty() && Games::PlayerInNormalPlay(running, machine.bus.Wram(), levelFrameRan)) {
            lastSpot = Editor::PlayerSpotNow(running, machine.bus.Wram());
            // SMB3's canvas: 27 rows, or a vertical level's screens of 15
            // (Level_IsVerticalLevelFlag, Level_ScreensInLvl; ReadSmb3Layout).
            const uint8_t* wram = machine.bus.Wram();
            lastSpotBottom = running != 8 ? 240 : wram[0x0425] != 0 ? std::min((wram[0x0022] & 0x0F) + 1, 16) * 240 : 432;
            // A pack's SMB1/SMBLL level: its marks by area byte (above).
            if (lastSpot && (running == 2 || running == 4) && playingKey.rfind("pack:", 0) == 0) {
                lastSpot->area = static_cast<uint32_t>(smbAreaByte);
            }
            // A pack's SMB3 level: area 0 is the one its test starts in (the
            // editor draws its areas from their own bytes, elsewhere in the ROM).
            if (lastSpot && running == 8 && playingKey.rfind("pack:", 0) == 0) {
                if (!smb3StartArea) smb3StartArea = lastSpot->area;
                lastSpot->area = lastSpot->area == *smb3StartArea ? 0u : 1u;
            }
        }
        for (const auto& test : cart->TakeTestResults()) {
            const double seconds = static_cast<double>(test.frames) / Platform::kSnesFrameHz;
            results.push_back({playingName, test.result, seconds});
            if (!playingKey.empty() && lastSpot && test.result != Games::ForeignResult::Quit) {
                marks[playingKey].push_back({lastSpot->area, lastSpot->x, std::clamp(lastSpot->y, 16, lastSpotBottom), test.result, seconds});
            }
            lastSpot.reset();
        }
        // A level under test ends with the testing; a map, back at the shell.
        // A map or a campaign plays as a game's own run (no test start): it
        // ends when the game hands back to the shell.
        if (playMap >= 0 || playingCampaign ? cart->ActiveGameX2() == 0 : !cart->Testing()) StopPlaying();
    };

    // Play pack map `index`: the pack laid onto the machine before a fresh
    // power-on (a guest machine copies the ROM when it is made), then a new
    // game through SMB3's title -- run at once, not watched -- onto the map.
    // Play pack level `index` (E5 step 2): the pack laid onto the machine
    // before a fresh power-on, as a map's play does, then its test start --
    // the first slot it plays in, else its game's 1-1 (Packs::RequestForLevel).
    auto PlayPackLevel = [&](int index, const Spot& from = std::nullopt, int area = 0) {
        if (!cart || !pack || index < 0 || index >= static_cast<int>(pack->levels.size())) return;
        std::string error;
        Packs::ClearExpansion(machine.bus);
        playPack = Packs::Installed::Install(*pack, machine.bus, error, &assets);
        std::optional<Games::ForeignRequest> request =
            playPack ? Packs::RequestForLevel(machine.bus, *pack, index) : std::nullopt;
        if (!request) {
            status = "Can't play it: " + (playPack ? std::string("no start for it") : error);
            Packs::ClearExpansion(machine.bus);
            playPack.reset();
            return;
        }
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        const Packs::Game which = pack->levels[static_cast<size_t>(index)].game;
        const EditorGame& game = which == Packs::Game::Smb3    ? kSmb3
                                 : which == Packs::Game::Smb2u ? kSmb2
                                 : which == Packs::Game::Smbll ? kGames[1]
                                                               : kGames[0];
        ApplyToggles(game, request->start);
        StartFrom(*request, from);
        request->start.startArea = static_cast<uint8_t>(std::clamp(area, 0, 255)); // (SMB3's area, SMB2's sublevel)
        if (from && game.index == kSmb2.index) request->start.startX = static_cast<uint16_t>(from->first); // (the page << 8)
        cart->StartTestLevel(request->gameX2, request->start);
        playMap = -1;
        playingRequest = request;
        playingGame = &game;
        const Packs::Level& played = pack->levels[static_cast<size_t>(index)];
        const bool vertical = !played.smb3Areas.empty() && played.smb3Areas[0].level.size() > 8 && (played.smb3Areas[0].level[8] & 0x10) != 0;
        playingName = "pack level \"" + played.name + "\"" + FromText(from, vertical);
        playingKey = PackLevelKey(index);
        lastSpot.reset();
        smbStream = 0;
        smb3StartArea.reset();
        playing = true;
        status.clear();
    };
    playPackLevel = PlayPackLevel;

    // A new pack level from the template (Packs::SmbTemplateLevel: an empty
    // 1-1), selected to edit; the pack made if there is none yet.
    // An SMB3 level of the cartridge's into the pack (E7 step 4): the panel's
    // area and the second area its header names (Packs::Smb3VanillaLevel),
    // selected to edit. Not slotted: it plays by itself until "Plays" says.
    auto CopySmb3Level = [&](const Randomizer::LevelEntry& entry) {
        if (!pack) {
            pack = Packs::Pack{};
            pack->id = std::filesystem::path(packFolder).filename().string();
            pack->name = pack->id;
        }
        Packs::PanelContent content;
        content.vanilla = entry.id;
        uint8_t tileset = 0;
        uint32_t level = 0, sprites = 0;
        std::string error;
        std::optional<Packs::Level> copy;
        std::string name = LevelName(kSmb3.index, entry);
        for (int n = 2; pack->Find(name); ++n) name = LevelName(kSmb3.index, entry) + " (" + std::to_string(n) + ")";
        if (Packs::VanillaPanels(machine.bus)(content, tileset, level, sprites, error) && level != 0) {
            copy = Packs::Smb3VanillaLevel(machine.bus, level, sprites, tileset, name);
        }
        if (!copy) {
            packStatus = "That level could not be copied" + (error.empty() ? std::string(".") : ": " + error);
            return false;
        }
        pack->levels.push_back(std::move(*copy));
        selected = kPackLevelBase + static_cast<int>(pack->levels.size()) - 1;
        mapEditor.MarkDirty();
        packStatus = "Copied; not saved yet.";
        return true;
    };
    // A new SMB3 level: 1-1's first area with its ground, its end and the end
    // card kept, and nothing else -- its pipes leading nowhere of its own.
    auto NewSmb3Level = [&]() {
        const Randomizer::LevelEntry& first = Randomizer::Levels(kSmb3.index)[0];
        if (!CopySmb3Level(first)) return false;
        Packs::Level& level = pack->levels.back();
        std::string name = "New level";
        for (int n = 2; pack->Find(name); ++n) name = "New level " + std::to_string(n);
        level.name = name;
        level.smb3Areas.resize(1);
        Packs::Smb3Area& area = level.smb3Areas[0];
        area.alternate = -1;
        area.identity = 0;
        std::string why;
        std::optional<Packs::Smb3AreaData> data = Packs::DecodeSmb3Area(area, level.smb3Tileset, why);
        if (!data) return false;
        // Its ground, and its last screen whole: the goal's area as 1-1 builds it.
        const int lastScreen = Packs::Smb3HeaderFields()[1].Get(data->header);
        std::vector<Packs::Smb3Object> kept;
        for (const Packs::Smb3Object& o : data->objects) {
            const std::string kind = Packs::DescribeSmb3Object(level.smb3Tileset, o).name;
            if (kind == "Wooden ground" || kind == "The level's end (the card box)" || (!o.IsExit() && o.Screen() >= lastScreen)) {
                kept.push_back(o);
            }
        }
        data->objects = kept;
        // One floor from the start to the end: the first stretch of ground
        // widened (its 4th byte) to meet the last, so 1-1's pits are gone.
        std::vector<Packs::Smb3Object*> ground;
        for (Packs::Smb3Object& o : data->objects) {
            if (o.b.size() == 4 && Packs::DescribeSmb3Object(level.smb3Tileset, o).name == "Wooden ground") ground.push_back(&o);
        }
        if (ground.size() >= 2) {
            const int from = ground.front()->Screen() * 16 + ground.front()->Column();
            const int to = ground.back()->Screen() * 16 + ground.back()->Column();
            ground.front()->b[3] = static_cast<uint8_t>(std::clamp(to - from, static_cast<int>(ground.front()->b[3]), 0xFF));
        }
        std::vector<Packs::Smb3Sprite> cards;
        for (const Packs::Smb3Sprite& sp : data->sprites) {
            if (sp.id == 0x41) cards.push_back(sp); // the end of level card
        }
        data->sprites = cards;
        data->Place();
        area.level = data->LevelBytes();
        area.sprites = data->SpriteBytes();
        packStatus = "A new level; not saved yet.";
        return true;
    };

    // An SMB2 level of the cartridge's into the pack (E8 step 4): every
    // sublevel, its rows of the area tables and itself as its identity
    // (Packs::Smb2VanillaLevel), selected to edit.
    auto CopySmb2Level = [&](int id) {
        if (!pack) {
            pack = Packs::Pack{};
            pack->id = std::filesystem::path(packFolder).filename().string();
            pack->name = pack->id;
        }
        const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(kSmb2.index);
        if (id < 0 || id >= static_cast<int>(list.size())) return false;
        std::string name = LevelName(kSmb2.index, list[static_cast<size_t>(id)]);
        for (int n = 2; pack->Find(name); ++n) name = LevelName(kSmb2.index, list[static_cast<size_t>(id)]) + " (" + std::to_string(n) + ")";
        std::optional<Packs::Level> copy = Packs::Smb2VanillaLevel(machine.bus, static_cast<uint8_t>(id), name);
        if (!copy) {
            packStatus = "That level could not be copied.";
            return false;
        }
        pack->levels.push_back(std::move(*copy));
        selected = kPackLevelBase + static_cast<int>(pack->levels.size()) - 1;
        mapEditor.MarkDirty();
        packStatus = "Copied; not saved yet.";
        return true;
    };
    // A new SMB2 level: 1-1's, as a level of its own (played as 4-1,
    // Packs::Smb2NewLevelHost), its doors and exits into itself.
    auto NewSmb2Level = [&]() {
        if (!CopySmb2Level(0)) return false;
        Packs::Level& level = pack->levels.back();
        std::string name = "New level";
        for (int n = 2; pack->Find(name); ++n) name = "New level " + std::to_string(n);
        level.name = name;
        level.smb2Identity = -1;
        const uint8_t host = Packs::Smb2NewLevelHost(level.smb2World);
        for (Packs::Smb2Sublevel& area : level.smb2Areas) {
            std::string why;
            std::optional<Packs::Smb2AreaData> d = Packs::DecodeSmb2Area(area.level, area.enemies, level.smb2World, why);
            if (!d) continue;
            for (Packs::Smb2Entry& e : d->entries) {
                const size_t first = e.IsCommand() ? 1 : 2;
                if (e.HasDestination() && e.b[first] == 0x00) e.b[first] = host; // (1-1's links into 1-1)
            }
            area.level = d->LevelBytes();
        }
        packStatus = "A new level; not saved yet.";
        return true;
    };

    auto NewPackLevel = [&](Packs::Game game) {
        if (!pack) {
            pack = Packs::Pack{};
            pack->id = std::filesystem::path(packFolder).filename().string();
            pack->name = pack->id;
        }
        std::string name = "New level";
        for (int n = 2; pack->Find(name); ++n) name = "New level " + std::to_string(n);
        std::optional<Packs::Level> level = Packs::SmbTemplateLevel(machine.bus, game, name);
        if (!level) {
            packStatus = "The template could not be made.";
            return false;
        }
        pack->levels.push_back(std::move(*level));
        selected = kPackLevelBase + static_cast<int>(pack->levels.size()) - 1;
        mapEditor.MarkDirty();
        packStatus = "A new level; not saved yet.";
        return true;
    };

    // Play a pack's SMB1 / The Lost Levels campaign (E5 step 4) from world
    // `world`, as a new game picked there in game select (the campaign plays
    // only in a game's own run, never in a test start); -1: an Add
    // campaign, from the cartridge's 1-1.
    auto PlayCampaign = [&](Packs::Game which, int world) {
        if (!cart || !pack) return;
        std::string error;
        Packs::ClearExpansion(machine.bus);
        playPack = Packs::Installed::Install(*pack, machine.bus, error, &assets);
        if (!playPack) {
            status = "Can't play it: " + error;
            return;
        }
        const EditorGame& game = which == Packs::Game::Smb2u ? kSmb2 : which == Packs::Game::Smbll ? kGames[1] : kGames[0];
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        machine.bus.Write8(0x70000E, 0x00); // the save file the launch reads
        cart->DebugLaunchFromGameSelect(GameX2(game), static_cast<uint8_t>(world < 0 ? 0 : world), 0x00);
        playMap = -1;
        playing = true;
        playingCampaign = true;
        playingName = world < 0 ? std::string("the campaign") : "the campaign from world " + std::to_string(world + 1);
        playingRequest.reset();
        playingGame = &game;
        const uint8_t* wram = machine.bus.Wram();
        for (int f = 0; f < 3000 && playing && which != Packs::Game::Smb2u; ++f) {
            const bool title = wram[0x0770] == 0x00; // the title, until a game starts
            GameFrame(false, title && (f % 40) < 3 ? Soup::Input::kStart : 0);
            if (wram[0x0770] == 0x01 && wram[0x0772] == 0x03 && wram[0x000F] == 0x08) break; // in control
        }
        // SMB2: Start through its title, then A for the character select.
        for (int f = 0; f < 6000 && playing && which == Packs::Game::Smb2u; ++f) {
            GameFrame(false, (f % 40) < 3 ? (cart->ActiveGameX2() == 6 && f > 600 ? Soup::Input::kA : Soup::Input::kStart) : 0);
            if (cart->ActiveGameX2() == 6 && Games::PlayerInNormalPlay(6, wram, levelFrameRan)) break; // in control
        }
        audio.Flush();
        status.clear();
    };

    playCampaign = PlayCampaign;

    auto PlayMap = [&](int index) {
        if (!cart || !pack || index < 0 || index >= static_cast<int>(pack->maps.size())) return;
        std::string error;
        Packs::ClearExpansion(machine.bus);
        playPack = Packs::Installed::Install(*pack, machine.bus, error, &assets);
        if (!playPack) {
            status = "Can't play it: " + error;
            return;
        }
        playMap = index;
        Platform::PowerOnCartridge(machine, cart, gameAssets);
        cart->RunFrame();
        machine.bus.Write8(0x70000E, 0x00); // the save file the launch reads
        cart->DebugLaunchFromGameSelect(8, 0, 0x00);
        playing = true;
        playingName = "map \"" + pack->maps[static_cast<size_t>(index)].name + "\"";
        playingRequest.reset();
        playingGame = &kSmb3;
        const uint8_t* wram = machine.bus.Wram();
        for (int f = 0; f < 3000 && playing; ++f) {
            const bool title = wram[0x0103] == 0; // SMB3's title menu, until 1P is taken
            GameFrame(false, title && (f % 40) < 3 ? Soup::Input::kStart : 0);
            if (!title && wram[0x0729] == 0x0D) break; // Overworld_CurrentProcess: the map engine idle
        }
        // Those frames ran at once, and each queued its audio: dropped, or
        // the map's sound would play seconds behind its picture.
        audio.Flush();
        status.clear();
    };

    if (smb3SheetsDir && cart) {
        const int code = RunSmb3Sheets(cart, machine, gameAssets, smb3SheetsDir);
        picture.Destroy();
        host.Close();
        return code;
    }

    if (shotSpec && cart) {
        std::string error;
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(shotSpec, error);
        if (!request) {
            std::printf("--shot %s: %s\n", shotSpec, error.c_str());
            return 1;
        }
        cart->StartTestLevel(request->gameX2, request->start);
        playing = true;
        int f = 0;
        for (; f < 4000 && playing; ++f) {
            GameFrame(false);
            if (Games::PlayerInNormalPlay(request->gameX2, machine.bus.Wram(), levelFrameRan)) break;
        }
        for (int g = 0; g < 60 && playing; ++g) GameFrame(false);
        machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
        Editor::LevelCanvas shot;
        shot.screens = 1;
        shot.height = Soup::PPU::kScreenHeight;
        shot.rgba.assign(framebuffer.begin(), framebuffer.end());
        WriteBmp(shotFile, shot);
        const uint8_t* wram = machine.bus.Wram();
        std::printf("--shot %s: normal play after %d frames, world byte $%02X", shotSpec, f,
                    wram[request->gameX2 == 8 ? 0x0727 : 0x075F]);
        if (request->gameX2 == 8) { // SMB3: the tileset ($070A) and the level's kept pointer ($1EBB-$1EBD)
            std::printf(", tileset $%02X, level $%02X%02X%02X", wram[0x070A], wram[0x1EBD], wram[0x1EBC], wram[0x1EBB]);
        }
        std::printf("\n");
        picture.Destroy();
        host.Close();
        return 0;
    }

    if (selfTest) {
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
            if (!ok) ++failures;
        };
        check(assetsReady, "the assets load" + (assetsReady ? std::string() : " (" + assetsError + ")"));
        // SMB2's canvas (E8 step 3):
        //  - 1-1 (vertical) and 1-2 (horizontal) drawn from the layout the
        //    game decoded, once in normal play, are what the screen shows at
        //    the camera: every drawn pixel there not under a sprite;
        //  - 1-1 copied into a pack (Packs::Smb2VanillaLevel) and drawn from
        //    its own bytes has the same layout, and its objects have the
        //    footprints the game's object pass wrote.
        if (cart && !mapsOnly && !startOnly && !smb3Only) {
            std::string error;
            Editor::Smb2Layout firstLayout;
            std::optional<Editor::LevelCanvas> firstCanvas;
            for (const char* name : {"1-1", "1-2"}) {
                error.clear();
                const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(std::string("smb2:") + name, error);
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                const std::optional<Editor::LevelCanvas> played =
                    request ? Editor::BuildCanvas(*cart, machine, request->gameX2, request->start, error) : std::nullopt;
                const Editor::Smb2Layout playedLayout = Editor::ReadSmb2Layout(machine.bus);
                if (played && std::strcmp(name, "1-1") == 0) firstLayout = playedLayout, firstCanvas = played;
                // 1-1 starts with a fall: played on with nothing held, the camera
                // shows more of the level.
                for (int f = 0; played && f < 180; ++f) {
                    machine.input.DebugSetState(0, 0);
                    cart->RunFrame();
                }
                const uint8_t* wram = machine.bus.Wram();
                // The camera (Global_CameraXPosHi/Lo $04BF/$04C1, Global_CameraYPosHi/Lo
                // $CA/$CB), in pixels; the screen's top row is a pixel below it.
                const int scrollX = wram[0x04BF] << 8 | wram[0x04C1];
                const int scrollY = wram[0x00CA] << 8 | wram[0x00CB];
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                // The canvas's drawn pixels in a screen-sized window at the camera
                // (the best of two pixels around it), and how many of them the
                // screen shows: all but those under a sprite.
                size_t here = 0, drawn = 0;
                int atX = 0, atY = 0;
                for (int dy = -2; played && dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        size_t same = 0, of = 0;
                        for (int y = 0; y < Soup::PPU::kScreenHeight; ++y) {
                            const int cy = scrollY + 1 + dy + y;
                            if (cy < 0 || cy >= played->height) continue;
                            for (int x = 0; x < Soup::PPU::kScreenWidth; ++x) {
                                const int cx = scrollX + dx + x;
                                if (cx < 0 || cx >= played->Width()) continue;
                                const uint32_t px = played->rgba[static_cast<size_t>(cy) * static_cast<size_t>(played->Width()) + static_cast<size_t>(cx)];
                                if ((px & 0x00FFFFFFu) == 0) continue;
                                ++of;
                                same += framebuffer[static_cast<size_t>(y) * Soup::PPU::kScreenWidth + static_cast<size_t>(x)] == px;
                            }
                        }
                        if (same > here) here = same, drawn = of, atX = dx, atY = dy;
                    }
                }
                if (canvasDumpDir && played) {
                    Editor::LevelCanvas screen;
                    screen.screens = 1;
                    screen.height = Soup::PPU::kScreenHeight;
                    screen.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + ("/smb2_") + name + "_screen.bmp", screen);
                    WriteBmp(std::string(canvasDumpDir) + ("/smb2_") + name + "_canvas.bmp", *played);
                }
                char what[400];
                std::snprintf(what, sizeof what,
                              "SMB2 %s's canvas (%s, %d x %d) is what the screen shows at the camera ($%04X, $%04X, best %+d, %+d): %zu of "
                              "its %zu drawn pixels there%s%s",
                              name, played ? (played->vertical ? "vertical" : "horizontal") : "none", played ? played->Width() : 0,
                              played ? played->height : 0, scrollX, scrollY, atX, atY, here, drawn, error.empty() ? "" : ": ", error.c_str());
                check(played && drawn > 1000 && here * 100 >= drawn * 95 && atX == 0 && atY == 0, what);
            }

            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            const std::optional<Packs::Level> copy = Packs::Smb2VanillaLevel(machine.bus, 0, "1-1's copy");
            std::string why;
            const std::optional<Packs::Smb2AreaData> data =
                copy ? Packs::DecodeSmb2Area(copy->smb2Areas[0].level, copy->smb2Areas[0].enemies, copy->smb2World, why) : std::nullopt;
            error.clear();
            const std::optional<Editor::Smb2AreaCanvas> built = copy ? Editor::BuildSmb2AreaCanvas(*cart, machine, *copy, 0, error) : std::nullopt;
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            const bool sameLayout = built && built->layout.tiles == firstLayout.tiles && built->layout.flags == firstLayout.flags;
            size_t differ = 0;
            if (built && firstCanvas && built->picture.rgba.size() == firstCanvas->rgba.size()) {
                for (size_t k = 0; k < firstCanvas->rgba.size(); ++k) differ += built->picture.rgba[k] != firstCanvas->rgba[k];
            }
            // (Objects $10 and $11, small clouds, draw only in 3-1's sky
            // cliff: CODE_12EACF / CODE_12EAEF. Elsewhere they write nothing.)
            int objects = 0, outlined = 0, cliffOnly = 0;
            for (size_t i = 0; data && built && i < data->entries.size(); ++i) {
                if (data->entries[i].IsCommand()) continue;
                if (data->entries[i].Object() == 0x10 || data->entries[i].Object() == 0x11) {
                    cliffOnly += built->entries[i].Empty();
                    continue;
                }
                ++objects;
                outlined += !built->entries[i].Empty();
            }
            if (canvasDumpDir && built) WriteBmp(std::string(canvasDumpDir) + "/smb2_1-1_copy.bmp", built->picture);
            char what2[300];
            std::snprintf(what2, sizeof what2,
                          "SMB2 1-1 copied into a pack and drawn from its own bytes: its layout is the game's (%s; %zu pixels differ), and "
                          "%d of its %d objects have a footprint (and %d sky-cliff clouds none)%s%s",
                          sameLayout ? "the same" : "NOT the same", differ, outlined, objects, cliffOnly, error.empty() ? "" : ": ",
                          error.c_str());
            check(sameLayout && differ == 0 && objects > 0 && outlined == objects, what2);

            // E8's done-when: a new SMB2 level, the template made as the tab's
            // New level makes it, plays as F5 plays it (as 4-1, from the
            // pack), and its clear (staged: $04ED = 3) ends the test as
            // Cleared.
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            const bool made = NewSmb2Level();
            const int index = static_cast<int>(pack->levels.size()) - 1;
            PlayPackLevel(index);
            bool reached = false;
            for (int f = 0; f < 4000 && playing && !reached; ++f) {
                GameFrame(false);
                reached = cart->ActiveGameX2() == 6 && Games::PlayerInNormalPlay(6, machine.bus.Wram(), levelFrameRan);
            }
            const uint8_t host = machine.bus.Read8(0x7E0533);
            const int uses = playPack ? playPack->Uses() : 0;
            for (int f = 0; f < 120 && playing; ++f) GameFrame(false); // (well into the level: its entry clears the action)
            const size_t before = results.size();
            machine.bus.Write8(0x7E04ED, 0x03);
            for (int f = 0; f < 600 && playing && results.size() == before; ++f) GameFrame(false);
            const bool cleared = results.size() > before && results.back().result == Games::ForeignResult::Cleared;
            StopPlaying();
            pack = kept;
            selected = 0;
            packStatus.clear();
            char what3[200];
            std::snprintf(what3, sizeof what3,
                          "a new SMB2 level from the template plays (%s, as $%02X, %d level loads from the pack), and its clear ends the "
                          "test (%s)",
                          reached ? "in play" : "NOT in play", host, uses,
                          cleared ? "Cleared" : results.size() > before ? ResultName(results.back().result) : "no result");
            check(made && reached && host == 0x09 && uses > 0 && cleared, what3);
        }
        // E9 step 3: a reskin's pages, tagged on screen. One page, every tile
        // of it solid colour 1 and every colour of it magenta, banks every
        // metatile of SMB1 1-1 (area $25) and of SMB3 1-1's tileset into
        // all four words: in play, every BG1 pixel the game tags must be
        // magenta (bar the ones a sprite covers), no untagged pixel may be,
        // and 4-1 and 1-3, which the reskin does not name, have no tag.
        if (cart && !mapsOnly && !startOnly && !smb3Only && !smb2Only) {
            auto find = [&](const EditorGame& g, const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(g.index)) {
                    if (LevelName(g.index, e) == name) return &e;
                }
                return nullptr;
            };
            Packs::GfxPage page;
            for (size_t t = 0; t < Packs::kGfxPageTiles; ++t) {
                for (int row = 0; row < 8; ++row) page.tiles.insert(page.tiles.end(), {0xFF, 0x00});
                page.tiles.insert(page.tiles.end(), 16, 0x00);
            }
            page.colours.assign(128, 0x7C1F); // magenta
            uint32_t smb3Level = 0;
            uint8_t smb3Tileset = 0;
            if (const Randomizer::LevelEntry* e = find(kSmb3, "1-1")) {
                Packs::PanelContent content;
                content.vanilla = e->id;
                uint32_t sprites = 0;
                std::string error;
                Packs::VanillaPanels(machine.bus)(content, smb3Tileset, smb3Level, sprites, error);
            }
            Packs::Reskin smb1{"Past VRAM", Packs::Game::Smb1, {}, {page}, {}};
            for (uint32_t m = 0; m < 0x100; ++m) smb1.banked.push_back({m, {1, 1, 1, 1}});
            Packs::Reskin smb3{"Past VRAM 3", Packs::Game::Smb3, {}, {page}, {}};
            for (uint32_t m = 0; m < 0x200; ++m) smb3.banked.push_back({static_cast<uint32_t>(smb3Tileset) << 16 | m, {1, 1, 1, 1}});
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            pack->reskins = {smb1, smb3};
            pack->areaReskins = {{Packs::Game::Smb1, 0x25, "Past VRAM"}, {Packs::Game::Smb3, smb3Level, "Past VRAM 3"}};
            struct Seen {
                bool reached = false;
                int words = 0;             // tagged tilemap words
                size_t tagged = 0, magenta = 0, strays = 0;
                size_t all = 0, statusBar = 0; // magenta pixels on screen, and in SMB3's status bar (rows 193 on)
            };
            auto look = [&](const EditorGame& g, const char* name) {
                Seen seen;
                const Randomizer::LevelEntry* e = find(g, name);
                if (!e) return seen;
                Play(g, *e);
                for (int f = 0; f < 4000 && playing && !seen.reached; ++f) {
                    GameFrame(false);
                    seen.reached = Games::PlayerInNormalPlay(GameX2(g), machine.bus.Wram(), levelFrameRan);
                }
                for (int f = 0; f < 30 && playing; ++f) GameFrame(false);
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                seen.words = machine.ppu.BgGuestTaggedWords();
                for (int y = 0; y < Soup::PPU::kScreenHeight; ++y) {
                    for (int x = 0; x < Soup::PPU::kScreenWidth; ++x) {
                        const bool isMagenta = (framebuffer[static_cast<size_t>(y) * 256 + static_cast<size_t>(x)] & 0x00FFFFFFu) == 0x00FF00FFu;
                        seen.all += isMagenta;
                        seen.statusBar += isMagenta && y >= 193;
                        if (machine.ppu.DebugBgGuestTagAtScreen(0, x, y) != 0) {
                            ++seen.tagged;
                            seen.magenta += isMagenta;
                        } else {
                            seen.strays += isMagenta;
                        }
                    }
                }
                if (canvasDumpDir) {
                    Editor::LevelCanvas shot;
                    shot.screens = 1;
                    shot.height = Soup::PPU::kScreenHeight;
                    shot.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + "/e9_" + g.spec + "_" + name + ".bmp", shot);
                }
                StopPlaying();
                return seen;
            };
            const Seen s11 = look(kGames[0], "1-1"), s41 = look(kGames[0], "4-1");
            const Seen t11 = look(kSmb3, "1-1"), t13 = look(kSmb3, "1-3");
            pack = kept;
            const bool left = machine.ppu.BgGuestTaggedWords() == 0;
            char what[480];
            // (SMB3's status bar is a raster split: at the frame's end BG1's
            // scroll registers are the bar's, so the helper cannot name the
            // level rows' words there. Its check is the whole level area,
            // every metatile being banked, and none in the bar.)
            std::snprintf(what, sizeof what,
                          "a reskin's page draws tiles past VRAM where its metatiles are: SMB1 1-1 %s, %d words tagged, %zu of %zu "
                          "tagged pixels the page's (%zu elsewhere); 4-1 %d words, %zu page pixels; SMB3 1-1 %s, %d words, %zu page "
                          "pixels above the status bar, %zu in it; 1-3 %d words, %zu page pixels; none left after: %s",
                          s11.reached ? "in play" : "NOT in play", s11.words, s11.magenta, s11.tagged, s11.strays, s41.words, s41.all,
                          t11.reached ? "in play" : "NOT in play", t11.words, t11.all - t11.statusBar, t11.statusBar, t13.words, t13.all,
                          left ? "yes" : "NO");
            check(s11.reached && s11.tagged > 20000 && s11.magenta * 100 >= s11.tagged * 90 && s11.strays == 0 && s41.reached &&
                      s41.words == 0 && s41.all == 0 && t11.reached && t11.words > 0 && t11.all - t11.statusBar > 40000 &&
                      t11.statusBar == 0 && t13.reached && t13.words == 0 && t13.all == 0 && left,
                  what);
        }
        // E9 step 4: a reskin's sprite page. SMB1 1-1's Goomba ($06) and
        // SMB3 1-1's ($72) are skinned with a page of solid colour-1 tiles in
        // magenta; each level played holding Right, the most magenta pixels
        // on any frame must be a Goomba's worth, with OAM entries tagged; the
        // same runs without the pack show none.
        if (cart && !mapsOnly && !startOnly && !smb3Only && !smb2Only) {
            auto find = [&](const EditorGame& g, const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(g.index)) {
                    if (LevelName(g.index, e) == name) return &e;
                }
                return nullptr;
            };
            Packs::GfxPage page;
            for (size_t t = 0; t < Packs::kObjPageTiles; ++t) {
                for (int row = 0; row < 8; ++row) page.tiles.insert(page.tiles.end(), {0xFF, 0x00});
                page.tiles.insert(page.tiles.end(), 16, 0x00);
            }
            page.colours.assign(128, 0x7C1F); // magenta
            uint32_t smb3Level = 0;
            if (const Randomizer::LevelEntry* e = find(kSmb3, "1-1")) {
                Packs::PanelContent content;
                content.vanilla = e->id;
                uint8_t t = 0;
                uint32_t sprites = 0;
                std::string error;
                Packs::VanillaPanels(machine.bus)(content, t, smb3Level, sprites, error);
            }
            Packs::Reskin smb1{"Goombas", Packs::Game::Smb1, {}, {}, {}, {page}, {{0x06, 1}}};
            Packs::Reskin smb3{"Goombas 3", Packs::Game::Smb3, {}, {}, {}, {page}, {{0x72, 1}}};
            const std::optional<Packs::Pack> kept = pack;
            struct Seen {
                bool reached = false;
                size_t most = 0; // magenta pixels on the frame with the most
                int tagged = 0;  // OAM entries tagged then
            };
            auto look = [&](const EditorGame& g) {
                Seen seen;
                const Randomizer::LevelEntry* e = find(g, "1-1");
                if (!e) return seen;
                Play(g, *e);
                for (int f = 0; f < 4000 && playing && !seen.reached; ++f) {
                    GameFrame(false);
                    seen.reached = Games::PlayerInNormalPlay(GameX2(g), machine.bus.Wram(), levelFrameRan);
                }
                for (int f = 0; f < 300 && playing; ++f) {
                    GameFrame(false, Soup::Input::kRight);
                    if (f % 3 != 0) continue;
                    machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                    const size_t magenta = static_cast<size_t>(std::count_if(framebuffer.begin(), framebuffer.end(), [](uint32_t px) {
                        return (px & 0x00FFFFFFu) == 0x00FF00FFu;
                    }));
                    if (magenta > seen.most) {
                        seen.most = magenta;
                        const std::array<uint8_t, 128>& tags = machine.ppu.ObjGuestTags();
                        seen.tagged = static_cast<int>(std::count_if(tags.begin(), tags.end(), [](uint8_t t) { return t >= Games::kPackBankFirst; }));
                    }
                }
                StopPlaying();
                return seen;
            };
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            pack->reskins = {smb1, smb3};
            pack->areaReskins = {{Packs::Game::Smb1, 0x25, "Goombas"}, {Packs::Game::Smb3, smb3Level, "Goombas 3"}};
            const Seen s1 = look(kGames[0]), s3 = look(kSmb3);
            pack.reset();
            const Seen c1 = look(kGames[0]), c3 = look(kSmb3);
            pack = kept;
            char what[320];
            std::snprintf(what, sizeof what,
                          "a reskin's sprite page draws its sprites: SMB1 1-1's Goomba %s, at most %zu page pixels (%d OAM entries "
                          "tagged), without the pack %zu; SMB3 1-1's %s, %zu (%d), without %zu",
                          s1.reached ? "in play" : "NOT in play", s1.most, s1.tagged, c1.most, s3.reached ? "in play" : "NOT in play", s3.most,
                          s3.tagged, c3.most);
            check(s1.reached && s1.most >= 64 && s1.tagged > 0 && c1.most == 0 && s3.reached && s3.most >= 64 && s3.tagged > 0 &&
                      c3.most == 0,
                  what);
        }
        // E9 step 6: SMB2's reskins. One magenta page banks every metatile of
        // every sublevel of 1-1 (cartridge areas $0000-$0009), and a sprite
        // page skins the Shy Guys and Tweeters ($01-$03). In play, every BG1
        // pixel the game tags must be the page's and no untagged one may be;
        // holding Right, sprite entries are tagged and drawn from the page;
        // 1-2, which the reskin does not name, has neither.
        if (cart && !mapsOnly && !startOnly && !smb3Only) {
            auto find = [&](const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(kSmb2.index)) {
                    if (LevelName(kSmb2.index, e) == name) return &e;
                }
                return nullptr;
            };
            Packs::GfxPage page;
            for (size_t t = 0; t < Packs::kGfxPageTiles; ++t) {
                for (int row = 0; row < 8; ++row) page.tiles.insert(page.tiles.end(), {0xFF, 0x00});
                page.tiles.insert(page.tiles.end(), 16, 0x00);
            }
            page.colours.assign(128, 0x7C1F); // magenta
            Packs::GfxPage objPage = page;
            objPage.tiles.resize(Packs::kObjPageTiles * 32);
            Packs::Reskin smb2{"Past VRAM 2", Packs::Game::Smb2u, {}, {page}, {}, {objPage}, {{0x01, 1}, {0x02, 1}, {0x03, 1}}};
            for (uint32_t m = 0; m < 0x200; ++m) smb2.banked.push_back({m, {1, 1, 1, 1}});
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            pack->reskins = {smb2};
            for (uint32_t s = 0; s < 10; ++s) pack->areaReskins.push_back({Packs::Game::Smb2u, s, "Past VRAM 2"});
            struct Seen {
                bool reached = false;
                int words = 0;
                size_t tagged = 0, magenta = 0, strays = 0, all = 0;
                size_t mostObj = 0; // page pixels on no tagged BG word, on the frame with the most
                int objTags = 0;
            };
            auto look = [&](const char* name) {
                Seen seen;
                const Randomizer::LevelEntry* e = find(name);
                if (!e) return seen;
                Play(kSmb2, *e);
                for (int f = 0; f < 4000 && playing && !seen.reached; ++f) {
                    GameFrame(false);
                    seen.reached = Games::PlayerInNormalPlay(GameX2(kSmb2), machine.bus.Wram(), levelFrameRan);
                }
                for (int f = 0; f < 30 && playing; ++f) GameFrame(false);
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                seen.words = machine.ppu.BgGuestTaggedWords();
                for (int y = 0; y < Soup::PPU::kScreenHeight; ++y) {
                    for (int x = 0; x < Soup::PPU::kScreenWidth; ++x) {
                        const bool isMagenta = (framebuffer[static_cast<size_t>(y) * 256 + static_cast<size_t>(x)] & 0x00FFFFFFu) == 0x00FF00FFu;
                        seen.all += isMagenta;
                        if (machine.ppu.DebugBgGuestTagAtScreen(0, x, y) != 0) {
                            ++seen.tagged;
                            seen.magenta += isMagenta;
                        } else {
                            seen.strays += isMagenta;
                        }
                    }
                }
                if (canvasDumpDir) {
                    Editor::LevelCanvas shot;
                    shot.screens = 1;
                    shot.height = Soup::PPU::kScreenHeight;
                    shot.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + "/e9_smb2_" + name + ".bmp", shot);
                }
                for (int f = 0; f < 400 && playing; ++f) {
                    GameFrame(false, Soup::Input::kRight);
                    if (f % 3 != 0) continue;
                    const std::array<uint8_t, 128>& tags = machine.ppu.ObjGuestTags();
                    const int n = static_cast<int>(std::count_if(tags.begin(), tags.end(), [](uint8_t t) { return t >= Games::kPackBankFirst; }));
                    seen.objTags = std::max(seen.objTags, n);
                }
                StopPlaying();
                return seen;
            };
            const Seen s11 = look("1-1"), s12 = look("1-2");
            // And where: only the tiles whose four Map16 words no other tile
            // has banked, every tagged word of BG1's map must hold one of
            // theirs -- a tag on a neighbouring cell's word would not.
            pack->reskins[0].banked.clear();
            std::map<uint16_t, int> users; // a Map16 word: how many tiles have it
            std::array<std::array<uint16_t, 4>, 0x200> words{};
            for (uint16_t m = 0; m < 0x200; ++m) {
                const uint32_t entry = Editor::Map16EntryAddress(machine.bus, 6, 0, m);
                std::set<uint16_t> own;
                for (uint32_t k = 0; k < 4; ++k) {
                    words[m][k] = static_cast<uint16_t>(machine.bus.Read8(entry + k * 2) | (machine.bus.Read8(entry + k * 2 + 1) << 8));
                    own.insert(words[m][k]);
                }
                for (const uint16_t w : own) ++users[w];
            }
            std::set<uint16_t> classWords;
            for (uint16_t m = 0; m < 0x200; ++m) {
                bool unique = true;
                for (const uint16_t w : words[m]) unique = unique && users[w] == 1;
                if (!unique) continue;
                pack->reskins[0].banked.push_back({m, {1, 1, 1, 1}});
                classWords.insert(words[m].begin(), words[m].end());
            }
            int placed = 0, misplaced = 0;
            if (const Randomizer::LevelEntry* e = find("1-1")) {
                Play(kSmb2, *e);
                bool reached = false;
                for (int f = 0; f < 4000 && playing && !reached; ++f) {
                    GameFrame(false);
                    reached = Games::PlayerInNormalPlay(GameX2(kSmb2), machine.bus.Wram(), levelFrameRan);
                }
                for (int f = 0; f < 240 && playing; ++f) {
                    GameFrame(false, Soup::Input::kRight);
                    for (uint16_t w = 0; w < 0x1000; ++w) {
                        if (machine.ppu.BgGuestTagAt(w) == 0) continue;
                        const uint8_t* v = machine.ppu.DebugVRAM() + static_cast<size_t>(w) * 2;
                        (classWords.count(static_cast<uint16_t>(v[0] | (v[1] << 8))) ? placed : misplaced)++;
                    }
                }
                StopPlaying();
            }
            pack = kept;
            char what[400];
            std::snprintf(what, sizeof what,
                          "SMB2's reskin draws its page where its metatiles are: 1-1 %s, %d words tagged, %zu of %zu tagged pixels the "
                          "page's (%zu elsewhere), at most %d sprite entries tagged; 1-2 %d words, %zu page pixels, %d sprite entries; "
                          "tiles with words of their own: %d tagged words theirs, %d not",
                          s11.reached ? "in play" : "NOT in play", s11.words, s11.magenta, s11.tagged, s11.strays, s11.objTags, s12.words,
                          s12.all, s12.objTags, placed, misplaced);
            check(s11.reached && s11.tagged > 20000 && s11.magenta * 100 >= s11.tagged * 90 && s11.strays == 0 && s11.objTags > 0 &&
                      s12.reached && s12.words == 0 && s12.all == 0 && s12.objTags == 0 && placed > 100 && misplaced == 0,
                  what);
        }
        // E9 step 7, the done-when: a pack past the VRAM budget. Four BG pages
        // of 1,024 tiles, every tile's pixels its own (4,096 distinct tiles;
        // VRAM holds 2,048 4bpp tiles at most), each page in colours of its
        // own; every metatile of SMB1 1-1, SMB2 1-1 and SMB3 1-1 banked word
        // by word across the four. In play, every tagged BG1 pixel the
        // picture shows must be the page's tile's pixel there (SMB1 and SMB2:
        // the word's tile and flips, modelled), and all four pages show; SMB3,
        // whose BG1 scroll at a frame's end is its status bar's, is held to
        // its pages' colours above the bar. Then where, for SMB1 and SMB3:
        // only the metatiles whose Map16 words are their own banked, every
        // tagged word must hold one of them (as SMB2's check above).
        if (cart && !mapsOnly && !startOnly && !smb3Only) {
            auto find = [&](const EditorGame& g, const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(g.index)) {
                    if (LevelName(g.index, e) == name) return &e;
                }
                return nullptr;
            };
            auto pagePixel = [](int k, int n, int p) {
                uint32_t h = static_cast<uint32_t>((k * 1024 + n) * 64 + p);
                h ^= h >> 7;
                h *= 0x9E3779B1u;
                h ^= h >> 15;
                return static_cast<uint8_t>(1 + h % 15);
            };
            // Page k's colour for index i (every row alike): red 16 + i, green
            // 4 + 6k, blue 3 -- a blue no level here has (the controls below).
            auto pageColour = [](int k, int i) { return static_cast<uint16_t>((16 + i) | ((4 + 6 * k) << 5) | (3 << 10)); };
            std::vector<Packs::GfxPage> pages(4);
            std::set<std::vector<uint8_t>> distinct;
            for (int k = 0; k < 4; ++k) {
                pages[k].tiles.resize(Packs::kGfxPageTiles * 32);
                for (int n = 0; n < static_cast<int>(Packs::kGfxPageTiles); ++n) {
                    std::array<uint8_t, 64> px{};
                    for (int p = 0; p < 64; ++p) px[static_cast<size_t>(p)] = pagePixel(k, n, p);
                    Packs::EncodeTile(px, 4, pages[k].tiles.data() + n * 32);
                    distinct.insert(std::vector<uint8_t>(pages[k].tiles.begin() + n * 32, pages[k].tiles.begin() + n * 32 + 32));
                }
                for (int i = 0; i < 128; ++i) pages[k].colours.push_back(pageColour(k, i % 16));
            }
            // A pixel's page and index, from its colour (none: -1).
            auto decode = [](uint32_t rgba, int& k, int& i) {
                const int r = static_cast<int>(rgba & 0xFF) >> 3, g = static_cast<int>((rgba >> 8) & 0xFF) >> 3, b = static_cast<int>((rgba >> 16) & 0xFF) >> 3;
                if (b != 3 || r < 17 || g < 4 || (g - 4) % 6 != 0 || g > 22) return false;
                k = (g - 4) / 6, i = r - 16;
                return true;
            };
            uint32_t smb3Level = 0;
            uint8_t smb3Tileset = 0;
            if (const Randomizer::LevelEntry* e = find(kSmb3, "1-1")) {
                Packs::PanelContent content;
                content.vanilla = e->id;
                uint32_t sprites = 0;
                std::string error;
                Packs::VanillaPanels(machine.bus)(content, smb3Tileset, smb3Level, sprites, error);
            }
            auto bankAll = [](Packs::Reskin& r, uint32_t keyBase, uint32_t count) {
                for (uint32_t m = 0; m < count; ++m) {
                    std::array<uint8_t, 4> page{};
                    for (uint32_t q = 0; q < 4; ++q) page[q] = static_cast<uint8_t>((m + q) % 4 + 1);
                    r.banked.push_back({keyBase | m, page});
                }
            };
            Packs::Reskin smb1{"Budget", Packs::Game::Smb1, {}, pages, {}};
            bankAll(smb1, 0, 0x100);
            Packs::Reskin smb2{"Budget 2", Packs::Game::Smb2u, {}, pages, {}};
            bankAll(smb2, 0, 0x200);
            Packs::Reskin smb3{"Budget 3", Packs::Game::Smb3, {}, pages, {}};
            bankAll(smb3, static_cast<uint32_t>(smb3Tileset) << 16, 0x200);
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            pack->reskins = {smb1, smb2, smb3};
            pack->areaReskins = {{Packs::Game::Smb1, 0x25, "Budget"}, {Packs::Game::Smb3, smb3Level, "Budget 3"}};
            for (uint32_t s = 0; s < 10; ++s) pack->areaReskins.push_back({Packs::Game::Smb2u, s, "Budget 2"});
            struct Seen {
                bool reached = false;
                size_t tagged = 0, right = 0, wrong = 0, covered = 0, strays = 0, statusBar = 0;
                std::array<size_t, 4> byPage{};
            };
            auto look = [&](const EditorGame& g, bool model) {
                Seen seen;
                const Randomizer::LevelEntry* e = find(g, "1-1");
                if (!e) return seen;
                Play(g, *e);
                for (int f = 0; f < 4000 && playing && !seen.reached; ++f) {
                    GameFrame(false);
                    seen.reached = Games::PlayerInNormalPlay(GameX2(g), machine.bus.Wram(), levelFrameRan);
                }
                for (int f = 0; f < 90 && playing; ++f) GameFrame(false, Soup::Input::kRight);
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                for (int y = 0; y < Soup::PPU::kScreenHeight; ++y) {
                    for (int x = 0; x < Soup::PPU::kScreenWidth; ++x) {
                        int k = -1, i = -1;
                        const bool family = decode(framebuffer[static_cast<size_t>(y) * 256 + static_cast<size_t>(x)], k, i);
                        if (family) ++seen.byPage[static_cast<size_t>(k)];
                        if (!model) {
                            seen.statusBar += family && y >= 193;
                            continue;
                        }
                        const uint8_t tag = machine.ppu.DebugBgGuestTagAtScreen(0, x, y);
                        if (tag == 0) {
                            seen.strays += family;
                            continue;
                        }
                        ++seen.tagged;
                        if (!family) {
                            ++seen.covered;
                            continue;
                        }
                        const Soup::PPU::BgPixelSource src = machine.ppu.DebugBgPixelSourceAtScreen(0, x, y);
                        const uint8_t* v = machine.ppu.DebugVRAM() + static_cast<size_t>(src.word) * 2;
                        const uint16_t word = static_cast<uint16_t>(v[0] | (v[1] << 8));
                        int px = src.mapX & 7, py = src.mapY & 7;
                        if (word & 0x4000) px = 7 - px;
                        if (word & 0x8000) py = 7 - py;
                        const int page = tag - Games::kPackBankFirst;
                        const bool same = k == page && i == pagePixel(page, word & 0x3FF, py * 8 + px);
                        (same ? seen.right : seen.wrong)++;
                    }
                }
                if (canvasDumpDir) {
                    Editor::LevelCanvas shot;
                    shot.screens = 1;
                    shot.height = Soup::PPU::kScreenHeight;
                    shot.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + "/e9_budget_" + g.spec + (pack ? "" : "_control") + ".bmp", shot);
                }
                StopPlaying();
                return seen;
            };
            const Seen b1 = look(kGames[0], true), b2 = look(kSmb2, true), b3 = look(kSmb3, false);
            const std::optional<Packs::Pack> budget = pack;
            pack.reset();
            const Seen c1 = look(kGames[0], false), c2 = look(kSmb2, false), c3 = look(kSmb3, false);
            pack = budget;
            auto none = [](const Seen& s) { return s.byPage[0] + s.byPage[1] + s.byPage[2] + s.byPage[3]; };
            auto allPages = [](const Seen& s) { return s.byPage[0] > 0 && s.byPage[1] > 0 && s.byPage[2] > 0 && s.byPage[3] > 0; };
            // Where, for SMB1 and SMB3: the metatiles whose four Map16 words
            // no other metatile of theirs has.
            auto placement = [&](const EditorGame& g, Packs::Reskin r, uint8_t gameX2, uint8_t tileset, uint32_t keyBase, uint32_t count,
                                 const Packs::Pack::AreaReskin& area) {
                std::map<uint16_t, int> users;
                std::vector<std::array<uint16_t, 4>> words(count);
                for (uint32_t m = 0; m < count; ++m) {
                    const uint32_t entry = Editor::Map16EntryAddress(machine.bus, gameX2, tileset, static_cast<uint16_t>(m));
                    std::set<uint16_t> own;
                    for (uint32_t q = 0; q < 4; ++q) {
                        words[m][q] = static_cast<uint16_t>(machine.bus.Read8(entry + q * 2) | (machine.bus.Read8(entry + q * 2 + 1) << 8));
                        own.insert(words[m][q]);
                    }
                    for (const uint16_t w : own) ++users[w];
                }
                std::set<uint16_t> theirs;
                r.banked.clear();
                for (uint32_t m = 0; m < count; ++m) {
                    bool unique = true;
                    for (const uint16_t w : words[m]) unique = unique && users[w] == 1;
                    if (!unique) continue;
                    r.banked.push_back({keyBase | m, {1, 1, 1, 1}});
                    theirs.insert(words[m].begin(), words[m].end());
                }
                pack->reskins = {r};
                pack->areaReskins = {area};
                std::pair<int, int> out{0, 0};
                const Randomizer::LevelEntry* e = find(g, "1-1");
                if (!e) return out;
                Play(g, *e);
                bool reached = false;
                for (int f = 0; f < 4000 && playing && !reached; ++f) {
                    GameFrame(false);
                    reached = Games::PlayerInNormalPlay(GameX2(g), machine.bus.Wram(), levelFrameRan);
                }
                // A frame's tags are for the camera its main code moved to, and
                // the columns that brings in reach VRAM in the next VBlank: the
                // tags are held to the next frame's VRAM.
                std::vector<uint16_t> tagged;
                for (int f = 0; f < 240 && playing; ++f) {
                    GameFrame(false, Soup::Input::kRight);
                    for (const uint16_t w : tagged) {
                        const uint8_t* v = machine.ppu.DebugVRAM() + static_cast<size_t>(w) * 2;
                        (theirs.count(static_cast<uint16_t>(v[0] | (v[1] << 8))) ? out.first : out.second)++;
                    }
                    tagged.clear();
                    for (uint32_t w = 0; w < 0x8000; ++w) {
                        if (machine.ppu.BgGuestTagAt(static_cast<uint16_t>(w)) != 0) tagged.push_back(static_cast<uint16_t>(w));
                    }
                }
                StopPlaying();
                return out;
            };
            const auto p1 = placement(kGames[0], smb1, 2, 0, 0, 0x100, {Packs::Game::Smb1, 0x25, "Budget"});
            const auto p3 = placement(kSmb3, smb3, 8, smb3Tileset, static_cast<uint32_t>(smb3Tileset) << 16, 0x200,
                                      {Packs::Game::Smb3, smb3Level, "Budget 3"});
            pack = kept;
            char what[1000];
            std::snprintf(what, sizeof what,
                          "a pack past the VRAM budget (%zu distinct tiles on 4 pages) draws right: SMB1 1-1 %s, %zu of %zu tagged pixels the "
                          "page tile's own (%zu wrong, %zu covered, %zu page pixels untagged), pages %zu/%zu/%zu/%zu; SMB2 1-1 %s, %zu of %zu "
                          "(%zu wrong, %zu covered, %zu untagged), pages %zu/%zu/%zu/%zu; SMB3 1-1 %s, pages %zu/%zu/%zu/%zu, %zu in the "
                          "status bar; without the pack %zu/%zu/%zu page-coloured pixels; where: SMB1 %d tagged words their own "
                          "metatiles', %d not; SMB3 %d, %d",
                          distinct.size(), b1.reached ? "in play" : "NOT in play", b1.right, b1.tagged, b1.wrong, b1.covered, b1.strays,
                          b1.byPage[0], b1.byPage[1], b1.byPage[2], b1.byPage[3], b2.reached ? "in play" : "NOT in play", b2.right, b2.tagged,
                          b2.wrong, b2.covered, b2.strays, b2.byPage[0], b2.byPage[1], b2.byPage[2], b2.byPage[3],
                          b3.reached ? "in play" : "NOT in play", b3.byPage[0], b3.byPage[1], b3.byPage[2], b3.byPage[3], b3.statusBar, none(c1),
                          none(c2), none(c3), p1.first, p1.second, p3.first, p3.second);
            check(distinct.size() == 4096 && b1.reached && b1.tagged > 20000 && b1.right * 100 >= b1.tagged * 80 && b1.wrong == 0 &&
                      b1.strays == 0 && allPages(b1) && b2.reached && b2.tagged > 20000 && b2.right * 100 >= b2.tagged * 80 && b2.wrong == 0 &&
                      b2.strays == 0 && allPages(b2) && b3.reached && allPages(b3) && b3.statusBar == 0 && c1.reached && c2.reached &&
                      c3.reached && none(c1) == 0 && none(c2) == 0 && none(c3) == 0 && p1.first > 100 && p1.second == 0 &&
                      p3.first > 100 && p3.second == 0,
                  what);
        }
        // The remap view's canvases (its step 6): a pack area's canvas, drawn
        // by the level editors' builders, with a reskin whose one magenta page
        // banks every metatile, against the same canvas with none -- SMB1's
        // 1-1, SMB3's 1-1 and SMB2's 1-1 sublevel 0, copied from the
        // cartridge. The banked cells come from the page; without, nothing does.
        if (cart && !mapsOnly && !startOnly && !smb3Only) {
            Packs::GfxPage page;
            for (size_t t = 0; t < Packs::kGfxPageTiles; ++t) {
                for (int row = 0; row < 8; ++row) page.tiles.insert(page.tiles.end(), {0xFF, 0x00});
                page.tiles.insert(page.tiles.end(), 16, 0x00);
            }
            page.colours.assign(128, 0x7C1F); // magenta
            auto magenta = [](const Editor::LevelCanvas& c) {
                return static_cast<size_t>(std::count_if(c.rgba.begin(), c.rgba.end(), [](uint32_t px) { return (px & 0x00FFFFFFu) == 0x00FF00FFu; }));
            };
            auto banked = [&](Packs::Game game, uint32_t keyBase, uint32_t count) {
                Packs::Reskin r{"Canvas", game, {}, {page}, {}};
                for (uint32_t m = 0; m < count; ++m) r.banked.push_back({keyBase | m, {1, 1, 1, 1}});
                return Packs::BuildReskinPatches(r);
            };
            auto reset = [&] {
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                Packs::ClearExpansion(machine.bus);
            };
            std::string error;
            struct Pair {
                size_t with = 0, without = 0, pixels = 0;
            };
            Pair p1, p3, p2;
            if (const std::optional<Packs::Level> l = Packs::SmbVanillaLevelReached(machine.bus, Packs::Game::Smb1, 0, 0, "canvas")) {
                const auto a = Editor::BuildSmbAreaCanvas(*cart, machine, Packs::Game::Smb1, l->smbAreas[0], 0, error, banked(Packs::Game::Smb1, 0, 0x100));
                reset();
                const auto b = Editor::BuildSmbAreaCanvas(*cart, machine, Packs::Game::Smb1, l->smbAreas[0], 0, error);
                reset();
                if (a && b) p1 = {magenta(*a), magenta(*b), a->rgba.size()};
            }
            if (const Randomizer::LevelEntry* e = [&]() -> const Randomizer::LevelEntry* {
                    for (const Randomizer::LevelEntry& x : Randomizer::Levels(kSmb3.index)) {
                        if (LevelName(kSmb3.index, x) == "1-1") return &x;
                    }
                    return nullptr;
                }()) {
                Packs::PanelContent content;
                content.vanilla = e->id;
                uint8_t tileset = 0;
                uint32_t level = 0, sprites = 0;
                Packs::VanillaPanels(machine.bus)(content, tileset, level, sprites, error);
                if (const std::optional<Packs::Level> l = Packs::Smb3VanillaLevel(machine.bus, level, sprites, tileset, "canvas")) {
                    reset();
                    const auto a = Editor::BuildSmb3AreaCanvas(*cart, machine, l->smb3Areas[0], tileset, error,
                                                               banked(Packs::Game::Smb3, static_cast<uint32_t>(tileset) << 16, 0x200));
                    reset();
                    const auto b = Editor::BuildSmb3AreaCanvas(*cart, machine, l->smb3Areas[0], tileset, error);
                    reset();
                    if (a && b) p3 = {magenta(a->picture), magenta(b->picture), a->picture.rgba.size()};
                }
            }
            if (const std::optional<Packs::Level> l = Packs::Smb2VanillaLevel(machine.bus, 0, "canvas")) {
                reset();
                const auto a = Editor::BuildSmb2AreaCanvas(*cart, machine, *l, 0, error, banked(Packs::Game::Smb2u, 0, 0x200));
                reset();
                const auto b = Editor::BuildSmb2AreaCanvas(*cart, machine, *l, 0, error);
                reset();
                if (a && b) p2 = {magenta(a->picture), magenta(b->picture), a->picture.rgba.size()};
            }
            char what[400];
            std::snprintf(what, sizeof what,
                          "a pack area's canvas draws its reskin's banked cells from the page: SMB1 1-1 %zu of %zu pixels (%zu without), "
                          "SMB3 1-1 %zu of %zu (%zu), SMB2 1-1 %zu of %zu (%zu)",
                          p1.with, p1.pixels, p1.without, p3.with, p3.pixels, p3.without, p2.with, p2.pixels, p2.without);
            check(p1.pixels > 0 && p1.with * 2 > p1.pixels && p1.without == 0 && p3.pixels > 0 && p3.with * 2 > p3.pixels &&
                      p3.without == 0 && p2.pixels > 0 && p2.with * 2 > p2.pixels && p2.without == 0,
                  what);
        }
        if (e9Only) mapsOnly = startOnly = smb3Only = true; // (the rest skipped)
        if (smb2Only) mapsOnly = startOnly = smb3Only = true; // (the rest skipped)
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) break;
            const std::span<const Randomizer::LevelEntry> levels = Randomizer::Levels(game.index);
            if (levels.empty()) {
                check(false, std::string(game.name) + ": the catalogue lists its levels");
                continue;
            }
            Play(game, levels[0]);
            const bool started = playing && playingRequest && cart->ActiveGameX2() == playingRequest->gameX2;
            // Each frame's picture, as the viewport shows it; `lit` is the most
            // pixels other than black on any one of them. (Not the last frame's:
            // SMB1 puts the player in control while the screen is still dark
            // between the preview's fade-out and the level's fade-in.)
            int inControlAt = -1;
            size_t lit = 0;
            for (int f = 0; f < 4000 && playing && inControlAt < 0; ++f) {
                GameFrame(false);
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                lit = std::max(lit, static_cast<size_t>(std::count_if(framebuffer.begin(), framebuffer.end(), [](uint32_t px) {
                                   return (px & 0x00FFFFFFu) != 0;
                               })));
                if (cart->KillForDeathLink()) inControlAt = f; // in control: and now dying
            }
            const size_t before = results.size();
            for (int f = 0; f < 2000 && playing && results.size() == before; ++f) GameFrame(false);
            const bool died = results.size() > before && results.back().result == Games::ForeignResult::Died;
            Retry();
            for (int f = 0; f < 120 && playing; ++f) GameFrame(false);
            const bool retried = playing && cart->Testing() && cart->ActiveGameX2() == playingRequest->gameX2;
            StopPlaying();
            const bool back = !playing && cart && !cart->Testing() && cart->ActiveGameX2() == 0;
            char what[256];
            std::snprintf(what, sizeof what,
                          "%s %s: plays in the editor (in control after %d frames, %zu pixels lit), the death is "
                          "listed, R starts it again, Esc comes back",
                          game.name, LevelName(game.index, levels[0]).c_str(), inControlAt, lit);
            check(started && inControlAt >= 0 && lit > 1000 && died && retried && back, what);
        }
        // The toggles reach the game: as Luigi, with a power-up and a star,
        // read once he is in normal play.
        auto inPlay = [&](const EditorGame& game) {
            for (int f = 0; f < 4000 && playing; ++f) {
                GameFrame(false);
                if (Games::PlayerInNormalPlay(GameX2(game), machine.bus.Wram(), levelFrameRan)) return true;
            }
            return false;
        };
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) break;
            // (SMB2 keeps no power-up between levels and starts no star: the
            // character alone.)
            toggles = TestToggles{1, game.index == 3 ? 3 : game.index == 2 ? 0 : 2, game.index <= 1, false};
            Play(game, Randomizer::Levels(game.index)[0]);
            const bool reached = inPlay(game);
            const uint8_t* wram = machine.bus.Wram();
            // The star is given on the level's first frame of play
            // (ForeignStarAtStart), which can come just after the first one
            // PlayerInNormalPlay sees: the most the timer held over a second.
            uint8_t starTimer = wram[0x07AF];
            for (int f = 0; f < 60 && playing && game.index <= 1; ++f) {
                GameFrame(false);
                starTimer = std::max(starTimer, wram[0x07AF]);
            }
            bool ok = false;
            char what[200];
            if (game.index == 2) {
                // $8F Player_CharacterGFXSet (Luigi's: 3, Game::CharacterGfxSet).
                ok = reached && wram[0x008F] == 3;
                std::snprintf(what, sizeof what, "%s: the toggles reach the game (graphics set %u: Luigi)", game.name, wram[0x008F]);
            } else if (game.index == 3) {
                // $0726 the current character, $BB Level_Player_CurrentPowerUp (3: Raccoon).
                ok = reached && wram[0x0726] == 1 && wram[0x00BB] == 3;
                std::snprintf(what, sizeof what, "%s: the toggles reach the game (character %u, power-up %u: Luigi, Raccoon)",
                              game.name, wram[0x0726], wram[0x00BB]);
            } else {
                // $0753 the current character, $0756 the power-up (2: Fire), $07AF the star timer.
                ok = reached && wram[0x0753] == 1 && wram[0x0756] == 2 && starTimer != 0;
                std::snprintf(what, sizeof what,
                              "%s: the toggles reach the game (character %u, power-up %u, star timer %u: Luigi, Fire, a star)",
                              game.name, wram[0x0753], wram[0x0756], starTimer);
            }
            check(ok, what);
            StopPlaying();
        }
        // Every level starts where it says: the world and level the game is
        // in once the player is in normal play are the ones asked for
        // (SMB1/SMBLL $075F and $075C, SMB2 $0533 the level ID, SMB3 $0727 the
        // world, and an airship's own tileset).
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) break;
            const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(game.index);
            int right = 0;
            std::string wrong;
            for (const Randomizer::LevelEntry& entry : list) {
                Play(game, entry);
                const bool reached = inPlay(game);
                const uint8_t* wram = machine.bus.Wram();
                // An SMB3 airship (worlds 1-7) is its airship: tileset $0A at $070A,
                // not its map position's throne room.
                const bool airship = game.index == 3 && entry.kind == Randomizer::LevelKind::WorldBoss && entry.world < 7;
                const size_t id = static_cast<size_t>(&entry - list.data()); // (SMB2's level ID: its catalogue index)
                const bool ok = reached && (game.index == 3   ? wram[0x0727] == entry.world && (!airship || wram[0x070A] == 0x0A)
                                            : game.index == 2 ? wram[0x0533] == id
                                                              : wram[0x075F] == entry.world && wram[0x075C] == entry.level);
                if (ok) {
                    ++right;
                } else if (wrong.size() < 160) {
                    char text[48];
                    if (game.index == 2) {
                        std::snprintf(text, sizeof text, " %s->$%02X", LevelName(game.index, entry).c_str(), wram[0x0533]);
                    } else {
                        std::snprintf(text, sizeof text, " %s->%u-%u", LevelName(game.index, entry).c_str(),
                                      (game.index == 3 ? wram[0x0727] : wram[0x075F]) + 1u, game.index == 3 ? 0u : wram[0x075C] + 1u);
                    }
                    wrong += reached ? text : " " + LevelName(game.index, entry) + "->(not in play)";
                }
                StopPlaying();
            }
            check(right == static_cast<int>(list.size()), std::string(game.name) + ": every level starts where it says (" +
                                                              std::to_string(right) + " of " + std::to_string(list.size()) +
                                                              ")" + wrong);
        }

        // Invincibility, both ways: small Mario walks right into 1-1's first
        // enemy. Without it the death is listed; with it, none is. The Lost
        // Levels' 1-1 has no enemy in the way (he stops at the first pipe), so
        // there the check is the timer: kTimerHurt held through all of normal
        // play with it, not without -- the same branch of KeepInvulnerable as
        // SMB1's, whose walk proves what it does.
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) break;
            if (game.index == kSmb2.index) continue; // (the hearts: SMB2's first enemies hurt, not kill)
            int deaths[2] = {};
            bool timerHeld[2] = {true, true};
            for (int invincible = 0; invincible < 2; ++invincible) {
                toggles = TestToggles{0, 0, false, invincible != 0};
                Play(game, Randomizer::Levels(game.index)[0]);
                inPlay(game);
                const size_t before = results.size();
                for (int f = 0; f < 900 && playing; ++f) {
                    GameFrame(false, Soup::Input::kRight);
                    if (Games::PlayerInNormalPlay(GameX2(game), machine.bus.Wram(), levelFrameRan)) {
                        const uint8_t timer = machine.bus.Wram()[0x07AE]; // SMB1/SMBLL kTimerHurt
                        timerHeld[invincible] = timerHeld[invincible] && (game.index == 3 || timer != 0);
                    }
                }
                for (size_t i = before; i < results.size(); ++i) {
                    if (results[i].result == Games::ForeignResult::Died) ++deaths[invincible];
                }
                StopPlaying();
            }
            char what[200];
            if (game.index == 1) {
                std::snprintf(what, sizeof what, "%s: invincibility holds the hurt timer through normal play (%s without, %s with)",
                              game.name, timerHeld[0] ? "held" : "not held", timerHeld[1] ? "held" : "not held");
                check(!timerHeld[0] && timerHeld[1], what);
                continue;
            }
            std::snprintf(what, sizeof what,
                          "%s: walking right into 1-1's first enemy, %d death(s) without invincibility, %d with it",
                          game.name, deaths[0], deaths[1]);
            check(deaths[0] > 0 && deaths[1] == 0, what);
        }
        toggles = TestToggles{};

        // E1 step 4: "Play from here" and the results on the canvas.
        //  - SMB1 / The Lost Levels: 1-1 from screen 5 is in normal play on
        //    screen 5 (the player's X page, the camera's $071A); a death there
        //    is marked on 1-1's canvas, in its area, on screen 5, at the
        //    ground's height.
        //  - SMB3: 1-1 from a spot is in normal play there -- his X as asked,
        //    the camera $80 to his left -- standing on the ground the canvas
        //    shows, and the screen is the canvas's at the camera (more of it
        //    than of the level's start).
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || smb3Only) break;
            if (game.index == kSmb2.index) continue; // (SMB2's starts name no screen)
            const Randomizer::LevelEntry& first = Randomizer::Levels(game.index)[0];
            const std::optional<Editor::LevelCanvas> built = BuildCanvas(game, first);
            const uint32_t area = canvasArea;
            const std::string key = PlaySpecFor(game, first);
            marks.erase(key);
            const uint8_t* wram = machine.bus.Wram();
            if (game.index != kSmb3.index) {
                Play(game, first, Spot{{5 * 256 + 100, 208}});
                const bool reached = inPlay(game);
                for (int f = 0; f < 90 && playing; ++f) GameFrame(false);
                const std::optional<Editor::PlayerSpot> standing = Editor::PlayerSpotNow(GameX2(game), wram);
                const uint8_t page = wram[0x0078], camera = wram[0x071A];
                cart->KillForDeathLink();
                for (int f = 0; f < 600 && playing && marks[key].empty(); ++f) GameFrame(false);
                StopPlaying();
                const Editor::TestMark mark = marks[key].empty() ? Editor::TestMark{} : marks[key].back();
                char what[320];
                std::snprintf(what, sizeof what,
                              "%s 1-1 from screen 5: in normal play on screen %u (camera's screen %u), standing at (%d, %d); "
                              "its death marked on the canvas at (%d, %d), area $%02X (the canvas's $%02X)",
                              game.name, page, camera, standing ? standing->x : -1, standing ? standing->y : -1, mark.x, mark.y,
                              mark.area, area);
                check(built && reached && page == 5 && camera == 5 && standing && standing->y == 208 &&
                          mark.result == Games::ForeignResult::Died && mark.area == area && (mark.x >> 8) == 5 && mark.y == 208,
                      what);
                continue;
            }
            // SMB3: where the player stands at the level's own start, then a
            // start further on at the same height.
            Play(game, first);
            inPlay(game);
            for (int f = 0; f < 60 && playing; ++f) GameFrame(false);
            const std::optional<Editor::PlayerSpot> home = Editor::PlayerSpotNow(8, wram);
            StopPlaying();
            // A spot past the start, its feet on the first thing drawn in its
            // column (1-1's raised ground there, not the start's height).
            constexpr int kAskX = 0x2C0;
            int feet = 0;
            while (built && feet < built->height &&
                   (built->rgba[static_cast<size_t>(feet) * built->Width() + kAskX + 8] & 0x00FFFFFFu) == 0) {
                ++feet;
            }
            Play(game, first, Spot{{kAskX, feet}});
            const bool reached = inPlay(game);
            const int cameraAtStart = wram[0x12] << 8 | wram[0x0210];
            for (int f = 0; f < 90 && playing; ++f) GameFrame(false);
            const std::optional<Editor::PlayerSpot> standing = Editor::PlayerSpotNow(8, wram);
            const int cameraX = wram[0x12] << 8 | wram[0x0210];
            machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
            const bool alive = playing && cart->Testing();
            // The screen's top 160 rows against the canvas at camera X (and,
            // for contrast, at the level's start), at the best-matching height:
            // how many of the canvas's drawn pixels there the screen shows (the
            // canvas has BG1 alone over black; the screen has the sky, the
            // background and the sprites too).
            auto matching = [&](int atX) {
                size_t best = 0;
                for (int dy = 0; built && dy + 160 <= built->height; ++dy) {
                    size_t same = 0;
                    for (int y = 0; y < 160; ++y) {
                        for (int x = 0; x < 256 && atX + x < built->Width(); ++x) {
                            const uint32_t px = built->rgba[static_cast<size_t>(dy + y) * built->Width() + atX + x];
                            same += (px & 0x00FFFFFFu) != 0 && framebuffer[static_cast<size_t>(y) * 256 + x] == px;
                        }
                    }
                    best = std::max(best, same);
                }
                return best;
            };
            const size_t here = matching(cameraX), atStart = matching(0);
            if (canvasDumpDir && built) {
                Editor::LevelCanvas screen;
                screen.screens = 1;
                screen.height = Soup::PPU::kScreenHeight;
                screen.rgba.assign(framebuffer.begin(), framebuffer.end());
                WriteBmp(std::string(canvasDumpDir) + "/from_here_smb3_screen.bmp", screen);
                WriteBmp(std::string(canvasDumpDir) + "/from_here_smb3_canvas.bmp", *built);
            }
            const size_t before = results.size();
            for (int f = 0; f < 30 && playing; ++f) GameFrame(false);
            const bool stillAlive = results.size() == before;
            cart->KillForDeathLink();
            for (int f = 0; f < 600 && playing && marks[key].empty(); ++f) GameFrame(false);
            StopPlaying();
            const Editor::TestMark mark = marks[key].empty() ? Editor::TestMark{} : marks[key].back();
            const int wantX = (kAskX & ~0x0F) | 0x08;
            char what[400];
            std::snprintf(what, sizeof what,
                          "%s 1-1 from X $%03X on what the canvas draws there (feet %d): in normal play at (%d, %d), the camera at $%03X "
                          "(then $%03X), alive; the screen is the canvas's there (%zu of its drawn pixels shown; at the start, %zu); its "
                          "death marked at (%d, %d), area $%08X (the canvas's $%08X)",
                          game.name, kAskX, feet, standing ? standing->x : -1, standing ? standing->y : -1, cameraAtStart, cameraX,
                          here, atStart, mark.x, mark.y, mark.area, area);
            check(built && home && reached && alive && stillAlive && standing && standing->x == wantX && std::abs(standing->y - feet) <= 2 &&
                      std::abs(cameraAtStart - (wantX - 0x80)) <= 8 && here > 1000 && here > atStart * 10 &&
                      mark.result == Games::ForeignResult::Died && mark.area == area && mark.x == wantX && mark.y == standing->y,
                  what);
        }
        // An SMB3 pack level (E1 step 5): 1-1 copied into a pack, played in
        // no slot, draws the cartridge's 1-1 and plays, and plays from here.
        if (cart && !mapsOnly && !smb3Only) {
            const Randomizer::LevelEntry& first = Randomizer::Levels(kSmb3.index)[0];
            const std::optional<Editor::LevelCanvas> vanilla = BuildCanvas(kSmb3, first);
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            Packs::PanelContent content;
            content.vanilla = first.id;
            uint8_t tileset = 0;
            uint32_t level = 0, sprites = 0;
            std::string error;
            if (Packs::VanillaPanels(machine.bus)(content, tileset, level, sprites, error)) {
                Packs::Level copy;
                copy.name = "1-1's copy";
                copy.game = Packs::Game::Smb3;
                copy.smb3Tileset = tileset;
                Packs::Smb3Area a;
                const size_t length = Packs::Smb3LevelLength(machine.bus, level, tileset); // to its $FF
                for (uint32_t k = level; k < level + length; ++k) a.level.push_back(machine.bus.Read8(k));
                const size_t n = Packs::Smb3SpriteListLength(machine.bus, sprites);
                for (size_t k = 0; k < n; ++k) a.sprites.push_back(machine.bus.Read8(sprites + static_cast<uint32_t>(k)));
                a.identity = level;
                copy.smb3Areas.push_back(std::move(a));
                pack->levels.push_back(std::move(copy));
            }
            const std::optional<Editor::LevelCanvas> packed = pack->levels.empty() ? std::nullopt : BuildPackCanvas(0);
            const bool same = vanilla && packed && vanilla->rgba == packed->rgba && vanilla->height == packed->height;
            PlayPackLevel(0, Spot{{0x2A0, 0}});
            const bool reached = inPlay(kSmb3);
            const int x = machine.bus.Wram()[0x43] << 8 | machine.bus.Wram()[0x5E];
            const int uses = playPack ? playPack->Uses() : 0;
            StopPlaying();
            pack = kept;
            char what[240];
            std::snprintf(what, sizeof what,
                          "an SMB3 pack level (1-1's copy) draws as the cartridge's 1-1 (%s) and plays from here (%s, X $%03X, %d area "
                          "loads from the pack)%s%s",
                          same ? "the same" : "NOT the same", reached ? "in play" : "NOT in play", x, uses,
                          canvasNote.empty() ? "" : ": ", canvasNote.c_str());
            check(same && reached && x == 0x2A8 && uses > 0, what);
        }
        // A vertical SMB3 level. The cartridge's four vertical areas are all
        // second areas (a pipe's), so a pack level made of the first of them
        // is the test:
        //  - the game draws it one screen wide and its screens tall, and its
        //    bytes drawn by Editor::BuildSmb3AreaCanvas are that picture;
        //  - "Play from here" on a screen halfway up it is in normal play
        //    there, standing on what the canvas draws, the screen the canvas's
        //    at the camera's Y, and a death is marked where he stood.
        if (cart && !mapsOnly) {
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            uint8_t tileset = 0;
            uint32_t where = 0;
            for (const Packs::Smb3VanillaAreaRef& a : Packs::Smb3VanillaAreas(machine.bus)) {
                if (!(machine.bus.Read8(a.level + 8) & 0x10)) continue;
                if (std::optional<Packs::Level> copy = Packs::Smb3VanillaLevel(machine.bus, a.level, a.sprites, a.tileset, "vertical")) {
                    pack->levels.push_back(std::move(*copy));
                    tileset = a.tileset, where = a.level;
                    break;
                }
            }
            // The cartridge level it is the second area of (a pipe leads there).
            std::string owner = "no level's";
            for (size_t i = 0; where != 0 && i < Randomizer::Levels(kSmb3.index).size(); ++i) {
                const Randomizer::LevelEntry& entry = Randomizer::Levels(kSmb3.index)[i];
                Packs::PanelContent content;
                content.vanilla = entry.id;
                uint8_t t = 0;
                uint32_t level = 0, sprites = 0;
                std::string error;
                if (Packs::VanillaPanels(machine.bus)(content, t, level, sprites, error) &&
                    (machine.bus.Read8(level) | machine.bus.Read8(level + 1) << 8 | machine.bus.Read8(level + 2) << 16) == where) {
                    owner = LevelName(kSmb3.index, entry) + "'s (catalogue entry " + std::to_string(i) + ")";
                    break;
                }
            }
            const std::optional<Editor::LevelCanvas> built = pack->levels.empty() ? std::nullopt : BuildPackCanvas(0);
            if (built && canvasDumpDir) WriteBmp(std::string(canvasDumpDir) + "/from_here_smb3_vertical_canvas.bmp", *built);
            size_t differ = 0;
            bool sameSize = false;
            if (built) {
                std::string error;
                const std::optional<Editor::Smb3AreaCanvas> own =
                    Editor::BuildSmb3AreaCanvas(*cart, machine, pack->levels[0].smb3Areas[0], tileset, error);
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                Packs::ClearExpansion(machine.bus);
                sameSize = own && own->picture.rgba.size() == built->rgba.size() && own->picture.vertical;
                for (size_t i = 0; sameSize && i < built->rgba.size(); ++i) differ += own->picture.rgba[i] != built->rgba[i];
            }
            const int screens = built ? built->height / Editor::LevelCanvas::kVerticalScreenHeight : 0;
            const int screen = screens / 2;
            // A spot on that screen: the first column (from the left) with
            // three empty metatiles above something drawn, its feet there.
            int askX = -1, feet = -1;
            for (int column = 1; built && column < 15 && askX < 0; ++column) {
                int empty = 0;
                for (int y = screen * Editor::LevelCanvas::kVerticalScreenHeight; y < (screen + 1) * Editor::LevelCanvas::kVerticalScreenHeight - 16; ++y) {
                    const bool drawn = (built->rgba[static_cast<size_t>(y) * built->Width() + column * 16 + 8] & 0x00FFFFFFu) != 0;
                    if (!drawn) {
                        ++empty;
                    } else if (empty >= 48) {
                        askX = column * 16, feet = y & ~0x0F; // (a pipe's top row is its black outline)
                        break;
                    } else {
                        empty = 0;
                    }
                }
            }
            const std::string key = PackLevelKey(0);
            marks.erase(key);
            const uint8_t* wram = machine.bus.Wram();
            bool reached = false, alive = false;
            std::optional<Editor::PlayerSpot> standing;
            int cameraY = -1, spriteCameraY = -1;
            size_t here = 0, elsewhere = 0;
            Editor::TestMark mark;
            if (askX >= 0) {
                const size_t before = results.size();
                PlayPackLevel(0, Spot{{askX, feet}});
                reached = inPlay(kSmb3);
                for (int f = 0; f < 90 && playing; ++f) GameFrame(false);
                standing = Editor::PlayerSpotNow(8, wram);
                cameraY = wram[0x0217] << 8 | wram[0x0216];       // Layer 1's (BG1VOFS)
                spriteCameraY = wram[0x0542] << 8 | wram[0x0543]; // the sprites' and the player's
                machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                alive = playing && cart->Testing() && results.size() == before;
                // The screen's top 160 rows against the canvas at the
                // camera's Y (Layer 1 is drawn a row lower) and, for contrast,
                // at the level's own start (its bottom screen).
                auto matching = [&](int atY) {
                    size_t best = 0;
                    for (int dy = std::max(0, atY - 2); dy <= atY + 2 && dy + 160 <= built->height; ++dy) {
                        size_t same = 0;
                        for (int y = 0; y < 160; ++y) {
                            for (int x = 0; x < 256; ++x) {
                                const uint32_t px = built->rgba[static_cast<size_t>(dy + y) * built->Width() + x];
                                same += (px & 0x00FFFFFFu) != 0 && framebuffer[static_cast<size_t>(y) * 256 + x] == px;
                            }
                        }
                        best = std::max(best, same);
                    }
                    return best;
                };
                here = matching(cameraY);
                elsewhere = matching(built->height - Editor::LevelCanvas::kVerticalScreenHeight);
                if (canvasDumpDir) {
                    Editor::LevelCanvas shot;
                    shot.screens = 1;
                    shot.height = Soup::PPU::kScreenHeight;
                    shot.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + "/from_here_smb3_vertical_screen.bmp", shot);
                }
                cart->KillForDeathLink();
                for (int f = 0; f < 600 && playing && marks[key].empty(); ++f) GameFrame(false);
                StopPlaying();
                if (!marks[key].empty()) mark = marks[key].back();
            }
            marks.erase(key);
            pack = kept;
            const int wantX = (askX & ~0x0F) | 0x08;
            char what[480];
            std::snprintf(what, sizeof what,
                          "SMB3's vertical area $%06X (%s second area) as a pack level: drawn %d screens tall (%s; from its own bytes, %zu pixels differ); from (%d, %d) on screen %d it is in normal play at (%d, %d), "
                          "alive, the camera's Y $%03X (the sprites' $%03X); the screen is the canvas's there (%zu of its drawn pixels shown; at the start, %zu); "
                          "its death marked at (%d, %d), area %u (a pack level's start area is 0)",
                          where, owner.c_str(), screens, built && built->vertical && built->Width() == 256 ? "one screen wide" : "NOT one screen wide",
                          sameSize ? differ : built ? built->rgba.size() : 0, askX, feet, screen,
                          standing ? standing->x : -1, standing ? standing->y : -1, cameraY, spriteCameraY, here, elsewhere, mark.x, mark.y, mark.area);
            check(built && built->vertical && built->Width() == 256 && screens >= 3 && sameSize && differ == 0 && askX >= 0 && reached &&
                      alive && standing &&
                      standing->x == wantX && std::abs(standing->y - feet) <= 2 && standing->y / Editor::LevelCanvas::kVerticalScreenHeight == screen &&
                      cameraY == screen * Editor::LevelCanvas::kVerticalScreenHeight && spriteCameraY == cameraY && here > 1000 &&
                      here > elsewhere * 2 && mark.result == Games::ForeignResult::Died && mark.area == 0 &&
                      mark.x == wantX && mark.y == standing->y,
                  what);
        }
        // E6 step 2: a reskin reaches the levels that name it, and no other.
        //  - SMB1: 1-1 (area $25) with its ground's four tiles (FG_Grassland's
        //    $208/$209/$218/$219) and a colour of its row 6 changed -- in
        //    VRAM and CGRAM there; 4-1, which loads the same file into the
        //    same tiles, has the cartridge's.
        //  - SMB3: 1-1 with a tile of FG_ConstructedPlains changed; 1-3, the
        //    same graphics setting, has the cartridge's.
        //  - Nothing is left on the ROM after either.
        if (cart && !mapsOnly && !startOnly) {
            auto find = [&](const EditorGame& g, const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(g.index)) {
                    if (LevelName(g.index, e) == name) return &e;
                }
                return nullptr;
            };
            auto made = [](uint32_t seed) { // a generated 4bpp tile
                std::vector<uint8_t> t(32);
                for (size_t k = 0; k < t.size(); ++k) t[k] = static_cast<uint8_t>(seed * 37 + k * 11 + 5);
                return t;
            };
            auto vramTile = [&](uint32_t word) {
                const uint8_t* v = machine.ppu.DebugVRAM();
                return std::vector<uint8_t>(v + 2 * word, v + 2 * word + 32);
            };
            auto romTile = [&](uint32_t address) {
                std::vector<uint8_t> t(32);
                for (size_t k = 0; k < t.size(); ++k) t[k] = machine.bus.Read8(address + static_cast<uint32_t>(k));
                return t;
            };
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            constexpr std::array<uint32_t, 4> kGround{0x208, 0x209, 0x218, 0x219};
            Packs::Reskin grass{"Grass", Packs::Game::Smb1, {}};
            for (uint32_t n : kGround) grass.runs.push_back({0x09C000 + (n - 0x200) * 32, made(n)});
            grass.runs.push_back({0x04B603 + 2, {0x1F, 0x7C}}); // 1-1's row 6 (pool row $31), colour 1
            uint32_t smb3Level = 0;
            if (const Randomizer::LevelEntry* e = find(kSmb3, "1-1")) {
                Packs::PanelContent content;
                content.vanilla = e->id;
                uint8_t t = 0;
                uint32_t sprites = 0;
                std::string error;
                Packs::VanillaPanels(machine.bus)(content, t, smb3Level, sprites, error);
            }
            Packs::Reskin plains{"Plains", Packs::Game::Smb3, {{0x30C000 + 0x10 * 32, made(0x10)}}};
            pack->reskins = {grass, plains};
            pack->areaReskins = {{Packs::Game::Smb1, 0x25, "Grass"}, {Packs::Game::Smb3, smb3Level, "Plains"}};
            // Each level played to normal play; what its VRAM, CGRAM and the
            // ROM's graphics layer hold then.
            struct Seen {
                bool reached = false, layer = false;
                std::vector<std::vector<uint8_t>> tiles;
                uint16_t colour = 0;
            };
            auto look = [&](const EditorGame& g, const char* name, const std::vector<uint32_t>& words) {
                Seen seen;
                const Randomizer::LevelEntry* e = find(g, name);
                if (!e) return seen;
                Play(g, *e);
                seen.reached = inPlay(g);
                for (int f = 0; f < 10 && playing; ++f) GameFrame(false);
                seen.layer = machine.bus.RomLayerSet(Soup::RomLayer::Graphics);
                for (uint32_t w : words) seen.tiles.push_back(vramTile(w));
                const uint8_t* cg = machine.ppu.DebugCGRAM();
                seen.colour = static_cast<uint16_t>(cg[(6 * 16 + 1) * 2] | cg[(6 * 16 + 1) * 2 + 1] << 8);
                StopPlaying();
                return seen;
            };
            std::vector<uint32_t> groundWords;
            for (uint32_t n : kGround) groundWords.push_back(0x1000 + 16 * n);
            const Seen in11 = look(kGames[0], "1-1", groundWords), in41 = look(kGames[0], "4-1", groundWords);
            const Seen in311 = look(kSmb3, "1-1", {0x2000 + 16 * 0x10}), in313 = look(kSmb3, "1-3", {0x2000 + 16 * 0x10});
            const bool left = !machine.bus.RomLayerSet(Soup::RomLayer::Graphics);
            size_t made11 = 0, cart41 = 0;
            for (size_t i = 0; i < kGround.size(); ++i) {
                made11 += i < in11.tiles.size() && in11.tiles[i] == made(kGround[i]);
                cart41 += i < in41.tiles.size() && in41.tiles[i] == romTile(0x09C000 + (kGround[i] - 0x200) * 32);
            }
            const bool smb3In = !in311.tiles.empty() && in311.tiles[0] == made(0x10);
            const bool smb3Out = !in313.tiles.empty() && in313.tiles[0] == romTile(0x30C000 + 0x10 * 32);
            pack = kept;
            char what[480];
            std::snprintf(what, sizeof what,
                          "a reskin reaches only the levels it names: SMB1 1-1 %s, its ground's %zu of 4 tiles and row 6's colour "
                          "($%04X) the reskin's, the layer %s; 4-1 (the same file) %s, %zu of 4 the cartridge's, the layer %s; "
                          "SMB3 1-1 %s, the tile %s, 1-3 (the same setting) %s, the tile %s; nothing left on the ROM after: %s",
                          in11.reached ? "in play" : "NOT in play", made11, in11.colour, in11.layer ? "on" : "OFF",
                          in41.reached ? "in play" : "NOT in play", cart41, in41.layer ? "ON" : "off", in311.reached ? "in play" : "NOT in play",
                          smb3In ? "the reskin's" : "NOT the reskin's", in313.reached ? "in play" : "NOT in play",
                          smb3Out ? "the cartridge's" : "NOT the cartridge's", left ? "yes" : "NO");
            check(in11.reached && made11 == 4 && in11.colour == 0x7C1F && in11.layer && in41.reached && cart41 == 4 && !in41.layer &&
                      in311.reached && smb3In && in311.layer && in313.reached && smb3Out && !in313.layer && left,
                  what);
        }
        // E6 step 5, the done-when: an ExGFX ground set -- the generated one,
        // read through its LC_LZ2 file -- reskins SMB1 1-1 and SMB3's grass
        // levels (1-1, and 1-3 sharing its reskin), made in the remap view;
        // played, the named levels show it and 4-1 / 5-1, which load the same
        // files, do not; and without the pack nothing changes.
        if (cart && !mapsOnly && !startOnly) {
            auto find = [&](const EditorGame& g, const char* name) -> const Randomizer::LevelEntry* {
                for (const Randomizer::LevelEntry& e : Randomizer::Levels(g.index)) {
                    if (LevelName(g.index, e) == name) return &e;
                }
                return nullptr;
            };
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            std::string error;
            const std::vector<uint8_t> raw = SampleExGfx();
            const std::optional<Packs::ExGfx> gfx = Packs::ReadExGfx(Packs::EncodeLz2Literal(raw), 4, error);
            const std::optional<Packs::ExPalette> pal = Packs::ReadExPalette(SamplePaletteMw3(), error);
            auto exTile = [&](int e) { return std::vector<uint8_t>(raw.begin() + e * 32, raw.begin() + e * 32 + 32); };
            bool made = gfx && gfx->format == Packs::ExGfxFormat::Lz2 && pal;
            // SMB1 1-1's ground.
            const Randomizer::LevelEntry* smb11 = find(kGames[0], "1-1");
            if (made && smb11) {
                OpenReskin(kGames[0], *smb11);
                reskinEditor.SetExGfx(*gfx);
                reskinEditor.SetPalette(*pal);
                made &= reskinEditor.IsOpen() && reskinEditor.Assign(0, 0x208, 2, 2) && reskinEditor.SetRow(2, 3) &&
                        reskinEditor.SaveToPack("SMB1 ground");
                reskinEditor.Close();
            }
            // SMB3 1-1's plains: the first four of its tiles from FG_ConstructedPlains ($30C000).
            std::vector<int> plains;
            const Randomizer::LevelEntry* smb311 = find(kSmb3, "1-1");
            if (made && smb311) {
                OpenReskin(kSmb3, *smb311);
                reskinEditor.SetExGfx(*gfx);
                for (int n = 0; n < 0x80 && plains.size() < 4 && reskinEditor.Sources(); ++n) {
                    const uint32_t a = reskinEditor.Sources()->TileByte(n, 0);
                    if (a >= 0x30C000 && a < 0x30D000 && reskinEditor.Frames(n) == 1 && reskinEditor.TileFromRom(n)) plains.push_back(n);
                }
                for (size_t i = 0; i < plains.size(); ++i) made &= reskinEditor.Assign(32 + static_cast<int>(i), plains[i]);
                made &= plains.size() == 4 && reskinEditor.SaveToPack("SMB3 plains");
                reskinEditor.Close();
            }
            // 1-3 shares it.
            if (const Randomizer::LevelEntry* smb313 = find(kSmb3, "1-3"); made && smb313) {
                OpenReskin(kSmb3, *smb313);
                made &= reskinEditor.UseReskin("SMB3 plains") && reskinEditor.SaveToPack("SMB3 plains");
                reskinEditor.Close();
            }
            reskinSpec.clear();
            reskinDraft.reset();
            // Each level played to normal play: its BG1 tile `n` in VRAM.
            auto vramTile = [&](const EditorGame& g, const char* name, int n) {
                std::vector<uint8_t> t;
                const Randomizer::LevelEntry* e = find(g, name);
                if (!e) return t;
                Play(g, *e);
                if (inPlay(g)) {
                    for (int f = 0; f < 10 && playing; ++f) GameFrame(false);
                    const auto regs = machine.ppu.DebugLayerRegisters();
                    const uint8_t* v = machine.ppu.DebugVRAM() + (((regs[13] & 0x0Fu) * 0x2000u + static_cast<uint32_t>(n) * 32) & 0xFFFF);
                    t.assign(v, v + 32);
                }
                StopPlaying();
                return t;
            };
            auto romTile = [&](uint32_t a) {
                std::vector<uint8_t> t(32);
                for (size_t k = 0; k < 32; ++k) t[k] = machine.bus.RomImageByte(a + static_cast<uint32_t>(k));
                return t;
            };
            const int p0 = plains.empty() ? 0 : plains[0];
            const uint32_t plainsRom = 0x30C000 + static_cast<uint32_t>(p0) * 32; // (ConstructedPlains is tiles $000-$07F)
            const bool smb1In = vramTile(kGames[0], "1-1", 0x208) == exTile(0);
            const bool smb1Out = vramTile(kGames[0], "4-1", 0x208) == romTile(0x09C000 + 8 * 32);
            const bool smb3In11 = vramTile(kSmb3, "1-1", p0) == exTile(32);
            const bool smb3In13 = vramTile(kSmb3, "1-3", p0) == exTile(32);
            // The control: another level with 1-1's graphics setting ($01:
            // header bytes 9-10, LevelLoad.cpp), so the same file at the same tiles.
            std::string control;
            for (const Randomizer::LevelEntry& e : Randomizer::Levels(kSmb3.index)) {
                const std::string name = LevelName(kSmb3.index, e);
                if (name == "1-1" || name == "1-3") continue;
                Packs::PanelContent content;
                content.vanilla = e.id;
                uint8_t t = 0;
                uint32_t level = 0, sprites = 0;
                std::string why;
                if (!Packs::VanillaPanels(machine.bus)(content, t, level, sprites, why) || t != 1) continue;
                const uint8_t setting = static_cast<uint8_t>((machine.bus.Read8(level + 9) & 0x1F) | ((machine.bus.Read8(level + 10) & 0x30) << 1));
                if (setting == 0x01) {
                    control = name;
                    break;
                }
            }
            const bool smb3Out = !control.empty() && vramTile(kSmb3, control.c_str(), p0) == romTile(plainsRom);
            const size_t reskins = pack->reskins.size(), areas = pack->areaReskins.size();
            pack.reset(); // without the pack
            const bool plain1 = vramTile(kGames[0], "1-1", 0x208) == romTile(0x09C000 + 8 * 32);
            const bool plain3 = vramTile(kSmb3, "1-1", p0) == romTile(plainsRom);
            pack = kept;
            char what[520];
            std::snprintf(what, sizeof what,
                          "E6's done-when: the generated ground set (its LC_LZ2 file) made into %zu reskins given to %zu areas in the remap view%s; "
                          "played: SMB1 1-1 %s, 4-1 (the same file) %s; SMB3 1-1 %s and 1-3 %s (tile $%03X), %s (the same setting) %s; "
                          "without the pack, SMB1 1-1 %s and SMB3 1-1 %s",
                          reskins, areas, made ? "" : " (NOT all made)", smb1In ? "reskinned" : "NOT reskinned", smb1Out ? "not" : "REskinned",
                          smb3In11 ? "reskinned" : "NOT reskinned", smb3In13 ? "reskinned" : "NOT reskinned", p0, control.empty() ? "(no level)" : control.c_str(), smb3Out ? "not" : "REskinned",
                          plain1 ? "the cartridge's" : "NOT the cartridge's", plain3 ? "the cartridge's" : "NOT the cartridge's");
            check(made && reskins == 2 && smb1In && smb1Out && smb3In11 && smb3In13 && smb3Out && plain1 && plain3, what);
        }
        // E6 step 4a: where a level's background bytes come from. For SMB1,
        // The Lost Levels and SMB3 1-1, played on for 80 frames: every VRAM
        // byte the capture traced to the ROM holds what its last source
        // holds; BG1's tiles are covered; animated tiles have their frames
        // (SMB1's eight, SMB3's four sets); the CGRAM bytes from the ROM
        // match it but for the colours the games cycle; and the Map16 entry
        // of SMB1's ground ($56) is its four Grassland tiles.
        if (cart && !mapsOnly && !startOnly) {
            std::string report;
            bool ok = true;
            for (const EditorGame& game : kGames) {
                if (game.index == 2) continue;
                std::string error;
                const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(PlaySpecFor(game, Randomizer::Levels(game.index)[0]), error);
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                const std::optional<Editor::GfxSources> src =
                    request ? Editor::CaptureGfxSources(*cart, machine, request->gameX2, request->start, 80, error) : std::nullopt;
                if (!src) {
                    ok = false;
                    report += std::string(" ") + game.name + ": " + error + ";";
                    continue;
                }
                const uint8_t* vram = machine.ppu.DebugVRAM();
                const uint8_t* cgram = machine.ppu.DebugCGRAM();
                size_t traced = 0, wrong = 0, tiles = 0, animated = 0, mostFrames = 0, colours = 0, cycled = 0;
                for (size_t b = 0; b < 0x10000; ++b) {
                    if (!src->lastVram[b]) continue;
                    ++traced;
                    wrong += vram[b] != machine.bus.Read8(src->lastVram[b]);
                }
                for (int n = 0; n < 0x400; ++n) {
                    const int frames = src->Frames(n);
                    tiles += frames > 0;
                    animated += frames > 1;
                    mostFrames = std::max(mostFrames, static_cast<size_t>(frames));
                }
                for (size_t i = 0; i < 0x200; i += 2) {
                    if (!src->palette[i]) continue;
                    ++colours;
                    cycled += cgram[i] != machine.bus.Read8(src->palette[i]) || cgram[i + 1] != machine.bus.Read8(src->palette[i + 1]);
                }
                char line[260];
                std::snprintf(line, sizeof line, " %s: %zu VRAM bytes traced (%zu wrong), %zu BG1 tiles, %zu animated (up to %zu frames), "
                              "%zu colours from the ROM (%zu since cycled);", game.name, traced, wrong, tiles, animated, mostFrames, colours, cycled);
                report += line;
                const size_t wantFrames = game.index == 3 ? 4 : 8;
                ok &= wrong == 0 && tiles >= 256 && animated >= 32 && mostFrames >= wantFrames && colours >= 100 && cycled <= 16;
                if (game.index == 0) {
                    const uint32_t ground = Editor::Map16EntryAddress(machine.bus, 2, 0, 0x56);
                    uint16_t w[4];
                    for (int q = 0; q < 4; ++q) w[q] = static_cast<uint16_t>((machine.bus.Read8(ground + 2 * q) | machine.bus.Read8(ground + 2 * q + 1) << 8) & 0x3FF);
                    const bool groundOk = w[0] == 0x208 && w[1] == 0x218 && w[2] == 0x209 && w[3] == 0x219;
                    report += groundOk ? " SMB1's ground is $208/$218/$209/$219;" : " SMB1's ground is NOT its Grassland tiles;";
                    ok &= groundOk;
                }
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            check(ok, "where 1-1's background bytes come from:" + report);
        }
        // E6 step 3: the import's LC_LZ2 decoder (Packs::DecompressLz2) reads
        // the cartridge's own compressed streams as SMB3's decompressor does:
        // its eight tilemaps in SMB3_CompressedTilemaps ($3CC600, each after
        // $FF padding), byte for byte and to the same end.
        if (cart && !mapsOnly && !startOnly) {
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            const Assets::Entry* region = Assets::FindEntry("SMB3_CompressedTilemaps");
            int streams = 0, same = 0;
            size_t bytes = 0;
            if (region) {
                std::vector<uint8_t> rom(region->size);
                for (uint32_t k = 0; k < region->size; ++k) rom[k] = machine.bus.Read8(region->snesStart + k);
                for (size_t at = 0; at < rom.size();) {
                    if (rom[at] == 0xFF) {
                        ++at;
                        continue;
                    }
                    size_t consumed = 0;
                    const std::optional<std::vector<uint8_t>> mine = Packs::DecompressLz2(rom.data() + at, rom.size() - at, &consumed);
                    if (!mine) break;
                    ++streams;
                    const uint32_t size = cart->Smb3().DebugDecompress(region->snesStart + static_cast<uint32_t>(at));
                    bool equal = size == mine->size();
                    for (uint32_t k = 0; equal && k < size; ++k) equal = machine.bus.Read8(0x7FA500 + k) == (*mine)[k];
                    same += equal;
                    bytes += mine->size();
                    at += consumed;
                }
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            char what[200];
            std::snprintf(what, sizeof what,
                          "the import's LC_LZ2 reads SMB3's compressed tilemaps as the game does: %d of %d streams identical (%zu bytes)",
                          same, streams, bytes);
            check(streams == 8 && same == streams, what);
        }
        // E1 step 5: "Open in the port" starts SMASPort beside the editor with
        // the level, and the pack's folder as an absolute path.
        {
            const std::vector<std::string> plain = PortCommand("SMASPort", "", "smb1:1-2");
            const std::vector<std::string> packed = PortCommand("SMASPort", "Packs/my maps", "level:New level");
            const std::u8string folder = std::filesystem::absolute("Packs/my maps").u8string();
            const bool ok = plain == std::vector<std::string>{"SMASPort", "--play", "smb1:1-2"} &&
                            packed == std::vector<std::string>{"SMASPort", "--pack", std::string(folder.begin(), folder.end()),
                                                               "--play", "level:New level"} &&
                            std::filesystem::path(packed[2]).is_absolute();
            check(ok, "\"Open in the port\" runs SMASPort --play SPEC, with --pack and the pack's absolute folder for a pack's level (" +
                          packed[2] + ")");
        }

        // The canvas: 1-1 drawn whole -- SMB1's and The Lost Levels' 8 to 30
        // screens, SMB2's 2 to 10 (its 1-1 starts vertical), SMB3's 4 to 16,
        // mostly not the backdrop's colour.
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) continue;
            const std::optional<Editor::LevelCanvas> built = BuildCanvas(game, Randomizer::Levels(game.index)[0]);
            size_t drawn = 0;
            if (built) {
                drawn = static_cast<size_t>(std::count_if(built->rgba.begin(), built->rgba.end(),
                                                          [&](uint32_t px) { return px != built->rgba[0]; }));
                if (canvasDumpDir) WriteBmp(std::string(canvasDumpDir) + "/canvas_" + game.spec + "_1-1.bmp", *built);
            }
            char what[200];
            const int screens = !built ? 0 : built->vertical ? built->height / Editor::LevelCanvas::kVerticalScreenHeight : built->screens;
            std::snprintf(what, sizeof what, "%s 1-1: its canvas (%d screens%s, %zu pixels drawn)%s%s", game.name, screens,
                          built && built->vertical ? ", vertical" : "", drawn, canvasNote.empty() ? "" : ": ", canvasNote.c_str());
            const int fewest = game.index == 3 ? 4 : game.index == 2 ? 2 : 8, most = game.index == 3 ? 16 : game.index == 2 ? 10 : 30;
            check(built && screens >= fewest && screens <= most && drawn > built->rgba.size() / 10, what);
        }
        // And every level builds one (with --canvas-dump, each written out to
        // look at) -- SMB3's vertical levels apart, which say so.
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only) continue;
            const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(game.index);
            int built = 0, vertical = 0;
            std::string failed;
            for (const Randomizer::LevelEntry& entry : list) {
                const std::optional<Editor::LevelCanvas> c = BuildCanvas(game, entry);
                if (c && c->screens >= 1) {
                    ++built;
                    if (canvasDumpDir) {
                        WriteBmp(std::string(canvasDumpDir) + "/canvas_" + game.spec + "_" + LevelName(game.index, entry) + ".bmp", *c);
                    }
                } else if (canvasNote.find("vertical") != std::string::npos) {
                    ++vertical;
                } else {
                    failed += " " + LevelName(game.index, entry) + " (" + canvasNote + ")";
                }
            }
            check(built + vertical == static_cast<int>(list.size()),
                  std::string(game.name) + ": every level builds a canvas (" + std::to_string(built) + " of " +
                      std::to_string(list.size()) + (vertical ? ", " + std::to_string(vertical) + " vertical for later" : "") +
                      ")" + failed);
        }

        // An edited area draws the same in the editor as in the game (E5 step
        // 2): each game's 1-1 copied into a pack, a ? block added in its sky,
        // the editor's canvas of that area (BuildSmbAreaCanvas, from the area's
        // own bytes) against the canvas of the pack's level played in 1-1's
        // slot (BuildCanvas through the installed pack, its options set before
        // every frame as the editor's play sets them) -- the same pixels. And
        // they are not the cartridge's 1-1: the block is drawn.
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only || game.index > 1) continue;
            const Packs::Game g = game.index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1;
            const Randomizer::LevelEntry& first = Randomizer::Levels(game.index)[0];
            const std::optional<uint8_t> index = Packs::SmbLevelIndexOfShown(machine.bus, g, first.world, first.level);
            std::optional<Packs::Level> copy =
                index ? Packs::SmbVanillaLevelReached(machine.bus, g, first.world, *index, "edited 1-1") : std::nullopt;
            std::string why;
            std::optional<Packs::SmbAreaData> data = copy ? Packs::DecodeSmbArea(copy->smbAreas[0], why) : std::nullopt;
            bool added = false;
            for (const Packs::SmbObjectKind& kind : Packs::SmbObjectPalette(g)) {
                if (!data || added || kind.name != "? block (coin)") continue;
                Packs::SmbObject block = kind.object;
                Packs::SmbPlace(block, 6, 3); // column 6, row 3: 1-1's open sky
                data->objects.push_back(block);
                data->Repage();
                copy->smbAreas[0].objects = data->ObjectBytes();
                copy->smbAreas[0].sprites = data->SpriteBytes();
                added = true;
            }
            std::string error;
            std::optional<Editor::LevelCanvas> editor;
            if (added) editor = Editor::BuildSmbAreaCanvas(*cart, machine, g, copy->smbAreas[0], first.world, error);
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            std::optional<Editor::LevelCanvas> played;
            if (editor) {
                Packs::Pack test;
                test.id = test.name = "self-test";
                test.levels.push_back(*copy);
                test.slots.push_back({g, Packs::SmbSlot(first.world, *index), copy->name});
                const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(test, machine.bus, error, &assets);
                const std::optional<Games::ForeignRequest> request =
                    installed ? Packs::RequestForLevel(machine.bus, test, 0) : std::nullopt;
                if (request) {
                    played = Editor::BuildCanvas(*cart, machine, request->gameX2, request->start, error,
                                                 [&] { SetPackOptions(*installed); });
                }
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                Packs::ClearExpansion(machine.bus);
            }
            const std::optional<Editor::LevelCanvas> vanilla = BuildCanvas(game, first);
            size_t differing = 0, fromVanilla = 0;
            if (editor && played) {
                const int w = std::min(editor->Width(), played->Width());
                for (int y = 0; y < std::min(editor->height, played->height); ++y) {
                    for (int x = 0; x < w; ++x) {
                        differing += editor->rgba[static_cast<size_t>(y * editor->Width() + x)] !=
                                     played->rgba[static_cast<size_t>(y * played->Width() + x)];
                    }
                }
            }
            if (played && vanilla && played->Width() == vanilla->Width() && played->height == vanilla->height) {
                for (size_t i = 0; i < played->rgba.size(); ++i) fromVanilla += played->rgba[i] != vanilla->rgba[i];
            }
            char what[256];
            std::snprintf(what, sizeof what,
                          "%s 1-1 with a ? block added: the editor's canvas is the game's (%d and %d screens, %zu pixels "
                          "differ), and not the cartridge's (%zu pixels)%s%s",
                          game.name, editor ? editor->screens : 0, played ? played->screens : 0, differing, fromVanilla,
                          error.empty() ? "" : ": ", error.c_str());
            check(editor && played && editor->screens == played->screens && editor->height == played->height &&
                      differing == 0 && fromVanilla > 0,
                  what);
        }

        // A new level plays (E5 step 2): the template (an empty 1-1) in a pack,
        // played as F5 plays it, cleared by running right and jumping (its
        // staircase is gone, so the flagpole's block stands on flat ground).
        // The pack is the self-test's own, gone after.
        for (const EditorGame& game : kGames) {
            if (!cart || mapsOnly || startOnly || smb3Only || game.index > 1) continue;
            const Packs::Game g = game.index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1;
            const std::optional<Packs::Pack> kept = pack;
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            const bool made = NewPackLevel(g);
            PlayPackLevel(0);
            const bool started = playing;
            const size_t before = results.size();
            for (int f = 0; f < 6000 && playing && results.size() == before; ++f) {
                GameFrame(false, Soup::Input::kRight | Soup::Input::kY | (f % 64 < 32 ? Soup::Input::kB : 0u)); // Y runs, B jumps
            }
            const bool cleared = results.size() > before && results.back().result == Games::ForeignResult::Cleared;
            const double seconds = results.size() > before ? results.back().seconds : 0.0;
            const int fromPack = playPack ? playPack->Uses() : 0; // areas the game loaded from the pack
            // And the clear is marked on its canvas, past the middle of the level (E1 step 4).
            const std::vector<Editor::TestMark>& ends = marks[PackLevelKey(0)];
            const int clearX = !ends.empty() && ends.back().result == Games::ForeignResult::Cleared ? ends.back().x : -1;
            StopPlaying();
            pack = kept;
            selected = 0;
            packStatus.clear();
            char what[200];
            std::snprintf(what, sizeof what, "%s: a new level from the template plays (%d area loads from the pack), and running and jumping "
                          "clears it (%s, %.1f s), marked on its canvas at X $%X",
                          game.name, fromPack, cleared ? "cleared" : "not cleared", seconds, clearX);
            check(made && started && fromPack > 0 && cleared && clearX > 0x800, what);
        }

        // Every world's map builds a canvas: as many screens as its layout has
        // (world 1 one, world 8 four; the warp zone's), mostly drawn, and in
        // worlds 1-8 its start on the map's rows and the king's castle's
        // "Help" in map-sprite slot 0. The warp zone has neither.
        if (cart && !startOnly && !smb3Only) {
            static constexpr int kScreens[kMapWorlds] = {1, 2, 3, 2, 2, 3, 2, 4, 1};
            int built = 0;
            std::string notes;
            for (int world = 0; world < kMapWorlds; ++world) {
                const std::optional<Editor::MapCanvas> m = BuildMap(world);
                size_t drawn = 0;
                bool help = false;
                if (m) {
                    const std::vector<uint32_t>& px = m->picture.rgba;
                    drawn = static_cast<size_t>(std::count_if(px.begin(), px.end(), [&](uint32_t p) { return p != px[0]; }));
                    for (const Editor::MapSprite& sprite : m->sprites) help = help || (sprite.slot == 0 && sprite.id == 0x01);
                    if (canvasDumpDir) {
                        WriteBmp(std::string(canvasDumpDir) + "/map_w" + std::to_string(world + 1) + ".bmp", m->picture);
                    }
                }
                const bool startOnMap = m && m->hasStart && m->startY >= Editor::MapCanvas::kTopY &&
                                        m->startY < Editor::MapCanvas::kTopY + Editor::MapCanvas::kRows * 16;
                const bool ok = m && m->picture.screens == kScreens[world] && drawn > m->picture.rgba.size() / 4 &&
                                (world == 8 ? !m->hasStart && !help : startOnMap && help);
                if (ok) ++built;
                char text[160];
                std::snprintf(text, sizeof text, " w%d:%d screens,%zu drawn,start Y $%02X,%zu sprites%s%s%s", world + 1,
                              m ? m->picture.screens : 0, drawn, m ? m->startY : 0, m ? m->sprites.size() : 0u,
                              ok ? "" : " FAIL", canvasNote.empty() ? "" : ": ", canvasNote.c_str());
                notes += text;
                for (const Editor::MapSprite& sprite : m ? m->sprites : std::vector<Editor::MapSprite>()) {
                    std::snprintf(text, sizeof text, " [%d:$%02X @%X,%X]", sprite.slot, sprite.id, sprite.x, sprite.y);
                    notes += text;
                }
            }
            check(built == kMapWorlds, "every world's map builds a canvas (" + std::to_string(built) + " of 9)" + notes);

            // And the editor's own drawing of a map (Editor::RenderMap, from
            // the map's data with the world's graphics) is the cartridge's
            // picture, pixel for pixel, for every world's imported map.
            int same = 0;
            std::string differ;
            for (int world = 0; world < kMapWorlds; ++world) {
                const std::optional<Editor::MapCanvas> m = BuildMap(world);
                const std::optional<Editor::MapGraphics> look = CaptureLook(world);
                const std::optional<Packs::Map> map = Packs::Smb3VanillaMap(machine.bus, static_cast<uint8_t>(world), "map");
                if (m && look && map && Editor::RenderMap(*map, *look).rgba == m->picture.rgba) {
                    ++same;
                } else {
                    differ += " w" + std::to_string(world + 1);
                }
            }
            check(same == kMapWorlds, "the editor draws every world's map from its data as the cartridge does (" +
                                          std::to_string(same) + " of 9)" + (differ.empty() ? "" : ", differ:" + differ));

            // A pack map plays in the editor: world 2's map copied into a
            // pack, played -- the map engine idle on it, in its slot, through
            // the ROM view -- and Esc gives the machine back unpatched.
            pack = Packs::Pack{};
            pack->id = pack->name = "self-test";
            if (std::optional<Packs::Map> copy = Packs::Smb3VanillaMap(machine.bus, 1, "World 2's copy")) {
                pack->maps.push_back(std::move(*copy));
            }
            PlayMap(0);
            const uint8_t* wram = machine.bus.Wram();
            const std::optional<Games::Smb3MapProgress> progress = cart->Smb3().PackMapProgress();
            const bool onIt = playing && cart->ActiveGameX2() == 8 && wram[0x0729] == 0x0D && wram[0x0727] == 1 &&
                              progress && progress->map == 0 && machine.bus.RomPatched();
            StopPlaying();
            const bool back = !playing && !playPack && !machine.bus.RomPatched() && cart->ActiveGameX2() == 0;
            check(onIt && back, std::string("a pack map plays in the editor (") + (onIt ? "on it" : "NOT on it") +
                                    ") and Esc gives the machine back (" + (back ? "unpatched" : "NOT") + ")");

            // The map tile animation (Packs/MapTiles.h): the editor's drawing
            // of each of a map's four frames is the game's picture once the
            // game has uploaded that frame -- for world 1's map with World 8's
            // last-screen tiles and the sky's clouds along its bottom row
            // (kept still), and for world 5's (the sky's look and frames).
            for (const int world : {0, 4}) {
                std::optional<Packs::Map> map = Packs::Smb3VanillaMap(machine.bus, static_cast<uint8_t>(world), "animated");
                const std::optional<Editor::MapGraphics> look = CaptureLook(world);
                if (!map || !look) {
                    check(false, "world " + std::to_string(world + 1) + "'s map and graphics for the animation check");
                    continue;
                }
                if (world == 0) {
                    const uint8_t placed[16] = {0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x61, 0x62, 0x63, 0x64, 0xCA, 0xCB, 0xCC, 0xCD, 0xE1};
                    std::copy(std::begin(placed), std::end(placed), map->layout.begin() + 8 * 16);
                }
                const Packs::MapTileReport report = Packs::ClassifyMapTiles(*map, machine.bus);
                pack->maps = {*map};
                PlayMap(0);
                std::array<int, 4> seen{};
                int compared = 0, wrong = 0;
                for (int f = 0; f < 400 && playing; ++f) {
                    const uint8_t index = wram[0x0243]; // Global_AnimatedFGTileAnimationFrameIndex: $FF once a frame's eight uploads are in
                    GameFrame(false);
                    if (index != 0xFF || wram[0x0243] != 0xFF) continue;
                    const int frame = wram[0x0244] & 3; // the frame CODE_29BD35 uploaded
                    Editor::MapGraphics game = *look;
                    game.vram.assign(machine.ppu.DebugVRAM(), machine.ppu.DebugVRAM() + 0x10000);
                    ++seen[static_cast<size_t>(frame)];
                    ++compared;
                    wrong += Editor::RenderMap(*map, game).rgba != Editor::RenderMap(*map, *look, frame, &report.stillChars).rgba;
                }
                StopPlaying();
                const bool all = std::all_of(seen.begin(), seen.end(), [](int n) { return n > 0; });
                check(all && wrong == 0 && compared > 0,
                      "world " + std::to_string(world + 1) + "'s map" + (world == 0 ? " with still tiles" : "") +
                          ": the editor's four animation frames are the game's (" + std::to_string(compared) + " frames compared, " +
                          std::to_string(wrong) + " differ; frames seen " + std::to_string(seen[0]) + "/" + std::to_string(seen[1]) + "/" +
                          std::to_string(seen[2]) + "/" + std::to_string(seen[3]) + ")");
            }
            pack.reset();
        }

        // The music pickers (E4 step 5): the areas a level's panel offers,
        // the import's check, and the preview.
        if (assetsReady && !mapsOnly && !startOnly && !smb3Only) {
            // 1-1 reaches its bonus room ($C2, given as $42) and, through it,
            // 1-2's $40 -- the room's world-1 exits -- and nothing else: the
            // unfiltered walk also follows the room's exits to other worlds'
            // levels, and $A5 (the page flag on 1-1's $25) is not an area.
            const std::vector<uint8_t> reached = Packs::SmbAreasReached(machine.bus, Packs::Game::Smb1, 0, 0);
            const std::optional<Packs::Level> all = Packs::SmbVanillaLevel(machine.bus, Packs::Game::Smb1, 0, 0, "1-1");
            std::string listed;
            for (const uint8_t a : reached) {
                char hex[8];
                std::snprintf(hex, sizeof hex, " $%02X", a);
                listed += hex;
            }
            check(reached == std::vector<uint8_t>{0x25, 0x42, 0x40} && all && all->smbAreas.size() > reached.size(),
                  "1-1's music panel offers the areas it reaches (" + listed + "; the walk of every exit has " +
                      std::to_string(all ? all->smbAreas.size() : 0) + ")");
            // The Lost Levels' world 9 takes every exit, as CODE_0DC46A does.
            const std::vector<uint8_t> nine = Packs::SmbAreasReached(machine.bus, Packs::Game::Smbll, 8, 0);
            const std::optional<Packs::Level> nineAll = Packs::SmbVanillaLevel(machine.bus, Packs::Game::Smbll, 8, 0, "9-1");
            check(nineAll && nine.size() == nineAll->smbAreas.size(), "The Lost Levels' 9-1 offers every area its exits name (" +
                                                                         std::to_string(nine.size()) + ")");

            // A track as the picker resolves it, into the preview: it plays,
            // at its volume, and a volume of 0 is silence.
            const Packs::Track* track = nullptr;
            for (const Packs::Track& t : Packs::Tracks()) {
                if (t.group == "SMB1" && !track) track = &t;
            }
            Packs::Pack musicPack;
            Packs::MusicCache cache;
            Packs::MusicChoice choice;
            choice.kind = Packs::MusicChoice::Kind::Track;
            if (track) {
                choice.bank = std::string(track->bank);
                choice.song = track->song;
            }
            auto previewRms = [&](const Packs::MusicChoice& c) {
                const auto music = Packs::ResolveMusic(musicPack, c, &assets, cache);
                if (!music) return -1.0;
                Editor::MusicPreview p;
                p.Start(*music);
                std::vector<int16_t> out(32000 * 2);
                p.RenderAudio(out.data(), 32000, 32000);
                double sum = 0;
                for (const int16_t s : out) sum += static_cast<double>(s) * s;
                return std::sqrt(sum / static_cast<double>(out.size()));
            };
            const double loud = previewRms(choice);
            choice.volume = 0;
            const double silent = previewRms(choice);
            char line[160];
            std::snprintf(line, sizeof line, "the preview plays %s (RMS %.0f; at volume 0, %.0f)",
                          track ? track->Label().c_str() : "(no SMB1 track)", loud, silent);
            check(loud > 100.0 && silent == 0.0, line);

            // The import takes an .spc and nothing else, by the path as it is
            // pasted: in a folder whose name has spaces and a letter outside
            // the ANSI code page, in Explorer's "Copy as path" quotes with a
            // space after.
            const std::filesystem::path folder =
                std::filesystem::temp_directory_path() / std::filesystem::path(std::u8string(u8"smas editor \u00E9 test"));
            const std::filesystem::path spcPath = folder / "self test.spc";
            std::vector<uint8_t> bytes;
            std::string why;
            bool wrote = false;
            if (track) {
                if (const auto spc = Packs::TrackSpc(assets, *track)) {
                    std::error_code ec;
                    std::filesystem::create_directories(folder, ec);
                    std::ofstream out(spcPath, std::ios::binary);
                    out.write(reinterpret_cast<const char*>(spc->data()), static_cast<std::streamsize>(spc->size()));
                    wrote = static_cast<bool>(out);
                }
            }
            const std::u8string u8 = spcPath.u8string();
            const std::string pasted = "\"" + std::string(u8.begin(), u8.end()) + "\" ";
            const bool takes = wrote && Editor::ReadSpcFile(pasted, bytes, why);
            const std::string takeWhy = why;
            const bool refuses = !Editor::ReadSpcFile(argv[0], bytes, why);
            std::error_code ec;
            std::filesystem::remove_all(folder, ec);
            check(takes && refuses, std::string("the import takes an .spc pasted as a quoted path in a non-ANSI folder (") +
                                        (takes ? "yes" : "NO: " + takeWhy) + ") and refuses the editor's own .exe (" + (refuses ? "yes" : "NO") + ")");

            // 1-1 played from the list with a pack open plays the pack's
            // music for $25; with none, the cartridge's.
            if (cart && track && !Randomizer::Levels(kGames[0].index).empty()) {
                auto replacedFrames = [&](bool withPack) {
                    if (withPack) {
                        pack = Packs::Pack{};
                        pack->id = pack->name = "self-test";
                        Packs::MusicChoice c;
                        c.kind = Packs::MusicChoice::Kind::Track;
                        c.bank = std::string(track->bank);
                        c.song = track->song;
                        pack->areaMusic.push_back({Packs::Game::Smb1, 0x25, c});
                    }
                    Play(kGames[0], Randomizer::Levels(kGames[0].index)[0]);
                    const auto* spc = dynamic_cast<const Soup::Audio::SpcSongProvider*>(&machine.apu.SongProvider());
                    int replaced = 0;
                    for (int f = 0; f < 600 && playing; ++f) {
                        GameFrame(false);
                        if (spc && spc->ReplacingSong() != 0) ++replaced;
                    }
                    StopPlaying();
                    pack.reset();
                    return replaced;
                };
                const int with = replacedFrames(true), without = replacedFrames(false);
                check(with > 200 && without == 0, "1-1 played with the pack open takes its music (" + std::to_string(with) +
                                                      " of 600 frames replaced; with no pack, " + std::to_string(without) + ")");
            }
        }

        // E7 step 3: an SMB3 area drawn from its own bytes.
        //  - 1-1's bytes, drawn by Editor::BuildSmb3AreaCanvas, are the
        //    picture of 1-1 as the game itself enters it (BuildCanvas).
        //  - The outlines: in every horizontal vanilla area, each object's
        //    cells as the loader's write log gives them against what the area
        //    loses without it (the same load with the object's bytes taken
        //    out). Its visible cells -- those no later object writes -- are
        //    what the area loses, unless taking it out changes what a later
        //    object draws (one that reads the tiles already there).
        if (cart && !mapsOnly && !startOnly) {
            const Randomizer::LevelEntry& first = Randomizer::Levels(kSmb3.index)[0];
            const std::optional<Editor::LevelCanvas> played = BuildCanvas(kSmb3, first);
            Packs::PanelContent content;
            content.vanilla = first.id;
            uint8_t tileset = 0;
            uint32_t level = 0, sprites = 0;
            std::string error;
            Packs::VanillaPanels(machine.bus)(content, tileset, level, sprites, error);
            Packs::Smb3Area area;
            for (size_t k = 0; k < Packs::Smb3LevelLength(machine.bus, level, tileset); ++k) {
                area.level.push_back(machine.bus.Read8(level + static_cast<uint32_t>(k)));
            }
            for (size_t k = 0; k < Packs::Smb3SpriteListLength(machine.bus, sprites); ++k) {
                area.sprites.push_back(machine.bus.Read8(sprites + static_cast<uint32_t>(k)));
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            const std::optional<Editor::Smb3AreaCanvas> own = Editor::BuildSmb3AreaCanvas(*cart, machine, area, tileset, error);
            size_t differ = 0;
            if (own && played && own->picture.rgba.size() == played->rgba.size()) {
                for (size_t i = 0; i < own->picture.rgba.size(); ++i) differ += own->picture.rgba[i] != played->rgba[i];
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            check(own && played && own->picture.rgba.size() == played->rgba.size() && differ == 0,
                  "SMB3 1-1 drawn from its own bytes is the game's own picture of it (" + std::to_string(differ) + " pixels differ" +
                      (own ? "" : "; " + error) + ")");

            // The outlines, over every vanilla area, the four vertical ones
            // included.
            int areasDone = 0, verticalDone = 0, objectsDone = 0, exact = 0, explained = 0, inside = 0, unlike = 0;
            std::string worst, unlikeList;
            for (const Packs::Smb3VanillaAreaRef& a : Packs::Smb3VanillaAreas(machine.bus)) {
                Packs::Smb3Area v;
                for (size_t k = 0; k < Packs::Smb3LevelLength(machine.bus, a.level, a.tileset); ++k) {
                    v.level.push_back(machine.bus.Read8(a.level + static_cast<uint32_t>(k)));
                }
                if (a.tileset != 0x07) {
                    for (size_t k = 0; k < Packs::Smb3SpriteListLength(machine.bus, a.sprites); ++k) {
                        v.sprites.push_back(machine.bus.Read8(a.sprites + static_cast<uint32_t>(k)));
                    }
                }
                std::string why;
                const std::optional<Packs::Smb3AreaData> data = Packs::DecodeSmb3Area(v, a.tileset, why);
                Platform::PowerOnCartridge(machine, cart, gameAssets);
                cart->RunFrame();
                const std::optional<Editor::Smb3AreaCanvas> c = data ? Editor::BuildSmb3AreaCanvas(*cart, machine, v, a.tileset, why) : std::nullopt;
                if (!c) continue;
                ++areasDone;
                verticalDone += c->layout.vertical ? 1 : 0;
                const int columns = c->layout.Columns(), rows = c->layout.Rows();
                auto cellIndex = [&](int column, int row) { return static_cast<size_t>(row) * static_cast<size_t>(columns) + static_cast<size_t>(column); };
                // Which object wrote each cell last.
                std::vector<int> last(static_cast<size_t>(columns) * static_cast<size_t>(rows), -1);
                for (size_t i = 0; i < c->objects.size(); ++i) {
                    for (const auto& [col, row] : c->objects[i].cells) last[cellIndex(col, row)] = static_cast<int>(i);
                }
                for (size_t i = 0; i < data->objects.size(); ++i) {
                    if (data->objects[i].IsExit()) continue;
                    Packs::Smb3AreaData without = *data;
                    without.objects.erase(without.objects.begin() + static_cast<ptrdiff_t>(i));
                    // Without it, with what each later object writes logged (an
                    // object that reads the tiles there may draw elsewhere now).
                    std::vector<uint32_t> stream;
                    std::vector<Games::SMB3::Game::LayoutWrite> writes;
                    cart->Smb3().DebugLogObjectStream(&stream);
                    cart->Smb3().DebugLogLayoutWrites(&writes);
                    const std::optional<Editor::Smb3Layout> less = Editor::LoadSmb3Layout(*cart, machine, c->stage, without.LevelBytes(), why);
                    cart->Smb3().DebugLogLayoutWrites(nullptr);
                    cart->Smb3().DebugLogObjectStream(nullptr);
                    // Without it, the area may no longer load as itself: taking out a
                    // floor can leave a later object running on past it (writing
                    // over the level's settings), or the loader stopping. Counted
                    // apart: there is nothing of it to compare.
                    if (!less || less->screens != c->layout.screens || less->vertical != c->layout.vertical) {
                        ++unlike;
                        if (unlikeList.size() < 120) {
                            char tag[32];
                            std::snprintf(tag, sizeof tag, " $%06X#%zu", a.level, i);
                            unlikeList += tag;
                        }
                        continue;
                    }
                    ++objectsDone;
                    std::vector<bool> laterWithout(last.size(), false);
                    for (const Games::SMB3::Game::LayoutWrite& w : writes) {
                        if (w.entry < i) continue; // (entries from i on are the later objects, and the $FF)
                        int col = 0, row = 0;
                        if (Editor::Smb3CellOfOffset(c->layout, w.offset, col, row)) laterWithout[cellIndex(col, row)] = true;
                    }
                    std::vector<bool> lost(last.size(), false), visible(last.size(), false);
                    for (int col = 0; col < columns; ++col) {
                        for (int row = 0; row < rows; ++row) {
                            lost[cellIndex(col, row)] = c->layout.At(col, row) != less->At(col, row);
                        }
                    }
                    bool written = true; // every lost cell is one this object or a later one wrote
                    for (size_t k = 0; k < last.size(); ++k) {
                        visible[k] = last[k] == static_cast<int>(i);
                        if (lost[k] && last[k] < static_cast<int>(i) && !laterWithout[k]) written = false;
                    }
                    if (lost == visible) ++exact;
                    else if (written) ++explained;
                    else if (worst.size() < 200) {
                        char tag[48];
                        std::snprintf(tag, sizeof tag, " $%06X#%zu", a.level, i);
                        worst += tag;
                    }
                    bool all = true; // its visible cells are all lost without it
                    for (size_t k = 0; k < last.size(); ++k) all = all && (!visible[k] || lost[k]);
                    if (all) ++inside;
                }
            }
            Platform::PowerOnCartridge(machine, cart, gameAssets);
            cart->RunFrame();
            Packs::ClearExpansion(machine.bus);
            char what[700];
            std::snprintf(what, sizeof what,
                          "the outlines are the cells each object's handler writes: in %d areas (%d vertical), of %d objects %d lose exactly their "
                          "visible cells when taken out, %d more only cells a later object drew, with it or without it (reading what was there), %d otherwise%s; "
                          "%d without which the area no longer loads as itself:%s",
                          areasDone, verticalDone, objectsDone, exact, explained, objectsDone - exact - explained, worst.c_str(), unlike, unlikeList.c_str());
            check(areasDone == 211 && verticalDone == 4 && objectsDone > 8000 && exact + explained == objectsDone && unlike <= 20, what);

            // E7 step 4. An edited area draws the same in the editor as in the
            // game: 1-1 copied into a pack (Packs::Smb3VanillaLevel), a row of
            // ? blocks added in its sky, the editor's canvas of the area against
            // the game's own picture of the pack's level played in 1-1's slot --
            // the same pixels, and not the cartridge's 1-1.
            {
                const std::optional<Packs::Pack> kept = pack;
                pack = Packs::Pack{};
                pack->id = pack->name = "self-test";
                const std::optional<Packs::Level> copy = Packs::Smb3VanillaLevel(machine.bus, level, sprites, tileset, "edited 1-1");
                std::optional<Packs::Smb3AreaData> data = copy ? Packs::DecodeSmb3Area(copy->smb3Areas[0], tileset, error) : std::nullopt;
                bool added = false;
                for (const Packs::Smb3ObjectKind& k : Packs::Smb3ObjectPalette(tileset)) {
                    if (!data || added || k.name != "? blocks (coins)") continue;
                    Packs::Smb3Object o = k.object;
                    o.b[0] = static_cast<uint8_t>((o.b[0] & 0xE0) | 0x0E); // row 14: 1-1's sky
                    o.b[1] = 0x06;                                           // screen 0, column 6
                    data->objects.push_back(o);
                    added = true;
                }
                std::optional<Editor::Smb3AreaCanvas> editor;
                std::optional<Editor::LevelCanvas> played;
                if (added) {
                    data->Place();
                    pack->levels.push_back(*copy);
                    pack->levels[0].smb3Areas[0].level = data->LevelBytes();
                    pack->slots.push_back({Packs::Game::Smb3, first.id, "edited 1-1"});
                    Platform::PowerOnCartridge(machine, cart, gameAssets);
                    cart->RunFrame();
                    editor = Editor::BuildSmb3AreaCanvas(*cart, machine, pack->levels[0].smb3Areas[0], tileset, error);
                    Platform::PowerOnCartridge(machine, cart, gameAssets);
                    cart->RunFrame();
                    Packs::ClearExpansion(machine.bus);
                    const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(*pack, machine.bus, error, &assets);
                    const std::optional<Games::ForeignRequest> request =
                        installed ? Packs::ParsePlaySpec(PlaySpecFor(kSmb3, first), error) : std::nullopt;
                    if (request) {
                        played = Editor::BuildCanvas(*cart, machine, request->gameX2, request->start, error, [&] { SetPackOptions(*installed); });
                    }
                    Platform::PowerOnCartridge(machine, cart, gameAssets);
                    cart->RunFrame();
                    Packs::ClearExpansion(machine.bus);
                }
                size_t differing = 0, fromVanilla = 0;
                const bool sized = editor && played && editor->picture.rgba.size() == played->rgba.size();
                if (sized) {
                    for (size_t i = 0; i < played->rgba.size(); ++i) differing += editor->picture.rgba[i] != played->rgba[i];
                }
                if (played && own && played->rgba.size() == own->picture.rgba.size()) {
                    for (size_t i = 0; i < played->rgba.size(); ++i) fromVanilla += played->rgba[i] != own->picture.rgba[i];
                }
                char line[256];
                std::snprintf(line, sizeof line,
                              "SMB3 1-1 with ? blocks added: the editor's canvas is the game's (%zu pixels differ), and not the "
                              "cartridge's (%zu pixels)%s%s",
                              differing, fromVanilla, error.empty() ? "" : ": ", error.c_str());
                check(sized && differing == 0 && fromVanilla > 0, line);

                // A Toad house copied into a pack keeps its chest: no list, its
                // "sprite pointer" the chest's settings, laid out as they are.
                std::string toadWhy = "no Toad house";
                bool toadOk = false;
                for (const Packs::Smb3VanillaAreaRef& a : Packs::Smb3VanillaAreas(machine.bus)) {
                    if (a.tileset != 0x07 || toadOk) continue;
                    const std::optional<Packs::Level> toad = Packs::Smb3VanillaLevel(machine.bus, a.level, a.sprites, 0x07, "a Toad house");
                    Packs::Pack tp;
                    tp.id = tp.name = "self-test";
                    if (toad) tp.levels.push_back(*toad);
                    Packs::ClearExpansion(machine.bus);
                    const std::shared_ptr<const Packs::Installed> inst = toad ? Packs::Installed::Install(tp, machine.bus, toadWhy, &assets) : nullptr;
                    Games::Smb3LevelPointers pointers;
                    Games::Smb3LevelQuery q;
                    q.packLevel = 0;
                    if (inst) inst->Smb3Source()(q, pointers);
                    char t[96];
                    std::snprintf(t, sizeof t, "chest $%06X, laid out as $%06X, %zu sprite bytes", toad ? toad->smb3Areas[0].chest : 0u,
                                  pointers.sprites, toad ? toad->smb3Areas[0].sprites.size() : 0u);
                    toadWhy = t;
                    toadOk = toad && toad->smb3Areas[0].sprites.empty() && toad->smb3Areas[0].chest == a.sprites && pointers.sprites == a.sprites;
                    Packs::ClearExpansion(machine.bus);
                }
                check(toadOk, "a Toad house copied into a pack keeps its chest (" + toadWhy + ")");

                // A new level plays: the template (1-1's ground, its end and the
                // end card) played as F5 plays it, and cleared by running right
                // and jumping.
                pack = Packs::Pack{};
                pack->id = pack->name = "self-test";
                gameTab = static_cast<int>(&kSmb3 - kGames.data()); // (the SMB3 tab's New level)
                const bool made = NewSmb3Level();
                const int index = static_cast<int>(pack->levels.size()) - 1;
                PlayPackLevel(index);
                const bool started = playing;
                const size_t before = results.size();
                for (int f = 0; f < 6000 && playing && results.size() == before; ++f) {
                    // Running until the end card's box (1-1's card is at X 2688, four
                    // rows above the floor), walking to stand under it, then jumping
                    // straight up into it.
                    const std::optional<Editor::PlayerSpot> at = Editor::PlayerSpotNow(8, machine.bus.Wram());
                    const int x = at ? at->x : 0;
                    const uint16_t move = x < 2560 ? Soup::Input::kRight | Soup::Input::kY : Soup::Input::kRight;
                    const bool jump = x < 2560 ? f % 48 < 20 : x >= 2630; // (one jump, held, into the card)
                    GameFrame(false, static_cast<uint16_t>(move | (jump ? Soup::Input::kB : 0u)));
                }
                const bool cleared = results.size() > before && results.back().result == Games::ForeignResult::Cleared;
                const double seconds = results.size() > before ? results.back().seconds : 0.0;
                const int uses = playPack ? playPack->Uses() : 0;
                if (canvasDumpDir && playing) {
                    machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
                    Editor::LevelCanvas shot;
                    shot.screens = 1;
                    shot.height = Soup::PPU::kScreenHeight;
                    shot.rgba.assign(framebuffer.begin(), framebuffer.end());
                    WriteBmp(std::string(canvasDumpDir) + "/smb3_template_end.bmp", shot);
                }
                const auto endMarks = marks.find(PackLevelKey(index));
                const int endX = endMarks != marks.end() && !endMarks->second.empty() ? endMarks->second.back().x : -1;
                const int endY = endMarks != marks.end() && !endMarks->second.empty() ? endMarks->second.back().y : -1;
                StopPlaying();
                pack = kept;
                gameTab = 0;
                selected = 0;
                packStatus.clear();
                char what2[200];
                std::snprintf(what2, sizeof what2,
                              "a new SMB3 level from the template plays (%d area loads from the pack), and running and jumping clears it (%s, %.1f s, at %d, %d)",
                              uses, cleared ? "cleared" : results.size() > before ? ResultName(results.back().result) : "no result", seconds, endX, endY);
                check(made && started && uses > 0 && cleared, what2);
            }
        }

        std::printf("\nEDITOR SELF-TEST: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures,
                    failures == 1 ? "" : "s");
        picture.Destroy();
        host.Close();
        return failures ? 1 : 0;
    }

    const Uint64 perfFrequency = SDL_GetPerformanceFrequency();
    const double gameFramePeriodSec = 1.0 / Platform::kSnesFrameHz;
    Uint64 lastTick = SDL_GetPerformanceCounter();
    double accumulator = 0.0;

    bool running = true;
    int uiShotFrames = 0; // --ui-shot: frames drawn so far
    // --ui-script: its lines, where it is, and its checks' tally.
    std::vector<std::string> scriptLines;
    if (uiScript) {
        std::ifstream in(uiScript);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty() && line[0] != '#') scriptLines.push_back(line);
        }
    }
    size_t scriptAt = 0;
    int scriptWait = 0, scriptFailures = 0, scriptChecks = 0;
    auto scriptCheck = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        std::fflush(stdout); // (a script that stalls still shows how far it got)
        ++scriptChecks;
        if (!ok) ++scriptFailures;
    };
    // The script's next line, before the frame's input is read.
    auto ScriptStep = [&]() {
        if (scriptWait > 0) {
            --scriptWait;
            return;
        }
        if (uiShotFrames == 3 && uiSelect >= 0) selected = uiSelect; // (once the tab is up: switching to it picks its first entry)
        if (uiShotFrames < 5 || scriptAt >= scriptLines.size()) return;
        std::istringstream line(scriptLines[scriptAt++]);
        std::string op;
        line >> op;
        auto cell = [&]() {
            unsigned s = 0, c = 0, r = 0;
            line >> s >> c >> r;
            return Packs::MapCell{static_cast<uint8_t>(s), static_cast<uint8_t>(c), static_cast<uint8_t>(r)};
        };
        auto tileAt = [&](const Packs::Map& m, const Packs::MapCell& c) {
            return m.layout[static_cast<size_t>(c.screen) * Packs::Map::kScreenBytes + static_cast<size_t>(c.row - 2) * 16 + c.column];
        };
        ImGuiIO& sio = ImGui::GetIO();
        // The SMB3 level editor's verbs (E7 step 4), while it has a level:
        // the level editor's own (pick-object, move-picked, add-object K X
        // ROW -- K the palette's index, X a column across the screens --,
        // add-sprite ID X ROW with the ID in hex, delete-picked, level-undo,
        // level-redo, expect-entries, expect-picked-at, add-area,
        // remove-area, level-area, expect-areas, remember-level,
        // expect-level-remembered), and set-size N, set-byte K V, link-area N
        // (-1: as the header has it).
        // The SMB2 level editor's (E8 step 4), while it has a level:
        // smb2-sublevel N, pick-entry I, pick-enemy PAGE I, move-picked X ROW,
        // delete-picked, add-object HEX X ROW, add-command HEX X ROW,
        // add-enemy HEX X ROW, set-size N, set-destination LEVEL SUB PAGE
        // (hex level ID, or "this"), set-header FIELD V, set-row FIELD V,
        // add-sublevel, remove-sublevel, level-undo, level-redo, and the
        // checks expect-entries OBJECTS COMMANDS ENEMIES (the page skips not
        // counted), expect-sublevels N, expect-picked-at X ROW,
        // expect-picked-drawn, remember-level, expect-level-remembered.
        if (gameTab != kMapsTab && smb2Editor.Level() >= 0) {
            using Kind = Editor::Smb2LevelEditor::PickKind;
            const auto& d = smb2Editor.Data();
            const Packs::Level* now = pack && smb2Editor.Level() < static_cast<int>(pack->levels.size())
                                          ? &pack->levels[static_cast<size_t>(smb2Editor.Level())]
                                          : nullptr;
            static std::optional<Packs::Level> remembered;
            auto hex = [&]() {
                std::string t;
                line >> t;
                return static_cast<int>(std::strtol(t.c_str(), nullptr, 16));
            };
            // The picked entry's cell, as the editor places it.
            auto pickedCell = [&](int& x, int& row) {
                x = row = -1;
                if (!d || smb2Editor.PickedIndex() < 0) return;
                if (smb2Editor.Picked() == Kind::Entry && smb2Editor.PickedIndex() < static_cast<int>(d->entries.size())) {
                    const Packs::Smb2Entry& e = d->entries[static_cast<size_t>(smb2Editor.PickedIndex())];
                    x = d->Horizontal() ? e.Page() * 16 + e.Column() : e.Column();
                    row = d->Horizontal() ? e.PageRow() : e.at;
                } else if (smb2Editor.Picked() == Kind::Enemy) {
                    const int pg = smb2Editor.PickedIndex() >> 8, i = smb2Editor.PickedIndex() & 0xFF;
                    if (pg < static_cast<int>(d->pages.size()) && i < static_cast<int>(d->pages[static_cast<size_t>(pg)].enemies.size())) {
                        const Editor::Smb2LevelEditor::Box b = smb2Editor.EnemyBox(pg, d->pages[static_cast<size_t>(pg)].enemies[static_cast<size_t>(i)]);
                        x = b.x / 16, row = b.y / 16;
                    }
                }
            };
            bool handled = true;
            if (op == "smb2-sublevel") {
                int n = 0;
                line >> n;
                smb2Editor.SetSublevel(n);
            } else if (op == "pick-entry") {
                int i = 0;
                line >> i;
                smb2Editor.Pick(Kind::Entry, i);
            } else if (op == "pick-enemy") {
                int pg = 0, i = 0;
                line >> pg >> i;
                smb2Editor.Pick(Kind::Enemy, pg << 8 | i);
            } else if (op == "move-picked") {
                int x = 0, row = 0;
                line >> x >> row;
                scriptCheck(smb2Editor.MovePicked(x, row), "the picked entry moves to column " + std::to_string(x) + ", row " + std::to_string(row));
            } else if (op == "delete-picked") {
                scriptCheck(smb2Editor.DeletePicked(), "the picked entry is deleted");
            } else if (op == "add-object" || op == "add-command" || op == "add-enemy") {
                const int b = hex();
                int x = 0, row = 0;
                line >> x >> row;
                const bool ok = op == "add-object"    ? smb2Editor.AddObject(static_cast<uint8_t>(b), x, row)
                                : op == "add-command" ? smb2Editor.AddCommand(static_cast<uint8_t>(b), x, row)
                                                      : smb2Editor.AddEnemy(static_cast<uint8_t>(b), x, row);
                char what[96];
                std::snprintf(what, sizeof what, "%s $%02X at column %d, row %d", op.c_str(), b, x, row);
                scriptCheck(ok, what);
            } else if (op == "set-size") {
                int n = 0;
                line >> n;
                scriptCheck(smb2Editor.SetPickedSize(n), "the picked object's size nibble is " + std::to_string(n));
            } else if (op == "set-destination") {
                std::string to;
                int sub = 0, page = 0;
                line >> to >> sub >> page;
                const uint8_t id = to == "this" ? smb2Editor.HostId() : static_cast<uint8_t>(std::strtol(to.c_str(), nullptr, 16));
                scriptCheck(smb2Editor.SetPickedDestination(id, static_cast<uint8_t>(sub), static_cast<uint8_t>(page)),
                            "the picked entry leads to level " + to + ", sublevel " + std::to_string(sub) + ", page " + std::to_string(page));
            } else if (op == "set-header" || op == "set-row") {
                size_t field = 0;
                int v = 0;
                line >> field >> v;
                scriptCheck(op == "set-header" ? smb2Editor.SetHeaderField(field, v) : smb2Editor.SetRowField(field, v),
                            op + " " + std::to_string(field) + " to " + std::to_string(v));
            } else if (op == "add-sublevel") {
                scriptCheck(smb2Editor.AddSublevel(), "add a sublevel");
            } else if (op == "remove-sublevel") {
                scriptCheck(smb2Editor.RemoveSublevel(), "remove the shown sublevel");
            } else if (op == "level-undo") {
                smb2Editor.Undo();
            } else if (op == "level-redo") {
                smb2Editor.Redo();
            } else if (op == "smb2-world") {
                // smb2-world N: the level moved to world N (1-7), its doors re-encoded across 5 / 6.
                int world = 0;
                line >> world;
                const bool ok = smb2Editor.SetWorld(static_cast<uint8_t>(world - 1));
                Packs::Level* after = pack && smb2Editor.Level() >= 0 ? &pack->levels[static_cast<size_t>(smb2Editor.Level())] : nullptr;
                scriptCheck(ok && after && after->smb2World == world - 1, "the level moved to world " + std::to_string(world));
            } else if (op == "expect-sublevels") {
                size_t n = 0;
                line >> n;
                scriptCheck(now && now->smb2Areas.size() == n,
                            "the level has " + std::to_string(n) + " sublevels (" + std::to_string(now ? now->smb2Areas.size() : 0) + ")");
            } else if (op == "expect-entries") {
                size_t objects = 0, commands = 0, enemies = 0;
                line >> objects >> commands >> enemies;
                size_t o = 0, c = 0, e = 0;
                for (const Packs::Smb2Entry& entry : d ? d->entries : std::vector<Packs::Smb2Entry>{}) {
                    if (entry.IsPageSkip()) continue;
                    (entry.IsCommand() ? c : o) += 1;
                }
                for (const Packs::Smb2EnemyPage& pg : d ? d->pages : std::vector<Packs::Smb2EnemyPage>{}) e += pg.enemies.size();
                scriptCheck(o == objects && c == commands && e == enemies,
                            "the sublevel has " + std::to_string(objects) + " objects, " + std::to_string(commands) + " commands and " +
                                std::to_string(enemies) + " enemies (it has " + std::to_string(o) + ", " + std::to_string(c) + " and " +
                                std::to_string(e) + ")");
            } else if (op == "expect-picked-at") {
                int x = 0, row = 0, haveX = -1, haveRow = -1;
                line >> x >> row;
                pickedCell(haveX, haveRow);
                scriptCheck(haveX == x && haveRow == row, "the picked entry is at column " + std::to_string(x) + ", row " + std::to_string(row) +
                                                              " (it is at " + std::to_string(haveX) + ", " + std::to_string(haveRow) + ")");
            } else if (op == "expect-picked-drawn") {
                // The game's own decoder drew the picked object, at the cell
                // the editor has it at (its footprint holds its anchor).
                const auto& c = smb2Editor.Canvas();
                int column = -1, row = -1;
                pickedCell(column, row);
                bool ok = false;
                if (c && smb2Editor.Picked() == Kind::Entry && smb2Editor.PickedIndex() >= 0 &&
                    smb2Editor.PickedIndex() < static_cast<int>(c->entries.size())) {
                    for (const auto& [cc, cr] : c->entries[static_cast<size_t>(smb2Editor.PickedIndex())].cells) ok |= cc == column && cr == row;
                }
                scriptCheck(ok, "the game draws the picked object at its cell (" + std::to_string(column) + ", " + std::to_string(row) + ")");
            } else if (op == "remember-level") {
                remembered = now ? std::optional<Packs::Level>(*now) : std::nullopt;
            } else if (op == "expect-level-remembered") {
                scriptCheck(now && remembered && *now == *remembered, "the level is as it was remembered, byte for byte");
            } else {
                handled = false;
            }
            if (handled) return;
        }
        if (gameTab != kMapsTab && smb3Editor.Level() >= 0) {
            using Kind = Editor::Smb3LevelEditor::PickKind;
            const auto& d = smb3Editor.Data();
            const Packs::Level* now = pack && smb3Editor.Level() < static_cast<int>(pack->levels.size())
                                          ? &pack->levels[static_cast<size_t>(smb3Editor.Level())]
                                          : nullptr;
            static std::optional<Packs::Level> remembered;
            bool handled = true;
            if (op == "pick-object" || op == "pick-sprite") {
                int i = 0;
                line >> i;
                smb3Editor.Pick(op == "pick-object" ? Kind::Object : Kind::Sprite, i);
            } else if (op == "move-picked") {
                int x = 0, row = 0;
                line >> x >> row;
                scriptCheck(smb3Editor.MovePicked(x, row), "the picked entry moves to column " + std::to_string(x) + ", row " + std::to_string(row));
            } else if (op == "resize-picked-to") {
                // resize-picked-to X Y: the size handle let go at canvas pixel (X, Y).
                int x = 0, y = 0;
                line >> x >> y;
                scriptCheck(smb3Editor.ResizePickedTo(x, y), "the picked object resized by its edge to (" + std::to_string(x) + ", " + std::to_string(y) + ")");
            } else if (op == "resize-picked-by") {
                // resize-picked-by DX DY: the size handle let go DX / DY cells past the picked object's far edges.
                int dx = 0, dy = 0;
                line >> dx >> dy;
                const std::array<int, 4> b = smb3Editor.PickedBox();
                scriptCheck(smb3Editor.ResizePickedTo(b[0] + b[2] + dx * 16, b[1] + b[3] + dy * 16),
                            "the picked object resized by its edge, " + std::to_string(dx) + " / " + std::to_string(dy) + " cells");
            } else if (op == "expect-picked-length") {
                // expect-picked-length N: the picked object's size nibble.
                int n = 0;
                line >> n;
                const auto& d = smb3Editor.Data();
                const int have = d && smb3Editor.PickedIndex() >= 0 && smb3Editor.Picked() == Kind::Object
                                     ? d->objects[static_cast<size_t>(smb3Editor.PickedIndex())].b[2] & 0x0F
                                     : -1;
                scriptCheck(have == n, "the picked object's size is " + std::to_string(n) + " (" + std::to_string(have) + ")");
            } else if (op == "delete-picked") {
                scriptCheck(smb3Editor.DeletePicked(), "the picked entry is deleted");
            } else if (op == "add-object") {
                int k = 0, x = 0, row = 0;
                line >> k >> x >> row;
                const std::vector<Packs::Smb3ObjectKind> palette = Packs::Smb3ObjectPalette(smb3Editor.TilesetOf(smb3Editor.Area()));
                const bool ok = k >= 0 && k < static_cast<int>(palette.size()) && smb3Editor.AddObject(palette[static_cast<size_t>(k)].object, x, row);
                scriptCheck(ok, "add-object " + (k >= 0 && k < static_cast<int>(palette.size()) ? palette[static_cast<size_t>(k)].name : std::to_string(k)) +
                                    " at column " + std::to_string(x) + ", row " + std::to_string(row));
            } else if (op == "add-object-name") {
                // add-object-name NAME X ROW: the palette's entry by name, _ for spaces.
                std::string name;
                int x = 0, row = 0;
                line >> name >> x >> row;
                std::replace(name.begin(), name.end(), '_', ' ');
                bool ok = false;
                for (const Packs::Smb3ObjectKind& k : Packs::Smb3ObjectPalette(smb3Editor.TilesetOf(smb3Editor.Area()))) {
                    if (!ok && k.name == name) ok = smb3Editor.AddObject(k.object, x, row);
                }
                scriptCheck(ok, "add-object " + name + " at column " + std::to_string(x) + ", row " + std::to_string(row));
            } else if (op == "add-sprite") {
                std::string id;
                int x = 0, row = 0;
                line >> id >> x >> row;
                const uint8_t sid = static_cast<uint8_t>(std::strtoul(id.c_str(), nullptr, 16));
                scriptCheck(smb3Editor.AddSprite(sid, x, row), "add-sprite " + Packs::Smb3SpriteName(sid) + " at column " + std::to_string(x) +
                                                                   ", row " + std::to_string(row));
            } else if (op == "set-size") {
                int n = 0;
                line >> n;
                scriptCheck(smb3Editor.SetPickedSize(n), "the picked object's size is " + std::to_string(n));
            } else if (op == "set-byte") {
                int k = 0, v = 0;
                line >> k >> v;
                scriptCheck(smb3Editor.SetPickedByte(k, static_cast<uint8_t>(v)), "the picked object's byte " + std::to_string(k + 1) + " is " + std::to_string(v));
            } else if (op == "link-area") {
                int n = 0;
                line >> n;
                scriptCheck(smb3Editor.LinkArea(n), "the shown area's pipes lead to " + std::to_string(n));
            } else if (op == "level-undo") {
                smb3Editor.Undo();
            } else if (op == "level-redo") {
                smb3Editor.Redo();
            } else if (op == "add-area") {
                scriptCheck(smb3Editor.AddArea(), "add an area");
            } else if (op == "remove-area") {
                scriptCheck(smb3Editor.RemoveArea(), "remove the shown area");
            } else if (op == "level-area") {
                int i = 0;
                line >> i;
                smb3Editor.SetArea(i);
            } else if (op == "expect-areas") {
                size_t n = 0;
                line >> n;
                scriptCheck(now && now->smb3Areas.size() == n,
                            "the level has " + std::to_string(n) + " areas (" + std::to_string(now ? now->smb3Areas.size() : 0) + ")");
            } else if (op == "expect-vertical") {
                // expect-vertical N: the shown area is vertical, N screens tall.
                int n = 0;
                line >> n;
                const auto& c = smb3Editor.Canvas();
                const int have = c && c->layout.vertical ? c->layout.screens : 0;
                scriptCheck(smb3Editor.Vertical() && have == n && c->picture.vertical && c->picture.Width() == 256 &&
                                c->picture.height == n * Editor::LevelCanvas::kVerticalScreenHeight,
                            "the shown area is vertical, " + std::to_string(n) + " screens tall (" + std::to_string(have) + ")");
            } else if (op == "expect-picked-drawn") {
                // The game's own loader drew the picked object, and at the
                // cell the editor has it at (its footprint holds its anchor).
                const auto& c = smb3Editor.Canvas();
                bool ok = false;
                int column = -1, row = -1;
                if (d && c && smb3Editor.Picked() == Kind::Object && smb3Editor.PickedIndex() >= 0 &&
                    smb3Editor.PickedIndex() < static_cast<int>(d->objects.size()) && smb3Editor.PickedIndex() < static_cast<int>(c->objects.size())) {
                    const Packs::Smb3Object& o = d->objects[static_cast<size_t>(smb3Editor.PickedIndex())];
                    column = o.CellColumn(d->Vertical()), row = o.CellRow(d->Vertical());
                    for (const auto& [cc, cr] : c->objects[static_cast<size_t>(smb3Editor.PickedIndex())].cells) ok |= cc == column && cr == row;
                }
                scriptCheck(ok, "the game draws the picked object at its cell (" + std::to_string(column) + ", " + std::to_string(row) + ")");
            } else if (op == "remember-level") {
                remembered = now ? std::optional<Packs::Level>(*now) : std::nullopt;
            } else if (op == "expect-level-remembered") {
                // (where it differs first: an area's level or sprite bytes)
                std::string where;
                for (size_t a = 0; now && remembered && where.empty() && a < std::min(now->smb3Areas.size(), remembered->smb3Areas.size()); ++a) {
                    for (const auto& [name, have, had] : {std::tuple{"level", &now->smb3Areas[a].level, &remembered->smb3Areas[a].level},
                                                          std::tuple{"sprite", &now->smb3Areas[a].sprites, &remembered->smb3Areas[a].sprites}}) {
                        if (!where.empty() || *have == *had) continue;
                        size_t k = 0;
                        while (k < have->size() && k < had->size() && (*have)[k] == (*had)[k]) ++k;
                        where = "; area " + std::to_string(a) + "'s " + name + " bytes differ from byte " + std::to_string(k) + " (" +
                                std::to_string(have->size()) + " bytes, were " + std::to_string(had->size()) + ")";
                    }
                }
                scriptCheck(now && remembered && *now == *remembered, "the level is as it was remembered, byte for byte" + where);
            } else if (op == "expect-entries") {
                size_t objects = 0, sprites = 0;
                line >> objects >> sprites;
                const size_t o = d ? d->objects.size() : 0, sp = d ? d->sprites.size() : 0;
                scriptCheck(o == objects && sp == sprites, "the area has " + std::to_string(objects) + " objects and " + std::to_string(sprites) +
                                                               " sprites (it has " + std::to_string(o) + " and " + std::to_string(sp) + ")");
            } else if (op == "expect-picked-at") {
                int x = 0, row = 0, haveX = -1, haveRow = -1;
                line >> x >> row;
                if (d && smb3Editor.PickedIndex() >= 0) {
                    if (smb3Editor.Picked() == Kind::Object && smb3Editor.PickedIndex() < static_cast<int>(d->objects.size())) {
                        const Packs::Smb3Object& o = d->objects[static_cast<size_t>(smb3Editor.PickedIndex())];
                        haveX = o.CellColumn(d->Vertical()), haveRow = o.CellRow(d->Vertical());
                    } else if (smb3Editor.Picked() == Kind::Sprite && smb3Editor.PickedIndex() < static_cast<int>(d->sprites.size())) {
                        const Packs::Smb3Sprite& sp = d->sprites[static_cast<size_t>(smb3Editor.PickedIndex())];
                        haveX = sp.CellColumn(d->Vertical()), haveRow = sp.CellRow();
                    }
                }
                scriptCheck(haveX == x && haveRow == row, "the picked entry is at column " + std::to_string(x) + ", row " + std::to_string(row) +
                                                              " (it is at " + std::to_string(haveX) + ", " + std::to_string(haveRow) + ")");
            } else {
                handled = false;
            }
            if (handled) return;
        }
        // The remap view's (E6 step 4): reskin-open (the selected cartridge
        // level), exgfx-load PATH [BPP], expal-load PATH, reskin-assign EX
        // TILE [W H [FRAME]] (numbers in C notation: 0x208), reskin-row ROW
        // EXROW, reskin-colour ROW INDEX COLOUR, reskin-map16 M Q WORD,
        // reskin-save NAME (_ for spaces), reskin-undo, reskin-redo,
        // reskin-preview, reskin-close; and the checks expect-reskin-bytes N,
        // expect-reskin-tile TILE EX (the level's tile, every frame, is the
        // ExGFX tile), expect-pack-reskins N M (N reskins, M cartridge areas
        // given one), expect-canvas-reskinned (the canvas differs from the
        // one shown at reskin-open).
        {
            static std::vector<uint32_t> canvasBefore;
            auto number = [&]() {
                std::string t;
                line >> t;
                return static_cast<int>(std::strtol(t.c_str(), nullptr, 0));
            };
            bool handled = true;
            if (op == "reskin-open") {
                const std::span<const Randomizer::LevelEntry> list = gameTab == kMapsTab ? std::span<const Randomizer::LevelEntry>()
                                                                                        : Randomizer::Levels(kGames[gameTab].index);
                canvasBefore = canvas ? canvas->rgba : std::vector<uint32_t>();
                if (selected < static_cast<int>(list.size())) OpenReskin(kGames[gameTab], list[static_cast<size_t>(selected)]);
                if (selected >= kPackLevelBase) OpenPackReskin(selected - kPackLevelBase); // (a pack level's own areas)
                scriptCheck(reskinEditor.IsOpen(), "the remap view opens on the selected level" + (status.empty() ? "" : " (" + status + ")"));
            } else if (op == "exgfx-load" || op == "expal-load") {
                std::string path;
                line >> path;
                int bpp = 4;
                if (op == "exgfx-load") line >> bpp;
                std::string error;
                const bool ok = op == "exgfx-load" ? reskinEditor.LoadExGfx(path, bpp == 2 ? 2 : 4, error) : reskinEditor.LoadPalette(path, error);
                scriptCheck(ok, op + " " + path + (ok ? "" : ": " + error));
            } else if (op == "reskin-assign") {
                const int ex = number(), tile = number();
                int w = 1, h = 1, frame = -1;
                if (line.peek() != EOF) w = std::max(1, number());
                if (line.peek() != EOF) h = std::max(1, number());
                if (line.peek() != EOF) frame = number();
                char what[120];
                std::snprintf(what, sizeof what, "ExGFX tile %d (%dx%d) put over the level's tile $%03X", ex, w, h, tile);
                scriptCheck(reskinEditor.Assign(ex, tile, w, h, frame), what);
            } else if (op == "expect-tile-users") {
                // expect-tile-users TILE M: BG tile TILE is drawn by metatile M (the view's tiles by use).
                const int tile = number(), m = number();
                const std::vector<uint16_t> users = reskinEditor.TileUsers(tile);
                char what[120];
                std::snprintf(what, sizeof what, "tile $%03X is drawn by metatile $%02X (%zu metatiles draw it)", tile, m, users.size());
                scriptCheck(std::find(users.begin(), users.end(), static_cast<uint16_t>(m)) != users.end(), what);
            } else if (op == "reskin-cycle") {
                // reskin-cycle CYCLE ROW COLUMN COLOUR: a palette cycle's colour (Packs::PaletteCycles).
                const int cycle = number(), row = number(), column = number(), colour = number();
                scriptCheck(reskinEditor.SetCycleColour(cycle, row, column, static_cast<uint16_t>(colour)) &&
                                reskinEditor.CycleColour(cycle, row, column) == colour,
                            "palette cycle " + std::to_string(cycle) + "'s colour set");
            } else if (op == "expect-cgram-colour") {
                // expect-cgram-colour INDEX COLOUR FRAMES: within FRAMES game frames, CGRAM colour INDEX is COLOUR.
                const int index = number(), colour = number(), frames = number();
                bool seen = false;
                for (int f = 0; f < frames && !seen; ++f) {
                    GameFrame(false);
                    const uint8_t* c = machine.ppu.DebugCGRAM() + index * 2;
                    seen = (c[0] | (c[1] << 8)) == colour;
                }
                char what[120];
                std::snprintf(what, sizeof what, "CGRAM colour $%02X is $%04X within %d frames", index, colour, frames);
                scriptCheck(seen, what);
            } else if (op == "reskin-layer") {
                // reskin-layer bg|layer3|sprites: which of the level's tiles the view shows and Assign changes.
                std::string which;
                line >> which;
                reskinEditor.SetLayer(which == "layer3" ? Editor::GfxLayer::Layer3 : which == "sprites" ? Editor::GfxLayer::Sprites : Editor::GfxLayer::Bg);
            } else if (op == "expect-vram-layer-tile") {
                // expect-vram-layer-tile layer3|sprites TILE EX: that layer's tile in VRAM now is the generated ExGFX tile
                // (in its depth), a reskin the game itself applied.
                std::string which;
                line >> which;
                const int tile = number(), ex = number();
                const Soup::PPU::DebugBGConfig config = machine.ppu.DebugBG();
                const bool l3 = which == "layer3";
                size_t at = 0;
                if (l3) {
                    at = ((config.nba[1] & 0x0Fu) * 0x1000u * 2 + static_cast<size_t>(tile) * 16) & 0xFFFF;
                } else {
                    const size_t base = static_cast<size_t>(config.obsel & 0x07) << 13;
                    const size_t second = base + ((static_cast<size_t>((config.obsel >> 3) & 0x03) + 1) << 12);
                    at = (((tile < 256 ? base : second) * 2) + static_cast<size_t>(tile & 0xFF) * 32) & 0xFFFF;
                }
                const std::vector<uint8_t> raw = SampleExGfx();
                std::vector<uint8_t> want(32, 0);
                Packs::EncodeTile(Packs::DecodeTile(raw.data() + ex * 32, 4), l3 ? 2 : 4, want.data());
                const bool same = std::equal(want.begin(), want.begin() + (l3 ? 16 : 32), machine.ppu.DebugVRAM() + at);
                char what[120];
                std::snprintf(what, sizeof what, "VRAM's %s tile $%03X is the generated ExGFX tile %d", which.c_str(), tile, ex);
                scriptCheck(same, what);
            } else if (op == "reskin-area") {
                // reskin-area N: the view shows the target's area N, captured in it (its VRAM not the area's before).
                const int n = number();
                const std::vector<uint8_t> before = reskinEditor.Sources() ? reskinEditor.Sources()->vramBytes : std::vector<uint8_t>();
                const bool ok = reskinEditor.ShowArea(n);
                const std::vector<uint8_t> after = reskinEditor.Sources() ? reskinEditor.Sources()->vramBytes : std::vector<uint8_t>();
                size_t differ = 0;
                for (size_t i = 0; i < before.size() && i < after.size(); ++i) differ += before[i] != after[i];
                scriptCheck(ok && reskinEditor.ShownArea() == n && differ > 0,
                            "the view shows area " + std::to_string(n) + " (" + std::to_string(differ) + " VRAM bytes not the last area's)" +
                                (ok ? "" : ": " + reskinEditor.Status()));
            } else if (op == "reskin-match") {
                // reskin-match ROW EXROW: assigns matched to the sheet's row ROW from the ExGFX row EXROW; reskin-match off.
                std::string first;
                line >> first;
                if (first == "off") {
                    reskinEditor.SetMatch(false, 0, 0);
                } else {
                    const int row = static_cast<int>(std::strtol(first.c_str(), nullptr, 0)), ex = number();
                    reskinEditor.SetMatch(true, row, ex);
                    scriptCheck(reskinEditor.Matching(), "colour matching on, the level's row " + first + " from the ExGFX row " + std::to_string(ex));
                }
            } else if (op == "expect-reskin-tile-matched") {
                // expect-reskin-tile-matched TILE EX: the level's tile is the generated ExGFX tile EX through the match map,
                // and the map is not the identity (else the check would prove nothing).
                const int tile = number(), ex = number();
                const std::array<uint8_t, 16> map = reskinEditor.MatchMap();
                int moved = 0;
                for (int i = 1; i < 16; ++i) moved += map[static_cast<size_t>(i)] != i;
                const std::vector<uint8_t> raw = SampleExGfx();
                std::array<uint8_t, 64> px = Packs::DecodeTile(raw.data() + ex * 32, 4);
                for (uint8_t& v : px) v = map[v & 15];
                std::vector<uint8_t> want(32);
                Packs::EncodeTile(px, 4, want.data());
                char what[160];
                std::snprintf(what, sizeof what, "the level's tile $%03X is the generated ExGFX tile %d matched (%d of 15 colours moved)", tile, ex,
                              moved);
                scriptCheck(moved > 0 && reskinEditor.TileBytes(tile, 0) == want, what);
            } else if (op == "reskin-row") {
                const int row = number(), ex = number();
                scriptCheck(reskinEditor.SetRow(row, ex), "row " + std::to_string(row) + "'s colours from the ExGFX palette's row " + std::to_string(ex));
            } else if (op == "reskin-colour") {
                const int row = number(), index = number(), colour = number();
                scriptCheck(reskinEditor.SetColour(row, index, static_cast<uint16_t>(colour)), "a colour of row " + std::to_string(row) + " set");
            } else if (op == "reskin-map16") {
                const int m = number(), q = number(), word = number();
                scriptCheck(reskinEditor.SetMap16(static_cast<uint16_t>(m), q, static_cast<uint16_t>(word)), "a Map16 word set");
            } else if (op == "reskin-page-add") {
                // reskin-page-add bg|sprite N: a page added, as page N.
                std::string kind;
                line >> kind;
                const int want = number();
                const int got = reskinEditor.AddPage(kind == "sprite");
                scriptCheck(got == want, kind + " page " + std::to_string(want) + " added (" + std::to_string(got) + ")");
            } else if (op == "reskin-page-assign") {
                // reskin-page-assign bg|sprite PAGE EX TILE [W H]
                std::string kind;
                line >> kind;
                const int page = number(), ex = number(), tile = number();
                int w = 1, h = 1;
                if (line.peek() != EOF) w = std::max(1, number());
                if (line.peek() != EOF) h = std::max(1, number());
                char what[120];
                std::snprintf(what, sizeof what, "ExGFX tile %d (%dx%d) put on %s page %d's tile $%03X", ex, w, h, kind.c_str(), page, tile);
                scriptCheck(reskinEditor.PageAssign(kind == "sprite", page, ex, tile, w, h), what);
            } else if (op == "reskin-page-row") {
                std::string kind;
                line >> kind;
                const int page = number(), row = number(), ex = number();
                scriptCheck(reskinEditor.PageRow(kind == "sprite", page, row, ex),
                            kind + " page " + std::to_string(page) + "'s row " + std::to_string(row) + " from the ExGFX palette's row " + std::to_string(ex));
            } else if (op == "reskin-bank") {
                // reskin-bank M Q PAGE: metatile M's quadrant Q (Map16's order) from BG page PAGE.
                const int m = number(), q = number(), page = number();
                scriptCheck(reskinEditor.Bank(static_cast<uint16_t>(m), q, page) && reskinEditor.BankedPage(static_cast<uint16_t>(m), q) == page,
                            "metatile " + std::to_string(m) + "'s quadrant " + std::to_string(q) + " banked onto page " + std::to_string(page));
            } else if (op == "reskin-skin") {
                const int id = number(), page = number();
                scriptCheck(reskinEditor.Skin(static_cast<uint16_t>(id), page), "sprite ID " + std::to_string(id) + " skinned with sprite page " + std::to_string(page));
            } else if (op == "reskin-show") {
                // reskin-show SHEET METATILE SPRITE: the window's left sheet, Map16 metatile and sprite ID (for a shot).
                const int sheet = number(), m = number(), id = number();
                reskinEditor.Show(sheet, m, id);
            } else if (op == "expect-reskin-pages") {
                // expect-reskin-pages BG SPRITE BANKED SKINS: the pack's copy of the open reskin.
                const size_t bg = static_cast<size_t>(number()), obj = static_cast<size_t>(number());
                const size_t banked = static_cast<size_t>(number()), skins = static_cast<size_t>(number());
                const Packs::Reskin* r = nullptr;
                if (pack) {
                    for (const Packs::Reskin& x : pack->reskins) r = x.name == reskinEditor.Name() ? &x : r;
                }
                char what[160];
                std::snprintf(what, sizeof what, "the pack's reskin has %zu BG and %zu sprite page(s), %zu banked metatile(s), %zu skin(s) (%zu, %zu, %zu, %zu)", bg, obj,
                              banked, skins, r ? r->pages.size() : 0, r ? r->objPages.size() : 0, r ? r->banked.size() : 0, r ? r->sprites.size() : 0);
                scriptCheck(r && r->pages.size() == bg && r->objPages.size() == obj && r->banked.size() == banked && r->sprites.size() == skins, what);
            } else if (op == "expect-bg-tags") {
                // expect-bg-tags N: at least N BG1 tilemap words drawn from a pack's page now.
                const int n = number();
                const int have = machine.ppu.BgGuestTaggedWords();
                scriptCheck(have >= n, "at least " + std::to_string(n) + " tilemap words are drawn from a page (" + std::to_string(have) + ")");
            } else if (op == "reskin-save") {
                std::string name;
                line >> name;
                std::replace(name.begin(), name.end(), '_', ' ');
                scriptCheck(reskinEditor.SaveToPack(name), "the reskin \"" + name + "\" is in the pack");
            } else if (op == "reskin-use") {
                std::string name;
                line >> name;
                std::replace(name.begin(), name.end(), '_', ' ');
                scriptCheck(reskinEditor.UseReskin(name), "the level takes up the reskin \"" + name + "\"");
            } else if (op == "select") {
                // select N: the list's entry N (a level, a map), as a click.
                selected = number();
            } else if (op == "reskin-undo") {
                reskinEditor.Undo();
            } else if (op == "reskin-redo") {
                reskinEditor.Redo();
            } else if (op == "reskin-preview") {
                reskinEditor.Refresh();
            } else if (op == "reskin-close") {
                reskinEditor.Close();
                reskinSpec.clear();
                reskinDraft.reset();
                canvasKey = -1;
            } else if (op == "expect-reskin-bytes") {
                const int n = number();
                scriptCheck(static_cast<int>(reskinEditor.ChangedBytes()) == n,
                            "the reskin changes " + std::to_string(n) + " bytes (" + std::to_string(reskinEditor.ChangedBytes()) + ")");
            } else if (op == "expect-reskin-tile") {
                // (in the view's layer's depth: a Layer 3 tile keeps the indexes' low two bits)
                const int tile = number(), ex = number();
                const std::vector<uint8_t> raw = SampleExGfx();
                const int bpp = reskinEditor.Layer() == Editor::GfxLayer::Layer3 ? 2 : 4;
                std::vector<uint8_t> want(32, 0);
                Packs::EncodeTile(Packs::DecodeTile(raw.data() + ex * 32, 4), bpp, want.data());
                want.resize(bpp == 2 ? 16 : 32);
                bool same = reskinEditor.Frames(tile) > 0;
                for (int f = 0; same && f < reskinEditor.Frames(tile); ++f) same = reskinEditor.TileBytes(tile, f) == want;
                char what[120];
                std::snprintf(what, sizeof what, "the level's tile $%03X is the generated ExGFX tile %d in its %d frame(s)", tile, ex, reskinEditor.Frames(tile));
                scriptCheck(same, what);
            } else if (op == "expect-pack-reskins") {
                const size_t n = static_cast<size_t>(number()), m = static_cast<size_t>(number());
                const size_t have = pack ? pack->reskins.size() : 0, areas = pack ? pack->areaReskins.size() : 0;
                scriptCheck(have == n && areas == m, "the pack has " + std::to_string(n) + " reskin(s) given to " + std::to_string(m) +
                                                         " area(s) (" + std::to_string(have) + ", " + std::to_string(areas) + ")");
            } else if (op == "expect-level-reskin") {
                // expect-level-reskin LEVEL AREA NAME: a pack level's area names the reskin.
                const int level = number(), area = number();
                std::string name;
                line >> name;
                std::replace(name.begin(), name.end(), '_', ' ');
                std::string named = "(no such area)";
                if (pack && level >= 0 && level < static_cast<int>(pack->levels.size())) {
                    const Packs::Level& l = pack->levels[static_cast<size_t>(level)];
                    const size_t a = static_cast<size_t>(area);
                    if (a < l.smbAreas.size()) named = l.smbAreas[a].reskin;
                    if (a < l.smb3Areas.size()) named = l.smb3Areas[a].reskin;
                    if (a < l.smb2Areas.size()) named = l.smb2Areas[a].reskin;
                }
                scriptCheck(named == name, "pack level " + std::to_string(level) + "'s area " + std::to_string(area) + " names the reskin \"" +
                                               name + "\" (\"" + named + "\")");
            } else if (op == "expect-vram-tile") {
                // expect-vram-tile TILE EX: BG1's tile in VRAM now is the
                // generated ExGFX tile (a reskin the game itself applied).
                const int tile = number(), ex = number();
                const auto regs = machine.ppu.DebugLayerRegisters();
                const size_t at = ((regs[13] & 0x0Fu) * 0x1000u * 2 + static_cast<size_t>(tile) * 32) & 0xFFFF;
                const std::vector<uint8_t> raw = SampleExGfx();
                const bool same = std::equal(raw.begin() + ex * 32, raw.begin() + ex * 32 + 32, machine.ppu.DebugVRAM() + at);
                char what[120];
                std::snprintf(what, sizeof what, "VRAM's BG1 tile $%03X is the generated ExGFX tile %d", tile, ex);
                scriptCheck(same, what);
            } else if (op == "expect-canvas-reskinned") {
                size_t differ = 0;
                if (canvas && canvas->rgba.size() == canvasBefore.size()) {
                    for (size_t i = 0; i < canvasBefore.size(); ++i) differ += canvas->rgba[i] != canvasBefore[i];
                }
                scriptCheck(differ > 0, "the canvas, drawn by the game with the reskin, differs from before it (" + std::to_string(differ) + " pixels)");
            } else {
                handled = false;
            }
            if (handled) return;
        }
        // The SMB3 tab's own: copy-level (the selected cartridge level into
        // the pack) and new-level.
        if (gameTab != kMapsTab && kGames[gameTab].index == kSmb2.index && (op == "copy-level" || op == "new-level")) {
            // An SMB2 cartridge level (the selected one) into the pack, or the template.
            const bool ok = op == "new-level" ? NewSmb2Level() : CopySmb2Level(selected);
            scriptCheck(ok, op == "new-level" ? "a new SMB2 level" : "the selected SMB2 level copied into the pack");
            return;
        }
        if (gameTab != kMapsTab && kGames[gameTab].index == kSmb3.index && (op == "copy-level" || op == "new-level")) {
            const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(kSmb3.index);
            const bool ok = op == "new-level" ? NewSmb3Level()
                                              : selected < static_cast<int>(list.size()) && CopySmb3Level(list[static_cast<size_t>(selected)]);
            scriptCheck(ok, op == "new-level" ? "a new SMB3 level" : "the selected SMB3 level copied into the pack");
            return;
        }
        if (op == "wait") {
            line >> scriptWait;
        } else if (op == "tool") {
            int t = 0;
            line >> t;
            mapEditor.SetTool(t);
        } else if (op == "move-picked") {
            int x = 0, row = 0;
            line >> x >> row;
            scriptCheck(levelEditor.MovePicked(x, row), "the picked entry moves to column " + std::to_string(x) + ", row " + std::to_string(row));
        } else if (op == "palette-pictures") {
            // palette-pictures FILE MIN: the shown level's palette pictures
            // (the SMB1 / The Lost Levels editor's, else SMB2's), at least
            // MIN of them drawn, written side by side to FILE (a .bmp).
            std::string file;
            size_t least = 0;
            line >> file >> least;
            std::vector<Editor::PalettePicture> pictures;
            if (pack && levelEditor.Level() >= 0) {
                const Packs::Level& l = pack->levels[static_cast<size_t>(levelEditor.Level())];
                std::vector<Packs::SmbObject> objects;
                for (const Packs::SmbObjectKind& k : Packs::SmbObjectPalette(l.game)) objects.push_back(k.object);
                pictures = SmbPalettePictures(l.game, l.smbAreas[0], 0, objects);
            } else if (pack && smb2Editor.Level() >= 0) {
                std::vector<uint8_t> objects;
                for (int b = 0; b < 0x30; ++b) {
                    if (b != 0x0E && b != 0x2F) objects.push_back(static_cast<uint8_t>(b));
                }
                for (int type = 3; type <= 0xF; ++type) objects.push_back(static_cast<uint8_t>(type << 4 | 2));
                pictures = Smb2PalettePictures(pack->levels[static_cast<size_t>(smb2Editor.Level())], smb2Editor.Sublevel(), objects);
            }
            size_t drawn = 0;
            int width = 0, height = 0;
            for (const Editor::PalettePicture& p : pictures) {
                if (p.rgba.empty()) continue;
                ++drawn;
                width += p.w + 4;
                height = std::max(height, p.h);
            }
            if (drawn > 0 && !file.empty()) {
                // Side by side: a canvas of one "screen" as wide as all of them.
                Editor::LevelCanvas sheet;
                sheet.screens = (width + Editor::LevelCanvas::kScreenWidth - 1) / Editor::LevelCanvas::kScreenWidth;
                sheet.height = height;
                sheet.rgba.assign(static_cast<size_t>(sheet.Width()) * static_cast<size_t>(height), 0xFF202020u);
                int x = 0;
                for (const Editor::PalettePicture& p : pictures) {
                    if (p.rgba.empty()) continue;
                    for (int row = 0; row < p.h; ++row) {
                        std::copy_n(p.rgba.begin() + static_cast<ptrdiff_t>(row) * p.w, p.w,
                                    sheet.rgba.begin() + static_cast<ptrdiff_t>(row) * sheet.Width() + x);
                    }
                    x += p.w + 4;
                }
                WriteBmp(file, sheet);
            }
            scriptCheck(drawn >= least, std::to_string(drawn) + " of the palette's " + std::to_string(pictures.size()) + " entries have a picture (at least " +
                                            std::to_string(least) + ")");
        } else if (op == "resize-picked-to") {
            // resize-picked-to X Y: the size handle let go at canvas pixel (X, Y).
            int x = 0, y = 0;
            line >> x >> y;
            scriptCheck(levelEditor.ResizePickedTo(x, y), "the picked object resized by its edge to (" + std::to_string(x) + ", " + std::to_string(y) + ")");
        } else if (op == "expect-picked-length") {
            // expect-picked-length N: the picked object's width or height, in metatiles.
            int n = 0;
            line >> n;
            const auto& d = levelEditor.Data();
            int have = -1;
            if (d && pack && levelEditor.Level() >= 0 && levelEditor.PickedIndex() >= 0 && levelEditor.Picked() == Editor::LevelEditor::PickKind::Object) {
                have = Packs::DescribeSmbObject(pack->levels[static_cast<size_t>(levelEditor.Level())].game,
                                                d->objects[static_cast<size_t>(levelEditor.PickedIndex())])
                           .length;
            }
            scriptCheck(have == n, "the picked object's length is " + std::to_string(n) + " (" + std::to_string(have) + ")");
        } else if (op == "delete-picked") {
            scriptCheck(levelEditor.DeletePicked(), "the picked entry is deleted");
        } else if (op == "add-object" || op == "add-sprite") {
            int kind = 0, x = 0, row = 0;
            line >> kind >> x >> row;
            const Packs::Game g = kGames[gameTab].index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1;
            bool added = false;
            if (op == "add-object") {
                const std::vector<Packs::SmbObjectKind> palette = Packs::SmbObjectPalette(g);
                if (kind >= 0 && kind < static_cast<int>(palette.size())) added = levelEditor.AddObject(palette[static_cast<size_t>(kind)].object, x, row);
            } else {
                const std::vector<Packs::SmbSpriteKind> palette = Packs::SmbSpritePalette(g);
                if (kind >= 0 && kind < static_cast<int>(palette.size())) added = levelEditor.AddSprite(palette[static_cast<size_t>(kind)].sprite, x, row);
            }
            scriptCheck(added, op + " " + std::to_string(kind) + " at column " + std::to_string(x) + ", row " + std::to_string(row));
        } else if (op == "remember-level" || op == "expect-level-remembered") {
            // The level's bytes now, and later the same again (an undo's check).
            static std::optional<Packs::Level> remembered;
            const Packs::Level* now =
                pack && levelEditor.Level() >= 0 && levelEditor.Level() < static_cast<int>(pack->levels.size())
                    ? &pack->levels[static_cast<size_t>(levelEditor.Level())]
                    : nullptr;
            if (op == "remember-level") {
                remembered = now ? std::optional<Packs::Level>(*now) : std::nullopt;
            } else {
                scriptCheck(now && remembered && *now == *remembered, "the level is as it was remembered, byte for byte");
            }
        } else if (op == "stop") {
            StopPlaying(); // Esc
        } else if (op == "play-from") {
            // The canvas's right-click "Play from here" at canvas pixel X, Y
            // (the bottom of the square): the level editor's level, else the
            // selected cartridge level.
            // play-from X Y [SCREEN]: and the start is on screen SCREEN.
            int x = 0, y = 0, want = -1;
            line >> x >> y >> want;
            // (snapped to a screen a start can use, as the menus do)
            if (gameTab != kMapsTab && levelEditor.Level() >= 0) {
                const auto& data = levelEditor.Data();
                PlayPackLevel(levelEditor.Level(), Spot{{SnapStartX(data ? Packs::SmbStartScreens(*data) : std::vector<int>{0}, x), y}});
            } else if (gameTab != kMapsTab && smb3Editor.Level() >= 0) {
                PlayPackLevel(smb3Editor.Level(), Spot{{x, y}}, smb3Editor.Area()); // (in the area shown)
            } else if (gameTab != kMapsTab && smb2Editor.Level() >= 0) {
                // (the sublevel shown, the page clicked)
                const int page = smb2Editor.Vertical() ? y / Editor::LevelCanvas::kVerticalScreenHeight : x / Editor::LevelCanvas::kScreenWidth;
                PlayPackLevel(smb2Editor.Level(), Spot{{page << 8, 0}}, smb2Editor.Sublevel());
                want = -1;
            } else if (gameTab != kMapsTab && selected < static_cast<int>(Randomizer::Levels(kGames[gameTab].index).size())) {
                Play(kGames[gameTab], Randomizer::Levels(kGames[gameTab].index)[static_cast<size_t>(selected)],
                     Spot{{SnapStartX(canvasStartScreens, x), y}});
            }
            const int screen = playingRequest ? playingRequest->start.startX / Editor::LevelCanvas::kScreenWidth : -1;
            scriptCheck(playing && (want < 0 || screen == want), "play from (" + std::to_string(x) + ", " + std::to_string(y) + "): " + playingName);
        } else if (op == "expect-start-area") {
            // expect-start-area AREA [PAGE]: the pack level plays in its area
            // AREA (SMB3: the level data pointer, $2B-$2D, is that area's as
            // placed), or SMB2's sublevel AREA with the player on page PAGE.
            int area = 0, page = -1;
            line >> area >> page;
            const uint8_t* wram = machine.bus.Wram();
            std::string got = "not playing";
            bool ok = false;
            if (playing && playingRequest && playingRequest->gameX2 == 8 && playPack) {
                Games::Smb3LevelQuery q;
                q.packLevel = smb3Editor.Level() >= 0 ? static_cast<int16_t>(smb3Editor.Level()) : int16_t{-1};
                q.area = static_cast<uint8_t>(area);
                Games::Smb3LevelPointers want;
                playPack->Smb3Source()(q, want);
                const uint32_t now = wram[0x1EBB] | (wram[0x1EBC] << 8) | (static_cast<uint32_t>(wram[0x1EBD]) << 16); // (the area's pointer, as test marks read it)
                char t[80];
                std::snprintf(t, sizeof t, "the level at $%06X, area %d's at $%06X", now, area, want.level);
                got = t;
                ok = want.level != 0 && now == want.level;
            } else if (playing && playingRequest && playingRequest->gameX2 == 6) {
                const bool vertical = wram[0x00EB] == 0; // Level_IsHorizontalLevelFlag
                const int playerPage = vertical ? wram[0x001E] : wram[0x0014];
                got = "sublevel " + std::to_string(wram[0x0534]) + ", page " + std::to_string(playerPage);
                ok = wram[0x0534] == area && (page < 0 || playerPage == page);
            }
            scriptCheck(ok, "the level plays in its area " + std::to_string(area) + (page >= 0 ? " on page " + std::to_string(page) : "") + " (" + got + ")");
        } else if (op == "kill") {
            // A death where the player is, once he is in control (DeathLink's).
            bool killed = false;
            for (int f = 0; f < 2000 && playing && !(killed = cart->KillForDeathLink()); ++f) GameFrame(false);
            scriptCheck(killed, "the player is killed where he stands");
        } else if (op == "expect-marks") {
            // expect-marks N [SCREEN]: the shown level's marks (the level
            // editor's level, else the selected cartridge level), the last on
            // screen SCREEN.
            size_t n = 0;
            int screen = -1;
            line >> n >> screen;
            const std::string key = gameTab != kMapsTab && levelEditor.Level() >= 0 ? PackLevelKey(levelEditor.Level())
                                    : gameTab != kMapsTab && selected < static_cast<int>(Randomizer::Levels(kGames[gameTab].index).size())
                                        ? PlaySpecFor(kGames[gameTab], Randomizer::Levels(kGames[gameTab].index)[static_cast<size_t>(selected)])
                                        : std::string();
            const auto it = marks.find(key);
            const size_t have = it == marks.end() ? 0 : it->second.size();
            const int at = have ? it->second.back().x / Editor::LevelCanvas::kScreenWidth : -1;
            scriptCheck(have == n && (screen < 0 || at == screen), "the level has " + std::to_string(n) + " marks" +
                                                                     (screen < 0 ? "" : ", the last on screen " + std::to_string(screen)) +
                                                                     " (it has " + std::to_string(have) + ", on screen " + std::to_string(at) + ")");
        } else if (op == "campaign") {
            selected = kCampaignSelect;
        } else if (op.rfind("campaign-", 0) == 0) {
            // The campaign editor (E5 step 3), as its buttons work it.
            std::string a;
            line >> a;
            bool ok = false;
            if (op == "campaign-new") {
                ok = campaignEditor.Create(a == "cartridge");
            } else if (op == "campaign-remove") {
                ok = campaignEditor.Remove();
            } else if (op == "campaign-mode") {
                ok = campaignEditor.SetMode(a == "add" ? Packs::CampaignMode::Add : Packs::CampaignMode::Replace);
            } else if (op == "campaign-world") {
                campaignEditor.PickWorld(std::atoi(a.c_str()));
                ok = true;
            } else if (op == "campaign-add-world") {
                ok = campaignEditor.AddWorld();
            } else if (op == "campaign-remove-world") {
                ok = campaignEditor.RemoveWorld();
            } else if (op == "campaign-move-world") {
                ok = campaignEditor.MoveWorld(std::atoi(a.c_str()));
            } else if (op == "campaign-expect-peach") {
                // campaign-expect-peach N: N worlds end with Peach's ending and no castle for her.
                const Packs::Campaign* c = campaignEditor.Campaign();
                const size_t n = c && pack ? Packs::CampaignPeachWithoutCastle(machine.bus, *pack, *c).size() : 0;
                ok = static_cast<int>(n) == std::atoi(a.c_str());
            } else if (op == "campaign-set-world") {
                // LABEL ("-": none), the world it counts as (1-based), hard 0/1
                int countsAs = 1, hard = 0;
                line >> countsAs >> hard;
                ok = campaignEditor.SetWorld(a == "-" ? std::string() : a, countsAs - 1, hard != 0);
            } else if (op == "campaign-add-level") {
                // pack NAME... | cart W-L ("1-2", "A-1")
                Packs::CampaignLevel level;
                std::string rest;
                std::getline(line, rest);
                rest.erase(0, rest.find_first_not_of(' '));
                if (a == "pack") {
                    level.kind = Packs::CampaignLevel::Kind::Pack;
                    level.name = rest;
                } else if (rest.size() >= 3) {
                    const char w = rest[0];
                    level.world = static_cast<uint8_t>(w >= 'A' ? 9 + (w - 'A') : w - '1');
                    level.level = static_cast<uint8_t>(rest[2] - '1');
                }
                ok = campaignEditor.AddLevel(level);
                a += " " + rest;
            } else if (op == "campaign-remove-level") {
                ok = campaignEditor.RemoveLevel(std::atoi(a.c_str()));
            } else if (op == "campaign-move-level") {
                int by = 0;
                line >> by;
                ok = campaignEditor.MoveLevel(std::atoi(a.c_str()), by);
            } else if (op == "campaign-play") {
                // From world A (1-based), as the inspector's button.
                PlayCampaign(kGames[gameTab].index == kSmb2.index ? Packs::Game::Smb2u
                             : kGames[gameTab].index == 1        ? Packs::Game::Smbll
                                                                 : Packs::Game::Smb1,
                             std::atoi(a.c_str()) - 1);
                ok = playing;
            } else if (op == "campaign-place") {
                // expect: the running game's place is world A, level B (1-based), with the
                // level counters ($075F, $075C) C and D (1-based)
                int level = 0, w = 0, l = 0;
                line >> level >> w >> l;
                const bool smbll = playingGame == &kGames[1], smb2 = playingGame == &kSmb2;
                struct {
                    bool in;
                    int world, level;
                } place{};
                if (smb2) {
                    const auto p = cart->Smb2u().DebugCampaignPlace();
                    place = {p.in, p.world, p.level};
                } else if (smbll) {
                    const auto p = cart->Smbll().DebugCampaignPlace();
                    place = {p.in, p.world, p.level};
                } else {
                    const auto p = cart->Smb1().DebugCampaignPlace();
                    place = {p.in, p.world, p.level};
                }
                const uint8_t* wram = machine.bus.Wram();
                // The counters: SMB1/SMBLL $075F and $075C; SMB2 its level ID ($0533) as world-level.
                int haveW = wram[0x075F] + 1, haveL = wram[0x075C] + 1;
                if (smb2) {
                    const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(kSmb2.index);
                    const uint8_t id = wram[0x0533];
                    haveW = id < list.size() ? list[id].world + 1 : 0;
                    haveL = id < list.size() ? list[id].level + 1 : 0;
                }
                char what[160];
                std::snprintf(what, sizeof what, "the campaign plays world %s level %d, the counters %d-%d (it is %d-%d, %d-%d)", a.c_str(),
                              level, w, l, place.world + 1, place.level + 1, haveW, haveL);
                scriptCheck(playing && place.in && place.world + 1 == std::atoi(a.c_str()) && place.level + 1 == level && haveW == w &&
                                haveL == l,
                            what);
                return;
            } else if (op == "campaign-undo") {
                campaignEditor.Undo();
                ok = true;
            } else if (op == "campaign-redo") {
                campaignEditor.Redo();
                ok = true;
            } else if (op == "campaign-expect") {
                // WORLDS, then the picked world's levels as names ("1-2", a pack level's name with _ for spaces)
                const Packs::Campaign* c = campaignEditor.Campaign();
                std::string got = c ? std::to_string(c->worlds.size()) : "none";
                if (c && campaignEditor.PickedWorld() >= 0 && campaignEditor.PickedWorld() < static_cast<int>(c->worlds.size())) {
                    const Packs::CampaignWorld& w = c->worlds[static_cast<size_t>(campaignEditor.PickedWorld())];
                    got += " [" + Packs::CampaignShownLabel(*c, static_cast<size_t>(campaignEditor.PickedWorld())) + "]";
                    for (const Packs::CampaignLevel& l : w.levels) {
                        std::string name = l.kind == Packs::CampaignLevel::Kind::Pack
                                               ? l.name
                                               : Packs::CartridgeLevelName(c->game, l.world, l.level);
                        std::replace(name.begin(), name.end(), ' ', '_');
                        got += " " + name;
                    }
                }
                std::string want = a, more;
                while (line >> more) want += " " + more;
                scriptCheck(got == want, "the campaign is \"" + want + "\" (it is \"" + got + "\")");
                return;
            }
            scriptCheck(ok, op + (a.empty() ? "" : " " + a) + (ok || status.empty() ? "" : " (" + status + ")"));
        } else if (op == "new-level") {
            scriptCheck(NewPackLevel(kGames[gameTab].index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1), "a new level from the template");
        } else if (op == "add-area") {
            int type = 0;
            line >> type;
            scriptCheck(levelEditor.AddArea(type), "add an area of type " + std::to_string(type));
        } else if (op == "remove-area") {
            scriptCheck(levelEditor.RemoveArea(), "remove the shown area");
        } else if (op == "expect-areas") {
            size_t n = 0;
            line >> n;
            const Packs::Level* now = pack && levelEditor.Level() >= 0 && levelEditor.Level() < static_cast<int>(pack->levels.size())
                                          ? &pack->levels[static_cast<size_t>(levelEditor.Level())]
                                          : nullptr;
            scriptCheck(now && now->smbAreas.size() == n,
                        "the level has " + std::to_string(n) + " areas (" + std::to_string(now ? now->smbAreas.size() : 0) + ")");
        } else if (op == "level-undo") {
            levelEditor.Undo();
        } else if (op == "level-redo") {
            levelEditor.Redo();
        } else if (op == "expect-entries") {
            size_t objects = 0, sprites = 0;
            line >> objects >> sprites;
            const auto& d = levelEditor.Data();
            const size_t haveObjects = d ? d->objects.size() : 0, haveSprites = d ? d->sprites.size() : 0;
            scriptCheck(haveObjects == objects && haveSprites == sprites,
                        "the area has " + std::to_string(objects) + " objects and " + std::to_string(sprites) + " sprite entries (it has " +
                            std::to_string(haveObjects) + " and " + std::to_string(haveSprites) + ")");
        } else if (op == "expect-picked-at") {
            int x = 0, row = 0;
            line >> x >> row;
            const auto& d = levelEditor.Data();
            int haveX = -1, haveRow = -1;
            if (d && levelEditor.PickedIndex() >= 0) {
                if (levelEditor.Picked() == Editor::LevelEditor::PickKind::Object) {
                    const Packs::SmbObject& o = d->objects[static_cast<size_t>(levelEditor.PickedIndex())];
                    haveX = o.X(), haveRow = o.Row();
                } else {
                    const Packs::SmbSprite& sp = d->sprites[static_cast<size_t>(levelEditor.PickedIndex())];
                    haveX = sp.X(), haveRow = sp.Row();
                }
            }
            scriptCheck(haveX == x && haveRow == row, "the picked entry is at column " + std::to_string(x) + ", row " + std::to_string(row) +
                                                          " (it is at " + std::to_string(haveX) + ", " + std::to_string(haveRow) + ")");
        } else if (op == "level-area-byte") {
            std::string hex;
            line >> hex;
            const unsigned want = static_cast<unsigned>(std::strtoul(hex.c_str(), nullptr, 16)) & 0x7F;
            bool found = false;
            if (pack && levelEditor.Level() >= 0) {
                const Packs::Level& lv = pack->levels[static_cast<size_t>(levelEditor.Level())];
                for (size_t i = 0; i < lv.smbAreas.size() && !found; ++i) {
                    if ((lv.smbAreas[i].areaByte & 0x7F) == want) {
                        levelEditor.SetArea(static_cast<int>(i));
                        found = true;
                    }
                }
            }
            scriptCheck(found, "the level has area $" + hex);
        } else if (op == "level-area" || op == "pick-object" || op == "pick-sprite") {
            int i = 0;
            line >> i;
            if (op == "level-area") levelEditor.SetArea(i);
            else levelEditor.Pick(op == "pick-object" ? Editor::LevelEditor::PickKind::Object : Editor::LevelEditor::PickKind::Sprite, i);
        } else if (op == "zoom") {
            line >> zoom; // 0 fit, 1-4 times
        } else if (op == "pick-panel") {
            int i = 0;
            line >> i;
            mapEditor.SetTool(1);
            mapEditor.SelectPanel(i);
        } else if (op == "link-world") {
            int w = 1;
            line >> w;
            mapEditor.LinkPickedPanelToWorld(static_cast<uint8_t>(w - 1));
        } else if (op == "expect-maps") {
            size_t n = 0;
            line >> n;
            const size_t have = pack ? pack->maps.size() : 0;
            scriptCheck(have == n, "the pack has " + std::to_string(n) + " maps (it has " + std::to_string(have) + ")");
        } else if (op == "brush") {
            std::string hex;
            line >> hex;
            mapEditor.SetBrush(static_cast<uint8_t>(std::strtoul(hex.c_str(), nullptr, 16)));
        } else if (op == "click" || op == "rclick") {
            ImVec2 at;
            if (mapEditor.SquareOnScreen(cell(), at)) {
                const int button = op == "click" ? 0 : 1;
                sio.AddMousePosEvent(at.x, at.y);
                sio.AddMouseButtonEvent(button, true);
                sio.AddMouseButtonEvent(button, false); // (the queue trickles: down this frame, up the next)
            }
            scriptWait = 2;
        } else if (op == "key") {
            std::string k;
            line >> k;
            const ImGuiKey key = k == "ctrl+z" ? ImGuiKey_Z : k == "ctrl+y" ? ImGuiKey_Y : ImGuiKey_Delete;
            const bool ctrl = k.rfind("ctrl+", 0) == 0;
            if (ctrl) sio.AddKeyEvent(ImGuiMod_Ctrl, true);
            sio.AddKeyEvent(key, true);
            sio.AddKeyEvent(key, false);
            if (ctrl) sio.AddKeyEvent(ImGuiMod_Ctrl, false);
            scriptWait = 2;
        } else if (op == "arrival") {
            scriptCheck(mapEditor.PickArrival(), "the picked panel is a link, its arrival being picked");
            scriptWait = 4;
        } else if (op == "expect-arrival") {
            // expect-arrival MAP SCREEN COLUMN ROW: a link of the pack's map MAP arrives there.
            size_t on = 0;
            line >> on;
            const Packs::MapCell c = cell();
            bool found = false;
            for (const Packs::MapPanel& p : pack && on < pack->maps.size() ? pack->maps[on].panels : std::vector<Packs::MapPanel>{}) {
                found = found || (p.content.kind == Packs::PanelContent::Kind::MapLink && p.content.arrive && p.content.to == c);
            }
            char what[96];
            std::snprintf(what, sizeof what, "a link on map %zu arrives at screen %u column %u row %u", on + 1, c.screen, c.column, c.row);
            scriptCheck(found, what);
            scriptCheck(mapEditor.Map() == static_cast<int>(on), "and the editor is back on map " + std::to_string(on + 1));
        } else if (op == "save") {
            SavePack();
        } else if (op == "play") {
            if (gameTab != kMapsTab && levelEditor.Level() >= 0) {
                PlayPackLevel(levelEditor.Level());
            } else if (gameTab != kMapsTab && smb3Editor.Level() >= 0) {
                PlayPackLevel(smb3Editor.Level());
            } else if (gameTab != kMapsTab && smb2Editor.Level() >= 0) {
                PlayPackLevel(smb2Editor.Level());
            } else if (const std::span<const Randomizer::LevelEntry> list =
                           gameTab != kMapsTab ? Randomizer::Levels(kGames[gameTab].index) : std::span<const Randomizer::LevelEntry>();
                       selected < static_cast<int>(list.size())) {
                Play(kGames[gameTab], list[static_cast<size_t>(selected)]); // a cartridge level
            } else {
                PlayMap(mapEditor.Map());
            }
        } else if (op == "run-game") {
            // N game frames now, whatever the clock says (a script's waits
            // are host frames), the picture updated after.
            int n = 0;
            line >> n;
            for (int f = 0; f < n && playing; ++f) GameFrame(false);
            machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
            picture.Upload(framebuffer.data());
        } else if (op == "expect-playing") {
            // The test start's game, under test, with the player in normal play.
            const bool on = playing && cart && cart->Testing() && playingRequest && playingGame &&
                            cart->ActiveGameX2() == playingRequest->gameX2 &&
                            Games::PlayerInNormalPlay(GameX2(*playingGame), machine.bus.Wram(), levelFrameRan);
            scriptCheck(on, "playing, in normal play: " + playingName);
        } else if (op == "shot") {
            line >> uiScriptShot;
        } else if (op == "expect-tile") {
            const Packs::MapCell c = cell();
            std::string hex;
            line >> hex;
            const unsigned want = static_cast<unsigned>(std::strtoul(hex.c_str(), nullptr, 16));
            const Packs::Map* m = mapEditor.EditedMap();
            char what[96];
            std::snprintf(what, sizeof what, "tile at screen %u column %u row %u is $%02X (it is $%02X)", c.screen, c.column,
                          c.row, want, m ? tileAt(*m, c) : 0u);
            scriptCheck(m && tileAt(*m, c) == want, what);
        } else if (op == "expect-panels") {
            size_t n = 0;
            line >> n;
            const Packs::Map* m = mapEditor.EditedMap();
            scriptCheck(m && m->panels.size() == n,
                        "the map has " + std::to_string(n) + " panels (it has " + std::to_string(m ? m->panels.size() : 0) + ")");
        } else if (op == "expect-dirty") {
            int d = 0;
            line >> d;
            scriptCheck(mapEditor.Dirty() == (d != 0), std::string("the pack is ") + (d ? "changed" : "saved"));
        } else if (op == "expect-saved") {
            std::string error;
            const std::optional<Packs::Pack> back = Packs::Load(packFolder, error);
            scriptCheck(back && pack && *back == *pack, "the folder loads back as the pack is" + (error.empty() ? "" : " (" + error + ")"));
        }
    };
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(host.Window()))) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !io.WantTextInput) {
                const SDL_Keycode key = event.key.key;
                if (key == SDLK_S && (event.key.mod & SDL_KMOD_CTRL) && !playing) SavePack();
                if (key == SDLK_F5 && !playing && gameTab != kMapsTab && levelEditor.Level() >= 0) {
                    PlayPackLevel(levelEditor.Level());
                } else if (key == SDLK_F5 && !playing && gameTab == kMapsTab && mapEditor.Map() >= 0) {
                    PlayMap(mapEditor.Map());
                } else if (key == SDLK_F5 && !playing && gameTab == kMapsTab) {
                    if (mapPanel >= 0) Play(kSmb3, Randomizer::Levels(kSmb3.index)[static_cast<size_t>(mapPanel)]);
                } else if (key == SDLK_F5 && !playing && pack && selected >= kPackLevelBase &&
                           selected - kPackLevelBase < static_cast<int>(pack->levels.size())) {
                    PlayPackLevel(selected - kPackLevelBase); // (an SMB3 pack level: no level editor)
                } else if (key == SDLK_F5 && !playing &&
                           selected < static_cast<int>(Randomizer::Levels(kGames[gameTab].index).size())) {
                    Play(kGames[gameTab], Randomizer::Levels(kGames[gameTab].index)[static_cast<size_t>(selected)]);
                } else if (key == SDLK_ESCAPE && playing) {
                    StopPlaying();
                } else if (key == SDLK_R && playing && playMap < 0) {
                    Retry();
                }
            }
        }

        // The game, at the SNES's own rate, only while playing.
        const Uint64 now = SDL_GetPerformanceCounter();
        const double delta = static_cast<double>(now - lastTick) / static_cast<double>(perfFrequency);
        lastTick = now;
        int framesRun = 0;
        if (playing && cart) {
            preview.Stop();
            accumulator += std::min(delta, 0.25);
            while (accumulator >= gameFramePeriodSec && framesRun < 4 && playing) {
                GameFrame(!io.WantTextInput);
                accumulator -= gameFramePeriodSec;
                ++framesRun;
            }
            if (framesRun == 4) accumulator = 0.0;
        } else if (preview.Playing()) {
            // The music preview, at the same rate.
            accumulator += std::min(delta, 0.25);
            for (int n = 0; accumulator >= gameFramePeriodSec && n < 4; ++n) {
                audio.PumpFrame(preview);
                accumulator -= gameFramePeriodSec;
            }
            if (accumulator >= gameFramePeriodSec) accumulator = 0.0;
        } else {
            accumulator = 0.0;
        }
        if (framesRun > 0) {
            machine.ppu.RenderFrame(framebuffer.data(), machine.bus, machine.hdma, machine.irq);
            picture.Upload(framebuffer.data());
        }

        // The selected level's canvas, rebuilt when the selection changes.
        if (!playing && cart && (gameTab << 16 | selected) != canvasKey) {
            canvasKey = gameTab << 16 | selected;
            map.reset();
            mapPanel = -1;
            mapEditor.Edit(nullptr, -1);
            levelEditor.Edit(nullptr, -1);
            smb3Editor.Edit(nullptr, -1);
            smb2Editor.Edit(nullptr, -1);
            campaignEditor.Edit(nullptr, Packs::Game::Smb1);
            if (gameTab != kMapsTab && selected == kCampaignSelect) {
                // The pack's campaign for this tab's game (a pack made if none).
                ShowCanvas(std::nullopt);
                if (!pack) {
                    pack = Packs::Pack{};
                    pack->id = std::filesystem::path(packFolder).filename().string();
                    pack->name = pack->id;
                }
                campaignEditor.Edit(&*pack, kGames[gameTab].index == kSmb2.index ? Packs::Game::Smb2u
                                            : kGames[gameTab].index == 1        ? Packs::Game::Smbll
                                                                                : Packs::Game::Smb1);
            } else if (gameTab != kMapsTab && selected >= kPackLevelBase && kGames[gameTab].index == kSmb2.index) {
                // An SMB2 pack level: the SMB2 level editor draws it.
                ShowCanvas(std::nullopt);
                if (pack) smb2Editor.Edit(&*pack, selected - kPackLevelBase);
            } else if (gameTab != kMapsTab && selected >= kPackLevelBase && kGames[gameTab].index == kSmb3.index) {
                // An SMB3 pack level: drawn as the game plays it, read-only.
                ShowCanvas(std::nullopt);
                if (pack) smb3Editor.Edit(&*pack, selected - kPackLevelBase);
            } else if (gameTab != kMapsTab && selected >= kPackLevelBase) {
                // A pack level: the level editor draws it.
                ShowCanvas(std::nullopt);
                if (pack) levelEditor.Edit(&*pack, selected - kPackLevelBase);
            } else if (gameTab == kMapsTab && selected >= kPackMapBase) {
                // A pack map: the map editor draws it.
                ShowCanvas(std::nullopt);
                if (pack) mapEditor.Edit(&*pack, selected - kPackMapBase);
            } else if (gameTab == kMapsTab) {
                std::optional<Editor::MapCanvas> built = BuildMap(selected);
                if (built) {
                    ShowCanvas(std::move(built->picture));
                    map = std::move(built);
                } else {
                    ShowCanvas(std::nullopt);
                }
            } else if (const std::span<const Randomizer::LevelEntry> list = Randomizer::Levels(kGames[gameTab].index);
                       selected < static_cast<int>(list.size())) {
                ShowCanvas(BuildCanvas(kGames[gameTab], list[static_cast<size_t>(selected)]));
            }
        }

        if (uiScript) ScriptStep();
        host.NewFrame();
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        constexpr float kListWidth = 360.0f;

        // The level list.
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(ImVec2(kListWidth, vp->WorkSize.y));
        ImGui::Begin("Levels", nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoTitleBar);
        if (!assetsReady) {
            ImGui::TextWrapped("The game's assets aren't imported yet (%s). Run the port once and import your "
                               "ROM, or start the editor with --rom <path>.",
                               assetsError.c_str());
        }
        ImGui::BeginDisabled(playing);
        if (ImGui::BeginTabBar("games")) {
            for (int g = 0; g < static_cast<int>(kGames.size()); ++g) {
                const ImGuiTabItemFlags pick = uiShotFrames == 0 && uiTab == kGames[g].spec ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(kGames[g].spec, nullptr, pick)) {
                    if (gameTab != g) selected = 0;
                    gameTab = g;
                    ImGui::EndTabItem();
                }
            }
            const bool pickMaps = (uiShotFrames == 0 && uiTab == "maps") || openOnMaps;
            openOnMaps = false;
            if (ImGui::BeginTabItem("maps", nullptr, pickMaps ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (gameTab != kMapsTab) selected = 0;
                gameTab = kMapsTab;
                if (openOnMap >= 0) {
                    selected = openOnMap;
                    openOnMap = -1;
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::TextDisabled("%s", gameTab == kMapsTab ? "Super Mario Bros. 3: the world maps" : kGames[gameTab].name);
        {
            // The pack: a folder of pack.json and content.bin (its maps in
            // the maps tab, its music in every tab).
            char folder[260];
            std::snprintf(folder, sizeof folder, "%s", packFolder.c_str());
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::InputText("##folder", folder, sizeof folder)) packFolder = folder;
            if (ImGui::Button("Open")) {
                std::string error;
                std::optional<Packs::Pack> opened = Packs::Load(packFolder, error);
                if (opened) {
                    mapEditor.Forget();
                    levelEditor.Forget();
                    smb3Editor.Forget();
                    smb2Editor.Forget();
                    campaignEditor.Forget();
                    pack = std::move(opened);
                    mapEditor.MarkSaved();
                    if (gameTab == kMapsTab) selected = pack->maps.empty() ? 0 : kPackMapBase;
                    canvasKey = -1;
                    packStatus = "Opened " + packFolder + ".";
                } else {
                    packStatus = "Not opened: " + error;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("New")) {
                mapEditor.Forget();
                levelEditor.Forget();
                smb3Editor.Forget();
                smb2Editor.Forget();
                campaignEditor.Forget();
                pack = Packs::Pack{};
                pack->id = std::filesystem::path(packFolder).filename().string();
                pack->name = pack->id;
                mapEditor.MarkSaved();
                if (gameTab == kMapsTab) selected = 0;
                canvasKey = -1;
                packStatus = "A new pack; Save writes it to the folder.";
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!pack);
            if (ImGui::Button(mapEditor.Dirty() ? "Save*" : "Save")) SavePack();
            ImGui::EndDisabled();
            if (pack && gameTab == kMapsTab) {
                // The pack's maps against the cartridge's worlds (Packs::MapMode).
                int mode = pack->mapMode == Packs::MapMode::Add ? 1 : 0;
                bool changed = ImGui::RadioButton("Replace the worlds", &mode, 0);
                ImGui::SameLine();
                changed = ImGui::RadioButton("Add to them", &mode, 1) || changed;
                if (changed) {
                    pack->mapMode = mode == 1 ? Packs::MapMode::Add : Packs::MapMode::Replace;
                    mapEditor.MarkDirty();
                }
                ImGui::TextDisabled(mode == 1 ? "Add: a new game is the cartridge's own; the maps are\nreached from it (the warp zone)."
                                              : "Replace: a new game starts on the first map.");
                bool hub = false;
                for (const Packs::Map& m : pack->maps) hub = hub || (!m.Node() && Packs::MapSlot(m) == 8);
                if (mode == 1 && !pack->maps.empty() && !hub) {
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                                       "No warp-zone hub: the whistle cannot reach the\npack's maps. Copy World 9 into the pack and give\nit pipes (links) to them.");
                }
            }
            if (!packStatus.empty()) ImGui::TextWrapped("%s", packStatus.c_str());
        }
        const std::span<const Randomizer::LevelEntry> levels =
            gameTab == kMapsTab ? std::span<const Randomizer::LevelEntry>() : Randomizer::Levels(kGames[gameTab].index);
        ImGui::BeginChild("list", ImVec2(0, musicOpen ? -400.0f - kMusicPaneHeight : -400.0f), ImGuiChildFlags_Borders);
        for (int world = 0; gameTab == kMapsTab && world < kMapWorlds; ++world) {
            const std::string label = world == 8 ? std::string("World 9 (the warp zone)") : "World " + std::to_string(world + 1);
            if (ImGui::Selectable(label.c_str(), selected == world)) selected = world;
        }
        if (gameTab == kMapsTab && pack) {
            ImGui::SeparatorText(("The pack's maps (" + pack->name + ")").c_str());
            for (size_t i = 0; i < pack->maps.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                const int key = kPackMapBase + static_cast<int>(i);
                const std::string label = pack->maps[i].Node() ? pack->maps[i].name + "  (node)" : pack->maps[i].name;
                if (ImGui::Selectable(label.c_str(), selected == key)) selected = key;
                ImGui::PopID();
            }
            if (pack->maps.empty()) ImGui::TextDisabled("None yet: copy a world into the pack to start one.");
        }
        for (size_t i = 0; i < levels.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::SmallButton("Play")) {
                selected = static_cast<int>(i);
                Play(kGames[gameTab], levels[i]);
            }
            ImGui::SameLine();
            const std::string label = LevelName(kGames[gameTab].index, levels[i]) + "  " + KindName(levels[i]);
            if (ImGui::Selectable(label.c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
            ImGui::PopID();
        }
        const bool smbTab = gameTab != kMapsTab && kGames[gameTab].index <= 1;
        const Packs::Game tabGame = smbTab && kGames[gameTab].index == 1 ? Packs::Game::Smbll : Packs::Game::Smb1;
        if (smbTab && pack) {
            ImGui::SeparatorText(("The pack's levels (" + pack->name + ")").c_str());
            bool any = false;
            for (size_t i = 0; i < pack->levels.size(); ++i) {
                if (pack->levels[i].game != tabGame) continue;
                any = true;
                ImGui::PushID(kPackLevelBase + static_cast<int>(i));
                const int key = kPackLevelBase + static_cast<int>(i);
                if (ImGui::Selectable(pack->levels[i].name.c_str(), selected == key)) selected = key;
                ImGui::PopID();
            }
            if (!any) ImGui::TextDisabled("None yet: copy a level into the pack to edit it.");
        }
        if (gameTab != kMapsTab && kGames[gameTab].index == kSmb3.index && pack) {
            // The pack's SMB3 levels (E1 step 5): played and drawn, each with
            // the panel it takes the place of; editing them is E7's.
            ImGui::SeparatorText(("The pack's levels (" + pack->name + ")").c_str());
            bool any = false;
            for (size_t i = 0; i < pack->levels.size(); ++i) {
                if (pack->levels[i].game != Packs::Game::Smb3) continue;
                any = true;
                const int key = kPackLevelBase + static_cast<int>(i);
                ImGui::PushID(key);
                if (ImGui::SmallButton("Play")) {
                    selected = key;
                    PlayPackLevel(static_cast<int>(i));
                }
                ImGui::SameLine();
                std::string label = pack->levels[i].name;
                for (const Packs::Slot& slot : pack->slots) {
                    if (slot.game != Packs::Game::Smb3 || slot.level != pack->levels[i].name) continue;
                    for (const Randomizer::LevelEntry& entry : levels) {
                        if (entry.id == slot.slot) label += "  (in place of " + LevelName(kSmb3.index, entry) + ")";
                    }
                }
                if (ImGui::Selectable(label.c_str(), selected == key)) selected = key;
                ImGui::PopID();
            }
            if (!any) ImGui::TextDisabled("None: SMB3's level editor is still to come (E7).");
        }
        const bool smb2Tab = gameTab != kMapsTab && kGames[gameTab].index == kSmb2.index;
        if (smb2Tab && pack) {
            ImGui::SeparatorText(("The pack's levels (" + pack->name + ")").c_str());
            bool any = false;
            for (size_t i = 0; i < pack->levels.size(); ++i) {
                if (pack->levels[i].game != Packs::Game::Smb2u) continue;
                any = true;
                const int key = kPackLevelBase + static_cast<int>(i);
                ImGui::PushID(key);
                if (ImGui::SmallButton("Play")) {
                    selected = key;
                    PlayPackLevel(static_cast<int>(i));
                }
                ImGui::SameLine();
                std::string label = pack->levels[i].name;
                for (const Packs::Slot& slot : pack->slots) {
                    if (slot.game == Packs::Game::Smb2u && slot.level == pack->levels[i].name && slot.slot < levels.size()) {
                        label += "  (in place of " + LevelName(kSmb2.index, levels[slot.slot]) + ")";
                    }
                }
                if (ImGui::Selectable(label.c_str(), selected == key)) selected = key;
                ImGui::PopID();
            }
            if (!any) ImGui::TextDisabled("None yet: copy a level into the pack to edit it.");
        }
        ImGui::EndChild();
        if (smb2Tab && pack && selected >= kPackLevelBase && selected - kPackLevelBase < static_cast<int>(pack->levels.size())) {
            // Where it plays (Pack::slots): a level ID, whose place it takes, or none.
            const Packs::Level& level = pack->levels[static_cast<size_t>(selected - kPackLevelBase)];
            std::string now = "(none: by itself)";
            for (const Packs::Slot& slot : pack->slots) {
                if (slot.game == Packs::Game::Smb2u && slot.level == level.name && slot.slot < levels.size()) {
                    now = "in place of " + LevelName(kSmb2.index, levels[slot.slot]);
                }
            }
            if (ImGui::BeginCombo("Plays", now.c_str())) {
                auto assign = [&](std::optional<uint16_t> slot) {
                    std::erase_if(pack->slots, [&](const Packs::Slot& s) {
                        return s.game == Packs::Game::Smb2u && (s.level == level.name || (slot && s.slot == *slot));
                    });
                    if (slot) pack->slots.push_back({Packs::Game::Smb2u, *slot, level.name});
                    mapEditor.MarkDirty();
                };
                if (ImGui::Selectable("(none: by itself)")) assign(std::nullopt);
                for (size_t i = 0; i < levels.size(); ++i) {
                    const std::string label = "in place of " + LevelName(kSmb2.index, levels[i]) + "  " + KindName(levels[i]);
                    if (ImGui::Selectable(label.c_str())) assign(static_cast<uint16_t>(i));
                }
                ImGui::EndCombo();
            }
        }
        if (smb2Tab && selected < static_cast<int>(levels.size())) {
            if (ImGui::Button("Copy this level into the pack")) CopySmb2Level(selected);
            ImGui::SameLine();
        }
        if (smb2Tab) {
            if (ImGui::Button("New level")) NewSmb2Level();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("1-1, as a level of its own (it plays as 4-1, which no code tests).");
            // The pack's worlds for SMB2 (E8 step 5).
            ImGui::SameLine();
            const Packs::Campaign* campaign = pack ? pack->FindCampaign(Packs::Game::Smb2u) : nullptr;
            ImGui::BeginDisabled(selected == kCampaignSelect);
            if (ImGui::Button("Campaign")) selected = kCampaignSelect;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", campaign ? (std::to_string(campaign->worlds.size()) + " worlds, " +
                                                  (campaign->mode == Packs::CampaignMode::Add ? "added" : "replacing"))
                                                     .c_str()
                                               : "none");
        }
        const bool smb3Tab = gameTab != kMapsTab && kGames[gameTab].index == kSmb3.index;
        if (smb3Tab && pack && selected >= kPackLevelBase && selected - kPackLevelBase < static_cast<int>(pack->levels.size())) {
            // Where it plays (Pack::slots): one of the cartridge's panels, whose
            // level it takes the place of, or none (by itself).
            const Packs::Level& level = pack->levels[static_cast<size_t>(selected - kPackLevelBase)];
            std::string now = "(none: by itself)";
            for (const Packs::Slot& slot : pack->slots) {
                if (slot.game != Packs::Game::Smb3 || slot.level != level.name) continue;
                for (const Randomizer::LevelEntry& entry : levels) {
                    if (entry.id == slot.slot) now = "in place of " + LevelName(kSmb3.index, entry);
                }
            }
            if (ImGui::BeginCombo("Plays", now.c_str())) {
                auto assign = [&](std::optional<uint16_t> slot) {
                    std::erase_if(pack->slots, [&](const Packs::Slot& s) {
                        return s.game == Packs::Game::Smb3 && (s.level == level.name || (slot && s.slot == *slot));
                    });
                    if (slot) pack->slots.push_back({Packs::Game::Smb3, *slot, level.name});
                    mapEditor.MarkDirty();
                };
                if (ImGui::Selectable("(none: by itself)")) assign(std::nullopt);
                for (const Randomizer::LevelEntry& entry : levels) {
                    const std::string label = "in place of " + LevelName(kSmb3.index, entry) + "  " + KindName(entry);
                    if (ImGui::Selectable(label.c_str())) assign(entry.id);
                }
                ImGui::EndCombo();
            }
        }
        if (smb3Tab && selected < static_cast<int>(levels.size())) {
            if (ImGui::Button("Copy this level into the pack")) CopySmb3Level(levels[static_cast<size_t>(selected)]);
            ImGui::SameLine();
        }
        if (smb3Tab) {
            if (ImGui::Button("New level")) NewSmb3Level();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("1-1's ground, its end and the end card, and nothing else.");
        }
        if (smbTab && pack && selected >= kPackLevelBase && selected - kPackLevelBase < static_cast<int>(pack->levels.size())) {
            // Where it plays in the pack's game (Pack::slots): one of the
            // cartridge's levels, whose place it takes, or none (played only
            // by itself, from the editor or --play level:NAME).
            const Packs::Level& level = pack->levels[static_cast<size_t>(selected - kPackLevelBase)];
            auto slotOf = [&](const Randomizer::LevelEntry& entry) -> std::optional<uint16_t> {
                const std::optional<uint8_t> index = Packs::SmbLevelIndexOfShown(machine.bus, tabGame, entry.world, entry.level);
                if (!index) return std::nullopt;
                return Packs::SmbSlot(entry.world, *index);
            };
            std::string now = "(none: by itself)";
            for (const Packs::Slot& slot : pack->slots) {
                if (slot.game != tabGame || slot.level != level.name) continue;
                for (const Randomizer::LevelEntry& entry : levels) {
                    if (slotOf(entry) == slot.slot) now = "in place of " + LevelName(kGames[gameTab].index, entry);
                }
            }
            if (ImGui::BeginCombo("Plays", now.c_str())) {
                auto assign = [&](std::optional<uint16_t> slot) {
                    std::erase_if(pack->slots, [&](const Packs::Slot& s) {
                        return s.game == tabGame && (s.level == level.name || (slot && s.slot == *slot));
                    });
                    if (slot) pack->slots.push_back({tabGame, *slot, level.name});
                    mapEditor.MarkDirty();
                };
                if (ImGui::Selectable("(none: by itself)")) assign(std::nullopt);
                for (const Randomizer::LevelEntry& entry : levels) {
                    const std::string label = "in place of " + LevelName(kGames[gameTab].index, entry);
                    if (ImGui::Selectable(label.c_str())) assign(slotOf(entry));
                }
                ImGui::EndCombo();
            }
        }
        if (smbTab && selected < static_cast<int>(levels.size())) {
            // A cartridge level into the pack, to edit: the areas it reaches
            // in its world, each once (Packs::SmbVanillaLevelReached).
            if (ImGui::Button("Copy this level into the pack")) {
                if (!pack) {
                    pack = Packs::Pack{};
                    pack->id = std::filesystem::path(packFolder).filename().string();
                    pack->name = pack->id;
                }
                const Randomizer::LevelEntry& entry = levels[static_cast<size_t>(selected)];
                const std::optional<uint8_t> index = Packs::SmbLevelIndexOfShown(machine.bus, tabGame, entry.world, entry.level);
                std::string name = LevelName(kGames[gameTab].index, entry);
                for (int n = 2; pack->Find(name); ++n) name = LevelName(kGames[gameTab].index, entry) + " (" + std::to_string(n) + ")";
                std::optional<Packs::Level> copy =
                    index ? Packs::SmbVanillaLevelReached(machine.bus, tabGame, entry.world, *index, name) : std::nullopt;
                if (copy) {
                    pack->levels.push_back(std::move(*copy));
                    selected = kPackLevelBase + static_cast<int>(pack->levels.size()) - 1;
                    mapEditor.MarkDirty();
                    packStatus = "Copied; not saved yet.";
                } else {
                    packStatus = "That level could not be copied.";
                }
            }
        }
        if (smbTab) {
            if (selected < static_cast<int>(levels.size())) ImGui::SameLine();
            if (ImGui::Button("New level")) NewPackLevel(tabGame);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("1-1's ground, scenery, flagpole and castle, and nothing else.");
            // The pack's worlds for this game (E5 step 3).
            ImGui::SameLine();
            const Packs::Campaign* campaign = pack ? pack->FindCampaign(tabGame) : nullptr;
            ImGui::BeginDisabled(selected == kCampaignSelect);
            if (ImGui::Button("Campaign")) selected = kCampaignSelect;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", campaign ? (std::to_string(campaign->worlds.size()) + " worlds, " +
                                                  (campaign->mode == Packs::CampaignMode::Add ? "added" : "replacing"))
                                                     .c_str()
                                               : "none");
        }
        if (gameTab == kMapsTab && selected < kPackMapBase) {
            // A world into the pack, as the start of a map of one's own (World
            // 9's: the pack's warp-zone hub, which the whistle brings).
            if (ImGui::Button(selected == 8 ? "Copy into the pack as its warp-zone hub" : "Copy this world into the pack")) {
                if (!pack) {
                    pack = Packs::Pack{};
                    pack->id = std::filesystem::path(packFolder).filename().string();
                    pack->name = pack->id;
                }
                std::string name = "World " + std::to_string(selected + 1);
                for (int n = 2; pack->FindMap(name); ++n) name = "World " + std::to_string(selected + 1) + " (" + std::to_string(n) + ")";
                if (std::optional<Packs::Map> copy = Packs::Smb3VanillaMap(machine.bus, static_cast<uint8_t>(selected), name)) {
                    mapEditor.Forget();
                    pack->maps.push_back(std::move(*copy));
                    selected = kPackMapBase + static_cast<int>(pack->maps.size()) - 1;
                    packStatus = "Copied; not saved yet.";
                }
            }
            // Or the world itself, as it is: a node of the campaign.
            ImGui::BeginDisabled(selected >= 8);
            if (ImGui::Button("Add it as a node")) {
                if (!pack) {
                    pack = Packs::Pack{};
                    pack->id = std::filesystem::path(packFolder).filename().string();
                    pack->name = pack->id;
                }
                std::string name = "World " + std::to_string(selected + 1) + " (the cartridge's)";
                for (int n = 2; pack->FindMap(name); ++n) name = "World " + std::to_string(selected + 1) + " (the cartridge's, " + std::to_string(n) + ")";
                if (std::optional<Packs::Map> node = Packs::Smb3VanillaMap(machine.bus, static_cast<uint8_t>(selected), name)) {
                    node->cartridgeWorld = static_cast<int8_t>(selected);
                    mapEditor.Forget();
                    pack->maps.push_back(std::move(*node));
                    selected = kPackMapBase + static_cast<int>(pack->maps.size()) - 1;
                    packStatus = "Added as a node; not saved yet.";
                }
            }
            ImGui::EndDisabled();
        } else if (gameTab == kMapsTab && pack && selected - kPackMapBase < static_cast<int>(pack->maps.size())) {
            const size_t i = static_cast<size_t>(selected - kPackMapBase);
            // The campaign order: the throne room leads to the next map.
            ImGui::BeginDisabled(i == 0);
            if (ImGui::Button("Up")) {
                mapEditor.Forget();
                std::swap(pack->maps[i], pack->maps[i - 1]);
                --selected;
                canvasKey = -1;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 >= pack->maps.size());
            if (ImGui::Button("Down")) {
                mapEditor.Forget();
                std::swap(pack->maps[i], pack->maps[i + 1]);
                ++selected;
                canvasKey = -1;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Remove")) {
                mapEditor.Forget();
                const std::string name = pack->maps[i].name;
                pack->maps.erase(pack->maps.begin() + static_cast<ptrdiff_t>(i));
                // Links to it go back to the cartridge's 1-1.
                for (Packs::Map& other : pack->maps) {
                    for (Packs::MapPanel& p : other.panels) {
                        if (p.content.kind == Packs::PanelContent::Kind::MapLink && p.content.level == name) p.content = {};
                    }
                }
                selected = 0;
                canvasKey = -1;
                packStatus = "Removed; not saved yet.";
            }
            ImGui::TextDisabled("Up/Down: the campaign order (a throne room, or\nBowser, leads to the next map).");
        }
        // The selected level's music, in a pane of its own under the list.
        musicOpen = gameTab != kMapsTab && selected < static_cast<int>(levels.size()) &&
                    ImGui::CollapsingHeader("Music (the pack's)", pack ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        if (musicOpen) {
            ImGui::BeginChild("music", ImVec2(0, kMusicPaneHeight), ImGuiChildFlags_Borders);
            DrawLevelMusic(kGames[gameTab], levels[static_cast<size_t>(selected)], gameTab << 16 | selected);
            ImGui::EndChild();
        }
        // And its reskin (E6): the remap view, in a window of its own.
        if (gameTab != kMapsTab && selected < static_cast<int>(levels.size()) && !playing &&
            ImGui::Button("ExGFX")) {
            OpenReskin(kGames[gameTab], levels[static_cast<size_t>(selected)]);
        }
        ImGui::EndDisabled();

        // The test toggles: who plays, his power-up and the star go into the
        // next start (R takes them too); invincibility acts at once.
        ImGui::SeparatorText("Test toggles");
        {
            static const char* const kCharacters[] = {"Mario", "Luigi", "Toad", "Peach"};
            const bool smb2 = (playing && playingGame ? playingGame->index : gameTab == kMapsTab ? kSmb3.index : kGames[gameTab].index) == 2;
            ImGui::Combo("Character", &toggles.character, kCharacters, smb2 ? 4 : 2);
            const std::vector<const char*> powerUps =
                PowerUpNames(playing && playingGame ? *playingGame : gameTab == kMapsTab ? kSmb3 : kGames[gameTab]);
            toggles.powerUp = std::min(toggles.powerUp, static_cast<int>(powerUps.size()) - 1);
            ImGui::Combo("Power-up", &toggles.powerUp, powerUps.data(), static_cast<int>(powerUps.size()));
            ImGui::Checkbox("Star from the start", &toggles.star);
            ImGui::Checkbox("Invincible", &toggles.invincible);
            ImGui::TextDisabled("Pits still kill. Lives never run out: a\ndeath starts the level again.");
        }

        ImGui::SeparatorText("Tests");
        ImGui::BeginChild("results", ImVec2(0, -84.0f), ImGuiChildFlags_Borders);
        for (const TestLine& line : results) {
            ImGui::Text("%s: %s after %.1f s", line.level.c_str(), ResultName(line.result), line.seconds);
        }
        if (!results.empty() && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        if (!marks.empty() && !playing) {
            if (ImGui::SmallButton("Clear the marks")) marks.clear();
            ImGui::SameLine();
            ImGui::TextDisabled("(the canvas's; an edit clears its level's)");
        }
        if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
        ImGui::TextDisabled(playing && playMap >= 0 ? "Esc: back to editing"
                            : playing           ? "Esc: back to editing   R: start again (with the toggles)"
                            : gameTab == kMapsTab && mapEditor.Map() >= 0 ? "F5: play this map"
                            : gameTab == kMapsTab ? "F5: play the panel picked on the map"
                                                  : "F5: play the selected level");
        ImGui::End();

        // The viewport: the game while playing, otherwise what will be the
        // level canvas (E1 step 3).
        const ImVec2 viewPos(vp->WorkPos.x + kListWidth, vp->WorkPos.y);
        const bool editingMap = !playing && gameTab == kMapsTab && mapEditor.Map() >= 0;
        const bool editingLevel = !playing && gameTab != kMapsTab && levelEditor.Level() >= 0;
        const bool editingSmb3 = !playing && gameTab != kMapsTab && smb3Editor.Level() >= 0;
        const bool editingSmb2 = !playing && gameTab != kMapsTab && smb2Editor.Level() >= 0;
        const bool editingCampaign = !playing && gameTab != kMapsTab && campaignEditor.Editing();
        constexpr float kInspectorWidth = 420.0f;
        const ImVec2 viewSize(vp->WorkSize.x - kListWidth -
                                  (editingMap || editingLevel || editingSmb3 || editingSmb2 || editingCampaign ? kInspectorWidth : 0.0f),
                              vp->WorkSize.y);
        if (editingCampaign) {
            campaignEditor.HandleKeys();
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - kInspectorWidth, vp->WorkPos.y));
            ImGui::SetNextWindowSize(ImVec2(kInspectorWidth, vp->WorkSize.y));
            ImGui::Begin("Campaign inspector", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar);
            campaignEditor.DrawInspector();
            ImGui::End();
        }
        if (editingSmb3) {
            smb3Editor.HandleKeys();
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - kInspectorWidth, vp->WorkPos.y));
            ImGui::SetNextWindowSize(ImVec2(kInspectorWidth, vp->WorkSize.y));
            ImGui::Begin("SMB3 level inspector", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar);
            smb3Editor.DrawInspector();
            ImGui::End();
        }
        if (editingSmb2) {
            smb2Editor.HandleKeys();
            musicHost.pack = pack ? &*pack : nullptr;
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - kInspectorWidth, vp->WorkPos.y));
            ImGui::SetNextWindowSize(ImVec2(kInspectorWidth, vp->WorkSize.y));
            ImGui::Begin("SMB2 level inspector", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar);
            smb2Editor.DrawInspector();
            ImGui::End();
        }
        if (editingLevel) {
            levelEditor.HandleKeys();
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - kInspectorWidth, vp->WorkPos.y));
            ImGui::SetNextWindowSize(ImVec2(kInspectorWidth, vp->WorkSize.y));
            ImGui::Begin("Level inspector", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar);
            levelEditor.DrawInspector();
            ImGui::End();
        }
        if (editingMap) {
            mapEditor.HandleKeys();
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - kInspectorWidth, vp->WorkPos.y));
            ImGui::SetNextWindowSize(ImVec2(kInspectorWidth, vp->WorkSize.y));
            ImGui::Begin("Inspector", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar);
            mapEditor.DrawInspector();
            ImGui::End();
        }
        if (playing) {
            ImVec2 topLeft, bottomRight;
            Platform::PictureRect(viewPos, viewSize, 0, true, topLeft, bottomRight);
            ImGui::GetBackgroundDrawList()->AddImage(picture.Id(), topLeft, bottomRight);
        } else {
            // The canvas: screens side by side, scrolled sideways (the wheel,
            // the bar or a drag with the middle button), zoomed by whole steps.
            ImGui::SetNextWindowPos(viewPos);
            ImGui::SetNextWindowSize(viewSize);
            ImGui::Begin("Canvas", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBringToFrontOnFocus);
            static const char* const kZooms[] = {"Fit", "1x", "2x", "3x", "4x"};
            if (!editingCampaign) {
                ImGui::SetNextItemWidth(90.0f);
                ImGui::Combo("Zoom", &zoom, kZooms, 5);
                ImGui::SameLine();
            }
            if (gameTab == kMapsTab) {
                // Where the map's screens meet, over either map canvas.
                ImGui::Checkbox("Screen edges", &screenEdges);
                mapEditor.SetScreenEdges(screenEdges);
                ImGui::SameLine();
            }
            if (editingMap) {
                if (ImGui::SmallButton("Play this map (F5)")) PlayMap(mapEditor.Map());
                ImGui::SameLine();
                ImGui::TextDisabled("Ctrl+Z / Ctrl+Y: undo / redo   Ctrl+S: save the pack");
                mapEditor.DrawCanvas(zoom);
            } else if (editingCampaign) {
                ImGui::TextDisabled("Ctrl+Z / Ctrl+Y: undo / redo   Ctrl+S: save the pack");
                campaignEditor.DrawOverview();
            } else if (editingSmb3) {
                if (ImGui::SmallButton("Play this level (F5)")) PlayPackLevel(smb3Editor.Level());
                ImGui::SameLine();
                const std::string spec = "level:" + pack->levels[static_cast<size_t>(smb3Editor.Level())].name;
                if (ImGui::SmallButton("Open in the port")) OpenInPort(spec, true);
                PortTooltip(spec, true);
                ImGui::SameLine();
                if (ImGui::SmallButton("ExGFX")) OpenPackReskin(smb3Editor.Level());
                ImGui::SameLine();
                ImGui::TextDisabled("Ctrl+Z / Ctrl+Y: undo / redo   Delete: remove   Ctrl+S: save the pack   right-click: play from there");
                smb3Editor.DrawCanvas(zoom);
            } else if (editingSmb2) {
                if (ImGui::SmallButton("Play this level (F5)")) PlayPackLevel(smb2Editor.Level());
                ImGui::SameLine();
                const std::string spec = "level:" + pack->levels[static_cast<size_t>(smb2Editor.Level())].name;
                if (ImGui::SmallButton("Open in the port")) OpenInPort(spec, true);
                PortTooltip(spec, true);
                ImGui::SameLine();
                if (ImGui::SmallButton("ExGFX")) OpenPackReskin(smb2Editor.Level());
                ImGui::SameLine();
                ImGui::TextDisabled("Ctrl+Z / Ctrl+Y: undo / redo   Delete: remove   Ctrl+S: save the pack");
                smb2Editor.DrawCanvas(zoom);
            } else if (editingLevel) {
                if (ImGui::SmallButton("Play this level (F5)")) PlayPackLevel(levelEditor.Level());
                ImGui::SameLine();
                const std::string spec = "level:" + pack->levels[static_cast<size_t>(levelEditor.Level())].name;
                if (ImGui::SmallButton("Open in the port")) OpenInPort(spec, true);
                PortTooltip(spec, true);
                ImGui::SameLine();
                if (ImGui::SmallButton("ExGFX")) OpenPackReskin(levelEditor.Level());
                ImGui::SameLine();
                ImGui::TextDisabled("Ctrl+Z / Ctrl+Y: undo / redo   Delete: remove   Ctrl+S: save the pack   right-click: play from there");
                levelEditor.DrawCanvas(zoom);
            } else if (canvas && map) {
                ImGui::TextDisabled("%d screen%s   click a panel to pick it, double-click to play it", canvas->screens,
                                    canvas->screens == 1 ? "" : "s");
            } else if (canvas) {
                // A cartridge level, or an SMB3 pack level.
                const bool packLevel = pack && selected >= kPackLevelBase && selected - kPackLevelBase < static_cast<int>(pack->levels.size());
                const std::string spec = packLevel ? "level:" + pack->levels[static_cast<size_t>(selected - kPackLevelBase)].name
                                         : selected < static_cast<int>(levels.size())
                                             ? PlaySpecFor(kGames[gameTab], levels[static_cast<size_t>(selected)])
                                             : std::string();
                if (!spec.empty()) {
                    if (ImGui::SmallButton("Open in the port")) OpenInPort(spec, packLevel);
                    PortTooltip(spec, packLevel);
                    ImGui::SameLine();
                }
                const int screens = canvas->vertical ? canvas->height / Editor::LevelCanvas::kVerticalScreenHeight : canvas->screens;
                ImGui::TextDisabled("%d screens%s   F5: play it%s", screens, canvas->vertical ? " (vertical)" : "",
                                    kGames[gameTab].index == kSmb2.index ? "" : "   right-click: play from there");
            } else {
                ImGui::TextDisabled("%s", canvasNote.c_str());
            }
            if (canvas && !editingMap) {
                const float available = ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize - 4.0f;
                const float scale = zoom == 0 ? std::max(1.0f, std::floor(available / static_cast<float>(canvas->height)))
                                              : static_cast<float>(zoom);
                ImGui::BeginChild("scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
                if (ImGui::IsWindowHovered()) {
                    // Along the level: across, or down a vertical SMB3 level.
                    const float wheel = io.MouseWheel + io.MouseWheelH;
                    if (canvas->vertical) {
                        if (wheel != 0.0f) ImGui::SetScrollY(ImGui::GetScrollY() - wheel * 64.0f * scale);
                        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
                    } else {
                        if (wheel != 0.0f) ImGui::SetScrollX(ImGui::GetScrollX() - wheel * 64.0f * scale);
                        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
                    }
                }
                const ImVec2 size(Editor::LevelCanvas::kScreenWidth * scale, static_cast<float>(canvas->height) * scale);
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                for (size_t s = 0; s < canvasScreens.size(); ++s) {
                    if (s > 0) ImGui::SameLine(0.0f, 0.0f);
                    ImGui::Image(static_cast<ImTextureID>(canvasScreens[s]), size);
                }
                if (!map && gameTab != kMapsTab) {
                    // A level's canvas (E1 step 4): its tests' marks, and a
                    // right-click to play it from there.
                    const bool packLevel = pack && selected >= kPackLevelBase && selected - kPackLevelBase < static_cast<int>(pack->levels.size());
                    const std::string key = packLevel ? PackLevelKey(selected - kPackLevelBase)
                                            : selected < static_cast<int>(levels.size())
                                                ? PlaySpecFor(kGames[gameTab], levels[static_cast<size_t>(selected)])
                                                : std::string();
                    if (const auto it = marks.find(key); it != marks.end()) {
                        Editor::DrawTestMarks(ImGui::GetWindowDrawList(), origin, scale, it->second, canvasArea);
                    }
                    if (!key.empty() && kGames[gameTab].index != kSmb2.index && ImGui::IsWindowHovered() &&
                        ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                        playFromX = std::max(0, static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale)));
                        const int y = std::clamp(static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale)), 0, canvas->height - 1);
                        playFromY = (y / 16 + 1) * 16;
                        ImGui::OpenPopup("playfrom");
                    }
                    if (ImGui::BeginPopup("playfrom")) {
                        const int x = SnapStartX(packLevel ? std::vector<int>() : canvasStartScreens, playFromX);
                        const int screen = canvas->ScreenAt(x, playFromY - 1);
                        const std::string label = x == playFromX ? "Play from here (screen " + std::to_string(screen) + ")"
                                                                 : "Play from screen " + std::to_string(screen) + " (the nearest a start can use)";
                        if (ImGui::MenuItem(label.c_str())) {
                            if (packLevel) {
                                PlayPackLevel(selected - kPackLevelBase, Spot{{x, playFromY}});
                            } else {
                                Play(kGames[gameTab], levels[static_cast<size_t>(selected)], Spot{{x, playFromY}});
                            }
                        }
                        ImGui::EndPopup();
                    }
                }
                if (map) {
                    // The map's marks, at map pixels (x, y): the catalogue's
                    // panels in this world, the start and the map sprites.
                    ImDrawList* draw = ImGui::GetWindowDrawList();
                    if (screenEdges) Editor::DrawScreenEdges(draw, origin, scale, canvas->screens, canvas->height);
                    auto at = [&](int x, int y) {
                        return ImVec2(origin.x + static_cast<float>(x) * scale,
                                      origin.y + static_cast<float>(y - Editor::MapCanvas::kTopY) * scale);
                    };
                    const ImVec2 mouse = io.MousePos;
                    const int mouseX = static_cast<int>(std::floor((mouse.x - origin.x) / scale));
                    const int mouseY = static_cast<int>(std::floor((mouse.y - origin.y) / scale)) + Editor::MapCanvas::kTopY;
                    const bool inside = ImGui::IsWindowHovered() && mouseX >= 0 && mouseX < canvas->Width() &&
                                        mouseY >= Editor::MapCanvas::kTopY &&
                                        mouseY < Editor::MapCanvas::kTopY + canvas->height;
                    const std::span<const Randomizer::LevelEntry> panels = Randomizer::Levels(kSmb3.index);
                    int hovered = -1;
                    for (size_t i = 0; i < panels.size(); ++i) {
                        const Randomizer::LevelEntry& panel = panels[i];
                        if ((panel.id >> 12) != map->world) continue;
                        const int x = (panel.id & 0xFF) * 16, y = ((panel.id >> 8) & 0x0F) * 16;
                        const bool picked = mapPanel == static_cast<int>(i);
                        draw->AddRect(at(x, y), at(x + 16, y + 16), picked ? IM_COL32(255, 230, 0, 255) : IM_COL32(255, 255, 255, 160),
                                      0.0f, 0, picked ? 3.0f : 1.0f);
                        if (inside && mouseX >= x && mouseX < x + 16 && mouseY >= y && mouseY < y + 16) hovered = static_cast<int>(i);
                    }
                    if (map->hasStart) {
                        draw->AddCircle(at(map->startX + 8, map->startY + 8), 9.0f * scale, IM_COL32(80, 255, 80, 255), 0, 2.0f);
                    }
                    for (const Editor::MapSprite& sprite : map->sprites) {
                        draw->AddRect(at(sprite.x, sprite.y), at(sprite.x + 16, sprite.y + 16), IM_COL32(255, 80, 80, 255), 0.0f, 0, 2.0f);
                        char label[24];
                        const char* name = MapSpriteName(sprite.id);
                        if (!name) std::snprintf(label, sizeof label, "$%02X", sprite.id);
                        draw->AddText(at(sprite.x, sprite.y + 16), IM_COL32(255, 120, 120, 255), name ? name : label);
                    }
                    if (hovered >= 0) {
                        const Randomizer::LevelEntry& panel = panels[static_cast<size_t>(hovered)];
                        ImGui::SetTooltip("%s  %s", LevelName(kSmb3.index, panel).c_str(), KindName(panel));
                        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) mapPanel = hovered;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) Play(kSmb3, panel);
                    } else if (inside && map->hasStart && (mouseX - map->startX) / 16 == 0 && mouseX >= map->startX &&
                               mouseY >= map->startY && mouseY < map->startY + 16) {
                        ImGui::SetTooltip("Start");
                    }
                }
                ImGui::EndChild();
            }
            ImGui::End();
        }

        // The remap view (E6), while it is open; closed with its pack.
        if (reskinEditor.IsOpen()) {
            bool open = pack.has_value();
            if (open) reskinEditor.Draw(&open);
            if (!open) {
                reskinEditor.Close();
                reskinSpec.clear();
                reskinDraft.reset();
                canvasKey = -1;
            }
        }

        ImGui::Render();
        if (uiScript) {
            // --ui-script: a shot when asked, and the tally at the end.
            ++uiShotFrames;
            if (!uiScriptShot.empty()) {
                int w = 0, h = 0;
                const std::vector<uint32_t> pixels = host.Capture(w, h);
                Editor::LevelCanvas shot;
                const int screens = (w + Editor::LevelCanvas::kScreenWidth - 1) / Editor::LevelCanvas::kScreenWidth;
                shot.screens = screens;
                shot.height = h;
                shot.rgba.assign(static_cast<size_t>(screens) * Editor::LevelCanvas::kScreenWidth * static_cast<size_t>(h), 0);
                for (int y = 0; y < h; ++y) {
                    std::copy_n(pixels.begin() + static_cast<ptrdiff_t>(y) * w, w,
                                shot.rgba.begin() + static_cast<ptrdiff_t>(y) * screens * Editor::LevelCanvas::kScreenWidth);
                }
                if (w > 0) WriteBmp(uiScriptShot, shot);
                uiScriptShot.clear();
            }
            if (scriptAt >= scriptLines.size() && scriptWait == 0 && uiShotFrames > 5) {
                std::printf("\nUI SCRIPT: %s (%d of %d checks)\n", scriptFailures ? "FAIL" : "PASS", scriptChecks - scriptFailures,
                            scriptChecks);
                running = false;
            }
        } else if (uiShotFile) {
            // --ui-shot: the tab's entry picked once the tab is up, a few
            // frames for the canvas and the layout, then the picture.
            if (uiShotFrames == 1 && uiSelect >= 0) selected = uiSelect;
            if (++uiShotFrames == 6) {
                int w = 0, h = 0;
                const std::vector<uint32_t> pixels = host.Capture(w, h);
                Editor::LevelCanvas shot;
                shot.screens = 1;
                shot.height = h;
                shot.rgba = pixels;
                // (a canvas is 256 wide a screen; the window is not)
                if (w > 0) {
                    std::vector<uint32_t> fitted;
                    const int screens = (w + Editor::LevelCanvas::kScreenWidth - 1) / Editor::LevelCanvas::kScreenWidth;
                    fitted.assign(static_cast<size_t>(screens) * Editor::LevelCanvas::kScreenWidth * static_cast<size_t>(h), 0);
                    for (int y = 0; y < h; ++y) {
                        std::copy_n(pixels.begin() + static_cast<ptrdiff_t>(y) * w, w,
                                    fitted.begin() + static_cast<ptrdiff_t>(y) * screens * Editor::LevelCanvas::kScreenWidth);
                    }
                    shot.screens = screens;
                    shot.rgba = std::move(fitted);
                    WriteBmp(uiShotFile, shot);
                }
                std::printf("--ui-shot %s: %dx%d%s\n", uiShotFile, w, h, w > 0 ? "" : " (no framebuffer)");
                running = false;
            }
        } else {
            host.Present();
        }
        // Without a game frame due, rest a display frame's worth.
        if (framesRun == 0 && !playing) SDL_DelayNS(16'000'000);
    }

    ShowCanvas(std::nullopt);
    picture.Destroy();
    audio.Close();
    host.Close();
    return uiScript && scriptFailures > 0 ? 1 : 0;
}
