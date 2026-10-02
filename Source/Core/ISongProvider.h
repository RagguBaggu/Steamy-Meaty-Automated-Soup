#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace Soup::Audio {

// Resolves a song/SFX ID -- the original N-SPC identifier, stable across
// resource packs (see docs/ARCHITECTURE.md's "Audio strategy") -- to actual
// playback. The default implementation is meant to be a black-box SPC700+
// DSP core playing the original engine note-for-note; alternate providers
// (tracker modules, streamed OGG/MP3) can be selected per song ID by a
// resource pack later without touching ported gameplay code.
//
// The two-method split (music vs. SFX) mirrors SMAS's own verified
// CPU-side convention, not a guess: ROUTINE_SMAS_PlaySoundEffectsAndMusic
// (Routine_Macros_SMAS.asm, called once per frame from the VBlank handler)
// separately tracks one pending music command (RAM_SMAS_Global_MusicCh1)
// and three pending SFX commands (SoundCh1-3, one per hardware APU port so
// up to 3 simultaneous SFX can be queued in one frame without clobbering
// each other) -- see Core/APU.h. The 3-way SFX channel split is purely a
// hardware/CPU-timing artifact of that queuing, not something a black-box
// backend needs to know about, so it's collapsed to one PlaySoundEffect
// call here.
class ISongProvider {
public:
    virtual ~ISongProvider() = default;

    // Machine snapshots (Soup::Bus::TakeSnapshot): the engine's whole state,
    // restored into this same provider. A provider with no state of its own
    // saves nothing.
    virtual std::shared_ptr<void> SaveState() { return nullptr; }
    virtual void LoadState(const std::shared_ptr<void>& /*state*/) {}

    // Starts playing music track `id`, replacing whatever music was
    // previously playing. IDs >= 0xF0 (!Define_SMB1_LevelMusic_
    // StopMusicCommand and above, per SMB1/Misc_Defines_SMB1.asm) are
    // control codes rather than real tracks -- 0xF0 itself means "stop
    // music" -- the original engine's own dispatch table already treats
    // them specially, so a backend that runs the real engine binary needs
    // no extra handling, but an alternate (non-SPC700) provider does.
    virtual void PlayMusic(uint8_t id) = 0;

    // Triggers one-shot sound effect `id`; doesn't affect current music
    // and can overlap with other sound effects.
    virtual void PlaySoundEffect(uint8_t id) = 0;

    // Stops all playback and returns the backend to its freshly-booted
    // state -- the console's power-on equivalent. Games::SMAS::Boot calls
    // this from InitializeMostRAMAndUploadSPCEngine, where the original
    // streams the sound engine into APU RAM, so a debug restart of the
    // shell also restarts the sound engine from scratch.
    virtual void StopAll() = 0;

    // Renders `frameCount` interleaved stereo frames (16-bit signed PCM,
    // L then R per frame) into `out` at `sampleRateHz`, mixing in whatever
    // is currently playing. The platform layer (Source/Platform/main.cpp)
    // calls this once per emulated game frame, in lockstep with the game,
    // for that frame's worth of samples (32000 Hz / 60.0988 Hz ~= 532.5 of
    // them) -- so a port write made during frame N is heard in frame N's
    // audio, exactly like real hardware -- and hands the result to an
    // SDL audio stream, which handles the resampling/buffering to the
    // device. Implementations must be fast and must not block.
    virtual void RenderAudio(int16_t* out, size_t frameCount, int sampleRateHz) = 0;

    // --- Raw hardware-port emulation (optional) ---
    //
    // A provider that runs the real SPC700 engine binary can take over the
    // four $2140-$2143 CPU<->APU ports wholesale. When EmulatesPorts()
    // returns true, Soup::APU forwards EVERY CPU write to WritePort --
    // including the 0 "no command" byte, which the real engine genuinely
    // needs to see: it triggers on port *changes* (Engine.asm CODE_05E7/
    // CODE_05ED compare each port against its last-seen value), so the
    // same SFX twice in a row only works because the CPU zeroes the port
    // in between -- and answers every CPU read from ReadPort, which on
    // hardware returns what the APU wrote to its side of the port (the
    // engine echoes each accepted command back; ROUTINE_SMAS_
    // PlaySoundEffectsAndMusic polls that echo to decide when to clear).
    // When false (the default), APU decodes writes itself into PlayMusic/
    // PlaySoundEffect and echoes the CPU's own last write back on reads.
    virtual bool EmulatesPorts() const { return false; }
    virtual void WritePort(int /*port*/, uint8_t /*value*/) {}
    virtual uint8_t ReadPort(int /*port*/) { return 0; }

    // The CPU side of the SPC700 upload protocol (ROUTINE_SMAS_
    // HandleSPCUploads): streams `stream` -- in the ROM's own upload-block
    // wire format (repeated {u16 size, u16 dest, size bytes}, terminated
    // by a size-0 block; see Tools/ExtractAudio) -- into APU RAM, exactly
    // the way real hardware does it, byte-acknowledged over the ports.
    // SMAS uses this mid-title-screen to swap the sample bank between the
    // character-chatter voice clips and the real instruments. The caller
    // has already put the engine into receive mode (port 1 = $FF, ports
    // 0/2/3 = 0) exactly as the original does before calling. Providers
    // that don't run the real engine ignore it.
    virtual void UploadApuData(const uint8_t* /*stream*/, size_t /*size*/) {}

    // How long the last UploadApuData took on the emulated APU, in seconds
    // -- the time the console's CPU sits in the handshake with NMIs off. A
    // caller whose screen shows something during that wait (SMB3's "MARIO
    // START!" loading screen) idles that many frames; 0 when the provider
    // doesn't run the real engine.
    virtual double LastUploadSeconds() const { return 0.0; }

    // Replaced songs (docs/EDITOR_PLAN.md §8, E4): the running game's song
    // IDs mapped to recordings that play in their place -- each a whole .spc
    // file (a recording of a running sound driver, which plays by itself),
    // with a start trim, a volume, and for SMB1/SMBLL a "hurry" version for
    // when time runs low. SpcSongProvider plays them on a second core; a
    // provider without one ignores them. Empty: nothing replaced.
    struct SongReplacement {
        std::shared_ptr<const std::vector<uint8_t>> spc;
        std::shared_ptr<const std::vector<uint8_t>> hurrySpc; // or none: the normal one plays on
        int trimSamples = 0; // 32 kHz sample frames skipped at its start
        float volume = 1.0f;
        bool operator==(const SongReplacement&) const = default;
    };
    virtual void SetReplacements(std::map<uint8_t, SongReplacement> /*bySong*/) {}
};

} // namespace Soup::Audio
