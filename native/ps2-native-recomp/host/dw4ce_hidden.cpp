// Dynasty Warriors 4 Complete Edition: people behind walls and gates are not drawn (see dw4ce.cpp for how hooks work).
//
// The game draws everybody in front of the camera, also those a wall hides completely. With the original 24 soldiers that hardly matters; with
// hundreds, a whole army behind a closed gate costs as much as one in the open. Here the picture itself tells who can be seen: once the level is
// drawn and before any person is, the graphics card takes down how deep each small block of the picture is (ps2/depth_view.hpp). It arrives a few
// frames later. A man whose whole body lies behind the deepest point of every block he would cover, seen from where the camera stood then, is hidden.
//
// The camera moves on in those few frames, so the blocks beside him must hide him too, as far as the lines of sight from its new place reach past the
// nearest wall there. In doubt a man is drawn. To disappear he must have been hidden for several frames; one doubtful frame brings him back.
//
// Only what is drawn changes: he walks and fights as before. His pose is worked out less often as well (dw4ce_far.cpp).
//
// Tests: DW4_HIDE=0 switches it off, DW4_HIDE=2 draws the hidden ones all the same (the picture must not change); DW4_COUNT prints how many are hidden; DW4_NOBODY=1 draws nobody at all: what a picture costs without people; DW4_HIDE_SHOT=<name> writes the depth blocks
// and the boxes of the people to <name><number>.ppm at every 50th picture.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/between.hpp"
#include "ps2/depth_view.hpp"
#include "ps2/enhance.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace dw4ce::hidden {

using namespace ps2;

namespace {

constexpr std::uint32_t kParity = 0x70003FF0;
constexpr std::size_t kMost = 512;
constexpr std::uint32_t kPatience = 6;           // frames somebody must have been hidden before he is left out
constexpr std::uint64_t kStale = 15;             // frames after which a depth view says nothing any more

struct Vec { float x, y, z; };
struct Matrix { float m[4][4]; };
struct Camera {
    std::uint64_t id = 0;
    bool fine = false;
    Matrix to{};
    Vec at{};
    float scale_x = 0, scale_y = 0;  // pixels for one unit at distance one
    float z_far = 0, z_near = 0;     // depth value = z_far + z_near / distance
};
struct View {
    std::array<Camera, 32> cameras;  // by id / 4
    Camera last, before;
    DepthView depth;
    std::array<std::uint8_t, kMost> frames{};  // for how long each drawing record has been hidden
};
std::array<View, 3> g_views;
std::uint64_t g_turn = 32;  // counts drawn pictures
std::uint32_t g_drawing = 9;  // the view whose people are being drawn
std::uint32_t g_drawn = 0, g_left_out = 0;
std::uint64_t g_all_drawn = 0, g_all_left_out = 0;  // up to the last report

int mode() {
    static const int m = [] { const char *e = std::getenv("DW4_HIDE"); return e ? std::atoi(e) : 1; }();
    return m;
}

bool on() {
    const Settings &s = settings();
    return mode() != 0 && (s.troops > 24 || s.troop_view > 1);
}

float ldf(std::uint32_t a) { return std::bit_cast<float>(ld32(a)); }

// Where the camera of a matrix stands: the point whose x, y and distance all come out as zero
Camera camera_of(std::uint32_t at, std::uint64_t id) {
    Camera c;
    c.id = id;
    std::memcpy(&c.to, g_ram + at, sizeof c.to);
    const auto &m = c.to.m;
    const float a[3][3] = {{m[0][0], m[1][0], m[2][0]}, {m[0][1], m[1][1], m[2][1]}, {m[0][3], m[1][3], m[2][3]}}, b[3] = {-m[3][0], -m[3][1], -m[3][3]};
    const auto minor = [&](const float (&p)[3], const float (&q)[3], int i, int j) { return static_cast<double>(p[i]) * q[j] - static_cast<double>(p[j]) * q[i]; };
    const double det = a[0][0] * minor(a[1], a[2], 1, 2) - a[0][1] * minor(a[1], a[2], 0, 2) + a[0][2] * minor(a[1], a[2], 0, 1);
    if (!std::isfinite(det) || std::fabs(det) < 1e-6) return c;
    double r[3];
    for (int k = 0; k < 3; ++k) {
        float t[3][3];
        std::memcpy(t, a, sizeof t);
        for (int i = 0; i < 3; ++i) t[i][k] = b[i];
        r[k] = (t[0][0] * minor(t[1], t[2], 1, 2) - t[0][1] * minor(t[1], t[2], 0, 2) + t[0][2] * minor(t[1], t[2], 0, 1)) / det;
    }
    c.at = {static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2])};
    // the columns are (middle of the picture * direction + scale * sideways), so what is left without the part along the direction is the scale
    const float w2 = m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3];
    if (w2 < 1e-6f) return c;
    const auto scale = [&](int k) {
        const float along = (m[0][k] * m[0][3] + m[1][k] * m[1][3] + m[2][k] * m[2][3]) / w2;
        float s = 0;
        for (int i = 0; i < 3; ++i) s += (m[i][k] - along * m[i][3]) * (m[i][k] - along * m[i][3]);
        return std::sqrt(s);
    };
    c.scale_x = scale(0), c.scale_y = scale(1);
    c.z_far = (m[0][2] * m[0][3] + m[1][2] * m[1][3] + m[2][2] * m[2][3]) / w2;
    c.z_near = static_cast<float>(r[0] * m[0][2] + r[1] * m[1][2] + r[2] * m[2][2] + m[3][2]);
    c.fine = std::isfinite(c.at.x + c.at.y + c.at.z + c.scale_x + c.scale_y + c.z_far) && c.z_near > 0;
    return c;
}

