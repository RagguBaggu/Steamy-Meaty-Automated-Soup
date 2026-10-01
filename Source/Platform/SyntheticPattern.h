#pragma once

namespace Soup {
class Bus;
} // namespace Soup

namespace UI {
struct SyntheticPatternToggles;
} // namespace UI

namespace Platform {

// A hand-built PPU scene that exercises every Soup::PPU feature through
// the hardware ports (BG1-3 priorities, one sprite, the 32-per-scanline
// cap, Mode 7 and EXTBG, HDMA, mosaic, windows, colour math) -- the
// Milestone 0 smoke test, still reachable from Dev Tools > General.

// Uploads the whole synthetic scene (after Platform::ClearVRAMAndCGRAM,
// Platform/Machine.h).
void SetupSyntheticPattern(Soup::Bus& bus);
// Writes the registers the PPU Test Pattern window's toggles control.
// Every frame while the pattern is on screen, and never otherwise: these
// writes would stomp the real game's registers.
void ApplySyntheticToggles(Soup::Bus& bus, const UI::SyntheticPatternToggles& toggles);

} // namespace Platform
