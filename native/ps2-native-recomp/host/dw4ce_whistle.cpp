// HORSE WHISTLE: L3 or up on the D-pad calls the player's horse.
//
// L3 does nothing in a battle of either game: in the list of what each button means (XL 0x463EF8, one per controller) it has 0. The D-pad does what the
// left stick does and nothing else, so with the whistle on it, up is taken out of the way the player walks, and the camera stays still as well. All that a
// horse needs for it is in the games. A horse without a rider has a stick of its own (+0x224 across, +0x226 along, as somebody who plays has): the game
// clears it when the rider gets off and goes on reading it, so whoever moves it makes the horse turn, gallop, brake and walk with its own motions. And the
// game notes for each player which horse was ridden last, and which came with the harness: neither of the two is taken away when it is left far behind.
//
// Which horse comes: the one of the harness. Without a harness the one ridden last. When there is none, one of those the generals ride, the second slowest of
// the games' seven speeds (the owner, 2026-12-27), and that one is the player's from then on. It runs from where it stands when the way is free and not too
// long. Otherwise another one comes from where the player does not look, and the first goes when nobody sees it: a horse never vanishes before his eyes.
//
// One gets on from the horse's side: the game puts the player 100 beside its middle, in one step from wherever he stands. In front of its nose the two bodies
// keep 205 apart, at its side 82, and a horse pushes people away, they do not push it. So the horse stays a little off, and while the button is held the
// player walks the last steps to its side by himself, stops, and the game is told that the button for getting on was pressed. (1.14, public for ten minutes:
// the horse walked at him and pushed him along.)
//
// While a horse pulls up, the game knows only where it began to: whoever gets on just then is put back there, some 400 away. No horse comes to anybody in the
// original. So a press of that button beside a horse that still moves waits until it stands.
//
// The game's own word for the buttons says "up" for the stick as well, so the D-pad is asked in what the controller sent (the same version again: whoever ran
// forward called his horse).

#include "dw4ce_addresses.hpp"
#include "dw4ce_guest.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <utility>