float apart(const Vec &a, const Vec &b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

enum Seen { kHidden, kOpen, kOutside, kClose };
struct Box { float x0, y0, x1, y1; };

// Whether a box around p is behind the walls of a depth view, for a camera that stands at `eye` by now; still: it has neither moved nor turned
Seen behind(const DepthView &d, const Camera &c, const Vec &p, float wide, float low, float high, const Vec &eye, float moved, bool still, Box &box) {
    const auto &m = c.to.m;
    const auto row = [&](const Vec &v, int k) { return v.x * m[0][k] + v.y * m[1][k] + v.z * m[2][k] + m[3][k]; };
    Vec corners[8];
    float away[8], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z = 0;
    const auto cover = [&](const Vec &v, float distance, float more_x, float more_y) {  // the box in the picture grows by a point
        const float sx = row(v, 0) / distance - d.offset_x - static_cast<float>(d.x0), sy = row(v, 1) / distance - d.offset_y - static_cast<float>(d.y0);
        x0 = std::min(x0, sx - more_x), x1 = std::max(x1, sx + more_x), y0 = std::min(y0, sy - more_y), y1 = std::max(y1, sy + more_y);
    };
    for (int i = 0; i < 8; ++i) {
        corners[i] = {p.x + (i & 1 ? wide : -wide), p.y + (i & 2 ? high : low), p.z + (i & 4 ? wide : -wide)};
        away[i] = row(corners[i], 3);
        if (away[i] < 100.0f) return kClose;
        cover(corners[i], away[i], 1, 1);
        z = std::max(z, c.z_far + c.z_near / away[i]);
    }
    const float limit = z + 1.0f + z * 0.004f;  // a bit nearer than his nearest corner
    const float width = static_cast<float>(d.x1 - d.x0 + 1), height = static_cast<float>(d.y1 - d.y0 + 1), ahead = row(eye, 3);
    std::uint32_t nearest = 0;
    for (int round = 0; round < 5; ++round) {
        box = {x0, y0, x1, y1};
        if (x1 < 0 || y1 < 0 || x0 >= width || y0 >= height) return kOutside;
        if (!still && (x0 < 0 || y0 < 0 || x1 >= width || y1 >= height)) return kOutside;  // nothing is known about what lay outside the picture
        const int c0 = static_cast<int>(std::max(x0, 0.0f)) / 8, c1 = std::min(static_cast<int>(x1) / 8, d.columns - 1);
        const int r0 = static_cast<int>(std::max(y0, 0.0f)) / 4, r1 = std::min(static_cast<int>(y1) / 4, d.rows - 1);
        const std::uint32_t before = nearest;
        for (int r = r0; r <= r1; ++r)
            for (int k = c0; k <= c1; ++k) {
                const std::size_t i = static_cast<std::size_t>(r) * d.columns + k;
                if (static_cast<float>(d.deepest[i]) <= limit) return kOpen;
                nearest = std::max(nearest, d.nearest[i]);
            }
        if (still || nearest == before) return kHidden;
        // The camera looks past the walls from another place now. The lines of sight from there to him, followed back from where he is to the nearest
        // wall found so far, cover more of the old picture; the walls found in there may be nearer still, hence the rounds.
        const float wall = c.z_near / std::max(static_cast<float>(nearest) - c.z_far, 1.0f), unsure = (3.0f + moved * 0.1f) / wall;
        if (wall <= ahead + 20.0f) return kClose;
        for (int i = 0; i < 8; ++i) {
            const float s = std::min((wall - ahead) / (away[i] - ahead), 1.0f);
            const Vec q{eye.x + (corners[i].x - eye.x) * s, eye.y + (corners[i].y - eye.y) * s, eye.z + (corners[i].z - eye.z) * s};
            cover(q, row(q, 3), 1 + unsure * c.scale_x, 1 + unsure * c.scale_y);
        }
    }
    return kOpen;
}

// The depth blocks of a view, eight picture dots each, with the boxes of the people: green hidden, red in the open, blue not all in the old picture
struct Shot {
    const char *name = std::getenv("DW4_HIDE_SHOT");
    bool now = false;
    int width = 0, height = 0;
    std::vector<std::uint8_t> dots;
    void begin(const DepthView &d, std::uint64_t turn) {
        now = name && turn % 50 == 0;
        if (!now) return;
        width = d.columns * 8, height = d.rows * 8;
        dots.assign(static_cast<std::size_t>(width) * height * 3, 0);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                for (int k = 0; k < 3; ++k) dots[(static_cast<std::size_t>(y) * width + x) * 3 + k] =
                    static_cast<std::uint8_t>(std::min(255.0, 12.0 * std::log2(1.0 + d.deepest[static_cast<std::size_t>(y / 8) * d.columns + x / 8])));
    }
    void dot(int x, int y, Seen seen) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        std::uint8_t *p = &dots[(static_cast<std::size_t>(y) * width + x) * 3];
        p[0] = seen == kOpen ? 255 : 0, p[1] = seen == kHidden ? 255 : 0, p[2] = seen == kOutside || seen == kClose ? 255 : 0;
    }
    void add(const Box &b, Seen seen) {
        if (!now || seen == kClose) return;
        const int x0 = static_cast<int>(b.x0), x1 = static_cast<int>(b.x1), y0 = static_cast<int>(b.y0 * 2), y1 = static_cast<int>(b.y1 * 2);
        for (int x = std::max(x0, 0); x <= std::min(x1, width); ++x) dot(x, y0, seen), dot(x, y1, seen);
        for (int y = std::max(y0, 0); y <= std::min(y1, height); ++y) dot(x0, y, seen), dot(x1, y, seen);
    }
    void end(std::uint64_t turn) {
        if (!now) return;
        char path[512];
        std::snprintf(path, sizeof path, "%s%llu.ppm", name, static_cast<unsigned long long>(turn));
        if (std::FILE *f = std::fopen(path, "wb")) {
            std::fprintf(f, "P6\n%d %d\n255\n", width, height);
            std::fwrite(dots.data(), 1, dots.size(), f);
            std::fclose(f);
        }
    }
} g_shot;

