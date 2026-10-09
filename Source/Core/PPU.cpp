#include "Core/PPU.h"

#include <algorithm>
#include <iterator>

#include "Core/Bus.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"

namespace Soup {

PPU::PPU() = default;

// --- VRAM ---

uint16_t PPU::VRAMIncrement() const {
    switch (vmain_ & 0x03) {
        case 0: return 1;
        case 1: return 32;
        default: return 128;
    }
}

PPU::DebugBGConfig PPU::DebugBG() const {
    DebugBGConfig c{};
    c.bgMode = bgMode_;
    c.mainScreen = tm_;
    c.subScreen = ts_;
    for (int i = 0; i < 4; ++i) {
        c.sc[i] = bgSC_[i];
        c.hofs[i] = bgHOFSValue_[i];
        c.vofs[i] = bgVOFSValue_[i];
    }
    c.nba[0] = bgNBA_[0];
    c.nba[1] = bgNBA_[1];
    c.obsel = obsel_;
    c.cgwsel = cgwsel_;
    c.cgadsub = cgadsub_;
    c.w2123 = w2123_;
    c.w2124 = w2124_;
    c.w2125 = w2125_;
    c.win1Left = win1Left_;
    c.win1Right = win1Right_;
    c.win2Left = win2Left_;
    c.win2Right = win2Right_;
    c.bgWindowLogic = bgWindowLogic_;
    c.objColorWindowLogic = objColorWindowLogic_;
    return c;
}

uint16_t PPU::TranslatedVRAMAddress() const {
    // VMAIN bits 2-3 ("full graphic", SNES Development Manual Book I
    // §2-27-6 and Appendix A-8) rotate the low address bits so that a
    // linear stream of writes -- one DMA straight out of ROM -- scatters
    // into the bitplane layout a 2/4/8bpp full-screen graphic needs. The
    // address COUNTER still steps by VRAMIncrement(); only the address the
    // data port actually lands on is permuted.
    //
    // A-8 tabulates all three modes as "the access at sequence position N
    // lands at VRAM address A". Mode 1 for instance walks 0, 8, 16 ... 248
    // (32 accesses, +8 each -- hence the manual's "increment by 8, 32
    // times") and then restarts at 1, 9, 17 ...; the transforms below
    // reproduce that table exactly for all three modes.
    uint16_t address = vramAddress_;
    switch ((vmain_ >> 2) & 0x03) {
        case 0: break; // no translation
        case 1: address = static_cast<uint16_t>((address & 0xFF00) | ((address & 0x001F) << 3) | ((address >> 5) & 0x07)); break;
        case 2: address = static_cast<uint16_t>((address & 0xFE00) | ((address & 0x003F) << 3) | ((address >> 6) & 0x07)); break;
        default: address = static_cast<uint16_t>((address & 0xFC00) | ((address & 0x007F) << 3) | ((address >> 7) & 0x07)); break;
    }
    return static_cast<uint16_t>(address & 0x7FFF);
}

void PPU::LatchVRAMPrefetch() {
    uint32_t byteAddr = TranslatedVRAMAddress() * 2u;
    vramPrefetch_ = static_cast<uint16_t>(vram_[byteAddr] | (vram_[byteAddr + 1] << 8));
}

void PPU::WriteVRAMPort(uint16_t offset, uint8_t value) {
    uint32_t byteAddr = TranslatedVRAMAddress() * 2u;
    if (offset == 0x2118) {
        vram_[byteAddr] = value;
        if (!(vmain_ & 0x80)) {
            vramAddress_ = (vramAddress_ + VRAMIncrement()) & 0x7FFF;
        }
    } else { // 0x2119
        vram_[byteAddr + 1] = value;
        if (vmain_ & 0x80) {
            vramAddress_ = (vramAddress_ + VRAMIncrement()) & 0x7FFF;
        }
    }
    // Note: unlike real hardware, this doesn't refresh the read-prefetch
    // buffer on writes. Harmless unless ported code reads a VRAM address
    // immediately after writing it, which normal DMA-driven upload code
    // never does.
}

uint8_t PPU::ReadVRAMPort(uint16_t offset) {
    if (offset == 0x2139) {
        uint8_t lo = static_cast<uint8_t>(vramPrefetch_ & 0xFF);
        if (!(vmain_ & 0x80)) {
            vramAddress_ = (vramAddress_ + VRAMIncrement()) & 0x7FFF;
            LatchVRAMPrefetch();
        }
        return lo;
    }
    uint8_t hi = static_cast<uint8_t>(vramPrefetch_ >> 8);
    if (vmain_ & 0x80) {
        vramAddress_ = (vramAddress_ + VRAMIncrement()) & 0x7FFF;
        LatchVRAMPrefetch();
    }
    return hi;
}

// --- CGRAM ---

void PPU::WriteCGRAMPort(uint8_t value) {
    if (!cgramWriteHigh_) {
        cgram_[cgramAddress_ * 2] = value;
        cgramWriteHigh_ = true;
    } else {
        cgram_[cgramAddress_ * 2 + 1] = value & 0x7F; // bit 15 doesn't exist
        cgramWriteHigh_ = false;
        ++cgramAddress_; // wraps at 256 via uint8_t overflow
    }
}

uint8_t PPU::ReadCGRAMPort() {
    uint8_t value;
    if (!cgramReadHigh_) {
        value = cgram_[cgramAddress_ * 2];
        cgramReadHigh_ = true;
    } else {
        value = cgram_[cgramAddress_ * 2 + 1];
        cgramReadHigh_ = false;
        ++cgramAddress_;
    }
    return value;
}

uint32_t PPU::DecodeColor(uint16_t bgr555) {
    uint32_t r5 = bgr555 & 0x1F;
    uint32_t g5 = (bgr555 >> 5) & 0x1F;
    uint32_t b5 = (bgr555 >> 10) & 0x1F;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g5 << 3) | (g5 >> 2);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);
    return r8 | (g8 << 8) | (b8 << 16) | (0xFFu << 24);
}

uint32_t PPU::DirectColor(uint8_t colorIndex, uint8_t paletteGroup) {
    int c0 = colorIndex & 1, c1 = (colorIndex >> 1) & 1, c2 = (colorIndex >> 2) & 1;
    int c3 = (colorIndex >> 3) & 1, c4 = (colorIndex >> 4) & 1, c5 = (colorIndex >> 5) & 1;
    int c6 = (colorIndex >> 6) & 1, c7 = (colorIndex >> 7) & 1;
    int p0 = paletteGroup & 1, p1 = (paletteGroup >> 1) & 1, p2 = (paletteGroup >> 2) & 1;

    uint32_t r5 = static_cast<uint32_t>((c0 << 2) | (c1 << 3) | (c2 << 4) | (p0 << 1));
    uint32_t g5 = static_cast<uint32_t>((c3 << 2) | (c4 << 3) | (c5 << 4) | (p1 << 1));
    uint32_t b5 = static_cast<uint32_t>((c6 << 3) | (c7 << 4) | (p2 << 1));
    return DecodeColor(static_cast<uint16_t>(r5 | (g5 << 5) | (b5 << 10)));
}

// --- OAM ---

void PPU::WriteOAMAddress(uint16_t offset, uint8_t value) {
    if (offset == 0x2102) {
        oamAddress_ = (oamAddress_ & 0x100) | value;
    } else { // 0x2103
        oamAddress_ = (oamAddress_ & 0x0FF) | ((value & 0x01) << 8);
        oamPriorityRotation_ = (value & 0x80) != 0; // see SpritePriorityIndex
    }
    // NOT implemented, deliberately: Book I §2-27-2 also says "The address
    // which has been set just before every field (beginning with V-BLANK)
    // will be set again to registers automatically" -- except during forced
    // blank. That needs a per-FIELD hook, and this class doesn't have one:
    // RenderFrame() is a per-RENDER hook, which main.cpp skips when no game
    // frame ran and calls once after several during catch-up. Wiring it to
    // the game-frame boundary instead is the fix; see
    // docs/HARDWARE_FIDELITY_PLAN.md §H1.5. Harmless for SMAS and SMB1,
    // which rewrite $2102/$2103 every frame before their OAM DMA anyway.
    oamWriteHigh_ = false;
    oamReadHigh_ = false;
}

void PPU::WriteOAMPort(uint8_t value) {
    size_t byteIndex = (oamAddress_ % 272) * 2;
    if (!oamWriteHigh_) {
        oamLatchLow_ = value;
        oamWriteHigh_ = true;
    } else {
        oam_[byteIndex] = oamLatchLow_;
        oam_[byteIndex + 1] = value;
        oamWriteHigh_ = false;
        oamAddress_ = (oamAddress_ + 1) % 272;
    }
}

uint8_t PPU::ReadOAMPort() {
    size_t byteIndex = (oamAddress_ % 272) * 2;
    uint8_t value;
    if (!oamReadHigh_) {
        value = oam_[byteIndex];
        oamReadHigh_ = true;
    } else {
        value = oam_[byteIndex + 1];
        oamReadHigh_ = false;
        oamAddress_ = (oamAddress_ + 1) % 272;
    }
    return value;
}

void PPU::GetSpriteSize(bool large, int& width, int& height) const {
    static constexpr int kPairs[8][2][2] = {
        {{8, 8}, {16, 16}}, {{8, 8}, {32, 32}}, {{8, 8}, {64, 64}}, {{16, 16}, {32, 32}},
        {{16, 16}, {64, 64}}, {{32, 32}, {64, 64}}, {{16, 32}, {32, 64}}, {{16, 32}, {32, 32}},
    };
    int pair = (obsel_ >> 5) & 0x07;
    width = kPairs[pair][large ? 1 : 0][0];
    height = kPairs[pair][large ? 1 : 0][1];
}

void PPU::SetGuestBank(int bank, const uint8_t* vram, const uint8_t* objColors, bool outsideSnapshots) {
    if (bank <= 0 || bank > kGuestBankCount || vram == nullptr) {
        return;
    }
    GuestBank& b = guestBanks_[static_cast<size_t>(bank)];
    b.vram.assign(vram, vram + 0x10000);
    b.outsideSnapshots = outsideSnapshots;
    if (objColors != nullptr) {
        b.objColors.assign(objColors, objColors + 256);
    } else {
        b.objColors.clear();
    }
}

