#pragma once

#include <SDL3/SDL.h>

#include <imgui.h>

#include <cstdint>
#include <vector>

#include "Core/SpcSongProvider.h"

namespace Soup {
class APU;
}

// The host side both programs share -- the port and the level editor
// (docs/EDITOR_PLAN.md §6, "Structure"): the SDL3 window with its OpenGL 3.3
// context and ImGui, the game picture as a texture and where it goes, and
// the audio device fed one game frame at a time. Platform/Machine.h is the
// emulated side.
namespace Platform {

// NTSC SNES frame rate: the console's 21.477272 MHz master clock over one
// 262-line non-interlaced frame (1364 master cycles per line, less the one
// short line) = 60.0988 Hz. Both programs run the game at exactly this rate
// regardless of the display's refresh, and each game frame renders exactly
// its own share of audio: 32000 / 60.0988 = 532.457 stereo samples, carried
// as a fraction across frames.
inline constexpr double kSnesFrameHz = 60.0988;

// Matches Snes_Spc's fixed native output rate (real APU hardware's actual
// rate) rather than a conventional PC default -- SDL's audio stream
// converts to whatever the physical device actually wants, so there's no
// reason to resample ourselves. SilentSongProvider doesn't care either way.
inline constexpr int kAudioSampleRateHz = Snes_Spc::sample_rate;

// SDL (video, gamepads, audio), a window with an OpenGL 3.3 core context,
// and an ImGui context on its two backends. Fonts and style are the
// program's own.
class HostWindow {
public:
    // False (logged) when SDL or the window cannot be set up. `hidden`: never
    // shown (a self-test that must not take the desktop's focus).
    bool Open(const char* title, int width, int height, bool hidden = false);
    // Everything Open made, in reverse; SDL_Quit last.
    void Close();
    SDL_Window* Window() const { return window_; }
    // The two backends' frames and ImGui::NewFrame.
    void NewFrame();
    // After ImGui::Render: the whole window cleared to black (the letterbox
    // around the picture), ImGui's draw data, and the swap.
    void Present();
    // After ImGui::Render, instead of Present: the same frame drawn into an
    // offscreen framebuffer of the window's size and read back, RGBA (as
    // Soup::PPU's framebuffer), top row first -- the picture of a hidden
    // window, for a self-test to look at. Empty when the framebuffer cannot
    // be made.
    std::vector<uint32_t> Capture(int& width, int& height);

private:
    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_ = nullptr;
};

// The 256x224 game picture as a GL texture, nearest-neighbour unless
// SetLinear.
class PictureTexture {
public:
    void Create();
    void Destroy();
    void Upload(const uint32_t* rgba);
    void SetLinear(bool linear);
    ImTextureID Id() const { return static_cast<ImTextureID>(texture_); }

private:
    unsigned texture_ = 0;
};

// A small RGBA texture for the UI (sprites in notices), nearest-neighbour.
uint64_t MakeTexture(const uint32_t* rgba, int w, int h);
void DestroyTexture(uint64_t texture);

// Where the 256x224 picture goes in a viewport of `size` at `origin`.
// `aspect` 0 shows square pixels (the frame as the PPU made it, 8:7), 1 4:3
// (each pixel widened by 8/7, as a television did), 2 stretches to fill.
// `integerScale` rounds the scale down to a whole multiple when the picture
// fits at 1x or more.
void PictureRect(const ImVec2& origin, const ImVec2& size, int aspect, bool integerScale, ImVec2& topLeft,
                 ImVec2& bottomRight);

// The audio device, fed in lockstep with the game: each game frame renders
// exactly its share of samples from the APU's song provider and queues them.
// The stream's playback ratio is nudged by up to +/-1% to hold
// kTargetQueuedFrames queued, which absorbs the drift between the host's
// wall clock (which paces the game) and the device's own crystal without
// ever dropping or repeating samples -- 1% is far below audibility, and real
// drift is an order of magnitude smaller than that anyway.
class AudioOut {
public:
    // 4 frames ~= 66 ms of latency.
    static constexpr double kTargetQueuedFrames = 4.0;

    bool Open(); // false (logged): no device; frames still render, into nothing
    void Close();
    bool IsOpen() const { return stream_ != nullptr; }
    // One game frame's audio.
    void PumpFrame(Soup::APU& apu);
    void PumpFrame(Soup::Audio::ISongProvider& provider); // the editor's music preview
    void SetGain(float gain);
    // Everything queued for the device dropped: after frames run faster than
    // real time (a fast-forward), whose audio would otherwise play late.
    void Flush();
    double QueuedFrames() const { return queuedFramesEma_; } // smoothed
    float PlaybackRatio() const { return playbackRatio_; }

private:
    SDL_AudioStream* stream_ = nullptr;
    double sampleCarry_ = 0.0; // the fractional sample owed to the next frame
    double queuedFramesEma_ = kTargetQueuedFrames;
    float playbackRatio_ = 1.0f;
    std::vector<int16_t> frameBuffer_;
};

} // namespace Platform
