#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Games/Common/LevelSource.h"
#include "Packs/Layout.h"
#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// A pack made playable (docs/EDITOR_PLAN.md §2): every level its slots play
// laid out in the free banks and mapped onto the bus, and the options that
// point each game at them (Games/Common/LevelSource.h). The sources hold the
// Installed they came from, so they stay valid for as long as a game keeps
// its options.
namespace Packs {

class Installed : public std::enable_shared_from_this<Installed> {
public:
    // Null, with `error` set, when a level does not fit or a slot is invalid.
    // Map before anything builds a guest machine (Layout::MapOnto).
    static std::shared_ptr<const Installed> Install(const Pack& pack, Soup::Bus& bus, std::string& error);

    // SMB1 (Game::Smb1) and The Lost Levels (Game::Smbll).
    Games::SmbLevelEntry SmbEntry(Game game) const;
    Games::SmbLevelSource SmbSource(Game game) const;
    // SMB3.
    Games::Smb3LevelSource Smb3Source() const;
    Games::Smb3LevelIdentity Smb3Identity() const;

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
        uint8_t entry = 0;
        std::map<uint8_t, Games::SmbAreaStreams> areas; // by area byte
    };
    struct Smb3Level {
        uint32_t level = 0;
        uint32_t sprites = 0;
        uint8_t tileset = 0;
    };
    bool PlaceSmb(Game game, uint16_t slot, const Level& level, std::string& error);
    // A query's slot as the level-ID table sees it. The game reads entry
    // relative[world] + index, so (world 2, index 4) past a four-index world
    // is world 3's index 0 -- which the game passes through on its way into
    // a new world. Both name the same entry, so both are the same slot.
    uint16_t CanonicalSlot(int g, uint8_t world, uint8_t index) const;
    std::vector<uint8_t> levelIdStart_[2]; // per game: each world's first level-ID entry (empty: keys as given)
    bool PlaceSmb3(uint16_t panel, const Level& level, std::string& error);

    Layout layout_;
    std::map<uint16_t, SmbLevel> smb_[2]; // [0] SMB1, [1] SMBLL; by slot (world << 4 | level-ID index)
    std::map<uint16_t, Smb3Level> smb3_;  // by map panel
    std::map<uint32_t, uint32_t> identity_; // SMB3: a placed area's address -> the address it answers as
    mutable int uses_ = 0;
    mutable std::map<uint16_t, int> fellThrough_;
    mutable std::map<uint16_t, int> otherSlots_;
};

} // namespace Packs
