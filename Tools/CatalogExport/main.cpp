// CatalogExport: writes the randomizer's catalogue as JSON
// (Randomizer/CatalogJson.h) -- to the path given, or to stdout.
//
//   CatalogExport Source/Randomizer/Catalog.json
//
// Run it from the repo root after changing a catalogue table; RandomizerCheck
// fails while the committed file is stale.

#include <cstdio>
#include <string>

#include "Randomizer/CatalogJson.h"

int main(int argc, char** argv) {
    const std::string json = Randomizer::CatalogJson();
    if (argc < 2) {
        std::fwrite(json.data(), 1, json.size(), stdout);
        return 0;
    }
    std::FILE* out = std::fopen(argv[1], "wb");
    if (out == nullptr) {
        std::fprintf(stderr, "CatalogExport: cannot write %s\n", argv[1]);
        return 1;
    }
    std::fwrite(json.data(), 1, json.size(), out);
    std::fclose(out);
    std::printf("CatalogExport: wrote %s (%zu bytes)\n", argv[1], json.size());
    return 0;
}
