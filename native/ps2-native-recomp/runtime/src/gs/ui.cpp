// See ps2/ui.hpp.
#include "ui.hpp"

#include "gif.hpp"

#include "ps2/system.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ps2::gs::ui {

namespace {
ps2::ui::Decide g_decide = nullptr;
std::uint64_t g_screen = 0;
std::vector<ps2::ui::Shape> g_shapes;
std::vector<ps2::ui::Place> g_places;
std::vector<std::uint32_t> g_shape_of;   // of each primitive
std::size_t g_next = 0;
constexpr float kWidth = 640.0f;
}

bool g_placing = false;

bool wanted() { return g_options.widescreen && g_decide; }
void screen(std::uint64_t value) { g_screen = value; }

Reader::Reader() {
    const State &s = g_state;
    prim_ = s.prim, prmode_ = s.prmode, prmodecont_ = s.prmodecont, uv_ = s.uv, st_ = s.st, rgba_ = static_cast<std::uint32_t>(s.rgbaq), q_ = s.q, count_ = s.count;
    for (int i = 0; i < 2; ++i) tex0_[i] = s.ctx[i].tex0, offset_[i] = s.ctx[i].xyoffset, frame_[i] = s.ctx[i].frame;
    for (int i = 0; i < 3; ++i) queue_[i] = {static_cast<float>(s.queue[i].x), static_cast<float>(s.queue[i].y), 0, 0, s.queue[i].z};
    g_shapes.clear(), g_shape_of.clear();
}

void Reader::packed(std::uint32_t reg, const Reg128 &q) {
    switch (reg) {
    case 0x0: write(0x00, q.d[0] & 0x7FFu); break;
    case 0x1: rgba_ = (q.w[0] & 0xFFu) | ((q.w[1] & 0xFFu) << 8) | ((q.w[2] & 0xFFu) << 16) | ((q.w[3] & 0xFFu) << 24); break;
    case 0x2: st_ = q.d[0], std::memcpy(&q_, &q.w[2], 4); break;
    case 0x3: uv_ = (q.w[0] & 0x3FFFu) | ((q.w[1] & 0x3FFFu) << 16); break;
    case 0x4: vertex(q.w[0] & 0xFFFFu, q.w[1] & 0xFFFFu, (q.w[2] >> 4) & 0xFFFFFFu, !((q.d[1] >> 47) & 1u)); break;
    case 0x5: vertex(q.w[0] & 0xFFFFu, q.w[1] & 0xFFFFu, q.w[2], !((q.d[1] >> 47) & 1u)); break;
    case 0xE: write(static_cast<std::uint32_t>(q.d[1]) & 0xFFu, q.d[0]); break;
    case 0xF: break;
    default: write(reg, q.d[0]); break;
    }
}

void Reader::write(std::uint32_t reg, std::uint64_t value) {
    const auto x = static_cast<std::uint32_t>(value) & 0xFFFFu, y = static_cast<std::uint32_t>(value >> 16) & 0xFFFFu, z = static_cast<std::uint32_t>(value >> 32);
    switch (reg) {
    case 0x00: prim_ = value, count_ = 0, fresh_ = true; break;
    case 0x01: rgba_ = static_cast<std::uint32_t>(value), std::memcpy(&q_, &z, 4); break;
    case 0x02: st_ = value; break;
    case 0x03: uv_ = value; break;
    case 0x04: vertex(x, y, z & 0xFFFFFFu, true); break;
    case 0x05: vertex(x, y, z, true); break;
    case 0x0C: vertex(x, y, z & 0xFFFFFFu, false); break;
    case 0x0D: vertex(x, y, z, false); break;
    case 0x06: case 0x07: tex0_[reg - 0x06] = value; break;
    case 0x18: case 0x19: offset_[reg - 0x18] = value; break;
    case 0x1A: prmodecont_ = value; break;
    case 0x1B: prmode_ = value; break;
    case 0x4C: case 0x4D: frame_[reg - 0x4C] = value; break;
    default: break;
    }
}

