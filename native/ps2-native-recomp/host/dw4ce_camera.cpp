// The camera's field of view, its height, and the 16:9 picture.
//
// The camera behind the player has an angle of 45.5 degrees across the picture, and up to 15 more while a wall keeps it close to him. It is set anew
// each time the game moves on, in three places; the hooks there give it ours. The cameras of events, duels and Musou attacks move by data of their
// own with other angles; those stay as they were made, and so do the menus.
//
// CAMERA HEIGHT swings that camera up around the player, at the same distance. It is done to the picture only: right before a view's matrices are
// made its record gets the higher place, and behind that its own numbers again. So the game goes on moving the camera it knows, by its own rules, and
// all that depends on where it is stays as it was. Where a roof or the like would come between, it goes up less. When another camera takes over
// without a cut, it comes down over a few frames.
//
// For 16:9 the matrices of every view, which one routine makes anew each frame, are drawn closer together across by 3/4 right behind it. The picture
// is still 640 x 448 and is shown a third wider, so everything keeps its shape and there is more to see at the sides.

#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/between.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <numbers>

namespace dw4ce::camera {

using namespace ps2;

namespace {
constexpr std::uint32_t kReturn = 1u;
constexpr std::uint32_t kRecord = 0x100, kAngle = 0x98, kAngleMore = 0x9C, kMiddle = 0xE8;  // of a view, 0 one player, 1 and 2 the halves of two
constexpr std::uint32_t kEach = 0x180;  // the matrices of one kind for six views
enum Kind { to_screen = 0, clip_copy = 2, cull = 3, clip = 4, screen = 5 };  // how they follow one another; 1 and 6 are the camera's place, without the picture
constexpr float kNarrow = 0.75f;        // 4:3 in 16:9
// so much more of the land with pictures in between, whose camera stands a little elsewhere (DW4_BESIDE=1: none, for tests)
const float kBeside = std::getenv("DW4_BESIDE") ? static_cast<float>(std::atof(std::getenv("DW4_BESIDE"))) : 1.25f;

constexpr std::uint32_t kPitch = 0x20, kTurn = 0x24, kPlace = 0x30, kLooksAt = 0x70, kLines = 0xDC;  // looking down is a pitch below 0, and y grows downwards
constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
constexpr float kHigher[graphics::kHeights + 1] = {0, 9, 18, 27};  // degrees around the player, at the widest field of view
constexpr float kDown = 0.75f;      // so much of that it looks down again: the player stands a little lower in the picture, with more to see behind them
constexpr float kSteepest = 70.0f;

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }
std::uint32_t record(std::uint32_t view) { return here().views + view * kRecord; }

struct Raised {
    std::uint64_t follows = 0, seen = 0;  // when the camera behind the player last moved, and when the view was last made
    float by = 0;                         // degrees, now
    float ahead = 0, below = 0;           // from the camera to what it turns around
    std::array<float, 6> last{};          // place and angles
    std::array<std::uint32_t, 8> kept{};
    bool changed = false;
    // as it stood when it followed the player last: the map behind the pause has the same view meanwhile
    std::array<float, 6> home{};
    float home_by = 0, home_ahead = 0, home_below = 0;
    std::uint64_t other = 0;
};
std::array<Raised, 3> g_raised;

// CENTER CAMERA, and ATTACK CAMERA for the same in the middle of an attack. Whoever guards (L1) has the camera swing behind him, but the games do it only for somebody who stands: it is left where it is while he runs.
// The camera itself is taken around him, some way in every picture, to where his back is; from there the game goes on. While the button is held it follows
// his back, so whoever turns in the middle of his blows has it behind him after them.
//
// TURN CAMERA. The right stick takes it around him the same way: the game's camera keeps its distance to him and looks at him from wherever it stands, so it stays
// there until he runs, and then swings behind him by the game's own rules. Up and down go through CAMERA HEIGHT's way (raise). Nothing in the games uses that stick.
struct Turning {
    int left = 0;            // pictures to go of CENTER CAMERA
    std::uint32_t man = 0;
    float across = 0;        // the stick, -1 to 1, to the right
    float up = 0;            // degrees above where the camera would be, by the stick
    std::uint64_t read = 0;  // when it was read last: not while the game stands
} g_turn[2];                 // of the first player and of the second, who is another character in every battle
constexpr float kAcross = 2.6f, kUp = 1.1f, kUpMost = 42.0f, kUpLeast = -10.0f;  // degrees in a picture, and the limits
constexpr std::uint32_t kFaces = 0x84;  // of a character: the direction, as a view's

// Whether something of the level stands between two places
bool hidden(const Cpu &c, std::uint32_t at, const float (&from)[4], const float (&to)[4]) {
    Guest g(c);
    for (std::uint32_t i = 0; i < 4; ++i) stf(g.scratch + i * 4, from[i]), stf(g.scratch + 16 + i * 4, to[i]);
    g.arg(0, ld32(at + 0xCC)), g.arg(1, g.scratch), g.arg(2, g.scratch + 16), g.arg(3, g.scratch + 32), g.arg(4, g.scratch + 48);
    return g.call(here().sight) != 0;
}

// The camera goes around the player by this angle
void around(const Cpu &c, std::uint32_t at, std::uint32_t man, float step, bool looks) {
    const float x = ldf(at + kPlace) - ldf(man), z = ldf(at + kPlace + 8) - ldf(man + 8), s = std::sin(step), k = std::cos(step);
    float near = 1;  // before a wall it comes closer; the game takes it back to its distance when there is room
    if (looks) {
        const float from[4] = {ldf(man), ldf(man + 4) - 150, ldf(man + 8), 1};
        for (; near > 0.35f; near -= 0.15f) {
            const float to[4] = {ldf(man) + (x * k + z * s) * near, ldf(at + kPlace + 4), ldf(man + 8) + (z * k - x * s) * near, 1};
            if (!hidden(c, at, from, to)) break;
        }
    }
    stf(at + kPlace, ldf(man) + (x * k + z * s) * near), stf(at + kPlace + 8, ldf(man + 8) + (z * k - x * s) * near);
    stf(at + kTurn, std::remainder(ldf(at + kTurn) + step, 2 * std::numbers::pi_v<float>));
}

void turns(const Cpu &c, std::uint32_t at, std::uint32_t player) {
    Turning &t = g_turn[player];
    if (t.read + 4 < frame_count() || t.read > frame_count()) return;
    if (t.across != 0) return around(c, at, t.man, t.across * kAcross * kDegree, true);
    if (t.left <= 0) return;
    --t.left;
    const float off = std::remainder(ldf(t.man + kFaces) - ldf(at + kTurn), 2 * std::numbers::pi_v<float>);
    if (std::fabs(off) < 1.5f * kDegree) return;
    around(c, at, t.man, std::clamp(off * 0.3f, -14 * kDegree, 14 * kDegree), false);
}

void follows_in(const Cpu &c, std::uint32_t at) {
    const std::uint32_t view = (at - here().views) / kRecord;
    if (at < here().views || view >= g_raised.size() || record(view) != at) return;
    g_raised[view].follows = frame_count();
    turns(c, at, view == 2 ? 1 : 0);
}

// A picture that shows less from top to bottom goes up less, or the enemies ahead would leave it: about half as much at the original's angle
float highest(std::uint32_t at) {
    const float most = kHigher[std::clamp(settings().height, 0, graphics::kHeights)];
    const auto half = [](float angle, float lines) { return std::atan(std::tan(angle * kDegree / 2) * 0.75f * lines / 224.0f); };
    return most * std::min(1.0f, 0.15f + 0.85f * half(static_cast<float>(settings().fov), static_cast<float>(ld32(at + kLines))) / half(graphics::kFovMost, 224.0f));
}

// Where a view stands when it is `by` degrees higher. The way it looks along the ground is as the game works it out (Addresses::view_turned)
struct Higher { float x, y, z, more; };
Higher higher(const std::array<float, 6> &at, float ahead, float below, float by) {
    const float e = std::atan2(below, ahead), far = std::hypot(below, ahead), to = std::max(std::min(e, 2 * kDegree), std::min(e + by * kDegree, std::max(e, kSteepest * kDegree)));
    const float dx = std::sin(at[4]), dz = std::cos(at[4]), back = ahead - far * std::cos(to);
    return {at[0] + dx * back, at[1] + below - far * std::sin(to), at[2] + dz * back, to - e};
}

// DW4_TRACE_CAMERA: each change of a view's angle, for the log
void trace(std::uint32_t view) {
    static const bool on = std::getenv("DW4_TRACE_CAMERA") != nullptr;
    static std::uint32_t before[8];
    if (!on || view >= 8 || before[view] == ld32(record(view) + kAngle)) return;
    before[view] = ld32(record(view) + kAngle);
    std::fprintf(stderr, "[camera] frame %llu view %u: %.3f + %.3f degrees, picture %u x %u\n", static_cast<unsigned long long>(frame_count()), view, ldf(record(view) + kAngle),
                 ldf(record(view) + kAngleMore), ld32(record(view) + 0xD8), ld32(record(view) + 0xDC));
}
}

