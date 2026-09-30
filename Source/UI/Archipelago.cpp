// The app's Archipelago client (UI/Archipelago.h).

#include "UI/Archipelago.h"

#include <SDL3/SDL_filesystem.h>

#include <filesystem>
#include <system_error>

#include "UI/UIContext.h"

namespace UI {

namespace {

std::string CertStorePath() {
    // Beside the executable (the build copies it there), else the tree's.
    if (const char* base = SDL_GetBasePath()) {
        const std::filesystem::path besideExe = std::filesystem::path(base) / "cacert.pem";
        std::error_code ec;
        if (std::filesystem::exists(besideExe, ec)) return besideExe.string();
    }
    return (std::filesystem::path("ThirdParty") / "cacert" / "cacert.pem").string();
}

std::string UuidFilePath() {
    const std::filesystem::path dir = std::filesystem::path("Save") / "ap";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / "client_uuid.txt").string();
}

} // namespace

Archipelago::Client& ApClient() {
    static Archipelago::Client client(CertStorePath(), UuidFilePath());
    return client;
}

void ServiceArchipelago(UIContext& ctx) {
    (void)ctx;
    ApClient().Poll();
}

} // namespace UI
