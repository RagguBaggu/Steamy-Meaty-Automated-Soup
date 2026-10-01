#include "Packs/ChunkIO.h"

namespace Packs {

void Writer::U16(uint16_t v) {
    U8(static_cast<uint8_t>(v));
    U8(static_cast<uint8_t>(v >> 8));
}

void Writer::U32(uint32_t v) {
    U16(static_cast<uint16_t>(v));
    U16(static_cast<uint16_t>(v >> 16));
}

void Writer::Bytes(const std::vector<uint8_t>& v) {
    U32(static_cast<uint32_t>(v.size()));
    out_.insert(out_.end(), v.begin(), v.end());
}

void Writer::String(const std::string& s) {
    Bytes(std::vector<uint8_t>(s.begin(), s.end()));
}

void Writer::Chunk(uint32_t tag, const Writer& body) {
    U32(tag);
    Bytes(body.out_);
}

bool Reader::Take(size_t n) {
    if (!ok_ || n > size_ - at_) {
        ok_ = false;
        return false;
    }
    return true;
}

uint8_t Reader::U8() {
    if (!Take(1)) return 0;
    return data_[at_++];
}

uint16_t Reader::U16() {
    const uint8_t lo = U8();
    return static_cast<uint16_t>(lo | (U8() << 8));
}

uint32_t Reader::U32() {
    const uint16_t lo = U16();
    return lo | (static_cast<uint32_t>(U16()) << 16);
}

std::vector<uint8_t> Reader::Bytes() {
    const uint32_t n = U32();
    if (!Take(n)) return {};
    std::vector<uint8_t> v(data_ + at_, data_ + at_ + n);
    at_ += n;
    return v;
}

std::string Reader::String() {
    const std::vector<uint8_t> v = Bytes();
    return std::string(v.begin(), v.end());
}

bool Reader::NextChunk(uint32_t& tag, Reader& body) {
    if (AtEnd() || !ok_) return false;
    tag = U32();
    const uint32_t n = U32();
    if (!Take(n)) return false;
    body = Reader(data_ + at_, n);
    at_ += n;
    return true;
}

} // namespace Packs
