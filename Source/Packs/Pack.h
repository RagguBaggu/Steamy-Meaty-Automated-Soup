#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// A content pack (docs/EDITOR_PLAN.md §5): levels in each game's own format,
// and where they are played. On disk it is a folder:
//   pack.json    what a person reads -- the name, author, credits, format
//                version, and which slot plays which level;
//   content.bin  the levels' bytes, as chunks (Packs/ChunkIO.h).
// A pack never holds Nintendo's bytes except where a level started from a
// vanilla one is the user's edit of it (plan §5).
namespace Packs {

inline constexpr uint32_t kFormatVersion = 1;

// The Randomizer's game numbering.
enum class Game : uint8_t { Smb1 = 0, Smbll = 1, Smb2u = 2, Smb3 = 3 };
const char* GameName(Game game);

// SMB1 / The Lost Levels: one area, as the cartridge's tables hold one.
struct SmbArea {
    // The area byte that names it inside its level ($0750: type in bits 5-6,
    // index in 0-4). A pack level's areas are its own namespace: pipes,
    // vines and $xE sprite entries reach them by these bytes, and a byte the
    // level does not define is the cartridge's area.
    uint8_t areaByte = 0;
    std::vector<uint8_t> objects; // the two header bytes, 2-byte objects, $FD
    std::vector<uint8_t> sprites; // 2-byte entries ($xE: 3), $FF
    bool operator==(const SmbArea&) const = default;
};

// SMB3: one area.
struct Smb3Area {
    std::vector<uint8_t> level;   // the 13-byte header, the objects, $FF
    std::vector<uint8_t> sprites; // one byte, 3-byte entries, $FF
    // The area the header's first six bytes (the second area's level and
    // sprite pointers) name, by index in the level; -1 leaves them as
    // written (a vanilla address, or none).
    int16_t alternate = -1;
    // The address SMB3's address-keyed checks take this area for
    // (Games/Common/LevelSource.h, Smb3LevelIdentity); 0: its own.
    uint32_t identity = 0;
    bool operator==(const Smb3Area&) const = default;
};

struct Level {
    std::string name; // unique in the pack; slots name levels by it
    Game game = Game::Smb1;
    std::vector<SmbArea> smbAreas;   // SMB1/SMBLL: [0] is where it starts
    std::vector<Smb3Area> smb3Areas; // SMB3: [0] is the one the panel enters
    uint8_t smb3Tileset = 0;         // SMB3: $070A for areas[0]
    bool operator==(const Level&) const = default;
};

// A level played in a slot of a game's own.
//  SMB1/SMBLL: world << 4 | the level-ID index ($075F/$075C, 0-based; the
//              index counts an intro area -- 1-2's pipe -- as its own).
//  SMB3:       the map panel, world << 12 | row << 8 | column, as
//              Randomizer::LevelEntry::id.
struct Slot {
    Game game = Game::Smb1;
    uint16_t slot = 0;
    std::string level;
    bool operator==(const Slot&) const = default;
};

struct Pack {
    std::string id; // stable across edits: saves are kept under it
    std::string name;
    std::string author;
    std::string credits;
    std::vector<Level> levels;
    std::vector<Slot> slots;
    const Level* Find(const std::string& name) const;
    bool operator==(const Pack&) const = default;
};

bool Save(const Pack& pack, const std::filesystem::path& dir, std::string& error);
std::optional<Pack> Load(const std::filesystem::path& dir, std::string& error);

} // namespace Packs
