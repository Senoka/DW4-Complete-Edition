// The flat pictures (menus, displays) of a 16:9 picture: everything keeps its proportions, what stands at a side goes to that side of the
// screen, what stands in the middle stays there, and pictures that fill the screen go on filling it. The engine (ps2/ui.hpp) hands over the
// shapes of a layer at once; which belong together is read off them: shapes that touch are one thing.

#include "dw4ce.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace ps2;
using ui::Place;
using ui::Shape;

namespace dw4ce::layout {

namespace {

constexpr float kWidth = 640, kSmaller = 0.75f, kFree = kWidth * (1 - kSmaller), kMiddle = kFree / 2;
constexpr std::uint32_t kPicture = 0x8C0;      // where both games draw; 0 is what the TV shows
constexpr std::uint32_t kDisplays = 0xFFBF;    // in battle: depths from here on are displays, the rest stands in the world
constexpr std::uint32_t kLetters = 0x34C0;
constexpr std::uint32_t kFrames = 0x39C0;      // the texture with frames, lines and numbers, in both games

enum : std::uint64_t { kEmpires = 1, kBattle = 2 };   // what every_frame() says about the screen; from bit 8 on the number of the overlay

// Time as the shapes tell it: a picture is over when it is copied to where the TV looks. The drawing thread runs behind the game, by more or by
// less, so the game's own count of refreshes says nothing about which shapes belong together.
std::uint64_t g_picture = 1;
struct Seen {    // something that says what the shapes after it are
    std::uint64_t picture = 0, frame = 0;
    void now() { picture = g_picture, frame = frame_count(); }
    bool within(std::uint64_t pictures) const { return picture && g_picture - picture <= pictures && frame_count() - frame <= 60; }    // (in case a page is not copied)
};

struct Box {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    void add(const Shape &s) { x0 = std::min(x0, s.x0), y0 = std::min(y0, s.y0), x1 = std::max(x1, s.x1), y1 = std::max(y1, s.y1); }
    bool across() const { return x0 <= 2 && x1 >= kWidth - 2; }
};

bool blank(const Shape &s) { return s.texture == kLetters && s.textured && s.u0 < 1 && s.v0 < 1 && s.u1 < 17 && s.v1 < 21; }    // the space between words; names are filled up with it
bool nothing(const Shape &s) { return blank(s) || s.x1 <= s.x0 || s.y1 <= s.y0 || s.x1 < -600 || s.y0 >= 448 || s.y1 <= 0; }

// Where a thing goes: how far it is moved to the right of the left edge, 0 to kFree. A thing at an edge keeps its distance from it.
float moved(float x0, float x1) {
    const float left = std::max(0.0f, x0), right = std::max(0.0f, kWidth - x1);
    if (left + right <= 0) return kMiddle;
    const float t = left / (left + right);
    const auto soft = [](float u) { return u * u * (3 - 2 * u); };    // flat at 0 and 1
    const float b = kFree * (t < 0.5f ? soft(2 * t) : 1 + soft(2 * t - 1)) / 2;
    return b + (kMiddle - b) * std::clamp((kWidth - left - right - 440) / 80, 0.0f, 1.0f);    // what is nearly as wide as the picture: in the middle
}

Place squeezed(float b) { return {Place::move, kSmaller, b, 1, 0}; }
Place about(const Box &b) { return squeezed((1 - kSmaller) * (b.x0 + b.x1) / 2); }            // smaller where it is
Place taller(float middle) { return {Place::move, 1, 0, 1 / kSmaller, middle * (1 - 1 / kSmaller)}; }   // as wide as the screen, cut at top and bottom
Place stretched(float split) {                                                               // from the left edge to the right one
    Place p = squeezed(0);
    p.split = split, p.bx2 = kFree;
    return p;
}
Place filled(float left, float right, float b = kMiddle) {                                   // whole, and its edges mirrored beside it
    Place p = squeezed(b);
    p.how = Place::filled, p.left = left, p.right = right;
    return p;
}

// Empires: the fine grid behind the pages of a paused battle
bool grid(const Shape &s) { return s.z == 2 && s.prim == 6 && s.texture == kFrames && std::fabs(s.u0 - 880) < 1 && std::fabs(s.u1 - 1006) < 1 && s.x1 - s.x0 == 250; }

struct Screen {
    const std::vector<Shape> &shapes;
    std::vector<Place> &places;
    int n;
    bool battle, empires, options;   // options: Xtreme Legends' option pages
    int overlay;
    std::vector<int> wide;     // of shapes that go across the screen, alone or as tiles: which box
    std::vector<Box> boxes;
    std::vector<int> rest;     // the shapes that are still to be placed
    std::vector<int> up;
    std::vector<int> layer;    // counts up whenever the whole screen is tinted: a message in front of a darkened page has nothing to do with it
    struct Panel { Box box; int last; };
    std::vector<Panel> panels;
    bool paused = false;       // the pages of a paused battle (Xtreme Legends: with the menus' rules, though the depths are the battle's)
    bool strips = false;       // legend mode: the officers' pictures side by side, more of them than fit into 4:3
    bool scenario = false;     // the page where a panel slides open from the left edge to the right one