bool g_sun_out = false;  // between the two
struct Sun { std::uint32_t frames = 0; std::uint64_t turn = 0, left_out = 0, drawn = 0; } g_sun[3];  // the glare of the sun (sun_asked)
}  // namespace

void forget() {
    for (Sun &s : g_sun) s.frames = 0;
    for (View &v : g_views) {
        v.frames.fill(0);
        v.last.fine = v.before.fine = false;
        for (Camera &c : v.cameras) c.fine = false;
    }
}

// Who is hidden, for all views; once per frame, before the poses are worked out
void look() {
    const bool wanted = on();
    for (View &v : g_views) {
        const unsigned view = static_cast<unsigned>(&v - g_views.data());
        if (!wanted) {
            v.frames.fill(0);
            continue;
        }
        depth_view(view, v.depth);
        const Camera &c = v.cameras[(v.depth.id / 4) % v.cameras.size()];
        const bool usable = v.depth.id && c.fine && c.id == v.depth.id && v.last.fine && v.last.id / 4 + 2 >= g_turn && v.depth.id / 4 + kStale >= g_turn;
        if (!usable) {
            v.frames.fill(0);
            continue;
        }
        // where the camera is expected now, a frame after the last one drawn
        const Vec step = v.before.fine ? Vec{v.last.at.x - v.before.at.x, v.last.at.y - v.before.at.y, v.last.at.z - v.before.at.z} : Vec{0, 0, 0};
        const Vec now{v.last.at.x + step.x, v.last.at.y + step.y, v.last.at.z + step.z};
        const float moved = apart(now, c.at);
        const bool still = std::memcmp(&v.last.to, &c.to, sizeof c.to) == 0 && std::memcmp(&v.before.to, &c.to, sizeof c.to) == 0;
        if (moved > 600.0f) {
            v.frames.fill(0);
            continue;
        }
        const std::uint32_t people = ld32(here().characters), records = drawing_records();
        if (view < 2) g_shot.begin(v.depth, g_turn);
        for (std::uint32_t i = 0; i < kMost; ++i) {
            const std::uint32_t record = records + i * kDrawingSize, owner = ld32(record + 0x28), kind = ld8(record + 0x2F);
            std::uint8_t &frames = v.frames[i];
            if (owner == kNobody || owner < 2 || owner >= 1024 || kind > 1 || !ld32(record + (view == 2 ? 4 : 0))) {
                frames = 0;
                continue;
            }
            const std::uint32_t man = people + owner * here().character_size;
            const Vec p{ldf(man), ldf(man + 4), ldf(man + 8)};
            Box box{};
            const Seen seen = kind == 0 ? behind(v.depth, c, p, 110, -60, 260, now, moved, still, box) : behind(v.depth, c, p, 200, -60, 300, now, moved, still, box);
            if (view < 2) g_shot.add(box, seen);
            frames = seen == kHidden ? static_cast<std::uint8_t>(std::min(frames + 1, 250)) : 0;
        }
        if (view < 2) g_shot.end(g_turn);
    }
}

