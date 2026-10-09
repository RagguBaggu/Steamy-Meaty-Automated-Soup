#pragma once

// The register-level translation base for SMB3's data decoders (M3 on):
// the level loader (LevelLoad*.cpp) first. Their routines pass values in
// A, X, Y and the flags far more than in RAM, switch between 8- and 16-bit
// registers in the middle of a routine, and fall into and branch across
// each other freely, so a decoder class derives from this, keeps the
// 65816's registers and flags as members, and each routine reads like its
// listing, line for line, with `goto` for the branches.
//
// SMB2U's RegisterMachine is the model (Source/Games/SMB2U/RegisterMachine.h),
// with what SMB3's routines add: REP/SEP stretches of 16-bit A and X/Y
// (tracked by `mflag`/`xflag`, with the width-aware helpers below), N/Z/V
// kept as flags by every helper that sets them on the CPU (so a branch
// reads `if (Z())`, as the listing does), and the data bank as `db`.
//
// Conventions for a translation:
//  - One helper per instruction, in the listing's order: `Lda(addr)`,
//    `LdaImm(v)`, `Sta(addr)`, `Adc(v)`, `Cmp(v)`, `Inx()`, `Rep(0x20)` ...
//    The helper uses the current width, as the CPU does.
//  - `.w`/`.b` operands are full 24-bit addresses: `Abs(0x0700)` for a
//    `.w` operand under the current DB (use the label's real address from
//    Tools/Smb3Index/labels.json for data: `Lda(kDATA_21A4AE + x)`), a bare
//    `0x00xx` for direct page (D = 0 in every routine translated so far).
//  - `[dp],y` is LdaLongY(dp)/StaLongY(dp); `(dp),y` is LdaIndY(dp) (DB).
//  - The stack is the host's: Pha/Pla/Phx/.../Php/Plp push to `stack_`.
//    The cartridge's own stack page ($01xx) is excluded from compares.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

#include "Core/Bus.h"

namespace Games::SMB3 {

class RegisterMachine {
public:
    // Not in the cartridge: the character the player looks like (R4 unit 6,
    // plan §6) -- SMB3's own level played as Luigi while player 1's map,
    // lives, cards and score stay where they are. -1: $0726's. Only the
    // routines that pick his looks read it (LdaLook, LdyLook).
    int8_t lookCharacter = -1;
    // Not in the cartridge: a content pack's level identity
    // (Games/Common/LevelSource.h, Game::Options::levelIdentity). The two
    // checks that recognise a level by its data address (CODE_22E134's
    // Layer 3 water, CODE_20E742's) ask LevelIdentity() instead of reading
    // the pointer. Null, the default: the pointer itself, as the cartridge.
    const std::function<uint32_t(uint32_t)>* levelIdentity = nullptr;

protected:
    RegisterMachine(Soup::Bus& bus, const char* unit) : bus_(bus), unit_(unit) {}

    // The address the level-recognising checks should see for level data at
    // `address` (see levelIdentity).
    uint32_t LevelIdentity(uint32_t address) const {
        return (levelIdentity != nullptr && *levelIdentity) ? (*levelIdentity)(address) : address;
    }
    // Level_PreviousLevelDataLo/Hi/Bank ($1EBB-$1EBD) as those checks see it.
    uint32_t PreviousLevelIdentity() const {
        return LevelIdentity(static_cast<uint32_t>(R8(0x1EBB)) | (static_cast<uint32_t>(R8(0x1EBC)) << 8) |
                             (static_cast<uint32_t>(R8(0x1EBD)) << 16));
    }

    Soup::Bus& bus_;
    const char* unit_;

    // --- registers --------------------------------------------------------
    // A is `a` (low) and `b` (high); in 8-bit mode only `a` is the
    // accumulator and `b` is the hidden high byte (XBA, TAX with 16-bit X).
    uint8_t a = 0, b = 0;
    uint16_t x = 0, y = 0;   // high bytes are 0 whenever xflag is set
    bool mflag = true, xflag = true;
    bool c = false, n = false, zf = false, v = false;
    uint8_t db = 0x21;       // SMB3_MainDataBank in main code
    std::vector<uint8_t> stack_;

