#include "Packs/Runtime.h"

#include <vector>

#include "Core/Bus.h"
#include "Packs/Vanilla.h"

namespace Packs {

namespace {

// SMB3's map sprites that pick their own level (CODE_29C06F: the airship,
// the N-Spade, the blue Toad house, the coin ship, the unused fleet); every
// other entry plays the panel under the player. Games/SMB3/Randomizer.cpp's
// LevelByPosition, for the same reason.
bool Smb3PlaysPanel(uint8_t mapSprite) {
    return mapSprite != 0x02 && (mapSprite < 0x09 || mapSprite > 0x0C);
}

} // namespace

std::shared_ptr<const Installed> Installed::Install(const Pack& pack, Soup::Bus& bus, std::string& error) {
    std::shared_ptr<Installed> installed(new Installed());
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
    installed->layout_.MapOnto(bus);
    return installed;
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
        Games::SmbAreaStreams streams{layout_.Place(area.objects), layout_.Place(area.sprites)};
        if (streams.objects == 0 || streams.sprites == 0) {
            error = "level \"" + level.name + "\" does not fit in the free banks";
            return false;
        }
        placed.areas[area.areaByte] = streams;
    }
    smbLevels_[index] = std::move(placed);
    return true;
}

const Installed::SmbLevel* Installed::FindSmb(int g, const Games::SmbAreaQuery& q, uint16_t& key) const {
    key = CanonicalSlot(g, q.world, q.level);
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
        spritesAt[i] = layout_.Reserve(area.sprites.size());
        if (at[i] == 0 || spritesAt[i] == 0) {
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
        layout_.Write(spritesAt[i], area.sprites);
        if (area.identity != 0) identity_[at[i]] = area.identity;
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
        const auto area = level->areas.find(q.area);
        if (area == level->areas.end()) {
            ++self->fellThrough_[static_cast<uint16_t>((g << 8) | q.area)]; // an area the level does not define: the cartridge's
            return;
        }
        streams = area->second;
        ++self->uses_;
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
