// Dynasty Warriors 4 Complete Edition: what the enhanced graphics (ps2/enhance.hpp) have to know about a battle: where the camera stands, and where
// the sun. The land of a view is drawn when its people are about to be (dw4ce_hidden.cpp calls people_begin), so that is where the engine is told.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/enhance.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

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
    ps2::set_fine_depth(fine ? *fine != '0' : settings().level_view > 1 || settings().troop_view > 1 || settings().filter > 0 || settings().objects > 1 || settings().steady_fog || effects);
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
    steady::fog(view, v.fog_from, v.fog_add, v.fog_by, v.fog_more);
    return ps2::enhance::view(v);
}

}

// STEADY FOG. The games ask how deep a place lies along the way the camera looks, for the fog of every corner, for the pieces of the land and for the people. The same place is deeper in the middle of the
// picture than at its edge, and the camera goes round the player, so all of it changes as soon as the camera turns: fog wanders over the hills, and who stands where the people end comes and goes. Here the
// distance from the player counts instead, and turning changes nothing. Scenes, duels and menus have no player in the middle: there it is the distance from the camera.
//
// Fog: the same curve, asked by the card for every dot with the real distance (ps2/enhance.hpp, SteadyFog). Land: the wedge of pieces the games collect reaches further when the player stands further
// before the camera than usual, so nothing is missing that is not yet in the fog. People: a ball around the player, and whoever is drawn stays until he is a little further out than somebody new comes, never beyond the fog.
//
// Tests: DW4_STEADY_LOG=1 writes for every picture who came and went inside it, and the fog of fixed places both ways.
namespace dw4ce::steady {

using namespace ps2;

namespace {
constexpr std::uint32_t kViewSize = 36, kRecord = 0x100, kPlace = 0x30;
constexpr std::uint32_t kScene = 8, kMenus = 0xE00;  // of the word of flags: the story goes on by itself; figures of a menu
constexpr float kBehind = 600, kBehindTwo = 520;  // so far behind him the games' own camera stands (580 to 655; with two players 515 to 520): added to the distance, and straight ahead of him everything is as foggy as ever and ends where it always did
constexpr float kAround = 1500;    // as far from his camera as a player can be (Musou, a wide one raised); farther away it is another camera's
constexpr float kDeepest = 1000;   // depth ends so far behind the fog in both games
constexpr float kStays = 1.06f;    // who is drawn already goes this much further out than somebody new comes

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }
struct Vec { float x, y, z; };
float apart(const Vec &a, const Vec &b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

bool on(std::uint32_t view) { return settings().steady_fog && view <= 4 && view != 3 && !(ld32(here().flags) & kMenus); }

// What the distance is taken from in a view
struct Middle { Vec at; float more; };
Middle middle(std::uint32_t view) {
    const std::uint32_t at = here().views + view * kRecord + kPlace;
    const Vec camera{ldf(at), ldf(at + 4), ldf(at + 8)};
    if (view > 2 || ld32(here().flags) & kScene || !ld32(here().characters)) return {camera, 0};
    const std::uint32_t k = character_of(ld32(here().players + (view == 2 ? 4 : 0)));
    if (k == kNobody) return {camera, 0};
    const Vec he{ldf(character(k)), ldf(character(k) + 4), ldf(character(k) + 8)};
    return apart(he, camera) < kAround ? Middle{he, view ? kBehindTwo : kBehind} : Middle{camera, 0};
}

// A view's matrix taken apart: where in the picture the camera looks at, dots for a unit at distance 1, and what depth is made of
struct Lens {
    float m[4][4], mid[2], scale[2], z_far, z_near;
    explicit Lens(std::uint32_t view) {
        std::memcpy(m, g_ram + here().view_matrix + view * 0x40, sizeof m);
        const auto along = [&](int k) { return (m[0][k] * m[0][3] + m[1][k] * m[1][3] + m[2][k] * m[2][3]) / (m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3]); };
        for (int k = 0; k < 2; ++k) mid[k] = along(k), scale[k] = std::hypot(m[0][k] - mid[k] * m[0][3], m[1][k] - mid[k] * m[1][3], m[2][k] - mid[k] * m[2][3]);
        z_far = along(2), z_near = m[3][2] - z_far * m[3][3];
    }
    bool fine() const { return std::isfinite(mid[0] + mid[1] + scale[0] + scale[1] + z_far + z_near) && scale[0] > 1 && scale[1] > 1 && z_near > 0; }
    Vec seen(const Vec &p) const {  // from the camera: across, down, ahead
        const auto row = [&](int k) { return p.x * m[0][k] + p.y * m[1][k] + p.z * m[2][k] + m[3][k]; };
        const float w = row(3);
        return {(row(0) - mid[0] * w) / scale[0], (row(1) - mid[1] * w) / scale[1], w};
    }
};

float ends(std::uint32_t view) { return ldf(here().view_far + view * kViewSize) * static_cast<float>(settings().level_view); }
struct Curve { float add, by; };
Curve curve(std::uint32_t view) {  // as 0x159910 makes it: what is left of a thing's own colour at the end, at the beginning, and where the two are
    const std::uint32_t at = here().view_far - 12 + view * kViewSize;
    const float end_left = ldf(at), begin_left = ldf(at + 4), begin = ldf(at + 8) * static_cast<float>(settings().level_view), end = ends(view);
    return {(end_left * end - begin_left * begin) / (end - begin), end * begin * (begin_left - end_left) / (end - begin)};
}

void tell(std::uint32_t view, const Lens &lens, const Vec &from, float more, const Curve &k) {
    static std::array<std::uint8_t, 512> before{};  // 1 drawn, 2 well inside the picture
    static std::vector<Vec> places;
    if (view > 1) return;
    unsigned drawn = 0, came = 0, went = 0;
    const std::uint32_t many = std::min<std::uint32_t>(ld32(here().characters + 4), 512);
    std::string who;
    for (std::uint32_t i = 2; i < many; ++i) {
        const std::uint32_t man = character(i);
        const Vec p{ldf(man), ldf(man + 4), ldf(man + 8)}, s = lens.seen(p);
        const bool is = ld8(man + 0x193) & 1, in = s.z > 200 && std::fabs(s.x) * lens.scale[0] < 280 * s.z && ld32(man + 0x19C);
        const std::uint8_t now = static_cast<std::uint8_t>((is ? 1 : 0) | (in ? 2 : 0));
        drawn += is;
        if (in && before[i] & 2 && (before[i] ^ now) & 1) ++(is ? came : went), who += " " + std::to_string(i) + (is ? "+" : "-") + std::to_string(static_cast<int>(s.z)) + "/" + std::to_string(static_cast<int>(apart(p, from)));
        before[i] = now;
    }
    std::fprintf(stderr, "[steady] frame %llu: drawn %u, came %u, went %u:%s (he stands %.0f ahead of the camera, %.0f away)\n", static_cast<unsigned long long>(frame_count()), drawn, came, went, who.c_str(), static_cast<double>(lens.seen(from).z), static_cast<double>(apart(from, {ldf(here().views + view * kRecord + kPlace), ldf(here().views + view * kRecord + kPlace + 4), ldf(here().views + view * kRecord + kPlace + 8)})));
    if (places.empty())
        for (int i = 0; i < 36; ++i) {
            const float turn = static_cast<float>(i) * 0.17453293f, far = ends(view) * (0.5f + 0.2f * static_cast<float>(i % 3));
            places.push_back({from.x + far * std::sin(turn), from.y, from.z + far * std::cos(turn)});
        }
    std::string line;
    for (std::size_t i = 0; i < places.size(); ++i) {
        const Vec s = lens.seen(places[i]);
        if (!(s.z > 200) || std::fabs(s.x) * lens.scale[0] > 320 * s.z) continue;
        const auto fog = [&](float away) { return std::clamp(k.add + k.by / away, 0.0f, 255.0f); };
        char one[64];
        std::snprintf(one, sizeof one, " %zu:%.1f/%.1f", i, static_cast<double>(fog(s.z)), static_cast<double>(fog(apart(places[i], from) + more)));
        line += one;
    }
    std::fprintf(stderr, "[places] frame %llu:%s\n", static_cast<unsigned long long>(frame_count()), line.c_str());
}
}  // namespace

