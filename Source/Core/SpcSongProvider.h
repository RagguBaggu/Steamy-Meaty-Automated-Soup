#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "Core/ISongProvider.h"
#include "Snes_Spc.h"

namespace Soup::Audio {

// The default backend: a real SPC700+DSP core (see ThirdParty/snes_spc/
// README.md) running the actual original sound engine binary, driven the
// same way real hardware's $2140-$2143 ports work (see Core/APU.h and the
// smas_apu_comm_protocol memory note) -- so this plays the original music/
// SFX note-for-note, echo and all, rather than reimplementing the sound
// engine. EmulatesPorts() is true: every CPU port write/read goes straight
// to the emulated ports (Snes_Spc::write_port/read_port), no decoding.
//
// Until LoadEngine() is called with a real extracted engine image
// (Tools/ExtractAudio's SMAS_SPCEngine.bin, loaded by Source/Platform/
// main.cpp), this renders silence, same as SilentSongProvider.
class SpcSongProvider : public ISongProvider {
public:
    SpcSongProvider();

    // Loads a raw SPC700 RAM image (the original engine binary + music
    // bank + BRR samples, exactly as they'd sit in real APU RAM once the
    // console's boot upload has finished) at address 0, and points the
    // CPU at `entryPoint` to begin execution there. The image is retained
    // so StopAll() can "power-cycle" back to it.
    //
    // Real hardware reaches this same state through the universal SPC700
    // IPL boot handshake (ROUTINE_SMAS_HandleSPCUploads in the
    // disassembly, driven by SMAS_UploadSMASSPCEngine_Main); this pokes
    // the end result directly via Snes_Spc's smp_ram()/smp_regs()
    // accessors instead, since Snes_Spc has no IPL ROM image to run
    // (Snes_Spc::init() already establishes a safe power-on default
    // without one). The engine does its own full hardware init on startup,
    // so nothing the IPL would have left behind is needed. The LATER
    // mid-game uploads (sample-bank swaps) don't need the IPL at all --
    // the engine has its own resident receiver -- so those DO run the real
    // handshake; see UploadApuData.
    //
    // `size` must fit within the SPC700's 64KB address space.
    bool LoadEngine(const uint8_t* ramImage, size_t size, uint16_t entryPoint);

    // Convenience entry points for callers that don't speak the port
    // protocol themselves (the debug panel): each is a single raw port
    // write with no follow-up 0, so the real engine will ignore the same
    // id sent twice in a row. Ported game code goes through the ports.
    void PlayMusic(uint8_t id) override;
    void PlaySoundEffect(uint8_t id) override;

    // Power cycle: resets the core and reloads the retained LoadEngine
    // image, restarting the engine from its entry point.
    void StopAll() override;
    void RenderAudio(int16_t* out, size_t frameCount, int sampleRateHz) override;

    bool EmulatesPorts() const override { return true; }
    void WritePort(int port, uint8_t value) override;
    uint8_t ReadPort(int port) override;

    // Runs ROUTINE_SMAS_HandleSPCUploads' handshake against the emulated
    // engine's own resident receiver (Engine.asm CODE_0768/CODE_0FD2,
    // entered when the CPU writes $FF to port 1): waits for its $AA/$BB
    // ready signal, then sends each block header (dest to ports 2/3, a
    // "more data" flag to port 1, a command byte to port 0) and each data
    // byte (data to port 1, running index to port 0), waiting for the
    // engine to echo every index back before sending the next, until the
    // size-0 terminator block. The emulated SPC700 is stepped in 32-clock
    // slivers between polls, its audio discarded: on the console the CPU
    // sits in this loop with NMIs off for ~50 frames (state $0A of the
    // title screen, per the Mesen trace), so nothing else advances there
    // either -- this port simply doesn't emit those frames of silence,
    // keeping its video and audio timelines consistent with each other.
    // A caller whose screen shows something meanwhile (SMB3's loading
    // letters) spends LastUploadSeconds() in frames itself.
    // Bounded: gives up (leaving APU RAM partially written) if the engine
    // stops responding, rather than hanging the host.
    void UploadApuData(const uint8_t* stream, size_t size) override;
    // The emulated time the last upload's handshake ran for: its skip()
    // steps counted, in Snes_Spc's samples (left and right counted apart,
    // 16 clocks each, so 2 * sample_rate a second).
    // Machine snapshots: the Snes_Spc object's bytes (its RAM, registers
    // and DSP, whose only pointers point into itself -- so they are valid
    // again once restored into this same object; the vendored core leaves
    // out blargg's own copy_state) and the provider's round-robin.
    std::shared_ptr<void> SaveState() override;
    void LoadState(const std::shared_ptr<void>& state) override;
    double LastUploadSeconds() const override {
        return static_cast<double>(lastUploadSamples_) / (2.0 * Snes_Spc::sample_rate);
    }