// A player's character `man` has his input: whether he has just begun to guard or still does, and his controller
void input(const Cpu &c, std::uint32_t man, bool begins, bool holds, std::uint32_t pad) {
    Turning &t = g_turn[man != character(0)];
    const Settings &s = settings();
    t.man = man, t.read = frame_count();
    // what he does just now: 16 bytes, the last word is the number of the attack or 0xFFFF
    const std::uint32_t motion = ld32(man + 0x5C);
    // (moves from 150 on are those of his weapon: blows, charge attacks, Musou, also in the air and on a horse. Some below have such a number too: getting up from the ground is one, 43, and
    // whoever tapped L1 to be on his feet sooner had the camera jump behind him each time, up to 1.25)
    const bool attacks = motion && motion < kRamSize && ld16(man + 0x40) >= 150 && (ld32(motion + 12) & 0xFFFF) != 0xFFFF, wanted = attacks ? s.center_attack : s.center;
    static const bool log = std::getenv("DW4_TRACE_GUARD") != nullptr;  // each action of the first player, and whether it counts as an attack
    if (static std::uint32_t before = ~0u; log && man == character(0) && (before != ld32(man + 0x40) || begins)) {
        before = ld32(man + 0x40);
        std::fprintf(stderr, "[guard] frame %llu: action %u, attack %04X, flags %08X%s%s\n", static_cast<unsigned long long>(frame_count()), before, motion && motion < kRamSize ? ld32(motion + 12) & 0xFFFF : 0xFFFF, ld32(man + 0x190), attacks ? ", attacks" : "", begins ? ", L1" : "");
    }
    if (wanted && begins) t.left = 24, t.up = 0;
    else if (wanted && holds && t.left > 0) t.left = std::max(t.left, 2);
    if (!s.turn) {
        t.across = t.up = 0;
        return;
    }
    float stick[2];  // across to the right, and down
    for (int i = 0; i < 2; ++i) {
        Guest g(c);
        g.arg(0, pad), g.arg(1, static_cast<std::uint32_t>(i));
        const float v = (static_cast<float>(g.call(here().stick) & 255) - 127.5f) / 127.5f, size = std::clamp((std::fabs(v) - 0.25f) / 0.7f, 0.0f, 1.0f);
        stick[i] = std::copysign(size * size * 0.6f + size * 0.4f, v) * (size > 0 ? 1.0f : 0.0f);
    }
    const float speed = static_cast<float>(s.turn_speed) / 100;  // TURN SPEED
    t.across = stick[0] * speed;
    if (stick[0] != 0 || stick[1] != 0) t.left = 0;
    // Up looks up; with INVERT up looks down, so the camera goes up. (Up to the tenth 1.22 the two were the wrong way round: the owner, 2026-12-29.)
    t.up = std::clamp(t.up + (s.turn == 2 ? -stick[1] : stick[1]) * kUp * speed, kUpLeast, kUpMost);
    static const char *held = std::getenv("DW4_CAMERA_UP");  // for tests: as if the stick had brought it there, in degrees
    if (held) t.up = static_cast<float>(std::atof(held));
}

