// Dynasty Warriors 4 Complete Edition: with SHADOWS on, the ground is without the shadows the original has painted into it.
//
// The ground of a stage is a table of points, 500 apart, each with a colour of its own (24 bytes: the height, two words for the picture, its kind and the light of a fire, the colour). Whoever made
// the stages made the points dark on which a tree, a post, a tent, a house or a wall stands. With shadows of our own everything had two.
//
// What is painted is told by its shape: dark places up to two points wide with brighter ones around them, on even ground; on a slope only single points, for there the thin dark lines are the
// rocks. Roads, rivers, gorges and the feet of mountains are wider. And something stands there; where nothing does (houses are part of the land) it has to be darker, for the ground has specks
// of its own. Such a point gets the colour of the brighter ones beside it.
//
// The game adds the light of fires to the same colours and takes it away again (XL 0x1D4D40, 0x1D4B80), so the colours are not set but shifted, and shifted back when SHADOWS is turned off.
//
// Tests: DW4_PAINTED=1 leaves them there; DW4_PAINTED_LOG=1 lists the points; DW4_PAINTED_FLIP=<n>:<last> turns it over every n pictures, the last time at that one.

#include "dw4ce_painted.hpp"

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"

#include "ps2/enhance.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace dw4ce::painted {

using namespace ps2;

namespace {

constexpr std::uint32_t kPoint = 24, kColour = 16, kMostWide = 400;
constexpr float kDark = 0.75f, kBright = 30, kEven = 200;  // how dark it is against what is around it; less than that is dark anyway; how much the ground may rise over two fields
constexpr float kSpeck = 0.5f, kLine = 0.6f, kField = 500, kStands = 350;  // how dark without a thing on it: up to three points, more; how near a thing is to its point

struct Point {
    std::uint32_t at;
    std::array<std::int16_t, 3> more;
    bool shifted;
};
struct Ground {
    bool there = false, known = false, without = false;
    std::uint32_t points = 0, wide = 0, high = 0;
    std::vector<Point> painted;
} g;

bool same_ground() {
    const std::uint32_t head = ld32(here().ground_head);
    return head && ld32(here().ground_points) == g.points && ld32(head) + 1 == g.wide && ld32(head + 4) + 1 == g.high;
}

int colour(std::uint32_t point, std::uint32_t k) { return ld8(point + kColour + k); }

// For every point whether something stands on it
std::vector<bool> things() {
    std::vector<bool> r(static_cast<std::size_t>(g.wide) * g.high);
    const std::uint32_t parts = ld32(here().things_wide) * ld32(here().things_wide + 4), lists = ld32(here().things), end = 0x10000000;
    const std::uint32_t head = ld32(here().ground_head);
    const float left = kField * static_cast<float>(static_cast<std::int32_t>(ld32(head + 8))), upper = kField * static_cast<float>(static_cast<std::int32_t>(ld32(head + 12)));  // where the first point is
    const auto good = [](std::uint32_t at) { return at >= 0x100000 && at < end && !(at & 3); };
    if (!good(lists) || parts > 4096) return r;
    for (std::uint32_t k = 0; k < parts; ++k) {
        const std::uint32_t part = ld32(lists + k * 4), list = good(part) ? ld32(part + 4) : 0, count = good(list) ? ld32(list) : 0;
        for (std::uint32_t i = 0; i < count && count <= 4000; ++i) {
            const std::uint32_t entry = ld32(list + 4 + i * 4), thing = good(entry) ? ld32(entry) : 0;
            if (!good(thing)) continue;
            const float x = std::bit_cast<float>(ld32(thing + 0x50)) - left, z = std::bit_cast<float>(ld32(thing + 0x58)) - upper;
            if (!(x >= 0 && z >= 0 && x < 1e6f && z < 1e6f)) continue;
            for (int b = static_cast<int>(std::ceil((z - kStands) / kField)); b <= static_cast<int>((z + kStands) / kField); ++b)
                for (int a = static_cast<int>(std::ceil((x - kStands) / kField)); a <= static_cast<int>((x + kStands) / kField); ++a)
                    if (a >= 0 && b >= 0 && a < static_cast<int>(g.wide) && b < static_cast<int>(g.high)) r[static_cast<std::size_t>(b) * g.wide + static_cast<std::size_t>(a)] = true;
        }
    }
    return r;
}

void find() {
    const int w = static_cast<int>(g.wide), h = static_cast<int>(g.high);
    const auto number = [w](int x, int y) { return static_cast<std::size_t>(y * w + x); };
    const auto place = [&](int x, int y) { return g.points + static_cast<std::uint32_t>(number(x, y)) * kPoint; };
    // what(x, y) for every place around this one, r in each direction
    const auto around = [w, h](int x, int y, int r, auto what) {
        for (int b = std::max(y - r, 0); b <= std::min(y + r, h - 1); ++b)
            for (int a = std::max(x - r, 0); a <= std::min(x + r, w - 1); ++a) what(a, b);
    };
    const auto everywhere = [w, h](auto what) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) what(x, y);
    };
    std::vector<float> light(number(0, h)), height(light.size());
    everywhere([&](int x, int y) {
        const std::uint32_t at = place(x, y);
        light[number(x, y)] = static_cast<float>(colour(at, 0) + colour(at, 1) + colour(at, 2)) / 3, height[number(x, y)] = std::bit_cast<float>(ld32(at));
    });
    const auto spread = [&](const std::vector<float> &from, bool most) {
        std::vector<float> r(from);
        everywhere([&](int x, int y) { around(x, y, 1, [&](int a, int b) { float &v = r[number(x, y)]; v = most ? std::max(v, from[number(a, b)]) : std::min(v, from[number(a, b)]); }); });
        return r;
    };
    const std::vector<float> filled = spread(spread(light, true), false), top = spread(height, true), bottom = spread(height, false);  // filled: the thin dark places are gone
    const auto dark = [&](int x, int y) { return filled[number(x, y)] >= kBright && light[number(x, y)] < kDark * filled[number(x, y)]; };
    std::vector<char> taken(light.size());
    everywhere([&](int x, int y) {
        int beside = -1;
        if (dark(x, y)) around(x, y, 1, [&](int a, int b) { beside += dark(a, b); });
        taken[number(x, y)] = beside >= 0 && (beside <= 2 || top[number(x, y)] - bottom[number(x, y)] < kEven);
    });
    const std::vector<bool> thing = things();
    std::vector<char> seen(light.size());
    everywhere([&](int x, int y) {  // one group of points after the other
        if (!taken[number(x, y)] || seen[number(x, y)]) return;
        std::vector<std::array<int, 2>> group{{x, y}};
        seen[number(x, y)] = 1;
        float sum = 0;
        bool stands = false;
        for (std::size_t k = 0; k < group.size(); ++k) {
            const auto [a, b] = group[k];
            sum += light[number(a, b)] / filled[number(a, b)], stands = stands || thing[number(a, b)];
            around(a, b, 1, [&](int c, int d) {
                if (taken[number(c, d)] && !seen[number(c, d)]) seen[number(c, d)] = 1, group.push_back({c, d});
            });
        }
        if (stands || sum / static_cast<float>(group.size()) < (group.size() < 4 ? kSpeck : kLine)) return;
        for (const auto &[a, b] : group) taken[number(a, b)] = 0;
    });
    everywhere([&](int x, int y) {
        if (!taken[number(x, y)]) return;
        const std::size_t i = number(x, y);
        std::array<std::vector<int>, 3> others;
        for (int r = 1; r < 4 && others[0].size() < 3; ++r) {
            for (auto &o : others) o.clear();
            around(x, y, r, [&](int a, int b) {
                if (light[number(a, b)] >= kDark * filled[i])
                    for (std::uint32_t k = 0; k < 3; ++k) others[k].push_back(colour(place(a, b), k));
            });
        }
        if (others[0].size() < 3) return;
        Point p{place(x, y), {}, false};
        for (std::uint32_t k = 0; k < 3; ++k) {
            const auto middle = others[k].begin() + static_cast<std::ptrdiff_t>(others[k].size() / 2);
            std::nth_element(others[k].begin(), middle, others[k].end());
            p.more[k] = static_cast<std::int16_t>(*middle - colour(p.at, k));
        }
        g.painted.push_back(p);
    });
}

