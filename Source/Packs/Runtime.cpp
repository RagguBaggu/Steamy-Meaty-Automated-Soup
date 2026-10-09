#include "Packs/Runtime.h"

#include <algorithm>
#include <vector>

#include "Core/Bus.h"
#include "Packs/MapOverlay.h"
#include "Packs/Vanilla.h"

namespace Packs {

namespace {

// A square of `map` as the game puts the player there: the camera where the
// map engine's edge scroll (CODE_238D15) would leave it -- half a screen back
// in a screen's first $21 pixels, half on at $D0 or more, as far as the map
// goes, and not on a map with no edge scroll.
Games::Smb3MapOverlay::PipeExit Arrival(const Map& map, const MapCell& to) {
    Games::Smb3MapOverlay::PipeExit exit{to.screen, to.column, to.row, static_cast<uint16_t>(to.screen * 256)};
    const uint8_t xLo = static_cast<uint8_t>(to.column << 4);
    if (!(map.style.features & kFeatureNoEdgeScroll)) {
        if (xLo < 0x21 && exit.camera > 0) exit.camera = static_cast<uint16_t>(exit.camera - 0x80);
        else if (xLo >= 0xD0 && exit.camera + 0x80 <= (map.screens - 1) * 256) exit.camera = static_cast<uint16_t>(exit.camera + 0x80);
    }
    return exit;
}

// SMB3's map sprites that pick their own level (CODE_29C06F: the airship,
// the N-Spade, the blue Toad house, the coin ship, the unused fleet); every
// other entry plays the panel under the player. Games/SMB3/Randomizer.cpp's
// LevelByPosition, for the same reason.
bool Smb3PlaysPanel(uint8_t mapSprite) {
    return mapSprite != 0x02 && (mapSprite < 0x09 || mapSprite > 0x0C);
}

} // namespace

std::shared_ptr<const Installed> Installed::Install(const Pack& pack, Soup::Bus& bus, std::string& error,
                                                    const Assets::AssetStore* assets) {
    std::shared_ptr<Installed> installed(new Installed());
    installed->music_.musicFiles = pack.musicFiles;
    installed->music_.areaMusic = pack.areaMusic;
    for (const Packs::Reskin& reskin : pack.reskins) {
        auto patches = std::make_shared<std::vector<Soup::RomPatch>>();
        for (const GfxRun& run : reskin.runs) patches->push_back({run.address, run.bytes});
        installed->reskins_[reskin.name] = std::move(patches);
    }
    installed->areaReskins_ = pack.areaReskins;
    installed->musicAssets_ = assets;
    // Each world's first level-ID entry, for CanonicalSlot. A bus without the
    // cartridge's tables (world 1 must start at entry 0) keys slots as given.
    for (Game game : {Game::Smb1, Game::Smbll}) {
        std::vector<uint8_t>& starts = installed->levelIdStart_[game == Game::Smb1 ? 0 : 1];
        for (int w = 0; w < SmbWorlds(game); ++w) starts.push_back(SmbLevelIdStart(bus, game, static_cast<uint8_t>(w)));
        if (starts[0] != 0) starts.clear();
    }
    // Every level once, whether a slot plays it or not: a start may name it
    // (ForeignStart::packLevel). SMB2's wait for E8.
    for (size_t i = 0; i < pack.levels.size(); ++i) {
        const Level& level = pack.levels[i];
        bool ok = true;
        switch (level.game) {
            case Game::Smb1:
            case Game::Smbll: ok = installed->PlaceSmb(static_cast<int>(i), level, error); break;
            case Game::Smb3: ok = installed->PlaceSmb3(static_cast<int>(i), level, error); break;
            case Game::Smb2u: break;
        }
        if (!ok) return nullptr;
    }
    for (const Slot& slot : pack.slots) {
        const Level* level = pack.Find(slot.level);
        if (level == nullptr) {
            error = "slot names a level the pack does not have: " + slot.level;
            return nullptr;
        }
        if (level->game != slot.game) {
            error = "level \"" + level->name + "\" is " + GameName(level->game) + "'s, played in a " +
                    GameName(slot.game) + " slot";
            return nullptr;
        }
        const int index = static_cast<int>(level - pack.levels.data());
        switch (slot.game) {
            case Game::Smb1:
            case Game::Smbll: {
                const int g = slot.game == Game::Smb1 ? 0 : 1;
                installed->smb_[g][installed->CanonicalSlot(g, static_cast<uint8_t>(slot.slot >> 4),
                                                            static_cast<uint8_t>(slot.slot & 0x0F))] = index;
                break;
            }
            case Game::Smb3: installed->smb3_[slot.slot] = index; break;
            case Game::Smb2u: error = "SMB2 levels are not supported yet (docs/EDITOR_PLAN.md, E8)"; return nullptr;
        }
    }
    // The SMB1 / The Lost Levels campaigns (E5 step 4): what each world
    // shows, what it counts as, and its levels by content ID.
    for (const Campaign& campaign : pack.campaigns) {
        auto playable = std::make_shared<Games::SmbCampaign>();
        playable->add = campaign.mode == CampaignMode::Add;
        for (size_t w = 0; w < campaign.worlds.size(); ++w) {
            const CampaignWorld& world = campaign.worlds[w];
            if (world.levels.empty()) continue;
            Games::SmbCampaignWorld out;
            const std::optional<uint8_t> tile = CampaignLabelTile(CampaignShownLabel(campaign, w));
            out.shown = static_cast<uint8_t>(tile ? *tile - 1 : 0x23); // past Z: the font's last tile
            out.countsAs = world.countsAs;
            out.hard = world.hard;
            for (const CampaignLevel& level : world.levels) {
                Games::SmbCampaignLevel l;
                if (level.kind == CampaignLevel::Kind::Pack) {
                    const Level* found = pack.Find(level.name);
                    if (found == nullptr || found->game != campaign.game) {
                        error = "the campaign names level \"" + level.name + "\", which the pack does not have for that game";
                        return nullptr;
                    }
                    l.packLevel = static_cast<int16_t>(found - pack.levels.data());
                } else {
                    l.world = level.world;
                    l.display = level.level;
                }
                out.levels.push_back(l);
            }
            playable->worlds.push_back(std::move(out));
        }
        if (!playable->worlds.empty()) installed->smbCampaigns_[campaign.game == Game::Smbll ? 1 : 0] = playable;
    }
    if (!pack.maps.empty() && !installed->PlaceSmb3Maps(pack, bus, error)) return nullptr;
    installed->layout_.MapOnto(bus);
    return installed;
}

bool Installed::PlaceSmb3Maps(const Pack& pack, const Soup::Bus& bus, std::string& error) {
    // A map's panels as the overlay writes them: the cartridge's own, the
    // pack's SMB3 levels where they were placed, and -- until a panel can
    // play another game's level (E2 step 6) or the randomizer fills one --
    // world 1's first level standing in, so nothing reads stray bytes. A
    // panel leading to another map stands in the same way: the game takes it
    // for a link before the level is loaded.
    const PanelResolver vanilla = VanillaPanels(bus);
    uint8_t standInTileset = 0;
    uint32_t standInLevel = 0, standInSprites = 0;
    {
        PanelContent first;
        first.vanilla = 0x0204; // 1-1
        std::string ignored;
        vanilla(first, standInTileset, standInLevel, standInSprites, ignored);
    }
    // A pipe panel's trip: the first of the cartridge's own map pipes (map
    // tile $BC) -- its level, whose exit the game points at the pipe's other
    // end (Smb3MapOverlay::pipes).
    std::optional<PanelContent> pipeLevel;
    for (uint8_t world = 0; world < 8 && !pipeLevel; ++world) {
        const std::optional<Map> cartridgeMap = Smb3VanillaMap(bus, world, "");
        for (const MapPanel& panel : cartridgeMap ? cartridgeMap->panels : std::vector<MapPanel>{}) {
            if (cartridgeMap->Tile(panel.cell) == 0xBC) {
                pipeLevel = panel.content;
                break;
            }
        }
    }
    const PanelResolver resolve = [&](const PanelContent& content, uint8_t& tileset, uint32_t& level, uint32_t& sprites,
                                      std::string& why) {
        switch (content.kind) {
            case PanelContent::Kind::Vanilla: return vanilla(content, tileset, level, sprites, why);
            case PanelContent::Kind::MapLink:
            case PanelContent::Kind::Pipe:
                if (content.kind == PanelContent::Kind::MapLink && !content.viaPipe) {
                    // Taken for a link before the level is loaded.
                    tileset = standInTileset;
                    level = standInLevel;
                    sprites = standInSprites;
                    return true;
                }
                if (!pipeLevel) {
                    why = "the cartridge's map pipes were not found";
                    return false;
                }
                return vanilla(*pipeLevel, tileset, level, sprites, why);
            case PanelContent::Kind::PackLevel: {
                const Level* named = pack.Find(content.level);
                const auto placed = named ? smb3Levels_.find(static_cast<int>(named - pack.levels.data())) : smb3Levels_.end();
                if (placed == smb3Levels_.end()) {
                    why = "a panel opens \"" + content.level + "\", which is not one of the pack's SMB3 levels";
                    return false;
                }
                tileset = placed->second.tileset;
                level = placed->second.level;
                sprites = placed->second.sprites;
                return true;
            }
            default:
                tileset = standInTileset;
                level = standInLevel;
                sprites = standInSprites;
                return true;
        }
    };
    auto maps = std::make_shared<std::vector<Games::Smb3MapOverlay>>();
    for (const Map& map : pack.maps) {
        if (map.Node()) {
            // The cartridge's own world: nothing to lay out.
            Games::Smb3MapOverlay node;
            node.node = true;
            node.world = static_cast<uint8_t>(map.cartridgeWorld);
            node.hasStart = false;
            node.screens = std::max<uint8_t>(map.screens, 1);
            node.features = PresetFeatures(node.world);
            node.darkScreens = PresetDarkScreens(node.world);
            maps->push_back(std::move(node));
            continue;
        }
        std::optional<Games::Smb3MapOverlay> overlay = BuildMapOverlay(map, bus, resolve, MapPlacement::Front, error);
        if (!overlay) {
            error = "map \"" + map.name + "\": " + error;
            return false;
        }
        // Its links: a panel naming another map, and a warp pipe of the
        // cartridge's (its world in the tileset nibble) leading to the pack's
        // first map in that world.
        for (const MapPanel& panel : map.panels) {
            const uint16_t key = static_cast<uint16_t>((panel.cell.row << 8) | (panel.cell.screen << 4) | panel.cell.column);
            int target = -1;
            Games::Smb3MapOverlay::Link link;
            if (panel.content.kind == PanelContent::Kind::MapLink) {
                const Map* to = pack.FindMap(panel.content.level);
                target = to ? static_cast<int>(to - pack.maps.data()) : -1;
                if (to && panel.content.arrive) link.arrival = Arrival(*to, panel.content.to);
                link.viaPipe = panel.content.viaPipe;
            } else if (panel.content.kind == PanelContent::Kind::Vanilla && (panel.content.vanilla >> 12) == 8 &&
                       pack.mapMode == MapMode::Replace) {
                // (In Add mode a cartridge pipe leads to the cartridge's world.)
                uint8_t world = 0;
                uint32_t ignored = 0;
                std::string why;
                if (vanilla(panel.content, world, ignored, ignored, why)) {
                    for (size_t i = 0; i < pack.maps.size() && target < 0; ++i) {
                        if (MapSlot(pack.maps[i]) == world) target = static_cast<int>(i);
                    }
                }
            }
            if (panel.content.kind == PanelContent::Kind::Pipe) overlay->pipes.push_back({key, Arrival(map, panel.content.to)});
            if (panel.content.kind == PanelContent::Kind::OtherGame) {
                Games::ForeignRequest request;
                request.gameX2 = static_cast<uint8_t>((static_cast<uint8_t>(panel.content.game) + 1) * 2);
                request.slot = 0xFFFF; // not a randomizer slot
                if (!panel.content.level.empty()) {
                    const Level* level = pack.Find(panel.content.level);
                    if (!level || level->game != panel.content.game || level->game == Game::Smb2u) {
                        error = "map \"" + map.name + "\": a panel's level \"" + panel.content.level +
                                "\" is not one of the pack's levels for that game";
                        return false;
                    }
                    request.start.packLevel = static_cast<int16_t>(level - pack.levels.data());
                } else {
                    request.start.world = panel.content.world;
                    request.start.level = panel.content.levelIndex;
                }
                overlay->foreign.push_back(
                    {static_cast<uint16_t>((panel.cell.row << 8) | (panel.cell.screen << 4) | panel.cell.column), request});
            }
            if (panel.content.kind == PanelContent::Kind::PackLevel) {
                overlay->packLevels.push_back(
                    static_cast<uint16_t>((panel.cell.row << 8) | (panel.cell.screen << 4) | panel.cell.column));
            }
            if (target >= 0) {
                link.panel = key;
                link.target = target;
                overlay->links.push_back(link);
            }
        }
        if (map.label.size() == 1 && map.label[0] >= '0' && map.label[0] <= '9') {
            overlay->shownDigit = static_cast<int8_t>(map.label[0] - '0');
        }
        overlay->music = Music(map.musicChoice);
        overlay->musicSongs = {map.music, map.returnMusic};
        maps->push_back(std::move(*overlay));
    }
    smb3Maps_ = std::move(maps);
    mapMode_ = pack.mapMode;
    return true;
}

bool Installed::PlaceSmb(int index, const Level& level, std::string& error) {
    if (level.smbAreas.empty()) {
        error = "level \"" + level.name + "\" has no areas";
        return false;
    }
    SmbLevel placed;
    placed.g = level.game == Game::Smb1 ? 0 : 1;
    placed.entry = level.smbAreas[0].areaByte;
    for (const SmbArea& area : level.smbAreas) {
        // Keyed by bits 0-6, as LoadLevelHeader reads the area: bit 7 is the
        // sprite list's page flag an area change carries into $0750 ($A5
        // is $25). Of two areas alike there, the first is the one played.
        const uint8_t key = static_cast<uint8_t>(area.areaByte & 0x7F);
        if (placed.areas.count(key)) continue;
        Games::SmbAreaStreams streams{layout_.Place(area.objects), layout_.Place(area.sprites)};
        if (streams.objects == 0 || streams.sprites == 0) {
            error = "level \"" + level.name + "\" does not fit in the free banks";
            return false;
        }
        placed.areas[key] = streams;
        if (area.music.kind != MusicChoice::Kind::Original) placed.music[key] = area.music;
        if (!area.reskin.empty()) placed.reskin[key] = area.reskin;
    }
    smbLevels_[index] = std::move(placed);
    return true;
}

const Installed::SmbLevel* Installed::FindSmb(int g, const Games::SmbAreaQuery& q, uint16_t& key) const {
    key = CanonicalSlot(g, q.world, q.level);
    if (q.packLevel == Games::kCartridgeLevelOnly) return nullptr; // a campaign's cartridge level
    int index = q.packLevel;
    if (index < 0) {
        const auto slot = smb_[g].find(key);
        if (slot == smb_[g].end()) return nullptr;
        index = slot->second;
    }
    const auto level = smbLevels_.find(index);
    return level != smbLevels_.end() && level->second.g == g ? &level->second : nullptr;
}

uint16_t Installed::CanonicalSlot(int g, uint8_t world, uint8_t index) const {
    const std::vector<uint8_t>& starts = levelIdStart_[g];
    if (world >= starts.size()) return static_cast<uint16_t>((world << 4) | index);
    const uint8_t entry = static_cast<uint8_t>(starts[world] + index); // as the game adds it, 8-bit
    for (size_t w = starts.size(); w-- > 0;) {
        if (entry >= starts[w]) return static_cast<uint16_t>((w << 4) | (entry - starts[w]));
    }
    return static_cast<uint16_t>((world << 4) | index);
}

bool Installed::PlaceSmb3(int index, const Level& level, std::string& error) {
    const size_t n = level.smb3Areas.size();
    if (n == 0) {
        error = "level \"" + level.name + "\" has no areas";
        return false;
    }
    // Every area's room first, so a header can name any of them (a second
    // area's header may point back at the first).
    std::vector<uint32_t> at(n), spritesAt(n);
    for (size_t i = 0; i < n; ++i) {
        const Smb3Area& area = level.smb3Areas[i];
        if (area.level.size() < 13) {
            error = "level \"" + level.name + "\": an area is shorter than its 13-byte header";
            return false;
        }
        at[i] = layout_.Reserve(area.level.size());
        // A Toad house: no list, its chest's settings as the pointer.
        spritesAt[i] = area.sprites.empty() ? area.chest : layout_.Reserve(area.sprites.size());
        if (at[i] == 0 || (!area.sprites.empty() && spritesAt[i] == 0)) {
            error = "level \"" + level.name + "\" does not fit in the free banks";
            return false;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const Smb3Area& area = level.smb3Areas[i];
        std::vector<uint8_t> bytes = area.level;
        if (area.alternate >= 0) {
            if (static_cast<size_t>(area.alternate) >= n) {
                error = "level \"" + level.name + "\": an area names a second area it does not have";
                return false;
            }
            const uint32_t l = at[static_cast<size_t>(area.alternate)];
            const uint32_t s = spritesAt[static_cast<size_t>(area.alternate)];
            for (int k = 0; k < 3; ++k) {
                bytes[k] = static_cast<uint8_t>(l >> (8 * k));
                bytes[3 + k] = static_cast<uint8_t>(s >> (8 * k));
            }
        }
        layout_.Write(at[i], bytes);
        if (!area.sprites.empty()) layout_.Write(spritesAt[i], area.sprites);
        if (area.identity != 0) identity_[at[i]] = area.identity;
        if (area.music.kind != MusicChoice::Kind::Original) smb3Music_[at[i]] = area.music;
        if (!area.reskin.empty()) smb3Reskin_[at[i]] = area.reskin;
    }
    smb3Levels_[index] = {at[0], spritesAt[0], level.smb3Tileset};
    return true;
}

Games::SmbLevelEntry Installed::SmbEntry(Game game) const {
    const int g = game == Game::Smb1 ? 0 : 1;
    return [self = shared_from_this(), g](const Games::SmbAreaQuery& slot, uint8_t& area) {
        uint16_t key = 0;
        if (const SmbLevel* level = self->FindSmb(g, slot, key)) area = level->entry;
    };
}

Games::SmbLevelSource Installed::SmbSource(Game game) const {
    const int g = game == Game::Smb1 ? 0 : 1;
    return [self = shared_from_this(), g](const Games::SmbAreaQuery& q, Games::SmbAreaStreams& streams) {
        uint16_t key = 0;
        const SmbLevel* level = self->FindSmb(g, q, key);
        if (level == nullptr) {
            ++self->otherSlots_[static_cast<uint16_t>((g << 12) | key)];
            return;
        }
        const auto area = level->areas.find(static_cast<uint8_t>(q.area & 0x7F));
        if (area == level->areas.end()) {
            ++self->fellThrough_[static_cast<uint16_t>((g << 8) | q.area)]; // an area the level does not define: the cartridge's
            return;
        }
        streams = area->second;
        ++self->uses_;
    };
}

std::optional<Soup::Audio::ISongProvider::SongReplacement> Installed::Music(const MusicChoice& choice) const {
    return ResolveMusic(music_, choice, musicAssets_, musicCache_);
}

Games::SmbAreaMusic Installed::SmbMusic(Game game) const {
    const int g = game == Game::Smb1 ? 0 : 1;
    return [self = shared_from_this(), g, game](const Games::SmbAreaQuery& q) -> std::optional<Soup::Audio::ISongProvider::SongReplacement> {
        // The pack's level in that slot: its own area's choice.
        uint16_t key = 0;
        if (const SmbLevel* level = self->FindSmb(g, q, key)) {
            if (const auto own = level->music.find(static_cast<uint8_t>(q.area & 0x7F)); own != level->music.end()) {
                return self->Music(own->second);
            }
        }
        // Else the cartridge's area, as the pack gives it: by bits 0-6, what
        // LoadLevelHeader reads ($0750's bit 7 is a sprite list page flag
        // an area change can carry in).
        for (const Pack::AreaMusic& a : self->music_.areaMusic) {
            if (a.game == game && (a.area & 0x7F) == (q.area & 0x7F)) return self->Music(a.music);
        }
        return std::nullopt;
    };
}

Games::Smb3AreaMusic Installed::Smb3Music() const {
    return [self = shared_from_this()](uint32_t address) -> std::optional<Soup::Audio::ISongProvider::SongReplacement> {
        if (const auto own = self->smb3Music_.find(address); own != self->smb3Music_.end()) return self->Music(own->second);
        const auto identity = self->identity_.find(address);
        const uint32_t as = identity != self->identity_.end() ? identity->second : address;
        for (const Pack::AreaMusic& a : self->music_.areaMusic) {
            if (a.game == Game::Smb3 && a.area == as) return self->Music(a.music);
        }
        return std::nullopt;
    };
}

Games::ReskinPatches Installed::Reskin(const std::string& name) const {
    const auto it = reskins_.find(name);
    return it != reskins_.end() ? it->second : nullptr;
}

Games::SmbAreaReskin Installed::SmbReskin(Game game) const {
    const int g = game == Game::Smb1 ? 0 : 1;
    return [self = shared_from_this(), g, game](const Games::SmbAreaQuery& q) -> Games::ReskinPatches {
        uint16_t key = 0;
        if (const SmbLevel* level = self->FindSmb(g, q, key)) {
            if (const auto own = level->reskin.find(static_cast<uint8_t>(q.area & 0x7F)); own != level->reskin.end()) {
                return self->Reskin(own->second);
            }
        }
        for (const Pack::AreaReskin& a : self->areaReskins_) {
            if (a.game == game && (a.area & 0x7F) == (q.area & 0x7F)) return self->Reskin(a.reskin);
        }
        return nullptr;
    };
}

Games::Smb3AreaReskin Installed::Smb3Reskin() const {
    return [self = shared_from_this()](uint32_t address) -> Games::ReskinPatches {
        if (const auto own = self->smb3Reskin_.find(address); own != self->smb3Reskin_.end()) return self->Reskin(own->second);
        const auto identity = self->identity_.find(address);
        const uint32_t as = identity != self->identity_.end() ? identity->second : address;
        for (const Pack::AreaReskin& a : self->areaReskins_) {
            if (a.game == Game::Smb3 && a.area == as) return self->Reskin(a.reskin);
        }
        return nullptr;
    };
}

Games::Smb2AreaMusic Installed::Smb2Music() const {
    return [self = shared_from_this()](uint16_t area) -> std::optional<Soup::Audio::ISongProvider::SongReplacement> {
        for (const Pack::AreaMusic& a : self->music_.areaMusic) {
            if (a.game == Game::Smb2u && a.area == area) return self->Music(a.music);
        }
        return std::nullopt;
    };
}

Games::Smb3LevelSource Installed::Smb3Source() const {
    return [self = shared_from_this()](const Games::Smb3LevelQuery& q, Games::Smb3LevelPointers& p) {
        if (!Smb3PlaysPanel(q.mapSprite)) return;
        int index = q.packLevel;
        if (index < 0) {
            const auto slot = self->smb3_.find(q.panel);
            if (slot == self->smb3_.end()) return;
            index = slot->second;
        }
        const auto it = self->smb3Levels_.find(index);
        if (it == self->smb3Levels_.end()) return;
        p.level = it->second.level;
        p.sprites = it->second.sprites;
        p.tileset = it->second.tileset;
        ++self->uses_;
    };
}

Games::Smb3LevelIdentity Installed::Smb3Identity() const {
    if (identity_.empty()) return {};
    return [self = shared_from_this()](uint32_t address) {
        const auto it = self->identity_.find(address);
        return it == self->identity_.end() ? address : it->second;
    };
}

} // namespace Packs
