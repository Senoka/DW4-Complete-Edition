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
#include "dw4ce_swguards.hpp"
#include "dw4ce_draw.hpp"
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
// A picture in between sees the land as it was cut for the next one, from where the camera looked up to a whole step before: the faster it turns the more has to be there beside the picture (a player's clip,
// 2027-01-02: white wedges at the edge while the camera swung round). How far each view turned in the last step, in radians
struct Turned { float across = 0, down = 0, by = 0, by_down = 0; std::uint64_t when = 0; };
std::array<Turned, 3> g_turned;
struct Wider { float across = 1, down = 1; };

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
    static const float spin = std::getenv("DW4_SPIN") ? static_cast<float>(std::atof(std::getenv("DW4_SPIN"))) : 0;  // for tests: so many degrees in every picture, whatever stands there
    if (spin != 0) {  // and he stays where he was
        static std::array<float, 3> was{};
        static std::uint32_t whose = 0;
        for (std::uint32_t i = 0; i < 3; ++i) whose == t.man ? stf(t.man + i * 4, was[i]) : void(was[i] = ldf(t.man + i * 4));
        whose = t.man;
        return around(c, at, t.man, spin * kDegree, false);
    }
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

// CLASH CAMERA. Dynasty Warriors 3 (Xtreme Legends, 0x1D5C50 and 0x18C4D0) has its camera go around the player when his weapon is locked with somebody's (the same motion 0x6D there): 500 away
// from the middle of his body and as high as that, looking at it, 2 degrees on in every step for 180 steps, which is once around him. Where something stands between, it turns back at
// half the pace (0x18D0A0). Afterwards its usual camera goes on from wherever that was. Here the game's own camera goes on all the while, by its own rules and the right stick, and is only not
// shown: the picture glides from it into the circle and back to it, so it ends exactly where it would have been without.
// One thing is ours: while soldiers stand between it and him it goes up to 200 higher and looks over them. There are far more of them here than in Dynasty Warriors 3.
struct Circle {
    bool on = false, put = false;
    std::uint64_t seen = 0;
    float share = 0;                       // of the circle in what is shown, 0 to 1
    float off = 0;                         // how far around he is from the game's own camera
    float step = 0, near = 1, before = 0;  // the pace; closer before a wall; where the game's own was
    float lift = 0;                        // 0 to 1: over the heads of those in the way
    std::array<std::uint32_t, 32> own{}, shown{};  // the first 0x80 bytes of the view
};
std::array<Circle, 3> g_circle;
constexpr float kCircle = 500, kRound = 2 * kDegree, kInto = 1.0f / 12, kBack = 1.0f / 24, kOverGround = 60, kBesideIt = 90, kLift = 200, kLiftUp = 1.0f / 24, kLiftDown = 1.0f / 60;
float eased(float w) { return w * w * (3 - 2 * w); }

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

bool clash_before(std::uint32_t view, bool going) {
    if (view >= g_circle.size()) return false;
    Circle &k = g_circle[view];
    const std::uint32_t at = record(view);
    if (k.on && (k.seen + 8 < frame_count() || k.seen > frame_count())) k = {};  // a state was loaded, or another battle
    if (k.put) {  // what was shown is still there: the game's own place back. Else somebody else has moved the camera, and that counts
        bool same = true;
        for (std::uint32_t i = kPitch / 4; i < kPlace / 4 + 3; ++i) same &= ld32(at + i * 4) == k.shown[i];
        for (std::uint32_t i = 0; same && i < k.own.size(); ++i) st32(at + i * 4, k.own[i]);
        if (!same) std::fprintf(stderr, "[clash] frame %llu: the camera of view %u was moved by something else\n", static_cast<unsigned long long>(frame_count()), view);
        k.put = false;
    }
    return going || k.on;
}