void shift(bool without) {
    for (Point &p : g.painted) {
        if (p.shifted == without) continue;
        std::array<int, 3> c;
        bool fits = true;
        for (std::uint32_t k = 0; k < 3; ++k) c[k] = colour(p.at, k) + (without ? p.more[k] : -p.more[k]), fits = fits && c[k] >= 0 && c[k] < 256;
        if (!fits) continue;  // a fire beside it: it stays what it is
        for (std::uint32_t k = 0; k < 3; ++k) st8(p.at + kColour + k, static_cast<std::uint8_t>(c[k]));
        p.shifted = without;
    }
}

}  // namespace

void forget() { g = {}; }
void loaded() { g = {}, g.there = ld32(here().characters) != 0; }

std::uint32_t new_ground(Cpu &) {
    g = {};
    g.there = true;
    if (std::getenv("DW4_PAINTED_LOG")) std::fprintf(stderr, "[painted] frame %llu: new ground\n", static_cast<unsigned long long>(frame_count()));
    return 0;
}

void every_frame() {
    static const char *const left = std::getenv("DW4_PAINTED");
    if (!g.there || (left && *left == '1')) return;
    bool wanted = enhance::get().shadows > 0;
    static const std::array<unsigned, 2> flip = [] {
        std::array<unsigned, 2> f{};
        if (const char *v = std::getenv("DW4_PAINTED_FLIP")) std::sscanf(v, "%u:%u", &f[0], &f[1]);
        return f;
    }();
    if (flip[0]) wanted = frame_count() < flip[1] && frame_count() / flip[0] % 2 == 0;
    if (!g.known) {
        if (!wanted) return;
        const std::uint32_t head = ld32(here().ground_head);
        g.points = ld32(here().ground_points);
        if (!head || !g.points) return;
        g.wide = ld32(head) + 1, g.high = ld32(head + 4) + 1;
        if (g.wide < 4 || g.high < 4 || g.wide > kMostWide || g.high > kMostWide) return forget();
        find(), g.known = true;
        std::fprintf(stderr, "[ground] frame %llu: %zu of %u points have a shadow painted on them\n", static_cast<unsigned long long>(frame_count()), g.painted.size(), g.wide * g.high);
        if (std::getenv("DW4_PAINTED_LOG"))
            for (const Point &p : g.painted) std::fprintf(stderr, "[painted] %u %u\n", (p.at - g.points) / kPoint % g.wide, (p.at - g.points) / kPoint / g.wide);
    }
    if (wanted == g.without) return;
    if (!same_ground()) return forget();
    shift(wanted), g.without = wanted;
}

}  // namespace dw4ce::painted
