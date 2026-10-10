// PackCheck: the content packs' check (docs/EDITOR_PLAN.md, E0).
//
//   PackCheck                        --io, --maps, --layout, --library,
//                                    --save-sets and --content-ids
//   PackCheck --io                   the pack format: a pack saved and loaded
//                                    back is equal; damaged files are refused
//   PackCheck --maps                 SMB3's maps: all nine worlds read off the
//                                    cartridge (Smb3VanillaMap) and back
//                                    through a pack unchanged, and each laid
//                                    into its slot's tables elsewhere
//                                    (Packs/MapOverlay.h) reading the same
//   PackCheck --layout               the free-bank layout's rules
//   PackCheck --library              the Packs folder: scan, import, slots
//   PackCheck --save-sets            Custom mode's save set per pack
//                                    (Games::SMAS::SaveData)
//   PackCheck --content-ids [SMB3PACK]
//                                    a pack level in no slot, started by its
//                                    content ID (ForeignStart::packLevel) in
//                                    SMB1 and The Lost Levels; with SMB3PACK
//                                    (a pack of SMB3 levels), in SMB3 too
//   PackCheck --test-start [PACK]    the app's --play (Cartridge::
//   PackCheck --music FILE.spc        a pack's music in SMB2 (E4 step 4c), A/B
//                                    StartTestLevel) in all four games; with
//                                    PACK, SMB1's level from a pack
//   PackCheck --exgfx                importing ExGFX (E6 step 3): LC_LZ2, raw and
//                                    LZ2 files, palettes, tiles (no cartridge)
//   PackCheck --make-vanilla DIR     a pack of SMB1's and The Lost Levels'
//                                    own levels, every slot, read off the
//                                    cartridge (Packs/Vanilla.h), saved at DIR
//   PackCheck --make-vanilla DIR --tamper
//                                    the same with every area's first header
//                                    byte changed (its timer and entrance):
//                                    the A/B's positive control, which must
//                                    play differently
//
// A pack of the cartridge's own levels is how a pack is proved to play
// exactly as the cartridge: Tools/Smb1PlayerProbe/relocation_ab.py --pack DIR
// runs every whole-state probe run with and without it. Run from the repo
// root (Assets/ resolves relative to it); exit 1 on a failure.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Core/SpcSongProvider.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Packs/ExGfx.h"
#include "Packs/ReskinDraft.h"
#include "Packs/Layout.h"
#include "Packs/Library.h"
#include "Packs/MapOverlay.h"
#include "Packs/MapProgress.h"
#include "Packs/Pack.h"
#include "Packs/PlaySpec.h"
#include "Packs/Runtime.h"
#include "Packs/SmbArea.h"
#include "Packs/Vanilla.h"
#include "Randomizer/Catalog.h"

namespace {

int failures = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

std::vector<uint8_t> Pattern(size_t n, uint8_t seed) {
    std::vector<uint8_t> v(n);
    uint32_t x = 0x9E3779B9u * (seed + 1u);
    for (uint8_t& b : v) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        b = static_cast<uint8_t>(x);
    }
    return v;
}

Packs::Pack SamplePack() {
    Packs::Pack p;
    p.id = "packcheck-sample";
    p.name = "Sample \"quoted\" pack";
    p.author = "PackCheck";
    p.credits = "ExGFX by nobody\nMusic by nobody";
    Packs::Level a;
    a.name = "Grassy Start";
    a.game = Packs::Game::Smb1;
    a.smbAreas.push_back({0x25, Pattern(41, 1), Pattern(9, 2)});
    // Each area fits a bank (32 KB), as a real one must; together they pass
    // the 64 KB a 16-bit length would hold.
    a.smbAreas.push_back({0x42, Pattern(0x7F00, 3), Pattern(3, 4)});
    a.smbAreas.push_back({0x43, Pattern(0x7F00, 10), Pattern(5, 11)});
    Packs::Level b;
    b.name = "Castle";
    b.game = Packs::Game::Smb3;
    b.smb3Tileset = 2;
    b.smb3Areas.push_back({Pattern(0x7E00, 5), Pattern(7, 6), 1, 0x259789});
    b.smb3Areas.push_back({Pattern(13, 7), Pattern(4, 8), 0, 0});
    // An SMB2 level (E8): two sublevels, one with a tail to its enemy
    // window, its rows, a world and no identity (a new level).
    Packs::Level c;
    c.name = "Desert Run";
    c.game = Packs::Game::Smb2u;
    c.smb2World = 2;
    c.smb2Areas.push_back({Pattern(40, 50), Pattern(7, 51), Pattern(9, 52), {}});
    c.smb2Areas.push_back({Pattern(30, 53), Pattern(5, 54), {}, {}});
    c.smb2Rows[0].song = 3;
    c.smb2Rows[1].graphicsHi = {1, 2, 3};
    c.smb2Rows[9].layer2Lo = 0x44;
    p.levels = {a, b, c};
    p.slots = {{Packs::Game::Smb1, Packs::SmbSlot(0, 0), "Grassy Start"}, {Packs::Game::Smb3, 0x0204, "Castle"},
               {Packs::Game::Smb2u, 7, "Desert Run"}};
    // An SMB1 campaign after the cartridge's worlds: a pack level and a
    // cartridge one, then a world labelled Z counting as 8, in hard mode.
    Packs::Campaign campaign;
    campaign.game = Packs::Game::Smb1;
    campaign.mode = Packs::CampaignMode::Add;
    Packs::CampaignWorld first, second;
    first.levels.push_back({Packs::CampaignLevel::Kind::Pack, 0, 0, "Grassy Start"});
    first.levels.push_back({Packs::CampaignLevel::Kind::Cartridge, 0, 1, ""});
    second.label = "Z";
    second.countsAs = 7;
    second.hard = true;
    second.levels.push_back({Packs::CampaignLevel::Kind::Cartridge, 7, 3, ""});
    campaign.worlds = {first, second};
    // And an SMB2 one (E8 step 5): the pack's level, then the cartridge's 7-2.
    Packs::Campaign smb2Campaign;
    smb2Campaign.game = Packs::Game::Smb2u;
    Packs::CampaignWorld smb2World;
    smb2World.levels.push_back({Packs::CampaignLevel::Kind::Pack, 0, 0, "Desert Run"});
    smb2World.levels.push_back({Packs::CampaignLevel::Kind::Cartridge, 6, 1, ""});
    smb2Campaign.worlds = {smb2World};
    p.campaigns = {campaign, smb2Campaign};
    // A map with one of each kind of panel and everything else set.
    Packs::Map m;
    m.name = "Mushroom Heights";
    m.label = "12";
    m.style = {4, 2, Packs::kFeatureSkyLook | Packs::kFeatureCanoe, 0x05};
    m.screens = 2;
    m.layout = Pattern(2 * Packs::Map::kScreenBytes, 12);
    m.bottomTile = 0x4F;
    Packs::PanelContent vanilla, own, other, slot;
    vanilla.vanilla = 0x0204;
    own.kind = Packs::PanelContent::Kind::PackLevel;
    own.level = "Castle";
    other.kind = Packs::PanelContent::Kind::OtherGame;
    other.game = Packs::Game::Smb2u;
    other.world = 3;
    other.levelIndex = 1;
    slot.kind = Packs::PanelContent::Kind::RandomizerSlot;
    Packs::PanelContent pipe;
    pipe.kind = Packs::PanelContent::Kind::Pipe;
    pipe.to = {1, 12, 6};
    m.panels = {{{0, 2, 2}, vanilla}, {{0, 6, 4}, own}, {{0, 8, 8}, pipe}, {{1, 3, 8}, other}, {{1, 9, 10}, slot}};
    m.sprites[0] = {0x01, 0x1D0, 0x70, 0};
    m.sprites[4] = {0x03, 0x0A0, 0x80, 0x07};
    m.start = {1, 5, 6};
    m.locks = {{1, {0, 4, 5}, 0x46, {0x1CFE, 0x1CC0, 0x1CFE, 0x1CC0}}, {3, {1, 13, 9}, 0xB3, {0x14D4, 0x14D6, 0x14D5, 0x14D7}}};
    m.airshipSpots[1][4] = {1, 2, 3};
    m.music = 0x06;
    m.returnMusic = 0x07;
    m.cameraCap = 0x10;
    m.keptClears = {{0, 4, 5}, {1, 13, 9}};
    // A node (the cartridge's world 3), and a link to it arriving on a
    // square through a pipe level; the maps added to the cartridge's worlds.
    Packs::Map node;
    node.name = "World 3, as it is";
    node.cartridgeWorld = 2;
    node.style.levelsWorld = 2;
    node.layout = Pattern(Packs::Map::kScreenBytes, 13);
    Packs::PanelContent link;
    link.kind = Packs::PanelContent::Kind::MapLink;
    link.level = node.name;
    link.arrive = true;
    link.to = {0, 9, 4};
    link.viaPipe = true;
    m.panels.push_back({{1, 14, 2}, link});
    // Music: a file of the pack's (and its hurry version), a track of SMB3's
    // on a map, a pack area's own choice, and one of the cartridge's areas.
    p.musicFiles = {{"theme.spc", Pattern(0x10200, 30)}, {"theme hurry.spc", Pattern(0x10200, 31)}};
    Packs::MusicChoice file;
    file.kind = Packs::MusicChoice::Kind::File;
    file.file = "theme.spc";
    file.hurryFile = "theme hurry.spc";
    file.trimSamples = 1234;
    file.volume = 80;
    Packs::MusicChoice track;
    track.kind = Packs::MusicChoice::Kind::Track;
    track.bank = "SMB3_MusicBank_Overworld";
    track.song = 0x09;
    m.musicChoice = track;
    p.levels[0].smbAreas[1].music = file;
    p.areaMusic = {{Packs::Game::Smb1, 0x25, track}, {Packs::Game::Smb3, 0x259789, file}};
    p.maps = {m, node};
    p.mapMode = Packs::MapMode::Add;
    // Reskins (E6): SMB1 ground tiles and a colour, named by a pack area;
    // an SMB3 tile and a Map16 word, given to one of the cartridge's areas.
    p.reskins = {{"Grass", Packs::Game::Smb1, {{0x09C100, Pattern(0x40, 40)}, {0x04B605, {0x1F, 0x7C}}}},
                 {"Plains", Packs::Game::Smb3, {{0x30C200, Pattern(0x20, 41)}, {0x248010, {0x00, 0x01}}}}};
    // E9: a page of tiles past VRAM (with its own colours) and a metatile
    // whose right half draws from it; and an SMB3 page with no colours.
    p.reskins[0].pages = {{Pattern(64 * 32, 43), {0x001F, 0x03E0, 0x7C00}}};
    p.reskins[0].banked = {{0x56, {0, 1, 0, 1}}};
    p.reskins[1].pages = {{Pattern(32, 44), {}}, {Pattern(1024 * 32, 45), {}}};
    p.reskins[1].banked = {{0x01 << 16 | 0x105, {2, 2, 1, 0}}};
    // E9 step 4: a sprite page, and a Goomba drawn from it.
    p.reskins[0].objPages = {{Pattern(512 * 32, 47), {0x7C1F}}};
    p.reskins[0].sprites = {{0x06, 1}};
    // E9 step 6: SMB2's -- a world set's tile, a colour and a Map16 word, a
    // page with a flagged tile banked onto it and a skinned Shy Guy, given
    // to the pack level's second sublevel and to 1-1's start.
    p.reskins.push_back({"Sand", Packs::Game::Smb2u, {{0x188040, Pattern(0x20, 55)}, {0x14801E, {0x1F, 0x00}}, {0x11AD70, {0x34, 0x12}}}});
    p.reskins[2].pages = {{Pattern(128 * 32, 56), {0x03FF}}};
    p.reskins[2].banked = {{0x140, {1, 0, 0, 1}}, {0x05, {1, 1, 1, 1}}};
    p.reskins[2].objPages = {{Pattern(32 * 32, 57), {}}};
    p.reskins[2].sprites = {{0x01, 1}};
    p.levels[2].smb2Areas[1].reskin = "Sand";
    p.levels[0].smbAreas[0].reskin = "Grass";
    p.areaReskins = {{Packs::Game::Smb3, 0x259789, "Plains"}, {Packs::Game::Smb2u, 0x0000, "Sand"}};
    return p;
}

