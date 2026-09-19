#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "Core/ISongProvider.h"

namespace Soup {

class Bus;

// The SNES CPU<->APU communication ports ($2140-$2143). Real hardware has
// an actual SPC700 sitting on the other end of these; this port instead
// treats the whole APU as a black box behind Soup::Audio::ISongProvider
// (see docs/ARCHITECTURE.md's "Audio strategy").
//
// Port-to-meaning mapping is verified, not guessed, from SMAS's own
// runtime sound-queue routine (ROUTINE_SMAS_PlaySoundEffectsAndMusic,
// Routine_Macros_SMAS.asm, run once per frame from the VBlank handler):
// it tracks one pending music command (RAM_SMAS_Global_MusicCh1, flushed
// to port $2142) and three pending SFX commands (SoundCh1/2/3, flushed to
// ports $2140/$2141/$2143 respectively -- three independent slots purely
// so up to 3 simultaneous SFX can be queued in one frame without
// overwriting each other before the APU picks them up). A byte of 0 means
// "no new command" on every port.
//
// Two modes, chosen by the active provider's EmulatesPorts():
// - Real engine (Soup::Audio::SpcSongProvider): every CPU write -- 0
//   included, since the engine triggers on port *changes* -- is forwarded
//   to the provider's emulated ports, and every CPU read returns what the
//   emulated engine wrote back on its side (the command echo that
//   PlaySoundEffectsAndMusic's ack check polls). Faithful to hardware.
// - Anything else (SilentSongProvider, future tracker/streaming
//   providers): this class decodes writes itself -- any nonzero byte to
//   $2142 is a PlayMusic request, to $2140/$2141/$2143 a PlaySoundEffect
//   request -- and echoes the CPU's own last write back on reads, so the
//   translated ack check still sees its command "accepted" and clears it.
//
// The one-time SPC700 IPL boot upload (SMAS_UploadSMASSPCEngine_Main ->
// ROUTINE_SMAS_HandleSPCUploads at power-on) isn't replayed: the boot
// image goes straight into emulated APU RAM (SpcSongProvider::LoadEngine;
// Boot::InitializeMostRAMAndUploadSPCEngine calls StopAll() to restart it).
// The mid-game re-uploads that swap sample banks DO run the real
// handshake -- see ISongProvider::UploadApuData.
class APU {
public:
    APU();
    ~APU();

    void AttachToBus(Bus& bus);

    // Takes ownership of the active song provider (defaults to a
    // Soup::Audio::SilentSongProvider until a real backend exists).
    void SetSongProvider(std::unique_ptr<Audio::ISongProvider> provider);
    Audio::ISongProvider& SongProvider() { return *songProvider_; }

private:
    std::array<uint8_t, 4> ports_{}; // $2140-$2143

    std::unique_ptr<Audio::ISongProvider> songProvider_;
};

} // namespace Soup
