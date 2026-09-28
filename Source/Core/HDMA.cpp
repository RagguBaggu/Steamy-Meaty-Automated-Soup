#include "Core/HDMA.h"

#include "Core/Bus.h"

namespace Soup {

void HDMA::LoadNextEntry(Bus& bus, Channel& ch) {
    uint32_t tableAddr = (static_cast<uint32_t>(ch.sourceBank) << 16) | ch.currentTableAddress;
    uint8_t countByte = bus.Read8(tableAddr);
    ch.currentTableAddress = static_cast<uint16_t>(ch.currentTableAddress + 1);

    if (countByte == 0) {
        ch.tableEnded = true;
        return;
    }
    ch.lineCounter = countByte;

    if (ch.indirect) {
        uint32_t addr = (static_cast<uint32_t>(ch.sourceBank) << 16) | ch.currentTableAddress;
        uint8_t lo = bus.Read8(addr);
        ch.currentTableAddress = static_cast<uint16_t>(ch.currentTableAddress + 1);
        addr = (static_cast<uint32_t>(ch.sourceBank) << 16) | ch.currentTableAddress;
        uint8_t hi = bus.Read8(addr);
        ch.currentTableAddress = static_cast<uint16_t>(ch.currentTableAddress + 1);
        ch.currentIndirectAddress = static_cast<uint16_t>(lo | (hi << 8));
    }

    DoTransfer(bus, ch); // the scanline an entry loads on always gets a transfer
}

void HDMA::DoTransfer(Bus& bus, Channel& ch) {
    auto readByte = [&]() -> uint8_t {
        uint32_t addr;
        if (ch.indirect) {
            addr = (static_cast<uint32_t>(ch.indirectBank) << 16) | ch.currentIndirectAddress;
            ch.currentIndirectAddress = static_cast<uint16_t>(ch.currentIndirectAddress + 1);
        } else {
            addr = (static_cast<uint32_t>(ch.sourceBank) << 16) | ch.currentTableAddress;
            ch.currentTableAddress = static_cast<uint16_t>(ch.currentTableAddress + 1);
        }
        return bus.Read8(addr);
    };
    auto writeReg = [&](int offset) {
        uint8_t regOffset = static_cast<uint8_t>(ch.destination + offset);
        bus.Write8(static_cast<uint32_t>(0x2100 + regOffset), readByte());
    };

    switch (ch.parameters & 0x07) {
        case 0: writeReg(0); break;
        case 1: writeReg(0); writeReg(1); break;
        case 2: case 6: writeReg(0); writeReg(0); break;
        case 3: case 7: writeReg(0); writeReg(0); writeReg(1); writeReg(1); break;
        case 4: writeReg(0); writeReg(1); writeReg(2); writeReg(3); break;
        case 5: writeReg(0); writeReg(1); writeReg(0); writeReg(1); break;
    }
}

void HDMA::InitFrame(Bus& bus) {
    for (int i = 0; i < 8; ++i) {
        Channel& ch = channels_[i];
        if (!(hdmaEnable_ & (1 << i))) {
            ch.tableEnded = true;
            continue;
        }
        ch.currentTableAddress = ch.sourceAddress;
        ch.indirect = (ch.parameters & 0x40) != 0;
        ch.tableEnded = false;
        LoadNextEntry(bus, ch);
    }
}

void HDMA::RunScanline(Bus& bus) {
    for (int i = 0; i < 8; ++i) {
        if (!(hdmaEnable_ & (1 << i))) {
            continue;
        }
        Channel& ch = channels_[i];
        if (ch.tableEnded) {
            continue;
        }
        uint8_t remaining = static_cast<uint8_t>((ch.lineCounter & 0x7F) - 1);
        if (remaining == 0) {
            LoadNextEntry(bus, ch);
        } else {
            ch.lineCounter = static_cast<uint8_t>((ch.lineCounter & 0x80) | remaining);
            if (ch.lineCounter & 0x80) { // repeat: fresh data every line
                DoTransfer(bus, ch);
            }
            // else: hold -- the register already has this entry's value
        }
    }
}

void HDMA::AttachToBus(Bus& bus) {
    // Machine snapshots (Bus::TakeSnapshot): the eight channels and $420C.
    bus.AddSnapshotParticipant([this] { return std::static_pointer_cast<void>(std::make_shared<HDMA>(*this)); },
                               [this](const std::shared_ptr<void>& p) { *this = *static_cast<const HDMA*>(p.get()); });
    for (int i = 0; i < 8; ++i) {
        uint16_t base = static_cast<uint16_t>(0x4300 + i * 0x10);
        Channel* ch = &channels_[i];
        bus.MapRegister(base, base, nullptr, [ch](uint16_t, uint8_t v) { ch->parameters = v; });
        bus.MapRegister(static_cast<uint16_t>(base + 1), static_cast<uint16_t>(base + 1), nullptr,
            [ch](uint16_t, uint8_t v) { ch->destination = v; });
        bus.MapRegister(static_cast<uint16_t>(base + 2), static_cast<uint16_t>(base + 2), nullptr,
            [ch](uint16_t, uint8_t v) { ch->sourceAddress = static_cast<uint16_t>((ch->sourceAddress & 0xFF00) | v); });
        bus.MapRegister(static_cast<uint16_t>(base + 3), static_cast<uint16_t>(base + 3), nullptr,
            [ch](uint16_t, uint8_t v) { ch->sourceAddress = static_cast<uint16_t>((ch->sourceAddress & 0x00FF) | (v << 8)); });
        bus.MapRegister(static_cast<uint16_t>(base + 4), static_cast<uint16_t>(base + 4), nullptr,
            [ch](uint16_t, uint8_t v) { ch->sourceBank = v; });
        bus.MapRegister(static_cast<uint16_t>(base + 7), static_cast<uint16_t>(base + 7), nullptr,
            [ch](uint16_t, uint8_t v) { ch->indirectBank = v; });
    }
    bus.MapRegister(0x420C, 0x420C, nullptr, [this](uint16_t, uint8_t v) { hdmaEnable_ = v; });
}

} // namespace Soup
