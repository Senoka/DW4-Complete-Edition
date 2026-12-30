// The vector programs that take most of the time in large battles, written by hand (see vu_native.hpp).
//
// The generated ones do what the console does: one corner after the other, each a long chain in which every step waits for the one before. Here four corners go
// through every step side by side. The steps are the same, in the same order and with the same rounding (toward zero, denormals are zero: VuDaz), so what lands
// in the unit's memory is the same to the last bit. What a program leaves in its working registers is not: whoever comes after sets them anew (PS2_VU_NATIVE=3
// fills them with rubbish to prove it).
//
// PS2_VU_NATIVE=0: only the generated ones. =2: both, and the memory compared after each (it has to be 0). =3: with rubbish in the working registers.

#include "vu_native.hpp"

#include "ps2/vu_ops.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ps2::vu::native {

#if PS2_VU_DAZ && defined(__SSE4_1__)

namespace {

using namespace vuops;

using F = __m128;
using I = __m128i;

int how() {
    static const int value = [] {
        const char *e = std::getenv("PS2_VU_NATIVE");
        return e ? std::atoi(e) : 1;
    }();
    return value;
}

struct Tell {
    const char *name;
    std::uint64_t taken = 0, corners = 0, left = 0, wrong = 0;
};

inline F bits(I v) { return _mm_castsi128_ps(v); }
inline I ints(F v) { return _mm_castps_si128(v); }
inline F clean(I v) { return (F)vopaque(vclamp((v4u)v)); }  // what the generated ones do with everything they load
inline F reg(const Vu0Regs &r, unsigned n) { return (F)vshadow(r.vf[n]); }
inline I row(const std::uint8_t *mem, std::uint32_t at) {
    I v;
    std::memcpy(&v, mem + (at & 1023u) * 16u, 16);
    return v;
}
inline std::uint8_t *place(std::uint8_t *mem, std::uint32_t at) { return mem + (at & 1023u) * 16u; }
inline std::uint32_t half(const std::uint8_t *mem, std::uint32_t at, unsigned word) {
    std::uint16_t v;
    std::memcpy(&v, mem + (at & 1023u) * 16u + word * 4u, 2);
    return v;
}
template <int N>
inline F all(F v) { return _mm_shuffle_ps(v, v, N * 0x55); }
inline F add(F a, F b) { return (F)vaddd((v4u)a, (v4u)b); }
inline F mul(F a, F b) { return (F)vmuld((v4u)a, (v4u)b); }
inline F size(F v) { return _mm_and_ps(v, bits(_mm_set1_epi32(0x7FFFFFFF))); }

struct Four {  // one value of four corners in each
    F x, y, z, w;
};
inline Four turned(F a, F b, F c, F d) {
    _MM_TRANSPOSE4_PS(a, b, c, d);
    return {a, b, c, d};
}
inline Four four(const std::uint8_t *mem, std::uint32_t at) { return turned(clean(row(mem, at)), clean(row(mem, at + 1)), clean(row(mem, at + 2)), clean(row(mem, at + 3))); }

struct Matrix {  // [column][lane], each spread over four
    F m[4][4];
    Matrix(const Vu0Regs &r, unsigned first) {
        for (unsigned c = 0; c < 4; ++c) {
            const F v = reg(r, first + c);
            m[c][0] = all<0>(v), m[c][1] = all<1>(v), m[c][2] = all<2>(v), m[c][3] = all<3>(v);
        }
    }
    template <int Lane>
    F point(const Four &p) const { return add(add(add(mul(m[0][Lane], p.x), mul(m[1][Lane], p.y)), mul(m[2][Lane], p.z)), m[3][Lane]); }
    template <int Lane>
    F way(const Four &p) const { return add(add(mul(m[0][Lane], p.x), mul(m[1][Lane], p.y)), mul(m[2][Lane], p.z)); }
};

// 1 / w for each of the four, as vdivz: the processor's own divide where it is exact, else the console's
inline F one_over(Vu0Regs &r, F w) {
    const I e = _mm_and_si128(_mm_srli_epi32(ints(w), 23), _mm_set1_epi32(0xFF));
    const I odd = _mm_or_si128(_mm_cmpgt_epi32(_mm_set1_epi32(1), e), _mm_cmpgt_epi32(e, _mm_set1_epi32(252)));
    if (_mm_movemask_epi8(odd)) [[unlikely]] {
        alignas(16) std::uint32_t t[4], q[4];
        _mm_store_si128(reinterpret_cast<I *>(t), ints(w));
        for (int i = 0; i < 4; ++i) vdivz(r, 0x3F800000u, t[i]), q[i] = r.q;
        return clean(_mm_load_si128(reinterpret_cast<const I *>(q)));
    }
    return _mm_div_ps((F)vopaque(vsplat(0x3F800000u)), w);
}
template <int Fraction>
inline I whole(F v) {
    const F f = Fraction ? _mm_mul_ps(v, _mm_set1_ps(static_cast<float>(1u << Fraction))) : v;
    return _mm_xor_si128(_mm_cvttps_epi32(f), ints(_mm_cmpge_ps(f, _mm_set1_ps(2147483648.0f))));
}

// 2961CBC239C9E262 (Lit: houses and trees with light) and 487952ED070B8491 (with the colours they come with). Several strips, each a tag with the number of
// corners, then all places, all directions (Lit), all colours, all places in the texture.
template <bool Lit>
bool house(Vu0Regs &r, std::uint8_t *mem, std::uint32_t &kick_at, std::uint64_t &corners) {
    const std::uint32_t top = vu::top(), count = half(mem, top, 0), parts = Lit ? 4 : 3;
    if (!count || count > 200u) return false;
    std::uint32_t at = top + 1, out = top + 233;
    for (std::uint32_t s = 0; s < count; ++s) {
        const std::uint32_t n = half(mem, at, 0) & 0x7FFFu;
        if (!n || at + 1 + n * parts > top + 233) return false;
        at += 1 + n * parts, out += 1 + n * 3;
    }
    if (out > 1024) return false;
    const Matrix screen(r, 1), edge(r, 12);
    const F fog = reg(r, 30), fog_z = all<2>(fog), fog_w = all<3>(fog), most = _mm_set1_ps(std::bit_cast<float>(r.i)), none = _mm_setzero_ps();
    const F tint = reg(r, 11);
    const Four own{all<0>(tint), all<1>(tint), all<2>(tint), all<3>(tint)};
    alignas(16) std::uint32_t last_st[4];
    std::memcpy(last_st, &r.vf[24], 16);
    const Matrix sun(r, 5), light(r, 8);  // (sun: only three rows are used)
    at = top + 1, out = top + 233;
    for (std::uint32_t s = 0; s < count; ++s) {
        const I tag = row(mem, at);
        const std::uint32_t n = static_cast<std::uint32_t>(_mm_cvtsi128_si32(tag)) & 0x7FFFu;
        _mm_storeu_si128(reinterpret_cast<I *>(place(mem, out++)), tag);
        std::uint32_t place_at = at + 1, way_at = place_at + n, colour_at = place_at + n * (parts - 2), st_at = place_at + n * (parts - 1);
        const F st_w = _mm_set1_ps(std::bit_cast<float>(Lit ? last_st[3] : static_cast<std::uint32_t>(_mm_extract_epi32(tag, 3))));
        unsigned gone = 0;  // the two corners before: beside the picture or not
        for (std::uint32_t k = 0; k < n; k += 4) {
            const std::uint32_t m = n - k < 4 ? n - k : 4;
            const Four p = four(mem, place_at + k);
            const F w = screen.point<3>(p), q = one_over(r, w);
            const F ex = edge.point<0>(p), ey = edge.point<1>(p), ez = edge.point<2>(p), ew = size(edge.point<3>(p));
            const F beside = _mm_or_ps(_mm_or_ps(_mm_cmpgt_ps(size(ex), ew), _mm_cmpgt_ps(size(ey), ew)), _mm_cmpgt_ps(size(ez), ew));
            gone = gone >> 4 | static_cast<unsigned>(_mm_movemask_ps(beside)) << 2;  // bits 2 to 5: these four, 0 and 1: the two before
            const unsigned any = gone >> 2 | gone >> 1 | gone;
            const I X = whole<4>(mul(screen.point<0>(p), q)), Y = whole<4>(mul(screen.point<1>(p), q)), Z = whole<4>(mul(screen.point<2>(p), q));
            const F haze = add(fog_z, mul(fog_w, q));
            I H = whole<4>(_mm_max_ps(_mm_min_ps(haze, most), none));
            // a corner that must not end a triangle: the lowest 16 bits and 0x8000
            const I cut = _mm_cmpgt_epi32(_mm_and_si128(_mm_set1_epi32(static_cast<int>(any)), _mm_setr_epi32(1, 2, 4, 8)), _mm_setzero_si128());
            H = _mm_blendv_epi8(H, _mm_and_si128(_mm_add_epi32(H, _mm_set1_epi32(0x8000)), _mm_set1_epi32(0xFFFF)), cut);
            Four c = four(mem, colour_at + k);
            if constexpr (Lit) {
                const Four d = four(mem, way_at + k);
                const Four l{_mm_max_ps(sun.way<0>(d), none), _mm_max_ps(sun.way<1>(d), none), _mm_max_ps(sun.way<2>(d), none), none};
                c.x = mul(light.point<0>(l), c.x), c.y = mul(light.point<1>(l), c.y), c.z = mul(light.point<2>(l), c.z), c.w = mul(own.w, c.w);
            } else {
                c.x = mul(c.x, own.x), c.y = mul(c.y, own.y), c.z = mul(c.z, own.z), c.w = mul(c.w, own.w);
            }
            F colour[4] = {bits(whole<0>(_mm_min_ps(c.x, most))), bits(whole<0>(_mm_min_ps(c.y, most))), bits(whole<0>(_mm_min_ps(c.z, most))), bits(whole<0>(_mm_min_ps(c.w, most)))};
            const Four t = four(mem, st_at + k);
            F st[4] = {mul(t.x, q), mul(t.y, q), mul(_mm_set1_ps(1.0f), q), st_w}, xyz[4] = {bits(X), bits(Y), bits(Z), bits(H)};
            _MM_TRANSPOSE4_PS(st[0], st[1], st[2], st[3]);
            _MM_TRANSPOSE4_PS(colour[0], colour[1], colour[2], colour[3]);
            _MM_TRANSPOSE4_PS(xyz[0], xyz[1], xyz[2], xyz[3]);
            std::uint8_t *to = mem + out * 16u;
            for (std::uint32_t j = 0; j < m; ++j, to += 48) {
                _mm_storeu_ps(reinterpret_cast<float *>(to), st[j]);
                _mm_storeu_ps(reinterpret_cast<float *>(to + 16), colour[j]);
                _mm_storeu_ps(reinterpret_cast<float *>(to + 32), xyz[j]);
            }
            out += m * 3;
        }
        at += 1 + n * parts, corners += n;
    }
    kick_at = top + 233;
    return true;
}

// 85E575CFE393CBD2: people. Every corner hangs on one to three bones, each with a matrix for the picture (296 on) and one for the light (16 on).
bool person(Vu0Regs &r, std::uint8_t *mem, std::uint32_t &kick_at, std::uint64_t &corners) {
    const std::uint32_t top = vu::top(), n = half(mem, top + 3, 0) & r.vi[8], flat = half(mem, 15, 0);
    const std::uint32_t start = r.vi[14] ? 939 : 854;
    if (!n || n > 100 || start + 4 + n * 3 > 1024) return false;
    alignas(16) F place_[104], light_[104], st_[104];
    std::uint32_t edge_[104];
    std::uint32_t at = top + 4;
    const F none = _mm_setzero_ps();
    for (std::uint32_t k = 0; k < n; ++k) {
        if (at + 7 > 854) return false;  // (nothing has been written yet)
        const std::uint32_t bones = (half(mem, at, 3) - 1u) & 0xFFFFu, bone = half(mem, at + 1, 3);
        edge_[k] = half(mem, at, 2);
        st_[k] = bits(row(mem, at));
        const F d = clean(row(mem, at + 1)), p = clean(row(mem, at + 2));
        const auto way = [&](std::uint32_t b, F v, F sum) {
            sum = add(sum, mul(clean(row(mem, b + 16)), all<0>(v)));
            sum = add(sum, mul(clean(row(mem, b + 17)), all<1>(v)));
            return add(sum, mul(clean(row(mem, b + 18)), all<2>(v)));
        };
        const auto spot = [&](std::uint32_t b, F v, F sum) {
            sum = add(sum, mul(clean(row(mem, b + 296)), all<0>(v)));
            sum = add(sum, mul(clean(row(mem, b + 297)), all<1>(v)));
            sum = add(sum, mul(clean(row(mem, b + 298)), all<2>(v)));
            return add(sum, mul(clean(row(mem, b + 299)), all<3>(v)));
        };
        F l = add(add(mul(clean(row(mem, bone + 16)), all<0>(d)), mul(clean(row(mem, bone + 17)), all<1>(d))), mul(clean(row(mem, bone + 18)), all<2>(d)));
        F s = add(add(add(mul(clean(row(mem, bone + 296)), all<0>(p)), mul(clean(row(mem, bone + 297)), all<1>(p))), mul(clean(row(mem, bone + 298)), all<2>(p))), mul(clean(row(mem, bone + 299)), all<3>(p)));
        at += 3;
        for (std::uint32_t b = 0; b < (bones == 0 ? 0u : bones == 1 ? 1u : 2u); ++b, at += 2) {
            const std::uint32_t other = half(mem, at, 3);
            l = way(other, clean(row(mem, at)), l);
            s = spot(other, clean(row(mem, at + 1)), s);
        }
        place_[k] = s, light_[k] = _mm_max_ps(l, none);
    }
    // what the program sets once
    const auto set = [&](unsigned v, unsigned lane, std::uint32_t value) { r.vf[v].w[lane] = value; };
    set(24, 0, 3302481920u), set(24, 1, 3304185856u), set(30, 0, 981467127u), set(30, 1, 998244352u);
    std::memcpy(&r.vf[31], place(mem, top + 2), 16);
    if (flat) set(31, 0, 0);
    std::memcpy(place(mem, start), place(mem, top), 32);
    std::memcpy(place(mem, start + 2), &r.vf[31], 16);
    std::memcpy(place(mem, start + 3), place(mem, top + 3), 16);
    const Matrix colour(r, 12);
    const F v25 = reg(r, 25), half_z = all<2>(v25), half_w = all<3>(v25), v29 = reg(r, 29), most_x = all<0>(v29), most_y = all<1>(v29), most_z = all<2>(v29);
    const F deep = size(all<3>(reg(r, 2))), beside_z = size(half_z), st_z = _mm_set1_ps(std::bit_cast<float>(r.vf[2].w[2])), last = _mm_set1_ps(std::bit_cast<float>(r.vf[19].w[3]));
    (void)beside_z;
    const F v24 = reg(r, 24), v30 = reg(r, 30);
    const std::uint32_t plain = r.vi[10], cut = (r.vi[15] + plain) & 0xFFFFu;
    const F keep = bits(_mm_setr_epi32(-1, -1, -1, 0));
    std::uint8_t *to = mem + (start + 4) * 16u;
    unsigned gone = 0;
    for (std::uint32_t k = n; k & 3u; ++k) place_[k] = place_[n - 1], light_[k] = light_[n - 1], st_[k] = st_[n - 1], edge_[k] = 0;
    for (std::uint32_t k = 0; k < n; k += 4) {
        const std::uint32_t m = n - k < 4 ? n - k : 4;
        const Four p = turned(place_[k], place_[k + 1], place_[k + 2], place_[k + 3]), l = turned(light_[k], light_[k + 1], light_[k + 2], light_[k + 3]);
        const F q = one_over(r, p.w), centre = mul(half_z, p.w), reach = size(mul(half_w, p.w));
        const F off_x = (F)vsubd((v4u)p.x, (v4u)centre), off_y = (F)vsubd((v4u)p.y, (v4u)centre);
        const F beside = _mm_or_ps(_mm_or_ps(_mm_cmpgt_ps(size(off_x), reach), _mm_cmpgt_ps(size(off_y), reach)), _mm_cmpgt_ps(p.z, deep));
        gone = (gone >> 4 & 1u) | static_cast<unsigned>(_mm_movemask_ps(beside)) << 1;  // bits 1 to 4: these four, 0: the one before
        const unsigned any = gone >> 1 | gone;
        const F sx = mul(p.x, q), sy = mul(p.y, q), sz = mul(p.z, q);
        F xyz[4] = {bits(whole<4>(sx)), bits(whole<4>(sy)), bits(whole<4>(sz)), none};
        F rgb[4];
        F st[4] = {st_[k], st_[k + 1], st_[k + 2], st_[k + 3]};
        if (flat) [[unlikely]] {
            const F grey = bits(whole<0>(_mm_set1_ps(128.0f)));
            rgb[0] = rgb[1] = rgb[2] = grey, rgb[3] = last;
            F s[4] = {mul(add(sx, all<0>(v24)), all<0>(v30)), mul(add(sy, all<1>(v24)), all<1>(v30)), st_z, none};
            _MM_TRANSPOSE4_PS(s[0], s[1], s[2], s[3]);
            for (int j = 0; j < 4; ++j) st[j] = s[j];
        } else {
            rgb[0] = bits(whole<0>(_mm_min_ps(colour.point<0>(l), most_x))), rgb[1] = bits(whole<0>(_mm_min_ps(colour.point<1>(l), most_y)));
            rgb[2] = bits(whole<0>(_mm_min_ps(colour.point<2>(l), most_z))), rgb[3] = last;
            for (int j = 0; j < 4; ++j) st[j] = _mm_shuffle_ps(st[j], st_z, _MM_SHUFFLE(0, 0, 1, 0));
        }
        _MM_TRANSPOSE4_PS(rgb[0], rgb[1], rgb[2], rgb[3]);
        _MM_TRANSPOSE4_PS(xyz[0], xyz[1], xyz[2], xyz[3]);
        for (std::uint32_t j = 0; j < m; ++j, to += 48) {
            _mm_storeu_ps(reinterpret_cast<float *>(to), _mm_blendv_ps(_mm_loadu_ps(reinterpret_cast<const float *>(to)), st[j], keep));
            _mm_storeu_ps(reinterpret_cast<float *>(to + 16), rgb[j]);
            const std::uint32_t e = any >> j & 1u ? cut : (edge_[k + j] + plain) & 0xFFFFu;
            _mm_storeu_ps(reinterpret_cast<float *>(to + 32), bits(_mm_insert_epi32(ints(xyz[j]), static_cast<int>(e), 3)));
        }
    }
    r.vi[14] = static_cast<std::uint16_t>(1u - r.vi[14]);
    kick_at = start, corners += n;
    return true;
}

using Work = bool (*)(Vu0Regs &, std::uint8_t *, std::uint32_t &, std::uint64_t &);
struct One {
    std::uint64_t key;
    Work work;
    std::uint32_t rubbish[4];  // the registers it leaves other than the generated one does: x, y, z, w
    Tell tell;
    ProgramFn before = nullptr;
};
constexpr std::uint32_t set_of(std::initializer_list<int> list) {
    std::uint32_t s = 0;
    for (const int i : list) s |= 1u << i;
    return s;
}
constexpr std::uint32_t kLit = set_of({18, 19, 20, 21, 22, 23, 28, 31}), kMan = set_of({1, 3, 16, 17, 18, 20, 21, 22, 23, 26, 27, 28});
One g_ones[] = {
    {0x2961CBC239C9E262ull, house<true>, {kLit | 1u << 24, kLit | 1u << 24, kLit | 1u << 24, kLit}, {"houses, lit"}},
    {0x487952ED070B8491ull, house<false>, {kLit, kLit, kLit, kLit}, {"houses, plain"}},
    {0x85E575CFE393CBD2ull, person, {kMan | set_of({2, 19, 25}), kMan | set_of({2, 19, 25}), kMan | set_of({19, 31}), kMan | set_of({31})}, {"people"}},
};

template <int N>
void run_one(Vu0Regs &r, std::uint8_t *mem) {
    One &o = g_ones[N];
    std::uint32_t kick_at = 0;
    if (how() == 2) [[unlikely]] {
        alignas(16) static std::uint8_t mine[16384];
        std::memcpy(mine, mem, sizeof mine);
        Vu0Regs regs = r;
        bool done;
        {
            VuDaz daz;
            done = o.work(regs, mine, kick_at, o.tell.corners);
        }
        o.before(r, mem);
        if (!done) { ++o.tell.left; return; }
        ++o.tell.taken;
        bool same = std::memcmp(mine, mem, sizeof mine) == 0 && regs.vi[14] == r.vi[14];
        for (int v = 1; v < 32 && same; ++v)
            if (bool off = false; [&] { for (int i = 0; i < 4; ++i) off |= !(o.rubbish[i] >> v & 1u) && regs.vf[v].w[i] != r.vf[v].w[i]; return off; }()) {
                same = false;
                if (o.tell.wrong < 5) std::fprintf(stderr, "[vu-native] %s: register %d %08X %08X %08X %08X, should be %08X %08X %08X %08X\n", o.tell.name, v, regs.vf[v].w[0], regs.vf[v].w[1], regs.vf[v].w[2], regs.vf[v].w[3], r.vf[v].w[0], r.vf[v].w[1], r.vf[v].w[2], r.vf[v].w[3]);
            }
        if (!same && o.tell.wrong++ < 5)
            for (int i = 0; i < 1024; ++i)
                if (std::memcmp(mine + i * 16, mem + i * 16, 16)) {
                    std::uint32_t a[4], b[4];
                    std::memcpy(a, mine + i * 16, 16), std::memcpy(b, mem + i * 16, 16);
                    std::fprintf(stderr, "[vu-native] %s: at %d (from %u) %08X %08X %08X %08X, should be %08X %08X %08X %08X\n", o.tell.name, i, kick_at, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3]);
                    break;
                }
        return;
    }
    bool done;
    {
        VuDaz daz;
        done = o.work(r, mem, kick_at, o.tell.corners);
    }
    if (!done) { ++o.tell.left; o.before(r, mem); return; }
    ++o.tell.taken;
    if (how() == 3) [[unlikely]]
        for (int v = 1; v < 32; ++v)
            for (int i = 0; i < 4; ++i)
                if (o.rubbish[i] >> v & 1u) r.vf[v].w[i] = 0x4B123456u + static_cast<std::uint32_t>(v * 64 + i);
    vu::kick(1, kick_at);
}