void PPU::SetGuestBankBgColors(int bank, const uint8_t* bgColors) {
    if (bank <= 0 || bank > kGuestBankCount) {
        return;
    }
    GuestBank& b = guestBanks_[static_cast<size_t>(bank)];
    if (bgColors != nullptr) {
        b.bgColors.assign(bgColors, bgColors + 256);
    } else {
        b.bgColors.clear();
    }
}

void PPU::ClearGuestBank(int bank) {
    if (bank <= 0 || bank > kGuestBankCount) {
        return;
    }
    guestBanks_[static_cast<size_t>(bank)] = GuestBank{};
}

void PPU::SetObjGuestTags(const std::array<uint8_t, 128>& tags) {
    objGuestTags_ = tags;
}

int PPU::DebugGuestPixelsDiffer(int index) const {
    const SpriteInfo s = DecodeSprite(index);
    if (s.guestBank == 0) {
        return 0;
    }
    const GuestBank& bank = guestBanks_[s.guestBank];
    // One pixel of the sprite, from `tiles` and `colors` (CGRAM's OBJ half
    // layout); -1 when it is clear.
    auto pixel = [&](const uint8_t* tiles, const uint8_t* colors, int localX, int localY) {
        const int effectiveTile = ((s.tileNumber + (localY / 8) * 16) & 0xF0) | ((s.tileNumber + localX / 8) & 0x0F);
        const uint32_t charWordAddr = static_cast<uint32_t>(s.charBaseWords) + effectiveTile * 16;
        int colorIndex = 0;
        for (int planePair = 0; planePair < 2; ++planePair) {
            const uint32_t rowByteAddr = (charWordAddr * 2 + planePair * 16 + (localY % 8) * 2) & 0xFFFF;
            const int bit = 7 - localX % 8;
            colorIndex |= (((tiles[rowByteAddr] >> bit) & 1) << (planePair * 2)) |
                          (((tiles[rowByteAddr + 1] >> bit) & 1) << (planePair * 2 + 1));
        }
        if (colorIndex == 0) return -1;
        const int i = (s.palette * 16 + colorIndex) * 2;
        return colors[i] | (colors[i + 1] << 8);
    };
    const uint8_t* guestColors = bank.objColors.empty() ? cgram_.data() + 0x100 : bank.objColors.data();
    int differ = 0;
    for (int y = 0; y < s.height; ++y) {
        for (int x = 0; x < s.width; ++x) {
            differ += pixel(bank.vram.data(), guestColors, x, y) != pixel(vram_.data(), cgram_.data() + 0x100, x, y);
        }
    }
    return differ;
}

void PPU::SetGuestObjs(const std::vector<GuestObj>& objs) {
    guestObjs_.assign(objs.begin(), objs.begin() + std::min<size_t>(objs.size(), kMaxGuestObjs));
}

void PPU::SetOverlayObjs(const std::vector<GuestObj>& objs) {
    overlayObjs_.assign(objs.begin(), objs.begin() + std::min<size_t>(objs.size(), kMaxGuestObjs));
}

int PPU::DecodeGuestObjs(SpriteInfo* sprites) const {
    static constexpr int kPairs[8][2][2] = {
        {{8, 8}, {16, 16}}, {{8, 8}, {32, 32}}, {{8, 8}, {64, 64}}, {{16, 16}, {32, 32}},
        {{16, 16}, {64, 64}}, {{32, 32}, {64, 64}}, {{16, 32}, {32, 64}}, {{16, 32}, {32, 32}},
    };
    int count = 0;
    // The overlay first (in front), then the guests, within kMaxGuestObjs.
    for (const std::vector<GuestObj>* set : {&overlayObjs_, &guestObjs_})
    for (const GuestObj& o : *set) {
        if (count == kMaxGuestObjs) break;
        if (o.bank == 0 || o.bank > kGuestBankCount || guestBanks_[o.bank].vram.empty()) {
            continue;
        }
        SpriteInfo& info = sprites[128 + count++];
        info = SpriteInfo{};
        info.x = o.x;
        info.y = o.y;
        const int pair = (o.obsel >> 5) & 0x07;
        info.width = kPairs[pair][o.large ? 1 : 0][0];
        info.height = kPairs[pair][o.large ? 1 : 0][1];
        info.tileNumber = o.tile & 0xFF;
        info.palette = (o.attr >> 1) & 0x07;
        info.priority = (o.attr >> 4) & 0x03;
        info.xflip = (o.attr & 0x40) != 0;
        info.yflip = (o.attr & 0x80) != 0;
        const uint16_t base = static_cast<uint16_t>((o.obsel & 0x07) * 0x2000);
        const uint16_t secondBase = static_cast<uint16_t>(base + (((o.obsel >> 3) & 0x03) + 1) * 0x1000);
        info.charBaseWords = (o.tile & 0x100) != 0 ? secondBase : base;
        info.guestBank = o.bank;
        info.guestBefore = o.before;
    }
    return count;
}

void PPU::ClearObjGuestTags() {
    objGuestTags_.fill(0);
}

void PPU::SetObjTints(const std::array<ObjTint, 128>& tints) {
    objTints_ = tints;
    anyObjTint_ = false;
    for (const ObjTint& t : objTints_) anyObjTint_ = anyObjTint_ || (t.tint != 0 && t.tint <= kBgTintCount && t.colors != 0);
}

void PPU::ClearObjTints() {
    objTints_.fill(ObjTint{});
    anyObjTint_ = false;
}

PPU::SpriteInfo PPU::DecodeSprite(int index) const {
    uint8_t byte0 = oam_[index * 4];
    uint8_t byte1 = oam_[index * 4 + 1];
    uint8_t byte2 = oam_[index * 4 + 2];
    uint8_t byte3 = oam_[index * 4 + 3];
    uint8_t highByte = oam_[512 + index / 4];
    int bitPair = (index % 4) * 2;
    bool xMSB = (highByte >> bitPair) & 1;
    bool large = (highByte >> (bitPair + 1)) & 1;

    SpriteInfo info{};
    int x = byte0 | (xMSB ? 0x100 : 0);
    if (x >= 256) x -= 512; // sign-extend the 9-bit X coordinate
    info.x = x;
    info.y = byte1;
    GetSpriteSize(large, info.width, info.height);
    // 8-bit index WITHIN the name table. The name bit (byte3 bit 0) picks
    // which table via charBaseWords below; folding it in here as well
    // would apply the table's $1000-word offset twice.
    info.tileNumber = byte2;
    info.palette = (byte3 >> 1) & 0x07;
    info.priority = (byte3 >> 4) & 0x03;
    info.xflip = (byte3 & 0x40) != 0;
    info.yflip = (byte3 & 0x80) != 0;

    // OBSEL bits0-2 (Name Base Address) step in 8K-WORD units ($2000
    // words/step -- verified 2026-09-18 against real SMAS(USA) sprite
    // data and confirmed via a tile editor by the user: with the naive
    // *$1000 step, OAMSizeAndDataAreaDesignation=$03 read sprite data
    // from TitleScreenGFX_Section1/2 (VRAM word $3000) instead of the
    // real logo graphics; with this corrected step ($3000*... i.e.
    // 3*$2000=$6000), it correctly targets where SMAS_TitleScreenTextGFX
    // is actually uploaded. Bits3-4 (Name Select, the second table's gap)
    // step in 4K-WORD units ($1000 words/step) -- a different, smaller
    // granularity, not a bug.
    uint16_t base = static_cast<uint16_t>((obsel_ & 0x07) * 0x2000);
    uint16_t secondBase = static_cast<uint16_t>(base + (((obsel_ >> 3) & 0x03) + 1) * 0x1000);
    info.charBaseWords = (byte3 & 0x01) ? secondBase : base;
    // GuGFX: the bank this entry draws from; one that is not set up draws
    // from VRAM, as an untagged entry does.
    const uint8_t bank = objGuestTags_[static_cast<size_t>(index)];
    info.guestBank = (bank != 0 && bank <= kGuestBankCount && !guestBanks_[bank].vram.empty()) ? bank : 0;
    if (anyObjTint_) {
        const ObjTint& t = objTints_[static_cast<size_t>(index)];
        if (t.tint != 0 && t.tint <= kBgTintCount) {
            info.tint = t.tint;
            info.tintColors = t.colors;
        }
    }
    // charBaseWords carries the name bit, and tileNumber deliberately does
    // not: the two OBJ name tables are not always contiguous (secondBase is
    // base + (nameSelect+1)*$1000, not base + $1000*nameBit), so the table
    // has to be chosen by address rather than by tile index.
    return info;
}

int PPU::SpritePriorityIndex(int n) const {
    // OAM priority rotation ($2103 bit 7, Book I §2-20-2): with it set, the
    // OBJ number in $2102 bits 1-7 becomes priority 1 and the rest follow
    // it modulo 128, so games can rotate which sprites survive the
    // per-scanline caps instead of always losing the same ones. With it
    // clear, priority is plain OAM order from OBJ 0.
    if (!(oamPriorityRotation_)) {
        return n;
    }
    int base = (oamAddress_ >> 1) & 0x7F;
    return (base + n) & 0x7F;
}

bool PPU::SpriteTouchesScanline(const SpriteInfo& s, int y) {
    // OBJ V-position is 8 bits and wraps at 256 (Book I Appendix A-4:
    // "V-POSITION (8-BIT) (RANGE 0 ~ 255)"), so a tall sprite parked near
    // the bottom of the coordinate space reappears at the top of the
    // screen. A plain `y >= s.y && y < s.y + s.height` can't express that.
    return ((y - s.y) & 0xFF) < s.height;
}

