// Milestone 0: platform layer bootstrap. Proves SDL3 window/GL context
// creation, the main loop, and the ImGui overlay work before any libSoup
// or ported game code exists.

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_opengl3.h>

#include <array>
#include <cstdint>

#include "Core/Bus.h"
#include "Core/HDMA.h"
#include "Core/Input.h"
#include "Core/PPU.h"

namespace {

void WriteVRAMWord(Soup::Bus& bus, uint16_t address, uint16_t value) {
    bus.Write8(0x2116, static_cast<uint8_t>(address & 0xFF));
    bus.Write8(0x2117, static_cast<uint8_t>(address >> 8));
    bus.Write8(0x2118, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(0x2119, static_cast<uint8_t>(value >> 8));
}

// Writes OAM sprite `index`'s 4 low-table bytes via the $2102-$2104 ports
// (word-addressed: each sprite is 2 words).
void WriteSprite(Soup::Bus& bus, int index, uint8_t x, uint8_t y, uint8_t tile, uint8_t attr) {
    uint16_t addr = static_cast<uint16_t>(index * 2);
    bus.Write8(0x2102, static_cast<uint8_t>(addr & 0xFF));
    bus.Write8(0x2103, static_cast<uint8_t>((addr >> 8) & 0x01));
    bus.Write8(0x2104, x);
    bus.Write8(0x2104, y);
    bus.Write8(0x2104, tile);
    bus.Write8(0x2104, attr);
}

// Mode 7 matrix/center/scroll registers ($211B-$2120, and $210D/$210E for
// M7HOFS/M7VOFS) share a write latch: low byte first, then high byte.
void WriteM7Reg(Soup::Bus& bus, uint16_t reg, int16_t value) {
    bus.Write8(reg, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(reg, static_cast<uint8_t>((value >> 8) & 0xFF));
}

// Sets up a Mode 7 test independent of SetupPPUTestPattern's Mode 1 scene:
// an identity matrix (no rotation/scale) so screen (x,y) maps straight to
// map (x,y), with a single 8x8 cyan tile at the map origin -- makes the
// expected output trivial to check without doing rotation math by hand.
void SetupMode7TestPattern(Soup::Bus& bus) {
    // Mode 7's tilemap covers the ENTIRE word range $0000-$3FFF (128x128
    // map, one byte per position), which overlaps BG1-3's tilemaps/chardata
    // from SetupPPUTestPattern -- both setups run at once so the debug UI
    // can toggle between them. Word $0000 is BG1's tile(0,0), so writing
    // Mode 7's map/tile there corrupted the Mode 1 scene. $0C00-$0C7F is
    // unused by everything else, so put map position (row 24, col 0) and
    // its tile there instead; the visible tile lands at screen (0,192).
    WriteVRAMWord(bus, 0x0C00, 0x0031); // map(row24,col0) tile number = $31 (49)
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C40 + i), 0x0500); // tile 49: solid colorIndex 5
    }
    bus.Write8(0x2121, 0x05);
    bus.Write8(0x2122, 0xE0); bus.Write8(0x2122, 0x7F); // color $05: cyan ($7FE0)

    // EXTBG test tile: map(row24,col1), adjacent to the BG1 tile above, at
    // screen (8,192). Byte $B2 = bit7 set (BG2, under EXTBG) | tile $32(50).
    // Without EXTBG this byte is read as tile 178 (unwritten -> transparent);
    // with EXTBG it should show as a BG2 pixel instead.
    WriteVRAMWord(bus, 0x0C01, 0x00B2);
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C80 + i), 0x0600); // tile 50: solid colorIndex 6
    }
    bus.Write8(0x2121, 0x06);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x7C); // color $06: magenta ($7C1F)

    WriteM7Reg(bus, 0x211B, 256); // M7A = 1.0
    WriteM7Reg(bus, 0x211C, 0);   // M7B = 0
    WriteM7Reg(bus, 0x211D, 0);   // M7C = 0
    WriteM7Reg(bus, 0x211E, 256); // M7D = 1.0
    WriteM7Reg(bus, 0x211F, 0);   // M7X = 0
    WriteM7Reg(bus, 0x2120, 0);   // M7Y = 0
}

