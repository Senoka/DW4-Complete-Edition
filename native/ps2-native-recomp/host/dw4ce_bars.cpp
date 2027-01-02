// ALLY BARS and HEALTH BARS (SETTINGS, both games): whose life is shown over the heads, and how.
//
// The games go through everybody who is drawn (XL 0x19A830, Empires 0x1958C0) and hang a name and a life bar on one point over his head. Soldiers of the player's own side never get a bar.
//   ALLY BARS    they do, like the enemy's
//   HEALTH BARS  NORMAL: the game's. DW2: everybody's is the slim one of Dynasty Warriors 2, at the same place. SQUAD: one bar for a squad: over its officer or captain; when he falls it goes to another one of the squad. It floats over the middle of them all, and a strip below it has
//                a block for each one who is left (the owner, 2026-12-29, after the bars of Dynasty Warriors 2).
//
// The hooks: where it is decided who gets what (XL 0x19AB00 through `force::bar_asked`, Empires 0x195AF8), the beginning of the routine for a bar (0x19AEA0, 0x195E90) and of that for a
// name (0x19B080, 0x196060).
#include "dw4ce.hpp"
#include "dw4ce_addresses.hpp"
#include "dw4ce_bars.hpp"
#include "dw4ce_draw.hpp"
#include "dw4ce_empires.hpp"
#include "dw4ce_force.hpp"

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dw4ce::bars {

using namespace ps2;
using draw::Packet;

namespace {

constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kOurs = own::kBars.at, kRoom = 0x2F000, kEach = 0xE00, kSlim = 0x380;  // the bars of two pictures, then the points of the names; what one takes at most: of a squad, of a person
static_assert(kOurs + 2 * kRoom + 256 * 16 <= own::kBars.end);
constexpr std::uint32_t kMoraleEach = 0x600, kMoraleRoom = 2 * kMoraleEach;  // the plate with the morale, for two players: the last piece of the room for the bars of the second picture
std::uint32_t g_morale_used = 0;
constexpr std::uint64_t kPicture = 0x8007E206294439C0ull;               // the one with frames and numbers
constexpr float kNear = 700, kFar = 3200;  // between these two a squad's bar rises
constexpr int kLeast = 24;  // people: more than two rows are not shown
static_assert(kEach >= 16 * (70 + 6 * kLeast));  // what a bar can need: metal, life and settings 70 quadwords, six for each block

struct Squad {
    std::uint32_t at = 0;      // its record
    std::uint32_t carrier = 0xFFFF;  // whose life it is
    std::uint32_t shows = 0xFFFF;    // who is drawn and has the bar hung on him: the carrier, or another when he is not drawn
    int left = 0;
    float x = 0, y = 0, z = 0;       // the middle of all who stand
};
// Where the bar of a squad floats: over the middle of them all, and it glides there (the owner, 2026-12-29: "so there is less jerkiness when someone dies"). `head` is how far over the feet
struct Floats {
    float x = 0, y = 0, z = 0, head = 0;
    std::array<float, 3> at{}, off{};  // where the middle was, and how far the bar still is from it
    int many = 0;
    float near = 0;  // 0 far away, 1 right before the camera
    std::uint64_t seen = 0;
};
std::map<std::uint32_t, Floats> g_floats;
std::map<std::uint32_t, int> g_most;  // how many a squad had
std::map<std::uint32_t, Squad> g_squads;
std::uint64_t g_when = ~0ull;
std::uint32_t g_used = 0, g_drawn = 0;

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }
bool alive(std::uint32_t who) { return static_cast<std::int16_t>(ld16(character(who) + 0x1DE)) > 0; }

// Whose life the bar of each squad shows in this picture: its leader, and when he has fallen the first who stands
void look() {
    if (g_when == frame_count()) return;
    if (g_when + 120 < frame_count() || frame_count() < g_when) g_most.clear(), g_floats.clear();  // another battle
    g_when = frame_count(), g_squads.clear();
    for (std::uint32_t i = 0; i < people(); ++i) {
        const std::uint32_t member = member_record(i), squad = ld32(member);
        if (!is_squad(squad) || !alive(i)) continue;
        Squad &s = g_squads[squad];
        const bool leads = ld32(member + 0x34) & 1, drawn = ld8(character(i) + 0x193) != 0;
        s.at = squad, ++s.left;
        if (s.carrier == 0xFFFF || leads) s.carrier = i;
        if (drawn && (s.shows == 0xFFFF || leads)) s.shows = i;
        s.x += ldf(character(i)), s.y += ldf(character(i) + 4), s.z += ldf(character(i) + 8);
    }
    for (auto &[at, s] : g_squads) {
        // whoever is far off does not pull it along: the middle is taken a second time, of those near the first
        const float n = static_cast<float>(s.left), mx = s.x / n, mz = s.z / n;
        s.x = mx, s.y /= n, s.z = mz;
    }
    std::map<std::uint32_t, std::array<float, 4>> near;
    for (std::uint32_t i = 0; i < people(); ++i) {
        const auto it = g_squads.find(ld32(member_record(i)));
        if (it == g_squads.end() || !alive(i)) continue;
        const float x = ldf(character(i)), z = ldf(character(i) + 8);
        if (std::hypot(x - it->second.x, z - it->second.z) > 1500) continue;
        auto &m = near[it->first];
        m[0] += x, m[1] += ldf(character(i) + 4), m[2] += z, m[3] += 1;
    }
    for (const auto &[at, m] : near) {
        Squad &s = g_squads[at];
        if (m[3] > 0) s.x = m[0] / m[3], s.y = m[1] / m[3], s.z = m[2] / m[3];
        Floats &f = g_floats[at];
        // It goes along with them exactly. Only what is a jump (somebody fell, came near or went off) is kept as a distance, which then melts away: half of it in 14 pictures
        constexpr float kMelts = 0.05f, kJump = 25;
        const int many = static_cast<int>(m[3]);
        if (f.seen + 30 < g_when || std::hypot(s.x - f.at[0], s.z - f.at[2]) > 2500) f.off = {};  // new, or somewhere else altogether
        else if (many != f.many || std::hypot(s.x - f.at[0], s.z - f.at[2]) > kJump) f.off[0] += f.at[0] - s.x, f.off[1] += f.at[1] - s.y, f.off[2] += f.at[2] - s.z;
        f.at = {s.x, s.y, s.z}, f.many = many, f.seen = g_when;
        for (float &o : f.off) o *= 1 - kMelts;
        f.x = s.x + f.off[0], f.y = s.y + f.off[1], f.z = s.z + f.off[2];
        static const bool log = std::getenv("DW4_BAR_PATH") != nullptr;  // for tests: how it moves
        if (log) std::fprintf(stderr, "[float] %llu %X left %d of %u: bar %.1f %.1f, middle %.1f %.1f, head %.1f %.1f\n", static_cast<unsigned long long>(g_when), at, s.left, s.carrier, f.x, f.z, s.x, s.z, ldf(character(s.carrier)), ldf(character(s.carrier) + 8));
    }
    for (auto &[at, s] : g_squads) {
        s.left = std::max<int>(s.left, 1);
        int &most = g_most[at];
        most = std::max(most, s.left);
    }
}
const Squad *squad_shown_by(std::uint32_t who) {
    if (who >= people()) return nullptr;
    look();
    const auto it = g_squads.find(ld32(member_record(who)));
    return it != g_squads.end() && it->second.shows == who ? &it->second : nullptr;
}

// Once, before anything is written there: is our piece of the memory as empty as we think? (the owner: "You should always check before using memory")
void first_look() {
    if (static bool looked = false; !looked) {  // once: is it as empty as we think?
        looked = true;
        std::uint32_t used = 0;
        for (std::uint32_t i = own::kBars.at; i < own::kBars.end; i += 4) used += ld32(i) != 0;
        std::fprintf(stderr, used ? "[memory] the place of the life bars was NOT empty: %u words\n" : "[bars] their place in memory was empty\n", used);
    }
}

struct Place {
    std::int32_t x, y;     // sixteenths of a dot across, of a half line down
    std::uint32_t z;
};
void put(Packet &p, std::uint32_t reg, std::uint64_t v) { p.two(v, reg); }
std::uint64_t corner(const Place &o, int x, int y) {  // x in dots, y in lines of the whole picture
    return static_cast<std::uint64_t>(o.z) << 32 | static_cast<std::uint64_t>(static_cast<std::uint32_t>(o.y + y * 8) & 0xFFFF) << 16 | (static_cast<std::uint32_t>(o.x + x * 16) & 0xFFFF);
}
std::uint64_t dot(int u, int v) { return static_cast<std::uint64_t>(v * 16 + 8) << 16 | static_cast<std::uint64_t>(u * 16 + 8); }
std::uint64_t colour(std::uint32_t rgb, std::uint32_t alpha) { return 0x3F80000000000000ull | static_cast<std::uint64_t>(alpha) << 24 | rgb; }
std::uint32_t shade(std::uint32_t rgb, int by) {
    std::uint32_t out = 0;
    for (int k = 0; k < 3; ++k) out |= static_cast<std::uint32_t>(std::min<int>(static_cast<int>(rgb >> k * 8 & 0xFF) * by / 100, 255)) << k * 8;
    return out;
}

void piece(Packet &p, const Place &o, int u, int v, int w, int h, int x, int y, int wide, int high) {
    put(p, 0x03, dot(u, v)), put(p, 0x05, corner(o, x, y)), put(p, 0x03, dot(u + w, v + h)), put(p, 0x05, corner(o, x + wide, y + high));
}
void field(Packet &p, const Place &o, int x, int y, int wide, int high, std::uint32_t rgb, std::uint32_t alpha) {
    // two triangles: a rectangle is set on whole dots of the console, and lines as thin as these came and went
    if (wide <= 0 || high <= 0) return;
    put(p, 0x00, 0x44), put(p, 0x01, colour(rgb, alpha));
    for (int k = 0; k < 4; ++k) put(p, 0x05, corner(o, x + (k & 1 ? wide : 0), y + (k & 2 ? high : 0)));
}

// A block of the strip, from a to b in sixteenths of a dot
void block(Packet &p, const Place &o, int a, int b, int y, int high, std::uint32_t rgb, std::uint32_t alpha) {
    const auto at = [&](int x, int line) { return static_cast<std::uint64_t>(o.z) << 32 | static_cast<std::uint64_t>(static_cast<std::uint32_t>(o.y + line * 8) & 0xFFFF) << 16 | (static_cast<std::uint32_t>(o.x + x) & 0xFFFF); };
    put(p, 0x00, 0x44), put(p, 0x01, colour(rgb, alpha));
    put(p, 0x05, at(a, y)), put(p, 0x05, at(b, y)), put(p, 0x05, at(a, y + high)), put(p, 0x05, at(b, y + high));
}
// The bar of Dynasty Warriors 2, measured in a picture of it (the owner, 2026-12-29: "None of them look quite as tight as the DW2 one"): 72 across, 6 lines high; two lines of light metal, three
// of colour, one of metal, ends of two dots. The colour touches the metal on all sides
constexpr int kHigh = 6, kIn = 2, kTop = 2;

// Below it hangs a slim strip with a block for each of the squad (chosen by the owner out of eight looks, 2026-12-29); the blocks of the fallen are dark
constexpr int kStrip = 5, kInset = 3;
int height(int most) { return most < 2 ? kHigh : kHigh + kStrip; }

}  // namespace

