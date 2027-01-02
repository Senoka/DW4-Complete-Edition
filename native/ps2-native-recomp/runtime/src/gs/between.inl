// Part of gs.cpp, before render_pending: FPS UNLOCK (ps2/between.hpp).
//
// The drawing thread gets the game's work as messages, "present" after each picture. With FPS UNLOCK they are not worked off as they come but kept
// (Take). When a picture is whole, each strip of it is looked for in the picture before. Somebody's strips are known by the mark in front of them and
// come in the same order every time. Everything else: same texture, same number of corners, same places on the texture, nearest to where the camera's own
// movement would have put it. What is not found again is taken to stand still in the world. Then the picture is drawn once for each moment, the
// corners put between the two on the way (as x w, y w, z w, w, so it is a straight way through the world, not over the screen).
//
// All that comes after (batches, effects, the game's own copies of the picture) sees ordinary pictures. What has to be done at once (the
// game reads the picture memory, a state is saved) ends it for that frame: what is kept is worked off, the rest goes the old way.
//
// Tests: PS2_BETWEEN=<n> always n pictures, without waiting; PS2_BETWEEN_SAME=1 each of them the game's own; PS2_BETWEEN_LOG=1 once a second what it does;
// PS2_BETWEEN_LIST=<frame>:<file> all strips of that picture and what became of them.

}  // namespace ps2::gs

namespace ps2::between {
namespace {
std::atomic<int> g_most{0}, g_rate{0};
std::atomic<std::uint64_t> g_started{0};
std::mutex g_screen_mutex;
Screen g_screen;
int g_part = 0;
constexpr double kStep = 1001.0 / 60000.0 * 1e9;  // the game's frame in ns
int forced() {
    static const int n = std::clamp(std::atoi(os::env("PS2_BETWEEN").c_str()), 0, kMostPictures);
    return n;
}
}  // namespace
void set(int pictures) { g_most.store(std::clamp(pictures, 0, kMostPictures), std::memory_order_relaxed); }
std::atomic<bool> g_anew{false};
void begin_anew() { g_anew.store(true, std::memory_order_relaxed); }
bool on() { return forced() || g_most.load(std::memory_order_relaxed) > 1; }
void frame_started(std::uint64_t ns) { g_started.store(ns, std::memory_order_relaxed); }
void screen(const Screen &s) {
    const std::lock_guard<std::mutex> hold(g_screen_mutex);
    g_screen = s;
}
bool past_screen() {
    if (g_most.load(std::memory_order_relaxed) < 2) return false;
    const std::lock_guard<std::mutex> hold(g_screen_mutex);
    return g_screen.hz < 66.0;
}
int part() { return g_part; }
int rate() { return g_rate.load(std::memory_order_relaxed); }
}  // namespace ps2::between

namespace ps2::gs {
namespace tween {

std::uint64_t now_ns() { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }

// ---- what a tag's data look like: where in one round of its registers the corners are
struct Layout {
    std::uint64_t regs = 0;
    std::uint32_t nreg = 0, flg = 0;
    std::uint32_t bytes = 0;  // of one round
    bool good = false, only_writes = false;  // only_writes: A+D and nothing else
    int corners = 0;
    struct Place { std::int16_t xyz, st, uv; bool fog; } at[8];
    int prim = -1, tex = -1, colour = -1, writes[4], n_writes = 0;  // where PRIM and TEX0 are, in a round; A+D
};
const Layout &layout_of(std::uint32_t flg, std::uint32_t nreg, std::uint64_t regs) {
    static std::vector<std::unique_ptr<Layout>> known;
    static const Layout *last = nullptr;
    if (nreg < 16) regs &= (1ull << (4 * nreg)) - 1;
    const auto same = [&](const Layout &l) { return l.regs == regs && l.nreg == nreg && l.flg == flg; };
    if (last && same(*last)) return *last;
    for (const auto &l : known)
        if (same(*l)) return *(last = l.get());
    auto l = std::make_unique<Layout>();
    l->regs = regs, l->nreg = nreg, l->flg = flg;
    const int size = flg ? 8 : 16;
    l->bytes = nreg * static_cast<std::uint32_t>(size);
    int st = -1, uv = -1, writes = 0;
    bool good = true;
    for (std::uint32_t r = 0; r < nreg; ++r) {
        const std::uint32_t d = static_cast<std::uint32_t>(regs >> (4 * r)) & 15u;
        const auto here = static_cast<std::int16_t>(static_cast<int>(r) * size);
        if (d == 0) l->prim = here;
        else if (d == 1) { if (l->colour < 0) l->colour = here; }
        else if (d == 2) st = here, good &= flg == 0;
        else if (d == 3) uv = here;
        else if (d == 6 || d == 7) l->tex = here;
        else if (d == 14) { ++writes; if (l->n_writes < 4) l->writes[l->n_writes++] = here; }
        else if (d == 4 || d == 5 || d == 12 || d == 13) {
            if (l->corners == 8) good = false;
            else l->at[l->corners++] = {here, static_cast<std::int16_t>(st), static_cast<std::int16_t>(uv), d == 4 || d == 12};
        }
    }
    l->only_writes = flg == 0 && writes == static_cast<int>(nreg);
    l->good = good && l->corners > 0;
    known.push_back(std::move(l));
    return *(last = known.back().get());
}

// ---- a picture's work
struct Corner {
    std::uint32_t x, y, z;
    float s, t, w, q;
};
using Four = float __attribute__((vector_size(16)));
struct Strip {
    std::uint32_t at, corners, first;  // its data in `bytes`; how many corners; its first in `corner`
    const Layout *shape;
    std::uint32_t tex, prim;
    std::uint32_t frame, scissor;      // where it is drawn: page of the buffer; the window of its view, packed
    std::uint32_t colour;              // of the corner in the middle
    std::uint32_t who;                 // somebody's (between::person), 0: nobody's
    std::int32_t next;                 // the next with the same key
    std::int32_t camera;               // which of the picture's cameras saw it, -1: none (texts, gauges)
    std::uint8_t moves;                // 0 stays as it is, 1 goes from `from`
    std::uint8_t how;                  // for the list: how it was found
    bool textured, depth;              // has places on a texture; has a w of its own
    bool vector;                       // from the vector unit
    bool by_depth;                     // no w of its own, but its depth value and the camera tell: people, shadows, what is put into the world by the processor
    bool land;                         // before the people of its view
    bool tile;                         // one rectangle of a texture: a spark, a glow, smoke, a sign. Many of them look the same
    bool taken;                        // has been found again already
    float went[2];                     // from its place in the picture before, dots
};
struct Camera {
    std::uint64_t id = 0;
    float m[16] = {}, m_before[16] = {};
    bool moved = false;                // since the picture before
    std::uint32_t view = 0, scissor = 0, at_strip = 0;
    bool good = false;                 // the picture before had it too, and it is the same shot
    double back[16] = {};              // from a place in this picture to the one in the picture before
    double far_z = 0, near_z = 0;      // depth value = far_z + near_z / distance (near_z 0: not known)
    double scale_x = 1, scale_y = 1;   // dots for one unit at distance one
};
struct Message { std::uint32_t type, bytes, arg0, arg1; std::size_t at; std::uint32_t strips, strips_to; std::int32_t kept; };
struct Group { std::uint32_t who, from, to; };
struct Leap { std::uint32_t corner; float went[2]; };  // one piece of a flat strip that was not taken along: its first corner, and how far it is from its place in the picture before, dots

struct Take {
    std::unique_ptr<std::uint8_t[]> bytes;
    std::size_t used = 0, room = 0;
    std::vector<Message> messages;
    std::vector<std::array<std::uint32_t, 2>> reads;  // for each GIF message in turn: its first strip and the one behind its last
    std::vector<Strip> strips;
    std::vector<Corner> corners;
    std::vector<Four> from;            // x w, y w, z w, w in the picture before
    std::vector<Camera> cameras;
    std::vector<Group> people;         // sorted by who
    std::vector<Leap> leaps;           // in the order of the corners
    std::vector<std::int32_t> head;
    std::vector<ui::Kept> kept;        // where the flat shapes of a 16:9 picture go: decided once
    std::size_t kept_used = 0;
    DisplayRegs regs{};
    std::uint32_t number = 0, moving = 0;
    std::uint64_t started = 0;
    bool once = false;                 // holds something that can be done only once
    bool copies_first = false;         // begins with the copy of the picture before to where the screen shows it
    bool all_lines = false;            // drawn with all 448 lines, as the menus are: the copy to the screen makes a half picture of them, for the moment it is made
    bool looks_back = false;           // lays the picture before over itself
    bool placed = false;               // the corners in `bytes` are not the game's own at the moment