// SCENE BARS. The scenes of the story have a view of their own, the fifth: 160 of the 224 lines from the 24th on, its middle 8 lines above that of the picture, and the games lay a black bar
// over the rest (XL 0x1AF560, Empires 0x1AD680) as long as a word says so. Nothing is drawn there. Without the bars the view gets the whole picture, its middle in the middle: the camera of the
// scene stays as it is, what it shows keeps its size, and the games themselves find out what there is to see above and below.
constexpr std::uint32_t kSceneView = 4, kTopLine = 0xD4, kMiddleLine = 0xEC, kLinesAll = 224, kMiddleAll = 2048, kSceneTop = 24, kSceneLines = 160, kSceneMiddle = 2040;
std::uint64_t g_scene = 0;  // when a scene was shown last
void scene_view() {
    g_scene = frame_count();
    const std::uint32_t at = record(kSceneView), bars = running() == Game::Empires ? 0x5A0F50 : 0x519190;
    const bool full = !settings().scene_bars, was = ld32(at + kLines) == kLinesAll;
    if (full == was && !(full && ld32(bars))) return;
    st32(at + kTopLine, full ? 0 : kSceneTop), st32(at + kLines, full ? kLinesAll : kSceneLines), st32(at + kMiddleLine, full ? kMiddleAll : kSceneMiddle);
    if (full) st32(bars, 0);
    // the veil of colour the games lay over what is far away and over whoever looks into the sun: ten stripes side by side, a packet for each view, made once (XL 0x159330, Empires 0x155FB0)
    const std::uint32_t veil = (running() == Game::Empires ? 0x508460u : 0x490160u) + kSceneView * 0xE0;
    for (const std::uint32_t half : {0x30u, 0x90u})
        for (std::uint32_t k = 0; k < 10; ++k) st16(veil + half + k * 8 + 2, static_cast<std::uint16_t>(0x7900 + 16 * (k & 1 ? (full ? kLinesAll : kSceneTop + kSceneLines) : full ? 0 : kSceneTop)));
    std::fprintf(stderr, "[scene] frame %llu: the scene has %s\n", static_cast<unsigned long long>(frame_count()), full ? "the whole picture, without bars" : "its bars again");
}

// Does somebody stand between a place and him (and whom he fights, who is no more than 150 from him)?
bool in_the_way(const float (&eye)[4], const float (&man)[3]) {
    const float dx = man[0] - eye[0], dz = man[2] - eye[2], far = std::hypot(dx, dz);
    if (far < 200) return false;
    for (std::uint32_t i = 1; i < people(); ++i) {
        const std::uint32_t e = character(i);
        if (ld8_wide(e + 0x1AE) != i || !ld8(e + 0x193)) continue;  // not on the field, or not drawn
        const float x = ldf(e) - eye[0], z = ldf(e + 8) - eye[2], along = (x * dx + z * dz) / far, aside = std::fabs(x * dz - z * dx) / far;
        if (along > 0 && along < far - 150 && aside < 30 + 60 * (1 - along / far)) return true;
    }
    return false;
}

