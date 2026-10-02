#include "Core/SpcSongProvider.h"

#include <algorithm>
#include <cstring>
#include <optional>

namespace Soup::Audio {

namespace {

// One handshake poll step: skip(2) is one stereo sample, 32 SPC700
// clocks (Snes_Spc counts left and right apart, 16 clocks each) --
// roughly one iteration of the engine's tight per-byte receive loop
// (Engine.asm CODE_0FEA) and about what the real console spends per byte
// too: the Mesen trace has ~54 frames for the 31,900-byte main-sample
// bank, ~29 clocks a byte.
constexpr int kStepSamples = 2;
// Longest we'll poll for any single ack before declaring the engine
// unresponsive: 1 second of emulated time.
constexpr int kMaxStepsPerWait = Snes_Spc::sample_rate / kStepSamples;

} // namespace

SpcSongProvider::SpcSongProvider() {
    spc_.init();
}

void SpcSongProvider::ResetToBootImage() {
    spc_.reset();
    std::memcpy(spc_.smp_ram(), bootImage_.data(), bootImage_.size());
    spc_.smp_regs().pc = bootEntryPoint_;
    engineLoaded_ = true;
}

bool SpcSongProvider::LoadEngine(const uint8_t* ramImage, size_t size, uint16_t entryPoint) {
    if (size > 0x10000) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    bootImage_.assign(ramImage, ramImage + size);
    bootEntryPoint_ = entryPoint;
    ResetToBootImage();
    return true;
}

void SpcSongProvider::PlayMusic(uint8_t id) {
    WritePort(2, id); // $2142, per the verified protocol (Core/APU.h)
}

void SpcSongProvider::PlaySoundEffect(uint8_t id) {
    static constexpr int kSfxPorts[3] = {0, 1, 3}; // $2140/$2141/$2143
    int port = kSfxPorts[nextSfxPortIndex_];
    nextSfxPortIndex_ = (nextSfxPortIndex_ + 1) % 3;
    WritePort(port, id);
}

void SpcSongProvider::StopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!bootImage_.empty()) {
        ResetToBootImage();
    }
    StopReplacement();
    lastMusicPort_ = 0;
    std::memset(lastPorts_, 0, sizeof lastPorts_);
}

void SpcSongProvider::WritePort(int port, uint8_t value) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (engineLoaded_) {
        spc_.write_port(0, port, value);
        if (port == 0 && value != lastPorts_[0] && (value & 0x7F) == 0x7F) HurryCommand(value);
        if (port >= 0 && port < 4) lastPorts_[port] = value;
        if (port == 2 && value != lastMusicPort_) {
            lastMusicPort_ = value;
            if (value != 0) MusicCommand(value);
        }
    }
}

void SpcSongProvider::SetReplacements(std::map<uint8_t, SongReplacement> bySong) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::optional<SongReplacement> was =
        replacing_ ? std::optional<SongReplacement>(replacements_.at(replacing_)) : std::nullopt;
    replacements_ = std::move(bySong);
    if (!replacing_) return;
    if (!replacements_.count(replacing_)) {
        StopReplacement();
    } else if (replacements_.at(replacing_) != *was) {
        // The same song goes on (the game sends no new command for it) but
        // with other music: that, from its start.
        StartReplacement(replacing_);
        songSeen_ = true;
    }
}

void SpcSongProvider::MusicCommand(uint8_t command) {
    // CODE_07E7's commands: $01-$18 a song, $F0 stop; the rest change the
    // master volume, which the replacement follows.
    if (command >= 0x01 && command <= 0x18) {
        if (replacements_.count(command)) {
            StartReplacement(command);
        } else {
            StopReplacement();
        }
    } else if (command == 0xF0) {
        StopReplacement();
    }
}

void SpcSongProvider::HurryCommand(uint8_t value) {
    // CODE_102E masks port 0 to 7 bits; $7F is CODE_101E's hurry.
    if (!replacing_ || hurry_) return;
    if (!replacements_.at(replacing_).hurrySpc && secondDriver_ != Driver::Other) {
        // A driver that hurries itself: the same command.
        second_->write_port(0, 0, value);
        hurry_ = true;
        return;
    }
    hurryPending_ = true;
    hurryWarned_ = false;
    hurryWait_ = 0;
}

uint8_t SpcSongProvider::PeekReplacementRam(uint16_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    return second_ ? second_->smp_ram()[address] : 0;
}

