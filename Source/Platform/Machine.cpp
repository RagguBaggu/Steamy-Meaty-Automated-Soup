#include "Platform/Machine.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include "Core/SpcSongProvider.h"

namespace Platform {

namespace {

// Fills a Boot::TitleScreenAssets from the asset store's 14 title/game-
// select blobs (see Assets/AssetManifest.h). Every array is exactly its
// manifest entry's size, so a mismatch means a stale file.
bool LoadTitleScreenAssets(const Assets::AssetStore& store, Games::SMAS::Boot::TitleScreenAssets& out,
                           std::string& errorOut) {
    struct FileSpec {
        const char* name;
        uint8_t* dest;
        size_t size;
    };
    const FileSpec files[] = {
        {"SMAS_TitleScreenGFX_Section1", out.titleScreenGfxSection1.data(), out.titleScreenGfxSection1.size()},
        {"SMAS_TitleScreenGFX_Section2", out.titleScreenGfxSection2.data(), out.titleScreenGfxSection2.size()},
        {"SMAS_SplashScreenGFX", out.splashScreenGfx.data(), out.splashScreenGfx.size()},
        {"SMAS_TriangleTransitionalEffectGFX", out.triangleTransitionalEffectGfx.data(), out.triangleTransitionalEffectGfx.size()},
        {"SMAS_TriangleTransitionalEffectTilemap", out.triangleTransitionalEffectTilemap.data(), out.triangleTransitionalEffectTilemap.size()},
        {"SMAS_TitleScreenTilemap", out.titleScreenTilemap.data(), out.titleScreenTilemap.size()},
        {"SMAS_BoxArtGFX_Section1", out.boxArtGfxSection1.data(), out.boxArtGfxSection1.size()},
        {"SMAS_BoxArtGFX_Section2", out.boxArtGfxSection2.data(), out.boxArtGfxSection2.size()},
        {"SMAS_GameSelectScreenTilemap", out.gameSelectScreenTilemap.data(), out.gameSelectScreenTilemap.size()},
        {"SMAS_GameSelectScreenPalette", out.gameSelectScreenPalette.data(), out.gameSelectScreenPalette.size()},
        {"SMAS_TitleScreenPalette_Dark", out.titleScreenPaletteDark.data(), out.titleScreenPaletteDark.size()},
        {"SMAS_TitleScreenPalette_Light", out.titleScreenPaletteLight.data(), out.titleScreenPaletteLight.size()},
        {"SMAS_TitleScreenTextGFX", out.titleScreenTextGfx.data(), out.titleScreenTextGfx.size()},
        {"SMAS_FileSelectGFX", out.fileSelectGfx.data(), out.fileSelectGfx.size()},
    };
    for (const FileSpec& f : files) {
        if (!store.CopyExact(f.name, f.dest, f.size)) {
            errorOut = std::string("asset ") + f.name + " missing or not " + std::to_string(f.size) + " bytes";
            return false;
        }
    }
    return true;
}

// OAM sprite `index`'s 4 low-table bytes via the $2102-$2104 ports
// (word-addressed: each sprite is 2 words).
void WriteSprite(Soup::Bus& bus, int index, uint8_t x, uint8_t y, uint8_t tile, uint8_t attr) {
    const uint16_t addr = static_cast<uint16_t>(index * 2);
    bus.Write8(0x2102, static_cast<uint8_t>(addr & 0xFF));
    bus.Write8(0x2103, static_cast<uint8_t>((addr >> 8) & 0x01));
    bus.Write8(0x2104, x);
    bus.Write8(0x2104, y);
    bus.Write8(0x2104, tile);
    bus.Write8(0x2104, attr);
}

} // namespace

Machine::Machine() {
    input.AttachToBus(bus);
    ppu.AttachToBus(bus);
    hdma.AttachToBus(bus);
    dma.AttachToBus(bus);
    irq.AttachToBus(bus);
    apu.AttachToBus(bus);
}

bool LoadGameAssets(Assets::AssetStore& store, Machine& machine, GameAssets& out, std::string& error) {
    const size_t missing = store.MissingEntries().size();
    if (missing != 0) {
        error = std::to_string(missing) + " asset file(s) missing";
        return false;
    }
    if (!store.LoadAll(error)) {
        return false;
    }
    store.MapOntoBus(machine.bus);

    // The power-on APU RAM image goes into a real Snes_Spc-backed provider.
    // $0500 = !ARAM_SMAS_EngineLoc, the entry point every upload terminator
    // in the ROM jumps to (the importer checks).
    const std::vector<uint8_t>* engine = store.Find("SMAS_SPCEngine");
    auto spcProvider = std::make_unique<Soup::Audio::SpcSongProvider>();
    out.haveSpcEngine = engine && spcProvider->LoadEngine(engine->data(), engine->size(), 0x0500);
    if (out.haveSpcEngine) {
        machine.apu.SetSongProvider(std::move(spcProvider));
    }
    // LoadAll succeeded, so every manifest name resolves from here on.
    Games::SMAS::Boot::AudioSampleData& audio = out.shell.audio;
    audio.randomChatterSamples = *store.Find("SMAS_RandomChatterSamples");
    audio.mainSamples = *store.Find("SMAS_MainSamples");
    audio.smb1MusicBank = *store.Find("SMB1_MusicBank");
    audio.smb2uMusicBank = *store.Find("SMB2U_MusicBank");
    audio.smb3LevelMusicBank = *store.Find("SMB3_MusicBank_Level");
    audio.smb3OverworldMusicBank = *store.Find("SMB3_MusicBank_Overworld");
    out.shell.hasAudio = true;
    // Both must be set before Boot::Init(): it uses the title assets in
    // InitializeCurrentGamemode(0) and the save template in
    // VerifySaveDataIsValid straight away.
    out.shell.hasTitleScreen = LoadTitleScreenAssets(store, out.shell.titleScreen, error);
    out.shell.hasPremadeSaveFileData = store.CopyExact("SMAS_PremadeSaveFileData", out.shell.premadeSaveFileData.data(),
                                                       out.shell.premadeSaveFileData.size());
    return out.shell.hasTitleScreen && out.shell.hasPremadeSaveFileData;
}

void PowerOnCartridge(Machine& machine, std::optional<Games::SMAS::Cartridge>& cart, const GameAssets& assets) {
    cart.reset();
    std::fill(machine.bus.Wram(), machine.bus.Wram() + Soup::Bus::kWRAMSize, uint8_t{0});
    ClearVRAMAndCGRAM(machine.bus);
    cart.emplace(machine.bus, machine.ppu, machine.apu, machine.input, machine.irq, assets.shell);
    cart->PowerOn();
}

// SetupPPUTestPattern (and friends) assume BG1's tilemap word range ($0000+)
// starts zeroed, which is only true the very first time -- once real SMAS
// graphics have been uploaded there (its character data also lands at word
// $0000), switching back to the synthetic pattern would otherwise show
// whatever was left over from that upload instead of a clean, deterministic
// pattern. Clearing all of VRAM/CGRAM (and hiding every real OAM sprite,
// since nothing else -- see oamBuffer_'s comment in Boot.h -- ever flushes
// OAM state on a mode switch either) before each display-mode switch keeps
// the modes independent of each other and of switch order.
void ClearVRAMAndCGRAM(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80);
    bus.Write8(0x2116, 0x00);
    bus.Write8(0x2117, 0x00);
    for (int i = 0; i < 0x8000; ++i) { // 32768 words = full 64KB VRAM
        bus.Write8(0x2118, 0x00);
        bus.Write8(0x2119, 0x00);
    }
    bus.Write8(0x2121, 0x00);
    for (int i = 0; i < 256; ++i) {
        bus.Write8(0x2122, 0x00);
        bus.Write8(0x2122, 0x00);
    }
    for (int i = 0; i < 128; ++i) {
        WriteSprite(bus, i, 0, 0xF0, 0, 0); // Y=$F0: off the visible 224-line screen.
    }
}

} // namespace Platform