int PPU::BuildScanlineSprites(const SpriteInfo* sprites, int guestCount, int y, int* outIndices,
        bool& rangeOver, bool& timeOver) const {
    rangeOver = false;
    timeOver = false;

    // Pass 1 -- "33's Range Over" (Book I §2-20-1): walk sprites in
    // priority order and keep the first 32 that touch this scanline. The
    // survivors are "selected from smaller OBJ number", i.e. whoever comes
    // first in this walk. A sprite hidden behind BG or behind another
    // sprite still counts; one sitting entirely off the left edge does not
    // ("If H-position is minus, and the OBJ is not displayed on the screen
    // area ... 'the number of displayed OBJs' does not count them").
    int candidates[32];
    int candidateCount = 0;
    for (int n = 0; n < 128; ++n) {
        int i = SpritePriorityIndex(n);
        const SpriteInfo& s = sprites[i];
        if (!SpriteTouchesScanline(s, y)) {
            continue;
        }
        // H-position $100 (= -256 once sign-extended) is prohibited
        // (§2-24-2 caution #7), but Appendix A-4 note 3 says that if a game
        // uses it anyway the sprite still counts toward the limit even
        // though it never appears -- so it's excluded from the off-left
        // cull below, not from the count.
        if (s.x + s.width <= 0 && s.x != -256) {
            continue;
        }
        if (candidateCount >= 32) {
            rangeOver = true;
            break;
        }
        candidates[candidateCount++] = i;
    }

    // Pass 2 -- "35's Time Over" (Book I §2-20-1): at most 34 eight-pixel
    // tile slices across the line, counted in 8x8 units regardless of
    // sprite height. Hardware fetches tiles in REVERSE priority order, so
    // when this budget runs out the sprites that get dropped are the
    // high-priority ones at the front of the list -- the manual's "selected
    // from larger OBJ number". This is the opposite end of the list from
    // the range cap above, which is why the two passes can't be merged.
    int keepFrom = 0;
    int tileSlices = 0;
    for (int k = candidateCount - 1; k >= 0; --k) {
        int slices = sprites[candidates[k]].width / 8;
        if (tileSlices + slices > 34) {
            timeOver = true;
            keepFrom = k + 1;
            break;
        }
        tileSlices += slices;
    }

    // Emit survivors back in priority order: DecodeSpritePixel takes the
    // first opaque hit, so the highest-priority sprite must come first.
    // GuGFX guest sprites are outside both limits: one with a `before` goes
    // in at that OAM entry's rank (ahead of the first survivor ranked at or
    // behind it), the rest last.
    int rankOf[128];
    bool anyRanked = false;
    for (int g = 0; g < guestCount; ++g) anyRanked = anyRanked || sprites[128 + g].guestBefore < 128;
    if (anyRanked) {
        for (int n = 0; n < 128; ++n) rankOf[SpritePriorityIndex(n)] = n;
    }
    auto guestOnLine = [&](int g) {
        const SpriteInfo& s = sprites[128 + g];
        return SpriteTouchesScanline(s, y) && s.x + s.width > 0;
    };
    int count = 0;
    bool emitted[kMaxGuestObjs] = {};
    for (int k = keepFrom; k < candidateCount; ++k) {
        if (anyRanked) {
            for (int g = 0; g < guestCount; ++g) {
                const uint8_t before = sprites[128 + g].guestBefore;
                if (!emitted[g] && before < 128 && rankOf[before] <= rankOf[candidates[k]] && guestOnLine(g)) {
                    outIndices[count++] = 128 + g;
                    emitted[g] = true;
                }
            }
        }
        outIndices[count++] = candidates[k];
    }
    for (int g = 0; g < guestCount; ++g) {
        if (!emitted[g] && guestOnLine(g)) {
            outIndices[count++] = 128 + g;
        }
    }
    return count;
}

PPU::SpritePixel PPU::DecodeSpritePixel(int x, int y, const SpriteInfo* sprites,
        const int* activeIndices, int activeCount) const {
    for (int k = 0; k < activeCount; ++k) {
        const SpriteInfo& s = sprites[activeIndices[k]];
        if (x < s.x || x >= s.x + s.width || !SpriteTouchesScanline(s, y)) {
            continue;
        }
        int localX = x - s.x;
        int localY = (y - s.y) & 0xFF; // 8-bit V-position wraps; see SpriteTouchesScanline
        if (s.xflip) localX = s.width - 1 - localX;
        if (s.yflip) localY = s.height - 1 - localY;

        int subCol = localX / 8;
        int subRow = localY / 8;
        int sub8X = localX % 8;
        int sub8Y = localY % 8;
        // OBJ tiles are 4bpp and laid out 16 tiles per row in VRAM. A large
        // sprite's tiles wrap INSIDE its 256-tile name table, and the two
        // axes wrap independently: the column stays within the tile's own
        // row of 16 (low nibble) and the row within the table (high
        // nibble). Letting this carry past 8 bits is what used to push
        // second-table sprites $1000 words too high -- off the end of VRAM
        // and back round into the BG character data, which is why the pause
        // menu, the score popups, the power-ups and the bumped block all
        // drew level graphics instead of their own tiles.
        int effectiveTile = ((s.tileNumber + subRow * 16) & 0xF0) |
                            ((s.tileNumber + subCol) & 0x0F);
        uint32_t charWordAddr = static_cast<uint32_t>(s.charBaseWords) + effectiveTile * 16; // 4bpp = 16 words/tile

        // GuGFX: a guest sprite's tiles come from its bank, read at the same
        // address; everything else about it is the OAM entry's.
        const uint8_t* tiles = s.guestBank != 0 ? guestBanks_[s.guestBank].vram.data() : vram_.data();
        int colorIndex = 0;
        for (int planePair = 0; planePair < 2; ++planePair) {
            uint32_t rowByteAddr = (charWordAddr * 2 + planePair * 16 + sub8Y * 2) & 0xFFFF;
            uint8_t low = tiles[rowByteAddr];
            uint8_t high = tiles[rowByteAddr + 1];
            int bit = 7 - sub8X;
            int p0 = (low >> bit) & 1;
            int p1 = (high >> bit) & 1;
            colorIndex |= (p0 << (planePair * 2)) | (p1 << (planePair * 2 + 1));
        }

        if (colorIndex == 0) {
            continue; // transparent: a lower-priority sprite might show through
        }

        int cgramIndex = 128 + s.palette * 16 + colorIndex; // OBJ palettes live in CGRAM's upper half
        uint16_t colorWord = static_cast<uint16_t>(cgram_[cgramIndex * 2] | (cgram_[cgramIndex * 2 + 1] << 8));
        if (s.guestBank != 0 && !guestBanks_[s.guestBank].objColors.empty()) {
            const std::vector<uint8_t>& colors = guestBanks_[s.guestBank].objColors;
            const int i = (cgramIndex - 128) * 2;
            colorWord = static_cast<uint16_t>(colors[static_cast<size_t>(i)] | (colors[static_cast<size_t>(i) + 1] << 8));
        }
        // OBJ tints: this entry's chosen colours, recoloured as BG tints are.
        if (s.tint != 0 && ((s.tintColors >> colorIndex) & 1) != 0) {
            colorWord = TintColor(colorWord, bgTintColors_[s.tint]);
        }
        return {true, s.priority, DecodeColor(colorWord), s.palette};
    }
    return {false, 0, 0, 0};
}

// --- Background geometry helpers ---

// bpp for BG `bg` (0-3 = BG1-4) under the current mode, or -1 if that mode
// doesn't give this BG a tile-graphics layer at all (e.g. BG4 in Mode 1, or
// BG3 in Modes 2/4/6 where it's repurposed as an offset-per-tile table).
int PPU::BppForBG(int bg) const {
    switch (bgMode_ & 0x07) {
        case 0: return 2;
        case 1: return (bg == 0 || bg == 1) ? 4 : (bg == 2 ? 2 : -1);
        case 2: return (bg == 0 || bg == 1) ? 4 : -1;
        case 3: return (bg == 0) ? 8 : (bg == 1 ? 4 : -1);
        case 4: return (bg == 0) ? 8 : (bg == 1 ? 2 : -1);
        case 5: return (bg == 0) ? 4 : (bg == 1 ? 2 : -1);
        case 6: return (bg == 0) ? 4 : -1;
        default: return -1; // Mode 7: not yet supported, needs matrix sampling
    }
}

uint16_t PPU::CharBaseWords(int bg) const {
    uint8_t nba = bgNBA_[bg / 2];
    uint8_t nibble = (bg % 2 == 0) ? (nba & 0x0F) : (nba >> 4);
    return static_cast<uint16_t>(nibble * 0x1000);
}

uint16_t PPU::TilemapBaseWords(int bg) const {
    return static_cast<uint16_t>((bgSC_[bg] >> 2) * 0x400);
}

void PPU::GetTilemapDims(int bg, int& tilesWide, int& tilesHigh) const {
    switch (bgSC_[bg] & 0x03) {
        case 0: tilesWide = 32; tilesHigh = 32; break;
        case 1: tilesWide = 64; tilesHigh = 32; break;
        case 2: tilesWide = 32; tilesHigh = 64; break;
        default: tilesWide = 64; tilesHigh = 64; break;
    }
}

bool PPU::UsesLargeTiles(int bg) const {
    return (bgMode_ & (0x10 << bg)) != 0;
}

// The tilemap entry under map-pixel (mapX, mapY) of `bg`, with the map's own
// tile size and screen size, wrapping at the map's edges.
uint16_t PPU::TilemapEntryAt(int bg, int mapX, int mapY) const {
    const uint16_t tilemapWordAddr = TilemapWordAddressAt(bg, mapX, mapY);
    return static_cast<uint16_t>(vram_[tilemapWordAddr * 2] | (vram_[tilemapWordAddr * 2 + 1] << 8));
}

uint16_t PPU::BgTilemapWordAddress(int bg, int tileCol, int tileRow) const {
    const int tileSize = UsesLargeTiles(bg) ? 16 : 8;
    return TilemapWordAddressAt(bg, tileCol * tileSize, tileRow * tileSize);
}

