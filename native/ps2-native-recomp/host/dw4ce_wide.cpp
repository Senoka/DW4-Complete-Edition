// The flat pictures (menus, displays) of a 16:9 picture: everything keeps its proportions, what stands at a side goes to that side of the
// screen, what stands in the middle stays there, and pictures that fill the screen go on filling it. The engine (ps2/ui.hpp) hands over the
// shapes of a layer at once; which belong together is read off them: shapes that touch are one thing.

#include "dw4ce.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_clash.hpp"
#include "dw4ce_command.hpp"
#include "dw4ce_guest.hpp"
#include "dw4ce_wide_rests.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <tuple>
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

enum : std::uint64_t { kEmpires = 1, kBattle = 2, kTimeline = 1ull << 20 };   // what every_frame() says about the screen; from bit 8 on the number of the overlay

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
Place taller(float middle) { return {Place::move, 1, 0, 1 / kSmaller, middle * (1 - 1 / kSmaller)}; }   // as wide as the screen, cut at top and bottom
Place gridded() {    // three tiles across, 744 wide in all: from edge to edge, and as much higher
    constexpr float a = kWidth / 744;
    return {Place::move, a, 0, a / kSmaller, 0};
}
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

// Empires: the fine grid behind the pages of a paused battle and those before one
bool grid(const Shape &s) { return s.z == 2 && s.prim == 6 && s.texture == kFrames && std::fabs(s.u0 - 880) < 1 && std::fabs(s.u1 - 1006) < 1 && s.x1 - s.x0 == 250; }

// Where a piece will stand when its page has come to rest (dw4ce_wide_rests.hpp), below 0 where that is not known
float rest_on(std::uint64_t screen, const Shape &s) {
    struct Less {
        static auto key(const Rest &r) { return std::tie(r.screen, r.z, r.prim, r.texture, r.u, r.v, r.y); }
        bool operator()(const Rest &a, const Rest &b) const { return key(a) < key(b); }
    };
    if (screen > 0xFFFF || s.z > 0xFFFF) return -1;
    const auto whole = [](float v) { return static_cast<std::int16_t>(std::nearbyint(std::clamp(v, -9999.0f, 9999.0f))); };
    const bool letter = s.textured && s.texture == kLetters;    // whatever is written there
    const Rest want{static_cast<std::uint16_t>(screen), static_cast<std::uint16_t>(s.z), s.prim, static_cast<std::uint16_t>(s.textured ? s.texture : 0), letter ? std::int16_t{0} : whole(s.u0), letter ? std::int16_t{0} : whole(s.v0), whole(s.y0), 0};
    const Rest *const r = std::lower_bound(std::begin(kRests), std::end(kRests), want, Less());
    const auto off = [&](const Rest *p) {    // letters that dance a little up and down on their way are still the same
        const bool like = p >= std::begin(kRests) && p < std::end(kRests) && p->screen == want.screen && p->z == want.z && p->prim == want.prim && p->texture == want.texture && p->u == want.u && p->v == want.v;
        return like ? std::abs(p->y - want.y) : 1000;
    };
    const Rest *const best = r > std::begin(kRests) && off(r - 1) < off(r) ? r - 1 : r;
    return off(best) <= 5 ? static_cast<float>(best->to) : -1;
}

