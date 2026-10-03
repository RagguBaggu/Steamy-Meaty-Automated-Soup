#include "UI/FrameCapture.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include "Core/Bus.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMAS/Cartridge.h"
#include "Platform/DataRoot.h"
#include "UI/GameTools.h"
#include "UI/UIContext.h"

namespace UI {
namespace {

CaptureResult g_last;

bool WriteBin(const std::filesystem::path& path, const void* data, size_t size) {
    std::FILE* out = std::fopen(path.string().c_str(), "wb");
    if (!out) {
        return false;
    }
    const bool ok = std::fwrite(data, 1, size, out) == size;
    std::fclose(out);
    return ok;
}

std::string Timestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &local);
    return buf;
}

std::vector<uint8_t> ReadWram(UIContext& ctx) {
    std::vector<uint8_t> wram(0x20000);
    for (size_t i = 0; i < wram.size(); ++i) {
        wram[i] = ctx.bus->Read8(static_cast<uint32_t>(0x7E0000 + i));
    }
    return wram;
}

void WriteRegs(const std::filesystem::path& path, const Soup::PPU::DebugBGConfig& cfg) {
    std::FILE* out = std::fopen(path.string().c_str(), "w");
    if (!out) {
        return;
    }
    std::fprintf(out,
                 "BGMODE %02X\nTM %02X\nTS %02X\nOBSEL %02X\n"
                 "CGWSEL %02X\nCGADSUB %02X\n"
                 "W12SEL %02X\nW34SEL %02X\nWOBJSEL %02X\n"
                 "WIN1 %02X-%02X\nWIN2 %02X-%02X\n"
                 "WBGLOG %02X\nWOBJLOG %02X\n",
                 cfg.bgMode, cfg.mainScreen, cfg.subScreen, cfg.obsel, cfg.cgwsel, cfg.cgadsub, cfg.w2123,
                 cfg.w2124, cfg.w2125, cfg.win1Left, cfg.win1Right, cfg.win2Left, cfg.win2Right, cfg.bgWindowLogic,
                 cfg.objColorWindowLogic);
    for (int b = 0; b < 4; ++b) {
        std::fprintf(out, "BG%d SC %02X NBA %X HOFS %04X VOFS %04X\n", b + 1, cfg.sc[b],
                     (cfg.nba[b / 2] >> ((b % 2) * 4)) & 0x0F, cfg.hofs[b], cfg.vofs[b]);
    }
    std::fclose(out);
}

void WritePpm(const std::filesystem::path& path, const uint32_t* framebuffer) {
    std::FILE* out = std::fopen(path.string().c_str(), "wb");
    if (!out) {
        return;
    }
    std::fprintf(out, "P6\n%d %d\n255\n", Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight);
    for (int i = 0; i < Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight; ++i) {
        const uint32_t px = framebuffer[i];
        const unsigned char rgb[3] = {static_cast<unsigned char>(px & 0xFF), static_cast<unsigned char>((px >> 8) & 0xFF),
                                      static_cast<unsigned char>((px >> 16) & 0xFF)};
        std::fwrite(rgb, 1, 3, out);
    }
    std::fclose(out);
}

bool WriteBmp(const std::filesystem::path& path, const uint32_t* framebuffer) {
    // The framebuffer's bytes are R, G, B, A in memory order.
    SDL_Surface* surface = SDL_CreateSurfaceFrom(Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight,
                                                 SDL_PIXELFORMAT_RGBA32, const_cast<uint32_t*>(framebuffer),
                                                 Soup::PPU::kScreenWidth * 4);
    if (!surface) {
        return false;
    }
    const bool ok = SDL_SaveBMP(surface, path.string().c_str());
    SDL_DestroySurface(surface);
    return ok;
}

template <typename RamGame>
void WriteRamNames(const std::filesystem::path& path, const RamGame& game) {
    std::FILE* out = std::fopen(path.string().c_str(), "w");
    if (!out) {
        return;
    }
    for (const auto& var : RamGame::RamMap()) {
        std::fprintf(out, "$%04X %-48s", var.address, var.name);
        for (uint16_t i = 0; i < var.size; ++i) {
            std::fprintf(out, " %02X", game.DebugPeekRam(static_cast<uint16_t>(var.address + i)));
        }
        std::fprintf(out, "\n");
    }
    std::fclose(out);
}