uint16_t PPU::TilemapWordAddressAt(int bg, int mapX, int mapY) const {
    int tilesWide = 0, tilesHigh = 0;
    GetTilemapDims(bg, tilesWide, tilesHigh);
    int tileSize = UsesLargeTiles(bg) ? 16 : 8;
    int px = mapX & (tilesWide * tileSize - 1);
    int py = mapY & (tilesHigh * tileSize - 1);
    int tileCol = px / tileSize;
    int tileRow = py / tileSize;

    // The 32x32 screens in VRAM order: 64x32 is left, right; 32x64 is top,
    // bottom (the second screen $400 words on, not $800); 64x64 is
    // top-left, top-right, bottom-left, bottom-right.
    int page = 0;
    int localCol = tileCol;
    int localRow = tileRow;
    if (tilesWide > 32 && tileCol >= 32) { page += 1; localCol -= 32; }
    if (tilesHigh > 32 && tileRow >= 32) { page += (tilesWide > 32) ? 2 : 1; localRow -= 32; }

    return static_cast<uint16_t>((TilemapBaseWords(bg) + page * 0x400 + localRow * 32 + localCol) & 0x7FFF);
}

void PPU::SetBgTintColor(int tint, uint32_t rgb) {
    if (tint > 0 && tint <= kBgTintCount) {
        bgTintColors_[static_cast<size_t>(tint)] = rgb & 0xFFFFFF;
    }
}

void PPU::SetBgTints(const std::vector<BgTint>& tints) {
    ClearBgTints();
    if (tints.empty()) {
        return;
    }
    if (bgTint_.empty()) {
        bgTint_.assign(0x8000, 0);
    }
    for (const BgTint& t : tints) {
        if (t.tint == 0 || t.tint > kBgTintCount) continue;
        const uint16_t word = t.word & 0x7FFF;
        if (bgTint_[word] == 0) bgTintedWords_.push_back(word);
        bgTint_[word] = t.tint;
    }
}

uint8_t PPU::DebugBgTintAtScreen(int bg, int x, int y) const {
    if (bgTintedWords_.empty()) {
        return 0;
    }
    const int mapX = x + bgHOFSValue_[bg], mapY = y + 1 + bgVOFSValue_[bg]; // DecodeBGPixel's (+1: the BG line gap)
    return bgTint_[TilemapWordAddressAt(bg, mapX, mapY)];
}

void PPU::ClearBgTints() {
    for (uint16_t word : bgTintedWords_) bgTint_[word] = 0;
    bgTintedWords_.clear();
}

void PPU::SetBgGuestTags(const std::vector<BgGuestTag>& tags) {
    ClearBgGuestTags();
    if (tags.empty()) {
        return;
    }
    if (bgBank_.empty()) {
        bgBank_.assign(0x8000, 0);
    }
    for (const BgGuestTag& t : tags) {
        if (t.bank == 0 || t.bank > kGuestBankCount) continue;
        const uint16_t word = t.word & 0x7FFF;
        if (bgBank_[word] == 0) bgBankedWords_.push_back(word);
        bgBank_[word] = t.bank;
    }
}

void PPU::ClearBgGuestTags() {
    for (uint16_t word : bgBankedWords_) bgBank_[word] = 0;
    bgBankedWords_.clear();
}

uint8_t PPU::DebugBgGuestTagAtScreen(int bg, int x, int y) const {
    if (bgBankedWords_.empty()) {
        return 0;
    }
    const int mapX = x + bgHOFSValue_[bg], mapY = y + 1 + bgVOFSValue_[bg];
    return bgBank_[TilemapWordAddressAt(bg, mapX, mapY)];
}

PPU::BgPixelSource PPU::DebugBgPixelSourceAtScreen(int bg, int x, int y) const {
    const int mapX = x + bgHOFSValue_[bg], mapY = y + 1 + bgVOFSValue_[bg];
    return {TilemapWordAddressAt(bg, mapX, mapY), mapX, mapY};
}

// Lightness is kept, hue comes from the tint: a luma at or below the tint
// colour's own scales the tint colour toward black, one above it blends it
// toward white. Black stays black and white stays white, but the darks in
// between are lifted (35% of the tint at the least) so a dark tile -- SMB2's
// grass -- still reads as its tint.
uint16_t PPU::TintColor(uint16_t bgr555, uint32_t rgb) {
    const int r = bgr555 & 0x1F, g = (bgr555 >> 5) & 0x1F, b = (bgr555 >> 10) & 0x1F;
    const double luma = (0.299 * r + 0.587 * g + 0.114 * b) / 31.0;
    const double tr = ((rgb >> 16) & 0xFF) / 255.0, tg = ((rgb >> 8) & 0xFF) / 255.0, tb = (rgb & 0xFF) / 255.0;
    const double tLuma = 0.299 * tr + 0.587 * tg + 0.114 * tb;
    auto channel = [&](double t) {
        double v;
        if (tLuma <= 0.0) {
            v = luma;
        } else if (luma <= 0.0) {
            v = 0.0;
        } else if (luma <= tLuma) {
            v = t * (0.35 + 0.65 * (luma / tLuma));
        } else {
            v = tLuma >= 1.0 ? 1.0 : t + (1.0 - t) * ((luma - tLuma) / (1.0 - tLuma));
        }
        const int c = static_cast<int>(v * 31.0 + 0.5);
        return c < 0 ? 0 : c > 31 ? 31 : c;
    };
    return static_cast<uint16_t>(channel(tr) | (channel(tg) << 5) | (channel(tb) << 10));
}

// Offset-per-tile (Modes 2, 4 and 6; Book I, the BG mode table's "offset
// change" modes). BG3 is not a picture in these modes: its tilemap is a
// table of per-column scroll values for BG1 and BG2. For each 8-pixel
// column of the screen after the first, the column's entry replaces the
// BG's scroll for that column, if the entry's enable bit for this BG is set
// (bit 13 for BG1, bit 14 for BG2):
//
//   * Modes 2 and 6: two entries per column -- BG3 map row BG3VOFS holds the
//     H offsets and the row 8 pixels below holds the V offsets.
//   * Mode 4: one entry; bit 15 says whether it is an H (0) or V (1) offset.
//   * An H offset replaces the coarse scroll only (bits 3-9); the BG's own
//     fine scroll (BGnHOFS & 7) is kept. A V offset replaces the whole
//     vertical scroll.
//   * The table is read at BG3's own scroll, coarse horizontally
//     (BG3HOFS & ~7) and without the one-line BG V gap.
//   * The leftmost column -- the partial one the fine scroll exposes -- is
//     never affected.
//
// Behaviour modelled on bsnes's ppu-fast (Line::renderBackground), adapted
// to this compositor's per-pixel shape and its y + 1 BG line convention.
// Mode 6's 512-pixel hi-res is not modelled by this PPU at all (a separate,
// pre-existing gap), so Mode 6 gets Mode 2's lookup at 256-pixel width.
// First consumer: SMB2U's title screen (docs/SMB2U_PORT_PLAN.md section 3).
void PPU::ApplyOffsetPerTile(int bg, int x, int y, int& mapX, int& mapY) const {
    const int mode = bgMode_ & 0x07;
    if ((mode != 2 && mode != 4 && mode != 6) || bg > 1) {
        return;
    }
    const int hscroll = bgHOFSValue_[bg];
    // Screen x of this pixel's column, plus the fine scroll: the column
    // holding screen x = 0 has offsetX 0 and is exempt.
    const int offsetX = (x + (hscroll & 7)) & ~7;
    if (offsetX < 8) {
        return;
    }
    const uint16_t validBit = static_cast<uint16_t>(0x2000 << bg);
    const int tableX = (offsetX - 8) + (bgHOFSValue_[2] & ~7);
    const int tableY = bgVOFSValue_[2];
    const uint16_t hEntry = TilemapEntryAt(2, tableX, tableY);
    // The replaced coordinates keep the entry's high bits (the flags); the
    // caller masks to the map size, which drops them -- as the hardware's
    // own map-size masking does.
    auto applyH = [&](uint16_t e) { mapX = x + (hscroll & 7) + (e & 0xFFF8); };
    auto applyV = [&](uint16_t e) { mapY = y + 1 + e; };
    if (mode == 4) {
        if (hEntry & validBit) {
            if (hEntry & 0x8000) {
                applyV(hEntry);
            } else {
                applyH(hEntry);
            }
        }
        return;
    }
    const uint16_t vEntry = TilemapEntryAt(2, tableX, tableY + 8);
    if (hEntry & validBit) {
        applyH(hEntry);
    }
    if (vEntry & validBit) {
        applyV(vEntry);
    }
}

// --- Rendering ---