// ---------------------------------------------------------------- the first vector unit: the joints of people
// 26DD2DFE787C76EA: three angles (register 1) and a place (2) become the matrix of a joint (16 to 19). The console works out sine and cosine of one angle after the
// other by the same sums; here the three go side by side. Angles beyond a whole turn and those next to nothing (their powers fall below the smallest number, which
// is noted in the status) are left to the generated one, as is a status in which the first zero or negative result would still have to be noted.
// Its working registers are nobody's: PS2_VU_NATIVE=3 fills them with rubbish.
std::atomic<std::uint64_t> g_joints{0}, g_joints_left{0}, g_joints_wrong{0};
ProgramFn g_joint_before = nullptr;

inline I limits_passed(F v, F limit) { return _mm_cmpgt_epi32(ints(size(v)), ints(limit)); }
// not zero, but so small (below 0.0001) that its eighth power is lost
inline I too_small(F v) { return _mm_and_si128(_mm_cmpgt_epi32(_mm_set1_epi32(0x38D1B717), ints(size(v))), _mm_cmpgt_epi32(ints(size(v)), _mm_setzero_si128())); }
// The first unit's sums as the console makes them (v4::add_flushed): of the smaller number only the bits down to one below the last place of the larger one count
inline F sum(F a, F b) {
    const I ia = ints(a), ib = ints(b), other = _mm_cmpgt_epi32(ints(size(b)), ints(size(a)));
    const I x = _mm_and_si128(_mm_xor_si128(ia, ib), other), big = _mm_xor_si128(ia, x), small = _mm_xor_si128(ib, x);
    const I apart = _mm_and_si128(_mm_sub_epi32(_mm_srli_epi32(big, 23), _mm_srli_epi32(small, 23)), _mm_set1_epi32(0xFF));
#if defined(__AVX2__)
    const I cut = (I)__builtin_ia32_psllv4si((__v4si)_mm_set1_epi32(-1), (__v4si)apart);
#else
    const I power = _mm_slli_epi32(_mm_add_epi32(_mm_min_epi32(apart, _mm_set1_epi32(25)), _mm_set1_epi32(127)), 23);
    const I cut = _mm_sub_epi32(_mm_setzero_si128(), _mm_cvttps_epi32(bits(power)));
#endif
    const I kept = _mm_and_si128(small, _mm_and_si128(_mm_srai_epi32(cut, 1), _mm_cmpgt_epi32(_mm_set1_epi32(25), apart)));
    return add(bits(big), bits(kept));
}
inline F less(F a, F b) { return sum(a, _mm_xor_ps(b, bits(_mm_set1_epi32(static_cast<int>(0x80000000u))))); }