    void clear() {
        used = 0, kept_used = 0;
        messages.clear(), reads.clear(), strips.clear(), corners.clear(), cameras.clear(), people.clear(), leaps.clear();
        once = placed = copies_first = looks_back = all_lines = false;
        number = moving = 0, started = 0;
    }
    bool fits(std::size_t n) const { return used + ((n + 15) & ~std::size_t{15}) <= room; }  // else `keep` moves what is there
    std::size_t keep(const std::uint8_t *data, std::size_t n) {
        const std::size_t need = used + ((n + 15) & ~std::size_t{15});
        if (need > room) {
            const std::size_t more = std::max(need + need / 2, std::size_t{4} << 20);
            std::unique_ptr<std::uint8_t[]> bigger(new std::uint8_t[more]);
            if (used) std::memcpy(bigger.get(), bytes.get(), used);
            bytes = std::move(bigger), room = more;
        }
        const std::size_t at = used;
        if (n) std::memcpy(bytes.get() + at, data, n);
        used = need;
        return at;
    }
};

// The game draws the picture at kBack. The first thing it does for the next one is to copy that to 0, which is what the screen shows.
constexpr std::uint32_t kBack = 0x8C0;

constexpr std::uint32_t kHeads = 1u << 12;
std::uint32_t key_of(const Strip &s) {
    std::uint32_t h = s.tex * 0x9E3779B1u;
    h = (h ^ s.corners ^ s.prim << 12) * 0x85EBCA77u;
    h = (h ^ static_cast<std::uint32_t>(s.shape->regs) ^ s.shape->flg << 7) * 0xC2B2AE3Du;
    return (h ^ h >> 15) & (kHeads - 1);
}
bool alike(const Strip &a, const Strip &b) { return a.tex == b.tex && a.corners == b.corners && a.prim == b.prim && a.shape == b.shape && a.frame == b.frame && a.scissor == b.scissor; }

// ---- reading along: the strips, the cameras, who is who
struct Reader { std::uint32_t left = 0; const Layout *shape = nullptr; } g_readers[4];
std::uint32_t g_tex[2] = {}, g_frame_at[2] = {}, g_scissor[2] = {}, g_tag_prim = 0;
std::uint32_t g_who = 0;

template <class T> T load(const void *p) { T v; std::memcpy(&v, p, sizeof v); return v; }
template <class T> void store(void *p, T v) { std::memcpy(p, &v, sizeof v); }

std::uint32_t tex_of(std::uint64_t tex0) { return (static_cast<std::uint32_t>(tex0) & 0x3FFFu) | (static_cast<std::uint32_t>(tex0 >> 37) & 0x3FFFu) << 14; }

void write_seen(Take &k, const std::uint8_t *q) {
    const std::uint32_t reg = load<std::uint32_t>(q + 8) & 0xFFu;
    const std::uint64_t value = load<std::uint64_t>(q);
    switch (reg) {
    case 0x00: g_tag_prim = static_cast<std::uint32_t>(value) & 0x7FFu; break;
    case 0x06: case 0x07: g_tex[reg - 6] = tex_of(value); break;
    case 0x4C: case 0x4D: g_frame_at[reg - 0x4C] = static_cast<std::uint32_t>(value) & 0x1FFu; break;
    case 0x40: case 0x41: g_scissor[reg - 0x40] = (static_cast<std::uint32_t>(value) & 0x7FFu) | (static_cast<std::uint32_t>(value >> 32) & 0x7FFu) << 11 | (static_cast<std::uint32_t>(value >> 48) & 0x3FFu) << 22; break;
    case 0x47: case 0x48:
        if (value >> 63) g_who = static_cast<std::uint32_t>(value >> 32);
        break;
    case 0x53:
        if ((value & 3u) == 1) k.once = true;  // the game reads the picture memory
        break;
    case ps2::enhance::kViewRegister: {
        ps2::enhance::View v;
        if (!ps2::enhance::view_of(value, v)) break;
        Camera c;
        c.id = value, c.view = v.which, c.scissor = g_scissor[0], c.at_strip = static_cast<std::uint32_t>(k.strips.size());
        std::memcpy(c.m, v.to, sizeof c.m);
        const double l = static_cast<double>(c.m[3]) * c.m[3] + static_cast<double>(c.m[7]) * c.m[7] + static_cast<double>(c.m[11]) * c.m[11];
        if (std::isfinite(l) && l > 1e-9) {
            c.far_z = (static_cast<double>(c.m[2]) * c.m[3] + static_cast<double>(c.m[6]) * c.m[7] + static_cast<double>(c.m[10]) * c.m[11]) / l;
            c.near_z = c.m[14] - c.far_z * c.m[15];
        }
        k.cameras.push_back(c);
        break;
    }
    default: break;
    }
}

void strip_seen(Take &k, const Layout &l, std::uint32_t at, std::uint32_t rounds, std::uint32_t prim, bool vector) {
    const std::uint8_t *const base = k.bytes.get() + at;
    if (l.prim >= 0) prim = load<std::uint32_t>(base + l.prim) & 0x7FFu;
    g_tag_prim = prim;
    const std::uint32_t context = prim >> 9 & 1u;
    std::uint32_t tex = g_tex[context];
    if (l.tex >= 0) tex = g_tex[context] = tex_of(load<std::uint64_t>(base + l.tex));  // (it stays for what comes without one of its own)
    for (int i = 0; i < l.n_writes; ++i) {
        write_seen(k, base + l.writes[i]);
        if (const std::uint32_t reg = load<std::uint32_t>(base + l.writes[i] + 8) & 0xFFu; reg == 6 || reg == 7) tex = g_tex[reg - 6];
    }
    Strip s{};
    s.at = at, s.corners = rounds * static_cast<std::uint32_t>(l.corners), s.first = static_cast<std::uint32_t>(k.corners.size());
    s.shape = &l, s.tex = prim & 0x10u ? tex : 0u, s.prim = prim;
    if (!vector) g_who = 0;  // somebody's body comes from the vector unit; what does not is something else
    s.frame = g_frame_at[context], s.scissor = g_scissor[context], s.who = g_who, s.camera = -1, s.vector = vector;
    const bool by_st = l.at[0].st >= 0 && !(prim & 0x100u), by_uv = !by_st && l.at[0].uv >= 0;
    s.textured = (prim & 0x10u) && (by_st || by_uv);
    if (s.textured && s.frame == 0 && (s.tex & 0x3FFFu) == kBack && k.strips.empty()) k.copies_first = true;
    if (s.textured && s.frame != 0 && (s.tex & 0x3FFFu) < kBack) k.looks_back = true;
    if (s.frame != 0 && s.scissor >> 22 > 240) k.all_lines = true;
    k.corners.resize(k.corners.size() + s.corners);
    Corner *c = k.corners.data() + s.first;
    for (std::uint32_t r = 0; r < rounds; ++r) {
        const std::uint8_t *const p = base + static_cast<std::size_t>(r) * l.bytes;
        for (int i = 0; i < l.corners; ++i, ++c) {
            const Layout::Place &w = l.at[i];
            if (l.flg == 0) {
                c->x = load<std::uint32_t>(p + w.xyz) & 0xFFFFu, c->y = load<std::uint32_t>(p + w.xyz + 4) & 0xFFFFu, c->z = load<std::uint32_t>(p + w.xyz + 8);
                if (w.fog) c->z = c->z >> 4 & 0xFFFFFFu;
            } else {
                const std::uint64_t v = load<std::uint64_t>(p + w.xyz);
                c->x = static_cast<std::uint32_t>(v) & 0xFFFFu, c->y = static_cast<std::uint32_t>(v >> 16) & 0xFFFFu, c->z = static_cast<std::uint32_t>(v >> 32);
                if (w.fog) c->z &= 0xFFFFFFu;
            }
            c->w = c->q = 1.0f, c->s = c->t = 0.0f;
            if (by_st) {
                const float q = c->q = load<float>(p + w.st + 8);
                c->s = load<float>(p + w.st), c->t = load<float>(p + w.st + 4);
                c->w = q > 1e-20f && q < 1e20f ? 1.0f / q : 0.0f;  // 0: behind the camera, or nothing sensible
                s.depth |= q != 1.0f;
            } else if (by_uv) {
                c->s = static_cast<float>(load<std::uint32_t>(p + w.uv) & 0xFFFFu), c->t = static_cast<float>(l.flg == 0 ? load<std::uint32_t>(p + w.uv + 4) & 0xFFFFu : load<std::uint32_t>(p + w.uv) >> 16);
            }
        }
    }
    if (l.colour >= 0) {
        const std::uint8_t *const p = base + static_cast<std::size_t>(rounds / 2) * l.bytes + l.colour;
        s.colour = l.flg ? load<std::uint32_t>(p) : p[0] | p[4] << 8 | p[8] << 16 | static_cast<std::uint32_t>(p[12]) << 24;
    }
    if (s.textured && (s.corners == 4 || s.corners == 2)) {  // each corner in a corner of a rectangle of the texture
        const Corner *const f = k.corners.data() + s.first;
        float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
        for (std::uint32_t i = 0; i < s.corners; ++i)
            for (int a = 0; a < 2; ++a) {
                const float v = (a ? f[i].t : f[i].s) / f[i].q;
                lo[a] = std::min(lo[a], v), hi[a] = std::max(hi[a], v);
            }
        s.tile = true;
        for (std::uint32_t i = 0; i < s.corners && s.tile; ++i)
            for (int a = 0; a < 2; ++a) {
                const float v = (a ? f[i].t : f[i].s) / f[i].q, e = (hi[a] - lo[a]) * 0.02f;
                if (v > lo[a] + e && v < hi[a] - e) s.tile = false;
            }
    }
    k.strips.push_back(s);
}

void read_packets(Take &k, std::uint32_t path, std::size_t at, std::uint32_t qwc) {
    Reader &r = g_readers[path & 3u];
    for (std::uint32_t i = 0; i < qwc;) {
        const std::uint8_t *const p = k.bytes.get() + at + static_cast<std::size_t>(i) * 16;
        if (!r.left) {
            const std::uint64_t tag = load<std::uint64_t>(p);
            const std::uint32_t loops = static_cast<std::uint32_t>(tag) & 0x7FFFu, flg = static_cast<std::uint32_t>(tag >> 58) & 3u, nreg = (static_cast<std::uint32_t>(tag >> 60) & 15u) ? static_cast<std::uint32_t>(tag >> 60) & 15u : 16u;
            const std::uint32_t prim = (tag >> 46 & 1u) && flg == 0 ? static_cast<std::uint32_t>(tag >> 47) & 0x7FFu : g_tag_prim;
            ++i;
            r.left = flg == 0 ? loops * nreg : flg == 1 ? (loops * nreg + 1) / 2 : loops;
            r.shape = nullptr;
            if (!r.left || flg >= 2) continue;
            const Layout &l = layout_of(flg, nreg, load<std::uint64_t>(p + 8));
            if (l.only_writes) r.shape = &l;
            else if (l.good && i + r.left <= qwc) strip_seen(k, l, static_cast<std::uint32_t>(at + static_cast<std::size_t>(i) * 16), loops, prim, (path & 3u) == 1);
            continue;
        }
        const std::uint32_t n = std::min(r.left, qwc - i);
        if (r.shape)
            for (std::uint32_t j = 0; j < n; ++j) write_seen(k, p + static_cast<std::size_t>(j) * 16);
        i += n, r.left -= n;
    }
}

void read_along(Take &k, std::uint32_t path, std::size_t at, std::uint32_t qwc) {
    if (path & gif::kTripFlag) {  // the bytes of a depth picture sent back (a ticket)
        k.once = true;
        g_readers[path & 3u].left = 0;
    } else if (path & gif::kEndPacket) {
        g_readers[path & 3u].left = 0;
    } else if (path & gif::kTogether) {
        for (std::uint32_t i = 0, length[2]; i < qwc; i += 1 + length[1]) {
            std::memcpy(length, k.bytes.get() + at + static_cast<std::size_t>(i) * 16, sizeof length);
            read_packets(k, length[0], at + (static_cast<std::size_t>(i) + 1) * 16, length[1]);
        }
    } else if (!(path & gif::kScreen)) {
        read_packets(k, path, at, qwc);
    }
}

void told(Take &k) {  // which strips each message has
    std::size_t n = 0;
    for (Message &m : k.messages)
        if (m.type == queue::kGif && n < k.reads.size()) m.strips = k.reads[n][0], m.strips_to = k.reads[n][1], ++n;
}

void whole(Take &k) {  // its last message has come
    told(k);
    k.head.assign(kHeads, -1);
    for (std::uint32_t i = static_cast<std::uint32_t>(k.strips.size()); i-- > 0;) {
        Strip &s = k.strips[i];
        if (s.who) {
            if (!k.people.empty() && k.people.back().who == s.who && k.people.back().from == i + 1) k.people.back().from = i;
            else k.people.push_back({s.who, i, i + 1});
        } else {
            const std::uint32_t h = key_of(s);
            s.next = k.head[h], k.head[h] = static_cast<std::int32_t>(i);
        }
        // the camera of the same view: the first behind it, or the last before it. What has no w and does not come from the vector unit is on the screen
        // (gauges, texts: depth 65,472 and more, or close to 0), or in the world
        Corner *const v = k.corners.data() + s.first;
        if (!s.depth && !s.vector && (v->z < 64 || v->z > 65000)) continue;
        for (std::size_t c = 0; c < k.cameras.size(); ++c) {
            if (k.cameras[c].scissor != s.scissor || (!s.depth && !(k.cameras[c].near_z > 0))) continue;
            s.camera = static_cast<std::int32_t>(c), s.land = i < k.cameras[c].at_strip;
            if (s.land) break;
        }
        if (s.camera < 0 || s.depth) continue;
        s.by_depth = true;
        const Camera &c = k.cameras[static_cast<std::size_t>(s.camera)];
        for (std::uint32_t j = 0; j < s.corners; ++j) {
            const double away = static_cast<double>(v[j].z) - c.far_z;
            v[j].w = away > 1 ? static_cast<float>(c.near_z / away) : 0.0f;
        }
    }
    std::stable_sort(k.people.begin(), k.people.end(), [](const Group &a, const Group &b) { return a.who != b.who ? a.who < b.who : a.from < b.from; });
}

// ---- the picture before
bool turned(const double *m, double *out) {  // the inverse of 4 x 4
    double a[4][8];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) a[i][j] = m[i * 4 + j], a[i][j + 4] = i == j;
    for (int c = 0; c < 4; ++c) {
        int best = c;
        for (int r = c + 1; r < 4; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[best][c])) best = r;
        if (!(std::fabs(a[best][c]) > 1e-12)) return false;
        if (best != c) std::swap(a[best], a[c]);
        const double k = 1.0 / a[c][c];
        for (double &x : a[c]) x *= k;
        for (int r = 0; r < 4; ++r) {
            if (r == c) continue;
            const double f = a[r][c];
            for (int j = 0; j < 8; ++j) a[r][j] -= f * a[c][j];
        }
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) out[i * 4 + j] = a[i][j + 4];
    return true;
}

