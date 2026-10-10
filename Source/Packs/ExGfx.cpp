#include "Packs/ExGfx.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <sstream>

namespace Packs {

std::optional<std::vector<uint8_t>> DecompressLz2(const uint8_t* data, size_t size, size_t* consumed, size_t limit) {
    std::vector<uint8_t> out;
    size_t at = 0;
    auto next = [&](uint8_t& b) {
        if (at >= size) return false;
        b = data[at++];
        return true;
    };
    for (;;) {
        uint8_t command = 0;
        if (!next(command)) return std::nullopt;
        if (command == 0xFF) break;
        uint8_t operation;
        size_t length;
        if ((command & 0xE0) != 0xE0) {
            operation = static_cast<uint8_t>(command >> 5);
            length = (command & 0x1F) + 1u;
        } else {
            operation = static_cast<uint8_t>((command >> 2) & 0x07);
            uint8_t low = 0;
            if (!next(low)) return std::nullopt;
            length = ((static_cast<size_t>(command & 0x03) << 8) | low) + 1u;
        }
        if (out.size() + length > limit) return std::nullopt;
        if (operation == 0) {
            for (size_t i = 0; i < length; ++i) {
                uint8_t b = 0;
                if (!next(b)) return std::nullopt;
                out.push_back(b);
            }
        } else if (operation >= 4) {
            // A copy from earlier output, at a big-endian offset from the
            // start (SMB3 takes every 1xx operation so; LC_LZ2 writes 100).
            uint8_t hi = 0, lo = 0;
            if (!next(hi) || !next(lo)) return std::nullopt;
            size_t from = (static_cast<size_t>(hi) << 8) | lo;
            for (size_t i = 0; i < length; ++i, ++from) {
                if (from >= out.size()) return std::nullopt;
                out.push_back(out[from]);
            }
        } else if (operation == 1) {
            uint8_t b = 0;
            if (!next(b)) return std::nullopt;
            out.insert(out.end(), length, b);
        } else if (operation == 2) {
            uint8_t first = 0, second = 0;
            if (!next(first) || !next(second)) return std::nullopt;
            for (size_t i = 0; i < length; ++i) out.push_back(i % 2 == 0 ? first : second);
        } else {
            uint8_t b = 0;
            if (!next(b)) return std::nullopt;
            for (size_t i = 0; i < length; ++i) out.push_back(b++);
        }
    }
    if (consumed) *consumed = at;
    return out;
}

std::vector<uint8_t> EncodeLz2Literal(const std::vector<uint8_t>& bytes) {
    std::vector<uint8_t> out;
    for (size_t at = 0; at < bytes.size();) {
        const size_t n = std::min<size_t>(bytes.size() - at, 0x400);
        if (n <= 32) {
            out.push_back(static_cast<uint8_t>(n - 1)); // 000, the short form
        } else {
            out.push_back(static_cast<uint8_t>(0xE0 | ((n - 1) >> 8))); // 111 000, the long form
            out.push_back(static_cast<uint8_t>(n - 1));
        }
        out.insert(out.end(), bytes.begin() + static_cast<ptrdiff_t>(at), bytes.begin() + static_cast<ptrdiff_t>(at + n));
        at += n;
    }
    out.push_back(0xFF);
    return out;
}

std::optional<ExGfx> ReadExGfx(const std::vector<uint8_t>& file, int bpp, std::string& error) {
    if (bpp != 4 && bpp != 2) {
        error = "graphics are 4bpp or 2bpp";
        return std::nullopt;
    }
    ExGfx gfx;
    gfx.bpp = bpp;
    size_t consumed = 0;
    if (std::optional<std::vector<uint8_t>> lz = DecompressLz2(file.data(), file.size(), &consumed);
        lz && consumed == file.size() && !lz->empty() && lz->size() % gfx.TileBytes() == 0) {
        gfx.tiles = std::move(*lz);
        gfx.format = ExGfxFormat::Lz2;
        return gfx;
    }
    if (file.empty() || file.size() % gfx.TileBytes() != 0) {
        error = "neither LC_LZ2 nor whole " + std::to_string(bpp) + "bpp tiles (" + std::to_string(file.size()) + " bytes)";
        return std::nullopt;
    }
    gfx.tiles = file;
    return gfx;
}

namespace {

std::optional<std::vector<uint8_t>> ReadFile(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot read " + path.string();
        return std::nullopt;
    }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

} // namespace

std::optional<ExGfx> LoadExGfx(const std::filesystem::path& path, int bpp, std::string& error) {
    const std::optional<std::vector<uint8_t>> file = ReadFile(path, error);
    return file ? ReadExGfx(*file, bpp, error) : std::nullopt;
}

uint16_t SnesColour(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

std::array<uint8_t, 16> NearestColourMap(const std::array<uint16_t, 16>& from, const std::array<uint16_t, 16>& to, int count) {
    std::array<uint8_t, 16> map{};
    for (size_t i = 1; i < 16; ++i) {
        int best = -1;
        for (size_t j = 1; j < static_cast<size_t>(std::clamp(count, 2, 16)); ++j) {
            const int dr = static_cast<int>(from[i] & 0x1F) - static_cast<int>(to[j] & 0x1F);
            const int dg = static_cast<int>((from[i] >> 5) & 0x1F) - static_cast<int>((to[j] >> 5) & 0x1F);
            const int db = static_cast<int>((from[i] >> 10) & 0x1F) - static_cast<int>((to[j] >> 10) & 0x1F);
            const int d = dr * dr + dg * dg + db * db;
            if (best < 0 || d < best) best = d, map[i] = static_cast<uint8_t>(j);
        }
    }
    return map;
}

uint32_t Rgba(uint16_t snes) {
    auto channel = [](uint32_t five) { return (five << 3) | (five >> 2); };
    return 0xFF000000u | channel(snes & 0x1F) | channel((snes >> 5) & 0x1F) << 8 | channel((snes >> 10) & 0x1F) << 16;
}

std::optional<ExPalette> ReadExPalette(const std::vector<uint8_t>& file, std::string& error) {
    ExPalette pal;
    if (file.size() == 514) { // .mw3
        for (size_t i = 0; i < 256; ++i) pal.colours[i] = static_cast<uint16_t>((file[2 * i] | file[2 * i + 1] << 8) & 0x7FFF);
        pal.backArea = static_cast<uint16_t>((file[512] | file[513] << 8) & 0x7FFF);
        return pal;
    }
    if (file.size() == 768) { // raw .pal, 8-bit RGB
        for (size_t i = 0; i < 256; ++i) pal.colours[i] = SnesColour(file[3 * i], file[3 * i + 1], file[3 * i + 2]);
        return pal;
    }
    // JASC-PAL: "JASC-PAL", "0100", a count, then "r g b" lines.
    const std::string text(file.begin(), file.end());
    std::istringstream in(text);
    std::string magic, version;
    int count = 0;
    if (in >> magic >> version >> count && magic == "JASC-PAL" && count > 0 && count <= 256) {
        for (int i = 0; i < count; ++i) {
            int r = 0, g = 0, b = 0;
            if (!(in >> r >> g >> b)) {
                error = "the JASC palette ends early";
                return std::nullopt;
            }
            pal.colours[static_cast<size_t>(i)] = SnesColour(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
        }
        return pal;
    }
    error = "not a palette this reads (.mw3: 514 bytes; .pal: 768 bytes of RGB, or JASC text)";
    return std::nullopt;
}

std::optional<ExPalette> LoadExPalette(const std::filesystem::path& path, std::string& error) {
    const std::optional<std::vector<uint8_t>> file = ReadFile(path, error);
    return file ? ReadExPalette(*file, error) : std::nullopt;
}

std::array<uint8_t, 64> DecodeTile(const uint8_t* bytes, int bpp) {
    // Planes 0-1 interleaved in the first 16 bytes (row by row), planes 2-3
    // in the next 16.
    std::array<uint8_t, 64> px{};
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const int bit = 7 - x;
            uint8_t v = static_cast<uint8_t>(((bytes[2 * y] >> bit) & 1) | (((bytes[2 * y + 1] >> bit) & 1) << 1));
            if (bpp == 4) {
                v |= static_cast<uint8_t>((((bytes[16 + 2 * y] >> bit) & 1) << 2) | (((bytes[16 + 2 * y + 1] >> bit) & 1) << 3));
            }
            px[static_cast<size_t>(y * 8 + x)] = v;
        }
    }
    return px;
}

void EncodeTile(const std::array<uint8_t, 64>& pixels, int bpp, uint8_t* bytes) {
    const int n = bpp == 4 ? 32 : 16;
    for (int i = 0; i < n; ++i) bytes[i] = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const uint8_t v = pixels[static_cast<size_t>(y * 8 + x)];
            const uint8_t bit = static_cast<uint8_t>(0x80 >> x);
            if (v & 1) bytes[2 * y] |= bit;
            if (v & 2) bytes[2 * y + 1] |= bit;
            if (bpp == 4) {
                if (v & 4) bytes[16 + 2 * y] |= bit;
                if (v & 8) bytes[16 + 2 * y + 1] |= bit;
            }
        }
    }
}

} // namespace Packs
