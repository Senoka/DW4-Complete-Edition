// Dynasty Warriors 4 Complete Edition: what the enhanced graphics (ps2/enhance.hpp) have to know about a battle: where the camera stands, and where
// the sun. The land of a view is drawn when its people are about to be (dw4ce_hidden.cpp calls people_begin), so that is where the engine is told.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/enhance.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dw4ce::enhanced {

using namespace ps2;

namespace {

// DW4_ENHANCE=<shadows><ambient><bounce><light><relief><glow><rays><colour><edges><lens>, a digit each, for tests
bool from_environment(ps2::enhance::Settings &s) {
    static const char *spec = std::getenv("DW4_ENHANCE");
    if (!spec) return false;
    int *const all[] = {&s.shadows, &s.ambient, &s.bounce, &s.light, &s.relief, &s.glow, &s.rays, &s.colour, &s.edges, &s.lens};
    for (std::size_t i = 0; i < std::size(all) && spec[i]; ++i) *all[i] = spec[i] - '0';
    return true;
}

// Is the view in a place where the game takes the camera's side for the light's?
bool fire_around(std::uint32_t view) {
    static const bool as_before = std::getenv("DW4_FIRE_TURNS") != nullptr;  // for tests: the shadows of 1.11
    if (view > 4 || as_before) return false;
    const std::uint32_t kind = ld32(here().place_kind + view * 4);
    return here().place_rules ? kind < 24 && (ld8(here().place_rules + kind * 0x80) & 0x80) : kind == here().place_fire;
}

}

void every_frame() {
    ps2::enhance::Settings s;
    if (!from_environment(s)) {
        const Settings &p = settings();
        s.shadows = p.shadows, s.reach = p.shadow_reach, s.ambient = p.shade, s.light = p.light, s.bounce = p.light >= 2, s.relief = p.surfaces, s.glow = p.glow, s.rays = p.sunbeams, s.colour = p.colors, s.edges = p.edges, s.lens = p.lens;
    }
    ps2::enhance::set(s);
    const bool effects = s.any();  // (not on(): somebody else may only want to know the distances, and the picture stays what it is)
    static const char *places = std::getenv("DW4_FILTER");  // for tests: 0, 1, 2, 4, 8, 16
    ps2::set_texture_filter(places ? static_cast<std::uint32_t>(std::atoi(places)) : graphics::filter_places(settings().filter));
    // Things farther away than the original shows them, or seen sharper, need finer depths: roofs flickered
    static const char *fine = std::getenv("DW4_FINE");  // for tests: 0, 1
    ps2::set_fine_depth(fine ? *fine != '0' : settings().level_view > 1 || settings().troop_view > 1 || settings().filter > 0 || settings().objects > 1 || effects);
}

bool on() { return ps2::enhance::get().any(); }

std::uint64_t view_number(std::uint32_t view) {
    ps2::enhance::View v;
    std::memcpy(v.to, g_ram + here().view_matrix + view * 0x40, sizeof v.to);
    // the light the game has for this battle and gives its people
    float light[12];
    std::memcpy(light, g_ram + here().lights + (view >= 2 ? 0xA0 : 0), sizeof light);
    // Where there is fire all around, the game lets the light come from where the camera is and go up and down by chance. On people that flickers like fire, but shadows would turn with the camera:
    // there it is the way of the stage's own light, whose colour the game had before and goes back to
    if (const std::uint32_t own = ld32(here().stage_light); fire_around(view) && own >= 0x100000 && own < kRamSize - 0xA0) {
        float way[3];
        std::memcpy(way, g_ram + own, sizeof way);
        if (const float l = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]); std::isfinite(l) && l > 1e-3f && l < 1e6f) std::memcpy(light, way, sizeof way);
    }
    const float length = std::sqrt(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    bool fine = std::isfinite(length) && length > 1e-3f;
    for (int i = 4; i < 11; ++i) fine = fine && (i == 7 || (light[i] >= 0 && light[i] < 8));
    if (fine) {
        for (int i = 0; i < 3; ++i) v.sun[i] = -light[i] / length, v.sun_colour[i] = light[4 + i], v.sky_colour[i] = light[8 + i];
        // where it stands very low the shadows would lie across the whole field
        constexpr float kLowest = 0.40f;
        if (v.sun[1] > -kLowest) {
            const float flat = std::hypot(v.sun[0], v.sun[2]), by = flat > 1e-3f ? std::sqrt(1 - kLowest * kLowest) / flat : 0;
            v.sun[0] *= by, v.sun[2] *= by, v.sun[1] = flat > 1e-3f ? -kLowest : -1;
        }
    } else {
        v.sun[0] = -0.45f, v.sun[1] = -0.75f, v.sun[2] = -0.48f;
        for (int i = 0; i < 3; ++i) v.sun_colour[i] = 0.9f, v.sky_colour[i] = 0.55f;
    }
    v.size = 180, v.which = view;
    float sees = 0;  // up to where the fog is complete
    std::memcpy(&sees, g_ram + here().view_far + view * 36, sizeof sees);
    if (std::isfinite(sees) && sees > 0) v.sees = sees * static_cast<float>(settings().level_view);
    return ps2::enhance::view(v);
}

}
