#include "Editor/MusicPicker.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include <imgui.h>

#include "Packs/Music.h"
#include "Snes_Spc.h"

namespace Editor {

MusicPreview::MusicPreview() = default;
MusicPreview::~MusicPreview() = default;

void MusicPreview::Start(const Soup::Audio::ISongProvider::SongReplacement& music) {
    Stop();
    if (!music.spc) return;
    auto core = std::make_unique<Snes_Spc>();
    core->init();
    if (core->load_spc(music.spc->data(), static_cast<long>(music.spc->size())) != nullptr) return;
    core->clear_echo();
    if (music.trimSamples > 0) core->skip(music.trimSamples * 2);
    core_ = std::move(core);
    volume_ = music.volume;
}

void MusicPreview::Stop() {
    core_.reset();
    source_ = 0;
}

void MusicPreview::RenderAudio(int16_t* out, size_t frameCount, int) {
    if (!core_) {
        std::fill(out, out + frameCount * 2, int16_t{0});
        return;
    }
    core_->play(static_cast<int>(frameCount) * 2, out);
    for (size_t i = 0; i < frameCount * 2; ++i) {
        out[i] = static_cast<int16_t>(std::clamp(static_cast<float>(out[i]) * volume_, -32768.0f, 32767.0f));
    }
}

bool ReadSpcFile(const std::string& path, std::vector<uint8_t>& bytes, std::string& why) {
    std::FILE* in = std::fopen(path.c_str(), "rb");
    if (!in) {
        why = "cannot open " + path;
        return false;
    }
    bytes.assign(0x10200, 0);
    bytes.resize(std::fread(bytes.data(), 1, bytes.size(), in));
    std::fclose(in);
    static const char kSignature[] = "SNES-SPC700 Sound File Data";
    if (bytes.size() < 0x10180 || std::memcmp(bytes.data(), kSignature, sizeof kSignature - 1) != 0) {
        why = "not an .spc file";
        return false;
    }
    return true;
}

namespace {

// A file combo over the pack's music files; true when `name` changed.
bool FileCombo(const char* label, std::string& name, const Packs::Pack& pack, bool allowNone) {
    bool changed = false;
    if (ImGui::BeginCombo(label, name.empty() ? "(none)" : name.c_str())) {
        if (allowNone && ImGui::Selectable("(none)", name.empty())) {
            name.clear();
            changed = true;
        }
        for (const Packs::MusicFile& file : pack.musicFiles) {
            if (ImGui::Selectable(file.name.c_str(), file.name == name)) {
                name = file.name;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

} // namespace

bool DrawMusicPicker(Packs::MusicChoice& choice, MusicPickerHost& host, bool hurry) {
    bool changed = false;
    static const char* const kKinds[] = {"The original", "A track of the games", "A file of the pack's"};
    int kind = static_cast<int>(choice.kind);
    if (ImGui::Combo("Music", &kind, kKinds, 3)) {
        choice.kind = static_cast<Packs::MusicChoice::Kind>(kind);
        changed = true;
    }
    switch (choice.kind) {
        case Packs::MusicChoice::Kind::Original: return changed;
        case Packs::MusicChoice::Kind::Track: {
            const Packs::Track* now = Packs::FindTrack(choice.bank, choice.song);
            if (ImGui::BeginCombo("Track", now ? now->Label().c_str() : "(pick one)")) {
                for (const Packs::Track& track : Packs::Tracks()) {
                    if (ImGui::Selectable(track.Label().c_str(), &track == now)) {
                        choice.bank = std::string(track.bank);
                        choice.song = track.song;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case Packs::MusicChoice::Kind::File: {
            if (host.pack) changed = FileCombo("File", choice.file, *host.pack, false) || changed;
            // Importing: a path, read as an .spc into the pack.
            static char path[512] = "";
            static std::string importNote;
            ImGui::InputText("##spcpath", path, sizeof path);
            ImGui::SameLine();
            if (ImGui::Button("Import .spc") && host.pack) {
                std::vector<uint8_t> bytes;
                if (ReadSpcFile(path, bytes, importNote)) {
                    std::string name = std::filesystem::path(path).filename().string();
                    for (int n = 2; host.pack->FindMusic(name); ++n) {
                        name = std::filesystem::path(path).stem().string() + " (" + std::to_string(n) + ").spc";
                    }
                    host.pack->musicFiles.push_back({name, std::move(bytes)});
                    choice.file = name;
                    importNote = "Imported as \"" + name + "\".";
                    changed = true;
                }
            }
            if (!importNote.empty()) ImGui::TextDisabled("%s", importNote.c_str());
            if (hurry && host.pack) {
                changed = FileCombo("Hurry file", choice.hurryFile, *host.pack, true) || changed;
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextDisabled("For when time runs low. With none, a file with SMAS's or SMW's driver hurries itself.");
                ImGui::PopTextWrapPos();
            }
            break;
        }
    }
    float seconds = static_cast<float>(choice.trimSamples) / 32000.0f;
    if (ImGui::SliderFloat("Start at", &seconds, 0.0f, 10.0f, "%.2f s")) {
        choice.trimSamples = static_cast<uint32_t>(seconds * 32000.0f);
        changed = true;
    }
    int volume = choice.volume;
    if (ImGui::SliderInt("Volume", &volume, 0, 200, "%d%%")) {
        choice.volume = static_cast<uint16_t>(volume);
        changed = true;
    }
    if (host.preview) {
        const ImGuiID id = ImGui::GetID("preview");
        const bool previewing = host.preview->Playing() && host.preview->Source() == id;
        if (ImGui::SmallButton(previewing ? "Stop" : "Preview")) {
            if (previewing) {
                host.preview->Stop();
            } else if (host.resolve) {
                if (const auto music = host.resolve(choice)) {
                    host.preview->Start(*music);
                    host.preview->SetSource(id);
                }
            }
        }
    }
    return changed;
}

} // namespace Editor