// HDMA test: channel 0 rewrites BG1HOFS every scanline so scanline Y's
// horizontal scroll = Y, shearing BG1's vertical red/blue bars into a
// diagonal -- a classic real use of HDMA (see docs/ARCHITECTURE.md's PPU
// strategy) and an easy one to check by hand: without HDMA every scanline
// samples the same column, so (0,0) and (0,5) would match; with it, scanline
// 5's shifted sample should land in BG1's transparent gap instead.
void SetupHDMATestPattern(Soup::Bus& bus) {
    constexpr uint16_t kTableAddr = 0x1000; // WRAM (mirrored at bank $00 for HDMA's source read)
    bus.Write8(kTableAddr, 0x80 | 100); // repeat flag set, 100 lines
    for (int line = 0; line < 100; ++line) {
        uint16_t addr = static_cast<uint16_t>(kTableAddr + 1 + line * 2);
        bus.Write8(addr, static_cast<uint8_t>(line));      // low byte -> becomes the scroll latch
        bus.Write8(static_cast<uint16_t>(addr + 1), 0x00); // high byte -> combined stays == line
    }
    bus.Write8(static_cast<uint16_t>(kTableAddr + 1 + 100 * 2), 0x00); // terminator

    bus.Write8(0x4300, 0x02); // channel 0: mode 2 (1 register, write twice)
    bus.Write8(0x4301, 0x0D); // destination = $210D (BG1HOFS)
    bus.Write8(0x4302, static_cast<uint8_t>(kTableAddr & 0xFF));
    bus.Write8(0x4303, static_cast<uint8_t>(kTableAddr >> 8));
    bus.Write8(0x4304, 0x00); // source bank
}

// Pokes tiles/tilemaps/palettes for BG1-3 straight through the PPU's
// hardware ports, the same way ported game code will via DMA. Exercises
// VRAM/CGRAM writes, tile/tilemap decode, and the priority compositor
// (including the Mode 1 "BG3 priority" bit) before any real game asset
// pipeline exists.
void SetupPPUTestPattern(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80); // VMAIN: +1 word, increment after high-byte write

    // BG1 (4bpp, char base $1000, tilemap $0000): left 4 columns of every
    // tile are opaque (colorIndex 1, palette 0 -> red), right 4 transparent.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1000 + row), 0x00F0); // plane0=$F0,plane1=$00
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1008 + row), 0x0000); // planes2-3 unused
    }

    // BG2 (4bpp, char base $2000, tilemap $0400): fully opaque, palette
    // group 1 (colorIndex 1 -> cgram $11 -> blue).
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2000 + row), 0x00FF);
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2008 + row), 0x0000);
    }
    WriteVRAMWord(bus, 0x0400, 0x0400); // tile 0, palette group 1, no flip/priority

    // BG3 (2bpp, char base $3000, tilemap $0800): fully opaque, palette
    // group 2 (colorIndex 1 -> cgram $09 -> yellow), tile priority bit SET
    // so toggling BGMODE's "BG3 priority" bit brings it to the very front.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x3000 + row), 0x00FF);
    }
    // Every tilemap entry needs priority=1, not just one tile, or only that
    // single 8x8 tile would draw in front when the checkbox below is set.
    for (uint16_t entry = 0; entry < 0x0400; ++entry) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0800 + entry), 0x2800); // tile 0, palette group 2, priority=1
    }

    bus.Write8(0x2121, 0x00);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x00); // color $00: black (backdrop)
    bus.Write8(0x2121, 0x01);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x00); // color $01: red   ($001F)
    bus.Write8(0x2121, 0x11);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x7C); // color $11: blue  ($7C00)
    bus.Write8(0x2121, 0x09);
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x03); // color $09: yellow($03FF)
    bus.Write8(0x2121, 0x81); // OBJ palette group 0, color 1 -> cgram $81
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x7F); // color $81: white ($7FFF)

    bus.Write8(0x210B, 0x21); // BG12NBA: BG1 char $1000, BG2 char $2000
    bus.Write8(0x210C, 0x03); // BG34NBA: BG3 char $3000
    bus.Write8(0x2107, 0x00); // BG1SC: tilemap $0000, 32x32
    bus.Write8(0x2108, 0x04); // BG2SC: tilemap $0400, 32x32
    bus.Write8(0x2109, 0x08); // BG3SC: tilemap $0800, 32x32

    // One 8x8 sprite (OAM index 0) at (100, 50), solid white, priority 3
    // (frontmost tier) -- char base $4000, distinct from every BG's.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x4000 + row), 0x00FF);
    }
    bus.Write8(0x2101, 0x04); // OBSEL: OBJ char base = 4 * $1000, size pair 0 (8x8/16x16)
    WriteSprite(bus, 0, 100, 50, 0, 0x30); // priority=3, palette=0, no flip

    // Scanline-limit test: 33 more 8x8 sprites (OAM 1-33), all on scanline
    // y=60-67, one more than the hardware's 32-sprites-per-scanline cap.
    // The 33rd (OAM index 33, at x=128) should be dropped -- real hardware
    // only draws the first 32 it encounters in OAM order per scanline --
    // and $213E's range-over bit should end up set for the frame.
    for (int i = 1; i <= 33; ++i) {
        WriteSprite(bus, i, static_cast<uint8_t>((i - 1) * 4), 60, 0, 0x30);
    }

    bus.Write8(0x212C, 0x17); // TM: enable BG1+BG2+BG3+OBJ on the main screen
    bus.Write8(0x2100, 0x0F); // INIDISP: full brightness, no force-blank
}

} // namespace