bool joint(Vu0Regs &r, std::uint8_t *mem) {
    if ((r.status & 0xC0u) != 0xC0u) [[unlikely]] return false;
    const F first = reg(r, 1), turn = all<3>(reg(r, 21)), half_turn = all<3>(reg(r, 22)), quarter = all<3>(reg(r, 24));
    const auto any = [](I m) { return _mm_movemask_ps(bits(m)) & 7; };
    if (any(_mm_or_si128(limits_passed(first, turn), too_small(first)))) [[unlikely]] return false;
    // into half a turn, then into a quarter (the cosine changes its sign then). The mask of blendv is the sign
    const auto pick = [](F no, F yes, F m) { return _mm_blendv_ps(no, yes, m); };
    const F far1 = bits(limits_passed(first, half_turn)), whole_turn = all<0>(reg(r, 21));
    const F a1 = pick(first, pick(less(first, whole_turn), sum(whole_turn, first), first), far1);
    const F far2 = bits(limits_passed(a1, quarter));
    const F a = pick(a1, pick(less(all<0>(reg(r, 22)), a1), less(all<0>(reg(r, 23)), a1), a1), far2);
    if (any(too_small(a))) [[unlikely]] return false;

    const F s = reg(r, 28), k = reg(r, 29), n = reg(r, 30), one = reg(r, 31), kn = mul(k, n);
    const F a2 = mul(a, a), a3 = mul(a2, a), a4 = mul(a2, a2), a5 = mul(a4, a), a7 = mul(a4, a3), a6 = mul(a4, a2), a8 = mul(a4, a4);
    const F sine = sum(sum(sum(mul(a, all<0>(s)), mul(a3, all<1>(s))), mul(a5, all<2>(s))), mul(a7, all<3>(s)));
    const auto part = [&](F plain, F turned) { return pick(plain, turned, far2); };
    const F cosine = sum(sum(sum(sum(mul(all<0>(one), part(all<0>(one), all<0>(n))), mul(a2, part(all<0>(k), all<0>(kn)))), mul(a4, part(all<1>(k), all<1>(kn)))),
                             mul(a6, part(all<2>(k), all<2>(kn)))),
                         mul(a8, part(all<3>(k), all<3>(kn))));

    // what the console notes about the last four comparisons
    alignas(16) std::uint32_t once[4];
    _mm_store_si128(reinterpret_cast<I *>(once), ints(a1));
    const std::uint32_t y = r.vf[1].w[1], z = r.vf[1].w[2];
    const auto note = [&](std::uint32_t x, unsigned limit) {
        Reg128 v{};
        v.w[0] = x, v.w[1] = y, v.w[2] = z;
        r.clip = vclip_value(r, v, r.vf[limit].w[3]);
    };
    note(once[1], 24), note(z, 21), note(z, 22), note(once[2], 24);

    // the three turns, one after another
    const F zero = _mm_setzero_ps(), minus = all<3>(n), sy = all<1>(sine), cy = all<1>(cosine), sz = all<2>(sine), cz = all<2>(cosine);
    const F in_x = bits(_mm_setr_epi32(-1, 0, 0, 0)), in_y = bits(_mm_setr_epi32(0, -1, 0, 0));
    const F cz1 = all<1>(mul(one, cz)), up = _mm_setr_ps(0, 0, 1, 0), full = _mm_set1_ps(1);
    const F row0 = _mm_or_ps(_mm_and_ps(mul(one, cz1), in_x), _mm_and_ps(mul(one, sz), in_y));
    const F row1 = _mm_or_ps(_mm_and_ps(mul(sz, minus), in_x), _mm_and_ps(cz1, in_y));
    // in these every lane has one number and zeros, so that a plain sum does
    const auto by = [&](F x, F y_, F z_) { return add(add(mul(row0, x), mul(row1, y_)), mul(up, z_)); };
    const F cy1 = all<0>(mul(one, cy)), sy1 = all<2>(mul(one, sy));
    const F r9 = by(cy1, zero, mul(sy1, minus)), r10 = by(zero, full, zero), r11 = by(all<0>(mul(one, sy1)), zero, all<2>(mul(one, cy1)));
    const auto then = [&](F x, F y_, F z_) { return sum(add(mul(r9, x), mul(r10, y_)), mul(r11, z_)); };  // x or y_ is zero in each
    const F cx1 = all<2>(mul(one, all<0>(cosine))), sx1 = all<1>(mul(one, all<0>(sine)));
    const v4u last = (v4u)then(zero, mul(sx1, minus), cx1);
    std::memcpy(mem, &r.vf[2], 16);
    vstore(r.vf[16], (v4u)then(full, zero, zero));
    vstore(r.vf[17], (v4u)then(zero, all<1>(mul(one, cx1)), all<2>(mul(one, sx1))));
    vstore(r.vf[18], last);
    r.vf[19].w[0] = r.vf[2].w[0], r.vf[19].w[1] = r.vf[2].w[1], r.vf[19].w[2] = r.vf[2].w[2], r.vf[19].w[3] = r.vf[0].w[3];
    vstore(r.vf[9], (v4u)r9), vstore(r.vf[10], (v4u)r10), vstore(r.vf[11], (v4u)r11), vstore(r.vf[13], (v4u)row0), vstore(r.vf[14], (v4u)row1), vstore(r.vf[15], (v4u)up);
    flags(r, last, 15u);
    r.vi[1] = 0, r.vi[6] = 2, r.vi[14] = 367, r.vi[15] = 323;
    r.tpc = 2968u;
    return true;
}
constexpr std::uint32_t kJointRubbish = set_of({1, 2, 3, 4, 5, 6, 7, 8, 12});