void CheckIo() {
    std::printf("\n-- the pack format --\n");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "smas_packcheck_io";
    std::filesystem::remove_all(dir);
    const Packs::Pack pack = SamplePack();
    std::string error;
    const bool saved = Packs::Save(pack, dir, error);
    Check(saved, "a pack saves" + (error.empty() ? "" : " (" + error + ")"));
    const std::optional<Packs::Pack> back = Packs::Load(dir, error);
    Check(back.has_value(), "and loads back" + (error.empty() ? "" : " (" + error + ")"));
    Check(back && *back == pack, "equal to what was saved, levels over 64 KB, a map and a campaign included");

    // A truncated content.bin is refused, not half-read. (Cut inside the last
    // chunk: a cut on a chunk boundary leaves a shorter pack the reader
    // cannot tell from a whole one -- 100 bytes was one, once the reskin
    // chunks were added.)
    const auto content = dir / "content.bin";
    const auto size = std::filesystem::file_size(content);
    std::filesystem::resize_file(content, size - 5);
    error.clear();
    bool refused = !Packs::Load(dir, error) && !error.empty();
    Check(refused, "a truncated content.bin is refused: " + error);
    std::filesystem::resize_file(content, 3);
    error.clear();
    refused = !Packs::Load(dir, error) && !error.empty();
    Check(refused, "so is one too short for its header: " + error);

    // A slot naming a level the pack does not have.
    Packs::Pack dangling = pack;
    dangling.slots.push_back({Packs::Game::Smb1, 1, "Nowhere"});
    Packs::Save(dangling, dir, error);
    error.clear();
    refused = !Packs::Load(dir, error);
    Check(refused, "a slot naming a missing level is refused: " + error);
    // So is a map's panel.
    Packs::Pack danglingMap = pack;
    danglingMap.maps[0].panels[1].content.level = "Nowhere";
    Packs::Save(danglingMap, dir, error);
    error.clear();
    refused = !Packs::Load(dir, error);
    Check(refused, "a map's panel naming a missing level is refused: " + error);
    // A campaign is refused for each thing it can name wrong.
    auto campaignRefused = [&](const char* what, const std::function<void(Packs::Campaign&)>& spoil) {
        Packs::Pack spoiled = pack;
        spoil(spoiled.campaigns[0]);
        Packs::Save(spoiled, dir, error);
        error.clear();
        const bool no = !Packs::Load(dir, error);
        Check(no, std::string("a campaign ") + what + " is refused: " + error);
    };
    campaignRefused("naming a missing level", [](Packs::Campaign& c) { c.worlds[0].levels[0].name = "Nowhere"; });
    campaignRefused("naming another game's level", [](Packs::Campaign& c) { c.worlds[0].levels[0].name = "Castle"; });
    campaignRefused("naming a cartridge world past 8", [](Packs::Campaign& c) { c.worlds[1].levels[0].world = 8; });
    campaignRefused("counting as a world past 8", [](Packs::Campaign& c) { c.worlds[1].countsAs = 8; });
    campaignRefused("with a label that is not one tile", [](Packs::Campaign& c) { c.worlds[1].label = "10"; });
    {
        // SMB2's: a cartridge level it lacks (world 7 has two).
        Packs::Pack spoiled = pack;
        spoiled.campaigns[1].worlds[0].levels[1].level = 2;
        Packs::Save(spoiled, dir, error);
        error.clear();
        refused = !Packs::Load(dir, error);
        Check(refused, "an SMB2 campaign naming 7-3 is refused: " + error);
    }
    {
        Packs::Pack twice = pack;
        twice.campaigns.push_back(pack.campaigns[0]);
        Packs::Save(twice, dir, error);
        error.clear();
        refused = !Packs::Load(dir, error);
        Check(refused, "two campaigns for one game are refused: " + error);
    }
    // A reskin is refused for changing what it may not, or for being named
    // wrong.
    auto reskinRefused = [&](const char* what, const std::function<void(Packs::Pack&)>& spoil) {
        Packs::Pack spoiled = pack;
        spoil(spoiled);
        Packs::Save(spoiled, dir, error);
        error.clear();
        const bool no = !Packs::Load(dir, error);
        Check(no, std::string("a reskin ") + what + " is refused: " + error);
    };
    reskinRefused("changing code", [](Packs::Pack& q) { q.reskins[0].runs.push_back({0x008000, {0xEA}}); });
    reskinRefused("running past its region's end", [](Packs::Pack& q) { q.reskins[0].runs.push_back({0x09CFF0, Pattern(0x20, 42)}); });
    reskinRefused("changing another game's graphics", [](Packs::Pack& q) { q.reskins[0].runs.push_back({0x30C000, {0x00}}); });
    reskinRefused("named by an area of another game", [](Packs::Pack& q) { q.levels[0].smbAreas[0].reskin = "Plains"; });
    reskinRefused("that does not exist", [](Packs::Pack& q) { q.areaReskins[0].reskin = "Nowhere"; });
    reskinRefused("named twice", [](Packs::Pack& q) { q.reskins.push_back(q.reskins[0]); });
    reskinRefused("with a page past 1,024 tiles", [](Packs::Pack& q) { q.reskins[0].pages[0].tiles = Pattern(1025 * 32, 46); });
    reskinRefused("with a page of part of a tile", [](Packs::Pack& q) { q.reskins[0].pages[0].tiles.push_back(0); });
    reskinRefused("with a page past 128 colours", [](Packs::Pack& q) { q.reskins[0].pages[0].colours.resize(129); });
    reskinRefused("banking onto a page it does not have", [](Packs::Pack& q) { q.reskins[0].banked[0].page[2] = 2; });
    reskinRefused("banking a metatile SMB1 does not have", [](Packs::Pack& q) { q.reskins[0].banked[0].metatile = 0x100; });
    reskinRefused("with a sprite page past 512 tiles", [](Packs::Pack& q) { q.reskins[0].objPages[0].tiles = Pattern(513 * 32, 48); });
    reskinRefused("skinning a sprite onto a page it does not have", [](Packs::Pack& q) { q.reskins[0].sprites[0].page = 2; });
    reskinRefused("skinning a sprite ID past $FF", [](Packs::Pack& q) { q.reskins[0].sprites[0].id = 0x100; });
    reskinRefused("with more than 64 pages", [](Packs::Pack& q) { q.reskins[0].objPages.resize(64); });
    reskinRefused("changing SMB2's code", [](Packs::Pack& q) { q.reskins[2].runs.push_back({0x118000, {0xEA}}); });
    reskinRefused("banking an SMB2 tile past the flag", [](Packs::Pack& q) { q.reskins[2].banked[0].metatile = 0x200; });
    reskinRefused("named by an SMB2 sublevel for another game", [](Packs::Pack& q) { q.levels[2].smb2Areas[1].reskin = "Grass"; });
    reskinRefused("banking an SMB3 metatile past the page plane", [](Packs::Pack& q) { q.reskins[1].banked[0].metatile = 0x01 << 16 | 0x200; });
    Packs::Save(pack, dir, error);

    // A newer format.
    {
        std::ifstream in(dir / "pack.json");
        std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const std::string current = "\"format\": " + std::to_string(Packs::kFormatVersion);
        const size_t at = json.find(current);
        if (at != std::string::npos) json.replace(at, current.size(), "\"format\": 99");
        std::ofstream(dir / "pack.json") << json;
    }
    error.clear();
    refused = !Packs::Load(dir, error);
    Check(refused, "a newer format is refused: " + error);

    // The maps' progress beside a save set (Packs/MapProgress.h): files 1 and
    // 3 with progress (file 1 in the cartridge's worlds between maps, with
    // map sprites kept for two maps), 2 and 4 without, back as they were.
    Packs::MapProgressFiles progress;
    progress[0] = Games::Smb3MapProgress{-1,
                                         {Pattern(0x80, 20), Pattern(0x80, 21), Pattern(0x200, 22), Pattern(0x80, 23)},
                                         {Pattern(0x38, 25), {}, Pattern(0x38, 26), {}}};
    progress[2] = Games::Smb3MapProgress{0, {Pattern(0x80, 24)}, {}};
    const bool progressSaved = Packs::SaveMapProgress(dir, progress);
    Check(progressSaved && Packs::LoadMapProgress(dir) == progress, "the maps' progress per save file saves and loads back equal");
    std::filesystem::remove_all(dir);
}

void CheckExGfx() {
    std::printf("\n-- importing ExGFX (E6 step 3) --\n");
    // LC_LZ2, a command of each kind, the long form among them.
    const std::vector<uint8_t> stream = {
        0x02, 'A', 'B', 'C',  // copy 3
        0x23, 0x11,           // the byte 4 times
        0x43, 0x22, 0x33,     // two bytes alternating, 4
        0x62, 0x05,           // increasing from 5, 3
        0x81, 0x00, 0x01,     // 2 copied from offset 1
        0xE5, 0x2B, 0x44,     // long: the byte, 300 times
        0xFF};
    std::vector<uint8_t> want = {'A', 'B', 'C', 0x11, 0x11, 0x11, 0x11, 0x22, 0x33, 0x22, 0x33, 0x05, 0x06, 0x07, 'B', 'C'};
    want.insert(want.end(), 300, 0x44);
    size_t consumed = 0;
    const std::optional<std::vector<uint8_t>> out = Packs::DecompressLz2(stream.data(), stream.size(), &consumed);
    Check(out && *out == want && consumed == stream.size(), "LC_LZ2: every command, the long form too, to the $FF");
    const std::vector<uint8_t> cut(stream.begin(), stream.end() - 3);
    Check(!Packs::DecompressLz2(cut.data(), cut.size()), "a stream cut short is refused");
    const std::vector<uint8_t> back = {0x01, 'A', 'B', 0x81, 0x00, 0x05, 0xFF};
    Check(!Packs::DecompressLz2(back.data(), back.size()), "a copy from past what is there is refused");

    // Files: raw tiles, an LC_LZ2 file, and neither.
    std::string error;
    const std::vector<uint8_t> raw = Pattern(0x1000, 50);
    const std::optional<Packs::ExGfx> r = Packs::ReadExGfx(raw, 4, error);
    Check(r && r->format == Packs::ExGfxFormat::Raw && r->tiles == raw && r->Tiles() == 128, "a raw 4bpp ExGFX file: 128 tiles");
    // (A long byte fill: $80 zeros.)
    const std::optional<Packs::ExGfx> l = Packs::ReadExGfx({0xE4, 0x7F, 0x00, 0xFF}, 4, error);
    Check(l && l->format == Packs::ExGfxFormat::Lz2 && l->tiles.size() == 0x80 && l->Tiles() == 4, "an LC_LZ2 ExGFX file: 4 tiles");
    const std::optional<Packs::ExGfx> two = Packs::ReadExGfx(Pattern(0x800, 51), 2, error);
    Check(two && two->Tiles() == 128, "a 2bpp (Layer 3) file: 128 tiles of 16 bytes");
    error.clear();
    const bool neither = !Packs::ReadExGfx(Pattern(33, 52), 4, error) && !error.empty();
    Check(neither, "a file of neither is refused: " + error);

    // Palettes.
    std::vector<uint8_t> mw3(514);
    for (size_t i = 0; i < 257; ++i) {
        const uint16_t c = static_cast<uint16_t>((i * 0x0123) & 0x7FFF);
        mw3[2 * i] = static_cast<uint8_t>(c), mw3[2 * i + 1] = static_cast<uint8_t>(c >> 8);
    }
    const std::optional<Packs::ExPalette> m = Packs::ReadExPalette(mw3, error);
    Check(m && m->colours[1] == 0x0123 && m->colours[255] == ((255 * 0x0123) & 0x7FFF) && m->backArea == ((256 * 0x0123) & 0x7FFF),
          "an .mw3 palette: 256 colours and the back-area colour");
    std::vector<uint8_t> pal(768, 0);
    pal[3 * 2 + 0] = 0xF8, pal[3 * 2 + 1] = 0x80, pal[3 * 2 + 2] = 0x08; // r 31, g 16, b 1
    const std::optional<Packs::ExPalette> pp = Packs::ReadExPalette(pal, error);
    Check(pp && pp->colours[2] == (31 | 16 << 5 | 1 << 10) && !pp->backArea, "a .pal palette: 8-bit RGB to BGR555");
    const std::string jasc = "JASC-PAL\r\n0100\r\n2\r\n0 0 0\r\n255 255 255\r\n";
    const std::optional<Packs::ExPalette> j = Packs::ReadExPalette(std::vector<uint8_t>(jasc.begin(), jasc.end()), error);
    Check(j && j->colours[0] == 0 && j->colours[1] == 0x7FFF, "a JASC palette");
    Check(Packs::Rgba(0x7FFF) == 0xFFFFFFFFu && Packs::Rgba(0x001F) == 0xFF0000FFu, "BGR555 to RGBA");

    // Colour matching (the remap view's "match"): the same row maps to
    // itself, a reordered row follows its colours, near colours go to the
    // nearest, and index 0 stays transparent.
    {
        std::array<uint16_t, 16> row{}, reversed{}, near{};
        for (int i = 1; i < 16; ++i) row[i] = static_cast<uint16_t>(i * 2 | (31 - i * 2) << 5 | (i % 4) * 8 << 10);
        for (int i = 1; i < 16; ++i) reversed[i] = row[16 - i];
        for (int i = 1; i < 16; ++i) near[i] = static_cast<uint16_t>(row[i] + 1); // red one step up
        const std::array<uint8_t, 16> same = Packs::NearestColourMap(row, row), flip = Packs::NearestColourMap(row, reversed),
                                      nearest = Packs::NearestColourMap(near, row);
        bool ok = same[0] == 0 && flip[0] == 0;
        for (int i = 1; i < 16; ++i) ok &= same[i] == i && flip[i] == 16 - i && nearest[i] == i;
        Check(ok, "colour matching: a row to itself, to itself reversed, and near colours to the nearest");
    }

    // Tiles: decoded and encoded back, 4bpp and 2bpp.
    bool same = true;
    for (int bpp : {4, 2}) {
        const std::vector<uint8_t> t = Pattern(32, 53 + bpp);
        std::array<uint8_t, 64> px = Packs::DecodeTile(t.data(), bpp);
        std::vector<uint8_t> again(32, 0);
        Packs::EncodeTile(px, bpp, again.data());
        same &= std::equal(again.begin(), again.begin() + (bpp == 4 ? 32 : 16), t.begin());
        for (uint8_t v : px) same &= v < (1 << bpp);
    }
    Check(same, "a tile decoded and encoded back is the same bytes, 4bpp and 2bpp");

    // A reskin being edited (E6 step 4b), over a bus holding three of SMB1's
    // blobs: GlobalTiles and HillsAndTrees (one after the other) and
    // Grassland.
    Soup::Bus bus;
    const std::vector<uint8_t> global = Pattern(0x2000, 60), hills = Pattern(0x1000, 61), grass = Pattern(0x1000, 62);
    bus.MapROMRegion(0x068000, global.data(), global.size());
    bus.MapROMRegion(0x06A000, hills.data(), hills.size());
    bus.MapROMRegion(0x09C000, grass.data(), grass.size());
    Packs::ReskinDraft draft(Packs::Game::Smb1, bus);
    std::vector<uint8_t> tile(32);
    for (size_t k = 0; k < 32; ++k) tile[k] = static_cast<uint8_t>(grass[0x100 + k] ^ 0xFF);
    const bool put = draft.SetTile(0x09C100, tile);
    Packs::Reskin saved = draft.Save("Grass");
    Check(put && saved.runs.size() == 1 && saved.runs[0].address == 0x09C100 && saved.runs[0].bytes == tile && draft.Byte(0x09C105) == tile[5],
          "a tile set is one run of its 32 bytes, read back through the draft");
    draft.SetByte(0x09C101, grass[0x101]);
    saved = draft.Save("Grass");
    Check(saved.runs.size() == 2 && draft.ChangedBytes() == 31 && draft.Byte(0x09C101) == grass[0x101],
          "a byte set back to the cartridge's is no change (the run splits around it)");
    Check(!draft.SetByte(0x008000, 0xEA) && !draft.SetTile(0x09CFF0, tile) && !draft.SetByte(0x0A8000, 0x00),
          "outside the game's regions (code, past a blob's end, the player's tiles) is refused");
    draft.SetByte(0x069FFF, static_cast<uint8_t>(global[0x1FFF] ^ 0xFF));
    draft.SetByte(0x06A000, static_cast<uint8_t>(hills[0] ^ 0xFF));
    saved = draft.Save("Grass");
    bool split = false;
    for (const Packs::GfxRun& run : saved.runs) split |= run.address == 0x06A000 && run.bytes.size() == 1;
    Check(split, "bytes either side of two regions' boundary are two runs (a run stays in one region)");
    Packs::ReskinDraft again(Packs::Game::Smb1, bus);
    again.Load(saved);
    Check(again == draft && again.Save("Grass") == saved, "a draft saved and loaded back is the same");
    std::vector<Soup::RomPatch> patches = draft.Patches();
    Check(patches.size() == saved.runs.size() && patches[0].address == saved.runs[0].address, "its patches are its runs");
    draft.Revert(0x09C100, 32);
    Check(draft.ChangedBytes() == 2 && draft.Byte(0x09C100) == grass[0x100], "reverting a tile puts its bytes back");
    const bool colour = draft.SetColour(0x04AEC3 + 2, 0x7C1F) && draft.Word(0x04AEC3 + 2) == 0x7C1F;
    const bool word = draft.SetWord(0x039440, 0x2208) && draft.Word(0x039440) == 0x2208;
    Check(colour && word, "a colour in the palette pool and a Map16 word are set and read back");
}

