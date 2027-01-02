// GATE WALLS, for both games: the gates at the edge of a map, from which reinforcements come as long as their gate captain stands.
//
// Across each of them lies a line (part 9 of a map's file, in squares of 10,000) that a player does not get over; a horse he rides neither. Nobody else is asked about these lines, except who
// has been beaten: a2 of the routine that holds a step back (XL 0x134500, 0x134C00) says whether they count. They only hold in one direction, outwards. With the setting on they are as in
// the original. In DW2 MODE they always are: its maps have no such gates, what stands in this list there are its walls and the edge of its land.

#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_dw2.hpp"
#include "dw4ce_gates.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace dw4ce::gates {

using namespace ps2;

namespace {

std::uint32_t lists_of_lines() { return ld32(running() == Game::Empires ? 0x3C85F4 : 0x362C14); }  // one list for each of 16 x 16 squares, x first in steps of 16 words
constexpr float kEnd = 9999.0f;

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void set(Reg128 &r, std::uint32_t v) { r.sd[0] = static_cast<std::int32_t>(v); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }

struct Line { float ax, az, bx, bz; };  // who goes over it from its left side (seen from a to b) is held

float ground(const Cpu &c, float x, float z) {
    Guest g(c);
    stf(g.scratch, x), stf(g.scratch + 4, -9000.0f), stf(g.scratch + 8, z), stf(g.scratch + 12, 1.0f);  // from high up; y grows downwards
    g.arg(0, g.scratch);
    g.call(here().ground_at);
    return g.result();
}

std::vector<Line> lines() {
    std::vector<Line> all;
    const std::uint32_t lists = lists_of_lines();
    for (std::uint32_t k = 0; lists && k < 256; ++k)
        for (std::uint32_t at = ld32(lists + k * 4); at && ldf(at + 12) != kEnd; at += 32) {
            if (!(ldf(at + 4) < 0)) continue;
            const Line l{ldf(at), ldf(at + 8), ldf(at + 16), ldf(at + 24)};
            if (std::none_of(all.begin(), all.end(), [&](const Line &o) { return o.ax == l.ax && o.az == l.az && o.bx == l.bx && o.bz == l.bz; })) all.push_back(l);
        }
    return all;
}

// For tests (DW4_GATE_LOOK=<picture>): the ground behind every one of these lines
void look(const Cpu &c) {
    static const char *spec = std::getenv("DW4_GATE_LOOK");
    static bool told = false;
    if (!spec || told || frame_count() < std::strtoull(spec, nullptr, 10)) return;
    told = true;
    for (const Line &l : lines()) {
        const float dx = l.bx - l.ax, dz = l.bz - l.az, long_ = std::hypot(dx, dz), nx = -dz / long_, nz = dx / long_;  // the side they come from
        std::fprintf(stderr, "[gate] %.0f %.0f to %.0f %.0f", static_cast<double>(l.ax), static_cast<double>(l.az), static_cast<double>(l.bx), static_cast<double>(l.bz));
        for (const float far : {1000.0f, 250.0f, -250.0f, -500.0f, -1000.0f, -1500.0f, -2000.0f, -2500.0f, -3000.0f, -4000.0f, -5000.0f, -6000.0f}) {
            std::fprintf(stderr, " | %.0f:", static_cast<double>(-far));
            for (const float part : {0.1f, 0.5f, 0.9f}) std::fprintf(stderr, " %.0f", static_cast<double>(ground(c, l.ax + dx * part + nx * far, l.az + dz * part + nz * far)));
        }
        std::fputc('\n', stderr);
    }
}

// For tests (DW4_GATE_TRY=<picture>): from then on the first player is walked through every one of these gates, straight and to both sides, 200 steps of 30 each, and it is told where he ended.
// Only the step is ours (`to`), everything that can stop him is the game's (and the guard below)
int g_guarded = 0;
void try_gates(const Cpu &c, std::uint32_t man, std::uint32_t from, std::uint32_t to) {
    static const char *spec = std::getenv("DW4_GATE_TRY");
    static std::vector<Line> all;
    static std::size_t gate = 0;
    static int way = 0, step = -1;
    static float deepest = 0, last_x = 0, last_z = 0, far = 0;
    if (!spec) return;
    static const std::size_t who = std::getenv("DW4_GATE_WHO") ? std::strtoull(std::getenv("DW4_GATE_WHO"), nullptr, 10) : 0;  // 1: the second player
    static std::vector<std::uint32_t> held;  // whom the game holds with these lines, by their place in the list of people
    if (std::find(held.begin(), held.end(), man) == held.end()) held.push_back(man), std::fprintf(stderr, "[gate] these lines hold somebody new: %08X, the first is %08X\n", man, character(0));
    if (frame_count() < std::strtoull(spec, nullptr, 10)) return;
    if (who ? held.size() <= who || man != held[who] : man != (ld8_wide(character(0) + 0x1AF) == kNobody ? character(0) : character(ld8_wide(character(0) + 0x1AF)))) return;  // on a horse it is the horse that steps
    if (static const char *given = std::getenv("DW4_GATE_LINES"); all.empty() && given) {  // other places, ax:az:bx:bz with a comma between: may he leave the land there?
        Line l{};
        for (const char *at = given; at && std::sscanf(at, "%f:%f:%f:%f", &l.ax, &l.az, &l.bx, &l.bz) == 4; at = std::strchr(at, ',') ? std::strchr(at, ',') + 1 : nullptr) all.push_back(l);
    }
    if (all.empty()) {
        for (const Line &l : lines()) {  // most gates have two: a long one against who comes from the battle, a shorter one against who comes from behind it. The long one counts
            const auto between = [](float v, float a, float b) { return v > std::min(a, b) - 50 && v < std::max(a, b) + 50; };
            auto o = std::find_if(all.begin(), all.end(), [&](const Line &k) {
                const Line &big = std::hypot(k.bx - k.ax, k.bz - k.az) > std::hypot(l.bx - l.ax, l.bz - l.az) ? k : l, &small = &big == &k ? l : k;
                return between((small.ax + small.bx) / 2, big.ax, big.bx) && between((small.az + small.bz) / 2, big.az, big.bz);
            });
            if (o == all.end()) all.push_back(l);
            else if (std::hypot(l.bx - l.ax, l.bz - l.az) > std::hypot(o->bx - o->ax, o->bz - o->az)) *o = l;
        }
        if (all.empty()) return;
    }
    static const char *only = std::getenv("DW4_GATE_ONLY");  // one of them, with every fifth step told
    if (static bool begun = false; only && !begun) begun = true, gate = std::strtoull(only, nullptr, 10);
    if (gate >= all.size() || (only && gate > std::strtoull(only, nullptr, 10))) return;
    if (only && step >= 0 && step % 5 == 0) std::fprintf(stderr, "[step] %llu way %d step %d: was %.0f %.0f, is %.0f %.0f, move %u\n", static_cast<unsigned long long>(frame_count()), way, step, static_cast<double>(ldf(from)), static_cast<double>(ldf(from + 8)), static_cast<double>(ldf(to)), static_cast<double>(ldf(to + 8)), ld16(man + 0x40));
    const Line &l = all[gate];
    const float dx = l.bx - l.ax, dz = l.bz - l.az, long_ = std::hypot(dx, dz), nx = dz / long_, nz = -dx / long_;  // outwards
    if (step < 0 || step >= 200) {
        if (step >= 200) {
            std::fprintf(stderr, man == character(0) ? "[try] gate %zu %.0f %.0f way %d: ends at %.0f %.0f, %.0f behind it, height %.0f (ground %.0f), lowest %.0f, held by us %d times\n" : "[try] on a horse, gate %zu %.0f %.0f way %d: ends at %.0f %.0f, %.0f behind it, height %.0f (ground %.0f), lowest %.0f, held by us %d times\n", gate, static_cast<double>((l.ax + l.bx) / 2), static_cast<double>((l.az + l.bz) / 2), way,
                         static_cast<double>(ldf(from)), static_cast<double>(ldf(from + 8)), static_cast<double>(far), static_cast<double>(ldf(from + 4)), static_cast<double>(ground(c, ldf(from), ldf(from + 8))), static_cast<double>(deepest), g_guarded);
            if (++way == 3) way = 0, ++gate;
            if (gate >= all.size()) return static_cast<void>(std::fprintf(stderr, "[try] all through: %zu gates\n", all.size()));
        }
        const Line &n = all[gate];
        const float ex = n.bx - n.ax, ez = n.bz - n.az, e = std::hypot(ex, ez), x = (n.ax + n.bx) / 2 - ez / e * 300, z = (n.az + n.bz) / 2 + ex / e * 300, y = ground(c, x, z);
        for (const std::uint32_t at : {man, man + 0x10, man + 0x90, from, to}) stf(at, x), stf(at + 4, y), stf(at + 8, z);
        step = 0, deepest = -1e9f, far = -300, g_guarded = 0, last_x = x, last_z = z;
        return;
    }
    ++step;
    const float turn = (way == 0 ? 0.0f : way == 1 ? 0.6f : -0.6f), sx = nx * std::cos(turn) - nz * std::sin(turn), sz = nx * std::sin(turn) + nz * std::cos(turn);
    stf(to, ldf(from) + sx * 30), stf(to + 8, ldf(from + 8) + sz * 30);
    stf(man, ldf(to)), stf(man + 8, ldf(to + 8)), stf(man + 0x90, ldf(to)), stf(man + 0x98, ldf(to + 8));
    static int stuck = 0;
    stuck = std::hypot(ldf(from) - last_x, ldf(from + 8) - last_z) < 3 ? stuck + 1 : 0, last_x = ldf(from), last_z = ldf(from + 8);
    if (stuck > 15) stuck = 0, step = 200;
    far = (ldf(from) - l.ax) * nx + (ldf(from + 8) - l.az) * nz, deepest = std::max(deepest, ldf(from + 4));
}

}  // namespace

// XL 0x1D9A30, Empires 0x1D7C0C: a0 where the player (s3: or the one on this horse) was, a1 where the step takes him, a2 1: these lines count
std::uint32_t steps(Cpu &c) {
    if (!c.r[19].w[0]) return 0;  // a horse that somebody else rides
    look(c);
    try_gates(c, c.r[20].w[0], c.r[4].w[0], c.r[5].w[0]);
    static const char *test = std::getenv("DW4_GATE_WALLS");
    if (dw2::playing() >= 0 || (test ? *test != '0' : settings().gate_walls)) return 0;
    set(c.r[6], 0);
    // Behind a gate lie some steps of even ground and then hills. Nobody was meant to walk there, so where the land ends he is held by us
    const std::uint32_t from = c.r[4].w[0], to = c.r[5].w[0];
    if (ground(c, ldf(to), ldf(to + 8)) == 0 && ground(c, ldf(from), ldf(from + 8)) != 0) ++g_guarded, st32(to, ld32(from)), st32(to + 8, ld32(from + 8));
    return 0;
}

}  // namespace dw4ce::gates