// Empires has most of its pages in the program itself, and then the number of the module in memory is the one of whatever was visited last: a page is looked for
// under the other numbers too, and counts when all that know the piece agree.
float rest_of(std::uint64_t screen, const Shape &s) {
    float to = rest_on(screen, s);
    if (to >= 0 || (screen & 0xFF) != kEmpires) return to;
    for (std::uint64_t other = kEmpires; other <= (std::uint64_t{8} << 8 | kEmpires); other += 0x100) {
        const float there = other == screen ? -1 : rest_on(other, s);
        if (there < 0) continue;
        if (to >= 0 && std::fabs(there - to) > 1) return -1;
        to = there;
    }
    return to;
}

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
    bool window = false;       // Empires: the page stands in a window in the middle, which grows out of it; its rows grow by themselves, at first beside it
    bool faces = false;        // the page where an officer is chosen
    bool stages = false;       // the page where a stage of Musou Mode is chosen, on a map
    bool land = false;         // the page of Free Mode where a place on the map is chosen, and then one of its stages
    bool heads = false;        // Empires' VS MODE: the page where a character is chosen, a field of small portraits between the panels of the two players
    bool forces = false;       // the page where a force is chosen: its emblems turn like a wheel, the officers' faces below them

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

    // Names and bars over heads: sprites in the world and what is written on them. The games work out one point P for a head and hang both on it (Xtreme
    // Legends 0x19A9A0): a name begins at P, its shadow 2 before it; a bar's inside begins at P, its frame 8 before it. In 16:9 P is the head as well, and each
    // of them gets 3/4 as wide around its own P, so it stands to the head as in 4:3. A name begins with its shadow and a bar with the left end of its frame, 8
    // wide with the next piece behind it: soldiers at the same depth come right after one another. (runs/signs.py and runs/drawn.py check it by the numbers.)
    void signs() {
        for (int i = 0; i < n;) {
            const std::uint32_t z = shapes[i].z;
            int j = i;
            bool sign = false;
            for (; j < n && shapes[j].z == z && wide[j] < 0; ++j) sign |= !nothing(shapes[j]) && shapes[j].prim == 6 && shapes[j].textured;
            if (sign && z && z < kDisplays) {
                bool begun = false, panel = false;
                float point = 0;
                for (int k = i; k < j; ++k) {
                    const Shape &s = shapes[k];
                    if (s.prim == 6 && s.textured && s.x1 > s.x0) {
                        // one bar for a squad (dw4ce_bars.cpp) begins with the left end of the metal frame, and P is the middle of it. What follows is hung on the same P
                        if (s.texture == kFrames && s.x1 - s.x0 < 8.1f && std::fabs(s.u0 - 73.5f) < 1.1f && std::fabs(s.v0 - 192.5f) < 1.1f && s.u1 - s.u0 < 2) {
                            const float middle = s.x0 + bars::kPanel / 2 * (s.x1 - s.x0) / 8;  // (smaller far away with BARS BY DISTANCE: the piece is 8 wide at its full size)
                            if (!panel || std::fabs(middle - point) > 0.5f) point = middle, begun = panel = true;
                        }
                        // that of one person (DW2) begins with the same piece, taken from four lines lower: there P is where the life begins, 2 behind it
                        if (s.texture == kFrames && s.x1 - s.x0 < 8.1f && std::fabs(s.u0 - 73.5f) < 1.1f && std::fabs(s.v0 - 196.5f) < 1.1f && s.u1 - s.u0 < 2) point = s.x0 + (s.x1 - s.x0) / 4, begun = panel = true;
                        if (s.texture != kFrames) panel = false;
                        const bool end = !panel && s.texture == kFrames && std::fabs(s.x1 - s.x0 - 8) < 0.1f && k + 1 < j && std::fabs(shapes[k + 1].x0 - s.x1) < 0.1f;
                        // with BARS BY DISTANCE both are smaller far away, and so is what lies between where they begin and P
                        const float wide = s.x1 - s.x0;
                        if (!panel && s.texture == kFrames && wide < 7.95f && std::fabs(s.u0 - (empires ? 48.5f : 64.5f)) < 0.1f && std::fabs(s.v0 - (empires ? 128.5f : 176.5f)) < 0.1f && k + 1 < j && std::fabs(shapes[k + 1].x0 - s.x1) < 0.1f) point = s.x1, begun = true;
                        else if (s.texture != kFrames && wide < 131.9f && std::fabs(s.u1 - s.u0 - 128) < 0.1f && std::fabs(s.v1 - s.v0 - 20) < 0.1f && std::fabs(wide / 11 - s.y1 + s.y0) < 0.2f) point = s.x0 + wide / 66, begun = true;
                        else if (!panel && (end || s.texture != kFrames || !begun)) point = s.x0 + (s.texture == kFrames ? 8.0f : 2.0f), begun = true;
                    }
                    if (begun) places[k] = squeezed((1 - kSmaller) * point);
                }
            }
            i = std::max(j, i + 1);
        }
    }

    static bool frame(const Shape &s) { return s.prim == 4 && s.texture == kFrames; }
    static bool arrow(const Shape &s) { return frame(s) && s.u0 > 158 && s.v0 > 110 && s.u1 < 177 && s.v1 < 129; }    // the player on the small map
    static bool fades(const Shape &s) { return frame(s) && s.x1 - s.x0 < 50 && !arrow(s); }    // the end of a frame, which other things may touch without belonging to it
    bool in_a_row(const Shape &s) const { return s.y1 - s.y0 <= (battle ? 20 : 40) && !frame(s); }   // words and signs

    // Empires: the bright frame around the window one is in. It follows that window, whatever else it touches.
    bool outline(const Shape &s) const { return empires && !battle && s.texture == kFrames && s.textured && s.prim == 6 && s.u0 > 807 && s.u1 < 869 && s.v1 < 61; }

    static bool head(const Shape &s) { return s.z == 0x31 && s.prim == 6 && s.texture == 0x23C0; }
    static bool in_field(const Shape &s) { return s.z == 0x31 || s.z == 0x33 || s.z == 0x34 || (s.z == 0x32 && s.textured && (s.texture == 0x2F00 || s.texture == 0x2360)); }

    // The title of a page and the line that says what the buttons do are things of their own, whatever touches them
    int part(const Shape &s) const {
        if (battle && !paused && s.z == 0xFFC0)
            for (const Box &b : balances)
                if (s.x0 >= b.x0 - 1 && s.x1 <= b.x1 + 1 && s.y0 >= b.y0 - 1 && s.y1 <= b.y1 + 1) return 15;
        if (battle) return 16 + static_cast<int>(paused && s.z == 0xFFC1 ? 0xFFC0 : s.z);    // each display has its depth
        if (outline(s)) return 6;
        // The mark 1P hangs over the left edge of a head, and at the lowest one beside the field (Hanzo's, with the 19 of Samurai Warriors) it touches the panel: field and panel were one thing then and
        // moved towards each other, up to 1.30.3
        if (heads && in_field(s)) return 8;
        if (s.y0 >= 402 && s.y1 <= 442 && !(!empires && overlay == 4 && s.z > 2 && s.z < 0x80) && !(empires && help_z && s.z != help_z)) return 1;    // (Xtreme Mode has it at 80: what is before that is a panel on its way up)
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
                    if (both < 0.8f * narrow || std::max(p.x1, q.x1) - std::min(p.x0, q.x0) > (options || (empires && std::fabs(p.x0 - q.x0) < 20) ? 580 : 420)) continue;
                    if (part(shapes[things[a]]) != part(shapes[things[b]]) || layer[things[a]] != layer[things[b]]) continue;
                    p.x0 = std::min(p.x0, q.x0), p.y0 = std::min(p.y0, q.y0), p.x1 = std::max(p.x1, q.x1), p.y1 = std::max(p.y1, q.y1);
                    up[things[b]] = things[a], q = {};
                    things.erase(things.begin() + static_cast<std::ptrdiff_t>(b--));
                    again = true;
                }
        }
    }

    // OBJECTIVES of a paused battle, and the replay of a battle after it: the slanted line from a name to its place on the map, which stands in the middle
    bool replay() const { return !empires && !battle && overlay == 3; }
    bool leads(const Shape &s) const { return (paused || replay()) && s.z == 0xFFC0 && frame(s) && s.y1 - s.y0 > (battle ? 3 : 6) && std::fabs(s.v0 - 128) < 1 && std::fabs(s.v1 - 132) < 1; }
    void lead(int i) {    // Empires' names are at the sides, and those of the replay
        const Shape &s = shapes[i];
        places[i] = squeezed(kMiddle);
        if (s.x1 - s.x0 < 8) return;
        for (int j = 0; j < n; ++j) {    // the line under the name ends where this one begins
            const Shape &t = shapes[j];
            const bool near = replay() ? std::fabs(t.y0 - s.y0) < 5 || std::fabs(t.y1 - s.y1) < 5 : std::fabs(t.y1 - s.y0) <= 2;
            if (t.z != s.z || !frame(t) || leads(t) || !near || (t.rgba >> 24) <= 3) continue;
            const auto meets = [&](float x) { return std::fabs(t.x0 - x) < 6 || std::fabs(t.x1 - x) < 6; };
            if (!meets(s.x0) && !meets(s.x1)) continue;
            const float a = s.x0 * kSmaller + (meets(s.x0) ? places[j].bx : kMiddle), b = s.x1 * kSmaller + (meets(s.x0) ? kMiddle : places[j].bx);
            places[i].ax = (b - a) / (s.x1 - s.x0), places[i].bx = a - places[i].ax * s.x0;
            return;
        }
    }

    // A display at a side of a battle stays there, however long what is said in it. What lies on it goes with it, at whatever depth: the fill of
    // a bar, whose length changes all the time, and the frame around it.
    std::vector<int> sides(const std::vector<Box> &box) {
        std::vector<int> side(box.size());    // -1 left, 1 right
        std::vector<int> open;
        // The small map stands in a field at the right (464 to 624) and in the middle of it when it is narrow. A ring that opens and closes on it made the whole
        // wider and narrower, and the map went to and fro with it (up to 1.22.1; Jie Ting): with the player on it it is the map, and that is at the right.
        if (!paused)
            for (int i = 0; i < n; ++i)
                if (const Box &b = box[top(i)]; arrow(shapes[i]) && b.x1 > b.x0 && b.x0 >= kWidth / 2) side[top(i)] = 1;
        for (int i = 0; i < n; ++i) {
            const Box &b = box[i];
            if (b.x1 <= b.x0 || side[i]) continue;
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
                    // A bar that begins at such a thing: the time that is left of twice the attack and the like, which starts at a dot beside the player's name.
                    // In Empires it starts two dots behind the name's plate (up to 1.16 it stood alone near the middle there)
                    const bool begins = side[j] < 0 ? b.x0 >= c.x0 - 1 && b.x0 <= c.x1 + (empires ? 4 : 0) : b.x1 <= c.x1 + 1 && b.x1 >= c.x0;
                    if (!side[i] && side[j] && begins && b.y1 - b.y0 <= 12 && h * 2 >= std::min(b.y1 - b.y0, c.y1 - c.y0)) side[i] = side[j], again = true;
                }
            }
        }
        return side;
    }

    static bool thin(const Shape &s) { return s.textured && s.texture == kFrames && s.y1 - s.y0 <= 6; }

    // The line below a word belongs to it. When a page opens it is far longer than the word and shrinks: measured with it, the word would stand
    // somewhere else in every picture.
    void underline() {
        const auto here = [&](int i) { return shapes[i].frame == kPicture && wide[i] < 0; };
        for (int k = 0; k < n;) {
            const Shape &first = shapes[k];
            if (!here(k) || !thin(first) || first.x0 > 48 || panel(k)) {
                ++k;
                continue;
            }
            int e = k + 1, word = -1;
            while (e < n && here(e) && thin(shapes[e]) && shapes[e].z == first.z && std::fabs(shapes[e].y0 - first.y0) < 0.5f && std::fabs(shapes[e].x0 - shapes[e - 1].x1) < 1.5f) ++e;
            for (int j = 0; j < n; ++j) {
                const Shape &w = shapes[j];
                if (!here(j) || nothing(w) || thin(w) || frame(w) || w.z != first.z || w.y1 < first.y0 - 6 || w.y1 > first.y0 + 8 || w.y0 > first.y0 - 10 || w.x1 < first.x0 - 4 || w.x0 > first.x0 + 80) continue;
                if (word < 0 || w.x0 < shapes[word].x0) word = j;
            }
            if (shapes[e - 1].x1 - first.x0 < 260) word = -1;    // it has its length: nothing special
            for (; k < e; ++k)
                if (word >= 0) under.push_back({k, word}), below[k] = 1;
        }
    }
    std::vector<char> below;   // a line that has its word
    bool stays = false;        // (set by such a rule: also outside the picture)
    std::vector<char> ruled;   // placed by a rule of its own, the same all the time
    struct Under { int line, word; };
    std::vector<Under> under;

    // A page that opens: its pieces slide and grow, but where they end is known (dw4ce_wide_rests.hpp). Letters, lines and the corners of windows look
    // alike everywhere: they follow what is unmistakable in their thing. Below 0: not known.
    std::uint64_t what = 0;
    std::vector<float> ends;
    bool placed(int i) const {    // one that is moved to the right as a whole, and is nothing but that
        const Place &p = places[i];
        return p.how == Place::move && p.ax == kSmaller && p.ay == 1 && p.split > 1e8f && shapes[i].frame == kPicture && !nothing(shapes[i]);
    }
    void find_ends() {
        ends.assign(static_cast<std::size_t>(n), -1);
        if (battle) return;
        struct Vote { int thing; float to; int count; };
        std::vector<Vote> votes;
        std::vector<int> all(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            if (!placed(i) || !s.textured || s.texture == kFrames || s.texture == kLetters) continue;
            const int thing = top(i);
            ++all[thing], ends[i] = rest_of(what, s);
            if (ends[i] < 0) continue;
            const auto v = std::find_if(votes.begin(), votes.end(), [&](const Vote &o) { return o.thing == thing && std::fabs(o.to - ends[i]) < 4; });
            if (v != votes.end()) ++v->count;
            else votes.push_back({thing, ends[i], 1});
        }
        for (int i = 0; i < n; ++i) {
            if (!placed(i) || ends[i] >= 0) continue;
            const Vote *best = nullptr;
            for (const Vote &v : votes)
                if (v.thing == top(i) && (!best || v.count > best->count)) best = &v;
            if (best && best->count * 2 >= all[best->thing]) ends[i] = best->to;
        }
        // What is beside something known goes with it; so does what still waits outside the picture, in one row with it
        std::vector<int> sure;
        for (int i = 0; i < n; ++i)
            if (ends[i] >= 0) sure.push_back(i);
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            if (ends[i] >= 0 || !placed(i)) continue;
            float least = s.x0 >= kWidth ? 400.0f : 40.0f;
            for (const int j : sure) {
                const Shape &o = shapes[j];
                const float gap = std::max(o.x0 - s.x1, s.x0 - o.x1), both = std::min(s.y1, o.y1) - std::max(s.y0, o.y0);
                if (o.z == s.z && gap < least && both * 2 >= std::min(s.y1 - s.y0, o.y1 - o.y0)) least = std::max(gap, 0.0f), ends[i] = ends[j];
            }
        }
    }

    // A panel or a line and its soft ends: pieces that touch, one height, one texture. Whatever else touches one of them, and wherever one of them waits outside: the ends go with the longest
    void mend() {
        const auto next = [&](int i) {    // is i + 1 the piece to the right of i?
            if (i < 0 || i + 1 >= n) return false;
            const Shape &a = shapes[i], &b = shapes[i + 1];
            return a.prim == 4 && b.prim == 4 && a.textured && b.textured && a.texture == b.texture && a.z == b.z && a.y0 == b.y0 && a.y1 == b.y1 && std::fabs(b.x0 - a.x1) < 0.6f && b.x1 > a.x1;
        };
        for (int i = 0; i < n;) {
            int e = i, body = i;
            for (; next(e); ++e)
                if (shapes[e + 1].x1 - shapes[e + 1].x0 > shapes[body].x1 - shapes[body].x0) body = e + 1;
            if (e > i && whole(body))
                for (int k = i; k <= e; ++k)
                    if (whole(k)) places[k].bx = places[body].bx;
            i = e + 1;
        }
    }
    bool whole(int i) const { return places[i].how == Place::move && places[i].ax == kSmaller && places[i].split > 1e8f && wide[i] < 0; }

    // Empires' windows are made of nine pieces. While they slide or grow, what is in one goes with it, and a window in a window too.
    bool corner(int i, int u, int v) const {
        const Shape &s = shapes[i];
        return s.textured && s.texture == kFrames && s.prim == 6 && std::fabs(s.u0 - static_cast<float>(u)) < 1 && std::fabs(s.v0 - static_cast<float>(v)) < 1;
    }
    bool nine(int i) const {    // does a window begin here?
        if (i + 8 >= n) return false;
        const int u = corner(i, 148, 200) ? 148 : corner(i, 808, 0) ? 808 : 0, v = u == 148 ? 200 : 0, step = u == 148 ? 4 : 20;
        return u && corner(i + 4, u + step, v + step) && corner(i + 8, u + 2 * step, v + 2 * step);
    }

    // Empires asks and tells in a window in the middle, before everything else: it has nothing to do with the page behind it, whatever of that it touches
    std::vector<char> asked;
    // and people talk to each other over a box in the middle, their heads and names standing on it. (Up to 1.16 any piece of a frame at the box's depth was enough: the lines under the
    // names on CHANGE RANK made that page a talk, and OFFICER, DONE and the lieutenants went to the middle while their windows stayed at the sides.)
    bool talk = false;
    // SELECT PROPOSAL: the officers in a column at the left, the cards they hold and what those cost at the right
    bool proposal = false;
    // CHANGE RANK: two lists of the same size side by side, GENERALS and LIEUTENANTS, with the bright frame around the chosen one. They stay side by side in the middle
    Box lists;
    // GOLD and what else stands in a row with it at the top right. As wide as its number, so it had a slightly different place for every sum, and slid there whenever a page came
    Box gold;
    // PERSONNEL: the card of an officer or a thing opens from its middle beside the column of choices. It is one with that column from the start (up to 1.16 it opened in the middle
    // and leapt to the column when it was wide enough to touch it)
    bool column = false, card = false;
    bool in_talk(const Shape &s) const { return talk && s.prim == 6 && s.z >= 0xFFC4 && s.z <= 0xFFC7; }
    void find_questions() {
        asked.assign(static_cast<std::size_t>(n), 0);
        for (int i = 0; i + 8 < n; ++i) {
            const Shape &a = shapes[i];
            talk |= a.prim == 6 && a.textured && ((a.z == 0xFFC5 && corner(i, 148, 200)) || (a.z == 0xFFC4 && a.texture == 0x2300 && a.u1 - a.u0 == 192 && a.v1 - a.v0 == 256));
            if (a.z < 0xFFC1 || !nine(i)) continue;
            Box b;
            for (int k = i; k < i + 9; ++k) b.add(shapes[k]);
            // what the chosen card costs, or the column of officers itself: with REJECT ALL chosen nothing stands at the right. (Up to 1.20 the first alone: the column went 3 to the right there)
            proposal |= a.z == 0xFFC1 && ((b.y0 == 350 && b.y1 == 386 && b.x1 - b.x0 == 404) || (b.x0 == 22 && b.x1 == 202));
            if (a.z == 0xFFC1 && b.y0 == 14 && b.y1 == 50 && b.x0 > 320 && b.x1 < kWidth) gold.x0 = std::min(gold.x0, b.x0), gold.y0 = 14, gold.x1 = std::max(gold.x1, b.x1), gold.y1 = 50;
            if (a.z == 0xFFC2 && corner(i, 148, 200) && nine(i + 9) && shapes[i + 9].z == a.z) {
                Box c;
                for (int k = i + 9; k < i + 18; ++k) c.add(shapes[k]);
                if (c.x0 > b.x1 && std::fabs(b.y0 - c.y0) < 1 && std::fabs(b.y1 - c.y1) < 1 && std::fabs(c.x1 - c.x0 - b.x1 + b.x0) < 1.5f && std::fabs(b.x0 + c.x1 - kWidth) < 96)
                    lists = b, lists.x0 -= 14, lists.y0 -= 14, lists.x1 = c.x1 + 14, lists.y1 += 14;
            }
            column |= a.z == 0xFFC1 && b.x0 == 22 && b.x1 == 150, card |= a.z == 0xFFC1 && std::fabs(b.x0 + b.x1 - 616) < 3 && std::fabs(b.y0 + b.y1 - 448) < 4 && b.x0 >= 157;
            if (a.z < 0xFFE4) continue;
            if (std::fabs(b.x0 + b.x1 - kWidth) > 4) continue;
            for (int k = i; k < n; ++k) {
                const Shape &s = shapes[k];
                const float cx = (s.x0 + s.x1) / 2, cy = (s.y0 + s.y1) / 2;
                if (k < i + 9 || (s.z >= a.z && cx > b.x0 && cx < b.x1 && cy > b.y0 && cy < b.y1 && s.x1 - s.x0 <= b.x1 - b.x0 + 8)) asked[k] = 1;
            }
        }
    }

    void together() {
        for (int i = 0; i + 8 < n; ++i) {
            if (!nine(i) || !placed(i) || !placed(i + 4) || !placed(i + 8)) continue;
            Box b;
            for (int k = i; k < i + 9; ++k) b.add(shapes[k]);
            const float x = places[i + 4].bx;
            for (int k = i; k < n; ++k) {
                const Shape &s = shapes[k];
                const float cx = (s.x0 + s.x1) / 2, cy = (s.y0 + s.y1) / 2;
                if (k >= i + 9 && help_z && s.z == help_z && shapes[i].z != help_z) continue;    // what the buttons do: the window rises behind it
                if (k < i + 9 || (placed(k) && s.z >= shapes[i].z && cx > b.x0 && cx < b.x1 && cy > b.y0 && cy < b.y1 && s.x1 - s.x0 <= b.x1 - b.x0 + 8)) places[k].bx = x;
            }
        }
    }

    std::vector<int> leading;    // placed when everything else has its place
    void group() {
        if (battle || replay()) std::erase_if(rest, [&](int i) { return leads(shapes[i]) && (leading.push_back(i), true); });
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
                const bool goes_on = s.prim == 4 && t.prim == 4 && s.y0 == t.y0 && s.y1 == t.y1 && std::fabs(t.x0 - s.x1) < 0.6f;    // a picture and its soft edge (Legend Mode's stories)
            if (!battle && !goes_on && s.texture == t.texture && !frame(s) && !frame(t) && std::abs(static_cast<int>(s.rgba >> 24) - static_cast<int>(t.rgba >> 24)) > 80) continue;    // a copy of a title that flies away from it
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
        for (const Under &u : under) places[u.line] = squeezed(places[u.word].bx), up[top(u.line)] = top(u.word);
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
            // The window may be one of several above one another: it stays with them, and the frame goes with it
            bool one_of = false;
            for (const int j : rest) {
                const Box &c = box[top(j)];
                const float x = (shapes[j].x0 + shapes[j].x1) / 2, y = (shapes[j].y0 + shapes[j].y1) / 2, wide_b = b.x1 - b.x0;
                if (part(shapes[j]) != 0 || layer[i] != layer[j] || x <= b.x0 || x >= b.x1 || y <= b.y0 || y >= b.y1) continue;
                if (std::min(b.x1, c.x1) - std::max(b.x0, c.x0) < 0.8f * wide_b || c.x1 - c.x0 > 1.4f * wide_b) continue;
                places[i] = places[j], one_of = true;
                break;
            }
            if (one_of) continue;
            for (const int j : rest) {    // its rows hang together with the page's header: they go with the frame
                const float x = (shapes[j].x0 + shapes[j].x1) / 2, y = (shapes[j].y0 + shapes[j].y1) / 2;
                if (part(shapes[j]) == 0 && layer[i] == layer[j] && x > b.x0 && x < b.x1 && y > b.y0 && y < b.y1) places[j] = places[i];
            }
        }
    }

    // The first page of a paused battle in Xtreme Legends, and the one before a battle: PERSONAL, OBJECTIVES ... below one another, each with a line under it, and a glow behind the
    // chosen one. They fly in from the left, and the lines are far longer than the picture then.
    bool pause_menu = false;
    static bool pause_word(const Shape &s) { return s.z == 0xFFFE && s.prim == 6 && s.texture == 0x3BC0 && s.x1 - s.x0 == 128 && s.y1 - s.y0 == 32 && s.x0 <= 40 && s.y0 > 130 && s.y1 < 390; }
    // The signs of its pages wait beyond the right edge until one is chosen, and stay there in 16:9
    static bool sign_waits(const Shape &s) { return s.z == 0xFFFE && s.prim == 4 && s.texture == 0x3BC0 && s.x0 >= kWidth; }
    // Empires, before a battle: the line of a page's title waits beyond the right edge until it comes in, and the shine that runs over the name of the battle goes on behind it, where nothing
    // keeps it to the letters. With BODYGUARD FORCE both are there longer than in the original (its page has no title of that kind, and the battle may be made a second time)
    static bool line_waits(const Shape &s) { return s.x0 >= kWidth && s.textured && s.texture == kFrames && s.prim == 4 && s.z == 0x50; }
    static bool shine(const Shape &s) { return s.x1 > kWidth && s.textured && s.texture == kFrames && s.prim == 6 && s.z == 0xFFFE && std::fabs(s.u0 - 440) < 1 && std::fabs(s.v0 - 136) < 1; }
    static Place up_to_the_edge(const Shape &s) {    // what of it lies beyond the original's picture stays outside ours, or is pushed together up to where that one ends
        if (s.x0 >= kWidth) return squeezed(kFree);
        Place p = squeezed(kMiddle);
        const float a = s.x0 * kSmaller + kMiddle, b = kWidth * kSmaller + kMiddle;
        p.ax = (b - a) / (s.x1 - s.x0), p.bx = a - p.ax * s.x0;
        return p;
    }
    bool in_pause_menu(const Shape &s) const {
        if (!pause_menu || s.z != 0xFFFE || s.y0 < 130 || s.y1 > 390) return false;
        const bool glow = s.prim == 6 && s.texture == kFrames && std::fabs(s.u0 - 328) < 1 && std::fabs(s.v0 - 192) < 1 && s.x0 <= 16;
        const bool who = s.prim == 6 && s.texture == kFrames && s.u0 > 119 && s.u1 < 217 && s.v0 > 191 && s.v1 < 209 && s.x0 <= 180;    // 1P and 2P beside the chosen one
        return pause_word(s) || glow || who || (s.prim == 4 && thin(s));
    }

    // Above it: who fights whom, at the left like the menu, and at the right the mode and the clock. The line with the commanders is as long as their names (Han Xuan/Liu Du/Jin Xuan/Zhao
    // Fan reach to 523 of 640), so where a piece is says less than its height. On the pages themselves the header is still there, faded out, and the page's sign comes in from the left edge
    // over it: taken for one thing the two stood in the middle. The chosen word flies up into the sign.
    bool sign = false;
    static bool at_right(const Shape &s) { return s.x0 >= 392 && (s.y1 <= 76 || s.y0 >= 108); }
    bool in_header(int i) const {
        const Shape &s = shapes[i];
        if (!(pause_menu || sign) || wide[i] >= 0 || s.z != 0xFFFE || s.y0 < 16 || s.x1 > kWidth || message(i)) return false;
        return s.x1 <= 360 ? s.y1 <= (s.x1 <= 256 ? 170 : 108) : at_right(s) ? s.y1 <= 156 : s.y0 >= 76 && s.y1 <= 108;
    }

    // The lists of Xtreme Legends' encyclopedia: names at the left, and on a dark field that runs out of the picture at the right what there is to say about
    // the chosen one. The two nearly touch, and how near depends on what is written, so where one ends and the other begins is read off the field.
    float book = 0;    // things from here on belong to the field; 0: another page
    void find_book() {
        for (int i = 0; i + 2 < n; ++i) {
            const Shape &a = shapes[i], &b = shapes[i + 1], &c = shapes[i + 2];
            const auto field = [&](const Shape &s) { return s.prim == 4 && !s.textured && s.z == 3 && s.y0 == a.y0 && s.y1 == a.y1; };
            if (field(a) && field(b) && field(c) && a.y1 - a.y0 >= 300 && a.x1 == b.x0 && b.x1 == c.x0 && c.x1 > kWidth && c.x1 < kWidth + 40) book = b.x0 - 24;
        }
    }
    bool in_book(const Shape &s) const { return book > 0 && s.z >= 3 && part(s) != 1 && part(s) != 2 && s.x0 < kWidth && s.x1 > 0; }

    // Xtreme Legends' messages: a window of nine pieces, and what is said in it. It comes over a page and has nothing to do with what is under it.
    struct Message { Box box; int first; };
    std::vector<Message> messages;
    void find_messages() {
        const auto piece = [&](int i, float u, float v) {
            const Shape &s = shapes[i];
            return s.prim == 6 && s.texture == kFrames && s.textured && std::fabs(s.u0 - u) < 1 && std::fabs(s.v0 - v) < 1;
        };
        for (int i = 0; i + 8 < n; ++i) {
            if (!piece(i, 616, 96) || !piece(i + 4, 640, 120) || !piece(i + 8, 664, 144)) continue;
            Box b;
            for (int k = i; k < i + 9; ++k) b.add(shapes[k]);
            messages.push_back({b, i});
        }
    }
    const Message *message(int i) const {
        const float x = (shapes[i].x0 + shapes[i].x1) / 2, y = (shapes[i].y0 + shapes[i].y1) / 2;
        for (const Message &m : messages)
            if (i >= m.first && shapes[i].z == shapes[m.first].z && x > m.box.x0 && x < m.box.x1 && y > m.box.y0 && y < m.box.y1) return &m;
        return nullptr;
    }

    // Free Mode's map. A place is chosen on a wheel of names at the left, its stages stand in a box at the right; then they stand in a list at the left, with
    // a picture below them that flies in from the map, and at last a band with the two sides opens from the picture's box to the right edge. Everything touches
    // something else on its way, so each has its place here.
    bool on_land(int i) {
        const Shape &s = shapes[i];
        const Box *const p = panel(i);
        const auto put = [&](Place at) { return places[i] = at, true; };
        if (p && p->x0 > 300) return put(squeezed(moved(320, 620)));
        if (s.z == 3 && frame(s)) return p && p->x0 <= 0 && put({Place::move, kSmaller + (1 - kSmaller) * std::clamp((p->x1 - 310) / (kWidth - 310), 0.0f, 1.0f), 0, 1, 0});
        if (s.z != 4 && s.z != 5) return false;
        if (s.prim == 6 && s.textured && std::fabs(s.u1 - s.u0 - 128) < 1 && std::fabs(s.v1 - s.v0 - 88) < 1) {    // the picture: 192 wide when it has arrived
            const float x = (s.x0 + s.x1) / 2, y = (s.y0 + s.y1) / 2, way = std::clamp((s.x1 - s.x0) / 192, 0.0f, 1.0f);
            Place at = squeezed((1 - way) * (1 - kSmaller) * x);
            at.by = (1 - way) * (y - 224) * (1 / kSmaller - 1);
            return put(at);
        }
        if (s.prim == 6 && s.textured && s.x0 <= 62 && s.x1 > 32 && s.x1 - s.x0 != 32) return put(squeezed(0));    // the names, the list and the glow behind the chosen one
        const bool band = std::any_of(panels.begin(), panels.end(), [&](const Panel &q) { return q.box.x0 <= 0 && q.last < i; });
        return band && s.x0 >= 250 && s.y0 >= 262 && s.y1 <= 402 && put(squeezed(kMiddle));    // the sides, how hard it is and what it is about
    }

    // Pages whose pieces slide in as one: each has its place from the first picture on, also while it waits outside
    bool scroll = false;    // the first page of Xtreme Legends' encyclopedia
    bool film = false;         // its OPENING EDIT
    std::uint32_t help_z = 0;  // Empires: the depth of the line that says what the buttons do. A window on its way up passes behind it
    float mission = 212;       // Xtreme Mode: where the word "Mission" is
    float files = -1;          // LOAD FILE and SAVE FILE of Musou Mode: where the panels of the stories are (0x21B7E0: they slide between 672 and 72), below 0: another page
    static constexpr float kNowhere = -1e6f;
    float values = kNowhere;   // EQUIPMENT: where the words LIFE, MUSOU, ATTACK and DEFENSE are (24 at rest). They, the rank and the officer's face and name are one panel at the left,
                               // from 32 before them to 216 behind. (Up to 1.21 face and name, which are wider than the panel, waited for the other side and leapt back to it.)
    // ITEMS FOUND, behind a battle: the panel of an item, NEW ITEM on its line, and what the game is doing, each with one place that goes along with its way: in the middle at rest, at the
    // edge where it comes in or goes out. (Up to 1.21 the panel came with the place of the right side and went to the middle when it had arrived, and letters that were taken for the
    // same letter beside them stayed behind.) Where each of the three is, kNowhere: another page
    float found = kNowhere, found_new = kNowhere, found_what = kNowhere;
    void find_found() {
        int panels = 0;
        if (empires || battle || overlay != 3) return;
        for (const Shape &s : shapes) {
            if (!s.textured) continue;
            if (s.z == 0x64 && s.prim == 4 && s.texture == kFrames && s.y0 == 168 && s.y1 == 328 && std::fabs(s.u0 - 96) < 1 && std::fabs(s.v0 - 128) < 1 && s.x1 - s.x0 > 400) found = s.x0 - 64, ++panels;
            if (s.z == 0xFFC0 && s.prim == 6 && s.texture == 0x28E0 && std::fabs(s.u0) < 1 && s.y0 == 336 && std::fabs(s.v0 - 64) < 1) found_new = s.x0 - 104;
            if (s.z == 0xFFC0 && s.prim == 6 && s.texture == 0x28E0 && std::fabs(s.u0) < 1 && s.y0 == 368) found_what = s.x0;
        }
        if (panels != 1 || (found_new == kNowhere && found_what == kNowhere)) found = kNowhere;
        if (panels > 1) found_new = found_what = kNowhere;
    }
    // Empires' RESULT: a panel for each officer, three in a row at 22, 222 and 422 and up to two rows, which come in and go together (0x6A5D40). Each row had the place of what stands in it: a row of
    // three in the middle, one panel alone at the left edge. All of them go by the first one now, as if they were three. The page is known by its two words below one another, TROOPS and POINTS
    float officers = kNowhere;    // where the first panel is
    void find_officers() {
        const auto word = [&](const Shape &s, float v) { return s.z == 0x64 && s.prim == 6 && s.textured && s.texture == 0x27E0 && std::fabs(s.u0 - 120) < 1 && std::fabs(s.v0 - v) < 1 && s.x1 - s.x0 == 48; };
        for (int i = 0; i < n && empires && !battle && overlay == 3 && officers == kNowhere; ++i)
            if (word(shapes[i], 120))
                for (int j = i + 1; j < n && officers == kNowhere; ++j)
                    if (word(shapes[j], 140) && shapes[j].x0 == shapes[i].x0 && shapes[j].y0 == shapes[i].y0 + 20) officers = shapes[i].x0 - 10;
    }
    static float on_its_way(float x, float rest, float width) {    // x: where a thing is that rests at `rest`
        return x >= rest ? kMiddle + kMiddle * std::min((x - rest) / (kWidth - rest), 1.0f) : kMiddle * std::max((x + width) / (rest + width), 0.0f);
    }
    static bool value_words(const Shape &s) { return s.z == 0xFFC0 && s.prim == 6 && s.textured && s.texture == kFrames && std::fabs(s.u0 - 896) < 1 && std::fabs(s.v0) < 1 && std::fabs(s.u1 - 952) < 1 && std::fabs(s.v1 - 64) < 1; }
    bool slides(int i) {
        const Shape &s = shapes[i];
        const auto put = [&](float b) { return places[i] = squeezed(b), true; };
        if (officers != kNowhere && wide[i] < 0 && s.z == 0x64 && s.y0 >= 46) return put(on_its_way(officers, 22, 596));    // (the page's title is above)
        if (empires || battle || wide[i] >= 0) return false;
        const auto cut = [&](float u, float v) { return s.prim == 6 && s.textured && s.texture == kFrames && std::fabs(s.u0 - u) < 1 && std::fabs(s.v0 - v) < 1; };
        if (overlay == 4 && s.prim == 6 && s.textured && s.texture == 0x24E0) {    // "Mission" and its number: on their band, which they cross from the right to the left, and later in the corner
            if (s.z == 0x50) return put(kMiddle + kMiddle * std::clamp((mission - 212) / (mission < 212 ? 376 : 428), -1.0f, 1.0f));
            if (s.z == 0x40 && s.y1 <= 70 && s.x0 > 320) return put(kFree);
        }
        if (overlay == 2 && s.z == 1 && s.prim == 4 && s.textured && s.y0 <= 0 && s.y1 >= 448 && ((s.x0 == 128 && s.x1 == 224) || (s.x0 == 224 && s.x1 == 640))) return put(kFree);    // Legend Mode: the officer beside his story
        if (overlay == 4) {    // Xtreme Mode: the panels wait 600 to the right of where they rest. Those that reach over the edge stay at it; the long ones rest in the middle
            const Box *const p = panel(i);
            if (!p || p->y1 > 400 || p->x0 <= 0) return false;
            const float w = p->x1 - p->x0;
            if (w >= 560 && w < kWidth) return put(kMiddle + kMiddle * std::clamp((p->x0 - (kWidth - w) / 2) / 600, 0.0f, 1.0f));
            return p->x1 >= kWidth && put(kFree);
        }
        if (files >= 0 && s.z == 0xA) {    // beside them at the left their scroll bar, which comes in from the other side (-32 to 32): the two rest side by side, in the middle
            const bool bar = s.prim == 6 && s.textured && s.texture == kFrames && s.x0 <= 32 && s.x1 - s.x0 == 16;
            return put(bar ? kMiddle * std::clamp((s.x0 + 32) / 64, 0.0f, 1.0f) : kMiddle + kMiddle * std::clamp((files - 72) / 600, 0.0f, 1.0f));
        }
        if (found != kNowhere && s.z == 0x64 && s.y0 >= 164 && s.y1 <= 332) return put(on_its_way(found, 64, 544));
        if (found_new != kNowhere && s.z == 0xFFC0 && s.y0 >= 336 && s.y1 <= 371) {
            const float b = on_its_way(found_new, 128, 512);
            if (s.prim != 4 || s.x1 - s.x0 < 300) return put(b);
            places[i] = squeezed(b);    // its line goes on to the edge
            return places[i].split = s.x0 + 1, places[i].bx2 = kFree, true;
        }
        if (found_what != kNowhere && s.z == 0xFFC0 && s.y0 >= 368 && s.y1 <= 401) return put(on_its_way(found_what, 312, 208));
        if (values != kNowhere && s.z == 0xFFC0 && s.y0 >= 196 && s.y1 <= 404 && s.x0 >= values - 36 && s.x1 <= values + 220) return put(0);
        if (sign && s.z == 0xFFFE && s.prim == 4 && s.textured && s.texture == kFrames && thin(s) && s.y0 >= 84 && s.y1 <= 200)    // the lines under its words come in far longer: the tip with its line
            for (const Shape &b : shapes)
                if (b.z == s.z && b.prim == 4 && b.texture == kFrames && b.x0 <= 16.6f && b.x1 - b.x0 == 24 && std::fabs(b.y0 - s.y0) < 0.1f && std::fabs(b.u0 - 72) < 1 && std::fabs(b.v0 - 128) < 1) return put(0);
        if (scroll && s.prim == 6 && ((s.z == 5 && (s.y1 - s.y0 == 40 || s.y1 - s.y0 == 8)) || (s.z == 3 && cut(328, 192)))) return put(0);
        if (options && part(s) == 3) return put(moved(s.x0, s.x1));    // the sign beside the rows, also while one page gives way to another
        // OPENING EDIT: a strip of film with the scenes beside a window. The frame around the chosen scene touches the window or not, and moved the strip with it
        if (film && s.z >= 2 && s.z <= 6 && s.x0 >= 20 && s.y0 >= 18 && s.y1 <= 410) return put(kMiddle);
        if (overlay == 7 && s.z == 0xFFC7 && s.x0 >= 320)    // the frame around the letter in ENTER NAME stands on the field of letters
            for (const float u : {0.0f, 8.0f, 16.0f})
                for (const float v : {152.0f, 160.0f, 168.0f})
                    if (cut(u, v)) return put(moved(330, 610));
        return false;
    }

    // The rings of light when the camera looks into the sun. They come at the depth where the displays begin, but they stand in the world: each is round around its
    // place. Taken for displays they dragged along whatever they touched, in Xtreme Legends the caption of a battle's opening from edge to edge, in Empires (up to
    // 1.31.1) the frame around the player's life, which lies at that depth there and is made of other pieces.
    bool glare(int i) {
        const Shape &s = shapes[i];
        if (wide[i] >= 0 || s.z != kDisplays || s.prim != 4 || !s.textured || (empires && (!battle || s.texture == kFrames))) return false;
        places[i] = squeezed((1 - kSmaller) * (s.x0 + s.x1) / 2);
        return true;
    }
    bool loading = false;    // the name of a battle while it is loaded: first the menu shows it, then the battle

    // What needs no neighbours to be placed; true if the shape is done
    bool by_itself(int i, bool main_menu, bool modes, bool road, std::uint32_t ground) {
        const Shape &s = shapes[i];
        if (empires && grid(s)) return places[i] = gridded(), stays = true;    // before a battle. (Up to 1.20 in the middle, with a bare strip at each side)
        // The page SAMURAI WARRIORS of Xtreme Legends has so few rows that the first and DEFAULT do not hang together, and each went its own way: both where the rows of the long pages stand
        if (options && graphics::samurai_page() && s.y0 >= 80 && s.y1 <= 396 && s.y1 - s.y0 <= 60 && (s.x0 < 285 || s.y0 < 300) && s.x1 <= 580) return places[i] = squeezed(4), stays = true;
        // SAMURAI WARRIORS in the list of OPTIONS (dw4ce_empires_menu.cpp, its second picture) reaches into the large word behind the list, which would take the list along to the middle: at the left, like the others
        if (empires && s.prim == 6 && s.texture == 0x3400 && s.x1 - s.x0 == 320) return places[i] = squeezed(moved(12, 380)), stays = true;
        if (empires && overlay == 4 && s.prim == 6 && s.x0 == 12 && s.x1 == 68 && s.y1 - s.y0 == 48 && s.v0 < 2 && s.y0 > 60) return places[i] = squeezed(moved(12, 380)), stays = true;    // and its icon
        if (strips && s.y0 <= 0 && s.y1 >= 448 && s.z <= 1) return places[i] = {Place::move, 0.8f, 64, 0.8f / kSmaller, 224 * (1 - 0.8f / kSmaller)}, true;    // the game draws them from -80 to 720
        if (strips && s.z == 0xA && s.y0 > 270 && s.y1 < 402) return places[i] = squeezed(82), true;     // the name on the chosen one
        if (!empires && s.z <= editor::kFrontDepth && s.z + 4 >= editor::kFrontDepth && editor::on()) return places[i] = squeezed(0), true;    // the officer editor's page, also with a question over it
        if (!empires && editor::question(s.z, s.x0, s.y0, s.x1, s.y1)) return places[i] = squeezed(kMiddle), true;    // its questions, also over the panel of SELECT FILE
        if (in_pause_menu(s)) return places[i] = squeezed(0), true;
        if (s.z == command::kDepth) return places[i] = squeezed(kMiddle), true;    // the order over his name, however long it is
        if (in_header(i)) return places[i] = squeezed(at_right(s) ? kFree : 0), true;
        if (in_book(s)) return places[i] = squeezed(!s.textured || s.texture == 0x2CE0 || (s.x0 + s.x1) / 2 >= book ? kFree : 0), true;
        // the archive's word while it loads, at the lower right, and the dots that come after it one by one: with each of them the word was longer and went a little to the left
        if (empires && s.prim == 6 && s.z == 0xFFCA && s.texture == 0x2A40 && s.y0 == 380 && s.y1 == 404 && s.x0 >= 430) return places[i] = squeezed(kFree), stays = true;
        if (empires && (asked[i] || in_talk(s))) return places[i] = squeezed(kMiddle), stays = true;
        if (proposal && wide[i] < 0 && s.z >= 0xFFC0 && s.z <= 0xFFC4 && s.y1 > 51 && s.y1 <= 402) return places[i] = squeezed(s.x0 + s.x1 < 2 * 219 ? 0 : kFree), stays = true;
        if (gold.x1 >= 600 && wide[i] < 0 && s.prim == 6 && s.z >= 0xFFC1 && s.z <= 0xFFC4 && s.y0 >= 14 && s.y1 <= 50 && s.x0 + s.x1 > 2 * gold.x0 && s.x0 + s.x1 < 2 * gold.x1) return places[i] = squeezed(kFree), stays = true;
        if (lists.x1 > lists.x0 && wide[i] < 0 && s.prim == 6 && s.z >= 0xFFC1 && s.z <= 0xFFC7 && s.x0 + s.x1 > 2 * lists.x0 && s.x0 + s.x1 < 2 * lists.x1 && s.y0 + s.y1 > 2 * lists.y0 && s.y0 + s.y1 < 2 * lists.y1)
            return places[i] = squeezed(kMiddle), stays = true;
        if (column && card && wide[i] < 0 && s.prim == 6 && s.z >= 0xFFC1 && s.z <= 0xFFC4 && s.x0 + s.x1 > 2 * 151 && s.x0 + s.x1 < 2 * 466 && s.y0 + s.y1 > 2 * 120 && s.y0 + s.y1 < 2 * 306)
            return places[i] = squeezed(moved(22, 150)), stays = true;
        if (const Message *const m = message(i)) return places[i] = squeezed(std::fabs(m->box.x0 + m->box.x1 - kWidth) < 48 ? kMiddle : moved(m->box.x0, m->box.x1)), true;
        if (land && wide[i] < 0 && on_land(i)) return true;
        if (slides(i) || glare(i)) return stays = true;
        if (loading && wide[i] < 0 && s.z == 0xFFFE && s.y0 >= 170) return places[i] = squeezed(kFree), stays = true;
        if (main_menu && s.z == 1 && s.x1 - s.x0 >= 700) return places[i] = taller(268), true;    // the blade, also while it comes in
        const float across = s.x1 - s.x0;
        if (!empires && overlay == 2 && (s.z == 4 || s.z == 5) && s.prim == 6 && across >= 60 && across <= 200 && std::fabs(across - (s.y1 - s.y0)) < 2 && s.x0 < 120) return places[i] = squeezed(0), true;    // emblems on their wheel
        if (stages && wide[i] < 0 && s.z == 0x32) {
            if (s.texture == 0x29A0 && s.prim == 6) {    // a picture of the stage flies from its place on the map into the frame, and grows from nothing to 192
                const float x = (s.x0 + s.x1) / 2, y = (s.y0 + s.y1) / 2, way = std::clamp((s.x1 - s.x0 - 8) / 184, 0.0f, 1.0f);
                Place p = squeezed(way * kFree + (1 - way) * (1 - kSmaller) * x);
                p.by = (1 - way) * (y - 224) * (1 / kSmaller - 1);
                return places[i] = p, true;
            }
            if (s.x1 <= 264 && !frame(s)) return places[i] = squeezed(2), true;                    // the stages
            if (s.y0 >= 260) return places[i] = squeezed(kFree), true;                             // what is said about the chosen one
            return places[i] = taller(224), true;                                                  // the places on the map, and the trail from the chosen one
        }
        if (forces && wide[i] < 0 && ((s.z >= 2 && s.z <= 4 && s.prim == 6) || (s.z == 0x32 && s.y0 >= 318 && s.y1 <= 402))) return places[i] = squeezed(kMiddle * 0.4f), true;
        // The glow is at the chosen head's middle, wherever in the row that is (0x6217D0: the head's middle is 32 * place + 48, the glow begins 36 before it): it goes with the heads
        const bool chosen = s.prim == 6 && s.texture == kFrames && std::fabs(s.u0 - 328) < 1 && std::fabs(s.v0 - 192) < 1;
        if (faces && wide[i] < 0 && s.z == 0x32 && s.y0 >= 330 && s.y1 <= 402 && (s.texture == 0x2F00 || chosen || s.x1 < 464)) return places[i] = squeezed(0), true;
        if (modes && s.z == 0xFFC9 && frame(s)) return places[i] = stretched(kWidth / 2), true;    // the lines behind its name and at the bottom, in two pieces
        if (empires && s.texture == kFrames && s.textured && s.y0 == 24 && s.y1 == 32) return places[i] = squeezed(kMiddle), true;    // the line behind a page's name
        if (s.x0 >= kWidth) return places[i] = squeezed(kFree), true;    // waiting beyond an edge
        if (s.x1 <= 0) return places[i] = squeezed(0), true;
        if (s.y1 - s.y0 <= 6 && s.x0 <= 40 && s.x1 >= kWidth - 60) return places[i] = stretched(kWidth / 2), true;   // a line
        if (main_menu && s.z <= 2) return places[i] = wide[i] >= 0 || (s.texture == kFrames && s.x1 > kWidth) ? taller(268) : squeezed(kFree), true;  // about the blade
        if (modes) {    // Empires' first menu: the dark ring, the names that go round and the picture in them have one middle, at 460
            constexpr float round = 460 * (1 - kSmaller);
            if ((s.z == 0xFFC2 && s.texture == 0x26E0) || s.z == 0xFFC4) return places[i] = squeezed(round), true;
            if (s.z <= 0xFFC3) return places[i] = taller(224), true;
            if (s.z == 0xFFC6 || s.z == 0xFFC7) return places[i] = squeezed(0), true;
            if (s.z == 0xFFCA) {    // one line from the chosen word to the picture and around it
                Place p = stretched(290);
                p.bx2 = round;
                return places[i] = p, true;
            }
        }
        if (road && part(s) != 1) return places[i] = wide[i] >= 0 && s.textured ? filled(24, 60) : squeezed(kMiddle), true;    // its title is in the picture
        if (window && wide[i] < 0 && s.z == 1 && s.x0 <= 60 && s.y0 > 50 && s.y1 <= 102) return places[i] = squeezed(2), true;        // the page's name and sign
        if (window && wide[i] < 0 && s.z == 1 && s.y0 > 98 && s.y1 < 410) return places[i] = squeezed(kMiddle), true;
        const bool map = empires && ground == 2 && overlay != 5, archives = empires && overlay == 5;
        if (wide[i] >= 0) {
            const Box &b = boxes[wide[i]];
            if (!s.textured || b.y1 - b.y0 < 300) return places[i] = {}, true;
            if (archives && s.z == 2) return places[i] = filled(24, 0, kFree), true;    // the figures stand at the right edge
            return places[i] = map && s.z == ground ? filled(kMiddle / kSmaller, kMiddle / kSmaller) : taller(224), true;
        }
        if (map && s.z > ground && s.z <= ground + 3) return places[i] = squeezed(kMiddle), true;    // the last one is the frame around the chosen territory
        if (map && s.z == ground + 6 && s.prim == 4) return places[i] = squeezed(kMiddle), true;     // who marches where: also under a card that lies over it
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
        find_officers();
        find_found();
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            main_menu |= !empires && s.z == 1 && s.textured && s.x1 - s.x0 > 1000;
            const bool list = !empires && overlay == 2 && s.prim == 6 && s.textured;
            land |= !empires && overlay == 2 && wide[i] >= 0 && s.textured && s.prim == 4 && s.z == 2;
            scroll |= !empires && overlay == 6 && s.z == 2 && s.prim == 6 && s.textured && s.x0 == 0 && s.x1 == 312 && s.y0 == 65;
            film |= options && s.z == 2 && s.prim == 6 && s.textured && s.x0 == 28 && s.x1 == 92 && s.y0 == 82 && s.y1 == 384;
            loading |= !empires && s.z == 0xFFFE && s.prim == 6 && s.textured && s.x0 == 288 && s.x1 == 608 && std::fabs(s.y0 - 176) <= 1.5f && std::fabs(s.y1 - 204) <= 1.5f;    // (half a line lower at every other refresh)
            stages |= list && s.z == 1 && s.x0 == 32 && s.y0 == 112 && s.y1 == 152;
            if (!empires && s.z == 0xA && frame(s) && s.x1 - s.x0 == 528 && s.y1 - s.y0 == 104) files = std::max(s.x0, 0.0f);
            if (!empires && !battle && value_words(s) && s.x0 <= 24.6f) values = s.x0;
            if (!empires && overlay == 4 && s.z == 0x50 && s.prim == 6 && s.texture == 0x24E0 && s.x1 - s.x0 == 164) mission = s.x0;
            if (empires && !battle && frame(s) && s.x1 == 640 && std::fabs(s.y0 - 408) < 1.5f && std::fabs(s.y1 - s.y0 - 24) < 0.1f) help_z = std::max<std::uint32_t>(help_z, s.z);
            forces |= list && s.z == 4 && s.x1 - s.x0 == 256 && s.y1 - s.y0 == 256;
            faces |= list && s.z == 0x32 && s.texture == 0x2F00 && s.y1 - s.y0 == 40;
            road |= any && !empires && overlay == 3 && s.z == 1 && s.prim == 6 && s.texture == 0x2360 && s.x1 - s.x0 == 16;    // the stages on the road to unification
            modes |= empires && ((s.z == 0xFFC7 && s.prim == 6 && s.texture == 0x24E0 && s.x1 - s.x0 == 248 && s.y1 - s.y0 == 32) || (s.z == 0xFFC4 && s.prim == 4 && s.texture == 0x2300 && s.x1 - s.x0 == 320));    // its words, or the picture beside them. (Up to 1.14 one of the photos behind them: those tumble, and their depth is never the same)
            if (wide[i] >= 0 && s.textured && s.z >= 1 && s.z < 16 && boxes[wide[i]].y1 - boxes[wide[i]].y0 >= 300) ground = std::max(ground, s.z);
        }
        for (const Shape &s : shapes) pause_menu |= !empires && pause_word(s);
        for (const Shape &s : shapes) sign |= !empires && s.z == 0xFFFE && s.prim == 4 && s.textured && s.texture == 0x3BC0 && std::fabs(s.y0 - 24) < 1.5f && std::fabs(s.y1 - s.y0 - 40) < 0.1f;    // (half a line higher at every other refresh of a paused battle)
        for (const Shape &s : shapes) strips |= !empires && s.z == 0 && s.prim == 6 && s.texture == 0x26A0 && s.y0 == 0 && s.y1 == 448 && s.x1 - s.x0 == 48;
        if (land) ground = 2;    // not the chosen place, which grows over the whole picture
        find_panels();
        if (!empires) find_messages(), find_book();
        else find_questions();
        scenario = !empires && ground == 2;
        faces = faces && !forces;
        heads = empires && !battle && std::count_if(shapes.begin(), shapes.end(), head) >= 42;
        if (any) behind = {{}, main_menu, modes, road, ground}, behind.when.now();
        if (empires && overlay == 4) {
            Box b;
            for (int i = 0; i < n; ++i)
                if (shapes[i].z == 1 && outline(shapes[i])) b.add(shapes[i]);
            window = b.x1 > b.x0 + 40 && b.y1 > b.y0 + 20 && std::fabs(b.x0 + b.x1 - kWidth) < 24;
        }
        below.assign(static_cast<std::size_t>(n), 0);
        ruled.assign(static_cast<std::size_t>(n), 0);
        if (!options && !pause_menu && !sign) underline();
        bool title = !any && !still;    // the title in the opening: letters across the middle and nothing else
        for (int i = 0; i < n; ++i) title &= wide[i] >= 0 || nothing(shapes[i]) || (shapes[i].y0 > 190 && shapes[i].y1 < 258);
        for (int i = 0; i < n; ++i)
            if (empires && settings().empires_force && (line_waits(shapes[i]) || shine(shapes[i]))) places[i] = up_to_the_edge(shapes[i]), ruled[i] = 1;
            else if (title && wide[i] < 0) places[i] = squeezed(kMiddle);   // the title in the opening, letter by letter
            else if (shapes[i].frame == kPicture && !nothing(shapes[i]) && !below[i]) {
                stays = false;
                if (!by_itself(i, main_menu, modes, road, ground)) rest.push_back(i);
                else ruled[i] = stays || (shapes[i].x0 < kWidth && shapes[i].x1 > 0) || in_pause_menu(shapes[i]) || sign_waits(shapes[i]);    // (outside the picture it only waits)
            }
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

    // Who is winning: the blue and red bar at the top right. The life of a strong officer, at the top left, reaches as far as this bar and into it:
    // taken for one thing the two stood in the middle.
    std::vector<Box> balances;    // one for each half of the screen when two play
    static bool weighs(const Shape &s) { return s.prim == 6 && s.texture == kFrames && s.z == 0xFFC0 && s.u0 > 63 && s.u1 < 121 && s.v0 > 191 && s.v1 < 209 && s.y1 - s.y0 <= 10; }

    void fight() {
        signs();
        for (const Shape &s : shapes)
            if (weighs(s)) {
                if (balances.empty() || std::fabs(balances.back().y0 - s.y0) > 1) balances.emplace_back();
                balances.back().add(s);
            }
        const bool duelling = !empires && std::any_of(shapes.begin(), shapes.end(), [](const Shape &s) {
            return s.z == 0xFFC0 && s.texture == kFrames && s.x0 == 288 && s.x1 == 352 && std::fabs(s.u0 - 544) < 1 && std::fabs(s.v0 - 200) < 1;    // the clock
        });
        for (int i = 0; i < n; ++i) {
            const Shape &s = shapes[i];
            if (empires && grid(s)) {    // three tiles across, 744 wide in all: from edge to edge, and as much higher
                places[i] = gridded();
                continue;
            }
            if (empires && settings().empires_force && shine(s)) {    // (once everything is loaded the title counts as the battle's picture)
                places[i] = up_to_the_edge(s);
                continue;
            }
            if (s.frame != kPicture || nothing(s) || wide[i] >= 0 || s.y0 >= 224 || glare(i)) continue;
            if (s.z == clash::kDepth && s.texture == kFrames) {    // the bar of a clash, in the middle whatever it touches
                places[i] = squeezed(kMiddle);
                continue;
            }
            if (s.z == command::kDepth) {    // (the pause of Empires comes through here)
                places[i] = squeezed(kMiddle);
                continue;
            }
            if (duelling && s.z == 0xFFC0 && s.y1 <= 60) {
                places[i] = duel(s);
                continue;
            }
            if (s.y1 - s.y0 <= 4 && s.x0 <= 40 && s.x1 >= kWidth - 60 && !(paused && s.z == 0xFFC0)) {    // (there it is the edge of a box)
                places[i] = stretched(kWidth / 2);
                continue;
            }
            if (std::any_of(boxes.begin(), boxes.end(), [&](const Box &b) { const float y = (s.y0 + s.y1) / 2; return b.y1 - b.y0 < 60 && y >= b.y0 - 2 && y <= b.y1 + 2 && s.z > (empires ? 0xFFC3 : 0xFFC2); })) {    // (Empires' clock between two players stands at FFC3)
                places[i] = squeezed(kMiddle);    // a message, on its band
                continue;
            }
            if (empires && s.z == 0xFFC2 && s.prim == 4 && s.texture == kFrames) {    // 100 and more defeated: the number flies into the picture, across everything
                places[i] = squeezed(kMiddle);
                continue;
            }
            if (s.z >= kDisplays || (s.z == 0 && s.prim == 6 && s.textured)) rest.push_back(i);
        }
    }
};