PPU::BGPixel PPU::DecodeBGPixel(int bg, int x, int y) const {
    ApplyMosaic(bg, x, y);

    int bpp = BppForBG(bg);
    int tilesWide = 0, tilesHigh = 0;
    GetTilemapDims(bg, tilesWide, tilesHigh);
    bool use16 = UsesLargeTiles(bg);
    int tileSize = use16 ? 16 : 8;
    int mapPixelWidth = tilesWide * tileSize;
    int mapPixelHeight = tilesHigh * tileSize;
    uint16_t tilemapBase = TilemapBaseWords(bg);
    uint16_t charBase = CharBaseWords(bg);
    int wordsPerTile = bpp * 4;

    // The +1 is hardware, not a fudge: BG and OBJ vertical coordinates are
    // offset by one line. Book I Appendix A-10 labels the same physical
    // rows 1..224 for BG but 0..223 for OBJ and captions it "V coordinate
    // of BG and OBJ has one-line gap", and Appendix A-4 note 2 says "the
    // coordinate of the OBJ displayed is shifted down compared to the
    // coordinate of the BG displayed [non-interlace: 1 dot]". So with
    // BGnVOFS = V the first displayed scanline shows BG row V+1, while an
    // OBJ at V-position N has its top row on screen row N (which is why
    // DecodeSprite leaves sprite Y alone).
    int mapX = x + bgHOFSValue_[bg];
    int mapY = y + 1 + bgVOFSValue_[bg];
    ApplyOffsetPerTile(bg, x, y, mapX, mapY);
    int scrolledY = mapY & (mapPixelHeight - 1);
    int withinTileY = scrolledY % tileSize;
    int scrolledX = mapX & (mapPixelWidth - 1);
    int withinTileX = scrolledX % tileSize;

    (void)tilemapBase;
    const uint16_t entryWord = TilemapWordAddressAt(bg, scrolledX, scrolledY);
    uint16_t entry = static_cast<uint16_t>(vram_[entryWord * 2] | (vram_[entryWord * 2 + 1] << 8));
    int tileNumber = entry & 0x03FF;
    int paletteGroup = (entry >> 10) & 0x07;
    bool priority = (entry & 0x2000) != 0;
    bool xflip = (entry & 0x4000) != 0;
    bool yflip = (entry & 0x8000) != 0;

    int subCol = withinTileX / 8;
    int subRow = withinTileY / 8;
    int sub8X = withinTileX % 8;
    int sub8Y = withinTileY % 8;
    int subGrid = tileSize / 8;
    if (xflip) subCol = (subGrid - 1) - subCol;
    if (yflip) subRow = (subGrid - 1) - subRow;
    if (xflip) sub8X = 7 - sub8X;
    if (yflip) sub8Y = 7 - sub8Y;

    // 16x16 tiles are 4 adjacent 8x8 characters: N, N+1, N+16, N+17.
    int effectiveTile = (tileNumber + subRow * 16 + subCol) & 0x03FF;
    uint32_t charWordAddr = static_cast<uint32_t>(charBase) + effectiveTile * wordsPerTile;

    // A BG guest tag: the characters (and maybe the colours) from its bank.
    const uint8_t* chars = vram_.data();
    const uint8_t* bankColors = nullptr;
    if (!bgBankedWords_.empty()) {
        const uint8_t b = bgBank_[entryWord];
        if (b != 0 && !guestBanks_[b].vram.empty()) {
            chars = guestBanks_[b].vram.data();
            if (!guestBanks_[b].bgColors.empty()) bankColors = guestBanks_[b].bgColors.data();
        }
    }

    int colorIndex = 0;
    for (int planePair = 0; planePair < bpp / 2; ++planePair) {
        uint32_t rowByteAddr = (charWordAddr * 2 + planePair * 16 + sub8Y * 2) & 0xFFFF;
        uint8_t low = chars[rowByteAddr];
        uint8_t high = chars[rowByteAddr + 1];
        int bit = 7 - sub8X;
        int p0 = (low >> bit) & 1;
        int p1 = (high >> bit) & 1;
        colorIndex |= (p0 << (planePair * 2)) | (p1 << (planePair * 2 + 1));
    }

    if (colorIndex == 0) {
        return {false, false, 0};
    }

    if (bpp == 8 && (cgwsel_ & 0x01)) {
        return {true, priority, DirectColor(static_cast<uint8_t>(colorIndex), static_cast<uint8_t>(paletteGroup))};
    }

    int cgramIndex;
    if (bpp == 8) {
        cgramIndex = colorIndex; // direct 256-color, no palette grouping
    } else {
        cgramIndex = paletteGroup * (1 << bpp) + colorIndex;
        if ((bgMode_ & 0x07) == 0) {
            // Mode 0 gives each of the 4 BGs its own 32-color CGRAM bank.
            cgramIndex += bg * 32;
        }
    }
    cgramIndex &= 0xFF;
    uint16_t colorWord = static_cast<uint16_t>(cgram_[cgramIndex * 2] | (cgram_[cgramIndex * 2 + 1] << 8));
    if (bankColors != nullptr && cgramIndex < 0x80) {
        colorWord = static_cast<uint16_t>(bankColors[cgramIndex * 2] | (bankColors[cgramIndex * 2 + 1] << 8));
    }
    if (!bgTintedWords_.empty() && bgTint_[entryWord] != 0) {
        colorWord = TintColor(colorWord, bgTintColors_[bgTint_[entryWord]]);
    }
    return {true, priority, DecodeColor(colorWord)};
}

namespace {
int16_t SignExtend13(uint16_t value) {
    value &= 0x1FFF;
    return static_cast<int16_t>((value & 0x1000) ? (value | 0xE000) : value);
}
} // namespace

PPU::BGPixel PPU::DecodeMode7Layer(int x, int y, bool isBG2) const {
    int screenX = (m7sel_ & 0x01) ? (kScreenWidth - 1 - x) : x;
    int screenY = (m7sel_ & 0x02) ? (kScreenHeight - 1 - y) : y;

    // Best-effort transform: rotate/scale around (M7X, M7Y), then pan by
    // M7HOFS/M7VOFS in map space. Not yet cross-checked against real
    // hardware/games -- see the class comment in PPU.h.
    int hofs = SignExtend13(bgHOFSValue_[0]);
    int vofs = SignExtend13(bgVOFSValue_[0]);
    int xr = screenX - m7X_;
    int yr = screenY - m7Y_;
    int srcX = ((m7A_ * xr + m7B_ * yr) >> 8) + m7X_ + hofs;
    int srcY = ((m7C_ * xr + m7D_ * yr) >> 8) + m7Y_ + vofs;

    int tileCol, tileRow, localCol, localRow;
    bool inMap = srcX >= 0 && srcX < 1024 && srcY >= 0 && srcY < 1024;
    if (!inMap) {
        int screenOver = (m7sel_ >> 6) & 0x03;
        if (screenOver == 2) {
            return {false, false, 0}; // transparent outside the map
        }
        if (screenOver == 3) {
            tileCol = tileRow = 0; // fill with tile 0's graphic, wrapped sub-pixel
            localCol = ((srcX % 8) + 8) % 8;
            localRow = ((srcY % 8) + 8) % 8;
        } else {
            int wrappedX = ((srcX % 1024) + 1024) % 1024;
            int wrappedY = ((srcY % 1024) + 1024) % 1024;
            tileCol = wrappedX / 8;
            tileRow = wrappedY / 8;
            localCol = wrappedX % 8;
            localRow = wrappedY % 8;
        }
    } else {
        tileCol = srcX / 8;
        tileRow = srcY / 8;
        localCol = srcX % 8;
        localRow = srcY % 8;
    }

    int tilemapByte = vram_[(tileRow * 128 + tileCol) * 2]; // tilemap: low byte
    int tileNumber;
    if (setini_ & 0x40) { // EXTBG: bit7 picks BG1 vs BG2, bits0-6 are the tile number
        bool byteSelectsBG2 = (tilemapByte & 0x80) != 0;
        if (byteSelectsBG2 != isBG2) {
            return {false, false, 0}; // this map position belongs to the other layer
        }
        tileNumber = tilemapByte & 0x7F;
    } else {
        if (isBG2) {
            return {false, false, 0}; // no BG2 without EXTBG
        }
        tileNumber = tilemapByte;
    }
    int colorIndex = vram_[(tileNumber * 64 + localRow * 8 + localCol) * 2 + 1]; // chr: high byte, direct 8bpp
    if (colorIndex == 0) {
        return {false, false, 0};
    }
    if (cgwsel_ & 0x01) { // direct color mode; Mode 7 tiles have no palette-group bits
        return {true, false, DirectColor(static_cast<uint8_t>(colorIndex), 0)};
    }
    uint16_t colorWord = static_cast<uint16_t>(cgram_[colorIndex * 2] | (cgram_[colorIndex * 2 + 1] << 8));
    return {true, false, DecodeColor(colorWord)};
}

// --- Windows ---

uint8_t PPU::WindowSetting(int layer, int windowIndex) const {
    uint8_t reg;
    int shift;
    switch (layer) {
        case 0: reg = w2123_; shift = 0; break;
        case 1: reg = w2123_; shift = 4; break;
        case 2: reg = w2124_; shift = 0; break;
        case 3: reg = w2124_; shift = 4; break;
        case 4: reg = w2125_; shift = 0; break;
        default: reg = w2125_; shift = 4; break; // 5 = ColorMath
    }
    shift += windowIndex * 2;
    return (reg >> shift) & 0x03;
}

bool PPU::WindowExcludes(int layer, int x) const {
    uint8_t w1 = WindowSetting(layer, 0);
    uint8_t w2 = WindowSetting(layer, 1);
    bool w1Enabled = (w1 & 0x02) != 0;
    bool w2Enabled = (w2 & 0x02) != 0;
    if (!w1Enabled && !w2Enabled) {
        return false;
    }

    bool w1Inside = x >= win1Left_ && x <= win1Right_;
    bool w1Hide = w1Enabled && ((w1 & 0x01) ? !w1Inside : w1Inside);
    bool w2Inside = x >= win2Left_ && x <= win2Right_;
    bool w2Hide = w2Enabled && ((w2 & 0x01) ? !w2Inside : w2Inside);

    if (w1Enabled && !w2Enabled) return w1Hide;
    if (!w1Enabled && w2Enabled) return w2Hide;

    int logicShift = (layer <= 3) ? (layer * 2) : ((layer - 4) * 2);
    uint8_t logic = (layer <= 3) ? ((bgWindowLogic_ >> logicShift) & 0x03)
                                  : ((objColorWindowLogic_ >> logicShift) & 0x03);
    switch (logic) {
        case 0: return w1Hide || w2Hide;  // OR
        case 1: return w1Hide && w2Hide;  // AND
        case 2: return w1Hide != w2Hide;  // XOR
        default: return w1Hide == w2Hide; // XNOR
    }
}

// --- Color math / mosaic ---

uint32_t PPU::FixedColorRGBA() const {
    int fr = (fixedColorR_ << 3) | (fixedColorR_ >> 2);
    int fg = (fixedColorG_ << 3) | (fixedColorG_ >> 2);
    int fb = (fixedColorB_ << 3) | (fixedColorB_ >> 2);
    return static_cast<uint32_t>(fr) | (static_cast<uint32_t>(fg) << 8) | (static_cast<uint32_t>(fb) << 16) | 0xFF000000u;
}

