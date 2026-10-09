#pragma once

// The register-level translation base for SMB2U's data decoders (M2): the
// level decoder (LevelLoad.cpp) and the Layer 2 background decoder
// (Layer2Decode.cpp). Their routines pass values in A, X, Y and the carry
// far more than in RAM and fall into and branch across each other freely,
// so a decoder class derives from this, keeps the 65816's registers as
// members, and each routine reads like its listing, line for line, with
// `goto` for the branches.
//
// Carry is kept exact on every ADC/SBC/CMP/shift (the Adc/Sbc/Cmp/Asl/...
// helpers); N and Z are written out at the branch that tests them. A is
// 8-bit; `b` is the accumulator's high byte, for XBA and the few REP #$20
// stores (A16()/SetA16()). X and Y are 8-bit -- a 16-bit index stretch
// uses a local.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "Core/Bus.h"

namespace Games::SMB2U {

// The 65816's registers as the register-level units keep them: the 8-bit
// accumulator (and its high byte B), 8-bit X and Y, and the carry.
struct Regs {
    uint8_t a = 0, b = 0, x = 0, y = 0;
    bool c = false;
};

class RegisterMachine {
protected:
    // A unit with registers of its own (the M2 decoders: nothing they read
    // comes in from their caller)...
    RegisterMachine(Soup::Bus& bus, const char* unit) : RegisterMachine(bus, unit, nullptr) {}
    // ...or on a register file shared with other units (M3's level frame:
    // the player, the scroll, the draws and the sprites run one after
    // another, and each reads what the last left in A, X, Y and the carry).
    RegisterMachine(Soup::Bus& bus, const char* unit, Regs* shared)
        : bus_(bus), unit_(unit), regs_(shared ? shared : &own_), a(regs_->a), b(regs_->b), x(regs_->x),
          y(regs_->y), c(regs_->c) {}
    RegisterMachine(const RegisterMachine&) = delete;
    RegisterMachine& operator=(const RegisterMachine&) = delete;

    Soup::Bus& bus_;
    const char* unit_;

private:
    Regs own_;
    Regs* regs_;

protected:
    // The 65816's registers (8-bit accumulator and index registers).
    uint8_t &a, &b, &x, &y;
    bool& c;

    uint16_t A16() const { return static_cast<uint16_t>(a | (b << 8)); }
    void SetA16(uint16_t v) {
        a = static_cast<uint8_t>(v);
        b = static_cast<uint8_t>(v >> 8);
    }
    void Xba() {
        const uint8_t t = a;
        a = b;
        b = t;
    }

    // --- memory ---------------------------------------------------------
    uint8_t R8(uint32_t address) const { return bus_.Read8(address & 0xFFFFFF); }
    void W8(uint32_t address, uint8_t value) {
        if (writeWatch_) writeWatch_(writeWatchContext_, address & 0xFFFFFF);
        bus_.Write8(address & 0xFFFFFF, value);
    }
    // Not in the cartridge (the editor's object outlines, docs/EDITOR_PLAN.md
    // E8 step 3): told every address W8 writes, before it is written. Null in
    // play.
    using WriteWatch = void (*)(void* context, uint32_t address);
    void SetDebugWriteWatch(WriteWatch watch, void* context) {
        writeWatch_ = watch;
        writeWatchContext_ = context;
    }
    WriteWatch writeWatch_ = nullptr;
    void* writeWatchContext_ = nullptr;
    uint16_t R16(uint32_t address) const {
        return static_cast<uint16_t>(R8(address) | (R8(address + 1) << 8));
    }
    void W16(uint32_t address, uint16_t value) {
        W8(address, static_cast<uint8_t>(value));
        W8(address + 1, static_cast<uint8_t>(value >> 8));
    }
    // `[dp]` long pointer at a direct-page address (D = 0).
    uint32_t Long(uint8_t dp) const {
        return R8(dp) | (R8(static_cast<uint8_t>(dp + 1)) << 8) | (R8(static_cast<uint8_t>(dp + 2)) << 16);
    }
    // `LDA [dp],y` / `STA [dp],y`: the 24-bit sum carries into the bank.
    uint8_t LdaLong(uint8_t dp) const { return R8(Long(dp) + y); }
    void StaLong(uint8_t dp, uint8_t v) { W8(Long(dp) + y, v); }
    // `LDA [$01],y` -- the level buffer pointer, by far the most common.
    uint8_t Ld01() const { return LdaLong(0x01); }
    void St01(uint8_t v) { StaLong(0x01, v); }
    // `LDA (dp),y` with DB = $11: the 16-bit pointer plus Y, in bank $11,
    // carrying into the next bank as the CPU does. Not in the cartridge: a
    // content pack's SMB2 level has its level data in a bank of its own
    // (`dataBank`, Game::LevelDataBank); a pointer below $8000 is low WRAM
    // either way (a vase's copy at $1A00).
    uint8_t LdaInd(uint8_t dp) const {
        const uint16_t p = R16(dp);
        return R8(((static_cast<uint32_t>(p < 0x8000 ? 0x11 : dataBank) << 16) | p) + y);
    }
    uint8_t dataBank = 0x11;
    // `.w` absolute operand with DB = $11 (only data reads use this).
    static constexpr uint32_t Db(uint32_t label) { return label; }

