#pragma once

#include <cstdint>

// Enhanced graphics: shadows, light, surfaces and the finish of a picture, worked out on the graphics card from what the game draws anyway.
//
// The console only gets flat triangles, but every corner of them still says how far away it is. A game's part of the runner (host/) says where the
// camera stands: it hands over a View before a scene is drawn and writes the number it gets to register kViewRegister, in the drawing list, at two
// places: before the first shape of the scene (kSceneBegins) and where the land is finished and the people begin (kPeopleBegin). The rest is done by
// runtime/src/gs/gpu/enhance.cpp. With every setting 0 nothing of this runs and the picture is the console's.
namespace ps2::enhance {

inline constexpr std::uint32_t kViewRegister = 0x64;  // no register of the real chip has this number
enum Place : std::uint32_t { kSceneBegins = 0, kPeopleBegin = 1 };

struct Settings {
    int shadows = 0;   // of the sun: 1 to 3
    int reach = 0;     // how far away they are drawn: 1 to 3, 0 goes with how fine they are
    int ambient = 0;   // darker where little light gets in: 1 to 3
    int bounce = 0;    // light that comes back from what is lit: 0, 1
    int light = 0;     // sun and sky light the surfaces: 1 to 3
    int relief = 0;    // surfaces get a structure from their pictures: 1 to 3
    int glow = 0;      // bright places glow: 1 to 3
    int rays = 0;      // the sun's rays: 0, 1
    int colour = 0;    // 0 as it is, 1 natural, 2 vivid, 3 film
    int edges = 0;     // smooth edges: 0 to 3
    int lens = 0;      // depth of field, a soft distance: 0 to 3
    bool distances = false;  // none of the above, but somebody wants to know how far away everything is (gs/gpu/depth_share.hpp)
    bool lit() const { return shadows || ambient || bounce || light || relief || rays; }  // the land and the people get another light
    bool finished() const { return glow || colour || edges; }                             // something happens to the picture behind the effects
    bool any() const { return lit() || finished() || lens || distances; }
    bool operator==(const Settings &) const = default;
};

struct View {
    std::uint64_t id = 0;        // set by view()
    float to[4][4] = {};         // world to picture, as the game multiplies: (x, y, z, 1) * to = (x, y, depth, 1) * distance
    float sun[3] = {0, -1, 0};   // the way to the sun, length 1
    float sun_colour[3] = {1, 1, 1}, sky_colour[3] = {1, 1, 1};
    float up[3] = {0, -1, 0};    // the way up
    std::uint32_t which = 0;     // one of several views at the same time, or 0
    float size = 100;            // the height of a person, the measure for everything that has a size
    float sees = 0;              // how far one sees; 0: not known
};

void set(const Settings &s);              // any thread; `distances` is not the caller's
void want_distances(bool on);             // the drawing thread's
Settings get();
bool working();                           // the drawing thread has all it needs for them (it takes a second or two after the first set())
std::uint64_t view(const View &v);        // emulation thread: the number for kViewRegister, shifted left by 1 with the Place below it
bool view_of(std::uint64_t id, View &v);  // drawing thread; false when it is too long ago

}