void CheckLayout() {
    std::printf("\n-- the free-bank layout --\n");
    Packs::Layout layout;
    const uint32_t first = layout.Reserve(0x7000);
    const uint32_t second = layout.Reserve(0x2000); // does not fit after the first: the next bank
    const uint32_t third = layout.Reserve(0x1000);  // fits after the first
    Check(first == 0x408000, "the first reservation is $40:8000");
    Check(second == 0x418000, "one that would cross a bank starts the next: $41:8000");
    Check(third == 0x40F000, "a small one fills the first bank's gap: $40:F000");
    Check(layout.Reserve(0x8001) == 0 && layout.Reserve(0) == 0, "nothing over a bank, nothing empty");
    const std::vector<uint8_t> blob = Pattern(100, 9);
    const uint32_t a = layout.Place(blob), b = layout.Place(blob);
    Check(a != 0 && a == b, "identical blobs share one place");
    Packs::Layout full;
    int banks = 0;
    while (full.Reserve(0x8000) != 0) ++banks;
    Check(banks == Packs::Layout::kLastBank - Packs::Layout::kFirstBank + 1,
          "the free banks hold " + std::to_string(banks) + " x 32 KB, then a reservation fails");

    // Onto a bus: what is read back is what was written, and a placed SMB3
    // level's header names its second area where the layout put it.
    Soup::Bus bus;
    std::string error;
    // (Without its map: a map is laid over the cartridge's own tables, which
    // this bare bus does not have -- --maps installs maps.)
    Packs::Pack sample = SamplePack();
    sample.maps.clear();
    const auto installed = Packs::Installed::Install(sample, bus, error);
    Check(installed != nullptr, "the sample pack installs" + (error.empty() ? "" : " (" + error + ")"));
    if (installed) {
        Games::Smb3LevelPointers p{0x259789, 0x281234, 1};
        installed->Smb3Source()({0, 0x0204, 0x00}, p);
        bool same = true;
        const Packs::Smb3Area& area = sample.levels[1].smb3Areas[0];
        for (size_t k = 6; k < area.level.size() && same; ++k) same = bus.Read8(p.level + k) == area.level[k];
        Check(p.tileset == 2 && same, "panel $0204 is the pack's level, byte for byte past its header");
        uint32_t alt = 0, altSprites = 0;
        for (int k = 0; k < 3; ++k) {
            alt |= static_cast<uint32_t>(bus.Read8(p.level + k)) << (8 * k);
            altSprites |= static_cast<uint32_t>(bus.Read8(p.level + 3 + k)) << (8 * k);
        }
        Games::Smb3LevelPointers q{0, 0, 0};
        Check(bus.Read8(alt + 6) == sample.levels[1].smb3Areas[1].level[6] &&
                  bus.Read8(altSprites) == sample.levels[1].smb3Areas[1].sprites[0] && alt != p.level,
              "its header names its second area where that was placed");
        Check(installed->Smb3Identity()(p.level) == 0x259789, "and the area answers as the identity it was given");
        Games::Smb3LevelPointers other{0x111111, 0x222222, 5};
        installed->Smb3Source()({0, 0x0208, 0x00}, other);
        Check(other.level == 0x111111 && other.tileset == 5, "a panel the pack does not name is left alone");
        installed->Smb3Source()({0, 0x0204, 0x02}, q);
        Check(q.level == 0, "nor is the airship's own pick on that panel");
    }
}

void CheckMapOverlays(const Soup::Bus& cartridge, const std::vector<Packs::Map>& maps);

// --maps: SMB3's nine maps read off the cartridge (Packs::Smb3VanillaMap).
// Each world has its layout's screens and its tables' panel count; every
// catalogue level has its panel on its world's map; the positions the format
// keeps as cells (the start, the locks, the airship's landings) were whole
// cells in the cartridge, so nothing is lost; and the nine go through a pack
// and come back equal.
void CheckMaps() {
    std::printf("\n-- SMB3's maps --\n");
    Assets::AssetStore assets("Assets");
    std::string error;
    if (!assets.LoadAll(error)) {
        Check(false, "assets: " + error + " (import the ROM first)");
        return;
    }
    Soup::Bus bus;
    assets.MapOntoBus(bus);
    auto rom16 = [&](uint32_t a) { return static_cast<uint16_t>(bus.Read8(a) | (bus.Read8(a + 1) << 8)); };
    static constexpr int kScreens[9] = {1, 2, 3, 2, 2, 3, 2, 4, 1};
    static constexpr size_t kPanels[9] = {21, 47, 52, 34, 42, 57, 46, 41, 10};
    Packs::Pack pack;
    pack.id = "packcheck-maps";
    pack.name = "SMB3's own maps";
    std::string shapes;
    bool shaped = true, whole = true;
    for (uint8_t world = 0; world < 9; ++world) {
        std::optional<Packs::Map> map = Packs::Smb3VanillaMap(bus, world, "World " + std::to_string(world + 1));
        if (!map) {
            Check(false, "world " + std::to_string(world + 1) + "'s map reads");
            return;
        }
        char text[64];
        std::snprintf(text, sizeof text, " w%u:%u screens/%zu panels/%zu locks", world + 1u, map->screens,
                      map->panels.size(), map->locks.size());
        shapes += text;
        shaped = shaped && map->screens == kScreens[world] && map->panels.size() == kPanels[world] &&
                 map->style.preset == world;
        if (world < 8) {
            // The bytes the cells came from.
            whole = whole && bus.Read8(0x21C96D + world) == map->start.row << 4;
            const uint8_t first = bus.Read8(0x218C49 + world);
            for (const Packs::MapLock& lock : map->locks) {
                const uint8_t record = bus.Read8(0x218C29 + first + lock.number - 1u);
                whole = whole && bus.Read8(0x218BF6 + record) == lock.cell.row << 4;
            }
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t set = bus.Read8(0x21E575 + world) + k;
                for (uint32_t i = 0; i < 6; ++i) {
                    whole = whole && bus.Read8((0x210000u | rom16(0x21E65D + set * 2)) + i) == map->airshipSpots[k][i].row << 4;
                }
            }
        }
        pack.maps.push_back(std::move(*map));
    }
    Check(shaped, "all nine worlds read, with their layouts' screens and their tables' panels:" + shapes);
    Check(whole, "the start, the locks and the airship's landings were whole cells (nothing lost to the format)");
    // World 1's locks: none; world 2's: one, the fortress's.
    Check(pack.maps[0].locks.empty() && pack.maps[1].locks.size() == 1 && !pack.maps[8].hasStart,
          "world 1 has no locks, world 2 one, and the warp zone no start");

    int found = 0;
    std::string missing;
    const std::span<const Randomizer::LevelEntry> catalogue = Randomizer::Levels(3);
    for (const Randomizer::LevelEntry& entry : catalogue) {
        bool here = false;
        for (const Packs::MapPanel& panel : pack.maps[entry.world].panels) {
            here = here || (panel.content.vanilla == entry.id &&
                            (panel.cell.screen << 4 | panel.cell.column) == (entry.id & 0xFF) &&
                            panel.cell.row == ((entry.id >> 8) & 0x0F));
        }
        if (here) {
            ++found;
        } else {
            char text[16];
            std::snprintf(text, sizeof text, " #%04X", entry.id);
            missing += text;
        }
    }
    Check(found == static_cast<int>(catalogue.size()), "every catalogue level is a panel on its world's map (" +
                                                           std::to_string(found) + " of " +
                                                           std::to_string(catalogue.size()) + ")" + missing);

    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "smas_packcheck_maps";
    std::filesystem::remove_all(dir);
    const bool saved = Packs::Save(pack, dir, error);
    const std::optional<Packs::Pack> back = saved ? Packs::Load(dir, error) : std::nullopt;
    Check(back && *back == pack, "the nine maps save and load back equal" + (error.empty() ? "" : " (" + error + ")"));
    std::filesystem::remove_all(dir);
    CheckMapOverlays(bus, pack.maps);
}

// Everything the map engine reads for world slot `slot`, through its
// pointers: what an overlay must reproduce.
std::vector<uint8_t> SlotView(const Soup::Bus& bus, uint8_t slot) {
    auto rom16 = [&](uint32_t a) { return static_cast<uint16_t>(bus.Read8(a) | (bus.Read8(a + 1) << 8)); };
    auto bank21 = [&](uint32_t pointers, uint32_t index) { return 0x210000u | rom16(pointers + index * 2u); };
    std::vector<uint8_t> v;
    auto run = [&](uint32_t at, size_t n) {
        for (size_t i = 0; i < n; ++i) v.push_back(bus.Read8(at + static_cast<uint32_t>(i)));
    };
    const uint32_t layout = 0x2A0000u | rom16(0x2AE256 + slot * 2u);
    for (uint32_t i = 0; i < 0x400; ++i) {
        v.push_back(bus.Read8(layout + i));
        if (i % 0x90 == 0 && bus.Read8(layout + i) == 0xFF) break;
    }
    const uint32_t yTable = bank21(0x21D87D, slot);
    const size_t n = bank21(0x21D88F, slot) - yTable;
    v.push_back(static_cast<uint8_t>(n));
    run(bank21(0x21D86B, slot), 4);
    run(yTable, n);
    run(bank21(0x21D88F, slot), n);
    if (slot < 8) { // the warp zone's panels load no level: its pointer tables are never read
        run(bank21(0x21D8A1, slot), 3 * n);
        run(bank21(0x21D8B3, slot), 3 * n);
    }
    v.push_back(bus.Read8(0x21CA0B + slot));
    v.push_back(bus.Read8(0x218B03 + slot));
    v.push_back(bus.Read8(0x21D7AD + slot));
    if (slot == 8) return v;
    v.push_back(bus.Read8(0x218D04 + slot));
    v.push_back(bus.Read8(0x21C96D + slot));
    run(0x218000 + slot * 0x40u, 0x40);
    for (uint32_t field = 0; field < 5; ++field) run(bank21(0x21E3AD + field * 0x10, slot), 9);
    const uint8_t first = bus.Read8(0x218C49 + slot);
    for (uint32_t k = 0; k < 4; ++k) {
        const uint8_t record = bus.Read8(0x218C29 + first + k);
        v.push_back(record == 0 ? 0 : 1);
        if (record == 0) continue;
        for (uint32_t table : {0x218B2Au, 0x218B3Bu, 0x218BF6u, 0x218C07u, 0x218C18u}) v.push_back(bus.Read8(table + record));
        run(0x218B4C + record * 2u, 2);
        run(0x218B6E + record * 8u, 8);
    }
    const uint32_t base = bus.Read8(0x21E575 + slot);
    for (uint32_t k = 0; k < 3; ++k) {
        run(bank21(0x21E65D, base + k), 6);
        run(bank21(0x21E68D, base + k), 6);
    }
    return v;
}