void SpcSongProvider::StartReplacement(uint8_t song) {
    const SongReplacement& r = replacements_.at(song);
    StopReplacement();
    if (!r.spc) return;
    auto core = std::make_unique<Snes_Spc>();
    core->init();
    if (core->load_spc(r.spc->data(), static_cast<long>(r.spc->size())) != nullptr) return; // not an .spc
    core->clear_echo();
    if (r.trimSamples > 0) core->skip(r.trimSamples * 2);
    // This engine, if its code is the boot image's ($0500 on); else SMW's
    // family, if it takes the hurry as SMW's driver does.
    constexpr size_t kEngineCode = 0x0500, kCompared = 0x400;
    secondDriver_ = Driver::Other;
    if (bootImage_.size() >= kEngineCode + kCompared &&
        std::memcmp(core->smp_ram() + kEngineCode, bootImage_.data() + kEngineCode, kCompared) == 0) {
        secondDriver_ = Driver::Smas;
    } else {
        auto probe = std::make_unique<Snes_Spc>();
        probe->init();
        if (probe->load_spc(r.spc->data(), static_cast<long>(r.spc->size())) == nullptr) {
            // A second in -- its song started: AddmusicK zeroes $0387 as a
            // song starts, so a hurry before then is undone -- then the hurry.
            probe->skip(60 * 1064);
            probe->write_port(0, 0, 0xFF);
            probe->skip(4 * 1064);
            if (probe->smp_ram()[kSmwTempoIncreaseAddress] == 0x0A && probe->smp_ram()[kSmwSfxVoicesAddress] != 0) {
                secondDriver_ = Driver::Smw;
            }
        }
    }
    second_ = std::move(core);
    replacing_ = song;
    songSeen_ = false;
    fadeFrom_ = 0;
    replacementGain_ = r.volume;
    hurryPending_ = hurryWarned_ = hurry_ = false;
}

void SpcSongProvider::StopReplacement() {
    second_.reset();
    secondDriver_ = Driver::Other;
    replacing_ = 0;
    hurryPending_ = hurryWarned_ = hurry_ = false;
    replacementGain_ = 0.0f;
    if (muted_ == Muted::Nothing) spc_.mute_voices(0); // (RenderAudio's slices set it otherwise)
}

uint8_t SpcSongProvider::ReadPort(int port) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!engineLoaded_) {
        return 0;
    }
    return static_cast<uint8_t>(spc_.read_port(0, port));
}