    int top(int i) {
        while (up[i] != i) i = up[i] = up[up[i]];
        return i;
    }

    // Pictures and tints across the whole screen come whole or in tiles, side by side, row after row
    void find_wide() {
        wide.assign(static_cast<std::size_t>(n), -1);
        for (int i = 0; i < n;) {
            Box row{};
            row.add(shapes[i]);
            int j = i + 1;
            for (; j < n; ++j) {
                const Shape &a = shapes[j - 1], &b = shapes[j];
                if (b.prim != a.prim || b.z != a.z || std::fabs(b.y0 - a.y0) > 1 || std::fabs(b.y1 - a.y1) > 1 || std::fabs(b.x0 - a.x1) > 1.5f) break;
                row.add(b);
            }
            if (!row.across() || nothing(shapes[i])) {
                ++i;
                continue;
            }
            if (i && wide[i - 1] >= 0 && shapes[i - 1].z == shapes[i].z && std::fabs(boxes.back().y1 - row.y0) < 1.5f) boxes.back().y1 = row.y1;
            else boxes.push_back(row);
            for (; i < j; ++i) wide[i] = static_cast<int>(boxes.size()) - 1;
        }
    }

    // Names and bars over heads: sprites in the world and what is written on them, smaller where they are
    void signs() {
        for (int i = 0; i < n;) {
            const std::uint32_t z = shapes[i].z;
            Box b;
            bool sign = false;
            int j = i;
            for (; j < n && shapes[j].z == z && wide[j] < 0; ++j) {
                if (nothing(shapes[j])) continue;
                b.add(shapes[j]);
                sign |= shapes[j].prim == 6 && shapes[j].textured;
            }
            if (sign && z && z < kDisplays)
                for (int k = i; k < j; ++k) places[k] = about(b);
            i = std::max(j, i + 1);
        }
    }

    static bool frame(const Shape &s) { return s.prim == 4 && s.texture == kFrames; }
    static bool arrow(const Shape &s) { return frame(s) && s.u0 > 158 && s.v0 > 110 && s.u1 < 177 && s.v1 < 129; }    // the player on the small map
    static bool fades(const Shape &s) { return frame(s) && s.x1 - s.x0 < 50 && !arrow(s); }    // the end of a frame, which other things may touch without belonging to it
    bool in_a_row(const Shape &s) const { return s.y1 - s.y0 <= (battle ? 20 : 40) && !frame(s); }   // words and signs

    // Empires: the bright frame around the window one is in. It follows that window, whatever else it touches.
    bool outline(const Shape &s) const { return empires && !battle && s.texture == kFrames && s.textured && s.prim == 6 && s.u0 > 807 && s.u1 < 869 && s.v1 < 61; }