void Reader::vertex(std::uint32_t x, std::uint32_t y, std::uint32_t z, bool draw) {
    const std::uint64_t attr = prmodecont_ & 1u ? prim_ : (prim_ & 7u) | (prmode_ & ~std::uint64_t{7});
    const bool textured = attr & 0x10u, texels = textured && (attr & 0x100u);
    const std::uint64_t tex0 = tex0_[(attr >> 9) & 1u];
    if (count_ >= 3) count_ = 2;
    Corner &c = queue_[count_++];
    c = {static_cast<float>(x), static_cast<float>(y), 0, 0, z};
    if (texels) {
        c.u = static_cast<float>(uv_ & 0x3FFFu) / 16.0f, c.v = static_cast<float>((uv_ >> 16) & 0x3FFFu) / 16.0f;
    } else if (textured) {
        float s, t;
        const auto sb = static_cast<std::uint32_t>(st_), tb = static_cast<std::uint32_t>(st_ >> 32);
        std::memcpy(&s, &sb, 4), std::memcpy(&t, &tb, 4);
        if (q_ != 0) c.u = s / q_ * static_cast<float>(1u << ((tex0 >> 26) & 0xFu)), c.v = t / q_ * static_cast<float>(1u << ((tex0 >> 30) & 0xFu));
    }
    const std::uint32_t prim = static_cast<std::uint32_t>(prim_) & 7u;
    const int needed = prim == 0 ? 1 : (prim == 1 || prim == 2 || prim == 6) ? 2 : prim == 7 ? 1 : 3;
    if (count_ < needed) return;
    if (!draw) {
        fresh_ = true;
    } else {
        const std::uint64_t offset = offset_[(attr >> 9) & 1u];
        const float ox = static_cast<float>(offset & 0xFFFFu), oy = static_cast<float>((offset >> 32) & 0xFFFFu);
        ps2::ui::Shape s{1e9f, 1e9f, -1e9f, -1e9f, 1e9f, 1e9f, -1e9f, -1e9f, z, rgba_, static_cast<std::uint32_t>(tex0 & 0x3FFFu),
                         static_cast<std::uint32_t>(frame_[(attr >> 9) & 1u] & 0x1FFu) * 32, path, 1, static_cast<std::uint8_t>(prim), textured, texels};
        for (int i = 0; i < needed; ++i) {
            const float px = (queue_[i].x - ox) / 16.0f, py = (queue_[i].y - oy) / 16.0f;
            s.x0 = std::min(s.x0, px), s.x1 = std::max(s.x1, px), s.y0 = std::min(s.y0, py), s.y1 = std::max(s.y1, py);
            s.u0 = std::min(s.u0, queue_[i].u), s.u1 = std::max(s.u1, queue_[i].u), s.v0 = std::min(s.v0, queue_[i].v), s.v1 = std::max(s.v1, queue_[i].v);
        }
        if (needed == 3 && !fresh_ && !g_shapes.empty() && g_shapes.back().prim == prim) {
            ps2::ui::Shape &b = g_shapes.back();
            b.x0 = std::min(b.x0, s.x0), b.x1 = std::max(b.x1, s.x1), b.y0 = std::min(b.y0, s.y0), b.y1 = std::max(b.y1, s.y1);
            b.u0 = std::min(b.u0, s.u0), b.u1 = std::max(b.u1, s.u1), b.v0 = std::min(b.v0, s.v0), b.v1 = std::max(b.v1, s.v1);
            ++b.parts;
        } else {
            g_shapes.push_back(s);
        }
        fresh_ = false;
        g_shape_of.push_back(static_cast<std::uint32_t>(g_shapes.size() - 1));
    }
    switch (prim) {  // as gs.cpp's kick()
    case 2: queue_[0] = queue_[1], count_ = 1; break;
    case 4: queue_[0] = queue_[1], queue_[1] = queue_[2], count_ = 2; break;
    case 5: queue_[1] = queue_[2], count_ = 2; break;
    default: count_ = 0; break;
    }
}

void ask() {
    if (std::any_of(g_shapes.begin(), g_shapes.end(), [](const auto &s) { return s.frame == 0; })) film_over();
    g_places.assign(g_shapes.size(), {});
    if (g_decide && !g_shapes.empty()) g_decide(g_shapes, g_places, g_screen);
}

void keep(Kept &k) { k.places = g_places, k.shape_of = g_shape_of; }
void use(const Kept &k) { g_places = k.places, g_shape_of = k.shape_of; }

void begin() {
    g_next = 0;
    g_placing = true;
}

void end() { g_placing = false; }

void draw(State &s, int needed, void (*now)(State &, int)) {
    const std::size_t n = g_next++;
    const ps2::ui::Place p = n < g_shape_of.size() ? g_places[g_shape_of[n]] : ps2::ui::Place{};
    if (p.how == ps2::ui::Place::keep) return now(s, needed);
    const std::uint64_t attr = s.prmodecont & 1u ? s.prim : (s.prim & 7u) | (s.prmode & ~std::uint64_t{7});
    const std::uint64_t offset = s.ctx[(attr >> 9) & 1u].xyoffset;
    const float ox = static_cast<float>(offset & 0xFFFFu), oy = static_cast<float>((offset >> 32) & 0xFFFFu);
    Vertex kept[3];
    std::copy(s.queue, s.queue + 3, kept);
    const auto put = [&](float ax, float bx) {
        for (int i = 0; i < needed; ++i) {
            s.queue[i] = kept[i];
            const float x = static_cast<float>(kept[i].x) - ox;
            s.queue[i].x = static_cast<std::uint32_t>(std::clamp(std::lround(ox + x * ax + (x >= p.split * 16.0f ? p.bx2 : bx) * 16.0f), 0l, 0xFFFFl));
            s.queue[i].y = static_cast<std::uint32_t>(std::clamp(std::lround(oy + (static_cast<float>(kept[i].y) - oy) * p.ay + p.by * 16.0f), 0l, 0xFFFFl));
        }
        if (ax < 0 && (s.prim & 7u) == 6) {  // a sprite's first corner stays its left one
            std::swap(s.queue[0].x, s.queue[1].x), std::swap(s.queue[0].u, s.queue[1].u), std::swap(s.queue[0].s, s.queue[1].s);
        }
        now(s, needed);
    };
    put(p.ax, p.bx);
    if (p.how == ps2::ui::Place::filled) {
        const float right = p.ax * kWidth + p.bx;
        if (p.left > 0 && p.bx > 0) put(-p.bx / p.left, p.bx);
        if (const float a = (kWidth - right) / std::max(1.0f, p.right); p.right > 0 && a > 0) put(-a, right + a * kWidth);
    }
    std::copy(kept, kept + 3, s.queue);
}

}

namespace ps2::ui {
void set_decide(Decide decide) { ps2::gs::ui::g_decide = decide; }
void set_screen(std::uint64_t screen) { ps2::gif::set_screen(screen); }
}