    // The engine's music silenced, its sound effects not (docs/EDITOR_PLAN.md
    // §8, E4): while on, every voice the engine's sound effects do not own
    // right now is muted, a slice at a time (kMuteSliceSamples), so a
    // replacement track can play beside it on another core. The engine
    // itself runs exactly as before -- it still "plays" its song, and every
    // echo the game waits on is its own. The voices sound effects own are
    // the engine's own bookkeeping, kSfxVoicesAddress (Engine.asm: each
    // sound-effect stream sets its voice's bit there, 4-7, as it starts and
    // clears it as it ends; CODE_0607, the music's note-on, keys no voice
    // whose bit is set).
    static constexpr uint16_t kSfxVoicesAddress = 0x001A;
    static constexpr int kMuteSliceSamples = 32; // 1 ms at 32 kHz
    // (Or the other way round, the sound effects muted and the music not --
    // for checks: the two together are the whole mix.)
    enum class Muted : uint8_t { Nothing, Music, SoundEffects };
    void SetMuted(Muted muted);
    void SetMusicMuted(bool muted) { SetMuted(muted ? Muted::Music : Muted::Nothing); }
    Muted MutedPart() const { return muted_; }
    // A byte of the sound chip's RAM, for checks.
    uint8_t PeekRam(uint16_t address);
    // The engine as it stands, as an .spc file (v0.30, no ID666 tag): its
    // RAM, CPU and DSP registers, and the port values it reads (the last
    // written to each). Loaded into another core, it plays on from here by
    // itself, as a ripped .spc does.
    std::vector<uint8_t> ExportSpc();