    // The title of a page and the line that says what the buttons do are things of their own, whatever touches them
    int part(const Shape &s) const {
        if (battle) return 16 + static_cast<int>(paused && s.z == 0xFFC1 ? 0xFFC0 : s.z);    // each display has its depth
        if (outline(s)) return 6;
        if (s.y0 >= 402 && s.y1 <= 442) return 1;
        if (s.y1 - s.y0 >= 360) return 5;    // a pillar, or a picture beside the menu
        if (options && s.z == 3 && s.prim == 6 && s.x0 > 300 && s.y1 - s.y0 > 100) return 3;    // the big sign behind the rows
        if (!empires && overlay == 3 && s.z == 3 && s.prim == 6 && s.texture == kFrames && s.x0 >= 200 && s.y0 >= 56 && s.y1 <= 94) return 7;    // the battle's name over its results
        if (paused && s.texture == 0x3BC0 && s.y1 <= 76 && s.x1 <= 256) return 2;    // here the title is made of other pieces
        if (s.z == 0xFFFE && !paused) return 4;    // a message in front of everything
        return s.y1 <= 76 && s.x0 <= 24 && s.y1 - s.y0 >= 24 && s.textured && s.prim == 6 ? 2 : 0;
    }

    // A dark panel comes in three pieces, side by side: an end, the panel and an end. What is drawn on it belongs to it.
    void find_panels() {
        for (int i = 0; i + 2 < n; ++i) {
            const Shape &a = shapes[i], &b = shapes[i + 1], &c = shapes[i + 2];
            const auto next = [](const Shape &s, const Shape &t) { return t.y0 == s.y0 && t.y1 == s.y1 && std::fabs(t.x0 - s.x1) < 1.5f; };
            if (!frame(a) || !frame(b) || !frame(c) || std::fabs(b.u0 - 96) > 1 || std::fabs(b.v0 - 128) > 1 || a.y1 - a.y0 < 40 || !next(a, b) || !next(b, c)) continue;
            panels.push_back({{a.x0, a.y0, c.x1, a.y1}, i + 2});
        }
    }
    bool opens(const Box &b) const { return scenario && b.x0 <= 0 && b.x1 > 320 && b.x1 < kWidth; }
    const Box *panel(int i) const {    // the last one drawn before
        const Shape &s = shapes[i];
        const float x = (s.x0 + s.x1) / 2, y = (s.y0 + s.y1) / 2;
        const Box *found = nullptr;
        for (const Panel &p : panels)
            if (p.last - 2 <= i && x > p.box.x0 && (x < p.box.x1 || opens(p.box)) && y > p.box.y0 - 4 && y < p.box.y1 + 4) found = &p.box;
        return found;
    }

    // Things that stand above one another stay above one another
    void columns(std::vector<Box> &box) {
        std::vector<int> things;
        for (int i = 0; i < n; ++i)
            if (box[i].x1 > box[i].x0) things.push_back(i);
        for (bool again = true; again;) {
            again = false;
            for (std::size_t a = 0; a < things.size(); ++a)
                for (std::size_t b = a + 1; b < things.size(); ++b) {
                    Box &p = box[things[a]], &q = box[things[b]];
                    const float narrow = std::min(p.x1 - p.x0, q.x1 - q.x0), both = std::min(p.x1, q.x1) - std::max(p.x0, q.x0);
                    if (both < 0.8f * narrow || std::max(p.x1, q.x1) - std::min(p.x0, q.x0) > (options ? 580 : 420)) continue;
                    if (part(shapes[things[a]]) != part(shapes[things[b]]) || layer[things[a]] != layer[things[b]]) continue;
                    p.x0 = std::min(p.x0, q.x0), p.y0 = std::min(p.y0, q.y0), p.x1 = std::max(p.x1, q.x1), p.y1 = std::max(p.y1, q.y1);
                    up[things[b]] = things[a], q = {};
                    things.erase(things.begin() + static_cast<std::ptrdiff_t>(b--));
                    again = true;
                }
        }
    }