void clash_after(const Cpu &c, std::uint32_t view, std::uint32_t man, bool going) {
    Circle &k = g_circle[view];
    const std::uint32_t at = record(view);
    const float pi = std::numbers::pi_v<float>, t[3] = {ldf(man), ldf(man + 4), ldf(man + 8)}, e[3] = {ldf(at + kPlace) - t[0], ldf(at + kPlace + 4) - t[1], ldf(at + kPlace + 8) - t[2]};
    const float round = std::atan2(e[0], e[2]), far = std::hypot(e[0], e[2]);
    if (!k.on) {
        k = {}, k.on = true, k.step = kRound, k.before = round;
        std::fprintf(stderr, "[clash] frame %llu: the camera of view %u goes around them, from %.0f away\n", static_cast<unsigned long long>(frame_count()), view, far);
    }
    k.seen = frame_count();
    k.off -= std::remainder(round - k.before, 2 * pi), k.before = round;  // the circle stands where it is, whatever the game's own camera does
    const auto place = [&](float off, float near, float (&to)[4]) {
        const float s = eased(k.share), a = round + s * off, r = std::lerp(far, kCircle, s) * near;
        to[0] = t[0] + r * std::sin(a), to[1] = t[1] + e[1] * (1 - s) * near - kLift * eased(k.lift) * s * near, to[2] = t[2] + r * std::cos(a), to[3] = 1;
        // never into the ground, nor so close to a slope beside it that one would look under it
        float ground = 1e9f;
        for (const auto [x, z] : {std::pair{0.0f, 0.0f}, {kBesideIt, 0.0f}, {-kBesideIt, 0.0f}, {0.0f, kBesideIt}, {0.0f, -kBesideIt}}) {
            Guest g(c);
            stf(g.scratch, to[0] + x), stf(g.scratch + 4, std::min(to[1], t[1]) - 200), stf(g.scratch + 8, to[2] + z), stf(g.scratch + 12, 1);
            g.arg(0, g.scratch), g.call(here().ground_at);
            ground = std::min(ground, g.result());
        }
        to[1] = std::min(to[1], ground - kOverGround * s);
    };
    const float from[4] = {t[0], t[1], t[2], 1};
    float to[4];
    place(k.off, 1, to);
    if (going) {
        k.share = std::min(k.share + kInto, 1.0f);
        place(k.off + k.step, 1, to);
        if (hidden(c, at, from, to)) k.step *= -0.5f;
        else k.off += k.step;
    } else {
        if (k.share == 1) k.off = std::remainder(k.off, 2 * pi);  // the short way back
        if ((k.share -= kBack) <= 0) {
            k = {};
            std::fprintf(stderr, "[clash] frame %llu: the camera of view %u is the player's again\n", static_cast<unsigned long long>(frame_count()), view);
            return;
        }
    }
    k.lift = std::clamp(k.lift + (going && in_the_way(to, t) ? kLiftUp : -kLiftDown), 0.0f, 1.0f);
    float near = 1;
    for (place(k.off, near, to); near > 0.4f && hidden(c, at, from, to); place(k.off, near, to)) near -= 0.15f;
    k.near += (near - k.near) * (near < k.near ? 0.5f : 0.1f);
    place(k.off, std::min(k.near, 1.0f), to);
    // it looks at him; what the game's own looks past him goes with its share
    const auto across = [&](const float *p) { return std::atan2(t[0] - p[0], t[2] - p[2]); };
    const auto down = [&](const float *p) { return -std::atan2(t[1] - p[1], std::hypot(t[0] - p[0], t[2] - p[2])); };
    const float own[3] = {ldf(at + kPlace), ldf(at + kPlace + 4), ldf(at + kPlace + 8)}, rest = 1 - eased(k.share);
    const float turn = across(to) + rest * std::remainder(ldf(at + kTurn) - across(own), 2 * pi), pitch = down(to) + rest * (ldf(at + kPitch) - down(own));
    for (std::uint32_t i = 0; i < k.own.size(); ++i) k.own[i] = ld32(at + i * 4);
    for (std::uint32_t i = 0; i < 3; ++i) stf(at + kPlace + i * 4, to[i]), stf(at + kLooksAt + i * 4, std::lerp(t[i], ldf(at + kLooksAt + i * 4), rest));
    stf(at + kPitch, pitch), stf(at + kTurn, std::remainder(turn, 2 * pi));
    Guest g(c);
    g.arg(0, at), g.call(here().view_turned);
    for (std::uint32_t i = 0; i < k.shown.size(); ++i) k.shown[i] = ld32(at + i * 4);
    k.put = true;
    static const bool tell = std::getenv("DW4_CLASH_LOG") != nullptr;
    if (tell)
        std::fprintf(stderr, "[circle] %llu view %u: share %.2f, %.1f degrees around, pace %.2f, near %.2f, lift %.2f, at %.0f %.0f %.0f turn %.1f pitch %.1f (own %.0f %.0f %.0f turn %.1f pitch %.1f), he at %.0f %.0f %.0f\n", static_cast<unsigned long long>(frame_count()), view, k.share,
                     k.off / kDegree, k.step / kDegree, k.near, k.lift, to[0], to[1], to[2], turn / kDegree, pitch / kDegree, own[0], own[1], own[2], std::bit_cast<float>(k.own[kTurn / 4]) / kDegree, std::bit_cast<float>(k.own[kPitch / 4]) / kDegree, t[0], t[1], t[2]);
}

