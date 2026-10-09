#include "Packs/Library.h"

#include "Packs/Smb2Area.h"

#include <algorithm>
#include <cstdio>

#include "Core/Bus.h"
#include "Packs/Layout.h"
#include "Packs/Vanilla.h"
#include "Randomizer/Catalog.h"

namespace Packs {

namespace {

constexpr uint8_t kIntroArea = 0x29; // the pipe intro before x-2 (SMB1 and SMBLL alike)

// The level the game shows for level-ID index `index` of `world` (0-based).
uint8_t DisplayLevel(const Soup::Bus& bus, Game game, uint8_t world, uint8_t index) {
    uint8_t level = index;
    for (uint8_t i = 0; i < index; ++i) {
        if (SmbEntryArea(bus, game, world, i) == kIntroArea) --level;
    }
    return level;
}

std::string WorldName(Game game, uint8_t world) {
    if (game == Game::Smbll && world >= 9) return std::string(1, static_cast<char>('A' + (world - 9)));
    return std::to_string(world + 1);
}

} // namespace

std::vector<Listing> ScanLibrary(const std::filesystem::path& root) {
    std::vector<Listing> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) return out;
    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (!entry.is_directory() || !std::filesystem::exists(entry.path() / "pack.json")) continue;
        Listing listing;
        listing.folder = entry.path().filename().string();
        listing.path = entry.path();
        listing.pack = Load(entry.path(), listing.error);
        out.push_back(std::move(listing));
    }
    std::sort(out.begin(), out.end(), [](const Listing& a, const Listing& b) { return a.folder < b.folder; });
    return out;
}

std::optional<std::string> ImportIntoLibrary(const std::filesystem::path& source, const std::filesystem::path& root,
                                             std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_directory(source, ec)) {
        error = source.filename().string() + " is not a folder (a pack is a folder with a pack.json)";
        return std::nullopt;
    }
    if (!Load(source, error)) return std::nullopt;
    const std::string folder = source.filename().string();
    const std::filesystem::path target = root / folder;
    if (std::filesystem::equivalent(source, target, ec)) return folder; // already in the library
    std::filesystem::create_directories(root, ec);
    std::filesystem::remove_all(target, ec);
    std::filesystem::copy(source, target, std::filesystem::copy_options::recursive, ec);
    if (ec) {
        error = "could not copy it into " + root.string() + ": " + ec.message();
        return std::nullopt;
    }
    return folder;
}

std::string SaveSetName(const Pack& pack, const std::filesystem::path& dir) {
    if (!pack.id.empty()) return pack.id;
    const std::filesystem::path name = dir.filename().empty() ? dir.parent_path().filename() : dir.filename();
    return name.string();
}

void ClearExpansion(Soup::Bus& bus) {
    static const std::vector<uint8_t> blank(Layout::kBankSize, 0xFF);
    for (uint32_t bank = Layout::kFirstBank; bank <= Layout::kLastBank; ++bank) {
        bus.MapROMRegion((bank << 16) | 0x8000, blank.data(), blank.size());
    }
}

std::optional<Games::ForeignRequest> RequestForSlot(const Soup::Bus& bus, const Slot& slot) {
    Games::ForeignRequest request;
    request.gameX2 = static_cast<uint8_t>((static_cast<uint8_t>(slot.game) + 1) * 2);
    request.start.lives = 5;
    switch (slot.game) {
        case Game::Smb1:
        case Game::Smbll: {
            const uint8_t world = static_cast<uint8_t>(slot.slot >> 4), index = static_cast<uint8_t>(slot.slot & 0x0F);
            if (world >= SmbWorlds(slot.game)) return std::nullopt;
            request.start.world = world;
            request.start.level = DisplayLevel(bus, slot.game, world, index);
            return request;
        }
        case Game::Smb3:
            request.start.world = static_cast<uint8_t>(slot.slot >> 12);
            request.start.id = slot.slot;
            return request;
        case Game::Smb2u: {
            // A level ID ($0533), as the catalogue counts it: three a world,
            // world 7 two.
            if (slot.slot >= kSmb2Levels) return std::nullopt;
            const uint8_t id = static_cast<uint8_t>(slot.slot);
            request.start.world = Smb2WorldOf(id);
            request.start.level = static_cast<uint8_t>(id - request.start.world * 3);
            return request;
        }
    }
    return std::nullopt;
}

std::optional<Games::ForeignRequest> RequestForLevel(const Soup::Bus& bus, const Pack& pack, int index) {
    if (index < 0 || static_cast<size_t>(index) >= pack.levels.size()) return std::nullopt;
    const Level& level = pack.levels[static_cast<size_t>(index)];
    Slot home{level.game, 0, level.name};
    const auto slot = std::find_if(pack.slots.begin(), pack.slots.end(),
                                   [&](const Slot& s) { return s.game == level.game && s.level == level.name; });
    if (slot != pack.slots.end()) {
        home = *slot;
    } else if (level.game == Game::Smb3) {
        const auto levels = Randomizer::Levels(3);
        if (levels.empty()) return std::nullopt;
        home.slot = levels[0].id; // 1-1's panel
    }
    std::optional<Games::ForeignRequest> request = RequestForSlot(bus, home);
    if (request) request->start.packLevel = static_cast<int16_t>(index);
    return request;
}

std::string SlotName(const Soup::Bus& bus, const Slot& slot) {
    if (slot.game == Game::Smb2u) {
        const uint8_t world = Smb2WorldOf(static_cast<uint8_t>(slot.slot));
        return std::to_string(world + 1) + "-" + std::to_string(slot.slot - world * 3 + 1);
    }
    if (slot.game == Game::Smb3) {
        char text[16];
        std::snprintf(text, sizeof text, "panel $%04X", slot.slot);
        return text;
    }
    const uint8_t world = static_cast<uint8_t>(slot.slot >> 4), index = static_cast<uint8_t>(slot.slot & 0x0F);
    std::string name = WorldName(slot.game, world) + "-" + std::to_string(DisplayLevel(bus, slot.game, world, index) + 1);
    if (SmbEntryArea(bus, slot.game, world, index) == kIntroArea) name += " (its intro)";
    return name;
}

} // namespace Packs