void run_joint(Vu0Regs &r, std::uint8_t *mem) {
    static thread_local std::uint32_t taken = 0;
    if (how() == 2) [[unlikely]] {
        Vu0Regs regs = r;
        alignas(16) std::uint8_t mine[16];
        bool done;
        {
            VuDaz daz;
            done = joint(regs, mine);
        }
        g_joint_before(r, mem);
        if (!done) { ++g_joints_left; return; }
        ++g_joints;
        bool same = !std::memcmp(mine, mem, 16) && regs.clip == r.clip && regs.mac == r.mac && regs.status == r.status && regs.tpc == r.tpc && regs.vi[6] == r.vi[6] &&
                    regs.vi[14] == r.vi[14] && regs.vi[15] == r.vi[15];
        const bool told = g_joints_wrong < 5;
        for (int v = 1; v < 32; ++v)
            if (!(kJointRubbish >> v & 1u) && std::memcmp(&regs.vf[v], &r.vf[v], 16)) {
                if (told)
                    std::fprintf(stderr, "[vu-native] joints: register %d %08X %08X %08X %08X, should be %08X %08X %08X %08X\n", v, regs.vf[v].w[0], regs.vf[v].w[1], regs.vf[v].w[2],
                                 regs.vf[v].w[3], r.vf[v].w[0], r.vf[v].w[1], r.vf[v].w[2], r.vf[v].w[3]);
                same = false;
            }
        if (!same && g_joints_wrong++ < 5)
            std::fprintf(stderr, "[vu-native] joints: clip %X/%X mac %X/%X status %X/%X tpc %X/%X integers %u %u %u/%u %u %u\n", regs.clip, r.clip, regs.mac, r.mac, regs.status, r.status,
                         regs.tpc, r.tpc, regs.vi[6], regs.vi[14], regs.vi[15], r.vi[6], r.vi[14], r.vi[15]);
        return;
    }
    bool done;
    {
        VuDaz daz;
        done = joint(r, mem);
    }
    if (!done) {
        g_joints_left.fetch_add(1, std::memory_order_relaxed);
        g_joint_before(r, mem);
        return;
    }
    if (!(++taken & 1023u)) g_joints.fetch_add(1024, std::memory_order_relaxed);  // counted in thousands: several threads are in here at once
    if (how() == 3) [[unlikely]] {
        for (int v = 1; v < 16; ++v)
            for (int i = 0; i < 4; ++i) r.vf[v].w[i] = 0x4B123456u + static_cast<std::uint32_t>(v * 64 + i);
        for (int i = 0; i < 4; ++i) r.acc.w[i] = 0x4B654321u;
        r.mac = 0x5A5A, r.clip = 0xA5A5A5, r.vi[1] = r.vi[6] = r.vi[14] = r.vi[15] = 0x1234;
    }
}

}  // namespace

