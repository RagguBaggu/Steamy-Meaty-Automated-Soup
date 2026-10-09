// Smb3AreaCheck: E7 step 1's checks (docs/EDITOR_PLAN.md §14, "E7, step 1"),
// the SMB3 area codec (Packs/Smb3Area.h), against SMB3's own level loader.
//
//   Smb3AreaCheck --sweep   every tileset's every object fed to the loader
//                           alone: how many bytes it takes (the loader's
//                           pointer at its loop's next top), printed as the
//                           table Packs/Smb3Area.cpp holds, and compared
//                           with it.
//   Smb3AreaCheck           every area of the 211 (Smb3Probe's AllLevels:
//                           each world's panels, and the second areas their
//                           headers name), read off the cartridge with the
//                           codec's own length, decoded and encoded again
//                           byte-identically, and loaded by the game with
//                           its object stream logged
//                           (Game::DebugLogObjectStream): every entry starts
//                           where the codec says, and the stream ends at the
//                           same $FF. Sprite lists the same way (their
//                           round trip).
// Run from the repo root (Assets/).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "Core/Input.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMB3/Game.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Packs/PlaySpec.h"
#include "Packs/Smb3Area.h"
#include "Packs/Vanilla.h"
#include "Platform/Machine.h"

namespace {

namespace Ram = Games::SMB3::Ram;

int failures = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// Where a made-up stream goes for the loader to read (the last free bank).
constexpr uint32_t kScratch = 0x7D8000;

// The machine in a level, and the loader run alone on a staged area, as
// Smb3Probe --oracle-levels stages one (the map exit's clears, the area's
// pointers and tileset), WRAM put back first.
struct Rig {
    Platform::Machine m;
    std::optional<Games::SMAS::Cartridge> cart;
    Platform::GameAssets assets;
    std::vector<uint8_t> base;

    bool Boot() {
        Assets::AssetStore store("Assets");
        std::string error;
        if (!Platform::LoadGameAssets(store, m, assets, error)) {
            std::fprintf(stderr, "assets: %s\n", error.c_str());
            return false;
        }
        m.bus.AllocateSRAM(0x2000);
        Platform::PowerOnCartridge(m, cart, assets);
        cart->RunFrame();
        const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb3:1-1", error);
        if (!request) return false;
        cart->StartTestLevel(request->gameX2, request->start);
        bool ran = false;
        for (int f = 0; f < 4000; ++f) {
            ran = false;
            cart->Smb3().SetDebugFrameHook([&ran](bool after) {
                if (after) ran = true;
            });
            m.input.DebugSetState(0, 0);
            m.input.DebugSetState(1, 0);
            cart->RunFrame();
            if (Games::PlayerInNormalPlay(8, m.bus.Wram(), ran)) break;
        }
        cart->Smb3().SetDebugFrameHook(nullptr);
        cart->Smb3().DebugSkipBgBuffer(true);
        cart->Smb3().DebugLoaderWriteBudget(4'000'000); // (a whole level's load writes far fewer)
        base.assign(m.bus.Wram(), m.bus.Wram() + 0x20000);
        return true;
    }