// Does the person `who` get a bar? `asked`: the player has bars switched on (SELECT)
void decide(std::uint32_t who, bool asked, bool &named, std::uint32_t player, bool &bar) {
    if (who >= people()) return;
    if (settings().ally_bars && asked) bar = true;
    // NAMED: the game itself never writes a name over privates, archers and the like (names 0x126 to 0x15F); they get their bar only when the player has switched bars on with L2
    if (settings().names == 2 && !named && !fixes::bars_chosen(player)) bar = false;
    if (settings().bars != 1 || squad_shown_by(who)) return;
    bar = false;
    // One name for a squad as well. Soldiers have none, but each of the original's bodyguards has his own, and they stood over all of them (up to 1.26.2; the owner, 2026-12-31)
    if (is_squad(ld32(member_record(who)))) named = false;
}

// Empires 0x195AF8: s4 the person who is drawn, s1 the player's part of the bars (the word with the answer is behind them, 16 before the next part), fp the bar
std::uint32_t asked_empires(Cpu &c) {
    bool bar = c.r[30].w[0] != 0, named = c.r[23].w[0] != 0;
    const std::uint32_t who = ld16(c.r[20].w[0] + 0x398);
    const bool asked = ld32(c.r[17].w[0] + empires::bars_shown(1) - empires::bars_shown(0) - 16) != 0;
    if (force::is_mine(who)) bar = asked, named = false;  // his own squads, as in Xtreme Legends: a bar without a name
    decide(who, asked, named, c.r[17].w[0] + 0x7380 == empires::bars_shown(1), bar);
    c.r[30].sd[0] = bar;
    if (!named) c.r[23].sd[0] = 0;
    return 0;
}

