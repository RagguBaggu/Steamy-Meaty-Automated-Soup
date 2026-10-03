#include "Platform/DataRoot.h"

#include <SDL3/SDL.h>

#include <deque>
#include <filesystem>
#include <string>
#include <system_error>

namespace Platform {

bool PortableBuild() {
#ifdef SMAS_PORTABLE
    return true;
#else
    return false;
#endif
}

void EnterDataRoot(std::initializer_list<const char**> pathArgs) {
    if (!PortableBuild()) return;
    // The absolute forms, kept for the arguments' lifetime (main's).
    static std::deque<std::string> absolutePaths;
    std::error_code ec;
    for (const char** arg : pathArgs) {
        if (!arg || !*arg) continue;
        const std::filesystem::path absolute = std::filesystem::absolute(*arg, ec);
        if (ec) continue;
        absolutePaths.push_back(absolute.string());
        *arg = absolutePaths.back().c_str();
    }
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Could not find the executable's folder (%s); runtime files stay in the working directory.",
                SDL_GetError());
        return;
    }
    std::filesystem::current_path(base, ec);
    if (ec) {
        SDL_Log("Could not enter %s (%s); runtime files stay in the working directory.", base, ec.message().c_str());
    }
}

} // namespace Platform