bool from_everyone(std::uint32_t record) {
    const std::uint32_t i = (record - drawing_records()) / kDrawingSize;
    if (i >= kMost) return false;
    const bool first = ld32(record) != 0, second = ld32(record + 4) != 0;
    if (!first && !second) return false;
    // one player: view 0; two: views 1 and 2
    if (first && g_views[0].frames[i] < kPatience && g_views[1].frames[i] < kPatience) return false;
    return !second || g_views[2].frames[i] >= kPatience;
}

// Writes to registers of our own go into the drawing list: this ends what is open there, then one tag with a FLUSH and a DIRECT
void tell(const std::pair<std::uint32_t, std::uint64_t> *writes, std::uint32_t count) {
    const std::uint32_t pk = here().packet + (ld32(kParity) & 1u) * 0x20;
    std::uint32_t at = ld32(pk);
    while (at & 0xCu) st32(at, 0), at += 4;
    if (const std::uint32_t tag = ld32(pk + 8)) st32(tag, ld32(tag) + ((at - tag) >> 4) - 1);
    st32(at, 0x10000000u | (count + 1)), st32(at + 4, 0), st32(at + 8, 0x11000000u), st32(at + 12, 0x50000000u | (count + 1));
    st64(at + 16, 0x1000000000008000ull | count), st64(at + 24, 0xEull);
    for (std::uint32_t i = 0; i < count; ++i) st64(at + 32 + i * 16, writes[i].second), st64(at + 40 + i * 16, writes[i].first);
    st32(pk, at + 32 + count * 16), st32(pk + 8, 0);
}