    // OBJECTIVES of a paused battle: the slanted line from a name to its place on the map, which stands in the middle
    bool leads(const Shape &s) const { return paused && s.z == 0xFFC0 && frame(s) && s.y1 - s.y0 > (battle ? 3 : 6) && std::fabs(s.v0 - 128) < 1 && std::fabs(s.v1 - 132) < 1; }
    void lead(int i) {    // Empires' names are at the sides
        const Shape &s = shapes[i];
        places[i] = squeezed(kMiddle);
        if (s.x1 - s.x0 < 8) return;
        for (int j = 0; j < n; ++j) {    // the line under the name ends where this one begins
            const Shape &t = shapes[j];
            if (t.z != s.z || !frame(t) || leads(t) || std::fabs(t.y1 - s.y0) > 2) continue;
            const auto meets = [&](float x) { return std::fabs(t.x0 - x) < 6 || std::fabs(t.x1 - x) < 6; };
            if (!meets(s.x0) && !meets(s.x1)) continue;
            const float a = s.x0 * kSmaller + (meets(s.x0) ? places[j].bx : kMiddle), b = s.x1 * kSmaller + (meets(s.x0) ? kMiddle : places[j].bx);
            places[i].ax = (b - a) / (s.x1 - s.x0), places[i].bx = a - places[i].ax * s.x0;
            return;
        }
    }

    // A display at a side of a battle stays there, however long what is said in it. What lies on it goes with it, at whatever depth: the fill of
    // a bar, whose length changes all the time, and the frame around it.
    std::vector<int> sides(const std::vector<Box> &box) const {
        std::vector<int> side(box.size());    // -1 left, 1 right
        std::vector<int> open;
        for (int i = 0; i < n; ++i) {
            const Box &b = box[i];
            if (b.x1 <= b.x0) continue;
            const float left = std::max(0.0f, b.x0), right = std::max(0.0f, kWidth - b.x1);
            if (std::min(left, right) <= 48 && std::fabs(left - right) > 16) side[i] = left < right ? -1 : 1;
            else open.push_back(i);
        }
        for (bool again = true; again;) {
            again = false;
            for (const int i : open) {
                const Box &b = box[i];
                for (int j = 0; j < n && !side[i]; ++j) {
                    const Box &c = box[j];
                    const float w = std::min(b.x1, c.x1) - std::max(b.x0, c.x0), h = std::min(b.y1, c.y1) - std::max(b.y0, c.y0);
                    if (side[j] && w > 0 && h > 0 && w * h >= (b.x1 - b.x0) * (b.y1 - b.y0) / 2) side[i] = side[j], again = true;
                }
            }
        }
        return side;
    }

