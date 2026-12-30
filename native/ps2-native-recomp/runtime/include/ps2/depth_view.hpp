#pragma once

#include <cstdint>
#include <vector>

namespace ps2 {

// How deep the picture was at a moment the game chose: a game's code (host/) puts a write to GS register kDepthViewRegister into its drawing, its value
// a number of its own times 4 plus which view it is (0 to 3). The graphics card then takes the depth buffer of context 1 within its scissor box, as it
// is after all drawing before that write, in blocks of 8 by 4 pixels, and hands it back a few frames later without anybody waiting.
inline constexpr std::uint32_t kDepthViewRegister = 0x63;  // no register of the real chip has this number

struct DepthView {
    std::uint64_t id = 0;                      // the value of the write
    float offset_x = 0, offset_y = 0;          // what the GS takes away from the coordinates of vertices (XYOFFSET)
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;      // the scissor box, in pixels, both ends included
    int columns = 0, rows = 0;                 // blocks of 8 by 4 pixels from x0, y0
    std::vector<std::uint32_t> deepest, nearest;  // of each block, the smallest and the largest depth value (large is near)
};

// The newest one of a view that has arrived; false when it is the one `out` holds already, or none came yet. Any thread.
bool depth_view(unsigned view, DepthView &out);

// From a write of 1 to this register to a write of 0 no shape is drawn. Everything else in the drawing list is done, so what comes later finds the state the list would have left.
inline constexpr std::uint32_t kNoShapesRegister = 0x65;  // no register of the real chip has this number

}  // namespace ps2