    // The loader on `level` in `tileset`: the stream's entries as it reached
    // them, and the routine it stopped in when it could not go on.
    std::vector<uint32_t> Load(uint32_t level, uint32_t sprites, uint8_t tileset, uint8_t world, std::string& untranslated) {
        std::copy(base.begin(), base.end(), m.bus.Wram());
        auto w = [this](uint32_t a, uint8_t v) { m.bus.Write8(a, v); };
        for (uint32_t a : {0x12u, 0x0210u, 0x0211u, 0x13u, 0x0216u, 0x0217u, 0x23u, 0x24u, 0x25u, 0x7E3966u, 0x7E3965u, 0x7E3964u})
            w(a, 0);
        for (uint32_t a = 0x0500; a <= 0x059D; ++a) w(a, 0);
        for (uint32_t a = 0; a < 0x80; ++a) w(Ram::Level_ItemMemoryBits + a, 0);
        for (uint32_t a = 1; a <= 0x80; ++a) w(Ram::Level_Player_XPosHi + a, 0);
        w(Ram::Level_ShakeLayer1YOffset, 0);
        w(Ram::Global_CurrentWorld, world);
        w(Ram::Global_TilesetFromHeader, tileset);
        w(Ram::Level_LevelDataPtrLo, static_cast<uint8_t>(level));
        w(Ram::Level_LevelDataPtrHi, static_cast<uint8_t>(level >> 8));
        w(Ram::Level_LevelDataPtrBank, static_cast<uint8_t>(level >> 16));
        w(Ram::Level_SpriteDataPtrLo, static_cast<uint8_t>(sprites));
        w(Ram::Level_SpriteDataPtrHi, static_cast<uint8_t>(sprites >> 8));
        w(Ram::Level_SpriteDataPtrBank, static_cast<uint8_t>(sprites >> 16));
        w(0x0414, 0);
        w(0x073D, 0);
        std::vector<uint32_t> log;
        Games::SMB3::Game& g = cart->Smb3();
        g.DebugLogObjectStream(&log);
        g.DebugCallRoutine(0x209C00, tileset);
        g.DebugLogObjectStream(nullptr);
        const char* u = g.DebugLastUntranslated();
        untranslated = u ? u : "";
        return log;
    }
};

// Smb3Probe's AllLevels: each world's panels with a level tileset (1-14),
// and the second areas their headers name, each (level, tileset) once.
struct AreaRef {
    uint32_t level, sprites;
    uint8_t tileset, world;
};
std::vector<AreaRef> AllAreas(const Soup::Bus& bus) {
    auto r8 = [&bus](uint32_t a) { return bus.Read8(a); };
    auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r8(a) | (r8(a + 1) << 8)); };
    auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(r8(a + 2)) << 16); };
    auto valid = [](uint32_t p) { return p >= 0x208000 && p < 0x400000 && (p & 0x8000); };
    const uint32_t kY = 0x21D87D, kX = 0x21D88F, kSpr = 0x21D8A1, kLvl = 0x21D8B3;
    std::vector<AreaRef> todo, out;
    for (uint8_t w = 0; w < 8; ++w) {
        const uint32_t y0 = 0x210000 | r16(kY + 2 * w), x0 = 0x210000 | r16(kX + 2 * w);
        const uint32_t sp = 0x210000 | r16(kSpr + 2 * w), lv = 0x210000 | r16(kLvl + 2 * w);
        for (uint32_t i = 0; i < x0 - y0; ++i) {
            const uint8_t t = r8(y0 + i) & 0x0F;
            const uint32_t level = r24(lv + 3 * i);
            if (w == 2 && i == 41) continue; // (a dead entry: 3-1's data with tileset 3; see Smb3Probe)
            if (t != 0 && t != 0x0F && valid(level)) todo.push_back({level, r24(sp + 3 * i), t, w});
        }
    }
    std::vector<std::pair<uint32_t, uint8_t>> seen;
    for (size_t k = 0; k < todo.size(); ++k) {
        const AreaRef e = todo[k];
        if (std::find(seen.begin(), seen.end(), std::make_pair(e.level, e.tileset)) != seen.end()) continue;
        seen.emplace_back(e.level, e.tileset);
        out.push_back(e);
        const uint32_t sub = r24(e.level);
        const uint8_t subT = r8(e.level + 8) & 0x0F;
        if (valid(sub) && subT != 0 && subT <= 0x0E) todo.push_back({sub, r24(e.level + 3), subT, e.world});
    }
    return out;
}