    bool Z() const { return zf; }
    bool N() const { return n; }
    bool C() const { return c; }
    bool V() const { return v; }

    uint16_t A16() const { return static_cast<uint16_t>(a | (b << 8)); }
    void SetA16(uint16_t w) { a = static_cast<uint8_t>(w); b = static_cast<uint8_t>(w >> 8); }
    // The accumulator at its current width.
    uint16_t Acc() const { return mflag ? a : A16(); }
    void SetNZ8(uint8_t r) { n = (r & 0x80) != 0; zf = r == 0; }
    void SetNZ16(uint16_t r) { n = (r & 0x8000) != 0; zf = r == 0; }
    void SetNZm(uint16_t r) { mflag ? SetNZ8(static_cast<uint8_t>(r)) : SetNZ16(r); }
    void SetNZx(uint16_t r) { xflag ? SetNZ8(static_cast<uint8_t>(r)) : SetNZ16(r); }
    void SetAcc(uint16_t r) {
        if (mflag) a = static_cast<uint8_t>(r); else SetA16(r);
        SetNZm(r);
    }
    uint16_t XMask(uint16_t r) const { return xflag ? static_cast<uint8_t>(r) : r; }

    void Rep(uint8_t bits) {
        if (bits & 0x20) mflag = false;
        if (bits & 0x10) xflag = false;
        if (bits & 0x01) c = false;
        if (bits & 0x02) zf = false;
        if (bits & 0x40) v = false;
        if (bits & 0x80) n = false;
    }
    void Sep(uint8_t bits) {
        if (bits & 0x20) mflag = true;
        if (bits & 0x10) { xflag = true; x &= 0xFF; y &= 0xFF; }
        if (bits & 0x01) c = true;
        if (bits & 0x02) zf = true;
        if (bits & 0x40) v = true;
        if (bits & 0x80) n = true;
    }
    void Clc() { c = false; }
    void Sec() { c = true; }

public:
    // A sink for every write this unit makes to the I/O area ($2000-$7FFF of
    // banks $00-$3F/$80-$BF), in order: Game::DebugTraceRegisterWrites
    // installs one so the oracle compares a register-level unit's register
    // writes as it does Game's own.
    using IoHook = void (*)(void* context, uint16_t address, uint8_t value);
    void SetIoHook(IoHook hook, void* context) {
        ioHook_ = hook;
        ioContext_ = context;
    }

    // A wait for the VBlank (`JSR CODE_20801F`, `JSL CODE_20804D`) inside a
    // register-level routine: the unit runs on Game's fiber, so the hook
    // yields it (Game::WaitForVBlank_CODE_20801F) and the routine carries on
    // with its registers intact. Under Game::DebugCallRoutine there is no
    // fiber, and the hook stops the call instead.
    using WaitHook = void (*)(void* context);
    void SetWaitHook(WaitHook hook, void* context) {
        waitHook_ = hook;
        waitContext_ = context;
    }

