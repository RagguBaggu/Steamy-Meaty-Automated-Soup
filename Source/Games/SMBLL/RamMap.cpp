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
    Reg(0x0009, frameCounter_, "$0009");
    Reg(0x000F, levelEngineState000F_, "$000F");
    Reg(0x001B, disableSpriteOAMResetFlag_, "$001B");
    Reg16(0x0042, scratch0042_, "$0042");
    Reg(0x005C, currentLevelType_, "$005C");
    Reg(0x0096, unknownRAM0096_, "$0096");
    Reg(0x009B, unknownRAM009B_, "$009B");
    Reg(0x009C, unknownRAM009C_, "$009C");
    Reg(0x009D, unknownRAM009D_, "$009D");
    Reg(0x00BA, unknownRAM00BA_, "$00BA");
    Reg(0x00DB, unknownRAM00DB_, "$00DB");
    Reg(0x00E4, scratch00E4_, "$00E4");
    Reg(0x00E5, scratch00E5_, "$00E5");
    Reg(0x00E6, scratch00E6_, "$00E6");
    Reg(0x00F3, scratch00F3_, "$00F3");

    // Pages $02-$06.
    Reg(0x0254, disableAutoPaletteUpdate_, "$0254");
    Reg(0x028C, unknownRAM028C_, "$028C");
    Reg(0x028D, unknownRAM028D_, "$028D");
    Reg(0x028E, unknownRAM028E_, "$028E");
    Reg(0x02F8, unknownRAM02F8_, "$02F8");
    Reg(0x03A0, unknownRAM03A0_, "$03A0");
    Reg(0x06A0, unknownRAM06A0_, "$06A0");
    Reg(0x06C9, unknownRAM06C9_, "$06C9");
    Reg(0x06CC, useLateStageSpriteBehaviorFlag_, "$06CC");

    // Page $07: the level and player bookkeeping the wipes bound.
    Reg(0x0710, levelEntrancePositionIndex_, "$0710");
    Reg(0x071A, layer1XPosHi_, "$071A");
    Reg(0x071B, unknownRAM071B_, "$071B");
    Reg(0x071C, unknownRAM071C_, "$071C");
    Reg(0x071D, unknownRAM071D_, "$071D");
    Reg(0x071E, unknownRAM071E_, "$071E");
    Reg(0x0720, unknownRAM0720_, "$0720");
    Reg(0x0721, unknownRAM0721_, "$0721");
    Reg(0x0722, unknownRAM0722_, "$0722");
    Reg(0x0725, unknownRAM0725_, "$0725");
    Reg(0x0728, unknownRAM0728_, "$0728");
    Reg(0x073C, unknownRAM073C_, "$073C");
    Reg(0x073F, layer1XPosLo_, "$073F");
    Reg(0x0740, layer1YPosLo_, "$0740");
    Reg(0x0743, unknownRAM0743_, "$0743");
    Reg(0x0744, unknownRAM0744_, "$0744");
    Reg(0x0747, generalTimer0747_, "$0747");
    Reg(0x0751, sublevelStartingScreen_, "$0751");
    Reg(0x0752, triggeredScreenExitFlag_, "$0752");
    Reg(0x0753, currentCharacter_, "$0753");
    Reg(0x0754, playerCurrentSize_, "$0754");
    Reg(0x0756, playerCurrentPowerUp_, "$0756");
    Reg(0x0757, unknownRAM0757_, "$0757");
    Reg(0x0759, unknownRAM0759_, "$0759");
    Reg(0x075A, playerLifeCount_, "$075A");
    Reg(0x075B, currentStartingScreen_, "$075B");
    Reg(0x075C, currentLevelNumberDisplay_, "$075C");
    Reg(0x075D, canFindHidden1upFlag_, "$075D");
    Reg(0x075E, playerCurrentCoinCount_, "$075E");
    Reg(0x075F, currentWorld_, "$075F");
    Reg(0x0760, currentLevel_, "$0760");
    Reg(0x0761, unknownRAM0761_, "$0761");
    Reg(0x0764, unknownRAM0764_, "$0764");
    Reg(0x0769, unknownRAM0769_, "$0769");
    Reg(0x076A, useHardModeEnemyBehaviorFlag_, "$076A");
    Reg(0x0770, gameMode_, "$0770");
    Reg(0x0772, currentState_, "$0772");
    Reg(0x0773, stripeImageToUpload_, "$0773");
    Reg(0x0774, unknownRAM0774_, "$0774");
    Reg(0x0776, displayPauseMenuFlag_, "$0776");
    Reg(0x077A, menuSelectionIndex077A_, "$077A");
    Reg(0x0787, timerDivider0787_, "$0787");
    Reg(0x0788, timers0788_, "$0788");
    Reg(0x07B7, randomBytes_, "$07B7");
    // $07C8 onward is the digit run CODE_0D983D indexes past the end of.
    Reg(0x07C8, topScoreDigits_, "$07C8");
    Reg(0x07DA, unknownRAM07DA_, "$07DA");
    Reg(0x07FB, hardModeActiveFlag_, "$07FB");
    Reg(0x07FF, unknownRAM07FF_, "$07FF");

    // Pages $0B-$0F.
    Reg(0x0B75, unknownRAM0B75_, "$0B75");
    Reg(0x0B76, unknownRAM0B76_, "$0B76");
    Reg(0x0BA5, unknownRAM0BA5_, "$0BA5");
    Reg(0x0E1A, unknownRAM0E1A_, "$0E1A");
    Reg16(0x0E1B, graphicsUploadVRAMAddress_, "$0E1B");
    Reg24(0x0E1D, graphicsUploadPointer_, "$0E1D");
    Reg16(0x0E20, graphicsUploadSize_, "$0E20");
    Reg(0x0E22, unknownRAM0E22_, "$0E22");
    Reg(0x0E24, unknownRAM0E24_, "$0E24");
    Reg(0x0E4F, enableMosaicFadesFlag_, "$0E4F");
    Reg(0x0E65, unknownRAM0E65_, "$0E65");
    Reg(0x0E66, unknownRAM0E66_, "$0E66");
    Reg(0x0E67, unknownRAM0E67_, "$0E67");
    Reg(0x0E68, unknownRAM0E68_, "$0E68");
    Reg(0x0E73, freeMovementDebugFlag_, "$0E73");
    Reg(0x0E7E, mosaicSizeAndBGEnableMirror_, "$0E7E");
    Reg(0x0E7F, fadeDirection_, "$0E7F");
    Reg(0x0EC2, unknownRAM0EC2_, "$0EC2");
    Reg(0x0EC8, unknownRAM0EC8_, "$0EC8");
    Reg(0x0EC9, unknownRAM0EC9_, "$0EC9");
    Reg(0x0ED1, unknownRAM0ED1_, "$0ED1");
    Reg(0x0ED2, layer2YPosLo_, "$0ED2");
    Reg(0x0ED3, layer2YPosHi_, "$0ED3");
    Reg(0x0ED4, layer2QueuePendingFlag_, "$0ED4");
    Reg(0x0ED6, unknownRAM0ED6_, "$0ED6");
    Reg(0x0ED7, unknownRAM0ED7_, "$0ED7");
    Reg16(0x0ED9, unknownRAM0ED9_, "$0ED9");
    Reg(0x0EDC, enableLayer3BGFlag_, "$0EDC");
    Reg(0x0EDE, irqEnableFlag_, "$0EDE");
    Reg(0x0EE0, fixedColorDataMirror_, "$0EE0");
    Reg16(0x0EEC, unknownRAM0EEC_, "$0EEC");
    Reg(0x0EEE, layer3XPosLo_, "$0EEE");
    Reg(0x0EEF, layer3XPosHi_, "$0EEF");
    Reg(0x0EF2, scanlineToTriggerIRQ_, "$0EF2");
    Reg(0x0EF3, unknownRAM0EF3_, "$0EF3");
    Reg(0x0EF6, unknownRAM0EF6_, "$0EF6");
    Reg(0x0EF7, unknownRAM0EF7_, "$0EF7");
    Reg(0x0EF8, unknownRAM0EF8_, "$0EF8");
    Reg(0x0EF9, layer1QueuePendingFlag_, "$0EF9");
    Reg(0x0EFC, unknownRAM0EFC_, "$0EFC");
    Reg(0x0EFD, layer2XPosLo_, "$0EFD");
    Reg(0x0EFE, layer2XPosHi_, "$0EFE");
    Reg(0x0F02, unknownRAM0F02_, "$0F02");
    Reg(0x0F04, unknownRAM0F04_, "$0F04");
    Reg(0x0F05, unknownRAM0F05_, "$0F05");
    Reg(0x0F07, unknownRAM0F07_, "$0F07");
    Reg(0x0F08, unknownRAM0F08_, "$0F08");
    Reg(0x0F09, unknownRAM0F09_, "$0F09");
    Reg(0x0F0B, unknownRAM0F0B_, "$0F0B");
    Reg(0x0F26, unknownRAM0F26_, "$0F26");
    Reg(0x0F2B, noWorld9Flag_, "$0F2B");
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