    void group() {
        std::vector<int> leading;
        if (battle) std::erase_if(rest, [&](int i) { return leads(shapes[i]) && (leading.push_back(i), true); });
        up.resize(static_cast<std::size_t>(n)), layer.resize(static_cast<std::size_t>(n));
        for (int i = 0, now = 0; i < n; ++i) up[i] = i, layer[i] = now += wide[i] >= 0 && !shapes[i].textured && boxes[wide[i]].y1 - boxes[wide[i]].y0 >= 440;
        if (!battle && !options)
            std::erase_if(rest, [&](int i) {
                const Box *p = part(shapes[i]) == 0 || part(shapes[i]) == 4 ? panel(i) : nullptr;
                if (!p || (p->x0 <= 0 && p->x1 >= kWidth && !scenario)) return false;
                if (p->x0 <= 0 && p->x1 >= kWidth) return places[i] = squeezed(kMiddle), true;
                return places[i] = squeezed(opens(*p) ? kMiddle * (p->x1 - 320) / (kWidth - 320) : p->x0 <= 0 ? 0 : p->x1 >= kWidth ? kFree : moved(p->x0, p->x1)), true;
            });
        const float space = options ? 150 : 14;    // between two words, or two choices
        std::sort(rest.begin(), rest.end(), [&](int a, int b) { return shapes[a].x0 < shapes[b].x0; });
        for (std::size_t a = 0; a < rest.size(); ++a) {
            const Shape &s = shapes[rest[a]];
            for (std::size_t b = a + 1; b < rest.size() && shapes[rest[b]].x0 <= s.x1 + space; ++b) {
                const Shape &t = shapes[rest[b]];
                if (fades(s) != fades(t) && !frame(s) + !frame(t)) continue;
                if (part(s) != part(t) || layer[rest[a]] != layer[rest[b]] || (t.x0 > s.x1 && !(in_a_row(s) && in_a_row(t)))) continue;
                const bool stacked = std::fabs(s.x0 - t.x0) < 1 || std::fabs(s.x1 - t.x1) < 1;    // the pieces of a frame; other things have to overlap
                const float more = stacked && t.x0 <= s.x1 ? 0.0f : 1.0f;
                if (t.y0 <= s.y1 - more && s.y0 <= t.y1 - more) up[top(rest[a])] = top(rest[b]);
            }
        }
        std::vector<char> led(static_cast<std::size_t>(n));
        for (const int i : rest)
            if (leads(shapes[i])) led[top(i)] = 1;
        std::erase_if(rest, [&](int i) { return led[top(i)] && shapes[i].z == 0xFFC0 && (places[i] = squeezed(kMiddle), true); });    // Xtreme Legends' names are above the map: they stay with it
        std::vector<Box> box(static_cast<std::size_t>(n));
        for (const int i : rest) box[top(i)].add(shapes[i]);
        if (!battle) columns(box);
        const std::vector<int> side = battle ? sides(box) : std::vector<int>{};
        for (const int i : rest) {
            const Box &b = box[top(i)];
            const int p = part(shapes[i]);
            if (battle && side[top(i)]) {
                places[i] = squeezed(side[top(i)] < 0 ? 0 : kFree);
                continue;
            }
            places[i] = squeezed(p == 1 || (p == 5 && b.x0 > 0 && b.x1 >= kWidth) ? kFree : p == 2 || (p == 5 && b.x0 <= 0 && b.x1 < kWidth) ? 0 : moved(b.x0, b.x1));
        }
        for (const int i : leading) lead(i);
        for (const int i : rest) {
            if (part(shapes[i]) != 6) continue;
            const Box &b = box[top(i)];
            float most = 0;
            for (const int j : rest) {
                const Box &c = box[top(j)];
                const float area = (c.x1 - c.x0) * (std::min(b.y1, c.y1) - std::max(b.y0, c.y0));
                if (part(shapes[j]) == 6 || layer[i] != layer[j] || area <= most || c.x0 < b.x0 - 2 || c.x1 > b.x1 + 2 || c.y0 >= b.y1 || c.y1 <= b.y0) continue;
                most = area, places[i] = places[j];
            }
            if (most > 0) continue;
            for (const int j : rest) {    // its rows hang together with the page's header: they go with the frame
                const float x = (shapes[j].x0 + shapes[j].x1) / 2, y = (shapes[j].y0 + shapes[j].y1) / 2;
                if (part(shapes[j]) == 0 && layer[i] == layer[j] && x > b.x0 && x < b.x1 && y > b.y0 && y < b.y1) places[j] = places[i];
            }
        }
    }

