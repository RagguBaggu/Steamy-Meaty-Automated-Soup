#include "Packs/ReskinDraft.h"

#include "Packs/Graphics.h"

namespace Packs {

void ReskinDraft::Load(const Reskin& reskin) {
    bytes_.clear();
    for (const GfxRun& run : reskin.runs) SetBytes(run.address, run.bytes.data(), run.bytes.size());
    pages_ = reskin.pages;
    objPages_ = reskin.objPages;
    banked_.clear();
    for (const BankedMetatile& b : reskin.banked) banked_[b.metatile] = b.page;
    skins_.clear();
    for (const Packs::SpriteSkin& sk : reskin.sprites) skins_[sk.id] = sk.page;
}

int ReskinDraft::AddPage(bool sprites) {
    if (pages_.size() + objPages_.size() >= kGfxPagesMax) return 0;
    std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    list.emplace_back();
    return static_cast<int>(list.size());
}

bool ReskinDraft::SetPageTile(bool sprites, int page, int n, const std::vector<uint8_t>& bytes) {
    std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    const size_t limit = sprites ? kObjPageTiles : kGfxPageTiles;
    if (page < 1 || page > static_cast<int>(list.size()) || n < 0 || static_cast<size_t>(n) >= limit || bytes.size() != 32) return false;
    std::vector<uint8_t>& tiles = list[static_cast<size_t>(page - 1)].tiles;
    if (tiles.size() < static_cast<size_t>(n + 1) * 32) tiles.resize(static_cast<size_t>(n + 1) * 32, 0);
    std::copy(bytes.begin(), bytes.end(), tiles.begin() + static_cast<ptrdiff_t>(n) * 32);
    return true;
}

std::vector<uint8_t> ReskinDraft::PageTile(bool sprites, int page, int n) const {
    const std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    if (page < 1 || page > static_cast<int>(list.size()) || n < 0) return std::vector<uint8_t>(32, 0);
    const std::vector<uint8_t>& tiles = list[static_cast<size_t>(page - 1)].tiles;
    if (static_cast<size_t>(n + 1) * 32 > tiles.size()) return std::vector<uint8_t>(32, 0);
    return std::vector<uint8_t>(tiles.begin() + static_cast<ptrdiff_t>(n) * 32, tiles.begin() + static_cast<ptrdiff_t>(n + 1) * 32);
}

int ReskinDraft::PageTiles(bool sprites, int page) const {
    const std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    if (page < 1 || page > static_cast<int>(list.size())) return 0;
    return static_cast<int>(list[static_cast<size_t>(page - 1)].tiles.size() / 32);
}

bool ReskinDraft::SetPageColours(bool sprites, int page, const std::vector<uint16_t>& colours) {
    std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    if (page < 1 || page > static_cast<int>(list.size()) || colours.size() > 128) return false;
    list[static_cast<size_t>(page - 1)].colours = colours;
    return true;
}

std::vector<uint16_t> ReskinDraft::PageColours(bool sprites, int page) const {
    const std::vector<GfxPage>& list = sprites ? objPages_ : pages_;
    if (page < 1 || page > static_cast<int>(list.size())) return {};
    return list[static_cast<size_t>(page - 1)].colours;
}

bool ReskinDraft::SetBanked(uint32_t metatile, int q, int page) {
    if (q < 0 || q > 3 || page < 0 || page > static_cast<int>(pages_.size())) return false;
    std::array<uint8_t, 4> words = Banked(metatile);
    words[static_cast<size_t>(q)] = static_cast<uint8_t>(page);
    if (words == std::array<uint8_t, 4>{}) banked_.erase(metatile);
    else banked_[metatile] = words;
    return true;
}

std::array<uint8_t, 4> ReskinDraft::Banked(uint32_t metatile) const {
    const auto it = banked_.find(metatile);
    return it != banked_.end() ? it->second : std::array<uint8_t, 4>{};
}

bool ReskinDraft::SetSpriteSkin(uint16_t id, int page) {
    if (id > 0xFF || page < 0 || page > static_cast<int>(objPages_.size())) return false;
    if (page == 0) skins_.erase(id);
    else skins_[id] = static_cast<uint8_t>(page);
    return true;
}

int ReskinDraft::SpriteSkin(uint16_t id) const {
    const auto it = skins_.find(id);
    return it != skins_.end() ? it->second : 0;
}

Reskin ReskinDraft::Save(const std::string& name) const {
    Reskin reskin;
    reskin.name = name;
    reskin.game = game_;
    // Consecutive in ROM-file order, and inside one region (a run may not
    // cross one: GfxRegionOf).
    size_t lastIndex = 0;
    const GfxRegion* lastRegion = nullptr;
    for (const auto& [address, value] : bytes_) {
        const size_t index = Soup::Bus::ROMIndex(address);
        const GfxRegion* region = GfxRegionOf(game_, address, 1);
        if (reskin.runs.empty() || index != lastIndex + 1 || region != lastRegion) {
            reskin.runs.push_back({address, {}});
        }
        reskin.runs.back().bytes.push_back(value);
        lastIndex = index;
        lastRegion = region;
    }
    reskin.pages = pages_;
    reskin.objPages = objPages_;
    for (const auto& [metatile, words] : banked_) reskin.banked.push_back({metatile, words});
    for (const auto& [id, page] : skins_) reskin.sprites.push_back({id, page});
    return reskin;
}

std::vector<Soup::RomPatch> ReskinDraft::Patches() const {
    std::vector<Soup::RomPatch> patches;
    for (const GfxRun& run : Save("").runs) patches.push_back({run.address, run.bytes});
    return patches;
}

uint8_t ReskinDraft::Byte(uint32_t address) const {
    address &= 0xFFFFFF;
    const auto it = bytes_.find(address);
    return it != bytes_.end() ? it->second : rom_->RomImageByte(address);
}

bool ReskinDraft::SetByte(uint32_t address, uint8_t value) {
    return SetBytes(address, &value, 1);
}

bool ReskinDraft::SetBytes(uint32_t address, const uint8_t* bytes, size_t count) {
    // The run is one LoROM range in ROM-file order (a tile at a bank's end
    // goes on in the next bank's $8000, as the manifest measures a blob).
    if (count == 0 || GfxRegionOf(game_, address, count) == nullptr) return false;
    size_t index = Soup::Bus::ROMIndex(address);
    for (size_t i = 0; i < count; ++i, ++index) {
        const uint32_t at = static_cast<uint32_t>(((index / 0x8000) << 16) | 0x8000 | (index % 0x8000));
        if (bytes[i] == rom_->RomImageByte(at)) {
            bytes_.erase(at);
        } else {
            bytes_[at] = bytes[i];
        }
    }
    return true;
}

bool ReskinDraft::SetColour(uint32_t address, uint16_t colour) {
    const uint8_t b[2] = {static_cast<uint8_t>(colour), static_cast<uint8_t>((colour >> 8) & 0x7F)};
    return SetBytes(address, b, 2);
}

bool ReskinDraft::SetWord(uint32_t address, uint16_t word) {
    const uint8_t b[2] = {static_cast<uint8_t>(word), static_cast<uint8_t>(word >> 8)};
    return SetBytes(address, b, 2);
}

void ReskinDraft::Revert(uint32_t address, size_t count) {
    size_t index = Soup::Bus::ROMIndex(address);
    for (size_t i = 0; i < count; ++i, ++index) {
        bytes_.erase(static_cast<uint32_t>(((index / 0x8000) << 16) | 0x8000 | (index % 0x8000)));
    }
}

} // namespace Packs