    // A call from register-level code into a routine Game owns -- one outside
    // banks $20-$2A, e.g. SMB3_SaveGame_Main ($00922D) or the JML to
    // SMAS_ResetToSMASTitleScreen_Main ($0080DE, which never returns).
    using HostHook = void (*)(void* context, uint32_t address);
    void SetHostHook(HostHook hook, void* context) {
        hostHook_ = hook;
        hostContext_ = context;
    }
    // Debug, not in the cartridge: at most `budget` writes, then the unit
    // stops as at an untranslated routine ("the debug write budget"). For a
    // tool feeding the loader made-up data, some of which the game's own code
    // loops on for good (Tools/Smb3AreaCheck --sweep). Null: no limit.
    void SetDebugWriteBudget(uint64_t* budget) { writeBudget_ = budget; }
    // Debug, not in the cartridge: every write this unit makes, its address
    // (24-bit) and value, before it lands. For a tool that wants to know what
    // a routine wrote (Game::DebugLogLayoutWrites). Null: none.
    using WriteWatch = void (*)(void* context, uint32_t address, uint8_t value);
    void SetDebugWriteWatch(WriteWatch watch, void* context) {
        writeWatch_ = watch;
        writeWatchContext_ = context;
    }

protected:
    IoHook ioHook_ = nullptr;
    void* ioContext_ = nullptr;
    WaitHook waitHook_ = nullptr;
    void* waitContext_ = nullptr;
    HostHook hostHook_ = nullptr;
    void* hostContext_ = nullptr;
    uint64_t* writeBudget_ = nullptr;
    WriteWatch writeWatch_ = nullptr;
    void* writeWatchContext_ = nullptr;
    void HostCall(uint32_t address) {
        if (hostHook_ == nullptr) Untranslated("a call into Game (no host)");
        hostHook_(hostContext_, address);
    }
    void WaitForVBlank() {
        if (waitHook_ == nullptr) Untranslated("a wait for the VBlank (no fiber to yield)");
        waitHook_(waitContext_);
    }

    // --- memory -------------------------------------------------------------
    uint8_t R8(uint32_t address) const { return bus_.Read8(address & 0xFFFFFF); }
    void W8(uint32_t address, uint8_t value) {
        if (writeBudget_ != nullptr && (*writeBudget_)-- == 0) Untranslated("the debug write budget");
        address &= 0xFFFFFF;
        if (writeWatch_ != nullptr) writeWatch_(writeWatchContext_, address, value);
        // The I/O area as the oracle decodes it ($2000-$7FFF of banks
        // $00-$3F and $80-$BF), so a stray store is logged on both sides.
        if (ioHook_ != nullptr && ((address >> 16) & 0x7F) < 0x40) {
            const uint16_t offset = static_cast<uint16_t>(address);
            if (offset >= 0x2000 && offset <= 0x7FFF) {
                ioHook_(ioContext_, offset, value);
            }
        }
        bus_.Write8(address, value);
    }
    uint16_t R16(uint32_t address) const { return static_cast<uint16_t>(R8(address) | (R8(address + 1) << 8)); }
    void W16(uint32_t address, uint16_t value) {
        W8(address, static_cast<uint8_t>(value));
        W8(address + 1, static_cast<uint8_t>(value >> 8));
    }
    // A `.w` operand under the current data bank.
    uint32_t Abs(uint16_t address) const { return (static_cast<uint32_t>(db) << 16) | address; }
    // The 24-bit pointer at direct page `dp` (D = 0).
    uint32_t Long(uint8_t dp) const {
        return R8(dp) | (R8(static_cast<uint8_t>(dp + 1)) << 8) | (R8(static_cast<uint8_t>(dp + 2)) << 16);
    }
    // The 16-bit pointer at `dp` in the data bank, for `(dp),y`.
    uint32_t Ind(uint8_t dp) const {
        return (static_cast<uint32_t>(db) << 16) | R8(dp) | (R8(static_cast<uint8_t>(dp + 1)) << 8);
    }
    // Width-aware reads and writes of memory at `address` (M flag).
    uint16_t Rm(uint32_t address) const { return mflag ? R8(address) : R16(address); }
    void Wm(uint32_t address, uint16_t value) {
        if (mflag) W8(address, static_cast<uint8_t>(value)); else W16(address, value);
    }
    uint16_t Rx(uint32_t address) const { return xflag ? R8(address) : R16(address); }
    void Wx(uint32_t address, uint16_t value) {
        if (xflag) W8(address, static_cast<uint8_t>(value)); else W16(address, value);
    }