    // What needs no neighbours to be placed; true if the shape is done
    bool by_itself(int i, bool main_menu, bool modes, bool road, std::uint32_t ground) {
        const Shape &s = shapes[i];
        if (strips && s.y0 <= 0 && s.y1 >= 448 && s.z <= 1) return places[i] = {Place::move, 0.8f, 64, 0.8f / kSmaller, 224 * (1 - 0.8f / kSmaller)}, true;    // the game draws them from -80 to 720
        if (strips && s.z == 0xA && s.y0 > 270 && s.y1 < 402) return places[i] = squeezed(82), true;     // the name on the chosen one
        if (s.x0 >= kWidth) return places[i] = squeezed(kFree), true;    // waiting beyond an edge
        if (s.x1 <= 0) return places[i] = squeezed(0), true;
        if (s.y1 - s.y0 <= 6 && s.x0 <= 40 && s.x1 >= kWidth - 60) return places[i] = stretched(kWidth / 2), true;   // a line
        if (main_menu && s.z <= 2) return places[i] = wide[i] >= 0 || (s.texture == kFrames && s.x1 > kWidth) ? taller(268) : squeezed(kFree), true;  // about the blade
        if (modes) {    // Empires' first menu
            if (s.z <= 0xFFC3) return places[i] = taller(224), true;
            if (s.z == 0xFFC4) return places[i] = squeezed(kFree), true;
            if (s.z == 0xFFC6 || s.z == 0xFFC7) return places[i] = squeezed(0), true;
            if (s.z == 0xFFCA) return places[i] = stretched(290), true;
        }
        if (road && part(s) != 1) return places[i] = wide[i] >= 0 && s.textured ? filled(24, 60) : squeezed(kMiddle), true;    // its title is in the picture
        const bool map = empires && ground == 2 && overlay != 5, archives = empires && overlay == 5;
        if (wide[i] >= 0) {
            const Box &b = boxes[wide[i]];
            if (!s.textured || b.y1 - b.y0 < 300) return places[i] = {}, true;
            if (archives && s.z == 2) return places[i] = filled(24, 0, kFree), true;    // the figures stand at the right edge
            return places[i] = map && s.z == ground ? filled(kMiddle / kSmaller, kMiddle / kSmaller) : taller(224), true;
        }
        if (map && s.z > ground && s.z <= ground + 2) return places[i] = squeezed(kMiddle), true;
        if (!empires && ground == 2 && s.z > ground && s.z <= ground + 2 && s.prim == 6 && s.texture != kFrames && !panel(i)) return places[i] = taller(224), true;
        return false;
    }

    // What stands behind a menu says which it is. It may have come before a figure in 3D, so it is remembered for the rest of the picture.
    struct Behind {
        Seen when;
        bool main_menu = false, modes = false, road = false;
        std::uint32_t ground = 0;    // the depth of the picture on which things have their places
    };

    void menu() {
        static Behind behind;
        const bool still = behind.when.within(3);
        bool main_menu = still && behind.main_menu, modes = still && behind.modes, road = still && behind.road, any = false;
        std::uint32_t ground = still ? behind.ground : 0;
        for (int i = 0; i < n; ++i) {
            if (shapes[i].frame != kPicture || nothing(shapes[i])) continue;
            any |= wide[i] >= 0 && shapes[i].textured && boxes[wide[i]].y1 - boxes[wide[i]].y0 >= 300;
        }
        if (any) main_menu = modes = road = false, ground = 0;
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            main_menu |= !empires && s.z == 1 && s.x0 < -200 && s.x1 > 800;
            road |= any && !empires && overlay == 3 && s.z == 1 && s.prim == 6 && s.texture == 0x2360 && s.x1 - s.x0 == 16;    // the stages on the road to unification
            modes |= empires && s.z == 0xF29 && s.texture == 0x2300;
            if (wide[i] >= 0 && s.textured && s.z >= 1 && s.z < 16 && boxes[wide[i]].y1 - boxes[wide[i]].y0 >= 300) ground = std::max(ground, s.z);
        }
        for (const Shape &s : shapes) strips |= !empires && s.z == 0 && s.prim == 6 && s.texture == 0x26A0 && s.y0 == 0 && s.y1 == 448 && s.x1 - s.x0 == 48;
        find_panels();
        scenario = !empires && ground == 2;
        if (any) behind = {{}, main_menu, modes, road, ground}, behind.when.now();
        bool title = !any && !still;    // the title in the opening: letters across the middle and nothing else
        for (int i = 0; i < n; ++i) title &= wide[i] >= 0 || nothing(shapes[i]) || (shapes[i].y0 > 190 && shapes[i].y1 < 258);
        for (int i = 0; i < n; ++i)
            if (title && wide[i] < 0) places[i] = squeezed(kMiddle);   // the title in the opening, letter by letter
            else if (shapes[i].frame == kPicture && !nothing(shapes[i]) && !by_itself(i, main_menu, modes, road, ground)) rest.push_back(i);
    }

