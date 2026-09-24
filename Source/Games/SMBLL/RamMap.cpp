#include "Games/SMBLL/Game.h"

#include <bit>

#include "Core/Bus.h"

namespace Games::SMBLL {

// The address map that lets a routine index across member boundaries the
// way the cartridge indexes across WRAM, and -- more importantly -- lets
// CODE_0FF784's page wipe actually clear the members.
//
// **Why this exists at all.** This port keeps most of SMBLL's WRAM in C++
// members rather than in Soup::Bus, which is what makes the translation
// readable. But the ROM's own clears are block wipes over address ranges,
// and CODE_0D983D reads `$07C8,y` with a Y that runs off the end of the
// top-score digits into the score, coin and timer digits that follow. Both
// need an address view of the members. SMB1 learned this the expensive way
// -- see docs/SMB1_RENDERING_PLAN.md §R7.5, where an under-clearing wipe
// was the single root cause of four separate reported defects -- and
// SMBLL's wipe has exactly the same shape, so it needs exactly the same
// machinery. Without it ClearRAMPages clears the bus and silently leaves
// every member holding the previous level's value.
//
// Multi-byte members are registered by pointer, so their in-memory byte
// order has to be the SNES's for the map to read them as a dump would.
static_assert(std::endian::native == std::endian::little, "RAM map assumes little-endian members");

void Game::Reg(uint16_t address, uint8_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 1, &value, name});
}

void Game::Reg16(uint16_t address, uint16_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 2, reinterpret_cast<uint8_t*>(&value), name});
}

void Game::Reg24(uint16_t address, uint32_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 3, reinterpret_cast<uint8_t*>(&value), name});
}

// Every member that mirrors a byte of WRAM. Addresses are SMB1's, because
// SMBLL's WRAM layout is SMB1's (see the Constants.h header comment); the
// handful SMBLL's own RAM map names agree.
void Game::RegisterRamMap() {
    ramMap_.clear();

    // Direct page.

    // Pages $02-$06.

    // Page $07: the level and player bookkeeping the wipes bound.
    // $07C8 onward is the digit run CODE_0D983D indexes past the end of.

    // Pages $0B-$0F.

    // The $12xx PPU mirrors and the $16xx sound requests. Outside every
    // wipe CODE_0FF784 performs, but registered so the debug views and
    // any address-indexed read see them.

    // The object decoder's five slots ($1300-$1318), outside every
    // page CODE_0FF784 wipes but registered so the loader's own
    // address-indexed reads and the debug views see them.
}

uint8_t Game::ReadRam(uint16_t address) const {
    for (const RamVar& var : ramMap_) {
        if (address >= var.address && address < static_cast<uint32_t>(var.address) + var.size) {
            return var.data[address - var.address];
        }
    }
    return bus_.Read8(address);
}

void Game::WriteRam(uint16_t address, uint8_t value) {
    for (const RamVar& var : ramMap_) {
        if (address >= var.address && address < static_cast<uint32_t>(var.address) + var.size) {
            var.data[address - var.address] = value;
            return;
        }
    }
    bus_.Write8(address, value);
}

void Game::WipeWRAM(uint16_t begin, uint16_t end) {
    for (const RamVar& var : ramMap_) {
        uint32_t last = static_cast<uint32_t>(var.address) + var.size - 1;
        if (last < begin || var.address > end) {
            continue;
        }
        for (uint32_t a = var.address; a <= last; ++a) {
            if (a >= begin && a <= end) {
                var.data[a - var.address] = 0;
            }
        }
    }
    for (uint32_t a = begin; a <= end; ++a) {
        bus_.Write8(static_cast<uint16_t>(a), 0x00);
    }
}

uint8_t Game::DebugPeekRam(uint16_t address) const {
    return ReadRam(address);
}

void Game::DebugPokeRam(uint16_t address, uint8_t value) {
    WriteRam(address, value);
}

} // namespace Games::SMBLL
