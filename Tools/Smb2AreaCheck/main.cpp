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
//                   E8 step 2: the relocation A/B (every level as a pack's
//                   copy in the free banks, against the cartridge's: WRAM and
//                   VRAM, 115 cases), a pack level started by its content ID
//                   as a copy and as a new level, and one in a game's slot,
//                   cleared on into the slot's next level.
//                   E8 step 4: the A/B again with every sublevel's positions
//                   re-encoded (Smb2AreaData::Reposition), and a control.
//                   E8 step 5: a pack's campaign played from game select.
//   Smb2AreaCheck --campaign   all but the relocation A/B
//   Smb2AreaCheck --set-world  a level's world changed (Packs::Smb2SetWorld,
//                   the editor's leftover): every cartridge level copied and
//                   moved across worlds 5 / 6 and back, its doors' places
//                   kept (inline, or its page's $F5) and the round trip
//                   byte-identical where it can be
//                   SMB2_AB_DEBUG=1 lists every byte an A/B case differs in.
// Run from the repo root (Assets/).

#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Core/Input.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB2U/Game.h"
#include "Packs/Library.h"
#include "Packs/PlaySpec.h"
#include "Packs/Runtime.h"
#include "Packs/Smb2Area.h"
#include "Platform/Machine.h"

namespace {

int failures = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// One frame of the cartridge with `pad` held, and whether SMB2's level loop
// ran in it (its debug frame hook: PlayerInNormalPlay needs it, since the
// player's state alone reads "normal" while a level is still loading).
bool LevelFrame(Games::SMAS::Cartridge& cart, Platform::Machine& m, uint16_t pad) {
    bool ran = false;
    cart.Smb2u().SetDebugFrameHook([&ran](bool after) {
        if (after) ran = true;
    });
    m.input.DebugSetState(0, pad);
    cart.RunFrame();
    cart.Smb2u().SetDebugFrameHook(nullptr);
    return ran;
}

// File 1's SMB2 campaign place forgotten (its Enhanced Save section), so a
// new campaign starts at its first level.
void ClearSmb2Place(Soup::Bus& bus) {
    const uint32_t block = Games::SMAS::EnhancedSave::Block(0) + Games::SMAS::EnhancedSave::kSmb2Section;
    for (uint32_t i = 0; i < Games::SMAS::EnhancedSave::kSmb2SectionSize; ++i) bus.Write8(block + i, 0x00);
}

} // namespace

