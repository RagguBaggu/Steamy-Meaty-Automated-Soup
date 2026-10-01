#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Content packs' binary chunks (docs/EDITOR_PLAN.md §5): the record format of
// Randomizer/Record.h -- tag u32, length u32, payload, little-endian -- with
// 32-bit array lengths, since a level or a graphics patch can pass 64 KB.
// Readers skip chunks they do not know, so a newer pack still opens.
namespace Packs {

constexpr uint32_t Tag(char a, char b, char c, char d) {
    return static_cast<uint32_t>(static_cast<uint8_t>(a)) | (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24);
}

class Writer {
public:
    void U8(uint8_t v) { out_.push_back(v); }
    void U16(uint16_t v);
    void U32(uint32_t v);
    void I16(int16_t v) { U16(static_cast<uint16_t>(v)); }
    void Bytes(const std::vector<uint8_t>& v);
    void String(const std::string& s);
    // A nested chunk: `body` is its payload, already written.
    void Chunk(uint32_t tag, const Writer& body);
    const std::vector<uint8_t>& Data() const { return out_; }

private:
    std::vector<uint8_t> out_;
};

class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    explicit Reader(const std::vector<uint8_t>& v) : Reader(v.data(), v.size()) {}
    uint8_t U8();
    uint16_t U16();
    uint32_t U32();
    int16_t I16() { return static_cast<int16_t>(U16()); }
    std::vector<uint8_t> Bytes();
    std::string String();
    // The next chunk's tag and a reader over its payload; false at the end.
    bool NextChunk(uint32_t& tag, Reader& body);
    bool AtEnd() const { return at_ >= size_; }
    // False once any read ran past the end: everything read since is zero.
    bool Ok() const { return ok_; }

private:
    bool Take(size_t n);
    const uint8_t* data_;
    size_t size_;
    size_t at_ = 0;
    bool ok_ = true;
};

} // namespace Packs
