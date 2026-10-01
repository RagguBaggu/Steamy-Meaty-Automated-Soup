// MusicCheck: checks for E4, music replacement (docs/EDITOR_PLAN.md §8).
//
// The voice-ownership research: the sound engine every game shares
// (SMAS/SPC700/Engine.asm) keeps the voices its sound effects own at
// $1A, one bit a voice (4-7), set as an effect starts and cleared as it
// ends; the music's note-on (CODE_0607) keys no voice whose bit is set.
// So "the real engine's music muted" is: every voice not in $1A muted
// (Soup::Audio::SpcSongProvider::SetMusicMuted).
//
// This runs the engine as the games do -- the engine image, the main
// samples and SMB1's music bank uploaded, commands on its four ports --
// and renders SMB1's overworld music with a sound effect on each sound
// port in turn, three ways: the music muted by $1A (A), the sound effects
// muted by it instead (M), and nothing muted (C). With the mask right, the
// effect owns a voice in $1A while it plays and none before; A is silent
// until the effect and carries it while it plays; and A and M together are
// C -- the mask splits the mix in two, losing and doubling nothing. (The
// effect rendered with no song at all is not the reference: the song sets
// the chip's echo and main volume, which the effect is heard through too.)
// Run from the repo root (Assets/).
//
//   MusicCheck [--verbose]

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/SpcSongProvider.h"