// And each map laid into its own slot's tables at the front and the back of
// the room -- never where the cartridge keeps that world, except world 1's
// at the front and the warp zone's at the back -- reads the same through the slot's pointers, and
// leaves alone what the map engine reads by address (the warp zone's tables,
// world 8's map sprites, lock record 0). The control: world 2's map laid into
// world 1's slot does not read as world 1.
void CheckMapOverlays(const Soup::Bus& cartridge, const std::vector<Packs::Map>& maps) {
    auto rom16 = [&](uint32_t a) { return static_cast<uint16_t>(cartridge.Read8(a) | (cartridge.Read8(a + 1) << 8)); };
    const Packs::PanelResolver vanilla = Packs::VanillaPanels(cartridge);
    std::vector<std::vector<uint8_t>> faithful;
    for (uint8_t slot = 0; slot < 9; ++slot) faithful.push_back(SlotView(cartridge, slot));
    // What other code reads by address.
    std::vector<std::pair<uint32_t, uint32_t>> kept = {{0x210000u | rom16(0x21D86B + 16), 0x21E3A5}};
    for (uint32_t field = 0; field < 5; ++field) {
        const uint32_t at = 0x210000u | rom16(0x21E3AD + field * 0x10 + 14);
        kept.push_back({at, at + 9});
    }
    for (uint32_t table : {0x218B2Au, 0x218B3Bu, 0x218BF6u, 0x218C07u, 0x218C18u}) kept.push_back({table, table + 1});
    kept.push_back({0x218B4C, 0x218B4E});
    kept.push_back({0x218B6E, 0x218B76});
    std::string bad;
    int good = 0;
    auto patchedBus = [&](const Games::Smb3MapOverlay& overlay) {
        auto bus = std::make_unique<Soup::Bus>();
        bus->CopyRomFrom(cartridge);
        bus->SetRomPatches(overlay.rom);
        return bus;
    };
    for (uint8_t world = 0; world < 9; ++world) {
        for (Packs::MapPlacement placement : {Packs::MapPlacement::Front, Packs::MapPlacement::Back}) {
            std::string error;
            const std::optional<Games::Smb3MapOverlay> overlay =
                Packs::BuildMapOverlay(maps[world], cartridge, vanilla, placement, error);
            const char* where = placement == Packs::MapPlacement::Front ? "front" : "back";
            if (!overlay) {
                bad += " w" + std::to_string(world + 1) + "/" + where + ": " + error;
                continue;
            }
            const auto bus = patchedBus(*overlay);
            bool same = overlay->world == world && SlotView(*bus, world) == faithful[world];
            // Moved: the layout's pointer (world 1's at the front excepted).
            const bool moved = rom16(0x2AE256 + world * 2u) != (bus->Read8(0x2AE256 + world * 2u) | (bus->Read8(0x2AE257 + world * 2u) << 8));
            bool untouched = true;
            for (const auto& [a, b] : kept) {
                if (world == 8 && a >= 0x21D86B && b == 0x21E3A5) continue; // the warp zone's own, in its own slot
                for (uint32_t x = a; x < b; ++x) untouched = untouched && bus->Read8(x) == cartridge.Read8(x);
            }
            // World 1's own place is the front of every block, the warp zone's the back.
            const bool ownPlace = (world == 0 && placement == Packs::MapPlacement::Front) ||
                                  (world == 8 && placement == Packs::MapPlacement::Back);
            if (same && untouched && (moved || ownPlace)) {
                ++good;
            } else {
                bad += " w" + std::to_string(world + 1) + "/" + where + (same ? "" : " reads differently") +
                       (untouched ? "" : " touched what is read by address") + (moved || ownPlace ? "" : " did not move");
            }
        }
    }
    Check(good == 18, "each world's map laid into its slot at the front and the back reads as the cartridge's (" +
                          std::to_string(good) + " of 18)" + bad);
    Packs::Map impostor = maps[1];
    impostor.style.levelsWorld = 0;
    std::string error;
    const std::optional<Games::Smb3MapOverlay> overlay =
        Packs::BuildMapOverlay(impostor, cartridge, vanilla, Packs::MapPlacement::Back, error);
    Check(overlay && SlotView(*patchedBus(*overlay), 0) != faithful[0],
          "the control: world 2's map in world 1's slot does not read as world 1");
}

int MakeVanilla(const std::string& dir, bool tamper) {
    Assets::AssetStore assets("Assets");
    std::string error;
    if (!assets.LoadAll(error)) {
        std::fprintf(stderr, "assets: %s (import the ROM first)\n", error.c_str());
        return 1;
    }
    Soup::Bus bus;
    assets.MapOntoBus(bus);
    Packs::Pack pack;
    pack.id = "vanilla-smb";
    pack.name = "The cartridge's own levels";
    pack.author = "PackCheck --make-vanilla";
    size_t areas = 0;
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        const char* prefix = game == Packs::Game::Smb1 ? "smb1" : "smbll";
        for (int w = 0; w < Packs::SmbWorlds(game); ++w) {
            for (int l = 0; l < Packs::SmbLevelIndices(bus, game, static_cast<uint8_t>(w)); ++l) {
                const std::string name = std::string(prefix) + " " + std::to_string(w) + "." + std::to_string(l);
                std::optional<Packs::Level> level =
                    Packs::SmbVanillaLevel(bus, game, static_cast<uint8_t>(w), static_cast<uint8_t>(l), name);
                if (!level) {
                    std::fprintf(stderr, "%s: a stream never ends\n", name.c_str());
                    return 1;
                }
                areas += level->smbAreas.size();
                if (tamper) {
                    for (Packs::SmbArea& area : level->smbAreas) area.objects[0] ^= 0xC8;
                }
                pack.levels.push_back(std::move(*level));
                pack.slots.push_back({game, Packs::SmbSlot(static_cast<uint8_t>(w), static_cast<uint8_t>(l)), name});
            }
        }
    }
    if (!Packs::Save(pack, dir, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    Soup::Bus scratch;
    const auto installed = Packs::Installed::Install(pack, scratch, error);
    std::printf("%zu levels, %zu areas; laid out in %zu bytes over %zu banks%s\n", pack.levels.size(), areas,
                installed ? installed->Placed().BytesUsed() : 0, installed ? installed->Placed().BanksUsed() : 0,
                installed ? "" : (" -- install failed: " + error).c_str());
    return installed ? 0 : 1;
}

// --library: the Packs folder (Packs/Library.h). A temporary library is
// scanned, a pack's folder imported into it (and a folder that is not a
// pack refused), the free banks cleared after an install, and slots named
// and turned into starts the way the Packs tab does -- with the cartridge's
// level-ID table, so it needs the assets.
void CheckLibrary() {
    std::printf("\n-- the Packs folder --\n");
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "smas_packcheck_library";
    const std::filesystem::path outside = std::filesystem::temp_directory_path() / "smas_packcheck_drop";
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(outside);
    Check(Packs::ScanLibrary(root).empty(), "a library that does not exist yet is empty");
    std::string error;
    Packs::Save(SamplePack(), outside / "My Pack", error);
    std::filesystem::create_directories(outside / "Not a pack");
    const std::optional<std::string> folder = Packs::ImportIntoLibrary(outside / "My Pack", root, error);
    Check(folder && *folder == "My Pack", "a dropped pack folder is copied in under its own name");
    error.clear();
    const bool refused = !Packs::ImportIntoLibrary(outside / "Not a pack", root, error);
    Check(refused && !error.empty(), "a folder that is not a pack is refused: " + error);
    const std::vector<Packs::Listing> listed = Packs::ScanLibrary(root);
    Check(listed.size() == 1 && listed[0].pack && *listed[0].pack == SamplePack(),
          "the library lists it, and it loads as the pack that was dropped");
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(outside);

    Assets::AssetStore assets("Assets");
    Soup::Bus bus;
    if (!assets.LoadAll(error)) {
        Check(false, "the assets load (" + error + ")");
        return;
    }
    assets.MapOntoBus(bus);
    const auto installed = Packs::Installed::Install(SamplePack(), bus, error);
    const bool placed = installed && bus.Read8(0x408000) != 0xFF;
    Packs::ClearExpansion(bus);
    Check(placed && bus.Read8(0x408000) == 0xFF && bus.Read8(0x7DFFFF) == 0xFF,
          "ClearExpansion leaves every free bank $FF again");
    auto name = [&](Packs::Game game, uint16_t slot) { return Packs::SlotName(bus, {game, slot, ""}); };
    Check(name(Packs::Game::Smb1, Packs::SmbSlot(0, 0)) == "1-1" && name(Packs::Game::Smb1, Packs::SmbSlot(0, 1)) ==
                                                                        "1-2 (its intro)" &&
              name(Packs::Game::Smb1, Packs::SmbSlot(0, 2)) == "1-2" &&
              name(Packs::Game::Smb1, Packs::SmbSlot(0, 3)) == "1-3" &&
              name(Packs::Game::Smbll, Packs::SmbSlot(9, 0)) == "A-1" && name(Packs::Game::Smb3, 0x0204) == "panel $0204",
          "slots are named as the game shows them: " + name(Packs::Game::Smb1, Packs::SmbSlot(0, 2)) + ", " +
              name(Packs::Game::Smb1, Packs::SmbSlot(0, 1)) + ", " + name(Packs::Game::Smbll, Packs::SmbSlot(9, 0)));
    const auto request = Packs::RequestForSlot(bus, {Packs::Game::Smb1, Packs::SmbSlot(0, 3), ""});
    Check(request && request->gameX2 == 2 && request->start.world == 0 && request->start.level == 2,
          "and a slot's start takes the level the game shows (1-3 is index 3, level 2)");
}

// --save-sets: Custom mode (Games::SMAS::SaveData), the save set a pack's
// levels play in. Each set gets its own bytes in its file stripes and
// header; switching packs in Custom mode, and modes either way, must bring
// each set's bytes back exactly and never let one reach another's files.
void CheckSaveSets() {
    using Games::SMAS::SaveData;
    using Games::SMAS::SaveMode;
    std::printf("\n-- Custom mode's save sets --\n");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "smas_packcheck_saves";
    std::filesystem::remove_all(dir);

    Soup::Bus bus;
    SaveData save(dir);
    save.LoadInto(bus);
    // A set's mark: file A's and file D's first bytes, and the current-file
    // byte ($0E, which every mode keeps for itself).
    auto mark = [&](uint8_t m) {
        bus.SRAMData()[0x0010] = m;
        bus.SRAMData()[0x0010 + 3 * 0x120 + 0x11F] = m;
        bus.SRAMData()[0x000E] = m & 3;
    };
    auto marked = [&](uint8_t m) {
        return bus.SRAMData()[0x0010] == m && bus.SRAMData()[0x0010 + 3 * 0x120 + 0x11F] == m &&
               bus.SRAMData()[0x000E] == (m & 3);
    };
    mark(0xA1); // Normal's
    save.SwitchCustomSet(bus, "pack one");
    Check(marked(0xA1) && save.Mode() == SaveMode::Normal, "outside Custom mode, choosing a pack's set loads nothing");
    save.SwitchMode(bus, SaveMode::Custom);
    Check(marked(0x00), "a pack's set starts empty");
    mark(0xB2);
    save.SwitchCustomSet(bus, "pack two");
    Check(marked(0x00), "another pack's set is its own");
    mark(0xC3);
    save.SwitchMode(bus, SaveMode::Normal);
    Check(marked(0xA1), "Normal's files come back as they were");
    save.SwitchMode(bus, SaveMode::Custom);
    Check(marked(0xC3), "and Custom mode reopens on the pack in use's set");
    save.SwitchCustomSet(bus, "pack one");
    Check(marked(0xB2), "and the first pack's set is kept");
    save.SaveFrom(bus);

    const std::filesystem::path one = dir / SaveData::CustomSetDirectory("pack one");
    const std::filesystem::path two = dir / SaveData::CustomSetDirectory("pack two");
    auto firstByte = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        char c = 0;
        return in.get(c) ? static_cast<int>(static_cast<uint8_t>(c)) : -1;
    };
    Check(firstByte(dir / "normal" / "file1.sav") == 0xA1 && firstByte(one / "file1custom.sav") == 0xB2 &&
              firstByte(two / "file1custom.sav") == 0xC3 && !std::filesystem::exists(dir / "file1custom.sav"),
          "on disk: normal/file1.sav is Normal's, each pack's are in " + one.parent_path().filename().string() + "/" +
              one.filename().string() + " and its neighbour");

    // A fresh start in Custom mode on the second pack, as the app's next run.
    Soup::Bus again;
    SaveData reopened(dir);
    reopened.SetMode(SaveMode::Custom);
    reopened.SetCustomSet("pack two");
    reopened.LoadInto(again);
    Check(again.SRAMData()[0x0010] == 0xC3 && again.SRAMData()[0x000E] == (0xC3 & 3) &&
              reopened.Records().PresenceMask() == 0,
          "the next run reopens it, with no randomizer records");

    using Games::SMAS::StepSaveMode;
    Check(StepSaveMode(SaveMode::Archipelago, 1, false) == SaveMode::Normal &&
              StepSaveMode(SaveMode::Normal, -1, false) == SaveMode::Archipelago &&
              StepSaveMode(SaveMode::Archipelago, 1, true) == SaveMode::Custom &&
              StepSaveMode(SaveMode::Custom, 1, true) == SaveMode::Normal &&
              StepSaveMode(SaveMode::Normal, -1, true) == SaveMode::Custom,
          "L and R reach Custom only with a pack in use");
    std::filesystem::remove_all(dir);
}

