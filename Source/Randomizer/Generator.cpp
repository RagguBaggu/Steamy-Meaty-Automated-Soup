#include "Randomizer/Generator.h"

#include "Randomizer/Rng.h"

namespace Randomizer {

uint64_t StreamSeed(uint16_t generatorVersion, uint8_t game, uint8_t settingsVersion,
                    const std::vector<uint8_t>& settings, uint64_t seed) {
    const uint8_t head[4] = {static_cast<uint8_t>(generatorVersion), static_cast<uint8_t>(generatorVersion >> 8), game,
                             settingsVersion};
    uint64_t h = HashBytes(head, sizeof(head));
    h = HashBytes(settings.data(), settings.size(), h);
    return HashU64(seed, h);
}

Record Generate(uint8_t game, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed) {
    Record r;
    r.game = game;
    r.generatorVersion = kGeneratorVersion;
    r.settingsVersion = settingsVersion;
    r.settings = settings;
    r.seed = seed;

    // Every shuffle draws from this, in a fixed order, once the catalogues
    // exist (R2: levels, then R3: enemies, then R4: characters). Version 1
    // draws nothing.
    Rng rng(StreamSeed(kGeneratorVersion, game, settingsVersion, settings, seed));
    (void)rng;
    return r;
}

} // namespace Randomizer
