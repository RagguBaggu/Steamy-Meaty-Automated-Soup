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
#include <vector>

#include "Packs/SmbArea.h"
#include "Packs/Vanilla.h"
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

        // Where the game places everything.
        std::map<uint16_t, std::pair<uint8_t, uint8_t>> objectsAt, spritesAt; // offset -> (page, column), first claim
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
            ++loaded;
            for (int step = 0; step < 40 * 16; ++step) {
                g.DebugScrollOneMetatile();
                g.DebugParseSpriteList();
                g.DebugRunVBlank();
            }
        }
        g.SetDebugPlacementHooks(nullptr, nullptr);
        if (!in) {
            undecoded += std::string(tag) + ": did not load";
            continue;
        }
        for (const Packs::SmbObject& o : data->objects) {
            if (o.IsPageSkip()) continue; // (a skip is never placed: it sets the page)
            const auto at = objectsAt.find(o.offset);
            if (at == objectsAt.end()) {
                ++objectsUnreached;
                char one[64];
                std::snprintf(one, sizeof one, "%s obj+%u (page %u)", tag, o.offset, o.page);
                unreached += one;
                continue;
            }
            ++objectsChecked;
            if (at->second.first != (o.page & 0xFF) || at->second.second != o.Column()) {
                ++objectsMisplaced;
                char one[96];
                std::snprintf(one, sizeof one, "%s obj+%u: codec %u/%u, game %u/%u", tag, o.offset, o.page, o.Column(), at->second.first,
                              at->second.second);
                misplaced += one;
            }
        }
        for (const Packs::SmbSprite& s : data->sprites) {
            if (s.IsPageJump()) continue;
            const auto at = spritesAt.find(s.offset);
            if (at == spritesAt.end()) {
                ++spritesUnreached;
                continue;
            }
            ++spritesChecked;
            if (at->second.first != (s.page & 0xFF) || at->second.second != s.Column()) {
                ++spritesMisplaced;
                char one[96];
                std::snprintf(one, sizeof one, "%s spr+%u: codec %u/%u, game %u/%u", tag, s.offset, s.page, s.Column(), at->second.first,
                              at->second.second);
                misplaced += one;
            }
        }
        if (verbose) {
            std::printf("  $%02X world %d: %zu objects, %zu sprites\n", v.area, v.world + 1, data->objects.size(), data->sprites.size());
        }
        if (const char* dump = std::getenv("SMBAREACHECK_DUMP"); dump && std::strtoul(dump, nullptr, 16) == v.area) {
            for (const Packs::SmbObject& o : data->objects) {
                const auto at = objectsAt.find(o.offset);
                std::printf("    obj+%-3u %02X %02X %02X  codec page %2u col %2u  game %s  %s\n", o.offset, o.b[0], o.b[1], o.Size() == 3 ? o.b[2] : 0,
                            o.page, o.Column(),
                            at == objectsAt.end() ? "-" : (std::to_string(at->second.first) + " col " + std::to_string(at->second.second)).c_str(),
                            Packs::DescribeSmbObject(game, o).name.c_str());
            }
            for (const Packs::SmbSprite& s : data->sprites) {
                const auto at = spritesAt.find(s.offset);
                std::printf("    spr+%-3u %02X %02X %02X  codec page %2u col %2u  game %s\n", s.offset, s.b[0], s.b[1], s.Size() == 3 ? s.b[2] : 0, s.page,
                            s.Column(),
                            at == spritesAt.end() ? "-" : (std::to_string(at->second.first) + " col " + std::to_string(at->second.second)).c_str());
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