// --test-start [PACK]: Cartridge::StartTestLevel, the app's --play. Each
// case starts a level straight from power-on, with no title or game select,
// in a fresh machine; waits until the player is in control (a DeathLink
// kill is only carried out then, in every game); kills him; requires the
// death to come back as the test's result and the level to start again; and
// does it twice. With PACK (a pack of SMB1's own levels), SMB1's case also
// requires the level to have come from the pack.
struct TestRig {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
    Soup::HDMA hdma;
    Soup::DMA dma{hdma};
    Assets::AssetStore assets{"Assets"};
    std::optional<Games::SMAS::Cartridge> cart;

    // `demoFlagLeftSet`: SRAM's running-demo flag ($701FF2) set before power-on, as a session closed
    // during an attract demo leaves it (Boot::Init clears it, as CODE_00803B does).
    bool Boot(const std::string& packDir, std::shared_ptr<const Packs::Installed>& pack, bool demoFlagLeftSet = false) {
        ppu.AttachToBus(bus);
        apu.AttachToBus(bus);
        irq.AttachToBus(bus);
        input.AttachToBus(bus);
        hdma.AttachToBus(bus);
        dma.AttachToBus(bus);
        bus.AllocateSRAM(0x2000);
        if (demoFlagLeftSet) bus.Write8(0x701FF2, 0x01);
        std::string error;
        if (!assets.LoadAll(error)) {
            std::fprintf(stderr, "assets: %s (import the ROM first)\n", error.c_str());
            return false;
        }
        assets.MapOntoBus(bus);
        if (!packDir.empty()) {
            const std::optional<Packs::Pack> loaded = Packs::Load(packDir, error);
            if (loaded) pack = Packs::Installed::Install(*loaded, bus, error);
            if (!pack) {
                std::fprintf(stderr, "pack: %s\n", error.c_str());
                return false;
            }
        }
        auto provider = std::make_unique<Soup::Audio::SpcSongProvider>();
        const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine");
        if (!engine || !provider->LoadEngine(engine->data(), engine->size(), 0x0500)) return false;
        apu.SetSongProvider(std::move(provider));
        Games::SMAS::Cartridge::ShellAssets sa;
        sa.audio.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
        sa.audio.mainSamples = *assets.Find("SMAS_MainSamples");
        sa.audio.smb1MusicBank = *assets.Find("SMB1_MusicBank");
        sa.audio.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
        sa.audio.smb3LevelMusicBank = *assets.Find("SMB3_MusicBank_Level");
        sa.audio.smb3OverworldMusicBank = *assets.Find("SMB3_MusicBank_Overworld");
        sa.hasAudio = true;
        Games::SMAS::Boot::TitleScreenAssets& t = sa.titleScreen;
        const std::pair<const char*, std::pair<uint8_t*, size_t>> files[] = {
            {"SMAS_TitleScreenGFX_Section1", {t.titleScreenGfxSection1.data(), t.titleScreenGfxSection1.size()}},
            {"SMAS_TitleScreenGFX_Section2", {t.titleScreenGfxSection2.data(), t.titleScreenGfxSection2.size()}},
            {"SMAS_SplashScreenGFX", {t.splashScreenGfx.data(), t.splashScreenGfx.size()}},
            {"SMAS_TriangleTransitionalEffectGFX",
             {t.triangleTransitionalEffectGfx.data(), t.triangleTransitionalEffectGfx.size()}},
            {"SMAS_TriangleTransitionalEffectTilemap",
             {t.triangleTransitionalEffectTilemap.data(), t.triangleTransitionalEffectTilemap.size()}},
            {"SMAS_TitleScreenTilemap", {t.titleScreenTilemap.data(), t.titleScreenTilemap.size()}},
            {"SMAS_BoxArtGFX_Section1", {t.boxArtGfxSection1.data(), t.boxArtGfxSection1.size()}},
            {"SMAS_BoxArtGFX_Section2", {t.boxArtGfxSection2.data(), t.boxArtGfxSection2.size()}},
            {"SMAS_GameSelectScreenTilemap", {t.gameSelectScreenTilemap.data(), t.gameSelectScreenTilemap.size()}},
            {"SMAS_GameSelectScreenPalette", {t.gameSelectScreenPalette.data(), t.gameSelectScreenPalette.size()}},
            {"SMAS_TitleScreenPalette_Dark", {t.titleScreenPaletteDark.data(), t.titleScreenPaletteDark.size()}},
            {"SMAS_TitleScreenPalette_Light", {t.titleScreenPaletteLight.data(), t.titleScreenPaletteLight.size()}},
            {"SMAS_TitleScreenTextGFX", {t.titleScreenTextGfx.data(), t.titleScreenTextGfx.size()}},
            {"SMAS_FileSelectGFX", {t.fileSelectGfx.data(), t.fileSelectGfx.size()}},
        };
        for (const auto& [name, dest] : files) {
            if (!assets.CopyExact(name, dest.first, dest.second)) return false;
        }
        sa.hasTitleScreen = true;
        sa.hasPremadeSaveFileData =
            assets.CopyExact("SMAS_PremadeSaveFileData", sa.premadeSaveFileData.data(), sa.premadeSaveFileData.size());
        cart.emplace(bus, ppu, apu, input, irq, sa);
        cart->PowerOn();
        return sa.hasPremadeSaveFileData;
    }
};

void CheckTestStart(const std::string& packDir) {
    std::printf("\n-- the test start (Cartridge::StartTestLevel) --\n");
    std::string error;
    for (const auto& [spec, what] : {std::pair{"smb1", "a spec without a level"}, {"smb9:1-1", "an unknown game"},
                                     {"smb1:9-1", "a level the game does not have"},
                                     {"smb3:#FFFF", "a panel the catalogue does not have"}}) {
        error.clear();
        const bool refused = !Packs::ParsePlaySpec(spec, error);
        Check(refused && !error.empty(), std::string(what) + " is refused: " + error);
    }
    // The last case boots over SRAM a session closed during an attract demo left behind.
    for (const char* spec : {"smb1:1-1", "smb1:1-2", "smbll:1-1", "smbll:A-1", "smb2:1-1", "smb2:4-3", "smb3:1-1",
                             "smb3:#0204", "smb1:1-1 demo flag"}) {
        const bool demoFlag = std::string(spec).find(" demo flag") != std::string::npos;
        const std::string specText = demoFlag ? std::string(spec, std::strchr(spec, ' ')) : std::string(spec);
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec(specText, error);
        if (!request) {
            Check(false, std::string(spec) + " parses (" + error + ")");
            continue;
        }
        const bool withPack = !packDir.empty() && request->gameX2 == 2;
        auto rig = std::make_unique<TestRig>();
        std::shared_ptr<const Packs::Installed> pack;
        if (!rig->Boot(withPack ? packDir : "", pack, demoFlag)) {
            Check(false, std::string(spec) + ": the machine boots");
            continue;
        }
        Games::SMAS::Cartridge& cart = *rig->cart;
        auto frame = [&]() {
            if (pack) {
                Games::SMB1::Game::Options o;
                o.levelEntry = pack->SmbEntry(Packs::Game::Smb1);
                o.levelSource = pack->SmbSource(Packs::Game::Smb1);
                cart.Smb1().SetOptions(o);
            }
            cart.RunFrame();
        };
        frame(); // a frame of the shell, as the app's cartridge has had
        const std::vector<uint8_t> sramBefore(rig->bus.SRAMData(), rig->bus.SRAMData() + rig->bus.SRAMSize());
        cart.StartTestLevel(request->gameX2, request->start);
        bool right = cart.ActiveGameX2() == request->gameX2 && cart.Testing();
        int deaths = 0, firstKill = -1;
        for (int round = 0; round < 2 && right; ++round) {
            bool killed = false;
            int f = 0;
            for (; f < 4000 && !killed; ++f) {
                frame();
                right = right && cart.ActiveGameX2() == request->gameX2;
                killed = cart.KillForDeathLink();
            }
            if (round == 0) firstKill = f;
            for (int g = 0; g < 2000 && killed; ++g) {
                frame();
                bool died = false;
                for (const auto& r : cart.TakeTestResults()) died = died || r.result == Games::ForeignResult::Died;
                if (died) {
                    ++deaths;
                    break;
                }
            }
        }
        // Testing leaves SRAM as it found it: the launch's save-buffer bytes
        // and anything a game saves (simulated: a byte of file 1's chunk) are
        // put back when the testing ends -- here, the cartridge going away,
        // as the app's restart drops it.
        rig->bus.Write8(0x700100, static_cast<uint8_t>(rig->bus.Read8(0x700100) ^ 0x5A));
        const bool sramChanged =
            !std::equal(sramBefore.begin(), sramBefore.end(), rig->bus.SRAMData());
        const bool stillTesting = cart.Testing();
        rig->cart.reset();
        const bool sramBack = std::equal(sramBefore.begin(), sramBefore.end(), rig->bus.SRAMData());
        Check(sramChanged && sramBack, std::string(spec) + ": SRAM changed during the test and is back as it was after");
        std::string what = std::string(spec) + ": straight into the level (in control after " +
                           std::to_string(firstKill) + " frames), died twice, started again each time";
        if (withPack) what += ", from the pack (" + std::to_string(pack ? pack->Uses() : 0) + " area loads)";
        Check(right && deaths == 2 && stillTesting && (!withPack || (pack && pack->Uses() > 0)), what);
    }
}

// --music FILE.spc: a pack's music in SMB2 (docs/EDITOR_PLAN.md §8, E4
// step 4c), from the test start (smb2:1-1): a pack giving SMB2's 1-1 (level
// 0, sublevel 0) FILE, with the real engine and each frame's audio rendered
// (the engine, and so the replacement, only runs as audio is rendered). The
// area's own song ($0546) must be replaced while the player is in the
// level; the same start with the same pack and no music must end in the
// same state (all of WRAM after the same frames) -- the game cannot tell.
void CheckMusic(const std::string& spcPath) {
    std::printf("\n-- a pack's music in SMB2 --\n");
    std::FILE* in = std::fopen(spcPath.c_str(), "rb");
    if (!in) {
        Check(false, spcPath + " opens");
        return;
    }
    Packs::MusicFile file;
    file.name = "imported.spc";
    file.spc.resize(0x10200);
    file.spc.resize(std::fread(file.spc.data(), 1, file.spc.size(), in));
    std::fclose(in);
    struct Run {
        int replaced = 0, frames = 0;
        uint8_t song = 0, areaSong = 0;
        std::vector<uint8_t> wram;
    };
    auto play = [&](bool withMusic) {
        Run run;
        Packs::Pack source;
        source.id = source.name = "packcheck-music";
        if (withMusic) {
            source.musicFiles = {file};
            Packs::MusicChoice choice;
            choice.kind = Packs::MusicChoice::Kind::File;
            choice.file = file.name;
            source.areaMusic = {{Packs::Game::Smb2u, 0x0000, choice}};
        }
        const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_music").string();
        std::filesystem::remove_all(dir);
        std::string error;
        auto rig = std::make_unique<TestRig>();
        std::shared_ptr<const Packs::Installed> pack;
        if (!Packs::Save(source, dir, error) || !rig->Boot(dir, pack)) return run;
        auto* spc = dynamic_cast<Soup::Audio::SpcSongProvider*>(&rig->apu.SongProvider());
        Games::SMAS::Cartridge& cart = *rig->cart;
        std::vector<int16_t> audio;
        double carry = 0.0;
        auto frame = [&]() {
            Games::SMB2U::Game::Options o;
            o.areaMusic = pack->Smb2Music();
            cart.Smb2u().SetOptions(o);
            cart.RunFrame();
            carry += 32000.0 / 60.0988;
            const int n = static_cast<int>(carry);
            carry -= n;
            audio.resize(static_cast<size_t>(n) * 2);
            spc->RenderAudio(audio.data(), static_cast<size_t>(n), 32000);
            ++run.frames;
            if (spc->ReplacingSong()) {
                ++run.replaced;
                run.song = spc->ReplacingSong();
            }
        };
        frame();
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb2:1-1", error);
        cart.StartTestLevel(request->gameX2, request->start);
        for (int f = 0; f < 1200; ++f) frame();
        run.areaSong = rig->bus.Read8(0x7E0546);
        run.wram.assign(rig->bus.Wram(), rig->bus.Wram() + 0x20000);
        return run;
    };
    const Run a = play(true), b = play(false);
    char text[256];
    std::snprintf(text, sizeof text, "SMB2's 1-1: its song ($%02X) is replaced (song $%02X for %d of %d frames)", a.areaSong, a.song, a.replaced,
                  a.frames);
    Check(a.areaSong != 0 && a.song == a.areaSong && a.replaced > 300, text);
    int differ = 0;
    for (size_t i = 0; i < a.wram.size() && i < b.wram.size(); ++i) differ += a.wram[i] != b.wram[i] ? 1 : 0;
    std::snprintf(text, sizeof text, "the game cannot tell: without the music nothing is replaced (%d frames) and all of WRAM is the same "
                  "after the same %d frames (%d bytes differ)", b.replaced, b.frames, differ);
    Check(b.replaced == 0 && a.frames == b.frames && !a.wram.empty() && differ == 0, text);
}

