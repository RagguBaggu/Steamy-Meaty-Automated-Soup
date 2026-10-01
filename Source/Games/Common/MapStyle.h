#pragma once

#include <cstdint>

// SMB3 map styles (docs/EDITOR_PLAN.md §3, E2 step 4): the cartridge gives a
// world its behaviour by testing the world number; a content pack's map
// picks each of those behaviours instead. Shared by the pack format
// (Packs::MapStyle) and the game (Games::Smb3MapOverlay).
namespace Games {

enum Smb3MapFeature : uint32_t {
    kFeatureDrawbridges = 1u << 0,  // world 3: the drawbridges flip after every level
    kFeatureCanoe = 1u << 1,        // world 3: the canoe, back at its dock on a reload
    kFeatureSkyLook = 1u << 2,      // world 5: the sky's graphics, palette, tile animation and cloud
    kFeatureCloudMusic = 1u << 3,   // world 5: the cloud music above screen 0
    kFeatureNoEdgeScroll = 1u << 4, // worlds 5 and 8: the camera does not follow to the map's edge
    kFeatureDarkLandLook = 1u << 5, // world 8: its stripes, its screen-3 still tiles, tiles 0-2's second page
    kFeatureNoNSpade = 1u << 6,     // world 8: no N-Spade for points
    kFeatureWarpZone = 1u << 7,     // world 9: panels are pipes, their numbers, no pause (the warp zone's slot)
};

} // namespace Games