    // --- loads and stores ---------------------------------------------------
    void Lda(uint32_t address) { SetAcc(Rm(address)); }
    // `LDA $0726` / `LDY $0726` where it picks the player's looks: the
    // override's character in the low byte (lookCharacter).
    void LdaLook(uint32_t address) {
        uint16_t v = Rm(address);
        if (lookCharacter >= 0) v = static_cast<uint16_t>((v & 0xFF00) | static_cast<uint8_t>(lookCharacter));
        SetAcc(v);
    }
    void LdaImm(uint16_t value) { SetAcc(mflag ? static_cast<uint8_t>(value) : value); }
    void Sta(uint32_t address) { Wm(address, Acc()); }
    void Stz(uint32_t address) { Wm(address, 0); }
    void Ldx(uint32_t address) { x = Rx(address); SetNZx(x); }
    void Ldy(uint32_t address) { y = Rx(address); SetNZx(y); }
    void LdyLook(uint32_t address) {
        uint16_t v = Rx(address);
        if (lookCharacter >= 0) v = static_cast<uint16_t>((v & 0xFF00) | static_cast<uint8_t>(lookCharacter));
        y = v;
        SetNZx(y);
    }
    void LdxImm(uint16_t value) { x = XMask(value); SetNZx(x); }
    void LdyImm(uint16_t value) { y = XMask(value); SetNZx(y); }
    void Stx(uint32_t address) { Wx(address, x); }
    void Sty(uint32_t address) { Wx(address, y); }
    // `[dp],y` and `[dp]`: the 24-bit sum carries into the bank.
    void LdaLongY(uint8_t dp) { Lda(Long(dp) + y); }
    void StaLongY(uint8_t dp) { Sta(Long(dp) + y); }
    void LdaLong(uint8_t dp) { Lda(Long(dp)); }
    void StaLong(uint8_t dp) { Sta(Long(dp)); }
    // `(dp),y` in the data bank.
    void LdaIndY(uint8_t dp) { Lda(Ind(dp) + y); }
    void StaIndY(uint8_t dp) { Sta(Ind(dp) + y); }

    // --- transfers ----------------------------------------------------------
    // TAX/TAY copy all 16 bits of C when X is 16-bit, whatever M is.
    void Tax() { x = xflag ? a : A16(); SetNZx(x); }
    void Tay() { y = xflag ? a : A16(); SetNZx(y); }
    void Txa() { if (mflag) a = static_cast<uint8_t>(x); else SetA16(x); SetNZm(Acc()); }
    void Tya() { if (mflag) a = static_cast<uint8_t>(y); else SetA16(y); SetNZm(Acc()); }
    void Txy() { y = x; SetNZx(y); }
    void Tyx() { x = y; SetNZx(x); }
    void Xba() { const uint8_t t = a; a = b; b = t; SetNZ8(a); }

