#include "Packs/Music.h"

#include <array>

#include "Assets/AssetStore.h"
#include "Core/SpcSongProvider.h"
#include "Packs/Pack.h"

namespace Packs {

namespace {

// The music banks' pointer tables, their duplicates left out:
// SMAS/SPC700/SMAS_MusicBank.asm, SMB1/SPC700/SMB1_MusicBank.asm (The Lost
// Levels launch with the same bank), SMB2U/SPC700/SMB2U_MusicBank.asm and
// SMB3/SPC700/SMB3_{Level,Overworld}_MusicBank.asm.
constexpr std::array kTracks = {
    Track{"SMAS", "", 0x01, "Title Screen"},
    Track{"SMAS", "", 0x02, "Game Select"},

    Track{"SMB1", "SMB1_MusicBank", 0x01, "Bonus Room"},
    Track{"SMB1", "SMB1_MusicBank", 0x02, "Overworld"},
    Track{"SMB1", "SMB1_MusicBank", 0x03, "Underwater"},
    Track{"SMB1", "SMB1_MusicBank", 0x04, "Bowser Battle"},
    Track{"SMB1", "SMB1_MusicBank", 0x05, "Final Bowser Battle"},
    Track{"SMB1", "SMB1_MusicBank", 0x06, "Underground"},
    Track{"SMB1", "SMB1_MusicBank", 0x08, "Castle"},
    Track{"SMB1", "SMB1_MusicBank", 0x09, "Death"},
    Track{"SMB1", "SMB1_MusicBank", 0x0A, "Game Over"},
    Track{"SMB1", "SMB1_MusicBank", 0x0B, "Passed Boss"},
    Track{"SMB1", "SMB1_MusicBank", 0x0C, "Passed Level"},
    Track{"SMB1", "SMB1_MusicBank", 0x0D, "Have Star"},
    Track{"SMB1", "SMB1_MusicBank", 0x0E, "Peach Rescued"},
    Track{"SMB1", "SMB1_MusicBank", 0x0F, "Peach Rescued ($0F)"},
    Track{"SMB1", "SMB1_MusicBank", 0x10, "Peach Rescued ($10)"},
    Track{"SMB1", "SMB1_MusicBank", 0x13, "Enter Pipe Cutscene"},
    Track{"SMB1", "SMB1_MusicBank", 0x14, "Title Screen"},
    Track{"The Lost Levels", "SMB1_MusicBank", 0x15, "Title Screen"},

    Track{"SMB2", "SMB2U_MusicBank", 0x01, "Overworld"},
    Track{"SMB2", "SMB2U_MusicBank", 0x04, "Character Select"},
    Track{"SMB2", "SMB2U_MusicBank", 0x05, "Subspace"},
    Track{"SMB2", "SMB2U_MusicBank", 0x06, "Underground"},
    Track{"SMB2", "SMB2U_MusicBank", 0x07, "Wart Battle"},
    Track{"SMB2", "SMB2U_MusicBank", 0x08, "Danger"},
    Track{"SMB2", "SMB2U_MusicBank", 0x09, "Death"},
    Track{"SMB2", "SMB2U_MusicBank", 0x0A, "Game Over"},
    Track{"SMB2", "SMB2U_MusicBank", 0x0B, "World Clear"},
    Track{"SMB2", "SMB2U_MusicBank", 0x0C, "Fanfare"},
    Track{"SMB2", "SMB2U_MusicBank", 0x0D, "Have Star"},
    Track{"SMB2", "SMB2U_MusicBank", 0x0E, "Ending"},
    Track{"SMB2", "SMB2U_MusicBank", 0x10, "Won Slots"},
    Track{"SMB2", "SMB2U_MusicBank", 0x11, "Title Screen"},
    Track{"SMB2", "SMB2U_MusicBank", 0x12, "Unused Fanfare"},
    Track{"SMB2", "SMB2U_MusicBank", 0x13, "Warp Zone"},

    Track{"SMB3", "SMB3_MusicBank_Level", 0x01, "Athletic"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x02, "Overworld"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x03, "Underwater"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x04, "Toad House"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x05, "Bowser Battle"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x06, "Underground"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x07, "Victory"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x08, "Fortress"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x09, "Death"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0A, "Game Over"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0B, "Passed Boss"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0C, "Passed Level"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0D, "Have Star"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0E, "Bowser Fell"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x0F, "Throne Room"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x10, "Airship"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x11, "Hammer Bro Encounter"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x12, "Boss Battle"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x13, "World Clear"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x14, "Cloud Bonus Room"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x15, "Title Screen"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x16, "Battle Mode"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x17, "Bowser's Letter"},
    Track{"SMB3", "SMB3_MusicBank_Level", 0x18, "Peach's Letter"},

    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x01, "Peach Rescued"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x02, "World 1"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x03, "World 2"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x04, "World 3"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x05, "World 4"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x06, "World 5"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x07, "Victory"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x08, "World 6"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x09, "World 7"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0A, "World 8"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0B, "Warp Whistle"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0C, "Toad House"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0D, "Minigame"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0E, "Music Box"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x0F, "Underground"},
    Track{"SMB3 map", "SMB3_MusicBank_Overworld", 0x10, "Cloud Bonus Room"},
};

// The engine's song state (Engine.asm CODE_08BB/CODE_0806): $D4 the last
// music command, $06 nonzero while a song plays.
constexpr uint16_t kMusicCommandAddress = 0x00D4;

} // namespace

