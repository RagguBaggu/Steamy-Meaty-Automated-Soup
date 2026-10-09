#include "Core/Bus.h"

#include <algorithm>

namespace Soup {

Bus::Bus() {
    // $2180 WMDATA / $2181-$2183 WMADD. The address is 17 bits into
    // $7E0000-$7FFFFF and increments after every access, read or write.
    MapRegister(0x2180, 0x2180,
        [this](uint16_t) -> uint8_t {
            const uint8_t v = wram_[wmadd_];
            wmadd_ = (wmadd_ + 1) & 0x1FFFF;
            return v;
        },
        [this](uint16_t, uint8_t v) {
            wram_[wmadd_] = v;
            wmadd_ = (wmadd_ + 1) & 0x1FFFF;
        });
    MapRegister(0x2181, 0x2183, nullptr, [this](uint16_t offset, uint8_t v) {
        const int shift = (offset - 0x2181) * 8;
        wmadd_ = ((wmadd_ & ~(0xFFu << shift)) | (static_cast<uint32_t>(v) << shift)) & 0x1FFFF;
    });

    // $4202-$4206: the multiply/divide unit's inputs (write-only).
    MapRegister(0x4202, 0x4206, nullptr, [this](uint16_t offset, uint8_t v) {
        switch (offset) {
            case 0x4202: wrmpya_ = v; break;
            case 0x4203: // WRMPYB: multiply, and RDDIV takes the multiplier
                rdmpy_ = static_cast<uint16_t>(wrmpya_ * v);
                rddiv_ = v;
                break;
            case 0x4204: wrdiv_ = static_cast<uint16_t>((wrdiv_ & 0xFF00) | v); break;
            case 0x4205: wrdiv_ = static_cast<uint16_t>((wrdiv_ & 0x00FF) | (v << 8)); break;
            case 0x4206: // WRDIVB: divide
                if (v == 0) {
                    rddiv_ = 0xFFFF;
                    rdmpy_ = wrdiv_;
                } else {
                    rddiv_ = static_cast<uint16_t>(wrdiv_ / v);
                    rdmpy_ = static_cast<uint16_t>(wrdiv_ % v);
                }
                break;
        }
    });
    // $4214-$4217: RDDIVL/H, RDMPYL/H.
    MapRegister(0x4214, 0x4217, [this](uint16_t offset) -> uint8_t {
        switch (offset) {
            case 0x4214: return static_cast<uint8_t>(rddiv_);
            case 0x4215: return static_cast<uint8_t>(rddiv_ >> 8);
            case 0x4216: return static_cast<uint8_t>(rdmpy_);
            default:     return static_cast<uint8_t>(rdmpy_ >> 8);
        }
    }, nullptr);
}

uint32_t Bus::AddWithinBank(uint32_t address, uint16_t delta) {
    uint32_t bank = address & 0xFF0000;
    uint16_t offset = static_cast<uint16_t>(address + delta);
    return bank | offset;
}

Bus::Region Bus::Decode(uint32_t address, size_t& indexOut) const {
    uint8_t bank = static_cast<uint8_t>(address >> 16);
    uint16_t offset = static_cast<uint16_t>(address);

    if (bank == 0x7E || bank == 0x7F) {
        indexOut = (bank - 0x7E) * 0x10000u + offset;
        return Region::WRAM;
    }

    uint8_t bankLow = bank & 0x7F; // banks $80-$FF mirror $00-$7F's layout

    if (bankLow <= 0x3F) {
        if (offset < 0x2000) {
            indexOut = offset; // mirrors the start of WRAM into every bank
            return Region::WRAM;
        }
        if (offset < 0x8000) {
            indexOut = offset;
            return Region::Register;
        }
    } else if (bankLow >= 0x70 && bankLow <= 0x7D && offset < 0x8000) {
        indexOut = (bankLow - 0x70) * 0x8000u + offset;
        return Region::SRAM;
    }

    // ROM: banks $40-$7D/$C0-$FF (and the $70-$7D upper half) mirror their
    // $8000-$FFFF half into $0000-$7FFF too, so masking off bit 15 handles
    // every remaining case uniformly.
    indexOut = bankLow * 0x8000u + (offset & 0x7FFF);
    return Region::ROM;
}

uint8_t Bus::Read8(uint32_t address) const {
    size_t index = 0;
    switch (Decode(address, index)) {
        case Region::WRAM:
            return wram_[index % kWRAMSize];
        case Region::ROM:
            return romView_->empty() ? 0xFF : (*romView_)[index]; // Decode never yields an index >= kROMSize
        case Region::SRAM:
            return sram_.empty() ? 0xFF : sram_[index % sram_.size()];
        case Region::Register: {
            uint16_t offset = static_cast<uint16_t>(index);
            for (auto it = registers_.rbegin(); it != registers_.rend(); ++it) {
                if (offset >= it->start && offset <= it->end && it->read) {
                    return it->read(offset);
                }
            }
            return 0x00; // unclaimed register: no hardware module owns it yet
        }
    }
    return 0x00;
}

void Bus::Write8(uint32_t address, uint8_t value) {
    size_t index = 0;
    switch (Decode(address, index)) {
        case Region::WRAM:
            wram_[index % kWRAMSize] = value;
            return;
        case Region::ROM:
            return; // ROM is read-only
        case Region::SRAM:
            if (!sram_.empty()) {
                sram_[index % sram_.size()] = value;
            }
            return;
        case Region::Register: {
            uint16_t offset = static_cast<uint16_t>(index);
            for (auto it = registers_.rbegin(); it != registers_.rend(); ++it) {
                if (offset >= it->start && offset <= it->end && it->write) {
                    it->write(offset, value);
                    return;
                }
            }
            return; // unclaimed register: no hardware module owns it yet
        }
    }
}

uint16_t Bus::Read16(uint32_t address) const {
    uint8_t lo = Read8(address);
    uint8_t hi = Read8(AddWithinBank(address, 1));
    return static_cast<uint16_t>(lo | (hi << 8));
}

void Bus::Write16(uint32_t address, uint16_t value) {
    Write8(address, static_cast<uint8_t>(value & 0xFF));
    Write8(AddWithinBank(address, 1), static_cast<uint8_t>(value >> 8));
}

size_t Bus::ROMIndex(uint32_t snesAddress) {
    uint8_t bankLow = static_cast<uint8_t>(snesAddress >> 16) & 0x7F;
    return static_cast<size_t>(bankLow) * 0x8000u + (snesAddress & 0x7FFFu);
}

void Bus::MapROMRegion(uint32_t snesAddress, const uint8_t* data, size_t size) {
    if (rom_.empty()) {
        rom_.assign(kROMSize, 0xFF); // open bus everywhere nothing has been mapped
    }
    size_t index = ROMIndex(snesAddress);
    if (index >= kROMSize) {
        return;
    }
    size_t copyable = std::min(size, kROMSize - index);
    std::copy(data, data + copyable, rom_.begin() + static_cast<std::ptrdiff_t>(index));
    if (RomPatched()) {
        // The view gets the new bytes too, with the layers laid back over them.
        std::copy(data, data + copyable, romPatched_.begin() + static_cast<std::ptrdiff_t>(index));
        LayPatches(index, index + copyable);
    }
}

void Bus::SetRomPatchLayer(RomLayer layer, const std::vector<RomPatch>& patches, const void* tag) {
    layers_[static_cast<size_t>(layer)] = patches;
    layerSet_[static_cast<size_t>(layer)] = true;
    layerTag_[static_cast<size_t>(layer)] = tag;
    RebuildRomView();
}

void Bus::ClearRomPatchLayer(RomLayer layer) {
    if (!layerSet_[static_cast<size_t>(layer)]) return;
    layers_[static_cast<size_t>(layer)].clear();
    layerSet_[static_cast<size_t>(layer)] = false;
    layerTag_[static_cast<size_t>(layer)] = nullptr;
    RebuildRomView();
}

void Bus::RebuildRomView() {
    bool any = false;
    for (bool set : layerSet_) any |= set;
    if (!any) {
        romView_ = &rom_;
        romPatched_.clear();
        return;
    }
    if (rom_.empty()) rom_.assign(kROMSize, 0xFF);
    romPatched_ = rom_;
    LayPatches(0, kROMSize);
    romView_ = &romPatched_;
}

void Bus::LayPatches(size_t from, size_t to) {
    for (size_t l = 0; l < layers_.size(); ++l) {
        if (!layerSet_[l]) continue;
        for (const RomPatch& patch : layers_[l]) {
            for (size_t i = 0; i < patch.bytes.size(); ++i) {
                const size_t index = ROMIndex(patch.address + static_cast<uint32_t>(i));
                if (index >= from && index < to && index < kROMSize) romPatched_[index] = patch.bytes[i];
            }
        }
    }
}

void Bus::AllocateSRAM(size_t sizeBytes) {
    sram_.assign(sizeBytes, 0);
}

void Bus::MapRegister(uint16_t start, uint16_t end, RegisterRead onRead, RegisterWrite onWrite) {
    registers_.push_back({start, end, std::move(onRead), std::move(onWrite)});
}

void Bus::AddSnapshotParticipant(SaveState save, LoadState load) {
    participants_.push_back({std::move(save), std::move(load)});
}

Bus::Snapshot Bus::TakeSnapshot() const {
    Snapshot s;
    s.wram.assign(wram_.begin(), wram_.end());
    s.sram = sram_;
    s.wmadd = wmadd_;
    s.wrmpya = wrmpya_;
    s.wrdiv = wrdiv_;
    s.rddiv = rddiv_;
    s.rdmpy = rdmpy_;
    for (const Participant& p : participants_) s.parts.push_back(p.save());
    return s;
}

void Bus::RestoreSnapshot(const Snapshot& s) {
    std::copy(s.wram.begin(), s.wram.begin() + std::min(s.wram.size(), wram_.size()), wram_.begin());
    if (s.sram.size() == sram_.size()) sram_ = s.sram;
    wmadd_ = s.wmadd;
    wrmpya_ = s.wrmpya;
    wrdiv_ = s.wrdiv;
    rddiv_ = s.rddiv;
    rdmpy_ = s.rdmpy;
    for (size_t i = 0; i < participants_.size() && i < s.parts.size(); ++i) participants_[i].load(s.parts[i]);
}

} // namespace Soup