// The point over the head of the person who is drawn (sp + 0x250) is ready and about to be brought onto the picture: XL 0x19AC40, Empires 0x195BB4. For a squad it is the one its bar floats at
std::uint32_t point_of(Cpu &c, std::uint32_t who) {
    if (settings().bars != 1) return 0;
    const Squad *s = squad_shown_by(who);
    const auto it = s ? g_floats.find(s->at) : g_floats.end();
    if (it == g_floats.end()) return 0;
    Floats &f = it->second;
    const std::uint32_t at = c.r[29].w[0] + 0x250;
    const float head = ldf(at + 4) - ldf(character(who) + 4);  // up is less. A blow or a horse changes it: slowly as well
    f.head = f.head == 0 ? head : f.head + (head - f.head) * 0.04f;
    stf(at, f.x), stf(at + 4, f.y + f.head), stf(at + 8, f.z);
    // how far before the camera that is: the fourth row of the matrix at sp + 0x1C0
    const std::uint32_t m = c.r[29].w[0] + 0x1CC;
    const float away = ldf(m) * f.x + ldf(m + 16) * (f.y + f.head) + ldf(m + 32) * f.z + ldf(m + 48), n = 1 - std::clamp((away - kNear) / (kFar - kNear), 0.0f, 1.0f);
    f.near = n * n * (3 - 2 * n);
    static const bool log = std::getenv("DW4_BAR_PATH") != nullptr;
    if (log) std::fprintf(stderr, "[near] %X away %.0f near %.2f\n", s->at, away, f.near);
    return 0;
}