// Where every piece was shown in the picture before. A page that opens, a frame that grows or a word that slides in gives other neighbours and other
// sizes in every picture, and with them another place in 16:9. A piece that is already there never jumps to it: it glides.
struct Shown {
    float x0, y0, x1, y1, u0, v0, u1, v1, bx;
    std::uint32_t z, texture;
    std::uint8_t prim;
};
bool seen(const Shape &s) { return (s.rgba >> 24) > 3; }
bool same(const Shown &a, const Shape &s) {
    return a.z == s.z && a.prim == s.prim && a.texture == (s.textured ? s.texture : 0) && std::fabs(a.u0 - s.u0) < 1 && std::fabs(a.v0 - s.v0) < 1 && std::fabs(a.u1 - s.u1) < 1 && std::fabs(a.v1 - s.v1) < 1;
}
std::vector<Shown> g_before, g_now;
std::vector<Shown> g_dim_before, g_dim_now;    // the pieces that are there but cannot be seen: 2P PRESS START fades in and out where it stands

// Which letters were there before is asked for a whole line, never for one letter: in another text there is nearly always the same letter near by. Until 1.30.3 each letter of a description
// went on from where such a one had been and the others stood where the page comes to rest: whenever another row was chosen the words flew apart and out of their box (the owner's video).
// A line was there when half of it or more was, all moved alike. Result: for each piece which one of `before` it was, or one of these:
constexpr int kLooked = -1, kNewText = -2, kOtherText = -3;    // the piece is no letter; the letter was not there; and where it is another text stood
std::vector<int> lines_before(const std::vector<Shape> &shapes, const std::vector<int> &pieces, const std::vector<Shown> &before) {
    const auto letter = [](const Shape &s) { return s.textured && s.texture == kLetters; };
    std::vector<int> was(pieces.size(), kLooked), text;
    for (int i = 0; i < static_cast<int>(before.size()); ++i)
        if (before[i].texture == kLetters) text.push_back(i);
    struct Way { float dx, dy; std::size_t count; };
    std::vector<Way> ways;
    const auto there = [&](const Shape &a, const Shown &b) { return same(b, a) && std::fabs(b.x0 - a.x0) + std::fabs(b.y0 - a.y0) < 48; };
    for (std::size_t k = 0, end = 0; k < pieces.size(); k = end) {
        end = k + 1;
        if (!letter(shapes[pieces[k]])) continue;
        for (; end < pieces.size(); ++end) {    // one behind the other in one row; a letter and its shadow may take turns
            const Shape &a = shapes[pieces[end - 1]], &b = shapes[pieces[end]];
            if (!letter(b) || b.z != a.z || std::fabs(b.y0 - a.y0) > 2 || b.x0 - a.x1 > 24 || a.x0 - b.x0 > 20) break;
        }
        ways.clear();
        for (std::size_t j = k; j < end; ++j)
            for (const int t : text) {
                const Shape &a = shapes[pieces[j]];
                if (!there(a, before[t])) continue;
                const float dx = before[t].x0 - a.x0, dy = before[t].y0 - a.y0;
                const auto w = std::find_if(ways.begin(), ways.end(), [&](const Way &o) { return std::fabs(o.dx - dx) < 0.6f && std::fabs(o.dy - dy) < 0.6f; });
                if (w != ways.end()) ++w->count;
                else ways.push_back({dx, dy, 1});
            }
        const Way *best = nullptr;
        for (const Way &w : ways)
            if (!best || w.count > best->count || (w.count == best->count && std::fabs(w.dx) + std::fabs(w.dy) < std::fabs(best->dx) + std::fabs(best->dy))) best = &w;
        const bool known = best && best->count * 2 >= end - k;
        const Shape &first = shapes[pieces[k]];
        const bool other = !known && std::any_of(text.begin(), text.end(), [&](int t) { return before[t].z == first.z && std::fabs(before[t].y0 - first.y0) < 1.2f && before[t].x1 > first.x0 && before[t].x0 < shapes[pieces[end - 1]].x1; });
        for (std::size_t j = k; j < end; ++j) {
            const Shape &a = shapes[pieces[j]];
            was[j] = other ? kOtherText : kNewText;
            for (std::size_t t = 0; known && t < text.size() && was[j] < 0; ++t) {
                const Shown &b = before[text[t]];
                if (there(a, b) && std::fabs(b.x0 - a.x0 - best->dx) < 0.6f && std::fabs(b.y0 - a.y0 - best->dy) < 0.6f) was[j] = text[t];
            }
        }
    }
    return was;
}