int main(int argc, char** argv) {
    // --campaign: the relocation A/B left out (the campaign checks alone, quickly).
    const bool skipAB = argc > 1 && std::string(argv[1]) == "--campaign";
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

    if (argc > 1 && std::string(argv[1]) == "--set-world") {
        // Every door's destination in a level, as read in its world: by
        // sublevel and the door's index among its doors.
        auto doors = [](const Packs::Level& l, std::string& why) {
            std::vector<std::vector<std::array<uint8_t, 2>>> out;
            for (const Packs::Smb2Sublevel& a : l.smb2Areas) {
                std::optional<Packs::Smb2AreaData> d = Packs::DecodeSmb2Area(a.level, a.enemies, l.smb2World, why);
                std::vector<std::array<uint8_t, 2>> list;
                std::map<int, std::array<uint8_t, 2>> exits;
                for (const Packs::Smb2Entry& e : d ? d->entries : std::vector<Packs::Smb2Entry>()) {
                    if (e.IsCommand() && e.Command() == 5) exits[e.Page()] = {e.b[1], e.b[2]};
                }
                for (const Packs::Smb2Entry& e : d ? d->entries : std::vector<Packs::Smb2Entry>()) {
                    if (e.IsCommand() || !Packs::Smb2DoorCarriesDestination(0, e.Object())) continue;
                    if (e.b.size() == 4) list.push_back({e.b[2], e.b[3]});
                    else list.push_back(exits.count(e.Page()) ? exits[e.Page()] : std::array<uint8_t, 2>{0xFF, 0xFF});
                }
                out.push_back(list);
            }
            return out;
        };
        int moved = 0, refused = 0, kept = 0, back = 0, same = 0, levels = 0, doorCount = 0;
        for (uint8_t level = 0; level < Packs::kSmb2Levels; ++level) {
            std::optional<Packs::Level> l = Packs::Smb2VanillaLevel(m.bus, level, "w");
            if (!l) continue;
            ++levels;
            std::string why;
            const auto before = doors(*l, why);
            for (const auto& list : before) doorCount += static_cast<int>(list.size());
            const uint8_t home = l->smb2World, other = home <= 4 ? 5 : 0;
            Packs::Level moved1 = *l;
            if (!Packs::Smb2SetWorld(moved1, other, why)) {
                ++refused;
                std::printf("  refused: level %d (world %d -> %d): %s\n", level, home + 1, other + 1, why.c_str());
                continue;
            }
            ++moved;
            kept += doors(moved1, why) == before;
            Packs::Level moved2 = moved1;
            if (!Packs::Smb2SetWorld(moved2, home, why)) {
                std::printf("  not back: level %d: %s\n", level, why.c_str());
                continue;
            }
            back += doors(moved2, why) == before;
            same += moved2.smb2Areas == l->smb2Areas;
        }
        std::printf("set-world: %d levels (%d doors); %d moved across worlds 5/6 (%d refused), %d with every door's destination kept, "
                    "%d back with them kept, %d of those byte-identical\n",
                    levels, doorCount, moved, refused, kept, back, same);
        Check(levels == Packs::kSmb2Levels && moved + refused == levels && kept == moved && back == moved && doorCount > 0,
              "a level's world changed keeps every door's destination, there and back");
        std::printf("\nSMB2 AREA CHECK: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
        return failures ? 1 : 0;
    }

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
        const bool ran = LevelFrame(*cart, m, 0);
        in = cart->ActiveGameX2() == request->gameX2 && Games::PlayerInNormalPlay(request->gameX2, m.bus.Wram(), ran);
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
    // E8 step 2's relocation A/B: each cartridge level as a pack's copy
    // (Packs::Smb2VanillaLevel), its data in the free banks and its rows of
    // the area tables laid over its own (Smb2PackLevel), against the
    // cartridge's: every sublevel streamed in (Game::DebugStreamLevel: the
    // decode, the graphics, the Layer 2 header, the hacks, the columns into
    // VRAM) and its enemy list buffered, from the same WRAM and VRAM -- all
    // WRAM but the stack and the two stream pointers, and VRAM, identical.
    // E8 step 4: the same with every sublevel's positions re-encoded
    // (Smb2AreaData::Reposition, which the editor's moves go through), and,
    // as the A/B's control, 1-1 with its first object moved down a row,
    // which must not come out the same.
    int reencoded = 0, restreamed = 0;
    for (const int mode : {0, 1, 2}) {
        if (skipAB) break;
        const std::vector<uint8_t> vram0(m.ppu.DebugVRAM(), m.ppu.DebugVRAM() + 0x10000);
        auto restore = [&] {
            std::copy(wram.begin(), wram.end(), m.bus.Wram());
            m.bus.Write8(0x2115, 0x80);
            m.bus.Write8(0x2116, 0x00);
            m.bus.Write8(0x2117, 0x00);
            for (uint32_t i = 0; i < 0x10000; i += 2) {
                m.bus.Write8(0x2118, vram0[i]);
                m.bus.Write8(0x2119, vram0[i + 1]);
            }
        };
        int levelsPlaced = 0, sameCases = 0, abCases = 0, wrapped = 0;
        std::string differ2;
        // A first stream, so the comparison starts from a machine that has
        // streamed one in (its first upload of a set is not the A/B's).
        if (in) {
            restore();
            cart->Smb2u().DebugStreamLevel();
        }
        for (uint8_t level = 0; in && level < Packs::kSmb2Levels; ++level) {
            if (mode == 2 && level != 0) break;
            Packs::Pack pack;
            pack.id = "smb2-relocation";
            std::optional<Packs::Level> copy = Packs::Smb2VanillaLevel(m.bus, level, "copy");
            if (!copy) continue;
            for (size_t sub = 0; mode > 0 && sub < copy->smb2Areas.size(); ++sub) {
                Packs::Smb2Sublevel& area = copy->smb2Areas[sub];
                std::string why;
                std::optional<Packs::Smb2AreaData> data = Packs::DecodeSmb2Area(area.level, area.enemies, copy->smb2World, why);
                if (!data) continue;
                std::vector<int> before;
                for (const Packs::Smb2Entry& e : data->entries) {
                    if (!e.IsPageSkip()) before.push_back(e.at);
                }
                if (mode == 2 && sub == 0) {
                    for (Packs::Smb2Entry& e : data->entries) {
                        if (!e.IsCommand()) {
                            ++e.at; // (the first object: a row further down)
                            break;
                        }
                    }
                }
                if (!data->Reposition(why)) {
                    differ2 += " " + std::to_string(level) + ":" + std::to_string(sub) + " does not re-encode (" + why + ")";
                    continue;
                }
                const std::vector<uint8_t> bytes = data->LevelBytes();
                if (mode == 1) {
                    // The codec's own view: every entry where it was.
                    std::optional<Packs::Smb2AreaData> again = Packs::DecodeSmb2Area(bytes, area.enemies, copy->smb2World, why);
                    std::vector<int> after;
                    for (size_t k = 0; again && k < again->entries.size(); ++k) {
                        if (!again->entries[k].IsPageSkip()) after.push_back(again->entries[k].at);
                    }
                    if (after != before) differ2 += " " + std::to_string(level) + ":" + std::to_string(sub) + " moves entries";
                    reencoded += bytes != area.level;
                    ++restreamed;
                }
                area.level = bytes;
            }
            pack.levels.push_back(*copy);
            std::string why;
            Packs::ClearExpansion(m.bus);
            const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(pack, m.bus, why);
            const std::optional<Games::Smb2PackLevel> placed = installed ? installed->Smb2Source()(0xFF, 0) : std::nullopt;
            if (!placed) {
                differ2 += " level " + std::to_string(level) + " not placed (" + why + ")";
                continue;
            }
            ++levelsPlaced;
            // The cartridge's pointers of this level and the copy's, sublevel
            // by sublevel (level data and enemy lists), read through the
            // tables with the copy's laid over them and without.
            std::map<uint16_t, std::set<uint16_t>> pointerPairs;
            for (uint8_t row = 0; row < 10; ++row) {
                const uint16_t level16 = static_cast<uint16_t>(Packs::Smb2LevelDataAddress(m.bus, level, row));
                const uint16_t enemy16 = static_cast<uint16_t>(Packs::Smb2EnemyListAddress(m.bus, level, row));
                cart->Smb2u().DebugUsePackLevel(placed);
                pointerPairs[level16].insert(static_cast<uint16_t>(Packs::Smb2LevelDataAddress(m.bus, level, row)));
                pointerPairs[enemy16].insert(static_cast<uint16_t>(Packs::Smb2EnemyListAddress(m.bus, level, row)));
                cart->Smb2u().DebugUsePackLevel(std::nullopt);
            }
            for (uint8_t sub = 0; sub <= Packs::Smb2HighestSublevel(m.bus, level); ++sub) {
                std::vector<uint8_t> state[2];
                for (int side = 0; side < 2; ++side) {
                    restore();
                    m.bus.Write8(0x7E0533, level);
                    m.bus.Write8(0x7E0635, Packs::Smb2WorldOf(level));
                    m.bus.Write8(0x7E0534, sub);
                    if (side == 1) cart->Smb2u().DebugUsePackLevel(placed);
                    cart->Smb2u().DebugStreamLevel();
                    cart->Smb2u().DebugBufferSpriteListData();
                    if (side == 1) cart->Smb2u().DebugUsePackLevel(std::nullopt);
                    std::vector<uint8_t>& out = state[side];
                    out.assign(m.bus.Wram(), m.bus.Wram() + 0x20000);
                    std::fill(out.begin() + 0x100, out.begin() + 0x200, uint8_t{0}); // (the stack)

                    out.insert(out.end(), m.ppu.DebugVRAM(), m.ppu.DebugVRAM() + 0x10000);
                }
                // The two pointers the streams were read through hold where
                // they are -- the enemy list's $00/$01, the level data's
                // $D9/$DA, left in WRAM and, as the loader DMAs WRAM's page 0
                // into VRAM, in VRAM at the same offset in a page. A pair of
                // bytes there that is a cartridge pointer of this level on one
                // side and the copy's of the same sublevel on the other is
                // where the data is, not a difference.
                auto pairAt = [](const std::vector<uint8_t>& st, size_t k) { return static_cast<uint16_t>(st[k] | st[k + 1] << 8); };
                // And a cartridge list whose 256-byte window runs past bank
                // $11's end: the game's read wraps into low WRAM there (7-2's
                // last lists), which no copy elsewhere can be.
                const uint32_t list = Packs::Smb2EnemyListAddress(m.bus, level, sub);
                if (list + 0x100 > 0x120000) {
                    for (size_t k = 0x1B00 + (0x120000 - list); k < 0x1C00; ++k) state[0][k] = state[1][k] = 0;
                    ++wrapped;
                }
                auto settle = [&](size_t k) {
                    const auto it = pointerPairs.find(pairAt(state[0], k));
                    if (it != pointerPairs.end() && it->second.count(pairAt(state[1], k))) {
                        state[0][k] = state[0][k + 1] = state[1][k] = state[1][k + 1] = 0;
                    }
                };
                for (const size_t offset : {size_t{0x00}, size_t{0xD9}}) {
                    settle(offset);                                                  // WRAM
                    for (size_t v = 0x20000 + offset; v + 1 < state[0].size(); v += 0x100) settle(v); // VRAM, a page at a time
                }
                ++abCases;
                if (state[0] == state[1]) {
                    ++sameCases;
                } else if (differ2.size() < 300) {
                    if (std::getenv("SMB2_AB_DEBUG")) {
                        std::printf("AB %u:%u differs at:", level, sub);
                        int shown = 0;
                        for (size_t q = 0; q < state[0].size() && shown < 40; ++q) {
                            if (state[0][q] != state[1][q]) {
                                std::printf(" %s$%05zX(%02X/%02X)", q < 0x20000 ? "" : "V", q < 0x20000 ? q : q - 0x20000, state[0][q], state[1][q]);
                                ++shown;
                            }
                        }
                        std::printf("\n");
                    }
                    size_t k = 0;
                    while (state[0][k] == state[1][k]) ++k;
                    char tag[64];
                    std::snprintf(tag, sizeof tag, " %u:%u (first at %s $%05zX)", level, sub, k < 0x20000 ? "WRAM" : "VRAM",
                                  k < 0x20000 ? k : k - 0x20000);
                    differ2 += tag;
                }
            }
        }
        Packs::ClearExpansion(m.bus);
        if (mode == 0) {
            Check(levelsPlaced == Packs::kSmb2Levels && abCases == 115 && sameCases == abCases,
                  "relocation A/B: each level copied into the free banks plays its sublevels as the cartridge's (" +
                      std::to_string(sameCases) + " of " + std::to_string(abCases) + " identical, WRAM and VRAM; " +
                      std::to_string(levelsPlaced) + " levels placed; " + std::to_string(wrapped) +
                      " enemy windows past bank $11's end compared to it)" + differ2);
        } else if (mode == 1) {
            Check(levelsPlaced == Packs::kSmb2Levels && abCases == 115 && sameCases == abCases && restreamed == 115,
                  "re-encoded positions (Smb2AreaData::Reposition) play as the cartridge's (" + std::to_string(sameCases) + " of " +
                      std::to_string(abCases) + " identical; " + std::to_string(reencoded) + " of " + std::to_string(restreamed) +
                      " streams' bytes changed)" + differ2);
        } else {
            // (Every case differs: the game decodes all of a level's
            // sublevels, so the moved object is in WRAM in each.)
            Check(abCases > 0 && sameCases == 0,
                  "and the control: 1-1 with its first object a row lower does not play as the cartridge's (" +
                      std::to_string(abCases - sameCases) + " of " + std::to_string(abCases) + " cases differ)");
        }
    }
    // E8 step 2, played: a pack's SMB2 level started by its content ID
    // (ForeignStart::packLevel, as the editor's F5 and --play do) reaches
    // normal play from the pack -- a copy of 1-1 as 1-1, and the same bytes as
    // a new level, played as 4-1 ($09, Smb2NewLevelHost: 1-1 is world 1) in
    // 1-1's slot.
    for (const bool identity : {true, false}) {
        // (A fresh machine first: the last case's pack level goes with its
        // module, and the cartridge's tables are read as they are.)
        Platform::PowerOnCartridge(m, cart, assets);
        cart->RunFrame();
        Packs::Pack pack;
        pack.id = "smb2-play";
        std::optional<Packs::Level> copy = Packs::Smb2VanillaLevel(m.bus, 0, "1-1's copy");
        if (!copy) {
            Check(false, "1-1 copies into a pack");
            continue;
        }
        if (!identity) copy->smb2Identity = -1;
        pack.levels.push_back(*copy);
        pack.slots.push_back({Packs::Game::Smb2u, 0, copy->name});
        std::string why;
        Packs::ClearExpansion(m.bus);
        const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(pack, m.bus, why);
        const std::optional<Games::ForeignRequest> start = installed ? Packs::RequestForLevel(m.bus, pack, 0) : std::nullopt;
        bool playing = false;
        uint8_t level = 0xFF;
        bool layer = false;
        if (start) {
            cart->StartTestLevel(start->gameX2, start->start);
            for (int f = 0; f < 4000 && !playing; ++f) {
                Games::SMB2U::Game::Options o;
                o.levelSource = installed->Smb2Source();
                cart->Smb2u().SetOptions(o);
                const bool ran = LevelFrame(*cart, m, 0);
                playing = cart->ActiveGameX2() == start->gameX2 && Games::PlayerInNormalPlay(start->gameX2, m.bus.Wram(), ran);
            }
            level = m.bus.Read8(0x7E0533);
            layer = m.bus.RomLayerSet(Soup::RomLayer::Level);
        }
        const uint8_t want = identity ? 0x00 : 0x09;
        char what[200];
        std::snprintf(what, sizeof what, "1-1's %s from the pack: %s, as level $%02X (want $%02X), its tables %s, %d area loads from the pack%s%s",
                      identity ? "copy" : "bytes as a new level", playing ? "in normal play" : "NOT in normal play", level, want,
                      layer ? "laid over the host's" : "NOT laid over", installed ? installed->Uses() : 0, why.empty() ? "" : ": ", why.c_str());
        Check(playing && level == want && layer && installed && installed->Uses() > 0, what);
        Packs::ClearExpansion(m.bus);
    }
    // And in a game, not a test: launched from game select with a pack's new
    // level in 1-1's slot, it plays as $09 with its tables laid over; its
    // clear (the exit action 3, staged) puts the slot back and goes on to the
    // slot's next level, 1-2, the cartridge's, with nothing laid over.
    {
        Platform::PowerOnCartridge(m, cart, assets);
        cart->RunFrame();
        Packs::Pack pack;
        pack.id = "smb2-slot";
        std::optional<Packs::Level> copy = Packs::Smb2VanillaLevel(m.bus, 0, "new");
        bool inPack = false, inNext = false;
        uint8_t first = 0xFF, next = 0xFF;
        bool layerIn = false, layerNext = true;
        std::string why;
        if (copy) {
            copy->smb2Identity = -1;
            pack.levels.push_back(*copy);
            pack.slots.push_back({Packs::Game::Smb2u, 0, "new"});
            Packs::ClearExpansion(m.bus);
            const std::shared_ptr<const Packs::Installed> installed = Packs::Installed::Install(pack, m.bus, why);
            bool ran = false;
            auto frame = [&](uint16_t pad) {
                Games::SMB2U::Game::Options o;
                if (installed) o.levelSource = installed->Smb2Source();
                cart->Smb2u().SetOptions(o);
                ran = LevelFrame(*cart, m, pad);
            };
            auto inPlay = [&] { return cart->ActiveGameX2() == 6 && Games::PlayerInNormalPlay(6, m.bus.Wram(), ran); };
            m.bus.Write8(0x70000E, 0x00); // file 1
            cart->DebugLaunchFromGameSelect(6, 0, 0);
            // Start through the shell and SMB2's title, then A for the character
            // select (Start in the level would pause it).
            for (int f = 0; f < 6000 && !inPlay(); ++f) {
                frame((f % 40) < 3 ? (cart->ActiveGameX2() == 6 && f > 600 ? Soup::Input::kA : Soup::Input::kStart) : 0);
            }
            inPack = inPlay();
            first = m.bus.Read8(0x7E0533);
            layerIn = m.bus.RomLayerSet(Soup::RomLayer::Level);
            if (inPack) {
                // (Well into the level: its entry clears the action.)
                for (int f = 0; f < 120; ++f) frame(0);
                m.bus.Write8(0x7E04ED, 0x03); // Level_ExitLevelAction: cleared
                bool left = false;
                for (int f = 0; f < 6000; ++f) {
                    frame((f % 40) < 3 ? Soup::Input::kA : 0);
                    left = left || !inPlay();
                    if (left && inPlay()) break;
                }
                inNext = inPlay();
                next = m.bus.Read8(0x7E0533);
                layerNext = m.bus.RomLayerSet(Soup::RomLayer::Level);
            }
        }
        Packs::ClearExpansion(m.bus);
        char what[260];
        std::snprintf(what, sizeof what,
                      "in a game: 1-1's slot plays the pack's new level (%s, as $%02X, its tables %s); cleared, the slot's next is "
                      "played (%s, level $%02X, want $01; the tables %s)%s%s",
                      inPack ? "in play" : "NOT in play", first, layerIn ? "laid over" : "NOT laid over", inNext ? "in play" : "NOT in play",
                      next, layerNext ? "STILL laid over" : "gone", why.empty() ? "" : ": ", why.c_str());
        Check(inPack && first == 0x09 && layerIn && inNext && next == 0x01 && !layerNext, what);
    }
    // E8 step 5: a pack's SMB2 campaign, in a game from game select. A
    // Replace campaign: world 1 is the pack's level A (1-2's bytes as a new
    // level) then the cartridge's 2-1, world 2 the pack's level B (1-1's
    // bytes). Staged clears ($04ED = 3) must play them in that order -- A as
    // its host ($09) with its tables laid over, 2-1 as itself with nothing
    // laid over, B as world 2 on the preview -- and the last clear must start
    // the ending. A game over's continue replays the place's world. SaveGame
    // records the place, and a new game from the file's world resumes there.
    // The control: no campaign, the cartridge's 1-1.
    {
        Platform::PowerOnCartridge(m, cart, assets);
        cart->RunFrame();
        Packs::Pack pack;
        pack.id = "smb2-campaign";
        std::optional<Packs::Level> a = Packs::Smb2VanillaLevel(m.bus, 1, "A"), b = Packs::Smb2VanillaLevel(m.bus, 0, "B");
        if (a && b) {
            a->smb2Identity = b->smb2Identity = -1;
            pack.levels = {*a, *b};
            Packs::Campaign c;
            c.game = Packs::Game::Smb2u;
            const Packs::CampaignLevel levelA{Packs::CampaignLevel::Kind::Pack, 0, 0, "A"}, levelB{Packs::CampaignLevel::Kind::Pack, 0, 0, "B"};
            const Packs::CampaignLevel twoOne{Packs::CampaignLevel::Kind::Cartridge, 1, 0, ""};
            c.worlds.push_back({"", 0, false, {levelA, twoOne}});
            c.worlds.push_back({"", 1, false, {levelB}});
            pack.campaigns = {c};
        }
        std::string why;
        std::shared_ptr<const Packs::Installed> installed;
        bool campaignOn = true, ran = false;
        uint8_t digit = 0; // the preview's world tile, as last built (a stripe that is reused once it is drawn)
        std::array<uint8_t, 7> squares{}; // and its seven square tiles
        auto inPlay = [&] { return cart->ActiveGameX2() == 6 && Games::PlayerInNormalPlay(6, m.bus.Wram(), ran); };
        auto frame = [&](uint16_t pad) {
            Games::SMB2U::Game::Options o;
            if (installed) {
                o.levelSource = installed->Smb2Source();
                if (campaignOn) o.campaign = installed->SmbCampaign(Packs::Game::Smb2u);
            }
            cart->Smb2u().SetOptions(o);
            ran = LevelFrame(*cart, m, pad);
            const uint8_t tile = m.bus.Read8(0x7E117A + 0x14); // LevelPreview_WorldNumberStripeImage: the world's tile
            if (!inPlay() && tile >= 0x81 && tile <= 0xA3) { // (1-9, A-Z)
                digit = tile;
                for (uint32_t i = 0; i < 7; ++i) squares[i] = m.bus.Read8(0x7E1168 + 4 + i * 2); // LevelPreview_ProgressSquaresStripeImage
            }
        };
        // A new game on a fresh machine (SRAM kept), at the world and level
        // picked in game select: Start through the shell and SMB2's title, A
        // for the character select.
        auto launch = [&](uint8_t world, uint8_t level) {
            Platform::PowerOnCartridge(m, cart, assets);
            cart->RunFrame();
            Packs::ClearExpansion(m.bus);
            installed = Packs::Installed::Install(pack, m.bus, why);
            m.bus.Write8(0x70000E, 0x00); // file 1
            cart->DebugLaunchFromGameSelect(6, world, level);
            digit = 0;
            for (int f = 0; f < 6000 && !inPlay(); ++f) {
                frame((f % 40) < 3 ? (cart->ActiveGameX2() == 6 && f > 600 ? Soup::Input::kA : Soup::Input::kStart) : 0);
            }
            return inPlay();
        };
        // The level left with `action` (3 cleared, 2 game over), then on to
        // the next level in play (A for the bonus chance, the menus and the
        // character select), or the ending.
        auto stage = [&](uint8_t action) {
            for (int f = 0; f < 120; ++f) frame(0); // (well into the level: its entry clears the action)
            m.bus.Write8(0x7E04ED, action);
            digit = 0;
            bool left = false;
            for (int f = 0; f < 8000; ++f) {
                // (A, and Start now and then: the game over's menu takes either.)
                frame((f % 40) < 3 ? ((f / 40) % 4 == 3 ? Soup::Input::kStart : Soup::Input::kA) : 0);
                left = left || !inPlay();
                if ((left && inPlay()) || cart->Smb2u().DebugEndingStarted()) break;
            }
            return inPlay();
        };
        // Where the game is: in play, the place, the level ID and world, the
        // pack's tables laid over, and the preview's world digit.
        struct Seen {
            bool play = false;
            Games::SMB2U::Game::CampaignPlaceInfo place;
            uint8_t level = 0xFF, world = 0xFF, digit = 0;
            bool layer = false;
        };
        auto seen = [&](bool play) {
            Seen out;
            out.play = play;
            out.place = cart->Smb2u().DebugCampaignPlace();
            out.level = m.bus.Read8(0x7E0533);
            out.world = m.bus.Read8(0x7E0635);
            out.digit = digit;
            out.layer = m.bus.RomLayerSet(Soup::RomLayer::Level);
            return out;
        };
        auto describe = [](const Seen& s) {
            char text[160];
            std::snprintf(text, sizeof text, "%s, place %s%d-%d%s, level $%02X, world %u, the preview's world tile $%02X, tables %s",
                          s.play ? "in play" : "NOT in play", s.place.in ? "" : "(not in) ", s.place.world + 1, s.place.level + 1,
                          s.place.inContent ? "" : " (not entered)", s.level, s.world, s.digit, s.layer ? "laid over" : "not laid over");
            return std::string(text);
        };
        const Seen first = seen(launch(0, 0));
        Check(first.play && first.place.in && first.place.world == 0 && first.place.level == 0 && first.place.inContent &&
                  first.level == 0x09 && first.layer && first.digit == 0x81,
              "campaign: a new game starts at its 1-1, the pack's level A as $09 (" + describe(first) + ")" +
                  (why.empty() ? "" : ": " + why));
        const Seen second = seen(stage(0x03));
        Check(second.play && second.place.world == 0 && second.place.level == 1 && second.level == 0x03 && !second.layer &&
                  second.digit == 0x81,
              "campaign: cleared, its 1-2 is the cartridge's 2-1, as itself (" + describe(second) + ")");
        cart->Smb2u().DebugSaveGame();
        const uint32_t block = Games::SMAS::EnhancedSave::Block(0) + Games::SMAS::EnhancedSave::kSmb2Section;
        const uint8_t savedValid = m.bus.Read8(block + Games::SMAS::EnhancedSave::kCampaignValid);
        const uint8_t savedIn = m.bus.Read8(block + Games::SMAS::EnhancedSave::kCampaignIn);
        const uint8_t savedWorld = m.bus.Read8(block + Games::SMAS::EnhancedSave::kCampaignWorld);
        const uint8_t savedLevel = m.bus.Read8(block + Games::SMAS::EnhancedSave::kCampaignLevel);
        char saved[120];
        std::snprintf(saved, sizeof saved, "campaign: SaveGame records the place (valid %u, in %u, world %u, level %u)", savedValid, savedIn,
                      savedWorld, savedLevel);
        Check(savedValid == 1 && savedIn == 1 && savedWorld == 0 && savedLevel == 1, saved);
        const Seen third = seen(stage(0x03));
        Check(third.play && third.place.world == 1 && third.place.level == 0 && third.level == 0x09 && third.world == 0 && third.layer &&
                  third.digit == 0x82,
              "campaign: a world's last level cleared, its world 2 follows, the pack's level B (" + describe(third) + ")");
        const Seen again = seen(stage(0x02));
        Check(again.play && again.place.world == 1 && again.place.level == 0 && again.level == 0x09 && again.layer,
              "campaign: a game over's continue replays the place's world (" + describe(again) + ")");
        stage(0x03);
        const bool ending = cart->Smb2u().DebugEndingStarted();
        Check(ending, std::string("campaign: its last level cleared, the ending starts (") + (ending ? "it does" : "it does NOT") + ")");
        const Seen resumed = seen(launch(0, 0));
        Check(resumed.play && resumed.place.world == 0 && resumed.place.level == 1 && resumed.level == 0x03,
              "campaign: a new game from the file's world resumes the saved place, its 1-2 (" + describe(resumed) + ")");
        // The editors' leftover 5: a world labelled K of six levels -- the
        // preview shows its own label (SMB2's font has A-Z at $8A, so K is
        // $94) and six squares side by side, the first filled.
        {
            Packs::Campaign k;
            k.game = Packs::Game::Smb2u;
            std::vector<Packs::CampaignLevel> six;
            for (int i = 0; i < 6; ++i) {
                six.push_back({Packs::CampaignLevel::Kind::Cartridge, static_cast<uint8_t>(i / 3), static_cast<uint8_t>(i % 3), ""});
            }
            k.worlds.push_back({"K", 0, false, six});
            const std::vector<Packs::Campaign> kept = pack.campaigns;
            pack.campaigns = {k};
            ClearSmb2Place(m.bus);
            const Seen labelled = seen(launch(0, 0));
            const std::array<uint8_t, 7> want{0xEC, 0xEB, 0xEB, 0xEB, 0xEB, 0xEB, 0xBF};
            char row[64];
            std::snprintf(row, sizeof row, "%02X %02X %02X %02X %02X %02X %02X", squares[0], squares[1], squares[2], squares[3], squares[4],
                          squares[5], squares[6]);
            Check(labelled.play && labelled.digit == 0x94 && squares == want,
                  "campaign: world K of six levels shows as K on the preview, with six squares side by side (" + describe(labelled) +
                      "; squares " + row + ")");
            pack.campaigns = kept;
        }
        campaignOn = false;
        const Seen control = seen(launch(0, 0));
        Check(control.play && !control.place.in && control.level == 0x00 && !control.layer,
              "campaign: the control, without it the same start plays the cartridge's 1-1 (" + describe(control) + ")");
        Packs::ClearExpansion(m.bus);
    }
    std::printf("\nSMB2AREACHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
