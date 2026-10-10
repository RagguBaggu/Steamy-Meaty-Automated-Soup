#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Games/Common/LevelSource.h"
#include "Packs/Layout.h"
#include "Packs/Music.h"
#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// A pack made playable (docs/EDITOR_PLAN.md §2): every level laid out once in
// the free banks and mapped onto the bus, and the options that point each
// game at them (Games/Common/LevelSource.h). A level plays in the slots that
// name it, and anywhere a start names it by its index in Pack::levels
// (ForeignStart::packLevel, the pack-level content ID). The sources hold the
// Installed they came from, so they stay valid for as long as a game keeps
// its options.
namespace Packs {

// A reskin as a game applies it (Games::GfxPatchSet): its runs as ROM
// patches, its pages as guest-bank images at its game's BG character base,
// its sprite pages, and its tables (docs/EDITOR_PLAN.md, E6 and E9).
Games::ReskinPatches BuildReskinPatches(const Reskin& reskin);

class Installed : public std::enable_shared_from_this<Installed> {
public:
    // Null, with `error` set, when a level does not fit or a slot is invalid.
    // Map before anything builds a guest machine (Layout::MapOnto).
    // `assets` (optional) is what the pack's music is made with when it
    // names one of the games' tracks (Packs/Music.h); without it, only the
    // pack's own music files play.
    static std::shared_ptr<const Installed> Install(const Pack& pack, Soup::Bus& bus, std::string& error,
                                                    const Assets::AssetStore* assets = nullptr);

    // SMB1 (Game::Smb1) and The Lost Levels (Game::Smbll).
    Games::SmbLevelEntry SmbEntry(Game game) const;
    Games::SmbLevelSource SmbSource(Game game) const;
    // And the music a pack gives an area (Pack::areaMusic, a level's own
    // areas' SmbArea::music first), for SMB1 and The Lost Levels.
    Games::SmbAreaMusic SmbMusic(Game game) const;
    // And the pack's campaign for that game (Pack::campaigns), its levels
    // resolved and its empty worlds left out; null when it has none.
    Games::SmbCampaignPtr SmbCampaign(Game game) const {
        return smbCampaigns_[game == Game::Smbll ? 1 : game == Game::Smb2u ? 2 : 0];
    }
    // SMB3.
    Games::Smb3LevelSource Smb3Source() const;
    Games::Smb3LevelIdentity Smb3Identity() const;
    // And the music a pack gives an SMB3 area: a pack area's own
    // (Smb3Area::music), else Pack::areaMusic for the address it answers as.
    Games::Smb3AreaMusic Smb3Music() const;
    // And an SMB2 area's (Pack::areaMusic; SMB2's own levels are E8's).
    Games::Smb2AreaMusic Smb2Music() const;
    // SMB2's levels (E8): a slot's (its level ID) or a start's pack level,
    // as Smb2PackLevel -- the host it plays as, its world, the bank its data
    // is in, and its rows of the area tables over the host's.
    Games::Smb2LevelSource Smb2Source() const;
    // The reskin a pack gives an area (E6), found as the music is: a pack
    // area's own (SmbArea::reskin, Smb3Area::reskin), else Pack::areaReskins
    // for the cartridge's area (SMB3: the address the area answers as).
    Games::SmbAreaReskin SmbReskin(Game game) const;
    Games::Smb3AreaReskin Smb3Reskin() const;
    Games::Smb2AreaReskin Smb2Reskin() const; // (a pack level's own: Smb2PackLevel::reskin)
    // A reskin's patches by name (null: no such reskin).
    Games::ReskinPatches Reskin(const std::string& name) const;
    // SMB3's maps, in campaign order, each ready to be laid into its slot
    // (Packs/MapOverlay.h); null when the pack has none.
    Games::Smb3Maps Smb3Maps() const { return smb3Maps_; }
    // Whether they replace the cartridge's worlds or are added to them.
    MapMode Smb3MapMode() const { return mapMode_; }

