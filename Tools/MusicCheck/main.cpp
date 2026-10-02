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
// samples and SMB1's music bank uploaded (Packs::LoadSoundEngine, behind the
// shell's port pattern: without it the engine never takes an upload, and
// plays the shell's own two songs), commands on its four ports --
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
//   MusicCheck --spc FILE...   (also: each imported .spc's hurry, and E4's
//                               done-when -- every sound effect over it --
//                               on SMW Central files the repo cannot carry)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <memory>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/SpcSongProvider.h"
#include "Packs/Music.h"
#include "Packs/Pack.h"
#include "Packs/Runtime.h"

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
    Packs::LoadSoundEngine(*spc, store, "SMB1_MusicBank");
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

// Packs::TrackSpc, each track made once.
std::optional<std::vector<uint8_t>> TrackSpcCached(const Assets::AssetStore& store, const Packs::Track& track) {
    static std::map<std::string, std::optional<std::vector<uint8_t>>> made;
    const std::string key = std::string(track.bank) + "/" + std::to_string(track.song);
    if (!made.count(key)) made[key] = Packs::TrackSpc(store, track);
    return made[key];
}

// An .spc standing in for an imported file, ripped the way they are: SMB1's
// song `song` (Packs::TrackSpc) -- it plays on by itself.
std::vector<uint8_t> MakeSpc(const Assets::AssetStore& store, uint8_t song) {
    return *TrackSpcCached(store, *Packs::FindTrack("SMB1_MusicBank", song));
}

// The test .spc played alone from its start, `frames` frames of it -- in
// the provider's slices, as the replacement is played: 1 ms slices counted
// from each frame's start, the first frame entered `startInFrame` samples in.
std::vector<int16_t> PlaySpcAlone(const std::vector<uint8_t>& file, int frames, int startInFrame = 0) {
    auto core = std::make_unique<Snes_Spc>();
    core->init();
    core->load_spc(file.data(), static_cast<long>(file.size()));
    core->clear_echo();
    std::vector<int16_t> out(static_cast<size_t>(frames) * kSamplesPerFrame * 2);
    size_t written = 0;
    for (int f = 0; f < frames; ++f) {
        for (int s = f == 0 ? startInFrame : 0; s < kSamplesPerFrame; s += Soup::Audio::SpcSongProvider::kMuteSliceSamples) {
            const int n = std::min(Soup::Audio::SpcSongProvider::kMuteSliceSamples, kSamplesPerFrame - s);
            if ((written + static_cast<size_t>(n)) * 2 > out.size()) return out;
            core->play(n * 2, out.data() + written * 2);
            written += static_cast<size_t>(n);
        }
    }
    return out;
}