// The lines of a scene are white and made for the black bar. Without it they get a thin dark edge: the same letters, black, a dot further on each side, right before the game draws its own.
// XL 0x1AF560, Empires 0x1AD680: the bars and then the two kinds of lines (where this is, and what is said, letter by letter) are about to be drawn
std::uint32_t scene_lines(Cpu &) {
    if (settings().scene_bars || g_scene + 2 < frame_count() || g_scene > frame_count()) return 0;
    struct Lines { std::uint32_t state, letters, most; };  // state: 0 none, 1 they come, 2 there, 3 they go; +4 how many letters, +0xC for how long
    static constexpr Lines kXl[] = {{0x512420, 0x511620, 56}, {0x5184F0, 0x5164F0, 128}}, kEmpires[] = {{0x59A5A0, 0x5997A0, 56}, {0x5A0670, 0x59E670, 128}};
    constexpr std::uint32_t kRoom = (own::kSceneLines.end - own::kSceneLines.at) / 2, kLetter = 0x40, kColour = 0x18, kCorners[] = {0x28, 0x38};
    draw::Packet p(own::kSceneLines.at + (ld32(draw::kBuffer) & 1) * kRoom);
    static_assert(kRoom >= (56 + 128) * 4 * kLetter + 0x100);
    const std::uint32_t empty = p.at;
    if (static bool looked = false; !looked) {  // once: is it as empty as we think?
        looked = true;
        std::uint32_t used = 0;
        for (std::uint32_t a = own::kSceneLines.at; a < own::kSceneLines.end; a += 4) used += ld32(a) != 0;
        std::fprintf(stderr, used ? "[memory] the place of the scenes' lines was NOT empty: %u words\n" : "[scene] the lines' place in memory was empty\n", used);
    }
    for (int kind = 0; kind < 2; ++kind) {
        const Lines &l = (running() == Game::Empires ? kEmpires : kXl)[kind];
        const std::uint32_t state = ld32(l.state), many = std::min(ld32(l.state + 4), l.most);
        const int time = static_cast<std::int32_t>(ld32(l.state + 0xC));
        if (!state || !many) continue;
        p.two(0x1000000000008003ull, 0xE), p.two(0x8000000044ull, 0x42), p.two(0x5000D, 0x47), p.two(0x60, 0x14);
        p.two(0x8400000000008000ull | many * 4, 0x53531860);
        for (const auto [dx, dy] : {std::pair{-16, -8}, {16, -8}, {-16, 8}, {16, 8}})
            for (std::uint32_t i = 0; i < many; ++i, p.at += kLetter) {
                for (std::uint32_t k = 0; k < kLetter; k += 8) st64(p.at + k, ld64(l.letters + i * kLetter + k));
                // as clear as the letter itself is going to be
                const int clear = state == 3 ? 0x80 - time * 16 : state != 1 ? 0x80 : kind ? std::clamp(time - static_cast<int>(i), 0, 8) * 16 : time * 0x80 / 12;
                st32(p.at + kColour, static_cast<std::uint32_t>(std::clamp(clear, 0, 0x80)) << 24);
                for (const std::uint32_t at : kCorners) st16(p.at + at, static_cast<std::uint16_t>(ld16(p.at + at) + dx)), st16(p.at + at + 2, static_cast<std::uint16_t>(ld16(p.at + at + 2) + dy));
            }
    }
    if (p.at == empty) return 0;
    static bool told = false;
    if (const std::uint32_t start = p.start; !std::exchange(told, true)) std::fprintf(stderr, "[scene] frame %llu: the lines get a dark edge, %u bytes at %X\n", static_cast<unsigned long long>(frame_count()), p.at - start, start);
    const std::uint32_t start = p.start;
    draw::link(start, p.close());
    return 0;
}