    const Layout& Placed() const { return layout_; }
    // How many times a source has handed out a pack's area: coverage for
    // the checks. And the SMB1/SMBLL areas a pack level asked for that it
    // does not define (the cartridge's were used), as game << 8 | area byte.
    int Uses() const { return uses_; }
    const std::map<uint16_t, int>& FellThrough() const { return fellThrough_; }
    // And the SMB1/SMBLL area loads in slots the pack does not play, as
    // game << 12 | world << 4 | level-ID index.
    const std::map<uint16_t, int>& OtherSlots() const { return otherSlots_; }

private:
    Installed() = default;
    struct SmbLevel {
        int g = 0; // 0 SMB1, 1 SMBLL
        uint8_t entry = 0;
        std::map<uint8_t, Games::SmbAreaStreams> areas; // by area byte, bits 0-6
        std::map<uint8_t, MusicChoice> music;          // the same, the areas that have their own
        std::map<uint8_t, std::string> reskin;         // the same, the areas that name a reskin
    };
    struct Smb3Level {
        uint32_t level = 0;
        uint32_t sprites = 0;
        uint8_t tileset = 0;
        std::vector<std::pair<uint32_t, uint32_t>> areas; // every area's level and sprite list, placed
    };
    bool PlaceSmb(int index, const Level& level, std::string& error);
    // The level a query plays: the start's pack level, else the slot's
    // (`key`: the canonical slot, for OtherSlots). Null: the cartridge's.
    const SmbLevel* FindSmb(int g, const Games::SmbAreaQuery& q, uint16_t& key) const;
    // A query's slot as the level-ID table sees it. The game reads entry
    // relative[world] + index, so (world 2, index 4) past a four-index world
    // is world 3's index 0 -- which the game passes through on its way into
    // a new world. Both name the same entry, so both are the same slot.
    uint16_t CanonicalSlot(int g, uint8_t world, uint8_t index) const;
    std::vector<uint8_t> levelIdStart_[2]; // per game: each world's first level-ID entry (empty: keys as given)
    bool PlaceSmb3(int index, const Level& level, std::string& error);
    bool PlaceSmb2(int index, const Level& level, const Soup::Bus& bus, std::string& error);
    std::map<int, Games::Smb2PackLevel> smb2Levels_; // SMB2's levels, by index in Pack::levels
    std::map<int, std::vector<MusicChoice>> smb2Music_; // and their sublevels' music
    std::map<int, std::vector<std::string>> smb2Reskins_; // and reskins
    std::map<uint16_t, int> smb2_;                   // slot (level ID) -> level
    bool PlaceSmb3Maps(const Pack& pack, const Soup::Bus& bus, std::string& error);

    Layout layout_;
    std::map<int, SmbLevel> smbLevels_;   // SMB1's and SMBLL's levels, by index in Pack::levels
    std::map<int, Smb3Level> smb3Levels_; // SMB3's
    std::map<uint16_t, int> smb_[2];      // [0] SMB1, [1] SMBLL: slot (world << 4 | level-ID index) -> level
    std::map<uint16_t, int> smb3_;        // map panel -> level
    Games::SmbCampaignPtr smbCampaigns_[3]; // [0] SMB1, [1] SMBLL, [2] SMB2
    Games::Smb3Maps smb3Maps_;
    Pack music_;                                  // the pack's music files and its areas' choices (Pack::areaMusic)
    const Assets::AssetStore* musicAssets_ = nullptr;
    mutable MusicCache musicCache_;
    std::optional<Soup::Audio::ISongProvider::SongReplacement> Music(const MusicChoice& choice) const;
    MapMode mapMode_ = MapMode::Replace;
    std::map<uint32_t, uint32_t> identity_; // SMB3: a placed area's address -> the address it answers as
    std::map<uint32_t, MusicChoice> smb3Music_; // SMB3: a placed area's address -> its own music
    std::map<uint32_t, std::string> smb3Reskin_; // SMB3: a placed area's address -> its reskin
    std::map<std::string, Games::ReskinPatches> reskins_; // Pack::reskins, as patches
    std::vector<Pack::AreaReskin> areaReskins_;
    mutable int uses_ = 0;
    mutable std::map<uint16_t, int> fellThrough_;
    mutable std::map<uint16_t, int> otherSlots_;
};

} // namespace Packs