    // --- arithmetic, carry-exact -------------------------------------------
    void Adc(uint16_t value) {
        if (mflag) {
            const uint8_t m = static_cast<uint8_t>(value);
            const unsigned r = a + m + (c ? 1 : 0);
            v = (~(a ^ m) & (a ^ r) & 0x80) != 0;
            c = r > 0xFF;
            SetAcc(static_cast<uint8_t>(r));
        } else {
            const uint16_t acc = A16();
            const unsigned r = acc + value + (c ? 1 : 0);
            v = (~(acc ^ value) & (acc ^ r) & 0x8000) != 0;
            c = r > 0xFFFF;
            SetAcc(static_cast<uint16_t>(r));
        }
    }
    void Sbc(uint16_t value) {
        if (mflag) {
            const uint8_t m = static_cast<uint8_t>(value);
            const int r = a - m - (c ? 0 : 1);
            v = ((a ^ m) & (a ^ r) & 0x80) != 0;
            c = r >= 0;
            SetAcc(static_cast<uint8_t>(r));
        } else {
            const uint16_t acc = A16();
            const int r = acc - value - (c ? 0 : 1);
            v = ((acc ^ value) & (acc ^ r) & 0x8000) != 0;
            c = r >= 0;
            SetAcc(static_cast<uint16_t>(r));
        }
    }
    void AdcM(uint32_t address) { Adc(Rm(address)); }
    void SbcM(uint32_t address) { Sbc(Rm(address)); }
    void Cmp(uint16_t value) {
        const uint16_t acc = Acc();
        const uint16_t m = mflag ? static_cast<uint8_t>(value) : value;
        c = acc >= m;
        SetNZm(static_cast<uint16_t>(acc - m));
    }
    void CmpM(uint32_t address) { Cmp(Rm(address)); }
    void Cpx(uint16_t value) {
        const uint16_t m = XMask(value);
        c = x >= m;
        SetNZx(static_cast<uint16_t>(x - m));
    }
    void Cpy(uint16_t value) {
        const uint16_t m = XMask(value);
        c = y >= m;
        SetNZx(static_cast<uint16_t>(y - m));
    }
    void CpxM(uint32_t address) { Cpx(Rx(address)); }
    void CpyM(uint32_t address) { Cpy(Rx(address)); }
    void And(uint16_t value) { SetAcc(Acc() & value); }
    void Ora(uint16_t value) { SetAcc(Acc() | value); }
    void Eor(uint16_t value) { SetAcc(Acc() ^ value); }
    void AndM(uint32_t address) { And(Rm(address)); }
    void OraM(uint32_t address) { Ora(Rm(address)); }
    void EorM(uint32_t address) { Eor(Rm(address)); }
    // BIT: Z from A & m; N/V from m (not with an immediate operand).
    void Bit(uint32_t address) {
        const uint16_t m = Rm(address);
        zf = (Acc() & m) == 0;
        n = mflag ? (m & 0x80) != 0 : (m & 0x8000) != 0;
        v = mflag ? (m & 0x40) != 0 : (m & 0x4000) != 0;
    }
    void BitImm(uint16_t value) { zf = (Acc() & value) == 0; }

    // --- shifts, rotates, INC/DEC ------------------------------------------
    uint16_t Top() const { return mflag ? 0x80 : 0x8000; }
    void Asl() { const uint16_t r = Acc(); c = (r & Top()) != 0; SetAcc(static_cast<uint16_t>(r << 1)); }
    void Lsr() { const uint16_t r = Acc(); c = (r & 1) != 0; SetAcc(static_cast<uint16_t>(r >> 1)); }
    void Rol() {
        const uint16_t r = Acc();
        const bool out = (r & Top()) != 0;
        SetAcc(static_cast<uint16_t>((r << 1) | (c ? 1 : 0)));
        c = out;
    }
    void Ror() {
        const uint16_t r = Acc();
        const bool out = (r & 1) != 0;
        SetAcc(static_cast<uint16_t>((r >> 1) | (c ? Top() : 0)));
        c = out;
    }
    void Ina() { SetAcc(static_cast<uint16_t>(Acc() + 1)); }
    void Dea() { SetAcc(static_cast<uint16_t>(Acc() - 1)); }
    // Memory forms (width M).
    void AslM(uint32_t address) {
        uint16_t r = Rm(address);
        c = (r & Top()) != 0;
        r = static_cast<uint16_t>(r << 1);
        Wm(address, r);
        SetNZm(r);
    }
    void LsrM(uint32_t address) {
        uint16_t r = Rm(address);
        c = (r & 1) != 0;
        r = static_cast<uint16_t>(r >> 1);
        Wm(address, r);
        SetNZm(r);
    }
    void RolM(uint32_t address) {
        uint16_t r = Rm(address);
        const bool out = (r & Top()) != 0;
        r = static_cast<uint16_t>((r << 1) | (c ? 1 : 0));
        c = out;
        Wm(address, r);
        SetNZm(r);
    }
    void RorM(uint32_t address) {
        uint16_t r = Rm(address);
        const bool out = (r & 1) != 0;
        r = static_cast<uint16_t>((r >> 1) | (c ? Top() : 0));
        c = out;
        Wm(address, r);
        SetNZm(r);
    }
    void IncM(uint32_t address) { const uint16_t r = static_cast<uint16_t>(Rm(address) + 1); Wm(address, r); SetNZm(r); }
    void DecM(uint32_t address) { const uint16_t r = static_cast<uint16_t>(Rm(address) - 1); Wm(address, r); SetNZm(r); }
    void Inx() { x = XMask(static_cast<uint16_t>(x + 1)); SetNZx(x); }
    void Dex() { x = XMask(static_cast<uint16_t>(x - 1)); SetNZx(x); }
    void Iny() { y = XMask(static_cast<uint16_t>(y + 1)); SetNZx(y); }
    void Dey() { y = XMask(static_cast<uint16_t>(y - 1)); SetNZx(y); }
    // TSB/TRB (width M): Z from A & m.
    void Tsb(uint32_t address) { const uint16_t m = Rm(address); zf = (Acc() & m) == 0; Wm(address, m | Acc()); }
    void Trb(uint32_t address) { const uint16_t m = Rm(address); zf = (Acc() & m) == 0; Wm(address, m & ~Acc()); }