// The glare of the sun. As soon as the sun lies within what the camera takes in, the games lay it over the picture: a copy of the picture, the sun on it, eight times blurred,
// and up to fourteen reflections of the lens; each of these reads the picture it is drawn on, which the graphics card does the slow way. They do so behind a castle's wall as well, where
// nothing of it is left to see: half of what the card had to draw there. So when the last pictures say that whatever lies where the sun is, and well around it, is nearer than the sky, it
// is left out. In doubt it is drawn, and it must have been hidden for several frames, as with people.
// DW4_SUN=0: always as the game does it. DW4_SUN=2: found out, but drawn all the same (the picture must not change). DW4_SUN=3: left out wherever it is. DW4_SUN_LOG=1: a line for every picture.
constexpr float kSunWide = 130, kSunHigh = 65;  // half of what is asked for, in the console's dots
const char *sun_open(std::uint32_t view, const Vec &sun) {  // why it may be seen; nothing: it is covered
    const View &v = g_views[view];
    const DepthView &d = v.depth;
    const Camera &c = v.cameras[(d.id / 4) % v.cameras.size()], &now = v.last;
    if (!d.id || !c.fine || c.id != d.id || !now.fine || d.id / 4 + kStale < g_turn || now.id / 4 + 2 < g_turn) return "nothing known";
    const Vec way{sun.x - now.at.x, sun.y - now.at.y, sun.z - now.at.z};
    const float away = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z), moved = apart(now.at, c.at);
    if (!(away > 1000.0f) || moved > 600.0f) return "too far moved";
    const auto place = [&](const Camera &k, float &x, float &y) {  // the sky goes along with the camera
        const Vec p{k.at.x + way.x, k.at.y + way.y, k.at.z + way.z};
        const auto &m = k.to.m;
        const auto row = [&](int n) { return p.x * m[0][n] + p.y * m[1][n] + p.z * m[2][n] + m[3][n]; };
        const float w = row(3);
        if (w < 100.0f) return false;
        x = row(0) / w - d.offset_x - static_cast<float>(d.x0), y = row(1) / w - d.offset_y - static_cast<float>(d.y0);
        return true;
    };
    float x = 0, y = 0, nx = 0, ny = 0;
    if (!place(c, x, y) || !place(now, nx, ny)) return "beside";
    const float turned_x = std::fabs(nx - x), turned_y = std::fabs(ny - y);
    if (turned_x > 60 || turned_y > 30) return "turned";
    const float limit = c.z_far + c.z_near / (away * 0.5f);  // nearer than half of the way to the sky
    float more_x = turned_x, more_y = turned_y;
    for (int round = 0; round < 2; ++round) {
        const int c0 = std::max(static_cast<int>(std::floor((x - kSunWide - more_x) / 8)), 0), c1 = std::min(static_cast<int>(std::floor((x + kSunWide + more_x) / 8)), d.columns - 1);
        const int r0 = std::max(static_cast<int>(std::floor((y - kSunHigh - more_y) / 4)), 0), r1 = std::min(static_cast<int>(std::floor((y + kSunHigh + more_y) / 4)), d.rows - 1);
        if (c0 > c1 || r0 > r1) return "beside";
        std::uint32_t nearest = 0;
        for (int r = r0; r <= r1; ++r)
            for (int k = c0; k <= c1; ++k) {
                const std::size_t i = static_cast<std::size_t>(r) * d.columns + k;
                if (static_cast<float>(d.deepest[i]) <= limit) return "open";
                nearest = std::max(nearest, d.nearest[i]);
            }
        // a step to the side moves the edge of a near wall before the sky
        const float wall = std::max(c.z_near / std::max(static_cast<float>(nearest) - c.z_far, 1.0f), 100.0f), step = 1.5f * moved / wall;
        more_x = turned_x + step * c.scale_x, more_y = turned_y + step * c.scale_y;
    }
    return nullptr;
}