constexpr double kReach = 300;  // how far a part of somebody may go in a frame, units (a person is 180 high)

void compare_cameras(Take &now, const Take &before) {
    for (Camera &c : now.cameras) {
        const Camera *was = nullptr;
        for (const Camera &b : before.cameras)
            if (b.view == c.view && b.scissor == c.scissor) was = &b;
        if (!was) continue;
        double m[16], n[16], im[16], in[16];
        for (int i = 0; i < 16; ++i) m[i] = c.m[i], n[i] = was->m[i];
        const auto length = [](const double *a) { return std::sqrt(a[3] * a[3] + a[7] * a[7] + a[11] * a[11]); };
        const double lm = length(m), ln = length(n);
        if (!std::isfinite(lm) || !std::isfinite(ln) || lm < 1e-6 || ln < 1e-6 || !turned(m, im) || !turned(n, in)) continue;
        const auto eye = [](const double *a, const double *i, double l, double *e) {  // where x, y and w are nothing
            const double A = (a[2] * a[3] + a[6] * a[7] + a[10] * a[11]) / (l * l), B = a[14] - A * a[15];
            for (int j = 0; j < 3; ++j) e[j] = i[8 + j] * B;
        };
        double e[3], f[3];
        eye(m, im, lm, e), eye(n, in, ln, f);
        const double far = (e[0] - f[0]) * (e[0] - f[0]) + (e[1] - f[1]) * (e[1] - f[1]) + (e[2] - f[2]) * (e[2] - f[2]);
        const double same_way = (m[3] * n[3] + m[7] * n[7] + m[11] * n[11]) / (lm * ln);
        if (!(far < 300.0 * 300.0) || !(same_way > 0.9)) continue;  // a cut to another shot
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) {
                double sum = 0;
                for (int k = 0; k < 4; ++k) sum += im[i * 4 + k] * n[k * 4 + j];
                c.back[i * 4 + j] = sum;
            }
        const auto across = [&](int k) {  // the part of column k that is not along the way the camera looks
            const double along = (m[k] * m[3] + m[4 + k] * m[7] + m[8 + k] * m[11]) / (lm * lm);
            double sum = 0;
            for (int i = 0; i < 3; ++i) sum += (m[i * 4 + k] - along * m[i * 4 + 3]) * (m[i * 4 + k] - along * m[i * 4 + 3]);
            return std::max(1.0, std::sqrt(sum));
        };
        c.scale_x = across(0), c.scale_y = across(1);
        std::memcpy(c.m_before, was->m, sizeof c.m_before);
        c.moved = std::memcmp(c.m, c.m_before, sizeof c.m) != 0;
        c.good = true;
    }
}

Four full(const Corner &c) { return Four{static_cast<float>(c.x) * 0.0625f * c.w, static_cast<float>(c.y) * 0.0625f * c.w, static_cast<float>(c.z) * c.w, c.w}; }
Four go_back(const double *m, const Corner &c) {
    const double w = c.w, x = c.x * 0.0625 * w, y = c.y * 0.0625 * w, z = static_cast<double>(c.z) * w;
    return Four{static_cast<float>(x * m[0] + y * m[4] + z * m[8] + w * m[12]), static_cast<float>(x * m[1] + y * m[5] + z * m[9] + w * m[13]),
                static_cast<float>(x * m[2] + y * m[6] + z * m[10] + w * m[14]), static_cast<float>(x * m[3] + y * m[7] + z * m[11] + w * m[15])};
}

enum How : std::uint8_t { kNone, kPerson, kOrder, kNear, kStill, kStand, kJump, kLost, kGone, kCut };
constexpr const char *kHows[] = {"-", "person", "order", "near", "still", "stand", "jump", "lost", "gone", "cut"};
struct Found { std::uint32_t how[10] = {}; double ms = 0; };

bool same_hue(std::uint32_t a, std::uint32_t b) {  // white and blue are not; brighter and darker are
    float c[3], d[3], m = 1, n = 1;
    for (int i = 0; i < 3; ++i) c[i] = static_cast<float>(a >> (8 * i) & 255u), d[i] = static_cast<float>(b >> (8 * i) & 255u), m = std::max(m, c[i]), n = std::max(n, d[i]);
    if (m < 24 || n < 24) return true;
    for (int i = 0; i < 3; ++i)
        if (std::fabs(c[i] / m - d[i] / n) > 0.3f) return false;
    return true;
}

struct Probes {
    std::uint32_t at[3];
    int n;
    explicit Probes(const Strip &s) : at{0, s.corners / 2, s.corners - 1}, n(s.corners > 2 ? 3 : s.corners > 1 ? 2 : 1) {}
};
bool same_places(const Strip &s, const Corner *c, const Corner *d, const Probes &probe) {  // on the texture
    if (!s.textured) return true;
    for (int i = 0; i < probe.n; ++i) {
        const Corner &p = c[probe.at[i]], &q = d[probe.at[i]];
        const float u = p.s / p.q, v = p.t / p.q, du = std::fabs(u - q.s / q.q), dv = std::fabs(v - q.t / q.q);
        if (!(du < 1e-3f * (1.0f + std::fabs(u))) || !(dv < 1e-3f * (1.0f + std::fabs(v)))) return false;
    }
    return true;
}