void raise(const Cpu &c, std::uint32_t view) {
    if (view == 0 && frame_count() % 200 == 0 && running() == Game::Xl) dw2::ground_said(c);
    if (view >= g_raised.size()) return;
    Raised &r = g_raised[view];
    const std::uint32_t at = record(view);
    const Turning &turned = g_turn[view == 2 ? 1 : 0];
    const float most = std::clamp(highest(at) + turned.up, kUpLeast, kUpMost);
    r.changed = false;
    if (most == 0 && r.home_by == 0 && r.by == 0) return;
    const std::array<float, 6> now{ldf(at + kPlace), ldf(at + kPlace + 4), ldf(at + kPlace + 8), ldf(at + kPitch), ldf(at + kTurn), ldf(at + 0x28)};
    const std::uint64_t frame = frame_count();
    const auto far_from = [&now](const std::array<float, 6> &there) { return std::hypot(now[0] - there[0], now[1] - there[1], now[2] - there[2]); };
    bool follows = r.follows + 1 >= frame && r.follows <= frame;
    if (follows && r.follows != frame && far_from(r.home) > 200.0f && r.other + 1 != r.follows) follows = false, r.other = r.follows;  // it moved a picture ago, and this is somewhere else: another camera's first picture
    const bool cut = r.seen + 8 < frame || r.seen > frame || std::hypot(now[0] - r.last[0], now[1] - r.last[1], now[2] - r.last[2]) > 200.0f;
    // Back from the pause: the game's camera stands where it stood, so ours does too. (Up to 1.22 it began anew, and with the distance of the map's camera, some
    // thousands: whoever had it low before the pause was taken through the ground.)
    if (cut && !follows && r.home_ahead > 1.0f && far_from(r.home) < 1.0f && std::fabs(now[4] - r.home[4]) < 0.01f) {
        r.by = r.home_by, r.ahead = r.home_ahead, r.below = r.home_below;
        r.last = now, r.seen = frame;
    }
    if (follows && (cut || r.seen != frame)) {  // what the game looks at jumps when the player falls or gets up; its own camera glides after it, so ours does
        const float ahead = std::hypot(ldf(at + kLooksAt) - now[0], ldf(at + kLooksAt + 8) - now[2]), below = ldf(at + kLooksAt + 4) - now[1], part = cut || r.ahead <= 1.0f ? 1.0f : 0.15f;
        r.ahead += (ahead - r.ahead) * part, r.below += (below - r.below) * part;
    }
    if ((cut && r.seen != frame) || (r.seen != frame && (now != r.last || follows))) {  // once a frame, and a picture that stands still keeps what it has
        float to = follows ? most : 0;
        // the camera has to see what it turns around
        for (int tries = 0; to != 0 && r.ahead > 1.0f; ++tries) {
            const Higher h = higher(now, r.ahead, r.below, to);
            const float from[4] = {now[0] + std::sin(now[4]) * r.ahead, now[1] + r.below, now[2] + std::cos(now[4]) * r.ahead, 1}, there[4] = {h.x, h.y, h.z, 1};
            if (!hidden(c, at, from, there)) break;
            to = tries < 3 ? to - most / 4 : 0;
        }
        r.by = cut || std::fabs(to - r.by) < 0.05f ? to : r.by + (to - r.by) * (follows && (to < r.by || turned.up != 0) ? 0.25f : 0.08f);  // out of a wall's way sooner than back
    }
    r.last = now, r.seen = frame;
    if (follows) r.home = now, r.home_by = r.by, r.home_ahead = r.ahead, r.home_below = r.below;
    if (r.by == 0 || r.ahead <= 1.0f) return;
    // what the stick adds it looks down as well, or the player would leave the picture at the bottom
    const float looks = std::lerp(kDown, 0.97f, std::clamp(std::fabs(turned.up) / 15.0f, 0.0f, 1.0f));
    for (std::uint32_t i = 0; i < r.kept.size(); ++i) r.kept[i] = ld32(at + kPitch + i * 4);
    const Higher h = higher(now, r.ahead, r.below, r.by);
    stf(at + kPlace, h.x), stf(at + kPlace + 4, h.y), stf(at + kPlace + 8, h.z), stf(at + kPitch, now[3] - h.more * looks);
    r.changed = true;
    static const bool tell = std::getenv("DW4_TRACE_CAMERA") != nullptr;
    if (tell)
        std::fprintf(stderr, "[camera] frame %llu view %u at %.0f %.0f %.0f pitch %.1f turn %.1f, looks at %.0f %.0f %.0f: %.0f ahead, %.0f below; up by %.1f degrees to %.0f %.0f %.0f\n",
                     static_cast<unsigned long long>(frame), view, now[0], now[1], now[2], now[3] / kDegree, now[4] / kDegree, ldf(at + kLooksAt), ldf(at + kLooksAt + 4), ldf(at + kLooksAt + 8), r.ahead,
                     r.below, r.by, h.x, h.y, h.z);
}

