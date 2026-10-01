#pragma once

#include <optional>
#include <string>

#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMAS/Cartridge.h"

// The emulated machine both programs run -- the port and the level editor
// (docs/EDITOR_PLAN.md §6, "Structure"): libSoup's pieces on one bus, the
// game's assets loaded onto it, and the cartridge powered on over them. No
// SDL here; Platform/Host.h has the window and the audio device.
namespace Platform {

struct Machine {
    Soup::Bus bus;
    Soup::Input input;
    Soup::PPU ppu;
    Soup::HDMA hdma;
    Soup::DMA dma{hdma};
    Soup::IRQ irq;
    Soup::APU apu;

    Machine(); // every piece attached to the bus
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;
};

// What a cartridge is built from, out of the asset store
// (Assets/AssetManifest.h).
struct GameAssets {
    Games::SMAS::Cartridge::ShellAssets shell;
    bool haveSpcEngine = false; // the SPC engine went into the APU (else silence)
};

// Every manifest blob loaded from `store`, the ROM-resident ones mapped onto
// the bus at their original addresses, the SPC engine installed as the APU's
// song provider (before any Boot exists: Boot::Init's engine "upload" is a
// power cycle of the active provider), and `out` filled. False, with `error`,
// when files are missing or the title/save blobs are the wrong size.
bool LoadGameAssets(Assets::AssetStore& store, Machine& machine, GameAssets& out, std::string& error);

// A power cycle: the old cartridge dropped (its destructor puts back SRAM a
// test level changed), WRAM zeroed as the first start finds it -- the
// shell's power-on never clears $7FFF00, so a restart while a game ran would
// otherwise dispatch that game's module with none of its set-up -- VRAM,
// CGRAM and OAM cleared, and a new cartridge built and powered on. SRAM is
// left as it is, as a real power cycle leaves cart SRAM.
void PowerOnCartridge(Machine& machine, std::optional<Games::SMAS::Cartridge>& cart, const GameAssets& assets);

// Clears all of VRAM and CGRAM and hides every OAM sprite, so a switch
// between the synthetic pattern and the real cartridge never shows
// leftovers of the other.
void ClearVRAMAndCGRAM(Soup::Bus& bus);

} // namespace Platform