// How far strip `b` of the picture before is from where the camera alone would have strip `s`, dots; over 1e8: it is another one.
float apart(const Take &now, const Strip &s, const Take &before, const Strip &b, const Four *guess, const Probes &probe) {
    if (b.taken || b.who || !alike(s, b)) return 1e9f;
    const Corner *const c = now.corners.data() + s.first, *const d = before.corners.data() + b.first;
    if (!same_places(s, c, d, probe)) return 1e9f;
    float far = 0, off[3][2] = {};
    for (int i = 0; i < probe.n; ++i) {
        const Corner &p = c[probe.at[i]], &q = d[probe.at[i]];
        const float x = static_cast<float>(q.x) * 0.0625f, y = static_cast<float>(q.y) * 0.0625f;
        // far away many pieces with the same picture lie close together on the screen, one behind the other
        if (s.land && guess && std::fabs(guess[i][3] - q.w) > 0.01f * q.w + 10.0f) return 1e9f;
        const float gx = guess ? guess[i][0] : static_cast<float>(p.x) * 0.0625f, gy = guess ? guess[i][1] : static_cast<float>(p.y) * 0.0625f;
        far = std::max(far, std::max(std::fabs(x - gx), std::fabs(y - gy)));
        off[i][0] = x - gx, off[i][1] = y - gy;
    }
    if (far > 15.0f && !same_hue(s.colour, b.colour)) return 1e9f;
    if (s.tile && far > 0.5f) {  // it may drift, not become another one: about as large and as far away as it was
        float size = 0, change = 0;
        for (int i = 1; i < probe.n; ++i)
            for (int a = 0; a < 2; ++a) {
                const auto at = [&](const Corner *q, int j) { return static_cast<float>(a ? q[probe.at[j]].y : q[probe.at[j]].x) * 0.0625f; };
                size = std::max(size, std::max(std::fabs(at(c, i) - at(c, 0)), std::fabs(at(d, i) - at(d, 0))));
                change = std::max(change, std::fabs(off[i][a] - off[0][a]));
            }
        const double z = c[0].z, y = d[0].z;
        if (change > 2.0f + 0.3f * size || std::fabs(z - y) > 0.3 * std::max(z, y) + 16) return 1e9f;
    }
    return far;
}

// Many flat pieces in one strip: the marks of the small map, one for each squad. They need not be in the same order as in the picture before: the game exchanges two of them, or gives
// the place of one that is gone to another. Halfway between the two places there is nothing, and there both were drawn. And the glow round a commander's mark grows, fades out and begins
// small and bright again, every three seconds: halfway it was large AND bright, a blot for one picture (flickering marks, up to 1.31.1). Each
// piece that leaps while most of the strip rests is only shown at its new place, as a flat strip of its own is; one that was on its way already moves on.
void leaps(Take &now, const Strip &s, const Take &before, const Strip &b) {
    if ((s.prim & 7u) != 6 || s.corners < 4 || s.depth) return;
    const Corner *const c = now.corners.data() + s.first, *const d = before.corners.data() + b.first;
    const auto went = [&](std::uint32_t i, int a) { return (static_cast<float>(a ? c[i].y : c[i].x) - static_cast<float>(a ? d[i].y : d[i].x)) * 0.0625f; };
    const auto far = [&](std::uint32_t i) { return std::max({std::fabs(went(i, 0)), std::fabs(went(i, 1)), std::fabs(went(i + 1, 0)), std::fabs(went(i + 1, 1))}) > 3.0f; };
    std::uint32_t moved = 0;
    for (std::uint32_t i = 0; i + 1 < s.corners; i += 2) moved += far(i);
    if (!moved || moved * 4 > s.corners) return;  // a page or a panel on its way
    for (std::uint32_t i = 0; i + 1 < s.corners; i += 2) {
        if (!far(i)) continue;
        const float way[2] = {went(i, 0), went(i, 1)};
        float last[2] = {};
        const auto l = std::lower_bound(before.leaps.begin(), before.leaps.end(), b.first + i, [](const Leap &x, std::uint32_t at) { return x.corner < at; });
        if (l != before.leaps.end() && l->corner == b.first + i) last[0] = l->went[0], last[1] = l->went[1];
        else if (b.moves) {
            const Four &f = before.from[b.first + i];
            last[0] = static_cast<float>(d[i].x) * 0.0625f - f[0], last[1] = static_cast<float>(d[i].y) * 0.0625f - f[1];
        }
        if (std::fabs(way[0] - last[0]) <= 2.0f + 0.6f * std::fabs(way[0]) && std::fabs(way[1] - last[1]) <= 2.0f + 0.6f * std::fabs(way[1])) continue;
        now.leaps.push_back({s.first + i, {way[0], way[1]}});
        now.from[s.first + i] = full(c[i]), now.from[s.first + i + 1] = full(c[i + 1]);
    }
}

Found compare(Take &now, Take *before) {
    Found f;
    const std::uint64_t began = now_ns();
    now.from.resize(now.corners.size());
    now.leaps.clear();
    now.moving = 0;
    if (!before) {
        for (Strip &s : now.strips) s.moves = 0, s.how = kNone;
        return f;
    }
    compare_cameras(now, *before);
    std::int32_t expected = 0;
    // whose strips these are in the picture before
    std::uint32_t who = 0, seen_to = 0;
    const Group *same = nullptr;
    std::uint32_t walk = 0;
    bool cut = false, checked = false;
    const auto end = [&](Strip &s, How how, bool moves) { s.how = how, s.moves = moves, ++f.how[how], now.moving += moves; };
    for (std::uint32_t number = 0; number < now.strips.size(); ++number) {
        Strip &s = now.strips[number];
        s.moves = 0, s.how = kNone;
        // the copy to the screen is no part of the picture; for the menus it lies half a line lower at every other one
        if (s.frame == 0 && s.textured && (s.tex & 0x3FFFu) == kBack) { end(s, kStill, false); continue; }
        const Camera *const cam = s.camera >= 0 ? &now.cameras[static_cast<std::size_t>(s.camera)] : nullptr;
        if (cam && !cam->good) { end(s, kCut, false); continue; }
        const Corner *const c = now.corners.data() + s.first;
        Four *const from = now.from.data() + s.first;
        const Probes probe(s);
        Four guess[3];
        bool seen = cam != nullptr;
        for (int i = 0; i < probe.n && seen; ++i) {
            const Four g = go_back(cam->back, c[probe.at[i]]);
            if (!(c[probe.at[i]].w > 0) || !(g[3] > 1e-6f)) seen = false;
            else guess[i] = g / g[3], guess[i][3] = g[3];
        }
        const auto goes = [&](const Corner *d, How how) {  // from there to here
            bool still = true, sound = true;
            for (std::uint32_t i = 0; i < s.corners; ++i) {
                still &= c[i].x == d[i].x && c[i].y == d[i].y && c[i].z == d[i].z;
                sound &= c[i].w > 0 && d[i].w > 0;
                from[i] = full(d[i]);
            }
            if (still) end(s, kStill, false);
            else if (sound) end(s, how, true);
            return still || sound;
        };
        const auto stands = [&] {
            if (!cam) return end(s, kLost, false);
            // A piece of land that goes on under the camera has corners behind it (the game leaves out the triangles with them). They stay, all others move. Up to 1.26.2 the
            // whole piece stayed then, and a hair of sky shone through between it and the one beside it (a player's clip, 2026-12-31)
            bool sound = false;
            for (std::uint32_t i = 0; i < s.corners; ++i) {
                from[i] = c[i].w > 0 ? go_back(cam->back, c[i]) : Four{0, 0, 0, 0};
                if (from[i][3] > 1e-6f) sound = true;
                else from[i] = Four{0, 0, 0, 0};
            }
            end(s, sound ? kStand : kGone, sound);
        };
        if (s.who) {
            if (s.who != who || number != seen_to) {  // the next one's
                who = s.who, checked = cut = false, same = nullptr;
                const auto less = [](const Group &g, std::uint32_t w) { return g.who < w; };
                const auto mine = std::lower_bound(now.people.begin(), now.people.end(), who, less);
                auto theirs = std::lower_bound(before->people.begin(), before->people.end(), who, less);
                for (auto m = mine; m != now.people.end() && m->who == who && m->from != number; ++m)  // (somebody is there once for each view)
                    if (theirs != before->people.end()) ++theirs;
                if (theirs != before->people.end() && theirs->who == who) same = &*theirs, walk = same->from;
            }
            seen_to = number + 1;
            const Strip *found = nullptr;
            if (same)
                for (std::uint32_t j = walk, tries = 0; j < same->to && tries < 24; ++j, ++tries) {
                    const Strip &b = before->strips[j];
                    if (!alike(s, b) || !same_places(s, c, before->corners.data() + b.first, probe)) continue;
                    found = &b, walk = j + 1;
                    break;
                }
            if (found) {
                const Corner *const d = before->corners.data() + found->first;
                if (!checked && seen) {  // somebody else in the same place of the list, or put elsewhere by the game: no way there
                    checked = true;
                    const Four a = go_back(cam->back, c[probe.at[0]]), b = full(d[probe.at[0]]), g = a - b;
                    const double x = (g[0] - g[3] * a[0] / a[3]) / cam->scale_x, y = (g[1] - g[3] * a[1] / a[3]) / cam->scale_y;
                    cut = !(x * x + y * y + static_cast<double>(g[3]) * g[3] < kReach * kReach);
                }
                if (cut) { end(s, kJump, false); continue; }
                if (goes(d, kPerson)) continue;
            }
            if (cut) end(s, kJump, false);
            else stands();
            continue;
        }
        const Four *const by = seen ? guess : nullptr;
        // the scenery stands: what is further away than this is another piece with the same picture on it. What comes after the people moves; and what followed
        // the same part as last time is the same one, however far it went.
        const float near = !cam ? 2.0f : s.land ? 0.6f : 3.0f, reach = !cam ? 24.0f : s.land ? 3.0f : 40.0f;
        const float reach_next = !cam ? 60.0f : s.land ? 3.0f : s.tile ? 40.0f : std::clamp(static_cast<float>(kReach * cam->scale_x / std::max(1.0f, c[probe.at[1 % probe.n]].w)), 30.0f, 640.0f);
        std::int32_t best = -1;
        float far = 1e9f;
        while (expected < static_cast<std::int32_t>(before->strips.size()) && before->strips[static_cast<std::size_t>(expected)].who) ++expected;
        if (expected < static_cast<std::int32_t>(before->strips.size())) {
            far = apart(now, s, *before, before->strips[static_cast<std::size_t>(expected)], by, probe);
            if (far < reach_next) best = expected;
            else far = 1e9f;
        }
        if (far > near) {
            // (one behind the other, the two sides of a spear's shaft look the same: in a fast swing only a much better fit is a better one)
            const float next = best >= 0 && !s.tile ? 0.5f * far : 1e9f;
            int tries = 0;
            for (std::int32_t j = before->head[key_of(s)]; j >= 0 && tries < 300; j = before->strips[static_cast<std::size_t>(j)].next, ++tries) {
                if (j == expected) continue;
                const float d = apart(now, s, *before, before->strips[static_cast<std::size_t>(j)], by, probe);
                if (d < reach && d < next && d + 2.0f < far) far = d, best = j;
            }
        }
        if (best >= 0) {
            Strip &b = before->strips[static_cast<std::size_t>(best)];
            const bool in_order = best == expected;
            b.taken = true, expected = best + 1;
            // What stands on the land goes with the camera and nothing else, also where last time's places are known: two pieces side by side share corners,
            // and one of them may have been cut anew at the edge and not be found. Else dots of what is behind shine through between them.
            if (s.land && far <= near && cam->moved) { stands(); continue; }
            const Corner *const d = before->corners.data() + b.first;
            s.went[0] = (static_cast<float>(c[0].x) - static_cast<float>(d[0].x)) * 0.0625f, s.went[1] = (static_cast<float>(c[0].y) - static_cast<float>(d[0].y)) * 0.0625f;
            // flat things (menus, gauges, sparks): one that was already on its way moves on; one that jumps from rest is only shown at its new place
            if (!cam && far > 3.0f && (std::fabs(s.went[0] - b.went[0]) > 2.0f + 0.6f * std::fabs(s.went[0]) || std::fabs(s.went[1] - b.went[1]) > 2.0f + 0.6f * std::fabs(s.went[1]))) {
                end(s, kJump, false);
                continue;
            }
            if (goes(d, in_order ? kOrder : kNear)) {
                if (!cam && s.moves) leaps(now, s, *before, b);
                continue;
            }
        } else if (expected < static_cast<std::int32_t>(before->strips.size()) && alike(s, before->strips[static_cast<std::size_t>(expected)])) {
            ++expected;  // it was this one's turn: the next has its own
        }
        stands();
    }
    f.ms = static_cast<double>(now_ns() - began) / 1e6;
    return f;
}

