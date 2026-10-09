#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Core/Bus.h"
#include "Packs/Pack.h"

// A reskin being edited (docs/EDITOR_PLAN.md, E6 step 4): the bytes it
// changes, over the cartridge's. Every change is a byte inside the game's
// patchable regions (Packs/Graphics.h); a byte set back to the cartridge's
// is no change at all. Saved as runs of only what differs, so a pack holds
// no more of the ROM than the user changed.
namespace Packs {

class ReskinDraft {
public:
    // `rom` gives the cartridge's bytes (Bus::RomImageByte: the image, not
    // a patched view).
    ReskinDraft(Game game, const Soup::Bus& rom) : game_(game), rom_(&rom) {}

    Game ForGame() const { return game_; }
    // A reskin's runs as the draft (refused runs are skipped, as Load would
    // have refused the pack).
    void Load(const Reskin& reskin);
    // The draft as a reskin named `name`: runs of consecutive changed bytes.
    Reskin Save(const std::string& name) const;
    // And as patches for the bus's graphics layer (a live preview).
    std::vector<Soup::RomPatch> Patches() const;

    uint8_t Byte(uint32_t address) const;
    bool Changed(uint32_t address) const { return bytes_.count(address & 0xFFFFFF) != 0; }
    size_t ChangedBytes() const { return bytes_.size(); }
    // No change at all: no byte, page, banked metatile or skin.
    bool Empty() const { return bytes_.empty() && pages_.empty() && objPages_.empty() && banked_.empty() && skins_.empty(); }
    // Each refused (false, nothing changed) outside the game's regions.
    bool SetByte(uint32_t address, uint8_t value);
    bool SetBytes(uint32_t address, const uint8_t* bytes, size_t count);
    // A tile's bytes (32 for 4bpp, 16 for 2bpp), a colour (BGR555, little-
    // endian) and a Map16 word (little-endian).
    bool SetTile(uint32_t address, const std::vector<uint8_t>& bytes) { return SetBytes(address, bytes.data(), bytes.size()); }
    bool SetColour(uint32_t address, uint16_t colour);
    bool SetWord(uint32_t address, uint16_t word);
    uint16_t Word(uint32_t address) const { return static_cast<uint16_t>(Byte(address) | (Byte(address + 1) << 8)); }
    // Every change put back to the cartridge's in [address, address + count).
    void Revert(uint32_t address, size_t count);

    // E9: tiles past VRAM. A page's (BG) or a sprite page's tile `n` (32
    // bytes), a page added (its index + 1; 0 when the pack's 64 are taken),
    // a banked metatile's word (`q`: 0 top-left, 1 top-right, 2 bottom-left,
    // 3 bottom-right) onto a page (0: VRAM), a sprite ID onto a sprite page
    // (0: none), and a page's colours (up to 128; empty: the level's).
    int AddPage(bool sprites);
    bool SetPageTile(bool sprites, int page, int n, const std::vector<uint8_t>& bytes);
    std::vector<uint8_t> PageTile(bool sprites, int page, int n) const;
    bool SetPageColours(bool sprites, int page, const std::vector<uint16_t>& colours);
    std::vector<uint16_t> PageColours(bool sprites, int page) const;
    bool SetBanked(uint32_t metatile, int q, int page);
    std::array<uint8_t, 4> Banked(uint32_t metatile) const;
    bool SetSpriteSkin(uint16_t id, int page);
    int SpriteSkin(uint16_t id) const;
    int Pages(bool sprites) const { return static_cast<int>(sprites ? objPages_.size() : pages_.size()); }
    // Pages of tiles in use (the highest tile set + 1).
    int PageTiles(bool sprites, int page) const;

    bool operator==(const ReskinDraft& other) const {
        return game_ == other.game_ && bytes_ == other.bytes_ && pages_ == other.pages_ && objPages_ == other.objPages_ &&
               banked_ == other.banked_ && skins_ == other.skins_;
    }

private:
    Game game_;
    const Soup::Bus* rom_;
    std::map<uint32_t, uint8_t> bytes_; // by LoROM address: the changed ones
    std::vector<GfxPage> pages_, objPages_;
    std::map<uint32_t, std::array<uint8_t, 4>> banked_;
    std::map<uint16_t, uint8_t> skins_;
};

} // namespace Packs
