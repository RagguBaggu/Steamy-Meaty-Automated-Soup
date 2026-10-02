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
#include "Packs/Layout.h"
#include "Packs/Library.h"
#include "Packs/MapOverlay.h"
#include "Packs/MapProgress.h"
#include "Packs/Pack.h"
#include "Packs/PlaySpec.h"
#include "Packs/Runtime.h"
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
    p.levels = {a, b};
    p.slots = {{Packs::Game::Smb1, Packs::SmbSlot(0, 0), "Grassy Start"}, {Packs::Game::Smb3, 0x0204, "Castle"}};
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
    p.campaigns = {campaign};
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

    // A truncated content.bin is refused, not half-read.
    const auto content = dir / "content.bin";
    const auto size = std::filesystem::file_size(content);
    std::filesystem::resize_file(content, size - 100);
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
        Packs::Pack twice = pack;
        twice.campaigns.push_back(pack.campaigns[0]);
        Packs::Save(twice, dir, error);
        error.clear();
        refused = !Packs::Load(dir, error);
        Check(refused, "two campaigns for one game are refused: " + error);
    }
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
    Check(firstByte(dir / "file1.sav") == 0xA1 && firstByte(one / "file1custom.sav") == 0xB2 &&
              firstByte(two / "file1custom.sav") == 0xC3 && !std::filesystem::exists(dir / "file1custom.sav"),
          "on disk: file1.sav is Normal's, each pack's are in " + one.parent_path().filename().string() + "/" +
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
    bool io = false, maps = false, layout = false, testStart = false, library = false, saveSets = false, contentIds = false;
    std::string testPack, contentIdsSmb3, musicFile;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--io") == 0) io = true;
        else if (std::strcmp(argv[i], "--maps") == 0) maps = true;
        else if (std::strcmp(argv[i], "--layout") == 0) layout = true;
        else if (std::strcmp(argv[i], "--library") == 0) library = true;
        else if (std::strcmp(argv[i], "--save-sets") == 0) saveSets = true;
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
    if (!io && !maps && !layout && !testStart && !library && !saveSets && !contentIds && musicFile.empty()) {
        io = maps = layout = library = saveSets = contentIds = true;
    }
    if (io) CheckIo();
    if (maps) CheckMaps();
    if (layout) CheckLayout();
    if (library) CheckLibrary();
    if (saveSets) CheckSaveSets();
    if (contentIds) CheckContentIds(contentIdsSmb3);
    if (testStart) CheckTestStart(testPack);
    if (!musicFile.empty()) CheckMusic(musicFile);
    std::printf("\nPACKCHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