int main(int, char**) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_Window* window = SDL_CreateWindow(
        "SMAS PC Port",
        1280, 720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    SDL_GLContext glContext = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, glContext);
    SDL_GL_SetSwapInterval(1); // vsync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForOpenGL(window, glContext);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Milestone 0 smoke test for libSoup: proves SDL3 input reaches
    // Soup::Input and is readable back out through Soup::Bus's $4218-$421B
    // auto-joypad-read registers before any ported game code exists.
    Soup::Bus bus;
    Soup::Input input;
    input.AttachToBus(bus);

    Soup::PPU ppu;
    ppu.AttachToBus(bus);
    Soup::HDMA hdma;
    hdma.AttachToBus(bus);
    SetupPPUTestPattern(bus);
    SetupMode7TestPattern(bus);
    SetupHDMATestPattern(bus);
    bool bg3PriorityOnTop = false;
    bool mode7Enabled = false;
    bool hdmaEnabled = false;
    bool mosaicEnabled = false;
    bool windowEnabled = false;
    bool colorMathEnabled = false;
    bool extBGEnabled = false;

    std::array<uint32_t, Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight> framebuffer{};
    GLuint ppuTexture;
    glGenTextures(1, &ppuTexture);
    glBindTexture(GL_TEXTURE_2D, ppuTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(window)) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                running = false;
            }
        }

        input.Poll();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("SMAS PC Port - Platform Bootstrap");
        ImGui::Text("SDL3 + OpenGL3 + ImGui are alive.");
        ImGui::Text("Frame time: %.3f ms (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

        ImGui::Separator();
        ImGui::Text("libSoup smoke test: Input -> Bus $4218-$421B");
        uint8_t p1Lo = bus.Read8(0x4218);
        uint8_t p1Hi = bus.Read8(0x4219);
        ImGui::Text("P1 raw: $%02X %02X", p1Hi, p1Lo);
        ImGui::Text("Up=%d Down=%d Left=%d Right=%d Start=%d Select=%d A=%d B=%d X=%d Y=%d L=%d R=%d",
            (p1Lo & Soup::Input::kUp) != 0, (p1Lo & Soup::Input::kDown) != 0,
            (p1Lo & Soup::Input::kLeft) != 0, (p1Lo & Soup::Input::kRight) != 0,
            (p1Lo & Soup::Input::kStart) != 0, (p1Lo & Soup::Input::kSelect) != 0,
            (p1Hi & (Soup::Input::kA >> 8)) != 0, (p1Lo & Soup::Input::kB) != 0,
            (p1Hi & (Soup::Input::kX >> 8)) != 0, (p1Lo & Soup::Input::kY) != 0,
            (p1Hi & (Soup::Input::kL >> 8)) != 0, (p1Hi & (Soup::Input::kR >> 8)) != 0);
        ImGui::TextUnformatted("(Arrow keys, Enter=Start, RShift=Select, Z=B, X=A, A=Y, S=X, Q=L, W=R, or a connected gamepad)");
        ImGui::End();

        bus.Write8(0x2105, mode7Enabled ? 0x07
            : static_cast<uint8_t>(0x01 | (bg3PriorityOnTop ? 0x08 : 0x00)));
        bus.Write8(0x420C, hdmaEnabled ? 0x01 : 0x00);

        // Mosaic: 8x8 blocks on BG1 collapse its 4px red/4px transparent
        // pattern to whichever color the block's left edge (a multiple of
        // 8) has -- always the opaque/red side -- so x=4 should turn red.
        bus.Write8(0x2106, mosaicEnabled ? 0x71 : 0x00); // size=7(->8px), BG1 enabled

        // Window: Window1 covers x=0..127, BG1 set to hide INSIDE it, so
        // the left half falls through to BG2 (blue) while the right half
        // is unaffected.
        bus.Write8(0x2126, 0x00);
        bus.Write8(0x2127, 127);
        bus.Write8(0x2123, windowEnabled ? 0x02 : 0x00); // BG1 Window1 = "Inside"

        // Color math: add fixed color (pure blue, max intensity) into
        // whichever layer wins each pixel, when that layer's bit is set in
        // $2131. BG1's red pixels should turn magenta.
        bus.Write8(0x2132, 0x9F); // set blue channel = $1F (bit7 selects blue)
        bus.Write8(0x2131, colorMathEnabled ? 0x01 : 0x00); // enable color math for BG1
        bus.Write8(0x2133, extBGEnabled ? 0x40 : 0x00); // SETINI: Mode 7 EXTBG

        ppu.RenderFrame(framebuffer.data(), bus, hdma);
        glBindTexture(GL_TEXTURE_2D, ppuTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight,
            0, GL_RGBA, GL_UNSIGNED_BYTE, framebuffer.data());

        ImGui::Begin("libSoup PPU preview (BG1-3, Mode 0-6)");
        ImGui::TextUnformatted("Red bars = BG1 (transparent gaps), blue = BG2, yellow = BG3, white sprite at (100,50).");
        ImGui::Checkbox("BGMODE bit3: BG3 priority tiles draw above BG1/BG2", &bg3PriorityOnTop);
        ImGui::Checkbox("Mode 7 (identity matrix, cyan tile at map origin)", &mode7Enabled);
        ImGui::Checkbox("HDMA: shear BG1 via per-scanline BG1HOFS = Y", &hdmaEnabled);
        ImGui::Checkbox("Mosaic: 8px blocks on BG1", &mosaicEnabled);
        ImGui::Checkbox("Window: hide BG1 for x<128", &windowEnabled);
        ImGui::Checkbox("Color math: add fixed blue into the winning layer", &colorMathEnabled);
        ImGui::Checkbox("Mode 7 EXTBG: enable BG2 tile at (8,192)", &extBGEnabled);
        for (int group = 0; group < 4; ++group) {
            int base = group * 4;
            ImGui::Text("row0 x=%2d..%2d: $%08X $%08X $%08X $%08X", base, base + 3,
                framebuffer[base], framebuffer[base + 1], framebuffer[base + 2], framebuffer[base + 3]);
        }
        // Sprite spans x=[100,108), y=[50,58); check a pixel inside vs. just outside.
        auto at = [&](int px, int py) { return framebuffer[py * Soup::PPU::kScreenWidth + px]; };
        ImGui::Text("sprite (100,50) inside=$%08X  left-edge(99,50)=$%08X  right-edge(108,50)=$%08X",
            at(100, 50), at(99, 50), at(108, 50));
        ImGui::Text("mode7 tile(3,195)=$%08X (expect cyan $FFFFFF00)  outside(20,20)=$%08X (expect backdrop $FF000000)",
            at(3, 195), at(20, 20));
        ImGui::Text("hdma (0,0)=$%08X  (0,5)=$%08X  -- with HDMA on, (0,5) should differ from (0,0) (shifted into BG1's gap)",
            at(0, 0), at(0, 5));
        ImGui::Text("mosaic (4,0)=$%08X -- expect red $FF0000FF once enabled (was blue $FFFF0000)", at(4, 0));
        ImGui::Text("window (0,0)=$%08X (expect blue once enabled)  (200,0)=$%08X (expect unaffected)",
            at(0, 0), at(200, 0));
        ImGui::Text("colormath (0,0)=$%08X (expect magenta $FFFF00FF once enabled)", at(0, 0));
        ImGui::Text("extbg (11,195)=$%08X (needs Mode 7 + EXTBG both on; expect magenta $FFFF00FF, else backdrop)",
            at(11, 195));
        ImGui::Text("scanline limit: accepted sprite1 (0,63)=$%08X (expect white)", at(0, 63));
        // x=134 falls in sprite33's x=[128,136) span but outside sprite32's
        // x=[124,132) -- sprites are spaced 4px apart but are 8px wide, so
        // adjacent ones overlap and x=128 itself is covered by BOTH.
        ImGui::Text("scanline limit: dropped sprite33 (134,63)=$%08X (expect BG1 red, NOT white)", at(134, 63));
        ImGui::Text("$213E status = $%02X (expect bit6/range-over set: $40-$7F range)", bus.Read8(0x213E));
        ImGui::Image(static_cast<ImTextureID>(ppuTexture),
            ImVec2(Soup::PPU::kScreenWidth * 2.0f, Soup::PPU::kScreenHeight * 2.0f));
        ImGui::End();

        ImGui::Render();
        int drawableW, drawableH;
        SDL_GetWindowSizeInPixels(window, &drawableW, &drawableH);
        glViewport(0, 0, drawableW, drawableH);
        glClearColor(0.10f, 0.10f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        SDL_GL_SwapWindow(window);
    }

    glDeleteTextures(1, &ppuTexture);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DestroyContext(glContext);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
