// SmbAreaCheck: E5 step 1's checks (docs/EDITOR_PLAN.md §14, "E5, step 1"),
// the SMB1 / The Lost Levels area codec (Packs/SmbArea.h).
//
// Every area each game's level table and its areas' $xE entries reach (in
// the worlds they apply in), read off the cartridge as a pack copies it
// (Packs::SmbVanillaArea), and:
//   1. decoded and encoded again: byte-identical, every stream ending
//      exactly at its terminator (no byte read past it);
//   2. entered with the game's own loader (Game::DebugEnterArea) and
//      scrolled through its column pipeline, the decoder and the sprite
//      parser reporting where they place each entry
//      (Game::SetDebugPlacementHooks): every object and sprite the game
//      places is where the codec says, page and column.
// It also counts the areas whose stream end the old two-byte reader got
// wrong (the A/B for the ReadObjects fix).
// Run from the repo root (Assets/).
//
//   SmbAreaCheck [--verbose]

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Packs/SmbArea.h"
#include "Packs/Vanilla.h"
#include "Packs/Library.h"
#include "Platform/Machine.h"

namespace {

int failures = 0;
bool verbose = false;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// The old Packs::ReadObjects: two bytes an object, whatever its row.
size_t OldObjectLength(const Soup::Bus& bus, uint32_t at) {
    for (uint32_t k = 2; k < 0x2000; k += 2) {
        if (bus.Read8(at + k) == 0xFD) return k + 1;
    }
    return 0;
}

// Where a repaged area's streams go for the game to read (the last free
// bank, as Editor::BuildSmbAreaCanvas puts an edited area).
constexpr uint32_t kScratchObjects = 0x7D8000;
constexpr uint32_t kScratchSprites = 0x7DC000;

struct Visit {
    uint8_t area, world, level, display;
    bool hard;
};

template <typename GameT>
void CheckGame(Platform::Machine& m, std::optional<Games::SMAS::Cartridge>& cart, const Platform::GameAssets& assets,
               Packs::Game game, uint8_t gameX2, GameT& (Games::SMAS::Cartridge::*module)()) {
    const char* name = game == Packs::Game::Smb1 ? "SMB1" : "The Lost Levels";
    std::printf("\n-- %s --\n", name);
    Platform::PowerOnCartridge(m, cart, assets);
    cart->RunFrame();
    m.bus.Write8(0x70000E, 0x00);
    cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
    auto frame = [&](uint16_t held) {
        m.input.DebugSetState(0, held);
        m.input.DebugSetState(1, 0);
        cart->RunFrame();
    };
    auto wram = [&](uint16_t a) { return m.bus.Wram()[a]; };
    for (int f = 0; f < 1500 && wram(0x0770) == 0x00; ++f) frame((f % 40) < 3 ? Soup::Input::kStart : 0);
    for (int f = 0; f < 1500 && !(wram(0x0770) == 0x01 && wram(0x0772) == 0x03 && wram(0x000F) == 0x08); ++f) frame(0);

    // The areas: each world's level-table entries, then what their $xE
    // entries reach in that world (Packs::SmbAreasReached), each once per
    // area (bits 0-6) and hard mode.
    const int worlds = game == Packs::Game::Smb1 ? 8 : 13;
    std::vector<Visit> visits;
    std::set<uint16_t> seen;
    for (int w = 0; w < worlds; ++w) {
        const bool hard = game == Packs::Game::Smbll && w >= 9;
        const int indices = Packs::SmbLevelIndices(m.bus, game, static_cast<uint8_t>(w));
        uint8_t display = 0;
        for (int j = 0; j < indices; ++j) {
            const uint8_t entry = Packs::SmbEntryArea(m.bus, game, static_cast<uint8_t>(w), static_cast<uint8_t>(j));
            for (const uint8_t area : Packs::SmbAreasReached(m.bus, game, static_cast<uint8_t>(w), static_cast<uint8_t>(j))) {
                if (seen.insert(static_cast<uint16_t>((area << 1) | (hard ? 1 : 0))).second) {
                    visits.push_back({area, static_cast<uint8_t>(w), static_cast<uint8_t>(j), display, hard});
                }
            }
            if (entry != 0x29) ++display; // (the pipe intro before x-2 is not a level of its own)
        }
    }

    int roundTrips = 0, decodeFails = 0, oldWrong = 0, objectsChecked = 0, objectsMisplaced = 0, objectsUnreached = 0;
    int spritesChecked = 0, spritesMisplaced = 0, spritesUnreached = 0, loaded = 0;
    int repageKept = 0, repageLoops = 0, repageLoaded = 0, repageChecked = 0, repageMisplaced = 0;
    int dropsFlagged = 0, dropsAll = 0, flaggedClean = 0; // the decode forecast against the game's drops
    std::string flaggedCleanList;
    std::string repageMoved, repageList;
    std::string misplaced, undecoded, unreached;
    GameT& g = ((*cart).*module)();
    for (const Visit& v : visits) {
        const std::optional<Packs::SmbArea> area = Packs::SmbVanillaArea(m.bus, game, v.area, v.world);
        std::string why;
        const std::optional<Packs::SmbAreaData> data = area ? Packs::DecodeSmbArea(*area, why) : std::nullopt;
        char tag[48];
        std::snprintf(tag, sizeof tag, " $%02X(w%d)", v.area, v.world + 1);
        if (!data) {
            ++decodeFails;
            undecoded += std::string(tag) + ": " + (area ? why : "not read");
            continue;
        }
        if (data->ObjectBytes() == area->objects && data->SpriteBytes() == area->sprites) ++roundTrips;

        // Where the game places everything: the cartridge's own streams,
        // then the codec's repage of them (Packs::SmbAreaData::Repage) fed
        // to the game in their place through Options::levelSource.
        std::map<uint16_t, std::pair<uint8_t, uint8_t>> objectsAt, spritesAt; // offset -> (page, column), first claim
        struct Tally {
            int checked = 0, misplaced = 0, unreached = 0;
            std::string list;
        };
        auto measure = [&](const Packs::SmbAreaData& d, bool scratch, Tally& objectsT, Tally& spritesT) {
            objectsAt.clear();
            spritesAt.clear();
            if (scratch) {
                const std::vector<uint8_t> objectBytes = d.ObjectBytes(), spriteBytes = d.SpriteBytes();
                m.bus.MapROMRegion(kScratchObjects, objectBytes.data(), objectBytes.size());
                m.bus.MapROMRegion(kScratchSprites, spriteBytes.data(), spriteBytes.size());
                typename GameT::Options options;
                const uint8_t key = static_cast<uint8_t>(v.area & 0x7F);
                options.levelSource = [key](const Games::SmbAreaQuery& q, Games::SmbAreaStreams& streams) {
                    if ((q.area & 0x7F) == key) streams = {kScratchObjects, kScratchSprites};
                };
                g.SetOptions(options);
            }
            g.SetDebugPlacementHooks(
                [&](uint16_t offset, uint8_t page, uint8_t column) { objectsAt.emplace(offset, std::make_pair(page, column)); },
                [&](uint16_t offset, uint8_t page, uint8_t column) { spritesAt.emplace(offset, std::make_pair(page, column)); });
            g.DebugEnterArea(v.area, v.world, v.level, v.display, v.hard);
            bool in = false;
            for (int f = 0; f < 900 && !in; ++f) {
                frame(0);
                in = g.GameMode() == 0x01 && g.CurrentState() == 0x03;
            }
            if (in) {
                for (int step = 0; step < 40 * 16; ++step) {
                    g.DebugScrollOneMetatile();
                    g.DebugParseSpriteList();
                    g.DebugRunVBlank();
                }
            }
            g.SetDebugPlacementHooks(nullptr, nullptr);
            if (scratch) g.SetOptions({});
            if (!in) return false;
            for (const Packs::SmbObject& o : d.objects) {
                if (o.IsPageSkip()) continue; // (a skip is never placed: it sets the page)
                const auto at = objectsAt.find(o.offset);
                if (at == objectsAt.end()) {
                    ++objectsT.unreached;
                    if (!scratch) {
                        char one[64];
                        std::snprintf(one, sizeof one, "%s obj+%u (page %u)", tag, o.offset, o.page);
                        unreached += one;
                    }
                    continue;
                }
                ++objectsT.checked;
                if (at->second.first != (o.page & 0xFF) || at->second.second != o.Column()) {
                    ++objectsT.misplaced;
                    char one[96];
                    std::snprintf(one, sizeof one, "%s obj+%u: codec %u/%u, game %u/%u", tag, o.offset, o.page, o.Column(), at->second.first,
                                  at->second.second);
                    objectsT.list += one;
                }
            }
            for (const Packs::SmbSprite& sp : d.sprites) {
                if (sp.IsPageJump()) continue;
                const auto at = spritesAt.find(sp.offset);
                if (at == spritesAt.end()) {
                    ++spritesT.unreached;
                    continue;
                }
                ++spritesT.checked;
                if (at->second.first != (sp.page & 0xFF) || at->second.second != sp.Column()) {
                    ++spritesT.misplaced;
                    char one[96];
                    std::snprintf(one, sizeof one, "%s spr+%u: codec %u/%u, game %u/%u", tag, sp.offset, sp.page, sp.Column(),
                                  at->second.first, at->second.second);
                    spritesT.list += one;
                }
            }
            return true;
        };
        Tally objectsT, spritesT;
        if (!measure(*data, false, objectsT, spritesT)) {
            undecoded += std::string(tag) + ": did not load";
            continue;
        }
        ++loaded;
        objectsChecked += objectsT.checked;
        objectsMisplaced += objectsT.misplaced;
        objectsUnreached += objectsT.unreached;
        spritesChecked += spritesT.checked;
        spritesMisplaced += spritesT.misplaced;
        spritesUnreached += spritesT.unreached;
        misplaced += objectsT.list + spritesT.list;
        const auto cartridgeObjectsAt = objectsAt, cartridgeSpritesAt = spritesAt; // (for the dump)
        // The forecast: the objects it says the game never draws are the
        // ones the game never placed.
        {
            const Packs::SmbDecodeForecast forecast = Packs::SmbForecastDecode(game, *data);
            std::set<uint16_t> predicted;
            for (const int i : forecast.dropped) predicted.insert(data->objects[static_cast<size_t>(i)].offset);
            std::set<uint16_t> actual;
            for (const Packs::SmbObject& o : data->objects) {
                if (!o.IsPageSkip() && !cartridgeObjectsAt.count(o.offset)) actual.insert(o.offset);
            }
            dropsAll += static_cast<int>(actual.size());
            if (predicted == actual) {
                dropsFlagged += static_cast<int>(actual.size());
            } else {
                ++flaggedClean;
                char one[96];
                std::snprintf(one, sizeof one, "%s (forecast %zu, game %zu)", tag, predicted.size(), actual.size());
                flaggedCleanList += one;
            }
        }

        // The repage: every entry keeps its page and column (what an edit
        // that moves nothing must leave alone), and the game agrees.
        Packs::SmbAreaData repaged = *data;
        repaged.Repage();
        auto placesOf = [](const Packs::SmbAreaData& d) {
            std::vector<std::tuple<int, int, uint8_t, uint8_t, uint8_t>> out; // X, offset-free content, flags cleared
            for (Packs::SmbObject o : d.objects) {
                if (o.IsPageSkip()) continue;
                const int x = o.X();
                o.SetPageFlag(false);
                out.emplace_back(x, 0, o.b[0], o.b[1], o.Size() == 3 ? o.b[2] : 0);
            }
            for (Packs::SmbSprite sp : d.sprites) {
                if (sp.IsPageJump()) continue;
                const int x = sp.X();
                sp.SetPageFlag(false);
                out.emplace_back(x, 1, sp.b[0], sp.b[1], sp.Size() == 3 ? sp.b[2] : 0);
            }
            std::sort(out.begin(), out.end());
            return out;
        };
        if (placesOf(repaged) == placesOf(*data)) {
            ++repageKept;
        } else {
            repageMoved += tag;
        }
        if (repaged.HasAreaLoop()) {
            ++repageLoops; // (its loop restarts at fixed offsets the repage moves: not fed to the game)
        } else {
            Tally ro, rs;
            if (measure(repaged, true, ro, rs)) {
                ++repageLoaded;
                repageChecked += ro.checked + rs.checked;
                repageMisplaced += ro.misplaced + rs.misplaced;
                repageList += ro.list + rs.list;
            } else {
                repageList += std::string(tag) + ": did not load";
            }
        }
        if (verbose) {
            std::printf("  $%02X world %d: %zu objects, %zu sprites\n", v.area, v.world + 1, data->objects.size(), data->sprites.size());
        }
        if (const char* dump = std::getenv("SMBAREACHECK_DUMP"); dump && std::strtoul(dump, nullptr, 16) == v.area) {
            for (const Packs::SmbObject& o : data->objects) {
                const auto at = cartridgeObjectsAt.find(o.offset);
                std::printf("    obj+%-3u %02X %02X %02X  codec page %2u col %2u  game %s  %s\n", o.offset, o.b[0], o.b[1], o.Size() == 3 ? o.b[2] : 0,
                            o.page, o.Column(),
                            at == cartridgeObjectsAt.end() ? "-" : (std::to_string(at->second.first) + " col " + std::to_string(at->second.second)).c_str(),
                            Packs::DescribeSmbObject(game, o).name.c_str());
            }
            for (const Packs::SmbSprite& s : data->sprites) {
                const auto at = cartridgeSpritesAt.find(s.offset);
                std::printf("    spr+%-3u %02X %02X %02X  codec page %2u col %2u  game %s\n", s.offset, s.b[0], s.b[1], s.Size() == 3 ? s.b[2] : 0, s.page,
                            s.Column(),
                            at == cartridgeSpritesAt.end() ? "-" : (std::to_string(at->second.first) + " col " + std::to_string(at->second.second)).c_str());
            }
        }
    }
    // The old reader: the same areas, their streams' ends by two-byte steps.
    for (const Visit& v : visits) {
        const std::optional<Packs::SmbArea> area = Packs::SmbVanillaArea(m.bus, game, v.area, v.world);
        if (!area) continue;
        const uint32_t at = Packs::SmbObjectStreamAddress(m.bus, game, v.area, v.world);
        if (OldObjectLength(m.bus, at) != area->objects.size()) ++oldWrong;
    }
    const int n = static_cast<int>(visits.size());
    Check(decodeFails == 0 && roundTrips == n,
          std::to_string(roundTrips) + " of " + std::to_string(n) + " areas decode and encode back byte-identically" + undecoded);
    Check(loaded == n && objectsMisplaced == 0 && spritesMisplaced == 0 && objectsChecked > 0 && spritesChecked > 0,
          "the game places every object and sprite where the codec says: " + std::to_string(objectsChecked) + " objects, " +
              std::to_string(spritesChecked) + " sprites (" + std::to_string(objectsUnreached) + " / " + std::to_string(spritesUnreached) +
              " never reached by the scroll)" + misplaced);
    Check(flaggedClean == 0 && dropsFlagged == dropsAll,
          "the decode forecast names exactly the objects the game never draws: " + std::to_string(dropsAll) + " in all, " +
              std::to_string(flaggedClean) + " areas where it differs" + flaggedCleanList);
    Check(repageKept == loaded && repageMisplaced == 0 && repageLoaded + repageLoops == loaded && repageChecked > 0,
          "repaged, every area keeps every entry's page and column (" + std::to_string(repageKept) + " of " + std::to_string(loaded) +
              "), and the game places the repaged streams where the codec says: " + std::to_string(repageChecked) + " entries in " +
              std::to_string(repageLoaded) + " areas (" + std::to_string(repageLoops) + " with an area loop not fed)" +
              (repageMoved.empty() ? "" : "; moved:" + repageMoved) + repageList);
    std::printf("  (the old two-byte reader got %d of these %d areas' stream ends wrong)\n", oldWrong, n);
    if (!unreached.empty()) std::printf("  (never reached:%s)\n", unreached.c_str());
}

} // namespace

int main(int argc, char** argv) {
    verbose = argc > 1 && std::strcmp(argv[1], "--verbose") == 0;
    Assets::AssetStore store("Assets");
    Platform::Machine machine;
    Platform::GameAssets assets;
    std::string error;
    if (!Platform::LoadGameAssets(store, machine, assets, error)) {
        std::fprintf(stderr, "assets: %s (run from the repo root after importing the ROM)\n", error.c_str());
        return 1;
    }
    machine.bus.AllocateSRAM(0x2000); // (without it every SRAM read is $FF, the joypad flags with it)
    std::optional<Games::SMAS::Cartridge> cart;
    CheckGame(machine, cart, assets, Packs::Game::Smb1, 0x02, &Games::SMAS::Cartridge::Smb1);
    CheckGame(machine, cart, assets, Packs::Game::Smbll, 0x04, &Games::SMAS::Cartridge::Smbll);
    std::printf("\nSMBAREACHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