    // --- the stack (host side) ----------------------------------------------
    void Push8(uint8_t value) { stack_.push_back(value); }
    uint8_t Pull8() {
        if (stack_.empty()) StackUnderflow();
        const uint8_t value = stack_.back();
        stack_.pop_back();
        return value;
    }
    void Push16(uint16_t value) { Push8(static_cast<uint8_t>(value >> 8)); Push8(static_cast<uint8_t>(value)); }
    uint16_t Pull16() { const uint8_t lo = Pull8(); return static_cast<uint16_t>(lo | (Pull8() << 8)); }
    void Pha() { if (mflag) Push8(a); else Push16(A16()); }
    void Pla() { SetAcc(mflag ? Pull8() : Pull16()); }
    void Phx() { if (xflag) Push8(static_cast<uint8_t>(x)); else Push16(x); }
    void Plx() { x = xflag ? Pull8() : Pull16(); SetNZx(x); }
    void Phy() { if (xflag) Push8(static_cast<uint8_t>(y)); else Push16(y); }
    void Ply() { y = xflag ? Pull8() : Pull16(); SetNZx(y); }
    void Phb() { Push8(db); }
    void Plb() { db = Pull8(); SetNZ8(db); }
    // PHK pushes the bank of the code running: pass it.
    void Phk(uint8_t bank) { Push8(bank); }
    void Php() {
        Push8(static_cast<uint8_t>((n ? 0x80 : 0) | (v ? 0x40 : 0) | (mflag ? 0x20 : 0) | (xflag ? 0x10 : 0) |
                                   (zf ? 0x02 : 0) | (c ? 0x01 : 0)));
    }
    void Plp() {
        const uint8_t p = Pull8();
        n = (p & 0x80) != 0;
        v = (p & 0x40) != 0;
        mflag = (p & 0x20) != 0;
        xflag = (p & 0x10) != 0;
        if (xflag) { x &= 0xFF; y &= 0xFF; }
        zf = (p & 0x02) != 0;
        c = (p & 0x01) != 0;
    }
    [[noreturn]] void StackUnderflow() const {
        std::fprintf(stderr, "SMB3 %s: a pull from an empty stack\n", unit_);
        std::_Exit(3);
    }
    // `PLA / PLA` before the RTS or RTL that ends a routine: it throws away
    // the return address its caller's JSR pushed, so the return goes to the
    // caller's own caller. The host stack holds no return addresses, so the
    // routine calls DiscardCallerReturn() and returns, and each call site of
    // such a routine reads `CODE_x(); if (Unwound()) return;`.
    void DiscardCallerReturn() { unwind_ = true; }
    bool Unwound() {
        const bool u = unwind_;
        unwind_ = false;
        return u;
    }
    bool unwind_ = false;

