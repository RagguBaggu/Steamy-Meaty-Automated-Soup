#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "Games/Common/Foreign.h"

// Results on the canvas (docs/EDITOR_PLAN.md §4, E1 step 4): where each end
// of a test happened -- a death, a clear -- left on the level's canvas until
// the level is edited. The editor follows the player through the test (his
// last position in normal play, and the area he was in) and leaves a mark
// there when the result comes.
namespace Editor {

// Where the player is, in canvas pixels -- x from the area's left edge, y
// from the canvas's top (Editor/Canvas.h's LevelCanvas) -- with the bottom
// of his feet at `y`, and the area he is in:
//  - SMB1/SMBLL: X $0078:$0219, Y $00BB:$0237 (page 1 is the screen), the
//    area its object stream's address, $00FA-$00FC (which only an area's
//    load sets; $0750 is no use here: the sprite list writes a pipe's
//    destination area into it as it passes the pipe);
//  - SMB3: X $0043:$005E, Y $0055:$0070, the area the kept level pointer
//    $1EBB-$1EBD names, with the tileset ($070A) and the bonus room's flag
//    ($1EB8, which CODE_29E065 turns on in the world's bonus room and which
//    leaves the pointer as it was).
// Nothing for another game.
struct PlayerSpot {
    int x = 0, y = 0;
    uint32_t area = 0;
};
std::optional<PlayerSpot> PlayerSpotNow(uint8_t gameX2, const uint8_t* wram);

// The level pixel ForeignStart::startX/startY take for the player to stand
// on canvas square (`x`, `y`)'s bottom edge in `gameX2`'s game (the inverse
// of PlayerSpotNow's feet).
int StartYForFeet(uint8_t gameX2, int feetY);

struct TestMark {
    uint32_t area = 0;
    int x = 0, y = 0; // PlayerSpot's
    Games::ForeignResult result = Games::ForeignResult::None;
    double seconds = 0.0;
};

// "1:23" (minutes and seconds) or "12.4 s" under a minute.
std::string ClockText(double seconds);

// `marks` in `area` drawn over a canvas whose pixel (0, 0) is at `origin`,
// `scale` screen pixels to a canvas pixel: a skull's red disc for a death,
// a green flag for a clear, each with its time; the one under the mouse is
// named in a tooltip.
void DrawTestMarks(ImDrawList* draw, ImVec2 origin, float scale, const std::vector<TestMark>& marks, uint32_t area);

} // namespace Editor