// The games have just asked whether the sun (0xE0 on the stack) lies in a view (s4): v0 is 0 when it does
std::uint32_t sun_asked(Cpu &c) {
    static const int way = [] { const char *e = std::getenv("DW4_SUN"); return e ? std::atoi(e) : 1; }();
    static const bool say = std::getenv("DW4_SUN_LOG") != nullptr;
    const std::uint32_t view = c.r[20].w[0], at = c.r[29].w[0] + 0xE0;
    if (say && c.r[2].w[0]) std::fprintf(stderr, "[sun] frame %llu view %u: not in the picture\n", static_cast<unsigned long long>(frame_count()), view);
    if (!way || view > 2 || c.r[2].w[0] || !on()) return 0;
    Sun &s = g_sun[view];
    const char *const why = sun_open(view, {ldf(at), ldf(at + 4), ldf(at + 8)});
    s.frames = why || g_turn > s.turn + 2 ? 0 : std::min(s.frames + 1, 250u);
    s.turn = g_turn;
    const bool out = s.frames >= kPatience || way == 3;
    if (say) std::fprintf(stderr, "[sun] frame %llu view %u: %s\n", static_cast<unsigned long long>(frame_count()), view, out ? "left out" : why ? why : "covered");
    ++(out ? s.left_out : s.drawn);
    if (out && way != 2) {
        const std::pair<std::uint32_t, std::uint64_t> none{kNoShapesRegister, 1};
        tell(&none, 1), g_sun_out = true;
    }
    return 0;
}

// The routine is done. Its shapes are left out by the drawing and not here: so everything else it does and sets stays, and the effects of ours come at the same place as with it
std::uint32_t sun_laid(Cpu &) {
    if (!g_sun_out) return 0;
    const std::pair<std::uint32_t, std::uint64_t> all{kNoShapesRegister, 0};
    tell(&all, 1), g_sun_out = false;
    return 0;
}

// The people of a view (a0) are about to be drawn; the level is
std::uint32_t people_begin(Cpu &c) {
    sun_laid(c);  // (has long been done: a picture without shapes must never last)
    const std::uint32_t view = c.r[4].w[0];
    objects::draw_second(c, view);
    far_models::view_begins(view);
    g_drawing = 9;
    if (view > 5) return 0;  // 0 one player, 1 and 2 the halves of two, 4 events and duels
    std::pair<std::uint32_t, std::uint64_t> writes[2];
    std::uint32_t count = 0;
    if (enhanced::on() || ps2::between::on()) writes[count++] = {ps2::enhance::kViewRegister, enhanced::view_number(view)};
    if (view > 2 || !on()) {
        if (count) tell(writes, count);
        return 0;
    }
    g_drawing = view;
    if (view < 2) ++g_turn;
    View &v = g_views[view];
    v.before = v.last;
    v.last = camera_of(here().view_matrix + view * 0x40, g_turn * 4 + view);
    v.cameras[g_turn % v.cameras.size()] = v.last;
    if (v.last.fine) writes[count++] = {kDepthViewRegister, v.last.id};
    if (count) tell(writes, count);
    return 0;
}
// For tests, DW4_VIEW_LOG=1: how many of those put on the list lie wholly beside the picture or behind the camera, with three widths of what a person may cover
void tell_view(std::uint32_t view, std::uint32_t kind, const Vec &p) {
    static std::uint64_t frame = 0;
    static unsigned all = 0, out[3] = {};
    static bool said = false;
    if (frame != frame_count()) {
        if (static const int step = std::getenv("DW4_VIEW_STEP") ? std::atoi(std::getenv("DW4_VIEW_STEP")) : 20; all && frame % step == 0) std::fprintf(stderr, "[view] frame %llu: listed %u, beside the picture %u / %u / %u\n", static_cast<unsigned long long>(frame), all, out[0], out[1], out[2]);
        frame = frame_count(), all = out[0] = out[1] = out[2] = 0;
    }
    float clip[4][4], screen[4][4];
    std::memcpy(clip, g_ram + here().matrices + 4 * 0x180 + view * 64, 64), std::memcpy(screen, g_ram + here().matrices + view * 64, 64);
    if (!said) {
        said = true;
        for (int i = 0; i < 4; ++i) std::fprintf(stderr, "[view] to screen %.3f %.3f %.3f %.3f\n", screen[i][0], screen[i][1], screen[i][2], screen[i][3]);
    }
    ++all;
    const float wides[3] = {110, 300, 700};
    for (int k = 0; k < 3; ++k) {
        const float wide = wides[k] + (kind == 1 ? 90.0f : 0.0f), high = kind == 1 ? 300.0f : 260.0f;
        unsigned beside = 31;
        for (int i = 0; i < 8 && beside; ++i) {
            const Vec v{p.x + (i & 1 ? wide : -wide), p.y + (i & 2 ? high + (k ? wides[k] - 110 : 0) : -60.0f - (k ? wides[k] - 110 : 0)), p.z + (i & 4 ? wide : -wide)};
            const auto row = [&](int n) { return v.x * clip[0][n] + v.y * clip[1][n] + v.z * clip[2][n] + clip[3][n]; };
            static const float part = static_cast<float>(std::atof(std::getenv("DW4_VIEW_LOG")));  // 1 the picture, 0.5 only its middle
            const float x = row(0) / part, y = row(1) / part, w = row(3);
            beside &= (x < -w ? 1u : 0u) | (x > w ? 2u : 0u) | (y < -w ? 4u : 0u) | (y > w ? 8u : 0u) | (w < 0 ? 16u : 0u);
        }
        out[k] += beside != 0;
    }
}