uint32_t PPU::ApplyColorMath(uint32_t mainColorRGBA, uint32_t subColorRGBA, bool allowHalve) const {
    int r = static_cast<int>(mainColorRGBA & 0xFF);
    int g = static_cast<int>((mainColorRGBA >> 8) & 0xFF);
    int b = static_cast<int>((mainColorRGBA >> 16) & 0xFF);
    int sr = static_cast<int>(subColorRGBA & 0xFF);
    int sg = static_cast<int>((subColorRGBA >> 8) & 0xFF);
    int sb = static_cast<int>((subColorRGBA >> 16) & 0xFF);

    bool subtract = (cgadsub_ & 0x80) != 0;
    // CGADSUB bit 6 halves the result -- except over the sub-screen's
    // backdrop. The manual is explicit (Book I §2-27-6/§2-27-17): "The back
    // (color constant) area on the Sub-screen, will not become '1/2'".
    // `allowHalve` is false exactly where the caller substituted the fixed
    // color because the sub-screen composite had no opaque pixel.
    bool half = (cgadsub_ & 0x40) != 0 && allowHalve;
    auto combine = [&](int main, int sub) {
        int v = subtract ? (main - sub) : (main + sub);
        if (half) v /= 2;
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        return v;
    };

    r = combine(r, sr);
    g = combine(g, sg);
    b = combine(b, sb);
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) | 0xFF000000u;
}

void PPU::ApplyMosaic(int bg, int& x, int& y) const {
    if (!(mosaic_ & (1 << bg))) {
        return;
    }
    int blockSize = (mosaic_ >> 4) + 1;
    x -= x % blockSize;
    y -= y % blockSize;
}

namespace {

struct PriorityTier {
    int bg;            // unused when isSprite
    int priorityValue; // BG: 0/1 (tile priority bit). Sprite: 0-3 (OAM priority field).
    bool isSprite;
};

constexpr PriorityTier BG(int bg, int priorityValue) { return {bg, priorityValue, false}; }
constexpr PriorityTier OBJ(int priorityValue) { return {0, priorityValue, true}; }

// Result of picking a winning layer for one screen (main or sub) at one
// pixel. spritePalette is only meaningful when layer == 4 (OBJ) -- real
// hardware only lets color math see OBJ pixels using palettes 4-7.
struct LayerWinner {
    uint32_t color;
    int layer; // 0-3 = BG1-4, 4 = OBJ, 5 = backdrop
    int spritePalette;
};

// Front-to-back per-mode BG/sprite draw order, transcribed from common SNES
// hardware documentation (see the PPU.h class comment: not yet verified
// against real games). Mode 1's BG3-priority bit ($2105 bit3) is the one
// case where mode alone doesn't decide the order -- games use it to force
// a HUD/status-bar layer (typically BG3) above everything else.
int BuildPriorityOrder(uint8_t bgMode, PriorityTier* out) {
    switch (bgMode & 0x07) {
        case 0: {
            PriorityTier tiers[] = {
                OBJ(3), BG(0, 1), BG(1, 1), OBJ(2), BG(2, 1), BG(3, 1),
                OBJ(1), BG(0, 0), BG(1, 0), OBJ(0), BG(2, 0), BG(3, 0),
            };
            std::copy(std::begin(tiers), std::end(tiers), out);
            return static_cast<int>(std::size(tiers));
        }
        case 1: {
            if (bgMode & 0x08) {
                PriorityTier tiers[] = {
                    BG(2, 1), OBJ(3), BG(0, 1), BG(1, 1), OBJ(2),
                    BG(0, 0), BG(1, 0), OBJ(1), BG(2, 0), OBJ(0),
                };
                std::copy(std::begin(tiers), std::end(tiers), out);
                return static_cast<int>(std::size(tiers));
            }
            PriorityTier tiers[] = {
                OBJ(3), BG(0, 1), BG(1, 1), OBJ(2),
                BG(0, 0), BG(1, 0), OBJ(1), BG(2, 1), OBJ(0), BG(2, 0),
            };
            std::copy(std::begin(tiers), std::end(tiers), out);
            return static_cast<int>(std::size(tiers));
        }
        case 6: {
            PriorityTier tiers[] = {OBJ(3), BG(0, 1), OBJ(2), OBJ(1), BG(0, 0), OBJ(0)};
            std::copy(std::begin(tiers), std::end(tiers), out);
            return static_cast<int>(std::size(tiers));
        }
        default: { // modes 2-5: BG1+BG2 only (BG3 in 2/4/6 is an offset table, not a layer)
            PriorityTier tiers[] = {
                OBJ(3), BG(0, 1), OBJ(2), BG(1, 1), OBJ(1), BG(0, 0), OBJ(0), BG(1, 0),
            };
            std::copy(std::begin(tiers), std::end(tiers), out);
            return static_cast<int>(std::size(tiers));
        }
    }
}

} // namespace