namespace dw4ce::whistle {

using namespace ps2;

namespace {
constexpr std::uint32_t kL3 = 2, kUp = 0x10, kPad = 0x1C0;  // of a controller's buttons, what is held; the word behind it has what was pressed just now
// a horse's record in the games' table of 40: +0 the rider's kind (0x221 nobody), +6 which horse, +8 it is there, +0xA its number as a character, +0xB whose it is, +0x10 the wagon it draws
constexpr std::uint32_t kRecord = 0x14, kNone = 0x28, kNoRider = 0x221;
constexpr std::uint32_t kLast = 0x30;           // from one player's last horse to the other's; behind these two are those of the harness, then one of the stage's own
constexpr std::uint32_t kGenerals = 4;          // the horse of most generals: 18 a step. 0 to 3 run 16, without the saddle; the five of a harness 19.5 to 24
constexpr std::uint32_t kHarness = 0xF80000;    // what a character has equipped (+0x200): one bit for each of the five
constexpr std::uint32_t kStory = 0x8, kHeld = 0x10 | 0xE20 | kStory;  // of the battle's flags: a scene, or nobody plays just now
constexpr std::uint32_t kStands = 2;            // the last of the motions in which a horse stands
constexpr std::uint32_t kGallops = 7;           // it needs kBrakes to stand; in the motions before, when it sets off (some 500 far), it stops at once
constexpr std::uint32_t kGetsOn = 0x20;         // of a player's: just now, what makes him jump, or get on when a horse is near
constexpr std::uint32_t kPoses = 134, kPosesLast = 136;  // three ways to stand about; one can only get on from motion 0

constexpr float kRunsFrom = 3000.0f;            // it comes from where it is
constexpr float kBrakes = 440.0f;               // it needs 395 to stand
constexpr float kBeside = 140.0f;               // it does not run into him but passes at his side, the one away from the camera: at 130 the bodies would touch
constexpr float kReach = 250.0f;                // one can get on from 260, across and along together (XL 0x1D2030)
constexpr float kClose = 60.0f;                 // it stops so far before it is level with him, when it need not brake
constexpr float kFar = 280.0f;                  // standing further off than this it comes closer
constexpr float kNear = 420.0f;                 // from here on he can walk to it himself
constexpr float kSide = 100.0f, kAhead = 12.5f; // where the game puts him to get on: beside its middle (XL 0x319740, Empires 0x37CFC0)
constexpr float kRound = 170.0f;                // so far beside it he goes round its head or its tail
constexpr float kThere = 16.0f;                 // near enough to that place
constexpr float kSees = 65.0f;                  // degrees to each side of where the camera looks: more than the widest picture has
constexpr std::uint32_t kRaw = 0x38;            // before the game's word for the buttons: what the controller sent, a bit is 0 while the button is down
constexpr float kStep = 150.0f, kStair = 90.0f; // the ground is looked at this often on the way, and may be so much higher or lower
constexpr float kPiece = 5000.0f;               // of the level
constexpr std::uint64_t kGivesUp = 60 * 25, kStuck = 75, kGone = 45, kAsks = 90;

enum class Gait { gallop, brake };
struct Call {
    std::uint32_t place = kNone;                // the horse on its way
    Gait gait = Gait::gallop;
    std::uint64_t began = 0, since = 0, better = 0;
    int brought = 0;
    std::uint32_t view = 0;                     // the player's
    float side = 1;
    std::uint32_t man = 0;                      // who called: with two players the second one is not character 1
    bool held = false;                          // the button, since the call
    float x = 0, z = 0, moved = 0;              // where it was, and how far it came since
    float from_x = 0, from_z = 0;               // where it was at the time "better": it does get on
    float left = 0;                             // the player's way to its side, the shortest so far
    std::uint64_t nearer = 0;                   // and when that was
    bool beside = false;                        // he has got there
    std::uint64_t gallops = 0;                  // since when it is in full gallop
    std::uint64_t asked = 0;                    // he pressed the button for getting on while it still moved
};
Call g_call[2];
std::uint64_t g_plays[2];                       // when this player was last in control
std::uint32_t g_down[2];                        // the button, a frame ago
std::uint32_t g_leaves[4] = {kNone, kNone, kNone, kNone};  // horses that another one came for: they go when nobody sees them
bool g_any = false;
bool busy() { return g_call[0].place != kNone || g_call[1].place != kNone || std::any_of(g_leaves, g_leaves + 4, [](std::uint32_t l) { return l != kNone; }); }

float ldf(std::uint32_t at) { return std::bit_cast<float>(ld32(at)); }
void stf(std::uint32_t at, float v) { st32(at, std::bit_cast<std::uint32_t>(v)); }

std::uint32_t record(std::uint32_t place) { return ld32(here().horses) + place * kRecord; }
std::uint32_t number_of(std::uint32_t place) { return ld8_wide(record(place) + 0xA); }
std::uint32_t last_horse(std::uint32_t whose) { return here().last_horse + whose * kLast; }
bool waits(std::uint32_t place) {  // it is there, nobody rides it and it draws nothing
    if (place >= std::min(ld32(here().horses + 4), kNone)) return false;
    const std::uint32_t r = record(place);
    return ld16(r + 8) && !ld32(r + 0x10) && ld8_wide(character(number_of(place)) + 0x1AF) == kNobody;
}

void stick(std::uint32_t horse, float x, float z) {
    const float size = std::hypot(x, z), by = size > 0 ? 127.0f / size : 0;
    st16(horse + 0x224, static_cast<std::uint16_t>(static_cast<std::int16_t>(x * by)));
    st16(horse + 0x226, static_cast<std::uint16_t>(static_cast<std::int16_t>(z * by)));
    st32(horse + 0x220, 0);  // (0x10000 is its L1: it looks where it looked and steps aside)
}

float ground(const Cpu &c, float x, float z) {
    Guest g(c);
    stf(g.scratch, x), stf(g.scratch + 4, -9000.0f), stf(g.scratch + 8, z), stf(g.scratch + 12, 1.0f);  // from high up; y grows downwards
    g.arg(0, g.scratch);
    g.call(here().ground_at);
    return g.result();
}
bool in_level(float x, float z) {
    if (!(x > 0 && z > 0 && x < 32 * kPiece && z < 32 * kPiece)) return false;
    return ld32(here().cells + static_cast<std::uint32_t>(x / kPiece) * 0x80 + static_cast<std::uint32_t>(z / kPiece) * 4) != 0;
}
// Whether a horse gets from there to the player in a straight line
bool way_free(const Cpu &c, std::uint32_t man, float x, float z) {
    const float px = ldf(man), pz = ldf(man + 8), dx = x - px, dz = z - pz, far = std::hypot(dx, dz);
    if (!in_level(x, z)) return false;
    float level = ldf(man + 0x30);  // the ground under him
    const int steps = std::max(1, static_cast<int>(std::ceil(far / kStep)));
    for (int i = 1; i <= steps; ++i) {
        const float part = static_cast<float>(i) / static_cast<float>(steps), at = ground(c, px + dx * part, pz + dz * part);
        if (at == 0 || std::fabs(at - level) > kStair) return false;
        level = at;
    }
    return !wall_between(c, px, pz, x, z);
}

float reach(std::uint32_t man, std::uint32_t horse) { return std::fabs(ldf(horse) - ldf(man)) + std::fabs(ldf(horse + 8) - ldf(man + 8)); }
// On its way from there: is what the camera sees of him on its left or its right?
float side_of(std::uint32_t man, std::uint32_t horse, std::uint32_t view) {
    const std::uint32_t v = here().views + view * 0x100;
    const float dx = ldf(man) - ldf(horse), dz = ldf(man + 8) - ldf(horse + 8);
    return dz * (ldf(v + 0x70) - ldf(v + 0x30)) - dx * (ldf(v + 0x78) - ldf(v + 0x38)) >= 0 ? 1.0f : -1.0f;
}

// The side of him it goes past: that one, or the other when something stands in the way there
float free_side(const Cpu &c, std::uint32_t man, std::uint32_t horse, float side) {
    const float dx = ldf(man) - ldf(horse), dz = ldf(man + 8) - ldf(horse + 8), far = std::max(1.0f, std::hypot(dx, dz)), fx = dx / far, fz = dz / far;
    for (const float s : {side, -side}) {
        const float x = ldf(man) + fz * kBeside * s, z = ldf(man + 8) - fx * kBeside * s, wide = 1.7f;  // the horse has a width, and comes to stand a little behind him sometimes
        if (way_free(c, man, ldf(man) + fz * kBeside * wide * s, ldf(man + 8) - fx * kBeside * wide * s) && way_free(c, man, x + fx * 120, z + fz * 120) && !wall_between(c, ldf(horse), ldf(horse + 8), x, z)) return s;
    }
    return side;
}

// Whether one of the players may see something there
bool seen(float x, float z) {
    const std::uint64_t now = frame_count();
    for (std::uint32_t view = 0; view < 2; ++view) {
        if (view && now - g_plays[1] > kGone) break;  // nobody plays there
        const std::uint32_t v = here().views + view * 0x100;
        const float dx = x - ldf(v + 0x30), dz = z - ldf(v + 0x38), far = std::hypot(dx, dz);
        if (far > 9000) continue;
        const float lx = ldf(v + 0x70) - ldf(v + 0x30), lz = ldf(v + 0x78) - ldf(v + 0x38);
        if (far < 250 || (dx * lx + dz * lz) > far * std::hypot(lx, lz) * std::cos(kSees * std::numbers::pi_v<float> / 180.0f)) return true;
    }
    return false;
}

// A place the player does not see, with a free way: beside the camera, so that it does not run through the picture from behind; else behind it
struct Spot { float x = 0, z = 0; bool found = false; };
Spot out_of_sight(const Cpu &c, std::uint32_t man, std::uint32_t view, float nearer) {
    const std::uint32_t v = here().views + view * 0x100;
    const float back = std::atan2(ldf(v + 0x30) - ldf(v + 0x70), ldf(v + 0x38) - ldf(v + 0x78));
    for (const float far : {1500.0f, 1200.0f, 900.0f, 650.0f, 400.0f})
        for (const float turn : {70.0f, -70.0f, 58.0f, -58.0f, 45.0f, -45.0f, 25.0f, -25.0f, 0.0f}) {
            const float a = back + turn * std::numbers::pi_v<float> / 180.0f, d = far * nearer, x = ldf(man) + std::sin(a) * d, z = ldf(man + 8) + std::cos(a) * d;
            if (!seen(x, z) && way_free(c, man, x, z)) return {x, z, true};
        }
    return {};
}

void take_away(const Cpu &c, std::uint32_t place) {
    for (std::uint32_t w = 0; w < 5; ++w)
        if (ld8(record(place) + 0xB) >> w & 1) st32(last_horse(w), kNone);
    Guest g(c);
    g.arg(0, number_of(place)), g.call(here().horse_gone);
}
// Another one comes for it: away with it when nobody sees it, now or later
void leaves(const Cpu &c, std::uint32_t place) {
    const std::uint32_t horse = character(number_of(place));
    std::uint32_t *free = std::find(g_leaves, g_leaves + 4, kNone);
    if (free == g_leaves + 4 || !seen(ldf(horse), ldf(horse + 8))) { take_away(c, place); return; }
    for (std::uint32_t w = 0; w < 5; ++w)
        if (ld8(record(place) + 0xB) >> w & 1) st32(last_horse(w), kNone);
    st8(record(place) + 0xB, 0), stick(horse, 0, 0);
    *free = place;
}
void belongs(std::uint32_t place, std::uint32_t whose) {
    if (const std::uint32_t before = ld32(last_horse(whose)); before < kNone) st8(record(before) + 0xB, static_cast<std::uint8_t>(ld8(record(before) + 0xB) & ~(1u << whose)));
    st32(last_horse(whose), place);
    st8(record(place) + 0xB, static_cast<std::uint8_t>(ld8(record(place) + 0xB) | 1u << whose));
}
// All 40 places are taken: the one that nobody would miss, far away and out of the picture
bool make_place(const Cpu &c, std::uint32_t man) {
    std::uint32_t which = kNone;
    float most = 2500.0f;
    for (std::uint32_t i = 0; i < kNone; ++i) {
        if (!waits(i) || ld8(record(i) + 0xB)) continue;
        const std::uint32_t h = character(number_of(i));
        const float d = std::hypot(ldf(h) - ldf(man), ldf(h + 8) - ldf(man + 8));
        if (d > most) most = d, which = i;
    }
    if (which != kNone) take_away(c, which);
    return which != kNone;
}

std::uint32_t make(const Cpu &c, std::uint32_t man, std::uint32_t kind, const Spot &s) {
    for (int go = 0; go < 2; ++go) {
        Guest g(c);
        stf(g.scratch, s.x), stf(g.scratch + 4, -9000.0f), stf(g.scratch + 8, s.z), stf(g.scratch + 12, 1.0f);
        st32(g.scratch + 0x10, 0), stf(g.scratch + 0x14, std::atan2(ldf(man) - s.x, ldf(man + 8) - s.z)), st32(g.scratch + 0x18, 0), stf(g.scratch + 0x1C, 1.0f);  // it looks at him
        g.arg(0, kind), g.arg(1, g.scratch), g.arg(2, g.scratch), g.arg(3, g.scratch + 0x10);
        const std::uint32_t n = g.call(here().horse_made), first = ld32(here().horses + 8);
        if (n != 0xFF && n >= first && n < first + kNone) {
            const std::uint32_t place = n - first;
            st32(record(place), kNoRider), st8(record(place) + 0xB, 0), st32(record(place) + 0x10, 0);
            return place;
        }
        if (!make_place(c, man)) break;
    }
    return kNone;
}

// The horse's own voice answers, from its side but near enough to be heard in a battle
void answers(const Cpu &c, std::uint32_t man, std::uint32_t horse) {
    const float dx = ldf(horse) - ldf(man), dz = ldf(horse + 8) - ldf(man + 8), d = std::hypot(dx, dz), by = d > 400 ? 400 / d : 1.0f;
    Guest g(c);
    stf(g.scratch, ldf(man) + dx * by), stf(g.scratch + 4, ldf(man + 4)), stf(g.scratch + 8, ldf(man + 8) + dz * by), stf(g.scratch + 12, 1.0f);
    g.arg(0, 3), g.arg(1, ld32(horse + 0x19C) == 0x132 ? 27 : 31), g.arg(2, g.scratch);
    g.call(here().horse_cries);
}

void comes(const Cpu &c, std::uint32_t player, std::uint32_t man, std::uint32_t place, float far, int brought, std::uint32_t view) {
    Call &k = g_call[player];
    const bool held = k.held && brought;
    k = {place, Gait::gallop, frame_count(), frame_count(), frame_count(), brought, view, free_side(c, man, character(number_of(place)), side_of(man, character(number_of(place)), view)), man};
    k.held = held || !brought;
    k.x = ldf(character(number_of(place))), k.z = ldf(character(number_of(place)) + 8), k.moved = 99, k.from_x = k.x, k.from_z = k.z;
    if (far <= kNear) k.gait = Gait::brake;
    g_any = true;
}

void calls(const Cpu &c, std::uint32_t player, std::uint32_t man, std::uint32_t view) {
    const std::uint32_t has = ld32(man + 0x200) & kHarness, equipped = has & 0x80000 ? 8 : has & 0x100000 ? 9 : has & 0x200000 ? 10 : has & 0x400000 ? 11 : has ? 13 : 0;
    static const std::uint32_t plain = [] { const char *e = std::getenv("DW4_WHISTLE_HORSE"); return e ? static_cast<std::uint32_t>(std::atoi(e)) : kGenerals; }();  // a test
    std::uint32_t place = kNone, kind = plain;
    bool harness = false;
    if (equipped) {
        const std::uint32_t its = ld32(last_horse(player + 2));
        if (waits(its)) place = its, harness = true;
        else if (its >= kNone) kind = equipped, harness = true;  // the game has not made it, or it is gone; somebody else on it keeps it
    }
    if (place == kNone && !harness) {
        const std::uint32_t its = ld32(last_horse(player));
        if (waits(its)) place = its;
    }
    float far = 0;
    const char *how = "runs";
    if (place != kNone) {
        const std::uint32_t horse = character(number_of(place));
        far = std::hypot(ldf(horse) - ldf(man), ldf(horse + 8) - ldf(man + 8));
        if (far > kRunsFrom || (far > kNear && !way_free(c, man, ldf(horse), ldf(horse + 8)))) {
            if (const Spot s = out_of_sight(c, man, view, 1.0f); s.found) {
                kind = ld16(record(place) + 6);
                harness = harness || (ld8(record(place) + 0xB) >> (player + 2) & 1);
                leaves(c, place);
                place = make(c, man, kind, s), how = "is brought";
            } else how = "has no free way";
        }
    } else if (const Spot s = out_of_sight(c, man, view, 1.0f); s.found) place = make(c, man, kind, s), how = "is new";
    else how = "finds no place";
    if (place != kNone && *how == 'i') {
        belongs(place, player);
        if (harness) belongs(place, player + 2);
        const std::uint32_t horse = character(number_of(place));
        far = std::hypot(ldf(horse) - ldf(man), ldf(horse + 8) - ldf(man + 8));
    }
    std::fprintf(stderr, "[whistle] frame %llu player %u at %.0f %.0f: horse %u, place %u, %s from %.0f away (harness %u, flags %X)\n", static_cast<unsigned long long>(frame_count()), player, static_cast<double>(ldf(man)),
                 static_cast<double>(ldf(man + 8)), place != kNone ? ld16(record(place) + 6) : kind, place, how, static_cast<double>(far), equipped, ld32(here().flags));
    if (place == kNone) return;
    answers(c, man, character(number_of(place)));
    comes(c, player, man, place, far, 0, view);
}

void let_go(std::uint32_t player, const char *why) {
    Call &k = g_call[player];
    if (k.place == kNone) return;
    if (waits(k.place)) stick(character(number_of(k.place)), 0, 0);
    std::fprintf(stderr, "[whistle] frame %llu player %u: %s after %llu, %.0f away\n", static_cast<unsigned long long>(frame_count()), player, why, static_cast<unsigned long long>(frame_count() - k.began),
                 static_cast<double>(std::hypot(ldf(character(number_of(k.place))) - ldf(k.man), ldf(character(number_of(k.place)) + 8) - ldf(k.man + 8))));
    k.place = kNone;
    g_any = busy();
}
}

void forget() { g_call[0] = g_call[1] = {}, g_any = false, std::fill(g_leaves, g_leaves + 4, kNone); }

std::uint32_t view_of(std::uint32_t player_record) { return std::min<std::uint32_t>(ld8(player_record + 0xD), 2); }

// Up on the D-pad does not walk: what is left is what the stick says, or left and right of the D-pad
void only_whistles(const Cpu &c, std::uint32_t buttons, std::uint32_t pad, std::uint32_t view) {
    Guest g(c);
    g.arg(0, pad), g.arg(1, 3);
    if ((g.call(here().stick) & 255) != 0x7F) return;  // the stick is pushed along: the game has not looked at the D-pad
    const float across = static_cast<float>(static_cast<std::int16_t>(ld16(buttons + 12)));
    st16(buttons + 14, 0);
    const std::uint32_t v = here().views + view * 0x100;
    const float a = std::atan2(ldf(v + 0x70) - ldf(v + 0x30), ldf(v + 0x78) - ldf(v + 0x38)), x = std::cos(a) * across, z = -std::sin(a) * across;
    st16(buttons + 4, static_cast<std::uint16_t>(static_cast<std::int16_t>(x))), st16(buttons + 6, static_cast<std::uint16_t>(static_cast<std::int16_t>(z)));
    stf(buttons + 8, across == 0 ? 2 * std::numbers::pi_v<float> : std::atan2(x, z));
}

// The horse has come and he still holds the button: he goes to its side, stops and gets on
void gets_on(const Cpu &c, Call &k, std::uint32_t man, std::uint32_t buttons) {
    if (!waits(k.place) || k.gait != Gait::brake || k.moved > 2 || ld32(here().flags) & kHeld) return;
    const std::uint32_t horse = character(number_of(k.place));
    if (ld16(horse + 0x40) > kStands) return;
    const float hx = ldf(horse), hz = ldf(horse + 8), dx = ldf(man) - hx, dz = ldf(man + 8) - hz;
    if (std::hypot(dx, dz) > kNear + 60 || std::fabs(ldf(horse + 4) - ldf(man + 4)) > 200) return;
    const float turned = ldf(horse + 0x84), fx = std::sin(turned), fz = std::cos(turned);  // it looks along this; beside it is (fz, -fx)
    const float along = dx * fx + dz * fz, across = dx * fz - dz * fx, side = across < 0 ? -1.0f : 1.0f;
    const std::uint64_t now = frame_count();
    const auto to = [&](float a, float b) { return std::pair<float, float>{hx + fx * a + fz * b * side - ldf(man), hz + fz * a - fx * b * side - ldf(man + 8)}; };
    std::pair<float, float> way = to(kAhead, kSide);
    const float left = std::hypot(way.first, way.second);
    if (!k.nearer || left < k.left - 5) k.left = left, k.nearer = now;
    if (left <= kThere) k.beside = true;
    else if (left > 60) k.beside = false;
    const auto walks = [&](float ax, float az) {
        const float size = std::hypot(ax, az), by = size > 0 ? 127.0f / size : 0;
        st16(buttons + 4, static_cast<std::uint16_t>(static_cast<std::int16_t>(ax * by))), st16(buttons + 6, static_cast<std::uint16_t>(static_cast<std::int16_t>(az * by)));
        stf(buttons + 8, size > 0 ? std::atan2(ax, az) : 2 * std::numbers::pi_v<float>);
    };
    if (!k.beside && now - k.nearer < 40) {  // else somebody stands there: from where he is, if the game lets him
        if (std::fabs(across) < kSide * 0.7f && std::fabs(along) > 60) way = to(along, kRound);  // round its head or its tail
        walks(way.first, way.second);
        return;
    }
    walks(0, 0);
    if (reach(man, horse) > kReach) {
        if (now - k.nearer > 60) k.nearer = 0;  // once more
        return;
    }
    const std::uint32_t motion = ld16(man + 0x40);
    if (motion >= kPoses && motion <= kPosesLast) {
        Guest g(c);
        g.argf(0, 0), g.w.r[4].sd[0] = 0, g.w.r[5].sd[0] = static_cast<std::int32_t>(ld8_wide(man + 0x1AE)), g.call(here().motion_begins);
    } else if (!motion) st32(buttons, ld32(buttons) | kGetsOn);
}

// A player in control: his character, what his controller says (the buttons, the stick at +4 and +6, its angle at +8) and his record (+4 the controller, +0xD the view)
void input(const Cpu &c, std::uint32_t man, std::uint32_t buttons, std::uint32_t player_record) {
    const std::uint32_t player = man == character(0) ? 0 : 1, pad = ld8(player_record + 4) & 1;
    const std::uint64_t now = frame_count(), before = std::exchange(g_plays[player], now);
    if (!settings().whistle) return;
    const std::uint32_t button = settings().whistle == 2 ? kUp : kL3, word = here().pads + pad * kPad, down = ld16(word) & ~ld16(word - kRaw) & button;
    const bool gone = now < before || now - before > kGone;
    const std::uint32_t was = std::exchange(g_down[player], down);
    if (down & kUp) only_whistles(c, buttons, pad, view_of(player_record));
    if (gone) g_call[player] = {};  // another battle, or a state was loaded
    static const bool trace = std::getenv("DW4_TRACE_WHISTLE") != nullptr;
    if (const std::uint32_t its = ld32(last_horse(player)); trace && its < kNone) {
        const std::uint32_t h = character(number_of(its));
        const auto n = [](float v) { return static_cast<double>(v); };
        std::fprintf(stderr, "[wh] %llu player %u man %.0f %.0f motion %u rides %d down %u | horse %u %.0f %.0f turned %.2f motion %u gait %d call %d seen %d\n", static_cast<unsigned long long>(now), player, n(ldf(man)), n(ldf(man + 8)),
                     ld16(man + 0x40), ld8_wide(man + 0x1AF) != kNobody, down, its, n(ldf(h)), n(ldf(h + 8)), n(ldf(h + 0x84)), ld16(h + 0x40), static_cast<int>(g_call[player].gait), g_call[player].place != kNone,
                     seen(ldf(h), ldf(h + 8)));
    }
    if (Call &k = g_call[player]; k.place != kNone) {
        const std::uint32_t horse = character(number_of(k.place));
        const bool near = waits(k.place) && reach(man, horse) <= 270, moves = ld16(horse + 0x40) > kStands || k.moved > 2;
        if (near && moves && ld32(buttons) & kGetsOn) k.asked = now, st32(buttons, ld32(buttons) & ~kGetsOn);
        k.held = k.held && down;
        if (ld16(buttons + 4) | ld16(buttons + 6) && !k.held) k.asked = 0;  // he goes on
        if (k.held || (k.asked && now - k.asked < kAsks)) gets_on(c, k, man, buttons);
    }
    if (!down || was || gone || ld32(here().flags) & kHeld) return;
    if (ld8_wide(man + 0x1AF) != kNobody || !ld16(man + 0x1DE)) return;  // he rides, or is beaten
    calls(c, player, man, view_of(player_record));
}

// a0 the record of a horse that is about to be moved on: it gets its stick here
std::uint32_t horse_moves(Cpu &c) {
    if (!g_any) return 0;
    for (std::uint32_t &l : g_leaves) {
        if (l == kNone || record(l) != c.r[4].w[0]) continue;
        const std::uint32_t horse = character(number_of(l));
        if (!waits(l) || ld8(record(l) + 0xB)) l = kNone;  // somebody took it
        else if (!seen(ldf(horse), ldf(horse + 8))) take_away(c, std::exchange(l, kNone));
        else return 0;
        g_any = busy();
        return 0;
    }
    for (std::uint32_t player = 0; player < 2; ++player) {
        Call &k = g_call[player];
        if (k.place == kNone || record(k.place) != c.r[4].w[0]) continue;
        const std::uint32_t man = k.man, horse = character(number_of(k.place));
        const std::uint64_t now = frame_count();
        if (!waits(k.place)) { let_go(player, "somebody rides it"); continue; }
        if (now - g_plays[player] > kGone || ld32(here().flags) & kHeld) { let_go(player, "nobody plays"); continue; }
        const float dx = ldf(man) - ldf(horse), dz = ldf(man + 8) - ldf(horse + 8), far = std::hypot(dx, dz);
        k.moved = std::hypot(ldf(horse) - k.x, ldf(horse + 8) - k.z), k.x = ldf(horse), k.z = ldf(horse + 8);
        if (std::hypot(k.x - k.from_x, k.z - k.from_z) > 120) k.from_x = k.x, k.from_z = k.z, k.better = now;
        const auto change = [&](Gait g) { k.gait = g, k.since = now, k.better = now, k.from_x = k.x, k.from_z = k.z; };
        // where it goes: straight past him, not into him
        const float aside = far > kBeside ? kBeside / far : 1.0f, ahead = std::sqrt(1 - aside * aside), rest = far * ahead;
        const float ax = dx * ahead + dz * aside * k.side, az = dz * ahead - dx * aside * k.side;
        const bool stands = ld16(horse + 0x40) <= kStands;
        if (k.gait == Gait::gallop) {
            const bool full = ld16(horse + 0x40) == kGallops;
            if (!full) k.gallops = now;
            if (full ? rest < kBrakes && now - k.gallops > 8 : rest < kClose) change(Gait::brake);  // braking just when the gallop begins it would jump ahead by 70
        } else if ((stands || now - k.since > 100) && now - k.since > 8) {
            if (far > (k.held ? kNear + 60 : kFar)) change(Gait::gallop), k.side = free_side(c, man, horse, side_of(man, horse, k.view));
            else if (!k.held && (!k.asked || now - k.asked > kAsks)) { let_go(player, "it is there"); continue; }
        }
        if (now - k.began > kGivesUp) { let_go(player, "it gives up"); continue; }
        if (k.gait != Gait::brake && now - k.better > kStuck) {  // it does not get on: once more from another side, or it is near enough
            if (far < kNear && k.held) { change(Gait::brake); continue; }
            const Spot s = far > kNear && k.brought < 2 ? out_of_sight(c, man, k.view, k.brought ? 0.6f : 0.8f) : Spot{};
            if (!s.found) { let_go(player, far < kNear ? "it is there" : "something is in its way"); continue; }
            const std::uint32_t kind = ld16(record(k.place) + 6), whose = ld8(record(k.place) + 0xB);
            const int brought = k.brought + 1;
            const std::uint32_t view = k.view;
            leaves(c, k.place);
            const std::uint32_t place = make(c, man, kind, s);
            if (place == kNone) { g_call[player] = {}; continue; }
            for (std::uint32_t w = 0; w < 4; ++w)
                if (whose >> w & 1) belongs(place, w);
            comes(c, player, man, place, std::hypot(s.x - ldf(man), s.z - ldf(man + 8)), brought, view);
            return 0;
        }
        if (k.gait == Gait::brake) stick(horse, 0, 0);
        else stick(horse, ax, az);
    }
    return 0;
}

}  // namespace dw4ce::whistle