std::span<const Track> Tracks() { return kTracks; }

const Track* FindTrack(std::string_view bank, uint8_t song) {
    for (const Track& t : kTracks) {
        if (t.bank == bank && t.song == song) return &t;
    }
    return nullptr;
}

bool LoadSoundEngine(Soup::Audio::SpcSongProvider& spc, const Assets::AssetStore& store, std::string_view bank) {
    const std::vector<uint8_t>* engine = store.Find("SMAS_SPCEngine");
    const std::vector<uint8_t>* samples = store.Find("SMAS_MainSamples");
    const std::vector<uint8_t>* songs = bank.empty() ? nullptr : store.Find(bank);
    if (!engine || !samples || (!bank.empty() && !songs)) return false;
    spc.LoadEngine(engine->data(), engine->size(), 0x0500);
    auto upload = [&spc](const std::vector<uint8_t>& stream) {
        // The shell's pattern before HandleSPCUploads (Boot.cpp).
        spc.WritePort(0, 0x00);
        spc.WritePort(2, 0x00);
        spc.WritePort(3, 0x00);
        spc.WritePort(1, 0xFF);
        spc.UploadApuData(stream.data(), stream.size());
    };
    upload(*samples);
    if (songs) upload(*songs);
    return true;
}

std::optional<std::vector<uint8_t>> TrackSpc(const Assets::AssetStore& store, const Track& track) {
    Soup::Audio::SpcSongProvider spc;
    if (!LoadSoundEngine(spc, store, track.bank)) return std::nullopt;
    spc.WritePort(1, 0x00);
    spc.WritePort(2, track.song);
    std::vector<int16_t> slice(static_cast<size_t>(Soup::Audio::SpcSongProvider::kMuteSliceSamples) * 2);
    for (int i = 0; i < 200; ++i) { // (the engine takes the command within a few ms)
        if (spc.PeekRam(kMusicCommandAddress) == track.song && spc.PeekRam(Soup::Audio::SpcSongProvider::kSongPlayingAddress) != 0) {
            return spc.ExportSpc();
        }
        spc.RenderAudio(slice.data(), Soup::Audio::SpcSongProvider::kMuteSliceSamples, 32000);
    }
    return std::nullopt; // the engine never started it
}

std::optional<Soup::Audio::ISongProvider::SongReplacement> ResolveMusic(const Pack& pack, const MusicChoice& choice,
                                                                        const Assets::AssetStore* store, MusicCache& cache) {
    auto file = [&](const std::string& name) -> std::shared_ptr<const std::vector<uint8_t>> {
        if (name.empty()) return nullptr;
        const std::string key = "file:" + name;
        if (const auto found = cache.find(key); found != cache.end()) return found->second;
        const MusicFile* f = pack.FindMusic(name);
        auto bytes = f ? std::make_shared<const std::vector<uint8_t>>(f->spc) : nullptr;
        cache[key] = bytes;
        return bytes;
    };
    Soup::Audio::ISongProvider::SongReplacement r;
    switch (choice.kind) {
        case MusicChoice::Kind::Original: return std::nullopt;
        case MusicChoice::Kind::File:
            r.spc = file(choice.file);
            r.hurrySpc = file(choice.hurryFile);
            break;
        case MusicChoice::Kind::Track: {
            const Track* track = FindTrack(choice.bank, choice.song);
            if (!track || !store) return std::nullopt;
            const std::string key = "track:" + std::string(track->bank) + "/" + std::to_string(track->song);
            if (const auto found = cache.find(key); found != cache.end()) {
                r.spc = found->second;
            } else {
                std::optional<std::vector<uint8_t>> made = TrackSpc(*store, *track);
                r.spc = made ? std::make_shared<const std::vector<uint8_t>>(std::move(*made)) : nullptr;
                cache[key] = r.spc;
            }
            break;
        }
    }
    if (!r.spc) return std::nullopt;
    r.trimSamples = static_cast<int>(choice.trimSamples);
    r.volume = static_cast<float>(choice.volume) / 100.0f;
    return r;
}

} // namespace Packs
