#include "Platform/Host.h"

#include <SDL3/SDL_opengl.h>

#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>

#include "Core/APU.h"
#include "Core/PPU.h"

namespace Platform {

namespace {

constexpr double kAudioSamplesPerFrame = kAudioSampleRateHz / kSnesFrameHz;

} // namespace

bool HostWindow::Open(const char* title, int width, int height, bool hidden) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    window_ = SDL_CreateWindow(title, width, height,
                               SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                   (hidden ? SDL_WINDOW_HIDDEN : 0));
    if (!window_) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    gl_ = SDL_GL_CreateContext(window_);
    SDL_GL_MakeCurrent(window_, gl_);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplSDL3_InitForOpenGL(window_, gl_);
    ImGui_ImplOpenGL3_Init("#version 330");
    return true;
}

void HostWindow::Close() {
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    if (gl_) SDL_GL_DestroyContext(gl_);
    if (window_) SDL_DestroyWindow(window_);
    gl_ = nullptr;
    window_ = nullptr;
    SDL_Quit();
}

void HostWindow::NewFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void HostWindow::Present() {
    int drawableW = 0, drawableH = 0;
    SDL_GetWindowSizeInPixels(window_, &drawableW, &drawableH);
    glViewport(0, 0, drawableW, drawableH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f); // letterbox around the picture
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window_);
}

std::vector<uint32_t> HostWindow::Capture(int& width, int& height) {
    // GL 3.0's framebuffer objects, through SDL (SDL_opengl.h has GL 1.1).
    auto genFramebuffers = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC>(SDL_GL_GetProcAddress("glGenFramebuffers"));
    auto bindFramebuffer = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(SDL_GL_GetProcAddress("glBindFramebuffer"));
    auto framebufferTexture2D = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC>(SDL_GL_GetProcAddress("glFramebufferTexture2D"));
    auto checkStatus = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(SDL_GL_GetProcAddress("glCheckFramebufferStatus"));
    auto deleteFramebuffers = reinterpret_cast<PFNGLDELETEFRAMEBUFFERSPROC>(SDL_GL_GetProcAddress("glDeleteFramebuffers"));
    width = height = 0;
    if (!genFramebuffers || !bindFramebuffer || !framebufferTexture2D || !checkStatus || !deleteFramebuffers) return {};
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    GLuint texture = 0, framebuffer = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    genFramebuffers(1, &framebuffer);
    bindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    std::vector<uint32_t> pixels;
    if (checkStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        glViewport(0, 0, w, h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        std::vector<uint32_t> rows(static_cast<size_t>(w) * static_cast<size_t>(h));
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
        pixels.resize(rows.size());
        for (int y = 0; y < h; ++y) { // GL's first row is the bottom
            std::copy_n(rows.begin() + static_cast<ptrdiff_t>(h - 1 - y) * w, w, pixels.begin() + static_cast<ptrdiff_t>(y) * w);
        }
        width = w;
        height = h;
    }
    bindFramebuffer(GL_FRAMEBUFFER, 0);
    deleteFramebuffers(1, &framebuffer);
    glDeleteTextures(1, &texture);
    return pixels;
}

void PictureTexture::Create() {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    texture_ = texture;
    SetLinear(false);
}

void PictureTexture::Destroy() {
    GLuint texture = texture_;
    if (texture != 0) glDeleteTextures(1, &texture);
    texture_ = 0;
}

void PictureTexture::Upload(const uint32_t* rgba) {
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, rgba);
}

void PictureTexture::SetLinear(bool linear) {
    glBindTexture(GL_TEXTURE_2D, texture_);
    const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

uint64_t MakeTexture(const uint32_t* rgba, int w, int h) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return texture;
}

void DestroyTexture(uint64_t texture) {
    GLuint name = static_cast<GLuint>(texture);
    if (name != 0) glDeleteTextures(1, &name);
}

void PictureRect(const ImVec2& origin, const ImVec2& size, int aspect, bool integerScale, ImVec2& topLeft,
                 ImVec2& bottomRight) {
    const float pixelAspect = aspect == 1 ? 8.0f / 7.0f : 1.0f;
    float drawW = size.x;
    float drawH = size.y;
    if (aspect != 2) {
        const float frameW = Soup::PPU::kScreenWidth * pixelAspect;
        const float frameH = static_cast<float>(Soup::PPU::kScreenHeight);
        const float fitScale = std::min(size.x / frameW, size.y / frameH);
        const float scale = (integerScale && fitScale >= 1.0f) ? std::floor(fitScale) : fitScale;
        drawW = frameW * scale;
        drawH = frameH * scale;
    }
    topLeft = ImVec2(origin.x + (size.x - drawW) * 0.5f, origin.y + (size.y - drawH) * 0.5f);
    bottomRight = ImVec2(topLeft.x + drawW, topLeft.y + drawH);
}

bool AudioOut::Open() {
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq = kAudioSampleRateHz;
    // No callback: PumpFrame pushes each game frame's audio itself, so the
    // emulated APU advances in lockstep with the emulated CPU rather than on
    // the audio thread's own schedule.
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) {
        SDL_Log("SDL_OpenAudioDeviceStream failed: %s", SDL_GetError());
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void AudioOut::Close() {
    if (stream_) SDL_DestroyAudioStream(stream_); // also closes the device it opened
    stream_ = nullptr;
}

void AudioOut::PumpFrame(Soup::APU& apu) {
    PumpFrame(apu.SongProvider());
}

void AudioOut::PumpFrame(Soup::Audio::ISongProvider& provider) {
    sampleCarry_ += kAudioSamplesPerFrame;
    const int sampleCount = static_cast<int>(sampleCarry_);
    sampleCarry_ -= sampleCount;
    frameBuffer_.resize(static_cast<size_t>(sampleCount) * 2);
    provider.RenderAudio(frameBuffer_.data(), static_cast<size_t>(sampleCount), kAudioSampleRateHz);
    if (!stream_) {
        return;
    }
    SDL_PutAudioStreamData(stream_, frameBuffer_.data(), sampleCount * static_cast<int>(2 * sizeof(int16_t)));
    // The queue-depth servo. The raw reading jumps by a whole device chunk
    // each time the device pulls, so it's smoothed before feeding the ratio.
    const double queuedFrames = SDL_GetAudioStreamQueued(stream_) / (2.0 * sizeof(int16_t)) / kAudioSamplesPerFrame;
    queuedFramesEma_ = queuedFramesEma_ * 0.9 + queuedFrames * 0.1;
    double ratio = 1.0 + 0.02 * (queuedFramesEma_ - kTargetQueuedFrames) / kTargetQueuedFrames;
    ratio = std::clamp(ratio, 0.99, 1.01);
    playbackRatio_ = static_cast<float>(ratio);
    SDL_SetAudioStreamFrequencyRatio(stream_, playbackRatio_);
}

void AudioOut::Flush() {
    if (stream_) SDL_ClearAudioStream(stream_);
    queuedFramesEma_ = kTargetQueuedFrames;
    playbackRatio_ = 1.0f;
    if (stream_) SDL_SetAudioStreamFrequencyRatio(stream_, playbackRatio_);
}

void AudioOut::SetGain(float gain) {
    if (stream_) SDL_SetAudioStreamGain(stream_, gain);
}

} // namespace Platform
