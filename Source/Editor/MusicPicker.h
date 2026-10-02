#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Core/ISongProvider.h"
#include "Packs/Pack.h"

class Snes_Spc;

// The editor's Music dropdowns (docs/EDITOR_PLAN.md §8, E4 step 5): one
// MusicChoice -- the original, one of the games' tracks (Packs/Music.h), or
// one of the pack's own .spc files, imported here -- with its trim, volume
// and (SMB1/SMBLL) hurry file, and a preview.
namespace Editor {

// The preview: one .spc playing by itself (the choice resolved, its trim
// skipped, at its volume), pumped to the audio device while the editor is
// not playing a level (Platform::AudioOut::PumpFrame).
class MusicPreview : public Soup::Audio::ISongProvider {
public:
    MusicPreview();
    ~MusicPreview() override;
    void Start(const Soup::Audio::ISongProvider::SongReplacement& music);
    void Stop();
    bool Playing() const { return core_ != nullptr; }
    // Which picker started it (its ImGui ID), to show which is previewing.
    uint32_t Source() const { return source_; }
    void SetSource(uint32_t source) { source_ = source; }

    void PlayMusic(uint8_t) override {}
    void PlaySoundEffect(uint8_t) override {}
    void StopAll() override { Stop(); }
    void RenderAudio(int16_t* out, size_t frameCount, int sampleRateHz) override;

private:
    std::unique_ptr<Snes_Spc> core_;
    float volume_ = 1.0f;
    uint32_t source_ = 0;
};

// What a picker needs from the editor.
struct MusicPickerHost {
    Packs::Pack* pack = nullptr;
    // The choice as the provider would play it (Packs::ResolveMusic, with
    // the editor's asset store and cache); nothing when it plays nothing.
    std::function<std::optional<Soup::Audio::ISongProvider::SongReplacement>(const Packs::MusicChoice&)> resolve;
    MusicPreview* preview = nullptr;
};

// The controls for `choice` (an ImGui ID scope is the caller's). `hurry`:
// offer the hurry file (SMB1/SMBLL). Importing adds the file to the pack.
// True when the choice or the pack's files changed.
bool DrawMusicPicker(Packs::MusicChoice& choice, MusicPickerHost& host, bool hurry);

// A file read as an .spc for the pack: false (with why) when it is not one.
bool ReadSpcFile(const std::string& path, std::vector<uint8_t>& bytes, std::string& why);

} // namespace Editor