// The nearer a squad is, the higher its bar stands, up to the upper edge of the picture: else it would hang right before the player (the owner, 2026-12-29). Those near keep some of their
// distance to one another. In sixteenths of a half line, 0x8000 is the middle of the picture
std::int32_t risen(std::int32_t y, std::uint32_t squad) {
    const auto it = g_floats.find(squad);
    if (it == g_floats.end()) return y;
    constexpr int kTopLine = 62;
    const int line = ((y - 0x8000) * 2 + 0xE00) / 16, top = kTopLine / (two_players() ? 2 : 1) + (two_players() && line >= 224 ? 224 : 0);
    return line <= top ? y : y - static_cast<std::int32_t>(static_cast<float>(line - top) * it->second.near * 0.88f * 8);
}

// The routine for a bar: a1 its packet, a2 the most and a3 the life he has, t0 the side (0 the player's), t1 how clear, t2 the point over his head. The person is the caller's.
std::uint32_t draw_bar(Cpu &c, std::uint32_t who) {
    const bool squads = settings().bars == 1;
    if (!settings().bars) return 0;
    const Squad *s = squads ? squad_shown_by(who) : nullptr;
    if (squads && !s) return 0;
    const std::uint32_t buffer = ld32(0x70003FF0) & 1, clear = std::min(c.r[9].w[0] & 0xFF, 0x80u), point = c.r[10].w[0];
    static std::uint64_t at = 0;
    if (at != frame_count()) at = frame_count(), g_used = 0;
    first_look();
    const std::uint32_t takes = squads ? kEach : kSlim;
    if (g_used + takes > kRoom - 2 * kMoraleRoom) return c.r[31].w[0] | kReturn;
    const int most = squads ? std::clamp(g_most[s->at], 1, kLeast) : 1, left = squads ? std::clamp(s->left, 1, most) : 1;
    // whose life: of a squad that of him who carries its bar, whoever it hangs on
    const std::uint32_t man = squads ? character(s->carrier) : 0;
    const int life = squads ? (static_cast<std::int16_t>(ld16(man + 0x1DE)) + 15) >> 4 : static_cast<int>(static_cast<std::int32_t>(c.r[7].w[0])), full = std::max<int>(squads ? ld16(man + 0x1DC) : static_cast<int>(c.r[6].w[0]), 1);
    const int kWide = squads ? kPanel : std::clamp(full / 4, 10, 100) + 2 * kIn;  // a person's is as long as in the games: a dot for four of the life he can have
    const int high = height(most), below = high - kHigh;  // what stands below the bar
    Place o{static_cast<std::int32_t>(ld32(point) & ~15u), static_cast<std::int32_t>(ld32(point + 4) & ~7u), ld32(point + 8)};
    if (!squads) o.x -= kIn * 16;  // it begins where the game's does
    else o.y = risen(o.y, s->at), o.x -= kWide / 2 * 16, o.y -= (high + 6) * 8;  // in the middle over him, the lower edge a little above the point where the old bar began
    const std::uint32_t rgb = force::is_mine(who) ? 0x30A838u : c.r[8].w[0] ? 0x2D14B8u : 0xD87A24u;  // green his own, red the enemy, blue the others of his side, as on the map
    Packet p(kOurs + buffer * kRoom + g_used);
    const std::uint32_t tag = p.at;
    p.two(0, 0xE);
    const auto plain = [&](int x, int y, int wide, int high_, std::uint32_t c_) { field(p, o, x, y, wide, high_, c_, clear); };
    const std::uint32_t light = 0xD7FCFF, metal = 0xA0C5C9, low = 0x7C9C9C, dark = 0x14100C, out = 0x3C342C;
    put(p, 0x08, 0);
    // The first piece shows nothing, what follows lies over it: by it dw4ce_wide.cpp knows the bar and where its middle is (one dot of the picture, 8 wide)
    put(p, 0x06, kPicture), put(p, 0x00, 0x156), put(p, 0x01, colour(0x808080, clear)), piece(p, o, 73, squads ? 192 : 196, 1, 1, 0, 1, 8, 1);
    // what hangs below, from side to side
    const int x0 = kInset, x1 = kWide - kInset;
    if (below) plain(x0, kHigh, x1 - x0, below - 1, metal), plain(x0 + 1, kHigh, x1 - x0 - 2, below - 1, dark), plain(x0 + 1, high - 1, x1 - x0 - 2, 1, low);
    // the metal, its corners cut; then the life right against it
    plain(1, 0, kWide - 2, 1, light), plain(0, 1, kWide, kHigh - 2, metal), plain(1, kHigh - 1, kWide - 2, 1, low);
    const int room = kWide - 2 * kIn;
    const int share = std::clamp((life * room + full - 1) / full, 1, room);
    plain(kIn + share, kTop, room - share, 3, 0x181410);
    plain(kIn, kTop, share, 1, shade(rgb, 135)), plain(kIn, kTop + 1, share, 1, rgb), plain(kIn, kTop + 2, share, 1, shade(rgb, 72));
    const int from = (x0 + 2) * 16, strip = (x1 - x0 - 4) * 16;  // in sixteenths of a dot, so that every number of blocks fills it
    for (int k = 0; k < most && below; ++k) block(p, o, from + strip * k / most, from + strip * (k + 1) / most - (most > 12 ? 10 : 16), kHigh + 1, 3, k < left ? shade(rgb, 150) : out, clear);
    st64(tag, 0x1000000000008000ull | ((p.at - tag) / 16 - 1));
    const std::uint32_t quads = p.close();
    g_used += (quads * 16 + 0x3F) & ~0x3Fu;
    // into the drawing list the game has given (a0): each game keeps its own somewhere else (draw::link knows that of Xtreme Legends only, and wrote all over Empires' memory)
    const std::uint32_t list = c.r[4].w[0] & 0xFFFFFFF, to = ld32(list);
    if (ld32(list + 8) || (to & 15)) return 0;
    st32(to, 0x30000000u | quads), st32(to + 4, p.start), st32(to + 8, 0), st32(to + 12, 0), st32(list, to + 16);
    if (!g_drawn++) std::fprintf(stderr, "[bars] %s: %u bytes, %d of %d people\n", squads ? "one life bar for a squad" : "slim life bars", quads * 16, left, most);
    return c.r[31].w[0] | kReturn;
}

