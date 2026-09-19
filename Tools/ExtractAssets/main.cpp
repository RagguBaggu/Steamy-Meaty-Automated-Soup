// Command-line front end for the asset pipeline: writes every entry of
// Assets/AssetManifest.h out of a user's own SMAS (USA) ROM into an assets
// directory -- exactly what the app's first-boot "Import ROM" panel does
// (same Assets::ImportRom code, so the two can't drift). Handy for
// scripted/CI extraction and for regenerating Assets/ after the manifest
// grows.
//
// This tool never embeds or ships any of Nintendo's data; it only reads
// bytes out of a ROM the caller supplies. See docs/ARCHITECTURE.md.
//
// Usage: ExtractAssets <path-to-SMAS-USA-ROM> <assets-directory>

#include <cstdio>

#include "Assets/RomImporter.h"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: %s <path-to-SMAS-USA-ROM> <assets-directory>\n", argv[0]);
        return 1;
    }
    Assets::ImportReport report = Assets::ImportRomFile(argv[1], argv[2]);
    for (const std::string& message : report.messages) {
        std::printf("%s\n", message.c_str());
    }
    return report.ok ? 0 : 1;
}