float glided(float from, float to) {
    const float way = to - from, step = std::clamp(way * 0.3f, -8.0f, 8.0f);
    return std::fabs(way) < 0.8f ? to : from + (std::fabs(step) < 0.8f ? std::copysign(0.8f, way) : step);
}

// While a page moves its pieces stay where they are shown (each keeps its distance from where the game has it), and new ones stand where they will end, if
// that is known. When it is still everything goes to its place.
void glide(Screen &s) {
    static std::uint64_t picture = 0;
    static const bool off = std::getenv("DW4_NO_GLIDE") != nullptr;    // for tests
    if (off) return;
    if (g_picture != picture) {
        g_before.swap(g_now), g_now.clear(), g_dim_before.swap(g_dim_now), g_dim_now.clear();
        if (g_picture - picture > 3) g_before.clear(), g_dim_before.clear();
        picture = g_picture;
    }
    // Xtreme Legends' options: what stands at the top right names the page (L1/R1), the four names of GRAPHICS have nothing there. When that changes another page is there at once, and what
    // happens to look like something of the one before does not glide from there: the names stand at the left, the pages in the middle.
    bool cut = false;
    if (s.options && s.n > 20) {
        static float before = 0;
        float says = 0;
        for (const Shape &a : s.shapes)
            if (a.textured && a.texture == kLetters && a.x0 > 400 && std::fabs(a.y0 - 36) < 4) says += (a.u0 + 3 * a.v0 + 1) * (a.x0 - 399);
        if (std::fabs(says - before) > 0.5f) g_before.clear(), g_dim_before.clear(), cut = true;
        before = says;
    }
    if (s.battle && !s.paused) return;    // the displays of a battle have their places from the first moment on
    s.find_ends();
    constexpr float kNew = 1e9f;
    std::vector<float> from(static_cast<std::size_t>(s.n), kNew);
    std::vector<char> sure(static_cast<std::size_t>(s.n)), calm(static_cast<std::size_t>(s.n)), fresh(static_cast<std::size_t>(s.n));    // calm: it stands still, whatever the others do; fresh: a letter of a new text
    std::vector<int> pieces;
    std::size_t still = 0;
    // A battle's picture lies half a line higher at every other refresh, for the TV: a line of the pages of a paused one, whose heights are doubled
    const float stands = s.paused && !s.battle ? 1.2f : 0.6f;
    for (int i = 0; i < s.n; ++i) {
        const Shape &a = s.shapes[i];
        if (!s.placed(i) || (s.battle && a.z && a.z < kDisplays)) continue;
        if (!seen(a)) {
            g_dim_now.push_back({a.x0, a.y0, a.x1, a.y1, a.u0, a.v0, a.u1, a.v1, 0, a.z, a.textured ? a.texture : 0, a.prim});
            continue;
        }
        pieces.push_back(i);
    }
    const std::vector<int> lines = lines_before(s.shapes, pieces, g_before);
    for (std::size_t k = 0; k < pieces.size(); ++k) {
        const int i = pieces[k];
        const Shape &a = s.shapes[i];
        const bool letter = a.textured && a.texture == kLetters;
        float least = letter ? 48.0f : 72.0f;
        const Shown *last = lines[k] >= 0 ? &g_before[static_cast<std::size_t>(lines[k])] : nullptr;
        if (last) least = std::fabs(last->x0 - a.x0) + std::fabs(last->y0 - a.y0);
        for (const Shown &b : g_before) {
            if (lines[k] != kLooked) break;
            const float dx = std::fabs(b.x0 - a.x0), dy = std::fabs(b.y0 - a.y0);
            if (dx + dy >= least || dy > (letter ? 6 : 48) || !same(b, a)) continue;
            least = dx + dy, last = &b;
        }
        if (!last) {    // one that fades in where it stood unseen has not moved
            const bool faded = std::any_of(g_dim_before.begin(), g_dim_before.end(), [&](const Shown &b) { return same(b, a) && std::fabs(b.x0 - a.x0) + std::fabs(b.y0 - a.y0) < stands && std::fabs(b.x1 - a.x1) < 0.6f; });
            still += faded;
            if (!faded && lines[k] != kLooked) fresh[i] = lines[k] == kOtherText ? 2 : 1;
            continue;
        }
        from[i] = last->bx, sure[i] = least <= (letter ? 24 : 24 + 24 * (std::fabs(last->x1 - last->x0 - (a.x1 - a.x0)) < 0.6f && std::fabs(last->y1 - last->y0 - (a.y1 - a.y0)) < 0.6f));
        calm[i] = least < stands && std::fabs(last->x1 - a.x1) < 0.6f && std::fabs(last->y1 - a.y1) < stands;
        still += calm[i];
    }
    // Another text on a panel that stands still, or where there was one before, is no movement
    std::vector<char> stands_still(static_cast<std::size_t>(s.n));
    for (const int i : pieces)
        if (calm[i] && !(s.shapes[i].textured && s.shapes[i].texture == kLetters)) stands_still[s.top(i)] = 1;
    const auto written = [&](const std::vector<int> &all) { return static_cast<std::size_t>(std::count_if(all.begin(), all.end(), [&](int i) { return fresh[i] == 2 || (fresh[i] && stands_still[s.top(i)]); })); };
    const bool rest = s.battle || cut || still * 10 >= (pieces.size() - written(pieces)) * 9;
    // What belongs together goes together
    const auto one = [&](int a, int b) {
        return s.top(a) == s.top(b) || (s.shapes[a].z == s.shapes[b].z && std::fabs(s.places[a].bx - s.places[b].bx) < 0.1f && std::fabs(s.ends[a] - s.ends[b]) < 0.1f);
    };
    std::vector<char> done(static_cast<std::size_t>(s.n));
    std::vector<int> thing;
    for (std::size_t k = 0; k < pieces.size(); ++k) {
        if (done[pieces[k]]) continue;
        thing.clear();
        for (std::size_t j = k; j < pieces.size(); ++j)
            if (!done[pieces[j]] && (j == k || one(pieces[k], pieces[j]))) thing.push_back(pieces[j]), done[pieces[j]] = 1;
        const std::size_t known = static_cast<std::size_t>(std::count_if(thing.begin(), thing.end(), [&](int i) { return from[i] != kNew; }));
        // Where the thing was: what most of it says. Window corners all look alike, so a few pieces may have found another window's. Where a good part
        // says something else, two things have come together: then each piece goes on from its own place.
        const auto votes = [&](float bx) { return std::count_if(thing.begin(), thing.end(), [&](int i) { return from[i] != kNew && std::fabs(from[i] - bx) < 2; }); };
        float most = kNew;
        std::ptrdiff_t best = 0;
        for (const int i : thing) {
            if (from[i] == kNew || (most != kNew && std::fabs(from[i] - most) < 2)) continue;
            if (const std::ptrdiff_t v = votes(from[i]); v > best) best = v, most = from[i];
        }
        const bool old = known && known * 2 >= thing.size() - written(thing);    // else it has just appeared. Another text goes along with the panel it is written on
        for (const int i : thing) {
            if (!s.ruled.empty() && s.ruled[i]) continue;
            const bool own = from[i] != kNew && (old ? sure[i] || votes(from[i]) * 4 >= static_cast<std::ptrdiff_t>(known) : sure[i] && (known * 4 >= thing.size() || s.shapes[i].texture != kLetters));
            const float was = own ? from[i] : old ? most : kNew;
            const bool home = calm[i] && own && std::fabs(s.places[i].bx - was) < 0.5f;    // where it belongs: something that comes to lie on it is no reason to go
            const float to = rest || home ? s.places[i].bx : s.ends[i] >= 0 ? s.ends[i] : was != kNew ? was : s.places[i].bx;
            s.places[i].bx = was != kNew ? glided(was, to) : to;
        }
    }
    if (!rest && s.empires) s.together();
    s.mend();
    for (const int i : pieces) {
        const Shape &a = s.shapes[i];
        g_now.push_back({a.x0, a.y0, a.x1, a.y1, a.u0, a.v0, a.u1, a.v1, s.places[i].bx, a.z, a.textured ? a.texture : 0, a.prim});
    }
}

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