    // --- ALU, carry-exact -----------------------------------------------
    void Adc(uint8_t v) {
        const unsigned r = a + v + (c ? 1 : 0);
        c = r > 0xFF;
        a = static_cast<uint8_t>(r);
    }
    void Sbc(uint8_t v) {
        const int r = a - v - (c ? 0 : 1);
        c = r >= 0;
        a = static_cast<uint8_t>(r);
    }
    // CMP/CPX/CPY: sets C; returns the difference for N/Z tests.
    uint8_t Cmp(uint8_t reg, uint8_t v) {
        c = reg >= v;
        return static_cast<uint8_t>(reg - v);
    }
    void Asl() { c = (a & 0x80) != 0; a = static_cast<uint8_t>(a << 1); }
    void Lsr() { c = (a & 0x01) != 0; a = static_cast<uint8_t>(a >> 1); }
    void Rol() {
        const bool out = (a & 0x80) != 0;
        a = static_cast<uint8_t>((a << 1) | (c ? 1 : 0));
        c = out;
    }
    void Ror() {
        const bool out = (a & 0x01) != 0;
        a = static_cast<uint8_t>((a >> 1) | (c ? 0x80 : 0));
        c = out;
    }
    // ASL/LSR/ROL on memory.
    uint8_t AslM(uint32_t addr) {
        uint8_t v = R8(addr);
        c = (v & 0x80) != 0;
        v = static_cast<uint8_t>(v << 1);
        W8(addr, v);
        return v;
    }
    uint8_t LsrM(uint32_t addr) {
        uint8_t v = R8(addr);
        c = (v & 0x01) != 0;
        v = static_cast<uint8_t>(v >> 1);
        W8(addr, v);
        return v;
    }
    uint8_t RolM(uint32_t addr) {
        uint8_t v = R8(addr);
        const bool out = (v & 0x80) != 0;
        v = static_cast<uint8_t>((v << 1) | (c ? 1 : 0));
        c = out;
        W8(addr, v);
        return v;
    }
    uint8_t RorM(uint32_t addr) {
        uint8_t v = R8(addr);
        const bool out = (v & 0x01) != 0;
        v = static_cast<uint8_t>((v >> 1) | (c ? 0x80 : 0));
        c = out;
        W8(addr, v);
        return v;
    }
    uint8_t Inc(uint32_t addr) {
        const uint8_t v = static_cast<uint8_t>(R8(addr) + 1);
        W8(addr, v);
        return v;
    }
    uint8_t Dec(uint32_t addr) {
        const uint8_t v = static_cast<uint8_t>(R8(addr) - 1);
        W8(addr, v);
        return v;
    }
    static bool Neg(uint8_t v) { return (v & 0x80) != 0; }

    // SMB2U_InitializeSelectedRAM_Entry2 = SMAS_InitializeSelectedRAM_Entry2
    // ($00868E's second entry; SMAS/Routine_Macros_SMAS.asm): fill Y:dest,
    // $00 bytes long, with the byte at $02 -- a B-to-A DMA out of the
    // multiplier's MPYL ($2134), with M7A = 1 and M7B = the fill byte.
    // Called with A 16-bit; register-level, like the cartridge.
    void InitializeSelectedRAM_Entry2(uint16_t dest) {
        W16(0x4302, dest);      // DMA[$00].SourceLo
        W8(0x4304, y);          // DMA[$00].SourceBank
        W16(0x4300, 0x3480);    // Parameters: B->A, B bus $2134
        W16(0x4305, R16(0x00)); // SizeLo
        y = 0x01;
        W8(0x211B, y);          // M7A low
        --y;
        W8(0x211B, y);          // M7A high
        y = R8(0x02);
        W8(0x211C, y);          // M7B
        y = 0x01;
        W8(0x420B, y);          // DMAEnable
    }

    // Transcribed-table read. An index past the end would be the cartridge
    // over-reading into the next table or code; the port stops there
    // instead of silently reading something else, so a level that does it
    // shows up in the sweep and the table gets mapped from the ROM.
    template <std::size_t N>
    uint8_t T(const uint8_t (&table)[N], unsigned index) const {
        return index < N ? table[index] : TableOverrun(N, index);
    }
    [[noreturn]] uint8_t TableOverrun(std::size_t size, unsigned index) const {
        std::fprintf(stderr, "SMB2U %s: table index %u past a %zu-byte transcribed table\n", unit_, index, size);
        std::_Exit(3); // no Debug-CRT abort dialog: the probes run headless
    }
    // A `JMP (table,x)` index past the table's end.
    [[noreturn]] void DispatchOverrun(const char* table, uint8_t index) const {
        std::fprintf(stderr, "SMB2U %s: %s index $%02X past the table\n", unit_, table, index);
        std::_Exit(3);
    }
};

} // namespace Games::SMB2U
