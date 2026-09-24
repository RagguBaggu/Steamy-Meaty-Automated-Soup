#include "Games/SMB1/Game.h"

#include <bit>
#include <cstring>

#include "Core/Bus.h"

namespace Games::SMB1 {

// Multi-byte members are registered by pointer, so their in-memory byte
// order has to be the SNES's (little-endian) for the map to read them
// the way a memory dump would.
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

// Every member that mirrors a byte of $0000-$0FFF (plus the $1xxx
// mirrors, for the debug panel). Addresses are RAM_Map_SMB1.asm's.
void Game::RegisterRamMap() {
    ramMap_.clear();
    // Direct page
    // $0100-$01FF
    // $0200-$02FF
    // $0300-$04FF
    // $0500-$07FF
    Reg(0x0EDB, unknownRAM0EDB_, "$0EDB");
    Reg(0x0F4C, unknownRAM0F4C_, "$0F4C");
    // $0B00-$0FFF
    Reg16(0x0B6B, unknownRAM0B6B_, "$0B6B");
    Reg16(0x0B6D, unknownRAM0B6D_, "$0B6D");
    Reg16(0x0B6F, unknownRAM0B6F_, "$0B6F");
    Reg16(0x0B71, unknownRAM0B71_, "$0B71");
    Reg16(0x0B73, unknownRAM0B73_, "$0B73");
    Reg(0x0B75, unknownRAM0B75_, "$0B75");
    Reg(0x0B76, unknownRAM0B76_, "$0B76");
    Reg(0x0B77, unknownRAM0B77_, "PauseMenuCursorIndex");
    Reg(0x0B9A, unknownRAM0B9A_, "$0B9A");
    Reg(0x0BA5, unknownRAM0BA5_, "$0BA5");
    Reg(0x0E1A, unknownRAM0E1A_, "$0E1A");
    Reg(0x0E20, unknownRAM0E20_, "$0E20");
    Reg(0x0E21, levelPreviewImageToUse_, "Level_LevelPreviewImageToUse");
    Reg(0x0E22, unknownRAM0E22_, "$0E22");
    Reg(0x0E23, unknownRAM0E23_, "$0E23");
    Reg(0x0E24, unknownRAM0E24_, "$0E24");
    Reg(0x0E40, unknownRAM0E40_, "$0E40");
    Reg(0x0E41, unknownRAM0E41_, "$0E41");
    Reg(0x0E42, skidDustFrame_, "SkidDustFrame");
    Reg(0x0E46, skidDustXPos_, "SkidDustXPos");
    Reg(0x0E4A, skidDustYPos_, "SkidDustYPos");
    Reg(0x0E4F, enableMosaicFadesFlag_, "EnableMosaicFadesFlag");
    Reg(0x0B78, unknownRAM0B78_, "BlinkingCursorFrameCounter");
    Reg(0x0B7A, unknownRAM0B7A_, "$0B7A");
    Reg(0x0E4E, unknownRAM0E4E_, "$0E4E");
    Reg(0x0EB6, unknownRAM0EB6_, "$0EB6");
    Reg(0x0EC2, unknownRAM0EC2_, "UseLuigisPlayerGraphics");
    Reg(0x0E65, unknownRAM0E65_, "$0E65");
    Reg(0x0E66, unknownRAM0E66_, "$0E66");
    Reg(0x0E67, unknownRAM0E67_, "$0E67");
    Reg(0x0E68, podobooAnimationFrameCounter_, "Podoboo_AnimationFrameCounter");
    Reg(0x0E73, freeMovementDebugFlag_, "Level_FreeMovementDebugFlag");
    Reg(0x0E7E, mosaicSizeAndBGEnableMirror_, "MosaicSizeAndBGEnableMirror");
    Reg(0x0E7F, fadeDirection_, "FadeDirection");
    Reg16(0x0EC0, unknownRAM0EC0_, "$0EC0");
    Reg(0x0EC3, unknownRAM0EC3_, "$0EC3");
    Reg(0x0EC8, unknownRAM0EC8_, "$0EC8");
    Reg(0x0EC9, unknownRAM0EC9_, "$0EC9");
    Reg(0x0ECA, unknownRAM0ECA_, "$0ECA");
    Reg(0x0ECB, unknownRAM0ECB_, "$0ECB");
    Reg16(0x0ECC, unknownRAM0ECC_, "$0ECC");
    Reg16(0x0ECE, unknownRAM0ECE_, "$0ECE");
    Reg(0x0ED1, unknownRAM0ED1_, "$0ED1");
    Reg(0x0ED2, layer2YPosLo_, "CurrentLayer2YPosLo");
    Reg(0x0ED3, layer2YPosHi_, "CurrentLayer2YPosHi");
    Reg(0x0ED4, layer2QueuePendingFlag_, "$0ED4");
    Reg(0x0ED6, unknownRAM0ED6_, "$0ED6");
    Reg16(0x0ED7, unknownRAM0ED7_, "$0ED7");
    Reg16(0x0ED9, unknownRAM0ED9_, "$0ED9");
    Reg(0x0EDF, unknownRAM0EDF_, "$0EDF");
    Reg(0x0EDC, enableLayer3BGFlag_, "EnableLayer3BGFlag");
    Reg(0x0EDD, unknownRAM0EDD_, "$0EDD");
    Reg(0x0EDE, irqEnableFlag_, "$0EDE");
    Reg(0x0EE0, fixedColorDataMirror_, "FixedColorData1-3Mirror");
    Reg(0x0EE6, unknownRAM0EE6_, "$0EE6");
    Reg16(0x0EEC, unknownRAM0EEC_, "$0EEC");
    Reg(0x0EE7, unknownRAM0EE7_, "$0EE7");
    Reg(0x0EE8, unknownRAM0EE8_, "$0EE8");
    Reg(0x0EE9, unknownRAM0EE9_, "$0EE9");
    Reg(0x0EEE, layer3XPosLo_, "CurrentLayer3XPosLo");
    Reg(0x0EEF, layer3XPosHi_, "CurrentLayer3XPosHi");
    Reg(0x0EF0, unknownRAM0EF0_, "$0EF0");
    Reg(0x0EF3, unknownRAM0EF3_, "$0EF3");
    Reg(0x0EF2, scanlineToTriggerIRQ_, "ScanlineToTriggerIRQ");
    Reg(0x0EF4, unknownRAM0EF4_, "$0EF4");
    Reg(0x0EF5, unknownRAM0EF5_, "$0EF5");
    Reg(0x0EF6, unknownRAM0EF6_, "$0EF6");
    Reg(0x0EF7, unknownRAM0EF7_, "$0EF7");
    Reg(0x0EF8, unknownRAM0EF8_, "$0EF8");
    Reg(0x0EF9, layer1QueuePendingFlag_, "$0EF9");
    Reg16(0x0EFA, unknownRAM0EFA_, "$0EFA");
    Reg(0x0EFC, unknownRAM0EFC_, "$0EFC");
    Reg(0x0EFD, layer2XPosLo_, "CurrentLayer2XPosLo");
    Reg(0x0EFE, layer2XPosHi_, "CurrentLayer2XPosHi");
    Reg(0x0F06, gameOverBlinkingCursorPos_, "GameOverScreen_BlinkingCursorPos");
    Reg(0x0F0B, unknownRAM0F0B_, "$0F0B");
    Reg(0x0F03, unknownRAM0F03_, "$0F03");
    Reg(0x0F8A, unknownRAM0F8A_, "$0F8A");
    Reg(0x0F82, unknownRAM0F82_, "$0F82");
    Reg(0x0B9C, cutsceneToadInitializedFlag_, "Cutscene_ToadHasBeenInitializedFlag");
    Reg(0x0F7D, cutsceneRustlingBagFrame_, "Cutscene_RustlingBagAnimationFrame");
    Reg(0x0F7E, cutsceneToadPoppedOutFlag_, "Cutscene_ToadPoppedOutOfBagFlag");
    Reg(0x0F7F, cutsceneToadBreakoutTimer_, "Cutscene_WaitBeforeToadBreaksOutOfBag");
    Reg(0x0F80, cutsceneCloseupFrame_, "Cutscene_PeachCloseUpAnimationFrame");
    Reg(0x0F81, cutsceneCloseupTimer_, "$0F81");
    Reg(0x0F83, endingGfxChunkIndex_, "$0F83");
    Reg(0x0F84, cutsceneInputIndex_, "$0F84");
    Reg(0x0F85, cutsceneInputHoldTimer_, "$0F85");
    Reg(0x0F86, cutsceneInputButtons_, "$0F86");
    Reg(0x0F87, cutscenePeachState_, "Cutscene_PeachCurrentState");
    Reg(0x0F88, cutscenePeachStateTimer_, "Cutscene_PeachStateTimer");
    Reg(0x0F89, cutsceneHeartCounter_, "$0F89");
    Reg(0x0FB4, unknownRAM0FB4_, "$0FB4-$0FB7");
    Reg(0x0FF4, controllerHold1_, "ControllerHold1P1/P2");
    Reg(0x0FF6, controllerPress1_, "ControllerPress1P1/P2");
    Reg(0x0FF8, controllerHold2_, "ControllerHold2P1/P2");
    Reg(0x0FFA, controllerPress2_, "ControllerPress2P1/P2");
    Reg(0x0FFC, p1CtrlDisableLo_, "P1CtrlDisableLo");
    Reg(0x0FFD, p1CtrlDisableHi_, "P1CtrlDisableHi");
    Reg(0x0FFE, p2CtrlDisableHi_, "P2CtrlDisableHi");
    Reg(0x0FFF, p2CtrlDisableLo_, "P2CtrlDisableLo");
    // $1200-$16FF (never in a wipe range; registered for the debug panel)
    Reg(0x1200, updateEntirePaletteFlag_, "UpdateEntirePaletteFlag");
    Reg(0x1201, screenDisplayRegisterMirror_, "ScreenDisplayRegisterMirror");
    Reg(0x1203, hdmaEnableMirror_, "HDMAEnableMirror");
    Reg(0x1204, bg1And2WindowMaskSettingsMirror_, "BG1And2WindowMaskSettingsMirror");
    Reg(0x1205, bg3And4WindowMaskSettingsMirror_, "BG3And4WindowMaskSettingsMirror");
    Reg(0x1206, objectAndColorWindowSettingsMirror_, "ObjectAndColorWindowSettingsMirror");
    Reg(0x1207, mainScreenWindowMaskMirror_, "MainScreenWindowMaskMirror");
    Reg(0x1208, subScreenWindowMaskMirror_, "SubScreenWindowMaskMirror");
    Reg(0x1209, colorMathInitialSettingsMirror_, "ColorMathInitialSettingsMirror");
    Reg(0x120A, colorMathSelectAndEnableMirror_, "ColorMathSelectAndEnableMirror");
    Reg(0x120B, mainScreenLayersMirror_, "MainScreenLayersMirror");
    Reg(0x120C, subScreenLayersMirror_, "SubScreenLayersMirror");
    Reg(0x120D, bgModeAndTileSizeSettingMirror_, "BGModeAndTileSizeSettingMirror");
    Reg(0x120E, window2LeftPositionMirror_, "Window2LeftPositionMirror");
    Reg(0x120F, window2RightPositionMirror_, "Window2RightPositionMirror");
    Reg(0x1210, unknownRAM1210_, "$1210");
    Reg(0x1300, unknownRAM1300_, "$1300-$1304");
    Reg(0x1305, unknownRAM1305_, "$1305-$130E");
    Reg(0x130F, unknownRAM130F_, "$130F-$1313");
    Reg(0x1314, unknownRAM1314_, "$1314-$1318");
    Reg(0x15E5, frameAdvanceDebugActiveFlag_, "FrameAdvanceDebugActiveFlag");
    Reg(0x1600, soundCh1_, "SoundCh1");
    Reg(0x1601, soundCh2_, "SoundCh2");
    Reg(0x1602, musicCh1_, "MusicCh1");
    Reg(0x1603, soundCh3_, "SoundCh3");
    Reg(0x1604, soundShadow1604_, "$1604-$1607");
    Reg(0x1608, unknownRAM1608_, "$1608");
    Reg(0x1609, unknownRAM1609_, "$1609");
    Reg(0x160A, soundRetry160A_, "$160A-$160D");
    Reg(0x160E, unknownRAM160E_, "$160E");
    Reg(0x160F, soundCh3PanToggle160F_, "$160F");
    Reg(0x1680, unknownRAM1680_, "$1680");
    Reg(0x1681, unknownRAM1681_, "$1681");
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
        bus_.Write8(a, 0x00);
    }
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

uint8_t Game::DebugPeekRam(uint16_t address) const {
    return ReadRam(address);
}

void Game::DebugPokeRam(uint16_t address, uint8_t value) {
    WriteRam(address, value);
}

} // namespace Games::SMB1