// The names of who made the game, behind the ends of both: a scene is drawn into a picture of its own (0x1A40 and 0x2BC0 in turn) and laid on the screen in 70 pieces, over all of it or small at the left.
// And the screen has two buffers there, 0 and 0x8C0 in turn, as nowhere else. So every second picture was left as it is (a player's report, 2027-01-01). The scene has a wide view already
// (camera::ending_view) and stays; the names beside it stand in the middle of what it leaves free, as in 4:3; the long list is written into the scene itself and would be stretched with it.
bool staff_roll(const std::vector<Shape> &shapes, std::vector<Place> &places) {
    static Seen seen;
    const auto screen = [](const Shape &s) { return s.frame == 0 || s.frame == kPicture; };
    const auto scene = [](std::uint32_t at) { return at == 0x1A40 || at == 0x2BC0; };
    if (shapes.size() >= 70 && screen(shapes[0]) && scene(shapes[0].texture)) {
        bool all = true;
        for (std::uint32_t i = 0; i < 70 && all; ++i) all = shapes[i].prim == 6 && shapes[i].textured && shapes[i].z == shapes[0].z && shapes[i].texture == shapes[0].texture + i * 0x20;
        if (all) return seen.now(), ++g_picture, true;
    }
    if (!seen.within(1)) return false;
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const Shape &s = shapes[i];
        if (s.prim != 6 || !s.textured) continue;
        if (screen(s) && s.texture == 0x2300 && s.x1 - s.x0 == 256) places[i].how = Place::move, places[i].ax = kSmaller, places[i].bx = (s.x0 + s.x1) / 2 * (1 - kSmaller);
        else if (scene(s.frame) && s.texture == 0x3840 && s.x0 == 0 && s.x1 == kWidth) places[i].how = Place::move, places[i].ax = kSmaller, places[i].bx = kMiddle;
    }
    return true;
}