void view_begins(std::uint32_t view) {
    static bool written = false;  // the engine keeps what it was told
    static const bool log = std::getenv("DW4_STEADY_LOG") != nullptr;
    const bool wanted = on(view);
    if (!wanted && !written && !log) return;
    std::uint64_t number = 0;
    if (wanted || (log && view <= 1)) {
        const Lens lens(view);
        const auto [from, more] = middle(view);
        const Curve k = curve(view);
        if (lens.fine() && std::isfinite(k.add + k.by)) {
            if (log) tell(view, lens, from, more, k);
            const Vec p = lens.seen(from);
            if (wanted) number = ps2::enhance::steady_fog({{lens.mid[0], lens.mid[1]}, {lens.scale[0], lens.scale[1]}, lens.z_far, lens.z_near, {p.x, p.y, p.z}, k.add, k.by, more});
        }
    }
    if (!number && !written) return;
    written = number != 0;
    const std::pair<std::uint32_t, std::uint64_t> write{ps2::enhance::kSteadyFogRegister, number};
    hidden::tell(&write, 1);
}

bool fog(std::uint32_t view, float (&from)[3], float &add, float &by, float &more) {
    if (!on(view)) return false;
    const auto [p, behind] = middle(view);
    const Curve k = curve(view);
    if (!std::isfinite(k.add + k.by)) return false;
    from[0] = p.x, from[1] = p.y, from[2] = p.z, add = k.add, by = k.by, more = behind;
    return true;
}

bool land_far(std::uint32_t view, float &far) {
    if (!on(view)) return false;
    const Lens lens(view);
    if (!lens.fine()) return false;
    const auto [from, more] = middle(view);
    far = ends(view) + std::clamp(lens.seen(from).z - more, 0.0f, kDeepest);
    return true;
}

// The games put everybody in the picture in order by how deep they are and draw the nearest, as many as there are places; those who stand at about the same depth there changed places with every step and
// every turn of the camera. So whoever is drawn also counts as a little nearer than he is.
bool person_far(Cpu &c, std::uint32_t view, std::uint32_t where, bool stays) {
    if (!on(view)) return false;
    const float fog = ends(view), wanted = ldf(here().view_far + view * kViewSize) * static_cast<float>(people_view()), comes = std::min(wanted, fog / kStays);
    const auto [from, more] = middle(view);
    float away = apart({ldf(where), ldf(where + 4), ldf(where + 8)}, from) + more;
    if (stays) away = std::min(away / kStays, away - 64);
    c.f[0] = std::bit_cast<std::uint32_t>(comes), c.f[21] = std::bit_cast<std::uint32_t>(std::max(away, std::bit_cast<float>(c.f[20]) + 1));  // (f20: nearer than that is too near to be seen)
    return true;
}

}  // namespace dw4ce::steady