void SpcSongProvider::RenderAudio(int16_t* out, size_t frameCount, int /*sampleRateHz*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!engineLoaded_) {
        std::memset(out, 0, frameCount * 2 * sizeof(int16_t));
        return;
    }
    // Ignores sampleRateHz -- Snes_Spc always renders at its native 32kHz
    // (real APU output rate); the platform layer's audio stream converts
    // to the device's actual rate (see main.cpp).
    if (muted_ == Muted::Nothing && !replacing_) {
        spc_.play(static_cast<int>(frameCount) * 2, out);
        return;
    }
    // The music muted: before each slice, every voice but the ones the
    // engine's sound effects own (SetMuted, or a replacement playing) -- or
    // only those. A replacement's slice is mixed in after.
    for (size_t done = 0; done < frameCount;) {
        const size_t slice = std::min<size_t>(kMuteSliceSamples, frameCount - done);
        const uint8_t* ram = spc_.smp_ram();
        const int effects = ram[kSfxVoicesAddress];
        const bool musicMuted = replacing_ || muted_ == Muted::Music;
        spc_.mute_voices(musicMuted ? ~effects & 0xFF : muted_ == Muted::SoundEffects ? effects : 0);
        int16_t* to = out + done * 2;
        spc_.play(static_cast<int>(slice) * 2, to);
        if (replacing_) {
            // The engine's song: started, or ended.
            if (ram[kSongPlayingAddress] != 0) {
                songSeen_ = true;
            } else if (songSeen_) {
                StopReplacement();
            }
        }
        if (replacing_ && hurryPending_) {
            // The hurry's warning: silent until its voice has come and gone
            // (or 3 seconds), then the hurry version if there is one.
            if (ram[kSfxVoicesAddress] != 0) {
                hurryWarned_ = true;
            } else if (hurryWarned_ || ++hurryWait_ > 3000) {
                hurryPending_ = false;
                hurry_ = true;
                const SongReplacement& r = replacements_.at(replacing_);
                if (r.hurrySpc) {
                    auto core = std::make_unique<Snes_Spc>();
                    core->init();
                    if (core->load_spc(r.hurrySpc->data(), static_cast<long>(r.hurrySpc->size())) == nullptr) {
                        core->clear_echo();
                        second_ = std::move(core);
                        secondDriver_ = Driver::Other; // (its own hurry has been played: nothing more to send it)
                    }
                }
            }
        }
        if (replacing_ && !hurryPending_) {
            // Its volume: the engine's duck and fade, as SetReplacements says.
            float gain = replacements_.at(replacing_).volume;
            const float master = ram[kMasterVolumeAddress];
            if (ram[kDuckedFromAddress] != 0) gain *= master / ram[kDuckedFromAddress];
            if (ram[kFadeTimerAddress] != 0) {
                if (fadeFrom_ == 0) fadeFrom_ = std::max<uint8_t>(ram[kMasterVolumeAddress], 1);
                gain *= master / fadeFrom_;
            } else {
                fadeFrom_ = 0;
            }
            replacementGain_ = gain;
            mix_.resize(slice * 2);
            // A driver that hurries itself: its sound effects (the hurry's
            // warning) muted, the real engine playing the game's own.
            if (secondDriver_ == Driver::Smas) second_->mute_voices(second_->smp_ram()[kSfxVoicesAddress]);
            if (secondDriver_ == Driver::Smw) second_->mute_voices(second_->smp_ram()[kSmwSfxVoicesAddress]);
            second_->play(static_cast<int>(slice) * 2, mix_.data());
            for (size_t i = 0; i < slice * 2; ++i) {
                const float sum = static_cast<float>(to[i]) + static_cast<float>(mix_[i]) * replacementGain_;
                to[i] = static_cast<int16_t>(std::clamp(sum, -32768.0f, 32767.0f));
            }
        }
        done += slice;
    }
}

void SpcSongProvider::SetMuted(Muted muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = muted;
    if (muted == Muted::Nothing) spc_.mute_voices(0);
}

uint8_t SpcSongProvider::PeekRam(uint16_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    return spc_.smp_ram()[address];
}

std::vector<uint8_t> SpcSongProvider::ExportSpc() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<uint8_t> file(0x10200, 0);
    static const char kSignature[] = "SNES-SPC700 Sound File Data v0.30";
    std::memcpy(file.data(), kSignature, 33);
    file[0x21] = 26;
    file[0x22] = 26;
    file[0x23] = 27; // no ID666 tag
    file[0x24] = 30;
    const Snes_Spc::regs_t& regs = spc_.smp_regs();
    file[0x25] = static_cast<uint8_t>(regs.pc);
    file[0x26] = static_cast<uint8_t>(regs.pc >> 8);
    file[0x27] = regs.a;
    file[0x28] = regs.x;
    file[0x29] = regs.y;
    file[0x2A] = regs.psw;
    file[0x2B] = regs.sp;
    spc_.save_spc_ram(file.data() + 0x100); // (RAM, with $F0-$FF the SMP's registers)
    for (int p = 0; p < 4; ++p) file[0x100 + 0xF4 + p] = lastPorts_[p]; // what the engine reads there
    for (int r = 0; r < 0x80; ++r) file[0x10100 + r] = static_cast<uint8_t>(spc_.dsp_register(r));
    std::memcpy(file.data() + 0x101C0, spc_.smp_ram() + 0xFFC0, 0x40);
    return file;
}

void SpcSongProvider::UploadApuData(const uint8_t* stream, size_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!engineLoaded_) {
        return;
    }

    auto readPort = [&](int port) { return static_cast<uint8_t>(spc_.read_port(0, port)); };
    auto writePort = [&](int port, uint8_t value) { spc_.write_port(0, port, value); };
    lastUploadSamples_ = 0;
    auto step = [&]() {
        spc_.skip(kStepSamples);
        lastUploadSamples_ += kStepSamples;
    };
    // ROUTINE_SMAS_HandleSPCUploads' `CMP $2140 / BNE` spin, bounded.
    auto waitForPort0 = [&](uint8_t value) {
        for (int i = 0; i < kMaxStepsPerWait; ++i) {
            if (readPort(0) == value) {
                return true;
            }
            step();
        }
        return false;
    };

    // `LDA #$BBAA / CMP $2140 / BNE`: wait for the receiver's ready signal
    // (Engine.asm CODE_0FD2 writes $AA to port 0 and $BB to port 1).
    bool ready = false;
    for (int i = 0; i < kMaxStepsPerWait; ++i) {
        if (readPort(0) == 0xAA && readPort(1) == 0xBB) {
            ready = true;
            break;
        }
        step();
    }
    if (!ready) {
        return;
    }

    size_t pos = 0;
    uint8_t command = 0xCC; // the first block header's command byte
    for (;;) {
        if (pos + 4 > size) {
            return; // malformed stream: no terminator
        }
        uint16_t blockSize = static_cast<uint16_t>(stream[pos] | (stream[pos + 1] << 8));
        uint16_t dest = static_cast<uint16_t>(stream[pos + 2] | (stream[pos + 3] << 8));
        pos += 4;

        // CODE_008C37: dest -> ports 2/3, "has data" flag -> port 1,
        // command -> port 0, then wait for the engine to echo the command.
        writePort(2, static_cast<uint8_t>(dest & 0xFF));
        writePort(3, static_cast<uint8_t>(dest >> 8));
        writePort(1, blockSize >= 1 ? 1 : 0);
        writePort(0, command);
        if (!waitForPort0(command)) {
            return;
        }
        if (blockSize == 0) {
            break; // terminator. dest is a jump address the IPL would take;
                   // the engine's resident receiver ignores it and simply
                   // returns to the engine proper (Engine.asm CODE_1005).
        }
        if (pos + blockSize > size) {
            return;
        }

        // CODE_008C11/CODE_008C19: data byte -> port 1, running index ->
        // port 0. The first byte goes out immediately (the command ack
        // above covers it); every later byte first waits for the previous
        // index's echo.
        uint8_t index = 0;
        for (uint16_t i = 0; i < blockSize; ++i) {
            if (i != 0) {
                if (!waitForPort0(index)) {
                    return;
                }
                ++index;
            }
            writePort(1, stream[pos + i]);
            writePort(0, index);
        }
        pos += blockSize;
        // CODE_008C2E: wait for the last index's echo, then pick the next
        // header's command byte. The original's `ADC #$03` runs with the
        // carry the preceding equal-CMP left set, so it's really +4; the
        // receiver just needs a byte that reads as "past the last index"
        // in 8-bit signed terms (CODE_0FFE's BPL) and the CPU needs it
        // nonzero (`BEQ` retry).
        if (!waitForPort0(index)) {
            return;
        }
        command = static_cast<uint8_t>(index + 4);
        while (command == 0) {
            command = static_cast<uint8_t>(command + 4);
        }
    }

    // `STZ $2140..$2143`: leave the ports idle for the engine's normal
    // command polling.
    for (int port = 0; port < 4; ++port) {
        writePort(port, 0);
    }
}

namespace {
struct SpcState {
    std::vector<unsigned char> spc;
    bool engineLoaded;
    int nextSfxPortIndex;
    uint8_t lastMusicPort;
    uint8_t replacing; // (its core is not kept: a restore starts it again)
};
} // namespace

std::shared_ptr<void> SpcSongProvider::SaveState() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto state = std::make_shared<SpcState>();
    const auto* bytes = reinterpret_cast<const unsigned char*>(&spc_);
    state->spc.assign(bytes, bytes + sizeof(Snes_Spc));
    state->engineLoaded = engineLoaded_;
    state->nextSfxPortIndex = nextSfxPortIndex_;
    state->lastMusicPort = lastMusicPort_;
    state->replacing = replacing_;
    return state;
}

void SpcSongProvider::LoadState(const std::shared_ptr<void>& p) {
    if (!p) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const SpcState& state = *static_cast<const SpcState*>(p.get());
    if (state.spc.size() != sizeof(Snes_Spc)) return;
    std::memcpy(reinterpret_cast<unsigned char*>(&spc_), state.spc.data(), sizeof(Snes_Spc));
    engineLoaded_ = state.engineLoaded;
    nextSfxPortIndex_ = state.nextSfxPortIndex;
    lastMusicPort_ = state.lastMusicPort;
    StopReplacement();
    if (state.replacing && replacements_.count(state.replacing)) {
        StartReplacement(state.replacing);
        songSeen_ = true; // (the engine is well into the song)
    }
}

} // namespace Soup::Audio