    // Replaced songs (docs/EDITOR_PLAN.md §8, E4 step 2). While one of the
    // engine's songs that has a replacement plays, the engine's music is
    // muted (as SetMuted(Muted::Music)) and a second core plays the
    // replacement -- an .spc file, a recording of a running sound driver
    // that plays by itself -- mixed in. It starts when the music port
    // carries that song's command, as the engine sees a command (a change
    // of the port's value, not 0), and stops on any other song, on $F0 (the
    // engine's "stop"), or when the engine's song ends ($06 clear). Its
    // volume follows the engine's volume commands, not the song's own volume
    // changes: ducked by $F1 (the master volume $59 set to $70, what it was
    // kept at $03F1) as $59 against $03F1, until $F2 puts it back; and
    // fading (the other $80+ commands: $03CA counting) as $59 against what it
    // was when the fade began. Commands $01-$18 are songs
    // (Engine.asm CODE_07E7); the map is keyed by the running game's song
    // IDs, so whoever knows the game and level sets it. The hurry (port 0's
    // $7F, as $FF from SMB1/SMBLL: CODE_101E, a faster tempo and the warning
    // jingle): with a hurry version, the replacement is silent until the
    // warning is over -- its voice gone from $1A -- and then plays it. With
    // none, a replacement whose driver hurries itself is sent the same
    // command and hurries as it would in its own game, its own copy of the
    // warning muted by its own sound-effect voices: this engine (a track of
    // the catalogue, or any rip of SMAS's music -- the engine's code in its
    // RAM; its voices at $1A), or SMW's family (SMW's own engine and
    // AddmusicK, most of SMW Central's music: tried on a scratch core as the
    // replacement starts -- the hurry sets $0387, SMW's tempo increase, to
    // $0A and takes a voice at $1D, SMW's sound-effect voices). Any other
    // plays on at its own speed.
    enum class Driver : uint8_t { Other, Smas, Smw };
    void SetReplacements(std::map<uint8_t, SongReplacement> bySong) override;
    bool ReplacementInHurry() const { return hurry_; }
    Driver ReplacementDriver() const { return secondDriver_; }
    static constexpr uint16_t kSmwSfxVoicesAddress = 0x001D;   // SMW/AddmusicK: the voices its sound effects own
    static constexpr uint16_t kSmwTempoIncreaseAddress = 0x0387;
    // A byte of the replacement core's RAM (0 with none), for checks.
    uint8_t PeekReplacementRam(uint16_t address);
    uint8_t ReplacingSong() const { return replacing_; } // the song being replaced, or 0
    // The .spc replacing it, or null.
    std::shared_ptr<const std::vector<uint8_t>> ReplacementSpc() const {
        return replacing_ ? replacements_.at(replacing_).spc : nullptr;
    }
    float ReplacementGain() const { return replacementGain_; }
    static constexpr uint16_t kSongPlayingAddress = 0x0006;  // $06: nonzero while a song plays
    static constexpr uint16_t kMasterVolumeAddress = 0x0059; // $59
    static constexpr uint16_t kDuckedFromAddress = 0x03F1;   // $59 before $F1's duck, 0 when not ducked
    static constexpr uint16_t kFadeTimerAddress = 0x03CA;    // nonzero while the engine fades the music out

private:
    void ResetToBootImage();

    // Guards every access to spc_ -- Snes_Spc itself has no internal
    // thread safety. Everything currently runs on the main thread (the
    // platform layer renders in lockstep with the game), but the
    // interface still permits a real-time-callback caller.
    std::mutex mutex_;
    Snes_Spc spc_;
    bool engineLoaded_ = false;

    std::vector<uint8_t> bootImage_; // retained LoadEngine image, for StopAll
    uint16_t bootEntryPoint_ = 0;

    // PlaySoundEffect round-robins across the 3 real SFX ports ($2140/
    // $2141/$2143) so up to 3 simultaneous requests don't overwrite each
    // other -- see .cpp.
    int nextSfxPortIndex_ = 0;

    int lastUploadSamples_ = 0; // see LastUploadSeconds
    Muted muted_ = Muted::Nothing; // see SetMuted

    // The second core (SetReplacements).
    void MusicCommand(uint8_t command);
    void HurryCommand(uint8_t value);
    void StartReplacement(uint8_t song);
    void StopReplacement();
    std::map<uint8_t, SongReplacement> replacements_;
    std::unique_ptr<Snes_Spc> second_;
    uint8_t lastMusicPort_ = 0;   // the music port's value, as the engine compares a new one
    uint8_t lastPorts_[4] = {};   // every port's last written value (ExportSpc)
    uint8_t replacing_ = 0;
    bool songSeen_ = false;       // the engine has started the replaced song ($06 set)
    uint8_t fadeFrom_ = 0;        // $59 as the engine's fade began, 0 when not fading
    float replacementGain_ = 0.0f;
    bool hurryPending_ = false;   // the warning playing: the replacement silent
    bool hurryWarned_ = false;    // ... its voice seen in $1A
    int hurryWait_ = 0;           // slices waited (a bound, if no voice shows)
    bool hurry_ = false;          // the hurry version (or the normal one, sped up or not) playing
    Driver secondDriver_ = Driver::Other; // the replacement's driver, as far as its hurry goes
    std::vector<int16_t> mix_;
};

} // namespace Soup::Audio
