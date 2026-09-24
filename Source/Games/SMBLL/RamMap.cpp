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
    Reg(0x0B75, unknownRAM0B75_, "$0B75");
    Reg(0x0B76, unknownRAM0B76_, "$0B76");
    Reg(0x0B78, blinkingCursorFrameCounter_, "$0B78");
    Reg(0x0B7A, unknownRAM0B7A_, "$0B7A");
    Reg(0x0B9A, unknownRAM0B9A_, "$0B9A");
    Reg(0x0B9C, cutsceneToadInitializedFlag_, "$0B9C");
    Reg(0x0BA5, unknownRAM0BA5_, "$0BA5");
    Reg(0x0E1A, unknownRAM0E1A_, "$0E1A");
    Reg(0x0E21, levelPreviewImageToUse_, "$0E21");
    Reg(0x0E22, unknownRAM0E22_, "$0E22");
    Reg(0x0E24, unknownRAM0E24_, "$0E24");
    Reg(0x0E40, unknownRAM0E40_, "$0E40");
    Reg(0x0E41, unknownRAM0E41_, "$0E41");
    Reg(0x0E42, skidDustFrame_, "SkidDustFrame");
    Reg(0x0E46, skidDustXPos_, "SkidDustXPos");
    Reg(0x0E4A, skidDustYPos_, "SkidDustYPos");
    Reg(0x0E4E, unknownRAM0E4E_, "$0E4E");
    Reg(0x0E4F, enableMosaicFadesFlag_, "$0E4F");
    Reg(0x0E65, unknownRAM0E65_, "$0E65");
    Reg(0x0E66, unknownRAM0E66_, "$0E66");
    Reg(0x0E67, unknownRAM0E67_, "$0E67");
    Reg(0x0E68, unknownRAM0E68_, "$0E68");
    Reg(0x0E73, freeMovementDebugFlag_, "$0E73");
    Reg(0x0E7E, mosaicSizeAndBGEnableMirror_, "$0E7E");
    Reg(0x0E7F, fadeDirection_, "$0E7F");
    Reg(0x0EB6, unknownRAM0EB6_, "$0EB6");
    Reg16(0x0EC0, unknownRAM0EC0_, "$0EC0");
    Reg(0x0EC2, unknownRAM0EC2_, "$0EC2");
    Reg(0x0EC3, unknownRAM0EC3_, "$0EC3");
    Reg(0x0EC4, unknownRAM0EC4_, "$0EC4");
    Reg(0x0EC8, unknownRAM0EC8_, "$0EC8");
    Reg(0x0EC9, unknownRAM0EC9_, "$0EC9");
    Reg(0x0ECA, unknownRAM0ECA_, "$0ECA");
    Reg(0x0ECB, unknownRAM0ECB_, "$0ECB");
    Reg16(0x0ECC, unknownRAM0ECC_, "$0ECC");
    Reg16(0x0ECE, unknownRAM0ECE_, "$0ECE");
    Reg(0x0ED0, unknownRAM0ED0_, "$0ED0");
    Reg(0x0ED1, unknownRAM0ED1_, "$0ED1");
    Reg(0x0ED2, layer2YPosLo_, "$0ED2");
    Reg(0x0ED3, layer2YPosHi_, "$0ED3");
    Reg(0x0ED4, layer2QueuePendingFlag_, "$0ED4");
    Reg(0x0ED6, unknownRAM0ED6_, "$0ED6");
    Reg(0x0ED7, unknownRAM0ED7_, "$0ED7");
    Reg16(0x0ED9, unknownRAM0ED9_, "$0ED9");
    Reg(0x0EDB, unknownRAM0EDB_, "$0EDB");
    Reg(0x0EDC, enableLayer3BGFlag_, "$0EDC");
    Reg(0x0EDD, unknownRAM0EDD_, "$0EDD");
    Reg(0x0EDE, irqEnableFlag_, "$0EDE");
    Reg(0x0EDF, unknownRAM0EDF_, "$0EDF");
    Reg(0x0EE0, fixedColorDataMirror_, "$0EE0");
    Reg(0x0EE6, unknownRAM0EE6_, "$0EE6");
    Reg(0x0EE7, unknownRAM0EE7_, "$0EE7");
    Reg(0x0EE8, unknownRAM0EE8_, "$0EE8");
    Reg(0x0EE9, unknownRAM0EE9_, "$0EE9");
    Reg16(0x0EEC, unknownRAM0EEC_, "$0EEC");
    Reg(0x0EEE, layer3XPosLo_, "$0EEE");
    Reg(0x0EEF, layer3XPosHi_, "$0EEF");
    Reg(0x0EF0, unknownRAM0EF0_, "$0EF0");
    Reg(0x0EF2, scanlineToTriggerIRQ_, "$0EF2");
    Reg(0x0EF3, unknownRAM0EF3_, "$0EF3");
    Reg(0x0EF4, unknownRAM0EF4_, "$0EF4");
    Reg(0x0EF5, unknownRAM0EF5_, "$0EF5");
    Reg(0x0EF6, unknownRAM0EF6_, "$0EF6");
    Reg(0x0EF7, unknownRAM0EF7_, "$0EF7");
    Reg(0x0EF8, unknownRAM0EF8_, "$0EF8");
    Reg(0x0EF9, layer1QueuePendingFlag_, "$0EF9");
    Reg16(0x0EFA, unknownRAM0EFA_, "$0EFA");
    Reg(0x0EFC, unknownRAM0EFC_, "$0EFC");
    Reg(0x0EFD, layer2XPosLo_, "$0EFD");
    Reg(0x0EFE, layer2XPosHi_, "$0EFE");
    Reg(0x0F02, unknownRAM0F02_, "$0F02");
    Reg(0x0F03, unknownRAM0F03_, "$0F03");
    Reg(0x0F04, unknownRAM0F04_, "$0F04");
    Reg(0x0F05, unknownRAM0F05_, "$0F05");
    Reg(0x0F06, gameOverBlinkingCursorPos_, "$0F06");
    Reg(0x0F07, unknownRAM0F07_, "$0F07");
    Reg(0x0F08, unknownRAM0F08_, "$0F08");
    Reg(0x0F09, unknownRAM0F09_, "$0F09");
    Reg(0x0F0B, unknownRAM0F0B_, "$0F0B");
    Reg(0x0F24, unknownRAM0F24_, "$0F24");
    Reg(0x0F25, unknownRAM0F25_, "$0F25");
    Reg(0x0F26, unknownRAM0F26_, "$0F26");
    Reg(0x0F2B, noWorld9Flag_, "$0F2B");
    Reg(0x0F30, sceneryPaletteSelect_, "$0F30-$0F32");
    Reg(0x0F35, unknownRAM0F35_, "$0F35");
    Reg(0x0F4C, unknownRAM0F4C_, "$0F4C");
    Reg(0x0F7D, cutsceneRustlingBagFrame_, "$0F7D");
    Reg(0x0F7E, cutsceneToadPoppedOutFlag_, "$0F7E");
    Reg(0x0F7F, cutsceneToadBreakoutTimer_, "$0F7F");
    Reg(0x0F80, cutsceneCloseupFrame_, "$0F80");
    Reg(0x0F81, cutsceneCloseupTimer_, "$0F81");
    Reg(0x0F82, unknownRAM0F82_, "$0F82");
    Reg(0x0F83, endingGfxChunkIndex_, "$0F83");
    Reg(0x0F84, cutsceneInputIndex_, "$0F84");
    Reg(0x0F85, cutsceneInputHoldTimer_, "$0F85");
    Reg(0x0F86, cutsceneInputButtons_, "$0F86");
    Reg(0x0F87, cutscenePeachState_, "$0F87");
    Reg(0x0F88, cutscenePeachStateTimer_, "$0F88");
    Reg(0x0F89, cutsceneHeartCounter_, "$0F89");
    Reg(0x0FB4, unknownRAM0FB4_, "$0FB4-$0FB7");
    Reg(0x0FF4, controllerHold1_, "$0FF4");
    Reg(0x0FF6, controllerPress1_, "$0FF6");
    Reg(0x0FF8, controllerHold2_, "$0FF8");
    Reg(0x0FFA, controllerPress2_, "$0FFA");
    Reg(0x0FFC, p1CtrlDisableLo_, "$0FFC");
    Reg(0x0FFD, p1CtrlDisableHi_, "$0FFD");

    // The $12xx PPU mirrors and the $16xx sound requests. Outside every
    // wipe CODE_0FF784 performs, but registered so the debug views and
    // any address-indexed read see them.
    Reg(0x1200, updateEntirePaletteFlag_, "$1200");
    Reg(0x1201, screenDisplayRegisterMirror_, "$1201");
    Reg(0x1203, hdmaEnableMirror_, "$1203");
    Reg(0x120B, mainScreenLayersMirror_, "$120B");
    Reg(0x120C, subScreenLayersMirror_, "$120C");
    Reg(0x120D, bgModeAndTileSizeSettingMirror_, "$120D");

    // The object decoder's five slots ($1300-$1318), outside every
    // page CODE_0FF784 wipes but registered so the loader's own
    // address-indexed reads and the debug views see them.
    Reg(0x1300, unknownRAM1300_, "$1300-$1304");
    Reg(0x1305, unknownRAM1305_, "$1305-$130E");
    Reg(0x130F, unknownRAM130F_, "$130F-$1313");
    Reg(0x1314, unknownRAM1314_, "$1314-$1318");
    Reg(0x15E5, unknownRAM15E5_, "$15E5");
    Reg(0x1600, soundCh1_, "$1600");
    Reg(0x1601, soundCh2_, "$1601");
    Reg(0x1602, musicCh1_, "$1602");
    Reg(0x1603, soundCh3_, "$1603");
    Reg(0x1680, unknownRAM1680_, "$1680");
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