    // A duel: portraits and names at the sides, the clock in the middle, and the bars as long as it takes from one to the other
    static float along(float x) {
        constexpr float from = 96, to = 277, a = from * kSmaller, b = to * kSmaller + kMiddle;
        return x <= from ? x * kSmaller : x >= to ? x * kSmaller + kMiddle : a + (x - from) * (b - a) / (to - from);
    }
    static Place duel(const Shape &s) {
        const bool right = s.x0 + s.x1 > kWidth;
        if (s.x0 >= 280 && s.x1 <= kWidth - 280) return squeezed(kMiddle);
        if (s.y1 > 30) return squeezed(right ? kFree : 0);
        const float a = right ? kWidth - along(kWidth - s.x0) : along(s.x0), b = right ? kWidth - along(kWidth - s.x1) : along(s.x1);
        Place p = squeezed(0);
        p.ax = (b - a) / (s.x1 - s.x0), p.bx = a - p.ax * s.x0;
        return p;
    }

    void fight() {
        signs();
        const bool duelling = !empires && std::any_of(shapes.begin(), shapes.end(), [](const Shape &s) {
            return s.z == 0xFFC0 && s.texture == kFrames && s.x0 == 288 && s.x1 == 352 && std::fabs(s.u0 - 544) < 1 && std::fabs(s.v0 - 200) < 1;    // the clock
        });
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            if (empires && grid(s)) {    // three tiles across, 744 wide in all: from edge to edge, and as much higher
                constexpr float a = kWidth / 744;
                places[i] = {Place::move, a, 0, a / kSmaller, 0};
                continue;
            }
            if (s.frame != kPicture || nothing(s) || wide[i] >= 0 || s.y0 >= 224) continue;
            if (duelling && s.z == 0xFFC0 && s.y1 <= 60) {
                places[i] = duel(s);
                continue;
            }
            if (s.y1 - s.y0 <= 4 && s.x0 <= 40 && s.x1 >= kWidth - 60 && !(paused && s.z == 0xFFC0)) {    // (there it is the edge of a box)
                places[i] = stretched(kWidth / 2);
                continue;
            }
            if (std::any_of(boxes.begin(), boxes.end(), [&](const Box &b) { return b.y1 - b.y0 < 60 && s.y0 >= b.y0 - 2 && s.y1 <= b.y1 + 2 && s.z > (empires ? 0xFFC3 : 0xFFC2); })) {    // (Empires' clock between two players stands at FFC3)
                places[i] = squeezed(kMiddle);    // a message, on its band
                continue;
            }
            if (s.z >= kDisplays || (s.z == 0 && s.prim == 6 && s.textured)) rest.push_back(i);
        }
    }
};

bool said_frame() {   // DW4_TRACE_WIDE=<frame>[-<frame>][,...]: the shapes of these frames and where they went
    static const char *const trace = std::getenv("DW4_TRACE_WIDE");
    for (const char *p = trace; p && *p;) {
        char *end = nullptr;
        const std::uint64_t from = std::strtoull(p, &end, 10), to = *end == '-' ? std::strtoull(end + 1, &end, 10) : from;
        if (frame_count() >= from && frame_count() <= to) return true;
        p = *end == ',' ? end + 1 : nullptr;
    }
    return false;
}