void PPU::RenderFrame(uint32_t* framebufferRGBA, Bus& bus, HDMA& hdma, IRQ& irq) const {
    if (inidisp_ & 0x80) { // force blank
        for (int i = 0; i < kScreenWidth * kScreenHeight; ++i) {
            framebufferRGBA[i] = 0xFF000000u;
        }
        irq.FinishFrame(bus);
        return; // HDMA/IRQ don't run here -- see the class comment in PPU.h
    }

    irq.RunVBlankLines(bus); // the vertical blank before this frame
    hdma.InitFrame(bus); // does scanline 0's transfer too
    irq.InitFrame();

    // INIDISP, per scanline. Bits 0-3 are the master brightness, 0 (black)
    // to 15 (full), applied as a linear scale -- every fade in SMAS is this
    // register stepping by one per frame (Boot::IntroProcess01/03/04), so
    // without it a fade renders as a hard cut. Bit 7 is forced blank. Both
    // are sampled at the start of each line rather than once per frame,
    // because an IRQ or HDMA can change them mid-screen: SMB3's status-bar
    // split force-blanks two lines to hide its BG-mode switch. A frame that
    // *starts* force-blanked is still the early return above.
    uint8_t lineBrightness[kScreenHeight];
    bool lineBlank[kScreenHeight];
    auto sampleDisplay = [&](int y) {
        lineBlank[y] = (inidisp_ & 0x80) != 0;
        lineBrightness[y] = static_cast<uint8_t>(inidisp_ & 0x0F);
    };
    auto applyBrightness = [&]() {
        for (int y = 0; y < kScreenHeight; ++y) {
            uint32_t* row = framebufferRGBA + y * kScreenWidth;
            if (lineBlank[y]) {
                for (int x = 0; x < kScreenWidth; ++x) {
                    row[x] = 0xFF000000u;
                }
                continue;
            }
            const uint32_t brightness = lineBrightness[y];
            if (brightness == 15) {
                continue;
            }
            for (int x = 0; x < kScreenWidth; ++x) {
                uint32_t p = row[x];
                uint32_t c0 = ((p & 0xFF) * brightness) / 15;
                uint32_t c1 = (((p >> 8) & 0xFF) * brightness) / 15;
                uint32_t c2 = (((p >> 16) & 0xFF) * brightness) / 15;
                row[x] = (p & 0xFF000000u) | (c2 << 16) | (c1 << 8) | c0;
            }
        }
    };

    rangeOverFlag_ = false;
    timeOverFlag_ = false;

    uint16_t backdropWord = static_cast<uint16_t>(cgram_[0] | (cgram_[1] << 8));
    uint32_t backdrop = DecodeColor(backdropWord);

    if ((bgMode_ & 0x07) == 7) {
        // Mode 7 BG1 has no per-tile priority bit; EXTBG adds a second
        // layer (BG2) with its own single fixed priority, best-effort
        // slotted between OBJ3 and OBJ2: OBJ3, BG2, OBJ2, BG1, OBJ1, OBJ0.
        bool bg1MainActive = (tm_ & 0x01) != 0;
        bool bg2MainActive = (setini_ & 0x40) != 0 && (tm_ & 0x02) != 0;
        bool objMainActive = (tm_ & 0x10) != 0;
        bool bg1SubActive = (ts_ & 0x01) != 0;
        bool bg2SubActive = (setini_ & 0x40) != 0 && (ts_ & 0x02) != 0;
        bool objSubActive = (ts_ & 0x10) != 0;
        bool bg1Needed = bg1MainActive || bg1SubActive;
        bool bg2Needed = bg2MainActive || bg2SubActive;
        bool spritesNeeded = objMainActive || objSubActive;
        SpriteInfo sprites[128 + kMaxGuestObjs];
        int guestCount = 0;
        if (spritesNeeded) {
            for (int i = 0; i < 128; ++i) {
                sprites[i] = DecodeSprite(i);
            }
            guestCount = DecodeGuestObjs(sprites);
        }
        for (int y = 0; y < kScreenHeight; ++y) {
            if (y > 0) {
                hdma.RunScanline(bus);
                irq.RunScanline(bus);
            }
            sampleDisplay(y);
            if (lineBlank[y]) {
                continue; // applyBrightness blacks the line
            }
            int activeIndices[32 + kMaxGuestObjs];
            int activeCount = 0;
            if (spritesNeeded) {
                bool rangeOver, timeOver;
                activeCount = BuildScanlineSprites(sprites, guestCount, y, activeIndices, rangeOver, timeOver);
                rangeOverFlag_ = rangeOverFlag_ || rangeOver;
                timeOverFlag_ = timeOverFlag_ || timeOver;
            }
            for (int x = 0; x < kScreenWidth; ++x) {
                // Decoded once per pixel and shared between the main-screen
                // and sub-screen winner computations below (window exclusion
                // doesn't depend on which screen a layer lands on).
                BGPixel bg2 = (bg2Needed && !WindowExcludes(1, x)) ? DecodeMode7Layer(x, y, true) : BGPixel{false, false, 0};
                BGPixel bg1 = (bg1Needed && !WindowExcludes(0, x)) ? DecodeMode7Layer(x, y, false) : BGPixel{false, false, 0};
                SpritePixel sp{};
                bool spDecoded = false;
                auto spriteWins = [&](int prio) -> bool {
                    if (!spDecoded) {
                        sp = spritesNeeded ? DecodeSpritePixel(x, y, sprites, activeIndices, activeCount) : SpritePixel{};
                        spDecoded = true;
                    }
                    return sp.opaque && sp.priority == prio && !WindowExcludes(4, x);
                };

                // Front-to-back: OBJ3, BG2, OBJ2, BG1, OBJ1, OBJ0 (best-effort
                // EXTBG slot, see the class comment).
                auto computeWinner = [&](bool bg1Active, bool bg2Active, bool objActive) -> LayerWinner {
                    if (objActive && spriteWins(3)) return {sp.colorRGBA, 4, sp.palette};
                    if (bg2Active && bg2.opaque) return {bg2.colorRGBA, 1, 0};
                    if (objActive && spriteWins(2)) return {sp.colorRGBA, 4, sp.palette};
                    if (bg1Active && bg1.opaque) return {bg1.colorRGBA, 0, 0};
                    if (objActive && spriteWins(1)) return {sp.colorRGBA, 4, sp.palette};
                    if (objActive && spriteWins(0)) return {sp.colorRGBA, 4, sp.palette};
                    return {backdrop, 5, 0};
                };

                LayerWinner main = computeWinner(bg1MainActive, bg2MainActive, objMainActive);
                uint32_t result = main.color;
                bool colorMathEnabled = (cgadsub_ & (1 << main.layer)) != 0;
                if (main.layer == 4 && main.spritePalette < 4) {
                    colorMathEnabled = false; // OBJ color math only sees palettes 4-7
                }
                if (colorMathEnabled) {
                    bool insideColorMathWindow = WindowExcludes(5, x);
                    bool preventOutside = (cgwsel_ & 0x10) != 0;
                    bool preventInside = (cgwsel_ & 0x20) != 0;
                    bool prevented = (insideColorMathWindow && preventInside) || (!insideColorMathWindow && preventOutside);
                    if (!prevented) {
                        bool clipOutside = (cgwsel_ & 0x40) != 0;
                        bool clipInside = (cgwsel_ & 0x80) != 0;
                        bool clipToBlack = (insideColorMathWindow && clipInside) || (!insideColorMathWindow && clipOutside);
                        uint32_t mainForMath = clipToBlack ? (main.color & 0xFF000000u) : main.color;
                        uint32_t subColor = FixedColorRGBA();
                        bool subIsBackdrop = false;
                        if (cgwsel_ & 0x02) {
                            LayerWinner sub = computeWinner(bg1SubActive, bg2SubActive, objSubActive);
                            // A transparent sub-screen pixel contributes the
                            // FIXED color, not CGRAM color 0 -- see the
                            // Modes 0-6 path below for the real-game evidence.
                            subIsBackdrop = (sub.layer == 5);
                            subColor = subIsBackdrop ? FixedColorRGBA() : sub.color;
                        }
                        result = ApplyColorMath(mainForMath, subColor, !subIsBackdrop);
                    }
                }
                framebufferRGBA[y * kScreenWidth + x] = result;
            }
        }
        applyBrightness();
        irq.FinishFrame(bus);
        return;
    }

    // BGMODE, TM and TS are re-read at every scanline and the layer setup
    // below rebuilt whenever one of them changed: SMB3's status-bar IRQ
    // switches BG mode and the main-screen layers partway down the screen.
    // (A switch between Mode 7 and Modes 0-6 mid-frame is still not
    // modelled -- the path is chosen once, above -- and OAM is decoded once
    // per frame, so an HDMA channel writing OAM takes effect next frame.)
    PriorityTier tiers[12];
    int tierCount = 0;
    bool bgActiveMain[4], bgActiveSub[4];
    bool spritesActiveMain = false;
    bool spritesActiveSub = false;
    bool spritesNeeded = false;
    uint8_t layersForMode = 0xFF, layersForTm = 0, layersForTs = 0;
    bool haveLayers = false;
    SpriteInfo sprites[128 + kMaxGuestObjs];
    int guestCount = 0;
    bool spritesDecoded = false;
    auto refreshLayers = [&]() {
        if (haveLayers && layersForMode == bgMode_ && layersForTm == tm_ && layersForTs == ts_) {
            return;
        }
        haveLayers = true;
        layersForMode = bgMode_;
        layersForTm = tm_;
        layersForTs = ts_;
        tierCount = BuildPriorityOrder(bgMode_, tiers);
        for (int bg = 0; bg < 4; ++bg) {
            const bool valid = BppForBG(bg) > 0; // this mode gives the BG a tile-graphics layer at all
            bgActiveMain[bg] = valid && (tm_ & (1 << bg)) != 0;
            bgActiveSub[bg] = valid && (ts_ & (1 << bg)) != 0;
        }
        spritesActiveMain = (tm_ & 0x10) != 0;
        spritesActiveSub = (ts_ & 0x10) != 0;
        spritesNeeded = spritesActiveMain || spritesActiveSub;
        if (spritesNeeded && !spritesDecoded) {
            for (int i = 0; i < 128; ++i) {
                sprites[i] = DecodeSprite(i);
            }
            guestCount = DecodeGuestObjs(sprites);
            spritesDecoded = true;
        }
    };

    for (int y = 0; y < kScreenHeight; ++y) {
        if (y > 0) {
            hdma.RunScanline(bus);
            irq.RunScanline(bus);
        }
        sampleDisplay(y);
        if (lineBlank[y]) {
            continue; // applyBrightness blacks the line
        }
        refreshLayers();
        int activeIndices[32 + kMaxGuestObjs];
        int activeCount = 0;
        if (spritesNeeded) {
            bool rangeOver, timeOver;
            activeCount = BuildScanlineSprites(sprites, guestCount, y, activeIndices, rangeOver, timeOver);
            rangeOverFlag_ = rangeOverFlag_ || rangeOver;
            timeOverFlag_ = timeOverFlag_ || timeOver;
        }
        for (int x = 0; x < kScreenWidth; ++x) {
            // Decoded lazily and shared between the main-screen and
            // sub-screen winner computations below (a layer's pixel content
            // doesn't depend on which screen it's being composited for).
            BGPixel pixels[4]{};
            bool decoded[4] = {false, false, false, false};
            SpritePixel spritePixel{};
            bool spriteDecoded = false;

            // Runs the mode's front-to-back BG/sprite priority stack gated
            // by `bgActiveMask`/`spritesActiveFlag` (the main screen's $212C
            // bits or the sub-screen's $212D bits) and returns the winning
            // color and layer index (0-3 = BG1-4, 4 = OBJ, 5 = backdrop).
            auto computeWinner = [&](const bool* bgActiveMask, bool spritesActiveFlag) -> LayerWinner {
                for (int t = 0; t < tierCount; ++t) {
                    if (tiers[t].isSprite) {
                        if (!spritesActiveFlag) {
                            continue;
                        }
                        if (!spriteDecoded) {
                            spritePixel = spritesNeeded
                                ? DecodeSpritePixel(x, y, sprites, activeIndices, activeCount)
                                : SpritePixel{};
                            spriteDecoded = true;
                        }
                        if (spritePixel.opaque && spritePixel.priority == tiers[t].priorityValue &&
                            !WindowExcludes(4, x)) {
                            return {spritePixel.colorRGBA, 4, spritePixel.palette};
                        }
                        continue;
                    }
                    int bg = tiers[t].bg;
                    if (!bgActiveMask[bg]) {
                        continue;
                    }
                    if (!decoded[bg]) {
                        pixels[bg] = DecodeBGPixel(bg, x, y);
                        decoded[bg] = true;
                    }
                    if (pixels[bg].opaque && pixels[bg].priority == (tiers[t].priorityValue != 0) &&
                        !WindowExcludes(bg, x)) {
                        return {pixels[bg].colorRGBA, bg, 0};
                    }
                }
                return {backdrop, 5, 0};
            };

            LayerWinner main = computeWinner(bgActiveMain, spritesActiveMain);
            uint32_t result = main.color;
            bool colorMathEnabled = (cgadsub_ & (1 << main.layer)) != 0;
            if (main.layer == 4 && main.spritePalette < 4) {
                colorMathEnabled = false; // OBJ color math only sees palettes 4-7
            }
            if (colorMathEnabled) {
                bool insideColorMathWindow = WindowExcludes(5, x);
                bool preventOutside = (cgwsel_ & 0x10) != 0;
                bool preventInside = (cgwsel_ & 0x20) != 0;
                bool prevented = (insideColorMathWindow && preventInside) || (!insideColorMathWindow && preventOutside);
                if (!prevented) {
                    bool clipOutside = (cgwsel_ & 0x40) != 0;
                    bool clipInside = (cgwsel_ & 0x80) != 0;
                    bool clipToBlack = (insideColorMathWindow && clipInside) || (!insideColorMathWindow && clipOutside);
                    uint32_t mainForMath = clipToBlack ? (main.color & 0xFF000000u) : main.color;
                    uint32_t subColor = FixedColorRGBA();
                    bool subIsBackdrop = false;
                    if (cgwsel_ & 0x02) {
                        // Hardware rule: with "add sub-screen" set, a pixel
                        // where the sub-screen has no opaque layer blends
                        // against the FIXED color ($2132), not CGRAM color 0.
                        // SMAS's title screen leans on this: main screen is
                        // BG2 only, characters/logo live on the sub-screen,
                        // and the whole sky is backdrop-only color math
                        // against fixed color $55A5 (lit) / $4521 (dark) --
                        // confirmed from a live Mesen register dump of the
                        // real ROM; using color 0 here rendered that sky black.
                        LayerWinner sub = computeWinner(bgActiveSub, spritesActiveSub);
                        subIsBackdrop = (sub.layer == 5);
                        subColor = subIsBackdrop ? FixedColorRGBA() : sub.color;
                    }
                    result = ApplyColorMath(mainForMath, subColor, !subIsBackdrop);
                }
            }
            framebufferRGBA[y * kScreenWidth + x] = result;
        }
    }
    applyBrightness();
    irq.FinishFrame(bus);
}

// --- Bus wiring ---