// --sweep: one object at a time.
int Sweep(Rig& r, int onlyTileset) {
    // A header that makes a plain horizontal level of one screen in world 1:
    // 1-1's, its second area pointing nowhere (bytes 0-5 left as they are:
    // the loader only keeps them), its screens 1.
    std::vector<uint8_t> header(13);
    for (uint32_t k = 0; k < 13; ++k) header[k] = r.m.bus.Read8(0x249F2E + k);
    header[6] = static_cast<uint8_t>(header[6] & 0xF0);
    header[8] = static_cast<uint8_t>(header[8] & ~0x10); // horizontal
    int agree = 0, disagree = 0, invalid = 0;
    std::string table;
    for (uint8_t tileset = 1; tileset <= 0x0E; ++tileset) {
        if (onlyTileset >= 0 && tileset != onlyTileset) continue;
        std::string four, five, bad;
        auto measure = [&](uint8_t b0, uint8_t id, size_t& size, std::string& stop) {
            std::vector<uint8_t> bytes = header;
            bytes.insert(bytes.end(), {b0, 0x01, id, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
            // ($FF after the object, so a 4th or 5th byte the handler takes is $FF:
            // the next entry starts at the first byte it leaves.)
            r.m.bus.MapROMRegion(kScratch, bytes.data(), bytes.size());
            if (std::getenv("SMB3AREACHECK_TRACE")) std::fprintf(stderr, "t%X %02X %02X\n", tileset, b0, id);
            const std::vector<uint32_t> log = r.Load(kScratch, 0x27EAD7, tileset, 0, stop);
            size = log.size() >= 2 ? log[1] - log[0] : 0;
        };
        for (uint8_t bank = 0; bank < 7; ++bank) {
            for (uint8_t type = 1; type <= 15; ++type) {
                for (uint8_t sizeNibble : {uint8_t{0}, uint8_t{1}}) {
                    const uint8_t id = static_cast<uint8_t>(type << 4 | sizeNibble);
                    size_t size = 0;
                    std::string stop;
                    measure(static_cast<uint8_t>(bank << 5 | 0x10), id, size, stop);
                    const int index = 15 * bank + type - 1;
                    const size_t want = Packs::Smb3ObjectSize(tileset, static_cast<uint8_t>(bank << 5), id);
                    char text[24];
                    if (!stop.empty() || size < 3 || size > 5) {
                        ++invalid;
                        if (sizeNibble == 0) {
                            std::snprintf(text, sizeof text, " r%02X", index);
                            bad += text;
                        }
                        continue;
                    }
                    if (size == want) ++agree;
                    else {
                        ++disagree;
                        std::printf("  tileset $%02X resizable $%02X size %X: the loader takes %zu bytes, the codec %zu\n", tileset, index,
                                    sizeNibble, size, want);
                    }
                    if (size == 4 && sizeNibble == 1) {
                        std::snprintf(text, sizeof text, " $%02X", index);
                        four += text;
                    }
                    if (size == 5 && sizeNibble == 0) {
                        std::snprintf(text, sizeof text, " $%02X", index);
                        five += text;
                    }
                }
            }
            for (uint8_t id = 0; id < 16; ++id) {
                size_t size = 0;
                std::string stop;
                measure(static_cast<uint8_t>(bank << 5 | 0x10), id, size, stop);
                const int index = 16 * bank + id;
                const size_t want = Packs::Smb3ObjectSize(tileset, static_cast<uint8_t>(bank << 5), id);
                char text[24];
                if (!stop.empty() || size < 3 || size > 5) {
                    ++invalid;
                    std::snprintf(text, sizeof text, " s%02X", index);
                    bad += text;
                    continue;
                }
                if (size == want) ++agree;
                else {
                    ++disagree;
                    std::printf("  tileset $%02X static $%02X: the loader takes %zu bytes, the codec %zu\n", tileset, index, size, want);
                }
            }
        }
        std::printf("tileset $%02X: 4 bytes:%s | 5 bytes at size 0:%s\n", tileset, four.c_str(), five.c_str());
        if (std::getenv("SMB3AREACHECK_BAD")) std::printf("  no answer:%s\n", bad.c_str());
        std::fflush(stdout);
    }
    Check(disagree == 0, "every object's size is the loader's (" + std::to_string(agree) + " agree, " + std::to_string(disagree) +
                             " differ, " + std::to_string(invalid) + " with no answer: a null or overrun table entry, or a stop)");
    return failures ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    bool sweep = false;
    int onlyTileset = -1;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--sweep") == 0) sweep = true;
        else if (std::strcmp(argv[i], "--tileset") == 0 && i + 1 < argc) onlyTileset = static_cast<int>(std::strtol(argv[++i], nullptr, 0));
    }
    Rig r;
    if (!r.Boot()) return 1;
    if (sweep) return Sweep(r, onlyTileset);
    if (std::getenv("SMB3AREACHECK_SCRATCH")) {
        // 1-1's level data from the scratch bank, as the sweep loads its streams.
        const size_t n = Packs::Smb3LevelLength(r.m.bus, 0x249F2E, 1);
        std::vector<uint8_t> bytes;
        for (size_t k = 0; k < n; ++k) bytes.push_back(r.m.bus.Read8(0x249F2E + static_cast<uint32_t>(k)));
        r.m.bus.MapROMRegion(kScratch, bytes.data(), bytes.size());
        std::fprintf(stderr, "scratch reads back $%02X (want $%02X)\n", r.m.bus.Read8(kScratch + 13), bytes[13]);
        std::string stop;
        const std::vector<uint32_t> log = r.Load(kScratch, 0x27EAD7, 1, 0, stop);
        std::fprintf(stderr, "loaded: %zu entries, stop '%s'\n", log.size(), stop.c_str());
        return 0;
    }

    const std::vector<AreaRef> areas = AllAreas(r.m.bus);
    int roundTrips = 0, decoded = 0, matched = 0, loaded = 0, spriteTrips = 0;
    size_t objects = 0;
    std::string bad;
    for (const AreaRef& a : areas) {
        char tag[48];
        std::snprintf(tag, sizeof tag, " $%06X(t%X)", a.level, a.tileset);
        const size_t length = Packs::Smb3LevelLength(r.m.bus, a.level, a.tileset);
        // (A Toad house's sprite pointer is its chest's contents: no list.)
        const size_t spriteLength = a.tileset == 0x07 ? 0 : Packs::Smb3SpriteListLength(r.m.bus, a.sprites);
        Packs::Smb3Area area;
        for (size_t k = 0; k < length; ++k) area.level.push_back(r.m.bus.Read8(a.level + static_cast<uint32_t>(k)));
        for (size_t k = 0; k < spriteLength; ++k) area.sprites.push_back(r.m.bus.Read8(a.sprites + static_cast<uint32_t>(k)));
        std::string why;
        const std::optional<Packs::Smb3AreaData> data = length ? Packs::DecodeSmb3Area(area, a.tileset, why) : std::nullopt;
        if (!data) {
            bad += std::string(tag) + ": " + (length ? why : "no length");
            continue;
        }
        ++decoded;
        objects += data->objects.size();
        if (data->LevelBytes() == area.level) ++roundTrips;
        else bad += std::string(tag) + ": level bytes differ";
        if (data->SpriteBytes() == area.sprites) ++spriteTrips;
        else bad += std::string(tag) + ": sprite bytes differ";
        // The game's word: each entry's start, and the $FF's.
        std::string stop;
        const std::vector<uint32_t> log = r.Load(a.level, a.sprites, a.tileset, a.world, stop);
        if (!stop.empty()) {
            bad += std::string(tag) + ": the loader stopped in " + stop;
            continue;
        }
        ++loaded;
        std::vector<uint32_t> want;
        for (const Packs::Smb3Object& o : data->objects) want.push_back(a.level + o.offset);
        want.push_back(a.level + static_cast<uint32_t>(length) - 1);
        if (log == want) {
            ++matched;
        } else {
            size_t k = 0;
            while (k < log.size() && k < want.size() && log[k] == want[k]) ++k;
            char where[96];
            std::snprintf(where, sizeof where, ": entry %zu at $%06X in the game, $%06X in the codec", k, k < log.size() ? log[k] : 0u,
                          k < want.size() ? want[k] : 0u);
            bad += std::string(tag) + where;
        }
    }
    const int n = static_cast<int>(areas.size());
    Check(decoded == n, "every area decodes (" + std::to_string(decoded) + " of " + std::to_string(n) + ", " + std::to_string(objects) +
                            " objects)");
    Check(roundTrips == decoded && spriteTrips == decoded, "and encodes back byte-identically (levels " + std::to_string(roundTrips) +
                                                               ", sprite lists " + std::to_string(spriteTrips) + ")");
    Check(loaded == decoded && matched == loaded, "the loader reads every entry where the codec places it, to the same $FF (" +
                                                      std::to_string(matched) + " of " + std::to_string(loaded) + " loaded)");
    if (!bad.empty()) std::printf("  problems:%s\n", bad.c_str());
    std::printf("\nSMB3AREACHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