// --content-ids [SMB3PACK]: a pack level started by its content ID
// (ForeignStart::packLevel, Packs::RequestForLevel), the way the Packs tab's
// Play and `--play level:<name>` start one. Each case boots a fresh machine,
// starts the request with the pack's options on the game, and reads one
// value on the frame the player is in control:
//  - SMB1 / The Lost Levels: a pack holds 1-1 in its slot and, in no slot, a
//    copy of it whose header timer is changed ($0715 is the header's timer
//    setting). Started by content ID it must play the copy; the same start
//    without packLevel (the control) must play the slot's 1-1.
//  - SMB3 (SMB3PACK, its slots dropped): started by content ID the level
//    pointer's bank ($1EBD, the "previous" copy the level keeps) must be in
//    the free banks; the control, with no slot to play, must read the
//    cartridge's.
struct ContentIdRun {
    bool inControl = false;
    uint8_t value = 0;
    int uses = 0;
};

ContentIdRun RunContentId(const Packs::Pack& source, int index, bool withPackLevel, uint32_t watch) {
    ContentIdRun out;
    auto rig = std::make_unique<TestRig>();
    std::shared_ptr<const Packs::Installed> pack;
    const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_cid").string();
    std::string error;
    std::filesystem::remove_all(dir);
    if (!Packs::Save(source, dir, error) || !rig->Boot(dir, pack)) {
        std::fprintf(stderr, "content ids: %s\n", error.c_str());
        return out;
    }
    std::optional<Games::ForeignRequest> request = Packs::RequestForLevel(rig->bus, source, index);
    if (!request) return out;
    if (!withPackLevel) request->start.packLevel = -1;
    Games::SMAS::Cartridge& cart = *rig->cart;
    auto frame = [&]() {
        Games::SMB1::Game::Options o1;
        o1.levelEntry = pack->SmbEntry(Packs::Game::Smb1);
        o1.levelSource = pack->SmbSource(Packs::Game::Smb1);
        cart.Smb1().SetOptions(o1);
        Games::SMBLL::Game::Options oll;
        oll.levelEntry = pack->SmbEntry(Packs::Game::Smbll);
        oll.levelSource = pack->SmbSource(Packs::Game::Smbll);
        cart.Smbll().SetOptions(oll);
        Games::SMB3::Game::Options o3;
        o3.levelSource = pack->Smb3Source();
        o3.levelIdentity = pack->Smb3Identity();
        cart.Smb3().SetOptions(o3);
        cart.RunFrame();
    };
    frame();
    cart.StartTestLevel(request->gameX2, request->start);
    for (int f = 0; f < 4000 && !out.inControl; ++f) {
        frame();
        if (cart.KillForDeathLink()) {
            out.inControl = true;
            out.value = rig->bus.Read8(0x7E0000 | watch);
        }
    }
    out.uses = pack->Uses();
    std::filesystem::remove_all(dir);
    return out;
}


// --campaign: a pack's SMB1 / The Lost Levels campaign played from game
// select (docs/EDITOR_PLAN.md, E5 step 4). Per game, a Replace campaign of
// three template levels told apart by their header's timer setting ($0715):
// world 1 (counts as 1) plays A then B, world "Q" (counts as 4) plays C,
// world 3 (counts as 6) plays A. Staged flagpoles must move the place on in
// that order -- the counters holding the world each counts as, the pack's
// level loading, "WORLD x-y" showing the place -- and the last wraps to the
// start. A game over's continue restarts the place's world; the pause menu's
// SAVE records the place in the file, and a fresh machine started from that
// file resumes there. The control: the same file without the campaign
// plays the cartridge's 1-1 (timer setting 1, nothing from the pack).
struct CampaignRig {
    std::unique_ptr<TestRig> rig;
    std::shared_ptr<const Packs::Installed> pack;
    Packs::Game game = Packs::Game::Smb1;
    bool campaignOn = true;
    uint8_t gameX2() const { return game == Packs::Game::Smbll ? 0x04 : 0x02; }
    void Frame(uint16_t pad) {
        rig->input.DebugSetState(0, pad);
        rig->input.DebugSetState(1, 0);
        Games::SMB1::Game::Options o1;
        Games::SMBLL::Game::Options oll;
        o1.levelEntry = pack->SmbEntry(Packs::Game::Smb1);
        o1.levelSource = pack->SmbSource(Packs::Game::Smb1);
        oll.levelEntry = pack->SmbEntry(Packs::Game::Smbll);
        oll.levelSource = pack->SmbSource(Packs::Game::Smbll);
        if (campaignOn) {
            o1.campaign = pack->SmbCampaign(Packs::Game::Smb1);
            oll.campaign = pack->SmbCampaign(Packs::Game::Smbll);
        }
        rig->cart->Smb1().SetOptions(o1);
        rig->cart->Smbll().SetOptions(oll);
        rig->cart->RunFrame();
    }
    uint8_t Ram(uint16_t a) const { return rig->bus.Read8(0x7E0000 | a); }
    void Poke(uint16_t a, uint8_t v) {
        if (game == Packs::Game::Smbll) rig->cart->Smbll().DebugPokeRam(a, v);
        else rig->cart->Smb1().DebugPokeRam(a, v);
    }
    bool InLevel() const { return Ram(0x0770) == 0x01 && Ram(0x0772) == 0x03 && Ram(0x000F) == 0x08; }
    bool WaitInLevel(int limit) {
        for (int f = 0; f < limit; ++f) {
            if (InLevel()) return true;
            Frame(0);
        }
        return false;
    }
    void Tap(uint16_t pad, int frames) {
        for (int f = 0; f < frames; ++f) Frame(f < 4 ? pad : 0);
    }
    // From game select: world and level as picked there, then Start on the title.
    bool Launch(uint8_t world, uint8_t level) {
        rig->bus.Write8(0x70000E, 0x00); // file 1
        rig->cart->DebugLaunchFromGameSelect(gameX2(), world, level);
        for (int f = 0; f < 1500 && Ram(0x0770) == 0x00; ++f) Frame((f % 40) < 3 ? Soup::Input::kStart : 0);
        return WaitInLevel(2000);
    }
    struct Place {
        bool in = false;
        int world = 0, level = 0;
    };
    Place Where() const {
        if (game == Packs::Game::Smbll) {
            const auto p = rig->cart->Smbll().DebugCampaignPlace();
            return {p.in, p.world, p.level};
        }
        const auto p = rig->cart->Smb1().DebugCampaignPlace();
        return {p.in, p.world, p.level};
    }
    // The flagpole walk's last frame, staged: on to the next level.
    bool Flagpole() {
        Poke(0x000F, 0x05);
        Poke(0x0746, 0x05);
        for (int f = 0; f < 5; ++f) Frame(0);
        return WaitInLevel(2500);
    }
    // The status bar's "WORLD w-l" tiles (BG3 at VRAM $5872: blank, world+1, '-', level+1).
    std::pair<int, int> Shown() const {
        const uint8_t* vram = rig->ppu.DebugVRAM();
        return {vram[0x5873 * 2], vram[0x5875 * 2]};
    }
};