void PPU::AttachToBus(Bus& bus) {
    // Machine snapshots (Bus::TakeSnapshot): the whole PPU, VRAM to the
    // write latches.
    bus.AddSnapshotParticipant([this] { return std::static_pointer_cast<void>(std::make_shared<PPU>(*this)); },
                               [this](const std::shared_ptr<void>& p) {
                                   // The banks set outsideSnapshots stay as they are.
                                   std::vector<std::pair<size_t, GuestBank>> kept;
                                   for (size_t b = 0; b < guestBanks_.size(); ++b) {
                                       if (guestBanks_[b].outsideSnapshots) kept.emplace_back(b, std::move(guestBanks_[b]));
                                   }
                                   *this = *static_cast<const PPU*>(p.get());
                                   for (auto& [b, bank] : kept) guestBanks_[b] = std::move(bank);
                               });
    bus.MapRegister(0x2100, 0x2100, nullptr, [this](uint16_t, uint8_t v) { inidisp_ = v; });
    bus.MapRegister(0x2101, 0x2101, nullptr, [this](uint16_t, uint8_t v) { obsel_ = v; });
    bus.MapRegister(0x2105, 0x2105, nullptr, [this](uint16_t, uint8_t v) { bgMode_ = v; });
    bus.MapRegister(0x2106, 0x2106, nullptr, [this](uint16_t, uint8_t v) { mosaic_ = v; });
    bus.MapRegister(0x2107, 0x210A, nullptr, [this](uint16_t offset, uint8_t v) {
        bgSC_[offset - 0x2107] = v;
    });
    bus.MapRegister(0x210B, 0x210B, nullptr, [this](uint16_t, uint8_t v) { bgNBA_[0] = v; });
    bus.MapRegister(0x210C, 0x210C, nullptr, [this](uint16_t, uint8_t v) { bgNBA_[1] = v; });
    bus.MapRegister(0x210D, 0x2114, nullptr, [this](uint16_t offset, uint8_t v) {
        // BGxHOFS/VOFS share one write latch across all eight registers;
        // interleaving writes to different BGs corrupts them, matching
        // hardware. Exact bit-truncation on the combine is approximated.
        int reg = offset - 0x210D;
        int bg = reg / 2;
        bool isVert = (reg % 2) != 0;
        uint16_t combined = static_cast<uint16_t>((v << 8) | bgScrollLatch_);
        if (isVert) {
            bgVOFSValue_[bg] = combined;
        } else {
            bgHOFSValue_[bg] = combined;
        }
        bgScrollLatch_ = v;
    });
    bus.MapRegister(0x211A, 0x211A, nullptr, [this](uint16_t, uint8_t v) { m7sel_ = v; });
    bus.MapRegister(0x2133, 0x2133, nullptr, [this](uint16_t, uint8_t v) { setini_ = v; });
    bus.MapRegister(0x211B, 0x2120, nullptr, [this](uint16_t offset, uint8_t v) {
        // M7A-M7D/M7X/M7Y share one write latch, separate from the BG
        // scroll latch above (same two-byte-combine pattern as BGxHOFS/VOFS).
        uint16_t combined = static_cast<uint16_t>((v << 8) | m7Latch_);
        switch (offset) {
            case 0x211B: m7A_ = static_cast<int16_t>(combined); break;
            case 0x211C:
                m7B_ = static_cast<int16_t>(combined);
                m7BLastByte_ = v; // the multiplier's 8-bit operand (MPYL-MPYH below)
                break;
            case 0x211D: m7C_ = static_cast<int16_t>(combined); break;
            case 0x211E: m7D_ = static_cast<int16_t>(combined); break;
            case 0x211F: m7X_ = SignExtend13(combined); break;
            case 0x2120: m7Y_ = SignExtend13(combined); break;
        }
        m7Latch_ = v;
    });
    bus.MapRegister(0x2115, 0x2115, nullptr, [this](uint16_t, uint8_t v) { vmain_ = v; });
    bus.MapRegister(0x2116, 0x2116, nullptr, [this](uint16_t, uint8_t v) {
        vramAddress_ = (vramAddress_ & 0xFF00) | v;
        LatchVRAMPrefetch();
    });
    bus.MapRegister(0x2117, 0x2117, nullptr, [this](uint16_t, uint8_t v) {
        vramAddress_ = static_cast<uint16_t>((vramAddress_ & 0x00FF) | (v << 8));
        LatchVRAMPrefetch();
    });
    bus.MapRegister(0x2118, 0x2119, nullptr, [this](uint16_t offset, uint8_t v) {
        WriteVRAMPort(offset, v);
    });
    bus.MapRegister(0x2121, 0x2121, nullptr, [this](uint16_t, uint8_t v) {
        cgramAddress_ = v;
        cgramWriteHigh_ = false;
        cgramReadHigh_ = false;
    });
    bus.MapRegister(0x2122, 0x2122, nullptr, [this](uint16_t, uint8_t v) { WriteCGRAMPort(v); });
    bus.MapRegister(0x2102, 0x2103, nullptr, [this](uint16_t offset, uint8_t v) {
        WriteOAMAddress(offset, v);
    });
    bus.MapRegister(0x2104, 0x2104, nullptr, [this](uint16_t, uint8_t v) { WriteOAMPort(v); });
    bus.MapRegister(0x2123, 0x2123, nullptr, [this](uint16_t, uint8_t v) { w2123_ = v; });
    bus.MapRegister(0x2124, 0x2124, nullptr, [this](uint16_t, uint8_t v) { w2124_ = v; });
    bus.MapRegister(0x2125, 0x2125, nullptr, [this](uint16_t, uint8_t v) { w2125_ = v; });
    bus.MapRegister(0x2126, 0x2126, nullptr, [this](uint16_t, uint8_t v) { win1Left_ = v; });
    bus.MapRegister(0x2127, 0x2127, nullptr, [this](uint16_t, uint8_t v) { win1Right_ = v; });
    bus.MapRegister(0x2128, 0x2128, nullptr, [this](uint16_t, uint8_t v) { win2Left_ = v; });
    bus.MapRegister(0x2129, 0x2129, nullptr, [this](uint16_t, uint8_t v) { win2Right_ = v; });
    bus.MapRegister(0x212A, 0x212A, nullptr, [this](uint16_t, uint8_t v) { bgWindowLogic_ = v; });
    bus.MapRegister(0x212B, 0x212B, nullptr, [this](uint16_t, uint8_t v) { objColorWindowLogic_ = v; });
    bus.MapRegister(0x212C, 0x212C, nullptr, [this](uint16_t, uint8_t v) { tm_ = v; });
    bus.MapRegister(0x212D, 0x212D, nullptr, [this](uint16_t, uint8_t v) { ts_ = v; });
    bus.MapRegister(0x2130, 0x2130, nullptr, [this](uint16_t, uint8_t v) { cgwsel_ = v; });
    bus.MapRegister(0x2131, 0x2131, nullptr, [this](uint16_t, uint8_t v) { cgadsub_ = v; });
    bus.MapRegister(0x2132, 0x2132, nullptr, [this](uint16_t, uint8_t v) {
        uint8_t intensity = v & 0x1F;
        if (v & 0x20) fixedColorR_ = intensity;
        if (v & 0x40) fixedColorG_ = intensity;
        if (v & 0x80) fixedColorB_ = intensity;
    });

    // MPYL/MPYM/MPYH ($2134-$2136): the signed product of M7A (16-bit) and
    // the most recent byte written to M7B (8-bit), 24 bits, available at
    // once. Games use it as a fast multiplier outside Mode 7 -- and SMB2U,
    // through the SMAS shell's InitializeSelectedRAM ($00868E), as a
    // constant DMA source: M7A = 1, M7B = the fill byte, then a B->A DMA
    // from $2134 fills WRAM with that byte.
    bus.MapRegister(0x2134, 0x2136, [this](uint16_t offset) -> uint8_t {
        const int32_t product = static_cast<int32_t>(m7A_) * static_cast<int8_t>(m7BLastByte_);
        return static_cast<uint8_t>((product >> (8 * (offset - 0x2134))) & 0xFF);
    }, nullptr);
    bus.MapRegister(0x2138, 0x2138, [this](uint16_t) -> uint8_t { return ReadOAMPort(); }, nullptr);
    bus.MapRegister(0x2139, 0x213A, [this](uint16_t offset) -> uint8_t { return ReadVRAMPort(offset); }, nullptr);
    bus.MapRegister(0x213B, 0x213B, [this](uint16_t) -> uint8_t { return ReadCGRAMPort(); }, nullptr);
    bus.MapRegister(0x213E, 0x213E, [this](uint16_t) -> uint8_t {
        uint8_t v = 0x01; // PPU1 version number (bits0-3); arbitrary nonzero value
        if (rangeOverFlag_) v |= 0x40;
        if (timeOverFlag_) v |= 0x80;
        return v;
    }, nullptr);

    // $2137 SLHV: reading latches the H/V counters (the value read is open
    // bus; 0 here). $213C OPHCT / $213D OPVCT: each read returns the low 8
    // bits, then bit 8, alternating on its own flip-flop; $213F resets both.
    // There is no beam position in a translated port, so the latched values
    // come from a source the game installs (see SetHVCounterSource).
    bus.MapRegister(0x2137, 0x2137, [this](uint16_t) -> uint8_t {
        latchedH_ = latchedV_ = 0;
        if (hvCounterSource_) {
            hvCounterSource_(latchedH_, latchedV_);
        }
        latchedH_ &= 0x1FF;
        latchedV_ &= 0x1FF;
        hvLatched_ = true;
        return 0x00;
    }, nullptr);
    bus.MapRegister(0x213C, 0x213D, [this](uint16_t offset) -> uint8_t {
        bool& high = offset == 0x213C ? ophctHigh_ : opvctHigh_;
        const uint16_t value = offset == 0x213C ? latchedH_ : latchedV_;
        const uint8_t out = high ? static_cast<uint8_t>(value >> 8) : static_cast<uint8_t>(value);
        high = !high;
        return out;
    }, nullptr);
    bus.MapRegister(0x213F, 0x213F, [this](uint16_t) -> uint8_t {
        // STAT78: bit 6 = counters latched since the last read, bit 4 = 0
        // (NTSC), bits 0-3 = PPU2 version (3).
        const uint8_t v = static_cast<uint8_t>((hvLatched_ ? 0x40 : 0x00) | 0x03);
        hvLatched_ = false;
        ophctHigh_ = opvctHigh_ = false;
        return v;
    }, nullptr);
}

void PPU::SetHVCounterSource(HVCounterSource source) {
    hvCounterSource_ = std::move(source);
}

} // namespace Soup
