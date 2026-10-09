// Smb2AreaCheck: E8 step 1's checks (docs/EDITOR_PLAN.md, "E8: the steps"),
// the SMB2 sublevel codec (Packs/Smb2Area.h), against the cartridge and
// SMB2's own level decoder.
//
//   Smb2AreaCheck   every sublevel of the 115 (20 levels, each to its
//                   highest, DATA_11CF30) read off the cartridge at its real
//                   lengths, decoded and encoded again byte-identically
//                   (level data and enemy list); then every level decoded by
//                   the game (Game::DebugDecodeLevel) with its object pass
//                   logged (Game::DebugLogObjectStream): each stream's
//                   entries start where the codec says, to the same $FF.
// Run from the repo root (Assets/).

#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Core/Input.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMB2U/Game.h"
#include "Packs/PlaySpec.h"
#include "Packs/Smb2Area.h"
#include "Platform/Machine.h"

namespace {

int failures = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

} // namespace

int main() {
    Platform::Machine m;
    std::optional<Games::SMAS::Cartridge> cart;
    Platform::GameAssets assets;
    Assets::AssetStore store("Assets");
    std::string error;
    if (!Platform::LoadGameAssets(store, m, assets, error)) {
        std::fprintf(stderr, "assets: %s\n", error.c_str());
        return 2;
    }
    m.bus.AllocateSRAM(0x2000);
    Platform::PowerOnCartridge(m, cart, assets);
    cart->RunFrame();

    // The round trip over the 115.
    int cases = 0, decoded = 0, levelSame = 0, enemySame = 0;
    size_t largest = 0, entries = 0;
    std::string bad;
    std::map<uint32_t, std::vector<uint8_t>> codecOffsets; // a stream's address -> its entries' offsets and its $FF's
    for (uint8_t level = 0; level < Packs::kSmb2Levels; ++level) {
        for (uint8_t sub = 0; sub <= Packs::Smb2HighestSublevel(m.bus, level); ++sub) {
            ++cases;
            const std::optional<Packs::Smb2VanillaArea> v = Packs::ReadSmb2VanillaArea(m.bus, level, sub);
            std::string why;
            const std::optional<Packs::Smb2AreaData> d =
                v ? Packs::DecodeSmb2Area(v->level, v->enemies, Packs::Smb2WorldOf(level), why) : std::nullopt;
            if (!d) {
                if (bad.size() < 200) bad += " " + std::to_string(level) + ":" + std::to_string(sub) + " (" + why + ")";
                continue;
            }
            ++decoded;
            levelSame += d->LevelBytes() == v->level;
            enemySame += d->EnemyBytes() == v->enemies;
            largest = std::max(largest, v->level.size());
            entries += d->entries.size();
            std::vector<uint8_t>& offsets = codecOffsets[v->levelAddress];
            offsets.clear();
            for (const Packs::Smb2Entry& e : d->entries) offsets.push_back(e.offset);
            offsets.push_back(static_cast<uint8_t>(v->level.size() - 1));
        }
    }
    Check(cases == 115 && decoded == cases, "every sublevel decodes (" + std::to_string(decoded) + " of " + std::to_string(cases) + ", " +
                                                std::to_string(entries) + " entries, the largest " + std::to_string(largest) + " bytes)" + bad);
    Check(levelSame == cases && enemySame == cases, "and encodes back byte-identically (level data " + std::to_string(levelSame) +
                                                        ", enemy lists " + std::to_string(enemySame) + ")");

    // The game's decoder on every level, its object pass logged, from inside
    // a level (the test start's 1-1).
    const std::optional<Games::ForeignRequest> request = Packs::ParsePlaySpec("smb2:1-1", error);
    if (!request) {
        Check(false, "smb2:1-1 parses: " + error);
        return 1;
    }
    cart->StartTestLevel(request->gameX2, request->start);
    bool in = false;
    for (int f = 0; f < 4000 && !in; ++f) {
        m.input.DebugSetState(0, 0);
        cart->RunFrame();
        in = cart->ActiveGameX2() == request->gameX2 && Games::PlayerInNormalPlay(request->gameX2, m.bus.Wram(), true);
    }
    Check(in, "SMB2 1-1 in normal play, to decode from");
    std::map<uint32_t, std::set<uint8_t>> logged;
    std::vector<uint8_t> wram(m.bus.Wram(), m.bus.Wram() + 0x20000);
    for (uint8_t level = 0; in && level < Packs::kSmb2Levels; ++level) {
        std::copy(wram.begin(), wram.end(), m.bus.Wram());
        m.bus.Write8(0x7E0533, level);                       // Level_CurrentLevel
        m.bus.Write8(0x7E0635, Packs::Smb2WorldOf(level));   // Level_CurrentWorld
        m.bus.Write8(0x7E0534, 0);                           // Level_CurrentSublevelOfLevel
        Games::SMB2U::Game::StreamLog log;
        cart->Smb2u().DebugLogObjectStream(&log);
        cart->Smb2u().DebugDecodeLevel();
        cart->Smb2u().DebugLogObjectStream(nullptr);
        for (const auto& [pointer, y] : log) logged[0x110000u | pointer].insert(y);
    }
    int streams = 0, agree = 0;
    std::string differ;
    for (const auto& [address, offsets] : codecOffsets) {
        ++streams;
        const std::set<uint8_t> want(offsets.begin(), offsets.end());
        const auto it = logged.find(address);
        if (it != logged.end() && it->second == want) {
            ++agree;
        } else if (differ.size() < 200) {
            char tag[48];
            std::snprintf(tag, sizeof tag, " $%06X (%zu logged, %zu by the codec)", static_cast<unsigned>(address),
                          it == logged.end() ? size_t{0} : it->second.size(), want.size());
            differ += tag;
        }
    }
    Check(streams > 0 && agree == streams, "the decoder starts every entry where the codec does, to the same $FF (" + std::to_string(agree) +
                                               " of " + std::to_string(streams) + " streams)" + differ);
    std::printf("\nSMB2AREACHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
