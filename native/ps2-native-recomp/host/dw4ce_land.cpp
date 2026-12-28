// Dynasty Warriors 4 Complete Edition: which parts of the land are in view, worked out faster (see dw4ce.cpp for how hooks work).
//
// For every picture the game takes each corner of the ground's grid (500 apart) and the eight corners of each house, wall and tree through two matrices, the
// one that decides what is drawn and the one of the picture, and notes for each whether it lies left, right, below, above, in front or behind. With VIEW
// DISTANCE at its largest that was an eighth of the game's own thread: the console cuts numbers off instead of rounding them, and that takes many steps here.
//
// Here the same sums are made with the computer's own arithmetic. That differs from the console's only in the last places. What lies further from the border
// than such a difference could reach (kDoubt, far larger than it can get) is on the same side with both. Whatever lies closer is left to the game's own code.
// So the notes are the same to the last bit, and all that follows from them.
//
// Tests: DW4_LAND=0 off, DW4_LAND=2 works every one out both ways and says how many differ (it has to be 0) and how many were left to the game.

#include "dw4ce.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/vu.hpp"

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dw4ce::land {

using namespace ps2;

namespace {

using F4 = float __attribute__((vector_size(16)));
using I4 = std::int32_t __attribute__((vector_size(16)));

const int g_how = [] {
    const char *e = std::getenv("DW4_LAND");
    return e ? std::atoi(e) : 1;
}();
std::uint64_t g_fast = 0, g_close = 0, g_wrong = 0;

constexpr float kDoubt = 1.0f / (1 << 20);  // of the sum of all sizes: seven steps, each at most 2^-23 of that off

F4 size(F4 v) { return (F4)((I4)v & 0x7FFFFFFF); }
F4 all(float f) { return F4{f, f, f, f}; }
float number(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
F4 vf(const Vu0Regs &v, unsigned n) {
    F4 f;
    std::memcpy(&f, &v.vf[n], sizeof f);
    return f;
}
unsigned tops(I4 m) { return static_cast<unsigned>(__builtin_ia32_movmskps((F4)m)); }

struct Matrix {
    F4 a, b, c, d;
};
Matrix matrix(const Vu0Regs &v, unsigned first) { return {vf(v, first), vf(v, first + 1), vf(v, first + 2), vf(v, first + 3)}; }

// VCLIP's six bits for one corner, or -1: too close to a border to say
inline int side(const Matrix &m, float x, float y, float z, float w) {
    const F4 p = m.a * all(x), q = m.b * all(y), r = m.c * all(z), s = m.d * all(w);
    const F4 at = p + q + r + s, sizes = size(p) + size(q) + size(r) + size(s);
    const F4 edge = all(at[3] < 0 ? -at[3] : at[3]);
    const F4 doubt = (sizes + all(sizes[3])) * kDoubt + 1e-30f;
    const F4 over = at - edge, under = at + edge;
    // (written so that something that is no number counts as close)
    if ((tops((size(over) > doubt) & (size(under) > doubt) & (sizes < 1e30f)) & 7u) != 7u || !(sizes[3] < 1e30f)) return -1;
    static constexpr std::uint8_t kEven[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    return kEven[tops(over > 0.0f) & 7u] | kEven[tops(under < 0.0f) & 7u] << 1;
}

// As the game's own code does it
int exact(const Vu0Regs &now, unsigned first, const Reg128 &p, std::uint32_t w) {
    static Vu0Regs v;
    v = now;
    vu::mulabc4<0>(v, 15u, first, p.w[0]);
    vu::maddabc4<0>(v, 15u, first + 1, p.w[1]);
    vu::maddabc4<0>(v, 15u, first + 2, p.w[2]);
    vu::maddbc4<0>(v, 15u, 12u, first + 3, w);
    vu::clip(v, 12u, 12u);
    return static_cast<int>(v.clip & 63u);
}

void tell() {
    static std::uint64_t next = 0;
    if (g_how != 2 || frame_count() < next) return;
    next = frame_count() + 60;
    std::fprintf(stderr, "[land] frame %llu: %llu corners, %llu left to the game, %llu wrong\n", static_cast<unsigned long long>(frame_count()), static_cast<unsigned long long>(g_fast), static_cast<unsigned long long>(g_close),
                 static_cast<unsigned long long>(g_wrong));
    g_fast = g_close = 0;
}

// The eight corners in vf9 to vf16
std::uint32_t box(Cpu &c, unsigned first, bool empires) {
    if (!g_how) return 0;
    const Matrix m = matrix(c.vu0, first);
    std::uint64_t notes = 0;
    for (unsigned i = 9; i < 17; ++i) {
        const F4 p = vf(c.vu0, i);
        const int s = side(m, p[0], p[1], p[2], 1.0f);
        if (s < 0) {
            ++g_close;
            return 0;
        }
        if (g_how == 2) g_wrong += s != exact(c.vu0, first, c.vu0.vf[i], c.vu0.vf[0].w[3]);
        notes = notes << 6 | static_cast<unsigned>(s);
    }
    g_fast += 8;
    c.vu0.clip = static_cast<std::uint32_t>(notes) & 0xFFFFFFu;
    c.r[2].d[0] = notes;
    c.r[3].d[0] = notes & 0xFFFFFFu;
    if (empires) c.r[4].d[0] = notes & 0xFFFFFFu, c.r[3].d[0] = notes & ~std::uint64_t{0xFFFFFFu};  // its own order of the last steps
    c.budget -= 54;
    return c.r[31].w[0];
}

// Which registers the two programs keep it in, and what their clock counts for a corner not looked at, one of ground, one beside it
struct Program {
    int last, alone, cost_not, cost_ground, cost_edge;
};
constexpr Program kXl = {9, 8, 36, 59, 61}, kEmpires = {8, 9, 37, 58, 60};

// One row of the ground's corners, from here on: t2 the corner's number, t1 (Empires t0) + 1 the last, t4 and t3 the cells before and behind it (24 bytes:
// +0 height, +12 bit 0: is there), a2 where its notes go (16 bytes), a3 its place, t0 (Empires t1) whether the corner before stood alone. The last two are
// left to the game, so that all registers are as it leaves them.
std::uint32_t row(Cpu &c, const Program &program) {
    if (!g_how) return 0;
    tell();
    const std::int32_t last = c.r[program.last].sw[0], first = c.r[10].sw[0];
    if (first >= last) return 0;
    std::uint32_t cell = c.r[12].w[0], other = c.r[11].w[0], to = c.r[6].w[0], alone = c.r[program.alone].w[0];
    const std::uint32_t place = c.r[7].w[0];
    const Matrix drawn = matrix(c.vu0, 1), view = matrix(c.vu0, 5);
    const float z = number(place + 8), w = number(place + 12);
    std::uint32_t x = ld32(place), y = 0;
    std::int32_t n = first;
    for (; n < last; ++n) {
        const std::uint32_t here = ld32(cell + 12) & 1u, beside = here | (ld32(other + 12) & 1u);
        const bool look = beside || !alone;
        const int cost = !look ? program.cost_not : (beside ? program.cost_ground : program.cost_edge) + (here ? 0 : 4);
        if (c.budget < cost) break;  // the game's own code stops at the same place
        const std::uint32_t height = ld32(cell);
        int a = 63, b = 63;
        if (look) {
            const float fx = std::bit_cast<float>(x), fy = std::bit_cast<float>(height);
            a = side(drawn, fx, fy, z, w), b = side(view, fx, fy, z, w);
            if (a < 0 || b < 0) {
                ++g_close;
                break;
            }
            if (g_how == 2) {
                Reg128 p{};
                p.w[0] = x, p.w[1] = height, p.w[2] = ld32(place + 8);
                g_wrong += a != exact(c.vu0, 1, p, ld32(place + 12)), g_wrong += b != exact(c.vu0, 5, p, ld32(place + 12));
            }
            ++g_fast;
        }
        y = height;
        st32(to, static_cast<std::uint32_t>(a) | (here ? 0u : 0x8000u)), st32(to + 4, static_cast<std::uint32_t>(b));
        st32(to + 8, height), st32(to + 12, cell);
        alone = beside ? 0u : 1u;
        x = fp::ee::add(c.fcr31, x, 0x43FA0000u);
        cell += 24, other += 24, to += 16;
        c.budget -= cost;
    }
    if (n == first) return 0;
    st32(place, x), st32(place + 4, y);
    const auto set = [&](int r, std::uint32_t v) { c.r[r].sd[0] = static_cast<std::int32_t>(v); };
    set(12, cell), set(11, other), set(6, to), set(10, static_cast<std::uint32_t>(n)), set(program.alone, alone);
    return 0;
}

}  // namespace

std::uint32_t row(Cpu &c) { return row(c, kXl); }
std::uint32_t box_drawn(Cpu &c) { return box(c, 1, false); }
std::uint32_t box_seen(Cpu &c) { return box(c, 5, false); }
std::uint32_t row_empires(Cpu &c) { return row(c, kEmpires); }
std::uint32_t box_drawn_empires(Cpu &c) { return box(c, 1, true); }
std::uint32_t box_seen_empires(Cpu &c) { return box(c, 5, true); }

// ---------------------------------------------------------------- the strips of the ground
//
// The game writes the ground that is in view anew for every picture, corner by corner: place, height, colour and one or two places in a texture. 0x249EE0 does it for ground with two
// textures, 0x24A3F0 for one. The loops of both stand here again. The console cuts a sum off, but before that it drops what
// of the smaller number lies below the larger one's last place and a half; where that is something, and with different signs, its own sum is made.
// Only DW4XL. DW4_STRIPS=0: off, 2: made here and by the game, and compared.
namespace {

#define ENTER(address) address##u

const int g_strips = [] {
    const char *e = std::getenv("DW4_STRIPS");
    return e ? std::atoi(e) : 1;
}();
std::uint64_t g_steps = 0, g_sums = 0, g_slow_sums = 0, g_left = 0, g_bad = 0;
std::uint32_t g_was_at = 0, g_was_size = 0;
alignas(16) std::uint8_t g_was[1 << 16];

using D2 = double __attribute__((vector_size(16)));
using L2 = std::int64_t __attribute__((vector_size(16)));
using F2 = float __attribute__((vector_size(8)));

// four sums at once, as fp::ee::add makes them
I4 sums(std::uint32_t &fcr, I4 a, I4 b) {
    const I4 huge{0x7F800000, 0x7F800000, 0x7F800000, 0x7F800000}, none{};
    const auto odd = [&](I4 v) { const I4 e = v & huge; return (e == huge) | ((e == none) & ((v & 0x7FFFFFFF) != none)); };
    I4 bad = odd(a) | odd(b);
    const F4 fa = (F4)a, fb = (F4)b;
    const auto cut = [](F2 x, F2 y, L2 &lost) {
        const D2 p = __builtin_convertvector(x, D2), q = __builtin_convertvector(y, D2), s = p + q;
        const L2 sizes{0x7FFFFFFFFFFFFFFF, 0x7FFFFFFFFFFFFFFF};
        const D2 grid = (D2)((L2)__builtin_ia32_maxpd((D2)((L2)p & sizes), (D2)((L2)q & sizes)) & (0x7FFll << 52)) * (1.5 * (1 << 28));  // its last place is half the larger number's
        lost = (L2)((s + grid) - grid != s) & (((L2)p ^ (L2)q) < L2{});
        return __builtin_convertvector((D2)((L2)s & ~std::int64_t{0x1FFFFFFF}), F2);
    };
    L2 lost_lo, lost_hi;
    const F2 lo = cut(__builtin_shufflevector(fa, fa, 0, 1), __builtin_shufflevector(fb, fb, 0, 1), lost_lo), hi = cut(__builtin_shufflevector(fa, fa, 2, 3), __builtin_shufflevector(fb, fb, 2, 3), lost_hi);
    I4 r = (I4)__builtin_shufflevector(lo, hi, 0, 1, 2, 3);
    bad |= odd(r) | __builtin_shufflevector((I4)lost_lo, (I4)lost_hi, 0, 2, 4, 6);
    g_sums += 4;
    if (tops(bad)) [[unlikely]]
        for (int i = 0; i < 4; ++i)
            if (bad[i]) r[i] = static_cast<std::int32_t>(fp::ee::add(fcr, static_cast<std::uint32_t>(a[i]), static_cast<std::uint32_t>(b[i]))), ++g_slow_sums;
    return r;
}

std::uint8_t *place_of(std::uint32_t a, std::uint32_t bytes) {  // main memory, by its uncached names too
    const std::uint32_t at = a & 0x0FFFFFFFu;
    return a < 0x40000000u && (a < 0x10000000u || a >= 0x20000000u) && at + bytes <= kRamSize ? g_ram + at : nullptr;
}
I4 quad(const void *p) { I4 v; std::memcpy(&v, p, 16); return v; }
std::uint32_t word(const void *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }

void look_again() {  // what the game wrote for the last strip, against what stood here for it
    if (g_was_size && std::memcmp(place_of(g_was_at, g_was_size), g_was, g_was_size) != 0) {
        const std::uint8_t *p = place_of(g_was_at, g_was_size);
        if (++g_bad <= 12)
            for (std::uint32_t k = 0, told = 0; k < g_was_size && told < 5; k += 4)
                if (word(p + k) != word(g_was + k)) ++told, std::fprintf(stderr, "[strips] %08X + %u of %u: the game %08X, here %08X\n", g_was_at, k, g_was_size, word(p + k), word(g_was + k));
    }
    g_was_size = 0;
    static std::uint64_t said = 0;
    if (g_steps + g_left > said + 200000)
        said = g_steps + g_left, std::fprintf(stderr, "[strips] frame %llu: %llu steps, %llu left to the game, %llu of %llu sums with the console's own, %llu strips wrong\n", static_cast<unsigned long long>(frame_count()),
                                              static_cast<unsigned long long>(g_steps), static_cast<unsigned long long>(g_left), static_cast<unsigned long long>(g_slow_sums), static_cast<unsigned long long>(g_sums),
                                              static_cast<unsigned long long>(g_bad));
}

template <bool Two>
std::uint32_t strip(Cpu &c) {
    if (!g_strips || !g_store_ram_end) return 0;
    const std::int32_t i = c.r[Two ? 9 : 5].sw[0], n = c.r[Two ? 18 : 19].sw[0];
    if (i != 0) return 0;
    if (g_strips == 2) look_again();
    if (n < 1 || n > 600) return 0;
    const std::int32_t cost = Two ? n * 130 - 8 + 114 : n * 88 - 4 + 80;
    constexpr std::uint32_t kStep = Two ? 96 : 64;
    const std::uint32_t to = c.r[Two ? 7 : 3].w[0], size = static_cast<std::uint32_t>(n + 1) * kStep, bytes = static_cast<std::uint32_t>(n + 1) * 24;
    std::uint8_t *out = place_of(to, size);
    const std::uint8_t *near_row = place_of(c.r[Two ? 20 : 21].w[0], bytes), *far_row = place_of(c.r[Two ? 19 : 20].w[0], bytes);
    const std::uint8_t *corners = place_of(ld32(c.r[28].w[0] - 31212u), 0x4000 * 32);
    const std::uint8_t *first = place_of(c.r[Two ? 17 : 18].w[0], 0x30), *second = Two ? place_of(c.r[16].w[0], 0x30) : nullptr;
    if (c.budget < cost || !out || !near_row || !far_row || !corners || !first || (Two && !second) || (g_strips == 2 && size > sizeof g_was)) return ++g_left, 0;
    if (g_strips == 2) g_was_at = to, g_was_size = size, out = g_was;
    std::uint32_t fcr = c.fcr31, along = c.f[0];
    I4 origin{static_cast<std::int32_t>(c.f[Two ? 4 : 2]), static_cast<std::int32_t>(c.f[Two ? 3 : 1]), static_cast<std::int32_t>(Two ? c.f[2] : 0u), static_cast<std::int32_t>(Two ? c.f[1] : 0u)}, step{};
    std::memcpy(&step, first + 0x28, 8);
    if constexpr (Two) std::memcpy(reinterpret_cast<char *>(&step) + 8, second + 0x28, 8);
    const std::uint8_t *one = nullptr, *two = nullptr, *soft = nullptr;
    const auto colour = [](const std::uint8_t *row, float last) { return F4{static_cast<float>(row[16]), static_cast<float>(row[17]), static_cast<float>(row[18]), last}; };
    for (std::int32_t k = 0; k <= n; ++k) {
        std::uint32_t side = 0;
        if (k == n) side = 2;
        else {
            const std::uint32_t kinds = word(near_row + 8);
            one = corners + (kinds & 0x3FFFu) * 32, two = corners + (kinds >> 16 & 0x3FFFu) * 32, soft = near_row + 20;
        }
        const auto corner = [&](const std::uint8_t *row, std::uint32_t which) {
            const I4 a = quad(one + (which & 2u) * 8), b = Two ? quad(two + (which & 2u) * 8) : I4{};
            const I4 in = which & 1u ? __builtin_shufflevector(a, b, 2, 3, 6, 7) : __builtin_shufflevector(a, b, 0, 1, 4, 5);
            const I4 s = sums(fcr, origin, in);
            const I4 height{static_cast<std::int32_t>(word(row)), 0, 0, 0};
            const I4 v = __builtin_shufflevector(s, height, 0, 4, 1, 5);
            std::memcpy(out, &v, 16);
            if constexpr (Two) {
                const I4 w = __builtin_shufflevector(s, height, 2, 3, 5, 5);
                std::memcpy(out + 16, &w, 16);
            }
            const F4 col = colour(row, Two ? static_cast<float>(soft[which]) : 128.0f);
            std::memcpy(out + (Two ? 32 : 16), &col, 16);
            out += kStep / 2;
        };
        corner(near_row, side), corner(far_row, side + 1);
        if (k < n - 1) origin = sums(fcr, origin, step);
        along = fp::ee::add(fcr, along, 0x43FA0000u);
        near_row += 24, far_row += 24;
    }
    g_steps += static_cast<std::uint64_t>(n) + 1;
    if (g_strips == 2) return 0;
    c.fcr31 = fcr, c.f[0] = along, c.budget -= cost;
    return Two ? ENTER(0x24A338) : ENTER(0x24A718);
}

}  // namespace

std::uint32_t strip_two(Cpu &c) { return strip<true>(c); }
std::uint32_t strip_one(Cpu &c) { return strip<false>(c); }

}  // namespace dw4ce::land
