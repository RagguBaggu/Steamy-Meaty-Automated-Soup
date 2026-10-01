#include "Core/SpcSongProvider.h"

#include <algorithm>
#include <cstring>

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
}

void SpcSongProvider::WritePort(int port, uint8_t value) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (engineLoaded_) {
        spc_.write_port(0, port, value);
    }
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
    if (muted_ == Muted::Nothing) {
        spc_.play(static_cast<int>(frameCount) * 2, out);
        return;
    }
    // The music muted: before each slice, every voice but the ones the
    // engine's sound effects own (SetMuted) -- or only those.
    for (size_t done = 0; done < frameCount;) {
        const size_t slice = std::min<size_t>(kMuteSliceSamples, frameCount - done);
        const int effects = spc_.smp_ram()[kSfxVoicesAddress];
        spc_.mute_voices(muted_ == Muted::Music ? ~effects & 0xFF : effects);
        spc_.play(static_cast<int>(slice) * 2, out + done * 2);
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
};
} // namespace

std::shared_ptr<void> SpcSongProvider::SaveState() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto state = std::make_shared<SpcState>();
    const auto* bytes = reinterpret_cast<const unsigned char*>(&spc_);
    state->spc.assign(bytes, bytes + sizeof(Snes_Spc));
    state->engineLoaded = engineLoaded_;
    state->nextSfxPortIndex = nextSfxPortIndex_;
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
}

} // namespace Soup::Audio