namespace {

constexpr int kSamplesPerFrame = 532; // 32000 / 60.0988, near enough for a check
constexpr int kMusicFrame = 10;
constexpr int kEffectFrame = 120;
constexpr int kFrames = 260;
constexpr uint8_t kSmb1OverworldMusic = 0x02; // SMB1's kLevelMusicPerAreaClass[1]

struct Effect {
    const char* name;
    int port;      // $2140 + port
    uint8_t id;
};

struct Run {
    std::vector<int16_t> audio; // stereo
    std::vector<uint8_t> sfxVoices; // $1A, a frame at a time
};

using Muted = Soup::Audio::SpcSongProvider::Muted;

Run Render(const Assets::AssetStore& store, Muted muted, const Effect& effect) {
    Run run;
    auto spc = std::make_unique<Soup::Audio::SpcSongProvider>();
    const std::vector<uint8_t>& engine = *store.Find("SMAS_SPCEngine");
    spc->LoadEngine(engine.data(), engine.size(), 0x0500);
    const std::vector<uint8_t>& samples = *store.Find("SMAS_MainSamples");
    spc->UploadApuData(samples.data(), samples.size());
    const std::vector<uint8_t>& bank = *store.Find("SMB1_MusicBank");
    spc->UploadApuData(bank.data(), bank.size());
    spc->SetMuted(muted);
    std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
    for (int f = 0; f < kFrames; ++f) {
        if (f == kMusicFrame) spc->WritePort(2, kSmb1OverworldMusic);
        if (f == kEffectFrame) spc->WritePort(effect.port, effect.id);
        spc->RenderAudio(frame.data(), kSamplesPerFrame, 32000);
        run.audio.insert(run.audio.end(), frame.begin(), frame.end());
        run.sfxVoices.push_back(spc->PeekRam(Soup::Audio::SpcSongProvider::kSfxVoicesAddress));
    }
    return run;
}

double Rms(const std::vector<int16_t>& a, int fromFrame, int toFrame) {
    double sum = 0.0;
    const size_t from = static_cast<size_t>(fromFrame) * kSamplesPerFrame * 2, to = static_cast<size_t>(toFrame) * kSamplesPerFrame * 2;
    for (size_t i = from; i < to && i < a.size(); ++i) sum += static_cast<double>(a[i]) * a[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

// The RMS of (a + b - c): how far the two halves are from the whole.
double RmsSplit(const std::vector<int16_t>& a, const std::vector<int16_t>& b, const std::vector<int16_t>& c, int fromFrame, int toFrame) {
    double sum = 0.0;
    const size_t from = static_cast<size_t>(fromFrame) * kSamplesPerFrame * 2, to = static_cast<size_t>(toFrame) * kSamplesPerFrame * 2;
    for (size_t i = from; i < to && i < a.size() && i < b.size() && i < c.size(); ++i) {
        const double d = static_cast<double>(a[i]) + b[i] - c[i];
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

// An .spc standing in for an imported file, ripped the way they are: the
// engine with SMB1's bank playing `song`, a frame in, exported
// (SpcSongProvider::ExportSpc) -- it plays on by itself.
std::vector<uint8_t> MakeSpc(const Assets::AssetStore& store, uint8_t song) {
    Soup::Audio::SpcSongProvider spc;
    const std::vector<uint8_t>& engine = *store.Find("SMAS_SPCEngine");
    spc.LoadEngine(engine.data(), engine.size(), 0x0500);
    const std::vector<uint8_t>& samples = *store.Find("SMAS_MainSamples");
    spc.UploadApuData(samples.data(), samples.size());
    const std::vector<uint8_t>& bank = *store.Find("SMB1_MusicBank");
    spc.UploadApuData(bank.data(), bank.size());
    spc.WritePort(2, song);
    std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
    spc.RenderAudio(frame.data(), kSamplesPerFrame, 32000);
    return spc.ExportSpc();
}

// The test .spc played alone from its start, `frames` frames of it.
std::vector<int16_t> PlaySpcAlone(const std::vector<uint8_t>& file, int frames) {
    auto core = std::make_unique<Snes_Spc>();
    core->init();
    core->load_spc(file.data(), static_cast<long>(file.size()));
    core->clear_echo();
    std::vector<int16_t> out(static_cast<size_t>(frames) * kSamplesPerFrame * 2);
    for (int f = 0; f < frames; ++f) {
        // (In the provider's slices, as the replacement is played.)
        for (int s = 0; s < kSamplesPerFrame; s += Soup::Audio::SpcSongProvider::kMuteSliceSamples) {
            const int n = std::min(Soup::Audio::SpcSongProvider::kMuteSliceSamples, kSamplesPerFrame - s);
            core->play(n * 2, out.data() + (static_cast<size_t>(f) * kSamplesPerFrame + s) * 2);
        }
    }
    return out;
}

// A run of the engine with SMB1's bank: commands on the music port by frame,
// the coin at kEffectFrame, and the replacements (if any) set first.
struct ReplacedRun {
    std::vector<int16_t> audio;
    std::vector<uint8_t> replacing;     // ReplacingSong(), by frame
    std::vector<float> gain;            // ReplacementGain(), by frame
    std::vector<uint32_t> ports;        // the four ports as the game reads them, by frame
};

ReplacedRun RunReplaced(const Assets::AssetStore& store, Muted muted,
                        const std::map<uint8_t, Soup::Audio::SpcSongProvider::SongReplacement>& replacements,
                        const std::map<int, uint8_t>& musicCommands, int frames) {
    ReplacedRun run;
    auto spc = std::make_unique<Soup::Audio::SpcSongProvider>();
    const std::vector<uint8_t>& engine = *store.Find("SMAS_SPCEngine");
    spc->LoadEngine(engine.data(), engine.size(), 0x0500);
    const std::vector<uint8_t>& samples = *store.Find("SMAS_MainSamples");
    spc->UploadApuData(samples.data(), samples.size());
    const std::vector<uint8_t>& bank = *store.Find("SMB1_MusicBank");
    spc->UploadApuData(bank.data(), bank.size());
    spc->SetMuted(muted);
    spc->SetReplacements(replacements);
    std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
    for (int f = 0; f < frames; ++f) {
        if (const auto c = musicCommands.find(f); c != musicCommands.end()) spc->WritePort(2, c->second);
        if (f == kEffectFrame) spc->WritePort(3, 0x01); // the coin
        spc->RenderAudio(frame.data(), kSamplesPerFrame, 32000);
        run.audio.insert(run.audio.end(), frame.begin(), frame.end());
        run.replacing.push_back(spc->ReplacingSong());
        run.gain.push_back(spc->ReplacementGain());
        uint32_t ports = 0;
        for (int p = 0; p < 4; ++p) ports |= static_cast<uint32_t>(spc->ReadPort(p)) << (8 * p);
        run.ports.push_back(ports);
    }
    return run;
}

} // namespace

int main(int argc, char** argv) {
    const bool verbose = argc > 1 && std::strcmp(argv[1], "--verbose") == 0;
    Assets::AssetStore store("Assets");
    std::string error;
    if (!store.LoadAll(error)) {
        std::fprintf(stderr, "assets: %s (run from the repo root after importing the ROM)\n", error.c_str());
        return 1;
    }
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    const Effect effects[] = {
        {"SMB1's coin ($2143 = $01)", 3, 0x01},
        {"SMB1's jump ($2141 = $01)", 1, 0x01},
        {"SMB1's kicked shell ($2140 = $03)", 0, 0x03},
    };
    for (const Effect& effect : effects) {
        std::printf("\n-- %s --\n", effect.name);
        const Run a = Render(store, Muted::Music, effect);
        const Run m = Render(store, Muted::SoundEffects, effect);
        const Run c = Render(store, Muted::Nothing, effect);
        // The effect's voices while it plays (any bit of $1A seen after it starts).
        uint8_t owned = 0;
        int lastOwned = -1;
        for (int f = kEffectFrame; f < kFrames; ++f) {
            owned |= a.sfxVoices[static_cast<size_t>(f)];
            if (a.sfxVoices[static_cast<size_t>(f)] != 0) lastOwned = f;
        }
        uint8_t before = 0;
        for (int f = 0; f < kEffectFrame; ++f) before |= a.sfxVoices[static_cast<size_t>(f)];
        if (verbose) {
            std::printf("  $1A by frame from %d:", kEffectFrame - 2);
            for (int f = kEffectFrame - 2; f < kFrames && f < kEffectFrame + 60; ++f) std::printf(" %02X", a.sfxVoices[static_cast<size_t>(f)]);
            std::printf("\n");
        }
        char text[256];
        std::snprintf(text, sizeof text, "the effect owns voice(s) $%02X in $1A while it plays (until frame %d), none before ($%02X)",
                      owned, lastOwned, before);
        check(owned != 0 && (owned & 0x0F) == 0 && before == 0 && lastOwned > kEffectFrame && lastOwned < kFrames - 1, text);
        const double musicC = Rms(c.audio, kMusicFrame + 20, kEffectFrame), musicA = Rms(a.audio, kMusicFrame + 20, kEffectFrame);
        std::snprintf(text, sizeof text, "muted, the music is silent before the effect (RMS %.1f; unmuted %.1f)", musicA, musicC);
        check(musicC > 100.0 && musicA < 1.0, text);
        const int to = lastOwned + 1;
        const double effectA = Rms(a.audio, kEffectFrame, to);
        std::snprintf(text, sizeof text, "muted, the effect still plays (RMS %.1f while it owns its voice)", effectA);
        check(effectA > 50.0, text);
        const double split = RmsSplit(a.audio, m.audio, c.audio, 0, kFrames), whole = Rms(c.audio, 0, kFrames);
        std::snprintf(text, sizeof text, "music muted + effects muted = the whole mix (RMS of the difference %.2f, of the mix %.1f)", split, whole);
        check(split < 0.01 * whole, text);
    }
    // E4 step 2: a replaced song. SMB1's overworld music ($02) replaced by an
    // .spc ripped from the engine playing another song ($01).
    {
        std::printf("\n-- a replaced song (SMB1's overworld music by an .spc of its song $01) --\n");
        constexpr int kStopFrame = 200, kRunFrames = 260;
        auto file = std::make_shared<const std::vector<uint8_t>>(MakeSpc(store, 0x01));
        const std::vector<int16_t> alone = PlaySpcAlone(*file, kRunFrames);
        const double aloneRms = Rms(alone, 20, kRunFrames);
        char text[256];
        std::snprintf(text, sizeof text, "the .spc ripped from the engine plays by itself (RMS %.1f)", aloneRms);
        check(aloneRms > 100.0, text);
        Soup::Audio::SpcSongProvider::SongReplacement replacement;
        replacement.spc = file;
        const std::map<uint8_t, Soup::Audio::SpcSongProvider::SongReplacement> replaced{{kSmb1OverworldMusic, replacement}};
        const std::map<int, uint8_t> commands{{kMusicFrame, kSmb1OverworldMusic}, {kStopFrame, 0x03}};
        const ReplacedRun o = RunReplaced(store, Muted::Nothing, replaced, commands, kRunFrames);
        const ReplacedRun effects = RunReplaced(store, Muted::Music, {}, commands, kRunFrames);
        const ReplacedRun plain = RunReplaced(store, Muted::Nothing, {}, commands, kRunFrames);
        bool during = true, after = true;
        for (int f = kMusicFrame; f < kStopFrame; ++f) during = during && o.replacing[static_cast<size_t>(f)] == kSmb1OverworldMusic;
        for (int f = kStopFrame; f < kRunFrames; ++f) after = after && o.replacing[static_cast<size_t>(f)] == 0;
        check(during && after && o.replacing[kMusicFrame - 1] == 0,
              "the replacement plays from the song's command until another song's ($03)");
        // While it plays: the engine's sound effects alone plus the .spc alone, from the same moment.
        std::vector<int16_t> expected(o.audio.size(), 0);
        for (size_t i = 0; i < expected.size(); ++i) expected[i] = effects.audio[i];
        const size_t start = static_cast<size_t>(kMusicFrame) * kSamplesPerFrame * 2;
        double maxGain = 0.0, minGain = 10.0;
        for (int f = kMusicFrame; f < kStopFrame; ++f) {
            maxGain = std::max<double>(maxGain, o.gain[static_cast<size_t>(f)]);
            minGain = std::min<double>(minGain, o.gain[static_cast<size_t>(f)]);
        }
        std::vector<int16_t> spcPart(o.audio.size(), 0);
        for (size_t i = start; i < spcPart.size() && i - start < alone.size(); ++i) spcPart[i] = alone[i - start];
        const double split = RmsSplit(effects.audio, spcPart, o.audio, kMusicFrame, kStopFrame), whole = Rms(o.audio, kMusicFrame, kStopFrame);
        std::snprintf(text, sizeof text,
                      "while it plays, the mix is the engine's sound effects plus the .spc (RMS of the difference %.2f, of the mix %.1f; "
                      "gain %.3f-%.3f)",
                      split, whole, minGain, maxGain);
        check(split < 0.01 * whole && minGain == 1.0 && maxGain == 1.0, text);
        const double tail = RmsSplit(o.audio, std::vector<int16_t>(o.audio.size(), 0), plain.audio, kStopFrame + 40, kRunFrames);
        std::snprintf(text, sizeof text, "after it stops, the engine's own music again (RMS of the difference from an unreplaced run %.2f, of it %.1f)",
                      tail, Rms(plain.audio, kStopFrame + 40, kRunFrames));
        check(tail < 0.01 * Rms(plain.audio, kStopFrame + 40, kRunFrames), text);
        check(o.ports == plain.ports, "the game reads the same port values every frame, replaced or not (the game cannot tell)");

        // The engine's own volume commands carry over, and $F0 stops it.
        const std::map<int, uint8_t> duck{{kMusicFrame, kSmb1OverworldMusic}, {60, 0xF1}, {100, 0xF2}, {140, 0xF0}};
        const ReplacedRun d = RunReplaced(store, Muted::Nothing, replaced, duck, 160);
        std::snprintf(text, sizeof text, "$F1 ducks it with the engine's music (gain %.3f), $F2 puts it back (%.3f), $F0 stops it (song %u)",
                      d.gain[80], d.gain[120], d.replacing[150]);
        check(d.gain[80] > 0.2f && d.gain[80] < 0.9f && d.gain[120] == 1.0f && d.replacing[150] == 0, text);
    }
    std::printf("\nMUSICCHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