void raise(const Cpu &c, std::uint32_t view) {
    if (view == 0 && swguards::film(record(view))) return;  // a test
    if (view == 0 && frame_count() % 200 == 0 && running() == Game::Xl) dw2::ground_said(c);
    if (view == kSceneView) scene_view();
    if (view >= g_raised.size()) return;
    Raised &r = g_raised[view];
    const std::uint32_t at = record(view);
    const Turning &turned = g_turn[view == 2 ? 1 : 0];
    const float most = std::clamp(highest(at) + turned.up, kUpLeast, kUpMost) * (1 - eased(g_circle[view].share));  // (the circle of a clash has its own height)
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

// Half the picture, across and down, as far as it is seen without any of this
std::array<float, 2> half_seen(std::uint32_t view) {
    const std::uint32_t at = record(view);
    const float half = std::tan((ldf(at + kAngle) + ldf(at + kAngleMore)) * std::numbers::pi_v<float> / 360.0f);
    return {std::atan(g_options.widescreen ? half / kNarrow : half), std::atan(half * 0.75f * static_cast<float>(ld32(at + kLines)) / 224.0f)};
}
Wider beside(std::uint32_t view) {
    if (!between::on()) return {};
    if (view >= g_turned.size() || !(kBeside > 1.0f)) return {kBeside, kBeside};
    const Turned &t = g_turned[view];
    if (t.by + t.by_down < 0.02f) return {kBeside, kBeside};
    constexpr float kMost = 1.4f, kSpare = 1.1f, kWidest = 5.0f;  // no further than 80 degrees to a side
    const auto [x, y] = half_seen(view);
    const float to = std::min(x + t.by, kMost), across = std::tan(to) / std::tan(x) * kSpare, rise = std::cos(x) / std::cos(to), down = rise * std::tan(std::min(y + t.by_down, kMost)) / std::tan(y) * kSpare;
    return {std::clamp(across, kBeside, kWidest), std::clamp(down, kBeside, kWidest)};
}
void turned(std::uint32_t view) {
    if (view >= g_turned.size()) return;
    constexpr float kCut = 0.45f;  // more than that in one step is taken for another camera (between.inl, `same_way`), and nothing is put in between
    Turned &t = g_turned[view];
    const std::uint32_t at = record(view);
    const std::uint64_t now = frame_count();
    if (now == t.when) return;
    const float across = ldf(at + kTurn), down = ldf(at + kPitch), by = std::fabs(std::remainder(across - t.across, 2 * std::numbers::pi_v<float>)), by_down = std::fabs(std::remainder(down - t.down, 2 * std::numbers::pi_v<float>));
    const bool follows = t.when + 8 >= now && by < kCut && by_down < kCut;
    t = {across, down, follows ? by : 0.0f, follows ? by_down : 0.0f, now};
}

void view_made(const Cpu &c, std::uint32_t view) {
    trace(view);
    turned(view);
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
void land(std::uint32_t view, std::uint32_t clip, std::uint32_t to_screen) {
    if (!between::on()) return;
    const Wider by = beside(view);
    for (std::uint32_t row = 0; row < 64; row += 16) stf(clip + row, ldf(clip + row) / by.across), stf(clip + row + 4, ldf(clip + row + 4) / by.down);
    stf(to_screen, ldf(to_screen) * by.across), stf(to_screen + 0x14, ldf(to_screen + 0x14) * by.down);
    static const bool tell = std::getenv("DW4_TRACE_BESIDE") != nullptr;
    if (tell) std::fprintf(stderr, "[beside] %llu: view %u turned %.3f %.3f, cut at %.2f %.2f\n", static_cast<unsigned long long>(frame_count()), view, view < 3 ? g_turned[view].by : 0.0f, view < 3 ? g_turned[view].by_down : 0.0f, by.across, by.down);
}

// How wide the view a0 is, in radians: which pieces of the level are drawn is found out by it
std::uint32_t angle_wanted(Cpu &c) {
    const float across = (g_options.widescreen ? 1 / kNarrow : 1.0f) * beside(c.r[4].w[0]).across;
    if (across == 1.0f) return 0;
    const std::uint32_t at = record(c.r[4].w[0]);
    const float half = (ldf(at + kAngle) + ldf(at + kAngleMore)) * std::numbers::pi_v<float> / 360.0f;
    c.f[0] = std::bit_cast<std::uint32_t>(2 * std::atan(std::tan(half) * across));
    return kReturn | c.r[31].w[0];
}

// The ends of both games, with the names of who made them, have a camera of their own. Its scenes were only stretched in 16:9, up to 1.29.1: it makes its two matrices (what is cut, and what is left out)
// from the width and the height of the picture, and f12 is the width
std::uint32_t ending_view(Cpu &c) {  // Empires 0x26DE30, Xtreme Legends 0x272540
    const std::uint32_t from = c.r[31].w[0];
    if (g_options.widescreen && (from == 0x26D97C || from == 0x26D9A0 || from == 0x27207C || from == 0x2720A0))
        c.f[12] = std::bit_cast<std::uint32_t>(std::bit_cast<float>(c.f[12]) / kNarrow);
    return 0;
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
