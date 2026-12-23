#pragma once

// The flat shapes of a 16:9 picture. A game made for 4:3 puts its menus and displays on a 640 pixel wide picture that is then shown a third
// wider. While g_options.widescreen is on, the shapes that come by VIF1 DIRECT and with it (GIF PATH2 and PATH3) are kept until the next XGKICK
// or the end of the list, the game's part of the runner (set_decide) says what is to become of each, and then they are drawn.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ps2::ui {

struct Shape {                     // a sprite, line or point, or the triangles that follow one PRIM and hang together
    float x0, y0, x1, y1;          // the box around it in the picture
    float u0, v0, u1, v1;          // the part of the texture, in texels
    std::uint32_t z, rgba, texture, frame, path;  // of the last corner; the base of the texture and of the buffer it is drawn into
    std::uint32_t parts;           // how many primitives
    std::uint8_t prim;
    bool textured, texels;
};

struct Place {
    enum How : std::uint8_t { keep, move, filled } how = keep;
    float ax = 1, bx = 0, ay = 1, by = 0;                         // x becomes ax * x + bx, y the same
    float split = 1e9f, bx2 = 0;                                  // corners from x = split on take bx2 for bx: what lies between two things gets longer
    float left = 0, right = 0;     // filled: what stays free at a side of the picture shows the mirror image of so many of its first or last pixels
};

using Decide = void (*)(const std::vector<Shape> &shapes, std::vector<Place> &places, std::uint64_t screen);  // on the drawing thread
void set_decide(Decide decide);
void set_screen(std::uint64_t screen);  // emulation thread: what `decide` gets for the shapes sent from now on

}