void WriteInfo(const std::filesystem::path& path, UIContext& ctx, GameID game) {
    std::FILE* out = std::fopen(path.string().c_str(), "w");
    if (!out) {
        return;
    }
    Games::SMAS::Cartridge* cart = ctx.Cart();
    std::fprintf(out, "Game: %s\n", game == GameID::None ? "SMAS shell" : GameTabName(game));
    std::fprintf(out, "$7FFF00 CurrentGameX2: %02X\n", cart ? cart->ActiveGameX2() : 0);
    std::fprintf(out, "Game frames since launch of the app: %llu\n",
                 static_cast<unsigned long long>(ctx.stats.totalGameFrames));
    std::fprintf(out, "Pad 1: %04X  Pad 2: %04X (hardware bit order, see Core/Input.h)\n",
                 ctx.input->ControllerState(0), ctx.input->ControllerState(1));
    if (cart) {
        switch (game) {
            case GameID::None: {
                Games::SMAS::Boot& shell = cart->Shell();
                std::fprintf(out, "Shell: frame counter %u, game mode %u\n", shell.FrameCounter(), shell.GameMode());
                break;
            }
            case GameID::SMB1: {
                const Games::SMB1::Game& g = cart->Smb1();
                std::fprintf(out, "SMB1: game mode %u, state %u, loader sub-state %02X, world %u, level %u, frame counter %02X\n",
                             g.GameMode(), g.CurrentState(), g.LoaderSubState(), g.CurrentWorld(), g.CurrentLevel(),
                             g.FrameCounter());
                break;
            }
            case GameID::LostLevels: {
                const Games::SMBLL::Game& g = cart->Smbll();
                std::fprintf(out, "SMBLL: game mode %u, state %u, world %u, level %u, frame counter %02X\n",
                             g.GameMode(), g.CurrentState(), g.CurrentWorld(), g.CurrentLevel(), g.FrameCounter());
                break;
            }
            case GameID::SMB2: {
                const Games::SMB2U::Game& g = cart->Smb2u();
                std::fprintf(out, "SMB2U: frames %llu, VBlanks %llu, NMI %s\nStubs reached:\n", g.FrameCount(),
                             g.VBlankCount(), g.NmiEnabled() ? "on" : "off");
                for (const std::string& stub : g.StubsHit()) {
                    std::fprintf(out, "  %s\n", stub.c_str());
                }
                break;
            }
            case GameID::SMB3: {
                const Games::SMB3::Game& g = cart->Smb3();
                std::fprintf(out, "SMB3: frames %llu, VBlanks %llu, IRQs %llu, NMI %s\nStubs reached:\n", g.FrameCount(),
                             g.VBlankCount(), g.IrqCount(), g.NmiEnabled() ? "on" : "off");
                for (const std::string& stub : g.StubsHit()) {
                    std::fprintf(out, "  %s\n", stub.c_str());
                }
                break;
            }
        }
    }
    if (const GameTools* tools = ToolsFor(game)) {
        std::fprintf(out, "\nPlayer active (level frame, normal control): %s\n",
                     tools->PlayerActive(ctx) ? "yes" : "no");
        std::fprintf(out, "Watch list (WRAM offset, value):\n");
        for (const WatchVar& var : tools->Watches()) {
            std::fprintf(out, "  %-32s $%05X = ", var.name, var.address);
            for (uint8_t i = 0; i < var.size; ++i) {
                std::fprintf(out, "%02X ", PeekWram(ctx, var.address + i));
            }
            std::fprintf(out, "\n");
        }
    }
    std::fclose(out);
}

} // namespace

bool LegacySmb1CaptureDefault() {
    return !Platform::PortableBuild();
}

CaptureResult CaptureFrame(UIContext& ctx, bool alsoWriteLegacySmb1Files) {
    CaptureResult result;
    const GameID game = ctx.ActiveGame();
    Games::SMAS::Cartridge* cart = ctx.Cart();
    const std::filesystem::path dir = std::filesystem::path("Captures") /
        (std::string(GameFileTag(game)) + "_" + Timestamp() + "_f" + std::to_string(ctx.stats.totalGameFrames));
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        result.message = "Could not create " + dir.string() + ": " + ec.message();
        g_last = result;
        return result;
    }

    const std::vector<uint8_t> wram = ReadWram(ctx);
    bool ok = WriteBin(dir / "vram.bin", ctx.ppu->DebugVRAM(), 0x10000) &&
              WriteBin(dir / "cgram.bin", ctx.ppu->DebugCGRAM(), 512) &&
              WriteBin(dir / "oam.bin", ctx.ppu->DebugOAM(), 544) && WriteBin(dir / "wram.bin", wram.data(), wram.size());
    if (ctx.bus->SRAMData() && ctx.bus->SRAMSize() != 0) {
        ok = WriteBin(dir / "sram.bin", ctx.bus->SRAMData(), ctx.bus->SRAMSize()) && ok;
    }
    const Soup::PPU::DebugBGConfig cfg = ctx.ppu->DebugBG();
    WriteRegs(dir / "regs.txt", cfg);
    if (ctx.framebuffer) {
        ok = WriteBmp(dir / "screen.bmp", ctx.framebuffer) && ok;
    }
    WriteInfo(dir / "info.txt", ctx, game);
    if (cart && game == GameID::SMB1) {
        WriteRamNames(dir / "ram_names.txt", cart->Smb1());
    } else if (cart && game == GameID::LostLevels) {
        WriteRamNames(dir / "ram_names.txt", cart->Smbll());
    }

    // The flat set the SMB1 Layer 2 tools read, exactly as the old "Capture
    // frame" button wrote it. capture.smb1ram is the first $2000 bytes of
    // WRAM (SMB1's RAM has lived in bus WRAM since the WRAM migration).
    if (alsoWriteLegacySmb1Files && game == GameID::SMB1) {
        WriteBin("capture.vram", ctx.ppu->DebugVRAM(), 0x10000);
        WriteBin("capture.cgram", ctx.ppu->DebugCGRAM(), 512);
        WriteBin("capture.oam", ctx.ppu->DebugOAM(), 544);
        WriteBin("capture.wram", wram.data(), wram.size());
        WriteBin("capture.smb1ram", wram.data(), 0x2000);
        if (ctx.framebuffer) {
            WritePpm("capture.ppm", ctx.framebuffer);
        }
        WriteRegs("capture.regs", cfg);
    }

    result.ok = ok;
    result.directory = dir.string();
    result.message = ok ? "Captured to " + result.directory : "Captured to " + result.directory + " (some files failed)";
    SDL_Log("%s", result.message.c_str());
    g_last = result;
    return result;
}

const CaptureResult& LastCapture() {
    return g_last;
}

} // namespace UI