    // --- MVN (block move) -----------------------------------------------------
    // `MVN dst,src` with the 16-bit registers: C+1 bytes from src:X to
    // dst:Y; afterwards C = $FFFF, X and Y past the block, DB = dst.
    void Mvn(uint8_t dstBank, uint8_t srcBank) {
        uint32_t count = static_cast<uint32_t>(A16()) + 1;
        while (count--) {
            W8((static_cast<uint32_t>(dstBank) << 16) | y, R8((static_cast<uint32_t>(srcBank) << 16) | x));
            x = XMask(static_cast<uint16_t>(x + 1));
            y = XMask(static_cast<uint16_t>(y + 1));
        }
        SetA16(0xFFFF);
        db = dstBank;
    }

    // --- SMB3_ExecutePtr ($20FB1F / $20FB3B) ------------------------------------
    // `JSL SMB3_ExecutePtr_Absolute/_Long` with the table right after the
    // JSL. The translation dispatches with a C++ switch on the returned
    // index; these leave every register and scratch byte the routines do.
    // `table` is the table's 24-bit address (the JSL's return address + 1).
    uint8_t ExecutePtrAbsolute(uint32_t table) {
        // STY $03 / PLY / STY $00 / REP #$30 / AND #$FF / ASL / TAY / PLA /
        // STA $01 / INY / LDA [$00],y / STA $00 / SEP #$30 / LDY $03.
        const uint8_t index = a;
        const uint32_t ret = table - 1;
        W8(0x03, static_cast<uint8_t>(y));
        W8(0x00, static_cast<uint8_t>(ret));
        W16(0x01, static_cast<uint16_t>(ret >> 8));
        const uint16_t entry = R16(ret + (static_cast<uint32_t>(index) << 1) + 1);
        W16(0x00, entry);
        SetA16(entry);
        c = false;
        SetNZ16(entry);
        mflag = xflag = true;
        x &= 0xFF;
        y = R8(0x03);
        return index;
    }
    uint8_t ExecutePtrLong(uint32_t table) {
        // STY $05 / PLY / STY $02 / REP #$30 / AND #$FF / STA $03 / ASL /
        // ADC $03 / TAY / PLA / STA $03 / INY / LDA [$02],y / STA $00 / INY
        // / LDA [$02],y / STA $01 / SEP #$30 / LDY $05.
        const uint8_t index = a;
        const uint32_t ret = table - 1;
        W8(0x05, static_cast<uint8_t>(y));
        W8(0x02, static_cast<uint8_t>(ret));
        W16(0x03, index);
        W16(0x03, static_cast<uint16_t>(ret >> 8));
        const uint32_t at = ret + static_cast<uint32_t>(index) * 3 + 1;
        W16(0x00, R16(at));
        const uint16_t upper = R16(at + 1);
        W16(0x01, upper);
        SetA16(upper);
        c = false;
        SetNZ16(upper);
        mflag = xflag = true;
        x &= 0xFF;
        y = R8(0x05);
        return index;
    }

    // A dispatch index past its table: the cartridge would jump into
    // whatever follows it. Reported like an untranslated routine, so a sweep
    // carries on.
    [[noreturn]] void DispatchOverrun(const char* table, unsigned index) const {
        static thread_local char message[128];
        std::snprintf(message, sizeof message, "%s index $%02X past the table", table, index);
        throw NotTranslated{message};
    }
public:
    // Thrown by Untranslated(): a routine the unit reaches but has not
    // translated yet. The oracle sweeps catch it and report the state as
    // skipped; the game catches it at the unit's entry and stops there.
    struct NotTranslated {
        const char* routine;
    };

protected:
    [[noreturn]] void Untranslated(const char* routine) const { throw NotTranslated{routine}; }
};

} // namespace Games::SMB3
