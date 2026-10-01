#include "Packs/Layout.h"

#include <algorithm>

#include "Core/Bus.h"

namespace Packs {

uint32_t Layout::Reserve(size_t size) {
    if (size == 0 || size > kBankSize) return 0;
    // First fit, so a small area fills a gap an earlier big one left.
    for (size_t b = 0; b < banks_.size(); ++b) {
        if (kBankSize - banks_[b].size() >= size) {
            const uint32_t address = (static_cast<uint32_t>(kFirstBank + b) << 16) | (0x8000 + banks_[b].size());
            banks_[b].resize(banks_[b].size() + size, 0xFF);
            return address;
        }
    }
    if (kFirstBank + banks_.size() > kLastBank) return 0;
    banks_.emplace_back(size, 0xFF);
    return (static_cast<uint32_t>(kFirstBank + banks_.size() - 1) << 16) | 0x8000;
}

void Layout::Write(uint32_t address, const std::vector<uint8_t>& bytes) {
    const size_t b = (address >> 16) - kFirstBank;
    const size_t at = (address & 0xFFFF) - 0x8000;
    std::copy(bytes.begin(), bytes.end(), banks_.at(b).begin() + static_cast<std::ptrdiff_t>(at));
}

uint32_t Layout::Place(const std::vector<uint8_t>& bytes) {
    if (const auto it = shared_.find(bytes); it != shared_.end()) return it->second;
    const uint32_t address = Reserve(bytes.size());
    if (address != 0) {
        Write(address, bytes);
        shared_.emplace(bytes, address);
    }
    return address;
}

void Layout::MapOnto(Soup::Bus& bus) const {
    for (size_t b = 0; b < banks_.size(); ++b) {
        bus.MapROMRegion((static_cast<uint32_t>(kFirstBank + b) << 16) | 0x8000, banks_[b].data(), banks_[b].size());
    }
}

size_t Layout::BytesUsed() const {
    size_t n = 0;
    for (const auto& bank : banks_) n += bank.size();
    return n;
}

} // namespace Packs
