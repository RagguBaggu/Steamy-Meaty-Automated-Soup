#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Soup {

// A run of bytes laid over the ROM image at a LoROM address (Bus::SetRomPatches).
struct RomPatch {
    uint32_t address = 0;
    std::vector<uint8_t> bytes;
};

// The ROM-patch layers (Bus::SetRomPatchLayer), each set and cleared by its
// own owner and laid over the image in this order.
enum class RomLayer : uint8_t {
    Map,      // a content pack's active SMB3 map (docs/EDITOR_PLAN.md §3)
    Level,    // a content pack's SMB2 level: its rows of the area tables (E8)
    Graphics, // a content pack's reskin of the level being played (E6)
    Count
};

// Emulates the SNES CPU's 24-bit address bus for a LoROM cartridge: WRAM,
// ROM, cartridge SRAM, and a hook point hardware modules (PPU, APU comm,
// DMA/HDMA, input) register themselves against instead of the bus knowing
// about any of them. Ported game code reads/writes through this the same
// way the original 65816 code addressed hardware registers and RAM.
class Bus {
public:
    static constexpr size_t kWRAMSize = 0x20000; // 128 KB, banks $7E-$7F

    using RegisterRead = std::function<uint8_t(uint16_t offset)>;
    using RegisterWrite = std::function<void(uint16_t offset, uint8_t value)>;

    // Maps the CPU-side I/O the bus itself owns, because it lives next to
    // WRAM and the CPU rather than in any PPU/APU module:
    //  * $2180-$2183, the WRAM port: WMDATA reads/writes WRAM at the 17-bit
    //    address in WMADD and then increments it. Games DMA ROM data into
    //    WRAM through it (SMB3's DMADataBlockToRAM).
    //  * $4202-$4206 / $4214-$4217, the multiply/divide unit: writing
    //    WRMPYB starts an unsigned 8x8 multiply (RDMPY = A * B, RDDIV = B),
    //    writing WRDIVB a 16/8 divide (RDDIV = quotient, RDMPY =
    //    remainder; dividing by zero gives $FFFF and the dividend). The
    //    hardware takes 8 or 16 cycles; ported code already waits them out,
    //    so results are ready at once.
    Bus();
    // Its own registers capture `this`, so a copy would write to the original.
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;

    uint8_t Read8(uint32_t address) const;
    void Write8(uint32_t address, uint8_t value);

    // Low byte at `address`, high byte at `address+1` within the same bank
    // (matches 65816 direct/absolute addressing, which never carries into
    // the bank byte on a 16-bit wraparound).
    uint16_t Read16(uint32_t address) const;
    void Write16(uint32_t address, uint16_t value);

    // The 128 KB of WRAM itself, index 0 = $7E:0000 (so $00-$1FFF, the
    // low-WRAM mirror, is indices 0-$1FFF). For code that keeps its RAM
    // variables as views onto WRAM (SMB1/SMBLL's Game.h) rather than
    // going through Read8/Write8; the pointer is stable for the Bus's
    // lifetime. Each game takes it once, in its constructor.
    uint8_t* Wram() { return wram_.data(); }

    // The ROM address space is SPARSE: this port never loads a whole
    // cartridge image. Instead the asset pipeline (Source/Assets) maps each
    // extracted blob back in at the SNES address it came from, so ported
    // code can read a data table exactly as `LDA.l table,x` did and DMA can
    // take real ROM source addresses -- while anything not extracted reads
    // as open-bus $FF. `size` bytes starting at LoROM address `snesAddress`
    // (contiguous in ROM-file order, i.e. a blob may span a bank boundary
    // the way the original file does).
    static constexpr size_t kROMSize = 0x400000; // 4 MB LoROM: bank $7F's last byte lands at index 0x3FFFFF
    static size_t ROMIndex(uint32_t snesAddress); // LoROM address -> flat ROM-file/index offset
    void MapROMRegion(uint32_t snesAddress, const uint8_t* data, size_t size);
    // Everything `other` has mapped, for a second machine running the same
    // cartridge (a guest game's engine, Games/Guest). A copy: 4 MB.
    void CopyRomFrom(const Bus& other) { rom_ = other.rom_; }