// ---- putting the corners where they are at part `t` of the way (1: the game's own)
void put_corner(std::uint8_t *p, const Layout &l, const Layout::Place &w, std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    if (l.flg == 0) {
        store(p + w.xyz, x), store(p + w.xyz + 4, y);
        store(p + w.xyz + 8, w.fog ? z << 4 | (load<std::uint32_t>(p + w.xyz + 8) & 0xF000000Fu) : z);
    } else {
        store(p + w.xyz, x | y << 16);
        store(p + w.xyz + 4, w.fog ? z | (load<std::uint32_t>(p + w.xyz + 4) & 0xFF000000u) : z);
    }
}
void own_place(Take &k, const Strip &s) {
    const Layout &l = *s.shape;
    const Corner *c = k.corners.data() + s.first;
    std::uint8_t *p = k.bytes.get() + s.at;
    const bool st = s.depth;  // (else the places on the texture are not divided by anything)
    for (std::uint32_t i = 0; i < s.corners; i += static_cast<std::uint32_t>(l.corners), p += l.bytes)
        for (int j = 0; j < l.corners; ++j, ++c) {
            put_corner(p, l, l.at[j], c->x, c->y, c->z);
            if (st) store(p + l.at[j].st, c->s), store(p + l.at[j].st + 4, c->t), store(p + l.at[j].st + 8, c->q);
        }
}
void place(Take &k, const Strip &s, float t) {
    if (!s.moves) return;
    if (t >= 1.0f) return own_place(k, s);
    const Layout &l = *s.shape;
    const Corner *c = k.corners.data() + s.first;
    const Four *from = k.from.data() + s.first;
    std::uint8_t *p = k.bytes.get() + s.at;
    const bool st = s.depth;  // (else the places on the texture are not divided by anything)
    for (std::uint32_t i = 0; i < s.corners; i += static_cast<std::uint32_t>(l.corners), p += l.bytes)
        for (int j = 0; j < l.corners; ++j, ++c, ++from) {
            if (s.how == kStand && !((*from)[3] > 0)) {  // behind the camera
                put_corner(p, l, l.at[j], c->x, c->y, c->z);
                if (st) store(p + l.at[j].st, c->s), store(p + l.at[j].st + 4, c->t), store(p + l.at[j].st + 8, c->q);
                continue;
            }
            const Four to = full(*c), way = *from + (to - *from) * t;
            const float q = 1.0f / way[3];
            float x = way[0] * q * 16.0f + 0.5f, y = way[1] * q * 16.0f + 0.5f;
            const float z = way[2] * q + 0.5f;
            // (beyond what the number can hold, far outside the picture: at its end then. The piece beside it has the same corner and does the same)
            if (s.how == kStand && way[3] > 1e-6f) x = std::clamp(x, 0.0f, 65535.0f), y = std::clamp(y, 0.0f, 65535.0f);
            if (!(way[3] > 1e-6f) || !(x >= 0.0f && x < 65536.0f && y >= 0.0f && y < 65536.0f && z >= 0.0f && z < 4294967040.0f)) return own_place(k, s);  // part of it is behind the camera by then
            put_corner(p, l, l.at[j], static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), static_cast<std::uint32_t>(z));
            if (st) {
                const float r = c->w * q;
                store(p + l.at[j].st, c->s * r), store(p + l.at[j].st + 4, c->t * r), store(p + l.at[j].st + 8, q);
            }
        }
}

// ---- drawing it
struct Registers {
    State state;
    Transfer transfer;
    std::uint8_t carry[4];
    std::size_t carried;
    gif::Readers readers;
};
void keep_registers(Registers &r) {
    r.state = g_state, r.transfer = g_transfer, r.carried = g_carried;
    std::memcpy(r.carry, g_carry, sizeof r.carry);
    gif::readers(r.readers, true);
}
void put_registers(Registers &r) {
    g_state = r.state, g_transfer = r.transfer, g_carried = r.carried;
    std::memcpy(g_carry, r.carry, sizeof r.carry);
    gif::readers(r.readers, false);
    ++g_setup_generation;
}

const Take *g_drawing = nullptr;       // of a picture in between: the camera goes with it
float g_drawing_part = 1.0f;

// At part `t` of the way. `again`: it has been drawn before, at another moment
void work_through(Take &k, float t, bool again) {
    const bool move = t < 1.0f || k.placed;
    if (move)
        for (const Strip &s : k.strips) place(k, s, t);
    k.placed = t < 1.0f;
    g_drawing = &k, g_drawing_part = t;
    for (Message &m : k.messages) {
        switch (m.type) {
        case queue::kGif:
            if (m.arg0 & gif::kTogether) {
                // where the flat shapes of a 16:9 picture go is asked once, with the game's own places
                if (!again) {
                    if (k.kept_used == k.kept.size()) k.kept.emplace_back();
                    m.kept = static_cast<std::int32_t>(k.kept_used++);
                    if (k.placed)
                        for (std::uint32_t i = m.strips; i < m.strips_to; ++i) place(k, k.strips[i], 1.0f);
                    gif::together_places(k.bytes.get() + m.at, m.arg1, k.kept[static_cast<std::size_t>(m.kept)]);
                    if (k.placed)
                        for (std::uint32_t i = m.strips; i < m.strips_to; ++i) place(k, k.strips[i], t);
                }
                gif::together_draw(k.bytes.get() + m.at, m.arg1, k.kept[static_cast<std::size_t>(m.kept)]);
            } else {
                gif::render(static_cast<int>(m.arg0), k.bytes.get() + m.at, m.arg1);
            }
            break;
        case queue::kGifReset: gif::render_reset(); break;
        case queue::kVblank:
            trace::frame_start(m.arg0);
#ifdef PS2_GPU
            if (gpu_on()) gpu::flush();
#endif
            break;
        default: break;
        }
    }
    g_drawing = nullptr, g_drawing_part = 1.0f;
}

// Where a picture lays the one before over itself, that has to be the game's own last one each time, or its trails would fade the faster the more
// pictures there are. So that one is put where the game takes it from, and what the screen is to show now is put back afterwards.
void work_off(Take &k, float t, bool again) {
#ifdef PS2_GPU
    constexpr std::uint32_t kPicture = kBack * 256;
    static const bool keep = os::env("PS2_BETWEEN_KEEP") != "0";  // tests
    // Not for a picture with all 448 lines (menus): the screen shows a half picture of it, made by the copy. The whole one put there stood twice as tall
    // at every second picture (the stage select of Musou Mode, up to 1.18: its hidden shapes without a texture look like a picture laid over another).
    if (keep && k.looks_back && k.copies_first && !k.all_lines && gpu_on() && !cpu_raster()) {
        if (!again) {
            gpu::keep_memory(0, kPicture, kPicture);
            return work_through(k, t, false);
        }
        gpu::keep_memory(1, kPicture, kPicture);
        const bool put = gpu::put_memory(0, kPicture, kPicture);
        work_through(k, t, true);
        if (put) gpu::put_memory(1, 0, kPicture);
        return;
    }
#endif
    work_through(k, t, again);
}

// Reading along and `compare` run on a thread of their own, one job after the other, while the drawing thread goes on. (Up to 1.27 the drawing thread read along itself: 5 to 7 ms of its 16.7
// in a large battle, so not one picture more would fit, and with high settings the game itself fell from 58 to 38 pictures.)
class Beside {
public:
    std::uint64_t start(std::function<void()> work) {
        {
            const std::lock_guard<std::mutex> hold(lock_);
            work_.push_back(std::move(work)), ++given_;
        }
        if (!running_) running_ = true, std::thread([this] { run(); }).detach();
        else come_.notify_one();
        return given_;
    }
    void wait(std::uint64_t job) {
        std::unique_lock<std::mutex> hold(lock_);
        gone_.wait(hold, [this, job] { return done_ >= job; });
    }
    void wait() { wait(given_); }
    bool idle() {
        const std::lock_guard<std::mutex> hold(lock_);
        return done_ == given_;
    }

private:
    void run() {
        std::unique_lock<std::mutex> hold(lock_);
        for (;;) {
            come_.wait(hold, [this] { return !work_.empty(); });
            const std::function<void()> work = std::move(work_.front());
            work_.pop_front();
            hold.unlock();
            work();
            hold.lock();
            ++done_;
            gone_.notify_all();
        }
    }
    std::mutex lock_;
    std::condition_variable come_, gone_;
    std::deque<std::function<void()>> work_;
    std::uint64_t given_ = 0, done_ = 0;  // `given_` changes on the drawing thread alone
    bool running_ = false;
} &g_beside = *new Beside;  // never torn down: its thread may still wait as the program ends

