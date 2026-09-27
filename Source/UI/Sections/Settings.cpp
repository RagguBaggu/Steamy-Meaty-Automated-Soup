// Settings: how the port looks, sounds and is controlled. None of these
// reach game code -- the platform reads the CVars (Source/Platform/main.cpp).

#include <imgui.h>

#include "Assets/AssetManifest.h"
#include "UI/CVar.h"
#include "UI/Menu.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

void DrawInterface(UI::UIContext&) {
    UI::SectionHeader("Menu");
    UI::CVarSliderFloat("UI scale", "gUI.Scale", 1.0f, 0.75f, 2.0f, "%.2fx",
                        "Scales every menu and window: text, spacing and controls.");
    UI::CVarSliderFloat("Backdrop opacity", "gUI.MenuOpacity", 0.85f, 0.2f, 1.0f, "%.2f",
                        "How much the menu dims the game behind it.");
    UI::CVarCheckbox("Freeze the game while the menu is open", "gUI.MenuFreezesGame", false,
                     "Off: the game keeps running behind the menu, and a level pauses itself with the game's own "
                     "pause menu (press Start to carry on once the menu is closed). On: everything stops until "
                     "the menu closes.");
    UI::CVarCheckbox("Use the system font (Segoe UI)", "gUI.SystemFont", true,
                     "Off falls back to ImGui's built-in pixel font. Takes effect on the next launch.");
    UI::SectionHeader("On screen");
    UI::CVarCheckbox("Show FPS counter", "gUI.ShowFps", false,
                     "A small readout in the corner: host frame rate and the measured game clock.");
}

void DrawVideo(UI::UIContext&) {
    UI::SectionHeader("Picture");
    static const char* const kAspect[] = {"Square pixels (8:7)", "4:3, as a CRT showed it", "Stretch to window"};
    UI::CVarCombo("Aspect ratio", "gVideo.Aspect", 0, kAspect, 3,
                  "The SNES drew 256x224 onto a 4:3 television, so its pixels were slightly wide.");
    UI::CVarCheckbox("Integer scaling", "gVideo.IntegerScale", true,
                     "Scale by whole multiples only, so every pixel is the same size. "
                     "Ignored by \"Stretch to window\".");
    UI::CVarCheckbox("Smooth (bilinear) filtering", "gVideo.LinearFilter", false,
                     "Off keeps the pixels sharp.");
    UI::SectionHeader("Display");
    UI::CVarCheckbox("VSync", "gVideo.VSync", true,
                     "Sync presentation to the monitor. The game clock is fixed at 60.0988 Hz either way.");
    UI::CVarCheckbox("Fullscreen", "gVideo.Fullscreen", false, "Borderless fullscreen. F11 toggles it too.");
}

void DrawAudio(UI::UIContext& ctx) {
    UI::SectionHeader("Output");
    UI::CVarSliderInt("Volume", "gAudio.Volume", 100, 0, 100, "%d%%");
    UI::CVarCheckbox("Mute", "gAudio.Mute", false);
    UI::SectionHeader("Engine");
    ImGui::Text("Audio device: %s", ctx.stats.audioDeviceOpen ? "open" : "failed to open (see the console)");
    ImGui::TextWrapped("Sound engine: %s", ctx.stats.haveSpcEngine
                                               ? "the cartridge's own SPC700 engine, on the vendored Snes_Spc core"
                                               : "silent (the engine image is missing from Assets/)");
    UI::Notice("The music and sound effects are the real SMAS sound engine running on an emulated APU, so "
               "there is no per-channel mix to adjust here. The Audio / APU dev window has the port-level detail.");
}

void DrawAssets(UI::UIContext& ctx) {
    UI::SectionHeader("Assets");
    if (ctx.assets.ready) {
        ImGui::Text("All %zu asset files are present in Assets/.", Assets::Manifest().size());
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%zu of %zu asset files missing.", ctx.assets.missing,
                           Assets::Manifest().size());
    }
    UI::Notice("This port ships none of Nintendo's data. It extracts what it needs from your own Super Mario "
               "All-Stars (USA) ROM into Assets/; the ROM itself is neither copied nor modified. Re-importing "
               "overwrites Assets/ and is only needed after an update adds a manifest entry.");
    UI::SectionHeader("Import from a ROM");
    UI::DrawRomImportForm(ctx);
}

} // namespace

UI_REGISTER(RegisterSettingsSections) {
    UI::RegisterSection("Settings", "Interface", 0).Keywords("scale font opacity fps").Common(DrawInterface);
    UI::RegisterSection("Settings", "Video", 10)
        .Keywords("aspect integer filter vsync fullscreen graphics")
        .Common(DrawVideo);
    UI::RegisterSection("Settings", "Audio", 20).Keywords("volume mute sound music").Common(DrawAudio);
    UI::RegisterSection("Settings", "ROM & Assets", 40).Keywords("import rom assets").Common(DrawAssets);
}