    // A patched view of the ROM, for an enhancement that changes data the
    // cartridge's code reads (a content pack's active map, docs/EDITOR_PLAN.md
    // §3; a pack's reskin of a level, E6): reads see the image with every
    // layer's patches laid over it, while the image itself -- what
    // MapROMRegion fills and CopyRomFrom copies -- never changes, so
    // clearing the layers is the whole of putting the cartridge back. A
    // layer is replaced whole by its owner and leaves the others alone;
    // mapping a region keeps the layers over it. No layer set, the default,
    // and reads see the image as mapped.
    // `tag` is the owner's name for what it set (its own pointer, say), read
    // back by RomLayerTag: whether the layer still holds what it put there.
    void SetRomPatchLayer(RomLayer layer, const std::vector<RomPatch>& patches, const void* tag = nullptr);
    void ClearRomPatchLayer(RomLayer layer);
    bool RomLayerSet(RomLayer layer) const { return layerSet_[static_cast<size_t>(layer)]; }
    const void* RomLayerTag(RomLayer layer) const { return layerTag_[static_cast<size_t>(layer)]; }
    // The map layer's (the SMB3 map overlay's own calls).
    void SetRomPatches(const std::vector<RomPatch>& patches) { SetRomPatchLayer(RomLayer::Map, patches); }
    void ClearRomPatches() { ClearRomPatchLayer(RomLayer::Map); }
    // Whether any layer is set.
    bool RomPatched() const { return romView_ != &rom_; }
    // The image's own byte at a LoROM address, whatever the layers say ($FF
    // where nothing is mapped).
    uint8_t RomImageByte(uint32_t snesAddress) const {
        const size_t index = ROMIndex(snesAddress);
        return index < rom_.size() ? rom_[index] : 0xFF;
    }

    void AllocateSRAM(size_t sizeBytes);

    // Raw access to the SRAM image, for whole-image persistence (a game
    // module's own save-file packaging, a debugger, ...) rather than one
    // byte at a time via Read8/Write8. Empty/null if AllocateSRAM was
    // never called.
    size_t SRAMSize() const { return sram_.size(); }
    const uint8_t* SRAMData() const { return sram_.data(); }
    uint8_t* SRAMData() { return sram_.data(); }

    // Registers a handler for hardware register offsets [start, end], both
    // inclusive. Offsets are bank-relative (e.g. 0x2100 for INIDISP) since
    // the SNES mirrors the register area at the same offset in every bank
    // that exposes it ($00-$3F and $80-$BF). Unclaimed offsets read as 0
    // and ignore writes until a module (PPU, DMA, input, ...) maps them.
    void MapRegister(uint16_t start, uint16_t end, RegisterRead onRead, RegisterWrite onWrite);

    // --- Machine snapshots: not the SNES's -----------------------------
    // The randomizer's levels from other games (docs/RANDOMIZER_PLAN.md
    // §4.4) freeze one game while another plays a level, then put the first
    // back exactly as it was. A snapshot is WRAM, SRAM, the bus's own
    // registers and the state of every component attached to the bus; each
    // registers how to save and restore itself in its AttachToBus (the PPU,
    // HDMA, the IRQ timer, the APU and its sound engine). A component's
    // state is restored into the same object it was saved from.
    using SaveState = std::function<std::shared_ptr<void>()>;
    using LoadState = std::function<void(const std::shared_ptr<void>&)>;
    void AddSnapshotParticipant(SaveState save, LoadState load);
    struct Snapshot {
        std::vector<uint8_t> wram, sram;
        uint32_t wmadd = 0;
        uint8_t wrmpya = 0;
        uint16_t wrdiv = 0, rddiv = 0, rdmpy = 0;
        std::vector<std::shared_ptr<void>> parts; // one per participant, in order
    };
    Snapshot TakeSnapshot() const;
    void RestoreSnapshot(const Snapshot& snapshot);

private:
    enum class Region { WRAM, ROM, SRAM, Register };

    struct RegisterRange {
        uint16_t start;
        uint16_t end;
        RegisterRead read;
        RegisterWrite write;
    };

    Region Decode(uint32_t address, size_t& indexOut) const;
    static uint32_t AddWithinBank(uint32_t address, uint16_t delta);

    std::array<uint8_t, kWRAMSize> wram_{};
    std::vector<uint8_t> rom_;
    std::vector<uint8_t> romPatched_;           // rom_ with the layers over it
    const std::vector<uint8_t>* romView_ = &rom_; // what reads see
    std::array<std::vector<RomPatch>, static_cast<size_t>(RomLayer::Count)> layers_;
    std::array<bool, static_cast<size_t>(RomLayer::Count)> layerSet_{};
    std::array<const void*, static_cast<size_t>(RomLayer::Count)> layerTag_{};
    void RebuildRomView();
    void LayPatches(size_t from, size_t to); // the layers' bytes at ROM indexes [from, to), over romPatched_
    std::vector<uint8_t> sram_;
    std::vector<RegisterRange> registers_;

    // The bus's own CPU-side registers (see the constructor).
    uint32_t wmadd_ = 0;        // $2181-$2183, 17 bits
    uint8_t wrmpya_ = 0xFF;     // $4202
    uint16_t wrdiv_ = 0xFFFF;   // $4204-$4205
    uint16_t rddiv_ = 0;        // $4214-$4215
    uint16_t rdmpy_ = 0;        // $4216-$4217

    struct Participant {
        SaveState save;
        LoadState load;
    };
    std::vector<Participant> participants_;
};

} // namespace Soup