// ---- the pictures and their moments
struct Tween {
    std::unique_ptr<Take> filling, coming, playing, before;  // on its way in; being compared; on the screen; the last one done with
    std::deque<std::unique_ptr<Take>> ready;                 // whole, but not begun
    std::vector<std::unique_ptr<Take>> spare;
    bool asked = false;      // `compare` was started for `coming`, and leaves what it found here
    std::uint64_t job = 0;   // which job of g_beside that is
    struct Read { std::uint32_t path, qwc; std::size_t at; };  // qwc ~0: the readers begin anew
    std::vector<Read> reading;       // of `filling`, not given to g_beside yet
    std::size_t reading_bytes = 0;
    Found found;
    Registers registers;
    bool at_start = true;    // the last message worked off was a "present": only there it may begin
    bool old_way = false;    // the rest of this frame goes the old way
    int count = 1, at = 0;   // the pictures of `playing`, the next of them
    float part[ps2::between::kMostPictures] = {};
    std::uint64_t moment[ps2::between::kMostPictures] = {};
    bool drawn = false;      // the next one is drawn and waits for its moment
    // times, ns
    double lag = 0;          // from the start of a frame to its first picture
    double frame = 0, each = 2e6;  // this thread's work for a frame, however many pictures; for each of them
    double needs[120] = {};
    unsigned need_at = 0, frames = 0;
    std::uint64_t spent = 0, spent_playing = 0, next_refresh = 0;
    // How many pictures a frame get: as many as fit into its time, in steps of a quarter (75, 90, 105 ... a second), decided anew in every frame
    double fits = 0;          // what is given now; 0: not known yet
    double limit = 8;         // no more than this: less each time it fell behind all the same (the game must never wait for these pictures), then more again within a second or two
    double turn = 0;          // which of the possible moments get one: this much is saved up
    double early = 0;         // ns, see plan()
    unsigned calm = 0;        // frames in a row in which more would have fitted
    unsigned fell_behind = 0; // for the log
    double shows = 0, apart[2] = {1e18, -1e18};  // which moment of the game the picture shows that goes out next; and how far that is from when it goes out, the least and the most
    // Less than half a picture more fits for a second (one now and then would only make it uneven): keeping and comparing would only take time away from the game's own pictures, so it rests, and the frames go the old way until there is room again
    bool resting = false;
    unsigned tight = 0;       // frames in a row in which nothing fitted, or while it rests: in which something would
    double plain = 0;         // ns this thread works for a frame while it rests
    std::uint64_t plain_now = 0;
    // for the log
    Found sums;
    unsigned takes = 0, shown = 0, late = 0;
    std::uint64_t waited = 0;
    double worst = 0;
    std::uint64_t logged = 0;
} g_tween;

bool same_place() {
    static const bool on = os::env("PS2_BETWEEN_SAME") == "1";
    return on;
}
bool log_on() {
    static const bool on = !os::env("PS2_BETWEEN_LOG").empty();
    return on;
}
bool wanted() {
    if (ps2::between::forced()) return true;
#ifdef PS2_GPU
    return ps2::between::g_most.load(std::memory_order_relaxed) > 1 && gpu::has_surface() && !cpu_raster();
#else
    return false;
#endif
}

std::unique_ptr<Take> new_take() {
    Tween &g = g_tween;
    if (g.spare.empty()) return std::make_unique<Take>();
    std::unique_ptr<Take> t = std::move(g.spare.back());
    g.spare.pop_back();
    t->clear();
    return t;
}
void done_with(std::unique_ptr<Take> &t) {
    if (t && g_tween.spare.size() < 5) g_tween.spare.push_back(std::move(t));
    t.reset();
}

// What has come is read along by g_beside
void hand_over() {
    Tween &g = g_tween;
    if (g.reading.empty()) return;
    g_beside.start([k = g.filling.get(), reads = std::move(g.reading)] {
        for (const Tween::Read &m : reads) {
            if (m.qwc == ~0u) {
                for (Reader &r : g_readers) r = {};
                continue;
            }
            const std::uint32_t first = static_cast<std::uint32_t>(k->strips.size());
            read_along(*k, m.path, m.at, m.qwc);
            k->reads.push_back({first, static_cast<std::uint32_t>(k->strips.size())});
        }
    });
    g.reading = {}, g.reading.reserve(256), g.reading_bytes = 0;
}

// False: the message at hand cannot be kept.
bool take_in() {
    Tween &g = g_tween;
    queue::Header h;
    const std::uint8_t *payload = nullptr;
    if (!queue::render().peek(h, payload)) return true;
    const std::uint64_t from = now_ns();
    bool all = true;
    while (all && queue::render().peek(h, payload)) {
        trip::serve_all();
        if (!g.filling) g.filling = new_take();
        Take &k = *g.filling;
        switch (h.type) {
        case queue::kGif: {
            if (!k.fits(h.bytes)) hand_over(), g_beside.wait();  // it moves: nobody may read there now
            const std::size_t at = k.keep(payload, h.bytes);
            k.messages.push_back({h.type, h.bytes, h.arg0, h.arg1, at, 0, 0, -1});
            g.reading.push_back({h.arg0, h.arg1, at});
            if ((g.reading_bytes += h.bytes) > (std::size_t{512} << 10)) hand_over();
            break;
        }
        case queue::kGifReset:
            g.reading.push_back({0, ~0u, 0});
            [[fallthrough]];
        case queue::kVblank: k.messages.push_back({h.type, h.bytes, h.arg0, h.arg1, 0, 0, 0, -1}); break;
        case queue::kPresent:
            std::memcpy(&k.regs, payload, sizeof k.regs);
            std::memcpy(&k.started, payload + sizeof k.regs, sizeof k.started);
            k.number = h.arg0;
            hand_over();
            g_beside.start([&k] { whole(k); });
            g.ready.push_back(std::move(g.filling));
            break;
        default: all = false; continue;
        }
        queue::render().pop(h);
    }
    g.spent += now_ns() - from;
    return all;
}

#ifdef PS2_COUNTS
extern "C" int __llvm_profile_write_file(void);  // the counting build of pgo.sh: a run with threads ends without writing its counts
extern "C" void __llvm_profile_reset_counters(void);
#endif
unsigned g_looked_back = 0;            // for the log
const double kMostLag = [] { const std::string v = os::env("PS2_BETWEEN_LAG"); return v.empty() ? 1.6 : std::atof(v.c_str()); }();  // frames from the start of one to its first picture: the third one waiting would hold the game up
template <class Show> void show(Take &k, bool last, const Show &on_present) {
    Tween &g = g_tween;
    g_present_frame = k.number;
    ps2::between::g_part = last ? 0 : g.at + 1;
    DisplayRegs regs = k.regs;
    // What the screen gets is the one drawn before this. The game takes every second picture half a line lower, for the TV, and the window puts it
    // back: from the second one of a frame on that is this frame's own, made for the next half
    if (g.at && k.copies_first && !k.all_lines) regs.odd_field ^= 1u;
    on_present(regs);
    ps2::between::g_part = 0;
    g_looked_back += k.looks_back;
    if (!last) return;
#ifdef PS2_COUNTS
    if (static unsigned shown = 0; ++shown % 400 == 0) __llvm_profile_write_file(), __llvm_profile_reset_counters();  // (each one is put behind the one before)
#endif
    g_presented.fetch_add(1);
    queue::notify(g_presented);
}

// Everything kept is worked off as the game sent it; from here on this frame goes the old way.
template <class Show> void settle(const Show &on_present) {
    Tween &g = g_tween;
    hand_over(), g_beside.wait(), g.asked = false;
    if (g.filling) told(*g.filling);
    const auto plain = [&](std::unique_ptr<Take> &k, bool again) {
        if (again) put_registers(g.registers);
        work_off(*k, 1.0f, again);
        show(*k, true, on_present);
        done_with(k);
    };
    if (g.playing) {
        if (g.drawn && g.at + 1 == g.count) show(*g.playing, true, on_present), done_with(g.playing);
        else plain(g.playing, g.at > 0 || g.drawn);
    }
    if (g.coming) plain(g.coming, false);
    for (auto &k : g.ready) plain(k, false);
    g.ready.clear();
    g.at_start = !g.filling;
    if (g.filling) work_off(*g.filling, 1.0f, false), done_with(g.filling);
    done_with(g.before);
    g.drawn = false;
    g.spent = 0, g.frames = 0;
    for (Reader &r : g_readers) r = {};
    g_who = 0;
    ps2::between::g_rate.store(0, std::memory_order_relaxed);
}

// ---- how many pictures, and when
struct Clock {
    bool waits = false, known = false, follows = false;
    std::uint64_t vblank = 0, refresh = 0;
    double step = 0, hz = 0;
};
// A new cost against the ones before: one long picture (something loads, a new program) is no reason to show fewer, a crowd counts within a few pictures
void measured(double &cost, double ns) { cost += (std::min(ns, cost * 3 + 1e6) - cost) * 0.12; }

// Which refreshes get a picture: `each` is saved up for every one, a whole one is spent. How many go by after this one until the next
int until_next(double turn, double each) {
    int n = 0;
    do turn += each, ++n;
    while (turn < 1.0 - 1e-6 && n < 64);
    return n;
}