void CheckCampaign() {
    std::printf("\n-- SMB1 / The Lost Levels campaigns --\n");
    std::string error;
    Assets::AssetStore assets("Assets");
    Soup::Bus bus;
    if (!assets.LoadAll(error)) {
        Check(false, "the assets load (" + error + ")");
        return;
    }
    assets.MapOntoBus(bus);
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        const std::string name = Packs::GameName(game);
        Packs::Pack pack;
        pack.id = "packcheck-campaign";
        for (const char* level : {"A", "B", "C"}) {
            std::optional<Packs::Level> t = Packs::SmbTemplateLevel(bus, game, level);
            if (!t) {
                Check(false, name + ": the template level");
                return;
            }
            // Timer setting 1, 2, 3: which level is which, read at $0715.
            t->smbAreas[0].objects[0] = static_cast<uint8_t>((t->smbAreas[0].objects[0] & 0x3F) | ((level[0] - 'A' + 1) << 6));
            pack.levels.push_back(std::move(*t));
        }
        Packs::Campaign c;
        c.game = game;
        auto own = [](const char* n) { return Packs::CampaignLevel{Packs::CampaignLevel::Kind::Pack, 0, 0, n}; };
        c.worlds.push_back({"", 0, false, {own("A"), own("B")}});
        c.worlds.push_back({"Q", 3, false, {own("C")}});
        c.worlds.push_back({"", 5, false, {own("A")}});
        pack.campaigns = {c};
        const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_campaign").string();
        std::filesystem::remove_all(dir);
        if (!Packs::Save(pack, dir, error)) {
            Check(false, name + ": the pack saves (" + error + ")");
            return;
        }
        auto boot = [&](CampaignRig& r, const std::vector<uint8_t>* sram) {
            r.rig = std::make_unique<TestRig>();
            r.game = game;
            if (!r.rig->Boot(dir, r.pack)) return false;
            if (sram) {
                for (size_t i = 0; i < sram->size(); ++i) r.rig->bus.Write8(0x700000 + static_cast<uint32_t>(i), (*sram)[i]);
            }
            return true;
        };
        CampaignRig r;
        if (!boot(r, nullptr)) {
            Check(false, name + ": boot");
            continue;
        }
        const bool started = r.Launch(0, 0);
        auto [w, l] = r.Shown();
        CampaignRig::Place at = r.Where();
        char what[300];
        std::snprintf(what, sizeof what,
                      "%s: a new game starts in the campaign's 1-1, pack level A (timer setting %u, world counter %u, "
                      "%d pack loads), WORLD %d-%d",
                      name.c_str(), r.Ram(0x0715), r.Ram(0x075F), r.pack->Uses(), w, l);
        Check(started && at.in && at.world == 0 && at.level == 0 && r.Ram(0x0715) == 1 && r.Ram(0x075F) == 0 &&
                  r.pack->Uses() > 0 && w == 1 && l == 1,
              what);

        // The flagpoles: A -> B -> C (world Q, counting as 4) -> A (world 3,
        // counting as 6) -> back to the start.
        struct Step {
            int world, level, timer, counter, shownWorld, shownLevel;
        };
        const Step steps[] = {{0, 1, 2, 0, 1, 2}, {1, 0, 3, 3, 26, 1}, {2, 0, 1, 5, 3, 1}, {0, 0, 1, 0, 1, 1}};
        for (const Step& s : steps) {
            const bool in = r.Flagpole();
            at = r.Where();
            std::tie(w, l) = r.Shown();
            std::snprintf(what, sizeof what,
                          "%s: the flagpole moves on to campaign world %d level %d (place %d-%d, timer setting %u, world "
                          "counter %u, WORLD %d-%d)",
                          name.c_str(), s.world + 1, s.level + 1, at.world + 1, at.level + 1, r.Ram(0x0715), r.Ram(0x075F), w, l);
            Check(in && at.in && at.world == s.world && at.level == s.level && r.Ram(0x0715) == s.timer &&
                      r.Ram(0x075F) == s.counter && w == s.shownWorld && l == s.shownLevel,
                  what);
        }

        // Into world Q's C, then a game over: the continue restarts world Q.
        r.Flagpole();
        r.Flagpole(); // world 1's B, then world Q's C
        r.Poke(0x075A, 0x00); // the last life
        if (game == Packs::Game::Smbll) r.rig->cart->Smbll().KillForDeathLink();
        else r.rig->cart->Smb1().KillForDeathLink();
        for (int f = 0; f < 600 && r.Ram(0x0770) != 0x03; ++f) r.Frame(0); // the game-over screen
        const bool gameOver = r.Ram(0x0770) == 0x03;
        for (int f = 0; f < 600 && !r.InLevel(); ++f) r.Frame((f % 40) < 3 ? Soup::Input::kStart : 0); // CONTINUE
        at = r.Where();
        std::snprintf(what, sizeof what, "%s: a game over in world Q continues there (place %d-%d, timer setting %u)",
                      name.c_str(), at.world + 1, at.level + 1, r.Ram(0x0715));
        Check(gameOver && r.InLevel() && at.in && at.world == 1 && at.level == 0 && r.Ram(0x0715) == 3, what);

        // On to world 1's B (Q -> world 3 -> world 1's A -> B), then pause,
        // SAVE: the file records the place. Game select's pick of the file's
        // world alone would start world 1's A, so B can only come from it.
        r.Flagpole();
        r.Flagpole();
        r.Flagpole();
        r.Tap(0, 30);
        r.Tap(Soup::Input::kStart, 90);
        r.Tap(Soup::Input::kDown, 20);
        r.Tap(Soup::Input::kStart, 90);
        const uint32_t section = 0x700800 + (game == Packs::Game::Smbll ? 0x20 : 0x10);
        std::snprintf(what, sizeof what, "%s: SAVE records the place in the file's section (valid %u, in %u, world %u, level %u)",
                      name.c_str(), r.rig->bus.Read8(section + 4), r.rig->bus.Read8(section + 5), r.rig->bus.Read8(section + 6),
                      r.rig->bus.Read8(section + 7));
        Check(r.rig->bus.Read8(section + 4) == 1 && r.rig->bus.Read8(section + 5) == 1 && r.rig->bus.Read8(section + 6) == 0 &&
                  r.rig->bus.Read8(section + 7) == 1,
              what);
        std::vector<uint8_t> sram(0x2000);
        for (size_t i = 0; i < sram.size(); ++i) sram[i] = r.rig->bus.Read8(0x700000 + static_cast<uint32_t>(i));
        const uint8_t savedWorld = r.rig->bus.Read8(0x700010 + r.rig->bus.Read16(0x700004));

        // A fresh machine from that file: game select's pick is the file's
        // world, so the saved place resumes.
        CampaignRig again;
        const bool resumed = boot(again, &sram) && again.Launch(savedWorld, 0);
        at = again.Where();
        std::snprintf(what, sizeof what,
                      "%s: a fresh machine resumes the file at world 1's B (file world byte %u; place %d-%d, timer setting %u)",
                      name.c_str(), savedWorld, at.world + 1, at.level + 1, again.Ram(0x0715));
        Check(resumed && at.in && at.world == 0 && at.level == 1 && again.Ram(0x0715) == 2, what);

        // The control: no campaign, the cartridge's 1-1.
        CampaignRig control;
        const bool controlOk = boot(control, nullptr);
        control.campaignOn = false;
        const bool plain = controlOk && control.Launch(0, 0);
        std::snprintf(what, sizeof what, "%s: without the campaign the same start plays the cartridge's 1-1 (timer setting %u, %d pack loads)",
                      name.c_str(), control.Ram(0x0715), control.pack ? control.pack->Uses() : -1);
        Check(plain && !control.Where().in && control.Ram(0x0715) == 1 && control.pack->Uses() == 0, what);
        std::filesystem::remove_all(dir);
    }

    // A warp: a pack level with an enterable pipe (column 4, its top at
    // row 8), the warp zone switched on ($06D6) and the player dropped on
    // the pipe's middle holding Down. SMB1's left pipe in world 1 and The
    // Lost Levels' $02 both lead to world 4 -- the campaign's fourth world
    // (pack level C, timer setting 3, counting as 4).
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        const std::string name = Packs::GameName(game);
        Packs::Pack pack;
        pack.id = "packcheck-campaign-warp";
        std::optional<Packs::Level> pipe = Packs::SmbTemplateLevel(bus, game, "Pipe");
        std::string why;
        std::optional<Packs::SmbAreaData> data = pipe ? Packs::DecodeSmbArea(pipe->smbAreas[0], why) : std::nullopt;
        bool placed = false;
        for (const Packs::SmbObjectKind& kind : Packs::SmbObjectPalette(game)) {
            if (!data || placed || kind.name.rfind("Pipe (enterable)", 0) != 0) continue;
            Packs::SmbObject o = kind.object;
            Packs::SmbPlace(o, 4, 8);
            Packs::SmbSetLength(o, 3);
            data->objects.push_back(o);
            data->Repage();
            pipe->smbAreas[0].objects = data->ObjectBytes();
            placed = true;
        }
        if (!placed) {
            Check(false, name + ": a pack level with an enterable pipe");
            continue;
        }
        pack.levels.push_back(*pipe);
        for (const char* level : {"A", "B", "C"}) {
            std::optional<Packs::Level> t = Packs::SmbTemplateLevel(bus, game, level);
            t->smbAreas[0].objects[0] = static_cast<uint8_t>((t->smbAreas[0].objects[0] & 0x3F) | ((level[0] - 'A' + 1) << 6));
            pack.levels.push_back(std::move(*t));
        }
        Packs::Campaign c;
        c.game = game;
        auto own = [](const char* n) { return Packs::CampaignLevel{Packs::CampaignLevel::Kind::Pack, 0, 0, n}; };
        c.worlds.push_back({"", 0, false, {own("Pipe")}});
        c.worlds.push_back({"", 1, false, {own("A")}});
        c.worlds.push_back({"", 2, false, {own("B")}});
        c.worlds.push_back({"", 3, false, {own("C")}});
        pack.campaigns = {c};
        const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_campaign_warp").string();
        std::filesystem::remove_all(dir);
        CampaignRig r;
        r.rig = std::make_unique<TestRig>();
        r.game = game;
        if (!Packs::Save(pack, dir, error) || !r.rig->Boot(dir, r.pack) || !r.Launch(0, 0)) {
            Check(false, name + ": the warp campaign starts");
            continue;
        }
        r.Poke(0x0219, 0x48); // X: the pipe's middle (columns 4-5)
        r.Poke(0x0237, 0x30); // Y: above it
        r.Poke(0x00A0, 0x00);
        for (int f = 0; f < 60; ++f) r.Frame(0); // landed on its top
        r.Poke(0x06D6, game == Packs::Game::Smbll ? 0x02 : 0x01); // the warp zone on
        int f = 0;
        for (; f < 120 && r.Ram(0x000F) != 0x03; ++f) r.Frame(Soup::Input::kDown); // into the pipe (player state 3)
        const bool intoPipe = r.Ram(0x000F) == 0x03;
        const bool in = r.WaitInLevel(3000);
        const CampaignRig::Place at = r.Where();
        char what[260];
        std::snprintf(what, sizeof what,
                      "%s: a warp to world 4 goes to the campaign's fourth world (into the pipe: %s; place %d-%d, timer "
                      "setting %u, world counter %u)",
                      name.c_str(), intoPipe ? "yes" : "no", at.world + 1, at.level + 1, r.Ram(0x0715), r.Ram(0x075F));
        Check(intoPipe && in && at.in && at.world == 3 && at.level == 0 && r.Ram(0x0715) == 3 && r.Ram(0x075F) == 3, what);
        std::filesystem::remove_all(dir);
    }

    // E5's done-when: an Add campaign's first world follows the cartridge's
    // last castle -- SMB1's 8-4, The Lost Levels' D-4 -- where the cartridge
    // goes on into SMB1's second quest or, after D-4, back to the shell. Both
    // are staged at the ending's menu (below): the campaign's world (pack
    // level A, timer setting 1) must play, out of the second quest / hard
    // mode, shown as world 9 / E. The control, no campaign: SMB1 starts its
    // second quest at 1-1, and The Lost Levels' menu does not hand back to
    // the cutscene. And an Add campaign's new game is the cartridge's own
    // 1-1, nothing from the pack.
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        const std::string name = Packs::GameName(game);
        Packs::Pack pack;
        pack.id = "packcheck-campaign-add";
        std::optional<Packs::Level> a = Packs::SmbTemplateLevel(bus, game, "A");
        a->smbAreas[0].objects[0] = static_cast<uint8_t>((a->smbAreas[0].objects[0] & 0x3F) | 0x40); // timer setting 1
        pack.levels = {*a};
        Packs::Campaign c;
        c.game = game;
        c.mode = Packs::CampaignMode::Add;
        c.worlds.push_back({"", 2, false, {{Packs::CampaignLevel::Kind::Pack, 0, 0, "A"}}});
        pack.campaigns = {c};
        const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_campaign_add").string();
        std::filesystem::remove_all(dir);
        if (!Packs::Save(pack, dir, error)) {
            Check(false, name + ": the Add pack saves");
            continue;
        }
        const bool smbll = game == Packs::Game::Smbll;
        const uint8_t lastWorld = smbll ? 12 : 7;
        for (const bool withCampaign : {true, false}) {
            CampaignRig r;
            r.rig = std::make_unique<TestRig>();
            r.game = game;
            r.campaignOn = withCampaign;
            if (!r.rig->Boot(dir, r.pack)) {
                Check(false, name + ": boot");
                continue;
            }
            if (withCampaign) {
                CampaignRig fresh;
                fresh.rig = std::make_unique<TestRig>();
                fresh.game = game;
                const bool started = fresh.rig->Boot(dir, fresh.pack) && fresh.Launch(0, 0);
                char what[200];
                std::snprintf(what, sizeof what, "%s: an Add campaign's new game is the cartridge's 1-1 (in the campaign: %s, %d pack loads)",
                              name.c_str(), fresh.Where().in ? "yes" : "no", fresh.pack->Uses());
                Check(started && !fresh.Where().in && fresh.pack->Uses() == 0 && fresh.Ram(0x075F) == 0, what);
            }
            const bool started = r.Launch(lastWorld, 3); // the last castle
            const uint8_t launchedWorld = r.Ram(0x075F), launchedLevel = r.Ram(0x075C);
            // Staged where the ending's menu leaves the cutscene (its own
            // steps wait for the sound ports to fall quiet, which only the
            // ending's silence gives): SMB1 at state $0C with $1680 = $80 and
            // RestartInHardMode's world 1 and second quest; The Lost Levels
            // runs the menu's opening (state $0D, CODE_0E819D, where its Add
            // hook is) and then what state $0E sets, state $0A and $1680's
            // bit 7.
            r.Poke(0x0770, 0x02);
            uint8_t menuFlag = 0;
            if (smbll) {
                r.Poke(0x0EC4, 0x01); // the final castle: Peach's table
                r.Poke(0x0772, 0x0D);
                for (int k = 0; k < 60 && r.Ram(0x0772) == 0x0D; ++k) r.Frame(0);
                menuFlag = r.Ram(0x1680);
                r.Poke(0x0772, 0x0A);
                r.Poke(0x1680, static_cast<uint8_t>(menuFlag | 0x80));
            } else {
                r.Poke(0x075F, 0x00);
                r.Poke(0x07FC, 0x01);
                r.Poke(0x1680, 0x80);
                r.Poke(0x0772, 0x0C);
            }
            // The Lost Levels' menu is open: Start, CONTINUE.
            int f = 0;
            for (; f < 3000 && !(r.Ram(0x0770) == 0x01 && r.InLevel()); ++f) {
                r.Frame(smbll && (f % 60) < 3 ? Soup::Input::kStart : 0);
            }
            const CampaignRig::Place at = r.Where();
            auto [w, l] = r.Shown();
            char what[300];
            if (withCampaign) {
                std::snprintf(what, sizeof what,
                              "%s: after %s (launched at %u-%u), the Add campaign's first world plays (menu flag $%02X; place %d-%d %s, timer "
                              "setting %u, world counter %u, second quest/hard %u, WORLD tile %d-%d) after %d frames",
                              name.c_str(), smbll ? "D-4" : "8-4", launchedWorld + 1, launchedLevel + 1, menuFlag, at.world + 1, at.level + 1, at.in ? "in" : "out",
                              r.Ram(0x0715), r.Ram(0x075F), r.Ram(smbll ? 0x07FB : 0x07FC), w, l, f);
                Check(started && r.InLevel() && at.in && at.world == 0 && at.level == 0 && r.Ram(0x0715) == 1 &&
                          r.Ram(0x075F) == 2 && r.Ram(smbll ? 0x07FB : 0x07FC) == 0 && w == (smbll ? 14 : 9) && l == 1 &&
                          r.pack->Uses() > 0 && (!smbll || menuFlag == 0x10),
                      what);
            } else if (smbll) {
                // The cartridge leaves $1680 alone after D-4, so the menu
                // hands back to the shell rather than to the cutscene.
                std::snprintf(what, sizeof what, "%s: without it, D-4's ending menu does not hand back to the cutscene (menu flag $%02X)",
                              name.c_str(), menuFlag);
                Check(started && menuFlag != 0x10, what);
            } else {
                std::snprintf(what, sizeof what,
                              "%s: without it, 8-4's ending starts the second quest at 1-1 (world counter %u, second quest "
                              "flag %u, %d pack loads)",
                              name.c_str(), r.Ram(0x075F), r.Ram(0x07FC), r.pack->Uses());
                Check(started && r.InLevel() && r.Ram(0x075F) == 0 && r.Ram(0x07FC) == 1 && r.pack->Uses() == 0, what);
            }
        }
        std::filesystem::remove_all(dir);
    }

    // Step 1's warp fix (Options::levelEntry re-read after a warp): no
    // campaign, a pack level with an enterable pipe slotted in 1-1 and pack
    // level C (timer setting 3) in 4-1; the warp to world 4 must start C,
    // not the cartridge's 4-1.
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        const std::string name = Packs::GameName(game);
        Packs::Pack pack;
        pack.id = "packcheck-warp-slot";
        std::optional<Packs::Level> pipe = Packs::SmbTemplateLevel(bus, game, "Pipe");
        std::optional<Packs::Level> cl = Packs::SmbTemplateLevel(bus, game, "C");
        std::string why;
        std::optional<Packs::SmbAreaData> data = pipe ? Packs::DecodeSmbArea(pipe->smbAreas[0], why) : std::nullopt;
        for (const Packs::SmbObjectKind& kind : Packs::SmbObjectPalette(game)) {
            if (!data || kind.name.rfind("Pipe (enterable)", 0) != 0) continue;
            Packs::SmbObject o = kind.object;
            Packs::SmbPlace(o, 4, 8);
            Packs::SmbSetLength(o, 3);
            data->objects.push_back(o);
            data->Repage();
            pipe->smbAreas[0].objects = data->ObjectBytes();
            break;
        }
        cl->smbAreas[0].objects[0] = static_cast<uint8_t>((cl->smbAreas[0].objects[0] & 0x3F) | 0xC0);
        pack.levels = {*pipe, *cl};
        const std::optional<uint8_t> fourOne = Packs::SmbLevelIndexOfShown(bus, game, 3, 0);
        pack.slots = {{game, Packs::SmbSlot(0, 0), "Pipe"}, {game, Packs::SmbSlot(3, fourOne.value_or(0)), "C"}};
        const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_warp_slot").string();
        std::filesystem::remove_all(dir);
        CampaignRig r;
        r.rig = std::make_unique<TestRig>();
        r.game = game;
        r.campaignOn = false;
        if (!Packs::Save(pack, dir, error) || !r.rig->Boot(dir, r.pack) || !r.Launch(0, 0)) {
            Check(false, name + ": the warp-slot pack starts");
            continue;
        }
        r.Poke(0x0219, 0x48);
        r.Poke(0x0237, 0x30);
        r.Poke(0x00A0, 0x00);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        r.Poke(0x06D6, game == Packs::Game::Smbll ? 0x02 : 0x01);
        for (int f = 0; f < 120 && r.Ram(0x000F) != 0x03; ++f) r.Frame(Soup::Input::kDown);
        const bool in = r.WaitInLevel(3000);
        char what[200];
        std::snprintf(what, sizeof what, "%s: a warp to world 4 starts the pack's level slotted in 4-1 (world counter %u, timer setting %u)",
                      name.c_str(), r.Ram(0x075F), r.Ram(0x0715));
        Check(in && r.Ram(0x075F) == 3 && r.Ram(0x0715) == 3, what);
        std::filesystem::remove_all(dir);
    }

    // A castle's end: a pack castle (the template with an axe over its
    // ground, timer setting 3), the player dropped onto the axe, in a world
    // counting as 2 (Toad's whole cutscene) and in one counting as 8 (Peach's
    // table, from its last state); either way the campaign's next world (pack
    // level A, timer setting 1) follows.
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        for (const uint8_t countsAs : {uint8_t{1}, uint8_t{7}}) {
            const std::string name = Packs::GameName(game);
            Packs::Pack pack;
            pack.id = "packcheck-campaign-castle";
            std::optional<Packs::Level> castle = Packs::SmbTemplateLevel(bus, game, "Castle");
            std::optional<Packs::Level> a = Packs::SmbTemplateLevel(bus, game, "A");
            std::string why;
            std::optional<Packs::SmbAreaData> data = castle ? Packs::DecodeSmbArea(castle->smbAreas[0], why) : std::nullopt;
            bool placed = false;
            for (const Packs::SmbObjectKind& kind : Packs::SmbObjectPalette(game)) {
                if (!data || placed || kind.name != "Axe") continue;
                Packs::SmbObject axe = kind.object;
                Packs::SmbPlace(axe, 6, 0); // column 6 of the first screen
                // The template's flagpole goes: the axe is this level's end.
                std::erase_if(data->objects, [](const Packs::SmbObject& o) { return o.Row() == 0x0D && o.b[1] == 0x41; });
                data->objects.push_back(axe);
                data->Repage();
                castle->smbAreas[0].objects = data->ObjectBytes();
                placed = true;
            }
            if (!placed || !a) {
                Check(false, name + ": a pack castle with an axe");
                continue;
            }
            castle->smbAreas[0].objects[0] = static_cast<uint8_t>((castle->smbAreas[0].objects[0] & 0x3F) | 0xC0); // timer setting 3
            a->smbAreas[0].objects[0] = static_cast<uint8_t>((a->smbAreas[0].objects[0] & 0x3F) | 0x40);           // timer setting 1
            pack.levels = {*castle, *a};
            Packs::Campaign c;
            c.game = game;
            c.worlds.push_back({"", countsAs, false, {{Packs::CampaignLevel::Kind::Pack, 0, 0, "Castle"}}});
            c.worlds.push_back({"", 2, false, {{Packs::CampaignLevel::Kind::Pack, 0, 0, "A"}}});
            pack.campaigns = {c};
            const std::string dir = (std::filesystem::temp_directory_path() / "smas_packcheck_campaign_castle").string();
            std::filesystem::remove_all(dir);
            CampaignRig r;
            r.rig = std::make_unique<TestRig>();
            r.game = game;
            if (!Packs::Save(pack, dir, error) || !r.rig->Boot(dir, r.pack) || !r.Launch(0, 0)) {
                Check(false, name + ": the castle campaign starts");
                continue;
            }
            const uint8_t startTimer = r.Ram(0x0715), startCounter = r.Ram(0x075F);
            // The axe takes a player landing on it (CODE_03E3CC): dropped from
            // above it, he does -- the cutscene ($0770 = 2).
            r.Poke(0x0219, 0x62); // X, over column 6
            r.Poke(0x0237, 0x30); // Y, above row 6
            r.Poke(0x00A0, 0x00); // falling from rest
            int f = 0;
            for (; f < 600 && r.Ram(0x0770) != 0x02; ++f) r.Frame(0);
            const bool cutscene = r.Ram(0x0770) == 0x02;
            // Peach's table, from its last state: the ending's own steps need
            // 8-4's last room under them (a castle shaped otherwise loses its
            // floor to the ending's picture), so a world counting as 8 is
            // taken straight to Cutscene_Finish (state $0C, its timer $07B1
            // run out) -- the place's step is what is checked.
            if (countsAs == 7 && cutscene) {
                r.Poke(0x0772, 0x0C);
                r.Poke(0x07B1, 0x00);
            }
            // Through it into the next level.
            int g = 0;
            for (; g < 12000 && !(r.Ram(0x0770) == 0x01 && r.InLevel()); ++g) r.Frame(0);
            const CampaignRig::Place at = r.Where();
            char what[300];
            std::snprintf(what, sizeof what,
                          "%s: a pack castle counting as world %u (timer setting %u, world counter %u) -- its axe after %d "
                          "frames, the cutscene, then campaign world 2's A after %d more (place %d-%d, timer setting %u, "
                          "world counter %u)",
                          name.c_str(), countsAs + 1, startTimer, startCounter, f, g, at.world + 1, at.level + 1, r.Ram(0x0715),
                          r.Ram(0x075F));
            Check(startTimer == 3 && startCounter == countsAs && cutscene && r.InLevel() && at.in && at.world == 1 &&
                      at.level == 0 && r.Ram(0x0715) == 1 && r.Ram(0x075F) == 2,
                  what);
            std::filesystem::remove_all(dir);
        }
    }
}