// A model (s4, in Empires s3) is about to be put on the list of those to draw
std::uint32_t person_listed(Cpu &c) {
    if (g_drawing > 2) return 0;
    const std::uint32_t place = c.r[here().listed_place].w[0], kind = ld8(place + 0x39C);
    if (kind > 1) return 0;
    const std::uint32_t man = ld32(here().characters) + static_cast<std::uint32_t>(static_cast<std::int16_t>(ld16(place + 0x398))) * here().character_size;
    const std::uint32_t i = ld8_wide(man + 0x196);
    if (static const bool tell = std::getenv("DW4_VIEW_LOG") != nullptr; tell) tell_view(g_drawing, kind, {ldf(man), ldf(man + 4), ldf(man + 8)});
    if (static const bool nobody = std::getenv("DW4_NOBODY") != nullptr; nobody) return ++g_left_out, here().person_left_out;
    if (i >= kMost || g_views[g_drawing].frames[i] < kPatience) {
        if (static const bool tell = std::getenv("DW4_FOG") != nullptr; tell) {  // for tests: how far from the player those drawn are, in steps of 1,000
            static std::array<unsigned, 32> far{};  // 1,000 each
            static std::uint32_t last = 0;
            const auto at = [](std::uint32_t a) { return std::bit_cast<float>(ld32(a)); };
            const std::uint32_t me = ld32(here().characters);
            if (last != g_turn) {
                std::string line;
                for (std::size_t k = 0; k < far.size(); ++k)
                    if (far[k]) line += " " + std::to_string(k) + ":" + std::to_string(far[k]);
                std::fprintf(stderr, "[drawn] frame %llu:%s\n", static_cast<unsigned long long>(frame_count()), line.c_str());
                far.fill(0), last = static_cast<std::uint32_t>(g_turn);
            }
            ++far[std::min<std::size_t>(31, static_cast<std::size_t>(std::hypot(at(man + 0xF0) - at(me + 0xF0), at(man + 0xF8) - at(me + 0xF8)) / 1000))];
        }
        return ++g_drawn, 0;
    }
    ++g_left_out;
    return mode() == 2 ? 0 : here().person_left_out;
}

void totals(std::uint64_t &drawn, std::uint64_t &left_out) { drawn = g_all_drawn + g_drawn, left_out = g_all_left_out + g_left_out; }

void report() {
    std::fprintf(stderr, "[hidden] models drawn %u, left out behind walls %u; newest depth view %llu frames old\n", g_drawn, g_left_out,
                 static_cast<unsigned long long>(g_turn - std::max({g_views[0].depth.id, g_views[1].depth.id, g_views[2].depth.id}) / 4));
    if (g_sun[0].left_out + g_sun[0].drawn) std::fprintf(stderr, "[hidden] the sun's glare: drawn %llu times, left out behind walls %llu\n", static_cast<unsigned long long>(g_sun[0].drawn), static_cast<unsigned long long>(g_sun[0].left_out));
    g_all_drawn += g_drawn, g_all_left_out += g_left_out;
    g_drawn = g_left_out = 0;
}

}  // namespace dw4ce::hidden