// Up to 1.26.2 one picture in five that came late took a whole step away (240, 120, 80, 60) for 5 to 40 seconds, whatever it had been late for, and the
// number jumped (a player's clip, 2026-12-31; the owner: it should stay as high as possible and not force itself down). Now only this thread's own work
// counts, and what fits is shown.
double how_many(double most, double step) {
    Tween &g = g_tween;
    const double room = std::clamp(std::min((0.98 * step - g.frame) / std::max(g.each, 1e4), g.limit), 1.0, most);
    const auto steps = [most](double v) { return v >= most - 1e-6 ? most : std::floor(v * 4 + 1e-6) / 4; };
    if (!(g.fits > 0) || g.fits > most) g.fits = steps(room), g.calm = 0;
    if (room < g.fits - 0.05) g.fits = steps(room), g.calm = 0;  // fewer at once
    else if (steps(room) > g.fits && (room >= most || room > g.fits + 0.33)) {
        if (++g.calm > 15) g.fits = steps(room), g.calm = 0;  // more after a quarter of a second
    } else g.calm = 0;
    return g.fits;
}

// How many pictures this one gets, where each stands and when it is shown.
void plan(Take &k) {
    Tween &g = g_tween;
    const std::uint64_t now = now_ns();
    g.at = 0, g.count = 1, g.drawn = false, g.part[0] = 1.0f, g.moment[0] = 0;
    if (ps2::between::g_anew.exchange(false, std::memory_order_relaxed)) g.frames = 0;
    if (!g.frames++) {  // it begins (again): after a pause with what was right before it
        g.lag = 0, g.calm = 0, g.need_at = 0, g.next_refresh = 0;
        std::fill(std::begin(g.needs), std::end(g.needs), 0.0);
    } else {
        measured(g.frame, static_cast<double>(g.spent));
        g.tight = !ps2::between::forced() && k.moving && 0.98 * ps2::between::kStep - g.frame < 1.5 * g.each ? g.tight + 1 : 0;
        g.limit = std::min<double>(ps2::between::kMostPictures, g.limit * 1.008);
    }
    g.spent = 0;
    if (const int n = ps2::between::forced()) {
        g.count = k.once || !k.moving ? 1 : n;
        if (same_place() && !k.once) g.count = n;
        for (int i = 0; i < g.count; ++i) g.part[i] = static_cast<float>(i + 1) / static_cast<float>(g.count), g.moment[i] = 0;
        return;
    }
    if (!g.ready.empty() && (!k.started || static_cast<double>(now) - static_cast<double>(k.started) > g.lag + ps2::between::kStep)) {  // only catch up
        if (g.frames > 60) g.limit = std::max(1.0, std::min(g.limit, g.fits > 0 ? g.fits : g.limit) * 0.8);
        ++g.fell_behind;
        return;
    }
    if (k.once || !k.moving) return;  // a menu at rest, a film, a loading page
    ps2::between::Screen screen;
    {
        const std::lock_guard<std::mutex> hold(ps2::between::g_screen_mutex);
        screen = ps2::between::g_screen;
    }
    Clock c;
    c.waits = ps2::vsync() && !ps2::between::past_screen(), c.hz = screen.hz;
    c.known = c.waits && screen.timing && screen.timing(c.vblank, c.refresh) && c.refresh > 1000000;
    c.follows = c.known && screen.follows;
    static const double pretended = std::atof(os::env("PS2_BETWEEN_SCREEN").c_str());  // for tests: a screen of so many pictures a second that is waited for, whatever stands here
    if (pretended > 1.0) c.waits = c.known = true, c.follows = false, c.hz = pretended, c.refresh = static_cast<std::uint64_t>(1e9 / pretended), c.vblank = 0;
    const double step = c.step = screen.follows ? static_cast<double>(screen.follows) : ps2::between::kStep;
    const double need = static_cast<double>(now) - static_cast<double>(k.started) + g.each + 3e5;
    if (!k.started || need < 0 || need > 4 * step) return;  // nobody keeps time (no speed limit), or a long stop

    // The lag: what all but the slowest two of the last 120 frames needed. More than the game waits for would hold it up.
    g.needs[g.need_at++ % 120] = need;
    double sorted[120];
    std::copy(std::begin(g.needs), std::end(g.needs), sorted);
    std::nth_element(sorted, sorted + 117, sorted + 120);
    const double aim = std::min(sorted[117], kMostLag * step);
    if (aim > g.lag) g.lag = aim;
    else g.lag = std::max(aim, g.lag - 20e3);

    // The moments there are in a frame: the refreshes of a screen that is waited for, else as fine as one likes. Each of them gets a picture or not, as evenly as it goes.
    const int cap = ps2::between::g_most.load(std::memory_order_relaxed);
    const double from = static_cast<double>(k.started) + g.lag, to = from + step;
    if (c.known && !c.follows) {  // the screen's own beat, 144 or 75 a second
        const double refresh = static_cast<double>(c.refresh), slots = step / refresh;
        if (slots <= 1.15) return;
        const double most = std::min(slots, static_cast<double>(cap)), many = how_many(most, step);
        if (many <= 1.0) return;
        // The game shows a picture when it has drawn the next one: what is drawn at one moment is seen from the next one on. So it stands for that one, less the longest there is between two;
        // and it belongs to the frame in which the moment it stands for lies
        const double each = many / slots, longest = k.copies_first ? std::ceil(1.0 / each - 1e-6) * refresh : 0.0;
        double next = static_cast<double>(g.next_refresh);
        const double base = static_cast<double>(c.vblank) + refresh * 0.5;
        if (next <= from || next > from + longest + refresh * 1.5) {  // begins, or lost its place: the first refresh after, half of one early
            next = base + std::ceil((from - base) / refresh + 1e-6) * refresh;
        } else {  // drift between the two clocks
            const double off = (next - base) / refresh;
            next -= (off - std::round(off)) * refresh * 0.1;
        }
        int n = 0;
        while (n < ps2::between::kMostPictures) {
            const int gap = until_next(g.turn, each);
            const double after = next + gap * refresh, stands_for = k.copies_first ? after - longest : next;
            if (stands_for > to) break;
            g.part[n] = static_cast<float>(std::clamp((stands_for - from) / step, 0.01, 1.0)), g.moment[n++] = static_cast<std::uint64_t>(next);
            g.turn = std::clamp(g.turn + gap * each - 1.0, 0.0, 1.0), next = after;
        }
        g.next_refresh = static_cast<std::uint64_t>(next);
        if (n) g.count = n;
        else g.moment[0] = static_cast<std::uint64_t>(to);
        return;
    }
    const int refreshes = c.waits ? (c.hz > 0 ? std::clamp(static_cast<int>(std::lround(c.hz * step / 1e9)), 1, ps2::between::kMostPictures) : 1) : 0;
    const double most = refreshes ? std::min(refreshes, cap) : cap;
    if (most < 2) return;
    const double many = how_many(most, step);
    if (many <= 1.0) return;
    double lag = g.lag;
    if (c.follows) {  // the frames begin a sixteenth of a refresh after one: pictures go out in the middle
        static int steps = 0;  // whole refreshes in `lag`
        const double r = static_cast<double>(c.refresh), first = r * 7 / 16;
        const int least = std::max(0, static_cast<int>(std::ceil((g.lag - first) / r)));
        if (least > steps || g.lag < first + (steps - 1) * r - 3e5) steps = least;
        lag = first + steps * r;
    }
    const int slots = refreshes ? refreshes : 48;  // (2, 3, 4, 6 and 8 go into 48)
    const bool all = many >= most;
    // The picture that stands `part` of the way is shown part * step later than the frame begins, less what can be spared: one slot, and with all that were asked
    // for the time of one picture. It moves from one to the other slowly, else the change itself would be seen
    const double spare = step / (!refreshes && all ? most : slots);
    if (refreshes || !(g.early > 0)) g.early = spare;
    else g.early += std::clamp(spare - g.early, -2e5, 2e5);
    if (all && slots % static_cast<int>(most) == 0) g.turn = 0.0;  // (all alike, the last one the game's own)
    int n = 0;
    for (int i = 0; i < slots && n < ps2::between::kMostPictures; ++i) {
        g.turn += many / slots;
        if (g.turn < 1.0 - 1e-6) continue;
        g.turn = std::clamp(g.turn - 1.0, 0.0, 1.0);
        const double part = (i + 1.0) / slots, less = refreshes && k.copies_first ? (until_next(g.turn, many / slots) - std::ceil(slots / many - 1e-6)) / slots : 0.0;  // (as above)
        g.part[n] = static_cast<float>(std::clamp(part + less, 0.01, 1.0)), g.moment[n++] = k.started + static_cast<std::uint64_t>(std::max(lag, lag + step * part - g.early));
    }
    if (n) g.count = n;
}

void report() {
    Tween &g = g_tween;
    const std::uint64_t now = now_ns();
    if (!g.logged) g.logged = now;
    const double seconds = static_cast<double>(now - g.logged) / 1e9;
    if (seconds < 1.0) return;
    ps2::between::g_rate.store(static_cast<int>(g.shown / seconds + 0.5), std::memory_order_relaxed);
    if (log_on() && g.takes) {
        std::fprintf(stderr, "[between] %.0f pictures a second of %.0f; a frame:", g.shown / seconds, g.takes / seconds);
        for (int i = 1; i < 10; ++i)
            if (g.sums.how[i]) std::fprintf(stderr, " %s %.1f", kHows[i], static_cast<double>(g.sums.how[i]) / g.takes);
        std::fprintf(stderr, "; to find them %.2f ms, waited %.2f ms, a frame %.2f ms, a picture %.2f ms, lag %.1f ms, late %u, worst %.2f ms, fits %.2f, at most %.2f, fell behind %u, uneven by %.2f ms, pictures over the one before %u\n", g.sums.ms / g.takes, static_cast<double>(g.waited) / 1e6 / g.takes, g.frame / 1e6, g.each / 1e6, g.lag / 1e6, g.late, g.worst / 1e6, g.fits, g.limit, g.fell_behind, std::max(0.0, g.apart[1] - g.apart[0]) / 1e6, g_looked_back);
        g_looked_back = 0;
    }
    g.sums = {}, g.waited = 0, g.takes = g.shown = g.late = g.fell_behind = 0, g.apart[0] = 1e18, g.apart[1] = -1e18, g.worst = 0, g.logged = now;
}