void CheckContentIds(const std::string& smb3PackDir) {
    std::printf("\n-- pack levels by content ID --\n");
    std::string error;
    Assets::AssetStore assets("Assets");
    Soup::Bus bus;
    if (!assets.LoadAll(error)) {
        Check(false, "the assets load (" + error + ")");
        return;
    }
    assets.MapOntoBus(bus);
    for (Packs::Game game : {Packs::Game::Smb1, Packs::Game::Smbll}) {
        std::optional<Packs::Level> home = Packs::SmbVanillaLevel(bus, game, 0, 0, "1-1");
        if (!home) {
            Check(false, std::string(Packs::GameName(game)) + "'s 1-1 reads off the cartridge");
            continue;
        }
        Packs::Level copy = *home;
        copy.name = "1-1, another timer";
        for (Packs::SmbArea& area : copy.smbAreas) area.objects[0] ^= 0xC0; // bits 6-7: the timer setting
        Packs::Pack pack;
        pack.id = "packcheck-content-ids";
        pack.levels = {*home, copy};
        pack.slots = {{game, Packs::SmbSlot(0, 0), "1-1"}};
        const std::optional<Games::ForeignRequest> request = Packs::RequestForLevel(bus, pack, 1);
        Check(request && request->start.packLevel == 1 && request->start.world == 0 && request->start.level == 0,
              std::string(Packs::GameName(game)) + ": a level in no slot starts in 1-1, by its content ID");
        const ContentIdRun byId = RunContentId(pack, 1, true, 0x0715);
        const ContentIdRun control = RunContentId(pack, 1, false, 0x0715);
        const uint8_t expected = static_cast<uint8_t>((copy.smbAreas[0].objects[0] >> 6) & 3);
        char what[220];
        std::snprintf(what, sizeof what,
                      "%s: by content ID it plays the copy (timer setting %u, %d area loads from the pack); "
                      "without, the slot's 1-1 (%u)",
                      Packs::GameName(game), byId.value, byId.uses, control.value);
        Check(byId.inControl && control.inControl && byId.value == expected && control.value != expected &&
                  byId.uses > 0,
              what);
    }
    if (smb3PackDir.empty()) return;
    std::optional<Packs::Pack> smb3 = Packs::Load(smb3PackDir, error);
    if (!smb3 || smb3->levels.empty() || smb3->levels[0].game != Packs::Game::Smb3) {
        Check(false, "SMB3PACK is a pack of SMB3 levels (" + error + ")");
        return;
    }
    smb3->slots.clear(); // no slot plays anything: only a content ID can
    const ContentIdRun byId = RunContentId(*smb3, 0, true, 0x1EBD);
    const ContentIdRun control = RunContentId(*smb3, 0, false, 0x1EBD);
    char what[220];
    std::snprintf(what, sizeof what,
                  "SMB3: by content ID the level is the pack's (bank $%02X, %d loads); without, the cartridge's "
                  "(bank $%02X)",
                  byId.value, byId.uses, control.value);
    Check(byId.inControl && control.inControl && byId.value >= Packs::Layout::kFirstBank &&
              byId.value <= Packs::Layout::kLastBank && control.value < Packs::Layout::kFirstBank && byId.uses > 0 &&
              control.uses == 0,
          what);
}

} // namespace

int main(int argc, char** argv) {
    bool io = false, maps = false, layout = false, testStart = false, library = false, saveSets = false, contentIds = false,
         campaign = false, exgfx = false;
    std::string testPack, contentIdsSmb3, musicFile;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--io") == 0) io = true;
        else if (std::strcmp(argv[i], "--maps") == 0) maps = true;
        else if (std::strcmp(argv[i], "--layout") == 0) layout = true;
        else if (std::strcmp(argv[i], "--library") == 0) library = true;
        else if (std::strcmp(argv[i], "--save-sets") == 0) saveSets = true;
        else if (std::strcmp(argv[i], "--campaign") == 0) campaign = true;
        else if (std::strcmp(argv[i], "--exgfx") == 0) exgfx = true;
        else if (std::strcmp(argv[i], "--content-ids") == 0) {
            contentIds = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') contentIdsSmb3 = argv[++i];
        }
        else if (std::strcmp(argv[i], "--music") == 0 && i + 1 < argc) musicFile = argv[++i];
        else if (std::strcmp(argv[i], "--test-start") == 0) {
            testStart = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') testPack = argv[++i];
        }
        else if (std::strcmp(argv[i], "--make-vanilla") == 0 && i + 1 < argc) {
            const std::string dir = argv[++i];
            const bool tamper = i + 1 < argc && std::strcmp(argv[i + 1], "--tamper") == 0;
            return MakeVanilla(dir, tamper);
        }
        else {
            std::fprintf(stderr, "unknown argument %s (see the comment at the top of Tools/PackCheck/main.cpp)\n",
                         argv[i]);
            return 2;
        }
    }
    if (!io && !maps && !layout && !testStart && !library && !saveSets && !contentIds && !campaign && !exgfx && musicFile.empty()) {
        io = maps = layout = library = saveSets = contentIds = campaign = exgfx = true;
    }
    if (io) CheckIo();
    if (maps) CheckMaps();
    if (layout) CheckLayout();
    if (library) CheckLibrary();
    if (saveSets) CheckSaveSets();
    if (contentIds) CheckContentIds(contentIdsSmb3);
    if (campaign) CheckCampaign();
    if (exgfx) CheckExGfx();
    if (testStart) CheckTestStart(testPack);
    if (!musicFile.empty()) CheckMusic(musicFile);
    std::printf("\nPACKCHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