ProgramFn take(std::uint64_t key, ProgramFn before) {
    if (!how()) return before;
    if (key == 0x26DD2DFE787C76EAull) return g_joint_before = before, run_joint;
    static constexpr ProgramFn kRun[] = {run_one<0>, run_one<1>, run_one<2>};
    for (std::size_t i = 0; i < std::size(kRun); ++i)
        if (g_ones[i].key == key) {
            g_ones[i].before = before;
            return kRun[i];
        }
    return before;
}

void stats() {
    if (g_joints || g_joints_left)
        std::fprintf(stderr, "[vu-native] joints: %llu, %llu left to the generated one, %llu wrong%s\n", static_cast<unsigned long long>(g_joints.load()),
                     static_cast<unsigned long long>(g_joints_left.load()), static_cast<unsigned long long>(g_joints_wrong.load()), how() == 2 ? "" : " (not looked)");
    for (const One &o : g_ones)
        if (o.tell.taken || o.tell.left)
            std::fprintf(stderr, "[vu-native] %s: %llu calls with %llu corners, %llu left to the generated one, %llu wrong%s\n", o.tell.name, static_cast<unsigned long long>(o.tell.taken),
                         static_cast<unsigned long long>(o.tell.corners), static_cast<unsigned long long>(o.tell.left), static_cast<unsigned long long>(o.tell.wrong), how() == 2 ? "" : " (not looked)");
}

#else

ProgramFn take(std::uint64_t, ProgramFn before) { return before; }
void stats() {}

#endif

}  // namespace ps2::vu::native