void decide(const std::vector<Shape> &given, std::vector<Place> &places, std::uint64_t what) {
    static std::FILE *const kept = std::getenv("DW4_KEEP_SHAPES") ? std::fopen(std::getenv("DW4_KEEP_SHAPES"), "wb") : nullptr;    // for runs/wide_test.cpp, which places them again
    if (kept) {
        const std::uint64_t head[] = {frame_count(), what, given.size(), sizeof(Shape)};
        std::fwrite(head, sizeof head, 1, kept), std::fwrite(given.data(), sizeof(Shape), given.size(), kept);
    }
    if (what & kTimeline) {  // DW2 MODE's page is drawn for 16:9 already; only the line of buttons at the foot is the game's, and stands at the right
        for (std::size_t i = 0; i < given.size(); ++i)
            if (given[i].y0 >= 405 && given[i].frame == kPicture) places[i].how = Place::move, places[i].ax = kSmaller, places[i].bx = kFree;
        if (std::any_of(given.begin(), given.end(), [](const Shape &s) { return s.frame == 0; })) ++g_picture;
        return;
    }
    if (!(what & kBattle) && staff_roll(given, places)) return;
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
    s.what = pages ? what | kBattle : what;
    s.find_wide();
    if (s.battle) s.fight();
    else s.menu();
    s.group();
    glide(s);
    for (const int i : s.leading) s.lead(i);
    if (pages)
        for (Place &p : places) p.by /= 2;
    static const bool map_said = std::getenv("DW4_TRACE_MAP") != nullptr;  // where the small map of a battle stands, each time that changes, and all that hangs together with it
    if (map_said && s.battle && !paused)
        for (int i = 0; i < s.n; ++i) {
            static float was[2] = {-1, -1};
            const int half = shapes[i].y0 > 112;
            if (!Screen::arrow(shapes[i]) || shapes[i].frame != kPicture || std::fabs(places[i].bx - was[half]) < 0.3f) continue;
            was[half] = places[i].bx;
            Box b;
            for (int j = 0; j < s.n; ++j)
                if (!s.up.empty() && s.top(j) == s.top(i)) b.add(shapes[j]);
            std::fprintf(stderr, "[map] frame %llu: the player at %.0f %.0f is moved by %.1f; it holds %.0f,%.0f-%.0f,%.0f:", static_cast<unsigned long long>(frame_count()), shapes[i].x0, shapes[i].y0, was[half], b.x0, b.y0, b.x1, b.y1);
            for (int j = 0; j < s.n; ++j)
                if (s.top(j) == s.top(i) && (shapes[j].x0 < b.x0 + 1 || shapes[j].x1 > b.x1 - 1)) std::fprintf(stderr, " %.0f,%.0f-%.0f,%.0f z%X T%X", shapes[j].x0, shapes[j].y0, shapes[j].x1, shapes[j].y1, shapes[j].z, shapes[j].texture);
            std::fputc('\n', stderr);
        }
    if (std::any_of(given.begin(), given.end(), [](const Shape &s) { return s.frame == 0; })) ++g_picture;
    if (!said_frame()) return;
    std::fprintf(stderr, "[wide] frame %llu, screen %llX: %d shapes\n", static_cast<unsigned long long>(frame_count()), static_cast<unsigned long long>(what), s.n);
    for (int i = 0; i < s.n; ++i) {
        const Shape &a = shapes[i];
        const Place &p = places[i];
        if (!nothing(a) && a.frame == kPicture)
            std::fprintf(stderr, "[wide] %4d %6.2f,%6.2f-%6.2f,%6.2f z%-4X p%d T%-4X %08X %s x%.2f+%.3f y%.2f uv %.0f,%.0f-%.0f,%.0f\n", i, a.x0, a.y0, a.x1, a.y1, a.z, a.prim,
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
    if (!empires && dw2::page_open()) screen |= kTimeline;
    static std::uint64_t said = ~0ull;
    if (screen != said) ui::set_screen(said = screen);
}

}  // namespace dw4ce::layout