// An .spc played alone, as the provider plays a replacement whose driver
// hurries itself: hurried ($FF on port 0) at the start of frame `hurryFrame`,
// and with `muteAt` set, the voices that byte names muted before each slice.
std::vector<int16_t> PlaySpcHurried(const std::vector<uint8_t>& file, int frames, int hurryFrame, int muteAt) {
    auto core = std::make_unique<Snes_Spc>();
    core->init();
    core->load_spc(file.data(), static_cast<long>(file.size()));
    core->clear_echo();
    std::vector<int16_t> out(static_cast<size_t>(frames) * kSamplesPerFrame * 2);
    for (int f = 0; f < frames; ++f) {
        if (f == hurryFrame) core->write_port(0, 0, 0xFF);
        for (int s = 0; s < kSamplesPerFrame; s += Soup::Audio::SpcSongProvider::kMuteSliceSamples) {
            const int n = std::min(Soup::Audio::SpcSongProvider::kMuteSliceSamples, kSamplesPerFrame - s);
            core->mute_voices(muteAt >= 0 ? core->smp_ram()[muteAt] : 0);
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
    std::vector<uint8_t> hurry;         // ReplacementInHurry(), by frame
    std::vector<uint8_t> sfxVoices;     // $1A, by frame
};

ReplacedRun RunReplaced(const Assets::AssetStore& store, Muted muted,
                        const std::map<uint8_t, Soup::Audio::SpcSongProvider::SongReplacement>& replacements,
                        const std::map<int, uint8_t>& musicCommands, int frames, const std::map<int, uint8_t>& port0 = {},
                        bool coin = true) {
    ReplacedRun run;
    auto spc = std::make_unique<Soup::Audio::SpcSongProvider>();
    Packs::LoadSoundEngine(*spc, store, "SMB1_MusicBank");
    spc->SetMuted(muted);
    spc->SetReplacements(replacements);
    std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
    for (int f = 0; f < frames; ++f) {
        if (const auto c = musicCommands.find(f); c != musicCommands.end()) spc->WritePort(2, c->second);
        if (f == kEffectFrame && coin) spc->WritePort(3, 0x01); // the coin
        if (const auto c = port0.find(f); c != port0.end()) spc->WritePort(0, c->second);
        spc->RenderAudio(frame.data(), kSamplesPerFrame, 32000);
        run.audio.insert(run.audio.end(), frame.begin(), frame.end());
        run.replacing.push_back(spc->ReplacingSong());
        run.gain.push_back(spc->ReplacementGain());
        uint32_t ports = 0;
        for (int p = 0; p < 4; ++p) ports |= static_cast<uint32_t>(spc->ReadPort(p)) << (8 * p);
        run.ports.push_back(ports);
        run.hurry.push_back(spc->ReplacementInHurry() ? 1 : 0);
        run.sfxVoices.push_back(spc->PeekRam(Soup::Audio::SpcSongProvider::kSfxVoicesAddress));
    }
    return run;
}

// E4's done-when, one sound effect: the engine with SMB1's bank, its
// overworld song sent at kMusicFrame (the song sets the echo and main volume
// the effect is heard through) and the effect `id` on `port` at
// kDoneEffectFrame, `muted` and `replacements` as given.
constexpr int kDoneEffectFrame = 30, kDoneFrames = 180;
struct EffectRun {
    std::vector<int16_t> audio;
    uint8_t owned = 0; // every $1A voice bit the effect took
};
EffectRun RunEffect(const Assets::AssetStore& store, Muted muted,
                    const std::map<uint8_t, Soup::Audio::SpcSongProvider::SongReplacement>& replacements, int port, uint8_t id) {
    EffectRun run;
    auto spc = std::make_unique<Soup::Audio::SpcSongProvider>();
    Packs::LoadSoundEngine(*spc, store, "SMB1_MusicBank");
    spc->SetMuted(muted);
    spc->SetReplacements(replacements);
    std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
    for (int f = 0; f < kDoneFrames; ++f) {
        if (f == kMusicFrame) spc->WritePort(2, kSmb1OverworldMusic);
        if (f == kDoneEffectFrame) spc->WritePort(port, id);
        spc->RenderAudio(frame.data(), kSamplesPerFrame, 32000);
        run.audio.insert(run.audio.end(), frame.begin(), frame.end());
        if (f >= kDoneEffectFrame) run.owned |= spc->PeekRam(Soup::Audio::SpcSongProvider::kSfxVoicesAddress);
    }
    return run;
}

// The RMS of (o - e - x shifted to start at sample `at`), over [from, to) frames.
double RmsWithAt(const std::vector<int16_t>& o, const std::vector<int16_t>& e, const std::vector<int16_t>& x, size_t at, int fromFrame,
                 int toFrame) {
    double sum = 0.0;
    const size_t from = static_cast<size_t>(fromFrame) * kSamplesPerFrame * 2, to = static_cast<size_t>(toFrame) * kSamplesPerFrame * 2;
    for (size_t i = from; i < to && i < o.size(); ++i) {
        const double xs = i >= at && i - at < x.size() ? x[i - at] : 0.0;
        const double d = static_cast<double>(o[i]) - e[i] - xs;
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(to - from));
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
    if (argc > 3 && std::strcmp(argv[1], "--make-pack") == 0) {
        // --make-pack DIR AREA [FILE.spc]: a pack giving SMB1's area AREA (its
        // area byte, hex) that file as its music -- or, with none, the same
        // pack with no music: the pair E4's done-when plays A/B
        // (Smb1PlayerProbe --music-report --state-digest).
        Packs::Pack pack;
        pack.id = pack.name = "musiccheck";
        if (argc > 4) {
            std::FILE* in = std::fopen(argv[4], "rb");
            if (!in) return 1;
            Packs::MusicFile file;
            file.name = "imported.spc";
            file.spc.resize(0x10200);
            file.spc.resize(std::fread(file.spc.data(), 1, file.spc.size(), in));
            std::fclose(in);
            pack.musicFiles.push_back(std::move(file));
            Packs::MusicChoice choice;
            choice.kind = Packs::MusicChoice::Kind::File;
            choice.file = "imported.spc";
            pack.areaMusic.push_back({Packs::Game::Smb1, static_cast<uint32_t>(std::strtoul(argv[3], nullptr, 16)), choice});
        }
        std::string error;
        const bool saved = Packs::Save(pack, argv[2], error);
        std::printf("%s %s\n", saved ? "wrote" : "not written:", saved ? argv[2] : error.c_str());
        return saved ? 0 : 1;
    }
    if (argc > 2 && std::strcmp(argv[1], "--spc") == 0) {
        // Each imported file replacing SMB1's overworld music, its hurry,
        // and every sound effect over it. (MUSICCHECK_VERBOSE: the effects
        // silent by themselves listed.)
        const bool verboseSpc = std::getenv("MUSICCHECK_VERBOSE") != nullptr;
        for (int i = 2; i < argc; ++i) {
            std::printf("\n-- %s --\n", argv[i]);
            std::FILE* in = std::fopen(argv[i], "rb");
            if (!in) {
                check(false, "the file opens");
                continue;
            }
            auto file = std::make_shared<std::vector<uint8_t>>(0x10200);
            file->resize(std::fread(file->data(), 1, file->size(), in));
            std::fclose(in);
            constexpr int kHurryFrame = 300, kRun = 600;
            Soup::Audio::SpcSongProvider::SongReplacement replacement;
            replacement.spc = file;
            Soup::Audio::SpcSongProvider rep;
            Packs::LoadSoundEngine(rep, store, "SMB1_MusicBank");
            rep.SetReplacements({{kSmb1OverworldMusic, replacement}});
            const std::map<int, uint8_t> commands{{kMusicFrame, kSmb1OverworldMusic}};
            const std::map<int, uint8_t> hurryCommand{{kHurryFrame, 0xFF}};
            const ReplacedRun effects = RunReplaced(store, Muted::Music, {}, commands, kRun, hurryCommand, false);
            std::vector<int16_t> fr(static_cast<size_t>(kSamplesPerFrame) * 2), audio;
            uint8_t increase = 0;
            bool smw = false;
            int warnFrom = -1, warnTo = -1;
            for (int f = 0; f < kRun; ++f) {
                if (f == kMusicFrame) rep.WritePort(2, kSmb1OverworldMusic);
                if (f == kHurryFrame) rep.WritePort(0, 0xFF);
                rep.RenderAudio(fr.data(), kSamplesPerFrame, 32000);
                audio.insert(audio.end(), fr.begin(), fr.end());
                smw = smw || rep.ReplacementDriver() == Soup::Audio::SpcSongProvider::Driver::Smw;
                if (f > kHurryFrame) {
                    increase = rep.PeekReplacementRam(Soup::Audio::SpcSongProvider::kSmwTempoIncreaseAddress);
                    if (rep.PeekReplacementRam(Soup::Audio::SpcSongProvider::kSmwSfxVoicesAddress) != 0) {
                        if (warnFrom < 0) warnFrom = f;
                        warnTo = f;
                    }
                }
            }
            char text[256];
            std::snprintf(text, sizeof text, "its driver is SMW's family (%s), and hurried it raises its tempo ($0387 = $%02X)", smw ? "yes" : "NO", increase);
            check(smw && increase == 0x0A, text);
            // The replacement's part (the mix less the engine's) against the
            // file alone, hurried at the same moment: its warning muted, and not.
            std::vector<int16_t> part(audio.size());
            for (size_t k = 0; k < audio.size(); ++k) part[k] = static_cast<int16_t>(std::clamp(audio[k] - effects.audio[k], -32768, 32767));
            std::vector<int16_t> muted(audio.size(), 0), unmuted(audio.size(), 0);
            const std::vector<int16_t> m = PlaySpcHurried(*file, kRun - kMusicFrame, kHurryFrame - kMusicFrame,
                                                          Soup::Audio::SpcSongProvider::kSmwSfxVoicesAddress);
            const std::vector<int16_t> u = PlaySpcHurried(*file, kRun - kMusicFrame, kHurryFrame - kMusicFrame, -1);
            const size_t start = static_cast<size_t>(kMusicFrame) * kSamplesPerFrame * 2;
            std::copy(m.begin(), m.end(), muted.begin() + static_cast<ptrdiff_t>(start));
            std::copy(u.begin(), u.end(), unmuted.begin() + static_cast<ptrdiff_t>(start));
            const std::vector<int16_t> none(audio.size(), 0);
            const double toMuted = RmsSplit(part, none, muted, kMusicFrame, kRun), toUnmuted = RmsSplit(part, none, unmuted, warnFrom, warnTo),
                         whole = Rms(part, kMusicFrame, kRun);
            std::snprintf(text, sizeof text,
                          "it plays as itself, hurried, its own warning (frames %d-%d) muted (difference %.2f, part %.1f; from it unmuted %.1f)", warnFrom,
                          warnTo, toMuted, whole, toUnmuted);
            check(warnFrom > kHurryFrame && whole > 100.0 && toMuted < 0.01 * whole && toUnmuted > 0.2 * whole, text);

            // E4's done-when: every sound effect still plays over it. Each ID
            // on each sound port that takes a voice ($1A) is an effect (past
            // a port's table too: the engine plays whatever it reads there).
            // With the file replacing the overworld music, the mix less the
            // file alone must be exactly the engine's effect with its music
            // muted (the samples where the mix clips set aside) -- heard as
            // the engine plays it, silent ones silent.
            const std::map<uint8_t, Soup::Audio::SpcSongProvider::SongReplacement> replaced{{kSmb1OverworldMusic, replacement}};
            std::vector<int16_t> alone(static_cast<size_t>(kDoneFrames) * kSamplesPerFrame * 2, 0);
            {
                const std::vector<int16_t> a = PlaySpcAlone(*file, kDoneFrames - kMusicFrame);
                std::copy(a.begin(), a.end(), alone.begin() + static_cast<ptrdiff_t>(static_cast<size_t>(kMusicFrame) * kSamplesPerFrame * 2));
            }
            const size_t from = static_cast<size_t>(kDoneEffectFrame) * kSamplesPerFrame * 2;
            int effectsFound = 0, exact = 0, heard = 0, clippedSamples = 0;
            double worst = 0.0;
            std::string failed;
            for (const int port : {0, 1, 3}) {
                for (int id = 0x01; id < 0x7F; ++id) {
                    const EffectRun e = RunEffect(store, Muted::Music, {}, port, static_cast<uint8_t>(id));
                    if (e.owned == 0) continue;
                    ++effectsFound;
                    const EffectRun o = RunEffect(store, Muted::Nothing, replaced, port, static_cast<uint8_t>(id));
                    double diff = 0.0, energy = 0.0;
                    long n = 0;
                    for (size_t k = from; k < o.audio.size(); ++k) {
                        const int sum = alone[k] + e.audio[k];
                        if (sum >= 32767 || sum <= -32768) {
                            ++clippedSamples;
                            continue;
                        }
                        const double d = static_cast<double>(o.audio[k]) - alone[k] - e.audio[k];
                        diff += d * d;
                        energy += static_cast<double>(e.audio[k]) * e.audio[k];
                        ++n;
                    }
                    const double diffRms = n ? std::sqrt(diff / n) : 0.0, effectRms = n ? std::sqrt(energy / n) : 0.0;
                    if (effectRms >= 1.0) {
                        ++heard;
                        worst = std::max(worst, diffRms / effectRms);
                    } else if (verboseSpc) {
                        std::printf("  silent by itself: $%X:%02X (owns $%02X)\n", port, id, e.owned);
                    }
                    if (o.owned == e.owned && diffRms < std::max(0.01 * effectRms, 0.5)) {
                        ++exact;
                    } else {
                        char one[48];
                        std::snprintf(one, sizeof one, " $%X:%02X", port, id);
                        failed += one;
                    }
                }
            }
            std::snprintf(text, sizeof text,
                          "every sound effect plays over it as the engine plays it: %d of %d (%d heard, the rest silent by themselves too; "
                          "worst difference %.2f%% of an effect; %d clipped samples set aside)%s%s",
                          exact, effectsFound, heard, 100.0 * worst, clippedSamples, failed.empty() ? "" : "; differ:", failed.c_str());
            check(heard > 100 && exact == effectsFound, text);
        }
        std::printf("\nMUSICCHECK --spc: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
        return failures ? 1 : 0;
    }
    {
        // The bank loaded: SMB1's song $03 (Underwater) -- the shell's own
        // bank has only $01 and $02.
        Soup::Audio::SpcSongProvider spc;
        Packs::LoadSoundEngine(spc, store, "SMB1_MusicBank");
        spc.WritePort(2, 0x03);
        std::vector<int16_t> frame(static_cast<size_t>(kSamplesPerFrame) * 2);
        for (int f = 0; f < 30; ++f) spc.RenderAudio(frame.data(), kSamplesPerFrame, 32000);
        check(spc.PeekRam(0xD4) == 0x03 && spc.PeekRam(Soup::Audio::SpcSongProvider::kSongPlayingAddress) != 0,
              "SMB1's music bank is loaded: its song $03 (Underwater) plays");
    }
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
        // Around the effect, from just before it to just after it ends: where
        // the voices change hands. (Later in the song the whole mix clips --
        // the DSP clamps its sums -- where neither half does, so they cannot
        // add up there.)
        const int from = kEffectFrame - 10, until = std::min(kFrames, lastOwned + 30);
        const double split = RmsSplit(a.audio, m.audio, c.audio, from, until), whole = Rms(c.audio, from, until);
        std::snprintf(text, sizeof text, "music muted + effects muted = the whole mix (RMS of the difference %.2f, of the mix %.1f)", split, whole);
        check(split < 0.01 * whole, text);
    }
    // E4 step 2: a replaced song. SMB1's overworld music ($02) replaced by an
    // .spc ripped from the engine playing another song ($01, the bonus room).
    {
        std::printf("\n-- a replaced song (SMB1's overworld music by an .spc of its bonus room) --\n");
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
    // E4 step 3: every game's tracks (Packs::Tracks), each ripped as an .spc
    // that plays by itself, and one of another game's replacing SMB1's.
    {
        std::printf("\n-- the catalogue (%zu tracks) --\n", Packs::Tracks().size());
        int silent = 0, unmade = 0;
        for (const Packs::Track& track : Packs::Tracks()) {
            const std::optional<std::vector<uint8_t>> file = TrackSpcCached(store, track);
            if (!file) {
                std::printf("  %s: not made\n", track.Label().c_str());
                ++unmade;
                continue;
            }
            // Its first ten seconds, a second at a time (some open quietly).
            const std::vector<int16_t> heard = PlaySpcAlone(*file, 600);
            double rms = 0.0;
            for (int w = 0; w < 600; w += 60) rms = std::max(rms, Rms(heard, w, w + 60));
            if (rms < 10.0) {
                std::printf("  %s: silent (RMS %.1f)\n", track.Label().c_str(), rms);
                ++silent;
            } else if (verbose) {
                std::printf("  %s: RMS %.1f\n", track.Label().c_str(), rms);
            }
        }
        char text[200];
        std::snprintf(text, sizeof text, "every track is ripped as an .spc that plays by itself (%d not made, %d silent in its first ten seconds, of %zu)", unmade, silent,
                      Packs::Tracks().size());
        check(unmade == 0 && silent == 0, text);
        // A report, not a check: each rip against the engine that made it,
        // carried on, the same slices on both. A right rip still differs --
        // an .spc keeps no timer phase (the rip runs a few samples off), no
        // voice's live state and no echo history, and songs that roll the
        // engine's random numbers ($18/$19, stepped in its idle loop) roll
        // them differently at another phase -- so this measures, it does
        // not judge. Under 5% typical (loudness, a half second at a time, at
        // the best alignment, which must hold: no drift) is "the same song".
        // Diagnostics: MUSICCHECK_RIP_DIAG="SMB1 - Overworld" (each half
        // second), MUSICCHECK_RIP_DIVERGE=<track> (where the two engines'
        // RAM parts), MUSICCHECK_RIP_SECONDS / MUSICCHECK_RIP_FROM (samples).
        {
            int off = 0;
            double worst = 0.0;
            std::string offList;
            for (const Packs::Track& track : Packs::Tracks()) {
                Soup::Audio::SpcSongProvider native;
                if (!Packs::LoadSoundEngine(native, store, track.bank)) continue;
                native.WritePort(1, 0x00);
                native.WritePort(2, track.song);
                std::vector<int16_t> slice(static_cast<size_t>(Soup::Audio::SpcSongProvider::kMuteSliceSamples) * 2);
                std::optional<std::vector<uint8_t>> rip;
                for (int i = 0; i < 200 && !rip; ++i) {
                    if (native.PeekRam(0xD4) == track.song && native.PeekRam(Soup::Audio::SpcSongProvider::kSongPlayingAddress) != 0) {
                        rip = native.ExportSpc();
                    } else {
                        native.RenderAudio(slice.data(), Soup::Audio::SpcSongProvider::kMuteSliceSamples, 32000);
                    }
                }
                if (!rip) continue;
                auto core = std::make_unique<Snes_Spc>();
                core->init();
                core->load_spc(rip->data(), static_cast<long>(rip->size()));
                core->clear_echo();
                const int seconds = std::getenv("MUSICCHECK_RIP_SECONDS") ? std::atoi(std::getenv("MUSICCHECK_RIP_SECONDS")) : 5;
                const int kSlices = 32000 * seconds / Soup::Audio::SpcSongProvider::kMuteSliceSamples;
                std::vector<int16_t> a, b, chunkA(slice.size()), chunkB(slice.size());
                const char* diverge = std::getenv("MUSICCHECK_RIP_DIVERGE");
                const bool watch = diverge && track.Label() == diverge;
                bool parted = false;
                for (int s = 0; s < kSlices; ++s) {
                    native.RenderAudio(chunkA.data(), Soup::Audio::SpcSongProvider::kMuteSliceSamples, 32000);
                    core->play(static_cast<int>(chunkB.size()), chunkB.data());
                    if (watch && (s % 1000) == 999) {
                        // Every second: the engine's working RAM ($00-$3FF)
                        // where the two differ.
                        std::string where;
                        for (int addr = 0; addr < 0x400 && where.size() < 900; ++addr) {
                            if (addr >= 0xF0 && addr <= 0xFF) continue;
                            if (native.PeekRam(static_cast<uint16_t>(addr)) != core->smp_ram()[addr]) {
                                char one[32];
                                std::snprintf(one, sizeof one, " $%03X:%02X/%02X", addr, native.PeekRam(static_cast<uint16_t>(addr)),
                                              core->smp_ram()[addr]);
                                where += one;
                            }
                        }
                        int whole = 0, lo = 0x10000, hi = 0;
                        for (int addr = 0; addr < 0x10000; ++addr) {
                            if (native.PeekRam(static_cast<uint16_t>(addr)) != core->smp_ram()[addr]) {
                                ++whole;
                                lo = std::min(lo, addr);
                                hi = std::max(hi, addr);
                            }
                        }
                        const std::vector<uint8_t> dspNow = native.ExportSpc();
                        std::printf("    %.0f s:%s  [%d bytes of RAM differ, $%04X-$%04X; ESA $%02X EDL $%02X EFB $%02X FLG $%02X / rip FLG $%02X]\n",
                                    (s + 1) * Soup::Audio::SpcSongProvider::kMuteSliceSamples / 32000.0, where.c_str(), whole, lo, hi,
                                    dspNow[0x10100 + 0x6D], dspNow[0x10100 + 0x7D], dspNow[0x10100 + 0x0D], dspNow[0x10100 + 0x6C],
                                    core->dsp_register(0x6C));
                    }
                    if (watch && !parted) {
                        // The first slice where the two engines' RAM or DSP
                        // registers part (the timer/port page $F0-$FF aside).
                        std::string where;
                        for (int addr = 0; addr < 0x10000 && where.size() < 400; ++addr) {
                            if (addr >= 0xF0 && addr <= 0xFF) continue;
                            if (native.PeekRam(static_cast<uint16_t>(addr)) != core->smp_ram()[addr]) {
                                char one[32];
                                std::snprintf(one, sizeof one, " $%04X:%02X/%02X", addr, native.PeekRam(static_cast<uint16_t>(addr)),
                                              core->smp_ram()[addr]);
                                where += one;
                            }
                        }
                        const std::vector<uint8_t> now = native.ExportSpc();
                        for (int r = 0; r < 0x80 && where.size() < 600; ++r) {
                            if (now[0x10100 + r] != core->dsp_register(r)) {
                                char one[32];
                                std::snprintf(one, sizeof one, " dsp$%02X:%02X/%02X", r, now[0x10100 + r], core->dsp_register(r));
                                where += one;
                            }
                        }
                        if (!where.empty()) {
                            parted = true;
                            std::printf("    parted at %.3f s (native/rip):%s\n", s * Soup::Audio::SpcSongProvider::kMuteSliceSamples / 32000.0,
                                        where.c_str());
                        }
                    }
                    a.insert(a.end(), chunkA.begin(), chunkA.end());
                    b.insert(b.end(), chunkB.begin(), chunkB.end());
                }
                // An .spc keeps no timer phase and no voice's live state, so a
                // right rip runs a few samples off the engine and may start a
                // held note afresh. Judged a half second at a time, from a
                // quarter second in: each half second at its best alignment
                // (near the whole run's, within +/-30 ms), the alignment must
                // hold (no drift: the tempo is right) and the typical half
                // second must match (the samples and notes are right).
                const long n = static_cast<long>(a.size() / 2);
                auto mismatch = [&](long from, long to, long lag, long step) {
                    double diff = 0.0, energy = 0.0;
                    for (long k = from; k < to; k += step) {
                        for (int c = 0; c < 2; ++c) {
                            const double d = static_cast<double>(a[k * 2 + c]) - b[(k + lag) * 2 + c];
                            diff += d * d;
                            energy += static_cast<double>(a[k * 2 + c]) * a[k * 2 + c];
                        }
                    }
                    return energy > 0 ? std::sqrt(diff / energy) : 0.0;
                };
                long lag = 0;
                double best = 1e9;
                for (long l = -960; l <= 960; ++l) {
                    const double r = mismatch(8000, n - 960, l, 16);
                    if (r < best) {
                        best = r;
                        lag = l;
                    }
                }
                std::vector<double> ratios;
                std::vector<long> lags;
                const long from = std::getenv("MUSICCHECK_RIP_FROM") ? std::atol(std::getenv("MUSICCHECK_RIP_FROM")) : 8000;
                for (long w = from; w + 16000 + 960 < n; w += 16000) {
                    double wBest = 1e9;
                    long wLag = lag;
                    for (long l = std::max(-960L, lag - 24); l <= std::min(960L, lag + 24); ++l) {
                        const double r = mismatch(w, w + 16000, l, 2);
                        if (r < wBest) {
                            wBest = r;
                            wLag = l;
                        }
                    }
                    // The loudness envelope at that alignment (10 ms blocks): what
                    // a sub-millisecond phase cannot change, and a wrong note,
                    // a silent voice or another instrument's attack does.
                    double envDiff = 0.0, envEnergy = 0.0;
                    for (long blk = w; blk + 320 <= w + 16000; blk += 320) {
                        double ea = 0.0, eb = 0.0;
                        for (long k = blk; k < blk + 320; ++k) {
                            for (int c = 0; c < 2; ++c) {
                                ea += static_cast<double>(a[k * 2 + c]) * a[k * 2 + c];
                                eb += static_cast<double>(b[(k + wLag) * 2 + c]) * b[(k + wLag) * 2 + c];
                            }
                        }
                        ea = std::sqrt(ea / 640.0);
                        eb = std::sqrt(eb / 640.0);
                        envDiff += (ea - eb) * (ea - eb);
                        envEnergy += ea * ea;
                    }
                    const double env = envEnergy > 0 ? std::sqrt(envDiff / envEnergy) : 0.0;
                    ratios.push_back(env);
                    lags.push_back(wLag);
                    if (const char* diag = std::getenv("MUSICCHECK_RIP_DIAG"); diag && track.Label() == diag) {
                        std::printf("    %.2f s: lag %ld, waveform %.1f%% off, loudness %.1f%% off\n", w / 32000.0, wLag, 100.0 * wBest, 100.0 * env);
                    }
                }
                std::vector<double> sorted = ratios;
                std::sort(sorted.begin(), sorted.end());
                const double median = sorted.empty() ? 0.0 : sorted[sorted.size() / 2];
                int steady = 0;
                for (const long l : lags) steady += std::abs(l - lag) <= 2 ? 1 : 0;
                const bool ok = median < 0.05 && steady * 10 >= static_cast<int>(lags.size()) * 7;
                worst = std::max(worst, median);
                if (!ok) {
                    ++off;
                    char one[128];
                    std::snprintf(one, sizeof one, "\n    %s: typical half second %.1f%% off, %d of %zu at the run's alignment", track.Label().c_str(),
                                  100.0 * median, steady, lags.size());
                    offList += one;
                }
            }
            std::snprintf(text, sizeof text,
                          "the rips against their engines: %d of %zu past 5%% typical (the worst %.1f%%; --verbose lists them)", off,
                          Packs::Tracks().size(), 100.0 * worst);
            std::printf("  (report) %s%s\n", text, verbose ? offList.c_str() : "");
        }
        // SMB3's Athletic replacing SMB1's overworld music.
        const Packs::Track* athletic = Packs::FindTrack("SMB3_MusicBank_Level", 0x01);
        auto file = std::make_shared<const std::vector<uint8_t>>(*TrackSpcCached(store, *athletic));
        Soup::Audio::SpcSongProvider::SongReplacement replacement;
        replacement.spc = file;
        const std::map<int, uint8_t> commands{{kMusicFrame, kSmb1OverworldMusic}};
        const ReplacedRun o = RunReplaced(store, Muted::Nothing, {{kSmb1OverworldMusic, replacement}}, commands, 200);
        const ReplacedRun effects = RunReplaced(store, Muted::Music, {}, commands, 200);
        const std::vector<int16_t> alone = PlaySpcAlone(*file, 200);
        std::vector<int16_t> spcPart(o.audio.size(), 0);
        const size_t start = static_cast<size_t>(kMusicFrame) * kSamplesPerFrame * 2;
        for (size_t i = start; i < spcPart.size() && i - start < alone.size(); ++i) spcPart[i] = alone[i - start];
        const double split = RmsSplit(effects.audio, spcPart, o.audio, kMusicFrame, 200), whole = Rms(o.audio, kMusicFrame, 200);
        std::snprintf(text, sizeof text, "%s replaces SMB1's overworld music: the mix is SMB1's effects plus it (difference %.2f, mix %.1f)",
                      athletic->Label().c_str(), split, whole);
        check(whole > 100.0 && split < 0.01 * whole, text);
    }
    // E4 step 4: the hurry. SMB1's overworld music replaced by the bonus
    // room's .spc, with SMB3's Athletic as its hurry version; SMB1's hurry
    // ($FF on port 0) at frame 60.
    {
        std::printf("\n-- the hurry --\n");
        constexpr int kHurryFrame = 60, kRun = 400;
        Soup::Audio::SpcSongProvider::SongReplacement replacement;
        replacement.spc = std::make_shared<const std::vector<uint8_t>>(MakeSpc(store, 0x01));
        replacement.hurrySpc = std::make_shared<const std::vector<uint8_t>>(*TrackSpcCached(store, *Packs::FindTrack("SMB3_MusicBank_Level", 0x01)));
        const std::map<int, uint8_t> commands{{kMusicFrame, kSmb1OverworldMusic}};
        const std::map<int, uint8_t> hurryCommand{{kHurryFrame, 0xFF}};
        const ReplacedRun o = RunReplaced(store, Muted::Nothing, {{kSmb1OverworldMusic, replacement}}, commands, kRun, hurryCommand, false);
        const ReplacedRun effects = RunReplaced(store, Muted::Music, {}, commands, kRun, hurryCommand, false);
        int warnFrom = -1, warnTo = -1, hurryAt = -1;
        for (int f = kHurryFrame; f < kRun; ++f) {
            if (o.sfxVoices[static_cast<size_t>(f)] != 0 && warnFrom < 0) warnFrom = f;
            if (o.sfxVoices[static_cast<size_t>(f)] != 0) warnTo = f;
            if (o.hurry[static_cast<size_t>(f)] && hurryAt < 0) hurryAt = f;
        }
        char text[256];
        std::snprintf(text, sizeof text, "the hurry's warning takes a voice (frames %d-%d) and the hurry version starts as it ends (frame %d)", warnFrom,
                      warnTo, hurryAt);
        check(warnFrom >= kHurryFrame && warnTo > warnFrom && (hurryAt == warnTo + 1 || hurryAt == warnTo + 2), text);
        // While the warning plays, nothing of the replacement: the mix is the engine's effects (the warning) alone.
        const double during = RmsWithAt(o.audio, effects.audio, {}, 0, warnFrom, warnTo), warning = Rms(effects.audio, warnFrom, warnTo);
        std::snprintf(text, sizeof text, "while it plays, the replacement is silent (RMS of the difference from the warning alone %.2f; the warning %.1f)",
                      during, warning);
        check(warning > 50.0 && during < 0.01 * warning, text);
        // Then the hurry .spc from its start, at whichever 1 ms slice of that
        // frame it began (the slices count from each frame's start), played
        // alone in the same slices: the core's output depends slightly on
        // where its play calls fall, so a reference cut differently drifts.
        double best = 1e9;
        for (int slice = 0; slice < kSamplesPerFrame; slice += Soup::Audio::SpcSongProvider::kMuteSliceSamples) {
            const std::vector<int16_t> alone = PlaySpcAlone(*replacement.hurrySpc, kRun, slice);
            const size_t at = (static_cast<size_t>(hurryAt) * kSamplesPerFrame + static_cast<size_t>(slice)) * 2;
            best = std::min(best, RmsWithAt(o.audio, effects.audio, alone, at, hurryAt + 2, kRun));
        }
        const double after = Rms(o.audio, hurryAt + 2, kRun);
        std::snprintf(text, sizeof text, "then the mix is the engine's plus the hurry version from its start (difference %.2f, mix %.1f)", best, after);
        check(after > 100.0 && best < 0.01 * after, text);
        // Without a hurry version: the normal one again after the warning.
        replacement.hurrySpc.reset();
        const ReplacedRun n = RunReplaced(store, Muted::Nothing, {{kSmb1OverworldMusic, replacement}}, commands, kRun, hurryCommand, false);
        const double resumed = RmsWithAt(n.audio, effects.audio, {}, 0, warnTo + 5, kRun);
        std::snprintf(text, sizeof text, "with no hurry version, the normal one plays on after the warning (RMS %.1f)", resumed);
        check(n.hurry[kRun - 1] && n.replacing[kRun - 1] == kSmb1OverworldMusic && resumed > 100.0, text);
    }
    // The engine's own hurry: a replacement that is this engine (the bonus
    // room's rip) with no hurry version is sent the hurry too, and must hurry
    // as the real engine does when it plays that song itself, its own copy
    // of the warning muted.
    {
        std::printf("\n-- the engine's own hurry, in the second core --\n");
        constexpr int kHurryFrame = 60, kRun = 300;
        Soup::Audio::SpcSongProvider::SongReplacement replacement;
        replacement.spc = std::make_shared<const std::vector<uint8_t>>(MakeSpc(store, 0x01));
        const std::map<int, uint8_t> commands{{kMusicFrame, kSmb1OverworldMusic}};
        const std::map<int, uint8_t> hurryCommand{{kHurryFrame, 0xFF}};
        // The real engine playing the bonus room itself, hurried: its tempo
        // state and its music alone.
        Soup::Audio::SpcSongProvider ref;
        Packs::LoadSoundEngine(ref, store, "SMB1_MusicBank");
        ref.SetMuted(Muted::SoundEffects);
        // The replaced run, a frame at a time, with the second core's state.
        Soup::Audio::SpcSongProvider rep;
        Packs::LoadSoundEngine(rep, store, "SMB1_MusicBank");
        rep.SetReplacements({{kSmb1OverworldMusic, replacement}});
        const ReplacedRun effects = RunReplaced(store, Muted::Music, {}, commands, kRun, hurryCommand, false);
        std::vector<int16_t> fr(static_cast<size_t>(kSamplesPerFrame) * 2);
        std::vector<int16_t> refMusic, repAudio;
        bool engine = false, sameTempo = true;
        int warnFrom = -1, warnTo = -1;
        for (int f = 0; f < kRun; ++f) {
            if (f == kMusicFrame) {
                ref.WritePort(2, 0x01);
                rep.WritePort(2, kSmb1OverworldMusic);
            }
            if (f == kHurryFrame) {
                ref.WritePort(0, 0xFF);
                rep.WritePort(0, 0xFF);
            }
            ref.RenderAudio(fr.data(), kSamplesPerFrame, 32000);
            refMusic.insert(refMusic.end(), fr.begin(), fr.end());
            rep.RenderAudio(fr.data(), kSamplesPerFrame, 32000);
            repAudio.insert(repAudio.end(), fr.begin(), fr.end());
            engine = engine || rep.ReplacementDriver() == Soup::Audio::SpcSongProvider::Driver::Smas;
            if (f > kHurryFrame + 2) {
                sameTempo = sameTempo && rep.PeekReplacementRam(0x53) == ref.PeekRam(0x53) && rep.PeekReplacementRam(0x03C8) == ref.PeekRam(0x03C8);
                if (rep.PeekRam(Soup::Audio::SpcSongProvider::kSfxVoicesAddress) != 0) {
                    if (warnFrom < 0) warnFrom = f;
                    warnTo = f;
                }
            }
        }
        char text[256];
        std::snprintf(text, sizeof text, "a rip of this engine is recognised as it (%s); hurried, it has the real engine's tempo for that song "
                      "($53 $%02X, $03C8 $%02X: %s)", engine ? "yes" : "NO", ref.PeekRam(0x53), ref.PeekRam(0x03C8), sameTempo ? "the same" : "NOT the same");
        check(engine && sameTempo && ref.PeekRam(0x03C8) != 0, text);
        // While the warning plays, the replacement's part is its music alone,
        // about as loud as the real engine's music then -- not its own warning too.
        const double part = RmsWithAt(repAudio, effects.audio, {}, 0, warnFrom, warnTo), music = Rms(refMusic, warnFrom, warnTo),
                     warning = Rms(effects.audio, warnFrom, warnTo);
        std::snprintf(text, sizeof text, "during the warning (frames %d-%d) the replacement is its music alone (RMS %.1f; the real engine's music %.1f, "
                      "the warning %.1f)", warnFrom, warnTo, part, music, warning);
        check(warnFrom > 0 && part < 1.5 * music && part > 0.5 * music && warning > music, text); // (its warning too would be ~sqrt(music^2 + warning^2))
    }
    // E4 step 4: a pack's music choices as the provider plays them.
    {
        std::printf("\n-- a pack's music choices --\n");
        Packs::Pack pack;
        pack.musicFiles = {{"bonus.spc", MakeSpc(store, 0x01)}, {"bonus hurry.spc", MakeSpc(store, 0x03)}};
        Packs::MusicCache cache;
        Packs::MusicChoice file;
        file.kind = Packs::MusicChoice::Kind::File;
        file.file = "bonus.spc";
        file.hurryFile = "bonus hurry.spc";
        file.trimSamples = 320;
        file.volume = 80;
        const auto f = Packs::ResolveMusic(pack, file, &store, cache);
        check(f && *f->spc == pack.musicFiles[0].spc && f->hurrySpc && *f->hurrySpc == pack.musicFiles[1].spc && f->trimSamples == 320 &&
                  f->volume == 0.8f,
              "a file of the pack's: its .spc, its hurry version, its trim and volume");
        Packs::MusicChoice track;
        track.kind = Packs::MusicChoice::Kind::Track;
        track.bank = "SMB3_MusicBank_Level";
        track.song = 0x01;
        const auto t = Packs::ResolveMusic(pack, track, &store, cache);
        const auto again = Packs::ResolveMusic(pack, track, &store, cache);
        check(t && *t->spc == *TrackSpcCached(store, *Packs::FindTrack("SMB3_MusicBank_Level", 0x01)) && again && again->spc == t->spc,
              "a track: its rip, made once");
        Packs::MusicChoice missing = file;
        missing.file = "not in the pack.spc";
        Packs::MusicChoice unknown = track;
        unknown.song = 0x7F;
        {
            // The same song going on into an area with other music (no new
            // command from the game): the provider switches to it at once.
            Soup::Audio::SpcSongProvider spc;
            Packs::LoadSoundEngine(spc, store, "SMB1_MusicBank");
            spc.SetReplacements({{kSmb1OverworldMusic, *f}});
            spc.WritePort(2, kSmb1OverworldMusic);
            std::vector<int16_t> fr(static_cast<size_t>(kSamplesPerFrame) * 2);
            for (int i = 0; i < 30; ++i) spc.RenderAudio(fr.data(), kSamplesPerFrame, 32000);
            const auto before = spc.ReplacementSpc();
            spc.SetReplacements({{kSmb1OverworldMusic, *t}});
            const auto after = spc.ReplacementSpc();
            spc.SetReplacements({{kSmb1OverworldMusic, *t}});
            check(before == f->spc && after == t->spc && spc.ReplacingSong() == kSmb1OverworldMusic && spc.ReplacementSpc() == t->spc,
                  "the same song into an area with other music: the provider plays the new music at once");
        }
        {
            // A cartridge area's music matches on bits 0-6: coming back out
            // of 1-1's bonus room, the $xE entry leaves $0750 at $A5 (its
            // page flag on $25), which still loads 1-1's area.
            Packs::Pack withArea = pack;
            withArea.areaMusic.push_back({Packs::Game::Smb1, 0x25, file});
            Soup::Bus bus;
            std::string error;
            const auto installed = Packs::Installed::Install(withArea, bus, error, &store);
            const Games::SmbAreaMusic music = installed ? installed->SmbMusic(Packs::Game::Smb1) : nullptr;
            const bool plain = music && music({0x25});
            const bool flagged = music && music({0xA5});
            const bool other = music && music({0x26});
            check(plain && flagged && !other, std::string("an area's music, $25: on $25 ") + (plain ? "yes" : "NO") + ", on $A5 (bit 7 the page flag) " +
                                                  (flagged ? "yes" : "NO") + ", on $26 " + (other ? "YES" : "no"));
        }
        check(!Packs::ResolveMusic(pack, Packs::MusicChoice{}, &store, cache) && !Packs::ResolveMusic(pack, missing, &store, cache) &&
                  !Packs::ResolveMusic(pack, unknown, &store, cache) && !Packs::ResolveMusic(pack, track, nullptr, cache = {}),
              "nothing for the original, a missing file, an unknown track, or a track with no assets to make it from");
    }
    std::printf("\nMUSICCHECK: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