void view_made(const Cpu &c, std::uint32_t view) {
    trace(view);
    // DW4_TRACE_VIEW: where the first view stands in every picture, and where the player does (y grows downwards)
    static const bool where = std::getenv("DW4_TRACE_VIEW") != nullptr;
    if (where && view == 0 && ld32(here().characters)) {
        const std::uint32_t at = record(0), man = character(0);
        std::fprintf(stderr, "[view] %llu: at %.0f %.0f %.0f pitch %.1f turn %.1f, angle %.1f + %.1f; he is at %.0f %.0f %.0f; up by %.1f, moved in %llu\n", static_cast<unsigned long long>(frame_count()),
                     ldf(at + kPlace), ldf(at + kPlace + 4), ldf(at + kPlace + 8), ldf(at + kPitch) / kDegree, ldf(at + kTurn) / kDegree, ldf(at + kAngle), ldf(at + kAngleMore), ldf(man), ldf(man + 4),
                     ldf(man + 8), g_raised[0].by, static_cast<unsigned long long>(g_raised[0].follows));
    }
    if (view < g_raised.size() && g_raised[view].changed) {  // the record as the game left it
        const std::uint32_t at = record(view);
        for (std::uint32_t i = 0; i < g_raised[view].kept.size(); ++i) st32(at + kPitch + i * 4, g_raised[view].kept[i]);
        Guest g(c);
        g.arg(0, at), g.call(here().view_turned);
        g_raised[view].changed = false;
    }
    if (!g_options.widescreen) return;
    const auto matrix = [view](Kind n) { return here().matrices + n * kEach + view * 64; };
    for (const Kind n : {clip_copy, cull, clip})
        for (std::uint32_t row = matrix(n); row < matrix(n) + 64; row += 16) stf(row, ldf(row) * kNarrow);
    const float across = ldf(matrix(to_screen)), middle = static_cast<float>(static_cast<std::int32_t>(ld32(record(view) + kMiddle)));
    for (std::uint32_t row = 0; row < 64; row += 16) stf(matrix(screen) + row, ldf(matrix(clip) + row) * across + ldf(matrix(clip) + row + 12) * middle);
}