// Xtreme Legends' pages of a paused battle stand on a grey ground, dark above and lighter below. They come before the page itself.
bool pausing(const std::vector<Shape> &shapes) {
    static Seen when;
    const auto ground = [](const Shape &a, const Shape &b) { return a.prim == 4 && !a.textured && a.rgba == 0x80040404 && a.y0 == 0 && a.y1 == 160 && b.prim == 4 && !b.textured && b.y1 == 224; };
    if (std::any_of(shapes.begin(), shapes.end(), grid) || std::adjacent_find(shapes.begin(), shapes.end(), ground) != shapes.end()) when.now();
    return when.within(1);
}

void decide(const std::vector<Shape> &given, std::vector<Place> &places, std::uint64_t what) {
    const bool paused = what & kBattle && pausing(given), pages = paused && !(what & kEmpires);
    std::vector<Shape> full;
    if (pages) {    // a battle is drawn with half the lines
        full = given;
        for (Shape &s : full) s.y0 *= 2, s.y1 *= 2;
        what &= ~static_cast<std::uint64_t>(kBattle);
    }
    const std::vector<Shape> &shapes = pages ? full : given;
    Screen s{shapes, places, static_cast<int>(shapes.size()), (what & kBattle) != 0, (what & kEmpires) != 0, (what >> 8 & 0xFF) == 5 && !(what & kEmpires), static_cast<int>(what >> 8 & 0xFF),
             {}, {}, {}, {}, {}, {}, paused};
    s.find_wide();
    if (s.battle) s.fight();
    else s.menu();
    s.group();
    if (pages)
        for (Place &p : places) p.by /= 2;
    if (std::any_of(given.begin(), given.end(), [](const Shape &s) { return s.frame == 0; })) ++g_picture;
    if (!said_frame()) return;
    std::fprintf(stderr, "[wide] frame %llu, screen %llX: %d shapes\n", static_cast<unsigned long long>(frame_count()), static_cast<unsigned long long>(what), s.n);
    for (int i = 0; i < s.n; ++i) {
        const Shape &a = shapes[i];
        const Place &p = places[i];
        if (!nothing(a) && a.frame == kPicture)
            std::fprintf(stderr, "[wide] %4d %4.0f,%4.0f-%4.0f,%4.0f z%-4X p%d T%-4X %08X %s x%.2f+%.0f y%.2f uv %.0f,%.0f-%.0f,%.0f\n", i, a.x0, a.y0, a.x1, a.y1, a.z, a.prim,
                         a.textured ? a.texture : 0, a.rgba, p.how == Place::keep ? "keep" : p.how == Place::filled ? "fill" : "move", p.ax, p.bx, p.ay, a.u0, a.v0, a.u1, a.v1);
        if (!s.up.empty() && s.top(i) == i && !nothing(a)) {
            Box b;
            for (int j = 0; j < s.n; ++j)
                if (s.top(j) == i) b.add(shapes[j]);
            if (b.x1 - b.x0 > a.x1 - a.x0) std::fprintf(stderr, "[wide] %4d holds %.0f,%.0f-%.0f,%.0f\n", i, b.x0, b.y0, b.x1, b.y1);
        }
    }
}

}  // namespace

void start() { ui::set_decide(decide); }

void every_frame() {
    if (!g_options.widescreen) return;
    const bool empires = running() == Game::Empires;
    const std::uint32_t overlay = empires ? 0x6A5000 : 0x61A800;
    std::uint64_t screen = empires ? kEmpires : 0;
    if (ld32(empires ? 0x3C8130 : 0x3626F0) & 0x9000) screen |= kBattle;
    if (ld32(overlay) == 0x336F574D) screen |= static_cast<std::uint64_t>(1 + (ld32(overlay + 4) & 0xF)) << 8;   // "MWo3" and the overlay's number
    static std::uint64_t said = ~0ull;
    if (screen != said) ui::set_screen(said = screen);
}

}  // namespace dw4ce::layout