// The routine for a name: a2 whose, t1 the point. With our bar the name stands in the middle above it
std::uint32_t draw_name(Cpu &c, std::uint32_t who) {
    if (settings().bars != 1) return 0;
    const Squad *s = squad_shown_by(who);
    if (!s) return 0;
    int wide = 0;
    // (the names of bodyguards have numbers from 356 on and are in no table, only in the picture with all names: about 60 dots wide)
    const std::uint32_t text = c.r[6].w[0] < 356 ? ld32(here().names + c.r[6].w[0] * 4) : 0, widths = running() == Game::Empires ? 0x374C60u : draw::kFontWidths;
    for (std::uint32_t at = text; at && ld8(at) >= 0x20 && ld8(at) < 0x80 && at < text + 32; ++at) wide += static_cast<int>(ld32(widths + (ld8(at) - 0x20u) * 4)) + 1;
    if (!text) wide = 60;
    first_look();
    static std::uint32_t next = 0;
    const std::uint32_t from = c.r[9].w[0], to = kOurs + 2 * kRoom + next++ % 256 * 16;
    for (std::uint32_t i = 0; i < 16; i += 4) st32(to + i, ld32(from + i));
    const int high = height(std::clamp(g_most[s->at], 1, kLeast));
    st32(to, ld32(to) - static_cast<std::uint32_t>(wide * 8)), st32(to + 4, static_cast<std::uint32_t>(risen(static_cast<std::int32_t>(ld32(to + 4)), s->at) - (high + 6) * 8));
    c.r[9].sd[0] = static_cast<std::int32_t>(to);
    return 0;
}

