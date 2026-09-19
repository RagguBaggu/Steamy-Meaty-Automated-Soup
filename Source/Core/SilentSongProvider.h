#pragma once

#include "Core/ISongProvider.h"

namespace Soup::Audio {

// Default provider until a real backend (a black-box SPC700+DSP core) is
// wired up: accepts every call and produces silence. Lets ported code and
// the rest of libSoup's audio plumbing (APU comm ports, the platform
// layer's audio device) be built and exercised end-to-end before that
// backend exists.
class SilentSongProvider : public ISongProvider {
public:
    void PlayMusic(uint8_t id) override;
    void PlaySoundEffect(uint8_t id) override;
    void StopAll() override;
    void RenderAudio(int16_t* out, size_t frameCount, int sampleRateHz) override;
};

} // namespace Soup::Audio