void list(const Take &k) {
    static const std::string asked = os::env("PS2_BETWEEN_LIST");
    static const std::uint32_t from = static_cast<std::uint32_t>(std::atoi(asked.c_str()));
    if (asked.empty() || k.number < from || k.number > from + 1) return;
    const std::size_t colon = asked.find(':');
    std::FILE *f = os::open((colon == std::string::npos ? "strips.txt" : asked.substr(colon + 1)).c_str(), k.number == from ? "w" : "a");
    if (!f) return;
    std::fprintf(f, "picture %u: %zu messages, %zu strips, %zu corners, %zu cameras, %zu people, odd %u, shown page %u and %u\n", k.number, k.messages.size(), k.strips.size(), k.corners.size(), k.cameras.size(), k.people.size(),
                 static_cast<unsigned>(k.regs.odd_field), static_cast<unsigned>(k.regs.dispfb[0] & 0x1FFu), static_cast<unsigned>(k.regs.dispfb[1] & 0x1FFu));
    for (const Camera &c : k.cameras) std::fprintf(f, "camera of view %u before strip %u, scissor %X, good %d, scale %.1f %.1f\n", c.view, c.at_strip, c.scissor, c.good, c.scale_x, c.scale_y);
    static const std::string place = os::env("PS2_BETWEEN_NEAR") + '\0';
    const std::size_t comma = place.find(',');
    const float at[2] = {static_cast<float>(std::atof(place.c_str())), comma == std::string::npos ? 0.0f : static_cast<float>(std::atof(place.c_str() + comma + 1))};
    std::size_t m = 0;
    for (std::size_t i = 0; i < k.strips.size(); ++i) {
        const Strip &s = k.strips[i];
        for (; m < k.messages.size() && k.messages[m].strips_to <= i; ++m) {}
        const Corner &c = k.corners[s.first];
        const Four b = s.moves ? k.from[s.first] : Four{0, 0, 0, 1};
        std::fprintf(f, "%5zu %-5s path %X who %08X cam %2d %s page %3u sc %08X prim %03X tex %04X.%04X corners %3u at %7.1f %7.1f z %8u w %9.2f <- %7.1f %7.1f w %9.2f %s%s%s\n", i, kHows[s.how], m < k.messages.size() ? k.messages[m].arg0 : 0u, s.who, s.camera, s.land ? "land " : "after",
                     s.frame, s.scissor, s.prim, s.tex & 0x3FFFu, s.tex >> 14, s.corners, c.x / 16.0, c.y / 16.0, c.z, c.w, b[0] / b[3], b[1] / b[3], b[3], s.tile ? "tile " : "", s.depth ? "depth" : "", s.by_depth ? "bydepth" : "");
        if (!place[0]) continue;  // PS2_BETWEEN_NEAR=<x>,<y>, dots of the 640 x 224: every corner of what is around that place
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        for (std::uint32_t j = 0; j < s.corners; ++j)
            for (int a = 0; a < 2; ++a) {
                const float v = static_cast<float>(a ? (&c)[j].y : (&c)[j].x) / 16.0f - (a ? 1936.0f : 1728.0f);
                lo[a] = std::min(lo[a], v), hi[a] = std::max(hi[a], v);
            }
        if (lo[0] > at[0] + 3 || hi[0] < at[0] - 3 || lo[1] > at[1] + 3 || hi[1] < at[1] - 3) continue;
        for (std::uint32_t j = 0; j < s.corners; ++j) {
            const Corner &d = (&c)[j];
            const Four e = s.moves ? k.from[s.first + j] : Four{0, 0, 0, 1};
            std::fprintf(f, "      corner %2u at %8.2f %8.2f z %8u w %9.2f <- %8.2f %8.2f w %9.2f\n", j, d.x / 16.0 - 1728, d.y / 16.0 - 1936, d.z, static_cast<double>(d.w), static_cast<double>(e[0] / e[3]) - 1728, static_cast<double>(e[1] / e[3]) - 1936, static_cast<double>(e[3]));
        }
    }
    std::fclose(f);
}

// The next thing to do. Rendered::idle with `mine` false: render_pending goes on the old way.
template <class Show> Rendered step(const Show &on_present, double budget_ms, bool &mine) {
    Tween &g = g_tween;
    mine = false;
    if (g.old_way) return Rendered::idle;
    const bool busy = g.playing || g.coming || g.filling || !g.ready.empty();
    if (!wanted()) {
        if (busy) settle(on_present), g.old_way = !g.at_start;
        g.resting = false, g.tight = 0;
        return Rendered::idle;
    }
    if (!g.resting && g.tight > 60) {
        g.resting = true, g.tight = 0, g.plain = g.each, g.plain_now = 0;
        if (log_on()) std::fprintf(stderr, "[between] rests: a frame %.2f ms, a picture %.2f ms\n", g.frame / 1e6, g.each / 1e6);
    }
    if (g.resting) {
        if (busy) {
            settle(on_present), g.old_way = !g.at_start;
            return Rendered::idle;
        }
        if (g.tight <= 30 || !g.at_start) return Rendered::idle;
        g.resting = false, g.tight = 0, g.each = g.plain;
        if (log_on()) std::fprintf(stderr, "[between] goes on: a picture %.2f ms\n", g.plain / 1e6);
    }
    if (!busy && !g.at_start) return Rendered::idle;
    mine = true;
#ifdef PS2_GPU
    if (gpu_on() && gpu::leaving_out()) gpu::end_left_out(), gpu::leave_out(false);
#endif
    const std::uint64_t until = now_ns() + static_cast<std::uint64_t>(budget_ms * 1e6);
    for (;;) {
        if (!take_in()) {
            settle(on_present);
            g.old_way = true, mine = false;
            return Rendered::idle;
        }
        if (!g.coming && !g.ready.empty()) {
            g.coming = std::move(g.ready.front());
            g.ready.pop_front();
            g.asked = true;
            g.job = g_beside.start([&g, now = g.coming.get(), before = g.playing ? g.playing.get() : g.before.get()] { g.found = compare(*now, before); });
        }
        if (!g.playing) {
            if (!g.coming) return Rendered::idle;
            const std::uint64_t began = now_ns();
            g_beside.wait(g.job), g.asked = false;
            g.waited += now_ns() - began;  // no work: with more pictures it goes on meanwhile. If it holds the game up all the same, `limit` says so
            for (int i = 0; i < 10; ++i) g.sums.how[i] += g.found.how[i];
            g.sums.ms += g.found.ms;
            g.playing = std::move(g.coming);
            list(*g.playing);
            plan(*g.playing);
            ++g.takes;
            continue;
        }
        Take &k = *g.playing;
        if (!g.drawn) {
            const std::uint64_t began = now_ns();
            if (g.at) put_registers(g.registers);
            else if (g.count > 1) keep_registers(g.registers);
            work_off(k, same_place() ? 1.0f : g.part[g.at], g.at > 0);
            g.drawn = true;
            g.spent_playing += now_ns() - began;
            continue;
        }
        static const unsigned slow = [] { const std::string v = os::env("PS2_BETWEEN_SLOW"); return v.empty() ? 0u : static_cast<unsigned>(std::stoul(v)); }();  // for tests: ten seconds from this frame on every picture takes 9 ms more
        if (slow && g.frames >= slow && g.frames < slow + 600) queue::nap(9000000);
        const std::uint64_t due = g.moment[g.at], now = now_ns();
        if (due > now + 30000) {
            if (now > until) return Rendered::busy;
            const std::uint64_t left = due - now;
            if (left > 3000000) queue::render().wait_for_work(1);
            else if (left > 700000) queue::nap(left - 500000);
            continue;
        }
        if (due) {
            const double off = static_cast<double>(now - std::min(now, due));
            g.worst = std::max(g.worst, off), g.late += off > 1e6;
            const double drawn = static_cast<double>(k.started) + g.part[g.at] * ps2::between::kStep, seen = k.copies_first ? g.shows : drawn;
            if (seen > 0) g.apart[0] = std::min(g.apart[0], static_cast<double>(due) - seen), g.apart[1] = std::max(g.apart[1], static_cast<double>(due) - seen);
            g.shows = drawn;
        }
        const bool last = g.at + 1 == g.count;
        show(k, last, on_present);
        g.spent_playing += now_ns() - now;
        measured(g.each, static_cast<double>(g.spent_playing));
        g.spent_playing = 0, ++g.shown;
        g.drawn = false;
        if (last) {
            done_with(g.before);
            g.before = std::move(g.playing);
        } else ++g.at;
        report();
        return Rendered::presented;
    }
}

// A frame has gone the old way: `ns` is what this thread worked for it
void rested(std::uint64_t ns) {
    Tween &g = g_tween;
    if (!g.resting) return;
    measured(g.plain, static_cast<double>(ns));
    g.tight = 0.98 * ps2::between::kStep - g.frame > 1.75 * g.plain ? g.tight + 1 : 0;
    const std::uint64_t now = now_ns();
    ++g.shown;
    if (!g.logged) g.logged = now;
    if (now - g.logged < 1000000000) return;
    ps2::between::g_rate.store(static_cast<int>(static_cast<double>(g.shown) * 1e9 / static_cast<double>(now - g.logged) + 0.5), std::memory_order_relaxed);
    if (log_on()) std::fprintf(stderr, "[between] rests, %u pictures, each %.2f ms\n", g.shown, g.plain / 1e6);
    g.shown = 0, g.logged = now;
}

}  // namespace tween

// For gpu.cpp: the camera of the picture being drawn, when that is one in between
bool between_view(std::uint64_t id, float (&to)[4][4]) {
    using namespace tween;
    if (!g_drawing || g_drawing_part >= 1.0f) return false;
    for (const Camera &c : g_drawing->cameras) {
        if (c.id != id || !c.good) continue;
        for (int i = 0; i < 16; ++i) to[i / 4][i % 4] = c.m_before[i] + (c.m[i] - c.m_before[i]) * g_drawing_part;
        return true;
    }
    return false;
}
bool between_now() { return tween::g_drawing && tween::g_drawing_part < 1.0f; }