// MORALE. Beside the name of the enemy at the top both games show the morale of his army, a star for each hundred, up to eight, in two short rows (XL 0x1882B0, Empires 0x1831A0). In Dynasty
// Warriors 2 (0x2C41E0, its places at 0x3A8570, and a picture of it from the owner, 2026-12-30) the strip with the name goes on beyond the life bar, and there, on the same strip, the stars stand
// in one row, each touching the next, and 2 lines below them a yellow bar as long as eight stars, that sinks with the morale and is full again a star lower. The same here, all of it with what
// this game has: its strip made longer, its star, and its life bar's metal in yellow.
// `first`: the first of the eight stars, 0x90 each: picture +0x58, clamp +0x60, colour +0x68, corners +0x70 and +0x80 (in the picture), +0x78 and +0x88. `life`: the shape behind the life:
// picture +0x18, clamp +0x20, then colour, corner in the picture and place for each of four corners. x, y: where the stars begin; `slant`: sixteenths of a dot to the left for each line down
void stars_and_bar(std::uint32_t first, std::uint32_t life, std::uint32_t list, int morale, int x, int y, int slant) {
    constexpr std::uint32_t kStar = 0x90;
    if (ld32(list + 8) | (ld32(list) & 15)) return;
    if (static std::uint64_t at = 0; at != frame_count()) at = frame_count(), g_morale_used = 0;
    first_look();
    if (g_morale_used + kMoraleEach > kMoraleRoom) return;
    for (std::uint32_t i = 0; i < 8; ++i) st8(first + i * kStar + 0x6B, 0);  // theirs are not shown (the game sets that anew for every picture)
    Packet p(kOurs + 2 * kRoom - kMoraleRoom * 2 + (ld32(0x70003FF0) & 1) * kMoraleRoom + g_morale_used);
    const std::uint32_t tag = p.at;
    p.two(0, 0xE);
    const Place o{x * 16 + 0x6C00, 0x7900 + y * 8, static_cast<std::uint32_t>(ld64(first + 0x78) >> 32)};
    constexpr int kLong = 8 * 8, kBelow = 11, kThick = 4;
    const int many = std::clamp(morale / 100, 0, 8), rest = many == 8 ? kLong : morale % 100 * kLong / 100;
    const auto metal = [&](int wide, std::uint32_t left, std::uint32_t right, std::uint32_t alpha) {
        for (int k = 0; k < 4; ++k) {
            const int line = kBelow + (k & 2 ? kThick : 0);
            Place q = o;
            q.x -= slant * line;
            put(p, 0x01, colour(k & 1 ? right : left, alpha)), put(p, 0x03, ld64(life + 0x30 + static_cast<std::uint32_t>(k) * 0x18)), put(p, 0x05, corner(q, k & 1 ? wide : 0, line));
        }
    };
    put(p, 0x42, 0x44), put(p, 0x14, 0x60), put(p, 0x08, ld64(life + 0x20)), put(p, 0x06, ld64(life + 0x18));
    put(p, 0x00, 0x15C), metal(kLong, 0x080808, 0x080808, 0x60);
    if (rest) put(p, 0x00, 0x15C), metal(rest, 0x0A7484, 0x3C989C, 0x80);
    put(p, 0x08, ld64(first + 0x60)), put(p, 0x06, ld64(first + 0x58)), put(p, 0x00, 0x156), put(p, 0x01, colour(0x808080, 0x80));
    for (int i = 0; i < many; ++i) put(p, 0x03, ld64(first + 0x70)), put(p, 0x05, corner(o, i * 8, 0)), put(p, 0x03, ld64(first + 0x80)), put(p, 0x05, corner(o, (i + 1) * 8, 8));
    st64(tag, 0x1000000000008000ull | ((p.at - tag) / 16 - 1));
    const std::uint32_t quads = p.close(), to = ld32(list);
    g_morale_used += (quads * 16 + 0x3F) & ~0x3Fu;
    st32(to, 0x30000000u | quads), st32(to + 4, p.start), st32(to + 8, 0), st32(to + 12, 0), st32(list, to + 16);
    if (static bool told = false; !told) told = true, std::fprintf(stderr, "[bars] the enemy's morale as in Dynasty Warriors 2: %d, %u bytes\n", morale, quads * 16);
}
// XL 0x1883DC, Empires 0x1832FC: s0 the display's packet, already in the drawing list, s1 what is known about the enemy, his squad in it
void look() { first_look(); }
std::uint32_t morale(Cpu &c) {
    const std::uint32_t is = c.r[17].w[0], packet = c.r[16].w[0], squad = ld32(is + 0x21DC), first = packet + 0xAC0;
    // The strip with the name: the right corners of its middle and the four of its soft end. What the game had there is kept (as a difference) and put back
    constexpr std::uint32_t kCorners[] = {0x170, 0x1A0, 0x228, 0x240, 0x258, 0x270};
    struct Longer { int by = 0, at = 0; };
    static std::map<std::uint32_t, Longer> all;
    Longer &mine = all[packet];
    if (mine.by && ld16(packet + kCorners[0]) != mine.at) mine = {};  // the game has set it anew
    const bool wanted = settings().morale_row && ld32(is + 0x21C0) && squad;
    int x = 0xFFFF, y = 0xFFFF;  // where the game's stars stand: with two players each half has them elsewhere
    for (std::uint32_t i = 0; i < 8; ++i) x = std::min<int>(x, ld16(first + i * 0x90 + 0x78)), y = std::min<int>(y, ld16(first + i * 0x90 + 0x7A));
    x += 14 * 16;  // beyond the longest name
    const int by = wanted ? std::max(x + 68 * 16 - (ld16(packet + kCorners[0]) - mine.by), 0) : 0;
    if (by != mine.by) {
        for (const std::uint32_t k : kCorners) st16(packet + k, static_cast<std::uint16_t>(ld16(packet + k) - mine.by + by));
        mine = {by, ld16(packet + kCorners[0])};
    }
    if (wanted) stars_and_bar(first, packet + 0x530, 0x44DD80 + (ld32(0x70003FF0) & 1) * 0x20, ld16(0x46C5DC + ld8(squad + 0x4E) * 0x1040u + ld8(squad + 0x55) * 0x1A0u), (x - 0x6C00) / 16, (y - 0x7900) / 8, 5);
    return 0;
}
std::uint32_t morale_empires(Cpu &c) {
    const std::uint32_t is = c.r[17].w[0], packet = c.r[16].w[0], squad = ld32(is + 0x1B7C);
    if (!settings().morale_row || c.r[18].w[0] || !ld32(is + 0x1B60) || !squad) return 0;
    st16(packet + 0x308, 0x6C00 + 404 * 16);  // the strip with name and rank, 334 in the original; the game writes it anew for every picture
    stars_and_bar(packet + 0x790, packet + 0x50, 0x4B3800 + (ld32(0x70003FF0) & 1) * 0x20, ld16(0x4D7B94 + ld8(squad + 0x4E) * 420u + ld8(squad + 0x55) * 42u), 332, 43, 0);
    return 0;
}

// the person is the caller's: s1 in Xtreme Legends, s4 in Empires
std::uint32_t bar(Cpu &c) { return draw_bar(c, ld16(c.r[17].w[0] + 0x398)); }
std::uint32_t name(Cpu &c) { return draw_name(c, ld16(c.r[17].w[0] + 0x398)); }
std::uint32_t point(Cpu &c) { return point_of(c, ld16(c.r[17].w[0] + 0x398)); }
std::uint32_t point_empires(Cpu &c) { return point_of(c, ld16(c.r[20].w[0] + 0x398)); }
std::uint32_t bar_empires(Cpu &c) { return draw_bar(c, ld16(c.r[20].w[0] + 0x398)); }
std::uint32_t name_empires(Cpu &c) { return draw_name(c, ld16(c.r[20].w[0] + 0x398)); }

}  // namespace dw4ce::bars
