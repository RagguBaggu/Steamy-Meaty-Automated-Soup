#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Importing SMW ExGFX for a reskin (docs/EDITOR_PLAN.md, E6 step 3).
//  - Graphics: Lunar Magic's ExGFX files, as SMW Central shares them, are
//    SNES tiles -- 4bpp (32 bytes a tile) for backgrounds and foregrounds,
//    2bpp (16 bytes) for Layer 3 -- stored raw or LC_LZ2-compressed.
//  - Palettes: .pal (256 colours as 8-bit RGB, 768 bytes; or the JASC text
//    format) and .mw3 (Lunar Magic's: 256 SNES colours, little-endian
//    BGR555, then the back-area colour; 514 bytes).
namespace Packs {

// LC_LZ2, as Lunar Magic writes it and SMB3's own decompressor reads it
// (Games/SMB3/Common.cpp: a command byte, its top three bits the operation
// -- copy, byte fill, word fill, increasing fill, a copy from earlier output
// at a big-endian offset -- its low five a length - 1; 111 for a long
// command with a 10-bit length; $FF ends it). Nothing if the stream is cut
// short, reaches back past its start, or would pass `limit` bytes.
// `consumed`, when given, is how many input bytes it took, the $FF included.
std::optional<std::vector<uint8_t>> DecompressLz2(const uint8_t* data, size_t size, size_t* consumed = nullptr,
                                                  size_t limit = 0x10000);

// `bytes` as an LC_LZ2 stream of copies alone (a valid stream any decoder
// reads, if no smaller): for test files and for writing one back out.
std::vector<uint8_t> EncodeLz2Literal(const std::vector<uint8_t>& bytes);

enum class ExGfxFormat : uint8_t { Raw, Lz2 };

struct ExGfx {
    std::vector<uint8_t> tiles; // decompressed
    ExGfxFormat format = ExGfxFormat::Raw;
    int bpp = 4;                // 4 or 2
    size_t TileBytes() const { return bpp == 2 ? 16 : 32; }
    size_t Tiles() const { return tiles.size() / TileBytes(); }
};

// An ExGFX file's bytes as tiles. `bpp` is what the file holds (4, or 2 for
// a Layer 3 file). LC_LZ2 is taken when the whole file is one stream ending
// at its $FF and decompresses to whole tiles; otherwise the bytes are raw,
// which must be whole tiles too. Nothing, with `error`, for anything else.
std::optional<ExGfx> ReadExGfx(const std::vector<uint8_t>& file, int bpp, std::string& error);
std::optional<ExGfx> LoadExGfx(const std::filesystem::path& path, int bpp, std::string& error);

// A palette: 256 SNES colours (BGR555), and the back-area colour when the
// file has one.
struct ExPalette {
    std::array<uint16_t, 256> colours{};
    std::optional<uint16_t> backArea;
};
std::optional<ExPalette> ReadExPalette(const std::vector<uint8_t>& file, std::string& error);
std::optional<ExPalette> LoadExPalette(const std::filesystem::path& path, std::string& error);

// 8-bit RGB as the SNES holds it (BGR555, the low bits dropped), and back.
uint16_t SnesColour(uint8_t r, uint8_t g, uint8_t b);
uint32_t Rgba(uint16_t snes); // 0xAABBGGRR, opaque

// Colour matching: for each index 1-15 of an ExGFX row (`from`), the index
// 1-15 of `to` whose colour is nearest (BGR555, squared distance per
// channel; the lowest index on a tie). Index 0 -- transparent -- stays 0.
// Only `to`'s indexes 1 to count - 1 are taken (4 for a 2bpp tile).
std::array<uint8_t, 16> NearestColourMap(const std::array<uint16_t, 16>& from, const std::array<uint16_t, 16>& to, int count = 16);

// One tile's pixels (8x8 colour indexes 0-15, row by row) from SNES planar
// bytes, and back; a 2bpp tile reads as indexes 0-3.
std::array<uint8_t, 64> DecodeTile(const uint8_t* bytes, int bpp);
void EncodeTile(const std::array<uint8_t, 64>& pixels, int bpp, uint8_t* bytes);

} // namespace Packs