// The land's own copy of the matrices, just made. What reaches far out of the picture close to the camera is cut there, exactly at the picture's edge
// (what does not is left to the scissor): a picture in between would show nothing beyond it. So it is cut further out, and the step from there to the
// screen makes up for it: every place stays the same.
void land(std::uint32_t clip, std::uint32_t to_screen) {
    if (!between::on()) return;
    for (std::uint32_t row = 0; row < 64; row += 16)
        for (std::uint32_t n = 0; n < 8; n += 4) stf(clip + row + n, ldf(clip + row + n) / kBeside);
    for (const std::uint32_t n : {0x00u, 0x14u}) stf(to_screen + n, ldf(to_screen + n) * kBeside);
}

// How wide the view a0 is, in radians: which pieces of the level are drawn is found out by it
std::uint32_t angle_wanted(Cpu &c) {
    const float across = (g_options.widescreen ? 1 / kNarrow : 1.0f) * (between::on() ? kBeside : 1.0f);
    if (across == 1.0f) return 0;
    const std::uint32_t at = record(c.r[4].w[0]);
    const float half = (ldf(at + kAngle) + ldf(at + kAngleMore)) * std::numbers::pi_v<float> / 360.0f;
    c.f[0] = std::bit_cast<std::uint32_t>(2 * std::atan(std::tan(half) * across));
    return kReturn | c.r[31].w[0];
}

// The camera behind the player gets its angle: f0 the original's, f2 how much more because it is close to him. A wide one needs less of that, 90 degrees nothing
std::uint32_t follows(Cpu &c) {
    follows_in(c, c.r[18].w[0]), follows_in(c, c.r[20].w[0]);  // in one of the two places the record is in s2, in the other in s4
    const int fov = settings().fov;
    if (fov <= graphics::kFov) return 0;
    c.f[0] = std::bit_cast<std::uint32_t>(static_cast<float>(fov));
    c.f[2] = std::bit_cast<std::uint32_t>(std::bit_cast<float>(c.f[2]) * static_cast<float>(graphics::kFovMost - fov) / static_cast<float>(graphics::kFovMost - graphics::kFov));
    return 0;
}
// The same for some of the attacks, v1 the angle
std::uint32_t follows_attack(Cpu &c) {
    follows_in(c, c.r[17].w[0]);
    if (settings().fov > graphics::kFov) c.r[3].sd[0] = std::bit_cast<std::int32_t>(static_cast<float>(settings().fov));
    return 0;
}

}  // namespace dw4ce::camera
