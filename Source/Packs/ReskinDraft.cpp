#include "Packs/ReskinDraft.h"

#include "Packs/Graphics.h"

namespace Packs {

void ReskinDraft::Load(const Reskin& reskin) {
    bytes_.clear();
    for (const GfxRun& run : reskin.runs) SetBytes(run.address, run.bytes.data(), run.bytes.size());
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
