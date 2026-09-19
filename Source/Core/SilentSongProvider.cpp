#include "Core/SilentSongProvider.h"

#include <cstring>

namespace Soup::Audio {

void SilentSongProvider::PlayMusic(uint8_t) {}

void SilentSongProvider::PlaySoundEffect(uint8_t) {}

void SilentSongProvider::StopAll() {}

void SilentSongProvider::RenderAudio(int16_t* out, size_t frameCount, int) {
    std::memset(out, 0, frameCount * 2 * sizeof(int16_t));
}

} // namespace Soup::Audio
