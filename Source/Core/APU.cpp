#include "Core/APU.h"

#include "Core/Bus.h"
#include "Core/SilentSongProvider.h"

namespace Soup {

APU::APU() : songProvider_(std::make_unique<Audio::SilentSongProvider>()) {}

APU::~APU() = default;

void APU::SetSongProvider(std::unique_ptr<Audio::ISongProvider> provider) {
    songProvider_ = std::move(provider);
}

void APU::AttachToBus(Bus& bus) {
    // Machine snapshots (Bus::TakeSnapshot): the CPU's side of the ports
    // and the sound engine's whole state (ISongProvider::SaveState).
    struct State {
        std::array<uint8_t, 4> ports;
        std::shared_ptr<void> engine;
    };
    bus.AddSnapshotParticipant(
        [this] { return std::static_pointer_cast<void>(std::make_shared<State>(State{ports_, songProvider_->SaveState()})); },
        [this](const std::shared_ptr<void>& p) {
            const State& s = *static_cast<const State*>(p.get());
            ports_ = s.ports;
            songProvider_->LoadState(s.engine);
        });
    bus.MapRegister(0x2140, 0x2143, [this](uint16_t offset) -> uint8_t {
        int port = offset - 0x2140;
        if (songProvider_->EmulatesPorts()) {
            return songProvider_->ReadPort(port); // what the emulated engine wrote back
        }
        return ports_[port]; // no engine: echo the CPU's own last write
    }, [this](uint16_t offset, uint8_t value) {
        int port = offset - 0x2140;
        ports_[port] = value;
        if (songProvider_->EmulatesPorts()) {
            songProvider_->WritePort(port, value); // every byte, 0 included
            return;
        }
        if (value == 0) {
            return; // 0 = no new command on every port, per the verified protocol
        }
        if (port == 2) {
            songProvider_->PlayMusic(value);
        } else {
            songProvider_->PlaySoundEffect(value);
        }
    });
}

} // namespace Soup
